#include "core/compiler_runner.h"

#include "core/compiler_artifact_validation.h"
#include "core/compiler_known_issues.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>

namespace slopstudio {

namespace {

CompilerTaskLogEntry logEntry(const QString& level, const QString& message)
{
	return {QDateTime::currentDateTimeUtc(), level, message};
}

void appendLog(CompilerCommandManifest* manifest, const CompilerRunCallbacks& callbacks, const QString& level, const QString& message)
{
	if (!manifest || message.trimmed().isEmpty()) {
		return;
	}
	const CompilerTaskLogEntry entry = logEntry(level, message.trimmed());
	manifest->taskLog.push_back(entry);
	if (callbacks.logEntry) {
		callbacks.logEntry(entry);
	}
}

CompilerFileHash hashFile(const QString& path)
{
	CompilerFileHash hash;
	hash.path = QDir::cleanPath(path);
	const QFileInfo info(hash.path);
	hash.exists = info.isFile();
	hash.sizeBytes = hash.exists ? info.size() : 0;
	if (!hash.exists) {
		return hash;
	}

	QFile file(hash.path);
	if (!file.open(QIODevice::ReadOnly)) {
		return hash;
	}
	QCryptographicHash digest(QCryptographicHash::Sha256);
	while (!file.atEnd()) {
		digest.addData(file.read(64 * 1024));
	}
	hash.sha256 = QString::fromLatin1(digest.result().toHex());
	return hash;
}

// Extensions SlopStudio is willing to treat as a diagnostic's source file: map sources and
// artifacts, and the game code and scripts a compiler reports on (QuakeC .qc/.qh and its progs.src,
// Quake II/III C and C++ (cc, cxx, hh, hxx and inl too, for game code a custom-program stage
// builds with make or cmake), ACS, ZScript, DECORATE, Doom 3 materials and entity definitions).
const char* kDiagnosticPathExtensions = "map|bsp|wad|shader|cfg|script|txt|c|cpp|h|hpp|cc|cxx|hh|hxx|inl|pts|prt|lin|lit|pk3|mdl|md3|wal|tga|jpg|def|ent|qc|qh|src|acs|zs|zsc|dec|mtr|fgd";

// Compiler output is decoded once, from a complete byte buffer. SlopMap2 formats its log through
// fmt and emits UTF-8, while SlopMap3 echoes the narrow argv it was handed, which on Windows is the
// ANSI codepage; decoding UTF-8 first with a local-8-bit fallback covers both without forcing either.
QString decodeToolOutput(const QByteArray& bytes)
{
	QStringDecoder utf8(QStringConverter::Utf8);
	const QString text = utf8.decode(bytes);
	if (utf8.hasError()) {
		return QString::fromLocal8Bit(bytes);
	}
	return text;
}

QString stripTrailingCarriageReturn(const QString& line)
{
	QString stripped = line;
	while (stripped.endsWith('\r')) {
		stripped.chop(1);
	}
	return stripped;
}

// What a terminal shows for one line of output. SlopMap2 draws its progress as
// "[ 42%]  est: 00:00:03\r" and a spinner "[.   ]\r", each returning to the start of the line with no
// line feed (external/compilers/slopmap2/src/common/log.cc, logging::percent), so the next message
// arrives glued to every snapshot printed before it: "[ 42%]  est: 00:00:03\rWARNING: 34: microbrush".
// Only the text after the last carriage return is the line; what came before it was overwritten.
QString terminalLineText(const QString& rawLine)
{
	const QString stripped = stripTrailingCarriageReturn(rawLine);
	const qsizetype lastReturn = stripped.lastIndexOf(QLatin1Char('\r'));
	return lastReturn < 0 ? stripped : stripped.mid(lastReturn + 1);
}

// Tools that colour their console output, as SlopMap2 does, wrap their
// messages in ECMA-48 escape sequences: "ESC [ ... final byte" (CSI), "ESC ]
// ... BEL" (OSC), or a two-byte escape. Left in, they show as stray
// characters in the Problems list and the logs, and hide a leading level from
// the diagnostic parser.
QString stripTerminalEscapes(const QString& line)
{
	if (!line.contains(QChar(0x1b))) {
		return line;
	}
	static const QRegularExpression escapes(QStringLiteral(R"re(\x1B(?:\[[0-?]*[ -/]*[@-~]|\][^\x07\x1B]*(?:\x07|\x1B\\)|[@-_]))re"));
	return QString(line).remove(escapes);
}

// One line of a tool's output as it is logged and parsed.
QString outputLineText(const QString& rawLine)
{
	return stripTerminalEscapes(terminalLineText(rawLine));
}

// Both SlopMap2 (src/common/log.cc, exit_on_exception) and SlopMap3
// (tools/quake3/common/inout.cpp, Error) print a banner line and then the message on the next line.
bool isFatalErrorBanner(const QString& trimmedLine)
{
	static const QRegularExpression bannerPattern(QStringLiteral(R"regex(^\*{3,}\s*(?:FATAL\s+)?ERROR\s*\*{3,}$)regex"), QRegularExpression::CaseInsensitiveOption);
	return bannerPattern.match(trimmedLine).hasMatch();
}

// Zero-count summaries such as "0 errors", "no warnings" or "Error count: 0" are status lines, not diagnostics.
bool isZeroCountSummary(const QString& trimmedLine)
{
	static const QRegularExpression leadingZero(QStringLiteral(R"regex(^\s*0\s+(?:errors?|warnings?)\b)regex"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression wordZero(QStringLiteral(R"regex(\b(?:no|zero)\s+(?:errors?|warnings?)\b)regex"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression countZero(QStringLiteral(R"regex(\b(?:errors?|warnings?)\s*(?:count)?\s*[:=]\s*0\b)regex"), QRegularExpression::CaseInsensitiveOption);
	return leadingZero.match(trimmedLine).hasMatch() || wordZero.match(trimmedLine).hasMatch() || countZero.match(trimmedLine).hasMatch();
}

QString diagnosticLevelForToken(const QString& token)
{
	const QString lower = token.toLower();
	if (lower.startsWith(QStringLiteral("warn"))) {
		return QStringLiteral("warning");
	}
	return QStringLiteral("error");
}

// A plausible diagnostic either starts with a level token or carries "<level>:" somewhere in the line.
// Plain substring matching used to classify "0 errors", "--leaktest" and similar status text. A
// warning id may stand between the level and the colon: FTEQCC prints "file:line: warning F307: ..."
// and "werror" for a warning made an error (engine/qclib/qcc_pr_lex.c, QCC_PR_PrintWarning), MSVC
// "file(line): error C2065: ...".
QString diagnosticLevelForLine(const QString& trimmedLine)
{
	if (trimmedLine.isEmpty() || isZeroCountSummary(trimmedLine)) {
		return {};
	}
	static const QRegularExpression leadingToken(QStringLiteral(R"regex(^\s*(?:\[[^\]\r\n]*\]\s*)?(fatal error|fatal|werror|error|warning|warn)\b)regex"), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch leading = leadingToken.match(trimmedLine);
	if (leading.hasMatch()) {
		return diagnosticLevelForToken(leading.captured(1));
	}
	static const QRegularExpression colonToken(QStringLiteral(R"regex(\b(fatal error|fatal|werror|error|warning|warn)(?:\s+[A-Z]{1,3}\d{2,5})?\s*:)regex"), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch colon = colonToken.match(trimmedLine);
	if (colon.hasMatch()) {
		return diagnosticLevelForToken(colon.captured(1));
	}
	return {};
}

void applyDiagnosticLocation(CompilerDiagnostic* diagnostic, const QString& text)
{
	if (!diagnostic) {
		return;
	}

	// SlopMap2 reports locations as "<source>[line N]" (src/include/common/parser.hh, the
	// parser_source_location formatter), not as "path:N".
	static const QRegularExpression bracketLinePattern(QStringLiteral(R"regex(\[line\s+(\d+)\])regex"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression bracketSourcePattern(QString::fromLatin1(R"regex(((?:[A-Za-z]:)?[^\s\[\]":]+\.(?:%1))\s*\[line\s+\d+\])regex").arg(QString::fromLatin1(kDiagnosticPathExtensions)), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch bracketLine = bracketLinePattern.match(text);
	if (bracketLine.hasMatch()) {
		diagnostic->line = bracketLine.captured(1).toInt();
		const QRegularExpressionMatch bracketSource = bracketSourcePattern.match(text);
		if (bracketSource.hasMatch()) {
			diagnostic->filePath = QDir::cleanPath(bracketSource.captured(1));
		}
		return;
	}

	// Many qbsp warnings are "WARNING: <line>: message" with no file name at all.
	static const QRegularExpression bareLinePattern(QStringLiteral(R"regex(^\s*(?:fatal error|fatal|werror|error|warning|warn)(?:\s+[A-Z]{1,3}\d{2,5})?\s*:\s*(\d+)\s*:)regex"), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch bareLine = bareLinePattern.match(text);
	if (bareLine.hasMatch()) {
		diagnostic->line = bareLine.captured(1).toInt();
		return;
	}

	// The unquoted form reads lazily up to a listed extension, so the extension has to end the name:
	// without the lookahead "C:/Users/john.clark/maps/e1m1.map:120" stopped at "john.c",
	// "mathlib.cpp:44" at "mathlib.c" and "textures/base.wall/metal.tga" at "base.wal", each losing
	// the real file and its line.
	static const QRegularExpression pathPattern(QString::fromLatin1(R"regex((?:"([^"\n\r]+?\.(?:%1))"|((?:[A-Za-z]:)?[^:\n\r\t ]+?\.(?:%1))(?![\w/\\-]|\.\w))(?:[:(](\d+))?(?:[:,](\d+))?)regex").arg(QString::fromLatin1(kDiagnosticPathExtensions)), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch match = pathPattern.match(text);
	if (match.hasMatch()) {
		const QString quotedPath = match.captured(1);
		diagnostic->filePath = QDir::cleanPath(quotedPath.isEmpty() ? match.captured(2) : quotedPath);
		diagnostic->line = match.captured(3).toInt();
		diagnostic->column = match.captured(4).toInt();
	}
}

// Incremental, line-at-a-time diagnostic parser. It keeps the pending fatal-error banner per channel
// so the banner and the message that follows it are reported as one diagnostic.
class CompilerDiagnosticParser
{
public:
	CompilerDiagnosticParser() = default;
	// A profile's own patterns (CompilerProfileDescriptor::diagnosticPatterns), tried before the
	// generic rules; one that does not compile is left out.
	explicit CompilerDiagnosticParser(const QStringList& patterns)
	{
		for (const QString& pattern : patterns) {
			const QRegularExpression expression(pattern, QRegularExpression::CaseInsensitiveOption);
			if (!pattern.trimmed().isEmpty() && expression.isValid()) {
				m_patterns.push_back(expression);
			}
		}
	}

	bool consume(const QString& rawLine, const QString& channel, CompilerDiagnostic* out)
	{
		const QString text = stripTrailingCarriageReturn(rawLine).trimmed();
		if (text.isEmpty()) {
			return false;
		}

		for (const QRegularExpression& pattern : std::as_const(m_patterns)) {
			const QRegularExpressionMatch match = pattern.match(text);
			if (!match.hasMatch()) {
				continue;
			}
			const auto group = [&match, &pattern](const QString& name) {
				return pattern.namedCaptureGroups().contains(name) ? match.captured(name).trimmed() : QString();
			};
			CompilerDiagnostic diagnostic;
			const QString level = group(QStringLiteral("level"));
			diagnostic.level = level.isEmpty() ? QStringLiteral("error") : diagnosticLevelForToken(level);
			diagnostic.channel = channel;
			diagnostic.rawLine = text;
			const QString message = group(QStringLiteral("message"));
			diagnostic.message = message.isEmpty() ? text : message;
			const QString file = group(QStringLiteral("file"));
			diagnostic.filePath = file.isEmpty() ? QString() : QDir::cleanPath(file);
			diagnostic.line = group(QStringLiteral("line")).toInt();
			diagnostic.column = group(QStringLiteral("column")).toInt();
			if (out) {
				*out = diagnostic;
			}
			return true;
		}

		QString& pendingBanner = channel == QStringLiteral("stderr") ? m_pendingStderrBanner : m_pendingStdoutBanner;
		if (!pendingBanner.isEmpty()) {
			CompilerDiagnostic diagnostic;
			diagnostic.level = QStringLiteral("error");
			diagnostic.channel = channel;
			diagnostic.rawLine = QStringLiteral("%1\n%2").arg(pendingBanner, text);
			diagnostic.message = text;
			applyDiagnosticLocation(&diagnostic, text);
			pendingBanner.clear();
			if (out) {
				*out = diagnostic;
			}
			return true;
		}

		if (isFatalErrorBanner(text)) {
			pendingBanner = text;
			return false;
		}

		const QString level = diagnosticLevelForLine(text);
		if (level.isEmpty()) {
			return false;
		}

		CompilerDiagnostic diagnostic;
		diagnostic.level = level;
		diagnostic.channel = channel;
		diagnostic.rawLine = text;
		diagnostic.message = text;
		applyDiagnosticLocation(&diagnostic, text);
		if (out) {
			*out = diagnostic;
		}
		return true;
	}

	// A banner with no message after it is still an error worth reporting.
	QVector<CompilerDiagnostic> flush()
	{
		QVector<CompilerDiagnostic> diagnostics;
		for (const QString& channel : {QStringLiteral("stdout"), QStringLiteral("stderr")}) {
			QString& pendingBanner = channel == QStringLiteral("stderr") ? m_pendingStderrBanner : m_pendingStdoutBanner;
			if (pendingBanner.isEmpty()) {
				continue;
			}
			CompilerDiagnostic diagnostic;
			diagnostic.level = QStringLiteral("error");
			diagnostic.channel = channel;
			diagnostic.rawLine = pendingBanner;
			diagnostic.message = pendingBanner;
			diagnostics.push_back(diagnostic);
			pendingBanner.clear();
		}
		return diagnostics;
	}

private:
	QVector<QRegularExpression> m_patterns;
	QString m_pendingStdoutBanner;
	QString m_pendingStderrBanner;
};

void refreshFileHashes(CompilerCommandManifest* manifest)
{
	if (!manifest) {
		return;
	}
	manifest->inputHashes.clear();
	for (const QString& path : manifest->inputPaths) {
		manifest->inputHashes.push_back(hashFile(path));
	}
	manifest->outputHashes.clear();
	for (const QString& path : manifest->expectedOutputPaths) {
		manifest->outputHashes.push_back(hashFile(path));
	}
}

QStringList existingOutputs(const QStringList& paths)
{
	QStringList outputs;
	for (const QString& path : paths) {
		const QString cleaned = QDir::cleanPath(path);
		if (QFileInfo(cleaned).isFile() && !outputs.contains(cleaned)) {
			outputs.push_back(cleaned);
		}
	}
	return outputs;
}

bool containsTrimmed(const QStringList& values, const QString& candidate)
{
	const QString trimmed = candidate.trimmed();
	for (const QString& value : values) {
		if (value.trimmed() == trimmed) {
			return true;
		}
	}
	return false;
}

void appendWarning(CompilerRunResult* result, const CompilerRunCallbacks& callbacks, const QString& message)
{
	if (!result || message.trimmed().isEmpty()) {
		return;
	}
	const QString warning = message.trimmed();
	if (!containsTrimmed(result->manifest.warnings, warning)) {
		result->manifest.warnings.push_back(warning);
	}
	appendLog(&result->manifest, callbacks, QStringLiteral("warning"), warning);
}

void appendError(CompilerRunResult* result, const CompilerRunCallbacks& callbacks, const QString& message)
{
	if (!result || message.trimmed().isEmpty()) {
		return;
	}
	const QString error = message.trimmed();
	if (!containsTrimmed(result->manifest.errors, error)) {
		result->manifest.errors.push_back(error);
	}
	appendLog(&result->manifest, callbacks, QStringLiteral("error"), error);
}

bool manifestHasWarnings(const CompilerCommandManifest& manifest)
{
	return !manifest.warnings.isEmpty() || !manifest.knownIssueWarnings.isEmpty() || !manifest.preflightWarnings.isEmpty();
}

// A tool that exited 0 produced its artifacts, so an error-shaped output line is reported rather
// than fatal: SlopMap2 prints non-fatal "ERROR: ..." notices (src/common/bspfile_common.cc,
// src/common/bspxfile.cc) and carries on. The run is not clean either, so it lands on Warning.
OperationState successfulRunState(const CompilerCommandManifest& manifest)
{
	return manifestHasWarnings(manifest) || !manifest.errors.isEmpty() ? OperationState::Warning : OperationState::Completed;
}

void surfacePreflightFindings(CompilerRunResult* result, const CompilerRunCallbacks& callbacks)
{
	if (!result) {
		return;
	}
	for (const QString& note : result->manifest.knownIssueNotes) {
		appendLog(&result->manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Known issue note: %1").arg(note));
	}
	QStringList categorizedWarnings;
	for (const QString& warning : result->manifest.knownIssueWarnings) {
		categorizedWarnings.push_back(warning.trimmed());
		appendLog(&result->manifest, callbacks, QStringLiteral("warning"), QCoreApplication::translate("SlopStudioCompilerRunner", "Known issue warning: %1").arg(warning));
	}
	for (const QString& warning : result->manifest.preflightWarnings) {
		categorizedWarnings.push_back(warning.trimmed());
		appendLog(&result->manifest, callbacks, QStringLiteral("warning"), QCoreApplication::translate("SlopStudioCompilerRunner", "Preflight warning: %1").arg(warning));
	}
	for (const QString& warning : result->manifest.warnings) {
		if (!containsTrimmed(categorizedWarnings, warning)) {
			appendLog(&result->manifest, callbacks, QStringLiteral("warning"), QCoreApplication::translate("SlopStudioCompilerRunner", "Plan warning: %1").arg(warning));
		}
	}
	for (const QString& error : result->manifest.errors) {
		appendLog(&result->manifest, callbacks, QStringLiteral("error"), QCoreApplication::translate("SlopStudioCompilerRunner", "Preflight error: %1").arg(error));
	}
}

void appendNote(CompilerRunResult* result, const CompilerRunCallbacks& callbacks, const QString& message)
{
	if (!result || message.trimmed().isEmpty()) {
		return;
	}
	const QString note = message.trimmed();
	if (!containsTrimmed(result->manifest.knownIssueNotes, note)) {
		result->manifest.knownIssueNotes.push_back(note);
	}
	appendLog(&result->manifest, callbacks, QStringLiteral("info"), note);
}

// Run the upstream issue catalog over the run's diagnostics so real warnings and errors gain
// upstream context. A match explains a diagnostic that has already decided how the run ended, so it
// is recorded as a note and never as a warning of its own: it must not turn a clean run into Warning.
void enrichWithKnownIssues(CompilerRunResult* result, const CompilerRunCallbacks& callbacks)
{
	if (!result) {
		return;
	}
	for (const CompilerKnownIssueMatch& match : compilerKnownIssuesForDiagnostics(result->diagnostics, result->manifest.toolId, result->manifest.profileId)) {
		appendNote(result, callbacks, QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler output matches upstream issue #%1 (keyword \"%2\"): %3 Action: %4")
			.arg(match.issue.issueId, match.matchedKeyword, match.issue.warningText, match.issue.actionText));
	}
}

bool profileWritesLeakFiles(const CompilerCommandManifest& manifest)
{
	if (manifest.stageId.compare(QStringLiteral("qbsp"), Qt::CaseInsensitive) == 0
		|| manifest.toolId.compare(QStringLiteral("slopmap2-bsp"), Qt::CaseInsensitive) == 0) {
		return true;
	}
	// dmap writes "<map>.lin" when the map leaks and then writes no .proc
	// (DOOM-3 neo/tools/compilers/dmap/leakfile.cpp and dmap.cpp).
	if (manifest.stageId.compare(QStringLiteral("dmap"), Qt::CaseInsensitive) == 0) {
		return true;
	}
	// SlopMap3's BSPMain removes "<source>.lin" at startup and LeakFile() rewrites it when the map
	// leaks, after which the process still exits 0
	// (external/compilers/slopmap3/tools/quake3/q3map2/bsp.cpp and leakfile.cpp). Only the BSP
	// stage does that: -vis and -light never remove the file, so a stale .lin must not be read back
	// as a fresh leak there.
	return manifest.toolId.compare(QStringLiteral("slopmap3"), Qt::CaseInsensitive) == 0
		&& manifest.stageId.compare(QStringLiteral("bsp"), Qt::CaseInsensitive) == 0;
}

// SlopMap2 bsp writes "<bsp>.pts" (plus "<bsp>.leak.prt"); SlopMap3 writes "<source>.lin".
bool isLeakPointFile(const QString& path)
{
	return path.endsWith(QStringLiteral(".pts"), Qt::CaseInsensitive)
		|| path.endsWith(QStringLiteral(".lin"), Qt::CaseInsensitive);
}

struct LeakFileState
{
	QDateTime lastModifiedUtc;
	qint64 sizeBytes = -1;
};

using LeakFileSnapshot = QHash<QString, LeakFileState>;

// Taken immediately before the process starts. A leak point file that was already on disk proves
// nothing on its own: qbsp only removes stale .bsp/.prt/.pts files when neither -onlyents nor
// -convert is in play (external/compilers/slopmap2/src/qbsp/qbsp.cc), so an entity-only recompile of
// a repaired map leaves the old .pts sitting beside the BSP.
LeakFileSnapshot captureLeakFileSnapshot(const CompilerCommandManifest& manifest)
{
	LeakFileSnapshot snapshot;
	if (!profileWritesLeakFiles(manifest)) {
		return snapshot;
	}
	for (const QString& path : manifest.optionalOutputPaths) {
		if (!isLeakPointFile(path)) {
			continue;
		}
		const QString cleaned = QDir::cleanPath(path);
		const QFileInfo info(cleaned);
		if (!info.isFile()) {
			continue;
		}
		LeakFileState state;
		state.lastModifiedUtc = info.lastModified().toUTC();
		state.sizeBytes = info.size();
		snapshot.insert(cleaned, state);
	}
	return snapshot;
}

bool leakFileIsFresh(const LeakFileSnapshot& snapshot, const QString& cleanedPath, const QFileInfo& info, const QDateTime& startedUtc)
{
	const LeakFileSnapshot::const_iterator previous = snapshot.constFind(cleanedPath);
	if (previous == snapshot.constEnd()) {
		return true;
	}
	if (previous->sizeBytes != info.size() || previous->lastModifiedUtc != info.lastModified().toUTC()) {
		return true;
	}
	// An in-place rewrite of identical bytes within one coarse timestamp tick (FAT granularity or a
	// network share) looks unchanged, so fall back to the timestamp. Erring towards reporting a leak
	// is the safe direction; silently dropping a real one is not.
	return startedUtc.isValid() && info.lastModified().toUTC() >= startedUtc.addSecs(-2);
}

void detectLeak(CompilerRunResult* result, const LeakFileSnapshot& preRunLeakFiles, const CompilerRunCallbacks& callbacks)
{
	if (!result || !profileWritesLeakFiles(result->manifest)) {
		return;
	}

	QString freshLeakFilePath;
	QString staleLeakFilePath;
	for (const QString& path : result->manifest.optionalOutputPaths) {
		if (!isLeakPointFile(path)) {
			continue;
		}
		const QString cleaned = QDir::cleanPath(path);
		const QFileInfo info(cleaned);
		if (!info.isFile()) {
			continue;
		}
		if (leakFileIsFresh(preRunLeakFiles, cleaned, info, result->manifest.startedUtc)) {
			freshLeakFilePath = cleaned;
			break;
		}
		if (staleLeakFilePath.isEmpty()) {
			staleLeakFilePath = cleaned;
		}
	}
	if (!freshLeakFilePath.isEmpty()) {
		result->leakDetected = true;
		result->leakPointFilePath = freshLeakFilePath;
	}

	const QString output = QStringLiteral("%1\n%2").arg(result->stdoutText, result->stderrText);

	// SlopMap2 bsp names the entity it reached and where (src/qbsp/outside.cc).
	static const QRegularExpression occupantPattern(QStringLiteral(R"regex(Reached occupant\s+"([^"]*)"\s+at\s+\(([^)]*)\))regex"), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch occupant = occupantPattern.match(output);
	if (occupant.hasMatch()) {
		result->leakDetected = true;
		result->leakOccupantClassname = occupant.captured(1).trimmed();
		result->leakPointText = occupant.captured(2).trimmed();
	}

	// SlopMap3 prints a "******* leaked *******" banner from Leak_feedback() and
	// "Entity <n>, Brush <m>: Entity leaked" from xml_Select()
	// (external/compilers/slopmap3/tools/quake3/q3map2/leakfile.cpp and common/inout.cpp). It
	// reports no classname and no coordinates, so only the entity index is available.
	static const QRegularExpression q3LeakBannerPattern(QStringLiteral(R"regex(\*{3,}\s*leaked\s*\*{3,})regex"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression q3LeakEntityPattern(QStringLiteral(R"regex(Entity\s+(-?\d+),\s*Brush\s+-?\d+:\s*Entity leaked)regex"), QRegularExpression::CaseInsensitiveOption);
	const QRegularExpressionMatch q3LeakEntity = q3LeakEntityPattern.match(output);
	if (q3LeakEntity.hasMatch() || q3LeakBannerPattern.match(output).hasMatch()) {
		result->leakDetected = true;
	}

	if (result->leakDetected && result->leakPointFilePath.isEmpty() && !staleLeakFilePath.isEmpty()) {
		// The compiler output proves the leak, so keep a usable path even when the file on disk did
		// not visibly change.
		result->leakPointFilePath = staleLeakFilePath;
	}

	if (!result->leakDetected) {
		if (!staleLeakFilePath.isEmpty()) {
			appendLog(&result->manifest, callbacks, QStringLiteral("info"),
				QCoreApplication::translate("SlopStudioCompilerRunner", "A leak point file (%1) is present but predates this run; it was left by an earlier compile.")
					.arg(QDir::toNativeSeparators(staleLeakFilePath)));
		}
		return;
	}

	QString message = QCoreApplication::translate("SlopStudioCompilerRunner", "LEAK: the map is not sealed, so visibility and lighting data will be wrong.");
	if (!result->leakOccupantClassname.isEmpty()) {
		message += QLatin1Char(' ');
		message += result->leakPointText.isEmpty()
			? QCoreApplication::translate("SlopStudioCompilerRunner", "The compiler reached the entity \"%1\" from the void.").arg(result->leakOccupantClassname)
			: QCoreApplication::translate("SlopStudioCompilerRunner", "The compiler reached the entity \"%1\" at (%2) from the void.").arg(result->leakOccupantClassname, result->leakPointText);
	} else if (q3LeakEntity.hasMatch()) {
		message += QLatin1Char(' ');
		message += QCoreApplication::translate("SlopStudioCompilerRunner", "The compiler reached map entity %1 from the void.").arg(q3LeakEntity.captured(1));
	}
	if (!result->leakPointFilePath.isEmpty()) {
		message += QLatin1Char(' ');
		message += QCoreApplication::translate("SlopStudioCompilerRunner", "Load the leak point file %1 in the editor to follow the leak line.").arg(QDir::toNativeSeparators(result->leakPointFilePath));
	}
	// -leaktest makes qbsp print this and exit 1 on purpose, after the leak files are written
	// (external/compilers/slopmap2/src/qbsp/outside.cc).
	if (result->exitCode != 0 && output.contains(QStringLiteral("Aborting because -leaktest was used"))) {
		message += QLatin1Char(' ');
		message += QCoreApplication::translate("SlopStudioCompilerRunner", "The non-zero exit code is the expected -leaktest behaviour rather than a separate compile error.");
	}
	appendWarning(result, callbacks, message);
}

QString cleanAbsoluteDirectoryPath(const QString& path)
{
	if (path.trimmed().isEmpty()) {
		return {};
	}
	return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString compilerTempTemplatePath()
{
	return QDir(QDir::tempPath()).filePath(QStringLiteral("slopstudio-compiler-XXXXXX"));
}

void applyIsolatedTempEnvironment(QProcess* process, CompilerCommandManifest* manifest, const QString& tempPath)
{
	if (!process || tempPath.trimmed().isEmpty()) {
		return;
	}
	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	environment.insert(QStringLiteral("TMP"), tempPath);
	environment.insert(QStringLiteral("TEMP"), tempPath);
	environment.insert(QStringLiteral("TMPDIR"), tempPath);
	process->setProcessEnvironment(environment);
	if (manifest) {
		manifest->environmentSubset.insert(QStringLiteral("TMP"), tempPath);
		manifest->environmentSubset.insert(QStringLiteral("TEMP"), tempPath);
		manifest->environmentSubset.insert(QStringLiteral("TMPDIR"), tempPath);
	}
}

void addManifestProvenanceWarnings(CompilerRunResult* result, const CompilerRunCallbacks& callbacks)
{
	if (!result) {
		return;
	}
	if (result->manifest.schemaVersion != CompilerCommandManifest::kSchemaVersion) {
		appendWarning(result, callbacks, QCoreApplication::translate("SlopStudioCompilerRunner", "Manifest schema version differs from the current compiler manifest schema."));
	}
	if (result->manifest.createdUtc.isValid() == false) {
		appendWarning(result, callbacks, QCoreApplication::translate("SlopStudioCompilerRunner", "Manifest creation timestamp is missing or invalid."));
	}
	if (result->manifest.profileId.trimmed().isEmpty()) {
		appendWarning(result, callbacks, QCoreApplication::translate("SlopStudioCompilerRunner", "Manifest profile provenance is missing."));
	} else if (!result->plan.profileFound) {
		appendWarning(result, callbacks, QCoreApplication::translate("SlopStudioCompilerRunner", "Manifest profile is no longer registered in this build."));
	}
	if (result->manifest.toolId.trimmed().isEmpty()) {
		appendWarning(result, callbacks, QCoreApplication::translate("SlopStudioCompilerRunner", "Manifest tool provenance is missing."));
	}
	if (result->manifest.commandLine.trimmed().isEmpty() && !result->manifest.program.trimmed().isEmpty()) {
		appendWarning(result, callbacks, QCoreApplication::translate("SlopStudioCompilerRunner", "Manifest command line was reconstructed from program and arguments."));
	}
}

void finishResult(CompilerRunResult* result, OperationState state, const QString& error = QString())
{
	if (!result) {
		return;
	}
	result->state = state;
	result->manifest.state = state;
	result->manifest.finishedUtc = QDateTime::currentDateTimeUtc();
	result->manifest.durationMs = result->durationMs;
	result->manifest.exitCode = result->exitCode;
	result->manifest.stdoutText = result->stdoutText;
	result->manifest.stderrText = result->stderrText;
	result->manifest.diagnostics = result->diagnostics;
	result->manifest.registeredOutputPaths = result->registeredOutputPaths;
	if (!error.trimmed().isEmpty()) {
		result->error = error.trimmed();
		result->manifest.errors.push_back(result->error);
	}
	refreshFileHashes(&result->manifest);
}

CompilerArtifactValidationReport validateCompletedArtifacts(CompilerRunResult* result, const CompilerRunCallbacks& callbacks)
{
	if (!result) {
		return {};
	}
	appendLog(&result->manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Validating compiler output artifacts."));
	const CompilerArtifactValidationReport report = validateCompilerArtifacts(result->manifest, callbacks.cancellationRequested);
	for (const QString& warning : report.warnings) {
		appendWarning(result, callbacks, warning);
	}
	for (const QString& error : report.errors) {
		appendError(result, callbacks, error);
	}
	return report;
}

// idTech4 games colour their console text with "^" and a digit (idStr's
// colour escapes); the log and the Problems list show the words only.
QString withoutIdTechColourCodes(const QString& line)
{
	if (!line.contains(QLatin1Char('^'))) {
		return line;
	}
	static const QRegularExpression codes(QStringLiteral("\\^[0-9]"));
	return QString(line).remove(codes);
}

bool copyReplacing(const QString& source, const QString& destination, QString* error)
{
	if (!QDir().mkpath(QFileInfo(destination).absolutePath())) {
		*error = QCoreApplication::translate("SlopStudioCompilerRunner", "Unable to create %1.").arg(QDir::toNativeSeparators(QFileInfo(destination).absolutePath()));
		return false;
	}
	QFile input(source);
	if (!input.open(QIODevice::ReadOnly)) {
		*error = QCoreApplication::translate("SlopStudioCompilerRunner", "Unable to read %1: %2").arg(QDir::toNativeSeparators(source), input.errorString());
		return false;
	}
	QSaveFile output(destination);
	if (!output.open(QIODevice::WriteOnly)) {
		*error = QCoreApplication::translate("SlopStudioCompilerRunner", "Unable to write %1: %2").arg(QDir::toNativeSeparators(destination), output.errorString());
		return false;
	}
	while (!input.atEnd()) {
		const QByteArray chunk = input.read(1 << 20);
		if ((chunk.isEmpty() && input.error() != QFileDevice::NoError) || output.write(chunk) != chunk.size()) {
			output.cancelWriting();
			*error = QCoreApplication::translate("SlopStudioCompilerRunner", "Unable to copy %1 to %2.").arg(QDir::toNativeSeparators(source), QDir::toNativeSeparators(destination));
			return false;
		}
	}
	if (!output.commit()) {
		*error = QCoreApplication::translate("SlopStudioCompilerRunner", "Unable to write %1: %2").arg(QDir::toNativeSeparators(destination), output.errorString());
		return false;
	}
	return true;
}

QStringList stagedInputNames(const CompilerGameStaging& staging)
{
	QStringList names;
	for (const CompilerFileCopy& copy : staging.inputs) {
		names << QFileInfo(copy.destinationPath).fileName();
	}
	return names;
}

// What the tool wrote for this map in the staging game folder: files named
// "<map>.*" that are not its own inputs (the map, its .script, a region file).
QFileInfoList stagedOutputFiles(const CompilerGameStaging& staging)
{
	QFileInfoList files;
	const QStringList inputs = stagedInputNames(staging);
	for (const QFileInfo& file : QDir(staging.outputDirectory).entryInfoList(QDir::Files)) {
		const QString suffix = file.suffix().toLower();
		if (!file.fileName().startsWith(staging.outputPrefix, Qt::CaseInsensitive) || inputs.contains(file.fileName(), Qt::CaseInsensitive)
			|| suffix == QStringLiteral("map") || suffix == QStringLiteral("script") || suffix == QStringLiteral("reg")) {
			continue;
		}
		files << file;
	}
	return files;
}

// Before the process starts: the staging game folder exists, what an earlier
// run of this map left there is gone (it would be collected as this run's),
// and the map is copied in for the game to read.
bool prepareGameStaging(CompilerRunResult* result, const CompilerRunCallbacks& callbacks, QString* error)
{
	const CompilerGameStaging& staging = result->manifest.gameStaging;
	if (!QDir().mkpath(staging.outputDirectory)) {
		*error = QCoreApplication::translate("SlopStudioCompilerRunner", "Unable to create the game folder staging %1.").arg(QDir::toNativeSeparators(staging.outputDirectory));
		return false;
	}
	if (!staging.collectDirectory.isEmpty()) {
		for (const QFileInfo& file : stagedOutputFiles(staging)) {
			QFile::remove(file.absoluteFilePath());
		}
	}
	if (!staging.consoleLogPath.isEmpty()) {
		QFile::remove(staging.consoleLogPath);
	}
	for (const CompilerFileCopy& copy : staging.inputs) {
		if (!copyReplacing(copy.sourcePath, copy.destinationPath, error)) {
			return false;
		}
		appendLog(&result->manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Staged %1 for the game: %2")
			.arg(QDir::toNativeSeparators(copy.sourcePath), QDir::toNativeSeparators(copy.destinationPath)));
	}
	return true;
}

// After the process exits: what the tool wrote for the map, copied back
// beside it when the map was staged, and registered as the run's outputs.
void collectGameOutputs(CompilerRunResult* result, const CompilerRunCallbacks& callbacks)
{
	const CompilerGameStaging& staging = result->manifest.gameStaging;
	for (const QFileInfo& file : stagedOutputFiles(staging)) {
		QString finalPath = QDir::cleanPath(file.absoluteFilePath());
		if (!staging.collectDirectory.isEmpty()) {
			finalPath = QDir::cleanPath(QDir(staging.collectDirectory).filePath(file.fileName()));
			QString error;
			if (!copyReplacing(file.absoluteFilePath(), finalPath, &error)) {
				appendError(result, callbacks, error);
				continue;
			}
			appendLog(&result->manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Copied %1 back beside the map.").arg(file.fileName()));
		}
		if (!result->manifest.expectedOutputPaths.contains(finalPath) && !result->manifest.optionalOutputPaths.contains(finalPath)) {
			result->manifest.optionalOutputPaths << finalPath;
		}
	}
}

// The output the tool must have written in this run; an older file of that
// name is what an earlier run left.
bool gameRequiredOutputWritten(const CompilerRunResult& result)
{
	const CompilerGameStaging& staging = result.manifest.gameStaging;
	if (staging.requiredOutputName.isEmpty()) {
		return true;
	}
	const QFileInfo output(QDir(staging.outputDirectory).filePath(staging.requiredOutputName));
	return output.isFile() && output.size() > 0
		&& (!result.manifest.startedUtc.isValid() || output.lastModified().toUTC() >= result.manifest.startedUtc.addSecs(-2));
}

CompilerRunResult runResolvedCommand(CompilerRunResult result, const CompilerRunRequest& request, const CompilerRunCallbacks& callbacks)
{
	result.manifest.startedUtc = QDateTime::currentDateTimeUtc();
	appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler task started."));
	surfacePreflightFindings(&result, callbacks);

	if (callbacks.cancellationRequested && callbacks.cancellationRequested()) {
		result.cancelled = true;
		result.durationMs = 0;
		appendLog(&result.manifest, callbacks, QStringLiteral("warning"), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler task cancelled before process start."));
		finishResult(&result, OperationState::Cancelled);
		return result;
	}

	if (request.dryRun) {
		result.durationMs = 0;
		appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Dry run requested; compiler process was not started."));
		finishResult(&result, result.plan.isRunnable() ? successfulRunState(result.manifest) : result.plan.state());
		return result;
	}

	if (!result.plan.isRunnable()) {
		result.durationMs = 0;
		appendLog(&result.manifest, callbacks, QStringLiteral("error"), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler command is not runnable."));
		finishResult(&result, result.plan.state(), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler command is not runnable."));
		return result;
	}

	const QString workingDirectory = cleanAbsoluteDirectoryPath(result.plan.workingDirectory);
	if (workingDirectory.isEmpty() || !QFileInfo(workingDirectory).isDir()) {
		result.durationMs = 0;
		const QString error = workingDirectory.isEmpty()
			? QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler working directory is required before process start.")
			: QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler working directory does not exist: %1").arg(QDir::toNativeSeparators(workingDirectory));
		appendLog(&result.manifest, callbacks, QStringLiteral("error"), error);
		finishResult(&result, OperationState::Failed, error);
		return result;
	}
	result.plan.workingDirectory = workingDirectory;
	result.manifest.workingDirectory = workingDirectory;

	QTemporaryDir isolatedTempDir(compilerTempTemplatePath());
	if (!isolatedTempDir.isValid()) {
		result.durationMs = 0;
		const QString error = QCoreApplication::translate("SlopStudioCompilerRunner", "Failed to create an isolated compiler temporary directory.");
		appendLog(&result.manifest, callbacks, QStringLiteral("error"), error);
		finishResult(&result, OperationState::Failed, error);
		return result;
	}

	const bool gameStaged = result.manifest.gameStaging.isActive();
	if (gameStaged) {
		QString stagingError;
		if (!prepareGameStaging(&result, callbacks, &stagingError)) {
			result.durationMs = 0;
			appendLog(&result.manifest, callbacks, QStringLiteral("error"), stagingError);
			finishResult(&result, OperationState::Failed, stagingError);
			return result;
		}
	}

	QProcess process;
	process.setProgram(result.plan.program);
	process.setArguments(result.plan.arguments);
	process.setWorkingDirectory(result.plan.workingDirectory);
	applyIsolatedTempEnvironment(&process, &result.manifest, isolatedTempDir.path());
	appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Using isolated compiler temporary directory: %1").arg(QDir::toNativeSeparators(isolatedTempDir.path())));

	const LeakFileSnapshot preRunLeakFiles = captureLeakFileSnapshot(result.manifest);

	QElapsedTimer timer;
	timer.start();
	process.start();
	if (!process.waitForStarted(5000)) {
		result.durationMs = timer.elapsed();
		appendLog(&result.manifest, callbacks, QStringLiteral("error"), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler process could not start."));
		finishResult(&result, OperationState::Failed, process.errorString());
		return result;
	}

	result.started = true;
	// Nothing is ever written to the tool, so its input is closed: a tool that waits for a key
	// press or reads stdin gets end-of-file instead of sitting there until the run is stopped.
	process.closeWriteChannel();
	appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Process started: %1").arg(result.plan.commandLine));

	CompilerDiagnosticParser diagnosticParser(result.plan.profile.diagnosticPatterns);
	QByteArray stdoutBytes;
	QByteArray stderrBytes;
	QByteArray stdoutPending;
	QByteArray stderrPending;

	// Emit one log entry per complete line as it arrives so watchers see progress live, and parse
	// diagnostics incrementally instead of only after the process has exited.
	const auto handleLine = [&](const QString& rawLine, const QString& channel) {
		const QString line = gameStaged ? withoutIdTechColourCodes(outputLineText(rawLine)) : outputLineText(rawLine);
		if (line.trimmed().isEmpty()) {
			return;
		}
		CompilerDiagnostic diagnostic;
		const bool isDiagnostic = diagnosticParser.consume(line, channel, &diagnostic);
		if (isDiagnostic) {
			result.diagnostics.push_back(diagnostic);
			if (diagnostic.level == QStringLiteral("error")) {
				result.manifest.errors.push_back(diagnostic.message);
			} else {
				result.manifest.warnings.push_back(diagnostic.message);
			}
		}
		const QString level = isDiagnostic ? diagnostic.level : QStringLiteral("info");
		const QString message = channel == QStringLiteral("stderr") ? QStringLiteral("[stderr] %1").arg(line.trimmed()) : line.trimmed();
		appendLog(&result.manifest, callbacks, level, message);
	};

	// A pipe read returns whatever bytes happened to have arrived, so a chunk boundary can fall in
	// the middle of a multi-byte sequence. Buffer raw bytes and split on the 0x0A byte, which can
	// never appear inside a UTF-8 continuation byte nor inside a Windows DBCS trail byte; decoding
	// happens per complete line, and once more over the whole buffer at the end.
	const auto pumpChannel = [&](QByteArray* pending, QByteArray* captured, const QByteArray& chunk, const QString& channel) {
		if (chunk.isEmpty()) {
			return;
		}
		captured->append(chunk);
		pending->append(chunk);
		int newlineIndex = pending->indexOf('\n');
		while (newlineIndex >= 0) {
			const QByteArray line = pending->left(newlineIndex);
			pending->remove(0, newlineIndex + 1);
			handleLine(decodeToolOutput(line), channel);
			newlineIndex = pending->indexOf('\n');
		}
	};

	const auto pump = [&]() {
		pumpChannel(&stdoutPending, &stdoutBytes, process.readAllStandardOutput(), QStringLiteral("stdout"));
		pumpChannel(&stderrPending, &stderrBytes, process.readAllStandardError(), QStringLiteral("stderr"));
	};

	// A timeout of zero or less means no limit: a full vis or light pass can take hours, and a run
	// with a Cancel control should end when the tool does, not when a clock runs out.
	const bool hasTimeout = request.timeoutMs > 0;
	const int timeoutMs = hasTimeout ? std::max(1000, request.timeoutMs) : 0;
	while (!process.waitForFinished(100)) {
		pump();
		if (callbacks.cancellationRequested && callbacks.cancellationRequested()) {
			result.cancelled = true;
			process.kill();
			process.waitForFinished(1000);
			appendLog(&result.manifest, callbacks, QStringLiteral("warning"), QCoreApplication::translate("SlopStudioCompilerRunner", "Cancellation requested; compiler process was stopped."));
			break;
		}
		if (hasTimeout && timer.elapsed() > timeoutMs) {
			result.timedOut = true;
			process.kill();
			process.waitForFinished(1000);
			appendLog(&result.manifest, callbacks, QStringLiteral("error"), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler process timed out after %1 ms.").arg(timeoutMs));
			break;
		}
	}

	result.durationMs = timer.elapsed();
	result.exitCode = process.exitCode();
	pump();
	if (!stdoutPending.trimmed().isEmpty()) {
		handleLine(decodeToolOutput(stdoutPending), QStringLiteral("stdout"));
	}
	if (!stderrPending.trimmed().isEmpty()) {
		handleLine(decodeToolOutput(stderrPending), QStringLiteral("stderr"));
	}
	stdoutPending.clear();
	stderrPending.clear();
	result.stdoutText = decodeToolOutput(stdoutBytes);
	result.stderrText = decodeToolOutput(stderrBytes);
	// The Windows builds of Doom 3 print nothing to their output channels; what
	// they said is in the console log the plan asked the game to keep.
	const QString consoleLogPath = result.manifest.gameStaging.consoleLogPath;
	if (gameStaged && result.stdoutText.trimmed().isEmpty() && result.stderrText.trimmed().isEmpty() && !consoleLogPath.isEmpty() && QFileInfo(consoleLogPath).isFile()) {
		QFile consoleLog(consoleLogPath);
		if (consoleLog.open(QIODevice::ReadOnly)) {
			const QByteArray bytes = consoleLog.read(16 * 1024 * 1024);
			appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Read the game's console log: %1").arg(QDir::toNativeSeparators(consoleLogPath)));
			for (const QByteArray& line : bytes.split('\n')) {
				handleLine(decodeToolOutput(line), QStringLiteral("stdout"));
			}
			result.stdoutText = withoutIdTechColourCodes(decodeToolOutput(bytes));
		}
	}
	for (const CompilerDiagnostic& diagnostic : diagnosticParser.flush()) {
		result.diagnostics.push_back(diagnostic);
		result.manifest.errors.push_back(diagnostic.message);
		appendLog(&result.manifest, callbacks, diagnostic.level, diagnostic.rawLine);
	}
	if (!result.stdoutText.trimmed().isEmpty()) {
		appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Captured stdout (%1 bytes).").arg(stdoutBytes.size()));
	}
	if (!result.stderrText.trimmed().isEmpty()) {
		appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Captured stderr (%1 bytes).").arg(stderrBytes.size()));
	}
	enrichWithKnownIssues(&result, callbacks);
	if (gameStaged && !result.cancelled && !result.timedOut) {
		collectGameOutputs(&result, callbacks);
	}

	// Diagnose the leak before the exit-code branches. With -leaktest qbsp writes the leak files and
	// then exits 1 on purpose (external/compilers/slopmap2/src/qbsp/outside.cc), so the one run the
	// user explicitly asked to fail on a leak used to be the one run that never explained it.
	detectLeak(&result, preRunLeakFiles, callbacks);

	if (result.cancelled) {
		finishResult(&result, OperationState::Cancelled);
		return result;
	}
	if (result.timedOut) {
		finishResult(&result, OperationState::Failed, QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler process timed out."));
		return result;
	}
	if (process.exitStatus() != QProcess::NormalExit || result.exitCode != 0) {
		appendLog(&result.manifest, callbacks, QStringLiteral("error"), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler process finished with exit code %1.").arg(result.exitCode));
		finishResult(&result, OperationState::Failed);
		return result;
	}
	// A game exits cleanly whatever dmap made of the map, so the run is judged
	// by the .proc it wrote.
	if (gameStaged && !gameRequiredOutputWritten(result)) {
		const QString name = result.manifest.gameStaging.requiredOutputName;
		const QString error = result.leakDetected
			? QCoreApplication::translate("SlopStudioCompilerRunner", "dmap wrote no %1 because the map leaked.").arg(name)
			: QCoreApplication::translate("SlopStudioCompilerRunner", "dmap wrote no %1. Read the game's console log, %2, for the reason; an executable without the dmap command also ends this way.")
				.arg(name, QDir::toNativeSeparators(consoleLogPath));
		appendError(&result, callbacks, error);
		finishResult(&result, OperationState::Failed, error);
		return result;
	}

	const CompilerArtifactValidationReport artifactReport = validateCompletedArtifacts(&result, callbacks);
	if (artifactReport.cancelled) {
		result.cancelled = true;
		finishResult(&result, OperationState::Cancelled);
		return result;
	}
	if (artifactReport.hasErrors()) {
		finishResult(&result, OperationState::Failed, QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler output artifact validation failed."));
		return result;
	}

	result.registeredOutputPaths = request.registerOutputs ? existingOutputs(result.manifest.expectedOutputPaths + result.manifest.optionalOutputPaths) : QStringList();
	for (const QString& output : result.registeredOutputPaths) {
		appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Registered output: %1").arg(output));
	}
	appendLog(&result.manifest, callbacks, QStringLiteral("info"), QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler process completed in %1 ms.").arg(result.durationMs));
	finishResult(&result, successfulRunState(result.manifest));
	return result;
}

} // namespace

QVector<CompilerDiagnostic> compilerOutputDiagnostics(const QString& output, const QString& channel, const QStringList& patterns)
{
	QVector<CompilerDiagnostic> diagnostics;
	CompilerDiagnosticParser parser(patterns);
	for (const QString& rawLine : output.split(QLatin1Char('\n'))) {
		const QString line = outputLineText(rawLine);
		CompilerDiagnostic diagnostic;
		if (!line.trimmed().isEmpty() && parser.consume(line, channel, &diagnostic)) {
			diagnostics.push_back(diagnostic);
		}
	}
	diagnostics += parser.flush();
	return diagnostics;
}

QVector<CompilerKnownIssueMatch> compilerKnownIssuesForDiagnostics(const QVector<CompilerDiagnostic>& diagnostics, const QString& toolId, const QString& profileId)
{
	// Only the diagnostic lines are matched, never the whole output. The tools print catalogue words
	// on every healthy run: qbsp's lump table names "clipnodes" and "marksurfaces"
	// (external/compilers/slopmap2/src/common/bspfile.cc, PrintQ1BSPLumps), and light reports
	// "shadow-casting skip faces" (src/light/trace_embree.cc) and "INFO: using built-in palette."
	// (src/common/imglib.cc). Matched against all of it, every bsp and light run picked up an
	// unrelated upstream issue.
	QStringList lines;
	for (const CompilerDiagnostic& diagnostic : diagnostics) {
		lines << diagnostic.rawLine;
	}
	return matchCompilerKnownIssues(lines.join(QLatin1Char('\n')), toolId, profileId);
}

namespace {

// A run saved into a project's `.slopstudio/compiler-runs` folder trims that folder to the runs
// the lookup can still read. A manifest saved anywhere else (a pipeline's stage folder, a path the
// user chose) is left alone.
void pruneSavedRunFolderOf(const QString& manifestPath)
{
	const QFileInfo saved(manifestPath);
	const QDir folder = saved.absoluteDir();
	if (folder.dirName() != QLatin1String("compiler-runs") || QFileInfo(folder.absolutePath()).absoluteDir().dirName() != QLatin1String(".slopstudio")) {
		return;
	}
	pruneCompilerRunManifests(folder.absolutePath(), kCompilerRunManifestScanLimit, saved.absoluteFilePath());
}

} // namespace

CompilerRunResult runCompilerCommand(const CompilerRunRequest& request, const CompilerRunCallbacks& callbacks)
{
	CompilerRunResult result;
	// A run always inspects its map, whatever a preview plan of the same request skipped.
	CompilerCommandRequest command = request.command;
	command.skipPreflight = false;
	result.plan = buildCompilerCommandPlan(command);
	result.manifest = compilerCommandManifestFromPlan(result.plan);
	result.manifestPath = request.manifestPath;
	result = runResolvedCommand(result, request, callbacks);
	if (!request.manifestPath.trimmed().isEmpty()) {
		QString error;
		if (!saveCompilerCommandManifest(result.manifest, request.manifestPath, &error)) {
			result.error = error;
			result.state = OperationState::Failed;
			result.manifest.state = OperationState::Failed;
			result.manifest.errors.push_back(error);
		} else {
			pruneSavedRunFolderOf(request.manifestPath);
		}
	}
	return result;
}

CompilerRunResult rerunCompilerCommandManifest(const CompilerCommandManifest& manifest, const CompilerRunCallbacks& callbacks, const QString& manifestPath)
{
	CompilerManifestRerunRequest request;
	request.manifestPath = manifestPath;
	return rerunCompilerCommandManifest(manifest, request, callbacks);
}

CompilerRunResult rerunCompilerCommandManifest(const CompilerCommandManifest& manifest, const CompilerManifestRerunRequest& rerunRequest, const CompilerRunCallbacks& callbacks)
{
	const QString manifestPath = rerunRequest.manifestPath;
	CompilerRunResult result;
	result.manifest = manifest;
	result.manifest.manifestId = QUuid::createUuid().toString(QUuid::WithoutBraces);
	result.manifest.createdUtc = QDateTime::currentDateTimeUtc();
	result.manifest.taskLog.clear();
	// A rerun replays the stored command, not its outcome. appendWarning/appendError and finishResult
	// only ever append, so anything the previous execution observed would be re-logged by
	// surfacePreflightFindings, counted by manifestHasWarnings (pinning successfulRunState to
	// Warning) and written back out by saveCompilerCommandManifest as a failure that did not happen
	// in this run. preflightWarnings go too: they describe filesystem state at the original plan
	// time, and the rerun path has no request to re-run the preflight against.
	result.manifest.state = OperationState::Idle;
	result.manifest.startedUtc = {};
	result.manifest.finishedUtc = {};
	result.manifest.exitCode = -1;
	result.manifest.durationMs = -1;
	result.manifest.warnings.clear();
	result.manifest.errors.clear();
	result.manifest.knownIssueNotes.clear();
	result.manifest.knownIssueWarnings.clear();
	result.manifest.preflightWarnings.clear();
	result.manifest.diagnostics.clear();
	result.manifest.stdoutText.clear();
	result.manifest.stderrText.clear();
	result.manifest.registeredOutputPaths.clear();
	result.manifest.outputHashes.clear();
	result.plan.profileFound = compilerProfileForId(manifest.profileId, &result.plan.profile);
	// A custom-program stage's patterns are its own, kept in the manifest.
	if (!manifest.diagnosticPatterns.isEmpty()) {
		result.plan.profile.diagnosticPatterns = manifest.diagnosticPatterns;
	}
	result.plan.toolFound = !manifest.toolId.trimmed().isEmpty();
	result.plan.executableAvailable = QFileInfo(manifest.program).isFile();
	result.plan.program = manifest.program;
	result.plan.arguments = manifest.arguments;
	result.plan.commandLine = manifest.commandLine.isEmpty() ? compilerCommandLineText(manifest.program, manifest.arguments) : manifest.commandLine;
	result.plan.workingDirectory = manifest.workingDirectory;
	result.plan.inputPath = manifest.inputPaths.value(0);
	result.plan.expectedOutputPath = manifest.expectedOutputPaths.value(0);
	result.plan.gameStaging = manifest.gameStaging;
	if (!result.plan.executableAvailable) {
		result.plan.errors << QCoreApplication::translate("SlopStudioCompilerRunner", "Manifest program no longer exists.");
	}
	addManifestProvenanceWarnings(&result, callbacks);

	CompilerRunRequest request;
	request.dryRun = rerunRequest.dryRun;
	request.registerOutputs = rerunRequest.registerOutputs;
	request.timeoutMs = rerunRequest.timeoutMs;
	request.manifestPath = manifestPath;
	result.manifestPath = manifestPath;
	result = runResolvedCommand(result, request, callbacks);
	if (!manifestPath.trimmed().isEmpty()) {
		QString error;
		if (!saveCompilerCommandManifest(result.manifest, manifestPath, &error)) {
			result.error = error;
			result.state = OperationState::Failed;
			result.manifest.state = OperationState::Failed;
			result.manifest.errors.push_back(error);
		} else {
			pruneSavedRunFolderOf(manifestPath);
		}
	}
	return result;
}

QString compilerRunManifestDirectory(const QString& rootPath)
{
	if (rootPath.trimmed().isEmpty()) {
		return {};
	}
	return QDir::cleanPath(QDir(rootPath.trimmed()).filePath(QStringLiteral(".slopstudio/compiler-runs")));
}

QString newCompilerRunManifestPath(const QString& rootPath, const QString& profileId)
{
	const QString directory = compilerRunManifestDirectory(rootPath);
	if (directory.isEmpty()) {
		return {};
	}
	const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddTHHmmssZ"));
	QString path = QDir(directory).filePath(QStringLiteral("%1-%2.json").arg(profileId.trimmed(), stamp));
	// Two runs in one second keep both manifests.
	for (int copy = 2; QFileInfo::exists(path) && copy < 100; ++copy) {
		path = QDir(directory).filePath(QStringLiteral("%1-%2-%3.json").arg(profileId.trimmed(), stamp).arg(copy));
	}
	return path;
}

namespace {

bool isJsonSpace(char character)
{
	return character == ' ' || character == '\t' || character == '\n' || character == '\r';
}

// The inputs a saved run names, read from the file's bytes without parsing the rest: the captured
// output and the per-line log make up nearly all of a manifest, and most of a folder's runs are of
// other maps. False whenever the bytes are not plainly one "inputPaths" key with an array of
// strings (no key, the key twice, anything nested); the caller then parses the whole file, so this
// can only ever spare a parse, never change which run is found.
bool savedRunInputPaths(const QByteArray& bytes, QStringList* paths)
{
	static const QByteArray key = QByteArrayLiteral("\"inputPaths\"");
	qsizetype arrayStart = -1;
	for (qsizetype at = bytes.indexOf(key); at >= 0; at = bytes.indexOf(key, at + key.size())) {
		// A quote inside a string value is always written escaped, so text such as compiler output
		// that happens to hold these characters is preceded by a backslash and is not a key.
		if (at > 0 && bytes.at(at - 1) == '\\') {
			continue;
		}
		qsizetype next = at + key.size();
		while (next < bytes.size() && isJsonSpace(bytes.at(next))) {
			++next;
		}
		if (next >= bytes.size() || bytes.at(next) != ':') {
			// The same characters as a string value, not a key.
			continue;
		}
		++next;
		while (next < bytes.size() && isJsonSpace(bytes.at(next))) {
			++next;
		}
		if (next >= bytes.size() || bytes.at(next) != '[' || arrayStart >= 0) {
			return false;
		}
		arrayStart = next;
	}
	if (arrayStart < 0) {
		return false;
	}

	qsizetype arrayEnd = -1;
	bool inString = false;
	for (qsizetype index = arrayStart + 1; index < bytes.size() && arrayEnd < 0; ++index) {
		const char character = bytes.at(index);
		if (inString) {
			if (character == '\\') {
				++index;
			} else if (character == '"') {
				inString = false;
			}
		} else if (character == '"') {
			inString = true;
		} else if (character == ']') {
			arrayEnd = index;
		} else if (character == '[' || character == '{') {
			return false;
		}
	}
	if (arrayEnd < 0) {
		return false;
	}

	// The array itself goes through the JSON parser, so escapes in a path are read as they are
	// when the whole manifest is loaded.
	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(bytes.mid(arrayStart, arrayEnd - arrayStart + 1), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
		return false;
	}
	if (paths) {
		paths->clear();
		const QJsonArray array = document.array();
		for (const QJsonValue& value : array) {
			const QString path = value.toString();
			if (!path.isEmpty()) {
				paths->push_back(path);
			}
		}
	}
	return true;
}

} // namespace

bool findNewestCompilerRunManifest(const QStringList& rootPaths, const QString& inputPath, CompilerRunManifestMatch* out, int scanLimit)
{
	// Workflow reference: TrenchBroom MapWindow::rerunLastCompilation at
	// 4c756be1 (GPL-3.0-or-later) remembers the last profile; SlopStudio
	// replays the saved run instead. Original Qt implementation; see
	// docs/CREDITS.md.
	const auto samePath = [](const QString& left, const QString& right) {
		const QFileInfo leftInfo(left);
		const QFileInfo rightInfo(right);
		QString a = leftInfo.canonicalFilePath();
		QString b = rightInfo.canonicalFilePath();
		if (a.isEmpty() || b.isEmpty()) {
			a = QDir::cleanPath(leftInfo.absoluteFilePath());
			b = QDir::cleanPath(rightInfo.absoluteFilePath());
		}
#ifdef Q_OS_WIN
		return a.compare(b, Qt::CaseInsensitive) == 0;
#else
		return a == b;
#endif
	};
	QVector<QFileInfo> files;
	QStringList seenDirectories;
	for (const QString& root : rootPaths) {
		const QString directory = compilerRunManifestDirectory(root);
		if (directory.isEmpty() || seenDirectories.contains(directory, Qt::CaseInsensitive)) {
			continue;
		}
		seenDirectories << directory;
		const QFileInfoList entries = QDir(directory).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Time);
		for (qsizetype index = 0; index < entries.size() && index < scanLimit; ++index) {
			files << entries.at(index);
		}
	}
	// Newest first across the folders; the file name breaks a tie in time.
	std::stable_sort(files.begin(), files.end(), [](const QFileInfo& left, const QFileInfo& right) {
		const QDateTime leftTime = left.lastModified();
		const QDateTime rightTime = right.lastModified();
		return leftTime != rightTime ? leftTime > rightTime : left.fileName() > right.fileName();
	});
	const bool anyInput = inputPath.trimmed().isEmpty();
	for (const QFileInfo& file : std::as_const(files)) {
		if (!anyInput) {
			// A run of another map is passed over on its inputs alone, without loading its output
			// and log; anything less than plain is left to the full parse below.
			QFile source(file.absoluteFilePath());
			QStringList namedInputs;
			if (source.open(QIODevice::ReadOnly) && savedRunInputPaths(source.readAll(), &namedInputs)) {
				bool named = false;
				for (const QString& input : std::as_const(namedInputs)) {
					named = named || samePath(input, inputPath);
				}
				if (!named) {
					continue;
				}
			}
		}
		CompilerCommandManifest manifest;
		if (!loadCompilerCommandManifest(file.absoluteFilePath(), &manifest) || manifest.program.trimmed().isEmpty()) {
			continue;
		}
		bool matches = anyInput;
		for (const QString& input : std::as_const(manifest.inputPaths)) {
			matches = matches || samePath(input, inputPath);
		}
		if (!matches) {
			continue;
		}
		if (out) {
			out->path = file.absoluteFilePath();
			out->manifest = manifest;
		}
		return true;
	}
	return false;
}

int pruneCompilerRunManifests(const QString& directory, int keep, const QString& protectedPath)
{
	if (directory.trimmed().isEmpty() || keep < 1) {
		return 0;
	}
	QFileInfoList entries = QDir(directory).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Time);
	if (entries.size() <= keep) {
		return 0;
	}
	// The order findNewestCompilerRunManifest reads them in: newest first, the file name breaking
	// a tie in time, so the runs kept are exactly the runs it can find.
	std::stable_sort(entries.begin(), entries.end(), [](const QFileInfo& left, const QFileInfo& right) {
		const QDateTime leftTime = left.lastModified();
		const QDateTime rightTime = right.lastModified();
		return leftTime != rightTime ? leftTime > rightTime : left.fileName() > right.fileName();
	});
	const QString keptPath = protectedPath.trimmed().isEmpty() ? QString() : QDir::cleanPath(QFileInfo(protectedPath).absoluteFilePath());
	int removed = 0;
	for (qsizetype index = keep; index < entries.size(); ++index) {
		const QString path = QDir::cleanPath(entries.at(index).absoluteFilePath());
		if (!keptPath.isEmpty() && path.compare(keptPath, Qt::CaseInsensitive) == 0) {
			continue;
		}
		if (QFile::remove(path)) {
			++removed;
		}
	}
	return removed;
}

QString compilerRunResultText(const CompilerRunResult& result)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Compiler run result");
	lines << QCoreApplication::translate("SlopStudioCompilerRunner", "State: %1").arg(operationStateId(result.state));
	lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Started: %1").arg(result.started ? QCoreApplication::translate("SlopStudioCompilerRunner", "yes") : QCoreApplication::translate("SlopStudioCompilerRunner", "no"));
	lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Exit code: %1").arg(result.exitCode >= 0 ? QString::number(result.exitCode) : QCoreApplication::translate("SlopStudioCompilerRunner", "not run"));
	lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Duration: %1 ms").arg(result.durationMs >= 0 ? QString::number(result.durationMs) : QCoreApplication::translate("SlopStudioCompilerRunner", "not run"));
	lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Command line: %1").arg(result.manifest.commandLine);
	if (!result.registeredOutputPaths.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Registered outputs");
		for (const QString& output : result.registeredOutputPaths) {
			lines << QStringLiteral("- %1").arg(QDir::toNativeSeparators(output));
		}
	}
	if (result.leakDetected) {
		lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Leak: yes");
		if (!result.leakOccupantClassname.isEmpty()) {
			lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Leaked entity: %1").arg(result.leakOccupantClassname);
		}
		if (!result.leakPointText.isEmpty()) {
			lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Leak position: %1").arg(result.leakPointText);
		}
		if (!result.leakPointFilePath.isEmpty()) {
			lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Leak point file: %1").arg(QDir::toNativeSeparators(result.leakPointFilePath));
		}
	}
	if (!result.error.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioCompilerRunner", "Error: %1").arg(result.error);
	}
	lines << QString();
	lines << compilerCommandManifestText(result.manifest);
	return lines.join('\n');
}

} // namespace slopstudio
