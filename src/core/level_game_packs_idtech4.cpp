// Built-in idTech 4 game packs and mod packs.
//
// Covers Doom 3, Quake 4 (Version 3), Prey (2006), The Dark Mod, and Enemy
// Territory: Quake Wars, plus major expansions and mods (Doom 3: Resurrection
// of Evil, Classic Doom 3, dhewm3 / RBDOOM-3-BFG Extensions, and Q4Max).
//
// Builds on SlopStudio's built-in idTech 4 catalogue (`builtinIdTech4EntityDefinitions`)
// and layers game-specific and mod-specific entity definitions (with accurate
// spawnClass and DoomEdit editor flags) plus smart filter tags. Public engine
// interface facts only (from GPL DOOM-3, dhewm3, RBDOOM-3-BFG, The Dark Mod,
// and public SDK/community references); all descriptions are original
// SlopStudio wording. See docs/CREDITS.md.

#include "core/level_game_packs_p.h"

#include "core/entity_builtin_idtech4.h"

#include <QCoreApplication>

#include <span>

namespace slopstudio::detail {

namespace {

using K = EntityKeyType;
using EF = EntityClassEditorFlag;

constexpr quint32 efBit(EF flag)
{
	return static_cast<quint32>(flag);
}

constexpr PackRgb kColorPlayer {0.25f, 0.85f, 0.35f};
constexpr PackRgb kColorTeamRed {0.95f, 0.28f, 0.28f};
constexpr PackRgb kColorTeamBlue {0.28f, 0.56f, 0.96f};
constexpr PackRgb kColorNeutral {0.92f, 0.84f, 0.34f};
constexpr PackRgb kColorMonster {0.90f, 0.30f, 0.28f};
constexpr PackRgb kColorWeapon {0.95f, 0.68f, 0.22f};
constexpr PackRgb kColorAmmo {0.82f, 0.58f, 0.28f};
constexpr PackRgb kColorItem {0.30f, 0.72f, 0.96f};
constexpr PackRgb kColorHealth {0.28f, 0.88f, 0.62f};
constexpr PackRgb kColorLight {0.98f, 0.92f, 0.42f};
constexpr PackRgb kColorBrush {0.26f, 0.64f, 0.84f};
constexpr PackRgb kColorTrigger {0.86f, 0.44f, 0.90f};
constexpr PackRgb kColorTarget {0.68f, 0.52f, 0.96f};
constexpr PackRgb kColorPath {0.42f, 0.88f, 0.88f};
constexpr PackRgb kColorMisc {0.68f, 0.74f, 0.82f};
constexpr PackRgb kColorPortal {0.28f, 0.92f, 0.56f};

constexpr PackBox kBoxPlayer {{-16, -16, 0}, {16, 16, 68}};
constexpr PackBox kBoxSmall {{-8, -8, -8}, {8, 8, 8}};
constexpr PackBox kBoxItem {{-12, -12, 0}, {12, 12, 16}};
constexpr PackBox kBoxMonster {{-20, -20, 0}, {20, 20, 72}};
constexpr PackBox kBoxLarge {{-32, -32, 0}, {32, 32, 96}};
constexpr PackBox kBoxBoss {{-48, -48, 0}, {48, 48, 128}};

// ---------------------------------------------------------------------------
// Shared idTech 4 Smart Filter Tags
// ---------------------------------------------------------------------------

constexpr PackTagSpec kIdTech4SmartTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Visportal"), LevelFilterTagMatch::Texture, "textures/editor/visportal,*visportal", "textures/editor/visportal"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Caulk"), LevelFilterTagMatch::Texture, "textures/common/caulk,*caulk", "textures/common/caulk"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clip"), LevelFilterTagMatch::Texture, "textures/common/clip,textures/common/full_clip", "textures/common/clip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player Clip"), LevelFilterTagMatch::Texture, "textures/common/player_clip,*playerclip", "textures/common/player_clip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monster Clip"), LevelFilterTagMatch::Texture, "textures/common/monster_clip,*monsterclip", "textures/common/monster_clip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Moveable Clip"), LevelFilterTagMatch::Texture, "textures/common/moveable_clip", "textures/common/moveable_clip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AAS Solid"), LevelFilterTagMatch::Texture, "textures/common/aassolid,textures/common/aasobstacle", "textures/common/aassolid"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadow"), LevelFilterTagMatch::Texture, "textures/common/shadow,textures/common/shadow2", "textures/common/shadow"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nodraw"), LevelFilterTagMatch::Texture, "textures/common/nodraw,textures/common/nodrawsolid", "textures/common/nodraw"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers"), LevelFilterTagMatch::ClassName, "trigger_*", "textures/common/trigmulti"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lights"), LevelFilterTagMatch::ClassName, "light*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speakers"), LevelFilterTagMatch::ClassName, "speaker*,atdm:ambient*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters and AI"), LevelFilterTagMatch::ClassName, "monster_*,char_*,atdm:ai_*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Movers"), LevelFilterTagMatch::ClassName, "func_door*,func_mover*,func_plat*,func_elevator*,func_rotating*,func_bobbing*,func_pendulum*,atdm:mover_*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Paths"), LevelFilterTagMatch::ClassName, "path_*", ""},
};

// ---------------------------------------------------------------------------
// Shared idTech 4 Entity Key Groups
// ---------------------------------------------------------------------------

constexpr PackEntityRow kId4EntityBase[] = {
	packKey("name", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Unique entity name referenced by targets and scripts.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Entity triggered when this entity fires.")),
	packKey("bind", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Parent entity this one attaches to.")),
	packKey("hide", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start hidden until triggered.")),
	packKey("noshadows", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disable stencil shadow volume casting.")),
};

constexpr PackEntityRow kId4AiKeys[] = {
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Initial facing yaw in degrees.")),
	packKey("team", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Faction index controlling hostility.")),
	packKey("health", K::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional hit-point override.")),
	packKey("trigger", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stay dormant until triggered.")),
	packKey("hide", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hide until triggered to spawn/teleport in.")),
	packKey("teleport", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport in with hell-portal effect when triggered.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First path_* node or entity triggered on death.")),
	packKey("def_dropDeathItem", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Item entityDef dropped on death.")),
};

constexpr PackEntityRow kId4ItemKeys[] = {
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Item orientation yaw.")),
	packKey("inv_item", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Whether the item enters player inventory.")),
	packKey("respawn", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer respawn interval in seconds.")),
};

// ---------------------------------------------------------------------------
// Doom 3 Extended Entities (layered atop builtinIdTech4EntityDefinitions)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kDoom3ExtraEntities[] = {
	// Additional Funcs, Portals & Mechanics
	packBrush("func_elevator", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multi-floor lift driven by floor positions and GUI call buttons.")),
	packSpawnClass("idElevator"),
	packEditorFlags(efBit(EF::Mover)),
	packUses(kId4EntityBase),
	packKey("move_speed", K::Real, "120", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vertical travel speed in units/sec.")),
	packKey("floorPos_1", K::Vector, "0 0 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Origin coordinates for floor 1.")),
	packKey("floorPos_2", K::Vector, "0 0 128", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Origin coordinates for floor 2.")),
	packKey("floor", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starting floor index.")),
	packKey("statusGui", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GUI entity displaying the current floor.")),
	packBrush("func_portal", kColorPortal, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script-controlled visportal shutter.")),
	packSpawnClass("idFuncPortal"),
	packUses(kId4EntityBase),
	packKey("start_on", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start with the portal closed.")),
	packPoint("func_portal_sky", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Origin of a 3D skybox portal area.")),
	packSpawnClass("idPortalSky"),
	packBrush("func_liquid", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic surface-ripple liquid brush.")),
	packSpawnClass("idLiquid"),
	packEditorFlags(efBit(EF::Liquid)),
	packBrush("func_forcefield", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Physics impulse field pushing entities or projectiles.")),
	packSpawnClass("idForceField"),
	packUses(kId4EntityBase),
	packKey("uniform", K::Vector, "0 0 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Constant directional force vector.")),
	packKey("explosion", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Outward radial force magnitude.")),
	packKey("start_on", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enable forcefield at map start.")),
	packBrush("func_fracture", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shatterable glass or brittle panel brush.")),
	packSpawnClass("idBrittleFracture"),
	packUses(kId4EntityBase),
	packKey("health", K::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to fracture.")),
	packPoint("func_fx", kColorMisc, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays a named .fx special effect declaration.")),
	packSpawnClass("idEntityFx"),
	packUses(kId4EntityBase),
	packKey("fx", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "FX declaration name (from fx/*.fx).")),
	packKey("start", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trigger automatically at map start.")),
	packPoint("func_splat", kColorMisc, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projects a decal onto nearby world geometry when triggered.")),
	packSpawnClass("idFuncSplat"),
	packEditorFlags(efBit(EF::Particle)),
	packKey("mtr_splat", K::Texture, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decal material name.")),
	packPoint("func_cameraview", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Live security camera viewpoint rendered onto a GUI surface.")),
	packSpawnClass("idCameraView"),
	packEditorFlags(efBit(EF::CameraView) | efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("fov", K::Real, "90", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Camera field of view in degrees.")),
	packPoint("func_securitycamera", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sweeping security camera triggering alarms on sight.")),
	packSpawnClass("idSecurityCamera"),
	packUses(kId4EntityBase),
	packKey("sweepAngle", K::Real, "90", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horizontal sweep range in degrees.")),
	packKey("sightThreshold", K::Real, "0.1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Detection sensitivity.")),
	packPoint("func_beam", kColorLight, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Visual energy beam connecting this entity to its target.")),
	packSpawnClass("idBeam"),
	packUses(kId4EntityBase),
	packKey("skin", K::Texture, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Beam material.")),
	packKey("width", K::Real, "4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Beam width in units.")),
	packPoint("func_itemremove", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Removes an inventory item from the player when triggered.")),
	packSpawnClass("idItemRemover"),
	packKey("remove", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inventory item name to remove.")),
	packPoint("func_remove", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deletes all targeted entities from the map when triggered.")),
	packSpawnClass("idTarget_Remove"),
	packUses(kId4EntityBase),
	packPoint("func_aas_portal", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Toggles monster AAS navigation through a doorway.")),
	packSpawnClass("idFuncAASPortal"),
	packPoint("func_aas_obstacle", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Toggles an AAS navigation obstacle.")),
	packSpawnClass("idFuncAASObstacle"),
	packPoint("info_locationSeparator", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Splits info_location flood-fill across a visportal.")),
	packSpawnClass("idLocationSeparatorEntity"),
	packPoint("info_vacuum", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marks an exterior Martian vacuum zone draining oxygen.")),
	packSpawnClass("idVacuumEntity"),
	packPoint("info_vacuumSeparator", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Airlock seal separating pressurised rooms from vacuum.")),
	packSpawnClass("idVacuumSeparatorEntity"),
	packPoint("info_player_teleport", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination where the player is teleported on trigger.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arrival yaw.")),

	// Additional Triggers & Targets
	packBrush("trigger_fade", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fades the player's screen to a chosen RGBA colour.")),
	packSpawnClass("idTarget_FadeEntity"),
	packKey("fadeColor", K::Color, "0 0 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target screen fade RGB colour.")),
	packKey("fadeTime", K::Real, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fade duration in seconds.")),
	packBrush("trigger_entityname", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires only when touched by the specifically named entity.")),
	packSpawnClass("idTrigger_EntityName"),
	packUses(kId4EntityBase),
	packKey("entityname", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Name of the entity required to trip the trigger.")),
	packBrush("trigger_flashlight", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires when illuminated by the player's flashlight.")),
	packSpawnClass("idTrigger_Multi"),
	packUses(kId4EntityBase),
	packPoint("target_callobjectfunction", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Calls a script function on all targeted entities.")),
	packSpawnClass("idTarget_CallObjectFunction"),
	packUses(kId4EntityBase),
	packKey("call", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script function name.")),
	packPoint("target_endlevel", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transitions to the next campaign map when triggered.")),
	packSpawnClass("idTarget_EndLevel"),
	packUses(kId4EntityBase),
	packKey("nextMap", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map path to load next (e.g. game/mars_city2).")),
	packPoint("target_give", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grants inventory items or weapons to the player.")),
	packSpawnClass("idTarget_Give"),
	packUses(kId4EntityBase),
	packPoint("target_setkeyval", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Modifies a spawnarg on all targeted entities.")),
	packSpawnClass("idTarget_SetKeyVal"),
	packUses(kId4EntityBase),
	packKey("keyval", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pair in 'key;value' format.")),
	packPoint("target_setshaderparm", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Updates shaderParm values on targeted entities.")),
	packSpawnClass("idTarget_SetShaderParm"),
	packUses(kId4EntityBase),
	packPoint("target_tip", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shows a HUD objective or tip message.")),
	packSpawnClass("idTarget_Tip"),
	packUses(kId4EntityBase),
	packKey("title", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tip heading.")),
	packKey("text_infoTip", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tip body text.")),
	packPoint("target_fadeSoundClass", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fades a sound class's volume over time.")),
	packSpawnClass("idTarget_FadeSoundClass"),
	packUses(kId4EntityBase),

	// AI Path Nodes
	packPoint("path_wait", kColorPath, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pauses a patrolling AI for `wait` seconds.")),
	packSpawnClass("idPathCorner"),
	packUses(kId4EntityBase),
	packKey("wait", K::Real, "2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pause duration in seconds.")),
	packPoint("path_anim", kColorPath, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays a named animation once an AI reaches this node.")),
	packSpawnClass("idPathCorner"),
	packUses(kId4EntityBase),
	packKey("anim", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animation name to play.")),
	packPoint("path_turn", kColorPath, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Turns an AI toward this node's `angle`.")),
	packSpawnClass("idPathCorner"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("path_waitfortrigger", kColorPath, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Holds a patrolling AI until triggered.")),
	packSpawnClass("idPathCorner"),
	packUses(kId4EntityBase),
	packPoint("path_hide", kColorPath, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hides the AI on arrival.")),
	packSpawnClass("idPathCorner"),
	packUses(kId4EntityBase),
	packPoint("path_jump", kColorPath, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directs an AI to leap toward the next node.")),
	packSpawnClass("idPathCorner"),
	packUses(kId4EntityBase),
	packPoint("ai_combat_node", kColorPath, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cover or ambush position for ranged AI.")),
	packSpawnClass("idCombatNode"),
	packEditorFlags(efBit(EF::CombatNode) | efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),

	// Doom 3 Monsters
	packPoint("monster_zombie_base", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standard shambling UAC zombie.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_zombie_fat", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy wrench-wielding zombie.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_zombie_commando", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tendril-whipping zombie commando.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_zombie_commando_cgun", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaingun-armed zombie commando.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_zsec_pistol", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Z-Sec security guard with pistol.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_zsec_shotgun", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Z-Sec security guard with shotgun.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_zsec_machinegun", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Z-Sec security guard with machine gun.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_imp", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Agile leaping and fireball-throwing Imp.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_pinky", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cybernetic charging Pinky demon.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_trite", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swarming spider-like Trite.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_tick", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Explosive spider-like Tick.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_maggot", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-headed crawling Maggot.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_wraith", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short-range teleporting Wraith.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_cherub", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying lunging Cherub.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_flying_lostsoul", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Charging flaming Lost Soul.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_flying_cacodemon", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating lightning-spitting Cacodemon.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_revenant", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shoulder-missile skeletal Revenant.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_mancubus", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arm-cannon heavy Mancubus.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_archvile", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Demon-summoning flame-wave Arch-Vile.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_hellknight", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Towering plasma-throwing Hell Knight.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_boss_vagary", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Telekinetic spider-queen Vagary boss.")),
	packSpawnClass("idAI_Vagary"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_boss_sabaoth", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "BFG-armed cyber-tank Sabaoth boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_boss_guardian", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blind Seeker-guided Guardian of Hell boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_boss_cyberdemon", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Final Hell-portal Cyberdemon boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),

	// Doom 3 Weapons, Ammo, Health & Moveables
	packPoint("weapon_pistol", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "UAC Pistol pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_shotgun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pump-action Shotgun pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_machinegun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MG-88 Machine Gun pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_chaingun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mach-2 Chaingun pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_handgrenade", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hand Grenades pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_plasmagun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Series 3 Plasma Gun pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_rocketlauncher", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Launcher pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_bfg", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "BFG 9000 pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_chainsaw", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mixom Chainsaw pickup.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_soulcube", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Soul Cube artifact weapon.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_bullets_small", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pistol bullets.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_shells_small", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shotgun shells.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_clip_small", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Machine gun clip.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_belt_small", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaingun ammo belt.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_cells_small", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plasma cells.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_rockets_small", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket pack.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_bfg_small", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "BFG cell.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_medkit", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large Medkit (+25 health).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_medkit_small", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Small Medkit (+15 health).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_armor_security", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Security Armour (+50 armour).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_armor_shard", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armour Shard (+5 armour).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_pda", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Collectible UAC PDA holding emails, audio logs, and clearance codes.")),
	packSpawnClass("idPDA"),
	packUses(kId4ItemKeys),
	packKey("pda_name", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "PDA declaration name.")),
	packPoint("item_keycard", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Security clearance keycard.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("moveable_explodingbarrel", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Physics-simulated explosive fuel barrel.")),
	packSpawnClass("idExplodingBarrel"),
	packUses(kId4EntityBase),
	packPoint("moveable_base", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rigid-body physics prop.")),
	packSpawnClass("idMoveable"),
	packUses(kId4EntityBase),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "LWO or ASE prop model.")),
	packKey("mass", K::Real, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rigid-body mass.")),
	packPoint("env_ragdoll_base", kColorMisc, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Articulated ragdoll corpse entity.")),
	packSpawnClass("idAFEntity_Generic"),
	packEditorFlags(efBit(EF::Ragdoll)),
	packUses(kId4EntityBase),
	packKey("articulatedFigure", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Articulated figure (.af) declaration.")),
};

// ---------------------------------------------------------------------------
// Quake 4 Entities (idTech 4 Version 3)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kQuake4Entities[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake 4 adds Version 3 map metadata, ambient lighting, and MP gametype declarations.")),
	packKey("gravity", K::Real, "1066", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map gravity acceleration.")),
	packKey("music", K::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Background music shader.")),
	packKey("mp_gametypes", K::String, "dm tdm tourney ctf arena_ctf", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supported multiplayer gametypes.")),
	packPoint("info_player_team_marine", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marine team multiplayer spawn point.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_team_strogg", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg team multiplayer spawn point.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_teleport", kColorPortal, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleporter exit point in Quake 4 SP and MP maps.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exit facing yaw.")),
	packPoint("item_ctf_marineflag", kColorTeamBlue, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marine CTF flag.")),
	packSpawnClass("rvItemCTFFlag"),
	packUses(kId4ItemKeys),
	packPoint("item_ctf_stroggflag", kColorTeamRed, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg CTF flag.")),
	packSpawnClass("rvItemCTFFlag"),
	packUses(kId4ItemKeys),
	packBrush("func_jumppad", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena jump pad launching players toward its target.")),
	packSpawnClass("rvJumpPad"),
	packUses(kId4EntityBase),
	packKey("fx", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jump pad activation FX.")),
	packPoint("func_spawner", kColorMonster, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic Quake 4 AI wave/encounter spawner.")),
	packSpawnClass("rvSpawner"),
	packUses(kId4EntityBase),
	packKey("def_spawn", K::String, "monster_strogg_marine", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "EntityDef classname spawned on trigger.")),
	packKey("count", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Total entities spawned (-1 = infinite).")),
	packKey("max_active", K::Integer, "4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum simultaneously alive spawned AI.")),
	packKey("delay", K::Real, "2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds between spawns.")),
	packPoint("func_effect", kColorMisc, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays a Quake 4 .fx particle effect.")),
	packSpawnClass("rvClientEffect"),
	packUses(kId4EntityBase),
	packKey("fx", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "FX declaration name.")),
	packKey("start_off", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start inactive until triggered.")),
	packKey("loop", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Loop effect continuously.")),
	packPoint("vehicle_walker", kColorTeamBlue, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pilotable SMC Heavy Walker assault mech.")),
	packSpawnClass("rvVehicleWalker"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packPoint("vehicle_hovertank", kColorTeamBlue, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pilotable SMC Hovertank.")),
	packSpawnClass("rvVehicleHoverpad"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packPoint("vehicle_tram", kColorMisc, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg Nexus rail-mounted combat tram.")),
	packSpawnClass("rvVehicle"),
	packUses(kId4EntityBase),
	packPoint("char_marine", kColorPlayer, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied Rhino Squad marine AI.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("char_marine_medic", kColorHealth, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied squad medic capable of healing the player.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("char_marine_tech", kColorItem, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied squad technician repairing armour.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_strogg_marine", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg Grunt / tactical marine.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_tactical", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elite Tactical Strogg squad soldier.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_grunt", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cybernetic Strogg Grunt.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_berserker", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Charging blade-armed Berserker.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_gunner", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grenade and nailgun-armed Gunner.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_gladiator", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Railgun and shield-bearing Gladiator.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_iron_maiden", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleporting Iron Maiden.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_stream_protector", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy flamethrower Stream Protector.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_network_guardian", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying rocket-barrage Network Guardian boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_harvester", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Colossal spider-walker Harvester boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_makron", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg Makron final boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("weapon_blaster", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Unlimited-ammo Blaster pistol.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_machinegun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SMC Machinegun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_shotgun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Combat Shotgun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_hyperblaster", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid-fire Hyperblaster.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_grenadelauncher", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grenade Launcher.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_nailgun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Homing Nailgun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_rocketlauncher", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Launcher.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_railgun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slug-firing Railgun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_lightninggun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Continuous-beam Lightning Gun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_dmg", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dark Matter Gun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_health_small", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Small Health (+5, overheal).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_health_large", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large Health (+50).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_health_mega", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mega Health (+100).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_armor_shard", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armour Shard (+5).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_armor_large", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Armour (+100).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_armor_small", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow Armour (+50).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("powerup_quad", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quad Damage powerup.")),
	packSpawnClass("idItemPowerup"),
	packUses(kId4ItemKeys),
	packPoint("powerup_haste", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Haste powerup.")),
	packSpawnClass("idItemPowerup"),
	packUses(kId4ItemKeys),
	packPoint("powerup_regeneration", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Regeneration powerup.")),
	packSpawnClass("idItemPowerup"),
	packUses(kId4ItemKeys),
	packPoint("powerup_invisibility", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invisibility powerup.")),
	packSpawnClass("idItemPowerup"),
	packUses(kId4ItemKeys),
	packExtendPrefix("info_player_,item_,weapon_,powerup_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports Quake 4 multiplayer gametype filter keys.")),
	packKey("no_dm", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in Deathmatch.")),
	packKey("no_tdm", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in Team Deathmatch.")),
	packKey("no_tourney", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in 1v1 Tourney.")),
	packKey("no_ctf", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in Capture the Flag.")),
	packKey("no_arena_ctf", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in Arena CTF.")),
};

// ---------------------------------------------------------------------------
// Prey (2006) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kPreyEntities[] = {
	packPoint("func_portal", kColorPortal, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seamless two-way spatial portal connecting distant rooms.")),
	packSpawnClass("hhPortal"),
	packUses(kId4EntityBase),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination partner func_portal.")),
	packBrush("func_gravityzone", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Volume overriding gravity direction and strength.")),
	packSpawnClass("hhGravityZone"),
	packUses(kId4EntityBase),
	packKey("gravityVector", K::Vector, "0 0 -1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom gravity direction vector.")),
	packKey("gravityMagnitude", K::Real, "1066", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gravity acceleration strength.")),
	packBrush("func_wallwalk", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Magnetic walkway letting the player walk up walls and ceilings.")),
	packSpawnClass("hhWallwalk"),
	packUses(kId4EntityBase),
	packBrush("func_spiritbridge", kColorPortal, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ethereal walkway solid only during Spirit Walk.")),
	packSpawnClass("hhSpiritBridge"),
	packUses(kId4EntityBase),
	packBrush("trigger_spiritwalk", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trigger activated exclusively by the player's spirit form.")),
	packSpawnClass("hhTriggerSpirit"),
	packUses(kId4EntityBase),
	packPoint("func_gravityswitch", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shootable switch rotating room gravity.")),
	packSpawnClass("hhGravitySwitch"),
	packUses(kId4EntityBase),
	packPoint("monster_hunter", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien Hunter trooper.")),
	packSpawnClass("hhMonsterAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_harvester", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured quadruped Harvester.")),
	packSpawnClass("hhMonsterAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_keeper", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Portal-summoning Keeper.")),
	packSpawnClass("hhMonsterAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_hound", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Acid-spitting Hound.")),
	packSpawnClass("hhMonsterAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("weapon_rifle", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien Rifle with sniper zoom.")),
	packSpawnClass("hhItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_crawler", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crawler biological grenades.")),
	packSpawnClass("hhItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_acid_sprayer", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Acid Sprayer weapon.")),
	packSpawnClass("hhItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_leechgun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elemental Leech Gun.")),
	packSpawnClass("hhItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_autocannon", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy Auto-Cannon.")),
	packSpawnClass("hhItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_wrench", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tommy's Pipe Wrench melee weapon.")),
	packSpawnClass("hhItem"),
	packUses(kId4ItemKeys),
	packPoint("vehicle_shuttle", kColorMisc, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pilotable Sphere exo-shuttle with tractor beam and plasma cannons.")),
	packSpawnClass("hhShuttle"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packPoint("monster_gasbag", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating plasma-lobbing Gasbag alien.")),
	packSpawnClass("hhMonsterAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("info_portal_target", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spatial orientation partner marker for one-way or rotating portals.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
};

// ---------------------------------------------------------------------------
// The Dark Mod (TDM) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kDarkModEntities[] = {
	packPoint("info_tdm_objective_location", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Defines a location volume or marker tracked by stealth objectives.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
	packPoint("info_portalSettings", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adjusts sound propagation loss and visportal distance culling on the touching visportal.")),
	packSpawnClass("idEntity"),
	packKey("sound_loss", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Additional decibel attenuation when the portal is open.")),
	packKey("portal_dist", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Distance at which the visportal automatically closes.")),
	packPoint("atdm:target_addobjectives", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Holds the mission's stealth, loot, and escape objective definitions.")),
	packSpawnClass("CTarget_AddObjectives"),
	packUses(kId4EntityBase),
	packPoint("atdm:ambient_world", kColorLight, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global ambient light for stealth shadow visibility calculation.")),
	packSpawnClass("idLight"),
	packEditorFlags(efBit(EF::Light)),
	packKey("light_radius", K::Vector, "5000 5000 5000", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Encompassing light radius.")),
	packKey("_color", K::Color, "0.08 0.08 0.10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Subtle base ambient RGB level.")),
	packPoint("atdm:light_torchflame", kColorLight, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Extinguishable wall torch with dynamic flickering flame.")),
	packSpawnClass("idLight"),
	packEditorFlags(efBit(EF::Light)),
	packUses(kId4EntityBase),
	packKey("extinguished", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start unlit.")),
	packPoint("atdm:light_candle_unlit", kColorLight, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Relightable candle prop.")),
	packSpawnClass("idLight"),
	packEditorFlags(efBit(EF::Light)),
	packBrush("atdm:mover_door", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lockpickable rotating stealth door with frob highlight and AI handling.")),
	packSpawnClass("CFrobDoor"),
	packEditorFlags(efBit(EF::Mover)),
	packUses(kId4EntityBase),
	packKey("locked", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start locked.")),
	packKey("pickable", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allow lockpicking.")),
	packKey("lock_pins", K::String, "12", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lockpick tumbler sequence.")),
	packKey("used_by", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Key entity name unlocking this door.")),
	packKey("rotate", K::Vector, "0 90 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rotation Euler angles when opened.")),
	packPoint("atdm:ai_citywatch", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "City Watch guard patrolling with sword and lantern.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("atdm:ai_builder_guard", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured Builder hammer guard.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("atdm:ai_townsfolk_commoner", kColorMisc, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Civilian townsfolk NPC.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("atdm:ai_undead_zombie", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Undead crypt zombie.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("atdm:loot_gold_goblet", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stealable gold goblet loot item.")),
	packSpawnClass("CInventoryItem"),
	packUses(kId4ItemKeys),
	packKey("inv_loot_value", K::Integer, "50", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Loot gold value.")),
	packPoint("atdm:loot_coin_stack", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stealable stack of gold coins.")),
	packSpawnClass("CInventoryItem"),
	packUses(kId4ItemKeys),
	packKey("inv_loot_value", K::Integer, "25", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Loot gold value.")),
	packPoint("atdm:key_ornate", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door or chest key.")),
	packSpawnClass("CInventoryItem"),
	packUses(kId4ItemKeys),
	packPoint("atdm:readable_immobile_scroll01", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Readable parchment note or lore scroll.")),
	packSpawnClass("CStaticMulti"),
	packUses(kId4EntityBase),
	packKey("xdata_contents", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "XData readable declaration name.")),
	packPoint("atdm:ammo_waterarrow", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Water arrow for extinguishing torches.")),
	packSpawnClass("CInventoryItem"),
	packUses(kId4ItemKeys),
	packPoint("atdm:ammo_mossarrow", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Moss arrow cushioning noisy footsteps.")),
	packSpawnClass("CInventoryItem"),
	packUses(kId4ItemKeys),
	packPoint("atdm:ammo_ropearrow", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rope arrow embedding into wooden beams.")),
	packSpawnClass("CInventoryItem"),
	packUses(kId4ItemKeys),
	packPoint("atdm:playertools_lockpick_snake", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Snake lockpick tool.")),
	packSpawnClass("CInventoryItem"),
	packPoint("atdm:playertools_lockpick_triangle", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triangle lockpick tool.")),
	packSpawnClass("CInventoryItem"),
	packPoint("atdm:voice", kColorMisc, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player voice-over monologue trigger.")),
	packSpawnClass("idSound"),
	packEditorFlags(efBit(EF::Speaker)),
	packUses(kId4EntityBase),
	packPoint("atdm:location_settings", kColorPortal, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zone ambient light, music, and fog controller linked to info_location.")),
	packSpawnClass("idEntity"),
	packKey("ambient_light", K::Color, "0.08 0.08 0.10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Per-zone ambient light colour.")),
	packKey("ambient", K::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Looping zone ambient sound shader.")),
	packUses(kId4EntityBase),
	packPoint("atdm:door_handling_position", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standing marker guiding guards when unlocking or opening a door.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
	packExtendPrefix("atdm:ai_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports The Dark Mod stealth perception, patrol, and knockout keys.")),
	packKey("team", K::Integer, "2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI faction team index (0 player, 1 neutral, 2 guards, 5 undead).")),
	packKey("patrol", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Follow path_corner route on spawn.")),
	packKey("ai_acuity_vis", K::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Visual perception multiplier.")),
	packKey("ai_acuity_aud", K::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Auditory perception multiplier.")),
	packKey("ko_immune", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prevents blackjack knockout when 1.")),
	packExtendPrefix("atdm:loot_,atdm:key_,atdm:mover_,atdm:readable_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports The Dark Mod frob highlight and inventory metadata keys.")),
	packKey("frobable", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allows the player to highlight and interact with this object.")),
	packKey("frob_distance", K::Real, "65", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum interaction distance in units.")),
	packKey("inv_name", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inventory HUD display name.")),
};

// ---------------------------------------------------------------------------
// Enemy Territory: Quake Wars (ETQW) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kEtqwEntities[] = {
	packPoint("info_player_gdf", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global Defense Force (GDF) infantry spawn point.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_strogg", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg infantry spawn point.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packBrush("func_constructible", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Engineer/Constructor buildable bridge, shield, or objective structure.")),
	packSpawnClass("sdConstructible"),
	packUses(kId4EntityBase),
	packPoint("vehicle_husky", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GDF Husky light recon quad bike.")),
	packSpawnClass("sdTransport"),
	packUses(kId4EntityBase),
	packPoint("vehicle_badger", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GDF Badger armed assault buggy.")),
	packSpawnClass("sdTransport"),
	packUses(kId4EntityBase),
	packPoint("vehicle_titan", kColorTeamBlue, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GDF Titan heavy battle tank.")),
	packSpawnClass("sdTransport"),
	packUses(kId4EntityBase),
	packPoint("vehicle_anansi", kColorTeamBlue, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GDF Anansi attack helicopter.")),
	packSpawnClass("sdTransport"),
	packUses(kId4EntityBase),
	packPoint("vehicle_hog", kColorTeamRed, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg Hog shielded assault ram.")),
	packSpawnClass("sdTransport"),
	packUses(kId4EntityBase),
	packPoint("vehicle_desecrator", kColorTeamRed, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg Desecrator hover tank.")),
	packSpawnClass("sdTransport"),
	packUses(kId4EntityBase),
	packPoint("vehicle_tormentor", kColorTeamRed, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg Tormentor VTOL gunship.")),
	packSpawnClass("sdTransport"),
	packUses(kId4EntityBase),
	packPoint("deployable_apt", kColorNeutral, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Anti-personnel automated turret emplacement.")),
	packSpawnClass("sdDeployable"),
	packUses(kId4EntityBase),
	packPoint("deployable_avt", kColorNeutral, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Anti-vehicle automated missile turret.")),
	packSpawnClass("sdDeployable"),
	packUses(kId4EntityBase),
	packPoint("deployable_radar", kColorNeutral, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GDF / Strogg battlefield radar deployable.")),
	packSpawnClass("sdDeployable"),
	packUses(kId4EntityBase),
	packPoint("gameplay_mcp_marker", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mobile Command Post deployment destination marker.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ETQW supports MegaTexture terrain bindings and dynamic atmosphere declarations.")),
	packKey("megatexture", K::Texture, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Terrain MegaTexture asset path.")),
	packKey("atmosphere", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Atmosphere lighting and fog declaration.")),
	packPoint("gameplay_objective_destroy", kColorTeamRed, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HE Charge / Plasma Charge demolition objective marker.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
	packPoint("gameplay_objective_hack", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Covert Ops / Infiltrator hackable objective terminal.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
	packPoint("gameplay_objective_document", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carryable intelligence / DataBrain objective.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
	packPoint("deployable_artillery", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GDF Field Ops heavy artillery battery.")),
	packSpawnClass("sdDeployable"),
	packUses(kId4EntityBase),
	packPoint("deployable_plasmamortar", kColorTeamRed, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strogg Oppressor Plasma Mortar battery.")),
	packSpawnClass("sdDeployable"),
	packUses(kId4EntityBase),
};

// ---------------------------------------------------------------------------
// Wolfenstein (2009) Entities (Raven Software / idTech 4)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kWolf2009Entities[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wolfenstein (2009) adds Veil vision toggles and Isenstadt hub district metadata.")),
	packKey("veil_enabled", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enables Veil medallion vision and powers on this map.")),
	packKey("hub_district", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Isenstadt hub district identifier.")),
	packBrush("func_veil_wall", kColorPortal, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Black Sun door or wall that dissolves while Veil vision is active.")),
	packSpawnClass("rvVeilWall"),
	packUses(kId4EntityBase),
	packBrush("trigger_veil", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires targets when the player enters or activates the Veil inside.")),
	packSpawnClass("idTrigger_Multi"),
	packUses(kId4EntityBase),
	packPoint("info_veil_pool", kColorPortal, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Glowing Veil Pool recharging medallion energy.")),
	packSpawnClass("idEntity"),
	packUses(kId4EntityBase),
	packPoint("monster_wehrmacht_trooper", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axis Wehrmacht rifle trooper.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_heavy_trooper", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Particle-cannon armoured Heavy Trooper.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_veil_assassin", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Phase-shifting Veil Assassin.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_scribe", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shield-projecting SS Scribe.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_hans_grosse", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Black Sun Veil-armoured Hans Grosse boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("weapon_mp40", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MP40 submachine gun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_kar98", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kar98k bolt-action rifle.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_tesla", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Veil-powered Tesla Arc Gun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_particle_cannon", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disintegrating Particle Cannon.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_leichtenfaust", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gravity-vortex Leichtenfaust 44.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_gold", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Collectible Gold treasure for Black Market upgrades.")),
	packSpawnClass("idItem"),
	packKey("gold_value", K::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gold value awarded on pickup.")),
	packUses(kId4ItemKeys),
	packPoint("item_intel", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Collectible Nazi intelligence document.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_tome", kColorPortal, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Occult Tome of Power unlocking Veil upgrades.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
};

// ---------------------------------------------------------------------------
// idTech 4 Mod Overlays
// ---------------------------------------------------------------------------

constexpr PackEntityRow kD3RoeMod[] = {
	packPoint("weapon_grabber", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ionized Plasma Levitator (Grabber) physics manipulator.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_shotgun_double", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Double-Barrelled Super Shotgun.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_bloodstone_active1", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Helltime Artifact powerup weapon.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("monster_demon_vulgar", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plasma-flinging Vulgar crawler.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_demon_bruiser", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monitor-faced heavy Bruiser demon.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_flying_forgotten", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horned Forgotten One flying skull.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_hunter_helltime", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Helltime Hunter boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_hunter_berserk", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Berserk Hunter boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_hunter_invul", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invulnerability Hunter boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_boss_maledict", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Winged Maledict final boss.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("env_hazmat_suit", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Environmental Protection Suit protecting against toxic gases.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("team_CTF_redflag", kColorTeamRed, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RoE multiplayer Red CTF flag.")),
	packSpawnClass("idItemTeam"),
	packPoint("team_CTF_blueflag", kColorTeamBlue, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RoE multiplayer Blue CTF flag.")),
	packSpawnClass("idItemTeam"),
};

constexpr PackEntityRow kD3ClassicMod[] = {
	packPoint("item_keycard_blue", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classic Doom 3 Blue Keycard.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_keycard_yellow", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classic Doom 3 Yellow Keycard.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_keycard_red", kColorTeamRed, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classic Doom 3 Red Keycard.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_armor_green", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classic Green Armour (100).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_armor_blue", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classic Blue MegaArmour (200).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_soulsphere", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classic Supercharge Soul Sphere.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("trigger_secret", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marks a secret area counted on the Classic Doom 3 intermission screen.")),
	packSpawnClass("idTrigger_Multi"),
	packUses(kId4EntityBase),
};

constexpr PackEntityRow kD3DhewmBfgMod[] = {
	packExtend("worldspawn"),
	packKey("env_probe_default", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default fallback PBR environment probe texture (RBDOOM-3-BFG).")),
	packExtend("light"),
	packKey("light_target", K::Vector, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projected spotlight direction vector.")),
	packKey("light_right", K::Vector, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projected spotlight right vector.")),
	packKey("light_up", K::Vector, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projected spotlight up vector.")),
	packKey("shadowBias", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadow-map depth bias override (RBDOOM-3-BFG).")),
	packPoint("env_probe", kColorLight, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RBDOOM-3-BFG PBR reflection and irradiance environment probe.")),
	packSpawnClass("EnvironmentProbe"),
	packUses(kId4EntityBase),
	packKey("env_cubemap", K::Texture, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Baked cubemap texture prefix.")),
	packPoint("env_cubemap", kColorLight, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reflection cubemap capture origin.")),
	packSpawnClass("EnvironmentProbe"),
	packUses(kId4EntityBase),
};

constexpr PackTagSpec kQ4AwakeningTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grapple Anchors"), LevelFilterTagMatch::ClassName, "func_grapple_anchor", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vehicle Rails & Vehicles"), LevelFilterTagMatch::ClassName, "trigger_vehicle_rail,vehicle_*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Squad Triggers & AI"), LevelFilterTagMatch::ClassName, "target_squad_unlock,char_marine_*", ""},
};

constexpr PackEntityRow kD3LostMissionMod[] = {
	packUses(kD3RoeMod),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 3: The Lost Mission (BFG Edition / d3le) uses armour-mounted flashlight and Enpro/Exis campaign progression.")),
	packKey("armor_flashlight", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enables BFG Edition armour-mounted flashlight.")),
	packPoint("item_pda_lost_mission", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lost Mission Bravo Team PDA log.")),
	packSpawnClass("idPDA"),
	packUses(kId4ItemKeys),
	packPoint("monster_boss_cyberdemon_lost", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "The Lost Mission Hell Guardian / Cyberdemon finale encounter.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
};

constexpr PackEntityRow kQ4MaxMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Q4Max adds tournament ruleset hints and competitive spawn filters.")),
	packKey("q4max_ruleset", K::Choices, "q4max", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Recommended Q4Max tournament ruleset.")),
	packChoice("q4max", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Q4Max Standard")),
	packChoice("vanilla", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake 4 Vanilla")),
	packChoice("cpma", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CPMA-style")),
	packPoint("info_player_clanarena", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Q4Max Clan Arena spawn point.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packPoint("info_player_duel", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Q4Max 1v1 Duel spawn point.")),
	packSpawnClass("idPlayerStart"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packPoint("item_armor_green", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Q4Max 25-point Green Armour.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packExtendPrefix("info_player_,item_,weapon_,powerup_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports Q4Max competitive mode filtering.")),
	packKey("no_ca", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in Q4Max Clan Arena.")),
	packKey("no_ft", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in Q4Max Freeze Tag.")),
};

constexpr PackEntityRow kQ4AwakeningMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake 4: The Awakening (q4xbase / Ritual Entertainment, playable in openQ4) follows Sgt. Deckard Chase across 13 campaign missions.")),
	packKey("awakening_campaign", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marks this map as part of The Awakening expansion (q4xbase).")),
	packKey("squad_behavior", K::Choices, "follow", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default Rhino Squad AI escort behaviour.")),
	packChoice("follow", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Escort & advance with player")),
	packChoice("hold", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hold defensive positions")),
	packChoice("assault", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Aggressive breach & unlock")),
	// Protagonist & Rhino Squad AI
	packPoint("char_marine_chase", kColorPlayer, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sgt. Deckard Chase cutscene/script reference character.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("char_marine_squad", kColorTeamBlue, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening Rhino Squad marine capable of unlocking scripted progression doors.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("char_marine_sniper", kColorTeamBlue, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied Rhino Squad designated marksman.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	// Awakening Monsters & Bosses
	packPoint("monster_valkaryne", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "The Valkaryne climactic finale boss (designed around rope-swing grapple arena traversal).")),
	packSpawnClass("idAI"),
	packScriptObject("monster_valkaryne"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_pain_lord", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured Pain Lord heavy Strogg boss featuring exposed weak-point mechanics.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_wretch", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Agile leaping Strogg Wretch beast.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_strogg_tank_light", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening Light Strogg Tank variant.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_strogg_tank_heavy", kColorMonster, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening Heavy Strogg Tank variant.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_turret_beach_ray", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Coastal beach-assault Strogg death-ray emplacement turret.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_turret_gravity", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stationary gravity-beam defence turret.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	packPoint("monster_laser_guard", kColorMonster, kBoxMonster, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tweaked laser-equipped Strogg guard.")),
	packSpawnClass("idAI"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4AiKeys),
	// Awakening Weapons, Gear & Powerups
	packPoint("weapon_grapple", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening rope-swing Grapple Hook (hang, climb, swing, and wall-bounce).")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packKey("grapple_swing", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enables pendulum rope-swing physics instead of pull-to-target.")),
	packKey("grapple_max_length", K::Real, "1024", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum rope tether reach in units.")),
	packKey("grapple_wall_bounce", K::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allows wall-kick impulse while tethered.")),
	packPoint("weapon_gravity_turret", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mounted Grabber-style Gravity Turret capable of grabbing and hurling physics objects.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_concussion_gun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening Concussion Gun shockwave weapon.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("weapon_core_cannon", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening Spike Gun / Core Cannon energy projectile weapon.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_concussion", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Concussion Gun ammunition.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("ammo_core_cannon", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Core Cannon spike cells.")),
	packSpawnClass("idItem"),
	packUses(kId4ItemKeys),
	packPoint("item_adrenaline", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening Adrenaline powerup boosting health up to 500 points.")),
	packSpawnClass("idItemPowerup"),
	packUses(kId4ItemKeys),
	packKey("health_cap", K::Integer, "500", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum health granted by Adrenaline.")),
	// Vehicles, Grapple Anchors & Setpiece Triggers
	packPoint("vehicle_speeder_bike", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prototype four-pad hover Speeder Bike for high-speed and on-rails chase missions.")),
	packSpawnClass("rvVehicleHoverpad"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packKey("rail_mode", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Locks speeder bike to an on-rails spline chase track.")),
	packPoint("vehicle_mech_walker", kColorTeamBlue, kBoxBoss, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awakening piloted heavy assault Mech Walker.")),
	packSpawnClass("rvVehicleWalker"),
	packEditorFlags(efBit(EF::ShowAngle)),
	packUses(kId4EntityBase),
	packBrush("func_grapple_anchor", kColorPortal, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Surface or beam tagged as a valid rope-swing Grapple Hook anchor.")),
	packSpawnClass("idStaticEntity"),
	packUses(kId4EntityBase),
	packBrush("trigger_vehicle_rail", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transitions a Speeder Bike into or along an on-rails spline sequence.")),
	packSpawnClass("idTrigger_Multi"),
	packUses(kId4EntityBase),
	packPoint("target_squad_unlock", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Commands an allied Rhino Squad marine to hack or unlock a progression door.")),
	packSpawnClass("idTarget"),
	packUses(kId4EntityBase),
};

LevelGamePack makeIdTech4Pack(const QString& id, const QString& displayName, const QString& shortName, const QString& variant, int year,
	const QString& developer, const QString& description, const QString& gameKey, const QString& baseDir, const QStringList& expectedPackages,
	LevelPackMapDialect dialect, const QString& headerComment, const QString& wall, const QString& floor, const QString& ceiling,
	const QString& playerStart)
{
	LevelGamePack pack;
	pack.id = id;
	pack.displayName = displayName;
	pack.shortName = shortName;
	pack.engineFamily = GameEngineFamily::IdTech4;
	pack.engineVariant = variant;
	pack.releaseYear = year;
	pack.developer = developer;
	pack.description = description;
	pack.gameKey = gameKey;
	pack.baseGameDirectory = baseDir;
	pack.expectedPackages = expectedPackages;
	pack.mapFormat = LevelMapFormat::Quake3Map;
	pack.defaultDialect = dialect;
	pack.supportedDialects = {dialect};
	pack.softBoundsExtent = 65536.0;
	pack.playerHull = {{-16.0, -16.0, 0.0}, {16.0, 16.0, 68.0}, 58.0};
	pack.materials.wall = wall;
	pack.materials.floor = floor;
	pack.materials.ceiling = ceiling;
	pack.materials.caulk = QStringLiteral("textures/common/caulk");
	pack.materials.clip = QStringLiteral("textures/common/clip");
	pack.materials.playerClip = QStringLiteral("textures/common/player_clip");
	pack.materials.monsterClip = QStringLiteral("textures/common/monster_clip");
	pack.materials.trigger = QStringLiteral("textures/common/trigmulti");
	pack.materials.nodraw = QStringLiteral("textures/common/nodraw");
	pack.materials.visportal = QStringLiteral("textures/editor/visportal");
	pack.materials.sky = QStringLiteral("textures/skies/default");
	pack.materials.defaultScale = 1.0;
	pack.compiler.compilerProfileId = QStringLiteral("idtech4-dmap");
	pack.compiler.packageFormat = QStringLiteral("pk4");
	pack.compiler.modDirectoryFlag = QStringLiteral("+set fs_game");
	pack.defaultPlayerStartClass = playerStart;
	pack.mapHeaderComment = headerComment;
	pack.filterTags = makePackFilterTags(kIdTech4SmartTags, QStringLiteral("builtin:pack:%1").arg(id));
	return pack;
}

} // namespace

void appendIdTech4GamePacks(QVector<LevelGamePack>* games)
{
	if (!games) {
		return;
	}

	games->push_back(makeIdTech4Pack(QStringLiteral("doom3"),
		QCoreApplication::translate("SlopStudioGamePacks", "Doom 3"),
		QCoreApplication::translate("SlopStudioGamePacks", "Doom 3"), QStringLiteral("idTech 4 (Version 2)"), 2004, QStringLiteral("id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Doom 3 Version 2 brushDef3 and patchDef2/3 maps with full UAC/Hell monster roster, weapons, PDAs, AI path nodes, elevators, visportals, and dmap compilation."),
		QStringLiteral("doom3"), QStringLiteral("base"), {QStringLiteral("pak000.pk4")}, LevelPackMapDialect::IdTech4Version2,
		QStringLiteral("// Game: Doom 3\n"), QStringLiteral("textures/base_wall/a_bluesteel_d01"), QStringLiteral("textures/base_floor/a_grate1"),
		QStringLiteral("textures/base_wall/a_trim_d01"), QStringLiteral("info_player_start")));

	games->push_back(makeIdTech4Pack(QStringLiteral("quake4"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake 4"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake 4"), QStringLiteral("idTech 4 (Version 3)"), 2005,
		QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake 4 Version 3 maps featuring Rhino Squad allies, Strogg enemies, arena weapons and powerups, CTF flags, jump pads, and FX entities."),
		QStringLiteral("quake4"), QStringLiteral("q4base"), {QStringLiteral("pak001.pk4")}, LevelPackMapDialect::IdTech4Version3,
		QStringLiteral("// Game: Quake 4\n"), QStringLiteral("textures/base_wall/wall_01"), QStringLiteral("textures/base_floor/floor_01"),
		QStringLiteral("textures/base_wall/ceil_01"), QStringLiteral("info_player_start")));

	games->push_back(makeIdTech4Pack(QStringLiteral("prey"),
		QCoreApplication::translate("SlopStudioGamePacks", "Prey (2006)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Prey"), QStringLiteral("idTech 4 (Human Head)"), 2006,
		QStringLiteral("Human Head Studios"),
		QCoreApplication::translate("SlopStudioGamePacks", "Prey (2006) maps with seamless two-way spatial portals, gravity zones, gravity switches, magnetic wall-walks, and Spirit Walk bridges."),
		QStringLiteral("prey"), QStringLiteral("base"), {QStringLiteral("pak000.pk4")}, LevelPackMapDialect::IdTech4Version2,
		QStringLiteral("// Game: Prey\n"), QStringLiteral("textures/common/caulk"), QStringLiteral("textures/common/caulk"),
		QStringLiteral("textures/common/caulk"), QStringLiteral("info_player_start")));

	games->push_back(makeIdTech4Pack(QStringLiteral("darkmod"),
		QCoreApplication::translate("SlopStudioGamePacks", "The Dark Mod"),
		QCoreApplication::translate("SlopStudioGamePacks", "The Dark Mod"), QStringLiteral("idTech 4 (Standalone TDM)"), 2009,
		QStringLiteral("Broken Glass Studios"),
		QCoreApplication::translate("SlopStudioGamePacks", "Standalone open-source stealth game built on idTech 4 with atdm:* guards, lockpickable frob doors, extinguishable flames, loot, readables, and sound-propagation visportals."),
		QStringLiteral("darkmod"), QStringLiteral("fms"), {QStringLiteral("tdm_defs01.pk4")}, LevelPackMapDialect::IdTech4Version2,
		QStringLiteral("// Game: The Dark Mod\n"), QStringLiteral("textures/darkmod/stone/brick/red_bricks"),
		QStringLiteral("textures/darkmod/stone/cobblestones/cobblestones_rounded"),
		QStringLiteral("textures/darkmod/wood/boards/rough_wood_dark"), QStringLiteral("info_player_start")));

	games->push_back(makeIdTech4Pack(QStringLiteral("etqw"),
		QCoreApplication::translate("SlopStudioGamePacks", "Enemy Territory: Quake Wars"),
		QCoreApplication::translate("SlopStudioGamePacks", "ET: Quake Wars"), QStringLiteral("idTech 4 (MegaTexture)"), 2007,
		QStringLiteral("Splash Damage"),
		QCoreApplication::translate("SlopStudioGamePacks", "Large-scale team objective maps with GDF and Strogg spawns, constructibles, deployable turrets/radars, vehicles, and MCP markers."),
		QStringLiteral("etqw"), QStringLiteral("base"), {QStringLiteral("pak000.pk4")}, LevelPackMapDialect::IdTech4Version2,
		QStringLiteral("// Game: Enemy Territory Quake Wars\n"), QStringLiteral("textures/common/caulk"), QStringLiteral("textures/common/caulk"),
		QStringLiteral("textures/common/caulk"), QStringLiteral("info_player_gdf")));

	games->push_back(makeIdTech4Pack(QStringLiteral("wolf2009"),
		QCoreApplication::translate("SlopStudioGamePacks", "Wolfenstein (2009)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Wolfenstein 09"), QStringLiteral("idTech 4 (Raven / Veil)"), 2009,
		QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Raven Software's idTech 4 Wolfenstein featuring Veil portals and walls, Isenstadt hubs, Tesla/Particle/Leichtenfaust weapons, Gold, Intel, and Occult Tomes."),
		QStringLiteral("wolf2009"), QStringLiteral("base"), {QStringLiteral("pak0.pk4")}, LevelPackMapDialect::IdTech4Version2,
		QStringLiteral("// Game: Wolfenstein 2009\n"), QStringLiteral("textures/common/caulk"), QStringLiteral("textures/common/caulk"),
		QStringLiteral("textures/common/caulk"), QStringLiteral("info_player_start")));
}

void appendIdTech4ModPacks(QVector<LevelModPack>* mods)
{
	if (!mods) {
		return;
	}
	const auto addMod = [&](const QString& id, const QString& name, const QString& shortName, const QStringList& parents,
							const QString& modDir, int year, const QString& author, const QString& desc, const QStringList& extraPkgs = {}) {
		LevelModPack mod;
		mod.id = id;
		mod.displayName = name;
		mod.shortName = shortName;
		mod.parentGamePackIds = parents;
		mod.modDirectory = modDir;
		mod.releaseYear = year;
		mod.author = author;
		mod.description = desc;
		mod.extraPackages = extraPkgs;
		mods->push_back(std::move(mod));
	};

	addMod(QStringLiteral("mod-d3-roe"),
		QCoreApplication::translate("SlopStudioGamePacks", "Doom 3: Resurrection of Evil"),
		QCoreApplication::translate("SlopStudioGamePacks", "RoE"),
		{QStringLiteral("doom3")}, QStringLiteral("d3xp"), 2005, QStringLiteral("Nerve Software / id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official expansion adding the Grabber, Double-Barrelled Shotgun, Artifact, Vulgar, Bruiser, Forgotten One, three Hunters, Maledict, hazmat suits, and CTF flags."),
		{QStringLiteral("pak000.pk4")});

	addMod(QStringLiteral("mod-d3-lost-mission"),
		QCoreApplication::translate("SlopStudioGamePacks", "Doom 3: The Lost Mission"),
		QCoreApplication::translate("SlopStudioGamePacks", "Lost Mission"),
		{QStringLiteral("doom3")}, QStringLiteral("d3le"), 2012, QStringLiteral("id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Doom 3 BFG Edition campaign expansion (d3le) uniting Resurrection of Evil weaponry and demons with armour-mounted flashlight and Bravo Team PDA logs."),
		{QStringLiteral("pak000.pk4")});

	addMod(QStringLiteral("mod-d3-classic"),
		QCoreApplication::translate("SlopStudioGamePacks", "Classic Doom 3"),
		QCoreApplication::translate("SlopStudioGamePacks", "Classic D3"),
		{QStringLiteral("doom3")}, QStringLiteral("cdoom"), 2005, QStringLiteral("Flaming Sheep Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Knee-Deep in the Dead recreation mod adding classic coloured keycards, Green/Blue armour, Soul Spheres, and secret triggers."));

	addMod(QStringLiteral("mod-d3-dhewm3-bfg"),
		QCoreApplication::translate("SlopStudioGamePacks", "dhewm3 / RBDOOM-3-BFG Extensions"),
		QCoreApplication::translate("SlopStudioGamePacks", "dhewm3 / BFG"),
		{QStringLiteral("doom3")}, QString(), 2012, QStringLiteral("dhewm3 / Robert Beckebans"),
		QCoreApplication::translate("SlopStudioGamePacks", "Modern source-port extensions adding PBR environment probes (env_probe / env_cubemap), shadow-map bias overrides, and extended light projection keys."));

	addMod(QStringLiteral("mod-q4-awakening"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake 4: The Awakening (q4xbase)"),
		QCoreApplication::translate("SlopStudioGamePacks", "The Awakening"),
		{QStringLiteral("quake4")}, QStringLiteral("q4xbase"), 2006, QStringLiteral("Ritual Entertainment / openQ4 Community"),
		QCoreApplication::translate("SlopStudioGamePacks", "Recovered Quake 4 expansion following Sgt. Deckard Chase across 13 missions (playable via openQ4 / Complete Edition), adding rope-swing Grapple Hook, Gravity Turret, Concussion Gun, Core Cannon, Adrenaline, Speeder Bike, Mech Walker, Valkaryne, Pain Lord, and Wretch."),
		{QStringLiteral("pak00.pk4")});
	mods->last().extraFilterTags = makePackFilterTags(kQ4AwakeningTags, QStringLiteral("builtin:mod-q4-awakening"));

	addMod(QStringLiteral("mod-q4-q4max"),
		QCoreApplication::translate("SlopStudioGamePacks", "Q4Max"),
		QCoreApplication::translate("SlopStudioGamePacks", "Q4Max"),
		{QStringLiteral("quake4")}, QStringLiteral("q4max"), 2005, QStringLiteral("Q4Max Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Competitive Quake 4 tournament mod adding Clan Arena & Duel spawn points, 25-point Green Armour, mode filters, and tournament ruleset metadata."));
}

bool buildIdTech4GameEntities(const QString& gamePackId, EntityDefinitionCatalogue* out)
{
	if (!out) {
		return false;
	}
	*out = builtinIdTech4EntityDefinitions();
	const QString source = QStringLiteral("builtin:pack:%1").arg(gamePackId);

	if (gamePackId == QStringLiteral("doom3")) {
		applyPackEntityRows(out, kDoom3ExtraEntities, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (gamePackId == QStringLiteral("quake4")) {
		applyPackEntityRows(out, kQuake4Entities, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (gamePackId == QStringLiteral("prey")) {
		applyPackEntityRows(out, kPreyEntities, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (gamePackId == QStringLiteral("darkmod")) {
		applyPackEntityRows(out, kDarkModEntities, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (gamePackId == QStringLiteral("etqw")) {
		applyPackEntityRows(out, kEtqwEntities, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (gamePackId == QStringLiteral("wolf2009")) {
		applyPackEntityRows(out, kWolf2009Entities, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	return false;
}

bool applyIdTech4ModEntities(const QString& modPackId, EntityDefinitionCatalogue* into)
{
	if (!into) {
		return false;
	}
	const QString source = QStringLiteral("builtin:mod:%1").arg(modPackId);

	if (modPackId == QStringLiteral("mod-d3-roe")) {
		applyPackEntityRows(into, kD3RoeMod, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (modPackId == QStringLiteral("mod-d3-lost-mission")) {
		applyPackEntityRows(into, kD3LostMissionMod, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (modPackId == QStringLiteral("mod-d3-classic")) {
		applyPackEntityRows(into, kD3ClassicMod, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (modPackId == QStringLiteral("mod-d3-dhewm3-bfg")) {
		applyPackEntityRows(into, kD3DhewmBfgMod, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q4-awakening")) {
		applyPackEntityRows(into, kQ4AwakeningMod, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q4-q4max")) {
		applyPackEntityRows(into, kQ4MaxMod, source, EntityDefinitionFormat::Doom3EntityDef);
		return true;
	}
	return false;
}

} // namespace slopstudio::detail
