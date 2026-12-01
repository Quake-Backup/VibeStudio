#include "app/model_viewport.h"
#include "app/model_viewport_p.h"

#include <QLineF>
#include <QPainter>
#include <QPen>

#include <cmath>

// Guide lines through the camera: what a page asks the camera to show beside
// the geometry, such as the Levels page's idTech4 light volumes and splines
// (core/level_idtech4.h). Segments are clipped to the near plane, as the
// linked group boxes are (model_viewport_linked_groups.cpp), and drawn over a
// dark band so they stay legible over bright surfaces.
namespace slopstudio {

void ModelViewport::setGuideLines(const QVector<GuideLines>& guides)
{
	if (guides.isEmpty() && m_guideLines.isEmpty()) {
		return;
	}
	m_guideLines = guides;
	update();
}

void ModelViewport::paintGuideLines(QPainter& painter, const Palette& palette)
{
	m_guideSegmentsPainted = 0;
	if (m_guideLines.isEmpty()) {
		return;
	}
	const QRectF view(rect());
	const QColor defaultColour = m_highContrast ? QColor(0xff, 0xd8, 0x00) : QColor(255, 214, 120);
	QColor halo = palette.background;
	halo.setAlpha(m_highContrast ? 255 : 150);
	const double width = m_highContrast ? 2.4 : 1.4;
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setBrush(Qt::NoBrush);
	for (const GuideLines& guide : std::as_const(m_guideLines)) {
		QVector<QLineF> lines;
		lines.reserve(guide.segments.size());
		for (const auto& segment : guide.segments) {
			QPointF a;
			QPointF b;
			if (projectSegment(segment[0], segment[1], &a, &b) && std::isfinite(a.x()) && std::isfinite(a.y()) && std::isfinite(b.x())
				&& std::isfinite(b.y()) && QRectF(a, b).normalized().adjusted(-2, -2, 2, 2).intersects(view)) {
				lines.push_back(QLineF(a, b));
			}
		}
		if (lines.isEmpty()) {
			continue;
		}
		const QColor colour = guide.color.isValid()
			? (m_highContrast ? guide.color.lighter(130) : guide.color)
			: defaultColour;
		painter.setPen(QPen(halo, width + 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		painter.drawLines(lines);
		painter.setPen(QPen(colour, width, guide.dashed ? Qt::DashLine : Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
		painter.drawLines(lines);
		m_guideSegmentsPainted += static_cast<int>(lines.size());
	}
	painter.restore();
}

} // namespace slopstudio
