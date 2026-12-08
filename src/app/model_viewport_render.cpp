// The model viewport's GPU frames.
//
// A render worker turns its value snapshot into a GpuFrame for the active
// backend (core/render_device.h): world-space geometry for the current pose,
// uploaded once and reused while only the camera moves; per-corner selection
// flags; and the camera as a matrix in the canonical clip space. Filled
// modes draw opaque fragments with depth testing, then peel translucent skin
// texels front to back in up to four layers and composite them in depth
// order. Wireframe draws every visible edge once as an antialiased stroke,
// with a depth-tested id pass beneath it for picking; with polygon edges on,
// fan diagonals are left out of it and of the edge overlay. Face shading,
// distance fog towards the background colour (from the eye, or in
// orthographic views from the front of the geometry) and a grid on marked
// triangles are uniforms and one corner bit. Every frame reads back
// the colour image and the triangle under each pixel, which is what picking,
// orbit pivots and vertex visibility use.

#include "app/model_viewport_p.h"

#include "core/level_camera_render.h"
#include "core/map_preview_mesh.h"
#include "core/model_pose.h"
#include "core/render_device.h"
#include "core/render_shaders.h"

#include <QCoreApplication>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QVector>

#include <atomic>
#include <cstring>
#include <limits>

namespace slopstudio {

using namespace model_viewport_detail;

namespace {

constexpr int kCornerBytes = 44;
constexpr int kWireEdgeBytes = 56;
constexpr int kTranslucentLayers = 4;
// Images larger than this are reduced before upload; idTech skins and
// textures are far smaller, and every device takes this size.
constexpr int kMaximumSkinSide = 4096;

struct SurfaceUniformBlock {
	float viewProjection[16];
	float cameraEye[4];
	float light[4];
	float hatchColor[4];
	float edgeColor[4];
	float hoverColor[4];
	float selectionColor[4];
	float highlightColor[4];
	float params[4];
	qint32 iparams[4];
	float view[4];
	float fogColor[4];
	float gridParams[4];
};
static_assert(sizeof(SurfaceUniformBlock) == 256, "ModelSurface std140 UBO size");

struct WireCulledUniformBlock {
	float viewProjection[16];
	float viewport[4];
	float wireColor[4];
	float selectionColor[4];
	float widths[4];
	float cameraEye[4];
	float cullParams[4];
};
static_assert(sizeof(WireCulledUniformBlock) == 160, "ModelWireCulled std140 UBO size");

std::atomic<quint64> nextUploadKey {1};

// `image` reduced to fit `limit` on each side. Reductions are kept for every
// viewport's workers, so a reduced skin or glow keeps one image, and with it
// one texture key, for as long as it is shown, rather than being filtered
// and uploaded again on every frame.
QImage reducedForUpload(const QImage& image, int limit)
{
	struct Reduction {
		qint64 source = 0;
		int limit = 0;
		QImage image;
	};
	// Each reduction is at most kMaximumSkinSide square: a few are plenty.
	constexpr qsizetype kKept = 8;
	static QMutex mutex;
	static QVector<Reduction> kept;
	const qint64 source = image.cacheKey();
	{
		const QMutexLocker lock(&mutex);
		for (const Reduction& reduction : std::as_const(kept)) {
			if (reduction.source == source && reduction.limit == limit) {
				return reduction.image;
			}
		}
	}
	const QImage reduced = image.scaled(std::min(image.width(), limit), std::min(image.height(), limit), Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);
	const QMutexLocker lock(&mutex);
	for (const Reduction& reduction : std::as_const(kept)) {
		if (reduction.source == source && reduction.limit == limit) {
			return reduction.image;
		}
	}
	kept.prepend({source, limit, reduced});
	if (kept.size() > kKept) {
		kept.removeLast();
	}
	return reduced;
}

using Matrix = std::array<std::array<double, 4>, 4>;

void appendMatrix(QByteArray* bytes, const Matrix& matrix)
{
	// std140 mat4: four column vectors.
	for (int column = 0; column < 4; ++column) {
		for (int row = 0; row < 4; ++row) {
			const float value = static_cast<float>(matrix[size_t(row)][size_t(column)]);
			bytes->append(reinterpret_cast<const char*>(&value), sizeof(value));
		}
	}
}

void appendVec4(QByteArray* bytes, double x, double y, double z, double w)
{
	const float values[4] = {float(x), float(y), float(z), float(w)};
	bytes->append(reinterpret_cast<const char*>(values), sizeof(values));
}

void appendPremultiplied(QByteArray* bytes, const QColor& color)
{
	const double alpha = color.alphaF();
	appendVec4(bytes, color.redF() * alpha, color.greenF() * alpha, color.blueF() * alpha, alpha);
}

template <typename T>
void put(char* destination, const T& value)
{
	std::memcpy(destination, &value, sizeof(T));
}

bool sameTransform(const ModelTransform& a, const ModelTransform& b)
{
	if (!sameVec(a.translation, b.translation) || !sameVec(a.rotation, b.rotation) || !sameVec(a.scale, b.scale) || !sameVec(a.pivot, b.pivot)
		|| a.basis.world != b.basis.world) {
		return false;
	}
	for (size_t axis = 0; axis < 3; ++axis) {
		if (!sameVec(a.basis.axes[axis], b.basis.axes[axis])) {
			return false;
		}
	}
	return true;
}

// In orthographic views, the depth along the view of the geometry's front:
// fog distances and the far clip count from it.
double orthographicFront(const ModelViewport::RasterWork& work, const ModelViewport::GpuGeometry& geometry)
{
	return dot(geometry.centre, work.camera.eye) + geometry.radius;
}

// The camera as one matrix from world space to canonical clip space,
// reproducing ModelViewport's projection in physical pixels: orthographic
// views scale about the model centre with depth nearness spanning the
// geometry, perspective views divide by distance with the near plane at clip
// w = 1 and an infinite far plane, or the far clip's. Either way a point
// beyond the far clip gets a negative clip z, which both backends clip and
// the CPU checks below repeat.
Matrix viewProjection(const ModelViewport::RasterWork& work, const ModelViewport::GpuGeometry* geometry)
{
	const auto& camera = work.camera;
	const double width = std::max(1, work.size.width());
	const double height = std::max(1, work.size.height());
	const double ratio = work.pixelRatio;
	Matrix m {};
	if (work.perspective) {
		const ModelVec3& p = camera.position;
		const double rightOffset = -dot(camera.right, p);
		const double upOffset = -dot(camera.up, p);
		const double forwardOffset = -dot(camera.forward, p);
		const double sx = 2.0 * ratio * camera.focal / width;
		const double cx = 2.0 * ratio * camera.origin.x() / width - 1.0;
		const double sy = 2.0 * ratio * camera.focal / height;
		const double cy = 2.0 * ratio * camera.origin.y() / height - 1.0;
		const double right[4] = {camera.right.x, camera.right.y, camera.right.z, rightOffset};
		const double up[4] = {camera.up.x, camera.up.y, camera.up.z, upOffset};
		const double forward[4] = {camera.forward.x, camera.forward.y, camera.forward.z, forwardOffset};
		// Reversed depth: z / w is 1 at the near plane and 0 at the far one
		// (core/level_camera_render.h).
		const LevelCameraDepthMapping depth = levelCameraPerspectiveDepth(kNearPlane, work.farClip);
		for (size_t column = 0; column < 4; ++column) {
			m[0][column] = sx * right[column] + cx * forward[column];
			m[1][column] = -sy * up[column] + cy * forward[column];
			m[2][column] = depth.scale * forward[column];
			m[3][column] = forward[column];
		}
		m[2][3] += depth.offset;
		return m;
	}
	const ModelVec3& c = work.center;
	const double scale = camera.scale;
	const double ax = 2.0 * ratio * scale / width;
	const double ay = 2.0 * ratio * scale / height;
	m[0] = {ax * camera.right.x, ax * camera.right.y, ax * camera.right.z, 2.0 * ratio * (camera.origin.x() - scale * dot(camera.right, c)) / width - 1.0};
	m[1] = {-ay * camera.up.x, -ay * camera.up.y, -ay * camera.up.z, 2.0 * ratio * (camera.origin.y() + scale * dot(camera.up, c)) / height - 1.0};
	// Depth toward the viewer, mapped to 0..1 over the geometry's extent.
	double low = -1.0;
	double high = 1.0;
	if (geometry) {
		const double centre = dot(subtract(geometry->centre, c), camera.eye);
		const double reach = geometry->radius * 1.01 + 1.0;
		low = centre - reach;
		high = centre + reach;
		// The far clip: depth 0 that far behind the front of the geometry.
		if (work.farClip > 0.0) {
			low = std::max(low, orthographicFront(work, *geometry) - dot(c, camera.eye) - work.farClip);
		}
	}
	const double span = std::max(high - low, 1.0e-6);
	m[2] = {camera.eye.x / span, camera.eye.y / span, camera.eye.z / span, (-dot(camera.eye, c) - low) / span};
	m[3] = {0.0, 0.0, 0.0, 1.0};
	return m;
}

void writeMatrix(float out[16], const Matrix& matrix)
{
	// std140 mat4: four column vectors.
	int k = 0;
	for (int column = 0; column < 4; ++column) {
		for (int row = 0; row < 4; ++row) {
			out[k++] = static_cast<float>(matrix[size_t(row)][size_t(column)]);
		}
	}
}

void writeVec4(float out[4], double x, double y, double z, double w)
{
	out[0] = float(x);
	out[1] = float(y);
	out[2] = float(z);
	out[3] = float(w);
}

void writeColor(float out[4], const QColor& color)
{
	writeVec4(out, color.redF(), color.greenF(), color.blueF(), color.alphaF());
}

void writePremultiplied(float out[4], const QColor& color)
{
	const double alpha = color.alphaF();
	writeVec4(out, color.redF() * alpha, color.greenF() * alpha, color.blueF() * alpha, alpha);
}

// `fogOrigin`: in orthographic views, the depth along the view of the
// geometry's front, which fog distances count from.
SurfaceUniformBlock buildSurfaceUniformBlock(const ModelViewport::RasterWork& work, const Matrix& matrix, double fogOrigin)
{
	SurfaceUniformBlock block {};
	writeMatrix(block.viewProjection, matrix);
	if (work.perspective) {
		writeVec4(block.cameraEye, work.camera.position.x, work.camera.position.y, work.camera.position.z, 1.0);
	} else {
		writeVec4(block.cameraEye, work.camera.eye.x, work.camera.eye.y, work.camera.eye.z, 0.0);
	}
	writeVec4(block.light, work.camera.light.x, work.camera.light.y, work.camera.light.z, 0.0);
	const QColor& background = work.palette.background;
	writeVec4(block.hatchColor, background.redF(), background.greenF(), background.blueF(), (work.highContrast ? 200 : 110) / 255.0);
	writeColor(block.edgeColor, work.palette.edge);
	writeColor(block.hoverColor, work.palette.hover);
	writeColor(block.selectionColor, work.palette.highlight);
	writeColor(block.highlightColor, work.palette.highlight);
	writeVec4(block.params, work.pixelRatio, work.showEdges ? 1.0 : 0.0, 0.0, 0.0);
	block.iparams[0] = work.hover;
	block.iparams[1] = 0;
	block.iparams[2] = work.backfaceCulling ? 1 : 0;
	block.iparams[3] = 0;
	writeVec4(block.view, work.fogStart, work.fogEnd, work.faceGrid, work.faceShading ? 1.0 : 0.0);
	writeVec4(block.fogColor, background.redF(), background.greenF(), background.blueF(), work.fogStrength);
	const bool skipEdgeDerivatives = !work.showEdges && work.hover < 0 && work.selectedEdges.isEmpty();
	// Subtle hairline face grid aligned with the 2D ortho grid's minor/major/axis
	// rhythm (0.65 physical px in standard mode; wider and stronger in high contrast).
	writeVec4(block.gridParams, work.highContrast ? 0.55 : 0.24, work.highContrast ? 1.4 * work.pixelRatio : 0.65, fogOrigin,
		skipEdgeDerivatives ? 1.0 : 0.0);
	return block;
}

QByteArray surfaceUniformsFrom(const SurfaceUniformBlock& base, bool textured, int pass, bool glow)
{
	SurfaceUniformBlock block = base;
	block.params[2] = textured ? 1.0f : 0.0f;
	block.params[3] = glow ? 1.0f : 0.0f;
	block.iparams[3] = pass;
	return QByteArray(reinterpret_cast<const char*>(&block), sizeof(block));
}

QByteArray compositeUniforms()
{
	QByteArray bytes;
	appendVec4(&bytes, 1.0, 1.0, 1.0, 1.0);
	appendVec4(&bytes, 0.0, 0.0, 0.0, 0.0);
	return bytes;
}

GpuState opaqueState()
{
	GpuState state;
	state.depthTest = true;
	state.depthWrite = true;
	state.depthCompare = GpuCompare::Greater;
	return state;
}

// Premultiplied "under": what is already in the target stays in front.
GpuState underState()
{
	GpuState state;
	state.blend = true;
	state.sourceColor = GpuBlend::OneMinusDestinationAlpha;
	state.destinationColor = GpuBlend::One;
	state.sourceAlpha = GpuBlend::OneMinusDestinationAlpha;
	state.destinationAlpha = GpuBlend::One;
	return state;
}

GpuSampler skinSampler(bool nearest = false)
{
	// The Game preview samples point-wise where the engine does (Quake's
	// software renderer).
	GpuSampler sampler;
	sampler.minFilter = nearest ? GpuFilter::Nearest : GpuFilter::Linear;
	sampler.magFilter = nearest ? GpuFilter::Nearest : GpuFilter::Linear;
	sampler.wrapU = GpuWrap::Repeat;
	sampler.wrapV = GpuWrap::Repeat;
	return sampler;
}

} // namespace

QColor modelSurfaceBaseColor(int surfaceIndex, bool highContrast, bool lightTheme)
{
	if (highContrast) {
		if (lightTheme) {
			// High-contrast dark saturated hues (>= 4.5:1 against white HC Light canvas).
			static const QColor kLightColors[] = {
				QColor(24, 24, 32),
				QColor(0, 51, 170),
				QColor(150, 20, 20),
				QColor(0, 102, 42),
				QColor(115, 30, 150),
				QColor(145, 72, 0),
			};
			const int count = static_cast<int>(sizeof(kLightColors) / sizeof(kLightColors[0]));
			return kLightColors[((surfaceIndex % count) + count) % count];
		}
		// Maximally separated hues at full value; surfaces also carry their name
		// in the hover readout, so colour is never the only distinction.
		static const QColor kColors[] = {
			QColor(255, 255, 255),
			QColor(255, 255, 0),
			QColor(0, 255, 255),
			QColor(255, 0, 255),
			QColor(0, 255, 0),
			QColor(255, 160, 0),
		};
		const int count = static_cast<int>(sizeof(kColors) / sizeof(kColors[0]));
		return kColors[((surfaceIndex % count) + count) % count];
	}
	const int hue = ((surfaceIndex * 47 + 205) % 360 + 360) % 360;
	return QColor::fromHsv(hue, lightTheme ? 105 : 92, lightTheme ? 176 : 214);
}

bool modelSkinHasAlpha(const QImage& image)
{
	if (image.isNull() || !image.hasAlphaChannel()) {
		return false;
	}
	// Animated materials hand the same frames over again and again; an
	// image's cache key changes whenever its pixels do.
	static QMutex mutex;
	static QHash<qint64, bool> known;
	const qint64 key = image.cacheKey();
	{
		const QMutexLocker lock(&mutex);
		const auto found = known.constFind(key);
		if (found != known.cend()) {
			return found.value();
		}
	}
	const QImage scan = image.format() == QImage::Format_ARGB32_Premultiplied || image.format() == QImage::Format_ARGB32
		? image : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	bool translucent = false;
	for (int y = 0; y < scan.height() && !translucent; ++y) {
		const auto* line = reinterpret_cast<const QRgb*>(scan.constScanLine(y));
		for (int x = 0; x < scan.width(); ++x) {
			if (qAlpha(line[x]) != 255) {
				translucent = true;
				break;
			}
		}
	}
	const QMutexLocker lock(&mutex);
	// Bounded: answers for images long gone are only dropped, never wrong.
	if (known.size() >= 4096) {
		known.clear();
	}
	known.insert(key, translucent);
	return translucent;
}

bool ModelViewport::GeometryKey::matchesButTexCoords(const GeometryKey& other) const
{
	GeometryKey same = other;
	same.texCoords = texCoords;
	return matches(same);
}

bool ModelViewport::GeometryKey::matches(const GeometryKey& other) const
{
	if (mesh != other.mesh || texCoords != other.texCoords || frame != other.frame || blendFrame != other.blendFrame || frameBlend != other.frameBlend || textured != other.textured
		|| highContrast != other.highContrast || lightTheme != other.lightTheme || polygonEdges != other.polygonEdges || faceGrid != other.faceGrid || editMoveActive != other.editMoveActive
		|| moving != other.moving || resizing != other.resizing) {
		return false;
	}
	if (editMoveActive
		&& (editSurface != other.editSurface || editTagEmpty != other.editTagEmpty || !sameTransform(editTransform, other.editTransform)
			|| !(editPieces == other.editPieces) || editJoint != other.editJoint || jointDescendants != other.jointDescendants
			|| editSurfaces != other.editSurfaces || editVertices != other.editVertices)) {
		return false;
	}
	if (moving && !sameVec(moveOffset, other.moveOffset)) {
		return false;
	}
	if (resizing && (!(resizeFrom == other.resizeFrom) || !(resizeTo == other.resizeTo) || resizeOrigins != other.resizeOrigins)) {
		return false;
	}
	return !(moving || resizing) || highlightedRevision == other.highlightedRevision;
}

bool ModelViewport::FlagsKey::matches(const FlagsKey& other) const
{
	return mesh == other.mesh && revision == other.revision;
}

std::shared_ptr<const ModelViewport::GpuGeometry> ModelViewport::buildGpuGeometry(const RasterWork& work)
{
	auto geometry = std::make_shared<GpuGeometry>();
	geometry->key = work.geometryKey;
	// Active drags produce one-off frames; mark them transient so they do not
	// churn the GPU VBO cache, while static poses keep reusable cache keys.
	const bool transient = work.editMoveActive || work.moving || work.resizingSelection;
	geometry->cacheKey = transient ? 0 : nextUploadKey.fetch_add(1);
	const int count = static_cast<int>(work.meshTriangles.size());
	geometry->vertices = QByteArray(qsizetype(count) * 3 * kCornerBytes, Qt::Uninitialized);
	geometry->planes.resize(count);
	geometry->valid.resize(count);
	char* output = geometry->vertices.data();
	const int surfaceCount = std::max(1, static_cast<int>(work.mesh.surfaces.size()));
	double low[3] = {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
	double high[3] = {-low[0], -low[1], -low[2]};
	int currentSurface = -1;
	const ModelFrameGeometry* pose = nullptr;
	std::array<quint8, 4> surfaceColor {};
	const auto writeCorner = [&](int triangle, int corner, const ModelVec3& position, QPointF uv, const ModelVec3& normal, float d, quint32 info) {
		char* at = output + (qsizetype(triangle) * 3 + corner) * kCornerBytes;
		const float values[9] = {position.x, position.y, position.z, float(uv.x()), float(uv.y()), normal.x, normal.y, normal.z, d};
		std::memcpy(at, values, sizeof(values));
		std::memcpy(at + 36, surfaceColor.data(), 4);
		put(at + 40, info);
	};
	if (work.polygonEdges) {
		// A map preview adds each polygon as a fan over its own corners, so the
		// only edges two triangles of one surface share are fan diagonals. The
		// triangle list is surface-major, so one table serves each surface.
		geometry->innerEdges.fill(0, count);
		QHash<quint64, qsizetype> firstUse;
		int tableSurface = std::numeric_limits<int>::min();
		for (int index = 0; index < count; ++index) {
			if ((index & 4095) == 0 && work.cancelled.load()) {
				return nullptr;
			}
			const MeshTriangle& source = work.meshTriangles.at(index);
			if (source.surface != tableSurface) {
				firstUse.clear();
				tableSurface = source.surface;
			}
			const int corners[3] = {source.a, source.b, source.c};
			for (int edge = 0; edge < 3; ++edge) {
				// Edge e is opposite corner e.
				const int from = corners[(edge + 1) % 3];
				const int to = corners[(edge + 2) % 3];
				if (from == to) {
					continue;
				}
				const quint64 key = (quint64(quint32(std::min(from, to))) << 32) | quint32(std::max(from, to));
				const auto found = firstUse.constFind(key);
				if (found == firstUse.cend()) {
					firstUse.insert(key, qsizetype(index) * 3 + edge);
					continue;
				}
				geometry->innerEdges[index] |= quint8(1u << edge);
				geometry->innerEdges[*found / 3] |= quint8(1u << (*found % 3));
			}
		}
	}
	for (int index = 0; index < count; ++index) {
		if ((index & 4095) == 0 && work.cancelled.load()) {
			return nullptr;
		}
		const MeshTriangle& source = work.meshTriangles.at(index);
		if (source.surface != currentSurface) {
			currentSurface = source.surface;
			pose = nullptr;
			if (currentSurface >= 0 && currentSurface < work.mesh.surfaces.size()) {
				const ModelSurface& surface = work.mesh.surfaces.at(currentSurface);
				const int frameIndex = std::min(work.frame, static_cast<int>(surface.frames.size()) - 1);
				if (frameIndex >= 0) {
					pose = &surface.frames.at(frameIndex);
				}
			}
			QColor color;
			if (!(currentSurface >= 0 && currentSurface < work.mesh.surfaces.size()
					&& levelEntityBoxColorFromSurfaceName(work.mesh.surfaces.at(currentSurface).name, &color))) {
				color = modelSurfaceBaseColor(std::clamp(currentSurface, 0, surfaceCount - 1), work.highContrast, work.lightTheme);
			}
			surfaceColor = {quint8(color.red()), quint8(color.green()), quint8(color.blue()), 255};
		}
		const auto invalid = [&]() {
			geometry->planes[index] = {0.0f, 0.0f, 0.0f, 0.0f};
			for (int corner = 0; corner < 3; ++corner) {
				writeCorner(index, corner, ModelVec3 {}, QPointF(), ModelVec3 {}, 0.0f, 2u);
			}
		};
		if (!pose) {
			invalid();
			continue;
		}
		const QVector<ModelVec3>& positions = pose->positions;
		if (source.a >= positions.size() || source.b >= positions.size() || source.c >= positions.size()) {
			invalid();
			continue;
		}
		std::array<ModelVec3, 3> p {positions.at(source.a), positions.at(source.b), positions.at(source.c)};
		if (work.frameBlend > 0 || (work.editMoveActive && (source.surface == work.editSurface || work.editSurfaces.contains(source.surface)))) {
			p = {work.vertexPosition(source.surface, source.a), work.vertexPosition(source.surface, source.b), work.vertexPosition(source.surface, source.c)};
		}
		if (!finiteVec(p[0]) || !finiteVec(p[1]) || !finiteVec(p[2])) {
			invalid();
			continue;
		}
		const bool highlighted = index < work.highlighted.size() && work.highlighted.at(index);
		if (work.moving && highlighted) {
			for (ModelVec3& corner : p) {
				corner.x += work.moveOffset.x;
				corner.y += work.moveOffset.y;
				corner.z += work.moveOffset.z;
			}
		}
		if (work.resizingSelection && highlighted) {
			const auto origin = work.resizeOrigins.constFind(index);
			BoxResizePoint translation {};
			if (origin != work.resizeOrigins.constEnd()) {
				const auto moved = resizeBoxPoint(work.resizeFrom, work.resizeTo, *origin);
				for (int axis = 0; axis < 3; ++axis) {
					translation[size_t(axis)] = moved[size_t(axis)] - (*origin)[size_t(axis)];
				}
			}
			for (ModelVec3& corner : p) {
				BoxResizePoint target {corner.x, corner.y, corner.z};
				if (origin == work.resizeOrigins.constEnd()) {
					target = resizeBoxPoint(work.resizeFrom, work.resizeTo, target);
				} else {
					for (int axis = 0; axis < 3; ++axis) {
						target[size_t(axis)] += translation[size_t(axis)];
					}
				}
				corner = vec(target[0], target[1], target[2]);
			}
		}
		ModelVec3 normal = cross(subtract(p[1], p[0]), subtract(p[2], p[0]));
		const double normalLength = std::sqrt(dot(normal, normal));
		if (!std::isfinite(normalLength) || normalLength <= 1e-12) {
			// A zero-area triangle has no facing and no shade.
			invalid();
			continue;
		}
		normal = vec(normal.x / normalLength, normal.y / normalLength, normal.z / normalLength);
		// MDL, MD2 and MD3 all wind their triangles counter-clockwise when seen
		// from outside, but decoded files in the wild are not always consistent.
		// When the format carries vertex normals, they settle the argument.
		const bool transforming = work.editMoveActive && work.editTagEmpty
			&& (source.surface == work.editSurface || work.editSurfaces.contains(source.surface));
		if (pose->normals.size() == positions.size()
			&& (!transforming || work.editSurfaces.contains(source.surface) || work.editVertices.size() == positions.size())) {
			const auto& frames = work.mesh.surfaces[currentSurface].frames;
			const auto normalAt = [&](int vertex) {
				auto vertexNormal = pose->normals.at(vertex);
				if (work.frameBlend > 0 && work.blendFrame < frames.size() && frames[work.blendFrame].positions.size() == positions.size()
					&& frames[work.blendFrame].normals.size() == positions.size()) {
					// Opposing or invalid normals have no unique direction; the
					// geometric face normal decides facing for that pose.
					if (!interpolateModelNormal(vertexNormal, frames[work.blendFrame].normals[vertex], work.frameBlend, &vertexNormal)) {
						vertexNormal = {};
					}
				}
				return transforming ? work.editPieces.applyNormal(work.editTransform, currentSurface, vertex, vertexNormal) : vertexNormal;
			};
			const auto na = normalAt(source.a);
			const auto nb = normalAt(source.b);
			const auto nc = normalAt(source.c);
			const ModelVec3 average = vec(double(na.x) + nb.x + nc.x, double(na.y) + nb.y + nc.y, double(na.z) + nb.z + nc.z);
			if (std::sqrt(dot(average, average)) > 1e-6 && dot(normal, average) < 0.0) {
				normal = vec(-normal.x, -normal.y, -normal.z);
			}
		}
		const auto& coords = work.mesh.surfaces.at(source.surface).texCoords;
		bool uvValid = work.textured && source.a < coords.size() && source.b < coords.size() && source.c < coords.size();
		std::array<QPointF, 3> uv {};
		if (uvValid) {
			const int indices[] = {source.a, source.b, source.c};
			for (int corner = 0; corner < 3; ++corner) {
				const auto& value = coords.at(indices[corner]);
				if (!std::isfinite(value.u) || !std::isfinite(value.v)) {
					uvValid = false;
					break;
				}
				uv[size_t(corner)] = QPointF(value.u, value.v);
			}
		}
		if (!uvValid) {
			uv = {};
		}
		const float d = static_cast<float>(dot(normal, p[0]));
		geometry->planes[index] = {normal.x, normal.y, normal.z, d};
		geometry->valid.setBit(index);
		// Bits 2..4: polygon diagonals, which the edge overlay leaves out.
		const quint32 inner = geometry->innerEdges.isEmpty() ? 0u : quint32(geometry->innerEdges.at(index)) << 2;
		// Bit 5: the face grid is drawn on this triangle.
		const quint32 gridded = index < work.faceGridTriangles.size() && work.faceGridTriangles.testBit(index) ? 32u : 0u;
		for (int corner = 0; corner < 3; ++corner) {
			writeCorner(index, corner, p[size_t(corner)], uv[size_t(corner)], normal, d, (uvValid ? 1u : 0u) | inner | gridded);
			const double values[3] = {p[size_t(corner)].x, p[size_t(corner)].y, p[size_t(corner)].z};
			for (int axis = 0; axis < 3; ++axis) {
				low[axis] = std::min(low[axis], values[axis]);
				high[axis] = std::max(high[axis], values[axis]);
			}
		}
	}
	if (std::isfinite(low[0])) {
		geometry->centre = vec((low[0] + high[0]) * 0.5, (low[1] + high[1]) * 0.5, (low[2] + high[2]) * 0.5);
		geometry->radius = std::max(1.0, 0.5 * std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]));
	}
	for (int index = 0; index < count;) {
		const int runSurface = work.meshTriangles.at(index).surface;
		int end = index + 1;
		while (end < count && work.meshTriangles.at(end).surface == runSurface) {
			++end;
		}
		geometry->runs.append({runSurface, index, end - index});
		index = end;
	}
	return geometry;
}

std::shared_ptr<const ModelViewport::GpuWireGeometry> ModelViewport::buildGpuWireGeometry(const RasterWork& work, const GpuGeometry& geometry)
{
	auto wire = std::make_shared<GpuWireGeometry>();
	wire->source = &geometry;
	wire->cacheKey = geometry.cacheKey != 0 ? nextUploadKey.fetch_add(1) : 0;
	const int count = static_cast<int>(work.meshTriangles.size());
	wire->refs.reserve(count * 2);
	wire->edges.reserve(qsizetype(count) * 2 * kWireEdgeBytes);
	struct PendingEdge {
		GpuWireGeometry::EdgeRef ref;
		std::array<float, 14> record;
	};
	QVector<PendingEdge> surfaceEdges;
	QHash<quint64, int> edgeMap;
	const auto flushSurface = [&]() {
		if (surfaceEdges.isEmpty()) {
			return;
		}
		// Canonicalise edge draw order by (a, b) so shared-corner alpha blending
		// is bit-for-bit invariant to triangle ordering within a surface.
		std::sort(surfaceEdges.begin(), surfaceEdges.end(), [](const PendingEdge& lhs, const PendingEdge& rhs) {
			return lhs.ref.a != rhs.ref.a ? lhs.ref.a < rhs.ref.a : lhs.ref.b < rhs.ref.b;
		});
		const qsizetype baseBytes = wire->edges.size();
		wire->edges.resize(baseBytes + surfaceEdges.size() * kWireEdgeBytes);
		char* dst = wire->edges.data() + baseBytes;
		for (const PendingEdge& item : std::as_const(surfaceEdges)) {
			wire->refs.append(item.ref);
			std::memcpy(dst, item.record.data(), sizeof(item.record));
			dst += kWireEdgeBytes;
		}
		surfaceEdges.clear();
		edgeMap.clear();
	};
	int currentSurface = std::numeric_limits<int>::min();
	for (int index = 0; index < count; ++index) {
		if ((index & 4095) == 0 && work.cancelled.load()) {
			return nullptr;
		}
		if (!geometry.valid.testBit(index)) {
			continue;
		}
		const MeshTriangle& source = work.meshTriangles.at(index);
		if (source.surface != currentSurface) {
			flushSurface();
			currentSurface = source.surface;
		}
		const int vertices[3] = {source.a, source.b, source.c};
		const quint8 inner = geometry.innerEdges.isEmpty() ? quint8(0) : geometry.innerEdges.at(index);
		const auto& plane = geometry.planes.at(index);
		for (int corner = 0; corner < 3; ++corner) {
			const int next = (corner + 1) % 3;
			if ((inner >> ((corner + 2) % 3)) & 1u) {
				continue;
			}
			const int va = std::min(vertices[corner], vertices[next]);
			const int vb = std::max(vertices[corner], vertices[next]);
			const quint64 key = (quint64(quint32(va)) << 32) | quint32(vb);
			const auto found = edgeMap.constFind(key);
			if (found == edgeMap.cend()) {
				const int edgeIndex = static_cast<int>(surfaceEdges.size());
				edgeMap.insert(key, edgeIndex);
				// Canonicalise endpoint order by vertex index so dash phase is invariant to triangle ordering.
				const bool flipped = vertices[corner] > vertices[next];
				const ModelVec3 pa = geometry.corner(index, flipped ? next : corner);
				const ModelVec3 pb = geometry.corner(index, flipped ? corner : next);
				PendingEdge entry {
					{index, -1, source.surface, va, vb},
					{pa.x, pa.y, pa.z, pb.x, pb.y, pb.z, plane[0], plane[1], plane[2], plane[3], 0.0f, 0.0f, 0.0f, 0.0f},
				};
				surfaceEdges.append(entry);
			} else {
				PendingEdge& entry = surfaceEdges[found.value()];
				if (entry.ref.tri1 < 0) {
					entry.ref.tri1 = index;
					std::memcpy(&entry.record[10], plane.data(), sizeof(float) * 4);
				} else {
					// Non-manifold edge shared by 3+ triangles on one surface: open a
					// chained slot for the additional incident faces so the entire mesh
					// stays on the cached GPU wireframe path.
					const int edgeIndex = static_cast<int>(surfaceEdges.size());
					edgeMap.insert(key, edgeIndex);
					const bool flipped = vertices[corner] > vertices[next];
					const ModelVec3 pa = geometry.corner(index, flipped ? next : corner);
					const ModelVec3 pb = geometry.corner(index, flipped ? corner : next);
					PendingEdge extra {
						{index, -1, source.surface, va, vb},
						{pa.x, pa.y, pa.z, pb.x, pb.y, pb.z, plane[0], plane[1], plane[2], plane[3], 0.0f, 0.0f, 0.0f, 0.0f},
					};
					surfaceEdges.append(extra);
				}
			}
		}
	}
	flushSurface();
	return wire;
}

std::shared_ptr<const ModelViewport::GpuWireFlags> ModelViewport::buildGpuWireFlags(const RasterWork& work, const GpuWireGeometry& wire)
{
	auto flags = std::make_shared<GpuWireFlags>();
	flags->wire = &wire;
	flags->key = work.flagsKey;
	flags->cacheKey = nextUploadKey.fetch_add(1);
	const int edgeCount = static_cast<int>(wire.refs.size());
	flags->bytes = QByteArray(qsizetype(edgeCount) * 4, Qt::Uninitialized);
	auto* out = reinterpret_cast<quint32*>(flags->bytes.data());
	const bool anyHighlight = work.highlightCount > 0 || !work.surfaceStrokeTriangles.isEmpty();
	const bool anyExplicit = work.edgeSelectionSurface >= 0 && !work.selectedEdges.isEmpty();
	if (!anyHighlight && !anyExplicit) {
		for (int i = 0; i < edgeCount; ++i) {
			out[i] = wire.refs.at(i).tri1 >= 0 ? (8u | 16u) : 8u;
		}
		return flags;
	}
	const auto isHighlighted = [&](int tri) {
		return (tri < work.highlighted.size() && work.highlighted.at(tri)) || work.surfaceStrokeTriangles.contains(tri);
	};
	QSet<QPair<int, int>> coveredExplicit;
	for (int i = 0; i < edgeCount; ++i) {
		const auto& ref = wire.refs.at(i);
		quint32 f = ref.tri1 >= 0 ? (8u | 16u) : 8u;
		const bool explicitEdge = anyExplicit && ref.surface == work.edgeSelectionSurface && work.selectedEdges.contains({ref.a, ref.b});
		if (explicitEdge) {
			if (!coveredExplicit.contains({ref.a, ref.b})) {
				f |= 4u;
				flags->hasSelected = true;
				coveredExplicit.insert({ref.a, ref.b});
			}
		} else if (anyHighlight) {
			if (isHighlighted(ref.tri0)) {
				f |= 1u;
				flags->hasSelected = true;
			}
			if (ref.tri1 >= 0 && isHighlighted(ref.tri1)) {
				f |= 2u;
				flags->hasSelected = true;
			}
		}
		out[i] = f;
	}
	if (anyExplicit && coveredExplicit.size() < work.selectedEdges.size()) {
		for (const auto& edge : std::as_const(work.selectedEdges)) {
			if (!coveredExplicit.contains(edge)) {
				flags->extraExplicitEdges.append(edge);
			}
		}
	}
	return flags;
}

void ModelViewport::computeTriangleCounts(const RasterWork& work, int* visibleOut, int* culledOut)
{
	int visible = 0;
	int culled = 0;
	if (!work.geometry) {
		if (visibleOut) *visibleOut = 0;
		if (culledOut) *culledOut = 0;
		return;
	}
	const GpuGeometry& geometry = *work.geometry;
	const int count = static_cast<int>(work.meshTriangles.size());
	const Matrix matrix = viewProjection(work, &geometry);
	const bool farClipped = work.farClip > 0.0;
	const auto clipDepth = [&matrix](const ModelVec3& point) {
		return matrix[2][0] * point.x + matrix[2][1] * point.y + matrix[2][2] * point.z + matrix[2][3];
	};
	for (int index = 0; index < count; ++index) {
		if (!geometry.valid.testBit(index)) {
			continue;
		}
		const auto& plane = geometry.planes.at(index);
		const ModelVec3 normal {plane[0], plane[1], plane[2]};
		const double facing = work.perspective ? dot(normal, work.camera.position) - plane[3] : dot(normal, work.camera.eye);
		if (work.backfaceCulling && !(facing > 0.0)) {
			++culled;
			continue;
		}
		if (work.perspective) {
			bool ahead = false;
			for (int corner = 0; corner < 3 && !ahead; ++corner) {
				ahead = dot(subtract(geometry.corner(index, corner), work.camera.position), work.camera.forward) >= kNearPlane;
			}
			if (!ahead) {
				continue;
			}
		}
		if (farClipped) {
			bool within = false;
			for (int corner = 0; corner < 3 && !within; ++corner) {
				within = clipDepth(geometry.corner(index, corner)) >= 0.0;
			}
			if (!within) {
				continue;
			}
		}
		++visible;
	}
	if (visibleOut) *visibleOut = visible;
	if (culledOut) *culledOut = culled;
}

std::shared_ptr<const ModelViewport::GpuFlags> ModelViewport::buildGpuFlags(const RasterWork& work)
{
	auto flags = std::make_shared<GpuFlags>();
	flags->key = work.flagsKey;
	flags->cacheKey = nextUploadKey.fetch_add(1);
	const int count = static_cast<int>(work.meshTriangles.size());
	flags->bytes = QByteArray(qsizetype(count) * 3 * 4, Qt::Uninitialized);
	char* output = flags->bytes.data();
	for (int index = 0; index < count; ++index) {
		const MeshTriangle& source = work.meshTriangles.at(index);
		quint32 flag = (index < work.highlighted.size() && work.highlighted.at(index)) || work.surfaceStrokeTriangles.contains(index) ? 1u : 0u;
		if (source.surface == work.edgeSelectionSurface && !work.selectedEdges.isEmpty()) {
			// Edge e is opposite corner e.
			const QPair<int, int> edges[] = {{source.b, source.c}, {source.c, source.a}, {source.a, source.b}};
			for (int edge = 0; edge < 3; ++edge) {
				const auto key = qMakePair(std::min(edges[edge].first, edges[edge].second), std::max(edges[edge].first, edges[edge].second));
				if (work.selectedEdges.contains(key)) {
					flag |= 4u << edge;
				}
			}
		}
		for (int corner = 0; corner < 3; ++corner) {
			put(output + (qsizetype(index) * 3 + corner) * 4, flag);
		}
	}
	return flags;
}

void ModelViewport::renderGpu(RasterWork& work)
{
	if (work.reuseBase) {
		work.success = true;
		return;
	}
	const int triangleCount = static_cast<int>(work.meshTriangles.size());
	if (!work.geometry && work.texCoordBase && work.texCoordBase->vertices.size() == qsizetype(triangleCount) * 3 * kCornerBytes) {
		// Only previewed texture coordinates changed since the last upload:
		// rewrite those triangles' uvs and uv bits in a copy of its corners
		// rather than rebuilding every corner of the mesh.
		auto patched = std::make_shared<GpuGeometry>(*work.texCoordBase);
		patched->key = work.geometryKey;
		// Active previews churn once per drag tick; once cleared back to the
		// mesh's own UVs, assign a reusable GPU VBO cache key again.
		const bool transient = work.texCoordPreviewActive || work.editMoveActive || work.moving || work.resizingSelection;
		patched->cacheKey = transient ? 0 : nextUploadKey.fetch_add(1);
		char* output = patched->vertices.data();
		for (const int index : std::as_const(work.texCoordTriangles)) {
			if (index < 0 || index >= triangleCount || !patched->valid.testBit(index)) {
				continue;
			}
			const MeshTriangle& source = work.meshTriangles.at(index);
			if (source.surface < 0 || source.surface >= work.mesh.surfaces.size()) {
				continue;
			}
			const auto& coords = work.mesh.surfaces.at(source.surface).texCoords;
			const int indices[] = {source.a, source.b, source.c};
			bool uvValid = work.textured && source.a < coords.size() && source.b < coords.size() && source.c < coords.size();
			for (int corner = 0; uvValid && corner < 3; ++corner) {
				const auto& value = coords.at(indices[corner]);
				uvValid = std::isfinite(value.u) && std::isfinite(value.v);
			}
			for (int corner = 0; corner < 3; ++corner) {
				char* at = output + (qsizetype(index) * 3 + corner) * kCornerBytes;
				const float uv[2] = {uvValid ? coords.at(indices[corner]).u : 0.0f, uvValid ? coords.at(indices[corner]).v : 0.0f};
				std::memcpy(at + 12, uv, sizeof(uv));
				quint32 info = 0;
				std::memcpy(&info, at + 40, sizeof(info));
				put(at + 40, (info & ~1u) | (uvValid ? 1u : 0u));
			}
		}
		work.geometry = patched;
	}
	if (!work.geometry) {
		work.geometry = buildGpuGeometry(work);
	}
	if (!work.flags && work.geometry) {
		work.flags = buildGpuFlags(work);
	}
	if (work.cancelled.load() || !work.geometry || !work.flags) {
		return;
	}
	const GpuGeometry& geometry = *work.geometry;
	const int count = static_cast<int>(work.meshTriangles.size());
	const Matrix matrix = viewProjection(work, &geometry);
	const bool farClipped = work.farClip > 0.0;

	RenderDeviceInfo failure;
	const std::shared_ptr<RenderDevice> device = activeRenderDevice(&failure);
	if (!device) {
		work.error = failure.error;
		work.errorDetail = failure.errorDetail;
		return;
	}
	const RenderDeviceInfo info = device->info();
	work.deviceSummary = slopstudio::renderDeviceSummary(info);
	const int skinLimit = std::max(64, std::min(kMaximumSkinSide, info.maxTextureSize > 0 ? info.maxTextureSize : kMaximumSkinSide));
	// Orthographic views have no eye position: fog counts from the front of
	// the geometry's bounds along the view.
	const double fogOrigin = work.perspective ? 0.0 : orthographicFront(work, geometry);

	GpuFrame frame;
	frame.size = work.size;
	frame.owner = work.renderOwner;
	frame.buffers = {{geometry.vertices, geometry.cacheKey}, {work.flags->bytes, work.flags->cacheKey}};
	const auto addTarget = [&](GpuFormat fmt) {
		const int idx = static_cast<int>(frame.targets.size());
		frame.targets.append({fmt, {}});
		return idx;
	};
	const SurfaceUniformBlock baseUniforms = buildSurfaceUniformBlock(work, matrix, fogOrigin);
	const QByteArray flatUniforms = surfaceUniformsFrom(baseUniforms, false, 0, false);
	const QByteArray texturedOpaqueUniforms = surfaceUniformsFrom(baseUniforms, true, 0, false);
	const QByteArray texturedOpaqueGlowUniforms = surfaceUniformsFrom(baseUniforms, true, 0, true);

	const auto bgClear = [&]() {
		GpuClear clear;
		if (work.opaqueBackground) {
			const QColor& bg = work.palette.background;
			clear.color = {float(bg.redF()), float(bg.greenF()), float(bg.blueF()), 1.0f};
		}
		return clear;
	};

	const auto wireBlendState = []() {
		GpuState state;
		state.blend = true;
		state.sourceColor = GpuBlend::One;
		state.destinationColor = GpuBlend::OneMinusSourceAlpha;
		state.sourceAlpha = GpuBlend::One;
		state.destinationAlpha = GpuBlend::OneMinusSourceAlpha;
		return state;
	};

	// Ground grid and axis lines drawn on the GPU via ModelWire: replaces the
	// ~45 ms software QPainter grid pass and keeps the GPU frame 100% opaque.
	const auto appendBackdropDraws = [&](GpuPass* pass) -> bool {
		if (!work.showGrid && !work.showAxes) {
			return false;
		}
		const auto clipDepth = [&matrix](const ModelVec3& point) {
			return matrix[2][0] * point.x + matrix[2][1] * point.y + matrix[2][2] * point.z + matrix[2][3];
		};
		QByteArray segments;
		const auto appendClipped = [&](ModelVec3 a, ModelVec3 b) -> bool {
			if (farClipped) {
				const double za = clipDepth(a);
				const double zb = clipDepth(b);
				if (za < 0.0 && zb < 0.0) {
					return false;
				}
				if (za < 0.0 || zb < 0.0) {
					ModelVec3& outside = za < 0.0 ? a : b;
					const ModelVec3& inside = za < 0.0 ? b : a;
					const double t = std::min(za, zb) / (std::min(za, zb) - std::max(za, zb));
					outside = vec(outside.x + t * (double(inside.x) - outside.x), outside.y + t * (double(inside.y) - outside.y),
						outside.z + t * (double(inside.z) - outside.z));
				}
			}
			const float values[6] = {a.x, a.y, a.z, b.x, b.y, b.z};
			const quint32 unselected = 0u;
			segments.append(reinterpret_cast<const char*>(values), sizeof(values));
			segments.append(reinterpret_cast<const char*>(&unselected), sizeof(unselected));
			return true;
		};
		struct Batch {
			qint64 byteOffset = 0;
			int instances = 0;
			QColor color;
			double width = 1.0;
		};
		QVector<Batch> batches;
		batches.reserve(5);
		if (work.showGrid && work.gridSpacing > 0.0 && work.gridHalf > 0) {
			const double spacing = work.gridSpacing;
			const int half = work.gridHalf;
			const double minX = static_cast<double>(work.gridBaseX - half) * spacing;
			const double maxX = static_cast<double>(work.gridBaseX + half) * spacing;
			const double minY = static_cast<double>(work.gridBaseY - half) * spacing;
			const double maxY = static_cast<double>(work.gridBaseY + half) * spacing;
			segments.reserve(qsizetype(half * 4 + 8) * 28);
			const double minorWidth = work.highContrast ? 1.2 * work.pixelRatio : 1.0;
			const double majorWidth = work.highContrast ? 1.5 * work.pixelRatio : 1.0;
			const double axisWidth = work.highContrast ? 2.0 * work.pixelRatio : 1.5;
			const qint64 minorOffset = segments.size();
			int minorCount = 0;
			for (int step = -half; step <= half; ++step) {
				const qint64 laneX = work.gridBaseX + step;
				if (laneX != 0 && (std::abs(laneX) % 8) != 0) {
					const double off = static_cast<double>(laneX) * spacing;
					minorCount += appendClipped(vec(off, minY, 0.0), vec(off, maxY, 0.0)) ? 1 : 0;
				}
				const qint64 laneY = work.gridBaseY + step;
				if (laneY != 0 && (std::abs(laneY) % 8) != 0) {
					const double off = static_cast<double>(laneY) * spacing;
					minorCount += appendClipped(vec(minX, off, 0.0), vec(maxX, off, 0.0)) ? 1 : 0;
				}
			}
			if (minorCount > 0) {
				batches.append({minorOffset, minorCount, work.palette.grid, minorWidth});
			}
			const qint64 majorOffset = segments.size();
			int majorCount = 0;
			for (int step = -half; step <= half; ++step) {
				const qint64 laneX = work.gridBaseX + step;
				if (laneX != 0 && (std::abs(laneX) % 8) == 0) {
					const double off = static_cast<double>(laneX) * spacing;
					majorCount += appendClipped(vec(off, minY, 0.0), vec(off, maxY, 0.0)) ? 1 : 0;
				}
				const qint64 laneY = work.gridBaseY + step;
				if (laneY != 0 && (std::abs(laneY) % 8) == 0) {
					const double off = static_cast<double>(laneY) * spacing;
					majorCount += appendClipped(vec(minX, off, 0.0), vec(maxX, off, 0.0)) ? 1 : 0;
				}
			}
			if (majorCount > 0) {
				batches.append({majorOffset, majorCount, work.palette.gridMajor, majorWidth});
			}
			const qint64 axisOffset = segments.size();
			int axisCount = 0;
			if (minX <= 0.0 && maxX >= 0.0) {
				axisCount += appendClipped(vec(0.0, minY, 0.0), vec(0.0, maxY, 0.0)) ? 1 : 0;
			}
			if (minY <= 0.0 && maxY >= 0.0) {
				axisCount += appendClipped(vec(minX, 0.0, 0.0), vec(maxX, 0.0, 0.0)) ? 1 : 0;
			}
			if (axisCount > 0) {
				batches.append({axisOffset, axisCount, work.palette.gridAxis, axisWidth});
			}
		}
		if (work.showAxes && work.axisLength > 0.0) {
			const double len = work.axisLength;
			const std::pair<ModelVec3, QColor> axes[3] = {
				{vec(len, 0.0, 0.0), work.palette.axisX},
				{vec(0.0, len, 0.0), work.palette.axisY},
				{vec(0.0, 0.0, len), work.palette.axisZ},
			};
			for (const auto& [tip, color] : axes) {
				const qint64 off = segments.size();
				if (appendClipped(vec(0.0, 0.0, 0.0), tip)) {
					batches.append({off, 1, color, 1.8 * work.pixelRatio});
				}
			}
		}
		if (batches.isEmpty()) {
			return false;
		}
		const int bufIndex = static_cast<int>(frame.buffers.size());
		frame.buffers.append({segments, 0});
		const GpuState blend = wireBlendState();
		for (const Batch& b : batches) {
			QByteArray ubo;
			ubo.reserve(128);
			appendMatrix(&ubo, matrix);
			appendVec4(&ubo, work.size.width(), work.size.height(), work.perspective ? kNearPlane : -1.0e30, 0.0);
			appendPremultiplied(&ubo, b.color);
			appendPremultiplied(&ubo, b.color);
			appendVec4(&ubo, b.width, b.width, 4.0, 2.0);
			GpuDraw draw;
			draw.program = int(GpuProgram::ModelWire);
			draw.count = 6;
			draw.instances = b.instances;
			draw.vertexBuffers[1] = {bufIndex, b.byteOffset};
			draw.state = blend;
			draw.uniforms = ubo;
			pass->draws.append(draw);
		}
		return true;
	};

	int colorTarget = addTarget(GpuFormat::Rgba8);
	int idsTarget = work.includeIds ? addTarget(GpuFormat::R32Int) : -1;
	int colorResult = colorTarget;

	if (work.wireframe) {
		if (work.includeIds && count > 0) {
			const int depthTarget = addTarget(GpuFormat::Depth32);
			GpuPass idsPass;
			idsPass.colors = {-1, idsTarget, -1, -1};
			idsPass.clear[1].integer = -1;
			idsPass.depth = depthTarget;
			GpuDraw draw;
			draw.program = int(GpuProgram::ModelSurfaceOpaque);
			draw.state = opaqueState();
			draw.vertexBuffers[0] = {0, 0};
			draw.vertexBuffers[1] = {1, 0};
			draw.firstVertex = 0;
			draw.count = count * 3;
			draw.uniforms = flatUniforms;
			idsPass.draws.append(draw);
			frame.passes.append(idsPass);
		}
		GpuPass lines;
		lines.colors = {colorTarget, -1, -1, -1};
		lines.clear[0] = bgClear();
		appendBackdropDraws(&lines);

		const bool canUseCachedWire = !work.moving;
		if (canUseCachedWire) {
			if (!work.wireGeometry || work.wireGeometry->source != work.geometry.get()) {
				work.wireGeometry = buildGpuWireGeometry(work, geometry);
			}
			if (work.cancelled.load() || !work.wireGeometry) {
				return;
			}
		}
		if (canUseCachedWire && work.wireGeometry) {
			if (!work.wireFlags || work.wireFlags->wire != work.wireGeometry.get() || !work.wireFlags->key.matches(work.flagsKey)) {
				work.wireFlags = buildGpuWireFlags(work, *work.wireGeometry);
			}
			const GpuWireGeometry& wire = *work.wireGeometry;
			const GpuWireFlags& wireFlags = *work.wireFlags;
			if (!wire.refs.isEmpty()) {
				const int edgeBuf = static_cast<int>(frame.buffers.size());
				frame.buffers.append({wire.edges, wire.cacheKey});
				const int flagBuf = static_cast<int>(frame.buffers.size());
				frame.buffers.append({wireFlags.bytes, wireFlags.cacheKey});

				WireCulledUniformBlock ubo {};
				writeMatrix(ubo.viewProjection, matrix);
				writeVec4(ubo.viewport, work.size.width(), work.size.height(), work.perspective ? kNearPlane : -1.0e30, 0.0);
				writePremultiplied(ubo.wireColor, work.palette.wire);
				writePremultiplied(ubo.selectionColor, work.palette.highlight);
				writeVec4(ubo.widths, (work.highContrast ? 1.6 : 1.0) * work.pixelRatio, (work.highContrast ? 3.2 : 2.4) * work.pixelRatio, 4.0, 2.0);
				if (work.perspective) {
					writeVec4(ubo.cameraEye, work.camera.position.x, work.camera.position.y, work.camera.position.z, 1.0);
				} else {
					writeVec4(ubo.cameraEye, work.camera.eye.x, work.camera.eye.y, work.camera.eye.z, 0.0);
				}
				writeVec4(ubo.cullParams, work.backfaceCulling ? 1.0 : 0.0, farClipped ? 1.0 : 0.0, 0.0, 0.0);

				GpuDraw baseDraw;
				baseDraw.program = int(GpuProgram::ModelWireCulled);
				baseDraw.count = 6;
				baseDraw.instances = static_cast<int>(wire.refs.size());
				baseDraw.vertexBuffers[0] = {edgeBuf, 0};
				baseDraw.vertexBuffers[1] = {flagBuf, 0};
				baseDraw.state = wireBlendState();
				baseDraw.uniforms = QByteArray(reinterpret_cast<const char*>(&ubo), sizeof(ubo));
				lines.draws.append(baseDraw);

				if (wireFlags.hasSelected) {
					ubo.cullParams[2] = 1.0f;
					GpuDraw selDraw = baseDraw;
					selDraw.uniforms = QByteArray(reinterpret_cast<const char*>(&ubo), sizeof(ubo));
					lines.draws.append(selDraw);
				}
			}
			// Rare explicit selected edges not present on any non-diagonal face edge.
			if (!wireFlags.extraExplicitEdges.isEmpty() && work.edgeSelectionSurface >= 0 && work.edgeSelectionSurface < work.mesh.surfaces.size()) {
				const auto& part = std::as_const(work.mesh).surfaces[work.edgeSelectionSurface];
				const int frameIdx = std::min(work.frame, int(part.frames.size()) - 1);
				if (frameIdx >= 0) {
					const int vertexCount = part.frames[frameIdx].positions.size();
					const auto clipDepth = [&matrix](const ModelVec3& point) {
						return matrix[2][0] * point.x + matrix[2][1] * point.y + matrix[2][2] * point.z + matrix[2][3];
					};
					QByteArray extra;
					extra.reserve(wireFlags.extraExplicitEdges.size() * 28);
					int extraCount = 0;
					for (const auto& edge : wireFlags.extraExplicitEdges) {
						if (edge.first < 0 || edge.first >= vertexCount || edge.second < 0 || edge.second >= vertexCount) {
							continue;
						}
						ModelVec3 pa = work.vertexPosition(work.edgeSelectionSurface, edge.first);
						ModelVec3 pb = work.vertexPosition(work.edgeSelectionSurface, edge.second);
						if (farClipped) {
							const double za = clipDepth(pa);
							const double zb = clipDepth(pb);
							if (za < 0.0 && zb < 0.0) {
								continue;
							}
							if (za < 0.0 || zb < 0.0) {
								ModelVec3& outside = za < 0.0 ? pa : pb;
								const ModelVec3& inside = za < 0.0 ? pb : pa;
								const double t = std::min(za, zb) / (std::min(za, zb) - std::max(za, zb));
								outside = vec(outside.x + t * (double(inside.x) - outside.x), outside.y + t * (double(inside.y) - outside.y),
									outside.z + t * (double(inside.z) - outside.z));
							}
						}
						const float values[6] = {pa.x, pa.y, pa.z, pb.x, pb.y, pb.z};
						const quint32 isSelected = 1u;
						extra.append(reinterpret_cast<const char*>(values), sizeof(values));
						extra.append(reinterpret_cast<const char*>(&isSelected), sizeof(isSelected));
						++extraCount;
					}
					if (extraCount > 0) {
						frame.buffers.append({extra, 0});
						GpuDraw draw;
						draw.program = int(GpuProgram::ModelWire);
						draw.count = 6;
						draw.instances = extraCount;
						draw.vertexBuffers[1] = {static_cast<int>(frame.buffers.size()) - 1, 0};
						draw.state = wireBlendState();
						QByteArray uniforms;
						appendMatrix(&uniforms, matrix);
						appendVec4(&uniforms, work.size.width(), work.size.height(), work.perspective ? kNearPlane : -1.0e30, 0.0);
						appendPremultiplied(&uniforms, work.palette.wire);
						appendPremultiplied(&uniforms, work.palette.highlight);
						appendVec4(&uniforms, (work.highContrast ? 1.6 : 1.0) * work.pixelRatio, (work.highContrast ? 3.2 : 2.4) * work.pixelRatio, 4.0, 2.0);
						draw.uniforms = uniforms;
						lines.draws.append(draw);
					}
				}
			}
		} else {
			// Fallback for active legacy face drags (shared edges split) or non-manifold >2-face edges.
			struct Segment {
				ModelVec3 a, b;
			};
			const auto clipDepth = [&matrix](const ModelVec3& point) {
				return matrix[2][0] * point.x + matrix[2][1] * point.y + matrix[2][2] * point.z + matrix[2][3];
			};
			const auto clipToFar = [&](Segment* segment) {
				if (!farClipped) {
					return true;
				}
				const double za = clipDepth(segment->a);
				const double zb = clipDepth(segment->b);
				if (za < 0.0 && zb < 0.0) {
					return false;
				}
				if (za < 0.0 || zb < 0.0) {
					ModelVec3& outside = za < 0.0 ? segment->a : segment->b;
					const ModelVec3& inside = za < 0.0 ? segment->b : segment->a;
					const double t = std::min(za, zb) / (std::min(za, zb) - std::max(za, zb));
					outside = vec(outside.x + t * (double(inside.x) - outside.x), outside.y + t * (double(inside.y) - outside.y),
						outside.z + t * (double(inside.z) - outside.z));
				}
				return true;
			};
			QVector<Segment> ordinary;
			QVector<Segment> selected;
			QSet<quint64> baseEdges;
			QSet<quint64> highlightedEdges;
			int surface = -1;
			for (int index = 0; index < count; ++index) {
				if ((index & 4095) == 0 && work.cancelled.load()) {
					return;
				}
				if (!geometry.valid.testBit(index)) {
					continue;
				}
				const auto& plane = geometry.planes.at(index);
				const ModelVec3 normal {plane[0], plane[1], plane[2]};
				const double facing = work.perspective ? dot(normal, work.camera.position) - plane[3] : dot(normal, work.camera.eye);
				if (work.backfaceCulling && !(facing > 0.0)) {
					continue;
				}
				if (work.perspective) {
					bool ahead = false;
					for (int corner = 0; corner < 3 && !ahead; ++corner) {
						ahead = dot(subtract(geometry.corner(index, corner), work.camera.position), work.camera.forward) >= kNearPlane;
					}
					if (!ahead) {
						continue;
					}
				}
				if (farClipped) {
					bool within = false;
					for (int corner = 0; corner < 3 && !within; ++corner) {
						within = clipDepth(geometry.corner(index, corner)) >= 0.0;
					}
					if (!within) {
						continue;
					}
				}
				const MeshTriangle& source = work.meshTriangles.at(index);
				if (source.surface != surface) {
					surface = source.surface;
					baseEdges.clear();
					highlightedEdges.clear();
				}
				const bool highlighted = (index < work.highlighted.size() && work.highlighted.at(index)) || work.surfaceStrokeTriangles.contains(index);
				const int vertices[3] = {source.a, source.b, source.c};
				const quint8 inner = geometry.innerEdges.isEmpty() ? quint8(0) : geometry.innerEdges.at(index);
				for (int corner = 0; corner < 3; ++corner) {
					const int next = (corner + 1) % 3;
					if ((inner >> ((corner + 2) % 3)) & 1u) {
						continue;
					}
					const auto edge = qMakePair(std::min(vertices[corner], vertices[next]), std::max(vertices[corner], vertices[next]));
					const quint64 key = (quint64(quint32(edge.first)) << 32) | quint32(edge.second);
					const bool shared = !work.moving;
					Segment segment {geometry.corner(index, corner), geometry.corner(index, next)};
					if (!clipToFar(&segment)) {
						continue;
					}
					if (!shared || !baseEdges.contains(key)) {
						ordinary.append(segment);
						if (shared) {
							baseEdges.insert(key);
						}
					}
					const bool explicitEdge = source.surface == work.edgeSelectionSurface && work.selectedEdges.contains(edge);
					if (highlighted && !explicitEdge && (!shared || !highlightedEdges.contains(key))) {
						selected.append(segment);
						if (shared) {
							highlightedEdges.insert(key);
						}
					}
				}
			}
			if (work.edgeSelectionSurface >= 0 && work.edgeSelectionSurface < work.mesh.surfaces.size()) {
				const auto& part = std::as_const(work.mesh).surfaces[work.edgeSelectionSurface];
				const int frameIdx = std::min(work.frame, int(part.frames.size()) - 1);
				if (frameIdx >= 0) {
					for (const auto& edge : std::as_const(work.selectedEdges)) {
						const int vertexCount = part.frames[frameIdx].positions.size();
						if (edge.first < 0 || edge.first >= vertexCount || edge.second < 0 || edge.second >= vertexCount) {
							continue;
						}
						Segment segment {work.vertexPosition(work.edgeSelectionSurface, edge.first), work.vertexPosition(work.edgeSelectionSurface, edge.second)};
						if (clipToFar(&segment)) {
							selected.append(segment);
						}
					}
				}
			}
			QByteArray instances;
			instances.reserve((ordinary.size() + selected.size()) * 28);
			const auto appendSegment = [&](const Segment& segment, quint32 isSelected) {
				const float values[6] = {segment.a.x, segment.a.y, segment.a.z, segment.b.x, segment.b.y, segment.b.z};
				instances.append(reinterpret_cast<const char*>(values), sizeof(values));
				instances.append(reinterpret_cast<const char*>(&isSelected), sizeof(isSelected));
			};
			for (const Segment& segment : std::as_const(ordinary)) {
				appendSegment(segment, 0u);
			}
			for (const Segment& segment : std::as_const(selected)) {
				appendSegment(segment, 1u);
			}
			if (!instances.isEmpty()) {
				frame.buffers.append({instances, 0});
				GpuDraw draw;
				draw.program = int(GpuProgram::ModelWire);
				draw.count = 6;
				draw.instances = static_cast<int>(ordinary.size() + selected.size());
				draw.vertexBuffers[1] = {static_cast<int>(frame.buffers.size()) - 1, 0};
				draw.state = wireBlendState();
				QByteArray uniforms;
				appendMatrix(&uniforms, matrix);
				appendVec4(&uniforms, work.size.width(), work.size.height(), work.perspective ? kNearPlane : -1.0e30, 0.0);
				appendPremultiplied(&uniforms, work.palette.wire);
				appendPremultiplied(&uniforms, work.palette.highlight);
				appendVec4(&uniforms, (work.highContrast ? 1.6 : 1.0) * work.pixelRatio, (work.highContrast ? 3.2 : 2.4) * work.pixelRatio, 4.0, 2.0);
				draw.uniforms = uniforms;
				lines.draws.append(draw);
			}
		}
		frame.passes.append(lines);
	} else {
		QHash<qint64, int> textureIndex;
		const auto textureFor = [&](int surfaceIndex, bool* alpha) {
			*alpha = false;
			if (!work.textured) {
				return -1;
			}
			const auto found = work.surfaceSkins.constFind(surfaceIndex);
			const QImage& image = found == work.surfaceSkins.cend() ? work.skin : found.value();
			if (image.isNull()) {
				return -1;
			}
			*alpha = found == work.surfaceSkins.cend() ? work.skinHasAlpha : work.surfaceSkinAlpha.contains(surfaceIndex);
			const auto known = textureIndex.constFind(image.cacheKey());
			if (known != textureIndex.cend()) {
				return known.value();
			}
			GpuTextureData texture;
			const QImage upload = image.width() > skinLimit || image.height() > skinLimit ? reducedForUpload(image, skinLimit) : image;
			texture.levels = {upload};
			texture.cacheKey = quint64(upload.cacheKey());
			const int index = static_cast<int>(frame.textures.size());
			frame.textures.append(texture);
			textureIndex.insert(image.cacheKey(), index);
			return index;
		};
		const auto glowFor = [&](int surfaceIndex) {
			const auto found = work.surfaceGlows.constFind(surfaceIndex);
			if (!work.textured || found == work.surfaceGlows.cend() || found->isNull()) {
				return -1;
			}
			const auto known = textureIndex.constFind(found->cacheKey());
			if (known != textureIndex.cend()) {
				return known.value();
			}
			GpuTextureData texture;
			const QImage upload = found->width() > skinLimit || found->height() > skinLimit ? reducedForUpload(*found, skinLimit) : *found;
			texture.levels = {upload};
			texture.cacheKey = quint64(upload.cacheKey());
			const int index = static_cast<int>(frame.textures.size());
			frame.textures.append(texture);
			textureIndex.insert(found->cacheKey(), index);
			return index;
		};
		struct Run {
			int first = 0;
			int count = 0;
			int texture = -1;
			int glow = -1;
			bool alpha = false;
		};
		QVector<Run> runs;
		runs.reserve(geometry.runs.size());
		bool translucent = false;
		for (const auto& span : geometry.runs) {
			Run run;
			run.first = span.first;
			run.count = span.count;
			run.texture = textureFor(span.surface, &run.alpha);
			run.glow = run.texture >= 0 ? glowFor(span.surface) : -1;
			if (run.texture >= 0 && run.alpha) {
				translucent = true;
			}
			// Coalesce contiguous runs with identical shader/texture bindings.
			if (!runs.isEmpty() && runs.last().first + runs.last().count == run.first && runs.last().texture == run.texture
				&& runs.last().glow == run.glow && runs.last().alpha == run.alpha) {
				runs.last().count += run.count;
			} else {
				runs.append(run);
			}
		}

		const int opaqueDepthTarget = translucent ? addTarget(GpuFormat::R32Float) : -1;
		const int depthTarget = addTarget(GpuFormat::Depth32);
		const GpuSampler sampler = skinSampler(work.nearestSkins);
		const QByteArray peel1Uniforms = translucent ? surfaceUniformsFrom(baseUniforms, true, 1, false) : QByteArray();
		const QByteArray peel1GlowUniforms = translucent ? surfaceUniformsFrom(baseUniforms, true, 1, true) : QByteArray();
		const QByteArray peel2Uniforms = translucent ? surfaceUniformsFrom(baseUniforms, true, 2, false) : QByteArray();
		const QByteArray peel2GlowUniforms = translucent ? surfaceUniformsFrom(baseUniforms, true, 2, true) : QByteArray();

		const auto surfaceDraw = [&](const Run& run, int pass, int nearTexture, int previousTexture) {
			GpuDraw draw;
			const bool useOpaqueFastPath = pass == 0 && !(run.texture >= 0 && run.alpha);
			draw.program = int(useOpaqueFastPath ? GpuProgram::ModelSurfaceOpaque : GpuProgram::ModelSurface);
			draw.state = opaqueState();
			draw.vertexBuffers[0] = {0, 0};
			draw.vertexBuffers[1] = {1, 0};
			draw.firstVertex = run.first * 3;
			draw.count = run.count * 3;
			if (pass == 0) {
				draw.uniforms = run.texture < 0 ? flatUniforms : (run.glow >= 0 ? texturedOpaqueGlowUniforms : texturedOpaqueUniforms);
			} else if (pass == 1) {
				draw.uniforms = run.glow >= 0 ? peel1GlowUniforms : peel1Uniforms;
			} else {
				draw.uniforms = run.glow >= 0 ? peel2GlowUniforms : peel2Uniforms;
			}
			if (run.texture >= 0) {
				draw.textures[0] = GpuTextureRef::texture(run.texture, sampler);
			}
			if (useOpaqueFastPath) {
				if (run.glow >= 0) {
					draw.textures[1] = GpuTextureRef::texture(run.glow, sampler);
				}
			} else {
				if (nearTexture >= 0) {
					draw.textures[1] = GpuTextureRef::target(nearTexture);
				}
				if (previousTexture >= 0) {
					draw.textures[2] = GpuTextureRef::target(previousTexture);
				}
				if (run.glow >= 0) {
					draw.textures[3] = GpuTextureRef::texture(run.glow, sampler);
				}
			}
			return draw;
		};

		GpuPass backdrop;
		backdrop.colors = {colorTarget, -1, -1, -1};
		backdrop.clear[0] = bgClear();
		const bool hasBackdropPass = appendBackdropDraws(&backdrop);

		GpuPass opaque;
		opaque.colors = {colorTarget, idsTarget, opaqueDepthTarget, -1};
		if (hasBackdropPass) {
			opaque.colorLoad[0] = GpuLoad::Load;
		} else {
			opaque.clear[0] = bgClear();
		}
		opaque.clear[1].integer = -1;
		opaque.depth = depthTarget;
		opaque.draws.reserve(runs.size());
		for (const Run& run : std::as_const(runs)) {
			opaque.draws.append(surfaceDraw(run, 0, -1, -1));
		}
		frame.passes.clear();
		if (hasBackdropPass) {
			frame.passes.append(backdrop);
		}
		frame.passes.append(opaque);
		if (translucent) {
			const int layerColor = addTarget(GpuFormat::Rgba8);
			const int layerDepthA = addTarget(GpuFormat::R32Float);
			const int layerDepthB = addTarget(GpuFormat::R32Float);
			const int accumulated = addTarget(GpuFormat::Rgba8);
			const QByteArray compUbo = compositeUniforms();
			for (int layer = 0; layer < kTranslucentLayers; ++layer) {
				const int layerDepth = layer % 2 == 0 ? layerDepthA : layerDepthB;
				const int previousDepth = layer % 2 == 0 ? layerDepthB : layerDepthA;
				GpuPass peel;
				peel.colors = {layerColor, layer == 0 ? idsTarget : -1, layerDepth, -1};
				peel.colorLoad = {GpuLoad::Clear, GpuLoad::Load, GpuLoad::Clear, GpuLoad::Clear};
				peel.depth = depthTarget;
				for (const Run& run : std::as_const(runs)) {
					if (run.texture >= 0 && run.alpha) {
						peel.draws.append(surfaceDraw(run, layer == 0 ? 1 : 2, opaqueDepthTarget, layer == 0 ? -1 : previousDepth));
					}
				}
				GpuDraw under;
				under.program = int(GpuProgram::Composite);
				under.count = 3;
				under.state = underState();
				under.uniforms = compUbo;
				under.textures[0] = GpuTextureRef::target(layerColor);
				GpuPass accumulate;
				accumulate.colors = {accumulated, -1, -1, -1};
				accumulate.colorLoad[0] = layer == 0 ? GpuLoad::Clear : GpuLoad::Load;
				accumulate.draws = {under};
				frame.passes.append(peel);
				frame.passes.append(accumulate);
			}
			GpuDraw opaqueUnder;
			opaqueUnder.program = int(GpuProgram::Composite);
			opaqueUnder.count = 3;
			opaqueUnder.state = underState();
			opaqueUnder.uniforms = compUbo;
			opaqueUnder.textures[0] = GpuTextureRef::target(colorTarget);
			GpuPass finish;
			finish.colors = {accumulated, -1, -1, -1};
			finish.colorLoad[0] = GpuLoad::Load;
			finish.draws = {opaqueUnder};
			frame.passes.append(finish);
			colorResult = accumulated;
		}
	}
	frame.readbacks.append(colorResult);
	if (idsTarget >= 0) {
		frame.readbacks.append(idsTarget);
	}
	GpuFrameResult result = device->render(frame, &work.cancelled);
	if (result.cancelled || work.cancelled.load()) {
		return;
	}
	if (!result.success) {
		work.error = result.error;
		work.errorDetail = result.errorDetail;
		return;
	}
	GpuReadback* color = result.readback(colorResult);
	GpuReadback* ids = idsTarget >= 0 ? result.readback(idsTarget) : nullptr;
	if (!color || (idsTarget >= 0 && !ids)) {
		work.error = QCoreApplication::translate("SlopStudioRendering", "The graphics device did not return this view's image.");
		return;
	}
	work.result.image = color->takeImage(QImage::Format_ARGB32_Premultiplied);
	work.result.image.setDevicePixelRatio(work.pixelRatio);
	work.result.opaqueBackground = work.opaqueBackground;
	work.result.hasGpuBackdrop = true;
	if (ids) {
		work.result.sourceBytes = std::move(ids->bytes);
	} else {
		work.result.sourceBytes.clear();
	}
	work.result.pixelRatio = work.pixelRatio;
	const qsizetype expectedPixels = qsizetype(work.size.width()) * work.size.height();
	work.success = !work.result.image.isNull() && (!work.includeIds || work.result.sourceCount() == expectedPixels);
}

bool ModelViewport::renderIdsOnly(const RasterWork& work, QByteArray* sourceBytesOut, const std::atomic_bool* cancelled)
{
	if (!sourceBytesOut || !work.geometry || !work.flags || work.size.isEmpty()) {
		return false;
	}
	RenderDeviceInfo failure;
	const std::shared_ptr<RenderDevice> device = activeRenderDevice(&failure);
	if (!device) {
		return false;
	}
	const RenderDeviceInfo info = device->info();
	const int skinLimit = std::max(64, std::min(kMaximumSkinSide, info.maxTextureSize > 0 ? info.maxTextureSize : kMaximumSkinSide));
	const GpuGeometry& geometry = *work.geometry;
	const int count = static_cast<int>(work.meshTriangles.size());
	const Matrix matrix = viewProjection(work, &geometry);
	const double fogOrigin = work.perspective ? 0.0 : orthographicFront(work, geometry);

	GpuFrame frame;
	frame.size = work.size;
	frame.owner = work.renderOwner;
	frame.buffers = {{geometry.vertices, geometry.cacheKey}, {work.flags->bytes, work.flags->cacheKey}};
	const auto addTarget = [&](GpuFormat fmt) {
		const int idx = static_cast<int>(frame.targets.size());
		frame.targets.append({fmt, {}});
		return idx;
	};
	const int idsTarget = addTarget(GpuFormat::R32Int);
	const int depthTarget = addTarget(GpuFormat::Depth32);
	const SurfaceUniformBlock baseUniforms = buildSurfaceUniformBlock(work, matrix, fogOrigin);
	const QByteArray flatUniforms = surfaceUniformsFrom(baseUniforms, false, 0, false);

	bool translucent = false;
	struct Run {
		int first = 0;
		int count = 0;
		int texture = -1;
		bool alpha = false;
	};
	QVector<Run> runs;
	if (!work.wireframe && work.textured) {
		QHash<qint64, int> textureIndex;
		for (const auto& span : geometry.runs) {
			const auto found = work.surfaceSkins.constFind(span.surface);
			const QImage& image = found == work.surfaceSkins.cend() ? work.skin : found.value();
			const bool alpha = !image.isNull() && (found == work.surfaceSkins.cend() ? work.skinHasAlpha : work.surfaceSkinAlpha.contains(span.surface));
			int texIdx = -1;
			if (alpha) {
				translucent = true;
				const auto known = textureIndex.constFind(image.cacheKey());
				if (known != textureIndex.cend()) {
					texIdx = known.value();
				} else {
					GpuTextureData texture;
					const QImage upload = image.width() > skinLimit || image.height() > skinLimit ? reducedForUpload(image, skinLimit) : image;
					texture.levels = {upload};
					texture.cacheKey = quint64(upload.cacheKey());
					texIdx = static_cast<int>(frame.textures.size());
					frame.textures.append(texture);
					textureIndex.insert(image.cacheKey(), texIdx);
				}
			}
			if (!runs.isEmpty() && runs.last().first + runs.last().count == span.first && runs.last().texture == texIdx && runs.last().alpha == alpha) {
				runs.last().count += span.count;
			} else {
				runs.append({span.first, span.count, texIdx, alpha});
			}
		}
	}

	if (!translucent) {
		GpuPass pass;
		pass.colors = {-1, idsTarget, -1, -1};
		pass.clear[1].integer = -1;
		pass.depth = depthTarget;
		if (count > 0) {
			GpuDraw draw;
			draw.program = int(GpuProgram::ModelSurfaceOpaque);
			draw.state = opaqueState();
			draw.vertexBuffers[0] = {0, 0};
			draw.vertexBuffers[1] = {1, 0};
			draw.firstVertex = 0;
			draw.count = count * 3;
			draw.uniforms = flatUniforms;
			pass.draws.append(draw);
		}
		frame.passes.append(pass);
	} else {
		const int opaqueDepthTarget = addTarget(GpuFormat::R32Float);
		const GpuSampler sampler = skinSampler(work.nearestSkins);
		const QByteArray texOpaqueUbo = surfaceUniformsFrom(baseUniforms, true, 0, false);
		const QByteArray peel1Ubo = surfaceUniformsFrom(baseUniforms, true, 1, false);
		GpuPass opaque;
		opaque.colors = {-1, idsTarget, opaqueDepthTarget, -1};
		opaque.clear[1].integer = -1;
		opaque.depth = depthTarget;
		for (const Run& run : std::as_const(runs)) {
			GpuDraw draw;
			draw.program = int(run.alpha ? GpuProgram::ModelSurface : GpuProgram::ModelSurfaceOpaque);
			draw.state = opaqueState();
			draw.vertexBuffers[0] = {0, 0};
			draw.vertexBuffers[1] = {1, 0};
			draw.firstVertex = run.first * 3;
			draw.count = run.count * 3;
			draw.uniforms = run.alpha ? texOpaqueUbo : flatUniforms;
			if (run.alpha && run.texture >= 0) {
				draw.textures[0] = GpuTextureRef::texture(run.texture, sampler);
			}
			opaque.draws.append(draw);
		}
		GpuPass peel0;
		peel0.colors = {-1, idsTarget, -1, -1};
		peel0.colorLoad = {GpuLoad::Clear, GpuLoad::Load, GpuLoad::Clear, GpuLoad::Clear};
		peel0.depth = depthTarget;
		for (const Run& run : std::as_const(runs)) {
			if (!run.alpha || run.texture < 0) {
				continue;
			}
			GpuDraw draw;
			draw.program = int(GpuProgram::ModelSurface);
			draw.state = opaqueState();
			draw.vertexBuffers[0] = {0, 0};
			draw.vertexBuffers[1] = {1, 0};
			draw.firstVertex = run.first * 3;
			draw.count = run.count * 3;
			draw.uniforms = peel1Ubo;
			draw.textures[0] = GpuTextureRef::texture(run.texture, sampler);
			draw.textures[1] = GpuTextureRef::target(opaqueDepthTarget);
			peel0.draws.append(draw);
		}
		frame.passes = {opaque, peel0};
	}
	frame.readbacks = {idsTarget};
	GpuFrameResult result = device->render(frame, cancelled);
	if (!result.success || result.cancelled) {
		return false;
	}
	GpuReadback* ids = result.readback(idsTarget);
	if (!ids) {
		return false;
	}
	const qsizetype expectedPixels = qsizetype(work.size.width()) * work.size.height();
	if (ids->bytes.size() / qsizetype(sizeof(int)) != expectedPixels) {
		return false;
	}
	*sourceBytesOut = std::move(ids->bytes);
	return true;
}

QPolygonF ModelViewport::triangleOutline(int triangle) const
{
	QPolygonF outline;
	if (triangle < 0 || triangle >= m_meshTriangles.size()) {
		return outline;
	}
	const MeshTriangle& source = m_meshTriangles.at(triangle);
	if (source.surface < 0 || source.surface >= m_mesh.surfaces.size()) {
		return outline;
	}
	const auto& part = m_mesh.surfaces.at(source.surface);
	if (part.frames.isEmpty()) {
		return outline;
	}
	const int vertexCount = part.frames[std::min(m_frame, int(part.frames.size()) - 1)].positions.size();
	if (source.a >= vertexCount || source.b >= vertexCount || source.c >= vertexCount) {
		return outline;
	}
	const std::array<ModelVec3, 3> corners {editVertexPosition(source.surface, source.a), editVertexPosition(source.surface, source.b),
		editVertexPosition(source.surface, source.c)};
	if (!m_perspective) {
		for (const ModelVec3& corner : corners) {
			outline << projectPoint(m_camera, corner, nullptr);
		}
		return outline;
	}
	// The part in front of the near plane, as the camera sees it.
	for (int corner = 0; corner < 3; ++corner) {
		const int next = (corner + 1) % 3;
		double x[2], y[2], z[2];
		toView(corners[size_t(corner)], &x[0], &y[0], &z[0]);
		toView(corners[size_t(next)], &x[1], &y[1], &z[1]);
		const bool here = z[0] >= kNearPlane;
		const bool there = z[1] >= kNearPlane;
		if (here) {
			outline << fromView(x[0], y[0], z[0]);
		}
		if (here != there) {
			const double t = (kNearPlane - z[0]) / (z[1] - z[0]);
			outline << fromView(x[0] + t * (x[1] - x[0]), y[0] + t * (y[1] - y[0]), kNearPlane);
		}
	}
	return outline.size() >= 3 ? outline : QPolygonF();
}

} // namespace slopstudio
