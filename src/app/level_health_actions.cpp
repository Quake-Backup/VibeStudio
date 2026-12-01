// Map Health quick-fix and ignore controls for the Levels Health tab.
// Shares geometry/structure validators and one-undo repairs with `map repair`
// (core/level_map_health.h).

#include "app/application_shell.h"
#include "app/level_scene_panel.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "core/level_map_health.h"

#include <QHBoxLayout>
#include <QListWidget>
#include <QMenu>
#include <QStatusBar>
#include <QToolButton>
#include <QWidget>

namespace slopstudio {

namespace {

constexpr int kHealthIssueIdRole = Qt::UserRole + 10;
constexpr int kHealthIssueKindRole = Qt::UserRole + 11;
constexpr int kHealthIssueFixableRole = Qt::UserRole + 12;
constexpr int kHealthIssueIgnoredRole = Qt::UserRole + 13;

OperationState healthIssueState(const LevelHealthIssue& issue)
{
	if (issue.ignored) {
		return OperationState::Idle;
	}
	switch (issue.severity) {
	case LevelMapIssueSeverity::Error:
		return OperationState::Failed;
	case LevelMapIssueSeverity::Warning:
		return OperationState::Warning;
	case LevelMapIssueSeverity::Info:
		return OperationState::Idle;
	}
	return OperationState::Warning;
}

QIcon healthIssueIcon(const LevelHealthIssue& issue)
{
	if (issue.ignored) {
		return studioIcon(QStringLiteral("eye"), StudioIconTone::Muted);
	}
	switch (issue.severity) {
	case LevelMapIssueSeverity::Error:
		return studioIcon(QStringLiteral("error"), StudioIconTone::Danger);
	case LevelMapIssueSeverity::Warning:
		return studioIcon(QStringLiteral("warning"), StudioIconTone::Warning);
	case LevelMapIssueSeverity::Info:
		return studioIcon(QStringLiteral("check"), StudioIconTone::Muted);
	}
	return studioIcon(QStringLiteral("warning"), StudioIconTone::Warning);
}

} // namespace

QWidget* ApplicationShell::buildLevelHealthActionBar()
{
	auto* bar = new QWidget;
	bar->setObjectName(QStringLiteral("levelHealthActionBar"));
	bar->setAccessibleName(tr("Map health actions"));
	auto* layout = new QHBoxLayout(bar);
	layout->setContentsMargins(0, 0, 0, 4);
	layout->setSpacing(4);

	m_levelHealthFixSelected = new QToolButton;
	m_levelHealthFixSelected->setObjectName(QStringLiteral("levelHealthFixSelected"));
	m_levelHealthFixSelected->setText(tr("Fix"));
	m_levelHealthFixSelected->setIcon(studioIcon(QStringLiteral("check")));
	m_levelHealthFixSelected->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_levelHealthFixSelected->setAccessibleName(tr("Fix selected health issue"));
	m_levelHealthFixSelected->setAccessibleDescription(tr("Apply the automatic fix for the highlighted map health issue as one undo step."));
	m_levelHealthFixSelected->setToolTip(tr("Fix the selected health issue as one undo step."));
	connect(m_levelHealthFixSelected, &QToolButton::clicked, this, [this]() { repairSelectedLevelHealthIssue(); });
	layout->addWidget(m_levelHealthFixSelected);

	m_levelHealthFixAll = new QToolButton;
	m_levelHealthFixAll->setObjectName(QStringLiteral("levelHealthFixAll"));
	m_levelHealthFixAll->setText(tr("Fix All"));
	m_levelHealthFixAll->setIcon(studioIcon(QStringLiteral("hammer")));
	m_levelHealthFixAll->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_levelHealthFixAll->setPopupMode(QToolButton::MenuButtonPopup);
	m_levelHealthFixAll->setAccessibleName(tr("Fix all map health issues"));
	m_levelHealthFixAll->setAccessibleDescription(tr("Fix every fixable health issue, every issue of the highlighted kind, or issues in the current selection."));
	m_levelHealthFixAll->setToolTip(tr("Fix all fixable health issues in one undo step."));
	auto* fixMenu = new QMenu(m_levelHealthFixAll);
	fixMenu->setObjectName(QStringLiteral("levelHealthFixAllMenu"));
	QAction* fixAllAction = fixMenu->addAction(tr("Fix All Fixable Issues"), this, [this]() { repairLevelHealthIssues(); });
	fixAllAction->setObjectName(QStringLiteral("levelHealthFixAllAction"));
	QAction* fixKindAction = fixMenu->addAction(tr("Fix All of Selected Kind"), this, [this]() {
		const QListWidgetItem* current = m_levelMapValidation ? m_levelMapValidation->currentItem() : nullptr;
		const QString kindId = current ? current->data(kHealthIssueKindRole).toString() : QString();
		if (!kindId.isEmpty()) {
			repairLevelHealthIssues(kindId, false);
		}
	});
	fixKindAction->setObjectName(QStringLiteral("levelHealthFixKindAction"));
	QAction* fixSelectionAction = fixMenu->addAction(tr("Fix Issues in Selection"), this, [this]() { repairLevelHealthIssues(QString(), true); });
	fixSelectionAction->setObjectName(QStringLiteral("levelHealthFixSelectionAction"));
	connect(fixMenu, &QMenu::aboutToShow, this, [this, fixAllAction, fixKindAction, fixSelectionAction]() {
		const bool hasFixable = m_levelHealthReport.fixableCount > 0;
		fixAllAction->setEnabled(hasFixable);
		const QListWidgetItem* current = m_levelMapValidation ? m_levelMapValidation->currentItem() : nullptr;
		const QString kindId = current ? current->data(kHealthIssueKindRole).toString() : QString();
		bool kindFixable = false;
		if (!kindId.isEmpty()) {
			for (const LevelHealthIssue& issue : std::as_const(m_levelHealthReport.issues)) {
				if (issue.kindId == kindId && issue.fixable && !issue.ignored) {
					kindFixable = true;
					break;
				}
			}
		}
		fixKindAction->setEnabled(kindFixable);
		fixSelectionAction->setEnabled(hasFixable && !m_levelMapDocument.selection.isEmpty());
	});
	m_levelHealthFixAll->setMenu(fixMenu);
	connect(m_levelHealthFixAll, &QToolButton::clicked, this, [this]() { repairLevelHealthIssues(); });
	layout->addWidget(m_levelHealthFixAll);

	m_levelHealthIgnore = new QToolButton;
	m_levelHealthIgnore->setObjectName(QStringLiteral("levelHealthIgnore"));
	m_levelHealthIgnore->setText(tr("Ignore"));
	m_levelHealthIgnore->setToolButtonStyle(Qt::ToolButtonTextOnly);
	m_levelHealthIgnore->setAccessibleName(tr("Ignore or unignore selected health issue"));
	m_levelHealthIgnore->setAccessibleDescription(tr("Persistently hide or restore the selected health issue for this map."));
	m_levelHealthIgnore->setToolTip(tr("Ignore or unignore the selected health issue for this map."));
	connect(m_levelHealthIgnore, &QToolButton::clicked, this, [this]() { toggleSelectedLevelHealthIssueIgnored(); });
	layout->addWidget(m_levelHealthIgnore);

	m_levelHealthShowIgnoredButton = new QToolButton;
	m_levelHealthShowIgnoredButton->setObjectName(QStringLiteral("levelHealthShowIgnored"));
	m_levelHealthShowIgnoredButton->setText(tr("Ignored"));
	m_levelHealthShowIgnoredButton->setCheckable(true);
	m_levelHealthShowIgnoredButton->setChecked(m_levelHealthShowIgnored);
	m_levelHealthShowIgnoredButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
	m_levelHealthShowIgnoredButton->setAccessibleName(tr("Show ignored health issues"));
	m_levelHealthShowIgnoredButton->setAccessibleDescription(tr("Include health issues that were ignored on this map."));
	m_levelHealthShowIgnoredButton->setToolTip(tr("Show or hide issues ignored on this map."));
	connect(m_levelHealthShowIgnoredButton, &QToolButton::toggled, this, [this](bool checked) {
		if (m_levelHealthShowIgnored == checked) {
			return;
		}
		m_levelHealthShowIgnored = checked;
		refreshLevelMapWorkbench();
	});
	layout->addWidget(m_levelHealthShowIgnoredButton);
	layout->addStretch(1);

	updateLevelHealthActionBar();
	return bar;
}

void ApplicationShell::appendLevelMapHealthIssues()
{
	m_levelHealthReport = {};
	if (!m_levelMapValidation || m_levelMapDocument.format == LevelMapFormat::Unknown) {
		updateLevelHealthActionBar();
		return;
	}

	LevelHealthOptions options;
	options.gridSize = 1.0;
	options.includeIgnored = m_levelHealthShowIgnored;
	m_levelHealthReport = analyzeLevelMapHealth(m_levelMapDocument, options);

	const bool hasVisibleIssues = !m_levelHealthReport.issues.isEmpty();
	const bool hasIgnored = m_levelHealthReport.ignoredCount > 0;
	if (hasVisibleIssues || hasIgnored) {
		const OperationState headerState = m_levelHealthReport.errorCount > 0 ? OperationState::Failed
			: m_levelHealthReport.warningCount > 0                            ? OperationState::Warning
																			  : OperationState::Completed;
		QString summary;
		if (hasVisibleIssues) {
			summary = hasIgnored
				? tr("HEALTH [%1]\n%n geometric or structural issue(s) (%2 fixable, %3 ignored).", nullptr,
					  static_cast<int>(m_levelHealthReport.issues.size()))
					  .arg(operationStateDisplayName(headerState))
					  .arg(m_levelHealthReport.fixableCount)
					  .arg(m_levelHealthReport.ignoredCount)
				: tr("HEALTH [%1]\n%n geometric or structural issue(s) (%2 fixable).", nullptr,
					  static_cast<int>(m_levelHealthReport.issues.size()))
					  .arg(operationStateDisplayName(headerState))
					  .arg(m_levelHealthReport.fixableCount);
		} else {
			summary = tr("HEALTH [%1]\nNo active issues (%n ignored).", nullptr, m_levelHealthReport.ignoredCount)
				.arg(operationStateDisplayName(headerState));
		}
		auto* header = new QListWidgetItem(summary);
		header->setData(Qt::UserRole + 2, operationStateId(headerState));
		m_levelMapValidation->addItem(header);

		int shown = 0;
		for (const LevelHealthIssue& issue : std::as_const(m_levelHealthReport.issues)) {
			if (shown++ >= 60) {
				auto* more = new QListWidgetItem(
					tr("%n further health issue(s) not listed.", nullptr, static_cast<int>(m_levelHealthReport.issues.size()) - shown + 1));
				more->setFlags(more->flags() & ~Qt::ItemIsEnabled);
				m_levelMapValidation->addItem(more);
				break;
			}
			const QString suffix = issue.ignored ? tr(" [ignored]") : QString();
			auto* item = new QListWidgetItem(healthIssueIcon(issue), tr("  %1 %2%3").arg(issue.kindId, issue.message, suffix));
			if (!issue.selectors.isEmpty()) {
				item->setData(Qt::UserRole, issue.selectors.first());
			}
			item->setData(Qt::UserRole + 2, operationStateId(healthIssueState(issue)));
			item->setData(kHealthIssueIdRole, issue.id);
			item->setData(kHealthIssueKindRole, issue.kindId);
			item->setData(kHealthIssueFixableRole, issue.fixable);
			item->setData(kHealthIssueIgnoredRole, issue.ignored);
			if (issue.fixable && !issue.fixLabel.isEmpty()) {
				item->setToolTip(tr("%1\nQuick fix: %2").arg(issue.message, issue.fixLabel));
			} else {
				item->setToolTip(issue.message);
			}
			m_levelMapValidation->addItem(item);
		}
	}

	updateLevelHealthActionBar();
}

void ApplicationShell::updateLevelHealthActionBar()
{
	const bool hasMap = m_levelMapDocument.format != LevelMapFormat::Unknown;
	const bool quakeFamily = m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map;
	const QListWidgetItem* current = m_levelMapValidation ? m_levelMapValidation->currentItem() : nullptr;
	const QString issueId = current ? current->data(kHealthIssueIdRole).toString() : QString();
	const bool hasIssueRow = hasMap && !issueId.isEmpty();
	const bool selectedFixable = hasIssueRow && current->data(kHealthIssueFixableRole).toBool() && !current->data(kHealthIssueIgnoredRole).toBool();
	const bool selectedIgnored = hasIssueRow && current->data(kHealthIssueIgnoredRole).toBool();

	if (m_levelHealthFixSelected) {
		m_levelHealthFixSelected->setEnabled(selectedFixable);
		if (selectedFixable) {
			for (const LevelHealthIssue& issue : std::as_const(m_levelHealthReport.issues)) {
				if (issue.id == issueId && !issue.fixLabel.isEmpty()) {
					m_levelHealthFixSelected->setToolTip(issue.fixLabel);
					break;
				}
			}
		} else {
			m_levelHealthFixSelected->setToolTip(tr("Select a fixable health issue to repair it."));
		}
	}
	if (m_levelHealthFixAll) {
		m_levelHealthFixAll->setEnabled(hasMap && m_levelHealthReport.fixableCount > 0);
	}
	if (m_levelHealthIgnore) {
		m_levelHealthIgnore->setEnabled(hasIssueRow && quakeFamily);
		m_levelHealthIgnore->setText(selectedIgnored ? tr("Unignore") : tr("Ignore"));
		m_levelHealthIgnore->setToolTip(selectedIgnored
				? tr("Restore this health issue so it appears in future checks.")
				: tr("Ignore this health issue on the current map."));
	}
	if (m_levelHealthShowIgnoredButton) {
		const QSignalBlocker blocker(m_levelHealthShowIgnoredButton);
		m_levelHealthShowIgnoredButton->setChecked(m_levelHealthShowIgnored);
		m_levelHealthShowIgnoredButton->setEnabled(hasMap && quakeFamily);
		m_levelHealthShowIgnoredButton->setText(m_levelHealthReport.ignoredCount > 0
				? tr("Ignored (%1)").arg(m_levelHealthReport.ignoredCount)
				: tr("Ignored"));
	}
}

bool ApplicationShell::repairSelectedLevelHealthIssue()
{
	if (!m_levelMapValidation || m_levelMapDocument.format == LevelMapFormat::Unknown) {
		return false;
	}
	const QListWidgetItem* current = m_levelMapValidation->currentItem();
	const QString issueId = current ? current->data(kHealthIssueIdRole).toString() : QString();
	if (issueId.isEmpty()) {
		return false;
	}
	QVector<LevelHealthIssue> targets;
	for (const LevelHealthIssue& issue : std::as_const(m_levelHealthReport.issues)) {
		if (issue.id == issueId && issue.fixable && !issue.ignored) {
			targets.push_back(issue);
			break;
		}
	}
	if (targets.isEmpty()) {
		statusBar()->showMessage(tr("The selected health issue has no automatic fix."), 4000);
		return false;
	}
	LevelHealthOptions options;
	options.gridSize = 1.0;
	LevelHealthRepairReport report;
	QString error;
	if (!repairLevelMapHealth(&m_levelMapDocument, targets, options, &report, &error)) {
		statusBar()->showMessage(tr("Could not fix health issue: %1").arg(error), 5000);
		return false;
	}
	recordActivity(tr("Map health repaired"), report.summaryLines.join(QStringLiteral("; ")), QStringLiteral("level-map"), OperationState::Completed,
		tr("Unsaved map edit"));
	refreshLevelMapWorkbench();
	statusBar()->showMessage(tr("%1 Undo reverses the repair.").arg(report.summaryLines.join(QStringLiteral(" "))), 4000);
	return true;
}

bool ApplicationShell::repairLevelHealthIssues(const QString& onlyKind, bool selectionOnly)
{
	if (m_levelMapDocument.format == LevelMapFormat::Unknown) {
		return false;
	}
	LevelHealthOptions options;
	options.gridSize = 1.0;
	options.includeIgnored = false;
	if (!onlyKind.isEmpty()) {
		options.onlyKinds.insert(onlyKind);
	}
	if (selectionOnly) {
		for (const LevelMapSelectionRef& ref : std::as_const(m_levelMapDocument.selection)) {
			const QString id = levelMapSelectionRefId(ref);
			if (!id.isEmpty()) {
				options.onlySelectors.insert(id);
			}
		}
		if (options.onlySelectors.isEmpty()) {
			statusBar()->showMessage(tr("Select objects before repairing health issues in the selection."), 4000);
			return false;
		}
	}
	const LevelHealthReport report = analyzeLevelMapHealth(m_levelMapDocument, options);
	QVector<LevelHealthIssue> targets;
	for (const LevelHealthIssue& issue : report.issues) {
		if (issue.fixable && !issue.ignored) {
			targets.push_back(issue);
		}
	}
	if (targets.isEmpty()) {
		setMode(StudioMode::Levels);
		showLevelSidebarPage(QStringLiteral("health"), QStringLiteral("health.problems"), false);
		statusBar()->showMessage(tr("No automatic map health fixes are needed."), 4000);
		return false;
	}
	LevelHealthRepairReport repairReport;
	QString error;
	if (!repairLevelMapHealth(&m_levelMapDocument, targets, options, &repairReport, &error)) {
		statusBar()->showMessage(tr("Map health repair failed: %1").arg(error), 5000);
		return false;
	}
	recordActivity(tr("Map health repaired"), repairReport.summaryLines.join(QStringLiteral("; ")), QStringLiteral("level-map"), OperationState::Completed,
		tr("Unsaved map edit"));
	refreshLevelMapWorkbench();
	statusBar()->showMessage(tr("%1 Undo reverses the repair.").arg(repairReport.summaryLines.join(QStringLiteral(" "))), 4000);
	return true;
}

bool ApplicationShell::toggleSelectedLevelHealthIssueIgnored()
{
	if (!m_levelMapValidation || m_levelMapDocument.format == LevelMapFormat::Unknown) {
		return false;
	}
	const QListWidgetItem* current = m_levelMapValidation->currentItem();
	const QString issueId = current ? current->data(kHealthIssueIdRole).toString() : QString();
	if (issueId.isEmpty()) {
		return false;
	}
	const bool currentlyIgnored = current->data(kHealthIssueIgnoredRole).toBool();
	QString error;
	if (!setLevelMapHealthIssueIgnored(&m_levelMapDocument, issueId, !currentlyIgnored, &error)) {
		statusBar()->showMessage(tr("Could not update ignored health issue: %1").arg(error), 5000);
		return false;
	}
	recordActivity(!currentlyIgnored ? tr("Health issue ignored") : tr("Health issue restored"), issueId, QStringLiteral("level-map"),
		OperationState::Completed, tr("Unsaved map edit"));
	refreshLevelMapWorkbench();
	statusBar()->showMessage(!currentlyIgnored
			? tr("Ignored health issue on this map. Undo restores it.")
			: tr("Restored health issue on this map."),
		4000);
	return true;
}

} // namespace slopstudio
