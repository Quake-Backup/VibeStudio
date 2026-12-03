#include "app/map_viewport_scene_index.h"
#include "app/map_viewport_projection.h"

#include <algorithm>
#include <cmath>

namespace slopstudio {
namespace {

constexpr double kBrushGridCellSize = 512.0;
constexpr qsizetype kBrushGridThreshold = 64;
constexpr qint64 kBrushGridMaxCellsPerBrush = 16;

int projectionSlot(MapViewportProjection projection)
{
	switch (projection) {
	case MapViewportProjection::TopXY: return 0;
	case MapViewportProjection::FrontXZ: return 1;
	case MapViewportProjection::SideZY: return 2;
	}
	return 0;
}

int cellCoord(double value)
{
	const double scaled = std::floor(value / kBrushGridCellSize);
	if (!std::isfinite(scaled)) {
		return 0;
	}
	return static_cast<int>(std::clamp(scaled, -1000000.0, 1000000.0));
}

} // namespace

void MapViewportSceneIndex::rebuild(const LevelMapDocument& document)
{
	m_objects.clear(); m_brushes.clear(); m_sectors.clear();
	for (auto& grid : m_brushGrids) {
		grid.cells.clear();
		grid.large.clear();
	}
	m_unsolvedBrushes.clear();
	m_hasBrushGrid = false;
	m_objects.reserve(document.entities.size() + document.brushes.size() + document.patches.size()
		+ document.doomVertices.size() + document.doomLinedefs.size() + document.doomThings.size() + document.doomSectors.size());
	const auto add = [&](const auto& objects, LevelMapSelectionKind kind) {
		for (qsizetype offset = 0; offset < objects.size(); ++offset) {
			const QPair<int, int> key {int(kind), objects.at(offset).id};
			if (key.second >= 0 && !m_objects.contains(key)) { m_objects.insert(key, offset); }
		}
	};
	add(document.entities, LevelMapSelectionKind::Entity);
	add(document.brushes, LevelMapSelectionKind::QuakeBrush);
	add(document.patches, LevelMapSelectionKind::QuakePatch);
	add(document.doomVertices, LevelMapSelectionKind::DoomVertex);
	add(document.doomLinedefs, LevelMapSelectionKind::DoomLinedef);
	add(document.doomThings, LevelMapSelectionKind::DoomThing);
	add(document.doomSectors, LevelMapSelectionKind::DoomSector);
}

void MapViewportSceneIndex::rebuildGeometry(const QVector<MapBrushGeometry>& brushes, const QVector<DoomSectorOutline>& sectors)
{
	m_brushes.clear(); m_sectors.clear();
	for (auto& grid : m_brushGrids) {
		grid.cells.clear();
		grid.large.clear();
	}
	m_unsolvedBrushes.clear();
	m_brushes.reserve(brushes.size()); m_sectors.reserve(sectors.size());
	m_hasBrushGrid = brushes.size() >= kBrushGridThreshold;
	const std::array<MapViewportProjection, 3> projections {
		MapViewportProjection::TopXY, MapViewportProjection::FrontXZ, MapViewportProjection::SideZY
	};
	for (qsizetype offset = 0; offset < brushes.size(); ++offset) {
		const auto& brush = brushes.at(offset);
		const auto id = brush.brushId;
		if (id >= 0 && !m_brushes.contains(id)) { m_brushes.insert(id, offset); }
		if (!m_hasBrushGrid) { continue; }
		if (!brush.solved) {
			m_unsolvedBrushes.append(offset);
			continue;
		}
		for (int slot = 0; slot < 3; ++slot) {
			const QRectF bounds = mapViewportBounds(projections[slot], brush.mins, brush.maxs);
			if (!std::isfinite(bounds.left()) || !std::isfinite(bounds.right())
				|| !std::isfinite(bounds.top()) || !std::isfinite(bounds.bottom())) {
				m_brushGrids[slot].large.append(offset);
				continue;
			}
			const int minX = cellCoord(bounds.left());
			const int maxX = cellCoord(bounds.right());
			const int minY = cellCoord(bounds.top());
			const int maxY = cellCoord(bounds.bottom());
			const qint64 span = static_cast<qint64>(maxX - minX + 1) * static_cast<qint64>(maxY - minY + 1);
			if (span <= 0 || span > kBrushGridMaxCellsPerBrush) {
				m_brushGrids[slot].large.append(offset);
				continue;
			}
			for (int cx = minX; cx <= maxX; ++cx) {
				for (int cy = minY; cy <= maxY; ++cy) {
					m_brushGrids[slot].cells[{cx, cy}].append(offset);
				}
			}
		}
	}
	for (qsizetype offset = 0; offset < sectors.size(); ++offset) {
		const auto id = sectors.at(offset).sectorId;
		if (id >= 0 && !m_sectors.contains(id)) { m_sectors.insert(id, offset); }
	}
}

QVector<qsizetype> MapViewportSceneIndex::brushesInRect(MapViewportProjection projection, const QRectF& rect) const
{
	const auto& grid = m_brushGrids[projectionSlot(projection)];
	QVector<qsizetype> offsets = grid.large;
	offsets += m_unsolvedBrushes;
	const QRectF normalized = rect.normalized();
	if (std::isfinite(normalized.left()) && std::isfinite(normalized.right())
		&& std::isfinite(normalized.top()) && std::isfinite(normalized.bottom())) {
		const int minX = cellCoord(normalized.left());
		const int maxX = cellCoord(normalized.right());
		const int minY = cellCoord(normalized.top());
		const int maxY = cellCoord(normalized.bottom());
		const qint64 span = static_cast<qint64>(maxX - minX + 1) * static_cast<qint64>(maxY - minY + 1);
		if (span > 0 && span <= 4096) {
			for (int cx = minX; cx <= maxX; ++cx) {
				for (int cy = minY; cy <= maxY; ++cy) {
					const auto it = grid.cells.constFind({cx, cy});
					if (it != grid.cells.cend()) {
						offsets += it.value();
					}
				}
			}
		} else {
			for (auto it = grid.cells.cbegin(); it != grid.cells.cend(); ++it) {
				const int cx = it.key().first;
				const int cy = it.key().second;
				if (cx >= minX && cx <= maxX && cy >= minY && cy <= maxY) {
					offsets += it.value();
				}
			}
		}
	}
	std::sort(offsets.begin(), offsets.end());
	offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());
	return offsets;
}

const MapBrushGeometry* MapViewportSceneIndex::brush(const QVector<MapBrushGeometry>& brushes, int id) const
{
	const auto offset = m_brushes.value(id, -1);
	return id >= 0 && offset >= 0 && offset < brushes.size() && brushes.at(offset).brushId == id ? &brushes.at(offset) : nullptr;
}

const DoomSectorOutline* MapViewportSceneIndex::sector(const QVector<DoomSectorOutline>& sectors, int id) const
{
	const auto offset = m_sectors.value(id, -1);
	return id >= 0 && offset >= 0 && offset < sectors.size() && sectors.at(offset).sectorId == id ? &sectors.at(offset) : nullptr;
}

} // namespace slopstudio
