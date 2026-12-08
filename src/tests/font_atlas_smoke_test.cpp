#include "core/asset_tools.h"
#include "core/font_atlas.h"
#include "core/idtech_image.h"
#include "core/package_archive.h"
#include "core/package_staging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QtEndian>

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace slopstudio;

namespace {

bool check(bool cond, const char* msg)
{
	if (!cond) {
		std::cerr << "FAIL: " << msg << '\n';
		return false;
	}
	return true;
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QGuiApplication app(argc, argv);

	bool ok = true;
	QString err;

	// 1. Generate a 24 pt Quake III Arena font atlas and verify 20,548-byte .dat round-trip.
	{
		FontAtlasGenerateOptions opts;
		opts.format = FontAtlasFormat::Quake3Dat;
		opts.pointSize = 24;
		opts.pageWidth = 256;
		opts.pageHeight = 256;
		opts.padding = 2;
		opts.allowMultiPage = true;
		opts.charset = FontAtlasCharset::AsciiPrintable;
		opts.atlasImageFormat = QStringLiteral("tga");

		const FontAtlasDocument doc = generateFontAtlas(opts, &err);
		ok &= check(err.isEmpty() && !doc.pages.isEmpty() && doc.activeGlyphCount() >= 90, "generate 24pt Q3A atlas");

		const QByteArray datBytes = encodeQ3FontDatBytes(doc, &err);
		ok &= check(datBytes.size() == 20548 && err.isEmpty(), "encode Q3A fontInfo_t .dat (20548 bytes)");
		ok &= check(looksLikeQ3FontDat(datBytes), "looksLikeQ3FontDat recognises encoded .dat");

		const FontAtlasLoadResult parsed = parseQ3FontDatBytes(datBytes, QStringLiteral("fonts/fontImage_24.dat"));
		ok &= check(parsed.loaded && parsed.document.activeGlyphCount() == doc.activeGlyphCount(), "parse Q3A .dat round-trip");
		ok &= check(std::abs(parsed.document.glyphScale - doc.glyphScale) < 1e-4f, "preserve glyphScale on round-trip");

		const int idxA = parsed.document.glyphIndexForCode('A');
		const int origA = doc.glyphIndexForCode('A');
		ok &= check(idxA >= 0 && origA >= 0
			&& parsed.document.glyphs[idxA].width == doc.glyphs[origA].width
			&& parsed.document.glyphs[idxA].xSkip == doc.glyphs[origA].xSkip
			&& std::abs(parsed.document.glyphs[idxA].s - doc.glyphs[origA].s) < 1e-5f,
			"glyph 'A' metrics & UVs match round-trip");
	}

	// 2. Verify QuakeC progs.dat is NEVER misclassified as a Q3A font .dat.
	{
		QByteArray progs(60, '\0');
		qToLittleEndian<qint32>(6, reinterpret_cast<uchar*>(progs.data()));
		ok &= check(!looksLikeQ3FontDat(progs), "60-byte progs.dat rejected by looksLikeQ3FontDat");
		ok &= check(!pathHintsFontAtlasDat(QStringLiteral("progs.dat")), "progs.dat path not hinted as font");
		ok &= check(!pathHintsFontAtlasDat(QStringLiteral("csprogs.dat")), "csprogs.dat path not hinted as font");
		ok &= check(pathHintsFontAtlasDat(QStringLiteral("fonts/fontImage_24.dat")), "fonts/fontImage_24.dat hinted as font");
		QByteArray bogus20k(20548, '\0');
		qToLittleEndian<qint32>(6, reinterpret_cast<uchar*>(bogus20k.data()));
		ok &= check(!looksLikeQ3FontDat(bogus20k), "20548-byte zeroed non-font payload rejected");
	}

	// 3. Multi-page 48 pt Doom 3 font generation + outline & shadow + repack to 512x512 single-page.
	{
		FontAtlasGenerateOptions opts;
		opts.format = FontAtlasFormat::Doom3Dat;
		opts.pointSize = 48;
		opts.pageWidth = 256;
		opts.pageHeight = 256;
		opts.padding = 2;
		opts.allowMultiPage = true;
		opts.outlineEnabled = true;
		opts.outlineWidth = 1;
		opts.shadowEnabled = true;
		opts.shadowOffsetX = 2;
		opts.shadowOffsetY = 2;
		opts.charset = FontAtlasCharset::AsciiPrintable;

		FontAtlasDocument doc = generateFontAtlas(opts, &err);
		ok &= check(err.isEmpty() && doc.pages.size() >= 2, "48pt atlas overflows cleanly across multiple 256x256 pages");

		const QByteArray datBytes = encodeQ3FontDatBytes(doc, &err);
		const FontAtlasLoadResult parsed = parseQ3FontDatBytes(datBytes, QStringLiteral("fonts/hud/fontImage_48.dat"));
		ok &= check(parsed.loaded && parsed.document.pages.size() == doc.pages.size(), "multi-page shaderNames survive .dat round-trip");

		ok &= check(repackFontAtlas(&doc, 512, 512, 2, true, &err) && doc.pages.size() <= 2, "repack 48pt atlas into 512x512 pages");
		const int origAdv = doc.glyphs[doc.glyphIndexForCode('A')].xSkip;
		adjustGlobalTracking(&doc, 3);
		ok &= check(doc.glyphs[doc.glyphIndexForCode('A')].xSkip == origAdv + 3, "adjustGlobalTracking modifies xSkip");
		(void)autoFitAllGlyphBounds(&doc);
	}

	// 4. Doom 3 3-size set (12 / 24 / 48 pt) bundle generation & disk write.
	{
		QTemporaryDir tmp;
		ok &= check(tmp.isValid(), "create temp dir for Doom 3 set");
		FontAtlasGenerateOptions base;
		base.familyName = QStringLiteral("Sans Serif");
		base.pageWidth = 256;
		base.pageHeight = 256;
		base.atlasImageFormat = QStringLiteral("tga");

		const FontAtlasExportBundle d3set = generateDoom3FontSetBundle(base, QStringLiteral("marine"), {});
		ok &= check(d3set.succeeded && d3set.files.size() >= 6, "generate Doom 3 12/24/48 pt bundle");
		bool has12 = false, has24 = false, has48 = false;
		for (const FontAtlasOutputFile& f : d3set.files) {
			if (f.virtualPath.endsWith(QStringLiteral("fontImage_12.dat"))) { has12 = true; }
			if (f.virtualPath.endsWith(QStringLiteral("fontImage_24.dat"))) { has24 = true; }
			if (f.virtualPath.endsWith(QStringLiteral("fontImage_48.dat"))) { has48 = true; }
		}
		ok &= check(has12 && has24 && has48, "Doom 3 bundle includes 12, 24, and 48 pt .dat files");

		QStringList written;
		ok &= check(writeFontAtlasBundleToDirectory(d3set, tmp.path(), true, false, &written, &err), "write Doom 3 bundle to disk");
		const QString dat24 = QDir(tmp.path()).filePath(QStringLiteral("fonts/marine/fontImage_24.dat"));
		const FontAtlasLoadResult diskLoad = loadFontAtlasFromDisk(dat24);
		ok &= check(diskLoad.loaded && !diskLoad.document.pages.isEmpty() && !diskLoad.document.pages.first().image.isNull(),
			"load Doom 3 .dat from disk auto-resolves companion TGA page");
	}

	// 5. OpenJK .fontdat, AngelCode BMFont .fnt (with kerning), .slopfont project, and 16x16 Fixed Grid.
	{
		FontAtlasGenerateOptions opts;
		opts.format = FontAtlasFormat::OpenJkFontDat;
		opts.pointSize = 18;
		opts.pageWidth = 256;
		opts.pageHeight = 256;
		opts.allowMultiPage = false;
		opts.atlasImageFormat = QStringLiteral("png");
		FontAtlasDocument jk = generateFontAtlas(opts, &err);
		ok &= check(err.isEmpty() && jk.pages.size() == 1, "generate OpenJK single-page font");
		const QByteArray jkBytes = encodeAtlasAsOpenJkFontDat(jk, &err);
		ok &= check(jkBytes.size() == 7178 && err.isEmpty(), "encode OpenJK .fontdat (7178 bytes)");
		const FontAtlasLoadResult jkParsed = parseOpenJkFontDatAsAtlas(jkBytes, QStringLiteral("fonts/jk.fontdat"));
		ok &= check(jkParsed.loaded && jkParsed.document.pointSize == 18, "parse OpenJK .fontdat round-trip");

		// BMFont .fnt round-trip with kerning.
		jk.format = FontAtlasFormat::BmFontText;
		jk.kernings.push_back({'A', 'V', -2});
		const QByteArray fntBytes = encodeBmFontTextBytes(jk, &err);
		ok &= check(looksLikeBmFontText(fntBytes) && err.isEmpty(), "encode AngelCode BMFont .fnt");
		const FontAtlasLoadResult fntParsed = parseBmFontTextBytes(fntBytes, QStringLiteral("fonts/test.fnt"));
		ok &= check(fntParsed.loaded && fntParsed.document.kerningAmount('A', 'V') == -2, "parse BMFont .fnt with kerning");

		// .slopfont project lossless round-trip.
		const QByteArray projBytes = encodeSlopFontProjectBytes(jk, &err);
		ok &= check(looksLikeSlopFontProject(projBytes) && err.isEmpty(), "encode .slopfont project");
		const FontAtlasLoadResult projParsed = parseSlopFontProjectBytes(projBytes);
		ok &= check(projParsed.loaded && projParsed.document.pages.size() == 1
			&& !projParsed.document.pages.first().image.isNull()
			&& projParsed.document.kerningAmount('A', 'V') == -2,
			"parse .slopfont preserves embedded PNG pages and kerning");

		// Fixed 16x16 grid (conchars / bigchars).
		FontAtlasGenerateOptions gridOpts;
		gridOpts.format = FontAtlasFormat::FixedGrid16x16;
		gridOpts.pointSize = 12;
		gridOpts.pageWidth = 256;
		gridOpts.pageHeight = 256;
		gridOpts.atlasImageFormat = QStringLiteral("tga");
		const FontAtlasDocument gridDoc = generateFontAtlas(gridOpts, &err);
		ok &= check(err.isEmpty() && gridDoc.pages.size() == 1 && gridDoc.pages.first().size() == QSize(256, 256), "generate 16x16 bigchars grid");
		const FontAtlasDocument reimported = importFixedGrid16x16Atlas(gridDoc.pages.first().image, QStringLiteral("gfx/2d/bigchars.tga"), true);
		ok &= check(reimported.activeGlyphCount() >= 90, "import 16x16 grid with auto-fit bounds");
	}

	// 6. Validation diagnostics: shaderName > 31 chars, UV out-of-range, glyph overlap, non-POT page, zero advance.
	{
		FontAtlasDocument bad;
		bad.format = FontAtlasFormat::Doom3Dat;
		bad.name = QString(70, QLatin1Char('x'));
		FontAtlasPage pg;
		pg.shaderName = QStringLiteral("fonts/extremely_long_folder_name/fontImage_0_24.tga");
		pg.image = QImage(300, 200, QImage::Format_RGBA8888);
		pg.image.fill(Qt::transparent);
		bad.pages.push_back(pg);
		bad.ensureAscii256Table();
		bad.glyphs['A'].setPixelRect(QRect(10, 10, 20, 20), pg.image.size());
		bad.glyphs['A'].xSkip = 0;
		bad.glyphs['B'].setPixelRect(QRect(15, 15, 20, 20), pg.image.size()); // overlaps 'A'
		bad.glyphs['B'].xSkip = 12;
		bad.glyphs['C'].width = 10; bad.glyphs['C'].height = 10; bad.glyphs['C'].xSkip = 10;
		bad.glyphs['C'].s = 0.8f; bad.glyphs['C'].s2 = 0.4f; // inverted UV!

		const QVector<FontAtlasIssue> issues = validateFontAtlas(bad);
		auto hasCode = [&](const QString& code) {
			for (const FontAtlasIssue& i : issues) { if (i.code == code) { return true; } }
			return false;
		};
		ok &= check(hasCode(QStringLiteral("shader-name-too-long")), "validator catches >31-char shaderName");
		ok &= check(hasCode(QStringLiteral("font-name-length")), "validator catches >63-char font name");
		ok &= check(hasCode(QStringLiteral("non-pot-page")), "validator catches non-POT page");
		ok &= check(hasCode(QStringLiteral("glyph-overlap")), "validator catches overlapping glyphs");
		ok &= check(hasCode(QStringLiteral("invalid-uv")), "validator catches inverted UVs");
		ok &= check(hasCode(QStringLiteral("zero-advance")), "validator catches zero xSkip on visible glyph");
	}

	// 7. Live text rendering (with Q3A ^0-^9 colour codes) + PK3 archive preview via decodeIdTechImageFromArchive.
	{
		FontAtlasGenerateOptions opts;
		opts.format = FontAtlasFormat::Quake3Dat;
		opts.pointSize = 24;
		opts.pageWidth = 256;
		opts.pageHeight = 256;
		const FontAtlasDocument doc = generateFontAtlas(opts, &err);

		FontAtlasRenderOptions ropts;
		ropts.scale = 2;
		ropts.interpretColorCodes = true;
		ropts.drawGuides = true;
		ropts.highlightGlyphCode = 'H';
		const QImage rendered = renderFontAtlasText(doc, QStringLiteral("^1HEALTH 100 ^2ARMOR 75"), ropts);
		ok &= check(!rendered.isNull() && rendered.width() > 100 && rendered.height() > 30, "render Q3A coloured text preview");

		const FontAtlasExportBundle bundle = exportFontAtlasBundle(doc);
		ok &= check(bundle.succeeded && bundle.files.size() >= 2, "export Q3A bundle for archive test");

		QTemporaryDir tmp;
		PackageStagingModel staging;
		ok &= check(staging.createEmpty(PackageArchiveFormat::Zip, {}, &err), "create empty PK3 staging");
		for (const FontAtlasOutputFile& f : bundle.files) {
			ok &= check(staging.addBytes(f.bytes, f.virtualPath, &err), "stage font bundle file into PK3");
		}
		PackageWriteRequest req;
		req.destinationPath = tmp.filePath(QStringLiteral("fonts_test.pk3"));
		req.format = PackageArchiveFormat::Zip;
		const PackageWriteReport rep = staging.writeArchive(req);
		ok &= check(rep.succeeded(), "write fonts_test.pk3");

		PackageArchive archive;
		ok &= check(archive.load(req.destinationPath, &err), "open fonts_test.pk3");
		const IdTechImageDecodeResult dec = decodeIdTechImageFromArchive(archive, QStringLiteral("fonts/fontImage_24.dat"), {});
		const bool hasLoadedPage = dec.detailLines.join(QLatin1Char('\n')).contains(QStringLiteral("256 x 256 px"));
		ok &= check(dec.decoded && dec.format == IdTechImageFormat::FontAtlas && !dec.image.isNull() && hasLoadedPage,
			"decodeIdTechImageFromArchive resolves Q3A .dat + companion TGA page");
	}

	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
