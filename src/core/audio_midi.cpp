// SPDX-License-Identifier: GPL-3.0-only
// Doom MUS and Standard MIDI File (SMF 1.0) parser and bidirectional converter.
// Implemented from public format specifications: Doom Wiki MUS format
// (https://doomwiki.org/wiki/MUS) and Standard MIDI File 1.0 specification.
// See docs/CREDITS.md.
#include "core/audio_midi.h"

#include <QCoreApplication>
#include <QSet>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>

namespace slopstudio {
namespace {

constexpr int kMusTicksPerSecond = 140;
constexpr int kMaxMidiBytes = 16 * 1024 * 1024;
constexpr int kMaxMidiEvents = 2 * 1024 * 1024;

// MUS controller IDs -> MIDI CC numbers (Doom Wiki / DMX spec).
constexpr int kMusToMidiController[15] = {
	-1,  // 0: program change (not a CC)
	0,   // 1: bank select
	1,   // 2: modulation wheel
	7,   // 3: volume
	10,  // 4: pan
	11,  // 5: expression
	91,  // 6: reverb depth
	93,  // 7: chorus depth
	64,  // 8: sustain pedal
	67,  // 9: soft pedal
	120, // 10: all sounds off
	123, // 11: all notes off
	126, // 12: mono
	127, // 13: poly
	121  // 14: reset all controllers
};

int mapMusChannelToMidi(int musChannel)
{
	if (musChannel == 15) { return 9; }
	if (musChannel == 9) { return 15; }
	return musChannel & 0x0f;
}

int mapMidiChannelToMus(int midiChannel)
{
	if (midiChannel == 9) { return 15; }
	if (midiChannel == 15) { return 9; }
	return midiChannel & 0x0f;
}

int mapMidiControllerToMus(int cc)
{
	for (int i = 1; i < 15; ++i) {
		if (kMusToMidiController[i] == cc) { return i; }
	}
	return -1;
}

void appendBe16(QByteArray& out, quint16 value)
{
	char buf[2]; qToBigEndian(value, buf); out.append(buf, 2);
}

void appendBe32(QByteArray& out, quint32 value)
{
	char buf[4]; qToBigEndian(value, buf); out.append(buf, 4);
}

void appendLe16(QByteArray& out, quint16 value)
{
	char buf[2]; qToLittleEndian(value, buf); out.append(buf, 2);
}

void appendVlq(QByteArray& out, quint32 value)
{
	uchar buf[5];
	int count = 0;
	buf[count++] = uchar(value & 0x7fu);
	while ((value >>= 7) != 0 && count < 5) {
		buf[count++] = uchar((value & 0x7fu) | 0x80u);
	}
	for (int i = count - 1; i >= 0; --i) {
		out.append(char(buf[i]));
	}
}

bool readVlq(const QByteArray& bytes, qsizetype& pos, qsizetype limit, quint32* valueOut)
{
	quint32 value = 0;
	for (int i = 0; i < 4; ++i) {
		if (pos >= limit) { return false; }
		const uchar b = uchar(bytes.at(pos++));
		value = (value << 7) | (b & 0x7fu);
		if ((b & 0x80u) == 0) {
			if (valueOut) { *valueOut = value; }
			return true;
		}
	}
	return false;
}

} // namespace

bool looksLikeDoomMus(const QByteArray& bytes)
{
	return bytes.size() >= 16 && bytes.startsWith("MUS\x1a");
}

bool looksLikeRiffMidi(const QByteArray& bytes)
{
	return bytes.size() >= 20 && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "RMID";
}

QByteArray unwrapRiffMidi(const QByteArray& bytes)
{
	if (!looksLikeRiffMidi(bytes)) { return {}; }
	qsizetype cursor = 12;
	while (cursor + 8 <= bytes.size()) {
		const QByteArray id = bytes.mid(cursor, 4);
		const quint32 sz = qFromLittleEndian<quint32>(bytes.constData() + cursor + 4);
		cursor += 8;
		if (cursor + qsizetype(sz) > bytes.size()) { break; }
		if (id == "data" && sz >= 14 && bytes.mid(cursor, 4) == "MThd") {
			return bytes.mid(cursor, qsizetype(sz));
		}
		cursor += qsizetype(sz) + (sz & 1u);
	}
	return {};
}

bool looksLikeStandardMidi(const QByteArray& bytes)
{
	if (bytes.size() >= 14 && bytes.startsWith("MThd")) { return true; }
	return !unwrapRiffMidi(bytes).isEmpty();
}

bool inspectDoomMus(const QByteArray& bytes, MidiSequenceInfo* info, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return false; };
	if (!looksLikeDoomMus(bytes) || bytes.size() > kMaxMidiBytes) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Not a valid Doom MUS lump."));
	}
	const quint16 scoreLen = qFromLittleEndian<quint16>(bytes.constData() + 4);
	const quint16 scoreStart = qFromLittleEndian<quint16>(bytes.constData() + 6);
	const quint16 primaryCh = qFromLittleEndian<quint16>(bytes.constData() + 8);
	const quint16 secondaryCh = qFromLittleEndian<quint16>(bytes.constData() + 10);
	const quint16 instrCount = qFromLittleEndian<quint16>(bytes.constData() + 12);
	if (scoreStart < 16 || scoreStart > bytes.size()) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Doom MUS score offset is out of range."));
	}
	const qsizetype scoreEnd = std::min<qsizetype>(bytes.size(), qsizetype(scoreStart) + scoreLen);
	MidiSequenceInfo out;
	out.isMus = true;
	out.trackCount = 1;
	out.division = kMusTicksPerSecond;
	out.primaryChannels = primaryCh;
	out.secondaryChannels = secondaryCh;
	out.instrumentCount = instrCount;
	for (int i = 0; i < instrCount && 16 + (i + 1) * 2 <= scoreStart; ++i) {
		out.instruments.push_back(int(qFromLittleEndian<quint16>(bytes.constData() + 16 + i * 2)));
	}
	qint64 totalTicks = 0;
	qsizetype pos = scoreStart;
	while (pos < scoreEnd && out.eventCount < kMaxMidiEvents) {
		const uchar desc = uchar(bytes.at(pos++));
		const bool hasDelay = (desc & 0x80u) != 0;
		const int type = (desc >> 4) & 0x07;
		++out.eventCount;
		if (type == 0) { // Release note
			if (pos >= scoreEnd) { break; }
			++pos;
		} else if (type == 1) { // Play note
			if (pos >= scoreEnd) { break; }
			const uchar note = uchar(bytes.at(pos++));
			if ((note & 0x80u) != 0 && pos < scoreEnd) { ++pos; }
			++out.noteOnCount;
		} else if (type == 2) { // Pitch bend
			if (pos >= scoreEnd) { break; }
			++pos;
		} else if (type == 3) { // System event
			if (pos >= scoreEnd) { break; }
			++pos;
		} else if (type == 4) { // Controller
			if (pos + 2 > scoreEnd) { break; }
			pos += 2;
		} else if (type == 6) { // End of score
			break;
		}
		if (hasDelay) {
			quint32 delay = 0;
			if (!readVlq(bytes, pos, scoreEnd, &delay)) { break; }
			totalTicks += delay;
		}
	}
	out.durationMs = (totalTicks * 1000) / kMusTicksPerSecond;
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Sequence format: Doom MUS (DMX, 140 Hz timing)");
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Channels: %1 primary, %2 secondary").arg(primaryCh).arg(secondaryCh);
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Instruments: %1").arg(instrCount);
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Events: %1 (%2 note-on)").arg(out.eventCount).arg(out.noteOnCount);
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Estimated duration: %1 s").arg(double(out.durationMs) / 1000.0, 0, 'f', 2);
	if (info) { *info = std::move(out); }
	return true;
}

bool inspectStandardMidi(const QByteArray& rawBytes, MidiSequenceInfo* info, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return false; };
	const bool riffWrapped = looksLikeRiffMidi(rawBytes);
	const QByteArray bytes = riffWrapped ? unwrapRiffMidi(rawBytes) : rawBytes;
	if (!looksLikeStandardMidi(bytes) || bytes.size() > kMaxMidiBytes) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Not a valid Standard MIDI File."));
	}
	const quint32 headerLen = qFromBigEndian<quint32>(bytes.constData() + 4);
	if (headerLen < 6 || 8 + qsizetype(headerLen) > bytes.size()) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Standard MIDI header is truncated."));
	}
	MidiSequenceInfo out;
	out.isMus = false;
	out.smfFormat = qFromBigEndian<quint16>(bytes.constData() + 8);
	out.trackCount = qFromBigEndian<quint16>(bytes.constData() + 10);
	const quint16 rawDiv = qFromBigEndian<quint16>(bytes.constData() + 12);
	const bool smpte = (rawDiv & 0x8000u) != 0;
	out.division = smpte ? int(rawDiv & 0x7fffu) : std::max<int>(1, int(rawDiv));

	qint64 maxTrackTicks = 0;
	quint32 lastTempoUs = 500000u; // 120 BPM default
	QSet<int> patches;
	qsizetype cursor = 8 + qsizetype(headerLen);
	for (int t = 0; t < out.trackCount && cursor + 8 <= bytes.size(); ++t) {
		const QByteArray id = bytes.mid(cursor, 4);
		const quint32 len = qFromBigEndian<quint32>(bytes.constData() + cursor + 4);
		cursor += 8;
		const qsizetype trackEnd = std::min<qsizetype>(bytes.size(), cursor + qsizetype(len));
		if (id != "MTrk") {
			cursor = trackEnd;
			continue;
		}
		qsizetype pos = cursor;
		qint64 tick = 0;
		uchar runningStatus = 0;
		while (pos < trackEnd && out.eventCount < kMaxMidiEvents) {
			quint32 delta = 0;
			if (!readVlq(bytes, pos, trackEnd, &delta)) { break; }
			tick += delta;
			if (pos >= trackEnd) { break; }
			uchar status = uchar(bytes.at(pos));
			if (status & 0x80u) {
				++pos;
				if (status < 0xf0u) { runningStatus = status; }
			} else {
				if (runningStatus == 0) { break; }
				status = runningStatus;
			}
			++out.eventCount;
			if (status == 0xffu) {
				if (pos >= trackEnd) { break; }
				const uchar metaType = uchar(bytes.at(pos++));
				quint32 metaLen = 0;
				if (!readVlq(bytes, pos, trackEnd, &metaLen) || pos + qsizetype(metaLen) > trackEnd) { break; }
				if (metaType == 0x51u && metaLen == 3) {
					lastTempoUs = (quint32(uchar(bytes[pos])) << 16) | (quint32(uchar(bytes[pos + 1])) << 8) | quint32(uchar(bytes[pos + 2]));
				}
				pos += qsizetype(metaLen);
				if (metaType == 0x2fu) { break; }
			} else if (status == 0xf0u || status == 0xf7u) {
				quint32 sysexLen = 0;
				if (!readVlq(bytes, pos, trackEnd, &sysexLen) || pos + qsizetype(sysexLen) > trackEnd) { break; }
				pos += qsizetype(sysexLen);
			} else {
				const uchar kind = status & 0xf0u;
				if (kind == 0xc0u || kind == 0xd0u) {
					if (pos >= trackEnd) { break; }
					const uchar d1 = uchar(bytes.at(pos++));
					if (kind == 0xc0u) { patches.insert(d1); }
				} else {
					if (pos + 2 > trackEnd) { break; }
					const uchar d1 = uchar(bytes.at(pos++));
					const uchar d2 = uchar(bytes.at(pos++));
					Q_UNUSED(d1);
					if (kind == 0x90u && d2 > 0) { ++out.noteOnCount; }
				}
			}
		}
		maxTrackTicks = std::max(maxTrackTicks, tick);
		cursor = trackEnd;
	}
	out.instruments = QVector<int>(patches.begin(), patches.end());
	std::sort(out.instruments.begin(), out.instruments.end());
	out.instrumentCount = int(out.instruments.size());
	if (!smpte && out.division > 0) {
		out.durationMs = qint64(std::llround(double(maxTrackTicks) * double(lastTempoUs) / (double(out.division) * 1000.0)));
	}
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Sequence format: Standard MIDI File (SMF format %1)").arg(out.smfFormat);
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Tracks: %1 · Division: %2 ticks/quarter").arg(out.trackCount).arg(out.division);
	out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Programs: %1 · Events: %2 (%3 note-on)").arg(out.instrumentCount).arg(out.eventCount).arg(out.noteOnCount);
	if (out.durationMs > 0) {
		out.detailLines << QCoreApplication::translate("SlopStudioAudio", "Estimated duration: %1 s").arg(double(out.durationMs) / 1000.0, 0, 'f', 2);
	}
	if (info) { *info = std::move(out); }
	return true;
}

QByteArray convertDoomMusToMidi(const QByteArray& musBytes, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return QByteArray(); };
	if (!looksLikeDoomMus(musBytes) || musBytes.size() > kMaxMidiBytes) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Input is not a valid Doom MUS lump."));
	}
	const quint16 scoreLen = qFromLittleEndian<quint16>(musBytes.constData() + 4);
	const quint16 scoreStart = qFromLittleEndian<quint16>(musBytes.constData() + 6);
	if (scoreStart < 16 || scoreStart > musBytes.size()) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Doom MUS score offset is invalid."));
	}
	const qsizetype scoreEnd = std::min<qsizetype>(musBytes.size(), qsizetype(scoreStart) + scoreLen);

	QByteArray track;
	track.reserve(musBytes.size() * 2 + 64);
	// Tempo meta-event: 500,000 us/quarter with division=70 -> 140 ticks/sec exact!
	track.append("\x00\xff\x51\x03\x07\xa1\x20", 7);

	std::array<uchar, 16> channelVolume{};
	channelVolume.fill(100);
	quint32 pendingDelta = 0;
	qsizetype pos = scoreStart;
	int events = 0;
	while (pos < scoreEnd && events < kMaxMidiEvents) {
		const uchar desc = uchar(musBytes.at(pos++));
		const bool hasDelay = (desc & 0x80u) != 0;
		const int type = (desc >> 4) & 0x07;
		const int midiCh = mapMusChannelToMidi(desc & 0x0f);
		++events;

		const auto emitEvent2 = [&](uchar status, uchar d1) {
			appendVlq(track, pendingDelta); pendingDelta = 0;
			track.append(char(status)); track.append(char(d1 & 0x7fu));
		};
		const auto emitEvent3 = [&](uchar status, uchar d1, uchar d2) {
			appendVlq(track, pendingDelta); pendingDelta = 0;
			track.append(char(status)); track.append(char(d1 & 0x7fu)); track.append(char(d2 & 0x7fu));
		};

		if (type == 0) { // Release note
			if (pos >= scoreEnd) { break; }
			const uchar note = uchar(musBytes.at(pos++)) & 0x7fu;
			emitEvent3(uchar(0x80u | midiCh), note, 64);
		} else if (type == 1) { // Play note
			if (pos >= scoreEnd) { break; }
			const uchar noteByte = uchar(musBytes.at(pos++));
			if ((noteByte & 0x80u) != 0) {
				if (pos >= scoreEnd) { break; }
				channelVolume[midiCh] = uchar(musBytes.at(pos++)) & 0x7fu;
			}
			emitEvent3(uchar(0x90u | midiCh), noteByte & 0x7fu, channelVolume[midiCh]);
		} else if (type == 2) { // Pitch bend (0..255 -> 0..16383)
			if (pos >= scoreEnd) { break; }
			const int wheel = int(uchar(musBytes.at(pos++))) * 64;
			emitEvent3(uchar(0xe0u | midiCh), uchar(wheel & 0x7f), uchar((wheel >> 7) & 0x7f));
		} else if (type == 3) { // System event
			if (pos >= scoreEnd) { break; }
			const int sys = int(uchar(musBytes.at(pos++)));
			if (sys >= 10 && sys <= 14) {
				emitEvent3(uchar(0xb0u | midiCh), uchar(kMusToMidiController[sys]), 0);
			}
		} else if (type == 4) { // Controller / program change
			if (pos + 2 > scoreEnd) { break; }
			const int ctrl = int(uchar(musBytes.at(pos++)));
			const uchar val = uchar(musBytes.at(pos++)) & 0x7fu;
			if (ctrl == 0) {
				emitEvent2(uchar(0xc0u | midiCh), val);
			} else if (ctrl >= 1 && ctrl <= 9) {
				emitEvent3(uchar(0xb0u | midiCh), uchar(kMusToMidiController[ctrl]), val);
			}
		} else if (type == 6) { // End of score
			break;
		}
		if (hasDelay) {
			quint32 delay = 0;
			if (!readVlq(musBytes, pos, scoreEnd, &delay)) { break; }
			pendingDelta += delay;
		}
	}
	// End of track
	appendVlq(track, pendingDelta);
	track.append("\xff\x2f\x00", 3);

	QByteArray midi;
	midi.reserve(22 + track.size());
	midi.append("MThd", 4);
	appendBe32(midi, 6u);
	appendBe16(midi, 0u);  // SMF format 0
	appendBe16(midi, 1u);  // 1 track
	appendBe16(midi, 70u); // 70 ticks/quarter @ 500,000 us/quarter = 140 Hz
	midi.append("MTrk", 4);
	appendBe32(midi, quint32(track.size()));
	midi.append(track);
	return midi;
}

QByteArray convertMidiToDoomMus(const QByteArray& rawMidiBytes, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return QByteArray(); };
	const QByteArray midiBytes = looksLikeRiffMidi(rawMidiBytes) ? unwrapRiffMidi(rawMidiBytes) : rawMidiBytes;
	if (!looksLikeStandardMidi(midiBytes) || midiBytes.size() > kMaxMidiBytes) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Input is not a valid Standard MIDI File."));
	}
	const quint32 headerLen = qFromBigEndian<quint32>(midiBytes.constData() + 4);
	if (headerLen < 6 || 8 + qsizetype(headerLen) > midiBytes.size()) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Standard MIDI header is truncated."));
	}
	const quint16 trackCount = qFromBigEndian<quint16>(midiBytes.constData() + 10);
	const quint16 rawDiv = qFromBigEndian<quint16>(midiBytes.constData() + 12);
	if ((rawDiv & 0x8000u) != 0 || rawDiv == 0) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "SMPTE-timed MIDI files cannot be converted to Doom MUS."));
	}
	const double division = double(rawDiv);

	struct RawEvent {
		qint64 tick = 0;
		int order = 0;
		uchar status = 0;
		uchar d1 = 0;
		uchar d2 = 0;
		quint32 tempoUs = 0; // non-zero for tempo meta events
	};
	QVector<RawEvent> events;
	qsizetype cursor = 8 + qsizetype(headerLen);
	int order = 0;
	for (int t = 0; t < trackCount && cursor + 8 <= midiBytes.size(); ++t) {
		const QByteArray id = midiBytes.mid(cursor, 4);
		const quint32 len = qFromBigEndian<quint32>(midiBytes.constData() + cursor + 4);
		cursor += 8;
		const qsizetype trackEnd = std::min<qsizetype>(midiBytes.size(), cursor + qsizetype(len));
		if (id != "MTrk") { cursor = trackEnd; continue; }
		qsizetype pos = cursor;
		qint64 tick = 0;
		uchar runningStatus = 0;
		while (pos < trackEnd && events.size() < kMaxMidiEvents) {
			quint32 delta = 0;
			if (!readVlq(midiBytes, pos, trackEnd, &delta)) { break; }
			tick += delta;
			if (pos >= trackEnd) { break; }
			uchar status = uchar(midiBytes.at(pos));
			if (status & 0x80u) {
				++pos;
				if (status < 0xf0u) { runningStatus = status; }
			} else {
				if (runningStatus == 0) { break; }
				status = runningStatus;
			}
			if (status == 0xffu) {
				if (pos >= trackEnd) { break; }
				const uchar metaType = uchar(midiBytes.at(pos++));
				quint32 metaLen = 0;
				if (!readVlq(midiBytes, pos, trackEnd, &metaLen) || pos + qsizetype(metaLen) > trackEnd) { break; }
				if (metaType == 0x51u && metaLen == 3) {
					const quint32 tempo = (quint32(uchar(midiBytes[pos])) << 16) | (quint32(uchar(midiBytes[pos + 1])) << 8) | quint32(uchar(midiBytes[pos + 2]));
					events.push_back({tick, order++, 0xffu, 0, 0, std::max<quint32>(1000u, tempo)});
				}
				pos += qsizetype(metaLen);
				if (metaType == 0x2fu) { break; }
			} else if (status == 0xf0u || status == 0xf7u) {
				quint32 sysexLen = 0;
				if (!readVlq(midiBytes, pos, trackEnd, &sysexLen) || pos + qsizetype(sysexLen) > trackEnd) { break; }
				pos += qsizetype(sysexLen);
			} else {
				const uchar kind = status & 0xf0u;
				if (kind == 0xc0u || kind == 0xd0u) {
					if (pos >= trackEnd) { break; }
					const uchar d1 = uchar(midiBytes.at(pos++));
					if (kind == 0xc0u) { events.push_back({tick, order++, status, d1, 0, 0}); }
				} else {
					if (pos + 2 > trackEnd) { break; }
					const uchar d1 = uchar(midiBytes.at(pos++));
					const uchar d2 = uchar(midiBytes.at(pos++));
					events.push_back({tick, order++, status, d1, d2, 0});
				}
			}
		}
		cursor = trackEnd;
	}
	std::stable_sort(events.begin(), events.end(), [](const RawEvent& a, const RawEvent& b) {
		return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
	});

	QByteArray score;
	score.reserve(std::min<qsizetype>(65535, events.size() * 4 + 16));
	std::array<uchar, 16> lastVol{};
	lastVol.fill(255);
	QSet<int> primaryChannels, secondaryChannels, instruments;
	double currentTempoUs = 500000.0;
	qint64 prevMidiTick = 0;
	double accumSeconds = 0.0;
	qint64 lastMusTick = 0;

	struct PendingMusEvent {
		uchar header = 0;
		uchar data[2]{0, 0};
		int dataLen = 0;
	};
	bool hasPending = false;
	PendingMusEvent pending;

	const auto flushPending = [&](quint32 delayTicks) {
		if (!hasPending) { return; }
		uchar header = pending.header;
		if (delayTicks > 0) { header |= 0x80u; }
		score.append(char(header));
		for (int i = 0; i < pending.dataLen; ++i) { score.append(char(pending.data[i])); }
		if (delayTicks > 0) { appendVlq(score, delayTicks); }
		hasPending = false;
	};

	for (const RawEvent& ev : events) {
		if (ev.tick > prevMidiTick) {
			accumSeconds += double(ev.tick - prevMidiTick) * (currentTempoUs / (division * 1000000.0));
			prevMidiTick = ev.tick;
		}
		if (ev.tempoUs > 0) {
			currentTempoUs = double(ev.tempoUs);
			continue;
		}
		const int midiCh = ev.status & 0x0f;
		const int musCh = mapMidiChannelToMus(midiCh);
		const uchar kind = ev.status & 0xf0u;

		PendingMusEvent next;
		bool valid = false;
		if (kind == 0x80u || (kind == 0x90u && ev.d2 == 0)) {
			next.header = uchar((0 << 4) | musCh);
			next.data[0] = ev.d1 & 0x7fu;
			next.dataLen = 1;
			valid = true;
		} else if (kind == 0x90u) {
			next.header = uchar((1 << 4) | musCh);
			const uchar vel = ev.d2 & 0x7fu;
			if (lastVol[musCh] != vel) {
				next.data[0] = uchar((ev.d1 & 0x7fu) | 0x80u);
				next.data[1] = vel;
				next.dataLen = 2;
				lastVol[musCh] = vel;
			} else {
				next.data[0] = ev.d1 & 0x7fu;
				next.dataLen = 1;
			}
			if (musCh == 15) { instruments.insert(100 + int(ev.d1 & 0x7fu)); }
			valid = true;
		} else if (kind == 0xe0u) {
			const int wheel14 = (int(ev.d2 & 0x7fu) << 7) | int(ev.d1 & 0x7fu);
			next.header = uchar((2 << 4) | musCh);
			next.data[0] = uchar(std::clamp(wheel14 / 64, 0, 255));
			next.dataLen = 1;
			valid = true;
		} else if (kind == 0xc0u) {
			next.header = uchar((4 << 4) | musCh);
			next.data[0] = 0;
			next.data[1] = ev.d1 & 0x7fu;
			next.dataLen = 2;
			instruments.insert(int(ev.d1 & 0x7fu));
			valid = true;
		} else if (kind == 0xb0u) {
			const int musCtrl = mapMidiControllerToMus(ev.d1 & 0x7fu);
			if (musCtrl >= 10 && musCtrl <= 14) {
				next.header = uchar((3 << 4) | musCh);
				next.data[0] = uchar(musCtrl);
				next.dataLen = 1;
				valid = true;
			} else if (musCtrl >= 1 && musCtrl <= 9) {
				next.header = uchar((4 << 4) | musCh);
				next.data[0] = uchar(musCtrl);
				next.data[1] = ev.d2 & 0x7fu;
				next.dataLen = 2;
				valid = true;
			}
		}
		if (!valid) { continue; }
		if (musCh < 10) { primaryChannels.insert(musCh); }
		else if (musCh < 15) { secondaryChannels.insert(musCh); }

		const qint64 musTick = qint64(std::llround(accumSeconds * double(kMusTicksPerSecond)));
		const quint32 delay = musTick > lastMusTick ? quint32(std::min<qint64>(musTick - lastMusTick, 0x0fffffffll)) : 0u;
		flushPending(delay);
		lastMusTick = std::max(lastMusTick, musTick);
		pending = next;
		hasPending = true;
		if (score.size() > 65500) {
			return fail(QCoreApplication::translate("SlopStudioAudio", "The converted Doom MUS score exceeds the 65,535-byte MUS format limit."));
		}
	}
	flushPending(0);
	score.append(char(0x60)); // End of score
	if (score.size() > 65535) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The converted Doom MUS score exceeds the 65,535-byte MUS format limit."));
	}

	QVector<int> sortedInstruments(instruments.begin(), instruments.end());
	std::sort(sortedInstruments.begin(), sortedInstruments.end());
	const quint16 scoreStart = quint16(16 + sortedInstruments.size() * 2);

	QByteArray mus;
	mus.reserve(scoreStart + score.size());
	mus.append("MUS\x1a", 4);
	appendLe16(mus, quint16(score.size()));
	appendLe16(mus, scoreStart);
	appendLe16(mus, quint16(primaryChannels.size()));
	appendLe16(mus, quint16(secondaryChannels.size()));
	appendLe16(mus, quint16(sortedInstruments.size()));
	appendLe16(mus, 0u); // reserved
	for (int patch : sortedInstruments) {
		appendLe16(mus, quint16(patch));
	}
	mus.append(score);
	return mus;
}

// ---------------------------------------------------------------------------
// Miles Sound System Extended MIDI (.xmi: FORM XDIR/XMID -> EVNT)
// ---------------------------------------------------------------------------

namespace {

bool extractXmiEventChunk(const QByteArray& bytes, QByteArray* evntOut, int* sequenceCountOut)
{
	if (evntOut) { evntOut->clear(); }
	if (sequenceCountOut) { *sequenceCountOut = 0; }
	if (bytes.size() < 12) { return false; }

	// Walk top-level and nested IFF containers (FORM / CAT ) looking for INFO and EVNT.
	int seqCount = 0;
	QByteArray foundEvnt;
	const auto scanContainer = [&](auto&& self, qsizetype start, qsizetype end, int depth) -> void {
		if (depth > 8) { return; }
		qsizetype pos = start;
		while (pos + 8 <= end) {
			const QByteArray id = bytes.mid(pos, 4);
			const quint32 sz = qFromBigEndian<quint32>(bytes.constData() + pos + 4);
			const qsizetype payload = pos + 8;
			const qsizetype chunkEnd = std::min<qsizetype>(end, payload + qsizetype(sz));
			if ((id == "FORM" || id == "CAT ") && payload + 4 <= chunkEnd) {
				const QByteArray formType = bytes.mid(payload, 4);
				if (formType == "XDIR" || formType == "XMID") {
					self(self, payload + 4, chunkEnd, depth + 1);
				}
			} else if (id == "INFO" && payload + 2 <= chunkEnd) {
				seqCount = int(qFromLittleEndian<quint16>(bytes.constData() + payload));
			} else if (id == "EVNT" && foundEvnt.isEmpty() && chunkEnd > payload) {
				foundEvnt = bytes.mid(payload, chunkEnd - payload);
			}
			const qsizetype step = 8 + qsizetype(sz) + (sz & 1u);
			if (step <= 0 || pos + step <= pos) { break; }
			pos += step;
		}
	};
	scanContainer(scanContainer, 0, bytes.size(), 0);
	if (sequenceCountOut) { *sequenceCountOut = std::max(1, seqCount); }
	if (evntOut) { *evntOut = std::move(foundEvnt); }
	return evntOut ? !evntOut->isEmpty() : false;
}

} // namespace

bool looksLikeXmi(const QByteArray& bytes)
{
	if (bytes.size() < 12 || !bytes.startsWith("FORM")) {
		return false;
	}
	const QByteArray formType = bytes.mid(8, 4);
	return formType == "XDIR" || formType == "XMID";
}

QByteArray convertXmiToMidi(const QByteArray& xmiBytes, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [&](const QString& msg) { if (error) { *error = msg; } return QByteArray(); };
	if (!looksLikeXmi(xmiBytes) || xmiBytes.size() > kMaxMidiBytes) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "Input is not a valid Miles Sound System XMI file."));
	}
	QByteArray evnt;
	int seqCount = 1;
	if (!extractXmiEventChunk(xmiBytes, &evnt, &seqCount) || evnt.isEmpty()) {
		return fail(QCoreApplication::translate("SlopStudioAudio", "The XMI container does not include an EVNT sequence chunk."));
	}

	struct XmiMidiEvent {
		qint64 tick = 0;
		int order = 0;
		QByteArray payload;
	};
	QVector<XmiMidiEvent> events;
	int order = 0;
	qint64 tick = 0;
	qsizetype pos = 0;
	const qsizetype end = evnt.size();

	while (pos < end && events.size() < kMaxMidiEvents) {
		const uchar b = uchar(evnt.at(pos));
		// XMI intervals: consecutive bytes < 0x80 are summed directly (120 ticks/second).
		if (b < 0x80u) {
			quint32 delay = 0;
			while (pos < end && uchar(evnt.at(pos)) < 0x80u) {
				delay += uchar(evnt.at(pos++));
			}
			tick += delay;
			continue;
		}
		++pos;
		if (b == 0xffu) {
			if (pos >= end) { break; }
			const uchar metaType = uchar(evnt.at(pos++));
			quint32 metaLen = 0;
			if (!readVlq(evnt, pos, end, &metaLen) || pos + qsizetype(metaLen) > end) { break; }
			if (metaType == 0x2fu) {
				break; // End of track
			}
			// Preserve non-tempo meta events (XMI uses fixed 120 Hz clock).
			if (metaType != 0x51u) {
				QByteArray p;
				p.append(char(0xff));
				p.append(char(metaType));
				appendVlq(p, metaLen);
				p.append(evnt.constData() + pos, qsizetype(metaLen));
				events.push_back({tick, order++, std::move(p)});
			}
			pos += qsizetype(metaLen);
		} else if (b == 0xf0u || b == 0xf7u) {
			quint32 sxLen = 0;
			if (!readVlq(evnt, pos, end, &sxLen) || pos + qsizetype(sxLen) > end) { break; }
			pos += qsizetype(sxLen);
		} else {
			const uchar kind = b & 0xf0u;
			const uchar ch = b & 0x0fu;
			if (kind == 0x90u) {
				if (pos + 2 > end) { break; }
				const uchar note = uchar(evnt.at(pos++)) & 0x7fu;
				const uchar vel = uchar(evnt.at(pos++)) & 0x7fu;
				quint32 dur = 0;
				if (!readVlq(evnt, pos, end, &dur)) { break; }
				QByteArray on;
				on.append(char(b)); on.append(char(note)); on.append(char(vel));
				events.push_back({tick, order++, std::move(on)});
				QByteArray off;
				off.append(char(0x80u | ch)); off.append(char(note)); off.append(char(0));
				events.push_back({tick + qint64(dur), order++, std::move(off)});
			} else if (kind == 0xc0u || kind == 0xd0u) {
				if (pos >= end) { break; }
				const uchar d1 = uchar(evnt.at(pos++)) & 0x7fu;
				QByteArray p;
				p.append(char(b)); p.append(char(d1));
				events.push_back({tick, order++, std::move(p)});
			} else if (kind >= 0x80u && kind <= 0xe0u) {
				if (pos + 2 > end) { break; }
				const uchar d1 = uchar(evnt.at(pos++)) & 0x7fu;
				const uchar d2 = uchar(evnt.at(pos++)) & 0x7fu;
				QByteArray p;
				p.append(char(b)); p.append(char(d1)); p.append(char(d2));
				events.push_back({tick, order++, std::move(p)});
			}
		}
	}

	std::stable_sort(events.begin(), events.end(), [](const XmiMidiEvent& a, const XmiMidiEvent& b) {
		return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
	});

	QByteArray track;
	track.reserve(events.size() * 5 + 32);
	// Fixed 120 Hz clock: 500,000 us/quarter with division=60 -> 120 ticks/sec exact.
	track.append("\x00\xff\x51\x03\x07\xa1\x20", 7);
	qint64 prevTick = 0;
	for (const XmiMidiEvent& ev : events) {
		const quint32 delta = ev.tick > prevTick ? quint32(std::min<qint64>(ev.tick - prevTick, 0x0fffffffll)) : 0u;
		appendVlq(track, delta);
		track.append(ev.payload);
		prevTick = std::max(prevTick, ev.tick);
	}
	appendVlq(track, 0u);
	track.append("\xff\x2f\x00", 3);

	QByteArray midi;
	midi.reserve(22 + track.size());
	midi.append("MThd", 4);
	appendBe32(midi, 6u);
	appendBe16(midi, 0u);  // SMF format 0
	appendBe16(midi, 1u);  // 1 track
	appendBe16(midi, 60u); // 60 ticks/quarter @ 120 BPM = 120 Hz
	midi.append("MTrk", 4);
	appendBe32(midi, quint32(track.size()));
	midi.append(track);
	return midi;
}

bool inspectXmi(const QByteArray& bytes, MidiSequenceInfo* info, QString* error)
{
	if (error) { error->clear(); }
	QString convErr;
	const QByteArray midi = convertXmiToMidi(bytes, &convErr);
	if (midi.isEmpty()) {
		if (error) { *error = convErr; }
		return false;
	}
	MidiSequenceInfo out;
	if (!inspectStandardMidi(midi, &out, error)) {
		return false;
	}
	QByteArray evnt;
	int seqCount = 1;
	extractXmiEventChunk(bytes, &evnt, &seqCount);
	out.detailLines.prepend(QCoreApplication::translate("SlopStudioAudio", "Sequence format: Miles Sound System XMI (120 Hz, %1 sequence(s))").arg(seqCount));
	if (info) { *info = std::move(out); }
	return true;
}

} // namespace slopstudio
