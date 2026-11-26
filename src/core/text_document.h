#pragma once

#include <QByteArray>
#include <QString>
#include <QStringView>
#include <QVector>

#include <optional>

namespace slopstudio {

// Latin1 is the lossless 8-bit mode (ISO-8859-1): each byte is one character
// and saves back byte for byte. Detection picks it for files that are not
// valid UTF-8 and have no BOM, such as QuakeC "gold text" or cp1252 comments.
// Cp437 is the DOS code page of Doom-era DEHACKED patches, readmes and
// configs (box drawing, accented letters, Greek and maths signs): also one
// byte per character and lossless both ways, but only ever chosen (Reopen
// with Encoding, --encoding cp437), never detected, since every byte
// sequence is valid CP437.
enum class TextEncoding { Utf8, Utf16LittleEndian, Utf16BigEndian, Latin1, Cp437 };
// The 8-bit modes (ISO-8859-1 and CP437): one byte per character, no BOM,
// and some characters they cannot store.
[[nodiscard]] constexpr bool textEncodingIsEightBit(TextEncoding encoding)
{
	return encoding == TextEncoding::Latin1 || encoding == TextEncoding::Cp437;
}
enum class TextLineEnding { Lf, CrLf, Cr, ParagraphSeparator };

inline constexpr qint64 textDocumentByteLimit = 4ll * 1024 * 1024;

// The source snapshot is immutable while editing. Text uses LF for paragraph
// boundaries; soft Unicode line separators and non-breaking spaces stay intact.
struct TextFileDocument {
	QString path;
	QString resolvedPath;
	QString text;
	QByteArray originalBytes;
	QByteArray sha256;
	TextEncoding encoding = TextEncoding::Utf8;
	bool byteOrderMark = false;
	QVector<TextLineEnding> lineEndings;
	TextLineEnding preferredLineEnding = TextLineEnding::Lf;
	// Read in an encoding the user chose (readTextFileAs: Reopen with
	// Encoding, --encoding) rather than detected. A reload from disk should
	// keep the encoding when this is set; a re-decode after a save carries it
	// over, as decodeTextFileAs itself leaves it false.
	bool encodingForced = false;
	// A trailing DOS end-of-file byte (0x1A) is kept out of the text and is
	// written back on save.
	bool endOfFileMarker = false;
	// Set by convertTextLineEndings and convertTextEncoding: the next save
	// writes the new format even when the text is unchanged.
	bool formatConverted = false;
	bool readable = false;
	bool truncated = false;
	QString error;
	[[nodiscard]] bool editable() const { return readable && error.isEmpty() && !truncated; }
};

struct TextFileSaveResult {
	bool succeeded = false;
	bool dryRun = true;
	bool changed = false;
	bool conflict = false;
	bool canRecreate = false;
	qint64 bytesWritten = 0;
	QByteArray currentSha256;
	QByteArray outputSha256;
	QByteArray outputBytes;
	QString error;
};

// Inspect before asking to overwrite. The destination snapshot is independent
// of the source: Save As must still work if the original file disappeared.
struct TextFileWriteTarget {
	QString path;
	QString resolvedPath;
	bool existed = false;
	QByteArray sha256;
	QString error;
	[[nodiscard]] bool isValid() const { return !path.isEmpty() && !resolvedPath.isEmpty() && error.isEmpty(); }
};

// Non-overlapping edits in ascending, normalized UTF-16 document offsets.
struct TextFileEdit {
	qsizetype offset = 0;
	qsizetype length = 0;
	QString replacement;
};

// Detects the encoding: a UTF-8 or UTF-16 BOM, then valid UTF-8, then the
// lossless 8-bit mode. UTF-32, an odd UTF-16 payload and control characters
// (NUL included) give a read-only preview with an error.
TextFileDocument decodeTextFile(const QByteArray& bytes);
// Decodes in the given encoding without detection; a BOM that matches the
// encoding is honoured (ISO-8859-1 never has one). Every re-decode of bytes
// this module encoded must use this with the source's encoding, or a Latin-1
// file whose new bytes happen to be valid UTF-8 would flip to UTF-8.
TextFileDocument decodeTextFileAs(const QByteArray& bytes, TextEncoding encoding);
TextFileDocument readTextFile(const QString& path);
// As readTextFile, in the given encoding; sets encodingForced.
TextFileDocument readTextFileAs(const QString& path, TextEncoding encoding);
// The offset of the first character the encoding cannot store, or -1. Only
// the 8-bit modes have such characters: anything above U+00FF in
// ISO-8859-1, anything outside its 256-character table in CP437.
qsizetype firstUnencodableCharacter(TextEncoding encoding, QStringView text);
// "Line 12, column 8: ..." for the character at offset (LF-normalised text).
QString unencodableCharacterMessage(TextEncoding encoding, QStringView text, qsizetype offset);
// The characters an 8-bit document stores as bytes 0x80-0xFF (U+0080-U+00FF
// in ISO-8859-1; the accented letters, box drawing and signs of CP437).
qsizetype textHighByteCount(const TextFileDocument& document);
// The next save writes every paragraph boundary with ending. The disk
// snapshot (bytes and hash) stays the conflict baseline.
void convertTextLineEndings(TextFileDocument* document, TextLineEnding ending);
// The next save (or Save As) writes the text in encoding, without a BOM.
// Line endings and the end-of-file marker are kept.
void convertTextEncoding(TextFileDocument* document, TextEncoding encoding);
// Quake's console font draws bytes 0x80-0xFF as the "gold" copies of
// 0x00-0x7F. Flips U+0020-U+007F and U+00A0-U+00FF by 0x80; other characters
// (line breaks, controls, U+0080-U+009F glyphs and anything above U+00FF)
// stay as they are. *changed receives the number of characters flipped.
QString toggleQuakeGoldText(QStringView text, qsizetype* changed = nullptr);
// "utf-8"/"utf8", "latin-1"/"latin1"/"iso-8859-1" and "cp437"/"ibm437"/"437"
// (any case); nullopt for anything else, including "auto".
std::optional<TextEncoding> textEncodingFromName(const QString& name);
// Matched lines keep their separators. Changed runs reuse their corresponding
// separators; additional lines use the most common source ending (first on ties).
// Normalized text controls whether there is a final newline.
bool encodeTextFile(const TextFileDocument& source, const QString& text, QByteArray* bytes, QString* error = nullptr);
// Exact ranges preserve all untouched separators, including repeated lines.
// New paragraph boundaries use the source's preferred separator.
bool encodeTextFileEdits(const TextFileDocument& source, const QVector<TextFileEdit>& edits,
	QByteArray* bytes, QString* text = nullptr, QString* error = nullptr);
// Expected hash defaults to the source snapshot. An explicit hash permits a
// separately reviewed overwrite, still checked before the atomic commit.
// Recreating a missing source needs a snapshot and explicit approval. It never
// overwrites a file that reappears or follows a changed parent/link resolution.
TextFileSaveResult saveTextFile(const TextFileDocument& source, const QString& text, bool dryRun = true,
	const QByteArray& expectedSha256 = {}, bool recreateMissing = false);
// Same atomic/hash-guarded save boundary, with exact unchanged line separators.
TextFileSaveResult saveTextFileEdits(const TextFileDocument& source, const QVector<TextFileEdit>& edits, bool dryRun = true,
	const QByteArray& expectedSha256 = {});
TextFileWriteTarget inspectTextWriteTarget(const QString& path);
// Existing destinations require caller-reviewed approval of this snapshot.
// A missing destination must remain missing; a changed target is never adopted.
TextFileSaveResult saveTextFileAs(const TextFileDocument& source, const QString& text,
	const TextFileWriteTarget& target, bool dryRun = true);
// The stable technical name ("UTF-8", "ISO-8859-1", "CP437"), used in JSON
// reports, recovery records and the session.
QString textEncodingName(TextEncoding encoding);
// The translated label for menus and the readout ("8-bit (ISO-8859-1)",
// "DOS (CP437)").
QString textEncodingLabel(TextEncoding encoding);
QString textLineEndingName(TextLineEnding ending);
QString textFileFormatLabel(const TextFileDocument& document);

} // namespace slopstudio
