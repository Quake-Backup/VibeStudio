// Intersections introduced by topology tools that only check local collapse
// (bevel, rip, spin, inset, extrude edges, solidify, knife, loop cut,
// shrink/fatten, connect, dissolve). Faces are matched by their corner
// positions in every pose, so renumbering does not hide or invent findings;
// the shared inspection (core/model_intersections.h) then scans only the faces
// the edit made or moved, against every face of the edited surface and of the
// other surfaces, once, after the edit.
#include "core/model_mesh_tools_p.h"

#include "core/model_intersections.h"

#include <QHash>
#include <algorithm>
#include <array>
#include <bit>

namespace slopstudio::model_tools
{
namespace
{
inline quint64 mix64(quint64 x)
{
	x += 0x9e3779b97f4a7c15ull;
	x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
	x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
	return x ^ (x >> 31);
}
inline quint32 canonicalFloatBits(float v)
{
	return v == 0.0f ? 0u : std::bit_cast<quint32>(v);
}
struct CornerHash
{
	quint64 a = 0, b = 0;
	bool operator<(const CornerHash &o) const { return a != o.a ? a < o.a : b < o.b; }
	bool operator==(const CornerHash &o) const = default;
};
struct FaceKey
{
	quint64 h0 = 0, h1 = 0;
	bool operator==(const FaceKey &o) const = default;
};
inline size_t qHash(const FaceKey &k, size_t seed = 0) noexcept
{
	return qHashMulti(seed, k.h0, k.h1);
}
// Streaming 128-bit digest of a vertex's positions across all poses (zero heap allocation).
CornerHash vertexHash(const ModelSurface &surface, int vertex)
{
	quint64 a = 0x243f6a8885a308d3ull ^ quint64(surface.frames.size());
	quint64 b = 0x13198a2e03707344ull ^ (quint64(surface.frames.size()) * 0x9e3779b97f4a7c15ull);
	for (const auto &frame : surface.frames)
	{
		const auto p = frame.positions[vertex];
		const quint64 xy = (quint64(canonicalFloatBits(p.x)) << 32) | quint64(canonicalFloatBits(p.y));
		const quint64 z = quint64(canonicalFloatBits(p.z));
		a = mix64(a ^ xy);
		b = mix64(b ^ z ^ (xy >> 17));
	}
	return {a, b};
}
FaceKey faceKeyFromCorners(const QVector<CornerHash> &hashes, const ModelTriangle &t)
{
	std::array<CornerHash, 3> parts{hashes[t.a], hashes[t.b], hashes[t.c]};
	std::sort(parts.begin(), parts.end());
	quint64 h0 = 0x6a09e667f3bcc908ull, h1 = 0xbb67ae8584caa73bull;
	for (const auto &c : parts)
	{
		h0 = mix64(h0 ^ c.a);
		h1 = mix64(h1 ^ c.b ^ (h0 >> 13));
	}
	return {h0, h1};
}
} // namespace

bool isModelIntersectionGuardedEdit(ModelEditKind kind)
{
	switch (kind)
	{
	case ModelEditKind::BevelVertices:
	case ModelEditKind::BevelEdges:
	case ModelEditKind::Rip:
	case ModelEditKind::Spin:
	case ModelEditKind::InsetFaces:
	case ModelEditKind::ExtrudeEdges:
	case ModelEditKind::Solidify:
	case ModelEditKind::Knife:
	case ModelEditKind::LoopCut:
	case ModelEditKind::ShrinkFatten:
	case ModelEditKind::ConnectVertices:
	case ModelEditKind::ConnectEdges:
	case ModelEditKind::DissolveEdges:
	case ModelEditKind::LimitedDissolve:
		return true;
	default:
		return false;
	}
}

bool introducedModelIntersections(const ModelMesh &before, const ModelMesh &after, int surfaceIndex, QVector<QPair<int, int>> *introduced,
								  QVector<std::array<int, 3>> *crossings, bool *limited, QString *error, const ModelWorkControl &control)
{
	introduced->clear();
	crossings->clear();
	*limited = false;
	// Faces the edit made or moved: no face of the surface had the same
	// corners in every pose before. Only pairs with one of them can be new, as
	// two faces that were there before cross now exactly when they did then.
	ModelWorkProgress work(control, ModelWorkPhase::Validating, error);
	if (!work.check())
		return false;
	const auto &was = before.surfaces[surfaceIndex], &is = after.surfaces[surfaceIndex];
	QVector<CornerHash> wasHashes(was.vertexCount), isHashes(is.vertexCount);
	for (int v = 0; v < was.vertexCount; ++v)
	{
		if (!work.step())
			return false;
		wasHashes[v] = vertexHash(was, v);
	}
	bool allFramesShared = was.frames.size() == is.frames.size();
	for (int f = 0; allFramesShared && f < was.frames.size(); ++f)
		allFramesShared = was.frames[f].positions.constData() == is.frames[f].positions.constData() &&
						  was.frames[f].positions.size() == is.frames[f].positions.size();
	if (allFramesShared && was.vertexCount == is.vertexCount)
		isHashes = wasHashes;
	else
	{
		for (int v = 0; v < is.vertexCount; ++v)
		{
			if (!work.step())
				return false;
			isHashes[v] = vertexHash(is, v);
		}
	}
	QSet<FaceKey> existing;
	existing.reserve(was.triangles.size());
	for (const auto &t : was.triangles)
	{
		if (!work.step())
			return false;
		existing.insert(faceKeyFromCorners(wasHashes, t));
	}
	ModelIntersectionOptions options;
	options.surface = surfaceIndex;
	options.meshValidated = true;
	for (int face = 0; face < is.triangles.size(); ++face)
	{
		if (!work.step())
			return false;
		if (!existing.contains(faceKeyFromCorners(isHashes, is.triangles[face])))
			options.faces.insert(face);
	}
	if (options.faces.isEmpty())
		return true;
	ModelIntersectionReport now;
	QString failure;
	// A scan past its work limits reports nothing rather than a partial list.
	if (!inspectModelIntersections(after, options, &now, &failure, control))
	{
		if (!work.check())
			return false;
		*limited = true;
		return true;
	}
	for (const auto &finding : std::as_const(now.findings))
	{
		if (finding.firstSurface == surfaceIndex && finding.secondSurface == surfaceIndex)
		{
			introduced->append(qMakePair(std::min(finding.firstFace, finding.secondFace), std::max(finding.firstFace, finding.secondFace)));
			continue;
		}
		// Another surface's face against one the edit made or moved.
		const bool first = finding.firstSurface == surfaceIndex;
		crossings->append(std::array<int, 3>{first ? finding.firstFace : finding.secondFace, first ? finding.secondSurface : finding.firstSurface,
						   first ? finding.secondFace : finding.firstFace});
	}
	// Each pair once, though it may cross in several poses.
	std::sort(introduced->begin(), introduced->end());
	introduced->erase(std::unique(introduced->begin(), introduced->end()), introduced->end());
	std::sort(crossings->begin(), crossings->end());
	crossings->erase(std::unique(crossings->begin(), crossings->end()), crossings->end());
	return true;
}
} // namespace slopstudio::model_tools
