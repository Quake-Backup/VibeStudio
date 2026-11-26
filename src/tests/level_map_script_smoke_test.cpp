// idTech4 map scripts (core/level_map_script.h): the companion script path,
// the report linking a map's call keys and the script's $name references to
// functions and entities, the issues in the Levels style, and the two edits
// (a stub for a missing function, a new script). Synthetic map and scripts
// written by the test; a `Version 2` header makes the map idTech4.

#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/level_map_script.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <cstdio>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* label, const QString& detail = QString())
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s%s%s\n", label, detail.isEmpty() ? "" : ": ", qPrintable(detail));
	}
	return condition;
}

QByteArray labMap()
{
	return QByteArrayLiteral(
		"Version 2\n"
		"// entity 0\n{\n\"classname\" \"worldspawn\"\n\"call\" \"map_lab::main\"\n\"call2\" \"missing_fn\"\n"
		"// primitive 0\n{\n brushDef3\n {\n"
		"  ( 0 0 1 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 0 -1 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 1 0 0 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( -1 0 0 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 1 0 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 -1 0 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		" }\n}\n}\n"
		"// entity 1\n{\n\"classname\" \"trigger_once\"\n\"name\" \"trigger_1\"\n\"origin\" \"0 0 0\"\n\"call\" \"map_lab::open_door\"\n}\n"
		"// entity 2\n{\n\"classname\" \"trigger_multiple\"\n\"name\" \"trigger_2\"\n\"origin\" \"0 0 0\"\n\"call\" \"map_lab::sub::close_door\"\n}\n"
		"// entity 3\n{\n\"classname\" \"func_door\"\n\"name\" \"door_1\"\n\"origin\" \"16 0 0\"\n}\n"
		"// entity 4\n{\n\"classname\" \"target_callobjectfunction\"\n\"name\" \"tcof_1\"\n\"origin\" \"0 16 0\"\n\"call\" \"activate\"\n}\n"
		"// entity 5\n{\n\"classname\" \"trigger_once\"\n\"name\" \"trigger_empty\"\n\"origin\" \"0 32 0\"\n\"call\" \"\"\n}\n");
}

const QString kLabScript = QStringLiteral(
	"namespace map_lab {\n"        // 1
	"\n"                            // 2
	"void open_door() {\n"          // 3
	"\t$door_1.open();\n"           // 4
	"\t$Door_1.close();\n"          // 5
	"\t$door_missing.open();\n"     // 6
	"\tsys.getEntity(\"player1\");\n" // 7
	"}\n"                           // 8
	"\n"                            // 9
	"void main() {\n"               // 10
	"\topen_door();\n"              // 11
	"}\n"                           // 12
	"\n"                            // 13
	"}\n");                         // 14

bool loadMap(const QByteArray& bytes, const QString& path, LevelMapDocument* document, const QString& hint = QString())
{
	LevelMapLoadRequest request;
	request.path = path;
	request.engineHint = hint;
	QString error;
	return expect(loadLevelMapBytes(request, bytes, document, &error), "the map loads", error);
}

const LevelMapScriptIssue* issueWith(const LevelMapScriptReport& report, const QString& code, int entityId = -2)
{
	for (const LevelMapScriptIssue& issue : report.issues) {
		if (issue.code == code && (entityId == -2 || issue.entityId == entityId)) {
			return &issue;
		}
	}
	return nullptr;
}

const LevelMapScriptCall* callOf(const LevelMapScriptReport& report, int entityId, const QString& key = QStringLiteral("call"))
{
	for (const LevelMapScriptCall& call : report.calls) {
		if (call.entityId == entityId && call.key == key) {
			return &call;
		}
	}
	return nullptr;
}

// Whether `after` is `before` with only `inserted` put in at `offset`.
bool onlyInserted(const QString& before, const QString& after, qsizetype offset, const QString& inserted)
{
	return offset >= 0 && after.size() == before.size() + inserted.size() && after.left(offset) == before.left(offset)
		&& after.mid(offset, inserted.size()) == inserted && after.mid(offset + inserted.size()) == before.mid(offset);
}

bool definedAt(const QString& text, const QString& qualifiedName, int bodyLine)
{
	const IdTech4ScriptOutline outline = parseIdTech4Script(text);
	if (!outline.diagnostics.isEmpty()) {
		return false;
	}
	const IdTech4ScriptFunctionLocation location = idTech4ScriptFindFunction({outline}, qualifiedName);
	if (!location.isValid()) {
		return false;
	}
	const IdTech4ScriptFunction& function = outline.functions.at(location.function);
	return function.qualifiedName == qualifiedName && function.definition && function.bodyStartLine <= bodyLine && function.bodyEndLine > bodyLine;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	bool ok = true;

	// --- Paths ----------------------------------------------------------------------------
	ok &= expect(levelMapCompanionScriptPath(QStringLiteral("maps/x/y.map")) == QStringLiteral("maps/x/y.script"), "companion: the extension becomes .script");
	ok &= expect(levelMapCompanionScriptPath(QStringLiteral("maps/x.y/z")) == QStringLiteral("maps/x.y/z.script"), "companion: a dot in a folder is not an extension");
	ok &= expect(levelMapCompanionScriptPath(QStringLiteral("C:\\base\\maps\\a.b.map")) == QStringLiteral("C:\\base\\maps\\a.b.script"), "companion: backslashes");
	ok &= expect(levelMapScriptNamespaceName(QStringLiteral("maps/My Map-1.map")) == QStringLiteral("map_my_map_1"), "namespace name convention");

	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temporary folder")) {
		return 1;
	}
	const QString base = temp.filePath(QStringLiteral("base"));
	QDir().mkpath(base + QStringLiteral("/maps/test"));
	const QString mapPath = base + QStringLiteral("/maps/test/lab.map");
	ok &= expect(QDir::cleanPath(levelMapScriptGameFolder(mapPath)) == QDir::cleanPath(QFileInfo(base).absoluteFilePath()), "game folder is above maps/");
	ok &= expect(levelMapScriptGameFolder(temp.filePath(QStringLiteral("loose.map"))).isEmpty(), "no game folder outside maps/");

	QString text;
	QString error;
	ok &= expect(!levelMapReadCompanionScript(mapPath, &text, &error) && text.isEmpty() && error.isEmpty(), "no companion script yet");
	{
		QFile file(levelMapCompanionScriptPath(mapPath));
		ok &= expect(file.open(QIODevice::WriteOnly) && file.write(kLabScript.toUtf8()) > 0, "the companion script is written");
	}
	ok &= expect(levelMapReadCompanionScript(mapPath, &text, &error) && text == kLabScript, "the companion script reads", error);

	// --- Report ---------------------------------------------------------------------------
	LevelMapDocument document;
	ok &= loadMap(labMap(), mapPath, &document);
	ok &= expect(levelMapIsIdTech4(document) && document.entities.size() == 6, "the Version 2 map is idTech4 with six entities");
	int doorId = -1;
	for (const LevelMapEntity& entity : document.entities) {
		if (levelMapIdTech4EntityName(entity) == QStringLiteral("door_1")) {
			doorId = entity.id;
		}
	}
	const int worldId = document.entities.at(0).id;
	const int trigger1 = document.entities.at(1).id;
	const int trigger2 = document.entities.at(2).id;
	const int objectCaller = document.entities.at(4).id;
	const int emptyCaller = document.entities.at(5).id;

	LevelMapScriptRequest request;
	request.scriptExists = true;
	request.scriptText = kLabScript;
	const LevelMapScriptReport report = levelMapScriptReport(document, request);
	ok &= expect(report.idTech4 && report.scriptFound && report.scriptPath == levelMapCompanionScriptPath(mapPath) && report.mapPath == mapPath,
		"the report names the map and its script");
	ok &= expect(report.sources.size() == 1 && report.sources.first().companion && report.sources.first().functionCount == 2 && report.outlines.size() == 1,
		"one source, the companion");
	ok &= expect(report.calls.size() == 6, "every call key of every entity is listed", QString::number(report.calls.size()));

	const LevelMapScriptCall* worldMain = callOf(report, worldId);
	ok &= expect(worldMain && worldMain->worldspawn && worldMain->resolved && worldMain->functionQualifiedName == QStringLiteral("map_lab::main")
			&& worldMain->line == 10 && worldMain->path == report.scriptPath && worldMain->mapLine > 0,
		"worldspawn's call resolves to map_lab::main");
	const LevelMapScriptCall* worldMissing = callOf(report, worldId, QStringLiteral("call2"));
	ok &= expect(worldMissing && !worldMissing->resolved && worldMissing->canCreateFunction, "worldspawn's call2 is missing and can be created");
	const LevelMapScriptIssue* worldIssue = issueWith(report, QStringLiteral("script-call-missing"), worldId);
	ok &= expect(worldIssue && worldIssue->severity == LevelMapIssueSeverity::Error && worldIssue->objectId == QStringLiteral("entity:%1").arg(worldId)
			&& worldIssue->functionName == QStringLiteral("missing_fn") && worldIssue->canCreateFunction && worldIssue->mapLine == worldMissing->mapLine,
		"a missing worldspawn function is an error on entity:<id>");
	const LevelMapScriptCall* trigger = callOf(report, trigger1);
	ok &= expect(trigger && trigger->resolved && trigger->functionQualifiedName == QStringLiteral("map_lab::open_door") && trigger->line == 3, "a trigger's call resolves");
	const LevelMapScriptIssue* triggerIssue = issueWith(report, QStringLiteral("script-call-missing"), trigger2);
	ok &= expect(triggerIssue && triggerIssue->severity == LevelMapIssueSeverity::Warning && triggerIssue->canCreateFunction
			&& triggerIssue->functionName == QStringLiteral("map_lab::sub::close_door"),
		"a trigger's missing function is a warning");
	const LevelMapScriptCall* method = callOf(report, objectCaller);
	ok &= expect(method && method->objectMethod && !method->resolved && !method->canCreateFunction
			&& issueWith(report, QStringLiteral("script-object-method-unknown"), objectCaller)
			&& issueWith(report, QStringLiteral("script-object-method-unknown"), objectCaller)->severity == LevelMapIssueSeverity::Info,
		"target_callobjectfunction names a method of its targets");
	ok &= expect(issueWith(report, QStringLiteral("script-call-empty"), emptyCaller) != nullptr, "an empty call key is reported");

	const int openDoor = report.functionIndex(QStringLiteral("map_lab::open_door"));
	const int mainRow = report.functionIndex(QStringLiteral("map_lab::main"));
	ok &= expect(openDoor >= 0 && mainRow >= 0 && report.functions.at(0).qualifiedName == QStringLiteral("map_lab::open_door"), "the script's functions come first, in file order");
	if (openDoor >= 0 && mainRow >= 0) {
		const LevelMapScriptFunction& function = report.functions.at(openDoor);
		ok &= expect(function.calledByEntities == QVector<int> {trigger1}, "open_door is called by trigger_1");
		ok &= expect(function.callers == QStringList {QStringLiteral("map_lab::main")} && report.functions.at(mainRow).callees == QStringList {QStringLiteral("map_lab::open_door")},
			"callers and callees inside the script");
		ok &= expect(function.entityNames == QStringList({QStringLiteral("door_1"), QStringLiteral("Door_1"), QStringLiteral("door_missing"), QStringLiteral("player1")})
				&& function.entityIds == QVector<int> {doorId},
			"the entities a function names, found ones by id (case folded as a fallback)");
		ok &= expect(function.signature == QStringLiteral("void open_door()") && function.bodyStartLine == 3 && function.bodyEndLine == 8 && function.source == 0,
			"function rows keep signature and body lines");
	}
	ok &= expect(!report.hasMain() && report.startFunctions == QVector<int> {mainRow}, "no global main; worldspawn's call is what runs at map start");
	ok &= expect(issueWith(report, QStringLiteral("script-main-not-called")) == nullptr && issueWith(report, QStringLiteral("script-no-entry")) == nullptr,
		"a namespaced main that worldspawn calls draws no warning");
	ok &= expect(report.entityReferences.size() == 4, "four entity references");
	int missingReferences = 0;
	for (const LevelMapScriptEntityReference& reference : report.entityReferences) {
		if (reference.name == QStringLiteral("player1")) {
			ok &= expect(reference.runtimeEntity && !reference.resolved && reference.form == IdTech4ScriptEntityReferenceForm::GetEntity, "player1 is spawned by the game");
		}
		if (reference.name == QStringLiteral("door_1")) {
			ok &= expect(reference.resolved && reference.entityId == doorId && reference.line == 4 && reference.column == 2
					&& reference.functionQualifiedName == QStringLiteral("map_lab::open_door"),
				"$door_1 resolves to the door");
		}
		missingReferences += !reference.resolved && !reference.runtimeEntity ? 1 : 0;
	}
	ok &= expect(missingReferences == 1, "only $door_missing is missing");
	const LevelMapScriptIssue* missingEntity = issueWith(report, QStringLiteral("script-entity-missing"));
	ok &= expect(missingEntity && missingEntity->line == 6 && missingEntity->column == 2 && missingEntity->path == report.scriptPath
			&& missingEntity->severity == LevelMapIssueSeverity::Warning && missingEntity->objectId.isEmpty(),
		"a missing entity is a warning at its script line");
	ok &= expect(report.callsOfEntity(worldId).size() == 2 && report.issuesOfEntity(trigger2).size() == 1, "per-entity lookups");
	ok &= expect(report.errorCount() == 1 && report.warningCount() == 3, "error and warning counts",
		QStringLiteral("%1 %2").arg(report.errorCount()).arg(report.warningCount()));
	const QVector<LevelMapIssue> levelIssues = levelMapScriptLevelIssues(report);
	ok &= expect(levelIssues.size() == report.issues.size() && levelIssues.first().objectId == report.issues.first().objectId
			&& levelIssues.first().line == report.issues.first().mapLine,
		"Levels issue rows");
	const QJsonObject json = levelMapScriptReportJson(report);
	ok &= expect(json.value(QStringLiteral("idTech4")).toBool() && json.value(QStringLiteral("calls")).toArray().size() == 6
			&& json.value(QStringLiteral("functions")).toArray().first().toObject().value(QStringLiteral("qualifiedName")).toString() == QStringLiteral("map_lab::open_door")
			&& json.value(QStringLiteral("startFunctions")).toArray().first().toString() == QStringLiteral("map_lab::main")
			&& json.value(QStringLiteral("errorCount")).toInt() == 1,
		"report JSON");
	const QString lines = levelMapScriptReportLines(report).join(QLatin1Char('\n'));
	ok &= expect(lines.contains(QStringLiteral("map_lab::main")) && lines.contains(QStringLiteral("script-call-missing")), "report lines");

	// Extra sources resolve calls; their own problems are not the map's.
	request.extraSources.push_back({QStringLiteral("script/lab_extra.script"), QStringLiteral("void missing_fn() { $nowhere.show(); }\nvoid broken( {\n")});
	const LevelMapScriptReport withExtra = levelMapScriptReport(document, request);
	const LevelMapScriptCall* extraCall = callOf(withExtra, worldId, QStringLiteral("call2"));
	ok &= expect(extraCall && extraCall->resolved && extraCall->path == QStringLiteral("script/lab_extra.script") && extraCall->line == 1,
		"a function in an extra source resolves the call");
	int extraMissing = 0;
	for (const LevelMapScriptIssue& issue : withExtra.issues) {
		extraMissing += issue.code == QStringLiteral("script-entity-missing") ? 1 : 0;
	}
	ok &= expect(withExtra.errorCount() == 0 && extraMissing == 1 && withExtra.entityReferences.size() == 4 && withExtra.sources.size() == 2
			&& withExtra.sources.at(1).diagnosticCount > 0,
		"an extra source's references and syntax are not reported");
	request.extraSources.clear();

	// A namespaced main nothing names, and a script with nothing to run.
	LevelMapDocument bare;
	ok &= loadMap(QByteArrayLiteral("Version 2\n{\n\"classname\" \"worldspawn\"\n}\n"), mapPath, &bare);
	LevelMapScriptRequest bareRequest;
	bareRequest.scriptExists = true;
	bareRequest.scriptText = QStringLiteral("namespace map_lab {\nvoid main() {\n}\n}\n");
	const LevelMapScriptReport idle = levelMapScriptReport(bare, bareRequest);
	ok &= expect(issueWith(idle, QStringLiteral("script-main-not-called")) && issueWith(idle, QStringLiteral("script-main-not-called"))->functionName == QStringLiteral("map_lab::main")
			&& issueWith(idle, QStringLiteral("script-main-not-called"))->objectId == QStringLiteral("entity:%1").arg(bare.entities.first().id)
			&& issueWith(idle, QStringLiteral("script-no-entry")) != nullptr,
		"a namespaced main with no worldspawn key never runs");
	bareRequest.scriptText = QStringLiteral("void main() {\n}\nvoid main() {\n}\n");
	const LevelMapScriptReport globalMain = levelMapScriptReport(bare, bareRequest);
	ok &= expect(globalMain.hasMain() && globalMain.startFunctions.size() == 1 && issueWith(globalMain, QStringLiteral("script-no-entry")) == nullptr
			&& issueWith(globalMain, QStringLiteral("script-duplicate-definition")) && issueWith(globalMain, QStringLiteral("script-duplicate-definition"))->line == 3,
		"a global main runs with no key; the script's own syntax problems are issues");

	// No script at all.
	LevelMapScriptRequest none;
	const LevelMapScriptReport missing = levelMapScriptReport(document, none);
	ok &= expect(!missing.scriptFound && issueWith(missing, QStringLiteral("script-missing")) && issueWith(missing, QStringLiteral("script-missing"))->severity == LevelMapIssueSeverity::Warning
			&& callOf(missing, worldId) && !callOf(missing, worldId)->resolved && callOf(missing, worldId)->canCreateFunction,
		"a map whose entities call functions but has no script");
	const LevelMapScriptReport bareMissing = levelMapScriptReport(bare, none);
	ok &= expect(issueWith(bareMissing, QStringLiteral("script-missing")) && issueWith(bareMissing, QStringLiteral("script-missing"))->severity == LevelMapIssueSeverity::Info,
		"a map that calls nothing and has no script only gets a note");

	// Not idTech4.
	LevelMapDocument quake;
	ok &= loadMap(QByteArrayLiteral("{\n\"classname\" \"worldspawn\"\n\"call\" \"main\"\n}\n"), temp.filePath(QStringLiteral("q1.map")), &quake);
	const LevelMapScriptReport notIdTech4 = levelMapScriptReport(quake, request);
	ok &= expect(!notIdTech4.idTech4 && notIdTech4.calls.isEmpty() && notIdTech4.issues.isEmpty(), "a map that is not idTech4 gets an empty report");

	// --- Edits ----------------------------------------------------------------------------
	{
		// Into an existing namespace, before its closing brace, keeping its spacing.
		const LevelMapScriptEdit edit = levelMapScriptAddFunction(kLabScript, QStringLiteral("map_lab::close_all"));
		ok &= expect(edit.succeeded && edit.changed && onlyInserted(kLabScript, edit.text, edit.offset, edit.insertedText), "a stub is one insertion");
		ok &= expect(edit.insertedText == QStringLiteral("void close_all() {\n\t\n}\n\n") && edit.line == 15 && edit.column == 2 && edit.createdNamespaces.isEmpty(),
			"the stub sits before the namespace's closing brace, caret inside", edit.insertedText);
		ok &= expect(definedAt(edit.text, QStringLiteral("map_lab::close_all"), edit.line), "the new function parses where the caret is");
	}
	{
		// A missing inner namespace is opened inside the one that exists.
		const LevelMapScriptEdit edit = levelMapScriptAddFunction(kLabScript, QStringLiteral("map_lab::sub::close_door"));
		ok &= expect(edit.succeeded && onlyInserted(kLabScript, edit.text, edit.offset, edit.insertedText) && edit.createdNamespaces == QStringList {QStringLiteral("map_lab::sub")},
			"a missing namespace is created");
		ok &= expect(definedAt(edit.text, QStringLiteral("map_lab::sub::close_door"), edit.line), "the function in the new namespace parses at the caret", edit.text);
		LevelMapScriptRequest after;
		after.scriptExists = true;
		after.scriptText = edit.text;
		const LevelMapScriptCall* fixed = callOf(levelMapScriptReport(document, after), trigger2);
		ok &= expect(fixed && fixed->resolved, "after the edit trigger_2's call resolves");
	}
	{
		// A global function goes at the end of the file after a blank line.
		const LevelMapScriptEdit edit = levelMapScriptAddFunction(kLabScript, QStringLiteral("missing_fn"));
		ok &= expect(edit.succeeded && edit.offset == kLabScript.size() && edit.insertedText == QStringLiteral("\nvoid missing_fn() {\n\t\n}\n")
				&& definedAt(edit.text, QStringLiteral("missing_fn"), edit.line),
			"a global function is appended", edit.insertedText);
		const QString unterminated = QStringLiteral("void a() {\n}");
		const LevelMapScriptEdit tail = levelMapScriptAddFunction(unterminated, QStringLiteral("b"));
		ok &= expect(tail.succeeded && tail.text == QStringLiteral("void a() {\n}\n\nvoid b() {\n\t\n}\n") && tail.line == 5, "a text without a final line end", tail.text);
	}
	{
		const LevelMapScriptEdit edit = levelMapScriptAddFunction(kLabScript, QStringLiteral("map_lab::main"));
		ok &= expect(edit.succeeded && !edit.changed && edit.alreadyDefined && edit.text == kLabScript && edit.line == 10, "an existing function is not added again");
		ok &= expect(!levelMapScriptAddFunction(kLabScript, QStringLiteral("bad name")).succeeded && !levelMapScriptAddFunction(kLabScript, QStringLiteral("ns::")).succeeded,
			"a name the language does not accept is refused");
		ok &= expect(!levelMapScriptAddFunction(QStringLiteral("namespace open {\nvoid a() {\n"), QStringLiteral("open::b")).succeeded, "unbalanced braces are refused");
		const LevelMapScriptEdit method = levelMapScriptAddFunction(QStringLiteral("object door { };\n"), QStringLiteral("door::open"));
		ok &= expect(!method.succeeded && !method.error.isEmpty(), "a method of a declared object is refused");
	}
	{
		// CRLF text keeps CRLF; spaces keep spaces; braces on their own lines stay so.
		const QString crlf = QStringLiteral("namespace map_lab\r\n{\r\n    void main()\r\n    {\r\n        sys.wait( 1 );\r\n    }\r\n}\r\n");
		const LevelMapScriptEdit edit = levelMapScriptAddFunction(crlf, QStringLiteral("map_lab::other"));
		ok &= expect(edit.succeeded && onlyInserted(crlf, edit.text, edit.offset, edit.insertedText), "CRLF text: one insertion");
		ok &= expect(edit.insertedText == QStringLiteral("\r\n    void other()\r\n    {\r\n        \r\n    }\r\n"), "CRLF text: CRLF, four spaces, own-line braces",
			QString(edit.insertedText).replace(QStringLiteral("\r"), QStringLiteral("\\r")));
		ok &= expect(!edit.text.contains(QRegularExpression(QStringLiteral("[^\\r]\\n"))), "CRLF text: no bare line feed");
		ok &= expect(definedAt(edit.text, QStringLiteral("map_lab::other"), edit.line), "CRLF text: the caret is in the body");
	}
	{
		// An empty script gets the namespace and the function.
		const LevelMapScriptEdit edit = levelMapScriptAddFunction(QString(), QStringLiteral("map_new::start"));
		ok &= expect(edit.succeeded && edit.text == QStringLiteral("namespace map_new {\n\nvoid start() {\n\t\n}\n\n}\n") && edit.line == 4 && edit.column == 2
				&& edit.createdNamespaces == QStringList {QStringLiteral("map_new")},
			"an empty script", edit.text);
	}
	{
		const LevelMapScriptTemplate made = levelMapScriptTemplate(mapPath, &document);
		ok &= expect(made.namespaceName == QStringLiteral("map_lab") && made.mainFunction == QStringLiteral("map_lab::main") && made.worldspawnKey == QStringLiteral("call3"),
			"the template names the key worldspawn does not use yet");
		ok &= expect(made.text == QStringLiteral("namespace map_lab {\n\nvoid main() {\n\t\n}\n\n}\n") && made.line == 4 && made.column == 2
				&& definedAt(made.text, made.mainFunction, made.line),
			"the template text", made.text);
		const LevelMapScriptTemplate crlf = levelMapScriptTemplate(mapPath, nullptr, QStringLiteral("\r\n"));
		ok &= expect(crlf.worldspawnKey == QStringLiteral("call") && crlf.text.count(QStringLiteral("\r\n")) == 7, "the template in CRLF");
		// The Levels flow for a map without a script: template, then a stub.
		const LevelMapScriptEdit stub = levelMapScriptAddFunction(made.text, QStringLiteral("map_lab::open_door"));
		ok &= expect(stub.succeeded && definedAt(stub.text, QStringLiteral("map_lab::open_door"), stub.line) && definedAt(stub.text, QStringLiteral("map_lab::main"), 4),
			"a stub added to the template");
	}

	if (!ok) {
		return 1;
	}
	std::fprintf(stdout, "level-map-script-smoke: ok\n");
	return 0;
}
