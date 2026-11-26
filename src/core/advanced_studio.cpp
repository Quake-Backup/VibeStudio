#include "core/advanced_studio.h"
#include "core/legacy_names.h"
#include "core/code_files.h"

#include "core/asset_tools.h"
#include "core/release_script_refs.h"
#include "core/script_tokenizer.h"
#include "core/text_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>
#include <QTimeZone>
#include <QUuid>

#include <algorithm>
#include <numeric>

namespace slopstudio {

namespace {

QString normalizedId(QString value)
{
	value = value.trimmed().toLower();
	value.replace('_', '-');
	return value;
}

QString normalizedVirtualPath(QString value)
{
	value = value.trimmed();
	value.replace('\\', '/');
	while (value.startsWith(QStringLiteral("./"))) {
		value.remove(0, 2);
	}
	return value;
}

QString sanitizePathToken(QString value)
{
	value = value.trimmed().toLower();
	value.replace(QRegularExpression(QStringLiteral("[^a-z0-9_/-]+")), QStringLiteral("-"));
	value.replace(QRegularExpression(QStringLiteral("-+")), QStringLiteral("-"));
	value = value.trimmed();
	if (value.isEmpty()) {
		return QStringLiteral("generated");
	}
	return value.left(48);
}

QString safeSpritePrefix(QString prefix)
{
	prefix = prefix.trimmed().toUpper();
	prefix.replace(QRegularExpression(QStringLiteral("[^A-Z0-9]")), QString());
	if (prefix.isEmpty()) {
		prefix = QStringLiteral("SPRT");
	}
	return prefix.leftJustified(4, QLatin1Char('X'), true).left(4);
}

QString safeShaderName(const QString& prompt)
{
	QString token = sanitizePathToken(prompt);
	token.replace(' ', '-');
	if (token.contains('/')) {
		token = QFileInfo(token).fileName();
	}
	return QStringLiteral("textures/slopstudio/%1").arg(token.isEmpty() ? QStringLiteral("generated") : token.left(32));
}

QString issueLine(const AdvancedStudioIssue& issue)
{
	return QStringLiteral("%1 [%2] %3%4")
		.arg(issue.severity, issue.code.isEmpty() ? QStringLiteral("note") : issue.code, issue.message)
		.arg(issue.line > 0 ? QCoreApplication::translate("SlopStudioAdvancedStudio", " (line %1)").arg(issue.line) : QString());
}

bool decodeTextFile(const QString& path, QString* out, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!out) {
		return false;
	}
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to open file.");
		}
		return false;
	}
	const QByteArray bytes = file.readAll();
	QStringDecoder decoder(QStringDecoder::Utf8);
	const QString decoded = decoder.decode(bytes);
	if (decoder.hasError()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "File is not valid UTF-8 text.");
		}
		return false;
	}
	*out = decoded;
	return true;
}

QString firstToken(const QString& line)
{
	const QString trimmed = line.trimmed();
	const int split = trimmed.indexOf(QRegularExpression(QStringLiteral("\\s+")));
	return split < 0 ? trimmed : trimmed.left(split);
}

QString directiveTail(const QString& line)
{
	const QString trimmed = line.trimmed();
	const QString token = firstToken(trimmed);
	return trimmed.mid(token.size()).trimmed();
}

bool shaderDirectiveLooksTexture(const QString& token)
{
	const QString normalized = normalizedId(token);
	return normalized == QStringLiteral("map")
		|| normalized == QStringLiteral("clampmap")
		|| normalized == QStringLiteral("animmap")
		|| normalized == QStringLiteral("videomap")
		|| normalized == QStringLiteral("qer-editorimage")
		|| normalized == QStringLiteral("q3map-lightimage")
		|| normalized == QStringLiteral("skyparms");
}

QStringList shaderDirectiveArguments(const QString& tail)
{
	QStringList arguments;
	static const QRegularExpression words(QStringLiteral("\"([^\"]*)\"|([^\\s]+)"));
	auto word = words.globalMatch(tail);
	while (word.hasNext()) {
		const auto match = word.next();
		arguments << (match.capturedStart(1) >= 0 ? match.captured(1) : match.captured(2));
	}
	return arguments;
}

QStringList textureReferencesFromDirective(const QString& line)
{
	QStringList references;
	const QString token = normalizedId(firstToken(line));
	if (!shaderDirectiveLooksTexture(token)) {
		return references;
	}
	const QString tail = directiveTail(line);
	const QStringList arguments = shaderDirectiveArguments(tail);
	// Quake III Shader Manual revision 12, sections 3.1 and 4.6:
	// https://icculus.org/gtkradiant/documentation/Q3AShader_Manual/index.htm
	// skyParms names six faces per environment box; '-' means no box.
	if (token == QStringLiteral("skyparms")) {
		const QStringList& parts = arguments;
		for (int index : {0, 2}) {
			QString base = parts.value(index);
			if (base.startsWith(QLatin1Char('"')) && base.endsWith(QLatin1Char('"'))) {
				base = base.mid(1, base.size() - 2);
			}
			if (base.isEmpty() || base == QStringLiteral("-")) { continue; }
			for (const QString& face : {QStringLiteral("rt"), QStringLiteral("lf"), QStringLiteral("ft"), QStringLiteral("bk"), QStringLiteral("up"), QStringLiteral("dn")}) {
				references << normalizedVirtualPath(base + QLatin1Char('_') + face + QStringLiteral(".tga"));
			}
		}
		return references;
	}
	if (token == QStringLiteral("animmap")) {
		QStringList parts = arguments;
		if (!parts.isEmpty()) {
			bool speedOk = false;
			parts.first().toDouble(&speedOk);
			if (speedOk) {
				parts.removeFirst();
			}
		}
		for (const QString& part : parts) {
			if (!part.startsWith('$')) {
				references << normalizedVirtualPath(part);
			}
		}
		return references;
	}
	if (!arguments.value(0).startsWith('$') && !arguments.value(0).isEmpty()) {
		references << normalizedVirtualPath(arguments.first());
	}
	return references;
}

void appendUnique(QStringList* list, const QString& value)
{
	if (!list || value.trimmed().isEmpty()) {
		return;
	}
	if (!list->contains(value)) {
		list->push_back(value);
	}
}

void setStageDirectiveValue(ShaderStage* stage, const QString& directive, const QString& value)
{
	if (!stage) {
		return;
	}
	const QString normalized = normalizedId(directive);
	if (normalized == QStringLiteral("map") || normalized == QStringLiteral("clampmap")) {
		stage->mapDirective = value;
		stage->textureReferences = textureReferencesFromDirective(QStringLiteral("map %1").arg(value));
	} else if (normalized == QStringLiteral("blendfunc")) {
		stage->blendFunc = value;
	} else if (normalized == QStringLiteral("rgbgen")) {
		stage->rgbGen = value;
	} else if (normalized == QStringLiteral("alphagen")) {
		stage->alphaGen = value;
	} else if (normalized == QStringLiteral("tcmod")) {
		stage->tcMod = value;
	}

	bool replaced = false;
	for (QString& line : stage->directives) {
		if (normalizedId(firstToken(line)) == normalized) {
			line = QStringLiteral("%1 %2").arg(directive.trimmed(), value.trimmed()).trimmed();
			replaced = true;
			break;
		}
	}
	if (!replaced) {
		stage->directives << QStringLiteral("%1 %2").arg(directive.trimmed(), value.trimmed()).trimmed();
	}
}

QStringList stageTextLines(const ShaderStage& stage)
{
	QStringList lines;
	lines << QStringLiteral("\t{");
	QStringList directives = stage.directives;
	if (directives.isEmpty()) {
		if (!stage.mapDirective.isEmpty()) {
			directives << QStringLiteral("map %1").arg(stage.mapDirective);
		}
		if (!stage.blendFunc.isEmpty()) {
			directives << QStringLiteral("blendFunc %1").arg(stage.blendFunc);
		}
		if (!stage.rgbGen.isEmpty()) {
			directives << QStringLiteral("rgbGen %1").arg(stage.rgbGen);
		}
		if (!stage.alphaGen.isEmpty()) {
			directives << QStringLiteral("alphaGen %1").arg(stage.alphaGen);
		}
		if (!stage.tcMod.isEmpty()) {
			directives << QStringLiteral("tcMod %1").arg(stage.tcMod);
		}
	}
	for (const QString& directive : directives) {
		lines << QStringLiteral("\t\t%1").arg(directive.trimmed());
	}
	lines << QStringLiteral("\t}");
	return lines;
}

QString languageForExtension(const QString& suffix)
{
	const QString ext = suffix.toLower();
	if (ext == QStringLiteral("qc") || ext == QStringLiteral("qh")) {
		return QStringLiteral("quakec");
	}
	if (ext == QStringLiteral("c") || ext == QStringLiteral("cc") || ext == QStringLiteral("cpp") || ext == QStringLiteral("h") || ext == QStringLiteral("hpp")
		|| ext == QStringLiteral("cxx") || ext == QStringLiteral("hh") || ext == QStringLiteral("hxx") || ext == QStringLiteral("inl")) {
		return QStringLiteral("cpp");
	}
	if (ext == QStringLiteral("shader")) {
		return QStringLiteral("idtech3-shader");
	}
	if (ext == QStringLiteral("def") || ext == QStringLiteral("ent") || ext == QStringLiteral("fgd")) {
		return QStringLiteral("entity-definition");
	}
	if (ext == QStringLiteral("cfg") || ext == QStringLiteral("rc") || ext == QStringLiteral("arena") || ext == QStringLiteral("skin") || ext == QStringLiteral("bot")
		|| ext == QStringLiteral("menu")) {
		return QStringLiteral("idtech-config");
	}
	if (ext == QStringLiteral("acs") || ext == QStringLiteral("dec") || ext == QStringLiteral("zs") || ext == QStringLiteral("zsc")) {
		return QStringLiteral("zdoom-script");
	}
	if (ext == QStringLiteral("script") || ext == QStringLiteral("gui") || ext == QStringLiteral("mtr")) {
		return QStringLiteral("idtech4-script");
	}
	if (ext == QStringLiteral("json")) {
		return QStringLiteral("json");
	}
	if (ext == QStringLiteral("meson")) {
		return QStringLiteral("meson");
	}
	return QStringLiteral("text");
}

QStringList defaultCodeExtensions()
{
	return {
		QStringLiteral("qc"),
		QStringLiteral("qh"),
		QStringLiteral("c"),
		QStringLiteral("cc"),
		QStringLiteral("cpp"),
		QStringLiteral("cxx"),
		QStringLiteral("h"),
		QStringLiteral("hh"),
		QStringLiteral("hpp"),
		QStringLiteral("hxx"),
		QStringLiteral("inl"),
		QStringLiteral("shader"),
		QStringLiteral("def"),
		QStringLiteral("ent"),
		QStringLiteral("fgd"),
		QStringLiteral("cfg"),
		QStringLiteral("rc"),
		QStringLiteral("arena"),
		QStringLiteral("skin"),
		QStringLiteral("menu"),
		QStringLiteral("bot"),
		QStringLiteral("acs"),
		QStringLiteral("dec"),
		QStringLiteral("zs"),
		QStringLiteral("zsc"),
		QStringLiteral("script"),
		QStringLiteral("gui"),
		QStringLiteral("mtr"),
		QStringLiteral("json"),
		QStringLiteral("meson"),
		QStringLiteral("txt"),
	};
}

// Files the default index reads by name: QuakeC progs lists, and ZDoom's
// DECORATE, ZSCRIPT, SNDINFO, MAPINFO and ZMAPINFO lumps with no extension.
bool isNamedCodeSource(const QFileInfo& info)
{
	const QString name = info.fileName().toLower();
	if (name == QStringLiteral("progs.src") || name == QStringLiteral("csprogs.src") || name == QStringLiteral("menu.src")) {
		return true;
	}
	return info.suffix().isEmpty() && !scriptLanguageForLump(info.fileName()).isEmpty();
}

bool shouldSkipSourceDirectory(const QString& path)
{
	return isExcludedCodeDirectory(path);
}

QString relativeToRoot(const QString& rootPath, const QString& filePath)
{
	QString relative = QDir(rootPath).relativeFilePath(filePath);
	relative.replace('\\', '/');
	return relative;
}

// --- Symbols -------------------------------------------------------------------
//
// Each language's declarations are read from tokens (core/script_tokenizer.h),
// so a comment, a string, a function body or a preprocessor condition never
// yields a symbol, and a declaration may span lines.
//
// Format knowledge: QuakeC from the Quake GPL release's progs (defs.qc and the
// qcc grammar in qcc/pr_comp.c) and FTEQCC's documentation; C from the
// language; Quake III menus from code/ui/ui_shared.c; ZDoom's DECORATE,
// ZScript, SNDINFO, MAPINFO and ACS from the ZDoom wiki; Radiant .def QUAKED
// comments and Valve's FGD from the editors' documentation; Doom 3 scripts and
// GUIs from the Doom 3 GPL release (neo/game/script and neo/ui).

constexpr int kMaximumSymbolLine = 8192;
constexpr qsizetype kMaximumSignature = 240;
constexpr qsizetype kMaximumDocumentation = 2000;

enum class SymbolLanguage {
	None,
	QuakeC,
	C,
	Acs,
	IdScript,
	IdGui,
	Shader,
	EntityDef,
	Fgd,
	Config,
	Menu,
	InfoBlock,
	Decorate,
	ZScript,
	SndInfo,
	MapInfo,
};

SymbolLanguage symbolLanguageForPath(const QString& filePath)
{
	static const QHash<QString, SymbolLanguage> bySuffix {
		{QStringLiteral("qc"), SymbolLanguage::QuakeC}, {QStringLiteral("qh"), SymbolLanguage::QuakeC},
		{QStringLiteral("c"), SymbolLanguage::C}, {QStringLiteral("cc"), SymbolLanguage::C}, {QStringLiteral("cpp"), SymbolLanguage::C},
		{QStringLiteral("cxx"), SymbolLanguage::C}, {QStringLiteral("h"), SymbolLanguage::C}, {QStringLiteral("hh"), SymbolLanguage::C},
		{QStringLiteral("hpp"), SymbolLanguage::C}, {QStringLiteral("hxx"), SymbolLanguage::C}, {QStringLiteral("inl"), SymbolLanguage::C},
		{QStringLiteral("acs"), SymbolLanguage::Acs}, {QStringLiteral("script"), SymbolLanguage::IdScript}, {QStringLiteral("gui"), SymbolLanguage::IdGui},
		{QStringLiteral("shader"), SymbolLanguage::Shader}, {QStringLiteral("mtr"), SymbolLanguage::Shader},
		{QStringLiteral("def"), SymbolLanguage::EntityDef}, {QStringLiteral("fgd"), SymbolLanguage::Fgd},
		{QStringLiteral("cfg"), SymbolLanguage::Config}, {QStringLiteral("rc"), SymbolLanguage::Config},
		{QStringLiteral("menu"), SymbolLanguage::Menu}, {QStringLiteral("arena"), SymbolLanguage::InfoBlock}, {QStringLiteral("bot"), SymbolLanguage::InfoBlock},
		{QStringLiteral("dec"), SymbolLanguage::Decorate}, {QStringLiteral("zs"), SymbolLanguage::ZScript}, {QStringLiteral("zsc"), SymbolLanguage::ZScript},
	};
	const QFileInfo info(filePath);
	const QString suffix = info.suffix().toLower();
	// ZDoom reads DECORATE, ZSCRIPT, SNDINFO, MAPINFO and ZMAPINFO by the name
	// before the first dot: a lump, or a file such as decorate.txt.
	if (suffix.isEmpty() || suffix == QStringLiteral("txt") || suffix == QStringLiteral("lmp")) {
		const QString lump = scriptLanguageForLump(info.fileName().section(QLatin1Char('.'), 0, 0));
		if (lump == QStringLiteral("decorate")) { return SymbolLanguage::Decorate; }
		if (lump == QStringLiteral("zscript")) { return SymbolLanguage::ZScript; }
		if (lump == QStringLiteral("sndinfo")) { return SymbolLanguage::SndInfo; }
		if (lump == QStringLiteral("mapinfo")) { return SymbolLanguage::MapInfo; }
	}
	return bySuffix.value(suffix, SymbolLanguage::None);
}

// A comment beside the code, for documentation.
struct SymbolComment {
	int line = 0;
	int endLine = 0;
	int column = 0;
	// Code precedes it on its line: it documents that line, not the next.
	bool trailing = false;
	QString text;
};

struct SymbolTokens {
	// Code tokens: neither comments nor directives.
	QVector<ScriptToken> code;
	QVector<ScriptToken> directives;
	QVector<SymbolComment> comments;
	// A comment on lines of its own, by the line it ends on.
	QHash<int, int> leadingEndingAt;
	// A comment after code, by its line.
	QHash<int, int> trailingOn;
};

SymbolTokens symbolTokens(const QString& text, const ScriptTokenOptions& options)
{
	SymbolTokens tokens;
	ScriptLexer lexer(text, options);
	ScriptLexeme lexeme;
	int lastCodeLine = 0;
	while (lexer.next(&lexeme)) {
		if (lexeme.kind == ScriptToken::Comment) {
			SymbolComment comment;
			comment.line = lexeme.line;
			comment.column = lexeme.column;
			comment.text = lexer.text(lexeme);
			comment.endLine = lexeme.line + int(comment.text.count(QLatin1Char('\n')));
			comment.trailing = lastCodeLine == lexeme.line;
			const int index = int(tokens.comments.size());
			if (comment.trailing) {
				if (!tokens.trailingOn.contains(comment.line)) { tokens.trailingOn.insert(comment.line, index); }
			} else {
				tokens.leadingEndingAt.insert(comment.endLine, index);
			}
			tokens.comments.push_back(comment);
			continue;
		}
		ScriptToken token {lexeme.kind, lexer.text(lexeme), lexeme.line, lexeme.column, lexeme.offset, lexeme.length, lexeme.unterminated};
		lastCodeLine = lexeme.line + int(token.text.count(QLatin1Char('\n')));
		if (lexeme.kind == ScriptToken::Directive || lexeme.kind == ScriptToken::Include) {
			tokens.directives.push_back(token);
		} else {
			tokens.code.push_back(token);
		}
	}
	return tokens;
}

// Lines that say nothing (rules of '=' or '*') are left out.
QString cleanedDocumentation(const QString& text)
{
	QStringList kept;
	for (const QString& line : text.split(QLatin1Char('\n'))) {
		const QString trimmed = line.trimmed();
		if (std::any_of(trimmed.cbegin(), trimmed.cend(), [](QChar ch) { return ch.isLetterOrNumber(); })) {
			kept << trimmed;
		}
	}
	QString joined = kept.join(QLatin1Char('\n'));
	if (joined.size() > kMaximumDocumentation) {
		joined = joined.left(kMaximumDocumentation - 1) + QChar(0x2026);
	}
	return joined;
}

// The comment block on the lines just above `firstLine` (consecutive //
// lines, or one block comment), or else the comment after the code on
// `lastLine`.
QString documentationFor(const SymbolTokens& tokens, int firstLine, int lastLine)
{
	QStringList blocks;
	int line = firstLine - 1;
	while (blocks.size() < 64) {
		const auto found = tokens.leadingEndingAt.constFind(line);
		if (found == tokens.leadingEndingAt.cend()) { break; }
		const SymbolComment& comment = tokens.comments[*found];
		const bool lineComment = comment.text.startsWith(QLatin1String("//"));
		if (!blocks.isEmpty() && !lineComment) { break; }
		blocks.prepend(scriptCommentBody(comment.text));
		if (!lineComment) { break; }
		line = comment.line - 1;
	}
	if (blocks.isEmpty()) {
		const auto trailing = tokens.trailingOn.constFind(lastLine);
		if (trailing != tokens.trailingOn.cend()) { blocks << scriptCommentBody(tokens.comments[*trailing].text); }
	}
	return cleanedDocumentation(blocks.join(QLatin1Char('\n')));
}

// A declaration's text on one line.
QString oneLine(const QString& text)
{
	QString line = text.simplified();
	if (line.size() > kMaximumSignature) {
		line = line.left(kMaximumSignature - 1) + QChar(0x2026);
	}
	return line;
}

QString sourceSpan(const QString& text, const ScriptToken& first, const ScriptToken& last)
{
	const qsizetype end = last.offset + last.length;
	return first.offset <= end ? oneLine(text.mid(first.offset, end - first.offset)) : QString();
}

class SymbolScan {
public:
	SymbolScan(const QString& text, const QString& filePath, const QString& relativePath)
		: m_text(text), m_filePath(filePath), m_relativePath(relativePath)
	{
	}

	[[nodiscard]] const QString& text() const { return m_text; }

	CodeSymbol& add(const QString& kind, const QString& name, int line, int column)
	{
		CodeSymbol symbol;
		symbol.name = name;
		symbol.kind = kind;
		symbol.filePath = m_filePath;
		symbol.relativePath = m_relativePath;
		symbol.line = line;
		symbol.column = std::max(1, column);
		m_symbols.push_back(symbol);
		return m_symbols.last();
	}

	CodeSymbol& add(const QString& kind, const ScriptToken& name)
	{
		return add(kind, name.text, name.line, name.column);
	}

	QVector<CodeSymbol>& symbols() { return m_symbols; }

private:
	const QString& m_text;
	const QString& m_filePath;
	const QString& m_relativePath;
	QVector<CodeSymbol> m_symbols;
};

// The token closing the brace at `open`. A brace never closed, as while a
// function is being typed, ends before the next line that starts at the left
// margin, where the next declaration usually begins, so the symbols after it
// still count; failing that, at the last token.
qsizetype matchingBrace(const QVector<ScriptToken>& code, qsizetype open)
{
	int depth = 0;
	qsizetype recovery = -1;
	for (qsizetype i = open; i < code.size(); ++i) {
		if (code[i].is('{')) {
			++depth;
		} else if (code[i].is('}') && --depth == 0) {
			return i;
		}
		if (recovery < 0 && i > open && code[i].column == 1 && code[i].line > code[open].line && !code[i].is('}')) {
			recovery = i;
		}
	}
	return recovery > 0 ? recovery - 1 : code.size() - 1;
}

// The token closing the bracket at `open` ('(' or '['), within `end`.
qsizetype matchingBracket(const QVector<ScriptToken>& code, qsizetype open, qsizetype end)
{
	const char opening = code[open].is('[') ? '[' : '(';
	const char closing = opening == '[' ? ']' : ')';
	int depth = 0;
	for (qsizetype i = open; i < end; ++i) {
		if (code[i].is(opening)) {
			++depth;
		} else if (code[i].is(closing) && --depth == 0) {
			return i;
		}
	}
	return end - 1;
}

bool isIdentifierWord(const ScriptToken& token)
{
	return token.kind == ScriptToken::Word && !token.text.isEmpty();
}

// `#define NAME` (and ACS's `#libdefine NAME`): a macro. QuakeC `$frame a b`
// lines: frame macros, one per name.
void scanDirectiveSymbols(SymbolScan& scan, const SymbolTokens& tokens)
{
	static const QRegularExpression define(QStringLiteral(R"(^#\s*(?:define|libdefine)\s+([A-Za-z_][A-Za-z0-9_]*))"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression frame(QStringLiteral(R"(^\$frame\b)"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression frameName(QStringLiteral(R"([A-Za-z0-9_]+)"));
	for (const ScriptToken& directive : tokens.directives) {
		if (directive.kind != ScriptToken::Directive) { continue; }
		if (const QRegularExpressionMatch match = define.match(directive.text); match.hasMatch()) {
			CodeSymbol& symbol = scan.add(QStringLiteral("macro"), match.captured(1), directive.line, directive.column + int(match.capturedStart(1)));
			symbol.signature = oneLine(QString(directive.text).replace(QStringLiteral("\\\n"), QStringLiteral(" ")));
			symbol.documentation = documentationFor(tokens, directive.line, directive.line);
			continue;
		}
		if (const QRegularExpressionMatch match = frame.match(directive.text); match.hasMatch()) {
			QString names = directive.text;
			const qsizetype comment = names.indexOf(QLatin1String("//"));
			if (comment >= 0) { names.truncate(comment); }
			QRegularExpressionMatchIterator each = frameName.globalMatch(names, match.capturedEnd(0));
			while (each.hasNext()) {
				const QRegularExpressionMatch name = each.next();
				CodeSymbol& symbol = scan.add(QStringLiteral("frame"), name.captured(0), directive.line, directive.column + int(name.capturedStart(0)));
				symbol.signature = QStringLiteral("$frame ") + name.captured(0);
			}
		}
	}
}

// --- QuakeC -------------------------------------------------------------------

const QSet<QString>& quakeCReservedWords()
{
	static const QSet<QString> words {
		QStringLiteral("if"), QStringLiteral("else"), QStringLiteral("while"), QStringLiteral("do"), QStringLiteral("for"), QStringLiteral("switch"),
		QStringLiteral("case"), QStringLiteral("default"), QStringLiteral("return"), QStringLiteral("break"), QStringLiteral("continue"),
		QStringLiteral("local"), QStringLiteral("sizeof"), QStringLiteral("void"), QStringLiteral("float"), QStringLiteral("vector"),
		QStringLiteral("string"), QStringLiteral("entity"), QStringLiteral("int"), QStringLiteral("integer"), QStringLiteral("var"),
		QStringLiteral("const"), QStringLiteral("static"), QStringLiteral("nonstatic"), QStringLiteral("noref"), QStringLiteral("nosave"),
		QStringLiteral("shared"), QStringLiteral("typedef"), QStringLiteral("struct"), QStringLiteral("union"), QStringLiteral("enum"),
		QStringLiteral("enumflags"), QStringLiteral("class"), QStringLiteral("goto"), QStringLiteral("state"), QStringLiteral("not"),
		QStringLiteral("inline"), QStringLiteral("__variant"), QStringLiteral("__accumulate"), QStringLiteral("__wrap"), QStringLiteral("__weak"),
		QStringLiteral("__unused"), QStringLiteral("__used"), QStringLiteral("strip"), QStringLiteral("__inline"), QStringLiteral("extern"),
	};
	return words;
}

bool isQuakeCQualifier(const ScriptToken& token)
{
	static const QSet<QString> qualifiers {
		QStringLiteral("var"), QStringLiteral("const"), QStringLiteral("static"), QStringLiteral("nonstatic"), QStringLiteral("noref"),
		QStringLiteral("nosave"), QStringLiteral("shared"), QStringLiteral("local"), QStringLiteral("inline"), QStringLiteral("__inline"),
		QStringLiteral("__accumulate"), QStringLiteral("__wrap"), QStringLiteral("__weak"), QStringLiteral("__unused"), QStringLiteral("__used"),
		QStringLiteral("strip"), QStringLiteral("extern"),
	};
	return token.kind == ScriptToken::Word && qualifiers.contains(token.text.toLower());
}

bool isQuakeCName(const ScriptToken& token)
{
	return isIdentifierWord(token) && !quakeCReservedWords().contains(token.text.toLower());
}

// One QuakeC declaration ending in ';' at file scope, tokens [begin, end).
void quakeCDeclaration(SymbolScan& scan, const SymbolTokens& tokens, qsizetype begin, qsizetype end)
{
	const QVector<ScriptToken>& code = tokens.code;
	qsizetype k = begin;
	bool isVar = false;
	bool isConst = false;
	while (k < end && isQuakeCQualifier(code[k])) {
		isVar |= code[k].text.compare(QLatin1String("var"), Qt::CaseInsensitive) == 0;
		isConst |= code[k].text.compare(QLatin1String("const"), Qt::CaseInsensitive) == 0;
		++k;
	}
	if (k >= end) { return; }
	const ScriptToken& first = code[begin];
	const auto document = [&](CodeSymbol& symbol, const ScriptToken& last) {
		symbol.documentation = documentationFor(tokens, first.line, last.line);
	};
	if (code[k].word("typedef")) {
		for (qsizetype j = end - 1; j > k; --j) {
			if (isQuakeCName(code[j])) {
				CodeSymbol& symbol = scan.add(QStringLiteral("type"), code[j]);
				symbol.signature = sourceSpan(scan.text(), first, code[end - 1]);
				document(symbol, code[j]);
				break;
			}
		}
		return;
	}
	// .TYPE[(params)] NAME {, NAME}; declares entity fields.
	if (code[k].is('.')) {
		qsizetype j = k;
		while (j < end && code[j].is('.')) { ++j; }
		if (j >= end || !isIdentifierWord(code[j])) { return; }
		++j;
		if (j < end && code[j].is('(')) { j = matchingBracket(code, j, end) + 1; }
		const qsizetype typeEnd = j;
		const QString type = typeEnd > k ? sourceSpan(scan.text(), code[k], code[typeEnd - 1]) : QString();
		while (j < end && isQuakeCName(code[j])) {
			CodeSymbol& symbol = scan.add(QStringLiteral("field"), code[j]);
			symbol.signature = oneLine(type + QLatin1Char(' ') + code[j].text);
			document(symbol, code[j]);
			++j;
			if (j < end && code[j].is('[')) { j = matchingBracket(code, j, end) + 1; }
			if (j >= end || !code[j].is(',')) { break; }
			++j;
		}
		return;
	}
	if (!isIdentifierWord(code[k])) { return; }
	const qsizetype typeAt = k++;
	const auto isBuiltin = [&](qsizetype at) {
		return at + 1 < end && code[at].is('=') && code[at + 1].is('#');
	};
	const auto builtinNumber = [&](qsizetype at) {
		return at + 2 < end && code[at + 2].kind == ScriptToken::Number ? code[at + 2].text.toInt() : 0;
	};
	// TYPE(params) NAME: a function type. `= #N` makes it a builtin; without a
	// value it is a prototype, unless `var` makes it a function variable.
	if (k < end && code[k].is('(')) {
		qsizetype j = matchingBracket(code, k, end) + 1;
		const QString type = sourceSpan(scan.text(), code[typeAt], code[j - 1]);
		while (j < end && isQuakeCName(code[j])) {
			const ScriptToken& name = code[j];
			++j;
			if (isBuiltin(j)) {
				CodeSymbol& symbol = scan.add(QStringLiteral("builtin"), name);
				symbol.builtinNumber = builtinNumber(j);
				symbol.signature = oneLine(type + QLatin1Char(' ') + name.text + QStringLiteral(" = #") + QString::number(symbol.builtinNumber));
				document(symbol, name);
				return;
			}
			CodeSymbol& symbol = scan.add(isVar ? QStringLiteral("global") : QStringLiteral("prototype"), name);
			symbol.signature = oneLine(type + QLatin1Char(' ') + name.text);
			document(symbol, name);
			while (j < end && !code[j].is(',')) { ++j; }
			if (j >= end) { break; }
			++j;
		}
		return;
	}
	if (k >= end || !isQuakeCName(code[k])) { return; }
	// TYPE NAME(params) [= #N]: the C-like form FTEQCC also reads.
	if (k + 1 < end && code[k + 1].is('(')) {
		const ScriptToken& name = code[k];
		const qsizetype close = matchingBracket(code, k + 1, end);
		const bool builtin = isBuiltin(close + 1);
		CodeSymbol& symbol = scan.add(builtin ? QStringLiteral("builtin") : QStringLiteral("prototype"), name);
		symbol.builtinNumber = builtin ? builtinNumber(close + 1) : 0;
		symbol.signature = sourceSpan(scan.text(), code[typeAt], code[close])
			+ (builtin ? QStringLiteral(" = #") + QString::number(symbol.builtinNumber) : QString());
		document(symbol, name);
		return;
	}
	// TYPE NAME [= value] {, NAME [= value]}: globals, constants when given a
	// value (QuakeC's initialised globals are constants unless declared var).
	const QString type = code[typeAt].text;
	qsizetype j = k;
	while (j < end && isQuakeCName(code[j])) {
		const ScriptToken& name = code[j];
		++j;
		if (j < end && code[j].is('[')) { j = matchingBracket(code, j, end) + 1; }
		QString value;
		bool initialised = false;
		if (j < end && code[j].is('=')) {
			initialised = true;
			const qsizetype valueStart = ++j;
			int depth = 0;
			while (j < end && !(depth == 0 && code[j].is(','))) {
				depth += code[j].is('(') || code[j].is('[') || code[j].is('{') ? 1 : code[j].is(')') || code[j].is(']') || code[j].is('}') ? -1 : 0;
				++j;
			}
			if (j > valueStart) { value = sourceSpan(scan.text(), code[valueStart], code[j - 1]); }
		}
		CodeSymbol& symbol = scan.add((initialised && !isVar) || isConst ? QStringLiteral("constant") : QStringLiteral("global"), name);
		symbol.signature = oneLine(type + QLatin1Char(' ') + name.text + (value.isEmpty() ? QString() : QStringLiteral(" = ") + value));
		document(symbol, name);
		if (j >= end || !code[j].is(',')) { break; }
		++j;
	}
}

enum class QuakeCBrace { Unknown, Function, Enum, Initializer };

// What a '{' at file scope opens, from the statement before it: a function
// body (`TYPE(params) NAME = [frame, next] {` or `TYPE NAME(params) {`), an
// enum, or an initialiser.
QuakeCBrace quakeCBraceKind(const QVector<ScriptToken>& code, qsizetype begin, qsizetype brace, qsizetype* nameAt)
{
	qsizetype k = begin;
	while (k < brace && isQuakeCQualifier(code[k])) { ++k; }
	if (k >= brace) { return QuakeCBrace::Unknown; }
	if (code[k].word("enum") || code[k].word("enumflags")) { return QuakeCBrace::Enum; }
	// After the name only `=` and a [frame, next] group may come.
	const auto bodyFollows = [&](qsizetype at) {
		if (at < brace && code[at].is('=')) { ++at; }
		if (at < brace && code[at].is('[')) { at = matchingBracket(code, at, brace) + 1; }
		return at == brace;
	};
	if (isIdentifierWord(code[k]) && k + 1 < brace && code[k + 1].is('(')) {
		const qsizetype at = matchingBracket(code, k + 1, brace) + 1;
		if (at < brace && isQuakeCName(code[at]) && bodyFollows(at + 1)) {
			*nameAt = at;
			return QuakeCBrace::Function;
		}
	}
	if (isIdentifierWord(code[k]) && k + 2 < brace && isQuakeCName(code[k + 1]) && code[k + 2].is('(')) {
		if (bodyFollows(matchingBracket(code, k + 2, brace) + 1)) {
			*nameAt = k + 1;
			return QuakeCBrace::Function;
		}
	}
	for (qsizetype i = k; i < brace; ++i) {
		if (code[i].is('=')) { return QuakeCBrace::Initializer; }
	}
	return QuakeCBrace::Unknown;
}

// The name a /*QUAKED name ...*/ comment gives, and where it is in the text.
QString quakedName(const QString& comment, qsizetype* at)
{
	static const QRegularExpression quaked(QStringLiteral(R"(^/\*\s*QUAKED\s+([A-Za-z0-9_]+))"));
	const QRegularExpressionMatch match = quaked.match(comment);
	if (!match.hasMatch()) { return {}; }
	*at = match.capturedStart(1);
	return match.captured(1);
}

void scanQuakeCSymbols(SymbolScan& scan)
{
	ScriptTokenOptions options;
	options.directives = true;
	options.dollarLines = true;
	options.dollarDirectives = true;
	options.comments = true;
	const SymbolTokens tokens = symbolTokens(scan.text(), options);
	const QVector<ScriptToken>& code = tokens.code;
	scanDirectiveSymbols(scan, tokens);
	qsizetype begin = 0;
	for (qsizetype i = 0; i < code.size(); ++i) {
		const ScriptToken& token = code[i];
		if (token.is(';')) {
			quakeCDeclaration(scan, tokens, begin, i);
			begin = i + 1;
		} else if (token.is('}')) {
			begin = i + 1;
		} else if (token.is('{')) {
			const qsizetype close = matchingBrace(code, i);
			qsizetype nameAt = -1;
			switch (quakeCBraceKind(code, begin, i, &nameAt)) {
			case QuakeCBrace::Function: {
				CodeSymbol& symbol = scan.add(QStringLiteral("function"), code[nameAt]);
				qsizetype last = nameAt;
				// C-like definitions show their parameters.
				if (nameAt + 1 < i && code[nameAt + 1].is('(')) { last = matchingBracket(code, nameAt + 1, i); }
				symbol.signature = sourceSpan(scan.text(), code[begin], code[last]);
				symbol.documentation = documentationFor(tokens, code[begin].line, code[nameAt].line);
				i = close;
				if (i + 1 < code.size() && code[i + 1].is(';')) { ++i; }
				begin = i + 1;
				break;
			}
			case QuakeCBrace::Enum:
				// enum { A, B = 4 }; enumflags { F1, F2 };
				for (qsizetype j = i + 1; j < close; ++j) {
					if (isQuakeCName(code[j]) && (code[j - 1].is('{') || code[j - 1].is(','))) {
						CodeSymbol& symbol = scan.add(QStringLiteral("constant"), code[j]);
						symbol.signature = code[j].text;
						symbol.documentation = documentationFor(tokens, code[j].line, code[j].line);
					}
				}
				i = close;
				break;
			case QuakeCBrace::Initializer:
				i = close;
				break;
			case QuakeCBrace::Unknown:
				i = close;
				begin = i + 1;
				break;
			}
		}
	}
	// id's progs put each spawn function's QUAKED comment above it: the comment
	// documents the function rather than being a second definition. One with
	// no spawn function here still names an entity class.
	for (const SymbolComment& comment : tokens.comments) {
		qsizetype at = 0;
		const QString name = quakedName(comment.text, &at);
		if (name.isEmpty()) { continue; }
		bool documented = false;
		for (CodeSymbol& symbol : scan.symbols()) {
			if (symbol.kind == QStringLiteral("function") && symbol.name.compare(name, Qt::CaseInsensitive) == 0) {
				symbol.documentation = cleanedDocumentation(scriptCommentBody(comment.text));
				documented = true;
			}
		}
		if (!documented) {
			CodeSymbol& symbol = scan.add(QStringLiteral("entity class"), name, comment.line, comment.column + int(at));
			symbol.documentation = cleanedDocumentation(scriptCommentBody(comment.text));
			symbol.signature = oneLine(scriptCommentBody(comment.text).section(QLatin1Char('\n'), 0, 0));
		}
	}
}

// --- C, ACS and Doom 3 script --------------------------------------------------

const QSet<QString>& cReservedWords()
{
	static const QSet<QString> words {
		QStringLiteral("auto"), QStringLiteral("break"), QStringLiteral("case"), QStringLiteral("char"), QStringLiteral("const"), QStringLiteral("continue"),
		QStringLiteral("default"), QStringLiteral("do"), QStringLiteral("double"), QStringLiteral("else"), QStringLiteral("enum"), QStringLiteral("extern"),
		QStringLiteral("float"), QStringLiteral("for"), QStringLiteral("goto"), QStringLiteral("if"), QStringLiteral("inline"), QStringLiteral("int"),
		QStringLiteral("long"), QStringLiteral("register"), QStringLiteral("restrict"), QStringLiteral("return"), QStringLiteral("short"),
		QStringLiteral("signed"), QStringLiteral("sizeof"), QStringLiteral("static"), QStringLiteral("struct"), QStringLiteral("switch"),
		QStringLiteral("typedef"), QStringLiteral("union"), QStringLiteral("unsigned"), QStringLiteral("void"), QStringLiteral("volatile"),
		QStringLiteral("while"), QStringLiteral("_Bool"), QStringLiteral("bool"), QStringLiteral("class"), QStringLiteral("namespace"),
		QStringLiteral("public"), QStringLiteral("private"), QStringLiteral("protected"), QStringLiteral("virtual"), QStringLiteral("template"),
		QStringLiteral("typename"), QStringLiteral("using"), QStringLiteral("operator"), QStringLiteral("new"), QStringLiteral("delete"),
		QStringLiteral("this"), QStringLiteral("defined"), QStringLiteral("true"), QStringLiteral("false"), QStringLiteral("nullptr"),
		QStringLiteral("constexpr"), QStringLiteral("friend"), QStringLiteral("mutable"), QStringLiteral("explicit"), QStringLiteral("__inline"),
		QStringLiteral("__forceinline"), QStringLiteral("__declspec"), QStringLiteral("__attribute__"), QStringLiteral("__attribute"),
		QStringLiteral("__cdecl"), QStringLiteral("__stdcall"), QStringLiteral("__fastcall"), QStringLiteral("override"), QStringLiteral("final"),
		QStringLiteral("noexcept"), QStringLiteral("throw"),
		// ACS and Doom 3 script.
		QStringLiteral("script"), QStringLiteral("function"), QStringLiteral("str"), QStringLiteral("fixed"), QStringLiteral("world"),
		QStringLiteral("global"), QStringLiteral("object"), QStringLiteral("scriptEvent"), QStringLiteral("vector"), QStringLiteral("entity"),
		QStringLiteral("string"), QStringLiteral("thread"),
	};
	return words;
}

bool isCName(const ScriptToken& token)
{
	return isIdentifierWord(token) && !cReservedWords().contains(token.text);
}

bool isAggregateWord(const ScriptToken& token, bool idScript)
{
	return token.word("struct") || token.word("union") || token.word("enum") || token.word("class") || (idScript && token.word("object"));
}

// A statement at file scope (or in a body), as indexes into the code tokens.
// A skipped brace body stays in it as its '{'.
using CStatement = QVector<qsizetype>;

struct CDeclarator {
	qsizetype name = -1;
	bool function = false;
	// The last token it covers, for its signature: the ')' of a function.
	qsizetype last = -1;
	// The first token of its part of the statement.
	qsizetype partBegin = -1;
};

// The names a statement declares: `int a, *b, c[4]`, `void f(int)`,
// `void (*fp)(int)`, `struct s {...} x`. `bitfields` cuts a part at ':'.
QVector<CDeclarator> cDeclarators(const QVector<ScriptToken>& code, const CStatement& statement, qsizetype from, bool bitfields, bool idScript)
{
	QVector<CDeclarator> declarators;
	qsizetype partBegin = from;
	bool firstPart = true;
	const qsizetype count = statement.size();
	while (partBegin < count) {
		// The part ends at a top-level ',' or the statement's end; its declarator
		// at a top-level '=' (or ':' for a bitfield).
		qsizetype partEnd = partBegin;
		qsizetype declaratorEnd = -1;
		int depth = 0;
		for (; partEnd < count; ++partEnd) {
			const ScriptToken& token = code[statement[partEnd]];
			if (token.is('(') || token.is('[')) {
				++depth;
			} else if (token.is(')') || token.is(']')) {
				--depth;
			} else if (depth == 0 && token.is(',')) {
				break;
			} else if (depth == 0 && declaratorEnd < 0 && (token.is('=') || (bitfields && token.is(':')))) {
				declaratorEnd = partEnd;
			}
		}
		if (declaratorEnd < 0) { declaratorEnd = partEnd; }
		CDeclarator declarator;
		declarator.partBegin = partBegin;
		// The first top-level parenthesis group decides the shape.
		qsizetype group = -1;
		qsizetype afterBody = partBegin;
		depth = 0;
		for (qsizetype p = partBegin; p < declaratorEnd; ++p) {
			const ScriptToken& token = code[statement[p]];
			if (token.is('{')) {
				afterBody = p + 1;
			}
			if (depth == 0 && token.is('(') && group < 0) { group = p; }
			if (token.is('(') || token.is('[')) { ++depth; }
			else if (token.is(')') || token.is(']')) { --depth; }
		}
		if (group >= 0) {
			// The group's end, within the declarator.
			qsizetype groupEnd = group;
			depth = 0;
			for (; groupEnd < declaratorEnd; ++groupEnd) {
				const ScriptToken& token = code[statement[groupEnd]];
				depth += token.is('(') ? 1 : token.is(')') ? -1 : 0;
				if (depth == 0) { break; }
			}
			const ScriptToken& inner = group + 1 < declaratorEnd ? code[statement[group + 1]] : code[statement[group]];
			const bool pointerFirst = inner.is('*') || inner.is('&') || inner.is('^');
			const bool namedBefore = group > partBegin && isCName(code[statement[group - 1]]);
			bool pointer = pointerFirst;
			if (!pointer && !namedBefore) {
				for (qsizetype p = group + 1; p < groupEnd; ++p) { pointer |= code[statement[p]].is('*'); }
			}
			if (pointer) {
				// (*name)(...), (QDECL *name)(...), (*name[4])(...)
				for (qsizetype p = group + 1; p < groupEnd; ++p) {
					const ScriptToken& token = code[statement[p]];
					if (token.is('[')) { break; }
					if (isCName(token)) { declarator.name = statement[p]; }
				}
				declarator.last = declarator.name;
			} else if (namedBefore) {
				declarator.name = statement[group - 1];
				declarator.function = true;
				declarator.last = statement[std::min(groupEnd, declaratorEnd - 1)];
			}
		}
		if (declarator.name < 0) {
			// The last name outside brackets, before any '[': after a body when
			// there is one, and never the tag right after `struct`. Attribute
			// groups such as __attribute__((unused)) are passed over.
			depth = 0;
			for (qsizetype p = afterBody; p < declaratorEnd; ++p) {
				const ScriptToken& token = code[statement[p]];
				if (depth == 0 && token.is('[')) { break; }
				if (token.is('(') || token.is('[')) { ++depth; continue; }
				if (token.is(')') || token.is(']')) { --depth; continue; }
				if (depth == 0 && isCName(token) && !(p > partBegin && isAggregateWord(code[statement[p - 1]], idScript))) {
					declarator.name = statement[p];
				}
			}
			declarator.last = declarator.name;
		}
		// The first part names a type before its declarator.
		if (declarator.name >= 0 && !(firstPart && declarator.name == statement[partBegin])) {
			declarators.push_back(declarator);
		}
		firstPart = false;
		partBegin = partEnd + 1;
	}
	return declarators;
}

// A statement's text from position `from` to the token `last`, with skipped
// bodies shown as "{…}".
QString statementText(const QString& text, const QVector<ScriptToken>& code, const CStatement& statement, qsizetype from, qsizetype last)
{
	QString result;
	qsizetype sliceStart = -1;
	for (qsizetype p = from; p < statement.size(); ++p) {
		const ScriptToken& token = code[statement[p]];
		if (sliceStart < 0) { sliceStart = token.offset; }
		if (token.is('{')) {
			result += text.mid(sliceStart, token.offset - sliceStart) + QStringLiteral("{…} ");
			sliceStart = -1;
		}
		if (statement[p] == last) {
			if (sliceStart >= 0) { result += text.mid(sliceStart, token.offset + token.length - sliceStart); }
			break;
		}
	}
	return oneLine(result);
}

struct CScanContext {
	SymbolScan& scan;
	const SymbolTokens& tokens;
	SymbolLanguage language;
	// The enclosing namespaces, joined with "::".
	QString container;
};

// Declarations in a statement ending in ';'. In a struct or object body
// (`member`), `owner` names the struct or object, if it has a name.
void cDeclaration(CScanContext& context, const CStatement& statement, bool member, const QString& owner)
{
	if (statement.isEmpty()) { return; }
	const QVector<ScriptToken>& code = context.tokens.code;
	const bool idScript = context.language == SymbolLanguage::IdScript;
	bool isTypedef = false;
	bool isExtern = false;
	bool isEvent = false;
	for (qsizetype p = 0; p < statement.size(); ++p) {
		const ScriptToken& token = code[statement[p]];
		if (token.is('{')) { break; }
		isTypedef |= token.word("typedef");
		isExtern |= token.word("extern");
		isEvent |= idScript && token.word("scriptEvent");
	}
	// ACS `script 1 OPEN;` and similar never declare.
	if (context.language == SymbolLanguage::Acs && code[statement[0]].word("script")) { return; }
	const QVector<CDeclarator> declarators = cDeclarators(code, statement, 0, context.language != SymbolLanguage::Acs, idScript);
	if (declarators.isEmpty()) { return; }
	const ScriptToken& first = code[statement[0]];
	// Later declarators share the first one's type: "int a, *b" gives "int *b".
	QString typePrefix;
	const qsizetype firstNameAt = statement.indexOf(declarators.first().name);
	if (firstNameAt > 0) {
		typePrefix = statementText(context.scan.text(), code, statement, 0, statement[firstNameAt - 1]);
		while (typePrefix.endsWith(QLatin1Char('*')) || typePrefix.endsWith(QLatin1Char('&')) || typePrefix.endsWith(QLatin1Char(' '))) { typePrefix.chop(1); }
	}
	for (const CDeclarator& declarator : declarators) {
		const ScriptToken& name = code[declarator.name];
		QString kind;
		if (isTypedef) {
			kind = QStringLiteral("type");
		} else if (isEvent) {
			kind = QStringLiteral("event");
		} else if (member) {
			kind = declarator.function ? QStringLiteral("prototype") : idScript ? QStringLiteral("field") : QStringLiteral("member");
		} else if (declarator.function) {
			kind = QStringLiteral("prototype");
		} else {
			kind = isExtern ? QStringLiteral("declaration") : QStringLiteral("global");
		}
		CodeSymbol& symbol = context.scan.add(kind, name);
		symbol.signature = declarator.partBegin == 0 ? statementText(context.scan.text(), code, statement, 0, declarator.last)
			: oneLine(typePrefix + QLatin1Char(' ') + statementText(context.scan.text(), code, statement, declarator.partBegin, declarator.last));
		symbol.documentation = documentationFor(context.tokens, first.line, name.line);
		symbol.container = member ? owner : context.container;
	}
}

// The members of a struct, union, class or object body, or an enum's
// constants, tokens (open, close).
void cBodyMembers(CScanContext& context, qsizetype open, qsizetype close, bool isEnum, const QString& owner, QVector<int>* emitted)
{
	const QVector<ScriptToken>& code = context.tokens.code;
	if (isEnum) {
		// NAME [= value] {, NAME [= value]}
		int depth = 0;
		bool expectName = true;
		for (qsizetype i = open + 1; i < close; ++i) {
			const ScriptToken& token = code[i];
			if (token.is('(') || token.is('[') || token.is('{')) { ++depth; }
			else if (token.is(')') || token.is(']') || token.is('}')) { --depth; }
			else if (depth == 0 && token.is(',')) { expectName = true; continue; }
			if (depth == 0 && expectName && isCName(token)) {
				emitted->push_back(int(context.scan.symbols().size()));
				CodeSymbol& symbol = context.scan.add(QStringLiteral("constant"), token);
				qsizetype last = i;
				while (last + 1 < close && !(code[last + 1].is(',') )) { ++last; }
				symbol.signature = sourceSpan(context.scan.text(), token, code[last]);
				symbol.documentation = documentationFor(context.tokens, token.line, token.line);
				symbol.container = owner;
			}
			expectName = false;
		}
		return;
	}
	CStatement statement;
	for (qsizetype i = open + 1; i < close; ++i) {
		const ScriptToken& token = code[i];
		if (token.is(';')) {
			const int before = int(context.scan.symbols().size());
			cDeclaration(context, statement, true, owner);
			for (int index = before; index < context.scan.symbols().size(); ++index) { emitted->push_back(index); }
			statement.clear();
			continue;
		}
		// public:, private:, protected:
		if ((token.word("public") || token.word("private") || token.word("protected")) && i + 1 < close && code[i + 1].is(':')) {
			++i;
			continue;
		}
		if (token.is('{')) {
			// A nested struct, union or enum keeps its members in this one; an
			// inline method body is skipped.
			const qsizetype nestedClose = std::min(matchingBrace(code, i), close);
			bool nested = false;
			bool nestedEnum = false;
			for (qsizetype p : std::as_const(statement)) {
				nested |= isAggregateWord(code[p], false);
				nestedEnum |= code[p].word("enum");
			}
			if (nested) {
				cBodyMembers(context, i, nestedClose, nestedEnum, owner, emitted);
				statement << i;
			} else {
				statement.clear();
			}
			i = nestedClose;
			continue;
		}
		statement << i;
	}
}

enum class CBrace { Unknown, Transparent, Initializer, Aggregate, Function, Script };

struct CBraceShape {
	CBrace kind = CBrace::Unknown;
	// The function's or script's name, or the aggregate's tag (-1 when none).
	qsizetype name = -1;
	qsizetype last = -1;
	qsizetype keyword = -1;
	// A transparent namespace's name.
	QString container;
	// A qualified function's owner: `void obj::method() {`.
	QString owner;
};

CBraceShape cBraceShape(const QVector<ScriptToken>& code, const CStatement& statement, SymbolLanguage language)
{
	CBraceShape shape;
	if (statement.isEmpty()) { return shape; }
	const bool idScript = language == SymbolLanguage::IdScript;
	const ScriptToken& first = code[statement[0]];
	// extern "C" { and namespace name {: their contents are at file scope.
	if (first.word("extern") && statement.size() == 2 && code[statement[1]].kind == ScriptToken::String) {
		shape.kind = CBrace::Transparent;
		return shape;
	}
	if (first.word("namespace")) {
		shape.kind = CBrace::Transparent;
		if (statement.size() >= 2 && isIdentifierWord(code[statement[1]])) {
			shape.name = statement[1];
			shape.container = code[statement[1]].text;
		}
		return shape;
	}
	// ACS: script 1 OPEN {, script "Name" (int a) {
	if (language == SymbolLanguage::Acs && first.word("script") && statement.size() >= 2) {
		shape.kind = CBrace::Script;
		shape.name = statement[1];
		shape.last = statement.last();
		return shape;
	}
	int depth = 0;
	for (qsizetype p = 0; p < statement.size(); ++p) {
		const ScriptToken& token = code[statement[p]];
		depth += token.is('(') || token.is('[') ? 1 : token.is(')') || token.is(']') ? -1 : 0;
		if (depth == 0 && token.is('=')) {
			shape.kind = CBrace::Initializer;
			return shape;
		}
	}
	// struct [tag] [: bases] {
	for (qsizetype p = statement.size() - 1; p >= 0; --p) {
		if (!isAggregateWord(code[statement[p]], idScript)) { continue; }
		const qsizetype rest = statement.size() - p - 1;
		const bool tagged = rest >= 1 && isIdentifierWord(code[statement[p + 1]]);
		if (rest == 0 || (tagged && (rest == 1 || code[statement[p + 2]].is(':')))) {
			shape.kind = CBrace::Aggregate;
			shape.keyword = statement[p];
			shape.name = tagged ? statement[p + 1] : -1;
			shape.last = statement.last();
			return shape;
		}
		break;
	}
	const QVector<CDeclarator> declarators = cDeclarators(code, statement, 0, false, idScript);
	if (declarators.size() == 1 && declarators.first().function) {
		shape.kind = CBrace::Function;
		shape.name = declarators.first().name;
		shape.last = declarators.first().last;
		// Foo::Bar: the owner before the '::'.
		const qsizetype at = statement.indexOf(shape.name);
		if (at >= 3 && code[statement[at - 1]].is(':') && code[statement[at - 2]].is(':') && isIdentifierWord(code[statement[at - 3]])) {
			shape.owner = code[statement[at - 3]].text;
		}
	}
	return shape;
}

void scanCSymbols(SymbolScan& scan, SymbolLanguage language)
{
	ScriptTokenOptions options;
	options.directives = true;
	options.comments = true;
	const SymbolTokens tokens = symbolTokens(scan.text(), options);
	const QVector<ScriptToken>& code = tokens.code;
	scanDirectiveSymbols(scan, tokens);
	CScanContext context {scan, tokens, language, {}};
	QStringList namespaces;
	// The open transparent blocks, each with whether it named a namespace.
	QVector<bool> transparent;
	CStatement statement;
	// Members and constants from the statement's bodies, which a typedef
	// name after the body may own.
	QVector<int> bodySymbols;
	bool unnamedBody = false;
	const auto resetStatement = [&]() {
		statement.clear();
		bodySymbols.clear();
		unnamedBody = false;
	};
	for (qsizetype i = 0; i < code.size(); ++i) {
		const ScriptToken& token = code[i];
		if (token.is(';')) {
			const int before = int(scan.symbols().size());
			cDeclaration(context, statement, false, {});
			// typedef struct { ... } name_t; gives the members their owner.
			if (unnamedBody) {
				for (int index = before; index < scan.symbols().size(); ++index) {
					if (scan.symbols()[index].kind != QStringLiteral("type")) { continue; }
					for (int member : std::as_const(bodySymbols)) {
						if (scan.symbols()[member].container.isEmpty()) { scan.symbols()[member].container = scan.symbols()[index].name; }
					}
					break;
				}
			}
			resetStatement();
			continue;
		}
		if (token.is('}')) {
			if (!transparent.isEmpty()) {
				if (transparent.takeLast() && !namespaces.isEmpty()) { namespaces.removeLast(); }
				context.container = namespaces.join(QStringLiteral("::"));
			}
			resetStatement();
			continue;
		}
		if (!token.is('{')) {
			statement << i;
			continue;
		}
		const qsizetype close = matchingBrace(code, i);
		const CBraceShape shape = cBraceShape(code, statement, language);
		const ScriptToken& first = statement.isEmpty() ? token : code[statement[0]];
		switch (shape.kind) {
		case CBrace::Transparent:
			if (shape.name >= 0) {
				CodeSymbol& symbol = scan.add(QStringLiteral("namespace"), code[shape.name]);
				symbol.signature = statementText(scan.text(), code, statement, 0, statement.last());
				symbol.documentation = documentationFor(tokens, first.line, code[shape.name].line);
				symbol.container = context.container;
				namespaces << shape.container;
				context.container = namespaces.join(QStringLiteral("::"));
			}
			transparent << (shape.name >= 0);
			resetStatement();
			break;
		case CBrace::Initializer:
			statement << i;
			i = close;
			break;
		case CBrace::Aggregate: {
			const bool isEnum = code[shape.keyword].word("enum");
			const bool isObject = code[shape.keyword].word("object");
			QString tag;
			if (shape.name >= 0) {
				const ScriptToken& name = code[shape.name];
				tag = name.text;
				CodeSymbol& symbol = scan.add(isObject ? QStringLiteral("object") : QStringLiteral("type"), name);
				symbol.signature = statementText(scan.text(), code, statement, 0, statement.last());
				symbol.documentation = documentationFor(tokens, first.line, name.line);
				symbol.container = context.container;
			} else {
				unnamedBody = true;
			}
			cBodyMembers(context, i, close, isEnum, tag, &bodySymbols);
			statement << i;
			i = close;
			break;
		}
		case CBrace::Function:
		case CBrace::Script: {
			const ScriptToken& name = code[shape.name];
			CodeSymbol& symbol = scan.add(shape.kind == CBrace::Script ? QStringLiteral("script") : QStringLiteral("function"), name);
			symbol.signature = statementText(scan.text(), code, statement, 0, shape.last);
			symbol.documentation = documentationFor(tokens, first.line, name.line);
			symbol.container = shape.owner.isEmpty() ? context.container : shape.owner;
			i = close;
			resetStatement();
			break;
		}
		case CBrace::Unknown:
			i = close;
			resetStatement();
			break;
		}
	}
}

// --- Doom 3 GUIs --------------------------------------------------------------

// windowDef Name { ... windowDef Child { ... } onAction { ... } }: the windows,
// each inside its parent. Event blocks are not symbols.
void scanIdGuiSymbols(SymbolScan& scan)
{
	static const QSet<QString> windowWords {
		QStringLiteral("windowdef"), QStringLiteral("editdef"), QStringLiteral("choicedef"), QStringLiteral("listdef"), QStringLiteral("sliderdef"),
		QStringLiteral("renderdef"), QStringLiteral("markerdef"), QStringLiteral("binddef"), QStringLiteral("fielddef"), QStringLiteral("htmldef"),
		QStringLiteral("gamessddef"), QStringLiteral("gamebearshootdef"), QStringLiteral("gamebustoutdef"),
	};
	ScriptTokenOptions options;
	options.directives = true;
	options.comments = true;
	const SymbolTokens tokens = symbolTokens(scan.text(), options);
	const QVector<ScriptToken>& code = tokens.code;
	scanDirectiveSymbols(scan, tokens);
	QStringList windows;
	QVector<bool> isWindow;
	for (qsizetype i = 0; i < code.size(); ++i) {
		const ScriptToken& token = code[i];
		if (token.is('{')) {
			const bool window = i >= 2 && isIdentifierWord(code[i - 1]) && code[i - 2].kind == ScriptToken::Word && windowWords.contains(code[i - 2].text.toLower());
			if (window) {
				CodeSymbol& symbol = scan.add(QStringLiteral("window"), code[i - 1]);
				symbol.signature = code[i - 2].text + QLatin1Char(' ') + code[i - 1].text;
				symbol.documentation = documentationFor(tokens, code[i - 2].line, code[i - 1].line);
				symbol.container = windows.isEmpty() ? QString() : windows.last();
				windows << code[i - 1].text;
			}
			isWindow << window;
		} else if (token.is('}') && !isWindow.isEmpty()) {
			if (isWindow.takeLast() && !windows.isEmpty()) { windows.removeLast(); }
		}
	}
}

// --- Shaders, entity definitions, FGD ------------------------------------------

// A name at file scope followed by '{': a Quake III shader, a Doom 3
// material or table.
void scanShaderSymbols(SymbolScan& scan)
{
	ScriptTokenOptions commentOptions;
	commentOptions.singleQuotes = false;
	commentOptions.preprocessor = false;
	commentOptions.escapes = false;
	commentOptions.comments = true;
	const SymbolTokens comments = symbolTokens(scan.text(), commentOptions);
	const QVector<ScriptToken> words = tokenizeScriptWords(scan.text(), QStringLiteral("{}"), false);
	int depth = 0;
	for (qsizetype i = 0; i < words.size(); ++i) {
		if (words[i].is('{')) {
			++depth;
		} else if (words[i].is('}')) {
			depth = std::max(0, depth - 1);
		} else if (depth == 0 && words[i].kind != ScriptToken::Punct && i + 1 < words.size() && words[i + 1].is('{')) {
			CodeSymbol& symbol = scan.add(QStringLiteral("shader"), words[i]);
			symbol.signature = words[i].text;
			symbol.documentation = documentationFor(comments, words[i].line, words[i].line);
		}
	}
}

// Radiant .def: /*QUAKED name (r g b) (mins) (maxs) FLAGS ... */ comments.
// Doom 3 .def: entityDef name { ... }.
void scanEntityDefSymbols(SymbolScan& scan)
{
	ScriptTokenOptions options;
	options.singleQuotes = false;
	options.preprocessor = false;
	options.comments = true;
	const SymbolTokens tokens = symbolTokens(scan.text(), options);
	for (const SymbolComment& comment : tokens.comments) {
		qsizetype at = 0;
		const QString name = quakedName(comment.text, &at);
		if (name.isEmpty()) { continue; }
		const QString body = scriptCommentBody(comment.text);
		CodeSymbol& symbol = scan.add(QStringLiteral("entity class"), name, comment.line, comment.column + int(at));
		symbol.signature = oneLine(body.section(QLatin1Char('\n'), 0, 0));
		symbol.documentation = cleanedDocumentation(body);
	}
	const QVector<ScriptToken>& code = tokens.code;
	int depth = 0;
	for (qsizetype i = 0; i < code.size(); ++i) {
		if (code[i].is('{')) {
			++depth;
		} else if (code[i].is('}')) {
			depth = std::max(0, depth - 1);
		} else if (depth == 0 && code[i].word("entityDef") && i + 2 < code.size() && isIdentifierWord(code[i + 1]) && code[i + 2].is('{')) {
			CodeSymbol& symbol = scan.add(QStringLiteral("entity class"), code[i + 1]);
			symbol.signature = code[i].text + QLatin1Char(' ') + code[i + 1].text;
			symbol.documentation = documentationFor(tokens, code[i].line, code[i + 1].line);
		}
	}
}

// @PointClass base(A, B) size(...) = name : "Description" [ properties ]:
// @BaseClass gives a base class, which only other classes use.
void scanFgdSymbols(SymbolScan& scan)
{
	ScriptTokenOptions options;
	options.singleQuotes = false;
	options.preprocessor = false;
	options.comments = true;
	const SymbolTokens tokens = symbolTokens(scan.text(), options);
	const QVector<ScriptToken>& code = tokens.code;
	int brackets = 0;
	for (qsizetype i = 0; i < code.size(); ++i) {
		const ScriptToken& token = code[i];
		if (token.is('[')) { ++brackets; continue; }
		if (token.is(']')) { brackets = std::max(0, brackets - 1); continue; }
		if (brackets > 0 || !token.is('@') || i + 1 >= code.size() || !isIdentifierWord(code[i + 1])
			|| !code[i + 1].text.endsWith(QLatin1String("class"), Qt::CaseInsensitive)) {
			continue;
		}
		const bool base = code[i + 1].text.compare(QLatin1String("BaseClass"), Qt::CaseInsensitive) == 0;
		int depth = 0;
		for (qsizetype j = i + 2; j < code.size(); ++j) {
			const ScriptToken& part = code[j];
			if (depth == 0 && (part.is('[') || part.is('@'))) { break; }
			depth += part.is('(') ? 1 : part.is(')') ? -1 : 0;
			if (depth != 0 || !part.is('=') || j + 1 >= code.size() || !isIdentifierWord(code[j + 1])) { continue; }
			const ScriptToken& name = code[j + 1];
			CodeSymbol& symbol = scan.add(base ? QStringLiteral("base class") : QStringLiteral("entity class"), name);
			symbol.signature = sourceSpan(scan.text(), token, name);
			if (j + 3 < code.size() && code[j + 2].is(':') && code[j + 3].kind == ScriptToken::String) {
				symbol.documentation = cleanedDocumentation(code[j + 3].text);
			}
			if (symbol.documentation.isEmpty()) { symbol.documentation = documentationFor(tokens, token.line, name.line); }
			i = j + 1;
			break;
		}
	}
}

// --- Configs, menus, arena and bot files ---------------------------------------

// alias NAME "commands", and the cvars set, seta, sets and setu store.
void scanConfigSymbols(SymbolScan& scan)
{
	ScriptTokenOptions commentOptions;
	commentOptions.singleQuotes = false;
	commentOptions.preprocessor = false;
	commentOptions.escapes = false;
	commentOptions.comments = true;
	const SymbolTokens comments = symbolTokens(scan.text(), commentOptions);
	for (const ScriptConfigCommand& command : splitScriptConfigCommands(scan.text())) {
		if (command.arguments.size() < 2 || command.arguments[1].isEmpty()) { continue; }
		const QString name = command.arguments.first().toLower();
		QString kind;
		if (name == QStringLiteral("alias")) {
			kind = QStringLiteral("alias");
		} else if (name == QStringLiteral("set") || name == QStringLiteral("seta") || name == QStringLiteral("sets") || name == QStringLiteral("setu")) {
			kind = QStringLiteral("cvar");
		} else {
			continue;
		}
		CodeSymbol& symbol = scan.add(kind, command.arguments[1], command.line, command.columns.value(1));
		symbol.signature = oneLine(command.arguments.join(QLatin1Char(' ')));
		symbol.documentation = documentationFor(comments, command.line, command.line);
	}
}

// menuDef { name "main" ... itemDef { name "play" ... } }: Quake III's
// code/ui/ui_shared.c reads `name` inside each block.
void scanMenuSymbols(SymbolScan& scan)
{
	ScriptTokenOptions options;
	options.escapes = false;
	options.comments = true;
	options.directives = true;
	const SymbolTokens tokens = symbolTokens(scan.text(), options);
	const QVector<ScriptToken>& code = tokens.code;
	scanDirectiveSymbols(scan, tokens);
	QStringList blocks;
	QString menu;
	for (qsizetype i = 0; i < code.size(); ++i) {
		const ScriptToken& token = code[i];
		if (token.is('{')) {
			blocks << (i > 0 && code[i - 1].kind == ScriptToken::Word ? code[i - 1].text.toLower() : QString());
			continue;
		}
		if (token.is('}')) {
			if (!blocks.isEmpty() && blocks.takeLast() == QStringLiteral("menudef")) { menu.clear(); }
			continue;
		}
		if (blocks.isEmpty() || !token.word("name") || i + 1 >= code.size() || (code[i + 1].kind != ScriptToken::String && code[i + 1].kind != ScriptToken::Word)) {
			continue;
		}
		const QString block = blocks.last();
		if (block != QStringLiteral("menudef") && block != QStringLiteral("itemdef")) { continue; }
		const ScriptToken& value = code[i + 1];
		CodeSymbol& symbol = scan.add(block == QStringLiteral("menudef") ? QStringLiteral("menu") : QStringLiteral("menu item"), value);
		symbol.signature = sourceSpan(scan.text(), token, value);
		symbol.documentation = documentationFor(tokens, token.line, token.line);
		if (block == QStringLiteral("menudef")) {
			menu = value.text;
		} else {
			symbol.container = menu;
		}
		++i;
	}
}

// Quake III .arena and .bot files: { map "q3dm1" ... } and { name "Sarge" ... }.
void scanInfoBlockSymbols(SymbolScan& scan, bool bots)
{
	ScriptTokenOptions options;
	options.escapes = false;
	options.singleQuotes = false;
	options.preprocessor = false;
	options.comments = true;
	const SymbolTokens tokens = symbolTokens(scan.text(), options);
	const QVector<ScriptToken>& code = tokens.code;
	int depth = 0;
	for (qsizetype i = 0; i < code.size(); ++i) {
		const ScriptToken& token = code[i];
		if (token.is('{')) { ++depth; continue; }
		if (token.is('}')) { depth = std::max(0, depth - 1); continue; }
		if (depth != 1 || !token.word(bots ? "name" : "map") || i + 1 >= code.size() || code[i + 1].kind == ScriptToken::Punct) { continue; }
		CodeSymbol& symbol = scan.add(bots ? QStringLiteral("bot") : QStringLiteral("map"), code[i + 1]);
		symbol.signature = sourceSpan(scan.text(), token, code[i + 1]);
		++i;
	}
}

// --- ZDoom: DECORATE, ZScript, SNDINFO, MAPINFO -----------------------------------

// The release planner's scanner (core/release_script_refs.h) already reads
// these: its classes, maps, sounds and editor numbers become symbols. Units
// name a line; the column is where the name is on it.
void scanZDoomSymbols(SymbolScan& scan, SymbolLanguage language)
{
	const QString languageId = language == SymbolLanguage::Decorate ? QStringLiteral("decorate")
		: language == SymbolLanguage::ZScript ? QStringLiteral("zscript")
		: language == SymbolLanguage::SndInfo ? QStringLiteral("sndinfo")
		: QStringLiteral("mapinfo");
	ScriptReferenceScan result;
	scanScriptText(languageId, scan.text(), QString(), {}, &result);
	QVector<qsizetype> lineStarts {0};
	for (qsizetype i = 0; i < scan.text().size(); ++i) {
		if (scan.text()[i] == QLatin1Char('\n')) { lineStarts << i + 1; }
	}
	const auto columnOf = [&](int line, const QString& name) {
		if (line < 1 || line > lineStarts.size()) { return 1; }
		const qsizetype start = lineStarts[line - 1];
		const qsizetype end = line < lineStarts.size() ? lineStarts[line] : scan.text().size();
		const QStringView text = QStringView(scan.text()).mid(start, end - start);
		for (qsizetype at = text.indexOf(name, 0, Qt::CaseInsensitive); at >= 0; at = text.indexOf(name, at + 1, Qt::CaseInsensitive)) {
			const bool before = at == 0 || !(text[at - 1].isLetterOrNumber() || text[at - 1] == QLatin1Char('_'));
			const qsizetype after = at + name.size();
			if (before && (after >= text.size() || !(text[after].isLetterOrNumber() || text[after] == QLatin1Char('_')))) { return int(at + 1); }
		}
		qsizetype indent = 0;
		while (indent < text.size() && text[indent].isSpace()) { ++indent; }
		return int(indent + 1);
	};
	for (const ScriptCodeUnit& unit : std::as_const(result.units)) {
		if (unit.kind == QStringLiteral("class")) {
			CodeSymbol& symbol = scan.add(QStringLiteral("class"), unit.name, unit.line, columnOf(unit.line, unit.name));
			QString signature = (language == SymbolLanguage::Decorate ? QStringLiteral("actor ") : QStringLiteral("class ")) + unit.name;
			if (!unit.parent.isEmpty()) { signature += QStringLiteral(" : ") + unit.parent; }
			if (!unit.replaces.isEmpty()) { signature += QStringLiteral(" replaces ") + unit.replaces; }
			if (unit.editorNumber > 0) { signature += QLatin1Char(' ') + QString::number(unit.editorNumber); }
			symbol.signature = signature;
		} else if (unit.kind == QStringLiteral("map")) {
			CodeSymbol& symbol = scan.add(QStringLiteral("map"), unit.name, unit.line, columnOf(unit.line, unit.name));
			symbol.signature = QStringLiteral("map ") + unit.name;
		}
	}
	for (const ScriptSoundDefinition& sound : std::as_const(result.sounds)) {
		CodeSymbol& symbol = scan.add(QStringLiteral("sound"), sound.name, sound.line, columnOf(sound.line, sound.name));
		symbol.signature = oneLine(sound.target.isEmpty() ? sound.name + QLatin1Char(' ') + sound.aliases.join(QLatin1Char(' ')) : sound.name + QLatin1Char(' ') + sound.target);
	}
	for (const ScriptEditorNumber& entry : std::as_const(result.editorNumbers)) {
		const QString number = QString::number(entry.number);
		CodeSymbol& symbol = scan.add(QStringLiteral("editor number"), number, entry.line, columnOf(entry.line, number));
		symbol.signature = number + QStringLiteral(" = ") + entry.className;
		symbol.container = entry.className;
	}
}

QVector<CodeSymbol> symbolsFromText(const QString& rootPath, const QString& filePath, const QString& text, const QString& query,
	const std::function<bool()>& isCancelled = {}, int limit = 20000, bool* limited = nullptr)
{
	if ((isCancelled && isCancelled()) || limit <= 0) {
		if (limit <= 0 && limited) { *limited = true; }
		return {};
	}
	const QString relative = relativeToRoot(rootPath, filePath);
	SymbolScan scan(text, filePath, relative);
	const SymbolLanguage language = symbolLanguageForPath(filePath);
	switch (language) {
	case SymbolLanguage::None: break;
	case SymbolLanguage::QuakeC: scanQuakeCSymbols(scan); break;
	case SymbolLanguage::C:
	case SymbolLanguage::Acs:
	case SymbolLanguage::IdScript: scanCSymbols(scan, language); break;
	case SymbolLanguage::IdGui: scanIdGuiSymbols(scan); break;
	case SymbolLanguage::Shader: scanShaderSymbols(scan); break;
	case SymbolLanguage::EntityDef: scanEntityDefSymbols(scan); break;
	case SymbolLanguage::Fgd: scanFgdSymbols(scan); break;
	case SymbolLanguage::Config: scanConfigSymbols(scan); break;
	case SymbolLanguage::Menu: scanMenuSymbols(scan); break;
	case SymbolLanguage::InfoBlock: scanInfoBlockSymbols(scan, QFileInfo(filePath).suffix().compare(QLatin1String("bot"), Qt::CaseInsensitive) == 0); break;
	case SymbolLanguage::Decorate:
	case SymbolLanguage::ZScript:
	case SymbolLanguage::SndInfo:
	case SymbolLanguage::MapInfo: scanZDoomSymbols(scan, language); break;
	}
	// Generated single-line input is not read for symbols past 8192
	// characters a line, and the index says it is partial.
	QSet<int> longLines;
	int line = 1;
	qsizetype lineStart = 0;
	for (qsizetype i = 0; i <= text.size(); ++i) {
		if (i == text.size() || text[i] == QLatin1Char('\n')) {
			if (i - lineStart > kMaximumSymbolLine) { longLines.insert(line); }
			++line;
			lineStart = i + 1;
		}
	}
	if (!longLines.isEmpty() && limited) { *limited = true; }
	QVector<CodeSymbol> symbols;
	const QString needle = query.trimmed();
	for (CodeSymbol& symbol : scan.symbols()) {
		if (symbol.name.isEmpty() || longLines.contains(symbol.line) || (!needle.isEmpty() && !symbol.name.contains(needle, Qt::CaseInsensitive))) { continue; }
		symbols.push_back(std::move(symbol));
	}
	std::stable_sort(symbols.begin(), symbols.end(), [](const CodeSymbol& left, const CodeSymbol& right) {
		return left.line != right.line ? left.line < right.line : left.column < right.column;
	});
	if (symbols.size() > limit) {
		symbols.resize(limit);
		if (limited) { *limited = true; }
	}
	return symbols;
}

} // namespace

QVector<CodeSymbol> codeSymbolsInText(const QString& filePath, const QString& text)
{
	return symbolsFromText(QFileInfo(filePath).absolutePath(), filePath, text, QString());
}

QString codeSymbolKindLabel(const QString& kind)
{
	static const QHash<QString, const char*> labels {
		{QStringLiteral("function"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Function")},
		{QStringLiteral("builtin"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Builtin")},
		{QStringLiteral("prototype"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Prototype")},
		{QStringLiteral("declaration"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Declaration")},
		{QStringLiteral("field"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Field")},
		{QStringLiteral("member"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Member")},
		{QStringLiteral("global"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Global")},
		{QStringLiteral("constant"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Constant")},
		{QStringLiteral("macro"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Macro")},
		{QStringLiteral("frame"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Frame macro")},
		{QStringLiteral("type"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Type")},
		{QStringLiteral("namespace"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Namespace")},
		{QStringLiteral("object"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Object")},
		{QStringLiteral("event"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Script event")},
		{QStringLiteral("shader"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Shader")},
		{QStringLiteral("entity class"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Entity class")},
		{QStringLiteral("base class"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Base class")},
		{QStringLiteral("class"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Class")},
		{QStringLiteral("sound"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Sound")},
		{QStringLiteral("map"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Map")},
		{QStringLiteral("editor number"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Editor number")},
		{QStringLiteral("menu"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Menu")},
		{QStringLiteral("menu item"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Menu item")},
		{QStringLiteral("window"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Window")},
		{QStringLiteral("alias"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Alias")},
		{QStringLiteral("cvar"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Cvar")},
		{QStringLiteral("script"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Script")},
		{QStringLiteral("bot"), QT_TRANSLATE_NOOP("SlopStudioAdvancedStudio", "Bot")},
	};
	const auto found = labels.constFind(kind);
	return found == labels.cend() ? kind : QCoreApplication::translate("SlopStudioAdvancedStudio", *found);
}

int codeSymbolDefinitionRank(const QString& kind)
{
	if (kind == QStringLiteral("builtin")) { return 1; }
	if (kind == QStringLiteral("type") || kind == QStringLiteral("object") || kind == QStringLiteral("namespace")) { return 2; }
	if (kind == QStringLiteral("field") || kind == QStringLiteral("member") || kind == QStringLiteral("global") || kind == QStringLiteral("constant")
		|| kind == QStringLiteral("cvar") || kind == QStringLiteral("editor number") || kind == QStringLiteral("event")) {
		return 3;
	}
	if (kind == QStringLiteral("entity class")) { return 4; }
	if (kind == QStringLiteral("base class")) { return 5; }
	if (kind == QStringLiteral("prototype") || kind == QStringLiteral("declaration")) { return 6; }
	// function, macro, frame, shader, class, sound, map, menu, menu item,
	// window, alias, script, bot, and anything a server reports.
	return 0;
}

QVector<CodeSymbol> rankedCodeDefinitions(QVector<CodeSymbol> symbols, int* bestCount)
{
	std::stable_sort(symbols.begin(), symbols.end(), [](const CodeSymbol& left, const CodeSymbol& right) {
		return codeSymbolDefinitionRank(left.kind) < codeSymbolDefinitionRank(right.kind);
	});
	if (bestCount) {
		*bestCount = 0;
		for (const CodeSymbol& symbol : std::as_const(symbols)) {
			if (codeSymbolDefinitionRank(symbol.kind) != codeSymbolDefinitionRank(symbols.first().kind)) { break; }
			++*bestCount;
		}
	}
	return symbols;
}

namespace {

// Whether a file is C-like for its comments: an apostrophe opens a literal.
bool readsCLiterals(SymbolLanguage language)
{
	return language == SymbolLanguage::QuakeC || language == SymbolLanguage::C || language == SymbolLanguage::Acs || language == SymbolLanguage::IdScript
		|| language == SymbolLanguage::ZScript;
}

// The build entry point a file is, if any.
QString buildEntryPointKind(const QFileInfo& info)
{
	const QString name = info.fileName().toLower();
	if (name == QStringLiteral("progs.src") || name == QStringLiteral("csprogs.src") || name == QStringLiteral("menu.src")) { return QStringLiteral("progs-src"); }
	if (name == QStringLiteral("makefile") || name == QStringLiteral("gnumakefile")) { return QStringLiteral("makefile"); }
	if (name == QStringLiteral("cmakelists.txt")) { return QStringLiteral("cmake"); }
	if (name == QStringLiteral("meson.build")) { return QStringLiteral("meson"); }
	const QString suffix = info.suffix().toLower();
	if (suffix == QStringLiteral("acs")) { return QStringLiteral("acs"); }
	if (suffix == QStringLiteral("q3asm")) { return QStringLiteral("q3asm"); }
	return {};
}

QString buildEntryPointLabel(const QString& kind)
{
	if (kind == QStringLiteral("progs-src")) { return QCoreApplication::translate("SlopStudioAdvancedStudio", "QuakeC progs list"); }
	if (kind == QStringLiteral("makefile")) { return QCoreApplication::translate("SlopStudioAdvancedStudio", "Makefile"); }
	if (kind == QStringLiteral("cmake")) { return QCoreApplication::translate("SlopStudioAdvancedStudio", "CMake project"); }
	if (kind == QStringLiteral("meson")) { return QCoreApplication::translate("SlopStudioAdvancedStudio", "Meson build file"); }
	if (kind == QStringLiteral("acs")) { return QCoreApplication::translate("SlopStudioAdvancedStudio", "ACS script"); }
	if (kind == QStringLiteral("q3asm")) { return QCoreApplication::translate("SlopStudioAdvancedStudio", "Quake III QVM assembly list"); }
	return kind;
}

QStringList jsonStringArray(const QJsonValue& value)
{
	QStringList list;
	if (!value.isArray()) {
		return list;
	}
	for (const QJsonValue& item : value.toArray()) {
		if (item.isString()) {
			const QString text = item.toString().trimmed();
			if (!text.isEmpty()) {
				list << text;
			}
		}
	}
	return list;
}

ExtensionGeneratedFile generatedFileFromJson(const QJsonObject& object)
{
	ExtensionGeneratedFile file;
	file.virtualPath = normalizedVirtualPath(object.value(QStringLiteral("virtualPath")).toString());
	file.sourceDescription = object.value(QStringLiteral("source")).toString();
	file.summary = object.value(QStringLiteral("summary")).toString();
	file.staged = object.value(QStringLiteral("staged")).toBool(true);
	return file;
}

QString substitutedExtensionValue(QString value, const ExtensionManifest& manifest)
{
	value.replace(QStringLiteral("${extensionRoot}"), manifest.rootPath);
	value.replace(QStringLiteral("${manifestDir}"), manifest.rootPath);
	return value;
}

} // namespace

QVector<CodeDiagnostic> codeTextDiagnostics(const QString& rootPath, const QString& filePath, const QString& text, bool taskMarkers)
{
	QVector<CodeDiagnostic> diagnostics;
	const QString relative = rootPath.isEmpty() ? QFileInfo(filePath).fileName() : relativeToRoot(rootPath, filePath);
	for (const AssetTextDiagnostic& finding : assetTextDiagnostics(filePath, text, AssetTextDiagnosticScope::Editor)) {
		diagnostics.push_back({finding.severity, finding.message, filePath, relative, finding.line, finding.column, QStringLiteral("check")});
	}
	if (!taskMarkers) {
		return diagnostics;
	}
	// TODO, FIXME and XXX as words, in comments only: "mastodon" and a string
	// that says "todo" are not tasks.
	static const QRegularExpression marker(QStringLiteral(R"(\b(TODO|FIXME|XXX)\b)"));
	ScriptTokenOptions options;
	const bool cLike = readsCLiterals(symbolLanguageForPath(filePath));
	options.singleQuotes = cLike;
	options.preprocessor = cLike;
	options.comments = true;
	ScriptLexer lexer(text, options);
	ScriptLexeme lexeme;
	while (lexer.next(&lexeme)) {
		if (lexeme.kind != ScriptToken::Comment) { continue; }
		const QString comment = lexer.text(lexeme);
		QRegularExpressionMatchIterator each = marker.globalMatch(comment);
		while (each.hasNext()) {
			const QRegularExpressionMatch match = each.next();
			const qsizetype at = match.capturedStart(1);
			const qsizetype lineStart = comment.lastIndexOf(QLatin1Char('\n'), at > 0 ? at - 1 : 0);
			const int lines = int(QStringView(comment).left(at).count(QLatin1Char('\n')));
			const int column = lines == 0 ? lexeme.column + int(at) : int(at - lineStart);
			diagnostics.push_back({QStringLiteral("info"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Task marker found."), filePath, relative,
				lexeme.line + lines, column, QStringLiteral("task")});
		}
	}
	return diagnostics;
}

QString codeBuildEntryPointLabel(const QString& kind)
{
	return buildEntryPointLabel(kind);
}

QVector<CodeTextRegion> codeTextRegions(const QString& filePath, const QString& text, const QVector<qsizetype>& offsets)
{
	QVector<CodeTextRegion> regions(offsets.size(), CodeTextRegion::Code);
	const SymbolLanguage language = symbolLanguageForPath(filePath);
	if (offsets.isEmpty() || language == SymbolLanguage::None) { return regions; }
	// One pass over the tokens, the offsets taken in text order.
	QVector<qsizetype> order(offsets.size());
	std::iota(order.begin(), order.end(), qsizetype(0));
	std::stable_sort(order.begin(), order.end(), [&](qsizetype left, qsizetype right) { return offsets[left] < offsets[right]; });
	ScriptTokenOptions options;
	const bool cLike = readsCLiterals(language);
	options.singleQuotes = cLike;
	options.preprocessor = cLike;
	// Quake III's menu parser reads backslashes literally.
	options.escapes = language != SymbolLanguage::Menu;
	options.comments = true;
	// SNDINFO and old MAPINFO also comment out the rest of a line with ';'.
	const bool semicolonComments = language == SymbolLanguage::SndInfo || language == SymbolLanguage::MapInfo;
	ScriptLexer lexer(text, options);
	ScriptLexeme lexeme;
	bool more = lexer.next(&lexeme);
	qsizetype commentEnd = -1;
	for (const qsizetype slot : std::as_const(order)) {
		const qsizetype at = offsets[slot];
		while (more && lexeme.offset + lexeme.length <= at) {
			if (semicolonComments && lexeme.kind == ScriptToken::Punct && lexeme.length == 1 && text.at(lexeme.offset) == QLatin1Char(';')) {
				const qsizetype end = text.indexOf(QLatin1Char('\n'), lexeme.offset);
				commentEnd = end < 0 ? text.size() : end;
			}
			more = lexer.next(&lexeme);
		}
		if (at < commentEnd) {
			regions[slot] = CodeTextRegion::Comment;
		} else if (more && lexeme.offset <= at) {
			if (lexeme.kind == ScriptToken::Comment) {
				regions[slot] = CodeTextRegion::Comment;
			} else if (lexeme.kind == ScriptToken::String || lexeme.kind == ScriptToken::Name) {
				regions[slot] = CodeTextRegion::String;
			} else if (lexeme.kind == ScriptToken::Include && at >= lexeme.valueOffset && at < lexeme.valueOffset + lexeme.valueLength) {
				regions[slot] = CodeTextRegion::String;
			}
		}
	}
	return regions;
}

bool ShaderSaveReport::succeeded() const
{
	return errors.isEmpty() && (dryRun || written);
}

QStringList advancedStudioCapabilityLines()
{
	return {
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader graph: parse idTech3 shader scripts, list stages, preview directives, edit blend/map directives, round-trip to text, and validate texture references against mounted packages."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Sprite creator: produce Doom lump naming plans, Quake sprite package plans, palette conversion previews, frame sequencing, and staged package virtual paths."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Code IDE: index source trees, expose language-service hook descriptors, run the editor's text checks, search symbols, and list the project's build entry points."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "AI-assisted creation: generate reviewable shader, entity definition, package validation, batch conversion, and CLI command proposals without writing files."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Extensions: parse manifests, describe trust/sandbox boundaries, discover extensions, plan/execute approved commands, and stage generated files."),
	};
}

ShaderDocument parseShaderScriptText(const QString& text, const QString& sourcePath)
{
	ShaderDocument document;
	document.sourcePath = sourcePath;
	document.originalText = text;
	struct Piece { QString text; int line; qsizetype start; qsizetype end; };
	QVector<Piece> pieces;
	QString current;
	int line = 1;
	int firstLine = 1;
	qsizetype firstOffset = 0;
	bool quoted = false;
	bool blockComment = false;
	bool hasText = false;
	const auto issue = [&](const QString& code, const QString& message, int at) {
		if (document.issues.size() < 256) {
			const QString severity = code == QStringLiteral("shader-unclosed") || code == QStringLiteral("shader-reference-arguments")
				|| code.startsWith(QStringLiteral("shader-unclosed-")) ? QStringLiteral("error") : QStringLiteral("warning");
			document.issues.append({severity, code, message, QString(), at});
		}
	};
	const auto flush = [&](qsizetype end) {
		if (!current.trimmed().isEmpty()) {
			pieces.append({current.trimmed(), firstLine, firstOffset, end});
		}
		current.clear();
		hasText = false;
	};
	// Braces delimit blocks even on a directive's line. Comments and quoted
	// names do not contribute braces; keep original offsets for source links.
	for (qsizetype i = 0; i < text.size(); ++i) {
		if (pieces.size() >= 262144) {
			issue(QStringLiteral("shader-token-limit"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader token limit exceeded; parsing stopped."), line);
			break;
		}
		const QChar ch = text.at(i);
		const QChar next = i + 1 < text.size() ? text.at(i + 1) : QChar();
		if (blockComment) {
			if (ch == QLatin1Char('*') && next == QLatin1Char('/')) { blockComment = false; ++i; }
			else if (ch == QLatin1Char('\n')) { flush(i); ++line; }
			continue;
		}
		if (!quoted && ch == QLatin1Char('/') && next == QLatin1Char('*')) {
			blockComment = true;
			current += QLatin1Char(' ');
			++i;
			continue;
		}
		if (!quoted && ch == QLatin1Char('/') && next == QLatin1Char('/')) {
			while (i + 1 < text.size() && text.at(i + 1) != QLatin1Char('\n')) { ++i; }
			continue;
		}
		if (ch == QLatin1Char('\n')) {
			if (quoted) {
				issue(QStringLiteral("shader-unclosed-quote"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Quoted shader value crosses a line boundary."), line);
				quoted = false;
			}
			flush(i);
			++line;
			continue;
		}
		if (!quoted && (ch == QLatin1Char('{') || ch == QLatin1Char('}'))) {
			flush(i);
			pieces.append({QString(ch), line, i, i + 1});
			continue;
		}
		if (!hasText && !ch.isSpace()) { firstLine = line; firstOffset = i; hasText = true; }
		current += ch;
		if (ch == QLatin1Char('"')) { quoted = !quoted; }
	}
	flush(text.size());
	if (blockComment || quoted) {
		issue(QStringLiteral("shader-unclosed-token"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader script ends inside a comment or quoted value."), line);
	}
	int depth = 0;
	QString pending;
	int pendingLine = 0;
	qsizetype shaderStart = 0;
	qsizetype stageStart = 0;
	ShaderDefinition shader;
	ShaderStage stage;
	const auto finishStage = [&](int lastLine, qsizetype end) {
		stage.endLine = lastLine;
		stage.rawText = text.mid(stageStart, end - stageStart);
		for (const QString& reference : stage.textureReferences) { appendUnique(&shader.textureReferences, reference); }
		shader.stages.append(stage);
		stage = {};
	};
	const auto finishShader = [&](int lastLine, qsizetype end) {
		shader.endLine = lastLine;
		shader.rawText = text.mid(shaderStart, end - shaderStart);
		document.shaders.append(shader);
		shader = {};
	};
	for (const Piece& piece : std::as_const(pieces)) {
		if (piece.text == QStringLiteral("{")) {
			if (depth == 0) {
				if (pending.isEmpty()) {
					issue(QStringLiteral("shader-orphan-brace"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader brace appeared before a shader name."), piece.line);
					continue;
				}
				shader = {};
				shader.id = document.shaders.size();
				shader.name = pending;
				if (shader.name.startsWith(QLatin1Char('"')) && shader.name.endsWith(QLatin1Char('"'))) { shader.name = shader.name.mid(1, shader.name.size() - 2); }
				shader.startLine = pendingLine;
				pending.clear();
			} else if (depth == 1) {
				stage = {};
				stage.id = shader.stages.size();
				stage.shaderName = shader.name;
				stage.startLine = piece.line;
				stageStart = piece.start;
			} else {
				issue(QStringLiteral("shader-nested-stage"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Unexpected nested block inside a shader stage."), piece.line);
			}
			++depth;
			continue;
		}
		if (piece.text == QStringLiteral("}")) {
			if (depth == 0) {
				issue(QStringLiteral("shader-orphan-brace"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader brace appeared before a shader name."), piece.line);
			} else {
				if (depth == 2) { finishStage(piece.line, piece.end); }
				if (depth == 1) { finishShader(piece.line, piece.end); }
				--depth;
			}
			continue;
		}
		if (depth == 0) {
			if (!pending.isEmpty()) {
				issue(QStringLiteral("shader-missing-brace"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader name was not followed by an opening brace."), pendingLine);
			}
			pending = piece.text;
			pendingLine = piece.line;
			shaderStart = piece.start;
			continue;
		}
		const QString directive = normalizedId(firstToken(piece.text));
		if (shaderDirectiveLooksTexture(directive)) {
			const QStringList arguments = shaderDirectiveArguments(directiveTail(piece.text));
			bool valid = arguments.size() == 1 && !arguments.first().isEmpty();
			if (directive == QStringLiteral("animmap")) {
				bool numeric = false;
				arguments.value(0).toDouble(&numeric);
				valid = numeric && arguments.size() >= 2;
			} else if (directive == QStringLiteral("skyparms")) {
				bool numeric = false;
				arguments.value(1).toDouble(&numeric);
				valid = numeric && arguments.size() == 3;
			}
			if (!valid) {
				issue(QStringLiteral("shader-reference-arguments"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Invalid arguments for shader asset directive: %1").arg(firstToken(piece.text)), piece.line);
			}
		}
		if (depth == 1) {
			shader.directives << piece.text;
			for (const QString& reference : textureReferencesFromDirective(piece.text)) { appendUnique(&shader.textureReferences, reference); }
		} else if (depth == 2) {
			stage.directives << piece.text;
			const QString token = normalizedId(firstToken(piece.text));
			const QString value = directiveTail(piece.text);
			if (token == QStringLiteral("map") || token == QStringLiteral("clampmap")) { stage.mapDirective = value; }
			else if (token == QStringLiteral("blendfunc")) { stage.blendFunc = value; }
			else if (token == QStringLiteral("rgbgen")) { stage.rgbGen = value; }
			else if (token == QStringLiteral("alphagen")) { stage.alphaGen = value; }
			else if (token == QStringLiteral("tcmod")) { stage.tcMod = value; }
			for (const QString& reference : textureReferencesFromDirective(piece.text)) { appendUnique(&stage.textureReferences, reference); }
		}
	}
	if (depth > 0) {
		issue(QStringLiteral("shader-unclosed"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader block ended before its closing brace."), shader.startLine);
		if (depth >= 2) { finishStage(line, text.size()); }
		finishShader(line, text.size());
	}
	if (!pending.isEmpty()) { issue(QStringLiteral("shader-dangling-name"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader name has no body."), pendingLine); }
	if (document.shaders.isEmpty() && !pieces.isEmpty()) { issue(QStringLiteral("shader-empty"), QCoreApplication::translate("SlopStudioAdvancedStudio", "No idTech3 shader definitions were parsed."), 0); }
	return document;
}

bool loadShaderScript(const QString& path, ShaderDocument* document, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!document) {
		return false;
	}
	QString text;
	if (path.trimmed().isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader script path is empty.");
		}
		return false;
	}
	if (!decodeTextFile(path, &text, error)) {
		return false;
	}
	*document = parseShaderScriptText(text, QFileInfo(path).absoluteFilePath());
	return true;
}

bool setShaderStageDirective(ShaderDocument* document, const QString& shaderName, int stageIndex, const QString& directive, const QString& value, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!document) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "No shader document is loaded.");
		}
		return false;
	}
	if (shaderName.trimmed().isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader name is required.");
		}
		return false;
	}
	if (stageIndex < 0) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Stage index must be zero or greater.");
		}
		return false;
	}
	for (ShaderDefinition& shader : document->shaders) {
		if (QString::compare(shader.name, shaderName, Qt::CaseInsensitive) != 0) {
			continue;
		}
		if (stageIndex >= shader.stages.size()) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader stage index is out of range.");
			}
			return false;
		}
		setStageDirectiveValue(&shader.stages[stageIndex], directive, value);
		shader.textureReferences.clear();
		for (const QString& line : shader.directives) {
			for (const QString& reference : textureReferencesFromDirective(line)) {
				appendUnique(&shader.textureReferences, reference);
			}
		}
		for (const ShaderStage& stage : shader.stages) {
			for (const QString& reference : stage.textureReferences) {
				appendUnique(&shader.textureReferences, reference);
			}
		}
		document->editState = QStringLiteral("modified");
		return true;
	}
	if (error) {
		*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader was not found.");
	}
	return false;
}

QString shaderDocumentText(const ShaderDocument& document)
{
	QStringList lines;
	for (const ShaderDefinition& shader : document.shaders) {
		lines << shader.name;
		lines << QStringLiteral("{");
		for (const QString& directive : shader.directives) {
			lines << QStringLiteral("\t%1").arg(directive.trimmed());
		}
		for (const ShaderStage& stage : shader.stages) {
			lines << stageTextLines(stage);
		}
		lines << QStringLiteral("}");
		lines << QString();
	}
	return lines.join('\n').trimmed() + QLatin1Char('\n');
}

QStringList shaderGraphLines(const ShaderDocument& document)
{
	QStringList lines;
	if (document.shaders.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "No shader graph nodes.");
		return lines;
	}
	for (const ShaderDefinition& shader : document.shaders) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader %1: %2 stage(s), %3 texture reference(s)").arg(shader.name).arg(shader.stages.size()).arg(shader.textureReferences.size());
		for (const ShaderStage& stage : shader.stages) {
			lines << QStringLiteral("  [%1] map=%2 blend=%3 rgb=%4")
				.arg(stage.id)
				.arg(stage.mapDirective.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "none") : stage.mapDirective)
				.arg(stage.blendFunc.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "default") : stage.blendFunc)
				.arg(stage.rgbGen.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "identity") : stage.rgbGen);
			for (const QString& reference : stage.textureReferences) {
				lines << QStringLiteral("      -> %1").arg(reference);
			}
		}
	}
	return lines;
}

QStringList shaderStagePreviewLines(const ShaderDocument& document, const QString& shaderName, int stageIndex)
{
	QStringList lines;
	for (const ShaderDefinition& shader : document.shaders) {
		if (!shaderName.trimmed().isEmpty() && QString::compare(shader.name, shaderName, Qt::CaseInsensitive) != 0) {
			continue;
		}
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader: %1").arg(shader.name);
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Directives: %1").arg(shader.directives.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "none") : shader.directives.join(QStringLiteral("; ")));
		for (const ShaderStage& stage : shader.stages) {
			if (stageIndex >= 0 && stage.id != stageIndex) {
				continue;
			}
			lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Stage %1").arg(stage.id);
			lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "  Map: %1").arg(stage.mapDirective.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "none") : stage.mapDirective);
			lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "  Blend: %1").arg(stage.blendFunc.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "default") : stage.blendFunc);
			lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "  RGB: %1").arg(stage.rgbGen.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "identity") : stage.rgbGen);
			lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "  Alpha: %1").arg(stage.alphaGen.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "default") : stage.alphaGen);
			lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "  TC Mod: %1").arg(stage.tcMod.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "none") : stage.tcMod);
			lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "  Raw:");
			lines << stageTextLines(stage);
		}
	}
	if (lines.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "No matching shader stage.");
	}
	return lines;
}

QVector<ShaderReferenceValidation> validateShaderReferences(const ShaderDocument& document, const QStringList& mountedPackagePaths, QStringList* warnings)
{
	if (warnings) {
		warnings->clear();
	}
	QStringList references;
	for (const ShaderDefinition& shader : document.shaders) {
		for (const QString& reference : shader.textureReferences) {
			appendUnique(&references, reference);
		}
	}

	QVector<ShaderReferenceValidation> results;
	QSet<QString> available;
	QHash<QString, QString> sourceForPath;
	for (const QString& packagePath : mountedPackagePaths) {
		if (packagePath.trimmed().isEmpty()) {
			continue;
		}
		PackageArchive archive;
		QString error;
		if (!archive.load(packagePath, &error)) {
			if (warnings) {
				warnings->push_back(QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to mount %1: %2").arg(QDir::toNativeSeparators(packagePath), error));
			}
			continue;
		}
		for (const PackageEntry& entry : archive.entries()) {
			if (entry.kind != PackageEntryKind::File) {
				continue;
			}
			const QString normalized = normalizedVirtualPath(entry.virtualPath).toLower();
			available.insert(normalized);
			sourceForPath.insert(normalized, archive.sourcePath());
		}
	}
	if (mountedPackagePaths.isEmpty() && warnings) {
		warnings->push_back(QCoreApplication::translate("SlopStudioAdvancedStudio", "No package paths were supplied; references are listed but not resolved."));
	}

	const QStringList suffixes = {QString(), QStringLiteral(".tga"), QStringLiteral(".jpg"), QStringLiteral(".jpeg"), QStringLiteral(".png"), QStringLiteral(".dds")};
	for (const QString& reference : references) {
		ShaderReferenceValidation validation;
		validation.textureReference = reference;
		for (const QString& suffix : suffixes) {
			QString candidate = normalizedVirtualPath(reference);
			if (!suffix.isEmpty() && QFileInfo(candidate).suffix().isEmpty()) {
				candidate += suffix;
			}
			if (!validation.candidatePaths.contains(candidate)) {
				validation.candidatePaths << candidate;
			}
		}
		for (const QString& candidate : validation.candidatePaths) {
			const QString normalized = candidate.toLower();
			if (available.contains(normalized)) {
				validation.found = true;
				validation.foundInPackage = sourceForPath.value(normalized);
				break;
			}
		}
		results.push_back(validation);
	}
	return results;
}

QStringList shaderReferenceValidationLines(const QVector<ShaderReferenceValidation>& validation, const QStringList& warnings)
{
	QStringList lines;
	for (const ShaderReferenceValidation& result : validation) {
		lines << QStringLiteral("%1 [%2]").arg(result.textureReference, result.found ? QCoreApplication::translate("SlopStudioAdvancedStudio", "found") : QCoreApplication::translate("SlopStudioAdvancedStudio", "missing"));
		if (result.found) {
			lines << QStringLiteral("  %1").arg(QDir::toNativeSeparators(result.foundInPackage));
		} else {
			lines << QStringLiteral("  %1").arg(QCoreApplication::translate("SlopStudioAdvancedStudio", "Checked: %1").arg(result.candidatePaths.join(QStringLiteral(", "))));
		}
	}
	for (const QString& warning : warnings) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Warning: %1").arg(warning);
	}
	if (lines.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "No shader texture references.");
	}
	return lines;
}

ShaderSaveReport saveShaderScriptAs(const ShaderDocument& document, const QString& outputPath, bool dryRun, bool overwriteExisting)
{
	ShaderSaveReport report;
	report.sourcePath = document.sourcePath;
	report.outputPath = QFileInfo(outputPath).absoluteFilePath();
	report.dryRun = dryRun;
	report.editState = document.editState;
	if (outputPath.trimmed().isEmpty()) {
		report.errors << QCoreApplication::translate("SlopStudioAdvancedStudio", "Output path is required.");
		return report;
	}
	if (!dryRun && QFileInfo::exists(report.outputPath) && !overwriteExisting) {
		report.errors << QCoreApplication::translate("SlopStudioAdvancedStudio", "Output exists. Use overwrite to replace it.");
		return report;
	}
	const QString text = shaderDocumentText(document);
	report.summaryLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Shaders: %1").arg(document.shaders.size());
	report.summaryLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Bytes: %1").arg(text.toUtf8().size());
	if (dryRun) {
		report.summaryLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Dry run: shader text would be written.");
		return report;
	}
	const QFileInfo outputInfo(report.outputPath);
	if (!QDir().mkpath(outputInfo.absolutePath())) {
		report.errors << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to create output directory.");
		return report;
	}
	QSaveFile file(report.outputPath);
	if (!file.open(QIODevice::WriteOnly)) {
		report.errors << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to open shader output.");
		return report;
	}
	const QByteArray bytes = text.toUtf8();
	if (file.write(bytes) != bytes.size() || !file.commit()) {
		report.errors << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to write shader output.");
		return report;
	}
	report.written = true;
	report.editState = QStringLiteral("saved");
	report.summaryLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader text written.");
	return report;
}

QString shaderDocumentReportText(const ShaderDocument& document, const QVector<ShaderReferenceValidation>& validation, const QStringList& validationWarnings)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader script");
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Source: %1").arg(document.sourcePath.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "memory") : QDir::toNativeSeparators(document.sourcePath));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Shaders: %1").arg(document.shaders.size());
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Edit state: %1").arg(document.editState);
	lines << QString();
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Graph:");
	lines << shaderGraphLines(document);
	lines << QString();
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Preview:");
	lines << shaderStagePreviewLines(document);
	lines << QString();
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Reference validation:");
	lines << shaderReferenceValidationLines(validation, validationWarnings);
	if (!document.issues.isEmpty()) {
		lines << QString();
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Issues:");
		for (const AdvancedStudioIssue& issue : document.issues) {
			lines << issueLine(issue);
		}
	}
	return lines.join('\n');
}

QString shaderSaveReportText(const ShaderSaveReport& report)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader save-as");
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Source: %1").arg(QDir::toNativeSeparators(report.sourcePath));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Output: %1").arg(QDir::toNativeSeparators(report.outputPath));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Mode: %1").arg(report.dryRun ? QCoreApplication::translate("SlopStudioAdvancedStudio", "dry run") : QCoreApplication::translate("SlopStudioAdvancedStudio", "write"));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Written: %1").arg(report.written ? QCoreApplication::translate("SlopStudioAdvancedStudio", "yes") : QCoreApplication::translate("SlopStudioAdvancedStudio", "no"));
	lines << report.summaryLines;
	for (const QString& warning : report.warnings) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Warning: %1").arg(warning);
	}
	for (const QString& error : report.errors) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Error: %1").arg(error);
	}
	return lines.join('\n');
}

SpriteWorkflowPlan buildSpriteWorkflowPlan(const SpriteWorkflowRequest& request)
{
	SpriteWorkflowPlan plan;
	plan.engineFamily = normalizedId(request.engineFamily);
	plan.spriteName = request.spriteName.trimmed().isEmpty() ? QStringLiteral("SPRT") : request.spriteName.trimmed();
	plan.paletteId = request.paletteId.trimmed().isEmpty() ? QStringLiteral("generic") : request.paletteId.trimmed();
	plan.outputPackageRoot = normalizedVirtualPath(request.outputPackageRoot.trimmed().isEmpty() ? QStringLiteral("sprites") : request.outputPackageRoot);

	const int frameCount = std::clamp(request.frameCount, 1, 26);
	const int rotations = plan.engineFamily == QStringLiteral("doom") ? std::clamp(request.rotations, 0, 8) : 1;
	const QString prefix = safeSpritePrefix(plan.spriteName);
	if (request.frameCount != frameCount) {
		plan.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Frame count was clamped to the supported A-Z range.");
	}
	if (plan.engineFamily != QStringLiteral("doom") && plan.engineFamily != QStringLiteral("quake")) {
		plan.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unknown sprite engine requested; using Quake-style package naming.");
		plan.engineFamily = QStringLiteral("quake");
	}

	for (int frame = 0; frame < frameCount; ++frame) {
		const QChar frameId(QLatin1Char('A' + frame));
		if (plan.engineFamily == QStringLiteral("doom")) {
			const int rotationCount = rotations == 0 ? 1 : rotations;
			for (int rotation = 0; rotation < rotationCount; ++rotation) {
				SpriteFramePlan item;
				item.index = plan.frames.size();
				item.frameId = QString(frameId);
				item.rotationId = rotations == 0 ? QStringLiteral("0") : QString::number(rotation + 1);
				item.lumpName = QStringLiteral("%1%2%3").arg(prefix, item.frameId, item.rotationId);
				item.sourcePath = request.sourceFramePaths.value(frame);
				item.virtualPath = QStringLiteral("%1/%2.lmp").arg(plan.outputPackageRoot, item.lumpName).toLower();
				item.paletteAction = QCoreApplication::translate("SlopStudioAdvancedStudio", "Convert to Doom PLAYPAL-indexed image or verify source palette.");
				plan.frames.push_back(item);
			}
		} else {
			SpriteFramePlan item;
			item.index = plan.frames.size();
			item.frameId = QString(frameId);
			item.rotationId = QStringLiteral("single");
			item.lumpName = QStringLiteral("%1_%2").arg(sanitizePathToken(plan.spriteName), QString(frameId).toLower());
			item.sourcePath = request.sourceFramePaths.value(frame);
			item.virtualPath = QStringLiteral("%1/%2/frame_%3.png").arg(plan.outputPackageRoot, sanitizePathToken(plan.spriteName), QString(frameId).toLower());
			item.paletteAction = QCoreApplication::translate("SlopStudioAdvancedStudio", "Prepare frame for Quake SPR packing; keep source image staged until SPR writer is selected.");
			plan.frames.push_back(item);
		}
	}

	if (plan.engineFamily == QStringLiteral("quake")) {
		plan.stagingLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Quake SPR manifest: %1/%2.spr").arg(plan.outputPackageRoot, sanitizePathToken(plan.spriteName));
	}
	for (const SpriteFramePlan& frame : plan.frames) {
		plan.sequenceLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "%1: frame %2 rotation %3 -> %4").arg(frame.index).arg(frame.frameId, frame.rotationId, frame.lumpName);
		if (request.stageForPackage) {
			plan.stagingLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Stage %1 from %2").arg(frame.virtualPath, frame.sourcePath.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "<choose frame source>") : QDir::toNativeSeparators(frame.sourcePath));
		}
	}
	plan.palettePreviewLines = {
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Palette: %1").arg(plan.paletteId),
		plan.engineFamily == QStringLiteral("doom") ? QCoreApplication::translate("SlopStudioAdvancedStudio", "Doom workflow: PLAYPAL index preview, fullbright ranges, transparent cyan policy review.") : QCoreApplication::translate("SlopStudioAdvancedStudio", "Quake workflow: palette 0 transparency and colormap-aware preview before SPR packing."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Conversion remains staged; original source frames are preserved."),
	};
	plan.state = plan.warnings.isEmpty() ? OperationState::Completed : OperationState::Warning;
	return plan;
}

QString spriteWorkflowPlanText(const SpriteWorkflowPlan& plan)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Sprite workflow");
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Engine: %1").arg(plan.engineFamily);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Sprite: %1").arg(plan.spriteName);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Frames: %1").arg(plan.frames.size());
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Palette:");
	lines << plan.palettePreviewLines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Sequence:");
	lines << plan.sequenceLines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Package staging:");
	lines << (plan.stagingLines.isEmpty() ? QStringList {QCoreApplication::translate("SlopStudioAdvancedStudio", "No package staging requested.")} : plan.stagingLines);
	for (const QString& warning : plan.warnings) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Warning: %1").arg(warning);
	}
	return lines.join('\n');
}

QVector<LanguageServiceHook> defaultLanguageServiceHooks()
{
	return {
		{QStringLiteral("quakec"), QCoreApplication::translate("SlopStudioAdvancedStudio", "QuakeC"), {QStringLiteral("qc"), QStringLiteral("qh"), QStringLiteral("progs.src")}, {QCoreApplication::translate("SlopStudioAdvancedStudio", "outline"), QCoreApplication::translate("SlopStudioAdvancedStudio", "symbols"), QCoreApplication::translate("SlopStudioAdvancedStudio", "brace diagnostics"), QCoreApplication::translate("SlopStudioAdvancedStudio", "progs.src build entry points")}, QStringLiteral("fteqcc-lsp or custom QuakeC analyzer"), false, QCoreApplication::translate("SlopStudioAdvancedStudio", "Descriptor active; external language server not configured.")},
		{QStringLiteral("cpp"), QCoreApplication::translate("SlopStudioAdvancedStudio", "C and C++"), {QStringLiteral("c"), QStringLiteral("cc"), QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("h"), QStringLiteral("hh"), QStringLiteral("hpp"), QStringLiteral("hxx"), QStringLiteral("inl")}, {QCoreApplication::translate("SlopStudioAdvancedStudio", "outline"), QCoreApplication::translate("SlopStudioAdvancedStudio", "symbols"), QCoreApplication::translate("SlopStudioAdvancedStudio", "compiler diagnostics")}, QStringLiteral("clangd"), false, QCoreApplication::translate("SlopStudioAdvancedStudio", "Hook defined; user toolchain selection remains explicit.")},
		{QStringLiteral("idtech3-shader"), QCoreApplication::translate("SlopStudioAdvancedStudio", "idTech3 Shader"), {QStringLiteral("shader")}, {QCoreApplication::translate("SlopStudioAdvancedStudio", "shader graph"), QCoreApplication::translate("SlopStudioAdvancedStudio", "texture refs"), QCoreApplication::translate("SlopStudioAdvancedStudio", "round-trip edits")}, QStringLiteral("slopstudio shader parser"), true, QCoreApplication::translate("SlopStudioAdvancedStudio", "Built-in shader parser available.")},
		{QStringLiteral("entity-definition"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Entity Definitions"), {QStringLiteral("def"), QStringLiteral("ent"), QStringLiteral("fgd")}, {QCoreApplication::translate("SlopStudioAdvancedStudio", "outline"), QCoreApplication::translate("SlopStudioAdvancedStudio", "key/value snippets"), QCoreApplication::translate("SlopStudioAdvancedStudio", "spawnclass symbols")}, QStringLiteral("slopstudio entity analyzer"), true, QCoreApplication::translate("SlopStudioAdvancedStudio", "Built-in text analyzer available.")},
		{QStringLiteral("idtech-config"), QCoreApplication::translate("SlopStudioAdvancedStudio", "idTech Config"), {QStringLiteral("cfg"), QStringLiteral("rc"), QStringLiteral("arena"), QStringLiteral("skin"), QStringLiteral("menu"), QStringLiteral("bot")}, {QCoreApplication::translate("SlopStudioAdvancedStudio", "search"), QCoreApplication::translate("SlopStudioAdvancedStudio", "replace"), QCoreApplication::translate("SlopStudioAdvancedStudio", "alias, cvar and menu symbols")}, QStringLiteral("slopstudio config analyzer"), true, QCoreApplication::translate("SlopStudioAdvancedStudio", "Built-in text analyzer available.")},
		{QStringLiteral("zdoom-script"), QCoreApplication::translate("SlopStudioAdvancedStudio", "ZDoom scripts"), {QStringLiteral("acs"), QStringLiteral("dec"), QStringLiteral("zs"), QStringLiteral("zsc"), QStringLiteral("DECORATE"), QStringLiteral("ZSCRIPT"), QStringLiteral("SNDINFO"), QStringLiteral("MAPINFO"), QStringLiteral("ZMAPINFO")}, {QCoreApplication::translate("SlopStudioAdvancedStudio", "outline"), QCoreApplication::translate("SlopStudioAdvancedStudio", "actor classes and editor numbers"), QCoreApplication::translate("SlopStudioAdvancedStudio", "sounds and maps")}, QStringLiteral("slopstudio script scanner"), true, QCoreApplication::translate("SlopStudioAdvancedStudio", "Built-in script scanner available.")},
		{QStringLiteral("idtech4-script"), QCoreApplication::translate("SlopStudioAdvancedStudio", "idTech 4 scripts and GUIs"), {QStringLiteral("script"), QStringLiteral("gui"), QStringLiteral("mtr")}, {QCoreApplication::translate("SlopStudioAdvancedStudio", "outline"), QCoreApplication::translate("SlopStudioAdvancedStudio", "symbols")}, QStringLiteral("slopstudio script scanner"), true, QCoreApplication::translate("SlopStudioAdvancedStudio", "Built-in script scanner available.")},
	};
}

CodeWorkspaceIndex indexCodeWorkspace(const CodeWorkspaceIndexRequest& request)
{
	CodeWorkspaceIndex index;
	index.rootPath = QFileInfo(request.rootPath).absoluteFilePath();
	index.languageHooks = defaultLanguageServiceHooks();
	const QFileInfo rootInfo(index.rootPath);
	if (request.rootPath.trimmed().isEmpty() || !rootInfo.isDir() || rootInfo.isSymLink() || rootInfo.isJunction()) {
		index.state = OperationState::Failed;
		index.complete = false;
		index.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Project root must be an existing directory, not a link.");
		return index;
	}
	const int maxFiles = std::clamp(request.maxFiles, 1, 20000);
	const int maxEntries = std::clamp(request.maxEntries, 1, 100000);
	const int maxSymbols = std::clamp(request.maxSymbols, 1, 20000);
	const int maxDiagnostics = std::clamp(request.maxDiagnostics, 3, 10000);
	const qint64 maxFileBytes = std::clamp(request.maxFileBytes, 1ll, textDocumentByteLimit);
	const qint64 maxTotalBytes = std::clamp(request.maxTotalBytes, 1ll, 64ll * 1024 * 1024);
	const QString canonicalRoot = rootInfo.canonicalFilePath();
	const auto cancelled = [&]() {
		if (!request.isCancelled || !request.isCancelled()) { return false; }
		index.cancelled = true;
		index.complete = false;
		return true;
	};
	const auto markIncomplete = [&](const QString& reason) {
		index.complete = false;
		if (!index.warnings.contains(reason) && index.warnings.size() < 32) { index.warnings << reason; }
	};
	const auto pathKey = [](const QString& path) {
		const QString absolute = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
#ifdef Q_OS_WIN
		return absolute.toCaseFolded();
#else
		return absolute;
#endif
	};
	const auto insideRoot = [&](const QString& path) {
		const QString relative = QDir(canonicalRoot).relativeFilePath(path);
		return !QDir::isAbsolutePath(relative) && relative != QStringLiteral("..") && !relative.startsWith(QStringLiteral("../"));
	};
	const bool defaultExtensions = request.extensions.isEmpty();
	QStringList extensions = defaultExtensions ? defaultCodeExtensions() : request.extensions;
	for (QString& extension : extensions) {
		extension = extension.trimmed().toLower();
		if (extension.startsWith('.')) { extension.remove(0, 1); }
	}
	QHash<QString, QString> buffers;
	QHash<QString, QString> bufferErrors;
	qint64 bufferBytes = 0;
	for (const auto& buffer : request.buffers) {
		if (cancelled()) { break; }
		if (buffers.size() >= maxFiles) {
			markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Editor snapshots reached the source index file limit."));
			break;
		}
		const QFileInfo info(buffer.filePath);
		const QString parent = QFileInfo(info.absolutePath()).canonicalFilePath();
		if (buffer.filePath.isEmpty() || parent.isEmpty() || !insideRoot(parent)
			|| info.isSymLink() || info.isJunction() || (!info.canonicalFilePath().isEmpty() && !insideRoot(info.canonicalFilePath()))) {
			markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "An editor snapshot is outside the source root or follows a link."));
			continue;
		}
		const qint64 size = buffer.text.size() * qint64(sizeof(QChar));
		if (!buffer.error.isEmpty()) {
			buffers.insert(pathKey(buffer.filePath), QString());
			bufferErrors.insert(pathKey(buffer.filePath), buffer.error);
			continue;
		}
		if (size > maxFileBytes * 2 || bufferBytes + size > maxTotalBytes) {
			markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Editor snapshots reached the source index size limit."));
			buffers.insert(pathKey(buffer.filePath), QString());
			bufferErrors.insert(pathKey(buffer.filePath), QCoreApplication::translate("SlopStudioAdvancedStudio", "Editor snapshot exceeds the index size limit."));
			continue;
		}
		buffers.insert(pathKey(buffer.filePath), buffer.text);
		bufferBytes += size;
	}
	QSet<QString> seen;
	int candidates = 0;
	bool stopped = false;
	// The previous scan's per-file results, when it read this root the same
	// way: a saved file whose size and time still match is not read again.
	QStringList keyParts = extensions;
	keyParts.sort();
	const QString settingsKey = QStringLiteral("%1|%2|%3|%4|%5").arg(defaultExtensions ? QStringLiteral("default") : keyParts.join(QLatin1Char(';')),
		request.symbolQuery.trimmed()).arg(maxFileBytes).arg(maxSymbols).arg(maxDiagnostics);
	index.cache.rootPath = index.rootPath;
	index.cache.settingsKey = settingsKey;
	QHash<QString, const CodeIndexedFile*> previous;
	if (!request.previous.files.isEmpty() && request.previous.settingsKey == settingsKey && pathKey(request.previous.rootPath) == pathKey(index.rootPath)) {
		previous.reserve(request.previous.files.size());
		for (const CodeIndexedFile& file : request.previous.files) { previous.insert(pathKey(file.filePath), &file); }
	}
	const qint64 scanStarted = QDateTime::currentMSecsSinceEpoch();
	// A file's results join the index within its overall limits.
	const auto addResults = [&](const CodeIndexedFile& entry) {
		index.files.push_back(entry.file);
		bool limited = entry.partial;
		const qsizetype symbolRoom = std::max<qsizetype>(0, maxSymbols - index.symbols.size());
		if (entry.symbols.size() > symbolRoom) {
			index.symbols += entry.symbols.mid(0, symbolRoom);
			limited = true;
		} else {
			index.symbols += entry.symbols;
		}
		const qsizetype diagnosticRoom = std::max<qsizetype>(0, maxDiagnostics - index.diagnostics.size());
		if (entry.diagnostics.size() > diagnosticRoom) {
			index.diagnostics += entry.diagnostics.mid(0, diagnosticRoom);
			limited = true;
		} else {
			index.diagnostics += entry.diagnostics;
		}
		if (limited) { markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Symbol or diagnostic limits were reached, or a line exceeded 8192 characters.")); }
		if (request.progress) { request.progress(int(index.files.size()), int(index.symbols.size())); }
	};
	const auto addFile = [&](const QString& path, const QFileInfo& info) {
		const QString key = pathKey(path);
		if (seen.contains(key)) { return; }
		seen.insert(key);
		const QString suffix = info.fileName() == QStringLiteral("meson.build") ? QStringLiteral("meson") : info.suffix().toLower();
		const bool named = defaultExtensions && isNamedCodeSource(info);
		if (!named && !extensions.contains(suffix)) { return; }
		const QString languageId = !named ? languageForExtension(suffix)
			: info.suffix().isEmpty() ? QStringLiteral("zdoom-script") : QStringLiteral("quakec");
		if (++candidates > maxFiles) {
			markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "File scan stopped at %1 candidate files.").arg(maxFiles));
			stopped = true; return;
		}
		QString sourceText;
		qint64 sourceBytes = 0;
		const bool fromBuffer = buffers.contains(key);
		// Stat only: the listing already holds the size and time.
		const qint64 diskSize = fromBuffer || !info.isFile() ? -1 : info.size();
		const qint64 diskModified = diskSize < 0 ? 0 : info.lastModified(QTimeZone::UTC).toMSecsSinceEpoch();
		if (const CodeIndexedFile* earlier = diskSize < 0 ? nullptr : previous.value(key, nullptr);
			earlier && earlier->filePath == path && earlier->size == diskSize && earlier->modifiedMs == diskModified) {
			if (earlier->file.bytes > maxTotalBytes - index.bytesRead) {
				markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Source index reached its total input size limit."));
				stopped = true; return;
			}
			index.bytesRead += earlier->file.bytes;
			++index.filesReused;
			index.cache.files.push_back(*earlier);
			addResults(*earlier);
			return;
		}
		QString error;
		if (fromBuffer) {
			sourceText = buffers.value(key);
			sourceBytes = sourceText.size() * qint64(sizeof(QChar));
			error = bufferErrors.value(key);
		} else {
			QFile file(path);
			if (!info.isFile() || !file.open(QIODevice::ReadOnly)) {
				error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to read source file.");
			} else if (file.size() > maxFileBytes) {
				error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Source file exceeds the index size limit.");
			} else if (file.size() > maxTotalBytes - index.bytesRead) {
				markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Source index reached its total input size limit."));
				stopped = true; return;
			} else {
				const QByteArray bytes = file.read(std::min(maxFileBytes, maxTotalBytes - index.bytesRead) + 1);
				sourceBytes = bytes.size();
				index.bytesReadFromDisk += sourceBytes;
				if (file.error() != QFileDevice::NoError || !file.atEnd() || sourceBytes > maxFileBytes) {
					error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Source file could not be read completely within the index limit.");
				} else {
					const TextFileDocument document = slopstudio::decodeTextFile(bytes);
					if (!document.editable()) { error = document.error; }
					else { sourceText = document.text; }
				}
			}
		}
		if (sourceBytes > maxTotalBytes - index.bytesRead) {
			markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Source index reached its total input size limit."));
			stopped = true; return;
		}
		index.bytesRead += sourceBytes;
		if (!error.isEmpty()) {
			++index.filesSkipped;
			markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Some source files could not be indexed. Inspect the diagnostics."));
			if (index.diagnostics.size() < maxDiagnostics) { index.diagnostics.push_back({QStringLiteral("warning"), error, path, relativeToRoot(index.rootPath, path), 0, 0, QStringLiteral("read")}); }
			return;
		}
		if (cancelled()) { return; }
		CodeIndexedFile entry;
		entry.filePath = path;
		entry.size = diskSize;
		entry.modifiedMs = diskModified;
		entry.file = {path, relativeToRoot(index.rootPath, path), languageId, sourceBytes, int(sourceText.count('\n') + 1), fromBuffer};
		entry.symbols = symbolsFromText(index.rootPath, path, sourceText, request.symbolQuery, request.isCancelled, maxSymbols, &entry.partial);
		// The same checks as the Code page's Problems list and `code check`, and
		// the task markers in comments.
		entry.diagnostics = codeTextDiagnostics(index.rootPath, path, sourceText, true);
		if (cancelled()) { return; }
		// Kept for the next scan: a saved file read whole, not changed in the
		// last two seconds (its time may not yet show a change made just now).
		if (!fromBuffer && diskSize >= 0 && !entry.partial && diskModified + 2000 <= scanStarted) { index.cache.files.push_back(entry); }
		addResults(entry);
	};
	// Folders still to read, each with its depth below the root.
	QVector<QPair<QString, int>> pending {{index.rootPath, 0}};
	constexpr int kMaximumEntryPoints = 256;
	while (!pending.isEmpty() && !stopped && !cancelled()) {
		const auto [directory, depth] = pending.takeLast();
		const QFileInfo directoryInfo(directory);
		if (directoryInfo.isSymLink() || directoryInfo.isJunction() || !insideRoot(directoryInfo.canonicalFilePath())) { continue; }
		QDirIterator iterator(directory, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
		while (iterator.hasNext() && !stopped && !cancelled()) {
			const QString path = iterator.next();
			if (++index.entriesVisited > maxEntries) {
				markIncomplete(QCoreApplication::translate("SlopStudioAdvancedStudio", "Source index reached its directory entry limit."));
				stopped = true; break;
			}
			const QFileInfo info = iterator.fileInfo();
			if (info.isSymLink() || info.isJunction()) { continue; }
			if (info.isDir()) {
				if (!shouldSkipSourceDirectory(path) && (request.maxDepth < 0 || depth < request.maxDepth)) { pending.push_back({path, depth + 1}); }
			} else if (info.isFile() && insideRoot(info.canonicalFilePath())) {
				if (const QString kind = buildEntryPointKind(info); !kind.isEmpty() && index.buildEntryPoints.size() < kMaximumEntryPoints) {
					index.buildEntryPoints.push_back({info.absoluteFilePath(), relativeToRoot(index.rootPath, info.absoluteFilePath()), kind});
				}
				addFile(path, info);
			}
		}
	}
	// An open file deleted on disk still has a navigable editor snapshot.
	for (const auto& buffer : request.buffers) {
		if (stopped || cancelled()) { break; }
		if (buffers.contains(pathKey(buffer.filePath))) {
			const QString path = QFileInfo(buffer.filePath).absoluteFilePath();
			addFile(path, QFileInfo(path));
		}
	}
	cancelled();
	std::sort(index.files.begin(), index.files.end(), [](const CodeSourceFile& left, const CodeSourceFile& right) { return left.relativePath < right.relativePath; });
	for (const CodeSourceFile& file : index.files) { index.treeLines << QStringLiteral("%1 [%2, %3 lines]").arg(file.relativePath, file.languageId).arg(file.lineCount); }
	// The files that build the project's code, as found; nothing is invented.
	std::sort(index.buildEntryPoints.begin(), index.buildEntryPoints.end(), [](const CodeBuildEntryPoint& left, const CodeBuildEntryPoint& right) {
		return left.relativePath < right.relativePath;
	});
	for (const CodeBuildEntryPoint& entry : std::as_const(index.buildEntryPoints)) {
		index.buildTaskLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "%1: %2").arg(entry.relativePath, buildEntryPointLabel(entry.kind));
	}
	index.state = index.cancelled ? OperationState::Cancelled : index.complete ? OperationState::Completed : OperationState::Warning;
	return index;
}

QString codeWorkspaceIndexText(const CodeWorkspaceIndex& index)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Code workspace");
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Root: %1").arg(QDir::toNativeSeparators(index.rootPath));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Files: %1").arg(index.files.size());
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Symbols: %1").arg(index.symbols.size());
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Diagnostics: %1").arg(index.diagnostics.size());
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Complete: %1; skipped files: %2; input bytes: %3").arg(index.complete ? QStringLiteral("true") : QStringLiteral("false")).arg(index.filesSkipped).arg(index.bytesRead);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Source tree:");
	lines << (index.treeLines.isEmpty() ? QStringList {QCoreApplication::translate("SlopStudioAdvancedStudio", "No source files indexed.")} : index.treeLines.mid(0, 80));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Language hooks:");
	for (const LanguageServiceHook& hook : index.languageHooks) {
		lines << QStringLiteral("- %1 [%2]: %3").arg(hook.displayName, hook.languageId, hook.status);
	}
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Symbols:");
	for (const CodeSymbol& symbol : index.symbols.mid(0, 80)) {
		lines << QStringLiteral("- %1 %2 at %3:%4").arg(codeSymbolKindLabel(symbol.kind), symbol.name, symbol.relativePath).arg(symbol.line);
	}
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Build entry points:");
	lines << (index.buildTaskLines.isEmpty() ? QStringList {QCoreApplication::translate("SlopStudioAdvancedStudio", "No progs.src, Makefile, CMakeLists.txt, meson.build, ACS or .q3asm file found.")}
		: index.buildTaskLines);
	for (const CodeDiagnostic& diagnostic : index.diagnostics.mid(0, 80)) {
		lines << QStringLiteral("%1: %2:%3 %4").arg(diagnostic.severity, diagnostic.relativePath).arg(diagnostic.line).arg(diagnostic.message);
	}
	for (const QString& warning : index.warnings) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Warning: %1").arg(warning);
	}
	return lines.join('\n');
}

QStringList extensionTrustModelLines()
{
	return {
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Manifest schema: slopstudio.extension.json with id, version, trustLevel, sandbox, capabilities, commands, and generatedFiles."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Trust levels: bundled, workspace, user-approved, disabled. Disabled extensions are discoverable but not executable."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Sandbox models: metadata-only, command-plan, staged-files. File writes must be represented as staged generated files before package/project import."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Command execution requires explicit allowExecution plus a non-disabled trust level; dry-run planning is the default."),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Programs and working directories are resolved relative to the extension root unless absolute paths are deliberately supplied by an approved manifest."),
	};
}

bool loadExtensionManifest(const QString& manifestPath, ExtensionManifest* manifest, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!manifest) {
		return false;
	}
	QFile file(manifestPath);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to open extension manifest.");
		}
		return false;
	}
	const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
	if (!document.isObject()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension manifest is not a JSON object.");
		}
		return false;
	}
	const QJsonObject object = document.object();
	ExtensionManifest parsed;
	parsed.manifestPath = QFileInfo(manifestPath).absoluteFilePath();
	parsed.rootPath = QFileInfo(parsed.manifestPath).absolutePath();
	parsed.schemaVersion = object.value(QStringLiteral("schemaVersion")).toInt(ExtensionManifest::kSchemaVersion);
	parsed.id = normalizedId(object.value(QStringLiteral("id")).toString());
	parsed.displayName = object.value(QStringLiteral("displayName")).toString(parsed.id);
	parsed.version = object.value(QStringLiteral("version")).toString(QStringLiteral("0.0.0"));
	parsed.description = object.value(QStringLiteral("description")).toString();
	parsed.trustLevel = normalizedId(object.value(QStringLiteral("trustLevel")).toString(QStringLiteral("workspace")));
	parsed.sandboxModel = normalizedId(object.value(QStringLiteral("sandbox")).toString(object.value(QStringLiteral("sandboxModel")).toString(QStringLiteral("command-plan"))));
	parsed.capabilities = jsonStringArray(object.value(QStringLiteral("capabilities")));
	if (parsed.id.isEmpty()) {
		parsed.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Manifest id is missing.");
	}
	if (!QStringList {QStringLiteral("bundled"), QStringLiteral("workspace"), QStringLiteral("user-approved"), QStringLiteral("disabled")}.contains(parsed.trustLevel)) {
		parsed.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unknown trust level; command execution will be blocked.");
		parsed.trustLevel = QStringLiteral("disabled");
	}
	if (!QStringList {QStringLiteral("metadata-only"), QStringLiteral("command-plan"), QStringLiteral("staged-files")}.contains(parsed.sandboxModel)) {
		parsed.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unknown sandbox model; using metadata-only.");
		parsed.sandboxModel = QStringLiteral("metadata-only");
	}

	const QJsonArray commands = object.value(QStringLiteral("commands")).toArray();
	for (const QJsonValue& value : commands) {
		if (!value.isObject()) {
			continue;
		}
		const QJsonObject commandObject = value.toObject();
		ExtensionCommandDescriptor command;
		command.id = normalizedId(commandObject.value(QStringLiteral("id")).toString());
		command.displayName = commandObject.value(QStringLiteral("displayName")).toString(command.id);
		command.description = commandObject.value(QStringLiteral("description")).toString();
		command.program = commandObject.value(QStringLiteral("program")).toString();
		command.arguments = jsonStringArray(commandObject.value(QStringLiteral("arguments")));
		command.workingDirectory = commandObject.value(QStringLiteral("workingDirectory")).toString(QStringLiteral("${extensionRoot}"));
		command.capabilities = jsonStringArray(commandObject.value(QStringLiteral("capabilities")));
		command.requiresApproval = commandObject.value(QStringLiteral("requiresApproval")).toBool(true);
		for (const QJsonValue& fileValue : commandObject.value(QStringLiteral("generatedFiles")).toArray()) {
			if (fileValue.isObject()) {
				command.generatedFiles.push_back(generatedFileFromJson(fileValue.toObject()));
			}
		}
		if (command.id.isEmpty()) {
			parsed.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "An extension command is missing an id.");
			continue;
		}
		parsed.commands.push_back(command);
	}
	if (parsed.commands.isEmpty()) {
		parsed.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "No extension commands are declared.");
	}
	*manifest = parsed;
	return true;
}

ExtensionDiscoveryResult discoverExtensions(const QStringList& searchRoots)
{
	ExtensionDiscoveryResult result;
	result.searchRoots = searchRoots;
	for (const QString& root : searchRoots) {
		if (root.trimmed().isEmpty()) {
			continue;
		}
		const QFileInfo rootInfo(root);
		if (!rootInfo.exists()) {
			result.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension root does not exist: %1").arg(QDir::toNativeSeparators(root));
			continue;
		}
		if (rootInfo.isFile() && isCurrentOrLegacyStudioName(rootInfo.fileName(), QStringLiteral("slopstudio.extension.json"))) {
			ExtensionManifest manifest;
			QString error;
			if (loadExtensionManifest(rootInfo.absoluteFilePath(), &manifest, &error)) {
				result.manifests.push_back(manifest);
			} else {
				result.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to load %1: %2").arg(QDir::toNativeSeparators(rootInfo.absoluteFilePath()), error);
			}
			continue;
		}
		QDirIterator iterator(rootInfo.absoluteFilePath(), {QStringLiteral("slopstudio.extension.json"), legacyStudioId(QStringLiteral("slopstudio.extension.json"))}, QDir::Files, QDirIterator::Subdirectories);
		while (iterator.hasNext()) {
			ExtensionManifest manifest;
			QString error;
			const QString path = iterator.next();
			if (loadExtensionManifest(path, &manifest, &error)) {
				result.manifests.push_back(manifest);
			} else {
				result.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Unable to load %1: %2").arg(QDir::toNativeSeparators(path), error);
			}
		}
	}
	result.state = result.warnings.isEmpty() ? OperationState::Completed : OperationState::Warning;
	return result;
}

ExtensionCommandPlan buildExtensionCommandPlan(const ExtensionManifest& manifest, const QString& commandId, const QStringList& extraArguments, bool dryRun, bool allowExecution)
{
	ExtensionCommandPlan plan;
	plan.manifest = manifest;
	plan.dryRun = dryRun;
	plan.executionAllowed = allowExecution && !dryRun;
	const QString normalizedCommand = normalizedId(commandId);
	for (const ExtensionCommandDescriptor& command : manifest.commands) {
		if (command.id == normalizedCommand) {
			plan.command = command;
			break;
		}
	}
	if (plan.command.id.isEmpty()) {
		plan.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension command was not found.");
		plan.state = OperationState::Failed;
		return plan;
	}
	plan.program = substitutedExtensionValue(plan.command.program, manifest);
	for (const QString& argument : plan.command.arguments) {
		plan.arguments << substitutedExtensionValue(argument, manifest);
	}
	plan.arguments += extraArguments;
	plan.workingDirectory = substitutedExtensionValue(plan.command.workingDirectory, manifest);
	if (plan.workingDirectory.trimmed().isEmpty()) {
		plan.workingDirectory = manifest.rootPath;
	}
	if (manifest.trustLevel == QStringLiteral("disabled")) {
		plan.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension trust level is disabled; execution is blocked.");
		plan.executionAllowed = false;
	}
	if (manifest.sandboxModel == QStringLiteral("metadata-only")) {
		plan.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Metadata-only sandbox blocks command execution.");
		plan.executionAllowed = false;
	}
	if (plan.command.requiresApproval && !allowExecution) {
		plan.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Command requires approval; dry-run plan is available.");
	}
	if (plan.program.trimmed().isEmpty()) {
		plan.warnings << QCoreApplication::translate("SlopStudioAdvancedStudio", "Command program is empty.");
		plan.state = OperationState::Failed;
	} else {
		plan.state = plan.executionAllowed ? OperationState::Queued : OperationState::Warning;
	}
	for (const ExtensionGeneratedFile& file : plan.command.generatedFiles) {
		plan.stagingLines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Stage generated file %1: %2").arg(file.virtualPath, file.summary.isEmpty() ? file.sourceDescription : file.summary);
	}
	return plan;
}

ExtensionCommandResult runExtensionCommand(const ExtensionCommandPlan& plan, int timeoutMs)
{
	ExtensionCommandResult result;
	result.plan = plan;
	result.dryRun = plan.dryRun || !plan.executionAllowed;
	result.finishedUtc = QDateTime::currentDateTimeUtc();
	if (result.dryRun) {
		result.state = plan.state == OperationState::Failed ? OperationState::Failed : OperationState::Warning;
		result.error = plan.state == OperationState::Failed ? QCoreApplication::translate("SlopStudioAdvancedStudio", "Command plan is invalid.") : QCoreApplication::translate("SlopStudioAdvancedStudio", "Dry run only; command was not started.");
		return result;
	}
	QProcess process;
	process.setProgram(plan.program);
	process.setArguments(plan.arguments);
	process.setWorkingDirectory(plan.workingDirectory);
	process.start();
	if (!process.waitForStarted(5000)) {
		result.error = process.errorString();
		result.state = OperationState::Failed;
		return result;
	}
	result.started = true;
	if (!process.waitForFinished(timeoutMs)) {
		process.kill();
		process.waitForFinished(1000);
		result.error = QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension command timed out.");
		result.state = OperationState::Failed;
		return result;
	}
	result.exitCode = process.exitCode();
	result.stdoutText = QString::fromUtf8(process.readAllStandardOutput());
	result.stderrText = QString::fromUtf8(process.readAllStandardError());
	result.state = result.exitCode == 0 ? OperationState::Completed : OperationState::Failed;
	return result;
}

QString extensionManifestText(const ExtensionManifest& manifest)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension: %1 [%2]").arg(manifest.displayName, manifest.id);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Version: %1").arg(manifest.version);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Trust: %1").arg(manifest.trustLevel);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Sandbox: %1").arg(manifest.sandboxModel);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Root: %1").arg(QDir::toNativeSeparators(manifest.rootPath));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Capabilities: %1").arg(manifest.capabilities.isEmpty() ? QCoreApplication::translate("SlopStudioAdvancedStudio", "none") : manifest.capabilities.join(QStringLiteral(", ")));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Commands:");
	for (const ExtensionCommandDescriptor& command : manifest.commands) {
		lines << QStringLiteral("- %1 [%2]: %3").arg(command.displayName, command.id, command.description);
		lines << QStringLiteral("  %1 %2").arg(command.program, command.arguments.join(QLatin1Char(' ')));
		for (const ExtensionGeneratedFile& file : command.generatedFiles) {
			lines << QStringLiteral("  %1").arg(QCoreApplication::translate("SlopStudioAdvancedStudio", "Stages: %1").arg(file.virtualPath));
		}
	}
	for (const QString& warning : manifest.warnings) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Warning: %1").arg(warning);
	}
	return lines.join('\n');
}

QString extensionDiscoveryText(const ExtensionDiscoveryResult& result)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension discovery");
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Roots: %1").arg(result.searchRoots.join(QStringLiteral("; ")));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extensions: %1").arg(result.manifests.size());
	for (const ExtensionManifest& manifest : result.manifests) {
		lines << extensionManifestText(manifest);
	}
	for (const QString& warning : result.warnings) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Warning: %1").arg(warning);
	}
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Trust model:");
	lines << extensionTrustModelLines();
	return lines.join('\n');
}

QString extensionCommandPlanText(const ExtensionCommandPlan& plan)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension command plan");
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Extension: %1").arg(plan.manifest.id);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Command: %1").arg(plan.command.id);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Program: %1").arg(QDir::toNativeSeparators(plan.program));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Arguments: %1").arg(plan.arguments.join(QLatin1Char(' ')));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Working directory: %1").arg(QDir::toNativeSeparators(plan.workingDirectory));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Dry run: %1").arg(plan.dryRun ? QCoreApplication::translate("SlopStudioAdvancedStudio", "yes") : QCoreApplication::translate("SlopStudioAdvancedStudio", "no"));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Execution allowed: %1").arg(plan.executionAllowed ? QCoreApplication::translate("SlopStudioAdvancedStudio", "yes") : QCoreApplication::translate("SlopStudioAdvancedStudio", "no"));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Generated file staging:");
	lines << (plan.stagingLines.isEmpty() ? QStringList {QCoreApplication::translate("SlopStudioAdvancedStudio", "No generated files declared.")} : plan.stagingLines);
	for (const QString& warning : plan.warnings) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Warning: %1").arg(warning);
	}
	return lines.join('\n');
}

QString extensionCommandResultText(const ExtensionCommandResult& result)
{
	QStringList lines;
	lines << extensionCommandPlanText(result.plan);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Started: %1").arg(result.started ? QCoreApplication::translate("SlopStudioAdvancedStudio", "yes") : QCoreApplication::translate("SlopStudioAdvancedStudio", "no"));
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Exit code: %1").arg(result.exitCode);
	if (!result.stdoutText.trimmed().isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Stdout:");
		lines << result.stdoutText.trimmed();
	}
	if (!result.stderrText.trimmed().isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Stderr:");
		lines << result.stderrText.trimmed();
	}
	if (!result.error.trimmed().isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Result: %1").arg(result.error);
	}
	return lines.join('\n');
}

static AiWorkflowResult makeCreationWorkflow(const QString& workflowId, const QString& title, const QString& prompt, const QString& capability, const QString& stagedId, const QString& stagedKind, const QString& stagedLabel, const QString& proposedPath, const QStringList& previewLines, const QStringList& actions, const AiAutomationPreferences& preferences, const QString& providerId, const QString& modelId)
{
	const AiAutomationPreferences normalized = normalizedAiAutomationPreferences(preferences);
	QString provider = providerId.trimmed().isEmpty() ? normalized.preferredCodingConnectorId : providerId;
	if (provider.trimmed().isEmpty()) {
		provider = normalized.aiFreeMode || normalized.projectAiFree ? QStringLiteral("local-offline") : defaultAiReasoningConnectorId();
	}
	QString model = modelId.trimmed().isEmpty() ? defaultAiModelId(provider, capability) : modelId;
	AiWorkflowResult result;
	result.title = title;
	result.summary = QCoreApplication::translate("SlopStudioAdvancedStudio", "Reviewable %1 proposal generated without writing files.").arg(title.toLower());
	result.reviewableText = previewLines.join('\n');
	result.nextActions = actions;
	result.diagnostics = {QCoreApplication::translate("SlopStudioAdvancedStudio", "No provider call was made; output is deterministic local scaffold text.")};
	result.manifest = defaultAiWorkflowManifest(workflowId, provider, model, prompt);
	result.manifest.contextSummary = QCoreApplication::translate("SlopStudioAdvancedStudio", "Prompt text, SlopStudio tool descriptors, and local project/package conventions only.");
	result.manifest.toolCalls.push_back({QStringLiteral("staged-text-edit"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Generated staged text output for review."), OperationState::Completed, {prompt}, {proposedPath}, {}, true, true});
	result.manifest.stagedOutputs.push_back({stagedId, stagedKind, stagedLabel, proposedPath, result.summary, previewLines, true});
	result.manifest.approvalState = QStringLiteral("review-required");
	return result;
}

AiWorkflowResult promptToShaderScaffoldAiExperiment(const QString& prompt, const AiAutomationPreferences& preferences, const QString& providerId, const QString& modelId)
{
	const QString shaderName = safeShaderName(prompt);
	QStringList preview;
	preview << shaderName;
	preview << QStringLiteral("{");
	preview << QStringLiteral("\tqer_editorimage %1_editor").arg(shaderName);
	preview << QStringLiteral("\tsurfaceparm nomarks");
	preview << QStringLiteral("\t{");
	preview << QStringLiteral("\t\tmap %1_d").arg(shaderName);
	preview << QStringLiteral("\t\trgbGen identity");
	preview << QStringLiteral("\t}");
	preview << QStringLiteral("\t{");
	preview << QStringLiteral("\t\tmap %1_glow").arg(shaderName);
	preview << QStringLiteral("\t\tblendFunc GL_ONE GL_ONE");
	preview << QStringLiteral("\t\trgbGen wave sin 0.5 0.5 0 1");
	preview << QStringLiteral("\t}");
	preview << QStringLiteral("}");
	return makeCreationWorkflow(QStringLiteral("prompt-to-shader-scaffold"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader Scaffold"), prompt, QStringLiteral("coding"), QStringLiteral("shader-scaffold"), QStringLiteral("shader"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Shader scaffold"), QStringLiteral("scripts/slopstudio/generated.shader"), preview, {QCoreApplication::translate("SlopStudioAdvancedStudio", "Review shader name, qer_editorimage, stage maps, and blend modes."), QCoreApplication::translate("SlopStudioAdvancedStudio", "Run shader inspect and shader validate with mounted packages before staging.")}, preferences, providerId, modelId);
}

AiWorkflowResult promptToEntityDefinitionAiExperiment(const QString& prompt, const AiAutomationPreferences& preferences, const QString& providerId, const QString& modelId)
{
	const QString entityName = QStringLiteral("slopstudio_%1").arg(sanitizePathToken(prompt).replace('-', '_').left(32));
	const QStringList preview = {
		QStringLiteral("/*QUAKED %1 (0.2 0.8 1.0) (-16 -16 -24) (16 16 48)").arg(entityName),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Review generated keys before copying into a .def or .ent file."),
		QStringLiteral("-------- KEYS --------"),
		QStringLiteral("\"targetname\" : \"Optional target name.\""),
		QStringLiteral("\"message\" : \"Editor-facing note or trigger text.\""),
		QStringLiteral("-------- SPAWNFLAGS --------"),
		QStringLiteral("1 : initially disabled"),
		QStringLiteral("*/"),
		QStringLiteral("{"),
		QStringLiteral("\"classname\" \"%1\"").arg(entityName),
		QStringLiteral("\"editor_usage\" \"%1\"").arg(prompt.left(96).replace('"', '\'')),
		QStringLiteral("}"),
	};
	return makeCreationWorkflow(QStringLiteral("prompt-to-entity-definition"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Entity Definition Snippet"), prompt, QStringLiteral("coding"), QStringLiteral("entity-definition"), QStringLiteral("entity-definition"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Entity definition snippet"), QStringLiteral("scripts/slopstudio/generated.def"), preview, {QCoreApplication::translate("SlopStudioAdvancedStudio", "Review bbox, keys, spawnflags, and classname against the target engine."), QCoreApplication::translate("SlopStudioAdvancedStudio", "Stage as a text edit only after package/project validation passes.")}, preferences, providerId, modelId);
}

AiWorkflowResult promptToPackageValidationPlanAiExperiment(const QString& prompt, const QString& packagePath, const AiAutomationPreferences& preferences, const QString& providerId, const QString& modelId)
{
	const QString package = packagePath.trimmed().isEmpty() ? QStringLiteral("<package-path>") : packagePath;
	const QStringList preview = {
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Package validation plan"),
		QStringLiteral("slopstudio --cli package validate \"%1\" --json").arg(package),
		QStringLiteral("slopstudio --cli package list \"%1\" --json").arg(package),
		QStringLiteral("slopstudio --cli shader inspect <shader-file> --package \"%1\" --json").arg(package),
		QStringLiteral("slopstudio --cli asset find <project-root> --find \"%1\" --json").arg(prompt.left(32).replace('"', '\'')),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Review archive warnings, missing shader references, generated-file staging, and release manifest output before save-as."),
	};
	return makeCreationWorkflow(QStringLiteral("prompt-to-package-validation-plan"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Package Validation Plan"), prompt, QStringLiteral("reasoning"), QStringLiteral("package-validation-plan"), QStringLiteral("plan"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Package validation plan"), QStringLiteral(".slopstudio/ai-staged/package-validation-plan.txt"), preview, {QCoreApplication::translate("SlopStudioAdvancedStudio", "Run validation commands in dry-run or JSON mode first."), QCoreApplication::translate("SlopStudioAdvancedStudio", "Use package stage/save-as only after blockers are cleared.")}, preferences, providerId, modelId);
}

AiWorkflowResult promptToBatchConversionRecipeAiExperiment(const QString& prompt, const AiAutomationPreferences& preferences, const QString& providerId, const QString& modelId)
{
	const QString lower = prompt.toLower();
	const QString format = lower.contains(QStringLiteral("jpg")) || lower.contains(QStringLiteral("jpeg")) ? QStringLiteral("jpg") : QStringLiteral("png");
	const QString palette = lower.contains(QStringLiteral("doom")) ? QStringLiteral("indexed") : lower.contains(QStringLiteral("gray")) ? QStringLiteral("grayscale") : QStringLiteral("indexed");
	const QStringList preview = {
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Batch conversion recipe"),
		QStringLiteral("slopstudio --cli asset convert <package> --output <converted-folder> --format %1 --palette %2 --dry-run --json").arg(format, palette),
		QStringLiteral("slopstudio --cli sprite plan --engine doom --name SPRT --frames 4 --rotations 8 --palette %1 --package-root sprites --json").arg(palette),
		QCoreApplication::translate("SlopStudioAdvancedStudio", "Review dimensions, palette loss, staged paths, and package save-as conflicts before writing converted files."),
	};
	return makeCreationWorkflow(QStringLiteral("prompt-to-batch-conversion-recipe"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Batch Conversion Recipe"), prompt, QStringLiteral("coding"), QStringLiteral("batch-conversion-recipe"), QStringLiteral("recipe"), QCoreApplication::translate("SlopStudioAdvancedStudio", "Batch conversion recipe"), QStringLiteral(".slopstudio/ai-staged/batch-conversion.txt"), preview, {QCoreApplication::translate("SlopStudioAdvancedStudio", "Run the conversion command in dry-run mode."), QCoreApplication::translate("SlopStudioAdvancedStudio", "Inspect generated images and sprite frame sequence before package staging.")}, preferences, providerId, modelId);
}

QString aiProposalReviewSurfaceText(const AiWorkflowResult& result)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "AI Proposal Review");
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Summary: %1").arg(result.summary);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Provider/model: %1 / %2").arg(result.manifest.providerId, result.manifest.modelId);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Approval: %1").arg(result.manifest.approvalState);
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Context used:");
	lines << result.manifest.contextSummary;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Generated actions:");
	for (const AiWorkflowToolCall& call : result.manifest.toolCalls) {
		lines << QStringLiteral("- %1: %2").arg(call.toolId, call.summary);
	}
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Staged outputs:");
	for (const AiStagedOutput& output : result.manifest.stagedOutputs) {
		lines << QStringLiteral("- %1 [%2] %3").arg(output.label, output.kind, output.proposedPath);
	}
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Prompt log:");
	lines << result.manifest.prompt;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Response preview:");
	lines << result.reviewableText;
	lines << QCoreApplication::translate("SlopStudioAdvancedStudio", "Validation:");
	lines << result.manifest.validationSummary;
	return lines.join('\n');
}

} // namespace slopstudio
