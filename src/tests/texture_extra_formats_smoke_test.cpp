#include "core/asset_tools.h"
#include "core/extra_image.h"
#include "core/idtech_image.h"
#include "core/package_archive.h"
#include "core/package_staging.h"
#include "core/texture_export.h"
#include "core/texture_formats.h"

#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace slopstudio;

namespace {

bool check(bool cond, const char* msg)
{
	if (!cond) {
		std::cerr << "FAIL: " << msg << "\n";
		return false;
	}
	return true;
}

QImage makeTestRgba(int w, int h, bool withAlpha)
{
	QImage img(w, h, QImage::Format_RGBA8888);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const int r = (x * 255) / std::max(1, w - 1);
			const int g = (y * 255) / std::max(1, h - 1);
			const int b = ((x + y) * 127) / std::max(1, w + h - 2);
			const int a = withAlpha ? (((x + y) % 4 == 0) ? 0 : (((x * 3 + y * 5) % 2 == 0) ? 128 : 255)) : 255;
			img.setPixelColor(x, y, QColor(r, g, b, a));
		}
	}
	return img;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	const QImage opaqueImg = makeTestRgba(32, 32, false);
	const QImage alphaImg = makeTestRgba(32, 32, true);
	const IdTechPalette q1Pal = generatedIdTechPalette(QStringLiteral("quake"));

	// 1. QOI lossless round-trip (RGB and RGBA).
	{
		QString err;
		const QByteArray qoiBytes = encodeQoiImage(alphaImg, &err);
		if (!check(!qoiBytes.isEmpty() && err.isEmpty(), "encode QOI RGBA")) { return EXIT_FAILURE; }
		if (!check(detectIdTechImageFormat(QStringLiteral("test.qoi"), qoiBytes) == IdTechImageFormat::Qoi, "detect QOI")) { return EXIT_FAILURE; }
		const IdTechImageDecodeResult dec = decodeIdTechImage(QStringLiteral("test.qoi"), qoiBytes, {});
		if (!check(dec.decoded && dec.image.size() == alphaImg.size(), "decode QOI RGBA")) { return EXIT_FAILURE; }
		const QImage decRgba = dec.image.convertToFormat(QImage::Format_RGBA8888);
		for (int y = 0; y < alphaImg.height(); ++y) {
			for (int x = 0; x < alphaImg.width(); ++x) {
				if (!check(decRgba.pixelColor(x, y) == alphaImg.pixelColor(x, y), "QOI pixel-exact round-trip")) { return EXIT_FAILURE; }
			}
		}
	}

	// 2. Quake .lmp 2D picture encode -> decode round-trip.
	{
		QImage indexed(16, 16, QImage::Format_Indexed8);
		indexed.setColorTable(q1Pal.colors);
		for (int y = 0; y < 16; ++y) {
			for (int x = 0; x < 16; ++x) {
				indexed.setPixel(x, y, (x + y * 16) % 255);
			}
		}
		const QByteArray lmpBytes = encodeQuakeLmp(indexed);
		if (!check(lmpBytes.size() == 8 + 16 * 16, "Quake LMP byte size")) { return EXIT_FAILURE; }
		const IdTechImageDecodeResult dec = decodeIdTechImage(QStringLiteral("gfx/pic.lmp"), lmpBytes, q1Pal);
		if (!check(dec.decoded && dec.width == 16 && dec.height == 16, "decode encoded Quake LMP")) { return EXIT_FAILURE; }
	}

	// 3. Heretic II .m8 and .m32 encode -> decode round-trip.
	{
		const QVector<QImage> mipsRgba = textureRgbaMipChain(opaqueImg);
		TextureExtendedMipFields fields;
		fields.name = QStringLiteral("textures/test");
		const QByteArray m32Bytes = encodeM32(mipsRgba, fields);
		if (!check(!m32Bytes.isEmpty(), "encode Heretic II M32")) { return EXIT_FAILURE; }
		const IdTechImageDecodeResult decM32 = decodeIdTechImage(QStringLiteral("textures/test.m32"), m32Bytes, {});
		if (!check(decM32.decoded && decM32.width == 32 && decM32.height == 32 && decM32.mipLevels.size() >= 4, "decode encoded M32")) {
			return EXIT_FAILURE;
		}

		const QVector<QRgb> pal = buildTexturePalette({opaqueImg}, 256);
		QVector<QImage> mipsIdx;
		for (int m = 0; m < std::min<int>(4, mipsRgba.size()); ++m) {
			QImage idx(mipsRgba[m].size(), QImage::Format_Indexed8);
			idx.setColorTable(pal);
			for (int y = 0; y < idx.height(); ++y) {
				for (int x = 0; x < idx.width(); ++x) {
					idx.setPixel(x, y, (x + y) % pal.size());
				}
			}
			mipsIdx << idx;
		}
		const QByteArray m8Bytes = encodeM8(mipsIdx, pal, fields);
		if (!check(!m8Bytes.isEmpty(), "encode Heretic II M8")) { return EXIT_FAILURE; }
		const IdTechImageDecodeResult decM8 = decodeIdTechImage(QStringLiteral("textures/test.m8"), m8Bytes, {});
		if (!check(decM8.decoded && decM8.width == 32 && decM8.height == 32 && decM8.mipLevels.size() >= 4, "decode encoded M8")) {
			return EXIT_FAILURE;
		}
	}

	// 4. DDS DXT1 (BC1) and DXT5 (BC3) block compression + mipmaps round-trip.
	{
		const QVector<QImage> mipsDxt1 = textureRgbaMipChain(opaqueImg);
		const QByteArray dxt1Bytes = encodeDdsDxt1(mipsDxt1);
		if (!check(dxt1Bytes.startsWith("DDS "), "encode DDS DXT1")) { return EXIT_FAILURE; }
		const IdTechImageDecodeResult dec1 = decodeIdTechImage(QStringLiteral("wall.dds"), dxt1Bytes, {});
		if (!check(dec1.decoded && dec1.width == 32 && dec1.height == 32 && dec1.mipLevels.size() >= 4, "decode DDS DXT1 mips")) {
			return EXIT_FAILURE;
		}

		const QVector<QImage> mipsDxt5 = textureRgbaMipChain(alphaImg);
		const QByteArray dxt5Bytes = encodeDdsDxt5(mipsDxt5);
		if (!check(dxt5Bytes.startsWith("DDS "), "encode DDS DXT5")) { return EXIT_FAILURE; }
		const IdTechImageDecodeResult dec5 = decodeIdTechImage(QStringLiteral("decal.dds"), dxt5Bytes, {});
		if (!check(dec5.decoded && dec5.width == 32 && dec5.height == 32 && dec5.hasTransparency, "decode DDS DXT5 alpha")) {
			return EXIT_FAILURE;
		}
	}

	// 5. TextureExportFormat profiles + batch convertPackageImages across new formats.
	{
		const QVector<TextureExportProfile> profiles = textureExportProfiles();
		for (const QString& id : {QStringLiteral("quake-lmp"), QStringLiteral("heretic2-m8"),
			QStringLiteral("heretic2-m32"), QStringLiteral("dds-dxt1"), QStringLiteral("dds-dxt5"), QStringLiteral("qoi")}) {
			bool found = false;
			for (const auto& p : profiles) { if (p.id == id) { found = true; break; } }
			if (!check(found, "new texture export profile registered")) { return EXIT_FAILURE; }
		}

		QTemporaryDir tmp;
		const QString pngPath = tmp.filePath(QStringLiteral("wall.png"));
		if (!check(opaqueImg.save(pngPath, "PNG"), "save fixture PNG")) { return EXIT_FAILURE; }
		PackageArchive dirArchive;
		QString err;
		if (!check(dirArchive.load(tmp.path(), &err), "open directory package")) { return EXIT_FAILURE; }

		for (const QString& fmt : {QStringLiteral("qoi"), QStringLiteral("dds-dxt1"), QStringLiteral("dds-dxt5"),
			QStringLiteral("heretic2-m32"), QStringLiteral("quake-lmp")}) {
			AssetImageConversionRequest req;
			req.outputDirectory = tmp.filePath(QStringLiteral("out_") + fmt);
			req.virtualPaths = {QStringLiteral("wall.png")};
			req.outputFormat = fmt;
			req.overwriteExisting = true;
			const AssetImageConversionReport rep = convertPackageImages(dirArchive, req);
			if (!check(rep.succeeded() && rep.writtenCount == 1, "convertPackageImages to new profile")) {
				return EXIT_FAILURE;
			}
		}
	}

	return EXIT_SUCCESS;
}
