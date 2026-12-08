#pragma once

#include "app/model_design_dialog.h"
#include "app/model_document_work.h"
#include "app/model_material_worker.h"
#include "app/status_line_label.h"
#include "core/model_document.h"
#include "core/model_collision.h"
#include "core/model_collision_placement.h"
#include "core/model_collision_doom3.h"
#include "core/model_delivery.h"
#include "core/model_editor_controls.h"
#include "core/model_game_declarations.h"
#include "core/model_skin_source.h"
#include "core/model_skin_bindings.h"
#include "core/model_skin_roundtrip.h"
#include "core/model_topology_health.h"
#include "core/model_intersections.h"
#include "core/model_uv_health.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>

#include <atomic>
#include <functional>
#include <memory>

class QAction;
class QBoxLayout;
class QCheckBox;
class QGridLayout;
class QFrame;
class QThread;
class QToolButton;
class QTreeWidget;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QTableView;
class QTabWidget;
class QTimer;
class QToolBar;
class QProgressBar;
class QPushButton;
class QSpinBox;

namespace slopstudio
{
class DocumentWatcher;
class ModelComponentTable;
class ModelEditorTools;
class ModelIntersectionList;
class ModelViewport;
class ModelUvView;
class ModelRecoveryWriter;
class ModelSessionDraftWriter;
class ModelWeightPaintDialog;
class ModelAnimationCurvesDialog;
struct ModelSessionDraft;
struct ModelStageReview;
struct ModelStageSet;
struct ModelSourceWatchState;
struct ModelOutputsState;
struct ModelOutputRecord;
struct ModelOutputFile;
class SidebarPage;
class StudioSidebar;

// The Open / Import… file filter: editable sources, then every model format
// the importer decodes with geometry, then All files.
[[nodiscard]] QString modelEditorOpenFilter();

struct ModelCollisionDestination
{
	LevelMapDocument document;
	std::function<bool(const LevelMapDocument &, QString *)> publish;
};

// Where the editor's delivery targets come from when none is chosen in the
// session (core/model_delivery.h): the open project's saved choices and what
// its game installation suggests.
struct ModelEditorDeliveryContext
{
	QString projectRoot;
	ModelDeliveryPreferences project;
	ModelDeliveryPreferences installation;
	QString installationName;
};

// One file staged with others in one package operation (a base MD3 and its
// detail levels).
struct ModelStagedFile
{
	QString path;
	QByteArray bytes;
};

class ModelEditorAnimationPanel;

class ModelEditorDialog final : public QDialog
{
	// The Blender-style interaction layer drives the editor's own controls.
	friend class ModelEditorTools;
	friend class ModelLodDialog;
	friend class ModelSkinVariantsDialog;
	// Frame-range editing, timeline and onion skin on the Animation page.
	friend class ModelEditorAnimationPanel;

  public:
	explicit ModelEditorDialog(QWidget *parent = nullptr);
	~ModelEditorDialog() override;
	[[nodiscard]] const ModelDocument &document() const;
	bool setMesh(const ModelMesh &mesh, QString *error = nullptr);
	bool openSource(const QString &path, QString *error = nullptr);
	// An OBJ with explicit import settings (core/model_obj.h); other formats
	// require the defaults.
	bool openSource(const QString &path, const ModelObjImportOptions &obj, QString *error = nullptr);
	bool repairSource(const QString &path, QString *error = nullptr);
	bool applyEdit(const ModelEdit &operation, QString *error = nullptr, ModelEditReport *report = nullptr);
	bool importMdlSkin(const QString &path, ModelEditKind kind, QString *error = nullptr);
	bool importMdlSkinFromPackage(const ModelSkinSourceReference &reference, ModelEditKind kind, QString *error = nullptr);
	bool importMdlPalette(const QString &path, QString *error = nullptr);
	bool importSkinBindings(const QString &path, QString *error = nullptr);
	bool importSkinBindingsFromPackage(const ModelSkinSourceReference &reference, QString *error = nullptr);
	bool inspectTopology(QString *error = nullptr);
	bool inspectIntersections(QString *error = nullptr);
	bool exportCollision(const QString &path, const ModelCollisionExport &request, bool overwrite, QString *error = nullptr);
	bool placeCollision(const ModelCollisionExport &request, QString *error = nullptr);
	// The level's selected model entity (or entityId): collision follows its
	// transform and records it (core/model_collision_placement.h).
	bool placeCollisionForInstance(int entityId = -1, QString *error = nullptr);
	QVector<ModelCollisionRecord> placedCollisionRecords() const;
	bool refreshPlacedCollision(int entityId, QString *error = nullptr);
	// Doom 3 collision (core/model_collision_doom3.h), through the guarded model writer.
	bool exportCollisionAse(const QString &path, const ModelCollisionSurfaceExport &request, bool overwrite, QString *error = nullptr);
	bool exportCollisionClipModel(const QString &path, const QString &volume, const ModelCollisionSurfaceExport &request, bool overwrite,
								  QString *error = nullptr);
	// modelPath is the static model's game path, the collisionModel name.
	bool exportCollisionModelFile(const QString &path, const QString &modelPath, const ModelCollisionSurfaceExport &request,
								  bool overwrite, QString *error = nullptr);
	// Native export (model_editor_export.cpp). The export actions choose the
	// destination, then call these; each shows its report under Export Report.
	bool exportToPath(const QString &path, const QString &format, const ModelExportOptions &options, QString *error = nullptr);
	// Every skeletal clip as `<clip>.md5anim` in `directory`, reviewed together:
	// nothing is written when a file exists and `overwrite` is false.
	bool exportMd5Clips(const QString &directory, const ModelExportOptions &options, bool overwrite, QString *error = nullptr);
	[[nodiscard]] const ModelExportReport &lastExportReport() const { return m_lastExport; }
	// The delivery target (core/model_targets.h) each format's exports, stages
	// and detail levels are checked against; the format's default until chosen.
	[[nodiscard]] QString deliveryTarget(const QString &format) const;
	bool setDeliveryTarget(const QString &format, const QString &id);
	// Every selected delivery target's full preflight, on the worker; shows the
	// results in a dialog when `show` is set.
	bool checkDeliveryTargets(QVector<ModelTargetReport> *reports = nullptr, bool show = true, QString *error = nullptr);
	// Selects what a delivery-target issue names: its faces or vertices when
	// it lists them, else its surface in surface mode; false for an issue
	// about the whole model.
	bool selectTargetIssue(const ModelTargetIssue &issue);
	// Prepare for target (core/model_target_prepare.h): prepares the fixes for
	// `format`'s delivery target on the worker and, after the review is
	// accepted (at once when `review` is false), adopts the prepared model as
	// one undo step.
	bool prepareForTarget(const QString &format, bool review = true, QString *error = nullptr);
	// Where `format`'s target comes from: chosen in this session, saved with
	// the project, suggested by its installation, or the format's default.
	[[nodiscard]] ModelDeliveryOrigin deliveryTargetOrigin(const QString &format) const;
	// Saves every format's chosen target and the strict setting with the open
	// project (saveDeliveryPreferences); false with the reason otherwise.
	bool saveDeliveryTargetsToProject(QString *error = nullptr);
	std::function<ModelEditorDeliveryContext()> deliveryContext;
	std::function<bool(const ModelDeliveryPreferences &, QString *)> saveDeliveryPreferences;
	// Detail Levels… (model_lod_dialog.cpp): reviews, stores and exports the
	// source's detail levels.
	bool reviewDetailLevels(QString *error = nullptr);
	// Skin Variants… (model_skin_variants_dialog.cpp): edits the named skins
	// the source owns as one undo step and writes their skin files.
	bool editSkinVariants(QString *error = nullptr);
	// UV health (model_editor_uv.cpp, core/model_uv_health.h) for the active
	// surface, against the displayed pose and skin size. Check UV Health
	// reports every problem, native vertex costs and the MDL flood-fill
	// hazard in the status line; selecting problems never edits the model.
	bool checkUvHealth(ModelUvHealthReport *report = nullptr, QString *error = nullptr);
	bool selectUvProblems(quint8 flags, QString *error = nullptr);
	// The original skin size UV tools measure against: the displayed
	// material's source size, else the MDL or MD2 skin size.
	[[nodiscard]] QSize uvSkinSize(int surface) const;
	// UV operators (core/model_uv_ops.h) on the selection with the UV panel's
	// settings: WeldUv, StitchUv, AlignUv or SnapUvTexels, one undo step each.
	bool runUvTool(ModelEditKind kind, QString *error = nullptr);
	// Quake Front/Back Skin Layout: the classic MDL front and back halves
	// for the selected faces (or all), facing along `axis` (0 X, 1 Y, 2 Z).
	bool layoutQuakeFrontBack(int axis = 0, QString *error = nullptr);
	// Export UV Layout… (model_uv_layout_dialog.cpp): a skin template image.
	void exportUvLayout();
	// Transfer Skin to New UVs… (model_skin_transfer_dialog.cpp): repaints the
	// active surface's skin for the UVs the last UV edit changed.
	void transferSkin();
	[[nodiscard]] bool canTransferSkin() const;
	// Embedded MDL skin members (model_editor_mdl.cpp): export the current
	// member with its exact palette indices, or replace it from any image,
	// mapped to the model's palette, as one undo step.
	bool exportMdlSkinMember(const QString &path, QString *error = nullptr);
	bool replaceMdlSkinMemberFromImage(const QString &path, QString *error = nullptr);
	// Opens a Quake III shader or Doom 3 material by name in the Materials
	// workbench; Show Material uses it when a surface's material resolves to
	// a shader rather than an image.
	std::function<void(const QString &)> showShader;
	// Opens a file in the Textures workbench's editor; Edit Skin… opens its
	// round-trip texture project with it. Set by the shell.
	std::function<bool(const QString &, QString *)> editSkinFile;
	// Stages one file of any type in the open package as one package step
	// (UV layouts, transferred skins); set by the shell.
	std::function<bool(const QString &, const QByteArray &, bool, QString *)> stageFile;
	// Edit Skin… (model_editor_skin.cpp, core/model_skin_roundtrip.h): writes
	// the active surface's skin (the displayed material image or the current
	// MDL member) with a UV guide layer as a texture project in the project's
	// .slopstudio/model-skins folder, opens it in Textures and watches it
	// (core/document_watch.h). When Textures saves it, the skin is offered
	// to the model, or applied at once with Apply Saved Skins Automatically.
	bool editSurfaceSkin(QString *error = nullptr);
	// Applies the skin Textures saved last: an MDL member is replaced as one
	// undo step; an external skin is staged over its package path.
	bool applySkinFromTextures(QString *error = nullptr);
	void dismissSkinFromTextures();
	// Checks the watched round-trip files now; `flush` skips the quiet period
	// a save must hold still for.
	void checkSkinRoundTrips(bool flush = false);
	[[nodiscard]] bool hasPendingSkin() const { return !m_skinPending.isNull(); }
	[[nodiscard]] QStringList skinRoundTripFiles() const { return m_skinLinks.keys(); }
	// Where Edit Skin writes its texture projects: the open project's
	// .slopstudio/model-skins folder, else the studio's local data folder.
	[[nodiscard]] QString skinRoundTripDirectory() const;
	// Shows `mesh` in the viewport in place of the document, changing nothing;
	// nullptr shows the document again.
	void previewTransientMesh(const ModelMesh *mesh);
	// Refuse exports that leave data out (the Export page's setting, as
	// model build --strict): every export, stage and detail set reads it.
	[[nodiscard]] bool strictExport() const;
	std::function<ModelCollisionDestination()> collisionDestination;
	void refreshContext();
	std::function<ModelDesignContext()> context;
	std::function<bool(const QByteArray &, const QString &, bool, const LevelMapVec3 &, bool, QString *)> handoff;
	// Stages several files in one package operation, placing the first when
	// placing; Stage in Package uses it for an MD3 with stored detail levels.
	std::function<bool(const QVector<ModelStagedFile> &, bool, const LevelMapVec3 &, bool, QString *)> handoffFiles;
	// The active package's files at these paths (core/model_design.h
	// readStagedModelFiles), so staging an MD3 can review the detail files
	// already beside it; read on the GUI thread.
	std::function<QHash<QString, QByteArray>(const QStringList &)> readPackageFiles;
	// Stages a Doom 3 model set (core/model_game_declarations.h
	// stageModelGameFiles) into the active package as one package step;
	// Game Declarations offers Stage in Package when it is set.
	std::function<bool(const QVector<ModelGameFile> &, bool, QString *)> stageGameFiles;
	// Stages one painted skin image at its package path, replacing the entry
	// there, as one package step (UV > Paint Skin… > Apply to Model).
	std::function<bool(const QString &, const QByteArray &, QString *)> stageSkinImage;
	std::function<void(const QString &)> showMaterial;
	// Show in Materials: the surface's shader or material in the Materials
	// workbench (the shell falls back to its image when none declares it).
	std::function<void(const QString &)> showInMaterials;
	// Runs after a .mesh.json source is opened or saved, with its path, so
	// the studio can list it in its recent files.
	std::function<void(const QString &)> sourcePathChanged;
	// External changes to the open .mesh.json (app/model_editor_source_watch.cpp).
	// Polls the file now; tests pass a monotonic time for pollAt's coalescing.
	void pollSourceWatch(qint64 monotonicMsecs = -1);
	// The file at the document's path differs from what was opened or saved.
	[[nodiscard]] bool sourceChangedOnDisk() const;
	// Reloads the file from disk, after asking what to do with unsaved edits.
	bool reloadSource(QString *error = nullptr);
	// What differs between the file on disk and this document, for Compare.
	// The file is read on the editor's worker, with its progress surface.
	[[nodiscard]] QString sourceComparisonText();
	// Answers the external-change questions without a dialog (tests): for
	// Save over a changed source, 0 cancels, 1 saves as, 2 replaces the file;
	// for Reload with unsaved edits, 0 cancels, 1 saves as first, 2 discards.
	std::function<int(const QString &)> sourceConflictChoice;
	std::function<int(const QString &)> sourceReloadChoice;
	// Keeps the receipt of an export or stage with the project
	// (core/model_outputs.h); the shell owns the manifest.
	std::function<bool(const ModelOutputRecord &, QString *)> recordOutput;
	// The Export page's Outputs (app/model_editor_outputs.cpp).
	void refreshOutputs();
	// Runs after the user picks another controls profile, so other views
	// (the Models page preview) can follow it.
	std::function<void()> profileChanged;
	void setMaterialSource(ModelMaterialSource source);
	void reloadMaterials();
	[[nodiscard]] bool materialLoading() const;
	// High contrast and reduced motion for every view; reduced motion also
	// turns off Play / Pause and says why.
	void setAccessibility(bool highContrast, bool reducedMotion);
	void checkpointRecovery();
	// Model > Recover…: the recovery chooser (the studio's startup notice).
	void reviewRecoveryCopies() { chooseRecovery(); }
	// Staged work recovered with a copy (app/model_session_drafts.cpp): tests
	// answer whether to review it again (1) or discard it (0) without a dialog.
	std::function<int(const QString &)> sessionDraftPrompt;
	// The staged-session sidecar being kept now, or empty.
	[[nodiscard]] QString sessionDraftPath() const;
	// Stage in Package's review (app/model_editor_stage_review.cpp): the shell
	// compares the set with its package plan and the materials with its
	// package view; without it the editor stages directly. Tests answer the
	// review without the dialog: 0 cancels, 1 stages, 2 stages replacing files.
	std::function<ModelStageReview(const ModelStageSet &, const ModelMesh &)> reviewStage;
	std::function<int(const ModelStageReview &)> stageReviewChoice;
	[[nodiscard]] bool recoveryBusy() const;
	[[nodiscard]] QString recoveryPath() const;
	[[nodiscard]] bool operationBusy() const;
	void cancelOperation();
	// A busy document first cancels its worker and resolves unsaved changes.
	// The optional continuation runs once after an accepted deferred close.
	// Capture the caller with a lifetime guard when it is a QObject.
	bool requestClose(std::function<void()> afterDeferredClose = {});
	[[nodiscard]] ModelEditorTools *tools() const { return m_tools; }

	// Layout and controls profiles (model_editor_layout.cpp). The editor's
	// panels live on two tabbed sidebars arranged by the profile's family, as
	// the Levels page arranges its own; the views are one or four panes.
	void applyProfile(const QString &profileId, bool save = true);
	[[nodiscard]] QString profileId() const { return m_controls.profileId; }
	[[nodiscard]] const ModelEditorControls &controls() const { return m_controls; }
	// Applies controls that may carry the user's overrides for the profile.
	void applyControls(const ModelEditorControls &controls);
	// Import Controls… after its file dialog: saves the file's changes for
	// the profile it names and switches to it. The status line names what was
	// skipped, such as a key that always moves focus between panels.
	bool importControlsFile(const QString &path, QString *error = nullptr);
	[[nodiscard]] StudioSidebar *leadingSidebar() const { return m_leadingSidebar; }
	[[nodiscard]] StudioSidebar *trailingSidebar() const { return m_trailingSidebar; }
	[[nodiscard]] SidebarPage *sidebarPage(const QString &pageId) const { return m_sidebarPages.value(pageId); }
	// Shows the page on whichever sidebar holds it, opening a folded sidebar.
	bool showSidebarPage(const QString &pageId);
	void setViewLayout(ModelViewLayout layout);
	[[nodiscard]] ModelViewLayout viewLayout() const { return m_viewLayout; }
	void toggleFourViews();
	void toggleMaximisedView();
	void toggleSidebars();
	// Every view pane in reading order; the interactive one is the preview.
	[[nodiscard]] QVector<ModelViewport *> panes() const;
	[[nodiscard]] ModelPaneView paneView(int quadrant) const { return m_paneViews.value(quadrant); }
	// Makes the pane in `quadrant` the interactive one, as a click does.
	void activatePane(int quadrant, Qt::FocusReason reason = Qt::MouseFocusReason);
	// Next View and Previous View: the pane `step` places on in reading order
	// becomes active and takes keyboard focus, and its name is announced.
	// Outside four views it only says how to open them.
	bool stepActivePane(int step);
	[[nodiscard]] int activePane() const { return m_activePane; }
	// Copies what the preview shows into the other panes.
	void syncPanes();

  protected:
	void closeEvent(QCloseEvent *event) override;
	void reject() override;
	bool eventFilter(QObject *watched, QEvent *event) override;
	// A new text scale or theme refits the sidebars; showing or narrowing the
	// editor makes room for the views (model_editor_layout.cpp).
	void changeEvent(QEvent *event) override;
	void showEvent(QShowEvent *event) override;
	// A hidden editor stops the Game preview's clock ticks; showing resumes them.
	void hideEvent(QHideEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

  private:
	ModelDocument m_document;
	ModelEditorTools *m_tools = nullptr;
	QByteArray m_presentedMeshRevision;
	ModelSelection m_presentedSelection, m_highlightedSelection;
	QByteArray m_highlightedRevision;
	QHash<int, qint64> m_previewImageKeys;
	bool m_refreshing = false;
	bool m_highContrast = false;
	QAction *m_play = nullptr;
	void refreshPlaybackActions();
	bool m_working = false, m_closeAfterWork = false;
	std::function<void()> m_cancelWork;
	std::function<void()> m_afterDeferredClose;
	bool m_decidingClose = false;
	// The document commands of the Model menu (open, save, export, stage),
	// disabled together while document work runs.
	QMenu *m_modelMenu = nullptr;
	QList<QAction *> m_documentActions;
	QWidget *m_editingControls = nullptr;
	ModelViewport *m_preview = nullptr;
	ModelComponentTable *m_components = nullptr;
	QTableView *m_table = nullptr;
	QComboBox *m_surface = nullptr;
	QComboBox *m_selectionMode = nullptr;
	QComboBox *m_frame = nullptr;
	QComboBox *m_frameScope = nullptr;
	QComboBox *m_renderMode = nullptr;
	QComboBox *m_viewPreset = nullptr;
	QCheckBox *m_moveGizmo = nullptr;
	QCheckBox *m_snapTranslation = nullptr;
	QCheckBox *m_xrayVertices = nullptr;
	QCheckBox *m_showTags = nullptr;
	QDoubleSpinBox *m_translationGrid = nullptr;
	QComboBox *m_transformTool = nullptr;
	QComboBox *m_transformSpace = nullptr;
	QDoubleSpinBox *m_axisRotation[3]{};
	QComboBox *m_pivotMode = nullptr;
	QDoubleSpinBox *m_rotationGrid = nullptr;
	QDoubleSpinBox *m_scaleGrid = nullptr;
	ModelUvView *m_uv = nullptr;
	QAction *m_uvPickIslands = nullptr;
	QAction *m_uvMove = nullptr;
	QComboBox *m_uvPivotMode = nullptr;
	QDoubleSpinBox *m_uvPivot[2]{};
	QCheckBox *m_uvSnap = nullptr;
	QDoubleSpinBox *m_uvGrid = nullptr;
	QSpinBox *m_uvAtlasResolution = nullptr, *m_uvAtlasHeight = nullptr, *m_uvAtlasPadding = nullptr;
	QCheckBox *m_uvAtlasSquare = nullptr;
	QPushButton *m_uvUnwrap = nullptr, *m_uvPack = nullptr, *m_uvPackAround = nullptr;
	QComboBox *m_uvObstacleScale = nullptr;
	QComboBox *m_uvHealthOverlay = nullptr;
	QDoubleSpinBox *m_uvHealthStretch = nullptr;
	QDoubleSpinBox *m_uvWeldTolerance = nullptr;
	QComboBox *m_uvAlignMode = nullptr, *m_uvSnapMode = nullptr, *m_uvUnwrapMethod = nullptr;
	QCheckBox *m_uvPackRotate = nullptr, *m_uvUnwrapPack = nullptr, *m_uvPackShared = nullptr;
	QLabel *m_md2SkinSizeWarning = nullptr;
	QAction *m_uvIslandsAction = nullptr, *m_uvProblemsAction = nullptr, *m_uvSharedAction = nullptr, *m_transferSkinAction = nullptr;
	// Select All under the component table, and the buttons that need mesh
	// components (not tags, boxes, surfaces or joints) selected.
	QPushButton *m_selectAllComponents = nullptr;
	QList<QPointer<QPushButton>> m_meshComponentButtons;
	// Edit Skin… round trips (model_editor_skin.cpp).
	std::unique_ptr<DocumentWatcher> m_skinWatch;
	QTimer *m_skinWatchTimer = nullptr;
	QHash<QString, ModelSkinRoundTripLink> m_skinLinks;
	QString m_skinPendingPath;
	QImage m_skinPending;
	ModelSkinRoundTripLink m_skinPendingLink;
	QWidget *m_skinOfferRow = nullptr;
	StatusLineLabel *m_skinOfferStatus = nullptr;
	QAction *m_skinAutoApply = nullptr;
	void createSkinRoundTripRow(QBoxLayout *statusRow);
	void showSkinOffer();
	// The active surface before the last UV or face edit, for Transfer Skin.
	ModelSurface m_uvTransferBefore;
	int m_uvTransferSurface = -1;
	QByteArray m_uvTransferRevision;
	void configureUvAtlasTools(ModelEdit *edit) const;
	void rememberUvTransferSource(const ModelMesh &before, const ModelEdit &edit);
	QLabel *m_healthStatus = nullptr, *m_healthDetail = nullptr;
	// The decode issues the source was imported with (Health page).
	QLabel *m_importIssues = nullptr;
	// Shading > Game (model_editor_game_preview.cpp, core/model_game_preview.h).
	struct GameShaders;
	QWidget *m_gameRow = nullptr;
	QComboBox *m_gameRenderer = nullptr;
	QSpinBox *m_gameTop = nullptr, *m_gameBottom = nullptr;
	QCheckBox *m_gameFloodFill = nullptr;
	QLabel *m_gameStatus = nullptr;
	QTimer *m_gameTimer = nullptr;
	QElapsedTimer m_gameClock;
	std::shared_ptr<GameShaders> m_gameShaders;
	std::shared_ptr<std::atomic_bool> m_gameShaderCancel;
	QList<QPair<QThread *, int>> m_gameShaderThreads;
	struct GameSkinCache;
	std::shared_ptr<GameSkinCache> m_gameSkinCache;
	// The Game preview's time while the editor is hidden (-1 while shown), the
	// time it last drew while shown, so a refresh then composes nothing new.
	double m_gameHeldTime = -1, m_gameShownTime = 0;
	void addGamePreviewControls(QBoxLayout *row);
	void resolveGameShaders();
	void stopGameShaderWorkers();
	void refreshGamePreview();
	QComboBox *m_healthFinding = nullptr;
	QPushButton *m_healthInspect = nullptr, *m_healthSelect = nullptr, *m_healthRepair = nullptr;
	ModelTopologyHealth m_health;
	QByteArray m_healthRevision;
	int m_healthSurface = -1;
	QComboBox *m_intersectionScope = nullptr, *m_intersectionFinding = nullptr;
	QLabel *m_intersectionStatus = nullptr, *m_intersectionDetail = nullptr;
	QPushButton *m_intersectionInspect = nullptr, *m_intersectionFirst = nullptr, *m_intersectionSecond = nullptr;
	ModelIntersectionList *m_intersectionList = nullptr;
	ModelIntersectionReport m_intersections;
	QByteArray m_intersectionRevision;
	int m_intersectionFrame = -2;
	// The status strip's lines read their text to screen readers too.
	StatusLineLabel *m_status = nullptr;
	StatusLineLabel *m_context = nullptr;
	QLineEdit *m_material = nullptr;
	QComboBox *m_materialSlot = nullptr;
	QPushButton *m_manageMaterialSlots = nullptr, *m_assignMaterial = nullptr, *m_showMaterial = nullptr, *m_skinVariants = nullptr;
	QPushButton *m_showInMaterials = nullptr;
	// The surface, preview slot and revision the Material path field was
	// last filled for; a path typed since is kept until one of them changes.
	QByteArray m_materialFieldKey;
	void refreshShowInMaterials();
	// The document's file changed (opened, saved, replaced by an import or
	// recovery): recent files and the external-change watch follow it
	// (app/model_editor_source_watch.cpp).
	void sourceBindingChanged();
	void buildSourceWatch(QBoxLayout *layout);
	void showSourceChange(int kind, const QString &path);
	void keepEditingOverSourceChange();
	// Before saving over the document's own file: 0 cancel, 1 save as, 2 go on.
	int sourceSaveDecision(const QString &path);
	std::shared_ptr<ModelSourceWatchState> m_sourceWatch;
	void addOutputControls(QFormLayout *page);
	void cancelOutputsWork();
	void showOutputs();
	void refreshStaleOutputs();
	void recordDeliveredOutput(const QString &format, const ModelExportOptions &options, const ModelOutputFile &output, const QByteArray &bytes);
	void prefillPackagePath();
	std::shared_ptr<ModelOutputsState> m_outputs;
	bool m_discardConfirmed = false;
	QHash<QString, int> m_previewMaterialSlots;
	void addMaterialSlotControls(QFormLayout *surface);
	void refreshMaterialSlots();
	QHash<int, int> materialPreviewSlots() const;
	QPushButton *m_skinBindingsFile = nullptr, *m_skinBindingsPackage = nullptr, *m_skinBindingsDetails = nullptr;
	QStringList m_lastSkinBindings;
	void addSkinBindingControls(QFormLayout *surface);
	void addSurfaceControls(QFormLayout *surface);
	void choosePackageSkinBindings();
	bool importSkinBindingsWork(std::function<bool(ModelSkinBindingInput *, QString *, const ModelWorkControl &)> read,
							   QString *error);
	QLineEdit *m_frameName = nullptr;
	QComboBox *m_animationClip = nullptr;
	QLineEdit *m_animationName = nullptr, *m_inbetweenPrefix = nullptr;
	QSpinBox *m_animationFirst = nullptr, *m_animationLast = nullptr;
	QDoubleSpinBox *m_animationRate = nullptr, *m_clipRate = nullptr;
	QSpinBox *m_inbetweenCount = nullptr, *m_copyPoseSource = nullptr;
	QLabel *m_animationSummary = nullptr;
	QPushButton *m_addAnimation = nullptr, *m_insertInbetweens = nullptr, *m_copyFramePose = nullptr;
	QPushButton *m_duplicateFrameButton = nullptr, *m_deleteFrameButton = nullptr;
	QCheckBox *m_animationSmooth = nullptr;
	QList<QPushButton *> m_animationSelectionButtons;
	QByteArray m_animationRevision;
	ModelEditorAnimationPanel *m_animationPanel = nullptr;
	int m_displayedAnimation = -2;
	QLineEdit *m_tagName = nullptr;
	QDoubleSpinBox *m_tagOrigin[3]{};
	LiveStatusLabel *m_tagSummary = nullptr;
	QComboBox *m_tagFrameScope = nullptr;
	QSpinBox *m_tagCopyFrame = nullptr;
	QList<QPushButton *> m_tagSelectionButtons;
	QString m_displayedTag;
	QComboBox *m_collisionBoxes = nullptr, *m_collisionFitScope = nullptr, *m_collisionTarget = nullptr;
	QComboBox *m_collisionPoseScope = nullptr;
	QLineEdit *m_collisionName = nullptr, *m_collisionMaterial = nullptr;
	QDoubleSpinBox *m_collisionCentre[3]{}, *m_collisionSize[3]{}, *m_collisionRotation[3]{}, *m_collisionOrigin[3]{};
	QCheckBox *m_showCollision = nullptr;
	LiveStatusLabel *m_collisionSummary = nullptr;
	QPushButton *m_collisionExport = nullptr, *m_collisionPlace = nullptr;
	QPushButton *m_collisionPlaceInstance = nullptr, *m_collisionRefresh = nullptr;
	QComboBox *m_collisionHullProfile = nullptr;
	QSpinBox *m_collisionHullFaces = nullptr;
	QLineEdit *m_collisionDoom3Material = nullptr;
	QPushButton *m_collisionAseExport = nullptr, *m_collisionClipExport = nullptr, *m_collisionCmExport = nullptr;
	QPushButton *m_collisionAnimate = nullptr, *m_collisionFreeze = nullptr;
	QList<QPushButton *> m_collisionSelectedButtons;
	QByteArray m_collisionRevision;
	QString m_displayedCollision;
	int m_displayedCollisionFrame = -1;
	QLineEdit *m_virtualPath = nullptr;
	QSpinBox *m_md2Width = nullptr;
	QSpinBox *m_md2Height = nullptr;
	QComboBox *m_mdlSkin = nullptr, *m_mdlMember = nullptr, *m_mdlGroup = nullptr, *m_mdlSync = nullptr;
	QLineEdit *m_mdlFlags = nullptr, *m_mdlEye = nullptr, *m_mdlSize = nullptr;
	QSpinBox *m_mdlFirst = nullptr, *m_mdlLast = nullptr;
	QDoubleSpinBox *m_mdlSkinDuration = nullptr, *m_mdlPoseDuration = nullptr;
	QLabel *m_mdlSummary = nullptr, *m_mdlTiming = nullptr;
	QComboBox *m_mdlPlaybackTiming = nullptr;
	QDoubleSpinBox *m_mdlPlaybackTime = nullptr, *m_mdlSyncPhase = nullptr;
	QLabel *m_mdlPlaybackStatus = nullptr;
	QByteArray m_mdlRevision;
	QImage m_mdlPreview;
	int m_displayedMdlSkin = -2, m_displayedMdlMember = -2, m_displayedMdlGroup = -2, m_displayedMdlPose = -2;
	QList<QPushButton *> m_mdlEnabledButtons, m_mdlSkinButtons;
	QPushButton *m_mdlPackageSkin = nullptr;
	QCheckBox *m_replace = nullptr;
	QCheckBox *m_strictExport = nullptr;
	QDoubleSpinBox *m_translation[3]{};
	QDoubleSpinBox *m_rotation[3]{};
	QDoubleSpinBox *m_scale[3]{};
	QDoubleSpinBox *m_pivot[3]{};
	QDoubleSpinBox *m_uvScale[2]{};
	QDoubleSpinBox *m_uvOffset[2]{};
	QDoubleSpinBox *m_uvRotation = nullptr;
	QDoubleSpinBox *m_weldDistance = nullptr;
	QSpinBox *m_bridgeTwist = nullptr;
	QCheckBox *m_preserveSeams = nullptr;
	QComboBox *m_projection = nullptr;
	QDoubleSpinBox *m_placement[3]{};
	QAction *m_undo = nullptr;
	QAction *m_redo = nullptr;
	QAction *m_stage = nullptr;
	QAction *m_place = nullptr;
	QImage m_checker;
	QHash<int, QImage> m_surfaceImages;
	ModelMaterialSource m_materialSource;
	LevelPreviewAssets m_materialAssets;
	ModelMaterialWorker *m_materialLoader = nullptr;
	QWidget *m_materialRow = nullptr;
	StatusLineLabel *m_materialStatus = nullptr;
	// When material loading started, so only a long load is announced.
	QElapsedTimer m_materialLoadClock;
	QProgressBar *m_materialProgress = nullptr;
	QToolButton *m_materialCancel = nullptr;
	bool m_materialRefreshPending = false;
	ModelRecoveryWriter *m_recovery = nullptr;
	QTimer *m_recoveryTimer = nullptr;
	QAction *m_recoveryEnabled = nullptr;
	StatusLineLabel *m_recoveryStatus = nullptr;
	QString m_recoveryId, m_recoveryDirectory, m_recoverySourcePath;
	QByteArray m_recoverySourceHash;
	// The recovery failure last announced, so a checkpoint that keeps failing
	// the same way every few seconds is read on its line, not announced again.
	QString m_recoveryProblem;
	quint64 m_recoveryRevision = 1, m_recoveryRequestedRevision = 0;
	bool m_recoveryActive = false, m_approvedClose = false;
	// Paint Skin Weights and Animation Curves keep their staged work beside
	// the recovery copy while they are open (app/model_session_drafts.cpp);
	// the copy is kept even for an unmodified model then.
	ModelSessionDraftWriter *m_sessionDrafts = nullptr;
	bool m_sessionDraftActive = false;
	QByteArray m_sessionDraftBase;
	QString m_sessionDraftOwner;
	QCheckBox *m_stageClips = nullptr, *m_stageSkins = nullptr;
	bool confirmStage(const ModelStageSet &set, bool place, bool *replace);
	void watchSessionDraft(ModelWeightPaintDialog &dialog);
	void watchSessionDraft(ModelAnimationCurvesDialog &dialog);
	void beginSessionDraft();
	void checkpointSessionDraft(ModelSessionDraft draft);
	void endSessionDraft();
	void reviewRecoveredSessions(const QString &recoveryId);
	bool reviewRecoveredWeights(const ModelSessionDraft &draft);
	bool reviewRecoveredCurves(const ModelSessionDraft &draft);
	// Source size and undo history (model_editor_budget.cpp): the summary in
	// the status strip, the history limit setting in Model > Undo History
	// Limit…, and whether this
	// document has shown the notice that history discarded old steps.
	QLabel *m_documentBudget = nullptr;
	QSpinBox *m_historyLimit = nullptr;
	bool m_historyNoticeShown = false;
	void createDocumentBudget(QBoxLayout *row);
	void refreshDocumentBudget();
	// Appends the once-per-document notice to the status line when history
	// discarded steps since `discardedBefore`. A handler that replaces the
	// status afterwards adds historyTrimNotice() itself.
	void noteHistoryTrim(int discardedBefore);
	[[nodiscard]] QString historyTrimNotice() const;
	// The status after opening or receiving a model: the re-bake receipt of a
	// skeletal model fitted to the editable budget, and a source over the limit.
	void reportOpenedModel(const ModelImportReport &imported);
	// Layout (model_editor_layout.cpp).
	ModelEditorControls m_controls = modelEditorControlsForProfile(defaultModelEditorProfileId());
	StudioSidebar *m_leadingSidebar = nullptr, *m_trailingSidebar = nullptr;
	QHash<QString, SidebarPage *> m_sidebarPages;
	QToolButton *m_profileButton = nullptr;
	QComboBox *m_profileCombo = nullptr, *m_layoutCombo = nullptr;
	QComboBox *m_paneCombos[4]{};
	QWidget *m_paneGrid = nullptr;
	QGridLayout *m_paneLayout = nullptr;
	QFrame *m_paneFrames[4]{};
	QVector<ModelViewport *> m_mirrors;
	QVector<ModelPaneView> m_paneViews;
	// Which quadrant the preview sits in, and each quadrant's camera.
	int m_activePane = 3;
	ModelViewLayout m_viewLayout = ModelViewLayout::Single;
	bool m_maximised = false;
	bool m_sidebarsHidden = false;
	bool m_forwardingPress = false;
	QPointer<ModelViewport> m_pressForwardSource;
	QTimer *m_paneSync = nullptr;
	QTreeWidget *m_skeletonTree = nullptr;
	LiveStatusLabel *m_skeletonSummary = nullptr;
	// The skeletal working set: what it bakes, its share of the frame budget
	// and the dialog that changes it.
	QLabel *m_workingSetSummary = nullptr;
	QProgressBar *m_workingSetBudget = nullptr;
	QPushButton *m_workingSetButton = nullptr;
	QCheckBox *m_showJoints = nullptr, *m_xrayJoints = nullptr, *m_jointDescendants = nullptr;
	QPushButton *m_exportMd5 = nullptr, *m_exportIqm = nullptr;
	// The revision the joint tree was built for; a selection change only
	// moves its current item.
	QByteArray m_skeletonRevision;
	SidebarPage *createSidebarPage(const QString &pageId);
	QFormLayout *addSidebarForm(const QString &pageId, StudioSidebar *sidebar);
	void buildSidebarPages();
	void buildToolPages();
	void buildPaneGrid(QWidget *viewport);
	void arrangeSidebars();
	// Each sidebar page is as wide as what cannot wrap on it, and about
	// eighteen characters at least, whatever the text scale: buttons, check
	// boxes, notes and summaries wrap, and choices shrink, rather than
	// widening the sidebar.
	void fitSidebarPages();
	// When the views would keep less than 45% of the width, the sidebars give
	// back what they have beyond their minimum, then one folds to its tabs
	// (with a status message saying so): the properties sidebar, unless it is
	// the one just opened, which stays open while the other folds.
	void fitViewsToWidth();
	// Fits once the event loop has laid the editor out at its new size;
	// `opened` is a sidebar the user has just opened.
	void queueViewsFit(StudioSidebar *opened = nullptr);
	// Opening a sidebar where both no longer fit beside the views folds the
	// other one, so the editor never outgrows its page.
	void keepSidebarsInRoom(StudioSidebar *opened);
	// Folds a sidebar to its tabs, gives the width it frees to the views and
	// says so in the status strip and to the screen reader.
	void foldSidebarForViews(StudioSidebar *sidebar, const QString &message);
	bool m_viewsFitQueued = false;
	StudioSidebar *m_viewsFitOpened = nullptr;
	void saveSidebarState();
	void refreshProfileControls();
	void placePanes(bool resetMirrors = false);
	void configurePane(ModelViewport *pane, ModelPaneView view, bool frame);
	void refreshPaneLabel(ModelViewport *pane);
	void addSkeletonControls(QFormLayout *form);
	void refreshSkeleton();
	void selectJoint(const QString &name, bool toggle = false);
	void refreshJointSelection();
	void applyJointTransform(const ModelTransform &transform);
	void executeJointTransform();
	void showControlsReference();
	void customiseControls();
	void exportControls();
	void importControls();
	// What a document operation is for: an edit, an export or a save, whose
	// refusal or long run is announced, or a modal tool's live preview, which
	// is not (it runs at every pointer move or typed digit, and the tool
	// announces its refusal when the user confirms).
	enum class WorkKind
	{
		Operation,
		Preview
	};
	bool performWork(const QString &title, ModelDocumentJob job, QString *error, bool durableWrite = false,
					 WorkKind kind = WorkKind::Operation);
	bool performTask(const QString &title, ModelTask task, QString *error, bool durableWrite = false);
	void chooseRecovery();
	void retireRecovery(const QString &preservedId = {});
	void refresh(bool keepView = true);
	void refreshSelection();
	void refreshTransformAxes();
	void configureTransformAxes(ModelEdit &edit) const;
	void refreshUv();
	void editUvDensity();
	QWidget *createUvView();
	void addUvControls(QFormLayout *surface);
	void addTagControls(QFormLayout *animation);
	void addAnimationControls(QFormLayout *animation);
	void addMdlControls(QFormLayout *form);
	void chooseMdlPackageSkin();
	void refreshMdlControls();
	void executeMdl(ModelEditKind kind);
	void previewMdlSkin();
	void previewMdlAnimation(bool play);
	void refreshMdlPlayback();
	void refreshAnimationControls();
	void restoreAnimationPreview(int frame, bool keepView);
	void selectAnimationClip();
	void executeAnimation(ModelEditKind kind);
	void refreshTags();
	void addCollisionControls(QFormLayout *form);
	void refreshCollision();
	void executeCollision(ModelEditKind kind);
	void handoffCollision(bool place);
	void chooseCollisionRefresh();
	QString collisionSourcePath() const;
	ModelCollisionExport collisionRequest() const;
	void addHealthControls(QFormLayout *form);
	void refreshHealth();
	void selectHealthFinding();
	void repairHealthFinding();
	void addIntersectionControls(QFormLayout *form);
	void refreshIntersections();
	void selectIntersectionFace(bool second);
	void executeTag(ModelEditKind kind);
	void selectUvIslands();
	QString nativeUvStatus() const;
	void refreshMaterial();
	void applyMaterialImages();
	void showMaterialDetails();
	void selectFromTable();
	ModelEdit operation(ModelEditKind kind) const;
	void execute(ModelEditKind kind);
	bool maybeSave();
	bool save(bool saveAs = false);
	void open() override;
	void chooseRepairImport();
	void exportModel(const QString &format);
	void exportMd5Animation(bool allClips);
	// The MD5 animation chooser, starting at the clip `preferredClip` names,
	// else the clip of the current frame; fills the clip (unless all clips)
	// and frame rate. False when cancelled or the model has no clip, with the
	// status saying why.
	bool chooseMd5Animation(bool allClips, const QString &preferredClip, ModelExportOptions *options);
	QPushButton *m_exportReport = nullptr;
	ModelExportReport m_lastExport;
	QString m_lastExportSummary;
	QHash<QString, QString> m_deliveryTargets;
	// The delivery context last read, and the project it was applied for.
	ModelEditorDeliveryContext m_deliveryContext;
	QString m_deliveryContextKey;
	// Reads deliveryContext and, for a newly opened project, applies its
	// saved strict setting. The shell's context reads the project manifest
	// from disk, so this runs when the shell pushes a change (refreshContext)
	// and before work that needs fresh targets, not on every refresh.
	void syncDeliveryContext();
	// refreshContext without reading the delivery context again: the package,
	// level and placement controls, for the editor's own refreshes.
	void refreshContextControls();
	void addExportReportButton(QHBoxLayout *row);
	// A refused export passes LiveStatus::Problem, so it is announced as one.
	void presentExportReport(const QString &summary, const ModelExportReport &report, LiveStatus kind = LiveStatus::Result);
	// A refused export whose delivery target listed blockers.
	void presentBlockedExport(const QString &format, const ModelExportReport &report);
	// The status after a refused export: the target's blockers, a strict
	// refusal's omissions, or the error alone.
	void presentRefusedExport(const QString &format, const ModelExportReport &report, const QString &error);
	// Forgets the last report when another model is opened.
	void clearExportReport();
	void showExportReport();
	// Strict export setting on the Export page.
	void addStrictExportControl(QFormLayout *form);
	void stage(bool place);
};
} // namespace slopstudio
