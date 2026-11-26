// The Levels page with an idTech4 map and its script: the Health tab's MAP
// SCRIPT section and Open Map Script. Offscreen only; no native input.

#include "app/application_shell.h"
#include "core/level_idtech4.h"
#include "core/studio_settings.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>
#include <iostream>

using namespace slopstudio;

namespace {

bool ok = true;

bool expect(bool value, const char* label, const QString& detail = {})
{
	if (!value) {
		ok = false;
		std::cerr << "FAIL: " << label;
		if (!detail.isEmpty()) {
			std::cerr << ": " << detail.toUtf8().constData();
		}
		std::cerr << std::endl;
	}
	return value;
}

bool until(const std::function<bool()>& ready)
{
	QElapsedTimer timer;
	timer.start();
	while (!ready() && timer.elapsed() < 30000) {
		QEventLoop loop;
		QTimer::singleShot(15, &loop, &QEventLoop::quit);
		loop.exec(QEventLoop::ExcludeUserInputEvents);
	}
	return ready();
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QStringList rows(const QListWidget* list)
{
	QStringList texts;
	for (int row = 0; list && row < list->count(); ++row) {
		texts << list->item(row)->text();
	}
	return texts;
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath("Fonts").toLocal8Bit());
#endif
	QApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return 1;
	}
	StudioSettings::setOverrideFilePath(temp.filePath("settings.ini"));
	StudioSettings settings;
	settings.setRestoreSession(false);
	settings.setReducedMotion(true);
	settings.setCurrentProjectPath(temp.path());
	settings.sync();

	const QString mapPath = temp.filePath("base/maps/test.map");
	const QString scriptPath = temp.filePath("base/maps/test.script");
	const QByteArray map("Version 2\n{\n\"classname\" \"worldspawn\"\n\"call\" \"map_test::main\"\n}\n"
		"{\n\"classname\" \"trigger_once\"\n\"name\" \"trigger_1\"\n\"origin\" \"0 0 32\"\n\"call\" \"map_test::open_door\"\n}\n"
		"{\n\"classname\" \"light\"\n\"name\" \"light_1\"\n\"origin\" \"0 0 128\"\n\"light_radius\" \"200 200 200\"\n}\n");
	const QByteArray script("namespace map_test {\n\tvoid main() {\n\t\t$door_9.open();\n\t}\n}\n");
	if (!expect(writeFile(mapPath, map) && writeFile(scriptPath, script), "fixtures are written")) {
		return 1;
	}

	ApplicationShell shell;
	shell.resize(1600, 1000);
	shell.show();
	shell.openPathFromCommandLine(mapPath);
	const auto action = [&](const char* id) { return shell.findChild<QAction*>(QLatin1String(id)); };
	if (QAction* levels = action("shell.mode.levels")) {
		levels->trigger();
	}
	if (!expect(until([&] { return shell.levelDocument().sourcePath == QFileInfo(mapPath).absoluteFilePath() && levelMapIsIdTech4(shell.levelDocument()); }),
			"the idTech4 map opens", shell.levelDocument().sourcePath)) {
		return 1;
	}

	auto* health = shell.findChild<QListWidget*>(QStringLiteral("levelMapHealth"));
	const auto healthHas = [&](const QString& text) {
		return rows(health).filter(text).size() > 0;
	};
	expect(health && until([&] { return healthHas(QStringLiteral("MAP SCRIPT")); }), "Health has a MAP SCRIPT section", rows(health).join(QStringLiteral(" | ")));
	expect(healthHas(QStringLiteral("script-call-missing")), "the trigger's missing function is listed", rows(health).join(QStringLiteral(" | ")));
	expect(healthHas(QStringLiteral("script-entity-missing")), "the script's missing entity is listed", rows(health).join(QStringLiteral(" | ")));

	QAction* open = action("map.openMapScript");
	if (expect(open != nullptr, "Open Map Script is registered")) {
		expect(open->isEnabled(), "Open Map Script is enabled for an idTech4 map");
		expect(!open->text().isEmpty() && !open->statusTip().isEmpty(), "Open Map Script has a label and a description");
		open->trigger();
		auto* editor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
		expect(editor && until([&] { return editor->toPlainText().contains(QStringLiteral("namespace map_test")); }),
			"Open Map Script shows the script on the Code page", editor ? editor->toPlainText().left(80) : QString());
	}

	if (!ok) {
		return 1;
	}
	std::cout << "level-idtech4-ui-smoke passed" << std::endl;
	return 0;
}
