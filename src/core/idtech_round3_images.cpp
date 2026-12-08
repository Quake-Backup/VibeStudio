// SPDX-License-Identifier: GPL-3.0-only
// Round 3 idTech 1-4 texture, sprite and palette codecs:
// - Khronos KTX1 (.ktx) decode & encode (Khronos KTX File Format Spec v1.1)
// - Radiance HDR (.hdr / .pic) RGBE RLE decode (Greg Ward RGBE spec)
// - Netpbm (.ppm / .pgm / .pbm) P1-P6 decode
// - Heretic II BOOK v2 (.bk) tiled pixel compositor
// - Doom 64 sprite lump decode (Doom64EX / N64 RGBA5551 + indexed tiles)
// - External palettes (JASC-PAL, Microsoft RIFF PAL, GIMP .gpl, Adobe .act, raw 768B)
// - Daikatana .wal v3 (892-byte embedded palette) & Call of Duty .iwi v6 writers
// See docs/CREDITS.md for upstream format attributions.
#include "core/idtech_round3_images.h"
#include "core/package_archive.h"
#include "core/texture_formats.h"

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QPainter>
#include <QRegularExpression>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace slopstudio {
namespace {

constexpr uchar kKtx1Magic[12] = {0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31, 0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};
constexpr int kMaxR3Dim = 16384;
constexpr qint64 kMaxR3Pixels = 16LL * 1024LL * 1024LL;

quint16 u16le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<quint16>(b.constData() + at); }
qint16 i16le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<qint16>(b.constData() + at); }
quint32 u32le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<quint32>(b.constData() + at); }
qint32 i32le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<qint32>(b.constData() + at); }
quint32 u32be(const QByteArray& b, qsizetype at) { return qFromBigEndian<quint32>(b.constData() + at); }

void appendLe16(QByteArray& out, quint16 v)
{
	char buf[2];
	qToLittleEndian(v, buf);
	out.append(buf, 2);
}

void appendLe32(QByteArray& out, quint32 v)
{
	char buf[4];
	qToLittleEndian(v, buf);
	out.append(buf, 4);
}

bool validDims(int w, int h, qint64 retained, const IdTechImageDecodeContext& ctx)
{
	const int maxDim = std::min(kMaxR3Dim, std::max(1, ctx.maximumDimension));
	const qint64 maxImg = std::min(kMaxR3Pixels, std::max<qint64>(1, ctx.maximumImagePixels));
	const qint64 maxTot = std::max<qint64>(1, ctx.maximumTotalPixels);
	if (w <= 0 || h <= 0 || w > maxDim || h > maxDim) { return false; }
	const qint64 px = qint64(w) * h;
	return px <= maxImg && retained + px <= maxTot;
}

bool cancelled(const IdTechImageDecodeContext& ctx) { return ctx.isCancelled && ctx.isCancelled(); }

void finalizeR3(IdTechImageDecodeResult* result, IdTechImageFormat format, const IdTechImageDecodeContext& ctx)
{
	result->format = format;
	result->formatId = idTechImageFormatId(format);
	result->formatName = idTechImageFormatDisplayName(format);
	result->decoded = !result->image.isNull();
	result->width = result->image.width();
	result->height = result->image.height();
	for (int y = 0; result->image.hasAlphaChannel() && !result->hasTransparency && y < result->height; ++y) {
		if (cancelled(ctx)) { result->decoded = false; result->image = {}; return; }
		for (int x = 0; x < result->width; ++x) {
			if (qAlpha(result->image.pixel(x, y)) < 255) { result->hasTransparency = true; break; }
		}
	}
}

// Standalone BC1 / BC2 / BC3 / BC4 / BC5 block decoders for KTX1.
void unpackRgb565(quint16 c, uchar& r, uchar& g, uchar& b)
{
	r = uchar(((c >> 11) & 31u) * 255u / 31u);
	g = uchar(((c >> 5) & 63u) * 255u / 63u);
	b = uchar((c & 31u) * 255u / 31u);
}

void decodeBc4Channel(const uchar* blk, uchar out[16])
{
	const uchar a0 = blk[0], a1 = blk[1];
	uchar lut[8] = {a0, a1, 0, 0, 0, 0, 0, 0};
	if (a0 > a1) {
		for (int i = 1; i <= 6; ++i) { lut[i + 1] = uchar(((7 - i) * a0 + i * a1) / 7); }
	} else {
		for (int i = 1; i <= 4; ++i) { lut[i + 1] = uchar(((5 - i) * a0 + i * a1) / 5); }
		lut[6] = 0;
		lut[7] = 255;
	}
	quint64 bits = 0;
	for (int i = 0; i < 6; ++i) { bits |= quint64(blk[2 + i]) << (i * 8); }
	for (int i = 0; i < 16; ++i) { out[i] = lut[(bits >> (i * 3)) & 7u]; }
}

QImage decodeBcSurface(const uchar* src, qsizetype avail, int w, int h, int mode, const IdTechImageDecodeContext& ctx)
{
	// mode: 1=BC1, 2=BC2/DXT3, 3=BC3/DXT5, 4=BC4, 5=BC5
	const int bxCount = (w + 3) / 4;
	const int byCount = (h + 3) / 4;
	const int blockBytes = (mode == 1 || mode == 4) ? 8 : 16;
	if (qint64(bxCount) * byCount * blockBytes > avail) { return {}; }
	QImage img(w, h, QImage::Format_RGBA8888);
	if (img.isNull()) { return {}; }

	for (int by = 0; by < byCount; ++by) {
		if (cancelled(ctx)) { return {}; }
		for (int bx = 0; bx < bxCount; ++bx) {
			const uchar* blk = src + (qint64(by) * bxCount + bx) * blockBytes;
			if (mode == 4 || mode == 5) {
				uchar ch0[16], ch1[16];
				decodeBc4Channel(blk, ch0);
				if (mode == 5) { decodeBc4Channel(blk + 8, ch1); }
				for (int py = 0; py < 4 && by * 4 + py < h; ++py) {
					uchar* row = img.scanLine(by * 4 + py);
					for (int px = 0; px < 4 && bx * 4 + px < w; ++px) {
						const int idx = py * 4 + px;
						uchar* dst = row + (bx * 4 + px) * 4;
						if (mode == 4) {
							dst[0] = dst[1] = dst[2] = ch0[idx];
							dst[3] = 255;
						} else {
							const float nx = (float(ch0[idx]) / 255.0f) * 2.0f - 1.0f;
							const float ny = (float(ch1[idx]) / 255.0f) * 2.0f - 1.0f;
							const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
							dst[0] = ch0[idx];
							dst[1] = ch1[idx];
							dst[2] = uchar(std::clamp(int((nz * 0.5f + 0.5f) * 255.0f + 0.5f), 0, 255));
							dst[3] = 255;
						}
					}
				}
				continue;
			}

			uchar alphas[16];
			std::fill(std::begin(alphas), std::end(alphas), uchar(255));
			const uchar* cblk = blk;
			if (mode == 2) {
				for (int i = 0; i < 8; ++i) {
					const uchar b = blk[i];
					alphas[i * 2 + 0] = uchar((b & 0x0Fu) * 17u);
					alphas[i * 2 + 1] = uchar(((b >> 4) & 0x0Fu) * 17u);
				}
				cblk = blk + 8;
			} else if (mode == 3) {
				decodeBc4Channel(blk, alphas);
				cblk = blk + 8;
			}

			const quint16 c0 = quint16(cblk[0] | (cblk[1] << 8));
			const quint16 c1 = quint16(cblk[2] | (cblk[3] << 8));
			uchar pal[4][4];
			unpackRgb565(c0, pal[0][0], pal[0][1], pal[0][2]); pal[0][3] = 255;
			unpackRgb565(c1, pal[1][0], pal[1][1], pal[1][2]); pal[1][3] = 255;
			if (c0 > c1 || mode != 1) {
				for (int ch = 0; ch < 3; ++ch) {
					pal[2][ch] = uchar((2 * pal[0][ch] + pal[1][ch]) / 3);
					pal[3][ch] = uchar((pal[0][ch] + 2 * pal[1][ch]) / 3);
				}
				pal[2][3] = 255; pal[3][3] = 255;
			} else {
				for (int ch = 0; ch < 3; ++ch) {
					pal[2][ch] = uchar((pal[0][ch] + pal[1][ch]) / 2);
					pal[3][ch] = 0;
				}
				pal[2][3] = 255; pal[3][3] = 0;
			}
			const quint32 indices = quint32(cblk[4]) | (quint32(cblk[5]) << 8) | (quint32(cblk[6]) << 16) | (quint32(cblk[7]) << 24);
			for (int py = 0; py < 4 && by * 4 + py < h; ++py) {
				uchar* row = img.scanLine(by * 4 + py);
				for (int px = 0; px < 4 && bx * 4 + px < w; ++px) {
					const int pi = py * 4 + px;
					const int ci = int((indices >> (pi * 2)) & 3u);
					uchar* dst = row + (bx * 4 + px) * 4;
					dst[0] = pal[ci][0];
					dst[1] = pal[ci][1];
					dst[2] = pal[ci][2];
					dst[3] = (mode == 1) ? pal[ci][3] : alphas[pi];
				}
			}
		}
	}
	return img;
}

QByteArray encodeDxt5Surface(const QImage& source, const TextureProgress& progress)
{
	QImage rgba = source.convertToFormat(QImage::Format_RGBA8888);
	const int w = rgba.width(), h = rgba.height();
	const int bxCount = (w + 3) / 4;
	const int byCount = (h + 3) / 4;
	QByteArray out;
	out.reserve(bxCount * byCount * 16);

	auto rgbTo565 = [](int r, int g, int b) -> quint16 {
		return quint16(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
	};

	for (int by = 0; by < byCount; ++by) {
		if (progress && !progress(by, byCount)) { return {}; }
		for (int bx = 0; bx < bxCount; ++bx) {
			uchar px[16][4];
			int minA = 255, maxA = 0;
			int minR = 255, minG = 255, minB = 255;
			int maxR = 0, maxG = 0, maxB = 0;
			for (int py = 0; py < 4; ++py) {
				const uchar* row = rgba.constScanLine(std::min(h - 1, by * 4 + py));
				for (int pxx = 0; pxx < 4; ++pxx) {
					const uchar* s = row + std::min(w - 1, bx * 4 + pxx) * 4;
					const int i = py * 4 + pxx;
					px[i][0] = s[0]; px[i][1] = s[1]; px[i][2] = s[2]; px[i][3] = s[3];
					minA = std::min(minA, int(s[3])); maxA = std::max(maxA, int(s[3]));
					minR = std::min(minR, int(s[0])); maxR = std::max(maxR, int(s[0]));
					minG = std::min(minG, int(s[1])); maxG = std::max(maxG, int(s[1]));
					minB = std::min(minB, int(s[2])); maxB = std::max(maxB, int(s[2]));
				}
			}
			// Alpha block (BC4/DXT5)
			const uchar a0 = uchar(maxA), a1 = uchar(minA);
			uchar aLut[8] = {a0, a1, 0, 0, 0, 0, 0, 0};
			if (a0 > a1) {
				for (int i = 1; i <= 6; ++i) { aLut[i + 1] = uchar(((7 - i) * a0 + i * a1) / 7); }
			} else {
				for (int i = 2; i < 8; ++i) { aLut[i] = a0; }
			}
			quint64 aBits = 0;
			for (int i = 0; i < 16; ++i) {
				int bestIdx = 0, bestErr = 9999;
				for (int k = 0; k < 8; ++k) {
					const int err = std::abs(int(px[i][3]) - int(aLut[k]));
					if (err < bestErr) { bestErr = err; bestIdx = k; }
				}
				aBits |= quint64(bestIdx) << (i * 3);
			}
			out.append(char(a0));
			out.append(char(a1));
			for (int i = 0; i < 6; ++i) { out.append(char((aBits >> (i * 8)) & 0xFFu)); }

			// Color block (DXT1/BC1 4-color mode)
			quint16 c0 = rgbTo565(maxR, maxG, maxB);
			quint16 c1 = rgbTo565(minR, minG, minB);
			if (c0 < c1) { std::swap(c0, c1); }
			uchar cLut[4][3];
			unpackRgb565(c0, cLut[0][0], cLut[0][1], cLut[0][2]);
			unpackRgb565(c1, cLut[1][0], cLut[1][1], cLut[1][2]);
			for (int ch = 0; ch < 3; ++ch) {
				cLut[2][ch] = uchar((2 * cLut[0][ch] + cLut[1][ch]) / 3);
				cLut[3][ch] = uchar((cLut[0][ch] + 2 * cLut[1][ch]) / 3);
			}
			quint32 cBits = 0;
			for (int i = 0; i < 16; ++i) {
				int bestIdx = 0, bestErr = 999999;
				for (int k = 0; k < 4; ++k) {
					const int dr = int(px[i][0]) - int(cLut[k][0]);
					const int dg = int(px[i][1]) - int(cLut[k][1]);
					const int db = int(px[i][2]) - int(cLut[k][2]);
					const int err = dr * dr + dg * dg + db * db;
					if (err < bestErr) { bestErr = err; bestIdx = k; }
				}
				cBits |= quint32(bestIdx) << (i * 2);
			}
			appendLe16(out, c0);
			appendLe16(out, c1);
			appendLe32(out, cBits);
		}
	}
	return out;
}

bool readNetpbmToken(const QByteArray& bytes, qsizetype* cursor, QByteArray* token)
{
	token->clear();
	while (*cursor < bytes.size()) {
		const char ch = bytes[*cursor];
		if (ch == '#') {
			while (*cursor < bytes.size() && bytes[*cursor] != '\n') { ++(*cursor); }
			continue;
		}
		if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
			++(*cursor);
			continue;
		}
		break;
	}
	while (*cursor < bytes.size()) {
		const char ch = bytes[*cursor];
		if (ch == '#' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') { break; }
		token->append(ch);
		++(*cursor);
	}
	return !token->isEmpty();
}

} // namespace

// ---------------------------------------------------------------------------
// Detection
// ---------------------------------------------------------------------------

bool looksLikeKtx1(const QByteArray& bytes)
{
	return bytes.size() >= 64 && std::memcmp(bytes.constData(), kKtx1Magic, 12) == 0;
}

bool looksLikeRadianceHdr(const QByteArray& bytes)
{
	return bytes.size() >= 20 && (bytes.startsWith("#?RADIANCE") || bytes.startsWith("#?RGBE"));
}

bool looksLikeNetpbm(const QByteArray& bytes)
{
	if (bytes.size() < 8 || bytes[0] != 'P') { return false; }
	const char c = bytes[1];
	const char sep = bytes[2];
	return (c >= '1' && c <= '6') && (sep == '\n' || sep == '\r' || sep == ' ' || sep == '\t' || sep == '#');
}

bool looksLikeHeretic2Book(const QByteArray& bytes)
{
	return bytes.size() >= 20 && bytes.startsWith("BOOK") && i32le(bytes, 4) == 2;
}

bool looksLikeDoom64Sprite(const QString& virtualPath, const QByteArray& bytes)
{
	if (bytes.size() < 20) { return false; }
	const QString ext = QFileInfo(virtualPath).suffix().toLower();
	if (ext != QStringLiteral("d64spr") && ext != QStringLiteral("d64")) {
		return false;
	}
	const quint16 tiles = u16le(bytes, 0);
	const quint16 compressed = u16le(bytes, 2);
	const quint16 width = u16le(bytes, 10);
	const quint16 height = u16le(bytes, 12);
	const quint16 tileHeight = u16le(bytes, 14);
	return tiles > 0 && tiles <= 64 && compressed <= 1 && width > 0 && width <= 1024
		&& height > 0 && height <= 1024 && tileHeight > 0 && tileHeight <= height;
}

bool looksLikeExternalPalette(const QString& virtualPath, const QByteArray& bytes)
{
	if (bytes.isEmpty() || bytes.size() > 2 * 1024 * 1024) { return false; }
	if (bytes.startsWith("JASC-PAL") || bytes.startsWith("GIMP Palette")) { return true; }
	if (bytes.size() >= 24 && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "PAL ") { return true; }
	const QString ext = QFileInfo(virtualPath).suffix().toLower();
	if (ext == QStringLiteral("act") && (bytes.size() == 768 || bytes.size() == 772)) { return true; }
	if (ext == QStringLiteral("pal") && bytes.size() == 768) { return true; }
	return false;
}

// ---------------------------------------------------------------------------
// External Palettes (JASC-PAL, Microsoft RIFF PAL, GIMP .gpl, Adobe .act, raw 768B)
// ---------------------------------------------------------------------------

bool parseExternalPaletteBytes(const QString& virtualPath, const QByteArray& bytes,
	QVector<QRgb>* colorsOut, QString* formatNameOut, QString* error)
{
	if (!colorsOut) { return false; }
	colorsOut->clear();
	if (bytes.startsWith("JASC-PAL")) {
		const QStringList lines = QString::fromLatin1(bytes).split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);
		if (lines.size() < 4 || lines[0].trimmed() != QStringLiteral("JASC-PAL")) {
			if (error) { *error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid JASC-PAL header."); }
			return false;
		}
		bool okCount = false;
		const int count = lines[2].trimmed().toInt(&okCount);
		if (!okCount || count <= 0 || count > 256 || lines.size() < 3 + count) {
			if (error) { *error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid JASC-PAL colour count."); }
			return false;
		}
		colorsOut->reserve(count);
		for (int i = 0; i < count; ++i) {
			const QStringList parts = lines[3 + i].trimmed().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
			if (parts.size() < 3) {
				if (error) { *error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid JASC-PAL colour entry at index %1.").arg(i); }
				return false;
			}
			const int r = std::clamp(parts[0].toInt(), 0, 255);
			const int g = std::clamp(parts[1].toInt(), 0, 255);
			const int b = std::clamp(parts[2].toInt(), 0, 255);
			colorsOut->push_back(qRgb(r, g, b));
		}
		if (formatNameOut) { *formatNameOut = QStringLiteral("JASC-PAL"); }
		return true;
	}
	if (bytes.size() >= 24 && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "PAL ") {
		const qsizetype dataPos = bytes.indexOf("data", 12);
		if (dataPos < 12 || dataPos + 12 > bytes.size()) {
			if (error) { *error = QCoreApplication::translate("SlopStudioRound3Image", "Microsoft RIFF PAL data chunk is missing."); }
			return false;
		}
		const quint16 count = u16le(bytes, dataPos + 10);
		if (count == 0 || count > 256 || dataPos + 12 + qsizetype(count) * 4 > bytes.size()) {
			if (error) { *error = QCoreApplication::translate("SlopStudioRound3Image", "Microsoft RIFF PAL colour table is truncated."); }
			return false;
		}
		colorsOut->reserve(count);
		for (int i = 0; i < int(count); ++i) {
			const qsizetype at = dataPos + 12 + qsizetype(i) * 4;
			colorsOut->push_back(qRgb(uchar(bytes[at]), uchar(bytes[at + 1]), uchar(bytes[at + 2])));
		}
		if (formatNameOut) { *formatNameOut = QStringLiteral("Microsoft RIFF PAL"); }
		return true;
	}
	if (bytes.startsWith("GIMP Palette")) {
		const QStringList lines = QString::fromUtf8(bytes).split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);
		for (int i = 1; i < lines.size() && colorsOut->size() < 256; ++i) {
			const QString t = lines[i].trimmed();
			if (t.isEmpty() || t.startsWith('#') || t.startsWith(QStringLiteral("Name:")) || t.startsWith(QStringLiteral("Columns:"))) {
				continue;
			}
			const QStringList parts = t.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
			if (parts.size() < 3) { continue; }
			bool okR = false, okG = false, okB = false;
			const int r = parts[0].toInt(&okR), g = parts[1].toInt(&okG), b = parts[2].toInt(&okB);
			if (okR && okG && okB) {
				colorsOut->push_back(qRgb(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255)));
			}
		}
		if (colorsOut->isEmpty()) {
			if (error) { *error = QCoreApplication::translate("SlopStudioRound3Image", "GIMP Palette contains no colour entries."); }
			return false;
		}
		if (formatNameOut) { *formatNameOut = QStringLiteral("GIMP Palette (GPL)"); }
		return true;
	}
	const QString ext = QFileInfo(virtualPath).suffix().toLower();
	if ((ext == QStringLiteral("act") && (bytes.size() == 768 || bytes.size() == 772))
		|| (bytes.size() >= 768 && (bytes.size() % 768 == 0))) {
		int count = 256;
		if (ext == QStringLiteral("act") && bytes.size() == 772) {
			const quint16 declared = qFromBigEndian<quint16>(bytes.constData() + 768);
			if (declared > 0 && declared <= 256) { count = int(declared); }
		}
		colorsOut->reserve(count);
		for (int i = 0; i < count; ++i) {
			colorsOut->push_back(qRgb(uchar(bytes[i * 3]), uchar(bytes[i * 3 + 1]), uchar(bytes[i * 3 + 2])));
		}
		if (formatNameOut) {
			*formatNameOut = (ext == QStringLiteral("act")) ? QStringLiteral("Adobe Color Table (ACT)") : QStringLiteral("Raw 24-bit RGB Palette");
		}
		return true;
	}
	if (error) { *error = QCoreApplication::translate("SlopStudioRound3Image", "Unrecognized external palette format."); }
	return false;
}

QByteArray encodeJascPalette(const QVector<QRgb>& colors)
{
	QByteArray out("JASC-PAL\r\n0100\r\n");
	const int n = std::min<int>(256, static_cast<int>(colors.size()));
	out.append(QByteArray::number(n));
	out.append("\r\n");
	for (int i = 0; i < n; ++i) {
		const QRgb c = colors[i];
		out.append(QByteArray::number(qRed(c))).append(' ')
			.append(QByteArray::number(qGreen(c))).append(' ')
			.append(QByteArray::number(qBlue(c))).append("\r\n");
	}
	return out;
}

QByteArray encodeGimpPalette(const QVector<QRgb>& colors, const QString& name)
{
	QByteArray out("GIMP Palette\nName: ");
	out.append(name.toUtf8());
	out.append("\nColumns: 16\n#\n");
	const int n = std::min<int>(256, static_cast<int>(colors.size()));
	for (int i = 0; i < n; ++i) {
		const QRgb c = colors[i];
		out.append(QStringLiteral("%1 %2 %3\tIndex %4\n")
			.arg(qRed(c), 3).arg(qGreen(c), 3).arg(qBlue(c), 3).arg(i).toUtf8());
	}
	return out;
}

QByteArray encodeActPalette(const QVector<QRgb>& colors)
{
	QByteArray out(768, '\0');
	const int n = std::min<int>(256, static_cast<int>(colors.size()));
	for (int i = 0; i < n; ++i) {
		out[i * 3 + 0] = char(qRed(colors[i]));
		out[i * 3 + 1] = char(qGreen(colors[i]));
		out[i * 3 + 2] = char(qBlue(colors[i]));
	}
	return out;
}

QByteArray encodeRiffPalette(const QVector<QRgb>& colors)
{
	const int n = std::min<int>(256, static_cast<int>(colors.size()));
	QByteArray dataChunk;
	appendLe16(dataChunk, 0x0300u); // version 3.0
	appendLe16(dataChunk, quint16(n));
	for (int i = 0; i < n; ++i) {
		dataChunk.append(char(qRed(colors[i])));
		dataChunk.append(char(qGreen(colors[i])));
		dataChunk.append(char(qBlue(colors[i])));
		dataChunk.append('\0');
	}
	QByteArray out;
	out.append("RIFF", 4);
	appendLe32(out, quint32(4 + 8 + dataChunk.size()));
	out.append("PAL ", 4);
	out.append("data", 4);
	appendLe32(out, quint32(dataChunk.size()));
	out.append(dataChunk);
	return out;
}

QByteArray encodeRaw768Palette(const QVector<QRgb>& colors)
{
	return encodeActPalette(colors);
}

IdTechImageDecodeResult decodeExternalPaletteImage(const QString& virtualPath, const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::ExternalPalette;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);

	QVector<QRgb> colors;
	QString fmtName;
	if (!parseExternalPaletteBytes(virtualPath, bytes, &colors, &fmtName, &result.error)) {
		return result;
	}
	constexpr int cell = 16;
	QImage grid(16 * cell, 16 * cell, QImage::Format_RGBA8888);
	grid.fill(QColor(22, 24, 28, 255));
	QPainter p(&grid);
	for (int i = 0; i < colors.size() && i < 256; ++i) {
		const int x = (i % 16) * cell;
		const int y = (i / 16) * cell;
		p.fillRect(x + 1, y + 1, cell - 2, cell - 2, QColor::fromRgb(colors[i]));
	}
	p.end();
	result.image = grid;
	result.paletted = true;
	result.paletteId = fmtName.toLower();
	result.detailLines << QCoreApplication::translate("SlopStudioRound3Image", "Palette format: %1 (%2 colour entries)").arg(fmtName).arg(colors.size());
	finalizeR3(&result, IdTechImageFormat::ExternalPalette, context);
	return result;
}

// ---------------------------------------------------------------------------
// Khronos KTX1 (.ktx)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeKtx1(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::Ktx1;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (!looksLikeKtx1(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid or truncated KTX1 header.");
		return result;
	}
	const quint32 endian = u32le(bytes, 12);
	const bool be = (endian == 0x01020304u);
	if (!be && endian != 0x04030201u) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid KTX1 endianness marker.");
		return result;
	}
	auto r32 = [&](qsizetype at) { return be ? u32be(bytes, at) : u32le(bytes, at); };
	const quint32 glType = r32(16);
	const quint32 glFormat = r32(24);
	const quint32 glInternal = r32(28);
	const int width = int(r32(36));
	const int height = std::max(1, int(r32(40)));
	const int faces = std::max(1, int(r32(52)));
	const int mipCount = std::max(1, int(r32(56)));
	const quint32 kvBytes = r32(60);

	if (width <= 0 || height <= 0 || !validDims(width, height, 0, context) || mipCount > 32) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid KTX1 dimensions or mipmap count.");
		return result;
	}
	qsizetype cursor = 64 + qsizetype(kvBytes);
	if (cursor < 64 || cursor > bytes.size()) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "KTX1 key/value section exceeds file size.");
		return result;
	}

	auto bcModeForInternal = [](quint32 fmt) -> int {
		switch (fmt) {
		case 0x83F0u: case 0x83F1u: case 0x8C4Cu: case 0x8C4Du: return 1; // BC1/DXT1
		case 0x83F2u: case 0x8C4Eu: return 2; // BC2/DXT3
		case 0x83F3u: case 0x8C4Fu: return 3; // BC3/DXT5
		case 0x8DBBu: case 0x8DBCu: return 4; // BC4
		case 0x8DBDu: case 0x8DBEu: return 5; // BC5
		default: return 0;
		}
	};

	const int bcMode = (glType == 0) ? bcModeForInternal(glInternal) : 0;
	qint64 retained = 0;
	for (int level = 0; level < mipCount; ++level) {
		if (cancelled(context)) { result.error = QCoreApplication::translate("SlopStudioRound3Image", "Image decoding cancelled."); return result; }
		if (cursor + 4 > bytes.size()) { break; }
		const quint32 imgSize = r32(cursor);
		cursor += 4;
		if (imgSize == 0 || cursor + qsizetype(imgSize) > bytes.size()) { break; }

		const int mw = std::max(1, width >> level);
		const int mh = std::max(1, height >> level);
		if (!validDims(mw, mh, retained, context)) { break; }

		const uchar* src = reinterpret_cast<const uchar*>(bytes.constData() + cursor);
		QImage mip;
		if (bcMode > 0) {
			mip = decodeBcSurface(src, qsizetype(imgSize), mw, mh, bcMode, context);
		} else if (glType == 0x1401u /* GL_UNSIGNED_BYTE */) {
			if ((glFormat == 0x1908u || glFormat == 0x80E1u) && qint64(mw) * mh * 4 <= qint64(imgSize)) {
				const bool bgra = (glFormat == 0x80E1u);
				mip = QImage(mw, mh, QImage::Format_RGBA8888);
				for (int y = 0; y < mh; ++y) {
					uchar* dst = mip.scanLine(y);
					const uchar* s = src + qint64(y) * mw * 4;
					if (!bgra) {
						std::memcpy(dst, s, size_t(mw) * 4);
					} else {
						for (int x = 0; x < mw; ++x) {
							dst[x * 4 + 0] = s[x * 4 + 2]; dst[x * 4 + 1] = s[x * 4 + 1];
							dst[x * 4 + 2] = s[x * 4 + 0]; dst[x * 4 + 3] = s[x * 4 + 3];
						}
					}
				}
			} else if (glFormat == 0x1907u /* GL_RGB */) {
				const qint64 rowStride = ((qint64(mw) * 3) + 3) & ~qint64(3);
				if (rowStride * mh <= qint64(imgSize) || qint64(mw) * 3 * mh <= qint64(imgSize)) {
					const qint64 stride = (rowStride * mh <= qint64(imgSize)) ? rowStride : qint64(mw) * 3;
					mip = QImage(mw, mh, QImage::Format_RGBA8888);
					for (int y = 0; y < mh; ++y) {
						uchar* dst = mip.scanLine(y);
						const uchar* s = src + y * stride;
						for (int x = 0; x < mw; ++x) {
							dst[x * 4 + 0] = s[x * 3 + 0]; dst[x * 4 + 1] = s[x * 3 + 1];
							dst[x * 4 + 2] = s[x * 3 + 2]; dst[x * 4 + 3] = 255;
						}
					}
				}
			} else if ((glFormat == 0x1903u || glFormat == 0x1909u) && qint64(mw) * mh <= qint64(imgSize)) {
				mip = QImage(mw, mh, QImage::Format_RGBA8888);
				for (int y = 0; y < mh; ++y) {
					uchar* dst = mip.scanLine(y);
					const uchar* s = src + qint64(y) * mw;
					for (int x = 0; x < mw; ++x) {
						dst[x * 4 + 0] = dst[x * 4 + 1] = dst[x * 4 + 2] = s[x]; dst[x * 4 + 3] = 255;
					}
				}
			}
		}

		if (!mip.isNull()) {
			retained += qint64(mw) * mh;
			result.mipLevels.push_back(std::move(mip));
		}
		// Advance past all cube faces (for 2D non-cubemap, faces == 1).
		const qsizetype padded = (qsizetype(imgSize) + 3) & ~qsizetype(3);
		cursor += padded * faces;
	}
	if (result.mipLevels.isEmpty()) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Unsupported or truncated KTX1 pixel format (glInternalFormat 0x%1).")
			.arg(glInternal, 4, 16, QLatin1Char('0'));
		return result;
	}
	result.image = result.mipLevels.first();
	result.detailLines << QCoreApplication::translate("SlopStudioRound3Image", "Khronos KTX1: %1 × %2, %3 mip(s), glInternalFormat 0x%4")
		.arg(width).arg(height).arg(result.mipLevels.size()).arg(glInternal, 4, 16, QLatin1Char('0'));
	finalizeR3(&result, IdTechImageFormat::Ktx1, context);
	return result;
}

QByteArray encodeKtx1Image(const QVector<QImage>& mips, bool useDxt5, const TextureProgress& progress)
{
	if (mips.isEmpty() || mips.first().isNull()) { return {}; }
	const int w = mips.first().width(), h = mips.first().height();
	QByteArray out;
	out.append(reinterpret_cast<const char*>(kKtx1Magic), 12);
	appendLe32(out, 0x04030201u); // LE endianness
	appendLe32(out, useDxt5 ? 0u : 0x1401u); // glType (0 or GL_UNSIGNED_BYTE)
	appendLe32(out, 1u); // glTypeSize
	appendLe32(out, useDxt5 ? 0u : 0x1908u); // glFormat (0 or GL_RGBA)
	appendLe32(out, useDxt5 ? 0x83F3u : 0x8058u); // glInternalFormat (DXT5 or GL_RGBA8)
	appendLe32(out, 0x1908u); // glBaseInternalFormat (GL_RGBA)
	appendLe32(out, quint32(w));
	appendLe32(out, quint32(h));
	appendLe32(out, 0u); // pixelDepth
	appendLe32(out, 0u); // numberOfArrayElements
	appendLe32(out, 1u); // numberOfFaces
	appendLe32(out, quint32(mips.size()));
	appendLe32(out, 0u); // bytesOfKeyValueData

	int mipIdx = 0;
	for (const QImage& rawMip : mips) {
		if (progress && !progress(mipIdx++, mips.size())) { return {}; }
		QByteArray payload;
		if (useDxt5) {
			payload = encodeDxt5Surface(rawMip, progress);
		} else {
			const QImage rgba = rawMip.convertToFormat(QImage::Format_RGBA8888);
			payload.reserve(rgba.width() * rgba.height() * 4);
			for (int y = 0; y < rgba.height(); ++y) {
				payload.append(reinterpret_cast<const char*>(rgba.constScanLine(y)), rgba.width() * 4);
			}
		}
		if (payload.isEmpty()) { return {}; }
		appendLe32(out, quint32(payload.size()));
		out.append(payload);
		while ((out.size() & 3) != 0) { out.append('\0'); }
	}
	return out;
}

// ---------------------------------------------------------------------------
// Radiance HDR (.hdr / .pic, RGBE RLE)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeRadianceHdr(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::RadianceHdr;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (!looksLikeRadianceHdr(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid Radiance HDR header.");
		return result;
	}

	// Find empty line terminating ASCII header.
	qsizetype pos = 0;
	double exposure = 1.0;
	bool foundBlank = false;
	while (pos < bytes.size()) {
		qsizetype nl = bytes.indexOf('\n', pos);
		if (nl < 0) { break; }
		const QByteArray line = bytes.mid(pos, nl - pos).trimmed();
		pos = nl + 1;
		if (line.isEmpty()) { foundBlank = true; break; }
		if (line.startsWith("EXPOSURE=")) {
			bool ok = false;
			const double e = QString::fromLatin1(line.mid(9)).toDouble(&ok);
			if (ok && e > 0.0 && std::isfinite(e)) { exposure *= e; }
		}
	}
	if (!foundBlank || pos >= bytes.size()) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR header is incomplete.");
		return result;
	}
	const qsizetype resNl = bytes.indexOf('\n', pos);
	if (resNl < 0) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR resolution line is missing.");
		return result;
	}
	const QString resLine = QString::fromLatin1(bytes.mid(pos, resNl - pos)).trimmed();
	pos = resNl + 1;

	const QRegularExpression re(QStringLiteral("^([+-])Y\\s+(\\d+)\\s+([+-])X\\s+(\\d+)$"));
	const QRegularExpressionMatch m = re.match(resLine);
	if (!m.hasMatch()) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Unsupported Radiance HDR resolution string: %1").arg(resLine);
		return result;
	}
	const bool flipY = (m.captured(1) == QStringLiteral("+"));
	const int h = m.captured(2).toInt();
	const bool flipX = (m.captured(3) == QStringLiteral("-"));
	const int w = m.captured(4).toInt();
	if (!validDims(w, h, 0, context)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR dimensions exceed limits.");
		return result;
	}

	QVector<float> linearRgb(qsizetype(w) * h * 3, 0.0f);
	QVector<uchar> scanline(qsizetype(w) * 4);
	float peakLum = 0.0f;

	for (int y = 0; y < h; ++y) {
		if (cancelled(context)) { result.error = QCoreApplication::translate("SlopStudioRound3Image", "Image decoding cancelled."); return result; }
		if (pos + 4 > bytes.size()) {
			result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR scanline data is truncated.");
			return result;
		}
		const uchar b0 = uchar(bytes[pos]), b1 = uchar(bytes[pos + 1]);
		const uchar b2 = uchar(bytes[pos + 2]), b3 = uchar(bytes[pos + 3]);
		const bool newRle = (b0 == 2 && b1 == 2 && (b2 & 0x80u) == 0 && (((int(b2) << 8) | int(b3)) == w) && w >= 8 && w <= 32767);
		if (newRle) {
			pos += 4;
			for (int ch = 0; ch < 4; ++ch) {
				int x = 0;
				while (x < w) {
					if (pos >= bytes.size()) {
						result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR RLE stream is truncated.");
						return result;
					}
					const int code = uchar(bytes[pos++]);
					if (code > 128) {
						const int count = code - 128;
						if (pos >= bytes.size() || x + count > w) {
							result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR RLE run exceeds scanline width.");
							return result;
						}
						const uchar val = uchar(bytes[pos++]);
						for (int k = 0; k < count; ++k) { scanline[qsizetype(x++) * 4 + ch] = val; }
					} else {
						const int count = code;
						if (count == 0 || pos + count > bytes.size() || x + count > w) {
							result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR RLE literal exceeds scanline width.");
							return result;
						}
						for (int k = 0; k < count; ++k) { scanline[qsizetype(x++) * 4 + ch] = uchar(bytes[pos++]); }
					}
				}
			}
		} else {
			if (pos + qsizetype(w) * 4 > bytes.size()) {
				result.error = QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR uncompressed scanline is truncated.");
				return result;
			}
			std::memcpy(scanline.data(), bytes.constData() + pos, size_t(w) * 4);
			pos += qsizetype(w) * 4;
		}

		const int dstY = flipY ? (h - 1 - y) : y;
		for (int x = 0; x < w; ++x) {
			const int dstX = flipX ? (w - 1 - x) : x;
			const uchar r = scanline[qsizetype(x) * 4 + 0];
			const uchar g = scanline[qsizetype(x) * 4 + 1];
			const uchar b = scanline[qsizetype(x) * 4 + 2];
			const uchar e = scanline[qsizetype(x) * 4 + 3];
			float fr = 0.0f, fg = 0.0f, fb = 0.0f;
			if (e != 0) {
				const float f = std::ldexp(1.0f, int(e) - (128 + 8)) / float(exposure);
				fr = (float(r) + 0.5f) * f;
				fg = (float(g) + 0.5f) * f;
				fb = (float(b) + 0.5f) * f;
				peakLum = std::max(peakLum, 0.2126f * fr + 0.7152f * fg + 0.0722f * fb);
			}
			const qsizetype idx = (qsizetype(dstY) * w + dstX) * 3;
			linearRgb[idx + 0] = fr;
			linearRgb[idx + 1] = fg;
			linearRgb[idx + 2] = fb;
		}
	}

	QImage img(w, h, QImage::Format_RGBA8888);
	for (int y = 0; y < h; ++y) {
		uchar* row = img.scanLine(y);
		for (int x = 0; x < w; ++x) {
			const qsizetype idx = (qsizetype(y) * w + x) * 3;
			for (int ch = 0; ch < 3; ++ch) {
				const float v = std::max(0.0f, linearRgb[idx + ch]);
				const float mapped = v / (1.0f + v); // Reinhard global tone map
				const float srgb = std::pow(mapped, 1.0f / 2.2f);
				row[x * 4 + ch] = uchar(std::clamp(int(srgb * 255.0f + 0.5f), 0, 255));
			}
			row[x * 4 + 3] = 255;
		}
	}
	result.image = img;
	result.detailLines << QCoreApplication::translate("SlopStudioRound3Image", "Radiance HDR (RGBE): %1 × %2, exposure %3, peak luminance %4 (Reinhard tone-mapped preview)")
		.arg(w).arg(h).arg(exposure, 0, 'f', 2).arg(double(peakLum), 0, 'f', 2);
	finalizeR3(&result, IdTechImageFormat::RadianceHdr, context);
	return result;
}

// ---------------------------------------------------------------------------
// Netpbm (.ppm, .pgm, .pbm) P1-P6
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeNetpbm(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::Netpbm;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (!looksLikeNetpbm(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid Netpbm header.");
		return result;
	}
	qsizetype cursor = 0;
	QByteArray magicTok, wTok, hTok, maxTok;
	if (!readNetpbmToken(bytes, &cursor, &magicTok) || magicTok.size() != 2 || magicTok[0] != 'P') {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid Netpbm magic token.");
		return result;
	}
	const int pType = magicTok[1] - '0';
	if (pType < 1 || pType > 6 || !readNetpbmToken(bytes, &cursor, &wTok) || !readNetpbmToken(bytes, &cursor, &hTok)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid Netpbm dimensions.");
		return result;
	}
	const int w = wTok.toInt(), h = hTok.toInt();
	if (!validDims(w, h, 0, context)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Netpbm dimensions exceed limits.");
		return result;
	}
	int maxVal = 1;
	if (pType != 1 && pType != 4) {
		if (!readNetpbmToken(bytes, &cursor, &maxTok)) {
			result.error = QCoreApplication::translate("SlopStudioRound3Image", "Missing Netpbm maxval.");
			return result;
		}
		maxVal = maxTok.toInt();
		if (maxVal <= 0 || maxVal > 65535) {
			result.error = QCoreApplication::translate("SlopStudioRound3Image", "Unsupported Netpbm maxval %1.").arg(maxVal);
			return result;
		}
	}
	// Binary P4/P5/P6 have exactly one whitespace byte after header token.
	if (pType >= 4 && cursor < bytes.size()) { ++cursor; }

	QImage img(w, h, QImage::Format_RGBA8888);
	const bool twoByte = maxVal > 255;
	auto scaleVal = [maxVal](int v) -> uchar {
		return uchar(std::clamp((v * 255 + maxVal / 2) / maxVal, 0, 255));
	};

	if (pType == 6) {
		const int bpc = twoByte ? 2 : 1;
		if (cursor + qint64(w) * h * 3 * bpc > bytes.size()) {
			result.error = QCoreApplication::translate("SlopStudioRound3Image", "Binary PPM payload is truncated.");
			return result;
		}
		for (int y = 0; y < h; ++y) {
			uchar* row = img.scanLine(y);
			for (int x = 0; x < w; ++x) {
				for (int c = 0; c < 3; ++c) {
					const int v = twoByte ? ((uchar(bytes[cursor]) << 8) | uchar(bytes[cursor + 1])) : uchar(bytes[cursor]);
					cursor += bpc;
					row[x * 4 + c] = scaleVal(v);
				}
				row[x * 4 + 3] = 255;
			}
		}
	} else if (pType == 5) {
		const int bpc = twoByte ? 2 : 1;
		if (cursor + qint64(w) * h * bpc > bytes.size()) {
			result.error = QCoreApplication::translate("SlopStudioRound3Image", "Binary PGM payload is truncated.");
			return result;
		}
		for (int y = 0; y < h; ++y) {
			uchar* row = img.scanLine(y);
			for (int x = 0; x < w; ++x) {
				const int v = twoByte ? ((uchar(bytes[cursor]) << 8) | uchar(bytes[cursor + 1])) : uchar(bytes[cursor]);
				cursor += bpc;
				const uchar g = scaleVal(v);
				row[x * 4 + 0] = row[x * 4 + 1] = row[x * 4 + 2] = g; row[x * 4 + 3] = 255;
			}
		}
	} else if (pType == 4) {
		const int rowBytes = (w + 7) / 8;
		if (cursor + qint64(rowBytes) * h > bytes.size()) {
			result.error = QCoreApplication::translate("SlopStudioRound3Image", "Binary PBM payload is truncated.");
			return result;
		}
		for (int y = 0; y < h; ++y) {
			uchar* row = img.scanLine(y);
			for (int x = 0; x < w; ++x) {
				const bool black = (uchar(bytes[cursor + (x >> 3)]) & (0x80u >> (x & 7))) != 0;
				const uchar g = black ? 0 : 255;
				row[x * 4 + 0] = row[x * 4 + 1] = row[x * 4 + 2] = g; row[x * 4 + 3] = 255;
			}
			cursor += rowBytes;
		}
	} else {
		// ASCII P1, P2, P3
		QByteArray tok;
		for (int y = 0; y < h; ++y) {
			if (cancelled(context)) { result.error = QCoreApplication::translate("SlopStudioRound3Image", "Image decoding cancelled."); return result; }
			uchar* row = img.scanLine(y);
			for (int x = 0; x < w; ++x) {
				if (pType == 3) {
					QByteArray tr, tg, tb;
					if (!readNetpbmToken(bytes, &cursor, &tr) || !readNetpbmToken(bytes, &cursor, &tg) || !readNetpbmToken(bytes, &cursor, &tb)) {
						result.error = QCoreApplication::translate("SlopStudioRound3Image", "ASCII PPM pixel stream is truncated.");
						return result;
					}
					row[x * 4 + 0] = scaleVal(tr.toInt());
					row[x * 4 + 1] = scaleVal(tg.toInt());
					row[x * 4 + 2] = scaleVal(tb.toInt());
					row[x * 4 + 3] = 255;
				} else {
					if (!readNetpbmToken(bytes, &cursor, &tok)) {
						result.error = QCoreApplication::translate("SlopStudioRound3Image", "ASCII Netpbm pixel stream is truncated.");
						return result;
					}
					const uchar g = (pType == 1) ? (tok.toInt() ? 0 : 255) : scaleVal(tok.toInt());
					row[x * 4 + 0] = row[x * 4 + 1] = row[x * 4 + 2] = g; row[x * 4 + 3] = 255;
				}
			}
		}
	}

	result.image = img;
	result.detailLines << QCoreApplication::translate("SlopStudioRound3Image", "Netpbm P%1: %2 × %3 (maxval %4)").arg(pType).arg(w).arg(h).arg(maxVal);
	finalizeR3(&result, IdTechImageFormat::Netpbm, context);
	return result;
}

// ---------------------------------------------------------------------------
// Heretic II BOOK v2 (.bk) Tiled Pixel Compositor
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeHeretic2Book(const QString& virtualPath, const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::Heretic2Book;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (!looksLikeHeretic2Book(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid Heretic II BOOK header.");
		return result;
	}
	const int numTiles = i32le(bytes, 8);
	const int canvasW = i32le(bytes, 12);
	const int canvasH = i32le(bytes, 16);
	if (numTiles <= 0 || numTiles > 2048 || 20 + qint64(numTiles) * 80 > bytes.size()
		|| !validDims(canvasW, canvasH, 0, context)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid Heretic II BOOK canvas dimensions or tile table.");
		return result;
	}

	QImage canvas(canvasW, canvasH, QImage::Format_RGBA8888);
	canvas.fill(QColor(20, 24, 30, 255));
	QPainter painter(&canvas);

	const QString bkDir = QFileInfo(virtualPath).path();
	int resolvedCount = 0;
	for (int i = 0; i < numTiles; ++i) {
		if (cancelled(context)) { result.error = QCoreApplication::translate("SlopStudioRound3Image", "Image decoding cancelled."); return result; }
		const int off = 20 + i * 80;
		const int tx = i32le(bytes, off + 0);
		const int ty = i32le(bytes, off + 4);
		const int tw = i32le(bytes, off + 8);
		const int th = i32le(bytes, off + 12);
		QString name = QString::fromLatin1(bytes.mid(off + 16, 64).split('\0').first()).trimmed();
		name.replace('\\', '/');

		QImage tileImg;
		if (context.archive && !name.isEmpty()) {
			QStringList candidates;
			candidates << name;
			if (!bkDir.isEmpty() && bkDir != QStringLiteral(".")) {
				candidates << (bkDir + QLatin1Char('/') + name);
			}
			const QString base = name;
			for (const QString& ext : {QStringLiteral(".m8"), QStringLiteral(".m32"), QStringLiteral(".tga"), QStringLiteral(".png"), QStringLiteral(".pcx")}) {
				if (!base.endsWith(ext, Qt::CaseInsensitive)) {
					candidates << (base + ext);
					if (!bkDir.isEmpty() && bkDir != QStringLiteral(".")) {
						candidates << (bkDir + QLatin1Char('/') + base + ext);
					}
				}
			}
			for (const QString& cand : candidates) {
				QByteArray tileBytes;
				QString readErr;
				if (context.archive->readEntryBytes(cand, &tileBytes, &readErr) && !tileBytes.isEmpty()) {
					IdTechImageDecodeContext nested = context;
					nested.archive = nullptr;
					const IdTechImageDecodeResult dec = decodeIdTechImage(cand, tileBytes, {}, nested);
					if (dec.decoded && !dec.image.isNull()) {
						tileImg = dec.image;
						++resolvedCount;
						break;
					}
				}
			}
		}

		const QRect target(tx, ty, std::max(1, tw), std::max(1, th));
		if (!tileImg.isNull()) {
			painter.drawImage(target, tileImg);
		} else {
			painter.fillRect(target, QColor(36, 42, 54, 255));
			painter.setPen(QColor(232, 132, 26, 220));
			painter.drawRect(target.adjusted(0, 0, -1, -1));
		}
	}
	painter.end();

	result.image = canvas;
	result.detailLines << QCoreApplication::translate("SlopStudioRound3Image", "Heretic II BOOK v2: %1 × %2 canvas, %3 tile(s), %4 resolved from archive")
		.arg(canvasW).arg(canvasH).arg(numTiles).arg(resolvedCount);
	if (resolvedCount < numTiles) {
		result.warnings << QCoreApplication::translate("SlopStudioRound3Image", "%1 of %2 tile texture(s) were not present in the archive; showing tile frame placeholders.")
			.arg(numTiles - resolvedCount).arg(numTiles);
	}
	finalizeR3(&result, IdTechImageFormat::Heretic2Book, context);
	return result;
}

// ---------------------------------------------------------------------------
// Doom 64 Sprite Lump Decoder
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeDoom64Sprite(const QByteArray& bytes, const IdTechPalette& palette, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::Doom64Sprite;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (bytes.size() < 20) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Doom 64 sprite lump is truncated.");
		return result;
	}
	const int tiles = int(u16le(bytes, 0));
	const int compressed = int(u16le(bytes, 2));
	const int xoffs = int(i16le(bytes, 6));
	const int yoffs = int(i16le(bytes, 8));
	const int width = int(u16le(bytes, 10));
	const int height = int(u16le(bytes, 12));
	const int tileHeight = int(u16le(bytes, 14));
	if (!validDims(width, height, 0, context)) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Invalid Doom 64 sprite dimensions.");
		return result;
	}

	const int paddedW = (compressed == 0) ? ((width + 15) & ~15) : ((width + 7) & ~7);
	const qsizetype pixelBytes = (compressed == 0) ? (qsizetype(paddedW) * height / 2) : (qsizetype(paddedW) * height);
	if (16 + pixelBytes > bytes.size()) {
		result.error = QCoreApplication::translate("SlopStudioRound3Image", "Doom 64 sprite pixel payload is truncated.");
		return result;
	}

	// Optional trailing N64 16-bit big-endian RGBA5551 palette (32B for 4-bit or 512B for 8-bit).
	const int palCount = (compressed == 0) ? 16 : 256;
	const qsizetype palOff = 16 + pixelBytes;
	QVector<QRgb> colors(256, qRgba(0, 0, 0, 0));
	if (palOff + palCount * 2 <= bytes.size()) {
		for (int i = 0; i < palCount; ++i) {
			const quint16 raw = qFromBigEndian<quint16>(bytes.constData() + palOff + i * 2);
			const int r = ((raw >> 11) & 31u) * 255 / 31;
			const int g = ((raw >> 6) & 31u) * 255 / 31;
			const int b = ((raw >> 1) & 31u) * 255 / 31;
			const int a = (raw & 1u) ? 255 : 0;
			colors[i] = qRgba(r, g, b, i == 0 ? 0 : a);
		}
		result.paletteId = QStringLiteral("doom64-rgba5551-embedded");
	} else {
		for (int i = 0; i < 256; ++i) {
			const QRgb c = palette.colorAt(i);
			colors[i] = (i == 0) ? qRgba(0, 0, 0, 0) : c;
		}
		result.paletteId = palette.id;
	}

	QImage img(width, height, QImage::Format_RGBA8888);
	const uchar* src = reinterpret_cast<const uchar*>(bytes.constData() + 16);
	for (int y = 0; y < height; ++y) {
		uchar* row = img.scanLine(y);
		for (int x = 0; x < width; ++x) {
			uchar idx = 0;
			if (compressed == 0) {
				const uchar packed = src[qsizetype(y) * (paddedW / 2) + (x >> 1)];
				idx = (x & 1) ? (packed & 0x0Fu) : ((packed >> 4) & 0x0Fu);
			} else {
				idx = src[qsizetype(y) * paddedW + x];
			}
			const QRgb c = colors[idx];
			row[x * 4 + 0] = uchar(qRed(c));
			row[x * 4 + 1] = uchar(qGreen(c));
			row[x * 4 + 2] = uchar(qBlue(c));
			row[x * 4 + 3] = uchar(qAlpha(c));
		}
	}
	result.image = img;
	result.paletted = true;
	result.leftOffset = xoffs;
	result.topOffset = yoffs;
	result.detailLines << QCoreApplication::translate("SlopStudioRound3Image", "Doom 64 sprite: %1 × %2 (%3-bit, %4 tile(s), tileHeight %5, offset %6,%7)")
		.arg(width).arg(height).arg(compressed == 0 ? 4 : 8).arg(tiles).arg(tileHeight).arg(xoffs).arg(yoffs);
	finalizeR3(&result, IdTechImageFormat::Doom64Sprite, context);
	return result;
}

// ---------------------------------------------------------------------------
// Daikatana .wal v3 Writer (892-byte embedded-palette header, up to 9 mips)
// ---------------------------------------------------------------------------

QByteArray encodeDaikatanaWalV3(const QVector<QImage>& indexedMips, const QVector<QRgb>& palette,
	const QString& name, const QString& animNext, quint32 flags, quint32 contents, qint32 value)
{
	if (indexedMips.isEmpty() || indexedMips.first().isNull()) { return {}; }
	const int w = indexedMips.first().width(), h = indexedMips.first().height();
	const int mipCount = std::min<int>(9, static_cast<int>(indexedMips.size()));

	QByteArray out;
	out.reserve(892 + w * h * 2);
	out.append(char(3)); // version 3
	QByteArray nameBuf = name.toLatin1().left(32);
	nameBuf.resize(32, '\0');
	out.append(nameBuf);
	out.append(3, '\0'); // pad[3]
	appendLe32(out, quint32(w));
	appendLe32(out, quint32(h));

	quint32 nextOff = 892u;
	QVector<QByteArray> mipPayloads;
	mipPayloads.reserve(mipCount);
	for (int i = 0; i < 9; ++i) {
		if (i < mipCount) {
			const QImage& mip = indexedMips[i];
			const int mw = std::max(1, w >> i);
			const int mh = std::max(1, h >> i);
			QByteArray pixels(mw * mh, '\0');
			for (int y = 0; y < mh && y < mip.height(); ++y) {
				std::memcpy(pixels.data() + y * mw, mip.constScanLine(y), size_t(std::min(mw, mip.width())));
			}
			appendLe32(out, nextOff);
			nextOff += quint32(pixels.size());
			mipPayloads.push_back(std::move(pixels));
		} else {
			appendLe32(out, 0u);
		}
	}

	QByteArray animBuf = animNext.toLatin1().left(32);
	animBuf.resize(32, '\0');
	out.append(animBuf);
	appendLe32(out, flags);
	appendLe32(out, contents);
	for (int i = 0; i < 256; ++i) {
		const QRgb c = (i < palette.size()) ? palette[i] : qRgb(i, i, i);
		out.append(char(qRed(c)));
		out.append(char(qGreen(c)));
		out.append(char(qBlue(c)));
	}
	appendLe32(out, quint32(value));
	for (const QByteArray& p : mipPayloads) { out.append(p); }
	return out;
}

// ---------------------------------------------------------------------------
// Call of Duty .iwi v6 Writer (28-byte header + DXT5 or ARGB32 payload)
// ---------------------------------------------------------------------------

QByteArray encodeCodIwiV6(const QVector<QImage>& mips, bool useDxt5, const TextureProgress& progress)
{
	if (mips.isEmpty() || mips.first().isNull()) { return {}; }
	const int w = mips.first().width(), h = mips.first().height();
	if (w > 65535 || h > 65535) { return {}; }

	QByteArray payload;
	if (useDxt5) {
		payload = encodeDxt5Surface(mips.first(), progress);
	} else {
		const QImage rgba = mips.first().convertToFormat(QImage::Format_RGBA8888);
		payload.reserve(w * h * 4);
		for (int y = 0; y < h; ++y) {
			const uchar* row = rgba.constScanLine(y);
			for (int x = 0; x < w; ++x) {
				payload.append(char(row[x * 4 + 2])); // B
				payload.append(char(row[x * 4 + 1])); // G
				payload.append(char(row[x * 4 + 0])); // R
				payload.append(char(row[x * 4 + 3])); // A
			}
		}
	}
	if (payload.isEmpty()) { return {}; }

	const quint32 totalSize = quint32(28 + payload.size());
	QByteArray out;
	out.reserve(int(totalSize));
	out.append("IWi", 3);
	out.append(char(6)); // version 6
	out.append(char(useDxt5 ? 0x0D : 0x01)); // DXT5 or ARGB32
	out.append(char(0x02)); // flags: nomipmaps (base level stored)
	appendLe16(out, quint16(w));
	appendLe16(out, quint16(h));
	appendLe16(out, 1u); // depth
	for (int i = 0; i < 4; ++i) { appendLe32(out, totalSize); }
	out.append(payload);
	return out;
}

} // namespace slopstudio
