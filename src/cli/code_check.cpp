#include "cli/code_check.h"

#include "core/advanced_studio.h"
#include "core/code_files.h"
#include "core/text_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

#include <algorithm>

namespace slopstudio::cli {
namespace {
struct Text {
	Q_DECLARE_TR_FUNCTIONS(CodeCheckCli)
};
} // namespace

CodeCheckCliResult runCodeCheck(const QString& path, const QStringList& arguments)
{
	CodeCheckCliResult result;
	const auto fail = [&](int code, const QString& message) {
		result.exitCode = code;
		result.error = message;
		return result;
	};
	if (path.trimmed().isEmpty()) {
		return fail(2, Text::tr("code check requires a file or a project folder."));
	}
	int maxFiles = 4000;
	for (qsizetype i = 0; i < arguments.size(); ++i) {
		const QString& argument = arguments[i];
		QString value;
		if (argument == QStringLiteral("--max-files")) {
			value = arguments.value(i + 1);
		} else if (argument.startsWith(QStringLiteral("--max-files="))) {
			value = argument.mid(12);
		} else {
			continue;
		}
		bool ok = false;
		maxFiles = value.toInt(&ok);
		if (!ok || maxFiles < 1 || maxFiles > 20000) {
			return fail(2, Text::tr("--max-files must be between 1 and 20000."));
		}
	}
	const QFileInfo info(path);
	if (!info.exists()) {
		return fail(1, Text::tr("There is no file or folder at %1.").arg(QDir::toNativeSeparators(path)));
	}
	QString root;
	QStringList files;
	QStringList warnings;
	bool complete = true;
	if (info.isDir()) {
		// The files the Code page's Files panel lists, with its exclusions.
		CodeFilesRequest request;
		request.rootPath = info.absoluteFilePath();
		request.maxFiles = maxFiles;
		const CodeFilesResult listing = listCodeFiles(request);
		if (listing.state == OperationState::Failed) {
			return fail(1, listing.error);
		}
		root = listing.rootPath;
		// Prose (readme.txt, notes.md) is not code: its quotes and braces are
		// not problems. A file named explicitly is always checked.
		for (const CodeFileEntry& file : listing.files) {
			if (file.languageId != QStringLiteral("plain-text")) { files << file.filePath; }
		}
		warnings = listing.warnings;
		complete = listing.complete;
	} else {
		root = info.absolutePath();
		files << info.absoluteFilePath();
	}
	QJsonArray problems;
	QJsonArray skipped;
	int problemCount = 0;
	int checked = 0;
	for (const QString& file : std::as_const(files)) {
		const TextFileDocument document = readTextFile(file);
		if (!document.readable) {
			if (!info.isDir()) {
				return fail(1, Text::tr("%1 could not be read as text: %2").arg(QDir::toNativeSeparators(file), document.error));
			}
			// A folder holds files that are not text; they are passed over.
			skipped.append(QJsonObject {{QStringLiteral("file"), file}, {QStringLiteral("relativePath"), QDir(root).relativeFilePath(file)},
				{QStringLiteral("reason"), document.error}});
			continue;
		}
		++checked;
		for (const CodeDiagnostic& diagnostic : codeTextDiagnostics(root, file, document.text)) {
			const bool problem = diagnostic.severity != QStringLiteral("info");
			problemCount += problem ? 1 : 0;
			problems.append(QJsonObject {
				{QStringLiteral("file"), diagnostic.filePath},
				{QStringLiteral("relativePath"), diagnostic.relativePath},
				{QStringLiteral("line"), diagnostic.line},
				{QStringLiteral("column"), diagnostic.column},
				{QStringLiteral("severity"), diagnostic.severity},
				{QStringLiteral("message"), diagnostic.message},
				{QStringLiteral("problem"), problem},
			});
			// file:line:column: severity: message, as compilers print, so an editor
			// or a CI log can link it.
			const QString where = QDir::toNativeSeparators(info.isDir() ? diagnostic.relativePath : diagnostic.filePath);
			result.lines << (diagnostic.line > 0
				? QStringLiteral("%1:%2:%3: %4: %5").arg(where).arg(diagnostic.line).arg(std::max(1, diagnostic.column)).arg(diagnostic.severity, diagnostic.message)
				: QStringLiteral("%1: %2: %3").arg(where, diagnostic.severity, diagnostic.message));
		}
	}
	for (const QString& warning : std::as_const(warnings)) {
		result.lines << Text::tr("Warning: %1").arg(warning);
	}
	if (!skipped.isEmpty()) {
		result.lines << Text::tr("%n file(s) were not text and were not checked.", nullptr, int(skipped.size()));
	}
	result.lines << Text::tr("%n problem(s) in %1 checked file(s).", nullptr, problemCount).arg(checked);
	QJsonArray warningArray;
	for (const QString& warning : std::as_const(warnings)) {
		warningArray.append(warning);
	}
	result.payload.insert(QStringLiteral("check"), QJsonObject {
		{QStringLiteral("rootPath"), root},
		{QStringLiteral("filesChecked"), checked},
		{QStringLiteral("problemCount"), problemCount},
		{QStringLiteral("complete"), complete},
		{QStringLiteral("problems"), problems},
		{QStringLiteral("skipped"), skipped},
		{QStringLiteral("warnings"), warningArray},
	});
	result.exitCode = problemCount > 0 || !complete ? 4 : 0;
	return result;
}

} // namespace slopstudio::cli
