#include "app/fx_preview_view.h"

#include "app/material_tasks.h"
#include "app/studio_theme.h"
#include "core/render_device.h"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace slopstudio {

namespace {

constexpr int kTickIntervalMs = 16; // ~60 FPS real-time playback

double wrapDegrees(double degrees)
{
	double wrapped = std::fmod(degrees, 360.0);
	if (wrapped < 0.0) {
		wrapped += 360.0;
	}
	return wrapped;
}

void fxCameraPanBasis(double yawDeg, double pitchDeg, QVector3D* outRight, QVector3D* outUp)
{
	const double yawRad = yawDeg * std::numbers::pi / 180.0;
	const double pitchRad = std::clamp(pitchDeg, -85.0, 85.0) * std::numbers::pi / 180.0;
	// Matches buildCanonicalViewProjection() in core/fx_render.cpp:
	// eye - target = dist * (cos(p)*sin(y), -cos(p)*cos(y), sin(p))
	// right = (cos(y), sin(y), 0)
	// up = right x fwd = (-sin(y)*sin(p), cos(y)*sin(p), cos(p))
	*outRight = QVector3D(static_cast<float>(std::cos(yawRad)), static_cast<float>(std::sin(yawRad)), 0.0f);
	*outUp = QVector3D(static_cast<float>(-std::sin(yawRad) * std::sin(pitchRad)),
		static_cast<float>(std::cos(yawRad) * std::sin(pitchRad)),
		static_cast<float>(std::cos(pitchRad)));
}

} // namespace

FxPreviewView::FxPreviewView(QWidget* parent)
	: QWidget(parent)
	, m_mouseGrab(this)
{
	setObjectName(QStringLiteral("fxPreview3D"));
	setAccessibleName(tr("3D effects preview"));
	setToolTip(tr("Drag to orbit, Shift+drag or middle-drag to pan, wheel to zoom, double-click to reset. "
				  "Space plays or pauses; comma and full stop step time."));
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setMinimumSize(260, 230);
	setAttribute(Qt::WA_OpaquePaintEvent, true);

	m_options.yaw = 38.0;
	m_options.pitch = 19.0;
	m_options.distance = 120.0;
	m_options.target = {0.0f, 0.0f, 20.0f};
	m_options.backdrop = FxStageBackdrop::GridFloor;
	m_options.showGrid = true;
	m_options.showBounds = false;
	m_options.showEmitterGizmo = true;

	m_lane = new MaterialTaskLane(this);
	m_timer = new QTimer(this);
	m_timer->setTimerType(Qt::PreciseTimer);
	m_timer->setInterval(kTickIntervalMs);
	connect(m_timer, &QTimer::timeout, this, &FxPreviewView::tick);

	refreshAccessibleDescription();
}

FxPreviewView::~FxPreviewView()
{
	cancelInteraction();
	if (m_lane) {
		m_lane->cancel();
	}
}

void FxPreviewView::setEffect(const FxDefinition& definition, std::shared_ptr<const FxAssetBundle> assets,
	std::function<const FxDefinition*(const QString&)> subEffectResolver)
{
	const bool changedEffect = !m_hasEffect || m_definition.name != definition.name || m_definition.system != definition.system;
	m_definition = definition;
	m_assets = std::move(assets);
	m_subResolver = std::move(subEffectResolver);
	m_hasEffect = true;
	m_message.clear();
	if (changedEffect) {
		m_time = 0.0;
		m_clockBase = 0.0;
		m_options.soloStage = -1;
		m_options.mutedStages.clear();
		if (!m_reducedMotion && isVisible()) {
			m_playing = true;
			restartClock();
			m_timer->start();
			Q_EMIT playingChanged(true);
		}
	}
	refreshAccessibleDescription();
	requestRender(true);
}

void FxPreviewView::clearEffect(const QString& message)
{
	m_hasEffect = false;
	m_message = message;
	m_playing = false;
	m_timer->stop();
	if (m_lane) {
		m_lane->cancel();
	}
	m_image = QImage();
	m_result = FxRenderResult();
	Q_EMIT playingChanged(false);
	refreshAccessibleDescription();
	update();
}

void FxPreviewView::setPlaying(bool playing)
{
	if (!m_hasEffect) {
		playing = false;
	}
	if (m_playing == playing) {
		return;
	}
	m_playing = playing;
	if (m_playing) {
		restartClock();
		if (isVisible()) {
			m_timer->start();
		}
	} else {
		m_time = time();
		m_timer->stop();
		requestRender(true);
	}
	Q_EMIT playingChanged(m_playing);
	update();
}

void FxPreviewView::setLoop(bool loop)
{
	if (m_loop == loop) {
		return;
	}
	m_loop = loop;
	m_options.loop = loop;
	requestRender(true);
}

void FxPreviewView::setTime(double seconds)
{
	const double cycle = m_hasEffect ? m_definition.estimatedCycleSeconds() : 2.0;
	double clamped = std::max(0.0, seconds);
	if (m_loop && cycle > 0.01) {
		clamped = std::fmod(clamped, cycle);
	} else {
		clamped = std::min(clamped, cycle);
	}
	m_time = clamped;
	restartClock();
	Q_EMIT timeChanged(m_time);
	if (m_hasEffect) {
		requestRender(true);
	}
}

double FxPreviewView::time() const
{
	if (!m_playing || !m_clock.isValid()) {
		return m_time;
	}
	const double elapsed = static_cast<double>(m_clock.nsecsElapsed()) * 1.0e-9 * m_speed;
	const double raw = m_clockBase + elapsed;
	const double cycle = m_hasEffect ? m_definition.estimatedCycleSeconds() : 2.0;
	if (m_loop && cycle > 0.01) {
		return std::fmod(std::max(0.0, raw), cycle);
	}
	return std::clamp(raw, 0.0, cycle);
}

void FxPreviewView::setSpeed(double speed)
{
	const double clamped = std::clamp(speed, 0.05, 4.0);
	if (std::abs(m_speed - clamped) < 1e-4) {
		return;
	}
	m_time = time();
	m_speed = clamped;
	restartClock();
}

void FxPreviewView::restart()
{
	m_time = 0.0;
	restartClock();
	Q_EMIT timeChanged(0.0);
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::stepTime(double deltaSeconds)
{
	setPlaying(false);
	setTime(m_time + deltaSeconds);
}

void FxPreviewView::setEmitterMotion(FxEmitterMotion motion)
{
	if (m_options.motion == motion) {
		return;
	}
	m_options.motion = motion;
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::setBackdrop(FxStageBackdrop backdrop)
{
	if (m_options.backdrop == backdrop) {
		return;
	}
	m_options.backdrop = backdrop;
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::setShowGrid(bool show)
{
	if (m_options.showGrid == show) {
		return;
	}
	m_options.showGrid = show;
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::setShowBounds(bool show)
{
	if (m_options.showBounds == show) {
		return;
	}
	m_options.showBounds = show;
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::setSoloStage(int stage)
{
	if (m_options.soloStage == stage) {
		return;
	}
	m_options.soloStage = stage;
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::setMutedStages(const QVector<bool>& muted)
{
	m_options.mutedStages = muted;
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::setReducedMotion(bool reduced)
{
	if (m_reducedMotion == reduced) {
		return;
	}
	m_reducedMotion = reduced;
	m_options.applyCameraShake = !reduced;
	if (reduced && m_playing) {
		setPlaying(false);
	}
}

void FxPreviewView::resetCamera()
{
	setCameraPreset(38.0, 19.0, 120.0, {0.0f, 0.0f, 20.0f});
}

void FxPreviewView::setCameraPreset(double yaw, double pitch, double distance, const QVector3D& target)
{
	m_options.yaw = yaw;
	m_options.pitch = std::clamp(pitch, -85.0, 85.0);
	m_options.distance = std::clamp(distance, 24.0, 1400.0);
	m_options.target = target;
	Q_EMIT cameraChanged();
	if (m_hasEffect) {
		requestRender(true);
	}
}

FxRenderOptions FxPreviewView::currentRenderOptions() const
{
	FxRenderOptions opts = m_options;
	opts.time = time();
	opts.loop = m_loop;
	opts.applyCameraShake = !m_reducedMotion;
	opts.resolveSubEffect = m_subResolver;
	const qreal dpr = devicePixelRatioF();
	opts.size = QSize(std::max(32, static_cast<int>(std::lround(width() * dpr))),
		std::max(32, static_cast<int>(std::lround(height() * dpr))));
	return opts;
}

bool FxPreviewView::renderPending() const
{
	return m_lane && m_lane->pending();
}

FxRenderResult FxPreviewView::renderNow(const QSize& size)
{
	if (!m_hasEffect) {
		return {};
	}
	FxRenderOptions opts = currentRenderOptions();
	if (size.isValid() && !size.isEmpty()) {
		opts.size = size;
	}
	FxRenderResult res = renderFxFrame(m_definition, m_assets.get(), opts);
	if (!res.image.isNull()) {
		m_image = res.image;
		m_result = res;
		update();
		Q_EMIT frameRendered();
	}
	return res;
}

void FxPreviewView::resetRendering()
{
	m_renderGeneration = 0;
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::restartClock()
{
	m_clockBase = m_time;
	m_clock.restart();
}

void FxPreviewView::tick()
{
	if (!m_hasEffect || !m_playing) {
		return;
	}
	const double now = time();
	m_time = now;
	Q_EMIT timeChanged(now);

	const double cycle = m_definition.estimatedCycleSeconds();
	if (!m_loop && now >= cycle - 1e-4) {
		setPlaying(false);
		return;
	}
	requestRender(false);
}

void FxPreviewView::requestRender(bool supersede)
{
	if (!m_hasEffect || !m_lane || width() < 8 || height() < 8) {
		m_dirty = true;
		return;
	}
	if (!isVisible()) {
		m_dirty = true;
		return;
	}
	m_dirty = false;
	FxRenderOptions opts = currentRenderOptions();
	if (m_playing && m_playScale < 0.99) {
		opts.size = QSize(std::max(64, static_cast<int>(std::lround(opts.size.width() * m_playScale))),
			std::max(48, static_cast<int>(std::lround(opts.size.height() * m_playScale))));
	}
	const FxDefinition defCopy = m_definition;
	const std::shared_ptr<const FxAssetBundle> assetsCopy = m_assets;
	m_renderGeneration = renderBackendGeneration();
	QPointer<FxPreviewView> self(this);

	m_lane->submit(
		[defCopy, assetsCopy, opts, self](const MaterialTaskLane::Cancelled& cancelled) -> std::function<void()> {
			FxRenderOptions runOpts = opts;
			runOpts.cancelFlag = MaterialTaskLane::currentStopFlag();
			FxRenderResult res = renderFxFrame(defCopy, assetsCopy.get(), runOpts, cancelled);
			if (res.cancelled) {
				return {};
			}
			return [self, res = std::move(res)]() mutable {
				if (!self) {
					return;
				}
				self->m_result = std::move(res);
				if (!self->m_result.image.isNull()) {
					self->m_image = self->m_result.image;
					if (self->m_playing) {
						if (self->m_result.milliseconds > 24.0) {
							self->m_playScale = std::max(0.55, self->m_playScale * 0.9);
						} else if (self->m_result.milliseconds < 10.0) {
							self->m_playScale = std::min(1.0, self->m_playScale + 0.05);
						}
					} else {
						self->m_playScale = 1.0;
					}
				}
				self->update();
				Q_EMIT self->frameRendered();
			};
		},
		supersede);
}

void FxPreviewView::paintEvent(QPaintEvent*)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
	const StudioThemeColors& colors = currentStudioTheme().colors;
	painter.fillRect(rect(), QColor(14, 16, 20));

	if (!m_hasEffect) {
		painter.setPen(colors.textMuted);
		painter.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap,
			m_message.isEmpty() ? tr("Select an effect or template to preview it in 3D.") : m_message);
		return;
	}

	if (!m_image.isNull()) {
		painter.drawImage(rect(), m_image);
	} else if (!m_result.error.isEmpty()) {
		painter.setPen(colors.warning);
		painter.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, m_result.error);
		return;
	}

	// Sleek translucent telemetry HUD overlay (top-left + bottom-right badges).
	QFont hudFont = font();
	hudFont.setPointSizeF(std::max(8.5, hudFont.pointSizeF() * 0.9));
	painter.setFont(hudFont);
	const QFontMetrics fm(hudFont);

	const auto drawPill = [&](const QPoint& pos, const QString& text, const QColor& accent, bool alignRight) {
		const int padX = 8;
		const int padY = 4;
		const QSize sz(fm.horizontalAdvance(text) + padX * 2, fm.height() + padY * 2);
		const int x = alignRight ? (pos.x() - sz.width()) : pos.x();
		const QRect r(x, pos.y(), sz.width(), sz.height());
		painter.setPen(QPen(accent.isValid() ? accent : colors.border, 1.0));
		painter.setBrush(QColor(12, 14, 18, 192));
		painter.drawRoundedRect(r, 5, 5);
		painter.setPen(colors.text);
		painter.drawText(r, Qt::AlignCenter, text);
		return r.width();
	};

	const FxFrameState& fs = m_result.frameState;
	QString stats = tr("%1 · %2 particles · %3/%4 stages")
						.arg(fxSystemShortTag(m_definition.system))
						.arg(fs.activeParticleCount)
						.arg(fs.activeStageCount)
						.arg(m_definition.stages.size());
	if (!fs.lights.isEmpty()) {
		stats += tr(" · %n light(s)", nullptr, static_cast<int>(fs.lights.size()));
	}
	if (!fs.activeSounds.isEmpty()) {
		stats += tr(" · Audio: %1").arg(fs.activeSounds.first().sound);
	}
	drawPill(QPoint(10, 10), stats, colors.accent, false);

	if (m_options.soloStage >= 0 && m_options.soloStage < m_definition.stages.size()) {
		drawPill(QPoint(width() - 10, 10),
			tr("Solo: %1").arg(m_definition.stages.at(m_options.soloStage).name), colors.warning, true);
	}

	if (!m_result.renderer.isEmpty()) {
		const QString perf = tr("%1 · %2 ms").arg(m_result.renderer).arg(QString::number(m_result.milliseconds, 'f', 1));
		drawPill(QPoint(width() - 10, height() - fm.height() - 18), perf, colors.border, true);
	}

	const QString camHint = tr("Drag: Orbit · Shift+Drag: Pan · Wheel: Zoom · Double-Click: Reset");
	if (width() > 460) {
		drawPill(QPoint(10, height() - fm.height() - 18), camHint, colors.border, false);
	}

	if (hasFocus()) {
		painter.setPen(QPen(colors.focus, 2.0));
		painter.setBrush(Qt::NoBrush);
		painter.drawRect(rect().adjusted(1, 1, -2, -2));
	}
}

void FxPreviewView::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	if (m_hasEffect) {
		requestRender(true);
	}
}

void FxPreviewView::showEvent(QShowEvent* event)
{
	QWidget::showEvent(event);
	if (m_hasEffect && (m_dirty || m_renderGeneration != renderBackendGeneration())) {
		requestRender(true);
	}
	if (m_playing && !m_timer->isActive()) {
		restartClock();
		m_timer->start();
	}
}

void FxPreviewView::hideEvent(QHideEvent* event)
{
	cancelInteraction();
	QWidget::hideEvent(event);
	m_timer->stop();
}

void FxPreviewView::focusOutEvent(QFocusEvent* event)
{
	cancelInteraction();
	QWidget::focusOutEvent(event);
}

bool FxPreviewView::event(QEvent* event)
{
	if (event->type() == QEvent::UngrabMouse) {
		if (!m_mouseGrab.isReleasingGrab()) {
			cancelInteraction();
		}
	} else if (event->type() == QEvent::WindowDeactivate
		|| (event->type() == QEvent::EnabledChange && !isEnabled())) {
		cancelInteraction();
	}
	return QWidget::event(event);
}

void FxPreviewView::cancelInteraction()
{
	const bool wasDragging = m_orbiting || m_panning || m_dragButton != Qt::NoButton || m_mouseGrab.active();
	m_orbiting = false;
	m_panning = false;
	m_dragButton = Qt::NoButton;
	m_mouseGrab.end(false);
	if (wasDragging) {
		unsetCursor();
	}
}

void FxPreviewView::mousePressEvent(QMouseEvent* event)
{
	setFocus(Qt::MouseFocusReason);
	if (m_dragButton != Qt::NoButton) {
		event->accept();
		return;
	}
	if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && (event->modifiers() & Qt::ShiftModifier))) {
		m_panning = true;
		m_orbiting = false;
		m_dragButton = event->button();
		setCursor(Qt::ClosedHandCursor);
		m_mouseGrab.beginContinuousDrag(event->position());
		event->accept();
		return;
	}
	if (event->button() == Qt::LeftButton) {
		m_orbiting = true;
		m_panning = false;
		m_dragButton = event->button();
		setCursor(Qt::SizeAllCursor);
		m_mouseGrab.beginContinuousDrag(event->position());
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

void FxPreviewView::mouseMoveEvent(QMouseEvent* event)
{
	if (m_orbiting || m_panning) {
		if (!event->buttons().testFlag(m_dragButton)) {
			cancelInteraction();
			requestRender(true);
			event->accept();
			return;
		}
		const QPointF delta = m_mouseGrab.consumeMove(event->position());
		if (delta.isNull()) {
			event->accept();
			return;
		}
		if (m_orbiting) {
			m_options.yaw = wrapDegrees(m_options.yaw - delta.x() * 0.45);
			m_options.pitch = std::clamp(m_options.pitch + delta.y() * 0.4, -85.0, 85.0);
		} else {
			QVector3D right;
			QVector3D up;
			fxCameraPanBasis(m_options.yaw, m_options.pitch, &right, &up);
			const double halfFovRad = std::clamp(m_options.fieldOfView, 15.0, 120.0) * std::numbers::pi / 360.0;
			const float scale = static_cast<float>(2.0 * m_options.distance * std::tan(halfFovRad) / std::max(1, height()));
			m_options.target += -right * static_cast<float>(delta.x() * scale) + up * static_cast<float>(delta.y() * scale);
		}
		Q_EMIT cameraChanged();
		requestRender(false);
		event->accept();
		return;
	}
	QWidget::mouseMoveEvent(event);
}

void FxPreviewView::mouseReleaseEvent(QMouseEvent* event)
{
	if ((m_orbiting || m_panning) && event->button() == m_dragButton) {
		cancelInteraction();
		requestRender(true);
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void FxPreviewView::mouseDoubleClickEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton) {
		resetCamera();
		event->accept();
		return;
	}
	QWidget::mouseDoubleClickEvent(event);
}

void FxPreviewView::wheelEvent(QWheelEvent* event)
{
	const int rawDelta = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
	const double steps = rawDelta / 120.0;
	if (std::abs(steps) > 1e-4) {
		m_options.distance = std::clamp(m_options.distance * std::pow(0.86, steps), 24.0, 1400.0);
		Q_EMIT cameraChanged();
		requestRender(true);
		event->accept();
		return;
	}
	QWidget::wheelEvent(event);
}

void FxPreviewView::keyPressEvent(QKeyEvent* event)
{
	const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
	const auto panBy = [&](double dx, double dy) {
		QVector3D right;
		QVector3D up;
		fxCameraPanBasis(m_options.yaw, m_options.pitch, &right, &up);
		const double halfFovRad = std::clamp(m_options.fieldOfView, 15.0, 120.0) * std::numbers::pi / 360.0;
		const float step = static_cast<float>(2.0 * m_options.distance * std::tan(halfFovRad) * 0.08);
		m_options.target += right * static_cast<float>(dx * step) + up * static_cast<float>(dy * step);
		Q_EMIT cameraChanged();
		requestRender(true);
	};
	switch (event->key()) {
	case Qt::Key_Space:
		setPlaying(!m_playing);
		event->accept();
		return;
	case Qt::Key_R:
	case Qt::Key_Home:
	case Qt::Key_0:
		resetCamera();
		event->accept();
		return;
	case Qt::Key_Left:
		if (shift) {
			panBy(-1.0, 0.0);
		} else {
			m_options.yaw = wrapDegrees(m_options.yaw - 10.0);
			Q_EMIT cameraChanged();
			requestRender(true);
		}
		event->accept();
		return;
	case Qt::Key_Right:
		if (shift) {
			panBy(1.0, 0.0);
		} else {
			m_options.yaw = wrapDegrees(m_options.yaw + 10.0);
			Q_EMIT cameraChanged();
			requestRender(true);
		}
		event->accept();
		return;
	case Qt::Key_Up:
		if (shift) {
			panBy(0.0, 1.0);
		} else {
			m_options.pitch = std::clamp(m_options.pitch + 8.0, -85.0, 85.0);
			Q_EMIT cameraChanged();
			requestRender(true);
		}
		event->accept();
		return;
	case Qt::Key_Down:
		if (shift) {
			panBy(0.0, -1.0);
		} else {
			m_options.pitch = std::clamp(m_options.pitch - 8.0, -85.0, 85.0);
			Q_EMIT cameraChanged();
			requestRender(true);
		}
		event->accept();
		return;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		m_options.distance = std::clamp(m_options.distance * 0.85, 24.0, 1400.0);
		Q_EMIT cameraChanged();
		requestRender(true);
		event->accept();
		return;
	case Qt::Key_Minus:
	case Qt::Key_Underscore:
		m_options.distance = std::clamp(m_options.distance * 1.18, 24.0, 1400.0);
		Q_EMIT cameraChanged();
		requestRender(true);
		event->accept();
		return;
	case Qt::Key_Comma:
		stepTime(-0.1);
		event->accept();
		return;
	case Qt::Key_Period:
		stepTime(0.1);
		event->accept();
		return;
	default:
		break;
	}
	QWidget::keyPressEvent(event);
}

void FxPreviewView::changeEvent(QEvent* event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) {
		update();
	}
}

void FxPreviewView::refreshAccessibleDescription()
{
	if (!m_hasEffect) {
		setAccessibleDescription(tr("No effect loaded. Select an effect or template to start 3D playback."));
		return;
	}
	setAccessibleDescription(tr("3D preview of %1 (%2) with %n stage(s). Press Space to play or pause, comma or full stop to step time, arrow keys to orbit, Shift+arrows to pan, plus or minus to zoom, R or Home to reset camera.",
		nullptr, static_cast<int>(m_definition.stages.size()))
			.arg(m_definition.name, fxSystemDisplayName(m_definition.system)));
}

} // namespace slopstudio
