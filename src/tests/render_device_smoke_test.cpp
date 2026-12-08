// GPU render backends: every available backend renders the same frames,
// the results are checked against known pixels, and OpenGL and Vulkan are
// compared with each other when both run. Covers clears, depth testing,
// triangle ids, culling and winding, flat shading, translucency peeling,
// wireframe coverage, textures with mip levels and cached uploads (also after
// a frame cancelled before its uploads ran), the device thread stopped while
// another thread draws, read-back of every target format, and the Levels camera's choices (shading
// off, the face grid, fog from the eye or an orthographic origin, and the far
// clip's reversed depth), which OpenGL and Vulkan must also draw alike.
//
// The offscreen test platform has no OpenGL, so there only Vulkan renders;
// a backend that cannot start is reported, not failed. With no backend at
// all the test exits 77 (skipped). SLOPSTUDIO_RENDER_REQUIRE=opengl,vulkan
// turns a missing backend into a failure, for machines that must have it.

#include "core/level_camera_render.h"
#include "core/render_device.h"
#include "core/render_device_p.h"
#include "core/render_shaders.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QMatrix4x4>
#include <QVector3D>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

using namespace slopstudio;

namespace {

int failures = 0;

bool expect(bool condition, const QString& message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", qPrintable(message));
		std::fflush(stderr);
		++failures;
	}
	return condition;
}

template <typename T>
void append(QByteArray* bytes, const T& value)
{
	bytes->append(reinterpret_cast<const char*>(&value), sizeof(T));
}

void appendMatrix(QByteArray* bytes, const QMatrix4x4& matrix)
{
	// std140 mat4: four column vectors.
	bytes->append(reinterpret_cast<const char*>(matrix.constData()), 16 * sizeof(float));
}

void appendVec4(QByteArray* bytes, float x, float y, float z, float w)
{
	const float values[4] = {x, y, z, w};
	bytes->append(reinterpret_cast<const char*>(values), sizeof(values));
}

void appendIvec4(QByteArray* bytes, int x, int y, int z, int w)
{
	const qint32 values[4] = {x, y, z, w};
	bytes->append(reinterpret_cast<const char*>(values), sizeof(values));
}

struct Corner {
	QVector3D position;
	QPointF uv;
};

// One model-surface vertex: position, uv, plane, colour, info.
void appendSurfaceVertex(QByteArray* bytes, const QVector3D& position, QPointF uv, const QVector3D& normal, float planeD, QRgb color, quint32 info)
{
	append(bytes, position.x());
	append(bytes, position.y());
	append(bytes, position.z());
	append(bytes, float(uv.x()));
	append(bytes, float(uv.y()));
	append(bytes, normal.x());
	append(bytes, normal.y());
	append(bytes, normal.z());
	append(bytes, planeD);
	const quint8 rgba[4] = {quint8(qRed(color)), quint8(qGreen(color)), quint8(qBlue(color)), 255};
	bytes->append(reinterpret_cast<const char*>(rgba), 4);
	append(bytes, info);
}

void appendTriangle(QByteArray* bytes, QByteArray* flags, const std::array<QVector3D, 3>& corners, QRgb color, quint32 flag = 0,
	const std::array<QPointF, 3>& uvs = {QPointF(0, 0), QPointF(1, 0), QPointF(0, 1)}, quint32 info = 1)
{
	QVector3D normal = QVector3D::crossProduct(corners[1] - corners[0], corners[2] - corners[0]).normalized();
	const float d = QVector3D::dotProduct(normal, corners[0]);
	for (int i = 0; i < 3; ++i) {
		appendSurfaceVertex(bytes, corners[size_t(i)], uvs[size_t(i)], normal, d, color, info);
		append(flags, flag);
	}
}

// Orthographic: world x and y map straight to the target's pixels (y down)
// and z runs away from the viewer, so the frame is right-handed like a real
// camera: a triangle wound counter-clockwise on screen faces the viewer.
// Depth nearness is 1 - z / 100: smaller z is nearer.
QMatrix4x4 pixelProjection(QSize size)
{
	QMatrix4x4 matrix;
	matrix.setToIdentity();
	matrix(0, 0) = 2.0f / size.width();
	matrix(0, 3) = -1.0f;
	matrix(1, 1) = 2.0f / size.height();
	matrix(1, 3) = -1.0f;
	matrix(2, 2) = -1.0f / 100.0f;
	matrix(2, 3) = 1.0f;
	return matrix;
}

// The camera choices at the end of the model-surface block
// (model_surface.vert): view (fog start and end, face-grid spacing, 1 to
// shade faces), the fog colour with the most of it a face takes, and the grid
// line opacity and width with the orthographic fog origin. The defaults are
// the Levels camera's: shaded, no fog, no face grid.
struct CameraUniforms {
	float fogStart = 0.0f;
	float fogEnd = 0.0f;
	float gridSpacing = 0.0f;
	bool shade = true;
	QRgb fogColor = qRgb(0, 0, 0);
	float fogStrength = 0.0f;
	float gridOpacity = 0.32f;
	float gridWidth = 1.0f;
	float fogOrigin = 0.0f;
};

void appendCameraUniforms(QByteArray* bytes, const CameraUniforms& camera)
{
	appendVec4(bytes, camera.fogStart, camera.fogEnd, camera.gridSpacing, camera.shade ? 1.0f : 0.0f);
	appendVec4(bytes, qRed(camera.fogColor) / 255.0f, qGreen(camera.fogColor) / 255.0f, qBlue(camera.fogColor) / 255.0f, camera.fogStrength);
	appendVec4(bytes, camera.gridOpacity, camera.gridWidth, camera.fogOrigin, 0.0f);
}

QByteArray surfaceUniforms(const QMatrix4x4& projection, bool textured, int pass = 0, int hovered = -1, bool showEdges = false, bool cull = false,
	int firstTriangle = 0)
{
	QByteArray bytes;
	appendMatrix(&bytes, projection);
	appendVec4(&bytes, 0.0f, 0.0f, -1.0f, 0.0f); // orthographic: toward the viewer is -z
	appendVec4(&bytes, 0.0f, 0.0f, -1.0f, 0.0f); // light along the eye: full shade
	appendVec4(&bytes, 0.0f, 0.0f, 0.0f, 110.0f / 255.0f);
	appendVec4(&bytes, 24.0f / 255.0f, 26.0f / 255.0f, 32.0f / 255.0f, 150.0f / 255.0f);
	appendVec4(&bytes, 1.0f, 210.0f / 255.0f, 90.0f / 255.0f, 1.0f);
	appendVec4(&bytes, 1.0f, 170.0f / 255.0f, 60.0f / 255.0f, 1.0f);
	appendVec4(&bytes, 1.0f, 170.0f / 255.0f, 60.0f / 255.0f, 1.0f);
	appendVec4(&bytes, 1.0f, showEdges ? 1.0f : 0.0f, textured ? 1.0f : 0.0f, 0.0f);
	appendIvec4(&bytes, hovered, firstTriangle, cull ? 1 : 0, pass);
	appendCameraUniforms(&bytes, CameraUniforms {});
	return bytes;
}

struct FrameOutput {
	bool ok = false;
	QImage color;
	QVector<int> ids;
	QString error;
};

FrameOutput run(RenderDevice& device, const GpuFrame& frame, int colorTarget, int idTarget = -1)
{
	FrameOutput output;
	const GpuFrameResult result = device.render(frame);
	if (!result.success) {
		output.error = result.error + QStringLiteral(" / ") + result.errorDetail;
		return output;
	}
	if (const GpuReadback* color = result.readback(colorTarget)) {
		output.color = color->image();
	}
	if (idTarget >= 0) {
		if (const GpuReadback* ids = result.readback(idTarget)) {
			output.ids = ids->integers();
		}
	}
	output.ok = !output.color.isNull();
	return output;
}

bool near(QRgb a, QRgb b, int tolerance = 1)
{
	return std::abs(qRed(a) - qRed(b)) <= tolerance && std::abs(qGreen(a) - qGreen(b)) <= tolerance && std::abs(qBlue(a) - qBlue(b)) <= tolerance
		&& std::abs(qAlpha(a) - qAlpha(b)) <= tolerance;
}

QString hex(QRgb value)
{
	return QStringLiteral("#%1").arg(value, 8, 16, QLatin1Char('0'));
}

// Clears and the opaque surface pass: colours, depth order, ids, culling.
FrameOutput surfaceScene(RenderDevice& device, bool gpuCullBack)
{
	const QSize size(64, 48);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 1;
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::R32Float, {}}, {GpuFormat::Depth32, {}}};
	QByteArray vertices;
	QByteArray flags;
	// Triangle 0: far, red, covering the left half.
	appendTriangle(&vertices, &flags, {QVector3D(2, 2, 90), QVector3D(2, 46, 90), QVector3D(40, 2, 90)}, qRgb(255, 0, 0));
	// Triangle 1: nearer, highlighted, overlapping triangle 0 on the right.
	appendTriangle(&vertices, &flags, {QVector3D(20, 2, 50), QVector3D(20, 46, 50), QVector3D(62, 24, 50)}, qRgb(0, 255, 0), 1);
	// Triangle 2: nearest, but wound clockwise on screen (seen from behind):
	// culled by back-face culling in either the shader or the fixed function.
	appendTriangle(&vertices, &flags, {QVector3D(44, 30, 40), QVector3D(60, 30, 40), QVector3D(44, 46, 40)}, qRgb(0, 0, 255));
	frame.buffers = {{vertices, 0}, {flags, 0}};
	GpuPass pass;
	pass.colors = {0, 1, 2, -1};
	pass.clear[0].color = {0.0f, 0.0f, 0.0f, 0.0f};
	pass.clear[1].integer = -1;
	pass.depth = 3;
	pass.clearDepth = 0.0f;
	GpuDraw draw;
	draw.program = int(GpuProgram::ModelSurface);
	draw.state.depthTest = true;
	draw.state.depthWrite = true;
	draw.state.depthCompare = GpuCompare::Greater;
	draw.state.cull = gpuCullBack ? GpuCull::Back : GpuCull::None;
	draw.vertexBuffers[0] = {0, 0};
	draw.vertexBuffers[1] = {1, 0};
	draw.count = 9;
	draw.uniforms = surfaceUniforms(pixelProjection(size), false, 0, -1, false, !gpuCullBack);
	pass.draws = {draw};
	frame.passes = {pass};
	frame.readbacks = {0, 1};
	return run(device, frame, 0, 1);
}

// Early-Z ModelSurfaceOpaque program + GpuDraw::firstVertex split draws + zero-copy takeImage().
FrameOutput opaqueSurfaceScene(RenderDevice& device)
{
	const QSize size(64, 48);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 1;
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::Depth32, {}}};
	QByteArray vertices;
	QByteArray flags;
	appendTriangle(&vertices, &flags, {QVector3D(2, 2, 90), QVector3D(2, 46, 90), QVector3D(40, 2, 90)}, qRgb(255, 0, 0));
	appendTriangle(&vertices, &flags, {QVector3D(20, 2, 50), QVector3D(20, 46, 50), QVector3D(62, 24, 50)}, qRgb(0, 255, 0), 1);
	appendTriangle(&vertices, &flags, {QVector3D(44, 30, 40), QVector3D(60, 30, 40), QVector3D(44, 46, 40)}, qRgb(0, 0, 255));
	frame.buffers = {{vertices, 0}, {flags, 0}};
	GpuPass pass;
	pass.colors = {0, 1, -1, -1};
	pass.clear[0].color = {0.0f, 0.0f, 0.0f, 0.0f};
	pass.clear[1].integer = -1;
	pass.depth = 2;
	pass.clearDepth = 0.0f;
	GpuDraw draw0;
	draw0.program = int(GpuProgram::ModelSurfaceOpaque);
	draw0.state.depthTest = true;
	draw0.state.depthWrite = true;
	draw0.state.depthCompare = GpuCompare::Greater;
	draw0.state.cull = GpuCull::Back;
	draw0.vertexBuffers[0] = {0, 0};
	draw0.vertexBuffers[1] = {1, 0};
	draw0.firstVertex = 0;
	draw0.count = 3;
	draw0.uniforms = surfaceUniforms(pixelProjection(size), false, 0, -1, false, false, 0);
	GpuDraw draw1 = draw0;
	draw1.firstVertex = 3;
	draw1.count = 6;
	draw1.uniforms = surfaceUniforms(pixelProjection(size), false, 0, -1, false, false, 0);
	pass.draws = {draw0, draw1};
	frame.passes = {pass};
	frame.readbacks = {0, 1};
	FrameOutput output;
	GpuFrameResult result = device.render(frame);
	if (!result.success) {
		output.error = result.error + QStringLiteral(" / ") + result.errorDetail;
		return output;
	}
	if (GpuReadback* color = result.readback(0)) {
		output.color = color->takeImage();
	}
	if (const GpuReadback* ids = result.readback(1)) {
		output.ids = ids->integers();
	}
	output.ok = !output.color.isNull();
	return output;
}

void checkSurfaceScene(const QString& name, const FrameOutput& output)
{
	if (!expect(output.ok, name + QStringLiteral(": surface frame failed: ") + output.error)) {
		return;
	}
	const QImage& image = output.color;
	expect(image.size() == QSize(64, 48), name + QStringLiteral(": surface image size"));
	// Flat shading at full light: 0.22 + 0.78 = 1, so the surface colour.
	expect(near(image.pixel(8, 24), qRgb(255, 0, 0)), name + QStringLiteral(": far red triangle at (8,24) is ") + hex(image.pixel(8, 24)));
	// Highlighted green triangle: the highlight colour at full light, with
	// hatching where (x + y) mod 8 < 1.2 (pixel centres).
	const QRgb highlight = qRgb(255, 170, 60);
	expect(near(image.pixel(30, 24), highlight), name + QStringLiteral(": near highlighted triangle at (30,24) is ") + hex(image.pixel(30, 24)));
	const QRgb hatched = image.pixel(30, 25); // 30.5 + 25.5 = 56: 56 mod 8 = 0 < 1.2
	expect(qRed(hatched) < 255 && qAlpha(hatched) == 255, name + QStringLiteral(": hatch at (30,25) is ") + hex(hatched));
	expect(qAlpha(image.pixel(52, 40)) == 0, name + QStringLiteral(": culled back face drew ") + hex(image.pixel(52, 40)));
	expect(qAlpha(image.pixel(63, 0)) == 0, name + QStringLiteral(": background is transparent"));
	if (expect(output.ids.size() == 64 * 48, name + QStringLiteral(": id buffer size"))) {
		expect(output.ids.at(24 * 64 + 8) == 0, name + QStringLiteral(": id under the red triangle is %1").arg(output.ids.at(24 * 64 + 8)));
		expect(output.ids.at(24 * 64 + 30) == 1, name + QStringLiteral(": id under the green triangle is %1").arg(output.ids.at(24 * 64 + 30)));
		expect(output.ids.at(40 * 64 + 52) == -1, name + QStringLiteral(": id under the culled triangle is %1").arg(output.ids.at(40 * 64 + 52)));
		expect(output.ids.at(0 * 64 + 63) == -1, name + QStringLiteral(": background id is %1").arg(output.ids.at(63)));
	}
}

// The Levels camera's choices through the model-surface program, as
// model_viewport_render.cpp sets them: a perspective camera at the origin
// looking along +z (40 pixels' focal length) with the far clip's reversed
// depth (core/level_camera_render.h), shading off, the face grid on marked
// triangles, and fog from the eye or, for orthographic views, from an origin
// depth. Three quads: a near red one on the left (gridded), a green one 600
// units ahead on the right, and a blue one 3000 units ahead along the bottom
// (gridded).
enum class CameraVariant {
	// Unshaded, face grid every 32 units (13 pixels on the red quad), far
	// clip at 2000 units.
	UnshadedGridClip,
	// Shaded, fog from the eye between 0 and 1000 units, no far clip.
	PerspectiveFog,
	// Fog counted as an orthographic view does, from a depth 50 units in
	// front of z = 0.
	OrthographicFog,
	// All of them: unshaded, grid every 16 units, fog to 2000, far clip at
	// 2500.
	Combined,
};

const QRgb kCameraFog = qRgb(20, 22, 27);
const QRgb kCameraRed = qRgb(200, 60, 40);
const QRgb kCameraGreen = qRgb(40, 160, 90);
const QRgb kCameraBlue = qRgb(50, 80, 220);

FrameOutput cameraScene(RenderDevice& device, CameraVariant variant)
{
	const QSize size(64, 48);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 5;
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::R32Float, {}}, {GpuFormat::Depth32, {}}};
	QByteArray vertices;
	QByteArray flags;
	// A quad facing the camera at depth z, wound so its normal points at it.
	const auto quad = [&](float x0, float x1, float y0, float y1, float z, QRgb color, quint32 info) {
		appendTriangle(&vertices, &flags, {QVector3D(x0, y0, z), QVector3D(x0, y1, z), QVector3D(x1, y0, z)}, color, 0,
			{QPointF(0, 0), QPointF(0, 0), QPointF(0, 0)}, info);
		appendTriangle(&vertices, &flags, {QVector3D(x1, y0, z), QVector3D(x0, y1, z), QVector3D(x1, y1, z)}, color, 0,
			{QPointF(0, 0), QPointF(0, 0), QPointF(0, 0)}, info);
	};
	// Info bit 5: the face grid is drawn on the triangle.
	quad(-60, -10, -30, 30, 100, kCameraRed, 32u);
	quad(60, 240, -150, 150, 600, kCameraGreen, 0u);
	quad(-1500, 1500, -2600, -1000, 3000, kCameraBlue, 32u);
	frame.buffers = {{vertices, 0}, {flags, 0}};

	CameraUniforms camera;
	double farClip = 0.0;
	bool orthographic = false;
	switch (variant) {
	case CameraVariant::UnshadedGridClip:
		camera.shade = false;
		camera.gridSpacing = 32.0f;
		farClip = 2000.0;
		break;
	case CameraVariant::PerspectiveFog:
		camera.fogEnd = 1000.0f;
		camera.fogColor = kCameraFog;
		camera.fogStrength = 0.8f;
		break;
	case CameraVariant::OrthographicFog:
		orthographic = true;
		camera.fogEnd = 1000.0f;
		camera.fogColor = kCameraFog;
		camera.fogStrength = 0.8f;
		camera.fogOrigin = 50.0f;
		break;
	case CameraVariant::Combined:
		camera.shade = false;
		camera.gridSpacing = 16.0f;
		camera.fogEnd = 2000.0f;
		camera.fogColor = kCameraFog;
		camera.fogStrength = 0.8f;
		farClip = 2500.0;
		break;
	}
	const LevelCameraDepthMapping depth = levelCameraPerspectiveDepth(1.0, farClip);
	const float focal = 40.0f;
	const QMatrix4x4 projection(2.0f * focal / size.width(), 0.0f, 0.0f, 0.0f, //
		0.0f, -2.0f * focal / size.height(), 0.0f, 0.0f, //
		0.0f, 0.0f, float(depth.scale), float(depth.offset), //
		0.0f, 0.0f, 1.0f, 0.0f);
	QByteArray uniforms;
	appendMatrix(&uniforms, projection);
	// The eye at the origin (w = 1), or for the orthographic fog the
	// direction toward the viewer (w = 0), which also settles facing.
	if (orthographic) {
		appendVec4(&uniforms, 0.0f, 0.0f, -1.0f, 0.0f);
	} else {
		appendVec4(&uniforms, 0.0f, 0.0f, 0.0f, 1.0f);
	}
	appendVec4(&uniforms, 0.0f, 0.0f, -1.0f, 0.0f); // light along the eye: full shade
	appendVec4(&uniforms, 0.0f, 0.0f, 0.0f, 110.0f / 255.0f);
	appendVec4(&uniforms, 24.0f / 255.0f, 26.0f / 255.0f, 32.0f / 255.0f, 150.0f / 255.0f);
	appendVec4(&uniforms, 1.0f, 210.0f / 255.0f, 90.0f / 255.0f, 1.0f);
	appendVec4(&uniforms, 1.0f, 170.0f / 255.0f, 60.0f / 255.0f, 1.0f);
	appendVec4(&uniforms, 1.0f, 170.0f / 255.0f, 60.0f / 255.0f, 1.0f);
	appendVec4(&uniforms, 1.0f, 0.0f, 0.0f, 0.0f);
	appendIvec4(&uniforms, -1, 0, 0, 0);
	appendCameraUniforms(&uniforms, camera);

	GpuPass pass;
	pass.colors = {0, 1, 2, -1};
	pass.clear[0].color = {0.0f, 0.0f, 0.0f, 0.0f};
	pass.clear[1].integer = -1;
	pass.depth = 3;
	pass.clearDepth = 0.0f;
	GpuDraw draw;
	draw.program = int(GpuProgram::ModelSurface);
	draw.state.depthTest = true;
	draw.state.depthWrite = true;
	draw.state.depthCompare = GpuCompare::Greater;
	draw.vertexBuffers[0] = {0, 0};
	draw.vertexBuffers[1] = {1, 0};
	draw.count = 18;
	draw.uniforms = uniforms;
	pass.draws = {draw};
	frame.passes = {pass};
	frame.readbacks = {0, 1};
	return run(device, frame, 0, 1);
}

// `color` blended `amount` of the way to the fog colour.
QRgb fogged(QRgb color, double amount)
{
	const auto channel = [amount](int from, int to) { return int(std::lround(from + (to - from) * amount)); };
	return qRgb(channel(qRed(color), qRed(kCameraFog)), channel(qGreen(color), qGreen(kCameraFog)), channel(qBlue(color), qBlue(kCameraFog)));
}

void checkCameraScene(const QString& name, CameraVariant variant, const FrameOutput& output)
{
	if (!expect(output.ok && output.ids.size() == 64 * 48, name + QStringLiteral(": camera frame failed: ") + output.error)) {
		return;
	}
	const QImage& image = output.color;
	const auto id = [&](int x, int y) { return output.ids.at(y * 64 + x); };
	// Sample points: the red quad's left part (8..28, 12..36), the green
	// quad (36..48, 14..34) and the blue one (12..52, 37..47).
	const QPoint red(10, 24), green(42, 24), blue(32, 42);
	expect((id(red.x(), red.y()) == 0 || id(red.x(), red.y()) == 1) && (id(green.x(), green.y()) == 2 || id(green.x(), green.y()) == 3),
		name + QStringLiteral(": the near and middle quads are drawn and picked"));
	const bool clipped = variant == CameraVariant::UnshadedGridClip || variant == CameraVariant::Combined;
	int blueIds = 0;
	for (int y = 37; y < 48; ++y) {
		for (int x = 0; x < 64; ++x) {
			blueIds += id(x, y) == 4 || id(x, y) == 5 ? 1 : 0;
		}
	}
	if (clipped) {
		expect(blueIds == 0 && qAlpha(image.pixel(blue)) == 0, name + QStringLiteral(": the far clip leaves the quad beyond it out (%1 ids, %2)").arg(blueIds).arg(hex(image.pixel(blue))));
	} else {
		expect(blueIds > 100, name + QStringLiteral(": without a far clip the far quad is drawn (%1 ids)").arg(blueIds));
	}
	switch (variant) {
	case CameraVariant::UnshadedGridClip: {
		expect(near(image.pixel(green), kCameraGreen), name + QStringLiteral(": an unshaded face shows its colour, not ") + hex(image.pixel(green)));
		// The face grid draws lines on the red quad only.
		int lines = 0;
		for (int y = 13; y < 36; ++y) {
			for (int x = 9; x < 28; ++x) {
				lines += near(image.pixel(x, y), kCameraRed, 2) ? 0 : 1;
			}
		}
		expect(lines > 0 && lines < 19 * 23, name + QStringLiteral(": the face grid crosses the red quad in %1 pixels").arg(lines));
		int greenOff = 0;
		for (int y = 15; y < 34; ++y) {
			for (int x = 37; x < 47; ++x) {
				greenOff += near(image.pixel(x, y), kCameraGreen, 2) ? 0 : 1;
			}
		}
		expect(greenOff == 0, name + QStringLiteral(": an unmarked face has no grid (%1 pixels)").arg(greenOff));
		break;
	}
	case CameraVariant::PerspectiveFog:
		// The blue quad is 3000 units away, past the fog's end: 80% fog.
		expect(near(image.pixel(blue), fogged(kCameraBlue, 0.8), 3), name + QStringLiteral(": fog beyond its end is ") + hex(image.pixel(blue)));
		break;
	case CameraVariant::OrthographicFog: {
		// Depth 600 plus the origin's 50 of 1000 units: 65% of the ramp.
		const QRgb wanted = fogged(kCameraGreen, 0.8 * 0.65);
		expect(near(image.pixel(green), wanted, 3), name + QStringLiteral(": orthographic fog is ") + hex(image.pixel(green)) + QStringLiteral(", not ") + hex(wanted));
		break;
	}
	case CameraVariant::Combined:
		break;
	}
}

// A skin with alpha: opaque, translucent and transparent texels, sampled
// with nearest filtering, peeled into layers and composited.
FrameOutput translucentScene(RenderDevice& device)
{
	const QSize size(32, 32);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 2;
	// 0 colour, 1 ids, 2 opaque depth, 3 depth, 4 layer colour, 5/6 layer
	// depth, 7 accumulation.
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::R32Float, {}}, {GpuFormat::Depth32, {}}, {GpuFormat::Rgba8, {}},
		{GpuFormat::R32Float, {}}, {GpuFormat::R32Float, {}}, {GpuFormat::Rgba8, {}}};
	QImage skin(2, 1, QImage::Format_ARGB32_Premultiplied);
	skin.setPixel(0, 0, qPremultiply(qRgba(0, 0, 255, 128)));
	skin.setPixel(1, 0, qPremultiply(qRgba(255, 255, 0, 0)));
	QImage opaqueSkin(1, 1, QImage::Format_ARGB32_Premultiplied);
	opaqueSkin.fill(qRgb(200, 200, 200));
	frame.textures = {{{skin}, 0}, {{opaqueSkin}, 0}};
	QByteArray vertices;
	QByteArray flags;
	// Triangles 0, 1: an opaque grey quad, far.
	appendTriangle(&vertices, &flags, {QVector3D(0, 0, 90), QVector3D(0, 32, 90), QVector3D(32, 0, 90)}, qRgb(0, 0, 0), 0,
		{QPointF(0.5, 0.5), QPointF(0.5, 0.5), QPointF(0.5, 0.5)});
	appendTriangle(&vertices, &flags, {QVector3D(32, 0, 90), QVector3D(0, 32, 90), QVector3D(32, 32, 90)}, qRgb(0, 0, 0), 0,
		{QPointF(0.5, 0.5), QPointF(0.5, 0.5), QPointF(0.5, 0.5)});
	// Triangles 2, 3: nearer, the half-transparent blue texel on the left
	// and the fully transparent texel on the right.
	appendTriangle(&vertices, &flags, {QVector3D(0, 0, 50), QVector3D(0, 32, 50), QVector3D(16, 0, 50)}, qRgb(0, 0, 0), 0,
		{QPointF(0.25, 0.5), QPointF(0.25, 0.5), QPointF(0.25, 0.5)});
	appendTriangle(&vertices, &flags, {QVector3D(16, 0, 50), QVector3D(16, 32, 50), QVector3D(32, 0, 50)}, qRgb(0, 0, 0), 0,
		{QPointF(0.75, 0.5), QPointF(0.75, 0.5), QPointF(0.75, 0.5)});
	frame.buffers = {{vertices, 0}, {flags, 0}};
	const QMatrix4x4 projection = pixelProjection(size);
	GpuSampler nearest;
	nearest.minFilter = GpuFilter::Nearest;
	nearest.magFilter = GpuFilter::Nearest;
	const auto surfaceDraw = [&](int first, int count, int texture, int passKind) {
		GpuDraw draw;
		draw.program = int(GpuProgram::ModelSurface);
		draw.state.depthTest = true;
		draw.state.depthWrite = true;
		draw.state.depthCompare = GpuCompare::Greater;
		draw.vertexBuffers[0] = {0, qint64(first) * 3 * 44};
		draw.vertexBuffers[1] = {1, qint64(first) * 3 * 4};
		draw.count = count * 3;
		draw.uniforms = surfaceUniforms(projection, true, passKind, -1, false, false, first);
		draw.textures[0] = GpuTextureRef::texture(texture, nearest);
		if (passKind > 0) {
			draw.textures[1] = GpuTextureRef::target(2);
		}
		if (passKind == 2) {
			draw.textures[2] = GpuTextureRef::target(5);
		}
		return draw;
	};
	GpuPass opaque;
	opaque.colors = {0, 1, 2, -1};
	opaque.clear[1].integer = -1;
	opaque.depth = 3;
	opaque.draws = {surfaceDraw(0, 2, 1, 0), surfaceDraw(2, 2, 0, 0)};
	GpuPass layer;
	layer.colors = {4, 1, 5, -1};
	layer.colorLoad = {GpuLoad::Clear, GpuLoad::Load, GpuLoad::Clear, GpuLoad::Clear};
	layer.depth = 3;
	layer.depthLoad = GpuLoad::Clear;
	layer.draws = {surfaceDraw(2, 2, 0, 1)};
	GpuDraw under;
	under.program = int(GpuProgram::Composite);
	under.count = 3;
	under.state.blend = true;
	under.state.sourceColor = GpuBlend::OneMinusDestinationAlpha;
	under.state.destinationColor = GpuBlend::One;
	under.state.sourceAlpha = GpuBlend::OneMinusDestinationAlpha;
	under.state.destinationAlpha = GpuBlend::One;
	QByteArray identity;
	appendVec4(&identity, 1, 1, 1, 1);
	appendVec4(&identity, 0, 0, 0, 0);
	under.uniforms = identity;
	under.textures[0] = GpuTextureRef::target(4);
	GpuPass accumulateLayer;
	accumulateLayer.colors = {7, -1, -1, -1};
	accumulateLayer.draws = {under};
	GpuDraw opaqueUnder = under;
	opaqueUnder.textures[0] = GpuTextureRef::target(0);
	GpuPass accumulateOpaque;
	accumulateOpaque.colors = {7, -1, -1, -1};
	accumulateOpaque.colorLoad[0] = GpuLoad::Load;
	accumulateOpaque.draws = {opaqueUnder};
	frame.passes = {opaque, layer, accumulateLayer, accumulateOpaque};
	frame.readbacks = {7, 1};
	return run(device, frame, 7, 1);
}

void checkTranslucentScene(const QString& name, const FrameOutput& output)
{
	if (!expect(output.ok, name + QStringLiteral(": translucent frame failed: ") + output.error)) {
		return;
	}
	const QRgb left = output.color.pixel(3, 16);
	const QRgb right = output.color.pixel(28, 16);
	// Light factor at full shade is 1: half blue over opaque grey.
	const QRgb expected = qRgba(100, 100, 228, 255);
	expect(near(left, expected, 2), name + QStringLiteral(": translucent blue over grey is ") + hex(left) + QStringLiteral(", expected ") + hex(expected));
	expect(near(right, qRgb(200, 200, 200), 1), name + QStringLiteral(": transparent texel left grey ") + hex(right));
	if (expect(output.ids.size() == 32 * 32, name + QStringLiteral(": translucent id buffer size"))) {
		const int leftId = output.ids.at(16 * 32 + 3);
		const int rightId = output.ids.at(16 * 32 + 28);
		expect(leftId == 2, name + QStringLiteral(": nearest translucent triangle picks first (%1)").arg(leftId));
		expect(rightId == 1, name + QStringLiteral(": a transparent texel never picks (%1)").arg(rightId));
	}
}

// One horizontal and one selected diagonal segment, in pixels.
FrameOutput wireScene(RenderDevice& device)
{
	const QSize size(48, 32);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 3;
	frame.targets = {{GpuFormat::Rgba8, {}}};
	QByteArray instances;
	const auto segment = [&](QVector3D a, QVector3D b, quint32 selected) {
		append(&instances, a.x());
		append(&instances, a.y());
		append(&instances, a.z());
		append(&instances, b.x());
		append(&instances, b.y());
		append(&instances, b.z());
		append(&instances, selected);
	};
	segment(QVector3D(4, 8.5f, 0), QVector3D(44, 8.5f, 0), 0);
	segment(QVector3D(4, 28, 0), QVector3D(44, 14, 0), 1);
	frame.buffers = {{instances, 0}};
	QByteArray uniforms;
	QMatrix4x4 projection = pixelProjection(size);
	appendMatrix(&uniforms, projection);
	appendVec4(&uniforms, size.width(), size.height(), -1.0e30f, 0.0f);
	appendVec4(&uniforms, 214.0f / 255.0f, 222.0f / 255.0f, 234.0f / 255.0f, 1.0f);
	appendVec4(&uniforms, 1.0f, 170.0f / 255.0f, 60.0f / 255.0f, 1.0f);
	appendVec4(&uniforms, 1.0f, 2.4f, 4.0f, 2.0f);
	GpuDraw draw;
	draw.program = int(GpuProgram::ModelWire);
	draw.count = 6;
	draw.instances = 2;
	draw.vertexBuffers[1] = {0, 0};
	draw.uniforms = uniforms;
	draw.state.blend = true;
	draw.state.sourceColor = GpuBlend::One;
	draw.state.destinationColor = GpuBlend::OneMinusSourceAlpha;
	draw.state.sourceAlpha = GpuBlend::One;
	draw.state.destinationAlpha = GpuBlend::OneMinusSourceAlpha;
	GpuPass pass;
	pass.colors = {0, -1, -1, -1};
	pass.draws = {draw};
	frame.passes = {pass};
	frame.readbacks = {0};
	return run(device, frame, 0);
}

void checkWireScene(const QString& name, const FrameOutput& output)
{
	if (!expect(output.ok, name + QStringLiteral(": wire frame failed: ") + output.error)) {
		return;
	}
	// A one-pixel line centred on row 8's centre covers that row fully.
	expect(near(output.color.pixel(20, 8), qRgb(214, 222, 234)), name + QStringLiteral(": wire row is ") + hex(output.color.pixel(20, 8)));
	expect(qAlpha(output.color.pixel(20, 6)) == 0, name + QStringLiteral(": wire stays thin"));
	int selected = 0;
	for (int y = 12; y < 30; ++y) {
		for (int x = 0; x < 48; ++x) {
			const QRgb pixel = output.color.pixel(x, y);
			selected += qAlpha(pixel) > 0 && qRed(pixel) > qBlue(pixel) + 40;
		}
	}
	expect(selected > 30, name + QStringLiteral(": selected dashes drew %1 pixels").arg(selected));
}

// Cached wireframe geometry with GPU back-face culling (ModelWireCulled):
// ordinary pass + selected pass over the same cached buffers.
FrameOutput wireCulledScene(RenderDevice& device)
{
	const QSize size(48, 32);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 3;
	frame.targets = {{GpuFormat::Rgba8, {}}};
	QByteArray edges;
	QByteArray edgeFlags;
	const auto addEdge = [&](QVector3D a, QVector3D b, QVector4D plane0, QVector4D plane1, quint32 flags) {
		const float values[14] = {
			a.x(), a.y(), a.z(),
			b.x(), b.y(), b.z(),
			plane0.x(), plane0.y(), plane0.z(), plane0.w(),
			plane1.x(), plane1.y(), plane1.z(), plane1.w(),
		};
		edges.append(reinterpret_cast<const char*>(values), sizeof(values));
		append(&edgeFlags, flags);
	};
	// Orthographic eye towards viewer is (0, 0, -1). Plane normal (0, 0, -1) faces viewer; (0, 0, +1) faces away.
	// Edge 0 (row 6.5): front-facing ordinary edge -> drawn in ordinary wire colour.
	addEdge(QVector3D(4, 6.5f, 0), QVector3D(44, 6.5f, 0), QVector4D(0, 0, -1, 0), QVector4D(0, 0, 0, 0), 8u);
	// Edge 1 (row 14.5): back-facing only (cull=1) -> must be culled (transparent).
	addEdge(QVector3D(4, 14.5f, 0), QVector3D(44, 14.5f, 0), QVector4D(0, 0, 1, 0), QVector4D(0, 0, 1, 0), 8u | 16u);
	// Edge 2 (row 20.5): silhouette (one front, one back) -> drawn in ordinary wire colour.
	addEdge(QVector3D(4, 20.5f, 0), QVector3D(44, 20.5f, 0), QVector4D(0, 0, 1, 0), QVector4D(0, 0, -1, 0), 8u | 16u);
	// Edge 3 (row 26.5): front-facing selected edge -> drawn in selected pass over ordinary pass.
	addEdge(QVector3D(4, 26.5f, 0), QVector3D(44, 26.5f, 0), QVector4D(0, 0, -1, 0), QVector4D(0, 0, 0, 0), 8u | 1u);
	frame.buffers = {{edges, 0}, {edgeFlags, 0}};
	const QMatrix4x4 projection = pixelProjection(size);
	const auto wireDraw = [&](bool selectedPass) {
		QByteArray uniforms;
		appendMatrix(&uniforms, projection);
		appendVec4(&uniforms, size.width(), size.height(), -1.0e30f, 0.0f);
		appendVec4(&uniforms, 214.0f / 255.0f, 222.0f / 255.0f, 234.0f / 255.0f, 1.0f);
		appendVec4(&uniforms, 1.0f, 170.0f / 255.0f, 60.0f / 255.0f, 1.0f);
		appendVec4(&uniforms, 1.0f, 2.4f, 4.0f, 2.0f);
		appendVec4(&uniforms, 0.0f, 0.0f, -1.0f, 0.0f); // orthographic eye
		appendVec4(&uniforms, 1.0f, 0.0f, selectedPass ? 1.0f : 0.0f, 0.0f);
		GpuDraw draw;
		draw.program = int(GpuProgram::ModelWireCulled);
		draw.count = 6;
		draw.instances = 4;
		draw.vertexBuffers[0] = {0, 0};
		draw.vertexBuffers[1] = {1, 0};
		draw.uniforms = uniforms;
		draw.state.blend = true;
		draw.state.sourceColor = GpuBlend::One;
		draw.state.destinationColor = GpuBlend::OneMinusSourceAlpha;
		draw.state.sourceAlpha = GpuBlend::One;
		draw.state.destinationAlpha = GpuBlend::OneMinusSourceAlpha;
		return draw;
	};
	GpuPass pass;
	pass.colors = {0, -1, -1, -1};
	pass.draws = {wireDraw(false), wireDraw(true)};
	frame.passes = {pass};
	frame.readbacks = {0};
	return run(device, frame, 0);
}

void checkWireCulledScene(const QString& name, const FrameOutput& output)
{
	if (!expect(output.ok, name + QStringLiteral(": culled wire frame failed: ") + output.error)) {
		return;
	}
	expect(near(output.color.pixel(20, 6), qRgb(214, 222, 234)), name + QStringLiteral(": front edge drew ") + hex(output.color.pixel(20, 6)));
	expect(qAlpha(output.color.pixel(20, 14)) == 0, name + QStringLiteral(": back-facing edge culled, drew ") + hex(output.color.pixel(20, 14)));
	expect(near(output.color.pixel(20, 20), qRgb(214, 222, 234)), name + QStringLiteral(": silhouette edge drew ") + hex(output.color.pixel(20, 20)));
	int selectedPixels = 0;
	for (int x = 4; x < 44; ++x) {
		const QRgb pixel = output.color.pixel(x, 26);
		selectedPixels += qAlpha(pixel) > 0 && qRed(pixel) > qBlue(pixel) + 40;
	}
	expect(selectedPixels > 10, name + QStringLiteral(": selected edge drew %1 highlighted pixels").arg(selectedPixels));
}

// Mip levels chosen by explicit sizes, a cached texture reused across frames.
// A zero key caches nothing.
GpuFrame mipFrame(quint64 cacheKey)
{
	const QSize size(16, 16);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 4;
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::R32Float, {}}, {GpuFormat::Depth32, {}}};
	QImage level0(64, 64, QImage::Format_ARGB32_Premultiplied);
	level0.fill(qRgb(255, 0, 0));
	QVector<QImage> levels {level0};
	const QRgb colors[] = {qRgb(0, 255, 0), qRgb(0, 0, 255), qRgb(255, 255, 0), qRgb(0, 255, 255), qRgb(255, 0, 255), qRgb(255, 255, 255)};
	int side = 32;
	for (const QRgb color : colors) {
		QImage level(side, side, QImage::Format_ARGB32_Premultiplied);
		level.fill(color);
		levels.append(level);
		side = std::max(1, side / 2);
	}
	frame.textures = {{levels, cacheKey}};
	QByteArray vertices;
	QByteArray flags;
	// 16 pixels across for 4 texture repeats of a 64 texel image: 16 texels
	// a pixel, mip level 4 (cyan).
	appendTriangle(&vertices, &flags, {QVector3D(0, 0, 90), QVector3D(0, 16, 90), QVector3D(16, 0, 90)}, qRgb(0, 0, 0), 0,
		{QPointF(0, 0), QPointF(0, 4), QPointF(4, 0)});
	appendTriangle(&vertices, &flags, {QVector3D(16, 0, 90), QVector3D(0, 16, 90), QVector3D(16, 16, 90)}, qRgb(0, 0, 0), 0,
		{QPointF(4, 0), QPointF(0, 4), QPointF(4, 4)});
	frame.buffers = {{vertices, cacheKey}, {flags, cacheKey != 0 ? cacheKey + 1 : 0}};
	GpuSampler mip;
	mip.minFilter = GpuFilter::Nearest;
	mip.magFilter = GpuFilter::Nearest;
	mip.mipmap = GpuMipmap::Nearest;
	GpuDraw draw;
	draw.program = int(GpuProgram::ModelSurface);
	draw.state.depthTest = true;
	draw.state.depthWrite = true;
	draw.state.depthCompare = GpuCompare::Greater;
	draw.vertexBuffers[0] = {0, 0};
	draw.vertexBuffers[1] = {1, 0};
	draw.count = 6;
	draw.uniforms = surfaceUniforms(pixelProjection(size), true);
	draw.textures[0] = GpuTextureRef::texture(0, mip);
	GpuPass pass;
	pass.colors = {0, 1, 2, -1};
	pass.clear[1].integer = -1;
	pass.depth = 3;
	pass.draws = {draw};
	frame.passes = {pass};
	frame.readbacks = {0};
	return frame;
}

FrameOutput mipScene(RenderDevice& device, quint64 cacheKey)
{
	return run(device, mipFrame(cacheKey), 0);
}

void checkMipScene(const QString& name, const FrameOutput& first, const FrameOutput& second)
{
	if (!expect(first.ok && second.ok, name + QStringLiteral(": mip frames failed: ") + first.error + second.error)) {
		return;
	}
	expect(near(first.color.pixel(8, 8), qRgb(0, 255, 255)), name + QStringLiteral(": minified texture uses level 4: ") + hex(first.color.pixel(8, 8)));
	expect(first.color == second.color, name + QStringLiteral(": a cached upload renders the same frame again"));
}

// A frame cancelled after the device has made room for its cached uploads,
// but before their contents are copied, must not leave them cached: the next
// frame with the same keys has to draw what a frame that caches nothing
// draws. The cancel is timed to land while the device prepares the frame; a
// large texture nothing samples keeps it preparing for long enough to hit.
// `mustLand` makes a run where no cancel lands there a failure.
void checkCancelledUploads(const QString& name, RenderDevice& device, bool mustLand)
{
	const FrameOutput reference = run(device, mipFrame(0), 0);
	if (!expect(reference.ok, name + QStringLiteral(": the uncached mip frame failed: ") + reference.error)) {
		return;
	}
	QImage ballast(2048, 2048, QImage::Format_ARGB32_Premultiplied);
	ballast.fill(qRgb(90, 90, 90));
	const auto slowFrame = [&ballast](quint64 cacheKey) {
		GpuFrame frame = mipFrame(cacheKey);
		GpuTextureData unused;
		unused.levels = {ballast};
		frame.textures.append(unused);
		return frame;
	};
	const GpuFrameResult whole = device.render(slowFrame(0));
	if (!expect(whole.success, name + QStringLiteral(": the slow mip frame failed: ") + whole.error + QStringLiteral(" / ") + whole.errorDetail)) {
		return;
	}
	// A cancel seen before the device starts on the frame comes back at once;
	// one seen between its passes comes back after the preparation.
	const double preparing = 0.1;
	double delay = whole.milliseconds / 4.0;
	int landed = 0;
	int attempts = 0;
	for (; attempts < 60 && landed < 3; ++attempts) {
		const quint64 cacheKey = 2000 + quint64(attempts) * 2;
		std::atomic_bool cancel {false};
		std::atomic_bool started {false};
		std::thread canceller([&cancel, &started, delay]() {
			while (!started.load()) {
				std::this_thread::yield();
			}
			QElapsedTimer clock;
			clock.start();
			// Spun, not slept: the delay is a fraction of a frame.
			while (double(clock.nsecsElapsed()) / 1.0e6 < delay) {
				std::this_thread::yield();
			}
			cancel.store(true);
		});
		const GpuFrame frame = slowFrame(cacheKey);
		started.store(true);
		const GpuFrameResult result = device.render(frame, &cancel);
		canceller.join();
		if (result.success) {
			// Too late: the frame finished, and its uploads are rightly cached.
			delay /= 2.0;
			continue;
		}
		if (!expect(result.cancelled, name + QStringLiteral(": a frame cancelled while it was prepared failed instead: ") + result.error + QStringLiteral(" / ") + result.errorDetail)) {
			return;
		}
		if (result.milliseconds < preparing) {
			// Too early: the device never started on the frame.
			delay = delay * 1.5 + 0.2;
			continue;
		}
		++landed;
		const FrameOutput after = run(device, mipFrame(cacheKey), 0);
		if (!expect(after.ok, name + QStringLiteral(": the frame after a cancelled one failed: ") + after.error)) {
			return;
		}
		expect(after.color == reference.color,
			name + QStringLiteral(": after a frame cancelled mid-way, its cached texture and buffers are uploaded again (centre pixel %1, expected %2)")
					   .arg(hex(after.color.pixel(8, 8)), hex(reference.color.pixel(8, 8))));
		// And once more from the cache the completed frame filled.
		const FrameOutput cached = run(device, mipFrame(cacheKey), 0);
		expect(cached.ok && cached.color == reference.color, name + QStringLiteral(": the uploads cached after a cancelled frame draw the same pixels"));
	}
	std::printf("%s: %d frame(s) cancelled while being prepared, then drawn again (%d attempts)\n", qPrintable(name), landed, attempts);
	std::fflush(stdout);
	expect(landed > 0 || !mustLand, name + QStringLiteral(": no cancel landed while a frame was being prepared, so cancelled uploads went unchecked"));
}

// Fixed-function culling: counter-clockwise on screen is the front.
FrameOutput windingScene(RenderDevice& device, GpuCull cull)
{
	const QSize size(16, 8);
	GpuFrame frame;
	frame.size = size;
	frame.owner = 5;
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::R32Float, {}}};
	QByteArray vertices;
	QByteArray flags;
	// Left: counter-clockwise as seen on screen (y down): top-left,
	// bottom-left, top-right. Right: the same corners clockwise.
	appendTriangle(&vertices, &flags, {QVector3D(0, 0, 90), QVector3D(0, 8, 90), QVector3D(8, 0, 90)}, qRgb(255, 255, 255));
	appendTriangle(&vertices, &flags, {QVector3D(8, 0, 90), QVector3D(16, 0, 90), QVector3D(8, 8, 90)}, qRgb(255, 255, 255));
	frame.buffers = {{vertices, 0}, {flags, 0}};
	GpuDraw draw;
	draw.program = int(GpuProgram::ModelSurface);
	draw.state.cull = cull;
	draw.vertexBuffers[0] = {0, 0};
	draw.vertexBuffers[1] = {1, 0};
	draw.count = 6;
	// The shader's own culling is off, so only the fixed function culls.
	draw.uniforms = surfaceUniforms(pixelProjection(size), false);
	GpuPass pass;
	pass.colors = {0, 1, 2, -1};
	pass.clear[1].integer = -1;
	pass.draws = {draw};
	frame.passes = {pass};
	frame.readbacks = {0};
	return run(device, frame, 0);
}

void checkWinding(const QString& name, RenderDevice& device)
{
	const FrameOutput back = windingScene(device, GpuCull::Back);
	const FrameOutput front = windingScene(device, GpuCull::Front);
	if (!expect(back.ok && front.ok, name + QStringLiteral(": winding frames failed: ") + back.error + front.error)) {
		return;
	}
	// Pixel centres (2.5, 2.5) and (10.5, 2.5) lie inside the left and right
	// triangles.
	expect(qAlpha(back.color.pixel(2, 2)) == 255 && qAlpha(back.color.pixel(10, 2)) == 0,
		name + QStringLiteral(": culling back faces keeps the counter-clockwise triangle (%1, %2)").arg(hex(back.color.pixel(2, 2)), hex(back.color.pixel(10, 2))));
	expect(qAlpha(front.color.pixel(2, 2)) == 0 && qAlpha(front.color.pixel(10, 2)) == 255,
		name + QStringLiteral(": culling front faces keeps the clockwise triangle (%1, %2)").arg(hex(front.color.pixel(2, 2)), hex(front.color.pixel(10, 2))));
}

void checkFormats(const QString& name, RenderDevice& device)
{
	GpuFrame frame;
	frame.size = QSize(8, 4);
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::Rgba16, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::R32Float, {}}};
	GpuPass pass;
	pass.colors = {0, 1, 2, 3};
	pass.clear[0].color = {1.0f, 0.5f, 0.25f, 1.0f};
	pass.clear[1].color = {0.0f, 1.0f, 0.0f, 0.5f};
	pass.clear[2].integer = 12345;
	pass.clear[3].color = {0.75f, 0.0f, 0.0f, 0.0f};
	frame.passes = {pass};
	frame.readbacks = {0, 1, 2, 3};
	const GpuFrameResult result = device.render(frame);
	if (!expect(result.success, name + QStringLiteral(": clear frame failed: ") + result.error + QStringLiteral(" / ") + result.errorDetail)) {
		return;
	}
	const QImage rgba8 = result.readback(0)->image(QImage::Format_ARGB32);
	expect(near(rgba8.pixel(3, 2), qRgba(255, 128, 64, 255)), name + QStringLiteral(": Rgba8 clear reads ") + hex(rgba8.pixel(3, 2)));
	const QImage rgba16 = result.readback(1)->image(QImage::Format_ARGB32);
	expect(near(rgba16.pixel(0, 0), qRgba(0, 255, 0, 128)), name + QStringLiteral(": Rgba16 clear reads ") + hex(rgba16.pixel(0, 0)));
	const QVector<int> integers = result.readback(2)->integers();
	expect(integers.size() == 32 && integers.at(31) == 12345, name + QStringLiteral(": R32Int clear"));
	const QVector<float> floats = result.readback(3)->floats();
	expect(floats.size() == 32 && std::abs(floats.at(0) - 0.75f) < 1e-6f, name + QStringLiteral(": R32Float clear"));
}

void checkMalformed(const QString& name, RenderDevice& device)
{
	GpuFrame frame;
	frame.size = QSize(4, 4);
	frame.targets = {{GpuFormat::Rgba8, {}}};
	GpuPass pass;
	pass.colors = {0, -1, -1, -1};
	GpuDraw draw;
	draw.program = int(GpuProgram::ModelSurface);
	draw.count = 3;
	draw.vertexBuffers[0] = {7, 0};
	pass.draws = {draw};
	frame.passes = {pass};
	const GpuFrameResult result = device.render(frame);
	expect(!result.success && !result.error.isEmpty() && result.errorDetail.contains(QStringLiteral("vertex buffer")),
		name + QStringLiteral(": a frame reading a missing buffer is refused: ") + result.errorDetail);
	std::atomic_bool cancelled {true};
	const GpuFrameResult skipped = device.render(frame, &cancelled);
	expect(skipped.cancelled && !skipped.success, name + QStringLiteral(": a cancelled frame is skipped"));
	// firstVertex out of range or overflowing the vertex buffer must be rejected.
	GpuFrame badFirst = frame;
	badFirst.buffers = {{QByteArray(3 * 44, '\0'), 0}, {QByteArray(3 * 4, '\0'), 0}};
	badFirst.passes[0].draws[0].vertexBuffers[0] = {0, 0};
	badFirst.passes[0].draws[0].vertexBuffers[1] = {1, 0};
	badFirst.passes[0].draws[0].firstVertex = 3;
	const GpuFrameResult overflow = device.render(badFirst);
	expect(!overflow.success && !overflow.error.isEmpty(), name + QStringLiteral(": firstVertex overflowing buffer is refused"));
	badFirst.passes[0].draws[0].firstVertex = -1;
	const GpuFrameResult negative = device.render(badFirst);
	expect(!negative.success && !negative.error.isEmpty(), name + QStringLiteral(": negative firstVertex is refused"));
}

// The device thread on its own: a device that starts at once and draws
// nothing, so stopping and starting it does not involve a graphics driver.
class IdleDevice final : public render_detail::DeviceThread {
public:
	IdleDevice()
		: DeviceThread(RenderBackend::Vulkan)
	{
	}
	~IdleDevice() override { stop(); }

protected:
	bool startDevice(RenderDeviceInfo* info) override
	{
		info->deviceName = QStringLiteral("idle");
		return true;
	}
	void stopDevice() override {}
	GpuFrameResult renderFrame(const GpuFrame&, const std::atomic_bool*) override
	{
		GpuFrameResult result;
		result.success = true;
		return result;
	}
	void releaseOwnerOnDevice(quint64) override {}
	[[nodiscard]] bool formatSupportedOnDevice(GpuFormat) const override { return true; }
};

// A device stopped while another thread is between finding it running and
// queuing a frame (what resetRenderBackend() and a retired lost device do to
// a view that is drawing): render() has to come back, with an error, rather
// than wait on a device thread that has already left. One thread draws in a
// loop on the device it is handed while this one stops it at varying moments.
// The frame is slow to check (every index of three draws is read), so a stop
// usually lands in that gap.
void checkStopWhileRendering()
{
	const QString name = QStringLiteral("device thread");
	const QSize size(8, 8);
	GpuFrame frame;
	frame.size = size;
	frame.targets = {{GpuFormat::Rgba8, {}}, {GpuFormat::R32Int, {}}, {GpuFormat::R32Float, {}}};
	QByteArray vertices;
	QByteArray flags;
	appendTriangle(&vertices, &flags, {QVector3D(0, 0, 90), QVector3D(0, 8, 90), QVector3D(8, 0, 90)}, qRgb(255, 255, 255));
	// Every index names vertex 0: nothing to rasterise.
	const int indexCount = 600000;
	frame.buffers = {{vertices, 0}, {flags, 0}, {QByteArray(qsizetype(indexCount) * 4, '\0'), 0}};
	GpuDraw draw;
	draw.program = int(GpuProgram::ModelSurface);
	draw.vertexBuffers[0] = {0, 0};
	draw.vertexBuffers[1] = {1, 0};
	draw.indexBuffer = {2, 0};
	draw.count = indexCount;
	draw.uniforms = surfaceUniforms(pixelProjection(size), false);
	GpuPass pass;
	pass.colors = {0, 1, 2, -1};
	pass.clear[1].integer = -1;
	pass.draws = {draw, draw, draw};
	frame.passes = {pass};
	std::mutex handover;
	std::shared_ptr<IdleDevice> current = std::make_shared<IdleDevice>();
	const GpuFrameResult first = current->render(frame, nullptr);
	if (!expect(first.success, name + QStringLiteral(": the indexed frame failed: ") + first.error + QStringLiteral(" / ") + first.errorDetail)) {
		return;
	}

	std::atomic_bool finish {false};
	std::atomic_bool finished {false};
	std::atomic<int> drawn {0};
	std::atomic<int> refused {0};
	std::atomic<int> unexplained {0};
	std::thread worker([&]() {
		while (!finish.load()) {
			std::shared_ptr<IdleDevice> device;
			{
				std::lock_guard lock(handover);
				device = current;
			}
			const GpuFrameResult result = device->render(frame, nullptr);
			if (result.success) {
				++drawn;
			} else {
				++refused;
				if (result.error.isEmpty()) {
					++unexplained;
				}
				std::this_thread::yield();
			}
		}
		finished.store(true);
	});
	// Generous for a busy machine: each wait below normally ends within milliseconds.
	const qint64 patienceMilliseconds = 30000;
	const auto waitUntil = [patienceMilliseconds](const auto& reached) {
		QElapsedTimer clock;
		clock.start();
		while (!reached() && clock.elapsed() < patienceMilliseconds) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
		return reached();
	};
	bool returned = true;
	int stops = 0;
	quint32 random = 20261117u;
	for (int round = 0; round < 60 && returned; ++round) {
		// Wait for a frame from the device now running, then stop it a varying
		// moment later, while the worker is on its next ones.
		const int before = drawn.load();
		returned = waitUntil([&drawn, before]() { return drawn.load() > before; });
		if (!returned) {
			break;
		}
		random = random * 1664525u + 1013904223u;
		const qint64 pauseMicroseconds = qint64((random >> 16) % 3000u);
		QElapsedTimer clock;
		clock.start();
		while (clock.nsecsElapsed() / 1000 < pauseMicroseconds) {
			std::this_thread::yield();
		}
		std::shared_ptr<IdleDevice> stopped;
		{
			std::lock_guard lock(handover);
			stopped = current;
		}
		stopped->stop();
		++stops;
		// The stopped device now refuses every frame; a render() left waiting
		// on it shows as no further refusals.
		const int refusedBefore = refused.load();
		returned = waitUntil([&refused, refusedBefore]() { return refused.load() > refusedBefore; });
		if (!returned) {
			break;
		}
		const std::shared_ptr<IdleDevice> next = std::make_shared<IdleDevice>();
		std::lock_guard lock(handover);
		current = next;
	}
	finish.store(true);
	returned = returned && waitUntil([&finished]() { return finished.load(); });
	if (!returned) {
		// The worker is waiting on a device that will never answer, so it cannot
		// be joined; leave without the usual shutdown.
		std::fprintf(stderr, "FAIL: %s: render() did not return after its device was stopped (%d stops, %d frames drawn, %d refused)\n", qPrintable(name),
			stops, drawn.load(), refused.load());
		std::fflush(stderr);
		std::_Exit(1);
	}
	worker.join();
	std::printf("%s: %d frame(s) drawn and %d refused across %d stops\n", qPrintable(name), drawn.load(), refused.load(), stops);
	std::fflush(stdout);
	expect(stops == 60, name + QStringLiteral(": every round drew a frame and stopped its device (%1 of 60)").arg(stops));
	expect(unexplained.load() == 0, name + QStringLiteral(": a frame refused by a stopped device says why (%1 did not)").arg(unexplained.load()));
}

} // namespace

int main(int argc, char** argv)
{
	QGuiApplication application(argc, argv);
	prepareRenderBackends();
	const QStringList required = qEnvironmentVariable("SLOPSTUDIO_RENDER_REQUIRE").split(QLatin1Char(','), Qt::SkipEmptyParts);
	expect(gpuProgramCount() == int(GpuProgram::Count), QStringLiteral("program table size"));
	for (int program = 0; program < gpuProgramCount(); ++program) {
		const GpuProgramInfo* info = gpuProgramInfo(program);
		expect(info && info->vertexGlsl && info->fragmentGlsl && info->vertexSpirvWords > 5 && info->fragmentSpirvWords > 5
				&& info->vertexSpirv[0] == 0x07230203u && info->fragmentSpirv[0] == 0x07230203u,
			QStringLiteral("program %1 has OpenGL text and SPIR-V").arg(program));
	}
	RenderBackendChoice choice = RenderBackendChoice::Automatic;
	expect(renderBackendChoiceFromId(QStringLiteral(" Vulkan "), &choice) && choice == RenderBackendChoice::Vulkan, QStringLiteral("choice ids parse"));
	expect(!renderBackendChoiceFromId(QStringLiteral("software"), &choice), QStringLiteral("there is no software choice"));
	checkStopWhileRendering();

	struct Run {
		RenderBackend backend;
		FrameOutput surface;
		FrameOutput surfaceCulled;
		FrameOutput surfaceOpaque;
		FrameOutput translucent;
		FrameOutput wire;
		FrameOutput wireCulled;
		QVector<FrameOutput> camera;
	};
	const std::pair<CameraVariant, const char*> cameraVariants[] = {{CameraVariant::UnshadedGridClip, "unshaded with face grid and far clip"},
		{CameraVariant::PerspectiveFog, "perspective fog"}, {CameraVariant::OrthographicFog, "orthographic fog"},
		{CameraVariant::Combined, "fog, face grid and far clip together"}};
	QVector<Run> runs;
	for (RenderBackend backend : renderBackends()) {
		const auto device = renderDevice(backend);
		const RenderDeviceInfo info = device->info();
		const QString name = renderBackendDisplayName(backend);
		std::printf("%s: %s (%s) started in %lld ms%s%s\n", qPrintable(name), info.available ? "available" : "unavailable",
			qPrintable(renderDeviceSummary(info)), info.startupMilliseconds, info.available ? "" : ": ",
			info.available ? "" : qPrintable(info.error + QStringLiteral(" [") + info.errorDetail + QStringLiteral("]")));
		std::fflush(stdout);
		if (!info.available) {
			expect(!required.contains(renderBackendId(backend)), name + QStringLiteral(" is required but unavailable: ") + info.error);
			expect(!info.error.isEmpty(), name + QStringLiteral(" says why it is unavailable"));
			continue;
		}
		expect(!info.deviceName.isEmpty() && !info.apiVersion.isEmpty() && info.maxTextureSize >= 2048, name + QStringLiteral(" reports its device"));
		checkFormats(name, *device);
		// Several rows of texels, each a different colour, uploaded and read back.
		const RenderSelfTestResult selfTest = runRenderSelfTest(*device);
		expect(selfTest.passed, name + QStringLiteral(": the self-test's texture is drawn texel for texel: ") + selfTest.error + QStringLiteral(" / ") + selfTest.errorDetail);
		Run run;
		run.backend = backend;
		run.surface = surfaceScene(*device, false);
		checkSurfaceScene(name, run.surface);
		run.surfaceCulled = surfaceScene(*device, true);
		checkSurfaceScene(name + QStringLiteral(" (fixed-function culling)"), run.surfaceCulled);
		run.surfaceOpaque = opaqueSurfaceScene(*device);
		checkSurfaceScene(name + QStringLiteral(" (opaque + firstVertex)"), run.surfaceOpaque);
		run.translucent = translucentScene(*device);
		checkTranslucentScene(name, run.translucent);
		run.wire = wireScene(*device);
		checkWireScene(name, run.wire);
		run.wireCulled = wireCulledScene(*device);
		checkWireCulledScene(name, run.wireCulled);
		for (const auto& [variant, label] : cameraVariants) {
			run.camera.append(cameraScene(*device, variant));
			checkCameraScene(name + QStringLiteral(" camera, ") + QLatin1String(label), variant, run.camera.constLast());
		}
		device->releaseOwner(5);
		const FrameOutput mipFirst = mipScene(*device, 900);
		const FrameOutput mipSecond = mipScene(*device, 900);
		checkMipScene(name, mipFirst, mipSecond);
		checkCancelledUploads(name, *device, required.contains(renderBackendId(backend)));
		checkWinding(name, *device);
		checkMalformed(name, *device);
		device->releaseOwner(4);
		runs.append(run);
	}
	if (runs.size() == 2) {
		// The two backends draw the same pixels.
		const auto compare = [](const QImage& a, const QImage& b, const QString& what) {
			if (!expect(a.size() == b.size(), what + QStringLiteral(": sizes differ"))) {
				return;
			}
			int different = 0;
			for (int y = 0; y < a.height(); ++y) {
				for (int x = 0; x < a.width(); ++x) {
					different += !near(a.pixel(x, y), b.pixel(x, y), 2);
				}
			}
			expect(different == 0, what + QStringLiteral(": %1 pixels differ between OpenGL and Vulkan").arg(different));
		};
		compare(runs[0].surface.color, runs[1].surface.color, QStringLiteral("surfaces"));
		compare(runs[0].surfaceOpaque.color, runs[1].surfaceOpaque.color, QStringLiteral("opaque surfaces"));
		compare(runs[0].surfaceOpaque.color, runs[0].surface.color, QStringLiteral("opaque vs general surface"));
		compare(runs[0].translucent.color, runs[1].translucent.color, QStringLiteral("translucency"));
		compare(runs[0].wire.color, runs[1].wire.color, QStringLiteral("wireframe"));
		compare(runs[0].wireCulled.color, runs[1].wireCulled.color, QStringLiteral("culled wireframe"));
		expect(runs[0].surface.ids == runs[1].surface.ids, QStringLiteral("triangle ids match between OpenGL and Vulkan"));
		expect(runs[0].surfaceOpaque.ids == runs[1].surfaceOpaque.ids, QStringLiteral("opaque triangle ids match between OpenGL and Vulkan"));
		expect(runs[0].surfaceOpaque.ids == runs[0].surface.ids, QStringLiteral("opaque triangle ids match general surface"));
		// The Levels camera's shading, face grid, fog and far clip.
		for (qsizetype index = 0; index < runs[0].camera.size() && index < runs[1].camera.size(); ++index) {
			const QString what = QStringLiteral("camera, ") + QLatin1String(cameraVariants[index].second);
			compare(runs[0].camera.at(index).color, runs[1].camera.at(index).color, what);
			expect(runs[0].camera.at(index).ids == runs[1].camera.at(index).ids, what + QStringLiteral(": triangle ids differ between OpenGL and Vulkan"));
		}
		std::printf("OpenGL and Vulkan agree on %lld camera frames (shading, face grid, fog, far clip)\n", qlonglong(runs[0].camera.size()));
	} else if (!runs.isEmpty()) {
		std::printf("Only %s starts here, so OpenGL and Vulkan are not compared\n", qPrintable(renderBackendDisplayName(runs[0].backend)));
	}
	RenderDeviceInfo failure;
	const auto active = activeRenderDevice(&failure);
	if (runs.isEmpty()) {
		expect(!active && !failure.error.isEmpty(), QStringLiteral("with no backend, the active device explains why"));
		std::printf("No GPU backend is available here: %s\n", qPrintable(failure.error));
		shutdownRenderBackends();
		return failures == 0 ? 77 : 1;
	}
	expect(active != nullptr, QStringLiteral("an available backend becomes the active device"));
	shutdownRenderBackends();
	if (failures == 0) {
		std::printf("render device smoke: %lld backend(s) passed\n", qlonglong(runs.size()));
	}
	return failures == 0 ? 0 : 1;
}
