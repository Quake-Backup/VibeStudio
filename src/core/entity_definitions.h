#pragma once

// Entity definition catalogues.
//
// A map is not just geometry: every point and brush entity has a classname, a
// set of keys, and spawnflags whose meaning lives outside the map file. Without
// a catalogue the studio can show a `classname` string but cannot say whether it
// is real, what its keys mean, or which spawnflag bit is which.
//
// Formats parsed, all of them plain text and all publicly documented:
// - Radiant `.def`: the `/*QUAKED <classname> (r g b) (mins) (maxs) FLAGS`
//   comment block used by GtkRadiant, NetRadiant and q3map2
//   (https://github.com/TTimo/GtkRadiant). QuakeC `.qc` sources carry the same
//   block, so they parse through the same path.
// - Valve `.fgd`: the Forge Game Data format used by Hammer, TrenchBroom and
//   J.A.C.K. (https://developer.valvesoftware.com/wiki/FGD).
// - Quake III `.ent`: the entity definition list q3map2 emits.
// - Doom 3 `entityDef` declarations: the `def/*.def` files of Doom 3, Quake 4,
//   Prey and The Dark Mod, loose or inside `.pk4` packages, read with the
//   editor keys DoomEdit reads (neo/tools/radiant/ECLASS.CPP in id Software's
//   GPL DOOM-3 source) and the inheritance idDeclEntityDef resolves. See
//   core/idtech4_decl.h for the text rules.
//
// Nothing here ships a game's definitions; the studio reads whatever the user
// points it at.

#include "core/idtech4_decl.h"
#include "core/level_map.h"
#include "core/operation_state.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace slopstudio {

struct GameInstallationProfile;

enum class EntityDefinitionFormat {
	Unknown,
	RadiantDef,   // /*QUAKED ... */ blocks, in .def or .qc
	ValveFgd,
	Quake3Ent,
	Doom3EntityDef,   // entityDef declarations, in .def (idTech4)
};

// What DoomEdit draws or edits specially for a class (the ECLASS_ show flags of
// neo/tools/radiant/QERTYPES.H), from the class's editor_ keys and, for a few
// classes, its name. Bits of EntityClassDefinition::editorFlags.
enum class EntityClassEditorFlag : quint32 {
	Light = 1u << 0,       // editor_light, or the class `light`
	Rotatable = 1u << 1,   // editor_rotatable (and editor_env)
	ShowAngle = 1u << 2,   // editor_showangle: draw the `angle` arrow
	Mover = 1u << 3,       // editor_mover
	Environment = 1u << 4, // editor_env, or a class named env_*
	CombatNode = 1u << 5,  // editor_combatnode
	Path = 1u << 6,        // the class `path`
	CameraView = 1u << 7,  // the class `target_null`
	Worldspawn = 1u << 8,  // the class `worldspawn`
	Speaker = 1u << 9,     // the class `speaker`
	Particle = 1u << 10,   // func_emitter and func_splat
	Liquid = 1u << 11,     // func_liquid
	Ragdoll = 1u << 12,    // editor_ragdoll
};

enum class EntityClassKind {
	Unknown,
	Point,
	Brush,
	// An FGD @BaseClass, inherited but never placed; or a Doom 3 entityDef the
	// editor does not offer (no editor_ key, editor_ignore, or its own
	// editor_visibility "hidden"), such as a projectile or damage declaration:
	// kept out of class pickers, though the game can still spawn it.
	Base,
};

enum class EntityKeyType {
	String,
	Integer,
	Real,
	Choices,
	Flags,
	TargetSource,
	TargetDestination,
	Color,
	Vector,
	Angle,
	Sound,
	Model,
	Texture,
	Boolean,
};

struct EntityKeyChoice {
	QString value;
	QString label;
};

struct EntityKeyDefinition {
	QString key;
	EntityKeyType type = EntityKeyType::String;
	QString typeId;
	QString displayName;
	QString description;
	QString defaultValue;
	bool required = false;
	QVector<EntityKeyChoice> choices;
};

struct EntitySpawnflagDefinition {
	// Bit index, 0-31. The map stores the value as a summed integer.
	int bit = 0;
	QString name;
	QString description;
	bool defaultOn = false;
};

struct EntityClassDefinition {
	QString className;
	EntityClassKind kind = EntityClassKind::Unknown;
	QString description;
	QStringList baseClasses;
	QVector<EntityKeyDefinition> keys;
	QVector<EntitySpawnflagDefinition> spawnflags;
	// Editor hints. `hasSize` is false when the format gave no bounding box.
	bool hasSize = false;
	double mins[3] = {-8.0, -8.0, -8.0};
	double maxs[3] = {8.0, 8.0, 8.0};
	bool hasColor = false;
	int color[3] = {220, 220, 220};
	QString modelHint;
	// A file path, or `<package>!<entry>` for a file inside a package (see
	// entityDefinitionSourceInPackage), or `builtin:<id>` for a built-in
	// catalogue.
	QString sourcePath;
	int sourceLine = 0;
	// The format the class was read from; Unknown for the built-in Quake
	// catalogues.
	EntityDefinitionFormat sourceFormat = EntityDefinitionFormat::Unknown;

	// Doom 3 entityDef facts, empty for the other formats. `spawnClass` is the
	// game class that runs the entity (idDoor), `scriptObject` the script
	// object it constructs, `spawnFunction` the script function that spawns it
	// instead of a class; all three come from the resolved declaration, so an
	// inherited value counts. `defaultMaterial` is editor_material, the
	// material a new brush of the class gets.
	QString spawnClass;
	QString scriptObject;
	QString spawnFunction;
	QString defaultMaterial;
	// EntityClassEditorFlag bits.
	quint32 editorFlags = 0;

	[[nodiscard]] bool keyForName(const QString& key, EntityKeyDefinition* out = nullptr) const;
	[[nodiscard]] bool hasEditorFlag(EntityClassEditorFlag flag) const;
	// Whether the game can spawn the class from its own keys: a Doom 3 class
	// with a spawnclass or spawnfunc. True for every other format, which has
	// no such rule.
	[[nodiscard]] bool isSpawnable() const;
};

struct EntityDefinitionCatalogue {
	QStringList sourcePaths;
	QVector<EntityDefinitionFormat> sourceFormats;
	// Sorted by class name, with base classes already folded into the classes
	// that inherit them.
	QVector<EntityClassDefinition> classes;
	int pointClassCount = 0;
	int brushClassCount = 0;
	int baseClassCount = 0;
	QStringList warnings;
	QString error;
	// True when the load was cancelled; the catalogue is then empty.
	bool cancelled = false;

	[[nodiscard]] bool isEmpty() const;
	[[nodiscard]] bool classForName(const QString& className, EntityClassDefinition* out = nullptr) const;
	[[nodiscard]] QStringList classNames() const;
};

enum class EntityIssueSeverity {
	Info,
	Warning,
	Error,
};

struct EntityValidationIssue {
	EntityIssueSeverity severity = EntityIssueSeverity::Warning;
	QString code;
	QString message;
	int entityId = -1;
	QString className;
	QString key;
	int line = 0;
};

struct EntityValidationReport {
	QString mapName;
	int entityCount = 0;
	int knownClassCount = 0;
	int unknownClassCount = 0;
	int issueCount = 0;
	int warningCount = 0;
	int errorCount = 0;
	// Classnames used by the map that the catalogue does not define.
	QStringList unknownClassNames;
	// Targets referenced with no matching targetname, and the reverse. For an
	// idTech4 map: target keys naming no entity's `name`, and the names of
	// target_ entities nothing links to.
	QStringList danglingTargets;
	QStringList unreachableTargetNames;
	// idTech4 only: `bind` values naming no entity.
	QStringList danglingBindTargets;
	QVector<EntityValidationIssue> issues;
	QStringList warnings;

	[[nodiscard]] OperationState state() const;
};

// Progress and cancellation for a load that reads packages. Both are called
// on the loading thread.
struct EntityDefinitionLoadControl {
	std::function<bool()> isCancelled;
	// Steps done, steps in all, and the package or file being read.
	std::function<void(int completed, int total, const QString& item)> progress;
};

// Where an idTech4 game reads entityDefs from, lowest precedence first.
struct IdTech4EntityDefinitionSources {
	QStringList packagePaths;
	QStringList folderPaths;

	[[nodiscard]] bool isEmpty() const;
};

QString entityDefinitionFormatId(EntityDefinitionFormat format);
QString entityDefinitionFormatDisplayName(EntityDefinitionFormat format);
QString entityClassKindId(EntityClassKind kind);
QString entityKeyTypeId(EntityKeyType type);
EntityKeyType entityKeyTypeFromId(const QString& id);
// Stable ids of the set EntityClassEditorFlag bits ("light", "rotatable",
// "show-angle", "mover", "environment", "combat-node", "path", "camera-view",
// "worldspawn", "speaker", "particle", "liquid", "ragdoll").
QStringList entityClassEditorFlagIds(quint32 flags);

EntityDefinitionFormat detectEntityDefinitionFormat(const QString& path, const QByteArray& bytes);

// Parses one file. `format` may be Unknown to auto-detect.
EntityDefinitionCatalogue parseEntityDefinitions(const QString& path, const QByteArray& bytes, EntityDefinitionFormat format = EntityDefinitionFormat::Unknown);

// Loads every `.def`, `.fgd`, `.ent` and `.qc` file under the given paths
// (files or directories) and merges them, resolving FGD base-class inheritance
// and Doom 3 `inherit` keys. A `.pk4`, `.pk3` or `.zip` path contributes the
// `def/*.def` files inside it, later packages overriding earlier ones, as
// loadIdTech4EntityDefinitions reads them.
EntityDefinitionCatalogue loadEntityDefinitions(const QStringList& paths, bool recursive = true);

// Loads the Doom 3 entityDefs a game would see from these packages and
// folders, both lowest precedence first. Doom 3's rules: only `def/*.def`
// (no subfolders) counts; a file in a folder replaces a package's file of the
// same path, and a later package or folder replaces an earlier one's; the
// surviving files are read in name order and the first declaration of a name
// wins ("previously defined" in Doom 3). A folder is a game or mod folder
// holding `def/`, or the `def` folder itself. Packages the archive reader
// cannot open are reported in `warnings`. Safe to run off the interface
// thread.
EntityDefinitionCatalogue loadIdTech4EntityDefinitions(const QStringList& packagePaths, const QStringList& folderPaths,
	const EntityDefinitionLoadControl& control = {});

// Where an idTech4 map's entityDefs come from: the installation's base game
// folder (its `.pk4` packages in name order, as Doom 3 mounts them, with the
// installation's base and mod packages) when `installation` is an idTech4
// one, then the project root (its own `.pk4` packages and `def/`). Either
// may be missing; paths that do not exist, and folders without a `def/`
// folder, are left out, so an empty result means there is nothing to read.
IdTech4EntityDefinitionSources idTech4EntityDefinitionSources(const GameInstallationProfile* installation, const QString& projectRootPath);

// Classes from Doom 3 entityDef declarations whose names are unique (keep the
// first of a name, as Doom 3 does): inheritance resolved, editor keys mapped,
// sorted by class name. Used for a game's files and for built-in catalogues
// written as declarations.
EntityDefinitionCatalogue entityDefinitionsFromIdTech4Decls(const QVector<IdTech4EntityDecl>& decls);

// Splits a `<package>!<entry>` source path. False for a plain file path.
bool entityDefinitionSourceInPackage(const QString& sourcePath, QString* packagePath = nullptr, QString* entryPath = nullptr);

// Ordered directories a project would keep definitions in, relative to a
// project root: used so the studio can find them without being told.
QStringList entityDefinitionSearchPaths(const QString& projectRootPath);

// Checks the map's entities against the catalogue. An idTech4 map
// (levelMapIsIdTech4) is checked by idTech4's rules: `name` identifies an
// entity and must be unique, target and bind keys name other entities, an
// entity that owns brushes or patches needs `model` equal to its name, and a
// class needs a spawnclass or spawnfunc to spawn.
EntityValidationReport validateLevelMapEntities(const LevelMapDocument& document, const EntityDefinitionCatalogue& catalogue);

// Human-readable help for one key of one class, for the entity inspector.
QString entityKeyHelpText(const EntityClassDefinition& definition, const QString& key);
QStringList entityClassSummaryLines(const EntityClassDefinition& definition);
QStringList entityValidationLines(const EntityValidationReport& report);
QString entityValidationText(const EntityValidationReport& report);
QJsonObject entityDefinitionCatalogueJson(const EntityDefinitionCatalogue& catalogue);
QJsonObject entityValidationReportJson(const EntityValidationReport& report);

} // namespace slopstudio
