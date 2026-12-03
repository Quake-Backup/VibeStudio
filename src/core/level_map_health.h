#pragma once

// Level Map Health validators and one-undo quick-fix cleanup services shared
// by the Levels Health panel and the `map repair` CLI command.
//
// Detects duplicate brushes, micro/degenerate brushes, duplicate or redundant
// planes, off-grid brush/patch vertices, broken texture axes/matrices, mixed
// brush content flags, empty brush entities, empty scene groups, objects
// outside the map's soft bounds, and Doom/Hexen/UDMF sector & linedef issues
// (unclosed sectors, inverted heights, zero-length linedefs, missing wall
// textures, unused vertices and unused sectors). Ignored issue ids persist per
// map on worldspawn (`_slopstudio_ignored_issues`).

#include "core/level_map.h"

#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

inline constexpr auto kLevelMapIgnoredHealthKey = "_slopstudio_ignored_issues";

enum class LevelHealthIssueKind {
	DuplicateBrush,
	MicroBrush,
	RedundantPlanes,
	OffGridVertices,
	BrokenTextureAxes,
	MixedContentsBrush,
	EmptyEntity,
	EmptyGroup,
	OutsideSoftBounds,
	UnclosedSector,
	InvertedSectorHeight,
	ZeroLengthLinedef,
	MissingWallTexture,
	UnusedVertex,
	UnusedSector,
	LinedefFlagMismatch,
};

struct LevelHealthIssue {
	LevelHealthIssueKind kind = LevelHealthIssueKind::DuplicateBrush;
	QString kindId;
	LevelMapIssueSeverity severity = LevelMapIssueSeverity::Warning;
	// Deterministic key for per-row fixing and per-map ignore persistence
	// (e.g. "duplicate-brush:brush:4").
	QString id;
	QString title;
	QString message;
	// Selectors for objects affected ("brush:4", "entity:2", "patch:0", "sector:0", "linedef:1", "vertex:2", "group:<uuid>").
	QStringList selectors;
	// Zero-based brush face indices when the issue targets specific faces.
	QVector<int> faceIndices;
	// Material target identifiers ("side:0:middle", "side:1:lower", etc.) for Doom/UDMF texture repairs.
	QStringList materialTargets;
	bool fixable = false;
	bool ignored = false;
	QString fixLabel;
};

struct LevelHealthOptions {
	// Grid spacing for off-grid vertex checks (<= 0 disables off-grid checks).
	double gridSize = 1.0;
	// Include issues suppressed by per-map ignored keys or `ignoredIds`.
	bool includeIgnored = false;
	// Additional ignored issue ids or kind ids beyond the map's worldspawn key.
	QSet<QString> ignoredIds;
	// When non-empty, restrict analysis to these kind ids.
	QSet<QString> onlyKinds;
	// When non-empty, restrict analysis to issues touching at least one selector here.
	QSet<QString> onlySelectors;
};

struct LevelHealthReport {
	QVector<LevelHealthIssue> issues;
	int errorCount = 0;
	int warningCount = 0;
	int infoCount = 0;
	int fixableCount = 0;
	int ignoredCount = 0;
};

struct LevelHealthRepairReport {
	int fixedIssues = 0;
	int deletedObjects = 0;
	int prunedBrushes = 0;
	int roundedObjects = 0;
	int resetFaces = 0;
	int unifiedBrushes = 0;
	int removedGroups = 0;
	int repairedSectors = 0;
	int repairedTextures = 0;
	int repairedLinedefs = 0;
	QStringList summaryLines;
	QStringList skipped;
	[[nodiscard]] bool changed() const
	{
		return fixedIssues > 0 || deletedObjects > 0 || prunedBrushes > 0 || roundedObjects > 0 || resetFaces > 0 || unifiedBrushes > 0
			|| removedGroups > 0 || repairedSectors > 0 || repairedTextures > 0 || repairedLinedefs > 0;
	}
};

[[nodiscard]] QString levelHealthKindId(LevelHealthIssueKind kind);
[[nodiscard]] bool levelHealthKindFromId(const QString& id, LevelHealthIssueKind* kind);
[[nodiscard]] QString levelHealthKindDisplayName(LevelHealthIssueKind kind);
[[nodiscard]] QStringList allLevelHealthKindIds();

[[nodiscard]] QStringList levelMapIgnoredHealthIssues(const LevelMapDocument& document);
bool setLevelMapIgnoredHealthIssues(LevelMapDocument* document, const QStringList& ignored, QString* error = nullptr);
bool setLevelMapHealthIssueIgnored(LevelMapDocument* document, const QString& issueId, bool ignored, QString* error = nullptr);

[[nodiscard]] LevelHealthReport analyzeLevelMapHealth(const LevelMapDocument& document, const LevelHealthOptions& options = {});

// Applies fixes for the requested `targets` through normal SlopStudio map/scene
// services, collapsing all changes into a single named undo step. Respects
// scene locks and open-group boundaries; skipped items are reported.
bool repairLevelMapHealth(LevelMapDocument* document, const QVector<LevelHealthIssue>& targets, const LevelHealthOptions& options = {},
	LevelHealthRepairReport* report = nullptr, QString* error = nullptr);

[[nodiscard]] QJsonObject levelHealthReportJson(const LevelHealthReport& report);
[[nodiscard]] QStringList levelHealthReportLines(const LevelHealthReport& report);
[[nodiscard]] QJsonObject levelHealthRepairReportJson(const LevelHealthRepairReport& report);

} // namespace slopstudio
