#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/code_index_worker.h"
#include "app/code_language_panel.h"
#include "app/studio_progress.h"
#include "app/studio_theme.h"
#include "core/project_manifest.h"
#include "tests/language_server_fixture.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFont>
#include <QHash>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QTranslator>

using namespace slopstudio;
namespace {
bool expect(bool condition, const char* text) { if (!condition) { std::cerr << text << '\n'; } return condition; }
bool wait(const std::function<bool()>& ready, int ms = 10000)
{
	QElapsedTimer elapsed; elapsed.start();
	while (!ready() && elapsed.elapsed() < ms) { QCoreApplication::processEvents(QEventLoop::AllEvents, 10); QThread::msleep(2); }
	return ready();
}
bool write(const QString& path, const QByteArray& bytes) { QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(); }
QByteArray read(const QString& path) { QFile file(path); return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray(); }
QJsonObject preferences(const QString& executable, const QString& mode = QStringLiteral("incremental"))
{
	return {{QStringLiteral("program"), executable}, {QStringLiteral("arguments"), QJsonArray {QStringLiteral("--fixture"), mode}},
		{QStringLiteral("language"), QStringLiteral("cpp")}, {QStringLiteral("extensions"), QStringLiteral("cpp;h")}};
}
class Expanded final : public QTranslator {
public:
	bool isEmpty() const override { return false; }
	QString translate(const char* context, const char* source, const char*, int) const override
	{
		if (QByteArray(context) != "slopstudio::CodeLanguagePanel" && QByteArray(context) != "LanguageServer") { return {}; }
		const auto text = QString::fromUtf8(source); return text + QStringLiteral(" ~").repeated(text.size() / 6);
	}
};
}
int main(int argc, char** argv)
{
	if (argc > 1 && QByteArray(argv[1]) == "--fixture") { QCoreApplication app(argc, argv); return runLanguageServerFixture(app.arguments().value(2)); }
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif
	QTemporaryDir temp; if (!temp.isValid()) { return 1; }
	bool ok = true;
	for (const int scale : {100, 200}) {
		Expanded translator; if (scale == 200) { app.installTranslator(&translator); }
		applyStudioTheme(app, studioThemeTokens(scale == 200 ? StudioTheme::HighContrastDark : StudioTheme::Dark, UiDensity::Standard, scale));
		CodeLanguagePanel panel; panel.setRootPath(temp.path()); panel.setPreferences(preferences(app.applicationFilePath()));
		panel.setLayoutDirection(scale == 200 ? Qt::RightToLeft : Qt::LeftToRight); panel.resize(scale == 200 ? 1700 : 1000, scale == 200 ? 850 : 500); panel.show(); app.processEvents();
		panel.findChild<QToolButton*>(QStringLiteral("languageServerDetails"))->setChecked(true); app.processEvents();
		ok &= expect(panel.client()->state() == QStringLiteral("stopped"), "configuration must never start a server implicitly");
		for (const auto& name : {QStringLiteral("languageServerProgram"), QStringLiteral("languageServerLanguage"), QStringLiteral("languageServerExtensions"), QStringLiteral("languageServerConnect")}) {
			auto* field = panel.findChild<QWidget*>(name); ok &= expect(field && !field->accessibleName().isEmpty() && field->focusPolicy() != Qt::NoFocus, "server controls must be named and keyboard focusable");
		}
		const auto evidence = qEnvironmentVariable("SLOPSTUDIO_LANGUAGE_TEST_EVIDENCE");
		if (!evidence.isEmpty()) { QImage image(panel.size(), QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent); panel.render(&image); ok &= expect(image.save(QDir(evidence).filePath(QStringLiteral("language-server-%1.png").arg(scale))), "render scaled language configuration"); }
		if (scale == 200) { app.removeTranslator(&translator); }
	}
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	// Profiles per project: several, remembered with the project, and the
	// studio default where a project has none of its own.
	{
		QHash<QString, QJsonObject> stored;
		CodeLanguagePanel panel;
		panel.loadProjectProfiles = [&](const QString& root) { return stored.value(root); };
		panel.saveProjectProfiles = [&](const QString& root, const QJsonObject& profiles) { if (profiles.isEmpty()) { stored.remove(root); } else { stored.insert(root, profiles); } };
		panel.setFallbackPreferences(preferences(app.applicationFilePath()));
		const QString first = temp.filePath(QStringLiteral("profiles-first")), second = temp.filePath(QStringLiteral("profiles-second"));
		QDir().mkpath(first); QDir().mkpath(second);
		panel.setRootPath(first); panel.show(); app.processEvents();
		auto* profileBox = panel.findChild<QComboBox*>(QStringLiteral("languageServerProfile"));
		auto* language = panel.findChild<QLineEdit*>(QStringLiteral("languageServerLanguage"));
		auto* extensions = panel.findChild<QLineEdit*>(QStringLiteral("languageServerExtensions"));
		if (!profileBox || !language || !extensions) { return 1; }
		ok &= expect(panel.profileCount() == 1 && profileBox->count() == 1 && profileBox->currentText().contains(QStringLiteral("Studio default"))
				&& panel.preferences().value(QStringLiteral("program")).toString() == app.applicationFilePath() && stored.isEmpty(),
			"a project without profiles shows the studio default and stores nothing");
		for (const auto& name : {QStringLiteral("languageServerProfile"), QStringLiteral("languageServerAddProfile"), QStringLiteral("languageServerRemoveProfile"), QStringLiteral("languageServerAutomatic")}) {
			auto* control = panel.findChild<QWidget*>(name);
			ok &= expect(control && !control->accessibleName().isEmpty() && control->focusPolicy() != Qt::NoFocus, "profile controls are named and keyboard focusable");
		}
		ok &= expect(panel.addProfile(QStringLiteral("quakec")) == 1 && panel.profileCount() == 2 && panel.currentProfile() == 1 && profileBox->currentIndex() == 1
				&& language->text() == QStringLiteral("quakec") && extensions->text() == QStringLiteral("qc;qh")
				&& stored.size() == 1 && stored.value(QDir::cleanPath(first)).value(QStringLiteral("profiles")).toArray().size() == 2,
			"Add Profile adds a QuakeC profile beside the studio default and remembers both for the project");
		QJsonObject quakec = preferences(app.applicationFilePath());
		quakec.insert(QStringLiteral("language"), QStringLiteral("quakec")); quakec.insert(QStringLiteral("extensions"), QStringLiteral("qc;qh"));
		panel.setPreferences(quakec);
		profileBox->setCurrentIndex(0);
		const QJsonObject remembered = stored.value(QDir::cleanPath(first));
		ok &= expect(panel.currentProfile() == 0 && language->text() == QStringLiteral("cpp") && remembered.value(QStringLiteral("current")).toInt() == 0
				&& remembered.value(QStringLiteral("profiles")).toArray().at(1).toObject().value(QStringLiteral("program")).toString() == app.applicationFilePath(),
			"switching profiles keeps each one's setup and remembers which is shown");
		panel.setRootPath(second);
		ok &= expect(panel.profileCount() == 1 && language->text() == QStringLiteral("cpp"), "another project without profiles shows the studio default");
		panel.setRootPath(first);
		ok &= expect(panel.profileCount() == 2 && panel.currentProfile() == 0 && profileBox->itemText(1).contains(QStringLiteral("quakec")), "a project's profiles come back with it");
		panel.setCurrentProfile(1);
		ok &= expect(panel.removeProfile() && panel.profileCount() == 1 && stored.value(QDir::cleanPath(first)).value(QStringLiteral("profiles")).toArray().size() == 1,
			"Remove Profile forgets the shown profile for the project");
		ok &= expect(panel.removeProfile() && panel.profileCount() == 1 && stored.isEmpty() && profileBox->currentText().contains(QStringLiteral("Studio default")),
			"removing the project's last profile returns it to the studio default");
	}
	// Connect automatically: an explicit opt-in that records the program's
	// path and SHA-256; a changed or moved program is refused, never started.
	{
		QHash<QString, QJsonObject> stored;
		QStringList open, refusals;
		CodeLanguagePanel panel;
		panel.loadProjectProfiles = [&](const QString& root) { return stored.value(root); };
		panel.saveProjectProfiles = [&](const QString& root, const QJsonObject& profiles) { if (profiles.isEmpty()) { stored.remove(root); } else { stored.insert(root, profiles); } };
		panel.openDocuments = [&]() { return open; };
		panel.automaticConnectionRefused = [&](const QString& message) { refusals << message; };
		const QString project = temp.filePath(QStringLiteral("automatic")), elsewhere = temp.filePath(QStringLiteral("automatic-other"));
		QDir().mkpath(project); QDir().mkpath(elsewhere);
		// A stand-in program: it is approved and checked, never started here.
		const QString program = QDir(project).filePath(QStringLiteral("server.cmd"));
		ok &= expect(write(program, "@echo approved\r\n"), "write the stand-in server program");
		panel.setRootPath(project);
		QJsonObject setup = preferences(program); setup.insert(QStringLiteral("program"), QDir::fromNativeSeparators(program));
		panel.setPreferences(setup);
		auto* automatic = panel.findChild<QCheckBox*>(QStringLiteral("languageServerAutomatic"));
		auto* approval = panel.findChild<QLabel*>(QStringLiteral("languageServerApproval"));
		auto* status = panel.findChild<QLabel*>(QStringLiteral("languageServerStatus"));
		if (!automatic || !approval || !status) { return 1; }
		const QString digest = QString::fromLatin1(QCryptographicHash::hash(read(program), QCryptographicHash::Sha256).toHex());
		automatic->setChecked(true);
		ok &= expect(wait([&]() { return panel.approvedSha256() == digest; }) && panel.approvedProgram() == QDir::fromNativeSeparators(program)
				&& stored.value(QDir::cleanPath(project)).value(QStringLiteral("profiles")).toArray().at(0).toObject().value(QStringLiteral("automatic")).toObject().value(QStringLiteral("sha256")).toString() == digest
				&& approval->text().contains(digest.left(16)) && panel.shownClient()->state() == QStringLiteral("stopped"),
			"Connect automatically records the program's path and SHA-256 and starts nothing");
		ok &= expect(write(program, "@echo changed\r\n"), "change the approved program");
		open = {QDir(project).filePath(QStringLiteral("game.cpp"))};
		panel.connectAutomatically();
		ok &= expect(wait([&]() { return refusals.size() == 1; }) && refusals.first().contains(QStringLiteral("changed")) && panel.shownClient()->state() == QStringLiteral("stopped")
				&& status->text().contains(QStringLiteral("changed")), "a changed program is refused and needs approval again");
		panel.connectAutomatically();
		wait([] { return false; }, 300);
		ok &= expect(refusals.size() == 1, "a refused profile is not tried again this session");
		ok &= expect(QFile::remove(program), "move the approved program away");
		panel.setRootPath(elsewhere); panel.setRootPath(project);
		ok &= expect(wait([&]() { return refusals.size() == 2; }) && refusals.last().contains(QStringLiteral("missing")) && panel.shownClient()->state() == QStringLiteral("stopped"),
			"reopening the project refuses a missing program too");
		automatic->setChecked(false);
		ok &= expect(!panel.automaticConnection() && panel.approvedSha256().isEmpty()
				&& !stored.value(QDir::cleanPath(project)).value(QStringLiteral("profiles")).toArray().at(0).toObject().contains(QStringLiteral("automatic")),
			"clearing Connect automatically forgets the approval");
	}
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	{ StudioSettings settings; settings.setCurrentProjectPath(temp.path()); settings.setLanguageServerPreferences(preferences(app.applicationFilePath())); settings.sync(); }
	const QString path = temp.filePath(QStringLiteral("source.cpp")), second = temp.filePath(QStringLiteral("second.cpp"));
	const QByteArray source = QStringLiteral("bad 🌍\n  definition\n").toUtf8();
	ok &= expect(write(path, source) && write(second, "bad second\n  definition\n"), "write language service fixtures");
	const QString helpers = temp.filePath(QStringLiteral("helpers.cpp")), caller = temp.filePath(QStringLiteral("caller.cpp")), legacy = temp.filePath(QStringLiteral("legacy.cpp"));
	// A UTF-32 file opens as a read-only preview, which cannot be shared.
	ok &= expect(write(helpers, "int helper(int value) {\n\treturn value;\n}\n") && write(caller, "int main() { return helper(1); }\n")
		&& write(legacy, QByteArray("\xff\xfe\x00\x00i\x00\x00\x00n\x00\x00\x00t\x00\x00\x00\n\x00\x00\x00", 20)), "write index fallback fixtures");
	QTimer modalGuard;
	QObject::connect(&modalGuard, &QTimer::timeout, &app, [&]() { if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) { ok &= expect(false, "unexpected modal dialog during direct language service test"); dialog->reject(); } }); modalGuard.start(100);
	{
		ApplicationShell shell; shell.openPathFromCommandLine(path);
		auto* panel = shell.findChild<CodeLanguagePanel*>();
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		auto* problems = shell.findChild<QListWidget*>(QStringLiteral("codeDiagnostics"));
		auto* definition = shell.findChild<QAction*>(QStringLiteral("code.goToDefinition"));
		if (!panel || !editor || !problems || !definition) { return 1; }
		ok &= expect(panel->client()->state() == QStringLiteral("stopped"), "restored preferences do not grant startup consent");
		panel->connectServer();
		ok &= expect(wait([&]() { return panel->client()->diagnostics(path).received; }) && panel->client()->ready(), "explicit connection synchronizes the active document");
		// Problems follows a report on the next event-loop pass (reports are coalesced).
		bool marked = false;
		wait([&]() { marked = false; for (int row = 0; row < problems->count(); ++row) { marked |= problems->item(row)->data(Qt::UserRole + 8).toInt() > 0; } return marked; });
		ok &= expect(marked, "Problems merges versioned language server diagnostics");
		definition->trigger();
		ok &= expect(wait([&]() { return editor->textCursor().position() == editor->toPlainText().indexOf(QStringLiteral("definition")); }), "F12 resolves the live server LocationLink into the editor");
		editor->setTextCursor(editor->document()->find(QStringLiteral("bad"))); editor->insertPlainText(QStringLiteral("good"));
		ok &= expect(wait([&]() { const auto report = panel->client()->diagnostics(path); return report.received && report.items.isEmpty(); })
			&& editor->document()->isModified() && read(path) == source, "live edits update diagnostics while retaining unsaved text and original disk bytes");
		shell.openPathFromCommandLine(second); editor->insertPlainText(QStringLiteral("unsaved ")); shell.openPathFromCommandLine(path);
		ok &= expect(wait([&]() { return panel->client()->matchesDocument(second, QStringLiteral("unsaved bad second\n  definition\n")); }) && panel->client()->synchronizedDocuments() == 2,
			"inactive open documents share their current unsaved text");
		shell.createCodeDocument(); editor->insertPlainText(QStringLiteral("private untitled bad"));
		panel->synchronizeNow(); ok &= expect(panel->client()->synchronizedDocuments() == 2, "untitled documents are excluded from project language sharing");
		shell.openPathFromCommandLine(path);
		panel->client()->stop(); ok &= expect(wait([&]() { return panel->client()->state() == QStringLiteral("stopped"); }) && panel->client()->documentVersion(path) == 0, "disconnect clears document versions and stops the process");
		shell.openPathFromCommandLine(second);
		panel->setPreferences(preferences(app.applicationFilePath(), QStringLiteral("unversioned"))); panel->connectServer();
		ok &= expect(wait([&]() { return panel->client()->diagnostics(second).received; }), "connect an unversioned diagnostic provider");
		bool unversioned = false;
		wait([&]() {
			unversioned = false;
			for (int row = 0; row < problems->count(); ++row) {
				auto* item = problems->item(row);
				if (item->data(Qt::UserRole + 8).isValid()) {
					unversioned |= item->text().contains(QStringLiteral("unversioned")) && !item->flags().testFlag(Qt::ItemIsSelectable) && !item->data(Qt::UserRole).isValid();
				}
			}
			return unversioned;
		});
		ok &= expect(unversioned, "unversioned diagnostic rows explain why source navigation is unavailable");
		panel->client()->stop(); ok &= expect(wait([&]() { return panel->client()->state() == QStringLiteral("stopped"); }), "stop the unversioned diagnostic provider");
		shell.openPathFromCommandLine(path);
		panel->setPreferences(preferences(app.applicationFilePath(), QStringLiteral("slow"))); panel->connectServer();
		ok &= expect(wait([&]() { return panel->client()->diagnostics(path).received; }), "reconnect to a delayed provider");
		QTextCursor caret(editor->document()); caret.setPosition(0); editor->setTextCursor(caret); definition->trigger();
		caret.setPosition(1); editor->setTextCursor(caret);
		ok &= expect(wait([&]() { return panel->client()->pendingRequests() == 0; }) && editor->textCursor().position() == 1, "moving the caret retires late definition navigation");
		auto* indexAction = shell.findChild<QAction*>(QStringLiteral("code.index"));
		auto* worker = static_cast<CodeIndexWorker*>(shell.findChild<QObject*>(QStringLiteral("codeIndexWorker")));
		auto* status = panel->findChild<QLabel*>(QStringLiteral("languageServerStatus"));
		auto* activity = shell.findChild<QListWidget*>(QStringLiteral("activityTasks"));
		if (!indexAction || !worker || !status || !activity) { return 1; }
		const auto activityCount = [activity](const QString& title) {
			int count = 0;
			for (int row = 0; row < activity->count(); ++row) { count += activity->item(row)->text().contains(title) ? 1 : 0; }
			return count;
		};
		// With the index armed, typing no longer restarts it and retires the
		// server's reply: F12 shortly after an edit still navigates.
		indexAction->trigger();
		ok &= expect(wait([&]() { return !worker->busy(); }), "the project index is built");
		editor->moveCursor(QTextCursor::End); editor->insertPlainText(QStringLiteral("// typed\n"));
		wait([] { return false; }, 150);
		caret.setPosition(0); editor->setTextCursor(caret); definition->trigger();
		ok &= expect(wait([&]() { return editor->textCursor().blockNumber() == 1 && editor->textCursor().positionInBlock() == 2; }, 5000) && !worker->busy(),
			"a delayed definition reply after typing is used, and typing starts no index scan");
		// A read-only preview is not shared, and the connection stays up.
		shell.openPathFromCommandLine(legacy);
		panel->synchronizeNow();
		if (!expect(panel->client()->ready() && panel->unsharedDocuments().contains(legacy) && status->text().contains(QStringLiteral("legacy.cpp")), "an unshareable open file is skipped and named instead of ending the connection")) {
			ok = false;
			std::cerr << "ready=" << panel->client()->ready() << " unshared=" << panel->unsharedDocuments().join(QLatin1Char(',')).toStdString() << " readOnly=" << editor->isReadOnly()
				<< " status=" << status->text().toStdString() << '\n';
		}
		shell.openPathFromCommandLine(path);
		// A server with no answer falls back to the project index.
		panel->client()->stop(); wait([&]() { return panel->client()->state() == QStringLiteral("stopped"); });
		panel->setPreferences(preferences(app.applicationFilePath(), QStringLiteral("definition-empty"))); panel->connectServer();
		shell.openPathFromCommandLine(caller);
		ok &= expect(wait([&]() { return panel->client()->diagnostics(caller).received; }), "connect a provider without definitions");
		caret = QTextCursor(editor->document()); caret.setPosition(editor->toPlainText().indexOf(QStringLiteral("helper")) + 2); editor->setTextCursor(caret);
		definition->trigger();
		if (!expect(wait([&]() { return editor->toPlainText().startsWith(QStringLiteral("int helper")) && editor->textCursor().blockNumber() == 0; }), "an empty server reply opens the indexed definition")) {
			ok = false;
			std::cerr << "file text=" << editor->toPlainText().left(60).toStdString() << " status=" << shell.statusBar()->currentMessage().toStdString() << " indexing=" << worker->busy() << '\n';
		}
		ok &= expect(shell.statusBar()->currentMessage().contains(QStringLiteral("found no definition")), "the status bar says the project index answered");
		// A crash after the server was ready restarts it once, visibly.
		const int restartsBefore = activityCount(QStringLiteral("Restart Language Server"));
		panel->client()->stop(); wait([&]() { return panel->client()->state() == QStringLiteral("stopped"); });
		panel->setPreferences(preferences(app.applicationFilePath(), QStringLiteral("crash-on-definition"))); panel->connectServer();
		ok &= expect(wait([&]() { return panel->client()->ready(); }), "connect the crashing provider");
		caret = QTextCursor(editor->document()); caret.setPosition(5); editor->setTextCursor(caret); definition->trigger();
		ok &= expect(wait([&]() { return panel->client()->state() == QStringLiteral("failed"); }) && wait([&]() { return panel->client()->ready() && panel->autoRestartAttempt() == 1; })
			&& activityCount(QStringLiteral("Restart Language Server")) == restartsBefore + 1, "a crashed server restarts automatically with an Activity note");
		// Palette commands restart, disconnect and connect it.
		auto* restart = shell.findChild<QAction*>(QStringLiteral("code.languageServer.restart"));
		auto* disconnect = shell.findChild<QAction*>(QStringLiteral("code.languageServer.disconnect"));
		auto* reconnect = shell.findChild<QAction*>(QStringLiteral("code.languageServer.connect"));
		if (!restart || !disconnect || !reconnect) { return 1; }
		const int startsBefore = activityCount(QStringLiteral("Language Server"));
		restart->trigger();
		ok &= expect(wait([&]() { return panel->client()->ready() && activityCount(QStringLiteral("Language Server")) > startsBefore; }) && panel->autoRestartAttempt() == 0, "Restart Language Server starts the server again");
		disconnect->trigger();
		ok &= expect(wait([&]() { return panel->client()->state() == QStringLiteral("stopped"); }), "Disconnect Language Server stops it");
		// Server progress shows in the panel and counts as work in progress.
		panel->setPreferences(preferences(app.applicationFilePath(), QStringLiteral("progress"))); reconnect->trigger();
		ok &= expect(wait([&]() { return status->text().contains(QStringLiteral("Indexing fixture")) && status->text().contains(QStringLiteral("50%"))
			&& studioWorkTracker().activeLabels().contains(QStringLiteral("Indexing fixture")); }), "server progress is shown and tracked");
		wait([&]() { return panel->client()->synchronizedDocuments() > 0; });
		editor->insertPlainText(QStringLiteral(" "));
		ok &= expect(wait([&]() { return !studioWorkTracker().activeLabels().contains(QStringLiteral("Indexing fixture")) && !status->text().contains(QStringLiteral("Indexing fixture")); }), "ended progress leaves nothing busy");
		editor->undo();
		// The log grows at its end and keeps the reader's place.
		panel->client()->stop(); wait([&]() { return panel->client()->state() == QStringLiteral("stopped"); });
		auto* log = panel->findChild<QPlainTextEdit*>(QStringLiteral("languageServerLog"));
		auto* details = panel->findChild<QToolButton*>(QStringLiteral("languageServerDetails"));
		if (!log || !details) { return 1; }
		shell.show(); app.processEvents(); details->setChecked(true); app.processEvents();
		panel->setPreferences(preferences(app.applicationFilePath(), QStringLiteral("chatty"))); panel->connectServer();
		ok &= expect(wait([&]() { return log->toPlainText().contains(QStringLiteral("chatty line 39")); }), "server log lines arrive");
		for (int round = 0; round < 2; ++round) {
			const int blocks = log->blockCount(); editor->insertPlainText(QStringLiteral(" "));
			ok &= expect(wait([&]() { return log->blockCount() >= blocks + 40; }), "more server log lines arrive");
		}
		auto* bar = log->verticalScrollBar(); const int place = bar->maximum() / 2; bar->setValue(place);
		const int blocks = log->blockCount();
		editor->insertPlainText(QStringLiteral(" "));
		ok &= expect(wait([&]() { return log->blockCount() >= blocks + 40; }) && bar->maximum() > 0 && bar->value() == place, "new log lines are appended without moving the view");
		for (int round = 0; round < 3; ++round) { editor->undo(); }
		const QString other = temp.filePath(QStringLiteral("other-project")); QDir().mkpath(other);
		ok &= expect(saveProjectManifest(defaultProjectManifest(other, QStringLiteral("Other project"))), "create a recognized project fixture");
		shell.openPathFromCommandLine(other);
		ok &= expect(wait([&]() { return panel->client()->state() == QStringLiteral("stopped"); }) && panel->client()->synchronizedDocuments() == 0, "switching projects stops the old connection without auto-restarting");
	}
	// In the studio: an approved server connects by itself once the project
	// opens a file it reads, as an Activity task; nothing starts before that.
	{
		const QString project = temp.filePath(QStringLiteral("automatic-project"));
		QDir().mkpath(project);
		ok &= expect(saveProjectManifest(defaultProjectManifest(project, QStringLiteral("Automatic project"))), "create the automatic connection project");
		const QString source = QDir(project).filePath(QStringLiteral("automatic.cpp"));
		ok &= expect(write(source, "bad automatic\n  definition\n"), "write the automatic connection source");
		QJsonObject profile = preferences(app.applicationFilePath());
		profile.insert(QStringLiteral("automatic"), QJsonObject {{QStringLiteral("program"), app.applicationFilePath()},
			{QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(read(app.applicationFilePath()), QCryptographicHash::Sha256).toHex())}});
		{
			StudioSettings settings; settings.setCurrentProjectPath(project); settings.setRestoreSession(false);
			settings.setProjectLanguageServers(project, {{QStringLiteral("profiles"), QJsonArray {profile}}, {QStringLiteral("current"), 0}}); settings.sync();
		}
		ApplicationShell shell;
		auto* panel = shell.findChild<CodeLanguagePanel*>();
		auto* activity = shell.findChild<QListWidget*>(QStringLiteral("activityTasks"));
		if (!panel || !activity) { return 1; }
		const auto automaticTasks = [activity]() {
			int count = 0;
			for (int row = 0; row < activity->count(); ++row) { count += activity->item(row)->text().contains(QStringLiteral("Connect Language Server Automatically")) ? 1 : 0; }
			return count;
		};
		wait([] { return false; }, 800);
		ok &= expect(panel->shownClient()->state() == QStringLiteral("stopped") && automaticTasks() == 0, "an approved server does not start while none of its files is open");
		shell.openPathFromCommandLine(source);
		ok &= expect(wait([&]() { return panel->client()->ready() && panel->client()->diagnostics(source).received; }, 30000) && automaticTasks() == 1 && panel->startedAutomatically(panel->client()),
			"opening a matching file connects the approved server automatically, listed in Activity");
	}
	modalGuard.stop(); StudioSettings::setOverrideFilePath({});
	return ok ? 0 : 1;
}
