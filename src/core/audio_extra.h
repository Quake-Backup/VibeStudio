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

} // namespace slopstudio
