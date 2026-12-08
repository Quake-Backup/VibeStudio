// Map Health quick-fix, filtering, delegate presentation, viewport highlight
// sync, and ignore controls for the Levels Health tab.
// Shares geometry/structure validators and one-undo repairs with `map repair`
// (core/level_map_health.h).

#include "app/application_shell.h"
#include "app/level_object_list.h"
#include "app/level_scene_panel.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_theme.h"
#include "core/level_map_health.h"

#include <QButtonGroup>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <array>
#include <cmath>

namespace slopstudio {

namespace {

constexpr int kHealthIssueIdRole = Qt::UserRole + 10;
constexpr int kHealthIssueKindRole = Qt::UserRole + 11;
constexpr int kHealthIssueFixableRole = Qt::UserRole + 12;
constexpr int kHealthIssueIgnoredRole = Qt::UserRole + 13;
constexpr int kHealthIsHeaderRole = Qt::UserRole + 14;
constexpr int kHealthIssueSelectorsRole = Qt::UserRole + 15;
constexpr int kHealthIssueTitleRole = Qt::UserRole + 16;
constexpr int kHealthIssueDetailRole = Qt::UserRole + 17;
constexpr int kHealthIssueSeverityRole = Qt::UserRole + 18;

QString localizedHealthStateName(OperationState state)
{
	switch (state) {
	case OperationState::Idle:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Idle");
	case OperationState::Queued:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Queued");
	case OperationState::Loading:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Loading");
	case OperationState::Running:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Running");
	case OperationState::Warning:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Warning");
	case OperationState::Failed:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Failed");
	case OperationState::Cancelled:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Cancelled");
	case OperationState::Completed:
		return QCoreApplication::translate("SlopStudioLevelHealth", "Completed");
	}
	return QCoreApplication::translate("SlopStudioLevelHealth", "Idle");
}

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

QColor stateAccentColor(const StudioThemeTokens& theme, const QString& stateId)
{
	if (stateId == QLatin1String("failed")) {
		return theme.colors.danger;
	}
	if (stateId == QLatin1String("warning")) {
		return theme.colors.warning;
	}
	if (stateId == QLatin1String("completed")) {
		return theme.colors.success;
	}
	return theme.colors.textFaint;
}

bool parseSelectorRef(const LevelMapDocument& document, const QString& raw, LevelMapSelectionRef* ref)
{
	if (!ref) {
		return false;
	}
	QString selector = raw.trimmed();
	if (document.format == LevelMapFormat::DoomWad && selector.startsWith(QStringLiteral("entity:"))) {
		selector = QStringLiteral("thing:") + selector.mid(7);
	}
	const qsizetype colon = selector.indexOf(QLatin1Char(':'));
	if (colon <= 0) {
		return false;
	}
	bool ok = false;
	const int id = selector.mid(colon + 1).toInt(&ok);
	if (!ok || id < 0) {
		return false;
	}
	const QString kind = selector.left(colon).toLower();
	if (kind == QLatin1String("brush")) {
		*ref = {LevelMapSelectionKind::QuakeBrush, id};
	} else if (kind == QLatin1String("entity")) {
		*ref = {LevelMapSelectionKind::Entity, id};
	} else if (kind == QLatin1String("patch")) {
		*ref = {LevelMapSelectionKind::QuakePatch, id};
	} else if (kind == QLatin1String("vertex")) {
		*ref = {LevelMapSelectionKind::DoomVertex, id};
	} else if (kind == QLatin1String("linedef")) {
		*ref = {LevelMapSelectionKind::DoomLinedef, id};
	} else if (kind == QLatin1String("sector")) {
		*ref = {LevelMapSelectionKind::DoomSector, id};
	} else if (kind == QLatin1String("thing")) {
		*ref = {LevelMapSelectionKind::DoomThing, id};
	} else {
		return false;
	}
	return levelMapObjectExists(document, *ref);
}

void appendBoxSegments(const LevelMapVec3& mins, const LevelMapVec3& maxs, QVector<std::array<ModelVec3, 2>>* segments)
{
	LevelMapVec3 lo = mins;
	LevelMapVec3 hi = maxs;
	const bool flatX = std::abs(hi.x - lo.x) < 1.0;
	const bool flatY = std::abs(hi.y - lo.y) < 1.0;
	const bool flatZ = std::abs(hi.z - lo.z) < 1.0;
	if (flatX && flatY && flatZ) {
		lo.x -= 12.0; hi.x += 12.0;
		lo.y -= 12.0; hi.y += 12.0;
		lo.z -= 12.0; hi.z += 12.0;
	} else {
		const double pad = 1.5;
		lo.x -= pad; hi.x += pad;
		lo.y -= pad; hi.y += pad;
		lo.z -= pad; hi.z += pad;
	}
	const auto corner = [&](int mask) {
		return ModelVec3 {
			static_cast<float>((mask & 1) ? hi.x : lo.x),
			static_cast<float>((mask & 2) ? hi.y : lo.y),
			static_cast<float>((mask & 4) ? hi.z : lo.z),
		};
	};
	for (int i = 0; i < 8; ++i) {
		for (const int bit : {1, 2, 4}) {
			if ((i & bit) == 0) {
				segments->append({corner(i), corner(i | bit)});
			}
		}
	}
}

class LevelHealthItemDelegate final : public QStyledItemDelegate {
public:
	explicit LevelHealthItemDelegate(QObject* parent = nullptr)
		: QStyledItemDelegate(parent)
	{
	}

	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		QStyleOptionViewItem opt = option;
		initStyleOption(&opt, index);
		const int viewWidth = opt.widget ? std::max(140, opt.widget->width() - 20) : 240;
		const bool isHeader = index.data(kHealthIsHeaderRole).toBool();
		const QString title = index.data(kHealthIssueTitleRole).toString();
		const QString detail = index.data(kHealthIssueDetailRole).toString();

		if (isHeader) {
			const QString full = index.data(Qt::DisplayRole).toString();
			const qsizetype nl = full.indexOf(QLatin1Char('\n'));
			const QString heading = nl >= 0 ? full.left(nl) : full;
			const QString sub = nl >= 0 ? full.mid(nl + 1) : QString();
			QFont headFont = opt.font;
			headFont.setBold(true);
			const int innerW = std::max(60, viewWidth - 20);
			const QRect headRect = QFontMetrics(headFont).boundingRect(QRect(0, 0, innerW, 1 << 16), Qt::TextWordWrap, heading);
			int h = 6 + headRect.height() + 6;
			if (!sub.isEmpty()) {
				const QRect subRect = QFontMetrics(opt.font).boundingRect(QRect(0, 0, innerW, 1 << 16), Qt::TextWordWrap, sub);
				h += 2 + subRect.height();
			}
			return QSize(viewWidth, std::max(28, h));
		}

		if (!title.isEmpty()) {
			QFont titleFont = opt.font;
			titleFont.setBold(true);
			const bool fixable = index.data(kHealthIssueFixableRole).toBool();
			const bool ignored = index.data(kHealthIssueIgnoredRole).toBool();
			QFont pillFont = opt.font;
			pillFont.setPointSizeF(std::max(7.5, opt.font.pointSizeF() * 0.85));
			int pillW = 0;
			if (ignored || fixable) {
				const QString pill = ignored ? QCoreApplication::translate("SlopStudioLevelHealth", "Ignored")
											 : QCoreApplication::translate("SlopStudioLevelHealth", "Fixable");
				pillW = QFontMetrics(pillFont).horizontalAdvance(pill) + 14;
			}
			const int iconSpace = 22;
			const int titleW = std::max(50, viewWidth - 16 - iconSpace - pillW);
			const int detailW = std::max(60, viewWidth - 16 - iconSpace);
			const QRect titleRect = QFontMetrics(titleFont).boundingRect(QRect(0, 0, titleW, 1 << 16), Qt::TextWordWrap, title);
			const QRect detailRect = QFontMetrics(opt.font).boundingRect(QRect(0, 0, detailW, 1 << 16), Qt::TextWordWrap, detail);
			const int h = 5 + titleRect.height() + (detail.isEmpty() ? 0 : 2 + detailRect.height()) + 5;
			return QSize(viewWidth, std::max(30, h));
		}

		const QString text = index.data(Qt::DisplayRole).toString();
		const int iconSpace = opt.icon.isNull() ? 0 : 22;
		const int textW = std::max(60, viewWidth - 16 - iconSpace);
		const QRect textRect = QFontMetrics(opt.font).boundingRect(QRect(0, 0, textW, 1 << 16), Qt::TextWordWrap, text);
		return QSize(viewWidth, std::max(24, textRect.height() + 10));
	}

	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		QStyleOptionViewItem opt = option;
		initStyleOption(&opt, index);
		const StudioThemeTokens& theme = currentStudioTheme();
		const QString stateId = index.data(Qt::UserRole + 2).toString();
		const QColor accent = stateAccentColor(theme, stateId);
		const bool selected = opt.state.testFlag(QStyle::State_Selected);
		const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);
		const bool enabled = opt.state.testFlag(QStyle::State_Enabled);
		const bool isHeader = index.data(kHealthIsHeaderRole).toBool();
		const QString title = index.data(kHealthIssueTitleRole).toString();
		const QString detail = index.data(kHealthIssueDetailRole).toString();
		const Qt::LayoutDirection dir = opt.direction;

		painter->save();
		painter->setRenderHint(QPainter::Antialiasing, true);

		const QRect full = opt.rect.adjusted(1, 1, -1, -1);
		if (isHeader) {
			painter->setPen(QPen(theme.colors.borderSubtle, theme.metrics.borderWidth));
			painter->setBrush(theme.colors.panelRaised);
			painter->drawRoundedRect(full, theme.metrics.radiusSmall, theme.metrics.radiusSmall);

			const QRect bar = QStyle::visualRect(dir, full, QRect(full.left() + 1, full.top() + 3, 3, std::max(4, full.height() - 6)));
			painter->setPen(Qt::NoPen);
			painter->setBrush(accent);
			painter->drawRoundedRect(bar, 1.5, 1.5);

			const QString text = index.data(Qt::DisplayRole).toString();
			const qsizetype nl = text.indexOf(QLatin1Char('\n'));
			const QString heading = nl >= 0 ? text.left(nl) : text;
			const QString sub = nl >= 0 ? text.mid(nl + 1) : QString();
			const QRect content = QStyle::visualRect(dir, full, full.adjusted(10, 4, -8, -4));

			QFont headFont = opt.font;
			headFont.setBold(true);
			painter->setFont(headFont);
			painter->setPen(theme.colors.text);
			const int align = Qt::AlignLeading | Qt::AlignTop | Qt::TextWordWrap;
			const QRect headBounds = QFontMetrics(headFont).boundingRect(QRect(0, 0, content.width(), 1 << 16), Qt::TextWordWrap, heading);
			painter->drawText(QRect(content.left(), content.top(), content.width(), headBounds.height() + 2), align, heading);
			if (!sub.isEmpty()) {
				painter->setFont(opt.font);
				painter->setPen(theme.colors.textMuted);
				const int subTop = content.top() + headBounds.height() + 2;
				painter->drawText(QRect(content.left(), subTop, content.width(), std::max(1, content.bottom() - subTop + 1)), align, sub);
			}
			painter->restore();
			return;
		}

		// Background for issue and standard rows.
		if (selected) {
			painter->setPen(QPen(theme.colors.accent, theme.metrics.borderWidth));
			painter->setBrush(theme.colors.rowSelection);
			painter->drawRoundedRect(full, theme.metrics.radiusSmall, theme.metrics.radiusSmall);
		} else if (hovered && enabled) {
			painter->setPen(Qt::NoPen);
			painter->setBrush(theme.colors.panelRaised);
			painter->drawRoundedRect(full, theme.metrics.radiusSmall, theme.metrics.radiusSmall);
		}

		const QColor primaryText = selected ? theme.colors.selectionText : (enabled ? theme.colors.text : theme.colors.textFaint);
		const QColor mutedText = selected ? theme.colors.selectionText : (enabled ? theme.colors.textMuted : theme.colors.textFaint);
		const int align = Qt::AlignLeading | Qt::AlignTop | Qt::TextWordWrap;

		if (!title.isEmpty()) {
			const bool fixable = index.data(kHealthIssueFixableRole).toBool();
			const bool ignored = index.data(kHealthIssueIgnoredRole).toBool();
			const QRect iconRect = QStyle::visualRect(dir, full, QRect(full.left() + 6, full.top() + 5, 16, 16));
			if (!opt.icon.isNull()) {
				opt.icon.paint(painter, iconRect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
			}

			int pillReserve = 0;
			if (ignored || fixable) {
				const QString pill = ignored ? QCoreApplication::translate("SlopStudioLevelHealth", "Ignored")
											 : QCoreApplication::translate("SlopStudioLevelHealth", "Fixable");
				QFont pillFont = opt.font;
				pillFont.setPointSizeF(std::max(7.5, opt.font.pointSizeF() * 0.85));
				pillFont.setBold(true);
				const QFontMetrics pm(pillFont);
				const int pillW = pm.horizontalAdvance(pill) + 10;
				const int pillH = pm.height() + 2;
				pillReserve = pillW + 6;
				const QRect pillRect = QStyle::visualRect(dir, full, QRect(full.right() - pillW - 5, full.top() + 4, pillW, pillH));
				QColor pillBg = ignored ? theme.colors.panelRaised : theme.colors.accentSubtle;
				QColor pillFg = ignored ? theme.colors.textMuted : (theme.highContrast ? theme.colors.text : theme.colors.accent);
				if (selected) {
					pillBg = theme.colors.panel;
					pillFg = theme.colors.text;
				}
				painter->setPen(QPen(ignored ? theme.colors.border : theme.colors.accent, 1.0));
				painter->setBrush(pillBg);
				painter->drawRoundedRect(pillRect, 3.0, 3.0);
				painter->setFont(pillFont);
				painter->setPen(pillFg);
				painter->drawText(pillRect, Qt::AlignCenter | Qt::TextSingleLine, pill);
			}

			QFont titleFont = opt.font;
			titleFont.setBold(true);
			const QRect titleRect = QStyle::visualRect(dir, full,
				QRect(full.left() + 26, full.top() + 4, std::max(24, full.width() - 32 - pillReserve), full.height() - 8));
			const QRect titleBounds = QFontMetrics(titleFont).boundingRect(QRect(0, 0, titleRect.width(), 1 << 16), Qt::TextWordWrap, title);
			painter->setFont(titleFont);
			painter->setPen(ignored ? mutedText : primaryText);
			painter->drawText(QRect(titleRect.left(), titleRect.top(), titleRect.width(), titleBounds.height() + 2), align, title);

			if (!detail.isEmpty()) {
				const QRect detailRect = QStyle::visualRect(dir, full,
					QRect(full.left() + 26, full.top() + 6 + titleBounds.height(), std::max(24, full.width() - 32),
						std::max(1, full.height() - titleBounds.height() - 10)));
				painter->setFont(opt.font);
				painter->setPen(mutedText);
				painter->drawText(detailRect, align, detail);
			}
			painter->restore();
			return;
		}

		// Standard plain validation / entity / texture row.
		int textOffset = 8;
		if (!opt.icon.isNull()) {
			const QRect iconRect = QStyle::visualRect(dir, full, QRect(full.left() + 6, full.top() + 4, 16, 16));
			opt.icon.paint(painter, iconRect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
			textOffset = 26;
		} else if (!stateId.isEmpty() && stateId != QLatin1String("idle")) {
			const QRect bar = QStyle::visualRect(dir, full, QRect(full.left() + 2, full.top() + 4, 2, std::max(4, full.height() - 8)));
			painter->setPen(Qt::NoPen);
			painter->setBrush(accent);
			painter->drawRoundedRect(bar, 1.0, 1.0);
			textOffset = 10;
		}
		const QRect textRect = QStyle::visualRect(dir, full,
			QRect(full.left() + textOffset, full.top() + 4, std::max(24, full.width() - textOffset - 6), std::max(1, full.height() - 8)));
		painter->setFont(opt.font);
		painter->setPen(primaryText);
		painter->drawText(textRect, align, index.data(Qt::DisplayRole).toString());
		painter->restore();
	}
};

} // namespace

void ApplicationShell::installLevelHealthDelegate()
{
	if (m_levelMapValidation) {
		m_levelMapValidation->setItemDelegate(new LevelHealthItemDelegate(m_levelMapValidation));
	}
}

QWidget* ApplicationShell::buildLevelHealthActionBar()
{
	auto* container = new QWidget;
	container->setObjectName(QStringLiteral("levelHealthActionBar"));
	container->setAccessibleName(tr("Map health actions and filters"));
	auto* root = new QVBoxLayout(container);
	root->setContentsMargins(0, 0, 0, 4);
	root->setSpacing(4);

	auto* actionRow = new QWidget(container);
	auto* layout = new WrapFlowLayout(actionRow, 4, 4);
	layout->setContentsMargins(0, 0, 0, 0);

	const auto styleActionBtn = [](QToolButton* button) {
		button->setProperty("sidebarButton", true);
		button->setFocusPolicy(Qt::TabFocus);
		setBaseIconSize(button, QSize(16, 16));
	};

	m_levelHealthFixSelected = new QToolButton;
	m_levelHealthFixSelected->setObjectName(QStringLiteral("levelHealthFixSelected"));
	m_levelHealthFixSelected->setText(tr("Fix"));
	m_levelHealthFixSelected->setIcon(studioIcon(QStringLiteral("check")));
	m_levelHealthFixSelected->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_levelHealthFixSelected->setAccessibleName(tr("Fix selected health issue"));
	m_levelHealthFixSelected->setAccessibleDescription(tr("Apply the automatic fix for the highlighted map health issue as one undo step."));
	m_levelHealthFixSelected->setToolTip(tr("Fix the selected health issue as one undo step."));
	styleActionBtn(m_levelHealthFixSelected);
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
	styleActionBtn(m_levelHealthFixAll);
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
	styleActionBtn(m_levelHealthIgnore);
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
	styleActionBtn(m_levelHealthShowIgnoredButton);
	connect(m_levelHealthShowIgnoredButton, &QToolButton::toggled, this, [this](bool checked) {
		if (m_levelHealthShowIgnored == checked) {
			return;
		}
		m_levelHealthShowIgnored = checked;
		refreshLevelMapWorkbench();
	});
	layout->addWidget(m_levelHealthShowIgnoredButton);
	root->addWidget(actionRow);

	// Compact severity & fixability filter chips + search input.
	auto* chipRow = new QWidget(container);
	auto* chipLayout = new WrapFlowLayout(chipRow, 4, 3);
	chipLayout->setContentsMargins(0, 0, 0, 0);
	auto* filterGroup = new QButtonGroup(chipRow);
	filterGroup->setExclusive(true);
	const auto makeChip = [&](int mode, const QString& objName, const QString& label, const QString& tip) {
		auto* chip = new QToolButton(chipRow);
		chip->setObjectName(objName);
		chip->setProperty("filterChip", true);
		chip->setText(label);
		chip->setToolTip(tip);
		chip->setAccessibleName(tr("Filter health issues: %1").arg(label));
		chip->setAccessibleDescription(tip);
		chip->setCheckable(true);
		chip->setChecked(m_levelHealthFilterMode == mode);
		chip->setFocusPolicy(Qt::TabFocus);
		filterGroup->addButton(chip, mode);
		chipLayout->addWidget(chip);
		return chip;
	};
	m_levelHealthFilterAll = makeChip(0, QStringLiteral("levelHealthFilterAll"), tr("All"), tr("Show every map health, entity, texture and script issue."));
	m_levelHealthFilterErrors = makeChip(1, QStringLiteral("levelHealthFilterErrors"), tr("Errors"), tr("Show only error-level issues."));
	m_levelHealthFilterWarnings = makeChip(2, QStringLiteral("levelHealthFilterWarnings"), tr("Warnings"), tr("Show only warning-level issues."));
	m_levelHealthFilterFixable = makeChip(3, QStringLiteral("levelHealthFilterFixable"), tr("Fixable"), tr("Show only issues with an automatic quick fix."));
	connect(filterGroup, &QButtonGroup::idClicked, this, [this](int mode) {
		if (m_levelHealthFilterMode == mode) {
			return;
		}
		m_levelHealthFilterMode = mode;
		applyLevelHealthListFilter();
	});
	root->addWidget(chipRow);

	m_levelHealthSearch = new QLineEdit(container);
	m_levelHealthSearch->setObjectName(QStringLiteral("levelHealthSearch"));
	m_levelHealthSearch->setProperty("searchField", true);
	m_levelHealthSearch->setPlaceholderText(tr("Filter issues…"));
	m_levelHealthSearch->setClearButtonEnabled(true);
	m_levelHealthSearch->setMinimumWidth(0);
	m_levelHealthSearch->setAccessibleName(tr("Filter health issues"));
	m_levelHealthSearch->setAccessibleDescription(tr("Type part of an issue type, selector, texture or entity name."));
	m_levelHealthSearch->addAction(studioIcon(QStringLiteral("filter"), StudioIconTone::Muted), QLineEdit::LeadingPosition);
	clearOnEscape(m_levelHealthSearch);
	connect(m_levelHealthSearch, &QLineEdit::textChanged, this, [this]() { applyLevelHealthListFilter(); });
	root->addWidget(m_levelHealthSearch);

	updateLevelHealthActionBar();
	return container;
}

void ApplicationShell::appendLevelMapHealthIssues()
{
	m_levelHealthReport = {};
	if (!m_levelMapValidation || m_levelMapDocument.format == LevelMapFormat::Unknown) {
		updateLevelHealthActionBar();
		syncLevelHealthViewportHighlights();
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
					  .arg(localizedHealthStateName(headerState))
					  .arg(m_levelHealthReport.fixableCount)
					  .arg(m_levelHealthReport.ignoredCount)
				: tr("HEALTH [%1]\n%n geometric or structural issue(s) (%2 fixable).", nullptr,
					  static_cast<int>(m_levelHealthReport.issues.size()))
					  .arg(localizedHealthStateName(headerState))
					  .arg(m_levelHealthReport.fixableCount);
		} else {
			summary = tr("HEALTH [%1]\nNo active issues (%n ignored).", nullptr, m_levelHealthReport.ignoredCount)
				.arg(localizedHealthStateName(headerState));
		}
		auto* header = new QListWidgetItem(summary);
		header->setData(Qt::UserRole + 2, operationStateId(headerState));
		header->setData(kHealthIsHeaderRole, true);
		header->setFlags(Qt::ItemIsEnabled);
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
			const QString title = levelHealthKindDisplayName(issue.kind);
			const QString suffix = issue.ignored ? tr(" [ignored]") : QString();
			const QString plainText = tr("%1: %2%3").arg(title, issue.message, suffix);
			auto* item = new QListWidgetItem(healthIssueIcon(issue), plainText);
			if (!issue.selectors.isEmpty()) {
				item->setData(Qt::UserRole, issue.selectors.first());
				item->setData(kHealthIssueSelectorsRole, issue.selectors);
			}
			item->setData(Qt::UserRole + 2, operationStateId(healthIssueState(issue)));
			item->setData(kHealthIssueIdRole, issue.id);
			item->setData(kHealthIssueKindRole, issue.kindId);
			item->setData(kHealthIssueFixableRole, issue.fixable);
			item->setData(kHealthIssueIgnoredRole, issue.ignored);
			item->setData(kHealthIssueTitleRole, title);
			item->setData(kHealthIssueDetailRole, issue.message);
			item->setData(kHealthIssueSeverityRole, static_cast<int>(issue.severity));
			const QString spokenState = issue.ignored ? tr("Ignored")
				: (issue.severity == LevelMapIssueSeverity::Error ? tr("Error")
					: (issue.severity == LevelMapIssueSeverity::Warning ? tr("Warning") : tr("Info")));
			const QString spokenFix = issue.fixable && !issue.ignored ? tr(", fixable") : QString();
			item->setData(Qt::AccessibleTextRole, tr("%1%2: %3 — %4").arg(spokenState, spokenFix, title, issue.message));
			if (issue.fixable && !issue.fixLabel.isEmpty()) {
				item->setToolTip(tr("%1\n%2\nQuick fix: %3").arg(title, issue.message, issue.fixLabel));
			} else {
				item->setToolTip(tr("%1\n%2").arg(title, issue.message));
			}
			m_levelMapValidation->addItem(item);
		}
	}

	updateLevelHealthActionBar();
}

void ApplicationShell::applyLevelHealthListFilter()
{
	if (!m_levelMapValidation) {
		return;
	}
	const QString needle = m_levelHealthSearch ? m_levelHealthSearch->text().trimmed() : QString();
	const bool filtering = m_levelHealthFilterMode != 0 || !needle.isEmpty();

	QListWidgetItem* currentHeader = nullptr;
	bool headerHasVisibleChildren = false;
	bool headerHadAnyChildren = false;
	const auto finalizeHeader = [&]() {
		if (!currentHeader) {
			return;
		}
		if (!filtering) {
			currentHeader->setHidden(false);
		} else if (headerHadAnyChildren) {
			currentHeader->setHidden(!headerHasVisibleChildren);
		} else {
			// Standalone status banner with no children (e.g. "All textures resolve").
			const bool matchesText = needle.isEmpty() || currentHeader->text().contains(needle, Qt::CaseInsensitive);
			const QString stateId = currentHeader->data(Qt::UserRole + 2).toString();
			const bool matchesMode = m_levelHealthFilterMode == 0
				|| (m_levelHealthFilterMode == 1 && stateId == QLatin1String("failed"))
				|| (m_levelHealthFilterMode == 2 && stateId == QLatin1String("warning"));
			currentHeader->setHidden(!(matchesText && matchesMode));
		}
		currentHeader = nullptr;
		headerHasVisibleChildren = false;
		headerHadAnyChildren = false;
	};

	for (int row = 0; row < m_levelMapValidation->count(); ++row) {
		QListWidgetItem* item = m_levelMapValidation->item(row);
		if (!item) {
			continue;
		}
		if (item->data(kHealthIsHeaderRole).toBool()) {
			finalizeHeader();
			currentHeader = item;
			continue;
		}
		if (currentHeader) {
			headerHadAnyChildren = true;
		}
		const QString stateId = item->data(Qt::UserRole + 2).toString();
		const bool fixable = item->data(kHealthIssueFixableRole).toBool() && !item->data(kHealthIssueIgnoredRole).toBool();
		bool modeMatches = true;
		switch (m_levelHealthFilterMode) {
		case 1:
			modeMatches = stateId == QLatin1String("failed");
			break;
		case 2:
			modeMatches = stateId == QLatin1String("warning");
			break;
		case 3:
			modeMatches = fixable;
			break;
		default:
			break;
		}
		bool textMatches = true;
		if (!needle.isEmpty()) {
			const QString text = item->text();
			const QString kindId = item->data(kHealthIssueKindRole).toString();
			const QString selector = item->data(Qt::UserRole).toString();
			textMatches = text.contains(needle, Qt::CaseInsensitive)
				|| kindId.contains(needle, Qt::CaseInsensitive)
				|| selector.contains(needle, Qt::CaseInsensitive);
		}
		const bool visible = modeMatches && textMatches;
		item->setHidden(!visible);
		if (visible && currentHeader) {
			headerHasVisibleChildren = true;
		}
	}
	finalizeHeader();
}

void ApplicationShell::syncLevelHealthViewportHighlights()
{
	QVector<MapViewport::HealthHighlight> planHighlights;
	QVector<ModelViewport::GuideLines> cameraGuides;

	const QListWidgetItem* current = m_levelMapValidation ? m_levelMapValidation->currentItem() : nullptr;
	if (current && !current->isHidden() && m_levelMapDocument.format != LevelMapFormat::Unknown) {
		QStringList selectors = current->data(kHealthIssueSelectorsRole).toStringList();
		if (selectors.isEmpty()) {
			const QString single = current->data(Qt::UserRole).toString();
			if (!single.isEmpty()) {
				selectors << single;
			}
		}
		LevelMapIssueSeverity severity = LevelMapIssueSeverity::Warning;
		if (current->data(kHealthIssueSeverityRole).isValid()) {
			severity = static_cast<LevelMapIssueSeverity>(current->data(kHealthIssueSeverityRole).toInt());
		} else {
			const QString stateId = current->data(Qt::UserRole + 2).toString();
			if (stateId == QLatin1String("failed")) {
				severity = LevelMapIssueSeverity::Error;
			} else if (stateId == QLatin1String("idle") || stateId == QLatin1String("completed")) {
				severity = LevelMapIssueSeverity::Info;
			}
		}

		const StudioThemeTokens& theme = currentStudioTheme();
		const QColor color3D = severity == LevelMapIssueSeverity::Error
			? theme.colors.danger
			: (severity == LevelMapIssueSeverity::Info ? theme.colors.info : theme.colors.warning);
		ModelViewport::GuideLines guide;
		guide.color = color3D;
		guide.dashed = severity != LevelMapIssueSeverity::Error;

		const QString label = current->data(kHealthIssueTitleRole).toString();
		for (const QString& selector : std::as_const(selectors)) {
			LevelMapSelectionRef ref;
			if (!parseSelectorRef(m_levelMapDocument, selector, &ref)) {
				continue;
			}
			LevelMapVec3 mins;
			LevelMapVec3 maxs;
			if (!levelMapObjectsBounds(m_levelMapDocument, {ref}, &mins, &maxs)) {
				continue;
			}
			planHighlights.append({mins, maxs, severity, label});
			appendBoxSegments(mins, maxs, &guide.segments);
		}
		if (!guide.segments.isEmpty()) {
			cameraGuides.append(std::move(guide));
		}
	}

	for (MapViewport* view : std::as_const(m_levelPlanViews)) {
		if (view) {
			view->setHealthHighlights(planHighlights);
		}
	}
	if (m_levelMap3D) {
		m_levelMap3D->setHealthHighlightGuides(cameraGuides);
	}
}

void ApplicationShell::activateLevelHealthItem(QListWidgetItem* item)
{
	if (!item || !item->flags().testFlag(Qt::ItemIsEnabled)) {
		return;
	}
	const QString selector = item->data(Qt::UserRole).toString();
	if (selector == QStringLiteral("leak")) {
		revealLeakTrail(m_leakTrailPath);
		return;
	}
	if (selector.startsWith(QStringLiteral("script:"))) {
		const QString archivePath = item->data(Qt::UserRole + 21).toString();
		const QString virtualPath = item->data(Qt::UserRole + 22).toString();
		if (!archivePath.isEmpty()) {
			QString rest = selector.mid(7);
			int line = 1;
			int column = 1;
			const QStringList parts = rest.split(QLatin1Char(':'));
			if (parts.size() >= 3) {
				bool lineOk = false;
				bool colOk = false;
				const int pl = parts.at(parts.size() - 2).toInt(&lineOk);
				const int pc = parts.last().toInt(&colOk);
				if (lineOk && colOk) {
					line = std::max(1, pl);
					column = std::max(1, pc);
					rest = parts.mid(0, parts.size() - 2).join(QLatin1Char(':'));
				}
			}
			openLevelMapScriptLocation(rest, archivePath, virtualPath, line, column);
			return;
		}
	}
	if (openLevelMapScriptSelector(selector)) {
		return;
	}
	if (selector.startsWith(QStringLiteral("group:"))) {
		setMode(StudioMode::Levels);
		showLevelSidebarPage(QStringLiteral("outliner"), QStringLiteral("outliner.scene"), false);
		if (m_levelScenePanel) {
			m_levelScenePanel->showNode(selector.mid(6));
		}
		return;
	}

	const QStringList selectors = item->data(kHealthIssueSelectorsRole).toStringList();
	if (selectors.size() > 1) {
		QVector<LevelMapSelectionRef> refs;
		for (const QString& sel : selectors) {
			LevelMapSelectionRef ref;
			if (parseSelectorRef(m_levelMapDocument, sel, &ref)) {
				refs.append(ref);
			}
		}
		if (!refs.isEmpty()) {
			QString error;
			if (setLevelMapUserSelection(refs, &error)) {
				setMode(StudioMode::Levels);
				refreshLevelMapWorkbench();
				frameLevelMapSelection();
				if (m_levelMapViewport) {
					m_levelMapViewport->setFocus(Qt::OtherFocusReason);
				}
				return;
			}
		}
	}

	if (selector.isEmpty() || !selectLevelMapObjectBySelector(selector)) {
		return;
	}
	frameLevelMapSelection();
	if (m_levelMapViewport) {
		m_levelMapViewport->setFocus(Qt::OtherFocusReason);
	}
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
			if (issueId.startsWith(QStringLiteral("script-fix:"))) {
				m_levelHealthFixSelected->setToolTip(tr("Create function stub %1 in the map script.").arg(issueId.mid(11)));
			} else {
				for (const LevelHealthIssue& issue : std::as_const(m_levelHealthReport.issues)) {
					if (issue.id == issueId && !issue.fixLabel.isEmpty()) {
						m_levelHealthFixSelected->setToolTip(issue.fixLabel);
						break;
					}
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
		const bool ignorable = hasIssueRow && quakeFamily && !issueId.startsWith(QStringLiteral("script-fix:"));
		m_levelHealthIgnore->setEnabled(ignorable);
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
	if (issueId.startsWith(QStringLiteral("script-fix:"))) {
		createLevelMapScriptFunctionNamed(issueId.mid(11));
		return true;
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
	if (issueId.startsWith(QStringLiteral("script-fix:"))) {
		createLevelMapScriptFunctionNamed(issueId.mid(11));
		return true;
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
