#include "core/model_mesh_tools.h"

#include "core/model_mesh_tools_p.h"
#include "core/model_vertex_identity.h"
#include "core/model_skeleton.h"
#include "core/model_vertex_origins.h"
#include "core/model_transform_axes.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <numeric>

namespace slopstudio
{
namespace model_tools
{
bool fail(QString *error, const QString &message)
{
	if (error)
		*error = message;
	return false;
}

P3 faceCross(const ModelSurface &surface, int frame, const ModelTriangle &t)
{
	const auto a = position(surface, frame, t.a), b = position(surface, frame, t.b), c = position(surface, frame, t.c);
	return cross(b - a, c - a);
}

P3 cornerNormal(const ModelSurface &surface, int frame, const ModelTriangle &t, int corner)
{
	const int v[3]{t.a, t.b, t.c};
	const P3 p = position(surface, frame, v[corner]);
	const P3 next = position(surface, frame, v[(corner + 1) % 3]) - p, previous = position(surface, frame, v[(corner + 2) % 3]) - p;
	const double ln = length(next), lp = length(previous);
	if (ln <= 0 || lp <= 0)
		return {0, 0, 0};
	const double angle = std::acos(std::clamp(dot(next, previous) / (ln * lp), -1.0, 1.0));
	return unit(cross(next, previous)) * angle;
}

double minimumAngle(P3 a, P3 b, P3 c)
{
	const auto angle = [](P3 at, P3 p, P3 q)
	{
		const P3 u = p - at, v = q - at;
		const double lu = length(u), lv = length(v);
		if (lu <= 0 || lv <= 0)
			return 0.0;
		return std::acos(std::clamp(dot(u, v) / (lu * lv), -1.0, 1.0));
	};
	return std::min({angle(a, b, c), angle(b, c, a), angle(c, a, b)});
}

bool collapsedInAnyFrame(const ModelSurface &surface, const ModelTriangle &t)
{
	for (const auto &frame : surface.frames)
	{
		if (collapsedTriangle(frame.positions[t.a], frame.positions[t.b], frame.positions[t.c]))
			return true;
	}
	return false;
}

bool flipsInAnyFrame(const ModelSurface &surface, const ModelTriangle &before, const ModelTriangle &after)
{
	for (int frame = 0; frame < surface.frames.size(); ++frame)
	{
		if (dot(faceCross(surface, frame, before), faceCross(surface, frame, after)) <= 0)
			return true;
	}
	return false;
}

int appendCopy(ModelSurface *surface, int source)
{
	const int index = surface->texCoords.size();
	const auto uv = surface->texCoords[source];
	surface->texCoords.append(uv);
	if (!surface->topologyVertices.isEmpty())
		surface->topologyVertices.append(surface->topologyVertices[source]);
	appendModelVertexOriginCopy(surface, source);
	for (auto &frame : surface->frames)
	{
		const auto p = frame.positions[source], n = frame.normals[source];
		frame.positions.append(p);
		frame.normals.append(n);
	}
	surface->vertexCount = surface->texCoords.size();
	return index;
}

int appendBlend(ModelSurface *surface, const QVector<QPair<int, double>> &weights)
{
	double u = 0, v = 0;
	for (const auto &[vertex, weight] : weights)
	{
		u += weight * surface->texCoords[vertex].u;
		v += weight * surface->texCoords[vertex].v;
	}
	const int index = surface->texCoords.size();
	surface->texCoords.append({float(u), float(v)});
	if (!surface->topologyVertices.isEmpty())
		surface->topologyVertices.append(index);
	appendModelVertexOriginBlend(surface, weights);
	for (auto &frame : surface->frames)
	{
		P3 p{0, 0, 0}, n{0, 0, 0};
		for (const auto &[vertex, weight] : weights)
		{
			p = p + point(frame.positions[vertex]) * weight;
			n = n + unit(point(frame.normals[vertex])) * weight;
		}
		const P3 normal = length(n) > 1e-9 ? unit(n) : unit(point(frame.normals[weights.first().first]));
		frame.positions.append(vec(p));
		frame.normals.append(vec(normal));
	}
	surface->vertexCount = surface->texCoords.size();
	return index;
}

int appendLerp(ModelSurface *surface, int a, int b, double t)
{
	return appendBlend(surface, {{a, 1.0 - t}, {b, t}});
}

bool reserveCapacity(const ModelMesh &mesh, int surface, qint64 addedVertices, qint64 addedTriangles, QString *error)
{
	qint64 vertices = addedVertices, triangles = addedTriangles;
	for (const auto &s : mesh.surfaces)
	{
		vertices += s.vertexCount;
		triangles += s.triangles.size();
	}
	const qint64 frames = std::max<qint64>(1, mesh.frames.size());
	if (surface < 0 || surface >= mesh.surfaces.size() || mesh.surfaces[surface].vertexCount + addedVertices > modelDocumentMaxVertices ||
		mesh.surfaces[surface].triangles.size() + addedTriangles > modelDocumentMaxTriangles || vertices > modelDocumentMaxVertices ||
		vertices * frames > modelDocumentMaxFrameVertices || triangles > modelDocumentMaxTriangles)
	{
		return fail(error, Text::tr("The edit would exceed the model's vertex, animation storage or triangle limit."));
	}
	return true;
}

QSet<int> usedVertices(const ModelSurface &surface)
{
	QSet<int> used;
	used.reserve(surface.vertexCount);
	for (const auto &t : surface.triangles)
	{
		used.insert(t.a);
		used.insert(t.b);
		used.insert(t.c);
	}
	return used;
}

QSet<ModelEdge> surfaceEdgeSet(const ModelSurface &surface)
{
	QSet<ModelEdge> edges;
	edges.reserve(surface.triangles.size() * 2);
	for (const auto &t : surface.triangles)
	{
		edges.insert(modelEdge(t.a, t.b));
		edges.insert(modelEdge(t.b, t.c));
		edges.insert(modelEdge(t.c, t.a));
	}
	return edges;
}

namespace
{
bool refreshNormalsIn(ModelSurface *surface, const QSet<int> &vertices, ModelWorkProgress &work, int onlyFrame, bool topologyEdit)
{
	if (vertices.isEmpty())
		return work.check();
	ModelGeometricTopology topology;
	if (!buildModelGeometricTopology(*surface, &topology))
		return false;
	QHash<int, QVector<int>> indexFaces;
	QSet<int> groups;
	for (int vertex : vertices)
	{
		if (vertex >= 0 && vertex < surface->vertexCount)
			groups.insert(topology.group(vertex));
	}
	if (topologyEdit)
		for (int group : std::as_const(groups))
			for (int copy : topology.copies[group])
				markModelVertexOriginNormals(surface, copy);
	// Faces are only read: a non-const index would detach the shared triangle
	// array, costing undo memory and the document's topology reuse.
	const auto &triangles = std::as_const(surface->triangles);
	for (int face = 0; face < triangles.size(); ++face)
	{
		if (!work.step())
			return false;
		const auto &t = triangles[face];
		for (int corner : {t.a, t.b, t.c})
		{
			if (vertices.contains(corner))
				indexFaces[corner].append(face);
		}
	}
	QVector<int> ordered = groups.values().toVector();
	std::sort(ordered.begin(), ordered.end());
	// Ends of stored sharp edges never blend their copies, even when the faces
	// happen to be coplanar now: each copy keeps its own fan's normal.
	QSet<int> sharpIdentities;
	if (!surface->topologyVertices.isEmpty())
		for (const auto &pair : std::as_const(surface->sharpEdges))
			sharpIdentities << pair.first << pair.second;
	for (int frame = 0; frame < surface->frames.size(); ++frame)
	{
		if (onlyFrame >= 0 && frame != onlyFrame)
			continue;
		auto &normals = surface->frames[frame].normals;
		for (int group : std::as_const(ordered))
		{
			if (!work.step())
				return false;
			const auto &copies = topology.copies[group];
			if (copies.isEmpty())
				continue;
			const P3 first = unit(point(normals[copies.first()]));
			bool smooth = copies.size() == 1 || !sharpIdentities.contains(surface->topologyVertices.value(copies.first(), -1));
			for (int copy : copies)
			{
				if (dot(unit(point(normals[copy])), first) < 0.9999)
					smooth = false;
			}
			if (smooth)
			{
				P3 sum{0, 0, 0};
				for (int face : topology.groupFaces[group])
					sum = sum + matchingCornerNormal(*surface, frame, triangles[face],
													 [&](int v) { return topology.group(v) == group; });
				if (length(sum) > 1e-12)
				{
					const auto n = vec(unit(sum));
					for (int copy : copies)
						normals[copy] = n;
				}
				continue;
			}
			for (int copy : copies)
			{
				if (!vertices.contains(copy))
					continue;
				P3 sum{0, 0, 0};
				for (int face : indexFaces.value(copy))
					sum = sum + matchingCornerNormal(*surface, frame, triangles[face], [&](int v) { return v == copy; });
				if (length(sum) > 1e-12)
					normals[copy] = vec(unit(sum));
			}
		}
	}
	return work.check();
}
} // namespace

bool refreshNormals(ModelSurface *surface, const QSet<int> &vertices, ModelWorkProgress &work)
{
	return refreshNormalsIn(surface, vertices, work, -1, true);
}

bool refreshNormals(ModelSurface *surface, const QSet<int> &vertices, ModelWorkProgress &work, int onlyFrame)
{
	return refreshNormalsIn(surface, vertices, work, onlyFrame, false);
}

void pruneSeams(ModelSurface *surface)
{
	if (surface->uvSeams.isEmpty())
		return;
	const auto edges = surfaceEdgeSet(*surface);
	for (auto it = surface->uvSeams.begin(); it != surface->uvSeams.end();)
	{
		if (!edges.contains(*it))
			it = surface->uvSeams.erase(it);
		else
			++it;
	}
}

bool compactUnused(ModelSurface *surface, const QSet<int> &candidates, ModelSelection *selection, ModelWorkProgress &work)
{
	const auto used = usedVertices(*surface);
	QVector<int> mapping(surface->vertexCount, -1);
	int next = 0;
	bool removed = false;
	for (int i = 0; i < surface->vertexCount; ++i)
	{
		if (candidates.contains(i) && !used.contains(i))
		{
			removed = true;
			continue;
		}
		mapping[i] = next++;
	}
	if (!removed)
		return work.check();
	QVector<ModelTexCoord> coords;
	QVector<int> identities, kept;
	coords.reserve(next);
	kept.reserve(next);
	for (int i = 0; i < surface->vertexCount; ++i)
	{
		if (mapping[i] >= 0)
		{
			coords.append(surface->texCoords[i]);
			kept.append(i);
			if (!surface->topologyVertices.isEmpty()) identities.append(surface->topologyVertices[i]);
		}
	}
	for (auto &frame : surface->frames)
	{
		if (!work.step())
			return false;
		QVector<ModelVec3> positions, normals;
		positions.reserve(next);
		normals.reserve(next);
		for (int i = 0; i < mapping.size(); ++i)
		{
			if (mapping[i] >= 0)
			{
				positions.append(frame.positions[i]);
				normals.append(frame.normals[i]);
			}
		}
		frame.positions = std::move(positions);
		frame.normals = std::move(normals);
	}
	for (auto &t : surface->triangles)
		t = {mapping[t.a], mapping[t.b], mapping[t.c]};
	QSet<ModelEdge> seams;
	for (auto seam : std::as_const(surface->uvSeams))
	{
		if (mapping[seam.first] >= 0 && mapping[seam.second] >= 0)
			seams.insert(modelEdge(mapping[seam.first], mapping[seam.second]));
	}
	surface->uvSeams = std::move(seams);
	surface->texCoords = std::move(coords);
	surface->topologyVertices = std::move(identities);
	compactModelVertexIdentities(surface);
	surface->vertexCount = next;
	rebuildModelVertexOrigins(surface, surface->editOrigins, kept);
	if (selection)
	{
		QSet<int> vertices;
		for (int v : std::as_const(selection->vertices))
		{
			if (v >= 0 && v < mapping.size() && mapping[v] >= 0)
				vertices.insert(mapping[v]);
		}
		QSet<ModelEdge> edges;
		for (auto e : std::as_const(selection->edges))
		{
			if (e.first < mapping.size() && e.second < mapping.size() && mapping[e.first] >= 0 && mapping[e.second] >= 0)
				edges.insert(modelEdge(mapping[e.first], mapping[e.second]));
		}
		selection->vertices = std::move(vertices);
		selection->edges = std::move(edges);
	}
	return work.check();
}

QSet<int> selectedVertexSet(const ModelSurface &surface, const ModelSelection &selection)
{
	auto vertices = selection.vertices;
	for (auto edge : selection.edges)
	{
		vertices.insert(edge.first);
		vertices.insert(edge.second);
	}
	for (int face : selection.faces)
	{
		if (face < 0 || face >= surface.triangles.size())
			continue;
		const auto &t = surface.triangles[face];
		vertices.insert(t.a);
		vertices.insert(t.b);
		vertices.insert(t.c);
	}
	return vertices;
}

QSet<int> expandToCopies(const ModelGeometricTopology &topology, const QSet<int> &vertices)
{
	QSet<int> result;
	for (int vertex : vertices)
	{
		const int group = topology.group(vertex);
		if (group < 0)
			continue;
		for (int copy : topology.copies[group])
			result.insert(copy);
	}
	return result;
}

void removeDuplicateFaces(ModelSurface *surface, const QSet<int> &touchedVertices)
{
	std::map<std::array<int, 3>, int> seen;
	QVector<ModelTriangle> kept;
	kept.reserve(surface->triangles.size());
	for (const auto &t : std::as_const(surface->triangles))
	{
		if (touchedVertices.contains(t.a) || touchedVertices.contains(t.b) || touchedVertices.contains(t.c))
		{
			std::array<int, 3> key{t.a, t.b, t.c};
			std::sort(key.begin(), key.end());
			if (!seen.emplace(key, kept.size()).second)
				continue;
		}
		kept.append(t);
	}
	surface->triangles = std::move(kept);
}

bool triangulatePolygon(const ModelSurface &surface, int frame, const QVector<int> &polygon, P3 normal, QVector<ModelTriangle> *result,
						ModelWorkProgress *work)
{
	result->clear();
	const int count = polygon.size();
	if (count < 3 || count > 4096)
		return false;
	if (count == 3)
	{
		result->append({polygon[0], polygon[1], polygon[2]});
		return true;
	}
	normal = unit(normal);
	if (length(normal) <= 0)
		return false;
	// An orthonormal basis of the projection plane, right-handed about normal.
	const P3 helper = std::abs(normal.x) < 0.9 ? P3{1, 0, 0} : P3{0, 1, 0};
	const P3 u = unit(cross(helper, normal)), v = cross(normal, u);
	QVector<P2> points(count);
	QVector<P3> spatial(count);
	for (int i = 0; i < count; ++i)
	{
		if (work && !work->step())
			return false;
		spatial[i] = position(surface, frame, polygon[i]);
		points[i] = {dot(spatial[i], u), dot(spatial[i], v)};
	}
	if (area(points) <= 0)
		return false;
	double scale = 0;
	for (int i = 0; i < count; ++i)
		scale = std::max({scale, std::abs(points[i].x), std::abs(points[i].y)});
	const double epsilon = std::max(1e-12, scale * scale * 1e-12);
	QVector<int> remaining(count);
	std::iota(remaining.begin(), remaining.end(), 0);
	const auto inside = [&](int a, int b, int c, int p)
	{
		// Strictly inside or on the ear's open edges; coincident corners are ignored.
		const P2 pa = points[a], pb = points[b], pc = points[c], pp = points[p];
		const auto same = [](P2 x, P2 y) { return x.x == y.x && x.y == y.y; };
		if (same(pp, pa) || same(pp, pb) || same(pp, pc))
			return false;
		return orient(pa, pb, pp) >= -epsilon && orient(pb, pc, pp) >= -epsilon && orient(pc, pa, pp) >= -epsilon;
	};
	while (remaining.size() > 3)
	{
		int best = -1;
		double bestQuality = -1;
		const int size = remaining.size();
		for (int i = 0; i < size; ++i)
		{
			if (work && !work->step())
				return false;
			const int a = remaining[(i + size - 1) % size], b = remaining[i], c = remaining[(i + 1) % size];
			if (orient(points[a], points[b], points[c]) <= epsilon)
				continue;
			bool ear = true;
			for (int j = 0; j < size && ear; ++j)
			{
				if (work && !work->step())
					return false;
				const int p = remaining[j];
				if (p != a && p != b && p != c && inside(a, b, c, p))
					ear = false;
			}
			if (!ear)
				continue;
			const double quality = minimumAngle(spatial[a], spatial[b], spatial[c]);
			if (quality > bestQuality + 1e-12)
			{
				best = i;
				bestQuality = quality;
			}
		}
		if (best < 0)
			return false;
		const int a = remaining[(best + size - 1) % size], b = remaining[best], c = remaining[(best + 1) % size];
		result->append({polygon[a], polygon[b], polygon[c]});
		remaining.removeAt(best);
	}
	if (orient(points[remaining[0]], points[remaining[1]], points[remaining[2]]) <= epsilon)
		return false;
	result->append({polygon[remaining[0]], polygon[remaining[1]], polygon[remaining[2]]});
	return true;
}

bool splitSurfaceEdges(ModelSurface *surface, const ModelGeometricTopology &topology, const QHash<ModelEdge, double> &cuts, int frame,
					   QHash<ModelEdge, int> *created, QVector<int> *faceSource, ModelWorkProgress &work)
{
	QHash<ModelEdge, int> points;
	QHash<ModelEdge, int> identities;
	auto keys = cuts.keys();
	std::sort(keys.begin(), keys.end());
	for (auto edge : std::as_const(keys))
	{
		if (!work.step())
			return false;
		int a = edge.first, b = edge.second;
		if (topology.group(a) > topology.group(b))
			std::swap(a, b);
		const int added = appendLerp(surface, a, b, cuts.value(edge));
		if (!surface->topologyVertices.isEmpty())
		{
			const auto geometric = topology.geometricEdge(a, b);
			if (!identities.contains(geometric)) identities.insert(geometric, added);
			surface->topologyVertices[added] = identities.value(geometric);
		}
		points.insert(edge, added);
	}
	const auto at = [&](int a, int b) { return points.value(modelEdge(a, b), -1); };
	QVector<ModelTriangle> triangles;
	QVector<int> sources;
	triangles.reserve(surface->triangles.size() + points.size() * 2);
	const auto addFace = [&](int source, int a, int b, int c)
	{
		triangles.append({a, b, c});
		sources.append(source);
	};
	for (int face = 0; face < surface->triangles.size(); ++face)
	{
		if (!work.step())
			return false;
		const auto t = surface->triangles[face];
		const int ab = at(t.a, t.b), bc = at(t.b, t.c), ca = at(t.c, t.a);
		const int count = (ab >= 0) + (bc >= 0) + (ca >= 0);
		if (count == 0)
		{
			addFace(face, t.a, t.b, t.c);
		}
		else if (count == 1)
		{
			// Rotate so the split edge runs x -> y.
			const int x = ab >= 0 ? t.a : bc >= 0 ? t.b : t.c, y = ab >= 0 ? t.b : bc >= 0 ? t.c : t.a,
					  z = ab >= 0 ? t.c : bc >= 0 ? t.a : t.b, m = ab >= 0 ? ab : bc >= 0 ? bc : ca;
			addFace(face, x, m, z);
			addFace(face, m, y, z);
		}
		else if (count == 2)
		{
			// Rotate so the split edges are x -> y and y -> z (tip y).
			int x, y, z, m1, m2;
			if (ab >= 0 && bc >= 0)
			{
				x = t.a, y = t.b, z = t.c, m1 = ab, m2 = bc;
			}
			else if (bc >= 0 && ca >= 0)
			{
				x = t.b, y = t.c, z = t.a, m1 = bc, m2 = ca;
			}
			else
			{
				x = t.c, y = t.a, z = t.b, m1 = ca, m2 = ab;
			}
			addFace(face, m1, y, m2);
			const P3 px = position(*surface, frame, x), pz = position(*surface, frame, z), p1 = position(*surface, frame, m1),
					 p2 = position(*surface, frame, m2);
			const double first = std::min(minimumAngle(px, p1, p2), minimumAngle(px, p2, pz));
			const double second = std::min(minimumAngle(px, p1, pz), minimumAngle(p1, p2, pz));
			if (first >= second)
			{
				addFace(face, x, m1, m2);
				addFace(face, x, m2, z);
			}
			else
			{
				addFace(face, x, m1, z);
				addFace(face, m1, m2, z);
			}
		}
		else
		{
			addFace(face, t.a, ab, ca);
			addFace(face, ab, t.b, bc);
			addFace(face, ca, bc, t.c);
			addFace(face, ab, bc, ca);
		}
	}
	for (auto it = points.cbegin(); it != points.cend(); ++it)
	{
		if (surface->uvSeams.remove(it.key()))
		{
			surface->uvSeams.insert(modelEdge(it.key().first, it.value()));
			surface->uvSeams.insert(modelEdge(it.value(), it.key().second));
		}
	}
	surface->triangles = std::move(triangles);
	if (created)
		*created = points;
	if (faceSource)
		*faceSource = std::move(sources);
	return work.check();
}

namespace
{
QVector<int> sortedValues(const QSet<int> &values)
{
	auto result = values.values().toVector();
	std::sort(result.begin(), result.end());
	return result;
}
QVector<ModelEdge> sortedEdges(const QSet<ModelEdge> &values)
{
	auto result = values.values().toVector();
	std::sort(result.begin(), result.end());
	return result;
}
using Directed = QHash<QPair<int, int>, int>;
Directed directedEdges(const ModelSurface &surface)
{
	Directed directed;
	directed.reserve(surface.triangles.size() * 3);
	for (int face = 0; face < surface.triangles.size(); ++face)
	{
		const auto &t = surface.triangles[face];
		directed.insert({t.a, t.b}, face);
		directed.insert({t.b, t.c}, face);
		directed.insert({t.c, t.a}, face);
	}
	return directed;
}
// Faces whose corners include both ends of each undirected indexed edge.
using EdgeUses = QHash<ModelEdge, int>;
// A face's distinct undirected edges; a face repeating an index counts once.
QVector<ModelEdge> distinctFaceEdges(const ModelTriangle &t)
{
	QVector<ModelEdge> edges;
	for (auto edge : {modelEdge(t.a, t.b), modelEdge(t.b, t.c), modelEdge(t.c, t.a)})
	{
		if (!edges.contains(edge))
			edges.append(edge);
	}
	return edges;
}
EdgeUses edgeUseCounts(const ModelSurface &surface)
{
	EdgeUses uses;
	uses.reserve(surface.triangles.size() * 3);
	for (const auto &t : surface.triangles)
	{
		for (auto edge : distinctFaceEdges(t))
			++uses[edge];
	}
	return uses;
}
void setFace(ModelSurface *surface, Directed *directed, EdgeUses *uses, int face, const ModelTriangle &t)
{
	const auto old = surface->triangles[face];
	for (const auto &edge : {qMakePair(old.a, old.b), qMakePair(old.b, old.c), qMakePair(old.c, old.a)})
	{
		if (directed->value(edge, -1) == face)
			directed->remove(edge);
	}
	for (auto edge : distinctFaceEdges(old))
	{
		auto it = uses->find(edge);
		if (it != uses->end() && --it.value() <= 0)
			uses->erase(it);
	}
	surface->triangles[face] = t;
	directed->insert({t.a, t.b}, face);
	directed->insert({t.b, t.c}, face);
	directed->insert({t.c, t.a}, face);
	for (auto edge : distinctFaceEdges(t))
		++(*uses)[edge];
}
// Corners of the two faces across an indexed edge as quad x, d, y, c, where
// the first face runs x -> y -> c and the second y -> x -> d.
struct EdgeQuad
{
	int first = -1, second = -1;
	int x = -1, y = -1, c = -1, d = -1;
};
bool edgeQuad(const ModelSurface &surface, const Directed &directed, const EdgeUses &edgeUses, ModelEdge edge, EdgeQuad *quad)
{
	int first = directed.value({edge.first, edge.second}, -1), second = directed.value({edge.second, edge.first}, -1);
	if (first < 0 || second < 0 || first == second)
		return false;
	quad->first = first;
	quad->second = second;
	quad->x = edge.first;
	quad->y = edge.second;
	const auto &f = surface.triangles[first], &g = surface.triangles[second];
	for (int v : {f.a, f.b, f.c})
	{
		if (v != edge.first && v != edge.second)
			quad->c = v;
	}
	for (int v : {g.a, g.b, g.c})
	{
		if (v != edge.first && v != edge.second)
			quad->d = v;
	}
	// Exactly two faces may use the edge.
	return edgeUses.value(modelEdge(edge.first, edge.second)) == 2 && quad->c >= 0 && quad->d >= 0;
}
bool strictlyConvex(const std::array<P3, 4> &q)
{
	P3 axis{0, 0, 0};
	for (int i = 0; i < 4; ++i)
		axis = axis + cross(q[(i + 1) % 4] - q[i], q[(i + 2) % 4] - q[(i + 1) % 4]);
	axis = unit(axis);
	double scale = 0;
	for (int i = 0; i < 4; ++i)
		scale = std::max(scale, length(q[(i + 1) % 4] - q[i]));
	if (length(axis) <= 0 || scale <= 0)
		return false;
	for (int i = 0; i < 4; ++i)
	{
		const P3 previous = q[(i + 3) % 4] - q[i], next = q[(i + 1) % 4] - q[i];
		if (dot(cross(next, previous), axis) <= 1e-9 * scale * scale)
			return false;
	}
	return true;
}
} // namespace

bool rotateEdges(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	auto &surface = mesh->surfaces[selection->surface];
	if (selection->edges.isEmpty() || !selection->faces.isEmpty() || !selection->vertices.isEmpty())
		return fail(error, Text::tr("Select one or more edges between two faces to rotate."));
	const int frame = edit.tool.referenceFrame;
	ModelGeometricTopology topology;
	if (!buildModelGeometricTopology(surface, &topology, error))
		return false;
	auto directed = directedEdges(surface);
	auto edgeUses = edgeUseCounts(surface);
	QSet<ModelEdge> rotated;
	QSet<int> touched;
	for (auto edge : sortedEdges(selection->edges))
	{
		if (!work.step())
			return false;
		EdgeQuad quad;
		if (!edgeQuad(surface, directed, edgeUses, edge, &quad) && !edgeQuad(surface, directed, edgeUses, {edge.second, edge.first}, &quad))
		{
			return fail(error, Text::tr("Edge %1–%2 cannot rotate: it needs exactly two consistently wound faces on one UV island.")
								   .arg(edge.first)
								   .arg(edge.second));
		}
		if (quad.c == quad.d || topology.group(quad.c) == topology.group(quad.d) || directed.contains({quad.c, quad.d}) ||
			directed.contains({quad.d, quad.c}) || topology.edgeFaces.contains(topology.geometricEdge(quad.c, quad.d)))
		{
			return fail(error, Text::tr("Edge %1–%2 cannot rotate: its opposite corners are already connected.").arg(edge.first).arg(edge.second));
		}
		const std::array<P3, 4> corners{position(surface, frame, quad.x), position(surface, frame, quad.d),
										position(surface, frame, quad.y), position(surface, frame, quad.c)};
		if (!strictlyConvex(corners))
		{
			return fail(error, Text::tr("Edge %1–%2 cannot rotate: its two faces do not form a convex quad in the reference pose.")
								   .arg(edge.first)
								   .arg(edge.second));
		}
		const ModelTriangle first{quad.x, quad.d, quad.c}, second{quad.d, quad.y, quad.c};
		if (collapsedInAnyFrame(surface, first) || collapsedInAnyFrame(surface, second))
		{
			return fail(error, Text::tr("Edge %1–%2 cannot rotate: a new face would collapse in an animation pose.").arg(edge.first).arg(edge.second));
		}
		const auto oldFirst = surface.triangles[quad.first], oldSecond = surface.triangles[quad.second];
		setFace(&surface, &directed, &edgeUses, quad.first, first);
		setFace(&surface, &directed, &edgeUses, quad.second, second);
		const auto updateEdgeFaces = [&](int face, const ModelTriangle &beforeFace, const ModelTriangle &afterFace)
		{
			for (const auto e : {topology.geometricEdge(beforeFace.a, beforeFace.b), topology.geometricEdge(beforeFace.b, beforeFace.c),
								 topology.geometricEdge(beforeFace.c, beforeFace.a)})
			{
				auto it = topology.edgeFaces.find(e);
				if (it != topology.edgeFaces.end())
				{
					it.value().removeAll(face);
					if (it.value().isEmpty())
						topology.edgeFaces.erase(it);
				}
			}
			for (const auto e : {topology.geometricEdge(afterFace.a, afterFace.b), topology.geometricEdge(afterFace.b, afterFace.c),
								 topology.geometricEdge(afterFace.c, afterFace.a)})
				topology.edgeFaces[e].append(face);
		};
		updateEdgeFaces(quad.first, oldFirst, first);
		updateEdgeFaces(quad.second, oldSecond, second);
		surface.uvSeams.remove(modelEdge(quad.x, quad.y));
		if (!surface.topologyVertices.isEmpty() && !surface.sharpEdges.isEmpty())
			surface.sharpEdges.remove(modelEdge(surface.topologyVertices[quad.x], surface.topologyVertices[quad.y]));
		rotated.remove(modelEdge(quad.x, quad.y));
		rotated.insert(modelEdge(quad.c, quad.d));
		touched << quad.x << quad.y << quad.c << quad.d;
	}
	if (!refreshNormals(&surface, touched, work))
		return false;
	selection->edges = rotated;
	return work.check();
}

bool pokeFaces(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	const auto faces = sortedValues(selection->faces);
	if (faces.isEmpty())
		return fail(error, Text::tr("Select at least one face to poke."));
	if (!reserveCapacity(*mesh, selection->surface, faces.size(), qint64(faces.size()) * 2, error))
		return false;
	auto &surface = mesh->surfaces[selection->surface];
	const double offset = edit.tool.offset;
	QSet<int> result, touched;
	for (int face : faces)
	{
		if (!work.step())
			return false;
		const auto t = surface.triangles[face];
		const int centre = appendBlend(&surface, {{t.a, 1.0 / 3}, {t.b, 1.0 / 3}, {t.c, 1.0 / 3}});
		for (int frame = 0; frame < surface.frames.size(); ++frame)
		{
			const P3 n = unit(faceCross(surface, frame, t));
			if (length(n) <= 0)
				continue;
			surface.frames[frame].normals[centre] = vec(n);
			if (offset != 0)
				surface.frames[frame].positions[centre] = vec(position(surface, frame, centre) + n * offset);
		}
		// A lifted centre leaves its blend: skinned, it is rebound there.
		if (offset != 0)
			markModelVertexOriginRepose(&surface, centre);
		surface.triangles[face] = {t.a, t.b, centre};
		result << face << surface.triangles.size() << surface.triangles.size() + 1;
		surface.triangles.append({t.b, t.c, centre});
		surface.triangles.append({t.c, t.a, centre});
		if (offset != 0)
			touched << t.a << t.b << t.c << centre;
	}
	if (!refreshNormals(&surface, touched, work))
		return false;
	selection->faces = result;
	selection->vertices.clear();
	selection->edges.clear();
	return work.check();
}

bool beautifyFaces(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	if (selection->faces.size() < 2)
		return fail(error, Text::tr("Select at least two neighbouring faces to beautify."));
	auto &surface = mesh->surfaces[selection->surface];
	const int frame = edit.tool.referenceFrame;
	const double maxAngle = edit.tool.maxAngle * std::numbers::pi / 180.0;
	ModelGeometricTopology topology;
	if (!buildModelGeometricTopology(surface, &topology, error))
		return false;
	auto directed = directedEdges(surface);
	auto edgeUses = edgeUseCounts(surface);
	int flips = 0;
	QSet<int> touched;
	for (int pass = 0; pass < 64; ++pass)
	{
		QSet<ModelEdge> candidates;
		for (int face : std::as_const(selection->faces))
		{
			const auto &t = surface.triangles[face];
			for (auto edge : {modelEdge(t.a, t.b), modelEdge(t.b, t.c), modelEdge(t.c, t.a)})
				candidates.insert(edge);
		}
		QSet<int> changed;
		for (auto edge : sortedEdges(candidates))
		{
			if (!work.step())
				return false;
			if (surface.uvSeams.contains(edge))
				continue;
			if (!surface.topologyVertices.isEmpty() && !surface.sharpEdges.isEmpty() &&
				surface.sharpEdges.contains(modelEdge(surface.topologyVertices[edge.first], surface.topologyVertices[edge.second])))
				continue;
			EdgeQuad quad;
			if (!edgeQuad(surface, directed, edgeUses, edge, &quad) && !edgeQuad(surface, directed, edgeUses, {edge.second, edge.first}, &quad))
				continue;
			if (!selection->faces.contains(quad.first) || !selection->faces.contains(quad.second) || changed.contains(quad.first) ||
				changed.contains(quad.second))
				continue;
			if (topology.group(quad.c) == topology.group(quad.d) || directed.contains({quad.c, quad.d}) || directed.contains({quad.d, quad.c}) ||
				topology.edgeFaces.contains(topology.geometricEdge(quad.c, quad.d)))
				continue;
			const P3 x = position(surface, frame, quad.x), y = position(surface, frame, quad.y), c = position(surface, frame, quad.c),
					 d = position(surface, frame, quad.d);
			const P3 n1 = cross(y - x, c - x), n2 = cross(x - y, d - y);
			if (length(n1) <= 0 || length(n2) <= 0 ||
				std::acos(std::clamp(dot(unit(n1), unit(n2)), -1.0, 1.0)) > maxAngle + 1e-12 || !strictlyConvex({x, d, y, c}))
				continue;
			const double before = std::min(minimumAngle(x, y, c), minimumAngle(y, x, d));
			const double after = std::min(minimumAngle(x, d, c), minimumAngle(d, y, c));
			if (after <= before + 1e-9)
				continue;
			const ModelTriangle first{quad.x, quad.d, quad.c}, second{quad.d, quad.y, quad.c};
			if (collapsedInAnyFrame(surface, first) || collapsedInAnyFrame(surface, second))
				continue;
			const auto oldFirst = surface.triangles[quad.first], oldSecond = surface.triangles[quad.second];
			setFace(&surface, &directed, &edgeUses, quad.first, first);
			setFace(&surface, &directed, &edgeUses, quad.second, second);
			const auto updateEdgeFaces = [&](int face, const ModelTriangle &beforeFace, const ModelTriangle &afterFace)
			{
				for (const auto e : {topology.geometricEdge(beforeFace.a, beforeFace.b), topology.geometricEdge(beforeFace.b, beforeFace.c),
									 topology.geometricEdge(beforeFace.c, beforeFace.a)})
				{
					auto it = topology.edgeFaces.find(e);
					if (it != topology.edgeFaces.end())
					{
						it.value().removeAll(face);
						if (it.value().isEmpty())
							topology.edgeFaces.erase(it);
					}
				}
				for (const auto e : {topology.geometricEdge(afterFace.a, afterFace.b), topology.geometricEdge(afterFace.b, afterFace.c),
									 topology.geometricEdge(afterFace.c, afterFace.a)})
					topology.edgeFaces[e].append(face);
			};
			updateEdgeFaces(quad.first, oldFirst, first);
			updateEdgeFaces(quad.second, oldSecond, second);
			changed << quad.first << quad.second;
			touched << quad.x << quad.y << quad.c << quad.d;
			++flips;
		}
		if (changed.isEmpty())
			break;
	}
	if (flips == 0)
		return fail(error, Text::tr("The selected faces are already as even as their shape allows."));
	if (!refreshNormals(&surface, touched, work))
		return false;
	return work.check();
}

bool makeFace(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	auto &surface = mesh->surfaces[selection->surface];
	if (!selection->faces.isEmpty())
		return fail(error, Text::tr("Make Face uses selected vertices or edges, not faces."));
	auto vertices = selection->vertices;
	for (auto edge : std::as_const(selection->edges))
		vertices << edge.first << edge.second;
	if (vertices.size() != 3 && vertices.size() != 4)
		return fail(error, Text::tr("Select three or four vertices (or two edges) to make a face. Use Fill Boundary Loops for larger holes."));
	if (!reserveCapacity(*mesh, selection->surface, 0, 2, error))
		return false;
	const int frame = edit.tool.referenceFrame;
	auto corners = sortedValues(vertices);
	const auto at = [&](int v) { return position(surface, frame, v); };
	if (corners.size() == 4)
	{
		// The cyclic order with the largest enclosed area does not cross itself.
		const std::array<std::array<int, 4>, 3> orders{{{0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 1, 3}}};
		double best = -1;
		QVector<int> chosen;
		for (const auto &order : orders)
		{
			P3 newell{0, 0, 0};
			for (int i = 0; i < 4; ++i)
				newell = newell + cross(at(corners[order[i]]), at(corners[order[(i + 1) % 4]]));
			if (length(newell) > best + 1e-12)
			{
				best = length(newell);
				chosen = {corners[order[0]], corners[order[1]], corners[order[2]], corners[order[3]]};
			}
		}
		corners = chosen;
	}
	QVector<ModelTriangle> faces;
	if (corners.size() == 3)
	{
		faces.append({corners[0], corners[1], corners[2]});
	}
	else
	{
		// Split along the shorter diagonal.
		if (length(at(corners[2]) - at(corners[0])) <= length(at(corners[3]) - at(corners[1])))
			faces << ModelTriangle{corners[0], corners[1], corners[2]} << ModelTriangle{corners[0], corners[2], corners[3]};
		else
			faces << ModelTriangle{corners[0], corners[1], corners[3]} << ModelTriangle{corners[1], corners[2], corners[3]};
	}
	const auto directed = directedEdges(surface);
	const auto conflicts = [&](const QVector<ModelTriangle> &candidate)
	{
		int count = 0;
		for (const auto &t : candidate)
		{
			for (const auto &edge : {qMakePair(t.a, t.b), qMakePair(t.b, t.c), qMakePair(t.c, t.a)})
				count += directed.contains(edge);
		}
		return count;
	};
	auto reversed = faces;
	for (auto &t : reversed)
		std::swap(t.b, t.c);
	const int forward = conflicts(faces), backward = conflicts(reversed);
	bool adjacent = false;
	for (const auto &t : faces)
	{
		for (const auto &edge : {qMakePair(t.a, t.b), qMakePair(t.b, t.c), qMakePair(t.c, t.a)})
			adjacent |= directed.contains(edge) || directed.contains({edge.second, edge.first});
	}
	if (forward > 0 && backward > 0)
		return fail(error, Text::tr("The new face would share an edge with two faces. Check the selection for existing faces."));
	if (forward > 0)
	{
		faces = reversed;
	}
	else if (backward == 0 && !adjacent)
	{
		// No neighbour fixes the winding: face the selected vertices' normals.
		P3 normals{0, 0, 0}, face{0, 0, 0};
		for (int v : std::as_const(corners))
			normals = normals + unit(point(surface.frames[frame].normals[v]));
		for (const auto &t : std::as_const(faces))
			face = face + faceCross(surface, frame, t);
		if (dot(normals, face) < 0)
			faces = reversed;
	}
	std::map<std::array<int, 3>, int> existing;
	for (const auto &t : std::as_const(surface.triangles))
	{
		std::array<int, 3> key{t.a, t.b, t.c};
		std::sort(key.begin(), key.end());
		existing.emplace(key, 0);
	}
	QSet<int> created;
	for (const auto &t : std::as_const(faces))
	{
		std::array<int, 3> key{t.a, t.b, t.c};
		std::sort(key.begin(), key.end());
		if (existing.count(key))
			return fail(error, Text::tr("A face already uses these vertices."));
		if (collapsedInAnyFrame(surface, t))
			return fail(error, Text::tr("The selected vertices are collinear in an animation pose; the face would collapse."));
		created.insert(surface.triangles.size());
		surface.triangles.append(t);
	}
	if (!refreshNormals(&surface, vertices, work))
		return false;
	selection->vertices.clear();
	selection->edges.clear();
	selection->faces = created;
	return work.check();
}

bool mergeVertices(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	auto &surface = mesh->surfaces[selection->surface];
	ModelGeometricTopology topology;
	if (!buildModelGeometricTopology(surface, &topology, error))
		return false;
	const auto selected = expandToCopies(topology, selectedVertexSet(surface, *selection));
	QSet<int> selectedGroups;
	for (int v : selected)
		selectedGroups.insert(topology.group(v));
	if (selectedGroups.size() < 2)
		return fail(error, Text::tr("Select at least two separate vertices to merge."));
	const auto mode = edit.tool.merge;
	const int frame = edit.tool.referenceFrame;
	// Union-find helpers.
	QHash<int, int> parent;
	std::function<int(int)> find = [&](int v)
	{
		int root = v;
		while (parent.value(root, root) != root)
			root = parent.value(root, root);
		while (v != root)
		{
			const int next = parent.value(v, v);
			parent.insert(v, root);
			v = next;
		}
		return root;
	};
	const auto unite = [&](int a, int b)
	{
		a = find(a);
		b = find(b);
		if (a != b)
			parent.insert(std::max(a, b), std::min(a, b));
	};
	// Merge groups: one group, or connected groups for Collapse.
	QHash<int, int> mergeGroup;
	if (mode == ModelMergeMode::Collapse)
	{
		parent.clear();
		for (int v : selected)
			unite(v, topology.group(v));
		for (const auto &t : std::as_const(surface.triangles))
		{
			for (const auto &edge : {qMakePair(t.a, t.b), qMakePair(t.b, t.c), qMakePair(t.c, t.a)})
			{
				if (selected.contains(edge.first) && selected.contains(edge.second))
					unite(edge.first, edge.second);
			}
		}
		for (int v : selected)
			mergeGroup.insert(v, find(v));
		parent.clear();
	}
	else
	{
		const int root = *std::min_element(selected.cbegin(), selected.cend());
		for (int v : selected)
			mergeGroup.insert(v, root);
	}
	QHash<int, QVector<int>> members;
	for (int v : sortedValues(selected))
		members[mergeGroup.value(v)].append(v);
	// Move every member to its group's target in each pose.
	int merged = 0;
	for (auto it = members.cbegin(); it != members.cend(); ++it)
	{
		QSet<int> groups;
		for (int v : it.value())
			groups.insert(topology.group(v));
		if (groups.size() < 2)
			continue;
		++merged;
		if (!surface.topologyVertices.isEmpty())
		{
			const int identity = surface.topologyVertices[it.value().first()];
			for (int v : it.value()) surface.topologyVertices[v] = identity;
		}
		const auto centreIn = [&](int f)
		{
			P3 sum{0, 0, 0};
			for (int group : groups)
				sum = sum + position(surface, f, group);
			return sum * (1.0 / groups.size());
		};
		const P3 reference = centreIn(frame);
		for (int f = 0; f < surface.frames.size(); ++f)
		{
			if (!work.step())
				return false;
			P3 target = centreIn(f);
			if (mode == ModelMergeMode::Point)
				target = arrayPoint(edit.tool.point) + (target - reference);
			for (int v : it.value())
				surface.frames[f].positions[v] = vec(target);
		}
		// Skinned members share one equal blend of the positions they merged
		// (each position's copies split its part), so the merged vertices keep
		// one weight set and follow the skeleton where the tool put them.
		QHash<int, int> copiesAt;
		for (int v : it.value())
			++copiesAt[topology.group(v)];
		QVector<QPair<int, double>> parts;
		for (int v : it.value())
			parts.append({v, 1.0 / (double(groups.size()) * copiesAt.value(topology.group(v)))});
		mergeModelVertexOrigins(&surface, parts, it.value());
	}
	if (merged == 0)
		return fail(error, Text::tr("The selected vertices already coincide. Select vertices at different positions to merge."));
	// Members connected by an indexed edge share one UV and become one index;
	// seam copies that are not connected stay separate, keeping their UVs.
	parent.clear();
	for (const auto &t : std::as_const(surface.triangles))
	{
		for (const auto &edge : {qMakePair(t.a, t.b), qMakePair(t.b, t.c), qMakePair(t.c, t.a)})
		{
			if (selected.contains(edge.first) && selected.contains(edge.second) &&
				mergeGroup.value(edge.first) == mergeGroup.value(edge.second))
				unite(edge.first, edge.second);
		}
	}
	QHash<int, int> mapping;
	QHash<int, QVector<int>> uvComponents;
	for (int v : sortedValues(selected))
		uvComponents[find(v)].append(v);
	QSet<int> representatives;
	for (auto it = uvComponents.cbegin(); it != uvComponents.cend(); ++it)
	{
		const int representative = it.value().first();
		representatives.insert(representative);
		double u = 0, v = 0;
		for (int member : it.value())
		{
			mapping.insert(member, representative);
			u += surface.texCoords[member].u;
			v += surface.texCoords[member].v;
		}
		surface.texCoords[representative] = {float(u / it.value().size()), float(v / it.value().size())};
	}
	QVector<ModelTriangle> triangles;
	triangles.reserve(surface.triangles.size());
	for (const auto &t : std::as_const(surface.triangles))
	{
		if (!work.step())
			return false;
		const ModelTriangle mapped{mapping.value(t.a, t.a), mapping.value(t.b, t.b), mapping.value(t.c, t.c)};
		// Two corners in one merge group now coincide; the face collapses.
		const auto groupOf = [&](int v) { return selected.contains(v) ? mergeGroup.value(v) : -1 - v; };
		if (groupOf(t.a) == groupOf(t.b) || groupOf(t.b) == groupOf(t.c) || groupOf(t.c) == groupOf(t.a))
			continue;
		triangles.append(mapped);
	}
	surface.triangles = std::move(triangles);
	removeDuplicateFaces(&surface, representatives);
	if (surface.triangles.isEmpty())
		return fail(error, Text::tr("Merging would remove every face of the surface."));
	QSet<ModelEdge> seams;
	for (auto seam : std::as_const(surface.uvSeams))
	{
		const int a = mapping.value(seam.first, seam.first), b = mapping.value(seam.second, seam.second);
		if (a != b)
			seams.insert(modelEdge(a, b));
	}
	surface.uvSeams = std::move(seams);
	pruneSeams(&surface);
	selection->faces.clear();
	selection->edges.clear();
	selection->vertices = representatives;
	if (!compactUnused(&surface, selected, selection, work))
		return false;
	QSet<int> around = selection->vertices;
	for (const auto &t : std::as_const(surface.triangles))
	{
		if (selection->vertices.contains(t.a) || selection->vertices.contains(t.b) || selection->vertices.contains(t.c))
			around << t.a << t.b << t.c;
	}
	return refreshNormals(&surface, around, work);
}

bool dissolveVertices(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	auto &surface = mesh->surfaces[selection->surface];
	ModelGeometricTopology topology;
	if (!buildModelGeometricTopology(surface, &topology, error))
		return false;
	const auto targets = expandToCopies(topology, selection->vertices.isEmpty() ? selectedVertexSet(surface, *selection) : selection->vertices);
	if (targets.isEmpty())
		return fail(error, Text::tr("Select at least one vertex to dissolve."));
	const int frame = edit.tool.referenceFrame;
	QVector<bool> removed(surface.triangles.size(), false);
	QVector<ModelTriangle> added;
	std::map<std::array<int, 3>, int> existing;
	const auto key = [](const ModelTriangle &t)
	{
		std::array<int, 3> k{t.a, t.b, t.c};
		std::sort(k.begin(), k.end());
		return k;
	};
	for (const auto &t : std::as_const(surface.triangles))
		existing[key(t)]++;
	// Faces at each target, in ascending order. Added faces are never erased,
	// only marked dead, so their indices stay valid in the table.
	QHash<int, QVector<int>> targetFaces, targetAdded;
	QVector<bool> addedAlive;
	const auto indexCorners = [&](QHash<int, QVector<int>> *table, int index, const ModelTriangle &t)
	{
		for (int v : {t.a, t.b, t.c})
		{
			if (!targets.contains(v))
				continue;
			auto &list = (*table)[v];
			if (list.isEmpty() || list.last() != index)
				list.append(index);
		}
	};
	for (int face = 0; face < surface.triangles.size(); ++face)
		indexCorners(&targetFaces, face, surface.triangles[face]);
	for (int vertex : sortedValues(targets))
	{
		if (!work.step())
			return false;
		QVector<int> fan;
		for (int face : targetFaces.value(vertex))
		{
			if (!removed[face])
				fan.append(face);
		}
		QVector<int> addedFan;
		for (int i : targetAdded.value(vertex))
		{
			if (addedAlive[i])
				addedFan.append(i);
		}
		if (fan.isEmpty() && addedFan.isEmpty())
			continue;
		QHash<int, int> next;
		QSet<int> hasPrevious;
		P3 normal{0, 0, 0};
		const auto visit = [&](const ModelTriangle &t)
		{
			const int x = t.a == vertex ? t.b : t.b == vertex ? t.c : t.a;
			const int y = t.a == vertex ? t.c : t.b == vertex ? t.a : t.b;
			if (next.contains(x) || hasPrevious.contains(y))
				return false;
			next.insert(x, y);
			hasPrevious.insert(y);
			normal = normal + faceCross(surface, frame, t);
			return true;
		};
		for (int face : std::as_const(fan))
		{
			if (!visit(surface.triangles[face]))
				return fail(error, Text::tr("Vertex %1 is not manifold and cannot be dissolved.").arg(vertex));
		}
		for (int index : std::as_const(addedFan))
		{
			if (!visit(added[index]))
				return fail(error, Text::tr("Vertex %1 is not manifold and cannot be dissolved.").arg(vertex));
		}
		int start = -1;
		for (auto it = next.cbegin(); it != next.cend(); ++it)
		{
			if (!hasPrevious.contains(it.key()) && (start < 0 || it.key() < start))
				start = it.key();
		}
		const bool closed = start < 0;
		if (closed)
		{
			auto keys = next.keys();
			start = *std::min_element(keys.cbegin(), keys.cend());
		}
		QVector<int> polygon{start};
		int current = start;
		while (next.contains(current))
		{
			current = next.value(current);
			if (current == start)
				break;
			polygon.append(current);
			if (polygon.size() > next.size() + 1)
				break;
		}
		if ((closed && polygon.size() != next.size()) || (!closed && polygon.size() != next.size() + 1))
			return fail(error, Text::tr("Vertex %1 has more than one fan of faces and cannot be dissolved.").arg(vertex));
		QVector<ModelTriangle> fill;
		if (polygon.size() >= 3 && !triangulatePolygon(surface, frame, polygon, normal, &fill))
			return fail(error, Text::tr("Vertex %1 cannot be dissolved without folding its neighbouring faces.").arg(vertex));
		for (const auto &t : std::as_const(fill))
		{
			if (existing.count(key(t)) && existing[key(t)] > 0)
				return fail(error, Text::tr("Dissolving vertex %1 would duplicate an existing face.").arg(vertex));
			if (collapsedInAnyFrame(surface, t))
				return fail(error, Text::tr("Dissolving vertex %1 would collapse a face in an animation pose.").arg(vertex));
		}
		for (int face : std::as_const(fan))
		{
			removed[face] = true;
			existing[key(surface.triangles[face])]--;
		}
		for (int index : std::as_const(addedFan))
		{
			existing[key(added[index])]--;
			addedAlive[index] = false;
		}
		for (const auto &t : std::as_const(fill))
		{
			indexCorners(&targetAdded, int(added.size()), t);
			added.append(t);
			addedAlive.append(true);
			existing[key(t)]++;
		}
	}
	QVector<ModelTriangle> triangles;
	for (int face = 0; face < surface.triangles.size(); ++face)
	{
		if (!removed[face])
			triangles.append(surface.triangles[face]);
	}
	const int firstAdded = int(triangles.size());
	for (int i = 0; i < added.size(); ++i)
	{
		if (addedAlive[i])
			triangles.append(added[i]);
	}
	if (triangles.isEmpty())
		return fail(error, Text::tr("Dissolving would remove every face of the surface."));
	surface.triangles = std::move(triangles);
	pruneSeams(&surface);
	selection->vertices.clear();
	selection->edges.clear();
	selection->faces.clear();
	for (int face = firstAdded; face < surface.triangles.size(); ++face)
		selection->faces.insert(face);
	if (!compactUnused(&surface, targets, selection, work))
		return false;
	// Compaction renumbers vertices; refresh around the new faces.
	QSet<int> remaining;
	for (int face : std::as_const(selection->faces))
	{
		const auto &t = surface.triangles[face];
		remaining << t.a << t.b << t.c;
	}
	return refreshNormals(&surface, remaining, work);
}

bool dissolveFaces(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	auto &surface = mesh->surfaces[selection->surface];
	const auto faces = sortedValues(selection->faces);
	if (faces.isEmpty())
		return fail(error, Text::tr("Select the faces to dissolve into one polygon."));
	const int frame = edit.tool.referenceFrame;
	QHash<ModelEdge, QVector<int>> uses;
	QHash<int, QVector<int>> vertexFaces;
	for (int face = 0; face < surface.triangles.size(); ++face)
	{
		const auto &t = surface.triangles[face];
		for (auto edge : {modelEdge(t.a, t.b), modelEdge(t.b, t.c), modelEdge(t.c, t.a)})
			uses[edge].append(face);
		for (int v : {t.a, t.b, t.c})
		{
			auto &list = vertexFaces[v];
			if (list.isEmpty() || list.last() != face)
				list.append(face);
		}
	}
	// Regions connect through indexed edges, so each keeps one UV island.
	QHash<int, int> region;
	int regions = 0;
	for (int seed : faces)
	{
		if (region.contains(seed))
			continue;
		QVector<int> stack{seed};
		region.insert(seed, regions);
		while (!stack.isEmpty())
		{
			const int face = stack.takeLast();
			const auto &t = surface.triangles[face];
			for (auto edge : {modelEdge(t.a, t.b), modelEdge(t.b, t.c), modelEdge(t.c, t.a)})
			{
				for (int other : uses.value(edge))
				{
					if (selection->faces.contains(other) && !region.contains(other))
					{
						region.insert(other, regions);
						stack.append(other);
					}
				}
			}
		}
		++regions;
	}
	QVector<bool> removed(surface.triangles.size(), false);
	QVector<ModelTriangle> added;
	QSet<int> interior, border;
	for (int r = 0; r < regions; ++r)
	{
		if (!work.step())
			return false;
		QVector<int> members;
		for (int face : faces)
		{
			if (region.value(face) == r)
				members.append(face);
		}
		QHash<int, int> next;
		QSet<int> regionVertices;
		P3 normal{0, 0, 0};
		for (int face : std::as_const(members))
		{
			const auto &t = surface.triangles[face];
			normal = normal + faceCross(surface, frame, t);
			regionVertices << t.a << t.b << t.c;
			for (const auto &edge : {qMakePair(t.a, t.b), qMakePair(t.b, t.c), qMakePair(t.c, t.a)})
			{
				const auto edgeUses = uses.value(modelEdge(edge.first, edge.second));
				if (edgeUses.size() > 2)
					return fail(error, Text::tr("Dissolve Faces needs manifold regions; edge %1–%2 has more than two faces.")
										   .arg(edge.first)
										   .arg(edge.second));
				int inRegion = 0;
				for (int other : edgeUses)
					inRegion += region.value(other, -1) == r;
				if (inRegion == 1)
				{
					if (next.contains(edge.first))
						return fail(error, Text::tr("Dissolve Faces needs regions without pinched corners."));
					next.insert(edge.first, edge.second);
				}
			}
		}
		if (next.isEmpty())
			return fail(error, Text::tr("A selected region is closed; dissolving needs an open border."));
		auto keys = next.keys();
		const int start = *std::min_element(keys.cbegin(), keys.cend());
		QVector<int> polygon{start};
		int current = next.value(start);
		while (current != start && polygon.size() <= next.size())
		{
			polygon.append(current);
			current = next.value(current, start);
		}
		if (polygon.size() != next.size())
			return fail(error, Text::tr("Dissolve Faces needs each selected region to have one border without holes."));
		QSet<int> borderSet(polygon.cbegin(), polygon.cend());
		for (int v : std::as_const(regionVertices))
		{
			if (borderSet.contains(v))
				continue;
			for (int face : vertexFaces.value(v))
			{
				if (region.value(face, -1) != r)
					return fail(error, Text::tr("Vertex %1 inside the region is shared with other faces.").arg(v));
			}
			interior.insert(v);
		}
		QVector<ModelTriangle> fill;
		if (!triangulatePolygon(surface, frame, polygon, normal, &fill))
			return fail(error, Text::tr("The region's border folds over itself in the reference pose and cannot become one polygon."));
		for (const auto &t : std::as_const(fill))
		{
			if (collapsedInAnyFrame(surface, t))
				return fail(error, Text::tr("A dissolved face would collapse in an animation pose."));
		}
		for (int face : std::as_const(members))
			removed[face] = true;
		added += fill;
		border += borderSet;
	}
	QVector<ModelTriangle> triangles;
	for (int face = 0; face < surface.triangles.size(); ++face)
	{
		if (!removed[face])
			triangles.append(surface.triangles[face]);
	}
	const int firstAdded = triangles.size();
	triangles += added;
	surface.triangles = std::move(triangles);
	pruneSeams(&surface);
	selection->vertices.clear();
	selection->edges.clear();
	selection->faces.clear();
	for (int face = firstAdded; face < surface.triangles.size(); ++face)
		selection->faces.insert(face);
	if (!compactUnused(&surface, interior, selection, work))
		return false;
	QSet<int> refresh;
	for (int face : std::as_const(selection->faces))
	{
		const auto &t = surface.triangles[face];
		refresh << t.a << t.b << t.c;
	}
	return refreshNormals(&surface, refresh, work);
}

bool extrudeEdges(ModelMesh *mesh, const ModelEdit &edit, ModelSelection *selection, QString *error, ModelWorkProgress &work)
{
	if (selection->edges.isEmpty() || !selection->faces.isEmpty())
		return fail(error, Text::tr("Select open boundary edges to extrude."));
	ModelTransformBasis axes;
	if (!resolveModelTransformAxes(*mesh, edit, &axes, error))
		return false;
	const auto offset = point(modelBasisToWorld(edit.translation, axes));
	if (length(offset) < 1e-6)
		return fail(error, Text::tr("Extrusion requires a nonzero offset."));
	auto &surface = mesh->surfaces[selection->surface];
	ModelGeometricTopology topology;
	if (!buildModelGeometricTopology(surface, &topology, error))
		return false;
	const auto directed = directedEdges(surface);
	QVector<QPair<int, int>> borders;
	QSet<int> endpoints;
	for (auto edge : sortedEdges(selection->edges))
	{
		const bool forward = directed.contains({edge.first, edge.second}), backward = directed.contains({edge.second, edge.first});
		if (forward == backward || !topology.boundary(topology.geometricEdge(edge.first, edge.second)))
			return fail(error, Text::tr("Edge %1–%2 is not an open boundary. Extrude Edges works on borders; use Extrude Faces for closed surfaces.")
								   .arg(edge.first)
								   .arg(edge.second));
		borders.append(forward ? qMakePair(edge.first, edge.second) : qMakePair(edge.second, edge.first));
		endpoints << edge.first << edge.second;
	}
	if (!reserveCapacity(*mesh, selection->surface, endpoints.size(), qint64(borders.size()) * 2, error))
		return false;
	QHash<int, int> copies;
	QHash<int, int> copiedIdentities;
	for (int v : sortedValues(endpoints))
	{
		const int copy = appendCopy(&surface, v);
		detachModelVertexIdentity(&surface, copy, &copiedIdentities);
		for (auto &frame : surface.frames)
			frame.positions[copy] = vec(point(frame.positions[copy]) + offset);
		copies.insert(v, copy);
	}
	QSet<ModelEdge> result;
	QSet<int> touched = endpoints;
	for (const auto &[x, y] : std::as_const(borders))
	{
		if (!work.step())
			return false;
		const int xc = copies.value(x), yc = copies.value(y);
		surface.triangles.append({y, x, xc});
		surface.triangles.append({y, xc, yc});
		result.insert(modelEdge(xc, yc));
		touched << xc << yc;
	}
	if (!refreshNormals(&surface, touched, work))
		return false;
	selection->edges = result;
	selection->vertices.clear();
	return work.check();
}
} // namespace model_tools

double modelFalloffWeight(ModelFalloff falloff, double distance)
{
	if (!std::isfinite(distance) || distance >= 1)
		return 0;
	const double f = 1 - std::max(0.0, distance);
	switch (falloff)
	{
	case ModelFalloff::Smooth:
		return 3 * f * f - 2 * f * f * f;
	case ModelFalloff::Sphere:
		return std::sqrt(std::max(0.0, 2 * f - f * f));
	case ModelFalloff::Root:
		return std::sqrt(f);
	case ModelFalloff::InverseSquare:
		return f * (2 - f);
	case ModelFalloff::Sharp:
		return f * f;
	case ModelFalloff::Linear:
		return f;
	case ModelFalloff::Constant:
		return 1;
	}
	return f;
}

QString modelPrimitiveName(ModelPrimitive primitive)
{
	switch (primitive)
	{
	case ModelPrimitive::Plane:
		return model_tools::Text::tr("Plane");
	case ModelPrimitive::Cube:
		return model_tools::Text::tr("Cube");
	case ModelPrimitive::Circle:
		return model_tools::Text::tr("Circle");
	case ModelPrimitive::Grid:
		return model_tools::Text::tr("Grid");
	case ModelPrimitive::Cylinder:
		return model_tools::Text::tr("Cylinder");
	case ModelPrimitive::Cone:
		return model_tools::Text::tr("Cone");
	case ModelPrimitive::UvSphere:
		return model_tools::Text::tr("UV Sphere");
	case ModelPrimitive::IcoSphere:
		return model_tools::Text::tr("Ico Sphere");
	case ModelPrimitive::Torus:
		return model_tools::Text::tr("Torus");
	}
	return {};
}

bool isModelMeshToolEdit(ModelEditKind kind)
{
	switch (kind)
	{
	case ModelEditKind::RotateEdges:
	case ModelEditKind::MergeVertices:
	case ModelEditKind::DissolveVertices:
	case ModelEditKind::DissolveFaces:
	case ModelEditKind::PokeFaces:
	case ModelEditKind::BeautifyFaces:
	case ModelEditKind::MakeFace:
	case ModelEditKind::ExtrudeEdges:
	case ModelEditKind::InsetFaces:
	case ModelEditKind::ShrinkFatten:
	case ModelEditKind::SmoothVertices:
	case ModelEditKind::WeightedTransform:
	case ModelEditKind::ShadeFlat:
	case ModelEditKind::ShadeSmooth:
	case ModelEditKind::ShadeAutoSmooth:
	case ModelEditKind::Bisect:
	case ModelEditKind::Symmetrize:
	case ModelEditKind::LoopCut:
	case ModelEditKind::SlideEdges:
	case ModelEditKind::AddPrimitive:
	case ModelEditKind::Decimate:
	case ModelEditKind::BevelVertices:
	case ModelEditKind::BevelEdges:
	case ModelEditKind::Knife:
	case ModelEditKind::Spin:
	case ModelEditKind::Solidify:
	case ModelEditKind::Rip:
	case ModelEditKind::ProjectUvMapping:
	case ModelEditKind::AlignVertices:
	case ModelEditKind::ConnectVertices:
	case ModelEditKind::ConnectEdges:
	case ModelEditKind::DeleteGeometry:
	case ModelEditKind::DissolveEdges:
	case ModelEditKind::LimitedDissolve:
	case ModelEditKind::RecalculateOutside:
	case ModelEditKind::MarkSharp:
	case ModelEditKind::ClearSharp:
	case ModelEditKind::SetVertexPositions:
	case ModelEditKind::Array:
	case ModelEditKind::ExtrudeFaces:
	case ModelEditKind::MirrorFaces:
	case ModelEditKind::AddFace:
	case ModelEditKind::IntersectCut:
		return true;
	default:
		return false;
	}
}

bool isModelMeshShapeEdit(ModelEditKind kind)
{
	return kind == ModelEditKind::ShrinkFatten || kind == ModelEditKind::SmoothVertices || kind == ModelEditKind::WeightedTransform || kind == ModelEditKind::SlideEdges ||
		kind == ModelEditKind::AlignVertices || kind == ModelEditKind::SetVertexPositions;
}

namespace
{
bool applyModelMeshToolEditUnguarded(ModelMesh *candidate, const ModelEdit &edit, ModelSelection *selection, QString *error,
									 const ModelWorkControl &control, ModelEditReport *report);
}

bool applyModelMeshToolEdit(ModelMesh *candidate, const ModelEdit &edit, ModelSelection *selection, QString *error,
							const ModelWorkControl &control, ModelEditReport *report)
{
	using namespace model_tools;
	// Tools that only check local collapse report, or with
	// refuseIntersections refuse, faces that newly cross other faces.
	const bool guarded = isModelIntersectionGuardedEdit(edit.kind) && (report || edit.tool.topology.refuseIntersections) && candidate && selection &&
						 selection->surface >= 0 && selection->surface < candidate->surfaces.size();
	if (!guarded)
		return applyModelMeshToolEditUnguarded(candidate, edit, selection, error, control, report);
	const ModelMesh before = *candidate;
	const int surface = selection->surface;
	if (!applyModelMeshToolEditUnguarded(candidate, edit, selection, error, control, report))
		return false;
	QVector<QPair<int, int>> introduced;
	QVector<std::array<int, 3>> crossings;
	bool limited = false;
	if (!introducedModelIntersections(before, *candidate, surface, &introduced, &crossings, &limited, error, control))
		return false;
	if (edit.tool.topology.refuseIntersections && !introduced.isEmpty())
	{
		const int count = introduced.size() + crossings.size();
		return fail(error, Text::tr("The edit would make %n pair(s) of faces cross each other, starting with faces %1 and %2. Turn off Refuse New "
									"Intersections to keep it anyway.",
									nullptr, count)
							   .arg(introduced.first().first)
							   .arg(introduced.first().second));
	}
	if (edit.tool.topology.refuseIntersections && !crossings.isEmpty())
	{
		const int count = crossings.size();
		return fail(error, Text::tr("The edit would make %n face(s) cross another surface, starting with face %1 and face %2 of surface %3. Turn off "
									"Refuse New Intersections to keep it anyway.",
									nullptr, count)
							   .arg(crossings.first()[0])
							   .arg(crossings.first()[2])
							   .arg(crossings.first()[1]));
	}
	if (report)
	{
		report->introducedIntersections = introduced;
		report->introducedCrossings = crossings;
		report->intersectionCheckLimited = limited;
	}
	return true;
}

namespace
{
bool applyModelMeshToolEditUnguarded(ModelMesh *candidate, const ModelEdit &edit, ModelSelection *selection, QString *error,
									 const ModelWorkControl &control, ModelEditReport *report)
{
	using namespace model_tools;
	if (error)
		error->clear();
	ModelWorkProgress work(control, ModelWorkPhase::Editing, error);
	if (!work.check())
		return false;
	if (!candidate || !selection || selection->surface < 0 || selection->surface >= candidate->surfaces.size())
		return fail(error, Text::tr("Select a valid surface."));
	const auto &options = edit.tool;
	if (edit.kind != ModelEditKind::Rip && (options.ripFace != -1 || options.ripFill || options.ripOpposite))
		return fail(error, Text::tr("Rip settings apply only to the rip tool."));
	if (edit.kind != ModelEditKind::Spin && (options.spinAngle != 90 || options.spinSteps != 8 || options.spinDuplicate || !options.spinClose ||
											 options.spinAxialOffset != 0))
		return fail(error, Text::tr("Spin settings apply only to the spin tool."));
	{
		const ModelMeshToolOptions defaults;
		if (edit.kind != ModelEditKind::Array &&
			(options.arrayCount != defaults.arrayCount || options.arrayOffset != defaults.arrayOffset || options.arrayRelative != defaults.arrayRelative ||
			 options.arrayRotation != defaults.arrayRotation || options.arrayScale != defaults.arrayScale || options.arrayMerge != defaults.arrayMerge))
			return fail(error, Text::tr("Array settings apply only to the array tool."));
		if (edit.kind != ModelEditKind::ExtrudeFaces && (options.extrudeMode != defaults.extrudeMode || options.extrudeTileSize != defaults.extrudeTileSize))
			return fail(error, Text::tr("Extrusion settings apply only to Extrude Faces."));
	}
	if (edit.kind != ModelEditKind::Knife && !(options.knife == ModelKnifeOptions{}))
		return fail(error, Text::tr("Knife settings apply only to the knife tool."));
	if (edit.kind != ModelEditKind::SlideEdges && options.slideByDistance)
		return fail(error, Text::tr("Slide distance mode applies only to edge sliding."));
	if (edit.kind != ModelEditKind::Symmetrize && edit.kind != ModelEditKind::MirrorFaces && (!options.mirrorJoints.isEmpty() || options.keepJointNames))
		return fail(error, Text::tr("Joint mirror maps apply only to Symmetrize."));
	if (edit.kind != ModelEditKind::AlignVertices && !(options.align == ModelAlignOptions{}))
		return fail(error, Text::tr("Alignment settings apply only to Align Vertices."));
	{
		// Each topology tool setting belongs to one tool (core/model_topology_tools.h).
		const auto &topology = options.topology;
		const ModelTopologyToolOptions neutral;
		const auto only = [&](bool set, std::initializer_list<ModelEditKind> kinds)
		{ return !set || std::find(kinds.begin(), kinds.end(), edit.kind) != kinds.end(); };
		if (!only(topology.deleteMode != neutral.deleteMode, {ModelEditKind::DeleteGeometry}) ||
			!only(topology.dissolveVertices != neutral.dissolveVertices, {ModelEditKind::DissolveEdges}) ||
			!only(topology.dissolveAngle != neutral.dissolveAngle, {ModelEditKind::LimitedDissolve}) ||
			!only(topology.inside, {ModelEditKind::RecalculateOutside}) ||
			!only(!topology.vertices.isEmpty(), {ModelEditKind::ConnectVertices, ModelEditKind::SetVertexPositions}) ||
			!only(!topology.positions.isEmpty(), {ModelEditKind::SetVertexPositions}) ||
			!only(topology.targetVertex != -1, {ModelEditKind::MergeVertices}) ||
			!only(topology.autoMergeDistance != 0, {ModelEditKind::WeightedTransform}) ||
			!only(topology.smoothingGroup, {ModelEditKind::MarkSharp}) ||
			(topology.targetVertex != -1) != (edit.kind == ModelEditKind::MergeVertices && options.merge == ModelMergeMode::Target))
			return fail(error, Text::tr("A tool setting was given to a tool that does not use it, or Merge at Target has no target vertex."));
		if (int(topology.deleteMode) < 0 || int(topology.deleteMode) > int(ModelDeleteMode::Faces) || !std::isfinite(topology.dissolveAngle) ||
			topology.dissolveAngle < 0 || topology.dissolveAngle > 180 || !std::isfinite(topology.autoMergeDistance) || topology.autoMergeDistance < 0 ||
			topology.autoMergeDistance > 1000)
			return fail(error, Text::tr("A tool setting is outside its supported range."));
	}
	if (edit.kind != ModelEditKind::AddFace && options.facePointCount != 0)
		return fail(error, Text::tr("New face points apply only to Add Face."));
	if (edit.kind != ModelEditKind::IntersectCut && (options.intersectMode != ModelIntersectMode::Cut || options.intersectSurface != -1))
		return fail(error, Text::tr("Union, difference, intersection and the cutting surface apply only to Intersect."));
	if ((edit.kind != ModelEditKind::AddPrimitive && edit.kind != ModelEditKind::AddFace &&
		 (options.newGeometryBinding != ModelNewGeometryBinding::None || !options.bindJoint.isEmpty())) ||
		(edit.kind != ModelEditKind::AddPrimitive && !options.newSurface.isEmpty()))
		return fail(error, Text::tr("New geometry bindings and new surfaces apply only to Add Primitive."));
	if (int(options.newGeometryBinding) < 0 || int(options.newGeometryBinding) > int(ModelNewGeometryBinding::NearestBones) ||
		(options.newGeometryBinding == ModelNewGeometryBinding::Joint) == options.bindJoint.isEmpty())
		return fail(error, Text::tr("Binding new geometry to a joint needs exactly one joint name; other bindings take none."));
	if (options.newGeometryBinding != ModelNewGeometryBinding::None && candidate->skeleton.isEmpty())
		return fail(error, Text::tr("Binding new geometry needs a skeleton. This model has no joints."));
	if (options.newGeometryBinding == ModelNewGeometryBinding::Joint && modelJointIndex(candidate->skeleton, options.bindJoint, Qt::CaseSensitive) < 0)
		return fail(error, Text::tr("The skeleton has no joint named %1 to bind the new geometry to.").arg(options.bindJoint));
	if (edit.kind != ModelEditKind::BevelEdges && options.bevelClamp)
		return fail(error, Text::tr("Width clamping applies only to edge bevels."));
	if (options.bevelSegments < 1 || options.bevelSegments > 32 || !std::isfinite(options.bevelRoundness) ||
		options.bevelRoundness < 0 || options.bevelRoundness > 1 ||
		(edit.kind != ModelEditKind::BevelEdges && (options.bevelSegments != 1 || options.bevelRoundness != 1)))
		return fail(error, Text::tr("Edge bevel needs 1–32 segments and roundness from zero to one; these settings apply only to edge bevels."));
	if (options.referenceFrame < 0 || options.referenceFrame >= candidate->frames.size())
		return fail(error, Text::tr("Choose an existing reference pose."));
	if (!isModelMeshShapeEdit(edit.kind) && edit.kind != ModelEditKind::ShadeFlat && edit.kind != ModelEditKind::ShadeSmooth &&
		edit.kind != ModelEditKind::ShadeAutoSmooth && edit.frame >= 0)
		return fail(error, Text::tr("This tool changes topology in every animation pose. Use the All frames scope."));
	const auto finiteIn = [](double value, double low, double high) { return std::isfinite(value) && value >= low && value <= high; };
	for (const auto &values : {options.point, options.normal, options.size, options.uvAxisU, options.uvAxisV})
	{
		for (double value : values)
		{
			if (!finiteIn(value, -1000000, 1000000))
				return fail(error, Text::tr("Tool coordinates must be finite and within ±1,000,000 units."));
		}
	}
	if (!finiteIn(options.insetThickness, 0, 1000000) || !finiteIn(options.insetDepth, -1000000, 1000000) ||
		!finiteIn(options.offset, -1000000, 1000000) || !finiteIn(options.smoothFactor, 0, 1) || options.iterations < 1 ||
		options.iterations > 100 || options.cuts < 1 || options.cuts > 64 || !finiteIn(options.slide, -1, 1) || options.axis < 0 ||
		options.axis > 2 || !finiteIn(options.mergeThreshold, 0, 1000) || options.segments < 3 || options.segments > 256 ||
		options.rings < 1 || options.rings > 256 || !finiteIn(options.maxAngle, 0, 180) || !finiteIn(options.smoothAngle, 0, 180) ||
		!finiteIn(options.proportionalRadius, 0, 1000000) || options.mirrorAxes < 0 || options.mirrorAxes > 7 ||
		!finiteIn(options.ratio, 0, 1) || options.targetTriangles < 0 || !finiteIn(options.bevelWidth, 0, 1000000) ||
		!finiteIn(options.solidifyThickness, -1000000, 1000000) || !finiteIn(options.uvTileSize, 0.001, 1000000))
		return fail(error, Text::tr("A tool setting is outside its supported range."));
	// These tools write complete skin influences themselves; marking the
	// surface's edit provenance authored tells skin reconciliation to keep them.
	const int edited = selection->surface;
	const auto authored = [&](bool applied)
	{
		if (applied)
			markModelSurfaceOriginsAuthored(&candidate->surfaces[edited]);
		return applied;
	};
	switch (edit.kind)
	{
	case ModelEditKind::RotateEdges:
		return rotateEdges(candidate, edit, selection, error, work);
	case ModelEditKind::MergeVertices:
		return options.merge == ModelMergeMode::Target ? weldModelToTarget(candidate, edit, selection, error, control)
													   : mergeVertices(candidate, edit, selection, error, work);
	case ModelEditKind::DissolveVertices:
		return dissolveVertices(candidate, edit, selection, error, work);
	case ModelEditKind::DissolveFaces:
		return dissolveFaces(candidate, edit, selection, error, work);
	case ModelEditKind::PokeFaces:
		return pokeFaces(candidate, edit, selection, error, work);
	case ModelEditKind::BeautifyFaces:
		return beautifyFaces(candidate, edit, selection, error, work);
	case ModelEditKind::MakeFace:
		return makeFace(candidate, edit, selection, error, work);
	case ModelEditKind::ExtrudeEdges:
		return extrudeEdges(candidate, edit, selection, error, work);
	case ModelEditKind::InsetFaces:
		return insetFaces(candidate, edit, selection, error, work);
	case ModelEditKind::ShrinkFatten:
		return shrinkFatten(candidate, edit, selection, error, work);
	case ModelEditKind::SmoothVertices:
		return smoothVertices(candidate, edit, selection, error, work);
	case ModelEditKind::WeightedTransform:
	{
		// Auto Merge welds what the transform brought together, in the same edit.
		if (options.topology.autoMergeDistance <= 0)
			return weightedTransform(candidate, edit, selection, error, work, control);
		const auto before = candidate->surfaces[selection->surface];
		return weightedTransform(candidate, edit, selection, error, work, control) &&
			   autoMergeModelVertices(candidate, before, edit, selection, error, control);
	}
	case ModelEditKind::ShadeFlat:
	case ModelEditKind::ShadeSmooth:
	case ModelEditKind::ShadeAutoSmooth:
		// Stored sharp edges stay hard through smoothing.
		return shadeFaces(candidate, edit, selection, error, work) &&
			   applyModelSharpEdges(&candidate->surfaces[selection->surface], edit.frame, error, control);
	case ModelEditKind::Bisect:
		return bisectFaces(candidate, edit, selection, error, work);
	case ModelEditKind::Symmetrize:
		return symmetrize(candidate, edit, selection, error, work);
	case ModelEditKind::LoopCut:
		return loopCut(candidate, edit, selection, error, work);
	case ModelEditKind::SlideEdges:
		return slideEdges(candidate, edit, selection, error, control);
	case ModelEditKind::AddPrimitive:
		return materialiseModelVertexIdentities(&candidate->surfaces[selection->surface], error, control) &&
			addPrimitive(candidate, edit, selection, error, work);
	case ModelEditKind::Decimate:
		return decimate(candidate, edit, selection, error, work);
	case ModelEditKind::BevelVertices:
		return bevelVertices(candidate, edit, selection, error, work);
	case ModelEditKind::BevelEdges:
		return authored(bevelEdges(candidate, edit, selection, error, control, report));
	case ModelEditKind::Knife:
		return authored(knifeFaces(candidate, edit, selection, error, control, report));
	case ModelEditKind::Spin:
		return authored(spinGeometry(candidate, edit, selection, error, control, report));
	case ModelEditKind::Rip:
		return authored(ripGeometry(candidate, edit, selection, error, control, report));
	case ModelEditKind::Solidify:
		return solidify(candidate, edit, selection, error, work);
	case ModelEditKind::ProjectUvMapping:
		return projectUvs(candidate, edit, selection, error, work);
	case ModelEditKind::AlignVertices:
		return alignModelVertices(candidate, edit, selection, error, control);
	case ModelEditKind::ConnectVertices:
		return authored(connectModelVertices(candidate, edit, selection, error, control, report));
	case ModelEditKind::ConnectEdges:
		return connectModelEdges(candidate, edit, selection, error, control, report);
	case ModelEditKind::DeleteGeometry:
		return deleteModelGeometry(candidate, edit, selection, error, control, report);
	case ModelEditKind::DissolveEdges:
		return dissolveModelEdges(candidate, edit, selection, error, control, report);
	case ModelEditKind::LimitedDissolve:
		return limitedDissolveModel(candidate, edit, selection, error, control, report);
	case ModelEditKind::RecalculateOutside:
		return recalculateModelOutside(candidate, edit, selection, error, control);
	case ModelEditKind::MarkSharp:
	case ModelEditKind::ClearSharp:
		return markModelSharpEdges(candidate, edit, selection, error, control);
	case ModelEditKind::SetVertexPositions:
		return setModelVertexPositions(candidate, edit, selection, error, control);
	case ModelEditKind::Array:
		return arrayFaces(candidate, edit, selection, error, control, report);
	case ModelEditKind::ExtrudeFaces:
		return extrudeFaces(candidate, edit, selection, error, control, report);
	case ModelEditKind::MirrorFaces:
		return mirrorFaces(candidate, edit, selection, error, work);
	case ModelEditKind::AddFace:
		return materialiseModelVertexIdentities(&candidate->surfaces[selection->surface], error, control) &&
			addFace(candidate, edit, selection, error, work);
	case ModelEditKind::IntersectCut:
	{
		// Cutting against another surface edits (and authors) that surface too.
		const int other = edit.tool.intersectSurface;
		const bool across = other >= 0 && other < candidate->surfaces.size() && other != selection->surface;
		const bool applied = materialiseModelVertexIdentities(&candidate->surfaces[selection->surface], error, control) &&
							 (!across || materialiseModelVertexIdentities(&candidate->surfaces[other], error, control)) &&
							 intersectCut(candidate, edit, selection, error, control, report);
		if (applied && across)
			markModelSurfaceOriginsAuthored(&candidate->surfaces[other]);
		return authored(applied);
	}
	default:
		return fail(error, Text::tr("Unknown mesh tool."));
	}
}
} // namespace
} // namespace slopstudio
