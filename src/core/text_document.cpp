#include "core/text_document.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QStringConverter>

#include <algorithm>
#include <array>
#include <functional>

namespace slopstudio {
namespace {

QByteArray hash(const QByteArray& bytes)
{
	return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

QString endingText(TextLineEnding ending)
{
	switch (ending) {
	case TextLineEnding::CrLf: return QStringLiteral("\r\n");
	case TextLineEnding::Cr: return QStringLiteral("\r");
	case TextLineEnding::ParagraphSeparator: return QString(QChar(0x2029));
	case TextLineEnding::Lf: return QStringLiteral("\n");
	}
	return QStringLiteral("\n");
}

// Only the Unicode encodings go through Qt's converters; the 8-bit modes
// convert themselves (QString::fromLatin1 and the CP437 table below).
QStringConverter::Encoding converterEncoding(TextEncoding encoding)
{
	switch (encoding) {
	case TextEncoding::Utf16LittleEndian: return QStringConverter::Utf16LE;
	case TextEncoding::Utf16BigEndian: return QStringConverter::Utf16BE;
	case TextEncoding::Latin1:
	case TextEncoding::Cp437: return QStringConverter::Latin1;
	case TextEncoding::Utf8: return QStringConverter::Utf8;
	}
	return QStringConverter::Utf8;
}

QByteArray byteOrderMarkBytes(TextEncoding encoding)
{
	switch (encoding) {
	case TextEncoding::Utf8: return QByteArray::fromHex("efbbbf");
	case TextEncoding::Utf16LittleEndian: return QByteArray::fromHex("fffe");
	case TextEncoding::Utf16BigEndian: return QByteArray::fromHex("feff");
	case TextEncoding::Latin1:
	case TextEncoding::Cp437: return {};
	}
	return {};
}

// IBM PC code page 437, bytes 0x80-0xFF; bytes 0x00-0x7F are ASCII, controls
// included. The values are the Unicode Consortium's mapping table
// https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/PC/CP437.TXT
// (table version 2.00, 1996-04-24), in which the 256 bytes map to 256
// distinct characters, so CP437 text converts both ways without loss.
constexpr std::array<char16_t, 128> cp437High {
	0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7,
	0x00ea, 0x00eb, 0x00e8, 0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5,
	0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9,
	0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192,
	0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba,
	0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
	0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510,
	0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f,
	0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567,
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b,
	0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580,
	0x03b1, 0x00df, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4,
	0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6, 0x03b5, 0x2229,
	0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248,
	0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0, 0x00a0,
};

QString decodeCp437(QByteArrayView bytes)
{
	QString text(bytes.size(), Qt::Uninitialized);
	QChar* out = text.data();
	for (const char byte : bytes) {
		const auto value = static_cast<unsigned char>(byte);
		*out++ = QChar(value < 0x80 ? static_cast<char16_t>(value) : cp437High[value - 0x80]);
	}
	return text;
}

// The CP437 byte that stores character, or -1 when the table has none.
int cp437Byte(char16_t character)
{
	if (character < 0x80) { return character; }
	static const auto reverse = [] {
		std::array<std::pair<char16_t, unsigned char>, 128> sorted {};
		for (std::size_t index = 0; index < cp437High.size(); ++index) {
			sorted[index] = {cp437High[index], static_cast<unsigned char>(0x80 + index)};
		}
		std::sort(sorted.begin(), sorted.end());
		return sorted;
	}();
	const auto found = std::lower_bound(reverse.cbegin(), reverse.cend(), character,
		[](const std::pair<char16_t, unsigned char>& entry, char16_t value) { return entry.first < value; });
	return found != reverse.cend() && found->first == character ? found->second : -1;
}

// Every character must be in the table (firstUnencodableCharacter).
QByteArray encodeCp437(QStringView text)
{
	QByteArray bytes(text.size(), Qt::Uninitialized);
	for (qsizetype index = 0; index < text.size(); ++index) {
		bytes[index] = static_cast<char>(cp437Byte(text[index].unicode()));
	}
	return bytes;
}

constexpr char16_t endOfFileByte = 0x1a;

// Decodes payload in exactly one encoding. Unicode decoders must round-trip
// to the same bytes: some UTF-16 decoder paths retain an unpaired surrogate or
// omit a final odd byte without setting hasError(). The 8-bit modes map each
// byte to one character, so they always succeed.
bool decodeExactly(QByteArrayView payload, TextEncoding encoding, QString* decoded)
{
	if (encoding == TextEncoding::Latin1) { *decoded = QString::fromLatin1(payload); return true; }
	if (encoding == TextEncoding::Cp437) { *decoded = decodeCp437(payload); return true; }
	QStringDecoder decoder(converterEncoding(encoding), QStringConverter::Flag::Stateless | QStringConverter::Flag::ConvertInitialBom);
	*decoded = decoder(payload);
	QStringEncoder verifier(converterEncoding(encoding), QStringConverter::Flag::Stateless);
	const QByteArray verifiedBytes = verifier(*decoded);
	return !decoder.hasError() && decoded->isValidUtf16() && !verifier.hasError() && QByteArrayView(verifiedBytes) == payload;
}

// Normalises paragraph boundaries to LF and records the original separators.
// A final 0x1A is the DOS end-of-file marker. NUL always makes the document a
// read-only preview; so does any other control character except tab and form
// feed, unless the text is 8-bit, where bytes 0x01-0x1F are Quake's low
// console glyphs (gold brackets and digits) or DOS control codes and are kept
// as they are.
void splitParagraphs(const QString& decoded, TextFileDocument* document)
{
	const bool eightBit = textEncodingIsEightBit(document->encoding);
	document->text.clear();
	document->text.reserve(decoded.size());
	std::array<int, 4> counts {};
	for (qsizetype index = 0; index < decoded.size(); ++index) {
		const QChar character = decoded[index];
		if (character == QLatin1Char('\r') || character == QLatin1Char('\n') || character == QChar(0x2029)) {
			TextLineEnding ending = TextLineEnding::Lf;
			if (character == QLatin1Char('\r')) {
				ending = TextLineEnding::Cr;
				if (index + 1 < decoded.size() && decoded[index + 1] == QLatin1Char('\n')) { ending = TextLineEnding::CrLf; ++index; }
			} else if (character == QChar(0x2029)) { ending = TextLineEnding::ParagraphSeparator; }
			document->lineEndings.push_back(ending);
			++counts[static_cast<int>(ending)];
			document->text += QLatin1Char('\n');
		} else if (character.unicode() == endOfFileByte && index + 1 == decoded.size()) {
			document->endOfFileMarker = true;
		} else {
			document->text += character;
			if (character.unicode() < 0x20 && character != QLatin1Char('\t') && character != QLatin1Char('\f')
				&& (!eightBit || character.unicode() == 0)) {
				document->error = QCoreApplication::translate("TextDocument", "Binary control characters were found. This preview is read-only.");
			}
		}
	}
	int highest = 0;
	for (const auto ending : document->lineEndings) {
		if (counts[static_cast<int>(ending)] > highest) {
			highest = counts[static_cast<int>(ending)];
			document->preferredLineEnding = ending;
		}
	}
}

QString previewText(QByteArrayView bytes, TextEncoding encoding)
{
	if (encoding == TextEncoding::Cp437) { return decodeCp437(bytes); }
	return encoding == TextEncoding::Latin1 ? QString::fromLatin1(bytes) : QString::fromUtf8(bytes);
}

// The shared decoder. With detection, invalidError names what was tried;
// *invalidBytes reports that the bytes are not text in this encoding at all.
TextFileDocument decodeIn(const QByteArray& bytes, TextEncoding encoding, const QString& invalidError, bool* invalidBytes = nullptr)
{
	if (invalidBytes) { *invalidBytes = false; }
	TextFileDocument document;
	document.readable = true;
	document.encoding = encoding;
	if (bytes.size() > textDocumentByteLimit) {
		document.originalBytes = bytes.first(textDocumentByteLimit + 1);
		document.text = previewText(QByteArrayView(bytes).first(textDocumentByteLimit), encoding);
		document.truncated = true;
		document.error = QCoreApplication::translate("TextDocument", "Text files larger than 4 MiB are read-only.");
		return document;
	}
	document.originalBytes = bytes;
	document.sha256 = hash(bytes);
	const QByteArray mark = byteOrderMarkBytes(encoding);
	const qsizetype markBytes = !mark.isEmpty() && bytes.startsWith(mark) ? mark.size() : 0;
	document.byteOrderMark = markBytes > 0;
	QString decoded;
	if (!decodeExactly(QByteArrayView(bytes).sliced(markBytes), encoding, &decoded)) {
		// A lossy preview is read-only. Its error must be displayed by the caller.
		document.text = previewText(bytes, encoding);
		document.error = invalidError;
		if (invalidBytes) { *invalidBytes = true; }
		return document;
	}
	splitParagraphs(decoded, &document);
	return document;
}

// Restores the source's end-of-file marker and encodes. The 8-bit modes are
// checked character by character first: Qt's Latin-1 encoder substitutes '?'
// and, stateless, may not report it through hasError().
bool encodeRestored(const TextFileDocument& source, QString restored, QStringView normalized, QByteArray* encoded, QString* error)
{
	const qsizetype unencodable = firstUnencodableCharacter(source.encoding, normalized);
	if (unencodable >= 0) { if (error) { *error = unencodableCharacterMessage(source.encoding, normalized, unencodable); } return false; }
	if (source.endOfFileMarker) { restored += QChar(endOfFileByte); }
	if (!restored.isValidUtf16()) {
		if (error) { *error = QCoreApplication::translate("TextDocument", "The edited text contains invalid Unicode and cannot be saved."); }
		return false;
	}
	if (source.encoding == TextEncoding::Latin1) {
		*encoded = restored.toLatin1();
	} else if (source.encoding == TextEncoding::Cp437) {
		*encoded = encodeCp437(restored);
	} else {
		QStringEncoder encoder(converterEncoding(source.encoding), QStringConverter::Flag::Stateless);
		*encoded = encoder(restored);
		if (encoder.hasError()) {
			if (error) { *error = QCoreApplication::translate("TextDocument", "The edited text contains invalid Unicode and cannot be saved."); }
			return false;
		}
	}
	if (source.byteOrderMark) { encoded->prepend(byteOrderMarkBytes(source.encoding)); }
	return true;
}

// A bounded, monotonic line correspondence: keep common edges first, then
// locate matching middle lines in source order. There is no quadratic diff
// table even for a file containing hundreds of thousands of short lines.
QVector<int> sourceLineMapping(const QString& before, const QString& after)
{
	const auto oldLines = QStringView(before).split(QLatin1Char('\n'));
	const auto newLines = QStringView(after).split(QLatin1Char('\n'));
	const int oldCount = static_cast<int>(oldLines.size());
	const int newCount = static_cast<int>(newLines.size());
	QVector<int> mapping(newLines.size(), -1);
	int prefix = 0;
	while (prefix < oldCount && prefix < newCount && oldLines[prefix] == newLines[prefix]) {
		mapping[prefix] = prefix;
		++prefix;
	}
	int oldEnd = oldCount, newEnd = newCount;
	while (oldEnd > prefix && newEnd > prefix && oldLines[oldEnd - 1] == newLines[newEnd - 1]) {
		mapping[--newEnd] = --oldEnd;
	}
	QHash<QStringView, QVector<int>> occurrences;
	for (int line = prefix; line < oldEnd; ++line) { occurrences[oldLines[line]].push_back(line); }
	int oldStart = prefix, newStart = prefix;
	const auto pairChanged = [&](int oldStop, int newStop) {
		const int count = std::min(oldStop - oldStart, newStop - newStart);
		for (int index = 0; index < count; ++index) { mapping[newStart + index] = oldStart + index; }
	};
	for (int line = prefix; line < newEnd; ++line) {
		const auto it = occurrences.constFind(newLines[line]);
		if (it == occurrences.cend()) { continue; }
		const auto match = std::lower_bound(it->cbegin(), it->cend(), oldStart);
		if (match == it->cend()) { continue; }
		pairChanged(*match, line);
		mapping[line] = *match;
		oldStart = *match + 1;
		newStart = line + 1;
	}
	pairChanged(oldEnd, newEnd);
	return mapping;
}

bool sameResolvedFile(const QString& first, const QString& second)
{
#ifdef Q_OS_WIN
	return first.compare(second, Qt::CaseInsensitive) == 0;
#else
	return first == second;
#endif
}

} // namespace

TextFileDocument decodeTextFile(const QByteArray& bytes)
{
	if (bytes.size() <= textDocumentByteLimit
		&& (bytes.startsWith(QByteArray::fromHex("fffe0000")) || bytes.startsWith(QByteArray::fromHex("0000feff")))) {
		TextFileDocument document;
		document.readable = true;
		document.originalBytes = bytes;
		document.sha256 = hash(bytes);
		document.text = QString::fromUtf8(bytes);
		document.error = QCoreApplication::translate("TextDocument", "UTF-32 is not supported. This preview is read-only.");
		return document;
	}
	const QString invalid = QCoreApplication::translate("TextDocument", "The file is not valid UTF-8 or BOM-marked UTF-16. This preview is read-only.");
	for (const auto encoding : {TextEncoding::Utf8, TextEncoding::Utf16LittleEndian, TextEncoding::Utf16BigEndian}) {
		if (bytes.startsWith(byteOrderMarkBytes(encoding))) { return decodeIn(bytes, encoding, invalid); }
	}
	// Without a BOM, valid UTF-8 wins; anything else is 8-bit text, which
	// decodes losslessly. So is plain ASCII carrying Quake's low glyphs
	// (control bytes other than NUL), which reads the same either way.
	// Truncated previews stay UTF-8.
	bool invalidUtf8 = false;
	auto document = decodeIn(bytes, TextEncoding::Utf8, invalid, &invalidUtf8);
	if (document.truncated || document.error.isEmpty()) { return document; }
	const bool asciiGlyphs = !invalidUtf8 && !bytes.contains('\0')
		&& std::none_of(bytes.cbegin(), bytes.cend(), [](char byte) { return static_cast<unsigned char>(byte) >= 0x80; });
	return invalidUtf8 || asciiGlyphs ? decodeIn(bytes, TextEncoding::Latin1, invalid) : document;
}

TextFileDocument decodeTextFileAs(const QByteArray& bytes, TextEncoding encoding)
{
	return decodeIn(bytes, encoding, QCoreApplication::translate("TextDocument", "The file is not valid %1. This preview is read-only.").arg(textEncodingName(encoding)));
}

namespace {

TextFileDocument readTextFileWith(const QString& path, const std::function<TextFileDocument(const QByteArray&)>& decode)
{
	TextFileDocument document;
	document.path = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	document.resolvedPath = QFileInfo(document.path).canonicalFilePath();
	QFile file(document.path);
	if (document.resolvedPath.isEmpty() || !QFileInfo(document.path).isFile() || !file.open(QIODevice::ReadOnly)) {
		document.error = QCoreApplication::translate("TextDocument", "The text file could not be opened: %1").arg(file.errorString());
		return document;
	}
	const QByteArray bytes = file.read(textDocumentByteLimit + 1);
	if (file.error() != QFileDevice::NoError) {
		document.error = QCoreApplication::translate("TextDocument", "The text file could not be read: %1").arg(file.errorString());
		return document;
	}
	const QString resolved = document.resolvedPath;
	const QString absolute = document.path;
	document = decode(bytes);
	document.path = absolute;
	document.resolvedPath = resolved;
	return document;
}

} // namespace

TextFileDocument readTextFile(const QString& path)
{
	return readTextFileWith(path, [](const QByteArray& bytes) { return decodeTextFile(bytes); });
}

TextFileDocument readTextFileAs(const QString& path, TextEncoding encoding)
{
	return readTextFileWith(path, [encoding](const QByteArray& bytes) {
		auto document = decodeTextFileAs(bytes, encoding);
		document.encodingForced = true;
		return document;
	});
}

qsizetype firstUnencodableCharacter(TextEncoding encoding, QStringView text)
{
	if (encoding == TextEncoding::Latin1) {
		for (qsizetype index = 0; index < text.size(); ++index) {
			if (text[index].unicode() > 0xff) { return index; }
		}
	} else if (encoding == TextEncoding::Cp437) {
		for (qsizetype index = 0; index < text.size(); ++index) {
			if (cp437Byte(text[index].unicode()) < 0) { return index; }
		}
	}
	return -1;
}

QString unencodableCharacterMessage(TextEncoding encoding, QStringView text, qsizetype offset)
{
	offset = std::clamp<qsizetype>(offset, 0, std::max<qsizetype>(0, text.size() - 1));
	const QStringView before = text.first(std::min(offset, text.size()));
	const qsizetype line = before.count(QLatin1Char('\n')) + 1;
	const qsizetype column = offset - (before.lastIndexOf(QLatin1Char('\n')) + 1) + 1;
	char32_t codePoint = offset < text.size() ? text[offset].unicode() : 0;
	QString shown = offset < text.size() ? QString(text[offset]) : QString();
	if (offset + 1 < text.size() && text[offset].isHighSurrogate() && text[offset + 1].isLowSurrogate()) {
		codePoint = QChar::surrogateToUcs4(text[offset], text[offset + 1]);
		shown = text.sliced(offset, 2).toString();
	}
	const QString hex = QStringLiteral("%1").arg(static_cast<uint>(codePoint), 4, 16, QLatin1Char('0')).toUpper();
	return QCoreApplication::translate("TextDocument", "Line %1, column %2: '%3' (U+%4) cannot be stored in this %5 file. Remove it, or use Save As to save the file as UTF-8.")
		.arg(line).arg(column).arg(shown, hex, textEncodingLabel(encoding));
}

qsizetype textHighByteCount(const TextFileDocument& document)
{
	if (document.encoding == TextEncoding::Cp437) {
		return std::count_if(document.text.cbegin(), document.text.cend(), [](QChar character) { return cp437Byte(character.unicode()) >= 0x80; });
	}
	if (document.encoding != TextEncoding::Latin1) { return 0; }
	return std::count_if(document.text.cbegin(), document.text.cend(), [](QChar character) { return character.unicode() >= 0x80 && character.unicode() <= 0xff; });
}

void convertTextLineEndings(TextFileDocument* document, TextLineEnding ending)
{
	if (!document) { return; }
	document->lineEndings.fill(ending);
	document->preferredLineEnding = ending;
	document->formatConverted = true;
}

void convertTextEncoding(TextFileDocument* document, TextEncoding encoding)
{
	if (!document) { return; }
	document->encoding = encoding;
	document->byteOrderMark = false;
	document->formatConverted = true;
}

QString toggleQuakeGoldText(QStringView text, qsizetype* changed)
{
	QString toggled = text.toString();
	qsizetype count = 0;
	for (auto& character : toggled) {
		const char16_t unit = character.unicode();
		if ((unit >= 0x20 && unit <= 0x7f) || (unit >= 0xa0 && unit <= 0xff)) {
			character = QChar(static_cast<char16_t>(unit ^ 0x80));
			++count;
		}
	}
	if (changed) { *changed = count; }
	return toggled;
}

std::optional<TextEncoding> textEncodingFromName(const QString& name)
{
	const QString key = name.trimmed().toLower();
	if (key == QStringLiteral("utf-8") || key == QStringLiteral("utf8")) { return TextEncoding::Utf8; }
	if (key == QStringLiteral("latin-1") || key == QStringLiteral("latin1") || key == QStringLiteral("iso-8859-1")) { return TextEncoding::Latin1; }
	if (key == QStringLiteral("cp437") || key == QStringLiteral("cp-437") || key == QStringLiteral("ibm437") || key == QStringLiteral("ibm-437")
		|| key == QStringLiteral("437")) {
		return TextEncoding::Cp437;
	}
	return std::nullopt;
}

bool encodeTextFile(const TextFileDocument& source, const QString& text, QByteArray* bytes, QString* error)
{
	const auto fail = [&](const QString& message) { if (error) { *error = message; } return false; };
	if (error) { error->clear(); }
	if (!bytes) { return fail(QCoreApplication::translate("TextDocument", "No output buffer was supplied.")); }
	bytes->clear();
	if (!source.editable()) { return fail(source.error.isEmpty() ? QCoreApplication::translate("TextDocument", "This document cannot be saved.") : source.error); }
	if (text.size() > textDocumentByteLimit) { return fail(QCoreApplication::translate("TextDocument", "The edited text exceeds the 4 MiB limit.")); }
	if (text == source.text && !source.formatConverted) { *bytes = source.originalBytes; return true; }
	// Input is the normalized editor text, never a silent encoding conversion.
	if (text.contains(QLatin1Char('\r')) || text.contains(QChar(0x2029))) { return fail(QCoreApplication::translate("TextDocument", "Editor text must use LF paragraph boundaries.")); }
	const bool mixed = std::any_of(source.lineEndings.cbegin(), source.lineEndings.cend(),
		[&](TextLineEnding ending) { return ending != source.preferredLineEnding; });
	// Uniform files need no line correspondence table, even after large edits.
	const QVector<int> mapping = mixed ? sourceLineMapping(source.text, text) : QVector<int>();
	const auto lines = QStringView(text).split(QLatin1Char('\n'));
	QString restored;
	restored.reserve(text.size() + lines.size());
	for (qsizetype line = 0; line < lines.size(); ++line) {
		restored += lines[line];
		if (line + 1 < lines.size()) {
			const int original = mixed ? mapping[line] : -1;
			restored += endingText(original >= 0 && original < source.lineEndings.size()
				? source.lineEndings[original] : source.preferredLineEnding);
		}
	}
	QByteArray encoded;
	QString encodeError;
	if (!encodeRestored(source, std::move(restored), text, &encoded, &encodeError)) { return fail(encodeError); }
	if (encoded.size() > textDocumentByteLimit) { return fail(QCoreApplication::translate("TextDocument", "The encoded file exceeds the 4 MiB limit.")); }
	// This also rejects newly inserted binary controls and verifies the exact
	// decoder/encoder pair, in the source's encoding and never by detection.
	// No replacement characters can enter a saved file.
	const TextFileDocument verified = decodeTextFileAs(encoded, source.encoding);
	if (!verified.editable() || verified.text != text || verified.endOfFileMarker != source.endOfFileMarker) {
		return fail(QCoreApplication::translate("TextDocument", "The edited text cannot be saved without changing its characters."));
	}
	*bytes = encoded;
	return true;
}

bool encodeTextFileEdits(const TextFileDocument& source, const QVector<TextFileEdit>& edits,
	QByteArray* bytes, QString* text, QString* error)
{
	const auto fail = [&](const QString& message) { if (error) { *error = message; } return false; };
	if (error) { error->clear(); }
	if (!bytes) { return fail(QCoreApplication::translate("TextDocument", "No output buffer was supplied.")); }
	bytes->clear();
	if (!source.editable()) { return fail(source.error.isEmpty() ? QCoreApplication::translate("TextDocument", "This document cannot be saved.") : source.error); }
	QString normalized, restored;
	qsizetype cursor = 0;
	int endingIndex = 0;
	const auto sourceRange = [&](qsizetype end, bool keep) {
		while (cursor < end) {
			const QChar ch = source.text[cursor++];
			if (keep) { normalized += ch; }
			if (ch == QLatin1Char('\n')) {
				if (keep) { restored += endingText(source.lineEndings.value(endingIndex, source.preferredLineEnding)); }
				++endingIndex;
			} else if (keep) { restored += ch; }
		}
	};
	for (const auto& edit : edits) {
		if (edit.offset < cursor || edit.length < 0 || edit.offset > source.text.size() || edit.length > source.text.size() - edit.offset) {
			return fail(QCoreApplication::translate("TextDocument", "Text edits must stay inside the reviewed document."));
		}
		const qsizetype end = edit.offset + edit.length;
		if ((edit.offset < source.text.size() && source.text[edit.offset].isLowSurrogate())
			|| (end < source.text.size() && source.text[end].isLowSurrogate())
			|| !edit.replacement.isValidUtf16() || edit.replacement.contains(QLatin1Char('\r')) || edit.replacement.contains(QChar(0x2029))) {
			return fail(QCoreApplication::translate("TextDocument", "Text edits must use ordered, non-overlapping Unicode ranges and LF paragraph boundaries."));
		}
		sourceRange(edit.offset, true);
		sourceRange(end, false);
		normalized += edit.replacement;
		QString inserted = edit.replacement;
		inserted.replace(QStringLiteral("\n"), endingText(source.preferredLineEnding));
		restored += inserted;
		if (normalized.size() > textDocumentByteLimit || restored.size() > textDocumentByteLimit * 2) {
			return fail(QCoreApplication::translate("TextDocument", "The edited text exceeds the 4 MiB limit."));
		}
	}
	sourceRange(source.text.size(), true);
	QByteArray encoded;
	QString encodeError;
	if (!encodeRestored(source, std::move(restored), normalized, &encoded, &encodeError)) { return fail(encodeError); }
	if (encoded.size() > textDocumentByteLimit || normalized.size() > textDocumentByteLimit) {
		return fail(QCoreApplication::translate("TextDocument", "The edited file exceeds its size limit or contains invalid Unicode."));
	}
	const auto verified = decodeTextFileAs(encoded, source.encoding);
	if (!verified.editable() || verified.text != normalized || verified.endOfFileMarker != source.endOfFileMarker) {
		return fail(QCoreApplication::translate("TextDocument", "The edited text cannot be saved without changing its characters."));
	}
	*bytes = std::move(encoded);
	if (text) { *text = std::move(normalized); }
	return true;
}

static TextFileSaveResult commitTextFileBytes(const TextFileDocument& source, const QByteArray& bytes, bool dryRun, const QByteArray& expectedSha256, bool recreateMissing)
{
	TextFileSaveResult result;
	result.dryRun = dryRun;
	const QByteArray expected = expectedSha256.isEmpty() ? source.sha256 : expectedSha256;
	const auto checkSource = [&]() {
		const auto current = readTextFile(source.path);
		const QFileInfo pathInfo(source.path);
		const QString parent = pathInfo.dir().canonicalPath();
		result.canRecreate = !source.path.isEmpty() && !source.resolvedPath.isEmpty() && !parent.isEmpty()
			&& !pathInfo.exists() && !pathInfo.isSymLink() && !pathInfo.isJunction()
			&& sameResolvedFile(QDir(parent).filePath(pathInfo.fileName()), source.resolvedPath);
		result.currentSha256 = current.readable && !current.truncated ? current.sha256 : QByteArray();
		if (recreateMissing) {
			if (result.canRecreate) { return true; }
			result.conflict = true;
			result.error = QCoreApplication::translate("TextDocument", "The file reappeared or its parent path changed. It has not been recreated.");
			return false;
		}
		if (source.path.isEmpty() || source.resolvedPath.isEmpty() || !current.readable || current.truncated
			|| !sameResolvedFile(source.resolvedPath, current.resolvedPath) || current.sha256 != expected) {
			result.conflict = true;
			result.error = QCoreApplication::translate("TextDocument", "The file changed, moved, or became unreadable after it was opened. Your edits have not been written.");
			return false;
		}
		return true;
	};
	if (!checkSource()) { return result; }
	result.outputSha256 = hash(bytes);
	result.changed = result.outputSha256 != result.currentSha256;
	if (!dryRun && result.changed) {
		// Use the original resolved path so an existing symbolic link itself is
		// preserved. A changed resolution is a conflict, even if bytes match.
		QSaveFile output(source.resolvedPath);
		if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size()) {
			result.error = QCoreApplication::translate("TextDocument", "The file could not be written: %1").arg(output.errorString());
			return result;
		}
		if (!checkSource()) { output.cancelWriting(); return result; }
		if (!output.commit()) { result.error = QCoreApplication::translate("TextDocument", "The file could not be committed: %1").arg(output.errorString()); return result; }
		result.bytesWritten = bytes.size();
	}
	result.succeeded = true;
	result.outputBytes = bytes;
	return result;
}

TextFileSaveResult saveTextFile(const TextFileDocument& source, const QString& text, bool dryRun, const QByteArray& expectedSha256, bool recreateMissing)
{
	TextFileSaveResult result; result.dryRun = dryRun; QByteArray bytes;
	if (!encodeTextFile(source, text, &bytes, &result.error)) { return result; }
	return commitTextFileBytes(source, bytes, dryRun, expectedSha256, recreateMissing);
}

TextFileSaveResult saveTextFileEdits(const TextFileDocument& source, const QVector<TextFileEdit>& edits, bool dryRun, const QByteArray& expectedSha256)
{
	TextFileSaveResult result; result.dryRun = dryRun; QByteArray bytes;
	if (!encodeTextFileEdits(source, edits, &bytes, nullptr, &result.error)) { return result; }
	return commitTextFileBytes(source, bytes, dryRun, expectedSha256, false);
}

TextFileWriteTarget inspectTextWriteTarget(const QString& path)
{
	TextFileWriteTarget target;
	if (path.trimmed().isEmpty()) {
		target.error = QCoreApplication::translate("TextDocument", "Choose a destination file.");
		return target;
	}
	const QFileInfo info(path);
	target.path = QDir::cleanPath(info.absoluteFilePath());
	target.existed = info.exists();
	if (target.existed) {
		const TextFileDocument current = readTextFile(target.path);
		if (!current.readable || current.truncated) {
			target.error = QCoreApplication::translate("TextDocument", "The destination cannot be inspected safely: %1").arg(current.error);
			return target;
		}
		target.resolvedPath = current.resolvedPath;
		target.sha256 = current.sha256;
	} else {
		const QString parent = info.dir().canonicalPath();
		if (parent.isEmpty() || info.isSymLink() || info.isJunction()) {
			target.error = QCoreApplication::translate("TextDocument", "The destination folder must exist and the file must not be a broken link.");
			return target;
		}
		target.resolvedPath = QDir(parent).filePath(info.fileName());
	}
	return target;
}

TextFileSaveResult saveTextFileAs(const TextFileDocument& source, const QString& text,
	const TextFileWriteTarget& target, bool dryRun)
{
	TextFileSaveResult result;
	result.dryRun = dryRun;
	if (!target.isValid()) {
		result.error = target.error.isEmpty() ? QCoreApplication::translate("TextDocument", "The destination has not been inspected.") : target.error;
		return result;
	}
	QByteArray bytes;
	if (!encodeTextFile(source, text, &bytes, &result.error)) { return result; }
	const auto checkTarget = [&]() {
		const auto current = inspectTextWriteTarget(target.path);
		result.currentSha256 = current.sha256;
		if (!current.isValid() || current.existed != target.existed || current.sha256 != target.sha256
			|| !sameResolvedFile(current.resolvedPath, target.resolvedPath)) {
			result.conflict = true;
			result.error = QCoreApplication::translate("TextDocument", "The destination changed after it was reviewed. Your document has not been written.");
			return false;
		}
		return true;
	};
	if (!checkTarget()) { return result; }
	result.outputSha256 = hash(bytes);
	result.changed = !target.existed || result.outputSha256 != target.sha256;
	if (!dryRun && result.changed) {
		QSaveFile output(target.resolvedPath);
		if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size()) {
			result.error = QCoreApplication::translate("TextDocument", "The file could not be written: %1").arg(output.errorString());
			return result;
		}
		if (!checkTarget()) { output.cancelWriting(); return result; }
		if (!output.commit()) {
			result.error = QCoreApplication::translate("TextDocument", "The file could not be committed: %1").arg(output.errorString());
			return result;
		}
		result.bytesWritten = bytes.size();
	}
	result.succeeded = true;
	result.outputBytes = bytes;
	return result;
}

QString textEncodingName(TextEncoding encoding)
{
	switch (encoding) {
	case TextEncoding::Utf16LittleEndian: return QStringLiteral("UTF-16 LE");
	case TextEncoding::Utf16BigEndian: return QStringLiteral("UTF-16 BE");
	case TextEncoding::Latin1: return QStringLiteral("ISO-8859-1");
	case TextEncoding::Cp437: return QStringLiteral("CP437");
	case TextEncoding::Utf8: return QStringLiteral("UTF-8");
	}
	return QStringLiteral("UTF-8");
}

QString textEncodingLabel(TextEncoding encoding)
{
	if (encoding == TextEncoding::Latin1) { return QCoreApplication::translate("TextDocument", "8-bit (ISO-8859-1)"); }
	if (encoding == TextEncoding::Cp437) { return QCoreApplication::translate("TextDocument", "DOS (CP437)"); }
	return textEncodingName(encoding);
}

QString textLineEndingName(TextLineEnding ending)
{
	switch (ending) {
	case TextLineEnding::CrLf: return QStringLiteral("CRLF");
	case TextLineEnding::Cr: return QStringLiteral("CR");
	case TextLineEnding::ParagraphSeparator: return QStringLiteral("U+2029");
	case TextLineEnding::Lf: return QStringLiteral("LF");
	}
	return QStringLiteral("LF");
}

QString textFileFormatLabel(const TextFileDocument& document)
{
	QStringList endings;
	for (const auto ending : document.lineEndings) {
		const QString label = textLineEndingName(ending);
		if (!endings.contains(label)) { endings << label; }
	}
	// A conversion applies to lines added later too, so name it even before
	// the document has a line break.
	if (endings.isEmpty() && document.formatConverted) { endings << textLineEndingName(document.preferredLineEnding); }
	const QString encoding = document.byteOrderMark ? QCoreApplication::translate("TextDocument", "%1 with BOM").arg(textEncodingLabel(document.encoding)) : textEncodingLabel(document.encoding);
	QString newline = endings.isEmpty() ? QCoreApplication::translate("TextDocument", "No line endings")
		: endings.size() == 1 ? endings.first() : QCoreApplication::translate("TextDocument", "Mixed: %1").arg(endings.join(QStringLiteral("/")));
	if (document.endOfFileMarker) { newline = QCoreApplication::translate("TextDocument", "%1 · DOS end-of-file marker").arg(newline); }
	return QCoreApplication::translate("TextDocument", "%1 · %2").arg(encoding, newline);
}

} // namespace slopstudio
