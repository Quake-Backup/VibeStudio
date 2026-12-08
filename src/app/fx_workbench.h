#pragma once

// The Effects Studio workbench: browse, preview in real-time 3D (Vulkan/OpenGL),
// and edit Doom 3 .fx/.prt, Quake 4 BSE, Raven/CoD .efx and idTech 3 .particle
// effects as either an interactive node graph + stage timeline or live script text.

#include "core/fx_graph.h"
#include "core/fx_library.h"
#include "core/fx_model.h"
#include "core/fx_render.h"
#include "core/package_archive.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSplitter;
class QTabWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace slopstudio {

class BusyOverlay;
class FxGraphView;
class FxPreviewView;
class FxPropertyPanel;
class FxScriptHighlighter;
class FxTimelineView;
class LoadingPane;
class MaterialTaskLane;
class StudioCodeEditor;

struct FxWorkbenchHost {
	// Stages an FX script into the open package.
	std::function<bool(const QByteArray& bytes, const QString& virtualPath, QString* error)> stageFile;
	// Opens a referenced material in the Materials workbench.
	std::function<void(const QString& materialRef)> openMaterial;
	// Opens the FX script file in the Code editor at a line.
	std::function<void(const QString& filePath, int line)> openInCode;
	// Reveals an entry in the Packages browser.
	std::function<void(const QString& virtualPath)> revealInPackage;
	// Shared base package readers already loaded by the shell.
	std::function<std::shared_ptr<const PackageArchiveReader>(const QString& path)> baseReader;
	// Persistent splitter / view state.
	std::function<QByteArray()> loadState;
	std::function<void(const QByteArray& state)> saveState;
};

class FxWorkbench final : public QWidget {
	Q_OBJECT

public:
	explicit FxWorkbench(QWidget* parent = nullptr);
	~FxWorkbench() override;

	void setHost(FxWorkbenchHost host);
	void detachHost();

	void setPackage(std::shared_ptr<const PackageArchiveReader> reader, const QString& path, const QString& revision);
	void clearPackage();
	[[nodiscard]] QString packageRevision() const { return m_revision; }
	void setBasePackages(const QStringList& paths);
	void setReducedMotion(bool reduced);

	bool openScript(const QString& path, QString* error = nullptr);
	void noteFileChanged(const QString& path);
	bool loadTemplate(const QString& templateId, const QString& customName = QString());
	void showNewEffectDialog();

	[[nodiscard]] bool hasContent() const;
	[[nodiscard]] QString summary() const;
	[[nodiscard]] bool hasUnsavedChanges() const { return m_dirty; }
	void discardUnsavedChanges();
	bool saveCurrent(QString* error = nullptr);
	bool saveAs(const QString& path, QString* error = nullptr);
	void chooseSaveAs();
	void chooseExportPreview(bool sheet);
	bool exportPreview(const QString& path, int frames = 1, const QSize& size = QSize(), QString* error = nullptr);
	bool overrideInPackage(QString* error = nullptr);
	bool convertCurrentSystem(FxSystem targetSystem, QString* error = nullptr);

	bool selectEffect(const QString& name);
	bool applyGraphEdit(const FxGraphEdit& edit, QString* error = nullptr);
	[[nodiscard]] QString currentEffectName() const { return m_definition.name; }
	[[nodiscard]] const FxDefinition& currentDefinition() const { return m_definition; }
	[[nodiscard]] QString currentScriptText() const;

	// Parts exposed for shell focus routing and automated UI tests.
	[[nodiscard]] FxPreviewView* previewView() const { return m_preview; }
	[[nodiscard]] FxTimelineView* timelineView() const { return m_timeline; }
	[[nodiscard]] FxGraphView* graphView() const { return m_graph; }
	[[nodiscard]] FxPropertyPanel* propertyPanel() const { return m_properties; }
	[[nodiscard]] StudioCodeEditor* scriptEditor() const { return m_editor; }
	[[nodiscard]] QTabWidget* editorTabs() const { return m_editorTabs; }
	[[nodiscard]] QTreeWidget* libraryTree() const { return m_libraryTree; }
	[[nodiscard]] QLineEdit* filterField() const { return m_filter; }
	[[nodiscard]] QTreeWidget* assetsTree() const { return m_assetsTree; }
	[[nodiscard]] QTreeWidget* problemsTree() const { return m_problemsTree; }

	[[nodiscard]] QByteArray saveState() const;
	void restoreState(const QByteArray& state);

Q_SIGNALS:
	void contentChanged();
	void statusMessage(const QString& message);
	void unsavedChangesChanged(bool unsaved);

protected:
	void changeEvent(QEvent* event) override;
	void showEvent(QShowEvent* event) override;

private:
	void buildUi();
	QWidget* buildLibraryPanel();
	QWidget* buildPreviewPanel();
	QWidget* buildEditorPanel();

	void schedulePackageScan();
	void populateLibraryTree();
	void filterLibraryTree();
	void activateLibraryItem(QTreeWidgetItem* item);
	void loadEffectIntoEditors(const FxDefinition& def, const QString& scriptText, const QString& sourcePath, const QString& virtualPath,
		bool isBase, bool isTemplate);
	void syncFromParsedDefinition(const FxDefinition& def, const QVector<FxGraphIdMove>& idMoves = {}, const QString& focusNode = QString());
	void onScriptTextEdited();
	void reparseCurrentScript();
	void refreshAssetsAndProblems();
	void refreshTransportUi();
	void refreshSoloMuteState();
	void resolveCurrentAssetsAsync();
	void setDirty(bool dirty);
	void showAddStageMenu(const QPoint& globalPos);
	void scheduleStateSave();

	FxWorkbenchHost m_host;
	std::shared_ptr<const PackageArchiveReader> m_package;
	QString m_packagePath;
	QString m_revision;
	QStringList m_basePaths;
	std::shared_ptr<const PackageArchiveReader> m_layeredReader;
	FxLibrary m_library;
	bool m_reducedMotion = false;

	// Active document state.
	FxDefinition m_definition;
	FxGraph m_currentGraph;
	QString m_savedText;
	QString m_filePath;
	QString m_virtualPath;
	bool m_isBase = false;
	bool m_isTemplate = true;
	bool m_dirty = false;
	bool m_updatingEditor = false;
	int m_soloStage = -1;
	QVector<bool> m_mutedStages;
	std::shared_ptr<const FxAssetBundle> m_assets;

	// Workers & timers.
	MaterialTaskLane* m_scanLane = nullptr;
	MaterialTaskLane* m_assetLane = nullptr;
	QTimer* m_reparseTimer = nullptr;
	QTimer* m_stateTimer = nullptr;

	// UI widgets.
	QSplitter* m_mainSplitter = nullptr;
	QSplitter* m_rightSplitter = nullptr;
	QSplitter* m_graphSplitter = nullptr;
	QLineEdit* m_filter = nullptr;
	QComboBox* m_systemFilter = nullptr;
	QTreeWidget* m_libraryTree = nullptr;
	LoadingPane* m_scanStatus = nullptr;

	FxPreviewView* m_preview = nullptr;
	BusyOverlay* m_previewOverlay = nullptr;
	QToolButton* m_playBtn = nullptr;
	QToolButton* m_restartBtn = nullptr;
	QToolButton* m_loopBtn = nullptr;
	QComboBox* m_speedBox = nullptr;
	QLabel* m_timeLabel = nullptr;
	QComboBox* m_motionBox = nullptr;
	QComboBox* m_backdropBox = nullptr;
	QToolButton* m_gridBtn = nullptr;
	QToolButton* m_boundsBtn = nullptr;
	QToolButton* m_resetCamBtn = nullptr;
	QToolButton* m_exportBtn = nullptr;

	FxTimelineView* m_timeline = nullptr;
	QTabWidget* m_editorTabs = nullptr;
	FxGraphView* m_graph = nullptr;
	FxPropertyPanel* m_properties = nullptr;
	StudioCodeEditor* m_editor = nullptr;
	FxScriptHighlighter* m_highlighter = nullptr;
	QComboBox* m_convertBox = nullptr;
	QPushButton* m_saveBtn = nullptr;
	QPushButton* m_overrideBtn = nullptr;
	QTreeWidget* m_assetsTree = nullptr;
	QTreeWidget* m_problemsTree = nullptr;
};

} // namespace slopstudio
