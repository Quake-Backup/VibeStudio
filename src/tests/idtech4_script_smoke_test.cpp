// idTech4 script and GUI parsing (core/idtech4_script.h): the lexer, the
// script outline (namespaces, objects, methods, events, variables, $name and
// sys.getEntity references, calls, includes, defines), diagnostics, name
// resolution as idProgram::FindFunction does it, and the GUI outline. Every
// text here is synthetic and written by the test.

#include "core/idtech4_script.h"

#include <QCoreApplication>
#include <QElapsedTimer>

#include <cstdio>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* label)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", label);
	}
	return condition;
}

const IdTech4ScriptFunction* functionNamed(const IdTech4ScriptOutline& outline, const QString& qualifiedName, bool definition)
{
	for (const IdTech4ScriptFunction& function : outline.functions) {
		if (function.qualifiedName == qualifiedName && function.definition == definition) {
			return &function;
		}
	}
	return nullptr;
}

bool hasDiagnostic(const QVector<IdTech4ScriptDiagnostic>& diagnostics, const char* code, int line)
{
	for (const IdTech4ScriptDiagnostic& diagnostic : diagnostics) {
		if (diagnostic.code == QLatin1String(code) && diagnostic.line == line && !diagnostic.message.isEmpty()) {
			return true;
		}
	}
	return false;
}

QString functionName(const QVector<IdTech4ScriptOutline>& sources, const IdTech4ScriptFunctionLocation& location)
{
	return location.isValid() ? sources.at(location.source).functions.at(location.function).qualifiedName : QString();
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	bool ok = true;

	// --- Lexer --------------------------------------------------------------------
	{
		const QString text = QStringLiteral("#include \"script/doom_defs.script\" // defs\r\n"
											"$door_1.open( '0 0 1', \"say \\\"hi\\\"\" ); // note\r\n"
											"/* block\r\n comment */ ns::fn( 0x1F, .5, 2.25 ) += $\"odd name\";\r\n");
		const IdTech4ScriptLexResult lexed = lexIdTech4Script(text);
		ok &= expect(lexed.diagnostics.isEmpty(), "a clean text lexes without diagnostics");
		ok &= expect(lexed.lineCount == 5, "CRLF line ends count once each");
		ok &= expect(!lexed.tokens.isEmpty() && lexed.tokens.first().kind == IdTech4ScriptTokenKind::Directive
				&& lexed.tokens.first().text == QStringLiteral("include \"script/doom_defs.script\""),
			"a directive token holds its line without the # or a trailing comment");
		const IdTech4ScriptToken& entity = lexed.tokens.at(1);
		ok &= expect(entity.kind == IdTech4ScriptTokenKind::EntityReference && entity.text == QStringLiteral("door_1") && entity.line == 2 && entity.column == 1
				&& entity.length == 7,
			"$name is one entity-reference token with its position");
		bool literal = false;
		bool escaped = false;
		bool qualified = false;
		bool hex = false;
		bool odd = false;
		bool compound = false;
		for (const IdTech4ScriptToken& token : lexed.tokens) {
			literal |= token.kind == IdTech4ScriptTokenKind::Literal && token.text == QStringLiteral("0 0 1");
			escaped |= token.kind == IdTech4ScriptTokenKind::String && token.text == QStringLiteral("say \"hi\"");
			qualified |= token.kind == IdTech4ScriptTokenKind::Punctuation && token.text == QStringLiteral("::") && token.line == 4;
			hex |= token.kind == IdTech4ScriptTokenKind::Number && token.text == QStringLiteral("0x1F");
			odd |= token.kind == IdTech4ScriptTokenKind::EntityReference && token.text == QStringLiteral("odd name");
			compound |= token.kind == IdTech4ScriptTokenKind::Punctuation && token.text == QStringLiteral("+=");
		}
		ok &= expect(literal, "single quotes make a vector literal");
		ok &= expect(escaped, "string escapes are undone");
		ok &= expect(qualified, ":: is one token, on the line after a block comment that spans a line end");
		ok &= expect(hex, "hex numbers read whole");
		ok &= expect(odd, "$\"quoted name\" is an entity reference");
		ok &= expect(compound, "two-character operators read as one token");

		const IdTech4ScriptLexResult broken = lexIdTech4Script(QStringLiteral("string s = \"open\nfloat f;\n/* never closed\n"));
		ok &= expect(hasDiagnostic(broken.diagnostics, "unterminated-string", 1), "a string cut by a line end is reported");
		ok &= expect(hasDiagnostic(broken.diagnostics, "unterminated-comment", 3), "a block comment never closed is reported");
		bool readOn = false;
		for (const IdTech4ScriptToken& token : broken.tokens) {
			readOn |= token.text == QStringLiteral("f") && token.line == 2;
		}
		ok &= expect(readOn, "the lexer reads on after an unterminated string");
	}

	// --- Script outline --------------------------------------------------------------
	const QString script = QStringLiteral(
		"#include \"script/doom_defs.script\"\n"              // 1
		"#define LIFT_SPEED 2\n"                              // 2
		"\n"                                                  // 3
		"float level_state, level_count;\n"                   // 4
		"entity door = $door_main;\n"                         // 5
		"\n"                                                  // 6
		"scriptEvent float getTime();\n"                      // 7
		"\n"                                                  // 8
		"object lift_controller : func_mover {\n"             // 9
		"\tfloat speed;\n"                                    // 10
		"\tvoid raise();\n"                                   // 11
		"\tvoid lower();\n"                                   // 12
		"};\n"                                                // 13
		"\n"                                                  // 14
		"void lift_controller::raise() {\n"                   // 15
		"\tself.moveTo( $lift_top );\n"                       // 16
		"\tthread lower();\n"                                 // 17
		"}\n"                                                 // 18
		"\n"                                                  // 19
		"namespace map_lab {\n"                               // 20
		"\tvoid open_door( entity who, float delay ) {\n"     // 21
		"\t\t$door_1.open();\n"                               // 22
		"\t\tsys.getEntity( \"door_2\" ).open();\n"           // 23
		"\t\t$speaker_1.startSoundShader( \"snd_alarm\", 0 );\n" // 24
		"\t\tsys.wait( 1 );\n"                                // 25
		"\t}\n"                                               // 26
		"\n"                                                  // 27
		"\tnamespace inner {\n"                               // 28
		"\t\tvoid helper() {\n"                               // 29
		"\t\t\tmap_lab::open_door( $player1, 0 );\n"          // 30
		"\t\t\topen_door( $player1, 1 );\n"                   // 31
		"\t\t}\n"                                             // 32
		"\t}\n"                                               // 33
		"\n"                                                  // 34
		"\tvoid main() {\n"                                   // 35
		"\t\tthread open_door( $player1, 2 );\n"              // 36
		"\t\tinner::helper();\n"                              // 37
		"\t\t/* a { in a comment */\n"                        // 38
		"\t\t// and a } in another\n"                         // 39
		"\t\tstring s = \"a { in a string\";\n"               // 40
		"\t\tif ( level_state ) { while ( 0 ) { } }\n"        // 41
		"\t}\n"                                               // 42
		"}\n"                                                 // 43
		"void prototype_only();\n");                          // 44
	const IdTech4ScriptOutline outline = parseIdTech4Script(script);
	ok &= expect(outline.diagnostics.isEmpty(), "the sample script parses without diagnostics");
	if (!outline.diagnostics.isEmpty()) {
		for (const IdTech4ScriptDiagnostic& diagnostic : outline.diagnostics) {
			std::fprintf(stderr, "  %d: %s %s\n", diagnostic.line, qPrintable(diagnostic.code), qPrintable(diagnostic.message));
		}
	}
	ok &= expect(outline.lineCount == 45 && outline.lineEnding == QStringLiteral("\n"), "line count and line ending");
	ok &= expect(outline.includes.size() == 1 && outline.includes.first().path == QStringLiteral("script/doom_defs.script") && outline.includes.first().line == 1,
		"#include paths are read without quotes");
	ok &= expect(outline.defines.size() == 1 && outline.defines.first().name == QStringLiteral("LIFT_SPEED") && outline.defines.first().value == QStringLiteral("2"),
		"#define names and values are read");
	ok &= expect(outline.namespaces.size() == 2 && outline.namespaces.at(0).qualifiedName == QStringLiteral("map_lab") && outline.namespaces.at(0).endLine == 43
			&& outline.namespaces.at(1).qualifiedName == QStringLiteral("map_lab::inner") && outline.namespaces.at(1).parentPath == QStringLiteral("map_lab")
			&& outline.namespaces.at(1).line == 28 && outline.namespaces.at(1).endLine == 33,
		"nested namespaces have qualified names and line ranges");
	ok &= expect(outline.objects.size() == 1 && outline.objects.first().name == QStringLiteral("lift_controller")
			&& outline.objects.first().baseName == QStringLiteral("func_mover") && outline.objects.first().members.size() == 3
			&& outline.objects.first().members.at(0).name == QStringLiteral("speed") && !outline.objects.first().members.at(0).function
			&& outline.objects.first().members.at(1).function && outline.objects.first().endLine == 13,
		"objects keep their base and members");
	ok &= expect(outline.events.size() == 1 && outline.events.first().name == QStringLiteral("getTime") && outline.events.first().returnType == QStringLiteral("float"),
		"scriptEvent declarations are events");
	ok &= expect(outline.variables.size() == 3 && outline.variables.at(0).name == QStringLiteral("level_state") && outline.variables.at(1).name == QStringLiteral("level_count")
			&& outline.variables.at(2).qualifiedName == QStringLiteral("door") && outline.variables.at(2).type == QStringLiteral("entity"),
		"global variables, including several on one line");

	const IdTech4ScriptFunction* raise = functionNamed(outline, QStringLiteral("lift_controller::raise"), true);
	const IdTech4ScriptFunction* raisePrototype = functionNamed(outline, QStringLiteral("lift_controller::raise"), false);
	ok &= expect(raise && raise->objectName == QStringLiteral("lift_controller") && raise->line == 15 && raise->bodyStartLine == 15 && raise->bodyEndLine == 18
			&& !raise->insideObject,
		"a method defined outside its object");
	ok &= expect(raisePrototype && raisePrototype->insideObject && raisePrototype->line == 11, "the member prototype inside the object");
	const IdTech4ScriptFunction* openDoor = functionNamed(outline, QStringLiteral("map_lab::open_door"), true);
	ok &= expect(openDoor && openDoor->name == QStringLiteral("open_door") && openDoor->namespacePath == QStringLiteral("map_lab") && openDoor->returnType == QStringLiteral("void")
			&& openDoor->parameters.size() == 2 && openDoor->parameters.at(0).type == QStringLiteral("entity") && openDoor->parameters.at(0).name == QStringLiteral("who")
			&& openDoor->signature == QStringLiteral("void open_door(entity who, float delay)") && openDoor->bodyEndLine == 26,
		"a function in a namespace: name, parameters, signature, body lines");
	ok &= expect(functionNamed(outline, QStringLiteral("map_lab::inner::helper"), true) != nullptr, "a function in a nested namespace");
	const IdTech4ScriptFunction* main = functionNamed(outline, QStringLiteral("map_lab::main"), true);
	ok &= expect(main && main->bodyStartLine == 35 && main->bodyEndLine == 42, "braces in comments and strings do not end a body");
	const IdTech4ScriptFunction* prototype = functionNamed(outline, QStringLiteral("prototype_only"), false);
	ok &= expect(prototype && prototype->bodyStartLine == 0, "a prototype has no body");

	// Entity references: $name anywhere, sys.getEntity("name") with a literal.
	QStringList references;
	for (const IdTech4ScriptEntityReference& reference : outline.entityReferences) {
		const QString owner = reference.function >= 0 ? outline.functions.at(reference.function).qualifiedName : QStringLiteral("-");
		references << QStringLiteral("%1@%2:%3%4").arg(reference.name, owner).arg(reference.line)
						  .arg(reference.form == IdTech4ScriptEntityReferenceForm::GetEntity ? QStringLiteral("g") : QString());
	}
	ok &= expect(references.contains(QStringLiteral("door_main@-:5")), "a $name in a global initialiser has no function");
	ok &= expect(references.contains(QStringLiteral("lift_top@lift_controller::raise:16")), "a $name inside a method");
	ok &= expect(references.contains(QStringLiteral("door_1@map_lab::open_door:22")), "a $name with a member call");
	ok &= expect(references.contains(QStringLiteral("door_2@map_lab::open_door:23g")), "sys.getEntity(\"name\") is a reference");
	ok &= expect(references.count() == 8, "every reference is found once");

	// Calls: plain, qualified, thread, member.
	QStringList calls;
	bool alarmArgument = false;
	for (const IdTech4ScriptCall& call : outline.calls) {
		const QString owner = call.function >= 0 ? outline.functions.at(call.function).qualifiedName : QStringLiteral("-");
		calls << QStringLiteral("%1%2%3@%4:%5").arg(call.thread ? QStringLiteral("thread ") : QString(),
				  call.member ? call.receiver + QStringLiteral(".") : QString(), call.name, owner).arg(call.line);
		alarmArgument |= call.name == QStringLiteral("startSoundShader") && call.receiver == QStringLiteral("$speaker_1")
			&& call.stringArguments == QStringList {QStringLiteral("snd_alarm")};
	}
	ok &= expect(calls.contains(QStringLiteral("self.moveTo@lift_controller::raise:16")), "member call through self");
	ok &= expect(calls.contains(QStringLiteral("thread lower@lift_controller::raise:17")), "thread call");
	ok &= expect(calls.contains(QStringLiteral("map_lab::open_door@map_lab::inner::helper:30")), "qualified call");
	ok &= expect(calls.contains(QStringLiteral("open_door@map_lab::inner::helper:31")), "plain call");
	ok &= expect(calls.contains(QStringLiteral("thread open_door@map_lab::main:36")), "thread call in a namespace");
	ok &= expect(calls.contains(QStringLiteral("inner::helper@map_lab::main:37")), "relative qualified call");
	ok &= expect(calls.contains(QStringLiteral("sys.wait@map_lab::open_door:25")), "sys event call");
	ok &= expect(alarmArgument, "string arguments of member calls are kept");
	bool keywordCall = false;
	for (const IdTech4ScriptCall& call : outline.calls) {
		keywordCall |= call.name == QStringLiteral("if") || call.name == QStringLiteral("while");
	}
	ok &= expect(!keywordCall, "if and while are not calls");

	ok &= expect(idTech4ScriptFunctionAtLine(outline, 23) >= 0 && outline.functions.at(idTech4ScriptFunctionAtLine(outline, 23)).qualifiedName == QStringLiteral("map_lab::open_door"),
		"the function around a line");
	ok &= expect(idTech4ScriptFunctionAtLine(outline, 27) < 0, "no function between bodies");
	ok &= expect(idTech4ScriptNamespaceAtLine(outline, 30) == QStringLiteral("map_lab::inner") && idTech4ScriptNamespaceAtLine(outline, 35) == QStringLiteral("map_lab")
			&& idTech4ScriptNamespaceAtLine(outline, 15).isEmpty(),
		"the namespace around a line");

	// --- Name resolution ---------------------------------------------------------------
	const QString base = QStringLiteral("void main_helper() { }\nobject func_mover { void lower(); };\nvoid func_mover::lower() { }\n");
	const QVector<IdTech4ScriptOutline> sources {outline, parseIdTech4Script(base)};
	const IdTech4ScriptSymbolIndex index = idTech4ScriptSymbolIndex(sources);
	ok &= expect(functionName(sources, idTech4ScriptFindFunction(index, QStringLiteral("map_lab::main"))) == QStringLiteral("map_lab::main"), "FindFunction: qualified name");
	ok &= expect(!idTech4ScriptFindFunction(index, QStringLiteral("main")).isValid(), "FindFunction starts at global scope: a namespaced main is not main");
	ok &= expect(functionName(sources, idTech4ScriptFindFunction(index, QStringLiteral("map_lab::inner::helper"))) == QStringLiteral("map_lab::inner::helper"),
		"FindFunction: nested namespaces");
	ok &= expect(functionName(sources, idTech4ScriptFindFunction(index, QStringLiteral("map_lab::inner::open_door"))) == QStringLiteral("map_lab::open_door"),
		"FindFunction: a name missing from a namespace is found in the one around it, as GetDef does");
	ok &= expect(functionName(sources, idTech4ScriptFindFunction(index, QStringLiteral("map_lab::main_helper"))) == QStringLiteral("main_helper"),
		"FindFunction: down to the global namespace, across sources");
	ok &= expect(!idTech4ScriptFindFunction(index, QStringLiteral("nowhere::main")).isValid(), "FindFunction: an unknown namespace resolves nothing");
	ok &= expect(!idTech4ScriptFindFunction(index, QStringLiteral("getTime")).isValid(), "FindFunction: events never resolve");
	ok &= expect(!idTech4ScriptFindFunction(index, QStringLiteral("map lab::main")).isValid() && !idTech4ScriptFindFunction(index, QStringLiteral("::main")).isValid(),
		"FindFunction: malformed names resolve nothing");
	const IdTech4ScriptFunctionLocation method = idTech4ScriptFindFunction(index, QStringLiteral("lift_controller::raise"));
	ok &= expect(method.isValid() && sources.at(method.source).functions.at(method.function).definition, "FindFunction: an object method, the definition preferred");
	const IdTech4ScriptFunctionLocation declared = idTech4ScriptFindFunction(index, QStringLiteral("prototype_only"));
	ok &= expect(declared.isValid() && !sources.at(declared.source).functions.at(declared.function).definition, "FindFunction: a prototype alone still resolves");
	ok &= expect(functionName(sources, idTech4ScriptResolveCall(index, QStringLiteral("open_door"), QStringLiteral("map_lab::inner"))) == QStringLiteral("map_lab::open_door"),
		"ResolveCall: a plain call looks outward through namespaces");
	ok &= expect(functionName(sources, idTech4ScriptResolveCall(index, QStringLiteral("inner::helper"), QStringLiteral("map_lab"))) == QStringLiteral("map_lab::inner::helper"),
		"ResolveCall: a relative qualified call");
	const IdTech4ScriptFunctionLocation inherited = idTech4ScriptResolveCall(index, QStringLiteral("lower"), QString(), QStringLiteral("lift_controller"));
	ok &= expect(inherited.isValid() && sources.at(inherited.source).functions.at(inherited.function).qualifiedName == QStringLiteral("lift_controller::lower"),
		"ResolveCall: a method's body sees its object's methods first");
	const IdTech4ScriptFunctionLocation fromBase = idTech4ScriptResolveCall(sources, QStringLiteral("lower"), QString(), QStringLiteral("func_mover"));
	ok &= expect(fromBase.isValid() && fromBase.source == 1 && sources.at(1).functions.at(fromBase.function).definition, "ResolveCall: the overload taking outlines");
	ok &= expect(idTech4ScriptIsQualifiedName(QStringLiteral("a::b_2::c")) && !idTech4ScriptIsQualifiedName(QStringLiteral("a::")) && !idTech4ScriptIsQualifiedName(QStringLiteral("2a"))
			&& idTech4ScriptIsIdentifier(QStringLiteral("_x1")) && !idTech4ScriptIsIdentifier(QStringLiteral("a-b")),
		"identifier checks");
	ok &= expect(idTech4ScriptKeywords().contains(QStringLiteral("scriptEvent")) && idTech4ScriptTypeNames().contains(QStringLiteral("vector")), "keyword lists");

	// --- Diagnostics ------------------------------------------------------------------------
	const QString broken = QStringLiteral(
		"void a() {\n"                          // 1
		"}\n"                                   // 2
		"void a() {\n"                          // 3
		"}\n"                                   // 4
		"}\n"                                   // 5
		"namespace broken {\n"                  // 6
		"void b() {\n"                          // 7
		"\tstring s = \"unterminated;\n"        // 8
		"}\n"                                   // 9
		"float twice;\n"                        // 10
		"float twice;\n"                        // 11
		"object o { float f; float f; };\n"     // 12
		"/* never closed\n");                   // 13
	const IdTech4ScriptOutline problems = parseIdTech4Script(broken);
	ok &= expect(hasDiagnostic(problems.diagnostics, "duplicate-definition", 3), "a second body of a function is reported");
	ok &= expect(hasDiagnostic(problems.diagnostics, "unexpected-closing-brace", 5), "a closing brace that closes nothing is reported");
	ok &= expect(hasDiagnostic(problems.diagnostics, "unterminated-string", 8), "an unterminated string is reported");
	ok &= expect(hasDiagnostic(problems.diagnostics, "duplicate-definition", 11), "a second global variable in one namespace is reported");
	ok &= expect(hasDiagnostic(problems.diagnostics, "duplicate-definition", 12), "a member declared twice is reported");
	ok &= expect(hasDiagnostic(problems.diagnostics, "unterminated-comment", 13), "an unterminated comment is reported");
	ok &= expect(hasDiagnostic(problems.diagnostics, "unclosed-brace", 6), "a namespace never closed is reported at its line");
	for (int at = 1; at < problems.diagnostics.size(); ++at) {
		ok &= expect(problems.diagnostics.at(at - 1).line <= problems.diagnostics.at(at).line, "diagnostics come in line order");
	}
	const IdTech4ScriptOutline openBody = parseIdTech4Script(QStringLiteral("void never() {\n\tif ( 1 ) {\n"));
	ok &= expect(hasDiagnostic(openBody.diagnostics, "unclosed-brace", 1), "a body never closed is reported at its brace");
	const IdTech4ScriptOutline reopened = parseIdTech4Script(QStringLiteral("namespace n { void a() {} }\nnamespace n { void b() {} }\n"));
	ok &= expect(reopened.diagnostics.isEmpty() && reopened.namespaces.size() == 2, "a namespace may be opened twice");

	// --- GUI outline ------------------------------------------------------------------------
	const QString gui = QStringLiteral(
		"#include \"guis/common.gui\"\n"                                         // 1
		"windowDef Desktop {\n"                                                  // 2
		"\trect 0, 0, 640, 480\n"                                                // 3
		"\twindowDef button1 {\n"                                                // 4
		"\t\ttext \"Go { now\"\n"                                                // 5
		"\t\tonAction {\n"                                                       // 6
		"\t\t\tif ( \"gui::state\" == 1 ) { set \"cmd\" \"play\"; }\n"         // 7
		"\t\t}\n"                                                                // 8
		"\t\tonTime 500 {\n"                                                     // 9
		"\t\t\ttransition \"matcolor\" \"1 1 1 0\" \"1 1 1 1\" \"200\";\n"     // 10
		"\t\t}\n"                                                                // 11
		"\t}\n"                                                                  // 12
		"\tonNamedEvent open {\n"                                                // 13
		"\t\tresetTime \"0\";\n"                                                 // 14
		"\t}\n"                                                                  // 15
		"\tdefinefloat speed 1\n"                                                // 16
		"\tEDITDEF BUTTON1 {\n"                                                  // 17
		"\t}\n"                                                                  // 18
		"}\n");                                                                  // 19
	const IdTech4GuiOutline guiOutline = parseIdTech4Gui(gui);
	QStringList items;
	for (const IdTech4GuiItem& item : guiOutline.items) {
		items << QStringLiteral("%1 %2 p%3 d%4 %5-%6").arg(item.keyword, item.name).arg(item.parent).arg(item.depth).arg(item.line).arg(item.endLine);
	}
	const QStringList expected {
		QStringLiteral("windowDef Desktop p-1 d0 2-19"),
		QStringLiteral("windowDef button1 p0 d1 4-12"),
		QStringLiteral("onAction  p1 d2 6-8"),
		QStringLiteral("onTime 500 p1 d2 9-11"),
		QStringLiteral("onNamedEvent open p0 d1 13-15"),
		QStringLiteral("definefloat speed p0 d1 16-0"),
		QStringLiteral("EDITDEF BUTTON1 p0 d1 17-18"),
	};
	ok &= expect(items == expected, "GUI windows, events and definitions with their nesting and lines");
	if (items != expected) {
		for (const QString& item : items) {
			std::fprintf(stderr, "  %s\n", qPrintable(item));
		}
	}
	ok &= expect(guiOutline.includes.size() == 1 && guiOutline.includes.first().path == QStringLiteral("guis/common.gui"), "GUI includes");
	ok &= expect(guiOutline.diagnostics.size() == 1 && guiOutline.diagnostics.first().code == QStringLiteral("duplicate-window")
			&& guiOutline.diagnostics.first().severity == QStringLiteral("warning") && guiOutline.diagnostics.first().line == 17,
		"two windows of one name, whatever their case, draw a warning");
	const IdTech4GuiOutline guiBroken = parseIdTech4Gui(QStringLiteral("windowDef Desktop {\n}\n}\nwindowDef Open {\n"));
	ok &= expect(hasDiagnostic(guiBroken.diagnostics, "unexpected-closing-brace", 3) && hasDiagnostic(guiBroken.diagnostics, "unclosed-brace", 4),
		"GUI brace problems");
	ok &= expect(idTech4GuiWindowKeywords().contains(QStringLiteral("windowDef")) && idTech4GuiEventKeywords().contains(QStringLiteral("onNamedEvent"))
			&& idTech4GuiCommandKeywords().contains(QStringLiteral("transition")) && idTech4GuiPropertyKeywords().contains(QStringLiteral("rect")),
		"GUI keyword lists");

	// --- Size -------------------------------------------------------------------------------
	{
		QString large;
		large.reserve(4 * 1024 * 1024);
		large += QStringLiteral("namespace big {\n");
		constexpr int kFunctions = 20000;
		for (int number = 0; number < kFunctions; ++number) {
			large += QStringLiteral("void f%1( entity e ) {\n\t$door_%1.open();\n\tsys.wait( 0.5 );\n\tf%2( e );\n}\n").arg(number).arg((number + 1) % kFunctions);
		}
		large += QStringLiteral("}\n");
		QElapsedTimer timer;
		timer.start();
		const IdTech4ScriptOutline big = parseIdTech4Script(large);
		const qint64 elapsed = timer.elapsed();
		std::fprintf(stderr, "parsed %lld characters, %d functions in %lld ms\n", static_cast<long long>(large.size()), static_cast<int>(big.functions.size()),
			static_cast<long long>(elapsed));
		ok &= expect(big.functions.size() == kFunctions && big.entityReferences.size() == kFunctions && big.calls.size() == 3 * kFunctions && big.diagnostics.isEmpty(),
			"a large script parses whole");
		const IdTech4ScriptSymbolIndex bigIndex = idTech4ScriptSymbolIndex({big});
		ok &= expect(idTech4ScriptFindFunction(bigIndex, QStringLiteral("big::f19999")).isValid(), "lookups in a large script");
	}

	if (!ok) {
		return 1;
	}
	std::fprintf(stdout, "idtech4-script-smoke: ok\n");
	return 0;
}
