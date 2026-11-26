// idTech4 entity definitions: the shared declaration reader, Doom 3 entityDef
// classes with DoomEdit's editor keys, def/*.def loading from folders and
// .pk4 packages with Doom 3's precedence, the built-in idTech4 catalogue, and
// idTech4 map validation. Every fixture is synthetic and written here.

#include "core/deflate.h"
#include "core/entity_builtin_idtech4.h"
#include "core/entity_definitions.h"
#include "core/game_installation.h"
#include "core/idtech4_decl.h"
#include "core/level_idtech4.h"
#include "core/level_map.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QVector>

#include <iostream>

using namespace slopstudio;

namespace {

int failures = 0;

bool expect(bool value, const char* message, const QString& detail = {})
{
	if (!value) {
		++failures;
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << ": " << detail.toUtf8().constData();
		}
		std::cerr << '\n';
	}
	return value;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
		return false;
	}
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

void appendLe16(QByteArray* data, quint16 value)
{
	data->append(static_cast<char>(value & 0xff));
	data->append(static_cast<char>((value >> 8) & 0xff));
}

void appendLe32(QByteArray* data, quint32 value)
{
	appendLe16(data, static_cast<quint16>(value & 0xffff));
	appendLe16(data, static_cast<quint16>(value >> 16));
}

// A stored (uncompressed) zip: PKWARE APPNOTE.TXT 4.3.7 local file headers,
// 4.3.12 central directory headers and 4.3.16 end of central directory.
QByteArray storedZip(const QVector<QPair<QByteArray, QByteArray>>& files)
{
	QByteArray local;
	QByteArray central;
	for (const auto& [name, bytes] : files) {
		const quint32 crc = crc32Bytes(bytes);
		const auto offset = static_cast<quint32>(local.size());
		appendLe32(&local, 0x04034b50u);
		appendLe16(&local, 20);
		appendLe16(&local, 0);
		appendLe16(&local, 0);
		appendLe16(&local, 0);
		appendLe16(&local, 0x2a21);
		appendLe32(&local, crc);
		appendLe32(&local, static_cast<quint32>(bytes.size()));
		appendLe32(&local, static_cast<quint32>(bytes.size()));
		appendLe16(&local, static_cast<quint16>(name.size()));
		appendLe16(&local, 0);
		local.append(name);
		local.append(bytes);

		appendLe32(&central, 0x02014b50u);
		appendLe16(&central, 20);
		appendLe16(&central, 20);
		appendLe16(&central, 0);
		appendLe16(&central, 0);
		appendLe16(&central, 0);
		appendLe16(&central, 0x2a21);
		appendLe32(&central, crc);
		appendLe32(&central, static_cast<quint32>(bytes.size()));
		appendLe32(&central, static_cast<quint32>(bytes.size()));
		appendLe16(&central, static_cast<quint16>(name.size()));
		appendLe16(&central, 0);
		appendLe16(&central, 0);
		appendLe16(&central, 0);
		appendLe16(&central, 0);
		appendLe32(&central, 0);
		appendLe32(&central, offset);
		central.append(name);
	}
	QByteArray zip = local;
	const auto centralOffset = static_cast<quint32>(zip.size());
	zip.append(central);
	appendLe32(&zip, 0x06054b50u);
	appendLe16(&zip, 0);
	appendLe16(&zip, 0);
	appendLe16(&zip, static_cast<quint16>(files.size()));
	appendLe16(&zip, static_cast<quint16>(files.size()));
	appendLe32(&zip, static_cast<quint32>(central.size()));
	appendLe32(&zip, centralOffset);
	appendLe16(&zip, 0);
	return zip;
}

bool hasWarning(const QStringList& warnings, const QString& part)
{
	for (const QString& warning : warnings) {
		if (warning.contains(part, Qt::CaseInsensitive)) {
			return true;
		}
	}
	return false;
}

const EntityClassDefinition* findClass(const EntityDefinitionCatalogue& catalogue, const QString& name)
{
	for (const EntityClassDefinition& definition : catalogue.classes) {
		if (definition.className.compare(name, Qt::CaseInsensitive) == 0) {
			return &definition;
		}
	}
	return nullptr;
}

EntityKeyDefinition keyOf(const EntityClassDefinition* definition, const QString& key, bool* found = nullptr)
{
	EntityKeyDefinition entry;
	const bool present = definition && definition->keyForName(key, &entry);
	if (found) {
		*found = present;
	}
	return entry;
}

// A Doom 3-style .def written for this test: entityDefs mixed with the other
// declaration types that share def/ files.
const char kDefs[] = R"DEF(// Synthetic declarations for SlopStudio's idTech4 entity definition test.
/* A block comment that mentions entityDef fake_in_comment { "a" "b" } */
model test_model {
	mesh	models/md5/test.md5mesh
	anim	idle models/md5/idle.md5anim {
		frame 1 sound_voice snd_test
	}
}

articulatedFigure test_af {
	settings {
		model test_model
	}
	body "torso" {
		joint "origin"
	}
}

entityDef base_mover {
	"editor_color"			"0 .5 .8"
	"editor_mins"			"?"
	"editor_maxs"			"?"
	"editor_usage"			"A mover base."
	"editor_float speed"	"Speed in units per second."
	"editor_snd snd_open"	"Sound when it opens."
	"speed"					"100"
	"spawnclass"			"idMover"
	"snd_open"				"door_open"
}

entityDef test_door {
	"inherit"				"base_mover"
	"editor_usage"			"A test door."
	"editor_usage1"			"Second line."
	"editor_bool locked"	"Starts locked."
	"editor_gui gui_panel"	"Panel GUI."
	"editor_var target"		"What it triggers."
	"editor_mover"			"1"
	"editor_material"		"textures/common/door_test"
	"speed"					"200"
	"speed"					"250"
	"spawnclass"			"idDoor"
	"scriptobject"			"door_script"
	"locked"				"0"
	"joined"				"multi" \
							"part"
	"path"					"textures\base\wall"
}

entityDef test_light {
	"editor_color"			"1 1 0"
	"editor_mins"			"-8 -8 -8"
	"editor_maxs"			"8 8 8"
	"editor_light"			"1"
	"editor_color _color"	"Colour of the light."
	"spawnclass"			"idLight"
	"light_radius"			"300 300 300"
	"_color"				"1 1 1"
	"model"					"models/lights/test.lwo"
}

entityDef damage_test {
	"damage"				"10"
	"kickDir"				"1 0 0"
}

entityDef hidden_thing {
	"editor_ignore"			"1"
	"editor_usage"			"Hidden from pickers."
	"spawnclass"			"idEntity"
}

entityDef invisible_base {
	"editor_visibility"		"hidden"
	"editor_usage"			"Hidden itself, not in its children."
	"spawnclass"			"idEntity"
}

entityDef visible_child {
	"inherit"				"invisible_base"
	"editor_mins"			"-4 -4 -4"
	"editor_maxs"			"4 4 4"
}

entityDef loop_a {
	"inherit"				"loop_b"
	"a"						"1"
	"editor_usage"			"A."
}

entityDef loop_b {
	"inherit"				"loop_a"
	"b"						"2"
}

entityDef chained {
	"inherit"				"test_door"
	"editor_usage"			"Chained."
}

entityDef multi_parent {
	"inherit"				"damage_test"
	"inherit2"				"test_light"
	"damage"				"20"
	"editor_usage"			"Two parents."
}

untyped_def {
	"editor_usage"			"An untyped declaration, which def/ reads as an entityDef."
	"editor_mins"			"?"
	"editor_maxs"			"?"
	"spawnclass"			"idStaticEntity"
}

entityDef bad_decl {
	editor_usage			"An unquoted key."
	"spawnclass"			"idEntity"
}

entityDef test_light {
	"spawnclass"			"idOther"
}

mapDef test_map {
	"name"					"Not an entity."
}
)DEF";

void testDeclReader()
{
	const IdTech4DeclTokens lexed = tokenizeIdTech4Decls(QStringLiteral("// c\n\"a\" \\ \"b\" /* x\n y */ word{\"\"}\n\"open"));
	expect(lexed.tokens.size() == 6, "the lexer reads six tokens", QString::number(lexed.tokens.size()));
	if (lexed.tokens.size() >= 6) {
		expect(lexed.tokens.at(0).text == QStringLiteral("ab") && lexed.tokens.at(0).quoted && lexed.tokens.at(0).line == 2, "a backslash joins two strings");
		expect(lexed.tokens.at(1).text == QStringLiteral("word") && !lexed.tokens.at(1).quoted && lexed.tokens.at(1).line == 3, "a bare word ends at a brace, after a block comment's lines");
		expect(lexed.tokens.at(2).text == QStringLiteral("{") && lexed.tokens.at(4).text == QStringLiteral("}"), "braces are their own tokens");
		expect(lexed.tokens.at(3).quoted && lexed.tokens.at(3).text.isEmpty() && !lexed.tokens.at(3).text.isNull(), "an empty string is a value, not a missing one");
	}
	bool unterminated = false;
	for (const IdTech4DeclProblem& problem : lexed.problems) {
		unterminated = unterminated || problem.kind == IdTech4DeclProblemKind::UnterminatedString;
	}
	expect(unterminated, "an unterminated string is reported");

	const IdTech4ParsedDeclFile file = parseIdTech4DeclFile(QString::fromUtf8(kDefs));
	int entityDefs = 0;
	for (const IdTech4ParsedDecl& decl : file.decls) {
		entityDefs += decl.isEntityDef() ? 1 : 0;
	}
	expect(entityDefs == 14, "the file holds fourteen entityDefs counting the untyped one and the repeated one", QString::number(entityDefs));
	expect(file.decls.size() == 17, "the model, articulatedFigure and mapDef declarations are found too", QString::number(file.decls.size()));

	const QVector<IdTech4EntityDecl> decls = idTech4EntityDecls(file, QStringLiteral("def/test.def"));
	const IdTech4EntityDecl* door = nullptr;
	const IdTech4EntityDecl* bad = nullptr;
	for (const IdTech4EntityDecl& decl : decls) {
		door = decl.name == QStringLiteral("test_door") ? &decl : door;
		bad = decl.name == QStringLiteral("bad_decl") ? &decl : bad;
	}
	if (expect(door != nullptr, "test_door is read")) {
		expect(door->value(QStringLiteral("speed")) == QStringLiteral("250") && door->repeatedKeys.contains(QStringLiteral("speed")), "a repeated key keeps the last value and is noted");
		expect(door->value(QStringLiteral("joined")) == QStringLiteral("multipart"), "strings joined by a backslash are one value");
		expect(door->value(QStringLiteral("path")) == QStringLiteral("textures\\base\\wall"), "a backslash inside a string is kept, as decls have no escapes");
		expect(door->value(QStringLiteral("classname")) == QStringLiteral("test_door"), "classname is the declaration's name");
		expect(door->value(QStringLiteral("missing")).isNull(), "a missing key reads as a null string");
	}
	if (expect(bad != nullptr, "bad_decl is read")) {
		expect(bad->defaulted && bad->problemToken == QStringLiteral("editor_usage"), "an unquoted key defaults the declaration, as Doom 3 does");
	}
	int firstLine = 0;
	expect(idTech4DeclTextLooksLikeDecls(QString::fromUtf8(kDefs), &firstLine) && firstLine == 3, "the text looks like declarations from line 3", QString::number(firstLine));
	expect(!idTech4DeclTextLooksLikeDecls(QStringLiteral("/*QUAKED light (0 1 0) (-8 -8 -8) (8 8 8)\n*/\n")), "a QUAKED block is not a declaration");
}

void testEntityDefClasses()
{
	const QByteArray bytes(kDefs);
	expect(detectEntityDefinitionFormat(QStringLiteral("def/test.def"), bytes) == EntityDefinitionFormat::Doom3EntityDef, "a .def of entityDefs is detected as Doom 3");
	expect(detectEntityDefinitionFormat(QStringLiteral("quake.def"), QByteArray("/*QUAKED light (0 1 0) (-8 -8 -8) (8 8 8)\n*/\n")) == EntityDefinitionFormat::RadiantDef,
		"a QUAKED .def stays a Radiant file");
	expect(detectEntityDefinitionFormat(QStringLiteral("untyped.def"), QByteArray("thing {\n\t\"spawnclass\" \"idEntity\"\n}\n")) == EntityDefinitionFormat::Doom3EntityDef,
		"an untyped declaration in a .def is Doom 3");
	expect(entityDefinitionFormatId(EntityDefinitionFormat::Doom3EntityDef) == QStringLiteral("doom3-entitydef"), "the format id is doom3-entitydef");

	const EntityDefinitionCatalogue catalogue = parseEntityDefinitions(QStringLiteral("def/test.def"), bytes);
	expect(catalogue.error.isEmpty(), "the file parses", catalogue.error);
	expect(catalogue.classes.size() == 13, "thirteen classes: every distinct entityDef", QString::number(catalogue.classes.size()));
	expect(!findClass(catalogue, QStringLiteral("test_model")) && !findClass(catalogue, QStringLiteral("test_af")) && !findClass(catalogue, QStringLiteral("test_map"))
			&& !findClass(catalogue, QStringLiteral("fake_in_comment")),
		"model, articulatedFigure, mapDef and commented-out declarations are not classes");
	expect(hasWarning(catalogue.warnings, QStringLiteral("already defined")), "a second test_light is reported as already defined");
	expect(hasWarning(catalogue.warnings, QStringLiteral("quoted key")), "the unquoted key is reported");

	const EntityClassDefinition* door = findClass(catalogue, QStringLiteral("test_door"));
	if (expect(door != nullptr, "test_door is a class")) {
		expect(door->kind == EntityClassKind::Brush, "editor_mins ? inherited from the parent makes a brush class");
		expect(door->sourceFormat == EntityDefinitionFormat::Doom3EntityDef && door->sourcePath == QStringLiteral("def/test.def") && door->sourceLine > 0,
			"the class knows its format and source line");
		expect(door->baseClasses == QStringList {QStringLiteral("base_mover")}, "the parent is the base class");
		expect(door->spawnClass == QStringLiteral("idDoor") && door->scriptObject == QStringLiteral("door_script"), "the spawn class and script object are recorded");
		expect(door->defaultMaterial == QStringLiteral("textures/common/door_test"), "editor_material is the default material");
		expect(door->hasEditorFlag(EntityClassEditorFlag::Mover) && !door->hasEditorFlag(EntityClassEditorFlag::Light), "editor_mover sets the mover flag");
		expect(door->description == QStringLiteral("A test door.\nSecond line."), "editor_usage lines make the description", door->description);
		expect(door->hasColor && door->color[0] == 0 && door->color[1] == 128 && door->color[2] == 204, "the colour comes from the parent");
		bool found = false;
		const EntityKeyDefinition speed = keyOf(door, QStringLiteral("speed"), &found);
		expect(found && speed.type == EntityKeyType::Real && speed.typeId == QStringLiteral("float") && speed.defaultValue == QStringLiteral("250")
				&& speed.description == QStringLiteral("Speed in units per second."),
			"an inherited editor_float key takes the child's value as its default");
		const EntityKeyDefinition sound = keyOf(door, QStringLiteral("snd_open"));
		expect(sound.type == EntityKeyType::Sound && sound.typeId == QStringLiteral("snd") && sound.defaultValue == QStringLiteral("door_open"), "editor_snd types a sound key");
		const EntityKeyDefinition locked = keyOf(door, QStringLiteral("locked"));
		expect(locked.type == EntityKeyType::Boolean && locked.typeId == QStringLiteral("bool") && locked.defaultValue == QStringLiteral("0"), "editor_bool types a boolean key");
		const EntityKeyDefinition gui = keyOf(door, QStringLiteral("gui_panel"));
		expect(gui.type == EntityKeyType::String && gui.typeId == QStringLiteral("gui"), "editor_gui keeps its Doom 3 meaning in typeId");
		const EntityKeyDefinition target = keyOf(door, QStringLiteral("target"));
		expect(target.type == EntityKeyType::TargetDestination && target.typeId == QStringLiteral("var"), "a documented target key keeps its link meaning");
		expect(keyOf(door, QStringLiteral("joined")).defaultValue == QStringLiteral("multipart"), "an undocumented key becomes a key with its value as default");
		expect(!door->keyForName(QStringLiteral("spawnclass")) && !door->keyForName(QStringLiteral("inherit")) && !door->keyForName(QStringLiteral("editor_usage"))
				&& !door->keyForName(QStringLiteral("classname")),
			"spawnclass, inherit, editor_ and classname keys are not keys to edit");
		const QStringList summary = entityClassSummaryLines(*door);
		expect(summary.contains(QStringLiteral("Spawn class: idDoor")) && summary.contains(QStringLiteral("Script object: door_script")), "the summary shows the spawn class and script object");
	}

	const EntityClassDefinition* light = findClass(catalogue, QStringLiteral("test_light"));
	if (expect(light != nullptr, "test_light is a class")) {
		expect(light->kind == EntityClassKind::Point && light->hasSize && light->mins[0] == -8.0 && light->maxs[2] == 8.0, "a sized class is a point class with its box");
		expect(light->hasEditorFlag(EntityClassEditorFlag::Light) && light->spawnClass == QStringLiteral("idLight"), "the first test_light wins and editor_light marks it");
		expect(light->modelHint == QStringLiteral("models/lights/test.lwo"), "the model key is the model hint");
		expect(light->color[0] == 255 && light->color[1] == 255 && light->color[2] == 0, "editor_color is read from 0..1");
		const EntityKeyDefinition color = keyOf(light, QStringLiteral("_color"));
		expect(color.type == EntityKeyType::Color && color.typeId == QStringLiteral("color") && color.defaultValue == QStringLiteral("1 1 1"), "editor_color <key> types a colour key");
	}

	const EntityClassDefinition* damage = findClass(catalogue, QStringLiteral("damage_test"));
	expect(damage && damage->kind == EntityClassKind::Base && !damage->isSpawnable() && keyOf(damage, QStringLiteral("damage")).defaultValue == QStringLiteral("10"),
		"a declaration without editor keys is a Base class, kept with its keys");
	const EntityClassDefinition* hidden = findClass(catalogue, QStringLiteral("hidden_thing"));
	expect(hidden && hidden->kind == EntityClassKind::Base && hidden->isSpawnable(), "editor_ignore hides a spawnable class");

	const EntityClassDefinition* invisible = findClass(catalogue, QStringLiteral("invisible_base"));
	const EntityClassDefinition* visible = findClass(catalogue, QStringLiteral("visible_child"));
	expect(invisible && invisible->kind == EntityClassKind::Base && visible && visible->kind == EntityClassKind::Point,
		"editor_visibility hidden hides only the declaration that sets it");

	const EntityClassDefinition* loopA = findClass(catalogue, QStringLiteral("loop_a"));
	const EntityClassDefinition* loopB = findClass(catalogue, QStringLiteral("loop_b"));
	expect(loopA && loopB && loopA->keyForName(QStringLiteral("b")) && !loopB->keyForName(QStringLiteral("a")), "an inheritance loop is cut once, without hanging");

	const EntityClassDefinition* chained = findClass(catalogue, QStringLiteral("chained"));
	if (expect(chained != nullptr, "chained is a class")) {
		expect(chained->spawnClass == QStringLiteral("idDoor") && chained->kind == EntityClassKind::Brush, "a grandchild inherits through two levels");
		expect(keyOf(chained, QStringLiteral("speed")).defaultValue == QStringLiteral("250") && keyOf(chained, QStringLiteral("snd_open")).type == EntityKeyType::Sound,
			"keys come through every level");
		expect(chained->description == QStringLiteral("Chained.\nSecond line."), "an inherited editor_usage1 still joins the description, as DoomEdit shows it", chained->description);
	}

	const EntityClassDefinition* multi = findClass(catalogue, QStringLiteral("multi_parent"));
	if (expect(multi != nullptr, "multi_parent is a class")) {
		expect(multi->baseClasses == QStringList({QStringLiteral("damage_test"), QStringLiteral("test_light")}), "every inherit key names a parent, in order");
		expect(keyOf(multi, QStringLiteral("damage")).defaultValue == QStringLiteral("20") && keyOf(multi, QStringLiteral("kickDir")).defaultValue == QStringLiteral("1 0 0")
				&& keyOf(multi, QStringLiteral("light_radius")).defaultValue == QStringLiteral("300 300 300"),
			"the child's own value wins and both parents fill in the rest");
		expect(multi->kind == EntityClassKind::Point && multi->hasEditorFlag(EntityClassEditorFlag::Light), "the second parent's editor keys apply");
	}

	const EntityClassDefinition* untyped = findClass(catalogue, QStringLiteral("untyped_def"));
	expect(untyped && untyped->kind == EntityClassKind::Brush && untyped->spawnClass == QStringLiteral("idStaticEntity"), "an untyped declaration in a .def is an entityDef");
	const EntityClassDefinition* bad = findClass(catalogue, QStringLiteral("bad_decl"));
	expect(bad && bad->kind == EntityClassKind::Base && bad->keys.isEmpty() && !bad->isSpawnable(), "a defaulted declaration has no keys and cannot spawn");

	const QJsonObject json = entityDefinitionCatalogueJson(catalogue);
	bool jsonDoor = false;
	for (const QJsonValue& value : json.value(QStringLiteral("classes")).toArray()) {
		const QJsonObject entry = value.toObject();
		if (entry.value(QStringLiteral("className")).toString() == QStringLiteral("test_door")) {
			jsonDoor = entry.value(QStringLiteral("format")).toString() == QStringLiteral("doom3-entitydef") && entry.value(QStringLiteral("spawnClass")).toString() == QStringLiteral("idDoor")
				&& entry.value(QStringLiteral("scriptObject")).toString() == QStringLiteral("door_script")
				&& entry.value(QStringLiteral("editorFlags")).toArray().contains(QJsonValue(QStringLiteral("mover")));
		}
	}
	expect(jsonDoor, "the JSON carries the format, spawn class, script object and editor flags");
}

void testPackagesAndPrecedence(const QString& root)
{
	const QString base = root + QStringLiteral("/base");
	const QString project = root + QStringLiteral("/project");
	bool ok = writeFile(base + QStringLiteral("/pak000.pk4"),
		storedZip({{"def/a.def", "entityDef shared_class {\n\t\"editor_usage\" \"from pak000\"\n\t\"spawnclass\" \"idA0\"\n\t\"editor_mins\" \"?\"\n\t\"editor_maxs\" \"?\"\n}\nentityDef only_pak000 { \"editor_usage\" \"gone\" }\n"},
			{"def/b.def", "entityDef from_b { \"editor_usage\" \"from pak000 b\" }\n"},
			{"def/sub/nested.def", "entityDef nested_class { \"editor_usage\" \"in a subfolder\" }\n"},
			{"scripts/c.def", "entityDef elsewhere_class { \"editor_usage\" \"outside def/\" }\n"}}));
	ok = ok && writeFile(base + QStringLiteral("/pak001.pk4"),
		storedZip({{"def/a.def", "entityDef shared_class {\n\t\"editor_usage\" \"from pak001\"\n\t\"spawnclass\" \"idA1\"\n\t\"editor_mins\" \"?\"\n\t\"editor_maxs\" \"?\"\n}\n"}}));
	ok = ok && writeFile(base + QStringLiteral("/def/b.def"), "entityDef from_b { \"editor_usage\" \"loose b\" }\n");
	ok = ok && writeFile(project + QStringLiteral("/def/z.def"), "entityDef shared_class { \"editor_usage\" \"project z\" }\n");
	ok = ok && writeFile(project + QStringLiteral("/def/c.def"), "entityDef project_class {\n\t\"inherit\" \"shared_class\"\n\t\"editor_usage\" \"from the project\"\n}\n");
	if (!expect(ok, "the package and folder fixtures are written")) {
		return;
	}
	const QString pak000 = base + QStringLiteral("/pak000.pk4");
	const QString pak001 = base + QStringLiteral("/pak001.pk4");

	int progressCalls = 0;
	EntityDefinitionLoadControl control;
	control.progress = [&progressCalls](int, int, const QString&) { ++progressCalls; };
	const EntityDefinitionCatalogue catalogue = loadIdTech4EntityDefinitions({pak000, pak001}, {base, project}, control);
	expect(catalogue.error.isEmpty() && !catalogue.cancelled, "the packages and folders load", catalogue.error);
	expect(progressCalls > 0, "progress is reported");
	const EntityClassDefinition* shared = findClass(catalogue, QStringLiteral("shared_class"));
	if (expect(shared != nullptr, "shared_class loads")) {
		expect(shared->description == QStringLiteral("from pak001") && shared->spawnClass == QStringLiteral("idA1"), "a later package's def/a.def replaces an earlier one's", shared->description);
		QString package;
		QString entry;
		expect(entityDefinitionSourceInPackage(shared->sourcePath, &package, &entry) && QFileInfo(package).fileName() == QStringLiteral("pak001.pk4")
				&& entry == QStringLiteral("def/a.def"),
			"the source path names the package and its entry", shared->sourcePath);
	}
	expect(!findClass(catalogue, QStringLiteral("only_pak000")), "the replaced file's other declarations are gone with it");
	const EntityClassDefinition* fromB = findClass(catalogue, QStringLiteral("from_b"));
	expect(fromB && fromB->description == QStringLiteral("loose b") && !entityDefinitionSourceInPackage(fromB->sourcePath), "a loose def/b.def replaces the packages' copy");
	expect(!findClass(catalogue, QStringLiteral("nested_class")) && !findClass(catalogue, QStringLiteral("elsewhere_class")), "only def/*.def counts, without subfolders");
	expect(hasWarning(catalogue.warnings, QStringLiteral("already defined")), "the project's later shared_class is reported as already defined");
	const EntityClassDefinition* projectClass = findClass(catalogue, QStringLiteral("project_class"));
	expect(projectClass && projectClass->spawnClass == QStringLiteral("idA1") && projectClass->kind == EntityClassKind::Brush, "a project class inherits from a package's class");
	bool allDoom3 = !catalogue.sourceFormats.isEmpty();
	for (const EntityDefinitionFormat format : catalogue.sourceFormats) {
		allDoom3 = allDoom3 && format == EntityDefinitionFormat::Doom3EntityDef;
	}
	expect(allDoom3 && catalogue.sourcePaths.size() == 4, "four def files are read", catalogue.sourcePaths.join(QStringLiteral("; ")));

	EntityDefinitionLoadControl cancel;
	cancel.isCancelled = []() { return true; };
	const EntityDefinitionCatalogue cancelled = loadIdTech4EntityDefinitions({pak000, pak001}, {base, project}, cancel);
	expect(cancelled.cancelled && cancelled.classes.isEmpty(), "a cancelled load is empty and says so");

	const EntityDefinitionCatalogue generic = loadEntityDefinitions({pak001});
	const EntityClassDefinition* fromPackage = findClass(generic, QStringLiteral("shared_class"));
	expect(fromPackage && fromPackage->description == QStringLiteral("from pak001"), "loadEntityDefinitions reads a package's def/ files", generic.error);

	const EntityDefinitionCatalogue missing = loadIdTech4EntityDefinitions({root + QStringLiteral("/nothing.pk4")}, {});
	expect(missing.classes.isEmpty() && hasWarning(missing.warnings, QStringLiteral("nothing.pk4")) && !missing.error.isEmpty(), "a package that cannot be read is reported");

	GameInstallationProfile installation;
	installation.engineFamily = GameEngineFamily::IdTech4;
	installation.gameKey = QStringLiteral("doom3");
	installation.rootPath = root;
	installation.basePackagePaths = {QStringLiteral("base/pak001.pk4")};
	const IdTech4EntityDefinitionSources sources = idTech4EntityDefinitionSources(&installation, project);
	expect(sources.packagePaths.size() == 2 && QFileInfo(sources.packagePaths.value(0)).fileName() == QStringLiteral("pak000.pk4")
			&& QFileInfo(sources.packagePaths.value(1)).fileName() == QStringLiteral("pak001.pk4"),
		"the base folder's packages are found and sorted by name", sources.packagePaths.join(QStringLiteral("; ")));
	expect(sources.folderPaths.size() == 2 && QFileInfo(sources.folderPaths.value(0)).fileName() == QStringLiteral("base")
			&& QFileInfo(sources.folderPaths.value(1)).fileName() == QStringLiteral("project"),
		"the base folder and the project are the loose folders", sources.folderPaths.join(QStringLiteral("; ")));
	GameInstallationProfile quake;
	quake.engineFamily = GameEngineFamily::IdTech2;
	quake.rootPath = root;
	const IdTech4EntityDefinitionSources projectOnly = idTech4EntityDefinitionSources(&quake, project);
	expect(projectOnly.packagePaths.isEmpty() && projectOnly.folderPaths.size() == 1, "an installation of another engine adds nothing");
	expect(idTech4EntityDefinitionSources(nullptr, QString()).isEmpty(), "nothing to read without an installation or project");
}

void testBuiltinCatalogue()
{
	const EntityDefinitionCatalogue catalogue = builtinIdTech4EntityDefinitions();
	expect(catalogue.classes.size() >= 20, "the built-in idTech4 catalogue has its core classes", QString::number(catalogue.classes.size()));
	expect(catalogue.sourcePaths == QStringList {builtinIdTech4EntityCatalogueSource()}, "the catalogue names its built-in source");
	bool sorted = true;
	bool spawnable = true;
	bool described = true;
	for (int index = 0; index < catalogue.classes.size(); ++index) {
		const EntityClassDefinition& definition = catalogue.classes.at(index);
		if (index > 0) {
			sorted = sorted && QString::compare(catalogue.classes.at(index - 1).className, definition.className, Qt::CaseInsensitive) <= 0;
		}
		spawnable = spawnable && definition.isSpawnable() && definition.sourceFormat == EntityDefinitionFormat::Doom3EntityDef;
		described = described && !definition.description.isEmpty() && definition.kind != EntityClassKind::Base;
	}
	expect(sorted, "the built-in classes are sorted");
	expect(spawnable, "every built-in class has a spawn class");
	expect(described, "every built-in class is described and offered");
	for (const char* name : {"worldspawn", "info_player_start", "info_player_deathmatch", "light", "func_static", "func_door", "func_mover", "func_rotating", "func_emitter",
			 "func_plat", "trigger_once", "trigger_multiple", "trigger_relay", "trigger_hurt", "target_null", "path_corner", "speaker", "info_location"}) {
		expect(findClass(catalogue, QString::fromLatin1(name)) != nullptr, "a core idTech4 class is built in", QString::fromLatin1(name));
	}
	const EntityClassDefinition* light = findClass(catalogue, QStringLiteral("light"));
	expect(light && light->kind == EntityClassKind::Point && light->hasEditorFlag(EntityClassEditorFlag::Light) && light->spawnClass == QStringLiteral("idLight"),
		"the built-in light is a point light class");
	const EntityClassDefinition* door = findClass(catalogue, QStringLiteral("func_door"));
	expect(door && door->kind == EntityClassKind::Brush && door->spawnClass == QStringLiteral("idDoor") && keyOf(door, QStringLiteral("name")).type == EntityKeyType::TargetSource,
		"the built-in door is a brush class whose name is its identity");
	const EntityClassDefinition* world = findClass(catalogue, QStringLiteral("worldspawn"));
	expect(world && world->hasEditorFlag(EntityClassEditorFlag::Worldspawn), "worldspawn carries its editor flag");
}

QByteArray brushText()
{
	return QByteArray("{\n brushDef3\n {\n"
					  "  ( 0 0 1 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
					  "  ( 0 0 -1 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
					  "  ( 1 0 0 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
					  "  ( -1 0 0 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
					  "  ( 0 1 0 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
					  "  ( 0 -1 0 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
					  " }\n}\n");
}

QByteArray entityText(const QVector<QPair<QByteArray, QByteArray>>& keys, bool brush)
{
	QByteArray text("{\n");
	for (const auto& [key, value] : keys) {
		text += "\"" + key + "\" \"" + value + "\"\n";
	}
	if (brush) {
		text += brushText();
	}
	text += "}\n";
	return text;
}

bool loadMap(const QByteArray& bytes, LevelMapDocument* document)
{
	LevelMapLoadRequest request;
	request.path = QStringLiteral("maps/idtech4_validation.map");
	QString error;
	return expect(loadLevelMapBytes(request, bytes, document, &error), "the idTech4 test map loads", error);
}

int issueCount(const EntityValidationReport& report, const QString& code, EntityIssueSeverity severity, int entityId = -1)
{
	int count = 0;
	for (const EntityValidationIssue& issue : report.issues) {
		if (issue.code == code && issue.severity == severity && (entityId < 0 || issue.entityId == entityId)) {
			++count;
		}
	}
	return count;
}

int entityIdNamed(const LevelMapDocument& document, const QString& name)
{
	for (const LevelMapEntity& entity : document.entities) {
		if (levelMapIdTech4EntityName(entity) == name) {
			return entity.id;
		}
	}
	return -1;
}

void testValidation()
{
	QByteArray map("Version 2\n");
	map += entityText({{"classname", "worldspawn"}}, true);
	map += entityText({{"classname", "info_player_start"}, {"name", "player1"}, {"origin", "0 0 0"}, {"foo_bar", "1"}, {"target3", "door1"}, {"gui_parm1", "x"}, {"_color", "1 0 0"}}, false);
	map += entityText({{"classname", "func_door"}, {"name", "door1"}, {"model", "door1"}, {"target", "missing_target"}, {"bind", "nowhere"}}, true);
	map += entityText({{"classname", "func_static"}, {"name", "static_nomodel"}}, true);
	map += entityText({{"classname", "func_static"}, {"name", "static_other"}, {"model", "models/other.lwo"}}, true);
	map += entityText({{"classname", "func_static"}}, true);
	map += entityText({{"classname", "light"}, {"origin", "0 0 64"}}, false);
	map += entityText({{"classname", "target_null"}, {"name", "player1"}}, false);
	map += entityText({{"classname", "trigger_once"}, {"name", "trig"}, {"model", "trig"}, {"target", "trig"}, {"target1", "Door1"}}, true);
	map += entityText({{"classname", "path_corner"}, {"name", "pc"}, {"bind", "pc"}}, false);
	map += entityText({{"classname", "monster_unknown"}, {"name", "m1"}}, false);
	map += entityText({{"classname", "speaker"}}, false);
	map += entityText({{"classname", "target_null"}, {"name", "tn_unlinked"}}, false);
	map += entityText({{"classname", "func_static"}, {"name", "bound_to_world"}, {"model", "models/x.lwo"}, {"bind", "worldspawn"}}, false);
	LevelMapDocument document;
	if (!loadMap(map, &document)) {
		return;
	}
	expect(levelMapIsIdTech4(document), "the Version 2 map is idTech4");
	expect(builtinEntityDefinitionsForMap(document).sourcePaths == QStringList {builtinIdTech4EntityCatalogueSource()}, "an idTech4 map's built-in classes are the idTech4 set");
	const EntityDefinitionCatalogue catalogue = builtinIdTech4EntityDefinitions();
	const EntityValidationReport report = validateLevelMapEntities(document, catalogue);
	const QString text = entityValidationText(report);

	const int door = entityIdNamed(document, QStringLiteral("door1"));
	expect(issueCount(report, QStringLiteral("entity-dangling-target"), EntityIssueSeverity::Warning, door) == 1 && report.danglingTargets.contains(QStringLiteral("missing_target")),
		"a target naming no entity is dangling", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-dangling-bind"), EntityIssueSeverity::Warning, door) == 1 && report.danglingBindTargets == QStringList {QStringLiteral("nowhere")},
		"a bind naming no entity is dangling", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-model-mismatch"), EntityIssueSeverity::Warning, door) == 0, "a brush entity whose model is its name is fine");
	expect(issueCount(report, QStringLiteral("entity-idtech4-model-mismatch"), EntityIssueSeverity::Warning, entityIdNamed(document, QStringLiteral("static_nomodel"))) == 1,
		"a brush entity without a model key is warned about", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-model-mismatch"), EntityIssueSeverity::Warning, entityIdNamed(document, QStringLiteral("static_other"))) == 1,
		"a brush entity whose model is another name is warned about", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-missing-name"), EntityIssueSeverity::Error) == 2, "an unnamed brush entity and an unnamed light stop dmap", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-missing-name"), EntityIssueSeverity::Warning) == 1, "an unnamed speaker is a warning", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-duplicate-name"), EntityIssueSeverity::Error) == 1, "a second entity named player1 is an error", text);
	const int trigger = entityIdNamed(document, QStringLiteral("trig"));
	expect(issueCount(report, QStringLiteral("entity-idtech4-target-self"), EntityIssueSeverity::Error, trigger) == 1, "an entity targeting itself is an error", text);
	bool caseHint = false;
	for (const EntityValidationIssue& issue : report.issues) {
		caseHint = caseHint || (issue.entityId == trigger && issue.code == QStringLiteral("entity-dangling-target") && issue.message.contains(QStringLiteral("door1")));
	}
	expect(caseHint, "a target that matches only in case says so", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-bind-self"), EntityIssueSeverity::Error, entityIdNamed(document, QStringLiteral("pc"))) == 1, "an entity bound to itself is an error", text);
	expect(issueCount(report, QStringLiteral("entity-unknown-class"), EntityIssueSeverity::Warning) == 1 && report.unknownClassNames == QStringList {QStringLiteral("monster_unknown")},
		"an unknown class is reported", text);
	expect(report.unreachableTargetNames.contains(QStringLiteral("tn_unlinked")) && !report.unreachableTargetNames.contains(QStringLiteral("door1")),
		"only a target_ entity nothing links to is unreachable", report.unreachableTargetNames.join(QStringLiteral(", ")));
	const int player = entityIdNamed(document, QStringLiteral("player1"));
	int undeclared = 0;
	for (const EntityValidationIssue& issue : report.issues) {
		if (issue.code == QStringLiteral("entity-undeclared-key") && issue.entityId == player) {
			++undeclared;
			expect(issue.key == QStringLiteral("foo_bar"), "only the unknown key is undeclared", issue.key);
		}
	}
	expect(undeclared == 1, "target3, gui_parm1 and _color are universal idTech4 keys", text);
	expect(issueCount(report, QStringLiteral("entity-idtech4-dangling-bind"), EntityIssueSeverity::Warning, entityIdNamed(document, QStringLiteral("bound_to_world"))) == 0,
		"binding to worldspawn is fine");
	expect(issueCount(report, QStringLiteral("entity-class-kind-mismatch"), EntityIssueSeverity::Warning) == 0, "a sizeable class without brushes is not a mismatch on idTech4");
	expect(issueCount(report, QStringLiteral("entity-unknown-spawnflag-bit"), EntityIssueSeverity::Warning) == 0, "idTech4 maps have no spawnflag checks");
	expect(entityValidationReportJson(report).value(QStringLiteral("danglingBindTargets")).toArray().size() == 1, "the JSON lists the dangling bind");

	// forceEntityNames on worldspawn names every unnamed entity when the map loads.
	QByteArray forced("Version 2\n");
	forced += entityText({{"classname", "worldspawn"}, {"forceEntityNames", "1"}}, true);
	forced += entityText({{"classname", "light"}, {"origin", "0 0 64"}}, false);
	LevelMapDocument forcedDocument;
	if (loadMap(forced, &forcedDocument)) {
		const EntityValidationReport forcedReport = validateLevelMapEntities(forcedDocument, catalogue);
		expect(issueCount(forcedReport, QStringLiteral("entity-idtech4-missing-name"), EntityIssueSeverity::Error) == 0, "forceEntityNames makes a missing name fine", entityValidationText(forcedReport));
		expect(issueCount(forcedReport, QStringLiteral("entity-undeclared-key"), EntityIssueSeverity::Warning) == 0, "forceEntityNames is a worldspawn key", entityValidationText(forcedReport));
	}

	// A class with neither spawnclass nor spawnfunc cannot spawn.
	IdTech4EntityDecl decl;
	decl.name = QStringLiteral("no_spawn");
	decl.keys = {{QStringLiteral("editor_usage"), QStringLiteral("Nothing spawns it.")}, {QStringLiteral("classname"), QStringLiteral("no_spawn")}};
	const EntityDefinitionCatalogue noSpawn = entityDefinitionsFromIdTech4Decls({decl});
	QByteArray spawnMap("Version 2\n");
	spawnMap += entityText({{"classname", "no_spawn"}, {"name", "ns"}}, false);
	spawnMap += entityText({{"classname", "no_spawn"}, {"name", "ns_own"}, {"spawnclass", "idEntity"}}, false);
	LevelMapDocument spawnDocument;
	if (loadMap(spawnMap, &spawnDocument)) {
		const EntityValidationReport spawnReport = validateLevelMapEntities(spawnDocument, noSpawn);
		expect(issueCount(spawnReport, QStringLiteral("entity-idtech4-not-spawnable"), EntityIssueSeverity::Warning) == 1, "a class without a spawn class is reported once, not where the entity sets its own",
			entityValidationText(spawnReport));
	}

	// The same map without the header is a Quake III map and keeps Quake's rules.
	QByteArray quake3 = map;
	quake3.remove(0, QByteArray("Version 2\n").size());
	LevelMapDocument quakeDocument;
	if (loadMap(quake3, &quakeDocument)) {
		expect(builtinEntityDefinitionsForMap(quakeDocument).sourcePaths == QStringList {QStringLiteral("builtin:quake3")}, "a Quake III map keeps Quake III's built-in classes");
		const EntityValidationReport quakeReport = validateLevelMapEntities(quakeDocument, catalogue);
		expect(!levelMapIsIdTech4(quakeDocument) && issueCount(quakeReport, QStringLiteral("entity-idtech4-missing-name"), EntityIssueSeverity::Error) == 0
				&& issueCount(quakeReport, QStringLiteral("entity-idtech4-duplicate-name"), EntityIssueSeverity::Error) == 0,
			"a Quake III map is not checked by idTech4's rules");
	}
}

} // namespace

int main()
{
	QTemporaryDir temporary;
	if (!expect(temporary.isValid(), "a temporary folder is available")) {
		return 1;
	}
	testDeclReader();
	testEntityDefClasses();
	testPackagesAndPrecedence(temporary.path());
	testBuiltinCatalogue();
	testValidation();
	if (failures > 0) {
		std::cerr << failures << " check(s) failed\n";
		return 1;
	}
	std::cout << "idTech4 entity definitions smoke test passed\n";
	return 0;
}
