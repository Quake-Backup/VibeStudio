#include "core/language_references.h"

#include "core/advanced_studio.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QStringView>

#include <algorithm>
#include <limits>
#include <tuple>

namespace slopstudio {
namespace {
QString key(const QString& path)
{
	const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
	return clean.toCaseFolded();
#else
	return clean;
#endif
}
}

AssetTextSearchReport prepareLanguageReferences(const LanguageReferenceRequest& request)
{
	AssetTextSearchReport report;
	const QFileInfo root(request.rootPath);
	report.rootPath = root.canonicalFilePath(); report.findText = request.symbol; report.referenceProvider = request.provider;
	if (report.referenceProvider.isEmpty()) { report.referenceProvider = QCoreApplication::translate("LanguageReferences", "Language server"); }
	report.referenceLocationsSkipped = request.references.skipped;
	const auto warn = [&](const QString& message) { report.complete = false; if (report.warnings.size() < 128) { report.warnings << message; } };
	const auto cancel = [&]() {
		if (!request.isCancelled || !request.isCancelled()) { return false; }
		report.cancelled = true; report.complete = false; report.saveState = QStringLiteral("cancelled"); return true;
	};
	if (cancel()) { return report; }
	if (request.rootPath.isEmpty() || !root.isDir() || root.isSymLink() || root.isJunction()) {
		warn(QCoreApplication::translate("LanguageReferences", "Reference lookup requires an existing project directory without links.")); report.saveState = QStringLiteral("failed"); return report;
	}
	if (!request.references.error.isEmpty()) { warn(request.references.error); report.saveState = QStringLiteral("failed"); return report; }
	if (request.references.limited || request.references.items.size() > languageReferenceLimit) { warn(QCoreApplication::translate("LanguageReferences", "The reference list was limited to 10000 locations.")); }
	if (request.references.skipped > 0) { warn(QCoreApplication::translate("LanguageReferences", "Invalid server reference locations omitted: %1.").arg(request.references.skipped)); }
	QHash<QString, const AssetTextBuffer*> buffers;
	QSet<QString> duplicateBuffers;
	for (const auto& buffer : request.buffers) {
		const auto identity = key(buffer.filePath);
		if (buffers.contains(identity)) { duplicateBuffers.insert(identity); }
		buffers.insert(identity, &buffer);
	}
	QMap<QString, QVector<LanguageLocation>> files;
	for (qsizetype i = 0; i < std::min<qsizetype>(request.references.items.size(), languageReferenceLimit); ++i) { const auto& at = request.references.items[i]; files[key(at.filePath)] << at; }
	qint64 bytes = 0, previews = 0;
	for (auto file = files.cbegin(); file != files.cend(); ++file) {
		if (cancel()) { break; }
		const QString path = file.value().first().filePath;
		const auto skip = [&](const QString& reason) {
			++report.filesSkipped; report.referenceLocationsSkipped += int(file.value().size());
			warn(QCoreApplication::translate("LanguageReferences", "%1: %2").arg(QDir(report.rootPath).relativeFilePath(path), reason));
		};
		if (!languageProjectSourcePath(report.rootPath, path)) { skip(QCoreApplication::translate("LanguageReferences", "Reference source is outside the project or uses a linked path.")); continue; }
		if (duplicateBuffers.contains(file.key())) { skip(QCoreApplication::translate("LanguageReferences", "More than one open snapshot names this source.")); continue; }
		const auto* buffer = buffers.value(file.key(), nullptr);
		QString text, encoding;
		qint64 sourceBytes = 0;
		if (buffer) {
			if (buffer->id.isEmpty() || !buffer->error.isEmpty() || !buffer->text.isValidUtf16() || buffer->text.contains(QChar(0))
				|| buffer->text.contains(QLatin1Char('\r')) || buffer->text.contains(QChar(0x2029)) || buffer->text.size() > textDocumentByteLimit) {
				skip(buffer->error.isEmpty() ? QCoreApplication::translate("LanguageReferences", "The open source snapshot is invalid or too large.") : buffer->error); continue;
			}
			text = buffer->text; encoding = buffer->encoding; sourceBytes = text.toUtf8().size();
		} else {
			const auto info = QFileInfo(path);
			if (!info.isFile() || info.size() > textDocumentByteLimit || info.size() > 64ll * 1024 * 1024 - bytes) {
				skip(QCoreApplication::translate("LanguageReferences", "The saved source is unavailable or exceeds the reference read limit.")); continue;
			}
			const auto document = readTextFile(path);
			if (!document.editable()) { skip(document.error); continue; }
			text = document.text; encoding = textEncodingName(document.encoding); sourceBytes = std::max<qint64>(document.originalBytes.size(), text.toUtf8().size());
		}
		if (sourceBytes > textDocumentByteLimit || sourceBytes > 64ll * 1024 * 1024 - bytes) { skip(QCoreApplication::translate("LanguageReferences", "Reference sources exceed the 4 MiB file or 64 MiB total text limit.")); continue; }
		bytes += sourceBytes; ++report.filesScanned; if (buffer) { ++report.buffersScanned; }
		const auto hash = assetTextSnapshotHash(text);
		QVector<int> starts {0};
		for (qsizetype at = text.indexOf(QLatin1Char('\n')); at >= 0; at = text.indexOf(QLatin1Char('\n'), at + 1)) { starts << int(at) + 1; }
		// As LSP 3.17 Position says, a character past the line's length is the
		// line's end; a line past the last is the text's end. Clamped in place.
		const auto offset = [&](int& line, int& character) {
			if (line < 0 || character < 0) { return -1; }
			if (line >= starts.size()) { line = int(starts.size()) - 1; character = std::numeric_limits<int>::max(); }
			const int start = starts[line], end = line + 1 < starts.size() ? starts[line + 1] - 1 : int(text.size());
			character = std::min(character, end - start);
			const int at = start + character;
			return at > 0 && at < text.size() && text[at - 1].isHighSurrogate() && text[at].isLowSurrogate() ? -1 : at;
		};
		auto locations = file.value();
		std::sort(locations.begin(), locations.end(), [](const auto& a, const auto& b) { return std::tie(a.line, a.character, a.endLine, a.endCharacter) < std::tie(b.line, b.character, b.endLine, b.endCharacter); });
		QSet<QString> seen; const auto before = report.matches.size();
		for (auto at : locations) {
			if (cancel()) { break; }
			const int start = offset(at.line, at.character), end = offset(at.endLine, at.endCharacter);
			if (start < 0 || end <= start) { ++report.referenceLocationsSkipped; warn(QCoreApplication::translate("LanguageReferences", "%1: A reference range does not match the source snapshot.").arg(QDir(report.rootPath).relativeFilePath(path))); continue; }
			const QString identity = QStringLiteral("%1:%2").arg(start).arg(end);
			if (seen.contains(identity)) { continue; } seen.insert(identity);
			const int lineEnd = at.line + 1 < starts.size() ? starts[at.line + 1] - 1 : int(text.size());
			const QString line = text.mid(starts[at.line], std::min(8193, lineEnd - starts[at.line]));
			const qint64 size = (line.size() + path.size() + 256) * sizeof(QChar);
			if (size > 4ll * 1024 * 1024 - previews) {
				++report.referenceLocationsSkipped; warn(QCoreApplication::translate("LanguageReferences", "Reference previews exceed the 4 MiB display limit.")); continue;
			}
			previews += size;
			AssetTextMatch match; match.filePath = path; match.line = at.line + 1; match.column = at.character + 1; match.endLine = at.endLine + 1; match.endColumn = at.endCharacter + 1;
			match.lineText = line.simplified().left(400); match.rawLine = line; match.textSha256 = hash; match.encoding = encoding;
			if (buffer) { match.bufferId = buffer->id; match.bufferRevision = buffer->revision; }
			report.matches << match;
		}
		if (report.matches.size() > before) { ++report.filesWithMatches; }
		report.matchCount = int(report.matches.size());
		if (request.progress) { request.progress(report.filesScanned, report.matchCount); }
	}
	return report;
}

QString codeTextReferenceContextLabel(const QString& context)
{
	if (context == QStringLiteral("definition")) { return QCoreApplication::translate("LanguageReferences", "definition"); }
	if (context == QStringLiteral("comment")) { return QCoreApplication::translate("LanguageReferences", "comment"); }
	if (context == QStringLiteral("string")) { return QCoreApplication::translate("LanguageReferences", "string"); }
	return QCoreApplication::translate("LanguageReferences", "code");
}

CodeTextReferenceReport prepareCodeTextReferences(const CodeTextReferenceRequest& request)
{
	CodeTextReferenceReport result;
	AssetTextSearchReport& report = result.report;
	report = findReplaceProjectText(request.search);
	for (qsizetype i = 0; i < report.matches.size(); ++i) { result.contexts << QStringLiteral("code"); }
	result.definitions.fill(false, report.matches.size());
	if (report.matches.isEmpty() || report.cancelled) { return result; }
	const auto warn = [&](const QString& message) { report.complete = false; if (report.warnings.size() < 128) { report.warnings << message; } };
	const auto cancelled = [&]() {
		if (!request.search.isCancelled || !request.search.isCancelled()) { return false; }
		report.cancelled = true; report.complete = false; report.saveState = QStringLiteral("cancelled"); return true;
	};
	// A rename's comment and string hits are left out (a regular expression
	// search, never a rename's, keeps them all).
	const bool dropping = report.replace && !request.includeCommentsAndStrings && !request.search.regularExpression;
	QString replacement = request.search.replaceText;
	replacement.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
	replacement.replace(QLatin1Char('\r'), QLatin1Char('\n'));
	replacement.replace(QChar(0x2029), QLatin1Char('\n'));
	const qsizetype findLength = request.search.findText.size();
	QHash<QString, const AssetTextBuffer*> buffers;
	for (const AssetTextBuffer& buffer : request.search.buffers) {
		if (!buffer.id.isEmpty()) { buffers.insert(buffer.id, &buffer); }
	}
	QVector<bool> keep(report.matches.size(), true);
	// Matches come sorted by file, then line and column.
	for (qsizetype first = 0; first < report.matches.size();) {
		if (cancelled()) { return result; }
		const QString path = report.matches.at(first).filePath;
		qsizetype last = first;
		while (last < report.matches.size() && report.matches.at(last).filePath == path) { ++last; }
		const AssetTextMatch& sample = report.matches.at(first);
		// The text that was searched: the open snapshot, or the saved file as
		// long as it still reads the same.
		QString text;
		TextFileDocument source;
		bool readable = false;
		if (!sample.bufferId.isEmpty()) {
			if (const AssetTextBuffer* buffer = buffers.value(sample.bufferId, nullptr)) { text = buffer->text; readable = true; }
		} else {
			source = readTextFile(path);
			if (source.editable()) { text = source.text; readable = true; }
		}
		if (!readable || assetTextSnapshotHash(text) != sample.textSha256) {
			warn(QCoreApplication::translate("LanguageReferences", "%1 changed while it was searched, so its comments and strings could not be told apart. Search again.")
				.arg(QDir(report.rootPath).relativeFilePath(path)));
			first = last;
			continue;
		}
		QVector<qsizetype> lineStarts {0};
		for (qsizetype at = text.indexOf(QLatin1Char('\n')); at >= 0; at = text.indexOf(QLatin1Char('\n'), at + 1)) { lineStarts << at + 1; }
		QVector<qsizetype> offsets;
		offsets.reserve(last - first);
		for (qsizetype i = first; i < last; ++i) {
			const AssetTextMatch& match = report.matches.at(i);
			offsets << lineStarts.value(std::max(0, match.line - 1), text.size()) + std::max(0, match.column - 1);
		}
		const QVector<CodeTextRegion> regions = codeTextRegions(path, text, offsets);
		QSet<qsizetype> excluded;
		for (qsizetype i = first; i < last; ++i) {
			const CodeTextRegion region = regions.at(i - first);
			result.contexts[i] = region == CodeTextRegion::Comment ? QStringLiteral("comment") : region == CodeTextRegion::String ? QStringLiteral("string") : QStringLiteral("code");
			if (dropping && region != CodeTextRegion::Code) {
				keep[i] = false;
				excluded.insert(offsets.at(i - first));
				if (region == CodeTextRegion::Comment) { ++result.commentsLeftOut; } else { ++result.stringsLeftOut; }
			}
		}
		// Where the name is defined: the hit at its column, else the first on its line.
		for (const CodeTextReferenceLocation& definition : request.definitions) {
			if (key(definition.filePath) != key(path)) { continue; }
			qsizetype found = -1;
			for (qsizetype i = first; i < last && found < 0; ++i) {
				if (report.matches.at(i).line == definition.line && report.matches.at(i).column == definition.column) { found = i; }
			}
			for (qsizetype i = first; i < last && found < 0; ++i) {
				if (report.matches.at(i).line == definition.line && keep.at(i)) { found = i; }
			}
			if (found >= 0) { result.definitions[found] = true; }
		}
		if (!excluded.isEmpty()) {
			// The file's change, prepared again from its code hits alone.
			const auto change = std::find_if(report.changes.begin(), report.changes.end(), [&](const AssetTextFileChange& candidate) { return candidate.filePath == path; });
			if (change != report.changes.end()) {
				QVector<TextFileEdit> edits;
				if (!change->bufferId.isEmpty()) {
					for (const TextFileEdit& edit : std::as_const(change->edits)) {
						if (!excluded.contains(edit.offset)) { edits << edit; }
					}
				} else {
					for (qsizetype i = first; i < last; ++i) {
						const qsizetype at = offsets.at(i - first);
						if (keep.at(i) && QStringView(text).mid(at, findLength) != replacement) { edits.push_back({at, findLength, replacement}); }
					}
				}
				if (edits.isEmpty()) {
					report.changes.erase(change);
				} else if (!change->bufferId.isEmpty()) {
					change->edits = edits;
					change->replacementCount = int(edits.size());
				} else {
					QByteArray bytes;
					QString error;
					if (source.sha256 != change->originalSha256 || !encodeTextFileEdits(source, edits, &bytes, nullptr, &error)) {
						warn(QCoreApplication::translate("LanguageReferences", "Unable to prepare the rename of %1: %2").arg(QDir(report.rootPath).relativeFilePath(path),
							error.isEmpty() ? QCoreApplication::translate("LanguageReferences", "the file changed while it was searched.") : error));
					} else {
						change->replacementBytes = bytes;
						change->replacementCount = int(edits.size());
					}
				}
			}
			// Each remaining hit's line as it reads after the code hits are renamed.
			for (qsizetype i = first; i < last;) {
				const int line = report.matches.at(i).line;
				qsizetype end = i;
				while (end < last && report.matches.at(end).line == line) { ++end; }
				const QString raw = report.matches.at(i).rawLine;
				QString after;
				qsizetype copied = 0;
				for (qsizetype k = i; k < end; ++k) {
					if (!keep.at(k)) { continue; }
					const qsizetype column = report.matches.at(k).column - 1;
					after += QStringView(raw).mid(copied, column - copied);
					after += replacement;
					copied = column + findLength;
				}
				after += QStringView(raw).mid(copied);
				for (qsizetype k = i; k < end; ++k) { report.matches[k].replacementLine = after; }
				i = end;
			}
		}
		first = last;
	}
	if (result.commentsLeftOut + result.stringsLeftOut > 0) {
		QVector<AssetTextMatch> matches;
		QStringList contexts;
		QVector<bool> definitions;
		QSet<QString> files;
		for (qsizetype i = 0; i < report.matches.size(); ++i) {
			if (!keep.at(i)) { continue; }
			matches << report.matches.at(i);
			contexts << result.contexts.at(i);
			definitions << result.definitions.at(i);
			files.insert(report.matches.at(i).filePath);
		}
		report.matches = matches;
		result.contexts = contexts;
		result.definitions = definitions;
		report.matchCount = int(matches.size());
		report.replacementCount = int(matches.size());
		report.filesWithMatches = int(files.size());
		if (!report.cancelled) { report.saveState = !report.complete ? QStringLiteral("failed") : report.changes.isEmpty() ? QStringLiteral("clean") : QStringLiteral("modified"); }
	}
	// The definitions first, then the other hits in file and line order.
	QVector<qsizetype> order;
	order.reserve(report.matches.size());
	for (qsizetype i = 0; i < report.matches.size(); ++i) { if (result.definitions.at(i)) { order << i; } }
	if (!order.isEmpty() && order.size() < report.matches.size()) {
		for (qsizetype i = 0; i < report.matches.size(); ++i) { if (!result.definitions.at(i)) { order << i; } }
		QVector<AssetTextMatch> matches;
		QStringList contexts;
		QVector<bool> definitions;
		for (const qsizetype i : std::as_const(order)) {
			matches << report.matches.at(i);
			contexts << result.contexts.at(i);
			definitions << result.definitions.at(i);
		}
		report.matches = matches;
		result.contexts = contexts;
		result.definitions = definitions;
	}
	return result;
}

} // namespace slopstudio
