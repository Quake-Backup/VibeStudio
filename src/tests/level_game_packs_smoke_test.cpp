#include "core/entity_definitions.h"
#include "core/game_installation.h"
#include "core/level_document.h"
#include "core/level_game_packs.h"
#include "core/level_map_inspector.h"
#include "core/project_manifest.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSet>
#include <QTemporaryDir>

#include <cstdlib>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* message, const QString& detail = {})
{
	if (!condition) {
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << " (" << detail.toStdString() << ")";
		}
		std::cerr << "\n";
	}
	return condition;
}

bool writeTextFile(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	bool ok = true;

	const QVector<LevelGamePack>& games = builtinLevelGamePacks();
	const QVector<LevelModPack>& mods = builtinLevelModPacks();

	ok &= expect(games.size() >= 38, "expected at least 38 built-in game packs across idTech 1-4", QString::number(games.size()));
	ok &= expect(mods.size() >= 60, "expected at least 60 built-in mod packs across idTech 1-4", QString::number(mods.size()));

	// Verify unique game pack IDs, per-generation coverage, and clean resolution.
	QSet<QString> seenGameIds;
	int genCounts[5] = {};
	for (const LevelGamePack& pack : games) {
		ok &= expect(!pack.id.isEmpty() && !pack.displayName.isEmpty(), "game pack has id and displayName", pack.id);
		ok &= expect(!seenGameIds.contains(pack.id), "game pack id is unique", pack.id);
		seenGameIds.insert(pack.id);
		ok &= expect(pack.engineFamily != GameEngineFamily::Unknown, "game pack has valid engine family", pack.id);
		++genCounts[static_cast<int>(pack.engineFamily)];

		const LevelResolvedPack resolved = resolveLevelGamePack(pack.id);
		ok &= expect(resolved.valid && resolved.warnings.isEmpty(), "base game pack resolves cleanly", pack.id + QStringLiteral(": ") + resolved.warnings.join(';'));
		ok &= expect(!resolved.filterTags.isEmpty(), "every idTech 1-4 game pack has smart filter tags", pack.id);

		if (pack.engineFamily == GameEngineFamily::IdTech1) {
			ok &= expect(!resolved.doomThings.isEmpty(), "idTech 1 pack has DoomEd things", pack.id);
			ok &= expect(!resolved.doomLineSpecials.isEmpty(), "idTech 1 pack has linedef specials", pack.id);
			ok &= expect(!resolved.doomSectorSpecials.isEmpty(), "idTech 1 pack has sector specials", pack.id);
			ok &= expect(!resolved.doomThingFlags.isEmpty() && !resolved.doomLinedefFlags.isEmpty(), "idTech 1 pack has thing & linedef flags", pack.id);
			QSet<int> thingTypes;
			for (const LevelPackDoomThing& thing : resolved.doomThings) {
				ok &= expect(!thingTypes.contains(thing.type), "no duplicate DoomEd thing IDs within base game pack",
					QStringLiteral("%1: type %2 (%3)").arg(pack.id).arg(thing.type).arg(thing.name));
				thingTypes.insert(thing.type);
			}
		} else {
			ok &= expect(!resolved.entities.isEmpty(), "idTech 2-4 pack has entity catalogue", pack.id);
			QSet<QString> classNames;
			for (const EntityClassDefinition& cls : resolved.entities.classes) {
				const QString key = cls.className.toLower();
				ok &= expect(!classNames.contains(key), "no duplicate classnames within game pack", pack.id + QLatin1Char(':') + cls.className);
				classNames.insert(key);
				ok &= expect(cls.kind == EntityClassKind::Point || cls.kind == EntityClassKind::Brush, "entity class has Point or Brush kind",
					pack.id + QLatin1Char(':') + cls.className);
				ok &= expect(!cls.description.trimmed().isEmpty(), "entity class has description", pack.id + QLatin1Char(':') + cls.className);
				for (const EntityKeyDefinition& k : cls.keys) {
					const QString lk = k.key.toLower();
					if (lk == QStringLiteral("targetname") || lk == QStringLiteral("name")) {
						ok &= expect(k.type != EntityKeyType::TargetDestination, "targetname/name is not typed TargetDestination",
							pack.id + QLatin1Char(':') + cls.className + QLatin1Char('.') + k.key);
					}
					if (lk == QStringLiteral("target") || lk == QStringLiteral("killtarget") || lk == QStringLiteral("bind")) {
						ok &= expect(k.type != EntityKeyType::TargetSource, "target/killtarget/bind is not typed TargetSource",
							pack.id + QLatin1Char(':') + cls.className + QLatin1Char('.') + k.key);
					}
				}
				if (pack.engineFamily == GameEngineFamily::IdTech4) {
					ok &= expect(cls.sourceFormat == EntityDefinitionFormat::Doom3EntityDef && cls.isSpawnable(),
						"idTech 4 class is spawnable Doom3EntityDef", pack.id + QLatin1Char(':') + cls.className);
				}
			}
		}
	}

	ok &= expect(genCounts[static_cast<int>(GameEngineFamily::IdTech1)] >= 8, "at least 8 idTech 1 game packs");
	ok &= expect(genCounts[static_cast<int>(GameEngineFamily::IdTech2)] >= 9, "at least 9 idTech 2 game packs");
	ok &= expect(genCounts[static_cast<int>(GameEngineFamily::IdTech3)] >= 15, "at least 15 idTech 3 game packs");
	ok &= expect(genCounts[static_cast<int>(GameEngineFamily::IdTech4)] >= 6, "at least 6 idTech 4 game packs");

	// Verify unique mod pack IDs, valid parent game references, and clean resolution on every parent.
	QSet<QString> seenModIds;
	for (const LevelModPack& mod : mods) {
		ok &= expect(!mod.id.isEmpty() && !mod.displayName.isEmpty(), "mod pack has id and displayName", mod.id);
		ok &= expect(!seenModIds.contains(mod.id), "mod pack id is unique", mod.id);
		seenModIds.insert(mod.id);
		ok &= expect(!mod.parentGamePackIds.isEmpty(), "mod pack names at least one parent game pack", mod.id);
		for (const QString& parentId : mod.parentGamePackIds) {
			ok &= expect(seenGameIds.contains(parentId), "mod pack parent exists in built-in game packs", mod.id + QStringLiteral(" -> ") + parentId);
			const LevelResolvedPack resolved = resolveLevelGamePack(parentId, {mod.id});
			ok &= expect(resolved.valid && resolved.warnings.isEmpty() && resolved.mods.size() == 1,
				"mod pack layers cleanly onto parent game pack", mod.id + QStringLiteral(" on ") + parentId + QStringLiteral(": ") + resolved.warnings.join(';'));
		}
	}

	// Verify multi-mod stacking & class extension (worldspawn extension + new classes + mod directories).
	{
		const LevelResolvedPack adCopper = resolveLevelGamePack(QStringLiteral("quake"), {QStringLiteral("mod-quake-ad"), QStringLiteral("mod-quake-copper")});
		ok &= expect(adCopper.valid && adCopper.mods.size() == 2 && adCopper.warnings.isEmpty(), "Quake + AD + Copper stacks cleanly");
		EntityClassDefinition drole;
		ok &= expect(adCopper.entities.classForName(QStringLiteral("monster_drole"), &drole), "Arcane Dimensions adds monster_drole");
		EntityClassDefinition voidTrigger;
		ok &= expect(adCopper.entities.classForName(QStringLiteral("trigger_void"), &voidTrigger), "Copper adds trigger_void");
		EntityClassDefinition world;
		EntityKeyDefinition keyDef;
		ok &= expect(adCopper.entities.classForName(QStringLiteral("worldspawn"), &world) && world.keyForName(QStringLiteral("fog"), &keyDef),
			"AD extends worldspawn with fog key");
		ok &= expect(adCopper.modDirectories.contains(QStringLiteral("ad")) && adCopper.modDirectories.contains(QStringLiteral("copper")),
			"stacked mods collect modDirectories");

		// Incompatible mod produces warning and is skipped.
		const LevelResolvedPack incompatible = resolveLevelGamePack(QStringLiteral("quake3"), {QStringLiteral("mod-quake-ad")});
		ok &= expect(incompatible.valid && incompatible.mods.isEmpty() && !incompatible.warnings.isEmpty(),
			"incompatible mod pack warns and skips cleanly");
	}

	// Verify Doom II + Boom/MBF21 + ID24 stacking.
	{
		const LevelResolvedPack doomStacked = resolveLevelGamePack(QStringLiteral("doom2"), {QStringLiteral("mod-boom-mbf21"), QStringLiteral("mod-id24")});
		LevelPackDoomThing incinerate;
		LevelPackDoomSpecial scrollWall;
		ok &= expect(doomStacked.valid && doomStacked.mods.size() == 2, "Doom II + Boom + ID24 resolves");
		ok &= expect(doomStacked.findDoomThing(3007, &incinerate), "ID24 adds Ghoul (3007)");
		ok &= expect(doomStacked.findDoomLineSpecial(255, &scrollWall), "Boom adds wall scroller special 255");
	}

	// Verify idTech 4 stacking: Doom 3 + RoE + dhewm3/BFG, plus Quake 4 + The Awakening.
	{
		const LevelResolvedPack d3Stacked = resolveLevelGamePack(QStringLiteral("doom3"), {QStringLiteral("mod-d3-roe"), QStringLiteral("mod-d3-dhewm3-bfg")});
		EntityClassDefinition grabber;
		EntityClassDefinition probe;
		ok &= expect(d3Stacked.valid && d3Stacked.mods.size() == 2, "Doom 3 + RoE + dhewm3/BFG resolves");
		ok &= expect(d3Stacked.entities.classForName(QStringLiteral("weapon_grabber"), &grabber) && grabber.isSpawnable(), "RoE adds weapon_grabber");
		ok &= expect(d3Stacked.entities.classForName(QStringLiteral("env_probe"), &probe) && probe.isSpawnable(), "dhewm3/BFG adds env_probe");

		const LevelResolvedPack q4Awakening = resolveLevelGamePack(QStringLiteral("quake4"), {QStringLiteral("mod-q4-awakening")});
		EntityClassDefinition valkaryne;
		EntityClassDefinition grapple;
		EntityClassDefinition adrenaline;
		EntityClassDefinition anchor;
		ok &= expect(q4Awakening.valid && q4Awakening.warnings.isEmpty(), "Quake 4 + The Awakening resolves cleanly");
		ok &= expect(q4Awakening.entities.classForName(QStringLiteral("monster_valkaryne"), &valkaryne) && valkaryne.isSpawnable(), "The Awakening adds monster_valkaryne");
		ok &= expect(q4Awakening.entities.classForName(QStringLiteral("weapon_grapple"), &grapple) && grapple.isSpawnable(), "The Awakening adds rope-swing weapon_grapple");
		ok &= expect(q4Awakening.entities.classForName(QStringLiteral("item_adrenaline"), &adrenaline) && adrenaline.isSpawnable(), "The Awakening adds item_adrenaline");
		ok &= expect(q4Awakening.entities.classForName(QStringLiteral("func_grapple_anchor"), &anchor) && anchor.isSpawnable(), "The Awakening adds func_grapple_anchor");
	}

	// Verify Quake (2021) Re-release + Dimension of the Machine (MG1), and Quake II Re-release + Muff Mode.
	{
		const LevelResolvedPack q1Mg1 = resolveLevelGamePack(QStringLiteral("quake"), {QStringLiteral("mod-quake-rerelease"), QStringLiteral("mod-quake-mg1")});
		EntityClassDefinition hubTrigger;
		EntityClassDefinition hordeMgr;
		EntityClassDefinition infoFog;
		ok &= expect(q1Mg1.valid && q1Mg1.mods.size() == 2 && q1Mg1.warnings.isEmpty(), "Quake + Re-release + MG1 stacks cleanly");
		ok &= expect(q1Mg1.entities.classForName(QStringLiteral("hub_trigger_changelevel"), &hubTrigger), "MG1 adds hub_trigger_changelevel");
		ok &= expect(q1Mg1.entities.classForName(QStringLiteral("horde_manager"), &hordeMgr), "Quake Re-release / MG1 adds horde_manager");
		ok &= expect(q1Mg1.entities.classForName(QStringLiteral("info_fog"), &infoFog), "Quake Re-release adds info_fog");

		const LevelResolvedPack q2Muff = resolveLevelGamePack(QStringLiteral("quake2"), {QStringLiteral("mod-q2-rerelease"), QStringLiteral("mod-q2-muffmode")});
		EntityClassDefinition world;
		EntityClassDefinition arenaSpawn;
		EntityClassDefinition eyecam;
		EntityClassDefinition quad;
		EntityKeyDefinition gametypeKey;
		EntityKeyDefinition notGtKey;
		ok &= expect(q2Muff.valid && q2Muff.mods.size() == 2 && q2Muff.warnings.isEmpty(), "Quake II + Q2RE + Muff Mode stacks cleanly");
		ok &= expect(q2Muff.entities.classForName(QStringLiteral("worldspawn"), &world)
				&& world.keyForName(QStringLiteral("gametype"), &gametypeKey) && !gametypeKey.choices.isEmpty()
				&& world.keyForName(QStringLiteral("no_dm_spawnpads")),
			"Muff Mode extends worldspawn with gametype choices and no_dm_spawnpads");
		ok &= expect(q2Muff.entities.classForName(QStringLiteral("info_player_arena"), &arenaSpawn), "Muff Mode adds info_player_arena");
		ok &= expect(q2Muff.entities.classForName(QStringLiteral("info_eyecam"), &eyecam), "Muff Mode adds info_eyecam");
		ok &= expect(q2Muff.entities.classForName(QStringLiteral("item_quad"), &quad) && quad.keyForName(QStringLiteral("not_gametype"), &notGtKey),
			"Muff Mode prefix-extends item_* with conditional not_gametype key");
	}

	// Verify map creation + serialization + auto-detection across all 31 built-in game packs!
	for (const LevelGamePack& pack : games) {
		LevelMapCreateRequest req;
		req.game = pack.id;
		req.name = pack.id + QStringLiteral("_starter");
		req.mapName = pack.defaultMapMarker.isEmpty() ? QStringLiteral("MAP01") : pack.defaultMapMarker;
		req.starterRoom = true;
		if (pack.id == QStringLiteral("quake")) {
			req.modPacks = {QStringLiteral("mod-quake-ad")};
		}
		LevelMapDocument doc;
		QString error;
		ok &= expect(createLevelMap(req, &doc, &error), "createLevelMap succeeds for game pack", pack.id + QStringLiteral(": ") + error);
		const auto serialized = serializeLevelMap(doc);
		ok &= expect(serialized.succeeded(), "serializeLevelMap succeeds for game pack", pack.id + QStringLiteral(": ") + serialized.errors.join(';'));
		LevelMapDocument reloaded;
		const QString fileName = pack.mapFormat == LevelMapFormat::DoomWad ? QStringLiteral("test.wad") : QStringLiteral("test.map");
		ok &= expect(loadLevelMapBytes({fileName, req.mapName, doc.engineFamily}, serialized.bytes, &reloaded, &error),
			"reloaded starter map round-trips cleanly", pack.id + QStringLiteral(": ") + error);

		if (pack.id == QStringLiteral("doom-udmf")) {
			ok &= expect(reloaded.doomFormat == LevelMapDoomFormat::Udmf && reloaded.doomUdmf != nullptr && reloaded.doomSectors.size() == 1
					&& reloaded.doomThings.size() == 1,
				"doom-udmf starter map round-trips as valid UDMF");
		}
		if (pack.id == QStringLiteral("quake")) {
			ok &= expect(levelMapEnabledMods(reloaded).contains(QStringLiteral("ad")), "Quake + AD writes _tb_mod=ad");
			const LevelPackDetectionResult detected = detectLevelGamePackForMap(reloaded);
			ok &= expect(detected.gamePackId == QStringLiteral("quake") && detected.modPackIds.contains(QStringLiteral("mod-quake-ad")),
				"auto-detection recovers Quake + AD from _tb_mod", detected.gamePackId + QLatin1Char('+') + detected.modPackIds.join(','));
		}
		if (pack.id == QStringLiteral("wolfet") || pack.id == QStringLiteral("halflife") || pack.id == QStringLiteral("hexen")
			|| pack.id == QStringLiteral("quake4") || pack.id == QStringLiteral("darkmod") || pack.id == QStringLiteral("doom-udmf")) {
			const LevelPackDetectionResult detected = detectLevelGamePackForMap(reloaded);
			ok &= expect(detected.gamePackId == pack.id, "auto-detection matches created map pack",
				QStringLiteral("expected %1, got %2 (%3)").arg(pack.id, detected.gamePackId, detected.reason));
		}
	}

	// Verify entity-signature auto-detection for major games & mods without headers.
	{
		const auto detectText = [&](const QByteArray& mapBytes, const QString& engineHint) {
			LevelMapDocument doc;
			QString err;
			loadLevelMapBytes({QStringLiteral("probe.map"), {}, engineHint}, mapBytes, &doc, &err);
			return detectLevelGamePackForMap(doc);
		};
		const auto dfDetect = detectText("{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"target_startTimer\"\n\"origin\" \"0 0 0\"\n}\n",
			QStringLiteral("idTech3"));
		ok &= expect(dfDetect.gamePackId == QStringLiteral("quake3") && dfDetect.modPackIds.contains(QStringLiteral("mod-q3-defrag")),
			"detects Quake III + DeFRaG from target_startTimer");

		const auto csDetect = detectText("{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"func_bomb_target\"\n}\n{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 0\"\n}\n",
			QStringLiteral("idTech2"));
		ok &= expect(csDetect.gamePackId == QStringLiteral("halflife") && csDetect.modPackIds.contains(QStringLiteral("mod-hl-cstrike")),
			"detects Half-Life + Counter-Strike from func_bomb_target");

		const auto tdmDetect = detectText("Version 2\n{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"atdm:ai_citywatch\"\n\"origin\" \"0 0 0\"\n}\n",
			QStringLiteral("idTech4"));
		ok &= expect(tdmDetect.gamePackId == QStringLiteral("darkmod"), "detects The Dark Mod from atdm:* classes");

		const auto mg1Detect = detectText("{\n\"classname\" \"worldspawn\"\n\"fog_density\" \"0.02\"\n}\n{\n\"classname\" \"hub_trigger_changelevel\"\n}\n",
			QStringLiteral("idTech2"));
		ok &= expect(mg1Detect.gamePackId == QStringLiteral("quake")
				&& mg1Detect.modPackIds.contains(QStringLiteral("mod-quake-mg1"))
				&& mg1Detect.modPackIds.contains(QStringLiteral("mod-quake-rerelease")),
			"detects Quake Re-release + MG1 from hub_trigger_changelevel and fog_density");

		const auto muffDetect = detectText("// Game: Quake 2\n{\n\"classname\" \"worldspawn\"\n\"no_dm_spawnpads\" \"1\"\n}\n{\n\"classname\" \"info_eyecam\"\n\"origin\" \"0 0 0\"\n}\n",
			QStringLiteral("idTech2"));
		ok &= expect(muffDetect.gamePackId == QStringLiteral("quake2")
				&& muffDetect.modPackIds.contains(QStringLiteral("mod-q2-rerelease"))
				&& muffDetect.modPackIds.contains(QStringLiteral("mod-q2-muffmode")),
			"detects Quake II Re-release + Muff Mode from no_dm_spawnpads and info_eyecam");

		const auto awkDetect = detectText("Version 3\n{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"monster_valkaryne\"\n\"origin\" \"0 0 0\"\n}\n",
			QStringLiteral("idTech4"));
		ok &= expect(awkDetect.gamePackId == QStringLiteral("quake4") && awkDetect.modPackIds.contains(QStringLiteral("mod-q4-awakening")),
			"detects Quake 4 + The Awakening from monster_valkaryne");
	}

	// Verify custom `.sloppack.json`, TrenchBroom `GameConfig.cfg` import, and JSON/FGD/DEF export round-tripping.
	QTemporaryDir temp;
	ok &= expect(temp.isValid(), "temporary dir available");
	if (temp.isValid()) {
		const QDir dir(temp.path());
		const QString customModPath = dir.filePath(QStringLiteral("my_mod.sloppack.json"));
		const QByteArray customModJson = R"json({
			"schemaVersion": 1,
			"kind": "mod",
			"id": "mod-custom-test",
			"displayName": "Custom Test Mod",
			"shortName": "CustomMod",
			"parentGamePackIds": ["quake"],
			"modDirectory": "custommod",
			"author": "Test Author",
			"description": "Adds a custom test beacon entity.",
			"entities": [
				{
					"className": "misc_test_beacon",
					"kind": "point",
					"description": "Custom beacon added by user mod pack.",
					"mins": [-16, -16, -16],
					"maxs": [16, 16, 16],
					"color": [240, 120, 40],
					"keys": [{"key": "intensity", "type": "real", "default": "2.5", "description": "Beacon glow strength."}]
				}
			]
		})json";
		ok &= expect(writeTextFile(customModPath, customModJson), "write custom mod pack file");

		const QString tbCfgPath = dir.filePath(QStringLiteral("GameConfig.cfg"));
		const QByteArray tbCfg = R"json({
			"version": 9,
			"name": "Retro Homebrew",
			"fileformats": [{"format": "Valve"}],
			"filesystem": {"searchpath": "homebrew"},
			"softMapBounds": 16384,
			"tags": {
				"brush": [
					{"name": "Water", "attribs": ["transparent"], "match": "texture", "pattern": "*water*"}
				]
			}
		})json";
		ok &= expect(writeTextFile(tbCfgPath, tbCfg), "write TrenchBroom GameConfig.cfg fixture");

		QVector<LevelGamePack> customGames;
		QVector<LevelModPack> customMods;
		QStringList warnings;
		discoverCustomLevelPacks({temp.path()}, &customGames, &customMods, &warnings);
		ok &= expect(customGames.size() == 1 && customGames.first().id == QStringLiteral("custom-retro-homebrew"),
			"TrenchBroom GameConfig.cfg imported as custom game pack");
		ok &= expect(customMods.size() == 1 && customMods.first().id == QStringLiteral("mod-custom-test"),
			"custom .sloppack.json imported as custom mod pack");

		const LevelResolvedPack withCustom = resolveLevelGamePack(QStringLiteral("quake"), {QStringLiteral("mod-custom-test")}, customGames, customMods);
		EntityClassDefinition beacon;
		ok &= expect(withCustom.valid && withCustom.entities.classForName(QStringLiteral("misc_test_beacon"), &beacon),
			"custom mod entity layers into Quake pack");

		// Export FGD & DEF and verify SlopStudio's own parser reads them back cleanly.
		const QString fgdPath = dir.filePath(QStringLiteral("quake_ad.fgd"));
		const QString defPath = dir.filePath(QStringLiteral("quake_ad.def"));
		const QString jsonPath = dir.filePath(QStringLiteral("quake_ad.sloppack.json"));
		const LevelResolvedPack qAd = resolveLevelGamePack(QStringLiteral("quake"), {QStringLiteral("mod-quake-ad")});
		ok &= expect(writeTextFile(fgdPath, exportLevelPackFgd(qAd).toUtf8()), "write exported FGD");
		ok &= expect(writeTextFile(defPath, exportLevelPackDef(qAd).toUtf8()), "write exported DEF");
		ok &= expect(writeTextFile(jsonPath, exportLevelPackJson(qAd)), "write exported JSON");

		const EntityDefinitionCatalogue parsedFgd = loadEntityDefinitions({fgdPath});
		const EntityDefinitionCatalogue parsedDef = loadEntityDefinitions({defPath});
		EntityClassDefinition parsedDrole;
		ok &= expect(!parsedFgd.isEmpty() && parsedFgd.classForName(QStringLiteral("monster_drole"), &parsedDrole),
			"exported FGD parses cleanly and preserves mod entities");
		ok &= expect(!parsedDef.isEmpty() && parsedDef.classForName(QStringLiteral("monster_drole"), &parsedDrole),
			"exported DEF parses cleanly and preserves mod entities");
		ok &= expect(QJsonDocument::fromJson(exportLevelPackJson(qAd)).isObject(), "exported JSON is valid JSON object");

		// Verify idTech 4 native entityDef .def export parses cleanly back through Doom 3 parser!
		const QString q4DefPath = dir.filePath(QStringLiteral("quake4_awakening.def"));
		const LevelResolvedPack q4Awk = resolveLevelGamePack(QStringLiteral("quake4"), {QStringLiteral("mod-q4-awakening")});
		const QString q4DefText = exportLevelPackDef(q4Awk);
		ok &= expect(q4DefText.contains(QStringLiteral("entityDef monster_valkaryne")), "idTech 4 .def export emits native entityDef blocks");
		ok &= expect(writeTextFile(q4DefPath, q4DefText.toUtf8()), "write exported idTech 4 DEF");
		const EntityDefinitionCatalogue parsedQ4Def = loadEntityDefinitions({q4DefPath});
		EntityClassDefinition parsedValk;
		ok &= expect(!parsedQ4Def.isEmpty() && parsedQ4Def.classForName(QStringLiteral("monster_valkaryne"), &parsedValk) && parsedValk.isSpawnable(),
			"exported idTech 4 entityDef .def parses cleanly through Doom 3 loader");

		// Verify lossless JSON export -> import round-trip preserving choices & types!
		const QString muffJsonPath = dir.filePath(QStringLiteral("muff_roundtrip.sloppack.json"));
		const LevelResolvedPack q2Muff = resolveLevelGamePack(QStringLiteral("quake2"), {QStringLiteral("mod-q2-muffmode")});
		ok &= expect(writeTextFile(muffJsonPath, exportLevelPackJson(q2Muff)), "write exported Muff Mode JSON");
		LevelGamePack rtGame;
		LevelModPack rtMod;
		LevelPackKind rtKind = LevelPackKind::Mod;
		QString rtErr;
		ok &= expect(loadCustomLevelPackFile(muffJsonPath, &rtGame, &rtMod, &rtKind, &rtErr) && rtKind == LevelPackKind::Game,
			"exported .sloppack.json re-imports cleanly", rtErr);
		EntityClassDefinition rtWorld;
		EntityKeyDefinition rtGt;
		ok &= expect(rtGame.customEntities.classForName(QStringLiteral("worldspawn"), &rtWorld)
				&& rtWorld.keyForName(QStringLiteral("gametype"), &rtGt) && !rtGt.choices.isEmpty(),
			"re-imported .sloppack.json preserves inline entity choices losslessly");
	}

	// Verify ProjectManifest pack persistence helpers.
	{
		ProjectManifest manifest;
		setProjectLevelGamePack(&manifest, QStringLiteral("quake3"), {QStringLiteral("mod-q3-cpma"), QStringLiteral("mod-q3-defrag")});
		ok &= expect(projectLevelGamePackId(manifest) == QStringLiteral("quake3"), "project manifest stores game pack id");
		ok &= expect(projectLevelModPackIds(manifest) == QStringList({QStringLiteral("mod-q3-cpma"), QStringLiteral("mod-q3-defrag")}),
			"project manifest stores mod pack ids");
	}

	// Verify expanded knownGameKeys includes key new games without breaking core ones.
	{
		const QStringList keys = knownGameKeys();
		for (const QString& key : {QStringLiteral("doom"), QStringLiteral("quake"), QStringLiteral("quake2"), QStringLiteral("quake3"),
				 QStringLiteral("doom3"), QStringLiteral("quake4"), QStringLiteral("prey"), QStringLiteral("darkmod"), QStringLiteral("halflife"),
				 QStringLiteral("wolfet"), QStringLiteral("ja"), QStringLiteral("xonotic"), QStringLiteral("etqw")}) {
			ok &= expect(keys.contains(key), "knownGameKeys contains game", key);
		}
	}

	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
