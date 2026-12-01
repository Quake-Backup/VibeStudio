#pragma once

// Exact convex half-space brush bevelling (chamfer and multi-segment rounded
// edge bevels, with optional corner facets) shared by the Levels page and
// `map bevel`. Operates on whole brushes or picked edges from Edge component
// mode, preserves map dialect (classic, Valve 220, brushDef, brushDef3),
// respects scene locks and open-group boundaries, and commits in one undo step.

#include "core/level_brush.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

inline constexpr int kLevelBrushBevelMaxSegments = 6;

struct LevelBrushBevelRequest {
	// Setback distance along each adjacent face from the bevelled edge, in map
	// units (0.25 to 4096).
	double distance = 8.0;
	// Number of flat facets spanning each bevelled edge (1 = chamfer, 2..6 =
	// rounded arc bevel).
	int segments = 1;
	// Also slice pointed corner tips where three or more bevelled edges meet.
	bool bevelCorners = false;
	// Optional material override for newly generated bevel faces; empty
	// inherits the most aligned incident face's material.
	QString material;
};

struct LevelBrushBevelReport {
	int brushesChanged = 0;
	int edgesBevelled = 0;
	int cornersBevelled = 0;
	int facesAdded = 0;
	QStringList skipped;
};

// Bevels one brush in place (transactional: on failure, `result` is not
// written). When `edgeIndices` is empty, all sharp edges of the brush are
// bevelled; when non-empty, only those topology edge indices (from
// levelBrushTopology()) are bevelled.
bool bevelLevelBrush(const LevelMapBrush& source, const QVector<int>& edgeIndices, const LevelBrushBevelRequest& request,
	LevelMapBrush* result, LevelBrushEditReport* report = nullptr, int* edgesBevelled = nullptr, int* cornersBevelled = nullptr,
	QString* error = nullptr);

// Bevels whole brushes (`brushIds`) and/or picked brush edges (`edgeSets`,
// where each set has kind == Edge) in one checked atomic undo step. Respects
// scene locks, hidden objects, and open-group boundaries.
bool bevelLevelMapBrushes(LevelMapDocument* document, const QVector<int>& brushIds, const QVector<LevelMapComponentSet>& edgeSets,
	const LevelBrushBevelRequest& request, LevelBrushBevelReport* report = nullptr, QString* error = nullptr);

[[nodiscard]] QJsonObject levelBrushBevelReportJson(const LevelBrushBevelReport& report);

} // namespace slopstudio
