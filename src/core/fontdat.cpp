#include "core/fontdat.h"

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPainter>
#include <QPen>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace slopstudio {
namespace {

constexpr int kFontDatGlyphCount = 256;
constexpr int kFontDatGlyphRecordBytes = 28;
constexpr int kFontDatFooterBytes = 10;
constexpr int kFontDatMinBytes = kFontDatGlyphCount * kFontDatGlyphRecordBytes + kFontDatFooterBytes;

bool readI16Le(const QByteArray& bytes, int offset, qint16* out)
{
	if (!out || offset < 0 || offset + 2 > bytes.size()) {
		return false;
	}
	*out = qFromLittleEndian<qint16>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readI32Le(const QByteArray& bytes, int offset, qint32* out)
{
	if (!out || offset < 0 || offset + 4 > bytes.size()) {
		return false;
	}
	*out = qFromLittleEndian<qint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readF32Le(const QByteArray& bytes, int offset, float* out)
{
	if (!out || offset < 0 || offset + 4 > bytes.size()) {
		return false;
	}
	const quint32 bits = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	std::memcpy(out, &bits, sizeof(float));
	return true;
}

bool readU16Be(const QByteArray& bytes, int offset, quint16* out)
{
	if (!out || offset < 0 || offset + 2 > bytes.size()) {
		return false;
	}
	*out = qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readI16Be(const QByteArray& bytes, int offset, qint16* out)
{
	if (!out || offset < 0 || offset + 2 > bytes.size()) {
		return false;
	}
	*out = qFromBigEndian<qint16>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readU32Be(const QByteArray& bytes, int offset, quint32* out)
{
	if (!out || offset < 0 || offset + 4 > bytes.size()) {
		return false;
	}
	*out = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

void writeI16Le(QByteArray* out, qint16 value)
{
	uchar buf[2];
	qToLittleEndian<qint16>(value, buf);
	out->append(reinterpret_cast<const char*>(buf), 2);
}

void writeI32Le(QByteArray* out, qint32 value)
{
	uchar buf[4];
	qToLittleEndian<qint32>(value, buf);
	out->append(reinterpret_cast<const char*>(buf), 4);
}

void writeF32Le(QByteArray* out, float value)
{
	quint32 bits = 0;
	std::memcpy(&bits, &value, sizeof(float));
	uchar buf[4];
	qToLittleEndian<quint32>(bits, buf);
	out->append(reinterpret_cast<const char*>(buf), 4);
}

bool metricInRange(int value, int minValue = -4096, int maxValue = 4096)
{
	return value >= minValue && value <= maxValue;
}

bool uvInRange(float value)
{
	return std::isfinite(value) && value >= -0.05f && value <= 1.05f;
}

int glyphAdvanceFor(const FontDatGlyph& glyph)
{
	if (glyph.horizAdvance > 0) {
		return glyph.horizAdvance;
	}
	if (glyph.width > 0) {
		return glyph.width + 1;
	}
	return 6;
}

QRect glyphSourceRect(const FontDatGlyph& glyph, const QSize& atlasSize)
{
	if (!glyph.hasPixels() || !atlasSize.isValid() || atlasSize.isEmpty()) {
		return {};
	}
	const float u0 = std::clamp(std::min(glyph.s, glyph.s2), 0.0f, 1.0f);
	const float u1 = std::clamp(std::max(glyph.s, glyph.s2), 0.0f, 1.0f);
	const float v0 = std::clamp(std::min(glyph.t, glyph.t2), 0.0f, 1.0f);
	const float v1 = std::clamp(std::max(glyph.t, glyph.t2), 0.0f, 1.0f);

	int x0 = std::clamp(static_cast<int>(std::floor(u0 * static_cast<float>(atlasSize.width()))), 0, atlasSize.width() - 1);
	int y0 = std::clamp(static_cast<int>(std::floor(v0 * static_cast<float>(atlasSize.height()))), 0, atlasSize.height() - 1);
	int x1 = std::clamp(static_cast<int>(std::ceil(u1 * static_cast<float>(atlasSize.width()))), x0, atlasSize.width());
	int y1 = std::clamp(static_cast<int>(std::ceil(v1 * static_cast<float>(atlasSize.height()))), y0, atlasSize.height());

	if (x1 <= x0 && glyph.width > 0) {
		x1 = std::min(atlasSize.width(), x0 + glyph.width);
	}
	if (y1 <= y0 && glyph.height > 0) {
		y1 = std::min(atlasSize.height(), y0 + glyph.height);
	}
	if (x1 <= x0 || y1 <= y0) {
		return {};
	}
	return QRect(x0, y0, x1 - x0, y1 - y0);
}

QImage tintAtlasForPreview(const QImage& atlas, const QColor& foreground)
{
	QImage rgba = atlas.convertToFormat(QImage::Format_RGBA8888);
	if (rgba.isNull()) {
		return {};
	}
	bool hasTransparency = false;
	for (int y = 0; y < rgba.height() && !hasTransparency; ++y) {
		const uchar* row = rgba.constScanLine(y);
		for (int x = 0; x < rgba.width(); ++x) {
			if (row[x * 4 + 3] < 250) {
				hasTransparency = true;
				break;
			}
		}
	}
	if (hasTransparency) {
		return rgba;
	}
	for (int y = 0; y < rgba.height(); ++y) {
		uchar* row = rgba.scanLine(y);
		for (int x = 0; x < rgba.width(); ++x) {
			const int lum = (row[x * 4 + 0] * 77 + row[x * 4 + 1] * 150 + row[x * 4 + 2] * 29) >> 8;
			row[x * 4 + 0] = static_cast<uchar>(foreground.red());
			row[x * 4 + 1] = static_cast<uchar>(foreground.green());
			row[x * 4 + 2] = static_cast<uchar>(foreground.blue());
			row[x * 4 + 3] = static_cast<uchar>(lum);
		}
	}
	return rgba;
}

const char* tinyHexPattern(char ch, int row)
{
	switch (ch) {
	case '0': { static constexpr const char* p[] = {"111", "101", "101", "101", "111"}; return p[row]; }
	case '1': { static constexpr const char* p[] = {"010", "110", "010", "010", "111"}; return p[row]; }
	case '2': { static constexpr const char* p[] = {"111", "001", "111", "100", "111"}; return p[row]; }
	case '3': { static constexpr const char* p[] = {"111", "001", "111", "001", "111"}; return p[row]; }
	case '4': { static constexpr const char* p[] = {"101", "101", "111", "001", "001"}; return p[row]; }
	case '5': { static constexpr const char* p[] = {"111", "100", "111", "001", "111"}; return p[row]; }
	case '6': { static constexpr const char* p[] = {"111", "100", "111", "101", "111"}; return p[row]; }
	case '7': { static constexpr const char* p[] = {"111", "001", "010", "010", "010"}; return p[row]; }
	case '8': { static constexpr const char* p[] = {"111", "101", "111", "101", "111"}; return p[row]; }
	case '9': { static constexpr const char* p[] = {"111", "101", "111", "001", "111"}; return p[row]; }
	case 'A': { static constexpr const char* p[] = {"010", "101", "111", "101", "101"}; return p[row]; }
	case 'B': { static constexpr const char* p[] = {"110", "101", "110", "101", "110"}; return p[row]; }
	case 'C': { static constexpr const char* p[] = {"111", "100", "100", "100", "111"}; return p[row]; }
	case 'D': { static constexpr const char* p[] = {"110", "101", "101", "101", "110"}; return p[row]; }
	case 'E': { static constexpr const char* p[] = {"111", "100", "110", "100", "111"}; return p[row]; }
	case 'F': { static constexpr const char* p[] = {"111", "100", "110", "100", "100"}; return p[row]; }
	default:  { static constexpr const char* p[] = {"000", "000", "000", "000", "000"}; return p[row]; }
	}
}

void drawHexLabel(QPainter* painter, int value, int x, int y, const QColor& color, int scale)
{
	static constexpr char kHex[] = "0123456789ABCDEF";
	const char text[2] = {kHex[(value >> 4) & 0xF], kHex[value & 0xF]};
	painter->setPen(Qt::NoPen);
	painter->setBrush(color);
	int cursor = x;
	for (int i = 0; i < 2; ++i) {
		for (int row = 0; row < 5; ++row) {
			const char* bits = tinyHexPattern(text[i], row);
			for (int col = 0; col < 3; ++col) {
				if (bits[col] == '1') {
					painter->drawRect(QRect(cursor + col * scale, y + row * scale, scale, scale));
				}
			}
		}
		cursor += 4 * scale;
	}
}

void drawSampleTextLine(QPainter* painter, const FontDatDocument& font, const QImage& atlas,
	const QByteArray& latin1, int y, int imageWidth, int scale, int lineHeight)
{
	int measured = 0;
	for (char c : latin1) {
		const int idx = static_cast<unsigned char>(c);
		if (idx < font.glyphs.size()) {
			measured += glyphAdvanceFor(font.glyphs.at(idx)) * scale;
		}
	}
	int x = std::max(18, (imageWidth - measured) / 2);
	for (char c : latin1) {
		const int idx = static_cast<unsigned char>(c);
		if (idx >= font.glyphs.size()) {
			continue;
		}
		const FontDatGlyph& glyph = font.glyphs.at(idx);
		const QRect src = glyphSourceRect(glyph, atlas.size());
		if (!src.isEmpty()) {
			const int drawW = std::max(1, src.width() * scale);
			const int drawH = std::max(1, src.height() * scale);
			const int baseline = std::max(0, glyph.baseline);
			const int topFromBaseline = baseline > 0 ? (baseline - glyph.height) : 0;
			int top = y + std::max(0, (lineHeight - drawH) / 2);
			if (baseline > 0 && lineHeight > 0) {
				top = y + std::max(0, (lineHeight / 2) - topFromBaseline * scale - drawH / 2);
			}
			painter->drawImage(QRect(x + glyph.horizOffset * scale, top, drawW, drawH), atlas, src);
		}
		x += glyphAdvanceFor(glyph) * scale;
	}
}

} // namespace

int FontDatDocument::activeGlyphCount() const
{
	int count = 0;
	for (const FontDatGlyph& glyph : glyphs) {
		if (glyph.hasPixels() || glyph.horizAdvance > 0) {
			++count;
		}
	}
	return count;
}

int FontDatDocument::maxGlyphWidth() const
{
	int out = 0;
	for (const FontDatGlyph& glyph : glyphs) {
		out = std::max(out, glyph.width);
	}
	return out;
}

int FontDatDocument::maxGlyphHeight() const
{
	int out = 0;
	for (const FontDatGlyph& glyph : glyphs) {
		out = std::max(out, glyph.height);
	}
	return out;
}

int FontDatDocument::maxAdvance() const
{
	int out = 0;
	for (const FontDatGlyph& glyph : glyphs) {
		out = std::max(out, glyphAdvanceFor(glyph));
	}
	return out;
}

bool isFontDatPath(const QString& virtualPath)
{
	return QFileInfo(virtualPath).suffix().compare(QStringLiteral("fontdat"), Qt::CaseInsensitive) == 0;
}

QStringList fontDatAtlasCandidates(const QString& fontDatPath)
{
	QString normalized = fontDatPath;
	normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
	const int slash = normalized.lastIndexOf(QLatin1Char('/'));
	const QString dir = slash >= 0 ? normalized.left(slash + 1) : QString();
	const QString leaf = slash >= 0 ? normalized.mid(slash + 1) : normalized;
	const QFileInfo info(leaf);
	const QString base = info.completeBaseName().isEmpty() ? leaf : info.completeBaseName();

	QStringList out;
	for (const QString& ext : {QStringLiteral("png"), QStringLiteral("tga"), QStringLiteral("jpg"),
		QStringLiteral("jpeg"), QStringLiteral("dds"), QStringLiteral("qoi")}) {
		out.push_back(dir + base + QLatin1Char('.') + ext);
	}
	out.removeDuplicates();
	return out;
}

// Derived from PakFu src/formats/fontdat_font.cpp (commit 13111e4, GPL-3.0) and
// OpenJK code/qcommon/qfiles.h dfontdat_t / glyphInfo_t (256 records + footer).
FontDatParseResult parseFontDatBytes(const QByteArray& bytes)
{
	FontDatParseResult result;
	if (bytes.size() < kFontDatMinBytes) {
		result.error = QCoreApplication::translate("SlopStudioFontDat", "FONTDAT file is too small (%1 bytes, expected at least %2).")
			.arg(bytes.size()).arg(kFontDatMinBytes);
		return result;
	}

	result.document.glyphs.reserve(kFontDatGlyphCount);
	int invalidMetrics = 0;
	int invalidUvs = 0;
	for (int i = 0; i < kFontDatGlyphCount; ++i) {
		const int off = i * kFontDatGlyphRecordBytes;
		qint16 width = 0, height = 0, advance = 0, hOffset = 0;
		qint32 baseline = 0;
		float s = 0.0f, t = 0.0f, s2 = 0.0f, t2 = 0.0f;
		if (!readI16Le(bytes, off + 0, &width) || !readI16Le(bytes, off + 2, &height)
			|| !readI16Le(bytes, off + 4, &advance) || !readI16Le(bytes, off + 6, &hOffset)
			|| !readI32Le(bytes, off + 8, &baseline) || !readF32Le(bytes, off + 12, &s)
			|| !readF32Le(bytes, off + 16, &t) || !readF32Le(bytes, off + 20, &s2)
			|| !readF32Le(bytes, off + 24, &t2)) {
			result.error = QCoreApplication::translate("SlopStudioFontDat", "Unable to read FONTDAT glyph %1.").arg(i);
			return result;
		}
		FontDatGlyph glyph;
		glyph.code = i;
		glyph.width = width;
		glyph.height = height;
		glyph.horizAdvance = advance;
		glyph.horizOffset = hOffset;
		glyph.baseline = baseline;
		glyph.s = s;
		glyph.t = t;
		glyph.s2 = s2;
		glyph.t2 = t2;
		result.document.glyphs.push_back(glyph);

		if (!metricInRange(glyph.width, 0) || !metricInRange(glyph.height, 0)
			|| !metricInRange(glyph.horizAdvance) || !metricInRange(glyph.horizOffset)
			|| !metricInRange(glyph.baseline)) {
			++invalidMetrics;
		}
		if (!uvInRange(glyph.s) || !uvInRange(glyph.t) || !uvInRange(glyph.s2) || !uvInRange(glyph.t2)) {
			++invalidUvs;
		}
	}

	const int footer = kFontDatGlyphCount * kFontDatGlyphRecordBytes;
	qint16 pointSize = 0, height = 0, ascender = 0, descender = 0, koreanHack = 0;
	if (!readI16Le(bytes, footer + 0, &pointSize) || !readI16Le(bytes, footer + 2, &height)
		|| !readI16Le(bytes, footer + 4, &ascender) || !readI16Le(bytes, footer + 6, &descender)
		|| !readI16Le(bytes, footer + 8, &koreanHack)) {
		result.error = QCoreApplication::translate("SlopStudioFontDat", "Unable to read FONTDAT footer.");
		return result;
	}
	result.document.pointSize = pointSize;
	result.document.height = height;
	result.document.ascender = ascender;
	result.document.descender = descender;
	result.document.koreanHack = koreanHack;
	result.document.trailingBytes = static_cast<int>(std::max<qsizetype>(0, bytes.size() - kFontDatMinBytes));

	if (invalidMetrics > 0) {
		result.error = QCoreApplication::translate("SlopStudioFontDat", "FONTDAT contains %1 glyph(s) with out-of-range metrics.").arg(invalidMetrics);
		return result;
	}
	if (invalidUvs > 0) {
		result.error = QCoreApplication::translate("SlopStudioFontDat", "FONTDAT contains %1 glyph(s) with invalid atlas UV coordinates.").arg(invalidUvs);
		return result;
	}
	if (result.document.activeGlyphCount() <= 0) {
		result.error = QCoreApplication::translate("SlopStudioFontDat", "FONTDAT contains no active glyphs.");
		return result;
	}
	result.parsed = true;
	return result;
}

QByteArray encodeFontDatBytes(const FontDatDocument& document, QString* error)
{
	if (document.glyphs.size() != kFontDatGlyphCount) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFontDat", "FONTDAT encoding requires exactly 256 glyph entries.");
		}
		return {};
	}
	QByteArray out;
	out.reserve(kFontDatMinBytes);
	for (const FontDatGlyph& glyph : document.glyphs) {
		writeI16Le(&out, static_cast<qint16>(std::clamp(glyph.width, 0, 32767)));
		writeI16Le(&out, static_cast<qint16>(std::clamp(glyph.height, 0, 32767)));
		writeI16Le(&out, static_cast<qint16>(std::clamp(glyph.horizAdvance, -32768, 32767)));
		writeI16Le(&out, static_cast<qint16>(std::clamp(glyph.horizOffset, -32768, 32767)));
		writeI32Le(&out, static_cast<qint32>(glyph.baseline));
		writeF32Le(&out, glyph.s);
		writeF32Le(&out, glyph.t);
		writeF32Le(&out, glyph.s2);
		writeF32Le(&out, glyph.t2);
	}
	writeI16Le(&out, static_cast<qint16>(document.pointSize));
	writeI16Le(&out, static_cast<qint16>(document.height));
	writeI16Le(&out, static_cast<qint16>(document.ascender));
	writeI16Le(&out, static_cast<qint16>(document.descender));
	writeI16Le(&out, static_cast<qint16>(document.koreanHack));
	return out;
}

QImage renderFontDatPreview(const FontDatDocument& document, const QImage& atlas, int glyphScale)
{
	if (document.glyphs.size() != kFontDatGlyphCount) {
		return {};
	}
	const int scale = std::clamp(glyphScale, 1, 6);
	const int maxW = std::max({document.maxGlyphWidth(), document.maxAdvance(), 8});
	const int maxH = std::max({document.maxGlyphHeight(), document.height, 8});
	const int cellW = std::clamp(maxW * scale + 16, 32, 128);
	const int cellH = std::clamp(maxH * scale + 22, 36, 140);
	const int margin = 16;
	const bool hasAtlas = !atlas.isNull();
	const int sampleLineH = hasAtlas ? std::clamp(maxH * scale + 8, 24, 96) : 0;
	const int sampleAreaH = hasAtlas ? (sampleLineH * 4 + 14) : 0;
	const int gridTop = margin + sampleAreaH;
	const int imageW = margin * 2 + cellW * 16;
	const int imageH = gridTop + cellH * 16 + margin;

	QImage image(imageW, imageH, QImage::Format_ARGB32_Premultiplied);
	if (image.isNull()) {
		return {};
	}
	image.fill(QColor(24, 26, 30));

	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing, false);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

	QImage tintedAtlas;
	if (hasAtlas) {
		tintedAtlas = tintAtlasForPreview(atlas, QColor(244, 246, 250));
		int sampleY = margin + 2;
		drawSampleTextLine(&painter, document, tintedAtlas, "The quick brown fox jumps over the lazy dog", sampleY, imageW, scale, sampleLineH);
		sampleY += sampleLineH;
		drawSampleTextLine(&painter, document, tintedAtlas, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", sampleY, imageW, scale, sampleLineH);
		sampleY += sampleLineH;
		drawSampleTextLine(&painter, document, tintedAtlas, "abcdefghijklmnopqrstuvwxyz", sampleY, imageW, scale, sampleLineH);
		sampleY += sampleLineH;
		drawSampleTextLine(&painter, document, tintedAtlas, "0123456789  !?.,:;+-*/", sampleY, imageW, scale, sampleLineH);
	}

	const QColor cellA(32, 35, 42);
	const QColor cellB(38, 42, 50);
	const QColor gridPen(62, 68, 80);
	const QColor labelCol(150, 158, 174);
	const QColor boxCol(232, 132, 26, 180);

	for (int row = 0; row < 16; ++row) {
		for (int col = 0; col < 16; ++col) {
			const int code = row * 16 + col;
			const int x = margin + col * cellW;
			const int y = gridTop + row * cellH;
			const QRect cell(x, y, cellW, cellH);
			painter.fillRect(cell, ((row + col) % 2 == 0) ? cellA : cellB);
			painter.setPen(QPen(gridPen, 1));
			painter.drawRect(cell.adjusted(0, 0, -1, -1));
			drawHexLabel(&painter, code, x + 4, y + 4, labelCol, 1);

			const FontDatGlyph& glyph = document.glyphs.at(code);
			if (hasAtlas) {
				const QRect src = glyphSourceRect(glyph, tintedAtlas.size());
				if (!src.isEmpty()) {
					const int drawW = std::min(cellW - 4, src.width() * scale);
					const int drawH = std::min(cellH - 14, src.height() * scale);
					const int gx = x + std::max(0, (cellW - drawW) / 2);
					const int gy = y + 12 + std::max(0, (cellH - 14 - drawH) / 2);
					painter.drawImage(QRect(gx, gy, drawW, drawH), tintedAtlas, src);
				}
			} else if (glyph.hasPixels()) {
				const int drawW = std::clamp(glyph.width * scale, 2, cellW - 8);
				const int drawH = std::clamp(glyph.height * scale, 2, cellH - 16);
				const int gx = x + std::max(0, (cellW - drawW) / 2);
				const int gy = y + 12 + std::max(0, (cellH - 14 - drawH) / 2);
				painter.fillRect(QRect(gx, gy, drawW, drawH), boxCol);
			}
		}
	}
	painter.end();
	return image;
}

QStringList fontDatSummaryLines(const FontDatDocument& document, const QString& atlasName, const QSize& atlasSize)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioFontDat", "Format: idTech / OpenJK FONTDAT bitmap font");
	lines << QCoreApplication::translate("SlopStudioFontDat", "Glyph records: %1 (%2 active)").arg(document.glyphs.size()).arg(document.activeGlyphCount());
	lines << QCoreApplication::translate("SlopStudioFontDat", "Point size: %1").arg(document.pointSize);
	lines << QCoreApplication::translate("SlopStudioFontDat", "Metrics: height %1, ascender %2, descender %3")
		.arg(document.height).arg(document.ascender).arg(document.descender);
	lines << QCoreApplication::translate("SlopStudioFontDat", "Maximum glyph box: %1 x %2 px (max advance %3)")
		.arg(document.maxGlyphWidth()).arg(document.maxGlyphHeight()).arg(document.maxAdvance());
	if (!atlasName.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioFontDat", "Companion atlas: %1").arg(atlasName);
	}
	if (atlasSize.isValid() && !atlasSize.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioFontDat", "Atlas dimensions: %1 x %2 px").arg(atlasSize.width()).arg(atlasSize.height());
	}
	if (document.trailingBytes > 0) {
		lines << QCoreApplication::translate("SlopStudioFontDat", "Trailing bytes: %1").arg(document.trailingBytes);
	}
	return lines;
}

bool looksLikeSfntFont(const QByteArray& bytes)
{
	if (bytes.size() < 12) {
		return false;
	}
	quint32 tag = 0;
	if (!readU32Be(bytes, 0, &tag)) {
		return false;
	}
	return tag == 0x00010000u || tag == 0x4F54544Fu /* OTTO */ || tag == 0x74727565u /* true */;
}

SfntFontInfo inspectSfntFontBytes(const QByteArray& bytes)
{
	SfntFontInfo info;
	if (bytes.size() < 12) {
		info.error = QCoreApplication::translate("SlopStudioFontDat", "Font file is too small.");
		return info;
	}
	quint32 sfntVersion = 0;
	quint16 numTables = 0;
	if (!readU32Be(bytes, 0, &sfntVersion) || !readU16Be(bytes, 4, &numTables)) {
		info.error = QCoreApplication::translate("SlopStudioFontDat", "Unable to read SFNT header.");
		return info;
	}
	if (sfntVersion == 0x4F54544Fu) {
		info.formatId = QStringLiteral("otf");
		info.formatName = QCoreApplication::translate("SlopStudioFontDat", "OpenType Font (CFF/OTF)");
	} else if (sfntVersion == 0x00010000u || sfntVersion == 0x74727565u) {
		info.formatId = QStringLiteral("ttf");
		info.formatName = QCoreApplication::translate("SlopStudioFontDat", "TrueType Font (TTF)");
	} else {
		info.error = QCoreApplication::translate("SlopStudioFontDat", "Unrecognized SFNT signature.");
		return info;
	}

	if (numTables == 0 || numTables > 512 || 12 + static_cast<qsizetype>(numTables) * 16 > bytes.size()) {
		info.error = QCoreApplication::translate("SlopStudioFontDat", "SFNT table directory is invalid or truncated.");
		return info;
	}

	info.numTables = numTables;
	quint32 headOff = 0, headLen = 0;
	quint32 hheaOff = 0, hheaLen = 0;
	quint32 maxpOff = 0, maxpLen = 0;
	quint32 nameOff = 0, nameLen = 0;

	for (int i = 0; i < numTables; ++i) {
		const int base = 12 + i * 16;
		const QString tag = QString::fromLatin1(bytes.constData() + base, 4);
		quint32 tableOff = 0, tableLen = 0;
		if (!readU32Be(bytes, base + 8, &tableOff) || !readU32Be(bytes, base + 12, &tableLen)) {
			break;
		}
		info.tableTags << tag;
		if (static_cast<qint64>(tableOff) + static_cast<qint64>(tableLen) > bytes.size()) {
			continue;
		}
		if (tag == QLatin1String("head")) { headOff = tableOff; headLen = tableLen; }
		else if (tag == QLatin1String("hhea")) { hheaOff = tableOff; hheaLen = tableLen; }
		else if (tag == QLatin1String("maxp")) { maxpOff = tableOff; maxpLen = tableLen; }
		else if (tag == QLatin1String("name")) { nameOff = tableOff; nameLen = tableLen; }
	}

	if (headLen >= 54) {
		quint16 upem = 0;
		if (readU16Be(bytes, static_cast<int>(headOff) + 18, &upem)) {
			info.unitsPerEm = upem;
		}
	}
	if (hheaLen >= 10) {
		qint16 asc = 0, desc = 0, gap = 0;
		if (readI16Be(bytes, static_cast<int>(hheaOff) + 4, &asc)
			&& readI16Be(bytes, static_cast<int>(hheaOff) + 6, &desc)
			&& readI16Be(bytes, static_cast<int>(hheaOff) + 8, &gap)) {
			info.ascender = asc;
			info.descender = desc;
			info.lineGap = gap;
		}
	}
	if (maxpLen >= 6) {
		quint16 glyphs = 0;
		if (readU16Be(bytes, static_cast<int>(maxpOff) + 4, &glyphs)) {
			info.numGlyphs = glyphs;
		}
	}
	if (nameLen >= 6) {
		quint16 count = 0, stringOffset = 0;
		if (readU16Be(bytes, static_cast<int>(nameOff) + 2, &count)
			&& readU16Be(bytes, static_cast<int>(nameOff) + 4, &stringOffset)) {
			const qint64 storageBase = static_cast<qint64>(nameOff) + stringOffset;
			for (int i = 0; i < count && i < 256; ++i) {
				const int rec = static_cast<int>(nameOff) + 6 + i * 12;
				if (rec + 12 > bytes.size()) {
					break;
				}
				quint16 platformId = 0, nameId = 0, length = 0, offset = 0;
				if (!readU16Be(bytes, rec + 0, &platformId) || !readU16Be(bytes, rec + 6, &nameId)
					|| !readU16Be(bytes, rec + 8, &length) || !readU16Be(bytes, rec + 10, &offset)) {
					break;
				}
				const qint64 strPos = storageBase + offset;
				if (strPos < 0 || strPos + length > bytes.size()) {
					continue;
				}
				QString text;
				if (platformId == 3 || platformId == 0) {
					const int chars = length / 2;
					text.reserve(chars);
					for (int c = 0; c < chars; ++c) {
						quint16 codeUnit = 0;
						readU16Be(bytes, static_cast<int>(strPos) + c * 2, &codeUnit);
						if (codeUnit != 0) {
							text.append(QChar(codeUnit));
						}
					}
				} else if (platformId == 1) {
					text = QString::fromLatin1(bytes.constData() + strPos, length);
				}
				text = text.trimmed();
				if (text.isEmpty()) {
					continue;
				}
				if (nameId == 1 && (info.family.isEmpty() || platformId == 3)) { info.family = text; }
				else if (nameId == 2 && (info.subfamily.isEmpty() || platformId == 3)) { info.subfamily = text; }
				else if (nameId == 4 && (info.fullName.isEmpty() || platformId == 3)) { info.fullName = text; }
				else if (nameId == 5 && (info.versionString.isEmpty() || platformId == 3)) { info.versionString = text; }
			}
		}
	}

	info.parsed = true;
	info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "Format: %1").arg(info.formatName);
	if (!info.family.isEmpty()) {
		info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "Family: %1").arg(info.family);
	}
	if (!info.subfamily.isEmpty()) {
		info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "Subfamily: %1").arg(info.subfamily);
	}
	if (!info.fullName.isEmpty()) {
		info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "Full name: %1").arg(info.fullName);
	}
	if (!info.versionString.isEmpty()) {
		info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "Version: %1").arg(info.versionString);
	}
	info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "Glyphs: %1").arg(info.numGlyphs);
	if (info.unitsPerEm > 0) {
		info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "Units per em: %1 (ascender %2, descender %3, line gap %4)")
			.arg(info.unitsPerEm).arg(info.ascender).arg(info.descender).arg(info.lineGap);
	}
	info.detailLines << QCoreApplication::translate("SlopStudioFontDat", "SFNT tables (%1): %2")
		.arg(info.numTables).arg(info.tableTags.join(QStringLiteral(", ")));
	return info;
}

QImage renderSfntSpecimen(const QByteArray& bytes, const SfntFontInfo& info)
{
	QImage image(720, 320, QImage::Format_ARGB32_Premultiplied);
	image.fill(QColor(24, 26, 30));

	if (!QGuiApplication::instance()) {
		return image;
	}

	int fontId = -1;
	QString loadedFamily;
	if (!bytes.isEmpty()) {
		fontId = QFontDatabase::addApplicationFontFromData(bytes);
		if (fontId >= 0) {
			const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
			if (!families.isEmpty()) {
				loadedFamily = families.first();
			}
		}
	}

	QPainter painter(&image);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);

	painter.fillRect(QRect(0, 0, image.width(), 54), QColor(34, 38, 46));
	painter.fillRect(QRect(0, 52, image.width(), 2), QColor(232, 132, 26));

	QFont headerFont(loadedFamily.isEmpty() ? QStringLiteral("Sans Serif") : loadedFamily, 15, QFont::DemiBold);
	painter.setFont(headerFont);
	painter.setPen(QColor(242, 244, 248));
	const QString title = !info.fullName.isEmpty() ? info.fullName : (!info.family.isEmpty() ? info.family : info.formatName);
	painter.drawText(QRect(20, 8, image.width() - 40, 38), Qt::AlignVCenter | Qt::AlignLeft, title);

	QFont sampleFont(loadedFamily.isEmpty() ? QStringLiteral("Sans Serif") : loadedFamily);
	painter.setPen(QColor(228, 232, 240));
	int y = 84;
	for (const int pt : {22, 16, 12}) {
		sampleFont.setPointSize(pt);
		painter.setFont(sampleFont);
		painter.drawText(QRect(20, y, image.width() - 40, pt * 2), Qt::AlignLeft | Qt::AlignVCenter,
			QStringLiteral("The quick brown fox jumps over the lazy dog 0123456789"));
		y += pt * 2 + 8;
	}
	sampleFont.setPointSize(13);
	painter.setFont(sampleFont);
	painter.setPen(QColor(182, 190, 206));
	painter.drawText(QRect(20, y, image.width() - 40, 26), Qt::AlignLeft | Qt::AlignVCenter,
		QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ  abcdefghijklmnopqrstuvwxyz"));
	painter.drawText(QRect(20, y + 30, image.width() - 40, 26), Qt::AlignLeft | Qt::AlignVCenter,
		QStringLiteral("0123456789  !@#$%^&*()-_=+[]{};:'\",.<>/?"));
	painter.end();

	if (fontId >= 0) {
		QFontDatabase::removeApplicationFont(fontId);
	}
	return image;
}

} // namespace slopstudio
