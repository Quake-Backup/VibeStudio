#include "cli/format_commands.h"

#include "core/asset_tools.h"
#include "core/audio_delivery.h"
#include "core/audio_export.h"
#include "core/audio_extra.h"
#include "core/audio_midi.h"
#include "core/bsp_decompiler.h"
#include "core/bsp_tools.h"
#include "core/cinematic.h"
#include "core/fontdat.h"
#include "core/font_atlas.h"
#include "core/idtech4_proc.h"
#include "core/idtech_extra_images.h"
#include "core/idtech_image.h"
#include "core/idtech_round3_images.h"
#include "core/level_map.h"
#include "core/level_udmf_convert.h"
#include "core/model_document.h"
#include "core/model_mesh.h"
#include "core/package_staging.h"
#include "core/texture_export.h"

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
		QStringLiteral("--extract"), QStringLiteral("--replace"), QStringLiteral("--palette"),
		QStringLiteral("--name"),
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
		} else if (looksLikeXmi(bytes)) {
			encoded = convertXmiToMidi(bytes, &res.error);
		} else if (looksLikeRiffMidi(bytes)) {
			encoded = unwrapRiffMidi(bytes);
		} else {
			res.exitCode = 4;
			res.error = QStringLiteral("Converting to MIDI requires a Doom MUS, Miles XMI (.xmi), or RIFF MIDI (.rmi) input file.");
			return res;
		}
	} else if (fmt == QStringLiteral("mus")) {
		if (looksLikeXmi(bytes)) {
			const QByteArray midi = convertXmiToMidi(bytes, &res.error);
			if (midi.isEmpty()) { res.exitCode = 4; return res; }
			encoded = convertMidiToDoomMus(midi, &res.error);
		} else if (looksLikeStandardMidi(bytes)) {
			encoded = convertMidiToDoomMus(bytes, &res.error);
		} else {
			res.exitCode = 4;
			res.error = QStringLiteral("Converting to Doom MUS requires a Standard MIDI (.mid), RIFF MIDI (.rmi), or Miles XMI (.xmi) input file.");
			return res;
		}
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
		} else if (fmt == QStringLiteral("au") || fmt == QStringLiteral("snd")) {
			encoded = encodeAudioSunAu(decoded.clip, &res.error);
		} else {
			res.exitCode = 2;
			res.error = QStringLiteral("Unsupported output audio format: %1. Use wav, dmx, idwav, aiff, au, mid, or mus.").arg(fmt);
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

FormatCliResult runPaletteConvertCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("asset palette-convert requires <input-palette> and --output <file>.");
		return res;
	}
	QByteArray bytes;
	if (!readAllFileBytes(inputPath, &bytes, &res.error)) {
		res.exitCode = 1;
		return res;
	}

	QVector<QRgb> colors;
	QString srcFmt;
	if (!parseExternalPaletteBytes(inputPath, bytes, &colors, &srcFmt)) {
		IdTechPalette pal;
		if (!parseIdTechPaletteBytes(bytes, QFileInfo(inputPath).baseName(), &pal)) {
			res.exitCode = 4;
			res.error = QStringLiteral("Input is not a recognised 256-colour palette (JASC-PAL, RIFF PAL, GIMP GPL, Adobe ACT, or raw 768-byte LMP/PLAYPAL).");
			return res;
		}
		colors = pal.colors;
		srcFmt = QStringLiteral("raw-768");
	}

	QString fmt = optionValue(args, QStringLiteral("--format")).trimmed().toLower();
	if (fmt.isEmpty()) {
		const QString ext = QFileInfo(outputPath).suffix().toLower();
		if (ext == QStringLiteral("pal")) { fmt = QStringLiteral("jasc"); }
		else if (ext == QStringLiteral("gpl")) { fmt = QStringLiteral("gpl"); }
		else if (ext == QStringLiteral("act")) { fmt = QStringLiteral("act"); }
		else if (ext == QStringLiteral("lmp") || ext == QStringLiteral("raw")) { fmt = QStringLiteral("raw"); }
		else if (ext == QStringLiteral("png")) { fmt = QStringLiteral("png"); }
		else { fmt = QStringLiteral("jasc"); }
	}
	const QString palName = optionValue(args, QStringLiteral("--name")).trimmed().isEmpty()
		? QFileInfo(inputPath).completeBaseName() : optionValue(args, QStringLiteral("--name")).trimmed();

	QByteArray outBytes;
	if (fmt == QStringLiteral("jasc") || fmt == QStringLiteral("pal")) {
		outBytes = encodeJascPalette(colors);
	} else if (fmt == QStringLiteral("riff")) {
		outBytes = encodeRiffPalette(colors);
	} else if (fmt == QStringLiteral("gpl")) {
		outBytes = encodeGimpPalette(colors, palName);
	} else if (fmt == QStringLiteral("act")) {
		outBytes = encodeActPalette(colors);
	} else if (fmt == QStringLiteral("raw") || fmt == QStringLiteral("lmp") || fmt == QStringLiteral("playpal")) {
		outBytes = encodeRaw768Palette(colors);
	} else if (fmt == QStringLiteral("png")) {
		const IdTechImageDecodeResult swatch = decodeExternalPaletteImage(inputPath, encodeRaw768Palette(colors), {});
		QBuffer buf(&outBytes);
		buf.open(QIODevice::WriteOnly);
		swatch.image.save(&buf, "PNG");
	} else {
		res.exitCode = 2;
		res.error = QStringLiteral("Unsupported palette format: %1. Use jasc, riff, gpl, act, raw, lmp, playpal, or png.").arg(fmt);
		return res;
	}

	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));
	if (!writeGuardedFile(inputPath, outputPath, outBytes, overwrite, dryRun, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("sourceFormat"), srcFmt);
	res.payload.insert(QStringLiteral("targetFormat"), fmt);
	res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(outBytes.size()));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 palette (%2 -> %3, %4 bytes) -> %5")
		.arg(dryRun ? QStringLiteral("Would convert") : QStringLiteral("Converted"), srcFmt, fmt)
		.arg(outBytes.size()).arg(outputPath);
	return res;
}

FormatCliResult runBspEntitiesCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	if (inputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("bsp entities requires <file.bsp> [--extract <out.ent>] [--replace <in.ent> --output <out.bsp>].");
		return res;
	}
	QByteArray bspBytes;
	if (!readAllFileBytes(inputPath, &bspBytes, &res.error)) {
		res.exitCode = 1;
		return res;
	}

	const QString extractPath = optionValue(args, QStringLiteral("--extract")).trimmed();
	const QString replacePath = optionValue(args, QStringLiteral("--replace")).trimmed();
	const QString outputPath = optionValue(args, QStringLiteral("--output")).trimmed();
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));

	if (!replacePath.isEmpty()) {
		if (outputPath.isEmpty()) {
			res.exitCode = 2;
			res.error = QStringLiteral("bsp entities --replace requires --output <patched.bsp>.");
			return res;
		}
		QByteArray entBytes;
		if (!readAllFileBytes(replacePath, &entBytes, &res.error)) {
			res.exitCode = 1;
			return res;
		}
		QByteArray patched;
		if (!patchBspEntities(bspBytes, QString::fromUtf8(entBytes), &patched, &res.error)) {
			res.exitCode = 4;
			return res;
		}
		if (!writeGuardedFile(inputPath, outputPath, patched, overwrite, dryRun, &res.error)) {
			res.exitCode = 4;
			return res;
		}
		res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
		res.payload.insert(QStringLiteral("entitiesSource"), QFileInfo(replacePath).absoluteFilePath());
		res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
		res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(patched.size()));
		res.payload.insert(QStringLiteral("dryRun"), dryRun);
		res.payload.insert(QStringLiteral("written"), !dryRun);
		res.lines << QStringLiteral("%1 BSP entities lump (%2 bytes) -> %3")
			.arg(dryRun ? QStringLiteral("Would patch") : QStringLiteral("Patched"))
			.arg(patched.size()).arg(outputPath);
		return res;
	}

	QString entitiesText;
	if (!extractBspEntities(bspBytes, &entitiesText, &res.error)) {
		res.exitCode = 4;
		return res;
	}
	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("entityBytes"), static_cast<qint64>(entitiesText.toUtf8().size()));
	if (!extractPath.isEmpty()) {
		const QByteArray raw = entitiesText.toUtf8();
		if (!writeGuardedFile(inputPath, extractPath, raw, overwrite, dryRun, &res.error)) {
			res.exitCode = 4;
			return res;
		}
		res.payload.insert(QStringLiteral("output"), QFileInfo(extractPath).absoluteFilePath());
		res.payload.insert(QStringLiteral("dryRun"), dryRun);
		res.payload.insert(QStringLiteral("written"), !dryRun);
		res.lines << QStringLiteral("%1 BSP entities (%2 bytes) -> %3")
			.arg(dryRun ? QStringLiteral("Would extract") : QStringLiteral("Extracted"))
			.arg(raw.size()).arg(extractPath);
	} else {
		res.payload.insert(QStringLiteral("entitiesText"), entitiesText);
		res.lines << entitiesText;
	}
	return res;
}

FormatCliResult runBspExtractTexturesCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("bsp extract-textures requires <file.bsp> and --output <dir-or-wad>.");
		return res;
	}
	QByteArray bspBytes;
	if (!readAllFileBytes(inputPath, &bspBytes, &res.error)) {
		res.exitCode = 1;
		return res;
	}
	const QString palId = optionValue(args, QStringLiteral("--palette")).trimmed().isEmpty()
		? QStringLiteral("quake") : optionValue(args, QStringLiteral("--palette")).trimmed();
	const IdTechPalette palette = generatedIdTechPalette(palId);

	QVector<BspExtractedTexture> textures;
	if (!extractBspEmbeddedTextures(bspBytes, palette, &textures, &res.error)) {
		res.exitCode = 4;
		return res;
	}

	QString fmt = optionValue(args, QStringLiteral("--format")).trimmed().toLower();
	if (fmt.isEmpty()) {
		const QString ext = QFileInfo(outputPath).suffix().toLower();
		if (ext == QStringLiteral("wad2")) { fmt = QStringLiteral("wad2"); }
		else if (ext == QStringLiteral("wad3") || ext == QStringLiteral("wad")) { fmt = QStringLiteral("wad2"); }
		else { fmt = QStringLiteral("png"); }
	}
	const bool overwrite = hasFlag(args, QStringLiteral("--overwrite"));
	const bool dryRun = hasFlag(args, QStringLiteral("--dry-run"));

	if (fmt == QStringLiteral("wad2") || fmt == QStringLiteral("wad3")) {
		PackageStagingModel staging;
		const QString magic = (fmt == QStringLiteral("wad3")) ? QStringLiteral("WAD3") : QStringLiteral("WAD2");
		if (!staging.createEmpty(PackageArchiveFormat::Wad, magic, &res.error)) {
			res.exitCode = 4;
			return res;
		}
		int packed = 0;
		for (const BspExtractedTexture& tex : textures) {
			if (tex.isExternalReference || tex.rawMiptexBytes.isEmpty()) { continue; }
			if (!staging.addBytes(tex.rawMiptexBytes, tex.name, &res.error, PackageStageConflictResolution::ReplaceExisting)) {
				res.exitCode = 4;
				return res;
			}
			++packed;
		}
		if (packed == 0) {
			res.exitCode = 4;
			res.error = QStringLiteral("The BSP contains no embedded miptex pixel payloads to pack.");
			return res;
		}
		PackageWriteRequest req;
		req.destinationPath = outputPath;
		req.format = PackageArchiveFormat::Wad;
		req.allowOverwrite = overwrite;
		req.dryRun = dryRun;
		const PackageWriteReport report = staging.writeArchive(req);
		if (!report.succeeded()) {
			res.exitCode = 4;
			res.error = !report.blockedMessages.isEmpty() ? report.blockedMessages.join(QStringLiteral("; "))
				: report.warnings.join(QStringLiteral("; "));
			return res;
		}
		res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
		res.payload.insert(QStringLiteral("output"), QFileInfo(outputPath).absoluteFilePath());
		res.payload.insert(QStringLiteral("format"), fmt);
		res.payload.insert(QStringLiteral("extractedCount"), packed);
		res.payload.insert(QStringLiteral("dryRun"), dryRun);
		res.payload.insert(QStringLiteral("written"), !dryRun);
		res.lines << QStringLiteral("%1 %2 embedded miptex lump(s) into %3 -> %4")
			.arg(dryRun ? QStringLiteral("Would pack") : QStringLiteral("Packed"))
			.arg(packed).arg(magic, outputPath);
		return res;
	}

	if (fmt != QStringLiteral("png") && fmt != QStringLiteral("tga")) {
		res.exitCode = 2;
		res.error = QStringLiteral("Unsupported extract-textures format: %1. Use png, tga, wad2, or wad3.").arg(fmt);
		return res;
	}

	QStringList writtenFiles;
	int externalRefs = 0;
	QDir outDir(outputPath);
	for (int i = 0; i < textures.size(); ++i) {
		const BspExtractedTexture& tex = textures.at(i);
		if (tex.isExternalReference || tex.image.isNull()) {
			++externalRefs;
			continue;
		}
		QString safeName = tex.name;
		safeName.replace(QLatin1Char('*'), QStringLiteral("_star_"));
		safeName.replace(QLatin1Char('/'), QLatin1Char('_'));
		safeName.replace(QLatin1Char('\\'), QLatin1Char('_'));
		safeName.replace(QLatin1Char(':'), QLatin1Char('_'));
		if (safeName.isEmpty()) { safeName = QStringLiteral("tex_%1").arg(i); }
		const QString dest = outDir.filePath(safeName + QLatin1Char('.') + fmt);
		QByteArray imgBytes;
		if (fmt == QStringLiteral("tga")) {
			TextureExportOptions topts;
			topts.format = TextureExportFormat::Targa;
			const TextureExportResult tres = encodeTextureExport(tex.image, topts);
			if (!tres.succeeded) { res.exitCode = 4; res.error = tres.error; return res; }
			imgBytes = tres.bytes;
		} else {
			QBuffer buf(&imgBytes);
			buf.open(QIODevice::WriteOnly);
			tex.image.save(&buf, "PNG");
		}
		if (!writeGuardedFile(inputPath, dest, imgBytes, overwrite, dryRun, &res.error)) {
			res.exitCode = 4;
			return res;
		}
		writtenFiles << dest;
	}

	res.payload.insert(QStringLiteral("input"), QFileInfo(inputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("outputDirectory"), QFileInfo(outputPath).absoluteFilePath());
	res.payload.insert(QStringLiteral("format"), fmt);
	res.payload.insert(QStringLiteral("extractedCount"), int(writtenFiles.size()));
	res.payload.insert(QStringLiteral("externalReferences"), externalRefs);
	res.payload.insert(QStringLiteral("files"), QJsonArray::fromStringList(writtenFiles));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 %2 embedded texture(s) (%3 external ref(s)) -> %4")
		.arg(dryRun ? QStringLiteral("Would extract") : QStringLiteral("Extracted"))
		.arg(writtenFiles.size()).arg(externalRefs).arg(outputPath);
	return res;
}

FormatCliResult runCmExportCli(const QStringList& args)
{
	FormatCliResult res;
	const QStringList pos = positionalArgs(args);
	const QString inputPath = !optionValue(args, QStringLiteral("--input")).isEmpty()
		? optionValue(args, QStringLiteral("--input")) : pos.value(2);
	const QString outputPath = !optionValue(args, QStringLiteral("--output")).isEmpty()
		? optionValue(args, QStringLiteral("--output")) : pos.value(3);
	if (inputPath.isEmpty() || outputPath.isEmpty()) {
		res.exitCode = 2;
		res.error = QStringLiteral("cm export requires <file.cm> and --output <file.obj>.");
		return res;
	}
	const IdTech4CmDocument doc = parseIdTech4CmFile(inputPath);
	if (!doc.valid) {
		res.exitCode = 4;
		res.error = doc.error;
		return res;
	}
	const QString obj = exportIdTech4CmToObj(doc, &res.error);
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
	res.payload.insert(QStringLiteral("cm"), idTech4CmJson(doc));
	res.payload.insert(QStringLiteral("bytes"), static_cast<qint64>(bytes.size()));
	res.payload.insert(QStringLiteral("dryRun"), dryRun);
	res.payload.insert(QStringLiteral("written"), !dryRun);
	res.lines << QStringLiteral("%1 idTech4 CM %2 (%3 model(s), %4 triangle(s)) -> %5")
		.arg(dryRun ? QStringLiteral("Would export") : QStringLiteral("Exported"), doc.version)
		.arg(doc.models.size()).arg(doc.totalTriangleCount).arg(outputPath);
	return res;
}

} // namespace slopstudio::cli
