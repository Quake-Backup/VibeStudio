#include "core/fx_render.h"

#include "core/extra_image.h"
#include "core/idtech4_decls.h"
#include "core/idtech_image.h"
#include "core/material_lookup.h"
#include "core/package_archive.h"
#include "core/render_device.h"
#include "core/render_shaders.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMatrix4x4>
#include <QPainter>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>

namespace slopstudio {

namespace {

constexpr double kPi = std::numbers::pi;

struct FxVertex {
	float px, py, pz;
	float nx, ny, nz;
	float u, v;
	float r, g, b, a;
};
static_assert(sizeof(FxVertex) == 48);

struct FxUniforms {
	float viewProjection[16];
	float eye[4];
	float lightPos[4][4];
	float lightColor[4][4];
	qint32 mode[4];
	float params[3][4];
};
static_assert(sizeof(FxUniforms) == 272);

struct WireInstance {
	float sx, sy, sz;
	float ex, ey, ez;
	quint32 selected;
};
static_assert(sizeof(WireInstance) == 28);

struct WireUniforms {
	float viewProjection[16];
	float viewport[4];
	float wireColor[4];
	float selectionColor[4];
	float widths[4];
};
static_assert(sizeof(WireUniforms) == 128);

struct CompositeUniforms {
	float multiply[4];
	float add[4];
};
static_assert(sizeof(CompositeUniforms) == 32);

quint64 fxRenderCacheOwner()
{
	static const quint64 owner = newRenderCacheOwner();
	return owner;
}

void writeMatrix(float out[16], const QMatrix4x4& m)
{
	const float* data = m.constData();
	std::memcpy(out, data, 16 * sizeof(float));
}

QMatrix4x4 buildCanonicalViewProjection(const QVector3D& eye, const QVector3D& target, float fovDeg, float aspect,
	QVector3D* outForward, QVector3D* outRight, QVector3D* outUp)
{
	QVector3D fwd = (target - eye);
	if (fwd.lengthSquared() < 1e-6f) {
		fwd = {0.0f, 1.0f, 0.0f};
	} else {
		fwd.normalize();
	}
	QVector3D worldUp(0.0f, 0.0f, 1.0f);
	if (std::abs(QVector3D::dotProduct(fwd, worldUp)) > 0.99f) {
		worldUp = {0.0f, 1.0f, 0.0f};
	}
	const QVector3D right = QVector3D::crossProduct(fwd, worldUp).normalized();
	const QVector3D up = QVector3D::crossProduct(right, fwd).normalized();

	if (outForward) {
		*outForward = fwd;
	}
	if (outRight) {
		*outRight = right;
	}
	if (outUp) {
		*outUp = up;
	}

	// View matrix (world -> camera: x right, y up, z forward).
	QMatrix4x4 view;
	view.setToIdentity();
	view.setRow(0, QVector4D(right.x(), right.y(), right.z(), -QVector3D::dotProduct(right, eye)));
	view.setRow(1, QVector4D(up.x(), up.y(), up.z(), -QVector3D::dotProduct(up, eye)));
	view.setRow(2, QVector4D(fwd.x(), fwd.y(), fwd.z(), -QVector3D::dotProduct(fwd, eye)));
	view.setRow(3, QVector4D(0.0f, 0.0f, 0.0f, 1.0f));

	// Canonical SlopStudio clip space: x right [-1..1], y DOWN [-1..1], depth [0..1] (near=0, far=1).
	const float nearPlane = 1.0f;
	const float farPlane = 4096.0f;
	const float f = 1.0f / std::tan(fovDeg * static_cast<float>(kPi) / 360.0f);
	QMatrix4x4 proj;
	proj.fill(0.0f);
	proj(0, 0) = f / std::max(0.01f, aspect);
	proj(1, 1) = -f; // y down so top of screen is -1
	proj(2, 2) = farPlane / (farPlane - nearPlane);
	proj(2, 3) = -(farPlane * nearPlane) / (farPlane - nearPlane);
	proj(3, 2) = 1.0f;

	return proj * view;
}

void pushQuad(QVector<FxVertex>& verts, const QVector3D& p0, const QVector3D& p1, const QVector3D& p2, const QVector3D& p3,
	const QVector3D& normal, const QRectF& uv, const FxColor& c0, const FxColor& c1)
{
	const float u0 = static_cast<float>(uv.left());
	const float v0 = static_cast<float>(uv.top());
	const float u1 = static_cast<float>(uv.right());
	const float v1 = static_cast<float>(uv.bottom());
	const FxVertex a {p0.x(), p0.y(), p0.z(), normal.x(), normal.y(), normal.z(), u0, v0, c0.r, c0.g, c0.b, c0.a};
	const FxVertex b {p1.x(), p1.y(), p1.z(), normal.x(), normal.y(), normal.z(), u1, v0, c1.r, c1.g, c1.b, c1.a};
	const FxVertex c {p2.x(), p2.y(), p2.z(), normal.x(), normal.y(), normal.z(), u1, v1, c1.r, c1.g, c1.b, c1.a};
	const FxVertex d {p3.x(), p3.y(), p3.z(), normal.x(), normal.y(), normal.z(), u0, v1, c0.r, c0.g, c0.b, c0.a};
	verts.push_back(a);
	verts.push_back(b);
	verts.push_back(c);
	verts.push_back(a);
	verts.push_back(c);
	verts.push_back(d);
}

void pushBoxMesh(QVector<FxVertex>& verts, const QVector3D& center, const QVector3D& halfExtents, const QVector3D& rotDeg, const FxColor& col)
{
	QMatrix4x4 xf;
	xf.translate(center);
	xf.rotate(rotDeg.z(), 0.0f, 0.0f, 1.0f);
	xf.rotate(rotDeg.y(), 0.0f, 1.0f, 0.0f);
	xf.rotate(rotDeg.x(), 1.0f, 0.0f, 0.0f);

	const float x = halfExtents.x();
	const float y = halfExtents.y();
	const float z = halfExtents.z();
	struct Face {
		QVector3D n;
		QVector3D corners[4];
	};
	const Face faces[6] = {
		{{0, 0, 1}, {{-x, -y, z}, {x, -y, z}, {x, y, z}, {-x, y, z}}},
		{{0, 0, -1}, {{-x, y, -z}, {x, y, -z}, {x, -y, -z}, {-x, -y, -z}}},
		{{1, 0, 0}, {{x, -y, -z}, {x, y, -z}, {x, y, z}, {x, -y, z}}},
		{{-1, 0, 0}, {{-x, y, -z}, {-x, -y, -z}, {-x, -y, z}, {-x, y, z}}},
		{{0, 1, 0}, {{x, y, -z}, {-x, y, -z}, {-x, y, z}, {x, y, z}}},
		{{0, -1, 0}, {{-x, -y, -z}, {x, -y, -z}, {x, -y, z}, {-x, -y, z}}},
	};
	for (const Face& f : faces) {
		const QVector3D n = xf.mapVector(f.n).normalized();
		pushQuad(verts, xf.map(f.corners[0]), xf.map(f.corners[1]), xf.map(f.corners[2]), xf.map(f.corners[3]), n, QRectF(0, 0, 1, 1), col, col);
	}
}

void pushDecodedModelMesh(QVector<FxVertex>& verts, const ModelMesh& mesh, const QVector3D& pos, const QVector3D& rotDeg, float scale,
	const FxColor& col)
{
	QMatrix4x4 xf;
	xf.translate(pos);
	xf.rotate(rotDeg.z(), 0.0f, 0.0f, 1.0f);
	xf.rotate(rotDeg.y(), 0.0f, 1.0f, 0.0f);
	xf.rotate(rotDeg.x(), 1.0f, 0.0f, 0.0f);
	xf.scale(scale);

	for (const ModelSurface& surf : mesh.surfaces) {
		if (surf.frames.isEmpty()) {
			continue;
		}
		const ModelFrameGeometry& frame = surf.frames.first();
		for (const ModelTriangle& tri : surf.triangles) {
			const int idxs[3] = {tri.a, tri.b, tri.c};
			if (idxs[0] < 0 || idxs[1] < 0 || idxs[2] < 0 || idxs[0] >= frame.positions.size() || idxs[1] >= frame.positions.size()
				|| idxs[2] >= frame.positions.size()) {
				continue;
			}
			for (int k = 0; k < 3; ++k) {
				const ModelVec3& mp = frame.positions.at(idxs[k]);
				const ModelVec3 mn = idxs[k] < frame.normals.size() ? frame.normals.at(idxs[k]) : ModelVec3 {0.0f, 0.0f, 1.0f};
				const QVector3D wp = xf.map(QVector3D(mp.x, mp.y, mp.z));
				const QVector3D wn = xf.mapVector(QVector3D(mn.x, mn.y, mn.z)).normalized();
				const float u = idxs[k] < surf.texCoords.size() ? surf.texCoords.at(idxs[k]).u : 0.0f;
				const float v = idxs[k] < surf.texCoords.size() ? surf.texCoords.at(idxs[k]).v : 0.0f;
				verts.push_back({wp.x(), wp.y(), wp.z(), wn.x(), wn.y(), wn.z(), u, v, col.r, col.g, col.b, col.a});
			}
		}
	}
}

void pushCylinderGeometry(QVector<FxVertex>& verts, const FxCylinderInstance& cyl)
{
	const QVector3D delta = cyl.end - cyl.start;
	const QVector3D axis = delta.lengthSquared() > 1e-4f ? delta.normalized() : QVector3D(0.0f, 0.0f, 1.0f);
	const QVector3D ref = std::abs(axis.z()) < 0.9f ? QVector3D(0.0f, 0.0f, 1.0f) : QVector3D(1.0f, 0.0f, 0.0f);
	const QVector3D side1 = QVector3D::crossProduct(axis, ref).normalized();
	const QVector3D side2 = QVector3D::crossProduct(axis, side1);

	constexpr int kSides = 20;
	for (int s = 0; s < kSides; ++s) {
		const float a0 = static_cast<float>(s * 2.0 * kPi / kSides);
		const float a1 = static_cast<float>((s + 1) * 2.0 * kPi / kSides);
		const QVector3D d0 = side1 * std::cos(a0) + side2 * std::sin(a0);
		const QVector3D d1 = side1 * std::cos(a1) + side2 * std::sin(a1);
		const QVector3D n = (d0 + d1).normalized();
		const QVector3D p0 = cyl.start + d0 * cyl.startRadius;
		const QVector3D p1 = cyl.end + d0 * cyl.endRadius;
		const QVector3D p2 = cyl.end + d1 * cyl.endRadius;
		const QVector3D p3 = cyl.start + d1 * cyl.startRadius;
		pushQuad(verts, p0, p1, p2, p3, n, QRectF(0.0, static_cast<double>(s) / kSides, 1.0, 1.0 / kSides), cyl.colorStart, cyl.colorEnd);
	}
}

void pushWireCircle(QVector<WireInstance>& wires, const QVector3D& center, const QVector3D& axisU, const QVector3D& axisV, float radius,
	int segments, quint32 selected)
{
	for (int i = 0; i < segments; ++i) {
		const float a0 = static_cast<float>(i * 2.0 * kPi / segments);
		const float a1 = static_cast<float>((i + 1) * 2.0 * kPi / segments);
		const QVector3D p0 = center + (axisU * std::cos(a0) + axisV * std::sin(a0)) * radius;
		const QVector3D p1 = center + (axisU * std::cos(a1) + axisV * std::sin(a1)) * radius;
		wires.push_back({p0.x(), p0.y(), p0.z(), p1.x(), p1.y(), p1.z(), selected});
	}
}

void pushWireBox(QVector<WireInstance>& wires, const QVector3D& lo, const QVector3D& hi, quint32 selected)
{
	const QVector3D c[8] = {
		{lo.x(), lo.y(), lo.z()}, {hi.x(), lo.y(), lo.z()}, {hi.x(), hi.y(), lo.z()}, {lo.x(), hi.y(), lo.z()},
		{lo.x(), lo.y(), hi.z()}, {hi.x(), lo.y(), hi.z()}, {hi.x(), hi.y(), hi.z()}, {lo.x(), hi.y(), hi.z()},
	};
	constexpr int edges[12][2] = {
		{0, 1}, {1, 2}, {2, 3}, {3, 0},
		{4, 5}, {5, 6}, {6, 7}, {7, 4},
		{0, 4}, {1, 5}, {2, 6}, {3, 7},
	};
	for (const auto& e : edges) {
		const QVector3D& a = c[e[0]];
		const QVector3D& b = c[e[1]];
		wires.push_back({a.x(), a.y(), a.z(), b.x(), b.y(), b.z(), selected});
	}
}

GpuState fxBlendGpuState(FxBlendMode blend, bool depthTest, bool depthWrite)
{
	GpuState state;
	state.depthTest = depthTest;
	state.depthWrite = depthWrite;
	state.depthCompare = GpuCompare::LessOrEqual;
	state.cull = GpuCull::None;
	switch (blend) {
	case FxBlendMode::Opaque:
		state.blend = false;
		break;
	case FxBlendMode::Additive:
		state.blend = true;
		state.sourceColor = GpuBlend::One;
		state.destinationColor = GpuBlend::One;
		state.sourceAlpha = GpuBlend::One;
		state.destinationAlpha = GpuBlend::One;
		break;
	case FxBlendMode::Screen:
		state.blend = true;
		state.sourceColor = GpuBlend::One;
		state.destinationColor = GpuBlend::OneMinusSourceColor;
		state.sourceAlpha = GpuBlend::One;
		state.destinationAlpha = GpuBlend::OneMinusSourceAlpha;
		break;
	case FxBlendMode::Multiply:
		state.blend = true;
		state.sourceColor = GpuBlend::DestinationColor;
		state.destinationColor = GpuBlend::OneMinusSourceAlpha;
		state.sourceAlpha = GpuBlend::Zero;
		state.destinationAlpha = GpuBlend::One;
		break;
	case FxBlendMode::Alpha:
		state.blend = true;
		state.sourceColor = GpuBlend::SourceAlpha;
		state.destinationColor = GpuBlend::OneMinusSourceAlpha;
		state.sourceAlpha = GpuBlend::One;
		state.destinationAlpha = GpuBlend::OneMinusSourceAlpha;
		break;
	}
	return state;
}

QByteArray packUniforms(const FxUniforms& u)
{
	return QByteArray(reinterpret_cast<const char*>(&u), sizeof(FxUniforms));
}

QImage tryDecodeArchiveImage(const PackageArchiveReader& reader, const QHash<QString, qsizetype>& indexByPath, const QString& reference)
{
	QString clean = reference.trimmed().toLower();
	clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (clean.startsWith(QLatin1Char('/'))) {
		clean.remove(0, 1);
	}
	if (clean.isEmpty() || clean.startsWith(QLatin1Char('_'))) {
		return {};
	}
	QStringList candidates {clean};
	if (!clean.endsWith(QStringLiteral(".tga")) && !clean.endsWith(QStringLiteral(".png")) && !clean.endsWith(QStringLiteral(".jpg"))
		&& !clean.endsWith(QStringLiteral(".dds"))) {
		candidates << clean + QStringLiteral(".tga") << clean + QStringLiteral(".png") << clean + QStringLiteral(".jpg")
				   << clean + QStringLiteral(".dds") << QStringLiteral("dds/") + clean + QStringLiteral(".dds");
	}
	for (const QString& cand : candidates) {
		const auto it = indexByPath.constFind(cand);
		if (it == indexByPath.constEnd()) {
			continue;
		}
		QByteArray bytes;
		QString err;
		if (!reader.readEntryAt(it.value(), &bytes, &err) || bytes.isEmpty()) {
			continue;
		}
		QImage img = decodeIdTechImageBytesFromArchive(reader, cand, bytes, QString()).image;
		if (img.isNull()) {
			img.loadFromData(bytes);
		}
		if (!img.isNull()) {
			return img.convertToFormat(QImage::Format_ARGB32);
		}
	}
	return {};
}

} // namespace

QString fxStageBackdropId(FxStageBackdrop backdrop)
{
	switch (backdrop) {
	case FxStageBackdrop::GridFloor:
		return QStringLiteral("grid-floor");
	case FxStageBackdrop::ImpactWall:
		return QStringLiteral("impact-wall");
	case FxStageBackdrop::Pedestal:
		return QStringLiteral("pedestal");
	case FxStageBackdrop::DarkVoid:
		return QStringLiteral("dark-void");
	}
	return QStringLiteral("grid-floor");
}

QString fxStageBackdropDisplayName(FxStageBackdrop backdrop)
{
	switch (backdrop) {
	case FxStageBackdrop::GridFloor:
		return QCoreApplication::translate("SlopStudioFxRender", "Studio Grid Floor");
	case FxStageBackdrop::ImpactWall:
		return QCoreApplication::translate("SlopStudioFxRender", "Floor + Impact Wall");
	case FxStageBackdrop::Pedestal:
		return QCoreApplication::translate("SlopStudioFxRender", "Scale Pedestal");
	case FxStageBackdrop::DarkVoid:
		return QCoreApplication::translate("SlopStudioFxRender", "Dark Void");
	}
	return QCoreApplication::translate("SlopStudioFxRender", "Studio Grid Floor");
}

bool fxStageBackdropFromId(const QString& id, FxStageBackdrop* out)
{
	const QString k = id.trimmed().toLower();
	FxStageBackdrop b = FxStageBackdrop::GridFloor;
	if (k == QStringLiteral("grid-floor") || k == QStringLiteral("floor") || k == QStringLiteral("grid")) {
		b = FxStageBackdrop::GridFloor;
	} else if (k == QStringLiteral("impact-wall") || k == QStringLiteral("wall")) {
		b = FxStageBackdrop::ImpactWall;
	} else if (k == QStringLiteral("pedestal") || k == QStringLiteral("box")) {
		b = FxStageBackdrop::Pedestal;
	} else if (k == QStringLiteral("dark-void") || k == QStringLiteral("void") || k == QStringLiteral("dark")) {
		b = FxStageBackdrop::DarkVoid;
	} else {
		return false;
	}
	if (out) {
		*out = b;
	}
	return true;
}

QVector<FxStageBackdrop> fxStageBackdrops()
{
	return {FxStageBackdrop::GridFloor, FxStageBackdrop::ImpactWall, FxStageBackdrop::Pedestal, FxStageBackdrop::DarkVoid};
}

FxAssetBundle resolveFxAssets(const FxDefinition& definition, const PackageArchiveReader* reader, const std::function<bool()>& cancelled)
{
	FxAssetBundle bundle;
	if (!reader) {
		return bundle;
	}
	QHash<QString, qsizetype> indexByPath;
	const QVector<PackageEntry> entries = reader->entries();
	indexByPath.reserve(entries.size());
	for (qsizetype i = 0; i < entries.size(); ++i) {
		if (entries.at(i).kind == PackageEntryKind::File) {
			QString vp = entries.at(i).virtualPath.toLower();
			vp.replace(QLatin1Char('\\'), QLatin1Char('/'));
			if (!indexByPath.contains(vp)) {
				indexByPath.insert(vp, i);
			}
		}
	}

	// Resolve material references directly or through idTech 4 material decls.
	const QStringList mats = definition.referencedMaterials();
	for (const QString& mat : mats) {
		if (cancelled && cancelled()) {
			return bundle;
		}
		const QString key = mat.trimmed().toLower();
		QImage img = tryDecodeArchiveImage(*reader, indexByPath, mat);
		if (!img.isNull()) {
			bundle.textures.insert(key, std::move(img));
			bundle.statuses.insert(key, QStringLiteral("found"));
		} else {
			bundle.statuses.insert(key, QStringLiteral("procedural"));
		}
	}
	// Resolve 3D model references.
	for (const QString& modelPath : definition.referencedModels()) {
		if (cancelled && cancelled()) {
			return bundle;
		}
		const QString key = modelPath.trimmed().toLower();
		QString clean = key;
		clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
		if (const auto it = indexByPath.constFind(clean); it != indexByPath.constEnd()) {
			ModelMesh mesh = decodeModelMeshFromArchive(*reader, entries.at(it.value()).virtualPath);
			if (!mesh.surfaces.isEmpty()) {
				bundle.models.insert(key, std::move(mesh));
				bundle.statuses.insert(key, QStringLiteral("found"));
				continue;
			}
		}
		bundle.statuses.insert(key, QStringLiteral("procedural"));
	}
	return bundle;
}

FxRenderResult renderFxFrame(const FxDefinition& definition, const FxAssetBundle* assets, const FxRenderOptions& options,
	const std::function<bool()>& cancelled)
{
	QElapsedTimer timer;
	timer.start();
	FxRenderResult result;

	const auto isStopped = [&]() {
		return (cancelled && cancelled()) || (options.cancelFlag && options.cancelFlag->load(std::memory_order_relaxed));
	};
	if (isStopped()) {
		result.cancelled = true;
		return result;
	}

	FxSimulationOptions simOpts;
	simOpts.time = options.time;
	simOpts.seed = options.seed;
	simOpts.motion = options.motion;
	simOpts.soloStage = options.soloStage;
	simOpts.mutedStages = options.mutedStages;
	simOpts.loop = options.loop;
	simOpts.resolveSubEffect = options.resolveSubEffect;
	result.frameState = simulateFxFrame(definition, simOpts);

	RenderDeviceInfo deviceInfo;
	const std::shared_ptr<RenderDevice> device = activeRenderDevice(&deviceInfo);
	if (!device) {
		result.error = deviceInfo.error.isEmpty()
			? QCoreApplication::translate("SlopStudioFxRender", "No 3D renderer (Vulkan or OpenGL) is available on this system.")
			: deviceInfo.error;
		result.errorDetail = deviceInfo.errorDetail;
		return result;
	}
	deviceInfo = device->info();

	const int width = std::clamp(options.size.width(), 16, 4096);
	const int height = std::clamp(options.size.height(), 16, 4096);

	// Camera pose from orbit yaw/pitch/distance around target.
	const double yawRad = options.yaw * kPi / 180.0;
	const double pitchRad = std::clamp(options.pitch, -85.0, 85.0) * kPi / 180.0;
	const double dist = std::clamp(options.distance, 18.0, 2000.0);
	QVector3D target = options.target;
	if (options.applyCameraShake) {
		target += result.frameState.cameraShakeOffset;
	}
	const QVector3D eye = target
		+ QVector3D(static_cast<float>(dist * std::cos(pitchRad) * std::sin(yawRad)),
			static_cast<float>(-dist * std::cos(pitchRad) * std::cos(yawRad)),
			static_cast<float>(dist * std::sin(pitchRad)));

	QVector3D camFwd, camRight, camUp;
	const QMatrix4x4 vp = buildCanonicalViewProjection(eye, target, static_cast<float>(options.fieldOfView),
		static_cast<float>(width) / static_cast<float>(height), &camFwd, &camRight, &camUp);

	GpuFrame frame;
	frame.size = QSize(width, height);
	frame.owner = fxRenderCacheOwner();

	// Targets: 0 = HDR Rgba16 scene, 1 = Depth32, 2 = Final Rgba8 readback.
	frame.targets.push_back({GpuFormat::Rgba16, frame.size});
	frame.targets.push_back({GpuFormat::Depth32, frame.size});
	frame.targets.push_back({GpuFormat::Rgba8, frame.size});
	frame.readbacks.push_back(2);

	// Upload a 1x1 white placeholder texture at slot 0 so tex0 is always valid.
	QImage whiteTex(1, 1, QImage::Format_ARGB32);
	whiteTex.fill(Qt::white);
	frame.textures.push_back({{whiteTex}, static_cast<quint64>(whiteTex.cacheKey())});

	QHash<QString, int> uploadedTexIndex;
	const auto ensureTexture = [&](const QString& materialRef) -> int {
		if (!assets || materialRef.isEmpty()) {
			return -1;
		}
		const QString key = materialRef.trimmed().toLower();
		if (auto it = uploadedTexIndex.constFind(key); it != uploadedTexIndex.constEnd()) {
			return it.value();
		}
		const auto imgIt = assets->textures.constFind(key);
		if (imgIt == assets->textures.constEnd() || imgIt->isNull()) {
			uploadedTexIndex.insert(key, -1);
			return -1;
		}
		const int slot = static_cast<int>(frame.textures.size());
		frame.textures.push_back({{*imgIt}, static_cast<quint64>(imgIt->cacheKey())});
		uploadedTexIndex.insert(key, slot);
		return slot;
	};

	const auto pushBuffer = [&](const void* data, qsizetype bytes) -> int {
		const int idx = static_cast<int>(frame.buffers.size());
		frame.buffers.push_back({QByteArray(reinterpret_cast<const char*>(data), bytes), 0});
		return idx;
	};

	// Shared base uniform block with active dynamic FX lights.
	FxUniforms baseUniforms {};
	writeMatrix(baseUniforms.viewProjection, vp);
	baseUniforms.eye[0] = eye.x();
	baseUniforms.eye[1] = eye.y();
	baseUniforms.eye[2] = eye.z();
	baseUniforms.eye[3] = static_cast<float>(result.frameState.evaluatedTime);
	const int lightCount = std::min<int>(4, static_cast<int>(result.frameState.lights.size()));
	baseUniforms.mode[3] = lightCount;
	for (int i = 0; i < lightCount; ++i) {
		const FxLightInstance& l = result.frameState.lights.at(i);
		baseUniforms.lightPos[i][0] = l.position.x();
		baseUniforms.lightPos[i][1] = l.position.y();
		baseUniforms.lightPos[i][2] = l.position.z();
		baseUniforms.lightPos[i][3] = l.radius;
		baseUniforms.lightColor[i][0] = l.color.r;
		baseUniforms.lightColor[i][1] = l.color.g;
		baseUniforms.lightColor[i][2] = l.color.b;
		baseUniforms.lightColor[i][3] = l.intensity;
	}

	GpuPass scenePass;
	scenePass.colors[0] = 0;
	scenePass.colorLoad[0] = GpuLoad::Clear;
	scenePass.clear[0].color = {0.07f, 0.08f, 0.10f, 1.0f};
	scenePass.depth = 1;
	scenePass.depthLoad = GpuLoad::Clear;
	scenePass.clearDepth = 1.0f;

	GpuSampler linearClamp;
	linearClamp.minFilter = GpuFilter::Linear;
	linearClamp.magFilter = GpuFilter::Linear;
	linearClamp.wrapU = GpuWrap::Clamp;
	linearClamp.wrapV = GpuWrap::Clamp;

	GpuSampler linearRepeat = linearClamp;
	linearRepeat.wrapU = GpuWrap::Repeat;
	linearRepeat.wrapV = GpuWrap::Repeat;

	// 1. Studio backdrop gradient fullscreen quad.
	{
		QVector<FxVertex> bgVerts;
		pushQuad(bgVerts, {-1.0f, -1.0f, 0.0f}, {1.0f, -1.0f, 0.0f}, {1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 0.0f},
			{0, 0, 1}, QRectF(0, 0, 1, 1), {1, 1, 1, 1}, {1, 1, 1, 1});
		FxUniforms u = baseUniforms;
		u.mode[0] = 0;
		const bool darkVoid = (options.backdrop == FxStageBackdrop::DarkVoid);
		// Top gradient colour.
		u.params[0][0] = darkVoid ? 0.03f : 0.085f;
		u.params[0][1] = darkVoid ? 0.035f : 0.095f;
		u.params[0][2] = darkVoid ? 0.045f : 0.12f;
		u.params[0][3] = 1.0f;
		// Bottom gradient colour.
		u.params[1][0] = darkVoid ? 0.015f : 0.045f;
		u.params[1][1] = darkVoid ? 0.018f : 0.052f;
		u.params[1][2] = darkVoid ? 0.025f : 0.068f;
		u.params[1][3] = 1.0f;

		GpuDraw draw;
		draw.program = static_cast<int>(GpuProgram::FxStage);
		draw.state.depthTest = false;
		draw.state.depthWrite = false;
		draw.vertexBuffers[0] = {pushBuffer(bgVerts.constData(), bgVerts.size() * sizeof(FxVertex)), 0};
		draw.count = static_cast<int>(bgVerts.size());
		draw.uniforms = packUniforms(u);
		draw.textures[0] = GpuTextureRef::texture(0, linearClamp);
		scenePass.draws.push_back(std::move(draw));
	}

	// 2. 3D Studio Stage (Floor grid, optional impact wall / scale pedestal).
	if (options.backdrop != FxStageBackdrop::DarkVoid) {
		QVector<FxVertex> stageVerts;
		const float floorSize = 360.0f;
		const FxColor floorCol {0.14f, 0.155f, 0.18f, 1.0f};
		pushQuad(stageVerts, {-floorSize, -floorSize, 0.0f}, {floorSize, -floorSize, 0.0f}, {floorSize, floorSize, 0.0f},
			{-floorSize, floorSize, 0.0f}, {0.0f, 0.0f, 1.0f}, QRectF(0, 0, 1, 1), floorCol, floorCol);

		if (options.backdrop == FxStageBackdrop::ImpactWall) {
			const FxColor wallCol {0.16f, 0.175f, 0.20f, 1.0f};
			pushQuad(stageVerts, {-140.0f, 72.0f, 0.0f}, {140.0f, 72.0f, 0.0f}, {140.0f, 72.0f, 150.0f},
				{-140.0f, 72.0f, 150.0f}, {0.0f, -1.0f, 0.0f}, QRectF(0, 0, 1, 1), wallCol, wallCol);
		} else if (options.backdrop == FxStageBackdrop::Pedestal) {
			// Reference 64-unit pedestal + player-scale monolith marker off to the side.
			pushBoxMesh(stageVerts, {0.0f, 0.0f, -4.0f}, {44.0f, 44.0f, 4.0f}, {}, {0.19f, 0.20f, 0.23f, 1.0f});
			pushBoxMesh(stageVerts, {-76.0f, 42.0f, 36.0f}, {8.0f, 8.0f, 36.0f}, {}, {0.22f, 0.24f, 0.27f, 1.0f});
		}

		FxUniforms u = baseUniforms;
		u.mode[0] = 1;
		u.mode[1] = 0;
		u.mode[2] = options.showGrid ? 2 : 0;
		u.params[0][0] = 0.26f;
		u.params[0][1] = 0.28f;
		u.params[0][2] = 0.32f;
		u.params[0][3] = 16.0f; // minor grid spacing (16 idTech units)
		u.params[1][0] = 0.42f; // minor grid opacity
		u.params[1][1] = 0.72f; // major grid opacity
		u.params[1][2] = floorSize;
		u.params[1][3] = 1.0f;
		// Horizon fade target colour matching bottom studio backdrop gradient.
		u.params[2][0] = 0.045f;
		u.params[2][1] = 0.052f;
		u.params[2][2] = 0.068f;
		u.params[2][3] = 1.0f;

		GpuDraw draw;
		draw.program = static_cast<int>(GpuProgram::FxStage);
		draw.state.depthTest = true;
		draw.state.depthWrite = true;
		draw.state.depthCompare = GpuCompare::LessOrEqual;
		draw.vertexBuffers[0] = {pushBuffer(stageVerts.constData(), stageVerts.size() * sizeof(FxVertex)), 0};
		draw.count = static_cast<int>(stageVerts.size());
		draw.uniforms = packUniforms(u);
		draw.textures[0] = GpuTextureRef::texture(0, linearClamp);
		scenePass.draws.push_back(std::move(draw));
	}

	// 3. Lit 3D FX Models & Debris Chunks.
	if (!result.frameState.meshes.isEmpty()) {
		QVector<FxVertex> meshVerts;
		for (const FxMeshInstance& m : result.frameState.meshes) {
			const QString key = m.model.trimmed().toLower();
			if (assets && assets->models.contains(key)) {
				pushDecodedModelMesh(meshVerts, assets->models.value(key), m.position, m.rotationDeg, m.scale, m.color);
			} else {
				const float r = std::max(2.0f, m.scale * 3.5f);
				pushBoxMesh(meshVerts, m.position, {r, r * 0.85f, r * 0.72f}, m.rotationDeg, m.color);
			}
		}
		if (!meshVerts.isEmpty()) {
			FxUniforms u = baseUniforms;
			u.mode[0] = 2;
			u.mode[1] = 1; // procedural lit material
			GpuDraw draw;
			draw.program = static_cast<int>(GpuProgram::FxStage);
			draw.state = fxBlendGpuState(FxBlendMode::Opaque, true, true);
			draw.vertexBuffers[0] = {pushBuffer(meshVerts.constData(), meshVerts.size() * sizeof(FxVertex)), 0};
			draw.count = static_cast<int>(meshVerts.size());
			draw.uniforms = packUniforms(u);
			draw.textures[0] = GpuTextureRef::texture(0, linearClamp);
			scenePass.draws.push_back(std::move(draw));
		}
	}

	// Helper to emit a batched primitive draw call.
	const auto emitFxBatch = [&](const QVector<FxVertex>& verts, FxBlendMode blend, int texSlot, FxProceduralShape shape, bool repeatUv) {
		if (verts.isEmpty()) {
			return;
		}
		FxUniforms u = baseUniforms;
		u.mode[0] = 3;
		u.mode[1] = texSlot >= 0 ? 0 : static_cast<qint32>(shape);
		u.mode[2] = 1 | ((blend == FxBlendMode::Additive || blend == FxBlendMode::Screen) ? 4 : 0);
		GpuDraw draw;
		draw.program = static_cast<int>(GpuProgram::FxStage);
		draw.state = fxBlendGpuState(blend, true, false);
		draw.vertexBuffers[0] = {pushBuffer(verts.constData(), verts.size() * sizeof(FxVertex)), 0};
		draw.count = static_cast<int>(verts.size());
		draw.uniforms = packUniforms(u);
		draw.textures[0] = GpuTextureRef::texture(texSlot >= 0 ? texSlot : 0, repeatUv ? linearRepeat : linearClamp);
		scenePass.draws.push_back(std::move(draw));
	};

	// 4. Surface Decals.
	for (const FxDecalInstance& d : result.frameState.decals) {
		const float half = d.size * 0.5f;
		const float rad = d.rotationDeg * static_cast<float>(kPi / 180.0);
		const QVector3D rx(std::cos(rad) * half, std::sin(rad) * half, 0.0f);
		const QVector3D ry(-std::sin(rad) * half, std::cos(rad) * half, 0.0f);
		QVector<FxVertex> verts;
		pushQuad(verts, d.position - rx - ry, d.position + rx - ry, d.position + rx + ry, d.position - rx + ry,
			d.normal, QRectF(0, 0, 1, 1), d.color, d.color);
		emitFxBatch(verts, d.blend, ensureTexture(d.material), FxProceduralShape::ScorchDecal, false);
	}

	// 5. Gather all billboards, beams, cylinders, and dynamic-light halo sprites into depth-sorted transparent items.
	struct RenderItem {
		float cameraDepth = 0.0f;
		bool additive = false;
		FxBlendMode blend = FxBlendMode::Additive;
		int texSlot = -1;
		FxProceduralShape shape = FxProceduralShape::RadialGlow;
		bool repeatUv = false;
		QVector<FxVertex> verts;
	};
	QVector<RenderItem> items;
	items.reserve(result.frameState.billboards.size() + result.frameState.beams.size() + result.frameState.cylinders.size()
		+ result.frameState.lights.size());

	// Billboards & oriented quads.
	for (const FxBillboardInstance& bb : result.frameState.billboards) {
		QVector3D axisR = camRight;
		QVector3D axisU = camUp;
		QVector3D normal = -camFwd;
		if (bb.orientation == FxOrientation::AxisZ || bb.orientation == FxOrientation::Oriented) {
			axisR = {1.0f, 0.0f, 0.0f};
			axisU = {0.0f, 1.0f, 0.0f};
			normal = {0.0f, 0.0f, 1.0f};
		} else if (bb.orientation == FxOrientation::AxisX) {
			axisR = {0.0f, 1.0f, 0.0f};
			axisU = {0.0f, 0.0f, 1.0f};
			normal = {1.0f, 0.0f, 0.0f};
		} else if (bb.orientation == FxOrientation::AxisY) {
			axisR = {1.0f, 0.0f, 0.0f};
			axisU = {0.0f, 0.0f, 1.0f};
			normal = {0.0f, 1.0f, 0.0f};
		} else if (bb.orientation == FxOrientation::Aimed && bb.velocity.lengthSquared() > 1e-3f) {
			const QVector3D vDir = bb.velocity.normalized();
			const QVector3D toCam = (eye - bb.position).normalized();
			axisU = vDir;
			axisR = QVector3D::crossProduct(vDir, toCam);
			if (axisR.lengthSquared() < 1e-4f) {
				axisR = camRight;
			} else {
				axisR.normalize();
			}
		}

		const float rad = bb.rotationDeg * static_cast<float>(kPi / 180.0);
		const float cs = std::cos(rad);
		const float sn = std::sin(rad);
		const QVector3D rRot = (axisR * cs + axisU * sn) * (bb.size * 0.5f);
		const QVector3D uRot = (-axisR * sn + axisU * cs) * (bb.size * 0.5f * bb.aspect);

		RenderItem item;
		item.cameraDepth = QVector3D::dotProduct(bb.position - eye, camFwd);
		item.blend = bb.blend;
		item.additive = (bb.blend == FxBlendMode::Additive || bb.blend == FxBlendMode::Screen);
		item.texSlot = ensureTexture(bb.material);
		item.shape = bb.fallbackShape;
		pushQuad(item.verts, bb.position - rRot - uRot, bb.position + rRot - uRot, bb.position + rRot + uRot, bb.position - rRot + uRot,
			normal, bb.uvRect, bb.color, bb.color);
		items.push_back(std::move(item));
	}

	// Beams, Tails, Trails & Electricity segments.
	for (const FxBeamInstance& b : result.frameState.beams) {
		const QVector3D seg = b.end - b.start;
		if (seg.lengthSquared() < 1e-5f) {
			continue;
		}
		const QVector3D mid = (b.start + b.end) * 0.5f;
		const QVector3D toCam = (eye - mid).normalized();
		QVector3D side = QVector3D::crossProduct(seg.normalized(), toCam);
		if (side.lengthSquared() < 1e-5f) {
			side = camRight;
		} else {
			side.normalize();
		}
		const QVector3D s0 = side * (b.startWidth * 0.5f);
		const QVector3D s1 = side * (b.endWidth * 0.5f);

		RenderItem item;
		item.cameraDepth = QVector3D::dotProduct(mid - eye, camFwd);
		item.blend = b.blend;
		item.additive = (b.blend == FxBlendMode::Additive || b.blend == FxBlendMode::Screen);
		item.texSlot = ensureTexture(b.material);
		item.shape = b.fallbackShape;
		item.repeatUv = std::abs(b.tiling - 1.0f) > 1e-3f;
		pushQuad(item.verts, b.start - s0, b.end - s1, b.end + s1, b.start + s0, toCam,
			QRectF(0.0, 0.0, std::max(0.25f, b.tiling), 1.0), b.colorStart, b.colorEnd);
		items.push_back(std::move(item));
	}

	// 3D Energy Cylinders.
	for (const FxCylinderInstance& c : result.frameState.cylinders) {
		RenderItem item;
		item.cameraDepth = QVector3D::dotProduct((c.start + c.end) * 0.5f - eye, camFwd);
		item.blend = c.blend;
		item.additive = (c.blend == FxBlendMode::Additive || c.blend == FxBlendMode::Screen);
		item.texSlot = ensureTexture(c.material);
		item.shape = FxProceduralShape::EnergyBeam;
		pushCylinderGeometry(item.verts, c);
		items.push_back(std::move(item));
	}

	// Subtle glowing orb billboard at each active dynamic light's centre so lights read clearly even in Dark Void.
	for (const FxLightInstance& l : result.frameState.lights) {
		if (l.intensity <= 0.01f) {
			continue;
		}
		const float haloSize = std::clamp(l.radius * 0.14f, 10.0f, 38.0f);
		const QVector3D r = camRight * (haloSize * 0.5f);
		const QVector3D u = camUp * (haloSize * 0.5f);
		FxColor hc = l.color;
		hc.a = std::clamp(l.intensity * 0.65f, 0.0f, 0.85f);
		RenderItem item;
		item.cameraDepth = QVector3D::dotProduct(l.position - eye, camFwd);
		item.blend = FxBlendMode::Additive;
		item.additive = true;
		item.texSlot = -1;
		item.shape = FxProceduralShape::RadialGlow;
		pushQuad(item.verts, l.position - r - u, l.position + r - u, l.position + r + u, l.position - r + u, -camFwd, QRectF(0, 0, 1, 1), hc, hc);
		items.push_back(std::move(item));
	}

	// Sort: non-additive back-to-front first, then additive glows.
	std::stable_sort(items.begin(), items.end(), [](const RenderItem& a, const RenderItem& b) {
		if (a.additive != b.additive) {
			return !a.additive && b.additive;
		}
		return a.cameraDepth > b.cameraDepth;
	});

	// Batch consecutive compatible items to keep GPU draw calls super lean!
	for (int i = 0; i < items.size();) {
		const RenderItem& head = items.at(i);
		QVector<FxVertex> batch = head.verts;
		int j = i + 1;
		while (j < items.size()) {
			const RenderItem& next = items.at(j);
			if (next.blend == head.blend && next.texSlot == head.texSlot && next.shape == head.shape && next.repeatUv == head.repeatUv) {
				batch.append(next.verts);
				++j;
			} else {
				break;
			}
		}
		emitFxBatch(batch, head.blend, head.texSlot, head.shape, head.repeatUv);
		i = j;
	}

	// 6. Optional 3D Debug Overlays (emitter gizmo, bounds box, light radius rings, sound ripples).
	QVector<WireInstance> debugWires;
	if (options.showEmitterGizmo) {
		const QVector3D o = result.frameState.emitterPosition;
		debugWires.push_back({o.x(), o.y(), o.z(), o.x() + 18.0f, o.y(), o.z(), 1u});
		debugWires.push_back({o.x(), o.y(), o.z(), o.x(), o.y() + 18.0f, o.z(), 0u});
		debugWires.push_back({o.x(), o.y(), o.z(), o.x(), o.y(), o.z() + 18.0f, 1u});
	}
	if (options.showBounds) {
		if (result.frameState.hasBounds) {
			pushWireBox(debugWires, result.frameState.boundsMin, result.frameState.boundsMax, 1u);
		}
		for (const FxLightInstance& l : result.frameState.lights) {
			const float r = std::min(l.radius * 0.5f, 180.0f);
			pushWireCircle(debugWires, l.position, {1, 0, 0}, {0, 1, 0}, r, 28, 0u);
			pushWireCircle(debugWires, l.position, {1, 0, 0}, {0, 0, 1}, r, 28, 0u);
		}
		for (const FxSoundEvent& snd : result.frameState.activeSounds) {
			const float frac = static_cast<float>(std::clamp(snd.elapsed / std::max(0.1, snd.duration), 0.0, 1.0));
			pushWireCircle(debugWires, result.frameState.emitterPosition + QVector3D(0, 0, 6.0f), {1, 0, 0}, {0, 1, 0},
				14.0f + frac * 68.0f, 24, 1u);
		}
	}
	if (!debugWires.isEmpty()) {
		WireUniforms wu {};
		writeMatrix(wu.viewProjection, vp);
		wu.viewport[0] = static_cast<float>(width);
		wu.viewport[1] = static_cast<float>(height);
		wu.viewport[2] = 0.5f;
		wu.viewport[3] = 0.0f;
		wu.wireColor[0] = 0.38f;
		wu.wireColor[1] = 0.72f;
		wu.wireColor[2] = 0.95f;
		wu.wireColor[3] = 0.65f;
		wu.selectionColor[0] = 0.91f;
		wu.selectionColor[1] = 0.52f;
		wu.selectionColor[2] = 0.10f;
		wu.selectionColor[3] = 0.90f;
		wu.widths[0] = 1.35f;
		wu.widths[1] = 1.85f;
		wu.widths[2] = 6.0f;
		wu.widths[3] = 4.0f;

		GpuDraw wireDraw;
		wireDraw.program = static_cast<int>(GpuProgram::ModelWire);
		wireDraw.state = fxBlendGpuState(FxBlendMode::Alpha, false, false);
		wireDraw.vertexBuffers[1] = {pushBuffer(debugWires.constData(), debugWires.size() * sizeof(WireInstance)), 0};
		wireDraw.count = 6;
		wireDraw.instances = static_cast<int>(debugWires.size());
		wireDraw.uniforms = QByteArray(reinterpret_cast<const char*>(&wu), sizeof(WireUniforms));
		scenePass.draws.push_back(std::move(wireDraw));
	}

	result.drawCalls = static_cast<int>(scenePass.draws.size());
	frame.passes.push_back(std::move(scenePass));

	// 7. Present Rgba16 -> Rgba8 with optional screen flash tint.
	{
		GpuPass present;
		present.colors[0] = 2;
		present.colorLoad[0] = GpuLoad::DontCare;
		CompositeUniforms cu {};
		const FxColor& sf = result.frameState.screenFlash;
		const float invFlash = 1.0f - std::clamp(sf.a, 0.0f, 0.75f);
		cu.multiply[0] = invFlash;
		cu.multiply[1] = invFlash;
		cu.multiply[2] = invFlash;
		cu.multiply[3] = 1.0f;
		cu.add[0] = sf.r * sf.a;
		cu.add[1] = sf.g * sf.a;
		cu.add[2] = sf.b * sf.a;
		cu.add[3] = 0.0f;

		GpuDraw comp;
		comp.program = static_cast<int>(GpuProgram::Composite);
		comp.count = 3;
		comp.uniforms = QByteArray(reinterpret_cast<const char*>(&cu), sizeof(CompositeUniforms));
		comp.textures[0] = GpuTextureRef::target(0, linearClamp);
		present.draws.push_back(std::move(comp));
		frame.passes.push_back(std::move(present));
	}

	if (isStopped()) {
		result.cancelled = true;
		return result;
	}

	const GpuFrameResult gpuResult = device->render(frame, options.cancelFlag);
	result.milliseconds = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
	if (gpuResult.cancelled) {
		result.cancelled = true;
		return result;
	}
	if (!gpuResult.success || gpuResult.readbacks.isEmpty()) {
		result.error = gpuResult.error.isEmpty()
			? QCoreApplication::translate("SlopStudioFxRender", "The 3D renderer could not draw this effect frame.")
			: gpuResult.error;
		result.errorDetail = gpuResult.errorDetail;
		return result;
	}

	const GpuReadback& rb = gpuResult.readbacks.first();
	QImage img(rb.size, QImage::Format_ARGB32);
	if (!img.isNull() && rb.bytes.size() >= img.sizeInBytes()) {
		std::memcpy(img.bits(), rb.bytes.constData(), static_cast<size_t>(img.sizeInBytes()));
		result.image = std::move(img);
	}
	result.renderer = QStringLiteral("%1 %2 · %3")
						  .arg(renderBackendDisplayName(deviceInfo.backend), deviceInfo.apiVersion, deviceInfo.deviceName);
	return result;
}

FxRenderResult renderFxContactSheet(const FxDefinition& definition, const FxAssetBundle* assets, const FxRenderOptions& options,
	int frameCount, const std::function<bool()>& cancelled)
{
	const int count = std::clamp(frameCount, 1, 64);
	if (count == 1) {
		return renderFxFrame(definition, assets, options, cancelled);
	}
	const int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count))));
	const int rows = (count + cols - 1) / cols;
	const double cycle = definition.estimatedCycleSeconds();

	FxRenderOptions cellOpts = options;
	const int maxCell = std::min(1024, 4096 / std::max(cols, rows));
	cellOpts.size = QSize(std::clamp(options.size.width(), 64, maxCell), std::clamp(options.size.height(), 64, maxCell));

	FxRenderResult sheet;
	QImage canvas(cellOpts.size.width() * cols, cellOpts.size.height() * rows, QImage::Format_ARGB32);
	canvas.fill(QColor(16, 18, 22));
	QPainter painter(&canvas);

	for (int f = 0; f < count; ++f) {
		cellOpts.time = cycle * (static_cast<double>(f) / static_cast<double>(count));
		const FxRenderResult cell = renderFxFrame(definition, assets, cellOpts, cancelled);
		if (cell.cancelled) {
			sheet.cancelled = true;
			return sheet;
		}
		if (cell.image.isNull()) {
			sheet.error = cell.error;
			sheet.errorDetail = cell.errorDetail;
			return sheet;
		}
		painter.drawImage((f % cols) * cellOpts.size.width(), (f / cols) * cellOpts.size.height(), cell.image);
		sheet.renderer = cell.renderer;
		sheet.milliseconds += cell.milliseconds;
		sheet.drawCalls += cell.drawCalls;
		sheet.frameState = cell.frameState;
	}
	painter.end();
	sheet.image = std::move(canvas);
	return sheet;
}

} // namespace slopstudio
