#pragma once

// Tokens of the C-like script languages the studio reads: QuakeC, C, Quake III
// menus, DECORATE, ZScript, ACS, entity definitions. One tokenizer serves the
// release planner's script scan, the code index's symbol scanner and the
// editor's local text check, so all three agree on what is a comment, a
// string or code.
//
// Every token knows where it is (line, column, offset), so a symbol or a
// finding can point at it. Nothing here allocates per character, and the
// lexer can be walked without building token text at all.

#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

struct ScriptToken {
	enum Kind : quint8 {
		Word,
		String,
		// A single-quoted literal: a QuakeC vector, a C character, a DECORATE
		// or ZScript name.
		Name,
		Number,
		Punct,
		// `#include "x"` or `#include <x>`: the text is the path.
		Include,
		// Another `#` line (or a QuakeC `$` line), when asked for.
		Directive,
		// A comment, when asked for.
		Comment,
	};
	Kind kind = Word;
	// Words, numbers and punctuation as written; strings and names without
	// their quotes, escapes applied; an include's path; a directive's or a
	// comment's whole text as written.
	QString text;
	// The 1-based line the token starts on.
	int line = 0;
	// The 1-based column, in UTF-16 code units, where it starts on that line.
	int column = 0;
	// Where it is in the text: quotes, comment markers and a directive's
	// continuation lines included.
	qsizetype offset = 0;
	qsizetype length = 0;
	// A string or name that met the end of its line, or a block comment that
	// met the end of the text, without its closing quote or marker.
	bool unterminated = false;

	[[nodiscard]] bool is(char punct) const { return kind == Punct && text.size() == 1 && text.front() == QLatin1Char(punct); }
	[[nodiscard]] bool word(const char* keyword) const { return kind == Word && text.compare(QLatin1String(keyword), Qt::CaseInsensitive) == 0; }
	[[nodiscard]] bool literal() const { return kind == String || kind == Name; }
};

struct ScriptTokenOptions {
	// Backslash escapes in strings (QuakeC, C, DECORATE, ZScript). Quake
	// III's menu parser takes backslashes literally.
	bool escapes = true;
	// An apostrophe opens a Name. Off, it is punctuation (configs, shaders,
	// maps, where it only ever appears in words).
	bool singleQuotes = true;
	// '#' first on a line opens a directive. Off, it is punctuation.
	bool preprocessor = true;
	// Directives other than #include become Directive tokens instead of being
	// skipped; a directive line ending in '\' continues on the next.
	bool directives = false;
	// QuakeC model-generation lines ($cd, $frame...) are skipped...
	bool dollarLines = false;
	// ...or, with this too, each is a Directive token.
	bool dollarDirectives = false;
	// Comments become Comment tokens instead of being skipped.
	bool comments = false;
};

// One token without its text, as the lexer finds it.
struct ScriptLexeme {
	ScriptToken::Kind kind = ScriptToken::Word;
	int line = 0;
	int column = 0;
	qsizetype offset = 0;
	qsizetype length = 0;
	// A string's or name's contents (between the quotes), an include's path.
	qsizetype valueOffset = 0;
	qsizetype valueLength = 0;
	bool unterminated = false;
};

// Walks a text token by token. Strings end at their line, as in every format
// here. Comments: // to the line's end, and /* */.
class ScriptLexer {
public:
	// The text is read in place, so it must outlive the lexer.
	ScriptLexer(const QString& text, const ScriptTokenOptions& options = {});
	ScriptLexer(QString&& text, const ScriptTokenOptions& options = {}) = delete;

	// The next token, or false at the end of the text.
	bool next(ScriptLexeme* lexeme);
	// The token's text as ScriptToken::text holds it.
	[[nodiscard]] QString text(const ScriptLexeme& lexeme) const;

private:
	void newLine(qsizetype at);
	void skipToLineEnd();
	bool readDirective(ScriptLexeme* lexeme, qsizetype start, bool dollar);

	const QString& m_text;
	ScriptTokenOptions m_options;
	qsizetype m_size = 0;
	qsizetype m_at = 0;
	qsizetype m_lineStart = 0;
	int m_line = 1;
	bool m_lineStartToken = true;
};

QVector<ScriptToken> tokenizeScript(const QString& text, const ScriptTokenOptions& options = {});

// Whitespace-separated words and "strings", with each of `separators` a token
// of its own, as SNDINFO, MAPINFO and shader scripts read. Comments: // and
// /* */, and ';' to the line's end when asked (SNDINFO and old MAPINFO).
QVector<ScriptToken> tokenizeScriptWords(const QString& text, const QString& separators, bool semicolonComments);

// A console command as Quake's command buffer splits a config: at ';' and
// line ends outside quotes, with // and /* */ comments.
struct ScriptConfigCommand {
	QStringList arguments;
	// The 1-based column of each argument on `line` (a quoted one's quote).
	QVector<int> columns;
	int line = 0;
};

QVector<ScriptConfigCommand> splitScriptConfigCommands(const QString& text, int firstLine = 1);

// A comment's text without its markers: `//`, `/*`, `*/` and the `*` that
// starts each line of a boxed block comment.
QString scriptCommentBody(const QString& comment);

} // namespace slopstudio
