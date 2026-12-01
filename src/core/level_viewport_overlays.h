#pragma once

// Shared geometry and formatting helpers for 2D/3D level viewport overlays and
// visibility diagnostics:
// - Entity facing direction vectors (`angle`, `angles`, `mangle`, `rotation`)
// - Quake / Quake II / Quake III light radii and tints (`light`, `_color`)
// - Soft map bounds wireframe boxes and outside-object counts
// - Concise entity viewport labels (`classname (targetname)` / `light (300)`)
// - Deduplicated visibility-precedence breakdown (Region -> Layers/Groups ->
//   View Filters -> Manual Hide)

#include "core/level_map.h"
#include "core/level_map_inspector.h"

#include <QColor>
#include <QSet>
#include <QString>
#include <QVector>

#include <array>

namespace slopstudio {

struct LevelEntityHeading {
	bool valid = false;
	// True when the entity carries an explicit angle, angles, mangle, or rotation key.
	bool explicitKey = false;
	// Unit forward vector in map coordinates.
	LevelMapVec3 forward;
};

struct LevelEntityLightRadius {
	bool valid = false;
	LevelMapVec3 origin;
	double radius = 0.0;
	// Invalid when the entity specifies no _color / color key.
	QColor color;
};

struct LevelSoftBoundsOverlay {
	bool valid = false;
	LevelMapSoftBounds bounds;
	int outsideCount = 0;
	// 12 wireframe edges of the bounds box in world coordinates (for 3D guides).
	QVector<std::array<LevelMapVec3, 2>> edges;
};

struct LevelVisibilityBreakdown {
	int regionHidden = 0;
	int layerGroupHidden = 0;
	int filterHidden = 0;
	int manualHidden = 0;
	int totalHidden = 0;

	[[nodiscard]] QString summaryText() const;
};

// Reads an entity's facing vector from `rotation`, `angles`, `mangle`, or
// `angle` (handling Quake's -1 up and -2 down). Directional spawn/monster
// classes without an explicit key default to +X (yaw 0), as the engines do.
[[nodiscard]] LevelEntityHeading levelMapEntityHeading(const LevelMapEntity& entity);

// Reads a Quake / Quake II / Quake III light's falloff radius and optional
// tint. Skips idTech4 lights that carry `light_radius` or `light_target`
// (which levelMapIdTech4LightVolume() draws as exact boxes/pyramids).
[[nodiscard]] LevelEntityLightRadius levelMapEntityLightRadius(const LevelMapEntity& entity);

// Builds three orthogonal dashed-ready wireframe rings (XY, XZ, YZ) around a
// point light's origin for the 3D camera.
[[nodiscard]] QVector<std::array<LevelMapVec3, 2>> levelLightRadiusSphereSegments(const LevelMapVec3& origin, double radius, int segments = 24);

// Builds the map's active soft bounds box and 12 wireframe edges, plus how
// many objects currently lie outside the box.
[[nodiscard]] LevelSoftBoundsOverlay levelMapSoftBoundsOverlay(const LevelMapDocument& document);

// Concise label for a point entity in 2D views: classname plus targetname (or
// brightness for lights) when present.
[[nodiscard]] QString levelMapEntityViewportLabel(const LevelMapEntity& entity);

// Counts hidden objects by their highest-precedence cause:
// Region -> Hidden Layers/Groups -> View Filters -> Manual Hide.
[[nodiscard]] LevelVisibilityBreakdown levelMapVisibilityBreakdown(const QSet<QString>& regionHidden, const QSet<QString>& layerGroupHidden,
	const QSet<QString>& filterHidden, const QSet<QString>& manualHidden);

} // namespace slopstudio
