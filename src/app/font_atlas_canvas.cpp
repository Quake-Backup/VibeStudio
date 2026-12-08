#include "app/font_atlas_canvas.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace slopstudio {
namespace {

QString glyphDisplayLabel(quint32 code)
{
	if (code == 32) {
		return QStringLiteral("SP");
	}
	if (code >= 33 && code <= 126) {
		return QString(QChar(code));
	}
	if (code >= 160 && code <= 255) {
		return QString(QChar(code));
	}
	return QStringLiteral("%1").arg(code, 2, 16, QLatin1Char('0')).toUpper();
}

QImage convertForChannelView(const QImage& source, FontAtlasViewChannel mode)
{
	if (source.isNull()) {
		return {};
	}
	QImage rgba = source.convertToFormat(QImage::Format_RGBA8888);
	if (mode == FontAtlasViewChannel::Rgba) {
		return rgba;
	}
	for (int y = 0; y < rgba.height(); ++y) {
		uchar* row = rgba.scanLine(y);
		for (int x = 0; x < rgba.width(); ++x) {
			const uchar r = row[x * 4 + 0];
			const uchar g = row[x * 4 + 1];
			const uchar b = row[x * 4 + 2];
			const uchar a = row[x * 4 + 3];
			if (mode == FontAtlasViewChannel::WhiteOnDark) {
				row[x * 4 + 0] = 248;
				row[x * 4 + 1] = 250;
				row[x * 4 + 2] = 252;
				row[x * 4 + 3] = a;
			} else if (mode == FontAtlasViewChannel::AlphaOnly) {
				row[x * 4 + 0] = a;
				row[x * 4 + 1] = a;
				row[x * 4 + 2] = a;
				row[x * 4 + 3] = 255;
			} else if (mode == FontAtlasViewChannel::RgbOnly) {
				row[x * 4 + 0] = r;
				row[x * 4 + 1] = g;
				row[x * 4 + 2] = b;
				row[x * 4 + 3] = 255;
			}
		}
	}
	return rgba;
}

} // namespace

// ---------------------------------------------------------------------------
// FontAtlasCanvas
// ---------------------------------------------------------------------------

FontAtlasCanvas::FontAtlasCanvas(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("fontAtlasCanvas"));
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font atlas canvas"));
	setAccessibleDescription(QCoreApplication::translate("SlopStudioFontEditor", "Displays the active font atlas page with interactive glyph bounding rectangles. Drag a selected glyph to move or resize its UV crop; scroll to zoom; middle-drag to pan."));
}

void FontAtlasCanvas::setDocument(const FontAtlasDocument* document)
{
	m_document = document;
	m_cacheDirty = true;
	if (!m_document || m_pageIndex >= m_document->pages.size()) {
		m_pageIndex = 0;
	}
	if (!m_hasFitted && m_document && !currentPageSize().isEmpty() && width() > 20 && height() > 20) {
		zoomToFit();
	}
	update();
}

void FontAtlasCanvas::setActivePage(int pageIndex)
{
	const int maxPage = m_document ? std::max(0, static_cast<int>(m_document->pages.size()) - 1) : 0;
	const int clamped = std::clamp(pageIndex, 0, maxPage);
	if (m_pageIndex == clamped && !m_cacheDirty) {
		return;
	}
	m_pageIndex = clamped;
	m_cacheDirty = true;
	update();
}

void FontAtlasCanvas::setSelectedGlyph(int glyphIndex)
{
	if (m_selectedGlyph == glyphIndex) {
		return;
	}
	m_selectedGlyph = glyphIndex;
	update();
}

void FontAtlasCanvas::setProblemGlyphs(const QSet<int>& glyphIndices)
{
	m_problemGlyphs = glyphIndices;
	update();
}

void FontAtlasCanvas::setZoom(double zoom)
{
	const double clamped = std::clamp(zoom, 0.25, 32.0);
	if (std::abs(m_zoom - clamped) < 1e-4) {
		return;
	}
	m_zoom = clamped;
	m_hasFitted = true;
	clampPan();
	emit zoomChanged(m_zoom);
	update();
}

void FontAtlasCanvas::zoomToFit()
{
	const QSize ps = currentPageSize();
	if (ps.isEmpty() || width() <= 32 || height() <= 32) {
		m_hasFitted = false;
		return;
	}
	const double sx = static_cast<double>(width() - 40) / static_cast<double>(ps.width());
	const double sy = static_cast<double>(height() - 48) / static_cast<double>(ps.height());
	m_zoom = std::clamp(std::min(sx, sy), 0.25, 16.0);
	m_pan = QPointF(0.0, 0.0);
	m_hasFitted = false;
	emit zoomChanged(m_zoom);
	update();
}

void FontAtlasCanvas::zoomToActual()
{
	m_pan = QPointF(0.0, 0.0);
	setZoom(1.0);
}

void FontAtlasCanvas::centerOnGlyph(int glyphIndex)
{
	if (!m_document || glyphIndex < 0 || glyphIndex >= m_document->glyphs.size()) {
		return;
	}
	const FontAtlasGlyph& g = m_document->glyphs.at(glyphIndex);
	if (g.pageIndex >= 0 && g.pageIndex < m_document->pages.size() && g.pageIndex != m_pageIndex) {
		setActivePage(g.pageIndex);
	}
	const QSize ps = currentPageSize();
	if (ps.isEmpty()) {
		return;
	}
	const QRect pr = g.pixelRect(ps);
	if (pr.isEmpty()) {
		return;
	}
	const QPointF pageCenter(ps.width() * 0.5, ps.height() * 0.5);
	const QPointF glyphCenter(pr.center().x() + 0.5, pr.center().y() + 0.5);
	m_pan = (pageCenter - glyphCenter) * m_zoom;
	clampPan();
	update();
}

void FontAtlasCanvas::setChannelMode(FontAtlasViewChannel mode)
{
	if (m_channelMode == mode) {
		return;
	}
	m_channelMode = mode;
	m_cacheDirty = true;
	update();
}

void FontAtlasCanvas::setShowCheckerboard(bool show)
{
	m_showCheckerboard = show;
	update();
}

void FontAtlasCanvas::setShowPixelGrid(bool show)
{
	m_showPixelGrid = show;
	update();
}

void FontAtlasCanvas::setShowGlyphBoxes(bool show)
{
	m_showGlyphBoxes = show;
	update();
}

void FontAtlasCanvas::setShowOverlaps(bool show)
{
	m_showOverlaps = show;
	update();
}

void FontAtlasCanvas::setHighContrast(bool enabled)
{
	m_highContrast = enabled;
	update();
}

void FontAtlasCanvas::invalidatePageCache()
{
	m_cacheDirty = true;
	update();
}

QImage FontAtlasCanvas::currentPageImage() const
{
	if (!m_document || m_pageIndex < 0 || m_pageIndex >= m_document->pages.size()) {
		return {};
	}
	return m_document->pages.at(m_pageIndex).image;
}

QSize FontAtlasCanvas::currentPageSize() const
{
	const QImage img = currentPageImage();
	return img.isNull() ? QSize(256, 256) : img.size();
}

QPointF FontAtlasCanvas::imageToWidget(const QPointF& imgPt) const
{
	const QSize ps = currentPageSize();
	const QPointF origin(
		(width() - ps.width() * m_zoom) * 0.5 + m_pan.x(),
		(height() - ps.height() * m_zoom) * 0.5 + m_pan.y());
	return QPointF(origin.x() + imgPt.x() * m_zoom, origin.y() + imgPt.y() * m_zoom);
}

QRectF FontAtlasCanvas::imageToWidgetRect(const QRect& imgRect) const
{
	const QPointF tl = imageToWidget(QPointF(imgRect.left(), imgRect.top()));
	return QRectF(tl.x(), tl.y(), imgRect.width() * m_zoom, imgRect.height() * m_zoom);
}

QPointF FontAtlasCanvas::widgetToImage(const QPointF& widgetPt) const
{
	const QSize ps = currentPageSize();
	const QPointF origin(
		(width() - ps.width() * m_zoom) * 0.5 + m_pan.x(),
		(height() - ps.height() * m_zoom) * 0.5 + m_pan.y());
	return QPointF((widgetPt.x() - origin.x()) / m_zoom, (widgetPt.y() - origin.y()) / m_zoom);
}

int FontAtlasCanvas::hitTestHandle(const QPointF& widgetPt, const QRect& glyphRect) const
{
	if (glyphRect.isEmpty()) {
		return -1;
	}
	const QRectF wr = imageToWidgetRect(glyphRect);
	const double cx = wr.center().x();
	const double cy = wr.center().y();
	const QPointF handles[8] = {
		wr.topLeft(), QPointF(cx, wr.top()), wr.topRight(),
		QPointF(wr.right(), cy), wr.bottomRight(), QPointF(cx, wr.bottom()),
		wr.bottomLeft(), QPointF(wr.left(), cy),
	};
	constexpr double kHitRadius = 7.0;
	for (int i = 0; i < 8; ++i) {
		if (QLineF(widgetPt, handles[i]).length() <= kHitRadius) {
			return i;
		}
	}
	return -1;
}

int FontAtlasCanvas::hitTestGlyph(const QPointF& imgPt) const
{
	if (!m_document) {
		return -1;
	}
	const QSize ps = currentPageSize();
	const QPoint tx(static_cast<int>(std::floor(imgPt.x())), static_cast<int>(std::floor(imgPt.y())));
	int best = -1;
	int bestArea = INT_MAX;
	for (int i = 0; i < m_document->glyphs.size(); ++i) {
		const FontAtlasGlyph& g = m_document->glyphs.at(i);
		if (!g.hasPixels() || g.pageIndex != m_pageIndex) {
			continue;
		}
		const QRect pr = g.pixelRect(ps);
		if (pr.contains(tx)) {
			const int area = pr.width() * pr.height();
			if (area < bestArea) {
				bestArea = area;
				best = i;
			}
		}
	}
	return best;
}

void FontAtlasCanvas::rebuildDisplayImage()
{
	const QImage page = currentPageImage();
	m_cachedDisplayImage = convertForChannelView(page, m_channelMode);
	m_cacheDirty = false;
}

void FontAtlasCanvas::clampPan()
{
	const QSize ps = currentPageSize();
	const double limitX = std::max(120.0, ps.width() * m_zoom * 0.85);
	const double limitY = std::max(120.0, ps.height() * m_zoom * 0.85);
	m_pan.setX(std::clamp(m_pan.x(), -limitX, limitX));
	m_pan.setY(std::clamp(m_pan.y(), -limitY, limitY));
}

void FontAtlasCanvas::paintEvent(QPaintEvent* /*event*/)
{
	if (m_cacheDirty) {
		rebuildDisplayImage();
	}

	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);
	p.setRenderHint(QPainter::SmoothPixmapTransform, false);

	const QColor bg = palette().color(QPalette::Window).darker(118);
	p.fillRect(rect(), bg);

	const QSize ps = currentPageSize();
	const QRectF pageRect = imageToWidgetRect(QRect(QPoint(0, 0), ps));

	// Draw backdrop behind atlas page.
	if (m_showCheckerboard) {
		p.save();
		p.setClipRect(pageRect);
		const int tile = 10;
		const QColor cA = m_highContrast ? QColor(20, 20, 24) : QColor(42, 46, 54);
		const QColor cB = m_highContrast ? QColor(40, 40, 46) : QColor(32, 35, 42);
		const int x0 = static_cast<int>(std::floor(pageRect.left()));
		const int y0 = static_cast<int>(std::floor(pageRect.top()));
		const int x1 = static_cast<int>(std::ceil(pageRect.right()));
		const int y1 = static_cast<int>(std::ceil(pageRect.bottom()));
		for (int y = y0; y < y1; y += tile) {
			for (int x = x0; x < x1; x += tile) {
				const bool even = (((x - x0) / tile) + ((y - y0) / tile)) % 2 == 0;
				p.fillRect(QRect(x, y, tile, tile), even ? cA : cB);
			}
		}
		p.restore();
	} else {
		p.fillRect(pageRect, QColor(18, 20, 24));
	}

	// Draw atlas texture pixels.
	if (!m_cachedDisplayImage.isNull()) {
		p.drawImage(pageRect, m_cachedDisplayImage);
	} else {
		p.setPen(QColor(170, 178, 192));
		p.drawText(pageRect, Qt::AlignCenter, QCoreApplication::translate("SlopStudioFontEditor", "No pixels loaded for this atlas page.\nImport an image or generate from a font."));
	}

	// Pixel grid when zoomed in >= 5x.
	if (m_showPixelGrid && m_zoom >= 5.0) {
		p.setPen(QPen(QColor(255, 255, 255, 28), 1));
		for (int x = 1; x < ps.width(); ++x) {
			const double wx = imageToWidget(QPointF(x, 0)).x();
			if (wx >= 0 && wx <= width()) {
				p.drawLine(QPointF(wx, pageRect.top()), QPointF(wx, pageRect.bottom()));
			}
		}
		for (int y = 1; y < ps.height(); ++y) {
			const double wy = imageToWidget(QPointF(0, y)).y();
			if (wy >= 0 && wy <= height()) {
				p.drawLine(QPointF(pageRect.left(), wy), QPointF(pageRect.right(), wy));
			}
		}
	}

	// Atlas border frame.
	p.setPen(QPen(m_highContrast ? QColor(255, 255, 255) : QColor(86, 94, 110), 1));
	p.setBrush(Qt::NoBrush);
	p.drawRect(pageRect);

	// Draw glyph bounding rectangles.
	if (m_document && m_showGlyphBoxes) {
		const QColor normalBox = m_highContrast ? QColor(110, 210, 255, 190) : QColor(115, 175, 235, 110);
		const QColor warnBox(235, 76, 76, 220);
		const QColor accent(232, 132, 26);

		QFont tagFont = font();
		tagFont.setPointSizeF(std::max(7.0, tagFont.pointSizeF() - 2.0));
		p.setFont(tagFont);

		for (int i = 0; i < m_document->glyphs.size(); ++i) {
			if (i == m_selectedGlyph) {
				continue;
			}
			const FontAtlasGlyph& g = m_document->glyphs.at(i);
			if (!g.hasPixels() || g.pageIndex != m_pageIndex) {
				continue;
			}
			const QRect pr = g.pixelRect(ps);
			if (pr.isEmpty()) {
				continue;
			}
			const QRectF wr = imageToWidgetRect(pr);
			const bool isProblem = m_showOverlaps && m_problemGlyphs.contains(i);
			p.setPen(QPen(isProblem ? warnBox : normalBox, isProblem ? 1.5 : 1.0, isProblem ? Qt::DashLine : Qt::SolidLine));
			p.setBrush(isProblem ? QBrush(QColor(235, 76, 76, 36)) : QBrush(Qt::NoBrush));
			p.drawRect(wr);

			if (m_zoom >= 2.5 && wr.width() >= 18 && wr.height() >= 14) {
				p.setPen(QColor(210, 220, 236, 175));
				p.drawText(wr.adjusted(2, 1, -1, -1), Qt::AlignTop | Qt::AlignLeft, glyphDisplayLabel(g.code));
			}
		}

		// Selected glyph frame + 8 resize handles.
		if (m_selectedGlyph >= 0 && m_selectedGlyph < m_document->glyphs.size()) {
			const FontAtlasGlyph& sel = m_document->glyphs.at(m_selectedGlyph);
			const bool dragging = (m_dragMode == DragMode::MoveRect || m_dragMode == DragMode::ResizeHandle || m_dragMode == DragMode::DrawNewRect);
			const QRect activeRect = dragging ? m_dragPreviewRect : (sel.pageIndex == m_pageIndex ? sel.pixelRect(ps) : QRect());
			if (!activeRect.isEmpty()) {
				const QRectF wr = imageToWidgetRect(activeRect);
				p.setPen(QPen(accent, 2.0));
				p.setBrush(QColor(232, 132, 26, 34));
				p.drawRect(wr);

				// Draw 8 resize handles.
				const double cx = wr.center().x();
				const double cy = wr.center().y();
				const QPointF handles[8] = {
					wr.topLeft(), QPointF(cx, wr.top()), wr.topRight(),
					QPointF(wr.right(), cy), wr.bottomRight(), QPointF(cx, wr.bottom()),
					wr.bottomLeft(), QPointF(wr.left(), cy),
				};
				p.setPen(QPen(QColor(20, 22, 26), 1.0));
				p.setBrush(QColor(255, 255, 255));
				for (const QPointF& hpt : handles) {
					p.drawRect(QRectF(hpt.x() - 3.5, hpt.y() - 3.5, 7.0, 7.0));
				}
			}
		}
	}

	// Floating bottom-left HUD pill.
	QStringList hudParts;
	if (m_document && m_selectedGlyph >= 0 && m_selectedGlyph < m_document->glyphs.size()) {
		const FontAtlasGlyph& g = m_document->glyphs.at(m_selectedGlyph);
		const QRect pr = (m_dragMode == DragMode::MoveRect || m_dragMode == DragMode::ResizeHandle || m_dragMode == DragMode::DrawNewRect)
			? m_dragPreviewRect : g.pixelRect(ps);
		hudParts << QStringLiteral("'%1' U+%2").arg(glyphDisplayLabel(g.code)).arg(g.code, 4, 16, QLatin1Char('0')).toUpper();
		hudParts << QStringLiteral("%1,%2  %3×%4 px").arg(pr.left()).arg(pr.top()).arg(pr.width()).arg(pr.height());
	}
	if (m_hoverInside) {
		hudParts << QStringLiteral("(%1, %2)").arg(m_hoverTexel.x()).arg(m_hoverTexel.y());
	}
	hudParts << QStringLiteral("%1%").arg(qRound(m_zoom * 100.0));
	const QString hudText = hudParts.join(QStringLiteral("  ·  "));

	QFont hudFont = font();
	hudFont.setPointSizeF(std::max(8.5, hudFont.pointSizeF() - 1.0));
	p.setFont(hudFont);
	const QFontMetrics fm(hudFont);
	const QRect pill(10, height() - fm.height() - 16, std::min(width() - 20, fm.horizontalAdvance(hudText) + 18), fm.height() + 8);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(QPen(QColor(255, 255, 255, 36), 1));
	p.setBrush(QColor(18, 20, 26, 215));
	p.drawRoundedRect(pill, 5, 5);
	p.setPen(QColor(232, 236, 244));
	p.drawText(pill.adjusted(9, 0, -9, 0), Qt::AlignVCenter | Qt::AlignLeft, hudText);

	if (hasFocus()) {
		p.setRenderHint(QPainter::Antialiasing, false);
		p.setPen(QPen(palette().color(QPalette::Highlight), 1.5));
		p.setBrush(Qt::NoBrush);
		p.drawRect(rect().adjusted(1, 1, -2, -2));
	}
}

void FontAtlasCanvas::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	if (!m_hasFitted && m_document && !currentPageSize().isEmpty()) {
		zoomToFit();
	}
}

void FontAtlasCanvas::mousePressEvent(QMouseEvent* event)
{
	setFocus(Qt::MouseFocusReason);
	const QPointF pos = event->position();

	if (event->button() == Qt::MiddleButton || event->button() == Qt::RightButton
		|| (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::AltModifier))) {
		m_dragMode = DragMode::Pan;
		m_dragStartWidget = pos;
		m_dragStartPan = m_pan;
		setCursor(Qt::ClosedHandCursor);
		return;
	}

	if (event->button() == Qt::LeftButton && m_document) {
		const QSize ps = currentPageSize();
		const QPointF imgPt = widgetToImage(pos);
		const QPoint texel(
			std::clamp(static_cast<int>(std::floor(imgPt.x())), 0, std::max(0, ps.width() - 1)),
			std::clamp(static_cast<int>(std::floor(imgPt.y())), 0, std::max(0, ps.height() - 1)));

		// Check selected glyph handles first.
		if (m_selectedGlyph >= 0 && m_selectedGlyph < m_document->glyphs.size()) {
			const FontAtlasGlyph& sel = m_document->glyphs.at(m_selectedGlyph);
			if (sel.pageIndex == m_pageIndex && sel.hasPixels()) {
				const QRect selRect = sel.pixelRect(ps);
				const int handle = hitTestHandle(pos, selRect);
				if (handle >= 0) {
					m_dragMode = DragMode::ResizeHandle;
					m_dragHandle = handle;
					m_dragStartTexel = texel;
					m_dragOriginRect = selRect;
					m_dragPreviewRect = selRect;
					return;
				}
				if (selRect.contains(texel) && !event->modifiers().testFlag(Qt::ShiftModifier)) {
					m_dragMode = DragMode::MoveRect;
					m_dragStartTexel = texel;
					m_dragOriginRect = selRect;
					m_dragPreviewRect = selRect;
					setCursor(Qt::SizeAllCursor);
					return;
				}
			}
		}

		// Shift+drag carves a brand-new UV rectangle for the selected glyph.
		if (event->modifiers().testFlag(Qt::ShiftModifier) && m_selectedGlyph >= 0 && m_selectedGlyph < m_document->glyphs.size()) {
			m_dragMode = DragMode::DrawNewRect;
			m_dragStartTexel = texel;
			m_dragOriginRect = m_document->glyphs.at(m_selectedGlyph).pixelRect(ps);
			m_dragPreviewRect = QRect(texel, QSize(1, 1));
			update();
			return;
		}

		// Otherwise select glyph under cursor.
		const int hit = hitTestGlyph(imgPt);
		if (hit >= 0) {
			setSelectedGlyph(hit);
			emit glyphSelected(hit);
		}
	}
}

void FontAtlasCanvas::mouseMoveEvent(QMouseEvent* event)
{
	const QPointF pos = event->position();
	const QSize ps = currentPageSize();
	const QPointF imgPt = widgetToImage(pos);
	const int tx = static_cast<int>(std::floor(imgPt.x()));
	const int ty = static_cast<int>(std::floor(imgPt.y()));
	const bool inside = (tx >= 0 && ty >= 0 && tx < ps.width() && ty < ps.height());
	if (m_hoverInside != inside || m_hoverTexel != QPoint(tx, ty)) {
		m_hoverInside = inside;
		m_hoverTexel = QPoint(tx, ty);
		emit hoverTexelChanged(tx, ty, inside);
		update();
	}

	if (m_dragMode == DragMode::Pan) {
		m_pan = m_dragStartPan + (pos - m_dragStartWidget);
		clampPan();
		update();
		return;
	}

	const QPoint clampedTx(std::clamp(tx, 0, ps.width()), std::clamp(ty, 0, ps.height()));

	if (m_dragMode == DragMode::MoveRect) {
		const QPoint delta = clampedTx - m_dragStartTexel;
		QRect next = m_dragOriginRect.translated(delta);
		const int nx = std::clamp(next.left(), 0, std::max(0, ps.width() - next.width()));
		const int ny = std::clamp(next.top(), 0, std::max(0, ps.height() - next.height()));
		m_dragPreviewRect = QRect(nx, ny, next.width(), next.height());
		emit glyphRectPreviewed(m_selectedGlyph, m_dragPreviewRect);
		update();
		return;
	}

	if (m_dragMode == DragMode::ResizeHandle) {
		int l = m_dragOriginRect.left();
		int t = m_dragOriginRect.top();
		int r = m_dragOriginRect.left() + m_dragOriginRect.width();
		int b = m_dragOriginRect.top() + m_dragOriginRect.height();
		const int cx = std::clamp(static_cast<int>(std::round(imgPt.x())), 0, ps.width());
		const int cy = std::clamp(static_cast<int>(std::round(imgPt.y())), 0, ps.height());
		if (m_dragHandle == 0 || m_dragHandle == 6 || m_dragHandle == 7) { l = std::min(cx, r - 1); }
		if (m_dragHandle == 2 || m_dragHandle == 3 || m_dragHandle == 4) { r = std::max(cx, l + 1); }
		if (m_dragHandle == 0 || m_dragHandle == 1 || m_dragHandle == 2) { t = std::min(cy, b - 1); }
		if (m_dragHandle == 4 || m_dragHandle == 5 || m_dragHandle == 6) { b = std::max(cy, t + 1); }
		m_dragPreviewRect = QRect(l, t, std::max(1, r - l), std::max(1, b - t));
		emit glyphRectPreviewed(m_selectedGlyph, m_dragPreviewRect);
		update();
		return;
	}

	if (m_dragMode == DragMode::DrawNewRect) {
		const int x0 = std::min(m_dragStartTexel.x(), std::clamp(tx, 0, std::max(0, ps.width() - 1)));
		const int y0 = std::min(m_dragStartTexel.y(), std::clamp(ty, 0, std::max(0, ps.height() - 1)));
		const int x1 = std::max(m_dragStartTexel.x(), std::clamp(tx, 0, std::max(0, ps.width() - 1))) + 1;
		const int y1 = std::max(m_dragStartTexel.y(), std::clamp(ty, 0, std::max(0, ps.height() - 1))) + 1;
		m_dragPreviewRect = QRect(x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0));
		emit glyphRectPreviewed(m_selectedGlyph, m_dragPreviewRect);
		update();
		return;
	}

	// Update hover cursor over selected glyph handles.
	if (m_document && m_selectedGlyph >= 0 && m_selectedGlyph < m_document->glyphs.size()) {
		const FontAtlasGlyph& sel = m_document->glyphs.at(m_selectedGlyph);
		if (sel.pageIndex == m_pageIndex && sel.hasPixels()) {
			const int h = hitTestHandle(pos, sel.pixelRect(ps));
			if (h == 0 || h == 4) { setCursor(Qt::SizeFDiagCursor); return; }
			if (h == 2 || h == 6) { setCursor(Qt::SizeBDiagCursor); return; }
			if (h == 1 || h == 5) { setCursor(Qt::SizeVerCursor); return; }
			if (h == 3 || h == 7) { setCursor(Qt::SizeHorCursor); return; }
		}
	}
	unsetCursor();
}

void FontAtlasCanvas::mouseReleaseEvent(QMouseEvent* /*event*/)
{
	const DragMode finished = m_dragMode;
	m_dragMode = DragMode::None;
	m_dragHandle = -1;
	unsetCursor();

	if ((finished == DragMode::MoveRect || finished == DragMode::ResizeHandle || finished == DragMode::DrawNewRect)
		&& m_selectedGlyph >= 0 && !m_dragPreviewRect.isEmpty() && m_dragPreviewRect != m_dragOriginRect) {
		emit glyphRectCommitted(m_selectedGlyph, m_dragOriginRect, m_dragPreviewRect);
	}
	update();
}

void FontAtlasCanvas::wheelEvent(QWheelEvent* event)
{
	const int delta = event->angleDelta().y();
	if (delta == 0) {
		return;
	}
	const double factor = delta > 0 ? 1.25 : 0.8;
	setZoom(m_zoom * factor);
	event->accept();
}

void FontAtlasCanvas::keyPressEvent(QKeyEvent* event)
{
	if (event->key() == Qt::Key_F) {
		zoomToFit();
		return;
	}
	if (event->key() == Qt::Key_0) {
		zoomToActual();
		return;
	}
	if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
		setZoom(m_zoom * 1.25);
		return;
	}
	if (event->key() == Qt::Key_Minus) {
		setZoom(m_zoom / 1.25);
		return;
	}

	if (m_document && m_selectedGlyph >= 0 && m_selectedGlyph < m_document->glyphs.size()) {
		const int step = event->modifiers().testFlag(Qt::ControlModifier) ? 4 : 1;
		int dx = 0, dy = 0;
		if (event->key() == Qt::Key_Left) { dx = -step; }
		else if (event->key() == Qt::Key_Right) { dx = step; }
		else if (event->key() == Qt::Key_Up) { dy = -step; }
		else if (event->key() == Qt::Key_Down) { dy = step; }

		if (dx != 0 || dy != 0) {
			const FontAtlasGlyph& g = m_document->glyphs.at(m_selectedGlyph);
			const QSize ps = currentPageSize();
			const QRect oldRect = g.pixelRect(ps);
			if (!oldRect.isEmpty()) {
				QRect nextRect = oldRect;
				if (event->modifiers().testFlag(Qt::ShiftModifier)) {
					nextRect.setWidth(std::clamp(oldRect.width() + dx, 1, ps.width() - oldRect.left()));
					nextRect.setHeight(std::clamp(oldRect.height() + dy, 1, ps.height() - oldRect.top()));
				} else {
					const int nx = std::clamp(oldRect.left() + dx, 0, std::max(0, ps.width() - oldRect.width()));
					const int ny = std::clamp(oldRect.top() + dy, 0, std::max(0, ps.height() - oldRect.height()));
					nextRect = QRect(nx, ny, oldRect.width(), oldRect.height());
				}
				if (nextRect != oldRect) {
					emit glyphRectCommitted(m_selectedGlyph, oldRect, nextRect);
				}
				return;
			}
		}
	}

	QWidget::keyPressEvent(event);
}

void FontAtlasCanvas::leaveEvent(QEvent* event)
{
	if (m_hoverInside) {
		m_hoverInside = false;
		emit hoverTexelChanged(-1, -1, false);
		update();
	}
	QWidget::leaveEvent(event);
}

// ---------------------------------------------------------------------------
// FontGlyphPreviewWidget
// ---------------------------------------------------------------------------

FontGlyphPreviewWidget::FontGlyphPreviewWidget(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("fontGlyphPreview"));
	setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Selected glyph metric preview"));
	setAccessibleDescription(QCoreApplication::translate("SlopStudioFontEditor", "Magnified view of the selected glyph with baseline, ascender, descender, and horizontal advance guides."));
}

void FontGlyphPreviewWidget::setDocument(const FontAtlasDocument* document)
{
	m_document = document;
	update();
}

void FontGlyphPreviewWidget::setSelectedGlyph(int glyphIndex)
{
	m_selectedGlyph = glyphIndex;
	update();
}

void FontGlyphPreviewWidget::paintEvent(QPaintEvent* /*event*/)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);
	p.setRenderHint(QPainter::SmoothPixmapTransform, false);

	const QRect box = rect().adjusted(0, 0, -1, -1);
	p.fillRect(box, QColor(22, 24, 30));
	p.setPen(QPen(palette().color(QPalette::Mid), 1));
	p.drawRect(box);

	if (!m_document || m_selectedGlyph < 0 || m_selectedGlyph >= m_document->glyphs.size()) {
		p.setPen(palette().color(QPalette::PlaceholderText));
		p.drawText(box, Qt::AlignCenter, QCoreApplication::translate("SlopStudioFontEditor", "Select a glyph"));
		return;
	}

	const FontAtlasGlyph& g = m_document->glyphs.at(m_selectedGlyph);
	const int asc = std::max(8, m_document->ascender);
	const int desc = std::min(-2, m_document->descender);
	const int totalH = std::max(12, asc - desc + 4);
	const int totalW = std::max({12, g.xSkip, g.width + std::abs(g.horizOffset)}) + 6;

	const double scale = std::clamp(std::min(
		static_cast<double>(box.width() - 36) / static_cast<double>(totalW),
		static_cast<double>(box.height() - 32) / static_cast<double>(totalH)), 1.0, 6.0);

	const int originX = box.left() + std::max(24, static_cast<int>((box.width() - std::max(g.xSkip, g.width) * scale) * 0.5));
	const int baselineY = box.top() + 18 + static_cast<int>(asc * scale);

	// Metric guide lines.
	p.setPen(QPen(QColor(88, 152, 242, 110), 1, Qt::DotLine));
	p.drawLine(box.left() + 4, baselineY - static_cast<int>(asc * scale), box.right() - 4, baselineY - static_cast<int>(asc * scale));
	p.drawLine(box.left() + 4, baselineY - static_cast<int>(desc * scale), box.right() - 4, baselineY - static_cast<int>(desc * scale));

	p.setPen(QPen(QColor(232, 132, 26, 200), 1, Qt::DashLine));
	p.drawLine(box.left() + 4, baselineY, box.right() - 4, baselineY);

	p.setPen(QPen(QColor(78, 204, 112, 180), 1, Qt::DashLine));
	p.drawLine(originX, box.top() + 6, originX, box.bottom() - 6);
	const int advX = originX + static_cast<int>(g.xSkip * scale);
	p.drawLine(advX, box.top() + 6, advX, box.bottom() - 6);

	// Draw actual glyph pixels from its atlas page.
	if (g.hasPixels() && g.pageIndex >= 0 && g.pageIndex < m_document->pages.size()) {
		const QImage& pageImg = m_document->pages.at(g.pageIndex).image;
		if (!pageImg.isNull()) {
			const QRect pr = g.pixelRect(pageImg.size());
			if (!pr.isEmpty()) {
				const QRect dst(
					originX + qRound(g.horizOffset * scale),
					baselineY - qRound(g.top * scale),
					std::max(1, qRound(pr.width() * scale)),
					std::max(1, qRound(pr.height() * scale)));
				p.drawImage(dst, pageImg, pr);
				p.setPen(QPen(QColor(232, 132, 26, 175), 1));
				p.setBrush(Qt::NoBrush);
				p.drawRect(dst);
			}
		}
	}

	QFont captionFont = font();
	captionFont.setPointSizeF(std::max(8.0, captionFont.pointSizeF() - 1.5));
	p.setFont(captionFont);
	p.setPen(QColor(186, 194, 208));
	const QString info = QStringLiteral("'%1' U+%2 · %3×%4 · adv %5")
		.arg(glyphDisplayLabel(g.code))
		.arg(g.code, 4, 16, QLatin1Char('0')).toUpper()
		.arg(g.width).arg(g.height).arg(g.xSkip);
	p.drawText(box.adjusted(6, 2, -6, -2), Qt::AlignBottom | Qt::AlignLeft, info);
}

// ---------------------------------------------------------------------------
// FontCharacterGridWidget
// ---------------------------------------------------------------------------

FontCharacterGridWidget::FontCharacterGridWidget(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("fontCharacterGrid"));
	setFocusPolicy(Qt::StrongFocus);
	setMouseTracking(true);
	setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Character map"));
	setAccessibleDescription(QCoreApplication::translate("SlopStudioFontEditor", "Interactive grid of glyphs in the font atlas. Click or use arrow keys to select a glyph."));
}

void FontCharacterGridWidget::setDocument(const FontAtlasDocument* document)
{
	m_document = document;
	rebuildVisibleList();
	update();
}

void FontCharacterGridWidget::setSelectedGlyph(int glyphIndex)
{
	m_selectedGlyph = glyphIndex;
	const int slot = m_visibleGlyphs.indexOf(glyphIndex);
	if (slot >= 0) {
		ensureVisible(slot);
	}
	update();
}

void FontCharacterGridWidget::setProblemGlyphs(const QSet<int>& glyphIndices)
{
	m_problemGlyphs = glyphIndices;
	if (m_filterMode == FilterMode::IssuesOnly) {
		rebuildVisibleList();
	}
	update();
}

void FontCharacterGridWidget::setFilterMode(FilterMode mode)
{
	if (m_filterMode == mode) {
		return;
	}
	m_filterMode = mode;
	m_scrollY = 0;
	rebuildVisibleList();
	update();
}

void FontCharacterGridWidget::rebuildVisibleList()
{
	m_visibleGlyphs.clear();
	if (!m_document) {
		return;
	}
	for (int i = 0; i < m_document->glyphs.size(); ++i) {
		const FontAtlasGlyph& g = m_document->glyphs.at(i);
		if (m_filterMode == FilterMode::ActiveOnly && !g.isActive()) { continue; }
		if (m_filterMode == FilterMode::PrintableAscii && (g.code < 32 || g.code > 126)) { continue; }
		if (m_filterMode == FilterMode::IssuesOnly && !m_problemGlyphs.contains(i)) { continue; }
		m_visibleGlyphs.push_back(i);
	}
	m_scrollY = std::clamp(m_scrollY, 0, maxScrollY());
}

int FontCharacterGridWidget::columnsCount() const
{
	return std::max(1, (width() - 8) / cellSize());
}

int FontCharacterGridWidget::maxScrollY() const
{
	const int cols = columnsCount();
	const int rows = (static_cast<int>(m_visibleGlyphs.size()) + cols - 1) / cols;
	const int totalH = rows * cellSize() + 8;
	return std::max(0, totalH - height());
}

int FontCharacterGridWidget::indexAtPos(const QPoint& pos) const
{
	const int cols = columnsCount();
	const int col = (pos.x() - 4) / cellSize();
	const int row = (pos.y() - 4 + m_scrollY) / cellSize();
	if (col < 0 || col >= cols || row < 0) {
		return -1;
	}
	const int slot = row * cols + col;
	return (slot >= 0 && slot < m_visibleGlyphs.size()) ? slot : -1;
}

void FontCharacterGridWidget::ensureVisible(int visibleSlot)
{
	if (visibleSlot < 0) {
		return;
	}
	const int cols = columnsCount();
	const int row = visibleSlot / cols;
	const int top = row * cellSize();
	const int bottom = top + cellSize();
	if (top < m_scrollY) {
		m_scrollY = top;
	} else if (bottom > m_scrollY + height() - 8) {
		m_scrollY = std::max(0, bottom - (height() - 8));
	}
	m_scrollY = std::clamp(m_scrollY, 0, maxScrollY());
}

void FontCharacterGridWidget::paintEvent(QPaintEvent* /*event*/)
{
	QPainter p(this);
	p.fillRect(rect(), QColor(24, 26, 32));

	if (!m_document || m_visibleGlyphs.isEmpty()) {
		p.setPen(QColor(156, 164, 178));
		p.drawText(rect(), Qt::AlignCenter, QCoreApplication::translate("SlopStudioFontEditor", "No glyphs match the current filter."));
		return;
	}

	const int cs = cellSize();
	const int cols = columnsCount();
	const QColor cellA(32, 35, 42);
	const QColor cellB(36, 40, 48);
	const QColor accent(232, 132, 26);

	QFont labelFont = font();
	labelFont.setPointSizeF(std::max(7.0, labelFont.pointSizeF() - 2.0));
	p.setFont(labelFont);

	const int firstRow = std::max(0, m_scrollY / cs);
	const int lastRow = std::min((static_cast<int>(m_visibleGlyphs.size()) + cols - 1) / cols,
		(m_scrollY + height()) / cs + 1);

	for (int row = firstRow; row < lastRow; ++row) {
		for (int col = 0; col < cols; ++col) {
			const int slot = row * cols + col;
			if (slot >= m_visibleGlyphs.size()) {
				break;
			}
			const int gIdx = m_visibleGlyphs.at(slot);
			const FontAtlasGlyph& g = m_document->glyphs.at(gIdx);
			const QRect cell(4 + col * cs, 4 + row * cs - m_scrollY, cs - 2, cs - 2);
			const bool selected = (gIdx == m_selectedGlyph);
			const bool hovered = (slot == m_hoverSlot);

			p.fillRect(cell, selected ? QColor(232, 132, 26, 48) : (hovered ? QColor(54, 60, 72) : (((row + col) % 2 == 0) ? cellA : cellB)));
			p.setPen(QPen(selected ? accent : QColor(58, 64, 76), selected ? 1.5 : 1.0));
			p.drawRect(cell.adjusted(0, 0, -1, -1));

			// Draw actual glyph thumbnail if pixels exist, else fallback code label.
			bool drewBitmap = false;
			if (g.hasPixels() && g.pageIndex >= 0 && g.pageIndex < m_document->pages.size()) {
				const QImage& pageImg = m_document->pages.at(g.pageIndex).image;
				if (!pageImg.isNull()) {
					const QRect pr = g.pixelRect(pageImg.size());
					if (!pr.isEmpty()) {
						const QSize fit = pr.size().scaled(cs - 8, cs - 10, Qt::KeepAspectRatio);
						const QRect dst(cell.left() + (cell.width() - fit.width()) / 2,
							cell.top() + (cell.height() - fit.height()) / 2, fit.width(), fit.height());
						p.drawImage(dst, pageImg, pr);
						drewBitmap = true;
					}
				}
			}
			if (!drewBitmap) {
				p.setPen(g.isActive() ? QColor(200, 208, 222) : QColor(102, 110, 124));
				p.drawText(cell, Qt::AlignCenter, glyphDisplayLabel(g.code));
			}

			// Status dot in top-right corner (red = problem, green = active).
			if (m_problemGlyphs.contains(gIdx)) {
				p.fillRect(QRect(cell.right() - 5, cell.top() + 2, 4, 4), QColor(235, 76, 76));
			} else if (g.hasPixels()) {
				p.fillRect(QRect(cell.right() - 4, cell.top() + 2, 3, 3), QColor(78, 204, 112, 180));
			}
		}
	}
}

void FontCharacterGridWidget::mousePressEvent(QMouseEvent* event)
{
	setFocus(Qt::MouseFocusReason);
	const int slot = indexAtPos(event->pos());
	if (slot >= 0 && slot < m_visibleGlyphs.size()) {
		const int gIdx = m_visibleGlyphs.at(slot);
		m_selectedGlyph = gIdx;
		emit glyphSelected(gIdx);
		update();
	}
}

void FontCharacterGridWidget::mouseMoveEvent(QMouseEvent* event)
{
	const int slot = indexAtPos(event->pos());
	if (slot != m_hoverSlot) {
		m_hoverSlot = slot;
		if (m_document && slot >= 0 && slot < m_visibleGlyphs.size()) {
			const FontAtlasGlyph& g = m_document->glyphs.at(m_visibleGlyphs.at(slot));
			QToolTip::showText(event->globalPosition().toPoint(),
				QCoreApplication::translate("SlopStudioFontEditor", "'%1' (U+%2, dec %3)\nSize: %4×%5 px · Advance: %6 · Page: %7")
					.arg(glyphDisplayLabel(g.code)).arg(g.code, 4, 16, QLatin1Char('0')).toUpper()
					.arg(g.code).arg(g.width).arg(g.height).arg(g.xSkip).arg(g.pageIndex),
				this);
		}
		update();
	}
}

void FontCharacterGridWidget::wheelEvent(QWheelEvent* event)
{
	const int dy = event->angleDelta().y();
	if (dy != 0) {
		m_scrollY = std::clamp(m_scrollY - (dy / 4), 0, maxScrollY());
		update();
		event->accept();
	}
}

void FontCharacterGridWidget::keyPressEvent(QKeyEvent* event)
{
	if (m_visibleGlyphs.isEmpty()) {
		QWidget::keyPressEvent(event);
		return;
	}
	int slot = m_visibleGlyphs.indexOf(m_selectedGlyph);
	if (slot < 0) { slot = 0; }
	const int cols = columnsCount();
	int next = slot;
	if (event->key() == Qt::Key_Right) { next = std::min(static_cast<int>(m_visibleGlyphs.size()) - 1, slot + 1); }
	else if (event->key() == Qt::Key_Left) { next = std::max(0, slot - 1); }
	else if (event->key() == Qt::Key_Down) { next = std::min(static_cast<int>(m_visibleGlyphs.size()) - 1, slot + cols); }
	else if (event->key() == Qt::Key_Up) { next = std::max(0, slot - cols); }
	else if (event->key() == Qt::Key_Home) { next = 0; }
	else if (event->key() == Qt::Key_End) { next = static_cast<int>(m_visibleGlyphs.size()) - 1; }
	else {
		QWidget::keyPressEvent(event);
		return;
	}
	const int gIdx = m_visibleGlyphs.at(next);
	m_selectedGlyph = gIdx;
	ensureVisible(next);
	emit glyphSelected(gIdx);
	update();
}

void FontCharacterGridWidget::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	m_scrollY = std::clamp(m_scrollY, 0, maxScrollY());
}

} // namespace slopstudio
