// SPDX-License-Identifier: GPL-3.0-only
// FTX/SWL layouts and DDS writer derived from PakFu src/formats/{ftx_image,
// swl_image,image_writer}.cpp, working snapshot 2026-10-05 based on
// revision 13111e4c07513548a29fd7eb74fc9d004c44aa59.
// https://github.com/themuffinator/PakFu/tree/13111e4c07513548a29fd7eb74fc9d004c44aa59/src/formats
#include "core/extra_image.h"

#include "core/cinematic.h"
#include "core/fontdat.h"
#include "core/font_atlas.h"
#include "core/idtech_assets.h"
#include "core/package_archive.h"

#include <QCoreApplication>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cstring>

namespace slopstudio {
namespace {
quint32 u32(const QByteArray& bytes, qsizetype at) { return qFromLittleEndian<quint32>(bytes.constData() + at); }
void put32(QByteArray& bytes, qsizetype at, quint32 n) { qToLittleEndian(n, bytes.data() + at); }
QString message(const char* text) { return QCoreApplication::translate("SlopStudioExtraImage", text); }
bool cancelled(const IdTechImageDecodeContext& context) { return context.isCancelled && context.isCancelled(); }
bool dimensions(quint32 w, quint32 h, qint64 retained, const IdTechImageDecodeContext& context)
{
	return context.maximumDimension > 0 && context.maximumImagePixels > 0 && context.maximumTotalPixels > 0 &&
		w && h && w <= quint32(context.maximumDimension) && h <= quint32(context.maximumDimension) &&
		quint64(w) * h <= quint64(context.maximumImagePixels) && retained + qint64(w) * h <= context.maximumTotalPixels;
}
}

IdTechImageDecodeResult decodeExtraImage(IdTechImageFormat format, const QByteArray& bytes, const IdTechImageDecodeContext& context, const QString& virtualPath)
{
	IdTechImageDecodeResult result;
	result.format = format; result.formatId = idTechImageFormatId(format); result.formatName = idTechImageFormatDisplayName(format);
	const auto fail = [&](const char* reason) {
		result.decoded = false; result.image = {}; result.mipLevels.clear(); result.error = message(reason); return result;
	};
	if (bytes.size() > 64 * 1024 * 1024 || cancelled(context)) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Image import exceeds its byte limit or was cancelled.")); }
	if (format == IdTechImageFormat::Dds) {
		result.image = decodeDdsImage(bytes, context, &result.error);
		if (!result.image.isNull() && bytes.size() >= 128 && u32(bytes, 28) > 1) {
			// The editor edits the base surface and regenerates mips on export.
			result.mipLevels = decodeDdsMipLevels(bytes, context);
			if (result.mipLevels.size() < 2) {
				result.mipLevels.clear();
				result.warnings << message(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "DDS import uses the base mip only; lower mip levels are not retained."));
			}
		}
	} else if (format == IdTechImageFormat::Ftx) {
		if (bytes.size() < 12) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "The FTX header is truncated.")); }
		const auto w = u32(bytes, 0), h = u32(bytes, 4), alpha = u32(bytes, 8);
		if (!dimensions(w, h, 0, context) || alpha > 1 || 12 + quint64(w) * h * 4 != quint64(bytes.size())) {
			return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Invalid FTX dimensions, alpha flag, or pixel payload."));
		}
		QImage image(int(w), int(h), QImage::Format_RGBA8888);
		if (image.isNull()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Unable to allocate image pixels.")); }
		for (int y = 0; y < int(h); ++y) {
			if (cancelled(context)) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Image decoding cancelled.")); }
			auto* row = image.scanLine(y);
			std::memcpy(row, bytes.constData() + 12 + qint64(y) * w * 4, size_t(w) * 4);
			if (!alpha) { for (int x = 0; x < int(w); ++x) { row[x * 4 + 3] = 255; } }
		}
		result.image = image;
	} else if (format == IdTechImageFormat::SinSwl) {
		if (bytes.size() < 1236) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "The SWL header is truncated.")); }
		const auto width = u32(bytes, 64), height = u32(bytes, 68);
		quint64 previousEnd = 1236;
		qint64 retained = 0;
		QVector<QRgb> colors;
		for (int i = 0; i < 256; ++i) {
			const auto* c = reinterpret_cast<const uchar*>(bytes.constData()) + 72 + i * 4;
			colors << qRgba(c[0], c[1], c[2], i == 255 ? 0 : 255);
		}
		for (int mip = 0; mip < 4; ++mip) {
			const auto w = std::max(1u, width >> mip), h = std::max(1u, height >> mip), offset = u32(bytes, 1100 + mip * 4);
			if (!width || !height || !dimensions(w, h, retained, context) || offset < previousEnd || quint64(offset) + quint64(w) * h > quint64(bytes.size())) {
				return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Invalid, overlapping, truncated, or oversized SWL mip levels."));
			}
			previousEnd = quint64(offset) + quint64(w) * h; retained += qint64(w) * h;
			QImage image(int(w), int(h), QImage::Format_Indexed8); image.setColorTable(colors);
			if (image.isNull()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Unable to allocate image pixels.")); }
			for (int y = 0; y < int(h); ++y) {
				if (cancelled(context)) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Image decoding cancelled.")); }
				std::memcpy(image.scanLine(y), bytes.constData() + offset + qint64(y) * w, w);
			}
			result.mipLevels << image;
		}
		result.image = result.mipLevels.first(); result.paletted = true;
		result.paletteId = QStringLiteral("swl-embedded"); result.paletteSourceVirtualPath = QStringLiteral("embedded");
		result.textureName = QString::fromLatin1(bytes.left(64).split('\0').first());
	} else if (format == IdTechImageFormat::Qoi) {
		// QOI (Quite OK Image) v1.0 specification (Dominic Szablewski, public specification).
		if (bytes.size() < 22 || !bytes.startsWith("qoif")) {
			return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "The QOI header is truncated or has an invalid signature."));
		}
		const auto w = qFromBigEndian<quint32>(bytes.constData() + 4);
		const auto h = qFromBigEndian<quint32>(bytes.constData() + 8);
		const quint8 channels = quint8(bytes[12]);
		const quint8 colorspace = quint8(bytes[13]);
		if (!dimensions(w, h, 0, context) || (channels != 3 && channels != 4) || colorspace > 1) {
			return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Invalid QOI dimensions, channel count, or colorspace."));
		}
		QImage image(int(w), int(h), QImage::Format_RGBA8888);
		if (image.isNull()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Unable to allocate image pixels.")); }
		std::array<std::array<quint8, 4>, 64> index{};
		quint8 r = 0, g = 0, b = 0, a = 255;
		int run = 0;
		qsizetype p = 14;
		const qsizetype limit = bytes.size() - 8;
		const auto* data = reinterpret_cast<const uchar*>(bytes.constData());
		for (int y = 0; y < int(h); ++y) {
			if (cancelled(context)) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Image decoding cancelled.")); }
			uchar* row = image.scanLine(y);
			for (int x = 0; x < int(w); ++x) {
				if (run > 0) {
					--run;
				} else if (p < limit) {
					const quint8 b1 = data[p++];
					if (b1 == 0xfe) {
						if (p + 3 > limit) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "The QOI pixel stream is truncated.")); }
						r = data[p++]; g = data[p++]; b = data[p++];
					} else if (b1 == 0xff) {
						if (p + 4 > limit) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "The QOI pixel stream is truncated.")); }
						r = data[p++]; g = data[p++]; b = data[p++]; a = data[p++];
					} else if ((b1 & 0xc0) == 0x00) {
						const auto& px = index[b1 & 0x3f];
						r = px[0]; g = px[1]; b = px[2]; a = px[3];
					} else if ((b1 & 0xc0) == 0x40) {
						r = quint8(r + (((b1 >> 4) & 0x03) - 2));
						g = quint8(g + (((b1 >> 2) & 0x03) - 2));
						b = quint8(b + ((b1 & 0x03) - 2));
					} else if ((b1 & 0xc0) == 0x80) {
						if (p >= limit) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "The QOI pixel stream is truncated.")); }
						const quint8 b2 = data[p++];
						const int dg = int(b1 & 0x3f) - 32;
						r = quint8(r + dg - 8 + ((b2 >> 4) & 0x0f));
						g = quint8(g + dg);
						b = quint8(b + dg - 8 + (b2 & 0x0f));
					} else {
						run = int(b1 & 0x3f);
					}
					const int hash = (int(r) * 3 + int(g) * 5 + int(b) * 7 + int(a) * 11) & 63;
					index[hash] = {r, g, b, a};
				} else {
					return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "The QOI pixel stream ended before all pixels were decoded."));
				}
				row[x * 4 + 0] = r;
				row[x * 4 + 1] = g;
				row[x * 4 + 2] = b;
				row[x * 4 + 3] = channels == 3 ? 255 : a;
			}
		}
		result.image = image;
		result.detailLines << message(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "QOI %1-channel (%2)")).arg(channels).arg(colorspace == 0 ? QStringLiteral("sRGB") : QStringLiteral("linear"));
	} else if (format == IdTechImageFormat::Cin || format == IdTechImageFormat::Roq) {
		const CinematicDecodeResult decoded = decodeCinematicBytes(virtualPath, bytes, 64, context.isCancelled);
		if (!decoded.succeeded || decoded.frames.isEmpty()) {
			result.decoded = false;
			result.error = decoded.error.isEmpty() ? message(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Unable to decode cinematic frames.")) : decoded.error;
			return result;
		}
		const int frameDurationMs = decoded.info.fps > 0.0 ? std::max(1, static_cast<int>(1000.0 / decoded.info.fps + 0.5)) : 33;
		for (int i = 0; i < decoded.frames.size(); ++i) {
			IdTechImageFrame frame;
			frame.image = decoded.frames.at(i);
			frame.durationMs = frameDurationMs;
			frame.label = message(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Frame %1")).arg(i + 1);
			result.frames.push_back(std::move(frame));
		}
		result.image = decoded.frames.first();
		result.detailLines = decoded.info.detailLines;
	} else if (format == IdTechImageFormat::FontDat) {
		const FontDatParseResult parsed = parseFontDatBytes(bytes);
		if (!parsed.parsed) {
			result.decoded = false;
			result.error = parsed.error;
			return result;
		}
		QImage atlas;
		QString atlasPath;
		if (context.archive && !virtualPath.isEmpty()) {
			const QStringList candidates = fontDatAtlasCandidates(virtualPath, &parsed.document);
			for (const QString& candidate : candidates) {
				QByteArray atlasBytes;
				QString readErr;
				if (readIdTechImageEntry(*context.archive, candidate, &atlasBytes, &readErr)) {
					IdTechImageDecodeContext nested = context;
					nested.archive = nullptr;
					const IdTechImageDecodeResult atlasRes = decodeIdTechImage(candidate, atlasBytes, {}, nested);
					if (atlasRes.decoded && !atlasRes.image.isNull()) {
						atlas = atlasRes.image;
						atlasPath = candidate;
						break;
					}
				}
			}
		}
		result.image = renderFontDatPreview(parsed.document, atlas, 2);
		result.detailLines = fontDatSummaryLines(parsed.document, atlasPath, atlas.size());
		if (atlas.isNull()) {
			result.warnings << message(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "No companion font atlas image was found; showing glyph metric boxes."));
		}
	} else if (format == IdTechImageFormat::FontAtlas) {
		const FontAtlasLoadResult loaded = loadFontAtlasBytes(virtualPath, bytes, context.archive);
		if (!loaded.loaded) {
			result.decoded = false;
			result.error = loaded.error;
			return result;
		}
		result.image = renderFontAtlasSpecimen(loaded.document, 2);
		result.detailLines = fontAtlasSummaryLines(loaded.document);
		result.warnings << loaded.warnings;
	} else if (format == IdTechImageFormat::Font) {
		const SfntFontInfo sfnt = inspectSfntFontBytes(bytes);
		if (!sfnt.parsed) {
			result.decoded = false;
			result.error = sfnt.error;
			return result;
		}
		result.image = renderSfntSpecimen(bytes, sfnt);
		result.detailLines = sfnt.detailLines;
	} else if (format == IdTechImageFormat::Endoom) {
		QString plainText;
		result.image = renderEndoomImage(bytes, &plainText);
		if (result.image.isNull()) {
			return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Unable to render ENDOOM VGA screen."));
		}
		result.detailLines << message(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Format: Doom 80x25 16-colour CP437 VGA text screen"));
		for (const QString& line : plainText.split(QLatin1Char('\n'))) {
			if (!line.trimmed().isEmpty()) {
				result.detailLines << line.trimmed();
				if (result.detailLines.size() >= 14) { break; }
			}
		}
	}
	result.decoded = !result.image.isNull(); result.width = result.image.width(); result.height = result.image.height();
	for (int y = 0; result.image.hasAlphaChannel() && !result.hasTransparency && y < result.height; ++y) {
		if (cancelled(context)) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Image decoding cancelled.")); }
		for (int x = 0; x < result.width; ++x) { if (qAlpha(result.image.pixel(x, y)) < 255) { result.hasTransparency = true; break; } }
	}
	return result;
}

QByteArray encodeExtraImage(const QImage& source, bool dds, QString* error, const std::function<bool()>& isCancelled)
{
	if (error) { error->clear(); }
	const auto fail = [&](const char* reason) { if (error) { *error = message(reason); } return QByteArray(); };
	if (source.isNull() || qint64(source.width()) * source.height() > 4 * 1024 * 1024) {
		return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Invalid or oversized image for texture export."));
	}
	if (isCancelled && isCancelled()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Texture export cancelled.")); }
	const auto image = source.convertToFormat(QImage::Format_ARGB32);
	if (image.isNull()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Unable to allocate image pixels.")); }
	QByteArray bytes(dds ? 128 : 12, '\0');
	if (dds) {
		bytes.replace(0, 4, "DDS "); put32(bytes, 4, 124); put32(bytes, 8, 0x100f);
		put32(bytes, 12, image.height()); put32(bytes, 16, image.width()); put32(bytes, 20, image.width() * 4);
		put32(bytes, 76, 32); put32(bytes, 80, 0x41); put32(bytes, 88, 32);
		put32(bytes, 92, 0x00ff0000); put32(bytes, 96, 0x0000ff00); put32(bytes, 100, 0x000000ff); put32(bytes, 104, 0xff000000); put32(bytes, 108, 0x1000);
	} else { put32(bytes, 0, image.width()); put32(bytes, 4, image.height()); put32(bytes, 8, 1); }
	bytes.reserve(bytes.size() + qsizetype(image.width()) * image.height() * 4);
	for (int y = 0; y < image.height(); ++y) {
		if (isCancelled && isCancelled()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Texture export cancelled.")); }
		for (int x = 0; x < image.width(); ++x) {
			const auto color = image.pixel(x, y);
			bytes += char(dds ? qBlue(color) : qRed(color)); bytes += char(qGreen(color));
			bytes += char(dds ? qRed(color) : qBlue(color)); bytes += char(qAlpha(color));
		}
	}
	return bytes;
}

QByteArray encodeQoiImage(const QImage& source, QString* error, const std::function<bool()>& isCancelled)
{
	if (error) { error->clear(); }
	const auto fail = [&](const char* reason) { if (error) { *error = message(reason); } return QByteArray(); };
	if (source.isNull() || qint64(source.width()) * source.height() > 16 * 1024 * 1024) {
		return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Invalid or oversized image for QOI export."));
	}
	if (isCancelled && isCancelled()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Texture export cancelled.")); }
	const QImage image = source.convertToFormat(QImage::Format_RGBA8888);
	if (image.isNull()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Unable to allocate image pixels.")); }
	bool hasAlpha = false;
	for (int y = 0; y < image.height() && !hasAlpha; ++y) {
		const uchar* row = image.constScanLine(y);
		for (int x = 0; x < image.width(); ++x) {
			if (row[x * 4 + 3] != 255) { hasAlpha = true; break; }
		}
	}
	QByteArray bytes;
	bytes.reserve(14 + image.width() * image.height() * (hasAlpha ? 5 : 4) + 8);
	bytes.append("qoif", 4);
	char dim[8];
	qToBigEndian(quint32(image.width()), dim);
	qToBigEndian(quint32(image.height()), dim + 4);
	bytes.append(dim, 8);
	bytes.append(char(hasAlpha ? 4 : 3));
	bytes.append(char(0));

	std::array<std::array<quint8, 4>, 64> index{};
	quint8 pr = 0, pg = 0, pb = 0, pa = 255;
	int run = 0;
	const qint64 totalPixels = qint64(image.width()) * image.height();
	qint64 pixelIndex = 0;
	for (int y = 0; y < image.height(); ++y) {
		if (isCancelled && isCancelled()) { return fail(QT_TRANSLATE_NOOP("SlopStudioExtraImage", "Texture export cancelled.")); }
		const uchar* row = image.constScanLine(y);
		for (int x = 0; x < image.width(); ++x, ++pixelIndex) {
			const quint8 r = row[x * 4 + 0];
			const quint8 g = row[x * 4 + 1];
			const quint8 b = row[x * 4 + 2];
			const quint8 a = hasAlpha ? row[x * 4 + 3] : 255;
			if (r == pr && g == pg && b == pb && a == pa) {
				++run;
				if (run == 62 || pixelIndex + 1 == totalPixels) {
					bytes.append(char(0xc0 | (run - 1)));
					run = 0;
				}
				continue;
			}
			if (run > 0) {
				bytes.append(char(0xc0 | (run - 1)));
				run = 0;
			}
			const int hash = (int(r) * 3 + int(g) * 5 + int(b) * 7 + int(a) * 11) & 63;
			if (index[hash][0] == r && index[hash][1] == g && index[hash][2] == b && index[hash][3] == a) {
				bytes.append(char(hash));
			} else {
				index[hash] = {r, g, b, a};
				if (a == pa) {
					const qint8 vr = qint8(r - pr);
					const qint8 vg = qint8(g - pg);
					const qint8 vb = qint8(b - pb);
					const qint8 vgr = qint8(vr - vg);
					const qint8 vgb = qint8(vb - vg);
					if (vr > -3 && vr < 2 && vg > -3 && vg < 2 && vb > -3 && vb < 2) {
						bytes.append(char(0x40 | ((vr + 2) << 4) | ((vg + 2) << 2) | (vb + 2)));
					} else if (vgr > -9 && vgr < 8 && vg > -33 && vg < 32 && vgb > -9 && vgb < 8) {
						bytes.append(char(0x80 | (vg + 32)));
						bytes.append(char(((vgr + 8) << 4) | (vgb + 8)));
					} else {
						bytes.append(char(0xfe)); bytes.append(char(r)); bytes.append(char(g)); bytes.append(char(b));
					}
				} else {
					bytes.append(char(0xff)); bytes.append(char(r)); bytes.append(char(g)); bytes.append(char(b)); bytes.append(char(a));
				}
			}
			pr = r; pg = g; pb = b; pa = a;
		}
	}
	static constexpr char kEndMarker[8] = {0, 0, 0, 0, 0, 0, 0, 1};
	bytes.append(kEndMarker, 8);
	return bytes;
}
} // namespace slopstudio
