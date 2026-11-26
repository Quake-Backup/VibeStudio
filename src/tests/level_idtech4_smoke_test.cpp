// idTech4 (Doom 3, Quake 4) maps in the Levels editor: recognition of the
// `Version` header, the engine family, and faithful save-back.

#include "core/game_installation.h"
#include "core/level_document.h"
#include "core/level_entity_connections.h"
#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/level_prefab.h"

#include <QCoreApplication>
#include <QSet>
#include <QString>

#include <algorithm>
#include <cmath>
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

QByteArray doom3Map(const char* version = "Version 2")
{
	QByteArray text(version);
	text += "\n// entity 0\n{\n\"classname\" \"worldspawn\"\n// primitive 0\n{\n brushDef3\n {\n"
		"  ( 0 0 1 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 0 -1 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 1 0 0 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( -1 0 0 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 1 0 -64 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 -1 0 0 ) ( ( 0.03125 0 0 ) ( 0 0.03125 0 ) ) \"textures/base_wall/a\" 0 0 0\n"
		" }\n}\n}\n// entity 1\n{\n\"classname\" \"info_player_start\"\n\"name\" \"info_player_start_1\"\n\"origin\" \"32 32 8\"\n}\n";
	return text;
}

bool load(const QByteArray& bytes, LevelMapDocument* document, const QString& hint = {})
{
	LevelMapLoadRequest request;
	request.path = QStringLiteral("maps/test.map");
	request.engineHint = hint;
	QString error;
	return expect(loadLevelMapBytes(request, bytes, document, &error), "the map loads", error);
}

bool hasIssue(const LevelMapDocument& document, const QString& code)
{
	for (const LevelMapIssue& issue : document.issues) {
		if (issue.code == code) {
			return true;
		}
	}
	return false;
}

void checkRecognition()
{
	LevelMapDocument doom3;
	if (load(doom3Map(), &doom3)) {
		expect(levelMapIsIdTech4(doom3), "a Version 2 map is idTech4", doom3.engineFamily);
		expect(doom3.format == LevelMapFormat::Quake3Map, "an idTech4 map uses the Radiant text-map format");
		expect(levelMapIdTech4Version(doom3) == 2.0, "the Version header reads 2");
		expect(!hasIssue(doom3, QStringLiteral("unexpected-token")), "the Version header is not an unexpected token");
		expect(doom3.brushes.size() == 1 && doom3.brushes.first().boundsSolved, "the brushDef3 brush solves");
		expect(doom3.entities.size() == 2, "both entities load");
	}

	LevelMapDocument quake4;
	if (load(doom3Map("Version 3"), &quake4)) {
		expect(levelMapIsIdTech4(quake4) && levelMapIdTech4Version(quake4) == 3.0, "a Quake 4 Version 3 map is idTech4 version 3");
	}

	QByteArray headerless = doom3Map();
	headerless.remove(0, QByteArray("Version 2\n").size());
	LevelMapDocument radiant;
	if (load(headerless, &radiant)) {
		expect(!levelMapIsIdTech4(radiant) && radiant.engineFamily == QStringLiteral("idTech3"),
			"brushDef3 without a Version header stays the GtkRadiant idTech3 form", radiant.engineFamily);
		expect(levelMapIdTech4Version(radiant) == 0.0, "a map without a header has version 0");
	}

	LevelMapDocument hinted;
	if (load(headerless, &hinted, QStringLiteral("doom3"))) {
		expect(levelMapIsIdTech4(hinted) && hinted.format == LevelMapFormat::Quake3Map, "a doom3 hint opens a text map as idTech4, not a Doom WAD");
	}
	LevelMapDocument overridden;
	if (load(doom3Map(), &overridden, QStringLiteral("idtech3"))) {
		expect(!levelMapIsIdTech4(overridden), "an explicit idTech3 hint wins over the header");
	}

	for (const char* hint : {"idtech4", "idTech4", "doom3", "quake4", "prey", "darkmod"}) {
		LevelMapDocument document;
		if (load(headerless, &document, QString::fromLatin1(hint))) {
			expect(levelMapIsIdTech4(document), "every idTech4 hint spelling is recognised", QString::fromLatin1(hint));
		}
	}
}

void checkSaveBack()
{
	LevelMapDocument document;
	if (!load(doom3Map(), &document)) {
		return;
	}
	const LevelMapSerialized saved = serializeLevelMap(document);
	expect(saved.succeeded(), "an unedited idTech4 map serializes", saved.errors.join(QStringLiteral("; ")));
	expect(saved.bytes == doom3Map(), "an unedited idTech4 map saves byte for byte, Version header included", QString::fromUtf8(saved.bytes.left(200)));
}

void checkEngineFamily()
{
	expect(gameEngineFamilyFromId(QStringLiteral("idtech4")) == GameEngineFamily::IdTech4, "idtech4 names the family");
	expect(gameEngineFamilyFromId(QStringLiteral("doom3")) == GameEngineFamily::IdTech4, "doom3 names the family");
	expect(gameEngineFamilyFromId(QStringLiteral("quake4")) == GameEngineFamily::IdTech4, "quake4 names the family");
	expect(gameEngineFamilyId(GameEngineFamily::IdTech4) == QStringLiteral("idtech4"), "the family id is idtech4");
	expect(gameEngineFamilyIds().contains(QStringLiteral("idtech4")), "the family is listed");
	expect(!gameEngineFamilyDisplayName(GameEngineFamily::IdTech4).isEmpty(), "the family has a display name");
}

void checkEntityVocabulary()
{
	expect(levelMapIdTech4LinkKind(QStringLiteral("target")) == QStringLiteral("target"), "target links");
	expect(levelMapIdTech4LinkKind(QStringLiteral("target0")) == QStringLiteral("target")
			&& levelMapIdTech4LinkKind(QStringLiteral("Target12")) == QStringLiteral("target"),
		"numbered targets link, whatever their case");
	expect(levelMapIdTech4LinkKind(QStringLiteral("bind")) == QStringLiteral("bind"), "bind attaches");
	expect(levelMapIdTech4LinkKind(QStringLiteral("targetname")).isEmpty() && levelMapIdTech4LinkKind(QStringLiteral("target_x")).isEmpty(),
		"other target-like keys do not link");
	expect(levelMapIdTech4IsScriptCallKey(QStringLiteral("call"), false), "call names a function");
	expect(levelMapIdTech4IsScriptCallKey(QStringLiteral("call2"), true) && !levelMapIdTech4IsScriptCallKey(QStringLiteral("call2"), false),
		"call-prefixed keys name functions on worldspawn only");

	LevelMapEntity entity;
	entity.properties = {{QStringLiteral("classname"), QStringLiteral("func_static"), 0}, {QStringLiteral("name"), QStringLiteral("crate_1"), 0}};
	expect(levelMapIdTech4EntityName(entity) == QStringLiteral("crate_1"), "the name key names the entity");
	bool explicitRotation = true;
	expect(levelMapIdTech4AxisIsIdentity(levelMapIdTech4EntityAxis(entity, &explicitRotation)) && !explicitRotation,
		"an entity without rotation or angle is not turned");

	entity.properties.push_back({QStringLiteral("angle"), QStringLiteral("90"), 0});
	LevelMapIdTech4Axis axis = levelMapIdTech4EntityAxis(entity, &explicitRotation);
	expect(explicitRotation && axis[0] == 0.0 && axis[1] == 1.0 && axis[3] == -1.0 && axis[4] == 0.0 && axis[8] == 1.0,
		"angle 90 turns local +X to world +Y", levelMapIdTech4RotationText(axis));

	entity.properties.push_back({QStringLiteral("rotation"), QStringLiteral("0 -1 0 1 0 0 0 0 1"), 0});
	axis = levelMapIdTech4EntityAxis(entity, &explicitRotation);
	expect(explicitRotation && axis[1] == -1.0 && axis[3] == 1.0, "rotation wins over angle");
	expect(levelMapIdTech4RotationText(axis) == QStringLiteral("0 -1 0 1 0 0 0 0 1"), "rotation text round-trips");

	entity.properties.last().value = QStringLiteral("1 0 0 0 1");
	axis = levelMapIdTech4EntityAxis(entity, &explicitRotation);
	expect(axis[1] == 1.0, "a short rotation value falls back to angle");
}

// A Doom 3 map with a func_static whose brush is stored around its origin,
// as idTech4 writes entity brushes: a cube 32 units across centred on
// (512, 0, 64) in the world. `rotation`, when given, turns the entity.
QByteArray framedMap(const char* rotation = nullptr)
{
	QByteArray text("Version 2\n// entity 0\n{\n\"classname\" \"worldspawn\"\n}\n// entity 1\n{\n\"classname\" \"func_static\"\n\"name\" \"crate\"\n"
		"\"model\" \"crate\"\n\"origin\" \"512 0 64\"\n");
	if (rotation) {
		text += QByteArray("\"rotation\" \"") + rotation + "\"\n";
	}
	text += "// primitive 0\n{\n brushDef3\n {\n"
		"  ( 0 0 1 -16 ) ( ( 0.03125 0 0.25 ) ( 0 0.03125 0.5 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 0 -1 -16 ) ( ( 0.03125 0 0.25 ) ( 0 0.03125 0.5 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 1 0 0 -32 ) ( ( 0.03125 0 0.25 ) ( 0 0.03125 0.5 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( -1 0 0 -32 ) ( ( 0.03125 0 0.25 ) ( 0 0.03125 0.5 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 1 0 -8 ) ( ( 0.03125 0 0.25 ) ( 0 0.03125 0.5 ) ) \"textures/base_wall/a\" 0 0 0\n"
		"  ( 0 -1 0 -8 ) ( ( 0.03125 0 0.25 ) ( 0 0.03125 0.5 ) ) \"textures/base_wall/a\" 0 0 0\n"
		" }\n}\n// primitive 1\n{\n patchDef2\n {\n  \"textures/base_wall/a\"\n  ( 3 3 0 0 0 )\n  (\n"
		"   ( ( -8 -8 0 0 0 ) ( -8 0 0 0 0.5 ) ( -8 8 0 0 1 ) )\n"
		"   ( ( 0 -8 0 0.5 0 ) ( 0 0 4 0.5 0.5 ) ( 0 8 0 0.5 1 ) )\n"
		"   ( ( 8 -8 0 1 0 ) ( 8 0 0 1 0.5 ) ( 8 8 0 1 1 ) )\n  )\n }\n}\n}\n";
	return text;
}

bool near(double a, double b, double tolerance = 1e-6)
{
	return std::abs(a - b) <= tolerance;
}

bool boundsAre(const LevelMapBrush& brush, double x0, double y0, double z0, double x1, double y1, double z1)
{
	return brush.boundsSolved && near(brush.mins.x, x0, 1e-3) && near(brush.mins.y, y0, 1e-3) && near(brush.mins.z, z0, 1e-3)
		&& near(brush.maxs.x, x1, 1e-3) && near(brush.maxs.y, y1, 1e-3) && near(brush.maxs.z, z1, 1e-3);
}

QString boundsText(const LevelMapBrush& brush)
{
	return QStringLiteral("(%1 %2 %3) - (%4 %5 %6)")
		.arg(brush.mins.x).arg(brush.mins.y).arg(brush.mins.z).arg(brush.maxs.x).arg(brush.maxs.y).arg(brush.maxs.z);
}

bool reload(const QByteArray& bytes, LevelMapDocument* document)
{
	LevelMapLoadRequest request;
	request.path = QStringLiteral("maps/framed.map");
	QString error;
	return expect(loadLevelMapBytes(request, bytes, document, &error), "the saved map loads again", error);
}

void checkFrames()
{
	LevelMapDocument document;
	if (!load(framedMap(), &document) || !expect(document.brushes.size() == 1 && document.patches.size() == 1, "the framed brush and patch load")) {
		return;
	}
	expect(boundsAre(document.brushes.first(), 480, -8, 48, 544, 8, 80), "an entity's brushDef3 brush opens at its origin in the world",
		boundsText(document.brushes.first()));
	const LevelMapPatch& patch = document.patches.first();
	expect(near(patch.mins.x, 504) && near(patch.maxs.x, 520) && near(patch.mins.z, 64) && near(patch.maxs.z, 68),
		"an entity's patch opens at its origin in the world");
	expect(document.brushes.first().faces.first().textureMatrix[2] == 0.25 && document.brushes.first().faces.first().textureMatrix[5] == 0.5,
		"a moved frame leaves the world-anchored texture matrix as written");

	// Unedited, the file is written back exactly as it was read.
	const LevelMapSerialized unedited = serializeLevelMap(document);
	expect(unedited.bytes == framedMap(), "an unedited framed map saves byte for byte", QString::fromUtf8(unedited.bytes));

	// Moving the entity moves its brushes and origin; the file keeps the
	// brush around the origin.
	LevelMapDocument moved = document;
	if (expect(setLevelMapSelection(&moved, {{LevelMapSelectionKind::Entity, 1}}), "the func_static selects")
		&& expect(moveLevelMapSelection(&moved, 32, 0, 0), "the func_static moves")) {
		expect(boundsAre(moved.brushes.first(), 512, -8, 48, 576, 8, 80), "the moved brush follows in the world", boundsText(moved.brushes.first()));
		const LevelMapSerialized saved = serializeLevelMap(moved);
		const QString text = QString::fromUtf8(saved.bytes);
		expect(text.contains(QStringLiteral("\"origin\" \"544 0 64\"")), "the origin key moves", text);
		expect(text.contains(QStringLiteral("( 1 0 0 -32 )")) && text.contains(QStringLiteral("( 0 0 1 -16 )")),
			"the file keeps the brush in the entity's frame", text);
		LevelMapDocument again;
		if (reload(saved.bytes, &again) && !again.brushes.isEmpty()) {
			expect(boundsAre(again.brushes.first(), 512, -8, 48, 576, 8, 80), "the moved map reopens where it was left", boundsText(again.brushes.first()));
		}
	}

	// Editing the origin alone keeps the brush where it stands in the world:
	// the file is written around the new origin.
	LevelMapDocument retyped = document;
	if (expect(setLevelMapEntityProperty(&retyped, 1, QStringLiteral("origin"), QStringLiteral("500 0 64")), "the origin key changes")) {
		const LevelMapSerialized saved = serializeLevelMap(retyped);
		const QString text = QString::fromUtf8(saved.bytes);
		expect(text.contains(QStringLiteral("( 1 0 0 -44 )")) && text.contains(QStringLiteral("( -1 0 0 -20 )")),
			"a new origin rewrites the brush around it", text);
		LevelMapDocument again;
		if (reload(saved.bytes, &again) && !again.brushes.isEmpty() && !again.patches.isEmpty()) {
			expect(boundsAre(again.brushes.first(), 480, -8, 48, 544, 8, 80), "the brush stays put in the world", boundsText(again.brushes.first()));
			expect(near(again.patches.first().mins.x, 504) && near(again.patches.first().maxs.x, 520), "the patch stays put in the world");
		}
	}

	// A turned entity: local +X runs along world +Y.
	LevelMapDocument turned;
	if (load(framedMap("0 1 0 -1 0 0 0 0 1"), &turned) && !turned.brushes.isEmpty()) {
		expect(boundsAre(turned.brushes.first(), 504, -32, 48, 520, 32, 80), "a rotation key turns the entity's brush in the world",
			boundsText(turned.brushes.first()));
		expect(serializeLevelMap(turned).bytes == framedMap("0 1 0 -1 0 0 0 0 1"), "an unedited turned map saves byte for byte");
		LevelMapDocument movedTurned = turned;
		if (setLevelMapSelection(&movedTurned, {{LevelMapSelectionKind::Entity, 1}}) && moveLevelMapSelection(&movedTurned, 0, 0, 16)) {
			const LevelMapSerialized saved = serializeLevelMap(movedTurned);
			LevelMapDocument again;
			if (reload(saved.bytes, &again) && !again.brushes.isEmpty()) {
				expect(boundsAre(again.brushes.first(), 504, -32, 64, 520, 32, 96), "a moved turned entity reopens where it was left",
					boundsText(again.brushes.first()));
				bool matricesKept = again.brushes.first().faces.size() == movedTurned.brushes.first().faces.size();
				for (int face = 0; matricesKept && face < again.brushes.first().faces.size(); ++face) {
					for (int index = 0; index < 6; ++index) {
						matricesKept = matricesKept && near(again.brushes.first().faces.at(face).textureMatrix[static_cast<size_t>(index)],
							movedTurned.brushes.first().faces.at(face).textureMatrix[static_cast<size_t>(index)], 1e-6);
					}
				}
				expect(matricesKept, "turned texture matrices survive the trip through the entity's frame");
			}
		}
	}

	// Copy holds world coordinates; Export Selection as Map writes an idTech4
	// file with its header and the entity's frame.
	LevelMapDocument copying = document;
	if (setLevelMapSelection(&copying, {{LevelMapSelectionKind::Entity, 1}})) {
		QString error;
		const QString clipboard = levelMapSelectionText(copying, &error);
		expect(!clipboard.isEmpty() && clipboard.contains(QStringLiteral("( 1 0 0 -544 )")), "copied brushes hold world coordinates", clipboard + error);
		LevelMapSelectionTextOptions options;
		options.worldspawnWrapper = true;
		options.fileOutput = true;
		const QString file = levelMapSelectionText(copying, options, &error);
		expect(file.startsWith(QStringLiteral("Version 2\n")) && file.contains(QStringLiteral("( 1 0 0 -32 )")),
			"an exported idTech4 selection is an idTech4 file", file + error);
		LevelMapDocument pasted = document;
		if (expect(pasteLevelMapText(&pasted, clipboard, &error), "the copy pastes", error) && pasted.brushes.size() == 2) {
			expect(boundsAre(pasted.brushes.last(), 480, -8, 48, 544, 8, 80), "a pasted copy lands on the original", boundsText(pasted.brushes.last()));
		}
	}
}

QString propertyOf(const LevelMapEntity& entity, const QString& key)
{
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.compare(key, Qt::CaseInsensitive) == 0) {
			return property.value;
		}
	}
	return {};
}

const LevelMapEntity* entityOfClass(const LevelMapDocument& document, const QString& className, int skip = 0)
{
	for (const LevelMapEntity& entity : document.entities) {
		if (entity.className == className && skip-- == 0) {
			return &entity;
		}
	}
	return nullptr;
}

void checkNewMaps()
{
	for (const char* game : {"doom3", "quake4"}) {
		LevelMapCreateRequest request;
		request.game = QString::fromLatin1(game);
		request.name = QStringLiteral("test");
		LevelMapDocument document;
		QString error;
		if (!expect(createLevelMap(request, &document, &error), "a new idTech4 map is created", error)) {
			continue;
		}
		expect(levelMapIsIdTech4(document), "the new map is idTech4");
		const LevelMapSerialized saved = serializeLevelMap(document);
		const QString text = QString::fromUtf8(saved.bytes);
		const QString header = request.game == QStringLiteral("quake4") ? QStringLiteral("Version 3\n") : QStringLiteral("Version 2\n");
		expect(text.startsWith(header), "the new map opens with its Version header", text.left(40));
		expect(text.contains(QStringLiteral("brushDef3")) && text.contains(QStringLiteral("\"textures/common/caulk\"")),
			"the starter room is brushDef3 with full material paths", text.left(400));
		const LevelMapEntity* start = entityOfClass(document, QStringLiteral("info_player_start"));
		const LevelMapEntity* light = entityOfClass(document, QStringLiteral("light"));
		expect(start && propertyOf(*start, QStringLiteral("name")) == QStringLiteral("info_player_start_1"), "the player start is named");
		expect(light && propertyOf(*light, QStringLiteral("name")) == QStringLiteral("light_1")
				&& propertyOf(*light, QStringLiteral("light_radius")) == QStringLiteral("300 300 300"),
			"the light is named and has a radius");
		LevelMapDocument again;
		if (reload(saved.bytes, &again)) {
			expect(levelMapIsIdTech4(again) && again.brushes.size() == document.brushes.size(), "the new map reopens as idTech4");
			bool solved = !again.brushes.isEmpty();
			for (const LevelMapBrush& brush : again.brushes) {
				solved = solved && brush.boundsSolved && brush.primitiveKind == QStringLiteral("brushDef3");
			}
			expect(solved, "every starter brush is a solved brushDef3 brush");
		}
	}
}

void checkNamesAndLinks()
{
	QByteArray text("Version 2\n{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"trigger_once\"\n\"name\" \"trigger_1\"\n\"origin\" \"0 0 0\"\n\"target\" \"door_1\"\n\"target1\" \"speaker_1\"\n}\n"
		"{\n\"classname\" \"func_door\"\n\"name\" \"door_1\"\n\"model\" \"door_1\"\n\"origin\" \"64 0 0\"\n}\n"
		"{\n\"classname\" \"speaker\"\n\"name\" \"speaker_1\"\n\"origin\" \"128 0 0\"\n\"bind\" \"door_1\"\n}\n");
	LevelMapDocument document;
	if (!load(text, &document)) {
		return;
	}
	const QVector<LevelMapTargetLink> links = levelMapTargetLinks(document);
	const auto linked = [&links](int from, int to, const QString& key) {
		return std::any_of(links.cbegin(), links.cend(), [&](const LevelMapTargetLink& link) {
			return link.sourceEntityId == from && link.targetEntityId == to && link.key == key;
		});
	};
	expect(links.size() == 3, "idTech4 links: target, numbered target and bind", QString::number(links.size()));
	expect(linked(1, 2, QStringLiteral("target")) && linked(1, 3, QStringLiteral("target1")) && linked(3, 2, QStringLiteral("bind")),
		"links run from target keys to the entity of that name");

	// Duplicating the door gives the copy its own name and model.
	LevelMapDocument duplicated = document;
	QString error;
	if (expect(setLevelMapSelection(&duplicated, {{LevelMapSelectionKind::Entity, 2}}), "the door selects")
		&& expect(duplicateLevelMapSelection(&duplicated, 0, 0, 0, &error), "the door duplicates", error)) {
		const LevelMapEntity* copy = entityOfClass(duplicated, QStringLiteral("func_door"), 1);
		expect(copy && propertyOf(*copy, QStringLiteral("name")) != QStringLiteral("door_1") && !propertyOf(*copy, QStringLiteral("name")).isEmpty(),
			"a duplicated idTech4 entity gets a free name", copy ? propertyOf(*copy, QStringLiteral("name")) : QString());
		expect(copy && propertyOf(*copy, QStringLiteral("model")) == propertyOf(*copy, QStringLiteral("name")), "its brush model follows its name");
	}

	// Connect adds the next free target key and keeps the old ones.
	LevelMapDocument connected = document;
	int lightId = -1;
	if (expect(addLevelMapEntity(&connected, QStringLiteral("light"), {0, 64, 0, true}, {}, &lightId, &error), "a light is added", error)) {
		const LevelMapEntity* light = entityOfClass(connected, QStringLiteral("light"));
		expect(light && propertyOf(*light, QStringLiteral("name")) == QStringLiteral("light_1"), "a new entity is named after its class");
		LevelEntityConnectionRequest request;
		request.mode = LevelEntityConnectionMode::RadiantTarget;
		if (expect(setLevelMapSelection(&connected, {{LevelMapSelectionKind::Entity, 1}, {LevelMapSelectionKind::Entity, lightId}}), "trigger and light select")
			&& expect(connectLevelMapEntities(&connected, request, nullptr, &error), "Connect links them", error)) {
			const LevelMapEntity* trigger = entityOfClass(connected, QStringLiteral("trigger_once"));
			expect(trigger && propertyOf(*trigger, QStringLiteral("target2")) == QStringLiteral("light_1")
					&& propertyOf(*trigger, QStringLiteral("target")) == QStringLiteral("door_1"),
				"Connect adds target2 and keeps target and target1");
		}
	}

	// Turning a point entity writes its rotation key.
	LevelMapDocument turned = document;
	if (expect(setLevelMapSelection(&turned, {{LevelMapSelectionKind::Entity, 3}}), "the speaker selects")) {
		LevelMapRotationRequest rotation;
		rotation.axis = 0;
		rotation.degrees = 90;
		if (expect(rotateLevelMapSelection(&turned, rotation, &error), "the speaker turns about X", error)) {
			const LevelMapEntity* speaker = entityOfClass(turned, QStringLiteral("speaker"));
			const QString value = speaker ? propertyOf(*speaker, QStringLiteral("rotation")) : QString();
			expect(!value.isEmpty() && value != QStringLiteral("1 0 0 0 1 0 0 0 1"), "a turn out of the plane writes rotation", value);
		}
	}
}


void checkLightsAndCurves()
{
	LevelMapEntity light;
	light.className = QStringLiteral("light");
	light.properties = {{QStringLiteral("classname"), QStringLiteral("light"), 0}, {QStringLiteral("origin"), QStringLiteral("100 0 0"), 0},
		{QStringLiteral("light_radius"), QStringLiteral("64 32 16"), 0}, {QStringLiteral("light_center"), QStringLiteral("0 0 8"), 0}};
	LevelMapIdTech4LightVolume volume = levelMapIdTech4LightVolume(light);
	expect(volume.valid && !volume.projected && volume.edges.size() == 12, "a point light is a box of twelve edges");
	double minX = 1e9;
	double maxX = -1e9;
	for (const auto& edge : volume.edges) {
		for (const LevelMapVec3& point : edge) {
			minX = std::min(minX, point.x);
			maxX = std::max(maxX, point.x);
		}
	}
	expect(near(minX, 36) && near(maxX, 164), "the box spans light_radius about the origin");
	expect(near(volume.center.z, 8) && near(volume.center.x, 100), "shadows are cast from light_center");

	LevelMapEntity projected = light;
	projected.properties = {{QStringLiteral("classname"), QStringLiteral("light"), 0}, {QStringLiteral("origin"), QStringLiteral("0 0 0"), 0},
		{QStringLiteral("light_target"), QStringLiteral("0 0 -128"), 0}, {QStringLiteral("light_right"), QStringLiteral("64 0 0"), 0},
		{QStringLiteral("light_up"), QStringLiteral("0 64 0"), 0}};
	volume = levelMapIdTech4LightVolume(projected);
	expect(volume.valid && volume.projected && volume.edges.size() == 8, "a projected light is a pyramid of eight edges");
	projected.properties.removeLast();
	volume = levelMapIdTech4LightVolume(projected);
	expect(!volume.valid && volume.badTarget, "a projected light missing light_up has bad target info, as the game says");

	LevelMapEntity mover;
	mover.className = QStringLiteral("func_splinemover");
	mover.properties = {{QStringLiteral("classname"), QStringLiteral("func_splinemover"), 0}, {QStringLiteral("origin"), QStringLiteral("10 0 0"), 0},
		{QStringLiteral("curve_CatmullRomSpline"), QStringLiteral("3 ( 0 0 0 64 0 0 64 64 0 )"), 0}};
	LevelMapIdTech4Curve curve = levelMapIdTech4EntityCurve(mover);
	expect(curve.valid && curve.controlPoints.size() == 3 && near(curve.controlPoints.at(1).x, 74), "curve points are read relative to the origin");
	expect(curve.samples.size() == 17 && near(curve.samples.first().x, 10) && near(curve.samples.last().y, 64),
		"a Catmull-Rom curve runs through its first and last points");
	mover.properties.last().value = QStringLiteral("4 ( 0 0 0 64 0 0 )");
	curve = levelMapIdTech4EntityCurve(mover);
	expect(curve.valid && curve.truncated, "a curve with fewer points than its count is flagged");

	const QStringList roots = levelMapIdTech4AssetRoots(QStringLiteral("C:/games/doom3/base/maps/game/test.map"), QStringLiteral("D:/project"));
	expect(roots.size() == 2 && roots.first().endsWith(QStringLiteral("doom3/base")), "game-relative files resolve from the folder above maps",
		roots.join(QStringLiteral("; ")));
	expect(levelMapIdTech4IsGuiKey(QStringLiteral("gui2")) && !levelMapIdTech4IsGuiKey(QStringLiteral("gui_parm1")), "gui keys are gui, gui2 and gui3");

	LevelMapDocument document;
	document.engineFamily = QStringLiteral("idTech4");
	expect(levelMapAuthoredMaterialName(document, QStringLiteral("common/caulk")) == QStringLiteral("textures/common/caulk")
			&& levelMapAuthoredMaterialName(document, QStringLiteral("textures/base_wall/a")) == QStringLiteral("textures/base_wall/a"),
		"Quake III editor names take idTech4's textures/ prefix");
	document.engineFamily = QStringLiteral("idTech3");
	expect(levelMapAuthoredMaterialName(document, QStringLiteral("common/caulk")) == QStringLiteral("common/caulk"), "other maps keep the name");
}

void checkLightEditing()
{
	QByteArray map("Version 2\n{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"light\"\n\"name\" \"light_1\"\n\"origin\" \"0 0 64\"\n\"light_radius\" \"200 200 200\"\n\"noshadows\" \"1\"\n}\n");
	LevelMapDocument document;
	if (!load(map, &document)) {
		return;
	}
	const LevelMapIdTech4LightSettings read = levelMapIdTech4LightSettings(document.entities.at(1));
	expect(!read.projected && near(read.radius.x, 200) && read.noShadows && !read.noSpecular, "a point light's settings are read from its keys");

	LevelMapIdTech4LightSettings same = read;
	QVector<LevelMapProperty> set;
	QStringList remove;
	levelMapIdTech4LightKeyChanges(document.entities.at(1), same, &set, &remove);
	expect(set.isEmpty() && remove.isEmpty(), "unchanged settings change no key");

	LevelMapIdTech4LightSettings projected = read;
	projected.projected = true;
	projected.noShadows = false;
	projected.colour = QStringLiteral("1 0.5 0.25");
	levelMapIdTech4LightKeyChanges(document.entities.at(1), projected, &set, &remove);
	const auto sets = [&set](const QString& key) {
		return std::any_of(set.cbegin(), set.cend(), [&key](const LevelMapProperty& property) { return property.key == key; });
	};
	expect(sets(QStringLiteral("light_target")) && sets(QStringLiteral("light_right")) && sets(QStringLiteral("light_up")) && sets(QStringLiteral("_color")),
		"a projected light gets its target, right, up and colour");
	expect(remove.contains(QStringLiteral("light_radius")) && remove.contains(QStringLiteral("noshadows")),
		"the point light's radius and a switch turned off are taken off", remove.join(QStringLiteral(", ")));

	const int depth = document.undoStack.size();
	QString error;
	if (expect(applyLevelMapIdTech4Light(&document, 1, projected, &error), "the light settings apply", error)) {
		expect(document.undoStack.size() == depth + 1, "a light edit is one undo step", QString::number(document.undoStack.size() - depth));
		const LevelMapIdTech4LightVolume volume = levelMapIdTech4LightVolume(document.entities.at(1));
		expect(volume.valid && volume.projected, "the edited light is projected");
		expect(undoLevelMapEdit(&document, &error) && !levelMapIdTech4LightSettings(document.entities.at(1)).projected
				&& levelMapIdTech4LightSettings(document.entities.at(1)).noShadows,
			"one undo puts the point light back");
	}
}

void checkPrefabs()
{
	LevelMapDocument source;
	if (!load(framedMap(), &source) || !setLevelMapSelection(&source, {{LevelMapSelectionKind::Entity, 1}})) {
		return;
	}
	LevelPrefabCreateRequest request;
	request.name = QStringLiteral("crate");
	LevelPrefab prefab;
	QString error;
	if (!expect(createLevelPrefab(source, request, &prefab, nullptr, &error), "an idTech4 selection makes a prefab", error)) {
		return;
	}
	expect(prefab.engineFamily == QStringLiteral("idTech4") && prefab.mapText.startsWith(QStringLiteral("Version 2")),
		"the prefab is an idTech4 map", prefab.mapText.left(40));
	expect(prefab.mapText.contains(QStringLiteral("( 1 0 0 -32 )")), "the prefab keeps the brush in its entity's frame");
	LevelMapDocument destination = source;
	LevelPrefabPlacement placement;
	placement.position = {prefab.anchor.x + 256, prefab.anchor.y, prefab.anchor.z, true};
	if (expect(insertLevelPrefab(&destination, prefab, placement, nullptr, &error), "the prefab places in an idTech4 map", error)
		&& destination.brushes.size() == 2) {
		expect(boundsAre(destination.brushes.last(), 736, -8, 48, 800, 8, 80), "the placed brush lands 256 units over",
			boundsText(destination.brushes.last()));
		QSet<QString> names;
		for (const LevelMapEntity& entity : destination.entities) {
			const QString name = levelMapIdTech4EntityName(entity);
			expect(name.isEmpty() || !names.contains(name.toLower()), "placed prefab entities keep names unique", name);
			names.insert(name.toLower());
		}
		const LevelMapEntity* placed = entityOfClass(destination, QStringLiteral("func_static"), 1);
		expect(placed && propertyOf(*placed, QStringLiteral("model")) == propertyOf(*placed, QStringLiteral("name")),
			"a placed brush entity's model follows its new name");
	}
}
} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	checkRecognition();
	checkSaveBack();
	checkEngineFamily();
	checkEntityVocabulary();
	checkFrames();
	checkNewMaps();
	checkNamesAndLinks();
	checkLightsAndCurves();
	checkLightEditing();
	checkPrefabs();
	if (failures > 0) {
		std::cerr << failures << " idTech4 check(s) failed\n";
		return 1;
	}
	std::cout << "level-idtech4-smoke passed\n";
	return 0;
}
