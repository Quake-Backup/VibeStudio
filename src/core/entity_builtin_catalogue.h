#pragma once

// Starter entity catalogues for the three Quake-family games, used when a
// project has no .def, .fgd or .ent files of its own.
//
// The class names, keys, spawnflag bits, sizes and editor colours are the
// games' own interface (from the GPL id Software sources: the Quake QuakeC
// progs, the Quake II game DLL and the Quake III game module); the
// descriptions are SlopStudio's own words. Definitions the user loads always
// replace these.

#include "core/entity_definitions.h"
#include "core/level_map.h"

#include <QString>

namespace slopstudio {

enum class BuiltinEntityGame {
	Quake,
	Quake2,
	Quake3,
};

[[nodiscard]] QString builtinEntityGameId(BuiltinEntityGame game);
[[nodiscard]] QString builtinEntityGameDisplayName(BuiltinEntityGame game);
[[nodiscard]] bool builtinEntityGameFromId(const QString& id, BuiltinEntityGame* out);

// The game whose classes suit an open map: Quake III for Quake III maps;
// Quake II for maps with Quake II evidence (its target header, folder-style
// texture names without a wad key, or classes only Quake II has); else Quake.
[[nodiscard]] BuiltinEntityGame builtinEntityGameForMap(const LevelMapDocument& document);

// Whether a Quake-format map is to be built as a Quake II map: the one answer
// for everything that chooses a compiler target (levelBuildTargetForDocument,
// compilerRequestForLevelMap, the build pipelines). It must not guess, since a
// Quake map compiled for Quake II loads in neither game, so it reads the
// evidence more strictly than builtinEntityGameForMap() does:
// 1. What the map declares decides alone (quakeMapDeclaredGame): SlopStudio's
//    target line or TrenchBroom's "// Game: Quake 2" is Quake II, and
//    TrenchBroom naming any other game is not.
// 2. Otherwise anything only Quake has rules Quake II out: a class only the
//    Quake catalogue defines, a worldspawn wad or _wad key, or worldtype.
// 3. Otherwise it is Quake II when an entity uses a class only the Quake II
//    catalogue defines, or when faces carry Quake II's contents, flags and
//    value fields and most texture names sit in folders. Folder names alone,
//    which newer Quake compilers also read, are not enough.
// False for every other map format.
[[nodiscard]] bool levelMapTargetsQuake2(const LevelMapDocument& document);

// Every class of the game's catalogue, sorted by class name, with
// sourcePaths naming the built-in catalogue rather than a file.
[[nodiscard]] EntityDefinitionCatalogue builtinEntityDefinitions(BuiltinEntityGame game);

} // namespace slopstudio
