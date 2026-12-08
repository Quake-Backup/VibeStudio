#include "core/font_atlas.h"

#include "core/fontdat.h"
#include "core/package_archive.h"
#include "core/texture_export.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QPen>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numeric>

namespace slopstudio {
namespace {

// Quake III Arena (ioquake3 code/qcommon/q_shared.h, code/renderer/tr_font.c)
// and Doom 3 (neo/renderer/RenderSystem.h, neo/renderer/tr_font.cpp) binary
// fontInfo_t constants: 256 x 80-byte glyphInfo_t + 4-byte glyphScale + 64-byte name.
constexpr int kQ3GlyphCount = 256;
constexpr int kQ3GlyphBytes = 80;
constexpr int kQ3ShaderNameBytes = 32;
constexpr int kQ3FontNameBytes = 64;
constexpr int kQ3FontDatBytes = kQ3GlyphCount * kQ3GlyphBytes + 4 + kQ3FontNameBytes; // 20548

constexpr int kMaxAtlasDimension = 4096;
constexpr int kMaxAtlasPages = 64;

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

void writeFixedString(QByteArray* out, const QString& text, int fieldBytes)
{
	const QByteArray utf8 = text.toLatin1();
	const int copyLen = static_cast<int>(std::min<qsizetype>(utf8.size(), std::max(0, fieldBytes - 1)));
	QByteArray slot(fieldBytes, '\0');
	if (copyLen > 0) {
		std::memcpy(slot.data(), utf8.constData(), static_cast<size_t>(copyLen));
	}
	out->append(slot);
}

QString readFixedCString(const QByteArray& bytes, int offset, int maxLen, bool* validAscii = nullptr)
{
	if (validAscii) {
		*validAscii = true;
	}
	if (offset < 0 || offset + maxLen > bytes.size()) {
		if (validAscii) {
			*validAscii = false;
		}
		return {};
	}
	int len = 0;
	while (len < maxLen && bytes.at(offset + len) != '\0') {
		const unsigned char c = static_cast<unsigned char>(bytes.at(offset + len));
		if (c < 0x20 || c > 0x7E) {
			if (validAscii) {
				*validAscii = false;
			}
		}
		++len;
	}
	return QString::fromLatin1(bytes.constData() + offset, len);
}

bool isPowerOfTwo(int v)
{
	return v > 0 && (v & (v - 1)) == 0;
}

bool uvReasonable(float v)
{
	return std::isfinite(v) && v >= -0.05f && v <= 1.05f;
}

bool metricReasonable(int v, int lo = -4096, int hi = 4096)
{
	return v >= lo && v <= hi;
}

QString normalizeSlashPath(QString path)
{
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (path.startsWith(QLatin1Char('/'))) {
		path.remove(0, 1);
	}
	return path;
}

QString sanitizedFamilySlug(const QString& family)
{
	QString out;
	out.reserve(family.size());
	for (const QChar c : family.toLower()) {
		if (c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('-')) {
			out.append(c);
		} else if (c.isSpace() && !out.isEmpty() && !out.endsWith(QLatin1Char('_'))) {
			out.append(QLatin1Char('_'));
		}
	}
	while (out.endsWith(QLatin1Char('_'))) {
		out.chop(1);
	}
	return out.isEmpty() ? QStringLiteral("custom") : out;
}

int inferPointSizeFromPathOrScale(const QString& path, float glyphScale)
{
	static const QRegularExpression kSizeRe(QStringLiteral("(?:_|/|-)(\\d{1,3})\\.dat$"), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch m = kSizeRe.match(path);
	if (m.hasMatch()) {
		const int sz = m.captured(1).toInt();
		if (sz >= 6 && sz <= 128) {
			return sz;
		}
	}
	if (std::isfinite(glyphScale) && glyphScale > 0.1f && glyphScale <= 16.0f) {
		const int inferred = qRound(48.0f / glyphScale);
		if (inferred >= 6 && inferred <= 128) {
			return inferred;
		}
	}
	return 24;
}

// Compact 5x7 uppercase/ASCII pixel bitmap fallback for headless QCoreApplication runs.
std::array<quint8, 7> fallbackBitmap5x7(quint32 code)
{
	const quint32 c = (code >= 'a' && code <= 'z') ? (code - 32u) : code;
	switch (c) {
	case ' ': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
	case '!': return {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04};
	case '"': return {0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00};
	case '#': return {0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00};
	case '$': return {0x04, 0x0F, 0x14, 0x0E, 0x05, 0x1E, 0x04};
	case '%': return {0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13};
	case '&': return {0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D};
	case '\'': return {0x04, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00};
	case '(': return {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02};
	case ')': return {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08};
	case '*': return {0x00, 0x0A, 0x04, 0x1F, 0x04, 0x0A, 0x00};
	case '+': return {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00};
	case ',': return {0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08};
	case '-': return {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
	case '.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x06};
	case '/': return {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10};
	case '0': return {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
	case '1': return {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
	case '2': return {0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F};
	case '3': return {0x0E, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0E};
	case '4': return {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
	case '5': return {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E};
	case '6': return {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E};
	case '7': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
	case '8': return {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
	case '9': return {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C};
	case ':': return {0x00, 0x06, 0x06, 0x00, 0x06, 0x06, 0x00};
	case ';': return {0x00, 0x06, 0x06, 0x00, 0x06, 0x04, 0x08};
	case '<': return {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02};
	case '=': return {0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00};
	case '>': return {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08};
	case '?': return {0x0E, 0x11, 0x01, 0x06, 0x04, 0x00, 0x04};
	case '@': return {0x0E, 0x11, 0x17, 0x15, 0x17, 0x10, 0x0E};
	case 'A': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
	case 'B': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
	case 'C': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
	case 'D': return {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E};
	case 'E': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
	case 'F': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
	case 'G': return {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F};
	case 'H': return {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
	case 'I': return {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E};
	case 'J': return {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C};
	case 'K': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
	case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
	case 'M': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
	case 'N': return {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
	case 'O': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
	case 'P': return {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
	case 'Q': return {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D};
	case 'R': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
	case 'S': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
	case 'T': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
	case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
	case 'V': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
	case 'W': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11};
	case 'X': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
	case 'Y': return {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04};
	case 'Z': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F};
	case '[': return {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E};
	case '\\': return {0x10, 0x10, 0x08, 0x04, 0x02, 0x01, 0x01};
	case ']': return {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E};
	case '^': return {0x04, 0x0A, 0x11, 0x00, 0x00, 0x00, 0x00};
	case '_': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F};
	case '{': return {0x06, 0x08, 0x08, 0x10, 0x08, 0x08, 0x06};
	case '|': return {0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
	case '}': return {0x0C, 0x02, 0x02, 0x01, 0x02, 0x02, 0x0C};
	case '~': return {0x00, 0x08, 0x15, 0x02, 0x00, 0x00, 0x00};
	default: return {0x1F, 0x11, 0x15, 0x15, 0x11, 0x1F, 0x00};
	}
}

QColor quake3ColorForDigit(QChar digit, const QColor& fallback)
{
	switch (digit.unicode()) {
	case '0': return QColor(42, 46, 54);    // Black (slightly lifted so readable on dark)
	case '1': return QColor(235, 68, 68);   // Red
	case '2': return QColor(78, 214, 96);   // Green
	case '3': return QColor(246, 214, 68);  // Yellow
	case '4': return QColor(88, 148, 248);  // Blue
	case '5': return QColor(74, 224, 232);  // Cyan
	case '6': return QColor(224, 96, 224);  // Magenta
	case '7': return QColor(248, 250, 252); // White
	case '8': return QColor(232, 132, 26);  // Orange (Slop Orange / Q3 extended)
	case '9': return QColor(168, 174, 186); // Grey
	default: return fallback;
	}
}

QImage tintGlyphSlice(const QImage& slice, const QColor& tint, bool imageHasTransparency)
{
	QImage rgba = slice.convertToFormat(QImage::Format_RGBA8888);
	if (rgba.isNull()) {
		return {};
	}
	const int tr = tint.red();
	const int tg = tint.green();
	const int tb = tint.blue();
	const int ta = tint.alpha();
	for (int y = 0; y < rgba.height(); ++y) {
		uchar* row = rgba.scanLine(y);
		for (int x = 0; x < rgba.width(); ++x) {
			const int r = row[x * 4 + 0];
			const int g = row[x * 4 + 1];
			const int b = row[x * 4 + 2];
			const int a = row[x * 4 + 3];
			if (imageHasTransparency) {
				row[x * 4 + 0] = static_cast<uchar>((r * tr + 127) / 255);
				row[x * 4 + 1] = static_cast<uchar>((g * tg + 127) / 255);
				row[x * 4 + 2] = static_cast<uchar>((b * tb + 127) / 255);
				row[x * 4 + 3] = static_cast<uchar>((a * ta + 127) / 255);
			} else {
				const int lum = (r * 77 + g * 150 + b * 29) >> 8;
				row[x * 4 + 0] = static_cast<uchar>(tr);
				row[x * 4 + 1] = static_cast<uchar>(tg);
				row[x * 4 + 2] = static_cast<uchar>(tb);
				row[x * 4 + 3] = static_cast<uchar>((lum * ta + 127) / 255);
			}
		}
	}
	return rgba;
}

bool imageHasMeaningfulAlpha(const QImage& image)
{
	if (image.isNull() || !image.hasAlphaChannel()) {
		return false;
	}
	const QImage rgba = image.format() == QImage::Format_RGBA8888 ? image : image.convertToFormat(QImage::Format_RGBA8888);
	for (int y = 0; y < rgba.height(); ++y) {
		const uchar* row = rgba.constScanLine(y);
		for (int x = 0; x < rgba.width(); ++x) {
			if (row[x * 4 + 3] < 250) {
				return true;
			}
		}
	}
	return false;
}

QImage buildStyledGlyphBitmap(const QImage& maskAlpha, const FontAtlasGenerateOptions& options, int* extraLeft, int* extraTop)
{
	if (extraLeft) { *extraLeft = 0; }
	if (extraTop) { *extraTop = 0; }
	if (maskAlpha.isNull()) {
		return {};
	}
	const int w = maskAlpha.width();
	const int h = maskAlpha.height();
	const int outline = options.outlineEnabled ? std::clamp(options.outlineWidth, 1, 8) : 0;
	const int shX = options.shadowEnabled ? std::clamp(options.shadowOffsetX, -16, 16) : 0;
	const int shY = options.shadowEnabled ? std::clamp(options.shadowOffsetY, -16, 16) : 0;

	const int padL = outline + std::max(0, -shX);
	const int padR = outline + std::max(0, shX);
	const int padT = outline + std::max(0, -shY);
	const int padB = outline + std::max(0, shY);
	if (extraLeft) { *extraLeft = padL; }
	if (extraTop) { *extraTop = padT; }

	const int outW = w + padL + padR;
	const int outH = h + padT + padB;
	QImage out(outW, outH, QImage::Format_RGBA8888);
	out.fill(options.channelMode == FontAtlasChannelMode::WhiteOnBlack ? QColor(0, 0, 0, 255) : QColor(0, 0, 0, 0));

	const QImage src = maskAlpha.format() == QImage::Format_RGBA8888 ? maskAlpha : maskAlpha.convertToFormat(QImage::Format_RGBA8888);
	auto alphaAt = [&](int x, int y) -> int {
		if (x < 0 || y < 0 || x >= w || y >= h) {
			return 0;
		}
		return src.constScanLine(y)[x * 4 + 3];
	};

	auto blendOver = [](uchar* dst, int sr, int sg, int sb, int sa) {
		if (sa <= 0) {
			return;
		}
		const float af = static_cast<float>(sa) / 255.0f;
		const float da = static_cast<float>(dst[3]) / 255.0f;
		const float outA = af + da * (1.0f - af);
		if (outA <= 1e-6f) {
			dst[0] = dst[1] = dst[2] = dst[3] = 0;
			return;
		}
		const float r = (static_cast<float>(sr) * af + static_cast<float>(dst[0]) * da * (1.0f - af)) / outA;
		const float g = (static_cast<float>(sg) * af + static_cast<float>(dst[1]) * da * (1.0f - af)) / outA;
		const float b = (static_cast<float>(sb) * af + static_cast<float>(dst[2]) * da * (1.0f - af)) / outA;
		dst[0] = static_cast<uchar>(std::clamp(qRound(r), 0, 255));
		dst[1] = static_cast<uchar>(std::clamp(qRound(g), 0, 255));
		dst[2] = static_cast<uchar>(std::clamp(qRound(b), 0, 255));
		dst[3] = static_cast<uchar>(std::clamp(qRound(outA * 255.0f), 0, 255));
	};

	// Build outline alpha buffer if requested.
	QVector<uchar> outlineBuf;
	if (outline > 0) {
		outlineBuf.fill(0, outW * outH);
		const int r2 = outline * outline + outline;
		for (int oy = 0; oy < outH; ++oy) {
			for (int ox = 0; ox < outW; ++ox) {
				const int sx = ox - padL;
				const int sy = oy - padT;
				int maxA = 0;
				for (int dy = -outline; dy <= outline; ++dy) {
					for (int dx = -outline; dx <= outline; ++dx) {
						if (dx * dx + dy * dy <= r2) {
							maxA = std::max(maxA, alphaAt(sx + dx, sy + dy));
						}
					}
				}
				outlineBuf[oy * outW + ox] = static_cast<uchar>(maxA);
			}
		}
	}

	const QColor fill = (options.channelMode == FontAtlasChannelMode::WhiteOnTransparent
		|| options.channelMode == FontAtlasChannelMode::WhiteOnBlack)
		? QColor(255, 255, 255, 255)
		: options.fillColor;

	// 1. Shadow pass (underneath outline and fill).
	if (options.shadowEnabled) {
		for (int oy = 0; oy < outH; ++oy) {
			uchar* dstRow = out.scanLine(oy);
			for (int ox = 0; ox < outW; ++ox) {
				const int refX = ox - shX;
				const int refY = oy - shY;
				int a = 0;
				if (outline > 0 && refX >= 0 && refY >= 0 && refX < outW && refY < outH) {
					a = outlineBuf[refY * outW + refX];
				} else {
					a = alphaAt(refX - padL, refY - padT);
				}
				if (a > 0) {
					const int sa = (a * options.shadowColor.alpha() + 127) / 255;
					blendOver(&dstRow[ox * 4], options.shadowColor.red(), options.shadowColor.green(), options.shadowColor.blue(), sa);
				}
			}
		}
	}

	// 2. Outline pass.
	if (outline > 0) {
		for (int oy = 0; oy < outH; ++oy) {
			uchar* dstRow = out.scanLine(oy);
			for (int ox = 0; ox < outW; ++ox) {
				const int a = outlineBuf[oy * outW + ox];
				if (a > 0) {
					const int oa = (a * options.outlineColor.alpha() + 127) / 255;
					blendOver(&dstRow[ox * 4], options.outlineColor.red(), options.outlineColor.green(), options.outlineColor.blue(), oa);
				}
			}
		}
	}

	// 3. Fill pass.
	for (int y = 0; y < h; ++y) {
		uchar* dstRow = out.scanLine(y + padT);
		for (int x = 0; x < w; ++x) {
			const int a = alphaAt(x, y);
			if (a > 0) {
				const int fa = (a * fill.alpha() + 127) / 255;
				if (!options.outlineEnabled && !options.shadowEnabled && options.channelMode == FontAtlasChannelMode::WhiteOnTransparent) {
					dstRow[(x + padL) * 4 + 0] = 255;
					dstRow[(x + padL) * 4 + 1] = 255;
					dstRow[(x + padL) * 4 + 2] = 255;
					dstRow[(x + padL) * 4 + 3] = static_cast<uchar>(fa);
				} else {
					blendOver(&dstRow[(x + padL) * 4], fill.red(), fill.green(), fill.blue(), fa);
				}
			}
		}
	}

	if (options.channelMode == FontAtlasChannelMode::WhiteOnBlack) {
		for (int y = 0; y < outH; ++y) {
			uchar* row = out.scanLine(y);
			for (int x = 0; x < outW; ++x) {
				row[x * 4 + 3] = 255;
			}
		}
	}
	return out;
}

QRect tightAlphaBounds(const QImage& image, int alphaThreshold, bool useLuminanceIfOpaque)
{
	if (image.isNull()) {
		return {};
	}
	const QImage rgba = image.format() == QImage::Format_RGBA8888 ? image : image.convertToFormat(QImage::Format_RGBA8888);
	const bool checkAlpha = !useLuminanceIfOpaque || imageHasMeaningfulAlpha(rgba);
	int minX = rgba.width();
	int minY = rgba.height();
	int maxX = -1;
	int maxY = -1;
	for (int y = 0; y < rgba.height(); ++y) {
		const uchar* row = rgba.constScanLine(y);
		for (int x = 0; x < rgba.width(); ++x) {
			const int val = checkAlpha
				? static_cast<int>(row[x * 4 + 3])
				: ((row[x * 4 + 0] * 77 + row[x * 4 + 1] * 150 + row[x * 4 + 2] * 29) >> 8);
			if (val >= alphaThreshold) {
				minX = std::min(minX, x);
				minY = std::min(minY, y);
				maxX = std::max(maxX, x);
				maxY = std::max(maxY, y);
			}
		}
	}
	if (maxX < minX || maxY < minY) {
		return {};
	}
	return QRect(minX, minY, maxX - minX + 1, maxY - minY + 1);
}

QVector<quint32> charsetCodePoints(const FontAtlasGenerateOptions& options)
{
	QVector<quint32> codes;
	switch (options.charset) {
	case FontAtlasCharset::AsciiPrintable:
		for (quint32 c = 32; c <= 126; ++c) { codes.push_back(c); }
		break;
	case FontAtlasCharset::Latin1:
		for (quint32 c = 32; c <= 126; ++c) { codes.push_back(c); }
		for (quint32 c = 160; c <= 255; ++c) { codes.push_back(c); }
		break;
	case FontAtlasCharset::UpperAndDigits:
		codes.push_back(' ');
		for (quint32 c = '!'; c <= '/'; ++c) { codes.push_back(c); }
		for (quint32 c = '0'; c <= '9'; ++c) { codes.push_back(c); }
		for (quint32 c = ':'; c <= '?'; ++c) { codes.push_back(c); }
		for (quint32 c = 'A'; c <= 'Z'; ++c) { codes.push_back(c); }
		break;
	case FontAtlasCharset::Custom: {
		codes.push_back(' ');
		for (const QChar ch : options.customCharacters) {
			const quint32 cp = ch.unicode();
			if (cp >= 32 && !codes.contains(cp)) {
				codes.push_back(cp);
			}
		}
		std::sort(codes.begin(), codes.end());
		break;
	}
	}
	if (options.format != FontAtlasFormat::BmFontText) {
		codes.erase(std::remove_if(codes.begin(), codes.end(), [](quint32 cp) { return cp > 255; }), codes.end());
	}
	return codes;
}

struct PackedGlyphBitmap {
	int glyphIndex = -1;
	QImage bitmap;
};

bool packBitmapsIntoPages(FontAtlasDocument* doc, const QVector<PackedGlyphBitmap>& bitmaps,
	int pageWidth, int pageHeight, int padding, bool allowMultiPage, QString* error)
{
	if (!doc) {
		return false;
	}
	const int pw = std::clamp(pageWidth, 32, kMaxAtlasDimension);
	const int ph = std::clamp(pageHeight, 32, kMaxAtlasDimension);
	const int pad = std::clamp(padding, 0, 32);

	const QColor pageBg = (doc->lastGenerateOptions.channelMode == FontAtlasChannelMode::WhiteOnBlack)
		? QColor(0, 0, 0, 255)
		: QColor(0, 0, 0, 0);

	// Fixed 16x16 uniform grid layout.
	if (doc->format == FontAtlasFormat::FixedGrid16x16) {
		doc->ensureAscii256Table();
		const int cellW = std::max(1, pw / 16);
		const int cellH = std::max(1, ph / 16);
		const int sheetW = cellW * 16;
		const int sheetH = cellH * 16;

		QImage pageImg(sheetW, sheetH, QImage::Format_RGBA8888);
		pageImg.fill(pageBg);
		QPainter painter(&pageImg);
		painter.setCompositionMode(QPainter::CompositionMode_Source);

		for (const PackedGlyphBitmap& item : bitmaps) {
			if (item.glyphIndex < 0 || item.glyphIndex >= doc->glyphs.size() || item.bitmap.isNull()) {
				continue;
			}
			FontAtlasGlyph& g = doc->glyphs[item.glyphIndex];
			if (g.code >= 256) {
				continue;
			}
			const int col = static_cast<int>(g.code % 16);
			const int row = static_cast<int>(g.code / 16);
			const int cx = col * cellW;
			const int cy = row * cellH;
			const QImage scaled = (item.bitmap.width() > cellW || item.bitmap.height() > cellH)
				? item.bitmap.scaled(cellW, cellH, Qt::KeepAspectRatio, Qt::SmoothTransformation)
				: item.bitmap;
			const int dx = cx + std::max(0, (cellW - scaled.width()) / 2);
			const int dy = cy + std::max(0, (cellH - scaled.height()) / 2);
			painter.drawImage(dx, dy, scaled);

			g.pageIndex = 0;
			g.setPixelRect(QRect(cx, cy, cellW, cellH), pageImg.size());
			g.pitch = cellW;
			if (g.xSkip <= 0) {
				g.xSkip = cellW;
			}
		}
		painter.end();

		doc->pages.clear();
		FontAtlasPage page;
		page.shaderName = formatPageShaderName(doc->pagePathTemplate, 0, doc->pointSize, doc->familyName, doc->atlasImageFormat);
		page.image = pageImg;
		doc->pages.push_back(page);
		doc->syncPageShaderNames();
		return true;
	}

	// Height-sorted shelf bin-packer across 1..N pages.
	QVector<int> order(bitmaps.size());
	std::iota(order.begin(), order.end(), 0);
	std::sort(order.begin(), order.end(), [&](int a, int b) {
		const QImage& ia = bitmaps[a].bitmap;
		const QImage& ib = bitmaps[b].bitmap;
		if (ia.height() != ib.height()) {
			return ia.height() > ib.height();
		}
		return ia.width() > ib.width();
	});

	QVector<FontAtlasPage> newPages;
	auto startPage = [&]() -> int {
		if (newPages.size() >= kMaxAtlasPages) {
			return -1;
		}
		FontAtlasPage p;
		p.image = QImage(pw, ph, QImage::Format_RGBA8888);
		p.image.fill(pageBg);
		p.shaderName = formatPageShaderName(doc->pagePathTemplate, static_cast<int>(newPages.size()),
			doc->pointSize, doc->familyName, doc->atlasImageFormat);
		newPages.push_back(std::move(p));
		return static_cast<int>(newPages.size()) - 1;
	};

	int currentPage = startPage();
	int cursorX = pad;
	int cursorY = pad;
	int shelfH = 0;

	for (const int idx : order) {
		const PackedGlyphBitmap& item = bitmaps[idx];
		if (item.glyphIndex < 0 || item.glyphIndex >= doc->glyphs.size() || item.bitmap.isNull()) {
			continue;
		}
		const QImage& bmp = item.bitmap;
		if (bmp.width() + pad * 2 > pw || bmp.height() + pad * 2 > ph) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioFontAtlas", "Glyph U+%1 (%2x%3 px) is larger than the %4x%5 px atlas page.")
					.arg(doc->glyphs[item.glyphIndex].code, 4, 16, QLatin1Char('0'))
					.arg(bmp.width()).arg(bmp.height()).arg(pw).arg(ph);
			}
			return false;
		}
		if (cursorX + bmp.width() + pad > pw) {
			cursorX = pad;
			cursorY += shelfH + pad;
			shelfH = 0;
		}
		if (cursorY + bmp.height() + pad > ph) {
			if (!allowMultiPage) {
				if (error) {
					*error = QCoreApplication::translate("SlopStudioFontAtlas", "Glyphs do not fit on a single %1x%2 px atlas page. Enable multi-page packing or increase page size.")
						.arg(pw).arg(ph);
				}
				return false;
			}
			currentPage = startPage();
			if (currentPage < 0) {
				if (error) {
					*error = QCoreApplication::translate("SlopStudioFontAtlas", "Exceeded maximum atlas page limit (%1 pages).").arg(kMaxAtlasPages);
				}
				return false;
			}
			cursorX = pad;
			cursorY = pad;
			shelfH = 0;
		}

		QPainter p(&newPages[currentPage].image);
		p.setCompositionMode(QPainter::CompositionMode_Source);
		p.drawImage(cursorX, cursorY, bmp);
		p.end();

		FontAtlasGlyph& g = doc->glyphs[item.glyphIndex];
		g.pageIndex = currentPage;
		g.setPixelRect(QRect(cursorX, cursorY, bmp.width(), bmp.height()), QSize(pw, ph));
		g.pitch = bmp.width();

		cursorX += bmp.width() + pad;
		shelfH = std::max(shelfH, bmp.height());
	}

	doc->pages = std::move(newPages);
	doc->syncPageShaderNames();
	return true;
}

TextureExportFormat atlasTextureExportFormat(const QString& ext)
{
	const QString e = ext.trimmed().toLower();
	if (e == QStringLiteral("png")) { return TextureExportFormat::Png; }
	if (e == QStringLiteral("dds")) { return TextureExportFormat::Dds; }
	if (e == QStringLiteral("dds-dxt5") || e == QStringLiteral("dxt5")) { return TextureExportFormat::DdsDxt5; }
	if (e == QStringLiteral("dds-dxt1") || e == QStringLiteral("dxt1")) { return TextureExportFormat::DdsDxt1; }
	if (e == QStringLiteral("pcx")) { return TextureExportFormat::Pcx; }
	if (e == QStringLiteral("lmp")) { return TextureExportFormat::QuakeLmp; }
	if (e == QStringLiteral("qoi")) { return TextureExportFormat::Qoi; }
	return TextureExportFormat::Targa;
}

QString atlasSuffixForFormat(const QString& ext)
{
	const QString e = ext.trimmed().toLower();
	if (e == QStringLiteral("dds-dxt5") || e == QStringLiteral("dxt5")
		|| e == QStringLiteral("dds-dxt1") || e == QStringLiteral("dxt1")) {
		return QStringLiteral("dds");
	}
	if (e == QStringLiteral("png") || e == QStringLiteral("tga") || e == QStringLiteral("dds")
		|| e == QStringLiteral("pcx") || e == QStringLiteral("lmp") || e == QStringLiteral("qoi")) {
		return e;
	}
	return QStringLiteral("tga");
}

QByteArray encodeAtlasPageBytes(const QImage& image, const QString& atlasFormat, const IdTechPaletteResolution& palette,
	QStringList* warnings, QString* error)
{
	if (image.isNull()) {
		if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Atlas page image is empty."); }
		return {};
	}
	const QString fmt = atlasFormat.trimmed().toLower();
	if (fmt == QStringLiteral("png")) {
		QByteArray out;
		QBuffer buf(&out);
		buf.open(QIODevice::WriteOnly);
		if (!image.save(&buf, "PNG")) {
			if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Unable to encode PNG atlas page."); }
			return {};
		}
		return out;
	}

	TextureExportOptions opts;
	opts.format = atlasTextureExportFormat(fmt);
	opts.allowGeneratedPalette = true;
	opts.alpha = TextureExportAlpha::Strict;
	opts.dither = false;

	IdTechPaletteResolution pal = palette;
	if (!pal.palette.isValid()) {
		pal.requestedPaletteId = (opts.format == TextureExportFormat::Pcx) ? QStringLiteral("quake2") : QStringLiteral("quake");
		pal.palette = generatedIdTechPalette(pal.requestedPaletteId);
	}

	const TextureExportResult res = encodeTextureExport(image, opts, pal);
	if (!res.succeeded) {
		if (error) { *error = res.error.isEmpty() ? QCoreApplication::translate("SlopStudioFontAtlas", "Unable to encode atlas page.") : res.error; }
		return {};
	}
	if (warnings) {
		*warnings << res.warnings;
	}
	return res.bytes;
}

QHash<QString, QString> parseBmFontKeyValues(const QString& line)
{
	QHash<QString, QString> map;
	int i = 0;
	const int n = static_cast<int>(line.size());
	// Skip leading tag token (e.g. "info", "common", "page", "char", "kerning").
	while (i < n && !line.at(i).isSpace()) { ++i; }
	while (i < n) {
		while (i < n && line.at(i).isSpace()) { ++i; }
		if (i >= n) { break; }
		const int keyStart = i;
		while (i < n && line.at(i) != QLatin1Char('=') && !line.at(i).isSpace()) { ++i; }
		const QString key = line.mid(keyStart, i - keyStart).toLower();
		if (i >= n || line.at(i) != QLatin1Char('=')) {
			continue;
		}
		++i; // skip '='
		QString val;
		if (i < n && line.at(i) == QLatin1Char('"')) {
			++i;
			const int valStart = i;
			while (i < n && line.at(i) != QLatin1Char('"')) { ++i; }
			val = line.mid(valStart, i - valStart);
			if (i < n && line.at(i) == QLatin1Char('"')) { ++i; }
		} else {
			const int valStart = i;
			while (i < n && !line.at(i).isSpace()) { ++i; }
			val = line.mid(valStart, i - valStart);
		}
		if (!key.isEmpty()) {
			map.insert(key, val);
		}
	}
	return map;
}

} // namespace

// ---------------------------------------------------------------------------
// FontAtlasGlyph & FontAtlasDocument helpers
// ---------------------------------------------------------------------------

QRect FontAtlasGlyph::pixelRect(const QSize& pageSize) const
{
	if (!pageSize.isValid() || pageSize.isEmpty()) {
		return {};
	}
	const float u0 = std::clamp(std::min(s, s2), 0.0f, 1.0f);
	const float u1 = std::clamp(std::max(s, s2), 0.0f, 1.0f);
	const float v0 = std::clamp(std::min(t, t2), 0.0f, 1.0f);
	const float v1 = std::clamp(std::max(t, t2), 0.0f, 1.0f);

	int x0 = std::clamp(qRound(u0 * static_cast<float>(pageSize.width())), 0, pageSize.width());
	int y0 = std::clamp(qRound(v0 * static_cast<float>(pageSize.height())), 0, pageSize.height());
	int x1 = std::clamp(qRound(u1 * static_cast<float>(pageSize.width())), x0, pageSize.width());
	int y1 = std::clamp(qRound(v1 * static_cast<float>(pageSize.height())), y0, pageSize.height());

	if (x1 <= x0 && width > 0) {
		x1 = std::min(pageSize.width(), x0 + width);
	}
	if (y1 <= y0 && height > 0) {
		y1 = std::min(pageSize.height(), y0 + height);
	}
	if (x1 <= x0 || y1 <= y0) {
		return {};
	}
	return QRect(x0, y0, x1 - x0, y1 - y0);
}

void FontAtlasGlyph::setPixelRect(const QRect& rect, const QSize& pageSize)
{
	if (!rect.isValid() || rect.isEmpty() || !pageSize.isValid() || pageSize.isEmpty()) {
		width = 0;
		height = 0;
		pitch = 0;
		s = t = s2 = t2 = 0.0f;
		return;
	}
	const QRect clamped = rect.intersected(QRect(QPoint(0, 0), pageSize));
	if (clamped.isEmpty()) {
		width = 0;
		height = 0;
		pitch = 0;
		s = t = s2 = t2 = 0.0f;
		return;
	}
	width = clamped.width();
	height = clamped.height();
	pitch = clamped.width();
	s = static_cast<float>(clamped.left()) / static_cast<float>(pageSize.width());
	t = static_cast<float>(clamped.top()) / static_cast<float>(pageSize.height());
	s2 = static_cast<float>(clamped.left() + clamped.width()) / static_cast<float>(pageSize.width());
	t2 = static_cast<float>(clamped.top() + clamped.height()) / static_cast<float>(pageSize.height());
}

int FontAtlasDocument::activeGlyphCount() const
{
	int count = 0;
	for (const FontAtlasGlyph& g : glyphs) {
		if (g.isActive()) {
			++count;
		}
	}
	return count;
}

int FontAtlasDocument::visibleGlyphCount() const
{
	int count = 0;
	for (const FontAtlasGlyph& g : glyphs) {
		if (g.hasPixels()) {
			++count;
		}
	}
	return count;
}

int FontAtlasDocument::glyphIndexForCode(quint32 code) const
{
	if (code < static_cast<quint32>(glyphs.size()) && glyphs.at(static_cast<int>(code)).code == code) {
		return static_cast<int>(code);
	}
	for (int i = 0; i < glyphs.size(); ++i) {
		if (glyphs.at(i).code == code) {
			return i;
		}
	}
	return -1;
}

int FontAtlasDocument::maxGlyphWidth() const
{
	int out = 0;
	for (const FontAtlasGlyph& g : glyphs) {
		out = std::max(out, g.width);
	}
	return out;
}

int FontAtlasDocument::maxGlyphHeight() const
{
	int out = 0;
	for (const FontAtlasGlyph& g : glyphs) {
		out = std::max(out, g.height);
	}
	return out;
}

int FontAtlasDocument::maxAdvance() const
{
	int out = 0;
	for (const FontAtlasGlyph& g : glyphs) {
		out = std::max(out, g.xSkip > 0 ? g.xSkip : g.width);
	}
	return out;
}

int FontAtlasDocument::kerningAmount(quint32 first, quint32 second) const
{
	for (const FontAtlasKerning& k : kernings) {
		if (k.first == first && k.second == second) {
			return k.amount;
		}
	}
	return 0;
}

void FontAtlasDocument::ensureAscii256Table()
{
	QVector<FontAtlasGlyph> table(256);
	for (int i = 0; i < 256; ++i) {
		table[i].code = static_cast<quint32>(i);
	}
	for (const FontAtlasGlyph& g : glyphs) {
		if (g.code < 256) {
			table[static_cast<int>(g.code)] = g;
		}
	}
	glyphs = std::move(table);
}

void FontAtlasDocument::syncPageShaderNames()
{
	for (FontAtlasGlyph& g : glyphs) {
		if (g.pageIndex >= 0 && g.pageIndex < pages.size()) {
			g.shaderName = pages.at(g.pageIndex).shaderName;
		} else if (!pages.isEmpty() && g.hasPixels()) {
			g.pageIndex = 0;
			g.shaderName = pages.first().shaderName;
		}
	}
}

// ---------------------------------------------------------------------------
// Format metadata helpers
// ---------------------------------------------------------------------------

QString fontAtlasFormatId(FontAtlasFormat format)
{
	switch (format) {
	case FontAtlasFormat::Quake3Dat: return QStringLiteral("q3-dat");
	case FontAtlasFormat::Doom3Dat: return QStringLiteral("doom3-dat");
	case FontAtlasFormat::OpenJkFontDat: return QStringLiteral("fontdat");
	case FontAtlasFormat::FixedGrid16x16: return QStringLiteral("grid16");
	case FontAtlasFormat::BmFontText: return QStringLiteral("bmfont");
	}
	return QStringLiteral("q3-dat");
}

QString fontAtlasFormatDisplayName(FontAtlasFormat format)
{
	switch (format) {
	case FontAtlasFormat::Quake3Dat: return QCoreApplication::translate("SlopStudioFontAtlas", "Quake III Arena (.dat)");
	case FontAtlasFormat::Doom3Dat: return QCoreApplication::translate("SlopStudioFontAtlas", "Doom 3 / idTech 4 (.dat)");
	case FontAtlasFormat::OpenJkFontDat: return QCoreApplication::translate("SlopStudioFontAtlas", "OpenJK / Jedi Academy (.fontdat)");
	case FontAtlasFormat::FixedGrid16x16: return QCoreApplication::translate("SlopStudioFontAtlas", "Fixed 16×16 Grid (conchars / bigchars)");
	case FontAtlasFormat::BmFontText: return QCoreApplication::translate("SlopStudioFontAtlas", "AngelCode BMFont (.fnt)");
	}
	return QCoreApplication::translate("SlopStudioFontAtlas", "Quake III Arena (.dat)");
}

bool fontAtlasFormatFromId(const QString& id, FontAtlasFormat* out)
{
	if (!out) {
		return false;
	}
	const QString k = id.trimmed().toLower();
	if (k == QStringLiteral("q3") || k == QStringLiteral("q3a") || k == QStringLiteral("q3-dat") || k == QStringLiteral("quake3") || k == QStringLiteral("quake3-dat")) {
		*out = FontAtlasFormat::Quake3Dat;
		return true;
	}
	if (k == QStringLiteral("d3") || k == QStringLiteral("doom3") || k == QStringLiteral("doom3-dat") || k == QStringLiteral("idtech4")) {
		*out = FontAtlasFormat::Doom3Dat;
		return true;
	}
	if (k == QStringLiteral("fontdat") || k == QStringLiteral("openjk") || k == QStringLiteral("jk2") || k == QStringLiteral("ja")) {
		*out = FontAtlasFormat::OpenJkFontDat;
		return true;
	}
	if (k == QStringLiteral("grid16") || k == QStringLiteral("conchars") || k == QStringLiteral("bigchars") || k == QStringLiteral("grid")) {
		*out = FontAtlasFormat::FixedGrid16x16;
		return true;
	}
	if (k == QStringLiteral("bmfont") || k == QStringLiteral("fnt")) {
		*out = FontAtlasFormat::BmFontText;
		return true;
	}
	return false;
}

QString doom3FolderSlug(const QString& familyName)
{
	QString s = sanitizedFamilySlug(familyName);
	if (s.size() > 6) {
		s = s.left(6);
	}
	while (s.endsWith(QLatin1Char('_'))) {
		s.chop(1);
	}
	return s.isEmpty() ? QStringLiteral("font") : s;
}

QString defaultPageTemplateForFormat(FontAtlasFormat format, const QString& familyName, const QString& atlasExt)
{
	const QString slug = sanitizedFamilySlug(familyName);
	// Doom 3 font folders (e.g. fonts/an/, fonts/bank/, fonts/marina/) stay <= 6 chars
	// so "fonts/<dir>/fontImage_0_48.tga" fits inside the 31-byte glyphInfo_t.shaderName buffer.
	const QString d3Slug = doom3FolderSlug(familyName);
	const QString ext = atlasSuffixForFormat(atlasExt);
	switch (format) {
	case FontAtlasFormat::Quake3Dat:
		return QStringLiteral("fonts/fontImage_%p_%s.") + ext;
	case FontAtlasFormat::Doom3Dat:
		return QStringLiteral("fonts/%1/fontImage_%p_%s.%2").arg(d3Slug, ext);
	case FontAtlasFormat::OpenJkFontDat:
		return QStringLiteral("fonts/%n.") + ext;
	case FontAtlasFormat::FixedGrid16x16:
		return (ext == QStringLiteral("lmp"))
			? QStringLiteral("gfx/conchars.lmp")
			: (ext == QStringLiteral("pcx") ? QStringLiteral("pics/conchars.pcx") : QStringLiteral("gfx/2d/bigchars.") + ext);
	case FontAtlasFormat::BmFontText:
		return QStringLiteral("%n_%p.") + ext;
	}
	return QStringLiteral("fonts/%1_%p.%2").arg(slug, ext);
}

QString defaultMetricsPathForFormat(FontAtlasFormat format, const QString& familyName, int pointSize)
{
	const QString slug = sanitizedFamilySlug(familyName);
	const QString d3Slug = doom3FolderSlug(familyName);
	const int pt = std::clamp(pointSize, 6, 128);
	switch (format) {
	case FontAtlasFormat::Quake3Dat:
		return QStringLiteral("fonts/fontImage_%1.dat").arg(pt);
	case FontAtlasFormat::Doom3Dat:
		return QStringLiteral("fonts/%1/fontImage_%2.dat").arg(d3Slug).arg(pt);
	case FontAtlasFormat::OpenJkFontDat:
		return QStringLiteral("fonts/%1.fontdat").arg(slug);
	case FontAtlasFormat::FixedGrid16x16:
		return QStringLiteral("gfx/2d/bigchars.tga");
	case FontAtlasFormat::BmFontText:
		return QStringLiteral("fonts/%1_%2.fnt").arg(slug).arg(pt);
	}
	return QStringLiteral("fonts/fontImage_%1.dat").arg(pt);
}

QString formatPageShaderName(const QString& tmpl, int pageIndex, int pointSize, const QString& familyName, const QString& atlasExt)
{
	const QString slug = sanitizedFamilySlug(familyName);
	const QString ext = atlasSuffixForFormat(atlasExt);
	QString out = tmpl.trimmed();
	if (out.isEmpty()) {
		out = QStringLiteral("fonts/fontImage_%p_%s.") + ext;
	}
	out.replace(QStringLiteral("%p"), QString::number(pageIndex));
	out.replace(QStringLiteral("%s"), QString::number(std::clamp(pointSize, 6, 128)));
	out.replace(QStringLiteral("%n"), slug);
	out.replace(QStringLiteral("%e"), ext);
	if (pageIndex > 0 && !tmpl.contains(QStringLiteral("%p"))) {
		const QFileInfo fi(out);
		const QString dir = fi.path();
		const QString prefix = (dir.isEmpty() || dir == QStringLiteral(".")) ? QString() : (dir + QLatin1Char('/'));
		const QString suffix = fi.suffix().isEmpty() ? ext : fi.suffix();
		out = QStringLiteral("%1%2_%3.%4").arg(prefix, fi.completeBaseName()).arg(pageIndex).arg(suffix);
	}
	return normalizeSlashPath(out);
}

// ---------------------------------------------------------------------------
// Detection & path sniffing
// ---------------------------------------------------------------------------

bool isSlopFontPath(const QString& path)
{
	return QFileInfo(path).suffix().compare(QStringLiteral("slopfont"), Qt::CaseInsensitive) == 0;
}

bool isBmFontPath(const QString& path)
{
	return QFileInfo(path).suffix().compare(QStringLiteral("fnt"), Qt::CaseInsensitive) == 0;
}

bool pathHintsFontAtlasDat(const QString& path)
{
	const QString norm = normalizeSlashPath(path).toLower();
	if (!norm.endsWith(QStringLiteral(".dat"))) {
		return false;
	}
	const QString leaf = QFileInfo(norm).fileName();
	if (leaf == QStringLiteral("progs.dat") || leaf == QStringLiteral("qwprogs.dat")
		|| leaf == QStringLiteral("csprogs.dat") || leaf == QStringLiteral("menu.dat")) {
		return false;
	}
	return norm.startsWith(QStringLiteral("fonts/"))
		|| norm.contains(QStringLiteral("/fonts/"))
		|| leaf.contains(QStringLiteral("fontimage"))
		|| leaf.contains(QStringLiteral("font"));
}

bool looksLikeQ3FontDat(const QByteArray& bytes)
{
	if (bytes.size() != kQ3FontDatBytes) {
		return false;
	}
	float glyphScale = 0.0f;
	if (!readF32Le(bytes, kQ3GlyphCount * kQ3GlyphBytes, &glyphScale)) {
		return false;
	}
	if (!std::isfinite(glyphScale) || glyphScale <= 0.0f || glyphScale > 128.0f) {
		return false;
	}
	bool nameOk = true;
	(void)readFixedCString(bytes, kQ3GlyphCount * kQ3GlyphBytes + 4, kQ3FontNameBytes, &nameOk);
	if (!nameOk) {
		return false;
	}
	int active = 0;
	for (int i = 0; i < kQ3GlyphCount; ++i) {
		const int off = i * kQ3GlyphBytes;
		qint32 height = 0, top = 0, bottom = 0, pitch = 0, xSkip = 0, imgW = 0, imgH = 0;
		float s = 0.0f, t = 0.0f, s2 = 0.0f, t2 = 0.0f;
		if (!readI32Le(bytes, off + 0, &height) || !readI32Le(bytes, off + 4, &top)
			|| !readI32Le(bytes, off + 8, &bottom) || !readI32Le(bytes, off + 12, &pitch)
			|| !readI32Le(bytes, off + 16, &xSkip) || !readI32Le(bytes, off + 20, &imgW)
			|| !readI32Le(bytes, off + 24, &imgH) || !readF32Le(bytes, off + 28, &s)
			|| !readF32Le(bytes, off + 32, &t) || !readF32Le(bytes, off + 36, &s2)
			|| !readF32Le(bytes, off + 40, &t2)) {
			return false;
		}
		if (!metricReasonable(height, 0) || !metricReasonable(top) || !metricReasonable(bottom)
			|| !metricReasonable(pitch) || !metricReasonable(xSkip)
			|| !metricReasonable(imgW, 0) || !metricReasonable(imgH, 0)) {
			return false;
		}
		if (!uvReasonable(s) || !uvReasonable(t) || !uvReasonable(s2) || !uvReasonable(t2)) {
			return false;
		}
		bool shaderOk = true;
		(void)readFixedCString(bytes, off + 48, kQ3ShaderNameBytes, &shaderOk);
		if (!shaderOk) {
			return false;
		}
		if (imgW > 0 || imgH > 0 || xSkip > 0) {
			++active;
		}
	}
	return active > 0;
}

bool looksLikeBmFontText(const QByteArray& bytes)
{
	if (bytes.size() < 20 || bytes.size() > 8 * 1024 * 1024) {
		return false;
	}
	const QByteArray head = bytes.left(512);
	return (head.contains("info ") && head.contains("common "))
		|| (head.contains("common lineHeight=") && bytes.contains("char id="));
}

bool looksLikeSlopFontProject(const QByteArray& bytes)
{
	if (bytes.size() < 16 || bytes.size() > 64 * 1024 * 1024) {
		return false;
	}
	const QByteArray trimmed = bytes.left(256).trimmed();
	return trimmed.startsWith('{') && trimmed.contains("slopstudio-font-atlas");
}

bool looksLikeFontAtlasPayload(const QString& virtualPath, const QByteArray& bytes)
{
	return isFontDatPath(virtualPath)
		|| isSlopFontPath(virtualPath)
		|| looksLikeSlopFontProject(bytes)
		|| looksLikeQ3FontDat(bytes)
		|| (isBmFontPath(virtualPath) && looksLikeBmFontText(bytes))
		|| looksLikeBmFontText(bytes);
}

QStringList fontAtlasPageCandidates(const QString& fontPath, const QString& shaderName, int pageIndex, int pointSize)
{
	const QString normFont = normalizeSlashPath(fontPath);
	const int fontSlash = normFont.lastIndexOf(QLatin1Char('/'));
	const QString fontDir = fontSlash >= 0 ? normFont.left(fontSlash + 1) : QString();
	const QString fontBase = QFileInfo(normFont).completeBaseName();

	static const QStringList kExts = {
		QStringLiteral("tga"), QStringLiteral("png"), QStringLiteral("dds"),
		QStringLiteral("qoi"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
		QStringLiteral("pcx"), QStringLiteral("lmp"), QStringLiteral("bimage"),
	};

	QStringList out;
	auto addWithExts = [&](const QString& candidate) {
		const QString clean = normalizeSlashPath(candidate);
		if (clean.isEmpty()) {
			return;
		}
		out << clean;
		const QFileInfo fi(clean);
		const int slash = clean.lastIndexOf(QLatin1Char('/'));
		const QString dir = slash >= 0 ? clean.left(slash + 1) : QString();
		const QString stem = fi.completeBaseName();
		if (!stem.isEmpty()) {
			for (const QString& ext : kExts) {
				out << (dir + stem + QLatin1Char('.') + ext);
			}
		}
	};

	if (!shaderName.trimmed().isEmpty()) {
		const QString normShader = normalizeSlashPath(shaderName.trimmed());
		addWithExts(normShader);
		if (!fontDir.isEmpty() && !normShader.startsWith(fontDir, Qt::CaseInsensitive)) {
			addWithExts(fontDir + QFileInfo(normShader).fileName());
			addWithExts(fontDir + normShader);
		}
	}

	if (pointSize > 0) {
		addWithExts(fontDir + QStringLiteral("fontImage_%1_%2.tga").arg(pageIndex).arg(pointSize));
	}
	if (!fontBase.isEmpty()) {
		addWithExts(fontDir + fontBase + QStringLiteral(".tga"));
		addWithExts(fontDir + QStringLiteral("%1_%2.tga").arg(fontBase).arg(pageIndex));
	}
	out.removeDuplicates();
	return out;
}

// ---------------------------------------------------------------------------
// Quake III Arena / Doom 3 `fontInfo_t` (.dat, 20,548 bytes)
// ---------------------------------------------------------------------------

// Derived from ioquake3 `code/qcommon/q_shared.h` / `code/renderer/tr_font.c`
// and Doom 3 `neo/renderer/RenderSystem.h` / `neo/renderer/tr_font.cpp`.
FontAtlasLoadResult parseQ3FontDatBytes(const QByteArray& bytes, const QString& virtualPath)
{
	FontAtlasLoadResult result;
	if (bytes.size() != kQ3FontDatBytes) {
		result.error = QCoreApplication::translate("SlopStudioFontAtlas", "Q3A/Doom 3 font .dat must be exactly %1 bytes (got %2).")
			.arg(kQ3FontDatBytes).arg(bytes.size());
		return result;
	}

	float glyphScale = 1.0f;
	if (!readF32Le(bytes, kQ3GlyphCount * kQ3GlyphBytes, &glyphScale) || !std::isfinite(glyphScale) || glyphScale <= 0.0f) {
		result.error = QCoreApplication::translate("SlopStudioFontAtlas", "Invalid glyphScale in Q3A/Doom 3 font .dat.");
		return result;
	}

	FontAtlasDocument doc;
	doc.glyphScale = glyphScale;
	doc.name = readFixedCString(bytes, kQ3GlyphCount * kQ3GlyphBytes + 4, kQ3FontNameBytes);
	doc.pointSize = inferPointSizeFromPathOrScale(virtualPath.isEmpty() ? doc.name : virtualPath, glyphScale);
	doc.glyphs.resize(kQ3GlyphCount);

	QHash<QString, int> pageByShader;
	bool sawDdsOrDoom3Subdir = false;
	const QString normPath = normalizeSlashPath(virtualPath).toLower();
	const int fontsPos = normPath.lastIndexOf(QStringLiteral("fonts/"));
	if (fontsPos >= 0 && normPath.mid(fontsPos + 6).contains(QLatin1Char('/'))) {
		sawDdsOrDoom3Subdir = true;
	}

	int maxTop = 0;
	int minBottom = 0;
	int maxH = 0;

	for (int i = 0; i < kQ3GlyphCount; ++i) {
		const int off = i * kQ3GlyphBytes;
		qint32 height = 0, top = 0, bottom = 0, pitch = 0, xSkip = 0, imgW = 0, imgH = 0;
		float s = 0.0f, t = 0.0f, s2 = 0.0f, t2 = 0.0f;
		readI32Le(bytes, off + 0, &height);
		readI32Le(bytes, off + 4, &top);
		readI32Le(bytes, off + 8, &bottom);
		readI32Le(bytes, off + 12, &pitch);
		readI32Le(bytes, off + 16, &xSkip);
		readI32Le(bytes, off + 20, &imgW);
		readI32Le(bytes, off + 24, &imgH);
		readF32Le(bytes, off + 28, &s);
		readF32Le(bytes, off + 32, &t);
		readF32Le(bytes, off + 36, &s2);
		readF32Le(bytes, off + 40, &t2);
		const QString shaderName = readFixedCString(bytes, off + 48, kQ3ShaderNameBytes);

		if (!metricReasonable(height, 0) || !metricReasonable(imgW, 0) || !metricReasonable(imgH, 0)
			|| !uvReasonable(s) || !uvReasonable(t) || !uvReasonable(s2) || !uvReasonable(t2)) {
			result.error = QCoreApplication::translate("SlopStudioFontAtlas", "Out-of-range glyph metrics or UVs at code point %1.").arg(i);
			return result;
		}

		FontAtlasGlyph& g = doc.glyphs[i];
		g.code = static_cast<quint32>(i);
		g.height = imgH > 0 ? imgH : height;
		g.width = imgW;
		g.pitch = pitch;
		g.xSkip = xSkip;
		g.top = top;
		g.bottom = bottom;
		g.baseline = top;
		g.s = s;
		g.t = t;
		g.s2 = s2;
		g.t2 = t2;
		g.shaderName = shaderName;

		if (!shaderName.isEmpty()) {
			const QString key = shaderName.toLower();
			if (key.endsWith(QStringLiteral(".dds"))) {
				sawDdsOrDoom3Subdir = true;
			}
			auto it = pageByShader.constFind(key);
			if (it == pageByShader.cend()) {
				const int newIdx = static_cast<int>(doc.pages.size());
				pageByShader.insert(key, newIdx);
				FontAtlasPage page;
				page.shaderName = shaderName;
				doc.pages.push_back(page);
				g.pageIndex = newIdx;
			} else {
				g.pageIndex = it.value();
			}
		} else {
			g.pageIndex = 0;
		}

		if (g.hasPixels()) {
			maxTop = std::max(maxTop, g.top);
			minBottom = std::min(minBottom, g.top - g.height);
			maxH = std::max(maxH, g.height);
		}
	}

	if (doc.pages.isEmpty()) {
		FontAtlasPage page;
		page.shaderName = QStringLiteral("fonts/fontImage_0_%1.tga").arg(doc.pointSize);
		doc.pages.push_back(page);
	}

	doc.format = sawDdsOrDoom3Subdir ? FontAtlasFormat::Doom3Dat : FontAtlasFormat::Quake3Dat;
	doc.ascender = maxTop > 0 ? maxTop : doc.pointSize;
	doc.descender = minBottom < 0 ? minBottom : -std::max(2, doc.pointSize / 5);
	doc.lineHeight = std::max(maxH + 2, doc.ascender - doc.descender + 2);
	const QString firstShader = doc.pages.first().shaderName;
	const QString firstExt = QFileInfo(firstShader).suffix().toLower();
	doc.atlasImageFormat = firstExt.isEmpty() ? QStringLiteral("tga") : atlasSuffixForFormat(firstExt);
	doc.familyName = QFileInfo(doc.name.isEmpty() ? virtualPath : doc.name).completeBaseName();
	if (doc.familyName.isEmpty()) {
		doc.familyName = QStringLiteral("font");
	}
	doc.pagePathTemplate = defaultPageTemplateForFormat(doc.format, doc.familyName, doc.atlasImageFormat);

	result.loaded = true;
	result.sourceFormatId = fontAtlasFormatId(doc.format);
	result.document = std::move(doc);
	return result;
}

QByteArray encodeQ3FontDatBytes(const FontAtlasDocument& document, QString* error)
{
	FontAtlasDocument copy = document;
	copy.ensureAscii256Table();
	copy.syncPageShaderNames();

	QByteArray out;
	out.reserve(kQ3FontDatBytes);

	for (int i = 0; i < kQ3GlyphCount; ++i) {
		const FontAtlasGlyph& g = copy.glyphs.at(i);
		const qint32 imgW = std::clamp(g.width, 0, kMaxAtlasDimension);
		const qint32 imgH = std::clamp(g.height, 0, kMaxAtlasDimension);
		const qint32 pitch = g.pitch > 0 ? g.pitch : imgW;
		writeI32Le(&out, imgH);
		writeI32Le(&out, static_cast<qint32>(g.top));
		writeI32Le(&out, static_cast<qint32>(g.bottom));
		writeI32Le(&out, pitch);
		writeI32Le(&out, static_cast<qint32>(g.xSkip));
		writeI32Le(&out, imgW);
		writeI32Le(&out, imgH);
		writeF32Le(&out, g.s);
		writeF32Le(&out, g.t);
		writeF32Le(&out, g.s2);
		writeF32Le(&out, g.t2);
		writeI32Le(&out, 0); // qhandle_t glyph (runtime handle, 0 on disk)
		writeFixedString(&out, g.shaderName, kQ3ShaderNameBytes);
	}

	const float scale = (std::isfinite(copy.glyphScale) && copy.glyphScale > 0.0f)
		? copy.glyphScale
		: (copy.pointSize > 0 ? (48.0f / static_cast<float>(copy.pointSize)) : 1.0f);
	writeF32Le(&out, scale);
	writeFixedString(&out, copy.name, kQ3FontNameBytes);

	if (out.size() != kQ3FontDatBytes) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFontAtlas", "Internal error: encoded Q3A/Doom 3 .dat size mismatch (%1 bytes).").arg(out.size());
		}
		return {};
	}
	return out;
}

// ---------------------------------------------------------------------------
// OpenJK .fontdat bridge
// ---------------------------------------------------------------------------

FontAtlasLoadResult parseOpenJkFontDatAsAtlas(const QByteArray& bytes, const QString& virtualPath)
{
	FontAtlasLoadResult result;
	const FontDatParseResult parsed = parseFontDatBytes(bytes);
	if (!parsed.parsed) {
		result.error = parsed.error;
		return result;
	}

	FontAtlasDocument doc;
	doc.format = FontAtlasFormat::OpenJkFontDat;
	doc.name = virtualPath.isEmpty() ? QStringLiteral("fonts/font.fontdat") : normalizeSlashPath(virtualPath);
	doc.familyName = QFileInfo(doc.name).completeBaseName();
	if (doc.familyName.isEmpty()) { doc.familyName = QStringLiteral("font"); }
	doc.pointSize = parsed.document.pointSize > 0 ? parsed.document.pointSize : 16;
	doc.glyphScale = doc.pointSize > 0 ? (48.0f / static_cast<float>(doc.pointSize)) : 1.0f;
	doc.lineHeight = parsed.document.height > 0 ? parsed.document.height : (doc.pointSize + 4);
	doc.ascender = parsed.document.ascender;
	doc.descender = parsed.document.descender;
	doc.koreanHack = parsed.document.koreanHack;
	doc.atlasImageFormat = QStringLiteral("png");
	doc.pagePathTemplate = defaultPageTemplateForFormat(FontAtlasFormat::OpenJkFontDat, doc.familyName, doc.atlasImageFormat);

	FontAtlasPage page;
	const QStringList cands = fontDatAtlasCandidates(doc.name);
	page.shaderName = cands.isEmpty() ? QStringLiteral("fonts/%1.png").arg(doc.familyName) : cands.first();
	doc.pages.push_back(page);

	doc.glyphs.resize(256);
	for (int i = 0; i < 256 && i < parsed.document.glyphs.size(); ++i) {
		const FontDatGlyph& src = parsed.document.glyphs.at(i);
		FontAtlasGlyph& dst = doc.glyphs[i];
		dst.code = static_cast<quint32>(src.code);
		dst.pageIndex = 0;
		dst.shaderName = page.shaderName;
		dst.width = src.width;
		dst.height = src.height;
		dst.pitch = src.width;
		dst.xSkip = src.horizAdvance;
		dst.horizOffset = src.horizOffset;
		dst.baseline = src.baseline;
		dst.top = src.baseline > 0 ? src.baseline : src.height;
		dst.bottom = dst.top - src.height;
		dst.s = src.s;
		dst.t = src.t;
		dst.s2 = src.s2;
		dst.t2 = src.t2;
	}

	result.loaded = true;
	result.sourceFormatId = QStringLiteral("fontdat");
	result.document = std::move(doc);
	return result;
}

QByteArray encodeAtlasAsOpenJkFontDat(const FontAtlasDocument& document, QString* error)
{
	FontAtlasDocument copy = document;
	copy.ensureAscii256Table();

	FontDatDocument outDoc;
	outDoc.pointSize = copy.pointSize;
	outDoc.height = copy.lineHeight;
	outDoc.ascender = copy.ascender;
	outDoc.descender = copy.descender;
	outDoc.koreanHack = copy.koreanHack;
	outDoc.glyphs.resize(256);
	for (int i = 0; i < 256; ++i) {
		const FontAtlasGlyph& src = copy.glyphs.at(i);
		FontDatGlyph& dst = outDoc.glyphs[i];
		dst.code = i;
		dst.width = src.width;
		dst.height = src.height;
		dst.horizAdvance = src.xSkip;
		dst.horizOffset = src.horizOffset;
		dst.baseline = src.baseline != 0 ? src.baseline : src.top;
		dst.s = src.s;
		dst.t = src.t;
		dst.s2 = src.s2;
		dst.t2 = src.t2;
	}
	return encodeFontDatBytes(outDoc, error);
}

// ---------------------------------------------------------------------------
// AngelCode BMFont text (.fnt)
// ---------------------------------------------------------------------------

FontAtlasLoadResult parseBmFontTextBytes(const QByteArray& bytes, const QString& virtualPath)
{
	FontAtlasLoadResult result;
	const QString text = QString::fromUtf8(bytes);
	const QStringList lines = text.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);

	FontAtlasDocument doc;
	doc.format = FontAtlasFormat::BmFontText;
	doc.name = virtualPath.isEmpty() ? QStringLiteral("font.fnt") : normalizeSlashPath(virtualPath);
	doc.familyName = QFileInfo(doc.name).completeBaseName();

	int scaleW = 256;
	int scaleH = 256;
	QHash<int, QString> pageFiles;
	QVector<FontAtlasGlyph> parsedGlyphs;

	for (const QString& rawLine : lines) {
		const QString line = rawLine.trimmed();
		if (line.isEmpty()) { continue; }
		const QHash<QString, QString> kv = parseBmFontKeyValues(line);
		if (line.startsWith(QStringLiteral("info "))) {
			if (!kv.value(QStringLiteral("face")).isEmpty()) {
				doc.familyName = kv.value(QStringLiteral("face"));
			}
			const int sz = std::abs(kv.value(QStringLiteral("size")).toInt());
			if (sz >= 6 && sz <= 256) {
				doc.pointSize = sz;
			}
		} else if (line.startsWith(QStringLiteral("common "))) {
			const int lh = kv.value(QStringLiteral("lineheight")).toInt();
			const int base = kv.value(QStringLiteral("base")).toInt();
			const int sw = kv.value(QStringLiteral("scalew")).toInt();
			const int sh = kv.value(QStringLiteral("scaleh")).toInt();
			if (lh > 0) { doc.lineHeight = lh; }
			if (base > 0) { doc.ascender = base; doc.descender = base - doc.lineHeight; }
			if (sw > 0) { scaleW = sw; }
			if (sh > 0) { scaleH = sh; }
		} else if (line.startsWith(QStringLiteral("page "))) {
			const int id = kv.value(QStringLiteral("id")).toInt();
			const QString file = kv.value(QStringLiteral("file"));
			if (id >= 0 && id < kMaxAtlasPages) {
				pageFiles.insert(id, normalizeSlashPath(file));
			}
		} else if (line.startsWith(QStringLiteral("char "))) {
			bool okId = false;
			const quint32 id = kv.value(QStringLiteral("id")).toUInt(&okId);
			if (!okId) { continue; }
			const int x = kv.value(QStringLiteral("x")).toInt();
			const int y = kv.value(QStringLiteral("y")).toInt();
			const int w = kv.value(QStringLiteral("width")).toInt();
			const int h = kv.value(QStringLiteral("height")).toInt();
			const int xoff = kv.value(QStringLiteral("xoffset")).toInt();
			const int yoff = kv.value(QStringLiteral("yoffset")).toInt();
			const int xadv = kv.value(QStringLiteral("xadvance")).toInt();
			const int page = std::max(0, kv.value(QStringLiteral("page")).toInt());

			FontAtlasGlyph g;
			g.code = id;
			g.pageIndex = page;
			g.xSkip = xadv;
			g.horizOffset = xoff;
			g.top = doc.ascender - yoff;
			g.bottom = g.top - h;
			g.baseline = g.top;
			if (w > 0 && h > 0 && scaleW > 0 && scaleH > 0) {
				g.setPixelRect(QRect(x, y, w, h), QSize(scaleW, scaleH));
			}
			parsedGlyphs.push_back(g);
		} else if (line.startsWith(QStringLiteral("kerning "))) {
			FontAtlasKerning k;
			k.first = kv.value(QStringLiteral("first")).toUInt();
			k.second = kv.value(QStringLiteral("second")).toUInt();
			k.amount = kv.value(QStringLiteral("amount")).toInt();
			if (k.amount != 0) {
				doc.kernings.push_back(k);
			}
		}
	}

	if (parsedGlyphs.isEmpty()) {
		result.error = QCoreApplication::translate("SlopStudioFontAtlas", "BMFont .fnt file contains no glyph definitions.");
		return result;
	}

	int maxPage = 0;
	for (auto it = pageFiles.constBegin(); it != pageFiles.constEnd(); ++it) {
		maxPage = std::max(maxPage, it.key());
	}
	for (const FontAtlasGlyph& g : parsedGlyphs) {
		maxPage = std::max(maxPage, g.pageIndex);
	}
	doc.pages.resize(maxPage + 1);
	for (int p = 0; p < doc.pages.size(); ++p) {
		doc.pages[p].shaderName = pageFiles.value(p, QStringLiteral("%1_%2.png").arg(sanitizedFamilySlug(doc.familyName)).arg(p));
	}
	const QString ext = QFileInfo(doc.pages.first().shaderName).suffix().toLower();
	doc.atlasImageFormat = ext.isEmpty() ? QStringLiteral("png") : atlasSuffixForFormat(ext);
	doc.pagePathTemplate = defaultPageTemplateForFormat(FontAtlasFormat::BmFontText, doc.familyName, doc.atlasImageFormat);
	doc.glyphScale = doc.pointSize > 0 ? (48.0f / static_cast<float>(doc.pointSize)) : 1.0f;

	// If all codes fit in 0..255, build a full 256-slot idTech-friendly table for editing.
	const bool fits256 = std::all_of(parsedGlyphs.cbegin(), parsedGlyphs.cend(), [](const FontAtlasGlyph& g) { return g.code < 256; });
	if (fits256) {
		doc.ensureAscii256Table();
		for (const FontAtlasGlyph& g : parsedGlyphs) {
			doc.glyphs[static_cast<int>(g.code)] = g;
		}
	} else {
		doc.glyphs = std::move(parsedGlyphs);
	}
	doc.syncPageShaderNames();

	result.loaded = true;
	result.sourceFormatId = QStringLiteral("bmfont");
	result.document = std::move(doc);
	return result;
}

QByteArray encodeBmFontTextBytes(const FontAtlasDocument& document, QString* error)
{
	if (document.pages.isEmpty()) {
		if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Cannot encode BMFont without at least one atlas page."); }
		return {};
	}
	const QSize pageSize = document.pages.first().size().isValid() ? document.pages.first().size() : QSize(256, 256);
	QStringList out;
	out << QStringLiteral("info face=\"%1\" size=%2 bold=%3 italic=%4 charset=\"\" unicode=1 stretchH=100 smooth=%5 aa=1 padding=0,0,0,0 spacing=1,1 outline=%6")
		.arg(document.familyName.isEmpty() ? QStringLiteral("SlopStudio") : document.familyName)
		.arg(document.pointSize)
		.arg(document.lastGenerateOptions.bold ? 1 : 0)
		.arg(document.lastGenerateOptions.italic ? 1 : 0)
		.arg(document.lastGenerateOptions.antialiased ? 1 : 0)
		.arg(document.lastGenerateOptions.outlineEnabled ? document.lastGenerateOptions.outlineWidth : 0);

	out << QStringLiteral("common lineHeight=%1 base=%2 scaleW=%3 scaleH=%4 pages=%5 packed=0 alphaChnl=0 redChnl=4 greenChnl=4 blueChnl=4")
		.arg(document.lineHeight).arg(document.ascender)
		.arg(pageSize.width()).arg(pageSize.height())
		.arg(document.pages.size());

	for (int p = 0; p < document.pages.size(); ++p) {
		const QString file = document.pages.at(p).shaderName.isEmpty()
			? QStringLiteral("%1_%2.%3").arg(sanitizedFamilySlug(document.familyName)).arg(p).arg(atlasSuffixForFormat(document.atlasImageFormat))
			: document.pages.at(p).shaderName;
		out << QStringLiteral("page id=%1 file=\"%2\"").arg(p).arg(file);
	}

	QVector<const FontAtlasGlyph*> active;
	for (const FontAtlasGlyph& g : document.glyphs) {
		if (g.isActive()) {
			active.push_back(&g);
		}
	}
	out << QStringLiteral("chars count=%1").arg(active.size());
	for (const FontAtlasGlyph* g : active) {
		const QSize ps = (g->pageIndex >= 0 && g->pageIndex < document.pages.size() && !document.pages.at(g->pageIndex).image.isNull())
			? document.pages.at(g->pageIndex).size() : pageSize;
		const QRect pr = g->pixelRect(ps);
		const int yoffset = document.ascender - g->top;
		out << QStringLiteral("char id=%1 x=%2 y=%3 width=%4 height=%5 xoffset=%6 yoffset=%7 xadvance=%8 page=%9 chnl=15")
			.arg(g->code).arg(pr.left()).arg(pr.top()).arg(pr.width()).arg(pr.height())
			.arg(g->horizOffset).arg(yoffset).arg(g->xSkip).arg(std::max(0, g->pageIndex));
	}
	if (!document.kernings.isEmpty()) {
		out << QStringLiteral("kernings count=%1").arg(document.kernings.size());
		for (const FontAtlasKerning& k : document.kernings) {
			out << QStringLiteral("kerning first=%1 second=%2 amount=%3").arg(k.first).arg(k.second).arg(k.amount);
		}
	}
	return (out.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();
}

// ---------------------------------------------------------------------------
// Native .slopfont lossless authoring project
// ---------------------------------------------------------------------------

QByteArray encodeSlopFontProjectBytes(const FontAtlasDocument& document, QString* error)
{
	QJsonObject root;
	root.insert(QStringLiteral("format"), QStringLiteral("slopstudio-font-atlas"));
	root.insert(QStringLiteral("version"), 1);
	root.insert(QStringLiteral("targetFormat"), fontAtlasFormatId(document.format));
	root.insert(QStringLiteral("name"), document.name);
	root.insert(QStringLiteral("familyName"), document.familyName);
	root.insert(QStringLiteral("pointSize"), document.pointSize);
	root.insert(QStringLiteral("glyphScale"), static_cast<double>(document.glyphScale));
	root.insert(QStringLiteral("lineHeight"), document.lineHeight);
	root.insert(QStringLiteral("ascender"), document.ascender);
	root.insert(QStringLiteral("descender"), document.descender);
	root.insert(QStringLiteral("koreanHack"), document.koreanHack);
	root.insert(QStringLiteral("atlasImageFormat"), document.atlasImageFormat);
	root.insert(QStringLiteral("pagePathTemplate"), document.pagePathTemplate);

	QJsonArray pagesArr;
	for (const FontAtlasPage& p : document.pages) {
		QJsonObject po;
		po.insert(QStringLiteral("shaderName"), p.shaderName);
		if (!p.image.isNull()) {
			QByteArray png;
			QBuffer buf(&png);
			buf.open(QIODevice::WriteOnly);
			if (!p.image.save(&buf, "PNG")) {
				if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Failed to serialize atlas page PNG into .slopfont project."); }
				return {};
			}
			po.insert(QStringLiteral("width"), p.image.width());
			po.insert(QStringLiteral("height"), p.image.height());
			po.insert(QStringLiteral("pngBase64"), QString::fromLatin1(png.toBase64()));
		}
		pagesArr.append(po);
	}
	root.insert(QStringLiteral("pages"), pagesArr);

	QJsonArray glyphsArr;
	for (const FontAtlasGlyph& g : document.glyphs) {
		if (!g.isActive()) {
			continue;
		}
		QJsonObject go;
		go.insert(QStringLiteral("code"), static_cast<qint64>(g.code));
		go.insert(QStringLiteral("page"), g.pageIndex);
		go.insert(QStringLiteral("shaderName"), g.shaderName);
		go.insert(QStringLiteral("width"), g.width);
		go.insert(QStringLiteral("height"), g.height);
		go.insert(QStringLiteral("pitch"), g.pitch);
		go.insert(QStringLiteral("xSkip"), g.xSkip);
		go.insert(QStringLiteral("horizOffset"), g.horizOffset);
		go.insert(QStringLiteral("top"), g.top);
		go.insert(QStringLiteral("bottom"), g.bottom);
		go.insert(QStringLiteral("baseline"), g.baseline);
		go.insert(QStringLiteral("s"), static_cast<double>(g.s));
		go.insert(QStringLiteral("t"), static_cast<double>(g.t));
		go.insert(QStringLiteral("s2"), static_cast<double>(g.s2));
		go.insert(QStringLiteral("t2"), static_cast<double>(g.t2));
		glyphsArr.append(go);
	}
	root.insert(QStringLiteral("glyphs"), glyphsArr);

	if (!document.kernings.isEmpty()) {
		QJsonArray kernArr;
		for (const FontAtlasKerning& k : document.kernings) {
			kernArr.append(QJsonObject{
				{QStringLiteral("first"), static_cast<qint64>(k.first)},
				{QStringLiteral("second"), static_cast<qint64>(k.second)},
				{QStringLiteral("amount"), k.amount},
			});
		}
		root.insert(QStringLiteral("kernings"), kernArr);
	}

	return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

FontAtlasLoadResult parseSlopFontProjectBytes(const QByteArray& bytes)
{
	FontAtlasLoadResult result;
	QJsonParseError jerr;
	const QJsonDocument jdoc = QJsonDocument::fromJson(bytes, &jerr);
	if (jerr.error != QJsonParseError::NoError || !jdoc.isObject()) {
		result.error = QCoreApplication::translate("SlopStudioFontAtlas", "Invalid .slopfont project JSON: %1").arg(jerr.errorString());
		return result;
	}
	const QJsonObject root = jdoc.object();
	if (root.value(QStringLiteral("format")).toString() != QStringLiteral("slopstudio-font-atlas")) {
		result.error = QCoreApplication::translate("SlopStudioFontAtlas", "Unrecognized .slopfont project header.");
		return result;
	}

	FontAtlasDocument doc;
	FontAtlasFormat fmt = FontAtlasFormat::Quake3Dat;
	if (fontAtlasFormatFromId(root.value(QStringLiteral("targetFormat")).toString(), &fmt)) {
		doc.format = fmt;
	}
	doc.name = root.value(QStringLiteral("name")).toString(doc.name);
	doc.familyName = root.value(QStringLiteral("familyName")).toString(doc.familyName);
	doc.pointSize = std::clamp(root.value(QStringLiteral("pointSize")).toInt(24), 4, 256);
	doc.glyphScale = static_cast<float>(root.value(QStringLiteral("glyphScale")).toDouble(2.0));
	doc.lineHeight = root.value(QStringLiteral("lineHeight")).toInt(doc.pointSize + 4);
	doc.ascender = root.value(QStringLiteral("ascender")).toInt(doc.pointSize);
	doc.descender = root.value(QStringLiteral("descender")).toInt(-4);
	doc.koreanHack = root.value(QStringLiteral("koreanHack")).toInt(0);
	doc.atlasImageFormat = root.value(QStringLiteral("atlasImageFormat")).toString(QStringLiteral("tga"));
	doc.pagePathTemplate = root.value(QStringLiteral("pagePathTemplate")).toString(
		defaultPageTemplateForFormat(doc.format, doc.familyName, doc.atlasImageFormat));

	const QJsonArray pagesArr = root.value(QStringLiteral("pages")).toArray();
	for (const QJsonValue& pv : pagesArr) {
		const QJsonObject po = pv.toObject();
		FontAtlasPage p;
		p.shaderName = po.value(QStringLiteral("shaderName")).toString();
		const QString b64 = po.value(QStringLiteral("pngBase64")).toString();
		if (!b64.isEmpty()) {
			const QByteArray png = QByteArray::fromBase64(b64.toLatin1());
			QImage img;
			if (img.loadFromData(png, "PNG")) {
				p.image = img.convertToFormat(QImage::Format_RGBA8888);
			}
		}
		doc.pages.push_back(std::move(p));
	}

	QVector<FontAtlasGlyph> loadedGlyphs;
	const QJsonArray glyphsArr = root.value(QStringLiteral("glyphs")).toArray();
	for (const QJsonValue& gv : glyphsArr) {
		const QJsonObject go = gv.toObject();
		FontAtlasGlyph g;
		g.code = static_cast<quint32>(go.value(QStringLiteral("code")).toInteger());
		g.pageIndex = go.value(QStringLiteral("page")).toInt(0);
		g.shaderName = go.value(QStringLiteral("shaderName")).toString();
		g.width = go.value(QStringLiteral("width")).toInt();
		g.height = go.value(QStringLiteral("height")).toInt();
		g.pitch = go.value(QStringLiteral("pitch")).toInt(g.width);
		g.xSkip = go.value(QStringLiteral("xSkip")).toInt();
		g.horizOffset = go.value(QStringLiteral("horizOffset")).toInt();
		g.top = go.value(QStringLiteral("top")).toInt();
		g.bottom = go.value(QStringLiteral("bottom")).toInt();
		g.baseline = go.value(QStringLiteral("baseline")).toInt(g.top);
		g.s = static_cast<float>(go.value(QStringLiteral("s")).toDouble());
		g.t = static_cast<float>(go.value(QStringLiteral("t")).toDouble());
		g.s2 = static_cast<float>(go.value(QStringLiteral("s2")).toDouble());
		g.t2 = static_cast<float>(go.value(QStringLiteral("t2")).toDouble());
		loadedGlyphs.push_back(g);
	}

	const bool fits256 = std::all_of(loadedGlyphs.cbegin(), loadedGlyphs.cend(), [](const FontAtlasGlyph& g) { return g.code < 256; });
	if (fits256) {
		doc.ensureAscii256Table();
		for (const FontAtlasGlyph& g : loadedGlyphs) {
			doc.glyphs[static_cast<int>(g.code)] = g;
		}
	} else {
		doc.glyphs = std::move(loadedGlyphs);
	}

	const QJsonArray kernArr = root.value(QStringLiteral("kernings")).toArray();
	for (const QJsonValue& kv : kernArr) {
		const QJsonObject ko = kv.toObject();
		FontAtlasKerning k;
		k.first = static_cast<quint32>(ko.value(QStringLiteral("first")).toInteger());
		k.second = static_cast<quint32>(ko.value(QStringLiteral("second")).toInteger());
		k.amount = ko.value(QStringLiteral("amount")).toInt();
		if (k.amount != 0) {
			doc.kernings.push_back(k);
		}
	}

	doc.syncPageShaderNames();
	result.loaded = true;
	result.sourceFormatId = QStringLiteral("slopfont");
	result.document = std::move(doc);
	return result;
}

// ---------------------------------------------------------------------------
// Fixed 16x16 Grid import (Quake conchars / Q2 conchars / Q3 bigchars)
// ---------------------------------------------------------------------------

FontAtlasDocument importFixedGrid16x16Atlas(const QImage& image, const QString& virtualPath, bool autoFitBounds)
{
	FontAtlasDocument doc;
	doc.format = FontAtlasFormat::FixedGrid16x16;
	doc.name = virtualPath.isEmpty() ? QStringLiteral("gfx/2d/bigchars.tga") : normalizeSlashPath(virtualPath);
	doc.familyName = QFileInfo(doc.name).completeBaseName();
	if (doc.familyName.isEmpty()) { doc.familyName = QStringLiteral("conchars"); }
	const QString suffix = QFileInfo(doc.name).suffix().toLower();
	doc.atlasImageFormat = suffix.isEmpty() ? QStringLiteral("tga") : atlasSuffixForFormat(suffix);
	doc.pagePathTemplate = doc.name;

	QImage rgba = image.isNull() ? QImage(256, 256, QImage::Format_RGBA8888) : image.convertToFormat(QImage::Format_RGBA8888);
	if (image.isNull()) {
		rgba.fill(Qt::transparent);
	}
	const int cellW = std::max(1, rgba.width() / 16);
	const int cellH = std::max(1, rgba.height() / 16);
	doc.pointSize = cellH;
	doc.glyphScale = cellH > 0 ? (48.0f / static_cast<float>(cellH)) : 1.0f;
	doc.lineHeight = cellH;
	doc.ascender = (cellH * 4) / 5;
	doc.descender = doc.ascender - cellH;

	FontAtlasPage page;
	page.shaderName = doc.name;
	page.image = rgba;
	doc.pages.push_back(page);

	doc.ensureAscii256Table();
	for (int i = 0; i < 256; ++i) {
		FontAtlasGlyph& g = doc.glyphs[i];
		g.code = static_cast<quint32>(i);
		g.pageIndex = 0;
		g.shaderName = page.shaderName;
		const int col = i % 16;
		const int row = i / 16;
		const QRect cell(col * cellW, row * cellH, cellW, cellH);
		if (autoFitBounds) {
			const QImage slice = rgba.copy(cell);
			const QRect tight = tightAlphaBounds(slice, 8, true);
			if (!tight.isEmpty()) {
				g.setPixelRect(tight.translated(cell.topLeft()), rgba.size());
				g.xSkip = tight.width() + std::max(1, cellW / 8);
				g.horizOffset = 0;
				g.top = doc.ascender;
				g.bottom = g.top - g.height;
				g.baseline = g.top;
			} else if (i == 32) {
				g.xSkip = std::max(2, cellW / 2);
			}
		} else {
			g.setPixelRect(cell, rgba.size());
			g.xSkip = cellW;
			g.horizOffset = 0;
			g.top = doc.ascender;
			g.bottom = g.top - cellH;
			g.baseline = g.top;
		}
	}
	return doc;
}

// ---------------------------------------------------------------------------
// Unified loader (archive + disk)
// ---------------------------------------------------------------------------

FontAtlasLoadResult loadFontAtlasBytes(const QString& virtualPath, const QByteArray& bytes,
	const PackageArchiveReader* archive, const IdTechPalette& palette)
{
	FontAtlasLoadResult res;
	if (bytes.isEmpty()) {
		res.error = QCoreApplication::translate("SlopStudioFontAtlas", "Font file is empty.");
		return res;
	}

	if (isSlopFontPath(virtualPath) || looksLikeSlopFontProject(bytes)) {
		res = parseSlopFontProjectBytes(bytes);
	} else if (isFontDatPath(virtualPath)) {
		res = parseOpenJkFontDatAsAtlas(bytes, virtualPath);
	} else if (looksLikeQ3FontDat(bytes)) {
		res = parseQ3FontDatBytes(bytes, virtualPath);
	} else if (isBmFontPath(virtualPath) || looksLikeBmFontText(bytes)) {
		res = parseBmFontTextBytes(bytes, virtualPath);
	} else {
		// Fall back to decoding as an image (16x16 conchars / bigchars sheet).
		IdTechImageDecodeContext ctx;
		ctx.archive = archive;
		const IdTechImageDecodeResult dec = decodeIdTechImage(virtualPath, bytes, palette, ctx);
		if (dec.decoded && !dec.image.isNull()
			&& dec.format != IdTechImageFormat::Font && dec.format != IdTechImageFormat::FontDat
			&& dec.format != IdTechImageFormat::FontAtlas) {
			res.loaded = true;
			res.sourceFormatId = QStringLiteral("grid16");
			res.document = importFixedGrid16x16Atlas(dec.image, virtualPath, false);
			return res;
		}
		res.error = QCoreApplication::translate("SlopStudioFontAtlas", "Unrecognized font atlas format for %1.").arg(virtualPath);
		return res;
	}

	if (!res.loaded) {
		return res;
	}

	// Resolve missing companion atlas pages from the archive if provided.
	if (archive) {
		for (int p = 0; p < res.document.pages.size(); ++p) {
			if (!res.document.pages[p].image.isNull()) {
				continue;
			}
			const QStringList candidates = fontAtlasPageCandidates(virtualPath, res.document.pages[p].shaderName, p, res.document.pointSize);
			for (const QString& cand : candidates) {
				QByteArray imgBytes;
				QString readErr;
				if (readIdTechImageEntry(*archive, cand, &imgBytes, &readErr)) {
					IdTechImageDecodeContext nested;
					nested.archive = nullptr;
					const IdTechImageDecodeResult dec = decodeIdTechImage(cand, imgBytes, palette, nested);
					if (dec.decoded && !dec.image.isNull()) {
						res.document.pages[p].image = dec.image.convertToFormat(QImage::Format_RGBA8888);
						if (res.document.pages[p].shaderName.isEmpty()) {
							res.document.pages[p].shaderName = cand;
						}
						break;
					}
				}
			}
			if (res.document.pages[p].image.isNull()) {
				res.warnings << QCoreApplication::translate("SlopStudioFontAtlas", "Companion atlas page %1 (%2) was not found in the archive.")
					.arg(p).arg(res.document.pages[p].shaderName);
			}
		}
	}
	return res;
}

FontAtlasLoadResult loadFontAtlasFromDisk(const QString& filePath, const IdTechPalette& palette)
{
	FontAtlasLoadResult res;
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)) {
		res.error = QCoreApplication::translate("SlopStudioFontAtlas", "Unable to open %1: %2").arg(filePath, file.errorString());
		return res;
	}
	const QByteArray bytes = file.readAll();
	res = loadFontAtlasBytes(filePath, bytes, nullptr, palette);
	if (!res.loaded) {
		return res;
	}

	// Resolve companion pages on disk relative to filePath's folder (and parent folder if shaderName includes "fonts/").
	const QFileInfo fi(filePath);
	const QDir fontDir = fi.absoluteDir();
	QDir parentDir = fontDir;
	parentDir.cdUp();
	QDir grandParentDir = parentDir;
	grandParentDir.cdUp();

	for (int p = 0; p < res.document.pages.size(); ++p) {
		if (!res.document.pages[p].image.isNull()) {
			continue;
		}
		const QStringList relCands = fontAtlasPageCandidates(fi.fileName(), res.document.pages[p].shaderName, p, res.document.pointSize);
		bool found = false;
		for (const QDir& base : {fontDir, parentDir, grandParentDir}) {
			for (const QString& rel : relCands) {
				const QString absPath = base.filePath(rel);
				if (!QFileInfo::exists(absPath)) {
					continue;
				}
				QFile imgFile(absPath);
				if (!imgFile.open(QIODevice::ReadOnly)) {
					continue;
				}
				const QByteArray imgBytes = imgFile.readAll();
				const IdTechImageDecodeResult dec = decodeIdTechImage(absPath, imgBytes, palette);
				QImage img = dec.decoded ? dec.image : QImage::fromData(imgBytes);
				if (!img.isNull()) {
					res.document.pages[p].image = img.convertToFormat(QImage::Format_RGBA8888);
					found = true;
					break;
				}
			}
			if (found) {
				break;
			}
		}
		if (!found) {
			res.warnings << QCoreApplication::translate("SlopStudioFontAtlas", "Companion atlas page %1 (%2) was not found beside %3.")
				.arg(p).arg(res.document.pages[p].shaderName, fi.fileName());
		}
	}
	return res;
}

// ---------------------------------------------------------------------------
// Atlas generator (TTF / OTF / System font -> multi-page atlas)
// ---------------------------------------------------------------------------

FontAtlasDocument generateFontAtlas(const FontAtlasGenerateOptions& options, QString* error)
{
	if (error) {
		error->clear();
	}

	FontAtlasDocument doc;
	doc.format = options.format;
	doc.pointSize = std::clamp(options.pointSize, 6, 128);
	doc.glyphScale = 48.0f / static_cast<float>(doc.pointSize);
	doc.atlasImageFormat = atlasSuffixForFormat(options.atlasImageFormat);
	doc.lastGenerateOptions = options;

	QString family = options.familyName.trimmed();
	int appFontId = -1;
	const auto cleanupFont = qScopeGuard([&] {
		if (appFontId >= 0 && QGuiApplication::instance()) {
			QFontDatabase::removeApplicationFont(appFontId);
		}
	});

	QByteArray ttfData = options.ttfBytes;
	if (ttfData.isEmpty() && !options.ttfPath.trimmed().isEmpty()) {
		QFile f(options.ttfPath.trimmed());
		if (!f.open(QIODevice::ReadOnly)) {
			if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Unable to read font file %1: %2").arg(options.ttfPath, f.errorString()); }
			return {};
		}
		ttfData = f.readAll();
	}

	if (!ttfData.isEmpty()) {
		const SfntFontInfo sfnt = inspectSfntFontBytes(ttfData);
		if (sfnt.parsed && !sfnt.family.isEmpty()) {
			family = sfnt.family;
		}
		if (QGuiApplication::instance()) {
			appFontId = QFontDatabase::addApplicationFontFromData(ttfData);
			if (appFontId >= 0) {
				const QStringList loaded = QFontDatabase::applicationFontFamilies(appFontId);
				if (!loaded.isEmpty()) {
					family = loaded.first();
				}
			}
		}
	}

	if (family.isEmpty() || family.compare(QStringLiteral("Sans Serif"), Qt::CaseInsensitive) == 0) {
		if (QGuiApplication::instance()) {
			const QStringList installed = QFontDatabase::families();
			static const QStringList kPreferred = {
				QStringLiteral("Segoe UI"), QStringLiteral("Arial"), QStringLiteral("DejaVu Sans"),
				QStringLiteral("Liberation Sans"), QStringLiteral("Noto Sans"), QStringLiteral("Helvetica"),
			};
			QString picked;
			for (const QString& cand : kPreferred) {
				if (installed.contains(cand, Qt::CaseInsensitive)) {
					picked = cand;
					break;
				}
			}
			if (picked.isEmpty()) {
				picked = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
			}
			family = picked.isEmpty() ? QStringLiteral("Sans Serif") : picked;
		} else if (family.isEmpty()) {
			family = QStringLiteral("Sans Serif");
		}
	}
	doc.familyName = family;
	doc.name = options.fontName.trimmed().isEmpty()
		? defaultMetricsPathForFormat(options.format, doc.familyName, doc.pointSize)
		: normalizeSlashPath(options.fontName.trimmed());
	doc.pagePathTemplate = options.shaderPrefix.trimmed().isEmpty()
		? defaultPageTemplateForFormat(options.format, doc.familyName, doc.atlasImageFormat)
		: normalizeSlashPath(options.shaderPrefix.trimmed());

	const QVector<quint32> codes = charsetCodePoints(options);
	if (options.format != FontAtlasFormat::BmFontText) {
		doc.ensureAscii256Table();
	}

	QVector<PackedGlyphBitmap> rendered;
	rendered.reserve(codes.size());

	if (QGuiApplication::instance()) {
		QFont font(family);
		font.setPixelSize(doc.pointSize);
		font.setBold(options.bold);
		font.setItalic(options.italic);
		font.setStyleStrategy(options.antialiased
			? static_cast<QFont::StyleStrategy>(QFont::PreferAntialias | QFont::ForceOutline)
			: static_cast<QFont::StyleStrategy>(QFont::NoAntialias));

		const QFontMetrics fm(font);
		doc.ascender = std::max(1, fm.ascent());
		doc.descender = -std::max(0, fm.descent());
		doc.lineHeight = std::max(doc.pointSize, fm.height());

		const int margin = std::max(4, doc.pointSize / 2);
		for (const quint32 cp : codes) {
			int gIdx = doc.glyphIndexForCode(cp);
			if (gIdx < 0) {
				FontAtlasGlyph fresh;
				fresh.code = cp;
				gIdx = static_cast<int>(doc.glyphs.size());
				doc.glyphs.push_back(fresh);
			}
			FontAtlasGlyph& g = doc.glyphs[gIdx];
			const QChar ch(cp);
			const int adv = std::max(1, fm.horizontalAdvance(ch));
			g.xSkip = adv + (options.outlineEnabled ? options.outlineWidth : 0);

			if (cp == ' ' || ch.isSpace()) {
				g.width = 0;
				g.height = 0;
				g.pitch = 0;
				g.top = 0;
				g.bottom = 0;
				g.horizOffset = 0;
				g.baseline = doc.ascender;
				continue;
			}

			const QRect br = fm.boundingRect(ch);
			const int canvasW = std::max(adv, br.width()) + margin * 2;
			const int canvasH = std::max(fm.height(), br.height()) + margin * 2;
			const int originX = margin - std::min(0, br.left());
			const int baselineY = margin + fm.ascent();

			QImage mask(canvasW, canvasH, QImage::Format_RGBA8888);
			mask.fill(Qt::transparent);
			QPainter p(&mask);
			p.setRenderHint(QPainter::TextAntialiasing, options.antialiased);
			p.setRenderHint(QPainter::Antialiasing, options.antialiased);
			p.setFont(font);
			p.setPen(QColor(255, 255, 255, 255));
			p.drawText(originX, baselineY, QString(ch));
			p.end();

			const QRect tight = tightAlphaBounds(mask, 1, false);
			if (tight.isEmpty()) {
				continue;
			}
			const QImage croppedMask = mask.copy(tight);
			int extraL = 0, extraT = 0;
			const QImage styled = buildStyledGlyphBitmap(croppedMask, options, &extraL, &extraT);

			g.horizOffset = (tight.left() - originX) - extraL;
			g.top = (baselineY - tight.top()) + extraT;
			g.bottom = g.top - styled.height();
			g.baseline = g.top;
			rendered.push_back({gIdx, styled});
		}
	} else {
		// Deterministic headless pixel-font fallback when no QGuiApplication exists.
		const int pxScale = std::max(1, doc.pointSize / 8);
		doc.ascender = 7 * pxScale;
		doc.descender = -pxScale;
		doc.lineHeight = 9 * pxScale;
		for (const quint32 cp : codes) {
			int gIdx = doc.glyphIndexForCode(cp);
			if (gIdx < 0) {
				FontAtlasGlyph fresh;
				fresh.code = cp;
				gIdx = static_cast<int>(doc.glyphs.size());
				doc.glyphs.push_back(fresh);
			}
			FontAtlasGlyph& g = doc.glyphs[gIdx];
			g.xSkip = 6 * pxScale + (options.outlineEnabled ? options.outlineWidth * 2 : 0);
			if (cp == ' ') {
				g.baseline = doc.ascender;
				continue;
			}
			const auto rows = fallbackBitmap5x7(cp);
			QImage mask(5 * pxScale, 7 * pxScale, QImage::Format_RGBA8888);
			mask.fill(Qt::transparent);
			for (int ry = 0; ry < 7; ++ry) {
				for (int rx = 0; rx < 5; ++rx) {
					if ((rows[ry] & (1u << (4 - rx))) != 0) {
						for (int sy = 0; sy < pxScale; ++sy) {
							for (int sx = 0; sx < pxScale; ++sx) {
								mask.setPixelColor(rx * pxScale + sx, ry * pxScale + sy, QColor(255, 255, 255, 255));
							}
						}
					}
				}
			}
			int extraL = 0, extraT = 0;
			const QImage styled = buildStyledGlyphBitmap(mask, options, &extraL, &extraT);
			g.horizOffset = -extraL;
			g.top = 7 * pxScale + extraT;
			g.bottom = g.top - styled.height();
			g.baseline = g.top;
			rendered.push_back({gIdx, styled});
		}
	}

	if (!packBitmapsIntoPages(&doc, rendered, options.pageWidth, options.pageHeight, options.padding, options.allowMultiPage, error)) {
		return {};
	}
	return doc;
}

bool repackFontAtlas(FontAtlasDocument* document, int pageWidth, int pageHeight, int padding, bool allowMultiPage, QString* error)
{
	if (!document) {
		return false;
	}
	QVector<PackedGlyphBitmap> extracted;
	for (int i = 0; i < document->glyphs.size(); ++i) {
		const FontAtlasGlyph& g = document->glyphs.at(i);
		if (!g.hasPixels() || g.pageIndex < 0 || g.pageIndex >= document->pages.size()) {
			continue;
		}
		const QImage& srcPage = document->pages.at(g.pageIndex).image;
		if (srcPage.isNull()) {
			continue;
		}
		const QRect pr = g.pixelRect(srcPage.size());
		if (!pr.isEmpty()) {
			extracted.push_back({i, srcPage.copy(pr)});
		}
	}
	return packBitmapsIntoPages(document, extracted, pageWidth, pageHeight, padding, allowMultiPage, error);
}

bool autoFitGlyphBounds(FontAtlasDocument* document, int glyphIndex, int alphaThreshold)
{
	if (!document || glyphIndex < 0 || glyphIndex >= document->glyphs.size()) {
		return false;
	}
	FontAtlasGlyph& g = document->glyphs[glyphIndex];
	if (g.pageIndex < 0 || g.pageIndex >= document->pages.size()) {
		return false;
	}
	const QImage& page = document->pages.at(g.pageIndex).image;
	if (page.isNull()) {
		return false;
	}
	const QRect pr = g.pixelRect(page.size());
	if (pr.isEmpty()) {
		return false;
	}
	const QImage slice = page.copy(pr);
	const QRect tight = tightAlphaBounds(slice, std::clamp(alphaThreshold, 1, 255), true);
	if (tight.isEmpty()) {
		return false;
	}
	const QRect nextRect(pr.left() + tight.left(), pr.top() + tight.top(), tight.width(), tight.height());
	if (nextRect == pr) {
		return false;
	}
	g.horizOffset += tight.left();
	g.top -= tight.top();
	g.setPixelRect(nextRect, page.size());
	g.bottom = g.top - g.height;
	g.baseline = g.top;
	return true;
}

int autoFitAllGlyphBounds(FontAtlasDocument* document, int alphaThreshold)
{
	if (!document) {
		return 0;
	}
	int changed = 0;
	for (int i = 0; i < document->glyphs.size(); ++i) {
		if (autoFitGlyphBounds(document, i, alphaThreshold)) {
			++changed;
		}
	}
	return changed;
}

void adjustGlobalTracking(FontAtlasDocument* document, int deltaXSkip)
{
	if (!document || deltaXSkip == 0) {
		return;
	}
	for (FontAtlasGlyph& g : document->glyphs) {
		if (g.isActive()) {
			g.xSkip = std::max(1, g.xSkip + deltaXSkip);
		}
	}
}

void scaleFontMetrics(FontAtlasDocument* document, double factor)
{
	if (!document || !std::isfinite(factor) || factor <= 0.05 || factor > 16.0) {
		return;
	}
	document->pointSize = std::clamp(qRound(document->pointSize * factor), 4, 256);
	document->lineHeight = std::max(1, qRound(document->lineHeight * factor));
	document->ascender = qRound(document->ascender * factor);
	document->descender = qRound(document->descender * factor);
	document->glyphScale = document->pointSize > 0 ? (48.0f / static_cast<float>(document->pointSize)) : 1.0f;
	for (FontAtlasGlyph& g : document->glyphs) {
		if (!g.isActive()) {
			continue;
		}
		g.xSkip = std::max(1, qRound(g.xSkip * factor));
		g.horizOffset = qRound(g.horizOffset * factor);
		g.top = qRound(g.top * factor);
		g.bottom = qRound(g.bottom * factor);
		g.baseline = qRound(g.baseline * factor);
	}
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------

QVector<FontAtlasIssue> validateFontAtlas(const FontAtlasDocument& document)
{
	QVector<FontAtlasIssue> issues;

	const bool isQ3OrD3 = (document.format == FontAtlasFormat::Quake3Dat || document.format == FontAtlasFormat::Doom3Dat);
	if (document.pages.isEmpty()) {
		issues.push_back({FontAtlasIssueSeverity::Error, QStringLiteral("no-pages"),
			QCoreApplication::translate("SlopStudioFontAtlas", "Font atlas has no texture pages."), -1, -1});
	}

	if (isQ3OrD3 && document.name.toLatin1().size() > kQ3FontNameBytes - 1) {
		issues.push_back({FontAtlasIssueSeverity::Warning, QStringLiteral("font-name-length"),
			QCoreApplication::translate("SlopStudioFontAtlas", "Font name '%1' is %2 bytes; Q3A/Doom 3 truncates fontInfo_t.name to %3 characters.")
				.arg(document.name).arg(document.name.toLatin1().size()).arg(kQ3FontNameBytes - 1), -1, -1});
	}

	if (document.format == FontAtlasFormat::OpenJkFontDat && document.pages.size() > 1) {
		issues.push_back({FontAtlasIssueSeverity::Error, QStringLiteral("openjk-single-page"),
			QCoreApplication::translate("SlopStudioFontAtlas", "OpenJK .fontdat supports only a single companion atlas page, but this font has %1 pages. Repack onto one larger page or switch to Quake III / Doom 3 .dat.")
				.arg(document.pages.size()), -1, 1});
	}

	for (int p = 0; p < document.pages.size(); ++p) {
		const FontAtlasPage& page = document.pages.at(p);
		if (page.image.isNull()) {
			issues.push_back({FontAtlasIssueSeverity::Warning, QStringLiteral("missing-page-image"),
				QCoreApplication::translate("SlopStudioFontAtlas", "Atlas page %1 (%2) has no loaded pixels.").arg(p).arg(page.shaderName), -1, p});
		} else {
			if (!isPowerOfTwo(page.image.width()) || !isPowerOfTwo(page.image.height())) {
				issues.push_back({FontAtlasIssueSeverity::Warning, QStringLiteral("non-pot-page"),
					QCoreApplication::translate("SlopStudioFontAtlas", "Atlas page %1 (%2x%3 px) is not power-of-two; classic idTech 3/4 renderers expect power-of-two textures.")
						.arg(p).arg(page.image.width()).arg(page.image.height()), -1, p});
			}
			if (isQ3OrD3 && (page.image.width() > 256 || page.image.height() > 256)) {
				issues.push_back({FontAtlasIssueSeverity::Info, QStringLiteral("large-q3-page"),
					QCoreApplication::translate("SlopStudioFontAtlas", "Atlas page %1 is %2x%3 px; vanilla Q3A/Doom 3 generated 256x256 pages (source ports like ioquake3 and dhewm3 support larger pages).")
						.arg(p).arg(page.image.width()).arg(page.image.height()), -1, p});
			}
		}
		if (isQ3OrD3 && page.shaderName.toLatin1().size() > kQ3ShaderNameBytes - 1) {
			issues.push_back({FontAtlasIssueSeverity::Error, QStringLiteral("shader-name-too-long"),
				QCoreApplication::translate("SlopStudioFontAtlas", "Page %1 shader path '%2' is %3 characters; Q3A/Doom 3 glyphInfo_t.shaderName holds at most %4 characters before truncation.")
					.arg(p).arg(page.shaderName).arg(page.shaderName.toLatin1().size()).arg(kQ3ShaderNameBytes - 1), -1, p});
		}
	}

	// Track per-page glyph pixel rectangles for overlap checking.
	QHash<int, QVector<QPair<int, QRect>>> rectsByPage;
	int missingAscii = 0;
	int activeCount = 0;

	for (int i = 0; i < document.glyphs.size(); ++i) {
		const FontAtlasGlyph& g = document.glyphs.at(i);
		if (!g.isActive()) {
			continue;
		}
		++activeCount;
		if (g.hasPixels()) {
			if (g.pageIndex < 0 || g.pageIndex >= document.pages.size()) {
				issues.push_back({FontAtlasIssueSeverity::Error, QStringLiteral("invalid-page-index"),
					QCoreApplication::translate("SlopStudioFontAtlas", "Glyph U+%1 references missing page index %2.").arg(g.code, 4, 16, QLatin1Char('0')).arg(g.pageIndex), i, g.pageIndex});
			}
			if (g.s < 0.0f || g.t < 0.0f || g.s2 > 1.0f || g.t2 > 1.0f || g.s2 < g.s || g.t2 < g.t) {
				issues.push_back({FontAtlasIssueSeverity::Error, QStringLiteral("invalid-uv"),
					QCoreApplication::translate("SlopStudioFontAtlas", "Glyph U+%1 has out-of-range or inverted UV coordinates (%2,%3 -> %4,%5).")
						.arg(g.code, 4, 16, QLatin1Char('0'))
						.arg(g.s, 0, 'f', 3).arg(g.t, 0, 'f', 3).arg(g.s2, 0, 'f', 3).arg(g.t2, 0, 'f', 3), i, g.pageIndex});
			}
			if (g.xSkip <= 0) {
				issues.push_back({FontAtlasIssueSeverity::Warning, QStringLiteral("zero-advance"),
					QCoreApplication::translate("SlopStudioFontAtlas", "Visible glyph U+%1 has non-positive advance (xSkip = %2).").arg(g.code, 4, 16, QLatin1Char('0')).arg(g.xSkip), i, g.pageIndex});
			}
			if (g.pageIndex >= 0 && g.pageIndex < document.pages.size()) {
				const QSize ps = document.pages.at(g.pageIndex).size();
				if (ps.isValid()) {
					const QRect pr = g.pixelRect(ps);
					if (!pr.isEmpty()) {
						rectsByPage[g.pageIndex].push_back({i, pr});
					}
				}
			}
		}
	}

	if (activeCount == 0) {
		issues.push_back({FontAtlasIssueSeverity::Error, QStringLiteral("no-glyphs"),
			QCoreApplication::translate("SlopStudioFontAtlas", "Font atlas has no active glyphs."), -1, -1});
	}

	for (quint32 c = 33; c <= 126; ++c) {
		const int idx = document.glyphIndexForCode(c);
		if (idx < 0 || !document.glyphs.at(idx).hasPixels()) {
			++missingAscii;
		}
	}
	if (missingAscii > 0 && activeCount > 0) {
		issues.push_back({FontAtlasIssueSeverity::Info, QStringLiteral("incomplete-ascii"),
			QCoreApplication::translate("SlopStudioFontAtlas", "%1 printable ASCII character(s) (33..126) have no glyph pixels.").arg(missingAscii), -1, -1});
	}

	// Check overlapping rects per page (skip FixedGrid16x16 only if exact cell boundaries touch without intersecting).
	int overlapCount = 0;
	for (auto it = rectsByPage.constBegin(); it != rectsByPage.constEnd(); ++it) {
		const auto& list = it.value();
		for (int a = 0; a < list.size() && overlapCount < 32; ++a) {
			for (int b = a + 1; b < list.size() && overlapCount < 32; ++b) {
				if (list[a].second.intersects(list[b].second)) {
					const int idxA = list[a].first;
					const int idxB = list[b].first;
					issues.push_back({FontAtlasIssueSeverity::Warning, QStringLiteral("glyph-overlap"),
						QCoreApplication::translate("SlopStudioFontAtlas", "Glyph U+%1 overlaps glyph U+%2 on page %3.")
							.arg(document.glyphs.at(idxA).code, 4, 16, QLatin1Char('0'))
							.arg(document.glyphs.at(idxB).code, 4, 16, QLatin1Char('0'))
							.arg(it.key()), idxA, it.key()});
					++overlapCount;
				}
			}
		}
	}

	return issues;
}

int fontAtlasErrorCount(const QVector<FontAtlasIssue>& issues)
{
	int count = 0;
	for (const FontAtlasIssue& i : issues) {
		if (i.severity == FontAtlasIssueSeverity::Error) { ++count; }
	}
	return count;
}

int fontAtlasWarningCount(const QVector<FontAtlasIssue>& issues)
{
	int count = 0;
	for (const FontAtlasIssue& i : issues) {
		if (i.severity == FontAtlasIssueSeverity::Warning) { ++count; }
	}
	return count;
}

// ---------------------------------------------------------------------------
// Live text & specimen rendering
// ---------------------------------------------------------------------------

QImage renderFontAtlasText(const FontAtlasDocument& document, const QString& text, const FontAtlasRenderOptions& options)
{
	const int scale = std::clamp(options.scale, 1, 6);
	const int pad = std::clamp(options.padding, 2, 64);
	const int lineH = std::max(8, document.lineHeight > 0 ? document.lineHeight : (document.maxGlyphHeight() + 4));
	const int asc = document.ascender > 0 ? document.ascender : std::max(8, (lineH * 4) / 5);

	const QStringList lines = text.isEmpty() ? QStringList{QStringLiteral("The quick brown fox 0123456789")} : text.split(QLatin1Char('\n'));

	struct PositionedGlyph {
		int glyphIndex = -1;
		int x = 0;
		int baselineY = 0;
		QColor color;
		int advance = 0;
	};
	QVector<PositionedGlyph> runs;
	QVector<int> lineBaselines;

	int maxLineW = 64;
	int curY = pad + asc * scale;
	QColor activeColor = options.defaultForeground;

	for (const QString& line : lines) {
		lineBaselines.push_back(curY);
		int curX = pad;
		quint32 prevCode = 0;
		for (int i = 0; i < line.size(); ++i) {
			if (options.interpretColorCodes && line.at(i) == QLatin1Char('^') && i + 1 < line.size()) {
				const QChar next = line.at(i + 1);
				if (next.isDigit()) {
					activeColor = quake3ColorForDigit(next, options.defaultForeground);
					++i;
					continue;
				}
			}
			const quint32 code = line.at(i).unicode();
			const int gIdx = document.glyphIndexForCode(code);
			if (prevCode != 0) {
				curX += document.kerningAmount(prevCode, code) * scale;
			}
			int adv = std::max(4, document.pointSize / 3);
			if (gIdx >= 0) {
				const FontAtlasGlyph& g = document.glyphs.at(gIdx);
				adv = g.xSkip > 0 ? g.xSkip : (g.width > 0 ? g.width + 1 : std::max(4, document.pointSize / 3));
				runs.push_back({gIdx, curX, curY, activeColor, adv});
			}
			curX += adv * scale;
			prevCode = code;
		}
		maxLineW = std::max(maxLineW, curX + pad);
		curY += (lineH + 4) * scale;
	}

	const int imgW = std::clamp(options.maxWidth > 0 ? options.maxWidth : maxLineW, 64, 4096);
	const int imgH = std::clamp(curY - asc * scale + (lineH - asc) * scale + pad, 36, 4096);

	QImage out(imgW, imgH, QImage::Format_ARGB32_Premultiplied);
	out.fill(options.background);

	QPainter painter(&out);
	painter.setRenderHint(QPainter::Antialiasing, false);
	painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

	if (options.checkerboard) {
		const int tile = 8;
		const QColor cA(46, 50, 58);
		const QColor cB(34, 38, 44);
		for (int y = 0; y < imgH; y += tile) {
			for (int x = 0; x < imgW; x += tile) {
				painter.fillRect(QRect(x, y, tile, tile), (((x / tile) + (y / tile)) % 2 == 0) ? cA : cB);
			}
		}
	}

	if (options.drawGuides) {
		for (const int baseY : lineBaselines) {
			painter.setPen(QPen(QColor(232, 132, 26, 130), 1, Qt::DashLine));
			painter.drawLine(0, baseY, imgW, baseY);
			painter.setPen(QPen(QColor(88, 160, 240, 80), 1, Qt::DotLine));
			painter.drawLine(0, baseY - asc * scale, imgW, baseY - asc * scale);
			painter.drawLine(0, baseY - document.descender * scale, imgW, baseY - document.descender * scale);
		}
	}

	// Pre-check page transparency once per page.
	QVector<bool> pageHasAlpha(document.pages.size(), false);
	for (int p = 0; p < document.pages.size(); ++p) {
		pageHasAlpha[p] = imageHasMeaningfulAlpha(document.pages.at(p).image);
	}

	for (const PositionedGlyph& run : runs) {
		const FontAtlasGlyph& g = document.glyphs.at(run.glyphIndex);
		if (options.drawGuides) {
			const QRect advBox(run.x, run.baselineY - asc * scale, run.advance * scale, lineH * scale);
			painter.setPen(QPen(QColor(130, 145, 168, 70), 1));
			painter.setBrush(Qt::NoBrush);
			painter.drawRect(advBox);
		}
		if (g.hasPixels() && g.pageIndex >= 0 && g.pageIndex < document.pages.size()) {
			const QImage& pageImg = document.pages.at(g.pageIndex).image;
			if (!pageImg.isNull()) {
				const QRect src = g.pixelRect(pageImg.size());
				if (!src.isEmpty()) {
					const QImage tinted = tintGlyphSlice(pageImg.copy(src), run.color, pageHasAlpha[g.pageIndex]);
					const int dx = run.x + g.horizOffset * scale;
					const int dy = run.baselineY - g.top * scale;
					const QRect dst(dx, dy, src.width() * scale, src.height() * scale);
					painter.drawImage(dst, tinted);
					if (options.highlightGlyphCode >= 0 && static_cast<int>(g.code) == options.highlightGlyphCode) {
						painter.setPen(QPen(QColor(232, 132, 26, 235), 2));
						painter.setBrush(Qt::NoBrush);
						painter.drawRect(dst.adjusted(-1, -1, 1, 1));
					}
				}
			} else {
				const int dx = run.x + g.horizOffset * scale;
				const int dy = run.baselineY - g.top * scale;
				painter.fillRect(QRect(dx, dy, std::max(2, g.width * scale), std::max(2, g.height * scale)), QColor(232, 132, 26, 140));
			}
		}
	}

	painter.end();
	return out;
}

QImage renderFontAtlasSpecimen(const FontAtlasDocument& document, int glyphScale)
{
	const int scale = std::clamp(glyphScale, 1, 4);
	FontAtlasRenderOptions sampleOpts;
	sampleOpts.scale = scale;
	sampleOpts.interpretColorCodes = true;
	sampleOpts.drawGuides = true;
	sampleOpts.padding = 16;

	const QString sampleText = QStringLiteral(
		"^7The quick brown fox jumps over the lazy dog\n"
		"^3ABCDEFGHIJKLMNOPQRSTUVWXYZ  ^50123456789\n"
		"^1HEALTH 100   ^2ARMOR 75   ^8AMMO 50   ^7!?.,:;+-*/");
	const QImage textBanner = renderFontAtlasText(document, sampleText, sampleOpts);

	// Compose banner above a thumbnail strip of all atlas pages.
	int pagesW = 0;
	int pagesH = 0;
	const int thumbCap = 256;
	QVector<QImage> thumbs;
	for (const FontAtlasPage& p : document.pages) {
		if (!p.image.isNull()) {
			QImage t = (p.image.width() > thumbCap || p.image.height() > thumbCap)
				? p.image.scaled(thumbCap, thumbCap, Qt::KeepAspectRatio, Qt::SmoothTransformation)
				: p.image;
			thumbs.push_back(t);
			pagesW += t.width() + 12;
			pagesH = std::max(pagesH, t.height());
		}
	}
	if (pagesW > 0) {
		pagesW += 12;
	}

	const int totalW = std::max(textBanner.width(), std::max(320, pagesW));
	const int totalH = textBanner.height() + (pagesH > 0 ? (pagesH + 28) : 0);
	QImage out(totalW, totalH, QImage::Format_ARGB32_Premultiplied);
	out.fill(QColor(22, 24, 28));

	QPainter painter(&out);
	painter.drawImage(0, 0, textBanner);
	if (pagesH > 0) {
		painter.fillRect(QRect(0, textBanner.height(), totalW, 2), QColor(232, 132, 26));
		int x = 12;
		const int y = textBanner.height() + 14;
		for (const QImage& t : thumbs) {
			const QRect box(x, y, t.width(), t.height());
			painter.fillRect(box, QColor(34, 38, 46));
			painter.drawImage(box, t);
			painter.setPen(QPen(QColor(74, 80, 92), 1));
			painter.drawRect(box.adjusted(0, 0, -1, -1));
			x += t.width() + 12;
		}
	}
	painter.end();
	return out;
}

QStringList fontAtlasSummaryLines(const FontAtlasDocument& document)
{
	const QVector<FontAtlasIssue> issues = validateFontAtlas(document);
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioFontAtlas", "Format: %1").arg(fontAtlasFormatDisplayName(document.format));
	lines << QCoreApplication::translate("SlopStudioFontAtlas", "Name: %1 (family: %2)").arg(document.name, document.familyName);
	lines << QCoreApplication::translate("SlopStudioFontAtlas", "Point size: %1 pt (glyphScale %2)").arg(document.pointSize).arg(static_cast<double>(document.glyphScale), 0, 'f', 3);
	lines << QCoreApplication::translate("SlopStudioFontAtlas", "Line metrics: height %1, ascender %2, descender %3")
		.arg(document.lineHeight).arg(document.ascender).arg(document.descender);
	lines << QCoreApplication::translate("SlopStudioFontAtlas", "Glyphs: %1 total (%2 active, %3 visible)")
		.arg(document.glyphs.size()).arg(document.activeGlyphCount()).arg(document.visibleGlyphCount());
	lines << QCoreApplication::translate("SlopStudioFontAtlas", "Atlas pages: %1 (%2)")
		.arg(document.pages.size()).arg(document.atlasImageFormat.toUpper());
	for (int p = 0; p < document.pages.size(); ++p) {
		const FontAtlasPage& page = document.pages.at(p);
		const QString dim = page.image.isNull()
			? QCoreApplication::translate("SlopStudioFontAtlas", "missing")
			: QStringLiteral("%1 x %2 px").arg(page.image.width()).arg(page.image.height());
		lines << QCoreApplication::translate("SlopStudioFontAtlas", "  Page %1: %2 (%3)").arg(p).arg(page.shaderName, dim);
	}
	lines << QCoreApplication::translate("SlopStudioFontAtlas", "Validation: %1 error(s), %2 warning(s)")
		.arg(fontAtlasErrorCount(issues)).arg(fontAtlasWarningCount(issues));
	return lines;
}

QJsonObject fontAtlasSummaryJson(const FontAtlasDocument& document)
{
	const QVector<FontAtlasIssue> issues = validateFontAtlas(document);
	QJsonArray pages;
	for (int p = 0; p < document.pages.size(); ++p) {
		const FontAtlasPage& page = document.pages.at(p);
		pages.append(QJsonObject{
			{QStringLiteral("index"), p},
			{QStringLiteral("shaderName"), page.shaderName},
			{QStringLiteral("loaded"), !page.image.isNull()},
			{QStringLiteral("width"), page.image.width()},
			{QStringLiteral("height"), page.image.height()},
		});
	}
	QJsonArray issueArr;
	for (const FontAtlasIssue& issue : issues) {
		issueArr.append(QJsonObject{
			{QStringLiteral("severity"), issue.severity == FontAtlasIssueSeverity::Error ? QStringLiteral("error")
				: issue.severity == FontAtlasIssueSeverity::Warning ? QStringLiteral("warning") : QStringLiteral("info")},
			{QStringLiteral("code"), issue.code},
			{QStringLiteral("message"), issue.message},
			{QStringLiteral("glyphIndex"), issue.glyphIndex},
			{QStringLiteral("pageIndex"), issue.pageIndex},
		});
	}
	return QJsonObject{
		{QStringLiteral("format"), fontAtlasFormatId(document.format)},
		{QStringLiteral("formatName"), fontAtlasFormatDisplayName(document.format)},
		{QStringLiteral("name"), document.name},
		{QStringLiteral("familyName"), document.familyName},
		{QStringLiteral("pointSize"), document.pointSize},
		{QStringLiteral("glyphScale"), static_cast<double>(document.glyphScale)},
		{QStringLiteral("lineHeight"), document.lineHeight},
		{QStringLiteral("ascender"), document.ascender},
		{QStringLiteral("descender"), document.descender},
		{QStringLiteral("glyphCount"), document.glyphs.size()},
		{QStringLiteral("activeGlyphs"), document.activeGlyphCount()},
		{QStringLiteral("visibleGlyphs"), document.visibleGlyphCount()},
		{QStringLiteral("kerningCount"), document.kernings.size()},
		{QStringLiteral("atlasImageFormat"), document.atlasImageFormat},
		{QStringLiteral("pages"), pages},
		{QStringLiteral("errorCount"), fontAtlasErrorCount(issues)},
		{QStringLiteral("warningCount"), fontAtlasWarningCount(issues)},
		{QStringLiteral("issues"), issueArr},
	};
}

// ---------------------------------------------------------------------------
// Export bundles & Doom 3 3-size font set
// ---------------------------------------------------------------------------

FontAtlasExportBundle exportFontAtlasBundle(const FontAtlasDocument& document, const QString& metricsVirtualPath,
	const IdTechPaletteResolution& palette)
{
	FontAtlasExportBundle bundle;
	FontAtlasDocument doc = document;
	doc.syncPageShaderNames();

	const QString metricsPath = normalizeSlashPath(metricsVirtualPath.isEmpty()
		? (doc.name.isEmpty() ? defaultMetricsPathForFormat(doc.format, doc.familyName, doc.pointSize) : doc.name)
		: metricsVirtualPath);

	QString err;
	if (doc.format == FontAtlasFormat::FixedGrid16x16) {
		if (doc.pages.isEmpty() || doc.pages.first().image.isNull()) {
			bundle.error = QCoreApplication::translate("SlopStudioFontAtlas", "Fixed 16x16 grid export requires a non-empty atlas page image.");
			return bundle;
		}
		const QByteArray imgBytes = encodeAtlasPageBytes(doc.pages.first().image, doc.atlasImageFormat, palette, &bundle.warnings, &err);
		if (imgBytes.isEmpty()) {
			bundle.error = err;
			return bundle;
		}
		bundle.files.push_back({metricsPath, imgBytes, QStringLiteral("atlas-page")});
		bundle.succeeded = true;
		return bundle;
	}

	QByteArray metricsBytes;
	if (doc.format == FontAtlasFormat::Quake3Dat || doc.format == FontAtlasFormat::Doom3Dat) {
		doc.name = metricsPath;
		metricsBytes = encodeQ3FontDatBytes(doc, &err);
	} else if (doc.format == FontAtlasFormat::OpenJkFontDat) {
		metricsBytes = encodeAtlasAsOpenJkFontDat(doc, &err);
	} else if (doc.format == FontAtlasFormat::BmFontText) {
		metricsBytes = encodeBmFontTextBytes(doc, &err);
	}

	if (metricsBytes.isEmpty()) {
		bundle.error = err.isEmpty() ? QCoreApplication::translate("SlopStudioFontAtlas", "Failed to encode font metrics file.") : err;
		return bundle;
	}
	bundle.files.push_back({metricsPath, metricsBytes, QStringLiteral("metrics")});

	for (int p = 0; p < doc.pages.size(); ++p) {
		const FontAtlasPage& page = doc.pages.at(p);
		if (page.image.isNull()) {
			bundle.warnings << QCoreApplication::translate("SlopStudioFontAtlas", "Skipped missing atlas page %1 (%2).").arg(p).arg(page.shaderName);
			continue;
		}
		const QString pagePath = page.shaderName.trimmed().isEmpty()
			? formatPageShaderName(doc.pagePathTemplate, p, doc.pointSize, doc.familyName, doc.atlasImageFormat)
			: normalizeSlashPath(page.shaderName.trimmed());
		const QString pageExt = QFileInfo(pagePath).suffix().isEmpty() ? doc.atlasImageFormat : QFileInfo(pagePath).suffix();
		const QByteArray pageBytes = encodeAtlasPageBytes(page.image, pageExt, palette, &bundle.warnings, &err);
		if (pageBytes.isEmpty()) {
			bundle.error = err;
			return bundle;
		}
		bundle.files.push_back({pagePath, pageBytes, QStringLiteral("atlas-page")});
	}

	bundle.succeeded = true;
	return bundle;
}

FontAtlasExportBundle generateDoom3FontSetBundle(const FontAtlasGenerateOptions& baseOptions,
	const QString& familyFolder, const IdTechPaletteResolution& palette)
{
	FontAtlasExportBundle combined;
	const QString slug = sanitizedFamilySlug(familyFolder.isEmpty() ? baseOptions.familyName : familyFolder);
	const QString ext = atlasSuffixForFormat(baseOptions.atlasImageFormat);

	for (const int pt : {12, 24, 48}) {
		FontAtlasGenerateOptions opts = baseOptions;
		opts.format = FontAtlasFormat::Doom3Dat;
		opts.pointSize = pt;
		opts.allowMultiPage = true;
		// Keep Doom 3 shaderName comfortably under the 31-character limit!
		const QString shortSlug = slug.left(8);
		opts.fontName = QStringLiteral("fonts/%1/fontImage_%2.dat").arg(shortSlug).arg(pt);
		opts.shaderPrefix = QStringLiteral("fonts/%1/fontImage_%p_%s.").arg(shortSlug) + ext;

		QString err;
		const FontAtlasDocument doc = generateFontAtlas(opts, &err);
		if (doc.pages.isEmpty() || !err.isEmpty()) {
			combined.error = QCoreApplication::translate("SlopStudioFontAtlas", "Failed generating Doom 3 %1pt font: %2").arg(pt).arg(err);
			return combined;
		}
		const FontAtlasExportBundle part = exportFontAtlasBundle(doc, opts.fontName, palette);
		if (!part.succeeded) {
			combined.error = part.error;
			return combined;
		}
		combined.warnings << part.warnings;
		for (const FontAtlasOutputFile& f : part.files) {
			combined.files.push_back(f);
		}
	}

	combined.succeeded = true;
	return combined;
}

bool writeFontAtlasBundleToDirectory(const FontAtlasExportBundle& bundle, const QString& outputDirectory,
	bool overwrite, bool dryRun, QStringList* writtenPaths, QString* error)
{
	if (!bundle.succeeded || bundle.files.isEmpty()) {
		if (error) { *error = bundle.error.isEmpty() ? QCoreApplication::translate("SlopStudioFontAtlas", "Export bundle is empty.") : bundle.error; }
		return false;
	}
	const QDir root(outputDirectory);
	QStringList destinations;
	destinations.reserve(bundle.files.size());

	// Preflight all paths before writing anything.
	for (const FontAtlasOutputFile& f : bundle.files) {
		const QString rel = normalizeSlashPath(f.virtualPath);
		if (rel.isEmpty() || rel.contains(QStringLiteral(".."))) {
			if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Unsafe export path: %1").arg(f.virtualPath); }
			return false;
		}
		const QString absPath = root.filePath(rel);
		if (QFileInfo::exists(absPath) && !overwrite) {
			if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Destination already exists (enable overwrite to replace): %1").arg(absPath); }
			return false;
		}
		destinations << absPath;
	}

	if (writtenPaths) {
		*writtenPaths = destinations;
	}
	if (dryRun) {
		return true;
	}

	for (int i = 0; i < bundle.files.size(); ++i) {
		const QString& absPath = destinations.at(i);
		const QFileInfo fi(absPath);
		if (!fi.absoluteDir().exists() && !QDir().mkpath(fi.absolutePath())) {
			if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Unable to create directory %1.").arg(fi.absolutePath()); }
			return false;
		}
		QSaveFile sf(absPath);
		if (!sf.open(QIODevice::WriteOnly) || sf.write(bundle.files.at(i).bytes) != bundle.files.at(i).bytes.size() || !sf.commit()) {
			if (error) { *error = QCoreApplication::translate("SlopStudioFontAtlas", "Unable to write %1: %2").arg(absPath, sf.errorString()); }
			return false;
		}
	}
	return true;
}

} // namespace slopstudio
