#pragma once
#include "core/level_component_selection.h"

// GPU-rendered model viewport.
//
// Orthographic and perspective cameras render through the active OpenGL or
// Vulkan backend (core/render_device.h): depth-tested triangles with skins,
// flat shading, selection hatching and edges, translucent texels peeled and
// composited in depth order, or antialiased wireframe edges. A worker builds
// each frame and the device reads back its image and the triangle under every
// pixel; QPainter presents the image beneath the grid, overlays and the
// accessible HUD. Picking reads the triangle ids of the presented frame. With
// no working backend the view says why and draws no model.
//
// idTech models are Z-up: X forward, Y left, Z up (see the Quake
// Specifications, chapter 5, https://www.gamers.org/dEngine/quake/spec/quake-spec34/qkspec_5.htm).
// The camera basis below is built around that axis convention explicitly so
// models are never silently drawn lying on their side.

#include "core/level_editor_controls.h"
#include "core/level_camera_keys.h"
#include "core/level_navigation.h"
#include "core/box_resize.h"
#include "core/box_draw.h"
#include "core/camera_surface_placement.h"
#include "core/model_mesh.h"
#include "core/model_mdl.h"
#include "core/model_pose.h"
#include "core/model_transform.h"
#include "core/model_transform_pieces.h"
#include "app/level_component_gizmo.h"
#include "app/level_linked_group_boxes.h"
#include "app/level_vertex_insertion.h"
#include "app/level_plane_drag_controller.h"
#include "core/model_trackball.h"
#include "app/model_vertex_overlay.h"
#include "app/level_clip_state.h"
#include "app/level_brush_assemble_state.h"
#include "app/viewport_hud.h"
#include "app/viewport_mouse_grab.h"
#include "core/level_clip_drag.h"

#include <QBitArray>
#include <QBrush>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QLineF>
#include <QPointF>
#include <QPolygonF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QVector>
#include <QWidget>
#include <functional>
#include <memory>

class QTimer;

namespace slopstudio {

struct ModelSkinPaintProjection;

// A skin-paint stroke through the viewport (UVSKIN-09).
enum class ModelViewportStrokePhase { Begin, Extend, Finish, Cancel };

// One presented GPU frame: the colour image (premultiplied ARGB32) and the
// triangle drawn at each of its pixels (-1 for none), in physical pixels.
struct ModelRenderFrame {
	QImage image;
	QByteArray sourceBytes;
	double pixelRatio = 1.0;
	bool opaqueBackground = false;
	bool hasGpuBackdrop = false;
	[[nodiscard]] qsizetype sourceCount() const { return sourceBytes.size() / qsizetype(sizeof(int)); }
	[[nodiscard]] const int* sourceData() const { return reinterpret_cast<const int*>(sourceBytes.constData()); }
	[[nodiscard]] int sourceAt(qsizetype index) const { return sourceData()[index]; }
	void clear()
	{
		image = QImage();
		sourceBytes.clear();
		opaqueBackground = false;
		hasGpuBackdrop = false;
	}
};

enum class ModelViewportRenderMode {
	Wireframe,
	FlatShaded,
	Textured,
};

// What a left click asks for: the object under the pointer instead of the
// selection, in or out of it, or one face of it (see trianglePicked()).
enum class ModelViewportPick {
	Replace,
	Toggle,
	Face,
	FaceToggle,
};

// What the pointer is over, reported through hoverChanged().
struct ModelViewportHit {
	bool valid = false;
	// Index into ModelMesh::surfaces.
	int surface = -1;
	// Index into the viewport's flattened triangle list, which concatenates the
	// surfaces in order and drops triangles with out-of-range vertex indices.
	int triangle = -1;
	QString surfaceName;
};

struct ModelViewportEdgeHit {
	bool valid = false;
	int surface = -1, a = -1, b = -1;
};

enum class ModelViewportSurfaceTool { None, Paint, Sample };

struct ModelViewportVertexHit {
	bool valid = false;
	int surface = -1, vertex = -1;
};

class ModelViewport final : public QWidget {
	Q_OBJECT

public:
	explicit ModelViewport(QWidget* parent = nullptr);
	~ModelViewport() override;

	// Shows `mesh`, framed to fit. With `keepView` the camera stays where it
	// was, for a mesh rebuilt after an edit to the thing it shows.
	void setMesh(const ModelMesh& mesh, bool keepView = false);
	void clearMesh();
	[[nodiscard]] bool hasMesh() const;
	[[nodiscard]] const ModelMesh& mesh() const;

	// The skin is used by the textured mode. Passing a null image drops back to
	// flat shading; the image is converted once, not per frame.
	void setSkin(const QImage& skin);
	// Overrides the shared fallback skin for individual surfaces.
	void setSurfaceSkins(const QHash<int, QImage>& skins);
	// The Game preview (core/model_game_preview.h): per-surface skins drawn in
	// place of the material images, MDL skins included, with unlit glow
	// layers added after shading, and point sampling when the engine samples
	// that way. Empty skins end the preview.
	void setGameSkins(const QHash<int, QImage>& skins, const QHash<int, QImage>& glows, bool nearest);
	[[nodiscard]] bool gameSkinsActive() const { return !m_gameSkins.isEmpty(); }
	// Replaces the images of some surfaces and redraws, leaving the others,
	// the selection and any drag or stroke in progress as they are: for
	// animated materials, several times a second.
	void updateSurfaceSkinImages(const QHash<int, QImage>& skins);
	// The image a surface is drawn with, null when it has none of its own.
	[[nodiscard]] QImage surfaceSkinImage(int surface) const;
	void clearSkin();
	[[nodiscard]] bool hasSkin() const;
	[[nodiscard]] QSize skinSize() const;

	void setRenderMode(ModelViewportRenderMode mode);
	[[nodiscard]] ModelViewportRenderMode renderMode() const;

	// Closed models cull backfaces; some idTech models (flags, torch flames,
	// sprites-as-geometry) are single-sided sheets that vanish when culled, so
	// this is a toggle rather than a constant.
	void setBackfaceCulling(bool enabled);
	[[nodiscard]] bool backfaceCulling() const;

	void setShowGrid(bool show);
	[[nodiscard]] bool showGrid() const;
	// Explicit world-unit spacing for the 3D ground grid; 0 (the default) picks
	// a scale-dependent power-of-two spacing automatically.
	void setGridSpacing(double spacing);
	[[nodiscard]] double gridSpacing() const;
	void setShowAxes(bool show);
	[[nodiscard]] bool showAxes() const;
	// Compact interactive Blender-style RGB orientation triad in the top-trailing
	// corner. Clicking an axis snaps the camera along it. Off by default so
	// editors with their own navigation gizmo (Mesh Editor) never double-draw.
	void setShowOrientationGizmo(bool show);
	[[nodiscard]] bool showOrientationGizmo() const { return m_showOrientationGizmo; }
	void setShowEdges(bool show);
	[[nodiscard]] bool showEdges() const;
	// For meshes made of polygon fans, such as a map preview: an edge two
	// triangles of one surface share is a polygon diagonal, which neither the
	// edge overlay nor the wireframe draws, so brush faces and patch quads are
	// outlined rather than their triangles. Off by default, as a model's shared
	// edges are real edges.
	void setPolygonEdges(bool enabled);
	[[nodiscard]] bool polygonEdges() const;
	// Faces are shaded by their direction to a light that follows the camera,
	// so neighbouring planes read apart; off draws them at full brightness.
	void setFaceShading(bool shade);
	[[nodiscard]] bool faceShading() const;
	// Faces blend towards the background colour as their distance from the
	// eye (in orthographic views, their depth behind the front of the mesh)
	// goes from `start` to `end`, up to `strength` (0..1) of it. Off by default.
	void setDistanceFog(bool enabled, double start = 0, double end = 0, double strength = 0);
	[[nodiscard]] bool distanceFog() const;
	// A far plane `distance` world units ahead of the eye (in orthographic
	// views, that depth behind the front of the mesh): nothing beyond it is
	// drawn, picked or counted as drawn. 0 (the default) draws everything.
	void setFarClip(double distance);
	[[nodiscard]] double farClip() const;
	// The far clip as a plane: `point` on it and `normal` pointing away from
	// the camera, so what lies past it is not drawn. False with no far clip,
	// or in an orthographic view before its geometry is ready.
	bool farClipPlane(ModelVec3* point, ModelVec3* normal) const;
	// Grid lines every `spacing` world units on the triangles `triangles`
	// marks (indexed as in ModelViewportHit), in the plane of the two world
	// axes each face is most nearly square to; 0 or no marked triangles draw
	// none. Lines fade where they would crowd closer than a few pixels.
	void setFaceGrid(double spacing);
	[[nodiscard]] double faceGrid() const;
	void setFaceGridTriangles(const QBitArray& triangles);
	// Triangles drawn in the highlight colour and outlined, such as the
	// selected objects of a map preview; indexes as in ModelViewportHit.
	void setHighlightedTriangles(const QVector<int>& triangles);
	[[nodiscard]] int highlightedTriangleCount() const;
	// Opt-in map material gestures. The viewport reports hits; the owning
	// document service validates and commits one batch on release.
	void setSurfaceTool(ModelViewportSurfaceTool tool);
	[[nodiscard]] ModelViewportSurfaceTool surfaceTool() const { return m_surfaceTool; }
	bool beginSurfaceStroke(const QPointF& point);
	bool extendSurfaceStroke(const QPointF& point);
	void finishSurfaceStroke(bool commit);
	bool sampleSurfaceAt(const QPointF& point);
	[[nodiscard]] bool surfaceStrokeActive() const { return m_surfaceStrokeActive; }
	void setSurfaceStrokePreview(const QVector<int>& triangles, int surfaceCount);
	// Instant, profile-defined material actions are opt-in for the level camera.
	// This semantic entry point is also used by native presses and offscreen QA.
	// A true result dispatches a hit; the owner can still reject a locked target.
	void setMaterialGesturesEnabled(bool enabled);
	[[nodiscard]] bool materialGesturesEnabled() const { return m_materialGesturesEnabled; }
	void setLevelCameraMode(bool enabled);
	[[nodiscard]] bool levelCameraMode() const { return m_levelCameraMode; }
	// 3D palette drag-and-drop preview and drop entry points (model_viewport_drop.cpp).
	// Shared by native drag/drop events and offscreen smoke tests.
	bool beginPaletteDropPreview(const QString& payload, const QPointF& viewPoint);
	bool updatePaletteDropPreview(const QPointF& viewPoint);
	void clearPaletteDropPreview();
	bool dropPalettePayloadAt(const QString& payload, const QPointF& viewPoint);
	[[nodiscard]] bool paletteDropActive() const { return m_dropActive; }
	[[nodiscard]] bool paletteDropHasSurface() const { return m_dropActive && m_dropSurfaceValid; }
	[[nodiscard]] CameraSurfacePoint paletteDropSurface() const { return m_dropSurface; }
	[[nodiscard]] ModelVec3 paletteDropWorldPoint() const { return m_dropWorldPoint; }
	[[nodiscard]] QString paletteDropSummary() const;
	bool materialGestureAt(const QPointF& point, Qt::MouseButton button, Qt::KeyboardModifiers modifiers);
	bool beginMaterialStroke(const QPointF& point, Qt::MouseButton button, Qt::KeyboardModifiers modifiers);
	bool extendMaterialStroke(const QPointF& point, Qt::KeyboardModifiers modifiers);
	void finishMaterialStroke(bool commit);
	bool materialStrokeActive() const { return m_materialStrokeButton != Qt::NoButton; }
	void setMaterialStrokePreview(const ModelMesh& mesh, const QHash<int, QImage>& skins, const QVector<int>& triangles, int count);
	void clearMaterialStrokePreview();
	void setHighlightedEdges(int surface, const QSet<QPair<int, int>>& edges);
	[[nodiscard]] int highlightedEdgeCount() const;
	void setEdgePicking(bool enabled);
	[[nodiscard]] ModelViewportEdgeHit edgeAt(const QPointF& point, double tolerance = 8.0);
	// Authoring is opt-in. The ordinary model browser and level preview keep
	// their existing picking and drag behaviour. Vertex picks use this surface.
	void setEditSelection(int surface, const QSet<int>& vertices);
	void setEditSurfaces(int active, const QSet<int>& surfaces);
	void setShowTags(bool show);
	void setShowCollision(bool show);
	void setEditCollision(const QString& name);
	void setCollisionPicking(bool enabled);
	[[nodiscard]] QString collisionAt(const QPointF& point, double tolerance = 8) const;
	[[nodiscard]] bool collisionPose(const QString& name, ModelCollisionBox* result) const;
	[[nodiscard]] QVector<QLineF> collisionScreenEdges(const QString& name) const;
	void setTagPicking(bool enabled);
	void setEditTag(const QString& name);
	[[nodiscard]] QString tagAt(const QPointF& point, double tolerance = 9.0);
	[[nodiscard]] QPointF tagScreenPosition(const QString& name);
	[[nodiscard]] bool tagPose(const QString& name, ModelTag* result) const;
	void setShowJoints(bool show);
	void setJointPicking(bool enabled);
	void setXrayJoints(bool enabled);
	void setEditJoint(const QString& name);
	void setJointDescendants(bool enabled);
	[[nodiscard]] QString jointAt(const QPointF& point, double tolerance = 9) const;
	[[nodiscard]] QPointF jointScreenPosition(const QString& name) const;
	[[nodiscard]] bool jointVisible(const QString& name) const;
	[[nodiscard]] bool jointPose(const QString& name, ModelJointMatrix* result) const;
	void setVertexPicking(bool enabled);
	void setXrayVertices(bool enabled);
	void setTransformGizmo(bool enabled, ModelTransformTool tool, double moveGrid = 0, double angleGrid = 0, double scaleGrid = 0);
	// Individual Origins previews each connected piece about its own centre,
	// and with pieceNormals in its own normal axes (core/model_transform_pieces.h).
	void setTransformPivot(ModelTransformPivot mode, ModelVec3 custom = {}, bool pieceNormals = false);
	// Proportional editing (radius > 0, a ModelFalloff, connected-only) and
	// symmetry (mirror axes bits X=1, Y=2, Z=4) for gizmo drags of vertices,
	// edges and faces: the preview moves nearby vertices and counterparts as the
	// committed Weighted Transform does. Takes effect from the next drag.
	void setTransformWeighting(double radius, int falloff, bool connectedOnly, int mirrorAxes);
	[[nodiscard]] bool transformWeighted() const { return m_weightRadius > 0 || m_weightMirror != 0; }
	void setTransformAxes(const ModelTransformBasis& basis, const QString& name = {}, bool available = true);
	[[nodiscard]] std::array<QPointF, 4> transformGizmoPoints();
	[[nodiscard]] std::array<QPolygonF, 3> rotationGizmoRings();
	// Screen-space free-rotation sphere. Axis rings take priority except at
	// its centre handle; unoccupied points inside this circle select handle 3.
	[[nodiscard]] QRectF trackballGizmoRect();
	[[nodiscard]] int transformGizmoAt(const QPointF& point);
	bool beginEditTransform(const QPointF& point);
	bool updateEditTransform(const QPointF& point);
	void finishEditTransform(bool commit);
	[[nodiscard]] ModelTransform editTransform() const;
	[[nodiscard]] bool editTransformValid() const;
	// Translation-only compatibility entry points use the same lifecycle.
	void setMoveGizmo(bool enabled, double grid = 0);
	[[nodiscard]] ModelViewportVertexHit vertexAt(const QPointF& point, double tolerance = 8.0);
	[[nodiscard]] QPointF vertexScreenPosition(int surface, int vertex);
	// X/Y/Z endpoints and view-plane centre, in widget coordinates. Unavailable
	// handles are nonfinite. These value APIs also support tests without input.
	[[nodiscard]] std::array<QPointF, 4> moveGizmoPoints();
	[[nodiscard]] int moveGizmoAt(const QPointF& point);
	bool beginEditMove(const QPointF& point);
	bool updateEditMove(const QPointF& point);
	void finishEditMove(bool commit);
	[[nodiscard]] bool editingMove() const;
	[[nodiscard]] ModelVec3 editMoveDelta() const;
	// Both start from the preferences the shell recorded (the current theme,
	// studioReducedMotion()), so a preview in any dialog follows them.
	void setHighContrast(bool enabled);
	void setReducedMotion(bool enabled);
	[[nodiscard]] bool highContrast() const { return m_highContrast; }
	[[nodiscard]] bool reducedMotion() const;

	void setFrame(int frame);
	[[nodiscard]] int frame() const;
	void stepFrame(int delta);
	[[nodiscard]] int frameCount() const;

	// An empty name selects the whole frame range. Returns false when the mesh
	// has no animation with that name, leaving the current range untouched.
	bool setAnimation(const QString& name);
	// Indexed selection preserves distinct imported clips with the same name.
	bool setAnimationIndex(int index);
	[[nodiscard]] int animationIndex() const;
	[[nodiscard]] QString animation() const;
	[[nodiscard]] QStringList animationNames() const;

	void play();
	void pause();
	// What Space and the profile's Play or Pause command do. Under reduced
	// motion, a request to play is answered rather than ignored: the reason is
	// announced and playbackRefused() carries it to the host's status line.
	void togglePlayback();
	[[nodiscard]] bool isPlaying() const;
	void setFramesPerSecond(double fps);
	[[nodiscard]] double framesPerSecond() const;
	// Session-only smooth playback. Pause, step and explicit frame selection
	// return to exact stored poses; transient blends never change mesh().
	void setAnimationInterpolation(bool enabled);
	[[nodiscard]] bool animationInterpolation() const;
	[[nodiscard]] ModelAnimationSample animationSample() const;
	// Seek within the selected clip using seconds at the current preview FPS.
	// Loops within that range; paused seeks always select an exact stored pose.
	bool seekAnimation(double seconds);
	// Selected native MDL frame and skin share the ordinary transport. Images
	// are prepared on a worker before adoption; no pixel work occurs on ticks.
	bool setMdlPlayback(const ModelMdlPlayback& playback, const QVector<QImage>& skins, QString* error = nullptr);
	void clearMdlPlayback();
	[[nodiscard]] bool mdlPlaybackActive() const { return m_nativeMdl; }
	[[nodiscard]] ModelMdlPlayback mdlPlayback() const { return m_mdlPlayback; }
	[[nodiscard]] QVector<QImage> mdlPlaybackSkins() const { return m_mdlPlaybackSkins; }
	[[nodiscard]] ModelMdlPlaybackSample mdlPlaybackSample() const { return m_mdlSample; }
	[[nodiscard]] QImage mdlPlaybackSkin() const;
	void setMdlSkinVisible(bool visible);

	void resetView();
	void frameModel();
	// Frames a model-space box, such as the selection, and orbits about its centre.
	void frameBounds(const ModelVec3& low, const ModelVec3& high);
	void setOrbit(double yawDegrees, double pitchDegrees);
	// Orbits relative to the current view in either orthographic or perspective mode.
	void orbitBy(double yawDegrees, double pitchDegrees);
	// Looks from the opposite side of the current view target.
	void flipToOppositeView();
	[[nodiscard]] double yaw() const;
	[[nodiscard]] double pitch() const;
	void zoomIn();
	void zoomOut();
	// Direct zoom in wheel-notch units (positive zooms in; ignores invertWheel).
	void zoomBy(double notches, const QPointF& anchor);
	[[nodiscard]] double zoom() const;

	// How the mouse, wheel, and keys drive the view (see
	// core/level_editor_controls.h). With `perspective` set the view is a
	// first-person camera placed in the scene, as TrenchBroom's and Radiant's
	// are; otherwise it orbits the mesh orthographically, the Models page's
	// view. The defaults are the orthographic orbit view's.
	void setCameraControls(const CameraViewControls& controls, bool preserveView = false);
	[[nodiscard]] const CameraViewControls& cameraControls() const;
	[[nodiscard]] bool isPerspective() const;
	// The perspective camera in mesh units: where it stands, and where it
	// looks (yaw 0 along +X, counter-clockwise; pitch up positive), with its
	// vertical field of view.
	[[nodiscard]] ModelVec3 cameraPosition() const;
	[[nodiscard]] double cameraYaw() const;
	[[nodiscard]] double cameraPitch() const;
	[[nodiscard]] double fieldOfView() const;
	void setCameraView(const ModelVec3& position, double yawDegrees, double pitchDegrees);
	[[nodiscard]] CameraViewState navigationState() const;
	bool restoreNavigationState(const CameraViewState& state);
	// Turns the camera toward `point`; with `keepPitch` only its heading
	// changes (Radiant's middle click in the top view).
	void aimCameraAt(const ModelVec3& point, bool keepPitch);
	// Moves the camera along its view, to its right, and up the world's Z,
	// in mesh units, and turns it; what flying and driving do.
	void moveCamera(double forward, double right, double up, bool groundPlane = false);
	void turnCamera(double yawDegrees, double pitchDegrees);
	// Semantic camera actions shared by native events and offscreen tests.
	void stepCameraDrive(const CameraKeyMotion& motion);
	bool beginPointerDrive(const QPointF& viewPoint);
	void updatePointerDrive(const QPointF& viewPoint);
	void advancePointerDrive(double seconds);
	void endPointerDrive();
	[[nodiscard]] bool isPointerDriving() const;
	// A drive key pressed in another view, a 2D view passing on Radiant's
	// global camera keys (core/level_camera_keys.h levelPlanCameraDriveKey):
	// a fixed step with discreteDriveKeys, otherwise held flight until
	// releaseCameraDriveKey(). False when the key drives nothing here.
	bool driveCameraFromKey(int key, Qt::KeyboardModifiers modifiers, bool autoRepeat);
	void releaseCameraDriveKey(int key);
	// Ends every held key, as losing focus does.
	void releaseCameraDriveKeys();
	// The saved speed held keys fly and drive at (CameraViewControls::moveSpeed,
	// 0 to scale with the map), changed without resetting navigation, and the
	// speed in units per second now in use.
	void setCameraMoveSpeed(int unitsPerSecond);
	[[nodiscard]] double cameraMoveSpeed() const;
	// Mouse look: the pointer turns the camera without a button held
	// (Radiant's free look), until a click of the look button or Escape.
	void setLooking(bool looking);
	void setTemporaryLooking(bool looking);
	[[nodiscard]] bool isTemporarilyLooking() const;
	[[nodiscard]] bool isLooking() const;
	[[nodiscard]] bool isMouseGrabbed() const { return m_mouseGrab.active(); }
	[[nodiscard]] ViewportMouseGrab::Mode mouseGrabMode() const { return m_mouseGrab.mode(); }
	[[nodiscard]] bool isPointerLocked() const { return m_mouseGrab.isPointerLocked(); }
	// The step a dragged selection snaps to, in mesh units; 0 moves freely.
	void setMoveGrid(double units);
	[[nodiscard]] bool isMovingSelection() const;
	[[nodiscard]] bool isDuplicatingSelection() const { return m_dragStarted && m_dragAction == DragAction::Move && m_moveDuplicate; }
	[[nodiscard]] bool isMovingVertically() const { return m_dragStarted && m_dragAction == DragAction::Move && m_moveVertical; }
	[[nodiscard]] ModelVec3 moveSelectionOffset() const { return m_moveOffset; }
	// Native level component handles. Identity and topology belong to the owner;
	// this view only selects, constrains a drag and displays its validated wire.
	void setComponentHandles(int mode, const QVector<ModelVec3>& positions, const QSet<int>& picked, bool limited = false, const QVector<QString>& geometryKeys = {});
	void setGroupContext(const QString& label);
	// Linked groups through the camera, drawn as the Levels 2D views draw
	// them (app/level_linked_group_boxes.h, model_viewport_linked_groups.cpp):
	// each box of a link set in use, solid for the groups in use and dashed
	// for the others, dash-dotted while out of sync, named where the name
	// fits, with arrows from the groups in use to the rest of their sets; and
	// every linked group, fainter, with `showAll`. The accessible description
	// says what the 2D views say. An empty display costs nothing to paint.
	void setLinkedGroups(const LevelLinkedGroupDisplay& display);
	[[nodiscard]] const LevelLinkedGroupDisplay& linkedGroups() const { return m_linkedGroups; }
	// What the last paint drew of them, for tests and automation.
	struct LinkedGroupPaint {
		int boxes = 0;
		int names = 0;
		int arrows = 0;
	};
	[[nodiscard]] LinkedGroupPaint linkedGroupPaint() const { return m_linkedGroupPaint; }
	// Guide lines a page draws through the camera, in mesh coordinates: the
	// Levels page's idTech4 light volumes (dashed) and splines (solid), as its
	// 2D views draw them (model_viewport_guides.cpp). Clipped to the near
	// plane, haloed for contrast; an empty set costs nothing to paint.
	struct GuideLines {
		QVector<std::array<ModelVec3, 2>> segments;
		bool dashed = false;
		// Optional override tint; invalid keeps the default warm light colour.
		QColor color;
	};
	void setGuideLines(const QVector<GuideLines>& guides);
	// Health highlight wireframes drawn independently of scene guides (such as
	// idTech4 lights/splines) so inspecting a health issue never clears them.
	void setHealthHighlightGuides(const QVector<GuideLines>& guides);
	// Optional active-tool HUD tag for external camera tools (e.g. UV Tool, Drag Textures).
	void setExternalToolHudTag(const QString& tag);
	// Segments the last paint drew, for tests and automation.
	[[nodiscard]] int guideSegmentsPainted() const { return m_guideSegmentsPainted; }
	void setTexturedSurfaceCount(int count);
	[[nodiscard]] int texturedSurfaceCount() const { return m_texturedSurfaceCount; }
	bool activateGroupAt(const QPointF& point);
	[[nodiscard]] int componentMode() const { return m_componentMode; }
	void setComponentSplit(bool enabled);
	[[nodiscard]] bool componentSplit() const { return m_componentSplit; }
	void setComponentExtrusion(int mode, const LevelMapVec3& normal = {}, const QVector<LevelMapVec3>& vertices = {});
	[[nodiscard]] int componentExtrusion() const { return m_componentExtrusion; }
	[[nodiscard]] double componentExtrusionDistance() const { return m_componentExtrusionDistance; }
	bool requestComponentExtrusion(double distance);
	[[nodiscard]] const QSet<int>& pickedComponents() const { return m_componentPicks; }
	void setComponentXray(bool enabled);
	[[nodiscard]] bool componentXray() const { return m_componentXray; }
	[[nodiscard]] QPointF componentScreenPosition(int index);
	[[nodiscard]] int componentAt(const QPointF& point);
	bool pickComponentAt(const QPointF& point, bool toggle = false);
	bool pickComponentAt(const QPointF& point, LevelComponentPick operation);
	bool cycleComponentAt(const QPointF& point, int steps = 1);
	bool cycleComponentSelection(int steps = 1);
	bool componentCycleWheel(const QPointF& point, int delta, Qt::KeyboardModifiers modifiers);
	bool pickComponentBand(const QRectF& band, bool toggle = false);
	bool pickComponentBand(const QRectF& band, LevelComponentPick operation);
	void selectAllComponents();
	void escapeComponents();
	[[nodiscard]] std::array<QPointF,4> componentMoveHandles();
	[[nodiscard]] int componentMoveHandleAt(const QPointF& point);
	bool armComponentMove(const QPointF& point, Qt::KeyboardModifiers modifiers);
	bool requestVertexSnapAt(const QPointF& point);
	[[nodiscard]] bool componentMoveArmed() const { return m_componentNativeArmed; }
	bool beginComponentMove(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	bool updateComponentMove(const QPointF& point) { return updateComponentMove(point,m_componentDragModifiers); }
	bool updateComponentMove(const QPointF& point, Qt::KeyboardModifiers modifiers);
	bool updateComponentModifiers(int key, Qt::KeyboardModifiers modifiers, bool pressed);
	void finishComponentMove(bool commit);
	[[nodiscard]] bool isMovingComponents() const { return m_componentMoving || m_componentGizmo->active() || m_vertexInsertion->active(); }
	[[nodiscard]] LevelVertexInsertion* vertexInsertion() const { return m_vertexInsertion; }
	bool beginVertexInsertion(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	bool hoverVertexInsertion(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	[[nodiscard]] LevelComponentGizmo* componentGizmo() const { return m_componentGizmo; }
	[[nodiscard]] LevelComponentGizmoFrame componentGizmoFrame(const LevelMapVec3& pivot = {});
	bool beginComponentTransform(const QPointF& point);
	bool updateComponentTransform(const QPointF& point) { return m_componentGizmo->updateDrag(point); }
	void finishComponentTransform(bool commit) { m_componentGizmo->finish(commit); }
	// The Levels object manipulator (model_viewport_object_gizmo.cpp;
	// Translate or Rotate), as MapViewport::objectGizmo() has it. A move shows
	// the selection moved with the same offset a camera drag of it uses; a
	// turn shows the controller's dashed wire.
	[[nodiscard]] LevelComponentGizmo* objectGizmo() const { return m_objectGizmo; }
	bool beginObjectTransform(const QPointF& point);
	// NetRadiant Custom's drag-tool gestures and the Build tool in the level
	// camera (model_viewport_plane_drag.cpp, app/level_plane_drag_controller.h):
	// the plane-drag keys move the selected brushes' plane under the pointer
	// along its normal, the extrude keys extrude it, and in Build mode a plain
	// drag on a selected brush extrudes the plane under the pointer and a
	// Shift drag on the selection lays copies end to end. Picks read
	// `document`, which must outlive the camera's use of it (null turns the
	// gestures off); the shell applies the controller's requests.
	[[nodiscard]] LevelPlaneDragController* planeDrag() const { return m_planeDrag; }
	void setPlaneDragDocument(const LevelMapDocument* document);
	void setBuildMode(bool enabled);
	[[nodiscard]] bool buildMode() const { return m_buildMode; }
	[[nodiscard]] ModelVec3 componentMoveDelta() const { return m_componentDelta; }
	[[nodiscard]] bool componentPreviewPending() const { return m_componentPending; }
	// A response to componentMovePreviewChanged. Stale deltas are ignored;
	// a release while validation is pending waits, and Escape still cancels.
	void setComponentPreview(ModelVec3 delta, const QVector<QPair<ModelVec3,ModelVec3>>& edges, const QString& error);
	void setClipMode(bool enabled);
	[[nodiscard]] bool clipMode() const { return m_clipMode; }
	[[nodiscard]] const LevelClipState& clipState() const { return m_clipState; }
	bool setClipState(const LevelClipState& state);
	void setClipPreview(const LevelClipPreview& preview);
	[[nodiscard]] const LevelClipPreview& clipPreview() const { return m_clipPreview; }
	// Resolve a visible mesh triangle to a real brush face. The owner snaps the
	// point on that face, or returns its exact source plane for Match Face.
	void setClipSurfaceResolver(std::function<bool(int,LevelMapVec3*,LevelClipState*)> resolver) { m_clipSurfaceResolver = std::move(resolver); }
	void setClipBoundsResolver(std::function<bool(LevelMapVec3*,LevelMapVec3*)> resolver) { m_clipBoundsResolver = std::move(resolver); }
	[[nodiscard]] QPointF clipPointPosition(int index);
	[[nodiscard]] int clipPointAt(const QPointF& position);
	bool beginClipPoint(const QPointF& position);
	bool moveClipPoint(const QPointF& position, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	bool updateClipPointModifiers(int key, Qt::KeyboardModifiers modifiers, bool pressed);
	void finishClipPoint(bool accept);
	bool matchClipFace(const QPointF& position);
	void removeLastClipPoint();
	void requestClip();
	void setClipPreferences(const LevelClipperPreferences& preferences) { m_clipPreferences = preferences; }
	bool activateClipDoubleClick();
	// Externally owned scene selection. This opt-in tool never edits mesh/source
	// state: the owner applies the requested bounds through its document service.
	void setSelectionResizeBox(const ResizeBox& box, const QHash<int,BoxResizePoint>& pointOrigins = {}, int axes = 7);
	void clearSelectionResizeBox();
	// TrenchBroom's Scale tool: edge and corner handles besides the faces'
	// (handles 6 to 25, core/box_resize.h). Off, only the six faces show.
	void setSelectionResizeBoxHandles(bool all);
	[[nodiscard]] bool selectionResizeBoxHandles() const { return m_selectionResizeAllHandles; }
	// Handle points; absent (NaN) where a handle is not offered.
	[[nodiscard]] std::array<QPointF,kBoxResizeHandles> selectionResizeHandles();
	[[nodiscard]] std::array<QRectF,6> selectionResizeLabels();
	[[nodiscard]] int selectionResizeHandleAt(const QPointF& point);
	bool beginSelectionResize(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	// Shift keeps the other axes' proportions and Alt resizes about the centre,
	// as TrenchBroom's Scale tool does; a key change applies at once.
	bool updateSelectionResize(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	bool updateSelectionResizeModifiers(Qt::KeyboardModifiers modifiers);
	void finishSelectionResize(bool commit);
	[[nodiscard]] bool isResizingSelection() const { return m_selectionResizeHandle >= 0; }
	[[nodiscard]] bool selectionResizeValid() const { return m_selectionResizeValid; }
	[[nodiscard]] ResizeBox selectionResizeBox() const { return isResizingSelection() ? m_selectionResizePreview : m_selectionResizeBox; }
	// TrenchBroom's Shear Tool in the camera: the box keeps its six labelled
	// face handles, and a face dragged slides that side of the selection
	// while the opposite side stays. A side face slides sideways, or up and
	// down with Alt; a top or bottom face anywhere in its plane. The slide
	// snaps to the move grid and previews as a dashed wire of the edges the
	// owner hands over when the drag begins; release asks the owner to apply
	// it (selectionShearRequested).
	void setSelectionShearMode(bool on);
	[[nodiscard]] bool selectionShearMode() const { return m_selectionShearMode; }
	// How far the dragged side slides, all zero without a shear drag.
	[[nodiscard]] BoxResizePoint selectionShearOffset() const { return m_selectionShearOffset; }
	void setSelectionShearPreviewEdges(const QVector<QPair<LevelMapVec3,LevelMapVec3>>& edges);
	[[nodiscard]] qsizetype selectionShearPreviewEdgeCount() const { return m_selectionShearEdges.size(); }

	// Opt-in level construction tool. Drafts contain only bounds; the owner
	// creates geometry through its shared, undoable document service.
	void setBrushDrawTool(bool enabled);
	[[nodiscard]] bool brushDrawTool() const { return m_brushDrawTool; }
	bool setBrushDrawPlane(int axis, double base, double depth,
		Qt::KeyboardModifiers square = Qt::NoModifier, Qt::KeyboardModifiers cube = Qt::NoModifier, int direction = 1);
	bool setBrushDrawPlaneFromSurface(const QPointF& point);
	[[nodiscard]] int brushDrawAxis() const { return m_brushDraw.axis; }
	[[nodiscard]] int brushDrawDirection() const { return m_brushDraw.direction; }
	[[nodiscard]] double brushDrawBase() const { return m_brushDraw.base; }
	[[nodiscard]] double brushDrawDepth() const { return m_brushDraw.depth; }
	bool beginBrushDraw(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	bool updateBrushDraw(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	bool adjustBrushDrawDepth(int steps);
	void finishBrushDraw(bool commit);
	[[nodiscard]] bool isDrawingBrush() const { return m_brushDrawing; }
	[[nodiscard]] bool brushDrawValid() const { return m_brushDrawValid; }
	[[nodiscard]] ResizeBox brushDrawBox() const { return m_brushDrawBox; }

	// The Assemble Brush tool (model_viewport_assemble.cpp): clicks put grid
	// points on brush faces, or on the construction plane where no face is
	// under the pointer; a drag from a face draws a grid rectangle on its
	// plane; Shift-drag extrudes a flat outline; double-click adds a face's
	// corners. The owner shares the points with the plan views, checks the
	// hull and creates the brush through its undoable document service.
	void setBrushAssembleTool(bool enabled);
	[[nodiscard]] bool brushAssembleTool() const { return m_assembleTool; }
	bool setBrushAssembleState(const LevelBrushAssembleState& state);
	[[nodiscard]] const LevelBrushAssembleState& brushAssembleState() const { return m_assembleState; }
	void setBrushAssemblePreview(const LevelBrushAssemblePreview& preview);
	[[nodiscard]] const LevelBrushAssemblePreview& brushAssemblePreview() const { return m_assemblePreview; }
	// Resolve a visible mesh triangle to its brush face's plane and corners.
	void setBrushAssembleSurfaceResolver(std::function<bool(int,LevelBrushAssembleSurface*)> resolver) { m_assembleSurfaceResolver = std::move(resolver); }
	bool beginBrushAssemble(const QPointF& point, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	bool updateBrushAssemble(const QPointF& point);
	void finishBrushAssemble(bool commit);
	[[nodiscard]] bool isAssemblingBrush() const { return m_assembleGesture != 0; }
	bool addBrushAssembleFace(const QPointF& point);
	void removeLastBrushAssemblePoint();
	void clearBrushAssemblePoints();
	void requestBrushAssemble();
	[[nodiscard]] QPointF brushAssemblePointPosition(int index);
	[[nodiscard]] QString brushAssembleSummary(bool full = true) const;

	[[nodiscard]] QString hoverSummary() const;
	[[nodiscard]] QStringList statusLines() const;
	// One line for the readout under the viewport: frame, animation, playback,
	// and skin. Counts are left to the in-view overlay.
	[[nodiscard]] QString playbackSummary() const;
	[[nodiscard]] QString accessibleSummary() const;
	// Read-only hit query in widget coordinates, also used by automation/tests.
	// Returns no hit until the worker has presented the current camera/pose.
	// Wireframe preparation is asynchronous too; renderCompleted announces it.
	[[nodiscard]] ModelViewportHit hitAt(const QPointF& point);
	// Exact point and camera-facing normal on a current rendered triangle.
	// Editing drafts, disabled views and stale render buffers cannot be sampled.
	bool surfacePointAt(const QPointF& point, CameraSurfacePoint* surface, int* triangle = nullptr);
	[[nodiscard]] bool isRendering() const;
	// The mesh shown is older than what it stands for: its owner is building
	// the next one (the Levels camera after every map edit). The view stays
	// enabled, focused and flyable; only what reads the scene under the
	// pointer waits. Picks and edits refuse as they do while a frame renders,
	// a click made meanwhile is taken up once the new scene is shown, and
	// gestures that were editing the old scene end.
	void setSceneStale(bool stale);
	[[nodiscard]] bool sceneStale() const { return m_sceneStale; }
	// Enabled, and showing the scene as it now is.
	[[nodiscard]] bool acceptsSceneInput() const { return isEnabled() && !m_sceneStale; }
	// The renderer behind the last frame, such as "Vulkan 1.3.290 · <device>",
	// or empty before the first; and why the last frame could not be drawn.
	[[nodiscard]] QString renderDeviceSummary() const { return m_renderDeviceSummary; }
	[[nodiscard]] QString renderError() const { return m_rasterError; }
	// Draws again on the current backend, after the 3D renderer changed.
	void resetRendering();
	// How the view answers the mouse and keys, said after the summary.
	void setControlsHelp(const QString& text);

	// Modeller interaction helpers: the ray through a widget point, a model
	// point's widget position (false behind a perspective camera or with no
	// mesh), and the direction the camera looks into the scene.
	[[nodiscard]] ModelPickRay viewRay(const QPointF& point);
	void rememberCommandPointer(const QPointF& point) { m_commandPointer = point; m_hasCommandPointer = QRectF(rect()).contains(point); }
	[[nodiscard]] QPointF commandPosition() const {
		return m_hasCommandPointer && QRectF(rect()).contains(m_commandPointer) ? m_commandPointer : QPointF(width()*0.5, height()*0.5);
	}
	bool projectToView(const ModelVec3& point, QPointF* screen);
	// A world segment on screen, its far end cut at the near plane; false
	// when it lies wholly behind the camera.
	bool projectSegmentToView(const ModelVec3& a, const ModelVec3& b, QPointF* screenA, QPointF* screenB);
	// The level camera's UV tool (app/level_camera_uv_tool.h): `triangles`
	// (indices as surfacePointAt() gives them) shown with the texture
	// coordinates `texCoordAt` gives each corner's position, in place of the
	// mesh's own, while a drag previews. Picks, tools and the view are left
	// alone; clearTexCoordPreview() puts the mesh's own back, and a new mesh
	// drops the preview. The triangles must own their corners, as a level
	// mesh's polygons do: only their uvs are rewritten in the GPU corners.
	void setTexCoordPreview(const QVector<int>& triangles, const std::function<QPointF(const ModelVec3&)>& texCoordAt);
	void setTexCoordPreview(const QVector<int>& triangles, const std::function<QPointF(int triangleOffset, int cornerIndex, const ModelVec3&)>& texCoordAt);
	void clearTexCoordPreview();
	[[nodiscard]] bool texCoordPreviewActive() const { return !m_texCoordBackup.isEmpty(); }
	[[nodiscard]] ModelVec3 viewForward();
	// The camera's screen-right and screen-up directions in model space.
	void viewAxes(ModelVec3* right, ModelVec3* up);
	// Edit-surface vertex positions and occlusion from the latest completed
	// render; null until one completes. Shared and immutable.
	[[nodiscard]] std::shared_ptr<const ModelVertexProjection> editVertexProjection() const { return m_rasterVertices; }
	// Owner-drawn overlay (selection boxes, the 3D cursor, tool guides), painted
	// last in widget coordinates. An empty function removes it.
	void setOverlayPainter(std::function<void(QPainter&)> painter);
	// Animation guides drawn over the mesh and under the edit overlays, in
	// widget coordinates: the Mesh Editor's onion skin of neighbouring frames.
	// An empty function removes it.
	void setAnimationOverlayPainter(std::function<void(QPainter&)> painter);
	// How much of a dragged move, rotate or scale the preview of selected
	// vertices shows in each frame, 0 to 1 (frames past the end show none);
	// empty shows all of it everywhere. The Mesh Editor's frame range scope
	// passes each frame's falloff weight, so the displayed frame previews what
	// the edit will do there. Handles still follow the full drag.
	void setEditPreviewWeights(QVector<double> weights);
	[[nodiscard]] double editPreviewWeight() const;
	// Skin painting in this view (model_viewport_skin_paint.cpp): while a
	// handler is set, a plain left-button drag goes to it as a stroke instead
	// of selecting, Escape cancels the stroke, and the other buttons still
	// turn and move the view. An empty function ends it.
	void setSkinPaintHandler(std::function<bool(ModelViewportStrokePhase, const QPointF&)> handler);
	[[nodiscard]] bool skinPaintEnabled() const { return bool(m_skinPaintHandler); }
	[[nodiscard]] bool skinPainting() const { return m_skinPainting; }
	// The camera as a paint projection in widget pixels (orthographic or
	// perspective); false without a mesh.
	bool skinPaintProjection(ModelSkinPaintProjection* projection);
	// Shows what `source` shows (mesh, frame, shading, skins, selection and
	// overlays) through this viewport's own camera: the modeller's mirror
	// panes (model_viewport_mirror.cpp).
	void mirrorDisplayFrom(const ModelViewport& source);
	// A name shown first in the heads-up line, such as "Top" for a four-view
	// pane (model_viewport_mirror.cpp); empty shows none.
	void setViewLabel(const QString& label);
	[[nodiscard]] QString viewLabel() const { return m_viewLabel; }
	// Where the heads-up tags go at the current size, font and direction, as
	// paintHud places them. Overlays such as the modeller's navigation gizmo
	// keep clear of these bounds.
	[[nodiscard]] ViewportHudLayout hudLayout() const;

	[[nodiscard]] QSize sizeHint() const override;
	[[nodiscard]] QSize minimumSizeHint() const override;

Q_SIGNALS:
	void texturedSelectionClearRequested();
	void surfaceToolChanged();
	void surfaceStrokeBegan();
	void surfaceTouched(int triangle);
	void surfaceStrokeEnded(bool commit);
	void surfaceSampleRequested(int triangle);
	void surfacePaintRequested(int triangle);
	void surfacePasteRequested(int triangle, CameraMaterialGesture action);
	void materialStrokeBegan();
	void materialStrokeTouched(int triangle, CameraMaterialGesture action);
	void materialStrokeEnded(bool commit);
	void surfaceActionMessage(const QString& message);
	void renderCompleted();
	void frameChanged(int frame);
	void animationChanged(const QString& name);
	void playbackChanged(bool playing);
	// A request to play that reduced motion turned down, with the reason.
	void playbackRefused(const QString& reason);
	void mdlPlaybackChanged();
	void viewChanged();
	void hoverChanged(const QString& summary);
	// A left click that did not turn into an orbit, landing on a triangle;
	// indexes as in ModelViewportHit.
	void triangleClicked(int surface, int triangle);
	void groupActivationRequested(int triangle);
	// Every left click that did not drag, with what its keys ask for
	// (`pick` is a ModelViewportPick); -1 for the triangle over empty space.
	void trianglePicked(int surface, int triangle, int pick);
	void edgePicked(int surface, int a, int b, int pick);
	void vertexPicked(int surface, int vertex, int pick);
	void tagPicked(const QString& name, int pick);
	void jointPicked(const QString& name, int pick);
	void jointPreviewRejected(const QString& message);
	void collisionPicked(const QString& name, int pick);
	void editTransformActiveChanged(bool active);
	void editTransformPreviewChanged();
	void editTransformRequested(const slopstudio::ModelTransform& transform);
	void editMoveActiveChanged(bool active);
	void editMovePreviewChanged(double dx, double dy, double dz);
	void editMoveRequested(double dx, double dy, double dz);
	// A right click that did not drag, where the controls leave the right
	// button's click to a menu.
	void contextMenuRequested(const QPoint& position);
	void lookingChanged(bool looking);
	// A drag of the highlighted triangles finished: how far they went, in
	// mesh units, snapped to the move grid. Never all zero.
	void moveRequested(double dx, double dy, double dz);
	// Same drag released with Ctrl held: duplicate the selection at the offset
	// as one undo step. Never all zero.
	void duplicateMoveRequested(double dx, double dy, double dz);
	// A palette or texture tile dropped onto the 3D camera at `viewPoint`.
	void paletteDropped(const QString& payload, const QPointF& viewPoint);
	void selectionResizeRequested(const slopstudio::ResizeBox& box);
	// A shear drag released: the side `axis` (0 to 2) on `side` (-1 its
	// minimum, +1 its maximum) slid by dx, dy, dz. Never all zero.
	void selectionShearRequested(int axis, int side, double dx, double dy, double dz);
	void selectionResizeActiveChanged(bool active);
	void selectionResizePreviewChanged();
	void brushDrawToolChanged();
	void brushDrawActiveChanged(bool active);
	void brushDrawPreviewChanged();
	void brushDrawRequested(const slopstudio::ResizeBox& box);
	void componentPicksChanged();
	void componentModeExitRequested();
	void componentMoveActiveChanged(bool active);
	void vertexSnapRequested(int handle);
	void componentMovePreviewChanged(const slopstudio::ModelVec3& delta);
	void componentMoveRequested(const slopstudio::ModelVec3& delta);
	void clipStateChanged();
	void clipModeChanged(bool enabled);
	void clipRequested();
	void brushAssembleToolChanged(bool enabled);
	void brushAssembleStateChanged();
	void brushAssembleRequested();
	void escapeActiveToolRequested();

protected:
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseDoubleClickEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void keyReleaseEvent(QKeyEvent* event) override;
	void focusOutEvent(QFocusEvent* event) override;
	bool event(QEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
	void leaveEvent(QEvent* event) override;
	void dragEnterEvent(QDragEnterEvent* event) override;
	void dragMoveEvent(QDragMoveEvent* event) override;
	void dragLeaveEvent(QDragLeaveEvent* event) override;
	void dropEvent(QDropEvent* event) override;

private:
	void paintBrushAssemble(QPainter& painter);
	bool brushAssembleSurfaceAt(const QPointF& point, LevelBrushAssembleSurface* surface, LevelMapVec3* hit);
	void updateBrushAssembleHover(const QPointF& point, Qt::KeyboardModifiers modifiers);
	void updateBrushAssembleReadout();
	bool m_assembleTool = false;
	// 0 none, 1 a click or face rectangle, 2 an outline extrusion.
	int m_assembleGesture = 0;
	bool m_assembleDragged = false;
	bool m_assembleChanging = false;
	bool m_assembleHoverOutline = false;
	QPointF m_assemblePress;
	LevelMapVec3 m_assembleAnchor;
	LevelBrushAssembleSurface m_assembleSurface;
	LevelBrushAssembleState m_assembleState, m_assembleBefore;
	// The points' shape without the hull: the flat outline Shift-drag picks.
	LevelBrushAssembleOutline m_assembleOutline;
	LevelBrushAssemblePreview m_assemblePreview;
	QString m_assembleMessage;
	std::function<bool(int,LevelBrushAssembleSurface*)> m_assembleSurfaceResolver;
	void paintClip(QPainter& painter);
	[[nodiscard]] QString clipSummary() const;
	bool chooseCameraClipAxis(LevelClipState* state,bool preserveAxis);
	void startClipPointDrag(const QPointF& position);
	void updateClipReadout();
	bool m_clipMode = false;
	LevelClipperPreferences m_clipPreferences;
	bool m_clipAdding = false;
	bool m_clipChanging = false;
	int m_clipGrabbed = -1;
	QPointF m_clipPress, m_clipLastPoint;
	LevelClipPointDrag m_clipPointDrag;
	QString m_clipMovementMessage;
	LevelClipState m_clipState, m_clipBefore;
	LevelClipPreview m_clipPreview;
	std::function<bool(int,LevelMapVec3*,LevelClipState*)> m_clipSurfaceResolver;
	std::function<bool(LevelMapVec3*,LevelMapVec3*)> m_clipBoundsResolver;
	void paintComponents(QPainter& painter);
	[[nodiscard]] QString componentSummary() const;
	bool componentVisible(int index);
	bool componentVisibleAt(int index, const QPointF& screen);
	bool componentPivot(ModelVec3* result) const;
	void announceComponentPicks();
	int m_componentMode = 0;
	bool m_componentSplit = false;
	int m_componentExtrusion = 0;
	bool m_componentNumeric = false;
	bool m_groupContextPicking = false;
	QString m_groupContextLabel;
	int m_texturedSurfaceCount = 0;
	double m_componentExtrusionDistance = 0;
	LevelMapVec3 m_componentExtrusionNormal;
	QVector<LevelMapVec3> m_componentExtrusionVertices;
	bool m_componentHandlesLimited = false;
	LevelComponentGizmo* m_componentGizmo = nullptr;
	LevelComponentGizmo* m_objectGizmo = nullptr;
	[[nodiscard]] bool objectGizmoShown() const;
	void syncObjectGizmoPreview();
	void paintObjectGizmo(QPainter& painter);
	// The drag-tool gestures and Build tool (model_viewport_plane_drag.cpp).
	LevelPlaneDragController* m_planeDrag = nullptr;
	const LevelMapDocument* m_planeDragDocument = nullptr;
	bool m_buildMode = false, m_planeDragClick = false;
	QPointF m_planeDragPress;
	Qt::KeyboardModifiers m_planeDragKeys = Qt::NoModifier;
	bool planeDragMousePress(QMouseEvent* event);
	bool planeDragMouseMove(QMouseEvent* event);
	bool planeDragMouseRelease(QMouseEvent* event);
	void paintPlaneDrag(QPainter& painter);
	LevelVertexInsertion* m_vertexInsertion = nullptr;
	QVector<ModelVec3> m_componentPositions;
	QSet<int> m_componentPicks;
	LevelComponentCycleCursor m_componentCycle;
	bool m_componentXray = false, m_componentMoving = false, m_componentPending = false;
	bool m_componentReleasePending = false, m_componentValid = false, m_componentBanding = false;
	QPointF m_componentPress, m_componentBandEnd;
	LevelComponentPick m_componentBandOperation = LevelComponentPick::Replace;
	QVector<QString> m_componentGeometryKeys;
	ModelMoveDrag m_componentDrag;
	bool m_componentNativeArmed = false, m_componentWorldDrag = false;
	LevelComponentDrag m_componentAxisDrag;
	QPointF m_componentLastPoint, m_componentNativePress;
	Qt::KeyboardModifiers m_componentDragModifiers = Qt::NoModifier, m_componentNativeModifiers = Qt::NoModifier;
	ModelVec3 m_componentDelta;
	QString m_componentError;
	QVector<QPair<ModelVec3,ModelVec3>> m_componentPreviewEdges;
	void paintBrushDraw(QPainter& painter);
	[[nodiscard]] QString brushDrawSummary(bool describeControls = true) const;
	bool m_brushDrawTool = false, m_brushDrawing = false, m_brushDrawValid = false;
	BoxDrawDrag m_brushDraw;
	ResizeBox m_brushDrawBox;
	QPointF m_brushDrawPoint;
	Qt::KeyboardModifiers m_brushSquareModifiers, m_brushCubeModifiers, m_brushDrawModifiers;
	double m_brushWheelRemainder = 0;
public:
	// Render-worker types, defined in model_viewport_p.h and shared with
	// model_viewport_render.cpp; not part of the widget's interface.
	struct Palette;
	struct RasterWork;
	struct GeometryKey;
	struct GpuGeometry;
	struct FlagsKey;
	struct GpuFlags;
	struct GpuWireGeometry;
	struct GpuWireFlags;
	struct TagOverlay {
		QString name;
		QPointF centre;
		// Three ordinary and three selected axis tips, projected with the mesh.
		std::array<QPointF, 6> tips;
	};
	struct CollisionOverlay {
		QString name;
		QVector<QLineF> edges;
	};
	struct JointOverlay {
		QString name;
		QPointF centre;
		QVector<QLineF> segments;
		double depth = 0;
		bool visible = false, affected = false;
	};
	// Camera basis in model space. `eye` points from the model centre towards
	// the camera, so a face is turned towards the viewer when its normal has a
	// positive dot product with it.
	struct Camera {
		ModelVec3 right;
		ModelVec3 up;
		ModelVec3 eye;
		ModelVec3 light;
		QPointF origin;
		double scale = 1.0;
		// Perspective only: where the camera stands, where it looks, and the
		// distance from the eye to the picture plane, in pixels.
		ModelVec3 position;
		ModelVec3 forward;
		double focal = 1.0;
	};
	// Flattened triangle list for the whole mesh, built once per mesh rather
	// than once per frame or per paint.
	struct MeshTriangle {
		int surface = 0;
		int a = 0;
		int b = 0;
		int c = 0;
	};

private:
	int materialStrokeTriangleAt(const QPointF& point) const;
	// What a drag of the pressed button does, settled once it moves.
	enum class DragAction {
		None,
		Orbit,
		Look,
		Pan,
		Drive,
		Zoom,
		Move,
	};
	// One held key's share of a fly or drive step.
	using KeyMotion = CameraKeyMotion;

	void rebuildMeshTriangles();
	void invalidateProjection();
	void invalidateRaster(bool retire = false);
	void invalidateVertexOverlay();
	void ensureProjection();
	[[nodiscard]] Camera buildCamera() const;
	[[nodiscard]] QPointF projectPoint(const Camera& camera, const ModelVec3& point, double* depthOut) const;
	// Perspective helpers: a mesh point in view space (x right, y up, z along
	// the view), a view-space point on screen, and a segment clipped to the
	// near plane. projectSegment() works in both modes.
	void toView(const ModelVec3& point, double* x, double* y, double* z) const;
	[[nodiscard]] QPointF fromView(double x, double y, double z) const;
	bool projectSegment(const ModelVec3& a, const ModelVec3& b, QPointF* screenA, QPointF* screenB, bool clipFar = true) const;
	// Cuts a world segment at the far clip, as the GPU frame does; false when
	// all of it lies beyond. Leaves it alone without a far clip.
	bool clipSegmentToFarClip(ModelVec3* a, ModelVec3* b) const;
	// Cancels every in-flight navigation, edit, resize, gizmo, clip, brush and
	// stroke gesture cleanly on focus/window/ungrab/hide/disable transitions.
	void cancelAllInteractions(bool includeSurfaceStroke = true);
	[[nodiscard]] ModelVec3 viewDirection() const;
	// The world direction through a point of the widget.
	[[nodiscard]] ModelVec3 pickDirection(const QPointF& viewPoint) const;
	// What an orbit started at `viewPoint` turns about: the surface under the
	// pointer, or a point along the pointer's ray at the focus distance.
	[[nodiscard]] ModelVec3 orbitPivotAt(const QPointF& viewPoint) const;
	[[nodiscard]] DragAction dragActionFor(Qt::MouseButton button, Qt::KeyboardModifiers modifiers) const;
	void applyDrag(DragAction action, const QPointF& delta);
	void orbitPerspective(double yawDelta, double pitchDelta);
	void panPerspective(const QPointF& delta);
	void zoomPerspective(double notches);
	void dolly(double notches, const QPointF& anchor);
	void pickAt(const QPointF& viewPoint, Qt::KeyboardModifiers modifiers);
	// A frame is being drawn or is due: the camera, the pose or a colour changed.
	[[nodiscard]] bool frameInFlight() const;
	// The frame on screen was drawn from the camera as it now stands, so the
	// triangle under a point is the one the user sees there.
	[[nodiscard]] bool presentedFrameCurrent() const;
	// The click pickAt() could not answer yet, once its frame is on screen.
	void runPendingPick();
	// Moving the selection: where the pointer's ray meets the plane the drag
	// runs in (level through the grabbed point, or upright facing the camera
	// with Alt), and the offset so far.
	bool movePlanePoint(const QPointF& viewPoint, ModelVec3* point) const;
	void updateMoveModifiers(Qt::KeyboardModifiers modifiers);
	void updateMove(const QPointF& viewPoint);
	void cancelMove();
	[[nodiscard]] QString moveDragSummary() const;
	void paintMoveReadout(QPainter& painter, const Palette& palette) const;
	void paintDropPreview(QPainter& painter, const Palette& palette) const;
	void rebuildKeyMotions();
	[[nodiscard]] int resolvedMotionKey(int key, Qt::KeyboardModifiers modifiers) const;
	[[nodiscard]] bool claimsKey(int key, Qt::KeyboardModifiers modifiers) const;
	[[nodiscard]] bool claimsLookToggle(int key, Qt::KeyboardModifiers modifiers) const;
	void flyStep();
	[[nodiscard]] double flySpeed() const;
	[[nodiscard]] double automaticFlySpeed() const;
	void frameModelPerspective();
	[[nodiscard]] QString accessibleSummaryWithoutHelp() const;
	[[nodiscard]] ModelViewportHit hitTest(const QPointF& viewPoint) const;
	// The presented frame's triangle at a point, exact to the point rather
	// than to the pixel's centre (see the definition).
	[[nodiscard]] int presentedTriangleAt(const QPointF& viewPoint) const;
	void applyOrbitDelta(double yawDelta, double pitchDelta);
	void applyPanDelta(const QPointF& delta);
	void applyZoomFactor(double factor, const QPointF& anchor);
	void announceView();
	void updatePlaybackTimer();
	void resetPlaybackClock();
	void applyAnimationSample(const ModelAnimationSample& sample);
	void applyMdlSample(const ModelMdlPlaybackSample& sample);
	[[nodiscard]] bool canAnimate() const;
	[[nodiscard]] QString mdlPlaybackSummary() const;
	[[nodiscard]] QString interpolationWarning() const;
	[[nodiscard]] QString effectiveRenderModeName() const;
	void advanceFrame();
	void paintEmptyState(QPainter& painter, const Palette& palette) const;
	void paintNoGeometryState(QPainter& painter, const Palette& palette) const;
	void paintGround(QPainter& painter, const Palette& palette) const;
	void paintAxes(QPainter& painter, const Palette& palette) const;
	[[nodiscard]] QRectF orientationGizmoRect() const;
	[[nodiscard]] int orientationGizmoHit(const QPointF& point, bool* positiveOut = nullptr) const;
	void paintOrientationGizmo(QPainter& painter, const Palette& palette) const;
	void snapCameraToAxis(int axis, bool positive);
	void paintTriangles(QPainter& painter, const Palette& palette);
	[[nodiscard]] Palette currentPalette() const;
	void startRasterWorkIfNeeded(const Palette* paletteOverride = nullptr);
	void scheduleRasterDispatch();
	void ensurePresentedIds() const;
	void scheduleIdsSettle();
	void populatePresentedIdsAsync();
	[[nodiscard]] bool isNavigatingContinuously() const;
	[[nodiscard]] GeometryKey currentGeometryKey(bool textured, bool moving) const;
	[[nodiscard]] FlagsKey currentFlagsKey() const;
	// What the view says when its last frame failed: the renderer's reason
	// and where to choose another.
	[[nodiscard]] QString renderFailureText() const;
	[[nodiscard]] static std::shared_ptr<const GpuGeometry> buildGpuGeometry(const RasterWork& work);
	[[nodiscard]] static std::shared_ptr<const GpuFlags> buildGpuFlags(const RasterWork& work);
	[[nodiscard]] static std::shared_ptr<const GpuWireGeometry> buildGpuWireGeometry(const RasterWork& work, const GpuGeometry& geometry);
	[[nodiscard]] static std::shared_ptr<const GpuWireFlags> buildGpuWireFlags(const RasterWork& work, const GpuWireGeometry& wire);
	static void computeTriangleCounts(const RasterWork& work, int* visibleOut, int* culledOut);
	static bool renderIdsOnly(const RasterWork& work, QByteArray* sourceBytesOut, const std::atomic_bool* cancelled = nullptr);
	static void renderGpu(RasterWork& work);
	static void renderVertexOverlay(RasterWork& work);
	static void prepareJointPreview(RasterWork& work);
	static void renderJointOverlays(RasterWork& work);
	void paintJointOverlays(QPainter& painter);
	[[nodiscard]] QString jointSummary() const;
	// The hovered triangle's outline in widget coordinates, clipped to the
	// perspective camera's near plane; empty when it cannot be seen.
	[[nodiscard]] QPolygonF triangleOutline(int triangle) const;
	void paintOverlay(QPainter& painter, const Palette& palette) const;
	void paintAxisLabels(QPainter& painter, const Palette& palette) const;
	// Corner readouts in the style of idStudio's model view: render mode in the
	// top-left; file, frame, and geometry counts in the top-right.
	void paintHud(QPainter& painter, const Palette& palette) const;
	void hudParts(QStringList* leftOut, QStringList* rightOut) const;
	[[nodiscard]] ViewportHudLayout hudLayoutFor(const QPaintDevice* device) const;
	void paintEditOverlays(QPainter& painter);
	void paintSelectionResize(QPainter& painter);
	[[nodiscard]] std::array<QRectF, 6> selectionResizeLabelsFor(const std::array<QPointF, kBoxResizeHandles>& handles) const;
	void restoreIdleCursor();
	void paintLinkedGroups(QPainter& painter, const Palette& palette);
	void paintGuideLines(QPainter& painter, const Palette& palette);
	[[nodiscard]] BoxResizeRay selectionResizeRay(const QPointF& point) const;
	[[nodiscard]] QString selectionResizeSummary(bool describeControls = true) const;
	[[nodiscard]] QVector<TagOverlay> projectTagOverlays() const;
	[[nodiscard]] QVector<CollisionOverlay> projectCollisionOverlays() const;
	void paintCollisionOverlays(QPainter& painter) const;
	[[nodiscard]] bool editPivot(ModelVec3* pivot) const;
	[[nodiscard]] double editGizmoRadius(ModelVec3 pivot) const;
	[[nodiscard]] ModelVec3 editVertexPosition(int surface, int vertex) const;
	[[nodiscard]] ModelPickRay editRay(const QPointF& point) const;
	[[nodiscard]] ModelVec3 editGizmoAxis(int axis) const;
	[[nodiscard]] ModelVec3 editGizmoCoordinates(ModelVec3 vector) const;
	[[nodiscard]] ModelPickRay editGizmoRay(const QPointF& point) const;

	ModelMesh m_mesh;
	ResizeBox m_selectionResizeBox, m_selectionResizePreview;
	BoxResizeDrag m_selectionResizeDrag;
	QHash<int,BoxResizePoint> m_selectionResizeOrigins;
	bool m_selectionResizeEnabled = false, m_selectionResizeValid = false;
	int m_selectionResizeHandle = -1, m_selectionResizeAxes = 7;
	bool m_selectionResizeAllHandles = false;
	QPointF m_selectionResizePoint;
	Qt::KeyboardModifiers m_selectionResizeModifiers = Qt::NoModifier;
	// The camera Shear Tool's drag: the slide so far, the part settled before
	// the last Alt change, the line or plane it follows, and the wire it moves.
	bool m_selectionShearMode = false, m_selectionShearVertical = false;
	BoxResizePoint m_selectionShearOffset{}, m_selectionShearBase{};
	ModelMoveDrag m_selectionShearDrag;
	QVector<QPair<LevelMapVec3,LevelMapVec3>> m_selectionShearEdges;
	// Cache for selectionResizeHandles() so one paintEvent never recomputes 26 ray probes 4x.
	quint64 m_resizeHandlesCacheRevision = 0;
	bool m_resizeHandlesCacheValid = false;
	bool m_resizeHandlesCacheAll = false;
	bool m_resizeHandlesCacheShear = false;
	bool m_resizeHandlesCacheActive = false;
	int m_resizeHandlesCacheAxes = 0;
	double m_resizeHandlesCacheGrid = 0.0;
	ResizeBox m_resizeHandlesCacheBox{};
	std::array<QPointF, kBoxResizeHandles> m_resizeHandlesCache{};
	bool beginSelectionShearDrag(const QPointF& point, bool vertical);
	bool m_hasMesh = false;
	QImage m_skin;
	bool m_skinHasAlpha = false;
	QHash<int, QImage> m_surfaceSkins;
	QSet<int> m_surfaceSkinAlpha;
	QHash<int, QImage> m_gameSkins, m_gameGlows;
	QSet<int> m_gameSkinAlpha;
	bool m_gameNearest = false;

	QVector<MeshTriangle> m_meshTriangles;
	// Bumped whenever m_mesh is replaced, so cached GPU uploads never outlive it.
	quint64 m_meshRevision = 0;
	quint64 m_highlightedRevision = 0;
	quint64 m_flagsRevision = 0;
	quint64 m_renderOwner = 0;
	std::shared_ptr<const GpuGeometry> m_gpuGeometry;
	std::shared_ptr<const GpuFlags> m_gpuFlags;
	std::shared_ptr<const GpuWireGeometry> m_gpuWireGeometry;
	std::shared_ptr<const GpuWireFlags> m_gpuWireFlags;
	QString m_meshSourceFileName;
	mutable QStringList m_hudCacheLeft;
	mutable QStringList m_hudCacheRight;
	mutable QRect m_hudCacheRect;
	mutable QFont m_hudCacheFont;
	mutable Qt::LayoutDirection m_hudCacheDir = Qt::LeftToRight;
	mutable double m_hudCacheDpr = 0.0;
	mutable bool m_hudCacheHighContrast = false;
	mutable QRgb m_hudCacheText = 0;
	mutable QRgb m_hudCacheBg = 0;
	mutable ViewportHudLayout m_hudCacheLayout;
	mutable QImage m_hudLeadingPill;
	mutable QPoint m_hudLeadingPos;
	mutable QImage m_hudTrailingPill;
	mutable QPoint m_hudTrailingPos;
	QString m_rasterError;
	QString m_renderDeviceSummary;
	quint64 m_renderGeneration = 0;
	ModelRenderFrame m_raster;
	QImage m_vertexOverlay;
	std::shared_ptr<const ModelVertexProjection> m_rasterVertices;
	QVector<TagOverlay> m_rasterTags;
	QVector<CollisionOverlay> m_rasterCollision;
	QVector<JointOverlay> m_rasterJoints;
	QString m_editJoint, m_jointPreviewError;
	bool m_showJoints = false, m_jointPicking = false, m_xrayJoints = true, m_jointDescendants = true;
	bool m_mirroredJointPreview = false;
	bool m_showCollision = false;
	bool m_collisionPicking = false;
	QString m_editCollision;
	QSize m_rasterLogicalSize;
	bool m_rasterDirty = true;
	bool m_rasterFailed = false;
	bool m_sceneStale = false;
	// A click that arrived before its frame did: kept while the camera stays
	// where it was (the projection revision it was made under).
	struct PendingPick {
		bool valid = false;
		QPointF point;
		Qt::KeyboardModifiers modifiers = Qt::NoModifier;
		quint64 projectionRevision = 0;
	};
	PendingPick m_pendingPick;
	quint64 m_rasterRevision = 0;
	quint64 m_baseRasterRevision = 0;
	quint64 m_rasterContentRevision = 0;
	QThreadPool m_rasterPool;
	QTimer* m_rasterDispatchTimer = nullptr;
	QTimer* m_idsSettleTimer = nullptr;
	QElapsedTimer m_lastCameraChangeClock;
	bool m_rapidCameraMotion = false;
	bool m_idsRefreshRunning = false;
	bool m_rasterRunning = false;
	std::shared_ptr<RasterWork> m_rasterWork;
	std::shared_ptr<RasterWork> m_presentedRaster;
	std::shared_ptr<RasterWork> m_materialStrokeRaster;
	QHash<int, QImage> m_materialStrokeSkins;
	QVector<int> m_materialStrokeHighlights;
	Qt::MouseButton m_materialStrokeButton = Qt::NoButton;
	bool m_materialStrokePreviewChange = false;
	bool m_materialStrokePreviewChanged = false;

	Camera m_camera;
	ModelVec3 m_center;
	double m_radius = 64.0;
	double m_yaw = 30.0;
	double m_pitch = 20.0;
	double m_scale = 1.0;
	QPointF m_pan;
	bool m_projectionDirty = true;
	quint64 m_projectionRevision = 0;
	double m_cachedPixelRatio = 1.0;
	int m_visibleTriangles = 0;
	int m_culledTriangles = 0;

	ModelViewportRenderMode m_renderMode = ModelViewportRenderMode::FlatShaded;
	bool m_backfaceCulling = true;
	bool m_showGrid = true;
	double m_gridSpacing = 0.0;
	bool m_showAxes = true;
	bool m_showEdges = false;
	bool m_polygonEdges = false;
	bool m_faceShading = true;
	bool m_fog = false;
	double m_fogStart = 0, m_fogEnd = 0, m_fogStrength = 0;
	double m_farClip = 0;
	double m_faceGrid = 0;
	QBitArray m_faceGridTriangles;
	quint64 m_faceGridRevision = 0;
	bool m_highContrast = false;
	bool m_reducedMotion = false;

	int m_frame = 0;
	int m_frameTotal = 0;
	int m_rangeFirst = 0;
	int m_rangeCount = 0;
	QString m_animation;
	int m_animationIndex = -1;
	QTimer* m_timer = nullptr;
	double m_fps = 10;
	bool m_playing = false;
	bool m_interpolateAnimation = false;
	double m_frameBlend = 0;
	int m_blendFrame = 0;
	QElapsedTimer m_animationClock;
	double m_animationStart = 0;
	bool m_nativeMdl = false;
	bool m_mdlSkinVisible = true;
	ModelMdlPlayback m_mdlPlayback;
	ModelMdlPlaybackSample m_mdlSample;
	QVector<QImage> m_mdlPlaybackSkins;

	ModelViewportHit m_hover;
	bool m_orbiting = false;
	bool m_panning = false;
	QPointF m_dragAnchor;

	CameraViewControls m_controls;
	QString m_controlsHelp;
	QString m_viewLabel;
	bool m_levelCameraMode = false;
	bool m_perspective = false;
	bool m_perspectivePlaced = false;
	ModelVec3 m_eye;
	double m_lookYaw = 45.0;
	double m_lookPitch = -30.0;
	double m_fov = 90.0;
	// How far ahead the camera's attention is: what panning moves at the
	// pointer's pace, and what an orbit over empty space turns about.
	double m_focusDistance = 256.0;
	ModelVec3 m_pivot;
	Qt::MouseButton m_pressButton = Qt::NoButton;
	Qt::KeyboardModifiers m_pressModifiers;
	DragAction m_dragAction = DragAction::None;
	bool m_dragStarted = false;
	bool m_looking = false;
	bool m_lookHoldActive = false;
	bool m_lookBeforeHold = false;
	bool m_flewWhilePressed = false;
	QPointF m_zoomAnchor;
	ViewportMouseGrab m_mouseGrab;
	QHash<int, KeyMotion> m_keyMotions;
	Qt::KeyboardModifiers m_motionModifiers = Qt::NoModifier;
	ModelVec3 m_moveStart;
	ModelVec3 m_moveOffset;
	// What a move kept when Alt turned it up and down, or back, part way.
	ModelVec3 m_moveBase;
	bool m_moveVertical = false;
	bool m_moveDuplicate = false;
	QPointF m_moveCursor;
	double m_moveGrid = 0.0;
	// Active drag-and-drop preview over the 3D camera (model_viewport_drop.cpp).
	bool m_dropActive = false;
	bool m_dropSurfaceValid = false;
	QString m_dropPayload;
	QPointF m_dropPoint;
	CameraSurfacePoint m_dropSurface;
	int m_dropTriangle = -1;
	ModelVec3 m_dropWorldPoint;
	QSet<int> m_heldKeys;
	QTimer* m_flyTimer = nullptr;
	QElapsedTimer m_flyClock;
	bool m_pointerDriving = false;
	QPointF m_pointerDrivePoint;
	QTimer* m_driveTimer = nullptr;
	QElapsedTimer m_driveClock;
	// Where a left press began, so a release close by counts as a click.
	QPointF m_pressPoint;
	QPointF m_commandPointer;
	bool m_hasCommandPointer = false;
	// One flag per triangle in the flattened list.
	QVector<bool> m_highlighted;
	int m_highlightCount = 0;
	ModelViewportSurfaceTool m_surfaceTool = ModelViewportSurfaceTool::None;
	bool m_materialGesturesEnabled = false;
	Qt::MouseButtons m_materialGestureButtons;
	bool m_surfaceStrokeActive = false, m_surfaceToolPressed = false;
	QSet<int> m_surfaceStrokeTriangles;
	int m_surfaceStrokeCount = 0;
	int m_edgeSelectionSurface = -1;
	QSet<QPair<int, int>> m_selectedEdges;
	bool m_edgePicking = false;
	int m_editSurface = -1;
	QString m_editTag;
	bool m_showTags = false, m_tagPicking = false;
	QSet<int> m_editVertices;
	QSet<int> m_editSurfaces;
	struct EditPivotCache
	{
		QVector<ModelVec3> positions;
		QVector<ModelSurface> surfaces;
		QSet<int> wholeSurfaces;
		int frame = -1;
		QSet<int> vertices;
		ModelVec3 centre;
		bool valid = false;
	};
	mutable EditPivotCache m_editPivotCache;
	bool m_vertexPicking = false, m_xrayVertices = false, m_moveGizmo = false;
	double m_editGrid = 0;
	bool m_editMoveActive = false, m_editMoveTravelled = false;
	QPointF m_editMovePress;
	ModelMoveDrag m_editDrag;
	ModelTransform m_editTransform;
	ModelTransformTool m_transformTool = ModelTransformTool::Move;
	ModelTransformPivot m_transformPivot = ModelTransformPivot::SelectionCentre;
	ModelVec3 m_customTransformPivot;
	bool m_transformPieceNormals = false;
	double m_weightRadius = 0;
	int m_weightFalloff = 0;
	bool m_weightConnected = false;
	int m_weightMirror = 0;
	ModelTransformPieceMap m_editPieces;
	ModelTransformBasis m_transformBasis;
	QString m_transformAxesName;
	bool m_transformAxesAvailable = true;
	double m_editRotationGrid = 0, m_editScaleGrid = 0;
	int m_transformHandle = -1;
	bool m_editTransformValid = true, m_rotationLinear = false;
	ModelRotateDrag m_rotationDrag;
	ModelTrackballDrag m_trackballDrag;
	QPointF m_trackballCentre, m_trackballPoint;
	QPointF m_rotationTangent;
	double m_scaleReference = 1;
	std::function<void(QPainter&)> m_overlayPainter;
	std::function<void(QPainter&)> m_animationOverlayPainter;
	QVector<double> m_editPreviewWeights;
	// m_editTransform scaled by the displayed frame's preview weight, for
	// previewed vertices (not tags, joints or collision boxes).
	[[nodiscard]] ModelTransform previewEditTransform() const;
	std::function<bool(ModelViewportStrokePhase, const QPointF&)> m_skinPaintHandler;
	bool m_skinPainting = false;
	// setTexCoordPreview(): the coordinates it replaced, by surface << 32 | vertex.
	QHash<qint64, ModelTexCoord> m_texCoordBackup;
	// The triangles setTexCoordPreview() has rewritten since mesh revision
	// m_texCoordTouchedMesh, and a revision of their coordinates: the render
	// worker patches only their uvs into the last upload's corners.
	QSet<int> m_texCoordTouched;
	quint64 m_texCoordTouchedMesh = 0;
	quint64 m_texCoordRevision = 0;
	LevelLinkedGroupDisplay m_linkedGroups;
	QVector<GuideLines> m_guideLines;
	QVector<GuideLines> m_healthGuides;
	QString m_externalToolHudTag;
	int m_guideSegmentsPainted = 0;
	LinkedGroupPaint m_linkedGroupPaint;
	// The hovered triangle's outline over a shaded or textured frame, drawn
	// from the presented frame's own projection and masked by its triangle
	// ids, so pointing at another triangle repaints without rendering again.
	void paintHoverOverlay(QPainter& painter, const Palette& palette);
	QImage m_hoverOverlay;
	QRect m_hoverOverlayPixels;
	std::weak_ptr<RasterWork> m_hoverOverlayFrame;
	int m_hoverOverlayTriangle = -1;
	QRgb m_hoverOverlayColour = 0;
	// Ends an in-view skin-paint stroke without applying it, as Escape does.
	void cancelSkinPaintStroke();
	// Hidden views do not tick playback; showing them resumes it in place.
	bool m_playbackHidden = false;
	bool m_showOrientationGizmo = false;
	int m_gizmoHoverAxis = -1;
	bool m_gizmoHoverPositive = true;
	// The source image each converted surface, Game preview and glow image
	// came from, so unchanged images are not converted again.
	QHash<int, qint64> m_surfaceSkinSources, m_gameSkinSources, m_gameGlowSources;
	// transformGizmoPoints(), also handing back the rotate rings it built.
	[[nodiscard]] std::array<QPointF, 4> gizmoHandles(std::array<QPolygonF, 3>* rings);
};

QString modelViewportRenderModeDisplayName(ModelViewportRenderMode mode);

} // namespace slopstudio
