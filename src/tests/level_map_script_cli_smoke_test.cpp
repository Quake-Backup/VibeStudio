// The map script CLI commands (cli/level_map_script.cpp): map script,
// map script-add-function and map script-new on a synthetic idTech4 map and
// script written by the test. Writes stay inside the test's temporary folder.

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include <cstdio>

namespace {

bool expect(bool condition, const char* label, const QString& detail = QString())
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s%s%s\n", label, detail.isEmpty() ? "" : ": ", qPrintable(detail));
	}
	return condition;
}

QByteArray read(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool write(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

struct Run {
	int exitCode = -1;
	QJsonObject json;
	QString output;
};

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (argc != 2 || !temp.isValid()) {
		std::fprintf(stderr, "usage: level_map_script_cli_smoke_test <slopstudio>\n");
		return 1;
	}
	const QString cli = QString::fromLocal8Bit(argv[1]);
	bool ok = true;
	const auto run = [&](const QStringList& arguments, bool json = true) {
		QProcess process;
		process.setWorkingDirectory(temp.path());
		QStringList all {QStringLiteral("--cli")};
		if (json) {
			all << QStringLiteral("--json");
		}
		all << QStringLiteral("--settings-file") << temp.filePath(QStringLiteral("cli.ini")) << QStringLiteral("map") << arguments;
		process.start(cli, all);
		Run result;
		if (!process.waitForStarted() || !process.waitForFinished(60000)) {
			process.kill();
			process.waitForFinished();
			result.output = QStringLiteral("timed out");
			return result;
		}
		const QByteArray out = process.readAllStandardOutput();
		result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
		result.output = QString::fromUtf8(out + process.readAllStandardError());
		result.json = QJsonDocument::fromJson(out).object();
		return result;
	};

	const QString base = temp.filePath(QStringLiteral("base"));
	const QString map = base + QStringLiteral("/maps/test/lab.map");
	const QString script = base + QStringLiteral("/maps/test/lab.script");
	ok &= expect(write(map, QByteArrayLiteral(
		"Version 2\n"
		"// entity 0\n{\n\"classname\" \"worldspawn\"\n\"call\" \"map_lab::main\"\n\"call2\" \"lab_shared\"\n}\n"
		"// entity 1\n{\n\"classname\" \"trigger_once\"\n\"name\" \"trigger_1\"\n\"origin\" \"0 0 0\"\n\"call\" \"map_lab::sub::close_door\"\n}\n"
		"// entity 2\n{\n\"classname\" \"func_door\"\n\"name\" \"door_1\"\n\"origin\" \"16 0 0\"\n}\n")), "map fixture");
	// CRLF on purpose: the edit must keep the file's line endings.
	const QByteArray scriptBytes = QByteArrayLiteral(
		"#include \"script/lab_include.script\"\r\n"
		"namespace map_lab {\r\n\r\nvoid main() {\r\n\t$door_1.open();\r\n\t$door_9.open();\r\n}\r\n\r\n}\r\n");
	ok &= expect(write(script, scriptBytes), "script fixture");
	ok &= expect(write(base + QStringLiteral("/script/lab_include.script"), QByteArrayLiteral("void lab_helper() {\n}\n")), "include fixture");
	ok &= expect(write(temp.filePath(QStringLiteral("shared/lab_shared.script")), QByteArrayLiteral("void lab_shared() {\n}\n")), "script folder fixture");
	ok &= expect(write(temp.filePath(QStringLiteral("quake.map")), QByteArrayLiteral("{\n\"classname\" \"worldspawn\"\n}\n")), "Quake map fixture");

	// map script: the report.
	Run report = run({QStringLiteral("script"), map});
	ok &= expect(report.exitCode == 0 && report.json.value(QStringLiteral("scriptFound")).toBool(), "map script reads the companion script", report.output);
	ok &= expect(report.json.value(QStringLiteral("calls")).toArray().size() == 3 && report.json.value(QStringLiteral("errorCount")).toInt() == 1
			&& report.json.value(QStringLiteral("sources")).toArray().size() == 2 && report.json.value(QStringLiteral("missingIncludes")).toArray().isEmpty(),
		"calls, the include read from the game folder, and the error for worldspawn's missing call2", report.output);
	bool missingDoor = false;
	bool missingClose = false;
	for (const QJsonValue& value : report.json.value(QStringLiteral("issues")).toArray()) {
		const QJsonObject issue = value.toObject();
		missingDoor |= issue.value(QStringLiteral("code")).toString() == QStringLiteral("script-entity-missing") && issue.value(QStringLiteral("line")).toInt() == 6;
		missingClose |= issue.value(QStringLiteral("code")).toString() == QStringLiteral("script-call-missing")
			&& issue.value(QStringLiteral("functionName")).toString() == QStringLiteral("map_lab::sub::close_door") && issue.value(QStringLiteral("canCreateFunction")).toBool()
			&& issue.value(QStringLiteral("objectId")).toString() == QStringLiteral("entity:1");
	}
	ok &= expect(missingDoor && missingClose, "issues name the missing entity and the missing function", report.output);
	report = run({QStringLiteral("script"), map, QStringLiteral("--script-folder"), temp.filePath(QStringLiteral("shared"))});
	ok &= expect(report.exitCode == 0 && report.json.value(QStringLiteral("errorCount")).toInt() == 0, "--script-folder adds the function worldspawn calls", report.output);
	Run textReport = run({QStringLiteral("script"), map}, false);
	ok &= expect(textReport.exitCode == 0 && textReport.output.contains(QStringLiteral("map_lab::main")) && textReport.output.contains(QStringLiteral("script-call-missing")),
		"the text report", textReport.output);
	Run bad = run({QStringLiteral("script")});
	ok &= expect(bad.exitCode == 2 && !bad.output.contains(QStringLiteral("Unknown")), "map script without a map is an option mistake", bad.output);
	bad = run({QStringLiteral("script"), temp.filePath(QStringLiteral("quake.map"))});
	ok &= expect(bad.exitCode == 4, "a map that is not idTech4 is refused", bad.output);
	bad = run({QStringLiteral("script"), temp.filePath(QStringLiteral("nothing.map"))});
	ok &= expect(bad.exitCode == 3, "a missing map", bad.output);
	bad = run({QStringLiteral("script"), map, QStringLiteral("--output"), script});
	ok &= expect(bad.exitCode == 2, "map script does not write", bad.output);

	// map script-add-function: dry run, then for real.
	const QStringList add {QStringLiteral("script-add-function"), map, QStringLiteral("map_lab::sub::close_door"), QStringLiteral("--output"), script, QStringLiteral("--overwrite")};
	Run added = run(add + QStringList {QStringLiteral("--dry-run")});
	ok &= expect(added.exitCode == 0 && added.json.value(QStringLiteral("dryRun")).toBool() && !added.json.value(QStringLiteral("scriptWritten")).toBool()
			&& read(script) == scriptBytes,
		"a dry run leaves the script as it was", added.output);
	added = run(add);
	const QByteArray changed = read(script);
	ok &= expect(added.exitCode == 0 && added.json.value(QStringLiteral("scriptWritten")).toBool() && added.json.value(QStringLiteral("line")).toInt() > 0
			&& added.json.value(QStringLiteral("createdNamespaces")).toArray().first().toString() == QStringLiteral("map_lab::sub"),
		"the function is added", added.output);
	const QByteArray tail = QByteArrayLiteral("\r\n}\r\n");
	ok &= expect(changed.startsWith(scriptBytes.left(scriptBytes.size() - tail.size() + 2)) && changed.endsWith(QByteArrayLiteral("}\r\n")) && !changed.contains("\n\n")
			&& changed.count('\n') == changed.count("\r\n") && changed.contains("void close_door() {\r\n"),
		"the script keeps its bytes and CRLF line endings around the insertion", QString::fromUtf8(changed));
	report = run({QStringLiteral("script"), map});
	bool resolved = false;
	for (const QJsonValue& value : report.json.value(QStringLiteral("calls")).toArray()) {
		resolved |= value.toObject().value(QStringLiteral("value")).toString() == QStringLiteral("map_lab::sub::close_door") && value.toObject().value(QStringLiteral("resolved")).toBool();
	}
	ok &= expect(resolved, "after the edit the trigger's call resolves", report.output);
	Run again = run(add);
	ok &= expect(again.exitCode == 0 && again.json.value(QStringLiteral("alreadyDefined")).toBool() && !again.json.value(QStringLiteral("scriptWritten")).toBool()
			&& read(script) == changed,
		"adding it again changes nothing", again.output);
	again = run({QStringLiteral("script-add-function"), map, QStringLiteral("lab_helper"), QStringLiteral("--output"), script, QStringLiteral("--overwrite")});
	ok &= expect(again.exitCode == 0 && again.json.value(QStringLiteral("alreadyDefined")).toBool()
			&& again.json.value(QStringLiteral("definedIn")).toString().endsWith(QStringLiteral("lab_include.script")),
		"a function an included script defines is not added", again.output);
	bad = run({QStringLiteral("script-add-function"), map, QStringLiteral("map_lab::other"), QStringLiteral("--output"), script});
	ok &= expect(bad.exitCode == 4 && read(script) == changed, "an existing output needs --overwrite", bad.output);
	bad = run({QStringLiteral("script-add-function"), map, QStringLiteral("not a name"), QStringLiteral("--output"), temp.filePath(QStringLiteral("x.script"))});
	ok &= expect(bad.exitCode == 4 && !QFile::exists(temp.filePath(QStringLiteral("x.script"))), "an invalid name is refused", bad.output);
	bad = run({QStringLiteral("script-add-function"), map, QStringLiteral("map_lab::x")});
	ok &= expect(bad.exitCode == 2, "script-add-function needs --output", bad.output);

	// map script-new.
	const QString fresh = temp.filePath(QStringLiteral("fresh.script"));
	Run created = run({QStringLiteral("script-new"), map, QStringLiteral("--output"), fresh});
	ok &= expect(created.exitCode == 0 && created.json.value(QStringLiteral("scriptWritten")).toBool() && created.json.value(QStringLiteral("worldspawnKey")).toString() == QStringLiteral("call3")
			&& created.json.value(QStringLiteral("mainFunction")).toString() == QStringLiteral("map_lab::main")
			&& read(fresh) == QByteArrayLiteral("namespace map_lab {\n\nvoid main() {\n\t\n}\n\n}\n"),
		"a new script from the template", created.output);
	bad = run({QStringLiteral("script-new"), map, QStringLiteral("--output"), fresh});
	ok &= expect(bad.exitCode == 4, "script-new does not replace a file without --overwrite", bad.output);
	created = run({QStringLiteral("script-new"), map, QStringLiteral("--output"), temp.filePath(QStringLiteral("dry.script")), QStringLiteral("--dry-run")}, false);
	ok &= expect(created.exitCode == 0 && !QFile::exists(temp.filePath(QStringLiteral("dry.script"))) && created.output.contains(QStringLiteral("call3")), "script-new dry run", created.output);

	// map script-graph: JSON, scopes, focus, and deterministic SVG export.
	const QString svgPath = temp.filePath(QStringLiteral("lab-flow.svg"));
	Run graphRun = run({QStringLiteral("script-graph"), map, QStringLiteral("--scope"), QStringLiteral("start"),
		QStringLiteral("--svg"), svgPath, QStringLiteral("--dry-run")});
	ok &= expect(graphRun.exitCode == 0 && graphRun.json.value(QStringLiteral("dryRun")).toBool()
			&& !graphRun.json.value(QStringLiteral("svgWritten")).toBool()
			&& !graphRun.json.value(QStringLiteral("nodes")).toArray().isEmpty()
			&& !QFile::exists(svgPath),
		"map script-graph dry-run builds graph JSON without writing SVG", graphRun.output);
	graphRun = run({QStringLiteral("script-graph"), map, QStringLiteral("--scope"), QStringLiteral("all"),
		QStringLiteral("--svg"), svgPath, QStringLiteral("--overwrite")});
	ok &= expect(graphRun.exitCode == 0 && graphRun.json.value(QStringLiteral("svgWritten")).toBool()
			&& read(svgPath).contains("<svg ") && read(svgPath).contains("main"),
		"map script-graph writes deterministic SVG diagram", graphRun.output);
	Run focusGraph = run({QStringLiteral("script-graph"), map, QStringLiteral("--focus"), QStringLiteral("trigger_1")});
	ok &= expect(focusGraph.exitCode == 0 && focusGraph.json.value(QStringLiteral("scope")).toString() == QStringLiteral("focus")
			&& focusGraph.json.value(QStringLiteral("focusNode")).toString() == QStringLiteral("entity:1"),
		"map script-graph --focus narrows graph around entity", focusGraph.output);
	bad = run({QStringLiteral("script-graph"), map, QStringLiteral("--scope"), QStringLiteral("invalid")});
	ok &= expect(bad.exitCode == 2, "invalid --scope exits 2", bad.output);
	bad = run({QStringLiteral("script-graph"), map, QStringLiteral("--svg"), svgPath});
	ok &= expect(bad.exitCode == 4, "existing --svg requires --overwrite", bad.output);

	if (!ok) {
		return 1;
	}
	std::fprintf(stdout, "level-map-script-cli-smoke: ok\n");
	return 0;
}
