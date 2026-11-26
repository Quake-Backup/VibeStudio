#include "core/text_document.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include <iostream>
#include <limits>

using namespace slopstudio;
namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) { std::cerr << message << '\n'; }
	return condition;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readFile(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QJsonObject cli(const QString& binary, const QStringList& args, int expected, bool& ok)
{
	QProcess process;
	process.start(binary, QStringList {QStringLiteral("--cli"), QStringLiteral("--json")} + args);
	ok &= expect(process.waitForFinished(30000) && process.exitCode() == expected, "unexpected text CLI exit code");
	const QJsonDocument result = QJsonDocument::fromJson(process.readAllStandardOutput());
	ok &= expect(result.isObject(), "text CLI must return JSON");
	return result.object().value(QStringLiteral("textDocument")).toObject();
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	bool ok = true;
	QByteArray encoded;
	QString error;
	const QByteArray bom = QByteArray::fromHex("efbbbf");
	const QString unicode = QStringLiteral("café\u00a0雪\u2028soft\u2029paragraph\r\nlast 🌍");
	const QVector<QByteArray> fixtures {
		{}, "plain", "one\n", "one\r\ntwo\rthree\nlast", bom, bom + "text\r\n", bom + bom + "twice",
		unicode.toUtf8(),
		QByteArray::fromHex("fffe6100a0003cd80ddf0d000a0062000d006300"),
		QByteArray::fromHex("feff006100a0d83cdf0d000d000a0062000d0063"),
	};
	for (const auto& bytes : fixtures) {
		const auto source = decodeTextFile(bytes);
		ok &= expect(source.editable() && encodeTextFile(source, source.text, &encoded, &error) && encoded == bytes, "a no-edit round trip must preserve every byte");
		ok &= expect(encodeTextFile(source, source.text + QStringLiteral("!"), &encoded, &error)
			&& decodeTextFile(encoded).text == source.text + QStringLiteral("!"), "edited Unicode text must round trip without loss");
	}
	// UTF-32, an odd UTF-16 payload and NUL stay read-only previews. Bytes that
	// are not UTF-8 (c080, e282 used to be read-only) are 8-bit text now.
	for (const QByteArray& bytes : {QByteArray::fromHex("fffe4100ff"),
		QByteArray::fromHex("feffd800"), QByteArray::fromHex("fffe0000"), QByteArray::fromHex("0000feff"), QByteArray("binary\0text", 11),
		QByteArray("gold\xff\0text", 10), QByteArray::fromHex("efbbbfff")}) {
		const auto invalid = decodeTextFile(bytes);
		ok &= expect(!invalid.editable() && !invalid.error.isEmpty() && !encodeTextFile(invalid, QStringLiteral("text"), &encoded), "invalid encoding and binary input must not be writable");
	}
	// The lossless 8-bit mode: each byte is one character and saves back byte
	// for byte, including Quake's gold text and its low glyphs (0x01-0x1F).
	QByteArray everyByte;
	for (int byte = 1; byte < 256; ++byte) { everyByte += static_cast<char>(byte); }
	for (const QByteArray& bytes : {QByteArray::fromHex("c080"), QByteArray::fromHex("e282"), QByteArray::fromHex("61ff62"),
		QByteArray("centerprint(self, \"\xc7\xef\xec\xe4 \x10key\x11\");\r\n"), QByteArray("\x10score\x11\n"), everyByte}) {
		const auto eight = decodeTextFile(bytes);
		ok &= expect(eight.editable() && eight.encoding == TextEncoding::Latin1 && textEncodingName(eight.encoding) == QStringLiteral("ISO-8859-1")
			&& !eight.byteOrderMark && !eight.encodingForced && encodeTextFile(eight, eight.text, &encoded) && encoded == bytes,
			"bytes that are not UTF-8 open editable as ISO-8859-1 and round trip exactly");
		ok &= expect(encodeTextFile(eight, eight.text + QStringLiteral("é!"), &encoded, &error) && encoded == bytes + "\xe9!"
			&& decodeTextFileAs(encoded, TextEncoding::Latin1).text == eight.text + QStringLiteral("é!"), "edited 8-bit text is written one byte per character");
	}
	const auto eightBit = decodeTextFile(QByteArray("a\xff" "b\nline two"));
	ok &= expect(textHighByteCount(eightBit) == 1 && textFileFormatLabel(eightBit).contains(QStringLiteral("ISO-8859-1")), "8-bit documents count their high bytes and name the encoding");
	ok &= expect(!encodeTextFile(eightBit, QStringLiteral("aÿ" "b\nline €two"), &encoded, &error)
		&& error.contains(QStringLiteral("Line 2, column 6")) && error.contains(QStringLiteral("U+20AC")) && error.contains(QStringLiteral("UTF-8")),
		"saving refuses a character above U+00FF with its line and column and suggests UTF-8");
	ok &= expect(!encodeTextFileEdits(eightBit, {{3, 0, QStringLiteral("€")}}, &encoded, nullptr, &error)
		&& error.contains(QStringLiteral("Line 1, column 4")), "exact-range edits refuse characters the 8-bit file cannot store");
	ok &= expect(firstUnencodableCharacter(TextEncoding::Latin1, QStringLiteral("abĀ")) == 2
		&& firstUnencodableCharacter(TextEncoding::Utf8, QStringLiteral("abĀ")) == -1, "only the 8-bit mode has unencodable characters");
	// New bytes that happen to be valid UTF-8 (gold "C" then gold ")" is c3a9,
	// UTF-8 for "é") must not flip the file to UTF-8 or fail to save.
	ok &= expect(encodeTextFile(eightBit, QStringLiteral("Ã©"), &encoded, &error) && encoded == QByteArray::fromHex("c3a9")
		&& decodeTextFileAs(encoded, TextEncoding::Latin1).text == QStringLiteral("Ã©") && decodeTextFile(encoded).encoding == TextEncoding::Utf8,
		"re-decoding after an 8-bit save keeps the source's encoding instead of detecting one");
	const auto forced = decodeTextFileAs(QByteArray::fromHex("c3a9"), TextEncoding::Latin1);
	ok &= expect(forced.editable() && !forced.encodingForced && forced.text == QStringLiteral("Ã©")
		&& !decodeTextFileAs(QByteArray::fromHex("61ff62"), TextEncoding::Utf8).editable()
		&& decodeTextFileAs(bom + "x", TextEncoding::Utf8).byteOrderMark && decodeTextFileAs(bom + "x", TextEncoding::Latin1).text.size() == 4,
		"a forced encoding decodes without detection and honours only its own BOM");
	ok &= expect(textEncodingFromName(QStringLiteral("latin-1")) == TextEncoding::Latin1 && textEncodingFromName(QStringLiteral("UTF-8")) == TextEncoding::Utf8
		&& !textEncodingFromName(QStringLiteral("auto")).has_value(), "encoding names parse for the CLI");
	// A trailing DOS end-of-file byte is allowed and kept.
	for (const QByteArray& bytes : {QByteArray("copy\r\n\x1a"), QByteArray("caf\xe9\r\n\x1a")}) {
		const auto marked = decodeTextFile(bytes);
		ok &= expect(marked.editable() && marked.endOfFileMarker && !marked.text.contains(QChar(0x1a))
			&& encodeTextFile(marked, marked.text + QStringLiteral("more\n"), &encoded) && encoded == bytes.chopped(1) + "more\r\n\x1a",
			"a final 0x1A is kept out of the text and written back on save");
	}
	const auto midFile = decodeTextFile(QByteArray("copy\x1a\r\n"));
	ok &= expect(midFile.editable() && midFile.encoding == TextEncoding::Latin1 && !midFile.endOfFileMarker && midFile.text.contains(QChar(0x1a))
		&& !decodeTextFile(QStringLiteral("café\x1a\n").toUtf8()).editable(), "0x1A before the end is an 8-bit glyph in ASCII and a control character in UTF-8");
	auto converted = decodeTextFile("a\nb\r\nc");
	convertTextLineEndings(&converted, TextLineEnding::CrLf);
	ok &= expect(encodeTextFile(converted, converted.text, &encoded) && encoded == "a\r\nb\r\nc"
		&& encodeTextFile(converted, converted.text + QStringLiteral("\nd"), &encoded) && encoded == "a\r\nb\r\nc\r\nd"
		&& textFileFormatLabel(converted).contains(QStringLiteral("CRLF")) && !textFileFormatLabel(converted).contains(QStringLiteral("LF/")),
		"converting line endings rewrites every separator even when the text is unchanged");
	auto toUtf8 = decodeTextFile(QByteArray("caf\xe9\r\n"));
	convertTextEncoding(&toUtf8, TextEncoding::Utf8);
	ok &= expect(encodeTextFile(toUtf8, toUtf8.text + QStringLiteral("€"), &encoded) && encoded == QStringLiteral("café\r\n€").toUtf8(),
		"converting an 8-bit document to UTF-8 keeps its separators and accepts any character");
	qsizetype flipped = 0;
	ok &= expect(toggleQuakeGoldText(QStringLiteral("Hi\nÈ\u0090€"), &flipped) == QStringLiteral("Èé\nH\u0090€") && flipped == 3,
		"Toggle Gold Text flips printable characters by 0x80 and leaves line breaks, glyphs and other characters alone");
	const auto mixed = decodeTextFile(bom + "alpha\r\nbeta\ngamma\rlast");
	const auto repeated = decodeTextFile(bom + "a\r\na\na\ra");
	QString editedText;
	ok &= expect(encodeTextFileEdits(repeated, {{2, 1, QStringLiteral("b\nc")}}, &encoded, &editedText)
		&& encoded == bom + "a\r\nb\r\nc\na\ra" && editedText == QStringLiteral("a\nb\nc\na\na"),
		"exact-range edits retain original separators even among identical lines; inserted lines use the preferred ending");
	ok &= expect(encodeTextFileEdits(repeated, {{2, 2, {}}}, &encoded) && encoded == bom + "a\r\na\ra",
		"deleting a known range removes exactly its separator");
	ok &= expect(!encodeTextFileEdits(repeated, {{2, 2, {}}, {3, 1, {}}}, &encoded)
		&& !encodeTextFileEdits(repeated, {{1, std::numeric_limits<qsizetype>::max(), {}}}, &encoded)
		&& !encodeTextFileEdits(repeated, {{-1, 1, {}}}, &encoded), "overlapping, negative and overflowing exact ranges must be rejected");
	const auto astral = decodeTextFile(QStringLiteral("🌍x").toUtf8());
	ok &= expect(!encodeTextFileEdits(astral, {{1, 1, {}}}, &encoded)
		&& !encodeTextFileEdits(astral, {{0, 1, {}}}, &encoded)
		&& !encodeTextFileEdits(astral, {{0, 2, QString(QChar(0xd800))}}, &encoded)
		&& !encodeTextFileEdits(astral, {{0, 2, QString(QChar(0))}}, &encoded), "exact edits cannot split surrogates or introduce invalid text");
	ok &= expect(encodeTextFile(mixed, QStringLiteral("edited\nbeta\ngamma\nlast"), &encoded) && encoded == bom + "edited\r\nbeta\ngamma\rlast", "changed lines preserve mixed separators");
	ok &= expect(encodeTextFile(mixed, QStringLiteral("added\nalpha\nbeta\ngamma\nlast"), &encoded)
		&& encoded == bom + "added\r\nalpha\r\nbeta\ngamma\rlast", "insertions must not shift unchanged line endings");
	ok &= expect(encodeTextFile(mixed, QStringLiteral("alpha\ngamma\nlast\n"), &encoded)
		&& encoded == bom + "alpha\r\ngamma\rlast\r\n", "deleted lines and a new final newline preserve corresponding separators");
	const auto majority = decodeTextFile("a\nb\r\nc\r\nlast");
	ok &= expect(majority.preferredLineEnding == TextLineEnding::CrLf, "new lines use the most common original separator");
	ok &= expect(encodeTextFile(majority, QStringLiteral("a\nb\nc\nlast\nadded\n"), &encoded)
		&& encoded == "a\nb\r\nc\r\nlast\r\nadded\r\n", "new trailing lines must use the prevailing separator");
	const auto unicodeSeparator = decodeTextFile(QStringLiteral("a\u2029b\u00a0c\u2028d").toUtf8());
	ok &= expect(encodeTextFile(unicodeSeparator, QStringLiteral("A\nb\u00a0c\u2028d"), &encoded)
		&& encoded == QStringLiteral("A\u2029b\u00a0c\u2028d").toUtf8(), "Unicode paragraph, soft line, and non-breaking-space characters survive edits");
	const auto little = decodeTextFile(QByteArray::fromHex("fffe61000d000a006200"));
	ok &= expect(encodeTextFile(little, QStringLiteral("A\nb"), &encoded) && encoded == QByteArray::fromHex("fffe41000d000a006200"), "UTF-16 LE remains little endian with BOM");
	const auto big = decodeTextFile(QByteArray::fromHex("feff0061000d000a0062"));
	ok &= expect(encodeTextFile(big, QStringLiteral("A\nb"), &encoded) && encoded == QByteArray::fromHex("feff0041000d000a0062"), "UTF-16 BE remains big endian with BOM");
	ok &= expect(!encodeTextFile(mixed, QString(QChar(0xd800)), &encoded)
		&& !encodeTextFile(mixed, QString(QChar(0)), &encoded)
		&& !encodeTextFile(mixed, QStringLiteral("a\r\nb"), &encoded), "invalid editor text must be rejected");
	ok &= expect(!decodeTextFile(QByteArray(textDocumentByteLimit + 1, 'x')).editable()
		&& !encodeTextFile(mixed, QString(textDocumentByteLimit, QChar(0x00e9)), &encoded), "input and encoded-output byte bounds are enforced");
	QTemporaryDir temp;
	if (!temp.isValid()) { return 1; }
	const QString path = temp.filePath(QStringLiteral("source.qc"));
	const QByteArray original = bom + "alpha\r\nbeta";
	ok &= expect(writeFile(path, original), "write source fixture");
	auto source = readTextFile(path);
	const auto chosen = readTextFileAs(path, TextEncoding::Utf8);
	ok &= expect(!source.encodingForced && chosen.encodingForced && chosen.byteOrderMark && chosen.text == source.text && chosen.sha256 == source.sha256,
		"reading in a chosen encoding marks the document as forced; detection does not");
	const auto preview = saveTextFile(source, QStringLiteral("new\nbeta"));
	ok &= expect(preview.succeeded && preview.dryRun && preview.changed && preview.bytesWritten == 0
		&& readFile(path) == original, "save defaults to a non-writing preview");
	QFile file(path);
	ok &= expect(file.open(QIODevice::ReadWrite), "open timestamp fixture");
	const auto timestamp = QDateTime::fromSecsSinceEpoch(1600000000).toUTC();
	ok &= expect(file.setFileTime(timestamp, QFileDevice::FileModificationTime), "set timestamp fixture");
	file.close();
	const auto unchanged = saveTextFile(source, source.text, false);
	ok &= expect(unchanged.succeeded && !unchanged.changed && QFileInfo(path).lastModified() == timestamp, "saving unchanged text must not touch the file");
	ok &= expect(writeFile(path, bom + "other\r\nbeta"), "write same-sized external change");
	ok &= expect(file.open(QIODevice::ReadWrite) && file.setFileTime(timestamp, QFileDevice::FileModificationTime), "restore external edit timestamp");
	file.close();
	const auto blocked = saveTextFile(source, QStringLiteral("new\nbeta"), false);
	ok &= expect(!blocked.succeeded && blocked.conflict && readFile(path) == bom + "other\r\nbeta", "source hashes must catch same-size and same-time external edits");
	ok &= expect(saveTextFile(source, QStringLiteral("new\nbeta"), false, blocked.currentSha256).succeeded
		&& readFile(path) == bom + "new\r\nbeta", "a separately reviewed current hash permits an overwrite");
	ok &= expect(!saveTextFile(source, QStringLiteral("newer\nbeta"), false, blocked.currentSha256).succeeded, "reviewed overwrite hash cannot be reused after another change");
	source = readTextFile(path);
	source.resolvedPath += QStringLiteral(".different");
	ok &= expect(!saveTextFile(source, QStringLiteral("newer\nbeta"), false).succeeded, "a changed resolved path blocks saving even with matching bytes");
	source = readTextFile(path);
	ok &= expect(QFile::remove(path) && !saveTextFile(source, source.text, false).succeeded && !QFile::exists(path), "a missing source is not silently recreated");
	ok &= expect(saveTextFile(source, source.text, false).canRecreate
		&& saveTextFile(source, source.text, false, {}, true).succeeded && readFile(path) == source.originalBytes, "an explicitly reviewed deleted source can be recreated from its snapshot");
	ok &= expect(!saveTextFile(source, QStringLiteral("replace"), false, {}, true).succeeded
		&& readFile(path) == source.originalBytes, "recreation must never overwrite a file that reappeared during review");
	if (app.arguments().size() > 1) {
		const QString binary = app.arguments()[1];
		const QString input = temp.filePath(QStringLiteral("input.qc"));
		ok &= expect(writeFile(path, original) && writeFile(input, "new\nbeta"), "write CLI fixtures");
		const auto info = cli(binary, {QStringLiteral("code"), QStringLiteral("text-info"), path}, 0, ok);
		ok &= expect(info.value(QStringLiteral("byteOrderMark")).toBool() && info.value(QStringLiteral("lineEndings")).toObject().value(QStringLiteral("CRLF")).toInt() == 1, "CLI reports source format");
		const QStringList command {QStringLiteral("code"), QStringLiteral("text-save"), path, QStringLiteral("--input"), input};
		const auto dry = cli(binary, command, 0, ok).value(QStringLiteral("save")).toObject();
		ok &= expect(dry.value(QStringLiteral("dryRun")).toBool() && readFile(path) == original, "CLI saves default to preview");
		cli(binary, command + QStringList {QStringLiteral("--write")}, 2, ok);
		cli(binary, command + QStringList {QStringLiteral("--expected-sha256"), QStringLiteral("invalid")}, 2, ok);
		cli(binary, command + QStringList {QStringLiteral("--write"), QStringLiteral("--expected-sha256"), QString(64, QLatin1Char('0'))}, 4, ok);
		const auto saved = cli(binary, command + QStringList {QStringLiteral("--write"), QStringLiteral("--expected-sha256"), info.value(QStringLiteral("sha256")).toString()}, 0, ok).value(QStringLiteral("save")).toObject();
		ok &= expect(saved.value(QStringLiteral("succeeded")).toBool() && readFile(path) == bom + "new\r\nbeta", "CLI uses the same format-preserving save service");
		cli(binary, {QStringLiteral("code"), QStringLiteral("text-info"), path + QStringLiteral(".missing")}, 3, ok);
		const QString created = temp.filePath(QStringLiteral("created.qc"));
		const QStringList create {QStringLiteral("code"), QStringLiteral("text-create"), created};
		cli(binary, create, 0, ok);
		ok &= expect(!QFile::exists(created), "create preview must not create even an empty file");
		cli(binary, create + QStringList {QStringLiteral("--write")}, 0, ok);
		ok &= expect(QFile::exists(created) && QFileInfo(created).size() == 0, "CLI creates an empty UTF-8 document");
		const QStringList copy {QStringLiteral("code"), QStringLiteral("text-save-as"), path, QStringLiteral("--output"), created};
		const auto reviewed = cli(binary, copy, 0, ok);
		cli(binary, copy + QStringList {QStringLiteral("--write")}, 2, ok);
		cli(binary, copy + QStringList {QStringLiteral("--write"), QStringLiteral("--expected-sha256"), QString(64, QLatin1Char('0'))}, 4, ok);
		cli(binary, copy + QStringList {QStringLiteral("--write"), QStringLiteral("--expected-sha256"), reviewed.value(QStringLiteral("destinationSha256")).toString()}, 0, ok);
		ok &= expect(readFile(created) == readFile(path), "CLI Save As preserves source bytes and reviews the destination hash");
		// 8-bit files are editable ISO-8859-1 and report their high bytes.
		const QString gold = temp.filePath(QStringLiteral("gold.qc"));
		ok &= expect(writeFile(gold, QByteArray("centerprint(\"\xc7old\");\r\n")), "write 8-bit CLI fixture");
		const auto goldInfo = cli(binary, {QStringLiteral("code"), QStringLiteral("text-info"), gold}, 0, ok);
		ok &= expect(goldInfo.value(QStringLiteral("encoding")).toString() == QStringLiteral("ISO-8859-1") && goldInfo.value(QStringLiteral("editable")).toBool()
			&& goldInfo.value(QStringLiteral("error")).toString().isEmpty() && goldInfo.value(QStringLiteral("encodingSource")).toString() == QStringLiteral("detected")
			&& goldInfo.value(QStringLiteral("highBytes")).toInt() == 1, "text-info reports a file that is not UTF-8 as editable ISO-8859-1");
		// --input is read in the source's encoding, so new bytes that happen to
		// be valid UTF-8 stay two 8-bit characters and are written back as is.
		const QString goldInput = temp.filePath(QStringLiteral("gold-input.qc"));
		ok &= expect(writeFile(goldInput, QByteArray("centerprint(\"\xc3\xa9\");\n")), "write 8-bit CLI input");
		cli(binary, {QStringLiteral("code"), QStringLiteral("text-save"), gold, QStringLiteral("--input"), goldInput, QStringLiteral("--write"),
			QStringLiteral("--expected-sha256"), goldInfo.value(QStringLiteral("sha256")).toString()}, 0, ok);
		ok &= expect(readFile(gold) == QByteArray("centerprint(\"\xc3\xa9\");\r\n"), "text-save decodes --input in the 8-bit source's encoding and writes byte for byte");
		const auto forcedInfo = cli(binary, {QStringLiteral("code"), QStringLiteral("text-info"), gold, QStringLiteral("--encoding"), QStringLiteral("latin-1")}, 0, ok);
		ok &= expect(cli(binary, {QStringLiteral("code"), QStringLiteral("text-info"), gold}, 0, ok).value(QStringLiteral("encoding")).toString() == QStringLiteral("UTF-8")
			&& forcedInfo.value(QStringLiteral("encoding")).toString() == QStringLiteral("ISO-8859-1")
			&& forcedInfo.value(QStringLiteral("encodingSource")).toString() == QStringLiteral("forced") && forcedInfo.value(QStringLiteral("highBytes")).toInt() == 2,
			"--encoding latin-1 reads a file as 8-bit text even when it is also valid UTF-8");
		const QString euro = temp.filePath(QStringLiteral("euro.qc"));
		ok &= expect(writeFile(euro, QStringLiteral("a\nb €\n").toUtf8()), "write unencodable CLI input");
		const auto refused = cli(binary, {QStringLiteral("code"), QStringLiteral("text-save"), gold, QStringLiteral("--encoding"), QStringLiteral("latin-1"),
			QStringLiteral("--input"), euro, QStringLiteral("--input-encoding"), QStringLiteral("utf-8")}, 4, ok).value(QStringLiteral("save")).toObject();
		ok &= expect(!refused.value(QStringLiteral("succeeded")).toBool() && refused.value(QStringLiteral("error")).toString().contains(QStringLiteral("Line 2, column 3")),
			"a character the 8-bit file cannot store fails with its line and column");
		cli(binary, {QStringLiteral("code"), QStringLiteral("text-info"), gold, QStringLiteral("--encoding"), QStringLiteral("cp437")}, 2, ok);
		const QString goldUtf8 = temp.filePath(QStringLiteral("gold-utf8.qc"));
		cli(binary, {QStringLiteral("code"), QStringLiteral("text-save-as"), gold, QStringLiteral("--encoding"), QStringLiteral("latin-1"), QStringLiteral("--output"), goldUtf8,
			QStringLiteral("--output-encoding"), QStringLiteral("utf-8"), QStringLiteral("--write")}, 0, ok);
		ok &= expect(readFile(goldUtf8) == QStringLiteral("centerprint(\"Ã©\");\r\n").toUtf8(), "text-save-as --output-encoding utf-8 converts an 8-bit file and keeps its line endings");
	}
	const QString destination = temp.filePath(QStringLiteral("copy.cfg"));
	const auto target = inspectTextWriteTarget(destination);
	ok &= expect(target.isValid() && !target.existed && saveTextFileAs(little, QStringLiteral("A\nb"), target).succeeded
		&& !QFile::exists(destination), "Save As defaults to a non-writing preview");
	ok &= expect(saveTextFileAs(little, QStringLiteral("A\nb"), target, false).succeeded
		&& readFile(destination) == QByteArray::fromHex("fffe41000d000a006200"), "a pathless source saves its original format to a new destination");
	ok &= expect(!saveTextFileAs(little, little.text, target, false).succeeded, "a destination that appeared after inspection must not be overwritten");
	const auto existing = inspectTextWriteTarget(destination);
	ok &= expect(saveTextFileAs(little, little.text, existing, false).succeeded, "a reviewed destination may be replaced");
	ok &= expect(!saveTextFileAs(little, little.text, existing, false).succeeded, "reviewed destination hashes cannot be reused after changes");
	const auto removed = inspectTextWriteTarget(destination);
	ok &= expect(QFile::remove(destination) && !saveTextFileAs(little, little.text, removed, false).succeeded, "a removed destination is a conflict, not permission to recreate it");
	ok &= expect(!inspectTextWriteTarget({}).isValid() && !inspectTextWriteTarget(temp.path()).isValid()
		&& !inspectTextWriteTarget(temp.filePath(QStringLiteral("missing/child.qc"))).isValid(), "Save As rejects empty paths, directories, and missing parents");
	ok &= expect(saveTextFileAs(decodeTextFile({}), {}, inspectTextWriteTarget(destination), false).succeeded && QFile::exists(destination), "a new empty document must still create its file");
	return ok ? 0 : 1;
}
