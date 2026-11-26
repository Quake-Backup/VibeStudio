#include "core/script_tokenizer.h"

#include <algorithm>

namespace slopstudio {

namespace {

bool isIdentifierStart(QChar ch)
{
	return ch.isLetter() || ch == QLatin1Char('_');
}

bool isIdentifierPart(QChar ch)
{
	return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

} // namespace

ScriptLexer::ScriptLexer(const QString& text, const ScriptTokenOptions& options)
	: m_text(text), m_options(options), m_size(text.size())
{
}

void ScriptLexer::newLine(qsizetype at)
{
	++m_line;
	m_lineStart = at + 1;
}

void ScriptLexer::skipToLineEnd()
{
	while (m_at < m_size && m_text[m_at] != QLatin1Char('\n')) {
		++m_at;
	}
}

// A '#' or '$' line from `start`. Returns true when it is a token.
bool ScriptLexer::readDirective(ScriptLexeme* lexeme, qsizetype start, bool dollar)
{
	lexeme->offset = start;
	lexeme->line = m_line;
	lexeme->column = int(start - m_lineStart + 1);
	if (!dollar) {
		qsizetype j = start + 1;
		while (j < m_size && (m_text[j] == QLatin1Char(' ') || m_text[j] == QLatin1Char('\t'))) {
			++j;
		}
		qsizetype end = j;
		while (end < m_size && isIdentifierPart(m_text[end])) {
			++end;
		}
		if (QStringView(m_text).mid(j, end - j).compare(QLatin1String("include"), Qt::CaseInsensitive) == 0) {
			m_at = end;
			while (m_at < m_size && (m_text[m_at] == QLatin1Char(' ') || m_text[m_at] == QLatin1Char('\t'))) {
				++m_at;
			}
			bool found = false;
			if (m_at < m_size && (m_text[m_at] == QLatin1Char('"') || m_text[m_at] == QLatin1Char('<'))) {
				const QChar close = m_text[m_at] == QLatin1Char('<') ? QLatin1Char('>') : QLatin1Char('"');
				++m_at;
				lexeme->valueOffset = m_at;
				while (m_at < m_size && m_text[m_at] != close && m_text[m_at] != QLatin1Char('\n')) {
					++m_at;
				}
				lexeme->valueLength = m_at - lexeme->valueOffset;
				lexeme->unterminated = m_at >= m_size || m_text[m_at] != close;
				found = true;
			}
			skipToLineEnd();
			lexeme->kind = ScriptToken::Include;
			lexeme->length = m_at - start;
			return found;
		}
	}
	if (dollar ? !m_options.dollarDirectives : !m_options.directives) {
		m_at = start;
		skipToLineEnd();
		return false;
	}
	m_at = start;
	skipToLineEnd();
	// A '\' last on a C directive line joins the next line to it.
	while (!dollar && m_at < m_size) {
		qsizetype last = m_at - 1;
		while (last > start && m_text[last] == QLatin1Char('\r')) {
			--last;
		}
		if (last <= start || m_text[last] != QLatin1Char('\\')) {
			break;
		}
		newLine(m_at);
		++m_at;
		skipToLineEnd();
	}
	lexeme->kind = ScriptToken::Directive;
	lexeme->length = m_at - start;
	return true;
}

bool ScriptLexer::next(ScriptLexeme* lexeme)
{
	*lexeme = {};
	while (m_at < m_size) {
		const QChar ch = m_text[m_at];
		if (ch == QLatin1Char('\n')) {
			newLine(m_at);
			m_lineStartToken = true;
			++m_at;
			continue;
		}
		if (ch.isSpace()) {
			++m_at;
			continue;
		}
		const qsizetype start = m_at;
		if (ch == QLatin1Char('/') && m_at + 1 < m_size && m_text[m_at + 1] == QLatin1Char('/')) {
			skipToLineEnd();
			if (m_options.comments) {
				*lexeme = {ScriptToken::Comment, m_line, int(start - m_lineStart + 1), start, m_at - start, start, m_at - start, false};
				return true;
			}
			continue;
		}
		if (ch == QLatin1Char('/') && m_at + 1 < m_size && m_text[m_at + 1] == QLatin1Char('*')) {
			const int line = m_line;
			const int column = int(start - m_lineStart + 1);
			m_at += 2;
			while (m_at < m_size && !(m_text[m_at] == QLatin1Char('*') && m_at + 1 < m_size && m_text[m_at + 1] == QLatin1Char('/'))) {
				if (m_text[m_at] == QLatin1Char('\n')) {
					newLine(m_at);
				}
				++m_at;
			}
			const bool unterminated = m_at >= m_size;
			m_at = std::min(m_size, m_at + 2);
			if (m_options.comments) {
				*lexeme = {ScriptToken::Comment, line, column, start, m_at - start, start, m_at - start, unterminated};
				return true;
			}
			continue;
		}
		const bool first = m_lineStartToken;
		m_lineStartToken = false;
		if (first && ch == QLatin1Char('#') && m_options.preprocessor) {
			if (readDirective(lexeme, start, false)) {
				return true;
			}
			*lexeme = {};
			continue;
		}
		if (first && ch == QLatin1Char('$') && m_options.dollarLines) {
			if (readDirective(lexeme, start, true)) {
				return true;
			}
			*lexeme = {};
			continue;
		}
		lexeme->line = m_line;
		lexeme->column = int(start - m_lineStart + 1);
		lexeme->offset = start;
		if (ch == QLatin1Char('"') || (ch == QLatin1Char('\'') && m_options.singleQuotes)) {
			++m_at;
			lexeme->valueOffset = m_at;
			while (m_at < m_size && m_text[m_at] != ch && m_text[m_at] != QLatin1Char('\n')) {
				if (m_options.escapes && m_text[m_at] == QLatin1Char('\\') && m_at + 1 < m_size && m_text[m_at + 1] != QLatin1Char('\n')) {
					m_at += 2;
					continue;
				}
				++m_at;
			}
			lexeme->valueLength = m_at - lexeme->valueOffset;
			if (m_at < m_size && m_text[m_at] == ch) {
				++m_at;
			} else {
				lexeme->unterminated = true;
			}
			lexeme->kind = ch == QLatin1Char('"') ? ScriptToken::String : ScriptToken::Name;
			lexeme->length = m_at - start;
			return true;
		}
		if (isIdentifierStart(ch)) {
			while (m_at < m_size && isIdentifierPart(m_text[m_at])) {
				++m_at;
			}
			lexeme->kind = ScriptToken::Word;
		} else if (ch.isDigit() || (ch == QLatin1Char('.') && m_at + 1 < m_size && m_text[m_at + 1].isDigit())) {
			while (m_at < m_size && (isIdentifierPart(m_text[m_at]) || m_text[m_at] == QLatin1Char('.'))) {
				++m_at;
			}
			lexeme->kind = ScriptToken::Number;
		} else {
			++m_at;
			lexeme->kind = ScriptToken::Punct;
		}
		lexeme->length = m_at - start;
		lexeme->valueOffset = start;
		lexeme->valueLength = lexeme->length;
		return true;
	}
	return false;
}

QString ScriptLexer::text(const ScriptLexeme& lexeme) const
{
	switch (lexeme.kind) {
	case ScriptToken::String:
	case ScriptToken::Name: {
		QString value;
		const qsizetype end = lexeme.valueOffset + lexeme.valueLength;
		value.reserve(lexeme.valueLength);
		for (qsizetype i = lexeme.valueOffset; i < end;) {
			if (m_options.escapes && m_text[i] == QLatin1Char('\\') && i + 1 < end) {
				const QChar next = m_text[i + 1];
				value += next == QLatin1Char('n') ? QLatin1Char('\n') : next == QLatin1Char('t') ? QLatin1Char('\t') : next;
				i += 2;
				continue;
			}
			value += m_text[i++];
		}
		return value;
	}
	case ScriptToken::Include:
		return m_text.mid(lexeme.valueOffset, lexeme.valueLength).trimmed();
	default:
		return m_text.mid(lexeme.offset, lexeme.length);
	}
}

QVector<ScriptToken> tokenizeScript(const QString& text, const ScriptTokenOptions& options)
{
	QVector<ScriptToken> tokens;
	ScriptLexer lexer(text, options);
	ScriptLexeme lexeme;
	while (lexer.next(&lexeme)) {
		tokens.push_back({lexeme.kind, lexer.text(lexeme), lexeme.line, lexeme.column, lexeme.offset, lexeme.length, lexeme.unterminated});
	}
	return tokens;
}

QVector<ScriptToken> tokenizeScriptWords(const QString& text, const QString& separators, bool semicolonComments)
{
	QVector<ScriptToken> tokens;
	const qsizetype n = text.size();
	qsizetype i = 0;
	qsizetype lineStart = 0;
	int line = 1;
	const auto column = [&](qsizetype at) { return int(at - lineStart + 1); };
	while (i < n) {
		const QChar ch = text[i];
		if (ch == QLatin1Char('\n')) {
			++line;
			++i;
			lineStart = i;
			continue;
		}
		if (ch.isSpace()) {
			++i;
			continue;
		}
		if ((ch == QLatin1Char('/') && i + 1 < n && text[i + 1] == QLatin1Char('/')) || (semicolonComments && ch == QLatin1Char(';'))) {
			while (i < n && text[i] != QLatin1Char('\n')) {
				++i;
			}
			continue;
		}
		if (ch == QLatin1Char('/') && i + 1 < n && text[i + 1] == QLatin1Char('*')) {
			i += 2;
			while (i < n && !(text[i] == QLatin1Char('*') && i + 1 < n && text[i + 1] == QLatin1Char('/'))) {
				if (text[i] == QLatin1Char('\n')) {
					++line;
					lineStart = i + 1;
				}
				++i;
			}
			i = std::min(n, i + 2);
			continue;
		}
		const qsizetype start = i;
		if (ch == QLatin1Char('"')) {
			QString value;
			++i;
			while (i < n && text[i] != QLatin1Char('"') && text[i] != QLatin1Char('\n')) {
				value += text[i++];
			}
			bool unterminated = true;
			if (i < n && text[i] == QLatin1Char('"')) {
				++i;
				unterminated = false;
			}
			tokens.push_back({ScriptToken::String, value, line, column(start), start, i - start, unterminated});
			continue;
		}
		if (separators.contains(ch)) {
			tokens.push_back({ScriptToken::Punct, QString(ch), line, column(start), start, 1, false});
			++i;
			continue;
		}
		while (i < n && !text[i].isSpace() && text[i] != QLatin1Char('"') && !separators.contains(text[i])
			&& !(text[i] == QLatin1Char('/') && i + 1 < n && (text[i + 1] == QLatin1Char('/') || text[i + 1] == QLatin1Char('*')))
			&& !(semicolonComments && text[i] == QLatin1Char(';'))) {
			++i;
		}
		tokens.push_back({ScriptToken::Word, text.mid(start, i - start), line, column(start), start, i - start, false});
	}
	return tokens;
}

QVector<ScriptConfigCommand> splitScriptConfigCommands(const QString& text, int firstLine)
{
	QVector<ScriptConfigCommand> commands;
	ScriptConfigCommand current;
	current.line = firstLine;
	QString word;
	bool haveWord = false;
	int wordColumn = 0;
	int line = firstLine;
	qsizetype lineStart = 0;
	const auto startWord = [&](qsizetype at) {
		if (!haveWord) {
			wordColumn = int(at - lineStart + 1);
			haveWord = true;
		}
	};
	const auto endWord = [&]() {
		if (haveWord) {
			current.arguments << word;
			current.columns << wordColumn;
			word.clear();
			haveWord = false;
		}
	};
	const auto endCommand = [&]() {
		endWord();
		if (!current.arguments.isEmpty()) {
			commands << current;
		}
		current = {};
		current.line = line;
	};
	const qsizetype n = text.size();
	for (qsizetype i = 0; i < n; ++i) {
		const QChar ch = text[i];
		if (ch == QLatin1Char('"')) {
			startWord(i);
			++i;
			while (i < n && text[i] != QLatin1Char('"') && text[i] != QLatin1Char('\n')) {
				word += text[i++];
			}
			if (i < n && text[i] == QLatin1Char('\n')) {
				--i;
			}
			continue;
		}
		if (ch == QLatin1Char('/') && i + 1 < n && text[i + 1] == QLatin1Char('/')) {
			while (i + 1 < n && text[i + 1] != QLatin1Char('\n')) {
				++i;
			}
			continue;
		}
		if (ch == QLatin1Char('/') && i + 1 < n && text[i + 1] == QLatin1Char('*')) {
			i += 2;
			while (i + 1 < n && !(text[i] == QLatin1Char('*') && text[i + 1] == QLatin1Char('/'))) {
				if (text[i] == QLatin1Char('\n')) {
					++line;
					lineStart = i + 1;
				}
				++i;
			}
			++i;
			continue;
		}
		if (ch == QLatin1Char('\n') || ch == QLatin1Char(';')) {
			endCommand();
			if (ch == QLatin1Char('\n')) {
				++line;
				lineStart = i + 1;
				current.line = line;
			}
			continue;
		}
		if (ch.isSpace()) {
			endWord();
			continue;
		}
		if (!haveWord && current.arguments.isEmpty()) {
			current.line = line;
		}
		startWord(i);
		word += ch;
	}
	endCommand();
	return commands;
}

QString scriptCommentBody(const QString& comment)
{
	QString body = comment.trimmed();
	if (body.startsWith(QLatin1String("//"))) {
		qsizetype at = 0;
		while (at < body.size() && body[at] == QLatin1Char('/')) {
			++at;
		}
		return body.mid(at).trimmed();
	}
	if (body.startsWith(QLatin1String("/*"))) {
		body.remove(0, 2);
		if (body.endsWith(QLatin1String("*/"))) {
			body.chop(2);
		}
	}
	QStringList lines = body.split(QLatin1Char('\n'));
	for (QString& line : lines) {
		line = line.trimmed();
		while (line.startsWith(QLatin1Char('*'))) {
			line.remove(0, 1);
		}
		line = line.trimmed();
	}
	while (!lines.isEmpty() && lines.first().isEmpty()) {
		lines.removeFirst();
	}
	while (!lines.isEmpty() && lines.last().isEmpty()) {
		lines.removeLast();
	}
	return lines.join(QLatin1Char('\n'));
}

} // namespace slopstudio
