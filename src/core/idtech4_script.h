#pragma once

// idTech4 (Doom 3, Quake 4, Prey, The Dark Mod) script and GUI source.
//
// Two text languages live beside an idTech4 map:
//
// - Game scripts (`.script`), the C-like language the game DLL compiles at
//   start-up (`script/doom_main.script` and what it includes) and again for
//   each map (`maps/x/y.script`, see core/level_map_script.h). Namespaces
//   nest, objects inherit (`object name : base { ... };`), methods are
//   defined outside their object (`void name::method() { ... }`), built-in
//   events are declared with `scriptEvent`, `$name` names a map entity, and
//   `thread fn();` starts a function on its own thread.
// - GUI scripts (`.gui`), nested `windowDef`-style blocks with event blocks
//   (`onAction`, `onTime 500`, `onNamedEvent name`, ...).
//
// This module reads both into outlines: plain structs with 1-based lines and
// columns (UTF-16 code units) and source offsets, for the Code page (outline,
// Go to Symbol, Go to Definition, diagnostics) and the Levels page (which
// functions a map's entities call). It is pure: no file I/O, no Qt GUI, and
// one linear pass over the text, so it is cheap on large files.
//
// Behaviour reference, read and written afresh rather than copied: id
// Software's DOOM-3 GPL source at https://github.com/id-Software/DOOM-3,
// neo/game/script/Script_Compiler.cpp (keywords, `$` entity values,
// namespaces, objects, scriptEvent), neo/game/script/Script_Program.cpp
// (idProgram::FindFunction, idProgram::GetDef scope rules) and neo/ui/Window.cpp
// / neo/ui/GuiScript.cpp (GUI window types, event and command names),
// GPL-3.0-or-later. See docs/CREDITS.md.

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

// --- Shared ---------------------------------------------------------------------

// A problem the parser found. `code` is stable for tests and automation:
// "unterminated-string", "unterminated-comment", "unexpected-closing-brace",
// "unclosed-brace", "duplicate-definition", "duplicate-window" (GUI).
// `severity` is "error", "warning" or "info"; `message` is translated.
struct IdTech4ScriptDiagnostic {
	QString code;
	QString severity;
	QString message;
	int line = 0;
	int column = 0;
};

// --- Lexer ------------------------------------------------------------------------

enum class IdTech4ScriptTokenKind {
	Name,            // identifier: letters, digits and _ not starting with a digit
	Number,          // 12, 0.5, .5, 0x1f
	String,          // "double quoted"; `text` holds the contents, escapes undone
	Literal,         // 'single quoted', a vector constant such as '0 0 1'
	EntityReference, // $name or $"name"; `text` holds the name without the $
	Directive,       // a preprocessor line (#include, #define ...); `text` without the #
	Punctuation,     // { } ( ) ; , . :: == += and the rest
};

struct IdTech4ScriptToken {
	IdTech4ScriptTokenKind kind = IdTech4ScriptTokenKind::Name;
	QString text;
	int line = 0;           // 1-based line of the first character
	int column = 0;         // 1-based column of the first character
	qsizetype offset = 0;   // offset of the first character in the source
	qsizetype length = 0;   // source length, quotes and $ included
};

struct IdTech4ScriptLexResult {
	QVector<IdTech4ScriptToken> tokens;
	QVector<IdTech4ScriptDiagnostic> diagnostics;
	int lineCount = 0;
};

// Splits script or GUI text into tokens, skipping whitespace and comments.
// `\n`, `\r\n` and a lone `\r` all end a line. Unterminated strings (a string
// may not cross a line end) and block comments are reported and closed at the
// line or text end, so the rest still reads.
IdTech4ScriptLexResult lexIdTech4Script(const QString& text);

// --- Script outline -------------------------------------------------------------

struct IdTech4ScriptParameter {
	QString type;
	QString name;
};

struct IdTech4ScriptNamespace {
	QString name;            // the last segment: "b" for namespace a { namespace b {
	QString qualifiedName;   // "a::b"
	QString parentPath;      // "a"; empty for a namespace at global scope
	int line = 0;            // line of the `namespace` keyword
	int column = 0;
	int endLine = 0;         // line of the closing brace; 0 when never closed
	qsizetype openBraceOffset = -1;
	qsizetype closeBraceOffset = -1;
};

struct IdTech4ScriptFunction {
	QString name;            // "main", "think"
	QString qualifiedName;   // "map_alpha1::main", "zombie::think"
	QString namespacePath;   // the namespace the declaration sits in; empty at global scope
	QString objectName;      // for methods: the object, as written ("zombie")
	QString returnType;
	QVector<IdTech4ScriptParameter> parameters;
	bool definition = false;     // has a body; false for a prototype ending in ;
	bool insideObject = false;   // a member prototype inside `object ... { }`
	int line = 0;                // line and column of the name
	int column = 0;
	int startLine = 0;           // line of the return type
	qsizetype startOffset = 0;   // offset of the return type
	int bodyStartLine = 0;       // line of `{`; 0 for prototypes
	int bodyEndLine = 0;         // line of the matching `}`; 0 when never closed
	qsizetype bodyStartOffset = -1;
	qsizetype bodyEndOffset = -1;
	// Text of the declaration as it reads: "void main()".
	QString signature;
};

struct IdTech4ScriptObjectMember {
	QString type;
	QString name;
	bool function = false;
	int line = 0;
	int column = 0;
};

struct IdTech4ScriptObject {
	QString name;
	QString qualifiedName;
	QString namespacePath;
	QString baseName;        // as written after `:`; empty means `object`
	QVector<IdTech4ScriptObjectMember> members;
	int line = 0;
	int column = 0;
	int endLine = 0;
	qsizetype openBraceOffset = -1;
	qsizetype closeBraceOffset = -1;
};

// `scriptEvent float getTime();`: a built-in event the game provides.
struct IdTech4ScriptEvent {
	QString name;
	QString returnType;
	QVector<IdTech4ScriptParameter> parameters;
	int line = 0;
	int column = 0;
};

// A variable declared at namespace scope (`float level_state;`).
struct IdTech4ScriptVariable {
	QString type;
	QString name;
	QString qualifiedName;
	QString namespacePath;
	int line = 0;
	int column = 0;
};

enum class IdTech4ScriptEntityReferenceForm {
	Dollar,          // $name
	GetEntity,       // sys.getEntity("name")
	GetEntityPrefix, // sys.getEntity("prefix_" + expr)
};

struct IdTech4ScriptEntityReference {
	QString name;
	IdTech4ScriptEntityReferenceForm form = IdTech4ScriptEntityReferenceForm::Dollar;
	int line = 0;
	int column = 0;            // of the $ or of the string
	qsizetype offset = 0;
	qsizetype length = 0;
	int function = -1;         // index into functions of the enclosing body; -1 at namespace scope
};

// A call written in a function body. Calls through `.` (sys.wait(), $door.open(),
// self.think()) are member calls of built-in events or object methods; the
// others name script functions and resolve with idTech4ScriptResolveCall().
struct IdTech4ScriptCall {
	QString name;              // as written, qualified when it was: "ns::fn"
	QString receiver;          // member calls: "sys", "self", "$door", ...; empty otherwise
	bool member = false;
	bool thread = false;       // `thread fn();`
	int function = -1;         // index into functions of the calling body
	int line = 0;
	int column = 0;
	// String and literal arguments in order, for asset references
	// (`$speaker.startSoundShader("snd_alarm", SND_CHANNEL_ANY)`).
	QStringList stringArguments;
	// Direct `$entity` arguments in order (`sys.trigger($tgr_intro)`).
	QStringList entityArguments;
};

// A reference to a file/namespace-scope variable inside a function body.
struct IdTech4ScriptVariableUse {
	QString name;              // qualified name of the variable
	int function = -1;         // index into functions of the enclosing body
	int line = 0;
	int column = 0;
	bool write = false;        // assigned (`=`, `+=`, `++`, `--`)
};

struct IdTech4ScriptInclude {
	QString path;              // as written, without quotes or angle brackets
	int line = 0;
	int column = 0;
};

struct IdTech4ScriptDefine {
	QString name;
	QString value;             // the rest of the directive line, trimmed
	int line = 0;
	int column = 0;
};

struct IdTech4ScriptOutline {
	QVector<IdTech4ScriptNamespace> namespaces;
	QVector<IdTech4ScriptFunction> functions;
	QVector<IdTech4ScriptObject> objects;
	QVector<IdTech4ScriptEvent> events;
	QVector<IdTech4ScriptVariable> variables;
	QVector<IdTech4ScriptVariableUse> variableUses;
	QVector<IdTech4ScriptEntityReference> entityReferences;
	QVector<IdTech4ScriptCall> calls;
	QVector<IdTech4ScriptInclude> includes;
	QVector<IdTech4ScriptDefine> defines;
	QVector<IdTech4ScriptDiagnostic> diagnostics;
	int lineCount = 0;
	// The line ending the text mostly uses ("\n" or "\r\n"); "\n" when it has none.
	QString lineEnding = QStringLiteral("\n");
};

// Reads a `.script` text. Never fails: a malformed text gives what could be
// read plus diagnostics (unbalanced braces, unterminated strings and comments,
// a second definition of a function, object or variable in one scope).
IdTech4ScriptOutline parseIdTech4Script(const QString& text);

// The function whose body holds `line`, or -1.
int idTech4ScriptFunctionAtLine(const IdTech4ScriptOutline& outline, int line);

// The qualified namespace around `line` ("a::b"), empty at global scope.
QString idTech4ScriptNamespaceAtLine(const IdTech4ScriptOutline& outline, int line);

// --- Name resolution across script files ---------------------------------------------
//
// A map's script is compiled into the program the game's own scripts built,
// so names resolve across several texts; callers pass every outline they
// have (the map's script first, then script/ files or included ones).

struct IdTech4ScriptFunctionLocation {
	int source = -1;           // index into the outlines passed
	int function = -1;         // index into that outline's functions
	[[nodiscard]] bool isValid() const { return source >= 0 && function >= 0; }
};

// The names several outlines define, hashed once so that many lookups stay
// cheap. Keys are qualified names ("a::b", "zombie::think").
struct IdTech4ScriptSymbolIndex {
	QHash<QString, IdTech4ScriptFunctionLocation> functions;   // a definition wins over a prototype
	QSet<QString> namespaces;
	QHash<QString, QString> objectBases;                        // object -> base as written
	QHash<QString, QString> objectNamespaces;                   // object -> namespace it sits in
};

IdTech4ScriptSymbolIndex idTech4ScriptSymbolIndex(const QVector<IdTech4ScriptOutline>& sources);

// The function a map key names (worldspawn `call*`, a trigger's `call`), as
// idProgram::FindFunction resolves it: from the global namespace, each `::`
// segment names a namespace (or, last, an object whose method follows), and
// a name not found in a namespace is looked for in the namespaces around it.
// A definition is preferred to a prototype; a prototype alone still resolves
// (its function has `definition == false`). Event declarations never resolve.
IdTech4ScriptFunctionLocation idTech4ScriptFindFunction(const IdTech4ScriptSymbolIndex& index, const QString& name);
IdTech4ScriptFunctionLocation idTech4ScriptFindFunction(const QVector<IdTech4ScriptOutline>& sources, const QString& name);

// The function a call written inside `scopeNamespace` (and, for a method's
// body, inside object `objectName`) resolves to, as the compiler looks names
// up: the object and its bases first, then the namespace and those around it.
IdTech4ScriptFunctionLocation idTech4ScriptResolveCall(const IdTech4ScriptSymbolIndex& index, const QString& writtenName,
	const QString& scopeNamespace, const QString& objectName = QString());
IdTech4ScriptFunctionLocation idTech4ScriptResolveCall(const QVector<IdTech4ScriptOutline>& sources, const QString& writtenName,
	const QString& scopeNamespace, const QString& objectName = QString());

// Whether `name` is an identifier the language accepts (letters, digits and
// _ not starting with a digit), and a function name possibly qualified with
// `::` segments of such identifiers.
bool idTech4ScriptIsIdentifier(const QString& name);
bool idTech4ScriptIsQualifiedName(const QString& name);

// The script language's keywords and built-in type names, for highlighting
// and completion.
QStringList idTech4ScriptKeywords();
QStringList idTech4ScriptTypeNames();

// --- GUI outline --------------------------------------------------------------------

enum class IdTech4GuiItemKind {
	Window,      // windowDef, editDef, choiceDef, ... with a name
	Event,       // onAction, onTime 500, onNamedEvent name, ...
	Definition,  // definefloat, definevec4, float
};

struct IdTech4GuiItem {
	IdTech4GuiItemKind kind = IdTech4GuiItemKind::Window;
	QString keyword;     // as written: "windowDef", "onTime", "definefloat"
	QString name;        // window or variable name; onTime's time; onNamedEvent's event
	int parent = -1;     // index of the enclosing window; -1 at file scope
	int depth = 0;       // 0 for a window at file scope
	int line = 0;
	int column = 0;
	int endLine = 0;     // line of the closing brace; 0 for definitions or never closed
};

struct IdTech4GuiOutline {
	QVector<IdTech4GuiItem> items;
	QVector<IdTech4ScriptInclude> includes;
	QVector<IdTech4ScriptDiagnostic> diagnostics;
	int lineCount = 0;
};

// Reads a `.gui` text: windows with their nesting, event blocks and
// definitions, plus diagnostics (unbalanced braces, unterminated strings and
// comments, two windows of one name, which idWindow's name lookups confuse).
IdTech4GuiOutline parseIdTech4Gui(const QString& text);

// Window type keywords (windowDef, editDef, ...), event block names
// (onAction, onTime, ...), GUI script commands (set, transition, ...) and
// common window properties, for highlighting.
QStringList idTech4GuiWindowKeywords();
QStringList idTech4GuiEventKeywords();
QStringList idTech4GuiCommandKeywords();
QStringList idTech4GuiPropertyKeywords();

// --- Model animation frame script calls (.def) ------------------------------------
//
// Doom 3 and Quake 4 model decls trigger map script functions on animation
// frames (`frame 3640 call map_airdefense1::callLevelStart`, or comma-separated
// frame lists such as `frame 3496,3830,4130 call map_airdefense1::doHeartbeatSound`).

struct IdTech4DefFrameCall {
	QString modelName;
	QString animName;
	QString frames;        // "3640" or "3496,3830,4130"
	QString functionName;  // "map_airdefense1::callLevelStart"
	int line = 0;
	int column = 0;
};

QVector<IdTech4DefFrameCall> parseIdTech4DefFrameCalls(const QString& defText);

} // namespace slopstudio
