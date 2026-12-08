#include "app/level_script_graph_view.h"

#include "app/studio_icons.h"
#include "app/studio_theme.h"

#include <QAccessibleWidget>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFocusEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLineF>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QQueue>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace slopstudio {

namespace {

constexpr int kFontPixels = 12;
constexpr double kDetailPixels = 6.5;
constexpr double kOverviewTitlePixels = 9.0;
constexpr double kLegibleZoom = 0.78;

double textZoom()
{
	return std::max(1.0, currentStudioTheme().textScalePercent / 100.0);
}

QString isolated(const QString& text, bool rtl)
{
	if (!rtl || text.isEmpty()) {
		return text;
	}
	for (const QChar ch : text) {
		const QChar::Direction dir = ch.direction();
		if (dir == QChar::DirR || dir == QChar::DirAL) {
			return text;
		}
	}
	return QChar(0x2066) + text + QChar(0x2069);
}

QColor nodeKindColor(LevelScriptGraphNodeKind kind, const StudioThemeColors& colors)
{
	switch (kind) {
	case LevelScriptGraphNodeKind::MapStart: return colors.accent;
	case LevelScriptGraphNodeKind::EntityCaller: return colors.info;
	case LevelScriptGraphNodeKind::AnimHook: return QColor(colors.info.red() / 2 + 24, std::min(255, colors.success.green() + 10), std::min(255, colors.info.blue()));
	case LevelScriptGraphNodeKind::Function: return colors.success;
	case LevelScriptGraphNodeKind::ExternalFunction: return colors.accentHover;
	case LevelScriptGraphNodeKind::MissingFunction: return colors.danger;
	case LevelScriptGraphNodeKind::EntityTarget: return colors.warning;
	case LevelScriptGraphNodeKind::EntityCluster: return colors.warning;
	case LevelScriptGraphNodeKind::MissingEntity: return colors.danger;
	case LevelScriptGraphNodeKind::Variable: return colors.accentHover;
	}
	return colors.text;
}

QColor edgeColor(const LevelScriptGraphEdge& edge, const StudioThemeColors& colors)
{
	if (edge.broken) {
		return colors.danger;
	}
	switch (edge.kind) {
	case LevelScriptGraphEdgeKind::EntityCall: return colors.accent;
	case LevelScriptGraphEdgeKind::AnimCall: return QColor(colors.info.red() / 2 + 24, std::min(255, colors.success.green() + 10), std::min(255, colors.info.blue()));
	case LevelScriptGraphEdgeKind::DirectCall: return colors.success;
	case LevelScriptGraphEdgeKind::ThreadCall: return colors.info;
	case LevelScriptGraphEdgeKind::TriggerEntity: return colors.warning;
	case LevelScriptGraphEdgeKind::RefEntity: return colors.textMuted;
	case LevelScriptGraphEdgeKind::EntityTargetLink: return colors.info;
	case LevelScriptGraphEdgeKind::VariableUse: return colors.accentHover;
	}
	return colors.textMuted;
}

QString nodeKindLabel(LevelScriptGraphNodeKind kind)
{
	switch (kind) {
	case LevelScriptGraphNodeKind::MapStart: return LevelScriptGraphView::tr("map start");
	case LevelScriptGraphNodeKind::EntityCaller: return LevelScriptGraphView::tr("trigger entity");
	case LevelScriptGraphNodeKind::AnimHook: return LevelScriptGraphView::tr("animation frame hook");
	case LevelScriptGraphNodeKind::Function: return LevelScriptGraphView::tr("script function");
	case LevelScriptGraphNodeKind::ExternalFunction: return LevelScriptGraphView::tr("external function");
	case LevelScriptGraphNodeKind::MissingFunction: return LevelScriptGraphView::tr("missing function");
	case LevelScriptGraphNodeKind::EntityTarget: return LevelScriptGraphView::tr("map entity");
	case LevelScriptGraphNodeKind::EntityCluster: return LevelScriptGraphView::tr("entity group");
	case LevelScriptGraphNodeKind::MissingEntity: return LevelScriptGraphView::tr("missing entity");
	case LevelScriptGraphNodeKind::Variable: return LevelScriptGraphView::tr("global variable");
	}
	return {};
}

// Non-color-only port glyph by node kind.
void drawNodePort(QPainter& painter, const QPointF& center, LevelScriptGraphNodeKind kind, const QColor& color, const QColor& fill)
{
	constexpr double r = 4.2;
	painter.setPen(QPen(color, 1.5));
	painter.setBrush(fill);
	switch (kind) {
	case LevelScriptGraphNodeKind::MapStart: {
		const QPolygonF diamond {center + QPointF(0, -r - 1.2), center + QPointF(r + 1.2, 0), center + QPointF(0, r + 1.2), center + QPointF(-r - 1.2, 0)};
		painter.setBrush(color);
		painter.drawPolygon(diamond);
		break;
	}
	case LevelScriptGraphNodeKind::EntityCaller:
	case LevelScriptGraphNodeKind::EntityTarget:
	case LevelScriptGraphNodeKind::EntityCluster:
	case LevelScriptGraphNodeKind::MissingEntity:
		painter.drawRect(QRectF(center.x() - r, center.y() - r, r * 2.0, r * 2.0));
		break;
	case LevelScriptGraphNodeKind::AnimHook: {
		const QPolygonF tri {center + QPointF(-r, -r), center + QPointF(r + 1.2, 0), center + QPointF(-r, r)};
		painter.drawPolygon(tri);
		break;
	}
	case LevelScriptGraphNodeKind::Variable: {
		QPolygonF hex;
		for (int i = 0; i < 6; ++i) {
			const double a = i * std::numbers::pi / 3.0;
			hex << center + QPointF(std::cos(a) * (r + 0.8), std::sin(a) * (r + 0.8));
		}
		painter.drawPolygon(hex);
		break;
	}
	default:
		painter.drawEllipse(center, r, r);
		break;
	}
}

// --- Accessibility ---------------------------------------------------------

class LevelScriptGraphNodeAccessible final : public QAccessibleInterface, public QAccessibleActionInterface {
public:
	LevelScriptGraphNodeAccessible(LevelScriptGraphView* view, int index)
		: m_view(view)
		, m_index(index)
	{
	}

	bool isValid() const override { return m_view && m_index >= 0 && m_index < m_view->nodeCount(); }
	QObject* object() const override { return nullptr; }
	QWindow* window() const override { return m_view && m_view->window() ? m_view->window()->windowHandle() : nullptr; }
	QList<QPair<QAccessibleInterface*, QAccessible::Relation>> relations(QAccessible::Relation) const override { return {}; }
	QAccessibleInterface* focusChild() const override { return nullptr; }
	QAccessibleInterface* childAt(int, int) const override { return nullptr; }
	QAccessibleInterface* parent() const override { return m_view ? QAccessible::queryAccessibleInterface(m_view.data()) : nullptr; }
	QAccessibleInterface* child(int) const override { return nullptr; }
	int childCount() const override { return 0; }
	int indexOfChild(const QAccessibleInterface*) const override { return -1; }
	QString text(QAccessible::Text type) const override
	{
		if (!isValid()) {
			return {};
		}
		if (type == QAccessible::Name) {
			return m_view->nodeAccessibleName(m_index);
		}
		if (type == QAccessible::Description) {
			return m_view->nodeAccessibleDescription(m_index);
		}
		return {};
	}
	void setText(QAccessible::Text, const QString&) override {}
	QRect rect() const override
	{
		if (!isValid()) {
			return {};
		}
		const QRect local = m_view->nodeRect(m_index);
		return QRect(m_view->mapToGlobal(local.topLeft()), local.size());
	}
	QAccessible::Role role() const override { return QAccessible::ListItem; }
	QAccessible::State state() const override
	{
		QAccessible::State s;
		s.selectable = true;
		s.focusable = true;
		if (isValid() && m_view->selectedIndex() == m_index) {
			s.selected = true;
			s.focused = m_view->hasFocus();
		}
		if (isValid() && !m_view->rect().intersects(m_view->nodeRect(m_index))) {
			s.offscreen = true;
		}
		return s;
	}
	void* interface_cast(QAccessible::InterfaceType type) override
	{
		return type == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface*>(this) : nullptr;
	}
	QStringList actionNames() const override { return {pressAction(), showMenuAction()}; }
	QString localizedActionDescription(const QString& name) const override
	{
		if (name == pressAction()) {
			return LevelScriptGraphView::tr("Inspect or open this script node");
		}
		if (name == showMenuAction()) {
			return LevelScriptGraphView::tr("Show actions for this script node");
		}
		return QAccessibleActionInterface::localizedActionDescription(name);
	}
	void doAction(const QString& name) override
	{
		if (!isValid()) {
			return;
		}
		if (name == pressAction()) {
			m_view->activateNode(m_index);
		} else if (name == showMenuAction()) {
			m_view->showNodeMenu(m_index);
		}
	}
	QStringList keyBindingsForAction(const QString& name) const override
	{
		if (name == pressAction()) {
			return {QKeySequence(Qt::Key_Return).toString(QKeySequence::NativeText)};
		}
		if (name == showMenuAction()) {
			return {QKeySequence(Qt::ShiftModifier | Qt::Key_F10).toString(QKeySequence::NativeText)};
		}
		return {};
	}

private:
	QPointer<LevelScriptGraphView> m_view;
	int m_index = -1;
};

class LevelScriptGraphAccessible final : public QAccessibleWidget {
public:
	explicit LevelScriptGraphAccessible(LevelScriptGraphView* view)
		: QAccessibleWidget(view, QAccessible::List)
	{
	}

	int childCount() const override { return view()->nodeCount(); }
	QAccessibleInterface* child(int index) const override { return view()->accessibleChild(index); }
	int indexOfChild(const QAccessibleInterface* child) const override { return view()->accessibleChildIndex(child); }
	QAccessibleInterface* focusChild() const override
	{
		const int sel = view()->selectedIndex();
		return sel >= 0 && view()->hasFocus() ? view()->accessibleChild(sel) : nullptr;
	}
	QAccessibleInterface* childAt(int x, int y) const override
	{
		const QPoint local = view()->mapFromGlobal(QPoint(x, y));
		for (int i = view()->nodeCount() - 1; i >= 0; --i) {
			if (view()->nodeRect(i).contains(local)) {
				return view()->accessibleChild(i);
			}
		}
		return nullptr;
	}

private:
	LevelScriptGraphView* view() const { return static_cast<LevelScriptGraphView*>(widget()); }
};

QAccessibleInterface* levelScriptGraphAccessibleFactory(const QString&, QObject* object)
{
	if (auto* view = qobject_cast<LevelScriptGraphView*>(object)) {
		return new LevelScriptGraphAccessible(view);
	}
	return nullptr;
}

} // namespace

LevelScriptGraphView::LevelScriptGraphView(QWidget* parent)
	: QWidget(parent)
{
	static const bool installed = [] {
		QAccessible::installFactory(levelScriptGraphAccessibleFactory);
		return true;
	}();
	Q_UNUSED(installed);
	setObjectName(QStringLiteral("levelScriptGraphView"));
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setMinimumSize(240, 140);
	setAccessibleName(tr("Map script flow chart"));
	setAccessibleDescription(tr("Arrow keys move along script calls and entity links; Enter opens a function in Code or frames an entity in the map; "
								"F fits the view; Shift+F shows the whole graph; Shift+F10 opens actions."));
	m_message = tr("Open an idTech4 map to inspect its script flow chart.");
	m_fitTextZoom = textZoom();
}

LevelScriptGraphView::~LevelScriptGraphView()
{
	resetAccessibleChildren();
}

void LevelScriptGraphView::rebuildIndex()
{
	m_indexById.clear();
	m_indexById.reserve(m_graph.nodes.size());
	for (int i = 0; i < m_graph.nodes.size(); ++i) {
		m_indexById.insert(m_graph.nodes.at(i).id, i);
	}
	m_edgesIn = QVector<QVector<int>>(m_graph.nodes.size());
	m_edgesOut = QVector<QVector<int>>(m_graph.nodes.size());
	for (int e = 0; e < m_graph.edges.size(); ++e) {
		const int u = indexOf(m_graph.edges.at(e).fromNode);
		const int v = indexOf(m_graph.edges.at(e).toNode);
		if (u >= 0 && v >= 0) {
			m_edgesOut[u].push_back(e);
			m_edgesIn[v].push_back(e);
		}
	}
}

void LevelScriptGraphView::recomputeHighlight()
{
	m_highlightedNodes.clear();
	m_highlightedEdges.clear();
	if (m_selected < 0 || m_selected >= m_graph.nodes.size()) {
		return;
	}
	m_highlightedNodes.insert(m_selected);
	// Highlight upstream ancestors and downstream descendants along edges (up to 6 hops).
	QQueue<QPair<int, int>> up;
	QSet<int> upSeen {m_selected};
	up.enqueue({m_selected, 0});
	while (!up.isEmpty()) {
		const auto [cur, d] = up.dequeue();
		if (d >= 6) {
			continue;
		}
		for (int e : m_edgesIn.at(cur)) {
			const int prev = indexOf(m_graph.edges.at(e).fromNode);
			if (prev >= 0) {
				m_highlightedEdges.insert(e);
				m_highlightedNodes.insert(prev);
				if (!upSeen.contains(prev)) {
					upSeen.insert(prev);
					up.enqueue({prev, d + 1});
				}
			}
		}
	}
	QQueue<QPair<int, int>> down;
	QSet<int> downSeen {m_selected};
	down.enqueue({m_selected, 0});
	while (!down.isEmpty()) {
		const auto [cur, d] = down.dequeue();
		if (d >= 6) {
			continue;
		}
		for (int e : m_edgesOut.at(cur)) {
			const int next = indexOf(m_graph.edges.at(e).toNode);
			if (next >= 0) {
				m_highlightedEdges.insert(e);
				m_highlightedNodes.insert(next);
				if (!downSeen.contains(next)) {
					downSeen.insert(next);
					down.enqueue({next, d + 1});
				}
			}
		}
	}
}

void LevelScriptGraphView::setGraph(const LevelScriptGraph& graph, const QString& layoutKey)
{
	const QString previous = selectedNodeId();
	const bool sameLayout = layoutKey == m_layoutKey && !m_graph.nodes.isEmpty();
	m_graph = graph;
	rebuildIndex();
	if (!sameLayout) {
		m_moved.clear();
		m_fitPending = true;
	} else {
		for (auto it = m_moved.begin(); it != m_moved.end();) {
			it = indexOf(it.key()) < 0 ? m_moved.erase(it) : std::next(it);
		}
	}
	m_layoutKey = layoutKey;
	m_hover = -1;
	resetAccessibleChildren();
	m_selected = indexOf(previous);
	if (m_selected < 0 && !m_graph.focusNodeId.isEmpty()) {
		m_selected = indexOf(m_graph.focusNodeId);
	}
	if (m_selected < 0 && !m_graph.nodes.isEmpty()) {
		const int start = indexOf(QStringLiteral("start:worldspawn"));
		m_selected = start >= 0 ? start : 0;
	}
	recomputeHighlight();
	if (m_fitPending && width() > 0 && height() > 0) {
		fitToView();
	}
	QAccessibleEvent ev(this, QAccessible::ObjectReorder);
	QAccessible::updateAccessibility(&ev);
	update();
	if (selectedNodeId() != previous) {
		notifySelection();
	}
}

void LevelScriptGraphView::clearGraph(const QString& message)
{
	m_graph = {};
	rebuildIndex();
	m_message = message;
	m_selected = -1;
	m_hover = -1;
	m_highlightedNodes.clear();
	m_highlightedEdges.clear();
	m_layoutKey.clear();
	m_moved.clear();
	m_partialFit = false;
	resetAccessibleChildren();
	QAccessibleEvent ev(this, QAccessible::ObjectReorder);
	QAccessible::updateAccessibility(&ev);
	update();
	Q_EMIT selectionChanged(QString());
}

QString LevelScriptGraphView::selectedNodeId() const
{
	return m_selected >= 0 && m_selected < m_graph.nodes.size() ? m_graph.nodes.at(m_selected).id : QString();
}

void LevelScriptGraphView::selectNode(const QString& nodeId, bool ensureInView)
{
	selectIndex(nodeId.isEmpty() ? -1 : indexOf(nodeId), ensureInView);
}

void LevelScriptGraphView::selectIndex(int index, bool ensureInView)
{
	if (index < -1 || index >= m_graph.nodes.size()) {
		return;
	}
	if (index == m_selected) {
		if (ensureInView && index >= 0) {
			ensureVisible(index);
		}
		return;
	}
	m_selected = index;
	recomputeHighlight();
	if (ensureInView && index >= 0) {
		ensureVisible(index);
	}
	update();
	notifySelection();
}

void LevelScriptGraphView::notifySelection()
{
	Q_EMIT selectionChanged(selectedNodeId());
	if (m_selected >= 0) {
		QAccessibleEvent sel(this, QAccessible::Selection);
		sel.setChild(m_selected);
		QAccessible::updateAccessibility(&sel);
		if (hasFocus()) {
			QAccessibleEvent foc(this, QAccessible::Focus);
			foc.setChild(m_selected);
			QAccessible::updateAccessibility(&foc);
		}
	}
}

void LevelScriptGraphView::announce(const QString& message)
{
	if (!message.isEmpty()) {
		QAccessibleAnnouncementEvent ev(this, message);
		QAccessible::updateAccessibility(&ev);
	}
}

QPointF LevelScriptGraphView::nodePosition(int index) const
{
	const LevelScriptGraphNode& node = m_graph.nodes.at(index);
	return m_moved.value(node.id, node.position);
}

QRectF LevelScriptGraphView::sceneRect(int index) const
{
	const QPointF pos = nodePosition(index);
	const QSizeF sz = m_graph.nodes.at(index).size;
	if (rightToLeft()) {
		return QRectF(QPointF(-(pos.x() + sz.width()), pos.y()), sz);
	}
	return QRectF(pos, sz);
}

QRectF LevelScriptGraphView::clusterSceneRect(int index) const
{
	const QRectF b = m_graph.clusters.at(index).bounds;
	if (rightToLeft()) {
		return QRectF(QPointF(-(b.x() + b.width()), b.y()), b.size());
	}
	return b;
}

QPointF LevelScriptGraphView::toWidget(const QPointF& scene) const
{
	return scene * m_zoom + m_pan;
}

QPointF LevelScriptGraphView::toScene(const QPointF& widget) const
{
	return (widget - m_pan) / m_zoom;
}

QRect LevelScriptGraphView::nodeRect(int index) const
{
	if (index < 0 || index >= m_graph.nodes.size()) {
		return {};
	}
	const QRectF r = sceneRect(index);
	return QRectF(toWidget(r.topLeft()), toWidget(r.bottomRight())).toAlignedRect();
}

int LevelScriptGraphView::nodeAt(const QPointF& widget) const
{
	const QPointF s = toScene(widget);
	for (int i = static_cast<int>(m_graph.nodes.size()) - 1; i >= 0; --i) {
		if (sceneRect(i).contains(s)) {
			return i;
		}
	}
	return -1;
}

QRectF LevelScriptGraphView::contentsRect() const
{
	QRectF bounds;
	for (int i = 0; i < m_graph.clusters.size(); ++i) {
		const QRectF r = clusterSceneRect(i);
		bounds = bounds.isNull() ? r : bounds.united(r);
	}
	for (int i = 0; i < m_graph.nodes.size(); ++i) {
		const QRectF r = sceneRect(i);
		bounds = bounds.isNull() ? r : bounds.united(r);
	}
	return bounds;
}

QRectF LevelScriptGraphView::minimapRect() const
{
	const QRectF bounds = contentsRect();
	if (bounds.isNull() || width() < 340 || height() < 200) {
		return {};
	}
	// Show the minimap only when the graph overflows the viewport.
	const QRectF visibleScene(toScene(QPointF(0, 0)), toScene(QPointF(width(), height())));
	if (visibleScene.contains(bounds.adjusted(12, 12, -12, -12))) {
		return {};
	}
	const double mapW = height() < 460 ? 132.0 : 168.0;
	const double mapH = height() < 460 ? 84.0 : 104.0;
	constexpr double margin = 10.0;
	return QRectF(rightToLeft() ? margin : width() - mapW - margin, height() - mapH - margin, mapW, mapH);
}

void LevelScriptGraphView::fitToView()
{
	m_fitPending = false;
	const QRectF bounds = contentsRect();
	if (bounds.isNull() || width() < 10 || height() < 10) {
		m_fitPending = !bounds.isNull();
		return;
	}
	m_fitTextZoom = textZoom();
	const double margin = 24.0;
	const double zoomX = (width() - margin * 2.0) / std::max(1.0, bounds.width());
	const double zoomY = (height() - margin * 2.0) / std::max(1.0, bounds.height());
	const double fit = std::min(zoomX, zoomY);
	const double legible = kLegibleZoom * textZoom();
	const double compactMin = (m_graph.nodes.size() <= 24 ? 0.50 : kLegibleZoom) * textZoom();
	const QPointF center(width() * 0.5, height() * 0.5);
	if (fit >= compactMin) {
		m_zoom = std::min(fit, textZoom());
		m_pan = center - bounds.center() * m_zoom;
		m_partialFit = false;
	} else {
		// Fit the top/focus lane legibly rather than shrinking 80+ nodes into unreadable specks.
		int focus = m_selected >= 0 ? m_selected : indexOf(QStringLiteral("start:worldspawn"));
		if (focus < 0 && !m_graph.nodes.isEmpty()) {
			focus = 0;
		}
		m_zoom = legible;
		if (focus >= 0) {
			const int cluster = m_graph.nodes.at(focus).clusterIndex;
			if (cluster >= 0 && cluster < m_graph.clusters.size()) {
				const QRectF lane = clusterSceneRect(cluster);
				const double laneFitX = (width() - margin * 2.0) / std::max(1.0, lane.width());
				const double laneFitY = (height() - margin * 2.0) / std::max(1.0, lane.height());
				const double laneFit = std::min(laneFitX, laneFitY);
				if (laneFit >= 0.48 * textZoom()) {
					m_zoom = std::min(laneFit, textZoom());
					m_pan = center - lane.center() * m_zoom;
					m_partialFit = m_graph.clusters.size() > 1;
					update();
					return;
				}
			}
			const QRectF target = sceneRect(focus);
			const bool hasUpstream = focus < m_edgesIn.size() && !m_edgesIn.at(focus).isEmpty();
			if (hasUpstream) {
				m_pan = center - target.center() * m_zoom;
			} else {
				m_pan = QPointF(rightToLeft() ? width() - 60.0 - target.right() * m_zoom : 60.0 - target.left() * m_zoom,
					center.y() - target.center().y() * m_zoom);
			}
		} else {
			m_pan = center - bounds.center() * m_zoom;
		}
		m_partialFit = true;
	}
	update();
}

void LevelScriptGraphView::showWholeGraph()
{
	m_fitPending = false;
	const QRectF bounds = contentsRect();
	if (bounds.isNull() || width() < 10 || height() < 10) {
		return;
	}
	m_fitTextZoom = textZoom();
	const double margin = 24.0;
	const double zoomX = (width() - margin * 2.0) / std::max(1.0, bounds.width());
	const double zoomY = (height() - margin * 2.0) / std::max(1.0, bounds.height());
	m_zoom = std::clamp(std::min(zoomX, zoomY), 0.14, textZoom());
	m_pan = QPointF(width() * 0.5, height() * 0.5) - bounds.center() * m_zoom;
	m_partialFit = false;
	update();
}

void LevelScriptGraphView::resetLayout()
{
	m_moved.clear();
	fitToView();
	announce(tr("Automatic script chart layout restored."));
}

void LevelScriptGraphView::setZoomAround(double zoom, const QPointF& anchor)
{
	const QPointF s = toScene(anchor);
	m_zoom = std::clamp(zoom, 0.14, 3.0 * textZoom());
	m_pan = anchor - s * m_zoom;
	m_partialFit = false;
	update();
}

void LevelScriptGraphView::zoomBy(double factor)
{
	setZoomAround(m_zoom * factor, QPointF(width() * 0.5, height() * 0.5));
}

void LevelScriptGraphView::ensureVisible(int index)
{
	const QRect box = nodeRect(index);
	const QRect area = rect().adjusted(16, 16, -16, -16);
	if (box.isNull() || area.contains(box)) {
		return;
	}
	QPointF shift;
	if (box.left() < area.left()) {
		shift.rx() = area.left() - box.left();
	} else if (box.right() > area.right()) {
		shift.rx() = std::max(area.right() - box.right(), area.left() - box.left());
	}
	if (box.top() < area.top()) {
		shift.ry() = area.top() - box.top();
	} else if (box.bottom() > area.bottom()) {
		shift.ry() = std::max(area.bottom() - box.bottom(), area.top() - box.top());
	}
	m_pan += shift;
	update();
}

void LevelScriptGraphView::panFromMinimap(const QPointF& widgetPos)
{
	const QRectF mini = minimapRect();
	const QRectF bounds = contentsRect();
	if (mini.isNull() || bounds.isNull()) {
		return;
	}
	const QRectF inner = mini.adjusted(6, 6, -6, -6);
	const double scale = std::min(inner.width() / std::max(1.0, bounds.width()), inner.height() / std::max(1.0, bounds.height()));
	const QPointF origin = inner.center() - bounds.center() * scale;
	const QPointF sceneTarget = (widgetPos - origin) / std::max(1e-6, scale);
	m_pan = QPointF(width() * 0.5, height() * 0.5) - sceneTarget * m_zoom;
	m_partialFit = false;
	update();
}

QString LevelScriptGraphView::nodeAccessibleName(int index) const
{
	if (index < 0 || index >= m_graph.nodes.size()) {
		return {};
	}
	const LevelScriptGraphNode& n = m_graph.nodes.at(index);
	return tr("%1 (%2)").arg(n.title, nodeKindLabel(n.kind));
}

QString LevelScriptGraphView::nodeAccessibleDescription(int index) const
{
	if (index < 0 || index >= m_graph.nodes.size()) {
		return {};
	}
	const LevelScriptGraphNode& n = m_graph.nodes.at(index);
	QStringList parts;
	if (!n.subtitle.isEmpty()) {
		parts << n.subtitle;
	}
	if (!n.badges.isEmpty()) {
		parts << n.badges.join(QStringLiteral(", "));
	}
	QStringList incoming;
	QStringList outgoing;
	if (index < m_edgesIn.size()) {
		for (int e : m_edgesIn.at(index)) {
			const int u = indexOf(m_graph.edges.at(e).fromNode);
			if (u >= 0) {
				incoming << m_graph.nodes.at(u).title;
			}
		}
		for (int e : m_edgesOut.at(index)) {
			const int v = indexOf(m_graph.edges.at(e).toNode);
			if (v >= 0) {
				outgoing << m_graph.nodes.at(v).title;
			}
		}
	}
	incoming.removeDuplicates();
	outgoing.removeDuplicates();
	const QLocale locale;
	if (!incoming.isEmpty()) {
		parts << tr("From: %1.").arg(locale.createSeparatedList(incoming));
	}
	if (!outgoing.isEmpty()) {
		parts << tr("To: %1.").arg(locale.createSeparatedList(outgoing));
	}
	return parts.join(QLatin1Char(' '));
}

QAccessibleInterface* LevelScriptGraphView::accessibleChild(int index) const
{
	if (index < 0 || index >= m_graph.nodes.size()) {
		return nullptr;
	}
	const auto found = m_accessibleChildren.constFind(index);
	if (found != m_accessibleChildren.constEnd()) {
		if (QAccessibleInterface* existing = QAccessible::accessibleInterface(found.value())) {
			return existing;
		}
	}
	auto* child = new LevelScriptGraphNodeAccessible(const_cast<LevelScriptGraphView*>(this), index);
	m_accessibleChildren.insert(index, QAccessible::registerAccessibleInterface(child));
	return child;
}

int LevelScriptGraphView::accessibleChildIndex(const QAccessibleInterface* child) const
{
	for (auto it = m_accessibleChildren.constBegin(); it != m_accessibleChildren.constEnd(); ++it) {
		if (QAccessible::accessibleInterface(it.value()) == child) {
			return it.key();
		}
	}
	return -1;
}

void LevelScriptGraphView::resetAccessibleChildren()
{
	for (const QAccessible::Id id : std::as_const(m_accessibleChildren)) {
		QAccessible::deleteAccessibleInterface(id);
	}
	m_accessibleChildren.clear();
}

void LevelScriptGraphView::activateNode(int index)
{
	if (index < 0 || index >= m_graph.nodes.size()) {
		return;
	}
	selectIndex(index);
	const LevelScriptGraphNode& n = m_graph.nodes.at(index);
	Q_EMIT nodeActivated(n.id);
	if (n.kind == LevelScriptGraphNodeKind::MissingFunction && n.canCreateFunction) {
		Q_EMIT createFunctionRequested(n.qualifiedName);
	} else if (!n.scriptPath.isEmpty() && n.line > 0
		&& (n.kind == LevelScriptGraphNodeKind::Function || n.kind == LevelScriptGraphNodeKind::ExternalFunction
			|| n.kind == LevelScriptGraphNodeKind::AnimHook || n.kind == LevelScriptGraphNodeKind::MissingEntity
			|| n.kind == LevelScriptGraphNodeKind::Variable)) {
		Q_EMIT openInCodeRequested(n.scriptPath, n.archivePath, n.virtualPath, n.line, std::max(1, n.column));
	} else if (!n.entityIds.isEmpty()) {
		Q_EMIT selectEntitiesRequested(n.entityIds, true);
	}
}

void LevelScriptGraphView::showNodeMenu(int index)
{
	if (index < 0 || index >= m_graph.nodes.size()) {
		return;
	}
	selectIndex(index);
	const QString id = m_graph.nodes.at(index).id;
	QTimer::singleShot(0, this, [this, id]() {
		const int cur = indexOf(id);
		if (cur < 0) {
			return;
		}
		const QRect box = nodeRect(cur);
		showMenu(mapToGlobal(box.isNull() ? rect().center() : box.center()), cur);
	});
}

void LevelScriptGraphView::paintEvent(QPaintEvent* event)
{
	QPainter painter(this);
	const QRect exposed = event->rect();
	painter.setClipRect(exposed);
	painter.setRenderHint(QPainter::Antialiasing, true);
	const StudioThemeTokens& tokens = currentStudioTheme();
	const StudioThemeColors& colors = tokens.colors;
	painter.fillRect(exposed, colors.input);

	if (m_graph.nodes.isEmpty()) {
		painter.setPen(colors.textMuted);
		painter.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, m_message);
		if (hasFocus()) {
			painter.setPen(QPen(colors.focus, std::max(2, tokens.metrics.focusWidth * 2)));
			painter.setBrush(Qt::NoBrush);
			painter.drawRect(rect().adjusted(1, 1, -2, -2));
		}
		return;
	}

	// Dot grid in non-high-contrast themes.
	const double spacing = 24.0 * m_zoom;
	if (!tokens.highContrast && spacing >= 10.0) {
		const double ox = std::fmod(m_pan.x(), spacing);
		const double oy = std::fmod(m_pan.y(), spacing);
		const double sx = ox + std::floor((exposed.left() - ox) / spacing) * spacing;
		const double sy = oy + std::floor((exposed.top() - oy) / spacing) * spacing;
		QVector<QPointF> dots;
		for (double x = sx; x <= exposed.right() + 1.0; x += spacing) {
			for (double y = sy; y <= exposed.bottom() + 1.0; y += spacing) {
				dots.push_back(QPointF(x, y));
			}
		}
		painter.setRenderHint(QPainter::Antialiasing, false);
		painter.setPen(QPen(colors.borderSubtle, 2.0));
		painter.drawPoints(dots.constData(), static_cast<int>(dots.size()));
		painter.setRenderHint(QPainter::Antialiasing, true);
	}

	const QRectF exposedScene(toScene(QPointF(exposed.topLeft()) - QPointF(16, 16)),
		toScene(QPointF(exposed.bottomRight()) + QPointF(16, 16)));
	const bool detailed = m_zoom * kFontPixels >= kDetailPixels;
	const bool rtl = rightToLeft();
	const Qt::Alignment leading = (rtl ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignAbsolute;

	painter.save();
	painter.translate(m_pan);
	painter.scale(m_zoom, m_zoom);

	QFont bodyFont = font();
	bodyFont.setPixelSize(kFontPixels);
	QFont titleFont = bodyFont;
	titleFont.setBold(true);
	QFont smallFont = bodyFont;
	smallFont.setPixelSize(10);
	QFont badgeFont = bodyFont;
	badgeFont.setPixelSize(9);
	badgeFont.setBold(true);

	// 1. Swimlane clusters behind edges & nodes.
	for (int i = 0; i < m_graph.clusters.size(); ++i) {
		const LevelScriptGraphCluster& c = m_graph.clusters.at(i);
		const QRectF box = clusterSceneRect(i);
		if (!box.intersects(exposedScene)) {
			continue;
		}
		QColor fill = colors.panel;
		fill.setAlpha(tokens.highContrast ? 255 : 175);
		QPen pen(c.hasProblems ? colors.warning : colors.borderSubtle, 1.0);
		pen.setCosmetic(true);
		painter.setPen(pen);
		painter.setBrush(fill);
		painter.drawRoundedRect(box, 10.0, 10.0);
		if (detailed) {
			painter.setFont(titleFont);
			painter.setPen(colors.text);
			const QRectF headerRect(box.left() + 12.0, box.top() + 5.0, std::max(20.0, box.width() - 24.0), kLevelScriptClusterHeader - 6.0);
			const QFontMetricsF fm(titleFont);
			const QString titleText = isolated(fm.elidedText(c.title, Qt::ElideRight, headerRect.width() * 0.72), rtl);
			painter.drawText(headerRect, Qt::AlignVCenter | leading, titleText);
			if (!c.subtitle.isEmpty()) {
				painter.setFont(smallFont);
				painter.setPen(colors.textMuted);
				const Qt::Alignment trailing = (rtl ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignAbsolute;
				painter.drawText(headerRect, Qt::AlignVCenter | trailing, isolated(c.subtitle, rtl));
			}
		}
	}

	const bool hasSelection = m_selected >= 0 && m_selected < m_graph.nodes.size();

	// 2. Directional Bezier wires under nodes.
	for (int eIdx = 0; eIdx < m_graph.edges.size(); ++eIdx) {
		const LevelScriptGraphEdge& e = m_graph.edges.at(eIdx);
		const int u = indexOf(e.fromNode);
		const int v = indexOf(e.toNode);
		if (u < 0 || v < 0) {
			continue;
		}
		const QRectF fromRect = sceneRect(u);
		const QRectF toRect = sceneRect(v);
		const double dir = rtl ? -1.0 : 1.0;
		const QPointF p1(rtl ? fromRect.left() : fromRect.right(), fromRect.center().y());
		const QPointF p2(rtl ? toRect.right() : toRect.left(), toRect.center().y());
		QPainterPath path(p1);
		QPointF labelPos;
		if (e.backEdge || (rtl ? (p2.x() > p1.x()) : (p2.x() < p1.x()))) {
			const double drop = std::max(fromRect.height(), toRect.height()) * 0.75 + 24.0;
			const double midY = std::max(fromRect.bottom(), toRect.bottom()) + drop * 0.45;
			path.cubicTo(QPointF(p1.x() + 56.0 * dir, midY), QPointF(p2.x() - 56.0 * dir, midY), p2);
			labelPos = QPointF((p1.x() + p2.x()) * 0.5, midY - 6.0);
		} else {
			const double reach = std::max(44.0, std::abs(p2.x() - p1.x()) * 0.46);
			path.cubicTo(p1 + QPointF(reach * dir, 0.0), p2 - QPointF(reach * dir, 0.0), p2);
			labelPos = path.pointAtPercent(0.5);
		}
		if (!path.controlPointRect().adjusted(-12, -12, 12, 12).intersects(exposedScene)) {
			continue;
		}
		const bool hi = hasSelection && m_highlightedEdges.contains(eIdx);
		const double opacity = hasSelection ? (hi ? 1.0 : 0.22) : 0.88;
		painter.setOpacity(opacity);

		const QColor col = edgeColor(e, colors);
		const double widthPx = hi ? 2.8 : ((e.kind == LevelScriptGraphEdgeKind::EntityCall || e.kind == LevelScriptGraphEdgeKind::TriggerEntity) ? 2.2 : 1.7);
		QPen pen(col, widthPx);
		pen.setCosmetic(true);
		if (e.broken || e.kind == LevelScriptGraphEdgeKind::ThreadCall || e.backEdge) {
			pen.setStyle(Qt::DashLine);
		} else if (e.kind == LevelScriptGraphEdgeKind::RefEntity) {
			pen.setStyle(Qt::DotLine);
		}
		painter.setPen(pen);
		painter.setBrush(Qt::NoBrush);
		painter.drawPath(path);

		// Arrowhead at target port.
		const double arrowDir = rtl ? 1.0 : -1.0;
		const QPolygonF arrow {
			p2,
			p2 + QPointF(arrowDir * 8.0, -4.0),
			p2 + QPointF(arrowDir * 8.0, 4.0),
		};
		painter.setPen(Qt::NoPen);
		painter.setBrush(col);
		painter.drawPolygon(arrow);

		// Compact edge pill label when zoomed in and highlighted (or clean zoom >= 0.72).
		if (detailed && !e.label.isEmpty() && (hi || m_zoom >= 0.72)) {
			painter.setFont(badgeFont);
			const QFontMetricsF bm(badgeFont);
			const QString shown = isolated(bm.elidedText(e.label, Qt::ElideRight, 84.0), rtl);
			const double pw = bm.horizontalAdvance(shown) + 10.0;
			const double ph = bm.height() + 3.0;
			const QRectF pill(labelPos.x() - pw * 0.5, labelPos.y() - ph * 0.5, pw, ph);
			painter.setPen(QPen(col, 0.9));
			painter.setBrush(colors.panelRaised);
			painter.drawRoundedRect(pill, 4.0, 4.0);
			painter.setPen(colors.text);
			painter.drawText(pill, Qt::AlignCenter, shown);
		}
	}
	painter.setOpacity(1.0);

	// 3. Node cards.
	const QFontMetricsF titleMetrics(titleFont);
	const QFontMetricsF bodyMetrics(smallFont);
	const QFontMetricsF badgeMetrics(badgeFont);
	QVector<int> visibleNodes;
	for (int i = 0; i < m_graph.nodes.size(); ++i) {
		const QRectF box = sceneRect(i);
		if (!box.intersects(exposedScene)) {
			continue;
		}
		visibleNodes.push_back(i);
		const LevelScriptGraphNode& n = m_graph.nodes.at(i);
		const bool selected = i == m_selected;
		const bool hovered = i == m_hover;
		const bool inFlow = !hasSelection || m_highlightedNodes.contains(i);
		const double opacity = (n.dimmed || !inFlow) ? 0.35 : 1.0;
		painter.setOpacity(opacity);

		const QColor stripColor = nodeKindColor(n.kind, colors);
		const QColor outlineColor = selected                                           ? colors.focus
			: (n.hasError || n.kind == LevelScriptGraphNodeKind::MissingFunction)      ? colors.danger
			: (n.hasWarning || n.kind == LevelScriptGraphNodeKind::MissingEntity)      ? colors.warning
			: hovered                                                                  ? colors.borderStrong
																					   : colors.border;
		QPen outline(outlineColor, selected ? std::max(2.4, tokens.metrics.focusWidth * 2.0) : ((n.hasError || n.hasWarning) ? 1.7 : 1.1));
		outline.setCosmetic(true);
		if (n.kind == LevelScriptGraphNodeKind::MissingFunction || n.kind == LevelScriptGraphNodeKind::MissingEntity) {
			outline.setStyle(Qt::DashLine);
		}
		painter.setPen(outline);
		painter.setBrush(selected ? colors.panel : colors.panelRaised);
		painter.drawRoundedRect(box, 7.0, 7.0);

		// Leading accent strip.
		painter.setPen(Qt::NoPen);
		painter.setBrush(stripColor);
		const QRectF strip(rtl ? box.right() - 6.0 : box.left() + 2.5, box.top() + 5.0, 4.0, std::max(12.0, box.height() - 10.0));
		painter.drawRoundedRect(strip, 2.0, 2.0);

		// Input/output connection ports on card edges.
		if (!m_edgesIn.at(i).isEmpty()) {
			const QPointF inPt(rtl ? box.right() : box.left(), box.center().y());
			drawNodePort(painter, inPt, n.kind, stripColor, colors.panelRaised);
		}
		if (!m_edgesOut.at(i).isEmpty()) {
			const QPointF outPt(rtl ? box.left() : box.right(), box.center().y());
			drawNodePort(painter, outPt, n.kind, stripColor, colors.panelRaised);
		}

		if (detailed) {
			const QRectF inner = box.adjusted(rtl ? 8.0 : 13.0, 4.0, rtl ? -13.0 : -8.0, -4.0);
			painter.setFont(titleFont);
			painter.setPen(colors.text);
			const QString titleText = isolated(titleMetrics.elidedText(n.title, Qt::ElideRight, inner.width()), rtl);
			painter.drawText(QRectF(inner.left(), box.top() + 2.0, inner.width(), kLevelScriptNodeHeader - 2.0), Qt::AlignVCenter | leading, titleText);

			double y = box.top() + kLevelScriptNodeHeader;
			if (!n.subtitle.isEmpty()) {
				painter.setFont(smallFont);
				painter.setPen(colors.textMuted);
				const QString subText = isolated(bodyMetrics.elidedText(n.subtitle, Qt::ElideRight, inner.width()), rtl);
				painter.drawText(QRectF(inner.left(), y - 2.0, inner.width(), kLevelScriptNodeSubtitle), Qt::AlignVCenter | leading, subText);
				y += kLevelScriptNodeSubtitle;
			}
			if (!n.badges.isEmpty()) {
				painter.setFont(badgeFont);
				double bx = rtl ? inner.right() : inner.left();
				const double bh = 15.0;
				const double by = y + 2.0;
				for (const QString& badge : n.badges) {
					const double bw = badgeMetrics.horizontalAdvance(badge) + 10.0;
					if (rtl) {
						if (bx - bw < inner.left()) {
							break;
						}
						bx -= bw;
					} else if (bx + bw > inner.right()) {
						break;
					}
					const QRectF chip(bx, by, bw, bh);
					QColor chipCol = stripColor;
					if (badge == QLatin1String("ERROR") || badge == QLatin1String("MISSING")) {
						chipCol = colors.danger;
					} else if (badge == QLatin1String("WARN")) {
						chipCol = colors.warning;
					} else if (badge == QLatin1String("START") || badge == QLatin1String("ENTRY")) {
						chipCol = colors.accent;
					}
					QColor chipBg = chipCol;
					chipBg.setAlpha(tokens.highContrast ? 255 : 42);
					painter.setPen(QPen(chipCol, 1.0));
					painter.setBrush(chipBg);
					painter.drawRoundedRect(chip, 3.0, 3.0);
					painter.setPen(tokens.highContrast ? colors.accentText : colors.text);
					painter.drawText(chip, Qt::AlignCenter, badge);
					if (rtl) {
						bx -= 4.0;
					} else {
						bx += bw + 4.0;
					}
				}
			}
		}
	}
	painter.setOpacity(1.0);
	painter.restore();

	// Overview titles when zoomed far out.
	if (!detailed) {
		QFont overview = font();
		overview.setBold(true);
		overview.setPixelSize(static_cast<int>(std::lround(std::max(kOverviewTitlePixels, kFontPixels * m_zoom))));
		const QFontMetricsF om(overview);
		painter.setFont(overview);
		painter.setPen(colors.text);
		for (int idx : std::as_const(visibleNodes)) {
			const QRectF box = nodeRect(idx);
			const QRectF line(box.left() + 4.0, box.top() + 2.0, std::max(0.0, box.width() - 8.0), std::max(box.height(), om.height()));
			painter.drawText(line, Qt::AlignTop | (rtl ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignAbsolute,
				isolated(om.elidedText(m_graph.nodes.at(idx).title, Qt::ElideRight, line.width()), rtl));
		}
	}

	// 4. Minimap when graph overflows the viewport.
	const QRectF mini = minimapRect();
	if (!mini.isNull() && mini.intersects(exposed)) {
		const QRectF bounds = contentsRect();
		const QRectF inner = mini.adjusted(6, 6, -6, -6);
		const double scale = std::min(inner.width() / std::max(1.0, bounds.width()), inner.height() / std::max(1.0, bounds.height()));
		const QPointF origin = inner.center() - bounds.center() * scale;

		QColor miniBg = colors.panel;
		miniBg.setAlpha(tokens.highContrast ? 255 : 225);
		painter.setPen(QPen(colors.border, 1.0));
		painter.setBrush(miniBg);
		painter.drawRoundedRect(mini, 6.0, 6.0);

		painter.save();
		painter.setClipRect(inner);
		for (int i = 0; i < m_graph.nodes.size(); ++i) {
			const QRectF nr = sceneRect(i);
			const QRectF mr(origin.x() + nr.x() * scale, origin.y() + nr.y() * scale,
				std::max(3.0, nr.width() * scale), std::max(2.0, nr.height() * scale));
			QColor nc = nodeKindColor(m_graph.nodes.at(i).kind, colors);
			if (i != m_selected) {
				nc.setAlpha(180);
			}
			painter.setPen(Qt::NoPen);
			painter.setBrush(nc);
			painter.drawRect(mr);
		}
		const QRectF visScene(toScene(QPointF(0, 0)), toScene(QPointF(width(), height())));
		const QRectF visMini(origin.x() + visScene.x() * scale, origin.y() + visScene.y() * scale,
			visScene.width() * scale, visScene.height() * scale);
		painter.setPen(QPen(colors.accent, 1.4));
		QColor visFill = colors.accent;
		visFill.setAlpha(36);
		painter.setBrush(visFill);
		painter.drawRect(visMini);
		painter.restore();
	}

	// Status hint chip when partially fitted.
	if (m_partialFit) {
		const QString note = tr("Showing primary flow — drag minimap or Shift+F for all %1 nodes.").arg(m_graph.nodes.size());
		const QFontMetrics fm(font());
		const int margin = 10;
		const int avail = std::max(40, width() - 210);
		const QString shown = fm.elidedText(note, Qt::ElideRight, avail);
		const QSize sz(fm.horizontalAdvance(shown) + 16, fm.height() + 8);
		const QRect chip(rtl ? width() - margin - sz.width() : margin, height() - margin - sz.height(), sz.width(), sz.height());
		if (chip.intersects(exposed)) {
			painter.setPen(QPen(colors.border, 1.0));
			painter.setBrush(colors.panelRaised);
			painter.drawRoundedRect(QRectF(chip).adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
			painter.setPen(colors.textMuted);
			painter.drawText(chip, Qt::AlignCenter, shown);
		}
	}

	if (hasFocus()) {
		painter.setPen(QPen(colors.focus, std::max(2, tokens.metrics.focusWidth * 2)));
		painter.setBrush(Qt::NoBrush);
		painter.drawRect(rect().adjusted(1, 1, -2, -2));
	}
}

void LevelScriptGraphView::mousePressEvent(QMouseEvent* event)
{
	setFocus(Qt::MouseFocusReason);
	const QPointF pos = event->position();
	const QRectF mini = minimapRect();
	if (event->button() == Qt::LeftButton && !mini.isNull() && mini.contains(pos)) {
		m_drag = Drag::Minimap;
		panFromMinimap(pos);
		event->accept();
		return;
	}
	if (event->button() == Qt::MiddleButton || (event->button() == Qt::LeftButton && nodeAt(pos) < 0)) {
		m_drag = Drag::Pan;
		m_dragOrigin = pos;
		m_dragStart = m_pan;
		m_dragMoved = false;
		m_backgroundPress = event->button() == Qt::LeftButton;
		setCursor(Qt::ClosedHandCursor);
		event->accept();
		return;
	}
	if (event->button() == Qt::LeftButton) {
		const int idx = nodeAt(pos);
		selectIndex(idx, false);
		m_drag = Drag::Node;
		m_dragOrigin = pos;
		m_dragStart = nodePosition(idx);
		m_dragMoved = false;
		event->accept();
		return;
	}
	QWidget::mousePressEvent(event);
}

void LevelScriptGraphView::mouseMoveEvent(QMouseEvent* event)
{
	const QPointF pos = event->position();
	if (m_drag == Drag::Minimap) {
		panFromMinimap(pos);
		event->accept();
		return;
	}
	if (m_drag == Drag::Pan) {
		if (!m_dragMoved && QLineF(pos, m_dragOrigin).length() < 3.0) {
			return;
		}
		m_pan = m_dragStart + (pos - m_dragOrigin);
		m_dragMoved = true;
		m_partialFit = false;
		update();
		event->accept();
		return;
	}
	if (m_drag == Drag::Node && m_selected >= 0) {
		QPointF delta = (pos - m_dragOrigin) / m_zoom;
		if (!m_dragMoved && std::hypot(delta.x(), delta.y()) * m_zoom < 3.0) {
			return;
		}
		m_dragMoved = true;
		if (rightToLeft()) {
			delta.rx() = -delta.x();
		}
		m_moved.insert(m_graph.nodes.at(m_selected).id, m_dragStart + delta);
		update();
		event->accept();
		return;
	}
	const int h = nodeAt(pos);
	if (h != m_hover) {
		m_hover = h;
		setCursor(h >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
		update();
	}
	QWidget::mouseMoveEvent(event);
}

void LevelScriptGraphView::mouseReleaseEvent(QMouseEvent* event)
{
	if (m_drag != Drag::None) {
		const bool clear = m_drag == Drag::Pan && m_backgroundPress && !m_dragMoved && event->button() == Qt::LeftButton;
		m_drag = Drag::None;
		m_backgroundPress = false;
		unsetCursor();
		if (clear) {
			selectIndex(-1, false);
		}
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void LevelScriptGraphView::mouseDoubleClickEvent(QMouseEvent* event)
{
	const int idx = nodeAt(event->position());
	if (idx >= 0) {
		activateNode(idx);
		event->accept();
		return;
	}
	fitToView();
	event->accept();
}

void LevelScriptGraphView::wheelEvent(QWheelEvent* event)
{
	const double steps = event->angleDelta().y() / 120.0;
	if (steps == 0.0) {
		QWidget::wheelEvent(event);
		return;
	}
	setZoomAround(m_zoom * std::pow(1.12, steps), event->position());
	event->accept();
}

void LevelScriptGraphView::moveSelection(int key)
{
	if (m_graph.nodes.isEmpty()) {
		return;
	}
	if (m_selected < 0) {
		selectIndex(0);
		return;
	}
	const QRectF cur = sceneRect(m_selected);
	const bool upstream = (key == Qt::Key_Left) != rightToLeft();
	int best = -1;
	double bestDist = std::numeric_limits<double>::max();
	if ((key == Qt::Key_Left || key == Qt::Key_Right) && m_selected < m_edgesIn.size()) {
		for (int e : upstream ? m_edgesIn.at(m_selected) : m_edgesOut.at(m_selected)) {
			const int target = indexOf(upstream ? m_graph.edges.at(e).fromNode : m_graph.edges.at(e).toNode);
			if (target < 0) {
				continue;
			}
			const double d = std::abs(sceneRect(target).center().y() - cur.center().y());
			if (d < bestDist) {
				bestDist = d;
				best = target;
			}
		}
	}
	if (best < 0) {
		for (int i = 0; i < m_graph.nodes.size(); ++i) {
			if (i == m_selected) {
				continue;
			}
			const QPointF delta = sceneRect(i).center() - cur.center();
			const bool match = (key == Qt::Key_Left && delta.x() < -8.0)
				|| (key == Qt::Key_Right && delta.x() > 8.0)
				|| (key == Qt::Key_Up && delta.y() < -8.0)
				|| (key == Qt::Key_Down && delta.y() > 8.0);
			if (!match) {
				continue;
			}
			const double primary = (key == Qt::Key_Left || key == Qt::Key_Right) ? std::abs(delta.x()) : std::abs(delta.y());
			const double cross = (key == Qt::Key_Left || key == Qt::Key_Right) ? std::abs(delta.y()) : std::abs(delta.x());
			const double score = primary + cross * 2.2;
			if (score < bestDist) {
				bestDist = score;
				best = i;
			}
		}
	}
	if (best >= 0) {
		selectIndex(best);
	}
}

void LevelScriptGraphView::keyPressEvent(QKeyEvent* event)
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
			activateNode(m_selected);
			event->accept();
			return;
		}
		break;
	case Qt::Key_F:
		if (event->modifiers().testFlag(Qt::ShiftModifier)) {
			showWholeGraph();
		} else {
			fitToView();
		}
		event->accept();
		return;
	case Qt::Key_Plus:
	case Qt::Key_Equal:
		zoomBy(1.18);
		event->accept();
		return;
	case Qt::Key_Minus:
		zoomBy(1.0 / 1.18);
		event->accept();
		return;
	case Qt::Key_0:
		resetLayout();
		event->accept();
		return;
	case Qt::Key_Menu:
		if (m_selected >= 0) {
			showNodeMenu(m_selected);
			event->accept();
			return;
		}
		break;
	case Qt::Key_F10:
		if (event->modifiers().testFlag(Qt::ShiftModifier) && m_selected >= 0) {
			showNodeMenu(m_selected);
			event->accept();
			return;
		}
		break;
	default:
		break;
	}
	QWidget::keyPressEvent(event);
}

void LevelScriptGraphView::contextMenuEvent(QContextMenuEvent* event)
{
	const int idx = event->reason() == QContextMenuEvent::Mouse ? nodeAt(event->pos()) : m_selected;
	if (idx >= 0) {
		selectIndex(idx, false);
	}
	showMenu(event->globalPos(), idx);
	event->accept();
}

void LevelScriptGraphView::showMenu(const QPoint& globalPos, int index)
{
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("levelScriptGraphMenu"));
	if (index >= 0 && index < m_graph.nodes.size()) {
		const LevelScriptGraphNode& n = m_graph.nodes.at(index);
		if (!n.scriptPath.isEmpty() && n.line > 0) {
			QAction* openCode = menu.addAction(studioIcon(QStringLiteral("code")), tr("Open in Code (line %1)").arg(n.line));
			connect(openCode, &QAction::triggered, this, [this, n]() {
				Q_EMIT openInCodeRequested(n.scriptPath, n.archivePath, n.virtualPath, n.line, std::max(1, n.column));
			});
		}
		if (n.kind == LevelScriptGraphNodeKind::MissingFunction && n.canCreateFunction) {
			QAction* create = menu.addAction(studioIcon(QStringLiteral("plus")), tr("Create Function Stub (%1)").arg(n.qualifiedName));
			connect(create, &QAction::triggered, this, [this, name = n.qualifiedName]() {
				Q_EMIT createFunctionRequested(name);
			});
		}
		if (n.kind == LevelScriptGraphNodeKind::Function || n.kind == LevelScriptGraphNodeKind::ExternalFunction) {
			QAction* assign = menu.addAction(studioIcon(QStringLiteral("link")), tr("Assign Selected Entity's call Key to %1").arg(n.title));
			connect(assign, &QAction::triggered, this, [this, qname = n.qualifiedName]() {
				Q_EMIT assignFunctionToSelectionRequested(qname);
			});
		}
		if (!n.entityIds.isEmpty()) {
			const int count = static_cast<int>(n.entityIds.size());
			QAction* selectEnts = menu.addAction(studioIcon(QStringLiteral("crosshair")),
				count == 1 ? tr("Select & Frame Entity in Map") : tr("Select & Frame %n Entities in Map", nullptr, count));
			connect(selectEnts, &QAction::triggered, this, [this, ids = n.entityIds]() {
				Q_EMIT selectEntitiesRequested(ids, true);
			});
		}
		QAction* focus = menu.addAction(studioIcon(QStringLiteral("filter")), tr("Focus This Flow"));
		connect(focus, &QAction::triggered, this, [this, id = n.id]() {
			Q_EMIT focusNodeRequested(id);
		});
		QAction* copy = menu.addAction(studioIcon(QStringLiteral("copy")), tr("Copy Name"));
		connect(copy, &QAction::triggered, this, [text = n.qualifiedName.isEmpty() ? n.title : n.qualifiedName]() {
			QApplication::clipboard()->setText(text);
		});
		menu.addSeparator();
	}
	QAction* fit = menu.addAction(studioIcon(QStringLiteral("frame")), tr("Fit Flow to View"));
	connect(fit, &QAction::triggered, this, &LevelScriptGraphView::fitToView);
	QAction* whole = menu.addAction(studioIcon(QStringLiteral("search")), tr("Show Whole Graph"));
	connect(whole, &QAction::triggered, this, &LevelScriptGraphView::showWholeGraph);
	QAction* reset = menu.addAction(studioIcon(QStringLiteral("refresh")), tr("Reset Node Positions"));
	reset->setEnabled(hasDraggedNodes());
	connect(reset, &QAction::triggered, this, &LevelScriptGraphView::resetLayout);
	menu.exec(globalPos);
}

void LevelScriptGraphView::focusInEvent(QFocusEvent* event)
{
	QWidget::focusInEvent(event);
	update();
	if (m_selected >= 0) {
		QAccessibleEvent ev(this, QAccessible::Focus);
		ev.setChild(m_selected);
		QAccessible::updateAccessibility(&ev);
	}
}

void LevelScriptGraphView::focusOutEvent(QFocusEvent* event)
{
	QWidget::focusOutEvent(event);
	update();
}

void LevelScriptGraphView::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	if (m_fitPending && width() > 0 && height() > 0) {
		fitToView();
	}
}

void LevelScriptGraphView::changeEvent(QEvent* event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange
		|| event->type() == QEvent::LayoutDirectionChange) {
		if (std::abs(textZoom() - m_fitTextZoom) > 1e-3 && !m_graph.nodes.isEmpty()) {
			fitToView();
		} else {
			update();
		}
	}
}

bool LevelScriptGraphView::event(QEvent* event)
{
	if (event->type() == QEvent::ToolTip) {
		auto* help = static_cast<QHelpEvent*>(event);
		const int idx = nodeAt(help->pos());
		if (idx >= 0 && idx < m_graph.nodes.size()) {
			const LevelScriptGraphNode& n = m_graph.nodes.at(idx);
			QToolTip::showText(help->globalPos(), n.detail.isEmpty() ? n.title : n.detail, this, nodeRect(idx));
		} else {
			QToolTip::hideText();
		}
		return true;
	}
	return QWidget::event(event);
}

} // namespace slopstudio
