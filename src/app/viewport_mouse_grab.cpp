#include "app/viewport_mouse_grab.h"

#include <QCursor>
#include <QGuiApplication>
#include <QLineF>
#include <QRect>
#include <QRectF>
#include <QWidget>
#include <QWindow>

#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace slopstudio {

namespace {

constexpr double kWarpLandingTolerance = 4.0;
constexpr double kWarpVerifyTolerance = 6.0;
constexpr int kMaxPreWarpEvents = 8;
constexpr int kContinuousWrapMargin = 4;
constexpr int kContinuousWrapInset = 8;
constexpr int kMinContinuousWrapExtent = 48;

#ifdef Q_OS_WIN
const ViewportMouseGrab* g_confinedOwner = nullptr;
#endif

QRectF pointerLockSafeRect(const QWidget* widget)
{
	const int w = widget ? widget->width() : 0;
	const int h = widget ? widget->height() : 0;
	const int margin = std::clamp(std::min(w, h) / 4, 8, 64);
	if (w <= margin * 2 + 4 || h <= margin * 2 + 4) {
		return QRectF(w * 0.5 - 1.0, h * 0.5 - 1.0, 2.0, 2.0);
	}
	return QRectF(margin, margin, w - margin * 2, h - margin * 2);
}

} // namespace

ViewportMouseGrab::ViewportMouseGrab(QWidget* widget)
	: m_widget(widget)
{
}

ViewportMouseGrab::~ViewportMouseGrab()
{
	end(false);
}

bool ViewportMouseGrab::isInteractivePlatform()
{
	const QString platform = QGuiApplication::platformName();
	return platform != QLatin1String("offscreen") && platform != QLatin1String("minimal");
}

bool ViewportMouseGrab::platformSupportsWarp()
{
	if (!isInteractivePlatform()) {
		return false;
	}
	const QString platform = QGuiApplication::platformName();
	// Wayland clients cannot warp the pointer via QCursor::setPos().
	return !platform.startsWith(QLatin1String("wayland"));
}

void ViewportMouseGrab::beginPointerLock(const QPointF& anchor, bool explicitGrab)
{
	if (!m_widget) {
		return;
	}
	if (m_mode != Mode::None) {
		end(false);
	}
	m_mode = Mode::PointerLock;
	m_explicitGrab = explicitGrab;
	m_warpSupported = platformSupportsWarp();
	m_warpPending = false;
	m_discardUntilWarp = false;
	m_warpEventsRemaining = 0;
	m_anchor = anchor;

	if (!isInteractivePlatform()) {
		return;
	}

	m_savedGlobalPos = QCursor::pos();
	m_hasSavedGlobalPos = true;

	if (explicitGrab && m_widget->isVisible()) {
		m_widget->grabMouse(Qt::BlankCursor);
		m_hasQtGrab = (QWidget::mouseGrabber() == m_widget);
	}

	applyConfinement();

	if (m_warpSupported && m_widget->isVisible() && m_widget->width() >= 8 && m_widget->height() >= 8) {
		const QPointF localCursor = m_widget->mapFromGlobal(m_savedGlobalPos);
		const QRectF safe = pointerLockSafeRect(m_widget);
		if (safe.contains(localCursor)) {
			// Already comfortably inside the viewport: track directly with zero initial warp.
			m_anchor = localCursor;
		} else {
			m_anchor = localCursor;
			const QPoint centre(m_widget->width() / 2, m_widget->height() / 2);
			if (!warpToLocal(centre, true)) {
				m_anchor = localCursor;
			}
		}
	}
}

void ViewportMouseGrab::beginContinuousDrag(const QPointF& anchor)
{
	if (!m_widget) {
		return;
	}
	if (m_mode != Mode::None) {
		end(false);
	}
	m_mode = Mode::ContinuousDrag;
	m_explicitGrab = false;
	m_warpSupported = platformSupportsWarp();
	m_warpPending = false;
	m_discardUntilWarp = false;
	m_warpEventsRemaining = 0;
	m_anchor = anchor;
}

void ViewportMouseGrab::beginWidgetGrab()
{
	if (!m_widget) {
		return;
	}
	if (m_mode == Mode::WidgetGrab) {
		return;
	}
	if (m_mode != Mode::None) {
		end(false);
	}
	m_mode = Mode::WidgetGrab;
	m_explicitGrab = true;
	m_warpSupported = false;
	m_warpPending = false;
	m_discardUntilWarp = false;
	m_warpEventsRemaining = 0;

	if (isInteractivePlatform() && m_widget->isVisible()) {
		m_widget->grabMouse();
		m_hasQtGrab = (QWidget::mouseGrabber() == m_widget);
	}
}

void ViewportMouseGrab::end(bool restoreCursor)
{
	const Mode previousMode = m_mode;
	const bool hadSavedPos = m_hasSavedGlobalPos;
	const QPoint savedPos = m_savedGlobalPos;
	const bool hadWarp = m_warpSupported;

	releaseConfinement();

	if (m_hasQtGrab && m_widget) {
		m_releasingGrab = true;
		if (QWidget::mouseGrabber() == m_widget) {
			m_widget->releaseMouse();
		}
		m_releasingGrab = false;
	}

	m_mode = Mode::None;
	m_explicitGrab = false;
	m_hasQtGrab = false;
	m_warpPending = false;
	m_discardUntilWarp = false;
	m_warpEventsRemaining = 0;
	m_hasSavedGlobalPos = false;

	if (restoreCursor && hadSavedPos && previousMode == Mode::PointerLock && hadWarp && isInteractivePlatform()
		&& m_widget && m_widget->isVisible() && m_widget->isActiveWindow()) {
		QCursor::setPos(savedPos);
	}
}

void ViewportMouseGrab::refreshConfinement()
{
	if (m_mode == Mode::PointerLock && isInteractivePlatform()) {
		applyConfinement();
	}
}

QPointF ViewportMouseGrab::consumeMove(const QPointF& position)
{
	if (m_mode == Mode::None || m_mode == Mode::WidgetGrab || !m_widget) {
		m_anchor = position;
		return {};
	}

	if (m_warpPending) {
		const double distToTarget = QLineF(position, m_warpTarget).length();
		if (distToTarget <= kWarpLandingTolerance) {
			// Synthetic warp landing event: reset anchor cleanly with zero jump.
			m_warpPending = false;
			m_discardUntilWarp = false;
			m_warpEventsRemaining = 0;
			m_anchor = position;
			return {};
		}
		const double distToOrigin = QLineF(position, m_discardUntilWarp ? m_warpOrigin : m_anchor).length();
		if (distToTarget < distToOrigin) {
			// The pointer already warped and moved slightly before this event arrived.
			const QPointF delta = position - m_warpTarget;
			m_warpPending = false;
			m_discardUntilWarp = false;
			m_warpEventsRemaining = 0;
			m_anchor = position;
			return delta;
		}
		if (--m_warpEventsRemaining <= 0) {
			m_warpPending = false;
			m_discardUntilWarp = false;
		}
		if (m_discardUntilWarp) {
			return {};
		}
		// Still receiving a pre-warp hardware event queued before QCursor::setPos():
		// diff against the pre-warp anchor so no motion is doubled or dropped.
		const QPointF delta = position - m_anchor;
		m_anchor = position;
		return delta;
	}

	const QPointF delta = position - m_anchor;
	m_anchor = position;

	if (!m_warpSupported || !m_widget->isVisible() || !m_widget->isActiveWindow()) {
		return delta;
	}

	if (m_mode == Mode::PointerLock && m_widget->width() >= 8 && m_widget->height() >= 8) {
		const QRectF safe = pointerLockSafeRect(m_widget);
		if (!safe.contains(position)) {
			const QPoint centre(m_widget->width() / 2, m_widget->height() / 2);
			warpToLocal(centre, false);
		}
	} else if (m_mode == Mode::ContinuousDrag
		&& m_widget->width() >= kMinContinuousWrapExtent && m_widget->height() >= kMinContinuousWrapExtent) {
		const int w = m_widget->width();
		const int h = m_widget->height();
		int targetX = static_cast<int>(std::lround(position.x()));
		int targetY = static_cast<int>(std::lround(position.y()));
		bool wrapped = false;
		if (position.x() <= kContinuousWrapMargin) {
			targetX = w - kContinuousWrapInset;
			wrapped = true;
		} else if (position.x() >= w - kContinuousWrapMargin) {
			targetX = kContinuousWrapInset;
			wrapped = true;
		}
		if (position.y() <= kContinuousWrapMargin) {
			targetY = h - kContinuousWrapInset;
			wrapped = true;
		} else if (position.y() >= h - kContinuousWrapMargin) {
			targetY = kContinuousWrapInset;
			wrapped = true;
		}
		if (wrapped) {
			targetX = std::clamp(targetX, kContinuousWrapInset, w - kContinuousWrapInset);
			targetY = std::clamp(targetY, kContinuousWrapInset, h - kContinuousWrapInset);
			warpToLocal(QPoint(targetX, targetY), false);
		}
	}

	return delta;
}

bool ViewportMouseGrab::warpToLocal(const QPoint& target, bool discardUntilLanding)
{
	if (!m_widget || !m_warpSupported) {
		return false;
	}
	const QPoint globalTarget = m_widget->mapToGlobal(target);
	QCursor::setPos(globalTarget);
	const QPointF actual = m_widget->mapFromGlobal(QCursor::pos());
	if (QLineF(actual, QPointF(target)).length() > kWarpVerifyTolerance) {
		// Platform refused or ignored cursor warping (e.g. sandboxed compositor).
		m_warpSupported = false;
		return false;
	}
	m_warpOrigin = m_anchor;
	m_warpTarget = actual;
	m_warpPending = true;
	m_discardUntilWarp = discardUntilLanding;
	m_warpEventsRemaining = kMaxPreWarpEvents;
	++m_warpCount;
	return true;
}

void ViewportMouseGrab::applyConfinement()
{
#ifdef Q_OS_WIN
	if (!m_widget || !m_widget->isVisible() || !m_widget->isActiveWindow()) {
		releaseConfinement();
		return;
	}
	QWidget* topLevel = m_widget->window();
	QWindow* handle = topLevel ? topLevel->windowHandle() : nullptr;
	if (!topLevel || !handle) {
		releaseConfinement();
		return;
	}
	const HWND hwnd = reinterpret_cast<HWND>(handle->winId());
	if (!hwnd || GetForegroundWindow() != hwnd) {
		releaseConfinement();
		return;
	}
	RECT clientRect{};
	if (!GetClientRect(hwnd, &clientRect)) {
		releaseConfinement();
		return;
	}
	POINT clientOrigin{0, 0};
	if (!ClientToScreen(hwnd, &clientOrigin)) {
		releaseConfinement();
		return;
	}
	const qreal dpr = topLevel->devicePixelRatioF();
	const QPoint topLeft = m_widget->mapTo(topLevel, QPoint(0, 0));
	const int left = clientOrigin.x + static_cast<int>(std::lround(topLeft.x() * dpr));
	const int top = clientOrigin.y + static_cast<int>(std::lround(topLeft.y() * dpr));
	const int right = clientOrigin.x + static_cast<int>(std::lround((topLeft.x() + m_widget->width()) * dpr));
	const int bottom = clientOrigin.y + static_cast<int>(std::lround((topLeft.y() + m_widget->height()) * dpr));

	RECT clip{};
	clip.left = std::max<LONG>(left, clientOrigin.x + clientRect.left);
	clip.top = std::max<LONG>(top, clientOrigin.y + clientRect.top);
	clip.right = std::min<LONG>(right, clientOrigin.x + clientRect.right);
	clip.bottom = std::min<LONG>(bottom, clientOrigin.y + clientRect.bottom);
	if (clip.right - clip.left > 8 && clip.bottom - clip.top > 8) {
		clip.left += 2;
		clip.top += 2;
		clip.right -= 2;
		clip.bottom -= 2;
	}
	if (clip.right > clip.left && clip.bottom > clip.top && ClipCursor(&clip)) {
		m_confined = true;
		g_confinedOwner = this;
	}
#else
	// On X11, QWidget::grabMouse() grabs the pointer globally across screens;
	// on macOS and Wayland, Qt manages pointer delivery within the active window.
	m_confined = false;
#endif
}

void ViewportMouseGrab::releaseConfinement()
{
#ifdef Q_OS_WIN
	if (m_confined) {
		if (g_confinedOwner == this) {
			ClipCursor(nullptr);
			g_confinedOwner = nullptr;
		}
		m_confined = false;
	}
#else
	m_confined = false;
#endif
}

} // namespace slopstudio
