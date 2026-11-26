#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/code_index_worker.h"
#include "app/studio_progress.h"
#include "app/studio_theme.h"

#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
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
bool write(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
bool waitFor(const std::function<bool()>& ready)
{
	QElapsedTimer timer;
	timer.start();
	while (!ready() && timer.elapsed() < 15000) { QCoreApplication::processEvents(); QThread::msleep(2); }
	return ready();
}
void pause(int ms)
{
	QElapsedTimer timer;
	timer.start();
	while (timer.elapsed() < ms) { QCoreApplication::processEvents(); QThread::msleep(2); }
}
class ExpandedLabels final : public QTranslator {
public:
	bool isEmpty() const override { return false; }
	QString translate(const char* context, const char* source, const char*, int) const override
	{
		if (QByteArray(context) != "slopstudio::ApplicationShell") { return {}; }
		const QString text = QString::fromUtf8(source);
		return text + QStringLiteral(" ~").repeated(text.size() / 6);
	}
};
} // namespace

int main(int argc, char** argv)
{
	// Direct widget calls and QWidget rendering only; no input injection.
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif
	QTemporaryDir temp;
	if (!temp.isValid()) { return 1; }
	bool ok = true;
	QTimer modalGuard;
	modalGuard.setInterval(100);
	QObject::connect(&modalGuard, &QTimer::timeout, &app, [&]() {
		if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
			std::cerr << "Unexpected modal: " << dialog->windowTitle().toStdString();
			if (auto* message = qobject_cast<QMessageBox*>(dialog)) { std::cerr << " " << message->text().toStdString(); }
			std::cerr << std::endl;
			ok = false;
			dialog->reject();
		}
	});
	modalGuard.start();
	const QString first = temp.filePath(QStringLiteral("first.qc"));
	const QString second = temp.filePath(QStringLiteral("second.qc"));
	ok &= expect(write(first, "void() saved_definition = {\n};\n"), "write first source");
	ok &= expect(write(second, "live_definition();\n"), "write second source");
	// A spawn function under its QUAKED comment, and a use of it.
	const QString spawn = temp.filePath(QStringLiteral("spawn.qc"));
	ok &= expect(write(spawn, "/*QUAKED monster_test (1 0 0) (-16 -16 -24) (16 16 40)\nA test monster.\n*/\nvoid() monster_test =\n{\n};\n\nvoid() use_spawn =\n{\n\tmonster_test();\n};\n"), "write spawn source");
	// A Doom 3 script whose qualified calls name one of two same-named functions.
	const QString script = temp.filePath(QStringLiteral("doors.script"));
	ok &= expect(write(script, "namespace map_test {\n\tvoid open_door() {\n\t}\n}\nnamespace map_other {\n\tvoid open_door() {\n\t}\n}\nvoid main() {\n\tmap_other::open_door();\n}\n"), "write Doom 3 script source");
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	{
		StudioSettings settings;
		settings.setCurrentProjectPath(temp.path());
		settings.setCodeRecoveryEnabled(false);
		settings.sync();
	}
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	{
		ApplicationShell shell;
		shell.openPathFromCommandLine(first);
		auto* editor = static_cast<StudioCodeEditor*>(shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor")));
		auto* worker = static_cast<CodeIndexWorker*>(shell.findChild<QObject*>(QStringLiteral("codeIndexWorker")));
		auto* indexAction = shell.findChild<QAction*>(QStringLiteral("code.index"));
		auto* definition = shell.findChild<QAction*>(QStringLiteral("code.goToDefinition"));
		auto* status = shell.findChild<QLabel*>(QStringLiteral("codeIndexStatus"));
		auto* cancel = shell.findChild<QPushButton*>(QStringLiteral("codeIndexCancel"));
		auto* refresh = shell.findChild<QPushButton*>(QStringLiteral("codeIndexRefresh"));
		auto* list = shell.findChild<QListWidget*>(QStringLiteral("codeIndex"));
		auto* panel = shell.findChild<QWidget*>(QStringLiteral("codeIndexPanel"));
		auto* activity = shell.findChild<QListWidget*>(QStringLiteral("activityTasks"));
		if (!editor || !worker || !indexAction || !definition || !status || !cancel || !refresh || !list || !panel || !activity) { return 1; }
		int starts = 0, finishes = 0, scannedFiles = -1;
		const auto onStart = worker->started;
		const auto onFinish = worker->completed;
		const auto onProgress = worker->progress;
		worker->started = [&]() { ++starts; onStart(); };
		worker->completed = [&](const auto& result) { ++finishes; onFinish(result); };
		worker->progress = [&](int files, int symbols) { scannedFiles = files; onProgress(files, symbols); };
		editor->selectAll();
		editor->insertPlainText(QStringLiteral("\nvoid() live_definition = {\n};\n"));
		QTextDocument* unsaved = editor->document();
		shell.openPathFromCommandLine(second);
		QTextDocument* caller = editor->document();
		QTextCursor cursor(caller);
		cursor.setPosition(3);
		editor->setTextCursor(cursor);
		const int requestedRevision = caller->revision();
		definition->trigger();
		ok &= expect(worker->busy() && editor->document() == caller && cancel->isEnabled(), "definition lookup starts background work without immediate navigation");
		const bool navigated = waitFor([&]() { return !worker->busy() && editor->document() == unsaved; });
		if (!expect(navigated && editor->textCursor().blockNumber() == 1 && unsaved->isModified(), "deferred lookup navigates to another tab's unsaved definition")) {
			std::cerr << "busy=" << worker->busy() << " atTarget=" << (editor->document() == unsaved)
				<< " targetDirty=" << unsaved->isModified() << " line=" << editor->textCursor().blockNumber()
				<< " cursor=" << editor->textCursor().position() << " revision=" << editor->document()->revision()
				<< " requestedRevision=" << requestedRevision << " callerRevision=" << caller->revision()
				<< " starts=" << starts << " finishes=" << finishes << " files=" << scannedFiles
				<< " indexStatus=" << status->text().toStdString()
				<< " status=" << shell.statusBar()->currentMessage().toStdString() << '\n';
			for (int row = 0; row < std::min(6, list->count()); ++row) { std::cerr << list->item(row)->text().toStdString() << '\n'; }
			return 1;
		}
		const QStringList completions = editor->completionsFor(QStringLiteral("live"));
		ok &= expect(starts == 1 && finishes == 1, "resuming navigation must reuse the completed index instead of starting another scan");
		ok &= expect(completions.contains(QStringLiteral("live_definition")) && !completions.contains(QStringLiteral("saved_definition")), "project completion uses live symbols instead of stale disk definitions");
		// With an index for this project, Go to Definition goes at once, even
		// while a refresh of it runs.
		shell.openPathFromCommandLine(second);
		cursor = QTextCursor(editor->document());
		cursor.setPosition(3);
		editor->setTextCursor(cursor);
		indexAction->trigger();
		ok &= expect(worker->busy(), "Index Code refreshes the index");
		definition->trigger();
		ok &= expect(editor->document() == unsaved && editor->textCursor().blockNumber() == 1, "Go to Definition uses the current index at once while a refresh runs");
		ok &= expect(waitFor([&]() { return !worker->busy(); }) && editor->document() == unsaved, "the refresh finishing does not move the caret again");
		indexAction->trigger();
		cancel->click();
		ok &= expect(waitFor([&]() { return !worker->busy(); }) && status->text().contains(QStringLiteral("cancelled")) && !cancel->isEnabled(), "cancel publishes an explicit terminal UI state");
		editor->completionsFor(QStringLiteral("live"));
		ok &= expect(!worker->busy(), "completion must not restart a cancelled scan on each keystroke");
		// A scan the user asks for is an Activity task; one the studio starts on
		// its own after an edit is not, and leaves the Activity selection alone.
		const auto indexTasks = [activity]() {
			int count = 0;
			for (int row = 0; row < activity->count(); ++row) {
				if (activity->item(row)->text().contains(QStringLiteral("Index Code"))) { ++count; }
			}
			return count;
		};
		const auto selectedTask = [activity]() { return activity->currentItem() ? activity->currentItem()->data(Qt::UserRole).toString() : QString(); };
		const int tasksBeforeRefresh = indexTasks();
		// The Index panel keeps the user's row across a refresh, and lists
		// project facts only (no fixed advice rows).
		QListWidgetItem* chosen = nullptr;
		for (int row = 0; row < list->count() && !chosen; ++row) {
			if (list->item(row)->text().contains(QStringLiteral("use_spawn"))) { chosen = list->item(row); }
		}
		if (!expect(chosen != nullptr, "the Index panel lists another file's symbol")) { return 1; }
		list->setCurrentItem(chosen);
		refresh->click();
		ok &= expect(waitFor([&]() { return !worker->busy(); }) && status->text().contains(QStringLiteral("ready")), "explicit refresh restarts indexing");
		ok &= expect(indexTasks() == tasksBeforeRefresh + 1, "a scan the user asks for is an Activity task");
		ok &= expect(list->currentItem() && list->currentItem()->text().contains(QStringLiteral("use_spawn")), "the Index panel keeps the selected symbol across a refresh");
		ok &= expect(list->findItems(QStringLiteral("Launch profiles"), Qt::MatchContains).isEmpty() && list->findItems(QStringLiteral("Build tasks"), Qt::MatchExactly).isEmpty(),
			"the Index panel carries no fixed advice rows");
		const int tasksBeforeEdit = indexTasks();
		const QString watchedTask = selectedTask();
		// Typing keeps the index: another tab's unsaved symbols are offered at
		// once from its text, and no scan follows an edit.
		shell.openPathFromCommandLine(second);
		if (!expect(editor->document() == caller, "back on the calling file")) { return 1; }
		pause(600);
		ok &= expect(waitFor([&]() { return !worker->busy(); }), "nothing is indexing before the edits");
		const int startsBeforeEdit = starts;
		const int rowsBeforeEdit = list->count();
		QTextCursor edit(unsaved);
		edit.select(QTextCursor::Document);
		edit.insertText(QStringLiteral("void() renamed_live = {\n};\n"));
		editor->selectAll();
		editor->insertPlainText(QStringLiteral("// completion probe\n"));
		if (!expect(editor->completionsFor(QStringLiteral("renamed")).contains(QStringLiteral("renamed_live")), "completion straight after typing offers another tab's unsaved symbols")) {
			ok = false;
			std::cerr << "completions: " << editor->completionsFor(QStringLiteral("renamed")).join(QLatin1Char(',')).toStdString() << "\nunsaved text: " << unsaved->toPlainText().toStdString() << '\n';
			for (int row = 0; row < list->count(); ++row) { std::cerr << "index row: " << list->item(row)->text().toStdString() << '\n'; }
		}
		ok &= expect(editor->completionsFor(QStringLiteral("save")).contains(QStringLiteral("saved_definition")) == false
			&& editor->completionsFor(QStringLiteral("use")).contains(QStringLiteral("use_spawn")), "project symbols stay available after an edit");
		ok &= expect(!editor->completionsFor(QStringLiteral("live")).contains(QStringLiteral("live_definition")), "removed live symbols do not linger in completion");
		ok &= expect(list->count() == rowsBeforeEdit && rowsBeforeEdit > 3, "Index rows survive typing");
		pause(900); // past any debounce
		ok &= expect(!worker->busy() && starts == startsBeforeEdit, "typing starts no index scan");
		if (!expect(indexTasks() == tasksBeforeEdit && !watchedTask.isEmpty() && selectedTask() == watchedTask,
				"a refresh after an edit is not an Activity task and leaves the Activity selection alone")) {
			std::cerr << "tasks before=" << tasksBeforeEdit << " after=" << indexTasks() << " starts=" << starts - startsBeforeEdit << '\n';
			ok = false;
		}
		ok &= expect(!studioWorkTracker().activeLabels().contains(QStringLiteral("Index Code")), "a finished scan is not left counted as work in progress");
		auto* filter = panel->findChild<QLineEdit*>(QStringLiteral("codeIndexFilter"));
		if (!filter) { return 1; }
		filter->setText(QStringLiteral("renamed_live"));
		ok &= expect(list->findItems(QStringLiteral("*renamed_live*"), Qt::MatchWildcard).size() == 1, "index filter finds current symbols without a new scan");
		filter->clear();
		// F12 on a spawn function goes straight to its definition: its QUAKED
		// comment is not a second place to pick from.
		shell.openPathFromCommandLine(spawn);
		cursor = QTextCursor(editor->document());
		cursor.setPosition(editor->toPlainText().indexOf(QStringLiteral("monster_test();")) + 3);
		editor->setTextCursor(cursor);
		definition->trigger();
		auto* picker = shell.findChild<QDialog*>(QStringLiteral("definitionPicker"));
		ok &= expect(editor->textCursor().blockNumber() == 3 && (!picker || !picker->isVisible()), "a spawn function's QUAKED comment does not turn Go to Definition into a picker");
		// In a Doom 3 script, F12 on ns::fn keeps the name qualified.
		shell.openPathFromCommandLine(script);
		cursor = QTextCursor(editor->document());
		cursor.setPosition(editor->toPlainText().indexOf(QStringLiteral("map_other::open_door();")) + 13);
		editor->setTextCursor(cursor);
		definition->trigger();
		ok &= expect(editor->textCursor().blockNumber() == 5 && (!picker || !picker->isVisible()), "a qualified Doom 3 script name goes to the function in its own namespace");
		// Go to Project Symbol lists other files' symbols and opens one.
		shell.openPathFromCommandLine(second);
		auto* projectSymbol = shell.findChild<QAction*>(QStringLiteral("code.goToProjectSymbol"));
		if (!projectSymbol) { return 1; }
		projectSymbol->trigger();
		auto* symbols = shell.findChild<QDialog*>(QStringLiteral("projectSymbolPicker"));
		auto* symbolList = symbols ? symbols->findChild<QListWidget*>() : nullptr;
		auto* symbolFilter = symbols ? symbols->findChild<QLineEdit*>() : nullptr;
		if (!expect(symbols && symbols->isVisible() && symbolList && symbolFilter, "Go to Project Symbol opens its picker")) { return 1; }
		symbolFilter->setText(QStringLiteral("use_spawn"));
		ok &= expect(waitFor([&]() { return symbolList->currentItem() && symbolList->currentItem()->text() == QStringLiteral("use_spawn"); }), "the picker finds a symbol in another file");
		Q_EMIT symbolList->itemActivated(symbolList->currentItem());
		ok &= expect(editor->toPlainText().contains(QStringLiteral("QUAKED monster_test")) && editor->textCursor().blockNumber() == 7, "choosing a project symbol opens its file at its line");
		// A refresh reads only what changed: saved files untouched since the last
		// scan are reused. (Open tabs are read from their text, not from disk.)
		const QString progs = temp.filePath(QStringLiteral("progs.src"));
		const QString cmake = temp.filePath(QStringLiteral("CMakeLists.txt"));
		const QString unopened = temp.filePath(QStringLiteral("unopened.qc"));
		ok &= expect(write(progs, "progs.dat\nfirst.qc\n") && write(cmake, "project(test)\n") && write(unopened, "void() unopened_definition = {\n};\n"), "write build entry point fixtures");
		for (const QString& fixture : {progs, cmake, unopened}) {
			QFile file(fixture);
			ok &= expect(file.open(QIODevice::ReadWrite) && file.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-60), QFileDevice::FileModificationTime), "age a saved fixture");
		}
		refresh->click();
		ok &= expect(waitFor([&]() { return !worker->busy(); }) && status->text().contains(QStringLiteral("ready")), "the first refresh reads the new files");
		refresh->click();
		ok &= expect(waitFor([&]() { return !worker->busy(); }) && status->text().contains(QStringLiteral("unchanged and not read again")), "a second refresh reuses the unchanged saved files");
		// Build entry points are rows: progs.src builds with Code > Build, others open.
		QListWidgetItem* progsRow = nullptr;
		QListWidgetItem* cmakeRow = nullptr;
		bool heading = false;
		for (int row = 0; row < list->count(); ++row) {
			const QString text = list->item(row)->text();
			heading |= text == QStringLiteral("Build entry points");
			if (text.startsWith(QStringLiteral("progs.src")) && text.contains(QStringLiteral("activate to build"))) { progsRow = list->item(row); }
			if (text.startsWith(QStringLiteral("CMakeLists.txt"))) { cmakeRow = list->item(row); }
		}
		if (!expect(heading && progsRow && cmakeRow && !progsRow->data(Qt::AccessibleTextRole).toString().isEmpty(), "the Index lists the build entry points as rows")) { return 1; }
		auto* build = shell.findChild<QAction*>(QStringLiteral("code.build"));
		if (!expect(build != nullptr, "Code > Build is registered")) { return 1; }
		// Counted, not run: no compiler is set up here.
		QObject::disconnect(build, &QAction::triggered, nullptr, nullptr);
		int builds = 0;
		QObject::connect(build, &QAction::triggered, &app, [&]() { ++builds; });
		Q_EMIT list->itemActivated(cmakeRow);
		ok &= expect(editor->toPlainText() == QStringLiteral("project(test)\n") && builds == 0, "activating a CMakeLists.txt row opens it");
		for (int row = 0; row < list->count(); ++row) {
			if (list->item(row)->text().startsWith(QStringLiteral("progs.src")) && list->item(row)->text().contains(QStringLiteral("activate to build"))) { progsRow = list->item(row); }
		}
		Q_EMIT list->itemActivated(progsRow);
		ok &= expect(editor->toPlainText() == QStringLiteral("progs.dat\nfirst.qc\n") && builds == 1, "activating a progs.src row opens it and runs Code > Build for it");
		for (QWidget* control : QVector<QWidget*> {cancel, refresh, list, filter}) {
			ok &= expect(!control->accessibleName().isEmpty() && control->focusPolicy() != Qt::NoFocus, "index controls expose accessible names and keyboard focus");
		}
		// Render the actual panel at both scales, without the unrelated shell's
		// large collection of asset previews affecting layout verification.
		auto* panelTabs = qobject_cast<QTabWidget*>(panel->parentWidget()->parentWidget());
		if (!panelTabs) { return 1; }
		const int panelIndex = panelTabs->indexOf(panel);
		const QString panelTitle = panelTabs->tabText(panelIndex);
		panelTabs->removeTab(panelIndex);
		panel->setParent(nullptr);
		for (int scale : {100, 200}) {
			ExpandedLabels translator;
			if (scale == 200) { app.installTranslator(&translator); }
			applyStudioTheme(app, studioThemeTokens(scale == 100 ? StudioTheme::Dark : StudioTheme::HighContrastDark, UiDensity::Standard, scale));
			refresh->setText(QCoreApplication::translate("slopstudio::ApplicationShell", "Refresh Index"));
			cancel->setText(QCoreApplication::translate("slopstudio::ApplicationShell", "Cancel"));
			filter->setPlaceholderText(QCoreApplication::translate("slopstudio::ApplicationShell", "Filter symbols and source paths"));
			panel->setLayoutDirection(scale == 100 ? Qt::LeftToRight : Qt::RightToLeft);
			panel->resize(scale == 100 ? 900 : 1400, scale == 100 ? 430 : 740);
			panel->show();
			refresh->click();
			ok &= expect(waitFor([&]() { return !worker->busy(); }), "rendered index refresh finishes");
			app.processEvents();
			ok &= expect(list->height() > 100 && status->width() > 300 && refresh->width() >= refresh->sizeHint().width(), "scaled RTL index keeps status, buttons, and results usable");
			QImage image(panel->size(), QImage::Format_ARGB32_Premultiplied);
			image.fill(Qt::transparent);
			panel->render(&image);
			const QString evidence = qEnvironmentVariable("SLOPSTUDIO_TEXT_TEST_EVIDENCE");
			if (!evidence.isEmpty()) { ok &= expect(image.save(QDir(evidence).filePath(QStringLiteral("code-index-%1.png").arg(scale))), "save index render evidence"); }
			if (scale == 200) { app.removeTranslator(&translator); }
		}
		panel->hide();
		panelTabs->insertTab(panelIndex, panel, panelTitle);
		// Switching projects while a scan is active retires its old results.
		std::cerr << "Starting project-switch check" << std::endl;
		indexAction->trigger();
		std::cerr << "Project-switch scan started" << std::endl;
		const QString elsewhere = temp.filePath(QStringLiteral("other-project"));
		QDir().mkpath(elsewhere);
		ok &= expect(saveProjectManifest(defaultProjectManifest(elsewhere, QStringLiteral("Second project"))), "create a recognized project-switch fixture");
		ok &= expect(write(QDir(elsewhere).filePath(QStringLiteral("other.qc")), "void() unrelated_project = {\n};\n"), "write replacement project");
		std::cerr << "Opening project-switch fixture" << std::endl;
		shell.openPathFromCommandLine(elsewhere);
		std::cerr << "Project-switch fixture opened" << std::endl;
		refresh->click();
		ok &= expect(waitFor([&]() { return !worker->busy(); }) && !editor->completionsFor(QStringLiteral("renamed")).contains(QStringLiteral("renamed_live")), "project changes cannot retain symbols from the retired project");
		std::cerr << "Project-switch check finished" << std::endl;
		// Until a new project's index exists, Go to Definition waits for it; a
		// scan finishing after the caret moved must never steal navigation.
		const QString elsewhereCaller = QDir(elsewhere).filePath(QStringLiteral("caller.qc"));
		ok &= expect(write(elsewhereCaller, "void() calls = { unrelated_project(); };\n"), "write a caller in the new project");
		const QString third = temp.filePath(QStringLiteral("third-project"));
		QDir().mkpath(third);
		ok &= expect(saveProjectManifest(defaultProjectManifest(third, QStringLiteral("Third project"))), "create another project");
		shell.openPathFromCommandLine(third);
		shell.openPathFromCommandLine(elsewhere);
		shell.openPathFromCommandLine(elsewhereCaller);
		QTextDocument* callerDocument = editor->document();
		cursor = QTextCursor(callerDocument);
		cursor.setPosition(editor->toPlainText().indexOf(QStringLiteral("unrelated_project")) + 2);
		editor->setTextCursor(cursor);
		definition->trigger();
		const bool deferred = worker->busy();
		cursor.setPosition(0);
		editor->setTextCursor(cursor);
		ok &= expect(deferred && waitFor([&]() { return !worker->busy(); }) && editor->document() == callerDocument && editor->textCursor().position() == 0, "caret movement invalidates automatic definition navigation");
	}
	std::cerr << "Code index UI shell destroyed" << std::endl;
	{
		// A loose file with no project indexes its own folder only: not the
		// folders below it, which may be a whole game install or Downloads.
		const QString loose = temp.filePath(QStringLiteral("loose"));
		QDir().mkpath(QDir(loose).filePath(QStringLiteral("sub")));
		const QString top = QDir(loose).filePath(QStringLiteral("top.qc"));
		ok &= expect(write(top, "void() loose_top = {\n};\n") && write(QDir(loose).filePath(QStringLiteral("beside.qc")), "void() loose_beside = {\n};\n")
			&& write(QDir(loose).filePath(QStringLiteral("sub/deep.qc")), "void() loose_deep = {\n};\n"), "write loose-file fixtures");
		{
			StudioSettings settings;
			settings.setCurrentProjectPath(QString());
			settings.sync();
		}
		ApplicationShell shell;
		shell.openPathFromCommandLine(top);
		auto* editor = static_cast<StudioCodeEditor*>(shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor")));
		auto* worker = static_cast<CodeIndexWorker*>(shell.findChild<QObject*>(QStringLiteral("codeIndexWorker")));
		auto* status = shell.findChild<QLabel*>(QStringLiteral("codeIndexStatus"));
		if (!editor || !worker || !status) { return 1; }
		editor->completionsFor(QStringLiteral("loose"));
		ok &= expect(waitFor([&]() { return !worker->busy(); }), "a loose file's folder is indexed");
		const QStringList names = editor->completionsFor(QStringLiteral("loose"));
		ok &= expect(names.contains(QStringLiteral("loose_beside")) && !names.contains(QStringLiteral("loose_deep")) && status->text().contains(QStringLiteral("open a project")),
			"a loose file's index reads its folder's files only, and says how to index more");
	}
	StudioSettings::setOverrideFilePath({});
	return ok ? 0 : 1;
}
