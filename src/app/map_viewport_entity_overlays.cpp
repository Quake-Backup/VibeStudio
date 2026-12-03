// 2D plan viewport overlays for soft map bounds, Quake-family light falloff
// radii, entity facing arrows, and legible entity label pills.
// Shares pure geometry/orientation calculations with the 3D camera guides via
// core/level_viewport_overlays.h.

#include "app/map_viewport.h"
#include "app/map_viewport_p.h"
#include "app/map_viewport_projection.h"
#include "app/viewport_hud.h"
#include "core/level_viewport_overlays.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QPolygonF>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

bool viewportIsDoom(const LevelMapDocument& document)
{
	return document.format == LevelMapFormat::DoomWad;
}

QPointF projectDirection2D(MapViewportProjection projection, const LevelMapVec3& dir)
{
	switch (projection) {
	case MapViewportProjection::TopXY:
		return {dir.x, dir.y};
	case MapViewportProjection::FrontXZ:
		return {dir.x, dir.z};
	case MapViewportProjection::SideZY:
		return {dir.y, dir.z};
	}
	return {dir.x, dir.y};
}

double hiddenAxisComponent(MapViewportProjection projection, const LevelMapVec3& dir)
{
	switch (projection) {
	case MapViewportProjection::TopXY:
		return dir.z;
	case MapViewportProjection::FrontXZ:
		return dir.y;
	case MapViewportProjection::SideZY:
		return dir.x;
	}
	return dir.z;
}

} // namespace

void MapViewport::setShowSoftBounds(bool show)
{
	if (m_showSoftBounds == show) {
		return;
	}
	m_showSoftBounds = show;
	setAccessibleDescription(accessibleSummary());
	update();
}

bool MapViewport::showSoftBounds() const
{
	return m_showSoftBounds;
}

void MapViewport::setShowLightRadii(bool show)
{
	if (m_showLightRadii == show) {
		return;
	}
	m_showLightRadii = show;
	setAccessibleDescription(accessibleSummary());
	update();
}

bool MapViewport::showLightRadii() const
{
	return m_showLightRadii;
}

void MapViewport::setShowEntityAngles(bool show)
{
	if (m_showEntityAngles == show) {
		return;
	}
	m_showEntityAngles = show;
	setAccessibleDescription(accessibleSummary());
	update();
}

bool MapViewport::showEntityAngles() const
{
	return m_showEntityAngles;
}

LevelSoftBoundsOverlay MapViewport::softBoundsOverlay() const
{
	if (!m_hasDocument || viewportIsDoom(m_sourceDocument)) {
		return {};
	}
	if (m_softBoundsRevision != m_sceneRevision) {
		m_softBoundsCache = levelMapSoftBoundsOverlay(m_sourceDocument);
		m_softBoundsRevision = m_sceneRevision;
	}
	return m_softBoundsCache;
}

void MapViewport::paintSoftBounds(QPainter& painter, const Palette& palette) const
{
	if (!m_showSoftBounds || !m_hasDocument || viewportIsDoom(m_sourceDocument)) {
		return;
	}
	const LevelSoftBoundsOverlay overlay = softBoundsOverlay();
	if (!overlay.valid) {
		return;
	}
	const QPointF minW = projectPoint(overlay.bounds.mins);
	const QPointF maxW = projectPoint(overlay.bounds.maxs);
	const QRectF worldBox(QPointF(std::min(minW.x(), maxW.x()), std::min(minW.y(), maxW.y())),
		QPointF(std::max(minW.x(), maxW.x()), std::max(minW.y(), maxW.y())));
	const QRectF viewBox(worldToView(worldBox.left(), worldBox.bottom()), worldToView(worldBox.right(), worldBox.top()));
	const QRectF normalized = viewBox.normalized();
	if (normalized.width() < 2.0 && normalized.height() < 2.0) {
		return;
	}

	const bool warning = overlay.outsideCount > 0;
	const QColor stroke = warning ? (m_highContrast ? palette.leak : palette.warning)
								  : (m_highContrast ? palette.text : palette.focus);
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(stroke, m_highContrast ? 2.4 : 1.5, warning ? Qt::DashDotLine : Qt::DashLine));
	painter.drawRect(normalized);

	// Corner badge inside the viewport when the top-left corner is on screen.
	const QString tag = warning ? tr("Soft bounds (%n outside)", nullptr, overlay.outsideCount) : tr("Soft bounds");
	const QFont badgeFont = viewportHudFont(font());
	const QFontMetricsF metrics(badgeFont, painter.device());
	const QSizeF textSize = metrics.size(Qt::TextSingleLine, tag);
	const double padX = 5.0;
	const double padY = 2.0;
	const QPointF anchor(std::clamp(normalized.left() + 6.0, 8.0, std::max(8.0, width() - textSize.width() - padX * 2.0 - 8.0)),
		std::clamp(normalized.top() + 6.0, 8.0, std::max(8.0, height() - textSize.height() - padY * 2.0 - 8.0)));
	const QRectF badgeRect(anchor, QSizeF(textSize.width() + padX * 2.0, textSize.height() + padY * 2.0));
	if (normalized.intersects(QRectF(rect()))) {
		QColor backdrop = palette.background;
		backdrop.setAlpha(m_highContrast ? 255 : 205);
		painter.setFont(badgeFont);
		painter.setBrush(backdrop);
		painter.setPen(QPen(stroke, m_highContrast ? 1.5 : 1.0));
		painter.drawRoundedRect(badgeRect, 3.0, 3.0);
		painter.setPen(m_highContrast ? palette.text : stroke);
		painter.drawText(badgeRect, Qt::AlignCenter | Qt::TextSingleLine, tag);
	}
	painter.restore();
}

void MapViewport::paintLightRadii(QPainter& painter, const Palette& palette) const
{
	if (!m_hasDocument || viewportIsDoom(m_document)) {
		return;
	}
	const QSet<QPair<int, int>> selected = selectedKeys();
	if (!m_showLightRadii && selected.isEmpty()) {
		return;
	}
	const QPointF dragDelta = m_dragging ? snappedPlaneDelta() : QPointF();
	const QRectF viewRect(rect());

	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setBrush(Qt::NoBrush);

	for (const LevelMapEntity& entity : m_document.entities) {
		const bool isSelected = selected.contains({static_cast<int>(LevelMapSelectionKind::Entity), entity.id});
		if (!m_showLightRadii && !isSelected) {
			continue;
		}
		const LevelEntityLightRadius light = levelMapEntityLightRadius(entity);
		if (!light.valid) {
			continue;
		}
		QPointF world = projectPoint(light.origin);
		if (m_dragging && isSelected) {
			world += dragDelta;
		}
		const QPointF center = worldToView(world.x(), world.y());
		const double radiusPx = light.radius * m_zoom;
		if (!std::isfinite(radiusPx) || radiusPx < 4.0) {
			continue;
		}
		const QRectF circleRect(center.x() - radiusPx, center.y() - radiusPx, radiusPx * 2.0, radiusPx * 2.0);
		if (!circleRect.intersects(viewRect)) {
			continue;
		}

		QColor stroke = m_highContrast ? (isSelected ? palette.selection : palette.entity)
									   : (light.color.isValid() ? light.color.lighter(120) : palette.warning);
		if (!isSelected && !m_highContrast) {
			stroke.setAlpha(135);
		}
		const double penWidth = isSelected ? (m_highContrast ? 2.4 : 1.6) : (m_highContrast ? 1.6 : 1.1);
		painter.setPen(QPen(stroke, penWidth, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
		painter.drawEllipse(center, radiusPx, radiusPx);

		if (isSelected) {
			painter.setPen(QPen(stroke, m_highContrast ? 2.0 : 1.3, Qt::SolidLine));
			painter.drawLine(center + QPointF(-4.0, 0.0), center + QPointF(4.0, 0.0));
			painter.drawLine(center + QPointF(0.0, -4.0), center + QPointF(0.0, 4.0));
		}
	}
	painter.restore();
}

void MapViewport::paintEntityHeadingArrow(QPainter& painter, const Palette& palette, const LevelMapEntity& entity, const QPointF& viewCenter) const
{
	if (!m_showEntityAngles) {
		return;
	}
	const LevelEntityHeading heading = levelMapEntityHeading(entity);
	if (!heading.valid) {
		return;
	}
	const QPointF dir2d = projectDirection2D(m_projection, heading.forward);
	const double planarLen = std::hypot(dir2d.x(), dir2d.y());
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);
	const QColor stroke = m_highContrast ? palette.text : palette.entity;
	if (planarLen < 0.15) {
		// Pointing nearly perpendicular to this plan view (e.g. angle -1 up / -2 down in Top view):
		// draw a dot for pointing towards viewer (+axis) or an X for pointing away (-axis).
		const double perp = hiddenAxisComponent(m_projection, heading.forward);
		painter.setPen(QPen(stroke, m_highContrast ? 1.8 : 1.3));
		if (perp >= 0.0) {
			painter.setBrush(stroke);
			painter.drawEllipse(viewCenter, 2.2, 2.2);
		} else {
			painter.drawLine(viewCenter + QPointF(-2.5, -2.5), viewCenter + QPointF(2.5, 2.5));
			painter.drawLine(viewCenter + QPointF(-2.5, 2.5), viewCenter + QPointF(2.5, -2.5));
		}
		painter.restore();
		return;
	}
	// Note: widget Y increases downward while world up-axis increases upward.
	const QPointF unit(dir2d.x() / planarLen, -dir2d.y() / planarLen);
	const QPointF start = viewCenter + unit * 5.0;
	const QPointF tip = viewCenter + unit * 16.0;
	const QPointF normal(-unit.y(), unit.x());
	painter.setPen(QPen(stroke, m_highContrast ? 2.0 : 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	painter.drawLine(start, tip);
	const QPolygonF head {tip, tip - unit * 4.5 + normal * 3.0, tip - unit * 4.5 - normal * 3.0};
	painter.setPen(Qt::NoPen);
	painter.setBrush(stroke);
	painter.drawPolygon(head);
	painter.restore();
}

void MapViewport::paintEntityLabelPill(QPainter& painter, const Palette& palette, const QPointF& anchor, const QString& text) const
{
	if (text.isEmpty()) {
		return;
	}
	painter.save();
	const QFont labelFont = viewportHudFont(font());
	painter.setFont(labelFont);
	const QFontMetricsF metrics(labelFont, painter.device());
	const QSizeF size = metrics.size(Qt::TextSingleLine, text);
	const QRectF box(anchor.x() + 7.0, anchor.y() - size.height() - 3.0, size.width() + 8.0, size.height() + 3.0);
	QColor backdrop = palette.background;
	backdrop.setAlpha(m_highContrast ? 255 : 200);
	painter.setBrush(backdrop);
	painter.setPen(m_highContrast ? QPen(palette.text, 1.0) : QPen(Qt::NoPen));
	painter.drawRoundedRect(box, 2.5, 2.5);
	painter.setPen(m_highContrast ? palette.text : palette.subtleText);
	painter.drawText(box, Qt::AlignCenter | Qt::TextSingleLine, text);
	painter.restore();
}

void MapViewport::setHealthHighlights(const QVector<HealthHighlight>& highlights)
{
	m_healthHighlights = highlights;
	update();
}

void MapViewport::paintHealthHighlights(QPainter& painter, const Palette& palette) const
{
	if (m_healthHighlights.isEmpty()) {
		return;
	}
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);
	const QRectF viewBounds(rect());
	const QFont glyphFont = viewportHudFont(font());
	painter.setFont(glyphFont);
	for (const HealthHighlight& item : std::as_const(m_healthHighlights)) {
		if (!item.mins.valid || !item.maxs.valid) {
			continue;
		}
		const QPointF minW = projectPoint(item.mins);
		const QPointF maxW = projectPoint(item.maxs);
		const QRectF worldBox(QPointF(std::min(minW.x(), maxW.x()), std::min(minW.y(), maxW.y())),
			QPointF(std::max(minW.x(), maxW.x()), std::max(minW.y(), maxW.y())));
		QRectF viewBox = QRectF(worldToView(worldBox.left(), worldBox.bottom()), worldToView(worldBox.right(), worldBox.top())).normalized();
		const bool pointLike = viewBox.width() < 8.0 && viewBox.height() < 8.0;
		if (pointLike) {
			const QPointF c = viewBox.center();
			viewBox = QRectF(c.x() - 10.0, c.y() - 10.0, 20.0, 20.0);
		} else {
			viewBox.adjust(-3.0, -3.0, 3.0, 3.0);
		}
		if (!viewBox.intersects(viewBounds.adjusted(-32.0, -32.0, 32.0, 32.0))) {
			continue;
		}
		const bool isError = item.severity == LevelMapIssueSeverity::Error;
		const bool isInfo = item.severity == LevelMapIssueSeverity::Info;
		const QColor stroke = isError ? palette.leak : (isInfo ? palette.focus : palette.warning);
		QColor fill = stroke;
		fill.setAlpha(m_highContrast ? 56 : 36);
		painter.setBrush(fill);
		painter.setPen(QPen(palette.background, m_highContrast ? 4.4 : 3.4, Qt::SolidLine));
		if (pointLike) {
			const QPointF c = viewBox.center();
			const QPolygonF diamond {c + QPointF(0, -11), c + QPointF(11, 0), c + QPointF(0, 11), c + QPointF(-11, 0)};
			painter.drawPolygon(diamond);
			painter.setPen(QPen(stroke, m_highContrast ? 2.4 : 1.8, isError ? Qt::SolidLine : Qt::DashLine));
			painter.drawPolygon(diamond);
		} else {
			painter.drawRect(viewBox);
			painter.setPen(QPen(stroke, m_highContrast ? 2.4 : 1.8, isError ? Qt::SolidLine : Qt::DashLine));
			painter.drawRect(viewBox);
		}
		// Non-color-only severity glyph badge at the top-leading corner.
		const QString glyph = isError ? QStringLiteral("!") : (isInfo ? QStringLiteral("i") : QStringLiteral("?"));
		const QRectF badge(viewBox.left() - 6.0, viewBox.top() - 6.0, 14.0, 14.0);
		painter.setBrush(stroke);
		painter.setPen(QPen(palette.background, 1.2));
		painter.drawRoundedRect(badge, 3.0, 3.0);
		painter.setPen(palette.background);
		painter.drawText(badge, Qt::AlignCenter, glyph);
	}
	painter.restore();
}

} // namespace slopstudio
