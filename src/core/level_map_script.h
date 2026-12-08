#pragma once

// idTech4 map scripts: the link between a map and the script it runs.
//
// When an idTech4 map loads, the game compiles the script beside it
// (`maps/x/y.map` -> `maps/x/y.script`, idWorldspawn::Spawn), starts `main`
// if the program has one at global scope, and starts every function named by
// a worldspawn key that begins with `call`. Triggers start the function their
// `call` key names when they fire (a missing one only draws a warning), and
// `target_callobjectfunction` calls the method its `call` key names on each
// target's script object. Function names may be qualified (`map_x::main`) and
// resolve as idProgram::FindFunction does (core/idtech4_script.h). Scripts
// name map entities as `$name` or `sys.getEntity("name")`, matching the
// entities' `name` keys.
//
// This module turns a LevelMapDocument plus script texts into a report the
// Levels page can show, and makes the two edits it offers: a stub for a
// function an entity calls but no script defines, and a new script for a map
// without one. It reads no files itself, apart from the small convenience
// levelMapReadCompanionScript(); extra scripts the map's script can call (the
// game's or project's `script/` folder, `#include`d files) come in as texts.
//
// Using it from the Levels page:
//
//   QString text;
//   const bool exists = levelMapReadCompanionScript(document.sourcePath, &text);
//   LevelMapScriptRequest request;
//   request.scriptExists = exists;
//   request.scriptText = text;
//   const LevelMapScriptReport report = levelMapScriptReport(document, request);
//   for (int index : report.callsOfEntity(entity.id)) {
//       const LevelMapScriptCall& call = report.calls.at(index);
//       // Open Function: call.resolved -> openCodeFileAt(call.path, call.line, call.column)
//       // Create Function: call.canCreateFunction ->
//       //   const LevelMapScriptEdit edit = levelMapScriptAddFunction(text, call.value);
//       //   write edit.text (or apply edit.offset/edit.insertedText), then open at edit.line
//   }
//
// Behaviour reference, read and written afresh: id Software's DOOM-3 GPL
// source (https://github.com/id-Software/DOOM-3), neo/game/WorldSpawn.cpp
// (idWorldspawn::Spawn), neo/game/Trigger.cpp (idTrigger::Spawn, CallScript),
// neo/game/Target.cpp (idTarget_CallObjectFunction) and
// neo/game/script/Script_Program.cpp (idProgram::FindFunction),
// GPL-3.0-or-later. Quake 4 and Prey follow the same map-script form as far
// as their SDK notes show; that is not verified against their games.

#include "core/idtech4_script.h"
#include "core/level_map.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

class PackageArchiveReader;

// --- Files ----------------------------------------------------------------------------

// The script idTech4 compiles for a map: the map path with its extension
// replaced by `.script` (idStr::SetFileExtension), in the map's folder.
QString levelMapCompanionScriptPath(const QString& mapPath);

// The game or mod folder the map sits in: the parent of the nearest folder
// called `maps` above it (`.../base/maps/x/y.map` -> `.../base`), or empty.
// `#include "script/..."` lines and the `script/` folder resolve against it.
QString levelMapScriptGameFolder(const QString& mapPath);

// Virtual game-relative candidate script paths for a map, in priority order:
// Doom 3 companion (`maps/x/y.script`), Quake 4 map script (`scripts/maps/y.script`,
// `script/maps/y.script`), and worldspawn's `script` key if present.
QStringList levelMapScriptCandidateVirtualPaths(const QString& mapPath, const QString& worldspawnScriptKey = QString());

// Reads the companion script beside `mapPath` as idTech4 reads it (bytes as
// UTF-8 text, line endings kept). Returns false and leaves `text` empty when
// there is none; sets `error` when one exists but cannot be read.
bool levelMapReadCompanionScript(const QString& mapPath, QString* text, QString* error = nullptr);

// --- Report -----------------------------------------------------------------------------

struct LevelMapScriptSource {
	QString path;         // shown in the report and returned in locations; any form
	QString text;
	QString archivePath;  // non-empty when read from a .pk4 / package archive
	QString virtualPath;  // game-relative virtual path when read from an archive
};

struct LevelMapScriptRequest {
	QString mapPath;              // empty: the document's sourcePath
	QString scriptPath;           // empty: levelMapCompanionScriptPath(mapPath)
	bool scriptExists = false;    // whether the map has its companion script
	QString scriptText;           // that script's text
	QString scriptArchivePath;    // non-empty when the map script came from a package archive
	QString scriptVirtualPath;    // virtual path inside the archive
	// Further scripts the map's script is compiled alongside: the game's or
	// project's script/ or scripts/ folder, files it #includes. Their functions
	// resolve calls; their own problems and entity references are not reported.
	QVector<LevelMapScriptSource> extraSources;
	// Optional `.def` sources scanned for model animation `frame <n> call <fn>`
	// commands targeting functions in the map's script.
	QVector<LevelMapScriptSource> defSources;
};

struct LevelMapScriptDiscoveryOptions {
	QString mapPath;
	QString overrideScriptPath;
	QStringList extraScriptFiles;
	QStringList extraScriptFolders;
	// Optional package or layered base-packages reader (`.pk4`s / folders).
	const PackageArchiveReader* archive = nullptr;
	bool scanGameScripts = true;
	bool scanDefFrameCalls = true;
};

struct LevelMapScriptDiscoveryResult {
	LevelMapScriptRequest request;
	QStringList missingIncludes;
	QString error;
};

// Discovers the map's primary script (Doom 3 companion, Quake 4
// `scripts/maps/<stem>.script`, worldspawn `script` key) plus included/game
// scripts and relevant `.def` animation frame hooks, checking loose files
// first and then `options.archive` when given.
LevelMapScriptDiscoveryResult levelMapDiscoverScripts(const LevelMapDocument& document, const LevelMapScriptDiscoveryOptions& options = {});

// One call from a script function to another function, with thread and location info.
struct LevelMapScriptFunctionEdge {
	QString targetQualifiedName;
	int targetFunction = -1;      // index into LevelMapScriptReport::functions
	int line = 0;
	int column = 0;
	bool threaded = false;        // `thread fn();`
	bool external = false;        // target lives in a non-companion source
};

// A model animation frame command in a `.def` file that calls a script function
// (`frame 3640 call map_airdefense1::callLevelStart`).
struct LevelMapScriptAnimHook {
	QString defPath;
	QString archivePath;
	QString virtualPath;
	QString modelName;
	QString animName;
	QString frames;               // "3640" or "3496,3830,4130"
	QString functionName;         // as written in the .def
	int line = 0;
	int column = 0;
	bool resolved = false;
	int function = -1;            // index into LevelMapScriptReport::functions
	QString functionQualifiedName;
};

// A function the map's entities or its script use, or one the map's script
// defines.
struct LevelMapScriptFunction {
	QString name;                 // "main"
	QString qualifiedName;        // "map_alpha1::main"
	QString signature;            // "void main()"
	QString objectName;           // methods: the object
	QString path;                 // the source it is in
	QString archivePath;          // non-empty when the source came from an archive
	QString virtualPath;          // virtual path inside the archive
	int source = 0;               // index into LevelMapScriptReport::sources (0 = the map's script)
	int line = 0;                 // line and column of the name
	int column = 0;
	int bodyStartLine = 0;        // 0 for a declaration without a body
	int bodyEndLine = 0;
	bool definition = false;
	QStringList callers;          // qualified names of script functions that call it
	QStringList callees;          // qualified names of script functions it calls
	QVector<LevelMapScriptFunctionEdge> outgoingCalls;
	QVector<int> calledByEntities;   // ids of entities whose call keys name it
	QVector<int> animHookIndexes;    // indexes into LevelMapScriptReport::animHooks
	QStringList entityNames;      // map entities its body names ($name, getEntity), in order
	QVector<int> entityIds;       // those of them found in the map
	QStringList triggeredEntityNames; // entities passed to sys.trigger($name)
	QVector<int> triggeredEntityIds;
	QStringList variableNames;    // global/namespace variables read or written
	bool hasWait = false;         // calls sys.wait / sys.waitFrame / sys.waitFor / *Wait
	bool isEntryPoint = false;    // runs at map start, entity call, or anim frame hook
	bool reachable = false;       // reachable from an entry point
};

// One script-call key on one entity: worldspawn's `call*` keys, `call` and
// Quake 4 `script_*` / `call_*` / `enter_script` / `exit_script` / `gui_parm_script*`
// keys on other entities.
struct LevelMapScriptCall {
	int entityId = -1;
	QString entityName;           // the entity's `name`, possibly empty
	QString className;
	bool worldspawn = false;
	QString key;                  // "call", "call2", "script_postHeal", ...
	QString value;                // the function name as the key holds it (first token)
	QStringList arguments;        // trailing whitespace-separated arguments, if any
	int mapLine = 0;              // the key's line in the map, 0 when unknown
	// target_callobjectfunction: the value names a method of its targets'
	// script objects, not a function of the program.
	bool objectMethod = false;
	bool resolved = false;
	int function = -1;            // index into LevelMapScriptReport::functions
	QString functionQualifiedName;
	QString path;                 // where the function is, when resolved
	QString archivePath;
	QString virtualPath;
	int line = 0;
	int column = 0;
	// Whether levelMapScriptAddFunction() can add the missing function to the
	// map's script (a valid name the program does not have, not a method).
	bool canCreateFunction = false;
};

// A map entity the map's script names.
struct LevelMapScriptEntityReference {
	QString name;
	IdTech4ScriptEntityReferenceForm form = IdTech4ScriptEntityReferenceForm::Dollar;
	QString path;
	int line = 0;
	int column = 0;
	int function = -1;            // index into LevelMapScriptReport::functions; -1 outside a body
	QString functionQualifiedName;
	bool resolved = false;
	int entityId = -1;
	// Dynamic sys.getEntity("prefix_" + expr) reference matching entities starting with `name`.
	bool prefixMatch = false;
	QVector<int> matchedEntityIds;
	// True when the entity is passed to sys.trigger($name).
	bool triggered = false;
	// Member call or helper action on this entity (e.g. "trigger", "open", "lock", "remove").
	QString action;
	// A name the game spawns itself (player1, world, null_entity): not in the map, not a problem.
	bool runtimeEntity = false;
};

// A finding in the Levels issue style. Codes are stable:
// script-missing, script-call-empty, script-call-missing,
// script-call-declared-only, script-object-method-unknown,
// script-entity-missing, script-no-entry, script-main-not-called, and
// script-<parser code> for the map script's own syntax problems
// (script-unterminated-string, script-unclosed-brace, ...).
struct LevelMapScriptIssue {
	LevelMapIssueSeverity severity = LevelMapIssueSeverity::Warning;
	QString code;
	QString message;              // translated
	QString objectId;             // "entity:<id>" when about an entity, else empty
	int entityId = -1;
	int mapLine = 0;              // the entity key's line in the map
	QString path;                 // the script it is about, when it is
	int line = 0;                 // line and column in that script
	int column = 0;
	QString functionName;         // the function a Create Function fix would add
	bool canCreateFunction = false;
};

struct LevelMapScriptSourceInfo {
	QString path;
	QString archivePath;
	QString virtualPath;
	bool companion = false;       // the map's own script
	int lineCount = 0;
	int functionCount = 0;
	int diagnosticCount = 0;
};

struct LevelMapScriptReport {
	bool idTech4 = false;         // levelMapIsIdTech4(document)
	QString mapPath;
	QString scriptPath;
	QString scriptArchivePath;    // non-empty when loaded from a package archive
	QString scriptVirtualPath;    // virtual path inside the archive
	bool scriptFromArchive = false;
	bool scriptFound = false;
	QString scriptText;           // the map script's text, for inline preview
	QString gameFolder;           // levelMapScriptGameFolder(mapPath)
	QVector<LevelMapScriptSourceInfo> sources;   // [0] is the map's script, even when missing
	QVector<IdTech4ScriptOutline> outlines;      // parallel to sources
	QVector<LevelMapScriptFunction> functions;   // the map script's functions, then others used
	QVector<LevelMapScriptCall> calls;           // in entity, then key order
	QVector<LevelMapScriptAnimHook> animHooks;   // `.def` animation frame calls
	QVector<LevelMapScriptEntityReference> entityReferences;
	QVector<IdTech4ScriptVariable> variables;
	QVector<IdTech4ScriptVariableUse> variableUses;
	QVector<LevelMapScriptIssue> issues;
	// `main` at global scope, which worldspawn starts with no key; -1 when none.
	int mainFunction = -1;
	// Functions that run when the map starts: main, then worldspawn's call targets.
	QVector<int> startFunctions;
	// `#include` lines of the map's script, as written.
	QStringList includes;

	[[nodiscard]] bool hasMain() const { return mainFunction >= 0; }
	// Index into functions of `qualifiedName`, or -1.
	[[nodiscard]] int functionIndex(const QString& qualifiedName) const;
	// Indexes into calls of the keys on entity `entityId`.
	[[nodiscard]] QVector<int> callsOfEntity(int entityId) const;
	// Indexes into entityReferences that resolve to (or prefix-match) `entityId`.
	[[nodiscard]] QVector<int> referencesOfEntity(int entityId) const;
	// Indexes into functions that call, are called by, or reference `entityId`.
	[[nodiscard]] QVector<int> functionsOfEntity(int entityId) const;
	// Indexes into issues about entity `entityId`.
	[[nodiscard]] QVector<int> issuesOfEntity(int entityId) const;
	[[nodiscard]] int errorCount() const;
	[[nodiscard]] int warningCount() const;
};

// Builds the report. For a map that is not idTech4 the report has
// `idTech4 == false` and nothing else filled in.
LevelMapScriptReport levelMapScriptReport(const LevelMapDocument& document, const LevelMapScriptRequest& request);

// The issues as Levels issue rows (line = the key's line in the map).
QVector<LevelMapIssue> levelMapScriptLevelIssues(const LevelMapScriptReport& report);

// The report for the CLI and other text surfaces: JSON (stable keys) and lines.
QJsonObject levelMapScriptReportJson(const LevelMapScriptReport& report);
QStringList levelMapScriptReportLines(const LevelMapScriptReport& report);

// --- Edits ------------------------------------------------------------------------------
//
// Each edit returns the whole new text and, equivalently, one insertion
// (`offset`, `insertedText`) into the old text, so a caller holding a
// document can apply it as one edit and undo step. Everything outside the
// insertion stays exactly as it was; new lines use the text's own line ending
// (CRLF when it mostly has CRLF) and indentation.

struct LevelMapScriptEdit {
	bool succeeded = false;
	bool changed = false;         // false when there was nothing to do
	QString error;                // translated, when it did not succeed
	QString text;                 // the new text
	qsizetype offset = -1;        // where insertedText goes in the old text
	QString insertedText;
	int line = 0;                 // 1-based line and column for the caret in `text`
	int column = 0;
	bool alreadyDefined = false;  // the function existed: no change, line is its definition
	QStringList createdNamespaces;   // qualified namespaces the edit opened
};

// Adds `void name() { }` for a function an entity calls, so that the map's
// call key resolves: `ns::fn` goes into the last block of namespace `ns`
// (namespaces missing on the way are created inside the deepest one that
// exists, or at the end of the file), `fn` at the end of the file. The caret
// line is the empty line inside the new body. Refuses a name the language does
// not accept, a method of an object the script declares, and a text whose
// braces do not balance (the insertion point would be a guess).
LevelMapScriptEdit levelMapScriptAddFunction(const QString& scriptText, const QString& functionName);

// A new script for a map without one: an empty `main` inside namespace
// `map_<map name>`, as id's own map scripts are laid out. A namespaced main
// only runs when worldspawn names it, so the template also says which key and
// value to add (the first free `call` key and "map_<name>::main").
struct LevelMapScriptTemplate {
	QString text;
	QString namespaceName;        // "map_alpha1"
	QString mainFunction;         // "map_alpha1::main"
	QString worldspawnKey;        // "call", or "call2" ... when worldspawn has those
	int line = 0;                 // caret: the empty line inside main
	int column = 0;
};

// `document` (optional) is read for its worldspawn's call keys.
LevelMapScriptTemplate levelMapScriptTemplate(const QString& mapPath, const LevelMapDocument* document = nullptr,
	const QString& lineEnding = QStringLiteral("\n"));

// The namespace name a map's script uses by convention: "map_" plus the map's
// file name, lower case, with characters the language does not accept as _.
QString levelMapScriptNamespaceName(const QString& mapPath);

} // namespace slopstudio
