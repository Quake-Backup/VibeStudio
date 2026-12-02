#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct LevelGamePacksCliResult {
	int exitCode = 0;
	QString error;
	QJsonObject payload;
	QStringList lines;
};

// map packs: list built-in (and optional --custom-dir) idTech 1-4 game packs
// and mod packs, filtered by optional --engine idtech1|idtech2|idtech3|idtech4
// or --game <gamePackId>.
LevelGamePacksCliResult runLevelMapPacks(const QStringList& arguments);

// map pack-inspect: resolve a game pack with zero or more compatible --mods
// (or repeatable --mod), inspect a specific --class or --thing, or export the
// resolved pack via --export-json, --export-fgd, or --export-def.
LevelGamePacksCliResult runLevelMapPackInspect(const QStringList& arguments);

// map pack-detect: detect the best matching idTech 1-4 game pack and mod packs
// for an existing map file or Doom WAD.
LevelGamePacksCliResult runLevelMapPackDetect(const QStringList& arguments);

} // namespace slopstudio::cli
