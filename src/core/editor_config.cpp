#include "core/editor_config.h"

// Follows the EditorConfig specification (https://spec.editorconfig.org/,
// version 0.17.2, read 2026-11-26): the file format (full-line comments only),
// the search from a file's folder up to `root = true`, glob matching and the
// meaning of the defined properties. Where it is silent, a {n..m} number with
// a leading zero does not match, as in the reference cores. The
// implementation is SlopStudio's own; see docs/CREDITS.md.

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>

#include <algorithm>
#include <utility>

namespace slopstudio {
namespace {

// Folders climbed at most, however deep the file is.
constexpr int kFolderLimit = 64;
// An .editorconfig larger than this is reported and not read.
constexpr qint64 kFileByteLimit = 1024 * 1024;
// The specification's limits: longer section names, keys and values are
// ignored.
constexpr qsizetype kSectionLimit = 4096;
constexpr qsizetype kKeyLimit = 1024;
constexpr qsizetype kValueLimit = 4096;
// indent_size and tab_width beyond this are not used.
constexpr int kWidthLimit = 64;

// The properties the specification defines, in the order they are reported.
const QStringList& definedProperties()
{
	static const QStringList names {
		QStringLiteral("indent_style"),
		QStringLiteral("indent_size"),
		QStringLiteral("tab_width"),
		QStringLiteral("end_of_line"),
		QStringLiteral("charset"),
		QStringLiteral("trim_trailing_whitespace"),
		QStringLiteral("insert_final_newline"),
	};
	return names;
}

// ---- Globs --------------------------------------------------------------

// A glob as a regular expression, with the bounds of its {n..m} groups in
// the order of their capture groups.
struct CompiledGlob {
	QRegularExpression expression;
	QVector<std::pair<qint64, qint64>> ranges;
};

QString escapedCharacter(QChar character)
{
	return QRegularExpression::escape(QString(character));
}

// The index of the '}' closing the '{' at `open`, or -1, and whether a ','
// stands between them outside nested braces.
qsizetype closingBrace(QStringView glob, qsizetype open, bool* comma)
{
	*comma = false;
	int depth = 0;
	for (qsizetype index = open + 1; index < glob.size(); ++index) {
		const QChar character = glob[index];
		if (character == QLatin1Char('\\')) {
			++index;
		} else if (character == QLatin1Char('{')) {
			++depth;
		} else if (character == QLatin1Char('}')) {
			if (depth == 0) {
				return index;
			}
			--depth;
		} else if (character == QLatin1Char(',') && depth == 0) {
			*comma = true;
		}
	}
	return -1;
}

QString translateGlob(QStringView glob, QVector<std::pair<qint64, qint64>>* ranges);

// The alternatives of a {a,b,c} group, split at the commas outside nested
// braces, each translated.
QString translateAlternatives(QStringView inner, QVector<std::pair<qint64, qint64>>* ranges)
{
	QString out = QStringLiteral("(?:");
	int depth = 0;
	qsizetype start = 0;
	qsizetype index = 0;
	bool first = true;
	while (true) {
		const bool end = index >= inner.size();
		if (!end) {
			const QChar character = inner[index];
			if (character == QLatin1Char('\\')) {
				index += 2;
				continue;
			}
			if (character == QLatin1Char('{')) {
				++depth;
			} else if (character == QLatin1Char('}')) {
				--depth;
			}
			if (character != QLatin1Char(',') || depth != 0) {
				++index;
				continue;
			}
		}
		if (!first) {
			out += QLatin1Char('|');
		}
		first = false;
		const qsizetype stop = std::min(index, inner.size());
		out += translateGlob(inner.sliced(start, stop - start), ranges);
		if (end) {
			break;
		}
		start = index + 1;
		++index;
	}
	return out + QLatin1Char(')');
}

QString translateGlob(QStringView glob, QVector<std::pair<qint64, qint64>>* ranges)
{
	static const QRegularExpression numericRange(QStringLiteral("\\A([+-]?\\d+)\\.\\.([+-]?\\d+)\\z"));
	QString out;
	const qsizetype length = glob.size();
	for (qsizetype index = 0; index < length; ++index) {
		const QChar character = glob[index];
		switch (character.unicode()) {
		case '\\':
			// The next character, taken literally.
			if (index + 1 < length) {
				out += escapedCharacter(glob[++index]);
			} else {
				out += QStringLiteral("\\\\");
			}
			break;
		case '*':
			if (index + 1 < length && glob[index + 1] == QLatin1Char('*')) {
				out += QStringLiteral(".*");
				while (index + 1 < length && glob[index + 1] == QLatin1Char('*')) {
					++index;
				}
			} else {
				out += QStringLiteral("[^/]*");
			}
			break;
		case '?':
			out += QStringLiteral("[^/]");
			break;
		case '[': {
			// A set up to the next ']'. One holding a '/' is no set, as path
			// separators never match one; nor is a '[' that is never closed.
			qsizetype from = index + 1;
			const bool negate = from < length && (glob[from] == QLatin1Char('!') || glob[from] == QLatin1Char('^'));
			if (negate) {
				++from;
			}
			qsizetype close = -1;
			bool slash = false;
			for (qsizetype scan = from; scan < length; ++scan) {
				const QChar inside = glob[scan];
				if (inside == QLatin1Char('\\')) {
					++scan;
				} else if (inside == QLatin1Char('/')) {
					slash = true;
					break;
				} else if (inside == QLatin1Char(']') && scan > from) {
					// A ']' first in the set is one of its characters.
					close = scan;
					break;
				}
			}
			if (slash || close < 0) {
				out += QStringLiteral("\\[");
				break;
			}
			out += negate ? QStringLiteral("[^") : QStringLiteral("[");
			for (qsizetype scan = from; scan < close; ++scan) {
				QChar inside = glob[scan];
				if (inside == QLatin1Char('\\') && scan + 1 < close) {
					out += escapedCharacter(glob[++scan]);
				} else if (inside == QLatin1Char('-') && scan > from && scan + 1 < close) {
					out += QLatin1Char('-');
				} else {
					out += escapedCharacter(inside);
				}
			}
			out += QLatin1Char(']');
			index = close;
			break;
		}
		case '{': {
			bool comma = false;
			const qsizetype close = closingBrace(glob, index, &comma);
			if (close < 0) {
				out += QStringLiteral("\\{");
				break;
			}
			const QStringView inner = glob.sliced(index + 1, close - index - 1);
			index = close;
			if (comma) {
				out += translateAlternatives(inner, ranges);
				break;
			}
			// {num1..num2}: a whole number between the two.
			const QRegularExpressionMatch range = numericRange.matchView(inner);
			bool firstOk = false;
			bool secondOk = false;
			const qint64 first = range.hasMatch() ? range.captured(1).toLongLong(&firstOk) : 0;
			const qint64 second = range.hasMatch() ? range.captured(2).toLongLong(&secondOk) : 0;
			// The specification wants num1 below num2; any other pair is no
			// range, and reads as the literal text below.
			if (firstOk && secondOk && first < second) {
				ranges->append({first, second});
				out += QStringLiteral("([+-]?\\d+)");
				break;
			}
			// A brace with one string in it is that text, braces included.
			out += QStringLiteral("\\{") + translateGlob(inner, ranges) + QStringLiteral("\\}");
			break;
		}
		case '/':
			// "/**/" is one '/' or any folders between two.
			if (glob.sliced(index + 1).startsWith(QStringLiteral("**/"))) {
				out += QStringLiteral("(?:/|/.*/)");
				index += 3;
			} else {
				out += QLatin1Char('/');
			}
			break;
		default:
			out += escapedCharacter(character);
			break;
		}
	}
	return out;
}

CompiledGlob compileGlob(const QString& pattern, Qt::CaseSensitivity sensitivity)
{
	// The same few globs are matched against every file: compiled once.
	static QMutex mutex;
	static QHash<QString, CompiledGlob> cache;
	const QString key = (sensitivity == Qt::CaseSensitive ? QStringLiteral("s:") : QStringLiteral("i:")) + pattern;
	{
		const QMutexLocker locker(&mutex);
		const auto found = cache.constFind(key);
		if (found != cache.cend()) {
			return *found;
		}
	}
	CompiledGlob compiled;
	QRegularExpression::PatternOptions options = QRegularExpression::DotMatchesEverythingOption | QRegularExpression::UseUnicodePropertiesOption;
	if (sensitivity == Qt::CaseInsensitive) {
		options |= QRegularExpression::CaseInsensitiveOption;
	}
	compiled.expression = QRegularExpression(QRegularExpression::anchoredPattern(translateGlob(pattern, &compiled.ranges)), options);
	const QMutexLocker locker(&mutex);
	if (cache.size() > 512) {
		cache.clear();
	}
	cache.insert(key, compiled);
	return compiled;
}

// ---- Files --------------------------------------------------------------

struct ParsedPair {
	QString name;
	QString value;
	int line = 0;
};

struct ParsedSection {
	QString glob;
	QVector<ParsedPair> pairs;
};

struct ParsedFile {
	bool root = false;
	QVector<ParsedSection> sections;
};

ParsedFile parseEditorConfig(const QByteArray& bytes)
{
	ParsedFile parsed;
	QString text = QString::fromUtf8(bytes);
	if (text.startsWith(QChar(0xfeff))) {
		text.remove(0, 1);
	}
	// LF, CRLF and a lone CR all end a line.
	text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
	text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
	const QList<QStringView> lines = QStringView(text).split(QLatin1Char('\n'));
	bool inSection = false;
	bool sectionUsable = false;
	for (qsizetype number = 0; number < lines.size(); ++number) {
		const QStringView line = lines[number].trimmed();
		if (line.isEmpty() || line.startsWith(QLatin1Char('#')) || line.startsWith(QLatin1Char(';'))) {
			continue;
		}
		if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']')) && line.size() >= 2) {
			const QStringView glob = line.sliced(1, line.size() - 2);
			inSection = true;
			sectionUsable = !glob.isEmpty() && glob.size() <= kSectionLimit;
			if (sectionUsable) {
				parsed.sections.append({glob.toString(), {}});
			}
			continue;
		}
		const qsizetype equals = line.indexOf(QLatin1Char('='));
		if (equals <= 0) {
			// Not a comment, section or pair: ignored, as the specification says.
			continue;
		}
		const QString name = line.first(equals).trimmed().toString().toLower();
		QString value = line.sliced(equals + 1).trimmed().toString();
		if (name.isEmpty() || name.size() > kKeyLimit || value.size() > kValueLimit) {
			continue;
		}
		if (definedProperties().contains(name) || name == QStringLiteral("root")) {
			value = value.toLower();
		}
		if (!inSection) {
			// The preamble holds only `root`.
			if (name == QStringLiteral("root")) {
				parsed.root = value == QStringLiteral("true");
			}
			continue;
		}
		if (sectionUsable) {
			parsed.sections.last().pairs.append({name, value, static_cast<int>(number + 1)});
		}
	}
	return parsed;
}

int widthValue(const QString& value)
{
	bool ok = false;
	const int width = value.toInt(&ok);
	return ok && width >= 1 && width <= kWidthLimit ? width : 0;
}

} // namespace

const EditorConfigProperty* EditorConfigSettings::property(QStringView name) const
{
	for (const EditorConfigProperty& entry : properties) {
		if (entry.name == name) {
			return &entry;
		}
	}
	return nullptr;
}

QStringList EditorConfigSettings::sources() const
{
	QStringList list;
	for (const EditorConfigFile& file : files) {
		const bool used = std::any_of(properties.cbegin(), properties.cend(), [&file](const EditorConfigProperty& entry) { return entry.file == file.path; });
		if (used) {
			list << file.path;
		}
	}
	return list;
}

bool editorConfigGlobMatches(const QString& glob, const QString& relativePath, Qt::CaseSensitivity sensitivity)
{
	if (glob.isEmpty()) {
		return false;
	}
	// A glob without a '/' names a file at any depth; one with a '/' is a
	// path from the .editorconfig's folder.
	QString pattern;
	if (!glob.contains(QLatin1Char('/'))) {
		pattern = QStringLiteral("**/") + glob;
	} else if (glob.startsWith(QLatin1Char('/'))) {
		pattern = glob;
	} else {
		pattern = QLatin1Char('/') + glob;
	}
	const CompiledGlob compiled = compileGlob(pattern, sensitivity);
	if (!compiled.expression.isValid()) {
		return false;
	}
	const QRegularExpressionMatch match = compiled.expression.match(QLatin1Char('/') + relativePath);
	if (!match.hasMatch()) {
		return false;
	}
	// Each {n..m} holds a whole number in its range, with no leading zero.
	for (qsizetype group = 0; group < compiled.ranges.size(); ++group) {
		const QString number = match.captured(static_cast<int>(group + 1));
		const QStringView digits = number.startsWith(QLatin1Char('+')) || number.startsWith(QLatin1Char('-')) ? QStringView(number).sliced(1) : QStringView(number);
		bool ok = false;
		const qint64 value = number.toLongLong(&ok);
		if (!ok || (digits.size() > 1 && digits.startsWith(QLatin1Char('0'))) || value < compiled.ranges[group].first || value > compiled.ranges[group].second) {
			return false;
		}
	}
	return true;
}

EditorConfigSettings resolveEditorConfig(const QString& filePath)
{
	EditorConfigSettings settings;
	if (filePath.trimmed().isEmpty()) {
		return settings;
	}
	settings.path = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
#ifdef Q_OS_WIN
	const Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
	const Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
	// The files from the nearest folder up, each with its folder.
	QVector<std::pair<QString, ParsedFile>> chain;
	QString folder = QFileInfo(settings.path).absolutePath();
	for (int level = 0; level < kFolderLimit && !folder.isEmpty(); ++level) {
		const QString candidate = QDir::cleanPath(QDir(folder).filePath(QStringLiteral(".editorconfig")));
		const QFileInfo info(candidate);
		if (info.exists()) {
			EditorConfigFile entry;
			entry.path = candidate;
			ParsedFile parsed;
			QFile file(candidate);
			if (!info.isFile()) {
				entry.error = QCoreApplication::translate("SlopStudioEditorConfig", "It is not a file.");
			} else if (info.size() > kFileByteLimit) {
				entry.error = QCoreApplication::translate("SlopStudioEditorConfig", "It is larger than 1 MiB, so it was not read.");
			} else if (!file.open(QIODevice::ReadOnly)) {
				entry.error = file.errorString();
			} else {
				parsed = parseEditorConfig(file.read(kFileByteLimit));
				entry.root = parsed.root;
			}
			settings.files.append(entry);
			chain.append({folder, parsed});
			if (entry.root) {
				break;
			}
		}
		const QString parent = QFileInfo(folder).absolutePath();
		if (parent == folder || QDir(folder).isRoot()) {
			break;
		}
		folder = parent;
	}
	// The root-most file first, so nearer files and later sections win.
	QHash<QString, EditorConfigProperty> effect;
	for (auto link = chain.crbegin(); link != chain.crend(); ++link) {
		const QString& directory = link->first;
		const qsizetype prefix = directory.endsWith(QLatin1Char('/')) ? directory.size() : directory.size() + 1;
		const QString relative = settings.path.mid(prefix);
		const QString file = QDir::cleanPath(QDir(directory).filePath(QStringLiteral(".editorconfig")));
		for (const ParsedSection& section : link->second.sections) {
			if (!editorConfigGlobMatches(section.glob, relative, sensitivity)) {
				continue;
			}
			for (const ParsedPair& pair : section.pairs) {
				if (pair.value.compare(QStringLiteral("unset"), Qt::CaseInsensitive) == 0) {
					effect.remove(pair.name);
				} else {
					effect.insert(pair.name, EditorConfigProperty {pair.name, pair.value, file, pair.line, section.glob});
				}
			}
		}
	}
	for (const QString& name : definedProperties()) {
		if (effect.contains(name)) {
			settings.properties.append(effect.take(name));
		}
	}
	QStringList others = effect.keys();
	std::sort(others.begin(), others.end());
	for (const QString& name : std::as_const(others)) {
		settings.properties.append(effect.value(name));
	}

	// What the values mean; a value the studio cannot use is reported.
	const auto unusable = [&settings](const EditorConfigProperty& entry) {
		settings.warnings << QCoreApplication::translate("SlopStudioEditorConfig", "%1, line %2: %3 = %4 is not a value SlopStudio can use, so it is ignored.")
			.arg(QDir::toNativeSeparators(entry.file)).arg(entry.line).arg(entry.name, entry.value);
	};
	const auto flag = [&](QStringView name, std::optional<bool>* out) {
		if (const EditorConfigProperty* entry = settings.property(name)) {
			if (entry->value == QStringLiteral("true")) {
				*out = true;
			} else if (entry->value == QStringLiteral("false")) {
				*out = false;
			} else {
				unusable(*entry);
			}
		}
	};
	if (const EditorConfigProperty* entry = settings.property(u"indent_style")) {
		if (entry->value == QStringLiteral("tab")) {
			settings.indentWithTabs = true;
		} else if (entry->value == QStringLiteral("space")) {
			settings.indentWithTabs = false;
		} else {
			unusable(*entry);
		}
	}
	int indentSize = 0;
	bool indentByTab = false;
	if (const EditorConfigProperty* entry = settings.property(u"indent_size")) {
		if (entry->value == QStringLiteral("tab")) {
			indentByTab = true;
		} else if ((indentSize = widthValue(entry->value)) == 0) {
			unusable(*entry);
		}
	} else if (settings.indentWithTabs.value_or(false)) {
		// indent_style = tab alone indents by a tab's width.
		indentByTab = true;
	}
	if (const EditorConfigProperty* entry = settings.property(u"tab_width")) {
		if ((settings.tabWidth = widthValue(entry->value)) == 0) {
			unusable(*entry);
		}
	}
	if (settings.tabWidth == 0 && indentSize > 0 && !settings.property(u"tab_width")) {
		settings.tabWidth = indentSize;
	}
	settings.indentSize = indentByTab ? settings.tabWidth : indentSize;
	if (const EditorConfigProperty* entry = settings.property(u"end_of_line")) {
		if (entry->value == QStringLiteral("lf")) {
			settings.endOfLine = TextLineEnding::Lf;
		} else if (entry->value == QStringLiteral("crlf")) {
			settings.endOfLine = TextLineEnding::CrLf;
		} else if (entry->value == QStringLiteral("cr")) {
			settings.endOfLine = TextLineEnding::Cr;
		} else {
			unusable(*entry);
		}
	}
	if (const EditorConfigProperty* entry = settings.property(u"charset")) {
		if (entry->value == QStringLiteral("utf-8")) {
			settings.charset = TextEncoding::Utf8;
		} else if (entry->value == QStringLiteral("utf-8-bom")) {
			settings.charset = TextEncoding::Utf8;
			settings.charsetByteOrderMark = true;
		} else if (entry->value == QStringLiteral("latin1")) {
			settings.charset = TextEncoding::Latin1;
		} else if (entry->value == QStringLiteral("utf-16le")) {
			settings.charset = TextEncoding::Utf16LittleEndian;
			settings.charsetByteOrderMark = true;
		} else if (entry->value == QStringLiteral("utf-16be")) {
			settings.charset = TextEncoding::Utf16BigEndian;
			settings.charsetByteOrderMark = true;
		} else {
			unusable(*entry);
		}
	}
	flag(u"trim_trailing_whitespace", &settings.trimTrailingWhitespace);
	flag(u"insert_final_newline", &settings.insertFinalNewline);
	return settings;
}

QJsonObject editorConfigJson(const EditorConfigSettings& settings)
{
	QJsonArray files;
	for (const EditorConfigFile& file : settings.files) {
		QJsonObject entry {{QStringLiteral("path"), file.path}, {QStringLiteral("root"), file.root}};
		if (!file.error.isEmpty()) {
			entry.insert(QStringLiteral("error"), file.error);
		}
		files.append(entry);
	}
	QJsonArray properties;
	for (const EditorConfigProperty& entry : settings.properties) {
		properties.append(QJsonObject {
			{QStringLiteral("name"), entry.name},
			{QStringLiteral("value"), entry.value},
			{QStringLiteral("file"), entry.file},
			{QStringLiteral("line"), entry.line},
			{QStringLiteral("section"), entry.section},
		});
	}
	const auto optionalFlag = [](const std::optional<bool>& value) { return value ? QJsonValue(*value) : QJsonValue(QJsonValue::Null); };
	const auto lineEnding = [](const std::optional<TextLineEnding>& value) -> QJsonValue {
		if (!value) {
			return QJsonValue::Null;
		}
		switch (*value) {
		case TextLineEnding::CrLf: return QStringLiteral("crlf");
		case TextLineEnding::Cr: return QStringLiteral("cr");
		default: return QStringLiteral("lf");
		}
	};
	QJsonValue charset = QJsonValue::Null;
	if (settings.charset) {
		switch (*settings.charset) {
		case TextEncoding::Latin1: charset = QStringLiteral("latin1"); break;
		case TextEncoding::Utf16LittleEndian: charset = QStringLiteral("utf-16le"); break;
		case TextEncoding::Utf16BigEndian: charset = QStringLiteral("utf-16be"); break;
		case TextEncoding::Utf8: charset = settings.charsetByteOrderMark ? QStringLiteral("utf-8-bom") : QStringLiteral("utf-8"); break;
		// EditorConfig names no other charset.
		default: charset = textEncodingName(*settings.charset).toLower(); break;
		}
	}
	const QJsonObject resolved {
		{QStringLiteral("indentStyle"), settings.indentWithTabs ? QJsonValue(*settings.indentWithTabs ? QStringLiteral("tab") : QStringLiteral("space")) : QJsonValue(QJsonValue::Null)},
		{QStringLiteral("indentSize"), settings.indentSize > 0 ? QJsonValue(settings.indentSize) : QJsonValue(QJsonValue::Null)},
		{QStringLiteral("tabWidth"), settings.tabWidth > 0 ? QJsonValue(settings.tabWidth) : QJsonValue(QJsonValue::Null)},
		{QStringLiteral("endOfLine"), lineEnding(settings.endOfLine)},
		{QStringLiteral("charset"), charset},
		{QStringLiteral("trimTrailingWhitespace"), optionalFlag(settings.trimTrailingWhitespace)},
		{QStringLiteral("insertFinalNewline"), optionalFlag(settings.insertFinalNewline)},
	};
	return QJsonObject {
		{QStringLiteral("path"), settings.path},
		{QStringLiteral("applies"), settings.applies()},
		{QStringLiteral("files"), files},
		{QStringLiteral("sources"), QJsonArray::fromStringList(settings.sources())},
		{QStringLiteral("properties"), properties},
		{QStringLiteral("resolved"), resolved},
		{QStringLiteral("warnings"), QJsonArray::fromStringList(settings.warnings)},
	};
}

QString editorConfigSummary(const EditorConfigSettings& settings)
{
	if (!settings.applies()) {
		return {};
	}
	QStringList parts;
	if (settings.indentWithTabs.value_or(false)) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "tab indentation");
	} else if (settings.indentWithTabs && settings.indentSize > 0) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "indented by %n space(s)", nullptr, settings.indentSize);
	} else if (settings.indentWithTabs) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "space indentation");
	} else if (settings.indentSize > 0) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "indent size %1").arg(settings.indentSize);
	}
	if (settings.tabWidth > 0) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "tab width %1").arg(settings.tabWidth);
	}
	if (settings.endOfLine) {
		parts << textLineEndingName(*settings.endOfLine);
	}
	if (settings.charset) {
		parts << (settings.charsetByteOrderMark && *settings.charset == TextEncoding::Utf8
				? QCoreApplication::translate("SlopStudioEditorConfig", "%1 with a byte-order mark").arg(textEncodingName(*settings.charset))
				: textEncodingName(*settings.charset));
	}
	if (settings.trimTrailingWhitespace.value_or(false)) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "trims trailing whitespace");
	}
	if (settings.insertFinalNewline.value_or(false)) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "ends with a newline");
	} else if (settings.insertFinalNewline) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "no final newline");
	}
	if (parts.isEmpty()) {
		parts << QCoreApplication::translate("SlopStudioEditorConfig", "%n other setting(s)", nullptr, static_cast<int>(settings.properties.size()));
	}
	return parts.join(QStringLiteral(", "));
}

QVector<TextFileEdit> editorConfigSaveEdits(QStringView text, const EditorConfigSettings& settings)
{
	QVector<TextFileEdit> edits;
	const bool trim = settings.trimTrailingWhitespace.value_or(false);
	const qsizetype length = text.size();
	const auto blank = [](QChar character) { return character == QLatin1Char(' ') || character == QLatin1Char('\t'); };
	// Where the text that stays ends when no final newline is wanted: after its
	// last character that is not a line break (nor, when trimming, a space or
	// tab). Everything after it goes in one edit.
	qsizetype keepEnd = length;
	const bool noFinalNewline = settings.insertFinalNewline.has_value() && !*settings.insertFinalNewline;
	if (noFinalNewline) {
		keepEnd = length;
		while (keepEnd > 0 && (text[keepEnd - 1] == QLatin1Char('\n') || (trim && blank(text[keepEnd - 1])))) {
			--keepEnd;
		}
	}
	if (trim) {
		qsizetype lineStart = 0;
		while (lineStart <= length) {
			qsizetype lineEnd = text.indexOf(QLatin1Char('\n'), lineStart);
			if (lineEnd < 0) {
				lineEnd = length;
			}
			if (lineEnd > keepEnd) {
				// The rest goes with the final newlines.
				break;
			}
			qsizetype keep = lineEnd;
			while (keep > lineStart && blank(text[keep - 1])) {
				--keep;
			}
			if (keep < lineEnd) {
				edits.append({keep, lineEnd - keep, QString()});
			}
			if (lineEnd >= length) {
				break;
			}
			lineStart = lineEnd + 1;
		}
	}
	if (noFinalNewline) {
		if (keepEnd < length) {
			edits.append({keepEnd, length - keepEnd, QString()});
		}
	} else if (settings.insertFinalNewline.value_or(false) && length > 0) {
		// The last line as it will be: a newline goes after it unless it is
		// empty, which it is after a final line break or once trimmed away.
		const qsizetype lastStart = text.lastIndexOf(QLatin1Char('\n')) + 1;
		qsizetype lastEnd = length;
		if (trim) {
			while (lastEnd > lastStart && blank(text[lastEnd - 1])) {
				--lastEnd;
			}
		}
		if (lastEnd > lastStart) {
			edits.append({length, 0, QStringLiteral("\n")});
		}
	}
	return edits;
}

bool applyEditorConfigToNewFile(TextFileDocument* format, const EditorConfigSettings& settings, QStringView text)
{
	// Only a file with no bytes yet, in a format nobody chose (Convert Line
	// Endings, a recovered draft's own format, Save As UTF-8).
	if (!format || !format->originalBytes.isEmpty() || format->formatConverted || !format->editable()) {
		return false;
	}
	bool changed = false;
	if (settings.endOfLine && *settings.endOfLine != format->preferredLineEnding) {
		format->preferredLineEnding = *settings.endOfLine;
		format->lineEndings.fill(*settings.endOfLine);
		changed = true;
	}
	if (settings.charset) {
		const TextEncoding encoding = *settings.charset;
		const bool fits = firstUnencodableCharacter(encoding, text) < 0;
		if (fits && (encoding != format->encoding || settings.charsetByteOrderMark != format->byteOrderMark)) {
			format->encoding = encoding;
			format->byteOrderMark = settings.charsetByteOrderMark && encoding != TextEncoding::Latin1;
			changed = true;
		}
	}
	if (changed) {
		format->formatConverted = true;
	}
	return changed;
}

} // namespace slopstudio
