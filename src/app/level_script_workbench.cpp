#include "app/level_script_workbench.h"

#include "app/level_script_graph_view.h"
#include "app/studio_icons.h"
#include "app/studio_theme.h"
#include "app/syntax_highlight.h"
#include "app/ui_primitives.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr int kNodeIdRole = Qt::UserRole + 1;
constexpr int kPathRole = Qt::UserRole + 2;
constexpr int kArchivePathRole = Qt::UserRole + 3;
constexpr int kVirtualPathRole = Qt::UserRole + 4;
constexpr int kLineRole = Qt::UserRole + 5;
constexpr int kColumnRole = Qt::UserRole + 6;
constexpr int kEntityIdsRole = Qt::UserRole + 7;
constexpr int kFunctionNameRole = Qt::UserRole + 8;
constexpr int kCanCreateRole = Qt::UserRole + 9;

QToolButton* makeSegmentButton(const QString& text, const QString& position, QWidget* parent)
{
	auto* button = new QToolButton(parent);
	button->setText(text);
	button->setCheckable(true);
	button->setAutoRaise(false);
	button->setProperty("segment", true);
	button->setProperty("segmentPosition", position);
	button->setToolButtonStyle(Qt::ToolButtonTextOnly);
	return button;
}

QFrame* makeVerticalDivider(QWidget* parent)
{
	auto* divider = new QFrame(parent);
	divider->setObjectName(QStringLiteral("verticalDivider"));
	divider->setFrameShape(QFrame::VLine);
	return divider;
}

QString kindDisplayName(LevelScriptGraphNodeKind kind)
{
	switch (kind) {
	case LevelScriptGraphNodeKind::MapStart: return LevelScriptWorkbench::tr("Map Start");
	case LevelScriptGraphNodeKind::EntityCaller: return LevelScriptWorkbench::tr("Trigger / Callback Entity");
	case LevelScriptGraphNodeKind::AnimHook: return LevelScriptWorkbench::tr("Animation Frame Hook");
	case LevelScriptGraphNodeKind::Function: return LevelScriptWorkbench::tr("Map Script Function");
	case LevelScriptGraphNodeKind::ExternalFunction: return LevelScriptWorkbench::tr("External Script Function");
	case LevelScriptGraphNodeKind::MissingFunction: return LevelScriptWorkbench::tr("Missing Function");
	case LevelScriptGraphNodeKind::EntityTarget: return LevelScriptWorkbench::tr("Map Entity");
	case LevelScriptGraphNodeKind::EntityCluster: return LevelScriptWorkbench::tr("Grouped Map Entities");
	case LevelScriptGraphNodeKind::MissingEntity: return LevelScriptWorkbench::tr("Missing Entity Reference");
	case LevelScriptGraphNodeKind::Variable: return LevelScriptWorkbench::tr("Script Variable");
	}
	return {};
}

QString edgePrefixLabel(LevelScriptGraphEdgeKind kind)
{
	switch (kind) {
	case LevelScriptGraphEdgeKind::EntityCall: return LevelScriptWorkbench::tr("call");
	case LevelScriptGraphEdgeKind::AnimCall: return LevelScriptWorkbench::tr("anim");
	case LevelScriptGraphEdgeKind::DirectCall: return LevelScriptWorkbench::tr("calls");
	case LevelScriptGraphEdgeKind::ThreadCall: return LevelScriptWorkbench::tr("thread");
	case LevelScriptGraphEdgeKind::TriggerEntity: return LevelScriptWorkbench::tr("trigger");
	case LevelScriptGraphEdgeKind::RefEntity: return LevelScriptWorkbench::tr("ref");
	case LevelScriptGraphEdgeKind::EntityTargetLink: return LevelScriptWorkbench::tr("target");
	case LevelScriptGraphEdgeKind::VariableUse: return LevelScriptWorkbench::tr("var");
	}
	return {};
}

QVariant entityIdsToVariant(const QVector<int>& ids)
{
	QVariantList list;
	list.reserve(ids.size());
	for (int id : ids) {
		list.push_back(id);
	}
	return list;
}

QVector<int> entityIdsFromVariant(const QVariant& value)
{
	QVector<int> ids;
	const QVariantList list = value.toList();
	ids.reserve(list.size());
	for (const QVariant& entry : list) {
		bool ok = false;
		const int id = entry.toInt(&ok);
		if (ok && id >= 0) {
			ids.push_back(id);
		}
	}
	return ids;
}

bool matchesNeedle(const QString& needle, const QStringList& fields)
{
	if (needle.isEmpty()) {
		return true;
	}
	for (const QString& field : fields) {
		if (field.contains(needle, Qt::CaseInsensitive)) {
			return true;
		}
	}
	return false;
}

QTreeWidget* makeOutlineTree(const QStringList& headers, const QString& accessibleName, QWidget* parent)
{
	auto* tree = new QTreeWidget(parent);
	tree->setColumnCount(static_cast<int>(headers.size()));
	tree->setHeaderLabels(headers);
	tree->setRootIsDecorated(false);
	tree->setAlternatingRowColors(false);
	tree->setUniformRowHeights(true);
	tree->setSortingEnabled(false);
	tree->setSelectionMode(QAbstractItemView::SingleSelection);
	tree->setSelectionBehavior(QAbstractItemView::SelectRows);
	tree->setContextMenuPolicy(Qt::CustomContextMenu);
	tree->setAccessibleName(accessibleName);
	tree->header()->setStretchLastSection(true);
	tree->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	return tree;
}

} // namespace

LevelScriptWorkbench::LevelScriptWorkbench(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("levelScriptWorkbench"));
	setAccessibleName(tr("Map Script Workbench"));
	setAccessibleDescription(tr("Interactive idTech4 map script flow chart, outline explorer, and source preview."));
	setMinimumHeight(180);

	m_searchTimer = new QTimer(this);
	m_searchTimer->setSingleShot(true);
	m_searchTimer->setInterval(90);
	connect(m_searchTimer, &QTimer::timeout, this, [this]() {
		const QString trimmed = m_searchEdit ? m_searchEdit->text().trimmed() : QString();
		if (m_options.searchText != trimmed) {
			m_options.searchText = trimmed;
			rebuildGraph(true);
			rebuildOutline();
		}
	});

	buildUi();
	applySyntaxTheme();
	updateModeControls();
	updateScopeControls();
	updateHeaderSummary();
	updateDetailPane();
}

LevelScriptWorkbench::~LevelScriptWorkbench() = default;

void LevelScriptWorkbench::buildUi()
{
	auto* rootLayout = new QVBoxLayout(this);
	rootLayout->setContentsMargins(0, 0, 0, 0);
	rootLayout->setSpacing(0);

	// Top chrome container (two compact rows).
	auto* headerFrame = new QFrame(this);
	headerFrame->setObjectName(QStringLiteral("pageHeader"));
	auto* headerLayout = new QVBoxLayout(headerFrame);
	headerLayout->setContentsMargins(8, 5, 8, 5);
	headerLayout->setSpacing(4);

	// --- Row 1: Title, source, metrics, view mode, actions ---
	auto* row1 = new QHBoxLayout();
	row1->setContentsMargins(0, 0, 0, 0);
	row1->setSpacing(6);

	auto* titleIcon = new QLabel(headerFrame);
	titleIcon->setPixmap(studioIcon(QStringLiteral("code"), StudioIconTone::Accent).pixmap(16, 16));
	titleIcon->setFixedSize(16, 16);
	row1->addWidget(titleIcon);

	m_titleLabel = new QLabel(tr("Map Script"), headerFrame);
	m_titleLabel->setObjectName(QStringLiteral("moduleTitle"));
	row1->addWidget(m_titleLabel);

	m_sourceLabel = new QLabel(headerFrame);
	m_sourceLabel->setObjectName(QStringLiteral("panelMeta"));
	m_sourceLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	row1->addWidget(m_sourceLabel);

	m_createScriptButton = new QPushButton(tr("Create Script…"), headerFrame);
	setButtonVariant(m_createScriptButton, QStringLiteral("primary"));
	m_createScriptButton->setVisible(false);
	m_createScriptButton->setAccessibleName(tr("Create Map Script"));
	connect(m_createScriptButton, &QPushButton::clicked, this, &LevelScriptWorkbench::createScriptRequested);
	row1->addWidget(m_createScriptButton);

	m_statsLabel = new QLabel(headerFrame);
	m_statsLabel->setObjectName(QStringLiteral("panelMeta"));
	row1->addWidget(m_statsLabel);

	row1->addStretch(1);

	auto* modeGroup = new QHBoxLayout();
	modeGroup->setContentsMargins(0, 0, 0, 0);
	modeGroup->setSpacing(0);
	m_viewGraphButton = makeSegmentButton(tr("Flow Chart"), QStringLiteral("first"), headerFrame);
	m_viewSplitButton = makeSegmentButton(tr("Split"), QString(), headerFrame);
	m_viewOutlineButton = makeSegmentButton(tr("Outline"), QStringLiteral("last"), headerFrame);
	m_viewGraphButton->setToolTip(tr("Show only the interactive graphical node chart."));
	m_viewSplitButton->setToolTip(tr("Show the graphical node chart beside node details and live script source."));
	m_viewOutlineButton->setToolTip(tr("Show the searchable outline tables beside node details and script source."));
	connect(m_viewGraphButton, &QToolButton::clicked, this, [this]() { setViewMode(ViewMode::Graph); });
	connect(m_viewSplitButton, &QToolButton::clicked, this, [this]() { setViewMode(ViewMode::Split); });
	connect(m_viewOutlineButton, &QToolButton::clicked, this, [this]() { setViewMode(ViewMode::Outline); });
	modeGroup->addWidget(m_viewGraphButton);
	modeGroup->addWidget(m_viewSplitButton);
	modeGroup->addWidget(m_viewOutlineButton);
	row1->addLayout(modeGroup);

	row1->addWidget(makeVerticalDivider(headerFrame));

	m_addFunctionButton = new QToolButton(headerFrame);
	m_addFunctionButton->setIcon(studioIcon(QStringLiteral("plus")));
	m_addFunctionButton->setText(tr("Function"));
	m_addFunctionButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_addFunctionButton->setToolTip(tr("Add a new function stub to the map script…"));
	m_addFunctionButton->setAccessibleName(tr("Add Map Script Function"));
	connect(m_addFunctionButton, &QToolButton::clicked, this, &LevelScriptWorkbench::createNewFunctionPromptRequested);
	row1->addWidget(m_addFunctionButton);

	m_openCodeButton = new QToolButton(headerFrame);
	m_openCodeButton->setIcon(studioIcon(QStringLiteral("code")));
	m_openCodeButton->setText(tr("Code"));
	m_openCodeButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_openCodeButton->setToolTip(tr("Open the map script in the Code editor."));
	m_openCodeButton->setAccessibleName(tr("Open Map Script in Code"));
	connect(m_openCodeButton, &QToolButton::clicked, this, [this]() {
		if (!m_report.scriptFound) {
			Q_EMIT createScriptRequested();
			return;
		}
		int line = 1;
		int col = 1;
		if (const LevelScriptGraphNode* n = m_graph.node(selectedNodeId()); n && n->line > 0
			&& (n->scriptPath == m_report.scriptPath || n->scriptPath.isEmpty())) {
			line = n->line;
			col = std::max(1, n->column);
		}
		Q_EMIT openInCodeRequested(m_report.scriptPath, m_report.scriptArchivePath, m_report.scriptVirtualPath, line, col);
	});
	row1->addWidget(m_openCodeButton);

	m_exportSvgButton = new QToolButton(headerFrame);
	m_exportSvgButton->setIcon(studioIcon(QStringLiteral("export")));
	m_exportSvgButton->setText(tr("SVG"));
	m_exportSvgButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_exportSvgButton->setToolTip(tr("Export the current script flow chart as an SVG diagram…"));
	m_exportSvgButton->setAccessibleName(tr("Export Script Flow Chart as SVG"));
	connect(m_exportSvgButton, &QToolButton::clicked, this, &LevelScriptWorkbench::exportSvgRequested);
	row1->addWidget(m_exportSvgButton);

	m_expandButton = new QToolButton(headerFrame);
	m_expandButton->setIcon(studioIcon(QStringLiteral("chevron-up")));
	m_expandButton->setToolTip(tr("Expand the script workbench over the viewports."));
	m_expandButton->setAccessibleName(tr("Expand Map Script Workbench"));
	m_expandButton->setCheckable(true);
	connect(m_expandButton, &QToolButton::clicked, this, [this](bool checked) {
		setExpanded(checked);
		Q_EMIT expandToggled(checked);
	});
	row1->addWidget(m_expandButton);

	m_closeButton = new QToolButton(headerFrame);
	m_closeButton->setIcon(studioIcon(QStringLiteral("close")));
	m_closeButton->setToolTip(tr("Hide the Map Script workbench."));
	m_closeButton->setAccessibleName(tr("Close Map Script Workbench"));
	connect(m_closeButton, &QToolButton::clicked, this, &LevelScriptWorkbench::closeRequested);
	row1->addWidget(m_closeButton);

	headerLayout->addLayout(row1);

	// --- Row 2: Scope filters, focus badge, search, display options, graph nav ---
	auto* row2 = new QHBoxLayout();
	row2->setContentsMargins(0, 0, 0, 0);
	row2->setSpacing(6);

	auto* scopeGroup = new QHBoxLayout();
	scopeGroup->setContentsMargins(0, 0, 0, 0);
	scopeGroup->setSpacing(0);
	m_scopeAllButton = makeSegmentButton(tr("All"), QStringLiteral("first"), headerFrame);
	m_scopeStartButton = makeSegmentButton(tr("Map Start"), QString(), headerFrame);
	m_scopeFocusButton = makeSegmentButton(tr("Focus"), QString(), headerFrame);
	m_scopeProblemsButton = makeSegmentButton(tr("Problems"), QStringLiteral("last"), headerFrame);
	m_scopeAllButton->setToolTip(tr("Show all map script flows, triggers, animation hooks, and helpers."));
	m_scopeStartButton->setToolTip(tr("Show only flows reachable from worldspawn and global main()."));
	m_scopeFocusButton->setToolTip(tr("Show the upstream and downstream neighbourhood of the focused node or map selection."));
	m_scopeProblemsButton->setToolTip(tr("Show only nodes and flows linked to script errors or warnings."));
	connect(m_scopeAllButton, &QToolButton::clicked, this, [this]() { setScope(LevelScriptGraphScope::All); });
	connect(m_scopeStartButton, &QToolButton::clicked, this, [this]() { setScope(LevelScriptGraphScope::FromStart); });
	connect(m_scopeFocusButton, &QToolButton::clicked, this, [this]() { setScope(LevelScriptGraphScope::Focus); });
	connect(m_scopeProblemsButton, &QToolButton::clicked, this, [this]() { setScope(LevelScriptGraphScope::Problems); });
	scopeGroup->addWidget(m_scopeAllButton);
	scopeGroup->addWidget(m_scopeStartButton);
	scopeGroup->addWidget(m_scopeFocusButton);
	scopeGroup->addWidget(m_scopeProblemsButton);
	row2->addLayout(scopeGroup);

	m_focusChipButton = new QToolButton(headerFrame);
	m_focusChipButton->setProperty("filterChip", true);
	m_focusChipButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_focusChipButton->setIcon(studioIcon(QStringLiteral("close"), StudioIconTone::Muted));
	m_focusChipButton->setToolTip(tr("Click to clear focus filter and return to All flows."));
	m_focusChipButton->setVisible(false);
	connect(m_focusChipButton, &QToolButton::clicked, this, &LevelScriptWorkbench::clearFocusFilter);
	row2->addWidget(m_focusChipButton);

	m_searchEdit = new QLineEdit(headerFrame);
	m_searchEdit->setPlaceholderText(tr("Filter functions, entities, hooks…"));
	m_searchEdit->setClearButtonEnabled(true);
	m_searchEdit->setMaximumWidth(280);
	m_searchEdit->setAccessibleName(tr("Filter Map Script"));
	connect(m_searchEdit, &QLineEdit::textChanged, this, [this]() { m_searchTimer->start(); });
	row2->addWidget(m_searchEdit, 1);

	m_optionsButton = new QToolButton(headerFrame);
	m_optionsButton->setIcon(studioIcon(QStringLiteral("filter")));
	m_optionsButton->setText(tr("Display"));
	m_optionsButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_optionsButton->setPopupMode(QToolButton::InstantPopup);
	m_optionsButton->setAccessibleName(tr("Flow Chart Display Options"));

	auto* optMenu = new QMenu(m_optionsButton);
	const auto addToggle = [&](const QString& label, bool initial, auto handler) -> QAction* {
		QAction* action = optMenu->addAction(label);
		action->setCheckable(true);
		action->setChecked(initial);
		connect(action, &QAction::toggled, this, handler);
		return action;
	};
	m_optEntitiesAction = addToggle(tr("Entity Targets & Refs"), m_options.includeEntityTargets, [this](bool on) {
		m_options.includeEntityTargets = on;
		rebuildGraph(true);
	});
	m_optGroupEntitiesAction = addToggle(tr("Group Bulk Entity Refs (>3)"), m_options.groupEntityTargets, [this](bool on) {
		m_options.groupEntityTargets = on;
		rebuildGraph(true);
	});
	m_optAnimHooksAction = addToggle(tr("Animation Frame Hooks (.def)"), m_options.includeAnimHooks, [this](bool on) {
		m_options.includeAnimHooks = on;
		rebuildGraph(true);
	});
	m_optExternalAction = addToggle(tr("External Script Modules"), m_options.includeExternalFunctions, [this](bool on) {
		m_options.includeExternalFunctions = on;
		rebuildGraph(true);
	});
	m_optUtilityExternalAction = addToggle(tr("Utility Helpers (aiSpeak, …)"), m_options.includeUtilityExternalCalls, [this](bool on) {
		m_options.includeUtilityExternalCalls = on;
		rebuildGraph(true);
	});
	m_optVariablesAction = addToggle(tr("Global & Namespace Variables"), m_options.includeVariables, [this](bool on) {
		m_options.includeVariables = on;
		rebuildGraph(true);
	});
	m_optUnreferencedAction = addToggle(tr("Unreferenced Functions"), m_options.includeUnreferencedFunctions, [this](bool on) {
		m_options.includeUnreferencedFunctions = on;
		rebuildGraph(true);
	});
	optMenu->addSeparator();
	m_optFollowSelectionAction = addToggle(tr("Follow Map Selection"), m_followMapSelection, [this](bool on) {
		m_followMapSelection = on;
		if (on && m_lastMapEntityId >= 0) {
			syncMapSelection(m_lastMapEntityId);
		}
	});
	m_optionsButton->setMenu(optMenu);
	row2->addWidget(m_optionsButton);

	row2->addWidget(makeVerticalDivider(headerFrame));

	m_fitButton = new QToolButton(headerFrame);
	m_fitButton->setIcon(studioIcon(QStringLiteral("frame")));
	m_fitButton->setText(tr("Fit"));
	m_fitButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_fitButton->setToolTip(tr("Fit the flow chart cleanly to view (F)."));
	connect(m_fitButton, &QToolButton::clicked, this, [this]() { m_graphView->fitToView(); });
	row2->addWidget(m_fitButton);

	m_wholeButton = new QToolButton(headerFrame);
	m_wholeButton->setIcon(studioIcon(QStringLiteral("search")));
	m_wholeButton->setText(tr("Whole"));
	m_wholeButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_wholeButton->setToolTip(tr("Zoom out to show the entire graph (0)."));
	connect(m_wholeButton, &QToolButton::clicked, this, [this]() { m_graphView->showWholeGraph(); });
	row2->addWidget(m_wholeButton);

	m_resetLayoutButton = new QToolButton(headerFrame);
	m_resetLayoutButton->setIcon(studioIcon(QStringLiteral("refresh")));
	m_resetLayoutButton->setToolTip(tr("Reset dragged node positions."));
	m_resetLayoutButton->setAccessibleName(tr("Reset Node Layout"));
	connect(m_resetLayoutButton, &QToolButton::clicked, this, [this]() { m_graphView->resetLayout(); });
	row2->addWidget(m_resetLayoutButton);

	headerLayout->addLayout(row2);
	rootLayout->addWidget(headerFrame);

	// --- Main horizontal splitter: Graph / Outline on left, Inspector + Source on right ---
	m_bodySplitter = new QSplitter(Qt::Horizontal, this);
	m_bodySplitter->setChildrenCollapsible(false);

	m_leftStack = new QStackedWidget(m_bodySplitter);

	// Left page 0: Interactive Flow Chart.
	m_graphView = new LevelScriptGraphView(m_leftStack);
	connect(m_graphView, &LevelScriptGraphView::selectionChanged, this, [this](const QString& nodeId) {
		if (!m_updatingSelection) {
			Q_UNUSED(nodeId);
			updateDetailPane();
		}
	});
	connect(m_graphView, &LevelScriptGraphView::openInCodeRequested, this, &LevelScriptWorkbench::openInCodeRequested);
	connect(m_graphView, &LevelScriptGraphView::selectEntitiesRequested, this, &LevelScriptWorkbench::selectEntitiesRequested);
	connect(m_graphView, &LevelScriptGraphView::createFunctionRequested, this, &LevelScriptWorkbench::createFunctionRequested);
	connect(m_graphView, &LevelScriptGraphView::assignFunctionToSelectionRequested, this, &LevelScriptWorkbench::assignFunctionToSelectionRequested);
	connect(m_graphView, &LevelScriptGraphView::focusNodeRequested, this, &LevelScriptWorkbench::focusNode);
	m_leftStack->addWidget(m_graphView);

	// Left page 1: Tabbed Outline Explorer.
	m_outlineTabs = new QTabWidget(m_leftStack);
	m_outlineTabs->setDocumentMode(true);
	m_outlineTabs->setAccessibleName(tr("Map Script Outline"));

	m_functionsTree = makeOutlineTree({tr("Function"), tr("Namespace"), tr("Flow"), tr("Line")}, tr("Script Functions"), m_outlineTabs);
	m_callsTree = makeOutlineTree({tr("Entity"), tr("Key"), tr("Function"), tr("Status")}, tr("Entity Script Calls"), m_outlineTabs);
	m_refsTree = makeOutlineTree({tr("Entity"), tr("Function"), tr("Action"), tr("Line")}, tr("Script Entity References"), m_outlineTabs);
	m_animHooksTree = makeOutlineTree({tr("Model / Anim"), tr("Frames"), tr("Function"), tr("Def File")}, tr("Animation Frame Hooks"), m_outlineTabs);
	m_issuesTree = makeOutlineTree({tr("Severity"), tr("Code"), tr("Message"), tr("Location")}, tr("Map Script Issues"), m_outlineTabs);

	m_outlineTabs->addTab(m_functionsTree, tr("Functions"));
	m_outlineTabs->addTab(m_callsTree, tr("Entity Calls"));
	m_outlineTabs->addTab(m_refsTree, tr("Entity Refs"));
	m_outlineTabs->addTab(m_animHooksTree, tr("Anim Hooks"));
	m_outlineTabs->addTab(m_issuesTree, tr("Issues"));

	const auto wireTree = [this](QTreeWidget* tree) {
		connect(tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
			if (!current || m_updatingSelection) {
				return;
			}
			const QString nodeId = current->data(0, kNodeIdRole).toString();
			if (!nodeId.isEmpty()) {
				selectNodeEverywhere(nodeId, false);
			}
		});
		connect(tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
			onOutlineItemActivated(item);
		});
		connect(tree, &QTreeWidget::customContextMenuRequested, this, [this, tree](const QPoint& pos) {
			onOutlineContextMenu(tree, pos);
		});
	};
	wireTree(m_functionsTree);
	wireTree(m_callsTree);
	wireTree(m_refsTree);
	wireTree(m_animHooksTree);
	wireTree(m_issuesTree);

	m_leftStack->addWidget(m_outlineTabs);
	m_bodySplitter->addWidget(m_leftStack);

	// Right pane: Selected Node Inspector + Connections + Live Syntax-Highlighted Source Preview.
	m_detailPane = new QWidget(m_bodySplitter);
	m_detailPane->setMinimumWidth(290);
	auto* detailLayout = new QVBoxLayout(m_detailPane);
	detailLayout->setContentsMargins(8, 6, 8, 6);
	detailLayout->setSpacing(6);

	m_detailKindLabel = new QLabel(m_detailPane);
	m_detailKindLabel->setObjectName(QStringLiteral("sectionLabel"));
	detailLayout->addWidget(m_detailKindLabel);

	m_detailTitleLabel = new QLabel(m_detailPane);
	m_detailTitleLabel->setObjectName(QStringLiteral("cardTitle"));
	m_detailTitleLabel->setWordWrap(true);
	m_detailTitleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	detailLayout->addWidget(m_detailTitleLabel);

	m_detailSubtitleLabel = new QLabel(m_detailPane);
	m_detailSubtitleLabel->setObjectName(QStringLiteral("panelMeta"));
	m_detailSubtitleLabel->setWordWrap(true);
	m_detailSubtitleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	detailLayout->addWidget(m_detailSubtitleLabel);

	m_detailNoticeLabel = new QLabel(m_detailPane);
	m_detailNoticeLabel->setWordWrap(true);
	m_detailNoticeLabel->setVisible(false);
	detailLayout->addWidget(m_detailNoticeLabel);

	// Contextual node action buttons.
	auto* actionRow = new QHBoxLayout();
	actionRow->setContentsMargins(0, 0, 0, 0);
	actionRow->setSpacing(4);

	m_detailOpenButton = new QPushButton(studioIcon(QStringLiteral("code")), tr("Open in Code"), m_detailPane);
	connect(m_detailOpenButton, &QPushButton::clicked, this, [this]() {
		if (const LevelScriptGraphNode* n = m_graph.node(selectedNodeId()); n && (!n->scriptPath.isEmpty() || !n->virtualPath.isEmpty())) {
			Q_EMIT openInCodeRequested(n->scriptPath, n->archivePath, n->virtualPath, std::max(1, n->line), std::max(1, n->column));
		}
	});
	actionRow->addWidget(m_detailOpenButton);

	m_detailFocusButton = new QPushButton(studioIcon(QStringLiteral("filter")), tr("Focus Flow"), m_detailPane);
	connect(m_detailFocusButton, &QPushButton::clicked, this, [this]() {
		const QString id = selectedNodeId();
		if (!id.isEmpty()) {
			focusNode(id);
		}
	});
	actionRow->addWidget(m_detailFocusButton);

	m_detailSelectMapButton = new QPushButton(studioIcon(QStringLiteral("crosshair")), tr("Select in Map"), m_detailPane);
	connect(m_detailSelectMapButton, &QPushButton::clicked, this, [this]() {
		if (const LevelScriptGraphNode* n = m_graph.node(selectedNodeId())) {
			QVector<int> ids = n->entityIds;
			if (ids.isEmpty() && n->entityId >= 0) {
				ids << n->entityId;
			}
			if (!ids.isEmpty()) {
				Q_EMIT selectEntitiesRequested(ids, true);
			}
		}
	});
	actionRow->addWidget(m_detailSelectMapButton);

	m_detailCreateStubButton = new QPushButton(studioIcon(QStringLiteral("plus")), tr("Create Stub"), m_detailPane);
	setButtonVariant(m_detailCreateStubButton, QStringLiteral("primary"));
	connect(m_detailCreateStubButton, &QPushButton::clicked, this, [this]() {
		if (const LevelScriptGraphNode* n = m_graph.node(selectedNodeId()); n && n->canCreateFunction) {
			Q_EMIT createFunctionRequested(n->qualifiedName.isEmpty() ? n->title : n->qualifiedName);
		}
	});
	actionRow->addWidget(m_detailCreateStubButton);

	m_detailAssignButton = new QPushButton(studioIcon(QStringLiteral("link")), tr("Assign call"), m_detailPane);
	m_detailAssignButton->setToolTip(tr("Set the selected map entity's call key to this function."));
	connect(m_detailAssignButton, &QPushButton::clicked, this, [this]() {
		if (const LevelScriptGraphNode* n = m_graph.node(selectedNodeId()); n && !n->qualifiedName.isEmpty()) {
			Q_EMIT assignFunctionToSelectionRequested(n->qualifiedName);
		}
	});
	actionRow->addWidget(m_detailAssignButton);
	actionRow->addStretch(1);
	detailLayout->addLayout(actionRow);

	// Vertical splitter inside detail pane: Connections on top, Live Source Preview below.
	auto* detailSplit = new QSplitter(Qt::Vertical, m_detailPane);
	detailSplit->setChildrenCollapsible(false);

	auto* connWidget = new QWidget(detailSplit);
	auto* connLayout = new QHBoxLayout(connWidget);
	connLayout->setContentsMargins(0, 0, 0, 0);
	connLayout->setSpacing(6);

	auto* upBox = new QVBoxLayout();
	upBox->setContentsMargins(0, 0, 0, 0);
	upBox->setSpacing(3);
	m_upstreamHeader = new QLabel(tr("UPSTREAM (0)"), connWidget);
	m_upstreamHeader->setObjectName(QStringLiteral("sectionLabel"));
	upBox->addWidget(m_upstreamHeader);
	m_upstreamList = new QListWidget(connWidget);
	m_upstreamList->setAccessibleName(tr("Upstream Script Connections"));
	m_upstreamList->setMinimumHeight(60);
	connect(m_upstreamList, &QListWidget::itemClicked, this, &LevelScriptWorkbench::onConnectionItemActivated);
	connect(m_upstreamList, &QListWidget::itemActivated, this, &LevelScriptWorkbench::onConnectionItemActivated);
	upBox->addWidget(m_upstreamList);
	connLayout->addLayout(upBox, 1);

	auto* downBox = new QVBoxLayout();
	downBox->setContentsMargins(0, 0, 0, 0);
	downBox->setSpacing(3);
	m_downstreamHeader = new QLabel(tr("DOWNSTREAM (0)"), connWidget);
	m_downstreamHeader->setObjectName(QStringLiteral("sectionLabel"));
	downBox->addWidget(m_downstreamHeader);
	m_downstreamList = new QListWidget(connWidget);
	m_downstreamList->setAccessibleName(tr("Downstream Script Connections"));
	m_downstreamList->setMinimumHeight(60);
	connect(m_downstreamList, &QListWidget::itemClicked, this, &LevelScriptWorkbench::onConnectionItemActivated);
	connect(m_downstreamList, &QListWidget::itemActivated, this, &LevelScriptWorkbench::onConnectionItemActivated);
	downBox->addWidget(m_downstreamList);
	connLayout->addLayout(downBox, 1);
	detailSplit->addWidget(connWidget);

	auto* sourceWidget = new QWidget(detailSplit);
	auto* sourceLayout = new QVBoxLayout(sourceWidget);
	sourceLayout->setContentsMargins(0, 0, 0, 0);
	sourceLayout->setSpacing(3);

	m_sourceHeaderLabel = new QLabel(tr("SOURCE PREVIEW"), sourceWidget);
	m_sourceHeaderLabel->setObjectName(QStringLiteral("sectionLabel"));
	sourceLayout->addWidget(m_sourceHeaderLabel);

	m_sourcePreview = new QPlainTextEdit(sourceWidget);
	m_sourcePreview->setReadOnly(true);
	m_sourcePreview->setLineWrapMode(QPlainTextEdit::NoWrap);
	{
		const QFont mono = studioMonospaceFont();
		m_sourcePreview->setFont(mono);
		m_sourcePreview->setTabStopDistance(QFontMetricsF(mono).horizontalAdvance(QLatin1Char(' ')) * 4.0);
	}
	m_sourcePreview->setAccessibleName(tr("Map Script Source Preview"));
	m_sourcePreview->setPlaceholderText(tr("Select a script function or hook to inspect its source."));
	m_syntaxHighlighter = new StudioSyntaxHighlighter(m_sourcePreview->document());
	m_syntaxHighlighter->setLanguage(StudioLanguage::Doom3Script);
	m_syntaxHighlighter->showIn(m_sourcePreview);
	sourceLayout->addWidget(m_sourcePreview, 1);
	detailSplit->addWidget(sourceWidget);
	detailSplit->setStretchFactor(0, 2);
	detailSplit->setStretchFactor(1, 3);
	detailSplit->setSizes({115, 220});

	detailLayout->addWidget(detailSplit, 1);
	m_bodySplitter->addWidget(m_detailPane);
	m_bodySplitter->setStretchFactor(0, 3);
	m_bodySplitter->setStretchFactor(1, 2);
	m_bodySplitter->setSizes({680, 380});

	rootLayout->addWidget(m_bodySplitter, 1);
}

void LevelScriptWorkbench::setData(const LevelMapDocument* document, const LevelMapScriptReport& report)
{
	m_document = document;
	m_report = report;

	loadSourcePreviewDocument();
	updateHeaderSummary();
	rebuildGraph(true);
	rebuildOutline();
	updateDetailPane();
}

void LevelScriptWorkbench::clearData()
{
	m_document = nullptr;
	m_report = {};
	m_graph = {};
	m_loadedScriptKey.clear();
	m_lastMapEntityId = -1;
	m_sourcePreview->clear();
	m_graphView->clearGraph(tr("Open an idTech4 map (Doom 3, Quake 4, or Prey) to inspect its map script."));
	updateHeaderSummary();
	rebuildOutline();
	updateDetailPane();
}

void LevelScriptWorkbench::syncMapSelection(int entityId)
{
	m_lastMapEntityId = entityId;
	if (!m_followMapSelection || !m_report.idTech4 || entityId < 0) {
		return;
	}
	if (m_options.scope == LevelScriptGraphScope::Focus) {
		m_options.focusEntityId = entityId;
		m_options.focusNodeId.clear();
		m_options.focusFunction.clear();
		rebuildGraph(false);
		updateScopeControls();
		updateDetailPane();
		return;
	}
	const int idx = m_graph.nodeForEntity(entityId);
	if (idx >= 0) {
		selectNodeEverywhere(m_graph.nodes.at(idx).id, true);
	}
}

void LevelScriptWorkbench::setViewMode(ViewMode mode)
{
	if (m_viewMode == mode) {
		updateModeControls();
		return;
	}
	m_viewMode = mode;
	updateModeControls();
}

void LevelScriptWorkbench::setScope(LevelScriptGraphScope scope)
{
	if (scope == LevelScriptGraphScope::Focus && m_options.focusNodeId.isEmpty() && m_options.focusEntityId < 0
		&& m_options.focusFunction.isEmpty()) {
		const QString selected = selectedNodeId();
		if (!selected.isEmpty()) {
			m_options.focusNodeId = selected;
		} else if (m_lastMapEntityId >= 0) {
			m_options.focusEntityId = m_lastMapEntityId;
		} else if (!m_report.startFunctions.isEmpty() && m_report.startFunctions.first() < m_report.functions.size()) {
			m_options.focusFunction = m_report.functions.at(m_report.startFunctions.first()).qualifiedName;
		}
	}
	m_options.scope = scope;
	updateScopeControls();
	rebuildGraph(true);
	updateDetailPane();
}

void LevelScriptWorkbench::setSearchText(const QString& text)
{
	m_searchTimer->stop();
	if (m_searchEdit && m_searchEdit->text() != text) {
		m_searchEdit->setText(text);
	}
	const QString trimmed = text.trimmed();
	if (m_options.searchText != trimmed) {
		m_options.searchText = trimmed;
		rebuildGraph(true);
		rebuildOutline();
	}
}

void LevelScriptWorkbench::setExpanded(bool expanded)
{
	m_expanded = expanded;
	if (m_expandButton) {
		m_expandButton->setChecked(expanded);
		m_expandButton->setIcon(studioIcon(expanded ? QStringLiteral("chevron-down") : QStringLiteral("chevron-up")));
		m_expandButton->setToolTip(expanded
				? tr("Restore split view alongside the 3D/2D viewports.")
				: tr("Expand the script workbench over the viewports."));
	}
}

void LevelScriptWorkbench::focusEntity(int entityId)
{
	m_lastMapEntityId = entityId;
	m_options.scope = LevelScriptGraphScope::Focus;
	m_options.focusEntityId = entityId;
	m_options.focusNodeId.clear();
	m_options.focusFunction.clear();
	if (m_viewMode == ViewMode::Outline) {
		setViewMode(ViewMode::Split);
	}
	updateScopeControls();
	rebuildGraph(false);
	const int idx = m_graph.nodeForEntity(entityId);
	if (idx >= 0) {
		selectNodeEverywhere(m_graph.nodes.at(idx).id, true);
	}
	updateDetailPane();
}

void LevelScriptWorkbench::focusFunction(const QString& qualifiedName)
{
	m_options.scope = LevelScriptGraphScope::Focus;
	m_options.focusFunction = qualifiedName;
	m_options.focusNodeId.clear();
	m_options.focusEntityId = -1;
	if (m_viewMode == ViewMode::Outline) {
		setViewMode(ViewMode::Split);
	}
	updateScopeControls();
	rebuildGraph(false);
	const int idx = m_graph.nodeForFunction(qualifiedName);
	if (idx >= 0) {
		selectNodeEverywhere(m_graph.nodes.at(idx).id, true);
	}
	updateDetailPane();
}

void LevelScriptWorkbench::focusNode(const QString& nodeId)
{
	if (nodeId.isEmpty()) {
		return;
	}
	m_options.scope = LevelScriptGraphScope::Focus;
	m_options.focusNodeId = nodeId;
	m_options.focusEntityId = -1;
	m_options.focusFunction.clear();
	if (m_viewMode == ViewMode::Outline) {
		setViewMode(ViewMode::Split);
	}
	updateScopeControls();
	rebuildGraph(false);
	selectNodeEverywhere(nodeId, true);
	updateDetailPane();
}

void LevelScriptWorkbench::setGraphOption(bool includeEntities, bool groupEntities, bool includeAnimHooks, bool includeExternal,
	bool includeUtilityExternal, bool includeVariables, bool includeUnreferenced)
{
	m_options.includeEntityTargets = includeEntities;
	m_options.groupEntityTargets = groupEntities;
	m_options.includeAnimHooks = includeAnimHooks;
	m_options.includeExternalFunctions = includeExternal;
	m_options.includeUtilityExternalCalls = includeUtilityExternal;
	m_options.includeVariables = includeVariables;
	m_options.includeUnreferencedFunctions = includeUnreferenced;

	if (m_optEntitiesAction) {
		m_optEntitiesAction->setChecked(includeEntities);
	}
	if (m_optGroupEntitiesAction) {
		m_optGroupEntitiesAction->setChecked(groupEntities);
	}
	if (m_optAnimHooksAction) {
		m_optAnimHooksAction->setChecked(includeAnimHooks);
	}
	if (m_optExternalAction) {
		m_optExternalAction->setChecked(includeExternal);
	}
	if (m_optUtilityExternalAction) {
		m_optUtilityExternalAction->setChecked(includeUtilityExternal);
	}
	if (m_optVariablesAction) {
		m_optVariablesAction->setChecked(includeVariables);
	}
	if (m_optUnreferencedAction) {
		m_optUnreferencedAction->setChecked(includeUnreferenced);
	}
	rebuildGraph(true);
}

bool LevelScriptWorkbench::exportSvgToFile(const QString& path, bool darkTheme, QString* error) const
{
	const QString svg = levelScriptGraphSvg(m_graph, darkTheme);
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}
	const QByteArray bytes = svg.toUtf8();
	if (file.write(bytes) != bytes.size() || !file.commit()) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}
	return true;
}

QString LevelScriptWorkbench::selectedNodeId() const
{
	return m_graphView ? m_graphView->selectedNodeId() : QString();
}

void LevelScriptWorkbench::changeEvent(QEvent* event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::ApplicationFontChange || event->type() == QEvent::FontChange) {
		if (m_sourcePreview) {
			const QFont mono = studioMonospaceFont();
			m_sourcePreview->setFont(mono);
			m_sourcePreview->setTabStopDistance(QFontMetricsF(mono).horizontalAdvance(QLatin1Char(' ')) * 4.0);
		}
	}
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange
		|| event->type() == QEvent::StyleChange) {
		applySyntaxTheme();
		updateHeaderSummary();
		updateDetailPane();
	}
}

void LevelScriptWorkbench::rebuildGraph(bool preserveSelection)
{
	const QString prevSelected = preserveSelection ? selectedNodeId() : QString();
	if (!m_document || !m_report.idTech4) {
		m_graph = {};
		m_graphView->clearGraph(tr("Open an idTech4 map (Doom 3, Quake 4, or Prey) to view its script flow chart."));
		updateScopeControls();
		return;
	}
	m_graph = buildLevelScriptGraph(*m_document, m_report, m_options);
	if (m_graph.nodes.isEmpty()) {
		QString emptyMsg;
		if (m_options.scope == LevelScriptGraphScope::Problems) {
			emptyMsg = tr("No script problems found. Switch scope to All or Map Start to inspect flows.");
		} else if (!m_options.searchText.isEmpty()) {
			emptyMsg = tr("No script functions, entities, or hooks match \"%1\".").arg(m_options.searchText);
		} else if (!m_report.scriptFound && m_report.calls.isEmpty()) {
			emptyMsg = tr("No companion map script yet. Click Create Script… to generate a map namespace and main().");
		} else {
			emptyMsg = tr("No script nodes match the current scope and display filters.");
		}
		m_graphView->clearGraph(emptyMsg);
		updateScopeControls();
		return;
	}

	const QString layoutKey = QStringLiteral("%1|%2|%3|%4")
								  .arg(m_report.scriptPath, levelScriptGraphScopeId(m_options.scope),
									  m_graph.focusNodeId, m_options.searchText);
	m_updatingSelection = true;
	m_graphView->setGraph(m_graph, layoutKey);
	if (!prevSelected.isEmpty() && m_graph.indexOfNode(prevSelected) >= 0) {
		m_graphView->selectNode(prevSelected, false);
	} else if (!m_graph.focusNodeId.isEmpty() && m_graph.indexOfNode(m_graph.focusNodeId) >= 0) {
		m_graphView->selectNode(m_graph.focusNodeId, true);
	} else if (!m_graph.nodes.isEmpty()) {
		m_graphView->selectIndex(0, false);
	}
	m_updatingSelection = false;
	updateScopeControls();
}

void LevelScriptWorkbench::rebuildOutline()
{
	m_functionsTree->clear();
	m_callsTree->clear();
	m_refsTree->clear();
	m_animHooksTree->clear();
	m_issuesTree->clear();

	if (!m_report.idTech4) {
		m_outlineTabs->setTabText(0, tr("Functions"));
		m_outlineTabs->setTabText(1, tr("Entity Calls"));
		m_outlineTabs->setTabText(2, tr("Entity Refs"));
		m_outlineTabs->setTabText(3, tr("Anim Hooks"));
		m_outlineTabs->setTabText(4, tr("Issues"));
		return;
	}

	const QString needle = m_options.searchText;

	// 1. Functions (companion script first, then called externals).
	int fnShown = 0;
	for (const LevelMapScriptFunction& fn : m_report.functions) {
		const qsizetype sep = fn.qualifiedName.lastIndexOf(QStringLiteral("::"));
		const QString ns = sep >= 0 ? fn.qualifiedName.left(sep) : QString();
		const QString shortName = sep >= 0 ? fn.qualifiedName.mid(sep + 2) : fn.qualifiedName;
		if (!matchesNeedle(needle, {fn.qualifiedName, fn.name, ns, fn.path})) {
			continue;
		}
		QStringList flowTags;
		if (fn.isEntryPoint) {
			flowTags << tr("Entry");
		}
		if (fn.source != 0) {
			flowTags << tr("External");
		}
		if (!fn.calledByEntities.isEmpty()) {
			flowTags << tr("%1 ent call").arg(fn.calledByEntities.size());
		}
		if (!fn.animHookIndexes.isEmpty()) {
			flowTags << tr("%1 anim").arg(fn.animHookIndexes.size());
		}
		if (!fn.callees.isEmpty()) {
			flowTags << tr("-> %1 fn").arg(fn.callees.size());
		}
		if (!fn.entityIds.isEmpty()) {
			flowTags << tr("%1 ents").arg(fn.entityIds.size());
		}
		auto* item = new QTreeWidgetItem(m_functionsTree);
		item->setText(0, shortName);
		item->setText(1, ns.isEmpty() ? tr("(global)") : ns);
		item->setText(2, flowTags.join(QStringLiteral(" · ")));
		item->setText(3, fn.line > 0 ? QString::number(fn.line) : QStringLiteral("—"));
		item->setIcon(0, studioIcon(QStringLiteral("code"), fn.isEntryPoint ? StudioIconTone::Accent : StudioIconTone::Normal));
		item->setData(0, kNodeIdRole, QStringLiteral("fn:%1").arg(fn.qualifiedName));
		item->setData(0, kPathRole, fn.path);
		item->setData(0, kArchivePathRole, fn.archivePath);
		item->setData(0, kVirtualPathRole, fn.virtualPath);
		item->setData(0, kLineRole, fn.line);
		item->setData(0, kColumnRole, fn.column);
		item->setData(0, kEntityIdsRole, entityIdsToVariant(fn.entityIds));
		item->setData(0, kFunctionNameRole, fn.qualifiedName);
		++fnShown;
	}

	// 2. Entity Calls.
	int callsShown = 0;
	for (const LevelMapScriptCall& call : m_report.calls) {
		const QString entDisplay = call.entityName.isEmpty()
			? QStringLiteral("%1 #%2").arg(call.className).arg(call.entityId)
			: QStringLiteral("%1 (%2)").arg(call.entityName, call.className);
		if (!matchesNeedle(needle, {call.entityName, call.className, call.key, call.value, call.functionQualifiedName})) {
			continue;
		}
		auto* item = new QTreeWidgetItem(m_callsTree);
		item->setText(0, entDisplay);
		item->setText(1, call.key);
		item->setText(2, call.arguments.isEmpty() ? call.value
												 : QStringLiteral("%1 %2").arg(call.value, call.arguments.join(QLatin1Char(' '))));
		QString status;
		StudioIconTone tone = StudioIconTone::Normal;
		QString iconName = QStringLiteral("link");
		if (call.objectMethod) {
			status = tr("Object method");
			tone = StudioIconTone::Muted;
		} else if (call.resolved) {
			status = tr("Resolved (L%1)").arg(call.line);
			tone = StudioIconTone::Success;
			iconName = QStringLiteral("check");
		} else {
			status = tr("Missing");
			tone = call.worldspawn ? StudioIconTone::Danger : StudioIconTone::Warning;
			iconName = call.worldspawn ? QStringLiteral("error") : QStringLiteral("warning");
		}
		item->setText(3, status);
		item->setIcon(0, studioIcon(iconName, tone));
		item->setData(0, kNodeIdRole, call.worldspawn ? QStringLiteral("start:worldspawn") : QStringLiteral("entity:%1").arg(call.entityId));
		item->setData(0, kPathRole, call.path);
		item->setData(0, kArchivePathRole, call.archivePath);
		item->setData(0, kVirtualPathRole, call.virtualPath);
		item->setData(0, kLineRole, call.line);
		item->setData(0, kColumnRole, call.column);
		item->setData(0, kEntityIdsRole, entityIdsToVariant(call.entityId >= 0 ? QVector<int>{call.entityId} : QVector<int>{}));
		item->setData(0, kFunctionNameRole, call.resolved ? call.functionQualifiedName : call.value);
		item->setData(0, kCanCreateRole, call.canCreateFunction);
		++callsShown;
	}

	// 3. Entity References.
	int refsShown = 0;
	for (const LevelMapScriptEntityReference& ref : m_report.entityReferences) {
		const QString refName = ref.prefixMatch ? (ref.name + QLatin1Char('*')) : (QLatin1Char('$') + ref.name);
		if (!matchesNeedle(needle, {ref.name, ref.functionQualifiedName, ref.action})) {
			continue;
		}
		auto* item = new QTreeWidgetItem(m_refsTree);
		item->setText(0, refName);
		item->setText(1, ref.functionQualifiedName.isEmpty() ? tr("(top-level)") : ref.functionQualifiedName);
		QString actionText = ref.action;
		if (ref.prefixMatch) {
			actionText = tr("getEntity* (%1 matched)").arg(ref.matchedEntityIds.size());
		} else if (ref.triggered) {
			actionText = tr("sys.trigger");
		} else if (ref.runtimeEntity) {
			actionText = tr("runtime entity");
		} else if (!ref.resolved) {
			actionText = tr("missing in map");
		} else if (actionText.isEmpty()) {
			actionText = tr("reference");
		}
		item->setText(2, actionText);
		item->setText(3, QString::number(ref.line));
		StudioIconTone tone = StudioIconTone::Normal;
		QString icon = QStringLiteral("crosshair");
		if (!ref.resolved && !ref.runtimeEntity) {
			tone = StudioIconTone::Warning;
			icon = QStringLiteral("warning");
		} else if (ref.triggered) {
			tone = StudioIconTone::Accent;
		}
		item->setIcon(0, studioIcon(icon, tone));

		QString nodeId;
		if (ref.entityId >= 0) {
			const int idx = m_graph.nodeForEntity(ref.entityId);
			nodeId = idx >= 0 ? m_graph.nodes.at(idx).id : QStringLiteral("fn:%1").arg(ref.functionQualifiedName);
		} else if (!ref.resolved && !ref.runtimeEntity) {
			nodeId = QStringLiteral("missing:entity:%1").arg(ref.name.toCaseFolded());
		} else if (!ref.functionQualifiedName.isEmpty()) {
			nodeId = QStringLiteral("fn:%1").arg(ref.functionQualifiedName);
		}
		item->setData(0, kNodeIdRole, nodeId);
		item->setData(0, kPathRole, ref.path);
		item->setData(0, kArchivePathRole, m_report.scriptArchivePath);
		item->setData(0, kVirtualPathRole, m_report.scriptVirtualPath);
		item->setData(0, kLineRole, ref.line);
		item->setData(0, kColumnRole, ref.column);
		QVector<int> ids = ref.matchedEntityIds;
		if (ids.isEmpty() && ref.entityId >= 0) {
			ids << ref.entityId;
		}
		item->setData(0, kEntityIdsRole, entityIdsToVariant(ids));
		++refsShown;
	}

	// 4. Animation Frame Hooks (.def).
	int hooksShown = 0;
	for (int i = 0; i < m_report.animHooks.size(); ++i) {
		const LevelMapScriptAnimHook& hook = m_report.animHooks.at(i);
		const QString modelAnim = hook.animName.isEmpty()
			? hook.modelName
			: QStringLiteral("%1 / %2").arg(hook.modelName, hook.animName);
		if (!matchesNeedle(needle, {hook.modelName, hook.animName, hook.functionName, hook.functionQualifiedName, hook.defPath})) {
			continue;
		}
		auto* item = new QTreeWidgetItem(m_animHooksTree);
		item->setText(0, modelAnim);
		item->setText(1, hook.frames);
		item->setText(2, hook.resolved ? hook.functionQualifiedName : hook.functionName);
		item->setText(3, QStringLiteral("%1:%2").arg(QFileInfo(hook.defPath).fileName()).arg(hook.line));
		item->setIcon(0, studioIcon(QStringLiteral("film"), hook.resolved ? StudioIconTone::Accent : StudioIconTone::Warning));
		const QString modelKey = hook.modelName.isEmpty() ? QFileInfo(hook.defPath).completeBaseName() : hook.modelName;
		const QString animKey = hook.animName.isEmpty() ? QStringLiteral("anim") : hook.animName;
		item->setData(0, kNodeIdRole, QStringLiteral("anim:%1:%2").arg(modelKey, animKey));
		item->setData(0, kPathRole, hook.defPath);
		item->setData(0, kArchivePathRole, hook.archivePath);
		item->setData(0, kVirtualPathRole, hook.virtualPath);
		item->setData(0, kLineRole, hook.line);
		item->setData(0, kColumnRole, hook.column);
		item->setData(0, kFunctionNameRole, hook.resolved ? hook.functionQualifiedName : hook.functionName);
		++hooksShown;
	}

	// 5. Issues.
	int issuesShown = 0;
	for (const LevelMapScriptIssue& issue : m_report.issues) {
		if (!matchesNeedle(needle, {issue.code, issue.message, issue.functionName, issue.path})) {
			continue;
		}
		auto* item = new QTreeWidgetItem(m_issuesTree);
		const bool isErr = issue.severity == LevelMapIssueSeverity::Error;
		const bool isWarn = issue.severity == LevelMapIssueSeverity::Warning;
		item->setText(0, isErr ? tr("Error") : (isWarn ? tr("Warning") : tr("Info")));
		item->setText(1, issue.code);
		item->setText(2, issue.message);
		QString loc;
		if (!issue.path.isEmpty() && issue.line > 0) {
			loc = QStringLiteral("%1:%2").arg(QFileInfo(issue.path).fileName()).arg(issue.line);
		} else if (issue.entityId >= 0) {
			loc = tr("entity #%1").arg(issue.entityId);
		}
		item->setText(3, loc);
		item->setIcon(0, studioIcon(isErr ? QStringLiteral("error") : (isWarn ? QStringLiteral("warning") : QStringLiteral("info")),
								isErr ? StudioIconTone::Danger : (isWarn ? StudioIconTone::Warning : StudioIconTone::Muted)));
		QString nodeId;
		if (!issue.functionName.isEmpty()) {
			const int fnIdx = m_graph.nodeForFunction(issue.functionName);
			nodeId = fnIdx >= 0 ? m_graph.nodes.at(fnIdx).id : QStringLiteral("missing:fn:%1").arg(issue.functionName.toCaseFolded());
		} else if (issue.entityId >= 0) {
			const int entIdx = m_graph.nodeForEntity(issue.entityId);
			nodeId = entIdx >= 0 ? m_graph.nodes.at(entIdx).id : QString();
		}
		item->setData(0, kNodeIdRole, nodeId);
		item->setData(0, kPathRole, issue.path);
		item->setData(0, kArchivePathRole, issue.path == m_report.scriptPath ? m_report.scriptArchivePath : QString());
		item->setData(0, kVirtualPathRole, issue.path == m_report.scriptPath ? m_report.scriptVirtualPath : QString());
		item->setData(0, kLineRole, issue.line);
		item->setData(0, kColumnRole, issue.column);
		item->setData(0, kEntityIdsRole, entityIdsToVariant(issue.entityId >= 0 ? QVector<int>{issue.entityId} : QVector<int>{}));
		item->setData(0, kFunctionNameRole, issue.functionName);
		item->setData(0, kCanCreateRole, issue.canCreateFunction);
		++issuesShown;
	}

	m_outlineTabs->setTabText(0, tr("Functions (%1)").arg(fnShown));
	m_outlineTabs->setTabText(1, tr("Entity Calls (%1)").arg(callsShown));
	m_outlineTabs->setTabText(2, tr("Entity Refs (%1)").arg(refsShown));
	m_outlineTabs->setTabText(3, tr("Anim Hooks (%1)").arg(hooksShown));
	m_outlineTabs->setTabText(4, tr("Issues (%1)").arg(issuesShown));

	for (QTreeWidget* tree : {m_functionsTree, m_callsTree, m_refsTree, m_animHooksTree, m_issuesTree}) {
		tree->resizeColumnToContents(0);
		tree->resizeColumnToContents(1);
		tree->resizeColumnToContents(2);
		tree->setColumnWidth(0, std::min(270, tree->columnWidth(0) + 12));
		tree->setColumnWidth(1, std::min(150, tree->columnWidth(1) + 12));
		tree->setColumnWidth(2, std::min(240, tree->columnWidth(2) + 12));
	}
}

void LevelScriptWorkbench::updateHeaderSummary()
{
	if (!m_report.idTech4) {
		m_sourceLabel->setText(tr("Not an idTech4 map"));
		m_sourceLabel->setToolTip(QString());
		m_statsLabel->clear();
		m_createScriptButton->setVisible(false);
		m_addFunctionButton->setEnabled(false);
		m_openCodeButton->setEnabled(false);
		m_exportSvgButton->setEnabled(false);
		return;
	}

	m_createScriptButton->setVisible(!m_report.scriptFound);
	m_addFunctionButton->setEnabled(m_report.scriptFound && !m_report.scriptFromArchive);
	m_addFunctionButton->setToolTip(m_report.scriptFromArchive
			? tr("Script is inside a read-only .pk4 archive. Extract or create a loose override to add stubs.")
			: tr("Add a new function stub to the map script…"));
	m_openCodeButton->setEnabled(m_report.scriptFound);
	m_exportSvgButton->setEnabled(!m_graph.nodes.isEmpty());

	if (m_report.scriptFound) {
		const QString displayPath = !m_report.scriptVirtualPath.isEmpty()
			? m_report.scriptVirtualPath
			: QFileInfo(m_report.scriptPath).fileName();
		m_sourceLabel->setText(m_report.scriptFromArchive
				? tr("%1 [PK4]").arg(displayPath)
				: displayPath);
		m_sourceLabel->setToolTip(m_report.scriptFromArchive
				? tr("%1\nArchive: %2").arg(m_report.scriptVirtualPath, m_report.scriptArchivePath)
				: m_report.scriptPath);
	} else {
		m_sourceLabel->setText(tr("No map script"));
		m_sourceLabel->setToolTip(m_report.scriptPath);
	}

	int companionFns = 0;
	for (const LevelMapScriptFunction& fn : m_report.functions) {
		if (fn.source == 0) {
			++companionFns;
		}
	}
	const int errors = m_report.errorCount();
	const int warnings = m_report.warningCount();
	QStringList parts;
	parts << tr("%1 fns").arg(companionFns);
	parts << tr("%1 calls").arg(m_report.calls.size());
	if (!m_report.animHooks.isEmpty()) {
		parts << tr("%1 anim hooks").arg(m_report.animHooks.size());
	}
	if (errors > 0 || warnings > 0) {
		parts << tr("%1 issues").arg(errors + warnings);
	} else {
		parts << tr("0 issues");
	}
	m_statsLabel->setText(parts.join(QStringLiteral(" · ")));

	const StudioThemeColors& colors = currentStudioTheme().colors;
	QPalette statsPal = m_statsLabel->palette();
	if (errors > 0) {
		statsPal.setColor(QPalette::WindowText, colors.danger);
	} else if (warnings > 0) {
		statsPal.setColor(QPalette::WindowText, colors.warning);
	} else {
		statsPal.setColor(QPalette::WindowText, colors.textMuted);
	}
	m_statsLabel->setPalette(statsPal);
}

void LevelScriptWorkbench::updateModeControls()
{
	m_viewGraphButton->setChecked(m_viewMode == ViewMode::Graph);
	m_viewSplitButton->setChecked(m_viewMode == ViewMode::Split);
	m_viewOutlineButton->setChecked(m_viewMode == ViewMode::Outline);

	const bool showGraph = (m_viewMode == ViewMode::Graph || m_viewMode == ViewMode::Split);
	const bool showDetail = (m_viewMode == ViewMode::Split || m_viewMode == ViewMode::Outline);
	m_leftStack->setCurrentIndex(showGraph ? 0 : 1);
	m_detailPane->setVisible(showDetail);
	m_fitButton->setVisible(showGraph);
	m_wholeButton->setVisible(showGraph);
	m_resetLayoutButton->setVisible(showGraph);
	m_exportSvgButton->setEnabled(m_report.idTech4 && !m_graph.nodes.isEmpty());
}

void LevelScriptWorkbench::updateScopeControls()
{
	m_scopeAllButton->setChecked(m_options.scope == LevelScriptGraphScope::All);
	m_scopeStartButton->setChecked(m_options.scope == LevelScriptGraphScope::FromStart);
	m_scopeFocusButton->setChecked(m_options.scope == LevelScriptGraphScope::Focus);
	m_scopeProblemsButton->setChecked(m_options.scope == LevelScriptGraphScope::Problems);

	const int problemCount = m_report.errorCount() + m_report.warningCount();
	m_scopeProblemsButton->setText(problemCount > 0 ? tr("Problems (%1)").arg(problemCount) : tr("Problems"));

	if (m_options.scope == LevelScriptGraphScope::Focus && !m_graph.focusNodeId.isEmpty()) {
		const LevelScriptGraphNode* focused = m_graph.node(m_graph.focusNodeId);
		const QString label = focused ? focused->title : m_graph.focusNodeId;
		m_focusChipButton->setText(tr("Focus: %1").arg(label));
		m_focusChipButton->setVisible(true);
	} else {
		m_focusChipButton->setVisible(false);
	}
	m_exportSvgButton->setEnabled(m_report.idTech4 && !m_graph.nodes.isEmpty());
}

void LevelScriptWorkbench::updateDetailPane()
{
	const LevelScriptGraphNode* node = m_graph.node(selectedNodeId());
	m_upstreamList->clear();
	m_downstreamList->clear();

	if (!node) {
		m_detailKindLabel->setText(tr("NO SELECTION"));
		m_detailTitleLabel->setText(m_report.idTech4
				? tr("Select a node in the flow chart or outline")
				: tr("Open an idTech4 map"));
		m_detailSubtitleLabel->setText(tr("Click any function, trigger, animation hook, or entity card to inspect its call chain and source."));
		m_detailNoticeLabel->setVisible(false);
		m_detailOpenButton->setVisible(false);
		m_detailFocusButton->setVisible(false);
		m_detailSelectMapButton->setVisible(false);
		m_detailCreateStubButton->setVisible(false);
		m_detailAssignButton->setVisible(false);
		m_upstreamHeader->setText(tr("UPSTREAM (0)"));
		m_downstreamHeader->setText(tr("DOWNSTREAM (0)"));
		updateSourcePreviewForNode(nullptr);
		return;
	}

	m_detailKindLabel->setText(kindDisplayName(node->kind).toUpper());
	m_detailTitleLabel->setText(node->qualifiedName.isEmpty() ? node->title : node->qualifiedName);

	QStringList subParts;
	if (!node->subtitle.isEmpty()) {
		subParts << node->subtitle;
	}
	if (!node->badges.isEmpty()) {
		subParts << node->badges.join(QStringLiteral(" · "));
	}
	m_detailSubtitleLabel->setText(subParts.join(QStringLiteral("   ")));

	if (node->hasError || node->hasWarning) {
		const StudioThemeColors& colors = currentStudioTheme().colors;
		QPalette pal = m_detailNoticeLabel->palette();
		pal.setColor(QPalette::WindowText, node->hasError ? colors.danger : colors.warning);
		m_detailNoticeLabel->setPalette(pal);
		m_detailNoticeLabel->setText(node->detail);
		m_detailNoticeLabel->setVisible(!node->detail.isEmpty());
	} else {
		m_detailNoticeLabel->setVisible(false);
	}

	const bool canOpen = node->line > 0 && (!node->scriptPath.isEmpty() || !node->virtualPath.isEmpty());
	const bool hasEntities = node->entityId >= 0 || !node->entityIds.isEmpty();
	const bool canAssign = (node->kind == LevelScriptGraphNodeKind::Function
		|| node->kind == LevelScriptGraphNodeKind::ExternalFunction)
		&& !node->qualifiedName.isEmpty();

	m_detailOpenButton->setVisible(canOpen);
	m_detailFocusButton->setVisible(true);
	m_detailSelectMapButton->setVisible(hasEntities);
	if (hasEntities) {
		const int count = node->entityIds.isEmpty() ? 1 : static_cast<int>(node->entityIds.size());
		m_detailSelectMapButton->setText(count > 1 ? tr("Select %1 in Map").arg(count) : tr("Select in Map"));
	}
	m_detailCreateStubButton->setVisible(node->canCreateFunction && !m_report.scriptFromArchive);
	m_detailAssignButton->setVisible(canAssign);

	// Populate clickable Upstream / Downstream connection lists.
	int upCount = 0;
	int downCount = 0;
	for (const LevelScriptGraphEdge& edge : m_graph.edges) {
		if (edge.toNode == node->id) {
			if (const LevelScriptGraphNode* src = m_graph.node(edge.fromNode)) {
				const QString rel = edge.label.isEmpty() ? edgePrefixLabel(edge.kind) : edge.label;
				auto* item = new QListWidgetItem(QStringLiteral("← %1 · %2").arg(rel, src->title), m_upstreamList);
				item->setData(kNodeIdRole, src->id);
				item->setToolTip(src->detail.isEmpty() ? src->title : src->detail);
				++upCount;
			}
		} else if (edge.fromNode == node->id) {
			if (const LevelScriptGraphNode* dst = m_graph.node(edge.toNode)) {
				const QString rel = edge.label.isEmpty() ? edgePrefixLabel(edge.kind) : edge.label;
				auto* item = new QListWidgetItem(QStringLiteral("→ %1 · %2").arg(rel, dst->title), m_downstreamList);
				item->setData(kNodeIdRole, dst->id);
				item->setToolTip(dst->detail.isEmpty() ? dst->title : dst->detail);
				++downCount;
			}
		}
	}
	m_upstreamHeader->setText(tr("UPSTREAM (%1)").arg(upCount));
	m_downstreamHeader->setText(tr("DOWNSTREAM (%1)").arg(downCount));

	updateSourcePreviewForNode(node);
}

void LevelScriptWorkbench::loadSourcePreviewDocument()
{
	const QString key = QStringLiteral("%1|%2|%3")
							.arg(m_report.scriptPath, m_report.scriptArchivePath)
							.arg(m_report.scriptText.size());
	if (key == m_loadedScriptKey && m_sourcePreview->toPlainText() == m_report.scriptText) {
		return;
	}
	m_loadedScriptKey = key;
	QSignalBlocker blocker(m_sourcePreview->document());
	m_sourcePreview->setPlainText(m_report.scriptText);
	m_syntaxHighlighter->setLanguage(StudioLanguage::Doom3Script);
	m_syntaxHighlighter->highlightDocument();
}

void LevelScriptWorkbench::updateSourcePreviewForNode(const LevelScriptGraphNode* node)
{
	if (!m_report.scriptFound || m_report.scriptText.isEmpty()) {
		m_sourceHeaderLabel->setText(tr("SOURCE PREVIEW"));
		m_sourcePreview->setExtraSelections({});
		return;
	}

	const bool inCompanion = node && node->line > 0
		&& (node->scriptPath.isEmpty() || node->scriptPath == m_report.scriptPath);

	if (!inCompanion) {
		if (node && !node->scriptPath.isEmpty()) {
			m_sourceHeaderLabel->setText(tr("SOURCE · %1:%2 (open in Code for full file)")
											 .arg(QFileInfo(node->scriptPath).fileName())
											 .arg(std::max(1, node->line)));
		} else {
			m_sourceHeaderLabel->setText(tr("SOURCE · %1").arg(QFileInfo(m_report.scriptPath).fileName()));
		}
		m_sourcePreview->setExtraSelections({});
		return;
	}

	const QString rangeText = (node->bodyStartLine > 0 && node->bodyEndLine >= node->bodyStartLine)
		? tr("lines %1–%2").arg(node->bodyStartLine).arg(node->bodyEndLine)
		: tr("line %1").arg(node->line);
	m_sourceHeaderLabel->setText(tr("SOURCE · %1 (%2)").arg(QFileInfo(m_report.scriptPath).fileName(), rangeText));

	const QTextDocument* doc = m_sourcePreview->document();
	const int blockCount = doc->blockCount();
	const int targetLine = std::clamp(node->line, 1, std::max(1, blockCount));

	QList<QTextEdit::ExtraSelection> selections;
	const StudioThemeColors& colors = currentStudioTheme().colors;

	// Softly shade the function's body lines when known.
	if (node->bodyStartLine > 0 && node->bodyEndLine >= node->bodyStartLine) {
		const int fromLine = std::clamp(node->bodyStartLine, 1, blockCount);
		const int toLine = std::clamp(node->bodyEndLine, fromLine, blockCount);
		QColor bodyTint = colors.accent;
		bodyTint.setAlpha(currentStudioTheme().highContrast ? 38 : 18);
		for (int l = fromLine; l <= toLine; ++l) {
			if (l == targetLine) {
				continue;
			}
			const QTextBlock block = doc->findBlockByNumber(l - 1);
			if (block.isValid()) {
				QTextEdit::ExtraSelection sel;
				sel.format.setBackground(bodyTint);
				sel.format.setProperty(QTextFormat::FullWidthSelection, true);
				sel.cursor = QTextCursor(block);
				selections.push_back(sel);
			}
		}
	}

	// Highlight the target line strongly and centre it in the viewport.
	const QTextBlock targetBlock = doc->findBlockByNumber(targetLine - 1);
	if (targetBlock.isValid()) {
		QTextEdit::ExtraSelection sel;
		QColor lineTint = colors.accent;
		lineTint.setAlpha(currentStudioTheme().highContrast ? 84 : 44);
		sel.format.setBackground(lineTint);
		sel.format.setProperty(QTextFormat::FullWidthSelection, true);
		sel.cursor = QTextCursor(targetBlock);
		selections.push_back(sel);

		m_sourcePreview->setTextCursor(sel.cursor);
		m_sourcePreview->centerCursor();
	}
	m_sourcePreview->setExtraSelections(selections);
}

void LevelScriptWorkbench::applySyntaxTheme()
{
	if (!m_syntaxHighlighter) {
		return;
	}
	const StudioThemeTokens& tokens = currentStudioTheme();
	m_syntaxHighlighter->setTheme(studioSyntaxTheme(tokens.light, tokens.highContrast));
}

void LevelScriptWorkbench::selectNodeEverywhere(const QString& nodeId, bool ensureVisible)
{
	if (nodeId.isEmpty() || m_graph.indexOfNode(nodeId) < 0) {
		return;
	}
	m_updatingSelection = true;
	m_graphView->selectNode(nodeId, ensureVisible);
	m_updatingSelection = false;
	updateDetailPane();
}

void LevelScriptWorkbench::clearFocusFilter()
{
	m_options.focusNodeId.clear();
	m_options.focusEntityId = -1;
	m_options.focusFunction.clear();
	setScope(LevelScriptGraphScope::All);
}

void LevelScriptWorkbench::onOutlineItemActivated(QTreeWidgetItem* item)
{
	if (!item) {
		return;
	}
	const QString path = item->data(0, kPathRole).toString();
	const QString archivePath = item->data(0, kArchivePathRole).toString();
	const QString virtualPath = item->data(0, kVirtualPathRole).toString();
	const int line = item->data(0, kLineRole).toInt();
	const int col = std::max(1, item->data(0, kColumnRole).toInt());
	const QVector<int> entityIds = entityIdsFromVariant(item->data(0, kEntityIdsRole));

	if (item->treeWidget() == m_callsTree && !entityIds.isEmpty()) {
		Q_EMIT selectEntitiesRequested(entityIds, true);
		return;
	}
	if ((!path.isEmpty() || !virtualPath.isEmpty()) && line > 0) {
		Q_EMIT openInCodeRequested(path, archivePath, virtualPath, line, col);
		return;
	}
	if (!entityIds.isEmpty()) {
		Q_EMIT selectEntitiesRequested(entityIds, true);
	}
}

void LevelScriptWorkbench::onOutlineContextMenu(QTreeWidget* tree, const QPoint& pos)
{
	QTreeWidgetItem* item = tree->itemAt(pos);
	if (!item) {
		return;
	}
	const QString nodeId = item->data(0, kNodeIdRole).toString();
	const QString path = item->data(0, kPathRole).toString();
	const QString archivePath = item->data(0, kArchivePathRole).toString();
	const QString virtualPath = item->data(0, kVirtualPathRole).toString();
	const int line = item->data(0, kLineRole).toInt();
	const int col = std::max(1, item->data(0, kColumnRole).toInt());
	const QVector<int> entityIds = entityIdsFromVariant(item->data(0, kEntityIdsRole));
	const QString fnName = item->data(0, kFunctionNameRole).toString();
	const bool canCreate = item->data(0, kCanCreateRole).toBool();

	QMenu menu(tree);
	if ((!path.isEmpty() || !virtualPath.isEmpty()) && line > 0) {
		QAction* openAct = menu.addAction(studioIcon(QStringLiteral("code")), tr("Open in Code (line %1)").arg(line));
		connect(openAct, &QAction::triggered, this, [this, path, archivePath, virtualPath, line, col]() {
			Q_EMIT openInCodeRequested(path, archivePath, virtualPath, line, col);
		});
	}
	if (!nodeId.isEmpty()) {
		QAction* focusAct = menu.addAction(studioIcon(QStringLiteral("filter")), tr("Focus in Flow Chart"));
		connect(focusAct, &QAction::triggered, this, [this, nodeId]() { focusNode(nodeId); });
	}
	if (!entityIds.isEmpty()) {
		QAction* selAct = menu.addAction(studioIcon(QStringLiteral("crosshair")),
			entityIds.size() > 1 ? tr("Select %1 Entities in Map").arg(entityIds.size()) : tr("Select & Frame in Map"));
		connect(selAct, &QAction::triggered, this, [this, entityIds]() {
			Q_EMIT selectEntitiesRequested(entityIds, true);
		});
	}
	if (canCreate && !fnName.isEmpty() && !m_report.scriptFromArchive) {
		QAction* createAct = menu.addAction(studioIcon(QStringLiteral("plus")), tr("Create Function Stub (%1)").arg(fnName));
		connect(createAct, &QAction::triggered, this, [this, fnName]() {
			Q_EMIT createFunctionRequested(fnName);
		});
	}
	if (tree == m_functionsTree && !fnName.isEmpty()) {
		QAction* assignAct = menu.addAction(studioIcon(QStringLiteral("link")), tr("Assign Selected Entity's call Key"));
		connect(assignAct, &QAction::triggered, this, [this, fnName]() {
			Q_EMIT assignFunctionToSelectionRequested(fnName);
		});
	}
	if (!menu.isEmpty()) {
		menu.exec(tree->viewport()->mapToGlobal(pos));
	}
}

void LevelScriptWorkbench::onConnectionItemActivated(QListWidgetItem* item)
{
	if (!item) {
		return;
	}
	const QString nodeId = item->data(kNodeIdRole).toString();
	if (!nodeId.isEmpty()) {
		selectNodeEverywhere(nodeId, true);
	}
}

} // namespace slopstudio
