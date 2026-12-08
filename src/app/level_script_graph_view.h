#pragma once

// Interactive graphical node chart for idTech4 map scripts.
//
// Draws a LevelScriptGraph (core/level_script_graph.h) as layered cards,
// swimlane clusters, typed ports, and directional Bezier wires. Follows the
// same visual language, theme tokens, keyboard navigation, RTL mirroring, and
// screen-reader accessibility patterns as MaterialGraphView.

#include "core/level_script_graph.h"

#include <QAccessible>
#include <QHash>
#include <QPointF>
#include <QSet>
#include <QWidget>

namespace slopstudio {

class LevelScriptGraphView final : public QWidget {
	Q_OBJECT

public:
	explicit LevelScriptGraphView(QWidget* parent = nullptr);
	~LevelScriptGraphView() override;

	void setGraph(const LevelScriptGraph& graph, const QString& layoutKey);
	void clearGraph(const QString& message);
	[[nodiscard]] const LevelScriptGraph& graph() const { return m_graph; }

	[[nodiscard]] QString selectedNodeId() const;
	[[nodiscard]] int selectedIndex() const { return m_selected; }
	void selectNode(const QString& nodeId, bool ensureInView = true);
	void selectIndex(int index, bool ensureInView = true);

	void fitToView();
	void showWholeGraph();
	void resetLayout();
	void zoomBy(double factor);
	[[nodiscard]] double zoom() const { return m_zoom; }
	[[nodiscard]] bool hasDraggedNodes() const { return !m_moved.isEmpty(); }
	[[nodiscard]] bool showsPartOfGraph() const { return m_partialFit; }

	// Accessibility & test helpers.
	[[nodiscard]] int nodeCount() const { return static_cast<int>(m_graph.nodes.size()); }
	[[nodiscard]] QRect nodeRect(int index) const;
	[[nodiscard]] QString nodeAccessibleName(int index) const;
	[[nodiscard]] QString nodeAccessibleDescription(int index) const;
	QAccessibleInterface* accessibleChild(int index) const;
	[[nodiscard]] int accessibleChildIndex(const QAccessibleInterface* child) const;
	void activateNode(int index);
	void showNodeMenu(int index);
	void announce(const QString& message);

Q_SIGNALS:
	void selectionChanged(const QString& nodeId);
	void nodeActivated(const QString& nodeId);
	void openInCodeRequested(const QString& path, const QString& archivePath, const QString& virtualPath, int line, int column);
	void selectEntitiesRequested(const QVector<int>& entityIds, bool frame);
	void createFunctionRequested(const QString& functionName);
	void focusNodeRequested(const QString& nodeId);
	void assignFunctionToSelectionRequested(const QString& qualifiedName);

protected:
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void mouseDoubleClickEvent(QMouseEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void contextMenuEvent(QContextMenuEvent* event) override;
	void focusInEvent(QFocusEvent* event) override;
	void focusOutEvent(QFocusEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
	void changeEvent(QEvent* event) override;
	bool event(QEvent* event) override;

private:
	[[nodiscard]] int indexOf(const QString& nodeId) const { return m_indexById.value(nodeId, -1); }
	[[nodiscard]] QPointF nodePosition(int index) const;
	[[nodiscard]] QRectF sceneRect(int index) const;
	[[nodiscard]] QRectF clusterSceneRect(int index) const;
	[[nodiscard]] QPointF toWidget(const QPointF& scene) const;
	[[nodiscard]] QPointF toScene(const QPointF& widget) const;
	[[nodiscard]] int nodeAt(const QPointF& widget) const;
	[[nodiscard]] QRectF contentsRect() const;
	[[nodiscard]] QRectF minimapRect() const;
	[[nodiscard]] bool rightToLeft() const { return layoutDirection() == Qt::RightToLeft; }

	void rebuildIndex();
	void recomputeHighlight();
	void ensureVisible(int index);
	void moveSelection(int key);
	void setZoomAround(double zoom, const QPointF& anchor);
	void panFromMinimap(const QPointF& widgetPos);
	void showMenu(const QPoint& globalPos, int index);
	void notifySelection();
	void resetAccessibleChildren();

	LevelScriptGraph m_graph;
	QHash<QString, int> m_indexById;
	QVector<QVector<int>> m_edgesIn;
	QVector<QVector<int>> m_edgesOut;
	QSet<int> m_highlightedNodes;
	QSet<int> m_highlightedEdges;

	QString m_layoutKey;
	QHash<QString, QPointF> m_moved;
	QString m_message;

	int m_selected = -1;
	int m_hover = -1;
	QPointF m_pan;
	double m_zoom = 1.0;
	bool m_fitPending = true;
	bool m_partialFit = false;
	double m_fitTextZoom = 1.0;

	enum class Drag {
		None,
		Pan,
		Node,
		Minimap,
	};
	Drag m_drag = Drag::None;
	QPointF m_dragOrigin;
	QPointF m_dragStart;
	bool m_dragMoved = false;
	bool m_backgroundPress = false;

	mutable QHash<int, QAccessible::Id> m_accessibleChildren;
};

} // namespace slopstudio
