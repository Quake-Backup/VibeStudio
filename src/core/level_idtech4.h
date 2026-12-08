#pragma once

// idTech4 (Doom 3, Quake 4, Prey, The Dark Mod) maps in the Levels editor.
//
// An idTech4 `.map` is the Radiant text-map form idTech3 maps use (brushDef3
// brushes, patchDef2/patchDef3 patches, full material paths), so it loads as
// `LevelMapFormat::Quake3Map` and shares that format's tools. What sets it
// apart is `LevelMapDocument::engineFamily == "idTech4"`, recognised from the
// file's `Version <n>` header or an explicit engine hint. Code that behaves
// differently for idTech4 asks `levelMapIsIdTech4()` rather than the format.
//
// Format reference: id Software's DOOM-3 GPL source, neo/idlib/MapFile.cpp
// (idMapFile::Parse, idMapEntity::Parse) at a9c49da5, GPL-3.0-or-later; read
// for behaviour, not copied. See docs/CREDITS.md.

#include "core/level_map.h"

#include <QString>

#include <array>

namespace slopstudio {

// The engine family string an idTech4 map's document carries.
inline constexpr char kLevelMapIdTech4Family[] = "idTech4";

// The `Version` header new maps are written with: 2 for Doom 3, Prey and The
// Dark Mod, 3 for Quake 4.
inline constexpr int kLevelMapDoom3MapVersion = 2;
inline constexpr int kLevelMapQuake4MapVersion = 3;

// Whether an engine hint (a CLI or Levels engine choice, already lower-cased
// and with `_` turned into `-`) names idTech4: idtech4, doom3, quake4, prey,
// darkmod and their spellings.
bool levelMapEngineHintIsIdTech4(const QString& normalizedHint);

// Whether the document is an idTech4 map.
bool levelMapIsIdTech4(const LevelMapDocument& document);

// The number on the map's `Version` header, read from its first token that is
// not a comment; 0 when the map has none (every non-idTech4 map, and idTech4
// maps written without one, which id's loader reads as version 1).
double levelMapIdTech4Version(const LevelMapDocument& document);

// The document's format as people know it: "idTech4 MAP (Version 2)" for an
// idTech4 map, otherwise levelMapFormatDisplayName(document.format).
QString levelMapDocumentFormatDisplayName(const LevelMapDocument& document);

// The material name a new brush is written with. The studio's defaults are
// Quake III's short editor names (common/caulk); idTech4 names its materials
// in full, so in an idTech4 map those take the textures/ prefix. Every other
// name, and every name in other maps, is returned as given.
QString levelMapAuthoredMaterialName(const LevelMapDocument& document, const QString& name);

// --- Entity keys --------------------------------------------------------------
//
// idTech4 entities are named by their `name` key, which every entity carries
// and which must be unique in the map (idGameLocal refuses a second entity of
// one name). Other entities point at it with `target`, `target0`, `target1`
// and so on (any digits follow), and attach to it with `bind`. Script
// functions are named by `call` (triggers and the like) and by every key that
// starts with `call` on worldspawn (idWorldspawn::Spawn's MatchPrefix).

inline constexpr char kLevelMapIdTech4NameKey[] = "name";

// "target" for `target` and `target<digits>`, "bind" for `bind`, otherwise
// empty. Case-insensitive, as idDict matches keys.
QString levelMapIdTech4LinkKind(const QString& key);

// Whether `key` names a script function to call on an entity of the given
// kind. Recognises `call`, worldspawn `call*`, and Quake 4 callback keys
// (`call_enter`, `call_spawned`, `script_init`, `script_death`,
// `script_postHeal`, `spawn_script_*`, `enter_script`, `exit_script`,
// `gui_parm_script*`).
bool levelMapIdTech4IsScriptCallKey(const QString& key, bool worldspawn);

// Whether a property on an entity invokes a script function, including Quake 4
// numbered `call<n>` and `gui_parm<n>` keys whose value holds a qualified
// `namespace::function` name.
bool levelMapIdTech4IsEntityScriptCall(const LevelMapProperty& property, bool worldspawn, bool quake4 = false);

// Splits a script-call key's value into its function name (first whitespace
// token) and any trailing arguments (e.g. "ns::fn arg1 $ent" -> "ns::fn",
// {"arg1", "$ent"}).
void levelMapIdTech4ParseScriptCallValue(const QString& rawValue, QString* functionName, QStringList* arguments = nullptr);

// The entity's `name` value; empty when it has none.
QString levelMapIdTech4EntityName(const LevelMapEntity& entity);

// Worldspawn's optional `script` key (Quake 4, e.g. "maps/airdefense.script").
QString levelMapIdTech4WorldspawnScriptKey(const LevelMapEntity& entity);

// --- Entity orientation ---------------------------------------------------------
//
// An idTech4 entity turns by its `rotation` key, nine numbers giving the rows
// of a 3x3 matrix, or failing that by `angle`, a turn in degrees about +Z
// (idGameEdit::ParseSpawnArgsToRenderEntity). Row i is where the entity's
// local axis i points in the world, so a local point p lands at
// origin + p.x * row0 + p.y * row1 + p.z * row2.

using LevelMapIdTech4Axis = std::array<double, 9>;

inline constexpr LevelMapIdTech4Axis kLevelMapIdTech4IdentityAxis {{1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0}};

// The entity's axis. `explicitRotation`, when given, says whether a `rotation`
// or non-zero `angle` key set it. A `rotation` value that does not hold nine
// finite numbers is ignored, as idDict::GetMatrix's sscanf leaves the default.
LevelMapIdTech4Axis levelMapIdTech4EntityAxis(const LevelMapEntity& entity, bool* explicitRotation = nullptr);

// Whether the axis is the identity to within `tolerance` per element.
bool levelMapIdTech4AxisIsIdentity(const LevelMapIdTech4Axis& axis, double tolerance = 1e-9);

// The `rotation` value for an axis, nine numbers as Radiant writes them.
QString levelMapIdTech4RotationText(const LevelMapIdTech4Axis& axis);

// The axis for a turn of `degrees` about +Z, as `angle` gives it.
LevelMapIdTech4Axis levelMapIdTech4YawAxis(double degrees);

// The product a * b of two axes in the row form above: the turn b, then a.
LevelMapIdTech4Axis levelMapIdTech4MultiplyAxes(const LevelMapIdTech4Axis& a, const LevelMapIdTech4Axis& b);

// --- Entity frames ---------------------------------------------------------------
//
// idTech4 keeps the brushes and patches of an entity other than worldspawn in
// that entity's own frame: a file point p stands at origin + axis(p) in the
// world, and the game draws the entity's brush model there. Its brushDef3
// texture matrices stay anchored to the world under a move (idMapBrushSide::
// GetTextureVectors adds the origin to the texture offset), so only a turn
// changes them. Three-point brush faces are written in world coordinates
// (idMapBrush::ParseQ3 subtracts the origin as it reads them) and are left
// alone. The Levels document holds world coordinates throughout; maps
// convert on load and on save (core/level_map.cpp).

struct LevelMapIdTech4Frame {
	LevelMapVec3 origin {0.0, 0.0, 0.0, true};
	LevelMapIdTech4Axis axis = kLevelMapIdTech4IdentityAxis;

	[[nodiscard]] bool hasTurn() const;
	[[nodiscard]] bool isIdentity() const;
	// Same origin and axis to within a thousandth of a unit.
	[[nodiscard]] bool sameAs(const LevelMapIdTech4Frame& other) const;
};

// The frame an entity's primitives are stored in: its `origin` (zero when
// missing) and its axis. Worldspawn's frame is the identity. An axis that is
// not a rotation (scaled or skewed) is not applied: `turnIgnored`, when given,
// is set then, and the frame keeps the origin only.
LevelMapIdTech4Frame levelMapIdTech4EntityFrame(const LevelMapEntity& entity, bool* turnIgnored = nullptr);

// Moves a brush between its entity's frame and the world. Faces with an
// explicit plane (brushDef3) move, with their texture matrices kept on the
// same texels; three-point faces are already in world coordinates and stay.
// The geometry always moves; false means a turned texture matrix could not be
// carried exactly and was kept as written.
bool levelMapIdTech4BrushToWorld(LevelMapBrush* brush, const LevelMapIdTech4Frame& frame);
bool levelMapIdTech4BrushToFrame(LevelMapBrush* brush, const LevelMapIdTech4Frame& frame);

// Moves a patch's control points between the frame and the world, and its
// bounds with them.
void levelMapIdTech4PatchToWorld(LevelMapPatch* patch, const LevelMapIdTech4Frame& frame);
void levelMapIdTech4PatchToFrame(LevelMapPatch* patch, const LevelMapIdTech4Frame& frame);

// --- Lights ---------------------------------------------------------------------
//
// What an idTech4 light lights, read the way idGameEdit::
// ParseSpawnArgsToRenderLight reads its keys: `light_origin` (else `origin`),
// `light_rotation` (else `rotation`, else `angle`); a point light is a box of
// `light_radius` half-extents (else `light`, default 300) about the origin
// with its shadows cast from `light_center`; a projected light has
// `light_target`, `light_right` and `light_up` (all three or none) and
// optionally `light_start` and `light_end`, all relative to the origin in the
// light's axes.

struct LevelMapIdTech4LightVolume {
	bool valid = false;
	bool projected = false;
	// True when only some of target, right and up are given: the game then
	// refuses the light ("has bad target info") and nothing is lit.
	bool badTarget = false;
	LevelMapVec3 origin;
	// Where shadows are cast from (point lights).
	LevelMapVec3 center;
	LevelMapVec3 radius;
	// The volume's outline in world coordinates, as line segments.
	QVector<std::array<LevelMapVec3, 2>> edges;
};

// --- Game-relative files ------------------------------------------------------------
//
// Entity keys name files relative to the game folder ("guis/door.gui"). The
// folders those resolve against, most specific first: the folder that holds
// the map's `maps` folder (the game or mod folder the map is in), then the
// project root. Paths only; nothing is read.
QStringList levelMapIdTech4AssetRoots(const QString& mapPath, const QString& projectRoot);

// The GUI keys an entity shows GUIs through: gui, gui2, gui3.
bool levelMapIdTech4IsGuiKey(const QString& key);

// --- Curves -------------------------------------------------------------------------
//
// A spline an entity follows (func_splinemover and others): the first key
// starting with `curve_`, as idEntity::GetSpline reads it, with the curve
// type after the prefix (CatmullRomSpline, nubs, nurbs, or a B-spline for
// anything else) and the value "N ( x y z x y z ... )", points relative to
// the entity's origin.

struct LevelMapIdTech4Curve {
	bool valid = false;
	QString key;
	QString type;
	// The control points and a polyline through the curve, in the world.
	QVector<LevelMapVec3> controlPoints;
	QVector<LevelMapVec3> samples;
	// Set when the value could not be read in full: fewer points than its
	// count, or a malformed group.
	bool truncated = false;
};

LevelMapIdTech4Curve levelMapIdTech4EntityCurve(const LevelMapEntity& entity);

// Whether the entity is a light: class `light`, or a light's keys.
bool levelMapIdTech4EntityIsLight(const LevelMapEntity& entity);
LevelMapIdTech4LightVolume levelMapIdTech4LightVolume(const LevelMapEntity& entity);

// A light's settings as the Light editor edits them, read from and written to
// the keys above: `light_radius`, `light_center`; `light_target`,
// `light_right`, `light_up`, `light_start`, `light_end`; `_color`; `texture`
// (the light's material); `noshadows`, `nospecular`, `nodiffuse` and
// `parallel` (rays from one direction, as for a sun), each "1" when set.
struct LevelMapIdTech4LightSettings {
	bool projected = false;
	LevelMapVec3 radius {300.0, 300.0, 300.0, true};
	LevelMapVec3 center {0.0, 0.0, 0.0, true};
	LevelMapVec3 target {0.0, 0.0, -256.0, true};
	LevelMapVec3 right {128.0, 0.0, 0.0, true};
	LevelMapVec3 up {0.0, 128.0, 0.0, true};
	bool hasStart = false;
	LevelMapVec3 start {0.0, 0.0, 0.0, true};
	bool hasEnd = false;
	LevelMapVec3 end {0.0, 0.0, -256.0, true};
	// Three numbers from 0 to 1 as `_color` holds them; empty for none (white).
	QString colour;
	QString material;
	bool noShadows = false;
	bool noSpecular = false;
	bool noDiffuse = false;
	bool parallel = false;
};

LevelMapIdTech4LightSettings levelMapIdTech4LightSettings(const LevelMapEntity& entity);

// The keys that give `entity` these settings: pairs to set (only those whose
// value changes, numbers compared as numbers) and keys to take off (the other
// kind's keys, and switches turned off).
void levelMapIdTech4LightKeyChanges(const LevelMapEntity& entity, const LevelMapIdTech4LightSettings& settings, QVector<LevelMapProperty>* set,
	QStringList* remove);

// Gives entity `entityId` these settings as one undo step (core/level_map.cpp).
// False with `error` when the entity is missing or a key cannot be written;
// true and no step when nothing changes.
bool applyLevelMapIdTech4Light(LevelMapDocument* document, int entityId, const LevelMapIdTech4LightSettings& settings, QString* error = nullptr);

} // namespace slopstudio
