#include "app/model_viewport.h"
#include "core/model_collision.h"
#include "core/model_collision_hull.h"
#include <QPainter>
#include <cmath>

namespace slopstudio
{
void ModelViewport::setShowCollision(bool show)
{
	if (m_showCollision == show)
	{
		return;
	}
	finishEditTransform(false);
	m_showCollision = show;
	invalidateRaster();
	setAccessibleDescription(accessibleSummary());
	update();
}
void ModelViewport::setEditCollision(const QString &name)
{
	const auto valid = findModelCollisionBox(m_mesh, name) ? name : QString();
	if (m_editCollision == valid)
	{
		return;
	}
	finishEditTransform(false);
	m_editCollision = valid;
	if (!valid.isEmpty())
	{
		m_editJoint.clear();
		m_editTag.clear();
		m_editVertices.clear();
		m_editSurfaces.clear();
		invalidateVertexOverlay();
	}
	setAccessibleDescription(accessibleSummary());
	update();
}
void ModelViewport::setCollisionPicking(bool enabled)
{
	if (m_collisionPicking == enabled)
	{
		return;
	}
	finishEditTransform(false);
	m_collisionPicking = enabled;
	if (enabled)
	{
		setShowCollision(true);
	}
	setAccessibleDescription(accessibleSummary());
	update();
}
bool ModelViewport::collisionPose(const QString &name, ModelCollisionBox *result) const
{
	const auto box = findModelCollisionBox(m_mesh, name);
	if (!box || !result)
	{
		return false;
	}
	ModelCollisionBox pose;
	if (!sampleModelCollisionBox(*box, m_frame, m_blendFrame, m_frameBlend, &pose))
		return false;
	if ((m_editMoveActive || m_mirroredJointPreview) && name == m_editCollision)
	{
		return transformModelCollisionBox(pose, m_editTransform, result);
	}
	*result = std::move(pose);
	return true;
}
QString ModelViewport::collisionAt(const QPointF &point, double tolerance) const
{
	if (!m_collisionPicking || !m_showCollision || m_raster.image.isNull() || !std::isfinite(point.x()) || !std::isfinite(point.y()) ||
		!std::isfinite(tolerance) || tolerance <= 0 || tolerance > 64 || !QRectF(rect()).contains(point) || isRendering() ||
		m_editMoveActive)
	{
		return {};
	}
	QString result;
	double nearest = tolerance * tolerance;
	const double sx = double(width()) / std::max(1, m_rasterLogicalSize.width());
	const double sy = double(height()) / std::max(1, m_rasterLogicalSize.height());
	for (const auto &box : m_rasterCollision)
	{
		for (const auto &raw : box.edges)
		{
			const QLineF line({raw.x1() * sx, raw.y1() * sy}, {raw.x2() * sx, raw.y2() * sy});
			const auto delta = line.p2() - line.p1();
			const auto length = QPointF::dotProduct(delta, delta);
			const auto t = length > 1e-12 ? std::clamp(QPointF::dotProduct(point - line.p1(), delta) / length, 0.0, 1.0) : 0;
			const auto offset = point - (line.p1() + delta * t);
			const auto distance = QPointF::dotProduct(offset, offset);
			if (distance < nearest || (distance == nearest && box.name == m_editCollision))
			{
				nearest = distance;
				result = box.name;
			}
		}
	}
	return result;
}
QVector<ModelViewport::CollisionOverlay> ModelViewport::projectCollisionOverlays() const
{
	QVector<CollisionOverlay> result;
	if (!m_showCollision)
	{
		return result;
	}
	for (const auto &box : m_mesh.collisionBoxes)
	{
		if (result.size() >= modelCollisionBoxLimit)
		{
			break;
		}
		ModelCollisionBox pose;
		if (!sampleModelCollisionBox(box, m_frame, m_blendFrame, m_frameBlend, &pose))
		{
			continue;
		}
		if ((m_editMoveActive || m_mirroredJointPreview) && box.name == m_editCollision)
		{
			ModelCollisionBox transformed;
			if (!transformModelCollisionBox(pose, m_editTransform, &transformed))
			{
				continue;
			}
			pose = std::move(transformed);
		}
		CollisionOverlay projected;
		projected.name = box.name;
		// Box edges, or a convex hull's edges (core/model_collision_hull.h).
		for (const auto &edge : modelCollisionEdges(pose))
		{
			QPointF a, b;
			if (projectSegment(edge.first, edge.second, &a, &b))
			{
				projected.edges << QLineF(a, b);
			}
		}
		result << projected;
	}
	return result;
}
QVector<QLineF> ModelViewport::collisionScreenEdges(const QString &name) const
{
	if (!m_showCollision || m_raster.image.isNull())
	{
		return {};
	}
	for (const auto &box : m_rasterCollision)
	{
		if (box.name != name)
		{
			continue;
		}
		auto lines = box.edges;
		const double sx = double(width()) / std::max(1, m_rasterLogicalSize.width());
		const double sy = double(height()) / std::max(1, m_rasterLogicalSize.height());
		for (auto &line : lines)
		{
			line = {{line.x1() * sx, line.y1() * sy}, {line.x2() * sx, line.y2() * sy}};
		}
		return lines;
	}
	return {};
}
void ModelViewport::paintCollisionOverlays(QPainter &painter) const
{
	if (!m_showCollision || m_raster.image.isNull())
	{
		return;
	}
	painter.save();
	painter.setClipRect(rect());
	painter.setRenderHint(QPainter::Antialiasing, true);
	const double sx = double(width()) / std::max(1, m_rasterLogicalSize.width());
	const double sy = double(height()) / std::max(1, m_rasterLogicalSize.height());
	QVector<QLineF> lines;
	for (const auto &box : m_rasterCollision)
	{
		lines.clear();
		lines.reserve(box.edges.size());
		for (const auto &raw : box.edges)
		{
			lines << QLineF({raw.x1() * sx, raw.y1() * sy}, {raw.x2() * sx, raw.y2() * sy});
		}
		if (lines.isEmpty())
		{
			continue;
		}
		const bool selected = box.name == m_editCollision;
		const auto style = selected ? Qt::SolidLine : Qt::DashLine;
		const auto colour = selected ? QColor(255, 225, 100) : QColor(100, 245, 230);
		for (int pass = 0; pass < 2; ++pass)
		{
			painter.setPen(QPen(pass == 0 ? QColor(Qt::black) : colour, pass == 0 ? (selected ? 5 : 4) : (selected ? 3 : 1.5), style));
			painter.drawLines(lines);
		}
	}
	painter.restore();
}
} // namespace slopstudio
