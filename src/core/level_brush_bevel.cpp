#include "core/level_brush_bevel.h"

#include "core/level_clipper.h"
#include "core/level_scene.h"
#include "core/level_scene_locks.h"
#include "core/level_texture_mapping.h"
#include "core/level_visibility.h"
#include "core/map_geometry.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace slopstudio {
namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(LevelBrushBevel)
};

bool fail(QString* error, const QString& message)
{
	if (error) {
		*error = message;
	}
	return false;
}

LevelMapVec3 add(const LevelMapVec3& a, const LevelMapVec3& b)
{
	return {a.x + b.x, a.y + b.y, a.z + b.z, true};
}

LevelMapVec3 sub(const LevelMapVec3& a, const LevelMapVec3& b)
{
	return {a.x - b.x, a.y - b.y, a.z - b.z, true};
}

LevelMapVec3 scale(const LevelMapVec3& a, double s)
{
	return {a.x * s, a.y * s, a.z * s, true};
}

double dot(const LevelMapVec3& a, const LevelMapVec3& b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

LevelMapVec3 cross(const LevelMapVec3& a, const LevelMapVec3& b)
{
	return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x, true};
}

double length(const LevelMapVec3& a)
{
	return std::sqrt(dot(a, a));
}

LevelMapVec3 normalized(const LevelMapVec3& a, bool* ok = nullptr)
{
	const double len = length(a);
	if (!std::isfinite(len) || len < 1e-9) {
		if (ok) {
			*ok = false;
		}
		return {};
	}
	if (ok) {
		*ok = true;
	}
	return {a.x / len, a.y / len, a.z / len, true};
}

double polygonArea3d(const QVector<LevelMapVec3>& points)
{
	if (points.size() < 3) {
		return 0.0;
	}
	LevelMapVec3 sum {0, 0, 0, true};
	const LevelMapVec3& origin = points.first();
	for (int i = 1; i + 1 < points.size(); ++i) {
		sum = add(sum, cross(sub(points.at(i), origin), sub(points.at(i + 1), origin)));
	}
	return 0.5 * length(sum);
}

bool planeMatches(const MapPlane& a, const LevelMapVec3& normal, double distance)
{
	if (!a.valid) {
		return false;
	}
	const double alignment = a.normalX * normal.x + a.normalY * normal.y + a.normalZ * normal.z;
	return alignment > 1.0 - 1e-5 && std::abs(a.distance - distance) < 1e-2;
}

bool makeBevelFace(const LevelMapBrushFace& donor, const LevelMapVec3& unitNormal, double planeDistance, const LevelMapVec3& anchor,
	const QString& materialOverride, LevelMapBrushFace* out)
{
	if (!out || !unitNormal.valid || !std::isfinite(planeDistance)) {
		return false;
	}
	const LevelMapVec3 ref = std::abs(unitNormal.z) < 0.9 ? LevelMapVec3 {0, 0, 1, true} : LevelMapVec3 {1, 0, 0, true};
	bool okU = false;
	bool okV = false;
	const LevelMapVec3 u = normalized(cross(ref, unitNormal), &okU);
	const LevelMapVec3 v = normalized(cross(unitNormal, u), &okV);
	if (!okU || !okV) {
		return false;
	}
	// Project anchor onto the plane so the three defining points stay close to
	// the brush and preserve floating-point accuracy on round-trip.
	const double offset = dot(unitNormal, anchor) - planeDistance;
	const LevelMapVec3 origin = sub(anchor, scale(unitNormal, offset));
	constexpr double kSpan = 64.0;

	LevelMapBrushFace face = donor;
	// planeFromPoints(p0, p1, p2) computes cross(p0 - p1, p2 - p1) = cross(u, v) = +unitNormal.
	face.p1 = origin;
	face.p0 = add(origin, scale(u, kSpan));
	face.p2 = add(origin, scale(v, kSpan));
	if (face.explicitPlane) {
		face.planeNormal = unitNormal;
		face.planeDistance = -planeDistance;
	}
	if (!materialOverride.isEmpty()) {
		face.textureName = materialOverride;
	}
	// Keep Valve 220 and brush-primitive texture axes non-degenerate on newly
	// angled bevel planes by wrapping the donor's projection across the bend,
	// falling back to a clean face-aligned projection if needed.
	if (face.explicitTextureAxes || face.explicitTextureMatrix) {
		const LevelTextureProjection wrapped = wrappedLevelTextureProjection(donor, face);
		if (wrapped.valid && setLevelTextureProjection(&face, wrapped, false)) {
			face.textureParametersDirty = true;
		} else {
			const LevelTextureProjection fallback = levelFaceAlignedTextureProjection(face, 1.0, 1.0, QSize(64, 64));
			if (fallback.valid && setLevelTextureProjection(&face, fallback, false)) {
				face.textureParametersDirty = true;
			}
		}
	}
	*out = std::move(face);
	return true;
}

bool pruneAndValidateBrush(LevelMapBrush* brush, LevelBrushTopology* outTopology, QString* error)
{
	const MapBrushGeometry solved = solveBrushGeometry(brush->faces, brush->id, brush->entityId, MapGeometryPrecision::CompilerCompatible);
	if (!solved.solved) {
		return fail(error, Text::tr("The bevel distance is too large and collapses the brush."));
	}
	QVector<LevelMapBrushFace> active;
	active.reserve(brush->faces.size());
	for (int i = 0; i < brush->faces.size() && i < solved.faces.size(); ++i) {
		const MapFacePolygon& poly = solved.faces.at(i);
		if (poly.isValid() && polygonArea3d(poly.points) > 1e-3) {
			active << brush->faces.at(i);
		}
	}
	if (active.size() < 4) {
		return fail(error, Text::tr("The bevel distance is too large and collapses the brush."));
	}
	if (active.size() > kLevelBrushComponentMaxFaces) {
		return fail(error, Text::tr("The bevelled brush exceeds the %1-face limit. Reduce segments or bevel fewer edges.")
			.arg(kLevelBrushComponentMaxFaces));
	}
	brush->faces = std::move(active);
	for (int i = 0; i < brush->faces.size(); ++i) {
		brush->faces[i].id = i;
	}
	LevelBrushTopology topology;
	if (!levelBrushTopology(*brush, &topology, error)) {
		return false;
	}
	brush->mins = topology.geometry.mins;
	brush->maxs = topology.geometry.maxs;
	brush->boundsSolved = true;
	brush->faceCount = static_cast<int>(brush->faces.size());
	brush->textureNames.clear();
	for (const LevelMapBrushFace& face : std::as_const(brush->faces)) {
		if (!face.textureName.trimmed().isEmpty() && !brush->textureNames.contains(face.textureName)) {
			brush->textureNames.push_back(face.textureName);
		}
	}
	brush->geometryDirty = true;
	if (outTopology) {
		*outTopology = std::move(topology);
	}
	return true;
}

// Finds the two source face indices incident to each topology edge.
QVector<std::array<int, 2>> edgeIncidentFaces(const LevelBrushTopology& topology)
{
	QHash<QPair<int, int>, QVector<int>> map;
	for (int f = 0; f < topology.faces.size(); ++f) {
		const QVector<int>& loop = topology.faces.at(f);
		for (int i = 0; i < loop.size(); ++i) {
			const int a = loop.at(i);
			const int b = loop.at((i + 1) % loop.size());
			const QPair<int, int> key(std::min(a, b), std::max(a, b));
			map[key].append(f);
		}
	}
	QVector<std::array<int, 2>> result;
	result.reserve(topology.edges.size());
	for (const auto& edge : topology.edges) {
		const QVector<int> faces = map.value(qMakePair(edge[0], edge[1]));
		if (faces.size() >= 2) {
			result << std::array<int, 2> {faces.at(0), faces.at(1)};
		} else {
			result << std::array<int, 2> {-1, -1};
		}
	}
	return result;
}

} // namespace

bool bevelLevelBrush(const LevelMapBrush& source, const QVector<int>& edgeIndices, const LevelBrushBevelRequest& request,
	LevelMapBrush* result, LevelBrushEditReport* report, int* edgesBevelled, int* cornersBevelled, QString* error)
{
	if (error) {
		error->clear();
	}
	if (report) {
		*report = {};
	}
	if (edgesBevelled) {
		*edgesBevelled = 0;
	}
	if (cornersBevelled) {
		*cornersBevelled = 0;
	}
	if (!result) {
		return fail(error, Text::tr("Missing bevel brush destination."));
	}
	if (!std::isfinite(request.distance) || request.distance < 0.25 || request.distance > 4096.0) {
		return fail(error, Text::tr("Bevel distance must be between 0.25 and 4096 map units."));
	}
	if (request.segments < 1 || request.segments > kLevelBrushBevelMaxSegments) {
		return fail(error, Text::tr("Bevel segments must be a whole number from 1 to %1.").arg(kLevelBrushBevelMaxSegments));
	}
	const QString materialOverride = request.material.trimmed();
	if (!materialOverride.isEmpty() && !validLevelClipTexture(materialOverride)) {
		return fail(error, Text::tr("The bevel material name cannot contain spaces, quotes, backslashes or comments, or be only brackets."));
	}

	LevelBrushTopology before;
	if (!levelBrushTopology(source, &before, error)) {
		return false;
	}
	const QVector<std::array<int, 2>> edgeFaces = edgeIncidentFaces(before);

	QVector<int> targetEdges;
	if (edgeIndices.isEmpty()) {
		targetEdges.reserve(before.edges.size());
		for (int i = 0; i < before.edges.size(); ++i) {
			targetEdges << i;
		}
	} else {
		QSet<int> seen;
		for (const int id : edgeIndices) {
			if (id < 0 || id >= before.edges.size()) {
				return fail(error, Text::tr("Brush edge %1 does not exist on this brush.").arg(id));
			}
			if (!seen.contains(id)) {
				seen.insert(id);
				targetEdges << id;
			}
		}
	}
	if (targetEdges.isEmpty()) {
		return fail(error, Text::tr("Select at least one brush edge to bevel."));
	}

	QVector<MapPlane> existingPlanes;
	existingPlanes.reserve(source.faces.size() + targetEdges.size() * request.segments + before.vertices.size());
	for (const MapFacePolygon& poly : before.geometry.faces) {
		existingPlanes << poly.plane;
	}

	LevelMapBrush candidate = source;
	QVector<int> bevelledEdgesPerVertex(before.vertices.size(), 0);
	int usedEdges = 0;

	for (const int edgeId : std::as_const(targetEdges)) {
		const auto faces = edgeFaces.at(edgeId);
		if (faces[0] < 0 || faces[1] < 0) {
			continue;
		}
		const MapPlane& planeA = before.geometry.faces.at(faces[0]).plane;
		const MapPlane& planeB = before.geometry.faces.at(faces[1]).plane;
		const LevelMapVec3 nA {planeA.normalX, planeA.normalY, planeA.normalZ, true};
		const LevelMapVec3 nB {planeB.normalX, planeB.normalY, planeB.normalZ, true};
		const double cosPhi = std::clamp(dot(nA, nB), -0.999999, 0.999999);
		const double phi = std::acos(cosPhi);
		if (!std::isfinite(phi) || phi < 1e-3 || phi > 3.140) {
			continue;
		}
		bool okMid = false;
		const LevelMapVec3 nMid = normalized(add(nA, nB), &okMid);
		if (!okMid) {
			continue;
		}
		const LevelMapVec3& v0 = before.vertices.at(before.edges.at(edgeId)[0]);
		const LevelMapVec3& v1 = before.vertices.at(before.edges.at(edgeId)[1]);
		const LevelMapVec3 midEdge = scale(add(v0, v1), 0.5);
		const double sinHalf = std::sin(phi * 0.5);
		const double tanHalf = std::tan(phi * 0.5);
		if (sinHalf < 1e-6 || tanHalf < 1e-6) {
			continue;
		}
		// Unified circular-chord bevel: S=1 passes directly through the two
		// setback points on face A and face B at exact distance d; S>=2 splits
		// the tangent circular arc between those two setback points into S
		// equal-angle flat facets.
		const LevelMapVec3 arcCenter = sub(midEdge, scale(nMid, request.distance / sinHalf));
		const double arcRadius = request.distance / tanHalf;
		const double chordCos = std::cos(phi / (2.0 * static_cast<double>(request.segments)));
		const double sinPhi = std::sin(phi);

		bool addedAnyForEdge = false;
		for (int seg = 0; seg < request.segments; ++seg) {
			const double t = (static_cast<double>(seg) + 0.5) / static_cast<double>(request.segments);
			bool okN = false;
			const LevelMapVec3 segNormal = normalized(
				add(scale(nA, std::sin((1.0 - t) * phi) / sinPhi), scale(nB, std::sin(t * phi) / sinPhi)), &okN);
			if (!okN) {
				continue;
			}
			const double segDist = dot(segNormal, arcCenter) + arcRadius * chordCos;
			const bool duplicate = std::any_of(existingPlanes.cbegin(), existingPlanes.cend(),
				[&](const MapPlane& p) { return planeMatches(p, segNormal, segDist); });
			if (duplicate) {
				continue;
			}
			const int donorIndex = t <= 0.5 ? faces[0] : faces[1];
			LevelMapBrushFace bevelFace;
			if (!makeBevelFace(source.faces.at(donorIndex), segNormal, segDist, midEdge, materialOverride, &bevelFace)) {
				continue;
			}
			candidate.faces << bevelFace;
			existingPlanes << MapPlane {segNormal.x, segNormal.y, segNormal.z, segDist, true};
			addedAnyForEdge = true;
		}
		if (addedAnyForEdge) {
			++usedEdges;
			++bevelledEdgesPerVertex[before.edges.at(edgeId)[0]];
			++bevelledEdgesPerVertex[before.edges.at(edgeId)[1]];
		}
	}

	if (usedEdges == 0) {
		return fail(error, Text::tr("No sharp edges could be bevelled on this brush."));
	}

	LevelBrushTopology afterEdges;
	if (!pruneAndValidateBrush(&candidate, &afterEdges, error)) {
		return false;
	}

	int usedCorners = 0;
	if (request.bevelCorners) {
		// Precompute incident original faces per original vertex.
		QVector<QVector<int>> vertexFaces(before.vertices.size());
		for (int f = 0; f < before.faces.size(); ++f) {
			for (const int v : before.faces.at(f)) {
				vertexFaces[v] << f;
			}
		}
		// Adjacency of vertices in the edge-bevelled brush.
		QVector<QVector<int>> afterAdj(afterEdges.vertices.size());
		for (const auto& edge : afterEdges.edges) {
			afterAdj[edge[0]] << edge[1];
			afterAdj[edge[1]] << edge[0];
		}

		QVector<MapPlane> cornerPlanes;
		for (const MapFacePolygon& poly : afterEdges.geometry.faces) {
			cornerPlanes << poly.plane;
		}

		for (int v = 0; v < before.vertices.size(); ++v) {
			if (bevelledEdgesPerVertex.at(v) < 3 || vertexFaces.at(v).size() < 3) {
				continue;
			}
			LevelMapVec3 sumN {0, 0, 0, true};
			for (const int f : vertexFaces.at(v)) {
				const MapPlane& p = before.geometry.faces.at(f).plane;
				sumN = add(sumN, {p.normalX, p.normalY, p.normalZ, true});
			}
			bool okV = false;
			const LevelMapVec3 cornerNormal = normalized(sumN, &okV);
			if (!okV) {
				continue;
			}
			// Locate the pointed tip vertex in the edge-bevelled brush that
			// projects furthest along `cornerNormal`, then slice it flush with
			// its nearest ridge neighbour.
			int tip = -1;
			double bestProj = -std::numeric_limits<double>::infinity();
			for (int i = 0; i < afterEdges.vertices.size(); ++i) {
				const double proj = dot(cornerNormal, afterEdges.vertices.at(i));
				if (proj > bestProj) {
					bestProj = proj;
					tip = i;
				}
			}
			if (tip < 0 || afterAdj.at(tip).size() < 3) {
				continue;
			}
			double cutDist = -std::numeric_limits<double>::infinity();
			for (const int neighbour : afterAdj.at(tip)) {
				cutDist = std::max(cutDist, dot(cornerNormal, afterEdges.vertices.at(neighbour)));
			}
			if (!std::isfinite(cutDist) || cutDist >= bestProj - 0.05) {
				continue;
			}
			const bool duplicate = std::any_of(cornerPlanes.cbegin(), cornerPlanes.cend(),
				[&](const MapPlane& p) { return planeMatches(p, cornerNormal, cutDist); });
			if (duplicate) {
				continue;
			}
			int donorIndex = vertexFaces.at(v).first();
			double bestAlign = -2.0;
			for (const int f : vertexFaces.at(v)) {
				const MapPlane& p = before.geometry.faces.at(f).plane;
				const double align = p.normalX * cornerNormal.x + p.normalY * cornerNormal.y + p.normalZ * cornerNormal.z;
				if (align > bestAlign) {
					bestAlign = align;
					donorIndex = f;
				}
			}
			LevelMapBrushFace cornerFace;
			if (!makeBevelFace(source.faces.at(donorIndex), cornerNormal, cutDist, afterEdges.vertices.at(tip), materialOverride, &cornerFace)) {
				continue;
			}
			candidate.faces << cornerFace;
			cornerPlanes << MapPlane {cornerNormal.x, cornerNormal.y, cornerNormal.z, cutDist, true};
			++usedCorners;
		}
		if (usedCorners > 0) {
			if (!pruneAndValidateBrush(&candidate, &afterEdges, error)) {
				return false;
			}
		}
	}

	if (candidate.faces.size() <= source.faces.size() && afterEdges.vertices.size() == before.vertices.size()) {
		return fail(error, Text::tr("The bevel did not change the brush geometry. Try a larger distance."));
	}

	if (report) {
		report->verticesBefore = static_cast<int>(before.vertices.size());
		report->verticesAfter = static_cast<int>(afterEdges.vertices.size());
		report->facesBefore = static_cast<int>(source.faces.size());
		report->facesAfter = static_cast<int>(candidate.faces.size());
		report->changed = true;
	}
	if (edgesBevelled) {
		*edgesBevelled = usedEdges;
	}
	if (cornersBevelled) {
		*cornersBevelled = usedCorners;
	}
	*result = std::move(candidate);
	return true;
}

bool bevelLevelMapBrushes(LevelMapDocument* document, const QVector<int>& brushIds, const QVector<LevelMapComponentSet>& edgeSets,
	const LevelBrushBevelRequest& request, LevelBrushBevelReport* report, QString* error)
{
	LevelBrushBevelReport staged;
	if (const auto guarded = guardLevelSceneEdit(document, error, [&](LevelMapDocument* candidate) {
			return bevelLevelMapBrushes(candidate, brushIds, edgeSets, request, report ? &staged : nullptr, error);
		});
		guarded.has_value()) {
		if (*guarded && report) {
			*report = staged;
		}
		return *guarded;
	}
	if (error) {
		error->clear();
	}
	if (report) {
		*report = {};
	}
	if (!document || (document->format != LevelMapFormat::QuakeMap && document->format != LevelMapFormat::Quake3Map)) {
		return fail(error, Text::tr("Open a Quake-family map to bevel brushes."));
	}

	// Build brush -> edge list map (empty vector means all edges of the brush).
	QMap<int, QVector<int>> targets;
	QSet<int> wholeBrushes;
	for (const int brushId : brushIds) {
		wholeBrushes.insert(brushId);
		targets.insert(brushId, {});
	}
	for (const LevelMapComponentSet& set : edgeSets) {
		if (set.object.kind != LevelMapSelectionKind::QuakeBrush || set.kind != LevelBrushComponent::Edge || set.components.isEmpty()) {
			continue;
		}
		if (wholeBrushes.contains(set.object.objectId)) {
			continue;
		}
		QVector<int>& list = targets[set.object.objectId];
		for (const int edge : set.components) {
			if (!list.contains(edge)) {
				list << edge;
			}
		}
	}
	if (targets.isEmpty()) {
		return fail(error, Text::tr("Select brushes or pick brush edges to bevel."));
	}
	if (targets.size() > 256) {
		return fail(error, Text::tr("Select at most 256 brushes to bevel at once."));
	}

	const QSet<QString> hidden = levelMapHiddenObjects(*document);
	std::optional<LevelSceneSelectionContext> context;
	if (!document->openSceneGroups.isEmpty()) {
		context = levelSceneSelectionContext(*document);
	}

	LevelBrushBevelReport result;
	QMap<int, LevelMapBrush> replacements;
	int found = 0;

	for (const LevelMapBrush& brush : std::as_const(document->brushes)) {
		if (!targets.contains(brush.id)) {
			continue;
		}
		++found;
		const QString self = levelMapSelectionRefId({LevelMapSelectionKind::QuakeBrush, brush.id});
		const QString owner = levelMapSelectionRefId({LevelMapSelectionKind::Entity, brush.entityId});
		if (hidden.contains(self) || hidden.contains(owner)) {
			result.skipped << Text::tr("Brush %1 is hidden.").arg(brush.id);
			continue;
		}
		if (context && !context->openGroup.isEmpty() && !context->allowedObjects.contains(self)) {
			result.skipped << Text::tr("Brush %1 is outside the open group.").arg(brush.id);
			continue;
		}
		LevelMapBrush bevelled;
		LevelBrushEditReport edit;
		int edges = 0;
		int corners = 0;
		QString problem;
		if (!bevelLevelBrush(brush, targets.value(brush.id), request, &bevelled, &edit, &edges, &corners, &problem)) {
			return fail(error, Text::tr("Brush %1: %2").arg(brush.id).arg(problem));
		}
		replacements.insert(brush.id, std::move(bevelled));
		++result.brushesChanged;
		result.edgesBevelled += edges;
		result.cornersBevelled += corners;
		result.facesAdded += std::max(0, edit.facesAfter - edit.facesBefore);
	}
	if (found != targets.size()) {
		return fail(error, Text::tr("A brush to bevel no longer exists."));
	}
	if (replacements.isEmpty()) {
		return fail(error, result.skipped.isEmpty() ? Text::tr("No visible brushes to bevel.") : result.skipped.join(QLatin1Char('\n')));
	}

	const QString description = Text::tr("Bevel %n brush(es)", nullptr, result.brushesChanged);
	if (!replaceLevelMapComponentGeometry(document, replacements, {}, description, error)) {
		return false;
	}
	if (report) {
		*report = result;
	}
	return true;
}

QJsonObject levelBrushBevelReportJson(const LevelBrushBevelReport& report)
{
	return {
		{QStringLiteral("brushesChanged"), report.brushesChanged},
		{QStringLiteral("edgesBevelled"), report.edgesBevelled},
		{QStringLiteral("cornersBevelled"), report.cornersBevelled},
		{QStringLiteral("facesAdded"), report.facesAdded},
		{QStringLiteral("skipped"), QJsonArray::fromStringList(report.skipped)},
	};
}

} // namespace slopstudio
