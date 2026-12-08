#include "core/cinematic.h"
#include "core/idtech_image.h"

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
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

QVector<QImage> makeAnimatedFrames(int w, int h, int count)
{
	QVector<QImage> frames;
	for (int f = 0; f < count; ++f) {
		QImage img(w, h, QImage::Format_RGBA8888);
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				const int r = ((x + f * 12) * 255) / std::max(1, w);
				const int g = ((y + f * 8) * 255) / std::max(1, h);
				const int b = (f * 70 + 40) & 0xFF;
				img.setPixelColor(x, y, QColor(r & 0xFF, g & 0xFF, b, 255));
			}
		}
		frames.push_back(img);
	}
	return frames;
}

AudioClip makeTone(int sampleRate, int channels, int frameCount)
{
	AudioClip clip;
	clip.sampleRate = sampleRate;
	clip.channels = channels;
	clip.samples.resize(frameCount * channels);
	for (int i = 0; i < frameCount; ++i) {
		const float s = 0.4f * std::sin(2.0f * 3.14159265f * 330.0f * static_cast<float>(i) / static_cast<float>(sampleRate));
		for (int c = 0; c < channels; ++c) {
			clip.samples[i * channels + c] = (c == 0) ? s : -s;
		}
	}
	return clip;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir tmp;
	if (!check(tmp.isValid(), "create temp dir")) { return EXIT_FAILURE; }

	const QVector<QImage> frames = makeAnimatedFrames(32, 32, 3);

	// 1. Quake II .cin encode -> inspect -> decode -> inline preview -> export frames + WAV.
	{
		const AudioClip audio = makeTone(22050, 1, 4725); // ~3 frames at 14 fps
		QString err;
		const QByteArray cin = encodeCinCinematic(frames, &audio, CinematicEncodeOptions{}, &err);
		if (!check(!cin.isEmpty() && err.isEmpty(), "encode Quake II CIN")) { return EXIT_FAILURE; }
		if (!check(looksLikeCinCinematic(QStringLiteral("video/intro.cin"), cin), "detect CIN")) { return EXIT_FAILURE; }

		CinematicInfo info;
		QImage first;
		if (!check(inspectCinematicBytes(QStringLiteral("video/intro.cin"), cin, &info, &first, &err), "inspect CIN")) {
			return EXIT_FAILURE;
		}
		if (!check(info.width == 32 && info.height == 32 && info.frameCount == 3 && !first.isNull(), "CIN metadata and first frame")) {
			return EXIT_FAILURE;
		}

		const CinematicDecodeResult dec = decodeCinematicBytes(QStringLiteral("video/intro.cin"), cin);
		if (!check(dec.succeeded && dec.frames.size() == 3 && dec.audio.frameCount() > 0, "decode CIN frames and audio")) {
			return EXIT_FAILURE;
		}

		// Inline multi-frame preview via decodeIdTechImage.
		const IdTechImageDecodeResult preview = decodeIdTechImage(QStringLiteral("video/intro.cin"), cin, {});
		if (!check(preview.decoded && preview.frames.size() == 3, "decodeIdTechImage CIN animated frames")) {
			return EXIT_FAILURE;
		}

		CinematicExportOptions expOpts;
		expOpts.outputDirectory = tmp.filePath(QStringLiteral("cin_out"));
		expOpts.imageFormat = QStringLiteral("png");
		expOpts.overwrite = true;
		const CinematicExportReport rep = exportCinematicToDirectory(QStringLiteral("video/intro.cin"), cin, expOpts);
		if (!check(rep.succeeded && rep.framesExported == 3 && rep.audioExported && QFileInfo::exists(rep.audioPath), "export CIN PNG+WAV")) {
			return EXIT_FAILURE;
		}
	}

	// 2. idTech .roq encode -> inspect -> decode -> inline preview -> export QOI + WAV.
	{
		const AudioClip audio = makeTone(22050, 2, 2205); // ~3 frames at 30 fps
		CinematicEncodeOptions encOpts;
		encOpts.fps = 30;
		QString err;
		const QByteArray roq = encodeRoqCinematic(frames, &audio, encOpts, &err);
		if (!check(!roq.isEmpty() && err.isEmpty(), "encode id ROQ")) { return EXIT_FAILURE; }
		if (!check(looksLikeRoqCinematic(roq), "detect ROQ")) { return EXIT_FAILURE; }

		CinematicInfo info;
		QImage first;
		if (!check(inspectCinematicBytes(QStringLiteral("video/logo.roq"), roq, &info, &first, &err), "inspect ROQ")) {
			return EXIT_FAILURE;
		}
		if (!check(info.width == 32 && info.height == 32 && info.frameCount == 3 && !first.isNull(), "ROQ metadata and first frame")) {
			return EXIT_FAILURE;
		}

		const CinematicDecodeResult dec = decodeCinematicBytes(QStringLiteral("video/logo.roq"), roq);
		if (!check(dec.succeeded && dec.frames.size() == 3 && dec.audio.frameCount() > 0, "decode ROQ frames and audio")) {
			return EXIT_FAILURE;
		}

		const IdTechImageDecodeResult preview = decodeIdTechImage(QStringLiteral("video/logo.roq"), roq, {});
		if (!check(preview.decoded && preview.frames.size() == 3, "decodeIdTechImage ROQ animated frames")) {
			return EXIT_FAILURE;
		}

		CinematicExportOptions expOpts;
		expOpts.outputDirectory = tmp.filePath(QStringLiteral("roq_out"));
		expOpts.imageFormat = QStringLiteral("qoi");
		expOpts.overwrite = true;
		const CinematicExportReport rep = exportCinematicToDirectory(QStringLiteral("video/logo.roq"), roq, expOpts);
		if (!check(rep.succeeded && rep.framesExported == 3 && rep.audioExported && QFileInfo::exists(rep.audioPath), "export ROQ QOI+WAV")) {
			return EXIT_FAILURE;
		}
	}

	return EXIT_SUCCESS;
}
