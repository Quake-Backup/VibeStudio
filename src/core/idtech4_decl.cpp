#include "core/idtech4_decl.h"

#include <QSet>

#include <algorithm>

// Behaviour follows id Software's DOOM-3 GPL source at a9c49da5:
// neo/idlib/Lexer.cpp (idLexer::ReadToken and ReadString under
// DECL_LEXER_FLAGS from neo/framework/DeclManager.h), neo/framework/
// DeclManager.cpp (idDeclFile::LoadAndParse) and neo/framework/
// DeclEntityDef.cpp (idDeclEntityDef::Parse). GPL-3.0 or later with id's
// additional terms; read for behaviour, original implementation, no code
// copied. https://github.com/id-Software/DOOM-3

namespace slopstudio {

namespace {

constexpr int kMaxInheritDepth = 64;

bool isOpenBrace(const IdTech4DeclToken& token)
{
	return !token.quoted && token.text == QStringLiteral("{");
}

bool isCloseBrace(const IdTech4DeclToken& token)
{
	return !token.quoted && token.text == QStringLiteral("}");
}

bool isBrace(const IdTech4DeclToken& token)
{
	return isOpenBrace(token) || isCloseBrace(token);
}

bool startsComment(const QString& text, qsizetype index)
{
	return index + 1 < text.size() && text.at(index) == u'/' && (text.at(index + 1) == u'/' || text.at(index + 1) == u'*');
}

// Skips white space and comments from `index`, counting lines, as
// idLexer::ReadWhiteSpace does. Returns false at the end of the text.
bool skipSpaceAndComments(const QString& text, qsizetype& index, int& line, bool* unterminatedComment)
{
	while (index < text.size()) {
		const QChar c = text.at(index);
		if (c == u'\n') {
			++line;
			++index;
		} else if (c.isSpace()) {
			++index;
		} else if (index + 1 < text.size() && c == u'/' && text.at(index + 1) == u'/') {
			while (index < text.size() && text.at(index) != u'\n') {
				++index;
			}
		} else if (index + 1 < text.size() && c == u'/' && text.at(index + 1) == u'*') {
			index += 2;
			while (index + 1 < text.size() && !(text.at(index) == u'*' && text.at(index + 1) == u'/')) {
				if (text.at(index) == u'\n') {
					++line;
				}
				++index;
			}
			if (index + 1 >= text.size()) {
				if (unterminatedComment) {
					*unterminatedComment = true;
				}
				index = text.size();
				return false;
			}
			index += 2;
		} else {
			return true;
		}
	}
	return false;
}

int findKey(const QVector<QPair<QString, QString>>& keys, const QString& key)
{
	for (int index = 0; index < keys.size(); ++index) {
		if (keys.at(index).first.compare(key, Qt::CaseInsensitive) == 0) {
			return index;
		}
	}
	return -1;
}

// idDict::Set: a key keeps its place and takes the new value.
bool setKey(QVector<QPair<QString, QString>>& keys, const QString& key, const QString& value)
{
	const int existing = findKey(keys, key);
	if (existing >= 0) {
		keys[existing].second = value;
		return true;
	}
	keys.append({key, value});
	return false;
}

// The declaration types Doom 3's declaration manager and game register
// (DeclManager.cpp's RegisterDeclType calls and the game's "model" and
// "export"), with the Quake 4 and Prey additions seen in their .def files.
bool isKnownDeclType(const QString& word)
{
	static const QSet<QString> types = {
		QStringLiteral("entitydef"),
		QStringLiteral("mapdef"),
		QStringLiteral("model"),
		QStringLiteral("export"),
		QStringLiteral("articulatedfigure"),
		QStringLiteral("table"),
		QStringLiteral("material"),
		QStringLiteral("skin"),
		QStringLiteral("sound"),
		QStringLiteral("fx"),
		QStringLiteral("particle"),
		QStringLiteral("pda"),
		QStringLiteral("email"),
		QStringLiteral("video"),
		QStringLiteral("audio"),
		QStringLiteral("effect"),
		QStringLiteral("lipsync"),
		QStringLiteral("playback"),
		QStringLiteral("materialtype"),
	};
	return types.contains(word.toLower());
}

} // namespace

IdTech4DeclTokens tokenizeIdTech4Decls(const QString& text, qsizetype maxTokens)
{
	IdTech4DeclTokens result;
	int line = 1;
	bool unterminatedComment = false;
	qsizetype i = 0;
	while (i < text.size()) {
		if (maxTokens >= 0 && result.tokens.size() >= maxTokens) {
			result.problems.append({IdTech4DeclProblemKind::TokenLimit, line});
			break;
		}
		if (!skipSpaceAndComments(text, i, line, &unterminatedComment)) {
			break;
		}
		const QChar c = text.at(i);
		if (c == u'"') {
			// An empty "" value is a value, not a missing one, so the text
			// starts out empty rather than null.
			IdTech4DeclToken token {QLatin1String(""), line, i, true, i};
			bool newlineReported = false;
			while (true) {
				++i; // the opening quote
				while (i < text.size() && text.at(i) != u'"') {
					if (text.at(i) == u'\n') {
						++line;
						if (!newlineReported) {
							newlineReported = true;
							result.problems.append({IdTech4DeclProblemKind::NewlineInString, line - 1});
						}
					}
					token.text += text.at(i);
					++i;
				}
				if (i >= text.size()) {
					result.problems.append({IdTech4DeclProblemKind::UnterminatedString, token.line});
					break;
				}
				++i; // the closing quote
				// LEXFL_ALLOWBACKSLASHSTRINGCONCAT: "a" \ "b" reads as one string.
				qsizetype ahead = i;
				int aheadLine = line;
				if (!skipSpaceAndComments(text, ahead, aheadLine, nullptr) || text.at(ahead) != u'\\') {
					break;
				}
				++ahead;
				if (!skipSpaceAndComments(text, ahead, aheadLine, nullptr) || text.at(ahead) != u'"') {
					result.problems.append({IdTech4DeclProblemKind::BrokenConcatenation, aheadLine});
					i = ahead;
					line = aheadLine;
					break;
				}
				i = ahead;
				line = aheadLine;
			}
			token.end = i;
			result.tokens.append(token);
			continue;
		}
		if (c == u'{' || c == u'}') {
			result.tokens.append({QString(c), line, i, false, i + 1});
			++i;
			continue;
		}
		IdTech4DeclToken token {QString(), line, i, false, i};
		const qsizetype begin = i;
		while (i < text.size() && !text.at(i).isSpace() && text.at(i) != u'{' && text.at(i) != u'}' && text.at(i) != u'"' && !startsComment(text, i)) {
			++i;
		}
		token.text = text.mid(begin, i - begin);
		token.end = i;
		result.tokens.append(token);
	}
	if (unterminatedComment) {
		result.problems.append({IdTech4DeclProblemKind::UnterminatedComment, line});
	}
	return result;
}

bool IdTech4ParsedDecl::isEntityDef(bool defaultTypeIsEntityDef) const
{
	if (type.isEmpty()) {
		return defaultTypeIsEntityDef;
	}
	return type.compare(QStringLiteral("entityDef"), Qt::CaseInsensitive) == 0;
}

IdTech4ParsedDeclFile parseIdTech4DeclFile(const QString& text, qsizetype maxTokens)
{
	IdTech4ParsedDeclFile file;
	IdTech4DeclTokens lexed = tokenizeIdTech4Decls(text, maxTokens);
	file.problems = lexed.problems;
	const QVector<IdTech4DeclToken>& tokens = lexed.tokens;
	const qsizetype count = tokens.size();
	qsizetype i = 0;
	while (i < count) {
		const IdTech4DeclToken& head = tokens.at(i);
		if (isOpenBrace(head)) {
			// A block with no type or name: skipped whole, as Doom 3 skips it
			// with "Missing decl name".
			file.unnamedBlockLines.append(head.line);
			int depth = 0;
			for (; i < count; ++i) {
				if (isOpenBrace(tokens.at(i))) {
					++depth;
				} else if (isCloseBrace(tokens.at(i)) && --depth == 0) {
					++i;
					break;
				}
			}
			continue;
		}
		IdTech4ParsedDecl decl;
		qsizetype bodyStart = -1;
		if (!head.quoted && !isBrace(head)) {
			if (i + 1 < count && isOpenBrace(tokens.at(i + 1))) {
				decl.name = head.text;
				bodyStart = i + 1;
			} else if (i + 2 < count && !isBrace(tokens.at(i + 1)) && isOpenBrace(tokens.at(i + 2))) {
				decl.type = head.text;
				decl.name = tokens.at(i + 1).text;
				bodyStart = i + 2;
			}
		}
		if (bodyStart < 0) {
			if (file.strayTokenLine == 0) {
				file.strayTokenLine = head.line;
			}
			++i;
			continue;
		}
		decl.line = head.line;
		int depth = 0;
		qsizetype j = bodyStart;
		for (; j < count; ++j) {
			const IdTech4DeclToken& token = tokens.at(j);
			if (isOpenBrace(token)) {
				++depth;
				if (depth == 2 && decl.nestedBlockLine == 0) {
					decl.nestedBlockLine = token.line;
				}
			} else if (isCloseBrace(token)) {
				if (--depth == 0) {
					break;
				}
			} else if (depth == 1) {
				IdTech4DeclPair pair;
				pair.key = token;
				if (j + 1 >= count || isBrace(tokens.at(j + 1))) {
					pair.hasValue = false;
					decl.pairs.append(pair);
					continue;
				}
				pair.value = tokens.at(j + 1);
				decl.pairs.append(pair);
				++j;
			}
		}
		decl.closed = depth == 0;
		file.decls.append(decl);
		i = j + 1;
	}
	return file;
}

bool idTech4DeclTextLooksLikeDecls(const QString& text, int* firstLine, bool acceptUntyped, qsizetype maxTokens)
{
	const IdTech4DeclTokens lexed = tokenizeIdTech4Decls(text, maxTokens);
	const QVector<IdTech4DeclToken>& tokens = lexed.tokens;
	for (qsizetype i = 0; i + 2 < tokens.size(); ++i) {
		const IdTech4DeclToken& head = tokens.at(i);
		if (head.quoted || isBrace(head)) {
			continue;
		}
		if (acceptUntyped && isOpenBrace(tokens.at(i + 1)) && tokens.at(i + 2).quoted) {
			if (firstLine) {
				*firstLine = head.line;
			}
			return true;
		}
		if (isBrace(tokens.at(i + 1)) || !isOpenBrace(tokens.at(i + 2))) {
			continue;
		}
		if (isKnownDeclType(head.text)) {
			if (firstLine) {
				*firstLine = head.line;
			}
			return true;
		}
	}
	return false;
}

bool IdTech4EntityDecl::contains(const QString& key) const
{
	return findKey(keys, key) >= 0;
}

QString IdTech4EntityDecl::value(const QString& key) const
{
	const int index = findKey(keys, key);
	return index >= 0 ? keys.at(index).second : QString();
}

QVector<IdTech4EntityDecl> idTech4EntityDecls(const IdTech4ParsedDeclFile& file, const QString& sourcePath, bool defaultTypeIsEntityDef)
{
	QVector<IdTech4EntityDecl> result;
	for (const IdTech4ParsedDecl& decl : file.decls) {
		if (!decl.isEntityDef(defaultTypeIsEntityDef)) {
			continue;
		}
		IdTech4EntityDecl entity;
		entity.name = decl.name;
		entity.sourcePath = sourcePath;
		entity.line = decl.line;
		entity.closed = decl.closed;
		if (decl.nestedBlockLine > 0) {
			entity.defaulted = true;
			entity.problemLine = decl.nestedBlockLine;
			entity.problemToken = QStringLiteral("{");
		}
		for (const IdTech4DeclPair& pair : decl.pairs) {
			if (entity.defaulted) {
				break;
			}
			// idDeclEntityDef::Parse: "Expected quoted string" for any key
			// that is not one, and the whole declaration falls back to its
			// default.
			if (!pair.key.quoted) {
				entity.defaulted = true;
				entity.problemLine = pair.key.line;
				entity.problemToken = pair.key.text;
				break;
			}
			if (!pair.hasValue) {
				entity.keysWithoutValue.append(pair.key.text);
				continue;
			}
			if (setKey(entity.keys, pair.key.text, pair.value.text) && !entity.repeatedKeys.contains(pair.key.text, Qt::CaseInsensitive)) {
				entity.repeatedKeys.append(pair.key.text);
			}
		}
		if (entity.defaulted) {
			entity.keys.clear();
		}
		// "we always automatically set a classname key to our name"
		setKey(entity.keys, QStringLiteral("classname"), entity.name);
		result.append(entity);
	}
	return result;
}

bool IdTech4ResolvedEntityDecl::contains(const QString& key) const
{
	return findKey(keys, key) >= 0;
}

QString IdTech4ResolvedEntityDecl::value(const QString& key) const
{
	const int index = findKey(keys, key);
	return index >= 0 ? keys.at(index).second : QString();
}

bool idTech4IsInheritKey(const QString& key)
{
	return key.startsWith(QStringLiteral("inherit"), Qt::CaseInsensitive);
}

namespace {

enum class ResolveMark {
	Pending,
	Active,
	Done,
};

struct Resolver {
	const QVector<IdTech4EntityDecl>& decls;
	QHash<QString, int> index;
	QVector<ResolveMark> marks;
	QVector<IdTech4ResolvedEntityDecl> results;

	void resolve(int at, int depth)
	{
		if (marks.at(at) != ResolveMark::Pending) {
			return;
		}
		marks[at] = ResolveMark::Active;
		IdTech4ResolvedEntityDecl& result = results[at];
		result.decl = decls.at(at);
		QHash<QString, int> present;
		for (const QPair<QString, QString>& pair : decls.at(at).keys) {
			if (idTech4IsInheritKey(pair.first)) {
				result.parents.append(pair.second);
				continue;
			}
			present.insert(pair.first.toLower(), static_cast<int>(result.keys.size()));
			result.keys.append(pair);
		}
		for (const QString& parent : std::as_const(result.parents)) {
			const int parentAt = index.value(parent.toLower(), -1);
			if (parentAt < 0) {
				result.missingParents.append(parent);
				continue;
			}
			// A parent that leads back here, or a chain deeper than any real
			// declaration needs, contributes nothing.
			if (marks.at(parentAt) == ResolveMark::Active || depth >= kMaxInheritDepth) {
				result.cyclicParents.append(parent);
				continue;
			}
			resolve(parentAt, depth + 1);
			// idDict::SetDefaults: only the keys this declaration lacks.
			for (const QPair<QString, QString>& pair : std::as_const(results.at(parentAt).keys)) {
				const QString lower = pair.first.toLower();
				if (present.contains(lower)) {
					continue;
				}
				present.insert(lower, static_cast<int>(result.keys.size()));
				result.keys.append(pair);
			}
		}
		marks[at] = ResolveMark::Done;
	}
};

} // namespace

QVector<IdTech4ResolvedEntityDecl> resolveIdTech4EntityDecls(const QVector<IdTech4EntityDecl>& decls)
{
	Resolver resolver {decls, {}, QVector<ResolveMark>(decls.size(), ResolveMark::Pending), QVector<IdTech4ResolvedEntityDecl>(decls.size())};
	for (int at = 0; at < decls.size(); ++at) {
		resolver.index.insert(decls.at(at).name.toLower(), at);
	}
	for (int at = 0; at < decls.size(); ++at) {
		resolver.resolve(at, 0);
	}
	return resolver.results;
}

} // namespace slopstudio
