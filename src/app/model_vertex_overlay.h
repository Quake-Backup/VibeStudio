#pragma once

#include <QBitArray>
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QVector>
#include <array>
#include <atomic>

namespace slopstudio
{
// Immutable projection shared by the render worker and exact vertex picker.
// Each finite vertex occupies one cell; screen-edge cells also retain vertices
// outside the viewport so X-ray queries keep their continuous-coordinate rules.
struct ModelVertexProjection
{
	static constexpr int cellCount = 32;
	int surface = -1;
	QSize logicalSize;
	QVector<QPointF> positions;
	QBitArray visible;
	std::array<QVector<int>, cellCount * cellCount> cells;
};

bool indexModelVertices(ModelVertexProjection *projection, const std::atomic_bool *cancelled = nullptr);
int pickModelVertex(const ModelVertexProjection &projection, QPointF point, double tolerance, bool xray);
// Every indexed vertex in the cells `area` touches: a superset of the vertices
// inside it (including off-screen ones held by the edge cells), for brushes
// that then test each candidate exactly.
QVector<int> modelVertexCandidates(const ModelVertexProjection &projection, const QRectF &area);
bool renderModelVertexOverlay(const ModelVertexProjection &projection, QSize size, double pixelRatio, const QSet<int> &selected, bool xray,
							  bool transforming, QColor accent, QImage *image, const std::atomic_bool *cancelled = nullptr);
} // namespace slopstudio
