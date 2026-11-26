#pragma once

// A minimal starter catalogue for idTech4 maps (Doom 3 and its family), used
// only when neither the project nor the active game installation provides any
// `def/*.def` entityDef declarations.
//
// It is deliberately small: the core classes a map needs (worldspawn, player
// starts, lights, the common func_, trigger_ and target_ classes, path
// corners, speakers and locations), each with the spawn class that runs it
// and the spawn keys its Spawn() function reads. The facts come from id
// Software's GPL DOOM-3 game source; every description is SlopStudio's own
// wording. A real game's definitions carry far more classes and keys and
// always replace these.
//
// The classes are written as synthetic entityDef declarations and go through
// the same reader as a game's .def files, so they carry the same editor
// hints (editor_color, editor_mins/maxs, editor_usage, editor_var ...),
// spawn classes and defaults a game's own catalogue would.

#include "core/entity_definitions.h"
#include "core/level_map.h"

#include <QString>

namespace slopstudio {

// The source path the built-in classes name ("builtin:idtech4").
[[nodiscard]] QString builtinIdTech4EntityCatalogueSource();

// Every class of the built-in idTech4 catalogue, sorted by class name.
[[nodiscard]] EntityDefinitionCatalogue builtinIdTech4EntityDefinitions();

// The built-in classes for an open map: this idTech4 set for an idTech4 map
// (levelMapIsIdTech4), else the Quake-family catalogue builtinEntityGameForMap
// (core/entity_builtin_catalogue.h) picks. Callers that fall back to built-in
// classes, such as the `map` CLI commands, use this so an idTech4 map never
// gets Quake III's classes.
[[nodiscard]] EntityDefinitionCatalogue builtinEntityDefinitionsForMap(const LevelMapDocument& document);

} // namespace slopstudio
