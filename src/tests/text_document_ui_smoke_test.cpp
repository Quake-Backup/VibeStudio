#include "app/application_shell.h"
#include "app/map_viewport.h"
#include "app/project_search_panel.h"
#include "app/studio_theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QStatusBar>
#include <QTextCursor>
#include <QThread>
#include <QTimer>
#include <QTranslator>

#include <iostream>

using namespace slopstudio;
namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) { std::cerr << message << '\n'; }
	return condition;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readFile(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void replaceWord(QPlainTextEdit* editor, const QString& before, const QString& after)
{
	editor->setTextCursor(editor->document()->find(before));
	editor->insertPlainText(after);
}

class ExpandedLabels final : public QTranslator {
public:
	bool isEmpty() const override { return false; }
	QString translate(const char* context, const char* source, const char*, int) const override
	{
		if (QByteArray(context) != "TextDocument" && QByteArray(context) != "slopstudio::ApplicationShell") { return {}; }
		const QString text = QString::fromUtf8(source);
		return QStringLiteral("[%1%2]").arg(text, QStringLiteral(" ~").repeated(text.size() / 6));
	}
};

bool renderEvidence(QWidget& widget, const QString& name)
{
	QImage rendering(widget.size(), QImage::Format_ARGB32_Premultiplied);
	rendering.fill(Qt::transparent);
	widget.render(&rendering);
	const QString evidence = qEnvironmentVariable("SLOPSTUDIO_TEXT_TEST_EVIDENCE");
	return !rendering.isNull() && (evidence.isEmpty() || rendering.save(QDir(evidence).filePath(name)));
}

} // namespace

int main(int argc, char** argv)
{
	// Direct widget/service calls only: no keyboard/mouse events or OS capture.
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif
	QTemporaryDir temp;
	if (!temp.isValid()) { return 1; }
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	{
		StudioSettings settings;
		settings.setCurrentProjectPath(temp.path());
		settings.sync();
	}
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	const QString first = temp.filePath(QStringLiteral("mixed.qc"));
	const QString second = temp.filePath(QStringLiteral("utf16.cfg"));
	const QString invalid = temp.filePath(QStringLiteral("legacy.cfg"));
	const QByteArray bom = QByteArray::fromHex("efbbbf");
	const QByteArray firstBytes = bom + QStringLiteral("alpha\r\nbeta\ngamma\rlast\u00a0value\u2028soft\u2029paragraph").toUtf8();
	bool ok = writeFile(first, firstBytes) && writeFile(second, QByteArray::fromHex("feff0061000d000a0062"))
		&& writeFile(invalid, QByteArray::fromHex("61ff62"));
	{
		ApplicationShell shell;
		shell.openPathFromCommandLine(first);
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		auto* save = shell.findChild<QAction*>(QStringLiteral("code.save"));
		if (!editor || !save) { return 1; }
		replaceWord(editor, QStringLiteral("alpha"), QStringLiteral("edited"));
		ok &= expect(save->isEnabled(), "editing enables Save");
		save->trigger();
		const QByteArray savedFirst = bom + QStringLiteral("edited\r\nbeta\ngamma\rlast\u00a0value\u2028soft\u2029paragraph").toUtf8();
		ok &= expect(readFile(first) == savedFirst && !editor->document()->isModified(), "Code Save must preserve BOM, mixed endings, NBSP, and Unicode breaks");
		bool metadata = false;
		for (auto* widget : shell.findChildren<QWidget*>()) {
			if (widget->accessibleName() == QStringLiteral("Editor encoding, line endings, and save state")) {
				metadata = widget->accessibleDescription().contains(QStringLiteral("UTF-8 with BOM"))
					&& widget->toolTip().contains(QStringLiteral("Mixed:"));
			}
		}
		ok &= expect(metadata, "encoding and mixed endings must be accessible without relying on color");
		shell.resize(1440, 1000);
		shell.show();
		app.processEvents();
		ok &= expect(renderEvidence(shell, QStringLiteral("code-save-100.png")), "render the Code readout at standard scale");
		editor->undo();
		save->trigger();
		ok &= expect(readFile(first) == firstBytes, "undo followed by Save restores the source text and formatting");
		shell.openPathFromCommandLine(second);
		ok &= expect(editor->toPlainText() == QStringLiteral("a\nb"), "BOM-marked UTF-16 loads in the Code editor");
		replaceWord(editor, QStringLiteral("a"), QStringLiteral("A"));
		save->trigger();
		ok &= expect(readFile(second) == QByteArray::fromHex("feff0041000d000a0062"), "tabs retain separate encoding metadata");
		shell.openPathFromCommandLine(first);
		replaceWord(editor, QStringLiteral("alpha"), QStringLiteral("local"));
		ok &= expect(writeFile(first, "external\n"), "write unobserved external edit");
		bool sawConflict = false;
		QTimer answer;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				if (box->objectName() == QStringLiteral("codeSaveConflict")) {
					sawConflict = box->defaultButton() == box->button(QMessageBox::Cancel);
					box->button(QMessageBox::Cancel)->click();
				} else { box->accept(); }
			}
		});
		answer.start(5);
		save->trigger();
		answer.stop();
		ok &= expect(sawConflict && readFile(first) == QByteArray("external\n") && editor->document()->isModified(), "a cancelled conflict must retain disk bytes and unsaved edits");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		bool sawSecondChange = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				if (auto* overwrite = box->findChild<QPushButton*>(QStringLiteral("overwriteCodeFile"))) {
					ok &= expect(writeFile(first, "changed during review\n"), "change the file while the overwrite prompt is open");
					overwrite->click();
				} else { sawSecondChange = true; box->accept(); }
			}
		});
		answer.start(5);
		save->trigger();
		answer.stop();
		ok &= expect(sawSecondChange && readFile(first) == QByteArray("changed during review\n") && editor->document()->isModified(), "a change during overwrite review must still be blocked");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		ExpandedLabels translator;
		app.installTranslator(&translator);
		applyStudioTheme(app, studioThemeTokens(StudioTheme::HighContrastDark, UiDensity::Standard, 200));
		shell.setLayoutDirection(Qt::RightToLeft);
		shell.resize(1920, 1440);
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				if (auto* overwrite = box->findChild<QPushButton*>(QStringLiteral("overwriteCodeFile"))) {
					ok &= expect(renderEvidence(*box, QStringLiteral("code-save-conflict-200.png")), "render the expanded RTL conflict dialog at 200 percent");
					overwrite->click();
				}
				else { box->accept(); }
			}
		});
		answer.start(5);
		save->trigger();
		answer.stop();
		ok &= expect(readFile(first) == bom + QStringLiteral("local\r\nbeta\ngamma\rlast\u00a0value\u2028soft\u2029paragraph").toUtf8()
			&& !editor->document()->isModified(), "reviewed overwrite retains the editing session's format");
		app.processEvents();
		ok &= expect(renderEvidence(shell, QStringLiteral("code-save-200.png")), "render the expanded RTL Code readout at 200 percent");
		app.removeTranslator(&translator);
		const QString sharedMap = temp.filePath(QStringLiteral("shared.map"));
		ok &= expect(writeFile(sharedMap, "{\n\"classname\" \"worldspawn\"\n\"message\" \"before\"\n}\n{\n\"classname\" \"light\"\n\"origin\" \"0 0 64\"\n}\n"), "write shared map fixture");
		shell.openPathFromCommandLine(sharedMap);
		auto* search = shell.findChild<ProjectSearchPanel*>();
		auto* viewport = shell.findChild<MapViewport*>(QStringLiteral("mapViewport"));
		auto* mapUndo = shell.findChild<QAction*>(QStringLiteral("map.undo"));
		if (!search || !viewport || !mapUndo || shell.levelDocument().entities.size() != 2) { return 1; }
		AssetTextMatch mapLocation;
		mapLocation.filePath = sharedMap;
		mapLocation.line = 1;
		mapLocation.textSha256 = assetTextSnapshotHash(readTextFile(sharedMap).text);
		search->openMatch(mapLocation);
		replaceWord(editor, QStringLiteral("before"), QStringLiteral("after"));
		save->trigger();
		bool mapRefreshed = false;
		for (const auto& property : shell.levelDocument().entities.first().properties) {
			if (property.key == QStringLiteral("message")) { mapRefreshed = property.value == QStringLiteral("after"); }
		}
		ok &= expect(mapRefreshed, "Code Save reloads a shared clean Levels document");
		viewport->selectionSetChanged({{LevelMapSelectionKind::Entity, 1}});
		viewport->moveRequested(viewport->gridSize(), 0, 0);
		ok &= expect(mapUndo->isEnabled(), "the map fixture has an unsaved undoable edit");
		AssetTextSearchRequest mapSearch;
		mapSearch.rootPath = temp.path();
		mapSearch.findText = QStringLiteral("after");
		mapSearch.replaceText = QStringLiteral("replacement");
		mapSearch.replace = true;
		mapSearch.includeGlobs = {QFileInfo(sharedMap).fileName()};
		mapSearch.buffers = search->captureBuffers();
		const auto mapPreview = findReplaceProjectText(mapSearch);
		ok &= expect(mapPreview.canApply() && !search->beforeApply(mapPreview).isEmpty(), "unsaved Levels geometry blocks replacements in its shared Code buffer");
		replaceWord(editor, QStringLiteral("after"), QStringLiteral("blocked"));
		const auto savedMap = readFile(sharedMap);
		save->trigger();
		ok &= expect(readFile(sharedMap) == savedMap && editor->document()->isModified(), "unsaved Levels edits block Code Save of the same map");
		mapUndo->trigger();
		save->trigger();
		ok &= expect(readFile(sharedMap).contains("blocked") && !editor->document()->isModified(), "Code Save becomes available after the map edit is undone");
		shell.openPathFromCommandLine(second);
		replaceWord(editor, QStringLiteral("A"), QStringLiteral("restored"));
		ok &= expect(QFile::remove(second), "remove the open source fixture");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		bool sawRecreate = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				if (auto* recreate = box->findChild<QPushButton*>(QStringLiteral("recreateCodeFile"))) { sawRecreate = true; recreate->click(); }
				else { box->accept(); }
			}
		});
		answer.start(5);
		save->trigger();
		answer.stop();
		ok &= expect(sawRecreate && readTextFile(second).text == QStringLiteral("restored\nb")
			&& readFile(second).startsWith(QByteArray::fromHex("feff")) && !editor->document()->isModified(), "reviewed recreation restores a deleted file with its tab's encoding");
		// legacy.cfg (61ff62) used to open as a read-only preview; bytes that
		// are not UTF-8 are 8-bit text now and save back byte for byte.
		shell.openPathFromCommandLine(invalid);
		bool eightBit = false;
		for (auto* widget : shell.findChildren<QWidget*>()) {
			if (widget->accessibleName() == QStringLiteral("Editor encoding, line endings, and save state")) {
				eightBit = widget->accessibleDescription().contains(QStringLiteral("ISO-8859-1"));
			}
		}
		ok &= expect(!editor->isReadOnly() && eightBit && editor->toPlainText() == QStringLiteral("aÿb"),
			"a file that is not valid UTF-8 opens editable as 8-bit ISO-8859-1 and says so");
		replaceWord(editor, QStringLiteral("b"), QStringLiteral("Bé"));
		ok &= expect(save->isEnabled(), "editing an 8-bit file enables Save");
		save->trigger();
		ok &= expect(readFile(invalid) == QByteArray::fromHex("61ff42e9") && !editor->document()->isModified(), "8-bit Save writes one byte per character");
		const QString binary = temp.filePath(QStringLiteral("binary.cfg"));
		ok &= expect(writeFile(binary, QByteArray("bin\0ary\xff", 8)), "write binary fixture");
		shell.openPathFromCommandLine(binary);
		ok &= expect(editor->isReadOnly() && !save->isEnabled() && readFile(binary) == QByteArray("bin\0ary\xff", 8), "NUL-containing previews stay read-only");
		// A read-only preview deleted outside the studio has nothing Save could
		// write, so it is not held as unsaved, and closing it asks nothing.
		ok &= expect(QFile::remove(binary), "remove the open read-only preview");
		QElapsedTimer noticed;
		noticed.start();
		while (noticed.elapsed() < 8000 && !shell.statusBar()->currentMessage().contains(QStringLiteral("read-only preview cannot be saved"))) {
			app.processEvents();
			QThread::msleep(5);
		}
		ok &= expect(shell.statusBar()->currentMessage().contains(QStringLiteral("read-only preview cannot be saved")) && !editor->document()->isModified(),
			"a deleted read-only preview says it cannot be saved and is not marked unsaved");
		QObject::disconnect(&answer, nullptr, &shell, nullptr);
		bool askedOnClose = false;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { askedOnClose = true; box->reject(); }
		});
		const QTextDocument* preview = editor->document();
		answer.start(5);
		shell.findChild<QAction*>(QStringLiteral("code.closeFile"))->trigger();
		answer.stop();
		ok &= expect(!askedOnClose && editor->document() != preview, "closing a deleted read-only preview asks nothing");
	}
	// DOS (CP437) text: chosen with Reopen with Encoding, saved byte for byte,
	// refused with its line and column, and kept across a session.
	const QString dosPath = temp.filePath(QStringLiteral("patch.deh"));
	ok &= expect(writeFile(dosPath, QByteArray("\xc9\xcd\xcd\xbb\r\n\xba Hi \xba\r\n\xc8\xcd\xcd\xbc\r\n")), "write the CP437 fixture");
	const auto readout = [](ApplicationShell& shell) {
		for (auto* widget : shell.findChildren<QWidget*>()) {
			if (widget->accessibleName() == QStringLiteral("Editor encoding, line endings, and save state")) { return widget->accessibleDescription(); }
		}
		return QString();
	};
	{
		ApplicationShell shell;
		shell.resize(1440, 1000);
		shell.show();
		shell.beginSession(false);
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		auto* save = shell.findChild<QAction*>(QStringLiteral("code.save"));
		auto* saveAs = shell.findChild<QAction*>(QStringLiteral("code.saveAs"));
		auto* reopen = shell.findChild<QAction*>(QStringLiteral("code.reopenWithEncoding"));
		if (!editor || !save || !saveAs || !reopen) { return 1; }
		shell.openPathFromCommandLine(dosPath);
		ok &= expect(readout(shell).contains(QStringLiteral("ISO-8859-1")) && !readout(shell).contains(QStringLiteral("CP437")), "a DOS file is never detected as CP437");
		QTimer answer;
		bool listed = false;
		QString failure;
		QString offer;
		QObject::connect(&answer, &QTimer::timeout, &shell, [&]() {
			if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()); menu && menu->objectName() == QStringLiteral("codeEncodingMenu")) {
				const QList<QAction*> choices = menu->actions();
				listed = choices.size() == 3 && choices.at(0)->text() == QStringLiteral("UTF-8") && choices.at(1)->isChecked()
					&& choices.at(2)->objectName() == QStringLiteral("codeEncodingCP437") && choices.at(2)->text() == QStringLiteral("DOS (CP437)")
					&& !choices.at(2)->isChecked() && !choices.at(2)->toolTip().isEmpty();
				menu->setActiveAction(choices.value(2));
				QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
				QApplication::sendEvent(menu, &press);
			} else if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
				if (box->objectName() == QStringLiteral("codeSaveAsUtf8")) {
					offer = box->text();
					box->button(QMessageBox::Cancel)->click();
				} else {
					failure = box->text();
					box->accept();
				}
			}
		});
		answer.start(5);
		reopen->trigger();
		ok &= expect(listed && editor->toPlainText() == QStringLiteral("╔══╗\n║ Hi ║\n╚══╝\n") && readout(shell).contains(QStringLiteral("DOS (CP437)"))
			&& !editor->document()->isModified() && !editor->isReadOnly(), "Reopen with Encoding offers DOS (CP437) beside UTF-8 and ISO-8859-1 and reads the box drawing");
		replaceWord(editor, QStringLiteral("Hi"), QStringLiteral("Ñé"));
		save->trigger();
		ok &= expect(readFile(dosPath) == QByteArray("\xc9\xcd\xcd\xbb\r\n\xba \xa5\x82 \xba\r\n\xc8\xcd\xcd\xbc\r\n") && !editor->document()->isModified()
			&& readout(shell).contains(QStringLiteral("DOS (CP437)")), "a CP437 Save writes one byte per character and stays CP437");
		editor->moveCursor(QTextCursor::Start);
		editor->insertPlainText(QStringLiteral("€"));
		save->trigger();
		ok &= expect(failure.contains(QStringLiteral("Line 1, column 1")) && failure.contains(QStringLiteral("U+20AC")) && failure.contains(QStringLiteral("DOS (CP437)"))
			&& editor->document()->isModified() && readFile(dosPath).startsWith("\xc9"), "Save refuses a character CP437 cannot store with its line and column");
		saveAs->trigger();
		ok &= expect(offer.contains(QStringLiteral("Line 1, column 1")) && offer.contains(QStringLiteral("box drawing")), "Save As offers UTF-8 in DOS terms");
		answer.stop();
		editor->undo();
		ok &= expect(!editor->document()->isModified(), "undo returns to the saved CP437 text");
		ok &= expect(shell.close(), "the studio closes with nothing unsaved");
		bool recorded = false;
		for (const StudioSession::CodeView& view : StudioSettings().lastSession().codeViews) {
			if (QFileInfo(view.path) == QFileInfo(dosPath)) { recorded = view.encoding == QStringLiteral("CP437"); }
		}
		ok &= expect(recorded, "the session records the chosen encoding");
	}
	{
		ApplicationShell restored;
		restored.resize(1440, 1000);
		restored.show();
		restored.beginSession(true);
		auto* editor = restored.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		ok &= expect(editor && editor->toPlainText() == QStringLiteral("╔══╗\n║ Ñé ║\n╚══╝\n") && readout(restored).contains(QStringLiteral("DOS (CP437)"))
			&& !editor->document()->isModified(), "the next session reopens the file as CP437");
		restored.close();
	}
	StudioSettings::setOverrideFilePath({});
	return ok ? 0 : 1;
}
