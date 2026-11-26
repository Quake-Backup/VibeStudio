#pragma once

// idTech4 declaration text: the `.def`, `.mtr`, `.skin`, `.sndshd` ... files
// Doom 3, Quake 4, Prey and The Dark Mod describe their game data in.
//
// Three layers, each shared by the Levels editor's entity catalogue
// (core/entity_definitions) and the Models page's Doom 3 actor import
// (core/model_doom3_entity_import):
// - tokens, read the way idLexer reads them with DECL_LEXER_FLAGS: `//` and
//   `/* */` comments, quoted strings with no escape characters (a backslash is
//   kept as written), strings joined across a lone backslash
//   (`"a" \ "b"` is `ab`), braces, and bare words;
// - declarations, found the way idDeclFile::LoadAndParse finds them:
//   `<type> <name> { ... }`, or `<name> { ... }` for the folder's default
//   type (entityDef for def/*.def), with the body's depth-one key/value pairs;
// - entityDef dictionaries, read the way idDeclEntityDef::Parse reads them:
//   quoted keys, a repeated key replacing the earlier value in place,
//   `classname` set to the declaration's name, and every key that starts with
//   `inherit` naming a parent whose keys fill in the ones the child lacks
//   (idDict::SetDefaults), parents in the order the child names them.
//
// Reference: id Software's DOOM-3 GPL source at a9c49da5
// (https://github.com/id-Software/DOOM-3), neo/idlib/Lexer.cpp
// (idLexer::ReadToken, idLexer::ReadString), neo/framework/DeclManager.h
// (DECL_LEXER_FLAGS), neo/framework/DeclManager.cpp (idDeclFile::LoadAndParse)
// and neo/framework/DeclEntityDef.cpp (idDeclEntityDef::Parse), GPL-3.0 or
// later with id's additional terms. Read for behaviour; the implementation is
// SlopStudio's own and no code was copied.

#include <QHash>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

struct IdTech4DeclToken {
	QString text;
	int line = 0;
	// Where the token starts in the text (its opening quote for a string) and
	// where it ends (past its closing quote, or the last string it joins).
	qsizetype offset = 0;
	bool quoted = false;
	qsizetype end = 0;
};

enum class IdTech4DeclProblemKind {
	// A quoted string runs to the end of the text.
	UnterminatedString,
	// A quoted string spans a line break, which idLexer refuses.
	NewlineInString,
	// A `/*` comment is never closed.
	UnterminatedComment,
	// A `\` between strings is not followed by another string.
	BrokenConcatenation,
	// The text holds more tokens than the reader's limit; the rest is ignored.
	TokenLimit,
};

struct IdTech4DeclProblem {
	IdTech4DeclProblemKind kind = IdTech4DeclProblemKind::UnterminatedString;
	int line = 0;
};

struct IdTech4DeclTokens {
	QVector<IdTech4DeclToken> tokens;
	QVector<IdTech4DeclProblem> problems;
};

// Every token of `text`. `maxTokens` bounds the work on hostile input.
[[nodiscard]] IdTech4DeclTokens tokenizeIdTech4Decls(const QString& text, qsizetype maxTokens = 4000000);

// One key/value pair at depth one of a declaration's body. `hasValue` is
// false when the key is followed by a brace or by the end of the text.
struct IdTech4DeclPair {
	IdTech4DeclToken key;
	IdTech4DeclToken value;
	bool hasValue = true;
};

struct IdTech4ParsedDecl {
	// The type word as written ("entityDef", "model", "articulatedFigure",
	// ...); empty when the declaration names no type and the folder's default
	// type applies.
	QString type;
	QString name;
	// The line of the declaration's first token.
	int line = 0;
	bool closed = true;
	// Depth-one pairs of the body in order; nested blocks are skipped.
	QVector<IdTech4DeclPair> pairs;
	// The line of the first nested `{` in the body, 0 when there is none.
	int nestedBlockLine = 0;

	// Whether this is an entityDef: typed `entityDef` (in any case), or untyped
	// where the default type is entityDef.
	[[nodiscard]] bool isEntityDef(bool defaultTypeIsEntityDef = true) const;
};

struct IdTech4ParsedDeclFile {
	QVector<IdTech4ParsedDecl> decls;
	QVector<IdTech4DeclProblem> problems;
	// The line of the first token outside any declaration that could not
	// start one (a stray word or string), 0 when there was none.
	int strayTokenLine = 0;
	// Lines of `{ ... }` blocks with no type or name before them.
	QVector<int> unnamedBlockLines;
};

// The declarations of one file's text.
[[nodiscard]] IdTech4ParsedDeclFile parseIdTech4DeclFile(const QString& text, qsizetype maxTokens = 4000000);

// Whether `text` holds an idTech4 declaration of a type Doom 3, Quake 4 or
// Prey registers (entityDef, model, articulatedFigure, material, skin,
// sound, table, fx, particle, mapDef, pda, email, video, audio, export ...)
// outside comments; with `acceptUntyped`, also an untyped `name { "key" ...`
// declaration, which a def/*.def file reads as an entityDef. `firstLine`
// receives the line of the first one. Reads at most `maxTokens` tokens.
[[nodiscard]] bool idTech4DeclTextLooksLikeDecls(const QString& text, int* firstLine = nullptr, bool acceptUntyped = false, qsizetype maxTokens = 200000);

// One entityDef's own dictionary, before inheritance.
struct IdTech4EntityDecl {
	QString name;
	// In idDict order: a key keeps the place it first appeared in, and a
	// repeated key replaces the value there (idDict::Set). Keys compare
	// without regard to case. `classname` is the declaration's name.
	QVector<QPair<QString, QString>> keys;
	QString sourcePath;
	int line = 0;
	// Doom 3 refuses a body whose keys are not all quoted strings, or that
	// holds a nested block, and keeps an empty default declaration in its
	// place (idDeclEntityDef::Parse calls MakeDefault). Such a declaration
	// has no keys but `classname`.
	bool defaulted = false;
	// Where the body went wrong, and the token found there.
	int problemLine = 0;
	QString problemToken;
	// Keys the body set more than once ("already defined" in Doom 3).
	QStringList repeatedKeys;
	// Keys with no value before the closing brace.
	QStringList keysWithoutValue;
	bool closed = true;

	[[nodiscard]] bool contains(const QString& key) const;
	// The value of `key` (without regard to case); a null string when the key
	// is missing, an empty one when it is set to "".
	[[nodiscard]] QString value(const QString& key) const;
};

// The entityDef dictionaries among a file's declarations, in file order.
[[nodiscard]] QVector<IdTech4EntityDecl> idTech4EntityDecls(const IdTech4ParsedDeclFile& file, const QString& sourcePath, bool defaultTypeIsEntityDef = true);

// One entityDef with its inheritance resolved.
struct IdTech4ResolvedEntityDecl {
	IdTech4EntityDecl decl;
	// Own keys first, then each parent's resolved keys the declaration lacks,
	// parent by parent; the `inherit` keys themselves are removed.
	QVector<QPair<QString, QString>> keys;
	// The parents the declaration names, in order.
	QStringList parents;
	// Parents no declaration defines.
	QStringList missingParents;
	// Parents skipped because they lead back to this declaration.
	QStringList cyclicParents;

	[[nodiscard]] bool contains(const QString& key) const;
	[[nodiscard]] QString value(const QString& key) const;
};

// Resolves `inherit` for every declaration. Names are unique in `decls`
// (without regard to case; the caller keeps the first of a name, as Doom 3's
// declaration manager does). The result keeps the input order.
[[nodiscard]] QVector<IdTech4ResolvedEntityDecl> resolveIdTech4EntityDecls(const QVector<IdTech4EntityDecl>& decls);

// Whether `key` is an inheritance key: any key that starts with `inherit`,
// as idDict::MatchPrefix("inherit") matches them.
[[nodiscard]] bool idTech4IsInheritKey(const QString& key);

} // namespace slopstudio
