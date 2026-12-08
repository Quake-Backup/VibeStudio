#pragma once

#include "core/audio_clip.h"

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace slopstudio {

// Quake II (.cin) and idTech3/4 (.roq) cinematic codecs: inspection, bounded
// decoding, frame/WAV export, and authoring encoders.
// Formats derived from id Software Quake II / Quake III Arena GPL sources and
// PakFu src/formats/{cin,roq}_cinematic.cpp; see docs/CREDITS.md.
struct CinematicInfo {
	QString format; // "cin" or "roq"
	int width = 0;
	int height = 0;
	double fps = 0.0;
	int frameCount = 0;
	bool hasAudio = false;
	int audioSampleRate = 0;
	int audioChannels = 0;
	int audioBitsPerSample = 0;
	qint64 durationMs = 0;
	QStringList detailLines;
};

struct CinematicDecodeResult {
	bool succeeded = false;
	CinematicInfo info;
	QVector<QImage> frames;
	AudioClip audio;
	QString error;
};

struct CinematicEncodeOptions {
	int fps = 30;            // ROQ fps (CIN is fixed at 14 fps)
	bool dither = false;     // CIN palette quantization dithering
};

struct CinematicExportOptions {
	QString outputDirectory;
	QString imageFormat = QStringLiteral("png"); // png, jpg, tga, qoi
	QString prefix = QStringLiteral("frame");
	bool exportAudioWav = true;
	bool overwrite = false;
	bool dryRun = false;
	int maxFrames = 4096;
};

struct CinematicExportReport {
	bool succeeded = false;
	CinematicInfo info;
	int framesExported = 0;
	bool audioExported = false;
	QString audioPath;
	QStringList framePaths;
	QString error;
};

bool looksLikeRoqCinematic(const QByteArray& bytes);
bool looksLikeCinCinematic(const QString& virtualPath, const QByteArray& bytes);

// Fast inspection + optional first frame decode (bounded for preview surfaces).
bool inspectCinematicBytes(const QString& virtualPath, const QByteArray& bytes, CinematicInfo* info,
	QImage* firstFrame = nullptr, QString* error = nullptr, const std::function<bool()>& isCancelled = {});

// Full decode (bounded by maxFrames).
CinematicDecodeResult decodeCinematicBytes(const QString& virtualPath, const QByteArray& bytes,
	int maxFrames = 4096, const std::function<bool()>& isCancelled = {});

// Authoring encoders.
QByteArray encodeCinCinematic(const QVector<QImage>& frames, const AudioClip* audio = nullptr,
	const CinematicEncodeOptions& options = {}, QString* error = nullptr, const std::function<bool()>& isCancelled = {});
QByteArray encodeRoqCinematic(const QVector<QImage>& frames, const AudioClip* audio = nullptr,
	const CinematicEncodeOptions& options = {}, QString* error = nullptr, const std::function<bool()>& isCancelled = {});

// Export decoded cinematic frames + optional WAV audio to a directory.
CinematicExportReport exportCinematicToDirectory(const QString& virtualPath, const QByteArray& bytes,
	const CinematicExportOptions& options, const std::function<bool()>& isCancelled = {});

} // namespace slopstudio
