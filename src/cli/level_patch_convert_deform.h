#pragma once
#include <QJsonObject>
#include <QStringList>

namespace slopstudio::cli {
struct LevelPatchToolCliResult {
	int exitCode = 0;
	QString error;
	QJsonObject payload;
	QStringList lines;
};
// map convert-patches: TrenchBroom's Convert Selection to Patches through
// the Levels page's service (core/level_patch_convert.h).
LevelPatchToolCliResult runLevelPatchConvert(const QStringList& arguments);
// map deform-patch: NetRadiant Custom's Deform through the Levels page's
// service (core/level_patch_tools.h deformLevelMapPatches).
LevelPatchToolCliResult runLevelPatchDeform(const QStringList& arguments);
// map split-patch: split Quake III patches along an even control row or column.
LevelPatchToolCliResult runLevelPatchSplit(const QStringList& arguments);
// map merge-patches: merge 2..16 adjacent Quake III patches along a shared edge.
LevelPatchToolCliResult runLevelPatchMerge(const QStringList& arguments);
} // namespace slopstudio::cli
