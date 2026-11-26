// The Code page's highlighter, read as the editor reads it: the formats each
// line's layout holds. Covers the language table (ids, display names and the
// file table in core/code_files), the single comment/string scanner, the idTech
// and Doom languages, problem marks, and progressive highlighting of large
// documents (slices, visible lines first, hidden documents waiting, edits that
// do not hold the keystroke, the shared work tracker).

#include "app/studio_progress.h"
#include "app/studio_theme.h"
#include "app/syntax_highlight.h"
#include "core/code_files.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QPlainTextDocumentLayout>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSet>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <memory>

using namespace slopstudio;

namespace {

bool g_ok = true;

void expect(bool condition, const QString& message)
{
	if (!condition) {
		std::cerr << "FAIL: " << message.toStdString() << '\n';
		g_ok = false;
	}
}

const StudioSyntaxTheme kTheme = studioSyntaxTheme(false, false);

struct Highlighted {
	std::unique_ptr<QTextDocument> document;
	StudioSyntaxHighlighter* highlighter = nullptr;
};

Highlighted highlight(StudioLanguage language, const QString& text)
{
	Highlighted result;
	result.document = std::make_unique<QTextDocument>();
	result.document->setDocumentLayout(new QPlainTextDocumentLayout(result.document.get()));
	result.highlighter = new StudioSyntaxHighlighter(result.document.get());
	result.highlighter->setTheme(kTheme);
	{
		// As the shell loads a file: text first with signals blocked, then
		// one pass over it.
		const QSignalBlocker blocker(result.document.get());
		result.document->setPlainText(text);
	}
	result.highlighter->setLanguage(language);
	result.highlighter->finishPendingHighlight();
	return result;
}

QTextCharFormat formatAt(const QTextDocument& document, int line, int column)
{
	const QTextBlock block = document.findBlockByNumber(line);
	if (!block.isValid()) {
		return {};
	}
	for (const QTextLayout::FormatRange& range : block.layout()->formats()) {
		if (column >= range.start && column < range.start + range.length) {
			return range.format;
		}
	}
	return {};
}

// The colour at the first character of `needle` (its nth occurrence) on a line.
QColor colourOf(const Highlighted& fixture, int line, const QString& needle, int occurrence = 0)
{
	const QString text = fixture.document->findBlockByNumber(line).text();
	int column = -1;
	for (int found = 0; found <= occurrence; ++found) {
		column = static_cast<int>(text.indexOf(needle, column + 1));
		if (column < 0) {
			return {};
		}
	}
	return formatAt(*fixture.document, line, column).foreground().color();
}

bool hasFormats(const QTextBlock& block)
{
	return block.isValid() && !block.layout()->formats().isEmpty();
}

bool waitFor(const std::function<bool()>& ready, int milliseconds = 120000)
{
	QElapsedTimer timer;
	timer.start();
	while (!ready() && timer.elapsed() < milliseconds) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
	}
	return ready();
}

void checkLanguageTable()
{
	const QVector<StudioLanguageDescriptor> descriptors = studioLanguageDescriptors();
	QSet<QString> ids;
	const QStringList coreIds = codeFileLanguageIds();
	for (const StudioLanguageDescriptor& descriptor : descriptors) {
		expect(!descriptor.id.isEmpty() && !ids.contains(descriptor.id), QStringLiteral("each language has its own id: %1").arg(descriptor.id));
		ids.insert(descriptor.id);
		expect(studioLanguageFromId(studioLanguageId(descriptor.language)) == descriptor.language,
			QStringLiteral("an id names its language again: %1").arg(descriptor.id));
		expect(studioLanguageId(descriptor.language) == descriptor.id, QStringLiteral("the descriptor and the id agree: %1").arg(descriptor.id));
		expect(!descriptor.displayName.isEmpty() && studioLanguageDisplayName(descriptor.language) == descriptor.displayName,
			QStringLiteral("each language has a display name: %1").arg(descriptor.id));
		expect(coreIds.contains(descriptor.id), QStringLiteral("the file table knows the language: %1").arg(descriptor.id));
		expect(!descriptor.extensions.isEmpty() && descriptor.extensions == codeFileLanguagePatterns(descriptor.id),
			QStringLiteral("the descriptor's files come from the one file table: %1").arg(descriptor.id));
		StudioLanguageDescriptor single;
		expect(studioLanguageDescriptorFor(descriptor.language, &single) && single.id == descriptor.id,
			QStringLiteral("one descriptor can be asked for: %1").arg(descriptor.id));
	}
	for (const QString& id : coreIds) {
		expect(ids.contains(id), QStringLiteral("every file language has a highlighter descriptor: %1").arg(id));
	}
	expect(descriptors.size() == ids.size() && descriptors.size() >= 26, QStringLiteral("all languages are listed"));
	expect(studioLanguageFromId(QStringLiteral("no-such-language")) == StudioLanguage::PlainText
		&& studioLanguageFromId(QStringLiteral("C")) == StudioLanguage::Cpp
		&& studioLanguageFromId(QStringLiteral("zs")) == StudioLanguage::ZScript
		&& studioLanguageFromId(QStringLiteral("QC")) == StudioLanguage::QuakeC,
		QStringLiteral("aliases are forgiving and unknown ids are plain text"));

	const struct {
		const char* path;
		StudioLanguage language;
		const char* toggleToken;
	} files[] = {
		{"autoexec.cfg", StudioLanguage::Config, "//"},
		{"ui/main.menu", StudioLanguage::Quake3Menu, "//"},
		{"scripts/arena1.arena", StudioLanguage::InfoBlock, "//"},
		{"botfiles/bots/sarge.bot", StudioLanguage::InfoBlock, "//"},
		{"settings.ini", StudioLanguage::Ini, ";"},
		{"game/g_combat.c", StudioLanguage::Cpp, "//"},
		{"game/q_shared.h", StudioLanguage::Cpp, "//"},
		{"tools/build.py", StudioLanguage::Python, "#"},
		{"meson.build", StudioLanguage::Meson, "#"},
		{"scripts/init.lua", StudioLanguage::Lua, "--"},
		{"acs/doors.acs", StudioLanguage::Acs, "//"},
		{"DECORATE", StudioLanguage::Decorate, "//"},
		{"zscript.zs", StudioLanguage::ZScript, "//"},
		{"zmapinfo.txt", StudioLanguage::MapInfo, "//"},
		{"SNDINFO", StudioLanguage::SndInfo, "//"},
		{"ANIMDEFS.lmp", StudioLanguage::AnimDefs, "//"},
		{"patch.deh", StudioLanguage::Dehacked, "#"},
		{"GLDEFS", StudioLanguage::ZDoomLump, "//"},
		{"materials/base.mtr", StudioLanguage::Doom3Material, "//"},
		{"guis/mainmenu.gui", StudioLanguage::Doom3Gui, "//"},
		{"script/doom_main.script", StudioLanguage::Doom3Script, "//"},
		{"sound/weapons.sndshd", StudioLanguage::Doom3Decl, "//"},
		{"def/monsters.def", StudioLanguage::EntityDef, "//"},
		{"maps/q3dm1.ent", StudioLanguage::MapSource, "//"},
		{"project.slopworkspace", StudioLanguage::Json, ""},
		{"draft.sloppackage", StudioLanguage::Json, ""},
	};
	for (const auto& file : files) {
		const QString path = QString::fromLatin1(file.path);
		expect(studioLanguageForPath(path) == file.language, QStringLiteral("%1 opens in its language (got %2)").arg(path, studioLanguageId(studioLanguageForPath(path))));
		StudioLanguageDescriptor descriptor;
		studioLanguageDescriptorFor(file.language, &descriptor);
		expect(descriptor.lineCommentTokens.value(0) == QString::fromLatin1(file.toggleToken),
			QStringLiteral("Toggle Line Comment in %1 uses %2").arg(path, QString::fromLatin1(file.toggleToken)));
	}
}

// A03: ";" separates console commands; menus and info blocks are C-like.
void checkCommentTokens()
{
	const auto config = highlight(StudioLanguage::Config, QStringLiteral("bind mouse2 \"+zoom; wait; -zoom\"\nvstr a; echo b // note\n"));
	expect(colourOf(config, 0, QStringLiteral("wait")) == kTheme.stringLiteral, QStringLiteral("a command after ';' inside a bind's string stays string-coloured"));
	expect(colourOf(config, 1, QStringLiteral("echo")) == kTheme.keyword, QStringLiteral("a command after ';' is live, not a comment"));
	expect(colourOf(config, 1, QStringLiteral("// note")) == kTheme.comment, QStringLiteral("'//' still comments in a config"));
	expect(colourOf(config, 0, QStringLiteral("bind")) == kTheme.keyword, QStringLiteral("config commands are keywords"));

	const auto menu = highlight(StudioLanguage::Quake3Menu,
		QStringLiteral("#include \"ui/menudef.h\"\n/* a block\n   comment */\nmenuDef {\n\taction { play \"sound/misc/menu1.wav\" ; open main }\n\ttype ITEM_TYPE_BUTTON\n}\n"));
	expect(colourOf(menu, 0, QStringLiteral("#include")) == kTheme.directive, QStringLiteral("#include in a .menu is a directive, not a comment"));
	expect(colourOf(menu, 2, QStringLiteral("comment")) == kTheme.comment, QStringLiteral("a .menu block comment runs across lines"));
	expect(colourOf(menu, 3, QStringLiteral("menuDef")) == kTheme.keyword, QStringLiteral("menuDef is a keyword"));
	expect(colourOf(menu, 4, QStringLiteral("open")) == kTheme.secondaryKeyword, QStringLiteral("a script verb after ';' is live"));
	expect(colourOf(menu, 5, QStringLiteral("ITEM_TYPE_BUTTON")) == kTheme.directive, QStringLiteral("menu constants read as values"));

	const auto arena = highlight(StudioLanguage::InfoBlock, QStringLiteral("{\nmap \"q3dm1\" // first\nlongname \"Arena Gate\"\n}\n"));
	expect(colourOf(arena, 1, QStringLiteral("map")) == kTheme.directive && colourOf(arena, 1, QStringLiteral("// first")) == kTheme.comment,
		QStringLiteral("info block keys read as names and '//' comments"));

	const auto ini = highlight(StudioLanguage::Ini, QStringLiteral("; comment\n[section]\ncolour = #ff8800\n"));
	expect(colourOf(ini, 0, QStringLiteral("comment")) == kTheme.comment && colourOf(ini, 1, QStringLiteral("[section]")) == kTheme.keyword
		&& colourOf(ini, 2, QStringLiteral("colour")) == kTheme.directive && colourOf(ini, 2, QStringLiteral("#ff8800")) != kTheme.comment,
		QStringLiteral("INI comments only start lines; keys and sections are styled"));
}

// A07: one left-to-right scanner, so strings and comments never overlap.
void checkScanner()
{
	const auto quakec = highlight(StudioLanguage::QuakeC, QStringLiteral(
		"string url = \"http://x\"; float y;\n"
		"string mask = \"progs/*.mdl\";\n"
		"float live;\n"
		"void() f = { bprint(\"can't \", s, \"'s\"); };\n"
		"// a */ x; float z; // b /* c\n"
		"float after;\n"
		"vector v = '0 0 1';\n"));
	expect(colourOf(quakec, 0, QStringLiteral("float")) == kTheme.keyword, QStringLiteral("'//' inside a string does not comment out the rest of the line"));
	expect(colourOf(quakec, 2, QStringLiteral("float")) == kTheme.keyword, QStringLiteral("'/*' inside a string does not open a block comment"));
	expect(colourOf(quakec, 3, QStringLiteral(", s,")) != kTheme.number && colourOf(quakec, 3, QStringLiteral("'s")) == kTheme.stringLiteral,
		QStringLiteral("apostrophes inside two QuakeC strings are not a vector literal"));
	expect(colourOf(quakec, 4, QStringLiteral("float")) == kTheme.comment && colourOf(quakec, 5, QStringLiteral("float")) == kTheme.keyword,
		QStringLiteral("'/*' after '//' opens nothing"));
	expect(colourOf(quakec, 6, QStringLiteral("'0 0 1'")) == kTheme.number, QStringLiteral("QuakeC vectors read as numbers"));
}

// A04: C and C++, Python, Meson and Lua.
void checkProgrammingLanguages()
{
	const auto c = highlight(StudioLanguage::Cpp, QStringLiteral(
		"#include <stdio.h>\n"
		"/* game code\n"
		"   int hidden; */\n"
		"const char* s = \"//\"; int x = 'a';\n"
		"#define MAX 10 // limit\n"
		"qboolean ok = qtrue; float f = 1.5f;\n"));
	expect(colourOf(c, 0, QStringLiteral("#include")) == kTheme.directive && colourOf(c, 0, QStringLiteral("<stdio.h>")) == kTheme.stringLiteral,
		QStringLiteral("C includes are directives with string paths"));
	expect(colourOf(c, 2, QStringLiteral("int")) == kTheme.comment, QStringLiteral("C block comments run across lines"));
	expect(colourOf(c, 3, QStringLiteral("int")) == kTheme.keyword && colourOf(c, 3, QStringLiteral("'a'")) == kTheme.stringLiteral,
		QStringLiteral("'//' in a C string is not a comment; 'a' is a character"));
	expect(colourOf(c, 4, QStringLiteral("// limit")) == kTheme.comment, QStringLiteral("a comment after a #define still reads as one"));
	expect(colourOf(c, 5, QStringLiteral("qboolean")) == kTheme.secondaryKeyword && colourOf(c, 5, QStringLiteral("1.5f")) == kTheme.number,
		QStringLiteral("idTech types and suffixed numbers"));

	const auto python = highlight(StudioLanguage::Python, QStringLiteral("def f(x):\n    \"\"\"Doc\n    # not a comment\n    \"\"\"\n    return 'a#b'  # real\n"));
	expect(colourOf(python, 0, QStringLiteral("def")) == kTheme.keyword && colourOf(python, 2, QStringLiteral("#")) == kTheme.stringLiteral
		&& colourOf(python, 4, QStringLiteral("# real")) == kTheme.comment && colourOf(python, 4, QStringLiteral("a#b")) == kTheme.stringLiteral,
		QStringLiteral("Python triple-quoted strings span lines and '#' in a string is not a comment"));

	const auto lua = highlight(StudioLanguage::Lua, QStringLiteral("--[==[ long\ncomment ]] still ]==] local x = [[a\nb]] -- end\nfunction f() end\n"));
	expect(colourOf(lua, 1, QStringLiteral("still")) == kTheme.comment && colourOf(lua, 1, QStringLiteral("local")) == kTheme.keyword
		&& colourOf(lua, 2, QStringLiteral("b]]")) == kTheme.stringLiteral && colourOf(lua, 2, QStringLiteral("-- end")) == kTheme.comment
		&& colourOf(lua, 3, QStringLiteral("function")) == kTheme.keyword,
		QStringLiteral("Lua long comments and strings keep their level across lines"));

	const auto meson = highlight(StudioLanguage::Meson, QStringLiteral("project('x') # name\nfoo = '''a\n# no'''\n"));
	expect(colourOf(meson, 0, QStringLiteral("project")) == kTheme.secondaryKeyword && colourOf(meson, 0, QStringLiteral("# name")) == kTheme.comment
		&& colourOf(meson, 2, QStringLiteral("# no")) == kTheme.stringLiteral,
		QStringLiteral("Meson functions, comments and multi-line strings"));
}

// A06: Doom and ZDoom languages.
void checkDoomLanguages()
{
	const auto acs = highlight(StudioLanguage::Acs, QStringLiteral("#include \"zcommon.acs\"\nscript 1 OPEN { Print(s:\"Hi\", d:x); }\n"));
	expect(colourOf(acs, 0, QStringLiteral("#include")) == kTheme.directive && colourOf(acs, 1, QStringLiteral("script")) == kTheme.keyword
		&& colourOf(acs, 1, QStringLiteral("OPEN")) == kTheme.secondaryKeyword && colourOf(acs, 1, QStringLiteral("s:")) == kTheme.directive
		&& colourOf(acs, 1, QStringLiteral("Print")) == kTheme.directive,
		QStringLiteral("ACS script blocks, case-insensitive script types and print casts"));

	const auto decorate = highlight(StudioLanguage::Decorate, QStringLiteral("actor Imp2 : DoomImp replaces DoomImp\n{\n  +NOGRAVITY -COUNTKILL\n  States\n  {\n  Spawn:\n    TROO AB 10 A_Look\n    Loop\n  }\n}\n"));
	expect(colourOf(decorate, 0, QStringLiteral("actor")) == kTheme.keyword && colourOf(decorate, 2, QStringLiteral("+NOGRAVITY")) == kTheme.directive
		&& colourOf(decorate, 2, QStringLiteral("-COUNTKILL")) == kTheme.directive && colourOf(decorate, 5, QStringLiteral("Spawn")) == kTheme.directive
		&& colourOf(decorate, 6, QStringLiteral("A_Look")) == kTheme.secondaryKeyword && colourOf(decorate, 7, QStringLiteral("Loop")) == kTheme.keyword,
		QStringLiteral("DECORATE flags, state labels and action functions"));

	const auto zscript = highlight(StudioLanguage::ZScript, QStringLiteral("class Foo : Actor\n{\n  Default { +SOLID }\n  override void Tick() { let n = 'Name'; Super.Tick(); }\n}\n"));
	expect(colourOf(zscript, 0, QStringLiteral("class")) == kTheme.keyword && colourOf(zscript, 3, QStringLiteral("override")) == kTheme.keyword
		&& colourOf(zscript, 3, QStringLiteral("'Name'")) == kTheme.stringLiteral,
		QStringLiteral("ZScript keywords and name literals"));

	const auto sndinfo = highlight(StudioLanguage::SndInfo, QStringLiteral("$random misc/pain { pain1 pain2 } ; old comment\nmisc/secret dssecret\n"));
	expect(colourOf(sndinfo, 0, QStringLiteral("$random")) == kTheme.keyword && colourOf(sndinfo, 0, QStringLiteral("; old")) == kTheme.comment
		&& colourOf(sndinfo, 1, QStringLiteral("misc/secret")) == kTheme.identifier,
		QStringLiteral("SNDINFO commands, logical names and Hexen comments"));

	const auto mapinfo = highlight(StudioLanguage::MapInfo, QStringLiteral("map MAP01 \"Entryway\"\n{\n  next = \"MAP02\"\n  sky1 = \"SKY1\"\n}\n"));
	expect(colourOf(mapinfo, 0, QStringLiteral("map")) == kTheme.keyword && colourOf(mapinfo, 2, QStringLiteral("next")) == kTheme.keyword,
		QStringLiteral("MAPINFO keys"));

	const auto animdefs = highlight(StudioLanguage::AnimDefs, QStringLiteral("flat NUKAGE1\n  pic 1 tics 8\n"));
	expect(colourOf(animdefs, 0, QStringLiteral("flat")) == kTheme.keyword && colourOf(animdefs, 1, QStringLiteral("tics")) == kTheme.keyword,
		QStringLiteral("ANIMDEFS keywords"));

	const auto dehacked = highlight(StudioLanguage::Dehacked, QStringLiteral("Patch File for DeHackEd v3.0\n# a comment\nThing 1 (Imp)\nHit points = 60\n[CODEPTR]\n"));
	expect(colourOf(dehacked, 1, QStringLiteral("comment")) == kTheme.comment && colourOf(dehacked, 2, QStringLiteral("Thing")) == kTheme.keyword
		&& colourOf(dehacked, 3, QStringLiteral("Hit points")) == kTheme.directive && colourOf(dehacked, 3, QStringLiteral("60")) == kTheme.number
		&& colourOf(dehacked, 4, QStringLiteral("[CODEPTR]")) == kTheme.keyword,
		QStringLiteral("DeHackEd sections, keys and comment lines"));
}

// A22: QuakeC preprocessor lines, FTEQCC keywords and builtin numbers.
void checkQuakeC()
{
	const auto quakec = highlight(StudioLanguage::QuakeC, QStringLiteral("#pragma noref 1\nenumflags { A, B };\nvoid(entity e) remove = #15;\n$frame stand1 stand2\n"));
	expect(colourOf(quakec, 0, QStringLiteral("#pragma")) == kTheme.directive, QStringLiteral("#pragma is a directive"));
	expect(colourOf(quakec, 1, QStringLiteral("enumflags")) == kTheme.keyword, QStringLiteral("enumflags is a keyword"));
	expect(colourOf(quakec, 2, QStringLiteral("#15")) == kTheme.directive && colourOf(quakec, 2, QStringLiteral("remove")) == kTheme.secondaryKeyword,
		QStringLiteral("builtin numbers and builtins"));
	expect(colourOf(quakec, 3, QStringLiteral("$frame")) == kTheme.directive, QStringLiteral("frame macros"));
}

// A08 and A25: shaders with block comments and stage values; idTech4 files;
// SlopStudio's own JSON; QuakeED and Doom 3 entity definitions.
void checkIdTechFormats()
{
	const auto shader = highlight(StudioLanguage::ShaderScript, QStringLiteral(
		"/* a shader\n   comment */\ntextures/base/wall\n{\n\tsurfaceparm nomarks\n\t{\n\t\tmap $lightmap\n\t\tblendFunc add\n\t\trgbGen identity\n\t}\n}\n"));
	expect(colourOf(shader, 1, QStringLiteral("comment")) == kTheme.comment, QStringLiteral("shader block comments run across lines"));
	expect(colourOf(shader, 2, QStringLiteral("textures/base/wall")) == kTheme.identifier, QStringLiteral("shader names read as paths"));
	expect(colourOf(shader, 4, QStringLiteral("surfaceparm")) == kTheme.keyword && colourOf(shader, 6, QStringLiteral("map")) == kTheme.secondaryKeyword
		&& colourOf(shader, 6, QStringLiteral("$lightmap")) == kTheme.directive,
		QStringLiteral("global and stage keywords from the Materials page's lists"));
	expect(colourOf(shader, 7, QStringLiteral("add")) == kTheme.directive && colourOf(shader, 8, QStringLiteral("identity")) == kTheme.directive,
		QStringLiteral("stage values are coloured"));

	const auto material = highlight(StudioLanguage::Doom3Material, QStringLiteral("textures/base/floor\n{\n\tdiffusemap textures/base/floor_d\n\t{ blend add map _white }\n}\n"));
	expect(colourOf(material, 2, QStringLiteral("diffusemap")) == kTheme.keyword && colourOf(material, 3, QStringLiteral("_white")) == kTheme.directive,
		QStringLiteral("idTech4 material keywords and engine images"));

	const auto gui = highlight(StudioLanguage::Doom3Gui, QStringLiteral("windowDef Desktop\n{\n\trect 0, 0, 640, 480\n\tonAction { set \"cmd\" \"play\"; }\n}\n"));
	expect(colourOf(gui, 0, QStringLiteral("windowDef")) == kTheme.keyword && colourOf(gui, 2, QStringLiteral("rect")) == kTheme.directive
		&& colourOf(gui, 3, QStringLiteral("onAction")) == kTheme.keyword && colourOf(gui, 3, QStringLiteral("set")) == kTheme.secondaryKeyword,
		QStringLiteral("idTech4 GUI windows, events, statements and properties"));

	const auto script = highlight(StudioLanguage::Doom3Script, QStringLiteral("void main() {\n\t$player1.setOrigin('0 0 64');\n\tsys.wait(1);\n}\n"));
	const QTextCharFormat reference = formatAt(*script.document, 1, 1);
	const QTextCharFormat referenceEnd = formatAt(*script.document, 1, 8);
	expect(reference.foreground().color() == kTheme.identifier && referenceEnd == reference && colourOf(script, 2, QStringLiteral("sys")) == kTheme.keyword
		&& colourOf(script, 1, QStringLiteral("'0 0 64'")) == kTheme.number,
		QStringLiteral("idTech4 script entity references are one token; vectors read as numbers"));

	const auto json = highlight(StudioLanguage::Json, QStringLiteral("{ \"name\": \"Project\", \"count\": 3, \"ok\": true }\n"));
	expect(colourOf(json, 0, QStringLiteral("\"name\"")) == kTheme.directive && colourOf(json, 0, QStringLiteral("\"Project\"")) == kTheme.stringLiteral
		&& colourOf(json, 0, QStringLiteral("true")) == kTheme.keyword,
		QStringLiteral("JSON keys and values"));

	const auto defs = highlight(StudioLanguage::EntityDef, QStringLiteral(
		"/*QUAKED info_player_start (1 0 0) (-16 -16 -24) (16 16 32)\nThe player starts here.\n*/\n"
		"/* a Doom 3 comment\n   still a comment */\nentityDef monster_imp {\n\t\"inherit\" \"monster_default\"\n}\n"));
	expect(colourOf(defs, 0, QStringLiteral("/*QUAKED")) == kTheme.keyword && colourOf(defs, 1, QStringLiteral("player")) != kTheme.comment
		&& colourOf(defs, 2, QStringLiteral("*/")) == kTheme.keyword,
		QStringLiteral("a QuakeED entity description is content, not a comment"));
	expect(colourOf(defs, 4, QStringLiteral("still")) == kTheme.comment && colourOf(defs, 5, QStringLiteral("entityDef")) == kTheme.keyword
		&& colourOf(defs, 6, QStringLiteral("\"inherit\"")) == kTheme.directive && colourOf(defs, 6, QStringLiteral("\"monster_default\"")) == kTheme.stringLiteral,
		QStringLiteral("Doom 3 entity definitions have block comments and key/value pairs"));

	const auto map = highlight(StudioLanguage::MapSource, QStringLiteral(
		"// entity 0\n{\n\"classname\" \"worldspawn\"\n( -64 -64 -16 ) ( -64 -63 -16 ) ( -64 -64 -15 ) base/wall 0 0 0 1 1\n( 0 0 0 ) ( 1 0 0 ) ( 0 1 0 ) *lava1 0 0 0 1 1\n}\n"));
	expect(colourOf(map, 2, QStringLiteral("\"classname\"")) == kTheme.directive && colourOf(map, 2, QStringLiteral("\"worldspawn\"")) == kTheme.stringLiteral
		&& colourOf(map, 3, QStringLiteral("-64")) == kTheme.number && colourOf(map, 3, QStringLiteral("base/wall")) == kTheme.identifier
		&& colourOf(map, 4, QStringLiteral("*lava1")) == kTheme.identifier,
		QStringLiteral("map key/value pairs, plane points and texture names"));
}

// A23 and A10: problem marks keyed by line, with no per-character tooltip.
void checkDiagnostics()
{
	QString text;
	for (int line = 1; line <= 5000; ++line) {
		text += QStringLiteral("float value_%1 = %1;\n").arg(line);
	}
	auto fixture = highlight(StudioLanguage::QuakeC, text);
	QVector<StudioDiagnosticMarker> markers;
	for (int line = 1; line <= 1000; ++line) {
		markers.push_back({line * 5, 7, 5, line % 2 ? QStringLiteral("error") : QStringLiteral("warning"), QStringLiteral("Problem %1").arg(line)});
	}
	fixture.highlighter->setDiagnostics(markers);
	const auto underlined = [&fixture](int line, int column) {
		return formatAt(*fixture.document, line - 1, column).underlineStyle() == QTextCharFormat::SpellCheckUnderline;
	};
	const QTextCharFormat marked = formatAt(*fixture.document, 4, 7);
	// Column 7 (1-based), five characters: 0-based 6 to 10.
	expect(underlined(5, 6) && underlined(5, 10) && !underlined(5, 11) && !underlined(5, 5) && !underlined(4, 7),
		QStringLiteral("a mark covers its column span on its own line"));
	expect(marked.underlineColor() == kTheme.errorUnderline && marked.foreground().color() == kTheme.text && marked.toolTip().isEmpty(),
		QStringLiteral("the underline joins the syntax colour and carries no per-character tooltip"));
	expect(formatAt(*fixture.document, 9, 7).underlineColor() == kTheme.warningUnderline, QStringLiteral("warnings take the warning colour"));
	QElapsedTimer clock;
	clock.start();
	fixture.highlighter->rehighlight();
	const qint64 full = clock.elapsed();
	expect(underlined(5000, 7) && full < 20000, QStringLiteral("a full pass with 1,000 marks keeps them (%1 ms)").arg(full));
	fixture.highlighter->clearDiagnostics();
	expect(!underlined(5, 7) && !underlined(5000, 7), QStringLiteral("clearing the problems takes the marks away"));
}

double contrastRatio(const QColor& first, const QColor& second)
{
	const auto luminance = [](const QColor& colour) {
		const auto channel = [](double value) { return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4); };
		return 0.2126 * channel(colour.redF()) + 0.7152 * channel(colour.greenF()) + 0.0722 * channel(colour.blueF());
	};
	const double a = luminance(first);
	const double b = luminance(second);
	return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

// Code IDE round 2 (editor lane): Quake's gold characters in 8-bit text take
// the theme's gold format, which meets contrast in every theme; control
// characters, invisible in fonts, are left room and no ink for the editor's
// box, in any document.
void checkGoldText()
{
	const struct {
		StudioTheme studio;
		bool light;
		bool contrast;
	} themes[] = {
		{StudioTheme::Dark, false, false},
		{StudioTheme::Light, true, false},
		{StudioTheme::HighContrastDark, false, true},
		{StudioTheme::HighContrastLight, true, true},
	};
	for (const auto& entry : themes) {
		const StudioSyntaxTheme theme = studioSyntaxTheme(entry.light, entry.contrast);
		const QColor background = studioThemeTokens(entry.studio, UiDensity::Standard, 100).colors.input;
		const double needed = entry.contrast ? 7.0 : 4.5;
		expect(theme.goldText.isValid() && contrastRatio(theme.goldText, background) >= needed && contrastRatio(theme.goldText, theme.goldBackground) >= needed,
			QStringLiteral("gold text meets %1:1 on the editor (%2) and on its tint (%3) in theme %4")
				.arg(needed).arg(contrastRatio(theme.goldText, background), 0, 'f', 2).arg(contrastRatio(theme.goldText, theme.goldBackground), 0, 'f', 2)
				.arg(static_cast<int>(entry.studio)));
		for (const QColor& other : {theme.text, theme.comment, theme.keyword, theme.secondaryKeyword, theme.stringLiteral, theme.number, theme.directive, theme.identifier}) {
			expect(theme.goldText != other, QStringLiteral("gold text has a colour of its own in theme %1").arg(static_cast<int>(entry.studio)));
		}
		expect(theme.goldBackground != background, QStringLiteral("gold text has a tint in theme %1").arg(static_cast<int>(entry.studio)));
	}

	const QString line = QStringLiteral("centerprint(\"Á\u0085!\"); // é\n");
	Highlighted gold = highlight(StudioLanguage::QuakeC, line);
	expect(!gold.highlighter->eightBitText() && formatAt(*gold.document, 0, 13).foreground().color() == kTheme.stringLiteral,
		QStringLiteral("outside 8-bit text an Á is a letter in its string"));
	expect(formatAt(*gold.document, 0, 14).fontLetterSpacingType() == QFont::PercentageSpacing && formatAt(*gold.document, 0, 14).fontLetterSpacing() == 200.0
			&& formatAt(*gold.document, 0, 14).foreground().color().alpha() == 0,
		QStringLiteral("a C1 character has room for its box and no ink in any document"));
	gold.highlighter->setEightBitText(true);
	gold.highlighter->finishPendingHighlight();
	const QTextCharFormat letter = formatAt(*gold.document, 0, 13);
	expect(gold.highlighter->eightBitText() && letter.foreground().color() == kTheme.goldText && letter.background().color() == kTheme.goldBackground,
		QStringLiteral("in 8-bit text 0xC1 is gold"));
	const QTextCharFormat comment = formatAt(*gold.document, 0, 23);
	expect(comment.foreground().color() == kTheme.goldText && comment.fontItalic(), QStringLiteral("gold in a comment keeps the comment's italics"));
	const QTextCharFormat control = formatAt(*gold.document, 0, 14);
	expect(control.fontLetterSpacingType() == QFont::PercentageSpacing && control.foreground().color().alpha() == 0 && control.background().color() == kTheme.goldBackground,
		QStringLiteral("a C1 character in 8-bit text is a gold control character"));
	expect(formatAt(*gold.document, 0, 15).foreground().color() == kTheme.stringLiteral && formatAt(*gold.document, 0, 12).foreground().color() == kTheme.stringLiteral,
		QStringLiteral("the characters either side keep their string colour"));
	QPlainTextEdit editor;
	editor.setDocument(gold.document.get());
	editor.resize(600, 200);
	editor.show();
	QCoreApplication::processEvents();
	const QTextLayout* layout = gold.document->firstBlock().layout();
	const QTextLine first = layout->lineForTextPosition(14);
	const qreal place = first.cursorToX(15) - first.cursorToX(14);
	const qreal letterWidth = first.cursorToX(14) - first.cursorToX(13);
	expect(first.isValid() && place >= 1.8 * letterWidth && letterWidth > 0,
		QStringLiteral("the C1 character's place is twice a character wide (%1 against %2)").arg(place).arg(letterWidth));
	editor.setDocument(nullptr);
	gold.highlighter->setEightBitText(false);
	gold.highlighter->finishPendingHighlight();
	expect(formatAt(*gold.document, 0, 13).foreground().color() == kTheme.stringLiteral, QStringLiteral("turning 8-bit off takes the gold away again"));
	Highlighted plain = highlight(StudioLanguage::PlainText, QStringLiteral("a\u0001b\tc"));
	expect(formatAt(*plain.document, 0, 1).fontLetterSpacingType() == QFont::PercentageSpacing && formatAt(*plain.document, 0, 3).fontLetterSpacing() != 200.0,
		QStringLiteral("a C0 control character has room for its box; a tab does not"));
}

QString largeMapText(int targetCharacters)
{
	QString text;
	text.reserve(targetCharacters + 256);
	text += QStringLiteral("{\n\"classname\" \"worldspawn\"\n");
	int brush = 0;
	while (text.size() < targetCharacters) {
		text += QStringLiteral("{\n( -64 -64 -16 ) ( -64 -63 -16 ) ( -64 -64 -15 ) base/wall%1 0 0 0 1 1\n"
			"( 64 -64 -16 ) ( 64 -64 -15 ) ( 64 -63 -16 ) base/wall 0 0 0 1 1\n}\n").arg(++brush);
	}
	text += QStringLiteral("}\n");
	return text;
}

// A05 and B7: large documents are highlighted in slices, the lines in view
// first, with the work in the shared tracker; hidden documents wait.
void checkProgressiveHighlighting()
{
	WorkTracker& tracker = studioWorkTracker();
	tracker.clear();
	const QString label = QStringLiteral("Highlighting code");

	// The documents outlive the editor that shows them.
	QTextDocument document;
	document.setDocumentLayout(new QPlainTextDocumentLayout(&document));
	QTextDocument other;
	other.setDocumentLayout(new QPlainTextDocumentLayout(&other));
	QPlainTextEdit editor;
	editor.setLineWrapMode(QPlainTextEdit::NoWrap);
	editor.resize(800, 600);
	auto* highlighter = new StudioSyntaxHighlighter(&document);
	highlighter->setTheme(kTheme);
	editor.setDocument(&document);
	editor.show();
	highlighter->showIn(&editor);
	const QString text = largeMapText(4 * 1024 * 1024);
	{
		const QSignalBlocker blocker(&document);
		document.setPlainText(text);
	}
	expect(document.characterCount() > StudioSyntaxHighlighter::kProgressiveCharacterLimit, QStringLiteral("the fixture is large"));
	QElapsedTimer clock;
	clock.start();
	highlighter->setLanguage(StudioLanguage::MapSource);
	const qint64 opened = clock.elapsed();
	const QTextBlock last = document.lastBlock().previous();
	expect(opened < 1000, QStringLiteral("choosing a language for a 4 MiB map returns at once (%1 ms)").arg(opened));
	expect(hasFormats(document.findBlockByNumber(3)), QStringLiteral("the lines in view are highlighted before the call returns"));
	expect(highlighter->highlightPending() && !hasFormats(last), QStringLiteral("the rest of a large document waits for later slices"));
	expect(tracker.activeLabels().contains(label), QStringLiteral("progressive highlighting shows in the work tracker"));
	// Edits while the pass runs stay cheap and are highlighted.
	QTextCursor top(&document);
	top.movePosition(QTextCursor::Down, QTextCursor::MoveAnchor, 3);
	clock.restart();
	top.insertText(QStringLiteral("// typed while highlighting\n"));
	const qint64 typed = clock.elapsed();
	expect(typed < 500 && formatAt(document, 3, 0).foreground().color() == kTheme.comment,
		QStringLiteral("an edit during the pass is highlighted without holding the keystroke (%1 ms)").arg(typed));
	expect(waitFor([&]() { return !highlighter->highlightPending(); }), QStringLiteral("the pass finishes"));
	expect(hasFormats(document.lastBlock().previous()), QStringLiteral("the last line is highlighted once the pass is done"));
	expect(formatAt(document, document.blockCount() - 4, 0).foreground().color() == kTheme.identifier,
		QStringLiteral("the last brush's plane bracket is styled"));
	expect(!tracker.activeLabels().contains(label), QStringLiteral("finished highlighting leaves the work tracker"));

	// Visible lines first: scrolled to the middle, a theme change colours what
	// is in view before the call returns, and the end of the file later.
	const int middle = document.blockCount() / 2;
	editor.verticalScrollBar()->setValue(middle);
	QCoreApplication::processEvents();
	const int inView = editor.cursorForPosition(QPoint(4, 4)).blockNumber();
	StudioSyntaxTheme light = studioSyntaxTheme(true, false);
	highlighter->setTheme(light);
	const QTextBlock end = document.lastBlock().previous();
	const QColor endColour = formatAt(document, end.blockNumber(), 0).foreground().color();
	expect(formatAt(document, inView + 1, 0).foreground().color() == light.identifier,
		QStringLiteral("a theme change re-colours the visible lines at once (line %1)").arg(inView + 1));
	expect(highlighter->highlightPending() && endColour == kTheme.identifier, QStringLiteral("lines out of view follow in later slices"));
	highlighter->finishPendingHighlight();
	expect(formatAt(document, end.blockNumber(), 0).foreground().color() == light.identifier && !tracker.activeLabels().contains(label),
		QStringLiteral("finishing the pending highlight completes it"));

	// A hidden document waits for showIn().
	other.setPlainText(QStringLiteral("float hidden;\n"));
	auto* otherHighlighter = new StudioSyntaxHighlighter(&other);
	otherHighlighter->setTheme(kTheme);
	otherHighlighter->setLanguage(StudioLanguage::QuakeC);
	QCoreApplication::processEvents();
	otherHighlighter->showIn(&editor); // the editor shows `document`, so `other` is hidden
	otherHighlighter->setTheme(light);
	expect(formatAt(other, 0, 0).foreground().color() == kTheme.keyword, QStringLiteral("a hidden document is not highlighted again yet"));
	editor.setDocument(&other);
	otherHighlighter->showIn(&editor);
	expect(formatAt(other, 0, 0).foreground().color() == light.keyword, QStringLiteral("showing the document catches up"));
	editor.setDocument(&document);
	highlighter->showIn(&editor);

	// Opening a block comment at the top of a large file does not highlight
	// the rest of it in the keystroke; the slices carry it on, and closing it
	// brings the file back.
	QString code;
	while (code.size() < 2 * 1024 * 1024) {
		code += QStringLiteral("float counter = 1; // a line of QuakeC filler\n");
	}
	QTextDocument big;
	big.setDocumentLayout(new QPlainTextDocumentLayout(&big));
	{
		const QSignalBlocker blocker(&big);
		big.setPlainText(code);
	}
	auto* bigHighlighter = new StudioSyntaxHighlighter(&big);
	bigHighlighter->setTheme(kTheme);
	bigHighlighter->setLanguage(StudioLanguage::QuakeC);
	bigHighlighter->finishPendingHighlight();
	const int lastLine = big.blockCount() - 2;
	expect(formatAt(big, lastLine, 0).foreground().color() == kTheme.keyword, QStringLiteral("the large QuakeC file is highlighted"));
	QTextCursor opening(&big);
	clock.restart();
	opening.insertText(QStringLiteral("/*"));
	const qint64 opened2 = clock.elapsed();
	expect(opened2 < 500, QStringLiteral("typing '/*' at the top returns at once (%1 ms), leaving the rest to slices").arg(opened2));
	expect(waitFor([&]() { return !bigHighlighter->highlightPending(); }) && formatAt(big, lastLine, 0).foreground().color() == kTheme.comment,
		QStringLiteral("the opened comment reaches the end of the file in slices"));
	opening.deletePreviousChar();
	opening.deletePreviousChar();
	expect(waitFor([&]() { return !bigHighlighter->highlightPending(); }) && formatAt(big, lastLine, 0).foreground().color() == kTheme.keyword,
		QStringLiteral("closing the comment again restores the file"));

	// QSyntaxHighlighter's own queued pass over a large document attached at
	// construction does not hold the window either.
	QTextDocument attached;
	attached.setDocumentLayout(new QPlainTextDocumentLayout(&attached));
	attached.setPlainText(code);
	clock.restart();
	auto* attachedHighlighter = new StudioSyntaxHighlighter(&attached);
	QCoreApplication::processEvents();
	const qint64 attachedMs = clock.elapsed();
	expect(attachedMs < 1500, QStringLiteral("attaching to a large document returns at once (%1 ms)").arg(attachedMs));
	attachedHighlighter->finishPendingHighlight();
	expect(hasFormats(attached.lastBlock().previous()), QStringLiteral("the attached document is highlighted in the end"));
	tracker.clear();
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	checkLanguageTable();
	checkCommentTokens();
	checkScanner();
	checkProgrammingLanguages();
	checkDoomLanguages();
	checkQuakeC();
	checkIdTechFormats();
	checkDiagnostics();
	checkGoldText();
	checkProgressiveHighlighting();
	if (g_ok) {
		std::cout << "syntax-highlight-smoke passed\n";
	}
	return g_ok ? 0 : 1;
}
