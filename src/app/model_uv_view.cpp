#include "app/model_uv_view.h"
#include "app/locale_number.h"

#include "core/model_transform.h"

#include <QAccessibleWidget>
#include <QApplication>
#include <QCoreApplication>
#include <QCursor>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <numbers>

namespace slopstudio
{
namespace
{
bool finite(QPointF p) { return std::isfinite(p.x()) && std::isfinite(p.y()); }
double squared(QPointF p) { return QPointF::dotProduct(p, p); }
QPointF unavailable() { return {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()}; }
// Keyboard camera steps, as ModelViewport's arrow pan and the wheel's zoom.
constexpr double kKeyPan = 24, kFineKeyPan = 4, kKeyZoom = 1.2;
// The camera key a press is, if any: arrows pan (Shift pans finely) and
// + or - zoom about the centre; the keypad's keys count too.
enum class CameraKey
{
	None,
	Pan,
	ZoomIn,
	ZoomOut
};
CameraKey cameraKey(const QKeyEvent *event)
{
	const auto modifiers = event->modifiers() & ~Qt::KeypadModifier;
	if (modifiers != Qt::NoModifier && modifiers != Qt::ShiftModifier)
		return CameraKey::None;
	switch (event->key())
	{
	case Qt::Key_Left:
	case Qt::Key_Right:
	case Qt::Key_Up:
	case Qt::Key_Down:
		return CameraKey::Pan;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		return CameraKey::ZoomIn;
	case Qt::Key_Minus:
	case Qt::Key_Underscore:
		return CameraKey::ZoomOut;
	default:
		return CameraKey::None;
	}
}
} // namespace
quint8 modelUvHealthOverlayMask(ModelUvHealthOverlay overlay)
{
	switch (overlay)
	{
	case ModelUvHealthOverlay::Stretch:
		return ModelUvHealthStretched;
	case ModelUvHealthOverlay::Overlaps:
		return ModelUvHealthOverlapping;
	case ModelUvHealthOverlay::Flipped:
		return ModelUvHealthFlipped;
	case ModelUvHealthOverlay::OutsideTile:
		return ModelUvHealthOutsideTile;
	case ModelUvHealthOverlay::None:
		break;
	}
	return 0;
}
struct ModelUvView::Work
{
	ModelUvRenderRequest request;
	ModelUvRenderResult result;
	std::atomic_bool cancelled{false};
	quint64 revision = 0, generation = 0;
	QString error;
	bool success = false;
	ModelUvHealthOverlay overlay = ModelUvHealthOverlay::None;
	QVector<ModelVec3> positions;
	ModelUvHealthOptions healthOptions;
	std::shared_ptr<ModelUvHealthReport> health;
	// The view's report, when it measured this same source: nothing to measure.
	std::shared_ptr<const ModelUvHealthReport> reusedHealth;
	HealthSource healthSource;
};
ModelUvView::ModelUvView(QWidget *parent) : QLabel(parent)
{
	static const bool installed = []
	{
		QAccessible::installFactory(
			[](const QString &, QObject *object) -> QAccessibleInterface *
			{
				if (auto *view = qobject_cast<ModelUvView *>(object))
				{
					return new QAccessibleWidget(view, QAccessible::Graphic);
				}
				return nullptr;
			});
		return true;
	}();
	Q_UNUSED(installed);
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setAlignment(Qt::AlignCenter);
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
	setMinimumSize(200, 180);
	setAccessibleName(QCoreApplication::translate("SlopStudioModelUvView", "UV layout"));
	announce();
}
ModelUvView::~ModelUvView()
{
	if (m_work)
	{
		m_work->cancelled.store(true);
	}
	if (m_thread)
	{
		m_thread->wait();
	}
}
void ModelUvView::setSource(const ModelSurface &surface, const ModelSelection &selection, const QImage &texture)
{
	const bool topologyChanged = !m_hasSource || m_surface.triangles.constData() != surface.triangles.constData() ||
								 m_surface.texCoords.constData() != surface.texCoords.constData() || m_surface.uvSeams != surface.uvSeams ||
								 m_surface.vertexCount != surface.vertexCount;
	const bool pinsChanged = m_surface.uvPins != surface.uvPins;
	const bool selectionChanged = m_selection.surface != selection.surface || m_selection.faces != selection.faces ||
								  m_selection.vertices != selection.vertices || m_selection.edges != selection.edges;
	const bool imageChanged = m_texture.cacheKey() != texture.cacheKey();
	if (!topologyChanged && !pinsChanged && !selectionChanged && !imageChanged && m_surface.name == surface.name)
	{
		return;
	}
	finishMove(false);
	if (topologyChanged || selectionChanged)
	{
		m_hasSelection = false;
	}
	if (!m_hasSource || m_selection.surface != selection.surface)
	{
		m_fit = ModelUvFit::All;
		m_resizeFit = ModelUvFit::All;
	}
	if (topologyChanged)
	{
		m_topology.reset();
	}
	if (imageChanged && m_hasSource && !texture.isNull() && !m_texture.isNull() && m_fit == ModelUvFit::None)
	{
		const double ratio = (double(texture.width()) / texture.height()) / (double(m_texture.width()) / m_texture.height());
		const auto centre = m_camera.inverted().map(QPointF(width() / 2.0, height() / 2.0));
		m_camera =
			QTransform(m_camera.m11() * ratio, 0, 0, m_camera.m22(), width() / 2.0 - centre.x() * m_camera.m11() * ratio, m_camera.dy());
		if (ratio != 1 && m_resizeFit != ModelUvFit::None)
		{
			m_fit = m_resizeFit;
		}
	}
	m_surface = surface;
	m_surface.frames.clear();
	m_surface.skinPaths.clear();
	m_surface.warnings.clear();
	m_selection = selection;
	m_texture = texture;
	m_hasSource = true;
	requestRender(topologyChanged || imageChanged);
}
void ModelUvView::setPickMode(int mode)
{
	if (mode < 0 || mode > 3 || mode == m_mode)
	{
		return;
	}
	finishMove(false);
	m_mode = mode;
	requestRender();
}
void ModelUvView::setPlaybackTexture(const QImage &texture)
{
	if (!m_hasSource || texture.isNull() || texture.size() != m_texture.size() || texture.cacheKey() == m_texture.cacheKey())
	{
		return;
	}
	m_texture = texture;
	requestRender();
}
void ModelUvView::setMoveEnabled(bool enabled, double grid)
{
	ModelVec3 checked;
	if (!snapModelTranslation({}, grid, &checked))
	{
		return;
	}
	if (enabled != m_moveEnabled || grid != m_grid)
	{
		finishMove(false);
		m_moveEnabled = enabled;
		m_grid = grid;
		announce();
		update();
	}
}
void ModelUvView::setHealthOverlay(ModelUvHealthOverlay overlay, const QVector<ModelVec3> &referencePositions, QSize textureSize,
								   double stretchLimit)
{
	ModelUvHealthOptions options;
	if (textureSize.isValid() && !textureSize.isEmpty())
		options.textureSize = textureSize;
	if (std::isfinite(stretchLimit) && stretchLimit >= 1)
		options.stretchLimit = stretchLimit;
	if (overlay == ModelUvHealthOverlay::None)
	{
		if (m_overlay == overlay)
			return;
		m_overlay = overlay;
		m_healthPositions.clear();
		m_health.reset();
		requestRender();
		return;
	}
	if (overlay == m_overlay && options == m_healthOptions && referencePositions.constData() == m_healthPositions.constData() &&
		referencePositions.size() == m_healthPositions.size())
		return;
	if (overlay != m_overlay)
		m_health.reset();
	m_overlay = overlay;
	m_healthPositions = referencePositions;
	m_healthOptions = options;
	requestRender();
}
void ModelUvView::setGhostSurfaces(const QVector<ModelSurface> &surfaces)
{
	const auto same = [](const ModelSurface &a, const ModelSurface &b)
	{ return a.texCoords.constData() == b.texCoords.constData() && a.triangles.constData() == b.triangles.constData(); };
	if (surfaces.size() == m_ghosts.size() && std::equal(surfaces.cbegin(), surfaces.cend(), m_ghosts.cbegin(), same))
		return;
	m_ghosts = surfaces;
	for (auto &ghost : m_ghosts)
	{
		ghost.frames.clear();
		ghost.skinning = {};
	}
	requestRender();
}
QString ModelUvView::healthLegend() const
{
	if (m_overlay == ModelUvHealthOverlay::None)
		return {};
	if (!m_health)
		return QCoreApplication::translate("SlopStudioModelUvView", "Measuring UV health…");
	const int count = int(m_health->faces(modelUvHealthOverlayMask(m_overlay)).size());
	switch (m_overlay)
	{
	case ModelUvHealthOverlay::Stretch:
		return QCoreApplication::translate("SlopStudioModelUvView", "Dotted faces stretch texels beyond a factor of %1: %Ln faces.", nullptr, count)
			.arg(localeNumber(m_health->stretchLimit, 3));
	case ModelUvHealthOverlay::Overlaps:
		return QCoreApplication::translate("SlopStudioModelUvView", "Cross-hatched faces overlap other faces: %Ln faces.", nullptr, count);
	case ModelUvHealthOverlay::Flipped:
		return QCoreApplication::translate("SlopStudioModelUvView", "Horizontally hatched faces are flipped against their island: %Ln faces.",
										   nullptr, count);
	case ModelUvHealthOverlay::OutsideTile:
		return QCoreApplication::translate("SlopStudioModelUvView",
										   "Vertically hatched faces leave the dashed 0–1 tile that MDL and MD2 require: %Ln faces.", nullptr,
										   count);
	case ModelUvHealthOverlay::None:
		break;
	}
	return {};
}
void ModelUvView::requestRender(bool retire)
{
	if (!m_hasSource)
	{
		return;
	}
	++m_revision;
	m_dirty = true;
	m_error.clear();
	if (retire)
	{
		++m_generation;
		if (m_work)
		{
			m_work->cancelled.store(true);
		}
		clear();
	}
	announce();
	update();
	QTimer::singleShot(0, this, &ModelUvView::startRender);
}
void ModelUvView::startRender()
{
	if (m_thread || !m_dirty || !m_hasSource || width() < 1 || height() < 1)
	{
		return;
	}
	auto work = std::make_shared<Work>();
	work->revision = m_revision;
	work->generation = m_generation;
	auto &request = work->request;
	request.surface = m_surface;
	request.selection = m_selection;
	request.texture = m_texture;
	request.topology = m_topology;
	request.logicalSize = size();
	request.pixelRatio = devicePixelRatioF();
	request.camera = m_camera;
	request.fit = m_fit;
	request.moving = m_moving;
	request.moveOffset = m_delta;
	request.moveTransform = m_modal == ModelUvModal::None ? QTransform() : modalTransform();
	request.showVertices = m_mode == 1;
	request.background = palette().color(QPalette::Base);
	request.foreground = palette().color(QPalette::Text);
	request.accent = palette().color(QPalette::Highlight);
	request.ghosts = m_ghosts;
	work->overlay = m_overlay;
	if (m_overlay != ModelUvHealthOverlay::None && m_healthPositions.size() == m_surface.vertexCount)
	{
		work->positions = m_healthPositions;
		work->healthOptions = m_healthOptions;
		request.overlayMask = modelUvHealthOverlayMask(m_overlay);
		request.overlayPattern = m_overlay == ModelUvHealthOverlay::Stretch		? Qt::Dense6Pattern
								 : m_overlay == ModelUvHealthOverlay::Overlaps	? Qt::DiagCrossPattern
								 : m_overlay == ModelUvHealthOverlay::Flipped	? Qt::HorPattern
																				: Qt::VerPattern;
		// A fixed warning orange keeps contrast on dark, light and textured
		// backgrounds; the pattern and the legend carry the meaning.
		request.overlayColour = QColor(255, 128, 0);
		request.showTile = m_overlay == ModelUvHealthOverlay::OutsideTile;
		work->healthSource = {m_surface.triangles, m_surface.texCoords, m_surface.uvSeams, m_surface.vertexCount, m_healthPositions, m_healthOptions};
		if (m_health && m_healthSource.sameAs(work->healthSource))
		{
			work->reusedHealth = m_health;
			request.faceOverlay = m_health->faceFlags;
		}
	}
	m_dirty = false;
	m_work = work;
	auto *thread = QThread::create(
		[work]
		{
			try
			{
				ModelWorkControl control;
				control.cancelled = [work] { return work->cancelled.load(); };
				if (work->request.overlayMask && !work->reusedHealth)
				{
					// Health runs beside the raster on this worker, measured
					// against the reference pose the editor supplied.
					auto surface = work->request.surface;
					ModelFrameGeometry pose;
					pose.positions = work->positions;
					surface.frames = {pose};
					auto options = work->healthOptions;
					options.referenceFrame = 0;
					auto health = std::make_shared<ModelUvHealthReport>();
					QString problem;
					if (inspectModelUvSurfaceHealth(surface, options, health.get(), &problem, control))
					{
						work->request.faceOverlay = health->faceFlags;
						work->health = std::move(health);
					}
					else if (work->cancelled.load())
					{
						return;
					}
					else
					{
						work->request.overlayMask = 0;
					}
				}
				work->success = renderModelUv(work->request, &work->result, &work->error, control);
			}
			catch (const std::bad_alloc &)
			{
				work->error = QCoreApplication::translate("SlopStudioModelUvView", "Unable to allocate the UV preview. Reduce its size.");
			}
		});
	thread->setParent(this);
	m_thread = thread;
	connect(thread, &QThread::finished, this,
			[this, thread, work]
			{
				m_thread = nullptr;
				m_work.reset();
				if (work->generation == m_generation && !work->cancelled.load())
				{
					if (work->success)
					{
						m_topology = work->result.topology;
						m_health = work->overlay != m_overlay ? nullptr
								   : work->reusedHealth		  ? work->reusedHealth
															  : std::shared_ptr<const ModelUvHealthReport>(work->health);
						m_healthSource = m_health ? work->healthSource : HealthSource{};
						setPixmap(QPixmap::fromImage(work->result.image));
						if (work->revision == m_revision)
						{
							m_camera = work->result.camera;
							m_fit = ModelUvFit::None;
							m_selectionBounds = work->result.selectionBounds;
							m_hasSelection = work->result.hasSelection;
						}
					}
					else
					{
						m_error = work->error.isEmpty()
									  ? QCoreApplication::translate("SlopStudioModelUvView", "Unable to render this UV layout.")
									  : work->error;
						clear();
					}
					m_dirty = work->revision != m_revision;
				}
				thread->deleteLater();
				announce();
				update();
				Q_EMIT renderCompleted();
				if (m_dirty)
				{
					QTimer::singleShot(0, this, &ModelUvView::startRender);
				}
			});
	thread->start();
	announce();
}
bool ModelUvView::isRendering() const { return m_thread || m_dirty; }
const ModelUvTopology *ModelUvView::topology() const { return m_topology.get(); }
QString ModelUvView::summary() const
{
	if (!m_error.isEmpty())
	{
		return m_error;
	}
	if (!m_hasSource)
	{
		return QCoreApplication::translate("SlopStudioModelUvView", "No UV layout is open.");
	}
	QString text =
		QCoreApplication::translate(
			"SlopStudioModelUvView",
			"UV layout for %1. Islands: %2; marked seams: %3. Dotted edges mark seams; hatching, dashed edges and square points show "
			"selection. Middle-drag or the arrow keys pan (Shift+arrows in small steps), the wheel or + and - zoom, F frames the "
			"selection, Home frames all UVs. Drag the centre square to move UVs; Escape cancels. Numeric UV controls are in Surface.")
			.arg(m_surface.name)
			.arg(m_topology ? m_topology->islands.size() : 0)
			.arg(m_surface.uvSeams.size());
	if (m_overlay != ModelUvHealthOverlay::None)
	{
		text += QLatin1Char(' ') + healthLegend();
	}
	if (isRendering())
	{
		text += QLatin1Char(' ') + QCoreApplication::translate("SlopStudioModelUvView", "Updating UV layout…");
	}
	if (m_modal != ModelUvModal::None)
	{
		text += QLatin1Char(' ') + modalSummary();
	}
	else if (m_moving)
	{
		text += QLatin1Char(' ') + QCoreApplication::translate("SlopStudioModelUvView", "UV move preview: U %1, V %2.")
									   .arg(localeNumber(m_delta.u, 7))
									   .arg(localeNumber(m_delta.v, 7));
	}
	return text;
}
void ModelUvView::announce() { setAccessibleDescription(summary()); }
void ModelUvView::frameAll()
{
	finishMove(false);
	m_fit = ModelUvFit::All;
	m_resizeFit = m_fit;
	requestRender();
}
void ModelUvView::frameSelection()
{
	finishMove(false);
	m_fit = ModelUvFit::Selection;
	m_resizeFit = m_fit;
	requestRender();
}
void ModelUvView::panView(QPointF delta)
{
	if (!finite(delta) || !m_topology || m_fit != ModelUvFit::None)
	{
		return;
	}
	finishMove(false);
	m_resizeFit = ModelUvFit::None;
	m_camera = QTransform(m_camera.m11(), 0, 0, m_camera.m22(), std::clamp(m_camera.dx() + delta.x(), -1e12, 1e12),
						  std::clamp(m_camera.dy() + delta.y(), -1e12, 1e12));
	requestRender();
}
void ModelUvView::zoomAt(QPointF point, double factor)
{
	if (!finite(point) || !std::isfinite(factor) || factor <= 0 || !m_topology || m_fit != ModelUvFit::None)
	{
		return;
	}
	factor = std::clamp(factor, 0.1, 10.0);
	const double scale = std::clamp(m_camera.m22() * factor, 0.00001, 1000000.0);
	factor = scale / m_camera.m22();
	// At the zoom limit nothing changes, so nothing needs drawing again.
	if (!std::isfinite(factor) || factor == 1.0)
	{
		return;
	}
	finishMove(false);
	m_resizeFit = ModelUvFit::None;
	m_camera = QTransform(m_camera.m11() * factor, 0, 0, scale, point.x() + (m_camera.dx() - point.x()) * factor,
						  point.y() + (m_camera.dy() - point.y()) * factor);
	requestRender();
}
QPointF ModelUvView::uvToScreen(ModelTexCoord uv) const { return m_camera.map(QPointF(uv.u, uv.v)); }
ModelUvHit ModelUvView::hitAt(QPointF point, double tolerance) const
{
	// A render in flight (a pan, zoom or selection) keeps picking: setSurface
	// drops m_topology whenever the source's topology changes, so a topology
	// still held matches m_surface.
	if (!finite(point) || !std::isfinite(tolerance) || tolerance < 0 || tolerance > 64 || !rect().contains(point.toPoint()) || m_moving ||
		!m_topology)
	{
		return {};
	}
	ModelUvHit hit;
	double distance = tolerance * tolerance;
	if (m_mode == 1)
	{
		for (int vertex = 0; vertex < m_surface.vertexCount; ++vertex)
		{
			const double d = squared(uvToScreen(m_surface.texCoords[vertex]) - point);
			if (d < distance || (d == distance && hit.kind < 0))
			{
				distance = d;
				hit = {1, vertex, -1};
			}
		}
	}
	else if (m_mode == 2)
	{
		for (const auto &edge : m_topology->edges)
		{
			const auto a = uvToScreen(m_surface.texCoords[edge.vertices.first]), b = uvToScreen(m_surface.texCoords[edge.vertices.second]);
			const auto delta = b - a;
			const double length = squared(delta),
						 t = length > 1e-20 ? std::clamp(QPointF::dotProduct(point - a, delta) / length, 0.0, 1.0) : 0;
			const double d = squared(a + delta * t - point);
			if (d < distance || (d == distance && hit.kind < 0))
			{
				distance = d;
				hit = {2, edge.vertices.first, edge.vertices.second};
			}
		}
	}
	else
	{
		const auto uv = m_camera.inverted().map(point);
		const double px = uv.x(), py = uv.y();
		for (int face = m_surface.triangles.size() - 1; face >= 0; --face)
		{
			const auto t = m_surface.triangles[face];
			const auto a = m_surface.texCoords[t.a], b = m_surface.texCoords[t.b], c = m_surface.texCoords[t.c];
			const double d1 = (double(b.u) - a.u) * (py - a.v) - (double(b.v) - a.v) * (px - a.u);
			const double d2 = (double(c.u) - b.u) * (py - b.v) - (double(c.v) - b.v) * (px - b.u);
			const double d3 = (double(a.u) - c.u) * (py - c.v) - (double(a.v) - c.v) * (px - c.u);
			const bool hasNeg = (d1 < 0) || (d2 < 0) || (d3 < 0);
			const bool hasPos = (d1 > 0) || (d2 > 0) || (d3 > 0);
			if (!(hasNeg && hasPos) && (d1 != 0 || d2 != 0 || d3 != 0))
			{
				return {m_mode, face, -1};
			}
		}
	}
	return hit;
}
QPointF ModelUvView::moveHandle() const
{
	if (!m_moveEnabled || !m_topology || m_fit != ModelUvFit::None)
	{
		return unavailable();
	}
	if (!m_hasSelection)
	{
		return unavailable();
	}
	const auto point = m_camera.map(m_selectionBounds.center() + QPointF(m_delta.u, m_delta.v));
	return rect().contains(point.toPoint()) ? point : unavailable();
}
bool ModelUvView::beginMove(QPointF point)
{
	const auto handle = moveHandle();
	if (!finite(point) || !finite(handle) || isRendering() || m_moving || squared(handle - point) > 100)
	{
		return false;
	}
	m_moving = true;
	m_travelled = false;
	m_press = point;
	m_delta = {};
	announce();
	update();
	Q_EMIT moveActiveChanged(true);
	return true;
}
bool ModelUvView::updateMove(QPointF point)
{
	if (!m_moving || !finite(point))
	{
		return false;
	}
	if (!m_travelled && std::sqrt(squared(point - m_press)) < QApplication::startDragDistance())
	{
		return true;
	}
	const auto inverse = m_camera.inverted();
	const auto delta = inverse.map(point) - inverse.map(m_press);
	ModelVec3 snapped;
	if (!snapModelTranslation({float(delta.x()), float(delta.y()), 0}, m_grid, &snapped))
	{
		return false;
	}
	m_travelled = true;
	if (m_delta.u == snapped.x && m_delta.v == snapped.y)
	{
		return true;
	}
	m_delta = {snapped.x, snapped.y};
	requestRender();
	Q_EMIT movePreviewChanged(snapped.x, snapped.y);
	return true;
}
void ModelUvView::finishMove(bool commit)
{
	if (m_modal != ModelUvModal::None)
	{
		finishModal(commit);
		return;
	}
	if (!m_moving)
	{
		return;
	}
	const auto delta = m_delta;
	const bool previewed = m_travelled;
	m_moving = false;
	m_travelled = false;
	m_delta = {};
	m_button = Qt::NoButton;
	unsetCursor();
	// A cancelled preview must not stay on show, so its image is retired at
	// once. A move that never travelled showed no preview, and a committed one
	// showed the layout the edit is about to make: there the last image stays
	// until the next one is ready, and only a preview still being drawn is
	// dropped.
	const bool cancelledPreview = previewed && !(commit && (delta.u != 0 || delta.v != 0));
	if (previewed && !cancelledPreview)
	{
		++m_generation;
		if (m_work)
		{
			m_work->cancelled.store(true);
		}
	}
	requestRender(cancelledPreview);
	Q_EMIT moveActiveChanged(false);
	if (commit && (delta.u != 0 || delta.v != 0))
	{
		Q_EMIT moveRequested(delta.u, delta.v);
	}
}
void ModelUvView::setModalKeys(const QList<QKeySequence> &scale, const QList<QKeySequence> &rotate)
{
	m_scaleKeys = scale;
	m_rotateKeys = rotate;
}
ModelUvModal ModelUvView::modalKey(const QKeyEvent *event) const
{
	const QKeySequence pressed(QKeyCombination(event->modifiers() & ~Qt::KeypadModifier, Qt::Key(event->key())));
	for (const auto &key : m_scaleKeys)
		if (key.count() == 1 && key == pressed)
			return ModelUvModal::Scale;
	for (const auto &key : m_rotateKeys)
		if (key.count() == 1 && key == pressed)
			return ModelUvModal::Rotate;
	return ModelUvModal::None;
}
bool ModelUvView::beginModal(ModelUvModal mode, QPointF pointer)
{
	if (mode == ModelUvModal::None || m_moving || !m_moveEnabled || !m_topology || !m_hasSelection || isRendering() || !finite(pointer))
		return false;
	m_modal = mode;
	m_modalPivot = {float(m_selectionBounds.center().x()), float(m_selectionBounds.center().y())};
	const auto pivot = uvToScreen(m_modalPivot);
	// A press on the pivot itself has no direction; start a step to the side.
	m_modalPress = squared(pointer - pivot) < 64 ? pivot + QPointF(64, 0) : pointer;
	m_modalValue = mode == ModelUvModal::Scale ? 1 : 0;
	m_modalTyped.clear();
	m_modalAxis = -1;
	m_moving = true;
	m_travelled = false;
	m_delta = {};
	requestRender();
	Q_EMIT moveActiveChanged(true);
	Q_EMIT modalPreviewChanged(modalSummary());
	announce();
	return true;
}
bool ModelUvView::updateModal(QPointF pointer, bool snap)
{
	if (m_modal == ModelUvModal::None || !finite(pointer) || !m_modalTyped.isEmpty())
		return false;
	const auto pivot = uvToScreen(m_modalPivot);
	const auto from = m_modalPress - pivot, to = pointer - pivot;
	double value = 0;
	if (m_modal == ModelUvModal::Scale)
	{
		value = std::sqrt(squared(to) / std::max(1e-9, squared(from)));
		if (snap)
			value = std::round(value * 10) / 10;
	}
	else
	{
		value = (std::atan2(to.y(), to.x()) - std::atan2(from.y(), from.x())) * 180 / std::numbers::pi;
		while (value > 180)
			value -= 360;
		while (value <= -180)
			value += 360;
		if (snap)
			value = std::round(value / 15) * 15;
	}
	if (!std::isfinite(value) || value == m_modalValue)
		return true;
	m_modalValue = value;
	requestRender();
	Q_EMIT modalPreviewChanged(modalSummary());
	return true;
}
bool ModelUvView::typeModal(const QString &text)
{
	if (m_modal == ModelUvModal::None)
		return false;
	auto typed = m_modalTyped;
	for (const auto c : text)
	{
		if (c == QLatin1Char('\b'))
			typed.chop(1);
		else if (c.isDigit() || c == QLatin1Char('.') || (c == QLatin1Char('-') && typed.isEmpty()))
			typed.append(c);
		else
			return false;
	}
	m_modalTyped = typed;
	bool ok = false;
	const double value = typed.toDouble(&ok);
	if (ok && std::isfinite(value) && (m_modal == ModelUvModal::Rotate || std::abs(value) >= 1e-6))
		m_modalValue = value;
	else if (typed.isEmpty())
		m_modalValue = m_modal == ModelUvModal::Scale ? 1 : 0;
	requestRender();
	Q_EMIT modalPreviewChanged(modalSummary());
	announce();
	return true;
}
void ModelUvView::constrainModal(int axis)
{
	if (m_modal != ModelUvModal::Scale || axis < -1 || axis > 1)
		return;
	m_modalAxis = m_modalAxis == axis ? -1 : axis;
	requestRender();
	Q_EMIT modalPreviewChanged(modalSummary());
	announce();
}
QTransform ModelUvView::modalTransform() const
{
	const double su = m_modal == ModelUvModal::Scale && m_modalAxis != 1 ? m_modalValue : 1;
	const double sv = m_modal == ModelUvModal::Scale && m_modalAxis != 0 ? m_modalValue : 1;
	const double rotation = m_modal == ModelUvModal::Rotate ? m_modalValue : 0;
	// p + R(S(x - p)), the document's own UV transform order.
	return QTransform().translate(m_modalPivot.u, m_modalPivot.v).rotate(rotation).scale(su, sv).translate(-m_modalPivot.u, -m_modalPivot.v);
}
QString ModelUvView::modalSummary() const
{
	if (m_modal == ModelUvModal::None)
		return {};
	if (m_modal == ModelUvModal::Rotate)
		return QCoreApplication::translate("SlopStudioModelUvView",
										   "UV rotate preview: %1 degrees. Type a value or move the pointer; Enter applies, Escape cancels.")
			.arg(localeNumber(m_modalValue, 6));
	const auto value = localeNumber(m_modalValue, 6);
	if (m_modalAxis == 0)
		return QCoreApplication::translate("SlopStudioModelUvView", "UV scale preview: U × %1. Type a value or move the pointer; Y frees V; "
																	"Enter applies, Escape cancels.")
			.arg(value);
	if (m_modalAxis == 1)
		return QCoreApplication::translate("SlopStudioModelUvView", "UV scale preview: V × %1. Type a value or move the pointer; X frees U; "
																	"Enter applies, Escape cancels.")
			.arg(value);
	return QCoreApplication::translate("SlopStudioModelUvView", "UV scale preview: × %1. Type a value or move the pointer; X or Y limits it "
																"to one axis; Enter applies, Escape cancels.")
		.arg(value);
}
void ModelUvView::finishModal(bool commit)
{
	if (m_modal == ModelUvModal::None)
		return;
	const auto mode = m_modal;
	const double value = m_modalValue;
	const int axis = m_modalAxis;
	const auto pivot = m_modalPivot;
	m_modal = ModelUvModal::None;
	m_modalTyped.clear();
	m_moving = false;
	m_travelled = false;
	m_delta = {};
	m_button = Qt::NoButton;
	unsetCursor();
	// As finishMove(): a cancelled preview is retired at once; an applied one
	// keeps its image, and only a preview still being drawn is dropped.
	const bool applies = commit && ((mode == ModelUvModal::Rotate && value != 0) ||
									(mode == ModelUvModal::Scale && value != 1 && std::abs(value) >= 1e-6));
	if (applies)
	{
		++m_generation;
		if (m_work)
		{
			m_work->cancelled.store(true);
		}
	}
	requestRender(!applies);
	Q_EMIT moveActiveChanged(false);
	announce();
	if (!commit)
		return;
	if (mode == ModelUvModal::Rotate && value != 0)
		Q_EMIT transformRequested(1, 1, value, pivot.u, pivot.v);
	if (mode == ModelUvModal::Scale && value != 1 && std::abs(value) >= 1e-6)
		Q_EMIT transformRequested(axis == 1 ? 1 : value, axis == 0 ? 1 : value, 0, pivot.u, pivot.v);
}
bool ModelUvView::moving() const { return m_moving; }
ModelTexCoord ModelUvView::moveDelta() const { return m_delta; }
void ModelUvView::paintEvent(QPaintEvent *event)
{
	QLabel::paintEvent(event);
	QPainter painter(this);
	const auto handle = moveHandle();
	if (finite(handle))
	{
		painter.setPen(QPen(Qt::black, 3));
		painter.setBrush(palette().highlight());
		painter.drawRect(QRectF(handle.x() - 5, handle.y() - 5, 10, 10));
		painter.setPen(Qt::white);
		painter.drawLine(handle + QPointF(-3, 0), handle + QPointF(3, 0));
		painter.drawLine(handle + QPointF(0, -3), handle + QPointF(0, 3));
	}
	const QString status = !m_error.isEmpty() ? m_error
						   : isRendering()	  ? QCoreApplication::translate("SlopStudioModelUvView", "Updating UV layout…")
						   : m_topology		  ? QCoreApplication::translate("SlopStudioModelUvView", "Islands: %1 · Seams: %2")
											  .arg(m_topology->islands.size())
											  .arg(m_surface.uvSeams.size())
										: QString();
	const QString legend = m_error.isEmpty() && !isRendering() ? healthLegend() : QString();
	if (!status.isEmpty() || !legend.isEmpty())
	{
		const QString chip = legend.isEmpty() ? status : status.isEmpty() ? legend : status + QLatin1Char('\n') + legend;
		const QRectF box = QRectF(rect()).adjusted(8, 8, -8, -8);
		const auto textBox = painter.boundingRect(box, Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, chip).adjusted(-3, -2, 3, 2);
		painter.fillRect(textBox, palette().base());
		painter.setPen(palette().text().color());
		painter.drawText(box, Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, chip);
	}
	if (hasFocus())
	{
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(palette().highlight(), 2, Qt::DashLine));
		painter.drawRect(rect().adjusted(1, 1, -2, -2));
	}
}
void ModelUvView::resizeEvent(QResizeEvent *event)
{
	finishMove(false);
	if (m_resizeFit != ModelUvFit::None)
	{
		m_fit = m_resizeFit;
	}
	else if (event->oldSize().isValid())
	{
		const auto delta = (QSizeF(event->size()) - QSizeF(event->oldSize())) / 2;
		m_camera = QTransform(m_camera.m11(), 0, 0, m_camera.m22(), m_camera.dx() + delta.width(), m_camera.dy() + delta.height());
	}
	QLabel::resizeEvent(event);
	requestRender();
}
void ModelUvView::changeEvent(QEvent *event)
{
	QLabel::changeEvent(event);
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
	{
		requestRender();
	}
}
void ModelUvView::mousePressEvent(QMouseEvent *event)
{
	if (m_modal != ModelUvModal::None)
	{
		finishModal(event->button() == Qt::LeftButton);
		event->accept();
		return;
	}
	m_press = m_last = event->position();
	m_button = event->button();
	if (m_button == Qt::LeftButton && event->modifiers() == Qt::NoModifier && beginMove(m_press))
	{
		setCursor(Qt::SizeAllCursor);
		event->accept();
		return;
	}
	if (m_button == Qt::MiddleButton)
	{
		setCursor(Qt::ClosedHandCursor);
		event->accept();
		return;
	}
	QLabel::mousePressEvent(event);
}
void ModelUvView::mouseMoveEvent(QMouseEvent *event)
{
	if (m_modal != ModelUvModal::None)
	{
		updateModal(event->position(), event->modifiers().testFlag(Qt::ControlModifier));
		event->accept();
		return;
	}
	if (m_moving)
	{
		updateMove(event->position());
		event->accept();
		return;
	}
	if (m_button == Qt::MiddleButton)
	{
		panView(event->position() - m_last);
		m_last = event->position();
		event->accept();
		return;
	}
	QLabel::mouseMoveEvent(event);
}
void ModelUvView::mouseReleaseEvent(QMouseEvent *event)
{
	if (m_moving && event->button() == Qt::LeftButton)
	{
		updateMove(event->position());
		finishMove(true);
		event->accept();
		return;
	}
	if (event->button() == Qt::LeftButton && m_button == Qt::LeftButton &&
		std::sqrt(squared(event->position() - m_press)) < QApplication::startDragDistance())
	{
		const auto hit = hitAt(event->position());
		if (hit.kind >= 0)
		{
			Q_EMIT componentPicked(hit.kind, hit.a, hit.b, event->modifiers().testFlag(Qt::ControlModifier));
		}
	}
	m_button = Qt::NoButton;
	unsetCursor();
	QLabel::mouseReleaseEvent(event);
}
void ModelUvView::wheelEvent(QWheelEvent *event)
{
	// A sideways wheel or touchpad swipe says nothing about zoom.
	if (event->angleDelta().y() == 0)
	{
		event->ignore();
		return;
	}
	if (!m_moving)
	{
		zoomAt(event->position(), std::pow(1.2, event->angleDelta().y() / 120.0));
	}
	event->accept();
}
void ModelUvView::keyPressEvent(QKeyEvent *event)
{
	if (m_modal != ModelUvModal::None)
	{
		const int key = event->key();
		if (key == Qt::Key_Escape)
			finishModal(false);
		else if (key == Qt::Key_Return || key == Qt::Key_Enter)
			finishModal(true);
		else if (key == Qt::Key_Backspace)
			typeModal(QStringLiteral("\b"));
		else if (key == Qt::Key_X || key == Qt::Key_U)
			constrainModal(0);
		else if (key == Qt::Key_Y || key == Qt::Key_V)
			constrainModal(1);
		else if (!event->text().isEmpty())
			typeModal(event->text());
		event->accept();
		return;
	}
	if (!m_moving)
	{
		const auto mode = modalKey(event);
		if (mode != ModelUvModal::None)
		{
			auto pointer = mapFromGlobal(QCursor::pos()).toPointF();
			if (!rect().contains(pointer.toPoint()))
				pointer = QPointF(width() / 2.0, height() / 2.0);
			beginModal(mode, pointer);
			event->accept();
			return;
		}
	}
	if (m_moving)
	{
		if (event->key() == Qt::Key_Escape)
		{
			finishMove(false);
		}
		event->accept();
		return;
	}
	if (event->modifiers() == Qt::NoModifier && event->key() == Qt::Key_F)
	{
		frameSelection();
		event->accept();
		return;
	}
	if (event->modifiers() == Qt::NoModifier && event->key() == Qt::Key_Home)
	{
		frameAll();
		event->accept();
		return;
	}
	// The same camera the middle drag and the wheel move, without a pointer.
	switch (cameraKey(event))
	{
	case CameraKey::Pan:
	{
		const double step = event->modifiers().testFlag(Qt::ShiftModifier) ? kFineKeyPan : kKeyPan;
		const int key = event->key();
		panView(QPointF(key == Qt::Key_Left ? step : key == Qt::Key_Right ? -step : 0, key == Qt::Key_Up ? step : key == Qt::Key_Down ? -step : 0));
		event->accept();
		return;
	}
	case CameraKey::ZoomIn:
	case CameraKey::ZoomOut:
		zoomAt(QPointF(width() / 2.0, height() / 2.0), cameraKey(event) == CameraKey::ZoomIn ? kKeyZoom : 1 / kKeyZoom);
		event->accept();
		return;
	case CameraKey::None:
		break;
	}
	QLabel::keyPressEvent(event);
}
void ModelUvView::focusOutEvent(QFocusEvent *event)
{
	finishMove(false);
	m_button = Qt::NoButton;
	unsetCursor();
	QLabel::focusOutEvent(event);
}
bool ModelUvView::event(QEvent *event)
{
	if (event->type() == QEvent::ShortcutOverride)
	{
		const auto *key = static_cast<QKeyEvent *>(event);
		if (m_modal != ModelUvModal::None || (!m_moving && modalKey(key) != ModelUvModal::None) || (m_moving && key->key() == Qt::Key_Escape) ||
			(key->modifiers() == Qt::NoModifier && (key->key() == Qt::Key_F || key->key() == Qt::Key_Home)) || cameraKey(key) != CameraKey::None)
		{
			event->accept();
			return true;
		}
	}
	return QLabel::event(event);
}
} // namespace slopstudio
