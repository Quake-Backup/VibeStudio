#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct LevelMapRepairCliResult {
	int exitCode = 0;
	QString error;
	QJsonObject payload;
	QStringList lines;
};

// map repair: geometric and structural Map Health checks and one-undo fixes,
// sharing core/level_map_health.h with the Levels Health panel.
// Without --output, inspects the map and prints issues. With --output, applies
// automatic fixes for matching fixable issues (and optional --ignore /
// --unignore updates on worldspawn) and writes the result with --dry-run and
// --overwrite support.
LevelMapRepairCliResult runLevelMapRepair(const QStringList& arguments);

} // namespace slopstudio::cli
