#include "core/asset_tools.h"
#include "core/audio_delivery.h"
#include "core/audio_extra.h"
#include "core/audio_midi.h"

#include <QCoreApplication>
#include <QtEndian>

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

void putU16Le(QByteArray* out, quint16 v)
{
	uchar b[2];
	qToLittleEndian<quint16>(v, b);
	out->append(reinterpret_cast<const char*>(b), 2);
}

void putU32Le(QByteArray* out, quint32 v)
{
	uchar b[4];
	qToLittleEndian<quint32>(v, b);
	out->append(reinterpret_cast<const char*>(b), 4);
}

QByteArray buildSimpleWave(quint16 tag, quint16 channels, quint32 sampleRate, quint16 blockAlign, quint16 bitsPerSample,
	const QByteArray& fmtExtra, const QByteArray& dataChunk)
{
	QByteArray fmt;
	putU16Le(&fmt, tag);
	putU16Le(&fmt, channels);
	putU32Le(&fmt, sampleRate);
	putU32Le(&fmt, sampleRate * blockAlign);
	putU16Le(&fmt, blockAlign);
	putU16Le(&fmt, bitsPerSample);
	if (!fmtExtra.isEmpty()) {
		putU16Le(&fmt, static_cast<quint16>(fmtExtra.size()));
		fmt.append(fmtExtra);
	}
	QByteArray body;
	body.append("WAVE", 4);
	body.append("fmt ", 4);
	putU32Le(&body, static_cast<quint32>(fmt.size()));
	body.append(fmt);
	if (fmt.size() & 1) { body.append('\0'); }
	body.append("data", 4);
	putU32Le(&body, static_cast<quint32>(dataChunk.size()));
	body.append(dataChunk);
	if (dataChunk.size() & 1) { body.append('\0'); }

	QByteArray wav;
	wav.append("RIFF", 4);
	putU32Le(&wav, static_cast<quint32>(body.size()));
	wav.append(body);
	return wav;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);

	AudioClip sine;
	sine.sampleRate = 22050;
	sine.channels = 2;
	sine.samples.resize(2048 * 2);
	for (int i = 0; i < 2048; ++i) {
		const float s = 0.5f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 22050.0f);
		sine.samples[i * 2 + 0] = s;
		sine.samples[i * 2 + 1] = -s;
	}

	// 1. Doom 3 BFG .idwav encode -> decode round-trip + delivery preset.
	{
		QString err;
		const QByteArray idwav = encodeAudioIdWav(sine, &err);
		if (!check(!idwav.isEmpty() && looksLikeIdWav(idwav), "encode Doom 3 BFG .idwav")) { return EXIT_FAILURE; }
		IdWavInfo info;
		if (!check(decodeIdWavToWav(idwav, &info, &err) && info.channels == 2 && info.sampleRate == 22050, "decode .idwav header")) {
			return EXIT_FAILURE;
		}
		const AudioClipResult dec = decodeAudioClip(QStringLiteral("test.idwav"), idwav);
		if (!check(dec.succeeded() && dec.clip.frameCount() == 2048 && dec.clip.channels == 2, "decode .idwav clip")) {
			return EXIT_FAILURE;
		}
		AudioDeliveryOptions opts;
		opts.preset = AudioDeliveryPreset::Doom3Bfg;
		const AudioDeliveryResult delivered = renderAudioDelivery(sine, opts);
		if (!check(delivered.succeeded() && looksLikeIdWav(delivered.bytes), "deliver Doom3Bfg preset")) { return EXIT_FAILURE; }
	}

	// 2. AIFF encode -> decode round-trip + delivery preset.
	{
		QString err;
		const QByteArray aiff = encodeAudioAiff(sine, &err);
		if (!check(!aiff.isEmpty() && looksLikeAiff(aiff), "encode AIFF")) { return EXIT_FAILURE; }
		const AudioClipResult dec = decodeAudioClip(QStringLiteral("test.aiff"), aiff);
		if (!check(dec.succeeded() && dec.clip.frameCount() == 2048 && dec.clip.channels == 2, "decode AIFF clip")) {
			return EXIT_FAILURE;
		}
		AudioDeliveryOptions opts;
		opts.preset = AudioDeliveryPreset::Aiff;
		const AudioDeliveryResult delivered = renderAudioDelivery(sine, opts);
		if (!check(delivered.succeeded() && looksLikeAiff(delivered.bytes), "deliver AIFF preset")) { return EXIT_FAILURE; }
	}

	// 3. Extended WAV codecs: G.711 A-law (0x0006), mu-law (0x0007), IMA-ADPCM (0x0011), MS-ADPCM (0x0002).
	{
		const QByteArray g711Data(256, '\x55');
		const QByteArray alawWav = buildSimpleWave(0x0006, 1, 8000, 1, 8, {}, g711Data);
		const QByteArray mulawWav = buildSimpleWave(0x0007, 1, 8000, 1, 8, {}, g711Data);
		if (!check(decodeAudioClip(QStringLiteral("a.wav"), alawWav).succeeded(), "decode A-law WAV")) { return EXIT_FAILURE; }
		if (!check(decodeAudioClip(QStringLiteral("u.wav"), mulawWav).succeeded(), "decode mu-law WAV")) { return EXIT_FAILURE; }

		// Minimal 1-block mono IMA-ADPCM (4-byte header + 16 nibble bytes = 33 samples).
		QByteArray imaBlock(20, '\0');
		QByteArray imaExtra;
		putU16Le(&imaExtra, 33);
		const QByteArray imaWav = buildSimpleWave(0x0011, 1, 11025, 20, 4, imaExtra, imaBlock);
		const AudioClipResult imaDec = decodeAudioClip(QStringLiteral("ima.wav"), imaWav);
		if (!check(imaDec.succeeded() && imaDec.clip.frameCount() == 33, "decode IMA-ADPCM WAV")) { return EXIT_FAILURE; }

		// Minimal 1-block mono MS-ADPCM (7-byte header + 16 nibble bytes = 34 samples).
		QByteArray msBlock(23, '\0');
		QByteArray msExtra;
		putU16Le(&msExtra, 34);
		putU16Le(&msExtra, 7);
		static constexpr qint16 kCoeff[7][2] = {{256, 0}, {512, -256}, {0, 0}, {192, 64}, {240, 0}, {460, -208}, {392, -232}};
		for (int i = 0; i < 7; ++i) {
			putU16Le(&msExtra, static_cast<quint16>(kCoeff[i][0]));
			putU16Le(&msExtra, static_cast<quint16>(kCoeff[i][1]));
		}
		const QByteArray msWav = buildSimpleWave(0x0002, 1, 11025, 23, 4, msExtra, msBlock);
		const AudioClipResult msDec = decodeAudioClip(QStringLiteral("ms.wav"), msWav);
		if (!check(msDec.succeeded() && msDec.clip.frameCount() == 34, "decode MS-ADPCM WAV")) { return EXIT_FAILURE; }
	}

	// 4. Creative Voice (.voc) PCM decode.
	{
		QByteArray voc("Creative Voice File\x1A", 20);
		putU16Le(&voc, 26);     // header size
		putU16Le(&voc, 0x010A); // version 1.10
		putU16Le(&voc, static_cast<quint16>(~0x010A + 0x1234));
		// Block type 1: Sound Data (size = 2 + 128 = 130)
		voc.append(char(1));
		voc.append(char(130)); voc.append(char(0)); voc.append(char(0));
		voc.append(char(165)); // freq divisor -> ~11025 Hz
		voc.append(char(0));   // 8-bit unsigned PCM
		voc.append(QByteArray(128, '\x80'));
		voc.append(char(0));   // Terminator
		if (!check(looksLikeVoc(voc), "detect VOC")) { return EXIT_FAILURE; }
		const AudioClipResult dec = decodeAudioClip(QStringLiteral("fx.voc"), voc);
		if (!check(dec.succeeded() && dec.clip.frameCount() == 128, "decode VOC clip")) { return EXIT_FAILURE; }
	}

	// 5. Bidirectional Doom MUS <-> Standard MIDI round-trip.
	{
		QByteArray mus("MUS\x1A", 4);
		QByteArray score;
		// Channel 0 change instrument to 30
		score.append(char(0x40)); score.append(char(0)); score.append(char(30));
		// Channel 0 note on 60 with volume 100, delay 70 ticks (500 ms)
		score.append(char(0x90)); score.append(char(0x80 | 60)); score.append(char(100)); score.append(char(70));
		// Channel 15 (percussion) note on 36 with delay 35 ticks
		score.append(char(0x9F)); score.append(char(36)); score.append(char(35));
		// Channel 0 note off 60, then end of score
		score.append(char(0x00)); score.append(char(60));
		score.append(char(0x60));

		putU16Le(&mus, static_cast<quint16>(score.size()));
		putU16Le(&mus, 18); // scoreStart (16 + 1 instrument * 2)
		putU16Le(&mus, 1);  // primaryChannels
		putU16Le(&mus, 0);  // secondaryChannels
		putU16Le(&mus, 1);  // instrumentCount
		putU16Le(&mus, 0);  // dummy
		putU16Le(&mus, 30); // instrument 0
		mus.append(score);

		MidiSequenceInfo musInfo;
		QString err;
		if (!check(inspectDoomMus(mus, &musInfo, &err) && musInfo.noteOnCount == 2, "inspect synthetic MUS")) { return EXIT_FAILURE; }
		const QByteArray mid = convertDoomMusToMidi(mus, &err);
		if (!check(!mid.isEmpty() && looksLikeStandardMidi(mid), "convert MUS -> MIDI")) { return EXIT_FAILURE; }
		MidiSequenceInfo midInfo;
		if (!check(inspectStandardMidi(mid, &midInfo, &err) && midInfo.noteOnCount == 2, "inspect converted MIDI")) { return EXIT_FAILURE; }
		const QByteArray musBack = convertMidiToDoomMus(mid, &err);
		if (!check(!musBack.isEmpty() && looksLikeDoomMus(musBack), "convert MIDI -> MUS")) { return EXIT_FAILURE; }
		MidiSequenceInfo musBackInfo;
		if (!check(inspectDoomMus(musBack, &musBackInfo, &err) && musBackInfo.noteOnCount == 2, "inspect round-tripped MUS")) {
			return EXIT_FAILURE;
		}
	}

	return EXIT_SUCCESS;
}
