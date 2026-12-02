// Built-in idTech 2 game packs and mod packs: Quake, Hexen II, Half-Life
// (GoldSrc), Quake II, Heretic II, SiN, Kingpin, Daikatana, Soldier of
// Fortune, plus major expansions and mods (Scourge of Armagon, Dissolution of
// Eternity, Arcane Dimensions, Copper, Alkaline, Quoth, ThreeWave CTF, Team
// Fortress, Dimension of the Past/Machine, Counter-Strike 1.6, Team Fortress
// Classic, Day of Defeat, Opposing Force, Sven Co-op, The Reckoning, Ground
// Zero, Quake II CTF, Quake II 2023 Re-release / Call of the Machine, Action
// Quake 2, and Zaero).
//
// Quake and Quake II stock catalogues come directly from
// core/entity_builtin_catalogue.h; additional game and mod classes contain
// public engine/game interface facts only, with original SlopStudio wording.

#include "core/level_game_packs_p.h"

#include "core/entity_builtin_catalogue.h"
#include "core/level_document.h"
#include "core/level_face_flags.h"

#include <QCoreApplication>

#include <span>

namespace slopstudio::detail {

namespace {

using KType = EntityKeyType;

// ---------------------------------------------------------------------------
// Shared key bundles
// ---------------------------------------------------------------------------

constexpr PackEntityRow kCommonTarget[] = {
	packKey("targetname", KType::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Name used by other entities to trigger this entity.")),
	packKey("target", KType::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target entity fired when this entity activates.")),
	packKey("angle", KType::Angle, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yaw angle in degrees; -1 is up and -2 is down.")),
};

constexpr PackEntityRow kMonsterBase[] = {
	packUses(kCommonTarget),
	packKey("deathtarget", KType::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Entity triggered when this monster dies.")),
	packFlag(0, "AMBUSH", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waits silently until it sees the player.")),
};

constexpr PackEntityRow kItemBase[] = {
	packUses(kCommonTarget),
	packKey("delay", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds before firing target after pickup.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Message shown when picked up.")),
};

constexpr PackEntityRow kTriggerBase[] = {
	packUses(kCommonTarget),
	packKey("wait", KType::Real, "0.2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds before the trigger can fire again; -1 fires once.")),
	packKey("delay", KType::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds to wait before firing targets.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Text displayed when triggered.")),
};

constexpr PackEntityRow kMoverBase[] = {
	packUses(kCommonTarget),
	packKey("speed", KType::Real, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Movement speed in units per second.")),
	packKey("wait", KType::Real, "3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds before returning; -1 stays.")),
	packKey("lip", KType::Real, "8", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Units left protruding when moved.")),
	packKey("dmg", KType::Integer, "2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage dealt when blocked.")),
};

constexpr PackBox kPlayerBox {{-16.0f, -16.0f, -24.0f}, {16.0f, 16.0f, 32.0f}};
constexpr PackBox kSmallBox {{-8.0f, -8.0f, -8.0f}, {8.0f, 8.0f, 8.0f}};
constexpr PackBox kItemBox {{-16.0f, -16.0f, -16.0f}, {16.0f, 16.0f, 16.0f}};
constexpr PackBox kMonsterBox {{-16.0f, -16.0f, -24.0f}, {16.0f, 16.0f, 40.0f}};
constexpr PackBox kLargeMonsterBox {{-32.0f, -32.0f, -24.0f}, {32.0f, 32.0f, 64.0f}};
constexpr PackBox kHlPlayerBox {{-16.0f, -16.0f, -36.0f}, {16.0f, 16.0f, 36.0f}};

// ---------------------------------------------------------------------------
// Smart Filter Tags per idTech 2 game family
// ---------------------------------------------------------------------------

constexpr PackTagSpec kQuakeTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers"), LevelFilterTagMatch::ClassName, "trigger_*", "trigger"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Detail"), LevelFilterTagMatch::ClassName, "func_detail*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Illusionary"), LevelFilterTagMatch::ClassName, "func_illusionary,func_detail_illusionary", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clip"), LevelFilterTagMatch::Texture, "clip", "clip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skip"), LevelFilterTagMatch::Texture, "skip,hintskip", "skip"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hint"), LevelFilterTagMatch::Texture, "hint", "hint"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sky"), LevelFilterTagMatch::Texture, "sky*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Liquids"), LevelFilterTagMatch::Texture, "\\**", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fence / Alpha"), LevelFilterTagMatch::Texture, "{*", ""},
};

constexpr PackTagSpec kHalfLifeTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers"), LevelFilterTagMatch::ClassName, "trigger_*", "AAATRIGGER"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clip"), LevelFilterTagMatch::Texture, "clip", "CLIP"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sky"), LevelFilterTagMatch::Texture, "sky", "SKY"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hint"), LevelFilterTagMatch::Texture, "hint", "HINT"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skip"), LevelFilterTagMatch::Texture, "skip", "SKIP"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Origin"), LevelFilterTagMatch::Texture, "origin", "ORIGIN"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Null"), LevelFilterTagMatch::Texture, "null,bevel", "NULL"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Liquids"), LevelFilterTagMatch::Texture, "!*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transparent / Fence"), LevelFilterTagMatch::Texture, "{*", ""},
};

constexpr PackTagSpec kQuake2Tags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers"), LevelFilterTagMatch::ClassName, "trigger_*", "e1u1/trigger"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Area Portals"), LevelFilterTagMatch::ClassName, "func_areaportal", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Detail"), LevelFilterTagMatch::ContentFlag, "detail", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player Clip"), LevelFilterTagMatch::ContentFlag, "playerclip", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monster Clip"), LevelFilterTagMatch::ContentFlag, "monsterclip", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Liquids"), LevelFilterTagMatch::ContentFlag, "water,slime,lava", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Window"), LevelFilterTagMatch::ContentFlag, "window", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sky"), LevelFilterTagMatch::SurfaceFlag, "sky", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Translucent"), LevelFilterTagMatch::SurfaceFlag, "trans33,trans66", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hint"), LevelFilterTagMatch::SurfaceFlag, "hint", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skip"), LevelFilterTagMatch::SurfaceFlag, "skip", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nodraw"), LevelFilterTagMatch::SurfaceFlag, "nodraw", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Emissive Light"), LevelFilterTagMatch::SurfaceFlag, "light", ""},
};

// ---------------------------------------------------------------------------
// Hexen II Entity Catalogue
// ---------------------------------------------------------------------------

constexpr PackEntityRow kHexen2Entities[] = {
	packBrush("worldspawn", {0.0f, 0.0f, 0.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "World geometry and map-wide Hexen II settings.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Level title shown at load.")),
	packKey("worldtype", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hub theme controlling architectural ambience.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medieval (Blackmarsh)")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mesoamerican (Mazaera)")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Egyptian (Thysis)")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Roman (Septimus)")),
	packChoice("4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tibet (Portal of Praevus)")),
	packKey("cdtrack", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CD/MIDI music track number.")),
	packKey("midi", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MIDI music track name.")),
	packKey("wad", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WAD texture files.")),
	packPoint("info_player_start", {0.0f, 1.0f, 0.0f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player start point.")),
	packUses(kCommonTarget),
	packPoint("info_player_coop", {0.0f, 0.8f, 0.2f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player spawn point.")),
	packUses(kCommonTarget),
	packPoint("info_player_deathmatch", {1.0f, 0.0f, 1.0f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch player spawn point.")),
	packUses(kCommonTarget),
	packPoint("info_teleport_destination", {0.5f, 0.5f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination for trigger_teleport.")),
	packUses(kCommonTarget),
	packPoint("light", {0.0f, 1.0f, 0.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static or switchable point light.")),
	packKey("light", KType::Real, "200", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light brightness.")),
	packKey("style", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light animation pattern.")),
	packUses(kCommonTarget),
	packPoint("light_torch_small_walltorch", {1.0f, 0.6f, 0.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flaming wall torch.")),
	packKey("light", KType::Real, "200", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Torch brightness.")),
	packPoint("sound_ambient", {0.3f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient environmental sound emitter.")),
	packKey("soundtype", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen II ambient sound index.")),
	packPoint("weather_rain", {0.3f, 0.6f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Generates falling rain particles.")),
	packPoint("weather_snow", {0.8f, 0.9f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Generates falling snow particles.")),
	// Monsters
	packPoint("monster_archer", {1.0f, 0.0f, 0.0f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skeleton archer firing green and red arrows.")),
	packUses(kMonsterBase),
	packPoint("monster_archer_lord", {1.0f, 0.2f, 0.0f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured Archer Lord firing explosive arrows.")),
	packUses(kMonsterBase),
	packPoint("monster_golem_stone", {0.8f, 0.3f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy stone golem.")),
	packUses(kMonsterBase),
	packPoint("monster_golem_iron", {0.8f, 0.3f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured iron golem.")),
	packUses(kMonsterBase),
	packPoint("monster_golem_bronze", {0.8f, 0.4f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser-firing bronze golem.")),
	packUses(kMonsterBase),
	packPoint("monster_golem_crystal", {0.6f, 0.8f, 1.0f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reflective crystal golem.")),
	packUses(kMonsterBase),
	packPoint("monster_imp_fire", {1.0f, 0.3f, 0.0f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying fire-spitting imp.")),
	packUses(kMonsterBase),
	packPoint("monster_imp_ice", {0.4f, 0.8f, 1.0f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying ice-shard imp.")),
	packUses(kMonsterBase),
	packPoint("monster_mummy", {0.9f, 0.7f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Egyptian undead mummy.")),
	packUses(kMonsterBase),
	packPoint("monster_scorpion_black", {0.8f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast black giant scorpion.")),
	packUses(kMonsterBase),
	packPoint("monster_skull_wizard", {0.8f, 0.2f, 0.9f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleporting hooded skull wizard.")),
	packUses(kMonsterBase),
	packPoint("monster_spider_red_large", {1.0f, 0.1f, 0.1f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large venomous red spider.")),
	packUses(kMonsterBase),
	packPoint("monster_werejaguar", {0.9f, 0.6f, 0.1f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Leaping Mesoamerican werejaguar.")),
	packUses(kMonsterBase),
	packPoint("monster_hydra", {0.2f, 0.7f, 0.5f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Aquatic multi-headed hydra.")),
	packUses(kMonsterBase),
	packPoint("monster_medusa", {0.4f, 0.9f, 0.4f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Petrifying gorgon monster.")),
	packUses(kMonsterBase),
	packPoint("monster_eidolon", {1.0f, 0.0f, 0.4f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Eldest Serpent Rider final boss.")),
	packUses(kMonsterBase),
	// Weapons, Mana, Artifacts & Puzzles
	packPoint("wp_weapon2", {0.0f, 0.5f, 0.8f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Class-specific second weapon pickup.")),
	packUses(kItemBase),
	packPoint("wp_weapon3", {0.0f, 0.5f, 0.8f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Class-specific third weapon pickup.")),
	packUses(kItemBase),
	packPoint("wp_weapon4_head", {0.2f, 0.6f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Head piece of the class ultimate weapon.")),
	packUses(kItemBase),
	packPoint("wp_weapon4_staff", {0.2f, 0.6f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Staff piece of the class ultimate weapon.")),
	packUses(kItemBase),
	packPoint("item_mana_blue", {0.2f, 0.4f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue mana crystal.")),
	packUses(kItemBase),
	packPoint("item_mana_green", {0.2f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Green mana crystal.")),
	packUses(kItemBase),
	packPoint("item_mana_both", {0.6f, 0.4f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Combined mana crystal.")),
	packUses(kItemBase),
	packPoint("item_health", {0.3f, 0.6f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crystal vial restoring health.")),
	packUses(kItemBase),
	packPoint("art_HealthBoost", {0.3f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quartz Flask inventory artifact.")),
	packPoint("art_tomeofpower", {0.7f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tome of Power weapon-empowering artifact.")),
	packPoint("art_invincibility", {1.0f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Icon of the Defender invincibility artifact.")),
	packPoint("art_fly", {0.5f, 0.9f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wings of Wrath flight artifact.")),
	packPoint("puzzle_piece", {1.0f, 0.8f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hub progression puzzle item.")),
	packKey("puzzle_id", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Puzzle item identifier matching a trigger_puzzle.")),
	packPoint("rider_path", {0.5f, 0.3f, 0.8f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Path waypoint for the Four Horsemen bosses.")),
	packUses(kCommonTarget),
	// Brush entities
	packBrush("func_door", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sliding brush door.")),
	packUses(kMoverBase),
	packBrush("func_door_rotating", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hinged rotating brush door.")),
	packUses(kMoverBase),
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible brush geometry (stone, wood, glass, ice).")),
	packUses(kCommonTarget),
	packKey("health", KType::Integer, "50", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to shatter the brush.")),
	packBrush("brush_pushable", {0.6f, 0.6f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pushable block for Hexen II puzzles.")),
	packKey("mass", KType::Real, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mass controlling push speed.")),
	packBrush("func_plat", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vertical elevator platform.")),
	packUses(kMoverBase),
	packBrush("func_rotating", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Continuously rotating brush.")),
	packUses(kMoverBase),
	packBrush("func_train", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Path-following moving brush.")),
	packUses(kMoverBase),
	packBrush("func_detail", {0.4f, 0.6f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SlopMap2 detail geometry excluded from VIS splits.")),
	packBrush("func_group", {0.5f, 0.5f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Editor grouping brush entity.")),
	packBrush("trigger_once", {0.5f, 0.5f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires once when touched.")),
	packUses(kTriggerBase),
	packBrush("trigger_multiple", {0.5f, 0.5f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires repeatedly when touched.")),
	packUses(kTriggerBase),
	packBrush("trigger_teleport", {0.5f, 0.5f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports touching actors.")),
	packUses(kCommonTarget),
	packBrush("trigger_changelevel", {0.5f, 0.5f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transitions to another map in the hub.")),
	packKey("map", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target map name.")),
	packBrush("trigger_hurt", {0.9f, 0.2f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damages actors inside the volume.")),
	packKey("dmg", KType::Integer, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage per tick.")),
};

// ---------------------------------------------------------------------------
// Half-Life (GoldSrc) Entity Catalogue
// ---------------------------------------------------------------------------

constexpr PackEntityRow kHalfLifeEntities[] = {
	packBrush("worldspawn", {0.0f, 0.0f, 0.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "World geometry and Half-Life map settings.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map title.")),
	packKey("skyname", KType::String, "desert", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox texture prefix.")),
	packKey("wad", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Semicolon-separated WAD3 texture files.")),
	packKey("MaxRange", KType::Integer, "4096", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maximum viewable draw distance.")),
	packKey("chaptertitle", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "titles.txt chapter title displayed on load.")),
	packKey("defaultteam", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default team setting.")),
	packPoint("info_player_start", {0.0f, 1.0f, 0.0f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player start point.")),
	packUses(kCommonTarget),
	packPoint("info_player_deathmatch", {1.0f, 0.0f, 1.0f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer deathmatch start point.")),
	packUses(kCommonTarget),
	packPoint("info_landmark", {0.2f, 0.8f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shared coordinate anchor linking adjacent maps during level transitions.")),
	packUses(kCommonTarget),
	packPoint("info_target", {0.5f, 0.5f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Named reference point for lasers, beams, cameras, and scripted sequences.")),
	packUses(kCommonTarget),
	packPoint("info_node", {0.9f, 0.9f, 0.2f}, {{-12.0f, -12.0f, 0.0f}, {12.0f, 12.0f, 24.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ground AI navigation node.")),
	packPoint("info_node_air", {0.6f, 0.9f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying AI navigation node.")),
	packPoint("info_teleport_destination", {0.8f, 0.3f, 0.9f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arrival spot for trigger_teleport.")),
	packUses(kCommonTarget),
	// Lights & Environment
	packPoint("light", {1.0f, 1.0f, 0.4f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Point light source.")),
	packKey("_light", KType::Color, "255 255 128 200", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RGB colour and brightness (R G B intensity).")),
	packKey("style", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light animation style.")),
	packUses(kCommonTarget),
	packPoint("light_spot", {1.0f, 0.9f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional cone spotlight.")),
	packKey("_light", KType::Color, "255 255 128 200", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "RGB colour and brightness.")),
	packKey("pitch", KType::Real, "-90", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Downward pitch angle in degrees.")),
	packKey("_cone", KType::Integer, "30", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inner bright cone angle.")),
	packKey("_cone2", KType::Integer, "45", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Outer falloff cone angle.")),
	packUses(kCommonTarget),
	packPoint("light_environment", {1.0f, 0.95f, 0.6f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global sunlight cast from SKY brushes.")),
	packKey("_light", KType::Color, "255 255 220 200", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sun RGB colour and intensity.")),
	packKey("pitch", KType::Real, "-45", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sun elevation angle.")),
	packKey("angle", KType::Angle, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sun azimuth angle.")),
	packPoint("ambient_generic", {0.2f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays a WAV sound at its origin or globally.")),
	packKey("message", KType::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Path to WAV file under sound/.")),
	packKey("health", KType::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Volume from 1 to 10.")),
	packUses(kCommonTarget),
	packPoint("env_beam", {0.3f, 0.7f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Electric energy beam between two entities.")),
	packUses(kCommonTarget),
	packPoint("env_explosion", {1.0f, 0.4f, 0.1f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggered blast effect.")),
	packKey("iMagnitude", KType::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Explosion radius and damage.")),
	packUses(kCommonTarget),
	packPoint("env_fade", {0.6f, 0.6f, 0.8f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fades the player screen to or from a colour.")),
	packUses(kCommonTarget),
	packPoint("env_glow", {1.0f, 0.8f, 0.4f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sprite glow effect.")),
	packKey("model", KType::Model, "sprites/glow01.spr", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sprite path.")),
	packPoint("env_laser", {1.0f, 0.2f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Continuous laser beam towards a target.")),
	packKey("LaserTarget", KType::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target entity the beam fires at.")),
	packUses(kCommonTarget),
	packPoint("env_shake", {0.8f, 0.6f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggered screen-shake earthquake.")),
	packUses(kCommonTarget),
	packPoint("env_sound", {0.3f, 0.8f, 0.7f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets DSP reverb room type within radius.")),
	packKey("roomtype", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "GoldSrc DSP room preset index.")),
	packKey("radius", KType::Integer, "128", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Effect radius.")),
	packPoint("env_spark", {1.0f, 0.9f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Periodic electrical sparks.")),
	packUses(kCommonTarget),
	packPoint("env_sprite", {0.6f, 0.9f, 0.6f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Placed animated or static sprite.")),
	packKey("model", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sprite file path.")),
	packPoint("multi_manager", {0.9f, 0.6f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires multiple named targets at per-key time offsets.")),
	packKey("targetname", KType::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Name triggering this multi_manager.")),
	packPoint("multisource", {0.9f, 0.5f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Acts as a master lock requiring all linked triggers before unlocking.")),
	packUses(kCommonTarget),
	packPoint("path_corner", {0.5f, 0.3f, 0.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waypoint for func_train and monsters.")),
	packUses(kCommonTarget),
	packPoint("path_track", {0.5f, 0.4f, 0.1f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Track waypoint for controllable func_tracktrain.")),
	packUses(kCommonTarget),
	packPoint("scripted_sequence", {0.8f, 0.4f, 0.9f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directs an NPC to move here and play an animation.")),
	packKey("m_iszEntity", KType::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target monster name or class.")),
	packKey("m_iszPlay", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animation sequence name.")),
	packUses(kCommonTarget),
	packPoint("game_text", {0.7f, 0.7f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Displays formatted HUD text when triggered.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HUD message text.")),
	packUses(kCommonTarget),
	// Monsters & NPCs
	packPoint("monster_scientist", {0.3f, 0.8f, 0.6f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Black Mesa scientist NPC.")),
	packUses(kMonsterBase),
	packPoint("monster_barney", {0.3f, 0.6f, 0.9f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Black Mesa security guard ally.")),
	packUses(kMonsterBase),
	packPoint("monster_headcrab", {0.9f, 0.3f, 0.2f}, {{-12.0f, -12.0f, 0.0f}, {12.0f, 12.0f, 24.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Leaping Xen headcrab.")),
	packUses(kMonsterBase),
	packPoint("monster_zombie", {0.9f, 0.2f, 0.2f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Headcrab-infested scientist.")),
	packUses(kMonsterBase),
	packPoint("monster_houndeye", {0.9f, 0.6f, 0.2f}, {{-16.0f, -16.0f, 0.0f}, {16.0f, 16.0f, 36.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pack-hunting sonic-blast creature.")),
	packUses(kMonsterBase),
	packPoint("monster_bullchicken", {0.9f, 0.4f, 0.2f}, {{-24.0f, -24.0f, 0.0f}, {24.0f, 24.0f, 36.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Acid-spitting Bullsquid.")),
	packUses(kMonsterBase),
	packPoint("monster_alien_slave", {0.7f, 0.4f, 0.2f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightning-casting Vortigaunt.")),
	packUses(kMonsterBase),
	packPoint("monster_human_grunt", {0.8f, 0.2f, 0.2f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HECU combat marine.")),
	packUses(kMonsterBase),
	packPoint("monster_human_assassin", {0.7f, 0.1f, 0.4f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Acrobatic Black Ops assassin.")),
	packUses(kMonsterBase),
	packPoint("monster_alien_grunt", {0.9f, 0.2f, 0.1f}, {{-32.0f, -32.0f, 0.0f}, {32.0f, 32.0f, 64.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured Xen Alien Grunt with Hivehand.")),
	packUses(kMonsterBase),
	packPoint("monster_gargantua", {1.0f, 0.1f, 0.1f}, {{-32.0f, -32.0f, 0.0f}, {32.0f, 32.0f, 128.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Giant flame-shooting boss beast.")),
	packUses(kMonsterBase),
	packPoint("monster_apache", {0.8f, 0.3f, 0.3f}, {{-64.0f, -64.0f, -32.0f}, {64.0f, 64.0f, 32.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Attack helicopter.")),
	packUses(kMonsterBase),
	packPoint("monster_turret", {0.7f, 0.4f, 0.4f}, {{-16.0f, -16.0f, -32.0f}, {16.0f, 16.0f, 0.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Automated ceiling sentry turret.")),
	packUses(kMonsterBase),
	// Items & Weapons
	packPoint("item_suit", {1.0f, 0.6f, 0.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HEV Mark IV hazardous environment suit.")),
	packPoint("item_healthkit", {0.3f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First aid medkit.")),
	packPoint("item_battery", {0.2f, 0.9f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HEV suit battery (+15 charge).")),
	packPoint("item_longjump", {1.0f, 0.8f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "HEV Long Jump Module.")),
	packPoint("weapon_crowbar", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crowbar melee weapon.")),
	packPoint("weapon_9mmhandgun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "9mm pistol.")),
	packPoint("weapon_357", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", ".357 Magnum revolver.")),
	packPoint("weapon_9mmAR", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MP5 submachine gun with grenade launcher.")),
	packPoint("weapon_shotgun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SPAS-12 shotgun.")),
	packPoint("weapon_crossbow", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scoped tranquilizer/explosive crossbow.")),
	packPoint("weapon_rpg", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser-guided rocket launcher.")),
	packPoint("weapon_gauss", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tau Cannon particle accelerator.")),
	packPoint("weapon_egon", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gluon Gun energy beam.")),
	packPoint("weapon_handgrenade", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fragmentation hand grenades.")),
	packPoint("weapon_tripmine", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser tripmines.")),
	packPoint("weapon_satchel", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Remote-detonated satchel charges.")),
	// Brush entities
	packBrush("func_wall", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Solid detail or render-mode brush.")),
	packUses(kCommonTarget),
	packKey("rendermode", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "0 normal, 1 color, 2 texture, 4 solid alpha-test, 5 additive.")),
	packKey("renderamt", KType::Integer, "255", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opacity from 0 to 255.")),
	packBrush("func_wall_toggle", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall toggled solid/invisible when triggered.")),
	packUses(kCommonTarget),
	packBrush("func_illusionary", {0.3f, 0.6f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Non-solid brush geometry.")),
	packUses(kCommonTarget),
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible glass, wood, metal, or rock brush.")),
	packKey("health", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to break.")),
	packKey("material", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "0 glass, 1 wood, 2 metal, 3 flesh, 4 cinderblock, 5 ceiling tile, 6 computer, 7 unbreakable glass, 8 rock.")),
	packUses(kCommonTarget),
	packBrush("func_button", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Interactive brush switch.")),
	packUses(kMoverBase),
	packBrush("func_door", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sliding brush door.")),
	packUses(kMoverBase),
	packBrush("func_door_rotating", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swinging door rotating around an ORIGIN brush.")),
	packUses(kMoverBase),
	packBrush("func_ladder", {0.7f, 0.7f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invisible climbable ladder volume.")),
	packBrush("func_plat", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vertical elevator platform.")),
	packUses(kMoverBase),
	packBrush("func_pushable", {0.6f, 0.6f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pushable and optionally breakable crate.")),
	packUses(kCommonTarget),
	packBrush("func_rotating", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spinning brush around an ORIGIN brush.")),
	packUses(kMoverBase),
	packBrush("func_train", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Moving platform following path_corner waypoints.")),
	packUses(kMoverBase),
	packBrush("func_tracktrain", {0.0f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player-drivable tram following path_track waypoints.")),
	packUses(kMoverBase),
	packBrush("func_water", {0.2f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Movable liquid volume.")),
	packUses(kMoverBase),
	packBrush("func_healthcharger", {0.2f, 0.8f, 0.6f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall-mounted medical dispenser.")),
	packBrush("func_recharge", {0.9f, 0.7f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall-mounted HEV suit charger.")),
	packBrush("func_detail", {0.4f, 0.6f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Compiler detail brush excluded from VIS.")),
	packBrush("trigger_once", {0.6f, 0.4f, 0.1f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires targets once when touched.")),
	packUses(kTriggerBase),
	packBrush("trigger_multiple", {0.6f, 0.4f, 0.1f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires targets repeatedly when touched.")),
	packUses(kTriggerBase),
	packBrush("trigger_auto", {0.7f, 0.5f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Point/brush trigger firing automatically at map load.")),
	packUses(kTriggerBase),
	packBrush("trigger_relay", {0.7f, 0.5f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Relays a trigger state (on/off/toggle) to its target.")),
	packUses(kTriggerBase),
	packBrush("trigger_hurt", {0.9f, 0.2f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damages touching entities.")),
	packKey("dmg", KType::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage per half-second.")),
	packBrush("trigger_push", {0.4f, 0.6f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pushes actors in a direction.")),
	packUses(kMoverBase),
	packBrush("trigger_teleport", {0.7f, 0.3f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports touching actors to target.")),
	packUses(kCommonTarget),
	packBrush("trigger_changelevel", {0.4f, 0.8f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Loads the next map relative to a shared info_landmark.")),
	packKey("map", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination map name.")),
	packKey("landmark", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Matching info_landmark name.")),
	packBrush("trigger_transition", {0.4f, 0.8f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Defines which entities carry over across a changelevel.")),
	packKey("targetname", KType::TargetSource, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Must match the info_landmark name.")),
	packBrush("trigger_camera", {0.6f, 0.6f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Takes over the player view for a scripted camera shot.")),
	packUses(kCommonTarget),
};

// ---------------------------------------------------------------------------
// Quake II-Engine Derivative Games (Heretic II, SiN, Kingpin, Daikatana, SoF)
// ---------------------------------------------------------------------------

constexpr PackEntityRow kHeretic2ExtraEntities[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heretic II adds shrine ambience, skinset, and skybox keys.")),
	packKey("skinnum", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional world skin index.")),
	packKey("offensive_weapons", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starting offensive weapon bitmask for co-op/DM.")),
	packPoint("monster_plague_elf", {1.0f, 0.1f, 0.1f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plague-infected elf warrior.")),
	packUses(kMonsterBase),
	packPoint("monster_spreader", {0.8f, 0.9f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plague-spewing heavy brute.")),
	packUses(kMonsterBase),
	packPoint("monster_gorgon", {0.4f, 0.9f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast reptilian pack predator.")),
	packUses(kMonsterBase),
	packPoint("monster_harpy", {0.9f, 0.4f, 0.6f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying shrieking harpy.")),
	packUses(kMonsterBase),
	packPoint("monster_assassin", {0.7f, 0.2f, 0.8f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dagger-throwing teleporting assassin.")),
	packUses(kMonsterBase),
	packPoint("monster_tcheckrik_male", {0.9f, 0.5f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Insectoid warrior of the Hive.")),
	packUses(kMonsterBase),
	packPoint("monster_ssithra", {0.2f, 0.8f, 0.6f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Amphibious spear-throwing lizardman.")),
	packUses(kMonsterBase),
	packPoint("monster_seraph_guard", {0.9f, 0.8f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Golden guardian of Celestial Watch.")),
	packUses(kMonsterBase),
	packPoint("monster_seraph_overlord", {1.0f, 0.7f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy armoured Seraph Overlord.")),
	packUses(kMonsterBase),
	packPoint("monster_morcalavin", {1.0f, 0.1f, 0.5f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High priest Morcalavin final boss.")),
	packUses(kMonsterBase),
	packPoint("item_weapon_hellstaff", {0.9f, 0.6f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hellstaff laser weapon.")),
	packUses(kItemBase),
	packPoint("item_weapon_redrain_bow", {0.9f, 0.3f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red-Rain Bow.")),
	packUses(kItemBase),
	packPoint("item_weapon_phoenixbow", {1.0f, 0.5f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Phoenix Bow.")),
	packUses(kItemBase),
	packPoint("item_weapon_firewall", {1.0f, 0.4f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Firewall offensive spell.")),
	packUses(kItemBase),
	packPoint("item_weapon_maceballs", {0.8f, 0.8f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Iron Ripper bouncing spheres.")),
	packUses(kItemBase),
	packPoint("item_mana_offensive_half", {0.3f, 0.9f, 0.4f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Offensive mana pickup.")),
	packPoint("item_mana_defensive_half", {0.3f, 0.5f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Defensive mana pickup.")),
	packPoint("item_defense_powerup", {0.7f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tome of Power.")),
	packPoint("item_defense_ringofrepulsion", {0.4f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ring of Repulsion.")),
	packPoint("item_defense_teleport", {0.5f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaos Device short-range teleport spell.")),
	packPoint("shrine_heal", {0.3f, 0.9f, 0.6f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Healing shrine pedestal.")),
	packKey("count", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Number of uses before the shrine depletes.")),
	packPoint("shrine_mana", {0.3f, 0.6f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mana replenishment shrine.")),
	packPoint("env_fire", {1.0f, 0.5f, 0.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animated flame particle emitter.")),
	packKey("scale", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flame sprite scale multiplier.")),
	packFlag(0, "LIGHT", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Emits dynamic warm firelight.")),
	packPoint("env_smoke", {0.6f, 0.6f, 0.6f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rising smoke particle emitter.")),
	packKey("scale", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoke puff scale multiplier.")),
	packKey("speed", KType::Real, "20", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upward drift speed.")),
	packPoint("sound_ambient_silverspring", {0.3f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Silverspring ambient sound emitter.")),
	packKey("attenuation", KType::Choices, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Distance falloff curve.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "None (global)")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Normal")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Idle")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static")),
	packBrush("func_rope", {0.8f, 0.7f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Climbable swinging rope entity.")),
	packKey("length", KType::Integer, "128", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rope drop length in units.")),
	packBrush("trigger_goto_buoy", {0.7f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directs monsters toward an info_buoy navigation point.")),
	packUses(kTriggerBase),
	packPoint("info_buoy", {0.9f, 0.8f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heretic II AI pathfinding buoy node.")),
	packUses(kCommonTarget),
};

constexpr PackEntityRow kSinExtraEntities[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SiN adds script file hooks, soundtrack, and rain/weather keys.")),
	packKey("script", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Companion SiN .scr script file executed on map load.")),
	packKey("music", KType::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Background music track.")),
	packPoint("monster_grunt", {1.0f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SinTEK infantry trooper.")),
	packUses(kMonsterBase),
	packPoint("monster_merc", {1.0f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SinTEK mercenary soldier.")),
	packUses(kMonsterBase),
	packPoint("monster_femmerc", {1.0f, 0.3f, 0.5f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Agile female SinTEK mercenary.")),
	packUses(kMonsterBase),
	packPoint("monster_mutant", {0.5f, 0.9f, 0.3f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "U4-mutated heavy creature.")),
	packUses(kMonsterBase),
	packPoint("monster_gunner", {0.9f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy chaingun soldier.")),
	packUses(kMonsterBase),
	packPoint("monster_chopper", {0.8f, 0.3f, 0.3f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SinTEK attack helicopter boss.")),
	packUses(kMonsterBase),
	packPoint("weapon_magnum", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High-calibre Magnum pistol.")),
	packUses(kItemBase),
	packPoint("weapon_assault", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assault rifle.")),
	packUses(kItemBase),
	packPoint("weapon_sniper", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scoped sniper rifle.")),
	packUses(kItemBase),
	packPoint("weapon_heligun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy rotary chain gun.")),
	packUses(kItemBase),
	packPoint("weapon_rocketlauncher", {0.9f, 0.6f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SiN multi-shot rocket launcher.")),
	packUses(kItemBase),
	packPoint("func_computer", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Interactive SiN DOS-style terminal console.")),
	packKey("program", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Terminal script program executed when used.")),
	packUses(kCommonTarget),
	packBrush("func_ladder", {0.8f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Climbable ladder brush.")),
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible brush object.")),
	packKey("health", KType::Integer, "50", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hit points before breaking.")),
	packKey("material", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Debris shard material.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Glass")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wood")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Metal")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Concrete")),
	packUses(kCommonTarget),
	packBrush("trigger_script", {0.7f, 0.4f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Runs a named SiN script thread when triggered.")),
	packNeeds("script_thread", KType::String, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Thread name in the map's .scr script.")),
	packUses(kTriggerBase),
};

constexpr PackEntityRow kKingpinExtraEntities[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kingpin adds episode, soundtrack, and Bagman team keys.")),
	packKey("episode", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Campaign episode number (1-5).")),
	packKey("fog", KType::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Noir street fog density.")),
	packPoint("team_cash_spawn", {0.2f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bagman multiplayer cash spawn point.")),
	packKey("count", KType::Integer, "25", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cash value dropped per cycle.")),
	packPoint("dm_cashspawn", {0.2f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch cash bag spawn.")),
	packPoint("dm_safebag", {0.9f, 0.8f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team vault safe for Bagman mode.")),
	packKey("style", KType::Choices, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Owning Bagman gang team.")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dragons (Team 1)")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nikki's Boyz (Team 2)")),
	packPoint("cast_punk", {1.0f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Street gang punk NPC/enemy.")),
	packKey("moral", KType::Integer, "3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bravery/morale level (0-7).")),
	packKey("art_skins", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Head/torso/legs skin triple.")),
	packUses(kMonsterBase),
	packPoint("cast_thug", {1.0f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy street thug.")),
	packKey("moral", KType::Integer, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bravery/morale level (0-7).")),
	packUses(kMonsterBase),
	packPoint("cast_runt", {1.0f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Small agile gang member.")),
	packUses(kMonsterBase),
	packPoint("cast_dog", {0.9f, 0.5f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Guard dog.")),
	packUses(kMonsterBase),
	packPoint("cast_bitch", {0.9f, 0.4f, 0.6f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Street gang female enforcer/NPC.")),
	packUses(kMonsterBase),
	packPoint("weapon_pipe", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lead pipe melee weapon.")),
	packPoint("weapon_pistol", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Semi-automatic pistol.")),
	packPoint("weapon_tommygun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Thompson submachine gun.")),
	packPoint("weapon_heavymachinegun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy machine gun.")),
	packPoint("weapon_bazooka", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket bazooka.")),
	packPoint("weapon_flamethrower", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flamethrower.")),
	packPoint("item_cashroll", {0.2f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Roll of cash for Pawn-O-Matic upgrades.")),
	packKey("count", KType::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dollar value granted on pickup.")),
	packBrush("func_pawnomatic", {0.9f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Interactive Pawn-O-Matic weapon upgrade shop counter.")),
	packUses(kCommonTarget),
	packBrush("func_ladder", {0.8f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Climbable fire-escape or alley ladder.")),
};

constexpr PackEntityRow kDaikatanaExtraEntities[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Daikatana adds episode era, palette, fog, and soundtrack keys.")),
	packKey("episode", KType::Choices, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Time-travel episode era.")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Episode 1 — 2455 AD Japan")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Episode 2 — 1200 BC Greece")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Episode 3 — 560 AD Norway")),
	packChoice("4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Episode 4 — 2030 AD San Francisco")),
	packKey("fog_value", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enable distance fog (0/1).")),
	packKey("fog_color", KType::Color, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Distance fog RGB colour.")),
	packPoint("info_sidekick_superfly", {0.2f, 0.8f, 1.0f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Superfly Johnson companion start.")),
	packUses(kCommonTarget),
	packPoint("info_sidekick_mikiko", {0.9f, 0.4f, 0.9f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mikiko Ebihara companion start.")),
	packUses(kCommonTarget),
	packPoint("monster_froginator", {0.3f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mechanical swamp frog.")),
	packUses(kMonsterBase),
	packPoint("monster_cambot", {0.8f, 0.3f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying security camera drone.")),
	packUses(kMonsterBase),
	packPoint("monster_inmater", {0.9f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured prison guard robot.")),
	packUses(kMonsterBase),
	packPoint("monster_skeleton", {0.9f, 0.8f, 0.7f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ancient Greek undead skeleton.")),
	packUses(kMonsterBase),
	packPoint("monster_satyr", {0.8f, 0.4f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horned mythical satyr.")),
	packUses(kMonsterBase),
	packPoint("monster_mishimaguard", {0.9f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mishima Tower trooper.")),
	packUses(kMonsterBase),
	packPoint("weapon_daikatana", {1.0f, 0.8f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "The legendary Daikatana blade.")),
	packUses(kItemBase),
	packPoint("weapon_ionblaster", {0.3f, 0.9f, 0.6f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ricocheting Ion Blaster.")),
	packUses(kItemBase),
	packPoint("weapon_c4vizatergo", {0.9f, 0.5f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "C4 Vizatergo sticky-bomb launcher.")),
	packUses(kItemBase),
	packPoint("node_node", {0.9f, 0.9f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sidekick and AI navigation node.")),
	packKey("node_type", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Navigation node behaviour.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ground waypoint")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Water node")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door / switch node")),
	packPoint("sound_ambient", {0.3f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient sound emitter.")),
	packKey("sound", KType::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WAV path played in a loop.")),
	packKey("volume", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Playback volume (0 to 1).")),
	packBrush("func_door_rotate", {0.0f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hinged swinging door brush.")),
	packUses(kMoverBase),
};

constexpr PackEntityRow kSofExtraEntities[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Soldier of Fortune adds Roam/mission script, weather, and regional skin keys.")),
	packKey("script", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mission .ds script file loaded with the map.")),
	packKey("sky", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox texture prefix.")),
	packPoint("m_x_mullins", {0.2f, 0.8f, 0.3f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "John Mullins scripted character reference.")),
	packUses(kCommonTarget),
	packPoint("m_nyc_punk", {1.0f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "New York gang enemy.")),
	packUses(kMonsterBase),
	packPoint("m_kos_grunt", {1.0f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kosovo mercenary soldier.")),
	packUses(kMonsterBase),
	packPoint("m_irq_soldier", {1.0f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Desert infantry soldier.")),
	packUses(kMonsterBase),
	packPoint("m_sib_trooper", {0.7f, 0.8f, 1.0f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Winter base trooper.")),
	packUses(kMonsterBase),
	packPoint("item_weapon_pistol1", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "9mm tactical pistol.")),
	packUses(kItemBase),
	packPoint("item_weapon_pistol2", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", ".44 heavy pistol.")),
	packUses(kItemBase),
	packPoint("item_weapon_shotgun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pump combat shotgun.")),
	packUses(kItemBase),
	packPoint("item_weapon_assault_rifle", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tactical assault rifle.")),
	packUses(kItemBase),
	packPoint("item_weapon_sniper_rifle", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scoped sniper rifle.")),
	packUses(kItemBase),
	packPoint("item_weapon_rocketlauncher", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy rocket launcher.")),
	packUses(kItemBase),
	packPoint("item_weapon_mpg", {0.4f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Microwave Pulse Gun.")),
	packUses(kItemBase),
	packPoint("item_equip_armor", {0.3f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tactical Kevlar body armour.")),
	packPoint("item_equip_flashpack", {1.0f, 0.9f, 0.5f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Concussive flashbang grenade pack.")),
	packPoint("item_equip_c4", {1.0f, 0.4f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Demolition C4 explosive charge.")),
	packBrush("func_breakable_brush", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible Ghoul/brush cover or glass.")),
	packKey("health", KType::Integer, "40", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to shatter.")),
	packUses(kCommonTarget),
	packBrush("trigger_script", {0.7f, 0.4f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Executes a Soldier of Fortune .ds mission script event.")),
	packNeeds("script_name", KType::String, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script routine invoked when triggered.")),
	packUses(kTriggerBase),
};

// ---------------------------------------------------------------------------
// Quake Mod Overlays
// ---------------------------------------------------------------------------

constexpr PackEntityRow kQuakeHipnoticMod[] = {
	packPoint("weapon_laser_gun", {0.0f, 0.6f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser Cannon (Scourge of Armagon).")),
	packPoint("weapon_proximity_gun", {0.0f, 0.6f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Proximity Mine Launcher.")),
	packPoint("weapon_mjolnir", {0.2f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mjolnir lightning hammer.")),
	packPoint("item_artifact_wetsuit", {0.2f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wetsuit allowing fast underwater travel and breathing.")),
	packPoint("item_artifact_empathy_shields", {0.9f, 0.5f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Splits incoming damage with the attacker.")),
	packPoint("item_hornofconjuring", {0.9f, 0.8f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Summons an allied charmed monster.")),
	packPoint("monster_gremlin", {0.5f, 0.9f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapon-stealing multiplying gremlin.")),
	packUses(kMonsterBase),
	packPoint("monster_scourge", {1.0f, 0.3f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nail-firing cybernetic scorpion Centroid.")),
	packUses(kMonsterBase),
	packPoint("monster_armagon", {1.0f, 0.1f, 0.1f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cybernetic overlord final boss of Mission Pack 1.")),
	packUses(kMonsterBase),
	packPoint("trap_spike_mine", {1.0f, 0.4f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating homing spike mine.")),
	packPoint("trap_tesla_coil", {0.3f, 0.8f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightning trap zapping nearby players.")),
	packUses(kCommonTarget),
	packPoint("info_rotate", {0.2f, 0.9f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pivot origin for func_rotate_* brush entities.")),
	packUses(kCommonTarget),
	packPoint("path_rotate", {0.5f, 0.3f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waypoint for func_rotate_train.")),
	packUses(kCommonTarget),
	packBrush("func_rotate_entity", {0.0f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Continuously rotating brush anchored at info_rotate.")),
	packUses(kMoverBase),
	packBrush("func_rotate_door", {0.0f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hinged swinging door anchored at info_rotate.")),
	packUses(kMoverBase),
	packBrush("func_rotate_train", {0.0f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rotating moving train following path_rotate.")),
	packUses(kMoverBase),
	packBrush("func_movewall", {0.3f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Collision proxy brush linked to a rotating brush.")),
	packUses(kCommonTarget),
	packBrush("func_bobbingwater", {0.2f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rising and falling bobbing water brush.")),
	packUses(kMoverBase),
	packBrush("func_breakawaywall", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall that vanishes when triggered.")),
	packUses(kCommonTarget),
	packBrush("func_togglewall", {0.5f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser/barrier wall toggled solid on trigger.")),
	packUses(kCommonTarget),
	packBrush("trigger_usekey", {0.9f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires when a player carrying the required key touches it.")),
	packUses(kTriggerBase),
};

constexpr PackEntityRow kQuakeRogueMod[] = {
	packPoint("item_lava_nails", {1.0f, 0.4f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armour-piercing lava nails ammo.")),
	packPoint("item_plasma", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plasma Gun cells ammo.")),
	packPoint("item_multi_rockets", {1.0f, 0.5f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cluster multi-rockets ammo.")),
	packPoint("item_sphere", {0.8f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power Shield / Vengeance Sphere.")),
	packPoint("item_artifact_shield", {0.3f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power Shield reducing frontal damage.")),
	packPoint("item_artifact_antigrav", {0.5f, 0.9f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Anti-Grav Belt lowering player gravity.")),
	packPoint("monster_wrath", {0.8f, 0.2f, 0.9f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating hooded wraith firing homing orbs.")),
	packUses(kMonsterBase),
	packPoint("monster_overlord", {0.9f, 0.1f, 0.9f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleporting Wrath Overlord mini-boss.")),
	packUses(kMonsterBase),
	packPoint("monster_eel", {0.2f, 0.7f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Underwater electric eel.")),
	packUses(kMonsterBase),
	packPoint("monster_mummy", {0.9f, 0.7f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Egyptian tomb mummy.")),
	packUses(kMonsterBase),
	packPoint("monster_guardian", {0.9f, 0.6f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Egyptian temple guardian firing flame bolts.")),
	packUses(kMonsterBase),
	packPoint("monster_sword", {0.8f, 0.8f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animated floating Phantom Swordsman.")),
	packUses(kMonsterBase),
	packPoint("monster_dragon", {1.0f, 0.2f, 0.1f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying fire-breathing Dragon boss.")),
	packUses(kMonsterBase),
	packBrush("func_new_plat", {0.0f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enhanced Mission Pack 2 elevator/triggerable platform.")),
	packUses(kMoverBase),
	packBrush("func_earthquake", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggered screen-shaking earthquake.")),
	packUses(kCommonTarget),
	packBrush("func_pendulum", {0.0f, 0.6f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swinging pendulum blade or hazard.")),
	packUses(kMoverBase),
	packPoint("team_ctf_redflag", {1.0f, 0.1f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team CTF flag (Dissolution of Eternity).")),
	packPoint("team_ctf_blueflag", {0.1f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team CTF flag (Dissolution of Eternity).")),
};

constexpr PackEntityRow kQuakeArcaneDimensionsMod[] = {
	// Extend worldspawn with Arcane Dimensions keys
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arcane Dimensions adds fog, skybox, gravity, water alpha, and weapon upgrade keys.")),
	packKey("sky", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox texture prefix loaded at map start.")),
	packKey("fog", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global fog parameters: density R G B.")),
	packKey("gravity", KType::Real, "800", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom map gravity.")),
	packKey("water_alpha", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Liquid surface transparency (0 to 1).")),
	packKey("upgrade_axe", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts player with Shadow Axe when set to 1.")),
	packKey("upgrade_ssg", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts player with Widowmaker Shotgun when set to 1.")),
	packKey("upgrade_lg", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts player with Plasma Gun when set to 1.")),
	// Monsters
	packPoint("monster_drole", {0.9f, 0.2f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tentacled missile-firing beast (AD/Quoth).")),
	packUses(kMonsterBase),
	packPoint("monster_fumigator", {0.6f, 0.9f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Poison-cloud firing bio-enforcer.")),
	packUses(kMonsterBase),
	packPoint("monster_gargoyle", {0.8f, 0.3f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying fireball-throwing stone gargoyle.")),
	packUses(kMonsterBase),
	packPoint("monster_gaunt", {0.7f, 0.3f, 0.8f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating lightning-bolt harpy.")),
	packUses(kMonsterBase),
	packPoint("monster_golem", {0.7f, 0.6f, 0.5f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy stone golem smashing the ground.")),
	packUses(kMonsterBase),
	packPoint("monster_jim", {0.4f, 0.8f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying laser/rocket hover-drone.")),
	packUses(kMonsterBase),
	packPoint("monster_lostsoul", {1.0f, 0.5f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Charging flaming skull.")),
	packUses(kMonsterBase),
	packPoint("monster_minotaur", {1.0f, 0.2f, 0.1f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Charging plasma-throwing minotaur.")),
	packUses(kMonsterBase),
	packPoint("monster_pyro", {1.0f, 0.4f, 0.0f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flamethrower-wielding enforcer.")),
	packUses(kMonsterBase),
	packPoint("monster_scorpion", {0.9f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Poison-stinging giant scorpion.")),
	packUses(kMonsterBase),
	packPoint("monster_sentinel", {0.9f, 0.7f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying nail-firing temple sentinel.")),
	packUses(kMonsterBase),
	packPoint("monster_skullwiz", {0.8f, 0.2f, 0.9f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleporting necromancer summoning minions.")),
	packUses(kMonsterBase),
	packPoint("monster_spider", {0.8f, 0.2f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Leaping giant spider.")),
	packUses(kMonsterBase),
	packPoint("monster_voreling", {0.7f, 0.2f, 0.7f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast swarming baby Shalrath.")),
	packUses(kMonsterBase),
	packPoint("monster_wraith", {0.6f, 0.3f, 0.9f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating scythe-wielding wraith.")),
	packUses(kMonsterBase),
	packPoint("monster_boglord", {0.3f, 0.8f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Massive slime-flinging swamp boss.")),
	packUses(kMonsterBase),
	packPoint("monster_dfury", {0.9f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Leaping dual-blade Death Fury knight.")),
	packUses(kMonsterBase),
	packPoint("monster_dguard", {0.9f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy crossbow Death Guard.")),
	packUses(kMonsterBase),
	packPoint("monster_dprince", {1.0f, 0.2f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elite Death Prince boss knight.")),
	packUses(kMonsterBase),
	packPoint("monster_freddie", {0.8f, 0.4f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured mech-ogre with laser/blade.")),
	packUses(kMonsterBase),
	// Upgrades, Artifacts & Props
	packPoint("weapon_upgrade_axe", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadow Axe upgrade capable of smashing breakables.")),
	packPoint("weapon_upgrade_ssg", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Widowmaker triple-barrel shotgun upgrade.")),
	packPoint("weapon_upgrade_lg", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plasma Gun upgrade for the Lightning Gun.")),
	packPoint("item_artifact_blast_belt", {1.0f, 0.5f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reduces splash damage and knockback.")),
	packPoint("item_artifact_jump_boots", {0.4f, 0.9f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grants mid-air extra jumps.")),
	packPoint("item_artifact_lavashield", {1.0f, 0.3f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Protects against lava and fire damage.")),
	packPoint("item_artifact_sharp_shooter", {0.9f, 0.8f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tightens weapon spread and boosts damage.")),
	packPoint("item_artifact_nail_piercer", {0.9f, 0.7f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Makes nails pierce through multiple enemies.")),
	packPoint("item_key_custom", {1.0f, 0.9f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom-modelled progression key with custom message.")),
	packKey("mdl", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom MDL path for the key.")),
	packPoint("misc_model", {0.4f, 0.8f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Places a static or animated decorative MDL prop.")),
	packKey("mdl", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Model file path.")),
	packKey("frame", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animation frame index.")),
	packKey("skin", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skin index.")),
	packPoint("misc_particle", {0.4f, 0.9f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom ambient particle emitter.")),
	packUses(kCommonTarget),
	packPoint("misc_textbook", {0.9f, 0.8f, 0.6f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Readable lore book or plaque.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Book title or text.")),
	packPoint("misc_drip", {0.3f, 0.7f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dripping water/slime/blood droplet emitter.")),
	// Brush entities & Triggers
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible brush with configurable rubble and sounds.")),
	packKey("health", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to break.")),
	packKey("style", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Debris material style (rock, wood, glass, metal, brick).")),
	packUses(kCommonTarget),
	packBrush("func_bob", {0.0f, 0.6f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoothly oscillating floating brush.")),
	packUses(kMoverBase),
	packBrush("func_laser", {1.0f, 0.2f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damaging toggleable laser barrier.")),
	packUses(kCommonTarget),
	packBrush("func_skill", {0.6f, 0.8f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brush solid/visible only on selected skill levels.")),
	packBrush("trigger_entitystate_on", {0.4f, 0.9f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switches target AD entities into the ON state.")),
	packUses(kTriggerBase),
	packBrush("trigger_entitystate_off", {0.9f, 0.4f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switches target AD entities into the OFF state.")),
	packUses(kTriggerBase),
	packBrush("trigger_entitystate_disable", {0.6f, 0.3f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disables target AD entities.")),
	packUses(kTriggerBase),
	packBrush("trigger_ladder", {0.8f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Climbable ladder volume.")),
	packBrush("trigger_heal", {0.3f, 0.9f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores health while inside.")),
	packBrush("trigger_void", {0.4f, 0.1f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kills players and removes fallen entities instantly.")),
};

constexpr PackEntityRow kQuakeCopperMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Copper adds fog, sky, gravity, and custom key label keys.")),
	packKey("sky", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox prefix.")),
	packKey("fog", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global fog density and RGB.")),
	packKey("gravity", KType::Real, "800", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map gravity.")),
	packBrush("func_void", {0.4f, 0.1f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bottomless pit kill brush with fall message.")),
	packBrush("func_bobbing", {0.0f, 0.6f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Oscillating bobbing brush.")),
	packUses(kMoverBase),
	packPoint("misc_model", {0.4f, 0.8f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorative MDL prop.")),
	packKey("model", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Model path.")),
	packPoint("target_autosave", {0.4f, 0.9f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers a clean engine autosave.")),
	packUses(kCommonTarget),
	packPoint("target_give", {0.4f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gives items or weapons to the activating player.")),
	packUses(kCommonTarget),
	packPoint("target_heal", {0.3f, 0.9f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heals the activating player by health amount.")),
	packUses(kCommonTarget),
	packPoint("target_lock", {0.9f, 0.7f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Locks or unlocks targeted doors and buttons.")),
	packUses(kCommonTarget),
	packPoint("target_lightstyle", {1.0f, 0.9f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Changes a light style animation string when triggered.")),
	packUses(kCommonTarget),
	packPoint("target_music", {0.4f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Changes the playing music track.")),
	packKey("sounds", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Track number.")),
	packUses(kCommonTarget),
	packPoint("target_play_sound", {0.3f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays a WAV sound when triggered.")),
	packKey("noise", KType::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WAV path.")),
	packUses(kCommonTarget),
	packPoint("target_print", {0.7f, 0.7f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prints a message to players when triggered.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Message text.")),
	packUses(kCommonTarget),
	packPoint("target_remove", {0.9f, 0.3f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Removes targeted entities from the map.")),
	packUses(kCommonTarget),
	packPoint("target_setskill", {0.9f, 0.5f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets the skill cvar (for start maps).")),
	packUses(kCommonTarget),
	packPoint("target_state", {0.8f, 0.6f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets or toggles state flags on Copper entities.")),
	packUses(kCommonTarget),
	packPoint("trigger_timer", {0.9f, 0.6f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires targets on a repeating interval.")),
	packUses(kTriggerBase),
	packPoint("item_key_custom", {1.0f, 0.9f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom key pickup.")),
};

constexpr PackEntityRow kQuakeAlkalineMod[] = {
	packPoint("monster_enforcer_laser", {1.0f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alkaline laser enforcer.")),
	packUses(kMonsterBase),
	packPoint("monster_enforcer_flamer", {1.0f, 0.5f, 0.1f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flamethrower enforcer.")),
	packUses(kMonsterBase),
	packPoint("monster_enforcer_commando", {1.0f, 0.2f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy commando trooper.")),
	packUses(kMonsterBase),
	packPoint("monster_turret", {0.8f, 0.4f, 0.4f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mounted automated turret.")),
	packUses(kMonsterBase),
	packPoint("monster_drone", {0.5f, 0.8f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying security drone.")),
	packUses(kMonsterBase),
	packPoint("monster_tank", {0.9f, 0.2f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy cybernetic mech trooper.")),
	packUses(kMonsterBase),
	packPoint("weapon_plasma", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alkaline Plasma Gun.")),
	packPoint("weapon_flak", {0.9f, 0.6f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flak Cannon.")),
	packPoint("weapon_chainsaw", {0.9f, 0.5f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chainsaw melee weapon.")),
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible industrial brush.")),
	packUses(kCommonTarget),
	packBrush("func_forcefield", {0.3f, 0.7f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Toggleable energy barrier.")),
	packUses(kCommonTarget),
	packPoint("misc_model", {0.4f, 0.8f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static or animated prop model.")),
	packKey("model", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Model path.")),
	packPoint("misc_spark", {1.0f, 0.9f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Industrial spark emitter.")),
	packPoint("misc_steam", {0.8f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Steam jet emitter.")),
	packBrush("trigger_ladder", {0.8f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Climbable ladder volume.")),
};

constexpr PackEntityRow kQuakeQuothMod[] = {
	packPoint("monster_drole", {0.9f, 0.2f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tentacled missile-firing Drole.")),
	packUses(kMonsterBase),
	packPoint("monster_gaunt", {0.7f, 0.3f, 0.8f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying lightning-casting Gaunt.")),
	packUses(kMonsterBase),
	packPoint("monster_gug", {0.5f, 0.8f, 0.4f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bile-spewing giant Gug.")),
	packUses(kMonsterBase),
	packPoint("monster_polyp", {0.4f, 0.9f, 0.7f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating explosive Polyp.")),
	packUses(kMonsterBase),
	packPoint("monster_vermis", {0.7f, 0.2f, 0.5f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Giant worm boss Vermis.")),
	packUses(kMonsterBase),
	packPoint("monster_edie", {0.8f, 0.5f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flamethrower/grenade pyro enforcer.")),
	packUses(kMonsterBase),
	packPoint("monster_bob", {0.4f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hovering laser drone.")),
	packUses(kMonsterBase),
	packPoint("weapon_lance", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quoth Plasma Lance.")),
	packPoint("weapon_bomb", {1.0f, 0.5f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quoth Bomb weapon.")),
	packPoint("item_artifact_cross", {1.0f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cross of Deflection.")),
	packPoint("item_artifact_trinity", {0.8f, 0.4f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trinity powerup.")),
	packBrush("func_bob", {0.0f, 0.6f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bobbing platform.")),
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Breakable wall or crate.")),
	packBrush("func_fall", {0.6f, 0.4f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Collapsing floor brush.")),
	packPoint("misc_model", {0.4f, 0.8f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static decorative MDL.")),
};

constexpr PackEntityRow kQuakeCtfMod[] = {
	packPoint("item_flag_team1", {1.0f, 0.1f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team flag (ThreeWave CTF).")),
	packPoint("item_flag_team2", {0.1f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team flag (ThreeWave CTF).")),
	packPoint("info_player_team1", {1.0f, 0.2f, 0.2f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team spawn point.")),
	packUses(kCommonTarget),
	packPoint("info_player_team2", {0.2f, 0.4f, 1.0f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team spawn point.")),
	packUses(kCommonTarget),
	packPoint("item_artifact_rune1", {0.5f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Earth Magic (Resistance) rune.")),
	packPoint("item_artifact_rune2", {1.0f, 0.3f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Black Magic (Strength) rune.")),
	packPoint("item_artifact_rune3", {1.0f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hell Magic (Haste) rune.")),
	packPoint("item_artifact_rune4", {0.3f, 1.0f, 0.4f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Elder Magic (Regeneration) rune.")),
	packBrush("func_ctf_wall", {0.5f, 0.5f, 0.8f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall present only in CTF mode.")),
};

constexpr PackEntityRow kQuakeTeamFortressMod[] = {
	packPoint("info_tfdetect", {0.9f, 0.8f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team Fortress game rules and team configuration controller.")),
	packKey("broadcast", KType::String, "TeamFortress v2.8", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "TF detection banner.")),
	packKey("maxammo_shells", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team 1 class restriction bitmask.")),
	packKey("maxammo_nails", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team 2 class restriction bitmask.")),
	packPoint("info_tfgoal", {0.3f, 0.9f, 0.6f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Resupply pack, capture point, or scripted Team Fortress goal.")),
	packKey("goal_no", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Unique goal number.")),
	packKey("team_no", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team allowed to activate (1 blue, 2 red).")),
	packKey("goal_activation", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Activation bitmask.")),
	packKey("goal_effects", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Effect scope bitmask.")),
	packPoint("info_tfgoal_timer", {0.3f, 0.7f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Periodic Team Fortress timer goal.")),
	packPoint("info_player_teamspawn", {0.2f, 0.8f, 0.9f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team-specific TF player spawn.")),
	packKey("team_no", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team number (1-4).")),
	packPoint("item_tfgoal", {1.0f, 0.5f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carriable flag, key, or objective item.")),
	packKey("goal_no", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Item goal number.")),
	packKey("team_no", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team allowed to carry it.")),
};

constexpr PackEntityRow kQuakeDopaMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dimension of the Past (Episode 5) supports extended sky, fog, and BSP2 limits.")),
	packKey("sky", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox texture prefix.")),
	packKey("fog", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global fog parameters: density R G B.")),
	packKey("music_track", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CD/digital music track index.")),
	packPoint("misc_model", {0.4f, 0.8f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorative prop model.")),
	packKey("model", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MDL file path.")),
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Breakable geometry.")),
	packKey("health", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to break.")),
	packUses(kCommonTarget),
	packBrush("trigger_fog", {0.5f, 0.7f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transitions fog parameters when crossed.")),
	packKey("fog", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target fog density R G B.")),
	packUses(kTriggerBase),
};

constexpr PackTagSpec kQuakeRereleaseTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde Spawns & Logic"), LevelFilterTagMatch::ClassName, "horde_manager,info_horde_*,info_monster_start,info_player_horde", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fog & Dynamic Lights"), LevelFilterTagMatch::ClassName, "info_fog,trigger_fog,dynamiclight", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hub Transitions"), LevelFilterTagMatch::ClassName, "hub_trigger_changelevel,trigger_changelevel", ""},
};

constexpr PackEntityRow kQuakeRereleaseMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake (2021) Re-release (KEX) adds native fog, skybox, sunlight, liquid alpha, music, and bot navigation keys.")),
	packKey("sky", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox texture prefix loaded by KEX.")),
	packKey("skyfog", KType::Real, "0.5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fog blend factor over the skybox (0 to 1).")),
	packKey("fog", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global exponential fog: density R G B.")),
	packKey("fog_density", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "KEX exponential fog density.")),
	packKey("fog_color", KType::Color, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "KEX fog RGB colour.")),
	packKey("_sunlight", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional sunlight brightness for ericw-tools / SlopMap2.")),
	packKey("_sun_mangle", KType::Vector, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional sunlight yaw pitch roll.")),
	packKey("_sunlight_color", KType::Color, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional sunlight RGB colour.")),
	packKey("wateralpha", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Water opacity (0 to 1).")),
	packKey("lavaalpha", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lava opacity (0 to 1).")),
	packKey("slimealpha", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slime opacity (0 to 1).")),
	packKey("telealpha", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleporter surface opacity (0 to 1).")),
	packKey("music", KType::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Override music track filename.")),
	packKey("music_track", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Soundtrack track number.")),
	packPoint("info_fog", {0.5f, 0.7f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "KEX engine distance/volumetric fog controller.")),
	packKey("density", KType::Real, "0.02", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fog density value.")),
	packKey("color", KType::Color, "0.5 0.5 0.5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fog RGB colour.")),
	packUses(kCommonTarget),
	packPoint("dynamiclight", {1.0f, 0.9f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "KEX real-time dynamic light source.")),
	packKey("light", KType::Real, "250", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic light radius/intensity.")),
	packKey("_color", KType::Color, "1 1 1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic light RGB colour.")),
	packKey("style", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light animation style index.")),
	packFlag(0, "START_OFF", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts switched off until triggered.")),
	packUses(kCommonTarget),
	packPoint("ambient_generic", {0.3f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "KEX looping or triggered ambient WAV emitter.")),
	packNeeds("noise", KType::Sound, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound file path relative to sound/.")),
	packKey("volume", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Playback volume (0 to 1).")),
	packKey("attenuation", KType::Choices, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound roll-off distance.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "None (global)")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Normal")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Idle")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static")),
	packUses(kCommonTarget),
	packPoint("info_nav_point", {0.2f, 0.9f, 0.7f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "KEX multiplayer bot navigation hint and jump waypoint.")),
	packUses(kCommonTarget),
	packPoint("horde_manager", {1.0f, 0.3f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake Re-release Horde Mode central wave controller (place one per map).")),
	packKey("waves", KType::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wave count per cycle before escalation.")),
	packKey("target", KType::TargetDestination, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Entity triggered on wave completion.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde arena title shown on start.")),
	packPoint("info_horde_spawn", {1.0f, 0.4f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde Mode wave monster spawn marker.")),
	packKey("wave_min", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Earliest wave that may activate this spawner.")),
	packUses(kCommonTarget),
	packPoint("info_monster_start", {1.0f, 0.3f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Targeted or Horde wave monster spawn origin.")),
	packUses(kCommonTarget),
	packPoint("info_horde_ammo", {0.8f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde Mode dynamic ammo and supply drop marker.")),
	packUses(kCommonTarget),
	packPoint("info_player_horde", {0.2f, 0.9f, 0.4f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player spawn point for Quake Re-release Horde Mode.")),
	packUses(kCommonTarget),
	packPoint("misc_model", {0.4f, 0.8f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static or animated MDL/MD5 prop.")),
	packKey("model", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Model file path.")),
	packKey("frame", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static animation frame.")),
	packKey("skin", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Model skin index.")),
	packKey("scale", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Uniform visual scale factor.")),
	packBrush("func_bob", {0.0f, 0.6f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoothly bobbing/oscillating KEX brush entity.")),
	packKey("height", KType::Real, "32", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Oscillation amplitude in units.")),
	packKey("speed", KType::Real, "4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Oscillation period in seconds.")),
	packUses(kCommonTarget),
	packBrush("func_explode", {1.0f, 0.4f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggered or shootable exploding brush.")),
	packKey("dmg", KType::Integer, "80", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Splash damage dealt on detonation.")),
	packKey("health", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to detonate when shootable.")),
	packUses(kCommonTarget),
	packBrush("func_toss", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Physics-tossed debris or moving brush.")),
	packUses(kCommonTarget),
	packBrush("trigger_fog", {0.5f, 0.7f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoothly transitions fog parameters while inside.")),
	packKey("fog", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target fog density R G B.")),
	packUses(kTriggerBase),
	packBrush("trigger_setskill", {0.9f, 0.6f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets campaign difficulty (Easy, Normal, Hard, Nightmare).")),
	packKey("message", KType::Choices, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skill level to activate.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "0 — Easy")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "1 — Normal")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "2 — Hard")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "3 — Nightmare")),
	packExtendPrefix("monster_,item_,weapon_,func_,trigger_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports Quake (2021) Re-release alpha, scale, and co-op visibility keys.")),
	packKey("alpha", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional KEX translucency override (0.0 to 1.0).")),
	packKey("scale", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional KEX visual scale multiplier.")),
	packKey("coop_only", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "When 1, spawns only in cooperative multiplayer.")),
};

constexpr PackEntityRow kQuakeMg1Mod[] = {
	packUses(kQuakeRereleaseMod),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dimension of the Machine (mg1) adds multi-realm hub progression and Horde arena metadata.")),
	packKey("hub_realm", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dimension of the Machine realm grouping.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hub — The Compass")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Realm of the Machinists")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Realm of the Blacksmiths")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Realm of the Stonemasons")),
	packChoice("4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Realm of the Cultists")),
	packChoice("5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Realm of the Astrologers")),
	packBrush("hub_trigger_changelevel", {0.4f, 0.8f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dimension of the Machine hub portal transitioning between realms and returning to the hub.")),
	packNeeds("map", KType::String, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination BSP map name (for example mgm1, mgm2, or start).")),
	packKey("realm", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Realm index associated with this hub portal.")),
	packUses(kTriggerBase),
	packBrush("trigger_counter", {0.9f, 0.7f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires targets after being activated count times.")),
	packKey("count", KType::Integer, "2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trigger activations required before firing.")),
	packFlag(0, "NOMESSAGE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses remaining count messages.")),
	packUses(kTriggerBase),
	packBrush("trigger_heal", {0.3f, 0.9f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gradually heals players inside the volume.")),
	packKey("healamount", KType::Integer, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health restored per tick.")),
	packKey("wait", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds between healing ticks.")),
	packUses(kCommonTarget),
	packExtend("item_sigil", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "In Dimension of the Machine, collects the realm runes to unlock Chthon's final realm.")),
};

constexpr PackEntityRow kQuakeProgsDumpMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "progs_dump adds fog, sky, gravity, and custom music/key support.")),
	packKey("sky", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox texture prefix.")),
	packKey("fog", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global fog density R G B.")),
	packKey("gravity", KType::Real, "800", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map gravity override.")),
	packPoint("monster_ogre_marksman", {0.9f, 0.4f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "progs_dump multi-grenade sniper Ogre.")),
	packUses(kMonsterBase),
	packPoint("item_key_custom", {1.0f, 0.9f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom-modelled progression key.")),
	packKey("mdl", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom MDL path.")),
	packKey("netname", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Key name displayed on pickup.")),
	packPoint("misc_model", {0.4f, 0.8f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Static or animated MDL prop.")),
	packKey("mdl", KType::Model, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Model path.")),
	packKey("frame", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animation frame.")),
	packKey("skin", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skin index.")),
	packPoint("ambient_generic", {0.3f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom looping WAV ambient sound.")),
	packNeeds("noise", KType::Sound, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WAV path.")),
	packBrush("func_breakable", {0.7f, 0.5f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible brush with debris style and sounds.")),
	packKey("health", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage required to break.")),
	packKey("style", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rubble material preset.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Green / Metal")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red / Brick")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Concrete / Stone")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wood")),
	packChoice("4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Glass")),
	packUses(kCommonTarget),
	packBrush("func_bob", {0.0f, 0.6f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoothly bobbing platform or hazard.")),
	packUses(kMoverBase),
	packBrush("func_fall", {0.6f, 0.4f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Collapsing floor brush that drops after being stepped on.")),
	packKey("wait", KType::Real, "0.5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds before falling.")),
	packUses(kCommonTarget),
	packBrush("trigger_heal", {0.3f, 0.9f, 0.5f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores player health while standing inside.")),
	packKey("healamount", KType::Integer, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health granted per tick.")),
	packUses(kTriggerBase),
	packBrush("trigger_ladder", {0.8f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Climbable ladder volume.")),
};

constexpr PackEntityRow kHexen2PortalsMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Portal of Praevus adds Tibet/Blackmarsh hub weather and Demoness support.")),
	packPoint("info_player_demoness", {0.9f, 0.3f, 0.7f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Demoness class spawn override (Portal of Praevus).")),
	packUses(kCommonTarget),
	packPoint("monster_yakman", {0.8f, 0.8f, 0.9f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Frost-breathing Himalayan Yakman brute.")),
	packUses(kMonsterBase),
	packPoint("monster_pentacles", {0.9f, 0.2f, 0.4f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Praevus dark-magic pentacle guardian.")),
	packUses(kMonsterBase),
	packPoint("monster_snow_golem", {0.7f, 0.9f, 1.0f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ice and snow temple golem.")),
	packUses(kMonsterBase),
	packPoint("monster_ice_imp", {0.5f, 0.8f, 1.0f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Winged frost-shard throwing Imp.")),
	packUses(kMonsterBase),
	packBrush("weather_snow", {0.8f, 0.9f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Falling snowfall weather volume for Tibet maps.")),
	packKey("count", KType::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Snowflake density.")),
	packKey("wind", KType::Vector, "0 0 -40", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Snowfall velocity vector.")),
};

constexpr PackEntityRow kHlBshiftMod[] = {
	packPoint("monster_rosenberg", {0.4f, 0.8f, 1.0f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dr. Rosenberg allied scientist NPC (Blue Shift).")),
	packUses(kCommonTarget),
	packPoint("monster_otis", {0.3f, 0.7f, 1.0f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied Black Mesa security guard Otis.")),
	packUses(kCommonTarget),
	packPoint("monster_chumtoad", {0.7f, 0.4f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hidden Xen Chumtoad Easter-egg creature.")),
	packUses(kCommonTarget),
	packPoint("info_teleporter_actors", {0.4f, 0.9f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Focal-point teleporter destination for NPCs and players.")),
	packUses(kCommonTarget),
};

constexpr PackEntityRow kHlDmcMod[] = {
	packPoint("weapon_supershotgun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch Classic double-barrelled Super Shotgun.")),
	packPoint("weapon_nailgun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch Classic Nailgun.")),
	packPoint("weapon_supernailgun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch Classic Super Nailgun.")),
	packPoint("weapon_grenadelauncher", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch Classic Grenade Launcher.")),
	packPoint("weapon_rocketlauncher", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch Classic Rocket Launcher.")),
	packPoint("weapon_lightning", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch Classic Thunderbolt Lightning Gun.")),
	packPoint("item_armor1", {0.2f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Green Armour (100 pts).")),
	packPoint("item_armor2", {1.0f, 0.9f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow Armour (150 pts).")),
	packPoint("item_armor3", {1.0f, 0.2f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Armour (200 pts).")),
	packPoint("item_artifact_super_damage", {0.3f, 0.5f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quad Damage powerup.")),
	packPoint("item_artifact_invulnerability", {1.0f, 0.2f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pentagram of Protection.")),
	packPoint("item_artifact_invisibility", {0.8f, 0.8f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ring of Shadows.")),
	packPoint("item_artifact_envirosuit", {0.3f, 0.9f, 0.4f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Biosuit.")),
	packBrush("trigger_push", {0.4f, 0.9f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DMC jump pad / wind tunnel push brush.")),
	packKey("speed", KType::Real, "1000", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Push impulse speed.")),
	packUses(kCommonTarget),
};

// ---------------------------------------------------------------------------
// Half-Life Mod Overlays
// ---------------------------------------------------------------------------

constexpr PackEntityRow kHlCounterStrikeMod[] = {
	packExtend("info_player_start", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "In Counter-Strike, spawns a Counter-Terrorist player.")),
	packExtend("info_player_deathmatch", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "In Counter-Strike, spawns a Terrorist player.")),
	packBrush("func_bomb_target", {1.0f, 0.2f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bomb plant zone (A or B site) for de_ maps.")),
	packUses(kCommonTarget),
	packBrush("func_buyzone", {0.2f, 0.8f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapon purchase zone for CT, T, or both teams.")),
	packKey("team", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Owning team.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Both teams")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Terrorists")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Counter-Terrorists")),
	packBrush("func_hostage_rescue", {0.2f, 0.5f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hostage rescue zone for cs_ maps.")),
	packBrush("func_vip_safetyzone", {0.9f, 0.8f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "VIP extraction zone for as_ maps.")),
	packBrush("func_escapezone", {0.9f, 0.5f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Terrorist escape zone for es_ maps.")),
	packBrush("func_vehicle", {0.4f, 0.7f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Drivable brush vehicle.")),
	packBrush("func_vehiclecontrols", {0.4f, 0.7f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Steering control zone for a func_vehicle.")),
	packPoint("hostage_entity", {0.3f, 0.8f, 1.0f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rescuable hostage NPC.")),
	packPoint("info_vip_start", {1.0f, 0.9f, 0.2f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "VIP spawn point for as_ maps.")),
	packPoint("info_map_parameters", {0.7f, 0.7f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets bomb radius and team buy rules.")),
	packKey("bombradius", KType::Integer, "500", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "C4 explosion radius.")),
	packPoint("armoury_entity", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Placed ground weapon/armour pickup.")),
	packPoint("env_rain", {0.3f, 0.6f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enables CS weather rain.")),
	packPoint("env_snow", {0.8f, 0.9f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enables CS weather snow.")),
};

constexpr PackEntityRow kHlTfcMod[] = {
	packUses(kQuakeTeamFortressMod),
	packBrush("func_nobuild", {0.9f, 0.4f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prevents Engineers from placing sentries or dispensers.")),
	packBrush("func_nogrenades", {0.9f, 0.3f, 0.3f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prevents grenades from detonating inside.")),
	packBrush("trigger_detpack", {1.0f, 0.5f, 0.1f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggered by a Demoman detpack blast.")),
};

constexpr PackEntityRow kHlDodMod[] = {
	packPoint("info_player_allies", {0.2f, 0.8f, 0.3f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied team spawn point.")),
	packUses(kCommonTarget),
	packPoint("info_player_axis", {0.9f, 0.2f, 0.2f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axis team spawn point.")),
	packUses(kCommonTarget),
	packPoint("info_doddetect", {0.8f, 0.8f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Day of Defeat map rules and weather controller.")),
	packKey("detect_allies_country", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied faction.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "United States")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "United Kingdom")),
	packKey("detect_weather_type", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map weather preset.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clear")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rain")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Snow")),
	packPoint("dod_control_point", {1.0f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Capturable flag control point.")),
	packKey("point_name", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Objective display name.")),
	packKey("point_default_owner", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starting owner at round start.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Neutral")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allies")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axis")),
	packPoint("dod_control_point_master", {1.0f, 0.8f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Evaluates victory when all control points are captured.")),
	packBrush("dod_capture_area", {1.0f, 0.7f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Volume players stand in to capture a dod_control_point.")),
	packKey("area_time_to_cap", KType::Integer, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds required to capture.")),
	packUses(kCommonTarget),
	packBrush("func_mortar_field", {0.9f, 0.3f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artillery strike zone.")),
	packKey("m_flSpread", KType::Real, "128", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shell dispersion radius.")),
};

constexpr PackEntityRow kHlOpforMod[] = {
	packPoint("monster_gonome", {0.9f, 0.2f, 0.2f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mutated fast zombie.")),
	packUses(kMonsterBase),
	packPoint("monster_pitdrone", {0.8f, 0.4f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Race X spike-firing Pit Drone.")),
	packUses(kMonsterBase),
	packPoint("monster_shocktrooper", {0.4f, 0.6f, 0.9f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Race X Shock Trooper.")),
	packUses(kMonsterBase),
	packPoint("monster_voltigore", {0.5f, 0.4f, 0.9f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy electric Race X Voltigore.")),
	packUses(kMonsterBase),
	packPoint("monster_human_grunt_ally", {0.3f, 0.8f, 0.4f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied HECU squad marine.")),
	packPoint("monster_human_medic_ally", {0.3f, 0.9f, 0.6f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied HECU field medic.")),
	packPoint("monster_human_torch_ally", {0.9f, 0.6f, 0.2f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied HECU engineer with blowtorch.")),
	packPoint("weapon_pipewrench", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy pipe wrench.")),
	packPoint("weapon_m249", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "M249 SAW light machine gun.")),
	packPoint("weapon_sniperrifle", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "M40A1 sniper rifle.")),
	packPoint("weapon_displacer", {0.4f, 0.9f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Displacer Cannon.")),
	packPoint("weapon_shockrifle", {0.5f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Race X Shock Roach.")),
	packPoint("weapon_sporelauncher", {0.4f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bio-organic Spore Launcher.")),
	packPoint("weapon_grapple", {0.6f, 0.9f, 0.4f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Barnacle Grapple.")),
};

constexpr PackEntityRow kHlSvenCoopMod[] = {
	packPoint("info_player_coop", {0.2f, 0.9f, 0.4f}, kHlPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sven Co-op player start.")),
	packPoint("squadmaker", {0.9f, 0.4f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic wave and squad monster spawner.")),
	packKey("monstertype", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classname of monster to spawn.")),
	packKey("monstercount", KType::Integer, "4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Total monsters spawned.")),
	packUses(kCommonTarget),
	packPoint("game_player_equip", {0.4f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Equips spawning players with specified weapons and ammo.")),
	packPoint("item_inventory", {1.0f, 0.8f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carriable quest/key inventory item.")),
	packPoint("weapon_medkit", {0.3f, 0.9f, 0.6f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Co-op healing and reviving medkit.")),
	packPoint("weapon_minigun", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy portable minigun.")),
	packPoint("trigger_script", {0.7f, 0.4f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Executes an AngelScript map script function.")),
};

// ---------------------------------------------------------------------------
// Quake II Mod Overlays
// ---------------------------------------------------------------------------

constexpr PackEntityRow kQ2XatrixMod[] = {
	packPoint("monster_gekk", {0.4f, 0.9f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Amphibious acid-spitting Gekk.")),
	packUses(kMonsterBase),
	packPoint("monster_fixbot", {0.4f, 0.8f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying repair/welding drone.")),
	packUses(kMonsterBase),
	packPoint("monster_gladb", {1.0f, 0.3f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Phalanx-wielding Beta Class Gladiator.")),
	packUses(kMonsterBase),
	packPoint("monster_soldier_ripper", {0.9f, 0.4f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ion Ripper Strogg guard.")),
	packUses(kMonsterBase),
	packPoint("monster_soldier_hypergun", {0.9f, 0.5f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hyperblaster Strogg guard.")),
	packUses(kMonsterBase),
	packPoint("monster_soldier_lasergun", {0.9f, 0.3f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Beam-laser Strogg guard.")),
	packUses(kMonsterBase),
	packPoint("monster_boss5", {1.0f, 0.1f, 0.1f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Beta Class Super Tank boss.")),
	packUses(kMonsterBase),
	packPoint("weapon_boomer", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ion Ripper bouncing-bolt weapon.")),
	packPoint("weapon_phalanx", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Phalanx twin magma-slug cannon.")),
	packPoint("ammo_magslug", {0.8f, 0.6f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mag Slugs for the Phalanx.")),
	packPoint("ammo_trap", {0.8f, 0.3f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Food-cube black-hole Trap weapon.")),
	packPoint("item_quadfire", {1.0f, 0.6f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DualFire Damage power-up.")),
	packPoint("rotating_light", {1.0f, 0.4f, 0.1f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spinning alarm beacon light.")),
	packUses(kCommonTarget),
	packPoint("func_object_repair", {0.5f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target spark point repaired by Fixbots.")),
	packPoint("misc_nuke", {1.0f, 0.2f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map-clearing antimatter detonation.")),
	packUses(kCommonTarget),
};

constexpr PackEntityRow kQ2RogueMod[] = {
	packPoint("monster_stalker", {0.8f, 0.3f, 0.8f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceiling-crawling ambush Stalker.")),
	packUses(kMonsterBase),
	packPoint("monster_carrier", {1.0f, 0.2f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying Flyer-launching Carrier boss.")),
	packUses(kMonsterBase),
	packPoint("monster_daedalus", {0.9f, 0.4f, 0.3f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upgraded hovering Icarus variant.")),
	packUses(kMonsterBase),
	packPoint("monster_medic_commander", {0.9f, 0.3f, 0.5f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reinforcement-summoning Medic Commander.")),
	packUses(kMonsterBase),
	packPoint("monster_turret", {0.8f, 0.4f, 0.4f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall/ceiling automated turret.")),
	packUses(kMonsterBase),
	packPoint("monster_widow", {1.0f, 0.1f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Black Widow Guardian phase 1 boss.")),
	packUses(kMonsterBase),
	packPoint("monster_widow2", {1.0f, 0.0f, 0.3f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Black Widow arachnid phase 2 boss.")),
	packUses(kMonsterBase),
	packPoint("weapon_chainfist", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Melee Chainfist.")),
	packPoint("weapon_etf_rifle", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ETF Flechette Rifle.")),
	packPoint("weapon_proxlauncher", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Proximity Mine Launcher.")),
	packPoint("weapon_plasmabeam", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heatbeam continuous plasma weapon.")),
	packPoint("weapon_disintegrator", {0.8f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disruptor weapon.")),
	packPoint("ammo_flechettes", {0.8f, 0.6f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flechette darts for ETF Rifle.")),
	packPoint("ammo_prox", {0.8f, 0.6f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Proximity mines.")),
	packPoint("ammo_tesla", {0.3f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Throwable lightning Tesla mines.")),
	packPoint("ammo_nuke", {1.0f, 0.3f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Throwable antimatter nuke.")),
	packPoint("item_double", {1.0f, 0.5f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Double Damage power-up.")),
	packPoint("item_ir_goggles", {1.0f, 0.2f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Infrared thermal vision goggles.")),
	packPoint("item_sphere_defender", {0.3f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Orbiting Defender Sphere.")),
	packPoint("item_sphere_hunter", {1.0f, 0.3f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seeking Hunter Sphere.")),
	packPoint("item_sphere_vengeance", {0.8f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Retaliatory Vengeance Sphere.")),
	packPoint("hint_path", {0.7f, 0.7f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AI navigation hint node.")),
	packUses(kCommonTarget),
	packPoint("info_teleport_destination", {0.8f, 0.3f, 0.9f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination for trigger_teleport.")),
	packUses(kCommonTarget),
	packBrush("func_force_wall", {0.3f, 0.7f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Toggleable translucent energy force-field.")),
	packUses(kCommonTarget),
	packBrush("func_plat2", {0.0f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enhanced two-way Ground Zero elevator.")),
	packUses(kMoverBase),
	packBrush("func_door_secret2", {0.0f, 0.5f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-stage secret door.")),
	packUses(kMoverBase),
	packBrush("trigger_teleport", {0.7f, 0.3f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brush teleporter volume.")),
	packUses(kCommonTarget),
	packPoint("target_steam", {0.8f, 0.8f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scalding steam jet.")),
	packUses(kCommonTarget),
};

constexpr PackEntityRow kQ2CtfMod[] = {
	packPoint("info_player_team1", {1.0f, 0.2f, 0.2f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team CTF spawn point.")),
	packUses(kCommonTarget),
	packPoint("info_player_team2", {0.2f, 0.4f, 1.0f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team CTF spawn point.")),
	packUses(kCommonTarget),
	packPoint("item_flag_team1", {1.0f, 0.1f, 0.1f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team CTF flag.")),
	packPoint("item_flag_team2", {0.1f, 0.3f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team CTF flag.")),
	packPoint("item_tech1", {0.4f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disruptor Shield (Resistance) tech.")),
	packPoint("item_tech2", {1.0f, 0.3f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power Amplifier (Strength) tech.")),
	packPoint("item_tech3", {1.0f, 0.9f, 0.3f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Time Accel (Haste) tech.")),
	packPoint("item_tech4", {0.3f, 1.0f, 0.4f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "AutoDoc (Regeneration) tech.")),
	packPoint("misc_ctf_banner", {0.9f, 0.7f, 0.3f}, {{-4.0f, -4.0f, 0.0f}, {4.0f, 4.0f, 246.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large waving team banner.")),
	packPoint("misc_ctf_small_banner", {0.9f, 0.7f, 0.3f}, {{-4.0f, -4.0f, 0.0f}, {4.0f, 4.0f, 124.0f}}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Small waving team banner.")),
};

constexpr PackTagSpec kQ2MuffModeTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena Rooms"), LevelFilterTagMatch::ClassName, "info_player_arena,info_arena", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde Spawns & Logic"), LevelFilterTagMatch::ClassName, "horde_manager,info_horde_*,trigger_horde_spawn", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team / CTF Entities"), LevelFilterTagMatch::ClassName, "info_player_team*,item_flag_*,item_tech*,misc_ctf_*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jump Pads & Teleporters"), LevelFilterTagMatch::ClassName, "trigger_push,target_teleporter,misc_teleporter*", ""},
};

constexpr PackEntityRow kQ2RereleaseExtraMod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake II (2023) Re-release adds exponential/height fog, shadowlights, soundtrack, and compass POI keys.")),
	packKey("music", KType::Sound, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Music track filename.")),
	packKey("fog_density", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global exponential fog density.")),
	packKey("fog_color", KType::Color, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Global fog RGB colour.")),
	packKey("fog_sky_factor", KType::Real, "0.5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "How strongly global fog blends over the skybox (0 to 1).")),
	packKey("heightfog_falloff", KType::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Height fog vertical falloff rate.")),
	packKey("heightfog_density", KType::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Height fog base density.")),
	packKey("heightfog_start_color", KType::Color, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lower height fog RGB colour.")),
	packKey("heightfog_end_color", KType::Color, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upper height fog RGB colour.")),
	packKey("_bouncecolorscale", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SlopMap2/ericw-tools radiosity bounce saturation multiplier.")),
	packPoint("monster_arachnid", {1.0f, 0.2f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy railgun spider mech (Call of the Machine / Q2RE).")),
	packUses(kMonsterBase),
	packPoint("monster_guncmdr", {1.0f, 0.3f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy Gunner Commander firing flechettes and grenades.")),
	packUses(kMonsterBase),
	packPoint("monster_guardian", {1.0f, 0.2f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quadruped laser/blaster Guardian boss.")),
	packUses(kMonsterBase),
	packPoint("monster_shambler", {0.9f, 0.8f, 1.0f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dimension-crossing lightning Shambler.")),
	packUses(kMonsterBase),
	packPoint("target_autosave", {0.4f, 0.9f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers a clean checkpoint autosave.")),
	packUses(kCommonTarget),
	packPoint("target_poi", {0.3f, 0.9f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Compass point-of-interest marker for navigation trail.")),
	packKey("style", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "POI icon or priority style.")),
	packKey("image", KType::Texture, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Custom HUD compass icon image.")),
	packUses(kCommonTarget),
	packPoint("target_healthbar", {1.0f, 0.3f, 0.3f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shows a HUD boss health bar for targeted monsters.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boss title shown above the health bar.")),
	packUses(kCommonTarget),
	packPoint("target_camera", {0.6f, 0.7f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scripted camera viewpoint.")),
	packKey("wait", KType::Real, "5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seconds to hold camera view.")),
	packUses(kCommonTarget),
	packPoint("target_sky", {0.4f, 0.7f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Changes skybox texture or rotation when triggered.")),
	packKey("sky", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "New skybox prefix.")),
	packKey("skyrotate", KType::Real, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "New sky rotation speed in degrees/sec.")),
	packUses(kCommonTarget),
	packPoint("info_landmark", {0.3f, 0.9f, 0.8f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Relative coordinate anchor for seamless level transitions.")),
	packUses(kCommonTarget),
	packPoint("dynamic_light", {1.0f, 0.9f, 0.5f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "KEX real-time shadow-casting dynamic point or cone light.")),
	packKey("light", KType::Real, "300", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadowlight radius in units.")),
	packKey("_color", KType::Color, "1 1 1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light RGB colour.")),
	packKey("style", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadowlight projection type.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Point light")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cone spotlight")),
	packKey("cone_angle", KType::Real, "45", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spotlight cone angle in degrees.")),
	packFlag(0, "START_OFF", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts disabled until triggered.")),
	packUses(kCommonTarget),
	packPoint("misc_flare", {1.0f, 0.9f, 0.6f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Additive light flare sprite.")),
	packKey("radius", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Visual flare scale.")),
	packKey("rgba", KType::Color, "255 255 255", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flare tint colour.")),
	packKey("fade_start_dist", KType::Real, "96", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Distance where flare starts fading.")),
	packKey("fade_end_dist", KType::Real, "384", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Distance where flare fully fades.")),
	packBrush("func_eye", {0.9f, 0.4f, 0.7f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Animated organic tracking eye entity (Q2RE / Q2 64).")),
	packUses(kCommonTarget),
	packBrush("trigger_flashlight", {1.0f, 0.9f, 0.4f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Toggles or hints the player's Re-release flashlight.")),
	packKey("style", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flashlight trigger mode.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hint / toggle")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Force on")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Force off")),
	packBrush("trigger_fog", {0.5f, 0.7f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoothly blends level fog inside the volume.")),
	packKey("fog_density", KType::Real, "0.02", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target fog density.")),
	packKey("fog_color", KType::Color, "0.4 0.4 0.4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target fog RGB colour.")),
	packKey("delay", KType::Real, "1.0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blend transition duration in seconds.")),
	packBrush("trigger_safe_fall", {0.4f, 0.9f, 0.7f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prevents falling damage when landing inside.")),
	packBrush("func_spinning", {0.0f, 0.6f, 0.9f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Continuously spinning brush around any axis.")),
	packKey("avelocity", KType::Vector, "0 90 0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Angular velocity in degrees/sec (pitch yaw roll).")),
	packExtendPrefix("monster_,item_,weapon_,func_", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports Quake II (2023) Re-release scale, alpha, and co-op visibility keys.")),
	packKey("scale", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional visual scale multiplier.")),
	packKey("alpha", KType::Real, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional translucency override (0 to 1).")),
	packKey("coop_only", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "When 1, spawns only in co-op.")),
};

constexpr PackEntityRow kQ2CotmMod[] = {
	packUses(kQ2RereleaseExtraMod),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Call of the Machine (MG2) adds multi-unit hub progression and Strogg Disc tracking.")),
	packKey("hub_unit", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Call of the Machine campaign unit.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hub — Stroggos Entry")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser Factory")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ruined Earth")),
	packChoice("3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Temple of the Creator")),
	packChoice("4", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Data Mines")),
	packChoice("5", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waste Disposal")),
	packChoice("6", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Darkest Hour / Machine Core")),
	packPoint("item_key_strogg_disc", {1.0f, 0.8f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Call of the Machine Strogg Data Disc unlocking the final boss chamber.")),
	packUses(kItemBase),
};

constexpr PackEntityRow kQ264Mod[] = {
	packUses(kQ2RereleaseExtraMod),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake II 64 (Re-release) emphasises coloured dynamic lights, fog zones, and compact N64 progression.")),
	packKey("q264_lighting", KType::Boolean, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hints coloured N64-style lighting and flare setup.")),
	packPoint("misc_n64_teslacoil", {0.4f, 0.8f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake II 64 electrical arc hazard prop.")),
	packUses(kCommonTarget),
};

constexpr PackEntityRow kQ2MuffModeMod[] = {
	packUses(kQ2RereleaseExtraMod),
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Muff Mode (Q2RE) adds competitive/casual rulesets, multi-room Arena support, Horde config, and spawn-pad controls.")),
	packKey("no_dm_spawnpads", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disables deathmatch spawn pad decorations when set to 1.")),
	packKey("gametype", KType::Choices, "ffa", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Primary Muff Mode gametype recommendation for this map.")),
	packChoice("ffa", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Free For All (FFA)")),
	packChoice("duel", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "1v1 Duel")),
	packChoice("tdm", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team Deathmatch (TDM)")),
	packChoice("ctf", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Capture the Flag (CTF)")),
	packChoice("ca", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clan Arena (CA)")),
	packChoice("ra2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 2 (Multi-Room Arena)")),
	packChoice("ft", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Freeze Tag")),
	packChoice("horde", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde Mode")),
	packChoice("instagib", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Instagib")),
	packChoice("nadefest", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "NadeFest")),
	packChoice("redrover", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Rover")),
	packKey("ruleset", KType::Choices, "q2re", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default Muff Mode physics and weapon ruleset.")),
	packChoice("q2re", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake II Re-release (Native)")),
	packChoice("q2re_balanced", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Q2RE Balanced")),
	packChoice("q3a", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quake III Arena (Q3A)")),
	packChoice("classic", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Classic Quake / Quake Champions")),
	packKey("arena", KType::Integer, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default active arena room count for RA2/multi-arena maps.")),
	packKey("music_track", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional soundtrack override.")),
	// Arena Rooms & Multi-Room RA2 / CA / Red Rover / Practice
	packPoint("info_arena", {0.9f, 0.7f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Muff Mode / RA2 arena room metadata controller (defines room title, ruleset, and starting loadout).")),
	packNeeds("arena", KType::Integer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room number (1, 2, 3…).")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Human-readable room name shown in the Arena menu.")),
	packKey("gametype", KType::Choices, "ra2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Default mode for this arena room.")),
	packChoice("ra2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena")),
	packChoice("ca", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clan Arena")),
	packChoice("redrover", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Rover")),
	packChoice("practice", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Practice")),
	packKey("health", KType::Integer, "100", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starting player health in this arena room.")),
	packKey("armor", KType::Integer, "200", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starting player armour in this arena room.")),
	packPoint("info_player_arena", {0.2f, 0.9f, 0.6f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Muff Mode multi-room Arena spawn point (RA2, Clan Arena, Red Rover, Practice).")),
	packNeeds("arena", KType::Integer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room ID this spawn belongs to.")),
	packKey("team", KType::Choices, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional team assignment inside the arena room.")),
	packChoice("0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Any team")),
	packChoice("1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team")),
	packChoice("2", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team")),
	packUses(kCommonTarget),
	packPoint("info_player_spectator", {0.7f, 0.7f, 0.9f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dedicated spectator/intermission spawn point.")),
	packKey("arena", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional arena room ID for per-room spectator views.")),
	packUses(kCommonTarget),
	packPoint("info_eyecam", {0.5f, 0.8f, 1.0f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Muff Mode EyeCam spectator camera vantage point.")),
	packKey("arena", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional arena room ID.")),
	packUses(kCommonTarget),
	packExtend("info_player_intermission", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "In Muff Mode, set arena to provide a dedicated intermission camera per arena room.")),
	packKey("arena", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Optional arena room ID.")),
	// CTF, One-Flag & Q3A-ruleset items/powerups
	packPoint("item_flag_neutral", {0.9f, 0.9f, 0.9f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Neutral centre flag for One-Flag CTF / Harvester variants.")),
	packPoint("weapon_grapple", {0.4f, 0.9f, 0.6f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Muff Mode CTF / Arena grappling hook pickup.")),
	packPoint("item_haste", {1.0f, 0.9f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Haste fire-rate and movement speed power-up (Q3A ruleset).")),
	packPoint("item_regen", {0.3f, 1.0f, 0.5f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Regeneration health power-up (Q3A ruleset).")),
	packPoint("item_invisibility", {0.8f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invisibility power-up.")),
	// Horde Mode (Paril's Q2 Horde integration in Muff Mode)
	packPoint("horde_manager", {1.0f, 0.3f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Muff Mode Horde wave controller and lobby configuration.")),
	packKey("waves", KType::Integer, "10", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Number of waves before boss/cycle.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde arena subtitle.")),
	packPoint("info_horde_spawn", {1.0f, 0.4f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde monster wave spawn point.")),
	packKey("wave_min", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Minimum wave index to activate.")),
	packUses(kCommonTarget),
	packPoint("info_horde_boss", {1.0f, 0.1f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horde boss wave spawn point.")),
	packUses(kCommonTarget),
	packBrush("trigger_horde_spawn", {1.0f, 0.5f, 0.2f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zone triggering or gating a Horde spawn wave.")),
	packUses(kTriggerBase),
	// Q3A-style jump pad & teleporter helpers
	packBrush("trigger_push", {0.4f, 0.9f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional jump pad or push tunnel (target an info_notnull for ballistic Q3A arcs).")),
	packKey("speed", KType::Real, "1000", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Push velocity when not targeting a landing point.")),
	packFlag(0, "PUSH_ONCE", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Removes trigger after one push.")),
	packFlag(1, "PUSH_PLUS", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adds velocity instead of replacing.")),
	packFlag(2, "PUSH_SILENT", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses wind/jump-pad sound.")),
	packUses(kCommonTarget),
	packPoint("target_teleporter", {0.7f, 0.3f, 0.9f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggered teleporter sending activator to target destination.")),
	packUses(kCommonTarget),
	// Universal Muff Mode conditional spawning & arena keys across spawns, items, weapons, triggers, and teleporters
	packExtendPrefix("info_player_,item_,weapon_,ammo_,misc_teleporter,trigger_",
		QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supports Muff Mode conditional gametype and arena-room spawning keys.")),
	packKey("gametype", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Space-separated gametypes where this entity spawns (e.g. ffa duel tdm ctf ca ra2 horde).")),
	packKey("not_gametype", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Space-separated gametypes where this entity is suppressed.")),
	packKey("arena", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assigns this entity to a specific multi-room Arena index.")),
	packKey("notfree", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in Free For All.")),
	packKey("notteam", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in team modes.")),
	packKey("notduel", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in 1v1 Duel.")),
	packKey("notctf", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in Capture the Flag.")),
	packKey("notca", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in Clan Arena.")),
	packKey("nothorde", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in Horde Mode.")),
	packKey("notinsta", KType::Boolean, "0", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppresses entity in Instagib.")),
};

constexpr PackEntityRow kQ2Ra2Mod[] = {
	packExtend("worldspawn", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 2 supports multi-arena maps indexed by the arena key.")),
	packKey("arena", KType::Integer, "1", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Total number of arenas in the map.")),
	packPoint("info_arena", {0.9f, 0.7f, 0.2f}, kSmallBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 2 room metadata entity.")),
	packNeeds("arena", KType::Integer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room number.")),
	packKey("message", KType::String, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room name.")),
	packPoint("info_player_arena", {0.2f, 0.9f, 0.6f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 2 room spawn point.")),
	packNeeds("arena", KType::Integer, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arena room number.")),
	packUses(kCommonTarget),
	packExtendPrefix("info_player_,misc_teleporter", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Set arena to assign to a Rocket Arena 2 room.")),
	packKey("arena", KType::Integer, "", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket Arena 2 room number (1..N).")),
};

constexpr PackEntityRow kSinWagesMod[] = {
	packPoint("monster_mafia", {1.0f, 0.2f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gianni Manero syndicate mobster (Wages of Sin).")),
	packUses(kMonsterBase),
	packPoint("monster_mutant_elite", {0.5f, 0.9f, 0.3f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy enhanced U4 mutant.")),
	packUses(kMonsterBase),
	packPoint("monster_manero", {1.0f, 0.1f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gianni Manero boss enemy.")),
	packUses(kMonsterBase),
	packPoint("weapon_dual_pistols", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Twin high-rate syndicate pistols.")),
	packUses(kItemBase),
	packPoint("weapon_freezer", {0.4f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cryogenic Freeze Cannon.")),
	packUses(kItemBase),
};

constexpr PackEntityRow kQ2ActionQuake2Mod[] = {
	packPoint("info_player_team1", {1.0f, 0.2f, 0.2f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team 1 spawn point (Action Quake 2).")),
	packPoint("info_player_team2", {0.2f, 0.4f, 1.0f}, kPlayerBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Team 2 spawn point (Action Quake 2).")),
	packPoint("weapon_mp5", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MP5/10 submachine gun.")),
	packPoint("weapon_m4", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "M4 assault rifle.")),
	packPoint("weapon_sniper", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SSG 3000 sniper rifle.")),
	packPoint("weapon_m3", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "M3 Super 90 pump shotgun.")),
	packPoint("weapon_hc", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sawed-off Handcannon.")),
	packPoint("item_kevlar", {0.3f, 0.7f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kevlar vest.")),
	packPoint("item_laser", {1.0f, 0.2f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser sight attachment.")),
	packPoint("item_silencer", {0.6f, 0.6f, 0.7f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapon suppressor.")),
	packPoint("item_slippers", {0.4f, 0.9f, 0.6f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stealth slippers silencing footsteps.")),
};

constexpr PackEntityRow kQ2ZaeroMod[] = {
	packPoint("monster_handler", {0.9f, 0.3f, 0.2f}, kMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zaero hound handler.")),
	packUses(kMonsterBase),
	packPoint("monster_hound", {0.9f, 0.4f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cybernetic attack hound.")),
	packUses(kMonsterBase),
	packPoint("monster_sentien", {1.0f, 0.2f, 0.3f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shielded laser-firing Sentien.")),
	packUses(kMonsterBase),
	packPoint("monster_zboss", {1.0f, 0.1f, 0.2f}, kLargeMonsterBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zaero final boss.")),
	packUses(kMonsterBase),
	packPoint("weapon_flaregun", {1.0f, 0.6f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Illuminating flare gun.")),
	packPoint("weapon_sniper", {0.9f, 0.7f, 0.2f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zaero sniper rifle.")),
	packPoint("weapon_soniccannon", {0.4f, 0.8f, 1.0f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chargeable Sonic Cannon.")),
	packPoint("item_visor", {0.3f, 0.9f, 0.8f}, kItemBox, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tactical scanner visor.")),
	packBrush("func_barrier", {0.3f, 0.7f, 1.0f}, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Toggleable security laser barrier.")),
};

LevelGamePack makeQuake2DerivativePack(const QString& id, const QString& displayName, const QString& shortName, int year,
	const QString& developer, const QString& description, const QString& gameKey, const QString& baseDir, const QStringList& expected,
	const QString& headerName)
{
	LevelGamePack pack;
	pack.id = id;
	pack.displayName = displayName;
	pack.shortName = shortName;
	pack.engineFamily = GameEngineFamily::IdTech2;
	pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "idTech 2 (Quake II Engine)");
	pack.releaseYear = year;
	pack.developer = developer;
	pack.description = description;
	pack.gameKey = gameKey;
	pack.baseGameDirectory = baseDir;
	pack.expectedPackages = expected;
	pack.mapFormat = LevelMapFormat::QuakeMap;
	pack.defaultDialect = LevelPackMapDialect::Quake2Standard;
	pack.supportedDialects = {LevelPackMapDialect::Quake2Standard, LevelPackMapDialect::Quake2Valve220};
	pack.paletteId = QStringLiteral("quake2");
	pack.softBoundsExtent = 4096.0;
	pack.playerHull = {{-16.0, -16.0, -24.0}, {16.0, 16.0, 32.0}, 22.0};
	pack.materials = {
		QStringLiteral("e1u1/wall1_1"), QStringLiteral("e1u1/floor1_1"), QStringLiteral("e1u1/ceil1_1"),
		QStringLiteral("e1u1/skip"), QStringLiteral("e1u1/clip"), QStringLiteral("e1u1/clip"),
		QStringLiteral("e1u1/clip"), QStringLiteral("e1u1/trigger"), QStringLiteral("e1u1/skip"),
		QStringLiteral("e1u1/hint"), QStringLiteral("e1u1/skip"), QString(), QStringLiteral("e1u1/sky1"), 1.0,
	};
	pack.compiler = {QStringLiteral("slopmap2"), {QStringLiteral("-q2bsp")}, QStringLiteral("-q2bsp"), QStringLiteral("pak"), QStringLiteral("+set game")};
	pack.defaultPlayerStartClass = QStringLiteral("info_player_start");
	pack.mapHeaderComment = QStringLiteral("// Game: %1\n").arg(headerName);
	pack.filterTags = makePackFilterTags(kQuake2Tags, QStringLiteral("builtin:") + id);
	pack.surfaceFlags = levelFaceFlagNames(LevelFaceFlagGame::Quake2, LevelFaceFlagWord::Surface);
	pack.contentFlags = levelFaceFlagNames(LevelFaceFlagGame::Quake2, LevelFaceFlagWord::Content);
	return pack;
}

} // namespace

void appendIdTech2GamePacks(QVector<LevelGamePack>* games)
{
	// 1. Quake
	{
		LevelGamePack pack;
		pack.id = QStringLiteral("quake");
		pack.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Quake");
		pack.shortName = QCoreApplication::translate("SlopStudioGamePacks", "Quake");
		pack.engineFamily = GameEngineFamily::IdTech2;
		pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "Quake Engine (idTech 2)");
		pack.releaseYear = 1996;
		pack.developer = QStringLiteral("id Software");
		pack.description = QCoreApplication::translate("SlopStudioGamePacks", "Original Quake (id1) with the complete stock 1.06 entity catalogue, SlopMap2/ericw-tools compiler classes, Valve 220 support, and smart filter tags.");
		pack.gameKey = QStringLiteral("quake");
		pack.baseGameDirectory = QStringLiteral("id1");
		pack.expectedPackages = {QStringLiteral("id1/pak0.pak"), QStringLiteral("id1/pak1.pak")};
		pack.mapFormat = LevelMapFormat::QuakeMap;
		pack.defaultDialect = LevelPackMapDialect::QuakeValve220;
		pack.supportedDialects = {LevelPackMapDialect::QuakeValve220, LevelPackMapDialect::QuakeStandard};
		pack.paletteId = QStringLiteral("quake");
		pack.softBoundsExtent = 4096.0;
		pack.playerHull = {{-16.0, -16.0, -24.0}, {16.0, 16.0, 32.0}, 22.0};
		pack.materials = {
			QStringLiteral("WALL"), QStringLiteral("WALL"), QStringLiteral("WALL"),
			QStringLiteral("skip"), QStringLiteral("clip"), QStringLiteral("clip"),
			QStringLiteral("clip"), QStringLiteral("trigger"), QStringLiteral("skip"),
			QStringLiteral("hint"), QStringLiteral("skip"), QString(), QStringLiteral("sky1"), 1.0,
		};
		pack.compiler = {QStringLiteral("slopmap2"), {QStringLiteral("-bsp2")}, QStringLiteral("-bsp2"), QStringLiteral("pak"), QStringLiteral("-game")};
		pack.defaultPlayerStartClass = QStringLiteral("info_player_start");
		pack.mapHeaderComment = QStringLiteral("// Game: Quake\n");
		pack.filterTags = makePackFilterTags(kQuakeTags, QStringLiteral("builtin:quake"));
		games->push_back(std::move(pack));
	}

	// 2. Hexen II
	{
		LevelGamePack pack;
		pack.id = QStringLiteral("hexen2");
		pack.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Hexen II");
		pack.shortName = QCoreApplication::translate("SlopStudioGamePacks", "Hexen II");
		pack.engineFamily = GameEngineFamily::IdTech2;
		pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "Quake Engine (Hexen II)");
		pack.releaseYear = 1997;
		pack.developer = QStringLiteral("Raven Software");
		pack.description = QCoreApplication::translate("SlopStudioGamePacks", "Hub-based dark fantasy Quake-engine sequel with destructibles, pushable puzzles, class weapons, and SlopMap2 -hexen2 compilation.");
		pack.gameKey = QStringLiteral("hexen2");
		pack.baseGameDirectory = QStringLiteral("data1");
		pack.expectedPackages = {QStringLiteral("data1/pak0.pak"), QStringLiteral("data1/pak1.pak")};
		pack.mapFormat = LevelMapFormat::QuakeMap;
		pack.defaultDialect = LevelPackMapDialect::QuakeStandard;
		pack.supportedDialects = {LevelPackMapDialect::QuakeStandard, LevelPackMapDialect::QuakeValve220};
		pack.paletteId = QStringLiteral("quake");
		pack.softBoundsExtent = 4096.0;
		pack.playerHull = {{-16.0, -16.0, 0.0}, {16.0, 16.0, 56.0}, 44.0};
		pack.materials = {
			QStringLiteral("WALL"), QStringLiteral("WALL"), QStringLiteral("WALL"),
			QStringLiteral("skip"), QStringLiteral("clip"), QStringLiteral("clip"),
			QStringLiteral("clip"), QStringLiteral("trigger"), QStringLiteral("skip"),
			QStringLiteral("hint"), QStringLiteral("skip"), QString(), QStringLiteral("sky1"), 1.0,
		};
		pack.compiler = {QStringLiteral("slopmap2"), {QStringLiteral("-hexen2")}, QStringLiteral("-hexen2"), QStringLiteral("pak"), QStringLiteral("-game")};
		pack.defaultPlayerStartClass = QStringLiteral("info_player_start");
		pack.mapHeaderComment = QStringLiteral("// Game: Hexen 2\n");
		pack.filterTags = makePackFilterTags(kQuakeTags, QStringLiteral("builtin:hexen2"));
		games->push_back(std::move(pack));
	}

	// 3. Half-Life (GoldSrc)
	{
		LevelGamePack pack;
		pack.id = QStringLiteral("halflife");
		pack.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Half-Life (GoldSrc)");
		pack.shortName = QCoreApplication::translate("SlopStudioGamePacks", "Half-Life");
		pack.engineFamily = GameEngineFamily::IdTech2;
		pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "GoldSrc (Quake-derived idTech 2)");
		pack.releaseYear = 1998;
		pack.developer = QStringLiteral("Valve");
		pack.description = QCoreApplication::translate("SlopStudioGamePacks", "Half-Life Valve 220 map format, WAD3 textures, scripted sequences, multi_manager logic, and SlopMap2 -hlbsp support.");
		pack.gameKey = QStringLiteral("halflife");
		pack.baseGameDirectory = QStringLiteral("valve");
		pack.expectedPackages = {QStringLiteral("valve/halflife.wad"), QStringLiteral("valve/pak0.pak")};
		pack.mapFormat = LevelMapFormat::QuakeMap;
		pack.defaultDialect = LevelPackMapDialect::QuakeValve220;
		pack.supportedDialects = {LevelPackMapDialect::QuakeValve220};
		pack.softBoundsExtent = 4096.0;
		pack.playerHull = {{-16.0, -16.0, -36.0}, {16.0, 16.0, 36.0}, 28.0};
		pack.materials = {
			QStringLiteral("C1A0_W1"), QStringLiteral("C1A0_FLR1"), QStringLiteral("C1A0_CEIL1"),
			QStringLiteral("NULL"), QStringLiteral("CLIP"), QStringLiteral("CLIP"),
			QStringLiteral("CLIP"), QStringLiteral("AAATRIGGER"), QStringLiteral("SKIP"),
			QStringLiteral("HINT"), QStringLiteral("NULL"), QString(), QStringLiteral("SKY"), 1.0,
		};
		pack.compiler = {QStringLiteral("slopmap2"), {QStringLiteral("-hlbsp")}, QStringLiteral("-hlbsp"), QStringLiteral("wad"), QStringLiteral("-game")};
		pack.defaultPlayerStartClass = QStringLiteral("info_player_start");
		pack.mapHeaderComment = QStringLiteral("// Game: Half-Life\n");
		pack.filterTags = makePackFilterTags(kHalfLifeTags, QStringLiteral("builtin:halflife"));
		games->push_back(std::move(pack));
	}

	// 4. Quake II
	{
		LevelGamePack pack = makeQuake2DerivativePack(QStringLiteral("quake2"),
			QCoreApplication::translate("SlopStudioGamePacks", "Quake II"),
			QCoreApplication::translate("SlopStudioGamePacks", "Quake II"),
			1997,
			QStringLiteral("id Software"),
			QCoreApplication::translate("SlopStudioGamePacks", "Quake II (baseq2) with the complete stock 3.19 entity catalogue, WAL materials, surface/content face flags, and SlopMap2 -q2bsp builds."),
			QStringLiteral("quake2"),
			QStringLiteral("baseq2"),
			{QStringLiteral("baseq2/pak0.pak"), QStringLiteral("baseq2/pak1.pak"), QStringLiteral("baseq2/pak2.pak")},
			QStringLiteral("Quake 2"));
		pack.mapHeaderComment = QString::fromLatin1(kQuake2MapTargetHeader);
		games->push_back(std::move(pack));
	}

	// 5. Heretic II
	games->push_back(makeQuake2DerivativePack(QStringLiteral("heretic2"),
		QCoreApplication::translate("SlopStudioGamePacks", "Heretic II"),
		QCoreApplication::translate("SlopStudioGamePacks", "Heretic II"),
		1998,
		QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Third-person fantasy action adventure on the Quake II engine with .m8/.m32 textures, FM models, and Corvus's spell and monster roster."),
		QStringLiteral("heretic2"),
		QStringLiteral("base"),
		{QStringLiteral("base/htic2-0.pak")},
		QStringLiteral("Heretic 2")));

	// 6. SiN
	games->push_back(makeQuake2DerivativePack(QStringLiteral("sin"),
		QCoreApplication::translate("SlopStudioGamePacks", "SiN"),
		QCoreApplication::translate("SlopStudioGamePacks", "SiN"),
		1998,
		QStringLiteral("Ritual Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Cyberpunk Quake II-engine shooter featuring .swl textures, interactive computers, ladders, and SinTEK enemies."),
		QStringLiteral("sin"),
		QStringLiteral("base"),
		{QStringLiteral("base/pak0.sin")},
		QStringLiteral("SiN")));

	// 7. Kingpin: Life of Crime
	games->push_back(makeQuake2DerivativePack(QStringLiteral("kingpin"),
		QCoreApplication::translate("SlopStudioGamePacks", "Kingpin: Life of Crime"),
		QCoreApplication::translate("SlopStudioGamePacks", "Kingpin"),
		1999,
		QStringLiteral("Xatrix Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Noir gangland Quake II-engine shooter with cast_* NPCs, Bagman cash vaults, and custom material surface flags."),
		QStringLiteral("kingpin"),
		QStringLiteral("main"),
		{QStringLiteral("main/pak0.pak")},
		QStringLiteral("Kingpin")));

	// 8. Daikatana
	games->push_back(makeQuake2DerivativePack(QStringLiteral("daikatana"),
		QCoreApplication::translate("SlopStudioGamePacks", "Daikatana"),
		QCoreApplication::translate("SlopStudioGamePacks", "Daikatana"),
		2000,
		QStringLiteral("Ion Storm"),
		QCoreApplication::translate("SlopStudioGamePacks", "Time-travelling four-era Quake II-engine shooter with AI sidekick starts, node navigation, and multi-era monsters."),
		QStringLiteral("daikatana"),
		QStringLiteral("data"),
		{QStringLiteral("data/pak1.pak")},
		QStringLiteral("Daikatana")));

	// 9. Soldier of Fortune
	games->push_back(makeQuake2DerivativePack(QStringLiteral("sof"),
		QCoreApplication::translate("SlopStudioGamePacks", "Soldier of Fortune"),
		QCoreApplication::translate("SlopStudioGamePacks", "SoF"),
		2000,
		QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Ghoul-powered military shooter on the Quake II engine with regional enemy rosters and tactical weapons."),
		QStringLiteral("sof"),
		QStringLiteral("base"),
		{QStringLiteral("base/pak0.pak")},
		QStringLiteral("Soldier of Fortune")));
}

void appendIdTech2ModPacks(QVector<LevelModPack>* mods)
{
	const auto addMod = [mods](const QString& id, const QString& name, const QString& shortName, const QStringList& parents,
							   const QString& modDir, int year, const QString& author, const QString& desc,
							   const QStringList& extraPkgs = {}, const QStringList& extraArgs = {}) {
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
		mod.compilerExtraArguments = extraArgs;
		mods->push_back(std::move(mod));
	};

	// Quake mods
	addMod(QStringLiteral("mod-quake-hipnotic"),
		QCoreApplication::translate("SlopStudioGamePacks", "Scourge of Armagon (Mission Pack 1)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Hipnotic"),
		{QStringLiteral("quake")}, QStringLiteral("hipnotic"), 1997, QStringLiteral("Hipnotic Interactive"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Quake Mission Pack 1 adding rotating brush entities, Mjolnir, Laser Cannon, Proximity Gun, Gremlin, Centroid, and Armagon."),
		{QStringLiteral("hipnotic/pak0.pak")});

	addMod(QStringLiteral("mod-quake-rogue"),
		QCoreApplication::translate("SlopStudioGamePacks", "Dissolution of Eternity (Mission Pack 2)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Rogue"),
		{QStringLiteral("quake")}, QStringLiteral("rogue"), 1997, QStringLiteral("Rogue Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Quake Mission Pack 2 adding alternate ammo types, Power Shield, Anti-Grav Belt, Wrath, Overlord, Dragon, and CTF flags."),
		{QStringLiteral("rogue/pak0.pak")});

	addMod(QStringLiteral("mod-quake-ad"),
		QCoreApplication::translate("SlopStudioGamePacks", "Arcane Dimensions"),
		QStringLiteral("AD"),
		{QStringLiteral("quake")}, QStringLiteral("ad"), 2015, QCoreApplication::translate("SlopStudioGamePacks", "SimonOC & AD Contributors"),
		QCoreApplication::translate("SlopStudioGamePacks", "Flagship Quake mapping mod adding 20+ monsters, upgraded weapons, breakables, particles, lore books, ladders, entity-state triggers, and fog/sky worldspawn keys."),
		{}, {QStringLiteral("-bsp2")});

	addMod(QStringLiteral("mod-quake-copper"),
		QCoreApplication::translate("SlopStudioGamePacks", "Copper"),
		QCoreApplication::translate("SlopStudioGamePacks", "Copper"),
		{QStringLiteral("quake")}, QStringLiteral("copper"), 2019, QStringLiteral("Lunaran & Scampie"),
		QCoreApplication::translate("SlopStudioGamePacks", "Refined vanilla-feel Quake mod adding target_* logic entities, trigger_timer, func_void, func_bobbing, autosaves, and clean gameplay tuning."));

	addMod(QStringLiteral("mod-quake-alkaline"),
		QCoreApplication::translate("SlopStudioGamePacks", "Alkaline"),
		QCoreApplication::translate("SlopStudioGamePacks", "Alkaline"),
		{QStringLiteral("quake")}, QStringLiteral("alkaline"), 2021, QCoreApplication::translate("SlopStudioGamePacks", "Alkaline Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Sci-fi base-themed Quake mapping mod adding Enforcer variants, turrets, drones, Plasma Gun, Flak Cannon, forcefields, and breakables."),
		{}, {QStringLiteral("-bsp2")});

	addMod(QStringLiteral("mod-quake-quoth"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quoth"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quoth"),
		{QStringLiteral("quake")}, QStringLiteral("quoth"), 2005, QStringLiteral("Kell & Necros"),
		QCoreApplication::translate("SlopStudioGamePacks", "Classic Quake mapping expansion introducing the Drole, Gaunt, Gug, Polyp, Vermis, Plasma Lance, and Trinity power-ups."));

	addMod(QStringLiteral("mod-quake-ctf"),
		QCoreApplication::translate("SlopStudioGamePacks", "ThreeWave Quake CTF / QuakeWorld"),
		QStringLiteral("CTF"),
		{QStringLiteral("quake")}, QStringLiteral("ctf"), 1996, QStringLiteral("David 'Zoid' Kirsch"),
		QCoreApplication::translate("SlopStudioGamePacks", "Classic Capture the Flag mod adding red/blue flags, team spawns, grappling-hook arenas, and the four Power Runes."));

	addMod(QStringLiteral("mod-quake-tf"),
		QCoreApplication::translate("SlopStudioGamePacks", "Team Fortress (Quake)"),
		QStringLiteral("TF"),
		{QStringLiteral("quake")}, QStringLiteral("fortress"), 1996, QStringLiteral("Robin Walker, John Cook & Ian Caughley"),
		QCoreApplication::translate("SlopStudioGamePacks", "Class-based team warfare mod adding info_tfdetect, info_tfgoal, item_tfgoal, and team spawn entities."));

	addMod(QStringLiteral("mod-quake-rerelease"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake (2021) Re-release (KEX)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Q1 Re-release"),
		{QStringLiteral("quake")}, QStringLiteral("rerelease"), 2021, QStringLiteral("Nightdive Studios / id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "2021 Quake KEX Re-release adding native fog, dynamic lights, ambient_generic, bobbing/exploding brushes, bot navigation nodes, Horde Mode, and BSP2 map support."),
		{QStringLiteral("rerelease/id1/pak0.pak")}, {QStringLiteral("-bsp2")});
	mods->last().extraFilterTags = makePackFilterTags(kQuakeRereleaseTags, QStringLiteral("builtin:mod-quake-rerelease"));

	addMod(QStringLiteral("mod-quake-mg1"),
		QCoreApplication::translate("SlopStudioGamePacks", "Dimension of the Machine (MG1)"),
		QCoreApplication::translate("SlopStudioGamePacks", "DotM (MG1)"),
		{QStringLiteral("quake")}, QStringLiteral("mg1"), 2021, QStringLiteral("MachineGames"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official 2021 Quake Re-release expansion adding multi-realm hub portals (hub_trigger_changelevel), Horde Mode arenas (horde1–horde7), KEX fog/dynamic lights, and BSP2 maps."),
		{QStringLiteral("mg1/pak0.pak")}, {QStringLiteral("-bsp2")});
	mods->last().extraFilterTags = makePackFilterTags(kQuakeRereleaseTags, QStringLiteral("builtin:mod-quake-mg1"));

	addMod(QStringLiteral("mod-quake-dopa"),
		QCoreApplication::translate("SlopStudioGamePacks", "Dimension of the Past (Episode 5)"),
		QStringLiteral("DoPA"),
		{QStringLiteral("quake")}, QStringLiteral("dopa"), 2016, QStringLiteral("MachineGames"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official 20th-anniversary Episode 5 (e5m1–e5end) for Quake with fog, skybox, breakable, and BSP2 map support."),
		{QStringLiteral("dopa/pak0.pak")}, {QStringLiteral("-bsp2")});

	addMod(QStringLiteral("mod-quake-progsdump"),
		QCoreApplication::translate("SlopStudioGamePacks", "progs_dump (Quake Mapping Kit)"),
		QStringLiteral("progs_dump"),
		{QStringLiteral("quake")}, QStringLiteral("progs_dump"), 2020, QCoreApplication::translate("SlopStudioGamePacks", "Dumptruck_ds & Quake Mapping Community"),
		QCoreApplication::translate("SlopStudioGamePacks", "Widely used vanilla-friendly Quake mapping kit adding breakables, bobbing/falling brushes, custom keys, static models, heal/ladder triggers, and Ogre Marksmen."),
		{}, {QStringLiteral("-bsp2")});

	// Hexen II mods
	addMod(QStringLiteral("mod-hexen2-portals"),
		QCoreApplication::translate("SlopStudioGamePacks", "Hexen II: Portal of Praevus"),
		QCoreApplication::translate("SlopStudioGamePacks", "Portal of Praevus"),
		{QStringLiteral("hexen2")}, QStringLiteral("portals"), 1998, QStringLiteral("Raven Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Hexen II expansion adding the Demoness player class, Tibet and Blackmarsh hubs, Yakman, Pentacles, Snow/Ice Golems, and snowfall weather volumes."),
		{QStringLiteral("portals/pak3.pak")});

	// Half-Life mods
	addMod(QStringLiteral("mod-hl-cstrike"),
		QCoreApplication::translate("SlopStudioGamePacks", "Counter-Strike 1.6"),
		QStringLiteral("CS 1.6"),
		{QStringLiteral("halflife")}, QStringLiteral("cstrike"), 1999, QStringLiteral("Minh Le, Jess Cliffe & Valve"),
		QCoreApplication::translate("SlopStudioGamePacks", "Tactical shooter total conversion adding bomb targets, buyzones, hostage rescue, VIP zones, hostages, and armoury pickups."));

	addMod(QStringLiteral("mod-hl-tfc"),
		QCoreApplication::translate("SlopStudioGamePacks", "Team Fortress Classic"),
		QStringLiteral("TFC"),
		{QStringLiteral("halflife")}, QStringLiteral("tfc"), 1999, QStringLiteral("Valve"),
		QCoreApplication::translate("SlopStudioGamePacks", "GoldSrc Team Fortress adding TF goals, team spawns, func_nobuild, func_nogrenades, and detpack triggers."));

	addMod(QStringLiteral("mod-hl-dod"),
		QCoreApplication::translate("SlopStudioGamePacks", "Day of Defeat"),
		QStringLiteral("DoD"),
		{QStringLiteral("halflife")}, QStringLiteral("dod"), 2001, QStringLiteral("Day of Defeat Team / Valve"),
		QCoreApplication::translate("SlopStudioGamePacks", "WWII team shooter adding Allied/Axis spawns, control points, capture areas, and mortar fields."));

	addMod(QStringLiteral("mod-hl-opfor"),
		QCoreApplication::translate("SlopStudioGamePacks", "Half-Life: Opposing Force"),
		QStringLiteral("OpFor"),
		{QStringLiteral("halflife")}, QStringLiteral("gearbox"), 1999, QStringLiteral("Gearbox Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Half-Life expansion adding Race X enemies, allied HECU squadmates, Displacer, Shock Roach, and Spore Launcher."));

	addMod(QStringLiteral("mod-hl-bshift"),
		QCoreApplication::translate("SlopStudioGamePacks", "Half-Life: Blue Shift"),
		QStringLiteral("Blue Shift"),
		{QStringLiteral("halflife")}, QStringLiteral("bshift"), 2001, QStringLiteral("Gearbox Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Half-Life expansion following Barney Calhoun with Dr. Rosenberg, Otis, Chumtoad, and focal-point teleporter entities."));

	addMod(QStringLiteral("mod-hl-dmc"),
		QCoreApplication::translate("SlopStudioGamePacks", "Deathmatch Classic"),
		QStringLiteral("DMC"),
		{QStringLiteral("halflife")}, QStringLiteral("dmc"), 2001, QStringLiteral("Valve"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Valve GoldSrc tribute to Quake deathmatch with classic Quake weapons, armours, Quad/Pentagram artifacts, and jump-pad push volumes."));

	addMod(QStringLiteral("mod-hl-sven"),
		QCoreApplication::translate("SlopStudioGamePacks", "Sven Co-op"),
		QStringLiteral("Sven Co-op"),
		{QStringLiteral("halflife")}, QStringLiteral("svencoop"), 1999, QStringLiteral("Sven Co-op Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Cooperative Half-Life expansion adding squadmakers, AngelScript triggers, inventory items, and co-op weapons."));

	// Quake II mods
	addMod(QStringLiteral("mod-q2-xatrix"),
		QCoreApplication::translate("SlopStudioGamePacks", "The Reckoning (Mission Pack 1)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Xatrix"),
		{QStringLiteral("quake2")}, QStringLiteral("xatrix"), 1998, QStringLiteral("Xatrix Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Quake II Mission Pack 1 adding Ion Ripper, Phalanx, Trap, DualFire, Gekk, Fixbot, and Beta Class Strogg."),
		{QStringLiteral("xatrix/pak0.pak")});

	addMod(QStringLiteral("mod-q2-rogue"),
		QCoreApplication::translate("SlopStudioGamePacks", "Ground Zero (Mission Pack 2)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Rogue"),
		{QStringLiteral("quake2")}, QStringLiteral("rogue"), 1998, QStringLiteral("Rogue Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Quake II Mission Pack 2 adding ETF Rifle, Proximity Launcher, Plasma Beam, Tesla mines, Stalker, Carrier, Widow, and force walls."),
		{QStringLiteral("rogue/pak0.pak")});

	addMod(QStringLiteral("mod-q2-ctf"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake II ThreeWave CTF"),
		QStringLiteral("Q2 CTF"),
		{QStringLiteral("quake2")}, QStringLiteral("ctf"), 1998, QStringLiteral("id Software / ThreeWave"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Quake II Capture the Flag adding team spawns, flags, tech runes, and team banners."),
		{QStringLiteral("ctf/pak0.pak")});

	addMod(QStringLiteral("mod-q2-rerelease"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake II (2023) Re-release (KEX)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Q2RE"),
		{QStringLiteral("quake2")}, QStringLiteral("rerelease"), 2023, QStringLiteral("Nightdive Studios / id Software"),
		QCoreApplication::translate("SlopStudioGamePacks", "Unified Quake II Re-release DLL merging baseq2, Xatrix, Rogue, and CTF with compass POIs, dynamic shadowlights, height fog, flares, flashlight triggers, and Qbism BSP support."),
		{}, {QStringLiteral("-qbism")});

	addMod(QStringLiteral("mod-q2-cotm"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake II: Call of the Machine (MG2)"),
		QCoreApplication::translate("SlopStudioGamePacks", "CotM"),
		{QStringLiteral("quake2")}, QStringLiteral("mg2"), 2023, QStringLiteral("MachineGames / Nightdive Studios"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official 2023 Quake II Re-release campaign expansion with Arachnid, Gunner Commander, Guardian, Shambler, hub units, Strogg Data Discs, and full Q2RE entity support."),
		{}, {QStringLiteral("-qbism")});

	addMod(QStringLiteral("mod-q2-64"),
		QCoreApplication::translate("SlopStudioGamePacks", "Quake II 64 (Re-release)"),
		QStringLiteral("Q2 64"),
		{QStringLiteral("quake2")}, QStringLiteral("q264"), 1999, QStringLiteral("Midway / Nightdive Studios"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official Quake II 64 campaign bundled in Q2RE with coloured dynamic lights, fog transitions, organic eye entities, and Tesla coil props."),
		{}, {QStringLiteral("-qbism")});

	addMod(QStringLiteral("mod-q2-muffmode"),
		QCoreApplication::translate("SlopStudioGamePacks", "Muff Mode (Q2RE)"),
		QStringLiteral("Muff Mode"),
		{QStringLiteral("quake2")}, QStringLiteral("muffmode"), 2024, QStringLiteral("DarkMatter Productions (themuffinator & ozy)"),
		QCoreApplication::translate("SlopStudioGamePacks", "Enhanced Quake II Re-release multiplayer mod supporting Duel, TDM, CTF, Clan Arena, multi-room Rocket Arena (RA2), Horde, Instagib, NadeFest, EyeCam, Q2RE/Q3A/Classic rulesets, and conditional entity spawning."),
		{}, {QStringLiteral("-qbism")});
	mods->last().extraFilterTags = makePackFilterTags(kQ2MuffModeTags, QStringLiteral("builtin:mod-q2-muffmode"));

	addMod(QStringLiteral("mod-q2-ra2"),
		QCoreApplication::translate("SlopStudioGamePacks", "Rocket Arena 2"),
		QStringLiteral("RA2"),
		{QStringLiteral("quake2")}, QStringLiteral("arena"), 1998, QStringLiteral("David Wright"),
		QCoreApplication::translate("SlopStudioGamePacks", "Classic multi-room arena mod adding info_arena, info_player_arena, and per-room arena indexing across spawns and teleporters."));

	addMod(QStringLiteral("mod-q2-aq2"),
		QCoreApplication::translate("SlopStudioGamePacks", "Action Quake 2"),
		QStringLiteral("AQ2"),
		{QStringLiteral("quake2")}, QStringLiteral("action"), 1998, QStringLiteral("The A-Team"),
		QCoreApplication::translate("SlopStudioGamePacks", "Action-movie tactical Quake II mod adding realistic firearms, Kevlar, laser sights, silencers, and team spawns."));

	addMod(QStringLiteral("mod-q2-zaero"),
		QCoreApplication::translate("SlopStudioGamePacks", "Zaero for Quake II"),
		QStringLiteral("Zaero"),
		{QStringLiteral("quake2")}, QStringLiteral("zaero"), 1998, QStringLiteral("Team Evolve"),
		QCoreApplication::translate("SlopStudioGamePacks", "Commercial Quake II add-on introducing the Sonic Cannon, Flare Gun, Sniper Rifle, Visor, Sentien, Hound, and security barriers."));

	// SiN mods
	addMod(QStringLiteral("mod-sin-wages"),
		QCoreApplication::translate("SlopStudioGamePacks", "SiN: Wages of Sin"),
		QCoreApplication::translate("SlopStudioGamePacks", "Wages of Sin"),
		{QStringLiteral("sin")}, QStringLiteral("wages"), 1999, QStringLiteral("2015 Inc. / Ritual Entertainment"),
		QCoreApplication::translate("SlopStudioGamePacks", "Official SiN expansion pack adding Gianni Manero's syndicate mobsters, elite U4 mutants, dual pistols, and the Freeze Cannon."),
		{QStringLiteral("wages/pak0.sin")});
}

bool buildIdTech2GameEntities(const QString& gamePackId, EntityDefinitionCatalogue* out)
{
	if (!out) {
		return false;
	}
	if (gamePackId == QStringLiteral("quake")) {
		*out = builtinEntityDefinitions(BuiltinEntityGame::Quake);
		return true;
	}
	if (gamePackId == QStringLiteral("quake2")) {
		*out = builtinEntityDefinitions(BuiltinEntityGame::Quake2);
		return true;
	}
	if (gamePackId == QStringLiteral("hexen2")) {
		applyPackEntityRows(out, kHexen2Entities, QStringLiteral("builtin:hexen2"));
		return true;
	}
	if (gamePackId == QStringLiteral("halflife")) {
		applyPackEntityRows(out, kHalfLifeEntities, QStringLiteral("builtin:halflife"));
		return true;
	}
	// Quake II-engine licensed games inherit Quake II's shared world/mover/trigger/light
	// primitives and layer their game-specific roster on top.
	if (gamePackId == QStringLiteral("heretic2")) {
		*out = builtinEntityDefinitions(BuiltinEntityGame::Quake2);
		applyPackEntityRows(out, kHeretic2ExtraEntities, QStringLiteral("builtin:heretic2"));
		return true;
	}
	if (gamePackId == QStringLiteral("sin")) {
		*out = builtinEntityDefinitions(BuiltinEntityGame::Quake2);
		applyPackEntityRows(out, kSinExtraEntities, QStringLiteral("builtin:sin"));
		return true;
	}
	if (gamePackId == QStringLiteral("kingpin")) {
		*out = builtinEntityDefinitions(BuiltinEntityGame::Quake2);
		applyPackEntityRows(out, kKingpinExtraEntities, QStringLiteral("builtin:kingpin"));
		return true;
	}
	if (gamePackId == QStringLiteral("daikatana")) {
		*out = builtinEntityDefinitions(BuiltinEntityGame::Quake2);
		applyPackEntityRows(out, kDaikatanaExtraEntities, QStringLiteral("builtin:daikatana"));
		return true;
	}
	if (gamePackId == QStringLiteral("sof")) {
		*out = builtinEntityDefinitions(BuiltinEntityGame::Quake2);
		applyPackEntityRows(out, kSofExtraEntities, QStringLiteral("builtin:sof"));
		return true;
	}
	return false;
}

bool applyIdTech2ModEntities(const QString& modPackId, EntityDefinitionCatalogue* into)
{
	if (!into) {
		return false;
	}
	const QString source = QStringLiteral("builtin:") + modPackId;
	if (modPackId == QStringLiteral("mod-quake-hipnotic")) {
		applyPackEntityRows(into, kQuakeHipnoticMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-rogue")) {
		applyPackEntityRows(into, kQuakeRogueMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-ad")) {
		applyPackEntityRows(into, kQuakeArcaneDimensionsMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-copper")) {
		applyPackEntityRows(into, kQuakeCopperMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-alkaline")) {
		applyPackEntityRows(into, kQuakeAlkalineMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-quoth")) {
		applyPackEntityRows(into, kQuakeQuothMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-ctf")) {
		applyPackEntityRows(into, kQuakeCtfMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-tf")) {
		applyPackEntityRows(into, kQuakeTeamFortressMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-rerelease")) {
		applyPackEntityRows(into, kQuakeRereleaseMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-mg1")) {
		applyPackEntityRows(into, kQuakeMg1Mod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-dopa")) {
		applyPackEntityRows(into, kQuakeDopaMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-quake-progsdump")) {
		applyPackEntityRows(into, kQuakeProgsDumpMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hexen2-portals")) {
		applyPackEntityRows(into, kHexen2PortalsMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hl-cstrike")) {
		applyPackEntityRows(into, kHlCounterStrikeMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hl-tfc")) {
		applyPackEntityRows(into, kHlTfcMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hl-dod")) {
		applyPackEntityRows(into, kHlDodMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hl-opfor")) {
		applyPackEntityRows(into, kHlOpforMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hl-bshift")) {
		applyPackEntityRows(into, kHlBshiftMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hl-dmc")) {
		applyPackEntityRows(into, kHlDmcMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-hl-sven")) {
		applyPackEntityRows(into, kHlSvenCoopMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-xatrix")) {
		applyPackEntityRows(into, kQ2XatrixMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-rogue")) {
		applyPackEntityRows(into, kQ2RogueMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-ctf")) {
		applyPackEntityRows(into, kQ2CtfMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-rerelease")) {
		applyPackEntityRows(into, kQ2XatrixMod, source);
		applyPackEntityRows(into, kQ2RogueMod, source);
		applyPackEntityRows(into, kQ2CtfMod, source);
		applyPackEntityRows(into, kQ2RereleaseExtraMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-cotm")) {
		applyPackEntityRows(into, kQ2XatrixMod, source);
		applyPackEntityRows(into, kQ2RogueMod, source);
		applyPackEntityRows(into, kQ2CtfMod, source);
		applyPackEntityRows(into, kQ2CotmMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-64")) {
		applyPackEntityRows(into, kQ2XatrixMod, source);
		applyPackEntityRows(into, kQ2RogueMod, source);
		applyPackEntityRows(into, kQ264Mod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-muffmode")) {
		applyPackEntityRows(into, kQ2XatrixMod, source);
		applyPackEntityRows(into, kQ2RogueMod, source);
		applyPackEntityRows(into, kQ2CtfMod, source);
		applyPackEntityRows(into, kQ2MuffModeMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-ra2")) {
		applyPackEntityRows(into, kQ2Ra2Mod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-aq2")) {
		applyPackEntityRows(into, kQ2ActionQuake2Mod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-q2-zaero")) {
		applyPackEntityRows(into, kQ2ZaeroMod, source);
		return true;
	}
	if (modPackId == QStringLiteral("mod-sin-wages")) {
		applyPackEntityRows(into, kSinWagesMod, source);
		return true;
	}
	return false;
}

} // namespace slopstudio::detail
