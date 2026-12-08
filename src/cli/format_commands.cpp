#include "cli/format_commands.h"

#include "core/asset_tools.h"
#include "core/audio_delivery.h"
#include "core/audio_export.h"
#include "core/audio_extra.h"
#include "core/audio_midi.h"
#include "core/bsp_decompiler.h"
#include "core/cinematic.h"
#include "core/fontdat.h"
#include "core/font_atlas.h"
#include "core/idtech4_proc.h"
#include "core/idtech_extra_images.h"
#include "core/idtech_image.h"
#include "core/level_map.h"
#include "core/level_udmf_convert.h"
#include "core/model_document.h"
#include "core/model_mesh.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QSaveFile>

#include <algorithm>

namespace slopstudio::cli {
namespace {

QString optionValue(const QStringList& args, const QString& name)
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

bool hasFlag(const QStringList& args, const QString& name)
{
	return args.contains(name);
}

QStringList positionalArgs(const QStringList& args)
{
	static const QStringList kValueOpts {
		QStringLiteral("--output"), QStringLiteral("--format"), QStringLiteral("--mode"),
		QStringLiteral("--fps"), QStringLiteral("--audio"), QStringLiteral("--atlas"),
		QStringLiteral("--preview"), QStringLiteral("--map"), QStringLiteral("--map-name"),
		QStringLiteral("--namespace"), QStringLiteral("--max-frames"), QStringLiteral("--prefix"),
		QStringLiteral("--frame"), QStringLiteral("--settings-file"), QStringLiteral("--locale"),
		QStringLiteral("--catalog-root"), QStringLiteral("--input"),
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

bool readAllFileBytes(const QString& path, QByteArray* out, QString* error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) { *error = QStringLiteral("Unable to open %1: %2").arg(path, file.errorString()); }
		return false;
	}
	*out = file.readAll();
	return true;
}

bool writeGuardedFile(const QString& inputPath, const QString& outputPath, const QByteArray& bytes,
	bool overwrite, bool dryRun, QString* error)
{
	const QFileInfo outInfo(outputPath);
	if (!inputPath.isEmpty() && QFileInfo(inputPath).absoluteFilePath().compare(outInfo.absoluteFilePath(), Qt::CaseInsensitive) == 0) {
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
	QSaveFile file(outputPath);
	if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
		if (error) { *error = QStringLiteral("Unable to write %1: %2").arg(outputPath, file.errorString()); }
		return false;
	}
	return true;
}

QJsonObject cinematicInfoJson(const CinematicInfo& info)
{
	QJsonObject obj;
	obj.insert(QStringLiteral("format"), info.format);
	obj.insert(QStringLiteral("width"), info.width);
	obj.insert(QStringLiteral("height"), info.height);
	obj.insert(QStringLiteral("fps"), info.fps);
	obj.insert(QStringLiteral("frameCount"), info.frameCount);
	obj.insert(QStringLiteral("hasAudio"), info.hasAudio);
	obj.insert(QStringLiteral("audioSampleRate"), info.audioSampleRate);
	obj.insert(QStringLiteral("audioChannels"), info.audioChannels);
	obj.insert(QStringLiteral("audioBitsPerSample"), info.audioBitsPerSample);
	obj.insert(QStringLiteral("durationMs"), static_cast<qint64>(info.durationMs));
	return obj;
}

} // namespace

FormatCliResult runCinematicInspectCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	if (inputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset cinematic-inspect requires a .cin or .roq input path.");
		return res;
	}
	QByteArray bytes;
	if (!readAllFileBytes(inputPath, &bytes, &res.error)) {
		res.exitCode = 1;
		return res;
	}
	CinematicInfo info;
	if (!inspectCinematicBytes(inputPath, bytes, &info, nullptr, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("cinematic"), cinematicInfoJson(info));
	res.lines = info.detailLines;
	res.lines << QStringLiteral("Duration: %1 ms").arg(info.durationMs);
	return res;
}

FormatCliResult runCinematicExportCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputDir = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputDir.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset cinematic-export requires <input.cin|roq> and --output <dir>.");
		return res;
	}
	QByteArray bytes;
	if (!readAllFileBytes(inputPath, &bytes, &res.error)) {
		res.exitCode = 1;
		return res;
	}
	CinematicExportOptions opts;
	opts.outputDirectory = outputDir;
	const QString fmt = optionValue(args, QStringLiteral("--format")).trimmed().toLower();
	if (!fmt.isEmpty()) { opts.imageFormat = fmt; }
	const QString prefix = optionValue(args, QStringLiteral("--prefix")).trimmed();
	if (!prefix.isEmpty()) { opts.prefix = prefix; }
	opts.exportAudioWav = !hasFlag(args, QStringLiteral("--no-audio"));
	opts.overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	opts.dryRun = hasFlag(args, QStringLiteral("--dry-run"));
	const QString maxFramesStr = optionValue(args, QStringLiteral("--max-frames")).trimmed();
	if (!maxFramesStr.isEmpty()) {
		bool ok = false;
		const int n = maxFramesStr.toInt(&ok);
		if (!ok || n < 1) { res.exitCode = 2; res.error = QStringLiteral("--max-frames must be a positive integer."); return res; }
		opts.maxFrames = n;
	}
	const CinematicExportReport report = exportCinematicToDirectory(inputPath, bytes, opts);
	if (!report.succeeded) {
		res.exitCode = 4;
		res.error = report.error;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("outputDirectory"), QFileInfo(outputDir).absoluteFilePath());
	res.payload.insert(QStringLiteral("dryRun"), opts.dryRun);
	res.payload.insert(QStringLiteral("cinematic"), cinematicInfoJson(report.info));
	res.payload.insert(QStringLiteral("framesExported"), report.framesExported);
	res.payload.insert(QStringLiteral("audioExported"), report.audioExported);
	res.payload.insert(QStringLiteral("audioPath"), report.audioPath);
	res.payload.insert(QStringLiteral("framePaths"), QJsonArray::fromStringList(report.framePaths));
	res.lines << QStringLiteral("%1 %2 frame(s) to %3").arg(opts.dryRun ? QStringLiteral("Would export") : QStringLiteral("Exported"))
		.arg(report.framesExported).arg(outputDir);
	if (report.audioExported) {
		res.lines << QStringLiteral("Audio WAV: %1").arg(report.audioPath);
	}
	return res;
}

FormatCliResult runCinematicEncodeCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputDir = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputDir.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset cinematic-encode requires <frames-dir> and --output <file.cin|roq>.");
		return res;
	}
	QString fmt = optionValue(args, QStringLiteral("--format")).trimmed().toLower();
	if (fmt.isEmpty()) { fmt = QFileInfo(outputPath).suffix().toLower(); }
	if (fmt != QStringLiteral("cin") && fmt != QStringLiteral("roq")) {
		res.exitCode = 2;
		res.error = QStringLiteral("Cinematic output format must be cin or roq.");
		return res;
	}
	QDir dir(inputDir);
	if (!dir.exists()) {
		res.exitCode = 1;
		res.error = QStringLiteral("Frames directory does not exist: %1").arg(inputDir);
		return res;
	}
	const QStringList files = dir.entryList({QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
		QStringLiteral("*.tga"), QStringLiteral("*.bmp"), QStringLiteral("*.qoi")}, QDir::Files, QDir::Name);
	if (files.isEmpty()) {
		res.exitCode = 4;
		res.error = QStringLiteral("No readable image frames found in %1.").arg(inputDir);
		return res;
	}
	QVector<QImage> frames;
	frames.reserve(files.size());
	for (const QString& fileName : files) {
		const QString fullPath = dir.absoluteFilePath(fileName);
		QByteArray imgBytes;
		if (!readAllFileBytes(fullPath, &imgBytes, &res.error)) { res.exitCode = 1; return res; }
		const IdTechImageDecodeResult dec = decodeIdTechImage(fullPath, imgBytes, {});
		QImage img = dec.decoded ? dec.image : QImage::fromData(imgBytes);
		if (img.isNull()) {
			res.exitCode = 4;
			res.error = QStringLiteral("Unable to decode frame %1.").arg(fileName);
			return res;
		}
		frames.push_back(img);
	}

	AudioClip audioClip;
	const AudioClip* audioPtr = nullptr;
	const QString audioPath = optionValue(args, QStringLiteral("--audio")).trimmed();
	if (!audioPath.isEmpty()) {
		QByteArray audioBytes;
		if (!readAllFileBytes(audioPath, &audioBytes, &res.error)) { res.exitCode = 1; return res; }
		const AudioClipResult decAudio = decodeAudioClip(audioPath, audioBytes);
		if (!decAudio.succeeded()) {
			res.exitCode = 4;
			res.error = QStringLiteral("Unable to decode audio track: %1").arg(decAudio.error);
			return res;
		}
		audioClip = decAudio.clip;
		audioPtr = &audioClip;
	}

	CinematicEncodeOptions opts;
	const QString fpsStr = optionValue(args, QStringLiteral("--fps")).trimmed();
	if (!fpsStr.isEmpty()) {
		bool ok = false;
		const int fps = fpsStr.toInt(&ok);
		if (!ok || fps < 1 || fps > 120) { res.exitCode = 2; res.error = QStringLiteral("--fps must be between 1 and 120."); return res; }
		opts.fps = fps;
	}
	opts.dither = hasFlag(args, QStringLiteral("--dither"));

	const QByteArray encoded = (fmt == QStringLiteral("roq"))
		? encodeRoqCinematic(frames, audioPtr, opts, &res.error)
		: encodeCinCinematic(frames, audioPtr, opts, &res.error);
	if (encoded.isEmpty()) {
		res.exitCode = 4;
		return res;
	}
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));
	if (!writeGuardedFile({}, outputPath, encoded, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("format"), fmt);
	res.payload.insert(QStringLiteral("frameCount"), frames.size());
	res.payload.insert(QStringLiteral("hasAudio"), audioPtr != nullptr);
	res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(encoded.size()));
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 %2 cinematic (%3 frames, %4 bytes) -> %5")
		.arg(dryRun ? QStringLiteral("Would encode") : QStringLiteral("Encoded"), fmt.toUpper())
		.arg(frames.size()).arg(encoded.size()).arg(outputPath);
	return res;
}

FormatCliResult runFontInspectCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	if (inputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset font-inspect requires a .dat (Q3A/Doom 3), .fontdat, .fnt, .slopfont, .fon, .ttf, or .otf file path.");
		return res;
	}
	QByteArray bytes;
	if (!readAllFileBytes(inputPath, &bytes, &res.error)) {
		res.exitCode = 1;
		return res;
	}
	const QString previewPath = optionValue(args, QStringLiteral("--preview")).trimmed();
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));

	if (isSlopFontPath(inputPath) || looksLikeSlopFontProject(bytes)
		|| looksLikeQ3FontDat(bytes)
		|| isBmFontPath(inputPath) || looksLikeBmFontText(bytes)) {
		const FontAtlasLoadResult loaded = loadFontAtlasFromDisk(inputPath);
		if (!loaded.loaded) { res.exitCode = 4; res.error = loaded.error; return res; }
		FontAtlasDocument doc = loaded.document;
		const QString atlasOverride = optionValue(args, QStringLiteral("--atlas")).trimmed();
		if (!atlasOverride.isEmpty()) {
			QByteArray atlasBytes;
			QString err;
			if (readAllFileBytes(atlasOverride, &atlasBytes, &err)) {
				const IdTechImageDecodeResult dec = decodeIdTechImage(atlasOverride, atlasBytes, {});
				const QImage img = dec.decoded ? dec.image : QImage::fromData(atlasBytes);
				if (!img.isNull()) {
					if (doc.pages.isEmpty()) { doc.pages.push_back({atlasOverride, img}); }
					else { doc.pages[0].image = img.convertToFormat(QImage::Format_RGBA8888); }
				}
			}
		}
		res.payload = fontAtlasSummaryJson(doc);
		res.lines = fontAtlasSummaryLines(doc);
		if (!previewPath.isEmpty()) {
			const QImage preview = renderFontAtlasSpecimen(doc, 2);
			QByteArray pngBytes;
			QBuffer buf(&pngBytes);
			buf.open(QIODevice::WriteOnly);
			preview.save(&buf, "PNG");
			if (!writeGuardedFile(inputPath, previewPath, pngBytes, overwrite, dryRun, &res.error)) { res.exitCode = 4; return res; }
			res.payload.insert(QStringLiteral("preview"), QFileInfo(previewPath).absoluteFilePath());
			res.lines << QStringLiteral("Preview image: %1").arg(previewPath);
		}
		return res;
	}

	if (looksLikeZDoomFont(bytes)) {
		const IdTechImageDecodeResult dec = decodeZDoomFont(bytes, {});
		if (!dec.decoded) {
			res.exitCode = 4;
			res.error = dec.error.isEmpty() ? QStringLiteral("Unable to decode ZDoom FON1/FON2 font.") : dec.error;
			return res;
		}
		res.payload.insert(QStringLiteral("format"), dec.formatId);
		res.payload.insert(QStringLiteral("width"), dec.width);
		res.payload.insert(QStringLiteral("height"), dec.height);
		res.lines = dec.detailLines;
		if (!previewPath.isEmpty() && !dec.image.isNull()) {
			QByteArray pngBytes;
			QBuffer buf(&pngBytes);
			buf.open(QIODevice::WriteOnly);
			dec.image.save(&buf, "PNG");
			if (!writeGuardedFile(inputPath, previewPath, pngBytes, overwrite, dryRun, &res.error)) { res.exitCode = 4; return res; }
			res.payload.insert(QStringLiteral("preview"), QFileInfo(previewPath).absoluteFilePath());
			res.lines << QStringLiteral("Preview image: %1").arg(previewPath);
		}
		return res;
	}

	if (isFontDatPath(inputPath) || looksLikeQ3FontInfoBytes(inputPath, bytes)) {
		const FontDatParseResult parsed = parseFontDatBytes(bytes);
		if (!parsed.parsed) { res.exitCode = 4; res.error = parsed.error; return res; }
		QImage atlas;
		QString atlasPath = optionValue(args, QStringLiteral("--atlas")).trimmed();
		if (atlasPath.isEmpty()) {
			for (const QString& cand : fontDatAtlasCandidates(inputPath, &parsed.document)) {
				if (QFileInfo::exists(cand)) { atlasPath = cand; break; }
			}
		}
		if (!atlasPath.isEmpty()) {
			QByteArray atlasBytes;
			QString err;
			if (readAllFileBytes(atlasPath, &atlasBytes, &err)) {
				const IdTechImageDecodeResult dec = decodeIdTechImage(atlasPath, atlasBytes, {});
				atlas = dec.decoded ? dec.image : QImage::fromData(atlasBytes);
			}
		}
		res.payload.insert(QStringLiteral("format"), parsed.document.formatVariant.isEmpty() ? QStringLiteral("fontdat") : parsed.document.formatVariant);
		res.payload.insert(QStringLiteral("glyphCount"), parsed.document.glyphs.size());
		res.payload.insert(QStringLiteral("activeGlyphs"), parsed.document.activeGlyphCount());
		res.payload.insert(QStringLiteral("pointSize"), parsed.document.pointSize);
		res.payload.insert(QStringLiteral("height"), parsed.document.height);
		res.payload.insert(QStringLiteral("ascender"), parsed.document.ascender);
		res.payload.insert(QStringLiteral("descender"), parsed.document.descender);
		res.lines = fontDatSummaryLines(parsed.document, atlasPath, atlas.size());
		if (!previewPath.isEmpty()) {
			const QImage preview = renderFontDatPreview(parsed.document, atlas, 2);
			QByteArray pngBytes;
			QBuffer buf(&pngBytes);
			buf.open(QIODevice::WriteOnly);
			preview.save(&buf, "PNG");
			if (!writeGuardedFile(inputPath, previewPath, pngBytes, overwrite, dryRun, &res.error)) { res.exitCode = 4; return res; }
			res.payload.insert(QStringLiteral("preview"), QFileInfo(previewPath).absoluteFilePath());
			res.lines << QStringLiteral("Preview image: %1").arg(previewPath);
		}
		return res;
	}

	const SfntFontInfo sfnt = inspectSfntFontBytes(bytes);
	if (!sfnt.parsed) {
		res.exitCode = 4;
		res.error = sfnt.error;
		return res;
	}
	res.payload.insert(QStringLiteral("format"), sfnt.formatId);
	res.payload.insert(QStringLiteral("family"), sfnt.family);
	res.payload.insert(QStringLiteral("subfamily"), sfnt.subfamily);
	res.payload.insert(QStringLiteral("fullName"), sfnt.fullName);
	res.payload.insert(QStringLiteral("numTables"), sfnt.numTables);
	res.payload.insert(QStringLiteral("numGlyphs"), sfnt.numGlyphs);
	res.payload.insert(QStringLiteral("unitsPerEm"), sfnt.unitsPerEm);
	res.payload.insert(QStringLiteral("tables"), QJsonArray::fromStringList(sfnt.tableTags));
	res.lines = sfnt.detailLines;
	if (!previewPath.isEmpty()) {
		const QImage preview = renderSfntSpecimen(bytes, sfnt);
		QByteArray pngBytes;
		QBuffer buf(&pngBytes);
		buf.open(QIODevice::WriteOnly);
		preview.save(&buf, "PNG");
		if (!writeGuardedFile(inputPath, previewPath, pngBytes, overwrite, dryRun, &res.error)) { res.exitCode = 4; return res; }
		res.payload.insert(QStringLiteral("preview"), QFileInfo(previewPath).absoluteFilePath());
		res.lines << QStringLiteral("Preview image: %1").arg(previewPath);
	}
	return res;
}

FormatCliResult runAudioConvertCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset audio-convert requires <input> and --output <file>.");
		return res;
	}
	QString fmt = optionValue(args, QStringLiteral("--format")).trimmed().toLower();
	if (fmt.isEmpty()) { fmt = QFileInfo(outputPath).suffix().toLower(); }
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));

	QByteArray bytes;
	if (!readAllFileBytes(inputPath, &bytes, &res.error)) {
		res.exitCode = 1;
		return res;
	}

	QByteArray encoded;
	if (fmt == QStringLiteral("mid") || fmt == QStringLiteral("midi")) {
		if (looksLikeDoomMus(bytes)) {
			encoded = convertDoomMusToMidi(bytes, &res.error);
		} else if (looksLikeRiffMidi(bytes)) {
			encoded = unwrapRiffMidi(bytes);
		} else {
			res.exitCode = 4;
			res.error = QStringLiteral("Converting to MIDI requires a Doom MUS or RIFF MIDI (.rmi) input file.");
			return res;
		}
	} else if (fmt == QStringLiteral("mus")) {
		if (!looksLikeStandardMidi(bytes)) {
			res.exitCode = 4;
			res.error = QStringLiteral("Converting to Doom MUS requires a Standard MIDI (.mid) or RIFF MIDI (.rmi) input file.");
			return res;
		}
		encoded = convertMidiToDoomMus(bytes, &res.error);
	} else {
		AudioClipResult decoded = decodeAudioClip(inputPath, bytes);
		if (!decoded.succeeded() && looksLikeDoomPcSpeaker(bytes)) {
			decoded = synthesizeDoomPcSpeakerClip(bytes);
			if (decoded.succeeded()) {
				res.payload.insert(QStringLiteral("synthesizedPcSpeaker"), true);
			}
		}
		if (!decoded.succeeded()) {
			res.exitCode = 4;
			res.error = decoded.error;
			return res;
		}
		if (fmt == QStringLiteral("wav")) {
			encoded = encodeAudioWav(decoded.clip, AudioWavOptions{}, &res.error);
		} else if (fmt == QStringLiteral("dmx")) {
			AudioDeliveryOptions dmxOpts;
			dmxOpts.preset = AudioDeliveryPreset::Doom;
			const AudioDeliveryResult delivered = renderAudioDelivery(decoded.clip, dmxOpts);
			if (!delivered.succeeded()) {
				res.exitCode = 4;
				res.error = delivered.error;
				return res;
			}
			encoded = delivered.bytes;
		} else if (fmt == QStringLiteral("idwav")) {
			encoded = encodeAudioIdWav(decoded.clip, &res.error);
		} else if (fmt == QStringLiteral("aif") || fmt == QStringLiteral("aiff")) {
			encoded = encodeAudioAiff(decoded.clip, &res.error);
		} else {
			res.exitCode = 2;
			res.error = QStringLiteral("Unsupported output audio format: %1. Use wav, dmx, idwav, aiff, mid, or mus.").arg(fmt);
			return res;
		}
		res.payload.insert(QStringLiteral("sampleRate"), decoded.clip.sampleRate);
		res.payload.insert(QStringLiteral("channels"), decoded.clip.channels);
		res.payload.insert(QStringLiteral("frames"), static_cast<qint64>(decoded.clip.frameCount()));
	}
	if (encoded.isEmpty()) {
		res.exitCode = 4;
		if (res.error.isEmpty()) { res.error = QStringLiteral("Audio encoding produced no output."); }
		return res;
	}
	if (!writeGuardedFile(inputPath, outputPath, encoded, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("format"), fmt);
	res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(encoded.size()));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 %2 (%3 bytes) -> %4")
		.arg(dryRun ? QStringLiteral("Would convert to") : QStringLiteral("Converted to"), fmt.toUpper())
		.arg(encoded.size()).arg(outputPath);
	return res;
}

FormatCliResult runBspDecompileCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("bsp decompile requires <file.bsp> and --output <file.map>.");
		return res;
	}
	BspDecompileOptions opts;
	const QString modeStr = optionValue(args, QStringLiteral("--mode")).trimmed();
	if (!modeStr.isEmpty() && !parseBspDecompileMode(modeStr, &opts.mode)) {
		res.exitCode = 2;
		res.error = QStringLiteral("--mode must be best, geomonly, entities, or hull.");
		return res;
	}
	const BspDecompileResult dec = decompileBspFile(inputPath, opts);
	if (!dec.succeeded) {
		res.exitCode = 4;
		res.error = dec.error;
		return res;
	}
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));
	const QByteArray bytes = dec.mapText.toUtf8();
	if (!writeGuardedFile(inputPath, outputPath, bytes, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("format"), dec.formatId);
	res.payload.insert(QStringLiteral("mode"), bspDecompileModeId(opts.mode));
	res.payload.insert(QStringLiteral("entityCount"), dec.entityCount);
	res.payload.insert(QStringLiteral("brushCount"), dec.brushCount);
	res.payload.insert(QStringLiteral("modelCount"), dec.modelCount);
	res.payload.insert(QStringLiteral("warnings"), QJsonArray::fromStringList(dec.warnings));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 %2 BSP (%3 entities, %4 brushes) -> %5")
		.arg(dryRun ? QStringLiteral("Would decompile") : QStringLiteral("Decompiled"), dec.formatId)
		.arg(dec.entityCount).arg(dec.brushCount).arg(outputPath);
	for (const QString& w : dec.warnings) { res.lines << QStringLiteral("Warning: %1").arg(w); }
	return res;
}

FormatCliResult runProcInspectCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	if (inputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("proc inspect requires a .proc file path.");
		return res;
	}
	const IdTech4ProcDocument doc = parseIdTech4ProcFile(inputPath);
	if (!doc.valid) {
		res.exitCode = 4;
		res.error = doc.error;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("proc"), idTech4ProcJson(doc));
	res.lines = doc.detailLines;
	return res;
}

FormatCliResult runProcExportCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("proc export requires <file.proc> and --output <file.obj>.");
		return res;
	}
	const IdTech4ProcDocument doc = parseIdTech4ProcFile(inputPath);
	if (!doc.valid) {
		res.exitCode = 4;
		res.error = doc.error;
		return res;
	}
	const QString obj = exportIdTech4ProcToObj(doc, &res.error);
	if (obj.isEmpty()) {
		res.exitCode = 4;
		return res;
	}
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));
	const QByteArray bytes = obj.toUtf8();
	if (!writeGuardedFile(inputPath, outputPath, bytes, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("proc"), idTech4ProcJson(doc));
	res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(bytes.size()));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 %2 PROC (%3 models, %4 triangles) -> %5")
		.arg(dryRun ? QStringLiteral("Would export") : QStringLiteral("Exported"), doc.headerToken)
		.arg(doc.models.size()).arg(doc.totalTriangleCount).arg(outputPath);
	return res;
}

FormatCliResult runMapConvertUdmfCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	const QString mapName = !optionValue(args, QStringLiteral("--map")).isEmpty()
		? optionValue(args, QStringLiteral("--map")) : optionValue(args, QStringLiteral("--map-name"));
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("map convert-udmf requires <file.wad> [--map E1M1] and --output <TEXTMAP.txt>.");
		return res;
	}
	LevelMapLoadRequest req;
	req.path = inputPath;
	req.mapName = mapName;
	LevelMapDocument doc;
	if (!loadLevelMap(req, &doc, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	LevelUdmfConvertOptions opts;
	opts.targetNamespace = optionValue(args, QStringLiteral("--namespace")).trimmed();
	const QByteArray udmf = convertDoomMapToUdmfText(doc, opts, &res.error);
	if (udmf.isEmpty()) {
		res.exitCode = 4;
		return res;
	}
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));
	if (!writeGuardedFile(inputPath, outputPath, udmf, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("mapName"), doc.mapName);
	res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(udmf.size()));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 Doom/Hexen map %2 to UDMF TEXTMAP (%3 bytes) -> %4")
		.arg(dryRun ? QStringLiteral("Would convert") : QStringLiteral("Converted"), doc.mapName)
		.arg(udmf.size()).arg(outputPath);
	return res;
}

FormatCliResult runModelConvertCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("model convert requires <input-model> and --output <output-model>.");
		return res;
	}
	QString fmt = optionValue(args, QStringLiteral("--format")).trimmed().toLower();
	if (fmt.isEmpty()) { fmt = QFileInfo(outputPath).suffix().toLower(); }
	const QStringList supported = modelExportFormatIds();
	if (!supported.contains(fmt)) {
		res.exitCode = 2;
		res.error = QStringLiteral("Unsupported output model format: %1. Supported: %2.").arg(fmt, supported.join(QStringLiteral(", ")));
		return res;
	}
	int frame = 0;
	const QString frameStr = optionValue(args, QStringLiteral("--frame")).trimmed();
	if (!frameStr.isEmpty()) {
		bool ok = false;
		frame = frameStr.toInt(&ok);
		if (!ok || frame < 0) { res.exitCode = 2; res.error = QStringLiteral("--frame must be a non-negative integer."); return res; }
	}
	const ModelMesh mesh = decodeModelMeshFile(inputPath);
	if (!mesh.isValid()) {
		res.exitCode = 4;
		res.error = mesh.error.isEmpty() ? QStringLiteral("Unable to decode model %1.").arg(inputPath) : mesh.error;
		return res;
	}
	ModelExportReport report;
	const QByteArray bytes = exportEditableModel(mesh, fmt, frame, &res.error, {}, &report);
	if (bytes.isEmpty()) {
		res.exitCode = 4;
		return res;
	}
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));
	if (!writeGuardedFile(inputPath, outputPath, bytes, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("sourceFormat"), mesh.formatId);
	res.payload.insert(QStringLiteral("targetFormat"), fmt);
	res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(bytes.size()));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 %2 -> %3 (%4 bytes) -> %5")
		.arg(dryRun ? QStringLiteral("Would convert") : QStringLiteral("Converted"), mesh.formatId.toUpper(), fmt.toUpper())
		.arg(bytes.size()).arg(outputPath);
	return res;
}

} // namespace slopstudio::cli
