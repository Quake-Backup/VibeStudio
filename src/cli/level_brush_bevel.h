#pragma once

// map bevel: convex brush edge/corner bevelling through the Levels page's
// shared core/level_brush_bevel.h service.

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct LevelBrushBevelCliResult {
	int exitCode = 0;
	QString error;
	QStringList lines;
	QJsonObject payload;
};

LevelBrushBevelCliResult runLevelBrushBevel(const QStringList& arguments);

} // namespace slopstudio::cli
