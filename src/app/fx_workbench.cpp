#include "app/fx_workbench.h"

#include "app/code_editor.h"
#include "app/fx_graph_view.h"
#include "app/fx_preview_view.h"
#include "app/fx_property_panel.h"
#include "app/fx_script_highlighter.h"
#include "app/fx_timeline_view.h"
#include "app/material_tasks.h"
#include "app/studio_icons.h"
#include "app/studio_progress.h"
#include "app/studio_theme.h"
#include "app/ui_primitives.h"
#include "core/fx_script.h"
#include "core/material_library.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageWriter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QTabWidget>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

constexpr int kReparseDelayMs = 220;
constexpr int kNodeGraphTab = 0;
constexpr int kScriptTab = 1;
constexpr int kProblemsTab = 3;

constexpr int kRoleEntryKind = Qt::UserRole; // "package", "template"
constexpr int kRoleEntryIndex = Qt::UserRole + 1;
constexpr int kRoleTemplateId = Qt::UserRole + 2;
constexpr int kRoleSystemId = Qt::UserRole + 3;

bool writeImageAtomically(const QString& path, const QImage& image, QString* error)
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		if (error) {
			*error = FxWorkbench::tr("Could not write %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	QImageWriter writer(&file, QByteArrayLiteral("png"));
	if (!writer.write(image)) {
		if (error) {
			*error = FxWorkbench::tr("Could not encode PNG %1: %2").arg(QDir::toNativeSeparators(path), writer.errorString());
		}
		file.cancelWriting();
		return false;
	}
	if (!file.commit()) {
		if (error) {
			*error = FxWorkbench::tr("Could not commit %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	return true;
}

} // namespace

FxWorkbench::FxWorkbench(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("fxWorkbench"));
	setAccessibleName(tr("Effects Studio workbench"));

	m_scanLane = new MaterialTaskLane(this);
	m_assetLane = new MaterialTaskLane(this);

	m_reparseTimer = new QTimer(this);
	m_reparseTimer->setSingleShot(true);
	m_reparseTimer->setInterval(kReparseDelayMs);
	connect(m_reparseTimer, &QTimer::timeout, this, &FxWorkbench::reparseCurrentScript);

	m_stateTimer = new QTimer(this);
	m_stateTimer->setSingleShot(true);
	m_stateTimer->setInterval(500);
	connect(m_stateTimer, &QTimer::timeout, this, [this]() {
		if (m_host.saveState) {
			m_host.saveState(saveState());
		}
	});

	buildUi();
	populateLibraryTree();
	// Load the flagship Quake 4 BSE showcase effect so the user immediately sees a live 3D effect & node graph.
	loadTemplate(QStringLiteral("q4-blaster-impact"));
}

FxWorkbench::~FxWorkbench()
{
	detachHost();
	if (m_scanLane) {
		m_scanLane->cancel();
	}
	if (m_assetLane) {
		m_assetLane->cancel();
	}
}

void FxWorkbench::setHost(FxWorkbenchHost host)
{
	m_host = std::move(host);
	if (m_host.loadState) {
		restoreState(m_host.loadState());
	}
}

void FxWorkbench::detachHost()
{
	if (m_stateTimer && m_stateTimer->isActive()) {
		m_stateTimer->stop();
		if (m_host.saveState) {
			m_host.saveState(saveState());
		}
	}
	m_host = {};
}

void FxWorkbench::buildUi()
{
	auto* root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	m_mainSplitter = new QSplitter(Qt::Horizontal);
	m_mainSplitter->setObjectName(QStringLiteral("fxMainSplitter"));
	m_mainSplitter->setChildrenCollapsible(false);

	m_mainSplitter->addWidget(buildLibraryPanel());

	m_rightSplitter = new QSplitter(Qt::Vertical);
	m_rightSplitter->setObjectName(QStringLiteral("fxRightSplitter"));
	m_rightSplitter->setChildrenCollapsible(false);
	m_rightSplitter->addWidget(buildPreviewPanel());

	m_timeline = new FxTimelineView;
	connect(m_timeline, &FxTimelineView::scrubRequested, this, [this](double sec) {
		m_preview->setPlaying(false);
		m_preview->setTime(sec);
		refreshTransportUi();
	});
	connect(m_timeline, &FxTimelineView::stageSelected, this, [this](int stageIndex) {
		m_graph->selectNode(QStringLiteral("stage/%1").arg(stageIndex));
	});
	connect(m_timeline, &FxTimelineView::soloStageToggled, this, [this](int stageIndex) {
		m_soloStage = (m_soloStage == stageIndex) ? -1 : stageIndex;
		refreshSoloMuteState();
	});
	connect(m_timeline, &FxTimelineView::muteStageToggled, this, [this](int stageIndex) {
		if (stageIndex >= 0 && stageIndex < m_mutedStages.size()) {
			m_mutedStages[stageIndex] = !m_mutedStages.at(stageIndex);
			refreshSoloMuteState();
		}
	});
	connect(m_timeline, &FxTimelineView::stageTimingEdited, this, [this](int stageIndex, double newDelay, double newDuration) {
		if (m_isBase) {
			Q_EMIT statusMessage(tr("Base package effects are read-only. Click Override in Package to edit."));
			return;
		}
		const QString stageId = QStringLiteral("stage/%1").arg(stageIndex);
		FxGraphEdit e1;
		e1.kind = FxGraphEditKind::SetProperty;
		e1.node = stageId;
		e1.property = QStringLiteral("delay");
		e1.value = QString::number(newDelay, 'f', 2);
		applyGraphEdit(e1);

		FxGraphEdit e2;
		e2.kind = FxGraphEditKind::SetProperty;
		e2.node = stageId;
		e2.property = QStringLiteral("duration");
		e2.value = QString::number(newDuration, 'f', 2);
		applyGraphEdit(e2);
	});
	m_rightSplitter->addWidget(m_timeline);
	m_rightSplitter->addWidget(buildEditorPanel());
	m_rightSplitter->setStretchFactor(0, 5);
	m_rightSplitter->setStretchFactor(1, 2);
	m_rightSplitter->setStretchFactor(2, 5);
	m_rightSplitter->setSizes({340, 140, 320});

	m_mainSplitter->addWidget(m_rightSplitter);
	m_mainSplitter->setStretchFactor(0, 1);
	m_mainSplitter->setStretchFactor(1, 4);
	m_mainSplitter->setSizes({290, 1090});

	connect(m_mainSplitter, &QSplitter::splitterMoved, this, [this]() { scheduleStateSave(); });
	connect(m_rightSplitter, &QSplitter::splitterMoved, this, [this]() { scheduleStateSave(); });

	root->addWidget(m_mainSplitter, 1);
}

QWidget* FxWorkbench::buildLibraryPanel()
{
	auto* panel = new QWidget;
	panel->setMinimumWidth(200);
	auto* layout = new QVBoxLayout(panel);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->setSpacing(6);

	auto* topRow = new QHBoxLayout;
	topRow->setSpacing(4);
	auto* heading = new QLabel(tr("Effects Library"));
	QFont f = heading->font();
	f.setWeight(QFont::DemiBold);
	heading->setFont(f);
	topRow->addWidget(heading, 1);

	auto* newBtn = new QToolButton;
	newBtn->setObjectName(QStringLiteral("fxNewEffectButton"));
	newBtn->setIcon(studioIcon(QStringLiteral("plus")));
	newBtn->setText(tr("New"));
	newBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	newBtn->setToolTip(tr("Create a new FX script from a template (Doom 3 FX/PRT, Quake 4 BSE, Raven/CoD EFX, or idTech 3 Particle)."));
	connect(newBtn, &QToolButton::clicked, this, &FxWorkbench::showNewEffectDialog);
	topRow->addWidget(newBtn);
	layout->addLayout(topRow);

	m_filter = new QLineEdit;
	m_filter->setObjectName(QStringLiteral("fxLibraryFilter"));
	m_filter->setPlaceholderText(tr("Filter effects…"));
	m_filter->setAccessibleName(tr("Filter effects library"));
	m_filter->setClearButtonEnabled(true);
	connect(m_filter, &QLineEdit::textChanged, this, &FxWorkbench::filterLibraryTree);
	layout->addWidget(m_filter);

	m_systemFilter = new QComboBox;
	m_systemFilter->setObjectName(QStringLiteral("fxSystemFilter"));
	m_systemFilter->setAccessibleName(tr("Filter by FX engine system"));
	m_systemFilter->addItem(tr("All FX Systems"), QString());
	for (FxSystem sys : fxSystems()) {
		m_systemFilter->addItem(fxSystemDisplayName(sys), fxSystemId(sys));
	}
	connect(m_systemFilter, &QComboBox::currentIndexChanged, this, &FxWorkbench::filterLibraryTree);
	layout->addWidget(m_systemFilter);

	m_scanStatus = new LoadingPane;
	m_scanStatus->setAccessibleName(tr("FX library scan state"));
	m_scanStatus->setTitle(tr("Scanning FX scripts"));
	m_scanStatus->hide();
	layout->addWidget(m_scanStatus);

	m_libraryTree = new QTreeWidget;
	m_libraryTree->setObjectName(QStringLiteral("fxLibraryTree"));
	m_libraryTree->setAccessibleName(tr("Effects library list"));
	m_libraryTree->setColumnCount(2);
	m_libraryTree->setHeaderLabels({tr("Effect"), tr("System")});
	m_libraryTree->header()->setStretchLastSection(false);
	m_libraryTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_libraryTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_libraryTree->setRootIsDecorated(true);
	m_libraryTree->setUniformRowHeights(true);
	connect(m_libraryTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* current) {
		if (current) {
			activateLibraryItem(current);
		}
	});
	layout->addWidget(m_libraryTree, 1);

	return panel;
}

QWidget* FxWorkbench::buildPreviewPanel()
{
	auto* panel = new QWidget;
	auto* layout = new QVBoxLayout(panel);
	layout->setContentsMargins(6, 6, 6, 2);
	layout->setSpacing(4);

	// Compact transport & 3D scene toolbar.
	auto* bar = new QHBoxLayout;
	bar->setSpacing(4);

	m_playBtn = new QToolButton;
	m_playBtn->setObjectName(QStringLiteral("fxPlayButton"));
	m_playBtn->setIcon(studioIcon(QStringLiteral("play")));
	m_playBtn->setToolTip(tr("Play or pause 3D FX playback (Space)"));
	m_playBtn->setAccessibleName(tr("Play or pause FX"));
	connect(m_playBtn, &QToolButton::clicked, this, [this]() {
		m_preview->setPlaying(!m_preview->isPlaying());
		refreshTransportUi();
	});
	bar->addWidget(m_playBtn);

	m_restartBtn = new QToolButton;
	m_restartBtn->setIcon(studioIcon(QStringLiteral("refresh")));
	m_restartBtn->setToolTip(tr("Restart effect from 0.00 s"));
	m_restartBtn->setAccessibleName(tr("Restart effect"));
	connect(m_restartBtn, &QToolButton::clicked, this, [this]() {
		m_preview->restart();
		refreshTransportUi();
	});
	bar->addWidget(m_restartBtn);

	m_loopBtn = new QToolButton;
	m_loopBtn->setIcon(studioIcon(QStringLiteral("repeat")));
	m_loopBtn->setCheckable(true);
	m_loopBtn->setChecked(true);
	m_loopBtn->setToolTip(tr("Loop playback continuously"));
	m_loopBtn->setAccessibleName(tr("Loop playback"));
	connect(m_loopBtn, &QToolButton::toggled, this, [this](bool on) { m_preview->setLoop(on); });
	bar->addWidget(m_loopBtn);

	m_speedBox = new QComboBox;
	m_speedBox->setAccessibleName(tr("Playback speed"));
	m_speedBox->addItem(QStringLiteral("0.25×"), 0.25);
	m_speedBox->addItem(QStringLiteral("0.5×"), 0.5);
	m_speedBox->addItem(QStringLiteral("1×"), 1.0);
	m_speedBox->addItem(QStringLiteral("1.5×"), 1.5);
	m_speedBox->addItem(QStringLiteral("2×"), 2.0);
	m_speedBox->setCurrentIndex(2);
	connect(m_speedBox, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (idx >= 0) {
			m_preview->setSpeed(m_speedBox->itemData(idx).toDouble());
		}
	});
	bar->addWidget(m_speedBox);

	m_timeLabel = new QLabel(QStringLiteral("0.00s / 2.00s"));
	m_timeLabel->setMinimumWidth(92);
	bar->addWidget(m_timeLabel);

	bar->addStretch(1);

	m_motionBox = new QComboBox;
	m_motionBox->setObjectName(QStringLiteral("fxMotionCombo"));
	m_motionBox->setAccessibleName(tr("Emitter motion trajectory"));
	m_motionBox->setToolTip(tr("Move the emitter in 3D to test trails, ribbons and inherited velocity."));
	for (FxEmitterMotion m : fxEmitterMotions()) {
		m_motionBox->addItem(fxEmitterMotionDisplayName(m), fxEmitterMotionId(m));
	}
	connect(m_motionBox, &QComboBox::currentIndexChanged, this, [this](int idx) {
		FxEmitterMotion m = FxEmitterMotion::Stationary;
		if (idx >= 0 && fxEmitterMotionFromId(m_motionBox->itemData(idx).toString(), &m)) {
			m_preview->setEmitterMotion(m);
		}
	});
	bar->addWidget(m_motionBox);

	m_backdropBox = new QComboBox;
	m_backdropBox->setObjectName(QStringLiteral("fxBackdropCombo"));
	m_backdropBox->setAccessibleName(tr("3D stage backdrop"));
	for (FxStageBackdrop b : fxStageBackdrops()) {
		m_backdropBox->addItem(fxStageBackdropDisplayName(b), fxStageBackdropId(b));
	}
	connect(m_backdropBox, &QComboBox::currentIndexChanged, this, [this](int idx) {
		FxStageBackdrop b = FxStageBackdrop::GridFloor;
		if (idx >= 0 && fxStageBackdropFromId(m_backdropBox->itemData(idx).toString(), &b)) {
			m_preview->setBackdrop(b);
		}
	});
	bar->addWidget(m_backdropBox);

	m_gridBtn = new QToolButton;
	m_gridBtn->setIcon(studioIcon(QStringLiteral("grid")));
	m_gridBtn->setCheckable(true);
	m_gridBtn->setChecked(true);
	m_gridBtn->setToolTip(tr("Toggle 3D stage floor grid"));
	m_gridBtn->setAccessibleName(tr("Toggle 3D grid"));
	connect(m_gridBtn, &QToolButton::toggled, this, [this](bool on) { m_preview->setShowGrid(on); });
	bar->addWidget(m_gridBtn);

	m_boundsBtn = new QToolButton;
	m_boundsBtn->setIcon(studioIcon(QStringLiteral("select-box")));
	m_boundsBtn->setCheckable(true);
	m_boundsBtn->setChecked(false);
	m_boundsBtn->setToolTip(tr("Show 3D bounding box, light radii and sound ripples"));
	m_boundsBtn->setAccessibleName(tr("Toggle 3D bounds and light gizmos"));
	connect(m_boundsBtn, &QToolButton::toggled, this, [this](bool on) { m_preview->setShowBounds(on); });
	bar->addWidget(m_boundsBtn);

	m_resetCamBtn = new QToolButton;
	m_resetCamBtn->setIcon(studioIcon(QStringLiteral("frame")));
	m_resetCamBtn->setToolTip(tr("Reset 3D camera framing (R)"));
	m_resetCamBtn->setAccessibleName(tr("Reset 3D camera"));
	connect(m_resetCamBtn, &QToolButton::clicked, this, [this]() { m_preview->resetCamera(); });
	bar->addWidget(m_resetCamBtn);

	m_exportBtn = new QToolButton;
	m_exportBtn->setIcon(studioIcon(QStringLiteral("export")));
	m_exportBtn->setToolTip(tr("Export current 3D frame or animation sheet to PNG"));
	m_exportBtn->setAccessibleName(tr("Export FX preview"));
	connect(m_exportBtn, &QToolButton::clicked, this, [this]() { chooseExportPreview(false); });
	bar->addWidget(m_exportBtn);

	layout->addLayout(bar);

	m_preview = new FxPreviewView;
	m_previewOverlay = new BusyOverlay(m_preview);
	m_previewOverlay->setAccessibleName(tr("3D FX preview busy overlay"));
	connect(m_preview, &FxPreviewView::timeChanged, this, [this](double sec) {
		m_timeline->setTime(sec);
		refreshTransportUi();
	});
	connect(m_preview, &FxPreviewView::playingChanged, this, [this](bool) { refreshTransportUi(); });
	layout->addWidget(m_preview, 1);

	return panel;
}

QWidget* FxWorkbench::buildEditorPanel()
{
	auto* host = new QWidget;
	auto* layout = new QVBoxLayout(host);
	layout->setContentsMargins(6, 2, 6, 6);
	layout->setSpacing(4);

	m_editorTabs = new QTabWidget;
	m_editorTabs->setObjectName(QStringLiteral("fxEditorTabs"));
	m_editorTabs->setDocumentMode(true);

	// --- Tab 0: Node Graph + Property Panel ---
	auto* graphPage = new QWidget;
	auto* graphPageLayout = new QVBoxLayout(graphPage);
	graphPageLayout->setContentsMargins(0, 4, 0, 0);
	graphPageLayout->setSpacing(4);

	auto* graphToolbar = new QHBoxLayout;
	graphToolbar->setSpacing(4);
	auto* addStageBtn = new QPushButton(studioIcon(QStringLiteral("plus")), tr("Add Stage"));
	addStageBtn->setObjectName(QStringLiteral("fxAddStageButton"));
	addStageBtn->setToolTip(tr("Insert a new particle, beam, electricity, light, decal, model, sound or shake stage."));
	connect(addStageBtn, &QPushButton::clicked, this, [this, addStageBtn]() {
		showAddStageMenu(addStageBtn->mapToGlobal(QPoint(0, addStageBtn->height())));
	});
	graphToolbar->addWidget(addStageBtn);

	auto* fitBtn = new QToolButton;
	fitBtn->setIcon(studioIcon(QStringLiteral("frame")));
	fitBtn->setText(tr("Fit"));
	fitBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(fitBtn, &QToolButton::clicked, this, [this]() { m_graph->fitToView(); });
	graphToolbar->addWidget(fitBtn);

	auto* resetLayoutBtn = new QToolButton;
	resetLayoutBtn->setIcon(studioIcon(QStringLiteral("refresh")));
	resetLayoutBtn->setText(tr("Reset Layout"));
	resetLayoutBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(resetLayoutBtn, &QToolButton::clicked, this, [this]() { m_graph->resetLayout(); });
	graphToolbar->addWidget(resetLayoutBtn);

	graphToolbar->addStretch(1);

	m_overrideBtn = new QPushButton(tr("Override in Package"));
	m_overrideBtn->setObjectName(QStringLiteral("fxOverrideButton"));
	m_overrideBtn->hide();
	connect(m_overrideBtn, &QPushButton::clicked, this, [this]() {
		QString err;
		if (!overrideInPackage(&err) && !err.isEmpty()) {
			Q_EMIT statusMessage(err);
		}
	});
	graphToolbar->addWidget(m_overrideBtn);

	m_saveBtn = new QPushButton(studioIcon(QStringLiteral("save")), tr("Save / Stage"));
	m_saveBtn->setObjectName(QStringLiteral("fxSaveButton"));
	connect(m_saveBtn, &QPushButton::clicked, this, [this]() {
		QString err;
		if (!saveCurrent(&err) && !err.isEmpty()) {
			Q_EMIT statusMessage(err);
		}
	});
	graphToolbar->addWidget(m_saveBtn);
	graphPageLayout->addLayout(graphToolbar);

	m_graphSplitter = new QSplitter(Qt::Horizontal);
	m_graphSplitter->setObjectName(QStringLiteral("fxGraphSplitter"));
	m_graphSplitter->setChildrenCollapsible(false);

	m_graph = new FxGraphView;
	m_properties = new FxPropertyPanel;
	m_properties->setMinimumWidth(230);

	connect(m_graph, &FxGraphView::selectionChanged, this, [this](const QString& nodeId) {
		const FxGraphNode* node = m_currentGraph.node(nodeId);
		m_properties->setNode(node, m_isBase);
		if (node && node->stageIndex >= 0) {
			m_timeline->setSelectedStage(node->stageIndex);
		}
	});
	connect(m_graph, &FxGraphView::nodeActivated, this, [this](const QString&) { m_properties->focusFirstField(); });
	connect(m_graph, &FxGraphView::editRequested, this, [this](const FxGraphEdit& edit) {
		QString err;
		if (!applyGraphEdit(edit, &err) && !err.isEmpty()) {
			Q_EMIT statusMessage(err);
		}
	});
	connect(m_graph, &FxGraphView::soloStageRequested, this, [this](int stageIndex) {
		m_soloStage = stageIndex;
		refreshSoloMuteState();
	});
	connect(m_graph, &FxGraphView::showTextRequested, this, [this](int line) {
		m_editorTabs->setCurrentIndex(kScriptTab);
		QTextCursor cur(m_editor->document());
		cur.movePosition(QTextCursor::Start);
		if (line > 1) {
			cur.movePosition(QTextCursor::Down, QTextCursor::MoveAnchor, line - 1);
		}
		m_editor->setTextCursor(cur);
		m_editor->centerCursor();
		m_editor->setFocus(Qt::OtherFocusReason);
	});
	connect(m_graph, &FxGraphView::openMaterialRequested, this, [this](const QString& ref) {
		if (m_host.openMaterial) {
			m_host.openMaterial(ref);
		}
	});
	connect(m_properties, &FxPropertyPanel::propertyEdited, this, [this](const QString& nodeId, const QString& propId, const QString& value) {
		FxGraphEdit edit;
		edit.kind = FxGraphEditKind::SetProperty;
		edit.node = nodeId;
		edit.property = propId;
		edit.value = value;
		QString err;
		if (!applyGraphEdit(edit, &err) && !err.isEmpty()) {
			Q_EMIT statusMessage(err);
		}
	});
	connect(m_properties, &FxPropertyPanel::openMaterialRequested, this, [this](const QString& ref) {
		if (m_host.openMaterial) {
			m_host.openMaterial(ref);
		}
	});

	m_graphSplitter->addWidget(m_graph);
	m_graphSplitter->addWidget(m_properties);
	m_graphSplitter->setStretchFactor(0, 3);
	m_graphSplitter->setStretchFactor(1, 2);
	m_graphSplitter->setSizes({560, 290});
	connect(m_graphSplitter, &QSplitter::splitterMoved, this, [this]() { scheduleStateSave(); });

	graphPageLayout->addWidget(m_graphSplitter, 1);
	m_editorTabs->addTab(graphPage, studioIcon(QStringLiteral("tree")), tr("Node Graph"));

	// --- Tab 1: Live Script Editor ---
	auto* scriptPage = new QWidget;
	auto* scriptLayout = new QVBoxLayout(scriptPage);
	scriptLayout->setContentsMargins(0, 4, 0, 0);
	scriptLayout->setSpacing(4);

	auto* scriptBar = new QHBoxLayout;
	scriptBar->setSpacing(4);
	auto* formatBtn = new QToolButton;
	formatBtn->setIcon(studioIcon(QStringLiteral("code")));
	formatBtn->setText(tr("Format"));
	formatBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(formatBtn, &QToolButton::clicked, this, [this]() {
		if (!m_definition.isValid() || m_isBase) {
			return;
		}
		const QString formatted = serializeFxDefinition(m_definition);
		m_updatingEditor = true;
		m_editor->setPlainText(formatted);
		m_updatingEditor = false;
		setDirty(true);
		reparseCurrentScript();
	});
	scriptBar->addWidget(formatBtn);

	m_convertBox = new QComboBox;
	m_convertBox->setAccessibleName(tr("Convert effect to another FX system"));
	for (FxSystem s : fxSystems()) {
		m_convertBox->addItem(fxSystemDisplayName(s), fxSystemId(s));
	}
	scriptBar->addWidget(m_convertBox);

	auto* convertBtn = new QPushButton(tr("Convert System"));
	connect(convertBtn, &QPushButton::clicked, this, [this]() {
		FxSystem target = FxSystem::Unknown;
		if (fxSystemFromId(m_convertBox->currentData().toString(), &target)) {
			QString err;
			if (!convertCurrentSystem(target, &err) && !err.isEmpty()) {
				Q_EMIT statusMessage(err);
			}
		}
	});
	scriptBar->addWidget(convertBtn);

	auto* saveAsBtn = new QToolButton;
	saveAsBtn->setIcon(studioIcon(QStringLiteral("save")));
	saveAsBtn->setText(tr("Save As…"));
	saveAsBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(saveAsBtn, &QToolButton::clicked, this, &FxWorkbench::chooseSaveAs);
	scriptBar->addWidget(saveAsBtn);

	auto* openCodeBtn = new QToolButton;
	openCodeBtn->setIcon(studioIcon(QStringLiteral("external")));
	openCodeBtn->setText(tr("Open in Code"));
	openCodeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(openCodeBtn, &QToolButton::clicked, this, [this]() {
		if (!m_filePath.isEmpty() && m_host.openInCode) {
			m_host.openInCode(m_filePath, std::max(1, m_definition.startLine));
		} else {
			Q_EMIT statusMessage(tr("Save the effect to a file before opening it in the Code editor."));
		}
	});
	scriptBar->addWidget(openCodeBtn);
	scriptBar->addStretch(1);
	scriptLayout->addLayout(scriptBar);

	m_editor = new StudioCodeEditor;
	m_editor->setObjectName(QStringLiteral("fxScriptEditor"));
	m_editor->setAccessibleName(tr("FX script text editor"));
	m_highlighter = new FxScriptHighlighter(m_editor->document());
	connect(m_editor, &QPlainTextEdit::textChanged, this, &FxWorkbench::onScriptTextEdited);
	scriptLayout->addWidget(m_editor, 1);

	m_editorTabs->addTab(scriptPage, studioIcon(QStringLiteral("code")), tr("Script"));

	// --- Tab 2: Referenced Assets ---
	m_assetsTree = new QTreeWidget;
	m_assetsTree->setObjectName(QStringLiteral("fxAssetsTree"));
	m_assetsTree->setAccessibleName(tr("Referenced FX assets"));
	m_assetsTree->setColumnCount(3);
	m_assetsTree->setHeaderLabels({tr("Kind"), tr("Reference"), tr("Status")});
	m_assetsTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	connect(m_assetsTree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) {
		if (!item) {
			return;
		}
		const QString kind = item->data(0, Qt::UserRole).toString();
		const QString ref = item->text(1);
		if (kind == QStringLiteral("material") && m_host.openMaterial) {
			m_host.openMaterial(ref);
		} else if (m_host.revealInPackage) {
			m_host.revealInPackage(ref);
		}
	});
	m_editorTabs->addTab(m_assetsTree, studioIcon(QStringLiteral("image")), tr("Assets"));

	// --- Tab 3: Problems / Diagnostics ---
	m_problemsTree = new QTreeWidget;
	m_problemsTree->setObjectName(QStringLiteral("fxProblemsTree"));
	m_problemsTree->setAccessibleName(tr("FX diagnostics and problems"));
	m_problemsTree->setColumnCount(3);
	m_problemsTree->setHeaderLabels({tr("Severity"), tr("Line"), tr("Message")});
	m_problemsTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
	connect(m_problemsTree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item) {
		if (!item) {
			return;
		}
		const int stageIdx = item->data(0, Qt::UserRole).toInt();
		const int line = item->data(0, Qt::UserRole + 1).toInt();
		if (stageIdx >= 0) {
			m_editorTabs->setCurrentIndex(kNodeGraphTab);
			m_graph->selectNode(QStringLiteral("stage/%1").arg(stageIdx));
		} else if (line > 0) {
			m_editorTabs->setCurrentIndex(kScriptTab);
			QTextCursor cur(m_editor->document());
			cur.movePosition(QTextCursor::Start);
			cur.movePosition(QTextCursor::Down, QTextCursor::MoveAnchor, line - 1);
			m_editor->setTextCursor(cur);
		}
	});
	m_editorTabs->addTab(m_problemsTree, studioIcon(QStringLiteral("warning")), tr("Problems"));

	layout->addWidget(m_editorTabs, 1);
	return host;
}

void FxWorkbench::setPackage(std::shared_ptr<const PackageArchiveReader> reader, const QString& path, const QString& revision)
{
	m_package = std::move(reader);
	m_packagePath = path;
	m_revision = revision;
	schedulePackageScan();
}

void FxWorkbench::clearPackage()
{
	m_package.reset();
	m_layeredReader.reset();
	m_packagePath.clear();
	m_revision.clear();
	m_library = FxLibrary();
	populateLibraryTree();
	Q_EMIT contentChanged();
}

void FxWorkbench::setBasePackages(const QStringList& paths)
{
	if (m_basePaths == paths) {
		return;
	}
	m_basePaths = paths;
	if (m_package) {
		schedulePackageScan();
	}
}

void FxWorkbench::setReducedMotion(bool reduced)
{
	m_reducedMotion = reduced;
	if (m_preview) {
		m_preview->setReducedMotion(reduced);
	}
}

void FxWorkbench::schedulePackageScan()
{
	if (!m_package || !m_scanLane) {
		return;
	}
	m_scanStatus->setState(OperationState::Running);
	m_scanStatus->setTitle(tr("Scanning FX scripts…"));
	m_scanStatus->show();

	const auto pkg = m_package;
	const QStringList bases = m_basePaths;
	const auto baseLookup = m_host.baseReader;
	QPointer<FxWorkbench> self(this);

	m_scanLane->submit([pkg, bases, baseLookup, self](const MaterialTaskLane::Cancelled& cancelled) -> std::function<void()> {
		QVector<std::shared_ptr<const PackageArchiveReader>> baseReaders;
		for (const QString& bp : bases) {
			if (cancelled()) {
				return {};
			}
			std::shared_ptr<const PackageArchiveReader> br = baseLookup ? baseLookup(bp) : nullptr;
			if (!br) {
				auto archive = std::make_shared<PackageArchive>();
				QString err;
				if (archive->load(bp, &err)) {
					br = std::move(archive);
				}
			}
			if (br) {
				baseReaders.push_back(std::move(br));
			}
		}
		std::shared_ptr<const PackageArchiveReader> layered = baseReaders.isEmpty()
			? pkg
			: std::make_shared<MaterialLayeredReader>(pkg, baseReaders);
		FxLibraryScanOptions opts;
		opts.cancelled = cancelled;
		FxLibrary scanned = scanFxLibrary(*layered, opts);
		if (scanned.cancelled) {
			return {};
		}
		return [self, layered, scanned = std::move(scanned)]() mutable {
			if (!self) {
				return;
			}
			self->m_scanStatus->setState(OperationState::Idle);
			self->m_scanStatus->hide();
			self->m_layeredReader = std::move(layered);
			self->m_library = std::move(scanned);
			self->populateLibraryTree();
			// If package holds real FX and user is still on an untouched template, select the first package FX!
			if (!self->m_dirty && self->m_isTemplate && !self->m_library.winners().isEmpty()) {
				const FxLibraryEntry* first = self->m_library.winners().first();
				self->selectEffect(first->name);
			} else {
				self->resolveCurrentAssetsAsync();
			}
			Q_EMIT self->contentChanged();
		};
	});
}

void FxWorkbench::populateLibraryTree()
{
	m_libraryTree->blockSignals(true);
	m_libraryTree->clear();

	if (!m_library.entries.isEmpty()) {
		auto* pkgRoot = new QTreeWidgetItem(m_libraryTree, {tr("Package & Base Effects (%1)").arg(m_library.winners().size()), QString()});
		pkgRoot->setExpanded(true);
		QFont bold = pkgRoot->font(0);
		bold.setWeight(QFont::DemiBold);
		pkgRoot->setFont(0, bold);

		for (int i = 0; i < m_library.entries.size(); ++i) {
			const FxLibraryEntry& e = m_library.entries.at(i);
			if (e.shadowed) {
				continue;
			}
			QString label = e.name;
			if (e.base) {
				label += tr(" [base]");
			}
			auto* item = new QTreeWidgetItem(pkgRoot, {label, fxSystemShortTag(e.system)});
			item->setData(0, kRoleEntryKind, QStringLiteral("package"));
			item->setData(0, kRoleEntryIndex, i);
			item->setData(0, kRoleSystemId, fxSystemId(e.system));
			item->setToolTip(0, QStringLiteral("%1\n%2 (%3 stages)").arg(e.sourcePath, fxSystemDisplayName(e.system)).arg(e.stageCount));
		}
	}

	auto* tplRoot = new QTreeWidgetItem(m_libraryTree, {tr("Built-in Showcase & Templates"), QString()});
	tplRoot->setExpanded(true);
	QFont bold = tplRoot->font(0);
	bold.setWeight(QFont::DemiBold);
	tplRoot->setFont(0, bold);

	for (const FxTemplate& tpl : fxTemplates()) {
		auto* item = new QTreeWidgetItem(tplRoot, {tpl.title, fxSystemShortTag(tpl.system)});
		item->setData(0, kRoleEntryKind, QStringLiteral("template"));
		item->setData(0, kRoleTemplateId, tpl.id);
		item->setData(0, kRoleSystemId, fxSystemId(tpl.system));
		item->setToolTip(0, tpl.description);
	}

	m_libraryTree->blockSignals(false);
	filterLibraryTree();
}

void FxWorkbench::filterLibraryTree()
{
	const QString needle = m_filter ? m_filter->text().trimmed().toLower() : QString();
	const QString wantedSys = m_systemFilter ? m_systemFilter->currentData().toString() : QString();

	for (int top = 0; top < m_libraryTree->topLevelItemCount(); ++top) {
		QTreeWidgetItem* group = m_libraryTree->topLevelItem(top);
		int visibleChildren = 0;
		for (int c = 0; c < group->childCount(); ++c) {
			QTreeWidgetItem* child = group->child(c);
			const QString sys = child->data(0, kRoleSystemId).toString();
			const bool sysOk = wantedSys.isEmpty() || sys == wantedSys;
			const bool textOk = needle.isEmpty() || child->text(0).toLower().contains(needle)
				|| child->text(1).toLower().contains(needle);
			child->setHidden(!(sysOk && textOk));
			if (sysOk && textOk) {
				++visibleChildren;
			}
		}
		group->setHidden(visibleChildren == 0);
	}
}

void FxWorkbench::activateLibraryItem(QTreeWidgetItem* item)
{
	const QString kind = item->data(0, kRoleEntryKind).toString();
	if (kind == QStringLiteral("template")) {
		loadTemplate(item->data(0, kRoleTemplateId).toString());
		return;
	}
	if (kind == QStringLiteral("package")) {
		const int idx = item->data(0, kRoleEntryIndex).toInt();
		if (idx >= 0 && idx < m_library.entries.size()) {
			const FxLibraryEntry& entry = m_library.entries.at(idx);
			const QString text = (entry.scriptIndex >= 0 && entry.scriptIndex < m_library.scripts.size())
				? m_library.scripts.at(entry.scriptIndex).text
				: serializeFxDefinition(entry.definition);
			const QString filePath = (entry.scriptIndex >= 0 && entry.scriptIndex < m_library.scripts.size())
				? m_library.scripts.at(entry.scriptIndex).filePath
				: QString();
			loadEffectIntoEditors(entry.definition, text, filePath, entry.sourcePath, entry.base, false);
		}
	}
}

void FxWorkbench::loadEffectIntoEditors(const FxDefinition& def, const QString& scriptText, const QString& sourcePath,
	const QString& virtualPath, bool isBase, bool isTemplate)
{
	m_filePath = sourcePath;
	m_virtualPath = virtualPath;
	m_isBase = isBase;
	m_isTemplate = isTemplate;
	m_savedText = scriptText;
	m_soloStage = -1;
	m_mutedStages.fill(false, def.stages.size());

	m_updatingEditor = true;
	m_editor->setReadOnly(isBase);
	m_editor->setPlainText(scriptText);
	m_updatingEditor = false;

	m_graph->setReadOnly(isBase);
	m_overrideBtn->setVisible(isBase && m_package != nullptr);
	m_saveBtn->setEnabled(!isBase);

	setDirty(false);
	syncFromParsedDefinition(def, {}, QStringLiteral("stage/0"));
	resolveCurrentAssetsAsync();
	Q_EMIT contentChanged();
}

void FxWorkbench::syncFromParsedDefinition(const FxDefinition& def, const QVector<FxGraphIdMove>& idMoves, const QString& focusNode)
{
	m_definition = def;
	if (m_mutedStages.size() != def.stages.size()) {
		m_mutedStages.fill(false, def.stages.size());
	}
	if (m_soloStage >= def.stages.size()) {
		m_soloStage = -1;
	}

	m_currentGraph = buildFxGraph(def);
	const QString layoutKey = fxSystemId(def.system) + QLatin1Char('|') + def.name;
	m_graph->setGraph(m_currentGraph, layoutKey, idMoves);
	if (!focusNode.isEmpty()) {
		m_graph->selectNode(focusNode);
	}
	const FxGraphNode* selected = m_currentGraph.node(m_graph->selectedNode());
	m_properties->setNode(selected, m_isBase);

	m_timeline->setDefinition(def);
	m_timeline->setSoloStage(m_soloStage);
	m_timeline->setMutedStages(m_mutedStages);
	if (selected && selected->stageIndex >= 0) {
		m_timeline->setSelectedStage(selected->stageIndex);
	}

	// Sub-effect resolver so Doom 3 .fx references to .prt expand live in 3D!
	auto subResolver = [this](const QString& ref) -> const FxDefinition* {
		if (const FxLibraryEntry* found = m_library.findWinner(ref)) {
			return &found->definition;
		}
		return nullptr;
	};
	m_preview->setEffect(def, m_assets, subResolver);
	m_preview->setSoloStage(m_soloStage);
	m_preview->setMutedStages(m_mutedStages);
	if (m_reducedMotion) {
		m_preview->setTime(std::min(0.35, def.estimatedCycleSeconds() * 0.25));
	}

	const int convIdx = m_convertBox->findData(fxSystemId(def.system));
	if (convIdx >= 0) {
		m_convertBox->setCurrentIndex(convIdx);
	}

	refreshAssetsAndProblems();
	refreshTransportUi();
}

void FxWorkbench::onScriptTextEdited()
{
	if (m_updatingEditor || m_isBase) {
		return;
	}
	setDirty(m_editor->toPlainText() != m_savedText);
	m_reparseTimer->start();
}

void FxWorkbench::reparseCurrentScript()
{
	const QString text = m_editor->toPlainText();
	const FxDocument doc = parseFxScript(text, m_filePath.isEmpty() ? m_virtualPath : m_filePath, m_definition.system);
	const FxDefinition* found = doc.find(m_definition.name);
	if (!found && !doc.effects.isEmpty()) {
		found = &doc.effects.first();
	}
	if (!found) {
		FxDefinition empty = m_definition;
		empty.stages.clear();
		empty.diagnostics = doc.diagnostics;
		syncFromParsedDefinition(empty);
		return;
	}
	FxDefinition parsed = *found;
	if (m_layeredReader) {
		parsed.diagnostics.append(validateFxDefinition(parsed, m_layeredReader.get()));
	}
	syncFromParsedDefinition(parsed);
}

void FxWorkbench::refreshAssetsAndProblems()
{
	m_assetsTree->clear();
	const auto addAsset = [&](const QString& kindId, const QString& kindLabel, const QString& ref) {
		const QString key = ref.trimmed().toLower();
		const QString status = m_assets ? m_assets->statuses.value(key, QStringLiteral("procedural")) : QStringLiteral("procedural");
		const QString statusText = status == QStringLiteral("found") ? tr("Resolved from package") : tr("Procedural 3D preview");
		auto* item = new QTreeWidgetItem(m_assetsTree, {kindLabel, ref, statusText});
		item->setData(0, Qt::UserRole, kindId);
	};
	for (const QString& m : m_definition.referencedMaterials()) {
		addAsset(QStringLiteral("material"), tr("Material"), m);
	}
	for (const QString& m : m_definition.referencedModels()) {
		addAsset(QStringLiteral("model"), tr("3D Model"), m);
	}
	for (const QString& s : m_definition.referencedSounds()) {
		addAsset(QStringLiteral("sound"), tr("Sound"), s);
	}
	for (const QString& fx : m_definition.referencedSubEffects()) {
		addAsset(QStringLiteral("subeffect"), tr("Sub-Effect"), fx);
	}

	m_problemsTree->clear();
	for (const FxDiagnostic& d : m_definition.diagnostics) {
		const QString sev = d.severity == FxDiagnosticSeverity::Error
			? tr("Error")
			: (d.severity == FxDiagnosticSeverity::Warning ? tr("Warning") : tr("Info"));
		auto* item = new QTreeWidgetItem(m_problemsTree, {sev, d.line > 0 ? QString::number(d.line) : QStringLiteral("—"), d.message});
		item->setData(0, Qt::UserRole, d.stageIndex);
		item->setData(0, Qt::UserRole + 1, d.line);
	}
	const int probCount = static_cast<int>(m_definition.diagnostics.size());
	m_editorTabs->setTabText(kProblemsTab, probCount > 0 ? tr("Problems (%1)").arg(probCount) : tr("Problems"));
}

void FxWorkbench::refreshTransportUi()
{
	if (!m_playBtn || !m_timeLabel) {
		return;
	}
	m_playBtn->setIcon(studioIcon(m_preview->isPlaying() ? QStringLiteral("pause") : QStringLiteral("play")));
	const double cur = m_preview->time();
	const double total = m_definition.isValid() ? m_definition.estimatedCycleSeconds() : 2.0;
	m_timeLabel->setText(QStringLiteral("%1s / %2s").arg(QString::number(cur, 'f', 2), QString::number(total, 'f', 2)));
}

void FxWorkbench::refreshSoloMuteState()
{
	m_timeline->setSoloStage(m_soloStage);
	m_timeline->setMutedStages(m_mutedStages);
	m_graph->setSoloStage(m_soloStage);
	m_preview->setSoloStage(m_soloStage);
	m_preview->setMutedStages(m_mutedStages);
}

void FxWorkbench::resolveCurrentAssetsAsync()
{
	if (!m_assetLane) {
		return;
	}
	const auto reader = m_layeredReader ? m_layeredReader : m_package;
	if (!reader) {
		m_assets.reset();
		m_graph->setThumbnails({});
		refreshAssetsAndProblems();
		return;
	}
	const FxDefinition defCopy = m_definition;
	QPointer<FxWorkbench> self(this);
	m_assetLane->submit([defCopy, reader, self](const MaterialTaskLane::Cancelled& cancelled) -> std::function<void()> {
		auto bundle = std::make_shared<FxAssetBundle>(resolveFxAssets(defCopy, reader.get(), cancelled));
		if (cancelled()) {
			return {};
		}
		return [self, bundle]() {
			if (!self) {
				return;
			}
			self->m_assets = bundle;
			self->m_graph->setThumbnails(bundle->textures);
			auto subResolver = [self](const QString& ref) -> const FxDefinition* {
				if (const FxLibraryEntry* found = self->m_library.findWinner(ref)) {
					return &found->definition;
				}
				return nullptr;
			};
			self->m_preview->setEffect(self->m_definition, bundle, subResolver);
			self->refreshAssetsAndProblems();
		};
	});
}

void FxWorkbench::setDirty(bool dirty)
{
	if (m_dirty == dirty) {
		return;
	}
	m_dirty = dirty;
	Q_EMIT unsavedChangesChanged(m_dirty);
	Q_EMIT contentChanged();
}

void FxWorkbench::showAddStageMenu(const QPoint& globalPos)
{
	if (m_isBase) {
		Q_EMIT statusMessage(tr("Base package effects are read-only. Click Override in Package to edit."));
		return;
	}
	QMenu menu(this);
	QHash<QString, QMenu*> cats;
	for (const FxGraphStageTemplate& tpl : fxGraphStageTemplates()) {
		QMenu* sub = cats.value(tpl.category);
		if (!sub) {
			sub = menu.addMenu(tpl.category);
			cats.insert(tpl.category, sub);
		}
		QAction* act = sub->addAction(tpl.title);
		act->setToolTip(tpl.description);
		connect(act, &QAction::triggered, this, [this, kind = tpl.kind]() {
			FxGraphEdit edit;
			edit.kind = FxGraphEditKind::AddStage;
			edit.stageKind = kind;
			QString err;
			if (!applyGraphEdit(edit, &err) && !err.isEmpty()) {
				Q_EMIT statusMessage(err);
			}
		});
	}
	menu.exec(globalPos);
}

bool FxWorkbench::openScript(const QString& path, QString* error)
{
	QString err;
	FxLibrary scanned = scanLooseFxFile(path, &err);
	if (scanned.scripts.isEmpty()) {
		if (error) {
			*error = err.isEmpty() ? tr("Could not read FX script %1.").arg(path) : err;
		}
		return false;
	}
	const QString text = scanned.scripts.first().text;
	FxDefinition def;
	if (!scanned.entries.isEmpty()) {
		def = scanned.entries.first().definition;
	} else {
		def.name = QFileInfo(path).completeBaseName();
		def.system = scanned.scripts.first().system != FxSystem::Unknown ? scanned.scripts.first().system : FxSystem::Quake4Bse;
		def.sourcePath = path;
	}
	loadEffectIntoEditors(def, text, path, QFileInfo(path).fileName(), false, false);
	Q_EMIT statusMessage(tr("Opened FX script %1.").arg(QFileInfo(path).fileName()));
	return true;
}

void FxWorkbench::noteFileChanged(const QString& path)
{
	if (!m_filePath.isEmpty() && !m_dirty && QFileInfo(m_filePath).absoluteFilePath().compare(QFileInfo(path).absoluteFilePath(), Qt::CaseInsensitive) == 0) {
		openScript(m_filePath);
	}
}

bool FxWorkbench::loadTemplate(const QString& templateId, const QString& customName)
{
	const FxTemplate* tpl = findFxTemplate(templateId);
	if (!tpl) {
		return false;
	}
	const QString text = instantiateFxTemplate(*tpl, customName);
	const QString synthPath = QStringLiteral("%1/%2.%3")
								  .arg(fxSystemDefaultFolder(tpl->system),
									  customName.isEmpty() ? tpl->id : QFileInfo(customName).completeBaseName(),
									  fxSystemDefaultExtension(tpl->system));
	const FxDocument doc = parseFxScript(text, synthPath, tpl->system);
	if (doc.effects.isEmpty()) {
		return false;
	}
	loadEffectIntoEditors(doc.effects.first(), text, QString(), synthPath, false, true);
	return true;
}

void FxWorkbench::showNewEffectDialog()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("New Visual Effect"));
	auto* form = new QFormLayout(&dialog);

	auto* tplBox = new QComboBox(&dialog);
	for (const FxTemplate& tpl : fxTemplates()) {
		tplBox->addItem(tpl.title, tpl.id);
	}
	auto* nameEdit = new QLineEdit(&dialog);
	const auto syncDefaultName = [&]() {
		if (const FxTemplate* t = findFxTemplate(tplBox->currentData().toString())) {
			nameEdit->setText(t->defaultName);
		}
	};
	syncDefaultName();
	connect(tplBox, &QComboBox::currentIndexChanged, &dialog, syncDefaultName);

	form->addRow(tr("Template:"), tplBox);
	form->addRow(tr("Effect Name:"), nameEdit);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	form->addRow(buttons);

	if (dialog.exec() == QDialog::Accepted) {
		loadTemplate(tplBox->currentData().toString(), nameEdit->text().trimmed());
		setDirty(true);
		Q_EMIT statusMessage(tr("Created new effect '%1'.").arg(m_definition.name));
	}
}

bool FxWorkbench::hasContent() const
{
	return m_definition.isValid() || !m_library.isEmpty();
}

QString FxWorkbench::summary() const
{
	if (!m_definition.isValid()) {
		return tr("No effect loaded");
	}
	QString s = QStringLiteral("%1 · %2 · %3")
					.arg(m_definition.name, fxSystemShortTag(m_definition.system),
						tr("%n stage(s)", nullptr, static_cast<int>(m_definition.stages.size())));
	if (m_dirty) {
		s += QStringLiteral(" · ") + tr("modified");
	}
	return s;
}

void FxWorkbench::discardUnsavedChanges()
{
	m_updatingEditor = true;
	m_editor->setPlainText(m_savedText);
	m_updatingEditor = false;
	setDirty(false);
	reparseCurrentScript();
}

bool FxWorkbench::saveCurrent(QString* error)
{
	if (m_isBase) {
		return overrideInPackage(error);
	}
	const QString text = m_editor->toPlainText();
	if (!m_filePath.isEmpty()) {
		return saveAs(m_filePath, error);
	}
	if (m_package && m_host.stageFile && !m_virtualPath.isEmpty()) {
		if (!m_host.stageFile(text.toUtf8(), m_virtualPath, error)) {
			return false;
		}
		m_savedText = text;
		m_isTemplate = false;
		setDirty(false);
		Q_EMIT statusMessage(tr("Staged FX script %1 into the open package.").arg(m_virtualPath));
		return true;
	}
	chooseSaveAs();
	return !m_dirty;
}

bool FxWorkbench::saveAs(const QString& path, QString* error)
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		if (error) {
			*error = tr("Could not write %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	const QString text = m_editor->toPlainText();
	file.write(text.toUtf8());
	if (!file.commit()) {
		if (error) {
			*error = tr("Could not save %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	m_filePath = path;
	m_savedText = text;
	m_isTemplate = false;
	setDirty(false);
	Q_EMIT statusMessage(tr("Saved FX script to %1.").arg(QDir::toNativeSeparators(path)));
	return true;
}

void FxWorkbench::chooseSaveAs()
{
	const QString ext = fxSystemDefaultExtension(m_definition.system);
	const QString suggested = QFileInfo(m_definition.name).fileName() + QLatin1Char('.') + ext;
	const QString path = QFileDialog::getSaveFileName(this, tr("Save FX Script"), suggested,
		tr("FX scripts (*.fx *.prt *.efx *.particle);;All files (*.*)"));
	if (path.isEmpty()) {
		return;
	}
	QString err;
	if (!saveAs(path, &err) && !err.isEmpty()) {
		QMessageBox::warning(this, tr("Save FX Script"), err);
	}
}

void FxWorkbench::chooseExportPreview(bool sheet)
{
	const QString suggested = QFileInfo(m_definition.name).completeBaseName() + (sheet ? QStringLiteral("_sheet.png") : QStringLiteral(".png"));
	const QString path = QFileDialog::getSaveFileName(this, sheet ? tr("Export FX Animation Sheet") : tr("Export FX 3D Frame"),
		suggested, tr("PNG images (*.png)"));
	if (path.isEmpty()) {
		return;
	}
	QString err;
	if (exportPreview(path, sheet ? 9 : 1, QSize(768, 512), &err)) {
		Q_EMIT statusMessage(tr("Exported 3D FX preview to %1.").arg(QDir::toNativeSeparators(path)));
	} else if (!err.isEmpty()) {
		QMessageBox::warning(this, tr("Export FX Preview"), err);
	}
}

bool FxWorkbench::exportPreview(const QString& path, int frames, const QSize& size, QString* error)
{
	if (!m_definition.isValid()) {
		if (error) {
			*error = tr("No effect is loaded to export.");
		}
		return false;
	}
	FxRenderOptions opts = m_preview->currentRenderOptions();
	if (size.isValid() && !size.isEmpty()) {
		opts.size = size;
	}
	const FxRenderResult res = frames > 1
		? renderFxContactSheet(m_definition, m_assets.get(), opts, frames)
		: renderFxFrame(m_definition, m_assets.get(), opts);
	if (res.image.isNull()) {
		if (error) {
			*error = res.error.isEmpty() ? tr("Could not render FX preview.") : res.error;
		}
		return false;
	}
	return writeImageAtomically(path, res.image, error);
}

bool FxWorkbench::overrideInPackage(QString* error)
{
	if (!m_package || !m_host.stageFile) {
		if (error) {
			*error = tr("Open a writable package before overriding a base effect.");
		}
		return false;
	}
	FxLibraryEntry synthetic;
	synthetic.system = m_definition.system;
	synthetic.sourcePath = m_virtualPath;
	const QString targetPath = fxOverrideVirtualPath(synthetic);
	const QString text = serializeFxDefinition(m_definition);
	if (!m_host.stageFile(text.toUtf8(), targetPath, error)) {
		return false;
	}
	m_virtualPath = targetPath;
	m_isBase = false;
	m_isTemplate = false;
	m_savedText = text;
	m_editor->setReadOnly(false);
	m_graph->setReadOnly(false);
	m_overrideBtn->hide();
	m_saveBtn->setEnabled(true);
	setDirty(false);
	Q_EMIT statusMessage(tr("Copied base effect into package at %1.").arg(targetPath));
	return true;
}

bool FxWorkbench::convertCurrentSystem(FxSystem targetSystem, QString* error)
{
	if (!m_definition.isValid() || m_isBase) {
		return false;
	}
	FxGraphEdit edit;
	edit.kind = FxGraphEditKind::ConvertSystem;
	edit.node = QStringLiteral("output");
	edit.value = fxSystemId(targetSystem);
	return applyGraphEdit(edit, error);
}

bool FxWorkbench::selectEffect(const QString& name)
{
	const FxLibraryEntry* found = m_library.findWinner(name);
	if (!found) {
		return false;
	}
	const QString text = (found->scriptIndex >= 0 && found->scriptIndex < m_library.scripts.size())
		? m_library.scripts.at(found->scriptIndex).text
		: serializeFxDefinition(found->definition);
	const QString filePath = (found->scriptIndex >= 0 && found->scriptIndex < m_library.scripts.size())
		? m_library.scripts.at(found->scriptIndex).filePath
		: QString();
	loadEffectIntoEditors(found->definition, text, filePath, found->sourcePath, found->base, false);
	return true;
}

bool FxWorkbench::applyGraphEdit(const FxGraphEdit& edit, QString* error)
{
	if (m_isBase) {
		if (error) {
			*error = tr("Base package effects are read-only; override in package first.");
		}
		return false;
	}
	const QString currentText = m_editor->toPlainText();
	const FxGraphEditResult res = applyFxGraphEdit(currentText, m_filePath.isEmpty() ? m_virtualPath : m_filePath,
		m_definition.name, edit, m_definition.system);
	if (!res.ok) {
		if (error) {
			*error = res.error;
		}
		return false;
	}

	// Replace document text inside a single edit block so Ctrl+Z undoes any graph edit cleanly!
	m_updatingEditor = true;
	QTextCursor cur(m_editor->document());
	cur.beginEditBlock();
	cur.select(QTextCursor::Document);
	cur.insertText(res.text);
	cur.endEditBlock();
	m_updatingEditor = false;

	setDirty(m_editor->toPlainText() != m_savedText);
	syncFromParsedDefinition(res.definition, res.idMoves, res.focusNode);
	return true;
}

QString FxWorkbench::currentScriptText() const
{
	return m_editor ? m_editor->toPlainText() : QString();
}

QByteArray FxWorkbench::saveState() const
{
	QJsonObject obj;
	if (m_mainSplitter) {
		obj.insert(QStringLiteral("mainSplitter"), QString::fromLatin1(m_mainSplitter->saveState().toBase64()));
	}
	if (m_rightSplitter) {
		obj.insert(QStringLiteral("rightSplitter"), QString::fromLatin1(m_rightSplitter->saveState().toBase64()));
	}
	if (m_graphSplitter) {
		obj.insert(QStringLiteral("graphSplitter"), QString::fromLatin1(m_graphSplitter->saveState().toBase64()));
	}
	return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

void FxWorkbench::restoreState(const QByteArray& state)
{
	if (state.isEmpty()) {
		return;
	}
	const QJsonObject obj = QJsonDocument::fromJson(state).object();
	if (m_mainSplitter && obj.contains(QStringLiteral("mainSplitter"))) {
		m_mainSplitter->restoreState(QByteArray::fromBase64(obj.value(QStringLiteral("mainSplitter")).toString().toLatin1()));
	}
	if (m_rightSplitter && obj.contains(QStringLiteral("rightSplitter"))) {
		m_rightSplitter->restoreState(QByteArray::fromBase64(obj.value(QStringLiteral("rightSplitter")).toString().toLatin1()));
	}
	if (m_graphSplitter && obj.contains(QStringLiteral("graphSplitter"))) {
		m_graphSplitter->restoreState(QByteArray::fromBase64(obj.value(QStringLiteral("graphSplitter")).toString().toLatin1()));
	}
}

void FxWorkbench::scheduleStateSave()
{
	if (m_stateTimer) {
		m_stateTimer->start();
	}
}

void FxWorkbench::changeEvent(QEvent* event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::PaletteChange && m_highlighter) {
		m_highlighter->refreshTheme();
	}
}

void FxWorkbench::showEvent(QShowEvent* event)
{
	QWidget::showEvent(event);
	if (m_preview && m_preview->hasEffect() && !m_reducedMotion && !m_preview->isPlaying()) {
		m_preview->setPlaying(true);
		refreshTransportUi();
	}
}

} // namespace slopstudio
