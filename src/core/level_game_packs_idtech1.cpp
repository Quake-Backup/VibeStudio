// Built-in idTech 1 game packs and mod packs: Doom / The Ultimate Doom,
// Doom II, Heretic, Hexen, Strife, Chex Quest, GZDoom / UDMF, and major
// community standards and mods (Boom/MBF21, ID24, ZDoom/GZDoom, Deathkings,
// Final Doom, SIGIL/SIGIL II, Zandronum/Skulltag CTF, Brutal Doom, OTEX/MBF21).
//
// Thing numbers, action special numbers, sector specials, and flag bits follow
// public GPL sources (Chocolate Doom, PrBoom+/DSDA-Doom, GZDoom, ZDBSP,
// Eureka) and public Doom Wiki / UDMF / Boom / MBF21 / ID24 specifications.
// Every description is SlopStudio's own wording; no commercial data is bundled.

#include "core/level_game_packs_p.h"

#include <QCoreApplication>

#include <span>

namespace slopstudio::detail {

namespace {

// ---------------------------------------------------------------------------
// idTech 1 Thing & Linedef Flags
// ---------------------------------------------------------------------------

constexpr PackFlagSpec kDoomThingFlags[] = {
	{0x0001, "skill-easy", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Easy skills (1 and 2)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on I'm Too Young To Die and Hey, Not Too Rough.")},
	{0x0002, "skill-medium", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medium skill (3)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on Hurt Me Plenty.")},
	{0x0004, "skill-hard", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hard skills (4 and 5)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on Ultra-Violence and Nightmare.")},
	{0x0008, "ambush", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambush: waits until it sees you"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waits silently until it has line of sight to the player.")},
	{0x0010, "multiplayer", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer only"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Omitted in single-player games.")},
};

constexpr PackFlagSpec kBoomExtraThingFlags[] = {
	{0x0020, "not-deathmatch", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Not in deathmatch (Boom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppressed during deathmatch games.")},
	{0x0040, "not-coop", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Not in cooperative (Boom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Suppressed during cooperative games.")},
	{0x0080, "friendly", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Friendly monster (MBF)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fights alongside the player against hostile monsters.")},
};

constexpr PackFlagSpec kHexenThingFlags[] = {
	{0x0001, "skill-easy", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Easy skills (1 and 2)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on the two easiest skill levels.")},
	{0x0002, "skill-medium", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medium skill (3)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on medium skill.")},
	{0x0004, "skill-hard", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hard skills (4 and 5)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on the two hardest skill levels.")},
	{0x0008, "ambush", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambush"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waits until it sees a player before alerting.")},
	{0x0010, "dormant", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dormant"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts inactive until woken by Thing_Activate.")},
	{0x0020, "class-fighter", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fighter class"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears when playing as the Fighter.")},
	{0x0040, "class-cleric", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cleric class"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears when playing as the Cleric.")},
	{0x0080, "class-mage", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mage class"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears when playing as the Mage.")},
	{0x0100, "single-player", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single player"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears in single-player games.")},
	{0x0200, "cooperative", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears in cooperative multiplayer.")},
	{0x0400, "deathmatch", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears in deathmatch.")},
};

constexpr PackFlagSpec kStrifeThingFlags[] = {
	{0x0001, "skill-easy", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Easy skills"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on Training and Rookie skills.")},
	{0x0002, "skill-medium", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medium skill"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on Veteran skill.")},
	{0x0004, "skill-hard", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hard skills"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on Elite and Bloodbath skills.")},
	{0x0008, "standing", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standing"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stands still rather than wandering.")},
	{0x0010, "multiplayer", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer only"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears in multiplayer only.")},
	{0x0020, "ambush", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambush"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waits until sighting the player.")},
	{0x0040, "ally", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ally"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied with the Front / player.")},
	{0x0100, "translucent-25", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "25% translucent"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Drawn partially translucent.")},
	{0x0200, "invisible", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invisible / shadow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Drawn with Strife's shadow invisibility.")},
};

constexpr PackFlagSpec kDoomLinedefFlags[] = {
	{0x0001, "impassable", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks players and monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Solid barrier to all actors.")},
	{0x0002, "block-monsters", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters cannot cross this line.")},
	{0x0004, "two-sided", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-sided"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Line has both front and back sidedefs.")},
	{0x0008, "upper-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upper texture unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws upper texture from top down.")},
	{0x0010, "lower-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lower texture unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws lower/middle texture from bottom up.")},
	{0x0020, "secret", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret (shown as solid)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears as a one-sided wall on the automap.")},
	{0x0040, "block-sound", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks sound"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two sound-blocking lines stop sound propagation.")},
	{0x0080, "never-automap", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Never shown on automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hidden from the automap even with the computer map.")},
	{0x0100, "always-automap", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Always shown on automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Visible on the automap from the start.")},
};

constexpr PackFlagSpec kBoomExtraLinedefFlags[] = {
	{0x0200, "pass-use", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pass use action (Boom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lets the player press Use through this line to trigger lines behind it.")},
	{0x1000, "block-land-monsters", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks land monsters (MBF21)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks grounded monsters while letting flying ones cross.")},
	{0x2000, "block-players", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks players (MBF21)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks players while letting monsters pass.")},
};

constexpr PackFlagSpec kHexenLinedefFlags[] = {
	{0x0001, "impassable", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks players and monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Solid to all moving actors.")},
	{0x0002, "block-monsters", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters cannot cross.")},
	{0x0004, "two-sided", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-sided"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Has both front and back sidedefs.")},
	{0x0008, "upper-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upper texture unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws upper wall top-down.")},
	{0x0010, "lower-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lower texture unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws lower wall bottom-up.")},
	{0x0020, "secret", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shown as solid wall on the automap.")},
	{0x0040, "block-sound", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks sound"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Attenuates monster hearing.")},
	{0x0080, "never-automap", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Never shown on automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hidden from the automap.")},
	{0x0100, "always-automap", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Always shown on automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Visible on the automap from the start.")},
	{0x0200, "repeatable", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Repeatable special"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Special may fire more than once.")},
	{0x0400, "activate-use", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player uses"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Activated when a player presses Use.")},
	{0x0800, "activate-monster-cross", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monster crosses"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Activated when a monster walks over.")},
	{0x0c00, "activate-projectile-hit", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projectile hits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Activated when a projectile impacts.")},
	{0x1000, "activate-bump", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player bumps"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Activated when a player pushes against the line.")},
	{0x1400, "activate-projectile-cross", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projectile crosses"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Activated when a projectile passes across.")},
	{0x1800, "activate-use-passthrough", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player uses (pass through)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Activated on Use and passes Use through.")},
	{0x2000, "monster-can-activate", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters can activate"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allows monsters to trigger the special.")},
	{0x8000, "block-everything", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks everything (ZDoom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks actors, hitscans, and projectiles.")},
};

constexpr PackFlagSpec kStrifeLinedefFlags[] = {
	{0x0001, "impassable", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks players and monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Solid barrier.")},
	{0x0002, "block-monsters", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters cannot cross.")},
	{0x0004, "two-sided", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-sided"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Front and back sidedefs.")},
	{0x0008, "upper-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upper texture unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Top-down upper wall.")},
	{0x0010, "lower-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lower texture unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bottom-up lower wall.")},
	{0x0020, "secret", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shown solid on automap.")},
	{0x0040, "block-sound", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks sound"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stops sound propagation.")},
	{0x0080, "never-automap", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Never on automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hidden from automap.")},
	{0x0100, "always-automap", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Always on automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shown on automap.")},
	{0x0200, "jump-over", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Jump-over railing"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Low railing the player can jump over.")},
	{0x0400, "block-floaters", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks floating monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stops flying/floating enemies.")},
	{0x0800, "translucent-25", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "25% translucent midtexture"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws midtexture at 75% opacity.")},
	{0x1000, "translucent-75", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "75% translucent midtexture"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws midtexture at 25% opacity.")},
};

// ---------------------------------------------------------------------------
// Doom / Doom II Thing Catalogues
// ---------------------------------------------------------------------------

constexpr PackDoomThingSpec kDoom1Things[] = {
	// Starts
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Single-player and cooperative player 1 spawn point.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 2 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 2 spawn point.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 3 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 3 spawn point.")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 4 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 4 spawn point.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 110, 224, 110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer deathmatch spawn point.")},
	{14, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport destination"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 224, 96, 224, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arrival point for teleport linedefs targeting its sector.")},
	// Monsters
	{3004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zombieman"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Former human trooper armed with a rifle.")},
	{9, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shotgun guy"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Former human sergeant armed with a shotgun.")},
	{3001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Imp"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fireball-throwing humanoid demon.")},
	{3002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Demon"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 30, 56, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast melee Pinky demon.")},
	{58, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spectre"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 30, 56, 170, 96, 110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Partially invisible Pinky demon.")},
	{3006, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lost soul"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 56, 232, 108, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Charging flaming skull.")},
	{3005, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cacodemon"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 31, 56, 220, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating red orb monster firing lightning balls.")},
	{3003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Baron of Hell"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 24, 64, 210, 48, 48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy horned boss demon firing green plasma.")},
	{7, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spiderdemon"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 128, 100, 240, 44, 44, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spider Mastermind boss with super chaingun.")},
	{16, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cyberdemon"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 40, 110, 240, 44, 44, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Towering rocket-firing boss demon.")},
	// Weapons
	{2005, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chainsaw"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Close-quarters continuous melee weapon.")},
	{2001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shotgun"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pump-action shotgun.")},
	{2002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaingun"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid-fire rotary machine gun.")},
	{2003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket launcher"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Explosive rocket launcher.")},
	{2004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plasma gun"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High-rate plasma rifle.")},
	{2006, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "BFG9000"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy area-effect plasma cannon.")},
	// Ammunition
	{2007, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clip"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "10 bullets.")},
	{2048, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Box of bullets"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "50 bullets.")},
	{2008, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "4 shotgun shells"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "4 shells.")},
	{2049, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Box of shotgun shells"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "20 shells.")},
	{2010, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rocket"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "1 rocket.")},
	{2046, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Box of rockets"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "5 rockets.")},
	{2047, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Energy cell"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "20 plasma cells.")},
	{17, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Energy cell pack"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "100 plasma cells.")},
	{8, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Backpack"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doubles maximum ammo capacity and grants a small supply.")},
	// Health & Armor
	{2011, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stimpack"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores 10 health up to 100.")},
	{2012, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medikit"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores 25 health up to 100.")},
	{2014, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health bonus"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adds 1 health up to 200.")},
	{2015, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armour bonus"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adds 1 armour up to 200.")},
	{2018, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Green armour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 196, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets armour to 100 (1/3 absorption).")},
	{2019, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue megaarmour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 144, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets armour to 200 (1/2 absorption).")},
	// Power-ups
	{2013, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supercharge (Soulsphere)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 108, 132, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adds 100 health up to 200.")},
	{2022, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invulnerability"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 108, 132, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "30 seconds of invulnerability.")},
	{2023, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Berserk"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 224, 72, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores health to 100 and multiplies fist damage by 10.")},
	{2024, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Partial invisibility"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 160, 112, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blurs the player and degrades enemy aim for 60 seconds.")},
	{2025, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Radiation shielding suit"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 104, 210, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Protects against damaging floors for 60 seconds.")},
	{2026, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Computer area map"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 108, 200, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reveals the entire automap.")},
	{2045, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light amplification visor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 232, 224, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fullbright illumination for 120 seconds.")},
	// Keys
	{5, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue keycard"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 64, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens blue-locked doors and switches.")},
	{6, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow keycard"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 220, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens yellow-locked doors and switches.")},
	{13, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red keycard"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens red-locked doors and switches.")},
	{40, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue skull key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 64, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens blue-locked doors and switches.")},
	{39, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow skull key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 220, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens yellow-locked doors and switches.")},
	{38, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red skull key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens red-locked doors and switches.")},
	// Obstacles, lights, and decorations
	{2035, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exploding barrel"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 10, 42, 132, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Radioactive drum that explodes when damaged.")},
	{2028, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floor lamp"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 48, 240, 232, 144, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standing tech light fixture.")},
	{34, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Candle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 16, 240, 232, 144, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Non-blocking small candle.")},
	{35, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Candelabra"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 60, 240, 232, 144, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking ornate candelabra.")},
	{44, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall blue firestick"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 68, 96, 152, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking tall blue torch.")},
	{45, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall green firestick"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 68, 96, 224, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking tall green torch.")},
	{46, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall red firestick"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 68, 244, 100, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking tall red torch.")},
	{55, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short blue firestick"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 37, 96, 152, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking short blue torch.")},
	{56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short green firestick"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 37, 96, 224, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking short green torch.")},
	{57, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short red firestick"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 37, 244, 100, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking short red torch.")},
	{48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall techno pillar"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 128, 168, 168, 168, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking metal column.")},
	{30, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall green pillar"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 52, 128, 176, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking marble column.")},
	{31, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short green pillar"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 40, 128, 176, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short blocking marble column.")},
	{32, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall red pillar"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 52, 184, 112, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking red stone column.")},
	{33, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short red pillar"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 40, 184, 112, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short blocking red stone column.")},
	{41, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Evil eye"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 16, 54, 164, 212, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating green eye above a candle.")},
	{42, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating skull rock"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 16, 48, 184, 148, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Burning skulls hovering over rock.")},
	{43, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Burnt tree"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 56, 148, 128, 108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Charred tree trunk.")},
	{54, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large brown tree"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 32, 108, 148, 128, 108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wide gnarled dead tree.")},
	{47, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stalagmite"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 40, 148, 136, 120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rock formation obstacle.")},
	{25, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Impaled human"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 16, 64, 168, 96, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking gore decoration.")},
	{28, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Five skulls shish kebab"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 16, 64, 168, 96, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking pole of skulls.")},
	{29, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pile of skulls and candles"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 16, 36, 168, 96, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking altar pile.")},
	{10, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bloody mess"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 20, 16, 152, 72, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Non-blocking floor gore.")},
	{24, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pool of blood and flesh"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 20, 16, 152, 72, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Non-blocking floor decoration.")},
};

constexpr PackDoomThingSpec kDoom2ExtraThings[] = {
	{65, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy weapon dude"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 224, 72, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaingunner firing continuous hitscan bursts.")},
	{69, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hell knight"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 24, 64, 210, 64, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighter Baron of Hell variant.")},
	{68, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arachnotron"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 64, 64, 224, 72, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mechanical spider firing rapid plasma.")},
	{71, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pain elemental"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 31, 56, 224, 92, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating demon that spawns lost souls.")},
	{66, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Revenant"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 232, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast skeleton firing homing and straight rockets.")},
	{67, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mancubus"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 48, 64, 224, 82, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy demon firing twin spreads of fireballs.")},
	{64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arch-vile"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 248, 128, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Resurrects dead monsters and casts line-of-sight flame attacks.")},
	{84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wolfenstein SS"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 96, 136, 224, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret-level machine-gun guard.")},
	{72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Commander Keen"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 72, 232, 200, 88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hanging target; killing all opens sectors tagged 666.")},
	{88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Romero's head (Boss Brain)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 16, 240, 64, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Icon of Sin brain; killing it ends the level.")},
	{89, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monster spawner"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 32, 240, 64, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Launches spawn cubes towards spawn spot things (87).")},
	{87, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn spot"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 20, 32, 224, 96, 196, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination for monster spawner cubes.")},
	{82, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Super shotgun"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 184, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Double-barrelled break-action shotgun.")},
	{83, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Megasphere"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 148, 176, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets both health and armour to 200.")},
	{85, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall techno floor lamp"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 80, 240, 232, 144, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall standing tech lamp.")},
	{86, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short techno floor lamp"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 60, 240, 232, 144, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Short standing tech lamp.")},
	{70, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Burning barrel"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 32, 240, 140, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocking flaming trash drum.")},
	{79, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pool of blood"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 20, 16, 152, 72, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Non-blocking blood decal.")},
};

// ---------------------------------------------------------------------------
// Heretic Things
// ---------------------------------------------------------------------------

constexpr PackDoomThingSpec kHereticThings[] = {
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 spawn point.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 2 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 2 spawn point.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 3 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 3 spawn point.")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 4 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 4 spawn point.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 110, 224, 110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch spawn point.")},
	{14, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport destination"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 224, 96, 224, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport arrival spot.")},
	{56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boss spot"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 224, 96, 160, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport target for D'Sparil on Episode 3.")},
	// Monsters
	{66, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gargoyle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 36, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying melee imp.")},
	{5, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fire Gargoyle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 36, 236, 92, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying fireball-throwing gargoyle.")},
	{68, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Golem"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 62, 210, 108, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Melee clay mummy.")},
	{69, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Golem Ghost"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 62, 168, 132, 168, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Translucent melee golem.")},
	{45, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nitrogolem"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 62, 232, 92, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Golem launching homing fire skulls.")},
	{46, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nitrogolem Ghost"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 62, 180, 128, 176, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Translucent Nitrogolem.")},
	{64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Undead Warrior"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 24, 78, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axe-throwing armoured knight.")},
	{65, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Undead Warrior Ghost"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 24, 78, 168, 132, 168, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Translucent Undead Warrior.")},
	{15, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disciple of D'Sparil"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 68, 196, 82, 220, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating hooded wizard firing violet spreads.")},
	{90, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sabreclaw"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 64, 220, 96, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast mechanical melee beast.")},
	{70, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weredragon"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 32, 74, 210, 80, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large bipedal beast firing fireballs.")},
	{92, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ophidian"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 70, 180, 112, 220, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Serpent mage firing ice and flame volleys.")},
	{6, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Iron Lich"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 40, 72, 200, 64, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating metal skull boss with elemental attacks.")},
	{9, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Maulotaur"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 28, 100, 240, 48, 48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Charging hammer-wielding minotaur boss.")},
	{7, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "D'Sparil"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 28, 100, 240, 44, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaos Serpent rider final boss.")},
	// Weapons & Ammo
	{2005, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gauntlets of the Necromancer"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Electrified melee gloves.")},
	{2001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ethereal Crossbow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires spreads of ethereal bolts.")},
	{53, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dragon Claw"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid hitscan energy claw.")},
	{2004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hellstaff"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast red rune projectile staff.")},
	{2003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Phoenix Rod"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Explosive fire-orb launcher.")},
	{2002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Firemace spot"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Candidate spawn point for the Firemace.")},
	{10, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wand Crystal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "10 wand crystals.")},
	{12, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crystal Geode"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "50 wand crystals.")},
	{18, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ethereal Arrows"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "5 arrows.")},
	{19, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quiver of Ethereal Arrows"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "20 arrows.")},
	{54, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Claw Orb"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "10 claw orbs.")},
	{55, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Energy Orb"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "25 claw orbs.")},
	{20, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lesser Runes"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "20 Hellstaff runes.")},
	{21, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Greater Runes"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "100 Hellstaff runes.")},
	{22, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flame Orb"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "1 Phoenix Rod orb.")},
	{23, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inferno Orb"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "10 Phoenix Rod orbs.")},
	{13, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mace Spheres"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "20 Firemace spheres.")},
	{16, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pile of Mace Spheres"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "100 Firemace spheres.")},
	{8, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bag of Holding"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 186, 148, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doubles maximum ammo capacity.")},
	// Health, Armor & Artifacts
	{81, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crystal Vial"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores 10 health immediately.")},
	{82, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quartz Flask"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 128, 176, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inventory item restoring 25 health on use.")},
	{32, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mystic Urn"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 128, 176, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inventory item restoring full health.")},
	{85, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Silver Shield"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 160, 196, 224, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "100 armour (1/2 absorption).")},
	{31, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enchanted Shield"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 108, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "200 armour (3/4 absorption).")},
	{86, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tome of Power"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 200, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Empowers all weapons for 40 seconds.")},
	{84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ring of Invincibility"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 244, 212, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invulnerability artifact.")},
	{75, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadowsphere"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 160, 112, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Turns player ghostly and deflects non-ghost projectiles.")},
	{83, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wings of Wrath"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 128, 224, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grants flight for 60 seconds.")},
	{30, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Morph Ovum"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 220, 180, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Turns enemies into chickens.")},
	{36, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaos Device"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 220, 128, 220, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports player back to the level start.")},
	{33, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Torch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 244, 196, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brightens dark areas for 120 seconds.")},
	{34, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Time Bomb of the Ancients"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 240, 128, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Drops a delayed explosive hourglass.")},
	{35, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map Scroll"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 108, 200, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reveals the full automap.")},
	// Keys
	{73, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Green Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 72, 224, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens green-locked doors.")},
	{79, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 64, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens blue-locked doors.")},
	{80, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 220, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens yellow-locked doors.")},
	// Decorations, Lights, Hazards & Sounds
	{2035, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pod"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 16, 54, 128, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pushable exploding gas pod.")},
	{43, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pod Generator"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 20, 16, 128, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Periodically spawns gas pods.")},
	{87, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Volcano"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 12, 20, 240, 112, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Erupts lava fireballs into the air.")},
	{27, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Serpent Torch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 12, 54, 244, 184, 88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standing serpent brazier.")},
	{50, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall Torch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 6, 16, 244, 184, 88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mounted wall sconce.")},
	{76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fire Brazier"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 44, 244, 152, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bowl brazier.")},
	{28, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chandelier"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 20, 60, 244, 220, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceiling-mounted chandelier.")},
	{74, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue Teleport Glitter"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 20, 16, 88, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rising blue sparkles marking exit teleporters.")},
	{52, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Teleport Glitter"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Decorations"), 20, 16, 248, 88, 88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rising red sparkles marking teleporters.")},
	{1200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient Scream"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 20, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays periodic scream ambient sound.")},
	{1202, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient Drops"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 20, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays periodic dripping water sound.")},
	{1205, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient Waterfall"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 20, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays continuous waterfall ambience.")},
	{1209, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient Wind"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 20, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays periodic wind ambience.")},
};

// ---------------------------------------------------------------------------
// Hexen: Beyond Heretic Things
// ---------------------------------------------------------------------------

constexpr PackDoomThingSpec kHexenThings[] = {
	// Starts, Polyobjects, Map Spots & Sound Sequences
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 64, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 spawn point (Arg 0 sets hub entry position).")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 2 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 64, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 2 start.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 3 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 64, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 3 start.")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 4 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 64, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 4 start.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 64, 110, 224, 110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch spawn point.")},
	{14, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport destination"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 64, 224, 96, 224, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination referenced by TID for Teleport specials.")},
	{9001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map Spot"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scripting"), 16, 32, 196, 140, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Invisible marker used by ACS scripts for spawning and effects.")},
	{9013, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map Spot (gravity)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scripting"), 16, 32, 196, 140, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map spot that drops to the floor under gravity.")},
	{3000, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject Anchor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), 16, 32, 248, 160, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pivot inside the polyobject template sector; angle sets polyobject ID.")},
	{3001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject Start Spot"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), 16, 32, 248, 160, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Where the polyobject spawns in the map; angle sets polyobject ID.")},
	{3002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject Start Spot (crush)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), 16, 32, 248, 120, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject start spot that damages blocking actors.")},
	{1400, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound Sequence 0 (Stone)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 16, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assigns stone moving-sector sounds to its sector.")},
	{1401, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound Sequence 1 (Heavy Stone)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 16, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assigns heavy stone sounds to its sector.")},
	{1402, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound Sequence 2 (Metal)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 16, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assigns metal door/platform sounds to its sector.")},
	{1403, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound Sequence 3 (Creak)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 16, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assigns creaking wooden door sounds to its sector.")},
	{1404, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound Sequence 4 (Silence)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 16, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Silences moving-sector sounds in its sector.")},
	// Monsters & Bosses
	{10030, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ettin"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 25, 68, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-headed mace-wielding brute.")},
	{10060, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Afrit"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 62, 240, 108, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating fire gargoyle that erupts from dormancy.")},
	{107, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Centaur"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 64, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shield-blocking melee centaur.")},
	{115, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slaughtaur"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 64, 232, 68, 68, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Centaur leader firing twin projectiles from its shield.")},
	{31, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Green Chaos Serpent"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 32, 64, 128, 208, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fireball-breathing demonic steed.")},
	{8080, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brown Chaos Serpent"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 32, 64, 184, 132, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Poison-spitting Chaos Serpent.")},
	{121, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stalker"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 32, 64, 96, 176, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swamp creature that dives and ambushes from water.")},
	{120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stalker Boss"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 32, 64, 96, 196, 148, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projectile-spitting swamp stalker.")},
	{114, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dark Bishop"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 65, 196, 82, 220, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blurring floating wizard firing spiral missiles.")},
	{34, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reiver"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 55, 180, 140, 212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying undead wraith.")},
	{8020, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wendigo"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 22, 75, 128, 212, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ice spirit launching shattering frost shards.")},
	{254, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Death Wyvern"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 32, 65, 240, 56, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flying skeletal dragon boss following map spots.")},
	{10080, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heresiarch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 40, 110, 240, 48, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arcane warlock boss with orbiting mana cubes.")},
	{10100, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zedek (Fighter Boss)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 64, 240, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fallen Legion Commander wielding Quietus.")},
	{10101, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Traductus (Cleric Boss)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 64, 240, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fallen Grand Patriarch wielding Wraithverge.")},
	{10102, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Menelkir (Mage Boss)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 16, 64, 240, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fallen Arch-Mage wielding Bloodscourge.")},
	{10200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Korax"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 65, 115, 248, 36, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Second Serpent Rider final boss.")},
	// Weapons & Mana
	{8010, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Timon's Axe"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fighter's blue-mana battleaxe.")},
	{123, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hammer of Retribution"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fighter's green-mana throwing hammer.")},
	{10, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Serpent Staff"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cleric's blue-mana staff.")},
	{8009, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Firestorm"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cleric's green-mana flame spell.")},
	{53, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Frost Shards"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mage's blue-mana frost spell.")},
	{8040, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arc of Death"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mage's green-mana lightning spell.")},
	{12, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quietus Piece 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First piece of the Fighter's fourth weapon.")},
	{13, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quietus Piece 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Second piece of the Fighter's fourth weapon.")},
	{16, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quietus Piece 3"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Third piece of the Fighter's fourth weapon.")},
	{18, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wraithverge Piece 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First piece of the Cleric's fourth weapon.")},
	{19, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wraithverge Piece 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Second piece of the Cleric's fourth weapon.")},
	{20, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wraithverge Piece 3"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Third piece of the Cleric's fourth weapon.")},
	{21, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bloodscourge Piece 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First piece of the Mage's fourth weapon.")},
	{22, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bloodscourge Piece 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Second piece of the Mage's fourth weapon.")},
	{23, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bloodscourge Piece 3"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 244, 196, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Third piece of the Mage's fourth weapon.")},
	{122, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue Mana"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 72, 144, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "15 Blue Mana.")},
	{124, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Green Mana"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 72, 224, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "15 Green Mana.")},
	{8004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Combined Mana"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ammunition"), 20, 16, 176, 112, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "20 Blue Mana and 20 Green Mana.")},
	// Health, Armor & Artifacts
	{81, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crystal Vial"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores 10 health immediately.")},
	{82, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Quartz Flask"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 128, 176, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores 25 health on use.")},
	{32, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mystic Urn"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 128, 176, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores full health on use.")},
	{8005, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mesh Armour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 152, 184, 212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Torso armour piece.")},
	{8006, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Falcon Shield"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 152, 184, 212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shield armour piece.")},
	{8007, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Platinum Helmet"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 152, 184, 212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Head armour piece.")},
	{8008, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Amulet of Warding"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 152, 184, 212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Amulet armour piece.")},
	{8003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mystic Ambit Incant"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 184, 132, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Class-specific cooperative support spell.")},
	{8000, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flechette"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 104, 216, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grenade, poison cloud, or time bomb depending on class.")},
	{8041, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bracers of Dragonskin"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 184, 160, 212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adds temporary armour class.")},
	{8002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boots of Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 128, 224, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Increases movement speed.")},
	{10040, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Krater of Might"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 176, 112, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fills both Blue and Green Mana to maximum.")},
	{84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Icon of the Defender"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 244, 212, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Temporary invulnerability or reflection.")},
	{30, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Porkalator"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 224, 168, 168, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transforms monsters into pigs.")},
	{86, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dark Servant"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 220, 96, 196, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Summons an allied Maulotaur.")},
	{10110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disc of Repulsion"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 132, 212, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blasts nearby enemies and projectiles away.")},
	{10120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Banishment Device"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 184, 132, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports struck enemies to a random destination.")},
	{36, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chaos Device"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 220, 128, 220, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports player to level start.")},
	{33, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Torch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 244, 196, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Illuminates dark areas.")},
	{83, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wings of Wrath"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 16, 128, 224, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Temporary flight.")},
	// Keys
	{8030, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Steel Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 196, 204, 216, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 1).")},
	{8031, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cave Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 196, 168, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 2).")},
	{8032, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Axe Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 212, 148, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 3).")},
	{8033, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fire Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 96, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 4).")},
	{8034, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Emerald Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 72, 224, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 5).")},
	{8035, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dungeon Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 160, 140, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 6).")},
	{8036, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Silver Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 216, 224, 236, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 7).")},
	{8037, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rusted Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 196, 120, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 8).")},
	{8038, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horn Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 236, 220, 152, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 9).")},
	{8039, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swamp Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 112, 184, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 10).")},
	{8200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Castle Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 212, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hexen key (lock 11).")},
	// Decorations & Lights
	{54, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall Torch (lit)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 6, 16, 244, 184, 88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lit mounted wall torch.")},
	{116, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Twined Torch (lit)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 10, 64, 244, 184, 88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tall standing twined torch.")},
	{8061, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brazier"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light sources"), 16, 40, 244, 152, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standing fire bowl.")},
	{104, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible Pottery 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 10, 32, 168, 136, 108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smashable ceramic jar.")},
	{105, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible Pottery 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 10, 25, 168, 136, 108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smashable ceramic pot.")},
	{106, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible Pottery 3"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 10, 25, 168, 136, 108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smashable ceramic urn.")},
	{8062, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destructible Tree"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 15, 180, 128, 160, 108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tree that burns down when hit with fire.")},
};

// ---------------------------------------------------------------------------
// Strife: Quest for the Sigil Things
// ---------------------------------------------------------------------------

constexpr PackDoomThingSpec kStrifeThings[] = {
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 spawn point.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 2 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 2 start.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 3 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 3 start.")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 4 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 4 start.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 110, 224, 110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch spawn point.")},
	{14, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport destination"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 224, 96, 224, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport arrival spot.")},
	{118, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 start (hub spot 1)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 96, 220, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hub return start spot 1.")},
	// NPCs & Enemies
	{3004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Peasant (Tan)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "NPCs"), 20, 56, 128, 204, 160, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Townsfolk NPC.")},
	{3002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Acolyte (Tan)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 24, 64, 220, 82, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Order soldier armed with an assault gun.")},
	{3003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Templar"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 24, 64, 228, 72, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured Order knight firing mauler blasts.")},
	{3001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Reaver"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 60, 220, 96, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mechanical Order droid with blade and gun.")},
	{186, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stalker"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 31, 25, 212, 112, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceiling-clinging robotic spider.")},
	{3005, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crusader"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 40, 56, 232, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy tracked robot with rockets and flamethrower.")},
	{16, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inquisitor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 40, 110, 244, 48, 48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Towering jet-pack Order mech.")},
	{3006, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sentinel"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 23, 53, 220, 128, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating security drone.")},
	{71, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Programmer"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 45, 60, 240, 56, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Order boss floating on a mechanical throne.")},
	{187, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bishop"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 40, 56, 240, 56, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High-ranking Order boss firing homing missiles.")},
	{12, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Loremaster"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 15, 56, 240, 56, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Order scientist boss with chain-hook attack.")},
	{128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Entity's Nest"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 70, 50, 248, 40, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Final alien Entity boss encounter.")},
	{9, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rebel"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "NPCs"), 20, 56, 96, 196, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied Front resistance fighter.")},
	{64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Macil"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "NPCs"), 20, 56, 96, 204, 160, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Leader of the Front.")},
	// Weapons & Equipment
	{2001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crossbow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires electric and poison bolts.")},
	{2002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assault Gun"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid-fire ballistic rifle.")},
	{2003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mini-Missile Launcher"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires high-explosive mini-missiles.")},
	{2005, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flame Thrower"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projects streams of fire.")},
	{154, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grenade Launcher"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Launches HE and phosphorus grenades.")},
	{2004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mauler"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy scatter-energy and torpedo weapon.")},
	{77, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sigil Piece"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 248, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Piece of the five-part Sigil weapon.")},
	{2011, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Med Patch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inventory item restoring 10 health.")},
	{2012, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medical Kit"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Inventory item restoring 25 health.")},
	{2013, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Surgery Kit"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 108, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores full health.")},
	{2019, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Leather Armour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 160, 132, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "100 light armour.")},
	{2018, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Metal Armour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 152, 184, 212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "200 heavy armour.")},
	{2024, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shadow Armour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 160, 112, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grants temporary partial invisibility.")},
	{2025, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Environmental Suit"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 104, 210, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Protects against hazards.")},
	{93, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Coin"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Items"), 20, 16, 244, 212, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "1 gold coin.")},
	{138, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "10 Gold"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Items"), 20, 16, 244, 212, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "10 gold coins.")},
	{13, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID Card"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 220, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Security access card.")},
	{184, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID Badge"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 72, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Front / Order identification badge.")},
	{185, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Passcard"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 72, 224, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Electronic security passcard.")},
	{94, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Explosive Barrel"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Obstacles"), 10, 42, 212, 112, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Explodes when damaged.")},
};

// ---------------------------------------------------------------------------
// Chex Quest Things
// ---------------------------------------------------------------------------

constexpr PackDoomThingSpec kChexQuestThings[] = {
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 1 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chex Warrior start point.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 2 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 2 start.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 3 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 3 start.")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Player 4 start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 76, 204, 76, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cooperative player 4 start.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deathmatch start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 110, 224, 110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer spawn point.")},
	{14, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport destination"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts"), 16, 56, 224, 96, 224, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport arrival spot.")},
	{3004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Commonus Flemoid"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 112, 208, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Basic green Flemoid.")},
	{9, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bipedicus Flemoid"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 112, 208, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-legged Flemoid.")},
	{3001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Armoured Bipedicus"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 96, 196, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slime-throwing armoured Flemoid.")},
	{3002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cycloptis Flemoid"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 30, 56, 96, 224, 84, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast one-eyed Flemoid.")},
	{3003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flembrane"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 24, 64, 72, 232, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boss Flemoid barrier.")},
	{2005, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Super Bootspork"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Motorised melee utensil.")},
	{2001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large Zorcher"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spread zorcher.")},
	{2002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid Zorcher"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid-fire zorcher.")},
	{2003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Zorch Propulsor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy explosive zorcher.")},
	{2004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Phasing Zorcher"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High-energy phasing zorcher.")},
	{2006, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "LAZ Device"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large Area Zorcher.")},
	{2011, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bowl of Fruit"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores 10 health.")},
	{2012, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bowl of Vegetables"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 76, 160, 232, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Restores 25 health.")},
	{2013, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Supercharge Breakfast"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 108, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Adds 100 health up to 200.")},
	{2018, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chex Armour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 244, 196, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "100 armour.")},
	{2019, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Super Chex Armour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Health and armour"), 20, 16, 244, 160, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "200 armour.")},
	{5, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 64, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens blue doors.")},
	{6, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 220, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens yellow doors.")},
	{13, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Keys"), 20, 16, 244, 64, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens red doors.")},
};

// ---------------------------------------------------------------------------
// idTech 1 Mod Pack Extra Things
// ---------------------------------------------------------------------------

constexpr PackDoomThingSpec kBoomMbf21Things[] = {
	{888, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MBF Helper Dog"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom / MBF"), 12, 28, 128, 224, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied MBF helper dog.")},
	{5001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Point Pusher"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom / MBF"), 16, 16, 128, 200, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pushes actors radially from its position when paired with Boom pusher linedef 226.")},
	{5002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Point Puller"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom / MBF"), 16, 16, 128, 200, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pulls actors radially towards its position when paired with Boom puller linedef 226.")},
	{14100, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Music Changer (default)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom / MBF"), 16, 16, 196, 148, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switches level music using MUSINFO when the player enters its sector.")},
	{14101, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Music Changer 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom / MBF"), 16, 16, 196, 148, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switches to MUSINFO track 1 on sector entry.")},
};

constexpr PackDoomThingSpec kId24Things[] = {
	{3007, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ghoul (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 20, 56, 228, 88, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floating skull-like demon firing green plasma.")},
	{3008, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Banshee (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 20, 56, 228, 120, 160, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Screaming floating enemy that explodes on death.")},
	{3009, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mindweaver (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 64, 64, 224, 72, 112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arachnotron variant with rapid chaingun fire.")},
	{3010, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shocktrooper (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 20, 56, 224, 96, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plasma-armed former human soldier.")},
	{3011, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vassago (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 24, 64, 240, 108, 48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Winged demon throwing bouncing flame orbs.")},
	{3012, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tyrant (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 40, 110, 248, 44, 44, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lower-health Cyberdemon variant.")},
	{20001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Incinerator (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 20, 16, 248, 152, 48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flame-stream weapon replacing plasma gun.")},
	{20002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Calamity Blade (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 20, 16, 248, 112, 48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Chargeable sweeping heat-wave blade.")},
	{20003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fuel Can (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 20, 16, 212, 148, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Small fuel canister for Incinerator and Calamity Blade.")},
	{20004, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fuel Tank (ID24)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 / Legacy of Rust"), 20, 16, 212, 148, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Large fuel tank.")},
};

constexpr PackDoomThingSpec kGZDoomThings[] = {
	// Dynamic Lights
	{9800, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Point Light"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic Lights"), 16, 16, 255, 240, 120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Steady coloured point light (Args: R, G, B, Intensity).")},
	{9801, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pulse Light"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic Lights"), 16, 16, 255, 224, 100, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pulsing point light interpolating between two radii.")},
	{9802, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flicker Light"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic Lights"), 16, 16, 255, 200, 90, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flickering point light with configurable probability.")},
	{9803, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Light"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic Lights"), 16, 16, 255, 240, 150, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Point light whose radius scales with its sector's light level.")},
	{9804, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Random Flicker Light"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic Lights"), 16, 16, 255, 196, 120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Point light with random radius flickering.")},
	{9840, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spot Light"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dynamic Lights"), 16, 16, 255, 248, 160, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Directional cone spotlight with inner/outer angles.")},
	// Slopes, Portals, Skyboxes & Cameras
	{9500, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slope Floor to Here"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 112, 208, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tilts a sector floor plane through this thing's height.")},
	{9501, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slope Ceiling to Here"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 112, 208, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tilts a sector ceiling plane through this thing's height.")},
	{9502, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tilt Floor (Angle/Pitch)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 112, 208, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tilts sector floor using thing angle and pitch argument.")},
	{9503, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tilt Ceiling (Angle/Pitch)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 112, 208, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tilts sector ceiling using thing angle and pitch argument.")},
	{9510, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Copy Floor Plane"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 112, 208, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Copies floor slope from sector tagged in Arg 0.")},
	{9511, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Copy Ceiling Plane"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 112, 208, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Copies ceiling slope from sector tagged in Arg 0.")},
	{1504, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vertex Floor Height"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 8, 8, 112, 232, 208, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets a triangular sector vertex's floor Z height.")},
	{1505, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Vertex Ceiling Height"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 8, 8, 112, 232, 208, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets a triangular sector vertex's ceiling Z height.")},
	{9080, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox Viewpoint"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 128, 196, 255, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Camera origin inside a 3D skybox sector.")},
	{9081, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skybox Picker"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 128, 196, 255, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Links its sector's sky to the Skybox Viewpoint with matching TID.")},
	{9077, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upper Sector Portal Anchor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 148, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Defines the upper half of a stacked-sector portal.")},
	{9078, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lower Sector Portal Anchor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 148, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Defines the lower half of a stacked-sector portal.")},
	// Scripting, Cameras, Patrol, Sector Actions, Polyobjects & Sounds
	{9001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map Spot"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 32, 196, 140, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "General-purpose ACS spawn and target marker.")},
	{9025, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Security Camera"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 184, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sweeping camera viewpoint for camera textures or cutscenes.")},
	{9073, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Aiming Camera"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 184, 160, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Camera that tracks a target TID.")},
	{9070, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Interpolation Point"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 196, 168, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spline waypoint for moving cameras and actors.")},
	{9047, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Patrol Point"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 196, 168, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Waypoint along a monster patrol route.")},
	{9048, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Patrol Special"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 196, 168, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Runs a special when a patrolling monster reaches a Patrol Point.")},
	{9998, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Actor Enters Sector"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 244, 160, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires its action special when an actor enters the sector.")},
	{9997, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Actor Leaves Sector"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 244, 160, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires its action special when an actor leaves the sector.")},
	{9999, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Actor Hits Floor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 244, 160, 96, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires its action special when an actor lands on the sector floor.")},
	{9046, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret Trigger"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom / Scripting"), 16, 16, 244, 212, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Counts as a secret when activated via Thing_Activate.")},
	{9300, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject Anchor (ZDoom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), 16, 32, 248, 160, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject pivot inside the template sector.")},
	{9301, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject Start Spot (ZDoom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), 16, 32, 248, 160, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject spawn location.")},
	{9302, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject Start Spot (Crush)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), 16, 32, 248, 120, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crushing polyobject spawn location.")},
	{9303, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobject Start Spot (Hurt)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), 16, 32, 248, 96, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damaging polyobject spawn location.")},
	{14001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient Sound 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 16, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays SNDINFO ambient sound slot 1.")},
	{14065, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambient Sound (Arg 0)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sounds"), 16, 16, 96, 200, 200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays the SNDINFO ambient sound numbered by Arg 0.")},
	{9044, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Deep Water / Transfer Heights"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes and Portals"), 16, 16, 72, 168, 244, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Marks a Transfer_Heights control sector as swimmable deep water.")},
};

constexpr PackDoomThingSpec kZandronumCtfThings[] = {
	{5080, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue Team Start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CTF / Multiplayer"), 16, 56, 64, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team spawn point.")},
	{5081, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Team Start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CTF / Multiplayer"), 16, 56, 248, 72, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team spawn point.")},
	{5130, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue Flag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CTF / Multiplayer"), 20, 48, 64, 128, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue team Capture the Flag objective.")},
	{5131, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red Flag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CTF / Multiplayer"), 20, 48, 248, 72, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red team Capture the Flag objective.")},
	{5132, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "White Flag (One-Flag CTF)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "CTF / Multiplayer"), 20, 48, 240, 240, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Neutral flag for One-Flag CTF.")},
	{5010, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Minigun (Skulltag)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High-rate rotary minigun.")},
	{5011, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Grenade Launcher (Skulltag)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bouncing grenade launcher.")},
	{5012, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Railgun (Skulltag)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Piercing instant hitscan railgun.")},
	{5013, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "BFG10K (Skulltag)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 232, 168, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rapid explosive plasma cannon.")},
	{5100, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strength Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 240, 88, 72, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doubles weapon damage.")},
	{5101, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rage Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 248, 128, 56, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doubles firing rate.")},
	{5102, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Drain Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 200, 64, 168, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Steals health from damage dealt.")},
	{5103, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spread Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 240, 200, 64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires triple spreads.")},
	{5104, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Resistance Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 96, 168, 240, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Halves incoming damage.")},
	{5105, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Regeneration Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 96, 224, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slowly regenerates health.")},
	{5108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Haste Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 244, 244, 108, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boosts movement speed.")},
	{5109, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "High Jump Rune"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Power-ups"), 20, 16, 128, 232, 248, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doubles jump height.")},
};

constexpr PackDoomThingSpec kBrutalDoomThings[] = {
	{9990, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Friendly Marine (Rifle)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brutal Doom"), 20, 56, 88, 212, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied marine follower armed with an assault rifle.")},
	{9991, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Friendly Marine (Shotgun)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brutal Doom"), 20, 56, 88, 212, 128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Allied marine follower armed with a shotgun.")},
	{9992, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Captured Marine"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Brutal Doom"), 20, 56, 112, 224, 160, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Captive marine who joins the player once freed.")},
};

// ---------------------------------------------------------------------------
// Linedef & Sector Action Specials (Doom, Boom/MBF21, Heretic, Hexen/UDMF, Strife)
// ---------------------------------------------------------------------------

constexpr PackDoomSpecialSpec kDoomLineSpecials[] = {
	{0, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "None"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "General"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "No line action.")},
	// Doors
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DR Door Open Wait Close (also monsters)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Local repeatable door acting on the sector behind the line.")},
	{26, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DR Door (Blue) Open Wait Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Local door requiring the blue key.")},
	{27, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DR Door (Yellow) Open Wait Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Local door requiring the yellow key.")},
	{28, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DR Door (Red) Open Wait Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Local door requiring the red key.")},
	{31, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "D1 Door Open Stay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens local door permanently.")},
	{32, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "D1 Door (Blue) Open Stay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens local blue door permanently.")},
	{33, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "D1 Door (Red) Open Stay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens local red door permanently.")},
	{34, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "D1 Door (Yellow) Open Stay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens local yellow door permanently.")},
	{117, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DR Door Open Wait Close (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast local blazing door.")},
	{118, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "D1 Door Open Stay (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast local door staying open.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Door Open Stay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over opens tagged door permanently.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Door Close Stay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over closes tagged door.")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Door Open Wait Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over opens tagged door temporarily.")},
	{29, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Door Open Wait Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switch opens tagged door temporarily.")},
	{63, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SR Door Open Wait Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Repeatable switch opens tagged door temporarily.")},
	{103, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Door Open Stay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switch opens tagged door permanently.")},
	{114, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SR Door Open Wait Close (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Repeatable fast switch door.")},
	{133, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Door (Blue) Open Stay (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blue-keyed fast remote door switch.")},
	{135, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Door (Red) Open Stay (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Red-keyed fast remote door switch.")},
	{137, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Door (Yellow) Open Stay (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Yellow-keyed fast remote door switch.")},
	// Lifts & Platforms
	{10, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Lift Lower Wait Raise"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lifts"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over lowers tagged lift once.")},
	{21, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Lift Lower Wait Raise"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lifts"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switch lowers tagged lift once.")},
	{62, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SR Lift Lower Wait Raise"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lifts"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Repeatable switch lift.")},
	{88, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WR Lift Lower Wait Raise"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lifts"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Repeatable walk-over lift.")},
	{120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WR Lift Lower Wait Raise (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lifts"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast repeatable walk-over lift.")},
	{123, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "SR Lift Lower Wait Raise (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lifts"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast repeatable switch lift.")},
	// Floors, Ceilings, Stairs & Crushers
	{19, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Floor Lower to Highest Floor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lowers tagged floor to highest adjacent floor.")},
	{23, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Floor Lower to Lowest Floor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lowers tagged floor to lowest adjacent floor.")},
	{36, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Floor Lower to 8 Above Highest Floor (fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast ambush-style floor drop.")},
	{38, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Floor Lower to Lowest Floor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over lowers floor to lowest adjacent.")},
	{7, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Stairs Raise by 8"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stairs"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Builds ascending 8-unit stairs from tagged sector.")},
	{8, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Stairs Raise by 8"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stairs"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over builds ascending 8-unit stairs.")},
	{25, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Crusher Start (slow damage)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crushers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts slow crushing ceiling.")},
	{6, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Crusher Start (fast damage)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Crushers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts fast crushing ceiling.")},
	// Teleports, Exits, Scrolling & Lighting
	{39, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Teleport"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "One-shot teleport to destination in tagged sector.")},
	{97, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WR Teleport"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Repeatable teleport to destination in tagged sector.")},
	{126, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WR Teleport (monsters only)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Repeatable monster-only ambush teleporter.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Exit Level"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Normal exit switch.")},
	{51, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Secret Exit Level"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret level exit switch.")},
	{52, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Exit Level"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over normal exit.")},
	{124, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Secret Exit Level"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Walk-over secret exit.")},
	{48, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll Texture Left"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scrollers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Continuously scrolls the front wall texture left.")},
	{35, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Light Change to 35"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plunges tagged sector into darkness.")},
	{17, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Light Start Blinking"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Starts blinking light in tagged sector.")},
};

constexpr PackDoomSpecialSpec kBoomExtraLineSpecials[] = {
	{208, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WR Silent Teleport (same angle)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Teleports"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Silent teleport preserving player velocity and height.")},
	{242, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Create Fake Ceiling and Floor (Deep Water)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Transfers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfers heights and colormaps from control sector for deep water and 3D bridges.")},
	{244, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "WR Silent Line-to-Line Teleport"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Teleports"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seamless line-to-line silent teleport.")},
	{250, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll Tagged Ceiling"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Scrollers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scrolls ceiling flat by linedef length and angle.")},
	{251, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll Tagged Floor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Scrollers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scrolls floor flat by linedef length and angle.")},
	{252, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Carry Objects on Tagged Floor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Scrollers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Conveyor current pushing things without scrolling the flat.")},
	{253, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll Floor and Carry Objects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Scrollers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Conveyor belt scrolling floor texture and pushing objects.")},
	{255, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll Wall Using Sidedef Offsets"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Scrollers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scrolls wall at speed set by X/Y offsets.")},
	{213, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfer Floor Brightness"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Transfers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets tagged sector floor light level independently of walls.")},
	{261, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfer Ceiling Brightness"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Transfers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets tagged sector ceiling light level independently of walls.")},
	{271, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfer Sky Texture to Tagged Sectors (MBF)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom / MBF Transfers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Applies this linedef's upper texture as the sky for tagged sectors.")},
	{272, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfer Sky Texture Flipped (MBF)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom / MBF Transfers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Applies upper texture horizontally flipped as sky for tagged sectors.")},
};

constexpr PackDoomSpecialSpec kHexenLineSpecials[] = {
	{0, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "None"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "General"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "No action special.")},
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj_StartLine"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First line of an implicit polyobject definition."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mirror Polyobj"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sound Sequence")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj_RotateLeft"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rotates a polyobject counter-clockwise."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Byte Angle")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj_RotateRight"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rotates a polyobject clockwise."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Byte Angle")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj_Move"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slides a polyobject in a byte-angle direction."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Byte Angle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Distance")},
	{7, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj_DoorSwing"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Swinging polyobject door."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Byte Angle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Delay")},
	{8, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj_DoorSlide"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobjects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sliding polyobject door."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Polyobj ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Byte Angle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Distance"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Delay")},
	{10, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door_Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Closes tagged door sector."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door_Open"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens tagged door sector and keeps it open."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed")},
	{12, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door_Raise"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens a door, waits, then closes it."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Close Delay")},
	{13, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door_LockedRaise"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens a locked door if the player holds the specified key."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Close Delay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lock Number")},
	{20, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floor_LowerByValue"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lowers tagged floor by an exact height."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Height")},
	{21, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floor_LowerToLowest"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lowers tagged floor to lowest surrounding floor."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed")},
	{23, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floor_RaiseByValue"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Raises tagged floor by an exact height."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Height")},
	{24, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floor_RaiseToHighest"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Raises tagged floor to highest surrounding floor."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed")},
	{40, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceiling_LowerByValue"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceilings"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lowers tagged ceiling by an exact height."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Height")},
	{41, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceiling_RaiseByValue"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceilings"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Raises tagged ceiling by an exact height."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Height")},
	{62, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plat_DownWaitUpStay"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Platforms"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standard descending lift."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wait Delay")},
	{70, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleports activating actor to destination TID."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Destination TID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag")},
	{74, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Teleport_NewMap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfers player to another map in the hub or campaign."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map Number"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start Position")},
	{80, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ACS_Execute"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scripts"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Runs a numbered ACS script."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script Number"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map Number"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script Arg 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script Arg 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script Arg 3")},
	{110, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light_RaiseByValue"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Raises sector brightness."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Amount")},
	{111, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light_LowerByValue"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lowers sector brightness."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Amount")},
	{112, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light_ChangeToValue"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sets sector brightness directly."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Level")},
	{120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Radius_Quake"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Effects"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shakes the map around matching TIDs."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Intensity"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Duration"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage Radius"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tremor Radius"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Source TID")},
	{129, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "UsePuzzleItem"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Puzzle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Consumes a puzzle item to run an ACS script."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Item Number"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Script Number"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arg 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arg 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Arg 3")},
	{130, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Thing_Activate"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Things"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wakes dormant monsters or activates effects with matching TID."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Thing TID")},
	{135, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Thing_Spawn"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Things"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawns an actor at map spots with matching TID."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Map Spot TID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn Type"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Byte Angle"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "New TID")},
};

constexpr PackDoomSpecialSpec kGZDoomExtraLineSpecials[] = {
	{121, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Line_SetIdentification"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom Lines"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Assigns a line ID and extended flags in Hexen format."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Line ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Extra Flags")},
	{156, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Line_SetPortal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom Portals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Connects two lines as a visual or interactive portal."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target Line ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "This Line ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Portal Type"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plane Anchor")},
	{160, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector_Set3dFloor"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom 3D Floors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Projects this control sector as a solid, swimmable, or translucent 3D floor into tagged sectors."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Target Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Type (1=Solid, 2=Swim)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flags"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alpha (0-255)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Tag Hi-Byte")},
	{181, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plane_Align"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom Slopes"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slopes the front or back floor/ceiling to meet the opposing side."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Floor (1=Front, 2=Back)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ceiling (1=Front, 2=Back)")},
	{182, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Line_Mirror"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Turns a one-sided wall into a reflective mirror.")},
	{208, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "TranslucentLine"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Makes a two-sided line translucent."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Line ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alpha (0-255)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Additive")},
	{209, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfer_Heights"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom-style fake floor/ceiling height transfer."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sector Tag"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flags")},
	{221, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll_Texture_Both"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ZDoom Scrollers"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scrolls a wall texture horizontally and vertically."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Line ID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Left Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Right Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Down Speed"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Up Speed")},
	{243, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exit_Normal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ends the level normally."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start Position")},
	{244, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exit_Secret"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Exits"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ends the level via the secret exit."), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Start Position")},
};

constexpr PackDoomSpecialSpec kDoomSectorSpecials[] = {
	{0, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Normal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "General"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standard sector with no special effect.")},
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Blinks (randomly)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light flickers off randomly.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Blinks (0.5 sec)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast blinking light.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Blinks (1.0 sec)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slow blinking light.")},
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -20% Health and Blink 0.5s"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy damaging floor with fast strobe.")},
	{5, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -10% Health (Hellslime)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medium damaging slime floor.")},
	{7, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -5% Health (Nukage)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light damaging nukage floor.")},
	{8, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Glows"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoothly pulses between sector and lowest neighbour light.")},
	{9, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secrets"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Counts towards the level secret tally when entered.")},
	{10, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door Close Stay (after 30s)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Closes like a door 30 seconds after level start.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -20% Health and End Level"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "E1M8-style damaging floor that exits below 11% health.")},
	{12, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Blinks (0.5 sec synced)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Synchronised fast blinking light.")},
	{13, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Blinks (1.0 sec synced)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Synchronised slow blinking light.")},
	{14, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Door Open Close (after 5 min)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens 5 minutes after level start.")},
	{16, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -20% Health (Super Hellslime)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy damaging lava/slime floor.")},
	{17, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Flickers (fire)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Firelight flicker effect.")},
};

constexpr PackDoomSpecialSpec kBoomExtraSectorSpecials[] = {
	{128, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret (Boom generalized bit)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Generalized"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Combinable secret bit (can combine with damage/lighting).")},
	{256, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Icy / Muddy Friction Enabled (Boom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Generalized"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enables sector friction from linedef 223.")},
	{512, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wind / Pusher Enabled (Boom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Boom Generalized"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Enables Boom wind, current, and push/pull forces.")},
	{4096, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alternate Damage (MBF21)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "MBF21"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Instant-kill or radiation-suit-ignoring MBF21 hazard.")},
};

constexpr PackDoomSpecialSpec kHereticExtraSectorSpecials[] = {
	{4, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll East and Lava Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heretic Hazards"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damaging lava current pushing east.")},
	{15, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Friction Low (Ice)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heretic Terrain"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slippery ice floor.")},
	{25, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll East Slow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heretic Currents"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gentle water current flowing east.")},
	{40, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wind East Weak"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heretic Wind"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weak eastward wind pushing airborne and grounded actors.")},
};

constexpr PackDoomSpecialSpec kHexenSectorSpecials[] = {
	{0, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Normal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "General"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standard Hexen sector.")},
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Phased"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Travelling phased light wave.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Sequence Start"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First sector in a light sequence.")},
	{26, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stairs Special 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stairs"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alternating stair-builder step group 1.")},
	{27, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stairs Special 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stairs"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alternating stair-builder step group 2.")},
	{198, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightning Indoor (strong)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weather"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flashes indoors during MAPINFO lightning.")},
	{199, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lightning Indoor (weak)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weather"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Subtle indoor flash during lightning.")},
	{200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sky 2"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sky"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Uses MAPINFO's secondary sky texture.")},
	{201, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll North Slow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Currents"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slow northward floor current.")},
	{204, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Scroll East Slow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Currents"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slow eastward floor current.")},
	{1024, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret (ZDoom/UDMF)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secrets"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret sector flag for Hexen/UDMF maps.")},
};

constexpr PackTagSpec kIdTech1SmartTags[] = {
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Sky Flats"), LevelFilterTagMatch::Texture, "f_sky*", "F_SKY1"},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Liquids & Nukage"), LevelFilterTagMatch::Texture, "fwater*,nukage*,slime*,lava*,blood*,fltwawa*,fltlava*,fltsludge*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doors & Tracks"), LevelFilterTagMatch::Texture, "bigdoor*,door*,doortrak,exitdoor", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switches"), LevelFilterTagMatch::Texture, "sw1*,sw2*", ""},
	{QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Gates & Midtextures"), LevelFilterTagMatch::Texture, "mid*,step*,support*", ""},
};

constexpr PackFlagSpec kDoom64ThingFlags[] = {
	{0x0001u, "skill12", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skill 1-2 (Be Gentle / Bring It On)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on easy difficulties.")},
	{0x0002u, "skill3", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skill 3 (I Own Doom)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on normal difficulty.")},
	{0x0004u, "skill45", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Skill 4-5 (Watch Me Die)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears on hard difficulties.")},
	{0x0008u, "ambush", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ambush / Deaf"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monster waits for line of sight.")},
	{0x0010u, "multiplayer", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Multiplayer Only"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Appears only in multiplayer.")},
	{0x0020u, "spawn-on-trigger", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn on Trigger"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Remains absent until spawned by a macro or trigger matching its TID.")},
	{0x0040u, "trigger-on-touch", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trigger on Touch"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires linedef/macro special matching TID when touched or picked up.")},
	{0x0080u, "trigger-on-death", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trigger on Death"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires macro matching TID when all monsters with this TID die.")},
	{0x0100u, "nightmare", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nightmare Variant"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Renders translucent with doubled speed and health (Doom 64 Nightmare flag).")},
};

constexpr PackFlagSpec kDoom64LinedefFlags[] = {
	{0x0001u, "impassable", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Impassable"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks players and monsters.")},
	{0x0002u, "block-monsters", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Block Monsters"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Blocks monsters while allowing players through.")},
	{0x0004u, "two-sided", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Two-Sided"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Connects front and back sectors.")},
	{0x0008u, "upper-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Upper Unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Anchors upper wall texture from top.")},
	{0x0010u, "lower-unpegged", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lower Unpegged"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Anchors lower wall texture from bottom.")},
	{0x0020u, "secret", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws as solid wall on the automap.")},
	{0x0040u, "block-sound", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Block Sound"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Second boundary stops monster sound propagation.")},
	{0x0080u, "not-on-map", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hidden on Automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Never drawn on the automap.")},
	{0x0100u, "already-on-map", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Initially Shown on Automap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shown on automap from level start.")},
	{0x0200u, "render-midtex", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Render Midtexture"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Draws midtexture across a two-sided linedef (Doom 64).")},
	{0x0400u, "no-occlusion", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "No Occlusion"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Prevents closed doors/sky walls from occluding behind the line.")},
	{0x0800u, "block-projectiles", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Block Projectiles"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Stops projectiles and hitscans.")},
	{0x1000u, "mirror-horiz", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mirror Horizontally"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flips wall texture horizontally.")},
	{0x2000u, "mirror-vert", QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mirror Vertically"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Flips wall texture vertically.")},
};

constexpr PackDoomThingSpec kDoom64ExtraThings[] = {
	{64, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Nightmare Imp"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monsters"), 20, 56, 150, 90, 220, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Translucent high-speed purple Doom 64 Imp firing fast violet plasma bolts.")},
	{2027, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Unmaker"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Weapons"), 20, 16, 255, 80, 80, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Ancient demonic laser weapon powered up by the three Demon Keys.")},
	{3007, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Mother Demon"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Bosses"), 60, 110, 255, 50, 120, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Final boss of Doom 64 firing homing fireballs and ground flame waves.")},
	{4001, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Orange Demon Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 24, 255, 160, 40, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "First Demon Artifact upgrading the Unmaker fire rate and closing Hectic/Absolution gates.")},
	{4002, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Purple Demon Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 24, 190, 80, 255, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Second Demon Artifact splitting the Unmaker beam into twin streams.")},
	{4003, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cyan Demon Key"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Artifacts"), 20, 24, 70, 220, 255, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Third Demon Artifact firing triple-beam Unmaker lasers.")},
	{899, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Macro Camera"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Logic"), 16, 16, 100, 210, 255, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Cutscene/macro viewpoint targeted by Doom 64 camera specials.")},
	{900, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Dart Shooter"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Logic"), 16, 16, 255, 140, 60, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wall trap spawning darts or fireballs when triggered by a Doom 64 macro.")},
	{901, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Laser Emitter"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Logic"), 16, 16, 255, 60, 60, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 laser beam trap source.")},
};

constexpr PackDoomSpecialSpec kDoom64LineSpecials[] = {
	{200, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Modify Light Colour"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Copies Doom 64 RGB sector lighting from a control sector into the tagged sector.")},
	{201, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Set Camera View"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Macros"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switches player camera to the Macro Camera with matching TID.")},
	{202, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Move Camera"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Macros"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pans the active Doom 64 macro camera toward a target TID.")},
	{204, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawn Thing by TID"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Macros"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Spawns hidden Spawn-on-Trigger things carrying the matching TID.")},
	{214, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fire Dart / Projectile"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Traps"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fires a dart trap from Dart Shooters with the matching TID.")},
	{218, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Modify Line Flags"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Macros"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Copies linedef blocking/rendering flags onto tagged lines.")},
	{223, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Trigger Macro 1"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Macros"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Executes Doom 64 scripted macro sequence #1 (256+ selects additional macros).")},
	{241, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Split Door Open"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens a Doom 64 split floor-and-ceiling door simultaneously.")},
	{242, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Split Door Raise"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Doom 64 Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens a split door, waits, and closes floor and ceiling back together.")},
};

constexpr PackDoomSpecialSpec kDoom64SectorSpecials[] = {
	{0, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Normal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "General"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standard Doom 64 RGB-lit sector.")},
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Flicker (Random)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Randomly flickers sector lighting.")},
	{2, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Strobe (Fast)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Fast strobe light pulse.")},
	{3, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Strobe (Slow)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Slow strobe light pulse.")},
	{5, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -10% Health"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medium damaging slime or lava sector.")},
	{7, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -5% Health"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light damaging nukage sector.")},
	{8, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Glow"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Smoothly oscillates sector light level.")},
	{9, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secrets"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Counts toward the level secret percentage.")},
	{16, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -20% Health"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy damaging lava floor.")},
	{17, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Light Glow (256-unit)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Wide-range Doom 64 pulsing glow.")},
	{202, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Firelight Flicker"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Lighting"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Organic torch/firelight sector flicker.")},
};

constexpr PackDoomSpecialSpec kStrifeLineSpecials[] = {
	{1, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DR Door Open Wait Close"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standard repeatable door.")},
	{11, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Change Map (Hub Exit)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Hubs"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transitions to the map number encoded in the tag.")},
	{40, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Split Door Open"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Splits floor down and ceiling up simultaneously.")},
	{144, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "DR Sliding Door"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Horizontally sliding Strife tech door.")},
	{145, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Change Map (Tag Spot)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Hubs"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Hub exit selecting destination map and arrival spot.")},
	{148, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Raise Alarm"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Security"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Triggers Order base alarm and alerts nearby Acolytes and Turrets.")},
	{150, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Raise Alarm (Noise)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Security"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Alerts guards and plays the base Klaxon siren.")},
	{154, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "S1 Forcefield Deactivate"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Security"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Disables lethal Order energy forcefields with the matching tag.")},
	{174, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Split Door Open (Monsters)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Doors"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Monster-usable Strife split door.")},
	{182, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "G1 Break Glass"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Destructibles"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Shatters glass pane when shot and fires tagged sector.")},
	{186, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Hub Exit (One-Way)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Hubs"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Transfers to next Strife map on front-side crossing.")},
	{187, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Clear Forcefield (Quest)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Quests"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Clears tagged forcefield when the required quest token is held.")},
	{188, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Open Door (Quest)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Quests"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens tagged door once the player holds the required quest item.")},
	{196, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Trigger Dialogue / Log"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Quests"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Plays Blackbird voice transmission and updates mission log.")},
	{204, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Change Music"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Audio"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Switches active level soundtrack.")},
	{212, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Destroy Power Crystal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Quests"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Completes Power Station sabotage objective when triggered.")},
	{227, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Close Door (Quest)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Quests"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Seals tagged door once quest state is active.")},
	{230, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "W1 Open Door (Sigil)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Quests"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Opens final Order sanctuary doors when holding the Sigil.")},
};

constexpr PackDoomSpecialSpec kStrifeSectorSpecials[] = {
	{0, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Normal"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "General"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Standard Strife sector.")},
	{5, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -10% Health"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Medium damaging floor.")},
	{9, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secret"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Secrets"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Counts toward secrets.")},
	{15, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Instant Death (Chasm / Crush)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Hazards"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Kills actors entering the sector.")},
	{16, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Damage -20% Health (Order Core)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Hazards"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Heavy radiation/energy hazard.")},
	{18, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Current East"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Strife Currents"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Pushes player eastward through water/sewers.")},
};

constexpr PackDoomSpecialSpec kId24ExtraLineSpecials[] = {
	{2048, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Offset Floor Texture"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Offsets tagged sector floor flat by linedef length and direction.")},
	{2049, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Offset Ceiling Texture"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Offsets tagged sector ceiling flat by linedef length and direction.")},
	{2050, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Rotate Floor Texture"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rotates tagged sector floor flat to match linedef angle.")},
	{2051, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Rotate Ceiling Texture"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Rotates tagged sector ceiling flat to match linedef angle.")},
	{2057, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Set Sector Tint / Colourmap"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Visuals"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Applies an ID24 colourmap tint to tagged sectors.")},
	{2069, QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Change Music (Repeatable)"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "ID24 Audio"), QT_TRANSLATE_NOOP("SlopStudioGamePacks", "Changes music track when crossed (ID24 extended special).")},
};

LevelGamePack makeBaseDoomPack(const QString& id, const QString& displayName, const QString& shortName, int year, const QString& developer,
	const QString& description, const QString& gameKey, const QStringList& expectedWads, const QString& mapMarker, const QString& paletteId,
	const QString& wall, const QString& floor, const QString& ceiling, const QString& sky)
{
	LevelGamePack pack;
	pack.id = id;
	pack.displayName = displayName;
	pack.shortName = shortName;
	pack.engineFamily = GameEngineFamily::IdTech1;
	pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "idTech 1 (Doom Engine)");
	pack.releaseYear = year;
	pack.developer = developer;
	pack.description = description;
	pack.gameKey = gameKey;
	pack.expectedPackages = expectedWads;
	pack.mapFormat = LevelMapFormat::DoomWad;
	pack.defaultDialect = LevelPackMapDialect::DoomBinary;
	pack.supportedDialects = {LevelPackMapDialect::DoomBinary, LevelPackMapDialect::DoomUdmf};
	pack.defaultMapMarker = mapMarker;
	pack.udmfNamespace = QStringLiteral("doom");
	pack.paletteId = paletteId;
	pack.softBoundsExtent = 32768.0;
	pack.playerHull = {{-16.0, -16.0, 0.0}, {16.0, 16.0, 56.0}, 41.0};
	pack.materials.wall = wall;
	pack.materials.floor = floor;
	pack.materials.ceiling = ceiling;
	pack.materials.sky = sky;
	pack.materials.defaultScale = 1.0;
	pack.compiler = {QStringLiteral("zdbsp"), {}, {}, QStringLiteral("wad"), QStringLiteral("-file")};
	pack.doomThingFlags = makePackDoomFlags(kDoomThingFlags);
	pack.doomLinedefFlags = makePackDoomFlags(kDoomLinedefFlags);
	pack.doomLineSpecials = makePackDoomSpecials(kDoomLineSpecials);
	pack.doomSectorSpecials = makePackDoomSpecials(kDoomSectorSpecials);
	pack.filterTags = makePackFilterTags(kIdTech1SmartTags, QStringLiteral("builtin:pack:%1").arg(id));
	return pack;
}

} // namespace

void appendIdTech1GamePacks(QVector<LevelGamePack>* games)
{
	// 1. Doom / The Ultimate Doom
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("doom"),
			QCoreApplication::translate("SlopStudioGamePacks", "Doom / The Ultimate Doom"),
			QCoreApplication::translate("SlopStudioGamePacks", "Doom"),
			1993,
			QStringLiteral("id Software"),
			QCoreApplication::translate("SlopStudioGamePacks", "Classic episodic Doom (E1M1–E4M9) with complete Doom 1 thing, linedef special, and sector special catalogues."),
			QStringLiteral("doom"),
			{QStringLiteral("doom.wad"), QStringLiteral("doom1.wad"), QStringLiteral("freedoom1.wad")},
			QStringLiteral("E1M1"),
			QStringLiteral("doom"),
			QStringLiteral("STARTAN3"),
			QStringLiteral("FLOOR4_8"),
			QStringLiteral("CEIL3_5"),
			QStringLiteral("F_SKY1"));
		pack.doomThings = makePackDoomThings(kDoom1Things);
		games->push_back(std::move(pack));
	}

	// 2. Doom II: Hell on Earth (+ Final Doom / Freedoom Phase 2)
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("doom2"),
			QCoreApplication::translate("SlopStudioGamePacks", "Doom II: Hell on Earth"),
			QCoreApplication::translate("SlopStudioGamePacks", "Doom II"),
			1994,
			QStringLiteral("id Software"),
			QCoreApplication::translate("SlopStudioGamePacks", "Doom II (MAP01–MAP32), Final Doom, and Freedoom Phase 2 with the full Doom II monster, Super Shotgun, Megasphere, and special roster."),
			QStringLiteral("doom"),
			{QStringLiteral("doom2.wad"), QStringLiteral("plutonia.wad"), QStringLiteral("tnt.wad"), QStringLiteral("freedoom2.wad")},
			QStringLiteral("MAP01"),
			QStringLiteral("doom"),
			QStringLiteral("STARTAN3"),
			QStringLiteral("FLOOR4_8"),
			QStringLiteral("CEIL3_5"),
			QStringLiteral("F_SKY1"));
		pack.doomThings = makePackDoomThings(kDoom1Things);
		pack.doomThings += makePackDoomThings(kDoom2ExtraThings);
		games->push_back(std::move(pack));
	}

	// 3. Heretic: Shadow of the Serpent Riders
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("heretic"),
			QCoreApplication::translate("SlopStudioGamePacks", "Heretic: Shadow of the Serpent Riders"),
			QCoreApplication::translate("SlopStudioGamePacks", "Heretic"),
			1994,
			QStringLiteral("Raven Software"),
			QCoreApplication::translate("SlopStudioGamePacks", "Dark fantasy Doom-engine game with artifacts, inventory items, wind/current sectors, and Heretic's full monster and weapon roster."),
			QStringLiteral("heretic-hexen"),
			{QStringLiteral("heretic.wad")},
			QStringLiteral("E1M1"),
			QStringLiteral("heretic"),
			QStringLiteral("GRSTNPB"),
			QStringLiteral("FLOOR03"),
			QStringLiteral("FLOOR04"),
			QStringLiteral("F_SKY1"));
		pack.udmfNamespace = QStringLiteral("heretic");
		pack.doomThings = makePackDoomThings(kHereticThings);
		pack.doomSectorSpecials += makePackDoomSpecials(kHereticExtraSectorSpecials);
		games->push_back(std::move(pack));
	}

	// 4. Hexen: Beyond Heretic
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("hexen"),
			QCoreApplication::translate("SlopStudioGamePacks", "Hexen: Beyond Heretic"),
			QCoreApplication::translate("SlopStudioGamePacks", "Hexen"),
			1995,
			QStringLiteral("Raven Software"),
			QCoreApplication::translate("SlopStudioGamePacks", "Hub-based Hexen binary format with ACS scripting (BEHAVIOR), polyobjects, class-filtered spawns, and parameterized action specials."),
			QStringLiteral("heretic-hexen"),
			{QStringLiteral("hexen.wad"), QStringLiteral("hexdd.wad")},
			QStringLiteral("MAP01"),
			QStringLiteral("hexen"),
			QStringLiteral("FOREST01"),
			QStringLiteral("F_009"),
			QStringLiteral("F_082"),
			QStringLiteral("F_SKY"));
		pack.defaultDialect = LevelPackMapDialect::HexenBinary;
		pack.supportedDialects = {LevelPackMapDialect::HexenBinary, LevelPackMapDialect::DoomUdmf};
		pack.udmfNamespace = QStringLiteral("hexen");
		pack.playerHull = {{-16.0, -16.0, 0.0}, {16.0, 16.0, 64.0}, 48.0};
		pack.doomThingFlags = makePackDoomFlags(kHexenThingFlags);
		pack.doomLinedefFlags = makePackDoomFlags(kHexenLinedefFlags);
		pack.doomThings = makePackDoomThings(kHexenThings);
		pack.doomLineSpecials = makePackDoomSpecials(kHexenLineSpecials);
		pack.doomSectorSpecials = makePackDoomSpecials(kHexenSectorSpecials);
		games->push_back(std::move(pack));
	}

	// 5. Strife: Quest for the Sigil
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("strife"),
			QCoreApplication::translate("SlopStudioGamePacks", "Strife: Quest for the Sigil"),
			QCoreApplication::translate("SlopStudioGamePacks", "Strife"),
			1996,
			QStringLiteral("Rogue Entertainment"),
			QCoreApplication::translate("SlopStudioGamePacks", "Hub-driven action-RPG on the Doom engine featuring NPCs, Order troops, jump-over railings, translucency flags, and the Sigil."),
			QStringLiteral("strife"),
			{QStringLiteral("strife1.wad"), QStringLiteral("voices.wad")},
			QStringLiteral("MAP01"),
			QStringLiteral("doom"),
			QStringLiteral("BRKGRY01"),
			QStringLiteral("F_CONC01"),
			QStringLiteral("F_CONC02"),
			QStringLiteral("F_SKY001"));
		pack.udmfNamespace = QStringLiteral("strife");
		pack.doomThingFlags = makePackDoomFlags(kStrifeThingFlags);
		pack.doomLinedefFlags = makePackDoomFlags(kStrifeLinedefFlags);
		pack.doomThings = makePackDoomThings(kStrifeThings);
		pack.doomLineSpecials = makePackDoomSpecials(kStrifeLineSpecials);
		pack.doomSectorSpecials = makePackDoomSpecials(kStrifeSectorSpecials);
		games->push_back(std::move(pack));
	}

	// 6. Doom 64 / Remaster (Midway / Nightdive)
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("doom64"),
			QCoreApplication::translate("SlopStudioGamePacks", "Doom 64 / Remaster"),
			QCoreApplication::translate("SlopStudioGamePacks", "Doom 64"),
			1997,
			QStringLiteral("Midway / Nightdive Studios"),
			QCoreApplication::translate("SlopStudioGamePacks", "Atmospheric Doom 64 campaign and 2020 Remaster with RGB sector lighting, scripted macros, Nightmare Imp, Mother Demon, Unmaker, and Demon Keys."),
			QStringLiteral("doom64"),
			{QStringLiteral("doom64.wad")},
			QStringLiteral("MAP01"),
			QStringLiteral("doom"),
			QStringLiteral("STN_01"),
			QStringLiteral("FLAT01"),
			QStringLiteral("FLAT02"),
			QStringLiteral("F_SKY1"));
		pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "idTech 1 (Doom 64 / KEX)");
		pack.doomThingFlags = makePackDoomFlags(kDoom64ThingFlags);
		pack.doomLinedefFlags = makePackDoomFlags(kDoom64LinedefFlags);
		for (const LevelPackDoomThing& base : makePackDoomThings(kDoom1Things)) {
			// Doom 64 omits the Spider Mastermind (7).
			if (base.type == 7) {
				continue;
			}
			pack.doomThings.push_back(base);
		}
		for (const LevelPackDoomThing& extra : makePackDoomThings(kDoom2ExtraThings)) {
			// Doom 64 replaces Arch-Vile (64) with Nightmare Imp and omits Chaingunner/Revenant/Keen/SS/Icon of Sin.
			if (extra.type == 64 || extra.type == 65 || extra.type == 66 || extra.type == 72 || extra.type == 84
				|| extra.type == 87 || extra.type == 88 || extra.type == 89) {
				continue;
			}
			pack.doomThings.push_back(extra);
		}
		pack.doomThings += makePackDoomThings(kDoom64ExtraThings);
		pack.doomLineSpecials += makePackDoomSpecials(kDoom64LineSpecials);
		pack.doomSectorSpecials = makePackDoomSpecials(kDoom64SectorSpecials);
		games->push_back(std::move(pack));
	}

	// 6. Chex Quest
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("chex-quest"),
			QCoreApplication::translate("SlopStudioGamePacks", "Chex Quest"),
			QCoreApplication::translate("SlopStudioGamePacks", "Chex Quest"),
			1996,
			QStringLiteral("Digital Cafe"),
			QCoreApplication::translate("SlopStudioGamePacks", "Family-friendly Doom total conversion featuring the Chex Warrior, Zorchers, and Flemoids."),
			QStringLiteral("doom"),
			{QStringLiteral("chex.wad"), QStringLiteral("chex3.wad")},
			QStringLiteral("E1M1"),
			QStringLiteral("doom"),
			QStringLiteral("STARTAN3"),
			QStringLiteral("FLOOR4_8"),
			QStringLiteral("CEIL3_5"),
			QStringLiteral("F_SKY1"));
		pack.doomThings = makePackDoomThings(kChexQuestThings);
		games->push_back(std::move(pack));
	}

	// 7. GZDoom / UDMF (Doom)
	{
		LevelGamePack pack = makeBaseDoomPack(QStringLiteral("doom-udmf"),
			QCoreApplication::translate("SlopStudioGamePacks", "GZDoom / UDMF (Doom)"),
			QCoreApplication::translate("SlopStudioGamePacks", "UDMF"),
			2008,
			QCoreApplication::translate("SlopStudioGamePacks", "ZDoom / GZDoom Community"),
			QCoreApplication::translate("SlopStudioGamePacks", "Universal Doom Map Format (TEXTMAP) in the zdoom namespace with full Doom II actors, dynamic lights, slopes, 3D floors, portals, and ACS action specials."),
			QStringLiteral("doom"),
			{QStringLiteral("doom2.wad"), QStringLiteral("doom.wad"), QStringLiteral("freedoom2.wad")},
			QStringLiteral("MAP01"),
			QStringLiteral("doom"),
			QStringLiteral("STARTAN3"),
			QStringLiteral("FLOOR4_8"),
			QStringLiteral("CEIL3_5"),
			QStringLiteral("F_SKY1"));
		pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "idTech 1 (GZDoom / UDMF)");
		pack.defaultDialect = LevelPackMapDialect::DoomUdmf;
		pack.supportedDialects = {LevelPackMapDialect::DoomUdmf, LevelPackMapDialect::HexenBinary};
		pack.udmfNamespace = QStringLiteral("zdoom");
		pack.compiler = {QStringLiteral("zdbsp"), {QStringLiteral("-X")}, {}, QStringLiteral("pk3"), QStringLiteral("-file")};
		pack.doomThingFlags = makePackDoomFlags(kHexenThingFlags);
		pack.doomLinedefFlags = makePackDoomFlags(kHexenLinedefFlags);
		pack.doomThings = makePackDoomThings(kDoom1Things);
		pack.doomThings += makePackDoomThings(kDoom2ExtraThings);
		pack.doomThings += makePackDoomThings(kGZDoomThings);
		pack.doomLineSpecials = makePackDoomSpecials(kHexenLineSpecials);
		pack.doomLineSpecials += makePackDoomSpecials(kGZDoomExtraLineSpecials);
		pack.doomSectorSpecials = makePackDoomSpecials(kHexenSectorSpecials);
		games->push_back(std::move(pack));
	}
}

void appendIdTech1ModPacks(QVector<LevelModPack>* mods)
{
	// 1. Boom / MBF / MBF21
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-boom-mbf21");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Boom / MBF / MBF21");
		mod.shortName = QStringLiteral("MBF21");
		mod.parentGamePackIds = {QStringLiteral("doom"), QStringLiteral("doom2")};
		mod.releaseYear = 2021;
		mod.author = QCoreApplication::translate("SlopStudioGamePacks", "TeamTNT / MBF / MBF21 Standard");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Adds Boom deep-water transfers, scrollers, silent teleports, MBF sky transfers, Helper Dog, and MBF21 actor/line flags.");
		mod.extraDoomThingFlags = makePackDoomFlags(kBoomExtraThingFlags);
		mod.extraDoomLinedefFlags = makePackDoomFlags(kBoomExtraLinedefFlags);
		mod.extraDoomThings = makePackDoomThings(kBoomMbf21Things, mod.id);
		mod.extraDoomLineSpecials = makePackDoomSpecials(kBoomExtraLineSpecials, mod.id);
		mod.extraDoomSectorSpecials = makePackDoomSpecials(kBoomExtraSectorSpecials, mod.id);
		mods->push_back(std::move(mod));
	}

	// 2. Legacy of Rust / ID24
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-id24");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Legacy of Rust / ID24");
		mod.shortName = QStringLiteral("ID24");
		mod.parentGamePackIds = {QStringLiteral("doom2"), QStringLiteral("doom-udmf")};
		mod.releaseYear = 2024;
		mod.author = QStringLiteral("id Software / Nightdive Studios");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Adds the ID24 specification's Legacy of Rust monsters (Ghoul, Banshee, Mindweaver, Shocktrooper, Vassago, Tyrant) and weapons (Incinerator, Calamity Blade).");
		mod.extraPackages = {QStringLiteral("id1.wad"), QStringLiteral("id1-res.wad")};
		mod.extraDoomThingFlags = makePackDoomFlags(kBoomExtraThingFlags);
		mod.extraDoomLinedefFlags = makePackDoomFlags(kBoomExtraLinedefFlags);
		mod.extraDoomThings = makePackDoomThings(kId24Things, mod.id);
		mod.extraDoomLineSpecials = makePackDoomSpecials(kBoomExtraLineSpecials, mod.id);
		mod.extraDoomLineSpecials += makePackDoomSpecials(kId24ExtraLineSpecials, mod.id);
		mod.extraDoomSectorSpecials = makePackDoomSpecials(kBoomExtraSectorSpecials, mod.id);
		mods->push_back(std::move(mod));
	}

	// 3. ZDoom / GZDoom Extensions
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-gzdoom");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "ZDoom / GZDoom Extensions");
		mod.shortName = QStringLiteral("GZDoom");
		mod.parentGamePackIds = {QStringLiteral("doom"), QStringLiteral("doom2"), QStringLiteral("heretic"), QStringLiteral("hexen"), QStringLiteral("strife"), QStringLiteral("chex-quest")};
		mod.releaseYear = 2005;
		mod.author = QCoreApplication::translate("SlopStudioGamePacks", "ZDoom / GZDoom Team");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Layers GZDoom dynamic lights, slopes, 3D floors, portals, skybox viewpoints, cameras, patrol points, sector actions, and ACS action specials.");
		mod.udmfNamespaceOverride = QStringLiteral("zdoom");
		mod.extraDoomThings = makePackDoomThings(kGZDoomThings, mod.id);
		mod.extraDoomLineSpecials = makePackDoomSpecials(kGZDoomExtraLineSpecials, mod.id);
		mods->push_back(std::move(mod));
	}

	// 4. Hexen: Deathkings of the Dark Citadel
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-hexen-deathkings");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Hexen: Deathkings of the Dark Citadel");
		mod.shortName = QCoreApplication::translate("SlopStudioGamePacks", "Deathkings");
		mod.parentGamePackIds = {QStringLiteral("hexen")};
		mod.releaseYear = 1996;
		mod.author = QStringLiteral("Raven Software");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Official Hexen expansion pack adding three dark hubs and multiplayer arenas built on hexdd.wad.");
		mod.extraPackages = {QStringLiteral("hexdd.wad")};
		mods->push_back(std::move(mod));
	}

	// 5. Final Doom (TNT: Evilution & The Plutonia Experiment)
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-final-doom");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Final Doom (TNT & Plutonia)");
		mod.shortName = QCoreApplication::translate("SlopStudioGamePacks", "Final Doom");
		mod.parentGamePackIds = {QStringLiteral("doom2")};
		mod.releaseYear = 1996;
		mod.author = QStringLiteral("TeamTNT / Dario & Milo Casali");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Official Doom II standalone episodes TNT: Evilution (tnt.wad) and The Plutonia Experiment (plutonia.wad).");
		mod.extraPackages = {QStringLiteral("tnt.wad"), QStringLiteral("plutonia.wad")};
		mods->push_back(std::move(mod));
	}

	// 6. SIGIL & SIGIL II
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-sigil");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "SIGIL & SIGIL II");
		mod.shortName = QStringLiteral("SIGIL");
		mod.parentGamePackIds = {QStringLiteral("doom")};
		mod.releaseYear = 2019;
		mod.author = QStringLiteral("John Romero");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Unofficial fifth and sixth episodes (E5M1–E5M9, E6M1–E6M9) for The Ultimate Doom with classic shootable evil-eye switches.");
		mod.extraPackages = {QStringLiteral("sigil.wad"), QStringLiteral("sigil2.wad")};
		mods->push_back(std::move(mod));
	}

	// 7. Zandronum / Skulltag Multiplayer & CTF
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-zandronum-ctf");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Zandronum / Skulltag CTF & Runes");
		mod.shortName = QStringLiteral("Zandronum");
		mod.parentGamePackIds = {QStringLiteral("doom2"), QStringLiteral("doom-udmf")};
		mod.releaseYear = 2012;
		mod.author = QCoreApplication::translate("SlopStudioGamePacks", "Zandronum / Skulltag Team");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Adds team starts, Red/Blue/White CTF flags, Skulltag weapons (Minigun, Grenade Launcher, Railgun, BFG10K), and multiplayer Runes.");
		mod.extraDoomThings = makePackDoomThings(kZandronumCtfThings, mod.id);
		mods->push_back(std::move(mod));
	}

	// 8. Brutal Doom / Project Brutality
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-brutal-doom");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Brutal Doom / Project Brutality");
		mod.shortName = QCoreApplication::translate("SlopStudioGamePacks", "Brutal Doom");
		mod.parentGamePackIds = {QStringLiteral("doom"), QStringLiteral("doom2"), QStringLiteral("doom-udmf")};
		mod.releaseYear = 2010;
		mod.author = QCoreApplication::translate("SlopStudioGamePacks", "Sergeant Mark IV / PB Team");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "GZDoom gameplay overhaul adding friendly/captive marines and ZDoom map compatibility.");
		mod.extraDoomThings = makePackDoomThings(kBrutalDoomThings, mod.id);
		mods->push_back(std::move(mod));
	}

	// 9. OTEX / Modern MBF21 Megawads (Eviternity, Valiant, Ancient Aliens)
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-otex-eviternity");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "OTEX / Modern MBF21 Megawads");
		mod.shortName = QStringLiteral("OTEX/MBF21");
		mod.parentGamePackIds = {QStringLiteral("doom2"), QStringLiteral("doom-udmf")};
		mod.releaseYear = 2019;
		mod.author = QCoreApplication::translate("SlopStudioGamePacks", "Doom Community (OTEX / MBF21)");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Modern Boom/MBF21 mapping baseline used by Eviternity, Valiant, Ancient Aliens, and OTEX texture projects.");
		mod.extraPackages = {QStringLiteral("OTEX_1.1.WAD")};
		mod.extraDoomThingFlags = makePackDoomFlags(kBoomExtraThingFlags);
		mod.extraDoomLinedefFlags = makePackDoomFlags(kBoomExtraLinedefFlags);
		mod.extraDoomThings = makePackDoomThings(kBoomMbf21Things, mod.id);
		mod.extraDoomLineSpecials = makePackDoomSpecials(kBoomExtraLineSpecials, mod.id);
		mod.extraDoomSectorSpecials = makePackDoomSpecials(kBoomExtraSectorSpecials, mod.id);
		mods->push_back(std::move(mod));
	}

	// 10. Doom II: No Rest for the Living
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-doom2-nrftl");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Doom II: No Rest for the Living");
		mod.shortName = QCoreApplication::translate("SlopStudioGamePacks", "NRFTL");
		mod.parentGamePackIds = {QStringLiteral("doom2")};
		mod.releaseYear = 2010;
		mod.author = QStringLiteral("Nerve Software");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Official nine-map Doom II expansion episode (MAP01–MAP09 in nerve.wad) bundled with Doom 3 BFG Edition and Doom + Doom II.");
		mod.extraPackages = {QStringLiteral("nerve.wad")};
		mods->push_back(std::move(mod));
	}

	// 11. Doom 64: The Lost Levels
	{
		LevelModPack mod;
		mod.id = QStringLiteral("mod-doom64-lost-levels");
		mod.displayName = QCoreApplication::translate("SlopStudioGamePacks", "Doom 64: The Lost Levels");
		mod.shortName = QCoreApplication::translate("SlopStudioGamePacks", "Lost Levels");
		mod.parentGamePackIds = {QStringLiteral("doom64")};
		mod.releaseYear = 2020;
		mod.author = QStringLiteral("Nightdive Studios");
		mod.description = QCoreApplication::translate("SlopStudioGamePacks", "Official seven-map 2020 remaster epilogue bridging Doom 64's Mother Demon finale into the modern Doom timeline.");
		mod.extraPackages = {QStringLiteral("doom64.wad")};
		mods->push_back(std::move(mod));
	}
}

} // namespace slopstudio::detail
