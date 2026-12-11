#include "app/workspace_widgets.h"

#include "app/studio_charts.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_theme.h"

#include <QAccessible>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QListView>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

constexpr int kBannerEdgeWidth = 3;
constexpr int kBannerLeadingMargin = kBannerEdgeWidth + 12;
constexpr int kBannerTrailingMargin = 12;
constexpr int kBannerVerticalMargin = 8;

QColor resolvedStateColor(const StudioThemeTokens& theme, const QString& stateId)
{
	if (stateId == QLatin1String("accent")) {
		return theme.colors.accent;
	}
	const QColor state = studioThemeStateColor(theme, stateId);
	return state.isValid() ? state : theme.colors.textMuted;
}

QString iconNameForState(const QString& stateId)
{
	if (stateId == QLatin1String("failed")) {
		return QStringLiteral("error");
	}
	if (stateId == QLatin1String("warning") || stateId == QLatin1String("cancelled")) {
		return QStringLiteral("warning");
	}
	if (stateId == QLatin1String("completed")) {
		return QStringLiteral("check");
	}
	if (stateId == QLatin1String("running") || stateId == QLatin1String("loading") || stateId == QLatin1String("queued")) {
		return QStringLiteral("activity");
	}
	return QStringLiteral("info");
}

QColor blendColors(const QColor& from, const QColor& to, double amount)
{
	const double t = std::clamp(amount, 0.0, 1.0);
	return QColor::fromRgbF(static_cast<float>(from.redF() + (to.redF() - from.redF()) * t),
		static_cast<float>(from.greenF() + (to.greenF() - from.greenF()) * t),
		static_cast<float>(from.blueF() + (to.blueF() - from.blueF()) * t), 1.0f);
}

QFont badgeFontFor(const QFont& base)
{
	QFont font = base;
	font.setPointSizeF(std::max(7.5, base.pointSizeF() * 0.84));
	font.setWeight(QFont::DemiBold);
	return font;
}

int badgeWidthFor(const QFont& badgeFont, const QString& text)
{
	if (text.isEmpty()) {
		return 0;
	}
	return QFontMetrics(badgeFont).horizontalAdvance(text) + 12;
}

void paintPillBadge(QPainter* painter, const QRect& rect, const QString& text, const QString& stateId,
	const StudioThemeTokens& theme, const QFont& font, bool selected)
{
	if (text.isEmpty() || rect.width() <= 0 || rect.height() <= 0) {
		return;
	}
	const bool isMuted = stateId.isEmpty() || stateId == QLatin1String("idle") || stateId == QLatin1String("muted");
	const QColor accent = isMuted ? theme.colors.border : resolvedStateColor(theme, stateId);

	QColor bg;
	QColor border;
	QColor fg;
	if (selected) {
		bg = theme.colors.panel;
		border = theme.highContrast ? theme.colors.selectionText : accent;
		fg = theme.colors.text;
	} else if (theme.highContrast) {
		bg = theme.colors.panel;
		border = isMuted ? theme.colors.borderStrong : accent;
		fg = theme.colors.text;
	} else if (isMuted) {
		bg = theme.colors.panelRaised;
		border = theme.colors.borderSubtle;
		fg = theme.colors.textMuted;
	} else {
		bg = blendColors(theme.colors.panel, accent, theme.light ? 0.12 : 0.16);
		border = blendColors(theme.colors.borderSubtle, accent, 0.55);
		fg = accent;
	}

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);
	painter->setPen(QPen(border, theme.highContrast ? 1.5 : 1.0));
	painter->setBrush(bg);
	painter->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
	painter->setFont(font);
	painter->setPen(fg);
	painter->drawText(rect, Qt::AlignCenter | Qt::TextSingleLine, text);
	painter->restore();
}

} // namespace

// ---------------------------------------------------------------------------
// WorkspaceReadinessRing
// ---------------------------------------------------------------------------

WorkspaceReadinessRing::WorkspaceReadinessRing(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("workspaceReadinessRing"));
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void WorkspaceReadinessRing::setCounts(int ready, int total, OperationState state)
{
	m_ready = std::max(0, ready);
	m_total = std::max(1, total);
	m_state = state;
	m_empty = false;
	updateGeometry();
	update();
}

void WorkspaceReadinessRing::setEmptyMode(bool empty)
{
	if (m_empty == empty) {
		return;
	}
	m_empty = empty;
	updateGeometry();
	update();
}

void WorkspaceReadinessRing::setReducedMotion(bool reduced)
{
	m_reducedMotion = reduced;
}

int WorkspaceReadinessRing::sideLength() const
{
	return scaledIconSize(QSize(32, 32)).width();
}

QSize WorkspaceReadinessRing::sizeHint() const
{
	const int s = sideLength();
	return {s, s};
}

QSize WorkspaceReadinessRing::minimumSizeHint() const
{
	return sizeHint();
}

void WorkspaceReadinessRing::changeEvent(QEvent* event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange) {
		updateGeometry();
		update();
	}
}

void WorkspaceReadinessRing::paintEvent(QPaintEvent*)
{
	const StudioThemeTokens& theme = currentStudioTheme();
	const StudioThemeColors& c = theme.colors;

	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const int side = std::min(width(), height());
	const QRectF box((width() - side) / 2.0, (height() - side) / 2.0, side, side);

	if (m_empty) {
		painter.setPen(theme.highContrast ? QPen(c.accent, 1.5) : Qt::NoPen);
		painter.setBrush(theme.highContrast ? c.panel : c.accentSubtle);
		painter.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), theme.metrics.radiusSmall, theme.metrics.radiusSmall);
		const int glyph = std::max(14, side * 3 / 5);
		const QPixmap icon = studioIconPixmap(QStringLiteral("folder-open"), glyph, devicePixelRatioF(), c.accent);
		painter.drawPixmap(static_cast<int>(box.center().x()) - glyph / 2,
			static_cast<int>(box.center().y()) - glyph / 2, icon);
		return;
	}

	const qreal stroke = std::max<qreal>(theme.highContrast ? 3.5 : 3.0, side * 0.11);
	const QRectF arcRect = box.adjusted(stroke / 2.0 + 1.0, stroke / 2.0 + 1.0, -(stroke / 2.0 + 1.0), -(stroke / 2.0 + 1.0));
	const QColor accent = resolvedStateColor(theme, operationStateId(m_state));

	// Background track ring
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(theme.highContrast ? c.borderStrong : c.borderSubtle, stroke, Qt::SolidLine, Qt::RoundCap));
	painter.drawEllipse(arcRect);

	// Progress arc starting at 12 o'clock and sweeping clockwise (mirrored in RTL)
	const double ratio = std::clamp(static_cast<double>(m_ready) / static_cast<double>(std::max(1, m_total)), 0.0, 1.0);
	const int spanAngle = static_cast<int>(std::lround(ratio * 360.0 * 16.0));
	if (spanAngle > 0) {
		const bool mirrored = layoutDirection() == Qt::RightToLeft;
		painter.setPen(QPen(accent, stroke, Qt::SolidLine, Qt::RoundCap));
		painter.drawArc(arcRect, 90 * 16, mirrored ? spanAngle : -spanAngle);
	}

	// Centre semantic glyph (non-colour cue paired with the arc)
	QFont glyphFont = font();
	glyphFont.setBold(true);
	glyphFont.setPointSizeF(std::max(8.5, font().pointSizeF() * 0.95));
	painter.setFont(glyphFont);
	painter.setPen(theme.highContrast ? c.text : accent);
	painter.drawText(box, Qt::AlignCenter, studioStateGlyph(m_state));
}

// ---------------------------------------------------------------------------
// WorkspaceHealthBanner
// ---------------------------------------------------------------------------

WorkspaceHealthBanner::WorkspaceHealthBanner(QWidget* parent)
	: QFrame(parent)
{
	setObjectName(QStringLiteral("workspaceHealthBanner"));
	setAttribute(Qt::WA_StyledBackground, true);
	setAccessibleName(tr("Workspace project readiness"));

	auto* outer = new QVBoxLayout(this);
	outer->setSpacing(6);
	refreshMargins();

	m_topRow = new QHBoxLayout;
	m_topRow->setContentsMargins(0, 0, 0, 0);
	m_topRow->setSpacing(12);

	m_ring = new WorkspaceReadinessRing(this);
	m_topRow->addWidget(m_ring, 0, Qt::AlignVCenter);

	auto* textCol = new QVBoxLayout;
	textCol->setContentsMargins(0, 0, 0, 0);
	textCol->setSpacing(2);

	auto* titleRow = new QHBoxLayout;
	titleRow->setContentsMargins(0, 0, 0, 0);
	titleRow->setSpacing(8);

	m_title = new ElidedLabel;
	m_title->setObjectName(QStringLiteral("workspaceHealthTitle"));
	m_title->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
	titleRow->addWidget(m_title, 0, Qt::AlignVCenter);

	m_stateBadge = new QLabel;
	m_stateBadge->setObjectName(QStringLiteral("statusChip"));
	m_stateBadge->setProperty("operationState", QStringLiteral("idle"));
	m_stateBadge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	titleRow->addWidget(m_stateBadge, 0, Qt::AlignVCenter);
	titleRow->addStretch(1);
	textCol->addLayout(titleRow);

	m_detail = new ElidedLabel;
	m_detail->setObjectName(QStringLiteral("cardMeta"));
	m_detail->setElideMode(Qt::ElideRight);
	textCol->addWidget(m_detail);
	m_topRow->addLayout(textCol, 1);

	m_quickAction = createButton(QString(), QString());
	m_quickAction->setObjectName(QStringLiteral("workspaceHealthQuickAction"));
	m_quickAction->hide();
	connect(m_quickAction, &QPushButton::clicked, this, &WorkspaceHealthBanner::quickActionTriggered);
	m_topRow->addWidget(m_quickAction, 0, Qt::AlignVCenter);

	m_emptyActions = new QWidget(this);
	auto* emptyFlow = new WrapFlowLayout(m_emptyActions, 6, 4);
	emptyFlow->setContentsMargins(0, 0, 0, 0);
	m_newWorkspaceBtn = createButton(tr("New Workspace…"), QStringLiteral("plus"), QStringLiteral("primary"));
	m_newWorkspaceBtn->setObjectName(QStringLiteral("workspaceQuickNewWorkspace"));
	m_newWorkspaceBtn->setAccessibleName(tr("Create new managed workspace"));
	m_newWorkspaceBtn->setToolTip(tr("Create an isolated, auto-saved workspace linked to a game installation, with save points and credit tracking."));
	connect(m_newWorkspaceBtn, &QPushButton::clicked, this, &WorkspaceHealthBanner::newWorkspaceRequested);
	emptyFlow->addWidget(m_newWorkspaceBtn);

	m_openWorkspaceBtn = createButton(tr("Open Workspace…"), QStringLiteral("folder-open"), QStringLiteral("ghost"));
	m_openWorkspaceBtn->setObjectName(QStringLiteral("workspaceQuickOpenWorkspace"));
	m_openWorkspaceBtn->setAccessibleName(tr("Open saved workspace file"));
	m_openWorkspaceBtn->setToolTip(tr("Restore a portable .slopworkspace file with its project, package, map, and code tabs."));
	connect(m_openWorkspaceBtn, &QPushButton::clicked, this, &WorkspaceHealthBanner::openWorkspaceRequested);
	emptyFlow->addWidget(m_openWorkspaceBtn);

	m_openPackageBtn = createButton(tr("Open Package…"), QStringLiteral("package"), QStringLiteral("ghost"));
	m_openPackageBtn->setObjectName(QStringLiteral("workspaceQuickOpenPackage"));
	m_openPackageBtn->setAccessibleName(tr("Open archive or folder package"));
	m_openPackageBtn->setToolTip(tr("Open a PAK, WAD, ZIP, PK3, PK4, or folder in Packages."));
	connect(m_openPackageBtn, &QPushButton::clicked, this, &WorkspaceHealthBanner::openPackageRequested);
	emptyFlow->addWidget(m_openPackageBtn);

	m_openMapBtn = createButton(tr("Open Map…"), QStringLiteral("map"), QStringLiteral("ghost"));
	m_openMapBtn->setObjectName(QStringLiteral("workspaceQuickOpenMap"));
	m_openMapBtn->setAccessibleName(tr("Open level map"));
	m_openMapBtn->setToolTip(tr("Open a Doom WAD or Quake-family .map in Levels."));
	connect(m_openMapBtn, &QPushButton::clicked, this, &WorkspaceHealthBanner::openMapRequested);
	emptyFlow->addWidget(m_openMapBtn);
	m_topRow->addWidget(m_emptyActions, 0, Qt::AlignVCenter);
	outer->addLayout(m_topRow);

	setEmptyProjectState();
}

void WorkspaceHealthBanner::setEmptyProjectState()
{
	m_empty = true;
	m_state = OperationState::Idle;
	m_ring->setEmptyMode(true);
	m_title->setText(tr("Create or open a workspace to begin"));
	m_detail->setText(tr("Isolated workspaces auto-save maps, assets, open tabs, settings, save points, and third-party credits for effortless packaging."));
	m_stateBadge->hide();
	m_quickAction->hide();
	m_emptyActions->show();
	updateActionPlacement();
	setAccessibleDescription(tr("No workspace open. %1").arg(m_detail->fullText()));
	update();
}

void WorkspaceHealthBanner::setProjectHealthState(OperationState state, const QString& stateText, const QString& title, const QString& detail,
	int readyCount, int totalCount, const QString& quickActionLabel, const QString& quickActionIcon, const QString& quickActionToolTip)
{
	m_empty = false;
	m_state = state;
	m_ring->setCounts(readyCount, totalCount, state);
	m_title->setText(title);
	m_detail->setText(detail);

	const QString stateId = operationStateId(state);
	const QString glyph = studioStateGlyph(state);
	m_stateBadge->setText(glyph.isEmpty() ? stateText : QStringLiteral("%1 %2").arg(glyph, stateText));
	m_stateBadge->setProperty("operationState", stateId);
	m_stateBadge->show();
	refreshStateChipStyle();

	const bool hasQuickAction = !quickActionLabel.trimmed().isEmpty();
	m_quickAction->setVisible(hasQuickAction);
	if (hasQuickAction) {
		m_quickAction->setText(quickActionLabel);
		m_quickAction->setIcon(quickActionIcon.isEmpty() ? QIcon() : studioIcon(quickActionIcon));
		m_quickAction->setToolTip(quickActionToolTip);
		m_quickAction->setAccessibleName(quickActionLabel);
	}
	m_emptyActions->hide();
	setAccessibleDescription(tr("%1, %2. %3").arg(title, stateText, detail));
	update();
}

void WorkspaceHealthBanner::setReducedMotion(bool reduced)
{
	if (m_ring) {
		m_ring->setReducedMotion(reduced);
	}
}

void WorkspaceHealthBanner::refreshMargins()
{
	if (QLayout* box = layout()) {
		const bool mirrored = layoutDirection() == Qt::RightToLeft;
		box->setContentsMargins(mirrored ? kBannerTrailingMargin : kBannerLeadingMargin, kBannerVerticalMargin,
			mirrored ? kBannerLeadingMargin : kBannerTrailingMargin, kBannerVerticalMargin);
	}
}

void WorkspaceHealthBanner::refreshStateChipStyle()
{
	if (QStyle* current = m_stateBadge->style()) {
		current->unpolish(m_stateBadge);
		current->polish(m_stateBadge);
	}
}

void WorkspaceHealthBanner::changeEvent(QEvent* event)
{
	QFrame::changeEvent(event);
	if (event->type() == QEvent::LayoutDirectionChange) {
		refreshMargins();
		update();
	}
	if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) {
		refreshStateChipStyle();
		updateActionPlacement();
		update();
	}
}

void WorkspaceHealthBanner::resizeEvent(QResizeEvent* event)
{
	QFrame::resizeEvent(event);
	updateActionPlacement();
}

void WorkspaceHealthBanner::updateActionPlacement()
{
	auto* outer = qobject_cast<QVBoxLayout*>(layout());
	if (!outer || !m_topRow || !m_emptyActions) {
		return;
	}
	int buttonsWidth = 0;
	for (QPushButton* button : {m_newWorkspaceBtn, m_openWorkspaceBtn, m_openPackageBtn, m_openMapBtn}) {
		if (button) {
			buttonsWidth += button->sizeHint().width() + 6;
		}
	}
	const int available = width() > 0 ? width() : 1000;
	const bool shouldStack = available < buttonsWidth + 420;
	if (shouldStack == m_emptyActionsStacked) {
		if (!shouldStack) {
			m_emptyActions->setFixedWidth(std::max(1, buttonsWidth));
		}
		return;
	}
	m_emptyActionsStacked = shouldStack;
	if (shouldStack) {
		m_topRow->removeWidget(m_emptyActions);
		m_emptyActions->setMinimumWidth(0);
		m_emptyActions->setMaximumWidth(QWIDGETSIZE_MAX);
		outer->addWidget(m_emptyActions);
	} else {
		outer->removeWidget(m_emptyActions);
		m_emptyActions->setFixedWidth(std::max(1, buttonsWidth));
		m_topRow->addWidget(m_emptyActions, 0, Qt::AlignVCenter);
	}
}

void WorkspaceHealthBanner::paintEvent(QPaintEvent* event)
{
	QFrame::paintEvent(event);
	const StudioThemeTokens& theme = currentStudioTheme();
	const QColor edge = m_empty ? theme.colors.accent : resolvedStateColor(theme, operationStateId(m_state));
	QPainter painter(this);
	const bool mirrored = layoutDirection() == Qt::RightToLeft;
	const int inset = std::max(1, theme.metrics.borderWidth);
	painter.fillRect(QRect(mirrored ? width() - kBannerEdgeWidth - inset : inset, inset + 2,
		kBannerEdgeWidth, std::max(4, height() - 2 * (inset + 2))), edge);
}

// ---------------------------------------------------------------------------
// WorkspaceProblemDelegate
// ---------------------------------------------------------------------------

WorkspaceProblemDelegate::WorkspaceProblemDelegate(QObject* parent)
	: QStyledItemDelegate(parent)
{
}

QSize WorkspaceProblemDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	QStyleOptionViewItem opt = option;
	initStyleOption(&opt, index);
	const int viewWidth = opt.widget ? std::max(180, opt.widget->width() - 20) : 320;
	const QString title = index.data(WorkspaceItemRole::Title).toString();
	const QString detail = index.data(WorkspaceItemRole::Detail).toString();
	if (title.isEmpty()) {
		const QString text = index.data(Qt::DisplayRole).toString();
		const int textW = std::max(80, viewWidth - 16);
		const QRect bounds = QFontMetrics(opt.font).boundingRect(QRect(0, 0, textW, 1 << 16), Qt::TextWordWrap, text);
		return {std::min(viewWidth, 96), std::max(28, bounds.height() + 12)};
	}

	QFont titleFont = opt.font;
	titleFont.setWeight(QFont::DemiBold);
	const QString actionLabel = index.data(WorkspaceItemRole::ActionLabel).toString();
	const QFont pillFont = badgeFontFor(opt.font);
	const int pillReserve = actionLabel.isEmpty() ? 0 : (badgeWidthFor(pillFont, actionLabel) + 8);
	const int iconSide = scaledIconSize(QSize(16, 16)).width();
	const int iconSpace = iconSide + 10;
	const int titleW = std::max(60, viewWidth - 16 - iconSpace - pillReserve);
	const int detailW = std::max(80, viewWidth - 16 - iconSpace);
	const QRect titleRect = QFontMetrics(titleFont).boundingRect(QRect(0, 0, titleW, 1 << 16), Qt::TextWordWrap, title);
	const QRect detailRect = detail.isEmpty()
		? QRect()
		: QFontMetrics(opt.font).boundingRect(QRect(0, 0, detailW, 1 << 16), Qt::TextWordWrap, detail);
	const int height = 7 + titleRect.height() + (detail.isEmpty() ? 0 : 2 + detailRect.height()) + 7;
	return {std::min(viewWidth, 96), std::max(36, height)};
}

void WorkspaceProblemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	QStyleOptionViewItem opt = option;
	initStyleOption(&opt, index);
	const StudioThemeTokens& theme = currentStudioTheme();
	const StudioThemeColors& c = theme.colors;
	const bool selected = opt.state.testFlag(QStyle::State_Selected);
	const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);
	const bool enabled = opt.state.testFlag(QStyle::State_Enabled);
	const Qt::LayoutDirection dir = opt.direction;
	const Qt::Alignment leadingAlign = dir == Qt::RightToLeft ? Qt::AlignRight : Qt::AlignLeft;

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);

	const QRect full = opt.rect.adjusted(1, 2, -1, -2);
	if (selected) {
		painter->setPen(QPen(theme.highContrast ? c.selectionText : c.accent, theme.metrics.borderWidth));
		painter->setBrush(c.rowSelection);
		painter->drawRoundedRect(full, theme.metrics.radiusSmall, theme.metrics.radiusSmall);
	} else if (hovered && enabled) {
		painter->setPen(QPen(c.borderSubtle, 1.0));
		painter->setBrush(c.panelRaised);
		painter->drawRoundedRect(full, theme.metrics.radiusSmall, theme.metrics.radiusSmall);
	}

	const QColor primaryText = selected ? c.selectionText : (enabled ? c.text : c.textFaint);
	const QColor mutedText = selected ? c.selectionText : (enabled ? c.textMuted : c.textFaint);

	const QString title = index.data(WorkspaceItemRole::Title).toString();
	if (title.isEmpty()) {
		const QRect textRect = full.adjusted(8, 4, -8, -4);
		painter->setFont(opt.font);
		painter->setPen(mutedText);
		painter->drawText(textRect, leadingAlign | Qt::AlignVCenter | Qt::TextWordWrap, index.data(Qt::DisplayRole).toString());
		painter->restore();
		return;
	}

	const QString detail = index.data(WorkspaceItemRole::Detail).toString();
	const QString stateId = index.data(Qt::UserRole + 2).toString();
	const QString actionLabel = index.data(WorkspaceItemRole::ActionLabel).toString();
	const QColor stateColor = selected ? c.selectionText : resolvedStateColor(theme, stateId);
	const int iconSide = scaledIconSize(QSize(16, 16)).width();
	const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;

	const QRect iconRect = QStyle::visualRect(dir, full, QRect(full.left() + 8, full.top() + 6, iconSide, iconSide));
	const QPixmap glyph = studioIconPixmap(iconNameForState(stateId), iconSide, dpr, enabled ? stateColor : c.textFaint);
	painter->drawPixmap(iconRect.topLeft(), glyph);

	int pillReserve = 0;
	if (!actionLabel.isEmpty()) {
		const QFont pillFont = badgeFontFor(opt.font);
		const int pillW = badgeWidthFor(pillFont, actionLabel);
		const int pillH = QFontMetrics(pillFont).height() + 4;
		pillReserve = pillW + 8;
		const QRect pillRect = QStyle::visualRect(dir, full, QRect(full.right() - pillW - 6, full.top() + 5, pillW, pillH));
		const bool urgent = stateId == QLatin1String("warning") || stateId == QLatin1String("failed");
		paintPillBadge(painter, pillRect, actionLabel, urgent ? QStringLiteral("accent") : QStringLiteral("muted"), theme, pillFont, selected);
	}

	const int textStart = 8 + iconSide + 8;
	QFont titleFont = opt.font;
	titleFont.setWeight(QFont::DemiBold);
	const int titleW = std::max(40, full.width() - textStart - 8 - pillReserve);
	const QRect titleBox = QFontMetrics(titleFont).boundingRect(QRect(0, 0, titleW, 1 << 16), Qt::TextWordWrap, title);
	const QRect titleRect = QStyle::visualRect(dir, full, QRect(full.left() + textStart, full.top() + 5, titleW, titleBox.height() + 2));
	painter->setFont(titleFont);
	painter->setPen(primaryText);
	painter->drawText(titleRect, leadingAlign | Qt::AlignTop | Qt::TextWordWrap, title);

	if (!detail.isEmpty()) {
		const int detailW = std::max(40, full.width() - textStart - 8);
		const int detailTop = full.top() + 7 + titleBox.height();
		const QRect detailRect = QStyle::visualRect(dir, full,
			QRect(full.left() + textStart, detailTop, detailW, std::max(1, full.bottom() - detailTop - 3)));
		painter->setFont(opt.font);
		painter->setPen(mutedText);
		painter->drawText(detailRect, leadingAlign | Qt::AlignTop | Qt::TextWordWrap, detail);
	}

	painter->restore();
}

// ---------------------------------------------------------------------------
// WorkspaceRowDelegate
// ---------------------------------------------------------------------------

WorkspaceRowDelegate::WorkspaceRowDelegate(QObject* parent)
	: QStyledItemDelegate(parent)
{
}

QSize WorkspaceRowDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	QStyleOptionViewItem opt = option;
	initStyleOption(&opt, index);
	const QString title = index.data(WorkspaceItemRole::Title).toString();
	if (title.isEmpty()) {
		const int h = std::max(28, QFontMetrics(opt.font).height() + 10);
		return {96, h};
	}
	QFont titleFont = opt.font;
	titleFont.setWeight(QFont::DemiBold);
	QFont detailFont = opt.font;
	detailFont.setPointSizeF(std::max(8.0, opt.font.pointSizeF() * 0.92));
	const QString detail = index.data(WorkspaceItemRole::Detail).toString();
	const QString trailingMeta = index.data(WorkspaceItemRole::TrailingMeta).toString();
	const int titleH = QFontMetrics(titleFont).height();
	const int detailH = (detail.isEmpty() && trailingMeta.isEmpty()) ? 0 : (2 + QFontMetrics(detailFont).height());
	const int totalH = std::max(scaledIconSize(QSize(16, 16)).height() + 10, 6 + titleH + detailH + 6);
	return {96, totalH};
}

void WorkspaceRowDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
	QStyleOptionViewItem opt = option;
	initStyleOption(&opt, index);
	const StudioThemeTokens& theme = currentStudioTheme();
	const StudioThemeColors& c = theme.colors;
	const bool selected = opt.state.testFlag(QStyle::State_Selected);
	const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);
	const bool enabled = opt.state.testFlag(QStyle::State_Enabled);
	const Qt::LayoutDirection dir = opt.direction;
	const Qt::Alignment leadingAlign = dir == Qt::RightToLeft ? Qt::AlignRight : Qt::AlignLeft;
	const Qt::Alignment trailingAlign = dir == Qt::RightToLeft ? Qt::AlignLeft : Qt::AlignRight;

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);

	const QRect full = opt.rect.adjusted(1, 1, -1, -1);
	if (selected) {
		painter->setPen(QPen(theme.highContrast ? c.selectionText : c.accent, theme.metrics.borderWidth));
		painter->setBrush(c.rowSelection);
		painter->drawRoundedRect(full, theme.metrics.radiusSmall, theme.metrics.radiusSmall);
	} else if (hovered && enabled) {
		painter->setPen(Qt::NoPen);
		painter->setBrush(c.panelRaised);
		painter->drawRoundedRect(full, theme.metrics.radiusSmall, theme.metrics.radiusSmall);
	}

	const QColor primaryText = selected ? c.selectionText : (enabled ? c.text : c.textFaint);
	const QColor mutedText = selected ? c.selectionText : (enabled ? c.textMuted : c.textFaint);
	const QString title = index.data(WorkspaceItemRole::Title).toString();
	if (title.isEmpty()) {
		const QRect textRect = QStyle::visualRect(dir, full, full.adjusted(8, 2, -8, -2));
		painter->setFont(opt.font);
		painter->setPen(mutedText);
		const QString elided = QFontMetrics(opt.font).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width());
		painter->drawText(textRect, leadingAlign | Qt::AlignVCenter | Qt::TextSingleLine, elided);
		painter->restore();
		return;
	}

	const QString detail = index.data(WorkspaceItemRole::Detail).toString();
	const QString trailingMeta = index.data(WorkspaceItemRole::TrailingMeta).toString();
	const QString badge1 = index.data(WorkspaceItemRole::BadgeText).toString();
	const QString badge1State = index.data(WorkspaceItemRole::BadgeState).toString();
	const QString badge2 = index.data(WorkspaceItemRole::SecondaryBadgeText).toString();
	const QString badge2State = index.data(WorkspaceItemRole::SecondaryBadgeState).toString();
	const bool middleElide = index.data(WorkspaceItemRole::MiddleElideDetail).toBool();

	int leadingOffset = 8;
	if (!opt.icon.isNull()) {
		const int iconSide = scaledIconSize(QSize(16, 16)).width();
		const QRect iconRect = QStyle::visualRect(dir, full,
			QRect(full.left() + leadingOffset, full.center().y() - iconSide / 2 + 1, iconSide, iconSide));
		opt.icon.paint(painter, iconRect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
		leadingOffset += iconSide + 8;
	}

	QFont titleFont = opt.font;
	titleFont.setWeight(QFont::DemiBold);
	QFont detailFont = opt.font;
	detailFont.setPointSizeF(std::max(8.0, opt.font.pointSizeF() * 0.92));
	const QFontMetrics titleFm(titleFont);
	const QFontMetrics detailFm(detailFont);
	const bool hasSecondLine = !detail.isEmpty() || !trailingMeta.isEmpty();
	const int blockH = titleFm.height() + (hasSecondLine ? 2 + detailFm.height() : 0);
	const int topY = full.center().y() - blockH / 2 + 1;

	// Trailing pills on Line 1 (drawn from trailing edge inward)
	const QFont pillFont = badgeFontFor(opt.font);
	const int pillH = QFontMetrics(pillFont).height() + 3;
	int trailingOffset = 8;
	const auto drawTrailingPill = [&](const QString& text, const QString& state) {
		if (text.isEmpty()) {
			return;
		}
		const int pillW = badgeWidthFor(pillFont, text);
		if (full.width() - leadingOffset - trailingOffset - pillW < 64) {
			return;
		}
		const int pillY = topY + (titleFm.height() - pillH) / 2;
		const QRect pillRect = QStyle::visualRect(dir, full, QRect(full.right() - trailingOffset - pillW + 1, pillY, pillW, pillH));
		paintPillBadge(painter, pillRect, text, state, theme, pillFont, selected);
		trailingOffset += pillW + 4;
	};
	drawTrailingPill(badge2, badge2State);
	drawTrailingPill(badge1, badge1State);

	const int titleW = std::max(24, full.width() - leadingOffset - trailingOffset);
	const QRect titleRect = QStyle::visualRect(dir, full, QRect(full.left() + leadingOffset, topY, titleW, titleFm.height()));
	painter->setFont(titleFont);
	painter->setPen(primaryText);
	painter->drawText(titleRect, leadingAlign | Qt::AlignVCenter | Qt::TextSingleLine,
		titleFm.elidedText(title, Qt::ElideRight, titleRect.width()));

	if (hasSecondLine) {
		const int line2Y = topY + titleFm.height() + 2;
		int metaReserve = 0;
		if (!trailingMeta.isEmpty()) {
			const int metaW = std::min(full.width() / 2, detailFm.horizontalAdvance(trailingMeta) + 4);
			if (full.width() - leadingOffset - 8 - metaW >= 60) {
				const QRect metaRect = QStyle::visualRect(dir, full,
					QRect(full.right() - 8 - metaW + 1, line2Y, metaW, detailFm.height()));
				painter->setFont(detailFont);
				painter->setPen(mutedText);
				painter->drawText(metaRect, trailingAlign | Qt::AlignVCenter | Qt::TextSingleLine,
					detailFm.elidedText(trailingMeta, Qt::ElideRight, metaRect.width()));
				metaReserve = metaW + 8;
			}
		}
		if (!detail.isEmpty()) {
			const int detailW = std::max(24, full.width() - leadingOffset - 8 - metaReserve);
			const QRect detailRect = QStyle::visualRect(dir, full, QRect(full.left() + leadingOffset, line2Y, detailW, detailFm.height()));
			painter->setFont(detailFont);
			painter->setPen(mutedText);
			painter->drawText(detailRect, leadingAlign | Qt::AlignVCenter | Qt::TextSingleLine,
				detailFm.elidedText(detail, middleElide ? Qt::ElideMiddle : Qt::ElideRight, detailRect.width()));
		}
	}

	painter->restore();
}

} // namespace slopstudio
