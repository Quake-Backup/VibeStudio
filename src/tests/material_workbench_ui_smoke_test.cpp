// The Materials workbench as a widget: scanning a package, choosing
// materials, the live preview, node and property edits that rewrite the
// text, text edits that rebuild the graph, undo, keyboard navigation and
// screen-reader children in the graph, saving loose scripts, and staging
// scripts, Doom lumps and Quake II WAL headers through the host hooks;
// rename, duplicate and delete, Save All, the Maps tab, problems of the whole
// package, base packages and Override in Package, export, the find bar and
// the view state kept between sessions; texts kept per package with their
// undo history, Discard, the filter pause, Engine View state, busy states,
// swatch density, keyboard paths and the task lanes. Every package is
// generated here; no game data.

#include "app/code_editor.h"
#include "app/material_graph_view.h"
#include "app/material_library_model.h"
#include "app/material_preview_view.h"
#include "app/material_property_panel.h"
#include "app/material_tasks.h"
#include "app/material_workbench.h"
#include "app/studio_progress.h"
#include "app/studio_theme.h"
#include "app/ui_primitives.h"
#include "core/material_usage.h"
#include "core/package_archive.h"
#include "tests/render_test_support.h"

#include <QAbstractItemModel>
#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QSortFilterProxyModel>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QtEndian>

#include <algorithm>
#include <functional>
#include <iostream>

using namespace slopstudio;

namespace {

int failures = 0;

bool expect(bool condition, const std::string& message, const QString& detail = QString())
{
	if (!condition) {
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << "\n  " << detail.toStdString();
		}
		std::cerr << '\n';
		++failures;
	}
	return condition;
}

// Generous: the first frame waits for the 3D renderer to start, and a
// loaded machine slows every frame. A scan over a base package has taken
// over a minute beside other sessions' builds, and a step that times out
// runs against the previous library, so later checks fail with it.
bool waitFor(const std::function<bool()>& condition, int timeoutMs = 180000)
{
	QElapsedTimer timer;
	timer.start();
	while (!condition()) {
		if (timer.elapsed() > timeoutMs) {
			return false;
		}
		QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
		QThread::msleep(5);
	}
	return true;
}

// Answers the next message box named `boxName` by clicking the button named
// `buttonName`, or Cancel when it is empty; `seen` is set when it showed.
QPointer<QTimer> pendingAnswer;

void answerNextMessageBox(const QString& boxName, const QString& buttonName, bool* seen)
{
	// One answer waits at a time: an earlier one that found no box stops here.
	if (pendingAnswer) {
		pendingAnswer->stop();
		pendingAnswer->deleteLater();
	}
	auto* timer = new QTimer;
	pendingAnswer = timer;
	timer->setInterval(20);
	QObject::connect(timer, &QTimer::timeout, [timer, boxName, buttonName, seen]() {
		auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
		if (!box || box->objectName() != boxName) {
			return;
		}
		timer->stop();
		timer->deleteLater();
		if (seen) {
			*seen = true;
		}
		QAbstractButton* button = buttonName.isEmpty() ? box->button(QMessageBox::Cancel) : box->findChild<QAbstractButton*>(buttonName);
		if (button) {
			button->click();
		} else {
			std::cerr << "  no button " << buttonName.toStdString() << " in " << boxName.toStdString() << std::endl;
			box->reject();
		}
	});
	timer->start();
}

void writeFile(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	if (file.open(QIODevice::WriteOnly)) {
		file.write(bytes);
	}
}

QByteArray readFile(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray tga(QRgb a, QRgb b, int size = 32)
{
	QByteArray bytes(18, '\0');
	bytes[2] = 2;
	qToLittleEndian<quint16>(static_cast<quint16>(size), bytes.data() + 12);
	qToLittleEndian<quint16>(static_cast<quint16>(size), bytes.data() + 14);
	bytes[16] = 32;
	bytes[17] = 0x28;
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			const QRgb pixel = ((x / 8 + y / 8) % 2) == 0 ? a : b;
			bytes.append(static_cast<char>(qBlue(pixel)));
			bytes.append(static_cast<char>(qGreen(pixel)));
			bytes.append(static_cast<char>(qRed(pixel)));
			bytes.append(static_cast<char>(qAlpha(pixel)));
		}
	}
	return bytes;
}

struct Lump {
	QByteArray name;
	QByteArray data;
};

QByteArray doomWad(const QVector<Lump>& lumps)
{
	QByteArray body;
	QByteArray directory;
	int offset = 12;
	for (const Lump& lump : lumps) {
		QByteArray entry(16, '\0');
		qToLittleEndian<qint32>(lump.data.isEmpty() ? 0 : offset, entry.data());
		qToLittleEndian<qint32>(static_cast<qint32>(lump.data.size()), entry.data() + 4);
		for (int i = 0; i < 8 && i < lump.name.size(); ++i) {
			entry[8 + i] = lump.name.at(i);
		}
		directory.append(entry);
		body.append(lump.data);
		offset += static_cast<int>(lump.data.size());
	}
	QByteArray header("PWAD", 4);
	header.resize(12);
	qToLittleEndian<qint32>(static_cast<qint32>(lumps.size()), header.data() + 4);
	qToLittleEndian<qint32>(offset, header.data() + 8);
	return header + body + directory;
}

QByteArray doomFixture()
{
	QByteArray palette;
	for (int index = 0; index < 256; ++index) {
		palette.append(static_cast<char>(index));
		palette.append(static_cast<char>((index * 7) % 256));
		palette.append(static_cast<char>(255 - index));
	}
	QByteArray colormap;
	for (int level = 0; level < 34; ++level) {
		for (int index = 0; index < 256; ++index) {
			colormap.append(static_cast<char>(level < 32 ? std::max(0, index - level * 4) : index));
		}
	}
	const auto flat = [](int index) { return QByteArray(64 * 64, static_cast<char>(index)); };
	return doomWad({{"PLAYPAL", palette.repeated(14)}, {"COLORMAP", colormap}, {"F_START", {}}, {"NUKAGE1", flat(100)}, {"NUKAGE2", flat(140)},
		{"NUKAGE3", flat(180)}, {"F_END", {}}});
}

// A Doom wall and a flat both named SAME (Doom keeps the two apart).
QByteArray doomSameNameFixture()
{
	const auto put16 = [](QByteArray* bytes, int value) {
		const qsizetype at = bytes->size();
		bytes->resize(at + 2);
		qToLittleEndian<quint16>(static_cast<quint16>(value), bytes->data() + at);
	};
	const auto put32 = [](QByteArray* bytes, int value) {
		const qsizetype at = bytes->size();
		bytes->resize(at + 4);
		qToLittleEndian<qint32>(value, bytes->data() + at);
	};
	const auto name8 = [](const char* name) {
		QByteArray bytes(name);
		bytes.resize(8, '\0');
		return bytes;
	};
	QByteArray pnames;
	put32(&pnames, 1);
	pnames += name8("PATCHA");
	// A 16 x 16 patch of one colour, one post per column.
	QByteArray patch;
	put16(&patch, 16);
	put16(&patch, 16);
	put16(&patch, 0);
	put16(&patch, 0);
	for (int x = 0; x < 16; ++x) {
		put32(&patch, 8 + 4 * 16 + x * (4 + 16 + 1));
	}
	for (int x = 0; x < 16; ++x) {
		patch.append('\0');
		patch.append(static_cast<char>(16));
		patch.append('\0');
		patch += QByteArray(16, static_cast<char>(60));
		patch.append('\0');
		patch.append('\xFF');
	}
	QByteArray texture1;
	put32(&texture1, 1);
	put32(&texture1, 8);
	texture1 += name8("SAME");
	put32(&texture1, 0);
	put16(&texture1, 16);
	put16(&texture1, 16);
	put32(&texture1, 0);
	put16(&texture1, 1);
	put16(&texture1, 0);
	put16(&texture1, 0);
	put16(&texture1, 0);
	put16(&texture1, 1);
	put16(&texture1, 0);
	return doomWad({{"PNAMES", pnames}, {"TEXTURE1", texture1}, {"P_START", {}}, {"PATCHA", patch}, {"P_END", {}}, {"F_START", {}},
		{"SAME", QByteArray(64 * 64, static_cast<char>(120))}, {"F_END", {}}});
}

QByteArray quake2Wal(const QByteArray& name, quint32 flags, qint32 value)
{
	QByteArray bytes(100, '\0');
	bytes.replace(0, name.size(), name);
	qToLittleEndian<quint32>(32, bytes.data() + 32);
	qToLittleEndian<quint32>(32, bytes.data() + 36);
	quint32 offset = 100;
	for (int level = 0; level < 4; ++level) {
		qToLittleEndian<quint32>(offset, bytes.data() + 40 + 4 * level);
		offset += static_cast<quint32>((32 >> level) * (32 >> level));
	}
	qToLittleEndian<quint32>(flags, bytes.data() + 88);
	qToLittleEndian<qint32>(value, bytes.data() + 96);
	for (int level = 0; level < 4; ++level) {
		const int side = 32 >> level;
		bytes.append(QByteArray(side * side, static_cast<char>(40 + level)));
	}
	return bytes;
}

const char* kShaders = R"(// Workbench fixture
textures/test/glow
{
	surfaceparm nolightmap
	{
		map textures/test/glow.tga
		tcMod scroll 0.5 0
		rgbGen wave sin 0.5 0.5 0 1
	}
}

textures/test/anim
{
	{
		animMap 2 textures/test/a.tga textures/test/b.tga
	}
}

textures/test/bad
{
	{
		map textures/test/glow.tga
		frobnicate 1
	}
}
)";

const char* kMaterials = R"(table pulseTable { { 0, 1 } }

textures/test/panel
{
	diffusemap textures/test/panel_d
	specularmap textures/test/panel_s
}

textures/test/pulse
{
	{
		blend add
		map textures/test/panel_d
		rgb pulseTable[time]
	}
}
)";

std::shared_ptr<PackageArchive> openPackage(const QString& path)
{
	auto archive = std::make_shared<PackageArchive>();
	QString error;
	expect(archive->load(path, &error), "the fixture package opens", error);
	return archive;
}

bool hasNode(MaterialGraphView* graph, const QString& id)
{
	return graph->graph().indexOf(id) >= 0;
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);
	// MATERIAL_TEST_LOOK=high-contrast-light, -dark, light or dark;
	// MATERIAL_TEST_SCALE=200; MATERIAL_TEST_RTL=1: the same checks in another
	// look, for snapshots of the page at the sizes and directions it supports.
	const QString look = qEnvironmentVariable("MATERIAL_TEST_LOOK");
	const StudioTheme theme = look == QStringLiteral("high-contrast-light") ? StudioTheme::HighContrastLight
		: look == QStringLiteral("high-contrast-dark")						  ? StudioTheme::HighContrastDark
		: look == QStringLiteral("light")									  ? StudioTheme::Light
																			  : StudioTheme::Dark;
	const int scale = qEnvironmentVariableIsSet("MATERIAL_TEST_SCALE") ? qEnvironmentVariableIntValue("MATERIAL_TEST_SCALE") : 100;
	applyStudioTheme(app, studioThemeTokens(theme, UiDensity::Standard, std::clamp(scale, 100, 200)));
	if (qEnvironmentVariableIntValue("MATERIAL_TEST_RTL") == 1) {
		QApplication::setLayoutDirection(Qt::RightToLeft);
	}
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return 1;
	}
	const QDir root(temp.path());
	const QString q3 = root.filePath(QStringLiteral("q3"));
	writeFile(q3 + QStringLiteral("/textures/test/glow.tga"), tga(qRgb(255, 200, 80), qRgb(30, 20, 10)));
	writeFile(q3 + QStringLiteral("/textures/test/a.tga"), tga(qRgb(255, 0, 0), qRgb(255, 0, 0)));
	writeFile(q3 + QStringLiteral("/textures/test/b.tga"), tga(qRgb(0, 0, 255), qRgb(0, 0, 255)));
	writeFile(q3 + QStringLiteral("/scripts/test.shader"), kShaders);
	const QString d3 = root.filePath(QStringLiteral("d3"));
	writeFile(d3 + QStringLiteral("/textures/test/panel_d.tga"), tga(qRgb(160, 160, 170), qRgb(80, 80, 90)));
	writeFile(d3 + QStringLiteral("/textures/test/panel_s.tga"), tga(qRgb(90, 90, 90), qRgb(20, 20, 20)));
	writeFile(d3 + QStringLiteral("/materials/test.mtr"), kMaterials);
	const QString wad = root.filePath(QStringLiteral("test.wad"));
	writeFile(wad, doomFixture());
	const QString q2 = root.filePath(QStringLiteral("q2"));
	writeFile(q2 + QStringLiteral("/textures/e1u1/water1.wal"), quake2Wal("e1u1/water1", 0x8, 0));

	MaterialWorkbench workbench;
	QStringList staged;
	QHash<QString, QByteArray> stagedBytes;
	QStringList shownTextures;
	MaterialWorkbenchHost host;
	host.stageFile = [&](const QByteArray& bytes, const QString& path, QString*) {
		staged << path;
		stagedBytes.insert(path, bytes);
		return true;
	};
	host.stageLump = [&](const QByteArray& bytes, const QString& name, QString*) {
		staged << QStringLiteral("lump:") + name;
		stagedBytes.insert(QStringLiteral("lump:") + name, bytes);
		return true;
	};
	host.showTexture = [&](const QString& reference) { shownTextures << reference; };
	QStringList openedMaps;
	host.openMapUse = [&](const MaterialMapUse& use, const QString& material, QString*) {
		openedMaps << use.mapPath + QLatin1Char('|') + material;
		return true;
	};
	QStringList revealed;
	host.revealInPackage = [&](const QString& path) { revealed << path; };
	QStringList openedInCode;
	host.openInCode = [&](const QString& path, int line) { openedInCode << QStringLiteral("%1:%2").arg(QDir::cleanPath(path)).arg(line); };
	QByteArray savedState;
	host.saveState = [&](const QByteArray& state) { savedState = state; };
	host.loadState = [&]() { return savedState; };
	workbench.setHost(host);
	workbench.resize(1400, 900);
	workbench.show();
	const auto idle = [&]() {
		const bool done = waitFor([&]() { return !workbench.isBusy(); });
		if (!done) {
			std::cerr << "  still busy: " << workbench.busyReason().toStdString() << std::endl;
		}
		return done;
	};
	// Without OpenGL or Vulkan the preview finishes with the reason instead of
	// a picture; everything else on the page works the same.
	const int renderSkip = slopstudio::test_support::exitCodeWithoutRenderer("material-workbench-ui-smoke");
	expect(renderSkip != 1, "SLOPSTUDIO_RENDER_REQUIRE is set, but no 3D renderer starts");
	const bool canRender = renderSkip < 0;
	const auto rendered = [&]() {
		// A playing preview always has a frame coming; a drawn one is enough.
		return waitFor([&]() {
			const bool finished = canRender ? !workbench.preview()->lastImage().isNull() : !workbench.preview()->lastResult().error.isEmpty();
			return !workbench.isBusy() && finished && (workbench.preview()->isPlaying() || !workbench.preview()->renderPending());
		});
	};

	// Scanning and choosing.
	auto archive = openPackage(q3);
	workbench.setPackage(archive, q3, QStringLiteral("q3-1"));
	expect(workbench.hasContent(), "a scanning workbench has content to show");
	expect(idle(), "the Quake III package scans");
	expect(workbench.libraryModel()->rowCount() >= 3, "the library lists the shaders", QString::number(workbench.libraryModel()->rowCount()));
	// Reading a library can be cancelled; the library read before stays, and
	// Read Again reads it.
	{
		const int rows = workbench.libraryModel()->rowCount();
		auto* scanControl = workbench.findChild<QPushButton*>(QStringLiteral("materialScanControl"));
		workbench.setPackage(archive, q3, QStringLiteral("q3-cancelled"));
		expect(workbench.busyReason() == QStringLiteral("scanning") && scanControl && scanControl->isVisible() && !scanControl->accessibleName().isEmpty(),
			"a library being read offers Cancel");
		if (scanControl) {
			scanControl->click();
		}
		// LoadingPane has no Q_OBJECT: found as a QFrame and cast.
		auto* state = static_cast<LoadingPane*>(workbench.findChild<QFrame*>(QStringLiteral("materialLibraryState")));
		expect(workbench.busyReason() != QStringLiteral("scanning") && state && state->state() == OperationState::Cancelled && state->isVisible(),
			"Cancel stops the read and says it was cancelled", workbench.busyReason());
		QCoreApplication::processEvents();
		expect(idle() && workbench.libraryModel()->rowCount() == rows && scanControl && scanControl->isVisible(),
			"the cancelled read changes nothing, and Read Again stays offered", QString::number(workbench.libraryModel()->rowCount()));
		if (scanControl) {
			scanControl->click();
		}
		expect(idle() && workbench.libraryModel()->rowCount() == rows && scanControl && !scanControl->isVisible() && state
				&& state->state() != OperationState::Cancelled,
			"Read Again reads the library");
	}
	expect(workbench.selectMaterial(QStringLiteral("textures/test/glow")), "a shader can be chosen by name");
	expect(rendered(), "the preview draws the shader");
	expect(workbench.currentTextKind() == MaterialTextKind::Quake3Shader && workbench.currentText().contains(QStringLiteral("textures/test/glow")),
		"the text editor shows the shader script");
	expect(!workbench.preview()->lastResult().fallback, "a valid shader is drawn, not the default shader");
	MaterialGraphView* graph = workbench.graphView();
	expect(hasNode(graph, QStringLiteral("stage/0/tcmod/0")) && hasNode(graph, QStringLiteral("material")), "the graph shows the stage's nodes");

	// A graph edit rewrites the text as one undo step.
	MaterialGraphEdit frequency;
	frequency.kind = MaterialGraphEditKind::SetProperty;
	frequency.node = QStringLiteral("stage/0/rgbgen");
	frequency.property = QStringLiteral("frequency");
	frequency.value = QStringLiteral("2");
	QString error;
	expect(workbench.applyGraphEdit(frequency, &error), "a property edit through the graph applies", error);
	expect(workbench.currentText().contains(QStringLiteral("rgbGen wave sin 0.5 0.5 0 2")), "the graph edit lands in the text");
	expect(workbench.hasUnsavedChanges(), "an edit marks the text unsaved");
	workbench.editor()->undo();
	QCoreApplication::processEvents();
	expect(workbench.currentText().contains(QStringLiteral("rgbGen wave sin 0.5 0.5 0 1")), "Undo takes the graph edit back");
	workbench.editor()->redo();
	QCoreApplication::processEvents();
	expect(workbench.currentText().contains(QStringLiteral("0.5 0.5 0 2")), "Redo brings it again");
	// Quick repeated changes of one property are one undo step.
	MaterialGraphEdit quick = frequency;
	quick.value = QStringLiteral("3");
	expect(workbench.applyGraphEdit(quick, &error), "a quick property change applies", error);
	quick.value = QStringLiteral("4");
	expect(workbench.applyGraphEdit(quick, &error) && workbench.currentText().contains(QStringLiteral("0.5 0.5 0 4")), "a second quick change applies", error);
	workbench.editor()->undo();
	QCoreApplication::processEvents();
	expect(workbench.currentText().contains(QStringLiteral("0.5 0.5 0 2")), "one Undo takes back quick repeated changes of a property",
		workbench.currentText());
	workbench.editor()->redo();
	QCoreApplication::processEvents();
	workbench.applyGraphEdit(frequency, &error);

	// The property panel edits the selected node.
	graph->selectNode(QStringLiteral("stage/0/tcmod/0"));
	QCoreApplication::processEvents();
	auto* field = qobject_cast<QLineEdit*>(workbench.propertyPanel()->editorFor(QStringLiteral("s")));
	expect(field != nullptr, "a tcMod scroll node offers its S speed as a field");
	if (field) {
		field->setText(QStringLiteral("0.75"));
		Q_EMIT field->editingFinished();
		QCoreApplication::processEvents();
		expect(workbench.currentText().contains(QStringLiteral("tcMod scroll 0.75 0")), "editing a property field rewrites the directive",
			workbench.currentText());
	}

	// Typing in the text rebuilds the graph.
	QString text = workbench.currentText();
	text.replace(QStringLiteral("tcMod scroll 0.75 0"), QStringLiteral("tcMod scroll 0.75 0\n\t\ttcMod scale 2 2"));
	workbench.editor()->selectAll();
	workbench.editor()->insertPlainText(text);
	expect(waitFor([&]() { return hasNode(graph, QStringLiteral("stage/0/tcmod/1")); }, 10000), "a typed tcMod appears as a node");

	// Keyboard: Delete removes the selected node; arrows walk the wires.
	graph->setFocus();
	graph->selectNode(QStringLiteral("stage/0/tcmod/1"));
	QTest::keyClick(graph, Qt::Key_Delete);
	QCoreApplication::processEvents();
	expect(!workbench.currentText().contains(QStringLiteral("tcMod scale")), "Delete in the graph removes the node's directive");
	graph->selectNode(QStringLiteral("material"));
	// Right to left the graph flows the other way, and so do the keys.
	QTest::keyClick(graph, QApplication::layoutDirection() == Qt::RightToLeft ? Qt::Key_Right : Qt::Key_Left);
	expect(graph->selectedNode().startsWith(QStringLiteral("stage/")), "the leading arrow from the output walks to a stage feeding it",
		graph->selectedNode());
	QAccessibleInterface* accessible = QAccessible::queryAccessibleInterface(graph);
	expect(accessible && accessible->role() == QAccessible::List && accessible->childCount() == graph->nodeCount(),
		"the graph is a list of its nodes to screen readers");
	if (accessible && graph->selectedIndex() >= 0) {
		QAccessibleInterface* child = accessible->child(graph->selectedIndex());
		expect(child && child->text(QAccessible::Name) == graph->nodeAccessibleName(graph->selectedIndex()) && child->state().selected,
			"the selected node is a named, selected list item");
		expect(accessible->indexOfChild(child) == graph->selectedIndex(), "nodes know their place in the list");
	}

	// Filtering by the studio query language. Typing filters after a short
	// pause, so each check waits for it.
	auto* proxy = qobject_cast<QSortFilterProxyModel*>(workbench.libraryView()->model());
	const QString textBeforeFilter = workbench.currentText();
	workbench.filterField()->setText(QStringLiteral("animated=yes kind=shader"));
	expect(proxy && waitFor([&]() { return proxy->rowCount() == 2; }, 5000), "animated=yes keeps the two animated shaders",
		proxy ? QString::number(proxy->rowCount()) : QString());
	workbench.filterField()->setText(QStringLiteral("nosuchkey=1"));
	auto* count = workbench.findChild<QLabel*>(QStringLiteral("materialLibraryCount"));
	expect(count && waitFor([&]() { return count->text().contains(QStringLiteral("nosuchkey")); }, 5000), "a key no material has is named",
		count ? count->text() : QString());
	// A filter that hides the open material leaves it open, edits and all.
	expect(workbench.currentMaterial() == QStringLiteral("textures/test/glow") && workbench.currentText() == textBeforeFilter,
		"a filter that hides the open material does not open another", workbench.currentMaterial());
	// From the Textures page: the materials that read an image.
	workbench.showMaterialsUsingImage(QStringLiteral("textures/test/glow.tga"));
	QCoreApplication::processEvents();
	expect(proxy && proxy->rowCount() == 2 && (workbench.currentMaterial() == QStringLiteral("textures/test/glow")
												   || workbench.currentMaterial() == QStringLiteral("textures/test/bad")),
		"an image lists the materials reading it", proxy ? QString::number(proxy->rowCount()) : QString());
	workbench.filterField()->clear();
	waitFor([&]() { return proxy && proxy->rowCount() == workbench.libraryModel()->rowCount(); }, 5000);
	// From the Levels page: a Quake III map names shaders without textures/.
	workbench.revealMaterial(QStringLiteral("test/anim"));
	QCoreApplication::processEvents();
	expect(workbench.currentMaterial() == QStringLiteral("textures/test/anim"), "a map's texture name finds its shader",
		workbench.currentMaterial());

	// A shader the engine drops is drawn as its fallback, with the reason.
	workbench.selectMaterial(QStringLiteral("textures/test/bad"));
	expect(rendered(), "the rejected shader renders");
	expect(workbench.preview()->lastResult().fallback, "Quake III's default shader stands in for a dropped shader");
	expect(workbench.problemsList()->topLevelItemCount() > 0, "the problems list explains it");

	// Staging a package script.
	workbench.selectMaterial(QStringLiteral("textures/test/glow"));
	expect(idle(), "back to the glow shader");
	staged.clear();
	expect(workbench.save(&error), "saving a package script stages it", error);
	expect(staged.contains(QStringLiteral("scripts/test.shader")) && stagedBytes.value(QStringLiteral("scripts/test.shader")).contains("0.5 0.5 0 2"),
		"the staged script holds the edits", staged.join(QLatin1Char(',')));
	expect(!workbench.hasUnsavedChanges(), "after saving nothing is unsaved");

	// Engine View choices are kept, and the menu shows choices made elsewhere.
	{
		auto* engineView = workbench.findChild<QToolButton*>(QStringLiteral("materialEngineView"));
		QMenu* menu = engineView ? engineView->menu() : nullptr;
		const auto actionNamed = [&](const QString& text) -> QAction* {
			if (!menu) {
				return nullptr;
			}
			Q_EMIT menu->aboutToShow();
			for (QAction* action : menu->actions()) {
				if (action->text() == text) {
					return action;
				}
			}
			return nullptr;
		};
		QAction* overbright = actionNamed(QStringLiteral("Overbright Display"));
		expect(overbright != nullptr, "the Engine View menu offers Overbright Display for a Quake III shader");
		if (overbright) {
			const bool was = overbright->isChecked();
			savedState.clear();
			overbright->trigger();
			const QByteArray wanted = was ? QByteArrayLiteral("\"overbright\":false") : QByteArrayLiteral("\"overbright\":true");
			expect(waitFor([&]() { return savedState.contains(wanted); }, 5000), "an Engine View choice is saved with the page's state",
				QString::fromUtf8(savedState));
		}
		MaterialRenderOptions options = workbench.preview()->renderOptions();
		options.checker = !options.checker;
		workbench.preview()->setRenderOptions(options);
		QAction* checker = actionNamed(QStringLiteral("Checkerboard Behind"));
		expect(checker && checker->isChecked() == options.checker, "the Engine View menu shows a choice made in Preview Settings");
		options.checker = !options.checker;
		workbench.preview()->setRenderOptions(options);
	}

	// New materials from templates.
	expect(workbench.addMaterialFromTemplate(QStringLiteral("q3-glow"), QStringLiteral("textures/test/lamp"), QString(), &error),
		"a template adds a material", error);
	expect(workbench.currentMaterial() == QStringLiteral("textures/test/lamp") && workbench.currentText().contains(QStringLiteral("textures/test/lamp")),
		"the new material is selected in the text");
	expect(!workbench.addMaterialFromTemplate(QStringLiteral("q3-glow"), QStringLiteral("textures/test/lamp"), QString(), &error),
		"a name the script already defines is refused");
	expect(!workbench.addMaterialFromTemplate(QStringLiteral("q3-glow"), QStringLiteral("textures/test/two words"), QString(), &error) && !error.isEmpty(),
		"a name that does not read back as one name is refused", error);
	workbench.revert();

	// A loose script saves in place.
	const QString loose = root.filePath(QStringLiteral("loose/scripts/mine.shader"));
	writeFile(loose, kShaders);
	expect(workbench.openScript(loose, &error), "a loose script opens", error);
	expect(idle(), "the loose script is read with the package");
	expect(workbench.currentDocumentTitle().contains(QStringLiteral("mine.shader")), "the loose script's own definitions are shown",
		workbench.currentDocumentTitle());
	MaterialGraphEdit blend;
	blend.kind = MaterialGraphEditKind::SetProperty;
	blend.node = QStringLiteral("stage/0");
	blend.property = QStringLiteral("blend");
	blend.value = QStringLiteral("add");
	if (workbench.currentMaterial() != QStringLiteral("textures/test/glow")) {
		workbench.selectMaterial(QStringLiteral("textures/test/glow"));
		idle();
	}
	expect(workbench.applyGraphEdit(blend, &error), "the stage's blend can be set from the graph", error);
	expect(workbench.save(&error), "the loose script saves", error);
	expect(readFile(loose).contains("blendFunc GL_ONE GL_ONE") || readFile(loose).contains("blendFunc add"), "the file on disk has the new blend",
		QString::fromUtf8(readFile(loose)));

	// Saved from Code meanwhile: Save here asks before replacing that version, and Cancel keeps it.
	expect(idle(), "the saved loose script is read again");
	const QByteArray codeVersion = readFile(loose) + "// saved from Code\n";
	writeFile(loose, codeVersion);
	MaterialGraphEdit filterBlend = blend;
	filterBlend.value = QStringLiteral("filter");
	bool asked = false;
	expect(workbench.applyGraphEdit(filterBlend, &error), "an edit after the file changed on disk", error);
	answerNextMessageBox(QStringLiteral("materialSaveConflict"), QString(), &asked);
	expect(!workbench.save(&error) && asked && readFile(loose) == codeVersion && workbench.hasUnsavedChanges(),
		"Save asks when the file changed on disk, and Cancel keeps the disk file and the edits", error);
	asked = false;
	error.clear();
	answerNextMessageBox(QStringLiteral("materialSaveConflict"), QStringLiteral("overwriteMaterialScript"), &asked);
	const bool overwritten = workbench.save(&error);
	expect(asked, "Save asks again while the file on disk differs");
	expect(overwritten && !readFile(loose).contains("saved from Code"), "Overwrite replaces the version saved elsewhere", error);
	expect(idle(), "the loose script is read again after saving");
	// Reload shows the file as it is now; the edits made here are an Undo away.
	writeFile(loose, codeVersion);
	expect(workbench.applyGraphEdit(blend, &error), "another edit after the file changed on disk", error);
	asked = false;
	answerNextMessageBox(QStringLiteral("materialSaveConflict"), QStringLiteral("reloadMaterialScript"), &asked);
	expect(!workbench.save(&error) && asked && readFile(loose) == codeVersion && workbench.currentText().contains(QStringLiteral("saved from Code"))
			&& !workbench.hasUnsavedChanges(),
		"Reload takes the disk version and leaves nothing unsaved", workbench.currentText());
	expect(idle(), "the reloaded script is read again");
	// A save elsewhere (Code) reaches an untouched text without a rescan by hand.
	writeFile(loose, codeVersion + "// saved from Code again\n");
	workbench.noteFileChanged(loose);
	expect(idle() && workbench.currentText().contains(QStringLiteral("saved from Code again")) && !workbench.hasUnsavedChanges(),
		"a file saved from Code is read again into an untouched text", workbench.currentText());
	// Open Script in Code asks to save or discard the edits first.
	expect(workbench.applyGraphEdit(filterBlend, &error), "an edit before opening the script in Code", error);
	asked = false;
	answerNextMessageBox(QStringLiteral("materialOpenInCodeUnsaved"), QString(), &asked);
	workbench.openScriptInCode();
	expect(asked && openedInCode.isEmpty() && workbench.hasUnsavedChanges(), "Cancel opens nothing in Code and keeps the edits");
	asked = false;
	answerNextMessageBox(QStringLiteral("materialOpenInCodeUnsaved"), QStringLiteral("saveMaterialThenOpenInCode"), &asked);
	workbench.openScriptInCode();
	expect(asked && openedInCode.size() == 1 && openedInCode.first().startsWith(QDir::cleanPath(loose)) && !workbench.hasUnsavedChanges()
			&& (readFile(loose).contains("GL_DST_COLOR") || readFile(loose).contains("blendFunc filter")),
		"Save and Open writes the edits first, then opens the file in Code", openedInCode.join(QLatin1Char(' ')) + QLatin1Char('\n') + QString::fromUtf8(readFile(loose)));
	expect(idle(), "the saved script is read again");

	// A CRLF script in Latin-1 (and one in UTF-8 with a byte order mark)
	// opens unmodified, is browsed without parsing it again, and saves with
	// its own line endings and encoding; Revert leaves it unmodified.
	{
		// Names of their own, so the library shows these scripts' definitions
		// rather than the package's of the same name.
		const auto crlf = [](const QByteArray& folder, QByteArray bytes) {
			return bytes.replace("textures/test/glow\n", "textures/" + folder + "/glow\n").replace("textures/test/anim\n", "textures/" + folder + "/anim\n")
				.replace("textures/test/bad\n", "textures/" + folder + "/bad\n").replace("\n", "\r\n");
		};
		const auto onlyCrlf = [](const QByteArray& bytes) { return bytes.count("\r\n") > 0 && bytes.count("\r\n") == bytes.count('\n'); };
		const QString latin1 = root.filePath(QStringLiteral("loose/scripts/latin1.shader"));
		const QString crlfGlow = QStringLiteral("textures/crlf/glow");
		writeFile(latin1, crlf("crlf", QByteArray("// caf\xe9 au lait\n") + kShaders));
		expect(workbench.openScript(latin1, &error) && idle(), "a CRLF Latin-1 script opens", error);
		workbench.selectMaterial(crlfGlow);
		idle();
		expect(!workbench.hasUnsavedChanges() && workbench.currentDocumentTitle().contains(QStringLiteral("latin1.shader"))
				&& workbench.currentText().contains(QStringLiteral("café")) && !workbench.currentText().contains(QLatin1Char('\r')),
			"a CRLF Latin-1 script opens unmodified, decoded as Latin-1", workbench.currentDocumentTitle() + QLatin1Char('|') + workbench.currentText().left(80));
		const int parses = workbench.scriptParseCount();
		workbench.selectMaterial(QStringLiteral("textures/crlf/anim"));
		idle();
		workbench.selectMaterial(crlfGlow);
		idle();
		expect(workbench.scriptParseCount() == parses && !workbench.hasUnsavedChanges() && workbench.currentDocumentTitle().contains(QStringLiteral("latin1.shader")),
			"browsing an unchanged CRLF script does not parse it again", QString::number(workbench.scriptParseCount() - parses));
		expect(workbench.applyGraphEdit(blend, &error) && workbench.hasUnsavedChanges(), "a CRLF script can be edited", error);
		workbench.revert();
		QCoreApplication::processEvents();
		expect(!workbench.hasUnsavedChanges(), "Revert leaves a CRLF script unmodified");
		expect(workbench.applyGraphEdit(blend, &error) && workbench.hasUnsavedChanges(), "a CRLF script can be edited again",
			error + QLatin1Char('|') + workbench.currentMaterial() + QLatin1Char('|') + workbench.currentText().left(300));
		const QString edited = workbench.currentText();
		expect(workbench.save(&error) && !workbench.hasUnsavedChanges(), "a CRLF Latin-1 script saves", error);
		const QByteArray saved = readFile(latin1);
		expect(QString::fromLatin1(saved).replace(QStringLiteral("\r\n"), QStringLiteral("\n")) == edited, "the saved script is the edited text",
			workbench.currentDocumentTitle() + QLatin1Char('|') + edited);
		expect(onlyCrlf(saved) && saved.contains("// caf\xe9 au lait\r\n") && (saved.contains("blendFunc GL_ONE GL_ONE") || saved.contains("blendFunc add")),
			"the saved script keeps CRLF line endings and Latin-1",
			QStringLiteral("%1 CRLF, %2 LF: ").arg(saved.count("\r\n")).arg(saved.count('\n')) + QString::fromLatin1(saved.toPercentEncoding(" /{}\t")));
		expect(idle() && !workbench.hasUnsavedChanges(), "the saved CRLF script is read again unmodified");

		const QString bom = root.filePath(QStringLiteral("loose/scripts/bom.shader"));
		writeFile(bom, QByteArray("\xEF\xBB\xBF") + crlf("bom", QByteArray(kShaders)));
		expect(workbench.openScript(bom, &error) && idle(), "a CRLF UTF-8 script with a byte order mark opens", error);
		workbench.selectMaterial(QStringLiteral("textures/bom/glow"));
		idle();
		expect(!workbench.hasUnsavedChanges() && workbench.currentDocumentTitle().contains(QStringLiteral("bom.shader")), "a script with a byte order mark opens unmodified",
			workbench.currentDocumentTitle());
		expect(workbench.applyGraphEdit(blend, &error) && workbench.save(&error), "a script with a byte order mark saves", error);
		const QByteArray savedBom = readFile(bom);
		expect(savedBom.startsWith("\xEF\xBB\xBF") && !savedBom.mid(3).contains("\xEF\xBB\xBF") && onlyCrlf(savedBom),
			"the saved script keeps its byte order mark and CRLF line endings", QString::fromUtf8(savedBom.left(80)));
		expect(idle(), "the saved script with a byte order mark is read again");
	}

	// Doom 3: interactions, and expressions as nodes.
	auto doom3 = openPackage(d3);
	workbench.setPackage(doom3, d3, QStringLiteral("d3-1"));
	expect(idle(), "the Doom 3 folder scans");
	expect(workbench.selectMaterial(QStringLiteral("textures/test/pulse")), "a Doom 3 material can be chosen");
	expect(rendered(), "the Doom 3 material renders");
	expect(workbench.currentTextKind() == MaterialTextKind::Doom3Material, "Doom 3 text is a material decl");
	MaterialGraphEdit wrap;
	wrap.kind = MaterialGraphEditKind::WrapExpression;
	wrap.node = QStringLiteral("stage/0/color/red/e");
	wrap.value = QStringLiteral("multiply");
	expect(workbench.applyGraphEdit(wrap, &error), "an expression can be wrapped in an operator", error);
	expect(workbench.currentText().contains(QStringLiteral("pulseTable[ time ] * ")) || workbench.currentText().contains(QStringLiteral("* ")),
		"the wrapped expression is written back", workbench.currentText());

	// Doom: animations as SWANTBLS, staged as Boom lumps.
	auto doom = openPackage(wad);
	workbench.setPackage(doom, wad, QStringLiteral("wad-1"));
	expect(idle(), "the Doom WAD scans");
	// The Doom 3 edit waits under its own package, unsaved; it is never
	// staged into the WAD. (The shell asks about it before another package
	// opens; here it is thrown away.)
	expect(workbench.unsavedTextTitles().contains(QStringLiteral("materials/test.mtr")), "the Doom 3 edit waits for its package",
		workbench.unsavedTextTitles().join(QLatin1Char(',')));
	workbench.discardUnsavedChanges();
	expect(!workbench.hasUnsavedChanges(), "Discard leaves nothing unsaved");
	expect(workbench.selectMaterial(QStringLiteral("NUKAGE1")), "a Doom flat can be chosen");
	expect(workbench.currentTextKind() == MaterialTextKind::DoomSwantbls, "Doom animations are edited as SWANTBLS text");
	MaterialGraphEdit tics;
	tics.kind = MaterialGraphEditKind::SetProperty;
	tics.node = QStringLiteral("animation");
	tics.property = QStringLiteral("tics");
	tics.value = QStringLiteral("4");
	expect(workbench.applyGraphEdit(tics, &error), "the animation's speed is a property", error);
	expect(workbench.currentText().simplified().contains(QStringLiteral("4 NUKAGE3 NUKAGE1")), "the range's speed changes in the table");
	staged.clear();
	expect(workbench.save(&error), "saving Doom tables stages lumps", error);
	expect(staged.contains(QStringLiteral("lump:ANIMATED")) && staged.contains(QStringLiteral("lump:SWITCHES")), "ANIMATED and SWITCHES are staged",
		staged.join(QLatin1Char(',')));

	// A Doom wall and flat of one name: the slot picks which one opens, and
	// the open one stays itself across a rescan.
	{
		const QString sameWad = root.filePath(QStringLiteral("same.wad"));
		writeFile(sameWad, doomSameNameFixture());
		workbench.setPackage(openPackage(sameWad), sameWad, QStringLiteral("same-1"));
		expect(idle(), "the WAD with a wall and a flat of one name scans");
		const auto openKind = [&]() { return workbench.currentDefinition().kind; };
		expect(workbench.selectMaterial(QStringLiteral("SAME"), QStringLiteral("doom-wall")) && idle() && openKind() == QStringLiteral("doom-wall"),
			"a sidedef's name opens the wall", openKind());
		expect(workbench.selectMaterial(QStringLiteral("SAME"), QStringLiteral("doom-flat")) && idle() && openKind() == QStringLiteral("doom-flat"),
			"a sector's name opens the flat of the same name", openKind());
		workbench.setPackage(openPackage(sameWad), sameWad, QStringLiteral("same-2"));
		expect(idle() && workbench.currentMaterial() == QStringLiteral("SAME") && openKind() == QStringLiteral("doom-flat"),
			"the open flat stays the flat when the package is read again", openKind());
		workbench.revealMaterial(QStringLiteral("SAME"), {}, QStringLiteral("doom-wall"));
		expect(idle() && openKind() == QStringLiteral("doom-wall"), "Reveal Material for a sidedef opens the wall", openKind());
	}

	// Quake II: the WAL header as .wal_json.
	auto quake2 = openPackage(q2);
	workbench.setPackage(quake2, q2, QStringLiteral("q2-1"));
	expect(idle(), "the Quake II folder scans");
	expect(workbench.selectMaterial(QStringLiteral("e1u1/water1")), "a WAL can be chosen");
	expect(workbench.currentTextKind() == MaterialTextKind::Quake2WalJson, "a WAL header is edited as .wal_json");
	expect(rendered(), "the warped WAL renders");

	// Whole definitions: duplicate, rename through the material node's name,
	// delete; each one undo step in the text.
	workbench.setPackage(archive, q3, QStringLiteral("q3-defs"));
	expect(idle(), "the Quake III package scans for definition edits");
	workbench.selectMaterial(QStringLiteral("textures/test/glow"));
	expect(idle(), "the glow shader loads for definition edits");
	expect(workbench.duplicateCurrentMaterial(QStringLiteral("textures/test/glow_copy"), &error), "a material can be duplicated", error);
	expect(workbench.currentMaterial() == QStringLiteral("textures/test/glow_copy") && workbench.currentText().contains(QStringLiteral("textures/test/glow\n"))
			&& workbench.currentText().contains(QStringLiteral("textures/test/glow_copy\n")),
		"the copy follows the original and is selected", workbench.currentMaterial());
	MaterialGraphEdit renaming;
	renaming.kind = MaterialGraphEditKind::SetProperty;
	renaming.node = QStringLiteral("material");
	renaming.property = QStringLiteral("name");
	renaming.value = QStringLiteral("textures/test/glow_renamed");
	expect(workbench.applyGraphEdit(renaming, &error), "the material node's name renames it", error);
	expect(workbench.currentMaterial() == QStringLiteral("textures/test/glow_renamed") && !workbench.currentText().contains(QStringLiteral("glow_copy")),
		"the rename keeps the material selected under its new name", workbench.currentMaterial());
	expect(!workbench.renameCurrentMaterial(QStringLiteral("textures/test/glow"), &error), "a rename onto another definition's name is refused");
	expect(!workbench.renameCurrentMaterial(QStringLiteral("textures/test/bad name"), &error) && !error.isEmpty(), "a rename to a name the script cannot hold is refused",
		error);
	expect(workbench.deleteCurrentMaterial(&error), "a material can be deleted", error);
	expect(!workbench.currentText().contains(QStringLiteral("glow_renamed")) && !workbench.currentMaterial().isEmpty(),
		"deleting removes the definition and selects another", workbench.currentMaterial());
	workbench.editor()->undo();
	QCoreApplication::processEvents();
	expect(workbench.currentText().contains(QStringLiteral("glow_renamed")), "Undo brings the deleted definition back");
	workbench.revert();
	idle();

	// Undoing a rename or a copy follows the definition back to the name the
	// text has, so the next edit applies to it.
	{
		const QString glow = QStringLiteral("textures/test/glow");
		workbench.selectMaterial(glow);
		idle();
		expect(workbench.renameCurrentMaterial(QStringLiteral("textures/test/glow_moved"), &error), "a material can be renamed", error);
		workbench.editor()->undo();
		expect(waitFor([&]() { return workbench.currentMaterial() == glow; }, 10000), "Undo of a rename follows the material back to its old name",
			workbench.currentMaterial());
		expect(workbench.applyGraphEdit(frequency, &error), "a property edit after undoing a rename applies", error);
		workbench.editor()->undo();
		workbench.editor()->redo();
		expect(waitFor([&]() { return workbench.currentMaterial() == glow; }, 10000), "the material stays itself across Undo and Redo of an edit");
		workbench.revert();
		idle();
		expect(workbench.duplicateCurrentMaterial(QStringLiteral("textures/test/glow_twin"), &error), "a material can be copied", error);
		workbench.editor()->undo();
		expect(waitFor([&]() { return workbench.currentMaterial() == glow; }, 10000), "Undo of a copy goes back to the original",
			workbench.currentMaterial());
		expect(workbench.applyGraphEdit(frequency, &error), "a property edit after undoing a copy applies", error);
		workbench.revert();
		idle();
		// A graph edit reuses the last parse of the text: one parse each (the
		// one that reads the edited text), not two.
		const int parses = workbench.scriptParseCount();
		MaterialGraphEdit step = frequency;
		step.value = QStringLiteral("3");
		expect(workbench.applyGraphEdit(step, &error), "a first property edit", error);
		step.value = QStringLiteral("4");
		expect(workbench.applyGraphEdit(step, &error), "a second property edit", error);
		expect(workbench.scriptParseCount() - parses == 2, "each graph edit parses the script once", QString::number(workbench.scriptParseCount() - parses));
		workbench.revert();
		idle();
	}

	// Save All: two texts with unsaved changes, both staged.
	workbench.selectMaterial(QStringLiteral("textures/test/glow"));
	idle();
	expect(workbench.applyGraphEdit(frequency, &error), "an edit before Save All", error);
	expect(workbench.addMaterialFromTemplate(QStringLiteral("d3-standard"), QStringLiteral("textures/test/panel2"), QString(), &error),
		"a Doom 3 template starts a second text", error);
	// A Quake III template from the Doom 3 text starts a new shader script;
	// a second Doom 3 template joins the new Doom 3 script rather than start
	// another one at the same path.
	expect(workbench.addMaterialFromTemplate(QStringLiteral("q3-glow"), QStringLiteral("textures/test/lamp2"), QString(), &error),
		"a Quake III template from a Doom 3 text starts a new script", error);
	expect(workbench.addMaterialFromTemplate(QStringLiteral("d3-standard"), QStringLiteral("textures/test/panel3"), QString(), &error),
		"a second Doom 3 template is added", error);
	expect(workbench.currentText().contains(QStringLiteral("textures/test/panel2")) && workbench.currentText().contains(QStringLiteral("textures/test/panel3")),
		"the second Doom 3 template joins the new Doom 3 script", workbench.currentText());
	expect(workbench.unsavedTextTitles().size() == 3, "three texts wait to be saved", workbench.unsavedTextTitles().join(QLatin1Char(',')));
	staged.clear();
	expect(workbench.saveAll(&error), "Save All saves every changed text", error);
	expect(staged.contains(QStringLiteral("scripts/test.shader")) && staged.contains(QStringLiteral("materials/slopstudio.mtr")) && !workbench.hasUnsavedChanges(),
		"both texts are staged and nothing is left unsaved", staged.join(QLatin1Char(',')));
	expect(stagedBytes.value(QStringLiteral("materials/slopstudio.mtr")).contains("textures/test/panel2")
			&& stagedBytes.value(QStringLiteral("materials/slopstudio.mtr")).contains("textures/test/panel3")
			&& staged.count(QStringLiteral("materials/slopstudio.mtr")) == 1,
		"both Doom 3 templates are staged in one script, not one over the other", staged.join(QLatin1Char(',')));
	expect(staged.contains(QStringLiteral("scripts/slopstudio.shader")) && stagedBytes.value(QStringLiteral("scripts/slopstudio.shader")).contains("textures/test/lamp2"),
		"the new shader script is staged with its material", staged.join(QLatin1Char(',')));

	// Problems of the whole package.
	workbench.setWholePackageProblems(true);
	bool listsBad = false;
	for (int row = 0; row < workbench.problemsList()->topLevelItemCount(); ++row) {
		listsBad = listsBad || workbench.problemsList()->topLevelItem(row)->text(2).startsWith(QStringLiteral("textures/test/bad:"));
	}
	expect(listsBad, "the whole package's problems name their material");
	workbench.setWholePackageProblems(false);

	// The Maps tab: the maps that use the material, opened in Levels.
	writeFile(q3 + QStringLiteral("/maps/test.map"),
		"{\n\"classname\" \"worldspawn\"\n{\n( 0 0 0 ) ( 1 0 0 ) ( 0 1 0 ) test/glow 0 0 0 0.5 0.5 0 0 0\n"
		"( 0 0 0 ) ( 0 1 0 ) ( 0 0 1 ) test/glow 0 0 0 0.5 0.5 0 0 0\n}\n}\n");
	auto withMap = openPackage(q3);
	workbench.setPackage(withMap, q3, QStringLiteral("q3-maps"));
	expect(idle(), "the package with a map scans");
	workbench.selectMaterial(QStringLiteral("textures/test/glow"));
	idle();
	workbench.showMapUses();
	// Reading the maps is counted with the window's work (the status bar's
	// Activity ring) and turns a ring beside the summary.
	auto* mapsBusy = workbench.findChild<BusyIndicator*>(QStringLiteral("materialMapsBusy"));
	expect(workbench.usageScanning() && studioWorkTracker().activeCount() > 0 && mapsBusy && mapsBusy->isActive(),
		"reading the maps shows as work in progress", QString::number(studioWorkTracker().activeCount()));
	expect(waitFor([&]() { return !workbench.usageScanning() && workbench.usage(); }), "the maps are read in the background");
	expect(mapsBusy && !mapsBusy->isActive() && !studioWorkTracker().activeLabels().contains(QStringLiteral("Reading maps for material uses")),
		"the work ends with the reading", studioWorkTracker().activeLabels().join(QLatin1Char(',')));
	QTreeWidget* maps = workbench.mapsList();
	expect(maps->topLevelItemCount() == 1 && maps->topLevelItem(0)->text(0) == QStringLiteral("maps/test.map") && maps->topLevelItem(0)->text(1) == QStringLiteral("2"),
		"the Maps tab lists the map and its uses", maps->topLevelItemCount() > 0 ? maps->topLevelItem(0)->text(0) + QLatin1Char(' ') + maps->topLevelItem(0)->text(1) : QString());
	if (maps->topLevelItemCount() > 0) {
		Q_EMIT maps->itemActivated(maps->topLevelItem(0), 0);
		expect(openedMaps.contains(QStringLiteral("maps/test.map|textures/test/glow")), "Enter on a map opens it in Levels for the material",
			openedMaps.join(QLatin1Char(',')));
	}

	// Base packages: the Quake III folder beneath a mod; base materials are
	// read only, and Override in Package copies one into the mod.
	const QString mod = root.filePath(QStringLiteral("mod"));
	writeFile(mod + QStringLiteral("/scripts/mod.shader"), "textures/mod/lamp\n{\n\t{\n\t\tmap textures/test/glow.tga\n\t}\n}\n");
	workbench.setBasePackages({q3});
	workbench.setPackage(openPackage(mod), mod, QStringLiteral("mod-1"));
	expect(idle(), "the mod scans over its base package");
	expect(workbench.selectMaterial(QStringLiteral("textures/test/glow")) && idle(), "a base material is listed");
	expect(workbench.currentIsBase() && workbench.editor()->isReadOnly() && workbench.currentDocumentTitle().contains(QStringLiteral("read only")),
		"a base material's script is shown read only", workbench.currentDocumentTitle());
	expect(!workbench.applyGraphEdit(frequency, &error), "a base material is not edited in place");
	expect(workbench.overrideInPackage(&error), "Override in Package copies the base material", error);
	expect(workbench.currentDocumentTitle().contains(QStringLiteral("zz_slopstudio_overrides")) && !workbench.editor()->isReadOnly()
			&& workbench.currentText().contains(QStringLiteral("textures/test/glow")),
		"the copy is in a script the game reads after the base scripts", workbench.currentDocumentTitle());
	// The core rule (material_override.h) refuses a second copy into the same
	// script, as `material override` does.
	expect(!workbench.overrideInPackage(&error) && error.contains(QStringLiteral("already defines")), "a second override of the same material is refused",
		error);
	staged.clear();
	expect(workbench.save(&error) && staged.contains(QStringLiteral("scripts/zz_slopstudio_overrides.shader")), "the override is staged into the mod", error);
	workbench.selectMaterial(QStringLiteral("textures/mod/lamp"));
	expect(idle() && !workbench.currentIsBase(), "the mod's own material is not base");
	if (canRender) {
		expect(rendered() && !workbench.preview()->lastResult().fallback, "the mod's material draws with the base package's image");
		const QString exported = root.filePath(QStringLiteral("export.png"));
		expect(workbench.exportPreview(exported, 1, QSize(64, 64), &error) && QImage(exported).size() == QSize(64, 64), "the preview exports to PNG",
			error);
		// Written through a temporary file: a write that fails leaves nothing.
		const QString nowhere = root.filePath(QStringLiteral("missing-folder/export.png"));
		error.clear();
		expect(!workbench.exportPreview(nowhere, 1, QSize(64, 64), &error) && error.contains(QStringLiteral("export.png")) && !QFileInfo::exists(nowhere),
			"an export that cannot be written says why and leaves no file", error);
		// A sheet of 16 frames of 64 pixels is a 4 x 4 grid.
		const QString sheet = root.filePath(QStringLiteral("sheet.png"));
		expect(workbench.exportPreview(sheet, 16, QSize(64, 64), &error) && QImage(sheet).size() == QSize(256, 256), "an animation sheet exports as a grid",
			error);
		// In the background, with the preview covered while it draws.
		const QString background = root.filePath(QStringLiteral("background.png"));
		workbench.exportPreviewInBackground(background, 4, QSize(32, 32));
		expect(workbench.exportRunning() || QFileInfo::exists(background), "a background export starts");
		expect(waitFor([&]() { return !workbench.exportRunning(); }) && QImage(background).size() == QSize(64, 64),
			"a background export writes its sheet", QString::number(QImage(background).width()));
		// The image changes in the package beneath: the preview reads it again
		// even though the material and its references did not change.
		const QImage before = workbench.preview()->lastImage();
		writeFile(q3 + QStringLiteral("/textures/test/glow.tga"), tga(qRgb(20, 220, 40), qRgb(20, 220, 40)));
		workbench.setPackage(openPackage(mod), mod, QStringLiteral("mod-2"));
		expect(idle() && workbench.currentMaterial() == QStringLiteral("textures/mod/lamp") && rendered(), "the mod scans again");
		expect(workbench.preview()->lastImage() != before, "the preview shows the new image after the package changed");
		writeFile(q3 + QStringLiteral("/textures/test/glow.tga"), tga(qRgb(255, 200, 80), qRgb(30, 20, 10)));
	}
	workbench.setBasePackages({});

	// A loose script with no package reads base package images in the game's
	// order: the last base package (the highest) first.
	{
		const QString low = root.filePath(QStringLiteral("base-low"));
		const QString high = root.filePath(QStringLiteral("base-high"));
		writeFile(low + QStringLiteral("/textures/order/prio.tga"), tga(qRgb(255, 0, 0), qRgb(255, 0, 0), 16));
		writeFile(high + QStringLiteral("/textures/order/prio.tga"), tga(qRgb(0, 255, 0), qRgb(0, 255, 0), 32));
		const QString orderScript = root.filePath(QStringLiteral("order/scripts/order.shader"));
		writeFile(orderScript, "textures/order/prio\n{\n\t{\n\t\tmap textures/order/prio.tga\n\t}\n}\n");
		MaterialWorkbench ordered;
		ordered.resize(900, 700);
		ordered.show();
		ordered.setBasePackages({low, high});
		expect(ordered.openScript(orderScript, &error), "a loose script opens over two base packages", error);
		const auto orderedIdle = [&]() { return waitFor([&]() { return !ordered.isBusy(); }); };
		expect(orderedIdle() && ordered.selectMaterial(QStringLiteral("textures/order/prio")) && orderedIdle(), "the loose script's material is chosen");
		ordered.editorTabs()->setCurrentIndex(2);
		QCoreApplication::processEvents();
		QString size;
		for (int row = 0; row < ordered.imagesList()->topLevelItemCount(); ++row) {
			if (ordered.imagesList()->topLevelItem(row)->text(0).contains(QStringLiteral("textures/order/prio"))) {
				size = ordered.imagesList()->topLevelItem(row)->text(2);
			}
		}
		expect(size == QStringLiteral("32 x 32"), "the image comes from the highest base package", size);
	}

	// The find bar on the Text tab.
	workbench.editorTabs()->setCurrentIndex(1);
	QCoreApplication::processEvents();
	expect(workbench.findBar() != nullptr, "the Text tab has a find bar");
	// Save, Revert, New Material and More belong to the document: they show
	// on every tab, not only on Nodes.
	for (const QString& name : {QStringLiteral("materialSave"), QStringLiteral("materialRevert"), QStringLiteral("materialNew"), QStringLiteral("materialMore")}) {
		auto* button = workbench.findChild<QToolButton*>(name);
		expect(button && button->isVisible(), "the document's actions show on the Text tab", name);
	}

	// The view state is kept between sessions.
	workbench.libraryFilter()->setOrder(MaterialLibraryFilter::Order::Name);
	const QByteArray state = workbench.saveState();
	MaterialWorkbench restored;
	MaterialWorkbenchHost restoredHost;
	restoredHost.loadState = [state]() { return state; };
	restored.setHost(restoredHost);
	expect(restored.libraryFilter()->order() == MaterialLibraryFilter::Order::Name, "a new workbench takes the saved library order");

	// Texts belong to their package; the open text keeps its undo history and
	// place across switches; the library, export, settings and lanes behave.
	{
		const QString otherQ3 = root.filePath(QStringLiteral("q3b"));
		writeFile(otherQ3 + QStringLiteral("/textures/test/glow.tga"), tga(qRgb(10, 10, 200), qRgb(10, 10, 60)));
		writeFile(otherQ3 + QStringLiteral("/scripts/test.shader"), "textures/test/glow\n{\n\t{\n\t\tmap textures/test/glow.tga\n\t}\n}\n");
		const std::shared_ptr<PackageArchive> providedBase = openPackage(q3);
		MaterialWorkbench second;
		QStringList secondStaged;
		int baseAsked = 0;
		MaterialWorkbenchHost secondHost;
		secondHost.stageFile = [&](const QByteArray&, const QString& path, QString*) {
			secondStaged << path;
			return true;
		};
		// The studio's own copy of a base package is used, not read again.
		secondHost.baseReader = [&](const QString& path) -> std::shared_ptr<const PackageArchiveReader> {
			++baseAsked;
			return QFileInfo(path).absoluteFilePath().compare(QFileInfo(q3).absoluteFilePath(), Qt::CaseInsensitive) == 0 ? providedBase : nullptr;
		};
		second.setHost(secondHost);
		second.resize(1200, 800);
		second.show();
		const auto secondIdle = [&]() {
			const bool done = waitFor([&]() { return !second.isBusy(); });
			if (!done) {
				std::cerr << "  second still busy: " << second.busyReason().toStdString() << std::endl;
			}
			return done;
		};

		second.setPackage(openPackage(q3), q3, QStringLiteral("e2-a1"));
		expect(secondIdle() && second.selectMaterial(QStringLiteral("textures/test/glow")) && secondIdle(), "the first package opens");
		// Browsing an untouched script reuses the library's parse.
		const int parses = second.scriptParseCount();
		second.selectMaterial(QStringLiteral("textures/test/anim"));
		second.selectMaterial(QStringLiteral("textures/test/bad"));
		secondIdle();
		expect(second.scriptParseCount() == parses, "browsing an unchanged script does not parse it again",
			QString::number(second.scriptParseCount() - parses));
		// Highlighting the problems does not count as a change to parse.
		for (int round = 0; round < 5; ++round) {
			QCoreApplication::processEvents();
		}
		expect(second.busyReason() != QStringLiteral("parsing") && !second.hasUnsavedChanges(), "highlighting alone does not parse or modify the text",
			second.busyReason());
		second.selectMaterial(QStringLiteral("textures/test/glow"));
		secondIdle();
		expect(second.applyGraphEdit(frequency, &error) && second.currentText().contains(QStringLiteral("0.5 0.5 0 2")), "an edit in the first package", error);

		second.setPackage(openPackage(otherQ3), otherQ3, QStringLiteral("e2-b1"));
		expect(secondIdle(), "the second package scans");
		second.selectMaterial(QStringLiteral("textures/test/glow"));
		secondIdle();
		expect(!second.currentText().contains(QStringLiteral("rgbGen wave")), "the second package's script shows its own text, not the first package's edit",
			second.currentText());
		expect(second.hasUnsavedChanges() && second.unsavedTextTitles().contains(QStringLiteral("scripts/test.shader")),
			"the first package's edit waits, unsaved", second.unsavedTextTitles().join(QLatin1Char(',')));
		secondStaged.clear();
		expect(!second.saveAll(&error) && secondStaged.isEmpty(), "Save All does not stage the first package's text into the second",
			secondStaged.join(QLatin1Char(',')) + QLatin1Char(' ') + error);
		// Ctrl+S on the unchanged text stages nothing and points at Save All.
		for (QShortcut* shortcut : second.findChildren<QShortcut*>()) {
			if (shortcut->key() == QKeySequence(QKeySequence::Save)) {
				Q_EMIT shortcut->activated();
			}
		}
		expect(secondStaged.isEmpty(), "Ctrl+S on an unchanged text stages nothing", secondStaged.join(QLatin1Char(',')));

		// Back in the first package: the edit is there, and Undo still reaches it.
		second.setPackage(openPackage(q3), q3, QStringLiteral("e2-a2"));
		expect(secondIdle(), "the first package scans again");
		second.selectMaterial(QStringLiteral("textures/test/glow"));
		secondIdle();
		expect(second.currentText().contains(QStringLiteral("0.5 0.5 0 2")), "back in the first package its edit is there", second.currentText());
		second.editor()->undo();
		QCoreApplication::processEvents();
		expect(second.currentText().contains(QStringLiteral("rgbGen wave sin 0.5 0.5 0 1")), "Undo reaches an edit made before the switch",
			second.currentText());
		second.editor()->redo();
		QCoreApplication::processEvents();

		// The script changes in the package while it is being edited: the
		// edits stay, and the problems say what saving will do.
		const QString third = root.filePath(QStringLiteral("q3c"));
		writeFile(third + QStringLiteral("/textures/test/glow.tga"), tga(qRgb(200, 10, 10), qRgb(60, 10, 10)));
		writeFile(third + QStringLiteral("/scripts/test.shader"), kShaders);
		second.setPackage(openPackage(third), third, QStringLiteral("e2-c1"));
		secondIdle();
		second.selectMaterial(QStringLiteral("textures/test/glow"));
		secondIdle();
		expect(second.applyGraphEdit(frequency, &error), "an edit in the third package", error);
		writeFile(third + QStringLiteral("/scripts/test.shader"), QByteArray("// Changed on the Packages page\n") + kShaders);
		second.setPackage(openPackage(third), third, QStringLiteral("e2-c2"));
		expect(secondIdle(), "the changed package scans");
		bool warned = false;
		for (int row = 0; row < second.problemsList()->topLevelItemCount(); ++row) {
			warned = warned || second.problemsList()->topLevelItem(row)->text(2).contains(QStringLiteral("changed in the package"));
		}
		expect(second.currentText().contains(QStringLiteral("0.5 0.5 0 2")) && warned, "a script changed underneath keeps the edits and says so",
			second.currentText());

		// Discard throws every unsaved text away.
		second.discardUnsavedChanges();
		expect(!second.hasUnsavedChanges() && second.unsavedTextTitles().isEmpty() && second.currentText().startsWith(QStringLiteral("// Changed")),
			"Discard leaves nothing unsaved", second.unsavedTextTitles().join(QLatin1Char(',')));

		// Base packages the studio has read already are used as they are.
		second.setBasePackages({q3});
		second.setPackage(openPackage(mod), mod, QStringLiteral("e10-1"));
		expect(secondIdle() && baseAsked > 0 && second.loadedBasePackage(q3).get() == providedBase.get(),
			"a base package the studio has read is not read again", QString::number(baseAsked));
		second.setBasePackages({});
		second.setPackage(openPackage(q3), q3, QStringLiteral("e2-a3"));
		secondIdle();

		// Swatches are drawn at the screen's pixel density.
		QAbstractItemModel* library = second.libraryView()->model();
		expect(waitFor([&]() { return second.libraryModel()->pendingThumbnails() == 0; }, 60000) && library->rowCount() > 0,
			"the swatches are drawn");
		if (library->rowCount() > 0) {
			const QPixmap swatch = library->index(0, 0).data(Qt::DecorationRole).value<QPixmap>();
			expect(qFuzzyCompare(swatch.devicePixelRatio(), second.libraryModel()->devicePixelRatio())
					&& qFuzzyCompare(second.libraryModel()->devicePixelRatio(), std::max<qreal>(1.0, second.libraryView()->devicePixelRatioF())),
				"a swatch has the screen's pixel density", QString::number(swatch.devicePixelRatio()));
		}

		// Enter in the library moves to the preview; the keyboard's context
		// menu acts on the current material, not where the pointer is.
		second.selectMaterial(QStringLiteral("textures/test/anim"));
		secondIdle();
		second.libraryView()->setFocus();
		QTest::keyClick(second.libraryView(), Qt::Key_Return);
		expect(second.focusWidget() == second.preview(), "Enter in the library moves to the preview");
		QTimer closer;
		closer.setInterval(150);
		QObject::connect(&closer, &QTimer::timeout, []() {
			if (QWidget* popup = QApplication::activePopupWidget()) {
				popup->close();
			}
		});
		closer.start();
		QContextMenuEvent keyboardMenu(QContextMenuEvent::Keyboard, QPoint(2, 2), second.libraryView()->mapToGlobal(QPoint(2, 2)));
		QApplication::sendEvent(second.libraryView(), &keyboardMenu);
		closer.stop();
		expect(second.currentMaterial() == QStringLiteral("textures/test/anim"), "the keyboard's context menu keeps the current material",
			second.currentMaterial());

		// While playing, the timeline's description is not rewritten every frame.
		int descriptionChanges = 0;
		static int* counter = nullptr;
		counter = &descriptionChanges;
		static QObject* timeline = nullptr;
		timeline = second.findChild<QSlider*>(QStringLiteral("materialTimeline"));
		QAccessible::setActive(true);
		const QAccessible::UpdateHandler previous = QAccessible::installUpdateHandler([](QAccessibleEvent* event) {
			if (event->type() == QAccessible::DescriptionChanged && event->object() == timeline && counter) {
				++*counter;
			}
		});
		second.preview()->setPlaying(true);
		QElapsedTimer playing;
		playing.start();
		while (playing.elapsed() < 1000) {
			QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
			QThread::msleep(5);
		}
		second.preview()->setPlaying(false);
		QAccessible::installUpdateHandler(previous);
		QAccessible::setActive(false);
		counter = nullptr;
		expect(descriptionChanges < 5, "the timeline's description stays put while playing", QString::number(descriptionChanges));

		// Preview Settings' Reset rebuilds the dialog in place.
		second.showPreviewSettings();
		QDialog* settings = second.previewSettingsDialog();
		auto* buttons = settings ? settings->findChild<QDialogButtonBox*>() : nullptr;
		QPushButton* reset = buttons ? buttons->button(QDialogButtonBox::Reset) : nullptr;
		expect(reset != nullptr, "Preview Settings has a Reset button");
		if (reset) {
			QTest::mouseClick(reset, Qt::LeftButton);
			expect(waitFor([&]() { return second.previewSettingsDialog() && second.previewSettingsDialog() != settings; }, 5000)
					&& second.previewSettingsDialog()->isVisible(),
				"Reset shows the settings again");
			second.previewSettingsDialog()->close();
		}
	}

	// A task lane keeps one worker and publishes the last of many frames.
	{
		MaterialTaskLane lane;
		int published = -1;
		for (int index = 0; index < 100; ++index) {
			lane.submit(
				[index, &published](const MaterialTaskLane::Cancelled&) -> std::function<void()> {
					return [index, &published]() { published = index; };
				},
				false);
		}
		expect(waitFor([&]() { return !lane.pending(); }, 10000) && published == 99, "the last of many tasks publishes", QString::number(published));
		const std::atomic_bool* outside = MaterialTaskLane::currentStopFlag();
		bool inside = false;
		lane.submit([&inside](const MaterialTaskLane::Cancelled&) -> std::function<void()> {
			inside = MaterialTaskLane::currentStopFlag() != nullptr;
			return {};
		});
		waitFor([&]() { return !lane.pending(); }, 10000);
		expect(outside == nullptr && inside, "a task sees its stop flag on the worker only");
	}

	// Reduced motion: nothing starts playing by itself.
	workbench.setReducedMotion(true);
	workbench.setPackage(archive, q3, QStringLiteral("q3-2"));
	expect(idle(), "the package scans again");
	workbench.selectMaterial(QStringLiteral("textures/test/anim"));
	expect(idle(), "the animated shader loads");
	expect(!workbench.preview()->isPlaying(), "with reduced motion an animated material waits to be played");

	// Preview inspection channels, stage soloing, library trait filter, keyword hint bar, and Quake 4 guide expansion.
	{
		const QString q4 = root.filePath(QStringLiteral("q4"));
		writeFile(q4 + QStringLiteral("/guides/generic.guide"),
			"guide generic_metal( Base )\n{\n\tqer_editorimage Base\n\tdiffusemap Base\n\tbumpmap heightmap( Base_h, 4 )\n\tspecularmap Base_s\n}\n");
		writeFile(q4 + QStringLiteral("/materials/q4.mtr"),
			"table pulseWave { { 0.2, 0.9, 0.4, 1.0 } }\n\n"
			"guide textures/q4/plate generic_metal( \"textures/q4/plate\" )\n\n"
			"textures/q4/console\n{\n\tqer_editorimage textures/q4/plate\n\tdiffusemap textures/q4/plate\n"
			"\tbumpmap heightmap( textures/q4/plate_h, 6 )\n\tspecularmap textures/q4/plate_s\n"
			"\t{\n\t\tblend add\n\t\tmap textures/q4/glow\n\t\trgb pulseWave[ time * 0.5 ]\n\t}\n}\n");
		writeFile(q4 + QStringLiteral("/textures/q4/plate.tga"), tga(qRgb(120, 145, 165), qRgb(70, 88, 104), 64));
		writeFile(q4 + QStringLiteral("/textures/q4/plate_h.tga"), tga(qRgb(220, 220, 220), qRgb(40, 40, 40), 64));
		writeFile(q4 + QStringLiteral("/textures/q4/plate_s.tga"), tga(qRgb(190, 200, 210), qRgb(50, 55, 65), 64));
		writeFile(q4 + QStringLiteral("/textures/q4/glow.tga"), tga(qRgb(245, 145, 35), qRgb(35, 20, 10), 64));

		workbench.setPackage(openPackage(q4), q4, QStringLiteral("q4-1"));
		expect(idle(), "the Quake 4 guide package scans");
		expect(workbench.doom3Dialect() == MaterialDialect::Quake4, "workbench detects Quake 4 dialect",
			materialDialectId(workbench.doom3Dialect()));

		// Trait filter: Guides shows only the guide entry, then All restores all entries.
		const int allCount = workbench.libraryView()->model()->rowCount();
		if (auto* filter = dynamic_cast<MaterialLibraryFilter*>(workbench.libraryView()->model())) {
			filter->setTraitFilter(MaterialLibraryFilter::TraitFilter::Guides);
			expect(filter->rowCount() == 1, "Guides trait filter isolates guide materials", QString::number(filter->rowCount()));
			filter->setTraitFilter(MaterialLibraryFilter::TraitFilter::All);
			expect(filter->rowCount() == allCount, "All trait filter restores full library");
		}

		// Guide expansion inline.
		workbench.selectMaterial(QStringLiteral("textures/q4/plate"));
		expect(idle(), "the Quake 4 guide material loads");
		expect(workbench.graphView()->graph().node(QStringLiteral("stage/0")) != nullptr, "expanded guide shows its stages in the node graph");
		QString expandError;
		expect(workbench.expandCurrentGuide(&expandError), "Expand Guide Inline converts guide into editable material block", expandError);
		expect(workbench.currentText().contains(QStringLiteral("diffusemap textures/q4/plate"))
				&& !workbench.currentText().contains(QStringLiteral("guide textures/q4/plate")),
			"expanded guide text replaces the guide line", workbench.currentText());
		workbench.discardUnsavedChanges();

		// Preview inspection channels and stage soloing.
		workbench.selectMaterial(QStringLiteral("textures/q4/console"));
		expect(idle(), "the Quake 4 console material loads");
		workbench.setPreviewChannel(MaterialPreviewChannel::Normal);
		expect(workbench.previewChannel() == MaterialPreviewChannel::Normal
				&& workbench.preview()->accessibleDescription().contains(QStringLiteral("Normals"), Qt::CaseInsensitive),
			"Normal inspection channel updates preview options and accessible description", workbench.preview()->accessibleDescription());
		workbench.setPreviewChannel(MaterialPreviewChannel::UvGrid);
		expect(workbench.previewChannel() == MaterialPreviewChannel::UvGrid, "UV Grid inspection channel sets cleanly");
		workbench.setPreviewChannel(MaterialPreviewChannel::Final);

		workbench.setSoloStage(3, false);
		expect(workbench.soloStage() == 3 && !workbench.soloStageUpTo() && workbench.graphView()->soloStage() == 3,
			"stage solo syncs workbench and graph view");
		workbench.setSoloStage(2, true);
		expect(workbench.soloStage() == 2 && workbench.soloStageUpTo() && workbench.graphView()->soloStageUpTo(),
			"up-to-stage solo syncs workbench and graph view");
		workbench.setSoloStage(-1);

		// Keyword hint bar updates when moving the cursor over a keyword on the Text tab.
		auto* tabs = workbench.findChild<QTabWidget*>(QStringLiteral("materialEditorTabs"));
		auto* hint = workbench.findChild<QLabel*>(QStringLiteral("materialKeywordHint"));
		expect(hint != nullptr, "the keyword hint bar exists");
		if (tabs && hint) {
			tabs->setCurrentIndex(1);
			QTextCursor cursor = workbench.editor()->textCursor();
			const qsizetype pos = workbench.editor()->toPlainText().indexOf(QStringLiteral("diffusemap"));
			if (pos >= 0) {
				cursor.setPosition(static_cast<int>(pos) + 2);
				workbench.editor()->setTextCursor(cursor);
				QCoreApplication::processEvents();
			}
			expect(!hint->text().isEmpty() && hint->text().contains(QStringLiteral("diffusemap"), Qt::CaseInsensitive),
				"keyword hint bar explains the keyword at the text cursor", hint->text());
			tabs->setCurrentIndex(0);
		}

		// Capture showcase screenshots when SLOPSTUDIO_TEST_SNAPSHOTS is set.
		const QString snapshots = qEnvironmentVariable("SLOPSTUDIO_TEST_SNAPSHOTS");
		if (!snapshots.isEmpty()) {
			workbench.resize(1440, 900);
			workbench.selectMaterial(QStringLiteral("textures/q4/console"));
			idle();
			if (tabs) {
				tabs->setCurrentIndex(0);
			}
			workbench.setPreviewChannel(MaterialPreviewChannel::Final);
			workbench.setSoloStage(3, false);
			workbench.graphView()->selectNode(QStringLiteral("stage/3/color"));
			rendered();
			QCoreApplication::processEvents();
			workbench.grab().save(QDir(snapshots).filePath(QStringLiteral("material-workbench-idtech4-nodes-solo.png")));

			workbench.setSoloStage(-1);
			workbench.setPreviewChannel(MaterialPreviewChannel::Normal);
			if (tabs) {
				tabs->setCurrentIndex(4);
			}
			rendered();
			QCoreApplication::processEvents();
			workbench.grab().save(QDir(snapshots).filePath(QStringLiteral("material-workbench-normals-details.png")));

			workbench.setPreviewChannel(MaterialPreviewChannel::UvGrid);
			if (tabs) {
				tabs->setCurrentIndex(1);
			}
			QTextCursor cursor = workbench.editor()->textCursor();
			const qsizetype pos = workbench.editor()->toPlainText().indexOf(QStringLiteral("bumpmap"));
			if (pos >= 0) {
				cursor.setPosition(static_cast<int>(pos) + 2);
				workbench.editor()->setTextCursor(cursor);
			}
			rendered();
			QCoreApplication::processEvents();
			workbench.grab().save(QDir(snapshots).filePath(QStringLiteral("material-workbench-uvgrid-text.png")));

			workbench.setPreviewChannel(MaterialPreviewChannel::Final);
			if (tabs) {
				tabs->setCurrentIndex(0);
			}
		}
	}

	// Every control a screen reader meets has a name.
	for (QWidget* widget : workbench.findChildren<QWidget*>()) {
		if (!widget->isVisibleTo(&workbench) || widget->focusPolicy() == Qt::NoFocus) {
			continue;
		}
		if (qobject_cast<QLineEdit*>(widget) || widget->objectName().startsWith(QStringLiteral("material"))) {
			expect(!widget->accessibleName().isEmpty(), "focusable workbench controls have accessible names", widget->objectName());
		}
	}

	const QString snapshots = qEnvironmentVariable("SLOPSTUDIO_TEST_SNAPSHOTS");
	if (!snapshots.isEmpty()) {
		workbench.setPackage(archive, q3, QStringLiteral("q3-3"));
		idle();
		workbench.selectMaterial(QStringLiteral("textures/test/glow"));
		rendered();
		workbench.grab().save(QDir(snapshots).filePath(QStringLiteral("material-workbench.png")));
	}

	if (failures > 0) {
		std::cerr << failures << " material workbench check(s) failed\n";
		return 1;
	}
	std::cout << "material workbench UI smoke passed\n";
	return 0;
}
