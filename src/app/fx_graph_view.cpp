#include "app/fx_graph_view.h"

#include "app/studio_theme.h"

#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace slopstudio {

namespace {

constexpr double kMinZoom = 0.25;
constexpr double kMaxZoom = 2.4;

QColor portColor(FxGraphPortType type, const StudioThemeColors& c)
{
	switch (type) {
	case FxGraphPortType::Stage:
		return c.accent;
	case FxGraphPortType::Appearance:
		return c.info;
	case FxGraphPortType::Emission:
		return c.warning;
	case FxGraphPortType::Motion:
		return QColor(178, 122, 232);
	case FxGraphPortType::Curve:
		return c.accentHover;
	case FxGraphPortType::Color:
		return c.success;
	case FxGraphPortType::Event:
		return c.danger;
	case FxGraphPortType::Scalar:
		return c.textMuted;
	}
	return c.text;
}

QColor nodeHeaderColor(const FxGraphNode& node, const StudioThemeColors& c)
{
	if (node.kind == QStringLiteral("output")) {
		return c.accent;
	}
	if (node.kind == QStringLiteral("stage")) {
		switch (node.stageKind) {
		case FxStageKind::Light:
		case FxStageKind::ScreenFlash:
			return c.warning;
		case FxStageKind::Line:
		case FxStageKind::Trail:
		case FxStageKind::Electricity:
		case FxStageKind::Cylinder:
			return c.info;
		case FxStageKind::Decal:
			return c.success;
		case FxStageKind::Model:
			return QColor(178, 122, 232);
		case FxStageKind::Sound:
		case FxStageKind::CameraShake:
		case FxStageKind::SubEffect:
			return c.textMuted;
		default:
			return c.accent;
		}
	}
	if (node.kind == QStringLiteral("appearance")) {
		return c.info;
	}
	if (node.kind == QStringLiteral("emission")) {
		return c.warning;
	}
	if (node.kind == QStringLiteral("motion")) {
		return QColor(178, 122, 232);
	}
	if (node.kind == QStringLiteral("size")) {
		return c.accentHover;
	}
	if (node.kind == QStringLiteral("color")) {
		return c.success;
	}
	return c.textMuted;
}

// Distinct port shapes ensure port types are never conveyed by colour alone.
void drawPortGlyph(QPainter& p, const QPointF& center, FxGraphPortType type, const QColor& color, const QColor& bg)
{
	const double r = 4.5;
	p.setPen(QPen(color, 1.5));
	p.setBrush(color);
	switch (type) {
	case FxGraphPortType::Stage:
		p.setBrush(bg);
		p.drawRoundedRect(QRectF(center.x() - r, center.y() - r, r * 2, r * 2), 2, 2);
		break;
	case FxGraphPortType::Appearance:
		p.drawEllipse(center, r, r);
		break;
	case FxGraphPortType::Emission: {
		const QPolygonF diamond {{center.x(), center.y() - r - 1}, {center.x() + r + 1, center.y()}, {center.x(), center.y() + r + 1},
			{center.x() - r - 1, center.y()}};
		p.drawPolygon(diamond);
		break;
	}
	case FxGraphPortType::Motion: {
		const QPolygonF tri {{center.x() - r, center.y() - r}, {center.x() + r + 1, center.y()}, {center.x() - r, center.y() + r}};
		p.drawPolygon(tri);
		break;
	}
	case FxGraphPortType::Curve: {
		QPolygonF hex;
		for (int i = 0; i < 6; ++i) {
			const double a = i * std::numbers::pi / 3.0;
			hex << center + QPointF(std::cos(a) * (r + 0.8), std::sin(a) * (r + 0.8));
		}
		p.drawPolygon(hex);
		break;
	}
	case FxGraphPortType::Color:
		p.drawRect(QRectF(center.x() - r, center.y() - r, r * 2, r * 2));
		break;
	case FxGraphPortType::Event:
	case FxGraphPortType::Scalar:
		p.setBrush(bg);
		p.drawEllipse(center, r - 0.5, r - 0.5);
		break;
	}
}

void drawInlineVisualPreview(QPainter& p, const FxGraphNode& node, const QRectF& box, const QHash<QString, QImage>& thumbs,
	const StudioThemeColors& colors)
{
	p.save();
	p.setPen(QPen(colors.border, 1.0));
	p.setBrush(QColor(18, 20, 26));
	p.drawRoundedRect(box, 4, 4);

	if (node.hasCurvePreview) {
		const QRectF inner = box.adjusted(5, 4, -5, -4);
		p.setPen(QPen(QColor(255, 255, 255, 28), 0.75));
		p.drawLine(QPointF(inner.left(), inner.center().y()), QPointF(inner.right(), inner.center().y()));

		const double hi = std::max(0.01, std::max(std::abs(node.previewCurveStart), std::abs(node.previewCurveEnd)));
		QPainterPath path;
		constexpr int kSamples = 28;
		for (int i = 0; i <= kSamples; ++i) {
			const double t = static_cast<double>(i) / static_cast<double>(kSamples);
			const double ct = evaluateFxCurve(node.previewCurve, t);
			const double val = std::max(0.0, node.previewCurveStart + (node.previewCurveEnd - node.previewCurveStart) * ct);
			const double norm = std::clamp(val / hi, 0.0, 1.0);
			const QPointF pt(inner.left() + t * inner.width(), inner.bottom() - norm * inner.height());
			if (i == 0) {
				path.moveTo(pt);
			} else {
				path.lineTo(pt);
			}
		}
		QPainterPath fillPath = path;
		fillPath.lineTo(inner.bottomRight());
		fillPath.lineTo(inner.bottomLeft());
		fillPath.closeSubpath();
		QColor fillCol = colors.accent;
		fillCol.setAlpha(48);
		p.setPen(Qt::NoPen);
		p.setBrush(fillCol);
		p.drawPath(fillPath);

		p.setPen(QPen(colors.accent, 1.8));
		p.setBrush(Qt::NoBrush);
		p.drawPath(path);
	} else if (node.hasColorPreview) {
		const QRectF inner = box.adjusted(3, 3, -3, -3);
		// Subtle checkerboard behind transparent end of gradient.
		const int cell = 6;
		p.setClipRect(inner);
		for (int y = static_cast<int>(inner.top()); y < static_cast<int>(inner.bottom()); y += cell) {
			for (int x = static_cast<int>(inner.left()); x < static_cast<int>(inner.right()); x += cell) {
				const bool even = (((x / cell) + (y / cell)) & 1) == 0;
				p.fillRect(QRectF(x, y, cell, cell), even ? QColor(58, 62, 70) : QColor(36, 39, 46));
			}
		}
		QLinearGradient grad(inner.topLeft(), inner.topRight());
		grad.setColorAt(0.0, node.previewStartColor);
		grad.setColorAt(1.0, node.previewEndColor);
		p.fillRect(inner, grad);
	} else if (node.hasTimingBar) {
		const QRectF track = box.adjusted(6, box.height() * 0.34, -6, -box.height() * 0.34);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(46, 50, 58));
		p.drawRoundedRect(track, 3, 3);
		const double x0 = track.left() + node.timingStartFraction * track.width();
		const double x1 = std::max(x0 + 8.0, track.left() + node.timingEndFraction * track.width());
		p.setBrush(nodeHeaderColor(node, colors));
		p.drawRoundedRect(QRectF(x0, track.top(), std::min(x1, track.right()) - x0, track.height()), 3, 3);
	} else if (!node.materialReference.isEmpty()) {
		const QImage img = thumbs.value(node.materialReference.trimmed().toLower());
		const QRectF inner = box.adjusted(3, 3, -3, -3);
		if (!img.isNull()) {
			const QRectF sq(inner.left(), inner.top(), inner.height(), inner.height());
			p.drawImage(sq, img);
			p.setPen(colors.textMuted);
			QFont f = p.font();
			f.setPointSizeF(std::max(7.5, f.pointSizeF() * 0.85));
			p.setFont(f);
			const QRectF labelRect(sq.right() + 6, inner.top(), inner.width() - sq.width() - 8, inner.height());
			p.drawText(labelRect, Qt::AlignVCenter | Qt::AlignLeft,
				p.fontMetrics().elidedText(node.materialReference, Qt::ElideMiddle, static_cast<int>(labelRect.width())));
		} else {
			// Procedural glow swatch when no package texture is bound.
			const QRectF sq(inner.left(), inner.top(), inner.height(), inner.height());
			QRadialGradient rg(sq.center(), sq.width() * 0.48);
			rg.setColorAt(0.0, QColor(255, 210, 110, 230));
			rg.setColorAt(0.6, QColor(232, 132, 26, 135));
			rg.setColorAt(1.0, QColor(20, 22, 28, 0));
			p.setPen(Qt::NoPen);
			p.setBrush(rg);
			p.drawRect(sq);
			p.setPen(colors.textMuted);
			QFont f = p.font();
			f.setPointSizeF(std::max(7.5, f.pointSizeF() * 0.85));
			p.setFont(f);
			const QRectF labelRect(sq.right() + 6, inner.top(), inner.width() - sq.width() - 8, inner.height());
			p.drawText(labelRect, Qt::AlignVCenter | Qt::AlignLeft,
				p.fontMetrics().elidedText(FxGraphView::tr("Procedural · %1").arg(node.materialReference), Qt::ElideMiddle, static_cast<int>(labelRect.width())));
		}
	}
	p.restore();
}

} // namespace

FxGraphView::FxGraphView(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("fxGraphView"));
	setAccessibleName(tr("Effects node graph"));
	setAccessibleDescription(tr("Visual node graph of stages, appearance, emission, motion, curves and colour ramps. Use arrow keys to move between nodes, Enter to edit properties, or right-click to add or edit stages."));
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setMinimumSize(240, 160);
}

void FxGraphView::setGraph(const FxGraph& graph, const QString& layoutKey, const QVector<FxGraphIdMove>& idMoves)
{
	const QString prevSelected = selectedNode();
	const bool sameKey = (layoutKey == m_layoutKey && !layoutKey.isEmpty());
	if (!sameKey) {
		m_moved.clear();
		m_layoutKey = layoutKey;
		m_fitPending = true;
	} else if (!idMoves.isEmpty()) {
		QHash<QString, QPointF> remapped;
		for (auto it = m_moved.cbegin(); it != m_moved.cend(); ++it) {
			const QString nextId = remapFxGraphId(it.key(), idMoves);
			if (!nextId.isEmpty()) {
				remapped.insert(nextId, it.value());
			}
		}
		m_moved = std::move(remapped);
	}

	m_graph = graph;
	m_message.clear();
	rebuildIndex();

	QString wanted = idMoves.isEmpty() ? prevSelected : remapFxGraphId(prevSelected, idMoves);
	if (wanted.isEmpty() || indexOf(wanted) < 0) {
		wanted = indexOf(QStringLiteral("stage/0")) >= 0 ? QStringLiteral("stage/0") : QStringLiteral("output");
	}
	m_selected = indexOf(wanted);
	if (m_fitPending && isVisible() && width() > 40 && height() > 40) {
		fitToView();
		m_fitPending = false;
	}
	update();
}

void FxGraphView::clearGraph(const QString& message)
{
	m_graph = FxGraph();
	m_indexById.clear();
	m_linksIn.clear();
	m_linksOut.clear();
	m_moved.clear();
	m_layoutKey.clear();
	m_message = message;
	m_selected = -1;
	m_hover = -1;
	update();
}

void FxGraphView::setThumbnails(const QHash<QString, QImage>& thumbnails)
{
	m_thumbnails = thumbnails;
	update();
}

void FxGraphView::setReadOnly(bool readOnly)
{
	m_readOnly = readOnly;
	update();
}

void FxGraphView::setSoloStage(int stageIndex)
{
	if (m_soloStage == stageIndex) {
		return;
	}
	m_soloStage = stageIndex;
	update();
}

QString FxGraphView::selectedNode() const
{
	return (m_selected >= 0 && m_selected < m_graph.nodes.size()) ? m_graph.nodes.at(m_selected).id : QString();
}

void FxGraphView::selectNode(const QString& nodeId)
{
	int idx = indexOf(nodeId);
	if (idx < 0 && !nodeId.isEmpty()) {
		const qsizetype slash = nodeId.lastIndexOf(QLatin1Char('/'));
		if (slash > 0) {
			idx = indexOf(nodeId.left(slash));
		}
	}
	if (idx < 0 && !m_graph.nodes.isEmpty()) {
		idx = indexOf(QStringLiteral("output"));
	}
	selectIndex(idx);
}

void FxGraphView::selectIndex(int index)
{
	if (index < -1 || index >= m_graph.nodes.size()) {
		index = -1;
	}
	if (m_selected == index) {
		return;
	}
	m_selected = index;
	if (m_selected >= 0) {
		ensureVisible(m_selected);
	}
	update();
	Q_EMIT selectionChanged(selectedNode());
}

void FxGraphView::fitToView()
{
	const QRectF bounds = contentsRect();
	if (bounds.isEmpty() || width() <= 20 || height() <= 20) {
		m_fitPending = true;
		return;
	}
	const double margin = 36.0;
	const double zx = (width() - margin * 2.0) / std::max(1.0, bounds.width());
	const double zy = (height() - margin * 2.0) / std::max(1.0, bounds.height());
	m_zoom = std::clamp(std::min(zx, zy), 0.55, 1.15);
	const QPointF center = bounds.center();
	m_pan = QPointF(width() * 0.5, height() * 0.5) - center * m_zoom;
	m_fitPending = false;
	update();
}

void FxGraphView::showWholeGraph()
{
	const QRectF bounds = contentsRect();
	if (bounds.isEmpty() || width() <= 20 || height() <= 20) {
		return;
	}
	const double margin = 28.0;
	const double zx = (width() - margin * 2.0) / std::max(1.0, bounds.width());
	const double zy = (height() - margin * 2.0) / std::max(1.0, bounds.height());
	m_zoom = std::clamp(std::min(zx, zy), kMinZoom, 1.2);
	m_pan = QPointF(width() * 0.5, height() * 0.5) - bounds.center() * m_zoom;
	update();
}

void FxGraphView::resetLayout()
{
	m_moved.clear();
	fitToView();
}

void FxGraphView::zoomBy(double factor)
{
	setZoomAround(m_zoom * factor, QPointF(width() * 0.5, height() * 0.5));
}

void FxGraphView::rebuildIndex()
{
	m_indexById.clear();
	m_linksIn.assign(m_graph.nodes.size(), {});
	m_linksOut.assign(m_graph.nodes.size(), {});
	for (int i = 0; i < m_graph.nodes.size(); ++i) {
		m_indexById.insert(m_graph.nodes.at(i).id, i);
	}
	for (int i = 0; i < m_graph.links.size(); ++i) {
		const FxGraphLink& l = m_graph.links.at(i);
		const int from = indexOf(l.fromNode);
		const int to = indexOf(l.toNode);
		if (from >= 0 && to >= 0) {
			m_linksOut[from].push_back(i);
			m_linksIn[to].push_back(i);
		}
	}
}

QPointF FxGraphView::nodePosition(int index) const
{
	const FxGraphNode& n = m_graph.nodes.at(index);
	return m_moved.value(n.id, n.position);
}

QRectF FxGraphView::sceneRect(int index) const
{
	return QRectF(nodePosition(index), fxGraphNodeSize(m_graph.nodes.at(index)));
}

QPointF FxGraphView::portPoint(int index, int port, bool output) const
{
	const FxGraphNode& n = m_graph.nodes.at(index);
	const QRectF r = sceneRect(index);
	double y = r.top() + kFxGraphHeader + kFxGraphPadding;
	if (!n.subtitle.isEmpty()) {
		y += kFxGraphSubtitle;
	}
	y += (port + 0.5) * kFxGraphPortRow;
	return {output ? r.right() : r.left(), y};
}

int FxGraphView::portIndex(int node, const QString& portId, bool output) const
{
	const auto& list = output ? m_graph.nodes.at(node).outputs : m_graph.nodes.at(node).inputs;
	for (int i = 0; i < list.size(); ++i) {
		if (list.at(i).id == portId) {
			return i;
		}
	}
	return 0;
}

QPointF FxGraphView::toWidget(const QPointF& scene) const
{
	return scene * m_zoom + m_pan;
}

QPointF FxGraphView::toScene(const QPointF& widget) const
{
	return (widget - m_pan) / std::max(0.01, m_zoom);
}

int FxGraphView::nodeAt(const QPointF& widget) const
{
	const QPointF sc = toScene(widget);
	for (int i = static_cast<int>(m_graph.nodes.size()) - 1; i >= 0; --i) {
		if (sceneRect(i).contains(sc)) {
			return i;
		}
	}
	return -1;
}

QRectF FxGraphView::contentsRect() const
{
	if (m_graph.nodes.isEmpty()) {
		return {};
	}
	QRectF bounds = sceneRect(0);
	for (int i = 1; i < m_graph.nodes.size(); ++i) {
		bounds = bounds.united(sceneRect(i));
	}
	return bounds;
}

void FxGraphView::setZoomAround(double zoom, const QPointF& anchor)
{
	const double clamped = std::clamp(zoom, kMinZoom, kMaxZoom);
	const QPointF sceneBefore = toScene(anchor);
	m_zoom = clamped;
	m_pan = anchor - sceneBefore * m_zoom;
	update();
}

void FxGraphView::ensureVisible(int index)
{
	if (index < 0 || index >= m_graph.nodes.size()) {
		return;
	}
	const QRectF wr(toWidget(sceneRect(index).topLeft()), sceneRect(index).size() * m_zoom);
	const QRectF vp = rect().adjusted(20, 20, -20, -20);
	if (vp.contains(wr)) {
		return;
	}
	m_pan += vp.center() - wr.center();
	update();
}

void FxGraphView::paintEvent(QPaintEvent*)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	const StudioThemeColors& colors = currentStudioTheme().colors;
	p.fillRect(rect(), colors.surface);

	// Subtle dot/line blueprint grid background.
	const double step = 28.0 * m_zoom;
	if (step >= 10.0) {
		p.setPen(QPen(QColor(255, 255, 255, 16), 1.0));
		const double startX = std::fmod(m_pan.x(), step);
		const double startY = std::fmod(m_pan.y(), step);
		for (double x = startX; x < width(); x += step) {
			p.drawLine(QPointF(x, 0), QPointF(x, height()));
		}
		for (double y = startY; y < height(); y += step) {
			p.drawLine(QPointF(0, y), QPointF(width(), y));
		}
	}

	if (m_graph.nodes.isEmpty()) {
		p.setPen(colors.textMuted);
		p.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap,
			m_message.isEmpty() ? tr("Select an effect or add a stage to edit its node graph.") : m_message);
		return;
	}

	p.save();
	p.translate(m_pan);
	p.scale(m_zoom, m_zoom);

	// 1. Draw cubic Bézier wires between ports.
	for (const FxGraphLink& link : m_graph.links) {
		const int fromIdx = indexOf(link.fromNode);
		const int toIdx = indexOf(link.toNode);
		if (fromIdx < 0 || toIdx < 0) {
			continue;
		}
		const int fp = portIndex(fromIdx, link.fromPort, true);
		const int tp = portIndex(toIdx, link.toPort, false);
		const QPointF a = portPoint(fromIdx, fp, true);
		const QPointF b = portPoint(toIdx, tp, false);
		const double dx = std::max(44.0, std::abs(b.x() - a.x()) * 0.45);
		QPainterPath path(a);
		path.cubicTo(QPointF(a.x() + dx, a.y()), QPointF(b.x() - dx, b.y()), b);

		const FxGraphPortType ptype = fp < m_graph.nodes.at(fromIdx).outputs.size()
			? m_graph.nodes.at(fromIdx).outputs.at(fp).type
			: FxGraphPortType::Scalar;
		QColor wireCol = portColor(ptype, colors);
		const bool highlighted = (fromIdx == m_selected || toIdx == m_selected);
		const bool dimmed = m_graph.nodes.at(fromIdx).inactive || m_graph.nodes.at(toIdx).inactive;
		wireCol.setAlpha(dimmed ? 80 : (highlighted ? 255 : 175));
		p.setPen(QPen(wireCol, highlighted ? 2.6 : 1.75));
		p.setBrush(Qt::NoBrush);
		p.drawPath(path);
	}

	// 2. Draw nodes.
	QFont titleFont = font();
	titleFont.setPixelSize(12);
	titleFont.setWeight(QFont::DemiBold);
	QFont subFont = font();
	subFont.setPixelSize(10);
	QFont portFont = font();
	portFont.setPixelSize(10);

	for (int i = 0; i < m_graph.nodes.size(); ++i) {
		const FxGraphNode& n = m_graph.nodes.at(i);
		const QRectF r = sceneRect(i);
		const bool selected = (i == m_selected);
		const bool hovered = (i == m_hover);
		const bool soloed = (m_soloStage >= 0 && n.stageIndex == m_soloStage && n.kind == QStringLiteral("stage"));
		const QColor accent = nodeHeaderColor(n, colors);

		p.save();
		if (n.inactive) {
			p.setOpacity(0.55);
		}

		// Drop shadow.
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 75));
		p.drawRoundedRect(r.translated(2.0, 3.0), 8, 8);

		// Card body.
		p.setBrush(colors.panelRaised);
		p.setPen(QPen(selected ? colors.accent : (hovered ? colors.textMuted : colors.border), selected ? 2.2 : 1.1));
		p.drawRoundedRect(r, 8, 8);

		// Coloured header strip.
		QPainterPath hdrPath;
		const QRectF hdrRect(r.left(), r.top(), r.width(), kFxGraphHeader);
		hdrPath.addRoundedRect(hdrRect, 8, 8);
		QPainterPath clipBottom;
		clipBottom.addRect(QRectF(r.left(), r.top() + kFxGraphHeader - 8, r.width(), 8));
		hdrPath = hdrPath.united(clipBottom);
		QColor hdrFill = accent;
		hdrFill.setAlpha(selected ? 225 : 175);
		p.setPen(Qt::NoPen);
		p.setBrush(hdrFill);
		p.drawPath(hdrPath);

		// Header title text.
		p.setFont(titleFont);
		p.setPen(QColor(18, 20, 24));
		QString title = n.title;
		if (soloed) {
			title += tr(" [SOLO]");
		} else if (n.inactive && n.kind == QStringLiteral("stage")) {
			title += tr(" [OFF]");
		}
		p.drawText(hdrRect.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft,
			p.fontMetrics().elidedText(title, Qt::ElideRight, static_cast<int>(hdrRect.width() - 20)));

		double y = r.top() + kFxGraphHeader + kFxGraphPadding;
		if (!n.subtitle.isEmpty()) {
			p.setFont(subFont);
			p.setPen(colors.textMuted);
			const QRectF subRect(r.left() + 10, y, r.width() - 20, kFxGraphSubtitle);
			p.drawText(subRect, Qt::AlignVCenter | Qt::AlignLeft,
				p.fontMetrics().elidedText(n.subtitle, Qt::ElideMiddle, static_cast<int>(subRect.width())));
			y += kFxGraphSubtitle;
		}

		// Ports.
		p.setFont(portFont);
		const int rows = std::max(static_cast<int>(n.inputs.size()), static_cast<int>(n.outputs.size()));
		for (int row = 0; row < rows; ++row) {
			const double py = y + (row + 0.5) * kFxGraphPortRow;
			if (row < n.inputs.size()) {
				const FxGraphPort& inP = n.inputs.at(row);
				drawPortGlyph(p, QPointF(r.left(), py), inP.type, portColor(inP.type, colors), colors.panelRaised);
				p.setPen(colors.text);
				p.drawText(QRectF(r.left() + 10, y + row * kFxGraphPortRow, r.width() * 0.52, kFxGraphPortRow),
					Qt::AlignVCenter | Qt::AlignLeft, inP.label);
			}
			if (row < n.outputs.size()) {
				const FxGraphPort& outP = n.outputs.at(row);
				drawPortGlyph(p, QPointF(r.right(), py), outP.type, portColor(outP.type, colors), colors.panelRaised);
				p.setPen(colors.text);
				p.drawText(QRectF(r.left() + r.width() * 0.45, y + row * kFxGraphPortRow, r.width() * 0.55 - 10, kFxGraphPortRow),
					Qt::AlignVCenter | Qt::AlignRight, outP.label);
			}
		}
		y += std::max(1, rows) * kFxGraphPortRow;

		// Optional inline visual preview inside node.
		if (n.hasCurvePreview || n.hasColorPreview || n.hasTimingBar || !n.materialReference.isEmpty()) {
			const QRectF visBox(r.left() + 10, y + 2, r.width() - 20, kFxGraphVisualPreview);
			drawInlineVisualPreview(p, n, visBox, m_thumbnails, colors);
		}
		p.restore();
	}
	p.restore();

	// Subtle zoom readout pill at bottom-right.
	QFont badgeFont = font();
	badgeFont.setPointSizeF(std::max(8.0, badgeFont.pointSizeF() * 0.88));
	p.setFont(badgeFont);
	const QString zoomText = tr("%1% · Right-click to add stage").arg(static_cast<int>(std::lround(m_zoom * 100.0)));
	const QRect badgeRect(width() - p.fontMetrics().horizontalAdvance(zoomText) - 24, height() - p.fontMetrics().height() - 14,
		p.fontMetrics().horizontalAdvance(zoomText) + 14, p.fontMetrics().height() + 6);
	p.setPen(colors.border);
	p.setBrush(QColor(colors.panelRaised.red(), colors.panelRaised.green(), colors.panelRaised.blue(), 215));
	p.drawRoundedRect(badgeRect, 4, 4);
	p.setPen(colors.textMuted);
	p.drawText(badgeRect, Qt::AlignCenter, zoomText);

	if (hasFocus()) {
		p.setPen(QPen(colors.focus, 1.5));
		p.setBrush(Qt::NoBrush);
		p.drawRect(rect().adjusted(1, 1, -2, -2));
	}
}

void FxGraphView::mousePressEvent(QMouseEvent* event)
{
	setFocus(Qt::MouseFocusReason);
	if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && (event->modifiers() & Qt::AltModifier))) {
		m_drag = Drag::Pan;
		m_dragOrigin = event->position();
		m_dragStart = m_pan;
		m_dragMoved = false;
		event->accept();
		return;
	}
	if (event->button() == Qt::LeftButton) {
		const int hit = nodeAt(event->position());
		if (hit >= 0) {
			selectIndex(hit);
			m_drag = Drag::Node;
			m_dragOrigin = event->position();
			m_dragStart = nodePosition(hit);
			m_dragMoved = false;
		} else {
			m_drag = Drag::Pan;
			m_dragOrigin = event->position();
			m_dragStart = m_pan;
			m_dragMoved = false;
		}
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

void FxGraphView::mouseMoveEvent(QMouseEvent* event)
{
	if (m_drag == Drag::Pan) {
		m_pan = m_dragStart + (event->position() - m_dragOrigin);
		m_dragMoved = true;
		update();
		event->accept();
		return;
	}
	if (m_drag == Drag::Node && m_selected >= 0 && m_selected < m_graph.nodes.size()) {
		const QPointF deltaScene = (event->position() - m_dragOrigin) / std::max(0.01, m_zoom);
		m_moved.insert(m_graph.nodes.at(m_selected).id, m_dragStart + deltaScene);
		m_dragMoved = true;
		update();
		event->accept();
		return;
	}
	const int hovered = nodeAt(event->position());
	if (hovered != m_hover) {
		m_hover = hovered;
		update();
	}
}

void FxGraphView::mouseReleaseEvent(QMouseEvent* event)
{
	if (m_drag != Drag::None) {
		m_drag = Drag::None;
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void FxGraphView::mouseDoubleClickEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton) {
		const int hit = nodeAt(event->position());
		if (hit >= 0) {
			selectIndex(hit);
			Q_EMIT nodeActivated(m_graph.nodes.at(hit).id);
		} else {
			fitToView();
		}
		event->accept();
		return;
	}
	QWidget::mouseDoubleClickEvent(event);
}

void FxGraphView::wheelEvent(QWheelEvent* event)
{
	const double steps = event->angleDelta().y() / 120.0;
	if (std::abs(steps) > 1e-4) {
		setZoomAround(m_zoom * std::pow(1.14, steps), event->position());
		event->accept();
		return;
	}
	QWidget::wheelEvent(event);
}

void FxGraphView::moveSelection(int key)
{
	if (m_graph.nodes.isEmpty()) {
		return;
	}
	if (m_selected < 0) {
		selectIndex(0);
		return;
	}
	const QPointF cur = sceneRect(m_selected).center();
	int best = -1;
	double bestScore = 1e18;
	for (int i = 0; i < m_graph.nodes.size(); ++i) {
		if (i == m_selected) {
			continue;
		}
		const QPointF p = sceneRect(i).center() - cur;
		bool match = false;
		double primary = 0.0;
		double secondary = 0.0;
		if (key == Qt::Key_Right && p.x() > 20.0) {
			match = true;
			primary = p.x();
			secondary = std::abs(p.y());
		} else if (key == Qt::Key_Left && p.x() < -20.0) {
			match = true;
			primary = -p.x();
			secondary = std::abs(p.y());
		} else if (key == Qt::Key_Down && p.y() > 12.0) {
			match = true;
			primary = p.y();
			secondary = std::abs(p.x()) * 2.5;
		} else if (key == Qt::Key_Up && p.y() < -12.0) {
			match = true;
			primary = -p.y();
			secondary = std::abs(p.x()) * 2.5;
		}
		if (match) {
			const double score = primary + secondary;
			if (score < bestScore) {
				bestScore = score;
				best = i;
			}
		}
	}
	if (best >= 0) {
		selectIndex(best);
	}
}

void FxGraphView::keyPressEvent(QKeyEvent* event)
{
	switch (event->key()) {
	case Qt::Key_Left:
	case Qt::Key_Right:
	case Qt::Key_Up:
	case Qt::Key_Down:
		moveSelection(event->key());
		event->accept();
		return;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		if (m_selected >= 0) {
			Q_EMIT nodeActivated(m_graph.nodes.at(m_selected).id);
			event->accept();
			return;
		}
		break;
	case Qt::Key_Delete:
		if (!m_readOnly && m_selected >= 0 && m_graph.nodes.at(m_selected).stageIndex >= 0) {
			FxGraphEdit edit;
			edit.kind = FxGraphEditKind::RemoveStage;
			edit.node = QStringLiteral("stage/%1").arg(m_graph.nodes.at(m_selected).stageIndex);
			Q_EMIT editRequested(edit);
			event->accept();
			return;
		}
		break;
	case Qt::Key_F:
		fitToView();
		event->accept();
		return;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		zoomBy(1.18);
		event->accept();
		return;
	case Qt::Key_Minus:
		zoomBy(0.85);
		event->accept();
		return;
	default:
		break;
	}
	QWidget::keyPressEvent(event);
}

void FxGraphView::contextMenuEvent(QContextMenuEvent* event)
{
	const int hit = nodeAt(event->pos());
	if (hit >= 0) {
		selectIndex(hit);
	}
	showContextMenuAt(event->globalPos(), hit);
	event->accept();
}

void FxGraphView::showContextMenuAt(const QPoint& globalPos, int nodeIndex)
{
	QMenu menu(this);
	if (!m_readOnly) {
		QMenu* addMenu = menu.addMenu(tr("Add Stage"));
		QHash<QString, QMenu*> submenus;
		for (const FxGraphStageTemplate& tpl : fxGraphStageTemplates()) {
			QMenu* catMenu = submenus.value(tpl.category);
			if (!catMenu) {
				catMenu = addMenu->addMenu(tpl.category);
				submenus.insert(tpl.category, catMenu);
			}
			QAction* act = catMenu->addAction(tpl.title);
			act->setToolTip(tpl.description);
			connect(act, &QAction::triggered, this, [this, kind = tpl.kind]() {
				FxGraphEdit edit;
				edit.kind = FxGraphEditKind::AddStage;
				edit.stageKind = kind;
				Q_EMIT editRequested(edit);
			});
		}
	}

	if (nodeIndex >= 0 && nodeIndex < m_graph.nodes.size()) {
		const FxGraphNode& n = m_graph.nodes.at(nodeIndex);
		menu.addSeparator();
		if (n.stageIndex >= 0) {
			const QString stageId = QStringLiteral("stage/%1").arg(n.stageIndex);
			QAction* soloAct = menu.addAction(m_soloStage == n.stageIndex ? tr("Clear Solo Stage") : tr("Solo This Stage in 3D"));
			connect(soloAct, &QAction::triggered, this, [this, idx = n.stageIndex]() {
				Q_EMIT soloStageRequested(m_soloStage == idx ? -1 : idx);
			});
			if (!m_readOnly) {
				QAction* toggleAct = menu.addAction(n.inactive ? tr("Enable Stage") : tr("Disable Stage"));
				connect(toggleAct, &QAction::triggered, this, [this, stageId]() {
					FxGraphEdit e;
					e.kind = FxGraphEditKind::ToggleStageEnabled;
					e.node = stageId;
					Q_EMIT editRequested(e);
				});
				QAction* dupAct = menu.addAction(tr("Duplicate Stage"));
				connect(dupAct, &QAction::triggered, this, [this, stageId]() {
					FxGraphEdit e;
					e.kind = FxGraphEditKind::DuplicateStage;
					e.node = stageId;
					Q_EMIT editRequested(e);
				});
				QAction* upAct = menu.addAction(tr("Move Stage Earlier"));
				connect(upAct, &QAction::triggered, this, [this, stageId]() {
					FxGraphEdit e;
					e.kind = FxGraphEditKind::MoveStage;
					e.node = stageId;
					e.step = -1;
					Q_EMIT editRequested(e);
				});
				QAction* downAct = menu.addAction(tr("Move Stage Later"));
				connect(downAct, &QAction::triggered, this, [this, stageId]() {
					FxGraphEdit e;
					e.kind = FxGraphEditKind::MoveStage;
					e.node = stageId;
					e.step = 1;
					Q_EMIT editRequested(e);
				});
				QAction* delAct = menu.addAction(tr("Remove Stage"));
				connect(delAct, &QAction::triggered, this, [this, stageId]() {
					FxGraphEdit e;
					e.kind = FxGraphEditKind::RemoveStage;
					e.node = stageId;
					Q_EMIT editRequested(e);
				});
			}
		}
		if (!n.materialReference.isEmpty()) {
			QAction* openMat = menu.addAction(tr("Open Material in Materials Studio"));
			connect(openMat, &QAction::triggered, this, [this, ref = n.materialReference]() {
				Q_EMIT openMaterialRequested(ref);
			});
		}
		if (n.line > 0) {
			QAction* jumpLine = menu.addAction(tr("Show in Script (Line %1)").arg(n.line));
			connect(jumpLine, &QAction::triggered, this, [this, line = n.line]() {
				Q_EMIT showTextRequested(line);
			});
		}
	}

	menu.addSeparator();
	connect(menu.addAction(tr("Fit Graph to View")), &QAction::triggered, this, &FxGraphView::fitToView);
	connect(menu.addAction(tr("Show Whole Graph")), &QAction::triggered, this, &FxGraphView::showWholeGraph);
	connect(menu.addAction(tr("Reset Node Positions")), &QAction::triggered, this, &FxGraphView::resetLayout);
	menu.exec(globalPos);
}

void FxGraphView::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	if (m_fitPending && !m_graph.nodes.isEmpty() && width() > 40 && height() > 40) {
		fitToView();
	}
}

void FxGraphView::changeEvent(QEvent* event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::PaletteChange || event->type() == QEvent::FontChange) {
		update();
	}
}

} // namespace slopstudio
