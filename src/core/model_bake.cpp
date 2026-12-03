#include "core/model_bake.h"

#include "core/model_bvh.h"
#include "core/model_uv_raster.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QHash>
#include <QJsonArray>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

namespace slopstudio {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Vec {
	double x = 0, y = 0, z = 0;
};
Vec vec(const ModelVec3& v)
{
	return {v.x, v.y, v.z};
}
ModelVec3 model(const Vec& v)
{
	return {float(v.x), float(v.y), float(v.z)};
}
Vec add(Vec a, Vec b)
{
	return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec sub(Vec a, Vec b)
{
	return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec mul(Vec a, double s)
{
	return {a.x * s, a.y * s, a.z * s};
}
double dot(Vec a, Vec b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec cross(Vec a, Vec b)
{
	return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec normalized(Vec a, Vec fallback = {0, 0, 1})
{
	const double length = std::sqrt(dot(a, a));
	return length > 1e-12 && std::isfinite(length) ? mul(a, 1.0 / length) : fallback;
}

// SplitMix64 (Steele, Lea and Flood, "Fast Splittable Pseudorandom Number
// Generators", OOPSLA 2014) over the seed, texel and sample, so every texel's
// sequence is fixed whatever order texels are visited in.
double random01(quint32 seed, int x, int y, int sample)
{
	quint64 z = (quint64(seed) << 32) ^ (quint64(quint32(x)) * 0x9E3779B97F4A7C15ull) ^ (quint64(quint32(y)) << 20) ^ quint64(quint32(sample)) * 0xBF58476D1CE4E5B9ull;
	z += 0x9E3779B97F4A7C15ull;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
	z ^= z >> 31;
	return double(z >> 11) * (1.0 / 9007199254740992.0);
}

struct Texel {
	bool covered = false;
	Vec position, normal, face, tangent, bitangent;
};

// `direction`, tipped just above the plane of the unit `face` normal when it
// does not already point at least slightly above it.
Vec aboveFace(Vec direction, Vec face)
{
	constexpr double kGrazing = 1e-3;
	const double height = dot(direction, face);
	return height >= kGrazing ? direction : normalized(add(direction, mul(face, kGrazing - height)), face);
}

double radiusOf(const ModelMesh& mesh, int frame)
{
	Vec low{1e30, 1e30, 1e30}, high{-1e30, -1e30, -1e30};
	bool any = false;
	for (const ModelSurface& surface : mesh.surfaces) {
		if (frame < 0 || frame >= surface.frames.size()) {
			continue;
		}
		for (const ModelVec3& p : surface.frames.at(frame).positions) {
			low = {std::min(low.x, double(p.x)), std::min(low.y, double(p.y)), std::min(low.z, double(p.z))};
			high = {std::max(high.x, double(p.x)), std::max(high.y, double(p.y)), std::max(high.z, double(p.z))};
			any = true;
		}
	}
	return any ? std::max(1e-3, 0.5 * std::sqrt(dot(sub(high, low), sub(high, low)))) : 1.0;
}

QVector<ModelBvhTriangle> trianglesOf(const ModelMesh& mesh, int frame)
{
	QVector<ModelBvhTriangle> triangles;
	for (int s = 0; s < mesh.surfaces.size(); ++s) {
		const ModelSurface& surface = mesh.surfaces.at(s);
		if (frame < 0 || frame >= surface.frames.size()) {
			continue;
		}
		const auto& positions = surface.frames.at(frame).positions;
		for (int t = 0; t < surface.triangles.size(); ++t) {
			const ModelTriangle& tri = surface.triangles.at(t);
			if (tri.a < 0 || tri.b < 0 || tri.c < 0 || tri.a >= positions.size() || tri.b >= positions.size() || tri.c >= positions.size()) {
				continue;
			}
			triangles.append(ModelBvhTriangle{{positions.at(tri.a), positions.at(tri.b), positions.at(tri.c)}, s, t});
		}
	}
	return triangles;
}

QRgb encodeNormal(Vec n)
{
	const auto channel = [](double value) { return std::clamp(int(std::lround((value * 0.5 + 0.5) * 255.0)), 0, 255); };
	return qRgba(channel(n.x), channel(n.y), channel(n.z), 255);
}

QRgb gray(double value)
{
	const int v = std::clamp(int(std::lround(value * 255.0)), 0, 255);
	return qRgba(v, v, v, 255);
}

// Projects a low-poly texel onto a high-poly BVH along `-normal` starting at
// `position + normal * cage`, preferring front-facing triangles (within the
// cage span) over back-facing shells.
bool projectOntoHighPoly(const ModelBvh& high, const ModelMesh& highPoly, const Vec& position, const Vec& normal, double cage, double epsilon,
	Vec* outPosition, Vec* outNormal, Vec* outFace)
{
	const Vec start = add(position, mul(normal, cage));
	const Vec dir = mul(normal, -1.0);
	const double span = cage * 2.0;
	const auto sampleHit = [&](const ModelBvhHit& hit, Vec* pOut, Vec* nOut, Vec* fOut) {
		const ModelBvhTriangle& triangle = high.triangles().at(hit.index);
		const ModelSurface& surface = highPoly.surfaces.at(triangle.surface);
		const ModelTriangle& source = surface.triangles.at(triangle.triangle);
		const auto& highNormals = surface.frames.first().normals;
		const Vec c0 = vec(triangle.corners[0]), c1 = vec(triangle.corners[1]), c2 = vec(triangle.corners[2]);
		const Vec face = normalized(cross(sub(c1, c0), sub(c2, c0)));
		const double w0 = 1.0 - hit.u - hit.v;
		if (pOut) {
			*pOut = add(add(mul(c0, w0), mul(c1, hit.u)), mul(c2, hit.v));
		}
		Vec n = face;
		if (highNormals.size() == surface.frames.first().positions.size() && source.a < highNormals.size() && source.b < highNormals.size()
			&& source.c < highNormals.size()) {
			n = normalized(add(add(mul(vec(highNormals.at(source.a)), w0), mul(vec(highNormals.at(source.b)), hit.u)),
							   mul(vec(highNormals.at(source.c)), hit.v)),
				face);
		}
		if (nOut) {
			*nOut = n;
		}
		if (fOut) {
			*fOut = dot(face, n) < 0.0 ? mul(face, -1.0) : face;
		}
		return dot(n, normal) >= 0.0;
	};
	ModelBvhHit first = high.nearest(model(start), model(dir), 0.0, span);
	if (!first.hit) {
		return false;
	}
	Vec p, n, f;
	if (sampleHit(first, &p, &n, &f)) {
		if (outPosition) { *outPosition = p; }
		if (outNormal) { *outNormal = n; }
		if (outFace) { *outFace = f; }
		return true;
	}
	// If the nearest hit faces away, scan forward for a front-facing surface
	// within the cage (bounded probes to prevent pathological loops).
	double minT = first.distance + std::max(epsilon, 1e-6);
	for (int probe = 0; probe < 8 && minT < span; ++probe) {
		const ModelBvhHit next = high.nearest(model(start), model(dir), minT, span);
		if (!next.hit) {
			break;
		}
		Vec np, nn, nf;
		if (sampleHit(next, &np, &nn, &nf)) {
			if (outPosition) { *outPosition = np; }
			if (outNormal) { *outNormal = nn; }
			if (outFace) { *outFace = nf; }
			return true;
		}
		minT = next.distance + std::max(epsilon, 1e-6);
	}
	// Fall back to the closest hit if only back-facing geometry was inside the cage.
	if (outPosition) { *outPosition = p; }
	if (outNormal) { *outNormal = n; }
	if (outFace) { *outFace = f; }
	return true;
}

} // namespace

QString modelBakeTypeId(ModelBakeType type)
{
	switch (type) {
	case ModelBakeType::AmbientOcclusion:
		return QStringLiteral("ao");
	case ModelBakeType::ObjectNormal:
		return QStringLiteral("object-normal");
	case ModelBakeType::TangentNormal:
		return QStringLiteral("normal");
	case ModelBakeType::Lighting:
		break;
	}
	return QStringLiteral("lighting");
}

bool modelBakeTypeFromId(const QString& id, ModelBakeType* type)
{
	for (const auto candidate : {ModelBakeType::AmbientOcclusion, ModelBakeType::ObjectNormal, ModelBakeType::TangentNormal, ModelBakeType::Lighting}) {
		if (modelBakeTypeId(candidate) == id) {
			if (type) {
				*type = candidate;
			}
			return true;
		}
	}
	return false;
}

QString modelBakeTypeDisplayName(ModelBakeType type)
{
	switch (type) {
	case ModelBakeType::AmbientOcclusion:
		return QCoreApplication::translate("SlopStudioModelBake", "Ambient occlusion");
	case ModelBakeType::ObjectNormal:
		return QCoreApplication::translate("SlopStudioModelBake", "Object-space normals");
	case ModelBakeType::TangentNormal:
		return QCoreApplication::translate("SlopStudioModelBake", "Tangent-space normals (Doom 3)");
	case ModelBakeType::Lighting:
		break;
	}
	return QCoreApplication::translate("SlopStudioModelBake", "Lighting");
}

qint64 modelBakeMemoryEstimate(const ModelMesh& target, const ModelMesh* highPoly, const ModelBakeOptions& options)
{
	qint64 triangles = target.triangleCount;
	if (highPoly) {
		triangles += highPoly->triangleCount;
	}
	const qint64 texels = qint64(std::max(0, options.size.width())) * std::max(0, options.size.height());
	return texels * qint64(sizeof(Texel) + 8) + triangles * qint64(sizeof(ModelBvhTriangle) + 48);
}

bool bakeModelMaps(const ModelMesh& target, const QVector<int>& surfaces, int frame, const ModelMesh* highPoly, const ModelBakeOptions& options,
	ModelBakeResult* result, QString* error, const ModelWorkControl& control)
{
	const auto fail = [error](const QString& message) {
		if (error) {
			*error = message;
		}
		return false;
	};
	const int width = options.size.width(), height = options.size.height();
	if (!result || width < 8 || height < 8 || width > 4096 || height > 4096 || options.samples < 1 || options.samples > 1024 || options.padding < 0
		|| options.padding > 64 || !std::isfinite(options.maxDistance) || options.maxDistance < 0 || !std::isfinite(options.cageDistance)
		|| options.cageDistance < 0 || !std::isfinite(options.ambient) || options.ambient < 0 || options.ambient > 1) {
		return fail(QCoreApplication::translate("SlopStudioModelBake",
			"Bake sizes are 8 to 4096 texels, 1 to 1024 samples, 0 to 64 texels of padding, and distances and ambient must be positive."));
	}
	if (frame < 0 || frame >= target.frames.size()) {
		return fail(QCoreApplication::translate("SlopStudioModelBake", "Frame %1 does not exist.").arg(frame));
	}
	QVector<int> chosen = surfaces;
	if (chosen.isEmpty()) {
		for (int s = 0; s < target.surfaces.size(); ++s) {
			chosen << s;
		}
	}
	for (const int s : std::as_const(chosen)) {
		if (s < 0 || s >= target.surfaces.size()) {
			return fail(QCoreApplication::translate("SlopStudioModelBake", "Surface %1 does not exist.").arg(s));
		}
	}
	if (highPoly && (!highPoly->geometryAvailable || highPoly->frames.isEmpty())) {
		return fail(QCoreApplication::translate("SlopStudioModelBake", "The high-poly model has no geometry."));
	}
	const qint64 estimate = modelBakeMemoryEstimate(target, highPoly, options);
	if (estimate > options.memoryBudget) {
		return fail(QCoreApplication::translate("SlopStudioModelBake", "The bake would use %1 MiB, over its %2 MiB budget; bake a smaller size.")
			.arg(estimate / (1024 * 1024)).arg(options.memoryBudget / (1024 * 1024)));
	}
	ModelWorkProgress work(control, ModelWorkPhase::Editing, error);
	const double radius = radiusOf(target, frame);
	const double maxDistance = options.maxDistance > 0 ? options.maxDistance : radius * 0.25;
	const double cage = options.cageDistance > 0 ? options.cageDistance : radius * 0.05;
	const double epsilon = radius * 1e-4 + 1e-5;
	const bool needsOccluders = options.type == ModelBakeType::AmbientOcclusion || options.type == ModelBakeType::Lighting;
	ModelBvh occluders, high;
	QString bvhError;
	if (needsOccluders && !occluders.build(trianglesOf(highPoly && options.type == ModelBakeType::AmbientOcclusion ? *highPoly : target,
								 highPoly && options.type == ModelBakeType::AmbientOcclusion ? 0 : frame), &bvhError, control)) {
		return fail(bvhError);
	}
	const bool projecting = highPoly && (options.type == ModelBakeType::ObjectNormal || options.type == ModelBakeType::TangentNormal);
	if (projecting && !high.build(trianglesOf(*highPoly, 0), &bvhError, control)) {
		return fail(bvhError);
	}

	// Rasterise the chosen surfaces' UV triangles at texel centres.
	QVector<Texel> texels(qsizetype(width) * height);
	int overlaps = 0, outside = 0;
	for (const int s : std::as_const(chosen)) {
		const ModelSurface& surface = target.surfaces.at(s);
		if (frame >= surface.frames.size()) {
			continue;
		}
		const auto& positions = surface.frames.at(frame).positions;
		const auto& normals = surface.frames.at(frame).normals;
		// Accumulate area-weighted per-vertex tangents & bitangents so tangent-
		// space normal maps stay smooth across shared vertices (Doom 3's +s/+t).
		QVector<Vec> vertTangents(positions.size()), vertBitangents(positions.size());
		for (const ModelTriangle& tri : surface.triangles) {
			const int corner[3] = {tri.a, tri.b, tri.c};
			bool valid = true;
			for (int c : corner) {
				valid = valid && c >= 0 && c < positions.size() && c < surface.texCoords.size() && std::isfinite(surface.texCoords.at(c).u)
					&& std::isfinite(surface.texCoords.at(c).v);
			}
			if (!valid) {
				continue;
			}
			const Vec p0 = vec(positions.at(tri.a)), p1 = vec(positions.at(tri.b)), p2 = vec(positions.at(tri.c));
			const double s1 = double(surface.texCoords.at(tri.b).u) - surface.texCoords.at(tri.a).u;
			const double t1 = double(surface.texCoords.at(tri.b).v) - surface.texCoords.at(tri.a).v;
			const double s2 = double(surface.texCoords.at(tri.c).u) - surface.texCoords.at(tri.a).u;
			const double t2 = double(surface.texCoords.at(tri.c).v) - surface.texCoords.at(tri.a).v;
			const double area = s1 * t2 - s2 * t1;
			if (std::abs(area) <= 1e-20) {
				continue;
			}
			const double sign = area > 0.0 ? 1.0 : -1.0;
			const Vec e1 = sub(p1, p0), e2 = sub(p2, p0);
			const double faceArea = std::sqrt(dot(cross(e1, e2), cross(e1, e2)));
			const Vec ft = mul(normalized(mul(sub(mul(e1, t2), mul(e2, t1)), sign)), faceArea);
			const Vec fb = mul(normalized(mul(sub(mul(e2, s1), mul(e1, s2)), sign)), faceArea);
			for (int c : corner) {
				vertTangents[c] = add(vertTangents[c], ft);
				vertBitangents[c] = add(vertBitangents[c], fb);
			}
		}
		for (const ModelTriangle& tri : surface.triangles) {
			if (!work.step()) {
				return false;
			}
			const int corner[3] = {tri.a, tri.b, tri.c};
			bool valid = true;
			for (int c : corner) {
				valid = valid && c >= 0 && c < positions.size() && c < surface.texCoords.size() && std::isfinite(surface.texCoords.at(c).u)
					&& std::isfinite(surface.texCoords.at(c).v);
			}
			if (!valid) {
				continue;
			}
			double px[3], py[3];
			Vec p[3], n[3], vt[3], vb[3];
			for (int i = 0; i < 3; ++i) {
				px[i] = double(surface.texCoords.at(corner[i]).u) * width;
				py[i] = double(surface.texCoords.at(corner[i]).v) * height;
				p[i] = vec(positions.at(corner[i]));
				n[i] = corner[i] < normals.size() ? vec(normals.at(corner[i])) : Vec{};
			}
			const Vec face = normalized(cross(sub(p[1], p[0]), sub(p[2], p[0])));
			for (Vec& normal : n) {
				normal = normalized(normal, face);
			}
			// Doom 3's per-triangle tangents as fallback when vertex accumulation cancels.
			const double s1 = (px[1] - px[0]) / width, t1 = (py[1] - py[0]) / height;
			const double s2 = (px[2] - px[0]) / width, t2 = (py[2] - py[0]) / height;
			const double area = s1 * t2 - s2 * t1;
			Vec faceTangent{1, 0, 0}, faceBitangent{0, 1, 0};
			if (std::abs(area) > 1e-20) {
				const double inverse = 1.0 / area;
				faceTangent = normalized(mul(sub(mul(sub(p[1], p[0]), t2), mul(sub(p[2], p[0]), t1)), inverse));
				faceBitangent = normalized(mul(sub(mul(sub(p[2], p[0]), s1), mul(sub(p[1], p[0]), s2)), inverse));
			}
			for (int i = 0; i < 3; ++i) {
				vt[i] = normalized(vertTangents.at(corner[i]), faceTangent);
				vb[i] = normalized(vertBitangents.at(corner[i]), faceBitangent);
			}
			const double uvArea = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]);
			if (std::abs(uvArea) < 1e-12) {
				continue;
			}
			if (std::min({px[0], px[1], px[2]}) < 0 || std::max({px[0], px[1], px[2]}) > width || std::min({py[0], py[1], py[2]}) < 0
				|| std::max({py[0], py[1], py[2]}) > height) {
				++outside;
			}
			// The shared texel-centre rule visits a centre on an edge two
			// triangles share once, so only real overlaps count as overlaps.
			bool cancelled = false;
			rasterizeModelUvTriangle(QPointF(px[0], py[0]), QPointF(px[1], py[1]), QPointF(px[2], py[2]), width, height,
				[&](int x, int y, double w0, double w1, double w2) {
					if (!work.step()) {
						cancelled = true;
						return false;
					}
					Texel& texel = texels[qsizetype(y) * width + x];
					if (texel.covered) {
						++overlaps;
						return true;
					}
					texel.covered = true;
					texel.position = add(add(mul(p[0], w0), mul(p[1], w1)), mul(p[2], w2));
					texel.normal = normalized(add(add(mul(n[0], w0), mul(n[1], w1)), mul(n[2], w2)), face);
					// The face's own normal on the side its shading normal faces,
					// whatever the winding: rays leave the surface on that side.
					texel.face = dot(face, texel.normal) < 0.0 ? mul(face, -1.0) : face;
					const Vec interpT = add(add(mul(vt[0], w0), mul(vt[1], w1)), mul(vt[2], w2));
					const Vec interpB = add(add(mul(vb[0], w0), mul(vb[1], w1)), mul(vb[2], w2));
					const Vec fallbackT = std::abs(texel.normal.x) < 0.9 ? normalized(cross(Vec{1, 0, 0}, texel.normal))
																		 : normalized(cross(Vec{0, 1, 0}, texel.normal));
					const Vec t = normalized(sub(interpT, mul(texel.normal, dot(texel.normal, interpT))), fallbackT);
					const Vec b = normalized(sub(sub(interpB, mul(texel.normal, dot(texel.normal, interpB))), mul(t, dot(t, interpB))), cross(texel.normal, t));
					texel.tangent = t;
					texel.bitangent = b;
					return true;
				});
			if (cancelled) {
				return false;
			}
		}
	}
	int covered = 0;
	for (const Texel& texel : std::as_const(texels)) {
		covered += texel.covered ? 1 : 0;
	}
	if (covered == 0) {
		return fail(QCoreApplication::translate("SlopStudioModelBake", "The chosen surfaces cover no texel of the 0-1 UV square at this size."));
	}

	QImage image(width, height, QImage::Format_ARGB32);
	const QRgb background = options.type == ModelBakeType::TangentNormal ? qRgba(128, 128, 255, 255)
		: options.type == ModelBakeType::ObjectNormal                   ? qRgba(128, 128, 128, 255)
		: options.type == ModelBakeType::AmbientOcclusion               ? qRgba(255, 255, 255, 255)
																		: gray(options.ambient);
	image.fill(background);
	const Vec light = normalized(vec(options.lightDirection));
	// Parallel scanline evaluation: every texel's SplitMix64 sequence depends
	// only on (seed, x, y, sample), so output is bit-exact across thread counts.
	std::atomic<int> nextRow{0};
	std::atomic<int> rowsDone{0};
	std::atomic<int> atomicMisses{0};
	std::atomic<bool> cancelled{false};
	const auto isCancelled = [&]() {
		if (cancelled.load(std::memory_order_relaxed)) {
			return true;
		}
		if (control.cancelled && control.cancelled()) {
			cancelled.store(true, std::memory_order_relaxed);
			return true;
		}
		return false;
	};
	const int rowChunk = std::max(1, std::min(4, height));
	const auto runBand = [&]() {
		int localMisses = 0;
		for (;;) {
			if (isCancelled()) {
				return;
			}
			const int startY = nextRow.fetch_add(rowChunk, std::memory_order_relaxed);
			if (startY >= height) {
				break;
			}
			const int endY = std::min(height, startY + rowChunk);
			for (int y = startY; y < endY; ++y) {
				if (isCancelled()) {
					return;
				}
				auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
				for (int x = 0; x < width; ++x) {
					const Texel& texel = texels.at(qsizetype(y) * width + x);
					if (!texel.covered) {
						continue;
					}
					if ((x & 63) == 0 && isCancelled()) {
						return;
					}
					// Rays start just off the face itself, not along the smoothed
					// normal, so they cannot begin behind their own triangle.
					const Vec origin = add(texel.position, mul(texel.face, epsilon));
					switch (options.type) {
					case ModelBakeType::AmbientOcclusion: {
						Vec sampleOrigin = origin, sampleNormal = texel.normal, sampleFace = texel.face;
						if (highPoly) {
							Vec hpPos, hpNormal, hpFace;
							if (projectOntoHighPoly(occluders, *highPoly, texel.position, texel.normal, cage, epsilon, &hpPos, &hpNormal, &hpFace)) {
								sampleOrigin = add(hpPos, mul(hpFace, epsilon));
								sampleNormal = hpNormal;
								sampleFace = hpFace;
							} else {
								++localMisses;
							}
						}
						// Cosine-weighted directions around the normal.
						const Vec helper = std::abs(sampleNormal.z) < 0.9 ? Vec{0, 0, 1} : Vec{1, 0, 0};
						const Vec u = normalized(cross(helper, sampleNormal));
						const Vec v = cross(sampleNormal, u);
						int hits = 0;
						for (int sample = 0; sample < options.samples; ++sample) {
							const double r1 = random01(options.seed, x, y, sample * 2), r2 = random01(options.seed, x, y, sample * 2 + 1);
							const double phi = 2.0 * kPi * r1, r = std::sqrt(r2);
							Vec direction = normalized(add(add(mul(u, r * std::cos(phi)), mul(v, r * std::sin(phi))),
								mul(sampleNormal, std::sqrt(std::max(0.0, 1.0 - r2)))));
							// Where the smoothed normal leans away from the face, part of
							// its hemisphere lies below the face's plane and would hit
							// the surface itself: mirror those directions back above it.
							const double below = dot(direction, sampleFace);
							if (below <= 0.0) {
								direction = normalized(sub(direction, mul(sampleFace, 2.0 * below)));
							}
							direction = aboveFace(direction, sampleFace);
							if (occluders.occluded(model(sampleOrigin), model(direction), 0.0, maxDistance)) {
								++hits;
							}
						}
						line[x] = gray(1.0 - double(hits) / options.samples);
						break;
					}
					case ModelBakeType::ObjectNormal:
					case ModelBakeType::TangentNormal: {
						Vec normal = texel.normal;
						if (projecting) {
							if (!projectOntoHighPoly(high, *highPoly, texel.position, texel.normal, cage, epsilon, nullptr, &normal, nullptr)) {
								++localMisses;
							}
						}
						line[x] = options.type == ModelBakeType::ObjectNormal
							? encodeNormal(normal)
							: encodeNormal(normalized(Vec{dot(normal, texel.tangent), dot(normal, texel.bitangent), dot(normal, texel.normal)}));
						break;
					}
					case ModelBakeType::Lighting: {
						const double lambert = std::max(0.0, dot(texel.normal, light));
						// A light the smoothed normal faces but the face itself turns
						// from would shadow every face along the terminator by its own
						// neighbours; its shadow ray grazes the face instead.
						const bool shadowed = lambert > 0.0 && occluders.occluded(model(origin), model(aboveFace(light, texel.face)), 0.0, radius * 4.0);
						line[x] = gray(options.ambient + (1.0 - options.ambient) * (shadowed ? 0.0 : lambert));
						break;
					}
					}
				}
			}
			const int done = rowsDone.fetch_add(endY - startY, std::memory_order_relaxed) + (endY - startY);
			if (control.progress) {
				control.progress(ModelWorkPhase::Editing, done, height);
			}
		}
		atomicMisses.fetch_add(localMisses, std::memory_order_relaxed);
	};
	const int hardware = int(std::thread::hardware_concurrency());
	const int threadCount = (covered >= 256 && hardware > 1) ? std::min({hardware, 16, std::max(1, height / 4)}) : 1;
	if (threadCount <= 1) {
		runBand();
	} else {
		std::vector<std::thread> workers;
		workers.reserve(size_t(threadCount - 1));
		for (int i = 1; i < threadCount; ++i) {
			workers.emplace_back(runBand);
		}
		runBand();
		for (auto& worker : workers) {
			worker.join();
		}
	}
	if (cancelled.load(std::memory_order_relaxed) || !work.check()) {
		if (error && error->isEmpty()) {
			*error = QCoreApplication::translate("SlopStudioModelBake", "The bake was cancelled.");
		}
		return false;
	}
	const int misses = atomicMisses.load(std::memory_order_relaxed);

	// Padding: BFS frontier dilation over empty pixels touching filled ones,
	// avoiding full-image copies per ring and re-normalising normal maps.
	if (options.padding > 0) {
		const qsizetype count = texels.size();
		QVector<quint8> filled(count, 0), queued(count, 0);
		QVector<int> frontier;
		for (int y = 0; y < height; ++y) {
			for (int x = 0; x < width; ++x) {
				const qsizetype idx = qsizetype(y) * width + x;
				if (texels.at(idx).covered) {
					filled[idx] = 1;
				}
			}
		}
		for (int y = 0; y < height; ++y) {
			for (int x = 0; x < width; ++x) {
				const qsizetype idx = qsizetype(y) * width + x;
				if (!filled.at(idx)) {
					continue;
				}
				for (int dy = -1; dy <= 1; ++dy) {
					const int ny = y + dy;
					if (ny < 0 || ny >= height) {
						continue;
					}
					for (int dx = -1; dx <= 1; ++dx) {
						const int nx = x + dx;
						if ((dx == 0 && dy == 0) || nx < 0 || nx >= width) {
							continue;
						}
						const qsizetype nidx = qsizetype(ny) * width + nx;
						if (!filled.at(nidx) && !queued.at(nidx)) {
							queued[nidx] = 1;
							frontier.append(int(nidx));
						}
					}
				}
			}
		}
		const bool isNormalMap = options.type == ModelBakeType::ObjectNormal || options.type == ModelBakeType::TangentNormal;
		QVector<QRgb> ringColors;
		QVector<int> nextFrontier;
		for (int pass = 0; pass < options.padding && !frontier.isEmpty(); ++pass) {
			if (!work.check()) {
				return false;
			}
			ringColors.resize(frontier.size());
			for (qsizetype i = 0; i < frontier.size(); ++i) {
				if ((i & 255) == 0 && !work.step()) {
					return false;
				}
				const int idx = frontier.at(i);
				const int x = idx % width, y = idx / width;
				int r = 0, g = 0, b = 0, nCount = 0;
				for (int dy = -1; dy <= 1; ++dy) {
					const int ny = y + dy;
					if (ny < 0 || ny >= height) {
						continue;
					}
					const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(ny));
					for (int dx = -1; dx <= 1; ++dx) {
						const int nx = x + dx;
						if ((dx == 0 && dy == 0) || nx < 0 || nx >= width) {
							continue;
						}
						if (filled.at(qsizetype(ny) * width + nx)) {
							const QRgb c = row[nx];
							r += qRed(c);
							g += qGreen(c);
							b += qBlue(c);
							++nCount;
						}
					}
				}
				if (nCount > 0) {
					if (isNormalMap) {
						const Vec avg = normalized(Vec{r / double(nCount) / 127.5 - 1.0, g / double(nCount) / 127.5 - 1.0,
													   b / double(nCount) / 127.5 - 1.0});
						ringColors[i] = encodeNormal(avg);
					} else {
						ringColors[i] = qRgba(r / nCount, g / nCount, b / nCount, 255);
					}
				} else {
					ringColors[i] = background;
				}
			}
			nextFrontier.clear();
			for (qsizetype i = 0; i < frontier.size(); ++i) {
				const int idx = frontier.at(i);
				const int x = idx % width, y = idx / width;
				reinterpret_cast<QRgb*>(image.scanLine(y))[x] = ringColors.at(i);
				filled[idx] = 1;
				for (int dy = -1; dy <= 1; ++dy) {
					const int ny = y + dy;
					if (ny < 0 || ny >= height) {
						continue;
					}
					for (int dx = -1; dx <= 1; ++dx) {
						const int nx = x + dx;
						if ((dx == 0 && dy == 0) || nx < 0 || nx >= width) {
							continue;
						}
						const qsizetype nidx = qsizetype(ny) * width + nx;
						if (!filled.at(nidx) && !queued.at(nidx)) {
							queued[nidx] = 1;
							nextFrontier.append(int(nidx));
						}
					}
				}
			}
			frontier.swap(nextFrontier);
		}
	}
	if (!work.check()) {
		return false;
	}
	ModelBakeResult baked;
	baked.image = image;
	baked.texels = covered;
	baked.misses = misses;
	baked.maxDistance = maxDistance;
	baked.cageDistance = cage;
	if (overlaps > 0) {
		baked.notes << QCoreApplication::translate("SlopStudioModelBake", "%n texel(s) are covered by more than one triangle; the first one baked wins.", nullptr, overlaps);
	}
	if (outside > 0) {
		baked.notes << QCoreApplication::translate("SlopStudioModelBake", "%n triangle(s) reach outside the 0-1 UV square; only the part inside is baked.", nullptr, outside);
	}
	if (misses > 0) {
		baked.notes << QCoreApplication::translate("SlopStudioModelBake", "%n texel(s) found no high-poly surface within the cage; they keep the low-poly normal.", nullptr, misses);
	}
	*result = std::move(baked);
	return true;
}

QJsonObject modelBakeResultJson(const ModelBakeResult& result, const ModelBakeOptions& options)
{
	QCryptographicHash hash(QCryptographicHash::Sha256);
	const QImage image = result.image.convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < image.height(); ++y) {
		hash.addData(QByteArrayView(reinterpret_cast<const char*>(image.constScanLine(y)), qsizetype(image.width()) * 4));
	}
	return QJsonObject{{QStringLiteral("type"), modelBakeTypeId(options.type)}, {QStringLiteral("width"), image.width()},
		{QStringLiteral("height"), image.height()}, {QStringLiteral("samples"), options.samples}, {QStringLiteral("seed"), double(options.seed)},
		{QStringLiteral("texels"), result.texels}, {QStringLiteral("misses"), result.misses},
		{QStringLiteral("maxDistance"), std::round(result.maxDistance * 1e6) / 1e6}, {QStringLiteral("cageDistance"), std::round(result.cageDistance * 1e6) / 1e6},
		{QStringLiteral("sha256"), QString::fromLatin1(hash.result().toHex())}, {QStringLiteral("notes"), QJsonArray::fromStringList(result.notes)}};
}

bool multiplyModelBakeIntoSkin(const QImage& skin, const QImage& map, ModelBakeType type, double strength, int fullbrightStart, QImage* result,
	QString* error)
{
	const auto refuse = [error](const QString& message) {
		if (error) {
			*error = message;
		}
		return false;
	};
	if (type != ModelBakeType::AmbientOcclusion && type != ModelBakeType::Lighting) {
		return refuse(QCoreApplication::translate("SlopStudioModelBake", "Only occlusion and lighting maps shade a skin; stage a normal map beside it instead."));
	}
	if (!result || skin.isNull() || map.isNull() || !std::isfinite(strength) || strength < 0.0 || strength > 1.0) {
		return refuse(QCoreApplication::translate("SlopStudioModelBake", "Shading a skin needs the skin, a baked map and a strength of 0 to 1."));
	}
	const QImage shade = (map.size() == skin.size() ? map : map.scaled(skin.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation))
							 .convertToFormat(QImage::Format_ARGB32);
	const auto factor = [&](int x, int y) {
		const QRgb texel = reinterpret_cast<const QRgb*>(shade.constScanLine(y))[x];
		const double value = (qRed(texel) + qGreen(texel) + qBlue(texel)) / (3.0 * 255.0);
		return 1.0 - strength + strength * value;
	};
	const auto scale = [](QRgb colour, double amount) {
		return qRgba(int(std::lround(qRed(colour) * amount)), int(std::lround(qGreen(colour) * amount)), int(std::lround(qBlue(colour) * amount)),
			qAlpha(colour));
	};
	if (skin.format() != QImage::Format_Indexed8) {
		QImage shaded = skin.convertToFormat(QImage::Format_ARGB32);
		for (int y = 0; y < shaded.height(); ++y) {
			auto* line = reinterpret_cast<QRgb*>(shaded.scanLine(y));
			for (int x = 0; x < shaded.width(); ++x) {
				line[x] = scale(line[x], factor(x, y));
			}
		}
		*result = shaded;
		return true;
	}
	const QVector<QRgb> table = skin.colorTable();
	const int usable = fullbrightStart > 0 ? std::min<int>(fullbrightStart, int(table.size())) : int(table.size());
	if (usable <= 0) {
		return refuse(QCoreApplication::translate("SlopStudioModelBake", "The indexed skin has no palette entries to shade with."));
	}
	QHash<QRgb, int> nearest;
	const auto closest = [&](QRgb colour) {
		const auto known = nearest.constFind(colour);
		if (known != nearest.cend()) {
			return known.value();
		}
		int best = 0;
		long long bestDistance = -1;
		for (int i = 0; i < usable; ++i) {
			const long long dr = qRed(table.at(i)) - qRed(colour), dg = qGreen(table.at(i)) - qGreen(colour), db = qBlue(table.at(i)) - qBlue(colour);
			const long long distance = dr * dr + dg * dg + db * db;
			if (bestDistance < 0 || distance < bestDistance) {
				bestDistance = distance;
				best = i;
			}
		}
		nearest.insert(colour, best);
		return best;
	};
	QImage shaded = skin;
	for (int y = 0; y < shaded.height(); ++y) {
		uchar* line = shaded.scanLine(y);
		for (int x = 0; x < shaded.width(); ++x) {
			const int index = line[x];
			if (index >= usable || index >= table.size()) {
				continue;
			}
			line[x] = uchar(closest(scale(table.at(index), factor(x, y))));
		}
	}
	*result = shaded;
	return true;
}

QString modelBakeCompanionPath(const QString& imagePath, ModelBakeType type)
{
	const int slash = int(imagePath.lastIndexOf(QLatin1Char('/')));
	const int dot = int(imagePath.lastIndexOf(QLatin1Char('.')));
	const QString base = dot > slash ? imagePath.left(dot) : imagePath;
	const QString suffix = type == ModelBakeType::TangentNormal ? QStringLiteral("_local")
		: type == ModelBakeType::ObjectNormal				   ? QStringLiteral("_objnormal")
		: type == ModelBakeType::Lighting					   ? QStringLiteral("_light")
															   : QStringLiteral("_ao");
	return base + suffix + QStringLiteral(".tga");
}

} // namespace slopstudio
