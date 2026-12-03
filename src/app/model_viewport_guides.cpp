#include "app/model_viewport.h"
#include "app/model_viewport_p.h"
#include "app/studio_theme.h"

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

void ModelViewport::setHealthHighlightGuides(const QVector<GuideLines>& guides)
{
	if (guides.isEmpty() && m_healthGuides.isEmpty()) {
		return;
	}
	m_healthGuides = guides;
	update();
}

void ModelViewport::paintGuideLines(QPainter& painter, const Palette& palette)
{
	m_guideSegmentsPainted = 0;
	if (m_guideLines.isEmpty() && m_healthGuides.isEmpty()) {
		return;
	}
	const QRectF view(rect());
	const StudioThemeTokens& theme = currentStudioTheme();
	const QColor defaultColour = m_highContrast ? (theme.light ? theme.colors.accent : theme.colors.warning) : QColor(255, 214, 120);
	QColor halo = palette.background;
	halo.setAlpha(m_highContrast ? 255 : 150);
	const double width = m_highContrast ? 2.4 : 1.4;
	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setBrush(Qt::NoBrush);
	const auto drawSet = [&](const QVector<GuideLines>& set, bool countSegments) {
		for (const GuideLines& guide : set) {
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
			QColor colour = defaultColour;
			if (guide.color.isValid()) {
				colour = m_highContrast ? (theme.light ? guide.color.darker(145) : guide.color.lighter(130)) : guide.color;
			}
			painter.setPen(QPen(halo, width + 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			painter.drawLines(lines);
			painter.setPen(QPen(colour, width, guide.dashed ? Qt::DashLine : Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
			painter.drawLines(lines);
			if (countSegments) {
				m_guideSegmentsPainted += static_cast<int>(lines.size());
			}
		}
	};
	drawSet(m_guideLines, true);
	drawSet(m_healthGuides, false);
	painter.restore();
}

} // namespace slopstudio
