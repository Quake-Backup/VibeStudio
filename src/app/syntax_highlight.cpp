#include "app/syntax_highlight.h"

#include "app/studio_progress.h"
#include "core/code_files.h"
#include "core/material_script.h"

#include <QCoreApplication>
#include <QPlainTextEdit>
#include <QStringView>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTimer>

#include <algorithm>
#include <limits>

namespace slopstudio {

namespace {

// Line states carried from one block to the next. The low four bits say what
// is still open at the end of a line; a Lua long bracket keeps its level of
// "=" signs above them.
constexpr int kStateNormal = 0;
constexpr int kStateBlockComment = 1;
// Inside a QuakeED "/*QUAKED ... */" entity description: content, not comment.
constexpr int kStateQuaked = 2;
constexpr int kStateTripleDouble = 3;
constexpr int kStateTripleSingle = 4;
constexpr int kStateLongString = 5;
constexpr int kStateLongComment = 6;

constexpr int stateKind(int state)
{
	return state & 0xF;
}

constexpr int stateLevel(int state)
{
	return state >> 4;
}

constexpr int longState(int kind, int level)
{
	return kind | (std::min(level, 255) << 4);
}

// One slice of progressive highlighting, and the most an edit's own pass may
// take in a large document before the rest is left to the slices.
constexpr qint64 kSliceBudgetNs = 8'000'000;
// The visible lines highlighted ahead of a pass, at most.
constexpr int kVisibleBlockLimit = 400;
// Progress reaches the work tracker this often, not every slice.
constexpr qint64 kProgressIntervalMs = 100;

constexpr StudioLanguage kLanguages[] = {
	StudioLanguage::PlainText, StudioLanguage::Config, StudioLanguage::ShaderScript, StudioLanguage::QuakeC,
	StudioLanguage::MapSource, StudioLanguage::EntityDef, StudioLanguage::Ini, StudioLanguage::Json,
	StudioLanguage::Cpp, StudioLanguage::Python, StudioLanguage::Meson, StudioLanguage::Lua,
	StudioLanguage::Quake3Menu, StudioLanguage::InfoBlock, StudioLanguage::Acs, StudioLanguage::Decorate,
	StudioLanguage::ZScript, StudioLanguage::MapInfo, StudioLanguage::SndInfo, StudioLanguage::AnimDefs,
	StudioLanguage::Dehacked, StudioLanguage::ZDoomLump, StudioLanguage::Doom3Material, StudioLanguage::Doom3Gui,
	StudioLanguage::Doom3Script, StudioLanguage::Doom3Decl,
};

QStringList words(const char* list)
{
	return QString::fromLatin1(list).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

bool matchesAt(const QString& text, int at, const QString& token)
{
	return !token.isEmpty() && at >= 0 && at + token.size() <= text.size()
		&& QStringView(text).sliced(at, token.size()) == QStringView(token);
}

bool isWordCharacter(QChar c)
{
	return c.isLetterOrNumber() || c == QLatin1Char('_');
}

bool isHexDigit(QChar c)
{
	return c.isDigit() || (c >= QLatin1Char('a') && c <= QLatin1Char('f')) || (c >= QLatin1Char('A') && c <= QLatin1Char('F'));
}

// "[[" or "[==[" at `at`: the number of "=" signs, or -1.
int longBracketLevel(const QString& text, int at)
{
	if (at >= text.size() || text.at(at) != QLatin1Char('[')) {
		return -1;
	}
	int index = at + 1;
	while (index < text.size() && text.at(index) == QLatin1Char('=')) {
		++index;
	}
	return index < text.size() && text.at(index) == QLatin1Char('[') ? index - at - 1 : -1;
}

// Where a long bracket of `level` closes ("]]", "]==]"), one past its end, or -1.
int longBracketClose(const QString& text, int from, int level)
{
	const QString closing = QLatin1Char(']') + QString(level, QLatin1Char('=')) + QLatin1Char(']');
	const int index = static_cast<int>(text.indexOf(closing, from));
	return index < 0 ? -1 : index + static_cast<int>(closing.size());
}

// One past a closing """ or ''' at or after `from`, or -1.
int tripleQuoteClose(const QString& text, int from, QChar quote, bool escapes)
{
	const int length = static_cast<int>(text.size());
	for (int index = from; index < length; ++index) {
		const QChar c = text.at(index);
		if (escapes && c == QLatin1Char('\\')) {
			++index;
		} else if (c == quote && index + 2 < length && text.at(index + 1) == quote && text.at(index + 2) == quote) {
			return index + 3;
		}
	}
	return -1;
}

// "/*QUAKED" (spaces allowed after the "/*"): one past "QUAKED", or -1.
int quakedOpening(const QString& text, int from)
{
	int index = from;
	while (index < text.size() && text.at(index) == QLatin1Char(' ')) {
		++index;
	}
	static const QString quaked = QStringLiteral("QUAKED");
	if (index + quaked.size() <= text.size() && QStringView(text).sliced(index, quaked.size()).compare(quaked, Qt::CaseInsensitive) == 0) {
		return index + static_cast<int>(quaked.size());
	}
	return -1;
}

QTextCharFormat makeFormat(const QColor& color, bool bold = false, bool italic = false)
{
	QTextCharFormat format;
	if (color.isValid()) {
		format.setForeground(color);
	}
	if (bold) {
		format.setFontWeight(QFont::Bold);
	}
	if (italic) {
		format.setFontItalic(true);
	}
	return format;
}

bool themesEqual(const StudioSyntaxTheme& lhs, const StudioSyntaxTheme& rhs)
{
	return lhs.text == rhs.text
		&& lhs.comment == rhs.comment
		&& lhs.keyword == rhs.keyword
		&& lhs.secondaryKeyword == rhs.secondaryKeyword
		&& lhs.stringLiteral == rhs.stringLiteral
		&& lhs.number == rhs.number
		&& lhs.directive == rhs.directive
		&& lhs.identifier == rhs.identifier
		&& lhs.errorUnderline == rhs.errorUnderline
		&& lhs.warningUnderline == rhs.warningUnderline
		&& lhs.currentLine == rhs.currentLine
		&& lhs.goldText == rhs.goldText
		&& lhs.goldBackground == rhs.goldBackground
		&& lhs.highContrast == rhs.highContrast;
}

bool markersEqual(const StudioDiagnosticMarker& lhs, const StudioDiagnosticMarker& rhs)
{
	return lhs.line == rhs.line
		&& lhs.column == rhs.column
		&& lhs.length == rhs.length
		&& lhs.severity == rhs.severity
		&& lhs.message == rhs.message;
}

bool diagnosticsEqual(const QVector<StudioDiagnosticMarker>& lhs, const QVector<StudioDiagnosticMarker>& rhs)
{
	if (lhs.size() != rhs.size()) {
		return false;
	}
	for (int index = 0; index < lhs.size(); ++index) {
		if (!markersEqual(lhs.at(index), rhs.at(index))) {
			return false;
		}
	}
	return true;
}

const char* languageIdOf(StudioLanguage language)
{
	switch (language) {
	case StudioLanguage::PlainText: return "plain-text";
	case StudioLanguage::Config: return "config";
	case StudioLanguage::ShaderScript: return "shader";
	case StudioLanguage::QuakeC: return "quakec";
	case StudioLanguage::MapSource: return "map-source";
	case StudioLanguage::EntityDef: return "entity-def";
	case StudioLanguage::Ini: return "ini";
	case StudioLanguage::Json: return "json";
	case StudioLanguage::Cpp: return "cpp";
	case StudioLanguage::Python: return "python";
	case StudioLanguage::Meson: return "meson";
	case StudioLanguage::Lua: return "lua";
	case StudioLanguage::Quake3Menu: return "q3-menu";
	case StudioLanguage::InfoBlock: return "info-block";
	case StudioLanguage::Acs: return "acs";
	case StudioLanguage::Decorate: return "decorate";
	case StudioLanguage::ZScript: return "zscript";
	case StudioLanguage::MapInfo: return "mapinfo";
	case StudioLanguage::SndInfo: return "sndinfo";
	case StudioLanguage::AnimDefs: return "animdefs";
	case StudioLanguage::Dehacked: return "dehacked";
	case StudioLanguage::ZDoomLump: return "zdoom-lump";
	case StudioLanguage::Doom3Material: return "doom3-material";
	case StudioLanguage::Doom3Gui: return "doom3-gui";
	case StudioLanguage::Doom3Script: return "doom3-script";
	case StudioLanguage::Doom3Decl: return "doom3-decl";
	}
	return "plain-text";
}

QString languageDisplayName(StudioLanguage language)
{
	switch (language) {
	case StudioLanguage::PlainText: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Plain Text");
	case StudioLanguage::Config: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Console Config");
	case StudioLanguage::ShaderScript: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "idTech3 Shader");
	case StudioLanguage::QuakeC: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "QuakeC");
	case StudioLanguage::MapSource: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Map Source");
	case StudioLanguage::EntityDef: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Entity Definitions");
	case StudioLanguage::Ini: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "INI Settings");
	case StudioLanguage::Json: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "JSON");
	case StudioLanguage::Cpp: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "C and C++");
	case StudioLanguage::Python: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Python");
	case StudioLanguage::Meson: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Meson");
	case StudioLanguage::Lua: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Lua");
	case StudioLanguage::Quake3Menu: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Quake III Menu Script");
	case StudioLanguage::InfoBlock: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Quake III Arena and Bot Info");
	case StudioLanguage::Acs: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "ACS");
	case StudioLanguage::Decorate: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "DECORATE");
	case StudioLanguage::ZScript: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "ZScript");
	case StudioLanguage::MapInfo: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "MAPINFO");
	case StudioLanguage::SndInfo: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "SNDINFO");
	case StudioLanguage::AnimDefs: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "ANIMDEFS");
	case StudioLanguage::Dehacked: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "DeHackEd Patch");
	case StudioLanguage::ZDoomLump: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "ZDoom Text Lump");
	case StudioLanguage::Doom3Material: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "idTech4 Material");
	case StudioLanguage::Doom3Gui: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "idTech4 GUI");
	case StudioLanguage::Doom3Script: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "idTech4 Script");
	case StudioLanguage::Doom3Decl: return QCoreApplication::translate("SlopStudioSyntaxHighlight", "idTech4 Declarations");
	}
	return QCoreApplication::translate("SlopStudioSyntaxHighlight", "Plain Text");
}

void cLikeComments(StudioLanguageDescriptor& descriptor)
{
	descriptor.lineCommentTokens = {QStringLiteral("//")};
	descriptor.blockCommentStart = QStringLiteral("/*");
	descriptor.blockCommentEnd = QStringLiteral("*/");
}

// Everything but the display name, which follows the interface language.
StudioLanguageDescriptor makeDescriptor(StudioLanguage language)
{
	StudioLanguageDescriptor d;
	d.language = language;
	d.id = QString::fromLatin1(languageIdOf(language));
	d.extensions = codeFileLanguagePatterns(d.id);
	switch (language) {
	case StudioLanguage::PlainText:
		d.doubleQuoteStrings = false;
		break;
	case StudioLanguage::Config:
		// Quake/Quake II/Quake III console scripts, after the id Tech console
		// documentation. ";" separates commands ("bind x "+a; wait""), so only
		// "//" starts a comment.
		d.lineCommentTokens = {QStringLiteral("//")};
		d.keywords = words("bind unbind unbindall bindlist set seta sets setu reset toggle cvar_restart cvarlist cmdlist "
			"alias exec echo wait vstr map devmap spmap spdevmap connect reconnect disconnect quit kill say say_team "
			"writeconfig condump record stop demo timedemo vid_restart snd_restart in_restart give god noclip notarget");
		// Cvar namespaces, read as whole cvars ("cg_fov").
		d.secondaryPrefixes = words("cg_ r_ cl_ sv_ com_ g_ ui_ snd_ s_ in_ net_ m_ fs_ vid_ gl_ scr_ con_ bot_ sys_ joy_ cm_");
		d.stringEscapes = false;
		break;
	case StudioLanguage::ShaderScript:
		// idTech3 shader scripts: the Quake III Arena Shader Manual (id
		// Software, 1999) and the q3map2 shader reference
		// (https://q3map2.robotrenegade.com/docs/shader_manual/). Quake III's
		// COM_ParseExt skips "/* */" as well as "//". The keyword lists are
		// the Materials page's (core/material_script).
		cLikeComments(d);
		d.keywords = materialGlobalKeywords(MaterialEngine::Quake3);
		d.keywordPrefixes = words("q3map_ qer_");
		d.secondaryKeywords = materialStageKeywords(MaterialEngine::Quake3);
		d.constants = words("add filter blend sin square triangle sawtooth inversesawtooth noise identity identitylighting "
			"vertex exactvertex oneminusvertex lightingdiffuse lightingspecular wave const entity oneminusentity portal "
			"environment base lightmap scroll scale rotate stretch transform turb none twosided back front disable "
			"gt0 lt128 ge128 equal lequal");
		d.constantPrefixes = words("GL_");
		d.stringEscapes = false;
		d.pathWords = true;
		break;
	case StudioLanguage::QuakeC:
		// QuakeC after the Quake-C Manual and the qcc/FTEQCC references:
		// '0 0 0' vector literals, #123 builtin numbers, preprocessor lines.
		cLikeComments(d);
		d.keywords = words("void float vector string entity if else while do for local return break continue switch case "
			"default nosave var const static nonstatic noref shared typedef enum enumflags struct union class goto int "
			"inline optional __variant __state __builtin thinktime until loop __accumulate __inline __weak __wrap __used __unused");
		d.secondaryKeywords = words("self other world time frametime setmodel setorigin setsize sound spawn remove makevectors "
			"traceline precache_model precache_sound precache_file bprint sprint centerprint cvar cvar_set dprint vlen "
			"vectoyaw vectoangles normalize random droptofloor walkmove movetogoal findradius find nextent objerror error "
			"eprint stuffcmd localcmd lightstyle ambientsound aim checkclient checkbottom particle ftos vtos etos stof "
			"rint floor ceil fabs pointcontents changeyaw multicast makestatic setspawnparms changelevel WriteByte "
			"WriteChar WriteShort WriteLong WriteCoord WriteAngle WriteString WriteEntity traceon traceoff coredump");
		d.caseSensitiveKeywords = true;
		d.singleQuote = StudioSingleQuote::Vector;
		d.preprocessor = true;
		break;
	case StudioLanguage::MapSource:
		// The Quake .map text format (Quake Standards Group specification) and
		// the Radiant brushDef/patchDef extensions; q3map2 .ent entity lists.
		d.lineCommentTokens = {QStringLiteral("//")};
		d.keywords = words("brushDef brushDef3 patchDef2 patchDef3 patchDefWS terrainDef");
		d.secondaryKeywords = words("classname origin target targetname angle angles spawnflags model message");
		d.stringEscapes = false;
		d.pathWords = true;
		d.keyValuePairs = true;
		break;
	case StudioLanguage::EntityDef:
		// QuakeED "/*QUAKED" blocks (content, not comments), Valve forge game
		// data (.fgd), and Doom 3 entityDef declarations, whose "/* */" are
		// real comments.
		cLikeComments(d);
		d.keywords = words("QUAKED @baseclass @PointClass @SolidClass @NPCClass @MoveClass @FilterClass @KeyFrameClass "
			"@OverrideClass @include @mapsize @MaterialExclusion entityDef inherit mapDef");
		d.secondaryKeywords = words("base color size iconsprite studio sprite model flags choices string integer float "
			"target_source target_destination color255 spawnflags angle readonly");
		d.stringEscapes = false;
		d.keyValuePairs = true;
		break;
	case StudioLanguage::Ini:
		d.lineCommentTokens = {QStringLiteral(";"), QStringLiteral("#")};
		d.lineCommentsAtLineStart = true;
		d.secondaryKeywords = words("true false yes no on off enabled disabled");
		d.stringEscapes = false;
		break;
	case StudioLanguage::Json:
		d.keywords = words("true false null");
		d.caseSensitiveKeywords = true;
		break;
	case StudioLanguage::Cpp:
		// C and C++: the Quake II/III game, cgame and ui modules and the tools.
		cLikeComments(d);
		d.keywords = words("auto break case char const continue default do double else enum extern float for goto if inline "
			"int long register restrict return short signed sizeof static struct switch typedef union unsigned void volatile "
			"while _Bool _Complex alignas alignof asm bool catch class concept consteval constexpr constinit const_cast "
			"co_await co_return co_yield decltype delete dynamic_cast explicit export false final friend mutable namespace new "
			"noexcept nullptr operator override private protected public reinterpret_cast requires static_assert static_cast "
			"template this thread_local throw true try typeid typename using virtual wchar_t char8_t char16_t char32_t");
		d.secondaryKeywords = words("NULL qboolean qtrue qfalse vec_t vec2_t vec3_t vec4_t byte size_t ptrdiff_t int8_t int16_t "
			"int32_t int64_t uint8_t uint16_t uint32_t uint64_t intptr_t uintptr_t FILE std");
		d.caseSensitiveKeywords = true;
		d.singleQuote = StudioSingleQuote::Character;
		d.preprocessor = true;
		break;
	case StudioLanguage::Python:
		d.lineCommentTokens = {QStringLiteral("#")};
		d.keywords = words("False None True and as assert async await break class continue def del elif else except finally "
			"for from global if import in is lambda nonlocal not or pass raise return try while with yield match case");
		d.secondaryKeywords = words("self cls print len range str int float list dict set tuple bool bytes open isinstance "
			"super object type enumerate zip map filter sorted min max sum abs any all repr hasattr getattr setattr "
			"Exception ValueError TypeError KeyError RuntimeError OSError");
		d.caseSensitiveKeywords = true;
		d.singleQuote = StudioSingleQuote::String;
		d.tripleQuotedStrings = true;
		break;
	case StudioLanguage::Meson:
		d.lineCommentTokens = {QStringLiteral("#")};
		d.keywords = words("if elif else endif foreach endforeach and or not in true false continue break");
		d.secondaryKeywords = words("project executable library static_library shared_library both_libraries dependency "
			"declare_dependency find_program custom_target run_target configure_file files include_directories "
			"install_headers install_data install_subdir subdir subdir_done test benchmark run_command message warning "
			"error import get_option set_variable get_variable join_paths summary meson build_machine host_machine "
			"target_machine environment add_project_arguments add_global_arguments generator vcs_tag");
		d.caseSensitiveKeywords = true;
		d.doubleQuoteStrings = false;
		d.singleQuote = StudioSingleQuote::String;
		d.tripleQuotedStrings = true;
		break;
	case StudioLanguage::Lua:
		d.lineCommentTokens = {QStringLiteral("--")};
		d.blockCommentStart = QStringLiteral("--[[");
		d.blockCommentEnd = QStringLiteral("]]");
		d.keywords = words("and break do else elseif end false for function goto if in local nil not or repeat return then "
			"true until while");
		d.secondaryKeywords = words("self print pairs ipairs type tostring tonumber require setmetatable getmetatable table "
			"string math os io error assert pcall xpcall select next rawget rawset unpack coroutine");
		d.caseSensitiveKeywords = true;
		d.singleQuote = StudioSingleQuote::String;
		d.longBrackets = true;
		break;
	case StudioLanguage::Quake3Menu:
		// Quake III .menu files go through botlib's C-like precompiler:
		// "#include", "#define", "//" and "/* */"; ";" separates script verbs.
		cLikeComments(d);
		d.keywords = words("menuDef itemDef assetGlobalDef windowDef loadMenu onOpen onClose onEsc mouseEnter mouseExit "
			"mouseEnterText mouseExitText action leaveFocus");
		d.secondaryKeywords = words("open close play playlooped show hide setcolor setitemcolor setbackground setteamcolor "
			"fadein fadeout transition orbit exec uiScript setcvar conditionalopen setfocus setplayermodel setplayerhead");
		d.constantPrefixes = words("ITEM_TYPE_ WINDOW_STYLE_ ITEM_ALIGN_ ITEM_TEXTSTYLE_ WINDOW_BORDER_ FEEDER_ CG_ UI_");
		d.preprocessor = true;
		break;
	case StudioLanguage::InfoBlock:
		// .arena and .bot files: "{ key "value" }" blocks read by COM_Parse,
		// which skips "//" and "/* */".
		cLikeComments(d);
		d.stringEscapes = false;
		d.pathWords = true;
		break;
	case StudioLanguage::Acs:
		// ZDoom ACS (https://zdoom.org/wiki/ACS).
		cLikeComments(d);
		d.keywords = words("script function int str bool void world global special const static if else do while until for "
			"switch case default break continue return restart suspend terminate delay random true false fixed");
		d.secondaryKeywords = words("open enter respawn death lightning unloading disconnect kill reopen event net clientside");
		d.constants = words("print printbold hudmessage hudmessagebold log acs_execute acs_executealways acs_namedexecute "
			"acs_terminate acs_suspend tagwait polywait scriptwait setfont thingcount activatorsound ambientsound "
			"localambientsound sectorsound thingsound soundsequence timer gametype gameskill playernumber activatortid "
			"setactorproperty getactorproperty spawnspot spawn giveinventory takeinventory checkinventory setmusic "
			"localsetmusic fadeto cancelfade setlinetexture setlinespecial setlineblocking");
		d.preprocessor = true;
		break;
	case StudioLanguage::Decorate:
		// ZDoom DECORATE (https://zdoom.org/wiki/DECORATE): "+FLAG"/"-FLAG",
		// A_ action functions and "Spawn:" state labels.
		cLikeComments(d);
		d.keywords = words("actor replaces native states goto stop loop wait fail const enum var action damagetype bright "
			"fast slow nodelay canraise offset light monster projectile clearflags skip_super super");
		d.secondaryPrefixes = words("A_");
		d.preprocessor = true;
		break;
	case StudioLanguage::ZScript:
		// GZDoom ZScript (https://zdoom.org/wiki/ZScript); 'Name' literals.
		cLikeComments(d);
		d.keywords = words("class struct extend replaces default states native virtual override action const enum static "
			"private protected final abstract play ui clearscope version readonly in out return if else for while do until "
			"switch case break continue let int uint int8 int16 uint8 uint16 float double bool string name sound color "
			"vector2 vector3 void array map self super null true false goto stop loop wait fail mixin property flagdef "
			"sealed internal transient meta deprecated latent foreach");
		d.secondaryPrefixes = words("A_");
		d.singleQuote = StudioSingleQuote::String;
		d.preprocessor = true;
		break;
	case StudioLanguage::MapInfo:
		// (Z)MAPINFO (https://zdoom.org/wiki/MAPINFO). Hexen-style lumps use
		// ";" comments, which ZDoom's scanner still accepts.
		cLikeComments(d);
		d.lineCommentTokens << QStringLiteral(";");
		d.keywords = words("map defaultmap adddefaultmap gamedefaults gameinfo cluster episode clearepisodes skill clearskills "
			"include intermission automap automap_overlay doomednums spawnnums damagetype lookup next secretnext sky1 sky2 "
			"music levelnum titlepatch par cdtrack lightning nojump nocrouch allowjump allowcrouch fallingdamage "
			"nointermission enterpic exitpic intermusic levelname label endgame endpic");
		break;
	case StudioLanguage::SndInfo:
		// SNDINFO (https://zdoom.org/wiki/SNDINFO): "$" commands.
		cLikeComments(d);
		d.lineCommentTokens << QStringLiteral(";");
		d.keywords = words("$random $alias $limit $volume $pitchshift $pitchshiftrange $ambient $playersound $playersounddup "
			"$playeralias $singular $rolloff $attenuation $musicvolume $registered $archivepath $map $mididevice $edfoverride "
			"$ifdoom $ifheretic $ifhexen $ifstrife $endif");
		d.pathWords = true;
		break;
	case StudioLanguage::AnimDefs:
		// ANIMDEFS (https://zdoom.org/wiki/ANIMDEFS).
		cLikeComments(d);
		d.lineCommentTokens << QStringLiteral(";");
		d.keywords = words("flat texture pic tics rand range warp warp2 switch on off sound cameratexture animateddoor "
			"allowdecals oscillate optional opensound closesound fit worldpanning random");
		break;
	case StudioLanguage::Dehacked:
		// DeHackEd patches and Boom's BEX extensions: "#" comment lines,
		// "Thing 1 (Imp)" sections, "Key = value" lines, "[CODEPTR]".
		d.lineCommentTokens = {QStringLiteral("#")};
		d.lineCommentsAtLineStart = true;
		d.keywords = words("Thing Frame Sound Ammo Weapon Pointer Cheat Misc Text Patch File Include Sprite");
		d.doubleQuoteStrings = false;
		d.stringEscapes = false;
		break;
	case StudioLanguage::ZDoomLump:
		// GLDEFS, MENUDEF, SBARINFO, TEXTURES and the other ZDoom text lumps
		// share one scanner: "//", "/* */", strings and "#include".
		cLikeComments(d);
		d.preprocessor = true;
		break;
	case StudioLanguage::Doom3Material:
		// idTech4 materials (idLexer syntax); keyword lists from the
		// Materials page's core/material_script.
		cLikeComments(d);
		d.keywords = materialGlobalKeywords(MaterialEngine::Doom3) + words("table material guide");
		d.secondaryKeywords = materialStageKeywords(MaterialEngine::Doom3);
		d.constants = words("add filter blend modulate none diffusemap bumpmap specularmap normal reflect skybox wobblesky "
			"clamp zeroclamp alphazeroclamp nearest linear highquality forcehighquality nopicmip time sound "
			"parm0 parm1 parm2 parm3 parm4 parm5 parm6 parm7 parm8 parm9 parm10 parm11 "
			"global0 global1 global2 global3 global4 global5 global6 global7");
		d.constantPrefixes = words("gl_ _");
		d.preprocessor = true;
		d.pathWords = true;
		break;
	case StudioLanguage::Doom3Gui:
		// idTech4 GUI scripts: window kinds, event blocks and statements.
		cLikeComments(d);
		d.keywords = words("windowDef editDef choiceDef listDef sliderDef renderDef markerDef bindDef fieldDef htmlDef "
			"onAction onActionRelease onTime onNamedEvent onEnter onExit onEsc onMouseEnter onMouseExit onActivate "
			"onDeactivate onTrigger onFrame definefloat definevec4 float");
		d.secondaryKeywords = words("set transition if else resetTime showCursor localSound runScript evalRegs resetCinematics");
		d.constants = words("rect visible text font matcolor forecolor backcolor background bordercolor bordersize textscale "
			"textalign textalignx textaligny noevents notime nocursor nowrap menugui modal shear rotate comment cvar choices "
			"values listName hovercolor focuscolor");
		d.preprocessor = true;
		break;
	case StudioLanguage::Doom3Script:
		// idTech4 game and map scripts (Doom 3, Quake 4, Prey): '1 0 0'
		// vectors and $name entity references.
		cLikeComments(d);
		d.keywords = words("void float vector entity string boolean object namespace scriptEvent thread return if else while "
			"for do break continue true false NULL sys");
		d.caseSensitiveKeywords = true;
		d.singleQuote = StudioSingleQuote::Vector;
		d.preprocessor = true;
		break;
	case StudioLanguage::Doom3Decl:
		// Other idTech4 declarations: sound shaders, particles, articulated
		// figures, effects, PDAs, string tables.
		cLikeComments(d);
		d.keywords = words("table material skin sound entityDef mapDef model fx particle articulatedFigure pda email video "
			"audio guide");
		d.secondaryKeywords = words("stage settings body constraint minDistance maxDistance volume shakes looping no_dups "
			"no_occlusion private global unclamped omnidirectional leadinVolume count cycles bunching distribution "
			"direction orientation speed size aspect rotation angle randomDistribution boundsExpansion fadeIn fadeOut "
			"fadeIndex color fadeColor offset gravity depthHack delay duration restart decal light shake attachlight "
			"attachentity launch trackorigin name");
		d.preprocessor = true;
		d.pathWords = true;
		d.keyValuePairs = true;
		break;
	}
	return d;
}

// Built once: keyword lists, ids and file patterns do not change at runtime.
const QVector<StudioLanguageDescriptor>& cachedDescriptors()
{
	static const QVector<StudioLanguageDescriptor> descriptors = []() {
		QVector<StudioLanguageDescriptor> values;
		for (const StudioLanguage language : kLanguages) {
			values << makeDescriptor(language);
		}
		return values;
	}();
	return descriptors;
}

const QHash<QString, StudioLanguage>& languagesById()
{
	static const QHash<QString, StudioLanguage> values = []() {
		QHash<QString, StudioLanguage> map;
		for (const StudioLanguage language : kLanguages) {
			map.insert(QString::fromLatin1(languageIdOf(language)), language);
		}
		// Forgiving aliases for stored settings and CLI arguments.
		const auto alias = [&map](const char* names, StudioLanguage language) {
			for (const QString& name : words(names)) {
				map.insert(name, language);
			}
		};
		alias("text plaintext plain txt", StudioLanguage::PlainText);
		alias("cfg console", StudioLanguage::Config);
		alias("shader-script material q3shader", StudioLanguage::ShaderScript);
		alias("quake-c qc qh", StudioLanguage::QuakeC);
		alias("map mapsource", StudioLanguage::MapSource);
		alias("def fgd entitydef", StudioLanguage::EntityDef);
		alias("c c++ cxx cc h hpp", StudioLanguage::Cpp);
		alias("py", StudioLanguage::Python);
		alias("menu q3menu q3ui", StudioLanguage::Quake3Menu);
		alias("arena bot infoblock", StudioLanguage::InfoBlock);
		alias("dec", StudioLanguage::Decorate);
		alias("zs zsc", StudioLanguage::ZScript);
		alias("zmapinfo umapinfo emapinfo", StudioLanguage::MapInfo);
		alias("deh bex", StudioLanguage::Dehacked);
		alias("mtr", StudioLanguage::Doom3Material);
		alias("gui", StudioLanguage::Doom3Gui);
		return map;
	}();
	return values;
}

} // namespace

QVector<StudioLanguageDescriptor> studioLanguageDescriptors()
{
	// Display names are filled per call so they follow a language change.
	QVector<StudioLanguageDescriptor> descriptors = cachedDescriptors();
	for (StudioLanguageDescriptor& descriptor : descriptors) {
		descriptor.displayName = languageDisplayName(descriptor.language);
	}
	return descriptors;
}

bool studioLanguageDescriptorFor(StudioLanguage language, StudioLanguageDescriptor* out)
{
	const QVector<StudioLanguageDescriptor>& descriptors = cachedDescriptors();
	const int index = static_cast<int>(language);
	const bool known = index >= 0 && index < descriptors.size() && descriptors.at(index).language == language;
	if (out != nullptr) {
		*out = descriptors.at(known ? index : 0);
		out->displayName = languageDisplayName(out->language);
	}
	return known;
}

StudioLanguage studioLanguageForPath(const QString& path)
{
	return studioLanguageFromId(codeFileLanguageId(path));
}

StudioLanguage studioLanguageFromId(const QString& id)
{
	const QString normalized = id.trimmed().toLower().replace(QLatin1Char('_'), QLatin1Char('-'));
	return languagesById().value(normalized, StudioLanguage::PlainText);
}

QString studioLanguageId(StudioLanguage language)
{
	return QString::fromLatin1(languageIdOf(language));
}

QString studioLanguageDisplayName(StudioLanguage language)
{
	return languageDisplayName(language);
}

StudioSyntaxTheme studioSyntaxTheme(bool lightTheme, bool highContrast)
{
	StudioSyntaxTheme theme;
	theme.highContrast = highContrast;

	if (highContrast && lightTheme) {
		// Pure white background: saturated dark hues, reinforced with weight.
		theme.text = QColor(QStringLiteral("#000000"));
		theme.comment = QColor(QStringLiteral("#005a00"));
		theme.keyword = QColor(QStringLiteral("#0000cc"));
		theme.secondaryKeyword = QColor(QStringLiteral("#6a007a"));
		theme.stringLiteral = QColor(QStringLiteral("#a00000"));
		theme.number = QColor(QStringLiteral("#00494f"));
		theme.directive = QColor(QStringLiteral("#7a3d00"));
		theme.identifier = QColor(QStringLiteral("#000000"));
		theme.errorUnderline = QColor(QStringLiteral("#a00000"));
		theme.warningUnderline = QColor(QStringLiteral("#7a3d00"));
		theme.currentLine = QColor(QStringLiteral("#dfe6ff"));
		theme.goldText = QColor(QStringLiteral("#5a3a00"));
		theme.goldBackground = QColor(QStringLiteral("#ffe8a3"));
		return theme;
	}

	if (highContrast) {
		// Pure black background: bright hues, reinforced with weight.
		theme.text = QColor(QStringLiteral("#ffffff"));
		theme.comment = QColor(QStringLiteral("#00ff7f"));
		theme.keyword = QColor(QStringLiteral("#ffd800"));
		theme.secondaryKeyword = QColor(QStringLiteral("#66d9ff"));
		theme.stringLiteral = QColor(QStringLiteral("#ff9de2"));
		theme.number = QColor(QStringLiteral("#7fffd4"));
		theme.directive = QColor(QStringLiteral("#ffa040"));
		theme.identifier = QColor(QStringLiteral("#ffffff"));
		theme.errorUnderline = QColor(QStringLiteral("#ff6b6b"));
		theme.warningUnderline = QColor(QStringLiteral("#ffd800"));
		theme.currentLine = QColor(QStringLiteral("#303030"));
		theme.goldText = QColor(QStringLiteral("#ffc933"));
		theme.goldBackground = QColor(QStringLiteral("#2e2300"));
		return theme;
	}

	if (lightTheme) {
		theme.text = QColor(QStringLiteral("#16202c"));
		theme.comment = QColor(QStringLiteral("#2e7d32"));
		theme.keyword = QColor(QStringLiteral("#0b5fa5"));
		theme.secondaryKeyword = QColor(QStringLiteral("#6a2fa0"));
		theme.stringLiteral = QColor(QStringLiteral("#a33a0f"));
		theme.number = QColor(QStringLiteral("#1a6b52"));
		theme.directive = QColor(QStringLiteral("#8a5a00"));
		theme.identifier = QColor(QStringLiteral("#43505f"));
		theme.errorUnderline = QColor(QStringLiteral("#a00000"));
		theme.warningUnderline = QColor(QStringLiteral("#b35c00"));
		theme.currentLine = QColor(QStringLiteral("#eef3fa"));
		theme.goldText = QColor(QStringLiteral("#7a4f00"));
		theme.goldBackground = QColor(QStringLiteral("#fbefcc"));
		return theme;
	}

	theme.text = QColor(QStringLiteral("#d6dde6"));
	theme.comment = QColor(QStringLiteral("#7f9f76"));
	theme.keyword = QColor(QStringLiteral("#7ab8ff"));
	theme.secondaryKeyword = QColor(QStringLiteral("#c792ea"));
	theme.stringLiteral = QColor(QStringLiteral("#e5a76a"));
	theme.number = QColor(QStringLiteral("#b5cea8"));
	theme.directive = QColor(QStringLiteral("#ffd479"));
	theme.identifier = QColor(QStringLiteral("#9daab8"));
	theme.errorUnderline = QColor(QStringLiteral("#ff7a7a"));
	theme.warningUnderline = QColor(QStringLiteral("#ffcf70"));
	theme.currentLine = QColor(QStringLiteral("#1f2732"));
	theme.goldText = QColor(QStringLiteral("#f2c14e"));
	theme.goldBackground = QColor(QStringLiteral("#3a3120"));
	return theme;
}

// ---- Highlighter ------------------------------------------------------------

StudioSyntaxHighlighter::StudioSyntaxHighlighter(QTextDocument* document)
	// The document stays the parent (so the highlighter goes with it) but is
	// attached below, between this highlighter's two edit watchers.
	: QSyntaxHighlighter(static_cast<QObject*>(document))
{
	m_sliceTimer = new QTimer(this);
	m_sliceTimer->setSingleShot(true);
	m_sliceTimer->setInterval(0);
	connect(m_sliceTimer, &QTimer::timeout, this, [this]() { runSlice(kSliceBudgetNs); });
	m_theme = studioSyntaxTheme(false, false);
	studioLanguageDescriptorFor(m_language, &m_descriptor);
	rebuildFormats();
	rebuildWords();
	if (!document) {
		return;
	}
	// Slots run in connection order: the first marks where QSyntaxHighlighter's
	// own pass over an edit begins, the last where it ends.
	connect(document, &QTextDocument::contentsChange, this, [this](int, int, int) { beginEditRun(); });
	setDocument(document);
	connect(document, &QTextDocument::contentsChange, this, [this](int, int, int) { endEditRun(); });
	if (!document->isEmpty() && isLarge()) {
		// QSyntaxHighlighter has queued a full pass over the text, which in a
		// large document would hold the window. It runs now, leaving every
		// block as it is (cheap), and the slices do the work instead.
		m_absorbing = true;
		rehighlight();
		m_absorbing = false;
		highlightDocument();
	}
}

StudioSyntaxHighlighter::~StudioSyntaxHighlighter()
{
	if (m_workToken != 0) {
		studioWorkTracker().end(m_workToken);
	}
}

void StudioSyntaxHighlighter::setLanguage(StudioLanguage language)
{
	if (m_language == language) {
		return;
	}
	m_language = language;
	studioLanguageDescriptorFor(m_language, &m_descriptor);
	rebuildWords();
	highlightDocument();
}

StudioLanguage StudioSyntaxHighlighter::language() const
{
	return m_language;
}

void StudioSyntaxHighlighter::setTheme(const StudioSyntaxTheme& theme)
{
	if (themesEqual(m_theme, theme)) {
		return;
	}
	m_theme = theme;
	rebuildFormats();
	highlightDocument();
}

void StudioSyntaxHighlighter::setDiagnostics(const QVector<StudioDiagnosticMarker>& diagnostics)
{
	if (diagnosticsEqual(m_diagnostics, diagnostics)) {
		return;
	}
	m_diagnostics = diagnostics;
	// Keyed by line, so each highlighted line looks up only its own marks.
	m_diagnosticsByLine.clear();
	for (const StudioDiagnosticMarker& marker : diagnostics) {
		m_diagnosticsByLine[marker.line].push_back(marker);
	}
	rehighlightMarkedLines();
}

void StudioSyntaxHighlighter::clearDiagnostics()
{
	if (m_diagnostics.isEmpty()) {
		return;
	}
	m_diagnostics.clear();
	m_diagnosticsByLine.clear();
	rehighlightMarkedLines();
}

QVector<StudioDiagnosticMarker> StudioSyntaxHighlighter::diagnostics() const
{
	return m_diagnostics;
}

void StudioSyntaxHighlighter::setEightBitText(bool eightBit)
{
	if (m_eightBit == eightBit) {
		return;
	}
	m_eightBit = eightBit;
	highlightDocument();
}

bool StudioSyntaxHighlighter::eightBitText() const
{
	return m_eightBit;
}

void StudioSyntaxHighlighter::rehighlightMarkedLines()
{
	// Only the lines that gain or lose a mark: highlighting the whole document
	// again took seconds in a large file each time a problem moved a line. A
	// line marked before is found by its cursor, not its number, since an edit
	// above it moves it without highlighting it again.
	QTextDocument* text = document();
	if (!text) {
		m_markedLines.clear();
		return;
	}
	QVector<QTextBlock> blocks;
	for (const QTextCursor& cursor : std::as_const(m_markedLines)) {
		if (!cursor.isNull() && cursor.document() == text) {
			blocks << cursor.block();
		}
	}
	m_markedLines.clear();
	for (auto it = m_diagnosticsByLine.constBegin(); it != m_diagnosticsByLine.constEnd(); ++it) {
		const QTextBlock block = text->findBlockByNumber(it.key() - 1);
		if (block.isValid()) {
			blocks << block;
			m_markedLines << QTextCursor(block);
		}
	}
	QSet<int> done;
	const bool large = isLarge();
	for (const QTextBlock& block : std::as_const(blocks)) {
		if (block.isValid() && !done.contains(block.blockNumber())) {
			done.insert(block.blockNumber());
			// The same budget as an edit: a line whose state changes does not
			// carry the highlighting on through the rest of a large file.
			m_budgetedRun = large;
			m_runBlocks = 0;
			m_runClock.start();
			rehighlightBlock(block);
			m_budgetedRun = false;
		}
	}
}

void StudioSyntaxHighlighter::rebuildFormats()
{
	const bool hc = m_theme.highContrast;
	m_formats[RoleText] = makeFormat(m_theme.text);
	m_formats[RoleComment] = makeFormat(m_theme.comment, false, true);
	m_formats[RoleKeyword] = makeFormat(m_theme.keyword, true, false);
	m_formats[RoleSecondary] = makeFormat(m_theme.secondaryKeyword, hc, hc);
	m_formats[RoleString] = makeFormat(m_theme.stringLiteral, false, hc);
	m_formats[RoleNumber] = makeFormat(m_theme.number);
	m_formats[RoleDirective] = makeFormat(m_theme.directive, true, false);
	m_formats[RoleValue] = makeFormat(m_theme.directive, hc, false);
	m_formats[RoleIdentifier] = makeFormat(m_theme.identifier);
}

void StudioSyntaxHighlighter::rebuildWords()
{
	const bool fold = !m_descriptor.caseSensitiveKeywords;
	const auto fill = [fold](QSet<QString>& set, const QStringList& list) {
		set.clear();
		for (const QString& word : list) {
			if (!word.isEmpty()) {
				set.insert(fold ? word.toLower() : word);
			}
		}
	};
	fill(m_keywords, m_descriptor.keywords);
	fill(m_secondary, m_descriptor.secondaryKeywords);
	fill(m_constants, m_descriptor.constants);
	if (fold) {
		for (QStringList* prefixes : {&m_descriptor.keywordPrefixes, &m_descriptor.secondaryPrefixes, &m_descriptor.constantPrefixes}) {
			for (QString& prefix : *prefixes) {
				prefix = prefix.toLower();
			}
		}
	}
	std::fill(std::begin(m_special), std::end(m_special), false);
	const auto special = [this](QChar c) {
		if (c.unicode() < 128) {
			m_special[c.unicode()] = true;
		}
	};
	for (const QString& token : std::as_const(m_descriptor.lineCommentTokens)) {
		if (!token.isEmpty()) {
			special(token.at(0));
		}
	}
	if (!m_descriptor.blockCommentStart.isEmpty()) {
		special(m_descriptor.blockCommentStart.at(0));
	}
	if (m_descriptor.doubleQuoteStrings) {
		special(QLatin1Char('"'));
	}
	if (m_descriptor.singleQuote != StudioSingleQuote::None) {
		special(QLatin1Char('\''));
	}
	if (m_descriptor.preprocessor) {
		special(QLatin1Char('#'));
	}
	if (m_descriptor.longBrackets) {
		special(QLatin1Char('['));
		special(QLatin1Char('-'));
	}
	if (m_language == StudioLanguage::EntityDef) {
		// "*/" closes a QuakeED entity description.
		special(QLatin1Char('*'));
	}
}

int StudioSyntaxHighlighter::scanBlock(const QString& text, int previousState)
{
	const int length = static_cast<int>(text.size());
	m_roles.fill(RoleText, length);
	m_strings.clear();
	m_lineMarked = false;
	if (m_language == StudioLanguage::PlainText || length == 0) {
		return previousState < 0 || m_language == StudioLanguage::PlainText ? kStateNormal : previousState;
	}
	const QChar* data = text.constData();
	int firstNonSpace = 0;
	while (firstNonSpace < length && data[firstNonSpace].isSpace()) {
		++firstNonSpace;
	}
	const auto mark = [this, length](int from, int to, Role role) {
		from = std::clamp(from, 0, length);
		to = std::clamp(to, from, length);
		std::fill(m_roles.begin() + from, m_roles.begin() + to, static_cast<quint8>(role));
	};
	int state = previousState < 0 ? kStateNormal : previousState;
	int index = 0;
	// The code read so far stops where a comment, string or directive begins.
	int codeStart = 0;
	const auto flush = [&](int to) {
		if (to > codeStart) {
			scanCode(text, codeStart, to, firstNonSpace);
		}
	};

	// A state this language cannot be in comes from the language a document
	// had before; the pass from the top replaces it.
	switch (stateKind(state)) {
	case kStateBlockComment:
		state = m_descriptor.blockCommentEnd.isEmpty() || m_descriptor.longBrackets ? kStateNormal : state;
		break;
	case kStateQuaked:
		state = m_language == StudioLanguage::EntityDef ? state : kStateNormal;
		break;
	case kStateTripleDouble:
	case kStateTripleSingle:
		state = m_descriptor.tripleQuotedStrings ? state : kStateNormal;
		break;
	case kStateLongString:
	case kStateLongComment:
		state = m_descriptor.longBrackets ? state : kStateNormal;
		break;
	default:
		state = kStateNormal;
		break;
	}

	// What the line before left open.
	switch (stateKind(state)) {
	case kStateBlockComment: {
		const int end = static_cast<int>(text.indexOf(m_descriptor.blockCommentEnd));
		if (end < 0) {
			mark(0, length, RoleComment);
			return state;
		}
		index = end + static_cast<int>(m_descriptor.blockCommentEnd.size());
		mark(0, index, RoleComment);
		state = kStateNormal;
		break;
	}
	case kStateTripleDouble:
	case kStateTripleSingle: {
		const QChar quote = stateKind(state) == kStateTripleDouble ? QLatin1Char('"') : QLatin1Char('\'');
		const int end = tripleQuoteClose(text, 0, quote, m_descriptor.stringEscapes);
		if (end < 0) {
			mark(0, length, RoleString);
			return state;
		}
		mark(0, end, RoleString);
		index = end;
		state = kStateNormal;
		break;
	}
	case kStateLongString:
	case kStateLongComment: {
		const Role role = stateKind(state) == kStateLongString ? RoleString : RoleComment;
		const int end = longBracketClose(text, 0, stateLevel(state));
		if (end < 0) {
			mark(0, length, role);
			return state;
		}
		mark(0, end, role);
		index = end;
		state = kStateNormal;
		break;
	}
	default:
		break;
	}
	codeStart = index;

	while (index < length) {
		const QChar c = data[index];
		if (c.unicode() >= 128 || !m_special[c.unicode()]) {
			++index;
			continue;
		}
		if (state == kStateQuaked) {
			if (c == QLatin1Char('*') && index + 1 < length && data[index + 1] == QLatin1Char('/')) {
				flush(index);
				mark(index, index + 2, RoleKeyword);
				index += 2;
				codeStart = index;
				state = kStateNormal;
				continue;
			}
		}
		// A preprocessor line: the directive, then "<path>" for an include,
		// then ordinary code (a trailing comment still reads as one).
		if (m_descriptor.preprocessor && c == QLatin1Char('#') && index == firstNonSpace) {
			flush(index);
			int end = index + 1;
			while (end < length && (data[end] == QLatin1Char(' ') || data[end] == QLatin1Char('\t'))) {
				++end;
			}
			while (end < length && isWordCharacter(data[end])) {
				++end;
			}
			mark(index, end, RoleDirective);
			int next = end;
			while (next < length && data[next].isSpace()) {
				++next;
			}
			if (next < length && data[next] == QLatin1Char('<')) {
				const int close = static_cast<int>(text.indexOf(QLatin1Char('>'), next));
				end = close < 0 ? length : close + 1;
				mark(next, end, RoleString);
			}
			index = end;
			codeStart = index;
			continue;
		}
		if (m_descriptor.longBrackets) {
			if (c == QLatin1Char('-') && index + 2 < length && data[index + 1] == QLatin1Char('-')) {
				const int level = longBracketLevel(text, index + 2);
				if (level >= 0) {
					flush(index);
					const int end = longBracketClose(text, index + 2 + level + 2, level);
					if (end < 0) {
						mark(index, length, RoleComment);
						return longState(kStateLongComment, level);
					}
					mark(index, end, RoleComment);
					index = end;
					codeStart = index;
					continue;
				}
			}
			if (c == QLatin1Char('[')) {
				const int level = longBracketLevel(text, index);
				if (level >= 0) {
					flush(index);
					const int end = longBracketClose(text, index + level + 2, level);
					if (end < 0) {
						mark(index, length, RoleString);
						return longState(kStateLongString, level);
					}
					mark(index, end, RoleString);
					index = end;
					codeStart = index;
					continue;
				}
			}
		}
		if (!m_descriptor.lineCommentsAtLineStart || index == firstNonSpace) {
			bool comment = false;
			for (const QString& token : std::as_const(m_descriptor.lineCommentTokens)) {
				if (!token.isEmpty() && token.at(0) == c && matchesAt(text, index, token)) {
					comment = true;
					break;
				}
			}
			if (comment) {
				flush(index);
				mark(index, length, RoleComment);
				codeStart = length;
				index = length;
				break;
			}
		}
		if (state != kStateQuaked && !m_descriptor.blockCommentStart.isEmpty() && matchesAt(text, index, m_descriptor.blockCommentStart)) {
			flush(index);
			const int body = index + static_cast<int>(m_descriptor.blockCommentStart.size());
			if (m_language == StudioLanguage::EntityDef) {
				const int quaked = quakedOpening(text, body);
				if (quaked >= 0) {
					mark(index, quaked, RoleKeyword);
					index = quaked;
					codeStart = index;
					state = kStateQuaked;
					continue;
				}
			}
			const int end = static_cast<int>(text.indexOf(m_descriptor.blockCommentEnd, body));
			if (end < 0) {
				mark(index, length, RoleComment);
				return kStateBlockComment;
			}
			const int closed = end + static_cast<int>(m_descriptor.blockCommentEnd.size());
			mark(index, closed, RoleComment);
			index = closed;
			codeStart = index;
			continue;
		}
		const bool doubleQuote = c == QLatin1Char('"') && m_descriptor.doubleQuoteStrings;
		const bool singleQuote = c == QLatin1Char('\'') && m_descriptor.singleQuote != StudioSingleQuote::None;
		if (doubleQuote || singleQuote) {
			flush(index);
			if (m_descriptor.tripleQuotedStrings && index + 2 < length && data[index + 1] == c && data[index + 2] == c) {
				const int end = tripleQuoteClose(text, index + 3, c, m_descriptor.stringEscapes);
				if (end < 0) {
					mark(index, length, RoleString);
					return doubleQuote ? kStateTripleDouble : kStateTripleSingle;
				}
				mark(index, end, RoleString);
				index = end;
				codeStart = index;
				continue;
			}
			// An unterminated string stops at the end of its line, so a
			// half-typed literal does not run on into the rest of the file.
			int end = index + 1;
			while (end < length && data[end] != c) {
				if (m_descriptor.stringEscapes && data[end] == QLatin1Char('\\')) {
					++end;
				}
				++end;
			}
			end = std::min(length, end + 1);
			mark(index, end, singleQuote && m_descriptor.singleQuote == StudioSingleQuote::Vector ? RoleNumber : RoleString);
			if (doubleQuote) {
				m_strings.push_back({index, end});
			}
			index = end;
			codeStart = index;
			continue;
		}
		++index;
	}
	flush(length);
	markStringPairs(text);
	return state;
}

StudioSyntaxHighlighter::Role StudioSyntaxHighlighter::wordRole(const QString& text, int from, int length) const
{
	QString word = QString::fromRawData(text.constData() + from, length);
	if (!m_descriptor.caseSensitiveKeywords) {
		for (const QChar c : std::as_const(word)) {
			if (c.isUpper()) {
				word = word.toLower();
				break;
			}
		}
	}
	if (m_keywords.contains(word)) {
		return RoleKeyword;
	}
	if (m_secondary.contains(word)) {
		return RoleSecondary;
	}
	if (m_constants.contains(word)) {
		return RoleValue;
	}
	const auto prefixed = [&word](const QStringList& prefixes) {
		for (const QString& prefix : prefixes) {
			if (word.size() > prefix.size() && word.startsWith(prefix)) {
				return true;
			}
		}
		return false;
	};
	if (prefixed(m_descriptor.keywordPrefixes)) {
		return RoleKeyword;
	}
	if (prefixed(m_descriptor.secondaryPrefixes)) {
		return RoleSecondary;
	}
	if (prefixed(m_descriptor.constantPrefixes)) {
		return RoleValue;
	}
	return RoleText;
}

void StudioSyntaxHighlighter::scanCode(const QString& text, int from, int to, int firstNonSpace)
{
	const QChar* data = text.constData();
	const StudioLanguage language = m_language;
	const auto mark = [this](int start, int end, Role role) {
		std::fill(m_roles.begin() + start, m_roles.begin() + end, static_cast<quint8>(role));
	};
	const bool lineStart = from <= firstNonSpace && firstNonSpace < to;
	int index = from;

	// Whole-line forms: "[section]" and "key = value" in INI and DeHackEd.
	if (lineStart && (language == StudioLanguage::Ini || language == StudioLanguage::Dehacked)) {
		if (data[firstNonSpace] == QLatin1Char('[')) {
			const int close = static_cast<int>(text.indexOf(QLatin1Char(']'), firstNonSpace));
			if (close >= 0 && close < to) {
				mark(firstNonSpace, close + 1, RoleKeyword);
				index = close + 1;
			}
		} else {
			int equals = -1;
			for (int at = firstNonSpace; at < to; ++at) {
				if (data[at] == QLatin1Char('=') || (language == StudioLanguage::Ini && data[at] == QLatin1Char(':'))) {
					equals = at;
					break;
				}
			}
			if (equals > firstNonSpace) {
				int keyEnd = equals;
				while (keyEnd > firstNonSpace && data[keyEnd - 1].isSpace()) {
					--keyEnd;
				}
				mark(firstNonSpace, keyEnd, RoleDirective);
				index = equals + 1;
			}
		}
	}

	// The last character before this run that was not a space: a texture
	// name follows a plane's ")" in a map.
	QChar previous;
	for (int at = index - 1; at >= 0; --at) {
		if (!data[at].isSpace()) {
			previous = data[at];
			break;
		}
	}
	const bool flagLine = lineStart && (data[firstNonSpace] == QLatin1Char('+') || data[firstNonSpace] == QLatin1Char('-'));

	while (index < to) {
		const QChar c = data[index];
		if (c.isSpace()) {
			++index;
			continue;
		}
		const QChar before = index > 0 ? data[index - 1] : QChar();
		const QChar next = index + 1 < to ? data[index + 1] : QChar();

		// Map texture names: whatever follows a plane's closing bracket.
		if (language == StudioLanguage::MapSource && previous == QLatin1Char(')') && c != QLatin1Char('(') && c != QLatin1Char(')')) {
			int end = index;
			while (end < to && !data[end].isSpace() && data[end] != QLatin1Char('(') && data[end] != QLatin1Char('"')) {
				++end;
			}
			end = std::max(end, index + 1);
			mark(index, end, RoleIdentifier);
			previous = data[end - 1];
			index = end;
			continue;
		}

		// "+attack" key actions in configs; "+SOLID" flags in DECORATE and ZScript.
		const bool flags = language == StudioLanguage::Config
			|| ((language == StudioLanguage::Decorate || language == StudioLanguage::ZScript) && flagLine);
		if (flags && (c == QLatin1Char('+') || c == QLatin1Char('-')) && (next.isLetter() || next == QLatin1Char('_'))
			&& !isWordCharacter(before) && before != QLatin1Char('+') && before != QLatin1Char('-')) {
			int end = index + 1;
			while (end < to && (isWordCharacter(data[end]) || (language != StudioLanguage::Config && data[end] == QLatin1Char('.')))) {
				++end;
			}
			mark(index, end, RoleDirective);
			previous = data[end - 1];
			index = end;
			continue;
		}

		// Numbers, with a sign where nothing word-like comes just before.
		const bool sign = (c == QLatin1Char('-') || c == QLatin1Char('+')) && !isWordCharacter(before)
			&& before != QLatin1Char('$') && before != QLatin1Char('.') && before != QLatin1Char(')') && before != QLatin1Char(']');
		const bool startsNumber = c.isDigit()
			|| (sign && (next.isDigit() || (next == QLatin1Char('.') && index + 2 < to && data[index + 2].isDigit())))
			|| (c == QLatin1Char('.') && next.isDigit() && !isWordCharacter(before));
		if (startsNumber) {
			int end = index;
			if (c == QLatin1Char('-') || c == QLatin1Char('+')) {
				++end;
			}
			if (end + 2 < to && data[end] == QLatin1Char('0') && (data[end + 1] == QLatin1Char('x') || data[end + 1] == QLatin1Char('X'))
				&& isHexDigit(data[end + 2])) {
				end += 2;
				while (end < to && isHexDigit(data[end])) {
					++end;
				}
			} else {
				while (end < to && data[end].isDigit()) {
					++end;
				}
				if (end + 1 < to && data[end] == QLatin1Char('.') && data[end + 1].isDigit()) {
					++end;
					while (end < to && data[end].isDigit()) {
						++end;
					}
				}
				if (end < to && (data[end] == QLatin1Char('e') || data[end] == QLatin1Char('E'))) {
					int exponent = end + 1;
					if (exponent < to && (data[exponent] == QLatin1Char('-') || data[exponent] == QLatin1Char('+'))) {
						++exponent;
					}
					if (exponent < to && data[exponent].isDigit()) {
						end = exponent;
						while (end < to && data[end].isDigit()) {
							++end;
						}
					}
				}
			}
			if (language == StudioLanguage::Cpp || language == StudioLanguage::ZScript) {
				static const QString suffixes = QStringLiteral("fFuUlL");
				while (end < to && suffixes.contains(data[end])) {
					++end;
				}
			}
			mark(index, end, RoleNumber);
			previous = data[end - 1];
			index = end;
			continue;
		}

		// "$frame" macros, "$lightmap" images, "$random" SNDINFO commands and
		// "$player1" entity references, each one token.
		if (c == QLatin1Char('$') && (next.isLetter() || next == QLatin1Char('_'))) {
			Role role = RoleCount;
			switch (language) {
			case StudioLanguage::QuakeC: role = RoleDirective; break;
			case StudioLanguage::ShaderScript: role = RoleValue; break;
			case StudioLanguage::SndInfo: role = RoleKeyword; break;
			case StudioLanguage::Doom3Script: role = RoleIdentifier; break;
			default: break;
			}
			if (role != RoleCount) {
				int end = index + 1;
				while (end < to && isWordCharacter(data[end])) {
					++end;
				}
				mark(index, end, role);
				previous = data[end - 1];
				index = end;
				continue;
			}
		}
		// "@PointClass" in game data; "@decorator" in Python.
		if (c == QLatin1Char('@') && (next.isLetter() || next == QLatin1Char('_'))
			&& (language == StudioLanguage::EntityDef || language == StudioLanguage::Python)) {
			int end = index + 1;
			while (end < to && (isWordCharacter(data[end]) || (language == StudioLanguage::Python && data[end] == QLatin1Char('.')))) {
				++end;
			}
			mark(index, end, language == StudioLanguage::EntityDef ? RoleKeyword : RoleDirective);
			previous = data[end - 1];
			index = end;
			continue;
		}
		// QuakeC builtin numbers: "void(entity e) remove = #15;".
		if (c == QLatin1Char('#') && language == StudioLanguage::QuakeC) {
			int end = index + 1;
			while (end < to && data[end] == QLatin1Char(' ')) {
				++end;
			}
			if (end < to && data[end].isDigit()) {
				while (end < to && data[end].isDigit()) {
					++end;
				}
				mark(index, end, RoleDirective);
				previous = data[end - 1];
				index = end;
				continue;
			}
		}

		if (c.isLetter() || c == QLatin1Char('_')) {
			int end = index + 1;
			while (end < to && isWordCharacter(data[end])) {
				++end;
			}
			Role role = RoleText;
			if (m_descriptor.pathWords && end < to && data[end] == QLatin1Char('/')) {
				// "textures/base_wall/a", "misc/secret", "bots/sarge_c.c".
				while (end < to && (isWordCharacter(data[end]) || data[end] == QLatin1Char('/') || data[end] == QLatin1Char('.')
					|| data[end] == QLatin1Char('-') || data[end] == QLatin1Char('+'))) {
					++end;
				}
				role = RoleIdentifier;
			} else {
				role = wordRole(text, index, end - index);
				const bool firstWord = index == firstNonSpace;
				if ((language == StudioLanguage::Decorate || language == StudioLanguage::ZScript) && firstWord && role != RoleKeyword) {
					// State labels: "Spawn:", "Death.Fire:" (not "Class::Member").
					int label = end;
					while (label + 1 < to && data[label] == QLatin1Char('.') && isWordCharacter(data[label + 1])) {
						label += 2;
						while (label < to && isWordCharacter(data[label])) {
							++label;
						}
					}
					if (label < to && data[label] == QLatin1Char(':') && !(label + 1 < to && data[label + 1] == QLatin1Char(':'))) {
						end = label;
						role = RoleDirective;
					}
				} else if (language == StudioLanguage::Acs && end - index == 1 && end < to && data[end] == QLatin1Char(':')) {
					// Print casts: Print(s:"Health ", d:health).
					role = RoleDirective;
				} else if (language == StudioLanguage::InfoBlock && firstWord) {
					// The key of a "key value" line.
					role = RoleDirective;
				} else if (language == StudioLanguage::EntityDef && role == RoleText) {
					// Key declarations: "health(integer) : "Health"".
					int after = end;
					while (after < to && data[after] == QLatin1Char(' ')) {
						++after;
					}
					if (after < to && data[after] == QLatin1Char('(')) {
						role = RoleDirective;
					}
				}
			}
			if (role != RoleText) {
				mark(index, end, role);
			}
			previous = data[end - 1];
			index = end;
			continue;
		}

		// Structure.
		switch (language) {
		case StudioLanguage::ShaderScript:
		case StudioLanguage::Doom3Material:
			if (c == QLatin1Char('{') || c == QLatin1Char('}')) {
				mark(index, index + 1, RoleDirective);
			}
			break;
		case StudioLanguage::MapSource:
			if (QStringView(u"()[]{}").contains(c)) {
				mark(index, index + 1, RoleIdentifier);
			}
			break;
		case StudioLanguage::Json:
			if (QStringView(u"{}[],:").contains(c)) {
				mark(index, index + 1, RoleIdentifier);
			}
			break;
		default:
			break;
		}
		previous = c;
		++index;
	}
}

void StudioSyntaxHighlighter::markStringPairs(const QString& text)
{
	if (m_strings.isEmpty()) {
		return;
	}
	const QChar* data = text.constData();
	const int length = static_cast<int>(text.size());
	const auto markKey = [this](const StringSpan& span) {
		std::fill(m_roles.begin() + span.start, m_roles.begin() + span.end, static_cast<quint8>(RoleDirective));
	};
	if (m_language == StudioLanguage::Json) {
		// Object keys read as names, values as strings.
		for (const StringSpan& span : std::as_const(m_strings)) {
			int after = span.end;
			while (after < length && data[after].isSpace()) {
				++after;
			}
			if (after < length && data[after] == QLatin1Char(':')) {
				markKey(span);
			}
		}
		return;
	}
	if (!m_descriptor.keyValuePairs || m_strings.size() < 2) {
		return;
	}
	// "key" "value" as the line's first two tokens.
	const StringSpan& key = m_strings.at(0);
	const StringSpan& value = m_strings.at(1);
	for (int at = 0; at < key.start; ++at) {
		if (!data[at].isSpace() && data[at] != QLatin1Char('{')) {
			return;
		}
	}
	for (int at = key.end; at < value.start; ++at) {
		if (!data[at].isSpace()) {
			return;
		}
	}
	if (key.end > key.start + 1 && data[key.end - 1] == QLatin1Char('"')) {
		markKey(key);
	}
}

void StudioSyntaxHighlighter::markDiagnostics(int lineNumber, int length)
{
	const auto found = m_diagnosticsByLine.constFind(lineNumber);
	if (found == m_diagnosticsByLine.constEnd() || length <= 0) {
		return;
	}
	m_marks.fill(0, length);
	for (const StudioDiagnosticMarker& marker : found.value()) {
		// Column 0 (or out of range) means the whole line; length 0 means "to
		// end of line". Everything is clamped to the block we actually have.
		const int start = std::clamp(marker.column > 0 ? marker.column - 1 : 0, 0, length - 1);
		const int span = std::min(marker.length > 0 ? marker.length : length - start, length - start);
		if (span <= 0) {
			continue;
		}
		const quint8 level = marker.severity.compare(QStringLiteral("error"), Qt::CaseInsensitive) == 0 ? 2 : 1;
		for (int index = start; index < start + span; ++index) {
			m_marks[index] = std::max(m_marks[index], level);
		}
		m_lineMarked = true;
	}
}

QTextCharFormat StudioSyntaxHighlighter::markedFormat(Role role, quint8 mark) const
{
	// The underline joins the syntax colour instead of replacing it.
	QTextCharFormat format = m_formats[role];
	format.setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
	QColor underline = mark == 2 ? m_theme.errorUnderline : m_theme.warningUnderline;
	if (!underline.isValid()) {
		underline = m_theme.text;
	}
	if (underline.isValid()) {
		format.setUnderlineColor(underline);
	}
	return format;
}

void StudioSyntaxHighlighter::markCharacters(const QString& text)
{
	// Most lines hold neither, and cost one look at each character.
	m_lineCharacters = false;
	const qsizetype length = text.size();
	const QChar* data = text.constData();
	for (qsizetype index = 0; index < length; ++index) {
		const char16_t code = data[index].unicode();
		const bool control = (code < 0x20 && code != u'\t') || (code >= 0x7f && code <= 0x9f);
		const bool gold = m_eightBit && code >= 0x80 && code <= 0xff;
		if (!control && !gold) {
			continue;
		}
		if (!m_lineCharacters) {
			m_characters.fill(0, length);
			m_lineCharacters = true;
		}
		m_characters[index] = static_cast<quint8>((gold ? 1 : 0) | (control ? 2 : 0));
	}
}

int StudioSyntaxHighlighter::runEnd(int index, int length) const
{
	const quint8 role = m_roles.at(index);
	const quint8 mark = m_lineMarked ? m_marks.at(index) : 0;
	const quint8 character = m_lineCharacters ? m_characters.at(index) : 0;
	int end = index + 1;
	while (end < length && m_roles.at(end) == role && (!m_lineMarked || m_marks.at(end) == mark)
		&& (!m_lineCharacters || m_characters.at(end) == character)) {
		++end;
	}
	return end;
}

QTextCharFormat StudioSyntaxHighlighter::runFormat(Role role, quint8 mark, quint8 character) const
{
	QTextCharFormat format = mark != 0 ? markedFormat(role, mark) : m_formats[role];
	if (character & 1) {
		// Gold text keeps its syntax role's weight and underline; its colour
		// and tint say it is gold, in comments and strings alike.
		format.setForeground(m_theme.goldText);
		format.setBackground(m_theme.goldBackground);
		if (m_theme.highContrast) {
			format.setFontWeight(QFont::Bold);
		}
	}
	if (character & 2) {
		// No ink (a font's empty box), and room for the code the editor draws.
		format.setForeground(QColor(Qt::transparent));
		format.setFontLetterSpacingType(QFont::PercentageSpacing);
		format.setFontLetterSpacing(200.0);
	}
	return format;
}

void StudioSyntaxHighlighter::applyRoles(int length)
{
	int index = 0;
	while (index < length) {
		const int end = runEnd(index, length);
		setFormat(index, end - index, runFormat(Role(m_roles.at(index)), m_lineMarked ? m_marks.at(index) : 0, m_lineCharacters ? m_characters.at(index) : 0));
		index = end;
	}
}

QVector<QTextLayout::FormatRange> StudioSyntaxHighlighter::roleRanges(int length) const
{
	// The ranges QSyntaxHighlighter would store for the same roles.
	QVector<QTextLayout::FormatRange> ranges;
	const QTextCharFormat none;
	int index = 0;
	while (index < length) {
		const int end = runEnd(index, length);
		QTextLayout::FormatRange range;
		range.start = index;
		range.length = end - index;
		range.format = runFormat(Role(m_roles.at(index)), m_lineMarked ? m_marks.at(index) : 0, m_lineCharacters ? m_characters.at(index) : 0);
		if (range.format != none) {
			ranges << range;
		}
		index = end;
	}
	return ranges;
}

void StudioSyntaxHighlighter::keepCurrentBlock()
{
	// Writes back the formats the block has, and leaves its state alone, so
	// QSyntaxHighlighter's pass stops here.
	const QList<QTextLayout::FormatRange> ranges = currentBlock().layout()->formats();
	for (const QTextLayout::FormatRange& range : ranges) {
		setFormat(range.start, range.length, range.format);
	}
}

void StudioSyntaxHighlighter::highlightBlock(const QString& text)
{
	if (m_absorbing) {
		keepCurrentBlock();
		return;
	}
	if (m_budgetedRun && m_runBlocks > 0) {
		const QTextBlock block = currentBlock();
		if (m_runClock.nsecsElapsed() > kSliceBudgetNs) {
			// The edit has had its time: the rest waits for the next slice.
			keepCurrentBlock();
			deferBlock(block);
			return;
		}
		if (m_sweepActive && block.userState() == -1 && block.position() >= m_sweepNext.position()) {
			// Not reached by the pass from the top yet; it will be.
			keepCurrentBlock();
			return;
		}
	}
	++m_runBlocks;
	const int state = scanBlock(text, previousBlockState());
	if (!m_diagnosticsByLine.isEmpty()) {
		markDiagnostics(currentBlock().blockNumber() + 1, static_cast<int>(text.size()));
	}
	markCharacters(text);
	applyRoles(static_cast<int>(text.size()));
	setCurrentBlockState(state);
}

// ---- Progressive highlighting -----------------------------------------------

bool StudioSyntaxHighlighter::isLarge() const
{
	const QTextDocument* text = document();
	return text && text->characterCount() > kProgressiveCharacterLimit;
}

bool StudioSyntaxHighlighter::hiddenFromEditor() const
{
	return m_editor && m_editor->document() != document();
}

bool StudioSyntaxHighlighter::highlightPending() const
{
	return m_sweepActive || m_resumeActive;
}

void StudioSyntaxHighlighter::highlightDocument()
{
	QTextDocument* text = document();
	if (!text) {
		return;
	}
	if (hiddenFromEditor()) {
		// Nobody sees it: highlight it when an editor shows it again.
		m_deferred = true;
		stopSweep();
		m_resumeActive = false;
		refreshWork();
		return;
	}
	m_deferred = false;
	if (!isLarge()) {
		stopSweep();
		m_resumeActive = false;
		refreshWork();
		rehighlight();
		return;
	}
	startSweep();
}

void StudioSyntaxHighlighter::showIn(QPlainTextEdit* editor)
{
	m_editor = editor;
	if (!editor || editor->document() != document()) {
		return;
	}
	if (m_deferred) {
		highlightDocument();
		return;
	}
	if (m_sweepActive) {
		QElapsedTimer clock;
		clock.start();
		highlightVisibleBlocks(kSliceBudgetNs, clock);
		scheduleSlice();
	}
}

void StudioSyntaxHighlighter::finishPendingHighlight()
{
	while (highlightPending()) {
		runSlice(std::numeric_limits<qint64>::max());
	}
	m_sliceTimer->stop();
}

void StudioSyntaxHighlighter::startSweep()
{
	QTextDocument* text = document();
	if (!text) {
		return;
	}
	// A default cursor has no document to ask about.
	if (m_sweepNext.isNull() || m_sweepNext.document() != text) {
		m_sweepNext = QTextCursor(text);
	}
	m_sweepNext.setPosition(0);
	m_sweepActive = true;
	// The pass from the top covers what edits left behind.
	m_resumeActive = false;
	m_visibleFirst = -1;
	m_visibleLast = -1;
	m_sweepDone = 0;
	m_sweepTotal = text->blockCount();
	refreshWork();
	// The first slice at once: the top of a file just opened, or the lines in
	// view, are coloured before the window paints.
	runSlice(kSliceBudgetNs);
}

void StudioSyntaxHighlighter::stopSweep()
{
	m_sweepActive = false;
}

void StudioSyntaxHighlighter::scheduleSlice()
{
	if (!m_sliceTimer->isActive()) {
		m_sliceTimer->start();
	}
}

void StudioSyntaxHighlighter::highlightVisibleBlocks(qint64 deadlineNs, const QElapsedTimer& clock)
{
	QTextDocument* text = document();
	QPlainTextEdit* editor = m_editor.data();
	if (!text || !m_sweepActive || !editor || editor->document() != text || !editor->isVisible()) {
		return;
	}
	const QTextBlock top = editor->cursorForPosition(QPoint(0, 0)).block();
	const QTextBlock bottom = editor->cursorForPosition(QPoint(0, editor->viewport()->height())).block();
	if (!top.isValid()) {
		return;
	}
	const int swept = text->findBlock(m_sweepNext.position()).blockNumber();
	const int first = std::max(top.blockNumber(), swept);
	const int last = std::min(bottom.isValid() ? bottom.blockNumber() : first, top.blockNumber() + kVisibleBlockLimit);
	if (first > last || (first >= m_visibleFirst && last <= m_visibleLast)) {
		return;
	}
	// Ahead of the pass, from whatever state the line above holds; the pass
	// corrects them when it arrives.
	QTextBlock block = text->findBlockByNumber(first);
	int previousState = block.previous().isValid() ? block.previous().userState() : -1;
	const int dirtyFrom = block.position();
	int dirtyTo = dirtyFrom;
	// The lines in view are coloured in full whatever the slice's budget
	// (kVisibleBlockLimit bounds them): a budget cut short by a busy machine
	// would otherwise leave them plain until the pass reached them, since the
	// range is recorded as done below.
	static_cast<void>(deadlineNs);
	static_cast<void>(clock);
	for (int number = first; number <= last && block.isValid(); ++number) {
		previousState = highlightDirectly(block, previousState);
		dirtyTo = block.position() + block.length();
		block = block.next();
	}
	if (dirtyTo > dirtyFrom) {
		text->markContentsDirty(dirtyFrom, dirtyTo - dirtyFrom);
	}
	m_visibleFirst = first;
	m_visibleLast = last;
}

int StudioSyntaxHighlighter::highlightDirectly(QTextBlock block, int previousState)
{
	QTextLayout* layout = block.layout();
	if (!layout->preeditAreaText().isEmpty()) {
		// An input method is composing in this line: QSyntaxHighlighter keeps
		// its text, so it highlights the line.
		m_budgetedRun = isLarge();
		m_runBlocks = 0;
		m_runClock.start();
		rehighlightBlock(block);
		m_budgetedRun = false;
		return block.userState();
	}
	// Straight to the line's layout; the caller marks the whole slice dirty
	// once, so the editor lays out only the lines it shows.
	const QString text = block.text();
	const int state = scanBlock(text, previousState);
	if (!m_diagnosticsByLine.isEmpty()) {
		markDiagnostics(block.blockNumber() + 1, static_cast<int>(text.size()));
	}
	markCharacters(text);
	layout->setFormats(roleRanges(static_cast<int>(text.size())));
	block.setUserState(state);
	return state;
}

void StudioSyntaxHighlighter::deferBlock(const QTextBlock& block)
{
	if (m_sweepActive && block.position() >= m_sweepNext.position()) {
		return;
	}
	QTextDocument* text = document();
	if (!m_resumeActive) {
		if (m_resumeFrom.isNull() || m_resumeUntil.isNull() || m_resumeFrom.document() != text) {
			m_resumeFrom = QTextCursor(text);
			m_resumeUntil = QTextCursor(text);
		}
		m_resumeFrom.setPosition(block.position());
		m_resumeUntil.setPosition(block.position());
		m_resumeActive = true;
	} else if (block.position() < m_resumeFrom.position()) {
		m_resumeFrom.setPosition(block.position());
	} else if (block.position() > m_resumeUntil.position()) {
		m_resumeUntil.setPosition(block.position());
	}
	scheduleSlice();
}

void StudioSyntaxHighlighter::beginEditRun()
{
	m_budgetedRun = isLarge();
	m_runBlocks = 0;
	if (m_budgetedRun) {
		m_runClock.start();
	}
}

void StudioSyntaxHighlighter::endEditRun()
{
	m_budgetedRun = false;
}

void StudioSyntaxHighlighter::runSlice(qint64 budgetNs)
{
	QTextDocument* text = document();
	if (!text) {
		stopSweep();
		m_resumeActive = false;
		refreshWork();
		return;
	}
	QElapsedTimer clock;
	clock.start();
	highlightVisibleBlocks(budgetNs, clock);

	// What edits left: from the first such line through the last, then on
	// while each line ends in a different state than before.
	if (m_resumeActive) {
		QTextBlock block = text->findBlock(m_resumeFrom.position());
		const int until = m_resumeUntil.position();
		int previousState = block.previous().isValid() ? block.previous().userState() : -1;
		const int dirtyFrom = block.isValid() ? block.position() : 0;
		int dirtyTo = dirtyFrom;
		while (block.isValid()) {
			if (m_sweepActive && block.position() >= m_sweepNext.position()) {
				m_resumeActive = false;
				break;
			}
			const int before = block.userState();
			const int after = highlightDirectly(block, previousState);
			dirtyTo = block.position() + block.length();
			const bool pastEdits = block.position() >= until;
			previousState = after;
			block = block.next();
			if (pastEdits && after == before) {
				m_resumeActive = false;
				break;
			}
			if (clock.nsecsElapsed() > budgetNs) {
				break;
			}
		}
		if (!block.isValid()) {
			m_resumeActive = false;
		} else if (m_resumeActive) {
			m_resumeFrom.setPosition(block.position());
		}
		if (dirtyTo > dirtyFrom) {
			text->markContentsDirty(dirtyFrom, dirtyTo - dirtyFrom);
		}
	}

	// The pass from the top.
	if (m_sweepActive && clock.nsecsElapsed() < budgetNs) {
		QTextBlock block = text->findBlock(m_sweepNext.position());
		int previousState = block.previous().isValid() ? block.previous().userState() : -1;
		const int dirtyFrom = block.isValid() ? block.position() : 0;
		int dirtyTo = dirtyFrom;
		while (block.isValid()) {
			previousState = highlightDirectly(block, previousState);
			dirtyTo = block.position() + block.length();
			++m_sweepDone;
			block = block.next();
			if (clock.nsecsElapsed() > budgetNs) {
				break;
			}
		}
		if (block.isValid()) {
			m_sweepNext.setPosition(block.position());
		} else {
			stopSweep();
		}
		if (dirtyTo > dirtyFrom) {
			text->markContentsDirty(dirtyFrom, dirtyTo - dirtyFrom);
		}
	}
	refreshWork();
	if (highlightPending()) {
		scheduleSlice();
	}
}

void StudioSyntaxHighlighter::refreshWork()
{
	WorkTracker& tracker = studioWorkTracker();
	if (!highlightPending()) {
		if (m_workToken != 0) {
			tracker.end(m_workToken);
			m_workToken = 0;
		}
		m_workClock.invalidate();
		return;
	}
	if (!m_workClock.isValid()) {
		m_workClock.start();
	}
	const OperationProgress progress = m_sweepActive ? OperationProgress {std::min(m_sweepDone, m_sweepTotal), std::max(1, m_sweepTotal)} : OperationProgress {};
	const qint64 elapsed = m_workClock.elapsed();
	// The pass from the top always shows; what an edit left only once it
	// takes a moment, so typing does not flicker the activity ring.
	if (m_workToken == 0 && (m_sweepActive || elapsed >= kProgressIntervalMs)) {
		m_workToken = tracker.begin(tr("Highlighting code"), progress);
		m_lastProgressMs = elapsed;
	} else if (m_workToken != 0 && elapsed - m_lastProgressMs >= kProgressIntervalMs) {
		tracker.setProgress(m_workToken, progress);
		m_lastProgressMs = elapsed;
	}
}

} // namespace slopstudio
