#include "app/model_viewport.h"
#include <QAccessible>
#include "app/model_viewport_p.h"
#include "app/locale_number.h"
#include "app/studio_accessibility.h"
#include "app/studio_theme.h"
#include "app/viewport_hud.h"
#include "app/viewport_image.h"
#include "core/model_collision.h"
#include "core/render_device.h"

#include <QBrush>
#include <QApplication>
#include <QCoreApplication>
#include <QCursor>
#include <QFont>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QTimer>
#include <QVarLengthArray>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

namespace slopstudio {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMinScale = 0.002;
constexpr double kMaxScale = 512.0;
constexpr double kMinPitch = -89.0;
constexpr double kMaxPitch = 89.0;
constexpr double kFitFraction = 0.44;
constexpr double kOrbitDegreesPerPixel = 0.4;
constexpr double kKeyOrbitDegrees = 5.0;
constexpr double kPanLimitFactor = 4.0;
constexpr double kMinGridPixels = 10.0;
constexpr double kMaxGridPixels = 160.0;
constexpr int kMaxGridLines = 81;
// The perspective camera: nothing nearer than this is drawn, a drag travels
// this far before it counts, the pointer turns the view this much per pixel,
// and a held turn key turns it this fast.
constexpr double kNearPlane = 1.0;
constexpr double kDragThreshold = 4.0;
constexpr double kLookDegreesPerPixel = 0.22;
constexpr double kTurnDegreesPerSecond = 110.0;
constexpr double kMinFieldOfView = 15.0;
constexpr double kMaxFieldOfView = 150.0;
constexpr int kFlyIntervalMsecs = 16;

ModelVec3 makeVec(double x, double y, double z)
{
	ModelVec3 value;
	value.x = static_cast<float>(x);
	value.y = static_cast<float>(y);
	value.z = static_cast<float>(z);
	return value;
}

double dotVec(const ModelVec3& a, const ModelVec3& b)
{
	return static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y + static_cast<double>(a.z) * b.z;
}

ModelVec3 crossVec(const ModelVec3& a, const ModelVec3& b)
{
	return makeVec(static_cast<double>(a.y) * b.z - static_cast<double>(a.z) * b.y,
		static_cast<double>(a.z) * b.x - static_cast<double>(a.x) * b.z,
		static_cast<double>(a.x) * b.y - static_cast<double>(a.y) * b.x);
}

double lengthVec(const ModelVec3& v)
{
	return std::sqrt(dotVec(v, v));
}

ModelVec3 normalizeVec(const ModelVec3& v, const ModelVec3& fallback)
{
	const double length = lengthVec(v);
	if (!std::isfinite(length) || length <= 1e-9) {
		return fallback;
	}
	return makeVec(v.x / length, v.y / length, v.z / length);
}

bool vecIsFinite(const ModelVec3& v)
{
	return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

double clampScale(double scale)
{
	if (!std::isfinite(scale) || scale <= 0.0) {
		return 1.0;
	}
	return std::clamp(scale, kMinScale, kMaxScale);
}

double wrapDegrees(double degrees)
{
	if (!std::isfinite(degrees)) {
		return 0.0;
	}
	double value = std::fmod(degrees, 360.0);
	if (value < 0.0) {
		value += 360.0;
	}
	return value;
}

// Grid spacing is a power-of-two multiple of eight world units, which is what
// every idTech editor snaps to, chosen so the lines stay readable at any zoom.
double gridSpacingForScale(double scale, double radius)
{
	double spacing = 8.0;
	while (spacing > 1.0 && spacing * scale > kMaxGridPixels) {
		spacing *= 0.5;
	}
	int guard = 0;
	while (spacing * scale < kMinGridPixels && guard < 24) {
		spacing *= 2.0;
		++guard;
	}
	const double coarse = std::max(radius, 1.0) / 32.0;
	while (spacing < coarse && guard < 48) {
		spacing *= 2.0;
		++guard;
	}
	return spacing;
}

// Matches MapViewport's mapGridDrawnSpacing when an explicit level grid size
// is active, doubling by powers of two only when lines would crowd below 6 px.
double resolvedGroundGridSpacing(double configuredSpacing, double scale, double radius)
{
	if (std::isfinite(configuredSpacing) && configuredSpacing > 0.0) {
		double spacing = configuredSpacing;
		if (std::isfinite(scale) && scale > 0.0) {
			for (int guard = 0; guard < 40 && spacing * scale < 6.0; ++guard) {
				spacing *= 2.0;
			}
		}
		return spacing;
	}
	return gridSpacingForScale(scale, radius);
}

// Whether two sets of surface images are the same images, by identity rather
// than by comparing pixels.
bool sameImageKeys(const QHash<int, QImage>& a, const QHash<int, QImage>& b)
{
	if (a.size() != b.size()) {
		return false;
	}
	for (auto it = a.cbegin(); it != a.cend(); ++it) {
		const auto other = b.constFind(it.key());
		if (other == b.cend() || other->cacheKey() != it->cacheKey()) {
			return false;
		}
	}
	return true;
}

bool clipLineToRect(QPointF* a, QPointF* b, const QRectF& bounds)
{
	if (!std::isfinite(a->x()) || !std::isfinite(a->y()) || !std::isfinite(b->x()) || !std::isfinite(b->y())) {
		return false;
	}
	const double xmin = bounds.left();
	const double xmax = bounds.right();
	const double ymin = bounds.top();
	const double ymax = bounds.bottom();
	double x0 = a->x();
	double y0 = a->y();
	double x1 = b->x();
	double y1 = b->y();
	const auto outCode = [&](double x, double y) {
		int code = 0;
		if (x < xmin) { code |= 1; }
		else if (x > xmax) { code |= 2; }
		if (y < ymin) { code |= 4; }
		else if (y > ymax) { code |= 8; }
		return code;
	};
	int c0 = outCode(x0, y0);
	int c1 = outCode(x1, y1);
	for (int iter = 0; iter < 8; ++iter) {
		if ((c0 | c1) == 0) {
			*a = QPointF(x0, y0);
			*b = QPointF(x1, y1);
			return true;
		}
		if ((c0 & c1) != 0) {
			return false;
		}
		const int out = c0 != 0 ? c0 : c1;
		double x = 0.0;
		double y = 0.0;
		if (out & 8) {
			x = x0 + (x1 - x0) * (ymax - y0) / (y1 - y0);
			y = ymax;
		} else if (out & 4) {
			x = x0 + (x1 - x0) * (ymin - y0) / (y1 - y0);
			y = ymin;
		} else if (out & 2) {
			y = y0 + (y1 - y0) * (xmax - x0) / (x1 - x0);
			x = xmax;
		} else {
			y = y0 + (y1 - y0) * (xmin - x0) / (x1 - x0);
			x = xmin;
		}
		if (!std::isfinite(x) || !std::isfinite(y)) {
			return false;
		}
		if (out == c0) {
			x0 = x;
			y0 = y;
			c0 = outCode(x0, y0);
		} else {
			x1 = x;
			y1 = y;
			c1 = outCode(x1, y1);
		}
	}
	return (c0 | c1) == 0;
}

// The triangle a presented frame drew under a widget point, or -1.
int triangleIdAt(const ModelRenderFrame& frame, const QPointF& point)
{
	if (frame.image.isNull() || !std::isfinite(point.x()) || !std::isfinite(point.y()) || point.x() < 0 || point.y() < 0) {
		return -1;
	}
	const int width = frame.image.width();
	const int height = frame.image.height();
	const int x = int(std::floor(point.x() * frame.pixelRatio));
	const int y = int(std::floor(point.y() * frame.pixelRatio));
	if (x < 0 || y < 0 || x >= width || y >= height || frame.sourceCount() != qsizetype(width) * height) {
		return -1;
	}
	return frame.sourceAt(qsizetype(y) * width + x);
}

// The ID target holds the triangle drawn at each pixel's centre. A point
// between centres, such as one exactly on a silhouette edge, belongs to the
// triangles that contain it, as it did when picking was done on the CPU:
// when the centre's triangle does not contain the point, the triangles drawn
// in the surrounding pixels are tested exactly, and the nearest along the
// view ray wins.
template<typename Outline, typename Corners>
int refinedTriangleAt(const ModelRenderFrame& frame, qsizetype triangleCount, const QPointF& viewPoint,
	const ModelPickRay& ray, const Outline& outlineFor, const Corners& cornersFor)
{
	const int centre = triangleIdAt(frame, viewPoint);
	const auto contains = [&](int triangle) {
		const QPolygonF outline = outlineFor(triangle);
		if (outline.size() < 3) {
			return false;
		}
		// Convex, either winding: inside, or on an edge within a millionth
		// of a pixel.
		int sign = 0;
		for (qsizetype corner = 0; corner < outline.size(); ++corner) {
			const QPointF a = outline.at(corner);
			const QPointF edge = outline.at((corner + 1) % outline.size()) - a;
			const double length = std::hypot(edge.x(), edge.y());
			if (!(length > 1e-12)) {
				continue;
			}
			const double side = (edge.x() * (viewPoint.y() - a.y()) - edge.y() * (viewPoint.x() - a.x())) / length;
			if (std::abs(side) <= 1e-6) {
				continue;
			}
			const int current = side > 0.0 ? 1 : -1;
			if (sign != 0 && current != sign) {
				return false;
			}
			sign = current;
		}
		return true;
	};
	if (centre >= 0 && centre < triangleCount && contains(centre)) {
		return centre;
	}
	const int width = frame.image.width();
	const int height = frame.image.height();
	if (frame.sourceCount() != qsizetype(width) * height) {
		return centre;
	}
	const int x = int(std::floor(viewPoint.x() * frame.pixelRatio));
	const int y = int(std::floor(viewPoint.y() * frame.pixelRatio));
	int best = -1;
	double nearest = std::numeric_limits<double>::infinity();
	QVarLengthArray<int, 9> tested;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			if (x + dx < 0 || y + dy < 0 || x + dx >= width || y + dy >= height) {
				continue;
			}
			const int candidate = frame.sourceAt(qsizetype(y + dy) * width + x + dx);
			if (candidate < 0 || candidate >= triangleCount || tested.contains(candidate)) {
				continue;
			}
			tested.append(candidate);
			if (!contains(candidate)) {
				continue;
			}
			const auto corners = cornersFor(candidate);
			const auto& a = corners[0]; const auto& b = corners[1]; const auto& c = corners[2];
			const ModelVec3 normal = crossVec(makeVec(double(b.x) - a.x, double(b.y) - a.y, double(b.z) - a.z),
				makeVec(double(c.x) - a.x, double(c.y) - a.y, double(c.z) - a.z));
			const double along = dotVec(normal, ray.direction);
			if (!(std::abs(along) > 1e-12)) {
				continue;
			}
			const double distance = dotVec(normal, makeVec(double(a.x) - ray.origin.x, double(a.y) - ray.origin.y, double(a.z) - ray.origin.z)) / along;
			if (distance < nearest) {
				nearest = distance;
				best = candidate;
			}
		}
	}
	return best >= 0 ? best : centre;
}

} // namespace

ModelViewport::ModelViewport(QWidget* parent)
	: QWidget(parent)
	, m_mouseGrab(this)
{
	m_componentGizmo = new LevelComponentGizmo(this);
	m_objectGizmo = new LevelComponentGizmo(this);
	connect(m_objectGizmo,&LevelComponentGizmo::changed,this,[this,wasActive = std::make_shared<bool>(false)] {
		syncObjectGizmoPreview();
		setAccessibleDescription(accessibleSummary());
		if (m_objectGizmo->active()) { Q_EMIT hoverChanged(m_objectGizmo->summary()); }
		// The move cursor goes when the drag that set it ends.
		if (*wasActive && !m_objectGizmo->active() && !m_looking) { restoreIdleCursor(); }
		*wasActive = m_objectGizmo->active();
		update();
	});
	// The drag-tool gestures and Build tool (model_viewport_plane_drag.cpp).
	m_planeDrag = new LevelPlaneDragController(this);
	connect(m_planeDrag,&LevelPlaneDragController::changed,this,[this] {
		setAccessibleDescription(accessibleSummary());
		if (m_planeDrag->active()) { Q_EMIT hoverChanged(m_planeDrag->summary()); }
		update();
	});
	connect(m_planeDrag,&LevelPlaneDragController::activeChanged,this,[this](bool active) { if (!active && !m_looking) { restoreIdleCursor(); } });
	m_vertexInsertion = new LevelVertexInsertion(this);
	connect(m_vertexInsertion,&LevelVertexInsertion::changed,this,[this] {
		setAccessibleDescription(accessibleSummary()); Q_EMIT hoverChanged(componentSummary()); update();
	});
	connect(m_componentGizmo,&LevelComponentGizmo::changed,this,[this] {
		setAccessibleDescription(accessibleSummary()); Q_EMIT hoverChanged(componentSummary()); update();
	});
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setAutoFillBackground(false);
	setAttribute(Qt::WA_OpaquePaintEvent, true);
	// A preview built after the shell applied the preferences starts with
	// them, in whichever dialog it sits: the high-visibility palette, and no
	// playback under reduced motion. The setters still override.
	m_highContrast = currentStudioTheme().highContrast;
	m_reducedMotion = studioReducedMotion();
	setAccessibleName(tr("Model viewport"));
	setAccessibleDescription(accessibleSummary());

	m_timer = new QTimer(this);
	m_timer->setObjectName(QStringLiteral("modelPlaybackTimer"));
	m_timer->setTimerType(Qt::PreciseTimer);
	m_timer->setInterval(int(std::ceil(1000.0 / m_fps)));
	connect(m_timer, &QTimer::timeout, this, &ModelViewport::advanceFrame);

	m_flyTimer = new QTimer(this);
	m_flyTimer->setTimerType(Qt::PreciseTimer);
	m_flyTimer->setInterval(kFlyIntervalMsecs);
	connect(m_flyTimer, &QTimer::timeout, this, &ModelViewport::flyStep);

	// Coalesced immediate GPU dispatch so camera motion starts rendering on
	// the next event-loop turn without waiting for a wasted stale-frame paint.
	m_rasterDispatchTimer = new QTimer(this);
	m_rasterDispatchTimer->setSingleShot(true);
	m_rasterDispatchTimer->setInterval(0);
	connect(m_rasterDispatchTimer, &QTimer::timeout, this, [this]() {
		if (isVisible() && m_hasMesh && !m_meshTriangles.isEmpty() && width() > 0 && height() > 0) {
			startRasterWorkIfNeeded();
		}
	});

	// After continuous camera navigation stops, silently populate the triangle
	// ID buffer in the background so hovering and clicking stay instant.
	m_idsSettleTimer = new QTimer(this);
	m_idsSettleTimer->setSingleShot(true);
	m_idsSettleTimer->setInterval(160);
	connect(m_idsSettleTimer, &QTimer::timeout, this, [this]() {
		m_rapidCameraMotion = false;
		populatePresentedIdsAsync();
	});

	// Frames render on the GPU; OpenGL needs its surface made on this thread.
	prepareRenderBackends();
	m_renderOwner = newRenderCacheOwner();
	m_rasterPool.setMaxThreadCount(1);
}

ModelViewport::~ModelViewport()
{
	m_mouseGrab.end(false);
	if (m_rasterWork) { m_rasterWork->cancelled.store(true); }
	m_rasterPool.waitForDone();
	releaseRenderCacheOwner(m_renderOwner);
}

void ModelViewport::resetRendering()
{
	m_rasterError.clear();
	invalidateRaster(true);
	setAccessibleDescription(accessibleSummary());
	update();
}

bool ModelViewport::frameInFlight() const
{
	return m_hasMesh && !m_meshTriangles.isEmpty() && (m_rasterRunning || m_projectionDirty || m_rasterDirty);
}

bool ModelViewport::isRendering() const
{
	// A stale scene is waited for exactly as a frame is: whatever reads the
	// mesh under the pointer asks this first.
	return m_sceneStale || frameInFlight();
}

bool ModelViewport::presentedFrameCurrent() const
{
	return !m_projectionDirty && m_presentedRaster && m_presentedRaster->projectionRevision == m_projectionRevision;
}

void ModelViewport::restoreIdleCursor()
{
	if (m_looking || (m_dragStarted && m_dragAction == DragAction::Look)) {
		setCursor(Qt::BlankCursor);
	} else if (m_assembleTool || m_skinPaintHandler) {
		setCursor(Qt::CrossCursor);
	} else {
		unsetCursor();
	}
}

void ModelViewport::setSceneStale(bool stale)
{
	if (m_sceneStale == stale) { return; }
	m_sceneStale = stale;
	if (stale) {
		// What was editing the old scene ends, as it did when the view was
		// disabled for the rebuild and lost the focus with it. Looking, flying,
		// orbiting and panning are the camera's own and carry on.
		finishClipPoint(false);
		finishBrushAssemble(false);
		finishBrushDraw(false);
		finishSelectionResize(false);
		finishComponentMove(false);
		m_componentBanding = false;
		m_objectGizmo->finish(false);
		m_planeDrag->finish(false);
		m_planeDragClick = false;
		finishMaterialStroke(false);
		finishSurfaceStroke(false);
		finishEditTransform(false);
		if (m_dragAction == DragAction::Move) {
			m_pressButton = Qt::NoButton;
			cancelMove();
		}
		m_hover = ModelViewportHit();
	} else {
		runPendingPick();
	}
	setAccessibleDescription(accessibleSummary());
	update();
}

void ModelViewport::runPendingPick()
{
	if (!m_pendingPick.valid) { return; }
	if (m_pendingPick.projectionRevision != m_projectionRevision || m_pressButton != Qt::NoButton) {
		// The camera moved, the view was resized or another press began: the
		// point no longer names what the user clicked.
		m_pendingPick = {};
		return;
	}
	if (m_sceneStale || !presentedFrameCurrent()) { return; }
	const PendingPick pick = m_pendingPick;
	m_pendingPick = {};
	pickAt(pick.point, pick.modifiers);
}

void ModelViewport::invalidateRaster(bool retire)
{
	++m_rasterRevision;
	++m_baseRasterRevision;
	m_rasterDirty = true;
	m_rasterFailed = false;
	if (m_idsSettleTimer) {
		m_idsSettleTimer->stop();
	}
	if (retire)
	{
		++m_rasterContentRevision;
		m_raster.image = {};
		m_raster.sourceBytes.clear();
		m_raster.opaqueBackground = false;
		m_raster.hasGpuBackdrop = false;
		m_vertexOverlay = {};
		m_rasterVertices.reset();
		m_editPivotCache = {};
		m_rasterTags.clear();
		m_rasterJoints.clear();
		m_rasterCollision.clear();
		m_presentedRaster.reset();
		if (m_rasterWork)
		{
			m_rasterWork->cancelled.store(true);
		}
	}
	scheduleRasterDispatch();
}

void ModelViewport::invalidateVertexOverlay()
{
	++m_rasterRevision;
	m_rasterDirty = true;
	m_rasterFailed = false;
	scheduleRasterDispatch();
}

void ModelViewport::scheduleRasterDispatch()
{
	if (!m_rasterDispatchTimer || m_rasterRunning || !m_rasterDirty || !isVisible() || !m_hasMesh || m_meshTriangles.isEmpty() || width() <= 0 || height() <= 0) {
		return;
	}
	if (!m_rasterDispatchTimer->isActive()) {
		m_rasterDispatchTimer->start();
	}
}

bool ModelViewport::isNavigatingContinuously() const
{
	return m_looking || m_pointerDriving || (m_flyTimer && m_flyTimer->isActive()) || m_orbiting || m_panning
		|| (m_dragStarted && (m_dragAction == DragAction::Look || m_dragAction == DragAction::Zoom)) || m_rapidCameraMotion;
}

void ModelViewport::scheduleIdsSettle()
{
	if (!m_idsSettleTimer) {
		return;
	}
	m_idsSettleTimer->start();
}

void ModelViewport::populatePresentedIdsAsync()
{
	if (m_rasterRunning || m_rasterDirty || m_idsRefreshRunning || !m_presentedRaster || !m_presentedRaster->success
		|| !m_presentedRaster->result.sourceBytes.isEmpty() || m_meshTriangles.isEmpty()) {
		return;
	}
	auto work = m_presentedRaster;
	m_idsRefreshRunning = true;
	m_rasterPool.start([this, work]() {
		QByteArray bytes;
		const bool ok = renderIdsOnly(*work, &bytes, nullptr);
		QMetaObject::invokeMethod(
			this,
			[this, work, ok, bytes = std::move(bytes)]() mutable {
				m_idsRefreshRunning = false;
				if (ok && !bytes.isEmpty() && m_presentedRaster == work) {
					work->result.sourceBytes = std::move(bytes);
					m_raster.sourceBytes = work->result.sourceBytes;
				}
				if (m_rasterDirty && !m_rasterRunning) {
					scheduleRasterDispatch();
				}
			},
			Qt::QueuedConnection);
	});
}

void ModelViewport::ensurePresentedIds() const
{
	if (!m_presentedRaster || !m_presentedRaster->success || !m_presentedRaster->result.sourceBytes.isEmpty()) {
		return;
	}
	if (m_idsRefreshRunning) {
		const_cast<QThreadPool&>(m_rasterPool).waitForDone();
		if (!m_presentedRaster->result.sourceBytes.isEmpty()) {
			return;
		}
	}
	QByteArray bytes;
	if (renderIdsOnly(*m_presentedRaster, &bytes, nullptr)) {
		m_presentedRaster->result.sourceBytes = std::move(bytes);
		const_cast<ModelRenderFrame&>(m_raster).sourceBytes = m_presentedRaster->result.sourceBytes;
	}
}

void ModelViewport::setMesh(const ModelMesh& mesh, bool keepView)
{
	finishComponentMove(false);
	if (!m_materialStrokePreviewChange) { finishMaterialStroke(false); clearMaterialStrokePreview(); }
	endPointerDrive();
	finishBrushDraw(false);
	clearSelectionResizeBox();
	finishSurfaceStroke(false);
	finishEditTransform(false); m_editVertices.clear(); m_editSurfaces.clear(); m_editTag.clear(); m_editCollision.clear(); m_editJoint.clear(); m_jointPreviewError.clear(); m_mirroredJointPreview = false; m_editSurface = -1;
	m_selectedEdges.clear(); m_edgeSelectionSurface = -1;
	++m_flagsRevision;
	invalidateRaster(true);
	const bool keepCamera = keepView && m_hasMesh;
	// A click waiting for this mesh stays good while the camera stays put.
	const bool carryPick = keepCamera && m_pendingPick.valid && m_pendingPick.projectionRevision == m_projectionRevision;
	m_mesh = mesh;
	m_meshSourceFileName = QFileInfo(m_mesh.sourcePath).fileName();
	m_texCoordBackup.clear();
	++m_meshRevision;
	m_gpuWireGeometry.reset();
	m_gpuWireFlags.reset();
	if (!keepCamera) {
		m_gameSkins.clear();
		m_gameGlows.clear();
		m_gameSkinAlpha.clear();
		m_gameSkinSources.clear();
		m_gameGlowSources.clear();
		m_gameNearest = false;
	}
	m_nativeMdl = false;
	m_mdlPlaybackSkins.clear();
	m_mdlSample = {};
	m_hasMesh = true;
	m_playing = false;
	m_animation.clear();
	m_animationIndex = -1;
	m_hover = ModelViewportHit();
	if (!m_looking) {
		m_mouseGrab.end(false);
	}
	m_pressButton = Qt::NoButton;
	m_dragStarted = false;
	m_dragAction = DragAction::None;
	m_flewWhilePressed = false;
	m_orbiting = false;
	m_panning = false;
	restoreIdleCursor();

	// The frame count that can actually be drawn is the smallest thing every
	// surface agrees on; a truncated file can leave a surface short.
	int total = static_cast<int>(m_mesh.frames.size());
	for (const ModelSurface& surface : m_mesh.surfaces) {
		total = std::max(total, static_cast<int>(surface.frames.size()));
	}
	m_frameTotal = std::max(total, 0);
	m_frame = 0;
	m_blendFrame = 0;
	m_frameBlend = 0;
	m_animationClock.invalidate();
	m_rangeFirst = 0;
	m_rangeCount = m_frameTotal;
	m_blendFrame = m_frameTotal > 1 ? 1 : 0;

	const ModelVec3 mins = m_mesh.mins;
	const ModelVec3 maxs = m_mesh.maxs;
	if (keepCamera) {
		// The pivot, scale, and pan stay, so an edit does not move the view.
	} else if (vecIsFinite(mins) && vecIsFinite(maxs) && maxs.x >= mins.x && maxs.y >= mins.y && maxs.z >= mins.z) {
		m_center = makeVec((static_cast<double>(mins.x) + maxs.x) * 0.5,
			(static_cast<double>(mins.y) + maxs.y) * 0.5, (static_cast<double>(mins.z) + maxs.z) * 0.5);
	} else {
		m_center = makeVec(0.0, 0.0, 0.0);
	}
	if (!keepCamera) {
		double radius = static_cast<double>(m_mesh.boundingRadius());
		if (!std::isfinite(radius) || radius <= 0.0) {
			radius = 0.5
				* std::sqrt(std::pow(static_cast<double>(maxs.x) - mins.x, 2.0)
					+ std::pow(static_cast<double>(maxs.y) - mins.y, 2.0)
					+ std::pow(static_cast<double>(maxs.z) - mins.z, 2.0));
		}
		m_radius = (std::isfinite(radius) && radius > 1e-3) ? radius : 64.0;
	}

	rebuildMeshTriangles();
	updatePlaybackTimer();
	if (keepCamera) {
		invalidateProjection();
	} else {
		m_perspectivePlaced = false;
		frameModel();
	}
	m_lastCameraChangeClock.invalidate();
	m_rapidCameraMotion = false;
	if (carryPick) {
		m_pendingPick.projectionRevision = m_projectionRevision;
	} else {
		m_pendingPick = {};
	}
	setAccessibleDescription(accessibleSummary());
	Q_EMIT frameChanged(m_frame);
	Q_EMIT animationChanged(m_animation);
	Q_EMIT playbackChanged(m_playing);
	update();
}

void ModelViewport::setHighlightedTriangles(const QVector<int>& triangles)
{
	QVector<bool> highlighted(m_highlighted.size(),false);
	int count = 0;
	for (const int triangle : triangles) {
		if (triangle < 0) {
			continue;
		}
		if (triangle >= highlighted.size()) {
			highlighted.resize(triangle + 1, false);
		}
		if (!highlighted.at(triangle)) {
			highlighted[triangle] = true;
			++count;
		}
	}
	if (highlighted == m_highlighted) { return; }
	finishBrushDraw(false);
	finishSelectionResize(false);
	m_highlighted = std::move(highlighted); m_highlightCount = count;
	++m_highlightedRevision;
	++m_flagsRevision;
	invalidateRaster();
	update();
}

int ModelViewport::highlightedTriangleCount() const
{
	return m_highlightCount;
}

void ModelViewport::setHighlightedEdges(int surface, const QSet<QPair<int, int>> &edges)
{
	if (surface == m_edgeSelectionSurface && edges == m_selectedEdges)
	{
		return;
	}
	QSet<QPair<int, int>> valid;
	if (surface >= 0 && surface < m_mesh.surfaces.size())
	{
		const int count = m_mesh.surfaces.at(surface).vertexCount;
		const auto accepted = [count](auto edge) { return edge.first >= 0 && edge.first < edge.second && edge.second < count; };
		if (std::all_of(edges.cbegin(), edges.cend(), accepted))
		{
			valid = edges;
		}
		else
		{
			for (auto edge : edges)
			{
				if (accepted(edge))
				{
					valid.insert(edge);
				}
			}
		}
	}
	if (surface == m_edgeSelectionSurface && valid == m_selectedEdges)
	{
		return;
	}
	m_edgeSelectionSurface = surface;
	m_selectedEdges = std::move(valid);
	++m_flagsRevision;
	setAccessibleDescription(accessibleSummary());
	invalidateRaster();
	update();
}
int ModelViewport::highlightedEdgeCount() const { return m_selectedEdges.size(); }
void ModelViewport::setEdgePicking(bool enabled)
{
	if (m_edgePicking == enabled) { return; }
	m_edgePicking = enabled;
	setAccessibleDescription(accessibleSummary());
}

void ModelViewport::clearMesh()
{
	setComponentHandles(0,{},{});
	finishMaterialStroke(false); clearMaterialStrokePreview();
	endPointerDrive();
	setBrushDrawTool(false);
	clearSelectionResizeBox();
	finishSurfaceStroke(false);
	finishEditTransform(false); m_editVertices.clear(); m_editSurfaces.clear(); m_editTag.clear(); m_editCollision.clear(); m_editJoint.clear(); m_jointPreviewError.clear(); m_mirroredJointPreview = false; m_editSurface = -1;
	m_editPivotCache = {};
	m_selectedEdges.clear(); m_edgeSelectionSurface = -1;
	++m_flagsRevision;
	invalidateRaster(true);
	m_mesh = ModelMesh();
	m_meshSourceFileName.clear();
	m_texCoordBackup.clear();
	++m_meshRevision;
	m_gpuWireGeometry.reset();
	m_gpuWireFlags.reset();
	m_gameSkins.clear();
	m_gameGlows.clear();
	m_gameSkinAlpha.clear();
	m_gameSkinSources.clear();
	m_gameGlowSources.clear();
	m_gameNearest = false;
	m_nativeMdl = false;
	m_mdlPlaybackSkins.clear();
	m_mdlSample = {};
	m_raster.clear();
	m_hasMesh = false;
	m_meshTriangles.clear();
	m_frame = 0;
	m_blendFrame = 0;
	m_frameBlend = 0;
	m_animationClock.invalidate();
	m_frameTotal = 0;
	m_rangeFirst = 0;
	m_rangeCount = 0;
	m_animation.clear();
	m_animationIndex = -1;
	m_playing = false;
	m_hover = ModelViewportHit();
	setLooking(false);
	m_mouseGrab.end(false);
	m_pressButton = Qt::NoButton;
	m_dragStarted = false;
	m_dragAction = DragAction::None;
	m_flewWhilePressed = false;
	m_orbiting = false;
	m_panning = false;
	m_center = makeVec(0.0, 0.0, 0.0);
	m_radius = 64.0;
	m_pan = QPointF();
	m_visibleTriangles = 0;
	m_culledTriangles = 0;
	restoreIdleCursor();
	updatePlaybackTimer();
	invalidateProjection();
	m_lastCameraChangeClock.invalidate();
	m_rapidCameraMotion = false;
	setAccessibleDescription(accessibleSummary());
	update();
	Q_EMIT playbackChanged(m_playing);
	Q_EMIT viewChanged();
}

bool ModelViewport::hasMesh() const
{
	return m_hasMesh;
}

const ModelMesh& ModelViewport::mesh() const
{
	return m_mesh;
}

void ModelViewport::setSkin(const QImage& skin)
{
	invalidateRaster(true);
	if (skin.isNull()) {
		clearSkin();
		return;
	}
	// Cache premultiplied pixels and alpha classification once per skin.
	m_skin = skin.convertToFormat(QImage::Format_ARGB32_Premultiplied);
	m_skinHasAlpha = modelSkinHasAlpha(m_skin);
	m_surfaceSkins.clear();
	m_surfaceSkinAlpha.clear();
	invalidateProjection();
	m_lastCameraChangeClock.invalidate();
	m_rapidCameraMotion = false;
	setAccessibleDescription(accessibleSummary());
	update();
}

void ModelViewport::clearSkin()
{
	if (m_skin.isNull() && m_surfaceSkins.isEmpty() && m_gameSkins.isEmpty()) {
		return;
	}
	m_skin = QImage();
	invalidateRaster(true);
	m_skinHasAlpha = false;
	m_surfaceSkins.clear();
	m_surfaceSkinAlpha.clear();
	m_surfaceSkinSources.clear();
	m_gameSkins.clear();
	m_gameGlows.clear();
	m_gameSkinAlpha.clear();
	m_gameSkinSources.clear();
	m_gameGlowSources.clear();
	m_gameNearest = false;
	invalidateProjection();
	m_lastCameraChangeClock.invalidate();
	m_rapidCameraMotion = false;
	setAccessibleDescription(accessibleSummary());
	update();
}

bool ModelViewport::hasSkin() const
{
	return (m_nativeMdl && m_mdlSkinVisible) || !m_skin.isNull() || !m_surfaceSkins.isEmpty() || !m_gameSkins.isEmpty();
}

QSize ModelViewport::skinSize() const
{
	return m_skin.size();
}

void ModelViewport::setRenderMode(ModelViewportRenderMode mode)
{
	if (m_renderMode == mode) {
		return;
	}
	m_renderMode = mode;
	invalidateProjection();
	m_lastCameraChangeClock.invalidate();
	m_rapidCameraMotion = false;
	setAccessibleDescription(accessibleSummary());
	update();
}

ModelViewportRenderMode ModelViewport::renderMode() const
{
	return m_renderMode;
}

void ModelViewport::setBackfaceCulling(bool enabled)
{
	if (m_backfaceCulling == enabled) {
		return;
	}
	m_backfaceCulling = enabled;
	invalidateProjection();
	m_lastCameraChangeClock.invalidate();
	m_rapidCameraMotion = false;
	setAccessibleDescription(accessibleSummary());
	update();
}

bool ModelViewport::backfaceCulling() const
{
	return m_backfaceCulling;
}

void ModelViewport::setShowGrid(bool show)
{
	if (m_showGrid == show) {
		return;
	}
	m_showGrid = show;
	if (m_hasMesh && !m_meshTriangles.isEmpty()) {
		invalidateRaster();
	}
	update();
}

bool ModelViewport::showGrid() const
{
	return m_showGrid;
}

void ModelViewport::setGridSpacing(double spacing)
{
	const double next = std::isfinite(spacing) && spacing > 0.0 ? spacing : 0.0;
	if (m_gridSpacing == next) {
		return;
	}
	m_gridSpacing = next;
	if (m_showGrid && m_hasMesh && !m_meshTriangles.isEmpty()) {
		invalidateRaster();
	}
	update();
}

double ModelViewport::gridSpacing() const
{
	return m_gridSpacing;
}

void ModelViewport::setShowAxes(bool show)
{
	if (m_showAxes == show) {
		return;
	}
	m_showAxes = show;
	if (m_hasMesh && !m_meshTriangles.isEmpty()) {
		invalidateRaster();
	}
	update();
}

bool ModelViewport::showAxes() const
{
	return m_showAxes;
}

void ModelViewport::setShowEdges(bool show)
{
	if (m_showEdges == show) {
		return;
	}
	m_showEdges = show;
	invalidateRaster();
	update();
}

bool ModelViewport::showEdges() const
{
	return m_showEdges;
}

void ModelViewport::setPolygonEdges(bool enabled)
{
	if (m_polygonEdges == enabled) {
		return;
	}
	m_polygonEdges = enabled;
	invalidateRaster();
	update();
}

bool ModelViewport::polygonEdges() const
{
	return m_polygonEdges;
}

void ModelViewport::setFaceShading(bool shade)
{
	if (m_faceShading == shade) {
		return;
	}
	m_faceShading = shade;
	invalidateRaster();
	update();
}

bool ModelViewport::faceShading() const
{
	return m_faceShading;
}

void ModelViewport::setDistanceFog(bool enabled, double start, double end, double strength)
{
	const bool valid = std::isfinite(start) && std::isfinite(end) && std::isfinite(strength);
	enabled = enabled && valid && strength > 0.0;
	start = enabled ? std::max(0.0, start) : 0.0;
	end = enabled ? std::max(start + 1.0, end) : 0.0;
	strength = enabled ? std::min(strength, 1.0) : 0.0;
	if (m_fog == enabled && m_fogStart == start && m_fogEnd == end && m_fogStrength == strength) {
		return;
	}
	m_fog = enabled;
	m_fogStart = start;
	m_fogEnd = end;
	m_fogStrength = strength;
	invalidateRaster();
	update();
}

bool ModelViewport::distanceFog() const
{
	return m_fog;
}

void ModelViewport::setFarClip(double distance)
{
	const double next = std::isfinite(distance) && distance > kNearPlane ? distance : 0.0;
	if (m_farClip == next) {
		return;
	}
	m_farClip = next;
	invalidateRaster();
	update();
}

double ModelViewport::farClip() const
{
	return m_farClip;
}

bool ModelViewport::farClipPlane(ModelVec3* point, ModelVec3* normal) const
{
	if (!(m_farClip > 0.0) || !point || !normal) {
		return false;
	}
	// The plane clipSegmentToFarClip and the view-projection cut at: the clip
	// distance ahead of the eye in perspective, or behind the front of the
	// drawn geometry along the view in orthographic views.
	const Camera camera = buildCamera();
	if (m_perspective) {
		*normal = camera.forward;
		*point = makeVec(m_eye.x + camera.forward.x * m_farClip, m_eye.y + camera.forward.y * m_farClip, m_eye.z + camera.forward.z * m_farClip);
		return true;
	}
	if (!m_gpuGeometry) {
		return false;
	}
	const double depth = dotVec(m_gpuGeometry->centre, camera.eye) + m_gpuGeometry->radius - m_farClip;
	*normal = makeVec(-camera.eye.x, -camera.eye.y, -camera.eye.z);
	*point = makeVec(camera.eye.x * depth, camera.eye.y * depth, camera.eye.z * depth);
	return true;
}

void ModelViewport::setFaceGrid(double spacing)
{
	const double next = std::isfinite(spacing) && spacing > 0.0 ? spacing : 0.0;
	if (m_faceGrid == next) {
		return;
	}
	m_faceGrid = next;
	invalidateRaster();
	update();
}

double ModelViewport::faceGrid() const
{
	return m_faceGrid;
}

void ModelViewport::setFaceGridTriangles(const QBitArray& triangles)
{
	if (m_faceGridTriangles == triangles) {
		return;
	}
	m_faceGridTriangles = triangles;
	// The marks live in the uploaded corners, so the geometry is rebuilt.
	++m_faceGridRevision;
	invalidateRaster();
	update();
}

void ModelViewport::setHighContrast(bool enabled)
{
	if (m_highContrast == enabled) {
		return;
	}
	m_highContrast = enabled;
	invalidateRaster();
	update();
}

void ModelViewport::setReducedMotion(bool enabled)
{
	if (m_reducedMotion == enabled) {
		return;
	}
	m_reducedMotion = enabled;
	// Reduced motion never auto-plays. Stepping frames by hand stays available,
	// because that is a deliberate user action rather than motion the widget
	// starts on its own.
	if (m_reducedMotion && m_playing) {
		pause();
	}
	updatePlaybackTimer();
	setAccessibleDescription(accessibleSummary());
	update();
	if (m_nativeMdl) {
		Q_EMIT mdlPlaybackChanged();
	}
}

bool ModelViewport::reducedMotion() const
{
	return m_reducedMotion;
}

void ModelViewport::resetView()
{
	endPointerDrive();
	if (!m_looking) {
		m_mouseGrab.end(false);
	}
	m_pressButton = Qt::NoButton;
	m_dragStarted = false;
	m_dragAction = DragAction::None;
	m_flewWhilePressed = false;
	m_yaw = 30.0;
	m_pitch = 20.0;
	m_pan = QPointF();
	m_orbiting = false;
	m_panning = false;
	restoreIdleCursor();
	if (m_perspective) {
		// Looking down on the scene from its south-west corner.
		m_lookYaw = 45.0;
		m_lookPitch = -30.0;
	}
	frameModel();
}

void ModelViewport::frameModel()
{
	if (m_hasMesh && vecIsFinite(m_mesh.mins) && vecIsFinite(m_mesh.maxs)) {
		auto low = m_mesh.mins, high = m_mesh.maxs;
		if (m_showCollision) {
			for (const auto& box : std::as_const(m_mesh.collisionBoxes)) {
				ModelCollisionBox pose;
				if (!sampleModelCollisionBox(box, m_frame, m_blendFrame, m_frameBlend, &pose)) { continue; }
				for (const auto p : modelCollisionCorners(pose)) {
					if (!vecIsFinite(p)) { continue; }
					low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
					high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
				}
			}
		}
		m_center = makeVec((double(low.x) + high.x) * .5, (double(low.y) + high.y) * .5, (double(low.z) + high.z) * .5);
		m_radius = std::max(.001, .5 * std::hypot(double(high.x) - low.x, double(high.y) - low.y, double(high.z) - low.z));
	}
	if (m_perspective) {
		frameModelPerspective();
		return;
	}
	// The widget may still be unsized when a mesh is loaded, so fall back to the
	// size hint rather than producing an absurd scale.
	const double viewWidth = width() > 64 ? static_cast<double>(width()) : 640.0;
	const double viewHeight = height() > 64 ? static_cast<double>(height()) : 480.0;
	const double radius = std::max(m_radius, 1e-3);
	m_scale = clampScale(kFitFraction * std::min(viewWidth, viewHeight) / radius);
	m_pan = QPointF();
	invalidateProjection();
	announceView();
}

void ModelViewport::frameBounds(const ModelVec3& low, const ModelVec3& high)
{
	if (!m_hasMesh || !vecIsFinite(low) || !vecIsFinite(high)) { return; }
	m_center = makeVec((double(low.x) + high.x) * .5, (double(low.y) + high.y) * .5, (double(low.z) + high.z) * .5);
	m_radius = std::max(.5, .5 * std::hypot(double(high.x) - low.x, double(high.y) - low.y, double(high.z) - low.z));
	if (m_perspective) {
		frameModelPerspective();
		return;
	}
	const double viewWidth = width() > 64 ? static_cast<double>(width()) : 640.0;
	const double viewHeight = height() > 64 ? static_cast<double>(height()) : 480.0;
	m_scale = clampScale(kFitFraction * std::min(viewWidth, viewHeight) / std::max(m_radius, 1e-3));
	m_pan = QPointF();
	invalidateProjection();
	announceView();
}

void ModelViewport::setOrbit(double yawDegrees, double pitchDegrees)
{
	if (m_perspective) {
		// The camera on a sphere about the mesh's centre, looking at it.
		const double yawRadians = yawDegrees * kPi / 180.0;
		const double pitchRadians = std::clamp(pitchDegrees, kMinPitch, kMaxPitch) * kPi / 180.0;
		const ModelVec3 out = makeVec(std::cos(pitchRadians) * std::cos(yawRadians), std::cos(pitchRadians) * std::sin(yawRadians), std::sin(pitchRadians));
		const double distance = std::max(m_focusDistance, kNearPlane * 8.0);
		setCameraView(makeVec(m_center.x + out.x * distance, m_center.y + out.y * distance, m_center.z + out.z * distance),
			wrapDegrees(yawDegrees + 180.0), -std::clamp(pitchDegrees, kMinPitch, kMaxPitch));
		return;
	}
	const double yaw = wrapDegrees(yawDegrees);
	const double pitch = std::isfinite(pitchDegrees) ? std::clamp(pitchDegrees, -90.0, 90.0) : 0.0;
	if (qFuzzyCompare(yaw + 1.0, m_yaw + 1.0) && qFuzzyCompare(pitch + 1.0, m_pitch + 1.0)) {
		return;
	}
	m_yaw = yaw;
	m_pitch = pitch;
	invalidateProjection();
	announceView();
}

void ModelViewport::orbitBy(double yawDegrees, double pitchDegrees)
{
	if (!std::isfinite(yawDegrees) || !std::isfinite(pitchDegrees)) {
		return;
	}
	if (!m_perspective) {
		applyOrbitDelta(yawDegrees, pitchDegrees);
		return;
	}
	const ModelVec3 ahead = viewDirection();
	m_pivot = makeVec(m_eye.x + ahead.x * m_focusDistance, m_eye.y + ahead.y * m_focusDistance, m_eye.z + ahead.z * m_focusDistance);
	orbitPerspective(yawDegrees, pitchDegrees);
}

void ModelViewport::flipToOppositeView()
{
	if (!m_perspective) {
		setOrbit(m_yaw + 180.0, -m_pitch);
		return;
	}
	const ModelVec3 ahead = viewDirection();
	const ModelVec3 focus = makeVec(m_eye.x + ahead.x * m_focusDistance, m_eye.y + ahead.y * m_focusDistance, m_eye.z + ahead.z * m_focusDistance);
	const double yaw = wrapDegrees(m_lookYaw + 180.0);
	const double pitch = std::clamp(-m_lookPitch, kMinPitch, kMaxPitch);
	const double yawRad = yaw * kPi / 180.0;
	const double pitchRad = pitch * kPi / 180.0;
	const ModelVec3 dir = makeVec(std::cos(pitchRad) * std::cos(yawRad), std::cos(pitchRad) * std::sin(yawRad), std::sin(pitchRad));
	const double distance = std::max(m_focusDistance, kNearPlane * 8.0);
	setCameraView(makeVec(focus.x - dir.x * distance, focus.y - dir.y * distance, focus.z - dir.z * distance), yaw, pitch);
}

double ModelViewport::yaw() const
{
	return m_yaw;
}

double ModelViewport::pitch() const
{
	return m_pitch;
}

void ModelViewport::zoomIn()
{
	const QPointF centre(width() * 0.5, height() * 0.5);
	if (m_perspective) {
		if (m_controls.wheel == CameraWheel::Zoom) {
			zoomPerspective(1.0);
		} else {
			dolly(1.0, centre);
		}
		return;
	}
	applyZoomFactor(1.25, centre);
}

void ModelViewport::zoomOut()
{
	const QPointF centre(width() * 0.5, height() * 0.5);
	if (m_perspective) {
		if (m_controls.wheel == CameraWheel::Zoom) {
			zoomPerspective(-1.0);
		} else {
			dolly(-1.0, centre);
		}
		return;
	}
	applyZoomFactor(1.0 / 1.25, centre);
}

void ModelViewport::zoomBy(double notches, const QPointF& anchor)
{
	if (!std::isfinite(notches) || notches == 0.0) {
		return;
	}
	if (!m_perspective) {
		applyZoomFactor(std::pow(1.2, notches), anchor);
		return;
	}
	if (m_controls.wheel == CameraWheel::Zoom) {
		zoomPerspective(notches);
		return;
	}
	dolly(notches, m_controls.wheel == CameraWheel::DollyToPointer ? anchor : QPointF(width() * 0.5, height() * 0.5));
}

double ModelViewport::zoom() const
{
	return m_scale;
}

QString ModelViewport::hoverSummary() const
{
	if (!m_hasMesh) {
		return tr("No model loaded.");
	}
	if (!m_hover.valid) {
		return tr("Pointer is over empty space.");
	}
	if (m_hover.surfaceName.isEmpty()) {
		return tr("Triangle %1 on surface %2").arg(m_hover.triangle).arg(m_hover.surface);
	}
	return tr("Triangle %1 on surface %2 (%3)").arg(m_hover.triangle).arg(m_hover.surface).arg(m_hover.surfaceName);
}

QString ModelViewport::playbackSummary() const
{
	if (!m_hasMesh) {
		return tr("No model loaded.");
	}
	if (!m_mesh.geometryAvailable || m_meshTriangles.isEmpty()) {
		return tr("Geometry is not decoded for this format, so there is nothing to draw.");
	}
	if (m_nativeMdl) { return mdlPlaybackSummary(); }
	QStringList parts;
	const QString frameName = (m_frame >= 0 && m_frame < m_mesh.frames.size()) ? m_mesh.frames.at(m_frame).name : QString();
	parts << (frameName.isEmpty()
			? tr("Frame %1 of %2").arg(m_frame + 1).arg(m_frameTotal)
			: tr("Frame %1 of %2 (%3)").arg(m_frame + 1).arg(m_frameTotal).arg(frameName));
	parts << (m_animation.isEmpty() ? tr("All frames") : tr("Animation %1").arg(m_animation));
	parts << (m_interpolateAnimation ? tr("Smooth preview") : tr("Stored frames"));
	if (m_reducedMotion) {
		parts << tr("Reduced motion: step with Page Up and Page Down");
	} else if (m_rangeCount > 1) {
		parts << (m_playing ? tr("Playing at %1 fps").arg(localeNumber(m_fps)) : tr("Paused"));
	}
	parts << (m_surfaceSkins.isEmpty() ? (m_skin.isNull() ? tr("No skin") : tr("Skin %1 x %2").arg(m_skin.width()).arg(m_skin.height()))
	                                 : tr("Material images: %Ln surface(s)", nullptr, int(m_surfaceSkins.size())));
	const auto warning = interpolationWarning();
	if (!warning.isEmpty()) { parts << warning; }
	return parts.join(QStringLiteral("  %1  ").arg(QChar(0x00b7)));
}

QString ModelViewport::effectiveRenderModeName() const
{
	// Textured mode falls back to flat shading without a skin; say so rather
	// than name a mode the viewport is not drawing.
	if (m_renderMode == ModelViewportRenderMode::Textured && !hasSkin()) {
		return tr("Flat shaded (no skin)");
	}
	return modelViewportRenderModeDisplayName(m_renderMode);
}

QStringList ModelViewport::statusLines() const
{
	QStringList lines;
	lines << tr("Mode: %1").arg(effectiveRenderModeName());
	if (!m_hasMesh) {
		lines << tr("Model: not loaded");
		return lines;
	}

	const QString formatName = modelMeshFormatDisplayName(m_mesh.format);
	lines << (m_mesh.formatId.isEmpty()
			? tr("Format: %1").arg(formatName)
			: tr("Format: %1 (%2 %3)").arg(formatName, m_mesh.formatId).arg(m_mesh.version));
	if (!m_mesh.geometryAvailable || m_meshTriangles.isEmpty()) {
		lines << tr("Geometry: not decoded for this format");
		return lines;
	}

	int visibleTriangles = m_visibleTriangles;
	int culledTriangles = m_culledTriangles;
	if (m_presentedRaster && m_presentedRaster->geometry) {
		computeTriangleCounts(*m_presentedRaster, &visibleTriangles, &culledTriangles);
	}
	lines << tr("Surfaces %1, triangles %2 (%3 drawn, %4 culled)")
			 .arg(m_mesh.surfaces.size())
			 .arg(m_meshTriangles.size())
			 .arg(visibleTriangles)
			 .arg(culledTriangles);
	const QString frameName = (m_frame >= 0 && m_frame < m_mesh.frames.size()) ? m_mesh.frames.at(m_frame).name
										  : QString();
	lines << (frameName.isEmpty()
			? tr("Frame %1 of %2").arg(m_frame + 1).arg(m_frameTotal)
			: tr("Frame %1 of %2 (%3)").arg(m_frame + 1).arg(m_frameTotal).arg(frameName));
	if (!m_nativeMdl) { lines << (m_animation.isEmpty()
			? tr("Animation: all frames")
			: tr("Animation: %1 (frames %2-%3)")
				  .arg(m_animation)
				  .arg(m_rangeFirst + 1)
				  .arg(m_rangeFirst + m_rangeCount)); }
	if (m_nativeMdl) {
		lines << mdlPlaybackSummary();
	} else if (m_reducedMotion) {
		lines << tr("Playback: disabled by reduced motion; step frames with Page Up and Page Down");
	} else if (m_playing) {
		lines << tr("Playback: playing at %1 fps").arg(localeNumber(m_fps));
	} else {
		lines << tr("Playback: paused (%1 fps)").arg(localeNumber(m_fps));
	}
	lines << (!m_nativeMdl && m_interpolateAnimation ? tr("Smooth preview; pausing returns to the stored frame") : tr("Stored-frame preview"));
	const auto warning = interpolationWarning();
	if (!warning.isEmpty()) { lines << warning; }
	lines << (m_skin.isNull() ? tr("Skin: none loaded")
				  : tr("Skin: %1 x %2").arg(m_skin.width()).arg(m_skin.height()));
	if (!m_surfaceSkins.isEmpty()) { lines << tr("Material images: %Ln surface(s)", nullptr, int(m_surfaceSkins.size())); }
	if (m_perspective) {
		lines << tr("Camera: at %1 %2 %3, heading %4 degrees, pitch %5 degrees, %6 degree view")
				 .arg(localeNumber(m_eye.x, 0, 'f'), localeNumber(m_eye.y, 0, 'f'), localeNumber(m_eye.z, 0, 'f'),
					  localeNumber(m_lookYaw, 0, 'f'), localeNumber(m_lookPitch, 0, 'f'), localeNumber(m_fov, 0, 'f'));
	} else {
		lines << tr("View: yaw %1 degrees, pitch %2 degrees, pixels per unit %3")
				 .arg(localeNumber(m_yaw, 0, 'f'), localeNumber(m_pitch, 0, 'f'), localeNumber(m_scale, 2, 'f'));
	}
	lines << (m_backfaceCulling ? tr("Backfaces: culled") : tr("Backfaces: drawn (single-sided model)"));
	if (frameInFlight()) { lines << tr("Rendering model…"); }
	if (!m_renderDeviceSummary.isEmpty()) { lines << tr("Renderer: %1").arg(m_renderDeviceSummary); }
	if (m_rasterFailed) { lines << renderFailureText(); }
	return lines;
}

void ModelViewport::setControlsHelp(const QString& text)
{
	m_controlsHelp = text;
	setAccessibleDescription(accessibleSummary());
}

QString ModelViewport::accessibleSummary() const
{
	QString summary = accessibleSummaryWithoutHelp();
	if (m_lookHoldActive) { summary += QLatin1Char(' ') + tr("Temporary mouse look while holding %1.").arg(m_controls.lookHoldKey); }
	if (m_nativeMdl) { summary += QLatin1Char(' ') + mdlPlaybackSummary(); }
	else if (m_interpolateAnimation) { summary += QLatin1Char(' ') + tr("Smooth animation preview. Pause to edit the current stored pose."); }
	const auto interpolation = interpolationWarning();
	if (!interpolation.isEmpty()) { summary += QLatin1Char(' ') + interpolation; }
	if (m_materialStrokeRaster) {
		summary += QLatin1Char(' ') + (materialStrokeActive()
			? tr("Surface transfer stroke: %n surface(s) in preview. Release applies one undo step; Escape cancels.", nullptr, m_surfaceStrokeCount)
			: tr("Finishing surface transfer. Escape cancels before the edit is applied."));
	}
	if (m_surfaceTool != ModelViewportSurfaceTool::None) {
		summary += QLatin1Char(' ') + (m_surfaceTool == ModelViewportSurfaceTool::Paint
			? tr("Paint materials: drag the left button over map surfaces. Release applies one undo step. Escape cancels. Use the material target field for keyboard editing.")
			: tr("Sample materials: click a map surface to choose its material. Escape returns to navigation."));
		if (m_surfaceStrokeActive) { summary += QLatin1Char(' ') + tr("%n surface(s) in the pending stroke.", nullptr, m_surfaceStrokeCount); }
	}
	if (!m_editSurfaces.isEmpty()) { summary += QStringLiteral(" ") + tr("%Ln whole surface(s) selected. Transforms use one common pivot and include unused vertices.", nullptr, int(m_editSurfaces.size())); }
	if (m_vertexPicking) { summary += QStringLiteral(" ") + tr("Vertex selection: choose a visible point on the active surface or use the component table."); }
	if (m_vertexPicking && m_xrayVertices) { summary += QStringLiteral(" ") + tr("X-ray vertices enabled; hidden vertices can be selected."); }
	if (m_showTags) { summary += QStringLiteral(" ") + tr("Attachment tags are drawn through the model as named diamonds with labelled local axes."); }
	if (m_showJoints) { summary += QLatin1Char(' ') + jointSummary(); }
	if (m_showCollision && !m_mesh.collisionBoxes.isEmpty()) {
		summary += QStringLiteral(" ") + tr("Number of collision boxes drawn at the preview pose: %Ln; the selected box has solid thicker edges. Selected collision: %1.", nullptr, int(m_mesh.collisionBoxes.size()))
			.arg(m_editCollision.isEmpty() ? tr("None") : m_editCollision);
	}
	if (m_tagPicking) { summary += QStringLiteral(" ") + tr("Tag selection: choose an attachment origin or use the component table. Move and rotate edit its pose; scaling is unavailable."); }
	if (!m_editTag.isEmpty()) { summary += QStringLiteral(" ") + tr("Selected attachment: %1.").arg(m_editTag); }
	if (m_collisionPicking) { summary += QStringLiteral(" ") + tr("Collision selection: choose a box edge or a component-table row. Move and rotate use the chosen transform axes; scale follows the box's local axes. Geometry provides numeric transforms and pivots."); }
	if (m_moveGizmo && (!m_editSurfaces.isEmpty() || !m_editVertices.isEmpty() || !m_editTag.isEmpty() || !m_editCollision.isEmpty() || !m_editJoint.isEmpty())) {
		summary += QStringLiteral(" ") + tr("Transform axes: %1.").arg(m_transformAxesName.isEmpty() ? tr("World") : m_transformAxesName);
		if (!m_transformAxesAvailable) summary += QStringLiteral(" ") + tr("Selection axes are unavailable. Choose a usable face, world axes or custom axes in Geometry.");
		if (m_transformTool == ModelTransformTool::Move) { summary += QStringLiteral(" ") + tr("Move gizmo: X, Y and Z arrows constrain translation; the centre moves in the view plane. Escape cancels. Numeric transforms are available in Geometry."); }
		else if (m_transformTool == ModelTransformTool::Rotate) { summary += QStringLiteral(" ") + tr("Rotate gizmo: X, Y and Z rings turn around the chosen axes. Drag the Free centre or empty space inside the dashed circle for trackball rotation; beyond the circle, the drag follows its rim. Snap keeps the free rotation axis and rounds its angle. Edge-on rings use their projected tangent. Escape cancels. Numeric rotation and pivot controls are in Geometry."); }
		else if (!m_editCollision.isEmpty()) { summary += QStringLiteral(" ") + tr("Scale gizmo: Local X, Y and Z handles resize the collision box; the centre scales uniformly. Factors remain positive; use Geometry for explicit mirroring. Escape cancels."); }
		else { summary += QStringLiteral(" ") + tr("Scale gizmo: labelled boxes scale along the chosen axes; the centre scales uniformly. Factors remain positive; use Geometry for explicit mirroring. Escape cancels."); }
	}
	if (m_editMoveActive) {
		if (m_transformTool == ModelTransformTool::Rotate && m_transformHandle == 3) { summary += QStringLiteral(" ") + tr("Free rotation preview. The starting view, pivot and transform axes remain fixed."); }
		const auto value = m_transformTool == ModelTransformTool::Move ? m_editTransform.translation : m_transformTool == ModelTransformTool::Rotate ? m_editTransform.rotation : m_editTransform.scale;
		summary += QStringLiteral(" ") + tr("Transform preview: X %1, Y %2, Z %3.").arg(localeNumber(value.x), localeNumber(value.y), localeNumber(value.z));
		if (!m_editTransformValid) { summary += QStringLiteral(" ") + tr("This pointer position cannot produce a valid transform. Releasing cancels the gesture."); }
	}
	if (m_edgePicking) { summary += QStringLiteral(" ") + tr("Edge selection mode: choose an edge on a visible face or use the component table. %Ln edge(s) selected.", nullptr, int(m_selectedEdges.size())); }
	if (m_selectionResizeEnabled && !m_brushDrawTool) { summary += QStringLiteral(" ") + selectionResizeSummary(); }
	if (m_brushDrawTool) { summary += QStringLiteral(" ") + brushDrawSummary(); }
	if (m_assembleTool) { summary += QStringLiteral(" ") + brushAssembleSummary(); }
	if (frameInFlight()) { summary += QStringLiteral(" ") + tr("Rendering model…"); }
	if (m_pointerDriving) { summary += QStringLiteral(" ") + tr("Position steering; release or Escape stops movement."); }
	if (m_componentMode) { summary += QStringLiteral(" ") + componentSummary(); }
	if (objectGizmoShown()) { summary += QStringLiteral(" ") + m_objectGizmo->summary(); }
	if (m_planeDrag->active()) { summary += QStringLiteral(" ") + m_planeDrag->summary(); }
	else if (m_buildMode) {
		summary += QStringLiteral(" ") + tr("Build tool: drag a selected brush's face out to extrude a new brush, or in to split a slab off; "
			"Shift and a drag on the selection lay copies end to end.");
	}
	if (!m_groupContextLabel.isEmpty()) { summary += QStringLiteral(" ") + tr("Editing group: %1").arg(m_groupContextLabel); }
	if (m_hasMesh && m_linkedGroups.drawsAnything()) {
		summary += QStringLiteral(" ") + levelLinkedGroupsDescription(m_linkedGroups.boxes, m_linkedGroups.inUse, m_linkedGroups.showAll);
	}
	if (m_texturedSurfaceCount > 0) { summary += QStringLiteral(" ") + tr("%n independent textured face(s) selected.",nullptr,m_texturedSurfaceCount); }
	if (m_clipMode) { summary += QStringLiteral(" ") + clipSummary(); }
	if (m_rasterFailed) { summary += QStringLiteral(" ") + renderFailureText(); }
	return m_controlsHelp.isEmpty() ? summary : summary + QStringLiteral(" ") + m_controlsHelp;
}

QString ModelViewport::accessibleSummaryWithoutHelp() const
{
	if (!m_hasMesh) {
		return tr("Model viewport: no model is loaded, so there is nothing to draw.");
	}
	const QString formatName = modelMeshFormatDisplayName(m_mesh.format);
	if (!m_mesh.geometryAvailable || m_meshTriangles.isEmpty()) {
		return tr("Model viewport: a %1 header is loaded, but its geometry is not decoded, so nothing is drawn.")
			.arg(formatName);
	}
	if (m_perspective) {
		// One fragment per count, so each takes its own plural form.
		return tr("Camera view of %1 and %2 in %3 mode, standing at %4 %5 %6, heading %7 degrees and pitched %8 degrees%9.")
			.arg(tr("%Ln surface(s)", nullptr, int(m_mesh.surfaces.size())), tr("%Ln triangle(s)", nullptr, int(m_meshTriangles.size())),
				 effectiveRenderModeName(), localeNumber(m_eye.x, 0, 'f'), localeNumber(m_eye.y, 0, 'f'), localeNumber(m_eye.z, 0, 'f'),
				 localeNumber(m_lookYaw, 0, 'f'), localeNumber(m_lookPitch, 0, 'f'), m_looking ? tr(", in mouse look") : QString());
	}
	const QString animation = m_nativeMdl ? tr("native MDL frame %1").arg(m_mdlPlayback.nativeFrame)
		: m_animation.isEmpty() ? tr("all frames") : m_animation;
	const QString playback = m_reducedMotion ? tr("playback disabled by reduced motion")
						 : (m_playing ? tr("playing") : tr("paused"));
	return tr("Model viewport showing a %1 model with %2 and %3 in %4 mode, frame %L5 of %L6, "
		  "animation %7, %8; orbited to yaw %9 and pitch %10 degrees.")
		.arg(formatName, tr("%Ln surface(s)", nullptr, int(m_mesh.surfaces.size())), tr("%Ln triangle(s)", nullptr, int(m_meshTriangles.size())),
			 effectiveRenderModeName())
		.arg(m_frame + 1)
		.arg(m_frameTotal)
		.arg(animation, playback, localeNumber(m_yaw, 0, 'f'), localeNumber(m_pitch, 0, 'f'));
}

QSize ModelViewport::sizeHint() const
{
	return QSize(520, 420);
}

QSize ModelViewport::minimumSizeHint() const
{
	return QSize(220, 180);
}

void ModelViewport::rebuildMeshTriangles()
{
	// Flattening happens here and only here: paintEvent must never rebuild the
	// triangle list, and the list does not depend on the frame or the camera.
	m_meshTriangles.clear();
	m_visibleTriangles = 0;
	m_culledTriangles = 0;
	if (!m_hasMesh) {
		invalidateProjection();
		return;
	}

	int total = 0;
	// Const access only: a mirror pane knows its mesh is unchanged by still
	// sharing the source's arrays, which a detaching loop would end.
	for (const ModelSurface& surface : std::as_const(m_mesh.surfaces)) {
		total += static_cast<int>(surface.triangles.size());
	}
	m_meshTriangles.reserve(total);
	for (int surfaceIndex = 0; surfaceIndex < m_mesh.surfaces.size(); ++surfaceIndex) {
		const ModelSurface& surface = m_mesh.surfaces.at(surfaceIndex);
		// A surface with no frame geometry cannot be drawn at all; a surface
		// whose indices run past its vertex list is malformed, and those
		// triangles are dropped rather than trusted.
		if (surface.frames.isEmpty()) {
			continue;
		}
		int vertexLimit = surface.vertexCount;
		for (const ModelFrameGeometry& geometry : surface.frames) {
			vertexLimit = std::max(vertexLimit, static_cast<int>(geometry.positions.size()));
		}
		for (const ModelTriangle& triangle : surface.triangles) {
			if (triangle.a < 0 || triangle.b < 0 || triangle.c < 0) {
				continue;
			}
			if (triangle.a >= vertexLimit || triangle.b >= vertexLimit || triangle.c >= vertexLimit) {
				continue;
			}
			MeshTriangle entry;
			entry.surface = surfaceIndex;
			entry.a = triangle.a;
			entry.b = triangle.b;
			entry.c = triangle.c;
			m_meshTriangles.append(entry);
		}
	}
	invalidateProjection();
}

void ModelViewport::setSurfaceSkins(const QHash<int, QImage>& skins)
{
	QHash<qint64, QImage> previousImages;
	QHash<qint64, bool> previousAlpha;
	previousImages.reserve(m_surfaceSkinSources.size());
	previousAlpha.reserve(m_surfaceSkinSources.size());
	for (auto it = m_surfaceSkinSources.cbegin(); it != m_surfaceSkinSources.cend(); ++it) {
		const auto skinIt = m_surfaceSkins.constFind(it.key());
		if (skinIt != m_surfaceSkins.cend()) {
			previousImages.insert(it.value(), skinIt.value());
			previousAlpha.insert(it.value(), m_surfaceSkinAlpha.contains(it.key()));
		}
	}
	invalidateRaster(true);
	m_surfaceSkins.clear(); m_surfaceSkinAlpha.clear(); m_surfaceSkinSources.clear();
	for (auto it = skins.cbegin(); it != skins.cend(); ++it) {
		if (it.key() < 0 || it.key() >= m_mesh.surfaces.size() || it.value().isNull()) { continue; }
		const qint64 key = it.value().cacheKey();
		const auto cachedImage = previousImages.constFind(key);
		if (cachedImage != previousImages.cend()) {
			m_surfaceSkins.insert(it.key(), cachedImage.value());
			m_surfaceSkinSources.insert(it.key(), key);
			if (previousAlpha.value(key, false)) { m_surfaceSkinAlpha.insert(it.key()); }
			continue;
		}
		const QImage converted = it.value().format() == QImage::Format_ARGB32_Premultiplied
			? it.value()
			: it.value().convertToFormat(QImage::Format_ARGB32_Premultiplied);
		m_surfaceSkins.insert(it.key(), converted);
		m_surfaceSkinSources.insert(it.key(), key);
		if (modelSkinHasAlpha(converted)) { m_surfaceSkinAlpha.insert(it.key()); }
	}
	invalidateProjection(); setAccessibleDescription(accessibleSummary()); update();
}

void ModelViewport::setGameSkins(const QHash<int, QImage>& skins, const QHash<int, QImage>& glows, bool nearest)
{
	QHash<int, QImage> wanted, wantedGlows;
	for (auto it = skins.cbegin(); it != skins.cend(); ++it) {
		if (it.key() < 0 || it.key() >= m_mesh.surfaces.size() || it.value().isNull()) { continue; }
		wanted.insert(it.key(), it.value());
		const QImage glow = glows.value(it.key());
		if (!glow.isNull()) { wantedGlows.insert(it.key(), glow); }
	}
	const auto sameSurfaces = [](const QHash<int, QImage>& a, const QHash<int, QImage>& b) {
		if (a.size() != b.size()) { return false; }
		for (auto it = a.keyBegin(); it != a.keyEnd(); ++it) { if (!b.contains(*it)) { return false; } }
		return true;
	};
	// New pixels on the same surfaces, such as each dab of an in-view paint
	// stroke, redraw behind the frame on show; only a different set of
	// surfaces, or starting or ending the preview, retires it.
	const bool sameSet = nearest == m_gameNearest && sameSurfaces(wanted, m_gameSkins) && sameSurfaces(wantedGlows, m_gameGlows);
	if (!sameSet) {
		invalidateRaster(true);
		m_gameSkins.clear();
		m_gameGlows.clear();
		m_gameSkinAlpha.clear();
		m_gameSkinSources.clear();
		m_gameGlowSources.clear();
		m_gameNearest = nearest;
	}
	bool changed = false;
	for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
		if (m_gameSkins.contains(it.key()) && m_gameSkinSources.value(it.key()) == it.value().cacheKey()) { continue; }
		const QImage converted = it.value().format() == QImage::Format_ARGB32_Premultiplied
			? it.value()
			: it.value().convertToFormat(QImage::Format_ARGB32_Premultiplied);
		m_gameSkins.insert(it.key(), converted);
		m_gameSkinSources.insert(it.key(), it.value().cacheKey());
		if (modelSkinHasAlpha(converted)) { m_gameSkinAlpha.insert(it.key()); } else { m_gameSkinAlpha.remove(it.key()); }
		changed = true;
	}
	for (auto it = wantedGlows.cbegin(); it != wantedGlows.cend(); ++it) {
		if (m_gameGlows.contains(it.key()) && m_gameGlowSources.value(it.key()) == it.value().cacheKey()) { continue; }
		const QImage converted = it.value().format() == QImage::Format_ARGB32_Premultiplied
			? it.value()
			: it.value().convertToFormat(QImage::Format_ARGB32_Premultiplied);
		m_gameGlows.insert(it.key(), converted);
		m_gameGlowSources.insert(it.key(), it.value().cacheKey());
		changed = true;
	}
	if (sameSet && changed) { invalidateRaster(false); }
	if (!sameSet || changed) { setAccessibleDescription(accessibleSummary()); update(); }
}

void ModelViewport::updateSurfaceSkinImages(const QHash<int, QImage>& skins)
{
	bool changed = false;
	for (auto it = skins.cbegin(); it != skins.cend(); ++it) {
		if (it.key() < 0 || it.key() >= m_mesh.surfaces.size() || it.value().isNull()) { continue; }
		// An animated material shows the same frames again and again.
		if (m_surfaceSkins.contains(it.key()) && m_surfaceSkinSources.value(it.key()) == it.value().cacheKey()) { continue; }
		const QImage converted = it.value().format() == QImage::Format_ARGB32_Premultiplied
			? it.value()
			: it.value().convertToFormat(QImage::Format_ARGB32_Premultiplied);
		m_surfaceSkins.insert(it.key(), converted);
		m_surfaceSkinSources.insert(it.key(), it.value().cacheKey());
		if (modelSkinHasAlpha(converted)) { m_surfaceSkinAlpha.insert(it.key()); } else { m_surfaceSkinAlpha.remove(it.key()); }
		changed = true;
	}
	// A redraw without retiring the projection: interactions keep going.
	if (changed) { invalidateRaster(false); update(); }
}

QImage ModelViewport::surfaceSkinImage(int surface) const
{
	return m_surfaceSkins.value(surface);
}

void ModelViewport::invalidateProjection()
{
	m_componentCycle.reset();
	finishClipPoint(false);
	// A released move only waits for its draft: its delta is in world units,
	// and the owner checks the map and selection again before committing, so
	// a resize or camera change after release keeps the edit.
	if (!m_componentReleasePending) { finishComponentMove(false); }
	m_componentBanding = false;
	if (!m_materialStrokePreviewChange) { finishMaterialStroke(false); clearMaterialStrokePreview(); }
	finishBrushDraw(false);
	finishSelectionResize(false);
	finishSurfaceStroke(false);
	++m_projectionRevision;
	m_projectionDirty = true;
	if (m_presentedRaster && m_lastCameraChangeClock.isValid() && m_lastCameraChangeClock.elapsed() < 180) {
		m_rapidCameraMotion = true;
	}
	m_lastCameraChangeClock.start();
	invalidateRaster();
}

ModelViewport::Camera ModelViewport::buildCamera() const
{
	Camera camera;
	if (m_perspective) {
		// Quake's axes: yaw turns about +Z from +X, pitch lifts the view.
		camera.forward = viewDirection();
		camera.right = normalizeVec(crossVec(camera.forward, makeVec(0.0, 0.0, 1.0)), makeVec(0.0, -1.0, 0.0));
		camera.up = normalizeVec(crossVec(camera.right, camera.forward), makeVec(0.0, 0.0, 1.0));
		// `eye` keeps its meaning for lighting: toward the viewer.
		camera.eye = makeVec(-camera.forward.x, -camera.forward.y, -camera.forward.z);
		camera.light = normalizeVec(makeVec(camera.eye.x + 0.45 * camera.up.x - 0.30 * camera.right.x,
						    camera.eye.y + 0.45 * camera.up.y - 0.30 * camera.right.y,
						    camera.eye.z + 0.45 * camera.up.z - 0.30 * camera.right.z),
			camera.eye);
		camera.origin = QPointF(width() * 0.5, height() * 0.5);
		camera.position = m_eye;
		const double halfHeight = std::max(1.0, height() * 0.5);
		camera.focal = halfHeight / std::tan(std::clamp(m_fov, kMinFieldOfView, kMaxFieldOfView) * kPi / 360.0);
		camera.scale = camera.focal / std::max(m_focusDistance, 1.0);
		return camera;
	}
	const double yawRadians = m_yaw * kPi / 180.0;
	const double pitchRadians = m_pitch * kPi / 180.0;
	const double cosPitch = std::cos(pitchRadians);
	// idTech is Z-up, so the orbit azimuth turns in the X/Y plane and the
	// elevation lifts along +Z. Building the basis this way is what keeps a
	// model standing upright instead of lying on its side.
	camera.eye = normalizeVec(
		makeVec(cosPitch * std::cos(yawRadians), cosPitch * std::sin(yawRadians), std::sin(pitchRadians)),
		makeVec(1.0, 0.0, 0.0));
	// Keep azimuth meaningful at the orthographic poles, including exact XY views.
	camera.right = makeVec(-std::sin(yawRadians), std::cos(yawRadians), 0.0);
	camera.up = normalizeVec(crossVec(camera.eye, camera.right), makeVec(0.0, 0.0, 1.0));
	// A fixed headlight just above and left of the camera. It is attached to the
	// camera rather than the world so a model is never lit from behind and never
	// needs a lighting rig to be legible.
	camera.light = normalizeVec(makeVec(camera.eye.x + 0.45 * camera.up.x - 0.30 * camera.right.x,
					    camera.eye.y + 0.45 * camera.up.y - 0.30 * camera.right.y,
					    camera.eye.z + 0.45 * camera.up.z - 0.30 * camera.right.z),
		camera.eye);
	camera.origin = QPointF(width() * 0.5 + m_pan.x(), height() * 0.5 + m_pan.y());
	camera.scale = m_scale;
	return camera;
}

QPointF ModelViewport::projectPoint(const Camera& camera, const ModelVec3& point, double* depthOut) const
{
	if (m_perspective) {
		double x = 0.0;
		double y = 0.0;
		double z = 0.0;
		toView(point, &x, &y, &z);
		if (depthOut != nullptr) {
			*depthOut = -z;
		}
		if (z < kNearPlane) {
			// Behind the camera or too close: no honest place on screen.
			return QPointF(std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN());
		}
		return fromView(x, y, z);
	}
	const ModelVec3 relative = makeVec(static_cast<double>(point.x) - m_center.x,
		static_cast<double>(point.y) - m_center.y, static_cast<double>(point.z) - m_center.z);
	const double viewX = dotVec(relative, camera.right);
	const double viewY = dotVec(relative, camera.up);
	if (depthOut != nullptr) {
		*depthOut = dotVec(relative, camera.eye);
	}
	// Orthographic: no perspective divide, so a straight world line stays a
	// straight screen line and linear interpolation is exact. Screen Y
	// grows downwards, hence the flip.
	return QPointF(camera.origin.x() + viewX * camera.scale, camera.origin.y() - viewY * camera.scale);
}

void ModelViewport::ensureProjection()
{
	const double pixelRatio = devicePixelRatioF();
	if (!qFuzzyCompare(pixelRatio + 1.0, m_cachedPixelRatio + 1.0)) {
		m_cachedPixelRatio = pixelRatio;
		invalidateProjection();
	}
	if (!m_projectionDirty) { return; }
	m_projectionDirty = false;
	m_camera = buildCamera();
}

ModelViewportHit ModelViewport::hitAt(const QPointF& point)
{
	ensureProjection();
	return hitTest(point);
}

ModelViewportEdgeHit ModelViewport::edgeAt(const QPointF& point, double tolerance)
{
	ensureProjection();
	ModelViewportEdgeHit result;
	if (!std::isfinite(tolerance) || tolerance < 0 || tolerance > 64 || isRendering() || m_editMoveActive) { return result; }
	double closest = tolerance * tolerance;
	const auto testTriangle = [&](int triangleIndex) {
		if (triangleIndex < 0 || triangleIndex >= m_meshTriangles.size()) { return; }
		const auto& triangle = m_meshTriangles[triangleIndex];
		if (triangle.surface < 0 || triangle.surface >= m_mesh.surfaces.size()) { return; }
		const auto& part = m_mesh.surfaces.at(triangle.surface);
		if (part.frames.isEmpty()) { return; }
		const int vertexCount = int(part.frames[std::min(m_frame, int(part.frames.size()) - 1)].positions.size());
		if (triangle.a < 0 || triangle.a >= vertexCount || triangle.b < 0 || triangle.b >= vertexCount || triangle.c < 0 || triangle.c >= vertexCount) {
			return;
		}
		for (auto edge : {qMakePair(triangle.a, triangle.b), qMakePair(triangle.b, triangle.c), qMakePair(triangle.c, triangle.a)}) {
			QPointF a, b;
			if (!projectSegment(editVertexPosition(triangle.surface, edge.first), editVertexPosition(triangle.surface, edge.second), &a, &b)) { continue; }
			const auto delta = b - a;
			const double length = QPointF::dotProduct(delta, delta);
			if (length <= 1e-12) { continue; }
			const double t = std::clamp(QPointF::dotProduct(point - a, delta) / length, 0.0, 1.0);
			const auto offset = point - (a + t * delta);
			const double distance = QPointF::dotProduct(offset, offset);
			const auto canonical = qMakePair(std::min(edge.first, edge.second), std::max(edge.first, edge.second));
			if (distance < closest || (distance == closest && (!result.valid || canonical < qMakePair(result.a, result.b)))) {
				closest = distance; result = {true, triangle.surface, canonical.first, canonical.second};
			}
		}
	};
	const auto hit = hitTest(point);
	if (hit.valid) {
		testTriangle(hit.triangle);
		if (result.valid) {
			return result;
		}
	}
	if (m_sceneStale || !presentedFrameCurrent() || !m_hasMesh || tolerance <= 0) { return result; }
	ensurePresentedIds();
	// Silhouette edges: check visible triangles in the ID buffer within tolerance.
	const int radius = int(std::ceil(tolerance));
	const int step = radius > 12 ? 2 : 1;
	QSet<int> nearby;
	for (int dy = -radius; dy <= radius; dy += step) {
		for (int dx = -radius; dx <= radius; dx += step) {
			if (dx * dx + dy * dy > radius * radius) { continue; }
			const QPointF sample(point.x() + dx, point.y() + dy);
			if (sample.x() < 0 || sample.y() < 0 || sample.x() >= width() || sample.y() >= height()) { continue; }
			const int tri = triangleIdAt(m_presentedRaster->result, sample);
			if (tri >= 0 && tri < m_meshTriangles.size()) { nearby.insert(tri); }
		}
	}
	for (int tri : std::as_const(nearby)) { testTriangle(tri); }
	// Wireframe views have no filled triangle IDs: fall back to projected edges.
	if (!result.valid && m_renderMode == ModelViewportRenderMode::Wireframe) {
		for (int tri = 0; tri < m_meshTriangles.size(); ++tri) {
			if (m_editSurface >= 0 && m_meshTriangles[tri].surface != m_editSurface) { continue; }
			testTriangle(tri);
		}
	}
	return result;
}

ModelViewportHit ModelViewport::hitTest(const QPointF& viewPoint) const
{
	ModelViewportHit hit;
	if (!std::isfinite(viewPoint.x()) || !std::isfinite(viewPoint.y()) || viewPoint.x() < 0 || viewPoint.y() < 0
		|| viewPoint.x() >= width() || viewPoint.y() >= height()) { return hit; }
	// Never select stale geometry during a camera, pose or material change,
	// nor from a scene its owner is replacing.
	if (m_sceneStale || !presentedFrameCurrent()) { return hit; }
	ensurePresentedIds();
	const int index = presentedTriangleAt(viewPoint);
	if (index >= 0 && index < m_meshTriangles.size()) {
		hit.valid = true;
		hit.triangle = index;
		hit.surface = m_meshTriangles.at(index).surface;
		hit.surfaceName = m_mesh.surfaces.at(hit.surface).name;
	}
	return hit;
}

int ModelViewport::presentedTriangleAt(const QPointF& viewPoint) const
{
	return refinedTriangleAt(m_presentedRaster->result,m_meshTriangles.size(),viewPoint,editRay(viewPoint),
		[this](int triangle) { return triangleOutline(triangle); },
		[this](int triangle) {
			const auto& source = m_meshTriangles.at(triangle);
			return std::array<ModelVec3,3>{editVertexPosition(source.surface,source.a),
				editVertexPosition(source.surface,source.b),editVertexPosition(source.surface,source.c)};
		});
}

int ModelViewport::materialStrokeTriangleAt(const QPointF& point) const
{
	if (!m_materialStrokeRaster || !std::isfinite(point.x()) || !std::isfinite(point.y())
		|| point.x() < 0 || point.y() < 0 || point.x() >= width() || point.y() >= height()) { return -1; }
	// Material regrouping changes flattened triangle IDs. Picking stays bound
	// to the mouse-down frame until this transaction ends; previews use their
	// own triangle ordering. No camera or geometry edit can run during a stroke.
	const auto& raster = *m_materialStrokeRaster;
	const auto& geometry = raster.geometry;
	const auto count = raster.meshTriangles.size();
	if (!geometry || geometry->valid.size() != count || geometry->vertices.size() < count*3*44) { return -1; }
	const auto cornersFor = [&](int triangle) {
		return std::array<ModelVec3,3>{geometry->corner(triangle,0),geometry->corner(triangle,1),geometry->corner(triangle,2)};
	};
	const auto outlineFor = [&](int triangle) {
		QPolygonF outline;
		if (!geometry->valid.testBit(triangle)) { return outline; }
		const auto corners = cornersFor(triangle);
		if (!raster.perspective) {
			for (const auto& corner : corners) { outline << raster.projectPoint(corner,nullptr); }
			return outline;
		}
		// Use the frozen world-space render corners, including skeletal poses
		// and near-plane clipping, rather than the regrouped preview mesh.
		for (int corner = 0; corner < 3; ++corner) {
			double x[2], y[2], z[2];
			raster.toView(corners[size_t(corner)],&x[0],&y[0],&z[0]);
			raster.toView(corners[size_t((corner+1)%3)],&x[1],&y[1],&z[1]);
			const bool here = z[0] >= kNearPlane, there = z[1] >= kNearPlane;
			if (here) { outline << raster.fromView(x[0],y[0],z[0]); }
			if (here != there) {
				const double t = (kNearPlane-z[0])/(z[1]-z[0]);
				outline << raster.fromView(x[0]+t*(x[1]-x[0]),y[0]+t*(y[1]-y[0]),kNearPlane);
			}
		}
		return outline;
	};
	ModelPickRay ray;
	const auto& camera = raster.camera;
	if (raster.perspective) {
		const double x = (point.x()-camera.origin.x())/camera.focal;
		const double y = (camera.origin.y()-point.y())/camera.focal;
		ray = {raster.eye,normalizeVec(makeVec(camera.forward.x+camera.right.x*x+camera.up.x*y,
			camera.forward.y+camera.right.y*x+camera.up.y*y,camera.forward.z+camera.right.z*x+camera.up.z*y),camera.forward),true};
	} else {
		const double x = (point.x()-camera.origin.x())/camera.scale;
		const double y = (camera.origin.y()-point.y())/camera.scale;
		ray = {makeVec(raster.center.x+camera.right.x*x+camera.up.x*y,raster.center.y+camera.right.y*x+camera.up.y*y,
			raster.center.z+camera.right.z*x+camera.up.z*y),{-camera.eye.x,-camera.eye.y,-camera.eye.z}};
	}
	return refinedTriangleAt(raster.result,count,point,ray,outlineFor,cornersFor);
}

void ModelViewport::clearMaterialStrokePreview()
{
	if (materialStrokeActive()) { finishMaterialStroke(false); return; }
	if (!m_materialStrokeRaster) { return; }
	auto original = std::move(m_materialStrokeRaster);
	const QScopedValueRollback guard(m_materialStrokePreviewChange, true);
	if (m_materialStrokePreviewChanged) { setMesh(original->mesh, true); setSurfaceSkins(m_materialStrokeSkins); setFaceGridTriangles(original->faceGridTriangles); }
	setHighlightedTriangles(m_materialStrokeHighlights); setSurfaceStrokePreview({}, 0);
	m_materialStrokeSkins.clear(); m_materialStrokeHighlights.clear(); m_materialStrokePreviewChanged = false;
}

void ModelViewport::applyOrbitDelta(double yawDelta, double pitchDelta)
{
	setOrbit(m_yaw + yawDelta, m_pitch + pitchDelta);
}

void ModelViewport::applyPanDelta(const QPointF& delta)
{
	// Panning is clamped so the model can never be flung so far off screen that
	// the user cannot find it again.
	const double limit = kPanLimitFactor * std::max(width(), height());
	const QPointF panned(std::clamp(m_pan.x() + delta.x(), -limit, limit),
		std::clamp(m_pan.y() + delta.y(), -limit, limit));
	if (qFuzzyCompare(panned.x() + 1.0, m_pan.x() + 1.0) && qFuzzyCompare(panned.y() + 1.0, m_pan.y() + 1.0)) {
		return;
	}
	m_pan = panned;
	invalidateProjection();
	if (!(m_rasterRunning && isNavigatingContinuously() && !m_raster.image.isNull())) {
		update();
	}
	Q_EMIT viewChanged();
}

void ModelViewport::applyZoomFactor(double factor, const QPointF& anchor)
{
	const double scale = clampScale(m_scale * factor);
	if (qFuzzyCompare(scale + 1.0, m_scale + 1.0)) {
		return;
	}
	// Keep the point under the cursor pinned: the model centre sits at
	// origin = half the widget plus the pan, so scaling about `anchor` is a pure
	// adjustment of the pan.
	const QPointF origin(width() * 0.5 + m_pan.x(), height() * 0.5 + m_pan.y());
	const QPointF offset = origin - anchor;
	const double ratio = scale / m_scale;
	m_scale = scale;
	m_pan += offset * (ratio - 1.0);
	const double limit = kPanLimitFactor * std::max(width(), height());
	m_pan = QPointF(std::clamp(m_pan.x(), -limit, limit), std::clamp(m_pan.y(), -limit, limit));
	invalidateProjection();
	announceView();
}

void ModelViewport::announceView()
{
	finishEditTransform(false);
	setAccessibleDescription(accessibleSummary());
	const bool deferPaintForGpu = (m_rasterRunning || m_rasterDirty) && isNavigatingContinuously()
		&& !m_raster.image.isNull() && isVisible();
	if (!deferPaintForGpu) {
		update();
	}
	Q_EMIT viewChanged();
}

void ModelViewport::paintEmptyState(QPainter& painter, const Palette& palette) const
{
	QFont headingFont = painter.font();
	headingFont.setBold(true);
	painter.setFont(headingFont);
	painter.setPen(QPen(palette.text, 1.0));
	const QRectF area = QRectF(rect()).adjusted(24.0, 24.0, -24.0, -24.0);
	const qreal headingHeight = painter.fontMetrics().height();
	const QRectF headingRect(area.left(), area.center().y() - headingHeight - 8.0, area.width(), headingHeight);
	painter.drawText(headingRect, Qt::AlignHCenter | Qt::AlignVCenter, tr("No model is loaded"));

	headingFont.setBold(false);
	painter.setFont(headingFont);
	painter.setPen(QPen(palette.subtleText, 1.0));
	const QRectF bodyRect(area.left(), area.center().y(), area.width(), area.height() / 2.0);
	painter.drawText(bodyRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
		tr("Select a model to preview it."));
}

void ModelViewport::paintNoGeometryState(QPainter& painter, const Palette& palette) const
{
	QFont headingFont = painter.font();
	headingFont.setBold(true);
	painter.setFont(headingFont);
	painter.setPen(QPen(palette.text, 1.0));
	const QRectF area = QRectF(rect()).adjusted(24.0, 24.0, -24.0, -24.0);
	const qreal headingHeight = painter.fontMetrics().height();
	const QRectF headingRect(area.left(), area.center().y() - headingHeight - 8.0, area.width(), headingHeight);
	painter.drawText(headingRect, Qt::AlignHCenter | Qt::AlignVCenter,
		tr("%1 header read, no drawable geometry").arg(modelMeshFormatDisplayName(m_mesh.format)));

	headingFont.setBold(false);
	painter.setFont(headingFont);
	painter.setPen(QPen(palette.subtleText, 1.0));
	const QRectF bodyRect(area.left(), area.center().y(), area.width(), area.height() / 2.0);
	painter.drawText(bodyRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
		tr("The file parsed, but this format's meshes are not decoded yet. The model inspector still lists "
		   "its header fields, frames and skins."));
}

void ModelViewport::paintGround(QPainter& painter, const Palette& palette) const
{
	// The ground grid is drawn before the model. A painter's algorithm would
	// otherwise have to sort grid segments against triangles for very little
	// gain; instead the grid reads as a floor the model stands on.
	const double spacing = resolvedGroundGridSpacing(m_gridSpacing, m_perspective ? m_camera.scale : m_scale, m_radius);
	if (spacing <= 0.0) {
		return;
	}
	double extent = std::max(m_radius * 2.0, spacing * 4.0);
	int lines = static_cast<int>(std::floor(extent / spacing)) * 2 + 1;
	if (lines > kMaxGridLines) {
		lines = kMaxGridLines;
	}
	const int half = std::max((lines - 1) / 2, 1);
	const qint64 baseX = m_gridSpacing > 0.0 && m_perspective
		? static_cast<qint64>(std::llround(m_camera.position.x / (8.0 * spacing))) * 8
		: 0;
	const qint64 baseY = m_gridSpacing > 0.0 && m_perspective
		? static_cast<qint64>(std::llround(m_camera.position.y / (8.0 * spacing))) * 8
		: 0;
	const double minX = static_cast<double>(baseX - half) * spacing;
	const double maxX = static_cast<double>(baseX + half) * spacing;
	const double minY = static_cast<double>(baseY - half) * spacing;
	const double maxY = static_cast<double>(baseY + half) * spacing;

	// Clip projected 2D segments to the viewport before handing them to Qt's
	// software rasterizer: perspective lines crossing near the near plane can
	// otherwise project tens of thousands of pixels outside the widget.
	const QRectF clipBounds = QRectF(rect()).adjusted(-4.0, -4.0, 4.0, 4.0);
	QVarLengthArray<QLineF, 256> minorLines;
	QVarLengthArray<QLineF, 64> majorLines;
	QVarLengthArray<QLineF, 4> axisLines;
	const auto addLine = [&](ModelVec3 from, ModelVec3 to, int tier) {
		QPointF a;
		QPointF b;
		if (clipSegmentToFarClip(&from, &to) && projectSegment(from, to, &a, &b) && clipLineToRect(&a, &b, clipBounds)) {
			if (tier == 2) {
				axisLines.append(QLineF(a, b));
			} else if (tier == 1) {
				majorLines.append(QLineF(a, b));
			} else {
				minorLines.append(QLineF(a, b));
			}
		}
	};
	for (int step = -half; step <= half; ++step) {
		const qint64 laneX = baseX + step;
		const double offX = static_cast<double>(laneX) * spacing;
		addLine(makeVec(offX, minY, 0.0), makeVec(offX, maxY, 0.0), laneX == 0 ? 2 : (std::abs(laneX) % 8 == 0 ? 1 : 0));
		const qint64 laneY = baseY + step;
		const double offY = static_cast<double>(laneY) * spacing;
		addLine(makeVec(minX, offY, 0.0), makeVec(maxX, offY, 0.0), laneY == 0 ? 2 : (std::abs(laneY) % 8 == 0 ? 1 : 0));
	}
	if (!minorLines.isEmpty()) {
		painter.setPen(QPen(palette.grid, 1.0));
		painter.drawLines(minorLines.constData(), int(minorLines.size()));
	}
	if (!majorLines.isEmpty()) {
		painter.setPen(QPen(palette.gridMajor, 1.0));
		painter.drawLines(majorLines.constData(), int(majorLines.size()));
	}
	if (!axisLines.isEmpty()) {
		painter.setPen(QPen(palette.gridAxis, 1.5));
		painter.drawLines(axisLines.constData(), int(axisLines.size()));
	}
}

void ModelViewport::paintAxes(QPainter& painter, const Palette& palette) const
{
	const double length = std::max(m_radius, 8.0) * 1.15;
	const struct {
		ModelVec3 direction;
		QColor color;
		const char* label;
	} axes[] = {
		{makeVec(length, 0.0, 0.0), palette.axisX, "X"},
		{makeVec(0.0, length, 0.0), palette.axisY, "Y"},
		{makeVec(0.0, 0.0, length), palette.axisZ, "Z"},
	};
	const QRectF clipBounds = QRectF(rect()).adjusted(-4.0, -4.0, 4.0, 4.0);
	const QRectF labelBounds = QRectF(rect()).adjusted(-32.0, -32.0, 32.0, 32.0);
	QFont labelFont = painter.font();
	labelFont.setBold(true);
	for (const auto& axis : axes) {
		QPointF origin;
		QPointF tip;
		if (!projectSegment(makeVec(0.0, 0.0, 0.0), axis.direction, &origin, &tip)) {
			continue;
		}
		const QPointF rawTip = tip;
		if (clipLineToRect(&origin, &tip, clipBounds)) {
			painter.setPen(QPen(axis.color, 1.8));
			painter.drawLine(origin, tip);
		}
		if (labelBounds.contains(rawTip)) {
			painter.setPen(QPen(axis.color, 1.8));
			painter.setFont(labelFont);
			// The axis letter is the non-colour cue: Z always points up the screen
			// for a Z-up model, and the labels say which is which regardless.
			painter.drawText(rawTip + QPointF(4.0, -4.0), QString::fromLatin1(axis.label));
		}
	}
}

void ModelViewport::paintAxisLabels(QPainter& painter, const Palette& palette) const
{
	const double length = std::max(m_radius, 8.0) * 1.15;
	const struct {
		ModelVec3 direction;
		QColor color;
		const char* label;
	} axes[] = {
		{makeVec(length, 0.0, 0.0), palette.axisX, "X"},
		{makeVec(0.0, length, 0.0), palette.axisY, "Y"},
		{makeVec(0.0, 0.0, length), palette.axisZ, "Z"},
	};
	const QRectF labelBounds = QRectF(rect()).adjusted(-32.0, -32.0, 32.0, 32.0);
	const bool checkOcclusion = m_renderMode != ModelViewportRenderMode::Wireframe && !m_raster.image.isNull();
	const int imgW = m_raster.image.width();
	const int imgH = m_raster.image.height();
	const bool hasIds = checkOcclusion && m_raster.sourceCount() == qsizetype(imgW) * imgH;
	const double ratio = m_raster.pixelRatio > 0.0 ? m_raster.pixelRatio : 1.0;
	const QRgb bgRgb = palette.background.rgba();
	const auto isOccluded = [&](const QPointF& pt) -> bool {
		if (!checkOcclusion || imgW <= 0 || imgH <= 0) {
			return false;
		}
		const int px = static_cast<int>(std::floor(pt.x() * ratio));
		const int py = static_cast<int>(std::floor(pt.y() * ratio));
		if (px < 0 || py < 0 || px >= imgW || py >= imgH) {
			return false;
		}
		if (hasIds) {
			return m_raster.sourceAt(qsizetype(py) * imgW + px) >= 0;
		}
		const QRgb sample = m_raster.image.pixel(px, py);
		return std::abs(qRed(sample) - qRed(bgRgb)) > 36 || std::abs(qGreen(sample) - qGreen(bgRgb)) > 36
			|| std::abs(qBlue(sample) - qBlue(bgRgb)) > 36;
	};
	QFont labelFont = painter.font();
	labelFont.setBold(true);
	for (const auto& axis : axes) {
		QPointF origin;
		QPointF tip;
		if (!projectSegment(makeVec(0.0, 0.0, 0.0), axis.direction, &origin, &tip)) {
			continue;
		}
		if (labelBounds.contains(tip) && !isOccluded(tip + QPointF(4.0, -4.0))) {
			painter.setPen(QPen(axis.color, 1.8));
			painter.setFont(labelFont);
			painter.drawText(tip + QPointF(4.0, -4.0), QString::fromLatin1(axis.label));
		}
	}
}

void ModelViewport::renderVertexOverlay(RasterWork &work)
{
	if (!work.success || work.cancelled.load() || work.editSurface < 0 || work.editSurface >= work.mesh.surfaces.size())
	{
		return;
	}
	const auto &surface = std::as_const(work.mesh).surfaces[work.editSurface];
	if (surface.frames.isEmpty())
	{
		return;
	}
	if (!work.vertices)
	{
		auto vertices = std::make_shared<ModelVertexProjection>();
		vertices->surface = work.editSurface;
		vertices->logicalSize = work.logicalSize;
		const int count = surface.frames[std::min(work.frame, int(surface.frames.size()) - 1)].positions.size();
		vertices->positions.resize(count);
		vertices->visible.resize(count);
		const QRectF bounds = QRectF(QPointF{}, work.logicalSize).adjusted(-3, -3, 3, 3);
		const double ratio = double(work.result.image.width()) / std::max(1, work.logicalSize.width());
		// Use the visible marker's footprint: an acute silhouette can contain no
		// covered pixel within one logical pixel of its exact projected corner.
		const int radius = std::clamp(int(std::ceil(3 * ratio)), 1, 12);
		const auto visible = [&](int vertex, QPointF point)
		{
			if (!std::isfinite(point.x()) || !std::isfinite(point.y()) || !bounds.contains(point))
			{
				return false;
			}
			if (work.wireframe)
			{
				return true;
			}
			if (work.result.sourceCount() != qint64(work.size.width()) * work.size.height())
			{
				return false;
			}
			const int px = int(std::floor(point.x() * ratio)), py = int(std::floor(point.y() * ratio));
			// A silhouette may lie just beyond half-open pixel coverage. Only an
			// incident face may provide nearby coverage; unrelated faces cannot.
			for (int y = std::max(0, py - radius); y <= std::min(work.size.height() - 1, py + radius); ++y)
			{
				for (int x = std::max(0, px - radius); x <= std::min(work.size.width() - 1, px + radius); ++x)
				{
					const int source = work.result.sourceAt(qsizetype(y) * work.size.width() + x);
					if (source < 0 || source >= work.meshTriangles.size())
					{
						continue;
					}
					const auto &face = std::as_const(work.meshTriangles)[source];
					if (face.surface == work.editSurface && (face.a == vertex || face.b == vertex || face.c == vertex))
					{
						return true;
					}
				}
			}
			return false;
		};
		for (int vertex = 0; vertex < count; ++vertex)
		{
			if (work.cancelled.load())
			{
				return;
			}
			const auto position = work.vertexPosition(work.editSurface, vertex);
			QPointF point;
			if (work.perspective)
			{
				double x, y, z;
				work.toView(position, &x, &y, &z);
				const double nan = std::numeric_limits<double>::quiet_NaN();
				point = z < kNearPlane ? QPointF(nan, nan) : work.fromView(x, y, z);
			}
			else
			{
				point = work.projectPoint(position, nullptr);
			}
			vertices->positions[vertex] = point;
			vertices->visible.setBit(vertex, visible(vertex, point));
		}
		if (!indexModelVertices(vertices.get(), &work.cancelled))
		{
			work.success = false;
			return;
		}
		work.vertices = std::move(vertices);
	}
	if (work.vertexPicking)
	{
		work.success = renderModelVertexOverlay(*work.vertices, work.size, work.pixelRatio, work.editVertices, work.xrayVertices,
												work.editMoveActive, work.vertexAccent, &work.vertexOverlay, &work.cancelled);
	}
}

void ModelViewport::startRasterWorkIfNeeded(const Palette* paletteOverride)
{
	if (!m_hasMesh || m_meshTriangles.isEmpty() || width() <= 0 || height() <= 0)
	{
		return;
	}
	if (m_renderGeneration != renderBackendGeneration())
	{
		// The 3D renderer changed or restarted; draw again on the new one.
		m_renderGeneration = renderBackendGeneration();
		invalidateRaster();
	}
	if (!m_rasterDirty || m_rasterRunning)
	{
		return;
	}
	if (m_rasterDispatchTimer && m_rasterDispatchTimer->isActive())
	{
		m_rasterDispatchTimer->stop();
	}
	ensureProjection();
	const Palette palette = paletteOverride ? *paletteOverride : currentPalette();
	// High-DPI frames stay sharp up to the bounded read-back budget; rounding
	// upward matches Qt's fractional-DPR backing store so presentation is 1:1.
	double ratio = devicePixelRatioF();
	const double pixels = double(width()) * height() * ratio * ratio;
	if (pixels > viewportImageMaxPixels)
	{
		ratio *= std::sqrt(viewportImageMaxPixels / pixels);
	}
	const QSize target(std::max(1, int(std::ceil(width() * ratio))), std::max(1, int(std::ceil(height() * ratio))));
	auto work = std::make_shared<RasterWork>();
	work->revision = m_rasterRevision;
	work->baseRevision = m_baseRasterRevision;
	work->contentRevision = m_rasterContentRevision;
	work->size = target;
	work->pixelRatio = ratio;
	work->logicalSize = size();
	work->reuseBase = m_presentedRaster && m_presentedRaster->baseRevision == m_baseRasterRevision;
	if (!work->reuseBase)
	{
		work->tags = projectTagOverlays();
		work->collision = projectCollisionOverlays();
	}
	work->showJoints = m_showJoints;
	work->xrayJoints = m_xrayJoints;
	work->editJoint = m_editJoint;
	work->jointDescendants = m_jointDescendants;
	work->projectionRevision = m_projectionRevision;
	work->renderOwner = m_renderOwner;
	work->mesh = m_mesh;
	work->meshTriangles = m_meshTriangles;
	work->camera = m_camera;
	work->center = m_center;
	work->eye = m_eye;
	work->moveOffset = m_moveOffset;
	work->perspective = m_perspective;
	work->backfaceCulling = m_backfaceCulling;
	work->textured = m_renderMode == ModelViewportRenderMode::Textured && hasSkin();
	work->wireframe = m_renderMode == ModelViewportRenderMode::Wireframe;
	work->highContrast = m_highContrast;
	work->lightTheme = currentStudioTheme().light;
	work->showEdges = m_showEdges;
	work->polygonEdges = m_polygonEdges;
	work->faceShading = m_faceShading;
	work->fogStart = m_fogStart;
	work->fogEnd = m_fogEnd;
	work->fogStrength = m_fog ? m_fogStrength : 0.0;
	work->farClip = m_farClip;
	work->faceGrid = m_faceGrid;
	work->faceGridTriangles = m_faceGridTriangles;
	// The object manipulator's translation previews through the same offset.
	work->moving = (m_dragStarted && m_dragAction == DragAction::Move)
		|| (m_objectGizmo->active() && (m_moveOffset.x != 0.0f || m_moveOffset.y != 0.0f || m_moveOffset.z != 0.0f));
	work->resizingSelection = isResizingSelection();
	work->resizeFrom = m_selectionResizeBox; work->resizeTo = m_selectionResizePreview;
	work->resizeOrigins = m_selectionResizeOrigins;
	work->editMoveActive = m_editMoveActive || m_mirroredJointPreview;
	work->editTagEmpty = m_editTag.isEmpty();
	work->frame = m_frame;
	work->blendFrame = m_blendFrame;
	work->frameBlend = m_frameBlend;
	work->editSurface = m_editSurface;
	work->editTransform = previewEditTransform();
	work->editPieces = m_editPieces;
	work->editVertices = m_editVertices; work->editSurfaces = m_editSurfaces;
	work->vertexPicking = m_vertexPicking && !(m_playing && (m_interpolateAnimation || m_nativeMdl));
	work->xrayVertices = m_xrayVertices;
	work->vertexAccent = this->palette().color(QPalette::Highlight);
	work->highlighted = m_highlighted;
	work->highlightCount = m_highlightCount;
	work->surfaceStrokeTriangles = m_surfaceStrokeTriangles;
	work->edgeSelectionSurface = m_edgeSelectionSurface;
	work->selectedEdges = m_selectedEdges;
	work->includeIds = !isNavigatingContinuously() || work->vertexPicking || work->showJoints || m_pendingPick.valid || bool(m_materialStrokeRaster);
	work->showGrid = m_showGrid && !m_brushDrawTool;
	work->showAxes = m_showAxes;
	if (work->showGrid)
	{
		const double spacing = resolvedGroundGridSpacing(m_gridSpacing, m_perspective ? m_camera.scale : m_scale, m_radius);
		if (spacing > 0.0)
		{
			const double extent = std::max(m_radius * 2.0, spacing * 4.0);
			int lines = static_cast<int>(std::floor(extent / spacing)) * 2 + 1;
			if (lines > kMaxGridLines)
			{
				lines = kMaxGridLines;
			}
			work->gridSpacing = spacing;
			work->gridHalf = std::max((lines - 1) / 2, 1);
			if (m_gridSpacing > 0.0 && m_perspective)
			{
				work->gridBaseX = static_cast<qint64>(std::llround(m_camera.position.x / (8.0 * spacing))) * 8;
				work->gridBaseY = static_cast<qint64>(std::llround(m_camera.position.y / (8.0 * spacing))) * 8;
			}
		}
	}
	if (work->showAxes)
	{
		work->axisLength = std::max(m_radius, 8.0) * 1.15;
	}
	work->opaqueBackground = true;
	// The hover is painted over the presented frame (paintHoverOverlay), so
	// pointing at another triangle never renders the view again.
	work->hover = -1;
	work->palette = palette;
	work->skin = m_nativeMdl && m_mdlSkinVisible && m_mdlSample.skinMember >= 0 && m_mdlSample.skinMember < m_mdlPlaybackSkins.size()
		? m_mdlPlaybackSkins.at(m_mdlSample.skinMember)
		: m_skin;
	work->skinHasAlpha = !m_nativeMdl && m_skinHasAlpha;
	if (!m_nativeMdl)
	{
		work->surfaceSkins = m_surfaceSkins;
		work->surfaceSkinAlpha = m_surfaceSkinAlpha;
	}
	// The Game preview replaces every surface's image, MDL skins included.
	if (!m_gameSkins.isEmpty())
	{
		work->surfaceSkins = m_gameSkins;
		work->surfaceSkinAlpha = m_gameSkinAlpha;
		work->surfaceGlows = m_gameGlows;
		work->nearestSkins = m_gameNearest;
	}
	// Uploads made for an earlier frame of the same pose and selection are
	// reused: a camera move only re-runs the GPU.
	work->geometryKey = currentGeometryKey(work->textured, work->moving);
	work->texCoordPreviewActive = !m_texCoordBackup.isEmpty();
	if (m_gpuGeometry && m_gpuGeometry->key.matches(work->geometryKey))
	{
		work->geometry = m_gpuGeometry;
	}
	else if (m_gpuGeometry && !m_texCoordTouched.isEmpty() && m_texCoordTouchedMesh == m_meshRevision
		&& m_gpuGeometry->key.matchesButTexCoords(work->geometryKey))
	{
		// Since that upload only setTexCoordPreview() changed anything, and
		// only on these triangles.
		work->texCoordBase = m_gpuGeometry;
		work->texCoordTriangles = m_texCoordTouched;
	}
	work->flagsKey = currentFlagsKey();
	if (m_gpuFlags && m_gpuFlags->key.matches(work->flagsKey))
	{
		work->flags = m_gpuFlags;
	}
	if (work->wireframe && !work->moving && work->geometry && m_gpuWireGeometry && m_gpuWireGeometry->source == work->geometry.get())
	{
		work->wireGeometry = m_gpuWireGeometry;
		if (m_gpuWireFlags && m_gpuWireFlags->wire == work->wireGeometry.get() && m_gpuWireFlags->key.matches(work->flagsKey))
		{
			work->wireFlags = m_gpuWireFlags;
		}
	}
	if (work->reuseBase)
	{
		work->result = m_raster;
		work->visibleTriangles = m_visibleTriangles;
		work->culledTriangles = m_culledTriangles;
		work->tags = m_rasterTags;
		work->collision = m_rasterCollision;
		work->joints = m_rasterJoints;
		work->jointError = m_jointPreviewError;
		work->deviceSummary = m_renderDeviceSummary;
		if (!work->geometry)
		{
			work->geometry = m_presentedRaster->geometry;
		}
		if (!work->flags)
		{
			work->flags = m_presentedRaster->flags;
		}
		if (m_rasterVertices && m_rasterVertices->surface == m_editSurface)
		{
			work->vertices = m_rasterVertices;
		}
	}
	else if (m_rasterVertices && m_rasterVertices->surface == m_editSurface && m_presentedRaster
		&& m_presentedRaster->vertices == m_rasterVertices)
	{
		// A redraw of the same camera and pose, such as a playback tick that
		// kept the frame or a new selection, draws the same triangle ids, so
		// the edit surface's projected vertices and their occlusion still hold.
		const RasterWork& shown = *m_presentedRaster;
		const bool sameIds = shown.projectionRevision == work->projectionRevision && shown.size == work->size
			&& shown.logicalSize == work->logicalSize && shown.perspective == work->perspective
			&& shown.backfaceCulling == work->backfaceCulling && shown.wireframe == work->wireframe
			&& shown.farClip == work->farClip && shown.geometryKey.matches(work->geometryKey)
			&& (!work->textured || (shown.skin.cacheKey() == work->skin.cacheKey() && sameImageKeys(shown.surfaceSkins, work->surfaceSkins)));
		if (sameIds)
		{
			work->vertices = m_rasterVertices;
		}
	}
	m_rasterWork = work;
	m_rasterRunning = true;
	m_rasterPool.start(
		[this, work]()
		{
			try
			{
				if (!work->reuseBase)
				{
					prepareJointPreview(*work);
					renderGpu(*work);
					renderJointOverlays(*work);
				}
				else
				{
					work->success = true;
				}
				renderVertexOverlay(*work);
			}
			catch (const std::bad_alloc &)
			{
				work->success = false;
				work->error = QCoreApplication::translate("SlopStudioRendering", "There was not enough memory to render this view.");
				work->result.clear();
				work->vertexOverlay = {};
				work->vertices.reset();
			}
			QMetaObject::invokeMethod(
				this,
				[this, work]()
				{
					m_rasterRunning = false;
					m_rasterWork.reset();
					if (work->contentRevision == m_rasterContentRevision && !work->cancelled.load())
					{
						// Shared, not moved: picking reads the presented work's ids.
						m_raster = work->result;
						m_vertexOverlay = std::move(work->vertexOverlay);
						m_rasterVertices = work->success ? work->vertices : nullptr;
						m_visibleTriangles = work->visibleTriangles;
						m_culledTriangles = work->culledTriangles;
						m_presentedRaster = work->success ? work : nullptr;
						m_rasterTags = std::move(work->tags);
						m_rasterCollision = std::move(work->collision);
						m_rasterJoints = std::move(work->joints);
						if (work->revision == m_rasterRevision)
						{
							m_jointPreviewError = work->jointError;
							if (!m_jointPreviewError.isEmpty() && m_editMoveActive)
							{
								m_editTransformValid = false;
								Q_EMIT jointPreviewRejected(m_jointPreviewError);
							}
						}
						m_rasterLogicalSize = work->logicalSize;
						m_rasterFailed = !work->success;
						m_rasterError = work->success ? QString() : work->error;
						if (!work->deviceSummary.isEmpty())
						{
							m_renderDeviceSummary = work->deviceSummary;
						}
						if (work->geometry)
						{
							m_gpuGeometry = work->geometry;
						}
						if (work->flags)
						{
							m_gpuFlags = work->flags;
						}
						if (work->wireGeometry)
						{
							m_gpuWireGeometry = work->wireGeometry;
						}
						if (work->wireFlags)
						{
							m_gpuWireFlags = work->wireFlags;
						}
						if (!work->success)
						{
							m_raster.clear();
						}
						// Camera/style updates coalesce behind this completed image. This
						// keeps motion visible even when requests outpace the renderer.
						m_rasterDirty = work->revision != m_rasterRevision;
					}
					if (!m_rasterDirty || !isNavigatingContinuously())
					{
						setAccessibleDescription(accessibleSummary());
					}
					// If newer camera input arrived while this frame rendered,
					// kick off the next GPU frame right away without waiting
					// for a paintEvent round-trip.
					if (m_rasterDirty && isVisible())
					{
						startRasterWorkIfNeeded();
					}
					else if (work->success && !work->includeIds && !m_rasterDirty)
					{
						scheduleIdsSettle();
					}
					update();
					runPendingPick();
					Q_EMIT renderCompleted();
				},
				Qt::QueuedConnection);
		});
	if (!isNavigatingContinuously())
	{
		setAccessibleDescription(accessibleSummary());
	}
}

void ModelViewport::paintTriangles(QPainter &painter, const Palette &palette)
{
	startRasterWorkIfNeeded(&palette);
	if (!m_raster.image.isNull())
	{
		const double devDpr = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;
		const bool exactDpr = qFuzzyCompare(m_raster.image.devicePixelRatio() + 1.0, devDpr + 1.0);
		const bool sameLogical = m_rasterLogicalSize == size();
		const bool fastBlit = exactDpr && sameLogical;
		const bool opaqueDirect = fastBlit && m_raster.opaqueBackground;
		const bool prevAA = painter.testRenderHint(QPainter::Antialiasing);
		painter.setRenderHint(QPainter::Antialiasing, false);
		if (fastBlit)
		{
			painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
			if (opaqueDirect)
			{
				painter.setCompositionMode(QPainter::CompositionMode_Source);
			}
			painter.drawImage(QPoint(0, 0), m_raster.image);
			if (opaqueDirect)
			{
				painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
			}
		}
		else
		{
			// Only enable smooth resampling when upscaling (e.g. during live resize);
			// downscaling high-DPI frames to 1x captures uses fast nearest/box path.
			const bool upscaling = m_raster.image.width() < int(std::round(width() * devDpr))
				|| m_raster.image.height() < int(std::round(height() * devDpr));
			painter.setRenderHint(QPainter::SmoothPixmapTransform, upscaling);
			painter.drawImage(QRectF(rect()), m_raster.image);
		}
		painter.setRenderHint(QPainter::Antialiasing, prevAA);
		paintHoverOverlay(painter, palette);
	}
	// A stale scene keeps its last frame and says nothing here: its owner
	// reports the rebuild, and the strip would flash on every edit.
	if (frameInFlight() || m_rasterFailed)
	{
		const QString message = m_rasterFailed ? renderFailureText() : tr("Rendering model…");
		const int textWidth = std::max(1, width() - 24);
		const auto textBounds = painter.fontMetrics().boundingRect(QRect(0, 0, textWidth, height()), Qt::TextWordWrap, message);
		const int statusHeight = std::min(height(), textBounds.height() + 12);
		const QRectF area(12, std::max(0, height() - statusHeight - 10), textWidth, statusHeight);
		painter.fillRect(area, palette.background);
		painter.setPen(palette.text);
		painter.drawText(area, Qt::AlignCenter | Qt::TextWordWrap, message);
	}
}

void ModelViewport::paintHoverOverlay(QPainter& painter, const Palette& palette)
{
	// Wireframe frames outline the hover from the current camera instead
	// (paintOverlay); a surface transfer preview numbers its triangles its own way.
	const int triangle = m_hover.valid ? m_hover.triangle : -1;
	const auto& frame = m_presentedRaster;
	if (triangle < 0 || m_renderMode == ModelViewportRenderMode::Wireframe || m_materialStrokeRaster || !frame || !frame->success
		|| frame->wireframe || !frame->geometry || frame->result.image.isNull() || frame->result.image.cacheKey() != m_raster.image.cacheKey()) {
		return;
	}
	const ModelRenderFrame& shown = frame->result;
	const QSize pixels = shown.image.size();
	const GpuGeometry& geometry = *frame->geometry;
	if (triangle >= frame->meshTriangles.size() || triangle >= geometry.valid.size() || !geometry.valid.testBit(triangle)
		|| geometry.vertices.size() < (qsizetype(triangle) + 1) * 3 * 44 || shown.sourceCount() != qsizetype(pixels.width()) * pixels.height()) {
		return;
	}
	const QRgb colour = palette.hover.rgba();
	if (m_hoverOverlayTriangle != triangle || m_hoverOverlayColour != colour || m_hoverOverlayFrame.lock() != frame) {
		m_hoverOverlay = {};
		m_hoverOverlayPixels = {};
		m_hoverOverlayTriangle = triangle;
		m_hoverOverlayColour = colour;
		m_hoverOverlayFrame = frame;
		// The triangle as that frame projected it, in its physical pixels, cut
		// at the perspective camera's near plane.
		const double ratio = shown.pixelRatio;
		const std::array<ModelVec3, 3> corners {geometry.corner(triangle, 0), geometry.corner(triangle, 1), geometry.corner(triangle, 2)};
		QPolygonF outline;
		for (int corner = 0; corner < 3; ++corner) {
			if (!frame->perspective) {
				outline << frame->projectPoint(corners[size_t(corner)], nullptr) * ratio;
				continue;
			}
			double x[2], y[2], z[2];
			frame->toView(corners[size_t(corner)], &x[0], &y[0], &z[0]);
			frame->toView(corners[size_t((corner + 1) % 3)], &x[1], &y[1], &z[1]);
			const bool here = z[0] >= kNearPlane, there = z[1] >= kNearPlane;
			if (here) { outline << frame->fromView(x[0], y[0], z[0]) * ratio; }
			if (here != there) {
				const double t = (kNearPlane - z[0]) / (z[1] - z[0]);
				outline << frame->fromView(x[0] + t * (x[1] - x[0]), y[0] + t * (y[1] - y[0]), kNearPlane) * ratio;
			}
		}
		// The renderer outlined the hover 1.8 logical pixels inside its edges:
		// a stroke twice that wide, kept only where the frame drew this triangle.
		const double band = 1.8 * ratio;
		const QRect area = outline.size() < 3 ? QRect()
			: outline.boundingRect().adjusted(-band - 1, -band - 1, band + 1, band + 1).toAlignedRect() & QRect(QPoint(), pixels);
		if (!area.isEmpty()) {
			QImage overlay(area.size(), QImage::Format_ARGB32_Premultiplied);
			overlay.fill(Qt::transparent);
			{
				QPainter stroke(&overlay);
				stroke.setRenderHint(QPainter::Antialiasing, true);
				stroke.translate(-area.topLeft());
				stroke.setPen(QPen(palette.hover, 2.0 * band));
				stroke.setBrush(Qt::NoBrush);
				stroke.drawPolygon(outline);
			}
			bool any = false;
			for (int row = 0; row < area.height(); ++row) {
				const int* ids = shown.sourceData() + qsizetype(area.top() + row) * pixels.width() + area.left();
				auto* out = reinterpret_cast<QRgb*>(overlay.scanLine(row));
				for (int column = 0; column < area.width(); ++column) {
					if (ids[column] != triangle) {
						out[column] = 0;
					} else if (out[column] != 0) {
						any = true;
					}
				}
			}
			if (any) {
				m_hoverOverlay = std::move(overlay);
				m_hoverOverlayPixels = area;
			}
		}
	}
	if (m_hoverOverlay.isNull()) {
		return;
	}
	// Placed to match paintTriangles(): 1:1 device-pixel ratio on the fast blit
	// path, or stretched over the widget when the raster size differs.
	const double devDpr = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;
	const bool fastBlit = qFuzzyCompare(shown.image.devicePixelRatio() + 1.0, devDpr + 1.0) && m_rasterLogicalSize == size();
	const double sx = fastBlit && shown.pixelRatio > 0.0 ? (1.0 / shown.pixelRatio) : (double(width()) / pixels.width());
	const double sy = fastBlit && shown.pixelRatio > 0.0 ? (1.0 / shown.pixelRatio) : (double(height()) / pixels.height());
	const QRect& area = m_hoverOverlayPixels;
	const bool prevAA = painter.testRenderHint(QPainter::Antialiasing);
	if (fastBlit) {
		painter.setRenderHint(QPainter::Antialiasing, false);
		painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
	}
	painter.drawImage(QRectF(area.x() * sx, area.y() * sy, area.width() * sx, area.height() * sy), m_hoverOverlay);
	painter.setRenderHint(QPainter::Antialiasing, prevAA);
}

QString ModelViewport::renderFailureText() const
{
	return m_rasterError.isEmpty() ? tr("The 3D renderer could not draw this view.")
		: tr("The 3D renderer could not draw this view: %1 Choose another renderer in Settings, under Appearance and Language.").arg(m_rasterError);
}

ModelViewport::GeometryKey ModelViewport::currentGeometryKey(bool textured, bool moving) const
{
	GeometryKey key;
	key.mesh = m_meshRevision;
	key.texCoords = m_texCoordRevision;
	key.frame = m_frame;
	key.blendFrame = m_blendFrame;
	key.frameBlend = m_frameBlend;
	key.textured = textured;
	key.highContrast = m_highContrast;
	key.lightTheme = currentStudioTheme().light;
	key.polygonEdges = m_polygonEdges;
	key.faceGrid = m_faceGridRevision;
	key.editMoveActive = m_editMoveActive || m_mirroredJointPreview;
	if (key.editMoveActive)
	{
		key.editTagEmpty = m_editTag.isEmpty();
		key.editJoint = m_editJoint;
		key.jointDescendants = m_jointDescendants;
		key.editSurface = m_editSurface;
		key.editTransform = previewEditTransform();
		key.editPieces = m_editPieces;
		key.editSurfaces = m_editSurfaces;
		key.editVertices = m_editVertices;
	}
	key.moving = moving;
	if (moving)
	{
		key.moveOffset = m_moveOffset;
	}
	key.resizing = isResizingSelection();
	if (key.resizing)
	{
		key.resizeFrom = m_selectionResizeBox;
		key.resizeTo = m_selectionResizePreview;
		key.resizeOrigins = m_selectionResizeOrigins;
	}
	if (moving || key.resizing)
	{
		key.highlightedRevision = m_highlightedRevision;
	}
	return key;
}

ModelViewport::FlagsKey ModelViewport::currentFlagsKey() const
{
	FlagsKey key;
	key.mesh = m_meshRevision;
	key.revision = m_flagsRevision;
	return key;
}

void ModelViewport::setShowOrientationGizmo(bool show)
{
	if (m_showOrientationGizmo == show) {
		return;
	}
	m_showOrientationGizmo = show;
	m_gizmoHoverAxis = -1;
	update();
}

void ModelViewport::setExternalToolHudTag(const QString& tag)
{
	if (m_externalToolHudTag == tag) {
		return;
	}
	m_externalToolHudTag = tag;
	update();
}

QRectF ModelViewport::orientationGizmoRect() const
{
	if (!m_showOrientationGizmo || width() < 140 || height() < 120) {
		return {};
	}
	const double scale = std::clamp(currentStudioTheme().textScalePercent, 50, 200) / 100.0;
	const double size = std::clamp(68.0 * scale, 56.0, 96.0);
	const double margin = 10.0;
	const bool rtl = layoutDirection() == Qt::RightToLeft;
	QRectF box(rtl ? margin : (width() - margin - size), margin, size, size);
	if (m_hasMesh) {
		const auto hud = hudLayout();
		for (const QRectF& obstacle : {hud.leading.bounds, hud.trailing.bounds}) {
			if (!obstacle.isEmpty() && box.intersects(obstacle.adjusted(-6.0, -6.0, 6.0, 6.0))) {
				box.moveTop(obstacle.bottom() + 6.0);
			}
		}
	}
	if (box.bottom() > height() - margin) {
		return {};
	}
	return box;
}

int ModelViewport::orientationGizmoHit(const QPointF& point, bool* positiveOut) const
{
	const QRectF bounds = orientationGizmoRect();
	if (bounds.isEmpty() || !bounds.adjusted(-6.0, -6.0, 6.0, 6.0).contains(point)) {
		return -1;
	}
	const Camera cam = buildCamera();
	const QPointF centre = bounds.center();
	const double arm = bounds.width() * 0.34;
	const double bubbleR = std::max(9.0, bounds.width() * 0.14);
	const ModelVec3 worldAxes[3] = {
		makeVec(1.0, 0.0, 0.0),
		makeVec(0.0, 1.0, 0.0),
		makeVec(0.0, 0.0, 1.0),
	};
	int bestAxis = -1;
	bool bestPos = true;
	double bestDepth = -1e9;
	for (int axis = 0; axis < 3; ++axis) {
		const double sx = dotVec(worldAxes[axis], cam.right);
		const double sy = -dotVec(worldAxes[axis], cam.up);
		const double sz = dotVec(worldAxes[axis], cam.eye);
		for (const bool positive : {true, false}) {
			const double s = positive ? 1.0 : -1.0;
			const QPointF at = centre + QPointF(sx * arm * s, sy * arm * s);
			const double depth = sz * s;
			if (QLineF(at, point).length() <= bubbleR + 2.0 && depth > bestDepth) {
				bestDepth = depth;
				bestAxis = axis;
				bestPos = positive;
			}
		}
	}
	if (bestAxis >= 0 && positiveOut) {
		*positiveOut = bestPos;
	}
	return bestAxis;
}

void ModelViewport::snapCameraToAxis(int axis, bool positive)
{
	// In Z-up coordinates: +X puts eye at +X looking along -X (yaw=180),
	// +Y puts eye at +Y looking along -Y (yaw=-90), and +Z (Top) aligns +X right
	// and +Y up (perspective yaw=90, pitch=-89; orthographic yaw=-90, pitch=89).
	double targetYaw = 0.0;
	double targetPitch = 0.0;
	if (axis == 0) {
		targetYaw = positive ? 180.0 : 0.0;
		targetPitch = 0.0;
	} else if (axis == 1) {
		targetYaw = positive ? -90.0 : 90.0;
		targetPitch = 0.0;
	} else {
		targetYaw = 90.0;
		targetPitch = positive ? -89.0 : 89.0;
	}
	if (m_perspective) {
		const ModelVec3 focus = makeVec(
			m_eye.x + viewDirection().x * m_focusDistance,
			m_eye.y + viewDirection().y * m_focusDistance,
			m_eye.z + viewDirection().z * m_focusDistance);
		const double yawRad = targetYaw * (kPi / 180.0);
		const double pitchRad = targetPitch * (kPi / 180.0);
		const ModelVec3 dir = makeVec(
			std::cos(pitchRad) * std::cos(yawRad),
			std::cos(pitchRad) * std::sin(yawRad),
			std::sin(pitchRad));
		const ModelVec3 newEye = makeVec(
			focus.x - dir.x * m_focusDistance,
			focus.y - dir.y * m_focusDistance,
			focus.z - dir.z * m_focusDistance);
		setCameraView(newEye, targetYaw, targetPitch);
	} else {
		// Orbit angles define camera eye direction: +X puts eye at +X (yaw=0),
		// +Y at +Y (yaw=90), +Z above with +X right and +Y up (yaw=-90, pitch=89).
		const double orbitYaw = axis == 0 ? (positive ? 0.0 : 180.0) : axis == 1 ? (positive ? 90.0 : -90.0) : -90.0;
		const double orbitPitch = axis == 2 ? (positive ? 89.0 : -89.0) : 0.0;
		setOrbit(orbitYaw, orbitPitch);
	}
}

void ModelViewport::paintOrientationGizmo(QPainter& painter, const Palette& palette) const
{
	const QRectF bounds = orientationGizmoRect();
	if (bounds.isEmpty()) {
		return;
	}
	const Camera cam = buildCamera();
	const QPointF centre = bounds.center();
	const double arm = bounds.width() * 0.34;
	const double r = std::max(8.5, bounds.width() * 0.135);
	const ModelVec3 worldAxes[3] = {
		makeVec(1.0, 0.0, 0.0),
		makeVec(0.0, 1.0, 0.0),
		makeVec(0.0, 0.0, 1.0),
	};
	const QColor colors[3] = {palette.axisX, palette.axisY, palette.axisZ};
	struct Bubble {
		int axis;
		bool positive;
		QPointF at;
		double depth;
	};
	QVector<Bubble> bubbles;
	bubbles.reserve(6);
	for (int axis = 0; axis < 3; ++axis) {
		const double sx = dotVec(worldAxes[axis], cam.right);
		const double sy = -dotVec(worldAxes[axis], cam.up);
		const double sz = dotVec(worldAxes[axis], cam.eye);
		for (const bool positive : {true, false}) {
			const double s = positive ? 1.0 : -1.0;
			bubbles.append({axis, positive, centre + QPointF(sx * arm * s, sy * arm * s), sz * s});
		}
	}
	// Back-to-front draw order (higher dot(v, cam.eye) is closer to viewer).
	std::sort(bubbles.begin(), bubbles.end(), [](const Bubble& a, const Bubble& b) {
		return a.depth < b.depth;
	});

	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);

	// Subtle circular translucent backdrop (solid ring in high contrast).
	const StudioThemeTokens& theme = currentStudioTheme();
	const bool highContrast = m_highContrast || theme.highContrast;
	QColor backdrop = theme.colors.panel;
	backdrop.setAlpha(highContrast ? 225 : 105);
	painter.setPen(highContrast ? QPen(theme.colors.border, 1.5) : QPen(QColor(255, 255, 255, 22), 1.0));
	painter.setBrush(backdrop);
	painter.drawEllipse(bounds);

	QFont posFont = viewportHudFont(this->font());
	posFont.setBold(true);
	if (posFont.pointSizeF() > 0.0) {
		posFont.setPointSizeF(std::max(7.0, std::min(posFont.pointSizeF(), r * 0.95)));
	} else if (posFont.pixelSize() > 0) {
		posFont.setPixelSize(std::max(9, std::min(posFont.pixelSize(), int(std::round(r * 1.15)))));
	}
	QFont negFont = posFont;
	if (negFont.pointSizeF() > 0.0) {
		negFont.setPointSizeF(std::max(6.0, posFont.pointSizeF() * 0.78));
	} else if (negFont.pixelSize() > 0) {
		negFont.setPixelSize(std::max(8, int(std::round(posFont.pixelSize() * 0.78))));
	}
	const auto contrastText = [](const QColor& fill) -> QColor {
		const double luma = 0.2126 * fill.redF() + 0.7152 * fill.greenF() + 0.0722 * fill.blueF();
		return luma < 0.48 ? QColor(Qt::white) : QColor(Qt::black);
	};

	for (const Bubble& b : bubbles) {
		const bool hovered = (m_gizmoHoverAxis == b.axis && m_gizmoHoverPositive == b.positive);
		QColor color = colors[b.axis];
		if (b.positive) {
			const QColor fill = hovered ? color.lighter(115) : color;
			painter.setPen(QPen(color, hovered ? 2.6 : 1.8));
			painter.drawLine(centre, b.at);
			painter.setPen(hovered ? QPen(theme.colors.text, 1.5) : Qt::NoPen);
			painter.setBrush(fill);
			const double br = hovered ? (r + 1.0) : r;
			painter.drawEllipse(b.at, br, br);
			painter.setFont(posFont);
			painter.setPen(contrastText(fill));
			painter.drawText(QRectF(b.at.x() - br, b.at.y() - br, br * 2.0, br * 2.0), Qt::AlignCenter, QStringLiteral("XYZ").mid(b.axis, 1));
		} else {
			color.setAlpha(hovered ? 235 : 185);
			const QColor fill = color.darker(155);
			painter.setPen(QPen(hovered ? theme.colors.text : color, hovered ? 1.8 : 1.2));
			painter.setBrush(fill);
			const double br = hovered ? (r * 0.92) : (r * 0.80);
			painter.drawEllipse(b.at, br, br);
			painter.setFont(negFont);
			painter.setPen(contrastText(fill));
			painter.drawText(QRectF(b.at.x() - br, b.at.y() - br, br * 2.0, br * 2.0), Qt::AlignCenter,
				QString(QChar(0x2212)) + QStringLiteral("XYZ").mid(b.axis, 1));
		}
	}
	painter.restore();
}

void ModelViewport::paintOverlay(QPainter& painter, const Palette& palette) const
{
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.resetTransform();
	if (!isRendering() && m_renderMode == ModelViewportRenderMode::Wireframe && m_hover.valid) {
		const QPolygonF outline = triangleOutline(m_hover.triangle);
		if (outline.size() >= 3) {
			painter.setBrush(Qt::NoBrush);
			painter.setPen(QPen(palette.hover, 1.8));
			painter.drawPolygon(outline);
		}
	}
	paintOrientationGizmo(painter, palette);

	if (hasFocus()) {
		// Axis-aligned focus perimeter: disabling AA avoids rasterising hundreds
		// of antialiased dash sub-paths across the full viewport border.
		painter.setRenderHint(QPainter::Antialiasing, false);
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(palette.focus, 2.0, Qt::SolidLine));
		painter.drawRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5));
		painter.setPen(QPen(palette.background, 1.0, Qt::DashLine));
		painter.drawRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5));
	}
}

ModelViewport::Palette ModelViewport::currentPalette() const
{
	Palette palette;
	const auto& current = currentStudioTheme();
	if (m_highContrast && current.light) {
		const auto theme = current.highContrast
			? current
			: studioThemeTokens(StudioTheme::HighContrastLight, current.density, current.textScalePercent);
		const auto& c = theme.colors;
		const auto blend = [&](double amount) {
			return QColor::fromRgbF(c.input.redF() + (c.text.redF() - c.input.redF()) * amount,
				c.input.greenF() + (c.text.greenF() - c.input.greenF()) * amount,
				c.input.blueF() + (c.text.blueF() - c.input.blueF()) * amount);
		};
		palette.background = c.input;
		palette.grid = blend(0.28);
		palette.gridMajor = blend(0.48);
		palette.gridAxis = c.textMuted;
		palette.axisX = c.danger;
		palette.axisY = c.success;
		palette.axisZ = c.info;
		palette.wire = c.text;
		palette.edge = c.input;
		palette.hover = c.selection;
		palette.text = c.text;
		palette.subtleText = c.textMuted;
		palette.focus = c.focus;
		palette.highlight = c.accent;
	} else if (m_highContrast) {
		const auto theme = current.highContrast
			? current
			: studioThemeTokens(StudioTheme::HighContrastDark, current.density, current.textScalePercent);
		const auto& c = theme.colors;
		palette.background = c.input;
		palette.grid = QColor(72, 72, 72);
		palette.gridMajor = QColor(140, 140, 140);
		palette.gridAxis = c.textMuted;
		palette.axisX = c.danger;
		palette.axisY = c.success;
		palette.axisZ = c.info;
		palette.wire = c.text;
		palette.edge = c.input;
		palette.hover = QColor(255, 255, 0);
		palette.text = c.text;
		palette.subtleText = c.textMuted;
		palette.focus = c.focus;
		palette.highlight = QColor(255, 0, 255);
	} else if (current.light) {
		const auto& c = current.colors;
		palette.background = c.input;
		palette.grid = c.border;
		palette.gridMajor = c.textFaint;
		palette.gridAxis = c.textMuted;
		palette.axisX = QColor(196, 48, 48);
		palette.axisY = QColor(36, 138, 62);
		palette.axisZ = QColor(42, 92, 198);
		palette.wire = c.text;
		palette.edge = QColor(24, 26, 32, 120);
		palette.hover = c.selection;
		palette.text = c.text;
		palette.subtleText = c.textMuted;
		palette.focus = c.focus;
		palette.highlight = c.accent;
	} else {
		palette.background = QColor(20, 22, 27);
		palette.grid = QColor(40, 44, 52);
		palette.gridMajor = QColor(58, 64, 76);
		palette.gridAxis = QColor(96, 108, 128);
		palette.axisX = QColor(226, 104, 104);
		palette.axisY = QColor(126, 206, 132);
		palette.axisZ = QColor(122, 158, 240);
		palette.wire = QColor(214, 222, 234);
		palette.edge = QColor(24, 26, 32, 150);
		palette.hover = QColor(255, 210, 90);
		palette.text = QColor(232, 236, 244);
		palette.subtleText = QColor(160, 168, 182);
		palette.focus = QColor(120, 180, 250);
		palette.highlight = QColor(255, 170, 60);
	}
	return palette;
}

void ModelViewport::paintEvent(QPaintEvent*)
{
	const Palette palette = currentPalette();

	QPainter painter(this);
	const double devDpr = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;
	const bool hasGpuBackdrop = m_hasMesh && !m_meshTriangles.isEmpty() && !m_raster.image.isNull() && m_raster.hasGpuBackdrop;
	const bool willOpaqueBlit = hasGpuBackdrop && m_raster.opaqueBackground && m_rasterLogicalSize == size()
		&& qFuzzyCompare(m_raster.image.devicePixelRatio() + 1.0, devDpr + 1.0);
	if (!willOpaqueBlit) {
		painter.fillRect(rect(), palette.background);
	}
	painter.setRenderHint(QPainter::Antialiasing, true);

	if (!m_hasMesh) {
		if (m_brushDrawTool) { paintBrushDraw(painter); paintHud(painter,palette); }
		else if (m_assembleTool) { paintBrushAssemble(painter); paintHud(painter,palette); }
		else { paintEmptyState(painter, palette); }
		paintDropPreview(painter, palette);
		if (m_overlayPainter) { m_overlayPainter(painter); }
		paintOverlay(painter, palette);
		return;
	}

	// Rebuilding here is a no-op unless the frame, camera, widget size or device
	// pixel ratio actually changed; it reuses its storage, and it never calls
	// update().
	ensureProjection();

	if (!hasGpuBackdrop) {
		if (m_showGrid && !m_brushDrawTool) {
			paintGround(painter, palette);
		}
		if (m_showAxes) {
			paintAxes(painter, palette);
		}
	}
	if (m_meshTriangles.isEmpty()) {
		if (!m_brushDrawTool && !m_assembleTool) { paintNoGeometryState(painter, palette); }
	} else {
		paintTriangles(painter, palette);
		if (hasGpuBackdrop && m_showAxes) {
			paintAxisLabels(painter, palette);
		}
		if (m_animationOverlayPainter) {
			painter.save();
			m_animationOverlayPainter(painter);
			painter.restore();
		}
		paintCollisionOverlays(painter);
		paintEditOverlays(painter);
		// Beneath the resize box, whose handles are controls.
		paintLinkedGroups(painter, palette);
		paintGuideLines(painter, palette);
		paintSelectionResize(painter);
		paintComponents(painter);
		paintObjectGizmo(painter);
		paintPlaneDrag(painter);
		paintClip(painter);
	}
	paintBrushDraw(painter);
	paintBrushAssemble(painter);
	paintDropPreview(painter, palette);
	paintMoveReadout(painter, palette);
	if (!m_meshTriangles.isEmpty() || m_brushDrawTool || m_assembleTool) { paintHud(painter, palette); }
	if (m_overlayPainter) {
		painter.save();
		m_overlayPainter(painter);
		painter.restore();
	}
	paintOverlay(painter, palette);
}

void ModelViewport::setLevelCameraMode(bool enabled)
{
	if (m_levelCameraMode == enabled) {
		return;
	}
	m_levelCameraMode = enabled;
	setAcceptDrops(enabled);
	if (!enabled) {
		clearPaletteDropPreview();
	}
	update();
}

ViewportHudLayout ModelViewport::hudLayout() const
{
	return hudLayoutFor(this);
}

void ModelViewport::paintHud(QPainter& painter, const Palette& palette) const
{
	QStringList left;
	QStringList right;
	hudParts(&left, &right);
	const QColor textColor = m_highContrast ? palette.text : palette.subtleText;
	const QColor bgColor = palette.background;
	const double devDpr = painter.device() ? painter.device()->devicePixelRatioF() : 1.0;
	const QFont currentFont = font();
	const Qt::LayoutDirection dir = layoutDirection();
	const bool cacheHit = m_hudCacheRect == rect() && m_hudCacheLeft == left && m_hudCacheRight == right
		&& m_hudCacheFont == currentFont && m_hudCacheDir == dir && m_hudCacheHighContrast == m_highContrast
		&& m_hudCacheText == textColor.rgba() && m_hudCacheBg == bgColor.rgba()
		&& qFuzzyCompare(m_hudCacheDpr + 1.0, devDpr + 1.0);
	if (!cacheHit) {
		m_hudCacheLayout = layoutViewportHud(rect(), QFontMetricsF(viewportHudFont(currentFont), painter.device()), left, right, dir);
		m_hudCacheLeft = left;
		m_hudCacheRight = right;
		m_hudCacheRect = rect();
		m_hudCacheFont = currentFont;
		m_hudCacheDir = dir;
		m_hudCacheDpr = devDpr;
		m_hudCacheHighContrast = m_highContrast;
		m_hudCacheText = textColor.rgba();
		m_hudCacheBg = bgColor.rgba();
		const auto renderPill = [&](const ViewportHudTag& tag, bool isTrailing, QPoint* posOut) -> QImage {
			if (tag.lines.isEmpty() || tag.bounds.isEmpty()) {
				*posOut = {};
				return {};
			}
			const QRect box = tag.bounds.adjusted(-2.0, -2.0, 2.0, 2.0).toAlignedRect().intersected(rect());
			if (box.isEmpty()) {
				*posOut = {};
				return {};
			}
			const QSize phys(std::max(1, int(std::ceil(box.width() * devDpr))), std::max(1, int(std::ceil(box.height() * devDpr))));
			QImage pill(phys, QImage::Format_ARGB32_Premultiplied);
			pill.setDevicePixelRatio(devDpr);
			pill.fill(Qt::transparent);
			QPainter p(&pill);
			p.setRenderHint(QPainter::Antialiasing, true);
			ViewportHudLayout local;
			ViewportHudTag shifted = tag;
			shifted.bounds.translate(-box.topLeft());
			if (isTrailing) {
				local.trailing = shifted;
			} else {
				local.leading = shifted;
			}
			paintViewportHud(p, QRectF(QPointF(0.0, 0.0), QSizeF(box.size())), currentFont, local, dir, textColor, bgColor, m_highContrast);
			*posOut = box.topLeft();
			return pill;
		};
		m_hudLeadingPill = renderPill(m_hudCacheLayout.leading, false, &m_hudLeadingPos);
		m_hudTrailingPill = renderPill(m_hudCacheLayout.trailing, true, &m_hudTrailingPos);
	}
	const bool prevAA = painter.testRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::Antialiasing, false);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
	if (!m_hudLeadingPill.isNull()) {
		painter.drawImage(m_hudLeadingPos, m_hudLeadingPill);
	}
	if (!m_hudTrailingPill.isNull()) {
		painter.drawImage(m_hudTrailingPos, m_hudTrailingPill);
	}
	painter.setRenderHint(QPainter::Antialiasing, prevAA);
}

void ModelViewport::hudParts(QStringList* leftOut, QStringList* rightOut) const
{
	const QString separator = QStringLiteral("  %1  ").arg(QChar(0x00b7));
	// Keep each translated count or mixed-script filename together when the
	// shared HUD lays its fields out in a right-to-left paragraph.
	const auto isolated = [](const QString& value) { return QChar(0x2068) + value + QChar(0x2069); };
	QStringList left;
	if (!m_viewLabel.isEmpty()) { left << m_viewLabel; }
	if (m_perspective) { left << tr("Camera, %1%2 view").arg(localeNumber(m_fov, 0, 'f'), QString(QChar(0x00b0))); }
	left << effectiveRenderModeName();
	// The far clip's distance, as NetRadiant Custom shows its cubic scale.
	if (m_farClip > 0.0) { left << isolated(tr("Far clip %1 units").arg(localeNumber(m_farClip, 0, 'f'))); }
	if (m_dragStarted && m_dragAction == DragAction::Move) { left << moveDragSummary(); }
	if (isResizingSelection()) { left << selectionResizeSummary(false); }
	else if (m_selectionShearMode) { left << tr("Shear"); }
	if (m_buildMode) { left << tr("Build"); }
	if (!m_externalToolHudTag.isEmpty()) { left << m_externalToolHudTag; }
	if (m_brushDrawTool) { left << brushDrawSummary(false); }
	if (m_assembleTool) { left << brushAssembleSummary(false); }
	if (m_componentMode) { left << (isMovingComponents() ? componentSummary() : tr("%n component(s) picked",nullptr,m_componentPicks.size())); }
	if (objectGizmoShown()) { left << (m_objectGizmo->active() ? m_objectGizmo->summary() : m_objectGizmo->toolName()); }
	if (!m_groupContextLabel.isEmpty()) { left << tr("Editing group: %1").arg(m_groupContextLabel); }
	if (m_texturedSurfaceCount > 0) { left << tr("%n textured face(s)",nullptr,m_texturedSurfaceCount); }
	if (m_componentMode && m_componentHandlesLimited) { left << tr("Handle limit reached; select fewer objects."); }
	if (m_clipMode) { left << clipSummary(); }
	if (m_surfaceTool != ModelViewportSurfaceTool::None) {
		left << (m_surfaceTool == ModelViewportSurfaceTool::Paint ? tr("Paint materials") : tr("Sample material"));
	}
	if (m_perspective && m_looking) { left << (m_lookHoldActive
		? tr("Mouse look (holding %1)").arg(m_controls.lookHoldKey) : tr("Mouse look (Esc to stop)")); }
	if (m_pointerDriving) { left << tr("Position steering (release or Esc to stop)"); }
	QStringList rightTop;
	if (!m_meshSourceFileName.isEmpty()) {
		rightTop << isolated(m_meshSourceFileName);
	}
	if (!m_levelCameraMode) {
		rightTop << isolated(tr("frame %1 / %2").arg(m_frame + 1).arg(std::max(1, m_frameTotal)));
	}
	QStringList right;
	if (!rightTop.isEmpty()) {
		right << rightTop.join(separator);
	}
	right << QStringList {isolated(tr("%n surface(s)", nullptr, m_mesh.surfaceCount)), isolated(tr("%n vert(ex)(ices)", nullptr, m_mesh.vertexCount)),
		isolated(tr("%n triangle(s)", nullptr, m_mesh.triangleCount))}.join(separator);
	*leftOut = std::move(left);
	*rightOut = std::move(right);
}

ViewportHudLayout ModelViewport::hudLayoutFor(const QPaintDevice* device) const
{
	QStringList left;
	QStringList right;
	hudParts(&left, &right);
	return layoutViewportHud(rect(), QFontMetricsF(viewportHudFont(font()), device), left, right, layoutDirection());
}

void ModelViewport::mousePressEvent(QMouseEvent* event)
{
	rememberCommandPointer(event->position());
	// A new press speaks for itself; a click still waiting for its frame is dropped.
	m_pendingPick = {};
	if (m_showOrientationGizmo && event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier && !m_looking) {
		bool positive = true;
		const int axis = orientationGizmoHit(event->position(), &positive);
		if (axis >= 0) {
			setFocus(Qt::MouseFocusReason);
			snapCameraToAxis(axis, positive);
			event->accept();
			return;
		}
	}
	if (m_skinPaintHandler && !m_skinPainting && event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier && !m_looking) {
		setFocus(Qt::MouseFocusReason);
		m_skinPainting = m_skinPaintHandler(ModelViewportStrokePhase::Begin, event->position());
		if (m_skinPainting) { event->accept(); return; }
	}
	if (!m_clipMode && !m_assembleTool && m_materialGesturesEnabled && cameraMaterialGesture(m_controls, event->button(), event->modifiers()) != CameraMaterialGesture::None) {
		// Consume a reserved chord even while busy; it must not fall through to
		// navigation or cancel another pending edit. Multi-button chords do nothing.
		m_materialGestureButtons.setFlag(event->button());
		if (event->buttons() == event->button()) {
			setFocus(Qt::MouseFocusReason);
			beginMaterialStroke(event->position(), event->button(), event->modifiers());
		}
		event->accept(); return;
	}
	m_materialGestureButtons.setFlag(event->button(), false);
	if (isMovingComponents() || m_componentNativeArmed) { finishComponentMove(false); event->accept(); return; }
	if (m_objectGizmo->active()) { m_objectGizmo->finish(false); event->accept(); return; }
	if (m_planeDrag->active()) { planeDragMousePress(event); return; }
	if (m_componentBanding) { m_componentBanding = false; update(); event->accept(); return; }
	if (m_pointerDriving) { endPointerDrive(); event->accept(); return; }
	if (isDrawingBrush()) { finishBrushDraw(false); event->accept(); return; }
	if (isAssemblingBrush()) { finishBrushAssemble(false); event->accept(); return; }
	if (isResizingSelection()) { finishSelectionResize(false); event->accept(); return; }
	setFocus(Qt::MouseFocusReason);
	if (m_looking && m_controls.lookPanUsesButtons) { event->accept(); return; }
	const Qt::MouseButton button = event->button();
	if (m_clipGrabbed >= 0) { finishClipPoint(false); event->accept(); return; }
	if (m_clipMode && button == Qt::LeftButton && !m_looking && event->modifiers() == Qt::NoModifier) {
		beginClipPoint(event->position()); event->accept(); return;
	}
	if (m_assembleTool && button == Qt::LeftButton && !m_looking && (event->modifiers() == Qt::NoModifier || event->modifiers() == Qt::ShiftModifier)) {
		beginBrushAssemble(event->position(),event->modifiers()); event->accept(); return;
	}
	if (m_componentMode && button == Qt::LeftButton && !m_looking) {
		const auto modifiers = event->modifiers();
		if (beginVertexInsertion(event->position(),modifiers)) { event->accept(); return; }
		if (armComponentMove(event->position(),modifiers)) { event->accept(); return; }
		const auto operation = levelComponentPickOperation(modifiers,m_controls.toggleModifiers,Qt::NoModifier,false,m_controls.componentBandToggles);
		if (operation) {
			const bool replace = *operation == LevelComponentPick::Replace;
			if (replace && beginComponentTransform(event->position())) { event->accept(); return; }
			if (replace && beginComponentMove(event->position())) { event->accept(); return; }
			if (pickComponentAt(event->position(),*operation)) {
				if (replace) { beginComponentMove(event->position()); }
				event->accept(); return;
			}
			m_componentBanding = true;
			m_componentBandOperation = *levelComponentPickOperation(modifiers,m_controls.toggleModifiers,Qt::NoModifier,true,m_controls.componentBandToggles);
			m_componentPress = m_componentBandEnd = event->position(); event->accept(); return;
		}
	}
	if (m_brushDrawTool && button == Qt::LeftButton && !m_looking
		&& (event->modifiers() & ~(m_brushSquareModifiers | m_brushCubeModifiers)) == Qt::NoModifier) {
		if (beginBrushDraw(event->position(),event->modifiers())) { m_pressButton = button; setCursor(Qt::CrossCursor); }
		event->accept(); return;
	}
	// The object manipulator's handles outrank the resize box and the drag.
	if (button == Qt::LeftButton && (event->modifiers() & ~Qt::KeypadModifier) == Qt::NoModifier && !m_looking && beginObjectTransform(event->position())) {
		event->accept(); return;
	}
	// NetRadiant Custom's plane and extrude drags, and the Build tool's.
	if (planeDragMousePress(event)) { return; }
	// TrenchBroom's Shear Tool also takes a face with Alt held: up and down.
	const bool shearAlt = m_selectionShearMode && (event->modifiers() & ~Qt::KeypadModifier) == Qt::AltModifier;
	if (button == Qt::LeftButton && (event->modifiers() == Qt::NoModifier || shearAlt) && beginSelectionResize(event->position(), event->modifiers())) {
		m_pressButton = button; setCursor(Qt::SizeAllCursor); event->accept(); return;
	}
	if (m_surfaceStrokeActive) { finishSurfaceStroke(false); }
	if (m_surfaceTool != ModelViewportSurfaceTool::None && button == Qt::LeftButton && event->modifiers() == Qt::NoModifier && !m_looking) {
		m_pressButton = Qt::NoButton;
		if (m_surfaceTool == ModelViewportSurfaceTool::Paint) { beginSurfaceStroke(event->position()); }
		else { sampleSurfaceAt(event->position()); }
		m_surfaceToolPressed = true;
		event->accept(); return;
	}
	if (button == Qt::LeftButton && event->modifiers() == Qt::NoModifier
		&& !(m_playing && (m_interpolateAnimation || m_nativeMdl)) && beginEditTransform(event->position())) {
		m_pressButton = button; setCursor(Qt::SizeAllCursor); event->accept(); return;
	}
	if (button != Qt::LeftButton && button != Qt::RightButton && button != Qt::MiddleButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	if (m_dragStarted && m_dragAction == DragAction::Move) {
		// Another button cancels an in-progress selection move cleanly.
		m_pressButton = Qt::NoButton;
		cancelMove();
		event->accept();
		return;
	}
	if (m_pressButton != Qt::NoButton) {
		// Keep the active navigation drag owned by its starting button.
		event->accept();
		return;
	}
	const Qt::KeyboardModifiers keys = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
	if (m_looking) {
		// In free look (without button-driven pan), a click on the look toggle
		// button exits free look cleanly on release without starting a pan drag,
		// and other clicks do not start invisible drags or pop up a menu.
		if (m_perspective && button == m_controls.lookButton && m_controls.lookClickToggles && keys == m_controls.lookModifiers) {
			m_pressButton = button;
			m_pressModifiers = event->modifiers();
			m_pressPoint = event->position();
			m_dragAnchor = event->position();
			m_dragStarted = false;
			m_dragAction = DragAction::None;
			m_flewWhilePressed = false;
		}
		event->accept();
		return;
	}
	// What the press becomes is settled when it moves or lets go: a drag
	// orbits, looks, pans, or zooms as the controls say; a click picks, opens
	// the menu, or turns mouse look on or off.
	m_pressButton = button;
	m_pressModifiers = event->modifiers();
	m_pressPoint = event->position();
	m_dragAnchor = event->position();
	m_zoomAnchor = event->position();
	m_dragStarted = false;
	m_flewWhilePressed = false;
	m_dragAction = dragActionFor(button, event->modifiers());
	if (m_dragAction == DragAction::Drive) {
		m_dragStarted = beginPointerDrive(event->position());
		if (!m_dragStarted) { m_pressButton = Qt::NoButton; m_dragAction = DragAction::None; }
		event->accept(); return;
	}
	// Hold-to-fly starts on the press, even before the drag threshold, and
	// only for the exact look gesture (Alt+right may instead orbit).
	rebuildKeyMotions();
	// A left drag that starts on the selection moves it, as TrenchBroom's
	// and Radiant's cameras do; Alt moves it up and down, and Ctrl duplicates
	// it at the dragged offset (without taking a plain Ctrl+click toggle away).
	if (m_dragAction == DragAction::None && !m_looking && !m_clipMode && !m_componentMode && m_perspective && m_controls.dragMovesSelection
		&& button == Qt::LeftButton && (keys & ~(Qt::AltModifier | Qt::ControlModifier)) == Qt::NoModifier) {
		ensureProjection();
		// hitTest() answers only from a frame of this scene and camera, which
		// is all a grab needs: a frame due for a highlight or a material tick
		// shows the same triangles.
		const ModelViewportHit hit = hitTest(event->position());
		if (hit.valid && hit.triangle >= 0 && hit.triangle < m_highlighted.size() && m_highlighted.at(hit.triangle)) {
			m_dragAction = DragAction::Move;
			m_moveVertical = keys.testFlag(Qt::AltModifier);
			m_moveDuplicate = keys.testFlag(Qt::ControlModifier);
			m_moveCursor = event->position();
			m_moveBase = makeVec(0.0, 0.0, 0.0);
			m_moveStart = orbitPivotAt(event->position());
			m_moveOffset = makeVec(0.0, 0.0, 0.0);
		}
	}
	event->accept();
}

void ModelViewport::mouseMoveEvent(QMouseEvent* event)
{
	const QPointF position = event->position();
	rememberCommandPointer(position);
	if (m_showOrientationGizmo && event->buttons() == Qt::NoButton && m_pressButton == Qt::NoButton && !m_looking) {
		bool positive = true;
		const int axis = orientationGizmoHit(position, &positive);
		if (axis != m_gizmoHoverAxis || (axis >= 0 && positive != m_gizmoHoverPositive)) {
			m_gizmoHoverAxis = axis;
			m_gizmoHoverPositive = positive;
			if (axis >= 0) {
				setCursor(Qt::PointingHandCursor);
			} else if (cursor().shape() == Qt::PointingHandCursor) {
				restoreIdleCursor();
			}
			update();
		}
		if (axis >= 0) {
			if (m_hover.valid) {
				m_hover = ModelViewportHit();
				Q_EMIT hoverChanged(hoverSummary());
				update();
			}
			event->accept();
			return;
		}
	}
	if (m_skinPainting) {
		// A release the view never saw, such as one over a popup, leaves the
		// button up: the stroke ends as Escape ends it rather than painting on hover.
		if (!event->buttons().testFlag(Qt::LeftButton)) { cancelSkinPaintStroke(); }
		else if (m_skinPaintHandler) { m_skinPaintHandler(ModelViewportStrokePhase::Extend, position); }
		event->accept(); return;
	}
	if (m_vertexInsertion->active()) {
		if (!m_vertexInsertion->releasePending() && event->buttons() != Qt::LeftButton) { m_vertexInsertion->finish(false); }
		else if (!m_vertexInsertion->releasePending()) { m_vertexInsertion->updateDrag(position,event->modifiers()); }
		event->accept(); return;
	}
	if (event->buttons() == Qt::NoButton && hoverVertexInsertion(position,event->modifiers())) {
		if (m_hover.valid) { m_hover = ModelViewportHit(); update(); }
		event->accept(); return;
	}
	if (m_componentGizmo->active()) {
		if (!m_componentGizmo->releasePending() && event->buttons() != Qt::LeftButton) { m_componentGizmo->finish(false); }
		else if (!m_componentGizmo->releasePending()) { m_componentGizmo->updateDrag(position); }
		event->accept(); return;
	}
	if (planeDragMouseMove(event)) { return; }
	if (m_objectGizmo->active()) {
		if (!m_objectGizmo->releasePending() && !event->buttons().testFlag(Qt::LeftButton)) { m_objectGizmo->finish(false); }
		else if (!m_objectGizmo->releasePending()) { m_objectGizmo->updateDrag(position,event->modifiers()); }
		event->accept(); return;
	}
	if (event->buttons() == Qt::NoButton && m_pressButton == Qt::NoButton && objectGizmoShown() && !isRendering()
		&& m_objectGizmo->hitTest(position,componentGizmoFrame(m_objectGizmo->pivot()),font()) >= 0
		// Where a box handle and the Scale manipulator overlap, the box
		// handle takes the press, so it speaks for the spot too.
		&& !(m_objectGizmo->tool() == LevelComponentTool::Scale && selectionResizeHandleAt(position) >= 0)) {
		if (m_hover.valid) { m_hover = ModelViewportHit(); update(); }
		Q_EMIT hoverChanged(m_objectGizmo->summary()); event->accept(); return;
	}
	if (isAssemblingBrush()) {
		if (event->buttons() != Qt::LeftButton) { finishBrushAssemble(false); } else { updateBrushAssemble(position); }
		event->accept(); return;
	}
	if (m_assembleTool && event->buttons() == Qt::NoButton) { updateBrushAssembleHover(position,event->modifiers()); }
	if (m_clipGrabbed >= 0) {
		if (event->buttons() != Qt::LeftButton) { finishClipPoint(false); } else { moveClipPoint(position,event->modifiers()); }
		event->accept(); return;
	}
	if (m_componentMoving || m_componentNativeArmed) {
		if (!m_componentReleasePending && event->buttons() != Qt::LeftButton) { finishComponentMove(false); }
		else { updateComponentMove(position,event->modifiers()); }
		event->accept(); return;
	}
	if (m_componentBanding) {
		if (event->buttons() != Qt::LeftButton) { m_componentBanding = false; }
		else { m_componentBandEnd = position; }
		update(); event->accept(); return;
	}
	if (materialStrokeActive()) {
		if (event->buttons() == m_materialStrokeButton) { extendMaterialStroke(position, event->modifiers()); }
		else { finishMaterialStroke(false); }
		event->accept(); return;
	}
	if (m_materialStrokeRaster) { event->accept(); return; }
	if (m_pointerDriving) {
		const auto buttons = event->buttons() & ~m_materialGestureButtons;
		if (buttons != m_controls.driveButton || event->modifiers() != m_controls.driveModifiers) { endPointerDrive(); }
		else { updatePointerDrive(position); }
		event->accept(); return;
	}
	if (isDrawingBrush()) {
		if (!event->buttons().testFlag(Qt::LeftButton)) { finishBrushDraw(false); }
		else { updateBrushDraw(position,event->modifiers()); }
		event->accept(); return;
	}
	if (isResizingSelection()) {
		if (!event->buttons().testFlag(Qt::LeftButton)) { finishSelectionResize(false); }
		else { updateSelectionResize(position,event->modifiers()); }
		event->accept(); return;
	}
	if (m_surfaceToolPressed || m_surfaceStrokeActive) {
		if (!event->buttons().testFlag(Qt::LeftButton)) { finishSurfaceStroke(false); }
		else { extendSurfaceStroke(position); }
		event->accept(); return;
	}
	if (m_editMoveActive) {
		if (!event->buttons().testFlag(Qt::LeftButton)) { finishEditTransform(false); }
		else { updateEditTransform(position); }
		event->accept(); return;
	}
	if (m_pressButton != Qt::NoButton) {
		if (!event->buttons().testFlag(m_pressButton)) {
			// A release was missed (e.g. over a popup): end cleanly so hover never drags.
			const bool wasMove = m_dragStarted && m_dragAction == DragAction::Move;
			if (!m_looking) {
				m_mouseGrab.end(false);
			}
			m_pressButton = Qt::NoButton;
			m_flewWhilePressed = false;
			if (wasMove) {
				cancelMove();
			} else {
				m_dragStarted = false;
				m_dragAction = DragAction::None;
				m_orbiting = false;
				m_panning = false;
				restoreIdleCursor();
			}
			rebuildKeyMotions();
			event->accept();
			return;
		}
		if (!m_dragStarted) {
			const QPointF travel = position - m_pressPoint;
			if (m_dragAction == DragAction::None || std::hypot(travel.x(), travel.y()) < kDragThreshold) {
				event->accept();
				return;
			}
			m_dragStarted = true;
			m_orbiting = m_dragAction == DragAction::Orbit;
			m_panning = m_dragAction == DragAction::Pan;
			if (m_perspective && m_dragAction == DragAction::Orbit) {
				m_pivot = orbitPivotAt(m_pressPoint);
			}
			if (!m_looking) {
				if (m_dragAction == DragAction::Look) {
					setCursor(Qt::BlankCursor);
					m_mouseGrab.beginPointerLock(position, false);
				} else if (m_dragAction == DragAction::Orbit || m_dragAction == DragAction::Pan || m_dragAction == DragAction::Zoom) {
					setCursor(m_dragAction == DragAction::Pan ? Qt::ClosedHandCursor
						: (m_dragAction == DragAction::Zoom ? Qt::SizeVerCursor : Qt::SizeAllCursor));
					m_mouseGrab.beginContinuousDrag(position);
				} else if (m_dragAction == DragAction::Move) {
					setCursor(m_moveDuplicate ? Qt::DragCopyCursor : Qt::SizeAllCursor);
				}
			}
			if (m_dragAction == DragAction::Move) {
				m_moveCursor = position;
				updateMoveModifiers(event->modifiers());
				updateMove(position);
				event->accept();
				return;
			}
			// Apply the travel accrued before the drag threshold so no initial motion is lost.
			applyDrag(m_dragAction, position - m_dragAnchor);
			m_dragAnchor = position;
			event->accept();
			return;
		}
		if (m_dragAction == DragAction::Move) {
			m_moveCursor = position;
			updateMoveModifiers(event->modifiers());
			updateMove(position);
			event->accept();
			return;
		}
		const QPointF delta = m_mouseGrab.active() ? m_mouseGrab.consumeMove(position) : (position - m_dragAnchor);
		m_dragAnchor = position;
		if (!delta.isNull()) {
			applyDrag(m_dragAction, delta);
		}
		event->accept();
		return;
	}

	if (m_looking) {
		// Mouse look: the pointer turns the camera; Ctrl strafes and Shift
		// moves along the view, as Radiant's camera does.
		const QPointF delta = m_mouseGrab.consumeMove(position);
		if (!delta.isNull()) {
			const auto motion = cameraFreeLookMotion(m_controls, event->buttons(), event->modifiers());
			if (motion == CameraFreeLookMotion::Pan) {
				panPerspective(delta);
			} else if (motion == CameraFreeLookMotion::Dolly) {
				// The pointer's own scale, not the saved key speed.
				moveCamera(-delta.y() * automaticFlySpeed() / 600.0, delta.x() * automaticFlySpeed() / 600.0, 0.0);
			} else {
				turnCamera(-delta.x() * kLookDegreesPerPixel, -delta.y() * kLookDegreesPerPixel);
			}
		}
		event->accept();
		return;
	}

	const ModelViewportHit hit = hitTest(position);
	const bool changed = hit.valid != m_hover.valid || hit.triangle != m_hover.triangle;
	m_hover = hit;
	if (changed) {
		Q_EMIT hoverChanged(hoverSummary());
		update();
	}
	event->accept();
}

void ModelViewport::mouseReleaseEvent(QMouseEvent* event)
{
	if (m_skinPainting && event->button() == Qt::LeftButton) {
		m_skinPainting = false;
		if (m_skinPaintHandler) { m_skinPaintHandler(ModelViewportStrokePhase::Finish, event->position()); }
		event->accept(); return;
	}
	if (isAssemblingBrush()) {
		if (event->button() == Qt::LeftButton) { updateBrushAssemble(event->position()); finishBrushAssemble(true); }
		else { finishBrushAssemble(false); }
		event->accept(); return;
	}
	if (m_clipGrabbed >= 0) {
		if (event->button() == Qt::LeftButton) { moveClipPoint(event->position(),event->modifiers()); finishClipPoint(true); }
		else { finishClipPoint(false); }
		event->accept(); return;
	}
	if (m_vertexInsertion->active() && event->button() == Qt::LeftButton) { m_vertexInsertion->updateDrag(event->position(),event->modifiers()); m_vertexInsertion->finish(true); event->accept(); return; }
	if (m_componentGizmo->active() && event->button() == Qt::LeftButton) { m_componentGizmo->updateDrag(event->position()); m_componentGizmo->finish(true); event->accept(); return; }
	if (m_objectGizmo->active() && event->button() == Qt::LeftButton) { m_objectGizmo->updateDrag(event->position(),event->modifiers()); m_objectGizmo->finish(true); event->accept(); return; }
	if (planeDragMouseRelease(event)) { return; }
	if ((m_componentMoving || m_componentNativeArmed) && event->button() == Qt::LeftButton) { updateComponentMove(event->position(),event->modifiers()); finishComponentMove(true); event->accept(); return; }
	if (m_componentBanding && event->button() == Qt::LeftButton) {
		m_componentBanding = false;
		if (QLineF(m_componentPress,event->position()).length() >= QApplication::startDragDistance()) {
			pickComponentBand(QRectF(m_componentPress,event->position()),m_componentBandOperation);
		} else {
			if (event->modifiers() == Qt::NoModifier) { m_componentCycle.reset(); m_componentPicks.clear(); announceComponentPicks(); }
			pickAt(event->position(),event->modifiers());
		}
		update(); event->accept(); return;
	}
	// Modifiers may have changed since the press. Consume its matching release
	// without ending a different button's camera or editing gesture.
	if (m_materialGestureButtons.testFlag(event->button())) {
		if (event->button() == m_materialStrokeButton) { extendMaterialStroke(event->position(), event->modifiers()); finishMaterialStroke(true); }
		m_materialGestureButtons.setFlag(event->button(), false);
		event->accept(); return;
	}
	if (m_pointerDriving) { endPointerDrive(); event->accept(); return; }
	if (isDrawingBrush() && event->button() == Qt::LeftButton) {
		updateBrushDraw(event->position(),event->modifiers()); finishBrushDraw(true); event->accept(); return;
	}
	if (isResizingSelection() && event->button() == Qt::LeftButton) {
		updateSelectionResize(event->position(),event->modifiers()); finishSelectionResize(true); event->accept(); return;
	}
	if ((m_surfaceToolPressed || m_surfaceStrokeActive) && event->button() == Qt::LeftButton) {
		extendSurfaceStroke(event->position()); finishSurfaceStroke(true); event->accept(); return;
	}
	if (m_editMoveActive && event->button() == Qt::LeftButton) { updateEditTransform(event->position()); finishEditTransform(true); event->accept(); return; }
	if (m_looking && m_controls.lookPanUsesButtons) { event->accept(); return; }
	if (m_pressButton == Qt::NoButton || event->button() != m_pressButton) {
		QWidget::mouseReleaseEvent(event);
		return;
	}
	const bool dragged = m_dragStarted;
	const bool flew = m_flewWhilePressed;
	const DragAction finishedAction = m_dragAction;
	const Qt::MouseButton button = m_pressButton;
	const Qt::KeyboardModifiers modifiers = m_pressModifiers;
	if (dragged && m_dragAction == DragAction::Move) {
		const ModelVec3 offset = m_moveOffset;
		const bool duplicate = m_moveDuplicate || event->modifiers().testFlag(Qt::ControlModifier);
		m_pressButton = Qt::NoButton;
		m_flewWhilePressed = false;
		cancelMove();
		if (offset.x != 0.0f || offset.y != 0.0f || offset.z != 0.0f) {
			if (duplicate) {
				Q_EMIT duplicateMoveRequested(offset.x, offset.y, offset.z);
			} else {
				Q_EMIT moveRequested(offset.x, offset.y, offset.z);
			}
		}
		event->accept();
		return;
	}
	m_pressButton = Qt::NoButton;
	m_dragStarted = false;
	m_dragAction = DragAction::None;
	m_flewWhilePressed = false;
	m_orbiting = false;
	m_panning = false;
	if (!m_looking && dragged && finishedAction != DragAction::Move) {
		m_mouseGrab.end(true);
	}
	rebuildKeyMotions();
	if (!m_looking) {
		restoreIdleCursor();
	}
	if (m_looking && m_perspective && button == m_controls.lookButton && m_controls.lookClickToggles) {
		setLooking(false);
		event->accept();
		return;
	}
	const QPointF travel = event->position() - m_pressPoint;
	if (!dragged && !flew && std::hypot(travel.x(), travel.y()) < kDragThreshold) {
		if (button == Qt::LeftButton) {
			// A press that stayed put is a click on whatever lies under it.
			pickAt(event->position(), modifiers);
		} else if (m_perspective && button == m_controls.lookButton && m_controls.lookClickToggles) {
			setLooking(!m_looking);
		} else if (button == Qt::RightButton && !m_looking) {
			Q_EMIT contextMenuRequested(event->position().toPoint());
		}
	}
	event->accept();
}

void ModelViewport::wheelEvent(QWheelEvent* event)
{
	if (isMovingComponents() || m_componentBanding || m_componentNativeArmed) { event->accept(); return; }
	if (componentCycleWheel(event->position(),event->angleDelta().y() ? event->angleDelta().y() : event->angleDelta().x(),event->modifiers())) { event->accept(); return; }
	if (isDrawingBrush()) {
		m_brushWheelRemainder += double(event->angleDelta().y() ? event->angleDelta().y() : event->angleDelta().x())/120.0;
		const int steps = int(m_brushWheelRemainder);
		if (steps) { m_brushWheelRemainder -= steps; adjustBrushDrawDepth(steps); }
		event->accept(); return;
	}
	if (isResizingSelection()) { event->accept(); return; }
	if (m_editMoveActive) { event->accept(); return; }
	// Some systems turn Shift+wheel into a sideways scroll.
	int delta = event->angleDelta().y();
	if (delta == 0) {
		delta = event->angleDelta().x();
	}
	if (delta == 0) {
		QWidget::wheelEvent(event);
		return;
	}
	double notches = static_cast<double>(delta) / 120.0;
	if (m_controls.invertWheel) {
		notches = -notches;
	}
	if (!m_perspective) {
		applyZoomFactor(std::pow(1.2, notches), event->position());
		event->accept();
		return;
	}
	const Qt::KeyboardModifiers fieldOfView = m_controls.fieldOfViewWheelModifiers;
	if (fieldOfView != Qt::NoModifier && (event->modifiers() & fieldOfView) == fieldOfView) {
		// TrenchBroom's zoom: a narrower view, the camera where it stands.
		m_fov = std::clamp(m_fov * std::pow(0.93, notches), kMinFieldOfView, kMaxFieldOfView);
		invalidateProjection();
		announceView();
		event->accept();
		return;
	}
	if (m_controls.wheel == CameraWheel::Zoom) {
		zoomPerspective(notches);
		event->accept();
		return;
	}
	dolly(notches, m_controls.wheel == CameraWheel::DollyToPointer ? event->position() : QPointF(width() * 0.5, height() * 0.5));
	event->accept();
}

void ModelViewport::keyPressEvent(QKeyEvent* event)
{
	if (m_skinPainting) {
		if (event->key() == Qt::Key_Escape) {
			cancelSkinPaintStroke();
		}
		event->accept(); return;
	}
	// Every key belongs to an object manipulator drag: Escape calls it off,
	// and Shift and Ctrl change its snapping at once.
	if (m_planeDrag->active()) {
		if (event->key() == Qt::Key_Escape) { m_planeDrag->finish(false); m_planeDragClick = false; }
		event->accept(); return;
	}
	if (m_objectGizmo->active()) {
		if (event->key() == Qt::Key_Escape) { m_objectGizmo->finish(false); }
		else if (levelComponentModifierKey(event->key())) { m_objectGizmo->updateModifiers(levelComponentModifierState(event->key(),event->modifiers(),true)); }
		event->accept(); return;
	}
	if (updateClipPointModifiers(event->key(),event->modifiers(),true)) { event->accept(); return; }
	if (updateComponentModifiers(event->key(),event->modifiers(),true)) { event->accept(); return; }
	if (m_assembleTool && !m_looking) {
		const int key = event->key();
		if (key == Qt::Key_Shift) { updateBrushAssembleHover(commandPosition(),Qt::ShiftModifier); }
		if (key == Qt::Key_Escape) {
			if (isAssemblingBrush()) { finishBrushAssemble(false); }
			else if (!m_assembleState.points.isEmpty()) { clearBrushAssemblePoints(); }
			else { setBrushAssembleTool(false); }
			event->accept(); return;
		}
		if (key == Qt::Key_Backspace || key == Qt::Key_Delete) { removeLastBrushAssemblePoint(); event->accept(); return; }
		if (key == Qt::Key_Return || key == Qt::Key_Enter) { requestBrushAssemble(); event->accept(); return; }
		if (isAssemblingBrush()) { event->accept(); return; }
	}
	if (m_clipMode && !m_looking) {
		const int key = event->key();
		if (key == Qt::Key_Escape) { if (m_clipGrabbed >= 0) { finishClipPoint(false); } else { setClipMode(false); } event->accept(); return; }
		if (key == Qt::Key_Backspace || key == Qt::Key_Delete) { removeLastClipPoint(); event->accept(); return; }
		if (key == Qt::Key_Tab || key == Qt::Key_Backtab) {
			auto state = m_clipState; state.keep = LevelMapClipKeep((int(state.keep)+(key == Qt::Key_Backtab ? 2 : 1))%3);
			setClipState(state); event->accept(); return;
		}
		if (key == Qt::Key_Return || key == Qt::Key_Enter) {
			auto state = m_clipState;
			if (event->modifiers().testFlag(Qt::ControlModifier)) { state.keep = state.keep == LevelMapClipKeep::Back ? LevelMapClipKeep::Front : LevelMapClipKeep::Back; setClipState(state); }
			else { if (event->modifiers().testFlag(Qt::ShiftModifier)) { state.keep = LevelMapClipKeep::Both; setClipState(state); } requestClip(); }
			event->accept(); return;
		}
		if (m_clipGrabbed >= 0) { event->accept(); return; }
	}
	if (m_componentMode && !m_looking && event->key() == Qt::Key_Escape) { escapeComponents(); event->accept(); return; }
	if (isMovingComponents() || m_componentBanding || m_componentNativeArmed) { event->accept(); return; }
	if (m_componentMode && !m_looking && event->matches(QKeySequence::SelectAll)) { selectAllComponents(); event->accept(); return; }
	if (m_componentMode && !m_looking && (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
		&& (event->modifiers() & ~Qt::ShiftModifier) == Qt::NoModifier) {
		cycleComponentSelection(event->key() == Qt::Key_Backtab || event->modifiers().testFlag(Qt::ShiftModifier) ? -1 : 1); event->accept(); return;
	}
	if (m_materialStrokeRaster) {
		if (event->key() == Qt::Key_Escape) { finishMaterialStroke(false); }
		event->accept(); return;
	}
	if (m_pointerDriving && event->key() == Qt::Key_Escape) { endPointerDrive(); event->accept(); return; }
	if (m_pointerDriving && cameraNavigationDrag(m_controls, m_controls.driveButton, event->modifiers()) != CameraNavigationDrag::Drive) { endPointerDrive(); }
	if (m_brushDrawTool && !m_looking && event->key() == Qt::Key_Escape) {
		if (isDrawingBrush()) { finishBrushDraw(false); } else { setBrushDrawTool(false); }
		event->accept(); return;
	}
	if (isDrawingBrush()) { updateBrushDraw(m_brushDrawPoint,event->modifiers()); event->accept(); return; }
	if (isResizingSelection()) {
		if (event->key() == Qt::Key_Escape) { finishSelectionResize(false); }
		else if (levelComponentModifierKey(event->key())) { updateSelectionResizeModifiers(levelComponentModifierState(event->key(),event->modifiers(),true)); }
		event->accept(); return;
	}
	if (event->key() == Qt::Key_Escape && m_lookHoldActive) { setLooking(false); event->accept(); return; }
	if (event->key() == Qt::Key_Escape && m_surfaceTool != ModelViewportSurfaceTool::None) {
		if (m_surfaceStrokeActive) { finishSurfaceStroke(false); }
		else { setSurfaceTool(ModelViewportSurfaceTool::None); }
		event->accept(); return;
	}
	if (m_surfaceStrokeActive) { event->accept(); return; }
	if (m_editMoveActive) {
		if (event->key() == Qt::Key_Escape) { finishEditTransform(false); }
		event->accept(); return;
	}
	if (m_dragStarted && m_dragAction == DragAction::Move && (event->key() == Qt::Key_Alt || event->key() == Qt::Key_Control)) {
		updateMoveModifiers(levelComponentModifierState(event->key(), event->modifiers(), true));
		updateMove(m_moveCursor);
		update();
		event->accept();
		return;
	}
	if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier) {
		if (m_dragStarted && m_dragAction == DragAction::Move) {
			// The selection goes back where it was; nothing was changed.
			m_pressButton = Qt::NoButton;
			cancelMove();
			event->accept();
			return;
		}
		if (m_looking) {
			setLooking(false);
			event->accept();
			return;
		}
		if (m_selectionShearMode || m_buildMode || (m_objectGizmo && m_objectGizmo->objectToolOn())) {
			Q_EMIT escapeActiveToolRequested();
			event->accept();
			return;
		}
		if (m_texturedSurfaceCount > 0) {
			Q_EMIT texturedSelectionClearRequested();
			event->accept();
			return;
		}
	}
	if (m_perspective) {
		if (navigationHoldKeyMatches(m_controls.lookHoldKey, event->key(), event->modifiers())) {
			if (!event->isAutoRepeat()) { setTemporaryLooking(true); }
			event->accept(); return;
		}
		if (claimsLookToggle(event->key(), event->modifiers())) {
			if (!event->isAutoRepeat()) { setLooking(!m_looking); }
			event->accept(); return;
		}
		if (claimsKey(event->key(), event->modifiers())) {
			const int motionKey = resolvedMotionKey(event->key(), event->modifiers());
			if (m_pressButton != Qt::NoButton) {
				m_flewWhilePressed = true;
			}
			if (cameraKeyUsesFixedStep(m_controls, event->key(), m_looking, m_pressButton, m_pressModifiers, event->modifiers())) {
				m_heldKeys.remove(motionKey);
				if (m_heldKeys.isEmpty()) { m_flyTimer->stop(); }
				stepCameraDrive(cameraKeyMotions(m_controls, false, m_pressButton, m_pressModifiers, event->modifiers()).value(motionKey));
				event->accept(); return;
			}
			if (!event->isAutoRepeat()) {
				m_heldKeys.insert(motionKey);
				if (!m_flyTimer->isActive()) {
					m_flyClock.start();
					m_flyTimer->start();
				}
			}
			event->accept();
			return;
		}
		if (!m_levelCameraMode) {
			const bool pan = (event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) != 0;
			const double panStep = 24.0;
			switch (event->key()) {
			case Qt::Key_Left:
				if (pan) { panPerspective(QPointF(panStep, 0.0)); }
				else { orbitBy(kKeyOrbitDegrees, 0.0); }
				event->accept();
				return;
			case Qt::Key_Right:
				if (pan) { panPerspective(QPointF(-panStep, 0.0)); }
				else { orbitBy(-kKeyOrbitDegrees, 0.0); }
				event->accept();
				return;
			case Qt::Key_Up:
				if (pan) { panPerspective(QPointF(0.0, panStep)); }
				else { orbitBy(0.0, kKeyOrbitDegrees); }
				event->accept();
				return;
			case Qt::Key_Down:
				if (pan) { panPerspective(QPointF(0.0, -panStep)); }
				else { orbitBy(0.0, -kKeyOrbitDegrees); }
				event->accept();
				return;
			default:
				break;
			}
		}
		switch (event->key()) {
		case Qt::Key_Escape:
			if (m_dragStarted && m_dragAction == DragAction::Move) {
				// The selection goes back where it was; nothing was changed.
				m_pressButton = Qt::NoButton;
				cancelMove();
				event->accept();
				return;
			}
			if (m_looking) {
				setLooking(false);
				event->accept();
				return;
			}
			if (m_texturedSurfaceCount > 0) { Q_EMIT texturedSelectionClearRequested(); event->accept(); return; }
			break;
		case Qt::Key_Plus:
		case Qt::Key_Equal:
			zoomIn();
			event->accept();
			return;
		case Qt::Key_Minus:
		case Qt::Key_Underscore:
			zoomOut();
			event->accept();
			return;
		case Qt::Key_Home:
			frameModel();
			event->accept();
			return;
		case Qt::Key_0:
			if (!m_levelCameraMode) {
				resetView();
				event->accept();
				return;
			}
			break;
		case Qt::Key_Space:
			if (!m_levelCameraMode) {
				togglePlayback();
				event->accept();
				return;
			}
			break;
		case Qt::Key_PageDown:
			if (!m_levelCameraMode) {
				stepFrame(1);
				event->accept();
				return;
			}
			break;
		case Qt::Key_PageUp:
			if (!m_levelCameraMode) {
				stepFrame(-1);
				event->accept();
				return;
			}
			break;
		default:
			break;
		}
		QWidget::keyPressEvent(event);
		return;
	}
	const bool pan = (event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)) != 0;
	const double panStep = 24.0;
	switch (event->key()) {
	case Qt::Key_Left:
		if (pan) {
			applyPanDelta(QPointF(panStep, 0.0));
		} else {
			applyOrbitDelta(kKeyOrbitDegrees, 0.0);
		}
		event->accept();
		return;
	case Qt::Key_Right:
		if (pan) {
			applyPanDelta(QPointF(-panStep, 0.0));
		} else {
			applyOrbitDelta(-kKeyOrbitDegrees, 0.0);
		}
		event->accept();
		return;
	case Qt::Key_Up:
		if (pan) {
			applyPanDelta(QPointF(0.0, panStep));
		} else {
			applyOrbitDelta(0.0, kKeyOrbitDegrees);
		}
		event->accept();
		return;
	case Qt::Key_Down:
		if (pan) {
			applyPanDelta(QPointF(0.0, -panStep));
		} else {
			applyOrbitDelta(0.0, -kKeyOrbitDegrees);
		}
		event->accept();
		return;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		zoomIn();
		event->accept();
		return;
	case Qt::Key_Minus:
	case Qt::Key_Underscore:
		zoomOut();
		event->accept();
		return;
	case Qt::Key_Home:
		frameModel();
		event->accept();
		return;
	case Qt::Key_0:
		if (!m_levelCameraMode) {
			resetView();
			event->accept();
			return;
		}
		break;
	case Qt::Key_Space:
		if (!m_levelCameraMode) {
			togglePlayback();
			event->accept();
			return;
		}
		break;
	case Qt::Key_PageDown:
		if (!m_levelCameraMode) {
			stepFrame(1);
			event->accept();
			return;
		}
		break;
	case Qt::Key_PageUp:
		if (!m_levelCameraMode) {
			stepFrame(-1);
			event->accept();
			return;
		}
		break;
	default:
		break;
	}
	QWidget::keyPressEvent(event);
}

void ModelViewport::resizeEvent(QResizeEvent* event)
{
	finishEditTransform(false);
	// A stroke's view no longer matches the resized one.
	if (m_skinPainting) {
		m_skinPainting = false;
		if (m_skinPaintHandler) { m_skinPaintHandler(ModelViewportStrokePhase::Cancel, commandPosition()); }
	}
	QWidget::resizeEvent(event);
	m_mouseGrab.refreshConfinement();
	// The projection is centred on the widget, so any resize invalidates it.
	invalidateProjection();
	Q_EMIT viewChanged();
}

void ModelViewport::leaveEvent(QEvent* event)
{
	m_hasCommandPointer = false;
	m_vertexInsertion->clearHover();
	if (m_gizmoHoverAxis >= 0) {
		m_gizmoHoverAxis = -1;
		update();
	}
	if (m_hover.valid) {
		m_hover = ModelViewportHit();
		update();
	}
	Q_EMIT hoverChanged(m_hasMesh ? tr("Pointer left the model viewport.") : tr("No model loaded."));
	QWidget::leaveEvent(event);
}

// ---------------------------------------------------------------------------
// Camera controls
// ---------------------------------------------------------------------------

namespace {

// `vector` turned `degrees` about the unit `axis` (Rodrigues' rotation).
ModelVec3 rotateAbout(const ModelVec3& vector, const ModelVec3& axis, double degrees)
{
	const double radians = degrees * kPi / 180.0;
	const double c = std::cos(radians);
	const double s = std::sin(radians);
	const ModelVec3 cross = crossVec(axis, vector);
	const double along = dotVec(axis, vector) * (1.0 - c);
	return makeVec(vector.x * c + cross.x * s + axis.x * along, vector.y * c + cross.y * s + axis.y * along,
		vector.z * c + cross.z * s + axis.z * along);
}

} // namespace

void ModelViewport::setCameraControls(const CameraViewControls& controls, bool preserveView)
{
	finishClipPoint(false);
	finishComponentMove(false); m_componentBanding = false;
	finishMaterialStroke(false); clearMaterialStrokePreview();
	const bool wasPerspective = m_perspective;
	// A new profile ends every old gesture, including held-button flight.
	m_mouseGrab.end(false);
	setLooking(false);
	finishSurfaceStroke(false);
	finishEditTransform(false);
	m_pressButton = Qt::NoButton;
	m_flewWhilePressed = false;
	cancelMove();
	m_orbiting = false;
	m_panning = false;
	m_controls = controls;
	if (!preserveView) {
		m_perspective = controls.perspective;
		m_fov = std::clamp(controls.fieldOfViewDegrees, kMinFieldOfView, kMaxFieldOfView);
	}
	m_heldKeys.clear();
	m_flyTimer->stop();
	rebuildKeyMotions();
	if (m_perspective && !wasPerspective && m_hasMesh && !m_perspectivePlaced) {
		// First time as a camera: stand back from the south-west, looking
		// down on the whole scene.
		m_lookYaw = 45.0;
		m_lookPitch = -30.0;
		frameModelPerspective();
		return;
	}
	invalidateProjection();
	announceView();
}

const CameraViewControls& ModelViewport::cameraControls() const
{
	return m_controls;
}

bool ModelViewport::isPerspective() const
{
	return m_perspective;
}

ModelVec3 ModelViewport::cameraPosition() const
{
	return m_eye;
}

double ModelViewport::cameraYaw() const
{
	return m_lookYaw;
}

double ModelViewport::cameraPitch() const
{
	return m_lookPitch;
}

double ModelViewport::fieldOfView() const
{
	return m_fov;
}

CameraViewState ModelViewport::navigationState() const
{
	CameraViewState state;
	state.perspective = m_perspective;
	state.position = {m_eye.x, m_eye.y, m_eye.z};
	state.yaw = m_lookYaw;
	state.pitch = m_lookPitch;
	state.fieldOfView = m_fov;
	state.focusDistance = m_focusDistance;
	state.orbitYaw = m_yaw;
	state.orbitPitch = m_pitch;
	state.orbitScale = m_scale;
	const double y = m_yaw * kPi / 180.0, p = m_pitch * kPi / 180.0;
	const std::array<double, 3> right {-std::sin(y), std::cos(y), 0};
	const std::array<double, 3> up {-std::sin(p) * std::cos(y), -std::sin(p) * std::sin(y), std::cos(p)};
	const std::array<double, 3> center {m_center.x, m_center.y, m_center.z};
	for (int i = 0; i < 3; ++i) {
		state.orbitTarget[i] = center[i] - right[i] * m_pan.x() / m_scale + up[i] * m_pan.y() / m_scale;
	}
	return state;
}

bool ModelViewport::restoreNavigationState(const CameraViewState& state)
{
	if (!validateCameraViewState(state)) { return false; }
	m_mouseGrab.end(false);
	setLooking(false);
	cancelMove();
	m_heldKeys.clear();
	m_flyTimer->stop();
	m_orbiting = m_panning = m_dragStarted = m_flewWhilePressed = false;
	m_dragAction = DragAction::None;
	m_pressButton = Qt::NoButton;
	m_perspective = state.perspective;
	m_controls.perspective = state.perspective;
	m_controls.fieldOfViewDegrees = state.fieldOfView;
	m_eye = makeVec(state.position[0], state.position[1], state.position[2]);
	m_lookYaw = state.yaw;
	m_lookPitch = state.pitch;
	m_fov = state.fieldOfView;
	m_focusDistance = state.focusDistance;
	m_perspectivePlaced = true;
	m_yaw = state.orbitYaw;
	m_pitch = state.orbitPitch;
	m_scale = state.orbitScale;
	const double y = m_yaw * kPi / 180.0, p = m_pitch * kPi / 180.0;
	const std::array<double, 3> right {-std::sin(y), std::cos(y), 0};
	const std::array<double, 3> up {-std::sin(p) * std::cos(y), -std::sin(p) * std::sin(y), std::cos(p)};
	const std::array<double, 3> center {m_center.x, m_center.y, m_center.z};
	double x = 0, z = 0;
	for (int i = 0; i < 3; ++i) {
		x += (center[i] - state.orbitTarget[i]) * right[i];
		z += (state.orbitTarget[i] - center[i]) * up[i];
	}
	m_pan = QPointF(x * m_scale, z * m_scale);
	rebuildKeyMotions();
	invalidateProjection();
	announceView();
	return true;
}

void ModelViewport::setCameraView(const ModelVec3& position, double yawDegrees, double pitchDegrees)
{
	if (!vecIsFinite(position) || !std::isfinite(yawDegrees) || !std::isfinite(pitchDegrees)) {
		return;
	}
	m_eye = position;
	m_lookYaw = wrapDegrees(yawDegrees);
	m_lookPitch = std::clamp(pitchDegrees, kMinPitch, kMaxPitch);
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::aimCameraAt(const ModelVec3& point, bool keepPitch)
{
	const ModelVec3 toward = makeVec(static_cast<double>(point.x) - m_eye.x, static_cast<double>(point.y) - m_eye.y,
		static_cast<double>(point.z) - m_eye.z);
	const double length = lengthVec(toward);
	if (!std::isfinite(length) || length < 1e-3) {
		return;
	}
	const double yaw = std::atan2(static_cast<double>(toward.y), static_cast<double>(toward.x)) * 180.0 / kPi;
	const double pitch = keepPitch ? m_lookPitch : std::asin(std::clamp(toward.z / length, -1.0, 1.0)) * 180.0 / kPi;
	m_focusDistance = length;
	setCameraView(m_eye, yaw, pitch);
}

void ModelViewport::moveCamera(double forward, double right, double up, bool groundPlane)
{
	if (!m_perspective || !std::isfinite(forward) || !std::isfinite(right) || !std::isfinite(up)) {
		return;
	}
	const ModelVec3 ahead = groundPlane ? makeVec(std::cos(m_lookYaw * kPi / 180.0), std::sin(m_lookYaw * kPi / 180.0), 0.0) : viewDirection();
	const ModelVec3 side = normalizeVec(crossVec(ahead, makeVec(0.0, 0.0, 1.0)), makeVec(0.0, -1.0, 0.0));
	// Up is the world's, as in every Quake-family editor: flying up never
	// drifts sideways because the camera is pitched.
	m_eye = makeVec(m_eye.x + ahead.x * forward + side.x * right, m_eye.y + ahead.y * forward + side.y * right,
		m_eye.z + ahead.z * forward + side.z * right + up);
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::turnCamera(double yawDegrees, double pitchDegrees)
{
	if (!std::isfinite(yawDegrees) || !std::isfinite(pitchDegrees)) {
		return;
	}
	if (!m_perspective) {
		applyOrbitDelta(yawDegrees, pitchDegrees);
		return;
	}
	m_lookYaw = wrapDegrees(m_lookYaw + yawDegrees);
	m_lookPitch = std::clamp(m_lookPitch + pitchDegrees, kMinPitch, kMaxPitch);
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::setLooking(bool looking)
{
	if (!looking) { endPointerDrive(); }
	// An edit keeps ownership through release; toggling navigation cannot
	// swallow a paint/sample release or strand a transform preview.
	const bool editBusy = m_pointerDriving || m_surfaceToolPressed || m_surfaceStrokeActive || m_editMoveActive
		|| m_pressButton != Qt::NoButton || m_skinPainting || m_objectGizmo->active() || m_planeDrag->active()
		|| isMovingComponents() || m_componentBanding || m_componentNativeArmed || m_clipGrabbed >= 0
		|| isAssemblingBrush() || materialStrokeActive();
	if (looking && editBusy) { return; }
	if (!looking) { m_lookHoldActive = false; m_lookBeforeHold = false; }
	if (!m_perspective) {
		looking = false;
	}
	if (m_looking == looking) {
		return;
	}
	m_looking = looking;
	finishBrushDraw(false);
	finishSelectionResize(false);
	if (looking) {
		setFocus(Qt::OtherFocusReason);
		setCursor(Qt::BlankCursor);
		m_mouseGrab.beginPointerLock(QPointF(width() * 0.5, height() * 0.5), true);
	} else {
		m_mouseGrab.end(true);
		restoreIdleCursor();
	}
	// Radiant's fly keys only fly while looking.
	rebuildKeyMotions();
	setAccessibleDescription(accessibleSummary());
	update();
	Q_EMIT lookingChanged(looking);
}

void ModelViewport::setTemporaryLooking(bool looking)
{
	const bool wasHeld = m_lookHoldActive;
	if (looking) {
		const bool editBusy = m_pointerDriving || m_pressButton != Qt::NoButton || m_editMoveActive
			|| m_surfaceToolPressed || m_surfaceStrokeActive || m_skinPainting || m_objectGizmo->active()
			|| m_planeDrag->active() || isMovingComponents() || m_componentBanding || m_componentNativeArmed
			|| m_clipGrabbed >= 0 || isAssemblingBrush() || materialStrokeActive();
		if (m_lookHoldActive || !m_perspective || m_controls.lookHoldKey.isEmpty() || editBusy) { return; }
		const bool previous = m_looking;
		setLooking(true);
		m_lookBeforeHold = previous;
		m_lookHoldActive = true;
	} else if (m_lookHoldActive) {
		const bool previous = m_lookBeforeHold;
		m_lookHoldActive = false;
		m_lookBeforeHold = false;
		setLooking(previous);
	}
	if (wasHeld != m_lookHoldActive) {
		setAccessibleDescription(accessibleSummary()); update();
		QAccessibleEvent change(this, QAccessible::DescriptionChanged); QAccessible::updateAccessibility(&change);
	}
}

bool ModelViewport::isTemporarilyLooking() const { return m_lookHoldActive; }

bool ModelViewport::isLooking() const
{
	return m_looking;
}

void ModelViewport::toView(const ModelVec3& point, double* x, double* y, double* z) const
{
	const ModelVec3 relative = makeVec(static_cast<double>(point.x) - m_camera.position.x,
		static_cast<double>(point.y) - m_camera.position.y, static_cast<double>(point.z) - m_camera.position.z);
	*x = dotVec(relative, m_camera.right);
	*y = dotVec(relative, m_camera.up);
	*z = dotVec(relative, m_camera.forward);
}

QPointF ModelViewport::fromView(double x, double y, double z) const
{
	const double depth = std::max(z, kNearPlane);
	return QPointF(m_camera.origin.x() + m_camera.focal * x / depth, m_camera.origin.y() - m_camera.focal * y / depth);
}

bool ModelViewport::projectSegment(const ModelVec3& a, const ModelVec3& b, QPointF* screenA, QPointF* screenB, bool clipFar) const
{
	ModelVec3 p0 = a;
	ModelVec3 p1 = b;
	if (clipFar && m_farClip > 0.0 && !clipSegmentToFarClip(&p0, &p1)) {
		return false;
	}
	if (!m_perspective) {
		*screenA = projectPoint(m_camera, p0, nullptr);
		*screenB = projectPoint(m_camera, p1, nullptr);
		return true;
	}
	double ax = 0.0;
	double ay = 0.0;
	double az = 0.0;
	double bx = 0.0;
	double by = 0.0;
	double bz = 0.0;
	toView(p0, &ax, &ay, &az);
	toView(p1, &bx, &by, &bz);
	if (az < kNearPlane && bz < kNearPlane) {
		return false;
	}
	// The end behind the near plane moves along the segment onto it.
	if (az < kNearPlane) {
		const double t = (kNearPlane - az) / (bz - az);
		ax += t * (bx - ax);
		ay += t * (by - ay);
		az = kNearPlane;
	} else if (bz < kNearPlane) {
		const double t = (kNearPlane - bz) / (az - bz);
		bx += t * (ax - bx);
		by += t * (ay - by);
		bz = kNearPlane;
	}
	*screenA = fromView(ax, ay, az);
	*screenB = fromView(bx, by, bz);
	return true;
}

bool ModelViewport::clipSegmentToFarClip(ModelVec3* a, ModelVec3* b) const
{
	if (!(m_farClip > 0.0) || !a || !b) {
		return true;
	}
	// How far past the far plane each end lies: ahead of the eye in
	// perspective, behind the front of the drawn geometry in orthographic
	// views (as model_viewport_render.cpp measures it).
	double past[2] = {0.0, 0.0};
	if (m_perspective) {
		const ModelVec3& eye = m_camera.position;
		past[0] = dotVec(makeVec(double(a->x) - eye.x, double(a->y) - eye.y, double(a->z) - eye.z), m_camera.forward) - m_farClip;
		past[1] = dotVec(makeVec(double(b->x) - eye.x, double(b->y) - eye.y, double(b->z) - eye.z), m_camera.forward) - m_farClip;
	} else if (m_gpuGeometry) {
		const double front = dotVec(m_gpuGeometry->centre, m_camera.eye) + m_gpuGeometry->radius;
		past[0] = front - dotVec(*a, m_camera.eye) - m_farClip;
		past[1] = front - dotVec(*b, m_camera.eye) - m_farClip;
	} else {
		return true;
	}
	if (past[0] > 0.0 && past[1] > 0.0) {
		return false;
	}
	if (past[0] > 0.0 || past[1] > 0.0) {
		ModelVec3* outside = past[0] > 0.0 ? a : b;
		const ModelVec3 inside = past[0] > 0.0 ? *b : *a;
		const double over = std::max(past[0], past[1]);
		const double t = over / (over - std::min(past[0], past[1]));
		*outside = makeVec(outside->x + t * (double(inside.x) - outside->x), outside->y + t * (double(inside.y) - outside->y),
			outside->z + t * (double(inside.z) - outside->z));
	}
	return true;
}

ModelVec3 ModelViewport::viewDirection() const
{
	const double yaw = m_lookYaw * kPi / 180.0;
	const double pitch = m_lookPitch * kPi / 180.0;
	return makeVec(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
}

ModelVec3 ModelViewport::pickDirection(const QPointF& viewPoint) const
{
	const Camera camera = buildCamera();
	const double x = viewPoint.x() - camera.origin.x();
	const double y = camera.origin.y() - viewPoint.y();
	return normalizeVec(makeVec(camera.forward.x * camera.focal + camera.right.x * x + camera.up.x * y,
				    camera.forward.y * camera.focal + camera.right.y * x + camera.up.y * y,
				    camera.forward.z * camera.focal + camera.right.z * x + camera.up.z * y),
		camera.forward);
}

ModelVec3 ModelViewport::orbitPivotAt(const QPointF& viewPoint) const
{
	const ModelVec3 direction = pickDirection(viewPoint);
	double distance = m_focusDistance;
	const ModelViewportHit hit = hitTest(viewPoint);
	if (hit.valid && hit.triangle >= 0 && hit.triangle < m_meshTriangles.size()) {
		// The point under the pointer is where its ray meets the picked face.
		const MeshTriangle& face = m_meshTriangles.at(hit.triangle);
		const ModelVec3 a = editVertexPosition(face.surface, face.a);
		const ModelVec3 b = editVertexPosition(face.surface, face.b);
		const ModelVec3 c = editVertexPosition(face.surface, face.c);
		const ModelVec3 normal = crossVec(makeVec(double(b.x) - a.x, double(b.y) - a.y, double(b.z) - a.z),
			makeVec(double(c.x) - a.x, double(c.y) - a.y, double(c.z) - a.z));
		const double facing = dotVec(normal, direction);
		if (std::abs(facing) > 1e-12) {
			const double along = dotVec(normal, makeVec(double(a.x) - m_eye.x, double(a.y) - m_eye.y, double(a.z) - m_eye.z)) / facing;
			const double ahead = dotVec(direction, m_camera.forward);
			if (std::isfinite(along) && along * ahead > kNearPlane && ahead > 0.05) {
				distance = along;
			}
		}
	}
	return makeVec(m_eye.x + direction.x * distance, m_eye.y + direction.y * distance, m_eye.z + direction.z * distance);
}

ModelViewport::DragAction ModelViewport::dragActionFor(Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const
{
	auto controls = m_controls;
	controls.perspective = m_perspective;
	switch (cameraNavigationDrag(controls, button, modifiers)) {
	case CameraNavigationDrag::Orbit: return DragAction::Orbit;
	case CameraNavigationDrag::Look: return DragAction::Look;
	case CameraNavigationDrag::Pan: return DragAction::Pan;
	case CameraNavigationDrag::Drive: return DragAction::Drive;
	case CameraNavigationDrag::Zoom: return DragAction::Zoom;
	case CameraNavigationDrag::None: break;
	}
	return DragAction::None;
}

void ModelViewport::applyDrag(DragAction action, const QPointF& delta)
{
	switch (action) {
	case DragAction::Orbit:
		// Dragging right turns the scene to the right (azimuth runs the other
		// way); dragging down lifts the camera over the top so the front of the
		// scene follows the pointer downward.
		if (m_perspective) {
			orbitPerspective(-delta.x() * kOrbitDegreesPerPixel, delta.y() * kOrbitDegreesPerPixel);
		} else {
			applyOrbitDelta(-delta.x() * kOrbitDegreesPerPixel, delta.y() * kOrbitDegreesPerPixel);
		}
		break;
	case DragAction::Look:
		turnCamera(-delta.x() * kLookDegreesPerPixel, -delta.y() * kLookDegreesPerPixel);
		break;
	case DragAction::Pan:
		if (m_perspective) {
			panPerspective(delta);
		} else {
			applyPanDelta(delta);
		}
		break;
	case DragAction::Zoom:
		// Dragging up zooms in: one notch per 24 pixels.
		zoomBy(-delta.y() / 24.0, m_zoomAnchor);
		break;
	case DragAction::Drive:
	case DragAction::Move:
		// Selection movement uses the absolute pointer position in updateMove().
		break;
	case DragAction::None:
		break;
	}
}

void ModelViewport::orbitPerspective(double yawDelta, double pitchDelta)
{
	// The camera and its view turn together about the pivot, so what is
	// under the pointer stays under it: a turn about the world's Z, then a
	// tilt about the camera's own right-hand axis.
	ModelVec3 offset = makeVec(static_cast<double>(m_eye.x) - m_pivot.x, static_cast<double>(m_eye.y) - m_pivot.y,
		static_cast<double>(m_eye.z) - m_pivot.z);
	ModelVec3 ahead = viewDirection();
	const ModelVec3 up = makeVec(0.0, 0.0, 1.0);
	offset = rotateAbout(offset, up, yawDelta);
	ahead = rotateAbout(ahead, up, yawDelta);
	const ModelVec3 side = normalizeVec(crossVec(ahead, up), makeVec(0.0, -1.0, 0.0));
	// Clamp the pitch step smoothly so fast drags reach kMinPitch/kMaxPitch
	// instead of stopping short.
	const double currentPitch = std::asin(std::clamp(static_cast<double>(ahead.z), -1.0, 1.0)) * 180.0 / kPi;
	const double targetPitch = std::clamp(currentPitch - pitchDelta, kMinPitch, kMaxPitch);
	const double tiltDegrees = targetPitch - currentPitch;
	if (std::abs(tiltDegrees) > 1e-9) {
		offset = rotateAbout(offset, side, tiltDegrees);
		ahead = rotateAbout(ahead, side, tiltDegrees);
	}
	m_eye = makeVec(m_pivot.x + offset.x, m_pivot.y + offset.y, m_pivot.z + offset.z);
	m_lookYaw = wrapDegrees(std::atan2(static_cast<double>(ahead.y), static_cast<double>(ahead.x)) * 180.0 / kPi);
	m_lookPitch = std::clamp(std::asin(std::clamp(static_cast<double>(ahead.z), -1.0, 1.0)) * 180.0 / kPi, kMinPitch, kMaxPitch);
	m_focusDistance = std::max(lengthVec(offset), kNearPlane * 8.0);
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::panPerspective(const QPointF& delta)
{
	// The scene under the pointer keeps pace with it at the focus distance.
	const double unitsPerPixel = 2.0 * std::tan(m_fov * kPi / 360.0) * m_focusDistance / std::max(1, height());
	const ModelVec3 ahead = viewDirection();
	const ModelVec3 side = normalizeVec(crossVec(ahead, makeVec(0.0, 0.0, 1.0)), makeVec(0.0, -1.0, 0.0));
	const ModelVec3 up = normalizeVec(crossVec(side, ahead), makeVec(0.0, 0.0, 1.0));
	const double dx = -delta.x() * unitsPerPixel;
	const double dy = delta.y() * unitsPerPixel;
	m_eye = makeVec(m_eye.x + side.x * dx + up.x * dy, m_eye.y + side.y * dx + up.y * dy, m_eye.z + side.z * dx + up.z * dy);
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::zoomPerspective(double notches)
{
	if (!m_perspective || !std::isfinite(notches) || notches == 0.0) {
		return;
	}
	const ModelVec3 ahead = viewDirection();
	const double currentDistance = std::max(m_focusDistance, kNearPlane * 2.0);
	const ModelVec3 focus = makeVec(m_eye.x + ahead.x * currentDistance, m_eye.y + ahead.y * currentDistance,
		m_eye.z + ahead.z * currentDistance);
	const double minDistance = std::max(kNearPlane * 2.0, m_radius * 0.01);
	const double maxDistance = std::max(m_radius * 64.0, 4096.0);
	const double nextDistance = std::clamp(currentDistance * std::pow(1.0 / 1.15, notches), minDistance, maxDistance);
	m_eye = makeVec(focus.x - ahead.x * nextDistance, focus.y - ahead.y * nextDistance, focus.z - ahead.z * nextDistance);
	m_focusDistance = nextDistance;
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::dolly(double notches, const QPointF& anchor)
{
	if (!m_perspective) {
		applyZoomFactor(std::pow(1.2, notches), anchor);
		return;
	}
	const double step = std::clamp(m_radius * 0.06, 16.0, 512.0) * notches;
	const ModelVec3 direction = pickDirection(anchor);
	m_eye = makeVec(m_eye.x + direction.x * step, m_eye.y + direction.y * step, m_eye.z + direction.z * step);
	m_focusDistance = std::max(16.0, m_focusDistance - step);
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::pickAt(const QPointF& viewPoint, Qt::KeyboardModifiers modifiers)
{
	// Keep selection unchanged while the image still represents an older view.
	ensureProjection();
	m_pendingPick = {};
	if (isRendering()) {
		// The handles, tags, joints and collision shapes are read from the
		// frame's own overlays, which only a finished frame has.
		if (m_collisionPicking || m_tagPicking || m_jointPicking || m_vertexPicking || m_edgePicking) { return; }
		// A triangle pick needs only a frame of this scene from this camera:
		// one drawn before a highlight, a hover or a material frame changed
		// shows the same triangles in the same places. Without one (the camera
		// has just moved, or the scene is being rebuilt) the click waits for
		// its frame instead of being lost.
		if (m_sceneStale || !presentedFrameCurrent()) {
			m_pendingPick = {true, viewPoint, modifiers, m_projectionRevision};
			return;
		}
	}
	const Qt::KeyboardModifiers keys = modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
	const CameraViewControls& c = m_controls;
	ModelViewportPick pick = ModelViewportPick::Replace;
	if (keys == Qt::NoModifier) {
		if (!c.plainClickSelects) {
			// GtkRadiant's camera selects only with Shift.
			return;
		}
		pick = ModelViewportPick::Replace;
	} else if (c.toggleModifiers != Qt::NoModifier && keys == c.toggleModifiers) {
		pick = ModelViewportPick::Toggle;
	} else if (c.faceModifiers != Qt::NoModifier && keys == c.faceModifiers) {
		pick = ModelViewportPick::Face;
	} else if (c.toggleModifiers != Qt::NoModifier && c.faceModifiers != Qt::NoModifier && keys == (c.toggleModifiers | c.faceModifiers)) {
		pick = ModelViewportPick::FaceToggle;
	} else {
		// Keys that mean nothing to a click here, such as the orbit view's
		// Shift, which pans.
		return;
	}
	ensureProjection();
	if (m_collisionPicking) {
		Q_EMIT collisionPicked(collisionAt(viewPoint), static_cast<int>(pick));
		return;
	}
	if (m_tagPicking) {
		Q_EMIT tagPicked(tagAt(viewPoint), static_cast<int>(pick));
		return;
	}
	if (m_jointPicking) {
		Q_EMIT jointPicked(jointAt(viewPoint), static_cast<int>(pick));
		return;
	}
	if (m_vertexPicking) {
		const auto vertex = vertexAt(viewPoint);
		Q_EMIT vertexPicked(vertex.valid ? vertex.surface : -1, vertex.vertex, static_cast<int>(pick));
		return;
	}
	if (m_edgePicking) {
		const auto edge = edgeAt(viewPoint);
		Q_EMIT edgePicked(edge.valid ? edge.surface : -1, edge.a, edge.b, static_cast<int>(pick));
		return;
	}
	const ModelViewportHit hit = hitTest(viewPoint);
	if (hit.valid && pick == ModelViewportPick::Replace) {
		Q_EMIT triangleClicked(hit.surface, hit.triangle);
	}
	Q_EMIT trianglePicked(hit.valid ? hit.surface : -1, hit.valid ? hit.triangle : -1, static_cast<int>(pick));
}

void ModelViewport::rebuildKeyMotions()
{
	auto controls = m_controls;
	controls.perspective = m_perspective;
	m_keyMotions = cameraKeyMotions(controls, m_looking, m_pressButton, m_pressModifiers);
	m_motionModifiers = Qt::NoModifier;
	for (auto it = m_heldKeys.begin(); it != m_heldKeys.end();) {
		it = m_keyMotions.contains(*it) && !cameraKeyUsesFixedStep(controls, *it, m_looking, m_pressButton, m_pressModifiers)
			? std::next(it) : m_heldKeys.erase(it);
	}
	if (m_heldKeys.isEmpty()) { m_flyTimer->stop(); }
}

bool ModelViewport::claimsLookToggle(int key, Qt::KeyboardModifiers modifiers) const
{
	if (!m_perspective || m_controls.lookToggleKey.isEmpty()) { return false; }
	return cameraLookToggleMatches(m_controls, key, modifiers);
}

int ModelViewport::resolvedMotionKey(int key, Qt::KeyboardModifiers modifiers) const
{
	if (!m_perspective) {
		return key;
	}
	const auto motions = cameraKeyMotions(m_controls, m_looking, m_pressButton, m_pressModifiers, modifiers);
	if (motions.contains(key)) {
		return key;
	}
	if (modifiers.testFlag(Qt::ShiftModifier)) {
		const int base = cameraBaseKey(key);
		if (motions.contains(base)) {
			return base;
		}
	}
	return key;
}

bool ModelViewport::claimsKey(int key, Qt::KeyboardModifiers modifiers) const
{
	if (!m_perspective) {
		return false;
	}
	const auto motions = cameraKeyMotions(m_controls, m_looking, m_pressButton, m_pressModifiers, modifiers);
	if (motions.contains(key)) {
		return true;
	}
	return modifiers.testFlag(Qt::ShiftModifier) && motions.contains(cameraBaseKey(key));
}

double ModelViewport::flySpeed() const
{
	// The saved camera speed (Increase/Decrease Camera Speed, editor gestures
	// camera.moveSpeed) when there is one.
	if (m_controls.moveSpeed > 0) {
		return std::clamp(static_cast<double>(m_controls.moveSpeed), static_cast<double>(kLevelCameraMinMoveSpeed), static_cast<double>(kLevelCameraMaxMoveSpeed));
	}
	return automaticFlySpeed();
}

double ModelViewport::automaticFlySpeed() const
{
	// Units per second: about a Quake player's run for a room-sized scene,
	// quicker across a large one.
	return std::clamp(m_radius * 0.35, 192.0, 1600.0);
}

void ModelViewport::flyStep()
{
	const double seconds = std::clamp(static_cast<double>(m_flyClock.restart()) / 1000.0, 0.0, 0.1);
	if (m_heldKeys.isEmpty()) {
		m_flyTimer->stop();
		return;
	}
	KeyMotion total;
	const Qt::KeyboardModifiers modifiers = QGuiApplication::keyboardModifiers();
	if (modifiers != m_motionModifiers) {
		m_keyMotions = cameraKeyMotions(m_controls, m_looking, m_pressButton, m_pressModifiers, modifiers);
		m_motionModifiers = modifiers;
	}
	for (const int key : std::as_const(m_heldKeys)) {
		const auto motion = m_keyMotions.constFind(key);
		if (motion == m_keyMotions.constEnd()) {
			continue;
		}
		total.forward += motion->forward;
		total.right += motion->right;
		total.up += motion->up;
		total.turn += motion->turn;
		total.pitch += motion->pitch;
	}
	double speed = flySpeed();
	const Qt::KeyboardModifiers fast = m_controls.fastModifiers;
	const Qt::KeyboardModifiers slow = m_controls.slowModifiers;
	if (fast != Qt::NoModifier && (modifiers & fast) == fast) {
		speed *= 3.0;
	} else if (slow != Qt::NoModifier && (modifiers & slow) == slow) {
		speed *= 0.3;
	}
	if (total.turn != 0.0 || total.pitch != 0.0) {
		turnCamera(total.turn * kTurnDegreesPerSecond * seconds, total.pitch * kTurnDegreesPerSecond * seconds);
	}
	if (total.forward != 0.0 || total.right != 0.0 || total.up != 0.0) {
		moveCamera(total.forward * speed * seconds, total.right * speed * seconds, total.up * speed * seconds);
	}
}

void ModelViewport::frameModelPerspective()
{
	// Far enough back that the scene's bounding sphere fills the height.
	const double half = std::clamp(m_fov, kMinFieldOfView, kMaxFieldOfView) * kPi / 360.0;
	const double distance = std::max(m_radius / std::sin(half) * 1.05, kNearPlane * 16.0);
	const ModelVec3 ahead = viewDirection();
	m_eye = makeVec(m_center.x - ahead.x * distance, m_center.y - ahead.y * distance, m_center.z - ahead.z * distance);
	m_focusDistance = distance;
	m_perspectivePlaced = true;
	invalidateProjection();
	announceView();
}

void ModelViewport::setMoveGrid(double units)
{
	const double next = std::isfinite(units) && units > 0.0 ? units : 0.0;
	if (next != m_moveGrid) { finishClipPoint(false); finishBrushAssemble(false); finishBrushDraw(false); finishSelectionResize(false); finishComponentMove(false); }
	m_moveGrid = next;
}

bool ModelViewport::isMovingSelection() const
{
	return (m_dragStarted && m_dragAction == DragAction::Move) || m_objectGizmo->active();
}

bool ModelViewport::movePlanePoint(const QPointF& viewPoint, ModelVec3* point) const
{
	const ModelVec3 direction = pickDirection(viewPoint);
	ModelVec3 normal = makeVec(0.0, 0.0, 1.0);
	if (m_moveVertical) {
		// Upright and square to the view, so a drag up the screen lifts.
		const ModelVec3 ahead = viewDirection();
		normal = normalizeVec(makeVec(ahead.x, ahead.y, 0.0), makeVec(1.0, 0.0, 0.0));
	}
	const double facing = dotVec(direction, normal);
	if (std::abs(facing) < 1e-4) {
		return false;
	}
	const ModelVec3 toStart = makeVec(static_cast<double>(m_moveStart.x) - m_eye.x, static_cast<double>(m_moveStart.y) - m_eye.y,
		static_cast<double>(m_moveStart.z) - m_eye.z);
	const double along = dotVec(toStart, normal) / facing;
	// Behind the camera, or so far off along a grazing ray that one pixel
	// would throw the selection across the map.
	if (along <= 0.0 || along > std::max(m_focusDistance, 1.0) * 64.0) {
		return false;
	}
	*point = makeVec(m_eye.x + direction.x * along, m_eye.y + direction.y * along, m_eye.z + direction.z * along);
	return true;
}

void ModelViewport::updateMoveModifiers(Qt::KeyboardModifiers modifiers)
{
	if (m_dragAction != DragAction::Move) {
		return;
	}
	const bool duplicate = modifiers.testFlag(Qt::ControlModifier);
	bool changed = duplicate != m_moveDuplicate;
	m_moveDuplicate = duplicate;
	if (!m_looking && m_dragStarted) {
		setCursor(m_moveDuplicate ? Qt::DragCopyCursor : Qt::SizeAllCursor);
	}
	const bool vertical = modifiers.testFlag(Qt::AltModifier);
	if (vertical != m_moveVertical) {
		// Transition cleanly between horizontal (XY) and vertical (Z) planes
		// through the selection's current moved position so there is no jump.
		const ModelVec3 savedStart = m_moveStart;
		const bool savedVertical = m_moveVertical;
		m_moveStart = makeVec(
			static_cast<double>(m_moveStart.x) + (static_cast<double>(m_moveOffset.x) - m_moveBase.x),
			static_cast<double>(m_moveStart.y) + (static_cast<double>(m_moveOffset.y) - m_moveBase.y),
			static_cast<double>(m_moveStart.z) + (static_cast<double>(m_moveOffset.z) - m_moveBase.z));
		m_moveVertical = vertical;
		ModelVec3 here;
		if (movePlanePoint(m_moveCursor, &here)) {
			m_moveBase = m_moveOffset;
			m_moveStart = here;
			changed = true;
		} else {
			m_moveStart = savedStart;
			m_moveVertical = savedVertical;
		}
	}
	if (changed && m_dragStarted) {
		Q_EMIT hoverChanged(moveDragSummary());
		update();
	}
}

QString ModelViewport::moveDragSummary() const
{
	const QString delta = localeNumberList({m_moveOffset.x, m_moveOffset.y, m_moveOffset.z}, 8);
	const QString axis = m_moveVertical ? tr("Z") : tr("XY");
	return m_moveDuplicate
		? tr("Duplicate %1 (%2)").arg(delta, axis)
		: tr("Move %1 (%2)").arg(delta, axis);
}

void ModelViewport::paintMoveReadout(QPainter& painter, const Palette& palette) const
{
	if (!m_dragStarted || m_dragAction != DragAction::Move) {
		return;
	}
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);

	const QString summary = moveDragSummary();
	const QString hint = m_moveDuplicate
		? (m_moveVertical ? tr("Alt: XY") : tr("Alt: Z"))
		: (m_moveVertical ? tr("Alt: XY · Ctrl: copy") : tr("Alt: Z · Ctrl: copy"));
	const QString text = tr("%1  ·  %2").arg(summary, hint);

	const QFont pillFont = viewportHudFont(font());
	painter.setFont(pillFont);
	const QFontMetricsF metrics(pillFont);
	const QSizeF size(metrics.horizontalAdvance(text) + 14.0, metrics.height() + 8.0);
	const auto hud = hudLayout();
	double topLimit = 8.0;
	for (const QRectF& box : {hud.leading.bounds, hud.trailing.bounds}) {
		if (!box.isEmpty()) {
			topLimit = std::max(topLimit, box.bottom() + 6.0);
		}
	}
	const QRectF area = QRectF(rect()).adjusted(8.0, topLimit, -8.0, -8.0);
	QPointF topLeft(m_moveCursor.x() + 18.0, m_moveCursor.y() - size.height() - 14.0);
	if (topLeft.x() + size.width() > area.right()) {
		topLeft.setX(m_moveCursor.x() - size.width() - 18.0);
	}
	if (topLeft.y() < area.top()) {
		topLeft.setY(m_moveCursor.y() + 18.0);
	}
	topLeft.setX(std::clamp(topLeft.x(), area.left(), std::max(area.left(), area.right() - size.width())));
	topLeft.setY(std::clamp(topLeft.y(), area.top(), std::max(area.top(), area.bottom() - size.height())));
	const QRectF pillRect(topLeft, size);

	QColor fill = palette.background;
	fill.setAlpha(m_highContrast ? 245 : 225);
	const QColor border = m_moveDuplicate ? palette.focus : palette.highlight;
	painter.setBrush(fill);
	painter.setPen(QPen(border, m_highContrast ? 2.0 : 1.3));
	painter.drawRoundedRect(pillRect, 4.0, 4.0);
	painter.setPen(palette.text);
	painter.drawText(pillRect, Qt::AlignCenter, text);
	painter.restore();
}

void ModelViewport::updateMove(const QPointF& viewPoint)
{
	m_moveCursor = viewPoint;
	ModelVec3 point;
	if (!movePlanePoint(viewPoint, &point)) {
		return;
	}
	double dx = static_cast<double>(point.x) - m_moveStart.x;
	double dy = static_cast<double>(point.y) - m_moveStart.y;
	double dz = static_cast<double>(point.z) - m_moveStart.z;
	if (m_moveVertical) {
		dx = 0.0;
		dy = 0.0;
	} else {
		dz = 0.0;
	}
	if (m_moveGrid > 0.0) {
		dx = std::round(dx / m_moveGrid) * m_moveGrid;
		dy = std::round(dy / m_moveGrid) * m_moveGrid;
		dz = std::round(dz / m_moveGrid) * m_moveGrid;
	}
	dx += m_moveBase.x;
	dy += m_moveBase.y;
	dz += m_moveBase.z;
	const ModelVec3 offset = makeVec(dx, dy, dz);
	if (offset.x == m_moveOffset.x && offset.y == m_moveOffset.y && offset.z == m_moveOffset.z) {
		update();
		return;
	}
	m_moveOffset = offset;
	invalidateRaster();
	update();
	Q_EMIT hoverChanged(m_moveDuplicate
		? tr("Duplicating the selection by %1").arg(localeNumberList({dx, dy, dz}, 8))
		: tr("Moving the selection by %1").arg(localeNumberList({dx, dy, dz}, 8)));
}

void ModelViewport::cancelMove()
{
	const bool hadOffset = m_moveOffset.x != 0.0f || m_moveOffset.y != 0.0f || m_moveOffset.z != 0.0f;
	m_moveOffset = makeVec(0.0, 0.0, 0.0);
	m_moveDuplicate = false;
	m_moveVertical = false;
	m_dragStarted = false;
	m_dragAction = DragAction::None;
	if (!m_looking) {
		restoreIdleCursor();
	}
	if (hadOffset) {
		invalidateRaster();
	}
	update();
}

void ModelViewport::keyReleaseEvent(QKeyEvent* event)
{
	if (m_dragStarted && m_dragAction == DragAction::Move && (event->key() == Qt::Key_Alt || event->key() == Qt::Key_Control)) {
		updateMoveModifiers(levelComponentModifierState(event->key(), event->modifiers(), false));
		updateMove(m_moveCursor);
		update();
		event->accept();
		return;
	}
	if (m_objectGizmo->active()) {
		if (levelComponentModifierKey(event->key())) { m_objectGizmo->updateModifiers(levelComponentModifierState(event->key(),event->modifiers(),false)); }
		event->accept(); return;
	}
	if (isResizingSelection() && levelComponentModifierKey(event->key())) {
		updateSelectionResizeModifiers(levelComponentModifierState(event->key(),event->modifiers(),false)); event->accept(); return;
	}
	if (updateClipPointModifiers(event->key(),event->modifiers(),false)) { event->accept(); return; }
	if (updateComponentModifiers(event->key(),event->modifiers(),false)) { event->accept(); return; }
	if (m_assembleTool && event->key() == Qt::Key_Shift) { updateBrushAssembleHover(commandPosition(),Qt::NoModifier); }
	m_vertexInsertion->clearHover();
	if (m_pointerDriving && cameraNavigationDrag(m_controls, m_controls.driveButton, event->modifiers()) != CameraNavigationDrag::Drive) { endPointerDrive(); }
	if (isDrawingBrush()) { updateBrushDraw(m_brushDrawPoint,event->modifiers()); event->accept(); return; }
	if (!event->isAutoRepeat() && m_lookHoldActive && navigationHoldKeyMatches(m_controls.lookHoldKey, event->key(), Qt::NoModifier)) {
		setTemporaryLooking(false); event->accept(); return;
	}
	if (!event->isAutoRepeat()) {
		const bool removedExact = m_heldKeys.remove(event->key());
		const int base = cameraBaseKey(event->key());
		const bool removedBase = (base != event->key()) && m_heldKeys.remove(base);
		if (removedExact || removedBase) {
			if (m_heldKeys.isEmpty()) {
				m_flyTimer->stop();
			}
			event->accept();
			return;
		}
	}
	QWidget::keyReleaseEvent(event);
}

void ModelViewport::cancelAllInteractions(bool includeSurfaceStroke)
{
	m_pendingPick = {};
	cancelSkinPaintStroke();
	finishClipPoint(false);
	finishBrushAssemble(false);
	finishBrushDraw(false);
	finishSelectionResize(false);
	finishComponentMove(false);
	m_componentBanding = false;
	m_objectGizmo->finish(false);
	m_planeDrag->finish(false);
	m_planeDragClick = false;
	m_materialGestureButtons = {};
	if (includeSurfaceStroke || materialStrokeActive()) {
		finishMaterialStroke(false);
	}
	endPointerDrive();
	if (includeSurfaceStroke) {
		finishSurfaceStroke(false);
	}
	finishEditTransform(false);
	// A key let go elsewhere never arrives here, so nothing stays held.
	m_mouseGrab.end(false);
	m_heldKeys.clear();
	m_flyTimer->stop();
	m_pressButton = Qt::NoButton;
	m_flewWhilePressed = false;
	cancelMove();
	m_orbiting = false;
	m_panning = false;
	if (m_looking) {
		setLooking(false);
	}
	rebuildKeyMotions();
}

void ModelViewport::focusOutEvent(QFocusEvent* event)
{
	cancelAllInteractions(true);
	QWidget::focusOutEvent(event);
}

bool ModelViewport::event(QEvent* event)
{
	if (m_componentMode && !m_looking && (event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride)) {
		auto* key = static_cast<QKeyEvent*>(event);
		if ((key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) && (key->modifiers() & ~Qt::ShiftModifier) == Qt::NoModifier) {
			if (event->type() == QEvent::KeyPress) { keyPressEvent(key); }
			event->accept(); return true;
		}
	}
	if (event->type() == QEvent::ShortcutOverride && m_assembleTool && !m_looking) {
		const int key = static_cast<QKeyEvent*>(event)->key();
		if (isAssemblingBrush() || key == Qt::Key_Escape || key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Backspace || key == Qt::Key_Delete) {
			event->accept(); return true;
		}
	}
	if (event->type() == QEvent::ShortcutOverride && m_clipMode && !m_looking) {
		const int key = static_cast<QKeyEvent*>(event)->key();
		if (m_clipGrabbed >= 0 || key == Qt::Key_Escape || key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_Return || key == Qt::Key_Enter
			|| key == Qt::Key_Backspace || key == Qt::Key_Delete) { event->accept(); return true; }
	}
	if (event->type() == QEvent::KeyPress && m_clipMode && !m_looking) {
		const int key = static_cast<QKeyEvent*>(event)->key();
		if (key == Qt::Key_Tab || key == Qt::Key_Backtab) { keyPressEvent(static_cast<QKeyEvent*>(event)); return true; }
	}
	if (event->type() == QEvent::ShortcutOverride && m_componentMode && !m_looking) {
		const auto* key = static_cast<QKeyEvent*>(event);
		if (key->key() == Qt::Key_Escape || key->matches(QKeySequence::SelectAll) || isMovingComponents() || m_componentBanding || m_componentNativeArmed) { event->accept(); return true; }
	}
	if (event->type() == QEvent::ShortcutOverride && m_materialStrokeRaster) { event->accept(); return true; }
	if (event->type() == QEvent::ShortcutOverride && (m_objectGizmo->active() || m_planeDrag->active())) { event->accept(); return true; }
	if (event->type() == QEvent::ShortcutOverride && m_pointerDriving && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
		event->accept(); return true;
	}
	if (event->type() == QEvent::UngrabMouse) {
		if (!m_mouseGrab.isReleasingGrab()) {
			cancelAllInteractions(false);
		}
	} else if (event->type() == QEvent::WindowDeactivate
		|| event->type() == QEvent::Hide || (event->type() == QEvent::EnabledChange && !isEnabled())) {
		cancelAllInteractions(true);
	}
	if (event->type() == QEvent::ShortcutOverride) {
		const auto* key = static_cast<QKeyEvent*>(event);
		if (key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier
			&& (m_skinPainting || m_brushDrawTool || m_surfaceTool != ModelViewportSurfaceTool::None || m_editMoveActive || isResizingSelection()
				|| (m_dragStarted && m_dragAction == DragAction::Move) || m_looking || m_lookHoldActive
				|| m_selectionShearMode || m_buildMode || (m_objectGizmo && m_objectGizmo->objectToolOn())
				|| m_texturedSurfaceCount > 0)) {
			event->accept();
			return true;
		}
	}
	if (event->type() == QEvent::DevicePixelRatioChange) {
		invalidateProjection();
		update();
	}
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
		invalidateRaster();
		if (m_vertexPicking) {
			invalidateVertexOverlay();
		}
		update();
	}
	// A hidden view keeps its place in playback but stops ticking; shown
	// again, it carries on from the frame it showed rather than jumping ahead.
	if (event->type() == QEvent::Hide && !m_playbackHidden) {
		m_playbackHidden = true;
		updatePlaybackTimer();
	} else if (event->type() == QEvent::Show && m_playbackHidden) {
		m_playbackHidden = false;
		resetPlaybackClock();
		updatePlaybackTimer();
	}
	if (event->type() == QEvent::ShortcutOverride && m_surfaceTool != ModelViewportSurfaceTool::None && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
		event->accept(); return true;
	}
	if (event->type() == QEvent::ShortcutOverride && m_editMoveActive && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
		event->accept(); return true;
	}
	if (event->type() == QEvent::ShortcutOverride && isResizingSelection() && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
		event->accept(); return true;
	}
	// The camera's held keys belong to the view while it has focus: W flies
	// here even where it is a command's key elsewhere.
	if (event->type() == QEvent::ShortcutOverride && m_perspective) {
		const auto* key = static_cast<QKeyEvent*>(event);
		if (claimsKey(key->key(), key->modifiers()) || claimsLookToggle(key->key(), key->modifiers())
			|| navigationHoldKeyMatches(m_controls.lookHoldKey, key->key(), key->modifiers()) || (m_looking && key->key() == Qt::Key_Escape)) {
			event->accept();
			return true;
		}
	}
	return QWidget::event(event);
}

QString modelViewportRenderModeDisplayName(ModelViewportRenderMode mode)
{
	switch (mode) {
	case ModelViewportRenderMode::Wireframe:
		return QCoreApplication::translate("SlopStudioModelViewport", "Wireframe");
	case ModelViewportRenderMode::FlatShaded:
		return QCoreApplication::translate("SlopStudioModelViewport", "Flat shaded");
	case ModelViewportRenderMode::Textured:
		return QCoreApplication::translate("SlopStudioModelViewport", "Textured");
	}
	return QCoreApplication::translate("SlopStudioModelViewport", "Flat shaded");
}

} // namespace slopstudio
