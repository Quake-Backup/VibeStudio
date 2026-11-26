#include "core/advanced_studio.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <algorithm>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << message << "\n";
		return false;
	}
	return true;
}

bool writeText(const QString& path, const QString& text)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	file.write(text.toUtf8());
	return true;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temporary directory should be valid")) {
		return EXIT_FAILURE;
	}

	bool ok = true;
	const QString shaderText = QStringLiteral(
		"textures/base/wall\n"
		"{\n"
		"\tqer_editorimage textures/base/wall_editor\n"
		"\t{\n"
		"\t\tmap textures/base/wall\n"
		"\t\trgbGen identity\n"
		"\t}\n"
		"\t{\n"
		"\t\tmap textures/base/glow\n"
		"\t\tblendFunc GL_ONE GL_ONE\n"
		"\t}\n"
		"}\n");
	const QString shaderPath = QDir(temp.path()).filePath(QStringLiteral("scripts/test.shader"));
	ok &= expect(writeText(shaderPath, shaderText), "shader fixture should write");
	ShaderDocument shader;
	QString error;
	ok &= expect(loadShaderScript(shaderPath, &shader, &error), "shader should load");
	ok &= expect(shader.shaders.size() == 1, "one shader should parse");
	ok &= expect(shader.shaders.first().stages.size() == 2, "two shader stages should parse");
	ok &= expect(shaderGraphLines(shader).join('\n').contains(QStringLiteral("textures/base/glow")), "shader graph should list texture dependencies");
	ok &= expect(setShaderStageDirective(&shader, QStringLiteral("textures/base/wall"), 1, QStringLiteral("blendFunc"), QStringLiteral("GL_DST_COLOR GL_ZERO"), &error), "shader stage directive should edit");
	ok &= expect(shaderDocumentText(shader).contains(QStringLiteral("GL_DST_COLOR GL_ZERO")), "shader round-trip text should include edit");

	const QString packageRoot = QDir(temp.path()).filePath(QStringLiteral("baseq3"));
	ok &= expect(writeText(QDir(packageRoot).filePath(QStringLiteral("textures/base/wall.tga")), QStringLiteral("placeholder")), "package texture should write");
	QStringList validationWarnings;
	const QVector<ShaderReferenceValidation> validation = validateShaderReferences(shader, {packageRoot}, &validationWarnings);
	const bool foundWall = std::any_of(validation.cbegin(), validation.cend(), [](const ShaderReferenceValidation& result) {
		return result.textureReference == QStringLiteral("textures/base/wall") && result.found;
	});
	ok &= expect(foundWall, "shader reference validation should find mounted package texture");
	const ShaderSaveReport shaderSave = saveShaderScriptAs(shader, QDir(temp.path()).filePath(QStringLiteral("out/test-edited.shader")), false, false);
	ok &= expect(shaderSave.succeeded(), "shader save-as should succeed");

	SpriteWorkflowRequest doomSprite;
	doomSprite.engineFamily = QStringLiteral("doom");
	doomSprite.spriteName = QStringLiteral("TROO");
	doomSprite.frameCount = 2;
	doomSprite.rotations = 8;
	const SpriteWorkflowPlan doomPlan = buildSpriteWorkflowPlan(doomSprite);
	ok &= expect(doomPlan.frames.size() == 16, "doom sprite plan should include frame/rotation lumps");
	ok &= expect(doomPlan.sequenceLines.join('\n').contains(QStringLiteral("TROOA1")), "doom sprite naming should include lump names");

	SpriteWorkflowRequest quakeSprite;
	quakeSprite.engineFamily = QStringLiteral("quake");
	quakeSprite.spriteName = QStringLiteral("torch");
	quakeSprite.frameCount = 3;
	const SpriteWorkflowPlan quakePlan = buildSpriteWorkflowPlan(quakeSprite);
	ok &= expect(quakePlan.frames.size() == 3, "quake sprite plan should include frame sequence");
	ok &= expect(quakePlan.stagingLines.join('\n').contains(QStringLiteral(".spr")), "quake sprite plan should stage spr manifest");

	const QString projectRoot = QDir(temp.path()).filePath(QStringLiteral("project"));
	ok &= expect(writeText(QDir(projectRoot).filePath(QStringLiteral("progs/monster.qc")), QStringLiteral("void monster_spawn() {\n\t// TODO test\n}\n")), "code fixture should write");
	ok &= expect(writeText(QDir(projectRoot).filePath(QStringLiteral("progs/progs.src")), QStringLiteral("../progs.dat\nmonster.qc\n")), "progs.src fixture should write");
	ok &= expect(writeText(QDir(projectRoot).filePath(QStringLiteral("scripts/local.shader")), shaderText), "shader source fixture should write");
	CodeWorkspaceIndexRequest indexRequest;
	indexRequest.rootPath = projectRoot;
	indexRequest.symbolQuery = QStringLiteral("monster");
	const CodeWorkspaceIndex codeIndex = indexCodeWorkspace(indexRequest);
	ok &= expect(codeIndex.files.size() >= 2, "code index should scan source files");
	ok &= expect(!codeIndex.symbols.isEmpty(), "code index should find symbols");
	ok &= expect(!codeIndex.languageHooks.isEmpty(), "language service hooks should be described");
	// The index lists the files that build the code, and invents no launch
	// advice. This replaces the old expectations that every index listed every
	// map compiler profile as a "build task" and three fixed launch sentences.
	ok &= expect(codeIndex.buildEntryPoints.size() == 1 && codeIndex.buildEntryPoints.first().kind == QStringLiteral("progs-src")
			&& codeIndex.buildTaskLines.size() == 1 && codeIndex.buildTaskLines.first().startsWith(QStringLiteral("progs/progs.src")),
		"the index should list a progs.src as the project's build entry point");
	ok &= expect(codeIndex.launchProfileLines.isEmpty(), "the index should not invent launch profiles");
	bool taskMarker = false;
	for (const CodeDiagnostic& diagnostic : codeIndex.diagnostics) {
		taskMarker |= diagnostic.source == QStringLiteral("task") && diagnostic.line == 2 && diagnostic.column == 5;
	}
	ok &= expect(taskMarker, "a TODO in a comment should be a task marker at its line and column");
	bool hookListsFgd = false;
	for (const LanguageServiceHook& hook : codeIndex.languageHooks) {
		hookListsFgd |= hook.languageId == QStringLiteral("entity-definition") && hook.extensions.contains(QStringLiteral("fgd"));
		ok &= expect(!hook.capabilities.join(QLatin1Char(' ')).contains(QStringLiteral("handoff")), "no language hook should claim a build handoff");
	}
	ok &= expect(hookListsFgd, "the entity-definition hook should list .fgd");

	const auto symbolNamed = [](const QVector<CodeSymbol>& symbols, const QString& name) {
		for (const CodeSymbol& symbol : symbols) {
			if (symbol.name == name) {
				return symbol;
			}
		}
		return CodeSymbol();
	};
	const auto count = [](const QVector<CodeSymbol>& symbols, const QString& name) {
		return std::count_if(symbols.cbegin(), symbols.cend(), [&name](const CodeSymbol& symbol) { return symbol.name == name; });
	};

	// One file's symbols, for the outline, Go to Symbol and Go to Definition.
	// QuakeC: functions, and now fields too. This replaces the old expectation
	// (`quakeC.size() == 2`) that pinned `.float health;` as no symbol.
	const QVector<CodeSymbol> quakeC = codeSymbolsInText(QStringLiteral("progs/ai.qc"),
		QStringLiteral("float() visible = { return 1; };\nvoid(entity targ) ai_face = {\n};\n.float health;\n"));
	ok &= expect(quakeC.size() == 3 && quakeC.at(0).name == QStringLiteral("visible") && quakeC.at(1).name == QStringLiteral("ai_face")
			&& quakeC.at(1).line == 2 && quakeC.at(1).kind == QStringLiteral("function") && quakeC.at(1).signature == QStringLiteral("void(entity targ) ai_face")
			&& quakeC.at(2).name == QStringLiteral("health") && quakeC.at(2).kind == QStringLiteral("field"),
		"QuakeC function definitions should be found by the name after their signature, and fields by theirs");

	// A defs.qc covers every declaration form.
	const QString defsText = QStringLiteral(
		"// The entity the code runs on.\n"
		"entity self;\n"
		"float FL_FLY = 1;\n"
		"float TRUE = 1, FALSE = 0;\n"
		"var float teamplay;\n"
		"vector VEC_ORIGIN = '0 0 0';\n"
		".float health; // hit points\n"
		".vector origin;\n"
		".void() think;\n"
		".void(entity attacker, float damage) th_pain;\n"
		"void(vector ang) makevectors = #1;\n"
		"float(float v) rint\t= #36;\n"
		"void() SUB_Remove;\n"
		"$frame stand1 stand2 stand3\n"
		"/*QUAKED monster_ogre (1 0 0) (-32 -32 -24) (32 32 64) Ambush\n"
		"A big ogre.\n"
		"*/\n"
		"void() monster_ogre =\n"
		"{\n"
		"\tlocal entity e;\n"
		"\tbprint(\"model loaded {\\n\");\n"
		"\tif (visible(self.enemy)) { think = SUB_Remove; }\n"
		"};\n"
		"void() ogre_stand1 =[ $stand1, ogre_stand2 ] {};\n"
		"/* the model name is not a symbol: model \"progs/ogre.mdl\" */\n");
	const QVector<CodeSymbol> defs = codeSymbolsInText(QStringLiteral("progs/defs.qc"), defsText);
	const CodeSymbol self = symbolNamed(defs, QStringLiteral("self"));
	ok &= expect(self.kind == QStringLiteral("global") && self.line == 2 && self.column == 8 && self.documentation == QStringLiteral("The entity the code runs on."),
		"a QuakeC global should carry its line, column and the comment above it");
	ok &= expect(symbolNamed(defs, QStringLiteral("FL_FLY")).kind == QStringLiteral("constant") && symbolNamed(defs, QStringLiteral("FL_FLY")).signature == QStringLiteral("float FL_FLY = 1"),
		"an initialised QuakeC global should be a constant with its value");
	ok &= expect(symbolNamed(defs, QStringLiteral("FALSE")).kind == QStringLiteral("constant") && symbolNamed(defs, QStringLiteral("teamplay")).kind == QStringLiteral("global")
			&& symbolNamed(defs, QStringLiteral("VEC_ORIGIN")).kind == QStringLiteral("constant"),
		"each name of a declaration list, var globals and vector constants should be found");
	ok &= expect(symbolNamed(defs, QStringLiteral("health")).kind == QStringLiteral("field") && symbolNamed(defs, QStringLiteral("health")).documentation == QStringLiteral("hit points")
			&& symbolNamed(defs, QStringLiteral("think")).kind == QStringLiteral("field") && symbolNamed(defs, QStringLiteral("th_pain")).signature == QStringLiteral(".void(entity attacker, float damage) th_pain"),
		"QuakeC fields, function fields and a trailing comment should be read");
	ok &= expect(symbolNamed(defs, QStringLiteral("makevectors")).kind == QStringLiteral("builtin") && symbolNamed(defs, QStringLiteral("makevectors")).builtinNumber == 1
			&& symbolNamed(defs, QStringLiteral("rint")).builtinNumber == 36,
		"QuakeC builtins should carry their numbers");
	ok &= expect(symbolNamed(defs, QStringLiteral("SUB_Remove")).kind == QStringLiteral("prototype"), "a QuakeC forward declaration should be a prototype");
	ok &= expect(symbolNamed(defs, QStringLiteral("stand2")).kind == QStringLiteral("frame") && symbolNamed(defs, QStringLiteral("stand2")).line == 14,
		"$frame names should be frame macros");
	const CodeSymbol ogre = symbolNamed(defs, QStringLiteral("monster_ogre"));
	ok &= expect(count(defs, QStringLiteral("monster_ogre")) == 1 && ogre.kind == QStringLiteral("function") && ogre.documentation.startsWith(QStringLiteral("QUAKED monster_ogre")),
		"a spawn function should be one symbol documented by its QUAKED comment, not a second definition");
	ok &= expect(symbolNamed(defs, QStringLiteral("ogre_stand1")).kind == QStringLiteral("function"), "an old-style frame function should be a function");
	ok &= expect(count(defs, QStringLiteral("visible")) == 0 && count(defs, QStringLiteral("loaded")) == 0 && count(defs, QStringLiteral("progs/ogre.mdl")) == 0
			&& count(defs, QStringLiteral("e")) == 0 && count(defs, QStringLiteral("name")) == 0,
		"calls, locals, strings and comments should give no symbols");
	// A function still being typed (its brace not yet closed) hides neither
	// itself nor what follows, and its locals stay out.
	const QVector<CodeSymbol> typing = codeSymbolsInText(QStringLiteral("progs/typing.qc"),
		QStringLiteral("void() first = {\n\tlocal float x;\n\tif (x) {\nvoid() second = {\n};\n"));
	ok &= expect(count(typing, QStringLiteral("first")) == 1 && count(typing, QStringLiteral("second")) == 1 && count(typing, QStringLiteral("x")) == 0,
		"an unclosed body should end before the next declaration at the left margin");

	// C: macros, types, members, enum constants, globals, prototypes, and a
	// function whose signature spans lines; nothing from #if lines or bodies.
	const QString cText = QStringLiteral(
		"#define MAX_CLIENTS 64\n"
		"#if defined(MISSIONPACK)\n"
		"#endif\n"
		"typedef struct gentity_s gentity_t;\n"
		"/* An entity. */\n"
		"struct gentity_s {\n"
		"\tint health;\n"
		"\tvoid (*think)(gentity_t *self);\n"
		"};\n"
		"typedef enum {\n"
		"\tMOD_UNKNOWN,\n"
		"\tMOD_ROCKET = 4\n"
		"} meansOfDeath_t;\n"
		"level_locals_t level;\n"
		"gentity_t g_entities[MAX_CLIENTS], *g_first;\n"
		"extern vmCvar_t g_gametype;\n"
		"static const char *names[] = { \"a{\", \"b\" };\n"
		"void G_Free( gentity_t *ent );\n"
		"void G_Damage( gentity_t *targ,\n"
		"\tvec3_t dir, int damage ) {\n"
		"\tif ( G_CheckSomething( targ )\n"
		"\t\t&& damage ) {\n"
		"\t\tc = '{';\n"
		"\t}\n"
		"}\n");
	const QVector<CodeSymbol> c = codeSymbolsInText(QStringLiteral("code/game/g_local.c"), cText);
	ok &= expect(symbolNamed(c, QStringLiteral("MAX_CLIENTS")).kind == QStringLiteral("macro") && symbolNamed(c, QStringLiteral("MAX_CLIENTS")).signature == QStringLiteral("#define MAX_CLIENTS 64"),
		"a #define should be a macro with its definition");
	ok &= expect(count(c, QStringLiteral("defined")) == 0 && count(c, QStringLiteral("G_CheckSomething")) == 0 && count(c, QStringLiteral("c")) == 0,
		"#if lines and function bodies should give no symbols");
	ok &= expect(symbolNamed(c, QStringLiteral("gentity_t")).kind == QStringLiteral("type") && symbolNamed(c, QStringLiteral("gentity_s")).kind == QStringLiteral("type")
			&& symbolNamed(c, QStringLiteral("gentity_s")).documentation == QStringLiteral("An entity."),
		"typedefs and struct tags should be types");
	ok &= expect(symbolNamed(c, QStringLiteral("health")).kind == QStringLiteral("member") && symbolNamed(c, QStringLiteral("health")).container == QStringLiteral("gentity_s")
			&& symbolNamed(c, QStringLiteral("think")).kind == QStringLiteral("member"),
		"struct members, function pointers included, should name their struct");
	ok &= expect(symbolNamed(c, QStringLiteral("MOD_ROCKET")).kind == QStringLiteral("constant") && symbolNamed(c, QStringLiteral("MOD_ROCKET")).container == QStringLiteral("meansOfDeath_t")
			&& symbolNamed(c, QStringLiteral("meansOfDeath_t")).kind == QStringLiteral("type"),
		"enum members should be constants of the typedef that names the enum");
	ok &= expect(symbolNamed(c, QStringLiteral("level")).kind == QStringLiteral("global") && symbolNamed(c, QStringLiteral("g_entities")).kind == QStringLiteral("global")
			&& symbolNamed(c, QStringLiteral("g_first")).signature == QStringLiteral("gentity_t *g_first") && symbolNamed(c, QStringLiteral("names")).kind == QStringLiteral("global")
			&& symbolNamed(c, QStringLiteral("g_gametype")).kind == QStringLiteral("declaration"),
		"globals, arrays, initialised arrays and extern declarations should be found");
	ok &= expect(symbolNamed(c, QStringLiteral("G_Free")).kind == QStringLiteral("prototype"), "a C prototype should be a prototype");
	const CodeSymbol damage = symbolNamed(c, QStringLiteral("G_Damage"));
	ok &= expect(damage.kind == QStringLiteral("function") && damage.line == 19 && damage.signature == QStringLiteral("void G_Damage( gentity_t *targ, vec3_t dir, int damage )"),
		"a function whose parameters span lines should be found with its whole signature");

	// Ranking: the definition comes first, a prototype last.
	int best = 0;
	const QVector<CodeSymbol> ranked = rankedCodeDefinitions({symbolNamed(c, QStringLiteral("G_Free")), damage, symbolNamed(c, QStringLiteral("gentity_t"))}, &best);
	ok &= expect(ranked.first().name == QStringLiteral("G_Damage") && ranked.last().kind == QStringLiteral("prototype") && best == 1,
		"ranking should put a definition first and a prototype last");
	ok &= expect(codeSymbolDefinitionRank(QStringLiteral("entity class")) < codeSymbolDefinitionRank(QStringLiteral("base class"))
			&& codeSymbolDefinitionRank(QStringLiteral("builtin")) < codeSymbolDefinitionRank(QStringLiteral("field")),
		"entity classes should rank above base classes, builtins above fields");
	ok &= expect(codeSymbolKindLabel(QStringLiteral("entity class")) == QStringLiteral("Entity class") && codeSymbolKindLabel(QStringLiteral("frame")) == QStringLiteral("Frame macro"),
		"kind ids should have words for display");

	const QVector<CodeSymbol> def = codeSymbolsInText(QStringLiteral("defs/quake.def"),
		QStringLiteral("/*QUAKED light (0 1 0) (-8 -8 -8) (8 8 8) START_OFF\nA light.\n*/\n"));
	ok &= expect(def.size() == 1 && def.first().name == QStringLiteral("light") && def.first().kind == QStringLiteral("entity class")
			&& def.first().documentation.contains(QStringLiteral("A light.")),
		"A QUAKED comment should read as an entity class documented by its text");
	// FGD: a base class is not a placeable entity class. This replaces the old
	// expectation that listed both as entity classes.
	const QVector<CodeSymbol> fgd = codeSymbolsInText(QStringLiteral("defs/game.fgd"),
		QStringLiteral("@BaseClass = Targetname [ targetname(target_source) ]\n@PointClass base(Targetname)\n\tsize(-16 -16 -24, 16 16 32) = info_player_start : \"Player start\" []\n"));
	ok &= expect(fgd.size() == 2 && fgd.at(0).kind == QStringLiteral("base class") && fgd.at(1).name == QStringLiteral("info_player_start")
			&& fgd.at(1).kind == QStringLiteral("entity class") && fgd.at(1).documentation == QStringLiteral("Player start"),
		"FGD classes should be found by name, a header may span lines, and base classes should be told apart");
	// Only a name at file scope followed by '{' is a shader: no stage keywords.
	const QString busyShader = shaderText + QStringLiteral("textures/base/portal\n{\n\tportal\n\tnopicmip\n\t{\n\t\tdepthWrite\n\t\tdetail\n\t}\n}\n");
	const QVector<CodeSymbol> shaders = codeSymbolsInText(QStringLiteral("scripts/local.shader"), busyShader);
	ok &= expect(shaders.size() == 2 && shaders.first().kind == QStringLiteral("shader") && shaders.at(1).name == QStringLiteral("textures/base/portal"),
		"Shader names, and nothing inside their bodies, should be symbols of a .shader file");

	// ZDoom scripts, configs, menus and ACS.
	const QVector<CodeSymbol> decorate = codeSymbolsInText(QStringLiteral("DECORATE"),
		QStringLiteral("actor PlasmaZombie : ZombieMan replaces ZombieMan 3004\n{\n\tStates\n\t{\n\tMissile:\n\t\tPOSS F 8 A_CustomMissile(\"PlasmaBall\", 32, 0, 0)\n\t\tGoto See\n\t}\n}\n"));
	ok &= expect(decorate.size() == 1 && decorate.first().kind == QStringLiteral("class") && decorate.first().name == QStringLiteral("PlasmaZombie")
			&& decorate.first().column == 7 && decorate.first().signature == QStringLiteral("actor PlasmaZombie : ZombieMan replaces ZombieMan 3004"),
		"a DECORATE actor should be one class symbol, and its state calls none");
	const QVector<CodeSymbol> zscript = codeSymbolsInText(QStringLiteral("zscript/monsters.zs"),
		QStringLiteral("class FireImp : DoomImp\n{\n\tvoid A_Burn() { A_StartSound(\"imp/burn\"); }\n}\n"));
	ok &= expect(zscript.size() == 1 && zscript.first().kind == QStringLiteral("class") && zscript.first().name == QStringLiteral("FireImp"),
		"a ZScript class should be a class symbol");
	const QVector<CodeSymbol> sndinfo = codeSymbolsInText(QStringLiteral("SNDINFO.txt"), QStringLiteral("imp/burn dsburn\n"));
	ok &= expect(sndinfo.size() == 1 && sndinfo.first().kind == QStringLiteral("sound") && sndinfo.first().name == QStringLiteral("imp/burn"),
		"a SNDINFO definition should be a sound symbol");
	const QVector<CodeSymbol> config = codeSymbolsInText(QStringLiteral("baseq3/autoexec.cfg"),
		QStringLiteral("// zoom in\nalias +zoom \"fov 30\"\nseta cg_fov \"90\"\nbind k \"echo {\"\n"));
	ok &= expect(config.size() == 2 && config.first().kind == QStringLiteral("alias") && config.first().name == QStringLiteral("+zoom") && config.first().documentation == QStringLiteral("zoom in")
			&& config.at(1).kind == QStringLiteral("cvar") && config.at(1).name == QStringLiteral("cg_fov") && config.at(1).column == 6,
		"config aliases and cvars should be symbols");
	const QVector<CodeSymbol> menu = codeSymbolsInText(QStringLiteral("ui/main.menu"),
		QStringLiteral("#include \"ui/menudef.h\"\n{\n\tmenuDef {\n\t\tname \"main\"\n\t\titemDef {\n\t\t\tname play\n\t\t}\n\t}\n}\n"));
	ok &= expect(menu.size() == 2 && menu.first().kind == QStringLiteral("menu") && menu.first().name == QStringLiteral("main")
			&& menu.at(1).kind == QStringLiteral("menu item") && menu.at(1).name == QStringLiteral("play") && menu.at(1).container == QStringLiteral("main"),
		"Quake III menus and their items should be symbols");
	const QVector<CodeSymbol> acs = codeSymbolsInText(QStringLiteral("acs/map01.acs"),
		QStringLiteral("#include \"zcommon.acs\"\n#define DOOR_TAG 3\nint counter;\nscript 1 OPEN\n{\n\tPrint(s:\"hello\");\n}\nfunction void Open(int tag)\n{\n}\n"));
	ok &= expect(symbolNamed(acs, QStringLiteral("DOOR_TAG")).kind == QStringLiteral("macro") && symbolNamed(acs, QStringLiteral("counter")).kind == QStringLiteral("global")
			&& symbolNamed(acs, QStringLiteral("1")).kind == QStringLiteral("script") && symbolNamed(acs, QStringLiteral("Open")).kind == QStringLiteral("function")
			&& count(acs, QStringLiteral("Print")) == 0,
		"ACS macros, globals, scripts and functions should be symbols");
	// Doom 3: script namespaces, objects, methods, events; GUI windows.
	const QVector<CodeSymbol> idScript = codeSymbolsInText(QStringLiteral("script/ai_monster.script"),
		QStringLiteral("namespace map_test {\n\tfloat counter;\n\tvoid main() {\n\t\tsys.wait(1);\n\t}\n}\n"
					   "object monster_base : ai {\n\tfloat health;\n\tvoid init();\n};\n"
					   "void monster_base::init() {\n\tvector v = '0 0 1';\n}\n"
					   "scriptEvent float getHealth();\n"));
	ok &= expect(symbolNamed(idScript, QStringLiteral("map_test")).kind == QStringLiteral("namespace") && symbolNamed(idScript, QStringLiteral("counter")).container == QStringLiteral("map_test")
			&& symbolNamed(idScript, QStringLiteral("main")).kind == QStringLiteral("function") && symbolNamed(idScript, QStringLiteral("monster_base")).kind == QStringLiteral("object")
			&& symbolNamed(idScript, QStringLiteral("health")).kind == QStringLiteral("field") && symbolNamed(idScript, QStringLiteral("health")).container == QStringLiteral("monster_base")
			&& symbolNamed(idScript, QStringLiteral("getHealth")).kind == QStringLiteral("event") && count(idScript, QStringLiteral("wait")) == 0,
		"Doom 3 script namespaces, objects, fields, functions and events should be symbols");
	bool method = false;
	for (const CodeSymbol& symbol : idScript) {
		method |= symbol.name == QStringLiteral("init") && symbol.kind == QStringLiteral("function") && symbol.container == QStringLiteral("monster_base");
	}
	ok &= expect(method, "a Doom 3 method defined outside its object should name the object");
	const QVector<CodeSymbol> gui = codeSymbolsInText(QStringLiteral("guis/hud.gui"),
		QStringLiteral("windowDef Desktop {\n\trect 0, 0, 640, 480\n\twindowDef Health {\n\t\tonTime 0 { set \"text\" \"100\"; }\n\t}\n\tonAction { }\n}\n"));
	ok &= expect(gui.size() == 2 && gui.first().name == QStringLiteral("Desktop") && gui.at(1).name == QStringLiteral("Health") && gui.at(1).container == QStringLiteral("Desktop"),
		"Doom 3 GUI windows should nest, and event blocks should not be symbols");

	// The editor's checks, as Problems and `code check` run them: a brace in
	// a string or a comment is not counted, and a real one still is.
	const QVector<CodeDiagnostic> clean = codeTextDiagnostics(QString(), QStringLiteral("progs/strings.qc"),
		QStringLiteral("void() f = {\n\tbprint(\"{\");\n\t// }\n\tlocal vector v = '0 0 1';\n};\n"));
	ok &= expect(clean.isEmpty(), "a QuakeC brace in a string or a comment should not unbalance the file");
	const QVector<CodeDiagnostic> open = codeTextDiagnostics(QString(), QStringLiteral("progs/open.qc"), QStringLiteral("void() f = {\n\tbprint(\"x\");\n"));
	ok &= expect(open.size() == 1 && open.first().line == 1 && open.first().column == 12 && open.first().source == QStringLiteral("check"),
		"a block that is never closed should be reported at its brace");
	const QVector<CodeDiagnostic> tasks = codeTextDiagnostics(QString(), QStringLiteral("progs/tasks.qc"),
		QStringLiteral("// TODO: fix\n// mastodon todos\nstring s = \"TODO\";\n"), true);
	ok &= expect(tasks.size() == 1 && tasks.first().source == QStringLiteral("task") && tasks.first().line == 1 && tasks.first().column == 4,
		"only a TODO word in a comment should be a task marker");

	const QString extensionRoot = QDir(temp.path()).filePath(QStringLiteral("extensions/sample"));
	const QString manifestPath = QDir(extensionRoot).filePath(QStringLiteral("slopstudio.extension.json"));
	const QString manifestText = QStringLiteral(
		"{\n"
		"  \"schemaVersion\": 1,\n"
		"  \"id\": \"sample-tools\",\n"
		"  \"displayName\": \"Sample Tools\",\n"
		"  \"version\": \"1.0.0\",\n"
		"  \"trustLevel\": \"workspace\",\n"
		"  \"sandbox\": \"staged-files\",\n"
		"  \"capabilities\": [\"shader\", \"sprite\"],\n"
		"  \"commands\": [{\n"
		"    \"id\": \"make-file\",\n"
		"    \"displayName\": \"Make File\",\n"
		"    \"program\": \"echo\",\n"
		"    \"arguments\": [\"generated\"],\n"
		"    \"generatedFiles\": [{\"virtualPath\": \"scripts/generated.shader\", \"summary\": \"Generated shader\"}]\n"
		"  }]\n"
		"}\n");
	ok &= expect(writeText(manifestPath, manifestText), "extension manifest should write");
	ExtensionManifest extension;
	ok &= expect(loadExtensionManifest(manifestPath, &extension, &error), "extension manifest should load");
	ok &= expect(extension.commands.size() == 1, "extension command should parse");
	const ExtensionDiscoveryResult discovery = discoverExtensions({QDir(temp.path()).filePath(QStringLiteral("extensions"))});
	ok &= expect(discovery.manifests.size() == 1, "extension discovery should find manifest");
	const ExtensionCommandPlan commandPlan = buildExtensionCommandPlan(extension, QStringLiteral("make-file"), {}, true, false);
	ok &= expect(commandPlan.stagingLines.join('\n').contains(QStringLiteral("scripts/generated.shader")), "extension generated files should be staged");

	AiAutomationPreferences preferences;
	const AiWorkflowResult shaderProposal = promptToShaderScaffoldAiExperiment(QStringLiteral("glowing gothic wall"), preferences);
	ok &= expect(shaderProposal.reviewableText.contains(QStringLiteral("blendFunc")), "prompt-to-shader should produce shader text");
	const AiWorkflowResult entityProposal = promptToEntityDefinitionAiExperiment(QStringLiteral("trigger that starts a lift"), preferences);
	ok &= expect(entityProposal.reviewableText.contains(QStringLiteral("classname")), "prompt-to-entity should produce entity text");
	const AiWorkflowResult packageProposal = promptToPackageValidationPlanAiExperiment(QStringLiteral("validate release"), QStringLiteral("release.pk3"), preferences);
	ok &= expect(packageProposal.reviewableText.contains(QStringLiteral("package validate")), "prompt-to-package-validation should produce commands");
	const AiWorkflowResult conversionProposal = promptToBatchConversionRecipeAiExperiment(QStringLiteral("convert doom sprites"), preferences);
	ok &= expect(conversionProposal.reviewableText.contains(QStringLiteral("asset convert")), "prompt-to-batch-conversion should produce recipe");
	ok &= expect(aiProposalReviewSurfaceText(shaderProposal).contains(QStringLiteral("AI Proposal Review")), "AI review surface should include proposal sections");

	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
