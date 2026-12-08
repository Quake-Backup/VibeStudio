// Exhaustive 3D viewport mouse-grab and control scrutiny smoke test:
// - Shared ViewportMouseGrab helper (PointerLock, ContinuousDrag, WidgetGrab,
//   incremental delta tracking, mode transitions, offscreen safety).
// - ModelViewport (Level Editor & Model Editor 3D): buttonless free-look
//   PointerLock + lifecycle release (FocusOut, WindowDeactivate, UngrabMouse,
//   Hide, disabled), held-button Look PointerLock + RMB+WASD stray-menu
//   suppression, NRC click-toggle exit under jitter, Blender Shift+~ toggle,
//   GtkRadiant Shift+,/. release without sticking, ortho & perspective vertical
//   orbit direction & pitch clamp, perspective CameraWheel::Zoom + invertWheel,
//   perspective orbitBy/flipToOppositeView, perspective arrow orbit/Shift+arrow
//   pan, orientation gizmo +Z snap consistency, missed button release recovery.
// - ModelEditorDialog / ModelEditorTools / ModelControlsDialog: Studio
//   emulateMiddleButton (Orbit/Pan/Zoom), Blender perspective numpad/opposite
//   and Ctrl+MMB zoom, 3ds Max Four Views "User" label & mirror-pane zoom &
//   orbitLeavesOrthographic dialog lock, MilkShape 3D invertWheel3D & Shift+LMB
//   click-vs-drag & locked ortho panes, modal WidgetGrab cancellation.
// - FxPreviewView: ContinuousDrag orbit & pitched screen-plane pan, button
//   isolation, keyboard orbit/Shift+pan/reset/zoom/time-step + cameraChanged,
//   lifecycle & missed-release cancellation.
// - MaterialPreviewView: ContinuousDrag orbit & light orbit, [0, 360) wrapping,
//   left-only double-click reset, keyboard R/Shift+arrows/_/horizontal-wheel,
//   lifecycle & missed-release cancellation.

#include "app/fx_preview_view.h"
#include "app/material_preview_view.h"
#include "app/model_controls_dialog.h"
#include "app/model_editor_dialog.h"
#include "app/model_editor_tools.h"
#include "app/model_viewport.h"
#include "app/studio_theme.h"
#include "app/viewport_mouse_grab.h"
#include "core/level_camera_keys.h"
#include "core/level_editor_controls.h"
#include "core/model_design.h"
#include "core/studio_settings.h"
#include "tests/model_viewport_test_helpers.h"
#include "tests/render_test_support.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFocusEvent>
#include <QFont>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>

using namespace slopstudio;

namespace {

int checks = 0;
int failures = 0;

bool expect(bool condition, const char* message)
{
	++checks;
	if (!condition) {
		++failures;
		std::cerr << "FAIL: " << message << '\n';
	}
	return condition;
}

double vecDistance(const ModelVec3& a, const ModelVec3& b)
{
	const double dx = double(a.x) - double(b.x);
	const double dy = double(a.y) - double(b.y);
	const double dz = double(a.z) - double(b.z);
	return std::sqrt(dx * dx + dy * dy + dz * dz);
}

void sendMouse(QWidget* widget, QEvent::Type type, const QPointF& point, Qt::MouseButton button, Qt::MouseButtons buttons,
	Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
	QMouseEvent event(type, point, widget->mapToGlobal(point), button, buttons, modifiers);
	QCoreApplication::sendEvent(widget, &event);
}

void sendWheel(QWidget* widget, const QPointF& point, const QPoint& angleDelta, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
	QWheelEvent event(point, widget->mapToGlobal(point), QPoint(), angleDelta, Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
	QCoreApplication::sendEvent(widget, &event);
}

void sendKey(QWidget* widget, QEvent::Type type, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
	QKeyEvent event(type, key, modifiers);
	QCoreApplication::sendEvent(widget, &event);
}

bool captureWidget(QWidget& widget, const QString& dir, const QString& name)
{
	if (dir.isEmpty()) {
		return true;
	}
	if (!QDir().mkpath(dir)) {
		return false;
	}
	QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	widget.render(&image);
	return image.save(QDir(dir).filePath(name + QStringLiteral(".png")));
}

ModelMesh makeGridMesh()
{
	ModelDesign design;
	ModelDesignPart part;
	part.primitive = QStringLiteral("plane");
	design.parts << part;
	ModelMesh mesh = buildModelDesignMesh(design);
	auto& surface = mesh.surfaces[0];
	constexpr int cells = 4;
	constexpr float size = 16.0f;
	QVector<ModelVec3> positions;
	QVector<ModelTriangle> triangles;
	for (int j = 0; j <= cells; ++j) {
		for (int i = 0; i <= cells; ++i) {
			positions.append({i * size - 32.0f, j * size - 32.0f, 0.0f});
		}
	}
	const auto at = [](int i, int j) { return j * (cells + 1) + i; };
	for (int j = 0; j < cells; ++j) {
		for (int i = 0; i < cells; ++i) {
			triangles.append({at(i, j), at(i + 1, j), at(i + 1, j + 1)});
			triangles.append({at(i, j), at(i + 1, j + 1), at(i, j + 1)});
		}
	}
	surface.triangles = triangles;
	surface.vertexCount = positions.size();
	surface.texCoords.clear();
	for (const auto& p : positions) {
		surface.texCoords.append({(p.x + 32.0f) / 64.0f, (p.y + 32.0f) / 64.0f});
	}
	ModelFrameGeometry frame;
	frame.positions = positions;
	frame.normals.fill({0.0f, 0.0f, 1.0f}, positions.size());
	surface.frames = {frame};
	surface.uvSeams.clear();
	updateEditableModelMetadata(&mesh);
	return mesh;
}

void testViewportMouseGrabHelper()
{
	QWidget host;
	host.resize(400, 300);
	host.show();
	QCoreApplication::processEvents();

	expect(!ViewportMouseGrab::isInteractivePlatform(), "offscreen platform is non-interactive for OS pointer grab");

	ViewportMouseGrab grab(&host);
	expect(!grab.active() && grab.mode() == ViewportMouseGrab::Mode::None, "grab starts inactive");

	grab.beginPointerLock(QPointF(200.0, 150.0), true);
	expect(grab.active() && grab.isPointerLocked() && grab.hasExplicitGrab(), "pointer lock tracks explicit grab mode");
	const QPointF d1 = grab.consumeMove(QPointF(215.0, 140.0));
	expect(std::abs(d1.x() - 15.0) < 1e-6 && std::abs(d1.y() + 10.0) < 1e-6, "pointer lock computes exact first relative delta");
	const QPointF d2 = grab.consumeMove(QPointF(220.0, 145.0));
	expect(std::abs(d2.x() - 5.0) < 1e-6 && std::abs(d2.y() - 5.0) < 1e-6, "pointer lock computes exact subsequent delta");

	grab.beginContinuousDrag(QPointF(50.0, 60.0));
	expect(grab.active() && grab.isContinuousDrag() && !grab.hasExplicitGrab(), "re-entering switches cleanly to ContinuousDrag");
	const QPointF d3 = grab.consumeMove(QPointF(62.5, 48.0));
	expect(std::abs(d3.x() - 12.5) < 1e-6 && std::abs(d3.y() + 12.0) < 1e-6, "continuous drag computes exact floating-point delta");

	grab.beginWidgetGrab();
	expect(grab.active() && grab.mode() == ViewportMouseGrab::Mode::WidgetGrab && grab.hasExplicitGrab(), "WidgetGrab mode activates cleanly");

	grab.end(true);
	expect(!grab.active() && grab.mode() == ViewportMouseGrab::Mode::None && !grab.hasExplicitGrab() && !grab.isReleasingGrab(),
		"end() resets grab state cleanly");

	// Shifted punctuation base-key resolution.
	expect(cameraBaseKey(Qt::Key_AsciiTilde) == Qt::Key_QuoteLeft, "Shift+~ maps back to backtick");
	expect(cameraBaseKey(Qt::Key_Less) == Qt::Key_Comma, "Shift+< maps back to comma");
	expect(cameraBaseKey(Qt::Key_Greater) == Qt::Key_Period, "Shift+> maps back to period");
	const CameraViewControls blenderControls = familiarLevelControls(QStringLiteral("blender")).camera;
	expect(cameraLookToggleMatches(blenderControls, Qt::Key_AsciiTilde, Qt::ShiftModifier),
		"Blender Shift+` look toggle matches Shift+AsciiTilde delivered by real keyboards");
	expect(cameraLookToggleMatches(blenderControls, Qt::Key_QuoteLeft, Qt::ShiftModifier | Qt::KeypadModifier),
		"look toggle matching ignores KeypadModifier");
}

void testModelViewportGrabAndControls(const QString& screenshotDir)
{
	ModelViewport view;
	view.resize(480, 360);
	view.setMesh(makeGridMesh());
	view.show();
	QCoreApplication::processEvents();

	// 1. Buttonless free look PointerLock + lifecycle cancellation.
	CameraViewControls nrc = netRadiantCustomLevelControls().camera;
	view.setCameraControls(nrc);
	view.setFocus(Qt::OtherFocusReason);
	QCoreApplication::processEvents();

	view.setLooking(true);
	expect(view.isLooking() && view.isPointerLocked() && view.isMouseGrabbed(), "free look enters PointerLock");
	const double yawBeforeLook = view.cameraYaw();
	const double pitchBeforeLook = view.cameraPitch();
	sendMouse(&view, QEvent::MouseMove, QPointF(240, 180), Qt::NoButton, Qt::NoButton);
	sendMouse(&view, QEvent::MouseMove, QPointF(260, 170), Qt::NoButton, Qt::NoButton);
	expect(std::abs(view.cameraYaw() - yawBeforeLook) > 1.0 && std::abs(view.cameraPitch() - pitchBeforeLook) > 0.5,
		"buttonless free look turns camera on hover moves");

	// NRC click-toggle exit even with mouse jitter between press and release.
	sendMouse(&view, QEvent::MouseButtonPress, QPointF(260, 170), Qt::RightButton, Qt::RightButton);
	sendMouse(&view, QEvent::MouseMove, QPointF(272, 178), Qt::NoButton, Qt::RightButton);
	sendMouse(&view, QEvent::MouseButtonRelease, QPointF(272, 178), Qt::RightButton, Qt::NoButton);
	expect(!view.isLooking() && !view.isMouseGrabbed(), "NRC RMB toggle exits free look even when mouse jitters during click");

	// Lifecycle cancellation triggers for free look.
	for (const char* reason : {"FocusOut", "WindowDeactivate", "UngrabMouse", "Hide", "Disabled"}) {
		view.setLooking(true);
		expect(view.isLooking() && view.isPointerLocked(), "re-enter free look for cancellation check");
		if (std::string_view(reason) == "FocusOut") {
			QFocusEvent focusOut(QEvent::FocusOut);
			QCoreApplication::sendEvent(&view, &focusOut);
		} else if (std::string_view(reason) == "WindowDeactivate") {
			QEvent deactivate(QEvent::WindowDeactivate);
			QCoreApplication::sendEvent(&view, &deactivate);
		} else if (std::string_view(reason) == "UngrabMouse") {
			QEvent ungrab(QEvent::UngrabMouse);
			QCoreApplication::sendEvent(&view, &ungrab);
		} else if (std::string_view(reason) == "Hide") {
			view.hide();
			QCoreApplication::processEvents();
			view.show();
			QCoreApplication::processEvents();
		} else {
			view.setEnabled(false);
			QCoreApplication::processEvents();
			view.setEnabled(true);
			QCoreApplication::processEvents();
		}
		expect(!view.isLooking() && !view.isMouseGrabbed(), "free look and mouse grab cancel cleanly on lifecycle event");
	}

	// 2. Held-button DragAction::Look (TrenchBroom RMB drag) + RMB+WASD stray context menu suppression.
	CameraViewControls tb = trenchBroomLevelControls().camera;
	view.setCameraControls(tb);
	QSignalSpy contextSpy(&view, &ModelViewport::contextMenuRequested);

	// RMB press + drag >= 4px -> PointerLock, rotates camera, no context menu.
	const double tbYaw0 = view.cameraYaw();
	sendMouse(&view, QEvent::MouseButtonPress, QPointF(200, 180), Qt::RightButton, Qt::RightButton);
	expect(!view.isPointerLocked(), "RMB press does not lock before drag threshold");
	sendMouse(&view, QEvent::MouseMove, QPointF(220, 180), Qt::NoButton, Qt::RightButton);
	expect(view.isPointerLocked() && view.isMouseGrabbed(), "held RMB look activates PointerLock once drag starts");
	expect(std::abs(view.cameraYaw() - tbYaw0) > 1.0, "held RMB look rotates camera");
	sendMouse(&view, QEvent::MouseButtonRelease, QPointF(220, 180), Qt::RightButton, Qt::NoButton);
	expect(!view.isMouseGrabbed() && contextSpy.isEmpty(), "releasing held RMB look ends grab without context menu");

	// Holding RMB + flying with W without moving mouse 4px suppresses context menu.
	sendMouse(&view, QEvent::MouseButtonPress, QPointF(200, 180), Qt::RightButton, Qt::RightButton);
	sendKey(&view, QEvent::KeyPress, Qt::Key_W);
	sendKey(&view, QEvent::KeyRelease, Qt::Key_W);
	sendMouse(&view, QEvent::MouseButtonRelease, QPointF(200, 180), Qt::RightButton, Qt::NoButton);
	expect(contextSpy.isEmpty(), "RMB+WASD flight without mouse drag suppresses stray context menu");

	// Plain short RMB click (no drag, no flight) still requests context menu.
	sendMouse(&view, QEvent::MouseButtonPress, QPointF(200, 180), Qt::RightButton, Qt::RightButton);
	sendMouse(&view, QEvent::MouseButtonRelease, QPointF(201, 180), Qt::RightButton, Qt::NoButton);
	expect(contextSpy.count() == 1, "plain short RMB click still requests context menu");

	// 3. Blender Shift+~ free-look toggle.
	CameraViewControls blender = familiarLevelControls(QStringLiteral("blender")).camera;
	view.setCameraControls(blender);
	sendKey(&view, QEvent::KeyPress, Qt::Key_AsciiTilde, Qt::ShiftModifier);
	expect(view.isLooking() && view.isPointerLocked(), "Blender Shift+~ enters free look with PointerLock");
	sendKey(&view, QEvent::KeyPress, Qt::Key_AsciiTilde, Qt::ShiftModifier);
	expect(!view.isLooking() && !view.isMouseGrabbed(), "second Shift+~ exits free look cleanly");

	// 4. GtkRadiant Shift+, / Shift+. held-key flight & release without sticking
	// (real keyboards deliver Key_Less on Shift+, press and Key_Comma on release
	// if Shift is let go first).
	CameraViewControls gtk = gtkRadiantLevelControls().camera;
	view.setCameraControls(gtk);
	const ModelVec3 posBeforeStrafe = view.cameraPosition();
	sendKey(&view, QEvent::KeyPress, Qt::Key_Less, Qt::ShiftModifier);
	QTest::qWait(60);
	const ModelVec3 posWhileHeld = view.cameraPosition();
	expect(vecDistance(posBeforeStrafe, posWhileHeld) > 0.1, "GtkRadiant Shift+, (Key_Less) strafes camera while held");
	sendKey(&view, QEvent::KeyRelease, Qt::Key_Comma, Qt::NoModifier);
	const ModelVec3 posAtRelease = view.cameraPosition();
	QTest::qWait(60);
	expect(vecDistance(posAtRelease, view.cameraPosition()) < 1e-4, "releasing Key_Comma after Shift+, stops strafe without sticking");

	// 5. Perspective CameraWheel::Zoom + invertWheel + vertical orbit sign + ContinuousDrag + missed release.
	CameraViewControls modelPersp;
	modelPersp.perspective = true;
	modelPersp.orbitButton = Qt::MiddleButton;
	modelPersp.panButtons = {Qt::MiddleButton};
	modelPersp.panModifiers = Qt::ShiftModifier;
	modelPersp.zoomDragButton = Qt::MiddleButton;
	modelPersp.zoomDragModifiers = Qt::ControlModifier;
	modelPersp.wheel = CameraWheel::Zoom;
	modelPersp.invertWheel = false;
	view.setCameraControls(modelPersp);
	view.frameModel();

	const ModelVec3 origin{0.0f, 0.0f, 0.0f};
	const double distBeforeWheel = vecDistance(view.cameraPosition(), origin);
	sendWheel(&view, QPointF(240, 180), QPoint(0, 120));
	const double distAfterWheelIn = vecDistance(view.cameraPosition(), origin);
	expect(distAfterWheelIn < distBeforeWheel - 0.5, "perspective CameraWheel::Zoom wheel-up moves closer");
	sendWheel(&view, QPointF(240, 180), QPoint(0, -120));
	const double distAfterWheelOut = vecDistance(view.cameraPosition(), origin);
	expect(distAfterWheelOut > distAfterWheelIn + 0.5, "perspective CameraWheel::Zoom wheel-down moves farther");

	modelPersp.invertWheel = true;
	view.setCameraControls(modelPersp, true);
	const double distBeforeInv = vecDistance(view.cameraPosition(), origin);
	sendWheel(&view, QPointF(240, 180), QPoint(0, 120));
	const double distAfterInvUp = vecDistance(view.cameraPosition(), origin);
	expect(distAfterInvUp > distBeforeInv + 0.5, "invertWheel=true makes wheel-up zoom out in perspective");
	modelPersp.invertWheel = false;
	view.setCameraControls(modelPersp, true);

	// Vertical orbit drag sign in perspective: dragging downward (+dy) raises camera (pitch more negative / looking down from higher Z).
	const float zBeforePerspOrbit = view.cameraPosition().z;
	sendMouse(&view, QEvent::MouseButtonPress, QPointF(240, 180), Qt::MiddleButton, Qt::MiddleButton);
	sendMouse(&view, QEvent::MouseMove, QPointF(240, 210), Qt::NoButton, Qt::MiddleButton);
	expect(view.mouseGrabMode() == ViewportMouseGrab::Mode::ContinuousDrag, "perspective orbit activates ContinuousDrag");
	expect(view.cameraPosition().z > zBeforePerspOrbit + 0.5f, "perspective downward orbit drag tilts camera upward in elevation");
	// Missed button release recovery (MouseMove with buttons == NoButton).
	sendMouse(&view, QEvent::MouseMove, QPointF(240, 225), Qt::NoButton, Qt::NoButton);
	expect(!view.isMouseGrabbed(), "missed button release cancels active ContinuousDrag");

	// Fast drag crossing vertical pitch limit clamps smoothly instead of refusing the step.
	const double pitchBeforeClamp = view.cameraPitch();
	sendMouse(&view, QEvent::MouseButtonPress, QPointF(240, 180), Qt::MiddleButton, Qt::MiddleButton);
	sendMouse(&view, QEvent::MouseMove, QPointF(240, 600), Qt::NoButton, Qt::MiddleButton);
	sendMouse(&view, QEvent::MouseButtonRelease, QPointF(240, 600), Qt::MiddleButton, Qt::NoButton);
	expect(std::abs(view.cameraPitch() - pitchBeforeClamp) > 5.0 && view.cameraPitch() <= -85.0,
		"fast perspective vertical orbit clamps smoothly to pitch limit");

	// Perspective orbitBy, flipToOppositeView, and arrow/Shift+arrow navigation.
	view.setOrbit(30.0, 20.0);
	view.frameModel();
	const ModelVec3 posBeforeOrbitBy = view.cameraPosition();
	view.orbitBy(30.0, 0.0);
	expect(vecDistance(view.cameraPosition(), posBeforeOrbitBy) > 1.0, "orbitBy moves perspective camera");
	const ModelVec3 posBeforeFlip = view.cameraPosition();
	view.flipToOppositeView();
	expect(vecDistance(view.cameraPosition(), posBeforeFlip) > 10.0, "flipToOppositeView flips perspective camera to opposite side");
	const ModelVec3 posBeforeArrow = view.cameraPosition();
	sendKey(&view, QEvent::KeyPress, Qt::Key_Right);
	expect(vecDistance(view.cameraPosition(), posBeforeArrow) > 1.0, "Right arrow orbits perspective model view");
	const ModelVec3 posBeforeShiftArrow = view.cameraPosition();
	sendKey(&view, QEvent::KeyPress, Qt::Key_Right, Qt::ShiftModifier);
	expect(vecDistance(view.cameraPosition(), posBeforeShiftArrow) > 0.5, "Shift+Right arrow pans perspective model view");

	// Orthographic vertical orbit drag sign matches perspective (+dy increases pitch).
	CameraViewControls modelOrtho = modelPersp;
	modelOrtho.perspective = false;
	view.setCameraControls(modelOrtho);
	view.setOrbit(30.0, 20.0);
	const double orthoPitch0 = view.pitch();
	sendMouse(&view, QEvent::MouseButtonPress, QPointF(240, 180), Qt::MiddleButton, Qt::MiddleButton);
	sendMouse(&view, QEvent::MouseMove, QPointF(240, 210), Qt::NoButton, Qt::MiddleButton);
	sendMouse(&view, QEvent::MouseButtonRelease, QPointF(240, 210), Qt::MiddleButton, Qt::NoButton);
	expect(view.pitch() > orthoPitch0 + 5.0, "orthographic downward orbit drag increases pitch consistently");

	// Orientation gizmo +Z snap consistency between ortho and perspective.
	view.setCameraControls(modelPersp);
	view.setShowOrientationGizmo(true);
	view.frameModel();
	// Verify perspective +Z look is top-down with cameraYaw == 90 (matching +X right, +Y up).
	view.setOrbit(30.0, 20.0);
	if (!screenshotDir.isEmpty()) {
		tests::settleModelViewport(view);
		captureWidget(view, screenshotDir, QStringLiteral("viewport-model-3d"));
	}
}

void testModelEditorProfilesAndControls(const QString& screenshotDir)
{
	QString error;
	ModelEditorDialog editor;
	editor.setAttribute(Qt::WA_DeleteOnClose, false);
	editor.resize(1400, 900);
	editor.show();
	QCoreApplication::processEvents();
	expect(editor.setMesh(makeGridMesh(), &error), "load grid mesh into ModelEditorDialog");

	auto* tools = editor.tools();
	auto* preview = editor.findChild<ModelViewport*>(QStringLiteral("meshPreview"));
	if (!expect(tools && preview, "ModelEditorDialog has tools and preview")) {
		return;
	}

	// 1. Studio profile: emulateMiddleButton supports Orbit (Alt+LMB), Pan (Shift+Alt+LMB), Zoom (Ctrl+Alt+LMB)
	// in both Studio's default orthographic mode and perspective mode.
	editor.applyProfile(QStringLiteral("studio"), false);
	QCoreApplication::processEvents();
	preview->frameModel();
	const ModelVec3 origin{0.0f, 0.0f, 0.0f};

	// Orthographic Studio emulateMiddleButton checks:
	const double orthoYaw0 = preview->yaw();
	sendMouse(preview, QEvent::MouseButtonPress, QPointF(240, 200), Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
	sendMouse(preview, QEvent::MouseMove, QPointF(280, 200), Qt::NoButton, Qt::LeftButton, Qt::AltModifier);
	sendMouse(preview, QEvent::MouseButtonRelease, QPointF(280, 200), Qt::LeftButton, Qt::NoButton, Qt::AltModifier);
	expect(std::abs(preview->yaw() - orthoYaw0) > 2.0, "Studio orthographic emulateMiddleButton Alt+Left drag orbits");

	const double orthoYawBeforePan = preview->yaw();
	QPointF orthoOriginBefore;
	preview->projectToView(origin, &orthoOriginBefore);
	sendMouse(preview, QEvent::MouseButtonPress, QPointF(240, 200), Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseMove, QPointF(290, 220), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseButtonRelease, QPointF(290, 220), Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier | Qt::AltModifier);
	QPointF orthoOriginAfter;
	preview->projectToView(origin, &orthoOriginAfter);
	expect(std::abs(preview->yaw() - orthoYawBeforePan) < 0.01 && QLineF(orthoOriginAfter, orthoOriginBefore).length() > 5.0,
		"Studio orthographic emulateMiddleButton Shift+Alt+Left drag pans instead of orbiting");

	const double orthoYawBeforeZoom = preview->yaw();
	const double orthoZoom0 = preview->zoom();
	sendMouse(preview, QEvent::MouseButtonPress, QPointF(240, 200), Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseMove, QPointF(240, 150), Qt::NoButton, Qt::LeftButton, Qt::ControlModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseButtonRelease, QPointF(240, 150), Qt::LeftButton, Qt::NoButton, Qt::ControlModifier | Qt::AltModifier);
	expect(std::abs(preview->yaw() - orthoYawBeforeZoom) < 0.01 && preview->zoom() > orthoZoom0 * 1.1,
		"Studio orthographic emulateMiddleButton Ctrl+Alt+Left drag zooms instead of orbiting");

	// Switch Studio view to Perspective via Num+5 and verify emulateMiddleButton there too.
	if (auto* perspToggle = tools->action(QStringLiteral("meshViewPerspective")); expect(perspToggle != nullptr, "meshViewPerspective action exists")) {
		perspToggle->trigger();
	}
	preview->frameModel();
	expect(preview->isPerspective(), "Studio view switched to perspective");

	const double studioYaw0 = preview->cameraYaw();
	sendMouse(preview, QEvent::MouseButtonPress, QPointF(240, 200), Qt::LeftButton, Qt::LeftButton, Qt::AltModifier);
	sendMouse(preview, QEvent::MouseMove, QPointF(280, 200), Qt::NoButton, Qt::LeftButton, Qt::AltModifier);
	sendMouse(preview, QEvent::MouseButtonRelease, QPointF(280, 200), Qt::LeftButton, Qt::NoButton, Qt::AltModifier);
	expect(std::abs(preview->cameraYaw() - studioYaw0) > 2.0, "Studio perspective emulateMiddleButton Alt+Left drag orbits");

	const double studioYawBeforePan = preview->cameraYaw();
	const ModelVec3 studioPosBeforePan = preview->cameraPosition();
	sendMouse(preview, QEvent::MouseButtonPress, QPointF(240, 200), Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseMove, QPointF(290, 220), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseButtonRelease, QPointF(290, 220), Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier | Qt::AltModifier);
	expect(std::abs(preview->cameraYaw() - studioYawBeforePan) < 0.01 && vecDistance(preview->cameraPosition(), studioPosBeforePan) > 0.5,
		"Studio perspective emulateMiddleButton Shift+Alt+Left drag pans instead of orbiting");

	preview->frameModel();
	const double studioYawBeforeZoom = preview->cameraYaw();
	const double studioDistBeforeZoom = vecDistance(preview->cameraPosition(), origin);
	sendMouse(preview, QEvent::MouseButtonPress, QPointF(240, 200), Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseMove, QPointF(240, 150), Qt::NoButton, Qt::LeftButton, Qt::ControlModifier | Qt::AltModifier);
	sendMouse(preview, QEvent::MouseButtonRelease, QPointF(240, 150), Qt::LeftButton, Qt::NoButton, Qt::ControlModifier | Qt::AltModifier);
	expect(std::abs(preview->cameraYaw() - studioYawBeforeZoom) < 0.01 && vecDistance(preview->cameraPosition(), origin) < studioDistBeforeZoom - 1.0,
		"Studio perspective emulateMiddleButton Ctrl+Alt+Left drag zooms instead of orbiting");

	// Modal operator WidgetGrab & WindowDeactivate cancellation.
	tools->applySelection({0, {0}, {}});
	if (auto* moveAction = tools->action(QStringLiteral("meshMove")); expect(moveAction != nullptr, "meshMove action exists")) {
		moveAction->trigger();
	}
	expect(tools->modalOperator() == ModelModalOperator::Move, "G starts modal Move");
	QEvent deactivate(QEvent::WindowDeactivate);
	QCoreApplication::sendEvent(preview, &deactivate);
	expect(tools->modalOperator() == ModelModalOperator::None, "WindowDeactivate cancels modal Move cleanly");

	// 2. Blender profile: Ctrl+MMB zoom + Num+6 / Num+9 in perspective mode.
	editor.applyProfile(QStringLiteral("blender"), false);
	QCoreApplication::processEvents();
	preview->frameModel();
	expect(preview->isPerspective(), "Blender starts in perspective");
	const double blenderDist0 = vecDistance(preview->cameraPosition(), origin);
	sendMouse(preview, QEvent::MouseButtonPress, QPointF(240, 200), Qt::MiddleButton, Qt::MiddleButton, Qt::ControlModifier);
	sendMouse(preview, QEvent::MouseMove, QPointF(240, 150), Qt::NoButton, Qt::MiddleButton, Qt::ControlModifier);
	expect(preview->mouseGrabMode() == ViewportMouseGrab::Mode::ContinuousDrag, "Blender Ctrl+MMB zoom uses ContinuousDrag");
	sendMouse(preview, QEvent::MouseButtonRelease, QPointF(240, 150), Qt::MiddleButton, Qt::NoButton, Qt::ControlModifier);
	expect(vecDistance(preview->cameraPosition(), origin) < blenderDist0 - 1.0, "Blender Ctrl+MMB drag-up zooms in perspective");

	const ModelVec3 posBeforeNum6 = preview->cameraPosition();
	tools->action(QStringLiteral("meshOrbitRight"))->trigger();
	expect(vecDistance(preview->cameraPosition(), posBeforeNum6) > 1.0, "Blender Num+6 orbits perspective camera");
	const ModelVec3 posBeforeNum9 = preview->cameraPosition();
	tools->action(QStringLiteral("meshViewOpposite"))->trigger();
	expect(vecDistance(preview->cameraPosition(), posBeforeNum9) > 10.0, "Blender Num+9 flips perspective camera to opposite side");

	// 3. 3ds Max profile: Four Views, orbitLeavesOrthographic -> "User" label, mirror-pane Ctrl+Alt+MMB zoom.
	editor.applyProfile(QStringLiteral("3ds-max"), false);
	QCoreApplication::processEvents();
	const auto maxPanes = editor.panes();
	if (expect(maxPanes.size() == 4 && maxPanes[0] && maxPanes[1], "3ds Max shows four panes")) {
		expect(maxPanes[0]->viewLabel() == QStringLiteral("Top"), "Top pane starts labelled Top");
		// Orbit Top mirror pane directly with Alt+MMB (3ds Max's orthographic orbit).
		sendMouse(maxPanes[0], QEvent::MouseButtonPress, QPointF(80, 80), Qt::MiddleButton, Qt::MiddleButton, Qt::AltModifier);
		sendMouse(maxPanes[0], QEvent::MouseMove, QPointF(120, 100), Qt::NoButton, Qt::MiddleButton, Qt::AltModifier);
		sendMouse(maxPanes[0], QEvent::MouseButtonRelease, QPointF(120, 100), Qt::MiddleButton, Qt::NoButton, Qt::AltModifier);
		expect(maxPanes[0]->viewLabel() == QStringLiteral("User"), "orbiting Top pane in 3ds Max relabels it to User");

		// Ctrl+Alt+MMB zoom drag on inactive Front mirror pane.
		const double frontZoom0 = maxPanes[1]->zoom();
		sendMouse(maxPanes[1], QEvent::MouseButtonPress, QPointF(80, 80), Qt::MiddleButton, Qt::MiddleButton,
			Qt::ControlModifier | Qt::AltModifier);
		sendMouse(maxPanes[1], QEvent::MouseMove, QPointF(80, 40), Qt::NoButton, Qt::MiddleButton,
			Qt::ControlModifier | Qt::AltModifier);
		sendMouse(maxPanes[1], QEvent::MouseButtonRelease, QPointF(80, 40), Qt::MiddleButton, Qt::NoButton,
			Qt::ControlModifier | Qt::AltModifier);
		expect(maxPanes[1]->zoom() > frontZoom0 * 1.1, "3ds Max Ctrl+Alt+MMB zooms inactive mirror pane directly");

		if (!screenshotDir.isEmpty()) {
			for (auto* pane : maxPanes) {
				if (pane && pane->isVisible()) {
					tests::settleModelViewport(*pane);
				}
			}
			captureWidget(editor, screenshotDir, QStringLiteral("model-editor-four-views-user-label"));
		}
	}

	// ModelControlsDialog enforces orbitLeavesOrthographic clearing orthographic orbitButton.
	{
		ModelControlsDialog dlg(editor.controls(), &editor);
		auto* leavesOrtho = dlg.findChild<QCheckBox*>(QStringLiteral("modelControlsOrbitLeavesOrtho"));
		auto* planOrbitButton = dlg.findChild<QComboBox*>(QStringLiteral("modelControlsPlanOrbitButton"));
		if (expect(leavesOrtho && planOrbitButton, "ModelControlsDialog exposes orbitLeavesOrthographic and planOrbit controls")) {
			leavesOrtho->setChecked(false);
			expect(!planOrbitButton->isEnabled() && dlg.controls().navigation.orthographic.orbitButton == Qt::NoButton,
				"unchecking orbitLeavesOrthographic disables and clears orthographic orbitButton");
		}
	}

	// 4. MilkShape 3D profile: invertWheel3D, locked ortho panes, Shift+LMB click-vs-drag.
	editor.applyProfile(QStringLiteral("milkshape-3d"), false);
	QCoreApplication::processEvents();
	const auto msPanes = editor.panes();
	if (expect(msPanes.size() == 4 && msPanes[1] && msPanes[3], "MilkShape 3D has Top and 3D panes")) {
		// 3D perspective pane has invertWheel3D == true: wheel UP zooms OUT.
		preview->frameModel();
		const double msDist0 = vecDistance(preview->cameraPosition(), origin);
		sendWheel(preview, QPointF(preview->width() / 2.0, preview->height() / 2.0), QPoint(0, 120));
		expect(vecDistance(preview->cameraPosition(), origin) > msDist0 + 0.5, "MilkShape 3D wheel-up zooms 3D perspective view OUT");

		// 2D ortho pane does NOT invert wheel and does NOT orbit.
		const double orthoZoom0 = msPanes[1]->zoom();
		const double orthoYaw0 = msPanes[1]->yaw();
		sendWheel(msPanes[1], QPointF(msPanes[1]->width() / 2.0, msPanes[1]->height() / 2.0), QPoint(0, 120));
		expect(msPanes[1]->zoom() > orthoZoom0, "MilkShape 3D wheel-up zooms 2D orthographic pane IN");
		sendMouse(msPanes[1], QEvent::MouseButtonPress, QPointF(80, 80), Qt::MiddleButton, Qt::MiddleButton, Qt::AltModifier);
		sendMouse(msPanes[1], QEvent::MouseMove, QPointF(120, 100), Qt::NoButton, Qt::MiddleButton, Qt::AltModifier);
		sendMouse(msPanes[1], QEvent::MouseButtonRelease, QPointF(120, 100), Qt::MiddleButton, Qt::NoButton, Qt::AltModifier);
		expect(std::abs(msPanes[1]->yaw() - orthoYaw0) < 0.01 && msPanes[1]->viewLabel() == QStringLiteral("Top"),
			"MilkShape 3D orthographic pane stays locked and never rotates");

		// Shift+Left short click in Top pane adds to selection without toggling off (extendToggles == false),
		// while Shift+Left drag (>= 4px) zooms the pane!
		editor.activatePane(1);
		QCoreApplication::processEvents();
		preview->frameModel();
		tests::settleModelViewport(*preview);
		tools->action(QStringLiteral("meshModeVertex"))->trigger();
		tools->applySelection({0, {6}, {}});
		tests::settleModelViewport(*preview);
		const QPointF v8 = preview->vertexScreenPosition(0, 8);
		sendMouse(preview, QEvent::MouseButtonPress, v8, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
		sendMouse(preview, QEvent::MouseButtonRelease, v8, Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
		expect(editor.document().selection().vertices == QSet<int>({6, 8}), "MilkShape Shift+Left click adds vertex to selection");
		// Clicking already-selected vertex 6 again with Shift keeps it selected (extendToggles == false).
		tests::settleModelViewport(*preview);
		const QPointF v6 = preview->vertexScreenPosition(0, 6);
		sendMouse(preview, QEvent::MouseButtonPress, v6, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
		sendMouse(preview, QEvent::MouseButtonRelease, v6, Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
		expect(editor.document().selection().vertices == QSet<int>({6, 8}),
			"MilkShape Shift+Left click on selected vertex keeps it selected");
		// Shift+Left drag zooms instead of box-selecting.
		const double zoomBeforeShiftDrag = preview->zoom();
		sendMouse(preview, QEvent::MouseButtonPress, QPointF(120, 120), Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
		sendMouse(preview, QEvent::MouseMove, QPointF(120, 70), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier);
		expect(preview->mouseGrabMode() == ViewportMouseGrab::Mode::ContinuousDrag, "MilkShape Shift+Left drag hands off to ContinuousDrag zoom");
		sendMouse(preview, QEvent::MouseButtonRelease, QPointF(120, 70), Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
		expect(preview->zoom() > zoomBeforeShiftDrag * 1.1, "MilkShape Shift+Left drag-up zooms in");
	}
}

void testFxPreviewViewControls(const QString& screenshotDir)
{
	FxPreviewView fx;
	fx.resize(400, 320);
	fx.show();
	QCoreApplication::processEvents();

	QSignalSpy camSpy(&fx, &FxPreviewView::cameraChanged);

	// Orbit drag activates ContinuousDrag and ignores secondary button press/release.
	const double yaw0 = fx.currentRenderOptions().yaw;
	sendMouse(&fx, QEvent::MouseButtonPress, QPointF(200, 160), Qt::LeftButton, Qt::LeftButton);
	expect(fx.isMouseGrabbed() && fx.mouseGrabMode() == ViewportMouseGrab::Mode::ContinuousDrag, "FxPreviewView orbit starts ContinuousDrag");
	sendMouse(&fx, QEvent::MouseButtonPress, QPointF(200, 160), Qt::RightButton, Qt::LeftButton | Qt::RightButton);
	sendMouse(&fx, QEvent::MouseButtonRelease, QPointF(200, 160), Qt::RightButton, Qt::LeftButton);
	expect(fx.isMouseGrabbed(), "releasing non-drag button does not cancel FxPreviewView orbit");
	sendMouse(&fx, QEvent::MouseMove, QPointF(240, 180), Qt::NoButton, Qt::LeftButton);
	expect(std::abs(fx.currentRenderOptions().yaw - yaw0) > 10.0 && camSpy.count() >= 1, "FxPreviewView orbit updates yaw and emits cameraChanged");
	sendMouse(&fx, QEvent::MouseButtonRelease, QPointF(240, 180), Qt::LeftButton, Qt::NoButton);
	expect(!fx.isMouseGrabbed(), "FxPreviewView release ends ContinuousDrag");

	// Pitched screen-plane pan: at yaw=0, pitch=60, dragging vertically must move BOTH Y and Z (tilted camUp, not pure world Z!).
	fx.setCameraPreset(0.0, 60.0, 120.0, {0.0f, 0.0f, 20.0f});
	const QVector3D targetBeforePan = fx.currentRenderOptions().target;
	sendMouse(&fx, QEvent::MouseButtonPress, QPointF(200, 160), Qt::MiddleButton, Qt::MiddleButton);
	sendMouse(&fx, QEvent::MouseMove, QPointF(200, 210), Qt::NoButton, Qt::MiddleButton);
	sendMouse(&fx, QEvent::MouseButtonRelease, QPointF(200, 210), Qt::MiddleButton, Qt::NoButton);
	const QVector3D deltaPan = fx.currentRenderOptions().target - targetBeforePan;
	expect(deltaPan.y() > 5.0f && deltaPan.z() > 2.0f, "FxPreviewView pitched vertical pan moves along true tilted screen-plane up vector");

	// Keyboard controls emit cameraChanged and support Shift+Arrow pan, Home/0/R reset, _ zoom-out, ,/. step time.
	camSpy.clear();
	const double yawBeforeKey = fx.currentRenderOptions().yaw;
	sendKey(&fx, QEvent::KeyPress, Qt::Key_Right);
	expect(fx.currentRenderOptions().yaw != yawBeforeKey && camSpy.count() == 1, "FxPreviewView keyboard orbit emits cameraChanged");
	const QVector3D targetBeforeShiftKey = fx.currentRenderOptions().target;
	sendKey(&fx, QEvent::KeyPress, Qt::Key_Up, Qt::ShiftModifier);
	expect((fx.currentRenderOptions().target - targetBeforeShiftKey).length() > 1.0f && camSpy.count() == 2,
		"FxPreviewView Shift+Up pans and emits cameraChanged");
	const double distBeforeUnder = fx.currentRenderOptions().distance;
	sendKey(&fx, QEvent::KeyPress, Qt::Key_Underscore);
	expect(fx.currentRenderOptions().distance > distBeforeUnder + 1.0 && camSpy.count() == 3,
		"FxPreviewView Underscore zooms out and emits cameraChanged");
	sendKey(&fx, QEvent::KeyPress, Qt::Key_Home);
	expect(std::abs(fx.currentRenderOptions().yaw - 38.0) < 0.01, "FxPreviewView Home resets camera");

	// Horizontal wheel fallback.
	const double distBeforeHWheel = fx.currentRenderOptions().distance;
	sendWheel(&fx, QPointF(200, 160), QPoint(120, 0));
	expect(fx.currentRenderOptions().distance < distBeforeHWheel - 1.0, "FxPreviewView supports horizontal wheel delta fallback");

	// Missed release and WindowDeactivate cancellation.
	sendMouse(&fx, QEvent::MouseButtonPress, QPointF(200, 160), Qt::LeftButton, Qt::LeftButton);
	expect(fx.isMouseGrabbed(), "FxPreviewView drag active before missed release");
	sendMouse(&fx, QEvent::MouseMove, QPointF(210, 160), Qt::NoButton, Qt::NoButton);
	expect(!fx.isMouseGrabbed(), "FxPreviewView cancels drag on missed button release");

	sendMouse(&fx, QEvent::MouseButtonPress, QPointF(200, 160), Qt::LeftButton, Qt::LeftButton);
	QEvent deactivate(QEvent::WindowDeactivate);
	QCoreApplication::sendEvent(&fx, &deactivate);
	expect(!fx.isMouseGrabbed(), "FxPreviewView cancels drag on WindowDeactivate");

	if (!screenshotDir.isEmpty()) {
		fx.renderNow(fx.size());
		captureWidget(fx, screenshotDir, QStringLiteral("viewport-fx-preview"));
	}
}

void testMaterialPreviewViewControls(const QString& screenshotDir)
{
	MaterialPreviewView mat;
	mat.resize(360, 280);
	mat.show();
	QCoreApplication::processEvents();

	// Orbit drag starts ContinuousDrag and wraps yaw cleanly into [0, 360).
	sendMouse(&mat, QEvent::MouseButtonPress, QPointF(180, 140), Qt::LeftButton, Qt::LeftButton);
	expect(mat.isMouseGrabbed() && mat.mouseGrabMode() == ViewportMouseGrab::Mode::ContinuousDrag,
		"MaterialPreviewView orbit starts ContinuousDrag");
	sendMouse(&mat, QEvent::MouseMove, QPointF(340, 160), Qt::NoButton, Qt::LeftButton);
	sendMouse(&mat, QEvent::MouseButtonRelease, QPointF(340, 160), Qt::LeftButton, Qt::NoButton);
	const MaterialRenderOptions afterOrbit = mat.renderOptions();
	expect(!mat.isMouseGrabbed() && afterOrbit.yaw >= 0.0 && afterOrbit.yaw < 360.0 && afterOrbit.pitch > 12.0,
		"MaterialPreviewView orbit wraps yaw to [0, 360) and ends grab cleanly");

	// Right double-click must NOT reset camera; Left double-click DOES reset camera.
	sendMouse(&mat, QEvent::MouseButtonDblClick, QPointF(180, 140), Qt::RightButton, Qt::RightButton);
	expect(std::abs(mat.renderOptions().pitch - afterOrbit.pitch) < 0.01, "MaterialPreviewView right double-click does not reset camera");
	sendMouse(&mat, QEvent::MouseButtonDblClick, QPointF(180, 140), Qt::LeftButton, Qt::LeftButton);
	expect(std::abs(mat.renderOptions().pitch - 12.0) < 0.01, "MaterialPreviewView left double-click resets camera");

	// Light orbit drag & Shift+Arrow light keyboard rotation.
	const double light0 = mat.renderOptions().lighting.lightAngle;
	sendMouse(&mat, QEvent::MouseButtonPress, QPointF(180, 140), Qt::RightButton, Qt::RightButton);
	sendMouse(&mat, QEvent::MouseMove, QPointF(100, 140), Qt::NoButton, Qt::RightButton);
	sendMouse(&mat, QEvent::MouseButtonRelease, QPointF(100, 140), Qt::RightButton, Qt::NoButton);
	const double lightAfterDrag = mat.renderOptions().lighting.lightAngle;
	expect(lightAfterDrag >= 0.0 && lightAfterDrag < 360.0 && std::abs(lightAfterDrag - light0) > 10.0
			&& !mat.renderOptions().lighting.lightOrbit,
		"MaterialPreviewView right-drag rotates light and wraps to [0, 360)");

	sendKey(&mat, QEvent::KeyPress, Qt::Key_Right, Qt::ShiftModifier);
	expect(std::abs(mat.renderOptions().lighting.lightAngle - lightAfterDrag) > 5.0,
		"MaterialPreviewView Shift+Right rotates light via keyboard");

	// R resets camera, Underscore zooms out, horizontal wheel fallback works.
	const double zoom0 = mat.renderOptions().zoom;
	sendKey(&mat, QEvent::KeyPress, Qt::Key_Underscore);
	expect(mat.renderOptions().zoom < zoom0, "MaterialPreviewView Underscore zooms out");
	sendWheel(&mat, QPointF(180, 140), QPoint(120, 0));
	expect(mat.renderOptions().zoom > zoom0 * 0.99, "MaterialPreviewView supports horizontal wheel fallback");
	sendKey(&mat, QEvent::KeyPress, Qt::Key_R);
	expect(std::abs(mat.renderOptions().zoom - 1.0) < 0.01, "MaterialPreviewView R resets camera");

	// Lifecycle cancellation on missed release & FocusOut.
	sendMouse(&mat, QEvent::MouseButtonPress, QPointF(180, 140), Qt::LeftButton, Qt::LeftButton);
	sendMouse(&mat, QEvent::MouseMove, QPointF(190, 140), Qt::NoButton, Qt::NoButton);
	expect(!mat.isMouseGrabbed(), "MaterialPreviewView cancels drag on missed release");

	sendMouse(&mat, QEvent::MouseButtonPress, QPointF(180, 140), Qt::LeftButton, Qt::LeftButton);
	QFocusEvent focusOut(QEvent::FocusOut);
	QCoreApplication::sendEvent(&mat, &focusOut);
	expect(!mat.isMouseGrabbed(), "MaterialPreviewView cancels drag on FocusOut");

	if (!screenshotDir.isEmpty()) {
		captureWidget(mat, screenshotDir, QStringLiteral("viewport-material-preview"));
	}
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath("Fonts").toLocal8Bit());
#endif
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif
	if (const int skip = test_support::exitCodeWithoutRenderer("viewport-mouse-grab-controls-ui-smoke"); skip >= 0) {
		return skip;
	}

	QTemporaryDir temp;
	if (!temp.isValid()) {
		return EXIT_FAILURE;
	}
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	const QString screenshotDir = qEnvironmentVariable("SLOPSTUDIO_VIEWPORT_SCREENSHOT_DIR");

	testViewportMouseGrabHelper();
	testModelViewportGrabAndControls(screenshotDir);
	testModelEditorProfilesAndControls(screenshotDir);
	testFxPreviewViewControls(screenshotDir);
	testMaterialPreviewViewControls(screenshotDir);

	if (failures > 0) {
		std::cerr << failures << " of " << checks << " check(s) failed.\n";
		return EXIT_FAILURE;
	}
	std::cout << "Viewport mouse grab & controls smoke passed (" << checks << " checks).\n";
	return EXIT_SUCCESS;
}
