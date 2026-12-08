#pragma once

// Integrated idTech4 Map Script workbench for the Levels editor.
//
// Combines the interactive graphical node chart (LevelScriptGraphView), a
// searchable multi-tab Outline Explorer (Functions, Entity Calls, Entity Refs,
// Anim Hooks, Issues), and a live syntax-highlighted source + connection
// inspector in a single surface embedded inside the Levels centre area.

#include "core/level_map.h"
#include "core/level_map_script.h"
#include "core/level_script_graph.h"

#include <QVector>
#include <QWidget>

class QAction;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace slopstudio {

class LevelScriptGraphView;
class StudioSyntaxHighlighter;

class LevelScriptWorkbench final : public QWidget {
	Q_OBJECT

public:
	enum class ViewMode {
		Graph,
		Split,
		Outline,
	};

	explicit LevelScriptWorkbench(QWidget* parent = nullptr);
	~LevelScriptWorkbench() override;

	// Binds the workbench to the current map document and its script report.
	// `document` must stay valid until the next setData() or clearData() call.
	void setData(const LevelMapDocument* document, const LevelMapScriptReport& report);
	void clearData();
	void syncMapSelection(int entityId);

	[[nodiscard]] LevelScriptGraphView* graphView() const { return m_graphView; }
	[[nodiscard]] const LevelMapScriptReport& report() const { return m_report; }
	[[nodiscard]] const LevelScriptGraph& graph() const { return m_graph; }
	[[nodiscard]] ViewMode viewMode() const { return m_viewMode; }
	[[nodiscard]] LevelScriptGraphScope scope() const { return m_options.scope; }
	[[nodiscard]] const LevelScriptGraphOptions& graphOptions() const { return m_options; }
	[[nodiscard]] bool expanded() const { return m_expanded; }

	void setViewMode(ViewMode mode);
	void setScope(LevelScriptGraphScope scope);
	void setSearchText(const QString& text);
	void setExpanded(bool expanded);
	void focusEntity(int entityId);
	void focusFunction(const QString& qualifiedName);
	void focusNode(const QString& nodeId);
	void setGraphOption(bool includeEntities, bool groupEntities, bool includeAnimHooks, bool includeExternal,
		bool includeUtilityExternal, bool includeVariables, bool includeUnreferenced);

	// Exports the current graph to a standalone SVG file.
	bool exportSvgToFile(const QString& path, bool darkTheme, QString* error = nullptr) const;

	// Test & inspection helpers.
	[[nodiscard]] QString selectedNodeId() const;
	[[nodiscard]] QTabWidget* outlineTabs() const { return m_outlineTabs; }
	[[nodiscard]] QTreeWidget* functionsTree() const { return m_functionsTree; }
	[[nodiscard]] QTreeWidget* callsTree() const { return m_callsTree; }
	[[nodiscard]] QTreeWidget* refsTree() const { return m_refsTree; }
	[[nodiscard]] QTreeWidget* animHooksTree() const { return m_animHooksTree; }
	[[nodiscard]] QTreeWidget* issuesTree() const { return m_issuesTree; }
	[[nodiscard]] QPlainTextEdit* sourcePreview() const { return m_sourcePreview; }
	[[nodiscard]] QLabel* sourceLabel() const { return m_sourceLabel; }
	[[nodiscard]] QLabel* statsLabel() const { return m_statsLabel; }

Q_SIGNALS:
	void openInCodeRequested(const QString& path, const QString& archivePath, const QString& virtualPath, int line, int column);
	void selectEntitiesRequested(const QVector<int>& entityIds, bool frame);
	void createScriptRequested();
	void createFunctionRequested(const QString& functionName);
	void createNewFunctionPromptRequested();
	void assignFunctionToSelectionRequested(const QString& qualifiedName);
	void exportSvgRequested();
	void expandToggled(bool expanded);
	void closeRequested();

protected:
	void changeEvent(QEvent* event) override;

private:
	void buildUi();
	void rebuildGraph(bool preserveSelection = true);
	void rebuildOutline();
	void updateHeaderSummary();
	void updateModeControls();
	void updateScopeControls();
	void updateDetailPane();
	void updateSourcePreviewForNode(const LevelScriptGraphNode* node);
	void loadSourcePreviewDocument();
	void applySyntaxTheme();
	void selectNodeEverywhere(const QString& nodeId, bool ensureVisible = true);
	void clearFocusFilter();
	void onOutlineItemActivated(QTreeWidgetItem* item);
	void onOutlineContextMenu(QTreeWidget* tree, const QPoint& pos);
	void onConnectionItemActivated(QListWidgetItem* item);

	const LevelMapDocument* m_document = nullptr;
	LevelMapScriptReport m_report;
	LevelScriptGraphOptions m_options;
	LevelScriptGraph m_graph;
	ViewMode m_viewMode = ViewMode::Split;
	bool m_expanded = false;
	bool m_followMapSelection = true;
	int m_lastMapEntityId = -1;
	QString m_loadedScriptKey;
	bool m_updatingSelection = false;

	// Header row 1: title, source status, view mode, primary actions.
	QLabel* m_titleLabel = nullptr;
	QLabel* m_sourceLabel = nullptr;
	QLabel* m_statsLabel = nullptr;
	QPushButton* m_createScriptButton = nullptr;
	QToolButton* m_viewGraphButton = nullptr;
	QToolButton* m_viewSplitButton = nullptr;
	QToolButton* m_viewOutlineButton = nullptr;
	QToolButton* m_addFunctionButton = nullptr;
	QToolButton* m_openCodeButton = nullptr;
	QToolButton* m_exportSvgButton = nullptr;
	QToolButton* m_expandButton = nullptr;
	QToolButton* m_closeButton = nullptr;

	// Header row 2: scope filters, focus badge, search, display options, graph nav.
	QToolButton* m_scopeAllButton = nullptr;
	QToolButton* m_scopeStartButton = nullptr;
	QToolButton* m_scopeFocusButton = nullptr;
	QToolButton* m_scopeProblemsButton = nullptr;
	QToolButton* m_focusChipButton = nullptr;
	QLineEdit* m_searchEdit = nullptr;
	QTimer* m_searchTimer = nullptr;
	QToolButton* m_optionsButton = nullptr;
	QAction* m_optEntitiesAction = nullptr;
	QAction* m_optGroupEntitiesAction = nullptr;
	QAction* m_optAnimHooksAction = nullptr;
	QAction* m_optExternalAction = nullptr;
	QAction* m_optUtilityExternalAction = nullptr;
	QAction* m_optVariablesAction = nullptr;
	QAction* m_optUnreferencedAction = nullptr;
	QAction* m_optFollowSelectionAction = nullptr;
	QToolButton* m_fitButton = nullptr;
	QToolButton* m_wholeButton = nullptr;
	QToolButton* m_resetLayoutButton = nullptr;

	// Main body: Graph / Outline stack on left, Node Details + Source Preview on right.
	QSplitter* m_bodySplitter = nullptr;
	QStackedWidget* m_leftStack = nullptr;
	LevelScriptGraphView* m_graphView = nullptr;
	QTabWidget* m_outlineTabs = nullptr;
	QTreeWidget* m_functionsTree = nullptr;
	QTreeWidget* m_callsTree = nullptr;
	QTreeWidget* m_refsTree = nullptr;
	QTreeWidget* m_animHooksTree = nullptr;
	QTreeWidget* m_issuesTree = nullptr;

	// Right detail & source pane.
	QWidget* m_detailPane = nullptr;
	QLabel* m_detailKindLabel = nullptr;
	QLabel* m_detailTitleLabel = nullptr;
	QLabel* m_detailSubtitleLabel = nullptr;
	QLabel* m_detailNoticeLabel = nullptr;
	QPushButton* m_detailOpenButton = nullptr;
	QPushButton* m_detailFocusButton = nullptr;
	QPushButton* m_detailSelectMapButton = nullptr;
	QPushButton* m_detailCreateStubButton = nullptr;
	QPushButton* m_detailAssignButton = nullptr;
	QLabel* m_upstreamHeader = nullptr;
	QListWidget* m_upstreamList = nullptr;
	QLabel* m_downstreamHeader = nullptr;
	QListWidget* m_downstreamList = nullptr;
	QLabel* m_sourceHeaderLabel = nullptr;
	QPlainTextEdit* m_sourcePreview = nullptr;
	StudioSyntaxHighlighter* m_syntaxHighlighter = nullptr;
};

} // namespace slopstudio
