#pragma once

// Shared mouse-grab, pointer confinement and infinite cursor-warping controller
// for SlopStudio's 3D viewports (ModelViewport, FxPreviewView, MaterialPreviewView)
// and buttonless modal viewport tools.
//
// Why a shared helper:
// - Buttonless free look (Radiant right-click toggle, Hammer Z, Sledge Space,
//   Godot Shift+F, Blender Shift+`) has no Qt implicit button grab; without an
//   explicit grab (and pointer confinement on Windows), fast pointer movement
//   escapes the viewport into neighbouring panes or other windows.
// - Held-button first-person mouse look (TrenchBroom/Unreal/Unity/Godot/QuArK
//   RMB drag, Hammer/BSP MMB drag) needs cursor hiding, pointer confinement and
//   safe-box recentering so 360-degree turning never hits a monitor edge, and
//   restores the pointer where the look started on release.
// - Continuous relative drags (orbit, pan, zoom-drag, material light orbit)
//   wrap cleanly across the viewport bounds so users can spin or pan smoothly
//   without hitting screen edges, even in compact split panes.
// - Offscreen/minimal QPA backends never call OS cursor capture or warping,
//   keeping automated UI smoke tests deterministic.

#include <QPoint>
#include <QPointF>

class QWidget;

namespace slopstudio {

class ViewportMouseGrab final {
public:
	enum class Mode {
		None,
		PointerLock,
		ContinuousDrag,
		WidgetGrab,
	};

	explicit ViewportMouseGrab(QWidget* widget);
	~ViewportMouseGrab();

	ViewportMouseGrab(const ViewportMouseGrab&) = delete;
	ViewportMouseGrab& operator=(const ViewportMouseGrab&) = delete;

	// Starts pointer-locked relative look. With `explicitGrab` true (buttonless
	// free look), acquires QWidget::grabMouse(Qt::BlankCursor) as well as
	// platform pointer confinement so moves and clicks stay inside the view.
	// With `explicitGrab` false (held mouse button), relies on Qt's implicit
	// button grab while hiding, confining and recentering the pointer.
	void beginPointerLock(const QPointF& anchor, bool explicitGrab);

	// Starts a continuous relative drag (orbit, pan, zoom-drag, light orbit)
	// that wraps the visible cursor across the viewport's inner edges.
	void beginContinuousDrag(const QPointF& anchor);

	// Acquires an explicit widget mouse grab without hiding or warping the
	// pointer (for buttonless modal tools that use absolute pointer positions).
	void beginWidgetGrab();

	// Releases any active grab and confinement. When `restoreCursor` is true
	// and a PointerLock session saved an entry cursor position on an active
	// interactive window, restores the cursor to that position.
	void end(bool restoreCursor = true);

	// Updates platform pointer confinement after the widget moves or resizes.
	void refreshConfinement();

	// Processes a widget-local mouse move position and returns the relative
	// pointer delta since the previous move, handling queued pre-warp moves,
	// fractional DPI rounding and warp-landing events without jumps or drift.
	[[nodiscard]] QPointF consumeMove(const QPointF& position);

	[[nodiscard]] bool active() const { return m_mode != Mode::None; }
	[[nodiscard]] Mode mode() const { return m_mode; }
	[[nodiscard]] bool hasExplicitGrab() const { return m_explicitGrab; }
	[[nodiscard]] bool isPointerLocked() const { return m_mode == Mode::PointerLock; }
	[[nodiscard]] bool isContinuousDrag() const { return m_mode == Mode::ContinuousDrag; }
	[[nodiscard]] bool isReleasingGrab() const { return m_releasingGrab; }
	[[nodiscard]] bool isConfined() const { return m_confined; }
	[[nodiscard]] QPointF anchor() const { return m_anchor; }
	[[nodiscard]] int warpCount() const { return m_warpCount; }

	[[nodiscard]] static bool isInteractivePlatform();
	[[nodiscard]] static bool platformSupportsWarp();

private:
	void applyConfinement();
	void releaseConfinement();
	bool warpToLocal(const QPoint& target, bool discardUntilLanding);

	QWidget* m_widget = nullptr;
	Mode m_mode = Mode::None;
	bool m_explicitGrab = false;
	bool m_hasQtGrab = false;
	bool m_releasingGrab = false;
	bool m_confined = false;
	bool m_warpSupported = false;
	bool m_warpPending = false;
	bool m_discardUntilWarp = false;
	int m_warpEventsRemaining = 0;
	int m_warpCount = 0;
	QPointF m_anchor;
	QPointF m_warpOrigin;
	QPointF m_warpTarget;
	QPoint m_savedGlobalPos;
	bool m_hasSavedGlobalPos = false;
};

} // namespace slopstudio
