#include "core/idtech4_script.h"

// Behaviour follows id Software's DOOM-3 GPL source (GPL-3.0-or-later,
// https://github.com/id-Software/DOOM-3): the compiler's declaration forms
// and `$` entity values from neo/game/script/Script_Compiler.cpp, name lookup
// from idProgram::FindFunction and idProgram::GetDef in
// neo/game/script/Script_Program.cpp, and the GUI window, event and command
// names from neo/ui/Window.cpp and neo/ui/GuiScript.cpp. The code here is an
// original implementation written from that behaviour.

#include <QCoreApplication>

#include <algorithm>

namespace slopstudio {
namespace {

using Kind = IdTech4ScriptTokenKind;

bool isNameStart(char16_t c)
{
	return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || c == u'_';
}

bool isNameChar(char16_t c)
{
	return isNameStart(c) || (c >= u'0' && c <= u'9');
}

bool isDigit(char16_t c)
{
	return c >= u'0' && c <= u'9';
}

IdTech4ScriptDiagnostic makeDiagnostic(const char* code, const char* severity, const QString& message, int line, int column)
{
	IdTech4ScriptDiagnostic diagnostic;
	diagnostic.code = QString::fromLatin1(code);
	diagnostic.severity = QString::fromLatin1(severity);
	diagnostic.message = message;
	diagnostic.line = line;
	diagnostic.column = column;
	return diagnostic;
}

// Two-character operators the script and GUI parsers read as one token.
bool isTwoCharacterOperator(char16_t first, char16_t second)
{
	switch (first) {
	case u':': return second == u':';
	case u'=': return second == u'=';
	case u'!': return second == u'=';
	case u'<': return second == u'=' || second == u'<';
	case u'>': return second == u'=' || second == u'>';
	case u'&': return second == u'&' || second == u'=';
	case u'|': return second == u'|' || second == u'=';
	case u'+': return second == u'+' || second == u'=';
	case u'-': return second == u'-' || second == u'=' || second == u'>';
	case u'*': return second == u'=';
	case u'/': return second == u'=';
	case u'%': return second == u'=';
	default: return false;
	}
}

} // namespace

IdTech4ScriptLexResult lexIdTech4Script(const QString& text)
{
	IdTech4ScriptLexResult result;
	const qsizetype size = text.size();
	const QChar* data = text.constData();
	result.tokens.reserve(size / 5 + 16);
	int line = 1;
	qsizetype lineStart = 0;
	bool lineHasToken = false;
	qsizetype i = 0;
	const auto at = [&](qsizetype index) -> char16_t { return index < size ? data[index].unicode() : u'\0'; };
	// Advances over one line break at `i` (which must hold \n or \r).
	const auto takeLineBreak = [&]() {
		if (at(i) == u'\r' && at(i + 1) == u'\n') {
			++i;
		}
		++i;
		++line;
		lineStart = i;
		lineHasToken = false;
	};
	const auto push = [&](Kind kind, QString value, int tokenLine, int tokenColumn, qsizetype start) {
		IdTech4ScriptToken token;
		token.kind = kind;
		token.text = std::move(value);
		token.line = tokenLine;
		token.column = tokenColumn;
		token.offset = start;
		token.length = i - start;
		result.tokens.push_back(std::move(token));
	};
	// Reads a quoted run at `i` (the opening quote); a string may not cross a
	// line end, as idLexer refuses a newline inside one.
	const auto readQuoted = [&](char16_t quote, int tokenLine, int tokenColumn) {
		++i;
		QString value;
		bool closed = false;
		while (i < size) {
			const char16_t c = data[i].unicode();
			if (c == quote) {
				closed = true;
				++i;
				break;
			}
			if (c == u'\n' || c == u'\r') {
				break;
			}
			if (c == u'\\' && i + 1 < size && at(i + 1) != u'\n' && at(i + 1) != u'\r') {
				const char16_t next = at(i + 1);
				switch (next) {
				case u'n': value += QLatin1Char('\n'); break;
				case u't': value += QLatin1Char('\t'); break;
				case u'\\': value += QLatin1Char('\\'); break;
				case u'"': value += QLatin1Char('"'); break;
				case u'\'': value += QLatin1Char('\''); break;
				default:
					value += QLatin1Char('\\');
					value += QChar(next);
					break;
				}
				i += 2;
				continue;
			}
			value += QChar(c);
			++i;
		}
		if (!closed) {
			result.diagnostics.push_back(makeDiagnostic("unterminated-string", "error",
				QCoreApplication::translate("SlopStudioIdTech4Script", "This string is not closed before the end of the line."), tokenLine, tokenColumn));
		}
		return value;
	};

	while (i < size) {
		const char16_t c = data[i].unicode();
		if (c == u'\n' || c == u'\r') {
			takeLineBreak();
			continue;
		}
		if (c == u' ' || c == u'\t' || c == u'\f' || c == u'\v' || (c > 0x7f && QChar::isSpace(c))) {
			++i;
			continue;
		}
		const int column = static_cast<int>(i - lineStart) + 1;
		if (c == u'/' && at(i + 1) == u'/') {
			while (i < size && at(i) != u'\n' && at(i) != u'\r') {
				++i;
			}
			continue;
		}
		if (c == u'/' && at(i + 1) == u'*') {
			const int commentLine = line;
			i += 2;
			bool closed = false;
			while (i < size) {
				const char16_t d = data[i].unicode();
				if (d == u'*' && at(i + 1) == u'/') {
					i += 2;
					closed = true;
					break;
				}
				if (d == u'\n' || d == u'\r') {
					takeLineBreak();
					continue;
				}
				++i;
			}
			if (!closed) {
				result.diagnostics.push_back(makeDiagnostic("unterminated-comment", "error",
					QCoreApplication::translate("SlopStudioIdTech4Script", "This comment is never closed with */."), commentLine, column));
			}
			continue;
		}
		const qsizetype start = i;
		if (c == u'#' && !lineHasToken) {
			// A preprocessor line, continued by a trailing backslash.
			const int directiveLine = line;
			QString value;
			++i;
			while (i < size) {
				const char16_t d = data[i].unicode();
				if (d == u'\n' || d == u'\r') {
					if (!value.isEmpty() && value.endsWith(QLatin1Char('\\'))) {
						value.chop(1);
						value += QLatin1Char(' ');
						takeLineBreak();
						continue;
					}
					break;
				}
				if (d == u'/' && at(i + 1) == u'/') {
					while (i < size && at(i) != u'\n' && at(i) != u'\r') {
						++i;
					}
					break;
				}
				value += QChar(d);
				++i;
			}
			push(Kind::Directive, value.trimmed(), directiveLine, column, start);
			lineHasToken = true;
			continue;
		}
		lineHasToken = true;
		if (c == u'"' || c == u'\'') {
			QString value = readQuoted(c, line, column);
			push(c == u'"' ? Kind::String : Kind::Literal, std::move(value), line, column, start);
			continue;
		}
		if (c == u'$') {
			if (isNameChar(at(i + 1))) {
				++i;
				const qsizetype nameStart = i;
				while (i < size && isNameChar(data[i].unicode())) {
					++i;
				}
				push(Kind::EntityReference, text.mid(nameStart, i - nameStart), line, column, start);
				continue;
			}
			if (at(i + 1) == u'"') {
				++i;
				QString value = readQuoted(u'"', line, column);
				push(Kind::EntityReference, std::move(value), line, column, start);
				continue;
			}
			++i;
			push(Kind::Punctuation, QStringLiteral("$"), line, column, start);
			continue;
		}
		if (isNameStart(c)) {
			while (i < size && isNameChar(data[i].unicode())) {
				++i;
			}
			push(Kind::Name, text.mid(start, i - start), line, column, start);
			continue;
		}
		if (isDigit(c) || (c == u'.' && isDigit(at(i + 1)))) {
			if (c == u'0' && (at(i + 1) == u'x' || at(i + 1) == u'X')) {
				i += 2;
				while (i < size && (isDigit(data[i].unicode()) || (data[i].unicode() >= u'a' && data[i].unicode() <= u'f')
						   || (data[i].unicode() >= u'A' && data[i].unicode() <= u'F'))) {
					++i;
				}
			} else {
				while (i < size && (isDigit(data[i].unicode()) || data[i].unicode() == u'.')) {
					++i;
				}
				if ((at(i) == u'e' || at(i) == u'E') && (isDigit(at(i + 1)) || ((at(i + 1) == u'-' || at(i + 1) == u'+') && isDigit(at(i + 2))))) {
					i += 2;
					while (i < size && isDigit(data[i].unicode())) {
						++i;
					}
				}
			}
			push(Kind::Number, text.mid(start, i - start), line, column, start);
			continue;
		}
		if (isTwoCharacterOperator(c, at(i + 1))) {
			i += 2;
		} else {
			++i;
		}
		push(Kind::Punctuation, text.mid(start, i - start), line, column, start);
	}
	result.lineCount = line;
	return result;
}

// --- Script outline --------------------------------------------------------------

namespace {

QString joinScope(const QString& scope, const QString& name)
{
	return scope.isEmpty() ? name : scope + QStringLiteral("::") + name;
}

QString parentScope(const QString& scope)
{
	const qsizetype separator = scope.lastIndexOf(QStringLiteral("::"));
	return separator < 0 ? QString() : scope.left(separator);
}

const QSet<QString>& statementKeywords()
{
	static const QSet<QString> words {
		QStringLiteral("if"), QStringLiteral("else"), QStringLiteral("while"), QStringLiteral("for"), QStringLiteral("do"),
		QStringLiteral("return"), QStringLiteral("break"), QStringLiteral("continue"), QStringLiteral("thread"),
		QStringLiteral("int"), QStringLiteral("switch"), QStringLiteral("case"), QStringLiteral("default"),
		QStringLiteral("sizeof"), QStringLiteral("namespace"), QStringLiteral("object"), QStringLiteral("scriptEvent"),
	};
	return words;
}

class ScriptParser {
public:
	explicit ScriptParser(const QString& text)
		: m_text(text)
	{
	}

	IdTech4ScriptOutline run()
	{
		IdTech4ScriptLexResult lexed = lexIdTech4Script(m_text);
		m_tokens = std::move(lexed.tokens);
		m_outline.diagnostics = std::move(lexed.diagnostics);
		m_outline.lineCount = lexed.lineCount;
		m_outline.lineEnding = dominantLineEnding();
		const qsizetype count = m_tokens.size();
		while (m_pos < count) {
			const IdTech4ScriptToken& token = m_tokens[m_pos];
			switch (token.kind) {
			case Kind::Directive:
				handleDirective(token);
				++m_pos;
				break;
			case Kind::Punctuation:
				if (token.text == QStringLiteral("}")) {
					closeFrame(token);
				} else if (token.text == QStringLiteral("{")) {
					m_frames.push_back({Frame::Block, -1, m_pos});
				}
				++m_pos;
				break;
			case Kind::Name:
				parseNameAtScope();
				break;
			case Kind::EntityReference:
				addEntityReference(token, -1);
				++m_pos;
				break;
			default:
				++m_pos;
				break;
			}
		}
		for (const Frame& frame : std::as_const(m_frames)) {
			const IdTech4ScriptToken& open = m_tokens[frame.openToken];
			QString message;
			if (frame.kind == Frame::Namespace) {
				message = QCoreApplication::translate("SlopStudioIdTech4Script", "Namespace %1 is never closed with }.").arg(m_outline.namespaces[frame.index].qualifiedName);
			} else if (frame.kind == Frame::Object) {
				message = QCoreApplication::translate("SlopStudioIdTech4Script", "Object %1 is never closed with }.").arg(m_outline.objects[frame.index].name);
			} else {
				message = QCoreApplication::translate("SlopStudioIdTech4Script", "This block is never closed with }.");
			}
			m_outline.diagnostics.push_back(makeDiagnostic("unclosed-brace", "error", message, open.line, open.column));
		}
		reportDuplicates();
		resolveVariableUses();
		std::stable_sort(m_outline.diagnostics.begin(), m_outline.diagnostics.end(), [](const IdTech4ScriptDiagnostic& left, const IdTech4ScriptDiagnostic& right) {
			return left.line != right.line ? left.line < right.line : left.column < right.column;
		});
		return std::move(m_outline);
	}

private:
	struct Frame {
		enum KindValue { Namespace, Object, Block } kind = Block;
		int index = -1;
		qsizetype openToken = 0;
	};

	QString dominantLineEnding() const
	{
		const qsizetype crlf = m_text.count(QStringLiteral("\r\n"));
		const qsizetype lf = m_text.count(QLatin1Char('\n')) - crlf;
		return crlf > lf ? QStringLiteral("\r\n") : QStringLiteral("\n");
	}

	bool isPunct(qsizetype index, const QString& value) const
	{
		return index < m_tokens.size() && m_tokens[index].kind == Kind::Punctuation && m_tokens[index].text == value;
	}

	bool isName(qsizetype index) const
	{
		return index < m_tokens.size() && m_tokens[index].kind == Kind::Name;
	}

	QString currentNamespace() const
	{
		for (qsizetype index = m_frames.size() - 1; index >= 0; --index) {
			if (m_frames[index].kind == Frame::Namespace) {
				return m_outline.namespaces[m_frames[index].index].qualifiedName;
			}
		}
		return QString();
	}

	int currentObject() const
	{
		return !m_frames.isEmpty() && m_frames.last().kind == Frame::Object ? m_frames.last().index : -1;
	}

	void handleDirective(const IdTech4ScriptToken& token)
	{
		const QString& value = token.text;
		qsizetype end = 0;
		while (end < value.size() && isNameChar(value.at(end).unicode())) {
			++end;
		}
		const QString word = value.left(end);
		const QString rest = value.mid(end).trimmed();
		if (word == QStringLiteral("include") && !rest.isEmpty()) {
			const QChar open = rest.at(0);
			const QChar close = open == QLatin1Char('<') ? QLatin1Char('>') : open;
			if (open == QLatin1Char('"') || open == QLatin1Char('<')) {
				const qsizetype closing = rest.indexOf(close, 1);
				IdTech4ScriptInclude include;
				include.path = rest.mid(1, closing < 0 ? -1 : closing - 1);
				include.line = token.line;
				include.column = token.column;
				m_outline.includes.push_back(include);
			}
		} else if (word == QStringLiteral("define") && !rest.isEmpty()) {
			qsizetype nameEnd = 0;
			while (nameEnd < rest.size() && isNameChar(rest.at(nameEnd).unicode())) {
				++nameEnd;
			}
			if (nameEnd > 0) {
				IdTech4ScriptDefine define;
				define.name = rest.left(nameEnd);
				define.value = rest.mid(nameEnd).trimmed();
				define.line = token.line;
				define.column = token.column;
				m_outline.defines.push_back(define);
			}
		}
	}

	void closeFrame(const IdTech4ScriptToken& token)
	{
		if (m_frames.isEmpty()) {
			m_outline.diagnostics.push_back(makeDiagnostic("unexpected-closing-brace", "error",
				QCoreApplication::translate("SlopStudioIdTech4Script", "This } closes nothing."), token.line, token.column));
			return;
		}
		const Frame frame = m_frames.takeLast();
		if (frame.kind == Frame::Namespace) {
			IdTech4ScriptNamespace& space = m_outline.namespaces[frame.index];
			space.endLine = token.line;
			space.closeBraceOffset = token.offset;
		} else if (frame.kind == Frame::Object) {
			IdTech4ScriptObject& object = m_outline.objects[frame.index];
			object.endLine = token.line;
			object.closeBraceOffset = token.offset;
		}
	}

	void addEntityReference(const IdTech4ScriptToken& token, int function)
	{
		IdTech4ScriptEntityReference reference;
		reference.name = token.text;
		reference.form = IdTech4ScriptEntityReferenceForm::Dollar;
		reference.line = token.line;
		reference.column = token.column;
		reference.offset = token.offset;
		reference.length = token.length;
		reference.function = function;
		m_outline.entityReferences.push_back(reference);
	}

	// A name at namespace or object scope: a namespace, an object, an event,
	// or a declaration `type name ...`.
	void parseNameAtScope()
	{
		const IdTech4ScriptToken& token = m_tokens[m_pos];
		if (token.text == QStringLiteral("namespace") && isName(m_pos + 1) && isPunct(m_pos + 2, QStringLiteral("{"))) {
			IdTech4ScriptNamespace space;
			space.name = m_tokens[m_pos + 1].text;
			space.parentPath = currentNamespace();
			space.qualifiedName = joinScope(space.parentPath, space.name);
			space.line = token.line;
			space.column = token.column;
			space.openBraceOffset = m_tokens[m_pos + 2].offset;
			m_outline.namespaces.push_back(space);
			m_frames.push_back({Frame::Namespace, static_cast<int>(m_outline.namespaces.size() - 1), m_pos + 2});
			m_pos += 3;
			return;
		}
		if (token.text == QStringLiteral("object") && isName(m_pos + 1)
			&& (isPunct(m_pos + 2, QStringLiteral("{")) || (isPunct(m_pos + 2, QStringLiteral(":")) && isName(m_pos + 3) && isPunct(m_pos + 4, QStringLiteral("{"))))) {
			IdTech4ScriptObject object;
			object.name = m_tokens[m_pos + 1].text;
			object.namespacePath = currentNamespace();
			object.qualifiedName = joinScope(object.namespacePath, object.name);
			object.line = token.line;
			object.column = token.column;
			qsizetype brace = m_pos + 2;
			if (isPunct(brace, QStringLiteral(":"))) {
				object.baseName = m_tokens[m_pos + 3].text;
				brace = m_pos + 4;
			}
			object.openBraceOffset = m_tokens[brace].offset;
			m_outline.objects.push_back(object);
			m_frames.push_back({Frame::Object, static_cast<int>(m_outline.objects.size() - 1), brace});
			m_pos = brace + 1;
			return;
		}
		if (token.text == QStringLiteral("scriptEvent") && isName(m_pos + 1) && isName(m_pos + 2) && isPunct(m_pos + 3, QStringLiteral("("))) {
			IdTech4ScriptEvent event;
			event.returnType = m_tokens[m_pos + 1].text;
			event.name = m_tokens[m_pos + 2].text;
			event.line = m_tokens[m_pos + 2].line;
			event.column = m_tokens[m_pos + 2].column;
			m_pos += 3;
			event.parameters = parseParameters();
			if (isPunct(m_pos, QStringLiteral(";"))) {
				++m_pos;
			}
			m_outline.events.push_back(event);
			return;
		}
		// `object` is also a type: `object handle;`.
		if (isName(m_pos + 1) && (token.text == QStringLiteral("object") || !statementKeywords().contains(token.text))) {
			parseDeclaration();
			return;
		}
		++m_pos;
	}

	// At `(`: reads `type name, type name` up to the matching `)` and leaves
	// m_pos after it.
	QVector<IdTech4ScriptParameter> parseParameters()
	{
		QVector<IdTech4ScriptParameter> parameters;
		m_lastCloseParen = -1;
		if (!isPunct(m_pos, QStringLiteral("("))) {
			return parameters;
		}
		++m_pos;
		int depth = 1;
		QStringList words;
		const auto flush = [&]() {
			if (words.size() >= 2) {
				parameters.push_back({words.at(words.size() - 2), words.last()});
			} else if (words.size() == 1 && words.first() != QStringLiteral("void")) {
				parameters.push_back({words.first(), QString()});
			}
			words.clear();
		};
		while (m_pos < m_tokens.size()) {
			const IdTech4ScriptToken& token = m_tokens[m_pos];
			if (token.kind == Kind::Punctuation) {
				if (token.text == QStringLiteral("(")) {
					++depth;
				} else if (token.text == QStringLiteral(")")) {
					if (--depth == 0) {
						flush();
						m_lastCloseParen = m_pos;
						++m_pos;
						return parameters;
					}
				} else if (token.text == QStringLiteral(",") && depth == 1) {
					flush();
				} else if (token.text == QStringLiteral("{") || token.text == QStringLiteral("}") || token.text == QStringLiteral(";")) {
					// A parameter list never holds these: stop so a broken
					// declaration does not swallow the rest of the file.
					flush();
					return parameters;
				}
			} else if (token.kind == Kind::Name && depth == 1) {
				words << token.text;
			}
			++m_pos;
		}
		flush();
		return parameters;
	}

	QString signatureText(qsizetype firstToken, qsizetype lastToken) const
	{
		if (lastToken < firstToken || lastToken >= m_tokens.size()) {
			return QString();
		}
		const qsizetype start = m_tokens[firstToken].offset;
		const qsizetype end = m_tokens[lastToken].offset + m_tokens[lastToken].length;
		QString signature = m_text.mid(start, end - start).simplified();
		signature.replace(QStringLiteral("( "), QStringLiteral("("));
		signature.replace(QStringLiteral(" )"), QStringLiteral(")"));
		return signature;
	}

	// The qualified object a method definition `void a::b::method()` names,
	// looked up among the objects this text declared so far through the
	// namespaces around the definition; global when it is not found here.
	QString methodObjectQualifiedName(const QStringList& prefix) const
	{
		const QString written = prefix.join(QStringLiteral("::"));
		for (QString scope = currentNamespace();; scope = parentScope(scope)) {
			const QString candidate = joinScope(scope, written);
			for (const IdTech4ScriptObject& object : m_outline.objects) {
				if (object.qualifiedName == candidate) {
					return candidate;
				}
			}
			if (scope.isEmpty()) {
				break;
			}
		}
		return written;
	}

	bool isKnownNamespace(const QString& qualified) const
	{
		for (const IdTech4ScriptNamespace& space : m_outline.namespaces) {
			if (space.qualifiedName == qualified) {
				return true;
			}
		}
		return false;
	}

	void parseDeclaration()
	{
		const qsizetype typeToken = m_pos;
		const QString type = m_tokens[m_pos].text;
		++m_pos;
		QStringList parts {m_tokens[m_pos].text};
		qsizetype nameToken = m_pos;
		++m_pos;
		while (isPunct(m_pos, QStringLiteral("::")) && isName(m_pos + 1)) {
			parts << m_tokens[m_pos + 1].text;
			nameToken = m_pos + 1;
			m_pos += 2;
		}
		const int objectIndex = currentObject();
		if (isPunct(m_pos, QStringLiteral("("))) {
			IdTech4ScriptFunction function;
			function.returnType = type;
			function.name = parts.last();
			function.namespacePath = currentNamespace();
			function.line = m_tokens[nameToken].line;
			function.column = m_tokens[nameToken].column;
			function.startLine = m_tokens[typeToken].line;
			function.startOffset = m_tokens[typeToken].offset;
			if (objectIndex >= 0) {
				IdTech4ScriptObject& object = m_outline.objects[objectIndex];
				function.insideObject = true;
				function.objectName = object.name;
				function.qualifiedName = joinScope(object.qualifiedName, function.name);
				object.members.push_back({type, function.name, true, function.line, function.column});
			} else if (parts.size() > 1) {
				const QStringList prefix = parts.mid(0, parts.size() - 1);
				const QString prefixPath = joinScope(currentNamespace(), prefix.join(QStringLiteral("::")));
				if (isKnownNamespace(prefixPath) || isKnownNamespace(prefix.join(QStringLiteral("::")))) {
					function.namespacePath = isKnownNamespace(prefixPath) ? prefixPath : prefix.join(QStringLiteral("::"));
					function.qualifiedName = joinScope(function.namespacePath, function.name);
				} else {
					function.objectName = prefix.last();
					function.qualifiedName = joinScope(methodObjectQualifiedName(prefix), function.name);
				}
			} else {
				function.qualifiedName = joinScope(function.namespacePath, function.name);
			}
			function.parameters = parseParameters();
			function.signature = signatureText(typeToken, m_lastCloseParen >= 0 ? m_lastCloseParen : nameToken);
			const int index = static_cast<int>(m_outline.functions.size());
			if (isPunct(m_pos, QStringLiteral("{"))) {
				function.definition = true;
				function.bodyStartLine = m_tokens[m_pos].line;
				function.bodyStartOffset = m_tokens[m_pos].offset;
				m_outline.functions.push_back(function);
				parseBody(index);
			} else {
				if (isPunct(m_pos, QStringLiteral(";"))) {
					++m_pos;
				}
				m_outline.functions.push_back(function);
			}
			return;
		}
		// Variables: `type name [= value] [, name [= value]] ;`.
		qsizetype current = nameToken;
		while (true) {
			if (parts.size() == 1) {
				const IdTech4ScriptToken& name = m_tokens[current];
				if (objectIndex >= 0) {
					m_outline.objects[objectIndex].members.push_back({type, name.text, false, name.line, name.column});
				} else {
					IdTech4ScriptVariable variable;
					variable.type = type;
					variable.name = name.text;
					variable.namespacePath = currentNamespace();
					variable.qualifiedName = joinScope(variable.namespacePath, variable.name);
					variable.line = name.line;
					variable.column = name.column;
					m_outline.variables.push_back(variable);
				}
			}
			if (isPunct(m_pos, QStringLiteral("="))) {
				skipInitializer();
			}
			if (isPunct(m_pos, QStringLiteral(",")) && isName(m_pos + 1)) {
				current = m_pos + 1;
				parts = QStringList {m_tokens[current].text};
				m_pos += 2;
				continue;
			}
			if (isPunct(m_pos, QStringLiteral(";"))) {
				++m_pos;
			}
			return;
		}
	}

	// From `=`, to the `,` or `;` that ends the value, recording `$name`s.
	void skipInitializer()
	{
		++m_pos;
		int depth = 0;
		while (m_pos < m_tokens.size()) {
			const IdTech4ScriptToken& token = m_tokens[m_pos];
			if (token.kind == Kind::Punctuation) {
				if (token.text == QStringLiteral("(")) {
					++depth;
				} else if (token.text == QStringLiteral(")")) {
					depth = std::max(0, depth - 1);
				} else if (depth == 0 && (token.text == QStringLiteral(",") || token.text == QStringLiteral(";"))) {
					return;
				} else if (token.text == QStringLiteral("{") || token.text == QStringLiteral("}")) {
					return;
				}
			} else if (token.kind == Kind::EntityReference) {
				addEntityReference(token, -1);
			}
			++m_pos;
		}
	}

	// String/literal arguments and direct `$entity` arguments of the call whose `(` is at `open`.
	void collectCallArguments(qsizetype open, QStringList* stringValues, QStringList* entityValues) const
	{
		int depth = 0;
		const qsizetype limit = std::min<qsizetype>(m_tokens.size(), open + 512);
		for (qsizetype index = open; index < limit; ++index) {
			const IdTech4ScriptToken& token = m_tokens[index];
			if (token.kind == Kind::Punctuation) {
				if (token.text == QStringLiteral("(")) {
					++depth;
				} else if (token.text == QStringLiteral(")")) {
					if (--depth == 0) {
						break;
					}
				} else if (token.text == QStringLiteral(";") || token.text == QStringLiteral("{") || token.text == QStringLiteral("}")) {
					break;
				}
			} else if (depth == 1) {
				if (stringValues && (token.kind == Kind::String || token.kind == Kind::Literal)) {
					*stringValues << token.text;
				} else if (entityValues && token.kind == Kind::EntityReference) {
					*entityValues << token.text;
				}
			}
		}
	}

	// At the body's `{`: reads to the matching `}` and leaves m_pos after it.
	void parseBody(int functionIndex)
	{
		const qsizetype open = m_pos;
		int depth = 0;
		const qsizetype count = m_tokens.size();
		for (; m_pos < count; ++m_pos) {
			const IdTech4ScriptToken& token = m_tokens[m_pos];
			switch (token.kind) {
			case Kind::Punctuation:
				if (token.text == QStringLiteral("{")) {
					++depth;
				} else if (token.text == QStringLiteral("}")) {
					if (--depth == 0) {
						IdTech4ScriptFunction& function = m_outline.functions[functionIndex];
						function.bodyEndLine = token.line;
						function.bodyEndOffset = token.offset;
						++m_pos;
						return;
					}
				}
				break;
			case Kind::Directive:
				handleDirective(token);
				break;
			case Kind::EntityReference:
				addEntityReference(token, functionIndex);
				break;
			case Kind::Name:
				readBodyName(functionIndex);
				break;
			default:
				break;
			}
		}
		const IdTech4ScriptToken& brace = m_tokens[open];
		m_outline.diagnostics.push_back(makeDiagnostic("unclosed-brace", "error",
			QCoreApplication::translate("SlopStudioIdTech4Script", "The body of %1 is never closed with }.").arg(m_outline.functions[functionIndex].qualifiedName),
			brace.line, brace.column));
	}

	// A name inside a body: a call, a member call, sys.getEntity("name"), or
	// anything else. Leaves m_pos on the last token it read.
	void readBodyName(int functionIndex)
	{
		const IdTech4ScriptToken& token = m_tokens[m_pos];
		const bool afterDot = m_pos > 0 && isPunct(m_pos - 1, QStringLiteral("."));
		if (afterDot) {
			if (!isPunct(m_pos + 1, QStringLiteral("("))) {
				return;
			}
			IdTech4ScriptCall call;
			call.name = token.text;
			call.member = true;
			call.thread = m_pos >= 3 && m_tokens[m_pos - 3].kind == Kind::Name && m_tokens[m_pos - 3].text == QStringLiteral("thread");
			call.function = functionIndex;
			call.line = token.line;
			call.column = token.column;
			if (m_pos >= 2) {
				const IdTech4ScriptToken& receiver = m_tokens[m_pos - 2];
				if (receiver.kind == Kind::Name) {
					call.receiver = receiver.text;
				} else if (receiver.kind == Kind::EntityReference) {
					call.receiver = QStringLiteral("$") + receiver.text;
				}
			}
			collectCallArguments(m_pos + 1, &call.stringArguments, &call.entityArguments);
			if (call.receiver == QStringLiteral("sys") && call.name == QStringLiteral("getEntity") && m_pos + 3 < m_tokens.size()
				&& m_tokens[m_pos + 2].kind == Kind::String
				&& (isPunct(m_pos + 3, QStringLiteral(")")) || isPunct(m_pos + 3, QStringLiteral("+")))) {
				const IdTech4ScriptToken& value = m_tokens[m_pos + 2];
				IdTech4ScriptEntityReference reference;
				reference.name = value.text;
				reference.form = isPunct(m_pos + 3, QStringLiteral(")")) ? IdTech4ScriptEntityReferenceForm::GetEntity
																		 : IdTech4ScriptEntityReferenceForm::GetEntityPrefix;
				reference.line = value.line;
				reference.column = value.column;
				reference.offset = value.offset;
				reference.length = value.length;
				reference.function = functionIndex;
				m_outline.entityReferences.push_back(reference);
			}
			m_outline.calls.push_back(call);
			return;
		}
		if (statementKeywords().contains(token.text)) {
			return;
		}
		qsizetype last = m_pos;
		QString written = token.text;
		while (isPunct(last + 1, QStringLiteral("::")) && isName(last + 2)) {
			written += QStringLiteral("::") + m_tokens[last + 2].text;
			last += 2;
		}
		if (isPunct(last + 1, QStringLiteral("("))) {
			IdTech4ScriptCall call;
			call.name = written;
			call.thread = m_pos > 0 && m_tokens[m_pos - 1].kind == Kind::Name && m_tokens[m_pos - 1].text == QStringLiteral("thread");
			call.function = functionIndex;
			call.line = token.line;
			call.column = token.column;
			collectCallArguments(last + 1, &call.stringArguments, &call.entityArguments);
			m_outline.calls.push_back(call);
		} else {
			// Record candidate identifier uses inside bodies for global variable cross-reference.
			const bool isWrite = isPunct(last + 1, QStringLiteral("=")) || isPunct(last + 1, QStringLiteral("+="))
				|| isPunct(last + 1, QStringLiteral("-=")) || isPunct(last + 1, QStringLiteral("*="))
				|| isPunct(last + 1, QStringLiteral("/=")) || isPunct(last + 1, QStringLiteral("++"))
				|| isPunct(last + 1, QStringLiteral("--"))
				|| (m_pos > 0 && (isPunct(m_pos - 1, QStringLiteral("++")) || isPunct(m_pos - 1, QStringLiteral("--"))));
			m_bodyIdentifiers.push_back({written, functionIndex, token.line, token.column, isWrite});
		}
		m_pos = last;
	}

	void reportDuplicates()
	{
		// One scope cannot hold two definitions of a name: the compiler
		// refuses a second body, object or variable of the same name.
		QHash<QString, int> seen;
		const auto check = [&](const QString& qualifiedName, int line, int column) {
			const auto found = seen.constFind(qualifiedName);
			if (found == seen.constEnd()) {
				seen.insert(qualifiedName, line);
				return;
			}
			m_outline.diagnostics.push_back(makeDiagnostic("duplicate-definition", "error",
				QCoreApplication::translate("SlopStudioIdTech4Script", "%1 is defined again here; the first definition is on line %2.").arg(qualifiedName).arg(*found),
				line, column));
		};
		for (const IdTech4ScriptFunction& function : std::as_const(m_outline.functions)) {
			if (function.definition) {
				check(function.qualifiedName, function.line, function.column);
			}
		}
		for (const IdTech4ScriptObject& object : std::as_const(m_outline.objects)) {
			check(object.qualifiedName, object.line, object.column);
			QHash<QString, int> members;
			for (const IdTech4ScriptObjectMember& member : object.members) {
				const auto found = members.constFind(member.name);
				if (found != members.constEnd()) {
					m_outline.diagnostics.push_back(makeDiagnostic("duplicate-definition", "error",
						QCoreApplication::translate("SlopStudioIdTech4Script", "%1 is declared twice in object %2; the first is on line %3.").arg(member.name, object.name).arg(*found),
						member.line, member.column));
				} else {
					members.insert(member.name, member.line);
				}
			}
		}
		for (const IdTech4ScriptVariable& variable : std::as_const(m_outline.variables)) {
			check(variable.qualifiedName, variable.line, variable.column);
		}
	}

	struct BodyIdentifier {
		QString written;
		int function = -1;
		int line = 0;
		int column = 0;
		bool write = false;
	};

	void resolveVariableUses()
	{
		if (m_outline.variables.isEmpty() || m_bodyIdentifiers.isEmpty()) {
			return;
		}
		QSet<QString> qualifiedVars;
		qualifiedVars.reserve(m_outline.variables.size());
		for (const IdTech4ScriptVariable& var : std::as_const(m_outline.variables)) {
			qualifiedVars.insert(var.qualifiedName);
		}
		for (const BodyIdentifier& id : std::as_const(m_bodyIdentifiers)) {
			if (id.function < 0 || id.function >= m_outline.functions.size()) {
				continue;
			}
			const IdTech4ScriptFunction& fn = m_outline.functions.at(id.function);
			// Skip parameter names shadowing globals.
			bool isParam = false;
			if (!id.written.contains(QStringLiteral("::"))) {
				for (const IdTech4ScriptParameter& p : fn.parameters) {
					if (p.name == id.written) {
						isParam = true;
						break;
					}
				}
			}
			if (isParam) {
				continue;
			}
			QString matched;
			if (id.written.contains(QStringLiteral("::"))) {
				if (qualifiedVars.contains(id.written)) {
					matched = id.written;
				}
			} else {
				for (QString scope = fn.namespacePath;; scope = parentScope(scope)) {
					const QString candidate = joinScope(scope, id.written);
					if (qualifiedVars.contains(candidate)) {
						matched = candidate;
						break;
					}
					if (scope.isEmpty()) {
						break;
					}
				}
			}
			if (!matched.isEmpty()) {
				m_outline.variableUses.push_back({matched, id.function, id.line, id.column, id.write});
			}
		}
	}

	const QString& m_text;
	QVector<IdTech4ScriptToken> m_tokens;
	IdTech4ScriptOutline m_outline;
	QVector<Frame> m_frames;
	QVector<BodyIdentifier> m_bodyIdentifiers;
	qsizetype m_pos = 0;
	qsizetype m_lastCloseParen = -1;
};

} // namespace

IdTech4ScriptOutline parseIdTech4Script(const QString& text)
{
	return ScriptParser(text).run();
}

int idTech4ScriptFunctionAtLine(const IdTech4ScriptOutline& outline, int line)
{
	int best = -1;
	for (int index = 0; index < outline.functions.size(); ++index) {
		const IdTech4ScriptFunction& function = outline.functions.at(index);
		if (!function.definition) {
			continue;
		}
		const int last = function.bodyEndLine > 0 ? function.bodyEndLine : outline.lineCount;
		if (line >= function.startLine && line <= last) {
			best = index;
		}
	}
	return best;
}

QString idTech4ScriptNamespaceAtLine(const IdTech4ScriptOutline& outline, int line)
{
	QString best;
	for (const IdTech4ScriptNamespace& space : outline.namespaces) {
		const int last = space.endLine > 0 ? space.endLine : outline.lineCount;
		if (line >= space.line && line <= last && space.qualifiedName.size() > best.size()) {
			best = space.qualifiedName;
		}
	}
	return best;
}

// --- Name resolution -------------------------------------------------------------------

IdTech4ScriptSymbolIndex idTech4ScriptSymbolIndex(const QVector<IdTech4ScriptOutline>& sources)
{
	IdTech4ScriptSymbolIndex index;
	for (int source = 0; source < sources.size(); ++source) {
		const IdTech4ScriptOutline& outline = sources.at(source);
		for (const IdTech4ScriptNamespace& space : outline.namespaces) {
			index.namespaces.insert(space.qualifiedName);
		}
		for (const IdTech4ScriptObject& object : outline.objects) {
			if (!index.objectBases.contains(object.qualifiedName)) {
				index.objectBases.insert(object.qualifiedName, object.baseName);
				index.objectNamespaces.insert(object.qualifiedName, object.namespacePath);
			}
		}
		for (int function = 0; function < outline.functions.size(); ++function) {
			const IdTech4ScriptFunction& entry = outline.functions.at(function);
			const auto found = index.functions.constFind(entry.qualifiedName);
			if (found == index.functions.constEnd()) {
				index.functions.insert(entry.qualifiedName, {source, function});
			} else if (entry.definition && !sources.at(found->source).functions.at(found->function).definition) {
				index.functions.insert(entry.qualifiedName, {source, function});
			}
		}
	}
	return index;
}

namespace {

// Follows `parts[0..n-2]` from `scope` as the compiler follows `::` chains:
// the first segment through the namespaces around `scope`, each later one
// inside the namespace found; an object ends the chain and its method is
// the last part.
IdTech4ScriptFunctionLocation resolveQualified(const IdTech4ScriptSymbolIndex& index, const QStringList& parts, QString scope)
{
	if (parts.isEmpty()) {
		return {};
	}
	for (const QString& part : parts) {
		if (!idTech4ScriptIsIdentifier(part)) {
			return {};
		}
	}
	QString objectScope;
	for (qsizetype segment = 0; segment + 1 < parts.size(); ++segment) {
		const QString& part = parts.at(segment);
		bool found = false;
		for (QString candidateScope = scope;; candidateScope = parentScope(candidateScope)) {
			const QString candidate = joinScope(candidateScope, part);
			if (index.namespaces.contains(candidate)) {
				scope = candidate;
				found = true;
				break;
			}
			if (index.objectBases.contains(candidate)) {
				objectScope = candidate;
				found = true;
				break;
			}
			if (candidateScope.isEmpty()) {
				break;
			}
		}
		if (!found) {
			return {};
		}
		if (!objectScope.isEmpty()) {
			if (segment + 2 != parts.size()) {
				return {};
			}
			break;
		}
	}
	if (!objectScope.isEmpty()) {
		return index.functions.value(joinScope(objectScope, parts.last()));
	}
	for (QString candidateScope = scope;; candidateScope = parentScope(candidateScope)) {
		const IdTech4ScriptFunctionLocation location = index.functions.value(joinScope(candidateScope, parts.last()));
		if (location.isValid()) {
			return location;
		}
		if (candidateScope.isEmpty()) {
			break;
		}
	}
	return {};
}

// The qualified object `written` names from `scope`, or empty.
QString resolveObject(const IdTech4ScriptSymbolIndex& index, const QString& written, const QString& scope)
{
	if (written.isEmpty()) {
		return QString();
	}
	for (QString candidateScope = scope;; candidateScope = parentScope(candidateScope)) {
		const QString candidate = joinScope(candidateScope, written);
		if (index.objectBases.contains(candidate)) {
			return candidate;
		}
		if (candidateScope.isEmpty()) {
			break;
		}
	}
	return QString();
}

} // namespace

IdTech4ScriptFunctionLocation idTech4ScriptFindFunction(const IdTech4ScriptSymbolIndex& index, const QString& name)
{
	const QString trimmed = name.trimmed();
	if (trimmed.isEmpty()) {
		return {};
	}
	return resolveQualified(index, trimmed.split(QStringLiteral("::")), QString());
}

IdTech4ScriptFunctionLocation idTech4ScriptFindFunction(const QVector<IdTech4ScriptOutline>& sources, const QString& name)
{
	return idTech4ScriptFindFunction(idTech4ScriptSymbolIndex(sources), name);
}

IdTech4ScriptFunctionLocation idTech4ScriptResolveCall(const IdTech4ScriptSymbolIndex& index, const QString& writtenName,
	const QString& scopeNamespace, const QString& objectName)
{
	const QString written = writtenName.trimmed();
	if (written.isEmpty()) {
		return {};
	}
	if (written.contains(QStringLiteral("::"))) {
		return resolveQualified(index, written.split(QStringLiteral("::")), scopeNamespace);
	}
	// A method's body sees its object's methods and those it inherits.
	QString object = resolveObject(index, objectName, scopeNamespace);
	for (int guard = 0; !object.isEmpty() && guard < 64; ++guard) {
		const IdTech4ScriptFunctionLocation location = index.functions.value(joinScope(object, written));
		if (location.isValid()) {
			return location;
		}
		object = resolveObject(index, index.objectBases.value(object), index.objectNamespaces.value(object));
	}
	return resolveQualified(index, QStringList {written}, scopeNamespace);
}

IdTech4ScriptFunctionLocation idTech4ScriptResolveCall(const QVector<IdTech4ScriptOutline>& sources, const QString& writtenName,
	const QString& scopeNamespace, const QString& objectName)
{
	return idTech4ScriptResolveCall(idTech4ScriptSymbolIndex(sources), writtenName, scopeNamespace, objectName);
}

bool idTech4ScriptIsIdentifier(const QString& name)
{
	if (name.isEmpty() || !isNameStart(name.at(0).unicode())) {
		return false;
	}
	for (const QChar c : name) {
		if (!isNameChar(c.unicode())) {
			return false;
		}
	}
	return true;
}

bool idTech4ScriptIsQualifiedName(const QString& name)
{
	if (name.isEmpty()) {
		return false;
	}
	for (const QString& part : name.split(QStringLiteral("::"))) {
		if (!idTech4ScriptIsIdentifier(part)) {
			return false;
		}
	}
	return true;
}

QStringList idTech4ScriptKeywords()
{
	return {
		QStringLiteral("namespace"), QStringLiteral("object"), QStringLiteral("scriptEvent"), QStringLiteral("thread"),
		QStringLiteral("return"), QStringLiteral("if"), QStringLiteral("else"), QStringLiteral("while"), QStringLiteral("for"),
		QStringLiteral("do"), QStringLiteral("break"), QStringLiteral("continue"), QStringLiteral("sys"), QStringLiteral("self"),
		QStringLiteral("int"),
	};
}

QStringList idTech4ScriptTypeNames()
{
	return {
		QStringLiteral("void"), QStringLiteral("float"), QStringLiteral("vector"), QStringLiteral("entity"),
		QStringLiteral("string"), QStringLiteral("boolean"), QStringLiteral("object"),
	};
}

// --- GUI outline ---------------------------------------------------------------------

QStringList idTech4GuiWindowKeywords()
{
	return {
		QStringLiteral("windowDef"), QStringLiteral("animationDef"), QStringLiteral("editDef"), QStringLiteral("choiceDef"),
		QStringLiteral("sliderDef"), QStringLiteral("markerDef"), QStringLiteral("bindDef"), QStringLiteral("listDef"),
		QStringLiteral("fieldDef"), QStringLiteral("renderDef"), QStringLiteral("gameSSDDef"), QStringLiteral("gameBearShootDef"),
		QStringLiteral("gameBustOutDef"),
	};
}

QStringList idTech4GuiEventKeywords()
{
	return {
		QStringLiteral("onMouseEnter"), QStringLiteral("onMouseExit"), QStringLiteral("onAction"), QStringLiteral("onActivate"),
		QStringLiteral("onDeactivate"), QStringLiteral("onESC"), QStringLiteral("onEvent"), QStringLiteral("onTrigger"),
		QStringLiteral("onActionRelease"), QStringLiteral("onEnter"), QStringLiteral("onEnterRelease"), QStringLiteral("onTime"),
		QStringLiteral("onNamedEvent"),
	};
}

QStringList idTech4GuiCommandKeywords()
{
	return {
		QStringLiteral("set"), QStringLiteral("setFocus"), QStringLiteral("endGame"), QStringLiteral("resetTime"),
		QStringLiteral("showCursor"), QStringLiteral("resetCinematics"), QStringLiteral("transition"), QStringLiteral("localSound"),
		QStringLiteral("runScript"), QStringLiteral("evalRegs"), QStringLiteral("if"), QStringLiteral("else"),
		QStringLiteral("definefloat"), QStringLiteral("definevec4"), QStringLiteral("float"),
	};
}

QStringList idTech4GuiPropertyKeywords()
{
	return {
		QStringLiteral("rect"), QStringLiteral("visible"), QStringLiteral("forecolor"), QStringLiteral("hovercolor"),
		QStringLiteral("backcolor"), QStringLiteral("bordercolor"), QStringLiteral("bordersize"), QStringLiteral("matcolor"),
		QStringLiteral("background"), QStringLiteral("text"), QStringLiteral("textscale"), QStringLiteral("textalign"),
		QStringLiteral("textalignx"), QStringLiteral("textaligny"), QStringLiteral("font"), QStringLiteral("noevents"),
		QStringLiteral("notime"), QStringLiteral("nocursor"), QStringLiteral("noclip"), QStringLiteral("nowrap"),
		QStringLiteral("shadow"), QStringLiteral("modal"), QStringLiteral("menugui"), QStringLiteral("scale"),
		QStringLiteral("rotate"), QStringLiteral("translate"), QStringLiteral("shear"), QStringLiteral("matscalex"),
		QStringLiteral("matscaley"), QStringLiteral("naturalmatscale"), QStringLiteral("cvar"), QStringLiteral("choices"),
		QStringLiteral("choiceVar"), QStringLiteral("bind"), QStringLiteral("modelRotate"), QStringLiteral("modelOrigin"),
		QStringLiteral("lightOrigin"), QStringLiteral("lightColor"), QStringLiteral("viewOffset"), QStringLiteral("hideCursor"),
		QStringLiteral("varbackground"), QStringLiteral("wantenter"), QStringLiteral("forceaspectwidth"),
		QStringLiteral("forceaspectheight"), QStringLiteral("invertrect"), QStringLiteral("play"), QStringLiteral("comment"),
		QStringLiteral("showtime"), QStringLiteral("showcoords"),
	};
}

IdTech4GuiOutline parseIdTech4Gui(const QString& text)
{
	IdTech4GuiOutline outline;
	IdTech4ScriptLexResult lexed = lexIdTech4Script(text);
	outline.diagnostics = std::move(lexed.diagnostics);
	outline.lineCount = lexed.lineCount;
	const QVector<IdTech4ScriptToken>& tokens = lexed.tokens;

	// idWindow matches these words without regard to case.
	static const QSet<QString> windowWords = []() {
		QSet<QString> words;
		for (const QString& word : idTech4GuiWindowKeywords()) {
			words.insert(word.toLower());
		}
		return words;
	}();
	static const QSet<QString> eventWords = []() {
		QSet<QString> words;
		for (const QString& word : idTech4GuiEventKeywords()) {
			words.insert(word.toLower());
		}
		return words;
	}();
	struct Frame {
		int item = -1;            // the window or event this brace opened; -1 for a plain block
		qsizetype openToken = 0;
	};
	QVector<Frame> frames;
	const auto isPunct = [&](qsizetype index, const char* value) {
		return index < tokens.size() && tokens[index].kind == Kind::Punctuation && tokens[index].text == QLatin1String(value);
	};
	const auto enclosingWindow = [&]() {
		for (qsizetype index = frames.size() - 1; index >= 0; --index) {
			const int item = frames[index].item;
			if (item >= 0 && outline.items[item].kind == IdTech4GuiItemKind::Window) {
				return item;
			}
		}
		return -1;
	};
	const auto windowDepth = [&]() {
		int depth = 0;
		for (const Frame& frame : std::as_const(frames)) {
			if (frame.item >= 0 && outline.items[frame.item].kind == IdTech4GuiItemKind::Window) {
				++depth;
			}
		}
		return depth;
	};
	const auto addItem = [&](IdTech4GuiItemKind kind, const IdTech4ScriptToken& keyword, const QString& name) {
		IdTech4GuiItem item;
		item.kind = kind;
		item.keyword = keyword.text;
		item.name = name;
		item.parent = enclosingWindow();
		item.depth = windowDepth();
		item.line = keyword.line;
		item.column = keyword.column;
		outline.items.push_back(item);
		return static_cast<int>(outline.items.size() - 1);
	};
	qsizetype pos = 0;
	while (pos < tokens.size()) {
		const IdTech4ScriptToken& token = tokens[pos];
		if (token.kind == Kind::Directive) {
			if (token.text.startsWith(QStringLiteral("include"))) {
				const QString rest = token.text.mid(7).trimmed();
				if (rest.size() >= 2 && (rest.at(0) == QLatin1Char('"') || rest.at(0) == QLatin1Char('<'))) {
					const QChar close = rest.at(0) == QLatin1Char('<') ? QLatin1Char('>') : QLatin1Char('"');
					const qsizetype closing = rest.indexOf(close, 1);
					outline.includes.push_back({rest.mid(1, closing < 0 ? -1 : closing - 1), token.line, token.column});
				}
			}
			++pos;
			continue;
		}
		if (token.kind == Kind::Punctuation) {
			if (token.text == QStringLiteral("{")) {
				frames.push_back({-1, pos});
			} else if (token.text == QStringLiteral("}")) {
				if (frames.isEmpty()) {
					outline.diagnostics.push_back(makeDiagnostic("unexpected-closing-brace", "error",
						QCoreApplication::translate("SlopStudioIdTech4Script", "This } closes nothing."), token.line, token.column));
				} else {
					const Frame frame = frames.takeLast();
					if (frame.item >= 0) {
						outline.items[frame.item].endLine = token.line;
					}
				}
			}
			++pos;
			continue;
		}
		if (token.kind != Kind::Name) {
			++pos;
			continue;
		}
		const QString word = token.text.toLower();
		const bool nameFollows = pos + 1 < tokens.size() && (tokens[pos + 1].kind == Kind::Name || tokens[pos + 1].kind == Kind::String);
		if (windowWords.contains(word) && nameFollows && isPunct(pos + 2, "{")) {
			const int item = addItem(IdTech4GuiItemKind::Window, token, tokens[pos + 1].text);
			frames.push_back({item, pos + 2});
			pos += 3;
			continue;
		}
		if (word == QStringLiteral("ontime") && pos + 1 < tokens.size() && tokens[pos + 1].kind == Kind::Number && isPunct(pos + 2, "{")) {
			const int item = addItem(IdTech4GuiItemKind::Event, token, tokens[pos + 1].text);
			frames.push_back({item, pos + 2});
			pos += 3;
			continue;
		}
		if (word == QStringLiteral("onnamedevent") && nameFollows && isPunct(pos + 2, "{")) {
			const int item = addItem(IdTech4GuiItemKind::Event, token, tokens[pos + 1].text);
			frames.push_back({item, pos + 2});
			pos += 3;
			continue;
		}
		if (eventWords.contains(word) && isPunct(pos + 1, "{")) {
			const int item = addItem(IdTech4GuiItemKind::Event, token, QString());
			frames.push_back({item, pos + 1});
			pos += 2;
			continue;
		}
		if ((word == QStringLiteral("definefloat") || word == QStringLiteral("definevec4") || word == QStringLiteral("float"))
			&& pos + 1 < tokens.size() && tokens[pos + 1].kind == Kind::Name && enclosingWindow() >= 0
			&& (frames.isEmpty() || frames.last().item < 0 || outline.items[frames.last().item].kind == IdTech4GuiItemKind::Window)) {
			addItem(IdTech4GuiItemKind::Definition, token, tokens[pos + 1].text);
			pos += 2;
			continue;
		}
		++pos;
	}
	for (const Frame& frame : std::as_const(frames)) {
		const IdTech4ScriptToken& open = tokens[frame.openToken];
		const QString message = frame.item >= 0 && outline.items[frame.item].kind == IdTech4GuiItemKind::Window
			? QCoreApplication::translate("SlopStudioIdTech4Script", "Window %1 is never closed with }.").arg(outline.items[frame.item].name)
			: QCoreApplication::translate("SlopStudioIdTech4Script", "This block is never closed with }.");
		outline.diagnostics.push_back(makeDiagnostic("unclosed-brace", "error", message, open.line, open.column));
	}
	// Window names are looked up without regard to case, first match wins.
	QHash<QString, int> windowLines;
	for (const IdTech4GuiItem& item : std::as_const(outline.items)) {
		if (item.kind != IdTech4GuiItemKind::Window) {
			continue;
		}
		const QString key = item.name.toLower();
		const auto found = windowLines.constFind(key);
		if (found == windowLines.constEnd()) {
			windowLines.insert(key, item.line);
			continue;
		}
		outline.diagnostics.push_back(makeDiagnostic("duplicate-window", "warning",
			QCoreApplication::translate("SlopStudioIdTech4Script", "Another window is already named %1 (line %2); lookups by name find that one first.").arg(item.name).arg(*found),
			item.line, item.column));
	}
	std::stable_sort(outline.diagnostics.begin(), outline.diagnostics.end(), [](const IdTech4ScriptDiagnostic& left, const IdTech4ScriptDiagnostic& right) {
		return left.line != right.line ? left.line < right.line : left.column < right.column;
	});
	return outline;
}

QVector<IdTech4DefFrameCall> parseIdTech4DefFrameCalls(const QString& defText)
{
	QVector<IdTech4DefFrameCall> calls;
	if (!defText.contains(QStringLiteral("frame"), Qt::CaseInsensitive) || !defText.contains(QStringLiteral("call"), Qt::CaseInsensitive)) {
		return calls;
	}
	const IdTech4ScriptLexResult lexed = lexIdTech4Script(defText);
	const QVector<IdTech4ScriptToken>& tokens = lexed.tokens;
	const qsizetype count = tokens.size();
	const auto isPunct = [&](qsizetype i, const char* value) {
		return i < count && tokens[i].kind == Kind::Punctuation && tokens[i].text == QLatin1String(value);
	};
	const auto isNameWord = [&](qsizetype i, const char* value) {
		return i < count && tokens[i].kind == Kind::Name && tokens[i].text.compare(QLatin1String(value), Qt::CaseInsensitive) == 0;
	};
	struct Block {
		enum KindValue { Other, Model, Anim } kind = Other;
		QString name;
	};
	QVector<Block> stack;
	QString pendingModel;
	QString pendingAnim;
	for (qsizetype i = 0; i < count; ++i) {
		const IdTech4ScriptToken& tok = tokens[i];
		if (tok.kind == Kind::Punctuation) {
			if (tok.text == QStringLiteral("{")) {
				if (!pendingAnim.isEmpty()) {
					stack.push_back({Block::Anim, pendingAnim});
					pendingAnim.clear();
				} else if (!pendingModel.isEmpty()) {
					stack.push_back({Block::Model, pendingModel});
					pendingModel.clear();
				} else {
					stack.push_back({Block::Other, QString()});
				}
			} else if (tok.text == QStringLiteral("}")) {
				if (!stack.isEmpty()) {
					stack.removeLast();
				}
				pendingModel.clear();
				pendingAnim.clear();
			}
			continue;
		}
		if (stack.isEmpty() && isNameWord(i, "model") && i + 1 < count
			&& (tokens[i + 1].kind == Kind::Name || tokens[i + 1].kind == Kind::String)) {
			pendingModel = tokens[i + 1].text;
			pendingAnim.clear();
			++i;
			continue;
		}
		if (!stack.isEmpty() && stack.last().kind == Block::Model && isNameWord(i, "anim") && i + 1 < count
			&& (tokens[i + 1].kind == Kind::Name || tokens[i + 1].kind == Kind::String)) {
			pendingAnim = tokens[i + 1].text;
			++i;
			continue;
		}
		if (!stack.isEmpty() && isNameWord(i, "frame")) {
			// `frame 85 call map_airdefense1::cinNailed` or `frame 3496,3830,4130 call map_airdefense1::doHeartbeatSound`
			const int frameLine = tok.line;
			qsizetype j = i + 1;
			QStringList frameNumbers;
			while (j < count && tokens[j].line == frameLine) {
				if (tokens[j].kind == Kind::Number) {
					frameNumbers << tokens[j].text;
					++j;
					if (isPunct(j, ",")) {
						++j;
					}
				} else {
					break;
				}
			}
			if (!frameNumbers.isEmpty() && j < count && tokens[j].line == frameLine && isNameWord(j, "call")) {
				qsizetype fnPos = j + 1;
				if (fnPos < count && tokens[fnPos].line == frameLine && tokens[fnPos].kind == Kind::Name) {
					QString fnName = tokens[fnPos].text;
					const int fnCol = tokens[fnPos].column;
					while (fnPos + 2 < count && isPunct(fnPos + 1, "::") && tokens[fnPos + 2].kind == Kind::Name
						&& tokens[fnPos + 2].line == frameLine) {
						fnName += QStringLiteral("::") + tokens[fnPos + 2].text;
						fnPos += 2;
					}
					QString modelName;
					QString animName;
					for (const Block& b : std::as_const(stack)) {
						if (b.kind == Block::Model) {
							modelName = b.name;
						} else if (b.kind == Block::Anim) {
							animName = b.name;
						}
					}
					calls.push_back({modelName, animName, frameNumbers.join(QLatin1Char(',')), fnName, frameLine, fnCol});
					i = fnPos;
				}
			}
		}
	}
	return calls;
}

} // namespace slopstudio
