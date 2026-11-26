// Built-in idTech4 entity catalogue: a minimal fallback for Doom 3-family maps
// when no game or project entityDef files load.
//
// This catalogue is used only when neither the project nor the active game
// installation provides any entityDef declarations; a game's own definitions
// always replace it.
//
// The facts in these tables (class names, spawn classes, key names, the type
// the game code reads each key as, and the code's own defaults) come from id
// Software's GPL release of the DOOM 3 source,
// https://github.com/id-Software/DOOM-3/tree/a9c49da5afb18201d31e3f0a429a037e56ce2b9a/neo
// (GNU General Public License, version 3 or later, with id's additional
// terms). Only facts were taken: every description is SlopStudio's own
// wording, no comment text from that source is reproduced, and no commercial
// .def data was read or copied.
//
// - idEntity keys (name, model, skin, target, bind, hide, _color, noshadows,
//   gui, cinematic, neverDormant, angle) and the refSound keys (s_shader,
//   s_volume ...): game/Entity.cpp (idEntity::Spawn,
//   idGameEdit::ParseSpawnArgsToRenderEntity and ParseSpawnArgsToRefSound),
//   with the sound units from sound/sound.h.
// - worldspawn: game/WorldSpawn.cpp (gravity, no_stamina, call), game/Player.cpp
//   (no_Weapons), tools/compilers/dmap/usurface.cpp (inlineAllStatics) and
//   idlib/MapFile.cpp (removeEntities, overrideMaterial, forceEntityNames,
//   moveFuncGroups); the gravity default is DEFAULT_GRAVITY_STRING in
//   game/Game_local.h.
// - Player starts: game/Misc.cpp (idPlayerStart, including the teleport keys),
//   game/Game_local.cpp (the info_player_start and info_player_deathmatch
//   class names and initial) and game/Player.cpp (spawn skin and targets).
//   The editor box follows the pm_bboxwidth and pm_normalheight defaults in
//   game/gamesys/SysCvar.cpp.
// - light: game/Light.cpp (idGameEdit::ParseSpawnArgsToRenderLight and
//   idLight::Spawn) and tools/compilers/dmap/map.cpp (the light class name and
//   noPrelight).
// - func_static and func_emitter: game/Misc.cpp (idStaticEntity,
//   idFuncEmitter) and tools/compilers/dmap/usurface.cpp (inline, which dmap
//   applies to the func_static class name).
// - Movers: game/Mover.cpp (idMover, idMover_Binary, idDoor, idPlat,
//   idMover_Periodic, idRotater, idBobber, idPendulum).
// - Triggers: game/Trigger.cpp (idTrigger, idTrigger_Multi, idTrigger_Hurt,
//   idTrigger_Count, idTrigger_Timer). trigger_once is idTrigger_Multi with a
//   wait of -1, which that code treats as fire once and then remove.
// - speaker: game/Sound.cpp (idSound); path_corner and info_location:
//   game/Misc.cpp (idPathCorner, idLocationEntity) and game/Game_local.cpp
//   (SpreadLocations); target_null: game/Target.cpp (idTarget).
// - Editor keys follow DoomEdit, tools/radiant/ECLASS.CPP (EClass_InitFromDict)
//   and tools/radiant/EntityDlg.cpp (editor_mover makes the angle controls
//   edit movedir, so only func_door, the one class that reads movedir, sets it).
//
// The class name to spawn class mapping lives in id's commercial .def data,
// not in the GPL code. Where the code does not settle it, it follows the
// Inheritance section of each class's page on modwiki.net, as archived by the
// Internet Archive in December 2009, for example
// https://web.archive.org/web/20091218095331/http://www.modwiki.net:80/wiki/Func_door_%28entity%29
// (the modwiki.dhewm3.org mirror sits behind a bot check), and the spawnclass
// section of id's own https://iddevnet.dhewm3.org/doom3/entitydefs.html.
//
// Editor colours and sizes are SlopStudio's choices, except the player box
// above. trigger_relay, trigger_count, trigger_timer and info_location are
// point classes because their code never uses a touch volume (info_location
// reads only its origin). Left out: func_group, which has no spawn class
// (idlib/MapFile.cpp merges it into the world only when worldspawn sets
// moveFuncGroups); func_elevator, whose floor keys need more than a minimal
// catalogue; and the light keys falloff and nodiffuse, which this code never
// reads.

#include "core/entity_builtin_idtech4.h"

#include "core/entity_builtin_catalogue.h"
#include "core/idtech4_decl.h"
#include "core/level_idtech4.h"

#include <QCoreApplication>

#include <span>

namespace slopstudio {

namespace {

// ---------------------------------------------------------------------------
// Table rows
//
// Each class is a synthetic entityDef: key/value pairs exactly as a Doom 3
// .def file would spell them, read by the same code that reads a game's
// files. A pair whose `translate` is true holds SlopStudio's own description
// (the value of an editor_usage or editor_<type> <key> pair), marked with
// QT_TRANSLATE_NOOP in the "SlopStudioIdTech4Catalogue" context and
// translated when the catalogue is built; every other value is a technical
// identifier or a default and stays as the game spells it.
//
// A class lists its own pairs first and then up to three shared sets; the
// first pair of a key wins, as idDict::SetDefaults keeps the keys a
// declaration already has.
// ---------------------------------------------------------------------------

struct Pair {
	const char* key = "";
	const char* value = "";
	bool translate = false;
};

struct Decl {
	const char* name = "";
	std::span<const Pair> own;
	std::span<const Pair> shared1 = {};
	std::span<const Pair> shared2 = {};
	std::span<const Pair> shared3 = {};
};

// Shared key sets --------------------------------------------------------------

// idEntity::Spawn and idGameEdit::ParseSpawnArgsToRenderEntity (game/Entity.cpp).
constexpr Pair kEntityKeys[] = {
	{"editor_var name", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Unique name that other entities and scripts use to refer to this entity."), true},
	{"editor_model model", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Model, particle system or brush model the entity shows."), true},
	{"editor_var skin", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Skin declaration that replaces the materials on the model."), true},
	{"editor_var target", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity triggered when this one fires; add target1, target2 and so on for more."), true},
	{"editor_var bind", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity this one is attached to and moves with."), true},
	{"hide", "0"},
	{"editor_bool hide", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the entity starts hidden."), true},
	{"_color", "1 1 1"},
	{"editor_color _color", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Colour passed to the entity's materials, each channel from 0 to 1."), true},
	{"editor_bool noshadows", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the entity casts no shadows."), true},
	{"editor_gui gui", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "GUI shown on the model's GUI surfaces."), true},
	{"cinematic", "0"},
	{"editor_bool cinematic", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the entity keeps running while a cinematic plays."), true},
	{"neverDormant", "0"},
	{"editor_bool neverDormant", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the entity never goes dormant while out of the player's sight."), true},
	{"editor_float angle", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Facing in degrees around the vertical axis."), true},
};

// idGameEdit::ParseSpawnArgsToRefSound (game/Entity.cpp); units from sound/sound.h.
constexpr Pair kSoundKeys[] = {
	{"editor_snd s_shader", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound shader the entity plays."), true},
	{"editor_float s_volume", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Volume change in decibels, replacing the sound shader's own when set."), true},
	{"editor_float s_mindistance", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Distance in metres within which the sound plays at full volume, replacing the shader's value when set."), true},
	{"editor_float s_maxdistance", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Distance in metres beyond which the sound is silent, replacing the shader's value when set."), true},
	{"editor_float s_shakes", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "How much the sound shakes the view of players near it."), true},
	{"s_diversity", "-1"},
	{"editor_float s_diversity", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Fixes which of the shader's sounds plays, from 0 to 1; -1 picks one at random each time."), true},
	{"editor_bool s_waitfortrigger", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the sound waits to be triggered instead of starting with the map."), true},
	{"editor_bool s_omni", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the sound fades with distance but plays equally from every speaker."), true},
	{"editor_bool s_looping", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to repeat the sound continuously."), true},
	{"editor_bool s_occlusion", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the sound travels in a straight line instead of flowing through portals."), true},
	{"editor_bool s_global", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to play the sound at full volume everywhere."), true},
	{"editor_bool s_unclamped", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the calculated volume is not capped at full scale."), true},
	{"editor_int s_soundClass", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound class used to fade groups of sounds together."), true},
};

// Keys every mover reads: idMover, idMover_Binary and idMover_Periodic and its
// subclasses (game/Mover.cpp).
constexpr Pair kMoverKeys[] = {
	{"solid", "1"},
	{"editor_bool solid", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 0 so the mover does not block movement."), true},
	{"editor_bool nopush", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the mover does not push entities out of its way."), true},
	{"damage", "0"},
	{"editor_float damage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Damage dealt each time an entity blocks the mover."), true},
};

// idMover_Binary::Spawn and its move handling (game/Mover.cpp), shared by doors
// and platforms.
constexpr Pair kBinaryMoverKeys[] = {
	{"editor_var team", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Movers sharing a team name move together as one."), true},
	{"editor_bool toggle", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the mover stays at each end until it is triggered again."), true},
	{"editor_bool continuous", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the mover keeps cycling between its two positions."), true},
	{"editor_var guiTarget", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity whose GUI is told the mover's state; add guiTarget2 and so on for more."), true},
	{"editor_var triggerBlocked", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity triggered when something blocks the mover."), true},
	{"editor_var buddy", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity whose shaderParm7 this mover sets; add buddy2 and so on for more."), true},
	{"updateStatus", "0"},
	{"editor_int updateStatus", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 2 to set each buddy's shaderParm7 to 1 when the mover opens and 0 when it closes."), true},
	{"editor_snd snd_open", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played when the mover sets off from its start position."), true},
	{"editor_snd snd_close", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played when the mover sets off back to its start position."), true},
	{"editor_snd snd_opened", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played when the mover reaches its far position."), true},
};

// idTrigger::Spawn (game/Trigger.cpp).
constexpr Pair kTriggerBaseKeys[] = {
	{"editor_var call", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Script function called each time the trigger fires."), true},
};

// idTrigger_Multi::Spawn, CheckFacing and Event_Touch (game/Trigger.cpp).
constexpr Pair kTriggerKeys[] = {
	{"wait", "0.5"},
	{"editor_float wait", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds before the trigger can fire again; -1 fires once and removes it."), true},
	{"random", "0"},
	{"editor_float random", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Random variation in seconds added to or taken from wait."), true},
	{"delay", "0"},
	{"editor_float delay", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds between activation and firing the targets."), true},
	{"random_delay", "0"},
	{"editor_float random_delay", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Random variation in seconds added to or taken from delay."), true},
	{"editor_var requires", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Inventory item the activator must carry for the trigger to fire."), true},
	{"removeItem", "0"},
	{"editor_int removeItem", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to take the required item from the activator."), true},
	{"triggerFirst", "0"},
	{"editor_bool triggerFirst", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to ignore touches until another entity has triggered this one once."), true},
	{"editor_bool toggleTriggerFirst", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to ignore touches again after each touch until it is triggered."), true},
	{"triggerWithSelf", "0"},
	{"editor_bool triggerWithSelf", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to pass the trigger itself, not the activator, to its targets."), true},
	{"editor_bool anyTouch", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so players and any other entity can touch it."), true},
	{"editor_bool noTouch", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so touching does nothing; only other entities can fire it."), true},
	{"editor_bool noClient", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so only entities other than players can touch it."), true},
	{"editor_bool flashlight_trigger", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the flashlight beam fires the trigger instead of touch."), true},
	{"editor_bool facing", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so a player must face along the trigger's angle to fire it."), true},
	{"angleLimit", "30"},
	{"editor_float angleLimit", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "With facing set, the widest angle in degrees between the player's view and the trigger's angle."), true},
};

// idPlayerStart as a spawn spot (game/Player.cpp, idPlayer::SelectInitialSpawnPoint).
constexpr Pair kPlayerStartKeys[] = {
	{"editor_var skin", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Skin given to the player who spawns here."), true},
	{"editor_var target", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity triggered when a player spawns here; add target1, target2 and so on for more."), true},
	{"editor_float angle", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Direction in degrees the player faces on spawning."), true},
};

// Classes ----------------------------------------------------------------------

constexpr Pair kWorldspawn[] = {
	{"spawnclass", "idWorldspawn"},
	{"editor_color", "0 0 0"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "The map's world entity: it holds the structural brushes and the map-wide settings."), true},
	{"gravity", "1066"},
	{"editor_float gravity", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Gravity for the map in units per second squared."), true},
	{"editor_bool no_stamina", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to turn off player stamina, so running never tires."), true},
	{"editor_bool no_Weapons", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to keep the player's weapons put away on this map."), true},
	{"editor_var call", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Script function started when the map loads; further keys starting with call start more."), true},
	{"editor_bool inlineAllStatics", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so dmap builds every func_static model into the world geometry."), true},
	{"editor_var removeEntities", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Class name whose entities are removed when the map loads; further keys starting with it remove more."), true},
	{"editor_mat overrideMaterial", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Material put on every brush and patch face when the map loads."), true},
	{"editor_bool forceEntityNames", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to give every unnamed entity a name when the map loads."), true},
	{"editor_bool moveFuncGroups", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to merge the brushes of every func_group into the world when the map loads."), true},
};

constexpr Pair kInfoPlayerStart[] = {
	{"spawnclass", "idPlayerStart"},
	{"editor_color", "1 0 0"},
	{"editor_mins", "-16 -16 0"},
	{"editor_maxs", "16 16 74"},
	{"editor_showangle", "1"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Single-player start: the player spawns here."), true},
};

constexpr Pair kInfoPlayerDeathmatch[] = {
	{"spawnclass", "idPlayerStart"},
	{"editor_color", "1 0 1"},
	{"editor_mins", "-16 -16 0"},
	{"editor_maxs", "16 16 74"},
	{"editor_showangle", "1"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Multiplayer spawn point."), true},
	{"editor_bool initial", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the spot is used for the first spawns when a match starts."), true},
};

constexpr Pair kInfoPlayerTeleport[] = {
	{"spawnclass", "idPlayerStart"},
	{"editor_color", "0.8 0 0.4"},
	{"editor_mins", "-16 -16 0"},
	{"editor_maxs", "16 16 74"},
	{"editor_showangle", "1"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Teleport destination: triggering it moves the activating player here."), true},
	{"editor_float angle", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Direction in degrees the player faces on arrival."), true},
	{"push", "300"},
	{"editor_float push", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "In multiplayer, speed in units per second the player is pushed forward on arrival."), true},
	{"editor_bool visualFx", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to play a teleport effect, with fading sound, before the player moves."), true},
	{"editor_float teleportDelay", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "With visualFx set, seconds the effect plays before the player moves."), true},
	{"editor_mat mtr_teleportFx", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "With visualFx set, material drawn over the player's view during the effect."), true},
	{"visualEffect", "0"},
	{"editor_float visualEffect", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds the player watches through the visualView camera before arriving; 0 skips it."), true},
	{"editor_var visualView", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Camera entity the player watches through for visualEffect seconds before arriving."), true},
};

constexpr Pair kLight[] = {
	{"spawnclass", "idLight"},
	{"editor_color", "0 1 0"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_light", "1"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Point or projected light; triggering it switches it off and on or steps it through its levels."), true},
	{"light_radius", "300 300 300"},
	{"editor_var light_radius", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Point light: half the size of its box on each axis, in units."), true},
	{"light_center", "0 0 0"},
	{"editor_var light_center", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Point light: offset from the origin of the point its shadows are cast from."), true},
	{"editor_var light_origin", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Light position when it differs from the entity origin."), true},
	{"editor_var light_rotation", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Light orientation as a 3x3 matrix, used in place of rotation and angle."), true},
	{"editor_var light_target", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Projected light: vector from the origin to the centre of the far end; needs light_up and light_right."), true},
	{"editor_var light_up", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Projected light: vector giving the height of the projection."), true},
	{"editor_var light_right", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Projected light: vector giving the width of the projection."), true},
	{"light_start", "0 0 0"},
	{"editor_var light_start", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Projected light: offset from the origin where the light begins."), true},
	{"editor_var light_end", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Projected light: offset from the origin where the light ends; light_target when unset."), true},
	{"texture", "lights/squarelight1"},
	{"editor_mat texture", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Light material that shapes and colours the light."), true},
	{"editor_color _color", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Light colour, each channel from 0 to 1."), true},
	{"noshadows", "0"},
	{"editor_bool noshadows", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the light casts no shadows."), true},
	{"nospecular", "0"},
	{"editor_bool nospecular", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the light adds no specular highlights."), true},
	{"parallel", "0"},
	{"editor_bool parallel", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the light's rays are parallel, as sunlight's are."), true},
	{"noPrelight", "0"},
	{"editor_bool noPrelight", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 for a light that will move, so dmap does not build its static shadows."), true},
	{"start_off", "0"},
	{"editor_bool start_off", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the light starts switched off."), true},
	{"levels", "1"},
	{"editor_int levels", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Brightness steps; each trigger dims the light one step until it goes out."), true},
	{"count", "1"},
	{"editor_int count", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Number of triggers needed before the light reacts."), true},
	{"break", "0"},
	{"editor_bool break", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the next trigger breaks the light instead of switching it."), true},
	{"health", "0"},
	{"editor_int health", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Non-zero makes the light breakable by damage; it then needs a model."), true},
	{"editor_model broken", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Model shown once the light breaks; when unset, the model name with _broken added is tried."), true},
	{"editor_bool nonsolid", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so a breakable light's model does not block movement."), true},
};

constexpr Pair kFuncStatic[] = {
	{"spawnclass", "idStaticEntity"},
	{"editor_color", "0 0.5 0.8"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Brush or model that does not move; it can still be bound, hidden or shown."), true},
	{"editor_bool inline", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so dmap builds the model into the world geometry; the entity then does nothing in game."), true},
	{"editor_bool solid", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the model blocks movement."), true},
	{"editor_bool runGui", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to keep the entity's GUIs updating every frame; costly, so use it sparingly."), true},
};

constexpr Pair kFuncDoor[] = {
	{"spawnclass", "idDoor"},
	{"editor_color", "0 0.4 1"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_mover", "1"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sliding door that opens when touched or triggered; doors sharing a team move as one."), true},
	{"editor_float movedir", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Opening direction as a yaw angle in degrees; -1 opens upwards and -2 downwards."), true},
	{"editor_float angle", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Opening direction used when movedir is unset, with the same values; it does not turn the door."), true},
	{"speed", "400"},
	{"editor_float speed", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Speed in units per second when time is not set."), true},
	{"editor_float time", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds each move takes; when set it replaces speed."), true},
	{"wait", "3"},
	{"editor_float wait", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds the door stays open before closing; -1 keeps it open."), true},
	{"lip", "8"},
	{"editor_float lip", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Units of the door left showing when it is fully open."), true},
	{"triggersize", "120"},
	{"editor_float triggersize", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "How far in units the automatic touch volume reaches out from the door's faces."), true},
	{"crusher", "0"},
	{"editor_bool crusher", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the door does not reverse when blocked."), true},
	{"start_open", "0"},
	{"editor_bool start_open", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the door starts open."), true},
	{"no_touch", "0"},
	{"editor_bool no_touch", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so touching does not open the door; only triggering does."), true},
	{"editor_int locked", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "1 locks the door until triggered, which unlocks and opens it; 2 makes that trigger only unlock it."), true},
	{"editor_snd snd_locked", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played when someone touches the door while it is locked."), true},
	{"editor_snd snd_unlocked", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played when the door is unlocked."), true},
	{"editor_var requires", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Inventory item the activator must carry to open the door."), true},
	{"removeItem", "0"},
	{"editor_int removeItem", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to take the required item from the activator."), true},
	{"editor_var syncLock", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Door that must be closed before this one will open."), true},
	{"editor_float delay", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "With continuous set, seconds before the first cycle starts."), true},
	{"editor_var triggerOpened", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity triggered when the door finishes opening."), true},
	{"editor_var triggerClosed", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity triggered when the door finishes closing."), true},
};

constexpr Pair kFuncMover[] = {
	{"spawnclass", "idMover"},
	{"editor_color", "0 0.4 1"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Brush or model that scripts move and rotate."), true},
	{"accel_time", "0"},
	{"editor_float accel_time", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds spent speeding up at the start of each scripted move."), true},
	{"decel_time", "0"},
	{"editor_float decel_time", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds spent slowing down at the end of each scripted move."), true},
	{"move_time", "1"},
	{"editor_float move_time", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds each scripted move takes when move_speed is 0."), true},
	{"move_speed", "0"},
	{"editor_float move_speed", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Speed in units per second for scripted moves; 0 uses move_time instead."), true},
	{"editor_int health", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Non-zero lets the mover be damaged; when destroyed it triggers its targets."), true},
	{"editor_var guiTarget", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Entity whose GUI is told the mover's state; add guiTarget2 and so on for more."), true},
	{"editor_snd snd_accel", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played as a move starts speeding up."), true},
	{"editor_snd snd_move", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played while the mover moves."), true},
	{"editor_snd snd_decel", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Sound played as a move slows down."), true},
};

constexpr Pair kFuncRotating[] = {
	{"spawnclass", "idRotater"},
	{"editor_color", "0 0.4 1"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Brush or model that spins at a steady speed; triggering it starts or stops it."), true},
	{"speed", "100"},
	{"editor_float speed", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Spin speed in degrees per second."), true},
	{"editor_bool start_on", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so it spins from the start of the map."), true},
	{"x_axis", "0"},
	{"editor_bool x_axis", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to spin around the X axis instead of the vertical axis."), true},
	{"y_axis", "0"},
	{"editor_bool y_axis", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to spin around the Y axis instead of the vertical axis."), true},
};

constexpr Pair kFuncBobbing[] = {
	{"spawnclass", "idBobber"},
	{"editor_color", "0 0.4 1"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Brush or model that bobs to and fro along one axis."), true},
	{"speed", "4"},
	{"editor_float speed", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Timing of the bob; larger values make each cycle take longer."), true},
	{"height", "32"},
	{"editor_float height", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "How far the entity bobs along the chosen axis."), true},
	{"phase", "0"},
	{"editor_float phase", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Offset into the cycle in seconds, to put several bobbers out of step."), true},
	{"x_axis", "0"},
	{"editor_bool x_axis", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to bob along the X axis instead of the vertical axis."), true},
	{"y_axis", "0"},
	{"editor_bool y_axis", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to bob along the Y axis instead of the vertical axis."), true},
};

constexpr Pair kFuncPendulum[] = {
	{"spawnclass", "idPendulum"},
	{"editor_color", "0 0.4 1"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Brush or model that swings to and fro around its origin."), true},
	{"speed", "30"},
	{"editor_float speed", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Size of the swing; larger values swing further."), true},
	{"editor_float freq", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Swing frequency; when unset it is worked out from the pendulum's length and gravity."), true},
	{"phase", "0"},
	{"editor_float phase", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Offset into the swing in seconds, to put several pendulums out of step."), true},
};

constexpr Pair kFuncPlat[] = {
	{"spawnclass", "idPlat"},
	{"editor_color", "0 0.4 1"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Platform that rises when a player steps on it or it is triggered; build it at its raised position."), true},
	{"speed", "100"},
	{"editor_float speed", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Speed in units per second when time is not set."), true},
	{"editor_float time", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds each move takes; when set it replaces speed."), true},
	{"wait", "1"},
	{"editor_float wait", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds the platform stays raised before lowering again; -1 keeps it raised."), true},
	{"lip", "8"},
	{"editor_float lip", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Units taken off the platform's own height when height is not set."), true},
	{"editor_float height", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Distance in units the platform lowers from where it is built; its own height minus lip when unset."), true},
	{"accel_time", "0.25"},
	{"editor_float accel_time", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds spent speeding up at the start of each move."), true},
	{"decel_time", "0.25"},
	{"editor_float decel_time", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds spent slowing down at the end of each move."), true},
	{"no_touch", "0"},
	{"editor_bool no_touch", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so stepping on the platform does nothing; only triggering moves it."), true},
};

constexpr Pair kFuncEmitter[] = {
	{"spawnclass", "idFuncEmitter"},
	{"editor_color", "0.4 0.8 1"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_rotatable", "1"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Particle effect placed in the map; triggering it stops or restarts the effect."), true},
	{"editor_model model", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Particle system the emitter shows."), true},
	{"editor_bool start_off", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the emitter starts stopped; triggering it starts the effect."), true},
	{"editor_bool cycleTrigger", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so each trigger restarts the effect instead of stopping it."), true},
};

constexpr Pair kTriggerOnce[] = {
	{"spawnclass", "idTrigger_Multi"},
	{"editor_color", "1 0.5 0"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Touch volume that fires its targets once and is then removed."), true},
	{"wait", "-1"},
};

constexpr Pair kTriggerMultiple[] = {
	{"spawnclass", "idTrigger_Multi"},
	{"editor_color", "1 0.5 0"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Touch volume that fires its targets each time it is touched, after a wait."), true},
};

constexpr Pair kTriggerRelay[] = {
	{"spawnclass", "idTrigger_Multi"},
	{"editor_color", "1 0.5 0"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Point trigger that passes activation on to its targets, with an optional delay."), true},
};

constexpr Pair kTriggerHurt[] = {
	{"spawnclass", "idTrigger_Hurt"},
	{"editor_color", "1 0.2 0"},
	{"editor_mins", "?"},
	{"editor_maxs", "?"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Volume that damages entities touching it; triggering it switches it on or off."), true},
	{"on", "1"},
	{"editor_bool on", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 0 so the volume starts switched off."), true},
	{"delay", "1.0"},
	{"editor_float delay", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds between hurts while an entity stays inside."), true},
	{"def_damage", "damage_painTrigger"},
	{"editor_var def_damage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Damage declaration applied to entities that touch the volume."), true},
};

constexpr Pair kTriggerCount[] = {
	{"spawnclass", "idTrigger_Count"},
	{"editor_color", "1 0.5 0"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Fires its targets once it has been triggered a set number of times."), true},
	{"count", "1"},
	{"editor_int count", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Number of activations needed before it fires its targets."), true},
	{"delay", "0"},
	{"editor_float delay", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds between reaching the count and firing the targets."), true},
	{"editor_bool repeat", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 to start counting again after firing instead of being removed."), true},
};

constexpr Pair kTriggerTimer[] = {
	{"spawnclass", "idTrigger_Timer"},
	{"editor_color", "1 0.5 0"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Fires its targets repeatedly while switched on; triggering it switches it on or off."), true},
	{"wait", "1"},
	{"editor_float wait", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds between firings; a negative value fires only once each time it is switched on."), true},
	{"random", "1"},
	{"editor_float random", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Random variation in seconds added to or taken from wait."), true},
	{"delay", "0"},
	{"editor_float delay", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds from being switched on to the first firing."), true},
	{"start_on", "0"},
	{"editor_bool start_on", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Set to 1 so the timer runs from the start of the map."), true},
	{"editor_var onName", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "When set, only the entity with this name can switch the timer on."), true},
	{"editor_var offName", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "When set, only the entity with this name can switch the timer off."), true},
};

constexpr Pair kTargetNull[] = {
	{"spawnclass", "idTarget"},
	{"editor_color", "0.3 0.3 1"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Named point that other entities and scripts use as a position or aiming target."), true},
};

constexpr Pair kPathCorner[] = {
	{"spawnclass", "idPathCorner"},
	{"editor_color", "0.5 0.3 0"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Waypoint for monster and script paths; target the next corner to chain them."), true},
};

constexpr Pair kSpeaker[] = {
	{"spawnclass", "idSound"},
	{"editor_color", "0 0.8 0.8"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Plays a sound at its position; triggering it starts or stops the sound."), true},
	{"wait", "0"},
	{"editor_float wait", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Seconds between automatic replays; 0 turns the replay timer off."), true},
	{"random", "0"},
	{"editor_float random", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Random variation in seconds added to or taken from wait."), true},
};

constexpr Pair kInfoLocation[] = {
	{"spawnclass", "idLocationEntity"},
	{"editor_color", "0 0.6 0.3"},
	{"editor_mins", "-8 -8 -8"},
	{"editor_maxs", "8 8 8"},
	{"editor_usage", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Names the area it stands in, and the areas joined to it, for the player's HUD."), true},
	{"editor_var location", QT_TRANSLATE_NOOP("SlopStudioIdTech4Catalogue", "Location name shown on the HUD; the entity name is used when unset."), true},
};

constexpr Decl kDecls[] = {
	{"worldspawn", kWorldspawn, kEntityKeys},
	{"info_player_start", kInfoPlayerStart, kPlayerStartKeys, kEntityKeys},
	{"info_player_deathmatch", kInfoPlayerDeathmatch, kPlayerStartKeys, kEntityKeys},
	{"info_player_teleport", kInfoPlayerTeleport, kEntityKeys},
	{"light", kLight, kEntityKeys, kSoundKeys},
	{"func_static", kFuncStatic, kEntityKeys, kSoundKeys},
	{"func_door", kFuncDoor, kBinaryMoverKeys, kMoverKeys, kEntityKeys},
	{"func_mover", kFuncMover, kMoverKeys, kEntityKeys},
	{"func_rotating", kFuncRotating, kMoverKeys, kEntityKeys},
	{"func_bobbing", kFuncBobbing, kMoverKeys, kEntityKeys},
	{"func_pendulum", kFuncPendulum, kMoverKeys, kEntityKeys},
	{"func_plat", kFuncPlat, kBinaryMoverKeys, kMoverKeys, kEntityKeys},
	{"func_emitter", kFuncEmitter, kEntityKeys},
	{"trigger_once", kTriggerOnce, kTriggerKeys, kTriggerBaseKeys, kEntityKeys},
	{"trigger_multiple", kTriggerMultiple, kTriggerKeys, kTriggerBaseKeys, kEntityKeys},
	{"trigger_relay", kTriggerRelay, kTriggerKeys, kTriggerBaseKeys, kEntityKeys},
	{"trigger_hurt", kTriggerHurt, kTriggerBaseKeys, kEntityKeys},
	{"trigger_count", kTriggerCount, kTriggerBaseKeys, kEntityKeys},
	{"trigger_timer", kTriggerTimer, kEntityKeys},
	{"target_null", kTargetNull, kEntityKeys},
	{"path_corner", kPathCorner, kEntityKeys},
	{"speaker", kSpeaker, kSoundKeys, kEntityKeys},
	{"info_location", kInfoLocation, kEntityKeys},
};

} // namespace

QString builtinIdTech4EntityCatalogueSource()
{
	return QStringLiteral("builtin:idtech4");
}

EntityDefinitionCatalogue builtinIdTech4EntityDefinitions()
{
	const QString source = builtinIdTech4EntityCatalogueSource();
	QVector<IdTech4EntityDecl> decls;
	decls.reserve(static_cast<qsizetype>(std::size(kDecls)));
	for (const Decl& row : kDecls) {
		IdTech4EntityDecl decl;
		decl.name = QString::fromLatin1(row.name);
		decl.sourcePath = source;
		for (const std::span<const Pair>& part : {row.own, row.shared1, row.shared2, row.shared3}) {
			for (const Pair& pair : part) {
				const QString key = QString::fromLatin1(pair.key);
				if (decl.contains(key)) {
					continue;
				}
				decl.keys.append({key, pair.translate ? QCoreApplication::translate("SlopStudioIdTech4Catalogue", pair.value) : QString::fromLatin1(pair.value)});
			}
		}
		decls.append(decl);
	}
	EntityDefinitionCatalogue catalogue = entityDefinitionsFromIdTech4Decls(decls);
	catalogue.sourcePaths = {source};
	catalogue.sourceFormats = {EntityDefinitionFormat::Doom3EntityDef};
	return catalogue;
}

EntityDefinitionCatalogue builtinEntityDefinitionsForMap(const LevelMapDocument& document)
{
	if (levelMapIsIdTech4(document)) {
		return builtinIdTech4EntityDefinitions();
	}
	return builtinEntityDefinitions(builtinEntityGameForMap(document));
}

} // namespace slopstudio
