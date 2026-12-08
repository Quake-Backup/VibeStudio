#include "app/fx_timeline_view.h"

#include "app/studio_theme.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

QColor stageBarColor(FxStageKind kind, const StudioThemeColors& colors)
{
	switch (kind) {
	case FxStageKind::Particle:
	case FxStageKind::OrientedSprite:
	case FxStageKind::Tail:
		return colors.accent;
	case FxStageKind::Line:
	case FxStageKind::Trail:
	case FxStageKind::Electricity:
	case FxStageKind::Cylinder:
		return colors.info;
	case FxStageKind::Light:
	case FxStageKind::ScreenFlash:
		return colors.warning;
	case FxStageKind::Decal:
		return colors.success;
	case FxStageKind::Model:
		return QColor(178, 122, 232);
	case FxStageKind::Sound:
	case FxStageKind::CameraShake:
	case FxStageKind::SubEffect:
		return colors.textMuted;
	}
	return colors.accent;
}

} // namespace

FxTimelineView::FxTimelineView(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("fxTimeline"));
	setAccessibleName(tr("Effect stage timeline"));
	setAccessibleDescription(tr("Displays each stage's timing bar. Click or drag the ruler to scrub, click a stage to select it, or drag its bar to change delay and duration."));
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::MinimumExpanding);
}

void FxTimelineView::setDefinition(const FxDefinition& definition)
{
	m_definition = definition;
	m_hasDefinition = true;
	m_cycle = std::max(0.25, definition.estimatedCycleSeconds());
	if (m_muted.size() != definition.stages.size()) {
		m_muted.fill(false, definition.stages.size());
	}
	if (m_selectedStage >= definition.stages.size()) {
		m_selectedStage = definition.stages.isEmpty() ? -1 : 0;
	}
	if (m_soloStage >= definition.stages.size()) {
		m_soloStage = -1;
	}
	updateGeometry();
	update();
}

void FxTimelineView::clearDefinition()
{
	m_hasDefinition = false;
	m_definition = FxDefinition();
	m_selectedStage = -1;
	m_soloStage = -1;
	m_muted.clear();
	update();
}

void FxTimelineView::setTime(double seconds)
{
	if (std::abs(m_time - seconds) < 1e-4) {
		return;
	}
	m_time = std::clamp(seconds, 0.0, m_cycle);
	update();
}

void FxTimelineView::setSelectedStage(int stageIndex)
{
	if (m_selectedStage == stageIndex) {
		return;
	}
	m_selectedStage = stageIndex;
	update();
}

void FxTimelineView::setSoloStage(int stageIndex)
{
	if (m_soloStage == stageIndex) {
		return;
	}
	m_soloStage = stageIndex;
	update();
}

void FxTimelineView::setMutedStages(const QVector<bool>& muted)
{
	m_muted = muted;
	update();
}

QSize FxTimelineView::sizeHint() const
{
	const int rows = m_hasDefinition ? std::clamp(static_cast<int>(m_definition.stages.size()), 2, 7) : 2;
	return {480, rulerHeight() + rows * rowHeight() + 8};
}

QSize FxTimelineView::minimumSizeHint() const
{
	return {260, rulerHeight() + rowHeight() * 2 + 6};
}

double FxTimelineView::timeForX(double x) const
{
	const double trackLeft = headerWidth() + 8.0;
	const double trackWidth = std::max(20.0, width() - trackLeft - 12.0);
	const double frac = std::clamp((x - trackLeft) / trackWidth, 0.0, 1.0);
	return frac * m_cycle;
}

double FxTimelineView::xForTime(double seconds) const
{
	const double trackLeft = headerWidth() + 8.0;
	const double trackWidth = std::max(20.0, width() - trackLeft - 12.0);
	const double frac = std::clamp(seconds / std::max(0.05, m_cycle), 0.0, 1.0);
	return trackLeft + frac * trackWidth;
}

int FxTimelineView::rowAtY(int y) const
{
	if (y < rulerHeight()) {
		return -1;
	}
	const int row = (y - rulerHeight()) / rowHeight();
	return (row >= 0 && row < m_definition.stages.size()) ? row : -1;
}

QRectF FxTimelineView::barRectForRow(int row) const
{
	const FxStage& s = m_definition.stages.at(row);
	const double delay = (m_drag == DragMode::MoveBar || m_drag == DragMode::ResizeBar) && m_dragRow == row ? m_previewDelay : s.delay.min;
	const double dur = (m_drag == DragMode::MoveBar || m_drag == DragMode::ResizeBar) && m_dragRow == row
		? m_previewDuration
		: std::max(0.05, s.effectiveEndTime() - s.delay.min);
	const double x0 = xForTime(delay);
	const double x1 = std::max(x0 + 10.0, xForTime(delay + dur));
	const double y = rulerHeight() + row * rowHeight() + 4.0;
	return {x0, y, x1 - x0, rowHeight() - 8.0};
}

QRect FxTimelineView::soloButtonRect(int row) const
{
	const int y = rulerHeight() + row * rowHeight() + 3;
	return QRect(headerWidth() - 44, y, 18, rowHeight() - 6);
}

QRect FxTimelineView::muteButtonRect(int row) const
{
	const int y = rulerHeight() + row * rowHeight() + 3;
	return QRect(headerWidth() - 22, y, 18, rowHeight() - 6);
}

void FxTimelineView::paintEvent(QPaintEvent*)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	const StudioThemeColors& colors = currentStudioTheme().colors;
	p.fillRect(rect(), colors.surface);

	const int hdrW = headerWidth();
	const int rulerH = rulerHeight();

	// Ruler strip background.
	p.fillRect(QRect(0, 0, width(), rulerH), colors.panelRaised);
	p.setPen(colors.border);
	p.drawLine(0, rulerH - 1, width(), rulerH - 1);
	p.drawLine(hdrW, 0, hdrW, height());

	QFont smallFont = font();
	smallFont.setPointSizeF(std::max(8.0, smallFont.pointSizeF() * 0.88));
	p.setFont(smallFont);

	p.setPen(colors.textMuted);
	p.drawText(QRect(8, 0, hdrW - 12, rulerH), Qt::AlignVCenter | Qt::AlignLeft, tr("Stages"));

	if (!m_hasDefinition || m_definition.stages.isEmpty()) {
		p.drawText(QRect(hdrW + 12, rulerH, width() - hdrW - 20, height() - rulerH), Qt::AlignVCenter | Qt::AlignLeft,
			tr("No stages in timeline."));
		return;
	}

	// Ruler time ticks.
	const int tickCount = std::clamp(static_cast<int>((width() - hdrW) / 72), 3, 12);
	for (int i = 0; i <= tickCount; ++i) {
		const double sec = m_cycle * (static_cast<double>(i) / static_cast<double>(tickCount));
		const double x = xForTime(sec);
		p.setPen(colors.border);
		p.drawLine(QPointF(x, rulerH - 6), QPointF(x, height()));
		p.setPen(colors.textMuted);
		const QString label = QStringLiteral("%1s").arg(QString::number(sec, 'f', 2));
		p.drawText(QRectF(x - 24, 0, 48, rulerH - 4), Qt::AlignHCenter | Qt::AlignVCenter, label);
	}

	// Stage rows.
	for (int row = 0; row < m_definition.stages.size(); ++row) {
		const int y = rulerH + row * rowHeight();
		if (y > height()) {
			break;
		}
		const FxStage& s = m_definition.stages.at(row);
		const bool selected = (row == m_selectedStage);
		const bool muted = !s.enabled || (row < m_muted.size() && m_muted.at(row)) || (m_soloStage >= 0 && m_soloStage != row);
		const bool soloed = (m_soloStage == row);

		if (selected) {
			p.fillRect(QRect(0, y, width(), rowHeight()), colors.accentSubtle);
		} else if (row % 2 == 1) {
			p.fillRect(QRect(0, y, width(), rowHeight()), QColor(255, 255, 255, 8));
		}

		// Stage label in left column.
		const QString label = QStringLiteral("%1 (%2)").arg(s.name.isEmpty() ? tr("Stage %1").arg(row + 1) : s.name, fxStageKindId(s.kind));
		p.setPen(muted ? colors.textMuted : colors.text);
		const QString elided = p.fontMetrics().elidedText(label, Qt::ElideRight, hdrW - 56);
		p.drawText(QRect(8, y, hdrW - 56, rowHeight()), Qt::AlignVCenter | Qt::AlignLeft, elided);

		// Solo (S) & Mute (M) pills.
		const QRect sRect = soloButtonRect(row);
		p.setPen(soloed ? colors.warning : colors.border);
		p.setBrush(soloed ? colors.warning : colors.surface);
		p.drawRoundedRect(sRect, 3, 3);
		p.setPen(soloed ? QColor(20, 20, 20) : colors.textMuted);
		p.drawText(sRect, Qt::AlignCenter, tr("S"));

		const bool explicitlyMuted = (row < m_muted.size() && m_muted.at(row)) || !s.enabled;
		const QRect mRect = muteButtonRect(row);
		p.setPen(explicitlyMuted ? colors.danger : colors.border);
		p.setBrush(explicitlyMuted ? colors.danger : colors.surface);
		p.drawRoundedRect(mRect, 3, 3);
		p.setPen(explicitlyMuted ? QColor(255, 255, 255) : colors.textMuted);
		p.drawText(mRect, Qt::AlignCenter, tr("M"));

		// Timing bar.
		const QRectF bar = barRectForRow(row);
		QColor fill = stageBarColor(s.kind, colors);
		if (muted) {
			fill.setAlpha(75);
		} else {
			fill.setAlpha(selected ? 235 : 185);
		}
		p.setPen(QPen(selected ? colors.text : fill.lighter(120), selected ? 1.5 : 1.0));
		p.setBrush(fill);
		p.drawRoundedRect(bar, 4, 4);

		// Right-edge resize grip indicator.
		p.setPen(QPen(QColor(255, 255, 255, 160), 1.5));
		p.drawLine(QPointF(bar.right() - 4, bar.top() + 3), QPointF(bar.right() - 4, bar.bottom() - 3));

		if (bar.width() > 48) {
			p.setPen(QColor(15, 17, 21));
			p.drawText(bar.adjusted(5, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, fxStageKindDisplayName(s.kind));
		}
	}

	// Playhead needle across full timeline height.
	const double playX = xForTime(m_time);
	p.setPen(QPen(colors.accent, 2.0));
	p.drawLine(QPointF(playX, 0), QPointF(playX, height()));
	const QPolygonF head {{playX - 5.0, 0.0}, {playX + 5.0, 0.0}, {playX, 8.0}};
	p.setBrush(colors.accent);
	p.drawPolygon(head);

	if (hasFocus()) {
		p.setPen(QPen(colors.focus, 1.5));
		p.setBrush(Qt::NoBrush);
		p.drawRect(rect().adjusted(1, 1, -2, -2));
	}
}

void FxTimelineView::mousePressEvent(QMouseEvent* event)
{
	setFocus(Qt::MouseFocusReason);
	if (!m_hasDefinition || event->button() != Qt::LeftButton) {
		QWidget::mousePressEvent(event);
		return;
	}
	const QPoint pt = event->pos();
	const int row = rowAtY(pt.y());
	if (row >= 0) {
		if (soloButtonRect(row).contains(pt)) {
			Q_EMIT soloStageToggled(row);
			event->accept();
			return;
		}
		if (muteButtonRect(row).contains(pt)) {
			Q_EMIT muteStageToggled(row);
			event->accept();
			return;
		}
		setSelectedStage(row);
		Q_EMIT stageSelected(row);
		if (pt.x() >= headerWidth()) {
			const QRectF bar = barRectForRow(row);
			if (bar.contains(pt)) {
				m_dragRow = row;
				m_dragStartX = pt.x();
				m_origDelay = m_definition.stages.at(row).delay.min;
				m_origDuration = std::max(0.05, m_definition.stages.at(row).duration.max);
				m_previewDelay = m_origDelay;
				m_previewDuration = m_origDuration;
				m_drag = (std::abs(pt.x() - bar.right()) <= 8.0) ? DragMode::ResizeBar : DragMode::MoveBar;
				event->accept();
				return;
			}
			m_drag = DragMode::Scrub;
			Q_EMIT scrubRequested(timeForX(pt.x()));
			event->accept();
			return;
		}
	} else if (pt.x() >= headerWidth()) {
		m_drag = DragMode::Scrub;
		Q_EMIT scrubRequested(timeForX(pt.x()));
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

void FxTimelineView::mouseMoveEvent(QMouseEvent* event)
{
	if (!m_hasDefinition) {
		return;
	}
	const QPoint pt = event->pos();
	if (m_drag == DragMode::Scrub) {
		Q_EMIT scrubRequested(timeForX(pt.x()));
		event->accept();
		return;
	}
	if ((m_drag == DragMode::MoveBar || m_drag == DragMode::ResizeBar) && m_dragRow >= 0) {
		const double dt = timeForX(pt.x()) - timeForX(m_dragStartX);
		if (m_drag == DragMode::MoveBar) {
			m_previewDelay = std::clamp(m_origDelay + dt, 0.0, std::max(0.0, m_cycle - 0.05));
		} else {
			m_previewDuration = std::clamp(m_origDuration + dt, 0.05, 30.0);
		}
		update();
		event->accept();
		return;
	}
	// Update hover cursor over bar right edges.
	const int row = rowAtY(pt.y());
	if (row >= 0 && pt.x() >= headerWidth()) {
		const QRectF bar = barRectForRow(row);
		if (bar.contains(pt) && std::abs(pt.x() - bar.right()) <= 8.0) {
			setCursor(Qt::SizeHorCursor);
			return;
		}
	}
	unsetCursor();
}

void FxTimelineView::mouseReleaseEvent(QMouseEvent* event)
{
	if (m_drag == DragMode::MoveBar || m_drag == DragMode::ResizeBar) {
		const int row = m_dragRow;
		const double newDelay = std::round(m_previewDelay * 100.0) / 100.0;
		const double newDur = std::round(m_previewDuration * 100.0) / 100.0;
		m_drag = DragMode::None;
		m_dragRow = -1;
		if (row >= 0 && (std::abs(newDelay - m_origDelay) > 0.005 || std::abs(newDur - m_origDuration) > 0.005)) {
			Q_EMIT stageTimingEdited(row, newDelay, newDur);
		}
		update();
		event->accept();
		return;
	}
	if (m_drag == DragMode::Scrub) {
		m_drag = DragMode::None;
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void FxTimelineView::keyPressEvent(QKeyEvent* event)
{
	if (!m_hasDefinition) {
		QWidget::keyPressEvent(event);
		return;
	}
	switch (event->key()) {
	case Qt::Key_Left:
		Q_EMIT scrubRequested(std::max(0.0, m_time - 0.05));
		event->accept();
		return;
	case Qt::Key_Right:
		Q_EMIT scrubRequested(std::min(m_cycle, m_time + 0.05));
		event->accept();
		return;
	case Qt::Key_Up:
		if (m_selectedStage > 0) {
			setSelectedStage(m_selectedStage - 1);
			Q_EMIT stageSelected(m_selectedStage);
		}
		event->accept();
		return;
	case Qt::Key_Down:
		if (m_selectedStage + 1 < m_definition.stages.size()) {
			setSelectedStage(m_selectedStage + 1);
			Q_EMIT stageSelected(m_selectedStage);
		}
		event->accept();
		return;
	case Qt::Key_S:
		if (m_selectedStage >= 0) {
			Q_EMIT soloStageToggled(m_selectedStage);
			event->accept();
			return;
		}
		break;
	case Qt::Key_M:
		if (m_selectedStage >= 0) {
			Q_EMIT muteStageToggled(m_selectedStage);
			event->accept();
			return;
		}
		break;
	default:
		break;
	}
	QWidget::keyPressEvent(event);
}

} // namespace slopstudio
