// EditorConfig (core/editor_config.h): section globs, the search up to a root
// file, precedence between files and sections, `unset`, CRLF and BOM files,
// the meaning of the defined properties, the save-time edits, the format of a
// new file, and the `code editorconfig` command.

#include "core/editor_config.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include <iostream>

using namespace slopstudio;

namespace {

bool g_ok = true;

void expect(bool condition, const QString& message)
{
	if (!condition) {
		std::cerr << "FAIL: " << qPrintable(message) << '\n';
		g_ok = false;
	}
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QString valueOf(const EditorConfigSettings& settings, const char* name)
{
	const EditorConfigProperty* property = settings.property(QString::fromLatin1(name));
	return property ? property->value : QString();
}

QString applyEdits(const QString& text, const QVector<TextFileEdit>& edits)
{
	QString result = text;
	for (auto edit = edits.crbegin(); edit != edits.crend(); ++edit) {
		result.replace(edit->offset, edit->length, edit->replacement);
	}
	return result;
}

void checkGlobs()
{
	struct Case {
		const char* glob;
		const char* path;
		bool matches;
	};
	const Case cases[] = {
		{"*", "a.qc", true},
		{"*", "src/deep/a.qc", true},
		{"*.qc", "progs/defs.qc", true},
		{"*.qc", "defs.qh", false},
		{"*.{qc,qh}", "progs/defs.qh", true},
		{"*.{qc,qh}", "progs/defs.c", false},
		{"{Makefile,*.mk}", "Makefile", true},
		{"{Makefile,*.mk}", "build/rules.mk", true},
		{"{a,{b,c}}.txt", "c.txt", true},
		{"{a,{b,c}}.txt", "d.txt", false},
		{"{single}.txt", "{single}.txt", true},
		{"{single}.txt", "single.txt", false},
		{"file?.cfg", "file1.cfg", true},
		{"file?.cfg", "file10.cfg", false},
		{"file[abc].cfg", "fileb.cfg", true},
		{"file[abc].cfg", "filed.cfg", false},
		{"file[!abc].cfg", "filed.cfg", true},
		{"file[!abc].cfg", "filea.cfg", false},
		{"file[a-c].cfg", "fileb.cfg", true},
		{"map{1..3}.map", "maps/map2.map", true},
		{"map{1..3}.map", "map4.map", false},
		{"map{1..3}.map", "map02.map", false},
		{"map{-1..1}.map", "map-1.map", true},
		{"map{3..1}.map", "map2.map", false},
		{"lib/*.js", "lib/a.js", true},
		{"lib/*.js", "lib/x/a.js", false},
		{"lib/*.js", "src/lib/a.js", false},
		{"lib/**.js", "lib/x/y/a.js", true},
		{"/root.txt", "root.txt", true},
		{"/root.txt", "sub/root.txt", false},
		{"a/**/b.cfg", "a/b.cfg", true},
		{"a/**/b.cfg", "a/x/y/b.cfg", true},
		{"a/**/b.cfg", "c/a/b.cfg", false},
		{"\\*.cfg", "*.cfg", true},
		{"\\*.cfg", "a.cfg", false},
		{"[a/b].cfg", "[a/b].cfg", true},
		{"*.QC", "a.qc", false},
	};
	for (const Case& entry : cases) {
		const QString glob = QString::fromLatin1(entry.glob);
		const QString path = QString::fromLatin1(entry.path);
		expect(editorConfigGlobMatches(glob, path) == entry.matches,
			QStringLiteral("[%1] should %2match %3").arg(glob, entry.matches ? QString() : QStringLiteral("not "), path));
	}
	expect(editorConfigGlobMatches(QStringLiteral("*.QC"), QStringLiteral("a.qc"), Qt::CaseInsensitive), QStringLiteral("a case-blind match ignores case"));
}

void checkResolution(const QTemporaryDir& temp)
{
	const QDir base(temp.path());
	// An outer file the root one shuts out, and a file beside it that reads it.
	expect(writeFile(base.filePath(QStringLiteral(".editorconfig")), "[*]\ncharset = latin1\nindent_style = tab\n"), QStringLiteral("write the outer .editorconfig"));
	expect(writeFile(base.filePath(QStringLiteral("free/b.txt")), "x\n"), QStringLiteral("write a file outside the project"));
	// The project's root file: CRLF line ends, a byte-order mark, comments,
	// a later section overriding an earlier one, and junk lines ignored.
	expect(writeFile(base.filePath(QStringLiteral("proj/.editorconfig")),
		"\xEF\xBB\xBF# SlopStudio test\r\nroot = TRUE\r\n\r\n[*]\r\nindent_style = space\r\nindent_size = 4\r\nend_of_line = CRLF\r\n"
		"insert_final_newline = true\r\nnot a pair\r\n; a comment\r\n[*.qc]\r\nindent_style = tab\r\n[lib/**.js]\r\nindent_size = 2\r\n"
		"[*.bad]\r\nindent_size = huge\r\ncharset = koi8-r\r\n"),
		QStringLiteral("write the project's root .editorconfig"));
	// A nearer file: wins over the root one, and unsets a property.
	expect(writeFile(base.filePath(QStringLiteral("proj/src/.editorconfig")),
		"[*.qc]\ntab_width = 8\ntrim_trailing_whitespace = true\nmax_line_length = 120\n[*.cfg]\nindent_size = unset\n"),
		QStringLiteral("write the nearer .editorconfig"));

	const EditorConfigSettings qc = resolveEditorConfig(base.filePath(QStringLiteral("proj/src/progs/defs.qc")));
	expect(qc.files.size() == 2 && qc.files.at(0).path == QDir::cleanPath(base.filePath(QStringLiteral("proj/src/.editorconfig")))
			&& qc.files.at(1).root && !qc.files.at(0).root,
		QStringLiteral("the search stops at the root file, nearest first (%1 files)").arg(qc.files.size()));
	expect(qc.indentWithTabs == true && qc.tabWidth == 8 && qc.indentSize == 4,
		QStringLiteral("[*.qc] makes it tabs, the nearer file sets tab_width 8, and [*]'s indent_size stays (%1, %2)").arg(qc.tabWidth).arg(qc.indentSize));
	const EditorConfigSettings tabsOnly = resolveEditorConfig(base.filePath(QStringLiteral("free/c.qc")));
	expect(tabsOnly.indentWithTabs == true && tabsOnly.indentSize == 0 && tabsOnly.tabWidth == 0,
		QStringLiteral("indent_style = tab alone indents by a tab of the editor's own width"));
	expect(valueOf(qc, "indent_size") == QStringLiteral("4") && valueOf(qc, "end_of_line") == QStringLiteral("crlf")
			&& qc.endOfLine == TextLineEnding::CrLf && qc.insertFinalNewline == true && qc.trimTrailingWhitespace == true,
		QStringLiteral("CRLF lines read, values lower-cased, and the root file's [*] still applies"));
	expect(!qc.charset && valueOf(qc, "charset").isEmpty(), QStringLiteral("the outer file above the root one is not read"));
	expect(valueOf(qc, "max_line_length") == QStringLiteral("120") && qc.properties.last().name == QStringLiteral("max_line_length")
			&& qc.properties.first().name == QStringLiteral("indent_style"),
		QStringLiteral("defined properties come first, others after them"));
	const EditorConfigProperty* style = qc.property(u"indent_style");
	expect(style && style->line == 12 && style->section == QStringLiteral("*.qc") && style->file.endsWith(QStringLiteral("proj/.editorconfig")),
		QStringLiteral("each property says where it was set (line %1)").arg(style ? style->line : -1));
	expect(qc.sources().size() == 2 && qc.warnings.isEmpty(), QStringLiteral("both files set something, and nothing is unusable"));

	const EditorConfigSettings cfg = resolveEditorConfig(base.filePath(QStringLiteral("proj/src/autoexec.cfg")));
	expect(cfg.indentWithTabs == false && cfg.indentSize == 0 && cfg.tabWidth == 0 && valueOf(cfg, "indent_size").isEmpty(),
		QStringLiteral("unset takes indent_size back out"));
	const EditorConfigSettings js = resolveEditorConfig(base.filePath(QStringLiteral("proj/lib/x/a.js")));
	expect(js.indentSize == 2 && js.tabWidth == 2, QStringLiteral("a later section wins in the same file, and indent_size gives tab_width"));
	const EditorConfigSettings otherJs = resolveEditorConfig(base.filePath(QStringLiteral("proj/src/lib/a.js")));
	expect(otherJs.indentSize == 4, QStringLiteral("a glob with a '/' is anchored at its own file's folder"));
	const EditorConfigSettings bad = resolveEditorConfig(base.filePath(QStringLiteral("proj/x.bad")));
	expect(bad.warnings.size() == 2 && bad.indentSize == 0 && !bad.charset, QStringLiteral("unusable values are reported and ignored (%1)").arg(bad.warnings.size()));
	const EditorConfigSettings free = resolveEditorConfig(base.filePath(QStringLiteral("free/b.txt")));
	expect(free.charset == TextEncoding::Latin1 && free.indentWithTabs == true && free.indentSize == 0,
		QStringLiteral("a file outside the project reads the outer file"));
	expect(free.files.size() >= 1 && free.files.at(0).path == QDir::cleanPath(base.filePath(QStringLiteral(".editorconfig"))),
		QStringLiteral("the search climbs from the file's own folder"));
	const EditorConfigSettings missing = resolveEditorConfig(base.filePath(QStringLiteral("proj/src/not/yet/new.qc")));
	expect(missing.tabWidth == 8 && missing.indentWithTabs == true, QStringLiteral("a file and folders that do not exist yet still resolve"));
#ifdef Q_OS_WIN
	const EditorConfigSettings upper = resolveEditorConfig(base.filePath(QStringLiteral("proj/src/DEFS.QC")));
	expect(upper.tabWidth == 8, QStringLiteral("on Windows, globs match file names in any case"));
#endif
	expect(!resolveEditorConfig(QString()).applies(), QStringLiteral("no path, no settings"));

	// What the settings mean, briefly.
	const QString summary = editorConfigSummary(qc);
	expect(summary.contains(QStringLiteral("tab indentation")) && summary.contains(QStringLiteral("tab width 8")) && summary.contains(QStringLiteral("CRLF"))
			&& summary.contains(QStringLiteral("trims trailing whitespace")) && summary.contains(QStringLiteral("ends with a newline")),
		QStringLiteral("the summary names each setting: %1").arg(summary));
	const QJsonObject json = editorConfigJson(qc);
	const QJsonObject resolved = json.value(QStringLiteral("resolved")).toObject();
	expect(json.value(QStringLiteral("applies")).toBool() && json.value(QStringLiteral("files")).toArray().size() == 2
			&& resolved.value(QStringLiteral("indentStyle")).toString() == QStringLiteral("tab") && resolved.value(QStringLiteral("tabWidth")).toInt() == 8
			&& resolved.value(QStringLiteral("endOfLine")).toString() == QStringLiteral("crlf") && resolved.value(QStringLiteral("charset")).isNull(),
		QStringLiteral("the JSON report holds the files, properties and resolved values"));
}

void checkSaveEdits()
{
	EditorConfigSettings settings;
	settings.properties.append({QStringLiteral("trim_trailing_whitespace"), QStringLiteral("true"), {}, 1, QStringLiteral("*")});
	settings.trimTrailingWhitespace = true;
	settings.insertFinalNewline = true;
	const QString text = QStringLiteral("void() a =  \n{\t\n\tx = 1;   \n};");
	expect(applyEdits(text, editorConfigSaveEdits(text, settings)) == QStringLiteral("void() a =\n{\n\tx = 1;\n};\n"),
		QStringLiteral("trims every line and adds the final newline"));
	expect(applyEdits(QStringLiteral("a\n   "), editorConfigSaveEdits(QStringLiteral("a\n   "), settings)) == QStringLiteral("a\n"),
		QStringLiteral("a last line of spaces is trimmed away, leaving the newline before it"));
	expect(editorConfigSaveEdits(QString(), settings).isEmpty() && editorConfigSaveEdits(QStringLiteral("a\n"), settings).isEmpty(),
		QStringLiteral("an empty text and a tidy one need nothing"));
	settings.insertFinalNewline = false;
	expect(applyEdits(QStringLiteral("a  \nb  \n\n  \n"), editorConfigSaveEdits(QStringLiteral("a  \nb  \n\n  \n"), settings)) == QStringLiteral("a\nb"),
		QStringLiteral("insert_final_newline = false takes every trailing line break away"));
	settings.trimTrailingWhitespace = false;
	expect(applyEdits(QStringLiteral("a  \n\n"), editorConfigSaveEdits(QStringLiteral("a  \n\n"), settings)) == QStringLiteral("a  "),
		QStringLiteral("without trimming, only the line breaks go"));
	settings.insertFinalNewline.reset();
	expect(editorConfigSaveEdits(QStringLiteral("a  \nb"), settings).isEmpty(), QStringLiteral("unset properties change nothing"));
	const QVector<TextFileEdit> ordered = editorConfigSaveEdits(text, [] {
		EditorConfigSettings both;
		both.trimTrailingWhitespace = true;
		both.insertFinalNewline = true;
		return both;
	}());
	bool ascending = true;
	for (qsizetype index = 1; index < ordered.size(); ++index) {
		ascending = ascending && ordered.at(index).offset >= ordered.at(index - 1).offset + ordered.at(index - 1).length;
	}
	expect(ascending && ordered.size() == 4, QStringLiteral("the edits are in order and do not overlap (%1)").arg(ordered.size()));
}

void checkNewFileFormat()
{
	EditorConfigSettings settings;
	settings.endOfLine = TextLineEnding::CrLf;
	settings.charset = TextEncoding::Utf8;
	settings.charsetByteOrderMark = true;
	TextFileDocument draft = decodeTextFile({});
	expect(applyEditorConfigToNewFile(&draft, settings, QStringLiteral("a\nb")) && draft.preferredLineEnding == TextLineEnding::CrLf
			&& draft.byteOrderMark && draft.formatConverted,
		QStringLiteral("a new file takes end_of_line and a UTF-8 byte-order mark"));
	QByteArray bytes;
	expect(encodeTextFile(draft, QStringLiteral("a\nb"), &bytes) && bytes == QByteArray("\xEF\xBB\xBF" "a\r\nb"), QStringLiteral("and saves in that format"));
	TextFileDocument chosen = decodeTextFile({});
	convertTextLineEndings(&chosen, TextLineEnding::Lf);
	expect(!applyEditorConfigToNewFile(&chosen, settings, QString()), QStringLiteral("a format the user chose is kept"));
	TextFileDocument existing = decodeTextFile("x\n");
	expect(!applyEditorConfigToNewFile(&existing, settings, QStringLiteral("x\n")), QStringLiteral("a file with bytes keeps its own format"));
	EditorConfigSettings latin;
	latin.charset = TextEncoding::Latin1;
	TextFileDocument gold = decodeTextFile({});
	expect(applyEditorConfigToNewFile(&gold, latin, QStringLiteral("Á")) && gold.encoding == TextEncoding::Latin1 && !gold.byteOrderMark,
		QStringLiteral("charset = latin1 makes a new file 8-bit"));
	TextFileDocument euro = decodeTextFile({});
	expect(!applyEditorConfigToNewFile(&euro, latin, QStringLiteral("€")) && euro.encoding == TextEncoding::Utf8,
		QStringLiteral("text that 8-bit cannot hold stays UTF-8"));
}

QJsonObject runCli(const QString& binary, const QStringList& arguments, bool json, int* exitCode, QString* output)
{
	QProcess process;
	process.start(binary, QStringList {QStringLiteral("--cli")} + (json ? QStringList {QStringLiteral("--json")} : QStringList {}) + arguments);
	if (!process.waitForFinished(60000)) {
		process.kill();
		*exitCode = -1;
		return {};
	}
	*exitCode = process.exitCode();
	const QByteArray bytes = process.readAllStandardOutput();
	*output = QString::fromUtf8(bytes);
	return QJsonDocument::fromJson(bytes).object();
}

void checkCli(const QString& binary, const QTemporaryDir& temp)
{
	// The file need not exist; its folder must.
	const QString file = QDir(temp.path()).filePath(QStringLiteral("proj/src/defs.qc"));
	int exitCode = 0;
	QString output;
	const QJsonObject report = runCli(binary, {QStringLiteral("code"), QStringLiteral("editorconfig"), file}, true, &exitCode, &output);
	const QJsonObject editorconfig = report.value(QStringLiteral("editorconfig")).toObject();
	expect(exitCode == 0 && editorconfig.value(QStringLiteral("applies")).toBool()
			&& editorconfig.value(QStringLiteral("resolved")).toObject().value(QStringLiteral("tabWidth")).toInt() == 8
			&& editorconfig.value(QStringLiteral("properties")).toArray().size() >= 6,
		QStringLiteral("code editorconfig --json reports what applies (exit %1): %2").arg(exitCode).arg(output.left(400)));
	runCli(binary, {QStringLiteral("code"), QStringLiteral("editorconfig"), file}, false, &exitCode, &output);
	expect(exitCode == 0 && output.contains(QStringLiteral("indent_style = tab")) && output.contains(QStringLiteral("(root)"))
			&& output.contains(QDir::toNativeSeparators(QDir::cleanPath(QDir(temp.path()).filePath(QStringLiteral("proj/.editorconfig"))))),
		QStringLiteral("the text report names each property and the files: %1").arg(output.left(400)));
	runCli(binary, {QStringLiteral("code"), QStringLiteral("editorconfig")}, true, &exitCode, &output);
	expect(exitCode == 2, QStringLiteral("no file is a usage error (exit %1)").arg(exitCode));
	runCli(binary, {QStringLiteral("code"), QStringLiteral("editorconfig"), QDir(temp.path()).filePath(QStringLiteral("nowhere/at/all.qc"))}, true, &exitCode, &output);
	expect(exitCode == 1, QStringLiteral("a missing folder fails (exit %1)").arg(exitCode));
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return 1;
	}
	checkGlobs();
	checkResolution(temp);
	checkSaveEdits();
	checkNewFileFormat();
	if (app.arguments().size() > 1) {
		checkCli(app.arguments().at(1), temp);
	}
	if (g_ok) {
		std::cout << "editor-config-smoke passed\n";
	}
	return g_ok ? 0 : 1;
}
