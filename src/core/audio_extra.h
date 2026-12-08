#pragma once

#include "core/audio_clip.h"

#include <QByteArray>
#include <QString>

namespace slopstudio {

// Doom 3 BFG .idwav (derived from public Doom 3 BFG GPLv3 sound layout as
// documented in PakFu src/formats/idwav_audio.cpp; see docs/CREDITS.md).
struct IdWavInfo {
	qint64 timestamp = 0;
	quint16 formatTag = 0;
	QString codecName;
	int channels = 0;
	int sampleRate = 0;
	int bitsPerSample = 0;
	int playBegin = 0;
	int playLength = 0;
	int bufferCount = 0;
	qint64 dataBytes = 0;
	QByteArray wavBytes;
};

bool looksLikeIdWav(const QByteArray& bytes);
bool decodeIdWavToWav(const QByteArray& bytes, IdWavInfo* info, QString* error = nullptr);
// Encodes an AudioClip as a PCM16 Doom 3 BFG .idwav container.
QByteArray encodeAudioIdWav(const AudioClip& clip, QString* error = nullptr, const AudioWorkControl& control = {});

// Extended RIFF/WAVE codecs beyond linear PCM/IEEE float:
// MS-ADPCM (0x0002), A-law (0x0006), mu-law (0x0007), IMA-ADPCM (0x0011).
bool isExtendedWaveCodecTag(quint16 formatTag);
bool decodeExtendedWaveToClip(const QByteArray& bytes, AudioClipResult* result, const AudioWorkControl& control = {});

// AIFF / AIFC (Audio Interchange File Format) decode and canonical PCM16 encode.
struct AiffInfo {
	bool compressed = false;
	QString compressionType;
	int channels = 0;
	int sampleRate = 0;
	int bitsPerSample = 0;
	qint64 frameCount = 0;
	qint64 soundDataOffset = -1;
	qint64 soundDataBytes = 0;
};

bool looksLikeAiff(const QByteArray& bytes);
bool parseAiffHeader(const QByteArray& bytes, AiffInfo* info, QString* error = nullptr);
AudioClipResult decodeAiffClip(const QByteArray& bytes, const AudioWorkControl& control = {});
QByteArray encodeAudioAiff(const AudioClip& clip, QString* error = nullptr, const AudioWorkControl& control = {});

// Creative Voice (.voc) PCM decode.
struct VocInfo {
	int versionMajor = 0;
	int versionMinor = 0;
	int channels = 0;
	int sampleRate = 0;
	int bitsPerSample = 0;
	qint64 frameCount = 0;
};

bool looksLikeVoc(const QByteArray& bytes);
bool parseVocHeader(const QByteArray& bytes, VocInfo* info, QString* error = nullptr);
AudioClipResult decodeVocClip(const QByteArray& bytes, const AudioWorkControl& control = {});

// Doom DMX format-0 PC speaker lump (DP*) explicit square-wave PCM synthesizer.
bool looksLikeDoomPcSpeaker(const QByteArray& bytes);
AudioClipResult synthesizeDoomPcSpeakerClip(const QByteArray& bytes, int sampleRate = 22050, const AudioWorkControl& control = {});

// Sun / NeXT .au / .snd decode (mu-law, A-law, 8/16/24/32-bit BE PCM, 32/64-bit BE float)
// and canonical 16-bit big-endian PCM encode.
struct SunAuInfo {
	quint32 encoding = 0;
	QString encodingName;
	int channels = 0;
	int sampleRate = 0;
	int bitsPerSample = 0;
	qint64 dataOffset = 0;
	qint64 dataBytes = 0;
	qint64 frameCount = 0;
};
bool looksLikeSunAu(const QByteArray& bytes);
bool parseSunAuHeader(const QByteArray& bytes, SunAuInfo* info, QString* error = nullptr);
AudioClipResult decodeSunAuClip(const QByteArray& bytes, const AudioWorkControl& control = {});
QByteArray encodeAudioSunAu(const AudioClip& clip, QString* error = nullptr, const AudioWorkControl& control = {});

// Tracker module header inspection (ProTracker .mod, ScreamTracker 3 .s3m,
// FastTracker II .xm, Impulse Tracker .it — widely used in idTech source ports).
struct TrackerModuleInfo {
	QString formatId;
	QString formatName;
	QString title;
	int channels = 0;
	int orderCount = 0;
	int patternCount = 0;
	int instrumentCount = 0;
	int initialTempo = 0;
	int initialSpeed = 0;
	QStringList detailLines;
};
bool looksLikeTrackerModule(const QString& virtualPath, const QByteArray& bytes);
bool inspectTrackerModule(const QString& virtualPath, const QByteArray& bytes, TrackerModuleInfo* info, QString* error = nullptr);

} // namespace slopstudio
