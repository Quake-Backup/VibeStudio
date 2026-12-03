// 3D camera drag-and-drop onto surfaces (entities, things, brush entities,
// models, sounds, prefabs, and textures). Paints a live 3D surface reticle,
// outward normal tick, and clamped world-coordinate / material pill.

#include "app/locale_number.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/model_viewport_p.h"
#include "app/viewport_hud.h"

#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QMimeData>
#include <QPainter>
#include <QPen>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

QString dropPayloadLabel(const QString& payload)
{
	if (payload.startsWith(QStringLiteral("texture:"))) {
		return payload.mid(8).trimmed();
	}
	if (payload.startsWith(QStringLiteral("entity:"))) {
		return payload.mid(7).trimmed();
	}
	if (payload.startsWith(QStringLiteral("brush-entity:"))) {
		return payload.mid(13).trimmed();
	}
	if (payload.startsWith(QStringLiteral("thing:"))) {
		return QCoreApplication::translate("slopstudio::ModelViewport", "Thing %1").arg(payload.mid(6).trimmed());
	}
	if (payload.startsWith(QStringLiteral("model:"))) {
		return QFileInfo(payload.mid(6).trimmed()).fileName();
	}
	if (payload.startsWith(QStringLiteral("sound:"))) {
		return QFileInfo(payload.mid(6).trimmed()).fileName();
	}
	if (payload.startsWith(QStringLiteral("prefab-file:"))) {
		return QFileInfo(payload.mid(12).trimmed()).completeBaseName();
	}
	if (payload.startsWith(QStringLiteral("prefab-entry:"))) {
		return QFileInfo(payload.mid(13).trimmed()).completeBaseName();
	}
	return payload.trimmed();
}

bool dropPayloadSupported(const QString& payload)
{
	return payload.startsWith(QStringLiteral("entity:"))
		|| payload.startsWith(QStringLiteral("brush-entity:"))
		|| payload.startsWith(QStringLiteral("thing:"))
		|| payload.startsWith(QStringLiteral("model:"))
		|| payload.startsWith(QStringLiteral("sound:"))
		|| payload.startsWith(QStringLiteral("prefab-file:"))
		|| payload.startsWith(QStringLiteral("prefab-entry:"))
		|| payload.startsWith(QStringLiteral("texture:"));
}

} // namespace

bool ModelViewport::beginPaletteDropPreview(const QString& payload, const QPointF& viewPoint)
{
	if (!m_levelCameraMode || !acceptsSceneInput() || !dropPayloadSupported(payload)) {
		return false;
	}
	m_dropActive = true;
	m_dropPayload = payload;
	updatePaletteDropPreview(viewPoint);
	return true;
}

bool ModelViewport::updatePaletteDropPreview(const QPointF& viewPoint)
{
	if (!m_dropActive) {
		return false;
	}
	m_dropPoint = viewPoint;
	m_dropSurfaceValid = false;
	m_dropSurface = {};
	m_dropTriangle = -1;

	CameraSurfacePoint surface;
	int triangle = -1;
	if (surfacePointAt(viewPoint, &surface, &triangle)) {
		m_dropSurfaceValid = true;
		m_dropSurface = surface;
		m_dropTriangle = triangle;
		double x = surface.position[0];
		double y = surface.position[1];
		double z = surface.position[2];
		if (!m_dropPayload.startsWith(QStringLiteral("texture:")) && m_moveGrid > 0.0) {
			x = std::round(x / m_moveGrid) * m_moveGrid;
			y = std::round(y / m_moveGrid) * m_moveGrid;
			z = std::round(z / m_moveGrid) * m_moveGrid;
		}
		m_dropWorldPoint = model_viewport_detail::vec(x, y, z);
	} else {
		ensureProjection();
		const ModelVec3 direction = pickDirection(viewPoint);
		// Match dropLevelPaletteItemInCamera()'s working distance so the drop
		// preview reticle and coordinate pill agree with the actual drop origin.
		const double distance = 256.0;
		double x = static_cast<double>(m_eye.x) + static_cast<double>(direction.x) * distance;
		double y = static_cast<double>(m_eye.y) + static_cast<double>(direction.y) * distance;
		double z = static_cast<double>(m_eye.z) + static_cast<double>(direction.z) * distance;
		if (m_moveGrid > 0.0) {
			x = std::round(x / m_moveGrid) * m_moveGrid;
			y = std::round(y / m_moveGrid) * m_moveGrid;
			z = std::round(z / m_moveGrid) * m_moveGrid;
		}
		m_dropWorldPoint = model_viewport_detail::vec(x, y, z);
	}

	Q_EMIT hoverChanged(paletteDropSummary());
	update();
	return m_dropSurfaceValid;
}

void ModelViewport::clearPaletteDropPreview()
{
	if (!m_dropActive) {
		return;
	}
	m_dropActive = false;
	m_dropSurfaceValid = false;
	m_dropPayload.clear();
	m_dropSurface = {};
	m_dropTriangle = -1;
	update();
}

bool ModelViewport::dropPalettePayloadAt(const QString& payload, const QPointF& viewPoint)
{
	clearPaletteDropPreview();
	if (!m_levelCameraMode || !acceptsSceneInput() || !dropPayloadSupported(payload)) {
		return false;
	}
	Q_EMIT paletteDropped(payload, viewPoint);
	return true;
}

QString ModelViewport::paletteDropSummary() const
{
	if (!m_dropActive) {
		return {};
	}
	const QString label = dropPayloadLabel(m_dropPayload);
	if (m_dropPayload.startsWith(QStringLiteral("texture:"))) {
		return m_dropSurfaceValid
			? tr("Drop to paint %1 onto this surface.").arg(label)
			: tr("Aim at a brush face, patch, or Doom surface to paint %1.").arg(label);
	}
	const QString coords = localeNumberList({m_dropWorldPoint.x, m_dropWorldPoint.y, m_dropWorldPoint.z}, 8);
	return m_dropSurfaceValid
		? tr("Drop %1 on surface at %2.").arg(label, coords)
		: tr("Drop %1 in space at %2.").arg(label, coords);
}

void ModelViewport::dragEnterEvent(QDragEnterEvent* event)
{
	if (!m_levelCameraMode || !event->mimeData() || !event->mimeData()->hasFormat(QString::fromLatin1(kMapPaletteMimeType))) {
		QWidget::dragEnterEvent(event);
		return;
	}
	const QString payload = QString::fromUtf8(event->mimeData()->data(QString::fromLatin1(kMapPaletteMimeType)));
	if (!beginPaletteDropPreview(payload, event->position())) {
		QWidget::dragEnterEvent(event);
		return;
	}
	event->setDropAction(Qt::CopyAction);
	event->accept();
}

void ModelViewport::dragMoveEvent(QDragMoveEvent* event)
{
	if (!m_dropActive) {
		QWidget::dragMoveEvent(event);
		return;
	}
	updatePaletteDropPreview(event->position());
	event->setDropAction(Qt::CopyAction);
	event->accept();
}

void ModelViewport::dragLeaveEvent(QDragLeaveEvent* event)
{
	clearPaletteDropPreview();
	QWidget::dragLeaveEvent(event);
}

void ModelViewport::dropEvent(QDropEvent* event)
{
	const QString payload = event->mimeData() && event->mimeData()->hasFormat(QString::fromLatin1(kMapPaletteMimeType))
		? QString::fromUtf8(event->mimeData()->data(QString::fromLatin1(kMapPaletteMimeType)))
		: QString();
	if (!dropPalettePayloadAt(payload, event->position())) {
		QWidget::dropEvent(event);
		return;
	}
	event->setDropAction(Qt::CopyAction);
	event->accept();
}

void ModelViewport::paintDropPreview(QPainter& painter, const Palette& palette) const
{
	if (!m_dropActive) {
		return;
	}
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);

	const bool textureDrop = m_dropPayload.startsWith(QStringLiteral("texture:"));
	const QColor accent = m_dropSurfaceValid ? palette.highlight : (textureDrop ? palette.axisX : palette.focus);
	const QColor halo = palette.background.lightness() > 128 ? QColor(255, 255, 255, 220) : QColor(0, 0, 0, 210);

	QPointF anchor = m_dropPoint;
	if (m_dropSurfaceValid) {
		// For texture drops, lightly outline the hit triangle so the target face stands out.
		if (textureDrop && m_dropTriangle >= 0) {
			const QPolygonF outline = triangleOutline(m_dropTriangle);
			if (outline.size() >= 3) {
				QColor fill = accent;
				fill.setAlpha(m_highContrast ? 72 : 48);
				painter.setBrush(fill);
				painter.setPen(QPen(accent, m_highContrast ? 2.2 : 1.5));
				painter.drawPolygon(outline);
			}
		}

		const ModelVec3 hit = model_viewport_detail::vec(m_dropSurface.position[0], m_dropSurface.position[1], m_dropSurface.position[2]);
		const double dist = std::max(16.0, std::hypot(double(hit.x) - m_eye.x, double(hit.y) - m_eye.y, double(hit.z) - m_eye.z));
		const double arrowUnits = std::clamp(dist * 0.08, 8.0, 48.0);
		const ModelVec3 tip = model_viewport_detail::vec(
			m_dropSurface.position[0] + m_dropSurface.normal[0] * arrowUnits,
			m_dropSurface.position[1] + m_dropSurface.normal[1] * arrowUnits,
			m_dropSurface.position[2] + m_dropSurface.normal[2] * arrowUnits);

		QPointF baseScreen;
		QPointF tipScreen;
		if (projectSegment(hit, tip, &baseScreen, &tipScreen)) {
			anchor = baseScreen;
			// Outward normal tick showing which side of the surface the object rests on.
			painter.setBrush(Qt::NoBrush);
			painter.setPen(QPen(halo, m_highContrast ? 4.5 : 3.5, Qt::SolidLine, Qt::RoundCap));
			painter.drawLine(baseScreen, tipScreen);
			painter.setPen(QPen(accent, m_highContrast ? 2.4 : 1.8, Qt::SolidLine, Qt::RoundCap));
			painter.drawLine(baseScreen, tipScreen);
			painter.setBrush(accent);
			painter.setPen(QPen(halo, 1.2));
			painter.drawEllipse(tipScreen, 3.0, 3.0);
		}

		// Crisp reticle circle + crosshair centred on the surface hit.
		const double radius = m_highContrast ? 9.0 : 8.0;
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(halo, m_highContrast ? 4.0 : 3.2));
		painter.drawEllipse(anchor, radius, radius);
		painter.setPen(QPen(accent, m_highContrast ? 2.2 : 1.6));
		painter.drawEllipse(anchor, radius, radius);
		for (const QPointF& dir : {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)}) {
			painter.setPen(QPen(halo, 3.2, Qt::SolidLine, Qt::RoundCap));
			painter.drawLine(anchor + dir * (radius + 2.0), anchor + dir * (radius + 6.0));
			painter.setPen(QPen(accent, 1.6, Qt::SolidLine, Qt::RoundCap));
			painter.drawLine(anchor + dir * (radius + 2.0), anchor + dir * (radius + 6.0));
		}
	} else {
		// Dashed reticle when hovering over empty space.
		const double radius = 9.0;
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(halo, 3.2, Qt::DashLine));
		painter.drawEllipse(anchor, radius, radius);
		painter.setPen(QPen(accent, 1.6, Qt::DashLine));
		painter.drawEllipse(anchor, radius, radius);
	}

	// Clamped label pill beside the drop reticle.
	const QString name = dropPayloadLabel(m_dropPayload);
	QString pillText;
	if (textureDrop) {
		pillText = m_dropSurfaceValid
			? tr("Paint %1").arg(name)
			: tr("%1 · no surface").arg(name);
	} else {
		const QString coords = localeNumberList({m_dropWorldPoint.x, m_dropWorldPoint.y, m_dropWorldPoint.z}, 8);
		pillText = m_dropSurfaceValid
			? tr("%1 · %2").arg(name, coords)
			: tr("%1 · %2 (space)").arg(name, coords);
	}

	const QFont pillFont = viewportHudFont(font());
	painter.setFont(pillFont);
	const QFontMetricsF metrics(pillFont);
	const QSizeF textSize(metrics.horizontalAdvance(pillText) + 14.0, metrics.height() + 8.0);
	const auto hud = hudLayout();
	double topLimit = 8.0;
	for (const QRectF& hbox : {hud.leading.bounds, hud.trailing.bounds}) {
		if (!hbox.isEmpty()) {
			topLimit = std::max(topLimit, hbox.bottom() + 6.0);
		}
	}
	const QRectF area = QRectF(rect()).adjusted(8.0, topLimit, -8.0, -8.0);
	QPointF topLeft(anchor.x() + 18.0, anchor.y() - textSize.height() - 12.0);
	if (topLeft.x() + textSize.width() > area.right()) {
		topLeft.setX(anchor.x() - textSize.width() - 18.0);
	}
	if (topLeft.y() < area.top()) {
		topLeft.setY(anchor.y() + 18.0);
	}
	topLeft.setX(std::clamp(topLeft.x(), area.left(), std::max(area.left(), area.right() - textSize.width())));
	topLeft.setY(std::clamp(topLeft.y(), area.top(), std::max(area.top(), area.bottom() - textSize.height())));
	const QRectF pillRect(topLeft, textSize);

	QColor pillFill = palette.background;
	pillFill.setAlpha(m_highContrast ? 245 : 225);
	painter.setBrush(pillFill);
	painter.setPen(QPen(accent, m_highContrast ? 2.0 : 1.2));
	painter.drawRoundedRect(pillRect, 4.0, 4.0);
	painter.setPen(palette.text);
	painter.drawText(pillRect, Qt::AlignCenter, pillText);

	painter.restore();
}

} // namespace slopstudio
