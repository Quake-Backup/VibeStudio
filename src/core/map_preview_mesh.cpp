#include "core/map_preview_mesh.h"
#include "core/entity_definitions.h"
#include "core/level_entity_colour.h"
#include "core/level_visibility.h"
#include "core/level_viewport_overlays.h"
#include "core/level_model_appearance.h"
#include "core/level_model_instance.h"
#include "core/level_scene.h"
#include "core/doom_preview_geometry.h"

#include "core/map_geometry.h"
#include "core/map_geometry_cache.h"
#include "core/level_texture_mapping.h"

#include <QCoreApplication>
#include <QHash>
#include <QMatrix4x4>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <limits>

namespace slopstudio {

namespace {

// Collects triangles into one surface per texture name, stopping at the
// triangle limit.
class MeshBuilder {
public:
	MeshBuilder(ModelMesh* mesh, int limit)
		: m_mesh(mesh)
		, m_limit(limit)
	{
	}

	// A convex polygon, as a fan from its first corner, facing `normal`. False
	// once the limit is reached.
	bool addPolygon(const QString& texture, const QVector<LevelMapVec3>& points, const LevelMapVec3& normal, const LevelMapSelectionRef& owner,
		int face = -1, const QVector<QPointF>& uv = {}, LevelMaterialTarget material = {})
	{
		if (owner.kind == LevelMapSelectionKind::QuakeBrush && face >= 0) { material = {LevelMaterialKind::BrushFace, owner.objectId, face}; }
		if (owner.kind == LevelMapSelectionKind::QuakePatch) { material = {LevelMaterialKind::Patch, owner.objectId}; }
		if (points.size() < 3) {
			return true;
		}
		const int count = static_cast<int>(points.size()) - 2;
		if (m_triangles + count > m_limit) {
			m_truncated = true;
			return false;
		}
		ModelSurface& surface = surfaceFor(texture);
		const int base = surface.vertexCount;
		for (int i = 0; i < points.size(); ++i) {
			const LevelMapVec3& point = points.at(i);
			surface.frames.first().positions.push_back(toModel(point));
			surface.frames.first().normals.push_back(toModel(normal));
			surface.texCoords.push_back({static_cast<float>(uv.value(i).x()), static_cast<float>(uv.value(i).y())});
			include(point);
		}
		surface.vertexCount += static_cast<int>(points.size());
		for (int corner = 1; corner + 1 < points.size(); ++corner) {
			surface.triangles.push_back({base, base + corner, base + corner + 1});
			m_owners[surface.index].push_back(owner);
			m_faces[surface.index].push_back(face);
			m_materials[surface.index].push_back(material);
		}
		m_triangles += count;
		return true;
	}

	[[nodiscard]] int triangles() const
	{
		return m_triangles;
	}

	[[nodiscard]] bool truncated() const
	{
		return m_truncated;
	}

	// The owners in the order a viewer flattens the triangles.
	[[nodiscard]] QVector<LevelMapSelectionRef> flattenedOwners() const
	{
		QVector<LevelMapSelectionRef> owners;
		owners.reserve(m_triangles);
		for (const ModelSurface& surface : m_mesh->surfaces) {
			owners += m_owners.value(surface.index);
		}
		return owners;
	}

	// The face of each triangle, in the same order.
	[[nodiscard]] QVector<int> flattenedFaces() const
	{
		QVector<int> faces;
		faces.reserve(m_triangles);
		for (const ModelSurface& surface : m_mesh->surfaces) {
			faces += m_faces.value(surface.index);
		}
		return faces;
	}

	[[nodiscard]] QVector<LevelMaterialTarget> flattenedMaterials() const
	{
		QVector<LevelMaterialTarget> targets;
		targets.reserve(m_triangles);
		for (const auto& surface : m_mesh->surfaces) { targets += m_materials.value(surface.index); }
		return targets;
	}

	void finish()
	{
		int vertices = 0;
		for (const ModelSurface& surface : m_mesh->surfaces) {
			vertices += surface.vertexCount;
		}
		m_mesh->surfaceCount = static_cast<int>(m_mesh->surfaces.size());
		m_mesh->vertexCount = vertices;
		m_mesh->triangleCount = m_triangles;
		m_mesh->frameCount = 1;
		ModelFrameInfo frame;
		frame.index = 0;
		frame.name = QCoreApplication::translate("SlopStudioMapPreview", "map");
		frame.mins = m_mesh->mins;
		frame.maxs = m_mesh->maxs;
		m_mesh->frames = {frame};
		m_mesh->geometryAvailable = m_triangles > 0;
	}

private:
	static ModelVec3 toModel(const LevelMapVec3& point)
	{
		return ModelVec3 {static_cast<float>(point.x), static_cast<float>(point.y), static_cast<float>(point.z)};
	}

	ModelSurface& surfaceFor(const QString& texture)
	{
		const QString name = texture.trimmed().isEmpty() ? QCoreApplication::translate("SlopStudioMapPreview", "(no texture)") : texture.trimmed();
		auto found = m_surfaces.constFind(name.toLower());
		if (found == m_surfaces.cend()) {
			ModelSurface surface;
			surface.index = static_cast<int>(m_mesh->surfaces.size());
			surface.name = name;
			surface.frames.resize(1);
			m_mesh->surfaces.push_back(surface);
			found = m_surfaces.insert(name.toLower(), surface.index);
		}
		return m_mesh->surfaces[*found];
	}

	void include(const LevelMapVec3& point)
	{
		const ModelVec3 value = toModel(point);
		if (!m_hasBounds) {
			m_mesh->mins = value;
			m_mesh->maxs = value;
			m_hasBounds = true;
			return;
		}
		m_mesh->mins = {std::min(m_mesh->mins.x, value.x), std::min(m_mesh->mins.y, value.y), std::min(m_mesh->mins.z, value.z)};
		m_mesh->maxs = {std::max(m_mesh->maxs.x, value.x), std::max(m_mesh->maxs.y, value.y), std::max(m_mesh->maxs.z, value.z)};
	}

	ModelMesh* m_mesh = nullptr;
	QHash<QString, int> m_surfaces;
	QHash<int, QVector<LevelMapSelectionRef>> m_owners;
	QHash<int, QVector<int>> m_faces;
	QHash<int, QVector<LevelMaterialTarget>> m_materials;
	int m_limit = 0;
	int m_triangles = 0;
	bool m_truncated = false;
	bool m_hasBounds = false;
};

// The facing of a polygon from its winding, (b - a) x (c - a), at unit
// length: what a viewer would work out itself.
LevelMapVec3 windingNormal(const QVector<LevelMapVec3>& points)
{
	if (points.size() < 3) {
		return {0.0, 0.0, 1.0, true};
	}
	const LevelMapVec3& a = points.at(0);
	const LevelMapVec3& b = points.at(1);
	const LevelMapVec3& c = points.at(2);
	const LevelMapVec3 u {b.x - a.x, b.y - a.y, b.z - a.z, true};
	const LevelMapVec3 v {c.x - a.x, c.y - a.y, c.z - a.z, true};
	LevelMapVec3 n {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x, true};
	const double length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
	if (length > 0.0) {
		n.x /= length;
		n.y /= length;
		n.z /= length;
	}
	return n;
}

QColor pointEntityBoxColor(const LevelMapEntity& entity, const EntityClassDefinition* definition)
{
	for (const char* key : {"_color", "color"}) {
		for (const auto& property : entity.properties) {
			if (property.key.compare(QLatin1String(key), Qt::CaseInsensitive) != 0) {
				continue;
			}
			LevelEntityColour parsed;
			if (parseLevelEntityColour(property.value, &parsed)) {
				const QColor color = parsed.color();
				if (color.isValid() && (color.red() + color.green() + color.blue()) > 0) {
					return color;
				}
			}
		}
	}
	if (definition && definition->hasColor) {
		return QColor(std::clamp(definition->color[0], 0, 255),
			std::clamp(definition->color[1], 0, 255),
			std::clamp(definition->color[2], 0, 255));
	}
	const QString lower = entity.className.trimmed().toLower();
	if (lower == QLatin1String("light") || lower.startsWith(QLatin1String("light_")) || lower.contains(QLatin1String("light"))) {
		return QColor(255, 224, 96);
	}
	if (lower.startsWith(QLatin1String("info_"))) {
		return QColor(110, 205, 130);
	}
	if (lower.startsWith(QLatin1String("target_"))) {
		return QColor(235, 95, 95);
	}
	if (lower.startsWith(QLatin1String("trigger_"))) {
		return QColor(170, 145, 210);
	}
	return QColor(225, 165, 85);
}

bool emitPointEntityBox(MeshBuilder& builder, const LevelMapEntity& entity, const EntityClassDefinition* definition)
{
	double mins[3] = {-8.0, -8.0, -8.0};
	double maxs[3] = {8.0, 8.0, 8.0};
	if (definition && definition->hasSize) {
		for (int axis = 0; axis < 3; ++axis) {
			double lo = definition->mins[axis];
			double hi = definition->maxs[axis];
			if (!std::isfinite(lo) || !std::isfinite(hi)) {
				lo = -8.0;
				hi = 8.0;
			}
			if (lo > hi) {
				std::swap(lo, hi);
			}
			if (hi - lo < 4.0) {
				const double mid = 0.5 * (lo + hi);
				lo = mid - 2.0;
				hi = mid + 2.0;
			}
			mins[axis] = lo;
			maxs[axis] = hi;
		}
	}
	const double x0 = entity.origin.x + mins[0];
	const double x1 = entity.origin.x + maxs[0];
	const double y0 = entity.origin.y + mins[1];
	const double y1 = entity.origin.y + maxs[1];
	const double z0 = entity.origin.z + mins[2];
	const double z1 = entity.origin.z + maxs[2];
	if (!std::isfinite(x0) || !std::isfinite(x1) || !std::isfinite(y0) || !std::isfinite(y1) || !std::isfinite(z0) || !std::isfinite(z1)) {
		return true;
	}
	const QString surfaceName = levelEntityBoxSurfaceName(pointEntityBoxColor(entity, definition));
	const LevelMapSelectionRef owner {LevelMapSelectionKind::Entity, entity.id};
	const LevelMapVec3 p000 {x0, y0, z0, true};
	const LevelMapVec3 p100 {x1, y0, z0, true};
	const LevelMapVec3 p110 {x1, y1, z0, true};
	const LevelMapVec3 p010 {x0, y1, z0, true};
	const LevelMapVec3 p001 {x0, y0, z1, true};
	const LevelMapVec3 p101 {x1, y0, z1, true};
	const LevelMapVec3 p111 {x1, y1, z1, true};
	const LevelMapVec3 p011 {x0, y1, z1, true};
	const QVector<QPointF> quadUv {{0.0, 0.0}, {1.0, 0.0}, {1.0, 1.0}, {0.0, 1.0}};
	const std::pair<QVector<LevelMapVec3>, LevelMapVec3> faces[6] = {
		{{p000, p010, p110, p100}, {0.0, 0.0, -1.0, true}},
		{{p001, p101, p111, p011}, {0.0, 0.0, 1.0, true}},
		{{p000, p100, p101, p001}, {0.0, -1.0, 0.0, true}},
		{{p110, p010, p011, p111}, {0.0, 1.0, 0.0, true}},
		{{p010, p000, p001, p011}, {-1.0, 0.0, 0.0, true}},
		{{p100, p110, p111, p101}, {1.0, 0.0, 0.0, true}},
	};
	for (const auto& [quad, normal] : faces) {
		if (!builder.addPolygon(surfaceName, quad, normal, owner, -1, quadUv)) {
			return false;
		}
	}
	const LevelEntityHeading heading = levelMapEntityHeading(entity);
	if (heading.valid) {
		const LevelMapVec3 fwd = heading.forward;
		const LevelMapVec3 upRef = std::abs(fwd.z) < 0.9 ? LevelMapVec3 {0.0, 0.0, 1.0, true} : LevelMapVec3 {1.0, 0.0, 0.0, true};
		LevelMapVec3 right {
			fwd.y * upRef.z - fwd.z * upRef.y,
			fwd.z * upRef.x - fwd.x * upRef.z,
			fwd.x * upRef.y - fwd.y * upRef.x,
			true,
		};
		const double rLen = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
		if (rLen > 1e-6) {
			right.x /= rLen;
			right.y /= rLen;
			right.z /= rLen;
			const LevelMapVec3 up {
				right.y * fwd.z - right.z * fwd.y,
				right.z * fwd.x - right.x * fwd.z,
				right.x * fwd.y - right.y * fwd.x,
				true,
			};
			const double dx = x1 - x0;
			const double dy = y1 - y0;
			const double dz = z1 - z0;
			const LevelMapVec3 center {0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1), true};
			const double halfFwd = 0.5 * (std::abs(fwd.x) * dx + std::abs(fwd.y) * dy + std::abs(fwd.z) * dz);
			const double baseHalf = std::clamp(std::min({dx, dy, dz}) * 0.22, 2.5, 6.0);
			const double tipLen = std::clamp(halfFwd * 0.75, 8.0, 18.0);
			const LevelMapVec3 baseCenter {
				center.x + fwd.x * (halfFwd + 0.5),
				center.y + fwd.y * (halfFwd + 0.5),
				center.z + fwd.z * (halfFwd + 0.5),
				true,
			};
			const LevelMapVec3 tip {
				baseCenter.x + fwd.x * tipLen,
				baseCenter.y + fwd.y * tipLen,
				baseCenter.z + fwd.z * tipLen,
				true,
			};
			const auto corner = [&](double sr, double su) -> LevelMapVec3 {
				return {
					baseCenter.x + right.x * (sr * baseHalf) + up.x * (su * baseHalf),
					baseCenter.y + right.y * (sr * baseHalf) + up.y * (su * baseHalf),
					baseCenter.z + right.z * (sr * baseHalf) + up.z * (su * baseHalf),
					true,
				};
			};
			const LevelMapVec3 b0 = corner(1.0, 1.0);
			const LevelMapVec3 b1 = corner(-1.0, 1.0);
			const LevelMapVec3 b2 = corner(-1.0, -1.0);
			const LevelMapVec3 b3 = corner(1.0, -1.0);
			const QVector<QPointF> triUv {{0.5, 0.5}, {0.5, 0.5}, {0.5, 0.5}};
			const QVector<LevelMapVec3> sides[4] = {
				{b0, tip, b1},
				{b1, tip, b2},
				{b2, tip, b3},
				{b3, tip, b0},
			};
			for (const auto& tri : sides) {
				if (!builder.addPolygon(surfaceName, tri, windingNormal(tri), owner, -1, triUv)) {
					return false;
				}
			}
		}
	}
	return true;
}

} // namespace

QString levelModelSurfaceMaterialKey(const QString& modelPath, int surfaceIndex)
{
	return modelPath.trimmed().replace(QLatin1Char('\\'), QLatin1Char('/')).toCaseFolded() + QStringLiteral(":surface:%1").arg(surfaceIndex);
}

QString levelEntityBoxSurfaceName(const QColor& color)
{
	const QColor rgb = color.isValid() ? color.toRgb() : QColor(225, 165, 85);
	return QStringLiteral("entity:") + rgb.name(QColor::HexRgb);
}

bool levelEntityBoxColorFromSurfaceName(const QString& surfaceName, QColor* color)
{
	if (surfaceName.size() != 14 || !surfaceName.startsWith(QLatin1String("entity:#"), Qt::CaseInsensitive)) {
		return false;
	}
	const QColor parsed = QColor::fromString(surfaceName.mid(7));
	if (!parsed.isValid()) {
		return false;
	}
	if (color) {
		*color = parsed;
	}
	return true;
}

LevelMapPreviewMesh buildLevelMapPreviewMesh(const LevelMapDocument& document, const LevelMapPreviewMeshOptions& options)
{
	LevelMapPreviewMesh preview;
	const auto hidden = levelMapHiddenObjects(document);
	ModelMesh& mesh = preview.mesh;
	mesh.sourcePath = document.sourcePath;
	mesh.formatId = QStringLiteral("level-map-preview");
	mesh.formatName = QCoreApplication::translate("SlopStudioMapPreview", "Level map preview");
	MeshBuilder builder(&mesh, std::max(0, options.triangleLimit));
	if (options.brushGeometryCache) { options.brushGeometryCache->beginBuild(document); }
	const auto cancelled = [&] {
		if (options.isCancelled && options.isCancelled()) { preview.cancelled = true; return true; }
		return false;
	};

	if (document.format == LevelMapFormat::DoomWad) {
		const auto doom = buildDoomPreviewGeometry(document, options);
		preview.walls = doom.walls; preview.floors = doom.floors; preview.ceilings = doom.ceilings;
		preview.warnings = doom.warnings; preview.truncated = doom.truncated; preview.cancelled = doom.cancelled;
		for (const auto& polygon : doom.polygons) {
			if (cancelled() || !builder.addPolygon(polygon.material, polygon.points, polygon.normal, polygon.owner, -1, polygon.uv, polygon.target)) { break; }
		}
	} else {
		bool room = true;
		for (const auto& sourceBrush : document.brushes) {
			if (hidden.contains(levelMapSelectionRefId({LevelMapSelectionKind::QuakeBrush, sourceBrush.id}))) { continue; }
			if (cancelled() || !room) { break; }
			const MapBrushGeometry brush = options.brushGeometryCache
				? options.brushGeometryCache->resolve(sourceBrush, MapGeometryPrecision::CompilerCompatible, options.isCancelled)
				: solveBrushGeometry(sourceBrush.faces, sourceBrush.id, sourceBrush.entityId, MapGeometryPrecision::CompilerCompatible, options.isCancelled);
			if (brush.cancelled) { preview.cancelled = true; break; }
			if (!brush.solved || !room) {
				continue;
			}
			for (int face = 0; face < brush.faces.size(); ++face) {
				const MapFacePolygon& polygon = brush.faces.at(face);
				if (!polygon.isValid() || (!options.hiddenFaces.isEmpty() && options.hiddenFaces.contains({brush.brushId, polygon.faceIndex}))) {
					continue;
				}
				++preview.brushFaces;
				const LevelMapVec3 outward {polygon.plane.normalX, polygon.plane.normalY, polygon.plane.normalZ, true};
				QVector<QPointF> uv;
				const int sourceFace = polygon.faceIndex;
				if (sourceFace >= 0 && sourceFace < sourceBrush.faces.size()) {
					const auto projection = levelTextureProjection(sourceBrush.faces[sourceFace]);
					const auto size = options.textureSizes.value(polygon.textureName.trimmed().replace(QLatin1Char('\\'), QLatin1Char('/')).toCaseFolded());
					if (projection.valid && (projection.normalizedCoordinates || (size.width() > 0 && size.height() > 0))) {
						for (const auto& point : polygon.points) {
							const auto at = projection.at(point);
							uv << (projection.normalizedCoordinates ? at : QPointF(at.x() / size.width(), at.y() / size.height()));
						}
					}
				}
				if (!builder.addPolygon(polygon.textureName, polygon.points, outward, {LevelMapSelectionKind::QuakeBrush, brush.brushId}, sourceFace, uv)) {
					room = false;
					break;
				}
			}
		}
		for (const LevelMapPatch& patch : document.patches) {
			if (hidden.contains(levelMapSelectionRefId({LevelMapSelectionKind::QuakePatch, patch.id}))) { continue; }
			if (!room || cancelled()) {
				break;
			}
			const QVector<QVector<LevelMapVec3>> grid = tessellatePatchMesh(patch, 3);
			const auto uv = tessellatePatchTexCoords(patch, 3);
			if (grid.size() < 2) {
				continue;
			}
			++preview.patches;
			for (int row = 0; row + 1 < grid.size() && room; ++row) {
				const int columns = static_cast<int>(std::min(grid.at(row).size(), grid.at(row + 1).size()));
				for (int column = 0; column + 1 < columns && room; ++column) {
					const QVector<LevelMapVec3> quad {grid.at(row).at(column), grid.at(row).at(column + 1), grid.at(row + 1).at(column + 1),
						grid.at(row + 1).at(column)};
					QVector<QPointF> corners;
					if (uv.size() == grid.size() && uv.at(row).size() == grid.at(row).size() && uv.at(row + 1).size() == grid.at(row + 1).size()) {
						corners = {uv.at(row).at(column), uv.at(row).at(column + 1), uv.at(row + 1).at(column + 1), uv.at(row + 1).at(column)};
					}
					room = builder.addPolygon(patch.textureName, quad, windingNormal(quad), {LevelMapSelectionKind::QuakePatch, patch.id}, -1, corners);
				}
			}
		}
		QSet<int> entitiesWithPrimitives;
		for (const auto& sourceBrush : document.brushes) {
			entitiesWithPrimitives.insert(sourceBrush.entityId);
		}
		for (const LevelMapPatch& patch : document.patches) {
			entitiesWithPrimitives.insert(patch.entityId);
		}
		QSet<int> entitiesWithModels;
		for (const auto& entity : document.entities) {
			if (hidden.contains(levelMapSelectionRefId({LevelMapSelectionKind::Entity, entity.id}))) { continue; }
			if (!room || cancelled()) { break; }
			const QString path = levelModelAppearance(document, entity, options.entityDefinitions.get()).cacheKey;
			const auto found = options.modelMeshes.constFind(path);
			if (found == options.modelMeshes.cend() || !found->geometryAvailable) { continue; }
			entitiesWithModels.insert(entity.id);
			// Shared with model collision placement (core/level_model_instance.h).
			const QMatrix4x4 transform = levelModelInstanceMatrix(levelModelInstanceTransform(entity));
			++preview.modelInstances;
			for (const auto& surface : found->surfaces) {
				if (!room || surface.frames.isEmpty()) { break; }
				const auto& vertices = surface.frames[0].positions;
				for (const auto& triangle : surface.triangles) {
					QVector<LevelMapVec3> polygon;
					QVector<QPointF> uv;
					for (int index : {triangle.a, triangle.b, triangle.c}) {
						if (index < 0 || index >= vertices.size()) { break; }
						const auto& v = vertices[index]; const auto p = transform.map(QVector3D(v.x, v.y, v.z));
						if (!std::isfinite(p.x()) || !std::isfinite(p.y()) || !std::isfinite(p.z())) { break; }
						polygon << LevelMapVec3 {p.x(), p.y(), p.z(), true};
						const auto st = surface.texCoords.value(index);
						uv << QPointF(st.u, st.v);
					}
					if (polygon.size() != 3) { continue; }
					room = builder.addPolygon(levelModelSurfaceMaterialKey(path, surface.index), polygon, windingNormal(polygon), {LevelMapSelectionKind::Entity, entity.id}, -1, uv);
					if (!room) { break; }
				}
			}
		}
		if (options.includePointEntityBoxes && room) {
			for (const auto& entity : document.entities) {
				if (!room || cancelled()) { break; }
				if (!entity.origin.valid
					|| entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0
					|| entitiesWithPrimitives.contains(entity.id)
					|| entitiesWithModels.contains(entity.id)
					|| hidden.contains(levelMapSelectionRefId({LevelMapSelectionKind::Entity, entity.id}))) {
					continue;
				}
				const LevelModelAppearance appearance = levelModelAppearance(document, entity, options.entityDefinitions.get());
				if (!appearance.fromClassHint && !appearance.modelPath.isEmpty()) {
					continue;
				}
				EntityClassDefinition definition;
				const bool hasDef = options.entityDefinitions && options.entityDefinitions->classForName(entity.className, &definition);
				if (hasDef && definition.kind == EntityClassKind::Brush) {
					continue;
				}
				if (!emitPointEntityBox(builder, entity, hasDef ? &definition : nullptr)) {
					room = false;
					break;
				}
				++preview.pointEntityBoxes;
			}
		}
	}
	builder.finish();
	preview.owners = builder.flattenedOwners();
	preview.ownerFaces = builder.flattenedFaces();
	preview.materialTargets = builder.flattenedMaterials();
	preview.triangles = builder.triangles();
	preview.truncated = preview.truncated || builder.truncated();
	return preview;
}

} // namespace slopstudio
