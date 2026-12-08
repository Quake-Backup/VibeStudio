// SPDX-License-Identifier: GPL-3.0-only
// IDWAV layout reference: Doom 3 BFG GPLv3 sound container as read in PakFu
// src/formats/idwav_audio.cpp (revision 13111e4c07513548a29fd7eb74fc9d004c44aa59).
// https://github.com/themuffinator/PakFu/blob/13111e4c07513548a29fd7eb74fc9d004c44aa59/src/formats/idwav_audio.cpp
// MS-ADPCM, IMA-ADPCM, G.711 A-law/mu-law, AIFF, and Creative VOC codecs are
// implemented from their respective public format specifications; see docs/CREDITS.md.
#include "core/audio_extra.h"

#include <QCoreApplication>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace slopstudio {
namespace {

constexpr quint32 kIdWavMagic = 0x6d7a7274u; // "mzrt" (BE)
constexpr quint16 kWaveTagPcm = 0x0001u;
constexpr quint16 kWaveTagMsAdpcm = 0x0002u;
constexpr quint16 kWaveTagAlaw = 0x0006u;
constexpr quint16 kWaveTagMulaw = 0x0007u;
constexpr quint16 kWaveTagImaAdpcm = 0x0011u;
constexpr quint16 kWaveTagXma2 = 0x0166u;
constexpr quint16 kWaveTagExtensible = 0xfffeu;
constexpr quint16 kIdWavExtensibleTag = 0xffffu;

bool spanFits(const QByteArray& bytes, qint64 offset, qint64 length)
{
	return offset >= 0 && length >= 0 && offset <= bytes.size() && length <= bytes.size() - offset;
}

bool readU8(const QByteArray& bytes, qint64* offset, quint8* out)
{
	if (!spanFits(bytes, *offset, 1)) { return false; }
	*out = static_cast<quint8>(bytes.at(qsizetype(*offset)));
	*offset += 1;
	return true;
}

bool readLe16(const QByteArray& bytes, qint64* offset, quint16* out)
{
	if (!spanFits(bytes, *offset, 2)) { return false; }
	*out = qFromLittleEndian<quint16>(bytes.constData() + *offset);
	*offset += 2;
	return true;
}

bool readLe32(const QByteArray& bytes, qint64* offset, quint32* out)
{
	if (!spanFits(bytes, *offset, 4)) { return false; }
	*out = qFromLittleEndian<quint32>(bytes.constData() + *offset);
	*offset += 4;
	return true;
}

bool readBe16(const QByteArray& bytes, qint64* offset, quint16* out)
{
	if (!spanFits(bytes, *offset, 2)) { return false; }
	*out = qFromBigEndian<quint16>(bytes.constData() + *offset);
	*offset += 2;
	return true;
}

bool readBe32(const QByteArray& bytes, qint64* offset, quint32* out)
{
	if (!spanFits(bytes, *offset, 4)) { return false; }
	*out = qFromBigEndian<quint32>(bytes.constData() + *offset);
	*offset += 4;
	return true;
}

bool readBe64(const QByteArray& bytes, qint64* offset, quint64* out)
{
	if (!spanFits(bytes, *offset, 8)) { return false; }
	*out = qFromBigEndian<quint64>(bytes.constData() + *offset);
	*offset += 8;
	return true;
}

void appendLe16(QByteArray& out, quint16 value)
{
	char buf[2]; qToLittleEndian(value, buf); out.append(buf, 2);
}

void appendLe32(QByteArray& out, quint32 value)
{
	char buf[4]; qToLittleEndian(value, buf); out.append(buf, 4);
}

void appendBe16(QByteArray& out, quint16 value)
{
	char buf[2]; qToBigEndian(value, buf); out.append(buf, 2);
}

void appendBe32(QByteArray& out, quint32 value)
{
	char buf[4]; qToBigEndian(value, buf); out.append(buf, 4);
}

void appendBe64(QByteArray& out, quint64 value)
{
	char buf[8]; qToBigEndian(value, buf); out.append(buf, 8);
}

void appendRiffChunk(QByteArray& out, const char id[4], const QByteArray& payload)
{
	out.append(id, 4);
	appendLe32(out, quint32(payload.size()));
	out.append(payload);
	if (payload.size() & 1) { out.append('\0'); }
}

QString idWavCodecName(quint16 tag)
{
	switch (tag) {
	case kWaveTagPcm: return QStringLiteral("PCM");
	case kWaveTagMsAdpcm: return QStringLiteral("MS ADPCM");
	case kWaveTagXma2: return QStringLiteral("XMA2");
	case kWaveTagExtensible:
	case kIdWavExtensibleTag: return QStringLiteral("WAVE_FORMAT_EXTENSIBLE");
	default: return QStringLiteral("0x%1").arg(tag, 4, 16, QLatin1Char('0'));
	}
}

// IEEE 754 80-bit extended floating point (big-endian) used by AIFF COMM sampleRate.
double decodeIeee80(const uchar bytes[10])
{
	const bool neg = (bytes[0] & 0x80u) != 0;
	const int exponent = ((int(bytes[0] & 0x7fu) << 8) | int(bytes[1])) - 16383;
	quint64 mantissa = 0;
	for (int i = 0; i < 8; ++i) {
		mantissa = (mantissa << 8) | bytes[2 + i];
	}
	if (exponent == -16383 && mantissa == 0) { return 0.0; }
	if (exponent == 16384) { return 0.0; }
	const double value = std::ldexp(double(mantissa), exponent - 63);
	return neg ? -value : value;
}

void encodeIeee80(double value, uchar out[10])
{
	std::memset(out, 0, 10);
	if (value <= 0.0 || !std::isfinite(value)) { return; }
	int exponent = 0;
	double norm = std::frexp(value, &exponent);
	const quint16 biased = quint16(std::clamp(exponent + 16382, 0, 32766));
	const quint64 mantissa = quint64(std::ldexp(norm, 64));
	out[0] = uchar((biased >> 8) & 0x7fu);
	out[1] = uchar(biased & 0xffu);
	for (int i = 0; i < 8; ++i) {
		out[2 + i] = uchar((mantissa >> (56 - i * 8)) & 0xffu);
	}
}

float decodeAlawSample(quint8 byte)
{
	byte ^= 0x55u;
	int t = (byte & 0x0fu) << 4;
	const int seg = (byte & 0x70u) >> 4;
	if (seg == 0) {
		t += 8;
	} else if (seg == 1) {
		t += 0x108;
	} else {
		t += 0x108;
		t <<= (seg - 1);
	}
	const int sample = (byte & 0x80u) ? t : -t;
	return float(sample) / 32768.0f;
}

float decodeMulawSample(quint8 byte)
{
	byte = quint8(~byte);
	int t = ((byte & 0x0fu) << 3) + 0x84;
	t <<= ((byte & 0x70u) >> 4);
	const int sample = (byte & 0x80u) ? (0x84 - t) : (t - 0x84);
	return float(sample) / 32768.0f;
}

constexpr int kMsAdpcmAdaptTable[16] = {
	230, 230, 230, 230, 307, 409, 512, 614,
	768, 614, 512, 409, 307, 230, 230, 230
};
constexpr int kMsAdpcmDefaultCoeff1[7] = {256, 512, 0, 192, 240, 460, 392};
constexpr int kMsAdpcmDefaultCoeff2[7] = {0, -256, 0, 64, 0, -208, -232};

constexpr int kImaIndexTable[16] = {
	-1, -1, -1, -1, 2, 4, 6, 8,
	-1, -1, -1, -1, 2, 4, 6, 8
};
constexpr int kImaStepTable[89] = {
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
	50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
	337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
	2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
	15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

qint16 decodeImaNibble(int nibble, int& predictor, int& stepIndex)
{
	const int step = kImaStepTable[std::clamp(stepIndex, 0, 88)];
	int diff = step >> 3;
	if (nibble & 1) { diff += step >> 2; }
	if (nibble & 2) { diff += step >> 1; }
	if (nibble & 4) { diff += step; }
	if (nibble & 8) { predictor -= diff; } else { predictor += diff; }
	predictor = std::clamp(predictor, -32768, 32767);
	stepIndex = std::clamp(stepIndex + kImaIndexTable[nibble & 0x0f], 0, 88);
	return qint16(predictor);
}

} // namespace

bool looksLikeIdWav(const QByteArray& bytes)
{
	return bytes.size() >= 4 && qFromBigEndian<quint32>(bytes.constData()) == kIdWavMagic;
}

bool decodeIdWavToWav(const QByteArray& bytes, IdWavInfo* info, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return false; };
	if (!looksLikeIdWav(bytes)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Not a valid Doom 3 BFG .idwav file."));
	}
	IdWavInfo out;
	qint64 offset = 4;
	quint64 ts = 0;
	quint8 loaded = 0;
	quint32 playBegin = 0, playLength = 0;
	if (!readBe64(bytes, &offset, &ts) || !readU8(bytes, &offset, &loaded)
		|| !readBe32(bytes, &offset, &playBegin) || !readBe32(bytes, &offset, &playLength)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav header is truncated."));
	}
	Q_UNUSED(loaded);
	out.timestamp = qint64(ts);
	out.playBegin = qint32(playBegin);
	out.playLength = qint32(playLength);

	quint16 formatTag = 0, channels = 0, blockAlign = 0, bitsPerSample = 0;
	quint32 sampleRate = 0, avgBytesPerSec = 0;
	if (!readLe16(bytes, &offset, &formatTag) || !readLe16(bytes, &offset, &channels)
		|| !readLe32(bytes, &offset, &sampleRate) || !readLe32(bytes, &offset, &avgBytesPerSec)
		|| !readLe16(bytes, &offset, &blockAlign) || !readLe16(bytes, &offset, &bitsPerSample)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav wave format header is truncated."));
	}
	if (channels == 0 || channels > 8 || sampleRate == 0 || sampleRate > 384000 || blockAlign == 0) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav wave format parameters are invalid."));
	}
	out.formatTag = formatTag;
	out.codecName = idWavCodecName(formatTag);
	out.channels = channels;
	out.sampleRate = int(sampleRate);
	out.bitsPerSample = bitsPerSample;

	QByteArray extraData;
	quint16 extraSize = 0;
	if (formatTag != kWaveTagPcm) {
		if (!readLe16(bytes, &offset, &extraSize) || !spanFits(bytes, offset, extraSize)) {
			return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav extra format data is truncated."));
		}
		extraData = bytes.mid(qsizetype(offset), extraSize);
		offset += extraSize;
	}

	quint32 ampSize = 0;
	if (!readBe32(bytes, &offset, &ampSize) || ampSize > 64u * 1024u * 1024u || !spanFits(bytes, offset, ampSize)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav amplitude section is truncated or invalid."));
	}
	offset += ampSize;

	quint32 totalBufSize = 0, bufferCount = 0;
	if (!readBe32(bytes, &offset, &totalBufSize) || !readBe32(bytes, &offset, &bufferCount) || bufferCount > (1u << 20)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav buffer table is truncated or invalid."));
	}
	out.bufferCount = int(bufferCount);
	QByteArray audioData;
	audioData.reserve(qsizetype(std::min<quint32>(totalBufSize, 64u * 1024u * 1024u)));
	for (quint32 i = 0; i < bufferCount; ++i) {
		quint32 numSamples = 0, bufSize = 0;
		if (!readBe32(bytes, &offset, &numSamples) || !readBe32(bytes, &offset, &bufSize)
			|| !spanFits(bytes, offset, bufSize) || audioData.size() + qint64(bufSize) > AudioInputByteLimit) {
			return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav buffer %1 is truncated or exceeds safety limits.").arg(i));
		}
		Q_UNUSED(numSamples);
		if (bufSize > 0) {
			audioData.append(bytes.constData() + offset, qsizetype(bufSize));
		}
		offset += bufSize;
	}
	out.dataBytes = audioData.size();
	if (audioData.isEmpty()) {
		if (info) { *info = out; }
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .idwav file contains no audio payload."));
	}
	if (formatTag == kWaveTagXma2) {
		if (info) { *info = out; }
		return fail(QCoreApplication::translate("SlopStudioAudio", "Doom 3 BFG XMA2 .idwav audio is console-compressed and cannot be decoded directly."));
	}
	if (formatTag != kWaveTagPcm && formatTag != kWaveTagMsAdpcm && formatTag != kWaveTagExtensible && formatTag != kIdWavExtensibleTag) {
		if (info) { *info = out; }
		return fail(QCoreApplication::translate("SlopStudioAudio", "Unsupported .idwav codec %1.").arg(out.codecName));
	}
	// Map Doom 3 BFG's 0xFFFF extensible tag to standard RIFF WAVE_FORMAT_EXTENSIBLE (0xFFFE).
	const quint16 wavTag = (formatTag == kIdWavExtensibleTag) ? kWaveTagExtensible : formatTag;
	QByteArray fmtPayload;
	appendLe16(fmtPayload, wavTag);
	appendLe16(fmtPayload, channels);
	appendLe32(fmtPayload, sampleRate);
	appendLe32(fmtPayload, avgBytesPerSec);
	appendLe16(fmtPayload, blockAlign);
	appendLe16(fmtPayload, bitsPerSample);
	if (wavTag != kWaveTagPcm) {
		appendLe16(fmtPayload, extraSize);
		fmtPayload.append(extraData);
	}
	QByteArray wav;
	wav.reserve(12 + 8 + fmtPayload.size() + 8 + audioData.size() + 4);
	wav.append("RIFF", 4);
	appendLe32(wav, 0);
	wav.append("WAVE", 4);
	appendRiffChunk(wav, "fmt ", fmtPayload);
	appendRiffChunk(wav, "data", audioData);
	qToLittleEndian<quint32>(quint32(wav.size() - 8), wav.data() + 4);
	// Doom 3 BFG MS-ADPCM .idwav: decode MS-ADPCM blocks directly to canonical PCM16 WAV
	// so playback, waveform editing, and conversion work seamlessly on all platforms.
	if (wavTag == kWaveTagMsAdpcm) {
		AudioClipResult decoded;
		if (decodeExtendedWaveToClip(wav, &decoded) && decoded.succeeded()) {
			QString encErr;
			const QByteArray pcmWav = encodeAudioWav(decoded.clip, &encErr);
			if (!pcmWav.isEmpty()) {
				out.wavBytes = pcmWav;
				if (info) { *info = std::move(out); }
				return true;
			}
		}
	}
	out.wavBytes = std::move(wav);
	if (info) { *info = std::move(out); }
	return true;
}

QByteArray encodeAudioIdWav(const AudioClip& clip, QString* error, const AudioWorkControl& control)
{
	if (error) { error->clear(); }
	const QString clipError = validateAudioClip(clip);
	if (!clipError.isEmpty()) {
		if (error) { *error = clipError; }
		return {};
	}
	const qint64 frames = clip.frameCount();
	const qint64 pcmBytes = frames * clip.channels * 2;
	if (pcmBytes <= 0 || pcmBytes > AudioInputByteLimit) {
		if (error) { *error = QCoreApplication::translate("SlopStudioAudio", "The audio clip exceeds the .idwav size limit."); }
		return {};
	}
	QByteArray bytes;
	bytes.reserve(qsizetype(64 + pcmBytes));
	appendBe32(bytes, kIdWavMagic);
	appendBe64(bytes, 0); // timestamp
	bytes.append(char(1)); // loaded flag
	appendBe32(bytes, 0); // playBegin
	appendBe32(bytes, quint32(frames)); // playLength
	// Little-endian WAVEFORMATEX (PCM16)
	const quint16 blockAlign = quint16(clip.channels * 2);
	appendLe16(bytes, kWaveTagPcm);
	appendLe16(bytes, quint16(clip.channels));
	appendLe32(bytes, quint32(clip.sampleRate));
	appendLe32(bytes, quint32(clip.sampleRate) * blockAlign);
	appendLe16(bytes, blockAlign);
	appendLe16(bytes, 16);
	// Amplitude section (0 bytes)
	appendBe32(bytes, 0);
	// Single buffer
	appendBe32(bytes, quint32(pcmBytes));
	appendBe32(bytes, 1u);
	appendBe32(bytes, quint32(frames));
	appendBe32(bytes, quint32(pcmBytes));
	for (qsizetype i = 0; i < clip.samples.size(); ++i) {
		if ((i & 8191) == 0 && control.cancelled && control.cancelled()) {
			if (error) { *error = QCoreApplication::translate("SlopStudioAudio", "Audio export cancelled."); }
			return {};
		}
		const float clamped = std::clamp(clip.samples.at(i), -1.0f, 1.0f);
		const int quantized = int(std::lround(clamped * 32767.0f));
		appendLe16(bytes, quint16(qint16(std::clamp(quantized, -32768, 32767))));
	}
	return bytes;
}

bool isExtendedWaveCodecTag(quint16 formatTag)
{
	return formatTag == kWaveTagMsAdpcm || formatTag == kWaveTagAlaw
		|| formatTag == kWaveTagMulaw || formatTag == kWaveTagImaAdpcm;
}

bool decodeExtendedWaveToClip(const QByteArray& bytes, AudioClipResult* result, const AudioWorkControl& control)
{
	if (!result || bytes.size() < 44 || !bytes.startsWith("RIFF") || bytes.mid(8, 4) != "WAVE") {
		return false;
	}
	quint32 riffSize = 0;
	qint64 headerPos = 4;
	if (!readLe32(bytes, &headerPos, &riffSize)) { return false; }
	const qint64 riffEnd = std::min<qint64>(bytes.size(), qint64(riffSize) + 8);
	qint64 fmtOffset = -1, fmtSize = 0, dataOffset = -1, dataSize = 0;
	for (qint64 cursor = 12; cursor + 8 <= riffEnd;) {
		const QByteArray id = bytes.mid(qsizetype(cursor), 4);
		quint32 sz = 0;
		qint64 szPos = cursor + 4;
		if (!readLe32(bytes, &szPos, &sz)) { break; }
		const qint64 payload = cursor + 8;
		const qint64 avail = std::min<qint64>(sz, riffEnd - payload);
		if (id == "fmt " && avail >= 16) { fmtOffset = payload; fmtSize = avail; }
		else if (id == "data" && avail > 0) { dataOffset = payload; dataSize = avail; }
		cursor = payload + qint64(sz) + (sz & 1u);
	}
	if (fmtOffset < 0 || dataOffset < 0) { return false; }

	qint64 pos = fmtOffset;
	quint16 tag = 0, channels = 0, blockAlign = 0, bits = 0;
	quint32 sampleRate = 0, byteRate = 0;
	if (!readLe16(bytes, &pos, &tag) || !readLe16(bytes, &pos, &channels)
		|| !readLe32(bytes, &pos, &sampleRate) || !readLe32(bytes, &pos, &byteRate)
		|| !readLe16(bytes, &pos, &blockAlign) || !readLe16(bytes, &pos, &bits)) {
		return false;
	}
	Q_UNUSED(byteRate);
	if (!isExtendedWaveCodecTag(tag)) { return false; }

	const auto fail = [&](const QString& msg) { result->error = msg; return true; };
	if (channels < 1 || channels > 2 || sampleRate < 1 || sampleRate > 384000) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Unsupported channel count or sample rate for compressed WAV."));
	}

	result->clip = {};
	result->clip.channels = channels;
	result->clip.sampleRate = int(sampleRate);
	const auto* data = reinterpret_cast<const uchar*>(bytes.constData() + dataOffset);

	if (tag == kWaveTagAlaw || tag == kWaveTagMulaw) {
		const qint64 totalSamples = dataSize;
		const qint64 frames = totalSamples / channels;
		if (frames <= 0 || frames > AudioSampleLimit / channels) {
			return fail(QCoreApplication::translate("SlopStudioAudio", "G.711 WAV sample count is empty or exceeds limits."));
		}
		result->clip.samples.resize(qsizetype(frames * channels));
		for (qint64 i = 0; i < frames * channels; ++i) {
			if ((i & 8191) == 0 && control.cancelled && control.cancelled()) {
				result->cancelled = true; result->clip = {}; return true;
			}
			result->clip.samples[qsizetype(i)] = (tag == kWaveTagAlaw) ? decodeAlawSample(data[i]) : decodeMulawSample(data[i]);
		}
		result->error = validateAudioClip(result->clip);
		return true;
	}

	if (tag == kWaveTagMsAdpcm) {
		if (blockAlign < channels * 7 || bits != 4) {
			return fail(QCoreApplication::translate("SlopStudioAudio", "Invalid MS-ADPCM block alignment or bit depth."));
		}
		quint16 samplesPerBlock = 0;
		QVector<QPair<int, int>> coeffs;
		if (fmtSize >= 20) {
			quint16 cbSize = 0;
			readLe16(bytes, &pos, &cbSize);
			readLe16(bytes, &pos, &samplesPerBlock);
			if (fmtSize >= 22) {
				quint16 numCoef = 0;
				readLe16(bytes, &pos, &numCoef);
				for (int i = 0; i < numCoef && pos + 4 <= fmtOffset + fmtSize; ++i) {
					quint16 c1 = 0, c2 = 0;
					readLe16(bytes, &pos, &c1);
					readLe16(bytes, &pos, &c2);
					coeffs.push_back({qint16(c1), qint16(c2)});
				}
			}
		}
		if (coeffs.isEmpty()) {
			for (int i = 0; i < 7; ++i) { coeffs.push_back({kMsAdpcmDefaultCoeff1[i], kMsAdpcmDefaultCoeff2[i]}); }
		}
		const qint64 blocks = dataSize / blockAlign;
		if (blocks <= 0) {
			return fail(QCoreApplication::translate("SlopStudioAudio", "MS-ADPCM WAV contains no complete blocks."));
		}
		const int nibblesPerBlock = (int(blockAlign) - channels * 7) * 2;
		const int expectedPerBlock = (samplesPerBlock >= 2) ? int(samplesPerBlock) : (2 + nibblesPerBlock / channels);
		if (blocks * expectedPerBlock > AudioSampleLimit / channels) {
			return fail(QCoreApplication::translate("SlopStudioAudio", "MS-ADPCM WAV exceeds the decoded sample limit."));
		}
		result->clip.samples.reserve(qsizetype(blocks * expectedPerBlock * channels));
		for (qint64 b = 0; b < blocks; ++b) {
			if ((b & 63) == 0 && control.cancelled && control.cancelled()) {
				result->cancelled = true; result->clip = {}; return true;
			}
			const uchar* blk = data + b * blockAlign;
			int off = 0;
			int predIdx[2]{0, 0}, delta[2]{16, 16}, s1[2]{0, 0}, s2[2]{0, 0};
			for (int ch = 0; ch < channels; ++ch) { predIdx[ch] = std::clamp<int>(blk[off++], 0, int(coeffs.size()) - 1); }
			for (int ch = 0; ch < channels; ++ch) { delta[ch] = qint16(qFromLittleEndian<quint16>(blk + off)); off += 2; }
			for (int ch = 0; ch < channels; ++ch) { s1[ch] = qint16(qFromLittleEndian<quint16>(blk + off)); off += 2; }
			for (int ch = 0; ch < channels; ++ch) { s2[ch] = qint16(qFromLittleEndian<quint16>(blk + off)); off += 2; }
			for (int ch = 0; ch < channels; ++ch) { result->clip.samples.push_back(float(s2[ch]) / 32768.0f); }
			for (int ch = 0; ch < channels; ++ch) { result->clip.samples.push_back(float(s1[ch]) / 32768.0f); }
			int producedFrames = 2;
			int chCursor = 0;
			while (off < blockAlign && producedFrames < expectedPerBlock) {
				const uchar packed = blk[off++];
				for (int hi = 0; hi < 2 && producedFrames < expectedPerBlock; ++hi) {
					const int rawNib = hi == 0 ? ((packed >> 4) & 0x0f) : (packed & 0x0f);
					const int signedNib = rawNib >= 8 ? (rawNib - 16) : rawNib;
					const int ch = chCursor;
					const auto [c1, c2] = coeffs.at(predIdx[ch]);
					int pred = ((s1[ch] * c1 + s2[ch] * c2) / 256) + signedNib * delta[ch];
					pred = std::clamp(pred, -32768, 32767);
					s2[ch] = s1[ch];
					s1[ch] = pred;
					delta[ch] = std::max(16, (delta[ch] * kMsAdpcmAdaptTable[rawNib]) / 256);
					result->clip.samples.push_back(float(pred) / 32768.0f);
					if (++chCursor >= channels) {
						chCursor = 0;
						++producedFrames;
					}
				}
			}
		}
		result->error = validateAudioClip(result->clip);
		return true;
	}

	// IMA-ADPCM (0x0011)
	if (blockAlign < channels * 4 || bits != 4) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Invalid IMA-ADPCM block alignment or bit depth."));
	}
	const qint64 blocks = dataSize / blockAlign;
	if (blocks <= 0) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "IMA-ADPCM WAV contains no complete blocks."));
	}
	const int bodyBytesPerChannel = (int(blockAlign) - channels * 4) / channels;
	const int framesPerBlock = 1 + bodyBytesPerChannel * 2;
	if (blocks * framesPerBlock > AudioSampleLimit / channels) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "IMA-ADPCM WAV exceeds the decoded sample limit."));
	}
	result->clip.samples.reserve(qsizetype(blocks * framesPerBlock * channels));
	for (qint64 b = 0; b < blocks; ++b) {
		if ((b & 63) == 0 && control.cancelled && control.cancelled()) {
			result->cancelled = true; result->clip = {}; return true;
		}
		const uchar* blk = data + b * blockAlign;
		int pred[2]{0, 0}, step[2]{0, 0};
		for (int ch = 0; ch < channels; ++ch) {
			pred[ch] = qint16(qFromLittleEndian<quint16>(blk + ch * 4));
			step[ch] = std::clamp<int>(blk[ch * 4 + 2], 0, 88);
			result->clip.samples.push_back(float(pred[ch]) / 32768.0f);
		}
		int off = channels * 4;
		if (channels == 1) {
			while (off < blockAlign) {
				const uchar packed = blk[off++];
				result->clip.samples.push_back(float(decodeImaNibble(packed & 0x0f, pred[0], step[0])) / 32768.0f);
				result->clip.samples.push_back(float(decodeImaNibble((packed >> 4) & 0x0f, pred[0], step[0])) / 32768.0f);
			}
		} else {
			while (off + 8 <= blockAlign) {
				qint16 left[8], right[8];
				for (int i = 0; i < 4; ++i) {
					const uchar packed = blk[off + i];
					left[i * 2] = decodeImaNibble(packed & 0x0f, pred[0], step[0]);
					left[i * 2 + 1] = decodeImaNibble((packed >> 4) & 0x0f, pred[0], step[0]);
				}
				for (int i = 0; i < 4; ++i) {
					const uchar packed = blk[off + 4 + i];
					right[i * 2] = decodeImaNibble(packed & 0x0f, pred[1], step[1]);
					right[i * 2 + 1] = decodeImaNibble((packed >> 4) & 0x0f, pred[1], step[1]);
				}
				for (int i = 0; i < 8; ++i) {
					result->clip.samples.push_back(float(left[i]) / 32768.0f);
					result->clip.samples.push_back(float(right[i]) / 32768.0f);
				}
				off += 8;
			}
		}
	}
	result->error = validateAudioClip(result->clip);
	return true;
}

bool looksLikeAiff(const QByteArray& bytes)
{
	return bytes.size() >= 12 && bytes.startsWith("FORM")
		&& (bytes.mid(8, 4) == "AIFF" || bytes.mid(8, 4) == "AIFC");
}

bool parseAiffHeader(const QByteArray& bytes, AiffInfo* info, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return false; };
	if (!looksLikeAiff(bytes)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Not a valid AIFF/AIFC container."));
	}
	AiffInfo out;
	out.compressed = bytes.mid(8, 4) == "AIFC";
	out.compressionType = QStringLiteral("NONE");
	qint64 pos = 4;
	quint32 formSize = 0;
	readBe32(bytes, &pos, &formSize);
	const qint64 formEnd = std::min<qint64>(bytes.size(), qint64(formSize) + 8);
	bool foundComm = false;
	for (qint64 cursor = 12; cursor + 8 <= formEnd;) {
		const QByteArray id = bytes.mid(qsizetype(cursor), 4);
		quint32 sz = 0;
		qint64 szPos = cursor + 4;
		if (!readBe32(bytes, &szPos, &sz)) { break; }
		const qint64 payload = cursor + 8;
		const qint64 avail = std::min<qint64>(sz, formEnd - payload);
		if (id == "COMM" && avail >= 18) {
			qint64 c = payload;
			quint16 ch = 0, bps = 0;
			quint32 frames = 0;
			readBe16(bytes, &c, &ch);
			readBe32(bytes, &c, &frames);
			readBe16(bytes, &c, &bps);
			const double rate = decodeIeee80(reinterpret_cast<const uchar*>(bytes.constData() + c));
			out.channels = ch;
			out.frameCount = frames;
			out.bitsPerSample = bps;
			out.sampleRate = int(std::lround(rate));
			if (out.compressed && avail >= 22) {
				out.compressionType = QString::fromLatin1(bytes.constData() + payload + 18, 4);
			}
			foundComm = true;
		} else if (id == "SSND" && avail >= 8) {
			qint64 s = payload;
			quint32 dataOffset = 0, blockSize = 0;
			readBe32(bytes, &s, &dataOffset);
			readBe32(bytes, &s, &blockSize);
			Q_UNUSED(blockSize);
			if (payload + 8 + qint64(dataOffset) <= formEnd) {
				out.soundDataOffset = payload + 8 + qint64(dataOffset);
				out.soundDataBytes = std::max<qint64>(0, avail - 8 - qint64(dataOffset));
			}
		}
		cursor = payload + qint64(sz) + (sz & 1u);
	}
	if (!foundComm || out.channels < 1 || out.channels > 8 || out.sampleRate < 1 || out.sampleRate > 384000) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "AIFF header is incomplete or has invalid audio parameters."));
	}
	if (info) { *info = out; }
	return true;
}

AudioClipResult decodeAiffClip(const QByteArray& bytes, const AudioWorkControl& control)
{
	AudioClipResult result;
	AiffInfo info;
	if (!parseAiffHeader(bytes, &info, &result.error)) { return result; }
	if (info.soundDataOffset < 0 || info.frameCount <= 0) {
		result.error = QCoreApplication::translate("SlopStudioAudio", "AIFF contains no audio samples.");
		return result;
	}
	const bool littleEndian = info.compressionType == QStringLiteral("sowt");
	const bool float32 = info.compressionType == QStringLiteral("fl32") || info.compressionType == QStringLiteral("FL32");
	if (info.compressionType != QStringLiteral("NONE") && !littleEndian && !float32) {
		result.error = QCoreApplication::translate("SlopStudioAudio", "Unsupported AIFC compression codec '%1'.").arg(info.compressionType);
		return result;
	}
	const int bytesPerSample = (info.bitsPerSample + 7) / 8;
	if (bytesPerSample < 1 || bytesPerSample > 4 || (float32 && bytesPerSample != 4)) {
		result.error = QCoreApplication::translate("SlopStudioAudio", "Unsupported AIFF bit depth (%1-bit).").arg(info.bitsPerSample);
		return result;
	}
	const qint64 frameBytes = qint64(info.channels) * bytesPerSample;
	const qint64 availFrames = std::min(info.frameCount, info.soundDataBytes / frameBytes);
	if (availFrames <= 0 || availFrames > AudioSampleLimit / info.channels) {
		result.error = QCoreApplication::translate("SlopStudioAudio", "AIFF sample count is empty or exceeds safety limits.");
		return result;
	}
	result.clip.channels = info.channels;
	result.clip.sampleRate = info.sampleRate;
	result.clip.samples.resize(qsizetype(availFrames * info.channels));
	const auto* src = reinterpret_cast<const uchar*>(bytes.constData() + info.soundDataOffset);
	for (qint64 i = 0; i < availFrames * info.channels; ++i) {
		if ((i & 8191) == 0 && control.cancelled && control.cancelled()) {
			result.cancelled = true; result.clip = {}; return result;
		}
		const uchar* p = src + i * bytesPerSample;
		float sample = 0.0f;
		if (float32) {
			const quint32 bits = qFromBigEndian<quint32>(p);
			std::memcpy(&sample, &bits, sizeof(float));
		} else if (bytesPerSample == 1) {
			sample = float(qint8(p[0])) / 128.0f;
		} else if (bytesPerSample == 2) {
			const qint16 v = qint16(littleEndian ? qFromLittleEndian<quint16>(p) : qFromBigEndian<quint16>(p));
			sample = float(v) / 32768.0f;
		} else if (bytesPerSample == 3) {
			qint32 v = littleEndian
				? (qint32(p[0]) | (qint32(p[1]) << 8) | (qint32(qint8(p[2])) << 16))
				: ((qint32(qint8(p[0])) << 16) | (qint32(p[1]) << 8) | qint32(p[2]));
			sample = float(v) / 8388608.0f;
		} else {
			const qint32 v = qint32(littleEndian ? qFromLittleEndian<quint32>(p) : qFromBigEndian<quint32>(p));
			sample = float(double(v) / 2147483648.0);
		}
		result.clip.samples[qsizetype(i)] = std::clamp(sample, -1.0f, 1.0f);
	}
	result.error = validateAudioClip(result.clip);
	return result;
}

QByteArray encodeAudioAiff(const AudioClip& clip, QString* error, const AudioWorkControl& control)
{
	if (error) { error->clear(); }
	const QString clipError = validateAudioClip(clip);
	if (!clipError.isEmpty()) {
		if (error) { *error = clipError; }
		return {};
	}
	const qint64 frames = clip.frameCount();
	const qint64 pcmBytes = frames * clip.channels * 2;
	if (pcmBytes <= 0 || pcmBytes > AudioInputByteLimit) {
		if (error) { *error = QCoreApplication::translate("SlopStudioAudio", "The audio clip exceeds the AIFF size limit."); }
		return {};
	}
	QByteArray bytes;
	bytes.reserve(qsizetype(54 + pcmBytes));
	bytes.append("FORM", 4);
	appendBe32(bytes, quint32(4 + 26 + 16 + pcmBytes));
	bytes.append("AIFF", 4);
	// COMM chunk (18 bytes)
	bytes.append("COMM", 4);
	appendBe32(bytes, 18u);
	appendBe16(bytes, quint16(clip.channels));
	appendBe32(bytes, quint32(frames));
	appendBe16(bytes, 16u);
	uchar rate80[10];
	encodeIeee80(double(clip.sampleRate), rate80);
	bytes.append(reinterpret_cast<const char*>(rate80), 10);
	// SSND chunk
	bytes.append("SSND", 4);
	appendBe32(bytes, quint32(8 + pcmBytes));
	appendBe32(bytes, 0u); // offset
	appendBe32(bytes, 0u); // blockSize
	for (qsizetype i = 0; i < clip.samples.size(); ++i) {
		if ((i & 8191) == 0 && control.cancelled && control.cancelled()) {
			if (error) { *error = QCoreApplication::translate("SlopStudioAudio", "Audio export cancelled."); }
			return {};
		}
		const float clamped = std::clamp(clip.samples.at(i), -1.0f, 1.0f);
		const int quantized = int(std::lround(clamped * 32767.0f));
		appendBe16(bytes, quint16(qint16(std::clamp(quantized, -32768, 32767))));
	}
	return bytes;
}

bool looksLikeVoc(const QByteArray& bytes)
{
	return bytes.size() >= 26 && bytes.startsWith("Creative Voice File\x1a");
}

bool parseVocHeader(const QByteArray& bytes, VocInfo* info, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return false; };
	if (!looksLikeVoc(bytes)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Not a valid Creative Voice (.voc) file."));
	}
	qint64 pos = 20;
	quint16 dataOffset = 0, version = 0, check = 0;
	if (!readLe16(bytes, &pos, &dataOffset) || !readLe16(bytes, &pos, &version) || !readLe16(bytes, &pos, &check)
		|| dataOffset < 26 || dataOffset >= bytes.size()) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .voc header is invalid or truncated."));
	}
	Q_UNUSED(check);
	VocInfo out;
	out.versionMajor = (version >> 8) & 0xff;
	out.versionMinor = version & 0xff;
	qint64 cursor = dataOffset;
	bool hasExt = false;
	int extRate = 0, extChannels = 1;
	while (cursor < bytes.size()) {
		const quint8 blockType = quint8(bytes.at(qsizetype(cursor++)));
		if (blockType == 0) { break; }
		if (cursor + 3 > bytes.size()) { break; }
		const quint32 blockLen = quint32(uchar(bytes[qsizetype(cursor)]))
			| (quint32(uchar(bytes[qsizetype(cursor + 1)])) << 8)
			| (quint32(uchar(bytes[qsizetype(cursor + 2)])) << 16);
		cursor += 3;
		if (!spanFits(bytes, cursor, blockLen)) { break; }
		if (blockType == 8 && blockLen >= 4) {
			const quint16 timeConst = qFromLittleEndian<quint16>(bytes.constData() + cursor);
			const quint8 pack = quint8(bytes[qsizetype(cursor + 2)]);
			const quint8 mode = quint8(bytes[qsizetype(cursor + 3)]);
			if (pack == 0) {
				extChannels = mode == 1 ? 2 : 1;
				const int denom = std::max(1, 65536 - int(timeConst));
				extRate = std::clamp(256000000 / (extChannels * denom), 4000, 192000);
				hasExt = true;
			}
		} else if (blockType == 1 && blockLen >= 2) {
			const quint8 freqDiv = quint8(bytes[qsizetype(cursor)]);
			const quint8 codec = quint8(bytes[qsizetype(cursor + 1)]);
			if (codec == 0) {
				out.channels = hasExt ? extChannels : 1;
				out.sampleRate = hasExt ? extRate : std::clamp(1000000 / std::max(1, 256 - int(freqDiv)), 4000, 192000);
				out.bitsPerSample = 8;
				out.frameCount += qint64(blockLen - 2) / out.channels;
			}
			hasExt = false;
		} else if (blockType == 2 && out.channels > 0 && out.bitsPerSample > 0) {
			out.frameCount += qint64(blockLen) / (out.channels * (out.bitsPerSample / 8));
		} else if (blockType == 9 && blockLen >= 12) {
			const quint32 rate = qFromLittleEndian<quint32>(bytes.constData() + cursor);
			const quint8 bits = quint8(bytes[qsizetype(cursor + 4)]);
			const quint8 ch = quint8(bytes[qsizetype(cursor + 5)]);
			const quint16 fmt = qFromLittleEndian<quint16>(bytes.constData() + cursor + 6);
			if ((fmt == 0 || fmt == 4) && (bits == 8 || bits == 16) && (ch == 1 || ch == 2) && rate > 0 && rate <= 384000) {
				out.channels = ch;
				out.sampleRate = int(rate);
				out.bitsPerSample = bits;
				out.frameCount += qint64(blockLen - 12) / (ch * (bits / 8));
			}
		}
		cursor += blockLen;
	}
	if (out.channels <= 0 || out.sampleRate <= 0 || out.frameCount <= 0) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The .voc file contains no decodable PCM audio blocks."));
	}
	if (info) { *info = out; }
	return true;
}

AudioClipResult decodeVocClip(const QByteArray& bytes, const AudioWorkControl& control)
{
	AudioClipResult result;
	VocInfo info;
	if (!parseVocHeader(bytes, &info, &result.error)) { return result; }
	if (info.frameCount > AudioSampleLimit / info.channels) {
		result.error = QCoreApplication::translate("SlopStudioAudio", "The .voc audio exceeds the decoded sample limit.");
		return result;
	}
	result.clip.channels = info.channels;
	result.clip.sampleRate = info.sampleRate;
	result.clip.samples.reserve(qsizetype(info.frameCount * info.channels));

	const quint16 dataOffset = qFromLittleEndian<quint16>(bytes.constData() + 20);
	qint64 cursor = dataOffset;
	int curBits = 8;
	while (cursor < bytes.size()) {
		if (control.cancelled && control.cancelled()) { result.cancelled = true; result.clip = {}; return result; }
		const quint8 blockType = quint8(bytes.at(qsizetype(cursor++)));
		if (blockType == 0) { break; }
		if (cursor + 3 > bytes.size()) { break; }
		const quint32 blockLen = quint32(uchar(bytes[qsizetype(cursor)]))
			| (quint32(uchar(bytes[qsizetype(cursor + 1)])) << 8)
			| (quint32(uchar(bytes[qsizetype(cursor + 2)])) << 16);
		cursor += 3;
		if (!spanFits(bytes, cursor, blockLen)) { break; }

		qint64 dataStart = -1, dataBytes = 0;
		if (blockType == 1 && blockLen >= 2 && quint8(bytes[qsizetype(cursor + 1)]) == 0) {
			curBits = 8;
			dataStart = cursor + 2;
			dataBytes = qint64(blockLen) - 2;
		} else if (blockType == 2) {
			dataStart = cursor;
			dataBytes = blockLen;
		} else if (blockType == 9 && blockLen >= 12) {
			const quint8 bits = quint8(bytes[qsizetype(cursor + 4)]);
			const quint16 fmt = qFromLittleEndian<quint16>(bytes.constData() + cursor + 6);
			if ((fmt == 0 || fmt == 4) && (bits == 8 || bits == 16)) {
				curBits = bits;
				dataStart = cursor + 12;
				dataBytes = qint64(blockLen) - 12;
			}
		}
		if (dataStart >= 0 && dataBytes > 0) {
			const auto* p = reinterpret_cast<const uchar*>(bytes.constData() + dataStart);
			if (curBits == 8) {
				for (qint64 i = 0; i < dataBytes && result.clip.samples.size() < AudioSampleLimit; ++i) {
					result.clip.samples.push_back((float(p[i]) - 128.0f) / 128.0f);
				}
			} else if (curBits == 16) {
				for (qint64 i = 0; i + 1 < dataBytes && result.clip.samples.size() < AudioSampleLimit; i += 2) {
					result.clip.samples.push_back(float(qint16(qFromLittleEndian<quint16>(p + i))) / 32768.0f);
				}
			}
		}
		cursor += blockLen;
	}
	// Trim any partial trailing frame.
	const qsizetype aligned = (result.clip.samples.size() / result.clip.channels) * result.clip.channels;
	result.clip.samples.resize(aligned);
	result.error = validateAudioClip(result.clip);
	return result;
}

// ---------------------------------------------------------------------------
// Doom PC speaker (DMX format 0, DP*) explicit PCM synthesizer
// Tone table matches Chocolate Doom's published pcsound_sdl.c DMX frequency
// mapping (140 Hz ticks, tones 1..127 -> Hz, 0 = silence).
// ---------------------------------------------------------------------------

namespace {

constexpr double kDoomPcSpeakerFrequencies[128] = {
	0.00, 175.00, 180.02, 185.01, 190.02, 196.02, 202.02, 208.01, 214.02, 220.02,
	226.02, 233.04, 240.02, 247.03, 254.03, 262.00, 269.03, 277.03, 285.04, 294.03,
	302.07, 311.04, 320.05, 330.06, 339.06, 349.08, 359.06, 370.09, 381.08, 392.10,
	403.10, 415.01, 427.05, 440.12, 453.16, 466.08, 480.15, 494.07, 508.16, 523.09,
	539.16, 554.19, 571.17, 587.19, 604.14, 622.09, 640.11, 659.21, 679.10, 698.17,
	719.21, 740.18, 762.41, 784.47, 807.29, 831.48, 855.32, 880.57, 906.67, 932.17,
	960.69, 988.55, 1017.20, 1046.64, 1077.85, 1109.93, 1141.79, 1175.54, 1210.12, 1244.19,
	1281.61, 1318.43, 1357.42, 1397.16, 1439.30, 1480.37, 1523.85, 1569.97, 1614.58, 1661.81,
	1711.87, 1762.45, 1813.34, 1864.34, 1921.38, 1975.46, 2036.14, 2093.29, 2157.64, 2217.80,
	2285.78, 2353.41, 2420.24, 2490.98, 2565.97, 2639.77, 2718.14, 2799.25, 2882.06, 2967.21,
	3056.83, 3148.92, 3240.37, 3338.49, 3437.41, 3539.46, 3646.01, 3754.49, 3864.56, 3981.14,
	4100.28, 4221.39, 4349.68, 4478.00, 4614.37, 4752.97, 4892.04, 5041.00, 5192.25, 5347.90,
	5512.01, 5675.23, 5844.57, 6021.30, 6202.07, 6391.22, 6582.12, 6779.13
};

QString trimNullLatin1(const char* data, qsizetype len)
{
	qsizetype n = 0;
	while (n < len && data[n] != '\0') { ++n; }
	return QString::fromLatin1(data, n).trimmed();
}

} // namespace

bool looksLikeDoomPcSpeaker(const QByteArray& bytes)
{
	if (bytes.size() < 5) { return false; }
	const quint16 fmt = qFromLittleEndian<quint16>(bytes.constData());
	const quint16 tones = qFromLittleEndian<quint16>(bytes.constData() + 2);
	return fmt == 0 && tones > 0 && bytes.size() >= 4 + qsizetype(tones) && bytes.size() <= 4 + qsizetype(tones) + 4;
}

AudioClipResult synthesizeDoomPcSpeakerClip(const QByteArray& bytes, int sampleRate, const AudioWorkControl& control)
{
	AudioClipResult result;
	if (!looksLikeDoomPcSpeaker(bytes)) {
		result.error = QCoreApplication::translate("SlopStudioAudio", "Input is not a valid Doom PC speaker (DMX format 0) lump.");
		return result;
	}
	sampleRate = std::clamp(sampleRate, 8000, 96000);
	const quint16 toneCount = qFromLittleEndian<quint16>(bytes.constData() + 2);
	const double samplesPerTick = double(sampleRate) / 140.0;
	const qint64 totalFrames = std::min<qint64>(AudioSampleLimit, qint64(std::ceil(double(toneCount) * samplesPerTick)));

	result.clip.channels = 1;
	result.clip.sampleRate = sampleRate;
	result.clip.samples.resize(qsizetype(totalFrames));

	double phase = 0.0;
	for (qint64 frame = 0; frame < totalFrames; ++frame) {
		if ((frame & 4095) == 0 && control.cancelled && control.cancelled()) {
			result.cancelled = true;
			result.clip = {};
			return result;
		}
		const int tick = std::min<int>(int(toneCount) - 1, int(double(frame) / samplesPerTick));
		const quint8 tone = quint8(bytes.at(4 + tick)) & 0x7Fu;
		const double freq = kDoomPcSpeakerFrequencies[tone];
		if (freq <= 0.0) {
			result.clip.samples[qsizetype(frame)] = 0.0f;
			phase = 0.0;
		} else {
			result.clip.samples[qsizetype(frame)] = (phase < 0.5) ? 0.35f : -0.35f;
			phase += freq / double(sampleRate);
			phase -= std::floor(phase);
		}
	}
	result.error = validateAudioClip(result.clip);
	return result;
}

// ---------------------------------------------------------------------------
// Sun / NeXT .au / .snd audio codec (RFC / Sun audio specification)
// ---------------------------------------------------------------------------

namespace {

QString sunAuEncodingName(quint32 enc)
{
	switch (enc) {
	case 1u: return QStringLiteral("8-bit G.711 mu-law");
	case 2u: return QStringLiteral("8-bit linear PCM");
	case 3u: return QStringLiteral("16-bit BE linear PCM");
	case 4u: return QStringLiteral("24-bit BE linear PCM");
	case 5u: return QStringLiteral("32-bit BE linear PCM");
	case 6u: return QStringLiteral("32-bit BE IEEE float");
	case 7u: return QStringLiteral("64-bit BE IEEE float");
	case 27u: return QStringLiteral("8-bit G.711 A-law");
	default: return QStringLiteral("encoding %1").arg(enc);
	}
}

int sunAuBytesPerSample(quint32 enc)
{
	switch (enc) {
	case 1u:
	case 2u:
	case 27u: return 1;
	case 3u: return 2;
	case 4u: return 3;
	case 5u:
	case 6u: return 4;
	case 7u: return 8;
	default: return 0;
	}
}

} // namespace

bool looksLikeSunAu(const QByteArray& bytes)
{
	return bytes.size() >= 24 && bytes.startsWith(".snd");
}

bool parseSunAuHeader(const QByteArray& bytes, SunAuInfo* info, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return false; };
	if (!looksLikeSunAu(bytes)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Not a valid Sun/NeXT .au audio file."));
	}
	qint64 pos = 4;
	quint32 dataOffset = 0, dataSize = 0, encoding = 0, sampleRate = 0, channels = 0;
	if (!readBe32(bytes, &pos, &dataOffset) || !readBe32(bytes, &pos, &dataSize)
		|| !readBe32(bytes, &pos, &encoding) || !readBe32(bytes, &pos, &sampleRate)
		|| !readBe32(bytes, &pos, &channels)) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Sun/NeXT .au header is truncated."));
	}
	if (dataOffset < 24u || qint64(dataOffset) >= bytes.size()) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Sun/NeXT .au data offset is out of range."));
	}
	if (channels == 0 || channels > 8 || sampleRate == 0 || sampleRate > 384000) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Sun/NeXT .au channel count or sample rate is invalid."));
	}
	const int bps = sunAuBytesPerSample(encoding);
	if (bps <= 0) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Unsupported Sun/NeXT .au encoding %1.").arg(encoding));
	}
	const qint64 available = qint64(bytes.size()) - qint64(dataOffset);
	const qint64 effectiveBytes = (dataSize == 0xffffffffu) ? available : std::min<qint64>(available, qint64(dataSize));
	const qint64 frameBytes = qint64(channels) * bps;
	if (effectiveBytes < frameBytes) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Sun/NeXT .au contains no complete audio frames."));
	}
	SunAuInfo out;
	out.encoding = encoding;
	out.encodingName = sunAuEncodingName(encoding);
	out.channels = int(channels);
	out.sampleRate = int(sampleRate);
	out.bitsPerSample = bps * 8;
	out.dataOffset = qint64(dataOffset);
	out.dataBytes = effectiveBytes;
	out.frameCount = effectiveBytes / frameBytes;
	if (info) { *info = std::move(out); }
	return true;
}

AudioClipResult decodeSunAuClip(const QByteArray& bytes, const AudioWorkControl& control)
{
	AudioClipResult result;
	SunAuInfo info;
	if (!parseSunAuHeader(bytes, &info, &result.error)) { return result; }
	if (info.frameCount <= 0 || info.frameCount > AudioSampleLimit / info.channels) {
		result.error = QCoreApplication::translate("SlopStudioAudio", "Sun/NeXT .au sample count exceeds safety limits.");
		return result;
	}
	const int bps = sunAuBytesPerSample(info.encoding);
	result.clip.channels = info.channels;
	result.clip.sampleRate = info.sampleRate;
	result.clip.samples.resize(qsizetype(info.frameCount * info.channels));

	const auto* src = reinterpret_cast<const uchar*>(bytes.constData() + info.dataOffset);
	const qint64 totalSamples = info.frameCount * info.channels;
	for (qint64 i = 0; i < totalSamples; ++i) {
		if ((i & 8191) == 0 && control.cancelled && control.cancelled()) {
			result.cancelled = true;
			result.clip = {};
			return result;
		}
		const uchar* p = src + i * bps;
		float sample = 0.0f;
		switch (info.encoding) {
		case 1u:
			sample = decodeMulawSample(p[0]);
			break;
		case 2u:
			sample = float(qint8(p[0])) / 128.0f;
			break;
		case 3u:
			sample = float(qint16(qFromBigEndian<quint16>(p))) / 32768.0f;
			break;
		case 4u: {
			const qint32 v = (qint32(qint8(p[0])) << 16) | (qint32(p[1]) << 8) | qint32(p[2]);
			sample = float(v) / 8388608.0f;
			break;
		}
		case 5u:
			sample = float(double(qint32(qFromBigEndian<quint32>(p))) / 2147483648.0);
			break;
		case 6u: {
			const quint32 bits = qFromBigEndian<quint32>(p);
			std::memcpy(&sample, &bits, sizeof(float));
			if (!std::isfinite(sample)) { sample = 0.0f; }
			break;
		}
		case 7u: {
			const quint64 bits = qFromBigEndian<quint64>(p);
			double d = 0.0;
			std::memcpy(&d, &bits, sizeof(double));
			sample = std::isfinite(d) ? float(d) : 0.0f;
			break;
		}
		case 27u:
			sample = decodeAlawSample(p[0]);
			break;
		default:
			break;
		}
		result.clip.samples[qsizetype(i)] = std::clamp(sample, -1.0f, 1.0f);
	}
	result.error = validateAudioClip(result.clip);
	return result;
}

QByteArray encodeAudioSunAu(const AudioClip& clip, QString* error, const AudioWorkControl& control)
{
	if (error) { error->clear(); }
	const QString clipError = validateAudioClip(clip);
	if (!clipError.isEmpty()) {
		if (error) { *error = clipError; }
		return {};
	}
	const qint64 frames = clip.frameCount();
	const qint64 pcmBytes = frames * clip.channels * 2;
	if (pcmBytes <= 0 || pcmBytes > AudioInputByteLimit) {
		if (error) { *error = QCoreApplication::translate("SlopStudioAudio", "The audio clip exceeds the Sun/NeXT .au size limit."); }
		return {};
	}
	QByteArray out;
	out.reserve(qsizetype(24 + pcmBytes));
	out.append(".snd", 4);
	appendBe32(out, 24u); // dataOffset
	appendBe32(out, quint32(pcmBytes)); // dataSize
	appendBe32(out, 3u); // encoding: 16-bit big-endian linear PCM
	appendBe32(out, quint32(clip.sampleRate));
	appendBe32(out, quint32(clip.channels));
	for (qsizetype i = 0; i < clip.samples.size(); ++i) {
		if ((i & 8191) == 0 && control.cancelled && control.cancelled()) {
			if (error) { *error = QCoreApplication::translate("SlopStudioAudio", "Audio export cancelled."); }
			return {};
		}
		const float clamped = std::clamp(clip.samples.at(i), -1.0f, 1.0f);
		const int quantized = int(std::lround(clamped * 32767.0f));
		appendBe16(out, quint16(qint16(std::clamp(quantized, -32768, 32767))));
	}
	return out;
}

// ---------------------------------------------------------------------------
// Tracker module header inspection (.mod, .s3m, .xm, .it)
// ---------------------------------------------------------------------------

bool looksLikeTrackerModule(const QString& virtualPath, const QByteArray& bytes)
{
	if (bytes.size() >= 60 && bytes.startsWith("Extended Module: ")) { return true; }
	if (bytes.size() >= 192 && bytes.startsWith("IMPM")) { return true; }
	if (bytes.size() >= 96 && bytes.mid(44, 4) == "SCRM") { return true; }
	if (bytes.size() >= 1084) {
		const QByteArray tag = bytes.mid(1080, 4);
		if (tag == "M.K." || tag == "M!K!" || tag == "FLT4" || tag == "FLT8"
			|| tag == "4CHN" || tag == "6CHN" || tag == "8CHN" || tag == "16CH" || tag == "32CH") {
			return true;
		}
	}
	Q_UNUSED(virtualPath);
	return false;
}

bool inspectTrackerModule(const QString& virtualPath, const QByteArray& bytes, TrackerModuleInfo* info, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return false; };
	TrackerModuleInfo out;
	if (bytes.size() >= 60 && bytes.startsWith("Extended Module: ")) {
		out.formatId = QStringLiteral("xm");
		out.formatName = QStringLiteral("FastTracker II XM");
		out.title = trimNullLatin1(bytes.constData() + 17, 20);
		const quint16 ver = qFromLittleEndian<quint16>(bytes.constData() + 58);
		if (bytes.size() >= 80) {
			out.orderCount = qFromLittleEndian<quint16>(bytes.constData() + 64);
			out.channels = qFromLittleEndian<quint16>(bytes.constData() + 68);
			out.patternCount = qFromLittleEndian<quint16>(bytes.constData() + 70);
			out.instrumentCount = qFromLittleEndian<quint16>(bytes.constData() + 72);
			out.initialSpeed = qFromLittleEndian<quint16>(bytes.constData() + 76);
			out.initialTempo = qFromLittleEndian<quint16>(bytes.constData() + 78);
		}
		out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Tracker format: FastTracker II Extended Module (v%1.%2)")
			.arg(ver >> 8).arg(ver & 0xFF, 2, 16, QLatin1Char('0'));
	} else if (bytes.size() >= 192 && bytes.startsWith("IMPM")) {
		out.formatId = QStringLiteral("it");
		out.formatName = QStringLiteral("Impulse Tracker IT");
		out.title = trimNullLatin1(bytes.constData() + 4, 26);
		out.orderCount = qFromLittleEndian<quint16>(bytes.constData() + 32);
		out.instrumentCount = qFromLittleEndian<quint16>(bytes.constData() + 34);
		const quint16 sampleCount = qFromLittleEndian<quint16>(bytes.constData() + 36);
		out.patternCount = qFromLittleEndian<quint16>(bytes.constData() + 38);
		out.initialSpeed = quint8(bytes[50]);
		out.initialTempo = quint8(bytes[51]);
		int activeChannels = 0;
		for (int ch = 0; ch < 64; ++ch) {
			if ((quint8(bytes[64 + ch]) & 0x80u) == 0) { ++activeChannels; }
		}
		out.channels = activeChannels;
		out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Tracker format: Impulse Tracker (IT) · Samples: %1").arg(sampleCount);
	} else if (bytes.size() >= 96 && bytes.mid(44, 4) == "SCRM") {
		out.formatId = QStringLiteral("s3m");
		out.formatName = QStringLiteral("ScreamTracker 3 S3M");
		out.title = trimNullLatin1(bytes.constData(), 28);
		out.orderCount = qFromLittleEndian<quint16>(bytes.constData() + 32);
		out.instrumentCount = qFromLittleEndian<quint16>(bytes.constData() + 34);
		out.patternCount = qFromLittleEndian<quint16>(bytes.constData() + 36);
		out.initialSpeed = quint8(bytes[49]);
		out.initialTempo = quint8(bytes[50]);
		int activeChannels = 0;
		for (int ch = 0; ch < 32; ++ch) {
			if (quint8(bytes[64 + ch]) < 128) { ++activeChannels; }
		}
		out.channels = activeChannels;
		out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Tracker format: ScreamTracker 3 (S3M)");
	} else if (bytes.size() >= 1084 && looksLikeTrackerModule(virtualPath, bytes)) {
		out.formatId = QStringLiteral("mod");
		out.formatName = QStringLiteral("ProTracker MOD");
		out.title = trimNullLatin1(bytes.constData(), 20);
		const QByteArray tag = bytes.mid(1080, 4);
		out.channels = (tag == "6CHN") ? 6 : (tag == "8CHN" || tag == "FLT8") ? 8 : (tag == "16CH") ? 16 : (tag == "32CH") ? 32 : 4;
		out.orderCount = quint8(bytes[950]);
		int maxPat = 0;
		for (int i = 0; i < 128; ++i) { maxPat = std::max(maxPat, int(quint8(bytes[952 + i]))); }
		out.patternCount = maxPat + 1;
		out.instrumentCount = 31;
		out.initialSpeed = 6;
		out.initialTempo = 125;
		out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Tracker format: ProTracker MOD (tag %1)").arg(QString::fromLatin1(tag));
	} else {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Unrecognized tracker module format."));
	}

	if (!out.title.isEmpty()) {
		out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Title: %1").arg(out.title);
	}
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Channels: %1 · Orders: %2 · Patterns: %3 · Instruments: %4")
		.arg(out.channels).arg(out.orderCount).arg(out.patternCount).arg(out.instrumentCount);
	if (out.initialTempo > 0) {
		out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Initial speed: %1 · Tempo: %2 BPM").arg(out.initialSpeed).arg(out.initialTempo);
	}
	if (info) { *info = std::move(out); }
	return true;
}

} // namespace slopstudio
