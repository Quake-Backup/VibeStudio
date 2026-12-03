#include "app/application_shell.h"
#include "app/level_document_dialog.h"
#include "app/level_last_operation.h"
#include "app/map_viewport.h"
#include "app/studio_theme.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QTranslator>

#include <iostream>

using namespace slopstudio;
namespace
{
bool expect(bool value, const char* message, const QString& error = {})
{
	if (!value) {
		std::cerr << message << ": " << error.toStdString() << '\n';
	}
	return value;
}
bool waitFor(const std::function<bool()>& condition)
{
	QElapsedTimer time;
	time.start();
	while (!condition() && time.elapsed() < 15000) {
		QApplication::processEvents();
		QThread::msleep(5);
	}
	return condition();
}
class ExpandedLabels final : public QTranslator
{
public:
	bool isEmpty() const override { return false; }
	QString translate(const char* context, const char* source, const char*, int) const override
	{
		if (QByteArray(context) != "NewLevelMapDialog") {
			return {};
		}
		const auto value = QString::fromUtf8(source);
		return QStringLiteral("[%1%2]").arg(value, QString(value.size() / 3, QLatin1Char('~')));
	}
};
} // namespace

int main(int argc, char** argv)
{
	// Direct widget/model commands and widget rendering only. No input injection
	// or OS capture, and all output belongs to the test's temporary settings root.
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return EXIT_FAILURE;
	}
	StudioSettings::setOverrideFilePath(QDir(temp.path()).filePath(QStringLiteral("settings.ini")));
	bool ok = true;
	QString error;
	for (int scale : {100, 200}) {
		ExpandedLabels translator;
		if (scale == 200) {
			app.installTranslator(&translator);
		}
		applyStudioTheme(app,
						 studioThemeTokens(scale == 100 ? StudioTheme::Dark : StudioTheme::HighContrastDark, UiDensity::Standard, scale));
		NewLevelMapDialog dialog;
		if (scale == 200) {
			dialog.setLayoutDirection(Qt::RightToLeft);
			dialog.resize(950, 850);
		}
		dialog.show();
		app.processEvents();
		auto* game = dialog.findChild<QComboBox*>(QStringLiteral("newMapGame"));
		auto* marker = dialog.findChild<QLineEdit*>(QStringLiteral("newMapMarker"));
		auto* preset = dialog.findChild<QComboBox*>(QStringLiteral("newMapPreset"));
		auto* wall = dialog.findChild<QLineEdit*>(QStringLiteral("newMapWall"));
		auto* create = dialog.findChild<QPushButton*>(QStringLiteral("createMapButton"));
		ok &= expect(game && marker && preset && wall && create, "new map controls are discoverable");
		if (!game || !marker || !preset || !wall || !create) {
			return EXIT_FAILURE;
		}
		ok &= expect(!marker->isVisible() && game->focusPolicy() != Qt::NoFocus && !game->accessibleName().isEmpty(),
					 "format control exposes focus and an accessible name");
		game->setCurrentIndex(game->findData(QStringLiteral("hexen")));
		ok &= expect(marker->isVisible() && dialog.request().game == QStringLiteral("hexen"), "Doom marker appears for binary WAD formats");
		preset->setCurrentIndex(1);
		ok &= expect(!wall->isEnabled() && !dialog.request().starterRoom, "empty preset disables unused texture controls");
		preset->setCurrentIndex(0);
		marker->setText(QStringLiteral("bad/name"));
		create->click();
		ok &= expect(dialog.isVisible() && !dialog.findChild<QLabel*>(QStringLiteral("newMapError"))->text().isEmpty(),
					 "invalid marker is shown inline without creating a map");
		marker->setText(QStringLiteral("map03"));
		LevelMapDocument created;
		ok &= expect(createLevelMap(dialog.request(), &created, &error) && created.mapName == QStringLiteral("MAP03"),
					 "UI request uses the shared creation service", error);
		const QString captures = qEnvironmentVariable("SLOPSTUDIO_TEST_CAPTURE_ROOT");
		if (!captures.isEmpty()) {
			for (int bottom : {0, 1}) {
				auto* scroll = dialog.findChild<QScrollArea*>();
				scroll->verticalScrollBar()->setValue(bottom ? scroll->verticalScrollBar()->maximum() : 0);
				app.processEvents();
				QImage image(dialog.size(), QImage::Format_ARGB32_Premultiplied);
				image.fill(Qt::transparent);
				dialog.render(&image);
				ok &= expect(image.save(QDir(captures).filePath(QStringLiteral("new-map-%1-%2.png").arg(scale).arg(bottom))),
							 "capture new map controls through widget rendering");
			}
		}
		create->click();
		ok &= expect(dialog.result() == QDialog::Accepted, "valid new map is accepted");
		if (scale == 200) {
			app.removeTranslator(&translator);
		}
	}
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	LevelMapDocument document;
	createLevelMap({}, &document, &error);
	const QString directory = levelMapRecoveryDirectory();
	{
		LevelRecoveryWriter writer(directory);
		ok &= expect(writer.checkpoint(document), "background recovery starts");
		writer.retire();
		ok &= expect(waitFor([&]() { return !writer.busy(); }) && listLevelMapRecoveries(directory).isEmpty(),
					 "retiring an in-flight write prevents stale recovery resurrection");
		ok &= expect(writer.checkpoint(document) && waitFor([&]() { return !writer.busy(); }),
					 "next document can checkpoint after retired work");
		ok &= expect(listLevelMapRecoveries(directory).size() == 1 && !writer.checkpoint(document),
					 "unchanged revision does not rewrite its checkpoint");
		writer.retire();
		// A checkpoint the caller has its own words for is written without a
		// report; an ordinary one reports where it went.
		QStringList reported;
		writer.finished = [&reported](const QString& path, const QString&) { reported << path; };
		ok &= expect(writer.checkpoint(document, false) && waitFor([&]() { return !writer.busy(); }) &&
						 listLevelMapRecoveries(directory).size() == 1 && reported.isEmpty(),
					 "a quiet checkpoint is written without a report");
		writer.retire();
		ok &= expect(writer.checkpoint(document) && waitFor([&]() { return !writer.busy() && reported.size() == 1; }) &&
						 !reported.first().isEmpty(),
					 "an ordinary checkpoint reports its path");
		writer.finished = {};
		writer.retire();
	}
	{
		LevelRecoveryWriter writer(directory);
		writer.checkpoint(document);
		writer.retire();
		// Destructor waits/cancels and removes a checkpoint retired before finish.
	}
	ok &= expect(listLevelMapRecoveries(directory).isEmpty(), "writer destruction removes retired work");
	{
		ApplicationShell shell;
		ok &= expect(shell.createLevelDocument({}, &error) && shell.levelDocument().brushes.size() == 6,
					 "shell creates an editable untitled map", error);
		ok &= expect(shell.findChild<QPushButton*>(QStringLiteral("saveLevelMapButton"))->isEnabled(), "untitled maps enable Save");
		shell.checkpointLevelDocument();
		ok &= expect(waitFor([&]() { return !listLevelMapRecoveries(directory).isEmpty(); }), "shell checkpoints its unsaved map");
		const QString output = QDir(temp.path()).filePath(QStringLiteral("saved.map"));
		ok &= expect(shell.saveLevelDocument(output, false, &error) && shell.levelDocument().sourcePath == output,
					 "shell save adopts the new document path", error);
		ok &= expect(waitFor([&]() { return listLevelMapRecoveries(directory).isEmpty(); }), "successful save retires recovery");
		const auto bytes = serializeLevelMap(shell.levelDocument()).bytes;
		const QString broken = QDir(temp.path()).filePath(QStringLiteral("bad.wad"));
		QFile file(broken);
		ok &= expect(file.open(QIODevice::WriteOnly) && file.write("PWAD") == 4, "write malformed WAD fixture");
		file.close();
		shell.openPathFromCommandLine(broken);
		ok &= expect(shell.levelDocument().sourcePath == output && serializeLevelMap(shell.levelDocument()).bytes == bytes,
					 "failed shell open preserves the working map");
		auto* path = shell.findChild<QLineEdit*>(QStringLiteral("levelMapPath"));
		ok &= expect(path && path->text() == output, "failed open restores the current path control");
		const QString recovery = writeLevelMapRecovery(document, directory, QStringLiteral("ca735c42-3593-4db0-8b26-5b8472f5a6ca"), &error);
		ok &= expect(shell.recoverLevelDocument(recovery, &error) && shell.levelDocument().sourcePath.isEmpty(),
					 "shell restores an untitled map without touching a source", error);
		ok &= expect(shell.saveLevelDocument(output, true, &error) && QFileInfo::exists(recovery),
					 "save after recovery preserves the imported checkpoint until explicit deletion", error);
		const QString codePath = QDir(temp.path()).filePath(QStringLiteral("shared.txt"));
		QFile codeFile(codePath);
		ok &= expect(codeFile.open(QIODevice::WriteOnly) && codeFile.write("original") == 8, "write shared Code fixture");
		codeFile.close();
		shell.openPathFromCommandLine(codePath);
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		if (!expect(editor != nullptr, "Code editor is present")) {
			return EXIT_FAILURE;
		}
		editor->setPlainText(QStringLiteral("unsaved Code changes"));
		editor->document()->setModified(true);
		ok &= expect(!shell.saveLevelDocument(codePath, true, &error) && editor->document()->isModified(),
					 "map save protects unsaved Code edits");
		ok &= expect(codeFile.open(QIODevice::ReadOnly) && codeFile.readAll() == QByteArray("original"),
					 "blocked map save leaves shared disk content intact");
		codeFile.close();
		editor->document()->setModified(false);
		ok &= expect(shell.saveLevelDocument(codePath, true, &error) && editor->toPlainText().contains(QStringLiteral("worldspawn")) &&
						 !editor->document()->isModified(),
					 "map save refreshes an already-open clean Code view", error);
		ok &= expect(shell.close(), "saved shell closes without a prompt");
	}
	{
		// Restoring this session's own checkpoint retires that record with the
		// map it replaces, so the restored map gets a checkpoint of its own at
		// once rather than at the next minute's tick. The imported checkpoint
		// from above is still there, and stays.
		const auto others = [&]() {
			QStringList paths;
			for (const auto& record : listLevelMapRecoveries(directory)) {
				if (QFileInfo(record.path).completeBaseName() != QStringLiteral("ca735c42-3593-4db0-8b26-5b8472f5a6ca")) {
					paths << record.path;
				}
			}
			return paths;
		};
		ApplicationShell shell;
		ok &= expect(others().isEmpty() && shell.createLevelDocument({}, &error), "a second shell creates an untitled map", error);
		shell.checkpointLevelDocument();
		ok &= expect(waitFor([&]() { return others().size() == 1; }), "the untitled map has a checkpoint of its own");
		const QString own = others().value(0);
		// The map has unsaved edits, so restoring asks first: discard them.
		QTimer answer;
		answer.setInterval(20);
		QObject::connect(&answer, &QTimer::timeout, &answer, []() {
			QWidgetList candidates = QApplication::topLevelWidgets();
			candidates.prepend(QApplication::activeModalWidget());
			for (QWidget* candidate : std::as_const(candidates)) {
				auto* box = qobject_cast<QMessageBox*>(candidate);
				if (!box || !box->isVisible()) {
					continue;
				}
				for (auto* button : box->buttons()) {
					if (box->buttonRole(button) == QMessageBox::DestructiveRole) {
						button->click();
						return;
					}
				}
			}
		});
		answer.start();
		const bool restored = !own.isEmpty() && shell.recoverLevelDocument(own, &error);
		answer.stop();
		ok &= expect(restored && shell.levelDocument().sourcePath.isEmpty() && shell.levelDocument().brushes.size() == 6,
					 "the shell restores its own checkpoint", error);
		ok &= expect(waitFor([&]() { return others().size() == 1 && others().first() != own; }),
					 "the restored map has a new checkpoint at once, and the record it came from is retired", others().join(QLatin1Char(' ')));
		// Its report would otherwise follow the write within a moment and take
		// the place of the message about the restored map.
		QElapsedTimer settle;
		settle.start();
		while (settle.elapsed() < 400) {
			QApplication::processEvents();
			QThread::msleep(5);
		}
		ok &= expect(shell.statusBar()->currentMessage() != QStringLiteral("Map recovery checkpoint saved"),
					 "the new checkpoint does not talk over the message about the restored map", shell.statusBar()->currentMessage());
		const QString output = QDir(temp.path()).filePath(QStringLiteral("restored.map"));
		auto* revertAction = shell.findChild<QAction*>(QStringLiteral("map.revert"));
		ok &= expect(revertAction && !revertAction->isEnabled() && !shell.canRevertLevelMap(),
			"Revert Map is disabled for an untitled map");
		ok &= expect(shell.saveLevelDocument(output, false, &error) && waitFor([&]() { return others().isEmpty(); }),
			"saving the restored map retires its checkpoint", error);
		ok &= expect(revertAction && revertAction->isEnabled() && shell.canRevertLevelMap(),
			"Revert Map becomes enabled after saving to disk");
		// Verify Health quick-fix bar, filter chips, search, viewport highlights, and Fix All & Undo.
		auto* fixSelected = shell.findChild<QAbstractButton*>(QStringLiteral("levelHealthFixSelected"));
		auto* fixAll = shell.findChild<QAbstractButton*>(QStringLiteral("levelHealthFixAll"));
		auto* ignoreBtn = shell.findChild<QAbstractButton*>(QStringLiteral("levelHealthIgnore"));
		auto* showIgnored = shell.findChild<QAbstractButton*>(QStringLiteral("levelHealthShowIgnored"));
		auto* filterFixable = shell.findChild<QAbstractButton*>(QStringLiteral("levelHealthFilterFixable"));
		auto* healthSearch = shell.findChild<QLineEdit*>(QStringLiteral("levelHealthSearch"));
		ok &= expect(fixSelected && fixAll && ignoreBtn && showIgnored && filterFixable && healthSearch
			&& !fixSelected->accessibleName().isEmpty() && !fixAll->accessibleName().isEmpty()
			&& !ignoreBtn->accessibleName().isEmpty() && !showIgnored->accessibleName().isEmpty(),
			"Health quick-fix, ignore, and filter controls exist with accessible names");
		const int brushCountBefore = static_cast<int>(shell.levelDocument().brushes.size());
		// Modify disk copy with a worldspawn message, then revert cleanly and verify reload.
		{
			QFile savedFile(output);
			ok &= expect(savedFile.open(QIODevice::ReadOnly), "read saved map before revert check");
			QByteArray diskBytes = savedFile.readAll();
			savedFile.close();
			diskBytes.replace("\"classname\" \"worldspawn\"", "\"classname\" \"worldspawn\"\n\"message\" \"Reverted Disk Copy\"");
			ok &= expect(savedFile.open(QIODevice::WriteOnly | QIODevice::Truncate) && savedFile.write(diskBytes) == diskBytes.size(),
				"update saved map on disk");
			savedFile.close();
		}
		ok &= expect(shell.revertLevelDocument(false, &error), "Revert Map reloads from disk", error);
		ok &= expect(shell.levelDocument().brushes.size() == brushCountBefore
			&& serializeLevelMap(shell.levelDocument()).bytes.contains("Reverted Disk Copy")
			&& shell.levelDocument().editState != QStringLiteral("modified"),
			"reverted map matches disk bytes and is clean");
		// Verify Health panel Fix All & Undo end-to-end on a map with a duplicate brush.
		const QString healthMapPath = QDir(temp.path()).filePath(QStringLiteral("health_ui.map"));
		{
			QFile hf(healthMapPath);
			const QByteArray healthBytes =
				"// Game: Quake\n{\n\"classname\" \"worldspawn\"\n"
				"{\n( 0 64 64 ) ( 0 0 64 ) ( 0 0 0 ) brick 0 0 0 1 1\n"
				"( 64 0 0 ) ( 64 0 64 ) ( 64 64 64 ) brick 0 0 0 1 1\n"
				"( 0 0 0 ) ( 0 0 64 ) ( 64 0 64 ) brick 0 0 0 1 1\n"
				"( 64 64 64 ) ( 0 64 64 ) ( 0 64 0 ) brick 0 0 0 1 1\n"
				"( 64 64 0 ) ( 0 64 0 ) ( 0 0 0 ) brick 0 0 0 1 1\n"
				"( 0 0 64 ) ( 0 64 64 ) ( 64 64 64 ) brick 0 0 0 1 1\n}\n"
				"{\n( 0 64 64 ) ( 0 0 64 ) ( 0 0 0 ) brick 0 0 0 1 1\n"
				"( 64 0 0 ) ( 64 0 64 ) ( 64 64 64 ) brick 0 0 0 1 1\n"
				"( 0 0 0 ) ( 0 0 64 ) ( 64 0 64 ) brick 0 0 0 1 1\n"
				"( 64 64 64 ) ( 0 64 64 ) ( 0 64 0 ) brick 0 0 0 1 1\n"
				"( 64 64 0 ) ( 0 64 0 ) ( 0 0 0 ) brick 0 0 0 1 1\n"
				"( 0 0 64 ) ( 0 64 64 ) ( 64 64 64 ) brick 0 0 0 1 1\n}\n}\n";
			ok &= expect(hf.open(QIODevice::WriteOnly) && hf.write(healthBytes) == healthBytes.size(), "write health UI fixture");
		}
		shell.openPathFromCommandLine(healthMapPath);
		ok &= expect(waitFor([&]() { return shell.levelDocument().brushes.size() == 2 && fixAll->isEnabled(); }),
			"Health Fix All enables for map with duplicate brush");
		if (auto* healthList = shell.findChild<QListWidget*>(QStringLiteral("levelMapHealth"))) {
			if (auto* planView = shell.findChild<MapViewport*>(QStringLiteral("mapViewport"))) {
				for (int row = 0; row < healthList->count(); ++row) {
					QListWidgetItem* item = healthList->item(row);
					if (item && item->flags().testFlag(Qt::ItemIsEnabled) && item->flags().testFlag(Qt::ItemIsSelectable)
						&& !item->data(Qt::UserRole).toString().isEmpty()) {
						healthList->setCurrentRow(row);
						break;
					}
				}
				ok &= expect(waitFor([&]() { return planView->healthHighlightCount() > 0; }),
					"selecting a Health issue highlights its bounds in the 2D viewport");
			}
		}
		fixAll->click();
		ok &= expect(waitFor([&]() { return shell.levelDocument().brushes.size() == 1 && !fixAll->isEnabled(); }),
			"Health Fix All removes duplicate brush and disables Fix All");
		if (auto* undoAct = shell.findChild<QAction*>(QStringLiteral("map.undo"))) {
			undoAct->trigger();
			ok &= expect(waitFor([&]() { return shell.levelDocument().brushes.size() == 2 && fixAll->isEnabled(); }),
				"Undo restores duplicate brush and re-enables Health Fix All");
		}
		// Verify Levels Adjust Last Operation (F9) live undo-and-replay on Add Cylinder.
		{
			shell.show();
			if (auto* levelsMode = shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))) {
				levelsMode->trigger();
			}
			auto* card = shell.findChild<LevelLastOperationCard*>(QStringLiteral("levelLastOperationCard"));
			auto* adjustAction = shell.findChild<QAction*>(QStringLiteral("map.adjustLastOperation"));
			auto* cylBtn = shell.findChild<QToolButton*>(QStringLiteral("levelShape-cylinder"));
			auto* addBtn = shell.findChild<QPushButton*>(QStringLiteral("levelShapeAdd"));
			ok &= expect(card && adjustAction && cylBtn && addBtn, "Adjust Last Operation card and shape controls exist");
			if (card && adjustAction && cylBtn && addBtn) {
				const qsizetype undoBeforeShape = shell.levelDocument().undoStack.size();
				cylBtn->click();
				addBtn->click();
				ok &= expect(waitFor([&]() { return card->hasOperation() && card->isVisible() && adjustAction->isEnabled(); }),
					"adding a cylinder shows the Adjust Last Operation card");
				const qsizetype undoAfterShape = shell.levelDocument().undoStack.size();
				const int facesBefore = shell.levelDocument().brushes.last().faceCount;
				adjustAction->trigger();
				ok &= expect(waitFor([&]() { return card->isExpanded(); }), "map.adjustLastOperation expands the card");
				auto* sidesSpin = card->findChild<QSpinBox*>(QStringLiteral("lastOpShapeSides"));
				ok &= expect(sidesSpin != nullptr, "cylinder Adjust Last Operation exposes Sides spinbox");
				if (sidesSpin) {
					const int nextSides = sidesSpin->value() == 12 ? 10 : 12;
					sidesSpin->setValue(nextSides);
					ok &= expect(waitFor([&]() { return shell.levelDocument().brushes.last().faceCount == nextSides + 2; }),
						"adjusting Sides live updates the cylinder via undo-and-replay",
						QStringLiteral("faces %1 -> %2").arg(facesBefore).arg(shell.levelDocument().brushes.last().faceCount));
					ok &= expect(shell.levelDocument().undoStack.size() == undoAfterShape && undoAfterShape == undoBeforeShape + 1,
						"Adjust Last Operation replaces the single undo step instead of stacking extra steps");
				}
				if (auto* undoAct = shell.findChild<QAction*>(QStringLiteral("map.undo"))) {
					undoAct->trigger();
					ok &= expect(waitFor([&]() { return shell.levelDocument().undoStack.size() == undoBeforeShape && !card->isVisible(); }),
						"undo removes the adjusted cylinder and clears the Adjust Last Operation card");
				}
			}
		}
		ok &= expect(shell.revertLevelDocument(false, &error), "Revert discards undo stack before closing", error);
		ok &= expect(shell.close(), "the saved shell closes without a prompt");
	}
	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
