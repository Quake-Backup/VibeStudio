#pragma once

#include "core/advanced_studio.h"
#include "core/ai_transport.h"
#include "core/asset_tools.h"
#include "core/bsp_inspect.h"
#include "core/build_pipeline.h"
#include "core/build_program_trust.h"
#include "core/compiler_registry.h"
#include "core/compiler_runner.h"
#include "core/deflate.h"
#include "core/document_watch.h"
#include "core/entity_definitions.h"
#include "core/git_worktree.h"
#include "core/idtech_image.h"
#include "core/level_camera_render.h"
#include "core/level_editor_controls.h"
#include "core/level_game_packs.h"
#include "core/level_navigation.h"
#include "core/level_sidebar.h"
#include "core/level_map.h"
#include "core/level_map_health.h"
#include "core/managed_workspace.h"
#include "core/level_visibility.h"
#include "core/level_document.h"
#include "core/level_materials.h"
#include "core/level_surface.h"
#include "core/level_surface_clipboard.h"
#include "core/level_material_paint.h"
#include "core/level_primitive.h"
#include "core/level_merge.h"
#include "core/level_patch_stitch.h"
#include "core/level_patch_cap.h"
#include "core/model_mesh.h"
#include "core/model_appearance.h"
#include "core/operation_state.h"
#include "core/package_archive.h"
#include "core/package_compare.h"
#include "core/package_staging.h"
#include "core/project_manifest.h"
#include "core/studio_settings.h"
#include "core/text_document.h"
#include "app/texture_thumbnail_cache.h"
#include "app/audio_playback.h"
#include "app/level_last_operation.h"

#include <QElapsedTimer>
#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QPersistentModelIndex>
#include <QSet>
#include <QStyle>
#include <QVector>
#include <QStringList>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>

class QAbstractButton;
class QAction;
class QActionGroup;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDockWidget;
class QDoubleSpinBox;
class QFormLayout;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QMenuBar;
class QPlainTextEdit;
class QProcess;
class QProgressBar;
class QProgressDialog;
class QPushButton;
class QSlider;
class QSpinBox;
class QSplitter;
class QTabBar;
class QTextBrowser;
class QTextDocument;
class QStackedWidget;
class QTabWidget;
class QTemporaryDir;
class QTextEdit;
class QThread;
class QTimer;
class QToolBar;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace slopstudio {

struct LevelMapComponentSet;
struct LevelMapScriptReport;
class LevelScriptWorkbench;
class SegmentedControl;
struct LevelSceneSelectionContext;
struct LevelSurfaceFacePicks;
struct LevelSurfaceFaceTransformReport;
struct LevelViewFilterMaterials;
struct LevelFilterTagSet;
struct LevelViewFilterHidden;
struct LevelMapObjExportOptions;
struct LevelMapSoftBoundsChange;
enum class LevelPatchMatrixOperation;

enum class LevelObjectSelectionMode;
struct LevelPlacementRequest;
struct LevelPastePlacement;
enum class LevelNudgeDirection;
class LevelSweepDialog;
class LevelSweepGizmo;
class LevelComponentGizmo;
class LevelPlaneDragController;
struct LevelPlaneDragRequest;
class LevelCameraUvTool;
class LevelFindReplaceDialog;
struct LevelComponentTransformRequest;
struct LevelShapeRequest;
struct LevelBuildWorkspace;

class MaterialWorkbench;
class FxWorkbench;
class LevelMaterialAnimator;
struct MaterialMapUse;
class MaterialTaskLane;
class PackageEntryView;
class PackageStagingView;
class PackageFolderView;
struct PackageStageFileRequest;
struct PackageStageFilesResult;

class ActivityTimelineChart;
class AudioEditorDialog;
class AudioSessionDialog;
class AudioRecoveryDialog;
class AudioRecoveryDiscovery;
class ModelRecoveryDiscovery;
struct ModelOutputRecord;
class AudioBrowserWorker;
struct AudioBrowserResult;
class CodeFindBar;
class CollapsibleDrawer;
class CommandPaletteDialog;
class CompositionChart;
class DetailDrawer;
class ElidedLabel;
class EmptyStateView;
class StudioPopover;
class ImagePreviewView;
class TexturePreviewWorker;
class PackagePreviewWorker;
class LevelTextureAuditPanel;
class LevelGenerationDialog;
class TextureGenerationDialog;
class LevelAiEditDialog;
class SoundGenerationDialog;
struct PackagePreviewResult;
struct PackageCopyResult;
struct TexturePreviewSource;
struct TexturePreviewResult;
class LoadingPane;
class BusyIndicator;
class UiResponsivenessMonitor;
class MapViewport;
class LevelScenePanel;
class LevelVisibilityTree;
class LevelMapClassTable;
class LevelMapLayerList;
class LevelMapPropertiesEditor;
class LevelMapModsEditor;
class LevelObjectList;
class SidebarPage;
class SidebarSection;
class StudioSidebar;
class ModeRail;
class ModelViewport;
class ModelDesignDialog;
class ModelEditorDialog;
class ModelAssemblyDialog;
class ModelPreviewWorker;
class LevelRecoveryWriter;
class LevelPreviewWorker;
class LevelSurfaceTools;
class LevelSurfaceWorker;
struct LevelSurfaceResult;
struct LevelSurfaceStrokeState;
class CodeRecoveryWriter;
class PackageRecoveryWriter;
class PackageRecoveryDialog;
class PackageCopyBudget;
class PackageCopySession;
class CodeIndexWorker;
class CodeFilesPanel;
class CodeLanguagePanel;
class CodeQuickInfoPanel;
class CodeSignaturePanel;
struct StudioDiagnosticMarker;
class TextureEditorDialog;
class FontEditorDialog;
class NavigationTile;
class NoticeBar;
class StudioSpeech;
class StudioSoundCues;
enum class SoundCue;
class PageHeader;
class PageTransition;
class PaletteSwatchView;
class PipelineChart;
class QuickOpenDialog;
class ReleaseDialog;
class ProjectSearchPanel;
class WorkspaceHealthBanner;
class StudioCommandRegistry;
class StudioCodeEditor;
class StudioSyntaxHighlighter;
enum class StudioLanguage;
class WaveformView;
struct CrashReportInfo;

// The studio work surfaces the mode rail switches between. Each value maps to
// exactly one page in the mode stack.
enum class StudioMode {
	Workspace,
	Levels,
	Models,
	Textures,
	Audio,
	Packages,
	Code,
	Shaders,
	Effects,
	Build,
	Settings,
};

// One row per work surface, shared by the mode rail and the View menu so their
// labels, hints, and order cannot drift apart.
struct StudioModeDescriptor {
	StudioMode mode = StudioMode::Workspace;
	QString label;
	QString hint;
	QString iconName; // A studio_icons.h glyph name.
};

QVector<StudioModeDescriptor> studioModeDescriptors();
enum class LevelClipboardPlacement { Profile, Original, Cursor, Camera };

class ApplicationShell final : public QMainWindow {
	Q_OBJECT

public:
	explicit ApplicationShell(QWidget* parent = nullptr, std::unique_ptr<AudioPlaybackBackend> audioBackend = {});
	~ApplicationShell() override;

	// Exercises every work surface once so an offscreen CI run touches the real
	// widgets, refresh paths, and paint code rather than only the CLI.
	void runSelfTest();

	// How many start-up stages the constructor reports through
	// reportStartupStage() (app/studio_progress), so the start-up screen can
	// show how far along it is. startup_progress_smoke_test keeps it honest.
	[[nodiscard]] static constexpr int startupStageCount() { return 25; }

	// Opens a map, package, project folder, or text file the same way a drop
	// onto the window would, so command-line paths behave like drag and drop.
	void openPathFromCommandLine(const QString& path);
	// Select a package image in Textures and open it in the Texture Editor once
	// decoded. Accepts a package path or a texture/material reference, as the
	// Materials, Levels and Models surfaces name images.
	void editPackageImageInTextureEditor(const QString& reference);
	bool saveWorkspaceTo(const QString& path, bool overwrite = false, QString* error = nullptr);
	bool openWorkspaceFrom(const QString& path, QString* error = nullptr);
	void openWorkspaceFile();
	void saveCurrentWorkspaceFile();
	void saveWorkspaceFile();
	[[nodiscard]] QString activeWorkspacePath() const { return m_workspaceDocumentPath; }

	// Isolated, auto-saved managed workspaces stored in user data.
	[[nodiscard]] bool hasActiveManagedWorkspace() const { return m_activeManagedWorkspace.has_value(); }
	[[nodiscard]] const std::optional<ManagedWorkspace>& activeManagedWorkspace() const { return m_activeManagedWorkspace; }
	[[nodiscard]] QString activeManagedWorkspaceId() const { return m_activeManagedWorkspace ? m_activeManagedWorkspace->id : QString(); }
	bool createManagedWorkspaceFromRequest(const WorkspaceCreateRequest& request, QString* error = nullptr);
	bool openManagedWorkspace(const QString& workspaceIdOrPath, QString* error = nullptr);
	bool saveActiveManagedWorkspaceState();
	void closeActiveManagedWorkspace();
	WorkspaceIncorporateResult incorporateIntoActiveWorkspace(const QStringList& sourcePaths,
		const WorkspaceIncorporateOptions& options = {});
	WorkspaceIncorporateResult incorporatePackageEntriesIntoActiveWorkspace(const QStringList& virtualPaths);
	[[nodiscard]] QString openPackageDisplayName() const;
	bool createActiveWorkspaceSavePoint(const QString& message, const QString& tag = {}, QString* error = nullptr);
	bool restoreActiveWorkspaceSavePoint(const QString& snapshotId, QString* error = nullptr);
	[[nodiscard]] WorkspaceAssetScope levelAssetScope() const { return m_levelAssetScope; }
	void setLevelAssetScope(WorkspaceAssetScope scope);
	void openProjectAsPackage();
	[[nodiscard]] QString projectDialogDirectory() const;
	// Export the currently displayed frame through the shared cancellable model
	// service. The selected mesh and package protection are immutable snapshots.
	bool exportSelectedModelTo(const QString& path, bool overwrite, QString* error = nullptr);
	// A draft has no disk identity until Save As adopts a reviewed destination.
	void createCodeDocument();
	bool saveCodeDocumentAs(const TextFileWriteTarget& target, QString* error = nullptr);
	bool recoverCodeDocument(const QString& path, QString* error = nullptr);
	void checkpointCodeDocuments();
	void checkpointPackageDocument();
	bool recoverPackageDocument(const QString& directory, const QString& id, const QByteArray& manifestSha256,
		const QString& destination, QString* error = nullptr);
	// Shared document operations also used by the New/Save/Recover controls.
	bool createLevelDocument(const LevelMapCreateRequest& request, QString* error = nullptr);
	bool saveLevelDocument(const QString& path, bool overwrite, QString* error = nullptr);
	[[nodiscard]] bool canRevertLevelMap() const;
	bool revertLevelDocument(bool confirm = true, QString* error = nullptr);
	// Import Map, Export Selection as Map and Export Map from a chosen path, as
	// the File commands run them (app/level_map_transfer_actions.cpp): Import
	// shows its preview window; the exports write on a worker behind a
	// cancellable progress window and never change the document's path.
	bool importLevelMapFile(const QString& path, QString* error = nullptr);
	bool exportLevelMapSelectionFile(const QString& path, bool worldspawnKeys = true, QString* error = nullptr);
	bool exportLevelMapCopyFile(const QString& path, std::optional<LevelSceneStorage> storage = std::nullopt, QString* error = nullptr);
	// Export Map as OBJ and Export Selection as OBJ to a chosen .obj: material
	// images and sizes come from the open package on the same worker.
	bool exportLevelMapObjFile(const QString& path, const LevelMapObjExportOptions& options, QString* error = nullptr);
	// The Map tab's Map Properties and Mods (level_map_inspector_actions.cpp):
	// one undo step each through core/level_map_inspector.h; a refusal is
	// shown in the status bar and beside the controls.
	bool applyLevelMapSoftBounds(const LevelMapSoftBoundsChange& change, QString* error = nullptr);
	bool applyLevelMapEnabledMods(const QStringList& mods, QString* error = nullptr);
	bool recoverLevelDocument(const QString& path, QString* error = nullptr);
	const LevelMapDocument& levelDocument() const { return m_levelMapDocument; }
	// The camera's UV tool while it is on (level_camera_uv_tool_actions.cpp),
	// or null: its surface, pivot and handle positions.
	[[nodiscard]] const LevelCameraUvTool* levelCameraUvTool() const;
	void checkpointLevelDocument();
	bool applyLevelPatch(const LevelMapPatch& patch, int patchId = -1, QString* error = nullptr);
	bool applyLevelPatchStitch(int first, int second, const LevelPatchStitchRequest& request, QString* error = nullptr);
	// Caps every patch of `patchIds` as one undo step (core capLevelMapPatches).
	bool applyLevelPatchCaps(const QVector<int>& patchIds, const LevelPatchCapRequest& request, QString* error = nullptr);
	bool applyLevelBrushGeometry(const LevelMapBrush& brush, int brushId, QString* error = nullptr);
	bool applyLevelRotation(const LevelMapRotationRequest& request, QString* error = nullptr);
	// Scale Selection…'s commit: factors about a pivot, or the picked components' scale.
	bool applyLevelScale(const LevelMapScaleRequest& request, QString* error = nullptr);
	bool applyLevelSurfaceEdit(const LevelSurfaceEditPlan& plan, QString* error = nullptr);
	// `cameraTargets`: the picked faces when there are any (TrenchBroom's
	// face selection), otherwise the Surfaces tab's target.
	bool queueLevelSurfaceEdit(const LevelSurfaceRequest& request, QString* error = nullptr, bool cameraTargets = false);
	// Move Textures Up/Down/Left/Right (and Coarse and Fine) and Flip Textures
	// Horizontally/Vertically, as the 3D camera sees the faces
	// (app/level_camera_texture_actions.cpp, core/level_camera_texture.h).
	bool runLevelCameraTextureCommand(const QString& commandId, QString* error = nullptr);
	bool copyLevelSurfaceSettings(LevelSurfaceFace face, QString* error = nullptr);
	bool pasteLevelSurfaceSettings(const QVector<LevelSurfaceFace>& faces, const LevelSurfacePasteOptions& options = {}, QString* error = nullptr);
	bool pasteLevelSurfaceTargets(const QVector<LevelMaterialTarget>& targets, const LevelSurfacePasteOptions& options = {}, QString* error = nullptr);
	const LevelSurfaceClipboard& levelSurfaceClipboard() const { return m_levelSurfaceClipboard; }
	// Reset Textures (bobToolz) on the surface worker as one undo step: the
	// Surfaces target unless `request.wholeMap`, which leaves out what the
	// views hide (app/level_surface_quick_actions.cpp).
	bool startLevelTextureReset(LevelTextureResetRequest request, QString* error = nullptr);
	void cancelLevelSurfaceEdits();
	bool levelSurfaceEditsPending() const;
	bool applyLevelMaterialPaint(const QVector<LevelMaterialTarget>& targets, const QString& material, QString* error = nullptr);
	bool sampleLevelMaterialTarget(const LevelMaterialTarget& target, QString* error = nullptr);
	void chooseLevelPaintMaterial(const QString& material);
	[[nodiscard]] QString levelPaintMaterial() const { return m_levelPaintMaterial; }
	// The Levels sidebars, for tests: leading holds the browsers by default.
	[[nodiscard]] StudioSidebar* levelSidebar(bool leading) const { return leading ? m_levelLeadingSidebar : m_levelTrailingSidebar; }
	bool showLevelSidebarTab(const QString& tabId, bool focus = false) { return showLevelSidebarPage(tabId, QString(), focus); }
	bool applyLevelBrushPrimitive(const LevelBrushPrimitiveRequest& request, QString* error = nullptr);
	bool applyLevelBrushMerge(const LevelBrushMergePlan& plan, QString* error = nullptr);
	bool captureLevelViewState(LevelViewState* state, QString* error = nullptr);
	bool restoreLevelViewState(const LevelViewState& state, QString* error = nullptr);
	bool captureLevelBookmark(const QString& name, QString* error = nullptr);
	bool restoreLevelBookmark(const QString& id, QString* error = nullptr);
	bool replaceLevelBookmarks(const LevelViewBookmarks& bookmarks, QString* error = nullptr);
	bool reloadLevelBookmarks(QString* error = nullptr);
	[[nodiscard]] const LevelViewBookmarks& levelBookmarks() const { return m_levelBookmarks; }
	// Reopens what was open when the studio last closed, while the preference
	// is on: the package, the map, and the code editor's tabs. Files gone since
	// are skipped and counted in the status message.
	void restoreLastSession();
	// Starts the session once the window is up. After a session that ended
	// without shutting down, it offers that session and its crash report
	// instead of reopening it, since one of its files may be what crashed it;
	// otherwise it reopens the last session when `reopenLast` is set. From
	// then on what is open is recorded as it changes, so a crash loses none
	// of it.
	void beginSession(bool reopenLast);

	// Renders every work surface to <directory>/NN-<mode>.png. Documentation
	// screenshots and visual review use it to see the real widgets without a
	// person driving the window. Returns the files written.
	QStringList captureUiSnapshots(const QString& directory);

	// Answers "open the editable source of this game model?" without a dialog
	// when Mesh Editor is chosen on a model whose source is known: 1 opens the
	// source, 0 imports the game file, -1 cancels. For tests.
	std::function<int(const QString&)> modelSourcePrompt;

protected:
	// A change of layout direction mirrors the docked panels with the rest of
	// the window, which QMainWindow's dock areas would not do by themselves.
	void changeEvent(QEvent* event) override;
	void closeEvent(QCloseEvent* event) override;
	void dragEnterEvent(QDragEnterEvent* event) override;
	void dragMoveEvent(QDragMoveEvent* event) override;
	void dropEvent(QDropEvent* event) override;
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void buildUi();
	void registerAssetWorkbenchCommands();
	// Generative AI: the Level, Texture, and Sound Generators, Edit Map with
	// AI, and the image and sound model settings (ai_generation_actions.cpp).
	void registerAiGenerationCommands();
	// Package and Release, the Workspace Releases card and game asset
	// indexing (release_actions.cpp).
	void registerReleaseCommands();
	// `scopeId` is project, maps, models or textures; items are absolute paths.
	void showReleaseDialog(const QString& scopeId = QString(), const QStringList& items = {});
	void packageCurrentMapFromUi();
	void packageCurrentModelFromUi();
	void packageCurrentTexturesFromUi();
	void recordReleaseChangeFromUi();
	// Indexes an installation's stock packages on a worker, as an Activity
	// task; `done` runs on the GUI thread with the outcome.
	void indexGameAssets(const QString& installationId, std::function<void(bool)> done = {});
	bool cancelGameAssetIndexing(const QString& taskId);
	[[nodiscard]] QString gameAssetIndexStateText(const GameInstallationProfile& profile) const;
	void refreshReleaseCard();
	// The open project's manifest, its folder defaults when it has none, or an
	// empty manifest (no root) when no project is open.
	[[nodiscard]] ProjectManifest currentProjectManifestOrDefault() const;
	// The installation releases and dependency checks use for the open project:
	// its linked one, else one of its game (see releaseInstallationFor).
	[[nodiscard]] bool releaseGameInstallation(GameInstallationProfile* profile) const;
	bool saveProjectReleaseSettings(const ProjectReleaseSettings& release, const QString& gameKey, QString* error);
	// The file on disk behind an entry of an open folder package, or empty.
	[[nodiscard]] QString openPackageFilePathFor(const QString& virtualPath) const;
	[[nodiscard]] QListWidgetItem* disabledReleaseItem(const QString& text) const;
	void showLevelGenerator();
	void showTextureGenerator();
	void showLevelAiEditor();
	void showSoundGenerator();
	[[nodiscard]] QString generationGame() const;
	[[nodiscard]] QStringList generationTextureNames(const QString& game) const;
	// Shared first-use consent dialog for Assistant and generators; saves and syncs consent.
	bool confirmAiRequestConsent(const QString& objectPrefix, const QString& displayName, const QString& host, const QString& consentKey,
		const AiHttpRequest& request, const QString& explanationText);
	// `explanation`, when given, says what the request carries in place of
	// the generators' "the description and settings".
	bool confirmGenerationSend(const QString& connectorId, const QString& displayName, const QString& endpoint, const AiHttpRequest& request,
		const QString& explanation = QString());
	// A generator's request or build as an Activity row; pass `onCancel` to make Activity Center's Cancel button stop it.
	QString beginGenerationTask(const QString& title, const QString& detail, std::function<void()> onCancel = {});
	void endGenerationTask(const QString& id, bool succeeded, bool cancelled, const QString& summary);
	QWidget* buildAiImageSettingsGroup();
	void refreshAiImageModelFields();
	void saveAiImageModelFields();
	void useAiImageConnector(const QString& connectorId);
	QWidget* buildAiSoundSettingsGroup();
	void refreshAiSoundModelFields();
	void saveAiSoundModelFields();
	void useAiSoundConnector(const QString& connectorId);
	void refreshAssetWorkbenchCommands();
	QString selectedWorkbenchAssetPath(StudioMode mode) const;
	void revealWorkbenchAsset(StudioMode mode);
	void addAssetPackageMenu(PageHeader* header, StudioMode mode);
	void buildCommands();
	void buildMenuBar();
	void buildToolBar();
	void buildStatusBar();
	QWidget* buildWorkspacePage();
	QWidget* buildLevelsPage();
	QWidget* buildModelsPage();
	QWidget* buildAssetWorkspace(StudioMode mode, QWidget* browser);
	void showStudioEditor(StudioMode mode, QDialog* editor);
	// Modeller: the Models page's sidebars and the preview's controls profile (model_page.cpp).
	void buildModelSidebars(QSplitter* workbench, QWidget* browser, QWidget* centre, QWidget* appearance);
	void applyModelViewportProfile();
	void refreshModelSkeletonPanel();
	void showModelDesign();
	// `source` opens that .mesh.json instead of the selected model.
	void showModelEditor(const ModelMesh* initial = nullptr, const QString& source = {});
	void showModelAssembly();
	QWidget* buildTexturesPage();
	void showTextureEditor(bool editSelected = false);
	void showFontEditor(bool editSelected = false);
	void openPackageFontInFontEditor(const QString& virtualPath);
	void openFontPathInFontEditor(const QString& filePath);
	QWidget* buildAudioPage();
	QWidget* buildPackagesPage();
	QWidget* buildCodePage();
	QWidget* buildShadersPage();
	QWidget* buildEffectsPage();
	QWidget* buildBuildPage();
	QWidget* buildSettingsPage();
	QWidget* buildSidePanel();
	void setMode(StudioMode mode);
	[[nodiscard]] StudioMode currentMode() const;
	// "<page> — <project> — SlopStudio", for the task bar and window switchers.
	void refreshWindowTitle();
	// Copies each page header's context line onto its Workspace tile.
	void refreshWorkspaceTiles();
	// Sizes the Workspace page's short lists (recent projects, installations)
	// to their rows.
	void fitWorkspaceLists();
	void refreshModeAvailability();
	// Updates every page header's context line and swaps each work surface
	// between its empty state and its workbench to match what is open.
	void refreshSurfaceStates();
	// Restores every work-surface splitter to its built-in proportions, closes
	// the panels, and expands the rail.
	void resetLayout();
	void showCommandPalette();
	// Go to File (Ctrl+P): recent files, the project's files, and the open
	// package's entries, each opened on the surface that shows it.
	void showQuickOpen();
	void openQuickOpenKey(const QString& key);
	void runCommand(const QString& commandId);
	// Page-specific keys (Del, F2, Ctrl+Z, Ctrl+S, Escape, ...) only fire while
	// keyboard focus is inside their page; see StudioCommandRegistry.
	void installShortcutScopes();
	// Ctrl+F: the current page's search or filter field, the code editor's find
	// bar on the Code page, and the Workspace search everywhere else.
	void focusCurrentPageSearch();
	// After a mode switch, keyboard focus moves into the new page so its keys
	// work straight away -- unless the keyboard is in the rail, moving from
	// page to page with the arrow keys; `leavingRail` takes it out of there.
	void focusPagePrimaryWidget(StudioMode mode, bool leavingRail = false);
	void copyProjectManifest();
	void validateProject();
	void showLocalizationReport();
	void reviewAiProposal();

	// Navigation between surfaces. Every list row that names a file, a
	// package entry, a map object, or a task can take the user to it.
	// Opens a package entry where it belongs: textures, models, and sounds on
	// their own surfaces; maps, shaders, and scripts from a temporary copy.
	void openPackageEntry(const QString& virtualPath, qsizetype entryIndex = -1);
	// Shows the entry selected in the Packages browser, inside its folder.
	void revealPackageEntry(const QString& virtualPath, qint64 sourceOrdinal = -1);
	bool showAssetEntry(StudioMode mode, const QString& virtualPath);
	// Finds the image a shader or map reference names; references usually
	// omit the extension. Empty when the open package has no such image.
	[[nodiscard]] QString resolveTextureReference(const QString& reference) const;
	void showTextureReference(const QString& reference);
	// Verified immutable batches stay owned for the studio session; each
	// request gets a fresh namespace and never replaces another open copy.
	PackageCopyResult preparePackageCopies(const QVector<qsizetype>& entryIndexes);
	QString extractPackageEntryCopy(const QString& virtualPath, qsizetype entryIndex = -1);
	bool selectLevelMapObjectBySelector(const QString& selector);
	void openWorkspaceRow(const QListWidgetItem* item);
	void activateActivityTask(const QString& taskId);
	[[nodiscard]] StudioMode modeForActivitySource(const QString& source) const;
	void showSettingsCategory(int index);
	void activateStatusChip(QAbstractButton* chip);
	void showAssetContextMenu(QListWidget* list, StudioMode mode, const QPoint& position);
	void showShaderGraphContextMenu(const QPoint& position);
	void activateShaderGraphItem(QTreeWidgetItem* item);
	void showBuildStageDetails(const QString& stageId);
	void refreshCommandEnablement();
	void refreshStatusChips();
	// Coalesces chip refreshes: many state changes in one event-loop pass cost
	// one refresh. Compiler discovery is cached for a short while on top.
	void scheduleStatusChipRefresh();
	void openDroppedPath(const QString& path);
	void loadShellState();
	void saveShellState();
	void refreshWorkspaceDashboard();
	void registerManagedWorkspaceCommands();
	void createManagedWorkspaceFromUi();
	void editActiveManagedWorkspaceFromUi();
	void duplicateSelectedManagedWorkspaceFromUi();
	void deleteSelectedManagedWorkspaceFromUi();
	void incorporateFilesFromUi(const QString& suggestedSubfolder = {}, const QString& fileFilter = {}, const QString& dialogTitle = {});
	void incorporateFolderFromUi(const QString& suggestedSubfolder = {});
	void incorporateDroppedPathsFromUi(const QStringList& paths);
	void removeSelectedWorkspaceContentFromUi();
	void openSelectedWorkspaceContentFromUi();
	void reviewWorkspaceCreditForPath(const QString& virtualPath);
	void notifyActiveWorkspaceContentChanged(const QString& touchedPath = {});
	void showStatusWorkspacePopover();
	void populateWorkspaceSwitcherContainer(QWidget* container, StudioPopover* popover);
	void createSavePointFromUi(const QString& message = {}, const QString& tag = {});
	void inspectSavePointDiffFromUi();
	void restoreSelectedSavePointFromUi();
	void deleteSelectedSavePointFromUi();
	void applySelectedCreditsFromUi(WorkspaceAttributionStatus status);
	void previewWorkspaceCreditsFromUi();
	void scheduleManagedWorkspaceAutoSave();
	void captureActiveManagedWorkspaceState();
	void applyManagedWorkspaceSettings(const ManagedWorkspace& workspace);
	void refreshManagedWorkspacePanels();
	void refreshManagedWorkspaceList();
	void refreshWorkspaceContentPanel();
	void refreshWorkspaceSavePointsPanel();
	void refreshWorkspaceCreditsPanel();
	void refreshWorkspaceOverviewPanel();
	void updateWorkspacePageVisibility();
	void populateCreditsEditorFromSelection();
	void showWorkspaceHubTab(const QString& tabId);
	void openGameInstallationsSettings();
	void populateSelectedInstallationEditor();
	void saveSelectedInstallationSettings();
	void refreshSelectedInstallationMods();
	void browseSelectedInstallationSourcePort();
	void reloadActiveWorkspacePackageIfOpen();
	void refreshLevelAssetScopeControls();
	void syncLevelAssetScopeToWorkspace();
	void initializeCurrentProjectManifest();
	void refreshRecentProjects();
	void openProjectFolder();
	void addGameInstallationProfile();
	// Scans the Steam and GOG libraries off the interface thread, as an
	// Activity task that can be cancelled.
	void detectGameInstallationProfiles();
	void finishGameInstallationDetection(const QVector<GameInstallationDetectionCandidate>& candidates, const QString& taskId, bool cancelled);
	void importSelectedDetectedInstallation();
	void removeSelectedGameInstallation();
	void selectCurrentGameInstallation();
	void refreshGameInstallations();
	// The Allow test maps check box follows the installation selected in the
	// list and sets that installation's read-only flag.
	void refreshInstallTestMapsToggle();
	void setSelectedInstallationTestMaps(bool allowed);
	QString selectedGameInstallationId() const;
	int selectedDetectedInstallationIndex() const;
	void openPackageFile();
	void openPackageFolder();
	void closePackage();
	void loadPackagePath(const QString& path);
	// Opening another package replaces the staged plan against this one; this
	// asks first when there is one. True means go ahead.
	bool confirmStagedPackageChangesHandled();
	// A loose texture, model, or sound: its folder is browsed as a folder
	// package and the file selected on its surface.
	void showLooseAsset(const QString& path, AssetPreviewKind kind);
	void refreshPackageBrowser();
	void refreshWorkspacePackageContext();
	void refreshLevelTextureAudit();
	void applyLevelTextureAudit();
	void refreshWorkspaceContextPanels();
	void refreshProjectProblemsPanel();
	void refreshWorkspaceSearch();
	void scheduleWorkspaceSearch();
	void refreshChangedFilesPanel();
	void refreshProjectDependencyGraph();
	void refreshRecentActivityTimeline();
	void openLevelMapFile();
	void loadLevelMapPath(const QString& path);
	// Closes the open map, asking about unsaved edits first, and shows the
	// empty page with its recent maps.
	void closeLevelMap();
	void refreshLevelsRecentMaps();
	// Lists the maps of the WAD in the path field and shows the chooser only
	// when the path is a WAD.
	void refreshLevelMapNameChoices();
	void refreshLevelMapWorkbench();
	// The Objects filter: plain words narrow the list by name; a term that
	// tests a property (tag=3, class:light, light>200) queries every object's
	// properties, all terms together.
	void filterLevelMapObjects();
	void updateLevelObjectFilterState();
	// Selects every object the Objects filter keeps (Enter in the filter).
	void selectMatchingLevelMapObjects();
	// `objects` less those hidden in the view, which every Select command
	// leaves out: selecting one would show it again, and a Delete would then
	// reach it. `leftHidden` counts them.
	[[nodiscard]] QVector<LevelMapSelectionRef> visibleLevelMapObjects(const QVector<LevelMapSelectionRef>& objects, int* leftHidden) const;
	// Whether the open map names its textures with their "textures/" folder,
	// as most Quake III maps do; worked out once for a pass over many names.
	[[nodiscard]] bool mapTextureNamesPrefixed() const;
	[[nodiscard]] QString mapTextureNameForEntry(const QString& virtualPath, bool prefixed) const;
	// A list of package entries (Models, Sounds) filtered by its field: plain
	// words as every filter does, or a query over each entry's path, name,
	// ext, folder, type, and size, whether in the package or a loose file.
	void filterEntryList(QListWidget* list, QLineEdit* filter);
	// Says in the status bar when a query tests a key none of the list's items
	// has, which is usually a typing slip rather than a real empty result.
	// Says once for each query typed in `field` which of its keys nothing in
	// the list has, not again each time a refresh filters with it.
	void reportUnknownQueryKeys(QLineEdit* field, const StudioQuery& query, const QSet<QString>& known);
	// Remembers the property queries typed into `field` (when it is left or
	// Enter is pressed) under `filterId`, and offers them again: typing narrows
	// them, and Down in the field lists them all.
	void rememberFilterQueries(QLineEdit* field, const QString& filterId);
	// The Shaders stage graph filtered by its field: plain words as every tree
	// filter does, or a query over each shader's name, counts of stages,
	// textures, and missing textures, directives (cull=none, surfaceparm), and
	// stages' blend, map, and rgbgen, keeping a matching shader's whole tree.
	void filterShaderGraph();
	// The Code page's file tree filtered by its field: plain words as every
	// tree filter does, or a query over each file's name, ext, folder (from the
	// project root), size, and language, keeping the folders of the matches.
	void filterCodeTree();
	QHash<QString, StudioQueryProperties> m_shaderQueryProperties;
	// The file browser owns its asynchronous catalog and metadata filters.
	CodeFilesPanel* m_codeFilesPanel = nullptr;
	QString m_codeFilesActivityId;
	// The query finding the objects that share an inspector row's value, such
	// as light=300 or tag=3; empty for a row no query can test.
	[[nodiscard]] QString inspectorRowQuery(const QTreeWidgetItem* item) const;
	// Shows the Objects tab filtered by `query`, focused so Enter selects them.
	void findLevelMapObjectsLike(const QString& query);
	void refreshLevelMapSelection(const LevelMapInspectionSummary* summary = nullptr);
	// Level editor profiles: which views the Levels page shows, how they
	// answer the mouse and keys, and the 3D camera's link to the 2D view.
	[[nodiscard]] bool levelMap3DShowing() const;
	[[nodiscard]] bool levelMap2DShowing() const;
	void applyLevelEditorProfile(bool profileChanged, bool preserveWorkspace = false);
	void refreshLevelViewportShortcuts();
	[[nodiscard]] QString levelControlsAccessibleText(const QString& section, const QString& view) const;
	void applyLevelViewLayout(LevelViewLayout layout);
	MapViewport* createLevelPlanViewport(int index);
	void activateLevelPlanViewport(MapViewport* view);
	void synchronizeLevelPlanViews(bool frame = false);
	void synchronizeLevelViewNavigation(MapViewport* source, bool fit = false);
	void frameLevelPlanViews(bool selection = true);
	// Plan framing (app/level_plan_framing_actions.cpp): a one-plan projection
	// change keeps the zoom and centres on the selection or the camera; Zoom
	// 100%; Reset 2D Views; the profile's Radiant framing for Frame Selection
	// and the three-plan Top, Front and Side View (core/level_navigation.h).
	void registerLevelPlanFramingCommands();
	void refreshLevelPlanFramingCommands();
	[[nodiscard]] bool levelPlanCameraPoint(std::array<double, 3>* point) const;
	[[nodiscard]] bool levelPlanFocusPoint(std::array<double, 3>* point, bool* selection = nullptr) const;
	bool recentreLevelPlanForProjection(MapViewport* view, int projection);
	bool centreLevelPlanViewsOnFocus();
	void frameLevelMapSelectionFromUi();
	void focusLevelPlanViewsRadiant();
	void zoomLevelPlanViewsActualSize();
	void resetLevelPlanViews();
	[[nodiscard]] bool levelPlanViewsResettable() const;
	void followLevelCamera(bool force = false);
	void chooseLevelViewLinks(const LevelViewLinks& links);
	void refreshLevelViewLinkActions();
	void chooseLevelViewLayout(const QString& preference);
	void saveLevelViewSplitters();
	void toggleLevelViewMaximized();
	void restoreLevelViewWorkspace(bool focus = false);
	void equalizeLevelViews();
	// Show Top, Front and Side View (app/level_plan_pane_actions.cpp): which
	// plan panes the three-plan layouts show. One always stays shown.
	void registerLevelPlanPaneCommands();
	bool showLevelPlanPane(int index, bool shown);
	void applyLevelPlanPaneVisibility();
	void moveLevelActivePlanToShownPane();
	void refreshLevelPlanPaneActions();
	QWidget* buildLevelAuthoringBar();
	// The tool toggles that lead the authoring bar: one tool is always on,
	// Select by default. The tool settings row shows only for a tool that has
	// settings (paint, sample, draw brush).
	void chooseLevelTool(const QString& toolId);
	void deactivateOtherLevelTools(const QString& keepToolId);
	bool m_switchingLevelTool = false;
	void refreshLevelToolShelf();
	[[nodiscard]] QString currentLevelTool() const;
	// The Levels sidebars (level_sidebar_actions.cpp). The page builders take
	// the panels buildLevelsPage() made and add the browsers that live only on
	// the sidebars.
	struct LevelSidebarContent {
		QWidget* objects = nullptr;
		QWidget* scene = nullptr;
		QWidget* palette = nullptr;
		QWidget* placement = nullptr;
		QWidget* textures = nullptr;
		QWidget* statistics = nullptr;
		QWidget* inspector = nullptr;
		QWidget* definitions = nullptr;
		QWidget* surfaces = nullptr;
		QWidget* health = nullptr;
		QWidget* details = nullptr;
		QWidget* outline = nullptr;
		QWidget* history = nullptr;
	};
	void buildLevelSidebars(const LevelSidebarContent& content);
	SidebarPage* createLevelSidebarPage(const QString& tabId, bool scrollable);
	SidebarSection* addLevelSidebarSection(SidebarPage* page, const QString& sectionId, const QString& title, QWidget* body, int stretch = 0,
		bool expandedByDefault = true);
	// Opens or folds a section the way it was last left, or as the default.
	void restoreLevelSidebarSection(SidebarSection* section, bool expandedByDefault);
	QWidget* buildLevelViewOptions();
	QWidget* buildLevelLayoutOptions();
	QWidget* buildLevelNavigationOptions();
	[[nodiscard]] SidebarPage* levelSidebarPage(const QString& tabId) const;
	[[nodiscard]] StudioSidebar* levelSidebarHolding(const QString& tabId) const;
	// Shows a tab wherever it sits, opening its section and, when asked,
	// moving keyboard focus into the page.
	bool showLevelSidebarPage(const QString& tabId, const QString& sectionId = QString(), bool focus = false);
	void arrangeLevelSidebars(const LevelSidebarArrangement& arrangement);
	[[nodiscard]] LevelSidebarArrangement currentLevelSidebarArrangement() const;
	[[nodiscard]] LevelSidebarArrangement savedLevelSidebarArrangement() const;
	void applyLevelSidebarProfile();
	void refreshLevelSidebarTitles();
	void restoreLevelSidebarState();
	void saveLevelSidebarState();
	void showLevelSidebarTabMenu(StudioSidebar* sidebar, const QString& tabId, const QPoint& globalPosition);
	void moveLevelSidebarPage(const QString& tabId);
	void resetLevelSidebars();
	void setLevelSidebarCaptions(bool show);
	void toggleLevelSidebar(bool leading);
	// Show Surfaces shows the Surfaces tab, or hides it again when it is
	// showing, as NetRadiant Custom's S toggles its Surface Inspector.
	void toggleLevelSurfacesTab();
	void refreshLevelSurfacesToggle();
	void registerLevelSidebarCommands();
	// Tools from the other editors (level_editing_actions.cpp): brush
	// entities, region selections, detail, drop to floor, intersection.
	void registerLevelEditingCommands();
	void refreshLevelEditingCommands();
	void tieLevelMapSelectionFromUi(const QString& className);
	void selectLevelMapRegionFromUi(LevelMapRegionSelection mode);
	[[nodiscard]] bool canSelectLevelMapRegion(LevelMapRegionSelection mode) const;
	void refreshLevelRegionSelectionCommands();
	bool m_levelRegionSelectionBusy = false;
	void selectLevelMapObjectsFromUi(LevelObjectSelectionMode mode);
	// anyMapFormat admits Doom maps too, for Expand Selection to Layers.
	[[nodiscard]] bool canSelectLevelMapObjects(bool sourceLines, bool includeComponents = false, bool anyMapFormat = false) const;
	[[nodiscard]] bool canSelectLevelMapType() const;
	[[nodiscard]] bool canSelectLevelMapTextured() const;
	// An empty material uses the current paint material; Find and Replace
	// Textures passes its Find text, and `withinSelection` for its scope.
	void selectLevelMapTexturedFromUi(const QString& material = QString(), bool withinSelection = false);
	void reconcileLevelTexturedSelection(bool checkFilters = true);
	void refreshLevelTexturedSelectionViews();
	// Faces picked by Select Textured join component transforms in Face mode
	// without selecting their brushes, as NRC's face mode transforms them.
	[[nodiscard]] LevelSurfaceFacePicks levelComponentFacePicks() const;
	[[nodiscard]] QVector<LevelMapComponentSet> levelComponentTransformSets(QString* error = nullptr) const;
	// Keep the picks on their transformed faces; undo and redo restore the
	// recorded picks whose geometry matches the map again.
	void adoptLevelTexturedFaces(const QVector<LevelSurfaceFace>& before, const QHash<int, QByteArray>& beforeGeometry,
		const LevelSurfaceFaceTransformReport& report);
	void refreshLevelObjectSelectionCommands();
	bool m_levelObjectSelectionBusy = false;
	void setLevelMapDetailFromUi(bool detail);
	void dropLevelMapSelectionToFloorFromUi();
	void intersectLevelMapSelectionFromUi();
	void moveLevelMapSelectionToWorldFromUi();
	// Move Primitives to Entity (last- or first-selected target), Move Selected
	// to World and Explode Entity (core/level_entity_ownership.h).
	void moveLevelMapPrimitivesToEntityFromUi(bool lastSelected);
	void moveLevelMapSelectedPrimitivesToWorldFromUi();
	void explodeLevelMapEntitiesFromUi(bool renameTargetNames);
	// Set Entity Colour (NetRadiant Custom's K) and Normalise Entity Colour,
	// one undo step each through core/level_entity_colour.h.
	void setLevelMapEntityColourFromUi();
	void normaliseLevelMapEntityColourFromUi();
	void refreshLevelEntityColourCommands();
	// Layer commands (level_scene_layer_actions.cpp, core/level_scene_layers.h):
	// Expand Selection to Layers runs through selectLevelMapObjectsFromUi; Move
	// to Layer is a popup at the pointer and a submenu of the view context menu.
	void registerLevelSceneLayerCommands();
	void refreshLevelSceneLayerCommands();
	QMenu* buildLevelMoveToLayerMenu(QWidget* parent);
	void showLevelMoveToLayerPopup();
	void moveLevelSelectionToLayerFromUi(const QString& layerId);
	// TrenchBroom's Create <class> commands, one per class of the loaded entity
	// definitions (level_entity_create_actions.cpp, core/level_entity_create.h):
	// registered again whenever the classes change, enabled for the open map
	// and selection. `placement`, when given, replaces the pointer's.
	void refreshLevelEntityCreateCommands();
	void createLevelEntityFromUi(const QString& className, const LevelPastePlacement* placement = nullptr);
	// Create Entity…: type a class, then create it as its own command would.
	void showLevelEntityCreatePicker();
	// Where a cursor paste and a created point entity go: the camera's ray
	// through the pointer, or the active plan view's plane under it, each at
	// the middle of the view when the pointer is elsewhere.
	bool levelCursorPlacement(LevelPastePlacement* placement, QString* error);
	[[nodiscard]] QStringList levelBrushEntityClasses() const;
	[[nodiscard]] EntityDefinitionCatalogue levelEntityCatalogue() const;
	QMenu* buildLevelBrushEntityMenu(QWidget* parent);
	// Uses the map's game's built-in classes while no project definitions are
	// loaded, and drops them for a project's or a Doom map.
	void refreshBuiltinEntityDefinitions();
	// A brush class from the Entities browser: the selected brushes become
	// one, or, dropped on a view with none selected, a new brush of it.
	void placeLevelBrushEntity(const QString& className, const QPointF& viewPoint);
	// The Inspector's Transform section: the selection's centre and size as
	// numbers, edited in place like Blender's Item panel.
	QWidget* buildLevelTransformPanel();
	void refreshLevelTransformPanel();
	void applyLevelTransformField(bool size, int axis);
	// Counts beside the sidebar tab titles: objects, issues, history.
	void refreshLevelSidebarBadges();
	// The Entities tab's details of the class chosen in its palette, and
	// placing that class in the middle of the active view.
	void refreshLevelEntityClassInfo();
	void placeLevelPaletteInView();
	// Texture names as maps write them for every texture image in the open
	// package: textures/base/wall.tga is base/wall.
	[[nodiscard]] QStringList levelPackageTextureNames();
	void setLevelTextureTileSize(int pixels);
	// Game and mod packs for idTech 1-4 (level_game_packs_actions.cpp).
	void registerLevelGamePackCommands();
	void buildLevelGamePackSection(SidebarPage* page);
	void refreshActiveLevelPack(bool forceReloadDefinitions = false);
	void refreshLevelGamePackControls();
	void setActiveLevelGamePack(const QString& gamePackId, const QStringList& modPackIds, bool syncMapMods = false, bool userChosen = true);
	void openLevelGamePacksDialog();
	void importCustomLevelPackFromUi();
	void syncActiveLevelPackModsToMap();
	[[nodiscard]] const LevelResolvedPack& activeLevelPack() const { return m_activeLevelPack; }

	// Map tab: worldspawn keys and the pre-build checklist; View tab: display
	// filters (level_sidebar_panels.cpp).
	void buildLevelMapSettings(SidebarPage* page);
	void refreshLevelMapSettings();
	void addLevelWorldspawnKey(const QString& initialKey = QString());
	// Map tab inspector: layer summary, Map Properties, Mods and Statistics
	// with Map Info's class table, and the Map Info command
	// (level_map_inspector_actions.cpp).
	void buildLevelMapInspector(SidebarPage* page, QWidget* statistics);
	void refreshLevelMapInspector();
	void showLevelMapInfo();
	// Map Health quick-fix and ignore controls (level_health_actions.cpp).
	QWidget* buildLevelHealthActionBar();
	void installLevelHealthDelegate();
	void appendLevelMapHealthIssues();
	void applyLevelHealthListFilter();
	void updateLevelHealthActionBar();
	void syncLevelHealthViewportHighlights();
	void activateLevelHealthItem(QListWidgetItem* item);
	bool repairSelectedLevelHealthIssue();
	bool repairLevelHealthIssues(const QString& onlyKind = QString(), bool selectionOnly = false);
	bool toggleSelectedLevelHealthIssueIgnored();
	// Floating Adjust Last Operation (F9) card for Levels (level_last_operation.cpp).
	void registerLevelLastOperationCommand();
	void recordLevelLastOperation(LevelLastOperation operation);
	void clearLevelLastOperation();
	void refreshLevelLastOperationCard();
	void toggleLevelLastOperationCard();
	void replayLevelLastOperation(const LevelLastOperation& modified);
	QWidget* buildLevelFilterOptions();
	QWidget* buildLevelVisibilityTree();
	void refreshLevelVisibilityTree(bool force = false);
	void refreshLevelViewFilters();
	void applyLevelViewFilters();
	void setLevelViewFilter(const QString& filterId, bool shown);
	// View > Filters: a checkable command per kind, Invert Filters and Show
	// Every Kind, sharing the View tab's switched-off list
	// (level_view_filter_actions.cpp, core/level_view_filters.h).
	void registerLevelViewFilterCommands();
	void refreshLevelViewFilterCommands();
	void invertLevelViewFilters();
	void resetLevelViewFilters();
	void applyLevelViewFilterState(const QStringList& hiddenFilterIds);
	// The material kinds read the open package's Quake III shader scripts on a
	// worker whenever the map, package, staged edits or Reload change what they
	// would read; the Filters section says what they read.
	void refreshLevelViewFilterMaterials();
	void reloadLevelViewFilterMaterials();
	void refreshLevelViewFilterMaterialStatus();
	[[nodiscard]] const LevelViewFilterMaterials& currentLevelFilterMaterials() const;
	// Tags the project manifest or a chosen tag file define, and one filter
	// per entity class for the map session, each with a checkable Toggle
	// <name> Visible command (level_filter_tag_actions.cpp,
	// core/level_filter_tags.h).
	void refreshLevelFilterTags();
	void refreshLevelFilterTagBoxes();
	void refreshLevelDataFilterCommands();
	void refreshLevelSmartTagCommands();
	void applyLevelSmartTagFromUi(const QString& tagId, bool enabled);
	void chooseLevelFilterTagFile();
	void clearLevelFilterTagFile();
	void attachLevelFilterTagMenu(QMenu* menu);
	QWidget* buildLevelClassFilterPanel();
	void refreshLevelClassFilterPanel();
	void setLevelClassFiltersShown(const QStringList& classIds, bool shown);
	void syncLevelClassFilterSession();
	[[nodiscard]] const LevelFilterTagSet& currentLevelFilterTags() const;
	[[nodiscard]] LevelViewFilterHidden currentLevelViewFilterHidden() const;
	[[nodiscard]] QString levelViewFilterTitle(const QString& filterId) const;
	// View > Camera: Level Camera, Focus Camera on Selection, Reset Camera
	// Zoom and the held free-focus key. They move only the level camera
	// (level_camera_focus_actions.cpp, core/level_camera_focus.h).
	void registerLevelCameraFocusCommands();
	void refreshLevelCameraFocusCommands();
	[[nodiscard]] bool levelCameraFocusReady() const;
	bool levelCameraFocusBounds(LevelMapVec3* mins, LevelMapVec3* maxs, bool* remembered) const;
	void levelLevelMapCamera();
	void focusLevelCameraOnSelection();
	void resetLevelCameraZoom();
	bool handleLevelCameraFocusEvent(QObject* watched, QEvent* event);
	void beginLevelCameraFreeFocus(int key);
	void applyLevelCameraFreeFocus();
	void endLevelCameraFreeFocus();
	// Camera Floor Up and Down (core/level_camera_focus.h): the camera to the
	// next standing height above or below it. The views claim their keys, and
	// a plan view leaves them to another command that can act there, such as
	// a Doom map's Raise and Lower Floor.
	void stepLevelCameraFloor(bool up);
	bool handleLevelCameraFloorKey(QObject* watched, QEvent* event);
	// Increase and Decrease Camera Speed, the camera speed readout, and the
	// camera drive keys a 2D view passes on to the camera while no command
	// there uses the key (level_camera_drive_actions.cpp,
	// core/level_camera_keys.h).
	void registerLevelCameraDriveCommands();
	void refreshLevelCameraDriveCommands();
	void stepLevelCameraSpeed(int direction);
	bool handleLevelCameraDriveKey(QObject* watched, QEvent* event);
	// View > Camera Display: the camera's saved face mode (textured, flat or
	// hidden), Edges in Camera and the four-mode cycle. They change only the
	// picture (level_camera_render_actions.cpp, core/level_camera_render.h).
	void registerLevelCameraRenderCommands();
	void refreshLevelCameraRenderCommands();
	// View > Show Grid Coordinates and Show Block Grid: the Show menu's Grid
	// Coordinates and Block Grid items as bindable commands, with their check
	// marks and availability (level_grid_overlay_actions.cpp).
	void registerLevelGridOverlayCommands();
	void refreshLevelGridOverlayCommands();
	void toggleLevelGridOverlay(QAction* toggle);
	void applyLevelCameraRender();
	void setLevelCameraRender(const LevelCameraRenderState& state, const QString& message);
	void stepLevelCameraDrawMode(int steps);
	// Shade Faces in Camera, Fog in Camera and Grid on Camera Faces, the
	// latter following Show Grid and the grid size (same file).
	void applyLevelCameraShading();
	void setLevelCameraShading(const LevelCameraShadingState& state, const QString& message);
	[[nodiscard]] QWidget* buildLevelCameraFogRange();
	// Far Clip in Camera and its draw distance, NetRadiant Custom's cubic clip,
	// with Shorter and Longer Draw Distance (same file).
	void setLevelCameraFarClip(const LevelCameraFarClipState& state, const QString& message);
	void stepLevelCameraFarClip(int steps);
	[[nodiscard]] QWidget* buildLevelCameraFarClipRange();
	// Models, Sounds and Prefabs tabs (level_asset_browsers.cpp).
	void buildLevelModelBrowser(SidebarPage* page);
	void buildLevelSoundBrowser(SidebarPage* page);
	void buildLevelPrefabBrowser(SidebarPage* page);
	// Tools tab (level_tools_page.cpp).
	void buildLevelToolsPage(SidebarPage* page);
	void filterLevelToolsPage();
	void refreshLevelToolsPage();
	// Shapes tab (level_shapes_panel.cpp).
	void buildLevelShapesPage(SidebarPage* page);
	void chooseLevelShape(const QString& shape);
	void refreshLevelShapesPanel();
	void saveLevelShapeSettings();
	[[nodiscard]] int levelShapeViewAxis() const;
	[[nodiscard]] LevelShapeRequest levelShapeRequest(const LevelMapVec3& mins, const LevelMapVec3& maxs, int viewAxis) const;
	bool addLevelShapeFromUi(const LevelMapVec3& mins, const LevelMapVec3& maxs, int viewAxis, bool drawn);
	void addLevelShapeAtViewCentre();
	void replaceLevelSelectionWithShape();
	// NetRadiant Custom's Patch menu prefabs (app/level_patch_prefab_actions.cpp):
	// map.patchCylinder and the rest, each at Radiant's density, filling the
	// selection's bounds (or the work zone) along the view's axis, mapped
	// Natural and replacing the selected brushes and patches in one step.
	void registerLevelPatchPrefabCommands();
	void refreshLevelPatchPrefabCommands();
	void addLevelPatchPrefabFromUi(const QString& shape);
	// NetRadiant Custom's Exact Cylinder…, Exact Cone… and Exact Sphere…:
	// map.patchExactCylinder and the rest ask for the columns, rows and Square
	// in a Patch Density dialog, then build as the prefabs do, ring at angle 0.
	void addLevelExactPatchFromUi(const QString& shape);
	// Puts a prepared patch shape in place of the selection, as one undo step,
	// and reports it in the status bar.
	void placeLevelPatchShapeFromUi(const LevelShapeRequest& request);
	// The box a new patch fills: the selection's bounds (Radiant's
	// PatchCreator_getBounds), or else a box at the view's centre spanning the
	// work zone along the view's depth.
	void levelPatchCreationBox(LevelMapVec3* mins, LevelMapVec3* maxs) const;
	// The material image's size for a new patch's mapping: from the camera's
	// loaded materials, the texture browser or the open package; empty when
	// none has it.
	[[nodiscard]] QSize levelPatchImageSize(const QString& material) const;
	// NetRadiant Custom's Make Prism…, Make Cone…, Make Sphere… and Make 3- to
	// 9-Sided Prism (app/level_prism_actions.cpp): each selected brush rebuilt
	// in place along the view's depth axis; `sides` 0 asks for the count.
	void registerLevelPrismCommands();
	void refreshLevelPrismCommands();
	void makeLevelPrismFromUi(const QString& shape, int sides, QWidget* source = nullptr);
	// The Levels views claim the Make N-Sided Prism keys (NRC's Ctrl+3 to
	// Ctrl+9) ahead of the window-wide mode keys while a brush is selected.
	bool handleLevelPrismKey(QObject* watched, QEvent* event);
	// TrenchBroom's Create Brush and Print Vertices as Create Brush from
	// Points… and Copy Vertex Coordinates (app/level_brush_points_actions.cpp).
	void registerLevelBrushPointsCommands();
	void refreshLevelBrushPointsCommands();
	void createLevelBrushFromPointsFromUi();
	void copyLevelVertexCoordinatesFromUi();
	// The picked faces, edges and vertices' corners, or else the selected
	// visible brushes', as levelVertexListingText() writes them.
	[[nodiscard]] QString levelSelectionCornerText(int* listings = nullptr, int* points = nullptr, QString* error = nullptr) const;
	// TrenchBroom's Brush Tool as Assemble Brush Tool and Create Assembled
	// Brush (app/level_brush_assemble_actions.cpp): points the plan views and
	// the camera share, a hull checked on a worker, and one undo step.
	void registerLevelBrushAssembleCommands();
	void refreshLevelBrushAssembleCommands();
	void connectLevelBrushAssemble();
	void setLevelBrushAssembleTool(bool enabled);
	[[nodiscard]] bool levelBrushAssembleActive() const;
	void addLevelSectorShapeAtViewCentre();
	// The Shapes tab's sector shape filling a box, drawn or typed.
	void addLevelSectorShape(double minX, double minY, double maxX, double maxY);
	// Align and regions (level_editing_actions.cpp, level_sidebar_panels.cpp).
	void alignLevelMapSelectionFromUi(bool horizontal, int edge);
	void shearLevelMapSelectionFromUi();
	void replaceLevelMapKeyValuesFromUi();
	// Doom Builder's visual mode: the floor or ceiling under the camera's
	// crosshair rises or falls, or its sector's light changes.
	void shiftLevelCameraSurfaceFromUi(int delta, bool light);
	// Nudges the texture of the Doom wall under the crosshair.
	void nudgeLevelCameraTextureFromUi(int dx, int dy);
	// Doom Builder's auto-align, from the wall at the crosshair or the
	// selected linedefs (core/level_doom_align.h).
	void alignLevelWallTexturesFromUi(bool crosshair);
	// TrenchBroom's shear tool in every 2D view (MapViewport::setShearMode).
	void setLevelShearMode(bool enabled);
	// Doom Builder's Make Sectors mode in the Top view.
	void setLevelMakeSectorMode(bool enabled);
	void makeLevelSectorFromViewport(const QPointF& point);
	void shearLevelMapSelectionFromViewport(int axis, int along, double factor, double anchor);
	// The Doom wall under the camera's crosshair; false with a status message.
	bool levelCameraWallAtCrosshair(LevelMaterialTarget* target);
	// Doom Builder's texture dragging in the camera: with the mode on, a left
	// drag on a Doom wall slides its texture with the pointer, the camera
	// following live, as one undo step when let go; Escape puts it back.
	void setLevelTextureDragMode(bool enabled);
	bool handleLevelTextureDragEvent(QEvent* event);
	struct LevelTextureDrag {
		int sidedef = -1;
		int offsetX = 0;
		int offsetY = 0;
		std::array<double, 3> origin {};
		std::array<double, 3> normal {};
		std::array<double, 3> along {};
		int movedX = 0;
		int movedY = 0;
		int steps = 0;
	};
	bool m_levelTextureDragMode = false;
	std::optional<LevelTextureDrag> m_levelTextureDrag;
	// Linked groups (core/level_linked_groups.h): the scene group the
	// selection holds, the commands acting on linked groups, and what the last
	// edit's updates could not do.
	QString levelSelectionSceneGroup() const;
	void createLinkedLevelDuplicateFromUi();
	void selectLinkedLevelGroupsFromUi();
	void updateLinkedLevelGroupsFromUi();
	void separateLinkedLevelGroupsFromUi();
	void showLevelLinkedGroupNotices();
	void curveLevelMapLinedefsFromUi();
	QWidget* buildLevelRegionPanel();
	void refreshLevelRegionPanel();
	void setLevelRegion(const LevelMapVec3& mins, const LevelMapVec3& maxs);
	void setLevelRegionFromSelection();
	void setLevelRegionFromView();
	void clearLevelRegion();
	void saveLevelRegionAs();
	void compileLevelRegion();
	// Plans and, when runnable, runs the chosen compiler profile on a map
	// already on disk: the open map, or a region written from it.
	void runLevelMapCompile(const LevelMapDocument& document);
	[[nodiscard]] bool levelRegionActive() const;
	// Vertex editing in the 2D views, the patch matrix commands and Thicken,
	// more region tools, navigation and prefab replacement
	// (level_geometry_actions.cpp).
	void registerLevelGeometryCommands();
	void refreshLevelGeometryCommands();
	QString levelSelectedClosedGroup() const;
	void changeLevelGroupContext(const QString& id, bool closeAll = false);
	[[nodiscard]] static QStringList levelPatchMatrixCommandIds();
	// `mode` is a MapViewport::ComponentMode cast to an int; 0 leaves it.
	void setLevelComponentMode(int mode, bool convertSelection = true);
	void selectLevelComponentTopology(int operation, int target = 0, bool touching = false);
	void removeLevelComponentsFromUi();
	void shareLevelComponentPicks(MapViewport* from);
	void snapLevelMapVerticesFromUi();
	// Radiant's Snap To Grid: rounds every point of the selection, or only the
	// picked components (level_grid_round_actions.cpp).
	void roundLevelMapSelectionToGridFromUi();
	// The component UV lock settings for a component edit, and the status note
	// for faces whose UVs were fitted rather than kept exactly.
	void applyLevelComponentUvSettings(LevelComponentTransformRequest* request) const;
	QString levelComponentUvFitNote(int fittedFaces) const;
	void hollowLevelMapTouchingFromUi();
	// NRC's Make Room, with the caulk and open-face options that Make Room
	// Options… saves (level_geometry_actions.cpp, core/level_hollow.h).
	void makeLevelRoomFromUi();
	void editLevelRoomOptionsFromUi();
	// NetRadiant Custom's CSG Tool as the Tools tab's CSG Tool section: the
	// saved thickness, face policy, caulk and keep-inner options, and Shrink,
	// Expand and the four hollows as commands that read them
	// (app/level_csg_tool_actions.cpp, core/level_hollow.h).
	void registerLevelCsgToolCommands();
	void refreshLevelCsgToolCommands();
	[[nodiscard]] QWidget* buildLevelCsgToolPanel();
	void syncLevelCsgToolPanel();
	void showLevelCsgToolFromUi();
	void runLevelCsgToolCommandFromUi(const QString& commandId);
	void selectLevelWholeEntitiesFromUi();
	void applyLevelPatchMatrixFromUi(LevelPatchMatrixOperation operation);
	void thickenLevelPatchesFromUi();
	// TrenchBroom's Convert Selection to Patches and NetRadiant Custom's
	// Deform… (app/level_patch_convert_deform_actions.cpp).
	void convertLevelSelectionToPatchesFromUi();
	void deformLevelPatchesFromUi();
	void splitLevelPatchesFromUi(bool splitRows);
	void mergeLevelPatchesFromUi();
	[[nodiscard]] bool levelSelectionConvertibleToPatches() const;
	// Convex brush edge/corner bevel (app/level_brush_bevel_actions.cpp).
	[[nodiscard]] bool levelSelectionBevelable() const;
	void bevelLevelBrushesFromUi();
	void setLevelRegionDrawMode(bool enabled);
	void setLevelRegionFromDrawnBox(MapViewport* view, const QRectF& box);
	void setLevelRegionFromBrushes();
	void editLevelRegionBounds();
	void selectLevelRegionObjects();
	// The region each map file had when it was last set, kept in settings.
	void rememberLevelRegion();
	bool rememberedLevelRegion(LevelMapVec3* mins, LevelMapVec3* maxs) const;
	void zoomLevelViewsToFit();
	void centreLevelViewsOnSelection();
	void goToLevelCoordinatesFromUi();
	void findLevelObjectByNumberFromUi();
	void replaceLevelSelectionWithPrefabFromUi();
	bool replaceLevelSelectionWithPrefab(const QString& path);
	// A prefab dragged from the Prefabs tab: inserted with its anchor where it
	// was dropped, unturned, as one undo step that selects it.
	void placeLevelPrefabFromPalette(const QString& payload, const QPointF& viewPoint);
	QString m_lastLevelPrefabPath;
	void refreshLevelAssetBrowsers();
	void refreshLevelModelBrowser();
	void refreshLevelSoundBrowser();
	void refreshLevelPrefabBrowser();
	void showLevelModelPreview();
	void showLevelSoundPreview();
	// Offers Place and Give to Selection on the Models and Sounds tabs for the
	// chosen asset, the open map and the selection.
	void refreshLevelAssetButtons();
	void toggleLevelSoundPlayback();
	void stopLevelSoundPlayback();
	// Places a model or sound from its browser ("model:path", "sound:path") at
	// a point of the active view, or in its middle when the point is negative.
	bool placeLevelAsset(const QString& payload, const QPointF& viewPoint);
	// Gives the selected entities the model or sound as their key.
	bool assignLevelAsset(const QString& payload);
	[[nodiscard]] QString levelModelEntityClass() const;
	[[nodiscard]] QString levelSoundEntityClass() const;
	// What placing a model or a sound makes in the open map, for the tabs'
	// Place sections.
	[[nodiscard]] QString levelModelPlaceHint() const;
	[[nodiscard]] QString levelSoundPlaceHint() const;
	void refreshLevelViewWorkspaceActions();
	void refreshLevelBookmarkContext();
	void copyLevelBookmarksAfterSave();
	void populateLevelBookmarkMenu(QMenu* menu);
	void showLevelBookmarks();
	void captureLevelBookmarkFromUi();
	void stepLevelBookmark(int direction);
	void applyPendingLevelBookmarkCamera();
	void cycleLevelMapView();
	void stepLevelMapProjection();
	void showLevelMapProjection(int index);
	void setLevelMapGridUnits(double units);
	// The working grid the views use: the grid list's choice, never finer than
	// the open map can store (level_grid_actions.cpp).
	[[nodiscard]] double levelMapGridUnits() const;
	// Greys out the grids finer than the open map can store and moves a finer
	// choice to 1 unit.
	void refreshLevelMapGridChoices();
	void frameLevelMapSelection();
	void isolateLevelMapSelection();
	// The depth axis is the drawing view's; -1 means the active 2D view's.
	void drawLevelMapBrushFromViewport(const LevelMapVec3& mins, const LevelMapVec3& maxs, int depthAxis = -1);
	void levelBrushPrimitiveAdded(const LevelBrushPrimitiveRequest& request);
	[[nodiscard]] QString levelBrushMaterial() const;
	void pickLevelMap3D(int triangle, int pick);
	void showLevelMap3DContextMenu(const QPoint& position);
	void refreshLevelCameraMarker();
	void aimLevelCameraAt(const QPointF& planePoint, bool place);
	void showLevelControlsReference();
	void showLevelGesturePreferences();
	void refreshLevelMapViewport();
	QWidget* buildLevelMaterialTools();
	void refreshLevelMaterialTools(const QVector<LevelMapTextureUse>* textureUses = nullptr);
	void beginLevelMaterialStroke();
	void touchLevelMaterialSurface(int triangle);
	void finishLevelMaterialStroke(bool commit);
	void beginLevelSurfaceStroke();
	void touchLevelSurfaceStroke(int triangle, CameraMaterialGesture action);
	void finishLevelSurfaceStroke(bool commit);
	void cancelLevelSurfaceStroke();
	void startLevelSurfaceStrokeStep();
	void completeLevelSurfaceStroke(LevelSurfaceResult result);
	void setLevelMaterialTool(int tool);
	void showLevelMaterialPaintMessage(const QString& message);
	void rebuildLevelMaterialTargets(const QVector<LevelMaterialTarget>& targets);
	void rememberLevelMaterial(const QString& material);
	void reloadEntityDefinitions();
	void chooseEntityDefinitionPath();
	void refreshEntityInspector(const QStringList* textureNames = nullptr);
	// The inspector for several selected entities: every key any of them
	// sets, a value that differs across them marked as such; an edit sets it
	// on all of them. Called by refreshEntityInspector() on a cleared grid.
	void refreshMultiEntityInspector(const QVector<int>& entityIds, const QString& previousKey, int previousColumn);
	void refreshEntityProtectionControls(const QString& previousKey, int previousColumn);
	void refreshLevelProtectedPropertyCommands();
	void applyEntityProtectionCheck(QTreeWidgetItem* item);
	void addProtectedEntityPropertyFromUi();
	void clearProtectedEntityPropertiesFromUi();
	// The Quake-family entities selected in Levels, the primary last.
	[[nodiscard]] QVector<int> selectedLevelMapEntityIds() const;
	// What the inspector is, for screen readers, while one object is shown.
	[[nodiscard]] QString entityInspectorDescription() const;
	// Applies an inline edit from the entity property grid: a key's value or
	// a spawnflag check box.
	void applyEntityInspectorEdit(QTreeWidgetItem* item, int column);
	QString selectedLevelMapObjectSelector() const;
	// True when the selection is something the entity inspector edits: an
	// entity, or a Doom thing through the entity it is mirrored into.
	[[nodiscard]] bool levelMapSelectionHasKeys() const;
	void selectLevelMapObjectFromViewport(int selectionKind, int objectId);
	void syncLevelMapSelectionFromViewport(const QVector<LevelMapSelectionRef>& selection);
	void moveLevelMapSelectionFromViewport(double dx, double dy, double dz);
	void duplicateMoveLevelMapSelectionFromViewport(double dx, double dy, double dz);
	// Dims and marks an objects-list row whose object the viewport hides, or
	// clears the mark once it is shown again.
	void refreshLevelMapObjectHiddenMarks();
	// Where a new object goes along the axis the view hides: level with the
	// primary entity or thing, else the middle of the map.
	[[nodiscard]] double levelMapHiddenAxisValue() const;
	// Copies the text selected in a focused read-only text view, which does not
	// claim Ctrl+C for itself. False when there is none.
	bool copyFocusedTextSelection();
	// Right-click menu for the map, from the viewport or the objects list:
	// framing, adding and deleting, the inspector's edits, the selection's
	// selector, and the leak trail. Opens at `globalPosition`; from the
	// viewport a new entity goes where the menu was opened.
	void showLevelMapContextMenu(const QPoint& globalPosition, bool fromViewport);
	void editSelectedLevelMapProperty();
	void filterEntityInspector();
	void refreshEntityInspectorHeader();
	void refreshEntityInspectorAddBar();
	void refreshEntityInspectorKeyHelp();
	void commitEntityInspectorInlineAdd();
	void changeSelectedEntityClassFromUi();
	void setSelectedEntityKeyFromUi(const QString& key, const QString& value);
	void applyLevelMapPaletteFilter();
	void showLevelMapPaletteMenu(const QPoint& position);
	void selectAllOfPaletteClassInMap(const QString& payload);
	void refreshLevelObjectKindChips();
	void removeSelectedWorldspawnKey();
	// Values a key of an entity of `className` is likely to take, for the
	// inspector's completer: another entity's targetname for a target-style
	// key, a name something targets but no entity carries for targetname, or
	// the choices the class's definition lists. Empty when there is no hint.
	[[nodiscard]] QStringList entityValueSuggestions(const QString& className, const QString& key) const;
	void moveSelectedLevelMapObject();
	// Asks for a class and adds a point entity at `viewPoint` in the viewport,
	// or at the centre of the view when it is null.
	void addLevelMapEntityFromUi(const QPointF& viewPoint = QPointF(-1.0, -1.0));
	// The Doom and Hexen counterpart: asks for a DoomEd type number.
	void addLevelMapThingFromUi(const QPointF& viewPoint = QPointF(-1.0, -1.0));
	QWidget* buildLevelCameraPlacementTools();
	void connectLevelCameraPlacement();
	void refreshLevelCameraPlacementTools();
	void placeLevelMapPaletteAtCamera();
	void placeFromLevelMapPaletteAtCameraPoint(const QString& payload, const QPointF& viewPoint);
	// Asks for a size and a texture and adds a box brush centred on
	// `viewPoint`, or on the centre of the view.
	void addLevelMapBrushFromUi(const QPointF& viewPoint = QPointF(-1.0, -1.0));
	void showLevelPrefab(bool capture, bool stage = false, const QString& path = {}, bool packageEntry = false);
	void editLevelMapPatchFromUi(bool creating);
	void stitchLevelMapPatchesFromUi();
	void capLevelMapPatchFromUi();
	void editLevelMapBrushComponentsFromUi();
	void deleteLevelMapSelectionFromUi();
	[[nodiscard]] bool canDeleteLevelMapSelection(bool componentsOnly = false) const;
	void refreshLevelDeletionCommands();
	void runLevelDeletionFromUi(bool componentsOnly);
	bool m_levelDeletionBusy = false;
	// Selects every entity of the primary entity's class, or every thing of
	// the primary thing's type.
	void selectSimilarLevelMapObjects();
	// What "similar" means for the current primary selection, for menu text;
	// empty when nothing selected has a class or type.
	[[nodiscard]] QString similarLevelMapObjectsLabel() const;
	// Selects every object using `texture`; with none given, asks which of the
	// map's textures.
	void selectLevelMapObjectsByTexture(const QString& texture = QString());
	// The texture the primary selection shows: a brush's first face, a
	// patch's shader, or a sector's floor. Empty otherwise.
	[[nodiscard]] QString selectedLevelMapTexture() const;
	// Right-click menu on a build problem: show it, copy it, copy them all.
	void showBuildProblemMenu(const QPoint& globalPosition, QListWidgetItem* item);
	// Copies the selection one grid step right and down in the view.
	void duplicateLevelMapSelectionFromUi(LevelDuplicateMode mode = LevelDuplicateMode::Ordinary);
	void placeLevelMapObjectsFromUi(bool paste);
	bool canDuplicateLevelMapSelection(LevelDuplicateMode mode = LevelDuplicateMode::Ordinary) const;
	std::function<bool(const LevelMapDocument&, QString*)> levelPlacementCommitter(bool readOnly = false);
	bool runLevelPlacementFromUi(const LevelPlacementRequest& request, QString* error);
	bool levelComponentsActive() const;
	QString levelComponentSelectionToken() const;
	bool applyLevelComponentTransform(const LevelComponentTransformRequest& request, QString* error = nullptr, LevelMapComponentReport* report = nullptr);
	void transformLevelComponentsFromUi(int operation = 0);
	void setLevelComponentTool(int tool);
	void refreshLevelComponentGizmos();
	void editLevelComponentGizmoOptions();
	// Snaps each selected object to the viewport's grid.
	void snapLevelMapSelectionFromUi();
	// Turns the selection a quarter turn as the view shows it: about z in the
	// top view, and about the axis each side view looks along.
	void rotateLevelMapSelectionFromUi(bool counterclockwise);
	// World-axis Flip X/Y/Z and Rotate X/Y/Z (app/level_axis_transform_actions.cpp).
	void registerLevelAxisTransformCommands();
	void refreshLevelAxisTransformCommands();
	void applyLevelAxisTransformFromUi(const QString& commandId);
	// A quick turn's pivot: invalid for the exact centre (or a custom component
	// pivot); the grid-rounded centre when the profile and Snap ask for it.
	[[nodiscard]] LevelMapVec3 levelQuickTurnPivotFromUi() const;
	// A flip's pivot: invalid for the exact centre (or a custom component
	// pivot); the half-grid-rounded centre when the profile and Snap ask for it.
	[[nodiscard]] LevelMapVec3 levelFlipPivotFromUi() const;
	bool turnLevelMapSelectionQuarter(int axis, int quarterTurns, QString* error);
	// View-relative Roll, Yaw (Rotate 90° Left/Right) and Pitch, and Flip
	// Horizontal and Vertical (core/level_quick_transform.h), from `source` or
	// the last focused view; a turn rotates the sweep destination while the
	// Sweep tool is on.
	void applyLevelViewTransformFromUi(const QString& commandId, QWidget* source = nullptr);
	// Directional and depth nudges (app/level_nudge_actions.cpp, core/
	// level_nudge.h): one grid step (eight with Shift where that chord is
	// free) for the sweep destination, the component pivot, the picked
	// components or the selection, from `source` or the last focused view.
	void registerLevelNudgeCommands();
	void refreshLevelNudgeCommands();
	void nudgeLevelSelectionFromUi(const QString& commandId, int steps = 1, QWidget* source = nullptr);
	// The Levels views claim their nudge keys ahead of window-wide commands.
	bool handleLevelNudgeKey(QObject* watched, QEvent* event);
	[[nodiscard]] QString levelNudgeCommandForKey(QKeyCombination combination, int* steps) const;
	// Camera texture moves and flips: registered with the surface commands;
	// enabled with a surface target; in the camera their keys come ahead of
	// the nudge and flip keys while faces are picked outside component mode.
	void registerLevelCameraTextureCommands();
	void refreshLevelCameraTextureCommands(bool surfaceTargetEditable);
	[[nodiscard]] bool levelCameraTextureFacesPicked() const;
	[[nodiscard]] QString levelCameraTextureCommandForKey(QKeyCombination combination, bool facesPickedOnly) const;
	// The faces and patches a surface burst adjusts (see queueLevelSurfaceEdit).
	void levelSurfaceQueueTargets(bool cameraTargets, QVector<LevelSurfaceFace>* faces, QVector<int>* patches) const;
	// The world axis a nudge or Duplicate and Move along `direction` takes from
	// `source` or the last focused view: the plan view's, or the camera's where
	// the profile nudges camera-relative. Activates the plan view it uses;
	// `camera` reports a camera-relative axis. Invalid for a degenerate view.
	[[nodiscard]] LevelMapVec3 levelNudgeAxisFromUi(LevelNudgeDirection direction, QWidget* source, MapViewport** plan = nullptr, bool* camera = nullptr);
	// Duplicate and Move (TrenchBroom's Ctrl+arrows), Move to Camera and
	// NetRadiant Custom's Repeat Transforms (app/level_duplicate_move_actions.cpp).
	void registerLevelDuplicateMoveCommands();
	void refreshLevelDuplicateMoveCommands();
	void duplicateMoveLevelSelectionFromUi(const QString& commandId, QWidget* source = nullptr);
	void moveLevelSelectionToCameraFromUi();
	void repeatLevelMapTransformsFromUi();
	// Where Paste to Camera and Move to Camera centre things: the perspective
	// camera's eye, or the orbit view's visible focus centre.
	bool levelCameraAnchor(LevelMapVec3* point, QString* error) const;
	// Point-entity sizes from the loaded definitions, for placement bounds.
	void fillLevelPlacementEntityBounds(LevelPastePlacement* placement) const;
	void rotateLevelMapSelectionPreciselyFromUi();
	// NRC's Arbitrary Rotation and Arbitrary Scale windows stay open after
	// Apply; refreshing hands them the edited map (app/level_rotation_actions.cpp).
	void scaleLevelMapSelectionFromUi();
	void registerLevelArbitraryTransformCommands();
	void refreshLevelArbitraryTransformDialogs();
	void registerLevelMapTransferCommands();
	void refreshLevelMapTransferCommands();
	void editLevelUdmfPropertiesFromUi();
	void editLevelMapSurfacesFromUi();
	LevelSurfaceFace inspectedLevelMapSurface() const;
	// Component mode is authoritative, including an empty result. In object
	// mode use camera face picks, with the Inspector as an explicit-face fallback.
	[[nodiscard]] QVector<LevelSurfaceFace> levelPickedSurfaceFaces() const;
	[[nodiscard]] QVector<LevelSurfaceFace> levelSurfaceFaceTargets() const;
	[[nodiscard]] QVector<LevelMaterialTarget> levelSurfaceSelectionTargets() const;
	[[nodiscard]] bool levelSurfaceGeometryBusy() const;
	QVector<LevelSurfaceFace> m_levelPickedFaces;
	// Material-query picks do not select their brush parents or component handles.
	QVector<LevelSurfaceFace> m_levelTexturedFaces;
	QHash<int, QByteArray> m_levelTexturedGeometry;
	QSet<int> m_levelTexturedPatches;
	quint64 m_levelTexturedLoadSerial = 0;
	quint64 m_levelTexturedRevision = 0;
	// Pick states on either side of each picked-face transform, newest last.
	QVector<QPair<QVector<LevelSurfaceFace>, QHash<int, QByteArray>>> m_levelTexturedHistory;
	// The selection the last face pick left; picks hold only while it stands.
	QVector<LevelMapSelectionRef> m_levelPickedSelection;
	QWidget* buildLevelSurfaceTools();
	void registerLevelSurfaceCommands();
	void refreshLevelSurfaceTools();
	// The Surfaces tab's Flags section (level_face_flags_actions.cpp): the
	// picked faces, or the Surfaces target's brush faces, and their flags.
	void registerLevelFaceFlagCommands();
	void refreshLevelFaceFlags();
	bool applyLevelFaceFlags(const LevelFaceFlagsEdit& edit, QString* error = nullptr);
	// The Surfaces tab's Face section (level_face_inspector_actions.cpp):
	// TrenchBroom's Face inspector, with its view's handles and value fields.
	void registerLevelFaceInspectorCommands();
	void refreshLevelFaceInspector();
	bool applyLevelFaceAttributesFromUi(const LevelFaceAttributesEdit& edit, bool fromView, QString* error = nullptr);
	void showLevelFaceInspector();
	// The UV Editor (level_uv_editor_actions.cpp): one picked face, or one
	// selected patch, in texture space.
	void registerLevelUvEditorCommands();
	void refreshLevelUvEditorCommand();
	[[nodiscard]] bool levelUvEditorTarget(LevelMaterialTarget* target = nullptr, QString* reason = nullptr) const;
	void openLevelUvEditorFromUi();
	bool applyLevelUvEdit(const LevelSurfaceEditPlan& plan, QString* error = nullptr);
	// The camera's UV tool (level_camera_uv_tool_actions.cpp): NetRadiant
	// Custom's G on the UV Editor's target, its texture's repeat lines, pivot
	// and handles drawn and dragged in the camera, each drag one undo step
	// through core/level_uv_tool.h.
	void registerLevelCameraUvToolCommands();
	void setLevelCameraUvTool(bool enabled);
	[[nodiscard]] bool levelCameraUvToolActive() const;
	void refreshLevelCameraUvTool();
	bool handleLevelCameraUvToolEvent(QEvent* event);
	void paintLevelCameraUvTool(QPainter& painter) const;
	[[nodiscard]] QString levelCameraControlsHelp() const;
	bool pickLevelCameraUvToolSurface(int triangle);
	void previewLevelCameraUvToolDrag();
	void commitLevelCameraUvToolDrag();
	std::shared_ptr<LevelCameraUvTool> m_levelUvTool;
	bool m_levelUvToolOn = false;
	QVector<int> m_levelUvToolTriangles;
	quint64 m_levelUvToolRevision = 0;
	quint64 m_levelUvToolLoad = 0;
	void startLevelSurfaceBatch();
	std::function<bool()> levelSurfaceContextGuard() const;
	bool startLevelSurfacePaste(const QVector<LevelMaterialTarget>& targets, const LevelSurfacePasteOptions& options,
		const QString& faceText, QString* error);
	void showLevelTextureResetDialog();
	// Mirrors the selection along the view's horizontal or vertical axis.
	void flipLevelMapSelectionFromUi(bool horizontal);
	// Asks for the selection's new size along each axis, kept against its
	// lower corner, its centre, or its upper corner.
	void resizeLevelMapSelectionFromUi();
	// A drag on one of the viewport's resize handles.
	void resizeLevelMapSelectionFromViewport(const LevelMapVec3& mins, const LevelMapVec3& maxs);
	// True when the selection has a size to change; on a Doom map only
	// things resize.
	[[nodiscard]] bool levelMapSelectionResizable() const;
	// Fits the selection to `mins`-`maxs` as one undo step and reports it.
	bool applyLevelMapResize(const LevelMapVec3& mins, const LevelMapVec3& maxs);
	// Select All, or with `invert` the objects Select All would pick less the
	// ones selected now: every entity but worldspawn, brush, and patch, or
	// every Doom thing, leaving hidden objects out.
	void selectAllLevelMapObjects(bool invert = false);
	bool setLevelMapUserSelection(const QVector<LevelMapSelectionRef>& selection, QString* error = nullptr, bool reveal = false);
	void selectNoLevelMapObjects();
	// Puts a texture on every face of the selected brushes and on the selected
	// patches; with none given, asks for one, offering the texture current on
	// the Textures surface first.
	void applyLevelMapTextureFromUi(const QString& texture = QString());
	// " 2 brushes left as they were; the first because: …" after a brush
	// operation that left some of the selection alone, or nothing.
	[[nodiscard]] QString levelMapSkippedNote(const QStringList& skipped) const;
	// Splits or flips the selected Doom linedefs.
	void editLevelMapLinedefsFromUi(bool split);
	// True when the selection holds linedefs of a Doom map that can be written.
	[[nodiscard]] bool levelMapSelectionHasLinedefs() const;
	// True when a Doom or Hexen map is open that can be written back.
	[[nodiscard]] bool levelMapDoomEditable() const;
	// Draw Sector on or off in the viewport, and the sector a closed shape asks
	// for; Add Sector… takes the corners typed, for the keyboard.
	void setLevelMapDrawMode(bool enabled);
	bool applyLevelMapSectorDrawing(const QVector<LevelMapVec3>& corners);
	void drawLevelMapSectorFromViewport(const QVector<QPointF>& corners);
	void addLevelMapSectorFromUi();
	// Joins the selected Doom vertices into the last one picked.
	void mergeLevelMapVerticesFromUi();
	// Connect Entities: the selection's entities target the primary.
	LevelEntityConnectionRequest levelEntityConnectionRequest(bool kill = false) const;
	void connectLevelMapEntitiesFromUi(bool kill = false);
	// idTech4 map scripts (level_idtech4_actions.cpp): the report for the open
	// map, cached until the map, its script, or mounted packages change, and
	// the Levels script workbench / graphical node chart.
	const LevelMapScriptReport* levelMapScriptReportNow();
	int levelMapScriptProblemCount();
	void appendLevelMapScriptHealth();
	bool openLevelMapScriptSelector(const QString& selector);
	bool openLevelMapScriptLocation(const QString& path, const QString& archivePath, const QString& virtualPath, int line, int column = 1);
	void openLevelMapScript();
	void openLevelMapScriptCall(int entityId, const QString& key);
	void createLevelMapScriptFunction(int entityId, const QString& key);
	void createLevelMapScriptFunctionNamed(const QString& functionName);
	void promptCreateLevelMapScriptFunction();
	void assignLevelMapScriptCallToSelection(const QString& qualifiedName);
	void selectLevelMapEntitiesFromScript(const QVector<int>& entityIds, bool frame);
	void exportLevelScriptGraphSvgFromUi();
	void refreshLevelScriptWorkbench();
	void toggleLevelScriptWorkbench(bool visible);
	void showLevelScriptWorkbenchForEntity(int entityId);
	void showLevelScriptWorkbenchForFunction(const QString& qualifiedName);
	// The selected idTech4 lights' volumes and splines through the camera.
	void refreshLevelCameraGuides();
	// The selected idTech4 light, or -1; and the Light editor for it.
	int selectedLevelIdTech4Light() const;
	void editLevelMapLightFromUi();
	// Make Door: asks for the door, track, and ceiling textures, keeping the
	// last answers for the next door.
	void makeLevelMapDoorsFromUi();
	// Raise, lower, and grade the selected Doom sectors; a raise or lower steps
	// by 8 (16 for light), or by 1 while Shift is held.
	void shiftLevelMapSectorsFromUi(LevelMapSectorField field, int direction);
	void gradientLevelMapSectorsFromUi(LevelMapSectorField field);
	// Selects what the selection's entities target, or what targets them.
	void selectLinkedLevelMapEntities(bool targets);
	// Places an entity class or a Doom thing type at a point in the view, or
	// in its middle for a negative point, snapped to the grid; the palette,
	// its drops, and the Add…Here dialogs all end here.
	void placeLevelMapEntity(const QString& className, const QPointF& viewPoint);
	void placeLevelMapThing(int type, const QPointF& viewPoint);
	// A palette entry, "entity:<class>" or "thing:<type>", placed at a point.
	void placeFromLevelMapPalette(const QString& payload, const QPointF& viewPoint);
	// Lists what the open map can place: its definitions' point classes, or
	// Doom thing types by category.
	void refreshLevelMapPalette();
	// Joins the selected Doom sectors into the last one picked; `merge` takes
	// the lines between them away too.
	void joinLevelMapSectorsFromUi(bool merge);
	// How many sectors the selection holds, on a Doom map that can be edited.
	[[nodiscard]] int levelMapSelectedSectorCount() const;
	// Fills the inspector with the fields of a selected Doom sector, linedef
	// (its flags and both sides), or vertex, editable in place. False when
	// the primary selection is none of those.
	bool refreshDoomInspector();
	// The same for a selected brush: each face, named by the way it faces, with
	// its texture, shift, rotation, and scale editable in place.
	bool refreshBrushInspector(const QStringList* textureNames = nullptr);
	// A Doom row edited in the inspector: `field` names the record and field,
	// as refreshDoomInspector() tagged the row.
	void applyDoomInspectorEdit(QTreeWidgetItem* item, int column, const QString& field);
	// Carves the selected brushes out of every brush they overlap.
	void carveLevelMapSelectionFromUi();
	void mergeLevelMapBrushesFromUi();
	void wrapLevelMapFromUi(bool withPoints = false);
	void sweepLevelFacesFromUi(bool inViews = false);
	void toggleLevelSweepTool();
	void stepLevelSweepToolScale(int direction);
	void commitLevelSweepTool();
	[[nodiscard]] bool levelSweepToolActive() const;
	[[nodiscard]] bool levelSweepToolReady() const;
	QString levelSweepReadout(const QString& fallback = {}) const;
	// Asks for a wall thickness, a grid step to begin with, and hollows the
	// selected brushes.
	void hollowLevelMapSelectionFromUi();
	// Clip tool on or off in the viewport, and the cut it asks for.
	void setLevelMapClipMode(bool enabled);
	void clipLevelMapSelectionFromViewport(const LevelMapVec3& a, const LevelMapVec3& b, const LevelMapVec3& c, int keep);
	// Clip Selection…: a plane square to an axis, at a position, and what
	// stays, for the keyboard.
	void clipLevelMapSelectionFromUi();
	// True when the selection holds brushes or a brush entity to clip.
	[[nodiscard]] bool levelMapSelectionClippable() const;
	bool applyLevelMapClip(const LevelMapVec3& a, const LevelMapVec3& b, const LevelMapVec3& c, LevelMapClipKeep keep);
	// The Levels view's grid, snap, projection, and Show toggles, kept from one
	// session to the next the way Radiant and TrenchBroom keep them.
	void restoreLevelMapViewState();
	void saveLevelMapViewState();
	// The Levels 3D preview: shown in place of the 2D view, rebuilt from the
	// document after each edit while it is showing.
	void setLevelMap3D(bool enabled);
	void connectLevelCameraResize();
	void refreshLevelCameraResize();
	void connectLevelCameraComponents();
	bool snapLevelVertex(const LevelMapSelectionRef& target, int vertex, QString* error = nullptr);
	void snapLevelVertexFromUi();
	void setLevelComponentSplit(bool enabled);
	void setLevelVertexInsertion(bool enabled);
	bool m_levelVertexInsertion = false;
	void setLevelComponentExtrusion(int mode);
	void extrudeLevelFacesPreciselyFromUi();
	int m_levelComponentExtrusion = 0;
	int m_levelComponentTool = 0;
	LevelMapVec3 m_levelComponentPivot;
	quint64 m_levelComponentPivotLoad = 0;
	// The object manipulators (level_object_gizmo_actions.cpp): the tool, a
	// LevelObjectTool as an int, and the pivot the tools share, invalid while
	// it follows the selection's centre. A new map forgets a placed pivot.
	int m_levelObjectTool = 0;
	LevelMapVec3 m_levelObjectPivot;
	quint64 m_levelObjectPivotLoad = 0;
	void registerLevelObjectGizmoCommands();
	void refreshLevelObjectGizmoCommands();
	void setLevelObjectTool(int tool);
	[[nodiscard]] bool levelObjectToolActive() const;
	void refreshLevelObjectGizmos();
	void connectLevelObjectGizmo(LevelComponentGizmo* gizmo, MapViewport* plan);
	void translateLevelObjectsFromGizmo(LevelComponentGizmo* gizmo, MapViewport* plan);
	void rotateLevelObjectsFromGizmo(LevelComponentGizmo* gizmo, MapViewport* plan);
	void scaleLevelObjectsFromGizmo(LevelComponentGizmo* gizmo, MapViewport* plan);
	void toggleLevelRotateOrScaleTool();
	// NetRadiant Custom's MouseDragOrTransform: Transform from Select, Select
	// from any other tool; Move and Shear Components in a component mode.
	void toggleLevelSelectOrTransformTool();
	// A side shear from the Transform tool's side lines or the camera's Shear
	// Tool handles (core/level_object_manipulator.h shearLevelMapObjects()),
	// with Texture Lock, shearing without it where the map's face format cannot
	// slant textures, as the plan views' Shear Tool does.
	void shearLevelObjectsFromView(int axis, int side, const LevelMapVec3& offset, const LevelMapVec3& pivot, MapViewport* plan);
	void editLevelObjectPivotFromUi();
	// NetRadiant Custom's drag-tool gestures and Build tool (B), shared by the
	// plan views and the camera (level_plane_drag_actions.cpp,
	// core/level_plane_drag.h): plane drags, vertex drags and extrusions go
	// through applyLevelPlaneDrag(), copy chains through Duplicate with
	// Offset, so Repeat Last Commands replays them.
	bool m_levelBuildToolOn = false;
	void registerLevelPlaneDragCommands();
	void connectLevelPlaneDrag(LevelPlaneDragController* controller, MapViewport* plan);
	void refreshLevelPlaneDrags();
	void setLevelBuildTool(bool enabled);
	[[nodiscard]] bool levelBuildToolActive() const;
	void applyLevelPlaneDragFromView(const LevelPlaneDragRequest& request, MapViewport* plan);
	void buildLevelCloneChainFromView(const LevelMapVec3& step, int copies, MapViewport* plan);
	std::function<void()> m_levelComponentsRefresh;
	void refreshLevelCameraComponents();
	void connectLevelClipper();
	void startLevelQuickClip();
	void editLevelClipperPreferences();
	LevelMapClipOptions levelClipOptions() const;
	LevelClipperPreferences m_levelClipPreferences;
	bool m_levelQuickClip = false;
	std::function<void()> m_levelClipPreferencesChanged;
	std::function<void()> m_levelClipRefresh;
	// The Assemble Brush tool's recheck after map or material changes, and
	// its Enter (app/level_brush_assemble_actions.cpp).
	std::function<void()> m_levelBrushAssembleRefresh;
	std::function<void()> m_levelBrushAssembleCommit;
	std::function<void()> m_levelClipCommit;
	QWidget* buildLevelBrushTools();
	void connectLevelCameraBrush();
	void refreshLevelCameraBrush();
	void useLevelBrushWorkZone();
	void refreshLevelMap3D();
	QWidget* buildLevelPreviewStatus();
	void showLevelMaterialDetails();
	// Marks the selected objects' triangles in the 3D preview.
	void refreshLevelMap3DHighlight();
	// Hands the 3D camera the linked-group boxes the main plan view solved,
	// with the groups in use and the Show > Linked Groups choice.
	void refreshLevelCameraLinkedGroups();
	// Steps the Levels grid one size smaller or larger: 0.125 to 1024 units,
	// or 1 to 1024 on binary Doom and Hexen maps.
	void stepLevelMapGrid(int direction);
	// Hide the selection from the view, or bring every hidden object back.
	void hideLevelMapSelection();
	void changeLevelVisibility(LevelVisibilityOperation operation);
	[[nodiscard]] bool canChangeLevelVisibility(LevelVisibilityOperation operation) const;
	void refreshLevelVisibilityCommands();
	bool m_levelVisibilityBusy = false;
	void showAllLevelMapObjects();
	// Asks which texture to replace with which, across the map or only the
	// selection, showing how many uses will change.
	// Every command with its current keys and where they work, filterable.
	void showKeyboardShortcuts();
	// `replacement` pre-fills the texture to use instead, as when a texture is
	// chosen on the Textures surface.
	void showReplaceTextureDialog(const QString& replacement = QString());
	// Reveal Material and the modeless Find and Replace Textures window
	// (level_find_replace_actions.cpp, core/level_material_find.h).
	void revealLevelMapMaterialFromUi();
	void refreshLevelMaterialFindCommands();
	// Picked faces, and query-picked whole patches still selected.
	void levelMaterialPicks(QVector<LevelSurfaceFace>* faces, QVector<int>* patches) const;
	void refreshLevelFindReplaceDialog();
	void findLevelMaterialFromDialog();
	void replaceLevelMaterialFromDialog();
	// While the window is open, a texture-browser pick fills its focused
	// field instead of applying; false when it is closed.
	bool fillLevelFindReplaceField(const QString& material);
	QPointer<LevelFindReplaceDialog> m_levelFindReplaceDialog;
	QTimer* m_levelFindReplaceRefresh = nullptr;
	int m_levelFindReplaceScope = 0;
	quint64 m_levelFindReplaceNamesSerial = ~quint64(0);
	quint64 m_levelFindReplaceNamesRevision = ~quint64(0);
	// The name the open map would use for a package texture entry: without
	// its extension, with or without the "textures/" folder as the map's own
	// names have it, and a bare lump name for a Doom map.
	[[nodiscard]] QString mapTextureNameForEntry(const QString& virtualPath) const;
	// Map objects on the clipboard as .map text, interchangeable with other
	// Quake-family editors.
	bool copyLevelMapSelectionToClipboard();
	bool copyLevelObjectsToClipboard(bool cut, QString* error);
	bool canCutLevelMapSelection() const;
	bool m_levelClipboardBusy = false;
	void cutLevelMapSelection();
	void pasteLevelMapFromClipboard(LevelClipboardPlacement mode = LevelClipboardPlacement::Profile);
	// Removes the key on the inspector's current row from the selected entity.
	void removeEntityInspectorKey();
	void undoLevelMapEditFromUi();
	void redoLevelMapEditFromUi();
	// The History tab: every edit, oldest first, with the undone ones after
	// the current step. Activating a row undoes or redoes until `depth` edits
	// are applied.
	void refreshLevelMapHistory();
	void jumpToLevelMapHistory(int depth);
	bool saveLevelMapAsFromUi();
	bool saveLevelMapFromUi();
	bool revertLevelMapFromUi();
	void notifyLooseAssetSaved(const QString& savedPath);
	void newLevelMapFromUi();
	void recoverLevelMapFromUi();
	void adoptLevelMapDocument(LevelMapDocument document);
	void retireLevelRecovery();
	[[nodiscard]] bool levelMapHasUnsavedEdits() const;
	// Asks what to do with unsaved map edits before something replaces or
	// closes the map. True means go ahead: the edits were saved or
	// knowingly discarded, or there were none. `proceedLabel` names the button
	// that goes ahead without saving when that keeps the edits open instead of
	// discarding them (a compile of the saved file).
	bool confirmLevelMapEditsHandled(const QString& question, const QString& proceedLabel = QString());
	void exportLevelMapImage();
	void planLevelMapCompile();
	void copyLevelMapCliEquivalent();
	void refreshAdvancedStudioSurface();
	void refreshShaderDetailSections(const QString& shaderName = QString(), int stageIndex = -1);
	void inspectAdvancedShaderScript();
	// The Materials workbench (app/material_actions.cpp): built into the
	// Shaders mode, fed the package view whenever it changes.
	QWidget* buildMaterialWorkbench();
	void syncMaterialWorkbench();
	// Asks about material texts with unsaved changes (Save All, Discard,
	// Cancel) before they could be lost: closing, another package or script.
	// True means go ahead.
	bool confirmMaterialEditsHandled(const QString& question);
	void openMaterialScript(const QString& path);
	void showMaterialsForImage(const QString& virtualPath);
	void showMaterialNamed(const QString& name);
	// Effects Studio workbench (app/fx_actions.cpp).
	QWidget* buildFxWorkbench();
	void syncFxWorkbench();
	bool openFxScript(const QString& path);
	bool confirmFxEditsHandled(const QString& question);
	// The modeller's Show in Materials (app/model_browser_appearance.cpp): the
	// shader or material a surface names, or its image in Textures when no
	// material declares it.
	void showModelMaterial(const QString& reference);
	// Opens a map from the Materials page's Maps tab in Levels, with the faces
	// using the material selected; the base packages the workbench reads.
	bool openMaterialMapUse(const MaterialMapUse& use, const QString& material, QString* error);
	void showMaterialMapUses();
	// Shows a material's image on Textures and opens it in the Texture Editor
	// once it is decoded.
	void editMaterialImageInTextureEditor(const QString& reference);
	// View > Camera Display > Animate Materials in Camera, and the animator it
	// drives, given the camera's mesh and its faces' still images.
	void registerLevelMaterialAnimationCommand();
	void refreshLevelMaterialAnimation(const ModelMesh& mesh, const QHash<int, QImage>& stillImages);
	[[nodiscard]] QStringList materialBasePackagePaths() const;
	// The Quake III game the Materials page reads scripts for; Levels reads
	// shaders for the same one.
	[[nodiscard]] MaterialDialect materialDialectChoice() const;
	// The game's base packages beneath the package, read once in the
	// background (keyed by path and modification time, since reading hashes
	// each file) and shared by the Levels camera, animator, editing dialogs,
	// view filters and surface tools. When they arrive Levels reads again.
	void refreshLevelBaseReaders();
	[[nodiscard]] QString levelBaseReadersKey() const;
	// The loaded base packages for the current installation, or none while
	// they load.
	[[nodiscard]] QVector<std::shared_ptr<const PackageArchiveReader>> levelBaseReaders() const;
	// `package` over levelBaseReaders(), for Levels' material previews; build
	// and dependency review read the package alone.
	[[nodiscard]] std::shared_ptr<const PackageArchiveReader> levelMaterialReader(std::shared_ptr<const PackageArchiveReader> package) const;
	void createAdvancedSpritePlan();
	void indexAdvancedCodeWorkspace();
	void createAdvancedAiProposal();
	void discoverAdvancedExtensions();
	void refreshTextureBrowser();
	// Puts the active palette in the swatch grid and says where it came from.
	IdTechPaletteResolution refreshTexturePaletteView();
	IdTechPaletteResolution refreshTexturePaletteView(const IdTechPaletteResolution& resolution);
	void filterTextureEntries();
	// Tiles show decoded thumbnails like idStudio's asset browser; List shows
	// paths and sizes. Thumbnails decode a few at a time in the background.
	void applyTextureViewMode();
	void fitTextureGrid();
	void queueTextureThumbnails();
	void scheduleTextureThumbnails();
	void setTextureThumbnailIcons(const QString& path, const QIcon& icon);
	void generateTextureThumbnailBatch();
	void acceptTextureThumbnail(const TexturePreviewResult& result);
	void acceptTexturePreview(const TexturePreviewResult& result);
	[[nodiscard]] TexturePreviewSource texturePreviewSource() const;
	void updateTexturePreviewState();
	void showSelectedTexture();
	void exportSelectedTexture();
	void refreshModelBrowser();
	void refreshModelMaterials();
	void showSelectedModel();
	void exportSelectedModel();
	void refreshModelPlaybackControls();
	QWidget* createModelAppearancePanel();
	void refreshModelAppearanceControls();
	// Model sources as documents (app/model_source_actions.cpp).
	bool openModelSourcePath(const QString& path);
	// The editable sources open in the Mesh Editor, Design Prop and Assemble.
	[[nodiscard]] QStringList openModelSourcePaths() const;
	// Stages a model and, when placing, commits its entity through the guarded
	// level committer and selects it; nothing changes when either refuses.
	bool commitModelHandoff(const std::function<bool(PackageStagingModel*, LevelMapDocument*, QString*)>& stage, bool place, QString* error);
	bool recordProjectModelOutput(const ModelOutputRecord& record, QString* error);
	[[nodiscard]] QString editableSourceForModelEntry(const QString& virtualPath) const;
	bool chooseModelEditorSource(QString* source);
	void appendModelSourceItems();
	// The model file the selected level entity names, or empty.
	[[nodiscard]] QString selectedLevelEntityModelPath() const;
	void openModelSourceItem(QListWidgetItem* item);
	[[nodiscard]] QString modelAppearanceMaterialName() const;
	void refreshModelAppearanceImage();
	void refreshAudioBrowser();
	void showSelectedAudioEntry();
	void exportSelectedAudio();
	void showAudioEditor(bool selectedEntry, const QString& localPath = QString());
	AudioEditorDialog* ensureAudioEditor();
	AudioSessionDialog* ensureAudioSession();
	void showAudioSession(const QString& path = {});
	QWidget* buildAudioRecoveryPreferences();
	void recoverAudioFromUi();
	void discoverAudioRecoveryAtStartup();
	void offerAudioRecoveryNotice();
	// Model recovery at startup (app/model_recovery_actions.cpp).
	QWidget* buildModelRecoveryPreferences();
	QWidget* buildTextureRecoveryPreferences();
	void discoverModelRecoveryAtStartup();
	void offerModelRecoveryNotice();
	void reviewModelRecoveries();
	void initializeAudioBrowser(std::unique_ptr<AudioPlaybackBackend> backend);
	void acceptAudioPreview(const AudioBrowserResult& result);
	[[nodiscard]] bool audioPlaybackAvailable() const;
	void toggleAudioPlayback();
	void stopAudioPlayback();
	void seekAudioPlayback(qint64 positionMs);
	void setAudioLoop(bool enabled);
	void refreshAudioTransport();
	void unloadAudioPlayback();
	void refreshCodeWorkspaceTree(bool force = false);
	// Opening the file already in the editor keeps it as it is, unsaved edits
	// included, unless `forceReload` asks for the disk copy. False when the
	// file could not be read or the user cancelled the unsaved-changes prompt.
	bool openCodeFile(const QString& path, bool forceReload = false);
	bool openCodeFileAt(const QString& path, int line, int column = 0);
	void moveCodeCaretTo(int line, int column = 0);
	void goToCodeLine();
	// Lists the open file's symbols in a type-to-find picker; choosing one
	// moves the caret to its line.
	void showCodeSymbolPicker();
	// Opens where the name at the caret is defined: the open file's own
	// definitions first, then the project's, a picker when there are several.
	void goToCodeDefinition();
	// Go Back and Go Forward (Alt+Left, Alt+Right, the mouse's side buttons)
	// step through the places the user has been: each page left, and on Code
	// each jump to another file or line. rememberPlace() records where the
	// user is just before such a move.
	void navigateBack();
	void navigateForward();
	void rememberPlace();
	// Every use of the name at the caret across the project, as whole words
	// and matching case, under Search Results.
	void findCodeReferences();
	[[nodiscard]] QString codeIdentifierAtCaret() const;
	// The open file's functions, shaders, or classes, rebuilt a moment after
	// each edit; followCodeOutline() makes the one holding the caret current.
	void refreshCodeOutline();
	void followCodeOutline();
	// Where the open file is: its folders from the project root, each a menu
	// of what that folder holds; the file, a menu of the files beside it; and
	// the function, shader, or class holding the caret, which opens Go to
	// Symbol.
	void refreshCodeBreadcrumb();
	// Moves the caret to the open file's next problem after the caret's line
	// (or the one before it, direction < 0), wrapping at either end, and says
	// which it is and what it reports.
	void goToCodeProblem(int direction);
	// Shows the last build's next problem after the one shown last (or the
	// one before it, direction < 0), wrapping, from any page: a map object,
	// a file line, a leak trail, or the stage that printed it.
	void goToBuildProblem(int direction);
	// The problem F8 last went to, and where that left the caret, so problems
	// sharing a line are stepped through one by one.
	int m_lastCodeProblem = -1;
	int m_lastCodeProblemPosition = -1;
	void showCodeFolderMenu(QToolButton* crumb, const QString& folder);
	// Requests the current project's index without blocking the editor.
	QString ensureDefinitionIndex();
	QString codeIndexRoot() const;
	QWidget* buildCodeIndexPanel();
	void refreshCodeIndexResults();
	void startCodeIndex();
	void invalidateDefinitionIndex();
	void cancelCodeIndex();
	// The names completion offers: the language's keywords, the open file's
	// names, and the project's symbols.
	[[nodiscard]] QStringList codeCompletionNames(const QString& prefix);
	// One zoom step up (direction > 0) or down, or back to 100% (0).
	void zoomCodeEditor(int direction);
	void refreshCodeZoomReadout();
	// Asks for new keys for a command, warning of the command they would be
	// taken from; true when the user's keys changed.
	bool captureCommandKeys(const QString& commandId, QWidget* parent);
	// Installs the user's own keys, keeps them in settings, and refreshes
	// what names keys (the mode rail's hints).
	void applyUserShortcuts(const QHash<QString, QStringList>& shortcuts);
	void refreshModeRailHints();
	// The Levels Textures tab: the textures applied lately, then the map's own
	// by how much they are used, each with its thumbnail from the package.
	void refreshLevelMapTextures(const QVector<LevelMapTextureUse>* textureUses = nullptr);
	void showLevelMapTextureMenu(const QPoint& position);
	void selectLevelMapObjectsUsingTexture(const QString& texture, const QString& materialKey = {});
	// Sizes the Settings category list to its longest name at the current
	// text scale, so none is cut off or scrolls sideways.
	void fitSettingsCategories();
	// Keeps the Settings categories whose settings mention the search text,
	// and brings the first match on the shown category into view.
	void filterSettings();
	void pollWatchedDocuments();
	void handleExternalDocumentChange(const DocumentChangeEvent& event);
	void registerWatchedDocument(const QString& path, DocumentWatchRole role, const QString& documentId = QString(), bool adoptContents = true);
	// Whether the map, the package, the project manifest, or (unless
	// `countCodeTabs` is false) a code tab still has `normalizedPath` open.
	// One file can be open as more than one of them, and the watcher keeps
	// one role per path, so a watch goes only when nothing holds the path.
	[[nodiscard]] bool watchedPathHeld(const QString& normalizedPath, bool countCodeTabs = true) const;
	// Where Automatic finds palettes moved (an installation chosen, the
	// project's palette changed): the texture preview, its palette view, and
	// the thumbnails decoded with the old palette follow.
	void refreshTexturePaletteSources();
	void offerCrashRecovery(const CrashReportInfo& report, const StudioSession& last);
	// The crash reports kept on this machine, newest first, with the full
	// text of the chosen one: every kept report, or the ones given.
	void showCrashReports();
	void showCrashReports(const QVector<CrashReportInfo>& reports);
	void reopenSession(const StudioSession& session, const std::function<bool()>& packageReviewed = {}, const std::function<bool()>& mapReviewed = {});
	// What is open now, as the next start would reopen it: temporary copies
	// of package entries die with this run, so they are left out.
	[[nodiscard]] StudioSession currentSession() const;
	void recordSessionIfChanged();
	void openSelectedCodeFile();
	bool saveCodeFile();
	bool saveCodeFileAsFromUi();
	void initializeCodeRecovery();
	void retireCodeRecovery(int index);
	void recoverCodeDocumentFromUi();
	bool addCodeTab(const QString& path, const QString& draftName = {});
	[[nodiscard]] bool hasCodeDocument() const;
	[[nodiscard]] QString codeTabName(int index) const;
	[[nodiscard]] int codeTabIndexOf(const QTextDocument* document) const;
	void refreshCodeFileStatus(const QString& state = {});
	void refreshCodeDiagnostics();
	// Open files, one tab each (see CodeTab). Activating a tab swaps its
	// document into the editor and makes it the file m_codeFilePath names.
	[[nodiscard]] int codeTabIndexOf(const QString& path) const;
	void activateCodeTab(int index);
	void followCodeFileInTree(const QString& path);
	void storeCodeTabView(int index);
	bool closeCodeTab(int index);
	void closeOtherCodeTabs(int index);
	void cycleCodeTab(int step);
	void refreshCodeTabLabels();
	void codeDocumentModificationChanged(QTextDocument* document, bool modified);
	bool reloadCodeTab(int index);
	// Asks about every open file with unsaved changes; false when the user
	// cancels, or a save fails.
	bool confirmCodeTabsHandled(const QString& question);
	void showCodeTabMenu(const QPoint& position);
	void runCodeFindReplace();
	void configureCodeProjectSearch();
	QWidget* buildCodeLanguagePanel();
	void scheduleCodeLanguageSync();
	bool requestCodeLanguageDefinition();
	bool requestCodeLanguageCompletions(int triggerKind, const QString& trigger);
	bool requestCodeLanguageReferences(const QString& word);
	QWidget* buildCodeQuickInfoPanel();
	QWidget* buildCodeSignaturePanel();
	QWidget* buildCodeSnippetBar();
	bool queueCodeSignatureHelp(int triggerKind, const QString& trigger = {});
	void requestCodeSignatureHelp();
	void codeSignatureContextChanged();
	bool retireCodeSignatureHelp();
	bool requestCodeQuickInfo(int offset, bool persistent, const QPoint& globalPosition);
	void retireCodeQuickInfo(const QString& reason, bool clearPane);
	void formatCodeDocument(bool selection);
	void renameCodeSymbol();
	void showCodeActions();
	void retireCodeFormatting(const QString& reason, OperationState state = OperationState::Cancelled);
	void showCodeDefinitions(const QVector<CodeSymbol>& matches, const QString& word);
	void appendCodeLanguageDiagnostics(QVector<StudioDiagnosticMarker>* markers);
	bool activateCodeLanguageDiagnostic(QListWidgetItem* item);
	void refreshBuildSurface();
	void runSelectedBuildPipeline();
	void cancelBuildPipeline();
	void finishBuildPipeline(const BuildPipelineResult& result, const QString& taskId, const QString& projectPath);
	void copyBuildPipelineCommands();
	void inspectCompiledArtifacts();
	void launchConfiguredGame();
	// One request for the plan shown, the commands copied, and the run, so the
	// three never disagree about tools or paths.
	[[nodiscard]] BuildPipelineRequest currentBuildPipelineRequest(bool dryRun) const;
	void prepareLevelBuildWorkspaceFromUi();
	void openLevelBuildWorkspaceAssets();
	void publishLevelBuildWorkspacePackage();
	void deployLevelBuildWorkspace(bool launchAfter = false);
	[[nodiscard]] bool preparedLevelBuildCanLaunch() const;
	[[nodiscard]] bool preparedLevelBuildWorkspaceActive() const;
	// The file a build of the open map reads: the last Save As copy when there
	// is one, else the map's own file. Empty with no map open.
	[[nodiscard]] QString openLevelMapBuildPath() const;
	// Points the build input at the open map while the user has not chosen a
	// file of their own, and switches to a pipeline for that map's game when
	// the current one cannot build it. True when the input changed.
	bool followOpenMapInBuild();
	[[nodiscard]] bool selectedGameInstallation(GameInstallationProfile* out) const;
	[[nodiscard]] GameLaunchRequest currentGameLaunchRequest(const GameInstallationProfile& installation, const QString& bspPath) const;
	// The map a launch loads when the Map field is empty: the compiled map's
	// file name, or the open Doom map's lump.
	[[nodiscard]] QString derivedLaunchMapName(const QString& bspPath) const;
	// Lists the last run's compiler warnings and errors; `showRun` is false
	// while the page shows a plan rather than that run.
	void refreshBuildProblems(bool showRun);
	// A problem on a line of the open map selects the object written there;
	// one in another text file opens it at the line. One that can be shown
	// nowhere else is shown on the Build page, and the reason is returned.
	QString activateBuildProblem(QListWidgetItem* item);
	void revealBuildOutput();
	// Stages the built map (and its .lit and .lux) into the open package under
	// maps/, replacing an older build there; Save As then writes it.
	void addBuildOutputToPackage();
	// Runs the pipeline and, once it succeeds, launches the game with the map
	// it built (F5).
	void buildAndLaunch();
	// Leak trails: the point file a leaking SlopMap2 or SlopMap3 run writes, drawn
	// over the open map. A build of the open map shows or clears its trail by
	// itself; the Build menu loads one by hand.
	bool showLeakTrail(const QString& pointFilePath);
	void clearLeakTrailFromUi();
	void loadLeakTrailFromFile();
	void loadPortalFileFromUi();
	bool showPortalFile(const QString& path);
	void clearPortalsFromUi();
	void paintLevelCameraPortals(QPainter& painter);
	void syncLeakTrailWithLastBuild();
	// Shows the trail in Levels and frames it; opens the build's map first
	// when another map is open. False when the trail could not be read.
	bool revealLeakTrail(const QString& pointFilePath);
	// Asks once per installation whether test maps may be copied into it, and
	// records the answer on the profile. True when the copy may go ahead.
	bool allowTestMaps(GameInstallationProfile* installation, const GameMapDeployPlan& plan);
	// Shows the game folder the installation was last launched into, once per
	// change of installation, so a mod's folder is not retyped every session.
	void syncLaunchGameDirectory(const GameInstallationProfile& installation);
	// Run Last Build, Re-run Last Compile, launch extra arguments and the
	// user's launch profiles (build_rerun_actions.cpp).
	void runLastBuild();
	void rerunLastCompile();
	void refreshBuildRerunCommands();
	void noteBuildRunStarted(const QString& kind, const QString& id, bool launch, const QString& inputPath);
	void selectLevelCompilerProfileForMap();
	void refreshLaunchProfileChoices();
	void editGameLaunchProfiles();
	[[nodiscard]] QStringList levelCompileManifestRoots() const;
	// The project's own build pipelines and the check before a build starts a
	// program named by project data (build_pipeline_actions.cpp).
	[[nodiscard]] QVector<BuildPipelineDescriptor> projectBuildPipelinesForBuild() const;
	[[nodiscard]] bool buildPipelineDescriptorForId(const QString& id, BuildPipelineDescriptor* out = nullptr) const;
	void refreshBuildPipelineChoices();
	void editBuildPipelines();
	// The project, else the input's folder: where trust in a program applies.
	[[nodiscard]] QString buildProgramScopeFor(const QString& inputPath) const;
	// True when every program may start: a compiler from the user's own
	// configuration, one trusted before for `scope`, or one the user trusts
	// now after seeing the command lines (the default answer is not to run).
	bool confirmBuildProgramsTrusted(const QVector<BuildProgramUse>& uses, const QString& scope);
	QString selectedWorkspaceFilePath() const;
	QString selectedWorkspaceVirtualPath() const;
	void revealSelectedWorkspacePath();
	void copySelectedWorkspaceVirtualPath();
	void refreshPackageTree();
	void refreshPackageCompositionSummary();
	void refreshPackageStagingSummary();
	void initializePackageRecovery();
	void retirePackageRecovery();
	void refreshPackageRecoveryStatus();
	void recoverPackagesFromUi();
	[[nodiscard]] QString packageViewKey() const;
	[[nodiscard]] const PackageArchive& packageViewArchive() const;
	void refreshPackageEntryDetails(const QString& virtualPath);
	void filterPackageEntries();
	// Shows one package folder's contents in the entry list, the way a file
	// browser does. `selectPath` is selected once the folder is listed.
	void navigatePackageFolder(const QString& folder, const QString& selectPath = QString(), bool recordHistory = true);
	void stepPackageFolderHistory(int delta);
	void rebuildPackageBreadcrumb();
	void refreshCompilerPipelineSummary();
	void refreshCompilerToolTable(const CompilerRegistrySummary& registry);
	void refreshCompilerToolActions();
	[[nodiscard]] QString selectedCompilerToolId() const;
	// Saves the executable the user picks for the selected tool as a user
	// override: the same setting `compiler set-path` writes.
	void locateSelectedCompilerTool();
	void clearSelectedCompilerToolPath();
	// Re-reads the tools everywhere they are shown after a path changed.
	void compilerToolPathsChanged(const QString& message);
	QString selectedCompilerProfileId() const;
	void runSelectedCompilerProfile();
	void finishCompilerRun(const CompilerRunResult& result, const QString& taskId, const QString& projectPath);
	void copySelectedCompilerCliEquivalent();
	void copySelectedCompilerManifest();
	void fillGameRunningCompilerRequest(CompilerCommandRequest* request);
	QString selectedPackageEntryPath() const;
	QStringList selectedPackageEntryPaths() const;
	qsizetype selectedPackageEntryIndex() const;
	QVector<qsizetype> selectedPackageEntryIndexes() const;
	QString selectedPackageTreeEntryPath() const;
	void selectPackageEntryPath(const QString& virtualPath);
	void selectPackageTreeEntryPath(const QString& virtualPath);
	void showPackageEntryContextMenu(const QPoint& position);
	void extractSelectedPackageEntries();
	void extractAllPackageEntries();
	void extractPackageEntriesToDirectory(const QStringList& virtualPaths, bool extractAll, const QVector<PackageExtractionSelection>& entrySelections = {});
	void showPackageExtractionReport(const PackageExtractionReport& report);
	bool choosePackageStageResolution(const QString& title, PackageStageConflictResolution* resolution);
	void stagePackageAddFile();
	PackageStageFilesResult stagePackageFilesWithProgress(const QVector<PackageStageFileRequest>& files);
	// Files dropped on an open package's entry list or folder tree are staged
	// into it, in the folder under the pointer; `onPackage` says whether the
	// point is over those views at all.
	[[nodiscard]] QString packageDropFolderAt(const QPoint& windowPoint, bool* onPackage) const;
	void stageDroppedFiles(const QStringList& paths, const QString& folder);
	// Entries dragged out of the package list: each file, or each file under a
	// folder, copied into the session's temporary folder, as the URLs a
	// desktop drop copies from. Empty, with the reason shown, when too much.
	[[nodiscard]] QList<QUrl> extractPackageEntriesForDrag(const QVector<qsizetype>& entryIndexes);
	void stagePackageReplaceSelected();
	void stagePackageRenameSelected();
	void stagePackageRenameEntry(const PackageEntry& selected);
	void stagePackageDeleteEntries(const QVector<PackageEntry>& selectedEntries);
	void stagePackageFolder(bool rename, const QString& path, const QString& revision);
	void editPackageWadGroups();
	void stagePackageDeleteSelected();
	void saveStagedPackageAs();
	void newPackage();
	void createPackageDirectory();
	void showPackageTreeContextMenu(const QPoint& position);
	void openPackageDraft();
	bool savePackageDraft(bool saveAs = false);
	bool applyPackageEdit(const QString& label,
		const std::function<bool(PackageStagingModel&, QString*, const PackageReadControl&)>& edit);
	void undoPackageEdit(bool redo = false);
	void refreshPackageCommandEnablement();
	QString packageOpenPath() const;
	QString packageWatchPath() const;
	void comparePackageWithFile(bool staged = false);
	void validateOpenPackage();
	// Packages > Audit Models (core/model_audit.h): the open package, or a
	// folder or installation chosen in the dialog.
	void auditPackageModels();
	void activateRecentProject(QListWidgetItem* item);
	// Makes a folder the current project and refreshes everything that reads it.
	void openProjectPath(const QString& path);
	void closeProject();
	void rebuildRecentMenu();
	void unstagePackageOperations(const QStringList& operationIds);
	void showPackageStagingContextMenu(const QPoint& position);
	void removeSelectedRecentProject();
	void clearRecentProjects();
	void refreshSetupPanel();
	void startOrResumeSetup();
	void advanceSetup();
	void skipSetup();
	void completeSetup();
	void resetSetup();
	void refreshPreferenceControls();
	void savePreferenceControls();
	void applyPreferencesToUi();
	void applyPreferencesToWidgets();
	// Settings > Accessibility, and what its preferences do while the studio
	// runs: spoken and announced results, sound cues, visual alerts, message
	// timing.
	QWidget* buildAccessibilitySettings();
	QWidget* buildGameInstallationsSettings();
	void refreshSpeechControls();
	[[nodiscard]] StudioSpeech& speech();
	void applySpeechPreferences();
	void speakEvent(const QString& eventId, const QString& text);
	void noteTaskOutcome(const OperationTask& task);
	// Visible work: the Activity button's icon turns while anything is busy
	// (every LoadingPane and overlay through studioWorkTracker(), and the
	// activity tasks that are running), with the running work in its tooltip.
	void refreshWorkIndicator();
	// Keeps the tracker in step with the activity tasks that are busy.
	void syncActivityWork();
	// An interface pause the responsiveness monitor measured: logged always,
	// and recorded in the Activity Center when long enough to have been seen.
	void noteUiStall(qint64 milliseconds);
	void handleStatusMessage(const QString& text);
	void readAloud();
	void stopSpeaking();
	void testSpeech();
	void playSoundCue(SoundCue cue);
	void testSoundCues();
	void stepTextScale(int direction);
	void toggleHighContrastTheme();
	// Settings > Appearance and Language > Language and Region.
	void refreshLanguageRestartNotice();
	void restartToApplyLanguage();
	// Settings > Appearance and Language > 3D Rendering: the renderer choice,
	// what each renderer found, and a check that starts both again and draws
	// a test image on each.
	void applyRendererChoice();
	void refreshRendererStatus();
	void checkRenderers();
	// Every 3D view, material preview and swatch draws again.
	void redrawThreeDViews();
	void showSettingsCategory(const QString& categoryId);
	// The setup step's settings: Accessibility for Welcome and Access, and so on.
	void openCurrentSetupStepSettings();
	// Re-applies per-item state colours in the lists without touching the
	// application stylesheet.
	void applyStateColors();
	void scheduleThemeRefresh();
	void seedActivityCenter();
	void recordActivity(const QString& title, const QString& detail, const QString& source, OperationState state, const QString& resultSummary = QString(), const QStringList& warnings = {});
	// The Assistant: questions to a text model, with the context the user ticks.
	void buildAssistantDock();
	void showAssistant(const QString& prompt = QString(), const QStringList& includeContext = QStringList());
	void refreshAssistant();
	void refreshAssistantContext(const QStringList& forceChecked = QStringList());
	void refreshAssistantContextSummary();
	void updateAssistantPromptHeight();
	void attachFileToAssistant();
	void handleAssistantAction(const QUrl& url);
	void retryLastAssistantQuestion();
	void loadAssistantSessions();
	void saveAssistantSessions() const;
	void refreshAssistantSessionList();
	void startNewAssistantSession();
	void switchAssistantSession(const QString& sessionId);
	void deleteCurrentAssistantSession();
	[[nodiscard]] AiContextItem assistantContextItem(const QString& id) const;
	[[nodiscard]] QVector<AiContextItem> assistantContextItems() const;
	[[nodiscard]] AiChatRequest assistantRequest(const AiTextConnection& connection, const QString& question) const;
	bool confirmAssistantConsent(const AiTextConnection& connection, const AiHttpRequest& http);
	void showAssistantRequestPreview();
	void sendAssistantQuestion();
	void cancelAssistantQuestion();
	void finishAssistantQuestion(const AiChatResponse& response);
	void renderAssistantTranscript();
	void setAssistantStatus(const QString& text);
	void explainBuildWithAssistant();
	void askAssistantAboutCode();
	// Settings > AI and Automation > Assistant Model.
	void refreshAiTextModelFields();
	// Makes a connector the one text features ask: Reasoning, or Local while cloud connectors are off.
	void useAiTextConnector(const QString& connectorId);
	// After an AI settings change: the Assistant and every open generator say what they would use now.
	void refreshAiFeatures();
	// Greys the Preferred Connectors entries the settings rule out, each saying why.
	void refreshAiConnectorAvailability(const AiAutomationPreferences& preferences);
	void saveAiTextModelFields();
	void fetchAiTextModels();
	void refreshAiCredentialsNow();
	void testAiTextConnection();
	void cancelAiTextTest();
	// Asks the connection to reply OK; `note` (a tool's sign-in) leads the result.
	void sendAiTextTest(const AiTextConnection& connection, const QString& note);
	// Remembers a finished task in the recent activity. The list is kept in
	// memory and written to the settings a moment later (flushRecentActivity):
	// a task is recorded for every edit to a map.
	void persistActivityTask(const QString& taskId);
	[[nodiscard]] const QVector<RecentActivityTask>& recentActivity();
	void flushRecentActivity();
	// Drops the oldest finished tasks of a long session from the Activity panel.
	void pruneActivityTasks(const QString& keepTaskId);
	// The Activity panel's one-line count of tasks by state, in the user's language.
	[[nodiscard]] QString activitySummaryText() const;
	void updateSetupActivity();
	void refreshActivityCenter(const QString& preferredTaskId = QString());
	void refreshActivityDetails(const QString& taskId);
	// Brings the task's details up to date shortly, when it is the selected
	// one. Streamed output calls this for every line, and the lines that
	// arrive within one beat cost a single refresh.
	void scheduleActivityDetailsRefresh(const QString& taskId);
	// The buffer a worker thread's lines for that task go through, made on
	// the interface thread before the worker starts.
	std::shared_ptr<OperationLogBuffer> activityLogBuffer(const QString& taskId);
	// For worker threads: adds a line (and the progress a stage boundary
	// reports) for the task; the interface thread takes them in batches.
	void queueActivityLogLine(const std::shared_ptr<OperationLogBuffer>& buffer, const QString& taskId, OperationLogLine line);
	// Takes the task's buffered lines in now. A finished run lets its buffer
	// go: call it first thing when the run's result arrives.
	void drainActivityLog(const QString& taskId, bool finished = false);
	// Tool discovery for the open project, kept for a minute: it walks the
	// search paths on disk, and most refreshes of the window ask for it.
	// compilerToolPathsChanged() forgets it. `loadedManifest` spares reading
	// the project manifest again when the caller already has it.
	[[nodiscard]] CompilerRegistrySummary projectCompilerRegistry(const ProjectManifest* loadedManifest = nullptr) const;
	QString selectedActivityTaskId() const;
	void cancelSelectedActivityTask();
	void clearFinishedActivityTasks();
	void copyDiagnosticBundle();
	void refreshInspectorDrawerForSettings();
	void refreshInspectorDrawerForProject(const QString& path);
	void updateInspector();
	void updateInspectorForProject(const QString& path);
	void showAboutDialog();
	[[nodiscard]] bool confirmDestructiveAction(const QString& title, const QString& message, const QString& acceptLabel);
	[[nodiscard]] QString activePaletteId() const;
	void invalidatePaletteResolution();

	StudioSettings m_settings;
	OperationStateModel m_activity;
	PackageArchive m_packageArchive;
	PackageStagingModel m_packageStaging;
	mutable PackageArchive m_packageViewArchive;
	mutable QString m_packageViewKey;
	QString m_packageBrowserKey;
	LevelMapDocument m_levelMapDocument;
	LevelRecoveryWriter* m_levelRecoveryWriter = nullptr;
	ShaderDocument m_advancedShaderDocument;
	QVector<ShaderReferenceValidation> m_advancedShaderValidation;
	QStringList m_advancedShaderValidationWarnings;
	SpriteWorkflowPlan m_advancedSpritePlan;
	CodeWorkspaceIndex m_advancedCodeIndex;
	ExtensionDiscoveryResult m_advancedExtensionDiscovery;
	AiWorkflowResult m_advancedAiProposal;
	std::unique_ptr<StudioCommandRegistry> m_ownedCommands;
	StudioCommandRegistry* m_commands = nullptr;
	CommandPaletteDialog* m_commandPalette = nullptr;
	QuickOpenDialog* m_quickOpen = nullptr;
	QString m_quickOpenActivityId;
	QStackedWidget* m_modeStack = nullptr;
	// The studio bar: the menus, history, open commands, the command search
	// centred on the window, and the build and launch commands, in one row.
	QToolBar* m_toolBar = nullptr;
	QMenuBar* m_menuBar = nullptr;
	LoadingPane* m_inspectorState = nullptr;
	DetailDrawer* m_inspectorDrawer = nullptr;
	LoadingPane* m_workspaceState = nullptr;
	DetailDrawer* m_workspaceDrawer = nullptr;
	ModeRail* m_modeRail = nullptr;
	QComboBox* m_railBehaviourCombo = nullptr;
	QDockWidget* m_activityDock = nullptr;
	QDockWidget* m_inspectorDock = nullptr;
	QDockWidget* m_assistantDock = nullptr;
	QComboBox* m_assistantSessionCombo = nullptr;
	QToolButton* m_assistantDeleteSession = nullptr;
	QComboBox* m_assistantQuickConnector = nullptr;
	QLabel* m_assistantConnection = nullptr;
	QToolButton* m_assistantSettingsButton = nullptr;
	QLabel* m_assistantContextHeader = nullptr;
	QToolButton* m_assistantAttachFile = nullptr;
	QListWidget* m_assistantContext = nullptr;
	QTextBrowser* m_assistantTranscript = nullptr;
	QLabel* m_assistantStatus = nullptr;
	QPlainTextEdit* m_assistantPrompt = nullptr;
	QPushButton* m_assistantSend = nullptr;
	QPushButton* m_assistantRetry = nullptr;
	QPushButton* m_assistantCancel = nullptr;
	QPushButton* m_assistantPreview = nullptr;
	QPushButton* m_assistantCopy = nullptr;
	QPushButton* m_assistantClear = nullptr;
	QTimer* m_assistantTicker = nullptr;
	QTimer* m_assistantStreamRenderTimer = nullptr;
	std::unique_ptr<AiChatClient> m_assistantClient;
	// One exchange as the transcript shows it: "user", "assistant", or a
	// question that got no answer ("unanswered"), which the model never sees.
	struct AssistantTurn {
		QString role;
		QString shownText;
		QString sentText;
		// A question's context labels; an answer's connector; an unanswered
		// question's reason.
		QStringList contextLabels;
		// Digests of context items sent in this turn so follow-up turns avoid duplicating unchanged blobs.
		QHash<QString, QString> contextDigests;
	};
	struct AssistantSession {
		QString id;
		QString title;
		qint64 updatedMs = 0;
		QVector<AssistantTurn> turns;
	};
	QVector<AssistantSession> m_assistantSessions;
	QString m_assistantSessionId;
	QString m_assistantSessionsProjectKey;
	QVector<AssistantTurn> m_assistantTurns;
	QStringList m_assistantAttachedFiles;
	QVector<QString> m_assistantCodeBlocks;
	QString m_assistantStreamText;
	QString m_assistantTaskId;
	QString m_assistantPendingName;
	qint64 m_assistantStartedMs = 0;
	QToolButton* m_buildExplain = nullptr;
	QComboBox* m_aiTextConnector = nullptr;
	QLineEdit* m_aiTextModel = nullptr;
	QToolButton* m_aiTextModelFetch = nullptr;
	QLineEdit* m_aiTextEndpoint = nullptr;
	QLineEdit* m_aiTextCredentialVar = nullptr;
	QToolButton* m_aiTextCredentialRefresh = nullptr;
	QLabel* m_aiTextCredential = nullptr;
	QPushButton* m_aiTextTest = nullptr;
	QPushButton* m_aiTextTestCancel = nullptr;
	QLabel* m_aiTextTestResult = nullptr;
	std::unique_ptr<AiChatClient> m_aiTestClient;
	std::unique_ptr<AiModelListClient> m_aiModelListClient;
	QPointer<QThread> m_aiTestLoginThread;
	std::shared_ptr<std::atomic_bool> m_aiTestLoginStop;
	QString m_aiTestTaskId;
	QHash<QString, std::function<void()>> m_generationCancelCallbacks;
	QPointer<LevelGenerationDialog> m_levelGenerationDialog;
	QPointer<TextureGenerationDialog> m_textureGenerationDialog;
	QPointer<LevelAiEditDialog> m_levelAiEditDialog;
	QPointer<SoundGenerationDialog> m_soundGenerationDialog;
	QComboBox* m_aiImageConnector = nullptr;
	QLineEdit* m_aiImageModel = nullptr;
	QLineEdit* m_aiImageEndpoint = nullptr;
	QLineEdit* m_aiImageCredentialVar = nullptr;
	QLabel* m_aiImageCredential = nullptr;
	QPushButton* m_aiImageUse = nullptr;
	QLabel* m_aiImageStatus = nullptr;
	QComboBox* m_aiSoundConnector = nullptr;
	QLineEdit* m_aiSoundModel = nullptr;
	QLineEdit* m_aiSoundEndpoint = nullptr;
	QLineEdit* m_aiSoundCredentialVar = nullptr;
	QLabel* m_aiSoundCredential = nullptr;
	QPushButton* m_aiSoundUse = nullptr;
	QLabel* m_aiSoundStatus = nullptr;
	QToolButton* m_activityToggle = nullptr;
	QToolButton* m_inspectorToggle = nullptr;
	QToolButton* m_assistantToggle = nullptr;
	bool m_workspaceFocused = false;
	QList<QPointer<StudioSidebar>> m_focusFoldedSidebars;
	QPointer<QWidget> m_focusHiddenHeader;
	bool m_focusSavedActivity = false;
	bool m_focusSavedInspector = false;
	bool m_focusSavedAssistant = false;
	void toggleFocusWorkspace();
	QMenu* m_viewMenu = nullptr;
	QMenu* m_recentMenu = nullptr;
	// Filters for the lists that had none: each hides rows as the user types.
	QLineEdit* m_modelFilter = nullptr;
	QLineEdit* m_audioFilter = nullptr;
	QLineEdit* m_levelObjectFilter = nullptr;
	// What decoding each image found, for the Textures filter's w, h, and
	// format terms: known as each thumbnail is made.
	QHash<QString, QSize> m_textureSizes;
	QHash<QString, QString> m_textureFormats;
	// A filter on what decoding finds is run again a moment after thumbnails
	// arrive, not after every batch of them.
	QTimer* m_textureRefilterTimer = nullptr;
	// The Levels sidebars: browsers on the leading side, properties on the
	// trailing side, in the arrangement the editor profile gives them (see
	// core/level_sidebar.h). Pages are kept by tab id wherever they sit.
	StudioSidebar* m_levelLeadingSidebar = nullptr;
	StudioSidebar* m_levelTrailingSidebar = nullptr;
	QHash<QString, SidebarPage*> m_levelSidebarPages;
	QString m_levelSidebarFamily;
	// The tab Show Surfaces replaced, which hiding Surfaces again brings
	// back; empty when it unfolded the sidebar, so hiding folds it.
	QString m_levelSurfacesReturnTab;
	bool m_arrangingLevelSidebars = false;
	bool m_restoringLevelSidebars = false;
	// The Objects section, which counts what the filter keeps while one is typed.
	QWidget* m_levelObjectsPanel = nullptr;
	QWidget* m_levelObjectKindBar = nullptr;
	QString m_levelObjectKindChip;
	SidebarSection* m_levelObjectsSection = nullptr;
	QTextBrowser* m_levelEntityClassInfo = nullptr;
	QAbstractButton* m_levelPlaceInView = nullptr;
	QAbstractButton* m_levelPaletteSelectInMap = nullptr;
	QWidget* m_levelMapPaletteKindBar = nullptr;
	QLabel* m_levelMapPaletteCount = nullptr;
	QString m_levelMapPaletteKindFilter;
	QStringList m_recentPalettePayloads;
	QActionGroup* m_levelToolActions = nullptr;
	QHash<QString, QAction*> m_levelTools;
	// Shapes tab: the shape brush drawing makes, and its settings.
	QLineEdit* m_levelToolsFilter = nullptr;
	QHash<QString, SidebarSection*> m_levelToolSections;
	QHash<QString, bool> m_levelToolSectionsPreFilter;
	bool m_levelToolsFilterActive = false;
	// The Tools tab's CSG Tool section body (buildLevelCsgToolPanel()).
	QPointer<QWidget> m_levelCsgToolPanel;
	QString m_levelShape = QStringLiteral("box");
	QString m_levelSectorShape = QStringLiteral("sector-rectangle");
	QButtonGroup* m_levelShapeButtons = nullptr;
	QFormLayout* m_levelShapeForm = nullptr;
	QComboBox* m_levelShapeAxis = nullptr;
	// Fill the box, or round on its larger extent as NetRadiant Custom.
	QComboBox* m_levelShapeFit = nullptr;
	QSpinBox* m_levelShapeSides = nullptr;
	QSpinBox* m_levelShapeBands = nullptr;
	QSpinBox* m_levelShapeThickness = nullptr;
	QSpinBox* m_levelShapeArc = nullptr;
	QSpinBox* m_levelShapeStart = nullptr;
	QSpinBox* m_levelShapeSteps = nullptr;
	QComboBox* m_levelShapeRise = nullptr;
	QSpinBox* m_levelShapeWidth = nullptr;
	QSpinBox* m_levelShapeDepth = nullptr;
	QSpinBox* m_levelShapeStepHeight = nullptr;
	QSpinBox* m_levelShapeColumns = nullptr;
	QSpinBox* m_levelShapeRows = nullptr;
	// Patch shapes keep their own segments and bands, Radiant's 9x3 and 9x5
	// by default, and a patch plane's control columns and rows.
	QSpinBox* m_levelShapePatchSegments = nullptr;
	QSpinBox* m_levelShapePatchBands = nullptr;
	QSpinBox* m_levelShapePatchColumns = nullptr;
	QSpinBox* m_levelShapePatchRows = nullptr;
	// NetRadiant Custom's Square box for round patch shapes.
	QCheckBox* m_levelShapePatchSquare = nullptr;
	QLabel* m_levelShapeAbout = nullptr;
	QLabel* m_levelShapeNote = nullptr;
	QPushButton* m_levelShapeDraw = nullptr;
	QPushButton* m_levelShapeAdd = nullptr;
	QPushButton* m_levelShapeReplace = nullptr;
	SidebarSection* m_levelPatchShapesSection = nullptr;
	SidebarSection* m_levelShapeSettingsSection = nullptr;
	bool m_restoringLevelShape = false;
	// The region: a box the views keep to, written as a map of its own for
	// a quick compile.
	QString m_levelPortalPath;
	QVector<QVector<LevelMapVec3>> m_levelPortals;
	LevelMapVec3 m_levelRegionMins;
	LevelMapVec3 m_levelRegionMaxs;
	quint64 m_levelRegionSerial = 0;
	bool m_levelRegionHideOutside = true;
	QLabel* m_levelRegionSummary = nullptr;
	QCheckBox* m_levelRegionHide = nullptr;
	QPushButton* m_levelRegionFromSelection = nullptr;
	QPushButton* m_levelRegionFromView = nullptr;
	QPushButton* m_levelRegionClear = nullptr;
	QPushButton* m_levelRegionSave = nullptr;
	QPushButton* m_levelRegionCompile = nullptr;
	// Inspector Transform section.
	SidebarSection* m_levelTransformSection = nullptr;
	QDoubleSpinBox* m_levelPositionFields[3] = {nullptr, nullptr, nullptr};
	QDoubleSpinBox* m_levelSizeFields[3] = {nullptr, nullptr, nullptr};
	QLabel* m_levelTransformNote = nullptr;
	bool m_fillingLevelTransform = false;
	// Textures tab: the package's textures as well as the map's, and the
	// names of every texture image the package holds, by package view.
	bool m_levelTexturesAll = false;
	WorkspaceAssetScope m_levelAssetScope = WorkspaceAssetScope::WorkspaceAndGame;
	SidebarSection* m_levelTexturesSection = nullptr;
	QToolButton* m_levelTextureScopeBtn = nullptr;
	QToolButton* m_levelTextureIncorporateBtn = nullptr;
	QToolButton* m_levelModelScopeBtn = nullptr;
	QToolButton* m_levelModelIncorporateBtn = nullptr;
	QToolButton* m_levelSoundScopeBtn = nullptr;
	QToolButton* m_levelSoundIncorporateBtn = nullptr;
	QToolButton* m_levelPrefabIncorporateBtn = nullptr;
	QString m_levelPackageTextureKey;
	QStringList m_levelPackageTextureNames;
	// Provenance label per case-folded texture name ("workspace" or "game:<label>").
	QHash<QString, QString> m_levelPackageTextureSources;
	// idTech4: each listed material's editor image in the open package, by
	// case-folded name, for its thumbnail.
	QHash<QString, QString> m_levelPackageTextureImages;
	// The idTech4 material list being read on a worker, by its cache key.
	QString m_levelPackageTextureLoadingKey;
	// Map tab.
	QTreeWidget* m_levelWorldspawn = nullptr;
	QListWidget* m_levelChecklist = nullptr;
	quint64 m_levelMapSettingsRevision = 0;
	QString m_levelMapSettingsSource;
	bool m_fillingLevelWorldspawn = false;
	// View tab filters: the switched-off filter ids, and their check boxes.
	QWidget* m_levelFilterPanel = nullptr;
	QStringList m_levelFiltersOff;
	QString m_levelFilterFormatKey;
	QHash<QString, QCheckBox*> m_levelFilterBoxes;
	// The shaders the material kinds read, null until a Quake III map's
	// package has been read; the package key they came from and the one being
	// read, whose worker the serial and flag cancel when it is superseded.
	std::shared_ptr<const LevelViewFilterMaterials> m_levelFilterMaterials;
	QString m_levelFilterMaterialsKey;
	QString m_levelFilterMaterialsPendingKey;
	quint64 m_levelFilterMaterialsSerial = 0;
	std::shared_ptr<std::atomic_bool> m_levelFilterMaterialsCancel;
	QPointer<QLabel> m_levelFilterMaterialStatus;
	QPointer<QToolButton> m_levelFilterMaterialReload;
	// Tags from the project and the chosen tag file, the key they were read
	// for, and their generated commands; the class filters' commands, the
	// class list they follow, and the map session they belong to.
	std::shared_ptr<const LevelFilterTagSet> m_levelFilterTags;
	QString m_levelFilterTagsKey;
	QString m_levelFilterTagBoxesKey;
	QStringList m_levelFilterTagCommandIds;
	QStringList m_levelSmartTagCommandIds;
	QStringList m_levelClassFilterCommandIds;
	QString m_levelClassFilterCommandsKey;
	QPointer<QWidget> m_levelFilterTagPanel;
	QPointer<QLabel> m_levelFilterTagStatus;
	QPointer<QToolButton> m_levelFilterTagClear;
	QPointer<QWidget> m_levelClassFilterPanel;
	QPointer<LevelVisibilityTree> m_levelVisibilityTree;
	QPointer<QTreeWidget> m_levelClassFilterTree;
	QPointer<QLabel> m_levelClassFilterSummary;
	QPointer<QLineEdit> m_levelClassFilterFind;
	QString m_levelClassFilterTreeKey;
	quint64 m_levelClassFiltersLoad = 0;
	QString m_levelClassFiltersPath;
	// View > Camera: the last selection the camera focus falls back to (for
	// the map load it came from), and the held free focus while it lasts.
	struct LevelCameraFocusState {
		QVector<LevelMapSelectionRef> lastSelection;
		quint64 lastSelectionSerial = 0;
		bool held = false;
		bool applying = false;
		int key = 0;
		int offset = 0;
		double wheel = 0.0;
		LevelMapVec3 mins;
		LevelMapVec3 maxs;
		QVector<QMetaObject::Connection> connections;
	} m_levelCameraFocus;
	// Models tab.
	QTreeWidget* m_levelModelList = nullptr;
	QLineEdit* m_levelModelFilter = nullptr;
	ModelViewport* m_levelModelPreview = nullptr;
	ModelPreviewWorker* m_levelModelWorker = nullptr;
	QLabel* m_levelModelInfo = nullptr;
	QLabel* m_levelModelPlaceHint = nullptr;
	QAbstractButton* m_levelModelPlace = nullptr;
	QAbstractButton* m_levelModelAssign = nullptr;
	QString m_levelModelListKey;
	QString m_levelModelShownKey;
	// Sounds tab.
	QTreeWidget* m_levelSoundList = nullptr;
	QLineEdit* m_levelSoundFilter = nullptr;
	WaveformView* m_levelSoundWave = nullptr;
	QLabel* m_levelSoundInfo = nullptr;
	QAbstractButton* m_levelSoundPlay = nullptr;
	QAbstractButton* m_levelSoundPlace = nullptr;
	QAbstractButton* m_levelSoundAssign = nullptr;
	QLabel* m_levelSoundPlaceHint = nullptr;
	AudioBrowserWorker* m_levelSoundWorker = nullptr;
	AudioBrowserWorker* m_levelSoundAuditionWorker = nullptr;
	AudioPlayback* m_levelSoundPlayback = nullptr;
	QString m_levelSoundListKey;
	QString m_levelSoundShownPath;
	quint64 m_levelSoundRevision = 0;
	// Prefabs tab.
	QTreeWidget* m_levelPrefabList = nullptr;
	QLineEdit* m_levelPrefabFilter = nullptr;
	QLabel* m_levelPrefabInfo = nullptr;
	QString m_levelPrefabListKey;
	QLineEdit* m_shaderFilter = nullptr;
	QLineEdit* m_codeTreeFilter = nullptr;
	// Package, entry, and palette of the model on screen, so returning to the
	// Models surface does not decode it again and reset the camera.
	QString m_modelShownKey;
	// Page chrome keyed by StudioMode, and the splitters whose sizes persist.
	QHash<int, PageHeader*> m_pageHeaders;
	// The Workspace page's tiles, keyed by the StudioMode each leads to; each
	// shows the context line of its page's header.
	QHash<int, NavigationTile*> m_workspaceTiles;
	QHash<int, QStackedWidget*> m_surfaceStacks;
	QHash<int, QTabWidget*> m_assetWorkspaces;
	QHash<QString, QSplitter*> m_layoutSplitters;
	QHash<QString, QByteArray> m_defaultLayoutStates;
	QHash<int, EmptyStateView*> m_emptyStates;
	QListWidget* m_recentProjects = nullptr;
	QListWidget* m_gameInstallations = nullptr;
	QPushButton* m_indexInstallAssets = nullptr;
	// Installation id -> (Activity task id, cancel flag) while indexing.
	QHash<QString, QPair<QString, std::shared_ptr<std::atomic_bool>>> m_assetIndexJobs;
	// Installation id -> callers waiting for that indexing to end.
	QHash<QString, QVector<std::function<void(bool)>>> m_assetIndexWaiters;
	QListWidget* m_releaseHistory = nullptr;
	ElidedLabel* m_releaseSummary = nullptr;
	QPointer<ReleaseDialog> m_releaseDialog;
	QTextEdit* m_inspector = nullptr;
	ElidedLabel* m_recentSummary = nullptr;
	ElidedLabel* m_installSummary = nullptr;
	QLabel* m_packageSummary = nullptr;
	QToolButton* m_projectChip = nullptr;
	QToolButton* m_packageChip = nullptr;
	QToolButton* m_installChip = nullptr;
	QToolButton* m_compilerChip = nullptr;
	QToolButton* m_aiChip = nullptr;
	QListWidget* m_settingsCategories = nullptr;
	QStackedWidget* m_settingsPages = nullptr;
	QLineEdit* m_settingsSearch = nullptr;
	QLabel* m_settingsNoMatch = nullptr;
	QTabWidget* m_buildSections = nullptr;
	// Session folder for temporary copies of package entries opened in a
	// surface that reads files from disk (maps, shaders, scripts).
	std::shared_ptr<PackageCopyBudget> m_packageCopyBudget;
	std::shared_ptr<PackageCopySession> m_sessionCopies;
	QVector<std::shared_ptr<const QTemporaryDir>> m_packageCopyLeases;
	bool m_codeFileIsPackageCopy = false;
	QListWidget* m_projectProblems = nullptr;
	QTabWidget* m_workspaceContextTabs = nullptr;
	QWidget* m_workspaceSearchPanel = nullptr;
	QLineEdit* m_workspaceSearch = nullptr;
	QListWidget* m_workspaceSearchResults = nullptr;
	QListWidget* m_changedFiles = nullptr;
	// Git status and worktree inspection run asynchronously; a newer request makes older results stale.
	QPointer<QThread> m_gitWorktreeThread;
	int m_gitStatusGeneration = 0;
	GitWorktreeInfo m_projectGitWorktree;
	void applyGitWorktreeResult(const GitWorktreeInfo& info);
	QListWidget* m_dependencyGraph = nullptr;
	QListWidget* m_recentActivityTimeline = nullptr;
	ActivityTimelineChart* m_activityTimelineChart = nullptr;
	QLineEdit* m_levelMapPath = nullptr;
	QComboBox* m_levelMapName = nullptr;
	// The toolbar holds the WAD map chooser through this action; it shows only
	// for a WAD path.
	QAction* m_levelMapNameAction = nullptr;
	QToolButton* m_levelMapContextPill = nullptr;
	StudioPopover* m_levelMapContextPopover = nullptr;
	StudioPopover* m_levelShowPopover = nullptr;
	QToolButton* m_levelMaterialTargetsToggle = nullptr;
	bool m_fittingLevelSidebars = false;
	void refreshLevelMapContextPill();
	void fitLevelSidebarsToWidth(StudioSidebar* opened = nullptr);
	void updateLevelMaterialToolsVisibility();
	CollapsibleDrawer* m_codeOutputDrawer = nullptr;
	QPointer<QWidget> m_codeStatusHost;
	StudioSidebar* m_codeLeadingSidebar = nullptr;
	QToolBar* m_shaderToolBar = nullptr;
	QFrame* m_buildStageSummaryCard = nullptr;
	QLabel* m_buildStageSummaryTitle = nullptr;
	QLabel* m_buildStageSummaryMeta = nullptr;
	QLabel* m_buildStageSummaryDetail = nullptr;
	CollapsibleDrawer* m_buildRawDetailsDrawer = nullptr;
	CollapsibleDrawer* m_workspaceDetailsDrawer = nullptr;
	CollapsibleDrawer* m_workspaceAiDrawer = nullptr;
	WorkspaceHealthBanner* m_workspaceHealthBanner = nullptr;
	QString m_workspaceQuickActionCommand;
	QToolButton* m_workspaceContextPill = nullptr;
	StudioPopover* m_workspaceContextPopover = nullptr;
	QLabel* m_workspaceFileSummary = nullptr;
	QLabel* m_workspaceManifestSummary = nullptr;
	ElidedLabel* m_workspaceHealthMeta = nullptr;
	ElidedLabel* m_workspaceActivityMeta = nullptr;
	// Managed workspaces state and Workspace module controls.
	std::optional<ManagedWorkspace> m_activeManagedWorkspace;
	QTimer* m_workspaceAutoSaveTimer = nullptr;
	bool m_restoringManagedWorkspace = false;
	bool m_updatingCreditsEditor = false;
	QPushButton* m_workspaceNewHeaderBtn = nullptr;
	QPushButton* m_workspaceSavePointHeaderBtn = nullptr;
	QPushButton* m_workspacePackageHeaderBtn = nullptr;
	QLabel* m_workspaceManagedSummary = nullptr;
	QWidget* m_workspaceQuickSwitchHost = nullptr;
	StudioPopover* m_statusWorkspacePopover = nullptr;
	QWidget* m_statusWorkspaceBody = nullptr;
	QStackedWidget* m_workspacePageStack = nullptr;
	QWidget* m_workspaceEmptyState = nullptr;
	QWidget* m_workspaceActiveState = nullptr;
	QPushButton* m_workspaceEmptyInstallBtn = nullptr;
	QToolButton* m_workspaceHeaderMoreBtn = nullptr;
	QWidget* m_workspaceEmptyListCard = nullptr;
	QLabel* m_workspaceEmptyHint = nullptr;
	CollapsibleDrawer* m_workspaceEmptyFoldersDrawer = nullptr;
	SegmentedControl* m_workspaceMoreSwitcher = nullptr;
	QStackedWidget* m_workspaceMoreStack = nullptr;
	QLabel* m_workspaceOverviewInstallSummary = nullptr;
	QLabel* m_workspaceOverviewModsSummary = nullptr;
	ElidedLabel* m_managedWorkspacesSummary = nullptr;
	QListWidget* m_managedWorkspacesList = nullptr;
	QPushButton* m_openManagedWorkspaceBtn = nullptr;
	QPushButton* m_editManagedWorkspaceBtn = nullptr;
	QToolButton* m_moreManagedWorkspaceBtn = nullptr;
	QAction* m_duplicateManagedWorkspaceAction = nullptr;
	QAction* m_revealManagedWorkspaceAction = nullptr;
	QAction* m_deleteManagedWorkspaceAction = nullptr;
	CompositionChart* m_workspaceContentChart = nullptr;
	QLineEdit* m_workspaceContentFilter = nullptr;
	QComboBox* m_workspaceContentCategory = nullptr;
	QListWidget* m_workspaceContentList = nullptr;
	QToolButton* m_workspaceContentIncorporateBtn = nullptr;
	QPushButton* m_workspaceContentOpenBtn = nullptr;
	QPushButton* m_workspaceContentReviewCreditBtn = nullptr;
	QPushButton* m_workspaceContentRemoveBtn = nullptr;
	QLabel* m_workspaceWorkingStatus = nullptr;
	QLineEdit* m_workspaceSavePointMessage = nullptr;
	QLineEdit* m_workspaceSavePointTag = nullptr;
	QPushButton* m_workspaceCreateSavePointBtn = nullptr;
	QListWidget* m_workspaceSavePointsList = nullptr;
	QPushButton* m_workspaceDiffSavePointBtn = nullptr;
	QPushButton* m_workspaceRestoreSavePointBtn = nullptr;
	QPushButton* m_workspaceDeleteSavePointBtn = nullptr;
	SegmentedControl* m_workspaceCreditsFilter = nullptr;
	QLabel* m_workspaceCreditsSummary = nullptr;
	QListWidget* m_workspaceCreditsList = nullptr;
	QWidget* m_workspaceCreditsEditorPanel = nullptr;
	QLabel* m_workspaceCreditsSelectionLabel = nullptr;
	QLineEdit* m_workspaceCreditsAuthor = nullptr;
	QComboBox* m_workspaceCreditsLicense = nullptr;
	QLineEdit* m_workspaceCreditsUrl = nullptr;
	QLineEdit* m_workspaceCreditsNotes = nullptr;
	QPushButton* m_workspaceCreditsMarkVerifiedBtn = nullptr;
	QPushButton* m_workspaceCreditsMarkOriginalBtn = nullptr;
	QPushButton* m_workspaceCreditsMarkPendingBtn = nullptr;
	QPushButton* m_workspaceCreditsPreviewBtn = nullptr;
	QPushButton* m_removeRecentProject = nullptr;
	QPushButton* m_clearRecentProjects = nullptr;
	QPushButton* m_useGameInstall = nullptr;
	QPushButton* m_removeGameInstall = nullptr;
	QWidget* m_installSettingsCard = nullptr;
	bool m_updatingInstallSettings = false;
	QLineEdit* m_installEditName = nullptr;
	QComboBox* m_installEditGame = nullptr;
	ElidedLabel* m_installEditRoot = nullptr;
	QComboBox* m_installEditGamePack = nullptr;
	QLabel* m_installPackNote = nullptr;
	QLineEdit* m_installEditExecutable = nullptr;
	QLabel* m_installSourcePortBadge = nullptr;
	QComboBox* m_installEditLaunchProfile = nullptr;
	QLineEdit* m_installEditLaunchArgs = nullptr;
	QComboBox* m_installEditCompilerProfile = nullptr;
	QComboBox* m_installEditPalette = nullptr;
	QLabel* m_installModsSummary = nullptr;
	QComboBox* m_installEditDefaultMod = nullptr;
	QListWidget* m_installDiscoveredMods = nullptr;
	QLabel* m_activitySelectedSummary = nullptr;
	CollapsibleDrawer* m_activityDetailsDrawer = nullptr;
	CollapsibleDrawer* m_inspectorDetailsDrawer = nullptr;
	QCheckBox* m_textureRecoveryEnabled = nullptr;
	QSpinBox* m_textureRecoveryInterval = nullptr;
	StudioSidebar* m_packageTrailingSidebar = nullptr;
	StudioSidebar* m_textureTrailingSidebar = nullptr;
	StudioSidebar* m_audioTrailingSidebar = nullptr;
	// The WAD whose maps the chooser lists, so it is read once per WAD.
	QString m_levelMapNamesPath;
	QComboBox* m_levelMapEngine = nullptr;
	QToolButton* m_levelMapPackButton = nullptr;
	QComboBox* m_levelMapGamePackCombo = nullptr;
	QListWidget* m_levelMapModPackList = nullptr;
	QLabel* m_levelMapGamePackSummary = nullptr;
	QToolButton* m_levelMapSyncModsButton = nullptr;
	QComboBox* m_levelMapCompilerProfile = nullptr;
	LoadingPane* m_levelMapState = nullptr;
	MapViewport* m_levelMapViewport = nullptr;
	QToolButton* m_levelUndoButton = nullptr;
	QToolButton* m_levelRedoButton = nullptr;
	QComboBox* m_levelMapProjection = nullptr;
	QComboBox* m_levelMapGrid = nullptr;
	// The finest grid the lists last allowed; 0 until the first refresh.
	double m_levelMapGridFinest = 0.0;
	QCheckBox* m_levelMapSnap = nullptr;
	// Display switches, checkable items of the view bar's Show menu.
	QAction* m_levelMapShowThings = nullptr;
	QAction* m_levelMapShowSectors = nullptr;
	QAction* m_levelMapShowGrid = nullptr;
	QAction* m_levelMapShowCoordinates = nullptr;
	QAction* m_levelMapShowBlockGrid = nullptr;
	QAction* m_levelMapShowSoftBounds = nullptr;
	QAction* m_levelMapShowLightRadii = nullptr;
	QAction* m_levelMapShowEntityAngles = nullptr;
	QAction* m_levelMapShowVertices = nullptr;
	QAction* m_levelMapShowLabels = nullptr;
	QAction* m_levelMapShowLinks = nullptr;
	QAction* m_levelMapShowLinkedGroups = nullptr;
	// The toolbar holds the sector switch through this action; only Doom maps
	// have sectors, so it is hidden for the others.
	ElidedLabel* m_levelMapHover = nullptr;
	QLineEdit* m_entityDefinitionPath = nullptr;
	QLabel* m_entityDefinitionSummary = nullptr;
	QFrame* m_entityInspectorHeader = nullptr;
	QLabel* m_entityInspectorSwatch = nullptr;
	QLabel* m_entityInspectorTitle = nullptr;
	QLabel* m_entityInspectorMeta = nullptr;
	QToolButton* m_entityInspectorChangeClass = nullptr;
	QToolButton* m_entityInspectorSelectSame = nullptr;
	QToolButton* m_entityInspectorLinks = nullptr;
	QToolButton* m_entityInspectorQuickSpecial = nullptr;
	QToolButton* m_entityInspectorScriptFlow = nullptr;
	QLineEdit* m_entityInspectorFilter = nullptr;
	QTreeWidget* m_entityInspector = nullptr;
	QWidget* m_entityInspectorAddBar = nullptr;
	QComboBox* m_entityInspectorAddKey = nullptr;
	QComboBox* m_entityInspectorAddValue = nullptr;
	QToolButton* m_entityInspectorAddButton = nullptr;
	QToolButton* m_entityInspectorRemoveButton = nullptr;
	QFrame* m_entityInspectorKeyHelp = nullptr;
	QLabel* m_entityInspectorKeyTitle = nullptr;
	QLabel* m_entityInspectorKeyDesc = nullptr;
	QWidget* m_entityInspectorKeyControls = nullptr;
	bool m_refreshingEntityInspector = false;
	EntityDefinitionCatalogue m_entityDefinitions;
	EntityValidationReport m_entityValidation;
	LevelObjectList* m_levelMapObjects = nullptr;
	bool m_selectMatchingWhenReady = false;
	LevelScenePanel* m_levelScenePanel = nullptr;
	QListWidget* m_levelMapStatistics = nullptr;
	LevelMapClassTable* m_levelMapClassTable = nullptr;
	LevelMapLayerList* m_levelMapLayerList = nullptr;
	LevelMapPropertiesEditor* m_levelMapPropertiesEditor = nullptr;
	LevelMapModsEditor* m_levelMapModsEditor = nullptr;
	QListWidget* m_levelMapView = nullptr;
	QListWidget* m_levelMapValidation = nullptr;
	LevelHealthReport m_levelHealthReport;
	bool m_levelHealthShowIgnored = false;
	int m_levelHealthFilterMode = 0; // 0 All, 1 Errors, 2 Warnings, 3 Fixable
	QToolButton* m_levelHealthFixSelected = nullptr;
	QToolButton* m_levelHealthFixAll = nullptr;
	QToolButton* m_levelHealthIgnore = nullptr;
	QToolButton* m_levelHealthShowIgnoredButton = nullptr;
	QToolButton* m_levelHealthFilterAll = nullptr;
	QToolButton* m_levelHealthFilterErrors = nullptr;
	QToolButton* m_levelHealthFilterWarnings = nullptr;
	QToolButton* m_levelHealthFilterFixable = nullptr;
	QLineEdit* m_levelHealthSearch = nullptr;
	LevelLastOperationCard* m_levelLastOperationCard = nullptr;
	LevelLastOperation m_levelLastOperation;
	std::shared_ptr<LevelMapScriptReport> m_levelMapScriptReport;
	QString m_levelMapScriptReportKey;
	QSplitter* m_levelCentreSplitter = nullptr;
	QWidget* m_levelViewsHost = nullptr;
	LevelScriptWorkbench* m_levelScriptWorkbench = nullptr;
	QToolButton* m_levelMapScriptButton = nullptr;
	QAction* m_levelMapScriptButtonAction = nullptr;
	QVector<int> m_levelScriptPreExpandSizes;
	LevelTextureAuditPanel* m_levelTextureAudit = nullptr;
	DetailDrawer* m_levelMapDrawer = nullptr;
	QAbstractButton* m_levelMapSaveAs = nullptr;
	QAbstractButton* m_levelMapEditProperty = nullptr;
	QAbstractButton* m_levelMapMoveSelection = nullptr;
	QAbstractButton* m_levelMapPlanCompile = nullptr;
	QAbstractButton* m_levelMapCopyCli = nullptr;
	QLineEdit* m_advancedShaderPath = nullptr;
	QLineEdit* m_advancedSpriteName = nullptr;
	QLineEdit* m_advancedSpriteFrames = nullptr;
	QLineEdit* m_advancedSpriteRotations = nullptr;
	QLineEdit* m_advancedAiPrompt = nullptr;
	QLineEdit* m_advancedExtensionRoot = nullptr;
	QComboBox* m_advancedSpriteEngine = nullptr;
	QComboBox* m_advancedAiKind = nullptr;
	LoadingPane* m_advancedStudioState = nullptr;
	QTreeWidget* m_advancedShaderGraph = nullptr;
	MaterialWorkbench* m_materialWorkbench = nullptr;
	FxWorkbench* m_fxWorkbench = nullptr;
	LevelMaterialAnimator* m_levelMaterialAnimator = nullptr;
	QString m_levelMaterialAnimatorKey;
	// refreshLevelBaseReaders(): the loaded set, its key and the key loading.
	MaterialTaskLane* m_levelBaseLane = nullptr;
	QVector<std::shared_ptr<const PackageArchiveReader>> m_levelBaseReaders;
	QString m_levelBaseReadersKey;
	QString m_levelBaseLoadingKey;
	QTabWidget* m_shaderPageTabs = nullptr;
	QListWidget* m_advancedSpriteSequence = nullptr;
	QListWidget* m_advancedCodeTree = nullptr;
	QListWidget* m_advancedAiProposalList = nullptr;
	QListWidget* m_advancedExtensions = nullptr;
	DetailDrawer* m_advancedStudioDrawer = nullptr;
	QAbstractButton* m_advancedShaderInspect = nullptr;
	QAbstractButton* m_advancedSpritePlanButton = nullptr;
	QAbstractButton* m_advancedCodeIndexButton = nullptr;
	QAbstractButton* m_advancedAiCreate = nullptr;
	QAbstractButton* m_advancedExtensionDiscover = nullptr;
	QLineEdit* m_textureFilter = nullptr;
	QToolButton* m_textureTilesButton = nullptr;
	QToolButton* m_textureListButton = nullptr;
	bool m_textureTileMode = true;
	TextureThumbnailCache m_textureThumbnails;
	QHash<QString, QList<QPersistentModelIndex>> m_textureThumbnailItems;
	QSet<QString> m_textureThumbnailWanted, m_textureMetadataKnown;
	// Each listed image's decoder path (see assetDetectionPath), by virtual path.
	QHash<QString, QString> m_textureDecodePaths;
	quint64 m_texturePaletteRevision = 0;
	TexturePreviewWorker* m_texturePreviewWorker = nullptr;
	TexturePreviewWorker* m_textureThumbnailWorker = nullptr;
	TexturePreviewWorker* m_packageTexturePreviewWorker = nullptr;
	PackagePreviewWorker* m_packagePreviewWorker = nullptr;
	QString m_packageMetadataPreviewKey;
	std::shared_ptr<const PackagePreviewResult> m_packageMetadataPreview;
	bool m_packagePreviewCancelled = false;
	QString m_packageTexturePreviewKey;
	std::shared_ptr<const TexturePreviewResult> m_packageTexturePreview;
	QString m_texturePreviewKey;
	IdTechImageDecodeResult m_textureDecoded;
	IdTechPaletteResolution m_textureDecodedPalette;
	QPushButton* m_textureEditSelected = nullptr;
	QToolButton* m_textureCancelPreview = nullptr;
	bool m_texturePreviewPending = false;
	// A package path waiting for its decode before the Texture Editor opens it.
	QString m_pendingTextureEdit;
	bool m_textureThumbnailPending = false;
	bool m_textureThumbnailsPaused = false;
	QString m_textureThumbnailPendingPath;
	QString m_textureThumbnailKey;
	QStringList m_textureThumbnailQueue;
	QTimer* m_textureThumbnailTimer = nullptr;
	QTimer* m_textureDemandTimer = nullptr;
	QListWidget* m_textureEntries = nullptr;
	ImagePreviewView* m_texturePreview = nullptr;
	PaletteSwatchView* m_texturePalette = nullptr;
	QComboBox* m_texturePaletteChoice = nullptr;
	QComboBox* m_textureMipLevel = nullptr;
	QComboBox* m_textureFrame = nullptr;
	QLabel* m_texturePaletteSource = nullptr;
	LoadingPane* m_textureState = nullptr;
	DetailDrawer* m_textureDrawer = nullptr;
	QListWidget* m_modelEntries = nullptr;
	ModelViewport* m_modelViewport = nullptr;
	// Modeller: the Models page's sidebars and joint list (model_page.cpp).
	StudioSidebar* m_modelBrowserSidebar = nullptr;
	StudioSidebar* m_modelInspectorSidebar = nullptr;
	QTreeWidget* m_modelSkeletonTree = nullptr;
	QComboBox* m_modelRenderMode = nullptr;
	QComboBox* m_modelAnimation = nullptr;
	QAbstractButton* m_modelPlayPause = nullptr;
	ElidedLabel* m_modelHover = nullptr;
	ImagePreviewView* m_modelSkinPreview = nullptr;
	ModelAppearance m_modelAppearance;
	QString m_modelAppearanceContext;
	LevelPreviewAssets m_modelAppearanceAssets;
	QFormLayout* m_modelAppearanceForm = nullptr;
	QComboBox* m_modelAppearanceSurface = nullptr;
	QComboBox* m_modelAppearanceSlot = nullptr;
	QComboBox* m_modelAppearanceMdlSkin = nullptr;
	QComboBox* m_modelAppearanceMdlMember = nullptr;
	QPushButton* m_modelAppearanceChoose = nullptr;
	QPushButton* m_modelAppearanceReset = nullptr;
	QPushButton* m_modelAppearanceShowMaterial = nullptr;
	QPlainTextEdit* m_modelAppearanceDetails = nullptr;
	QTreeWidget* m_modelDetails = nullptr;
	ModelMesh m_modelMesh;
	ModelPreviewWorker* m_modelPreview = nullptr;
	QPushButton* m_modelPreviewCancel = nullptr;
	QPushButton* m_modelExport = nullptr;
	bool m_modelExportRunning = false, m_closeAfterModelExport = false;
	std::function<void()> m_cancelModelExport;
	QPointer<ModelDesignDialog> m_modelDesignDialog;
	QPointer<ModelEditorDialog> m_modelEditorDialog;
	QPointer<ModelAssemblyDialog> m_modelAssemblyDialog;
	QPointer<TextureEditorDialog> m_textureEditorDialog;
	QPointer<FontEditorDialog> m_fontEditorDialog;
	QString m_levelPackagePreviewKey;
	LoadingPane* m_modelState = nullptr;
	DetailDrawer* m_modelDrawer = nullptr;
	QListWidget* m_audioEntries = nullptr;
	PackageArchive m_audioArchive;
	QPointer<AudioEditorDialog> m_audioEditorDialog;
	QPointer<AudioSessionDialog> m_audioSessionDialog;
	QPointer<AudioRecoveryDialog> m_audioRecoveryDialog;
	AudioRecoveryDiscovery* m_audioRecoveryDiscovery = nullptr;
	QCheckBox* m_audioRecoveryEnabled = nullptr;
	QCheckBox* m_audioRecoveryNotify = nullptr;
	QString m_audioRecoveryNotice;
	bool m_audioRecoveryDiscoveryStarted = false;
	bool m_audioRecoveryNoticeVisible = false;
	ModelRecoveryDiscovery* m_modelRecoveryDiscovery = nullptr;
	QCheckBox* m_modelRecoveryNotify = nullptr;
	QString m_modelRecoveryNotice;
	bool m_modelRecoveryDiscoveryStarted = false;
	bool m_modelRecoveryNoticeVisible = false;
	int m_modelRecoveryMeshCopies = 0;
	int m_modelRecoveryAssemblyCopies = 0;
	// Opens the Mesh Editor empty, for the recovery chooser.
	bool m_modelEditorBlank = false;
	WaveformView* m_audioWaveform = nullptr;
	QTreeWidget* m_audioDetails = nullptr;
	LoadingPane* m_audioState = nullptr;
	DetailDrawer* m_audioDrawer = nullptr;
	QLabel* m_audioTimeLabel = nullptr;
	QSlider* m_audioVolume = nullptr;
	QSlider* m_audioSeek = nullptr;
	AudioPlayback* m_audioPlayback = nullptr;
	AudioBrowserWorker* m_audioPreviewWorker = nullptr;
	AudioBrowserWorker* m_audioAuditionWorker = nullptr;
	quint64 m_audioRevision = 0, m_audioShownRevision = 0;
	qsizetype m_audioShownIndex = -1;
	bool m_audioPreviewPending = false, m_audioAuditionPending = false;
	// The entry the player holds, the entry on show, and whether it can play.
	QString m_audioPlaybackPath;
	QString m_audioShownPath;
	QString m_audioBrowserKey;
	bool m_audioSelectedPlayable = false;
	bool m_audioSelectedEditable = false;
	qint64 m_audioDurationMs = 0;
	// Requested start position, retained through pause/stop and preparation.
	qint64 m_audioCursorMs = 0;
	QTreeWidget* m_codeTree = nullptr;
	StudioCodeEditor* m_codeEditor = nullptr;
	CodeFindBar* m_codeFindBar = nullptr;
	StudioSyntaxHighlighter* m_codeHighlighter = nullptr;
	// One open file on the Code page: its own document (text, undo history,
	// modified state) and highlighter, and where its caret and view were.
	struct CodeTab {
		QString path;
		QString draftName;
		QString suggestedName;
		QString recoveryId;
		// Stable for this tab's lifetime, including saves and reloads.
		QString searchId;
		QString recoveryStatus;
		QString recoveryError;
		TextFileDocument source;
		QTextDocument* document = nullptr;
		StudioSyntaxHighlighter* highlighter = nullptr;
		bool truncated = false;
		bool packageCopy = false;
		QString packageNote;
		QString packageTooltip;
		// The entry's path inside the package and the package it came from
		// (packageViewKey()), for package copies; empty otherwise.
		QString packageVirtualPath;
		QString packageKey;
		// A language chosen by the user (studioLanguageId), overriding the
		// one the path implies; empty to follow the path.
		QString languageOverride;
		int anchor = 0;
		int position = 0;
		int scroll = 0;
		int horizontalScroll = 0;
	};
	QVector<CodeTab> m_codeTabs;
	QTabBar* m_codeTabBar = nullptr;
	int m_codeTab = -1;
	int m_codeDraftSerial = 0;
	PackageRecoveryWriter* m_packageRecoveryWriter = nullptr;
	QPointer<PackageRecoveryDialog> m_packageRecoveryDialog;
	QTimer* m_packageRecoveryTimer = nullptr;
	QLabel* m_packageRecoveryLabel = nullptr;
	QString m_packageRecoveryId, m_packageRecoveryError;
	QDateTime m_packageRecoverySaved;
	quint64 m_packageRecoveryRevision = 0;
	bool m_packageRecoveryClosing = false;
	CodeRecoveryWriter* m_codeRecoveryWriter = nullptr;
	bool m_codeRecoveryClosing = false;
	// What the editor shows with no file open; the shell owns it, so swapping
	// a tab's document in never deletes it.
	QTextDocument* m_codeEmptyDocument = nullptr;
	StudioSyntaxHighlighter* m_codeEmptyHighlighter = nullptr;
	ElidedLabel* m_codeStatus = nullptr;
	QLineEdit* m_codeFind = nullptr;
	QLineEdit* m_codeReplace = nullptr;
	QListWidget* m_codeDiagnostics = nullptr;
	QString m_levelMapViewportKey;
	QString m_levelMapViewportSourceKey;
	// What refreshLevelMapWorkbench() worked out for the document it is
	// showing, lent to the refreshes it calls for as long as it runs, so the
	// map's objects and surfaces are walked once per refresh rather than once
	// per panel. Used only while the document still carries these revisions.
	struct LevelRefreshShared {
		const LevelSceneSelectionContext* sceneContext = nullptr;
		const QVector<LevelMapTextureUse>* textureUses = nullptr;
		quint64 revision = 0;
		quint64 historyRevision = 0;
	};
	LevelRefreshShared m_levelRefreshShared;
	[[nodiscard]] bool levelRefreshSharedCurrent() const
	{
		return m_levelRefreshShared.revision == m_levelMapDocument.revision
			&& m_levelRefreshShared.historyRevision == m_levelMapDocument.historyRevision;
	}
	bool m_syncingLevelMapSelection = false;
	// The status message last shown about the Levels selection ("7 objects
	// selected."). It is taken down when the selection changes, so the bar
	// never reports a selection that is gone.
	QString m_levelSelectionMessage;
	void showLevelSelectionMessage(const QString& message);
	QString m_codeFilePath;
	// External change detection for everything the shell holds open. The
	// watcher does no work of its own: this timer drives poll(), which is
	// the authoritative check.
	DocumentWatcher m_documentWatcher;
	QTimer* m_documentWatchTimer = nullptr;
	// Every manifest write the studio makes goes through here, so the watcher
	// adopts the new bytes instead of reporting the save as an outside edit.
	bool saveOwnProjectManifest(const ProjectManifest& manifest, QString* error = nullptr);
	// The session as last written to settings. Recording starts with
	// beginSession(), so a self-test or a snapshot run never overwrites it.
	QString m_workspaceDocumentPath;
	QByteArray m_workspaceRevision;
	QJsonObject m_workspaceExtensions;
	StudioSession m_recordedSession;
	bool m_recordingSession = false;
	// The crash notice offers the last session back: until it is answered the
	// record keeps that session, so a second crash or a close cannot lose it.
	bool m_sessionOfferPending = false;
	// Another studio was running at start and owns the recorded session; this
	// one neither reopens nor records it until that one has closed.
	bool m_secondaryInstance = false;
	NoticeBar* m_noticeBar = nullptr;
	// Fades a newly chosen page in over the page stack.
	PageTransition* m_pageTransition = nullptr;
	// Paths the user has told us to stop asking about for the current load.
	// Outside changes the user chose not to take, by path, as the file looked
	// then: that change is never asked about twice, but a later one is.
	QHash<QString, DocumentFingerprint> m_ignoredExternalChanges;
	bool m_codeDirty = false;
	QLineEdit* m_packageFilter = nullptr;
	QWidget* m_packageBreadcrumb = nullptr;
	QToolButton* m_packageBack = nullptr;
	QToolButton* m_packageForward = nullptr;
	QToolButton* m_packageUp = nullptr;
	QString m_packageBrowseFolder;
	QString m_packageBrowseSource;
	QStringList m_packageFolderHistory;
	int m_packageFolderHistoryIndex = -1;
	LoadingPane* m_packageState = nullptr;
	QListWidget* m_packageComposition = nullptr;
	CompositionChart* m_packageCompositionChart = nullptr;
	PackageStagingView* m_packageStagingSummary = nullptr;
	QAbstractButton* m_packageUndo = nullptr;
	QAbstractButton* m_packageRedo = nullptr;
	QAbstractButton* m_packageDraftSave = nullptr;
	PackageFolderView* m_packageTree = nullptr;
	QAction* m_packageFolderRename = nullptr;
	QAction* m_packageFolderDelete = nullptr;
	PackageEntryView* m_packageEntries = nullptr;
	DetailDrawer* m_packageDrawer = nullptr;
	ImagePreviewView* m_packageImagePreview = nullptr;
	QStackedWidget* m_packagePreviewStack = nullptr;
	QPlainTextEdit* m_packageTextPreview = nullptr;
	QLabel* m_packagePreviewNote = nullptr;
	QLabel* m_packagePreviewStatus = nullptr;
	QProgressBar* m_packagePreviewProgress = nullptr;
	QPushButton* m_packagePreviewCancel = nullptr;
	QAbstractButton* m_packageNew = nullptr;
	QAbstractButton* m_packageCreateDirectory = nullptr;
	QAbstractButton* m_packageWadGroups = nullptr;
	QAbstractButton* m_packageStageAdd = nullptr;
	QAbstractButton* m_packageStageReplace = nullptr;
	QAbstractButton* m_packageStageRename = nullptr;
	QAbstractButton* m_packageStageDelete = nullptr;
	QAbstractButton* m_packageStageSaveAs = nullptr;
	QAbstractButton* m_packageCompare = nullptr;
	QAbstractButton* m_packageValidate = nullptr;
	QAbstractButton* m_packageReview = nullptr;
	QPointer<QDialog> m_packageCompareDialog;
	QPointer<QDialog> m_packageValidationDialog;
	QPointer<QDialog> m_packageSaveDialog;
	bool m_packageSaveRunning = false;
	bool m_packageReadRunning = false;
	QString m_packageCompareTaskId;
	QString m_packageValidationTaskId;
	QString m_packageSaveTaskId;
	QComboBox* m_packageCompression = nullptr;
	QAction* m_packageWriteManifest = nullptr;
	QAbstractButton* m_packageExtractSelected = nullptr;
	QAbstractButton* m_packageExtractAll = nullptr;
	QAbstractButton* m_packageExtractCancel = nullptr;
	QAbstractButton* m_importDetectedInstall = nullptr;
	QCheckBox* m_installTestMaps = nullptr;
	QAbstractButton* m_revealWorkspacePath = nullptr;
	QAbstractButton* m_copyWorkspaceVirtualPath = nullptr;
	QListWidget* m_compilerPipeline = nullptr;
	QComboBox* m_buildPipelineChoice = nullptr;
	QLineEdit* m_buildPipelineInput = nullptr;
	QListWidget* m_buildPipelineStages = nullptr;
	PipelineChart* m_buildPipelineChart = nullptr;
	LoadingPane* m_buildPipelineState = nullptr;
	DetailDrawer* m_buildPipelineDrawer = nullptr;
	QAbstractButton* m_buildPipelineRun = nullptr;
	QAbstractButton* m_buildPipelineCancel = nullptr;
	QAbstractButton* m_buildPipelineCopy = nullptr;
	QAbstractButton* m_buildInspectArtifacts = nullptr;
	QComboBox* m_launchProfileChoice = nullptr;
	QLineEdit* m_launchMapName = nullptr;
	QLineEdit* m_launchGameDirectory = nullptr;
	// Extra engine arguments, kept per installation like the game folder.
	QLineEdit* m_launchExtraArguments = nullptr;
	// The newest saved compiler run of the open map (Re-run Last Compile), and
	// what it was looked up for: the map, the project and the run count.
	QString m_lastCompileManifestPath;
	QString m_lastCompileManifestKey;
	int m_compilerRunsFinished = 0;
	QCheckBox* m_launchDeploy = nullptr;
	QAbstractButton* m_buildAndLaunch = nullptr;
	// Set by Build and Launch; the finished build then starts the launch.
	bool m_launchAfterBuild = false;
	// The leak point file drawn over the open map; empty when none is.
	QString m_leakTrailPath;
	// The class last added from the Levels surface, offered first next time.
	QString m_lastAddedEntityClass;
	QString m_lastTiedEntityClass;
	// With no project definitions, the open map's game's built-in classes
	// stand in (core/entity_builtin_catalogue.h); these say which.
	bool m_entityDefinitionsBuiltin = false;
	QString m_entityDefinitionsBuiltinGame;
	// Active level game pack & stacked mod packs (core/level_game_packs.h).
	bool m_levelPackAutoDetect = true;
	bool m_updatingLevelPackControls = false;
	QString m_levelGamePackId;
	QStringList m_levelModPackIds;
	QString m_levelPackDetectionReason;
	QString m_levelPackResolvedKey;
	QVector<LevelGamePack> m_customLevelGamePacks;
	QVector<LevelModPack> m_customLevelModPacks;
	LevelResolvedPack m_activeLevelPack;
	QAbstractButton* m_levelCameraPlace = nullptr;
	QDoubleSpinBox* m_levelCameraClearance = nullptr;
	// Textures surface: show only the textures the open map uses.
	QCheckBox* m_textureInMapOnly = nullptr;
	QWidget* m_levelsRecentBox = nullptr;
	QListWidget* m_levelsRecentMaps = nullptr;
	QuickOpenDialog* m_symbolPicker = nullptr;
	QListWidget* m_levelMapHistory = nullptr;
	int m_lastAddedThingType = 0;
	QString m_lastAppliedTexture;
	QWidget* m_levelMaterialTools = nullptr;
	LevelSurfaceTools* m_levelSurfaceTools = nullptr;
	LevelSurfaceWorker* m_levelSurfaceWorker = nullptr;
	std::shared_ptr<LevelSurfaceStrokeState> m_levelSurfaceStroke;
	LevelPreviewWorker* m_levelSurfaceStrokePreview = nullptr;
	QTimer* m_levelSurfaceDebounce = nullptr;
	QVector<LevelSurfaceRequest> m_levelSurfacePending;
	QVector<LevelSurfaceFace> m_levelSurfaceFaces;
	QVector<int> m_levelSurfacePatches;
	// The pending burst's targets came from levelSurfaceQueueTargets(true).
	bool m_levelSurfaceCameraTargets = false;
	QHash<QString, QSize> m_levelSurfaceSizes;
	std::function<bool()> m_levelSurfaceCurrent;
	quint64 m_levelSurfaceToken = 0;
	bool m_levelSurfacePublishing = false;
	bool m_levelSurfacePasting = false;
	bool m_levelSurfaceResetting = false;
	LevelSurfaceClipboard m_levelSurfaceClipboard;
	std::shared_ptr<const PackageArchiveReader> m_levelSurfaceClipboardArchive;
	std::shared_ptr<const PackageStagingModel> m_levelSurfaceClipboardStaging;
	QString m_levelSurfaceClipboardPalette;
	QString m_levelSurfaceClipboardEngineFamily;
	LevelMapFormat m_levelSurfaceClipboardFormat = LevelMapFormat::Unknown;
	QComboBox* m_levelMaterialPicker = nullptr;
	QComboBox* m_levelMaterialTool = nullptr;
	QWidget* m_levelBrushTools = nullptr;
	QComboBox* m_levelBrushPlane = nullptr;
	QComboBox* m_levelBrushDirection = nullptr;
	QDoubleSpinBox* m_levelBrushBase = nullptr;
	QDoubleSpinBox* m_levelBrushDepth = nullptr;
	quint64 m_levelBrushWorkSerial = 0;
	QVector<LevelMapSelectionRef> m_levelBrushWorkSelection;
	ElidedLabel* m_levelMaterialPaintStatus = nullptr;
	QLineEdit* m_levelMaterialTargetInput = nullptr;
	QToolButton* m_levelMaterialStrokeCancel = nullptr;
	QString m_levelPaintMaterial, m_levelStrokeMaterial;
	quint64 m_levelPaintContextSerial = 0, m_levelStrokeSerial = 0, m_levelStrokeRevision = 0;
	bool m_levelMaterialStroke = false;
	QSet<LevelMaterialTarget> m_levelStrokeTargets;
	QVector<int> m_levelStrokeTriangles;
	QVector<LevelMaterialTarget> m_levelPreviewMaterialTargets;
	QHash<LevelMaterialTarget, QVector<int>> m_levelMaterialTriangles;
	// Textures applied to the map this session, newest first, which lead the
	// Levels Textures tab.
	QStringList m_recentMapTextures;
	QListWidget* m_levelMapTextures = nullptr;
	QLineEdit* m_levelMapTextureFilter = nullptr;
	// The 3D camera and the 2D view side by side; a layout shows one or both.
	QSplitter* m_levelMapViews = nullptr;
	QSplitter* m_levelMapUpperViews = nullptr;
	QSplitter* m_levelMapLowerViews = nullptr;
	QVector<MapViewport*> m_levelPlanViews;
	LevelViewLayout m_levelViewLayout = LevelViewLayout::Single2D;
	bool m_applyingLevelViewLayout = false;
	bool m_applyingLevelViewNavigation = false;
	// Temporary expansion keeps the ordinary layout and its splitter state.
	struct LevelViewMaximizeState {
		QWidget* view = nullptr;
		QList<QWidget*> visible;
		QByteArray root, upper, lower;
	};
	LevelViewMaximizeState m_levelMaximized;
	QWidget* m_levelLastFocusedView = nullptr;
	LevelViewLinks m_levelViewLinks;
	LevelPlanPanes m_levelPlanPanes;
	QToolButton* m_levelViewLayoutButton = nullptr;
	QToolButton* m_levelBookmarksButton = nullptr;
	LevelViewBookmarks m_levelBookmarks;
	QString m_levelBookmarkStore;
	QString m_levelBookmarkError;
	QString m_levelBookmarkCursor;
	QByteArray m_levelBookmarkRevision;
	quint64 m_levelBookmarkLoadSerial = 0;
	quint64 m_levelBookmarkGeneration = 0;
	bool m_levelBookmarkLayout = false;
	bool m_levelBookmarkCameraPending = false;
	CameraViewState m_levelBookmarkCamera;
	// The chosen editor profile's level controls (core/level_editor_controls.h).
	LevelEditorControls m_levelControls;
	QString m_levelControlsProfileName;
	bool m_levelControlsApplied = false;
	QString m_levelControlsProfileId;
	QToolButton* m_levelControlsButton = nullptr;
	QDialog* m_levelControlsDialog = nullptr;
	QPointer<LevelSweepDialog> m_levelSweepDialog;
	QPointer<LevelSweepGizmo> m_levelSweepGizmo;
	QString m_lastDrawnBrushTexture;
	ModelViewport* m_levelMap3D = nullptr;
	QToolButton* m_levelMap3DButton = nullptr;
	// Which map the 3D preview last showed, so an edit keeps its camera and
	// another map is framed afresh.
	QString m_levelMap3DSource;
	LevelPreviewWorker* m_levelPreviewWorker = nullptr;
	QWidget* m_levelPreviewStatus = nullptr;
	QLabel* m_levelPreviewLabel = nullptr;
	// The camera speed held keys fly and drive at (level_camera_drive_actions.cpp).
	QLabel* m_levelCameraSpeedLabel = nullptr;
	QProgressBar* m_levelPreviewProgress = nullptr;
	QToolButton* m_levelPreviewCancel = nullptr;
	// The map.previewTextures command, also behind the status strip's box.
	QAction* m_levelPreviewTextured = nullptr;
	LevelCameraRenderState m_levelCameraRender;
	LevelCameraShadingState m_levelCameraShading;
	LevelCameraFarClipState m_levelCameraFarClip;
	LevelPreviewAssets m_levelPreviewAssets;
	QString m_levelPreviewRequestKey;
	quint64 m_levelPreviewReload = 0;
	// Which object each triangle of the 3D preview came from.
	QVector<LevelMapSelectionRef> m_levelMap3DOwners;
	QVector<int> m_levelMap3DFaces;
	QTreeWidget* m_levelMapPalette = nullptr;
	QLineEdit* m_levelMapPaletteFilter = nullptr;
	// What the palette was last filled for, so it is refilled only when that
	// changes.
	QString m_levelMapPaletteKey;
	// A record field the Inspector should open to on its next rebuild, as
	// "face:<brush>:<face>" after a face is picked in the 3D preview.
	QString m_inspectorFocus;
	QWidget* m_levelMapInspectorPanel = nullptr;
	// The installation whose remembered game folder the launch form shows.
	QString m_launchGameDirectoryInstallation;
	QAbstractButton* m_launchGame = nullptr;
	QTreeWidget* m_launchSummary = nullptr;
	QAbstractButton* m_launchCopyCommand = nullptr;
	// The command line the launch preview planned, for Copy Command Line.
	QString m_launchPreviewCommandLine;
	QAbstractButton* m_compilerRunSelected = nullptr;
	QAbstractButton* m_compilerCopyCli = nullptr;
	QAbstractButton* m_compilerCopyManifest = nullptr;
	QTreeWidget* m_compilerTools = nullptr;
	QAbstractButton* m_compilerLocate = nullptr;
	QAbstractButton* m_compilerUseAutomatic = nullptr;
	QAbstractButton* m_buildUseOpenMap = nullptr;
	QAbstractButton* m_buildRevealOutput = nullptr;
	QAbstractButton* m_buildAddToPackage = nullptr;
	QTabWidget* m_buildResultTabs = nullptr;
	QListWidget* m_buildProblems = nullptr;
	// Whether the Problems list shows a finished run of the chosen pipeline
	// and input, rather than the note that one appears there after a run.
	bool m_buildProblemsShowRun = false;
	// Counts finished builds, so the Problems list, rebuilt each time the
	// Build page is shown, keeps its current row while it shows the same run.
	int m_buildRunSerial = 0;
	int m_buildProblemsSerial = -1;
	// True until the user picks a build input of their own; while it is true
	// the input follows the map open in Levels.
	bool m_buildInputFollowsMap = true;
	std::shared_ptr<const LevelBuildWorkspace> m_levelBuildWorkspace;
	QLabel* m_setupStatus = nullptr;
	QLabel* m_setupStep = nullptr;
	QLabel* m_setupNextAction = nullptr;
	QProgressBar* m_setupProgress = nullptr;
	QListWidget* m_setupSummary = nullptr;
	QAbstractButton* m_setupStartResume = nullptr;
	QAbstractButton* m_setupNext = nullptr;
	QAbstractButton* m_setupSkip = nullptr;
	QAbstractButton* m_setupComplete = nullptr;
	QAbstractButton* m_setupReset = nullptr;
	QLabel* m_activitySummary = nullptr;
	LoadingPane* m_activityState = nullptr;
	QListWidget* m_activityTasks = nullptr;
	DetailDrawer* m_activityDrawer = nullptr;
	QAbstractButton* m_activityCancel = nullptr;
	QAbstractButton* m_activityClearFinished = nullptr;
	QComboBox* m_localeCombo = nullptr;
	QComboBox* m_themeCombo = nullptr;
	QComboBox* m_textScaleCombo = nullptr;
	QComboBox* m_densityCombo = nullptr;
	QComboBox* m_editorProfileCombo = nullptr;
	QComboBox* m_aiReasoningConnectorCombo = nullptr;
	QComboBox* m_aiCodingConnectorCombo = nullptr;
	QComboBox* m_aiVisionConnectorCombo = nullptr;
	QComboBox* m_aiImageConnectorCombo = nullptr;
	QComboBox* m_aiAudioConnectorCombo = nullptr;
	QComboBox* m_aiVoiceConnectorCombo = nullptr;
	QComboBox* m_aiThreeDConnectorCombo = nullptr;
	QComboBox* m_aiEmbeddingsConnectorCombo = nullptr;
	QComboBox* m_aiLocalConnectorCombo = nullptr;
	QCheckBox* m_reducedMotion = nullptr;
	QCheckBox* m_restoreSession = nullptr;
	QCheckBox* m_crashReports = nullptr;
	QComboBox* m_rendererCombo = nullptr;
	QLabel* m_rendererStatus = nullptr;
	QPushButton* m_rendererCheck = nullptr;
	bool m_rendererCheckRunning = false;
	// A worker is finding which renderer the choice resolves to.
	bool m_rendererResolveRunning = false;
	// The last check's test image by renderer id: empty when it was right,
	// else why not. Renderers the check could not start are absent.
	QHash<QString, QString> m_rendererTestOutcomes;
	QToolButton* m_codeZoomReadout = nullptr;
	QListWidget* m_codeOutline = nullptr;
	QWidget* m_codeBreadcrumb = nullptr;
	// The open file's problem count beside the readout; a click goes to the
	// next one, as F8 does.
	QToolButton* m_codeProblems = nullptr;
	// The file and symbol the breadcrumb shows, so a caret move that stays in
	// one symbol leaves it be.
	QString m_codeBreadcrumbKey;
	QLineEdit* m_codeOutlineFilter = nullptr;
	QTimer* m_codeOutlineTimer = nullptr;
	// The project's symbols for Go to Definition, gathered once per project
	// root and again after a save; the open file's come from its text.
	CodeWorkspaceIndex m_definitionIndex;
	bool m_definitionIndexValid = false;
	CodeIndexWorker* m_codeIndexWorker = nullptr;
	QWidget* m_codeIndexPanel = nullptr;
	QLabel* m_codeIndexStatus = nullptr;
	QLineEdit* m_codeIndexFilter = nullptr;
	QProgressBar* m_codeIndexProgress = nullptr;
	QPushButton* m_codeIndexCancel = nullptr;
	QTimer* m_codeIndexRefreshTimer = nullptr;
	QString m_codeIndexActivityId;
	bool m_codeIndexRequested = false;
	QPointer<QTextDocument> m_pendingDefinitionDocument;
	int m_pendingDefinitionRevision = -1;
	int m_pendingDefinitionPosition = -1;
	QVector<CodeSymbol> m_definitionMatches;
	QuickOpenDialog* m_definitionPicker = nullptr;
	// Create <class> commands registered now, and what they were made from.
	QStringList m_levelEntityCreateCommandIds;
	QString m_levelEntityCreateKey;
	// The enabling state last applied to them: -1 until the first refresh.
	int m_levelEntityCreateState = -1;
	QuickOpenDialog* m_levelEntityCreatePicker = nullptr;
	// The pointer placement when the picker opened, since the picker takes
	// the pointer off the view.
	std::shared_ptr<LevelPastePlacement> m_levelEntityCreatePickerPlacement;
	// Where the user was: a page, and on it the open file and caret (Code),
	// the selection while the map is unchanged (Levels), or the current row
	// (Textures, Models, Audio).
	struct StudioPlace {
		StudioMode mode = StudioMode::Workspace;
		QString path;
		int line = 0;
		int column = 0;
		QVector<LevelMapSelectionRef> selection;
		quint64 revision = 0;
		// Which load of the map it was: maps of one WAD share its path, and a
		// reload starts the revision over.
		quint64 load = 0;
		QString entry;
		QPointer<QWidget> assetPage;
	};
	[[nodiscard]] StudioPlace currentPlace() const;
	[[nodiscard]] bool samePlace(const StudioPlace& first, const StudioPlace& second) const;
	// Goes back to `place`; false when it has gone, as a deleted file has.
	bool restorePlace(const StudioPlace& place);
	// Takes the nearest place off `from` that still exists and goes there,
	// leaving the place it came from on `to`.
	bool stepToPlace(QVector<StudioPlace>* from, QVector<StudioPlace>* to);
	// "Levels", or "place_sample.qc, line 12" on Code: what a place is called
	// on the toolbar's arrows and in the status bar.
	[[nodiscard]] QString placeName(const StudioPlace& place) const;
	// The toolbar's arrows are enabled while there is somewhere to go, and
	// their tips say where.
	void refreshPlaceButtons();
	QVector<StudioPlace> m_backPlaces;
	QVector<StudioPlace> m_forwardPlaces;
	// Counts map loads and closes, for StudioPlace::load.
	quint64 m_levelMapLoadSerial = 0;
	bool m_levelMapLoadRunning = false;
	std::shared_ptr<MapBrushGeometryCache> m_levelPreparedBrushGeometry;
	QToolButton* m_navigateBackButton = nullptr;
	QToolButton* m_navigateForwardButton = nullptr;
	// Set while a place is being gone back to, or a session reopened, so the
	// moves that makes are not remembered as the user's.
	bool m_restoringPlace = false;
	// Find in Project's matches, apart from the open file's problems, so
	// opening a match does not replace the list it came from.
	QListWidget* m_codeSearchResults = nullptr;
	ProjectSearchPanel* m_codeSearchPanel = nullptr;
	CodeLanguagePanel* m_codeLanguagePanel = nullptr;
	QString m_codeLanguageActivityId;
	quint64 m_codeLanguageEpoch = 0;
	int m_codeCompletionRequest = -1;
	CodeQuickInfoPanel* m_codeQuickInfo = nullptr;
	CodeSignaturePanel* m_codeSignature = nullptr;
	QTimer* m_codeSignatureTimer = nullptr;
	QPointer<QTextDocument> m_codeSignatureDocument;
	QString m_codeSignaturePath, m_codeSignatureTrigger;
	int m_codeSignatureRequest = -1, m_codeSignatureTriggerKind = 1;
	quint64 m_codeSignatureToken = 0;
	bool m_codeSignatureActive = false, m_codeSignatureRetrigger = false;
	int m_codeQuickInfoRequest = -1;
	quint64 m_codeQuickInfoToken = 0;
	bool m_codeQuickInfoPersistent = false;
	QProgressDialog* m_codeFormattingProgress = nullptr;
	QString m_codeFormattingActivityId;
	int m_codeFormattingRequest = -1;
	quint64 m_codeFormattingToken = 0;
	QString m_codeSearchActivityId;
	bool m_codeProjectReplaceRunning = false;
	bool m_codeSaveRunning = false;
	QTabWidget* m_codeOutputTabs = nullptr;
	LevelMapDoorOptions m_levelMapDoorOptions;
	QCheckBox* m_textToSpeech = nullptr;
	QComboBox* m_regionCombo = nullptr;
	QLabel* m_regionSample = nullptr;
	NoticeBar* m_languageRestartNotice = nullptr;
	QComboBox* m_fontCombo = nullptr;
	QCheckBox* m_wideTextSpacing = nullptr;
	QComboBox* m_colorVisionCombo = nullptr;
	QCheckBox* m_reducedSaturation = nullptr;
	QCheckBox* m_thickFocusIndicator = nullptr;
	QCheckBox* m_thickTextCursor = nullptr;
	QCheckBox* m_steadyTextCursor = nullptr;
	QComboBox* m_messageDurationCombo = nullptr;
	QCheckBox* m_visualAlerts = nullptr;
	QCheckBox* m_soundCues = nullptr;
	QSlider* m_soundCueVolume = nullptr;
	QAbstractButton* m_soundCueTest = nullptr;
	QCheckBox* m_screenReaderAnnouncements = nullptr;
	QHash<QString, QCheckBox*> m_speechEventBoxes;
	QComboBox* m_speechVoiceCombo = nullptr;
	QSlider* m_speechRate = nullptr;
	QSlider* m_speechPitch = nullptr;
	QSlider* m_speechVolume = nullptr;
	QAbstractButton* m_speechTest = nullptr;
	QLabel* m_speechStatus = nullptr;
	QAbstractButton* m_setupOpenStep = nullptr;
	// Created on first use: starting a speech engine is not free, and many
	// sessions never speak.
	std::unique_ptr<StudioSpeech> m_speech;
	// Created on first use too: it opens a media player.
	StudioSoundCues* m_soundCuePlayer = nullptr;
	// Tasks whose outcome was spoken, announced, or flashed already.
	QSet<QString> m_reportedTaskOutcomes;
	// The recent activity as the settings hold it, read once and kept here;
	// the tasks finished since are written by m_recentActivityTimer.
	QVector<RecentActivityTask> m_recentActivity;
	QVector<RecentActivityTask> m_recentActivityUnsaved;
	bool m_recentActivityLoaded = false;
	QTimer* m_recentActivityTimer = nullptr;
	// Streamed log lines waiting for one refresh of the task details.
	QTimer* m_activityDetailsTimer = nullptr;
	QSet<QString> m_activityDetailsPending;
	// Each running task's lines from its worker thread, waiting for the next
	// batch (queueActivityLogLine()).
	QHash<QString, std::shared_ptr<OperationLogBuffer>> m_activityLogBuffers;
	// The task and section the details last opened on: a refresh of the same
	// task leaves the reader on the section they chose.
	QString m_activityDetailsShown;
	// The selected task's log as shown, so a longer log formats its new lines only.
	QString m_activityLogTaskId;
	// Entries of the whole log already in the text, and how many of the
	// oldest the task had let go when the text was started.
	qint64 m_activityLogEntries = 0;
	qint64 m_activityLogDropped = 0;
	QString m_activityLogText;
	// Visible work in the status bar (see refreshWorkIndicator()): a ring
	// beside the Activity button, shown while anything is busy. Its own
	// repaint costs nothing else a layout; an icon swapped every tick would
	// relayout the whole window.
	BusyIndicator* m_workIndicator = nullptr;
	QString m_activityToggleToolTip;
	QHash<QString, int> m_activityWorkTokens;
	UiResponsivenessMonitor* m_responsiveness = nullptr;
	qint64 m_lastStallRecordMs = 0;
	// Off until the window has settled after start, so start-up's own tasks
	// are not read out.
	bool m_accessibilityAnnouncementsReady = false;
	QTimer* m_statusAnnouncementTimer = nullptr;
	QString m_pendingStatusAnnouncement;
	QString m_lastStatusAnnouncement;
	MessageDuration m_messageDuration = MessageDuration::Standard;
	bool m_restartPending = false;
	QCheckBox* m_aiFreeMode = nullptr;
	QCheckBox* m_aiCloudConnectors = nullptr;
	QCheckBox* m_aiAgenticWorkflows = nullptr;
	QString m_setupActivityId;
	QString m_settingsActivityId;
	QString m_packageActivityId;
	QString m_compilerRunActivityId;
	QString m_buildPipelineActivityId;
	QThread* m_compilerRunThread = nullptr;
	QThread* m_buildPipelineThread = nullptr;
	QVector<GameInstallationDetectionCandidate> m_detectedInstallationCandidates;
	// The Detect Game Installations scan while it runs: its worker, its
	// Activity task, the flag its Cancel sets, and the button it disables.
	QPointer<QThread> m_installationDetectThread;
	QString m_installationDetectTaskId;
	std::shared_ptr<std::atomic_bool> m_installationDetectCancel;
	QPointer<QPushButton> m_detectInstallsButton;
	IdTechPaletteResolution m_paletteResolution;
	bool m_paletteResolutionValid = false;
	std::atomic_bool m_packageExtractionCancelRequested {false};
	// Extraction pumps the event loop so its Cancel button stays clickable;
	// while it runs, anything that would replace or close the archive waits.
	bool m_packageExtractionRunning = false;
	QString m_packageExtractionTaskId;
	bool m_statusChipRefreshScheduled = false;
	// Since the chips were last brought up to date; refreshes that follow at
	// once wait for a quarter of a second to pass.
	QElapsedTimer m_statusChipRefreshClock;
	// projectCompilerRegistry()'s answer, the options it was found with, and when.
	mutable CompilerRegistrySummary m_compilerRegistry;
	mutable QString m_compilerRegistryKey;
	mutable QElapsedTimer m_compilerRegistryAge;
	// The window is closing once the compile or build it was asked to stop
	// has stopped (see closeEvent()).
	bool m_closeAfterBuild = false;
	// The last pipeline run, kept so its per-stage results survive the next
	// refresh of the Build page while the same pipeline and input are shown.
	BuildPipelineResult m_lastBuildResult;
	QString m_lastBuildKey;
	bool m_themeRefreshScheduled = false;
	bool m_workspaceSearchScheduled = false;
	bool m_buildingUi = false;
	std::atomic_bool m_compilerRunCancelRequested = false;
	std::atomic_bool m_buildPipelineCancelRequested = false;

	// Code IDE round (2026-11-25). Each lane adds its declarations inside its
	// own block, so concurrent edits never share an anchor.
	// Code IDE round: highlight lane
	// end highlight lane
	// Code IDE round: editor lane
	// Line, text, bracket, selection and view commands for the code editor
	// (app/code_edit_commands.cpp).
	void registerCodeEditCommands();
	// Gives the Code page's editor and find bar the saved typing aids, view
	// options and find options, and saves them again as they change.
	void configureCodeEditing();
	// end editor lane
	// Code IDE round: analysis lane
	// The Problems tab (app/code_problems_actions.cpp): the open file's text
	// checks, the last build's findings for it and a language server's; or,
	// for the project, every indexed file's, with open tabs' current text in
	// place of their saved files.
	enum class CodeProblemsScope { File, Project };
	QWidget* buildCodeProblemsPanel();
	void setCodeProblemsScope(CodeProblemsScope scope);
	// The editor's checks of an open tab's current text, read again only after
	// it changes; empty for a draft or a tab too large for live analysis.
	[[nodiscard]] QVector<CodeDiagnostic> codeLiveProblems(int tab);
	// Rows and marks for the last build's findings in the open file.
	void appendCodeBuildProblems(QVector<StudioDiagnosticMarker>* markers);
	// Rows for the other files' problems, in the Project scope.
	void appendCodeProjectProblems();
	void activateCodeProblem(QListWidgetItem* item);
	void showCodeProblemMenu(const QPoint& position);
	void askAssistantAboutCodeProblem(QListWidgetItem* item);
	// What the editor underlines at a document position, for its hover.
	[[nodiscard]] QString codeProblemAt(int offset) const;
	// The project index changed: a Project list follows it.
	void codeIndexProblemsChanged();
	struct CodeProblemCache {
		QPointer<QTextDocument> document;
		quint64 serial = 0;
		int revision = -1;
		QString path;
		QVector<CodeDiagnostic> findings;
	};
	// By tab searchId.
	QHash<QString, CodeProblemCache> m_codeProblemCache;
	CodeProblemsScope m_codeProblemsScope = CodeProblemsScope::File;
	QToolButton* m_codeProblemsFileScope = nullptr;
	QToolButton* m_codeProblemsProjectScope = nullptr;
	// Waits for an index the Project scope asked for.
	QTimer* m_codeProblemsIndexWait = nullptr;
	struct CodeProblemMark {
		int line = 0;
		int column = 0;
		int length = 0;
		QString message;
	};
	// The marks underlined in the open file, and the document they are for.
	QVector<CodeProblemMark> m_codeProblemMarks;
	QPointer<QTextDocument> m_codeProblemMarksDocument;
	// end analysis lane
	// Code IDE round: intelligence lane
	// Go to Project Symbol, all definitions, and the language server's
	// connect, disconnect and restart commands (code_index_actions.cpp).
	void registerCodeIntelligenceCommands();
	// A Code tab's text changed (typing, undo, reload): language requests are
	// retired and the server synchronized after a pause. The project index is
	// kept; the tab's own symbols are read again when next asked for.
	void codeSourceChanged(QTextDocument* document, int position, int removed, int added);
	// Bumped by every change to a tab's text; caches compare it, since a
	// document's revision() can repeat after Undo.
	[[nodiscard]] quint64 codeTextSerial(const QTextDocument* document) const;
	// The symbols of an open tab's current text, read again only after it
	// changes; empty for a tab too large for live analysis.
	[[nodiscard]] QVector<CodeSymbol> codeLiveSymbols(int tab);
	// The project index with each open tab's current symbols in place of
	// those read from its saved file: what completion, Go to Definition, the
	// Index panel and Go to Project Symbol read.
	[[nodiscard]] QVector<CodeSymbol> codeProjectSymbols();
	// Go to Definition from the built-in index; `note` opens the status
	// message (a language server that found nothing, say). With `all`, every
	// definition is listed in the picker instead of the best one opened.
	void goToIndexedDefinition(const QString& word, const QString& note = {}, bool all = false);
	void showAllCodeDefinitions();
	void showProjectSymbolPicker();
	// A refresh of the index from disk, without an Activity task (save,
	// watcher, Refresh Tree); the current index stays usable meanwhile.
	void refreshDefinitionIndexQuietly();
	// Ends a running Index Code Activity task that will not finish.
	void retireCodeIndexTask(const QString& reason);
	// Empties the index for a new root, without telling the language server.
	void clearDefinitionIndex();
	// The built-in Find All References: a whole-word search of the language's
	// files under Search Results.
	void findCodeTextReferences(const QString& word);
	// Parameter hints shown from the index rather than a server.
	bool m_codeSignatureBuiltIn = false;
	// Problems follows the current file's server diagnostics, at most once
	// per event-loop pass, however many documents the server reports on.
	void scheduleCodeLanguageDiagnosticsRefresh();
	// Quick Info, parameter hints and rename from the built-in index, for
	// files no language server shares.
	bool showBuiltInCodeQuickInfo(int offset, bool persistent, const QPoint& globalPosition);
	bool showBuiltInParameterHints(int triggerKind);
	void renameCodeSymbolFromIndex();
	// The definitions of `word` (this file's, then the project's), best first.
	[[nodiscard]] QVector<CodeSymbol> codeDefinitionsOf(const QString& word);
	// Suffixes of the open file's language family ("qc", "qh"), for built-in
	// references and rename; empty for plain text.
	[[nodiscard]] QStringList codeLanguageFamilySuffixes() const;
	struct CodeLiveSymbolCache {
		QPointer<QTextDocument> document;
		quint64 serial = 0;
		QString path;
		QVector<CodeSymbol> symbols;
	};
	// By tab searchId.
	QHash<QString, CodeLiveSymbolCache> m_codeLiveSymbols;
	QHash<const QTextDocument*, quint64> m_codeTextSerials;
	quint64 m_codeTextSerialCounter = 0;
	// The open file's completion words (outside comments and strings), for
	// the document and text serial they were read from.
	QPointer<QTextDocument> m_codeCompletionWordsDocument;
	quint64 m_codeCompletionWordsSerial = 0;
	QStringList m_codeCompletionWords;
	// The outline as last built: its tab, text serial and symbols, so a
	// refresh that finds the same symbols leaves the list (and scroll) be.
	QString m_codeOutlineTab;
	quint64 m_codeOutlineSerial = 0;
	QVector<CodeSymbol> m_codeOutlineSymbols;
	bool m_codeOutlineBuilt = false;
	// Set while codeSourceChanged() runs, so the sync need not compare text.
	bool m_codeSourceKnownChanged = false;
	bool m_codeDiagnosticsRefreshQueued = false;
	// The Index panel's current row, kept across refreshes.
	QString m_codeIndexSelectionKey;
	// The name a waiting Go to Definition looks up, and whether it lists all.
	QString m_pendingDefinitionWord, m_pendingDefinitionNote;
	bool m_pendingDefinitionAll = false;
	QuickOpenDialog* m_projectSymbolPicker = nullptr;
	QVector<CodeSymbol> m_projectSymbolMatches;
	QTimer* m_projectSymbolQueryTimer = nullptr;
	int m_projectSymbolRequest = -1;
	// Each language-server connection's running Activity task (several
	// profiles can connect at once), keyed by its LanguageServerClient.
	QHash<const QObject*, QString> m_codeLanguageActivityIds;
	// end intelligence lane
	// Code IDE round: documents lane
	// Encodings, line endings, gold text and text recovery
	// (app/code_document_actions.cpp).
public:
	// Re-reads a tab's file in encoding (UTF-8 or the 8-bit ISO-8859-1 mode),
	// asking first when the tab has unsaved edits. Refuses an encoding the
	// file is not valid in, leaving the tab as it was.
	bool reopenCodeTabWithEncoding(int index, TextEncoding encoding);
	// The tab's next save writes every line break as ending: one undoable
	// change that marks the tab modified and shows in the readout.
	bool convertCodeTabLineEndings(int index, TextLineEnding ending);
	// Quake gold text: flips the selected characters by 0x80 as one undoable
	// edit, in an 8-bit (ISO-8859-1) tab only.
	bool toggleCodeGoldText();

private:
	void registerCodeDocumentCommands();
	// The choices of code.reopenWithEncoding and code.convertLineEndings, as
	// a menu at the caret.
	void chooseCodeTabEncoding();
	void chooseCodeTabLineEnding();
	// Puts a freshly read source into a tab, as a reload does.
	bool applyCodeTabSource(int index, const TextFileDocument& source);
	// Reads a just-reopened session tab again in the encoding the session
	// recorded for it (StudioSession::CodeView::encoding), when it was chosen
	// rather than detected; CP437 is never detected.
	void applyCodeSessionEncoding(int index, const QString& encodingName);
	// Save As, optionally converting to another encoding (Save As UTF-8 for
	// an 8-bit file holding characters it cannot store).
	bool saveCodeDocumentAsIn(const TextFileWriteTarget& target, std::optional<TextEncoding> encoding, QString* error);
	// Replaces a tab's text with recovered text as one undoable edit.
	bool applyRecoveredCodeText(int index, const QString& text);
	void offerCodeRecoveryNotice();
	class CodeRecoveryDiscovery* m_codeRecoveryDiscovery = nullptr;
	// Recovery copies found at start-up and not yet reviewed or dismissed.
	int m_codeRecoveryNoticeCount = 0;
	bool m_codeRecoveryNoticeVisible = false;
	// end documents lane
	// Code IDE round: tabs lane
	// Tabs, saving and closing several at once, the unsaved-files questions
	// at quit and before a build, the caret and language readouts, the
	// session's views, and package entries that save back into the package
	// (app/code_tab_actions.cpp).
	void registerCodeTabCommands();
	// Saves one tab without bringing it to the front; Save As for a draft,
	// staging for a copy of a package entry.
	bool saveCodeTab(int index);
	// What follows every successful write of a Code document to disk: Save,
	// Save As, Save All and a project replace.
	void codeFileSaved(const QString& path);
	// The current tab's language: the one chosen for it, else its path's.
	[[nodiscard]] StudioLanguage currentCodeLanguage() const;
	[[nodiscard]] StudioLanguage codeTabLanguage(int index) const;
	// Unsaved edits that Save can write somewhere: to its file, or into the
	// open package for a copy of one of its entries.
	[[nodiscard]] bool codeTabNeedsSaving(int index) const;
	[[nodiscard]] bool codeTabStagesIntoPackage(int index) const;
	// One question for every listed document with unsaved edits: Save All,
	// Discard All, or Cancel, or each in turn.
	bool confirmCodeTabsHandled(const QString& question, const QVector<const QTextDocument*>& documents);
	// Before a build, launch or release reads files from disk: unsaved tabs
	// under the project, the build input's folder or the map's folder.
	bool confirmCodeTabsSavedForBuild();
	bool saveAllCodeTabs();
	void closeCodeTabs(const QVector<const QTextDocument*>& documents);
	void closeAllCodeTabs();
	void closeSavedCodeTabs();
	void closeCodeTabsToRight(int index);
	void rememberClosedCodeTab(int index);
	void reopenClosedCodeTab();
	void revertCodeTab(int index);
	void chooseCodeLanguage();
	void setCodeTabLanguage(int index, const QString& languageId);
	void buildCodeStatusReadouts();
	void refreshCodeTabCommands();
	// The open package as a Code tab's copy records it, so a save into
	// another package is refused.
	[[nodiscard]] QString codePackageIdentity() const;
	void refreshCodeCaretReadout();
	void refreshCodeLanguageReadout();
	// The session's carets and views are written a moment after a tab change
	// rather than on every caret move.
	void scheduleCodeSessionViews();
	void writeCodeSessionViews();
	void applyCodeSessionView(int index, const StudioSession::CodeView& view);
	bool stageCodeTabIntoPackage(int index);
	// Where Save As starts: the file itself, or for a package copy the
	// entry's path under the project.
	[[nodiscard]] QString codeSaveAsInitialPath(int index) const;
	void revealCodeTabInPackages(int index);
	// Opens a package entry as a Code tab; false when it is not text Code edits.
	bool openPackageEntryInCode(const QString& virtualPath, qsizetype entryIndex);
	// Dirty tabs changed on disk in one poll, asked about together.
	void askAboutExternalCodeChanges();
	struct ClosedCodeTab {
		QString path;
		QString languageOverride;
		// An encoding chosen with Reopen with Encoding (textEncodingName), empty
		// when the file's own was detected.
		QString encoding;
		int anchor = 0;
		int position = 0;
		int scroll = 0;
		int horizontalScroll = 0;
	};
	// Closed tabs, newest last, for Reopen Closed File.
	QVector<ClosedCodeTab> m_closedCodeTabs;
	QToolButton* m_codeCaretReadout = nullptr;
	QToolButton* m_codeLanguageReadout = nullptr;
	QTimer* m_codeSessionViewTimer = nullptr;
	// Tabs added while set are not brought to the front (session restore).
	bool m_addingCodeTabsQuietly = false;
	// Closing tabs whose unsaved edits were already answered for.
	bool m_codeTabsCloseConfirmed = false;
	bool m_handlingExternalChanges = false;
	bool m_collectingExternalCodeChanges = false;
	QVector<DocumentChangeEvent> m_externalCodeChanges;
	// Split view (app/code_split_actions.cpp). The Code page shows its open
	// files (m_codeTabs) in one editor group, or two side by side, each with
	// its own tabs, editor, find bar, caret and scroll. A file can be open in
	// both: the two views share its document, so its text, undo history,
	// unsaved state and saving are one. The active group is the one last
	// focused or clicked: m_codeEditor, m_codeTabBar, m_codeFindBar and
	// m_codeTab are its editor, tabs, find bar and file in front, and the
	// CodeTab views (anchor, position, scroll) are its views. The other group
	// keeps its own views until it is active again.
	void registerCodeSplitCommands();
	// The editor area: the row of tab bars over the groups, `strip` (the
	// readouts, parameter hints and snippet fields), then the groups.
	QWidget* buildCodeEditorArea(const QList<QWidget*>& strip);
	void ensureCodeSecondGroup();
	void wireCodeGroupTabBar(int group);
	void wireCodeSecondEditor();
	// The callbacks the Code page gave the first editor answer for the
	// active one; a view that is not active asks for nothing on hover.
	void guardCodeEditorCallbacks();
	[[nodiscard]] bool codeEditorSplit() const;
	[[nodiscard]] int activeCodeGroup() const;
	[[nodiscard]] QTabBar* codeGroupTabBar(int group) const;
	// The group whose tabs, find bar or editor hold `widget`, or -1.
	[[nodiscard]] int codeGroupOf(const QWidget* widget) const;
	// Where a group's tabs show `document`, or -1.
	[[nodiscard]] int codeGroupTabOf(int group, const QTextDocument* document) const;
	// The open file (an m_codeTabs index) on a group's tab, or -1.
	[[nodiscard]] int codeTabAt(int group, int barIndex) const;
	// Every editor of the Code page, the active group's first.
	[[nodiscard]] QVector<StudioCodeEditor*> codeEditorViews() const;
	// A tab for `document` in a group, after the tab `after` or at the end;
	// its index (the one it had, when the group shows it already).
	int addCodeGroupTab(int group, QTextDocument* document, int after = -1);
	// Takes a tab out of a group and nothing more; true when it was in front.
	bool takeCodeGroupTab(int group, int barIndex);
	// Takes a tab out of a group: the next one comes forward, and a group left
	// with none closes.
	void removeCodeGroupTab(int group, int barIndex);
	// The group that is not active shows its tab `barIndex`.
	void showInactiveCodeGroupTab(int group, int barIndex);
	// Closes one group's view of a file; the file itself closes only with its
	// last view, asking first about unsaved edits.
	bool closeCodeGroupTab(int group, int barIndex);
	// Closes those files' tabs in a group, asking once about the files no
	// other group shows.
	void closeCodeGroupTabs(int group, const QVector<const QTextDocument*>& documents);
	// The group that is not active lets go of a file being closed.
	void dropCodeDocumentFromOtherGroup(const QTextDocument* document);
	// Makes `group` the active one; with `focus`, its editor takes the focus.
	void setActiveCodeGroup(int group, bool focus = false);
	void splitCodeEditor();
	void moveCodeTabToOtherGroup();
	void focusOtherCodeGroup();
	// One group again: the second group's tabs join the first's.
	void joinCodeGroups();
	void hideCodeSecondGroup();
	// Brings an open file forward where a group shows it, the active group
	// first, rather than opening another view of it.
	void revealCodeTab(int index);
	// A group's tab's caret, selection and scroll, as the session keeps them.
	[[nodiscard]] StudioSession::CodeView codeGroupView(int group, int barIndex) const;
	void setCodeGroupView(int group, int barIndex, const StudioSession::CodeView& view);
	// Called before a file's text is replaced (a reload): the returned call
	// puts the other group's view of it back afterwards.
	[[nodiscard]] std::function<void()> keepOtherCodeGroupView(QTextDocument* document);
	// An editor stopped showing `document`: its highlighter follows the other
	// group's view of it, so highlighting skipped while hidden is not lost.
	void followCodeHighlighter(QTextDocument* document);
	// The accent and accessible descriptions that mark the active group, the
	// tab row, the other editor's read-only state, and the group commands.
	void refreshCodeGroups();
	// The second group of a split session, after the first group's files
	// came back; how many files it opened that the first group did not.
	int restoreCodeSplitSession(const StudioSession& session, int* failed);
	void showCodeEditorMenu(StudioCodeEditor* editor, const QPoint& position);
	// Sticky headers, word wrap, whitespace marks, bracket closing and zoom
	// are the same in both groups (their views share the text's layout).
	void applyCodeViewSettings();
	void retireCodeSplitCallbacks();
	struct CodeSplitState;
	std::shared_ptr<CodeSplitState> m_codeSplitState;
	// end tabs lane
	// Code IDE round: navigation lane
	// (code_navigation_actions.cpp unless noted)
public:
	// Opens `path` as --open does, at `line` and `column` (from 1, 0 for
	// none) when the path is a text file: "--open progs/client.qc:120:8".
	void openPathFromCommandLineAt(const QString& path, int line, int column = 0);

private:
	void registerCodeNavigationCommands();
	// Wires the Files tab's context menu; buildCodePage calls it once.
	void installCodeNavigationUi();
	// The studio entries the editor's context menu adds after its own.
	void addCodeEditorMenuEntries(QMenu* menu);
	void showCodeFilesMenu(const QString& path, bool folder, const QPoint& globalPosition);
	void createCodeFileIn(const QString& folder);
	void createCodeFolderIn(const QString& folder);
	void renameCodeFilesPath(const QString& path, bool folder);
	void trashCodeFilesPath(const QString& path, bool folder);
	void findInCodeFolder(const QString& folder);
	// code.openFile: any text file, inside the project or not.
	void openCodeFileFromDisk();
	// code.revealInFiles: the open file's row in the Files tab.
	void revealCodeFileInFiles();
	// F12 and Ctrl+click inside a string or shader path the script scanner
	// knows as an asset: opens the asset on its page (through the project,
	// the open package and the game's base packages), offers a choice when
	// several match, and says so when none does. False when the caret is on
	// no such reference, so Go to Definition carries on.
	bool openCodeAssetReferenceAtCaret();
	// code.previewMaterial: the .shader or .mtr on the Materials page, with
	// the material at the caret selected.
	void previewCodeMaterial();
	// code.findMapsUsingClass: Search Results for the project maps that place
	// the class named at the caret.
	void findMapsUsingCodeClass();
	// A .def, .fgd or .ent opened from Go to File, a drop, the command line
	// or Recent: as definitions for Levels only when nothing else is set and
	// it is not a map's entity lump; otherwise as text, with an offer.
	void openEntityDefinitionFile(const QString& path);
	void offerEntityDefinitionPath(const QString& path);
	// The project's spawn function for an entity class (QuakeC `classname`,
	// C `SP_classname`): from the open tabs' current text, then the code
	// index. It never starts the index itself (an unasked scan would leave an
	// index Go to Definition trusts); `indexReady` says whether one is there.
	bool entitySpawnFunction(const QString& className, CodeSymbol* symbol, bool* indexReady = nullptr);
	// The inspector's "Find in project code" link: reads the project's code
	// as an Activity task, and the inspector names the function when done.
	void findEntitySpawnFunction();
	// The Assistant's code context, before redaction: "code-selection" and
	// "code-file" (a window around the caret in a long file) with the path,
	// language and numbered lines, and "code-problems" (the Problems tab).
	[[nodiscard]] AiContextItem codeAssistantContextItem(const QString& id) const;
	QTimer* m_spawnFunctionTimer = nullptr;
	QuickOpenDialog* m_codeAssetPicker = nullptr;
	// end navigation lane
	// Code IDE round: build lane
	// Code > Build and the Code page's Build button (code_build_actions.cpp):
	// the QuakeC build of the progs.src nearest above the open file, run in the
	// background through the Build page's pipeline while Code stays shown.
	void registerCodeBuildCommands();
	void addCodeBuildTools(QToolBar* toolBar);
	void runCodeBuild();
	// The progs.src (else another QuakeC .src) in the folder of `path`, or in
	// the nearest folder above it, no higher than the project root.
	[[nodiscard]] QString nearestQuakeCProgsSource(const QString& path) const;
	// After a Code save of `path`: reloads the entity definitions, the Levels
	// material preview and filters, Materials and the Script Outline that read it.
	void noteCodeFileSavedForStudio(const QString& path);
	// The input a single profile run takes: the Build page's input, the map
	// open in Levels, or (QuakeC) the progs.src above the open Code file; empty
	// when none suits. `origin` says which, in words.
	[[nodiscard]] QString compilerProfileInputCandidate(const CompilerProfileDescriptor& profile, QString* origin = nullptr) const;
	// Calls `then` with that input, or with the first one a bounded search of
	// the project's source folders finds off the UI thread.
	void withCompilerProfileInput(const CompilerProfileDescriptor& profile, const ProjectManifest& manifest,
		const std::function<void(const QString& input, const QString& origin)>& then);
	// A finished Run Profile or Re-run Last Compile becomes the latest build
	// result: Problems, the leak trail and F4 read it.
	void noteCompilerRunAsLastBuild(const CompilerRunResult& result);
	bool m_lastBuildIsSingleRun = false;
	bool m_compilerInputSearchRunning = false;
	// Set by Build and Launch just before its launch, whose build already asked
	// about unsaved Code files; launchConfiguredGame() asks on its own otherwise.
	bool m_launchCodeTabsAsked = false;
	// The profiles Levels' Run Profile list offers: those that take the open
	// map, its Doom WAD or its compiled BSP (not QuakeC's progs.src).
	[[nodiscard]] static bool compilerProfileTakesLevelMap(const CompilerProfileDescriptor& profile);
	// end build lane
};

} // namespace slopstudio
