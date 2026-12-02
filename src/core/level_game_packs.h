#pragma once

// Level editor game packs and mod packs for idTech 1, 2, 3, and 4.
//
// A game pack gathers everything the level editor needs for one target game:
// its engine family, map format and dialect, default materials and scale, soft
// map bounds, player hull, compiler and package defaults, entity definitions
// (or idTech 1 thing, linedef special, sector special, and flag catalogues),
// face surface/content flags, and smart view-filter tags.
//
// A mod pack layers cleanly on top of one or more parent game packs: adding
// new entity classes or DoomEd things, extending existing classes with extra
// keys/choices/spawnflags/defaults, adding specials, face flags, smart tags,
// and compiler arguments, and naming the mod folder (`_tb_mod` / `-game` /
// `+set fs_game`) so level editing, asset loading, validation, compilation,
// and launching stay in harmony.
//
// Built-in packs contain public engine/game interface facts only (class names,
// key names, spawnflag bits, DoomEd numbers, action special numbers, flag
// masks, and stock directory names) with original SlopStudio descriptions. No
// proprietary game data, assets, or copied upstream definitions are shipped.
// Users can also load custom `.sloppack.json` packs or TrenchBroom
// `GameConfig.cfg` files, and export any resolved pack to JSON, FGD, or DEF.

#include "core/entity_definitions.h"
#include "core/game_installation.h"
#include "core/level_filter_tags.h"
#include "core/level_map.h"
#include "core/material_model.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <array>

namespace slopstudio {

struct ProjectManifest;

enum class LevelPackKind {
	Game,
	Mod,
};

enum class LevelPackMapDialect {
	DoomBinary,
	HexenBinary,
	DoomUdmf,
	QuakeStandard,
	QuakeValve220,
	Quake2Standard,
	Quake2Valve220,
	Quake3BrushDef,
	IdTech4Version2,
	IdTech4Version3,
};

struct LevelPackDoomThing {
	int type = 0;
	QString name;
	QString category;
	int radius = 16;
	int height = 56;
	std::array<int, 3> color {{210, 210, 210}};
	QString description;
	// Empty for base-game things; set to the mod pack's id when contributed or
	// overridden by a mod pack.
	QString sourcePackId;
};

struct LevelPackDoomSpecial {
	int number = 0;
	QString name;
	QString category;
	QString description;
	// Optional argument labels for Hexen and UDMF parameterized action specials.
	std::array<QString, 5> argNames;
	QString sourcePackId;
};

struct LevelPackFlagBit {
	quint32 mask = 0;
	QString id;
	QString label;
	QString description;
};

struct LevelPackMaterialDefaults {
	QString wall;
	QString floor;
	QString ceiling;
	QString caulk;
	QString clip;
	QString playerClip;
	QString monsterClip;
	QString trigger;
	QString skip;
	QString hint;
	QString nodraw;
	QString visportal;
	QString sky;
	double defaultScale = 1.0;
};

struct LevelPackCompilerHint {
	QString compilerProfileId;
	QStringList extraArguments;
	QString bspTargetFlag;
	QString packageFormat;
	QString modDirectoryFlag;
};

struct LevelPackPlayerHull {
	std::array<double, 3> mins {{-16.0, -16.0, -24.0}};
	std::array<double, 3> maxs {{16.0, 16.0, 32.0}};
	double eyeHeight = 22.0;
};

struct LevelGamePack {
	QString id;
	QString displayName;
	QString shortName;
	GameEngineFamily engineFamily = GameEngineFamily::Unknown;
	QString engineVariant;
	int releaseYear = 0;
	QString developer;
	QString description;
	// Corresponding key in knownGameDefinitions() (game_installation.h).
	QString gameKey;
	QString baseGameDirectory;
	QStringList expectedPackages;
	LevelMapFormat mapFormat = LevelMapFormat::Unknown;
	LevelPackMapDialect defaultDialect = LevelPackMapDialect::QuakeStandard;
	QVector<LevelPackMapDialect> supportedDialects;
	// Default map marker for Doom-family WADs (E1M1 or MAP01).
	QString defaultMapMarker;
	// Default UDMF namespace ("doom", "heretic", "hexen", "strife", "zdoom").
	QString udmfNamespace;
	QString paletteId;
	double softBoundsExtent = 0.0;
	LevelPackPlayerHull playerHull;
	LevelPackMaterialDefaults materials;
	LevelPackCompilerHint compiler;
	// Starter entity placed inside a new starter room ("info_player_start",
	// "info_player_deathmatch", etc.).
	QString defaultPlayerStartClass;
	// Map header comment written on new text maps (e.g. "// Game: Quake 2\n").
	QString mapHeaderComment;
	// Built-in smart tags and game-specific flags.
	LevelFilterTagSet filterTags;
	QVector<MaterialFlagDescriptor> surfaceFlags;
	QVector<MaterialFlagDescriptor> contentFlags;
	// idTech 1 metadata (empty for idTech 2-4 packs).
	QVector<LevelPackFlagBit> doomThingFlags;
	QVector<LevelPackFlagBit> doomLinedefFlags;
	QVector<LevelPackDoomThing> doomThings;
	QVector<LevelPackDoomSpecial> doomLineSpecials;
	QVector<LevelPackDoomSpecial> doomSectorSpecials;
	// Optional external definition files and inline entity classes attached to custom packs.
	QStringList externalDefinitionPaths;
	EntityDefinitionCatalogue customEntities;
	bool builtin = true;
	QString sourcePath;
};

struct LevelModPack {
	QString id;
	QString displayName;
	QString shortName;
	// Game pack ids this mod pack can layer onto.
	QStringList parentGamePackIds;
	// Mod directory name beside the game's base folder (used in `_tb_mod` and
	// launch/compile flags, e.g. "ad", "copper", "hipnotic", "xatrix", "cpma",
	// "d3xp"). Empty for mods that live as PWADs or rulesets without a fixed
	// folder.
	QString modDirectory;
	int releaseYear = 0;
	QString author;
	QString description;
	QStringList extraPackages;
	QStringList compilerExtraArguments;
	// Optional override for UDMF namespace or dialect when enabled.
	QString udmfNamespaceOverride;
	LevelFilterTagSet extraFilterTags;
	QVector<MaterialFlagDescriptor> extraSurfaceFlags;
	QVector<MaterialFlagDescriptor> extraContentFlags;
	QVector<LevelPackFlagBit> extraDoomThingFlags;
	QVector<LevelPackFlagBit> extraDoomLinedefFlags;
	QVector<LevelPackDoomThing> extraDoomThings;
	QVector<LevelPackDoomSpecial> extraDoomLineSpecials;
	QVector<LevelPackDoomSpecial> extraDoomSectorSpecials;
	QStringList externalDefinitionPaths;
	EntityDefinitionCatalogue customEntities;
	bool builtin = true;
	QString sourcePath;
};

// The effective, composed level editor configuration for one base game pack
// plus zero or more compatible mod packs layered in order.
struct LevelResolvedPack {
	bool valid = false;
	LevelGamePack game;
	QVector<LevelModPack> mods;
	// Merged entity catalogue (idTech 2-4): base classes with mod additions and
	// per-class key/choice/spawnflag/default overlays applied.
	EntityDefinitionCatalogue entities;
	// Merged smart filter tags (base + mods).
	LevelFilterTagSet filterTags;
	// Merged face flags (idTech 2/3).
	QVector<MaterialFlagDescriptor> surfaceFlags;
	QVector<MaterialFlagDescriptor> contentFlags;
	// Merged idTech 1 catalogues (base + mods, later mods override same ID).
	QVector<LevelPackFlagBit> doomThingFlags;
	QVector<LevelPackFlagBit> doomLinedefFlags;
	QVector<LevelPackDoomThing> doomThings;
	QVector<LevelPackDoomSpecial> doomLineSpecials;
	QVector<LevelPackDoomSpecial> doomSectorSpecials;
	// Effective UDMF namespace, compiler arguments, and mod directories.
	QString udmfNamespace;
	QStringList compilerExtraArguments;
	QStringList modDirectories;
	QStringList warnings;

	[[nodiscard]] QString compositeDisplayName() const;
	[[nodiscard]] QString badgeText() const;
	[[nodiscard]] QStringList modIds() const;
	[[nodiscard]] bool findDoomThing(int type, LevelPackDoomThing* out = nullptr) const;
	[[nodiscard]] bool findDoomLineSpecial(int number, LevelPackDoomSpecial* out = nullptr) const;
	[[nodiscard]] bool findDoomSectorSpecial(int number, LevelPackDoomSpecial* out = nullptr) const;
};

struct LevelPackDetectionResult {
	QString gamePackId;
	QStringList modPackIds;
	int confidencePercent = 0;
	QString reason;
};

QString levelPackMapDialectId(LevelPackMapDialect dialect);
QString levelPackMapDialectDisplayName(LevelPackMapDialect dialect);
bool levelPackMapDialectFromId(const QString& id, LevelPackMapDialect* out = nullptr);

// Built-in game and mod pack registries.
const QVector<LevelGamePack>& builtinLevelGamePacks();
const QVector<LevelModPack>& builtinLevelModPacks();
QStringList builtinLevelGamePackIds();
QStringList builtinLevelModPackIds();

bool levelGamePackForId(const QString& id, LevelGamePack* out = nullptr, const QVector<LevelGamePack>& extraGamePacks = {});
bool levelModPackForId(const QString& id, LevelModPack* out = nullptr, const QVector<LevelModPack>& extraModPacks = {});
QVector<LevelModPack> levelModPacksForGame(const QString& gamePackId, const QVector<LevelModPack>& extraModPacks = {});

// Builds the effective composed pack for `gamePackId` with `modPackIds` layered
// in order. Incompatible or unknown mod pack ids are reported in `warnings`.
LevelResolvedPack resolveLevelGamePack(const QString& gamePackId, const QStringList& modPackIds = {},
	const QVector<LevelGamePack>& extraGamePacks = {}, const QVector<LevelModPack>& extraModPacks = {});

// Detects the best matching built-in game pack and mod packs for an open map
// using map format, header comments, entity classnames, `_tb_mod` folders,
// Doom format/UDMF namespace/things, and optional project/installation keys.
LevelPackDetectionResult detectLevelGamePackForMap(const LevelMapDocument& document, const QString& projectGameKey = {},
	const QString& installationGameKey = {}, const QString& explicitPackHint = {});

// Finds the best matching mod pack ids for a list of `_tb_mod` folder names
// under `gamePackId`.
QStringList matchLevelModPacksForFolders(const QString& gamePackId, const QStringList& modFolders,
	const QVector<LevelModPack>& extraModPacks = {});

// Project manifest keys stored in ProjectManifest::extraFields (schema v2
// compatible).
QString levelGamePackManifestKey();
QString levelModPacksManifestKey();
QString projectLevelGamePackId(const ProjectManifest& manifest);
QStringList projectLevelModPackIds(const ProjectManifest& manifest);
void setProjectLevelGamePack(ProjectManifest* manifest, const QString& gamePackId, const QStringList& modPackIds);

// Custom pack import/discovery: supports SlopStudio `.sloppack.json` files
// (kind "game" or "mod") and TrenchBroom `GameConfig.cfg` files.
bool loadCustomLevelPackFile(const QString& path, LevelGamePack* gameOut, LevelModPack* modOut, LevelPackKind* kindOut, QString* error = nullptr);
void discoverCustomLevelPacks(const QStringList& searchPaths, QVector<LevelGamePack>* gamesOut, QVector<LevelModPack>* modsOut,
	QStringList* warnings = nullptr);

// Serialization & export helpers.
QJsonObject levelGamePackJson(const LevelGamePack& pack);
QJsonObject levelModPackJson(const LevelModPack& pack);
QJsonObject levelResolvedPackJson(const LevelResolvedPack& resolved, bool includeFullCatalogues = false);
QByteArray exportLevelPackJson(const LevelResolvedPack& resolved);
QString exportLevelPackFgd(const LevelResolvedPack& resolved);
QString exportLevelPackDef(const LevelResolvedPack& resolved);
QStringList levelResolvedPackSummaryLines(const LevelResolvedPack& resolved);

} // namespace slopstudio
