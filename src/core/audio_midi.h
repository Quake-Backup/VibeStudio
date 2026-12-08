#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

// Doom MUS (DMX) and Standard MIDI File (SMF) inspection and bidirectional
// conversion, derived from the public Doom Wiki MUS specification and the
// Standard MIDI File 1.0 specification (see docs/CREDITS.md).
struct MidiSequenceInfo {
	bool isMus = false;
	int smfFormat = 0;       // 0, 1, or 2 for SMF
	int trackCount = 0;
	int division = 0;        // ticks per quarter note (SMF) or 140 Hz (MUS)
	int primaryChannels = 0;
	int secondaryChannels = 0;
	int instrumentCount = 0;
	int noteOnCount = 0;
	int eventCount = 0;
	qint64 durationMs = 0;
	QVector<int> instruments;
	QStringList detailLines;
};

bool looksLikeDoomMus(const QByteArray& bytes);
bool looksLikeRiffMidi(const QByteArray& bytes);
QByteArray unwrapRiffMidi(const QByteArray& bytes);
bool looksLikeStandardMidi(const QByteArray& bytes);
bool inspectDoomMus(const QByteArray& bytes, MidiSequenceInfo* info, QString* error = nullptr);
bool inspectStandardMidi(const QByteArray& bytes, MidiSequenceInfo* info, QString* error = nullptr);

// Converts a Doom MUS lump into a Standard MIDI File (SMF format 0, 140 Hz timing).
QByteArray convertDoomMusToMidi(const QByteArray& musBytes, QString* error = nullptr);
// Converts a Standard MIDI File (format 0 or 1) into a Doom MUS lump.
QByteArray convertMidiToDoomMus(const QByteArray& midiBytes, QString* error = nullptr);

// Miles Sound System Extended MIDI (.xmi: FORM XDIR/XMID + EVNT) inspection and
// conversion to Standard MIDI File (SMF format 0, 120 Hz fixed clock).
bool looksLikeXmi(const QByteArray& bytes);
bool inspectXmi(const QByteArray& bytes, MidiSequenceInfo* info, QString* error = nullptr);
QByteArray convertXmiToMidi(const QByteArray& xmiBytes, QString* error = nullptr);

} // namespace slopstudio
