#include "cli/font_commands.h"

#include "core/font_atlas.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSaveFile>

#include <algorithm>

namespace slopstudio::cli {
namespace {

QString optVal(const QStringList& args, const QString& name)
{
	for (int i = 0; i < args.size(); ++i) {
		const QString& token = args.at(i);
		if (token == name && i + 1 < args.size()) {
			return args.at(i + 1);
		}
		if (token.startsWith(name + QLatin1Char('='))) {
			return token.mid(name.size() + 1);
		}
	}
	return {};
}

bool flagSet(const QStringList& args, const QString& name)
{
	return args.contains(name);
}

QStringList posArgs(const QStringList& args)
{
	static const QStringList kValueOpts {
		QStringLiteral("--input"), QStringLiteral("--output"), QStringLiteral("--format"),
		QStringLiteral("--family"), QStringLiteral("--ttf"), QStringLiteral("--size"),
		QStringLiteral("--page-size"), QStringLiteral("--padding"), QStringLiteral("--charset"),
		QStringLiteral("--chars"), QStringLiteral("--atlas-format"), QStringLiteral("--shader-prefix"),
		QStringLiteral("--font-name"), QStringLiteral("--channel-mode"), QStringLiteral("--outline"),
		QStringLiteral("--shadow"), QStringLiteral("--preview"), QStringLiteral("--text"),
		QStringLiteral("--scale"), QStringLiteral("--tracking"), QStringLiteral("--settings-file"),
		QStringLiteral("--locale"), QStringLiteral("--catalog-root"), QStringLiteral("--doom3-folder"),
	};
	QStringList out;
	for (int i = 1; i < args.size(); ++i) {
		const QString& token = args.at(i);
		if (token.startsWith(QStringLiteral("--"))) {
			if (!token.contains(QLatin1Char('=')) && kValueOpts.contains(token) && i + 1 < args.size()) {
				++i;
			}
			continue;
		}
		out << token;
	}
	return out;
}

bool saveBytesGuarded(const QString& inputPath, const QString& outputPath, const QByteArray& bytes,
	bool overwrite, bool dryRun, QString* error)
{
	const QFileInfo outInfo(outputPath);
	if (!inputPath.isEmpty()
		&& QFileInfo(inputPath).absoluteFilePath().compare(outInfo.absoluteFilePath(), Qt::CaseInsensitive) == 0) {
		if (error) { *error = QStringLiteral("Output path must be separate from the input file."); }
		return false;
	}
	if (outInfo.exists() && !overwrite) {
		if (error) { *error = QStringLiteral("Destination already exists (pass --overwrite to replace): %1").arg(outputPath); }
		return false;
	}
	if (dryRun) {
		return true;
	}
	if (!outInfo.absoluteDir().exists() && !QDir().mkpath(outInfo.absolutePath())) {
		if (error) { *error = QStringLiteral("Unable to create output directory: %1").arg(outInfo.absolutePath()); }
		return false;
	}
	QSaveFile f(outputPath);
	if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
		if (error) { *error = QStringLiteral("Unable to write %1: %2").arg(outputPath, f.errorString()); }
		return false;
	}
	return true;
}

bool parseCharsetOpt(const QString& raw, FontAtlasCharset* out)
{
	const QString k = raw.trimmed().toLower();
	if (k.isEmpty() || k == QStringLiteral("ascii")) { *out = FontAtlasCharset::AsciiPrintable; return true; }
	if (k == QStringLiteral("latin1") || k == QStringLiteral("latin-1")) { *out = FontAtlasCharset::Latin1; return true; }
	if (k == QStringLiteral("upper") || k == QStringLiteral("upper-digits")) { *out = FontAtlasCharset::UpperAndDigits; return true; }
	if (k == QStringLiteral("custom")) { *out = FontAtlasCharset::Custom; return true; }
	return false;
}

bool parseChannelOpt(const QString& raw, FontAtlasChannelMode* out)
{
	const QString k = raw.trimmed().toLower();
	if (k.isEmpty() || k == QStringLiteral("white-alpha") || k == QStringLiteral("q3")) { *out = FontAtlasChannelMode::WhiteOnTransparent; return true; }
	if (k == QStringLiteral("rgba") || k == QStringLiteral("color") || k == QStringLiteral("colored")) { *out = FontAtlasChannelMode::ColoredOnTransparent; return true; }
	if (k == QStringLiteral("white-black") || k == QStringLiteral("additive")) { *out = FontAtlasChannelMode::WhiteOnBlack; return true; }
	return false;
}

} // namespace

FormatCliResult runFontGenerateCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = posArgs(args);
	const QString outputDir = !optVal(args, QStringLiteral("--output")).isEmpty()
		? optVal(args, QStringLiteral("--output")) : pos.value(2);
	if (outputDir.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset font-generate requires --output <dir-or-.slopfont> (plus optional --ttf <file> or --family <name>, --format q3-dat|doom3-dat|fontdat|grid16|bmfont, --size <pt>, --doom3-set).");
		return res;
	}

	FontAtlasGenerateOptions opts;
	const QString fmtStr = optVal(args, QStringLiteral("--format")).trimmed();
	if (!fmtStr.isEmpty() && fmtStr.compare(QStringLiteral("slopfont"), Qt::CaseInsensitive) != 0) {
		if (!fontAtlasFormatFromId(fmtStr, &opts.format)) {
			res.exitCode = 2;
			res.error = QStringLiteral("Unknown --format '%1'. Expected q3-dat, doom3-dat, fontdat, grid16, bmfont, or slopfont.").arg(fmtStr);
			return res;
		}
	}
	opts.ttfPath = optVal(args, QStringLiteral("--ttf")).trimmed();
	opts.familyName = optVal(args, QStringLiteral("--family")).trimmed();
	opts.fontName = optVal(args, QStringLiteral("--font-name")).trimmed();
	opts.shaderPrefix = optVal(args, QStringLiteral("--shader-prefix")).trimmed();
	const QString atlasFmt = optVal(args, QStringLiteral("--atlas-format")).trimmed();
	if (!atlasFmt.isEmpty()) { opts.atlasImageFormat = atlasFmt; }

	const QString sizeStr = optVal(args, QStringLiteral("--size")).trimmed();
	if (!sizeStr.isEmpty()) {
		bool ok = false;
		const int sz = sizeStr.toInt(&ok);
		if (!ok || sz < 6 || sz > 128) { res.exitCode = 2; res.error = QStringLiteral("--size must be between 6 and 128."); return res; }
		opts.pointSize = sz;
	}
	const QString pgStr = optVal(args, QStringLiteral("--page-size")).trimmed();
	if (!pgStr.isEmpty()) {
		bool ok = false;
		const int sz = pgStr.toInt(&ok);
		if (!ok || sz < 32 || sz > 4096) { res.exitCode = 2; res.error = QStringLiteral("--page-size must be between 32 and 4096."); return res; }
		opts.pageWidth = opts.pageHeight = sz;
	}
	const QString padStr = optVal(args, QStringLiteral("--padding")).trimmed();
	if (!padStr.isEmpty()) {
		bool ok = false;
		const int pad = padStr.toInt(&ok);
		if (!ok || pad < 0 || pad > 32) { res.exitCode = 2; res.error = QStringLiteral("--padding must be between 0 and 32."); return res; }
		opts.padding = pad;
	}
	if (!parseCharsetOpt(optVal(args, QStringLiteral("--charset")), &opts.charset)) {
		res.exitCode = 2;
		res.error = QStringLiteral("Unknown --charset. Expected ascii, latin1, upper-digits, or custom.");
		return res;
	}
	opts.customCharacters = optVal(args, QStringLiteral("--chars"));
	if (!opts.customCharacters.isEmpty()) { opts.charset = FontAtlasCharset::Custom; }
	if (!parseChannelOpt(optVal(args, QStringLiteral("--channel-mode")), &opts.channelMode)) {
		res.exitCode = 2;
		res.error = QStringLiteral("Unknown --channel-mode. Expected white-alpha, rgba, or white-black.");
		return res;
	}
	opts.bold = flagSet(args, QStringLiteral("--bold"));
	opts.italic = flagSet(args, QStringLiteral("--italic"));
	opts.antialiased = !flagSet(args, QStringLiteral("--no-aa"));
	opts.allowMultiPage = !flagSet(args, QStringLiteral("--single-page"));

	const QString outlineStr = optVal(args, QStringLiteral("--outline")).trimmed();
	if (!outlineStr.isEmpty()) {
		const int ow = outlineStr.toInt();
		if (ow > 0) { opts.outlineEnabled = true; opts.outlineWidth = std::clamp(ow, 1, 8); }
	}
	const QString shadowStr = optVal(args, QStringLiteral("--shadow")).trimmed();
	if (!shadowStr.isEmpty()) {
		const QStringList parts = shadowStr.split(QLatin1Char(','));
		opts.shadowEnabled = true;
		opts.shadowOffsetX = parts.value(0).toInt();
		opts.shadowOffsetY = parts.size() > 1 ? parts.value(1).toInt() : opts.shadowOffsetX;
	}

	const bool overwrite = flagSet(args, QStringLiteral("--overwrite"));
	const bool dryRun = flagSet(args, QStringLiteral("--dry-run"));
	const bool doom3Set = flagSet(args, QStringLiteral("--doom3-set"));

	if (doom3Set) {
		const QString folder = optVal(args, QStringLiteral("--doom3-folder")).trimmed();
		const FontAtlasExportBundle bundle = generateDoom3FontSetBundle(opts, folder);
		if (!bundle.succeeded) {
			res.exitCode = 4;
			res.error = bundle.error;
			return res;
		}
		QStringList written;
		if (!writeFontAtlasBundleToDirectory(bundle, outputDir, overwrite, dryRun, &written, &res.error)) {
			res.exitCode = 4;
			return res;
		}
		res.payload.insert(QStringLiteral("mode"), QStringLiteral("doom3-set"));
		res.payload.insert(QStringLiteral("outputDirectory"), QFileInfo(outputDir).absoluteFilePath());
		res.payload.insert(QStringLiteral("dryRun"), dryRun);
		res.payload.insert(QStringLiteral("fileCount"), written.size());
		res.payload.insert(QStringLiteral("files"), QJsonArray::fromStringList(written));
		res.lines << QStringLiteral("%1 Doom 3 12/24/48 pt font set (%2 files) -> %3")
			.arg(dryRun ? QStringLiteral("Would write") : QStringLiteral("Wrote")).arg(written.size()).arg(outputDir);
		return res;
	}

	QString err;
	const FontAtlasDocument doc = generateFontAtlas(opts, &err);
	if (doc.pages.isEmpty() || !err.isEmpty()) {
		res.exitCode = 4;
		res.error = err.isEmpty() ? QStringLiteral("Font atlas generation failed.") : err;
		return res;
	}

	const bool saveProject = isSlopFontPath(outputDir) || fmtStr.compare(QStringLiteral("slopfont"), Qt::CaseInsensitive) == 0;
	QStringList written;
	if (saveProject) {
		const QByteArray bytes = encodeSlopFontProjectBytes(doc, &err);
		if (bytes.isEmpty() || !saveBytesGuarded({}, outputDir, bytes, overwrite, dryRun, &err)) {
			res.exitCode = 4;
			res.error = err;
			return res;
		}
		written << QFileInfo(outputDir).absoluteFilePath();
	} else {
		const FontAtlasExportBundle bundle = exportFontAtlasBundle(doc);
		if (!bundle.succeeded || !writeFontAtlasBundleToDirectory(bundle, outputDir, overwrite, dryRun, &written, &err)) {
			res.exitCode = 4;
			res.error = err.isEmpty() ? bundle.error : err;
			return res;
		}
	}

	const QString previewPath = optVal(args, QStringLiteral("--preview")).trimmed();
	if (!previewPath.isEmpty()) {
		const QImage specimen = renderFontAtlasSpecimen(doc, 2);
		QByteArray png;
		QBuffer buf(&png);
		buf.open(QIODevice::WriteOnly);
		specimen.save(&buf, "PNG");
		if (!saveBytesGuarded({}, previewPath, png, overwrite, dryRun, &err)) {
			res.exitCode = 4;
			res.error = err;
			return res;
		}
		res.payload.insert(QStringLiteral("preview"), QFileInfo(previewPath).absoluteFilePath());
	}

	res.payload.insert(QStringLiteral("font"), fontAtlasSummaryJson(doc));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("files"), QJsonArray::fromStringList(written));
	res.lines = fontAtlasSummaryLines(doc);
	res.lines << QStringLiteral("%1 %2 file(s).").arg(dryRun ? QStringLiteral("Would write") : QStringLiteral("Wrote")).arg(written.size());
	return res;
}

FormatCliResult runFontConvertCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = posArgs(args);
	const QString inputPath = !optVal(args, QStringLiteral("--input")).isEmpty()
		? optVal(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputDir = !optVal(args, QStringLiteral("--output")).isEmpty()
		? optVal(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputDir.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset font-convert requires <input-font> and --output <dir-or-.slopfont>.");
		return res;
	}

	const FontAtlasLoadResult loaded = loadFontAtlasFromDisk(inputPath);
	if (!loaded.loaded) {
		res.exitCode = 4;
		res.error = loaded.error;
		return res;
	}
	FontAtlasDocument doc = loaded.document;

	const QString fmtStr = optVal(args, QStringLiteral("--format")).trimmed();
	const bool toProject = isSlopFontPath(outputDir) || fmtStr.compare(QStringLiteral("slopfont"), Qt::CaseInsensitive) == 0;
	if (!fmtStr.isEmpty() && !toProject) {
		FontAtlasFormat target = doc.format;
		if (!fontAtlasFormatFromId(fmtStr, &target)) {
			res.exitCode = 2;
			res.error = QStringLiteral("Unknown --format '%1'.").arg(fmtStr);
			return res;
		}
		doc.format = target;
		doc.pagePathTemplate = defaultPageTemplateForFormat(target, doc.familyName, doc.atlasImageFormat);
		doc.name = defaultMetricsPathForFormat(target, doc.familyName, doc.pointSize);
	}
	const QString atlasFmt = optVal(args, QStringLiteral("--atlas-format")).trimmed();
	if (!atlasFmt.isEmpty()) {
		doc.atlasImageFormat = atlasFmt;
		doc.pagePathTemplate = defaultPageTemplateForFormat(doc.format, doc.familyName, doc.atlasImageFormat);
	}
	const QString shaderPrefix = optVal(args, QStringLiteral("--shader-prefix")).trimmed();
	if (!shaderPrefix.isEmpty()) { doc.pagePathTemplate = shaderPrefix; }
	for (int p = 0; p < doc.pages.size(); ++p) {
		doc.pages[p].shaderName = formatPageShaderName(doc.pagePathTemplate, p, doc.pointSize, doc.familyName, doc.atlasImageFormat);
	}
	doc.syncPageShaderNames();

	if (flagSet(args, QStringLiteral("--auto-fit"))) {
		const int fitted = autoFitAllGlyphBounds(&doc);
		res.payload.insert(QStringLiteral("autoFittedGlyphs"), fitted);
	}
	const QString trackingStr = optVal(args, QStringLiteral("--tracking")).trimmed();
	if (!trackingStr.isEmpty()) {
		adjustGlobalTracking(&doc, trackingStr.toInt());
	}
	if (flagSet(args, QStringLiteral("--repack")) || !optVal(args, QStringLiteral("--page-size")).isEmpty()) {
		const int sz = optVal(args, QStringLiteral("--page-size")).isEmpty() ? 256 : optVal(args, QStringLiteral("--page-size")).toInt();
		const int pad = optVal(args, QStringLiteral("--padding")).isEmpty() ? 2 : optVal(args, QStringLiteral("--padding")).toInt();
		QString repackErr;
		if (!repackFontAtlas(&doc, sz, sz, pad, !flagSet(args, QStringLiteral("--single-page")), &repackErr)) {
			res.exitCode = 4;
			res.error = repackErr;
			return res;
		}
	}

	const bool overwrite = flagSet(args, QStringLiteral("--overwrite"));
	const bool dryRun = flagSet(args, QStringLiteral("--dry-run"));
	QString err;
	QStringList written;
	if (toProject) {
		const QByteArray bytes = encodeSlopFontProjectBytes(doc, &err);
		if (bytes.isEmpty() || !saveBytesGuarded(inputPath, outputDir, bytes, overwrite, dryRun, &err)) {
			res.exitCode = 4;
			res.error = err;
			return res;
		}
		written << QFileInfo(outputDir).absoluteFilePath();
	} else {
		const FontAtlasExportBundle bundle = exportFontAtlasBundle(doc);
		if (!bundle.succeeded || !writeFontAtlasBundleToDirectory(bundle, outputDir, overwrite, dryRun, &written, &err)) {
			res.exitCode = 4;
			res.error = err.isEmpty() ? bundle.error : err;
			return res;
		}
	}

	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("font"), fontAtlasSummaryJson(doc));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("files"), QJsonArray::fromStringList(written));
	res.lines = fontAtlasSummaryLines(doc);
	res.lines << QStringLiteral("%1 %2 file(s).").arg(dryRun ? QStringLiteral("Would write") : QStringLiteral("Wrote")).arg(written.size());
	return res;
}

FormatCliResult runFontValidateCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = posArgs(args);
	const QString inputPath = !optVal(args, QStringLiteral("--input")).isEmpty()
		? optVal(args, QStringLiteral("--input")) : pos.value(2);
	if (inputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset font-validate requires a font atlas path (.dat, .fontdat, .fnt, or .slopfont).");
		return res;
	}
	const FontAtlasLoadResult loaded = loadFontAtlasFromDisk(inputPath);
	if (!loaded.loaded) {
		res.exitCode = 4;
		res.error = loaded.error;
		return res;
	}
	const QVector<FontAtlasIssue> issues = validateFontAtlas(loaded.document);
	const int errors = fontAtlasErrorCount(issues);
	const int warnings = fontAtlasWarningCount(issues);
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("font"), fontAtlasSummaryJson(loaded.document));
	res.payload.insert(QStringLiteral("valid"), errors == 0);
	res.lines = fontAtlasSummaryLines(loaded.document);
	for (const FontAtlasIssue& i : issues) {
		const QString sev = i.severity == FontAtlasIssueSeverity::Error ? QStringLiteral("ERROR")
			: i.severity == FontAtlasIssueSeverity::Warning ? QStringLiteral("WARNING") : QStringLiteral("INFO");
		res.lines << QStringLiteral("[%1] %2: %3").arg(sev, i.code, i.message);
	}
	if (errors > 0 || (flagSet(args, QStringLiteral("--strict")) && warnings > 0)) {
		res.exitCode = 4;
		res.error = QStringLiteral("Font atlas validation failed with %1 error(s) and %2 warning(s).").arg(errors).arg(warnings);
	}
	return res;
}

FormatCliResult runFontRenderCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = posArgs(args);
	const QString inputPath = !optVal(args, QStringLiteral("--input")).isEmpty()
		? optVal(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optVal(args, QStringLiteral("--output")).isEmpty()
		? optVal(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset font-render requires <input-font> and --output <out.png> (optional --text, --scale, --guides, --no-color-codes).");
		return res;
	}
	const FontAtlasLoadResult loaded = loadFontAtlasFromDisk(inputPath);
	if (!loaded.loaded) {
		res.exitCode = 4;
		res.error = loaded.error;
		return res;
	}

	FontAtlasRenderOptions ropts;
	const QString scaleStr = optVal(args, QStringLiteral("--scale")).trimmed();
	if (!scaleStr.isEmpty()) { ropts.scale = std::clamp(scaleStr.toInt(), 1, 6); }
	ropts.interpretColorCodes = !flagSet(args, QStringLiteral("--no-color-codes"));
	ropts.drawGuides = flagSet(args, QStringLiteral("--guides"));
	const QString text = optVal(args, QStringLiteral("--text"));
	const QImage rendered = renderFontAtlasText(loaded.document, text, ropts);

	QByteArray png;
	QBuffer buf(&png);
	buf.open(QIODevice::WriteOnly);
	rendered.save(&buf, "PNG");

	const bool overwrite = flagSet(args, QStringLiteral("--overwrite"));
	const bool dryRun = flagSet(args, QStringLiteral("--dry-run"));
	if (!saveBytesGuarded(inputPath, outputPath, png, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("width"), rendered.width());
	res.payload.insert(QStringLiteral("height"), rendered.height());
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.lines << QStringLiteral("%1 rendered text preview (%2x%3 px) -> %4")
		.arg(dryRun ? QStringLiteral("Would write") : QStringLiteral("Wrote"))
		.arg(rendered.width()).arg(rendered.height()).arg(outputPath);
	return res;
}

} // namespace slopstudio::cli
