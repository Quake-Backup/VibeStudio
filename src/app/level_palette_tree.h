#pragma once

#include "app/map_viewport.h"

#include <QApplication>
#include <QDrag>
#include <QListWidget>
#include <QMimeData>
#include <QMouseEvent>
#include <QTreeWidget>

namespace slopstudio {

// A Levels browser list whose rows drag out as what they place: entity
// classes, Doom thing types, models and sounds, each row carrying its payload
// ("entity:light", "thing:3004", "model:progs/...", "sound:sound/...") in
// Qt::UserRole. The map views and the camera take the drop.
class MapPaletteTree final : public QTreeWidget {
public:
	using QTreeWidget::QTreeWidget;

protected:
	// Only ever a copy: a move that the viewport accepted, with Shift held,
	// would have the view take the row out of the palette.
	void startDrag(Qt::DropActions supportedActions) override
	{
		QTreeWidget::startDrag(supportedActions & Qt::CopyAction);
	}

	[[nodiscard]] QStringList mimeTypes() const override
	{
		return {QString::fromLatin1(kMapPaletteMimeType)};
	}

	[[nodiscard]] QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override
	{
		auto* data = new QMimeData;
		for (const QTreeWidgetItem* item : items) {
			const QString payload = item->data(0, Qt::UserRole).toString();
			if (!payload.isEmpty()) {
				data->setData(QString::fromLatin1(kMapPaletteMimeType), payload.toUtf8());
				break;
			}
		}
		return data;
	}
};

// The Textures browser's icon grid: keeps QListView::Static layout so tiles
// never drift, while dragging a tile onto the 3D camera paints that face or
// patch directly (and dropping onto a 2D view applies it to the selection).
class MapTextureList final : public QListWidget {
public:
	using QListWidget::QListWidget;

	[[nodiscard]] QMimeData* textureMimeData(const QList<QListWidgetItem*>& items) const
	{
		return mimeData(items);
	}

protected:
	void mousePressEvent(QMouseEvent* event) override
	{
		if (event->button() == Qt::LeftButton) {
			m_dragStart = event->position().toPoint();
			QListWidgetItem* item = itemAt(m_dragStart);
			m_dragPending = item && item->flags().testFlag(Qt::ItemIsSelectable) && !item->data(Qt::UserRole).toString().trimmed().isEmpty();
		} else {
			m_dragPending = false;
		}
		QListWidget::mousePressEvent(event);
	}

	void mouseMoveEvent(QMouseEvent* event) override
	{
		if (m_dragPending && event->buttons().testFlag(Qt::LeftButton)
			&& (event->position().toPoint() - m_dragStart).manhattanLength() >= QApplication::startDragDistance()) {
			m_dragPending = false;
			if (QListWidgetItem* item = itemAt(m_dragStart); item && item->flags().testFlag(Qt::ItemIsSelectable)) {
				startDrag(Qt::CopyAction);
				event->accept();
				return;
			}
		}
		QListWidget::mouseMoveEvent(event);
	}

	void mouseReleaseEvent(QMouseEvent* event) override
	{
		m_dragPending = false;
		QListWidget::mouseReleaseEvent(event);
	}

	void startDrag(Qt::DropActions supportedActions) override
	{
		QList<QListWidgetItem*> items = selectedItems();
		if (items.isEmpty() && currentItem()) {
			items << currentItem();
		}
		QMimeData* data = mimeData(items);
		if (!data || !data->hasFormat(QString::fromLatin1(kMapPaletteMimeType))) {
			delete data;
			return;
		}
		auto* drag = new QDrag(this);
		drag->setMimeData(data);
		if (!items.isEmpty() && !items.first()->icon().isNull()) {
			const QPixmap pixmap = items.first()->icon().pixmap(iconSize());
			if (!pixmap.isNull()) {
				drag->setPixmap(pixmap);
				drag->setHotSpot(pixmap.rect().center());
			}
		}
		drag->exec(supportedActions & Qt::CopyAction, Qt::CopyAction);
	}

	[[nodiscard]] QStringList mimeTypes() const override
	{
		return {QString::fromLatin1(kMapPaletteMimeType)};
	}

	[[nodiscard]] QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override
	{
		auto* data = new QMimeData;
		for (const QListWidgetItem* item : items) {
			if (!item || !item->flags().testFlag(Qt::ItemIsSelectable)) {
				continue;
			}
			const QString texture = item->data(Qt::UserRole).toString().trimmed();
			if (!texture.isEmpty()) {
				data->setData(QString::fromLatin1(kMapPaletteMimeType), (QStringLiteral("texture:") + texture).toUtf8());
				break;
			}
		}
		return data;
	}

private:
	QPoint m_dragStart;
	bool m_dragPending = false;
};

} // namespace slopstudio
