#pragma once

// Interactive node graph editor for Effects Studio (core/fx_graph.h).
// Visualises stages, appearance, emission, motion, size curves, colour ramps
// and events wired into the Effect Output node. Every edit produces an
// FxGraphEdit applied cleanly to the script text so graph, text, timeline and
// 3D playback always agree.

#include "core/fx_graph.h"

#include <QHash>
#include <QImage>
#include <QPointF>
#include <QWidget>

namespace slopstudio {

class FxGraphView final : public QWidget {
	Q_OBJECT

public:
	explicit FxGraphView(QWidget* parent = nullptr);

	void setGraph(const FxGraph& graph, const QString& layoutKey, const QVector<FxGraphIdMove>& idMoves = {});
	void clearGraph(const QString& message);
	[[nodiscard]] const FxGraph& graph() const { return m_graph; }

	void setThumbnails(const QHash<QString, QImage>& thumbnails);
	void setReadOnly(bool readOnly);
	[[nodiscard]] bool isReadOnly() const { return m_readOnly; }
	void setSoloStage(int stageIndex);
	[[nodiscard]] int soloStage() const { return m_soloStage; }

	[[nodiscard]] QString selectedNode() const;
	void selectNode(const QString& nodeId);
	void selectIndex(int index);
	[[nodiscard]] int selectedIndex() const { return m_selected; }

	void fitToView();
	void showWholeGraph();
	void resetLayout();
	void zoomBy(double factor);
	[[nodiscard]] double zoom() const { return m_zoom; }
	[[nodiscard]] int nodeCount() const { return static_cast<int>(m_graph.nodes.size()); }

Q_SIGNALS:
	void selectionChanged(const QString& nodeId);
	void editRequested(const FxGraphEdit& edit);
	void nodeActivated(const QString& nodeId);
	void showTextRequested(int line);
	void openMaterialRequested(const QString& reference);
	void soloStageRequested(int stageIndex);

protected:
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void mouseDoubleClickEvent(QMouseEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void contextMenuEvent(QContextMenuEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
	void changeEvent(QEvent* event) override;

private:
	[[nodiscard]] int indexOf(const QString& nodeId) const { return m_indexById.value(nodeId, -1); }
	[[nodiscard]] QPointF nodePosition(int index) const;
	[[nodiscard]] QRectF sceneRect(int index) const;
	[[nodiscard]] QPointF portPoint(int index, int port, bool output) const;
	[[nodiscard]] int portIndex(int node, const QString& portId, bool output) const;
	[[nodiscard]] QPointF toWidget(const QPointF& scene) const;
	[[nodiscard]] QPointF toScene(const QPointF& widget) const;
	[[nodiscard]] int nodeAt(const QPointF& widget) const;
	[[nodiscard]] QRectF contentsRect() const;
	void setZoomAround(double zoom, const QPointF& anchor);
	void ensureVisible(int index);
	void moveSelection(int key);
	void showContextMenuAt(const QPoint& globalPos, int nodeIndex);
	void rebuildIndex();

	FxGraph m_graph;
	QHash<QString, int> m_indexById;
	QVector<QVector<int>> m_linksIn;
	QVector<QVector<int>> m_linksOut;
	QString m_layoutKey;
	QHash<QString, QPointF> m_moved;
	QHash<QString, QImage> m_thumbnails;
	QString m_message;
	bool m_readOnly = false;
	int m_soloStage = -1;
	int m_selected = -1;
	int m_hover = -1;
	QPointF m_pan;
	double m_zoom = 1.0;
	bool m_fitPending = true;

	enum class Drag { None, Pan, Node };
	Drag m_drag = Drag::None;
	QPointF m_dragOrigin;
	QPointF m_dragStart;
	bool m_dragMoved = false;
};

} // namespace slopstudio
