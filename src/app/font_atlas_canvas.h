#pragma once

#include "core/font_atlas.h"

#include <QColor>
#include <QPoint>
#include <QPointF>
#include <QRect>
#include <QSet>
#include <QWidget>

namespace slopstudio {

enum class FontAtlasViewChannel {
	Rgba,
	WhiteOnDark,
	AlphaOnly,
	RgbOnly,
};

// Interactive zoomable/pannable atlas viewport for inspecting and directly
// editing glyph UV bounding rectangles on a font atlas page.
class FontAtlasCanvas final : public QWidget {
	Q_OBJECT

public:
	explicit FontAtlasCanvas(QWidget* parent = nullptr);

	void setDocument(const FontAtlasDocument* document);
	void setActivePage(int pageIndex);
	[[nodiscard]] int activePage() const { return m_pageIndex; }

	void setSelectedGlyph(int glyphIndex);
	[[nodiscard]] int selectedGlyph() const { return m_selectedGlyph; }

	void setProblemGlyphs(const QSet<int>& glyphIndices);

	void setZoom(double zoom);
	[[nodiscard]] double zoom() const { return m_zoom; }
	void zoomToFit();
	void zoomToActual();
	void centerOnGlyph(int glyphIndex);

	void setChannelMode(FontAtlasViewChannel mode);
	[[nodiscard]] FontAtlasViewChannel channelMode() const { return m_channelMode; }

	void setShowCheckerboard(bool show);
	[[nodiscard]] bool showCheckerboard() const { return m_showCheckerboard; }

	void setShowPixelGrid(bool show);
	[[nodiscard]] bool showPixelGrid() const { return m_showPixelGrid; }

	void setShowGlyphBoxes(bool show);
	[[nodiscard]] bool showGlyphBoxes() const { return m_showGlyphBoxes; }

	void setShowOverlaps(bool show);
	[[nodiscard]] bool showOverlaps() const { return m_showOverlaps; }

	void setHighContrast(bool enabled);

	void invalidatePageCache();

	[[nodiscard]] QSize sizeHint() const override { return {640, 420}; }
	[[nodiscard]] QSize minimumSizeHint() const override { return {260, 180}; }

Q_SIGNALS:
	void glyphSelected(int glyphIndex);
	void glyphRectPreviewed(int glyphIndex, const QRect& rect);
	void glyphRectCommitted(int glyphIndex, const QRect& oldRect, const QRect& newRect);
	void zoomChanged(double zoom);
	void hoverTexelChanged(int x, int y, bool inside);

protected:
	void paintEvent(QPaintEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void leaveEvent(QEvent* event) override;

private:
	enum class DragMode {
		None,
		Pan,
		MoveRect,
		ResizeHandle,
		DrawNewRect,
	};

	[[nodiscard]] QImage currentPageImage() const;
	[[nodiscard]] QSize currentPageSize() const;
	[[nodiscard]] QRectF imageToWidgetRect(const QRect& imgRect) const;
	[[nodiscard]] QPointF imageToWidget(const QPointF& imgPt) const;
	[[nodiscard]] QPointF widgetToImage(const QPointF& widgetPt) const;
	[[nodiscard]] int hitTestHandle(const QPointF& widgetPt, const QRect& glyphRect) const;
	[[nodiscard]] int hitTestGlyph(const QPointF& imgPt) const;
	void rebuildDisplayImage();
	void clampPan();

	const FontAtlasDocument* m_document = nullptr;
	int m_pageIndex = 0;
	int m_selectedGlyph = -1;
	QSet<int> m_problemGlyphs;

	double m_zoom = 2.0;
	bool m_hasFitted = false;
	QPointF m_pan{0.0, 0.0};

	FontAtlasViewChannel m_channelMode = FontAtlasViewChannel::Rgba;
	bool m_showCheckerboard = true;
	bool m_showPixelGrid = true;
	bool m_showGlyphBoxes = true;
	bool m_showOverlaps = true;
	bool m_highContrast = false;

	QImage m_cachedDisplayImage;
	bool m_cacheDirty = true;

	DragMode m_dragMode = DragMode::None;
	int m_dragHandle = -1;
	QPointF m_dragStartWidget;
	QPointF m_dragStartPan;
	QPoint m_dragStartTexel;
	QRect m_dragOriginRect;
	QRect m_dragPreviewRect;

	QPoint m_hoverTexel{-1, -1};
	bool m_hoverInside = false;
};

// Magnified single-glyph typographic metric preview showing baseline,
// ascender, descender, horizOffset (left bearing), top, and xSkip advance.
class FontGlyphPreviewWidget final : public QWidget {
	Q_OBJECT

public:
	explicit FontGlyphPreviewWidget(QWidget* parent = nullptr);

	void setDocument(const FontAtlasDocument* document);
	void setSelectedGlyph(int glyphIndex);

	[[nodiscard]] QSize sizeHint() const override { return {260, 128}; }
	[[nodiscard]] QSize minimumSizeHint() const override { return {180, 104}; }

protected:
	void paintEvent(QPaintEvent* event) override;

private:
	const FontAtlasDocument* m_document = nullptr;
	int m_selectedGlyph = -1;
};

// Compact, keyboard-accessible interactive character map rendered via QPainter.
class FontCharacterGridWidget final : public QWidget {
	Q_OBJECT

public:
	enum class FilterMode {
		All,
		ActiveOnly,
		PrintableAscii,
		IssuesOnly,
	};

	explicit FontCharacterGridWidget(QWidget* parent = nullptr);

	void setDocument(const FontAtlasDocument* document);
	void setSelectedGlyph(int glyphIndex);
	void setProblemGlyphs(const QSet<int>& glyphIndices);
	void setFilterMode(FilterMode mode);
	[[nodiscard]] FilterMode filterMode() const { return m_filterMode; }

	[[nodiscard]] QSize sizeHint() const override { return {520, 168}; }
	[[nodiscard]] QSize minimumSizeHint() const override { return {260, 110}; }

Q_SIGNALS:
	void glyphSelected(int glyphIndex);

protected:
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;

private:
	void rebuildVisibleList();
	[[nodiscard]] int columnsCount() const;
	[[nodiscard]] int cellSize() const { return 30; }
	[[nodiscard]] int maxScrollY() const;
	[[nodiscard]] int indexAtPos(const QPoint& pos) const;
	void ensureVisible(int visibleSlot);

	const FontAtlasDocument* m_document = nullptr;
	int m_selectedGlyph = -1;
	QSet<int> m_problemGlyphs;
	FilterMode m_filterMode = FilterMode::PrintableAscii;
	QVector<int> m_visibleGlyphs;
	int m_scrollY = 0;
	int m_hoverSlot = -1;
};

} // namespace slopstudio
