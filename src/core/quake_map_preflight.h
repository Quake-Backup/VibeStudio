#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace slopstudio {

struct QuakeMapPreflightIssue {
	QString issueId;
	QString clusterId;
	QString severity;
	QString message;
	QString entityClassName;
	QString key;
	int line = 0;
};

struct QuakeMapPreflightReport {
	QVector<QuakeMapPreflightIssue> issues;

	[[nodiscard]] bool hasIssues() const;
	[[nodiscard]] QStringList warningMessages() const;
};

enum class QuakeMapPreflightSeverity {
	Info,
	Warning,
	Error,
};

struct QuakeMapPreflightOptions {
	QString mapPath;
	bool regionCompile = false;
	int longValueWarningThreshold = 1024;
	// Callbacks run on the caller's thread. Cancelled reports contain no
	// partial diagnostics; inspect cancelled/parseComplete before using them.
	std::function<bool()> isCancelled {};
	std::function<void(qint64 completed, qint64 total)> progress {};
};

struct QuakeMapPreflightWarning {
	QuakeMapPreflightSeverity severity = QuakeMapPreflightSeverity::Warning;
	QString code;
	QString message;
	QString upstreamIssue;
	QString filePath;
	int line = 0;
	int column = 0;
	int entityIndex = -1;
	QString classname;
	QString key;
};

struct QuakeMapPreflightResult {
	QVector<QuakeMapPreflightWarning> warnings;
	int entityCount = 0;
	int brushEntityCount = 0;
	bool parseComplete = true;
	bool cancelled = false;
};

// ---------------------------------------------------------------------------
// Two reading rules of Quake-family .map text, shared by everything that
// scans it (the map reader, its line rewriters, the name validators and this
// preflight), so that they cannot disagree about where a string or a name ends.
// ---------------------------------------------------------------------------

// Where the quoted string that opens at `open` (its opening quote) ends: the
// index of its closing quote, or of the line break or the end of the text when
// its line ends first. A backslash escapes a following backslash or double
// quote, as TrenchBroom and ericw-tools read them, so `"say \"hi\" now"` is
// one string; no other backslash pair is special, and nothing is decoded: the
// text between the quotes is the value as the file has it. One exception keeps
// paths readable, as in those tools: `\"` with no later quote on its line
// closes the string (`"wad" "c:\gfx\"`).
qsizetype quakeMapStringEnd(QStringView text, qsizetype open);

// Whether `word`, the text up to the next white space, is a texture name when
// it stands where a brush face or a patch names its texture. A name is read by
// its place, so braces, brackets and parentheses may be part of it ("{fence01",
// "wall(1)", "+0[a]"): compilers split face lines on white space alone. What
// a name cannot do is pass for the punctuation that may stand in the same
// place. It is not a name when it is empty; starts with ), ] or }; is a lone
// {, ( or [; or opens with ( or [ and holds nothing but brackets and number
// characters, which is how a compact number group opens.
bool quakeMapWordIsTextureName(QStringView word);

QString quakeMapPreflightSeverityId(QuakeMapPreflightSeverity severity);
QuakeMapPreflightResult validateQuakeMapPreflightText(const QString& mapText, const QuakeMapPreflightOptions& options = {});
QuakeMapPreflightResult validateQuakeMapPreflightFile(const QString& mapPath, const QuakeMapPreflightOptions& options = {});
QuakeMapPreflightReport inspectQuakeMapPreflightText(const QString& mapText, const QString& mapPath = QString());
QuakeMapPreflightReport inspectQuakeMapPreflightFile(const QString& mapPath, QString* error = nullptr);

} // namespace slopstudio
