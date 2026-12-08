#include "core/idtech_extra_images.h"
#include "core/texture_formats.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace slopstudio {

namespace {

constexpr quint32 kBimageMagicLe = 0x0A4D4942u; // ('B'<<0 | 'I'<<8 | 'M'<<16 | 10<<24)
constexpr int kMaxExtraImageDim = 16384;
constexpr qint64 kMaxExtraPixels = 16LL * 1024LL * 1024LL;

quint16 u16le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<quint16>(b.constData() + at); }
qint16 i16le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<qint16>(b.constData() + at); }
quint32 u32le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<quint32>(b.constData() + at); }
qint32 i32le(const QByteArray& b, qsizetype at) { return qFromLittleEndian<qint32>(b.constData() + at); }
quint32 u32be(const QByteArray& b, qsizetype at) { return qFromBigEndian<quint32>(b.constData() + at); }
qint32 i32be(const QByteArray& b, qsizetype at) { return qFromBigEndian<qint32>(b.constData() + at); }

void appendBe32(QByteArray& out, quint32 v)
{
	char buf[4];
	qToBigEndian(v, buf);
	out.append(buf, 4);
}

void appendBe64(QByteArray& out, quint64 v)
{
	char buf[8];
	qToBigEndian(v, buf);
	out.append(buf, 8);
}

void appendLe32(QByteArray& out, quint32 v)
{
	char buf[4];
	qToLittleEndian(v, buf);
	out.append(buf, 4);
}

void appendLeFloat(QByteArray& out, float v)
{
	quint32 bits = 0;
	std::memcpy(&bits, &v, 4);
	appendLe32(out, bits);
}

bool validDims(int w, int h, qint64 retained, const IdTechImageDecodeContext& ctx)
{
	const int maxDim = std::min(kMaxExtraImageDim, std::max(1, ctx.maximumDimension));
	const qint64 maxImg = std::min(kMaxExtraPixels, std::max<qint64>(1, ctx.maximumImagePixels));
	const qint64 maxTot = std::max<qint64>(1, ctx.maximumTotalPixels);
	if (w <= 0 || h <= 0 || w > maxDim || h > maxDim) { return false; }
	const qint64 px = qint64(w) * h;
	return px <= maxImg && retained + px <= maxTot;
}

bool isCancelled(const IdTechImageDecodeContext& ctx) { return ctx.isCancelled && ctx.isCancelled(); }

QString baseUpper(const QString& virtualPath)
{
	return QFileInfo(virtualPath).fileName().toUpper();
}

// ---------------------------------------------------------------------------
// Shared BC1 (DXT1), BC2 (DXT3), and BC3 (DXT5) block decoders for BIMAGE/IWI.
// ---------------------------------------------------------------------------

std::array<quint8, 3> rgb565ToRgb8(quint16 c)
{
	const quint8 r5 = quint8((c >> 11) & 0x1F);
	const quint8 g6 = quint8((c >> 5) & 0x3F);
	const quint8 b5 = quint8(c & 0x1F);
	return {quint8((r5 << 3) | (r5 >> 2)), quint8((g6 << 2) | (g6 >> 4)), quint8((b5 << 3) | (b5 >> 2))};
}

QImage decodeDxtSurface(const uchar* src, qsizetype srcLen, int w, int h, int dxtVersion, const IdTechImageDecodeContext& ctx)
{
	const int bw = (w + 3) / 4;
	const int bh = (h + 3) / 4;
	const qsizetype blockBytes = (dxtVersion == 1) ? 8 : 16;
	if (qint64(bw) * bh * blockBytes > srcLen) { return {}; }
	QImage image(w, h, QImage::Format_RGBA8888);
	if (image.isNull()) { return {}; }

	for (int by = 0; by < bh; ++by) {
		if (isCancelled(ctx)) { return {}; }
		for (int bx = 0; bx < bw; ++bx) {
			const uchar* blk = src + (qint64(by) * bw + bx) * blockBytes;
			quint8 alphas[16];
			std::fill(std::begin(alphas), std::end(alphas), 255);
			const uchar* cblk = blk;
			if (dxtVersion == 3) {
				for (int i = 0; i < 8; ++i) {
					const quint8 byte = blk[i];
					const quint8 lo = byte & 0x0F;
					const quint8 hi = (byte >> 4) & 0x0F;
					alphas[i * 2 + 0] = quint8((lo << 4) | lo);
					alphas[i * 2 + 1] = quint8((hi << 4) | hi);
				}
				cblk = blk + 8;
			} else if (dxtVersion == 5) {
				const quint8 a0 = blk[0], a1 = blk[1];
				quint8 palA[8];
				palA[0] = a0; palA[1] = a1;
				if (a0 > a1) {
					for (int i = 1; i <= 6; ++i) { palA[1 + i] = quint8(((7 - i) * a0 + i * a1 + 3) / 7); }
				} else {
					for (int i = 1; i <= 4; ++i) { palA[1 + i] = quint8(((5 - i) * a0 + i * a1 + 2) / 5); }
					palA[6] = 0; palA[7] = 255;
				}
				quint64 bits = 0;
				for (int i = 0; i < 6; ++i) { bits |= quint64(blk[2 + i]) << (8 * i); }
				for (int i = 0; i < 16; ++i) { alphas[i] = palA[(bits >> (3 * i)) & 7]; }
				cblk = blk + 8;
			}

			const quint16 c0 = quint16(cblk[0] | (cblk[1] << 8));
			const quint16 c1 = quint16(cblk[2] | (cblk[3] << 8));
			const auto rgb0 = rgb565ToRgb8(c0);
			const auto rgb1 = rgb565ToRgb8(c1);
			quint8 pal[4][4] = {
				{rgb0[0], rgb0[1], rgb0[2], 255},
				{rgb1[0], rgb1[1], rgb1[2], 255},
				{0, 0, 0, 255},
				{0, 0, 0, 255},
			};
			if (dxtVersion != 1 || c0 > c1) {
				for (int ch = 0; ch < 3; ++ch) {
					pal[2][ch] = quint8((2 * pal[0][ch] + pal[1][ch] + 1) / 3);
					pal[3][ch] = quint8((pal[0][ch] + 2 * pal[1][ch] + 1) / 3);
				}
			} else {
				for (int ch = 0; ch < 3; ++ch) {
					pal[2][ch] = quint8((pal[0][ch] + pal[1][ch]) / 2);
					pal[3][ch] = 0;
				}
				pal[3][3] = 0;
			}
			const quint32 idxBits = quint32(cblk[4]) | (quint32(cblk[5]) << 8) | (quint32(cblk[6]) << 16) | (quint32(cblk[7]) << 24);
			for (int py = 0; py < 4; ++py) {
				const int y = by * 4 + py;
				if (y >= h) { break; }
				uchar* row = image.scanLine(y);
				for (int px = 0; px < 4; ++px) {
					const int x = bx * 4 + px;
					if (x >= w) { break; }
					const int pi = py * 4 + px;
					const int ci = (idxBits >> (pi * 2)) & 3;
					row[x * 4 + 0] = pal[ci][0];
					row[x * 4 + 1] = pal[ci][1];
					row[x * 4 + 2] = pal[ci][2];
					row[x * 4 + 3] = (dxtVersion == 1) ? pal[ci][3] : alphas[pi];
				}
			}
		}
	}
	return image;
}

void applyBimageColorTransform(QImage* image, int colorFormat)
{
	if (!image || image->isNull() || colorFormat == 0) { return; }
	// CFM_NORMAL_DXT5 = 1 (RxGB: X in Alpha, Y in Green, derive Z)
	// CFM_YCOCG_DXT5  = 2 (Co in R, Cg in G, scale in B, Y in A)
	// CFM_GREEN_ALPHA = 3 (alpha stored in G, white RGB)
	for (int y = 0; y < image->height(); ++y) {
		uchar* row = image->scanLine(y);
		for (int x = 0; x < image->width(); ++x) {
			uchar* px = row + x * 4;
			if (colorFormat == 1) {
				const float nx = (float(px[3]) / 255.0f) * 2.0f - 1.0f;
				const float ny = (float(px[1]) / 255.0f) * 2.0f - 1.0f;
				const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
				px[0] = px[3];
				// px[1] stays Y
				px[2] = quint8(std::clamp(int(std::lround((nz * 0.5f + 0.5f) * 255.0f)), 0, 255));
				px[3] = 255;
			} else if (colorFormat == 2) {
				const int scale = (int(px[2]) >> 3) + 1;
				const int co = (int(px[0]) - 128) / scale;
				const int cg = (int(px[1]) - 128) / scale;
				const int yy = int(px[3]);
				px[0] = quint8(std::clamp(yy + co - cg, 0, 255));
				px[1] = quint8(std::clamp(yy + cg, 0, 255));
				px[2] = quint8(std::clamp(yy - co - cg, 0, 255));
				px[3] = 255;
			} else if (colorFormat == 3) {
				const quint8 a = px[1];
				px[0] = 255; px[1] = 255; px[2] = 255; px[3] = a;
			}
		}
	}
}

void finalizeExtraResult(IdTechImageDecodeResult* result, IdTechImageFormat format, const IdTechImageDecodeContext& ctx)
{
	result->format = format;
	result->formatId = idTechImageFormatId(format);
	result->formatName = idTechImageFormatDisplayName(format);
	result->decoded = !result->image.isNull();
	result->width = result->image.width();
	result->height = result->image.height();
	for (int y = 0; result->image.hasAlphaChannel() && !result->hasTransparency && y < result->height; ++y) {
		if (isCancelled(ctx)) { result->decoded = false; result->image = {}; return; }
		for (int x = 0; x < result->width; ++x) {
			if (qAlpha(result->image.pixel(x, y)) < 255) { result->hasTransparency = true; break; }
		}
	}
}

bool parseDaikatanaWalHeader(const QByteArray& bytes, bool* v3EmbeddedOut, int* widthOut, int* heightOut,
	QVector<quint32>* offsetsOut, QString* nameOut, QString* animOut, quint32* flagsOut, quint32* contentsOut, qint32* valueOut)
{
	// Variant A: shipped Daikatana WAL v3 (892-byte header):
	// uint8 version(3), char name[32], char pad[3], uint32 w, h, uint32 offsets[9],
	// char anim[32], uint32 flags, contents, uint8 palette[768], uint32 value.
	if (bytes.size() >= 892 && static_cast<quint8>(bytes[0]) == 3) {
		const quint32 w = u32le(bytes, 36);
		const quint32 h = u32le(bytes, 40);
		if (w >= 1 && h >= 1 && w <= 4096 && h <= 4096) {
			QVector<quint32> offs;
			bool valid = true;
			bool ended = false;
			for (int i = 0; i < 9; ++i) {
				const quint32 off = u32le(bytes, 44 + i * 4);
				if (off == 0) { ended = true; continue; }
				if (ended || off < 892u) { valid = false; break; }
				const quint32 mw = std::max(1u, w >> i);
				const quint32 mh = std::max(1u, h >> i);
				if (quint64(off) + quint64(mw) * mh > quint64(bytes.size())) { valid = false; break; }
				offs.push_back(off);
			}
			if (valid && !offs.isEmpty()) {
				if (v3EmbeddedOut) { *v3EmbeddedOut = true; }
				if (widthOut) { *widthOut = int(w); }
				if (heightOut) { *heightOut = int(h); }
				if (offsetsOut) { *offsetsOut = offs; }
				if (nameOut) { *nameOut = QString::fromLatin1(bytes.mid(1, 32).split('\0').first()); }
				if (animOut) { *animOut = QString::fromLatin1(bytes.mid(80, 32).split('\0').first()); }
				if (flagsOut) { *flagsOut = u32le(bytes, 112); }
				if (contentsOut) { *contentsOut = u32le(bytes, 116); }
				if (valueOut) { *valueOut = i32le(bytes, 888); }
				return true;
			}
		}
	}
	// Variant B: 8-mip Daikatana WAL (116-byte header, no embedded palette):
	// char name[32], uint32 w, h, uint32 offsets[8], char anim[32], int32 flags, contents, value.
	// Require >= 5 valid mips and offset[0] >= 116 so classic 4-mip Q2 WAL (header 100) is never matched.
	if (bytes.size() >= 116) {
		const quint32 w = u32le(bytes, 32);
		const quint32 h = u32le(bytes, 36);
		if (w >= 16 && h >= 16 && w <= 4096 && h <= 4096 && (w & (w - 1)) == 0 && (h & (h - 1)) == 0) {
			QVector<quint32> offs;
			bool valid = true;
			for (int i = 0; i < 8; ++i) {
				const quint32 off = u32le(bytes, 40 + i * 4);
				if (off == 0) { break; }
				const quint32 mw = std::max(1u, w >> i);
				const quint32 mh = std::max(1u, h >> i);
				if (off < 116u || quint64(off) + quint64(mw) * mh > quint64(bytes.size())) { valid = false; break; }
				if (!offs.isEmpty() && off <= offs.last()) { valid = false; break; }
				offs.push_back(off);
			}
			if (valid && offs.size() >= 5) {
				if (v3EmbeddedOut) { *v3EmbeddedOut = false; }
				if (widthOut) { *widthOut = int(w); }
				if (heightOut) { *heightOut = int(h); }
				if (offsetsOut) { *offsetsOut = offs; }
				if (nameOut) { *nameOut = QString::fromLatin1(bytes.left(32).split('\0').first()); }
				if (animOut) { *animOut = QString::fromLatin1(bytes.mid(72, 32).split('\0').first()); }
				if (flagsOut) { *flagsOut = u32le(bytes, 104); }
				if (contentsOut) { *contentsOut = u32le(bytes, 108); }
				if (valueOut) { *valueOut = i32le(bytes, 112); }
				return true;
			}
		}
	}
	return false;
}

bool decodePackBitsRle(const uchar* src, qsizetype srcLen, qsizetype* cursor, uchar* dst, qsizetype dstLen)
{
	qsizetype out = 0;
	while (out < dstLen) {
		if (*cursor >= srcLen) { return false; }
		const qint8 code = static_cast<qint8>(src[(*cursor)++]);
		if (code == -128) {
			continue; // NOP
		}
		if (code >= 0) {
			const qsizetype count = qsizetype(code) + 1;
			if (*cursor + count > srcLen || out + count > dstLen) { return false; }
			std::memcpy(dst + out, src + *cursor, size_t(count));
			*cursor += count;
			out += count;
		} else {
			const qsizetype count = 1 - qsizetype(code);
			if (*cursor >= srcLen || out + count > dstLen) { return false; }
			const uchar value = src[(*cursor)++];
			std::memset(dst + out, value, size_t(count));
			out += count;
		}
	}
	return true;
}

} // namespace

// ---------------------------------------------------------------------------
// Detection
// ---------------------------------------------------------------------------

bool looksLikeDoom3Bimage(const QByteArray& bytes)
{
	if (bytes.size() < 36) { return false; }
	const quint32 magicBe = u32be(bytes, 8);
	const quint32 magicLe = u32le(bytes, 8);
	return magicBe == kBimageMagicLe || magicLe == kBimageMagicLe;
}

bool looksLikeCodIwi(const QByteArray& bytes)
{
	if (bytes.size() < 28) { return false; }
	if (bytes[0] != 'I' || bytes[1] != 'W' || bytes[2] != 'i') { return false; }
	const quint8 ver = quint8(bytes[3]);
	return ver == 5 || ver == 6 || ver == 8 || ver == 9;
}

bool looksLikeDaikatanaWal(const QByteArray& bytes)
{
	return parseDaikatanaWalHeader(bytes, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
}

bool looksLikeQuakeSprite32(const QByteArray& bytes)
{
	return bytes.size() >= 36 && bytes.startsWith("IDSP") && i32le(bytes, 4) == 32;
}

bool looksLikeHexenStartup(const QString& virtualPath, const QByteArray& bytes)
{
	return bytes.size() == 153648 && baseUpper(virtualPath) == QStringLiteral("STARTUP");
}

bool looksLikeZDoomFont(const QByteArray& bytes)
{
	return (bytes.size() >= 8 && bytes.startsWith("FON1"))
		|| (bytes.size() >= 12 && bytes.startsWith("FON2"));
}

bool looksLikeSpecialIdTechLumpImage(const QString& virtualPath, const QByteArray& bytes)
{
	const QString name = baseUpper(virtualPath);
	if (name == QStringLiteral("AUTOPAGE") && bytes.size() == 320 * 158) { return true; }
	if ((name == QStringLiteral("TINTTAB") || name == QStringLiteral("XLATAB") || name == QStringLiteral("TRANMAP")
		|| name == QStringLiteral("TINTTAB.LMP") || name == QStringLiteral("TINTTAB2.LMP")) && bytes.size() == 65536) {
		return true;
	}
	if (name == QStringLiteral("FOGMAP") && bytes.size() == 34 * 256) { return true; }
	if (name == QStringLiteral("CONCHARS.LMP") && bytes.size() == 128 * 128) { return true; }
	if (name == QStringLiteral("COLORMAP.LMP") && (bytes.size() == 64 * 256 || bytes.size() == 64 * 256 + 1)) { return true; }
	return false;
}

// ---------------------------------------------------------------------------
// Doom 3 BFG .bimage (version 10, big-endian or little-endian)
// Reference: id Software DOOM-3-BFG GPL-3.0 neo/renderer/BinaryImageData.h
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeDoom3Bimage(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::Doom3Bimage;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (bytes.size() < 36 || !looksLikeDoom3Bimage(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid or truncated Doom 3 BFG .bimage header.");
		return result;
	}
	const bool bigEndian = (u32be(bytes, 8) == kBimageMagicLe);
	const auto rd32 = [&](qsizetype at) -> qint32 { return bigEndian ? i32be(bytes, at) : i32le(bytes, at); };
	const int textureType = rd32(12);
	const int fmt = rd32(16);
	const int colorFmt = rd32(20);
	const int width = rd32(24);
	const int height = rd32(28);
	const int numLevels = rd32(32);
	if (!validDims(width, height, 0, context) || numLevels < 1 || numLevels > 16) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid Doom 3 BFG .bimage dimensions or mipmap count.");
		return result;
	}

	const int faces = (textureType == 2) ? 6 : 1; // TT_CUBIC == 2
	const int totalImages = numLevels * faces;
	qsizetype cursor = 36;
	qint64 retained = 0;

	const auto decodePayload = [&](const uchar* src, qsizetype dataSize, int w, int h) -> QImage {
		if (fmt == 7) { // FMT_DXT1
			return decodeDxtSurface(src, dataSize, w, h, 1, context);
		}
		if (fmt == 8) { // FMT_DXT5
			QImage img = decodeDxtSurface(src, dataSize, w, h, 5, context);
			applyBimageColorTransform(&img, colorFmt);
			return img;
		}
		QImage img(w, h, QImage::Format_RGBA8888);
		if (img.isNull()) { return {}; }
		if (fmt == 1 || fmt == 2) { // FMT_RGBA8 / FMT_XRGB8
			if (qint64(w) * h * 4 > dataSize) { return {}; }
			for (int y = 0; y < h; ++y) {
				uchar* row = img.scanLine(y);
				std::memcpy(row, src + qint64(y) * w * 4, size_t(w) * 4);
				if (fmt == 2) { for (int x = 0; x < w; ++x) { row[x * 4 + 3] = 255; } }
			}
			return img;
		}
		if (fmt == 3 || fmt == 5 || fmt == 6) { // FMT_ALPHA / FMT_LUM8 / FMT_INT8
			if (qint64(w) * h > dataSize) { return {}; }
			for (int y = 0; y < h; ++y) {
				uchar* row = img.scanLine(y);
				const uchar* s = src + qint64(y) * w;
				for (int x = 0; x < w; ++x) {
					if (fmt == 3) { row[x * 4 + 0] = 255; row[x * 4 + 1] = 255; row[x * 4 + 2] = 255; row[x * 4 + 3] = s[x]; }
					else { row[x * 4 + 0] = s[x]; row[x * 4 + 1] = s[x]; row[x * 4 + 2] = s[x]; row[x * 4 + 3] = 255; }
				}
			}
			return img;
		}
		if (fmt == 4) { // FMT_L8A8
			if (qint64(w) * h * 2 > dataSize) { return {}; }
			for (int y = 0; y < h; ++y) {
				uchar* row = img.scanLine(y);
				const uchar* s = src + qint64(y) * w * 2;
				for (int x = 0; x < w; ++x) {
					const uchar l = s[x * 2 + 0], a = s[x * 2 + 1];
					row[x * 4 + 0] = l; row[x * 4 + 1] = l; row[x * 4 + 2] = l; row[x * 4 + 3] = a;
				}
			}
			return img;
		}
		if (fmt == 12) { // FMT_RGB565
			if (qint64(w) * h * 2 > dataSize) { return {}; }
			for (int y = 0; y < h; ++y) {
				uchar* row = img.scanLine(y);
				const uchar* s = src + qint64(y) * w * 2;
				for (int x = 0; x < w; ++x) {
					const quint16 p = quint16(s[x * 2] | (s[x * 2 + 1] << 8));
					const auto rgb = rgb565ToRgb8(p);
					row[x * 4 + 0] = rgb[0]; row[x * 4 + 1] = rgb[1]; row[x * 4 + 2] = rgb[2]; row[x * 4 + 3] = 255;
				}
			}
			return img;
		}
		return {};
	};

	for (int i = 0; i < totalImages; ++i) {
		if (isCancelled(context)) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Image decoding cancelled."); return result; }
		if (cursor + 20 > bytes.size()) { break; }
		const int level = rd32(cursor);
		const int destZ = rd32(cursor + 4);
		const int mw = rd32(cursor + 8);
		const int mh = rd32(cursor + 12);
		const int dataSize = rd32(cursor + 16);
		cursor += 20;
		if (dataSize <= 0 || cursor + dataSize > bytes.size() || !validDims(mw, mh, retained, context)) {
			break;
		}
		if (destZ == 0) {
			QImage surface = decodePayload(reinterpret_cast<const uchar*>(bytes.constData() + cursor), dataSize, mw, mh);
			if (!surface.isNull()) {
				retained += qint64(mw) * mh;
				result.mipLevels.push_back(std::move(surface));
			} else if (level == 0) {
				result.error = QCoreApplication::translate("SlopStudioExtraImage", "Unsupported Doom 3 BFG .bimage pixel format (%1).").arg(fmt);
				return result;
			}
		}
		cursor += dataSize;
	}
	if (result.mipLevels.isEmpty()) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "No decodable mip surfaces were found in the Doom 3 BFG .bimage file.");
		return result;
	}
	result.image = result.mipLevels.first();
	if (result.mipLevels.size() < 2) { result.mipLevels.clear(); }

	static const char* kFmtNames[] = {"NONE", "RGBA8", "XRGB8", "ALPHA", "L8A8", "LUM8", "INT8", "DXT1", "DXT5", "DEPTH", "X16", "Y16_X16", "RGB565"};
	static const char* kColorNames[] = {"DEFAULT", "NORMAL_DXT5", "YCOCG_DXT5", "GREEN_ALPHA"};
	const QString fmtName = (fmt >= 0 && fmt < int(std::size(kFmtNames))) ? QString::fromLatin1(kFmtNames[fmt]) : QString::number(fmt);
	const QString colorName = (colorFmt >= 0 && colorFmt < int(std::size(kColorNames))) ? QString::fromLatin1(kColorNames[colorFmt]) : QString::number(colorFmt);
	result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "Doom 3 BFG .bimage v10 (%1): %2 × %3, %4 mip(s)")
		.arg(bigEndian ? QStringLiteral("big-endian") : QStringLiteral("little-endian")).arg(width).arg(height).arg(numLevels);
	result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "Pixel format: %1 · Color format: %2 · Type: %3")
		.arg(fmtName, colorName, textureType == 2 ? QStringLiteral("Cubemap") : QStringLiteral("2D"));
	finalizeExtraResult(&result, IdTechImageFormat::Doom3Bimage, context);
	return result;
}

QByteArray encodeDoom3Bimage(const QVector<QImage>& mips, bool useDxt5, const TextureProgress& progress)
{
	if (mips.isEmpty() || mips.first().isNull()) { return {}; }
	const int baseW = mips.first().width();
	const int baseH = mips.first().height();
	if (baseW <= 0 || baseH <= 0) { return {}; }

	QByteArray out;
	// 36-byte big-endian bimageFile_t header
	appendBe64(out, 0u);              // sourceFileTime (deterministic)
	appendBe32(out, kBimageMagicLe);  // headerMagic (BIMAGE_MAGIC)
	appendBe32(out, 1u);              // TT_2D
	appendBe32(out, useDxt5 ? 8u : 1u); // FMT_DXT5 (8) or FMT_RGBA8 (1)
	appendBe32(out, 0u);              // CFM_DEFAULT
	appendBe32(out, quint32(baseW));
	appendBe32(out, quint32(baseH));
	appendBe32(out, quint32(mips.size()));

	if (useDxt5) {
		// Reuse our tested DXT5 block encoder (strip the 128-byte DDS header).
		const QByteArray dds = encodeDdsDxt5(mips, progress);
		if (dds.size() <= 128) { return {}; }
		qsizetype ddsCursor = 128;
		for (int level = 0; level < mips.size(); ++level) {
			const int w = mips[level].width();
			const int h = mips[level].height();
			const qsizetype payloadBytes = qsizetype((w + 3) / 4) * ((h + 3) / 4) * 16;
			if (ddsCursor + payloadBytes > dds.size()) { return {}; }
			appendBe32(out, quint32(level));
			appendBe32(out, 0u);
			appendBe32(out, quint32(w));
			appendBe32(out, quint32(h));
			appendBe32(out, quint32(payloadBytes));
			out.append(dds.constData() + ddsCursor, payloadBytes);
			ddsCursor += payloadBytes;
		}
		return out;
	}

	for (int level = 0; level < mips.size(); ++level) {
		if (progress && !progress(level, mips.size())) { return {}; }
		const QImage rgba = mips[level].convertToFormat(QImage::Format_RGBA8888);
		const int w = rgba.width(), h = rgba.height();
		const qsizetype payloadBytes = qsizetype(w) * h * 4;
		appendBe32(out, quint32(level));
		appendBe32(out, 0u);
		appendBe32(out, quint32(w));
		appendBe32(out, quint32(h));
		appendBe32(out, quint32(payloadBytes));
		for (int y = 0; y < h; ++y) {
			out.append(reinterpret_cast<const char*>(rgba.constScanLine(y)), w * 4);
		}
	}
	return out;
}

// ---------------------------------------------------------------------------
// Call of Duty .iwi (Infinity Ward Image, versions 5/6/8/9)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeCodIwi(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::CodIwi;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (!looksLikeCodIwi(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid Call of Duty .iwi header.");
		return result;
	}
	const quint8 version = quint8(bytes[3]);
	quint8 fmt = 0;
	quint8 flags = 0;
	int w = 0, h = 0;
	qsizetype dataOffset = 0;
	if (version == 5 || version == 6) {
		if (bytes.size() < 28) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Truncated IWI v5/v6 header."); return result; }
		fmt = quint8(bytes[4]);
		flags = quint8(bytes[5]);
		w = int(u16le(bytes, 6));
		h = int(u16le(bytes, 8));
		// Mipmap offset table starts at byte 12 (v5) or 12..28 (v6); base surface starts at headerSize (28)
		// or mipOffset[0] when present and valid.
		const qsizetype headerSize = (version == 5) ? 28 : 28;
		const quint32 off0 = u32le(bytes, 12);
		dataOffset = (off0 >= quint32(headerSize) && off0 < quint32(bytes.size())) ? qsizetype(off0) : headerSize;
	} else {
		// v8/v9: format at 4, flags at 5, width at 6, height at 8, depth at 10, mip table at 16..48, payload at 32/64.
		if (bytes.size() < 32) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Truncated IWI v8/v9 header."); return result; }
		fmt = quint8(bytes[4]);
		flags = quint8(bytes[5]);
		w = int(u16le(bytes, 6));
		h = int(u16le(bytes, 8));
		const quint32 off0 = u32le(bytes, 16);
		dataOffset = (off0 >= 32u && off0 < quint32(bytes.size())) ? qsizetype(off0) : 32;
	}
	if (!validDims(w, h, 0, context) || dataOffset >= bytes.size()) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid Call of Duty .iwi dimensions or payload offset.");
		return result;
	}
	const uchar* src = reinterpret_cast<const uchar*>(bytes.constData() + dataOffset);
	const qsizetype avail = bytes.size() - dataOffset;
	if (fmt == 0x0B) {
		result.image = decodeDxtSurface(src, avail, w, h, 1, context);
	} else if (fmt == 0x0C) {
		result.image = decodeDxtSurface(src, avail, w, h, 3, context);
	} else if (fmt == 0x0D) {
		result.image = decodeDxtSurface(src, avail, w, h, 5, context);
	} else if (fmt == 0x01 && qint64(w) * h * 4 <= avail) { // ARGB32 / BGRA
		QImage img(w, h, QImage::Format_RGBA8888);
		for (int y = 0; y < h; ++y) {
			uchar* row = img.scanLine(y);
			const uchar* s = src + qint64(y) * w * 4;
			for (int x = 0; x < w; ++x) {
				row[x * 4 + 0] = s[x * 4 + 2];
				row[x * 4 + 1] = s[x * 4 + 1];
				row[x * 4 + 2] = s[x * 4 + 0];
				row[x * 4 + 3] = s[x * 4 + 3];
			}
		}
		result.image = img;
	} else if (fmt == 0x02 && qint64(w) * h * 3 <= avail) { // RGB24 / BGR
		QImage img(w, h, QImage::Format_RGBA8888);
		for (int y = 0; y < h; ++y) {
			uchar* row = img.scanLine(y);
			const uchar* s = src + qint64(y) * w * 3;
			for (int x = 0; x < w; ++x) {
				row[x * 4 + 0] = s[x * 3 + 2];
				row[x * 4 + 1] = s[x * 3 + 1];
				row[x * 4 + 2] = s[x * 3 + 0];
				row[x * 4 + 3] = 255;
			}
		}
		result.image = img;
	} else if (fmt == 0x03 && qint64(w) * h * 2 <= avail) { // GA16
		QImage img(w, h, QImage::Format_RGBA8888);
		for (int y = 0; y < h; ++y) {
			uchar* row = img.scanLine(y);
			const uchar* s = src + qint64(y) * w * 2;
			for (int x = 0; x < w; ++x) {
				row[x * 4 + 0] = s[x * 2]; row[x * 4 + 1] = s[x * 2]; row[x * 4 + 2] = s[x * 2]; row[x * 4 + 3] = s[x * 2 + 1];
			}
		}
		result.image = img;
	} else if (fmt == 0x04 && qint64(w) * h <= avail) { // A8
		QImage img(w, h, QImage::Format_RGBA8888);
		for (int y = 0; y < h; ++y) {
			uchar* row = img.scanLine(y);
			const uchar* s = src + qint64(y) * w;
			for (int x = 0; x < w; ++x) {
				row[x * 4 + 0] = 255; row[x * 4 + 1] = 255; row[x * 4 + 2] = 255; row[x * 4 + 3] = s[x];
			}
		}
		result.image = img;
	} else {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Unsupported or truncated Call of Duty .iwi pixel format (0x%1).").arg(fmt, 2, 16, QLatin1Char('0'));
		return result;
	}
	result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "Call of Duty IWI v%1: %2 × %3 (format 0x%4, flags 0x%5)")
		.arg(version).arg(w).arg(h).arg(fmt, 2, 16, QLatin1Char('0')).arg(flags, 2, 16, QLatin1Char('0'));
	finalizeExtraResult(&result, IdTechImageFormat::CodIwi, context);
	return result;
}

// ---------------------------------------------------------------------------
// Daikatana .wal (v3 embedded-palette 9-mip or 8-mip layout)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeDaikatanaWal(const QByteArray& bytes, const IdTechPalette& palette, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::DaikatanaWal;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	bool v3Embedded = false;
	int w = 0, h = 0;
	QVector<quint32> offsets;
	if (!parseDaikatanaWalHeader(bytes, &v3Embedded, &w, &h, &offsets, &result.textureName, &result.animationNextName,
			&result.surfaceFlags, &result.contentFlags, &result.surfaceValue)) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid Daikatana .wal header.");
		return result;
	}

	QVector<QRgb> colors(256);
	if (v3Embedded) {
		const uchar* p = reinterpret_cast<const uchar*>(bytes.constData() + 120);
		for (int i = 0; i < 256; ++i) {
			colors[i] = qRgba(p[i * 3 + 0], p[i * 3 + 1], p[i * 3 + 2], i == 255 ? 0 : 255);
		}
		result.paletteId = QStringLiteral("daikatana-wal-embedded");
		result.paletteSourceVirtualPath = QStringLiteral("embedded");
	} else {
		for (int i = 0; i < 256; ++i) { colors[i] = palette.colorAt(i); }
		result.paletteId = palette.id;
	}

	qint64 retained = 0;
	for (int level = 0; level < offsets.size(); ++level) {
		if (isCancelled(context)) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Image decoding cancelled."); return result; }
		const int mw = std::max(1, w >> level);
		const int mh = std::max(1, h >> level);
		if (!validDims(mw, mh, retained, context)) { break; }
		QImage mip(mw, mh, QImage::Format_Indexed8);
		mip.setColorTable(colors);
		if (mip.isNull()) { break; }
		for (int y = 0; y < mh; ++y) {
			std::memcpy(mip.scanLine(y), bytes.constData() + offsets[level] + qint64(y) * mw, size_t(mw));
		}
		retained += qint64(mw) * mh;
		result.mipLevels.push_back(std::move(mip));
	}
	if (result.mipLevels.isEmpty()) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Unable to decode Daikatana .wal mip levels.");
		return result;
	}
	result.image = result.mipLevels.first();
	result.paletted = true;
	result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "Daikatana WAL (%1): %2 × %3, %4 mip(s)")
		.arg(v3Embedded ? QStringLiteral("v3 embedded palette") : QStringLiteral("8-mip"))
		.arg(w).arg(h).arg(result.mipLevels.size());
	finalizeExtraResult(&result, IdTechImageFormat::DaikatanaWal, context);
	return result;
}

// ---------------------------------------------------------------------------
// Quake / DarkPlaces IDSP version 32 (32-bit RGBA sprite, .spr32)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeQuakeSprite32(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::QuakeSprite32;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (!looksLikeQuakeSprite32(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid IDSP v32 sprite header.");
		return result;
	}
	const int type = i32le(bytes, 8);
	const int maxW = i32le(bytes, 16);
	const int maxH = i32le(bytes, 20);
	const int numFrames = i32le(bytes, 24);
	if (numFrames <= 0 || numFrames > 4096) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid IDSP v32 frame count.");
		return result;
	}

	qsizetype cursor = 36;
	qint64 retained = 0;
	auto readOneFrame = [&](int durationMs, const QString& label) -> bool {
		if (cursor + 16 > bytes.size()) { return false; }
		const int ox = i32le(bytes, cursor);
		const int oy = i32le(bytes, cursor + 4);
		const int fw = i32le(bytes, cursor + 8);
		const int fh = i32le(bytes, cursor + 12);
		cursor += 16;
		const qint64 byteCount = qint64(fw) * fh * 4;
		if (!validDims(fw, fh, retained, context) || cursor + byteCount > bytes.size()) { return false; }
		QImage img(fw, fh, QImage::Format_RGBA8888);
		if (img.isNull()) { return false; }
		for (int y = 0; y < fh; ++y) {
			std::memcpy(img.scanLine(y), bytes.constData() + cursor + qint64(y) * fw * 4, size_t(fw) * 4);
		}
		cursor += byteCount;
		retained += qint64(fw) * fh;
		IdTechImageFrame frame;
		frame.image = std::move(img);
		frame.originX = ox;
		frame.originY = oy;
		frame.durationMs = durationMs;
		frame.label = label;
		result.frames.push_back(std::move(frame));
		return true;
	};

	for (int f = 0; f < numFrames; ++f) {
		if (isCancelled(context)) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Image decoding cancelled."); return result; }
		if (cursor + 4 > bytes.size()) { break; }
		const int group = i32le(bytes, cursor);
		cursor += 4;
		if (group == 0) {
			if (!readOneFrame(100, QCoreApplication::translate("SlopStudioExtraImage", "Frame %1").arg(result.frames.size() + 1))) { break; }
		} else {
			if (cursor + 4 > bytes.size()) { break; }
			const int groupCount = i32le(bytes, cursor);
			cursor += 4;
			if (groupCount <= 0 || groupCount > 1024 || cursor + groupCount * 4 > bytes.size()) { break; }
			QVector<float> intervals(groupCount);
			for (int g = 0; g < groupCount; ++g) {
				std::memcpy(&intervals[g], bytes.constData() + cursor + g * 4, 4);
			}
			cursor += groupCount * 4;
			float prev = 0.0f;
			for (int g = 0; g < groupCount; ++g) {
				const float dt = std::max(0.001f, intervals[g] - prev);
				prev = intervals[g];
				if (!readOneFrame(int(std::lround(dt * 1000.0f)), QCoreApplication::translate("SlopStudioExtraImage", "Group %1 · Frame %2").arg(f + 1).arg(g + 1))) { break; }
			}
		}
	}
	if (result.frames.isEmpty()) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Unable to decode any frames from IDSP v32 sprite.");
		return result;
	}
	result.image = result.frames.first().image;
	result.leftOffset = result.frames.first().originX;
	result.topOffset = result.frames.first().originY;
	result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "DarkPlaces / FTEQW IDSP v32 RGBA sprite: %1 frame(s), max %2 × %3, type %4")
		.arg(result.frames.size()).arg(maxW).arg(maxH).arg(type);
	finalizeExtraResult(&result, IdTechImageFormat::QuakeSprite32, context);
	return result;
}

QByteArray encodeQuakeSprite32(const QVector<QImage>& frames, const QVector<QPoint>& origins, int type, int syncType)
{
	if (frames.isEmpty()) { return {}; }
	int maxW = 0, maxH = 0;
	for (const QImage& f : frames) {
		if (f.isNull()) { return {}; }
		maxW = std::max(maxW, f.width());
		maxH = std::max(maxH, f.height());
	}
	const float radius = std::sqrt(float(maxW * maxW + maxH * maxH)) * 0.5f;
	QByteArray out;
	out.append("IDSP", 4);
	appendLe32(out, 32u);
	appendLe32(out, quint32(type));
	appendLeFloat(out, radius);
	appendLe32(out, quint32(maxW));
	appendLe32(out, quint32(maxH));
	appendLe32(out, quint32(frames.size()));
	appendLeFloat(out, 0.0f); // beamLength
	appendLe32(out, quint32(syncType));
	for (qsizetype i = 0; i < frames.size(); ++i) {
		const QImage rgba = frames[i].convertToFormat(QImage::Format_RGBA8888);
		const QPoint origin = (i < origins.size()) ? origins[i] : QPoint(-rgba.width() / 2, rgba.height() / 2);
		appendLe32(out, 0u); // single frame
		appendLe32(out, quint32(origin.x()));
		appendLe32(out, quint32(origin.y()));
		appendLe32(out, quint32(rgba.width()));
		appendLe32(out, quint32(rgba.height()));
		for (int y = 0; y < rgba.height(); ++y) {
			out.append(reinterpret_cast<const char*>(rgba.constScanLine(y)), rgba.width() * 4);
		}
	}
	return out;
}

// ---------------------------------------------------------------------------
// Hexen STARTUP (640x480 4-bit planar EGA/VGA, 153,648 bytes)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeHexenStartup(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::HexenStartup;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (bytes.size() != 153648) {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Hexen STARTUP lump must be exactly 153,648 bytes.");
		return result;
	}
	const uchar* data = reinterpret_cast<const uchar*>(bytes.constData());
	QVector<QRgb> pal(16);
	for (int i = 0; i < 16; ++i) {
		// 6-bit VGA DAC entries (0..63) scaled cleanly to 0..255.
		const int r = (data[i * 3 + 0] & 0x3F) * 255 / 63;
		const int g = (data[i * 3 + 1] & 0x3F) * 255 / 63;
		const int b = (data[i * 3 + 2] & 0x3F) * 255 / 63;
		pal[i] = qRgba(r, g, b, 255);
	}
	QImage img(640, 480, QImage::Format_Indexed8);
	img.setColorTable(pal);
	const uchar* planes = data + 48;
	constexpr qsizetype kPlaneBytes = 38400; // (640 / 8) * 480
	for (int y = 0; y < 480; ++y) {
		if (isCancelled(context)) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Image decoding cancelled."); return result; }
		uchar* row = img.scanLine(y);
		for (int xb = 0; xb < 80; ++xb) {
			const qsizetype off = qsizetype(y) * 80 + xb;
			const uchar p0 = planes[0 * kPlaneBytes + off];
			const uchar p1 = planes[1 * kPlaneBytes + off];
			const uchar p2 = planes[2 * kPlaneBytes + off];
			const uchar p3 = planes[3 * kPlaneBytes + off];
			for (int bit = 0; bit < 8; ++bit) {
				const int shift = 7 - bit;
				const uchar idx = quint8(((p0 >> shift) & 1) | (((p1 >> shift) & 1) << 1)
					| (((p2 >> shift) & 1) << 2) | (((p3 >> shift) & 1) << 3));
				row[xb * 8 + bit] = idx;
			}
		}
	}
	result.image = std::move(img);
	result.paletted = true;
	result.paletteId = QStringLiteral("hexen-startup-vga16");
	result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "Hexen STARTUP 640 × 480 4-bit planar VGA startup screen (16-colour DAC palette)");
	finalizeExtraResult(&result, IdTechImageFormat::HexenStartup, context);
	return result;
}

// ---------------------------------------------------------------------------
// ZDoom / Hexen FON1 (console font) & FON2 (paletted big font)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeZDoomFont(const QByteArray& bytes, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::ZDoomFont;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	if (bytes.size() >= 8 && bytes.startsWith("FON1")) {
		const int gw = int(u16le(bytes, 4));
		const int gh = int(u16le(bytes, 6));
		if (gw <= 0 || gh <= 0 || gw > 256 || gh > 256) {
			result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid FON1 glyph dimensions.");
			return result;
		}
		const qsizetype totalPx = qsizetype(gw) * gh * 256;
		QByteArray unpacked(totalPx, '\0');
		qsizetype cursor = 8;
		if (!decodePackBitsRle(reinterpret_cast<const uchar*>(bytes.constData()), bytes.size(), &cursor,
				reinterpret_cast<uchar*>(unpacked.data()), totalPx)) {
			result.error = QCoreApplication::translate("SlopStudioExtraImage", "Truncated or invalid FON1 PackBits RLE payload.");
			return result;
		}
		QImage sheet(gw * 16, gh * 16, QImage::Format_RGBA8888);
		sheet.fill(QColor(22, 24, 28, 255));
		const uchar* src = reinterpret_cast<const uchar*>(unpacked.constData());
		for (int g = 0; g < 256; ++g) {
			const int gx = (g % 16) * gw;
			const int gy = (g / 16) * gh;
			for (int y = 0; y < gh; ++y) {
				uchar* row = sheet.scanLine(gy + y) + gx * 4;
				for (int x = 0; x < gw; ++x) {
					const uchar v = src[(g * gh + y) * gw + x];
					if (v != 0) {
						row[x * 4 + 0] = v; row[x * 4 + 1] = v; row[x * 4 + 2] = v; row[x * 4 + 3] = 255;
					}
				}
			}
		}
		result.image = std::move(sheet);
		result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "ZDoom FON1 monochrome console font: 256 glyphs, %1 × %2 per cell").arg(gw).arg(gh);
		finalizeExtraResult(&result, IdTechImageFormat::ZDoomFont, context);
		return result;
	}
	if (bytes.size() >= 12 && bytes.startsWith("FON2")) {
		const int gh = int(u16le(bytes, 4));
		const int first = int(quint8(bytes[6]));
		const int last = int(quint8(bytes[7]));
		const bool constantWidth = quint8(bytes[8]) != 0;
		const int palActive = int(quint8(bytes[10]));
		const quint8 flags = quint8(bytes[11]);
		if (gh <= 0 || gh > 256 || last < first) {
			result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid FON2 header dimensions or character range.");
			return result;
		}
		qsizetype cursor = 12;
		int kerning = 0;
		if ((flags & 1u) != 0) {
			if (cursor + 2 > bytes.size()) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Truncated FON2 kerning field."); return result; }
			kerning = int(i16le(bytes, cursor));
			cursor += 2;
		}
		const int glyphCount = last - first + 1;
		QVector<int> widths(glyphCount, 0);
		int maxW = 1;
		if (constantWidth) {
			if (cursor + 2 > bytes.size()) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Truncated FON2 constant width."); return result; }
			const int w = int(u16le(bytes, cursor));
			cursor += 2;
			std::fill(widths.begin(), widths.end(), w);
			maxW = std::max(1, w);
		} else {
			if (cursor + glyphCount * 2 > bytes.size()) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Truncated FON2 width table."); return result; }
			for (int i = 0; i < glyphCount; ++i) {
				widths[i] = int(u16le(bytes, cursor));
				cursor += 2;
				maxW = std::max(maxW, widths[i]);
			}
		}
		const int palEntries = palActive + 1;
		if (cursor + palEntries * 3 > bytes.size()) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Truncated FON2 embedded palette."); return result; }
		QVector<QRgb> pal(256, qRgba(0, 0, 0, 0));
		for (int i = 0; i < palEntries && i < 256; ++i) {
			const uchar r = quint8(bytes[cursor + i * 3 + 0]);
			const uchar g = quint8(bytes[cursor + i * 3 + 1]);
			const uchar b = quint8(bytes[cursor + i * 3 + 2]);
			const bool transparent = (i == 0 || i == palActive);
			pal[i] = qRgba(r, g, b, transparent ? 0 : 255);
		}
		cursor += palEntries * 3;

		const int cols = 16;
		const int rows = (glyphCount + cols - 1) / cols;
		const int cellW = std::min(128, maxW + 4);
		const int cellH = std::min(128, gh + 4);
		QImage sheet(cols * cellW, std::max(1, rows) * cellH, QImage::Format_RGBA8888);
		sheet.fill(QColor(22, 24, 28, 255));
		int populated = 0;
		for (int i = 0; i < glyphCount; ++i) {
			const int w = widths[i];
			if (w <= 0 || w > 256) { continue; }
			QByteArray px(qsizetype(w) * gh, '\0');
			if (!decodePackBitsRle(reinterpret_cast<const uchar*>(bytes.constData()), bytes.size(), &cursor,
					reinterpret_cast<uchar*>(px.data()), px.size())) {
				break;
			}
			++populated;
			const int gx = (i % cols) * cellW + 2;
			const int gy = (i / cols) * cellH + 2;
			for (int y = 0; y < gh && gy + y < sheet.height(); ++y) {
				uchar* dstRow = sheet.scanLine(gy + y);
				for (int x = 0; x < w && gx + x < sheet.width(); ++x) {
					const QRgb c = pal[quint8(px[y * w + x])];
					if (qAlpha(c) > 0) {
						dstRow[(gx + x) * 4 + 0] = quint8(qRed(c));
						dstRow[(gx + x) * 4 + 1] = quint8(qGreen(c));
						dstRow[(gx + x) * 4 + 2] = quint8(qBlue(c));
						dstRow[(gx + x) * 4 + 3] = quint8(qAlpha(c));
					}
				}
			}
		}
		result.image = std::move(sheet);
		result.detailLines << QCoreApplication::translate("SlopStudioExtraImage", "ZDoom FON2 paletted big font: chars %1..%2 (%3 populated), height %4, %5 colours, kerning %6")
			.arg(first).arg(last).arg(populated).arg(gh).arg(palEntries).arg(kerning);
		finalizeExtraResult(&result, IdTechImageFormat::ZDoomFont, context);
		return result;
	}
	result.error = QCoreApplication::translate("SlopStudioExtraImage", "Invalid ZDoom FON1/FON2 header.");
	return result;
}

// ---------------------------------------------------------------------------
// Special idTech 1 & 2 raw graphic & lookup-table lumps
// (AUTOPAGE, TINTTAB, XLATAB, TRANMAP, FOGMAP, conchars.lmp, colormap.lmp)
// ---------------------------------------------------------------------------

IdTechImageDecodeResult decodeSpecialIdTechLumpImage(const QString& virtualPath, const QByteArray& bytes, const IdTechPalette& palette, const IdTechImageDecodeContext& context)
{
	IdTechImageDecodeResult result;
	result.format = IdTechImageFormat::Raw;
	result.formatId = idTechImageFormatId(result.format);
	result.formatName = idTechImageFormatDisplayName(result.format);
	const QString name = baseUpper(virtualPath);

	int w = 0, h = 0;
	bool index0Transparent = false;
	QString label;
	if (name == QStringLiteral("AUTOPAGE") && bytes.size() == 320 * 158) {
		w = 320; h = 158;
		label = QCoreApplication::translate("SlopStudioExtraImage", "Heretic/Hexen AUTOPAGE automap parchment (320 × 158 indexed)");
	} else if ((name == QStringLiteral("TINTTAB") || name == QStringLiteral("XLATAB") || name == QStringLiteral("TRANMAP")
		|| name == QStringLiteral("TINTTAB.LMP") || name == QStringLiteral("TINTTAB2.LMP")) && bytes.size() == 65536) {
		w = 256; h = 256;
		label = QCoreApplication::translate("SlopStudioExtraImage", "idTech1/2 %1 256 × 256 translucency lookup table").arg(name);
	} else if (name == QStringLiteral("FOGMAP") && bytes.size() == 34 * 256) {
		w = 256; h = 34;
		label = QCoreApplication::translate("SlopStudioExtraImage", "Hexen FOGMAP 34 × 256 fog shade colormap");
	} else if (name == QStringLiteral("CONCHARS.LMP") && bytes.size() == 128 * 128) {
		w = 128; h = 128;
		index0Transparent = true;
		label = QCoreApplication::translate("SlopStudioExtraImage", "Quake conchars.lmp 128 × 128 console font sheet (16 × 16 glyphs)");
	} else if (name == QStringLiteral("COLORMAP.LMP") && (bytes.size() == 64 * 256 || bytes.size() == 64 * 256 + 1)) {
		w = 256; h = 64;
		label = QCoreApplication::translate("SlopStudioExtraImage", "Quake colormap.lmp 64 × 256 lighting shade table");
	} else {
		result.error = QCoreApplication::translate("SlopStudioExtraImage", "Unrecognized special idTech graphic lump.");
		return result;
	}

	QVector<QRgb> colors(256);
	for (int i = 0; i < 256; ++i) {
		QRgb c = palette.colorAt(i);
		if (index0Transparent && i == 0) { c &= 0x00ffffffu; }
		colors[i] = c;
	}
	QImage img(w, h, QImage::Format_Indexed8);
	img.setColorTable(colors);
	for (int y = 0; y < h; ++y) {
		if (isCancelled(context)) { result.error = QCoreApplication::translate("SlopStudioExtraImage", "Image decoding cancelled."); return result; }
		std::memcpy(img.scanLine(y), bytes.constData() + qint64(y) * w, size_t(w));
	}
	result.image = std::move(img);
	result.paletted = true;
	result.paletteId = palette.id;
	result.detailLines << label;
	finalizeExtraResult(&result, IdTechImageFormat::Raw, context);
	return result;
}

} // namespace slopstudio
