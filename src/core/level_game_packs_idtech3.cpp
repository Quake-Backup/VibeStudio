// Built-in idTech 3 game packs and mod packs.
//
// Covers Quake III Arena, Return to Castle Wolfenstein, Wolfenstein: Enemy
// Territory, Star Wars Jedi Knight II: Jedi Outcast, Star Wars Jedi Knight:
// Jedi Academy, Star Trek: Voyager - Elite Force, Soldier of Fortune II: Double
// Helix, Medal of Honor: Allied Assault, OpenArena, and Xonotic / Nexuiz, plus
// major mods (Team Arena, CPMA, DeFRaG, OSP, Threewave CTF, Quake Live,
// Urban Terror, ETPro, Movie Battles II).
//
// Public engine and game interface facts only (class names, key names,
// spawnflag bits, surface/content flags, and stock directory names) derived
// from GPL idTech 3 releases (Quake-III-Arena, RTCW, WolfET, OpenJK,
// NetRadiant Custom / q3map2, OpenArena, Xonotic) and community documentation.
// All descriptions are original SlopStudio wording. See docs/CREDITS.md.

#include "core/level_game_packs_p.h"

#include "core/entity_builtin_catalogue.h"
#include "core/level_face_flags.h"

#include <QCoreApplication>

#include <span>

namespace slopstudio::detail {

namespace {

using K = EntityKeyType;

constexpr PackRgb kColorPlayer {0.25f, 0.85f, 0.35f};
constexpr PackRgb kColorTeamRed {0.95f, 0.25f, 0.25f};
constexpr PackRgb kColorTeamBlue {0.28f, 0.56f, 0.96f};
constexpr PackRgb kColorNeutral {0.92f, 0.86f, 0.34f};
constexpr PackRgb kColorMonster {0.90f, 0.30f, 0.28f};
constexpr PackRgb kColorWeapon {0.95f, 0.68f, 0.22f};
constexpr PackRgb kColorAmmo {0.82f, 0.58f, 0.28f};
constexpr PackRgb kColorItem {0.30f, 0.72f, 0.96f};
constexpr PackRgb kColorHealth {0.28f, 0.88f, 0.62f};
constexpr PackRgb kColorLight {0.98f, 0.92f, 0.42f};
constexpr PackRgb kColorBrush {0.26f, 0.64f, 0.84f};
constexpr PackRgb kColorTrigger {0.86f, 0.44f, 0.90f};
constexpr PackRgb kColorTarget {0.68f, 0.52f, 0.96f};
constexpr PackRgb kColorMisc {0.68f, 0.74f, 0.82f};
constexpr PackRgb kColorFx {0.42f, 0.90f, 0.92f};

constexpr PackBox kBoxPlayer {{-16, -16, -24}, {16, 16, 32}};
constexpr PackBox kBoxSmall {{-8, -8, -8}, {8, 8, 8}};
constexpr PackBox kBoxItem {{-16, -16, -16}, {16, 16, 16}};
constexpr PackBox kBoxFlag {{-16, -16, -16}, {16, 16, 48}};
constexpr PackBox kBoxNpc {{-16, -16, -24}, {16, 16, 40}};
constexpr PackBox kBoxLarge {{-32, -32, -24}, {32, 32, 64}};

// ---------------------------------------------------------------------------
// Shared idTech 3 Smart Filter Tags & Flags
// ---------------------------------------------------------------------------

constexpr PackTagSpec kIdTech3SmartTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Caulk"), LevelFilterTagMatch::Texture, "common/caulk,*caulk", "common/caulk"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clip"), LevelFilterTagMatch::Texture, "common/clip,common/full_clip,common/weapclip,*clip", "common/clip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player Clip"), LevelFilterTagMatch::ContentFlag, "playerclip", "common/clip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bot Clip"), LevelFilterTagMatch::ContentFlag, "botclip", "common/botclip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Do Not Enter"), LevelFilterTagMatch::ContentFlag, "donotenter", "common/donotenter"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hint"), LevelFilterTagMatch::SurfaceFlag, "hint", "common/hint"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skip"), LevelFilterTagMatch::SurfaceFlag, "skip", "common/skip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Detail"), LevelFilterTagMatch::ContentFlag, "detail", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Area Portal"), LevelFilterTagMatch::ContentFlag, "areaportal", "common/areaportal"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cluster Portal"), LevelFilterTagMatch::ContentFlag, "clusterportal", "common/clusterportal"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers"), LevelFilterTagMatch::ClassName, "trigger_*", "common/trigger"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Movers"), LevelFilterTagMatch::ClassName, "func_door*,func_plat*,func_train*,func_rotating*,func_bobbing*,func_pendulum*,func_button,func_mover*,script_mover", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sky"), LevelFilterTagMatch::SurfaceFlag, "sky", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Liquids"), LevelFilterTagMatch::ContentFlag, "water,slime,lava", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fog"), LevelFilterTagMatch::ContentFlag, "fog", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nodraw"), LevelFilterTagMatch::SurfaceFlag, "nodraw", "common/nodraw"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slick"), LevelFilterTagMatch::SurfaceFlag, "slick", "common/slick"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ladder"), LevelFilterTagMatch::SurfaceFlag, "ladder", "common/ladder"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Translucent"), LevelFilterTagMatch::ContentFlag, "translucent", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Origin"), LevelFilterTagMatch::ContentFlag, "origin", "common/origin"},
};

constexpr PackFlagSpec kWolfExtraSurfaceFlags[] = {
	{0x80000, "ceramic", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceramic"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceramic footsteps and impact effects.")},
	{0x100000, "wood", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wood"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wooden footsteps and splinter impacts.")},
	{0x200000, "grass", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grass"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Soft grass footsteps.")},
	{0x400000, "gravel", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gravel"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gravel footsteps.")},
	{0x800000, "glass", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Glass"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Glass footsteps and impacts.")},
	{0x1000000, "snow", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Snow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Snow footsteps.")},
	{0x2000000, "roof", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Roof"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Roof tile footsteps.")},
	{0x4000000, "rubble", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rubble"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rubble footsteps.")},
	{0x8000000, "carpet", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carpet"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Muffled carpet footsteps.")},
	{0x10000000, "monsterslick", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monster slick"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prevents AI from standing on steep slopes.")},
	{0x20000000, "landmine", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Landmine"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allows engineers to plant landmines on this surface.")},
};

constexpr PackFlagSpec kWolfExtraContentFlags[] = {
	{0x2, "lightgrid", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightgrid"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Limits the compiled lightgrid volume.")},
	{0x4, "missileclip", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Missile clip"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks projectiles without blocking players.")},
};

constexpr PackFlagSpec kJediExtraSurfaceFlags[] = {
	{0x40000, "forcefield", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Forcefield"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Energy barrier surface.")},
	{0x100000, "botclip", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bot clip"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Surface marked impassable for bots.")},
	{0x200000, "shotclip", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shot clip"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks blaster shots while permitting movement.")},
};

constexpr PackFlagSpec kJediExtraContentFlags[] = {
	{0x2, "opaque", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opaque"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks visibility through the brush.")},
	{0x4, "lightsaber", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightsaber"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightsaber collision brush.")},
	{0x800, "inside", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inside"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marks interior zones for weather and sound.")},
	{0x2000, "terrain", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Terrain"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Terrain collision volume.")},
};

QVector<MaterialFlagDescriptor> q3BaseFlags(LevelFaceFlagWord word, std::span<const PackFlagSpec> extra = {})
{
	QVector<MaterialFlagDescriptor> flags = levelFaceFlagNames(LevelFaceFlagGame::Quake3, word);
	if (!extra.empty()) {
		const QVector<MaterialFlagDescriptor> added = makePackMaterialFlags(extra);
		for (const MaterialFlagDescriptor& item : added) {
			bool replaced = false;
			for (MaterialFlagDescriptor& cur : flags) {
				if (cur.bit == item.bit) {
					cur = item;
					replaced = true;
					break;
				}
			}
			if (!replaced) {
				flags.push_back(item);
			}
		}
	}
	return flags;
}

// ---------------------------------------------------------------------------
// Shared idTech 3 Entity Key Groups
// ---------------------------------------------------------------------------

constexpr PackEntityRow kQ3TargetKeys[] = {
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Name targeted by other entities.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Targetname of entities fired on activation.")),
	packKey("notfree", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit entity in Free For All.")),
	packKey("notteam", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit entity in team game types.")),
	packKey("notsingle", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit entity in single-player.")),
};

constexpr PackEntityRow kQ3ScriptKeys[] = {
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Name referenced by other entities and triggers.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target fired when activated.")),
	packKey("scriptname", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script block name inside the map's .script file.")),
};

constexpr PackEntityRow kQ3ItemKeys[] = {
	packKey("wait", K::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom respawn interval in seconds.")),
	packKey("random", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Random variance added to respawn time.")),
	packKey("team", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Item team name so only one item in the set spawns at a time.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Entity triggered when picked up.")),
	packKey("gametype", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Space-separated list of game types where this item spawns.")),
	packFlag(0, "SUSPENDED", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keep item floating at its placed height instead of dropping to the floor.")),
};

constexpr PackEntityRow kQ3Map2WorldspawnExtras[] = {
	packExtend("worldspawn"),
	packKey("_ambient", K::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Uniform ambient light level across the map (SlopMap3 / q3map2).")),
	packKey("_minlight", K::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Minimum light level floor for dark surfaces (q3map2).")),
	packKey("_minvertexlight", K::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Minimum vertex lighting floor (q3map2).")),
	packKey("_color", K::Color, "1 1 1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RGB colour for ambient and minimum lighting.")),
	packKey("_blocksize", K::Vector, "1024 1024 1024", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Automatic BSP structural split interval in world units.")),
	packKey("gridsize", K::Vector, "64 64 128", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightgrid sample spacing in X, Y, and Z.")),
	packKey("_lightmapscale", K::Real, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global lightmap texel scale multiplier.")),
	packKey("_celshader", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional cel-outline shader applied to world geometry.")),
	packKey("_farplanedist", K::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Visibility cull distance for fogged maps.")),
	packKey("_fog", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global distance fog shader name.")),
	packKey("_keepLights", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Preserve light entities in the compiled BSP entity lump.")),
	packKey("_noshadersun", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ignore q3map_sun directives in sky shaders.")),
	packKey("enableDust", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enable dust puffs on SURF_DUST surfaces.")),
	packKey("enableBreath", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enable cold-weather breath clouds on players.")),
	packExtend("func_group"),
	packKey("_lightmapscale", K::Real, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Override lightmap scale for brushes in this group.")),
	packKey("_castShadows", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadow casting group mask (0 disables shadow casting).")),
	packKey("_receiveShadows", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadow receiving group mask.")),
	packKey("_celshader", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cel-outline shader for this brush group.")),
	packKey("alphamap", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Terrain blend alpha map image path (q3map2 terrain).")),
	packKey("layers", K::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Number of terrain shader layers.")),
	packKey("shader", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Base terrain metashader name.")),
	packExtend("misc_model"),
	packKey("modelscale", K::Real, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Uniform scale multiplier for the baked model.")),
	packKey("modelscale_vec", K::Vector, "1 1 1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Non-uniform XYZ scale for the baked model.")),
	packKey("angles", K::Vector, "0 0 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pitch, yaw, roll rotation in degrees.")),
	packKey("_remap", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shader remap rule in 'from;to' format.")),
	packKey("_frame", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animation frame baked from MD3/ASE models.")),
	packFlag(1, "CLIPMODEL", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Generate clip brushes around the model triangles.")),
	packFlag(2, "FORCEMETA", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Compile model triangles as lightmapped meta-surfaces.")),
	packFlag(4, "EXTRUDE_NORMALS", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Extrude clip faces along vertex normals.")),
};

// ---------------------------------------------------------------------------
// Quake III Extra Entities (beyond builtin Quake3)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kQ3ExtraEntities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packPoint("target_push", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Launches players toward a target_position (jump pad / wind tunnel).")),
	packUses(kQ3TargetKeys),
	packFlag(0, "BOUNCEPAD", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Play bounce-pad sound instead of wind sound.")),
	packPoint("target_give", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gives all targeted items directly to the activating player.")),
	packUses(kQ3TargetKeys),
	packPoint("target_kill", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Immediately kills the activating player.")),
	packUses(kQ3TargetKeys),
	packPoint("target_score", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Awards points to the activating player.")),
	packUses(kQ3TargetKeys),
	packKey("count", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Points awarded on trigger.")),
	packPoint("target_print", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Displays a centre-screen message.")),
	packUses(kQ3TargetKeys),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Message text displayed to players.")),
	packFlag(0, "REDTEAM", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Show only to the Red team.")),
	packFlag(1, "BLUETEAM", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Show only to the Blue team.")),
	packFlag(2, "PRIVATE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Show only to the activating player.")),
	packPoint("target_location", kColorMisc, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Names a map area for team chat overlays.")),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Location name shown in team HUD.")),
	packKey("count", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Location text colour index (0-7).")),
	packPoint("misc_portal_surface", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Binds a mirror or portal shader surface to a misc_portal_camera.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Targetname of misc_portal_camera (omit for a mirror).")),
	packPoint("misc_portal_camera", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Viewpoint rendered onto a linked misc_portal_surface.")),
	packUses(kQ3TargetKeys),
	packKey("roll", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Camera roll angle in degrees.")),
	packFlag(0, "SLOWROTATE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slowly sway camera angle.")),
	packFlag(1, "FASTROTATE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quickly sway camera angle.")),
	packPoint("misc_teleporter_dest", kColorTarget, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleporter arrival point with facing angle.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Targeted by trigger_teleport.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exit facing yaw in degrees.")),
	packPoint("shooter_rocket", kColorWeapon, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires a rocket toward its target when triggered.")),
	packUses(kQ3TargetKeys),
	packKey("random", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Random spread cone in degrees.")),
	packPoint("shooter_plasma", kColorWeapon, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires a plasma bolt toward its target when triggered.")),
	packUses(kQ3TargetKeys),
	packPoint("shooter_grenade", kColorWeapon, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires a grenade toward its target when triggered.")),
	packUses(kQ3TargetKeys),
	packPoint("holdable_teleporter", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Holdable personal teleporter item.")),
	packUses(kQ3ItemKeys),
	packPoint("holdable_medkit", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Holdable medkit restoring health to 100 on use.")),
	packUses(kQ3ItemKeys),
	packPoint("item_enviro", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Battle Suit powerup protecting from splash and environmental damage.")),
	packUses(kQ3ItemKeys),
	packPoint("item_flight", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flight powerup granting temporary free flight.")),
	packUses(kQ3ItemKeys),
	packPoint("item_invis", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invisibility powerup.")),
	packUses(kQ3ItemKeys),
	packPoint("item_regen", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Regeneration powerup restoring health over time.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_grapplinghook", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grappling hook weapon pickup.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_bfg", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "BFG10K rapid energy weapon.")),
	packUses(kQ3ItemKeys),
	packPoint("ammo_bfg", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "BFG10K ammunition pack.")),
	packUses(kQ3ItemKeys),
	packBrush("func_bobbing", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brush oscillating sinusoidally along one axis.")),
	packKey("height", K::Real, "32", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Amplitude of oscillation in units.")),
	packKey("speed", K::Real, "4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds per complete oscillation cycle.")),
	packKey("phase", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Initial cycle phase from 0.0 to 1.0.")),
	packFlag(0, "X_AXIS", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Oscillate along X instead of Z.")),
	packFlag(1, "Y_AXIS", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Oscillate along Y instead of Z.")),
	packBrush("func_pendulum", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swinging pendulum brush pivoting around its origin brush.")),
	packKey("speed", K::Real, "30", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swing amplitude angle in degrees.")),
	packKey("dmg", K::Integer, "2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crush damage dealt when blocked.")),
	packBrush("func_static", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static brush entity that can be shown or hidden by scripts/shaders.")),
	packBrush("func_timer", kColorTarget, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Periodic timer firing its targets at set intervals.")),
	packUses(kQ3TargetKeys),
	packKey("wait", K::Real, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Base interval between firings in seconds.")),
	packKey("random", K::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Random variance added to wait.")),
	packFlag(0, "START_ON", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Begin firing immediately on map load.")),
	packBrush("trigger_push", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brush jump pad propelling players toward its target_position.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target apex position for the jump trajectory.")),
	packBrush("trigger_always", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires its targets automatically once the map starts.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Targets fired at startup.")),
};

// ---------------------------------------------------------------------------
// Return to Castle Wolfenstein (RTCW) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kRtcwEntities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Initial yaw in degrees.")),
	packPoint("team_CTF_redspawn", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axis multiplayer spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packFlag(0, "INVULNERABLE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn player temporarily invulnerable.")),
	packFlag(1, "STARTACTIVE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn point active from round start.")),
	packPoint("team_CTF_bluespawn", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied multiplayer spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packFlag(0, "INVULNERABLE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn player temporarily invulnerable.")),
	packFlag(1, "STARTACTIVE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn point active from round start.")),
	packPoint("team_WOLF_objective", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer spawn-group objective marker.")),
	packUses(kQ3ScriptKeys),
	packKey("description", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Objective name shown in the limbo menu.")),
	packFlag(0, "DEFAULT_AXIS", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts owned by Axis.")),
	packFlag(1, "DEFAULT_ALLIES", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts owned by Allies.")),
	packPoint("team_WOLF_checkpoint", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Capturable forward spawn flag.")),
	packUses(kQ3ScriptKeys),
	packPoint("script_multiplayer", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Anchor entity executing the multiplayer map script.")),
	packKey("scriptname", K::String, "game_manager", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script block name (usually game_manager).")),
	packBrush("script_mover", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script-driven moving brush (tanks, trams, lifts, gates).")),
	packUses(kQ3ScriptKeys),
	packKey("health", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hit points if destructible.")),
	packFlag(0, "TRIGGERSPAWN", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wait for trigger before appearing.")),
	packFlag(1, "SOLID", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Block player and projectile movement.")),
	packFlag(2, "EXPLOSIVEDAMAGEONLY", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Take damage only from explosives.")),
	packBrush("func_explosive", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible objective or breakable brushwork.")),
	packUses(kQ3ScriptKeys),
	packKey("health", K::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to shatter.")),
	packKey("type", K::Choices, "none", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Debris material spawned on destruction.")),
	packChoice("none", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default rubble")),
	packChoice("wood", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wood")),
	packChoice("glass", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Glass")),
	packChoice("metal", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Metal")),
	packChoice("gibs", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Organic")),
	packChoice("brick", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brick")),
	packChoice("stone", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stone")),
	packFlag(2, "TANK", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Can only be destroyed by dynamite or heavy ordnance.")),
	packBrush("trigger_objective_info", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bounds an engineer dynamite/satchel objective and HUD indicator.")),
	packUses(kQ3ScriptKeys),
	packKey("track", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prompt text displayed when aiming at the objective.")),
	packFlag(0, "AXIS_OBJECTIVE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Defended by Axis / attacked by Allies.")),
	packFlag(1, "ALLIED_OBJECTIVE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Defended by Allies / attacked by Axis.")),
	packBrush("trigger_flagonly", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Delivery zone triggered only by a player carrying an objective item.")),
	packUses(kQ3ScriptKeys),
	packBrush("trigger_aidoor", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allows AI soldiers to open linked doors automatically.")),
	packUses(kQ3TargetKeys),
	packBrush("func_door_rotating", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hinged rotating door pivoting around an origin brush.")),
	packUses(kQ3ScriptKeys),
	packKey("degrees", K::Real, "90", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opening arc in degrees.")),
	packKey("speed", K::Real, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Angular speed.")),
	packPoint("misc_mg42", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mounted MG42 heavy machine gun emplacement.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Centre aim yaw.")),
	packKey("harc", K::Real, "115", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horizontal traverse arc in degrees.")),
	packKey("varc", K::Real, "45", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vertical traverse arc in degrees.")),
	packPoint("ai_soldier", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player German infantry AI.")),
	packUses(kQ3ScriptKeys),
	packKey("ainame", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Unique AI script identifier.")),
	packPoint("ai_blackguard", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elite Black Guard soldier AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("ai_eliteguard", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elite Guard assassin AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("ai_venom", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy trooper carrying Venom gun or flamethrower.")),
	packUses(kQ3ScriptKeys),
	packPoint("ai_zombie", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crypt undead warrior AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("ai_loper", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Experimental leaping electrical mutant AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("ai_supersoldier", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured Uber-Soldat boss AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("ai_marker", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Navigation waypoint referenced by AI scripts.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marker name referenced by gotomarker commands.")),
	packPoint("dlight", kColorLight, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic flickering or switchable light.")),
	packKey("style", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Preset flicker animation index (1-19).")),
	packKey("_color", K::Color, "1 1 1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic light RGB colour.")),
	packPoint("corona", kColorLight, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Additive light flare sprite.")),
	packKey("scale", K::Real, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Corona size multiplier.")),
	packPoint("props_chair", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Breakable wooden chair prop.")),
	packPoint("props_flamebarrel", kColorFx, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Explosive or burning oil drum.")),
};

// ---------------------------------------------------------------------------
// Wolfenstein: Enemy Territory (Wolf:ET) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kWolfEtEntities[] = {
	packUses(kRtcwEntities),
	packBrush("func_constructible", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Engineer-built structure (bridge, command post, MG nest, barricade).")),
	packUses(kQ3ScriptKeys),
	packKey("constages", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Semicolon-separated entity names for build stages.")),
	packKey("desstages", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Entity names shown when destroyed.")),
	packFlag(0, "START_BUILT", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start map in completed state.")),
	packFlag(1, "INVULNERABLE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cannot be destroyed after construction.")),
	packFlag(2, "AXIS_CONSTRUCTIBLE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Buildable by Axis engineers.")),
	packFlag(3, "ALLIED_CONSTRUCTIBLE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Buildable by Allied engineers.")),
	packPoint("info_limbo_camera", kColorMisc, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Camera vantage shown in the Limbo deployment screen.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target entity the camera looks toward.")),
	packKey("objective", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Objective index associated with this camera.")),
	packPoint("misc_commandmap_marker", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Places an objective icon on the tactical command map.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Referenced by trigger_objective_info.")),
	packPoint("misc_cabinet_health", kColorHealth, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Refilling medkit cabinet.")),
	packKey("healthtotal", K::Integer, "20", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum health packs stored.")),
	packKey("healthrate", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Regeneration rate.")),
	packPoint("misc_cabinet_supply", kColorAmmo, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Refilling ammunition cabinet.")),
	packKey("ammototal", K::Integer, "20", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum ammo packs stored.")),
	packKey("ammorate", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Regeneration rate.")),
	packPoint("misc_constructiblemarker", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blueprint crate showing where an engineer can build.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Linked to func_constructible.")),
	packPoint("misc_landmine", kColorWeapon, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pre-placed landmine hazard.")),
	packBrush("trigger_heal", kColorHealth, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Volume that continuously heals players inside it.")),
	packKey("healrate", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health restored per second.")),
	packBrush("trigger_ammo", kColorAmmo, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Volume that continuously resupplies ammunition.")),
	packKey("ammorate", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammo restored per second.")),
	packPoint("team_CTF_redflag", kColorTeamRed, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axis-guarded objective item (documents, gold, radar parts).")),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Objective display name.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carried item MD3 model.")),
	packPoint("team_CTF_blueflag", kColorTeamBlue, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied-guarded objective item.")),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Objective display name.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carried item MD3 model.")),
	packPoint("info_train_spline_main", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Primary spline node guiding escort vehicles such as tanks and trucks.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spline point identifier.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Next spline node in sequence.")),
	packKey("control", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bezier control handle (info_train_spline_control).")),
	packPoint("info_train_spline_control", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Curvature control handle for info_train_spline_main.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Control point name.")),
	packPoint("misc_gamemodel", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animated or script-controlled MD3/MDC model entity.")),
	packUses(kQ3ScriptKeys),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Model file path.")),
	packKey("frames", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Number of animation frames.")),
	packKey("fps", K::Integer, "20", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animation playback rate.")),
};

// ---------------------------------------------------------------------------
// Star Wars Jedi Knight II: Jedi Outcast (JK2) & Jedi Academy (JA) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kJk2Entities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player start point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_duel", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "1v1 lightsaber duel spawn point.")),
	packPoint("info_player_duel1", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Duel Challenger 1 spawn point.")),
	packPoint("info_player_duel2", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Duel Challenger 2 spawn point.")),
	packPoint("info_player_intermission", kColorMisc, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "End-of-match spectator camera.")),
	packPoint("NPC_spawner", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Generic ICARUS-scripted NPC spawner.")),
	packUses(kQ3TargetKeys),
	packKey("NPC_type", K::String, "stormtrooper", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "NPC definition name from ext_data/npcs.cfg.")),
	packKey("count", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Number of NPCs spawned (-1 for unlimited).")),
	packKey("spawnscript", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ICARUS script executed when spawned.")),
	packPoint("NPC_Stormtrooper", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Imperial Stormtrooper armed with an E-11 blaster.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Reborn", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dark Jedi lightsaber duelist.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Imperial", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Imperial officer.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Rodian", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rodian sniper mercenary.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Weequay", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weequay mercenary.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Probe", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating Imperial Viper probe droid.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_ATST", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Imperial AT-ST bipedal walker.")),
	packUses(kQ3TargetKeys),
	packPoint("waypoint_navgoal", kColorTarget, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI navigation node linked automatically for bot and NPC pathing.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional waypoint name for ICARUS scripts.")),
	packPoint("ref_tag", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reference position and orientation tag used by ICARUS scripts and movers.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tag name referenced in scripts.")),
	packKey("angles", K::Vector, "0 0 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tag orientation in degrees.")),
	packPoint("fx_runner", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays an .efx particle effect continuously or when triggered.")),
	packUses(kQ3TargetKeys),
	packKey("fxFile", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Effect file path under effects/ (without extension).")),
	packKey("delay", K::Integer, "1000", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Milliseconds between repeats.")),
	packFlag(0, "START_OFF", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wait for trigger before playing effect.")),
	packFlag(1, "ONESHOT", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Play once each time triggered.")),
	packPoint("target_scriptrunner", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Runs an ICARUS script file when triggered.")),
	packUses(kQ3TargetKeys),
	packKey("usescript", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ICARUS script path relative to scripts/.")),
	packBrush("func_usable", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Interactive switch, console, or toggleable forcefield brush.")),
	packUses(kQ3TargetKeys),
	packFlag(0, "STARTOFF", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start hidden and non-solid.")),
	packFlag(3, "PLAYER_LOCKED", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cannot be used directly by the player.")),
	packBrush("func_breakable", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shatterable glass, crate, or structural brush.")),
	packUses(kQ3TargetKeys),
	packKey("health", K::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to break.")),
	packKey("material", K::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Debris material type.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Glass")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Metal")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wood")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stone")),
	packBrush("func_glass", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-pane breakable glass window.")),
	packPoint("misc_model_breakable", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Breakable MD3/Ghoul2 prop.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prop model path.")),
	packPoint("misc_security_panel", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Key-locked security console.")),
	packUses(kQ3TargetKeys),
	packPoint("weapon_bryar_pistol", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bryar blaster pistol.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_blaster", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "E-11 Imperial blaster rifle.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_disruptor", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tenloss DXR-6 disruptor sniper rifle.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_bowcaster", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wookiee bowcaster.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_repeater", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Imperial Heavy Repeater.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_demp2", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DEMP 2 ion gun.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_flechette", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Golan Arms FC1 flechette shotgun.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_rocket_launcher", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Merr-Sonn PLX-2M rocket launcher.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_thermal", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Thermal detonators.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_trip_mine", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser trip mines.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_det_pack", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Remote detonation packs.")),
	packUses(kQ3ItemKeys),
	packPoint("item_medpak_instant", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Instant-use health pack.")),
	packUses(kQ3ItemKeys),
	packPoint("item_shield_lrg_instant", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large instant shield battery.")),
	packUses(kQ3ItemKeys),
	packPoint("item_bacta", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Portable bacta canister.")),
	packUses(kQ3ItemKeys),
	packPoint("item_seeker", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seeker combat drone item.")),
	packUses(kQ3ItemKeys),
};

constexpr PackEntityRow kJaExtraEntities[] = {
	packUses(kJk2Entities),
	packPoint("info_player_siegeteam1", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Siege Team 1 (attackers) player spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_siegeteam2", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Siege Team 2 (defenders) player spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_siege_objective", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Declares a Siege mission objective synced with the .siege file.")),
	packUses(kQ3TargetKeys),
	packKey("objective", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Objective key inside the map's .siege definition.")),
	packPoint("info_siege_radaricon", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Places a Siege radar marker at this point.")),
	packPoint("misc_siege_item", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carryable Siege objective item.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Vehicle", kColorMisc, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pilotable vehicle (swoop bike, tauntaun, AT-ST, starfighter).")),
	packKey("NPC_type", K::String, "swoop", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vehicle definition name from ext_data/vehicles/.")),
	packPoint("NPC_Rancor", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Giant Rancor beast NPC.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Wampa", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hoth Wampa ice creature NPC.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Tusken", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tusken Raider NPC.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Jawa", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tatooine Jawa NPC.")),
	packPoint("weapon_concussion_rifle", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stouker concussion rifle.")),
	packUses(kQ3ItemKeys),
	packPoint("item_jetpack", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wearable Mandalorian jetpack.")),
	packUses(kQ3ItemKeys),
	packPoint("item_cloak", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Personal cloaking device.")),
	packUses(kQ3ItemKeys),
	packPoint("misc_weather_zone", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weather zone bounding rain, snow, or sandstorms.")),
};

// ---------------------------------------------------------------------------
// Star Trek: Voyager - Elite Force (STVEF) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kStvefEntities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elite Force adds soundtrack, red-alert lighting, and Holomatch arena keys.")),
	packKey("music", K::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Background music file.")),
	packKey("soundSet", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient Starfleet deck sound set.")),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player mission start.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starting yaw.")),
	packPoint("info_player_deathmatch", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Holomatch free-for-all spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("team_CTF_redspawn", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Holomatch Red team spawn.")),
	packPoint("team_CTF_bluespawn", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Holomatch Blue team spawn.")),
	packPoint("NPC_Borg", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adaptive Borg drone NPC.")),
	packKey("NPC_targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ICARUS script NPC handle.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Klingon", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Klingon warrior NPC.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Hirogen", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hirogen hunter NPC.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Malon", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Malon scavenger NPC.")),
	packUses(kQ3TargetKeys),
	packPoint("NPC_Species8472", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Species 8472 bio-warrior NPC.")),
	packUses(kQ3TargetKeys),
	packPoint("weapon_phaser", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starfleet Type-II phaser.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_compressionrifle", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Phaser compression rifle.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_imod", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Infinity Modulator anti-Borg weapon.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_scavenger", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scavenger crystal rifle.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_stasisweapon", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stasis energy projector.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_grenadelauncher", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Compound grenade launcher.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_tetriondisruptor", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tetryon pulse disruptor.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_quantumburst", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Photon burst launcher.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_dreadnought", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arc welder heavy energy weapon.")),
	packUses(kQ3ItemKeys),
	packPoint("holdable_transporter", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Personal site-to-site transporter.")),
	packUses(kQ3ItemKeys),
	packPoint("holdable_detpack", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Placeable Starfleet detpack.")),
	packUses(kQ3ItemKeys),
	packPoint("holdable_shield", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Portable personal forcefield.")),
	packUses(kQ3ItemKeys),
	packBrush("func_forcefield", kColorFx, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Toggleable Starfleet containment forcefield.")),
	packKey("dmg", K::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shock damage when touched.")),
	packFlag(0, "START_OFF", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Forcefield begins disabled until triggered.")),
	packUses(kQ3TargetKeys),
	packBrush("func_usable", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Interactive LCARS panel, lift call switch, or destructible console.")),
	packUses(kQ3TargetKeys),
	packPoint("misc_turret", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Automated ceiling or wall defence turret.")),
	packKey("health", K::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Turret hit points.")),
	packUses(kQ3TargetKeys),
};

// ---------------------------------------------------------------------------
// Soldier of Fortune II: Double Helix (SoF2) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kSof2Entities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player mission start.")),
	packPoint("gametype_player", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer team or deathmatch spawn point.")),
	packKey("gametype", K::String, "dm tdm ctf inf elim", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Space-separated modes using this spawn (dm, tdm, ctf, inf, elim, dem).")),
	packKey("spawnflags", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team selector flags.")),
	packFlag(0, "RED_TEAM", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team spawn.")),
	packFlag(1, "BLUE_TEAM", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team spawn.")),
	packPoint("gametype_item", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CTF flag, Infiltration briefcase, or Demolition bomb.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Item identifier referenced by the gametype script.")),
	packKey("gametype", K::String, "ctf inf dem", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Modes in which this item spawns.")),
	packBrush("gametype_trigger", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Capture zone, extraction area, or bomb site volume.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trigger name used by gametype logic.")),
	packKey("gametype", K::String, "ctf inf dem", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Modes in which this zone is active.")),
	packPoint("misc_G2model", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ghoul2 animated or static map prop.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ghoul2 .glm model path.")),
	packBrush("func_breakable_brush", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible structural brushwork.")),
	packUses(kQ3TargetKeys),
	packKey("health", K::Integer, "50", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to break.")),
	packBrush("func_glass", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shatterable glass pane.")),
	packPoint("pickup_weapon_M4", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "M4 assault rifle pickup.")),
	packPoint("pickup_weapon_AK_74", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AK-74 assault rifle pickup.")),
	packPoint("pickup_weapon_MSG90A1", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MSG90A1 sniper rifle pickup.")),
	packPoint("pickup_weapon_USAS_12", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "USAS-12 automatic shotgun pickup.")),
	packPoint("pickup_weapon_M60", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "M60 machine gun pickup.")),
	packPoint("pickup_weapon_RPG_7", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RPG-7 rocket launcher pickup.")),
	packPoint("pickup_health_big", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large medical kit.")),
	packPoint("pickup_armor_big", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy body armour.")),
	packPoint("fx_play_effect", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays a named .efx particle effect.")),
	packKey("effect", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Effect path under effects/.")),
};

// ---------------------------------------------------------------------------
// Medal of Honor: Allied Assault (MoHAA) Entities
// ---------------------------------------------------------------------------

constexpr PackEntityRow kMohaaEntities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player mission start.")),
	packPoint("info_player_allied", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied team multiplayer spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_axis", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axis team multiplayer spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_deathmatch", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Free-for-all multiplayer spawn point.")),
	packPoint("info_splinepath", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Camera and vehicle spline path node.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spline node name.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Next spline node.")),
	packPoint("script_skyorigin", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Origin of the 3D skybox portal room.")),
	packPoint("script_origin", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scriptable position reference marker.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Name used in Morpheus .scr scripts.")),
	packPoint("script_model", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script-controlled TIKI model prop.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "TIKI .tik model path.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script reference name.")),
	packBrush("script_object", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scriptable moving or destructible brush object.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script reference name.")),
	packBrush("func_ladder", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Climbable ladder volume.")),
	packBrush("func_exploder", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script-triggered explosive brush.")),
	packBrush("trigger_use", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player-activated Use trigger (radios, bombs, switches).")),
	packUses(kQ3TargetKeys),
	packPoint("info_vehiclepoint", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vehicle pathing node for tanks and halftracks.")),
	packKey("targetname", K::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Node name.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Next vehicle point.")),
	packPoint("func_emitter", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Emitter playing a TIKI particle effect.")),
	packKey("emitter", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Effect identifier.")),
};

// ---------------------------------------------------------------------------
// OpenArena Entities (Q3 + OA Missionpack / Elimination / Double Domination)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kOpenArenaEntities[] = {
	packUses(kQ3ExtraEntities),
	packPoint("team_CTF_neutralflag", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "White neutral flag for One-Flag CTF.")),
	packPoint("team_redobelisk", kColorTeamRed, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Overload obelisk / Harvester receptacle.")),
	packPoint("team_blueobelisk", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue Overload obelisk / Harvester receptacle.")),
	packPoint("team_neutralobelisk", kColorNeutral, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Central skull generator for Harvester.")),
	packPoint("domination_point", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Capturable Domination control point.")),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Control point name.")),
	packPoint("team_dom_pointRed", kColorTeamRed, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Double Domination Point A.")),
	packPoint("team_dom_pointBlue", kColorTeamBlue, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Double Domination Point B.")),
	packPoint("weapon_nailgun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "OpenArena Nailgun.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_prox_launcher", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Proximity Mine Launcher.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_chaingun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High-rate Chaingun.")),
	packUses(kQ3ItemKeys),
	packPoint("ammo_nails", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nailgun ammo.")),
	packPoint("ammo_mines", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Proximity mines ammo.")),
	packPoint("ammo_belt", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaingun ammo belt.")),
	packPoint("item_scout", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scout rune: increased speed and fire rate.")),
	packPoint("item_guard", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Guard rune: 200 max health and regeneration.")),
	packPoint("item_doubler", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doubler rune: doubled weapon damage.")),
	packPoint("item_ammoregen", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammo Regen rune: regenerates ammo continuously.")),
	packPoint("holdable_kamikaze", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kamikaze shockwave holdable.")),
	packPoint("holdable_invulnerability", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invulnerability sphere holdable.")),
};

// ---------------------------------------------------------------------------
// Xonotic / Nexuiz Entities (DarkPlaces Q3BSP)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kXonoticEntities[] = {
	packUses(kQ3ExtraEntities),
	packPoint("info_player_team1", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team player spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_team2", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team player spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_team3", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow team player spawn.")),
	packPoint("info_player_team4", kColorTrigger, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pink team player spawn.")),
	packPoint("item_flag_team1", kColorTeamRed, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red CTF flag.")),
	packPoint("item_flag_team2", kColorTeamBlue, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue CTF flag.")),
	packPoint("item_flag_neutral", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Neutral CTF flag.")),
	packPoint("dom_controlpoint", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Domination control point.")),
	packPoint("onslaught_generator", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Onslaught base power generator.")),
	packKey("team", K::Integer, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Owner team code (5 Red, 14 Blue).")),
	packPoint("onslaught_controlpoint", kColorNeutral, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Onslaught capturable power node.")),
	packBrush("trigger_race_checkpoint", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Race / CTS lap checkpoint volume.")),
	packKey("cnt", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sequential checkpoint index (0 = start/finish).")),
	packPoint("weapon_electro", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Electro plasma combo gun.")),
	packPoint("weapon_crylink", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crylink bouncing plasma spread gun.")),
	packPoint("weapon_vortex", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vortex hitscan sniper railgun.")),
	packPoint("weapon_hagar", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hagar rapid mini-rocket launcher.")),
	packPoint("weapon_devastator", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Devastator guided rocket launcher.")),
	packPoint("weapon_mortar", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mortar bouncing grenade launcher.")),
	packPoint("weapon_machinegun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Machinegun.")),
	packPoint("weapon_arc", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arc lightning beam weapon.")),
	packPoint("item_strength", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strength powerup (increased damage and impulse).")),
	packPoint("item_shield", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shield powerup (reduced incoming damage).")),
	packPoint("item_jetpack", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jetpack flight item.")),
	packPoint("item_armor_big", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Big armour (50).")),
	packPoint("item_armor_mega", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mega armour (100).")),
	packPoint("item_health_mega", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mega health (100).")),
	packPoint("light_rt", kColorLight, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DarkPlaces realtime dynamic light.")),
	packKey("light", K::Real, "300", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Realtime light radius.")),
	packKey("_color", K::Color, "1 1 1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RGB colour.")),
};

// ---------------------------------------------------------------------------
// Call of Duty (2003) Entities (idTech 3 / Infinity Ward)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kCod1Entities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Call of Duty (2003) adds compass northyaw, directional sunlight, and ambient atmosphere keys.")),
	packKey("northyaw", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Compass north orientation in degrees.")),
	packKey("sunlight", K::Real, "1.2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional sun intensity.")),
	packKey("suncolor", K::Color, "1 0.95 0.85", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional sun RGB colour.")),
	packKey("sundirection", K::Vector, "-45 135 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional sun pitch yaw roll.")),
	packKey("ambient", K::Real, "0.2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Base ambient light level.")),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player mission start.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("mp_deathmatch_spawn", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Free-for-all Deathmatch spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("mp_teamdeathmatch_spawn", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team Deathmatch spawn point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("mp_searchanddestroy_spawn_allied", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Search & Destroy Allied spawn.")),
	packPoint("mp_searchanddestroy_spawn_axis", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Search & Destroy Axis spawn.")),
	packPoint("mp_retrieval_spawn_allied", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Retrieval Allied spawn.")),
	packPoint("mp_retrieval_spawn_axis", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Retrieval Axis spawn.")),
	packPoint("mp_behind_enemy_lines_spawn", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Behind Enemy Lines spawn point.")),
	packPoint("mp_global_intermission", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer lobby intermission camera.")),
	packKey("angles", K::Vector, "0 0 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Camera pitch yaw roll.")),
	packPoint("actor_axis_wehrmacht_soldier", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axis Wehrmacht rifleman AI actor.")),
	packUses(kQ3ScriptKeys),
	packPoint("actor_ally_us_airborne", kColorTeamBlue, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied US Airborne squadmate AI actor.")),
	packUses(kQ3ScriptKeys),
	packPoint("node_cover_left", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI left-peek corner cover node.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cover facing direction.")),
	packPoint("node_cover_right", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI right-peek corner cover node.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cover facing direction.")),
	packPoint("node_cover_crouch", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI low-wall crouch cover node.")),
	packPoint("node_cover_stand", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI standing cover node.")),
	packPoint("info_grenade_hint", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI grenade throw hint target.")),
	packPoint("script_origin", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GSC script spatial anchor.")),
	packUses(kQ3TargetKeys),
	packPoint("script_model", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scriptable XModel static/animated prop.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "XModel asset path.")),
	packUses(kQ3TargetKeys),
	packPoint("script_vehicle", kColorMisc, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scripted tank, truck, or halftrack vehicle.")),
	packKey("vehicletype", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vehicle definition name.")),
	packUses(kQ3TargetKeys),
	packBrush("script_brushmodel", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script-moved or toggleable GSC brush model.")),
	packUses(kQ3TargetKeys),
	packBrush("trigger_use", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player-activated Use trigger (plant bomb, radio, pickup).")),
	packKey("cursorhint", K::String, "HINT_ACTIVATE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HUD interaction prompt icon.")),
	packUses(kQ3TargetKeys),
	packBrush("trigger_damage", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires GSC script when damaged by gunfire or explosives.")),
	packUses(kQ3TargetKeys),
};

// ---------------------------------------------------------------------------
// Star Trek: Elite Force II, American McGee's Alice, F.A.K.K. 2, Tremulous
// ---------------------------------------------------------------------------

constexpr PackEntityRow kEf2Entities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elite Force II (UberTools) uses TIKI models and Morpheus .scr level scripts.")),
	packKey("soundtrack", K::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Level music definition.")),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player mission start.")),
	packPoint("info_ef2_spawn", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elite Force II multiplayer arena spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("actor_exomorph", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exomorph alien warrior AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("actor_borg_drone", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Borg drone AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("weapon_compressionrifle", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Federation Compression Rifle.")),
	packPoint("weapon_quantumburst", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quantum Burst launcher.")),
	packPoint("weapon_tetryon", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tetryon Gatling Gun.")),
	packPoint("weapon_tricorder", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starfleet scanning Tricorder.")),
	packPoint("script_model", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scriptable TIKI model prop.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "TIKI .tik path.")),
	packUses(kQ3TargetKeys),
	packBrush("script_object", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scriptable brush mover or interactive console.")),
	packUses(kQ3TargetKeys),
	packBrush("func_door", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sliding Federation bulkhead door.")),
	packUses(kQ3TargetKeys),
};

constexpr PackEntityRow kAliceEntities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "American McGee's Alice uses UberTools TIKI models and .scr level scripts.")),
	packKey("soundtrack", K::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wonderland area music.")),
	packPoint("info_player_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alice level start point.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("actor_cardguard", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Queen of Hearts Card Guard enemy.")),
	packUses(kQ3ScriptKeys),
	packPoint("actor_jabberwock", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jabberwock boss creature.")),
	packUses(kQ3ScriptKeys),
	packPoint("actor_cheshirecat", kColorTeamBlue, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cheshire Cat guide NPC.")),
	packUses(kQ3ScriptKeys),
	packPoint("weapon_vorpalblade", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vorpal Blade melee/throwing knife.")),
	packPoint("weapon_cards", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Razor-sharp Playing Cards.")),
	packPoint("weapon_jacks", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seeking Jacks weapon.")),
	packPoint("weapon_icewand", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Frost-casting Ice Wand.")),
	packPoint("weapon_blunderbuss", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jabberwock's Eye / Blunderbuss cannon.")),
	packPoint("info_pathnode", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI navigation path node.")),
	packUses(kQ3TargetKeys),
	packBrush("script_object", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scripted platform, puzzle gear, or moving obstacle.")),
	packUses(kQ3TargetKeys),
	packBrush("func_rotatingdoor", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swinging Wonderland door.")),
	packUses(kQ3TargetKeys),
};

constexpr PackEntityRow kFakk2Entities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy Metal: F.A.K.K. 2 uses Ritual UberTools TIKI models and .scr scripts.")),
	packKey("soundtrack", K::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Area soundtrack.")),
	packPoint("info_julie_start", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Julie starting location.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("actor_gith", kColorMonster, kBoxNpc, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gith invader warrior AI.")),
	packUses(kQ3ScriptKeys),
	packPoint("weapon_fakk_sword", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Right-hand melee blade pickup.")),
	packPoint("weapon_uzi", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid-fire dual-wield Uzi.")),
	packPoint("weapon_flamethrower", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy flamethrower.")),
	packPoint("info_pathnode", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI waypoint node.")),
	packUses(kQ3TargetKeys),
	packPoint("func_fakk_beam", kColorFx, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "UberTools energy beam emitter.")),
	packUses(kQ3TargetKeys),
	packBrush("script_object", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scriptable UberTools brush.")),
	packUses(kQ3TargetKeys),
};

constexpr PackEntityRow kTremulousEntities[] = {
	packUses(kQ3Map2WorldspawnExtras),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tremulous / Unvanquished supports build-point budgets and alien/human base layouts.")),
	packKey("humanBuildPoints", K::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default Human build-point budget.")),
	packKey("alienBuildPoints", K::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default Alien build-point budget.")),
	packKey("disabledEquipment", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Comma-separated human equipment disabled on this map.")),
	packKey("disabledClasses", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Comma-separated alien classes disabled on this map.")),
	packPoint("team_alien_spawn", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien Egg spawn structure.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("team_alien_overmind", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien Overmind central hive brain.")),
	packPoint("team_alien_acid_tube", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Automated Alien Acid Tube defence.")),
	packPoint("team_alien_barricade", kColorMonster, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien Barricade defensive wall.")),
	packPoint("team_alien_booster", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien poison/regeneration Booster.")),
	packPoint("team_alien_trapper", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall/ceiling Alien Trapper turret.")),
	packPoint("team_alien_hive", kColorMonster, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien insect-swarm Hive.")),
	packPoint("team_human_spawn", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Human Telenode spawn pad.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("team_human_reactor", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Human Reactor central power core.")),
	packPoint("team_human_mgturret", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Automated Human Machinegun Turret.")),
	packPoint("team_human_tesla", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High-voltage Human Tesla Generator.")),
	packPoint("team_human_armoury", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Human Armoury weapon/upgrade terminal.")),
	packPoint("team_human_medistat", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Human Medistation healing pad.")),
	packPoint("team_human_dcc", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Human Defence Computer.")),
	packPoint("team_human_repeater", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Remote Human Reactor Power Repeater.")),
	packPoint("pos_player_intermission", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spectator / team-select intermission camera.")),
	packPoint("pos_alien_intermission", kColorMonster, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alien join-queue camera.")),
	packPoint("pos_human_intermission", kColorTeamBlue, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Human join-queue camera.")),
	packBrush("trigger_buildable", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires when a matching buildable structure is placed inside.")),
	packKey("buildables", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Comma-separated buildable names.")),
	packUses(kQ3TargetKeys),
	packBrush("trigger_class", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires only for specified alien classes or humans.")),
	packKey("classes", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Comma-separated class names.")),
	packUses(kQ3TargetKeys),
	packBrush("trigger_equipment", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires when a human carries specified equipment.")),
	packUses(kQ3TargetKeys),
	packPoint("trigger_stage", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires targets when a team reaches the specified evolution stage (1-3).")),
	packKey("team", K::Choices, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monitored team.")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Aliens")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Humans")),
	packKey("stage", K::Integer, "2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Required team stage (2 or 3).")),
	packUses(kQ3TargetKeys),
	packPoint("trigger_win", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ends the match with victory for the specified team.")),
	packKey("team", K::Choices, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Winning team.")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Aliens")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Humans")),
};

// ---------------------------------------------------------------------------
// idTech 3 Mod Entity Overlays
// ---------------------------------------------------------------------------

constexpr PackEntityRow kQ3TeamArenaMod[] = {
	packPoint("team_CTF_neutralflag", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "White neutral flag for One-Flag CTF.")),
	packPoint("team_redobelisk", kColorTeamRed, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team Overload obelisk / Harvester base.")),
	packPoint("team_blueobelisk", kColorTeamBlue, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team Overload obelisk / Harvester base.")),
	packPoint("team_neutralobelisk", kColorNeutral, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Harvester neutral skull generator.")),
	packPoint("weapon_nailgun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team Arena Nailgun.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_prox_launcher", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team Arena Proximity Mine Launcher.")),
	packUses(kQ3ItemKeys),
	packPoint("weapon_chaingun", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team Arena Chaingun.")),
	packUses(kQ3ItemKeys),
	packPoint("ammo_nails", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nailgun nails.")),
	packPoint("ammo_mines", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Proximity mines.")),
	packPoint("ammo_belt", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaingun belt ammo.")),
	packPoint("item_scout", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scout team rune.")),
	packPoint("item_guard", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Guard team rune.")),
	packPoint("item_doubler", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doubler team rune.")),
	packPoint("item_ammoregen", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammo Regen team rune.")),
	packPoint("item_kamikaze", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kamikaze shockwave holdable item.")),
	packPoint("holdable_kamikaze", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kamikaze holdable (alternate classname).")),
	packPoint("holdable_invulnerability", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stationary Invulnerability sphere holdable.")),
	packExtendPrefix("info_player_,team_,item_,weapon_,ammo_,holdable_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports Team Arena gametype filtering keys.")),
	packKey("gametype", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Space-separated modes (ffa, tournament, single, team, ctf, oneflag, obelisk, harvester).")),
	packKey("notq3a", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in vanilla Quake III Arena.")),
};

constexpr PackEntityRow kQ3CpmaMod[] = {
	packExtend("worldspawn"),
	packKey("notta", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disable Team Arena items in CPMA rulesets.")),
	packPoint("item_armor_jacket", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CPMA Green Armour (50 armour, 50% protection).")),
	packUses(kQ3ItemKeys),
	packPoint("info_player_start_red", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CPMA Red team spawn point.")),
	packPoint("info_player_start_blue", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CPMA Blue team spawn point.")),
	packPoint("item_backpack", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CPMA backpack pickup.")),
	packUses(kQ3ItemKeys),
	packPoint("info_notnull_big", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CPMA positional helper for teleporters and spawn points.")),
	packExtendPrefix("info_player_,team_,item_,weapon_,ammo_,holdable_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports CPMA mode-specific gametype filtering.")),
	packKey("gametype", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CPMA modes where this entity spawns (ffa, 1v1, hm, tdm, ctf, ca, ft, da).")),
	packKey("notfree", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in FFA/1v1.")),
	packKey("notteam", K::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omit in team modes.")),
};

constexpr PackEntityRow kQ3DefragMod[] = {
	packExtend("worldspawn"),
	packKey("df_style", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DeFRaG map style tag (strafe, rocket, plasma, freestyle).")),
	packPoint("target_startTimer", kColorPlayer, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts the player's DeFRaG run clock when triggered.")),
	packUses(kQ3TargetKeys),
	packPoint("target_stopTimer", kColorTeamRed, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stops and records the player's DeFRaG run time.")),
	packUses(kQ3TargetKeys),
	packPoint("target_checkpoint", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Records an intermediate split time and enforces route order.")),
	packUses(kQ3TargetKeys),
	packPoint("target_init", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Resets player inventory, armour, powerups, and holdables at run start.")),
	packUses(kQ3TargetKeys),
	packFlag(0, "KEEP_ARMOR", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Do not strip armour.")),
	packFlag(1, "KEEP_HEALTH", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Do not reset health to 100.")),
	packFlag(2, "KEEP_WEAPONS", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Do not strip weapons.")),
	packFlag(3, "KEEP_POWERUPS", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Do not strip powerups.")),
	packFlag(4, "KEEP_HOLDABLES", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Do not strip holdables.")),
	packPoint("target_speed", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets or adds player horizontal/vertical velocity.")),
	packUses(kQ3TargetKeys),
	packKey("speed", K::Real, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target speed or boost delta in units/sec.")),
	packFlag(0, "PERCENTAGE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Interpret speed as a percentage of current velocity.")),
	packFlag(1, "ADD", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Add speed rather than overriding.")),
	packPoint("target_fragsFilter", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires targets only when the player has at least `frags` points.")),
	packUses(kQ3TargetKeys),
	packKey("frags", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Required frag count.")),
	packPoint("target_smallprint", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shows a compact HUD hint message.")),
	packUses(kQ3TargetKeys),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Message text.")),
	packPoint("target_multimanager", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires multiple targets with per-target delays.")),
	packUses(kQ3TargetKeys),
	packPoint("weapon_plasma_infinite", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DeFRaG Plasma Gun marker (pair with target_give/count).")),
};

constexpr PackEntityRow kQ3OspMod[] = {
	packExtend("worldspawn"),
	packKey("osp_gametype", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional OSP ruleset hint.")),
	packPoint("info_player_clanarena", kColorNeutral, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "OSP Clan Arena spawn point.")),
	packPoint("team_CTF_redspawn_ca", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "OSP Red team Clan Arena spawn.")),
	packPoint("team_CTF_bluespawn_ca", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "OSP Blue team Clan Arena spawn.")),
	packPoint("item_armor_green", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "OSP Green Armour (25/50 depending on ruleset).")),
	packUses(kQ3ItemKeys),
};

constexpr PackEntityRow kQ3ThreewaveMod[] = {
	packPoint("team_CTF_redflag", kColorTeamRed, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Threewave Red team flag.")),
	packPoint("team_CTF_blueflag", kColorTeamBlue, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Threewave Blue team flag.")),
	packPoint("info_portal_capture_red", kColorTeamRed, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CaptureStrike Red team portal capture point.")),
	packPoint("info_portal_capture_blue", kColorTeamBlue, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CaptureStrike Blue team portal capture point.")),
	packPoint("item_rune_resistance", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Threewave Earth/Resistance rune.")),
	packPoint("item_rune_strength", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Threewave Black/Strength rune.")),
	packPoint("item_rune_haste", kColorFx, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Threewave Hell/Haste rune.")),
	packPoint("item_rune_regeneration", kColorHealth, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Threewave Elder/Regeneration rune.")),
};

constexpr PackEntityRow kQ3QuakeLiveMod[] = {
	packUses(kQ3TeamArenaMod),
	packPoint("weapon_hmg", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live Heavy Machinegun.")),
	packUses(kQ3ItemKeys),
	packPoint("ammo_hmg", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy Machinegun ammunition.")),
	packUses(kQ3ItemKeys),
	packPoint("item_armor_jacket", kColorItem, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live Green Armour (25 armour).")),
	packUses(kQ3ItemKeys),
	packPoint("item_key_silver", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live tutorial/objective silver key.")),
	packPoint("item_key_gold", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live tutorial/objective gold key.")),
	packPoint("race_point", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live Race mode start/checkpoint/finish marker.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Next race_point in sequence.")),
	packPoint("info_player_race", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live Race spawn point.")),
	packPoint("domination_point", kColorNeutral, kBoxFlag, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live Domination point.")),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Point display label.")),
	packPoint("advert_cell", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Live banner placement quad.")),
};

constexpr PackEntityRow kQ3UrbanTerrorMod[] = {
	packPoint("info_ut_spawn", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Urban Terror team/FFA player spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packKey("group", K::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn group ID.")),
	packFlag(0, "RED", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team spawn.")),
	packFlag(1, "BLUE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team spawn.")),
	packPoint("info_ut_bombsite", kColorTeamRed, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bomb & Defuse plant target marker.")),
	packKey("message", K::String, "Bomb Site A", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Site label shown on HUD.")),
	packBrush("func_ut_door", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Urban Terror interactive sliding/rotating door.")),
	packUses(kQ3TargetKeys),
	packBrush("func_breakable", kColorBrush, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Breakable glass, crates, or vents.")),
	packKey("health", K::Integer, "20", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to break.")),
	packBrush("ut_jump_pad", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Urban Terror Jump Mode launch pad.")),
	packKey("target", K::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target apex position.")),
	packPoint("ut_jump_checkpoint", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jump Mode checkpoint save pad.")),
	packPoint("ut_jump_start", kColorPlayer, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jump Mode timer start trigger.")),
	packPoint("ut_jump_stop", kColorTeamRed, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jump Mode timer stop trigger.")),
};

constexpr PackEntityRow kEtProMod[] = {
	packExtend("worldspawn"),
	packKey("etpro_mapscript", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional ETPro external mapscript override note.")),
	packPoint("misc_cabinet_health", kColorHealth, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ETPro-compatible refilling health cabinet.")),
	packKey("healthtotal", K::Integer, "20", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum health pool.")),
	packPoint("misc_cabinet_supply", kColorAmmo, kBoxLarge, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ETPro-compatible refilling supply cabinet.")),
	packKey("ammototal", K::Integer, "20", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum ammo pool.")),
	packBrush("func_invisible_user", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invisible activate-on-use volume used by ETPro mapscripts.")),
	packUses(kQ3ScriptKeys),
	packPoint("target_script_trigger", kColorTarget, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Executes a named trigger block inside the ETPro mapscript.")),
	packUses(kQ3ScriptKeys),
};

constexpr PackEntityRow kJaMovieBattlesMod[] = {
	packPoint("info_player_siegeteam1", kColorTeamRed, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Movie Battles II Imperial / Dark Side spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_player_siegeteam2", kColorTeamBlue, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Movie Battles II Rebel / Light Side spawn.")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("mb2_objective", kColorNeutral, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Movie Battles II round objective tracker.")),
	packUses(kQ3TargetKeys),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Objective caption displayed to players.")),
	packPoint("mb2_icon", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HUD waypoint icon marker for Movie Battles II objectives.")),
	packBrush("mb2_trigger_hack", kColorTrigger, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Timed hacking console zone for Movie Battles II objectives.")),
	packUses(kQ3TargetKeys),
	packKey("wait", K::Real, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds required to complete the hack.")),
};

constexpr PackEntityRow kQ3Ra3Mod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 3 supports multiple independent arenas inside a single map.")),
	packKey("arenacount", K::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Total number of arenas in this Rocket Arena 3 map.")),
	packPoint("info_player_arena", kColorPlayer, kBoxPlayer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 3 per-arena player spawn point.")),
	packNeeds("arena", K::Integer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room number (1..N).")),
	packKey("angle", K::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Facing yaw.")),
	packPoint("info_arena_selector", kColorNeutral, kBoxSmall, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 3 room metadata and default mode marker.")),
	packNeeds("arena", K::Integer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room number.")),
	packKey("message", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room name shown in the RA3 menu.")),
	packExtendPrefix("info_player_,info_notnull,trigger_teleport,trigger_push", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Set arena to bind this entity to a Rocket Arena 3 room.")),
	packKey("arena", K::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room number (1..N).")),
};

constexpr PackEntityRow kEtLegacyMod[] = {
	packUses(kEtProMod),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ET: Legacy supports Lua map scripts, modern shader extensions, and high-res command maps.")),
	packKey("lua_module", K::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional ET: Legacy Lua module companion script.")),
	packPoint("misc_gamemodel_etlegacy", kColorMisc, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ET: Legacy animated/LOD prop model.")),
	packKey("model", K::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MD3/MDC model path.")),
	packUses(kQ3ScriptKeys),
};

constexpr PackEntityRow kRtcwRealRtcwMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW adds dynamic weather, survival wave logic, and expanded WWII arsenal support.")),
	packKey("weather", K::Choices, "none", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW weather atmosphere preset.")),
	packChoice("none", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clear")),
	packChoice("rain", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rain")),
	packChoice("snow", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Snow")),
	packPoint("weapon_mp34", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW MP34 submachine gun.")),
	packPoint("weapon_ppsh", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW PPSh-41 submachine gun.")),
	packPoint("weapon_mosin", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW Mosin-Nagant rifle.")),
	packPoint("weapon_m1garand", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW M1 Garand rifle.")),
	packPoint("weapon_bar", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW Browning Automatic Rifle.")),
	packPoint("weapon_mg34", kColorWeapon, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW MG34 light machine gun.")),
	packPoint("ammo_survival_crate", kColorAmmo, kBoxItem, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RealRTCW Survival Mode resupply crate.")),
};

LevelGamePack makeIdTech3Pack(const QString& id, const QString& displayName, const QString& shortName, const QString& variant, int year,
	const QString& developer, const QString& description, const QString& gameKey, const QString& baseDir, const QStringList& expectedPackages,
	const QString& bspTargetFlag, const QString& headerComment, const QString& wall, const QString& floor, const QString& ceiling,
	const QString& playerStart, const QVector<MaterialFlagDescriptor>& surfaceFlags, const QVector<MaterialFlagDescriptor>& contentFlags)
{
	LevelGamePack pack;
	pack.id = id;
	pack.displayName = displayName;
	pack.shortName = shortName;
	pack.engineFamily = GameEngineFamily::IdTech3;
	pack.engineVariant = variant;
	pack.releaseYear = year;
	pack.developer = developer;
	pack.description = description;
	pack.gameKey = gameKey;
	pack.baseGameDirectory = baseDir;
	pack.expectedPackages = expectedPackages;
	pack.mapFormat = LevelMapFormat::Quake3Map;
	pack.defaultDialect = LevelPackMapDialect::Quake3BrushDef;
	pack.supportedDialects = {LevelPackMapDialect::Quake3BrushDef, LevelPackMapDialect::QuakeStandard};
	pack.softBoundsExtent = 65536.0;
	pack.playerHull = {{-15.0, -15.0, -24.0}, {15.0, 15.0, 32.0}, 26.0};
	pack.materials.wall = wall;
	pack.materials.floor = floor;
	pack.materials.ceiling = ceiling;
	pack.materials.caulk = QStringLiteral("common/caulk");
	pack.materials.clip = QStringLiteral("common/clip");
	pack.materials.playerClip = QStringLiteral("common/clip");
	pack.materials.monsterClip = QStringLiteral("common/botclip");
	pack.materials.trigger = QStringLiteral("common/trigger");
	pack.materials.skip = QStringLiteral("common/skip");
	pack.materials.hint = QStringLiteral("common/hint");
	pack.materials.nodraw = QStringLiteral("common/nodraw");
	pack.materials.sky = QStringLiteral("skies/default");
	pack.materials.defaultScale = 0.5;
	pack.compiler.compilerProfileId = QStringLiteral("slopmap3-bsp");
	pack.compiler.bspTargetFlag = bspTargetFlag;
	if (!bspTargetFlag.isEmpty()) {
		pack.compiler.extraArguments = bspTargetFlag.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	}
	pack.compiler.packageFormat = QStringLiteral("pk3");
	pack.compiler.modDirectoryFlag = QStringLiteral("+set fs_game");
	pack.defaultPlayerStartClass = playerStart;
	pack.mapHeaderComment = headerComment;
	pack.filterTags = makePackFilterTags(kIdTech3SmartTags, QStringLiteral("builtin:pack:%1").arg(id));
	pack.surfaceFlags = surfaceFlags;
	pack.contentFlags = contentFlags;
	return pack;
}

} // namespace

void appendIdTech3GamePacks(QVector<LevelGamePack>* games)
{
	if (!games) {
		return;
	}
	const QVector<MaterialFlagDescriptor> q3Surf = q3BaseFlags(LevelFaceFlagWord::Surface);
	const QVector<MaterialFlagDescriptor> q3Cont = q3BaseFlags(LevelFaceFlagWord::Content);
	const QVector<MaterialFlagDescriptor> wolfSurf = q3BaseFlags(LevelFaceFlagWord::Surface, kWolfExtraSurfaceFlags);
	const QVector<MaterialFlagDescriptor> wolfCont = q3BaseFlags(LevelFaceFlagWord::Content, kWolfExtraContentFlags);
	const QVector<MaterialFlagDescriptor> jediSurf = q3BaseFlags(LevelFaceFlagWord::Surface, kJediExtraSurfaceFlags);
	const QVector<MaterialFlagDescriptor> jediCont = q3BaseFlags(LevelFaceFlagWord::Content, kJediExtraContentFlags);

	games->push_back(makeIdTech3Pack(QStringLiteral("quake3"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake III Arena"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake III"), QStringLiteral("idTech 3"), 1999, QStringLiteral("id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake III Arena with brushDef, Bezier patches, shader surface/content flags, and SlopMap3 / q3map2 worldspawn lighting keys."),
		QStringLiteral("quake3"), QStringLiteral("baseq3"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game quake3"),
		QStringLiteral("// Game: Quake 3\n"), QStringLiteral("base_wall/concrete"), QStringLiteral("base_floor/diamond2c"),
		QStringLiteral("base_trim/border11light"), QStringLiteral("info_player_deathmatch"), q3Surf, q3Cont));

	games->push_back(makeIdTech3Pack(QStringLiteral("rtcw"),
		QCoreApplication::translate("SlopStudioGamePacks", "Return to Castle Wolfenstein"),
		QCoreApplication::translate("SlopStudioGamePacks", "RTCW"), QStringLiteral("idTech 3 (RTCW)"), 2001, QStringLiteral("Gray Matter / Nerve"),
		QCoreApplication::translate("SlopStudioGamePacks", "Return to Castle Wolfenstein single-player and multiplayer maps with AI soldiers, destructible objectives, script movers, and Wolfenstein footstep surface flags."),
		QStringLiteral("rtcw"), QStringLiteral("main"), {QStringLiteral("pak0.pk3"), QStringLiteral("sp_pak1.pk3"), QStringLiteral("mp_pak0.pk3")},
		QStringLiteral("-game wolf"), QStringLiteral("// Game: Return to Castle Wolfenstein\n"), QStringLiteral("chateau/wall_c05"),
		QStringLiteral("chateau/floor_c01"), QStringLiteral("chateau/ceil_c01"), QStringLiteral("info_player_start"), wolfSurf, wolfCont));

	games->push_back(makeIdTech3Pack(QStringLiteral("wolfet"),
		QCoreApplication::translate("SlopStudioGamePacks", "Wolfenstein: Enemy Territory"),
		QCoreApplication::translate("SlopStudioGamePacks", "Wolf:ET"), QStringLiteral("idTech 3 (ET)"), 2003, QStringLiteral("Splash Damage"),
		QCoreApplication::translate("SlopStudioGamePacks", "Wolfenstein: Enemy Territory objective maps with engineer constructibles, command map markers, limbo cameras, health/supply cabinets, and escort splines."),
		QStringLiteral("wolfet"), QStringLiteral("etmain"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game et"),
		QStringLiteral("// Game: Wolfenstein Enemy Territory\n"), QStringLiteral("battery/wall_concrete"), QStringLiteral("battery/floor_concrete"),
		QStringLiteral("battery/ceil_concrete"), QStringLiteral("team_CTF_bluespawn"), wolfSurf, wolfCont));

	games->push_back(makeIdTech3Pack(QStringLiteral("jk2"),
		QCoreApplication::translate("SlopStudioGamePacks", "Star Wars Jedi Knight II: Jedi Outcast"),
		QCoreApplication::translate("SlopStudioGamePacks", "Jedi Outcast"), QStringLiteral("idTech 3 (Raven / ICARUS)"), 2002,
		QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Jedi Outcast single-player and multiplayer maps with ICARUS scripting, NPC spawners, fx_runner effects, breakables, and Raven surface/content flags."),
		QStringLiteral("jk2"), QStringLiteral("base"), {QStringLiteral("assets0.pk3"), QStringLiteral("assets1.pk3")}, QStringLiteral("-game jk2"),
		QStringLiteral("// Game: Jedi Outcast\n"), QStringLiteral("imperial/wall_01"), QStringLiteral("imperial/floor_01"),
		QStringLiteral("imperial/ceiling_01"), QStringLiteral("info_player_start"), jediSurf, jediCont));

	games->push_back(makeIdTech3Pack(QStringLiteral("ja"),
		QCoreApplication::translate("SlopStudioGamePacks", "Star Wars Jedi Knight: Jedi Academy"),
		QCoreApplication::translate("SlopStudioGamePacks", "Jedi Academy"), QStringLiteral("idTech 3 (Raven / OpenJK)"), 2003,
		QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Jedi Academy maps extending Jedi Outcast with Siege mode objectives, vehicles, weather zones, Rancors, Wampas, and OpenJK tooling."),
		QStringLiteral("ja"), QStringLiteral("base"), {QStringLiteral("assets0.pk3"), QStringLiteral("assets1.pk3"), QStringLiteral("assets2.pk3")},
		QStringLiteral("-game ja"), QStringLiteral("// Game: Jedi Academy\n"), QStringLiteral("yavin/wall_stone"), QStringLiteral("yavin/floor_stone"),
		QStringLiteral("yavin/ceil_stone"), QStringLiteral("info_player_start"), jediSurf, jediCont));

	games->push_back(makeIdTech3Pack(QStringLiteral("stvef"),
		QCoreApplication::translate("SlopStudioGamePacks", "Star Trek: Voyager – Elite Force"),
		QCoreApplication::translate("SlopStudioGamePacks", "Elite Force"), QStringLiteral("idTech 3 (Raven)"), 2000, QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Star Trek: Voyager – Elite Force campaign and Holomatch maps with Starfleet weapons, forcefields, Borg/Klingon/Hirogen NPCs, and holdables."),
		QStringLiteral("stvef"), QStringLiteral("baseEF"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game ef"),
		QStringLiteral("// Game: Elite Force\n"), QStringLiteral("voyager/wall_01"), QStringLiteral("voyager/floor_01"),
		QStringLiteral("voyager/ceil_01"), QStringLiteral("info_player_start"), jediSurf, jediCont));

	games->push_back(makeIdTech3Pack(QStringLiteral("sof2"),
		QCoreApplication::translate("SlopStudioGamePacks", "Soldier of Fortune II: Double Helix"),
		QCoreApplication::translate("SlopStudioGamePacks", "SoF II"), QStringLiteral("idTech 3 (Raven / Ghoul2)"), 2002,
		QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Soldier of Fortune II maps featuring gametype_player spawns, Infiltration/Demolition objectives, Ghoul2 props, and breakable brushes."),
		QStringLiteral("sof2"), QStringLiteral("base"), {QStringLiteral("therest.pk3"), QStringLiteral("mp.pk3")}, QStringLiteral("-game sof2"),
		QStringLiteral("// Game: Soldier of Fortune 2\n"), QStringLiteral("prague/wall_01"), QStringLiteral("prague/floor_01"),
		QStringLiteral("prague/ceil_01"), QStringLiteral("gametype_player"), jediSurf, jediCont));

	games->push_back(makeIdTech3Pack(QStringLiteral("mohaa"),
		QCoreApplication::translate("SlopStudioGamePacks", "Medal of Honor: Allied Assault"),
		QCoreApplication::translate("SlopStudioGamePacks", "MoHAA"), QStringLiteral("idTech 3 (2015 / UberTools)"), 2002, QStringLiteral("2015, Inc."),
		QCoreApplication::translate("SlopStudioGamePacks", "Medal of Honor: Allied Assault maps with Morpheus script objects, Allied/Axis spawns, 3D skybox origins, spline paths, and TIKI models."),
		QStringLiteral("mohaa"), QStringLiteral("main"), {QStringLiteral("Pak0.pk3")}, QStringLiteral("-game q3"),
		QStringLiteral("// Game: Medal of Honor Allied Assault\n"), QStringLiteral("common/concrete"), QStringLiteral("common/floor"),
		QStringLiteral("common/ceiling"), QStringLiteral("info_player_start"), q3Surf, q3Cont));

	games->push_back(makeIdTech3Pack(QStringLiteral("openarena"),
		QCoreApplication::translate("SlopStudioGamePacks", "OpenArena"),
		QCoreApplication::translate("SlopStudioGamePacks", "OpenArena"), QStringLiteral("idTech 3 (ioquake3)"), 2005,
		QStringLiteral("OpenArena Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Open-source Quake III-compatible arena shooter including Missionpack weapons, runes, Domination, Double Domination, Elimination, and Harvester."),
		QStringLiteral("openarena"), QStringLiteral("baseoa"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game quake3"),
		QStringLiteral("// Game: OpenArena\n"), QStringLiteral("base_wall/metaltech12dark"), QStringLiteral("base_floor/tilefloor7"),
		QStringLiteral("base_trim/border11light"), QStringLiteral("info_player_deathmatch"), q3Surf, q3Cont));

	games->push_back(makeIdTech3Pack(QStringLiteral("xonotic"),
		QCoreApplication::translate("SlopStudioGamePacks", "Xonotic / Nexuiz"),
		QCoreApplication::translate("SlopStudioGamePacks", "Xonotic"), QStringLiteral("DarkPlaces (Q3BSP)"), 2011,
		QStringLiteral("Team Xonotic"),
		QCoreApplication::translate("SlopStudioGamePacks", "Fast-paced open-source arena FPS built on DarkPlaces Q3BSP with Onslaught nodes, Race checkpoints, 4-team CTF, and realtime dynamic lights."),
		QStringLiteral("xonotic"), QStringLiteral("data"), {QStringLiteral("xonotic-maps.pk3")}, QStringLiteral("-game xonotic"),
		QStringLiteral("// Game: Xonotic\n"), QStringLiteral("evil8_base/e8base1"), QStringLiteral("evil8_floor/e8floor1"),
		QStringLiteral("evil8_trim/e8trim1"), QStringLiteral("info_player_deathmatch"), q3Surf, q3Cont));

	games->push_back(makeIdTech3Pack(QStringLiteral("cod1"),
		QCoreApplication::translate("SlopStudioGamePacks", "Call of Duty (2003)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Call of Duty"), QStringLiteral("idTech 3 (IW Engine)"), 2003,
		QStringLiteral("Infinity Ward"),
		QCoreApplication::translate("SlopStudioGamePacks", "Original idTech 3 Call of Duty campaign and multiplayer maps with GSC script_brushmodels, AI cover nodes, directional sunlight, and Search & Destroy / TDM spawns."),
		QStringLiteral("cod1"), QStringLiteral("main"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game q3"),
		QStringLiteral("// Game: Call of Duty\n"), QStringLiteral("common/concrete"), QStringLiteral("common/floor"),
		QStringLiteral("common/ceiling"), QStringLiteral("mp_teamdeathmatch_spawn"), q3Surf, q3Cont));

	games->push_back(makeIdTech3Pack(QStringLiteral("ef2"),
		QCoreApplication::translate("SlopStudioGamePacks", "Star Trek: Elite Force II"),
		QCoreApplication::translate("SlopStudioGamePacks", "Elite Force II"), QStringLiteral("idTech 3 (Ritual UberTools)"), 2003,
		QStringLiteral("Ritual Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Ritual UberTools idTech 3 sequel with TIKI models, Morpheus .scr scripts, Exomorph and Borg actors, and Starfleet weapons."),
		QStringLiteral("ef2"), QStringLiteral("base"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game ef"),
		QStringLiteral("// Game: Elite Force 2\n"), QStringLiteral("common/concrete"), QStringLiteral("common/floor"),
		QStringLiteral("common/ceiling"), QStringLiteral("info_player_start"), jediSurf, jediCont));

	games->push_back(makeIdTech3Pack(QStringLiteral("alice"),
		QCoreApplication::translate("SlopStudioGamePacks", "American McGee's Alice"),
		QCoreApplication::translate("SlopStudioGamePacks", "Alice"), QStringLiteral("idTech 3 (Ritual UberTools)"), 2000,
		QStringLiteral("Rogue Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Dark Wonderland action-adventure on idTech 3 / UberTools with TIKI actors, script_objects, Card Guards, Vorpal Blade, and Wonderland weapons."),
		QStringLiteral("alice"), QStringLiteral("base"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game q3"),
		QStringLiteral("// Game: Alice\n"), QStringLiteral("common/concrete"), QStringLiteral("common/floor"),
		QStringLiteral("common/ceiling"), QStringLiteral("info_player_start"), q3Surf, q3Cont));

	games->push_back(makeIdTech3Pack(QStringLiteral("fakk2"),
		QCoreApplication::translate("SlopStudioGamePacks", "Heavy Metal: F.A.K.K. 2"),
		QStringLiteral("F.A.K.K. 2"), QStringLiteral("idTech 3 (Ritual UberTools)"), 2000,
		QStringLiteral("Ritual Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Ritual's UberTools idTech 3 action-adventure featuring Julie starts, dual-wield weapons, Gith enemies, beams, and TIKI scripted objects."),
		QStringLiteral("fakk2"), QStringLiteral("fakk"), {QStringLiteral("pak0.pk3")}, QStringLiteral("-game q3"),
		QStringLiteral("// Game: Heavy Metal FAKK 2\n"), QStringLiteral("common/concrete"), QStringLiteral("common/floor"),
		QStringLiteral("common/ceiling"), QStringLiteral("info_julie_start"), q3Surf, q3Cont));

	games->push_back(makeIdTech3Pack(QStringLiteral("tremulous"),
		QCoreApplication::translate("SlopStudioGamePacks", "Tremulous / Unvanquished"),
		QCoreApplication::translate("SlopStudioGamePacks", "Tremulous"), QStringLiteral("idTech 3 (ioquake3 / Daemon)"), 2006,
		QStringLiteral("Dark Legion Development"),
		QCoreApplication::translate("SlopStudioGamePacks", "Asymmetric Alien-vs-Human RTS/FPS on idTech 3 with Overmind, Reactor, Egg/Telenode spawns, turrets, stage triggers, and build-point budgets."),
		QStringLiteral("tremulous"), QStringLiteral("base"), {QStringLiteral("data-1.1.0.pk3")}, QStringLiteral("-game tremulous"),
		QStringLiteral("// Game: Tremulous\n"), QStringLiteral("common/concrete"), QStringLiteral("common/floor"),
		QStringLiteral("common/ceiling"), QStringLiteral("pos_player_intermission"), q3Surf, q3Cont));
}

void appendIdTech3ModPacks(QVector<LevelModPack>* mods)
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

	addMod(QStringLiteral("mod-q3-teamarena"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake III: Team Arena"),
		QCoreApplication::translate("SlopStudioGamePacks", "Team Arena"),
		{QStringLiteral("quake3")}, QStringLiteral("missionpack"), 2000, QStringLiteral("id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official expansion adding Overload obelisks, Harvester, One-Flag CTF, team runes, Kamikaze, Invulnerability, Nailgun, Chaingun, and Prox Launcher."),
		{QStringLiteral("pak0.pk3")});

	addMod(QStringLiteral("mod-q3-cpma"),
		QCoreApplication::translate("SlopStudioGamePacks", "Challenge ProMode Arena (CPMA)"),
		QCoreApplication::translate("SlopStudioGamePacks", "CPMA"),
		{QStringLiteral("quake3")}, QStringLiteral("cpma"), 2000, QStringLiteral("ARQon / Promode Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Competitive Quake III mod adding Green Armour (item_armor_jacket), team start points, backpacks, and ProMode gameplay rules."));

	addMod(QStringLiteral("mod-q3-defrag"),
		QCoreApplication::translate("SlopStudioGamePacks", "DeFRaG"),
		QCoreApplication::translate("SlopStudioGamePacks", "DeFRaG"),
		{QStringLiteral("quake3"), QStringLiteral("openarena")}, QStringLiteral("defrag"), 2000, QStringLiteral("DeFRaG Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Trick-jumping and speedrun mod adding start/stop timers, checkpoints, target_init, target_speed, frag filters, and multi-managers."));

	addMod(QStringLiteral("mod-q3-osp"),
		QCoreApplication::translate("SlopStudioGamePacks", "Orange Smoothie Productions (OSP)"),
		QCoreApplication::translate("SlopStudioGamePacks", "OSP"),
		{QStringLiteral("quake3")}, QStringLiteral("osp"), 2000, QStringLiteral("OSP Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Tournament competitive mod adding Clan Arena spawn points and OSP ruleset metadata."));

	addMod(QStringLiteral("mod-q3-threewave"),
		QCoreApplication::translate("SlopStudioGamePacks", "Threewave CTF"),
		QCoreApplication::translate("SlopStudioGamePacks", "Threewave"),
		{QStringLiteral("quake3")}, QStringLiteral("threewave"), 2000, QStringLiteral("Threewave Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Classic Capture the Flag and CaptureStrike mod with portal capture targets and four powerup runes."));

	addMod(QStringLiteral("mod-q3-quakelive"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake Live Entities"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake Live"),
		{QStringLiteral("quake3")}, QStringLiteral("baseq3"), 2010, QStringLiteral("id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake Live extensions including Heavy Machinegun, Green Armour, Race points, Domination points, and Team Arena items."));

	addMod(QStringLiteral("mod-q3-urbanterror"),
		QCoreApplication::translate("SlopStudioGamePacks", "Urban Terror"),
		QCoreApplication::translate("SlopStudioGamePacks", "Urban Terror"),
		{QStringLiteral("quake3")}, QStringLiteral("q3ut4"), 2000, QStringLiteral("FrozenSand"),
		QCoreApplication::translate("SlopStudioGamePacks", "Tactical shooter total conversion adding Bomb & Defuse sites, UT team spawns, breakables, UT doors, and Jump Mode entities."));

	addMod(QStringLiteral("mod-et-etpro"),
		QCoreApplication::translate("SlopStudioGamePacks", "ETPro"),
		QCoreApplication::translate("SlopStudioGamePacks", "ETPro"),
		{QStringLiteral("wolfet")}, QStringLiteral("etpro"), 2003, QStringLiteral("Bani / ETPro Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Competitive Wolfenstein: Enemy Territory mod with external mapscript hooks, func_invisible_user, and target_script_trigger."));

	addMod(QStringLiteral("mod-ja-moviebattles"),
		QCoreApplication::translate("SlopStudioGamePacks", "Movie Battles II"),
		QCoreApplication::translate("SlopStudioGamePacks", "MBII"),
		{QStringLiteral("ja")}, QStringLiteral("MBII"), 2003, QStringLiteral("Movie Battles II Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Total conversion for Jedi Academy with class-based round objectives, hacking triggers, and tactical HUD markers."));

	addMod(QStringLiteral("mod-q3-ra3"),
		QCoreApplication::translate("SlopStudioGamePacks", "Rocket Arena 3"),
		QStringLiteral("RA3"),
		{QStringLiteral("quake3")}, QStringLiteral("arena"), 2000, QStringLiteral("Team Reaction / David Wright"),
		QCoreApplication::translate("SlopStudioGamePacks", "Multi-arena competitive Quake III mod supporting multiple independent arenas per map via arena indexing, info_player_arena, and info_arena_selector."));

	addMod(QStringLiteral("mod-et-legacy"),
		QCoreApplication::translate("SlopStudioGamePacks", "ET: Legacy"),
		QStringLiteral("ET: Legacy"),
		{QStringLiteral("wolfet")}, QStringLiteral("legacy"), 2012, QStringLiteral("ET: Legacy Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Modern open-source Wolfenstein: Enemy Territory engine and mod standard adding Lua mapscript hooks, ETPro compatibility, and extended model props."));

	addMod(QStringLiteral("mod-rtcw-realrtcw"),
		QCoreApplication::translate("SlopStudioGamePacks", "RealRTCW"),
		QStringLiteral("RealRTCW"),
		{QStringLiteral("rtcw")}, QStringLiteral("Main"), 2020, QStringLiteral("WolfETPlayer"),
		QCoreApplication::translate("SlopStudioGamePacks", "Modern Return to Castle Wolfenstein overhaul adding weather presets, Survival Mode crates, and expanded WWII weaponry (MP34, PPSh-41, Mosin, M1 Garand, BAR, MG34)."));
}

bool buildIdTech3GameEntities(const QString& gamePackId, EntityDefinitionCatalogue* out)
{
	if (!out) {
		return false;
	}
	*out = builtinEntityDefinitions(BuiltinEntityGame::Quake3);
	const QString source = QStringLiteral("builtin:pack:%1").arg(gamePackId);

	if (gamePackId == QStringLiteral("quake3")) {
		applyPackEntityRows(out, kQ3ExtraEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("rtcw")) {
		applyPackEntityRows(out, kRtcwEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("wolfet")) {
		applyPackEntityRows(out, kWolfEtEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("jk2")) {
		applyPackEntityRows(out, kJk2Entities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("ja")) {
		applyPackEntityRows(out, kJaExtraEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("stvef")) {
		applyPackEntityRows(out, kStvefEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("sof2")) {
		applyPackEntityRows(out, kSof2Entities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("mohaa")) {
		applyPackEntityRows(out, kMohaaEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("openarena")) {
		applyPackEntityRows(out, kOpenArenaEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("xonotic")) {
		applyPackEntityRows(out, kXonoticEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("cod1")) {
		applyPackEntityRows(out, kCod1Entities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("ef2")) {
		applyPackEntityRows(out, kEf2Entities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("alice")) {
		applyPackEntityRows(out, kAliceEntities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("fakk2")) {
		applyPackEntityRows(out, kFakk2Entities, source);
		return true;
	}
	if (gamePackId == QStringLiteral("tremulous")) {
		applyPackEntityRows(out, kTremulousEntities, source);
		return true;
	}
	return false;
}

bool applyIdTech3ModEntities(const QString& modPackId, EntityDefinitionCatalogue* into)
{
	if (!into) {
		return false;
	}
	const QString source = QStringLiteral("builtin:mod:%1").arg(modPackId);

	if (modPackId == QStringLiteral("mod-q3-teamarena")) {
		applyPackEntityRows(into, kQ3TeamArenaMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q3-cpma")) {
		applyPackEntityRows(into, kQ3CpmaMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q3-defrag")) {
		applyPackEntityRows(into, kQ3DefragMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q3-osp")) {
		applyPackEntityRows(into, kQ3OspMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q3-threewave")) {
		applyPackEntityRows(into, kQ3ThreewaveMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q3-quakelive")) {
		applyPackEntityRows(into, kQ3QuakeLiveMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q3-urbanterror")) {
		applyPackEntityRows(into, kQ3UrbanTerrorMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q3-ra3")) {
		applyPackEntityRows(into, kQ3Ra3Mod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-et-etpro")) {
		applyPackEntityRows(into, kEtProMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-et-legacy")) {
		applyPackEntityRows(into, kEtLegacyMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-rtcw-realrtcw")) {
		applyPackEntityRows(into, kRtcwRealRtcwMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-ja-moviebattles")) {
		applyPackEntityRows(into, kJaMovieBattlesMod, source);
		return true;
	}
	return false;
}

} // namespace slopstudio::detail
