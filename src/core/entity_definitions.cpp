#include "core/entity_definitions.h"

#include "core/game_installation.h"
#include "core/level_idtech4.h"
#include "core/package_archive.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QPair>
#include <QSet>
#include <QStringDecoder>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace slopstudio {

namespace {

// ---------------------------------------------------------------------------
// Limits
//
// Definition files come from mod packages and from the internet, so every loop
// below is bounded. A malformed or hostile file must warn, never hang and never
// allocate without a ceiling.
// ---------------------------------------------------------------------------

constexpr int kMaxDefinitionFiles = 512;
constexpr qint64 kMaxDefinitionFileBytes = 16LL * 1024LL * 1024LL;
constexpr int kMaxClasses = 20000;
constexpr int kMaxKeysPerClass = 512;
constexpr int kMaxChoicesPerKey = 512;
constexpr int kMaxIncludeDepth = 8;
constexpr int kMaxFgdTokens = 2000000;
constexpr int kMaxRadiantBlocks = 20000;
constexpr int kMaxEntBlocks = 65536;
constexpr int kMaxHelperTokens = 4096;
constexpr int kMaxValidationIssues = 4000;
constexpr int kMaxDirectoryEntries = 20000;
constexpr int kSpawnflagBitCount = 32;
// A Doom 3-family game reads a few hundred def/*.def files from dozens of
// packages; the limits leave room for large mods.
constexpr int kMaxIdTech4DefFiles = 4096;
constexpr int kMaxIdTech4Packages = 512;
constexpr qsizetype kMaxDeclTokens = 4000000;

// Bits 8..11 of `spawnflags` are reserved by the Quake and Quake II game code
// itself (NOT_EASY 0x100, NOT_MEDIUM 0x200, NOT_HARD 0x400, NOT_DEATHMATCH
// 0x800). Every entity honours them, so no per-class definition declares them
// and they must never be reported as unknown bits.
// Reference: the Quake Specifications, "Entities" appendix,
// https://www.gamers.org/dEngine/quake/spec/quake-spec34/
constexpr int kQuakeSkillFlagFirstBit = 8;
constexpr int kQuakeSkillFlagLastBit = 11;

// ---------------------------------------------------------------------------
// Small text helpers
// ---------------------------------------------------------------------------

QString decodeDefinitionText(const QByteArray& bytes)
{
	QStringDecoder decoder(QStringDecoder::Utf8);
	const QString decoded = decoder.decode(bytes);
	if (!decoder.hasError()) {
		return decoded;
	}
	// Definition files predate UTF-8 by a decade; the ones that are not valid
	// UTF-8 are Latin-1, which never fails to decode.
	return QString::fromLatin1(bytes);
}

QString stripQuotes(const QString& value)
{
	QString trimmed = value.trimmed();
	if (trimmed.size() >= 2 && trimmed.startsWith(u'"') && trimmed.endsWith(u'"')) {
		trimmed = trimmed.mid(1, trimmed.size() - 2);
	}
	return trimmed.trimmed();
}

void skipSpaces(const QString& text, qsizetype& index)
{
	while (index < text.size() && text.at(index).isSpace()) {
		++index;
	}
}

QString nextWhitespaceToken(const QString& text, qsizetype& index)
{
	skipSpaces(text, index);
	const qsizetype begin = index;
	while (index < text.size() && !text.at(index).isSpace()) {
		++index;
	}
	return text.mid(begin, index - begin);
}

// Reads a `( ... )` group and returns its inner text. Returns false when the
// next non-space character is not an opening parenthesis.
bool nextParenGroup(const QString& text, qsizetype& index, QString* out)
{
	skipSpaces(text, index);
	if (index >= text.size() || text.at(index) != u'(') {
		return false;
	}
	++index;
	const qsizetype begin = index;
	while (index < text.size() && text.at(index) != u')') {
		++index;
	}
	if (out) {
		*out = text.mid(begin, index - begin);
	}
	if (index < text.size()) {
		++index;
	}
	return true;
}

// Splitting by hand keeps the parser free of QRegularExpression and gives the
// same answer for the tabs, commas and multiple spaces these formats mix.
QStringList splitWhitespace(const QString& text)
{
	QStringList parts;
	qsizetype index = 0;
	while (index < text.size()) {
		skipSpaces(text, index);
		if (index >= text.size()) {
			break;
		}
		const qsizetype begin = index;
		while (index < text.size() && !text.at(index).isSpace()) {
			++index;
		}
		parts.append(text.mid(begin, index - begin));
	}
	return parts;
}

QVector<double> numbersIn(const QString& text, bool* allNumeric = nullptr)
{
	QVector<double> numbers;
	bool clean = true;
	const QStringList parts = splitWhitespace(text);
	for (const QString& part : parts) {
		QString token = part;
		token.remove(u',');
		if (token.isEmpty()) {
			continue;
		}
		bool ok = false;
		const double value = token.toDouble(&ok);
		if (!ok || !std::isfinite(value)) {
			clean = false;
			continue;
		}
		numbers.append(value);
	}
	if (allNumeric) {
		*allNumeric = clean;
	}
	return numbers;
}

bool isAllUpperToken(const QString& token)
{
	if (token.isEmpty()) {
		return false;
	}
	bool sawLetter = false;
	for (const QChar ch : token) {
		if (ch.isLetter()) {
			if (ch.isLower()) {
				return false;
			}
			sawLetter = true;
			continue;
		}
		if (ch.isDigit() || ch == u'_') {
			continue;
		}
		return false;
	}
	return sawLetter;
}

// SlopStudio convention, documented for users: a key whose description opens
// with `(required)`, `[required]` or `required:` is treated as mandatory. No
// definition format has a required-key marker of its own, and authors already
// write this by hand.
void applyRequiredMarker(EntityKeyDefinition& key)
{
	QString description = key.description.trimmed();
	static const char* const markers[] = {"(required)", "[required]", "required:"};
	for (const char* marker : markers) {
		const QString candidate = QString::fromLatin1(marker);
		if (description.startsWith(candidate, Qt::CaseInsensitive)) {
			key.required = true;
			description = description.mid(candidate.size()).trimmed();
			break;
		}
	}
	key.description = description;
}

EntityKeyType inferKeyTypeFromName(const QString& key)
{
	const QString lower = key.toLower();
	if (lower == QStringLiteral("targetname") || lower == QStringLiteral("target_name")) {
		return EntityKeyType::TargetSource;
	}
	if (lower == QStringLiteral("target") || lower == QStringLiteral("killtarget") || lower == QStringLiteral("pathtarget")
		|| (lower.size() == 7 && lower.startsWith(QStringLiteral("target")) && lower.at(6).isDigit())) {
		return EntityKeyType::TargetDestination;
	}
	if (lower == QStringLiteral("angle") || lower == QStringLiteral("angles")) {
		return EntityKeyType::Angle;
	}
	if (lower == QStringLiteral("origin") || lower == QStringLiteral("mins") || lower == QStringLiteral("maxs")) {
		return EntityKeyType::Vector;
	}
	if (lower == QStringLiteral("_color") || lower == QStringLiteral("color")) {
		return EntityKeyType::Color;
	}
	if (lower == QStringLiteral("spawnflags")) {
		return EntityKeyType::Flags;
	}
	if (lower == QStringLiteral("model")) {
		return EntityKeyType::Model;
	}
	if (lower == QStringLiteral("noise") || lower == QStringLiteral("sound")) {
		return EntityKeyType::Sound;
	}
	return EntityKeyType::String;
}

// Keys every engine understands on every class. They are never reported as
// undeclared, and neither is anything beginning with `_`, which is the
// q3map2 / ericw-tools convention for compiler-only keys.
bool isUniversalEntityKey(const QString& key)
{
	const QString lower = key.toLower();
	return lower == QStringLiteral("classname") || lower == QStringLiteral("origin") || lower == QStringLiteral("spawnflags")
		|| lower == QStringLiteral("angle") || lower == QStringLiteral("angles") || lower == QStringLiteral("targetname")
		|| lower == QStringLiteral("target") || lower.startsWith(u'_');
}

bool classLessThan(const EntityClassDefinition& left, const EntityClassDefinition& right)
{
	const int compared = QString::compare(left.className, right.className, Qt::CaseInsensitive);
	if (compared != 0) {
		return compared < 0;
	}
	return left.className < right.className;
}

void setBounds(EntityClassDefinition& definition, const QVector<double>& numbers)
{
	if (numbers.size() >= 6) {
		for (int axis = 0; axis < 3; ++axis) {
			definition.mins[axis] = numbers.at(axis);
			definition.maxs[axis] = numbers.at(axis + 3);
		}
		definition.hasSize = true;
		return;
	}
	if (numbers.size() == 3) {
		// A three-number `size()` is a box centred on the origin.
		for (int axis = 0; axis < 3; ++axis) {
			definition.mins[axis] = -std::abs(numbers.at(axis)) * 0.5;
			definition.maxs[axis] = std::abs(numbers.at(axis)) * 0.5;
		}
		definition.hasSize = true;
	}
}

void setColor(EntityClassDefinition& definition, const QVector<double>& numbers, bool normalized)
{
	if (numbers.size() < 3) {
		return;
	}
	bool unitRange = normalized;
	if (normalized) {
		for (int axis = 0; axis < 3; ++axis) {
			if (numbers.at(axis) > 1.0) {
				unitRange = false;
				break;
			}
		}
	}
	for (int axis = 0; axis < 3; ++axis) {
		double value = numbers.at(axis);
		if (unitRange) {
			value *= 255.0;
		}
		definition.color[axis] = static_cast<int>(std::lround(std::clamp(value, 0.0, 255.0)));
	}
	definition.hasColor = true;
}

// ---------------------------------------------------------------------------
// Class insertion and merging
// ---------------------------------------------------------------------------

void mergeKeysInto(EntityClassDefinition& target, const EntityClassDefinition& source)
{
	QHash<QString, int> keyIndex;
	for (int index = 0; index < target.keys.size(); ++index) {
		keyIndex.insert(target.keys.at(index).key.toLower(), index);
	}
	for (const EntityKeyDefinition& key : source.keys) {
		const QString lower = key.key.toLower();
		const int existing = keyIndex.value(lower, -1);
		if (existing >= 0) {
			continue;
		}
		if (target.keys.size() >= kMaxKeysPerClass) {
			break;
		}
		keyIndex.insert(lower, target.keys.size());
		target.keys.append(key);
	}
	QSet<int> bits;
	for (const EntitySpawnflagDefinition& flag : target.spawnflags) {
		bits.insert(flag.bit);
	}
	for (const EntitySpawnflagDefinition& flag : source.spawnflags) {
		if (bits.contains(flag.bit)) {
			continue;
		}
		bits.insert(flag.bit);
		target.spawnflags.append(flag);
	}
	std::sort(target.spawnflags.begin(), target.spawnflags.end(), [](const EntitySpawnflagDefinition& a, const EntitySpawnflagDefinition& b) {
		return a.bit < b.bit;
	});
	if (target.description.isEmpty()) {
		target.description = source.description;
	}
	if (!target.hasSize && source.hasSize) {
		target.hasSize = true;
		for (int axis = 0; axis < 3; ++axis) {
			target.mins[axis] = source.mins[axis];
			target.maxs[axis] = source.maxs[axis];
		}
	}
	if (!target.hasColor && source.hasColor) {
		target.hasColor = true;
		for (int axis = 0; axis < 3; ++axis) {
			target.color[axis] = source.color[axis];
		}
	}
	if (target.modelHint.isEmpty()) {
		target.modelHint = source.modelHint;
	}
	if (target.kind == EntityClassKind::Unknown) {
		target.kind = source.kind;
	}
}

// Adds one parsed class to a catalogue. `unionDuplicates` is used by the
// Quake III `.ent` reader, where the same classname legitimately appears once
// per placed entity and the union of the keys is what we want.
void insertParsedClass(EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index, const EntityClassDefinition& definition, bool unionDuplicates)
{
	if (definition.className.isEmpty()) {
		return;
	}
	const QString lower = definition.className.toLower();
	const int existing = index.value(lower, -1);
	if (existing >= 0) {
		EntityClassDefinition& previous = catalogue.classes[existing];
		if (unionDuplicates) {
			mergeKeysInto(previous, definition);
			return;
		}
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Duplicate entity class \"%1\": the definition in %2 replaces the one from %3.")
								  .arg(definition.className,
									  definition.sourcePath.isEmpty() ? QCoreApplication::translate("SlopStudioEntityDefinitions", "(unnamed source)") : definition.sourcePath,
									  previous.sourcePath.isEmpty() ? QCoreApplication::translate("SlopStudioEntityDefinitions", "(unnamed source)") : previous.sourcePath);
		catalogue.classes[existing] = definition;
		return;
	}
	if (catalogue.classes.size() >= kMaxClasses) {
		return;
	}
	index.insert(lower, catalogue.classes.size());
	catalogue.classes.append(definition);
}

// ---------------------------------------------------------------------------
// Radiant `/*QUAKED ... */` blocks
//
// Format: `/*QUAKED <classname> (r g b) (?|mins) [maxs] FLAG1 .. FLAG8`
// followed by free-text documentation and a closing `*/`. The colour triple is
// 0..1, the size is either the literal `?` marker meaning "brush entity" or a
// `(mins) (maxs)` pair, and up to eight header flag names map to spawnflag bits
// 0..7 in order, with `-` marking an unused bit.
// Reference: GtkRadiant's eclass parser, https://github.com/TTimo/GtkRadiant
// (radiant/eclass_def.cpp) and the q3map2 entity documentation shipped with
// NetRadiant. QuakeC `.qc` sources carry the same comment block.
// ---------------------------------------------------------------------------

enum class RadiantSection {
	None,
	Keys,
	Spawnflags,
	Notes,
};

int nextFreeSpawnflagBit(const EntityClassDefinition& definition, int floorBit)
{
	QSet<int> used;
	for (const EntitySpawnflagDefinition& flag : definition.spawnflags) {
		used.insert(flag.bit);
	}
	for (int bit = std::max(0, floorBit); bit < kSpawnflagBitCount; ++bit) {
		if (!used.contains(bit)) {
			return bit;
		}
	}
	return -1;
}

EntitySpawnflagDefinition* findSpawnflag(EntityClassDefinition& definition, const QString& name)
{
	for (EntitySpawnflagDefinition& flag : definition.spawnflags) {
		if (flag.name.compare(name, Qt::CaseInsensitive) == 0) {
			return &flag;
		}
	}
	return nullptr;
}

void addRadiantKey(EntityClassDefinition& definition, const QString& key, const QString& description)
{
	if (key.isEmpty()) {
		return;
	}
	for (EntityKeyDefinition& existing : definition.keys) {
		if (existing.key.compare(key, Qt::CaseInsensitive) == 0) {
			if (existing.description.isEmpty()) {
				existing.description = description.trimmed();
				applyRequiredMarker(existing);
			}
			return;
		}
	}
	if (definition.keys.size() >= kMaxKeysPerClass) {
		return;
	}
	EntityKeyDefinition entry;
	entry.key = key;
	entry.type = inferKeyTypeFromName(key);
	entry.typeId = entityKeyTypeId(entry.type);
	entry.displayName = key;
	entry.description = description.trimmed();
	applyRequiredMarker(entry);
	definition.keys.append(entry);
}

void addRadiantBodyFlag(EntityClassDefinition& definition, const QString& name, const QString& description, int headerSlots)
{
	if (name.isEmpty()) {
		return;
	}
	if (EntitySpawnflagDefinition* existing = findSpawnflag(definition, name)) {
		if (existing->description.isEmpty()) {
			existing->description = description.trimmed();
		}
		return;
	}
	const int bit = nextFreeSpawnflagBit(definition, headerSlots);
	if (bit < 0) {
		return;
	}
	EntitySpawnflagDefinition flag;
	flag.bit = bit;
	flag.name = name;
	flag.description = description.trimmed();
	definition.spawnflags.append(flag);
}

// Splits `"key" description` and `key : "description"`. Returns false when the
// line is neither shape.
bool splitDocumentedName(const QString& line, QString* name, QString* description)
{
	const QString trimmed = line.trimmed();
	if (trimmed.isEmpty()) {
		return false;
	}
	if (trimmed.startsWith(u'"')) {
		const qsizetype close = trimmed.indexOf(u'"', 1);
		if (close <= 1) {
			return false;
		}
		*name = trimmed.mid(1, close - 1).trimmed();
		QString rest = trimmed.mid(close + 1).trimmed();
		if (rest.startsWith(u':')) {
			rest = rest.mid(1).trimmed();
		}
		*description = stripQuotes(rest);
		return !name->isEmpty();
	}
	const qsizetype colon = trimmed.indexOf(u':');
	if (colon <= 0) {
		return false;
	}
	const QString candidate = trimmed.left(colon).trimmed();
	if (candidate.isEmpty() || candidate.contains(u' ') || candidate.contains(u'\t')) {
		return false;
	}
	for (const QChar ch : candidate) {
		if (!ch.isLetterOrNumber() && ch != u'_' && ch != u'-' && ch != u'.') {
			return false;
		}
	}
	*name = candidate;
	*description = stripQuotes(trimmed.mid(colon + 1));
	return true;
}

void parseRadiantBlock(const QString& header, const QString& body, const QString& path, int line, EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index)
{
	qsizetype cursor = 0;
	EntityClassDefinition definition;
	definition.className = nextWhitespaceToken(header, cursor);
	if (definition.className.isEmpty()) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: a /*QUAKED block has no classname.").arg(path).arg(line);
		return;
	}
	definition.sourcePath = path;
	definition.sourceLine = line;

	QString group;
	bool sizeResolved = false;
	if (nextParenGroup(header, cursor, &group)) {
		if (group.trimmed() == QStringLiteral("?")) {
			definition.kind = EntityClassKind::Brush;
			sizeResolved = true;
		} else {
			setColor(definition, numbersIn(group), true);
		}
	}
	if (!sizeResolved) {
		skipSpaces(header, cursor);
		if (cursor < header.size() && header.at(cursor) == u'?') {
			++cursor;
			definition.kind = EntityClassKind::Brush;
			sizeResolved = true;
		} else if (nextParenGroup(header, cursor, &group)) {
			if (group.trimmed() == QStringLiteral("?")) {
				definition.kind = EntityClassKind::Brush;
			} else {
				const QVector<double> mins = numbersIn(group);
				QString maxsGroup;
				QVector<double> maxs;
				if (nextParenGroup(header, cursor, &maxsGroup)) {
					maxs = numbersIn(maxsGroup);
				}
				if (mins.size() >= 3 && maxs.size() >= 3) {
					QVector<double> bounds = mins.mid(0, 3);
					bounds.append(maxs.mid(0, 3));
					setBounds(definition, bounds);
				}
				definition.kind = EntityClassKind::Point;
			}
			sizeResolved = true;
		}
	}
	if (definition.kind == EntityClassKind::Unknown) {
		definition.kind = EntityClassKind::Point;
	}

	// Up to eight header flag names, in bit order. `-` marks an unused bit.
	int headerSlots = 0;
	while (cursor < header.size() && headerSlots < 8) {
		const QString token = nextWhitespaceToken(header, cursor);
		if (token.isEmpty()) {
			break;
		}
		if (token != QStringLiteral("-") && token != QStringLiteral("?") && token != QStringLiteral("x")) {
			EntitySpawnflagDefinition flag;
			flag.bit = headerSlots;
			flag.name = token;
			definition.spawnflags.append(flag);
		}
		++headerSlots;
	}

	RadiantSection section = RadiantSection::None;
	QStringList descriptionLines;
	const QStringList bodyLines = body.split(u'\n');
	for (const QString& rawLine : bodyLines) {
		QString trimmed = rawLine.trimmed();
		if (trimmed.endsWith(u'\r')) {
			trimmed.chop(1);
			trimmed = trimmed.trimmed();
		}
		if (trimmed.isEmpty()) {
			continue;
		}
		if (trimmed.startsWith(QStringLiteral("---"))) {
			const QString banner = trimmed.toUpper();
			if (banner.contains(QStringLiteral("SPAWNFLAG")) || banner.contains(QStringLiteral("FLAG"))) {
				section = RadiantSection::Spawnflags;
			} else if (banner.contains(QStringLiteral("KEY"))) {
				section = RadiantSection::Keys;
			} else {
				section = RadiantSection::Notes;
			}
			continue;
		}
		if (isAllUpperToken(trimmed)) {
			addRadiantBodyFlag(definition, trimmed, QString(), headerSlots);
			continue;
		}
		QString name;
		QString description;
		if (splitDocumentedName(trimmed, &name, &description)) {
			if (section == RadiantSection::Spawnflags || (isAllUpperToken(name) && section != RadiantSection::Keys)) {
				addRadiantBodyFlag(definition, name, description, headerSlots);
			} else {
				addRadiantKey(definition, name, description);
			}
			continue;
		}
		if (descriptionLines.size() < 64) {
			descriptionLines.append(trimmed);
		}
	}
	definition.description = descriptionLines.join(QStringLiteral("\n")).trimmed();

	std::sort(definition.spawnflags.begin(), definition.spawnflags.end(), [](const EntitySpawnflagDefinition& a, const EntitySpawnflagDefinition& b) {
		return a.bit < b.bit;
	});
	definition.sourceFormat = EntityDefinitionFormat::RadiantDef;
	insertParsedClass(catalogue, index, definition, false);
}

void parseRadiantDefinitions(const QString& text, const QString& path, EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index)
{
	const QString marker = QStringLiteral("/*QUAKED");
	qsizetype cursor = 0;
	qsizetype lineScanPos = 0;
	int lineNumber = 1;
	int blockCount = 0;
	while (true) {
		const qsizetype start = text.indexOf(marker, cursor);
		if (start < 0) {
			break;
		}
		while (lineScanPos < start) {
			if (text.at(lineScanPos) == u'\n') {
				++lineNumber;
			}
			++lineScanPos;
		}
		const qsizetype contentStart = start + marker.size();
		const qsizetype end = text.indexOf(QStringLiteral("*/"), contentStart);
		if (end < 0) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: a /*QUAKED block is never closed.").arg(path).arg(lineNumber);
			break;
		}
		const QString block = text.mid(contentStart, end - contentStart);
		const qsizetype newline = block.indexOf(u'\n');
		const QString header = newline < 0 ? block : block.left(newline);
		const QString body = newline < 0 ? QString() : block.mid(newline + 1);
		parseRadiantBlock(header, body, path, lineNumber, catalogue, index);
		++blockCount;
		if (blockCount >= kMaxRadiantBlocks) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: stopped after %2 entity definitions in one file.").arg(path).arg(kMaxRadiantBlocks);
			break;
		}
		cursor = end + 2;
	}
	// Most of a QuakeC folder's sources define no entities; loadEntityDefinitions says once when
	// none of them did.
	if (blockCount == 0 && QFileInfo(path).suffix().compare(QStringLiteral("qc"), Qt::CaseInsensitive) != 0) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: no /*QUAKED blocks were found.").arg(path);
	}
}

// ---------------------------------------------------------------------------
// Valve `.fgd`
//
// Reference: https://developer.valvesoftware.com/wiki/FGD
//
// `@PointClass`, `@SolidClass`, `@BaseClass` and friends carry helper calls
// (`base()`, `size()`, `color()`, `model()`, `studio()`, `iconsprite()`), an
// `= classname : "description"` tail and a `[ ... ]` body of
// `key(type) : "display" : "default" : "description"` entries. `choices` and
// `flags` keys add a `= [ ... ]` row block. `@include "file.fgd"` pulls in
// another file relative to the including one.
// ---------------------------------------------------------------------------

enum class FgdTokenKind {
	End,
	Symbol,
	Identifier,
	String,
	Number,
};

struct FgdToken {
	FgdTokenKind kind = FgdTokenKind::End;
	QString text;
	int line = 1;
};

class FgdLexer final {
public:
	explicit FgdLexer(const QString& text)
		: m_text(text)
	{
	}

	const FgdToken& peek(int offset = 0)
	{
		while (m_pending.size() <= offset) {
			m_pending.append(scan());
		}
		return m_pending.at(offset);
	}

	FgdToken take()
	{
		if (m_pending.isEmpty()) {
			m_pending.append(scan());
		}
		return m_pending.takeFirst();
	}

	[[nodiscard]] bool overflowed() const { return m_overflow; }
	[[nodiscard]] bool unterminatedString() const { return m_unterminatedString; }

private:
	FgdToken scan()
	{
		if (m_overflow) {
			return FgdToken{FgdTokenKind::End, QString(), m_line};
		}
		while (m_pos < m_text.size()) {
			const QChar ch = m_text.at(m_pos);
			if (ch == u'\n') {
				++m_line;
				++m_pos;
				continue;
			}
			if (ch.isSpace()) {
				++m_pos;
				continue;
			}
			if (ch == u'/' && (m_pos + 1) < m_text.size() && m_text.at(m_pos + 1) == u'/') {
				while (m_pos < m_text.size() && m_text.at(m_pos) != u'\n') {
					++m_pos;
				}
				continue;
			}
			break;
		}
		if (m_pos >= m_text.size()) {
			return FgdToken{FgdTokenKind::End, QString(), m_line};
		}
		if (++m_tokenCount > kMaxFgdTokens) {
			m_overflow = true;
			return FgdToken{FgdTokenKind::End, QString(), m_line};
		}

		const int line = m_line;
		const QChar ch = m_text.at(m_pos);
		if (ch == u'"') {
			++m_pos;
			const qsizetype begin = m_pos;
			while (m_pos < m_text.size() && m_text.at(m_pos) != u'"') {
				if (m_text.at(m_pos) == u'\n') {
					++m_line;
				}
				++m_pos;
			}
			const QString value = m_text.mid(begin, m_pos - begin);
			if (m_pos >= m_text.size()) {
				m_unterminatedString = true;
			} else {
				++m_pos;
			}
			return FgdToken{FgdTokenKind::String, value, line};
		}
		if (ch == u'@' || ch.isLetter() || ch == u'_') {
			const qsizetype begin = m_pos;
			++m_pos;
			while (m_pos < m_text.size()) {
				const QChar next = m_text.at(m_pos);
				if (next.isLetterOrNumber() || next == u'_' || next == u'.') {
					++m_pos;
					continue;
				}
				break;
			}
			return FgdToken{FgdTokenKind::Identifier, m_text.mid(begin, m_pos - begin), line};
		}
		const bool signedNumber = (ch == u'-' || ch == u'+') && (m_pos + 1) < m_text.size()
			&& (m_text.at(m_pos + 1).isDigit() || m_text.at(m_pos + 1) == u'.');
		if (ch.isDigit() || signedNumber) {
			const qsizetype begin = m_pos;
			++m_pos;
			while (m_pos < m_text.size()) {
				const QChar next = m_text.at(m_pos);
				if (next.isDigit() || next == u'.' || next == u'e' || next == u'E'
					|| ((next == u'-' || next == u'+') && m_pos > begin && (m_text.at(m_pos - 1) == u'e' || m_text.at(m_pos - 1) == u'E'))) {
					++m_pos;
					continue;
				}
				break;
			}
			return FgdToken{FgdTokenKind::Number, m_text.mid(begin, m_pos - begin), line};
		}
		++m_pos;
		return FgdToken{FgdTokenKind::Symbol, QString(ch), line};
	}

	QString m_text;
	qsizetype m_pos = 0;
	int m_line = 1;
	QVector<FgdToken> m_pending;
	int m_tokenCount = 0;
	bool m_overflow = false;
	bool m_unterminatedString = false;
};

bool peekSymbol(FgdLexer& lexer, QChar symbol, int offset = 0)
{
	const FgdToken& token = lexer.peek(offset);
	return token.kind == FgdTokenKind::Symbol && token.text.size() == 1 && token.text.at(0) == symbol;
}

bool takeSymbol(FgdLexer& lexer, QChar symbol)
{
	if (!peekSymbol(lexer, symbol)) {
		return false;
	}
	lexer.take();
	return true;
}

// Reads one value, joining `"a" + "b"` string concatenations.
QString takeValue(FgdLexer& lexer)
{
	const FgdToken& first = lexer.peek();
	if (first.kind == FgdTokenKind::End || first.kind == FgdTokenKind::Symbol) {
		return QString();
	}
	QString value = lexer.take().text;
	while (peekSymbol(lexer, u'+') && lexer.peek(1).kind == FgdTokenKind::String) {
		lexer.take();
		value += lexer.take().text;
	}
	return value;
}

// True when the lexer is parked on `identifier (`, which always begins the next
// key entry and therefore terminates an omitted `: :` field.
bool atKeyStart(FgdLexer& lexer)
{
	return lexer.peek().kind == FgdTokenKind::Identifier && peekSymbol(lexer, u'(', 1);
}

void skipBalanced(FgdLexer& lexer, QChar open, QChar close)
{
	if (!takeSymbol(lexer, open)) {
		return;
	}
	int depth = 1;
	while (depth > 0) {
		const FgdToken token = lexer.take();
		if (token.kind == FgdTokenKind::End) {
			return;
		}
		if (token.kind != FgdTokenKind::Symbol || token.text.size() != 1) {
			continue;
		}
		if (token.text.at(0) == open) {
			++depth;
		} else if (token.text.at(0) == close) {
			--depth;
		}
	}
}

void skipStatement(FgdLexer& lexer)
{
	int depth = 0;
	while (true) {
		const FgdToken& probe = lexer.peek();
		if (probe.kind == FgdTokenKind::End) {
			return;
		}
		if (depth == 0 && probe.kind == FgdTokenKind::Identifier && probe.text.startsWith(u'@')) {
			return;
		}
		const FgdToken token = lexer.take();
		if (token.kind == FgdTokenKind::Symbol && token.text.size() == 1) {
			const QChar ch = token.text.at(0);
			if (ch == u'(' || ch == u'[') {
				++depth;
			} else if (ch == u')' || ch == u']') {
				depth = std::max(0, depth - 1);
			}
		}
	}
}

int spawnflagBitForFgdValue(double value, bool* ok)
{
	*ok = false;
	if (!std::isfinite(value) || value < 0.0) {
		return -1;
	}
	const qint64 integral = static_cast<qint64>(std::llround(value));
	if (integral <= 0) {
		return -1;
	}
	// Valve FGD flag rows are written as the summed value (1, 2, 4, 8, ...).
	if ((integral & (integral - 1)) == 0) {
		int bit = 0;
		qint64 probe = integral;
		while (probe > 1) {
			probe >>= 1;
			++bit;
		}
		if (bit < kSpawnflagBitCount) {
			*ok = true;
			return bit;
		}
		return -1;
	}
	// Some hand-written catalogues list plain bit indexes instead; accept them
	// rather than dropping the row.
	if (integral < kSpawnflagBitCount) {
		*ok = true;
		return static_cast<int>(integral);
	}
	return -1;
}

void parseFgdRowBlock(FgdLexer& lexer, EntityKeyDefinition& key, EntityClassDefinition& definition, bool flagsBlock, EntityDefinitionCatalogue& catalogue, const QString& path)
{
	if (!takeSymbol(lexer, u'[')) {
		return;
	}
	int rows = 0;
	while (!peekSymbol(lexer, u']')) {
		const FgdToken& probe = lexer.peek();
		if (probe.kind == FgdTokenKind::End) {
			return;
		}
		if (probe.kind == FgdTokenKind::Symbol) {
			lexer.take();
			continue;
		}
		const FgdToken valueToken = lexer.take();
		QString label;
		QString third;
		QString fourth;
		int field = 0;
		while (peekSymbol(lexer, u':')) {
			lexer.take();
			QString captured;
			if (!peekSymbol(lexer, u':') && !peekSymbol(lexer, u']')) {
				captured = takeValue(lexer);
			}
			if (field == 0) {
				label = captured;
			} else if (field == 1) {
				third = captured;
			} else if (field == 2) {
				fourth = captured;
			}
			++field;
		}
		++rows;
		if (rows > kMaxChoicesPerKey) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: stopped after %2 rows in one choices/flags block.").arg(path).arg(kMaxChoicesPerKey);
			break;
		}
		if (flagsBlock) {
			bool ok = false;
			const int bit = spawnflagBitForFgdValue(valueToken.text.toDouble(), &ok);
			if (!ok) {
				catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: spawnflag value \"%3\" is not a usable bit.").arg(path).arg(valueToken.line).arg(valueToken.text);
				continue;
			}
			EntitySpawnflagDefinition flag;
			flag.bit = bit;
			flag.name = label.isEmpty() ? valueToken.text : label;
			flag.defaultOn = third.trimmed() == QStringLiteral("1");
			flag.description = fourth;
			if (EntitySpawnflagDefinition* existing = findSpawnflag(definition, flag.name)) {
				*existing = flag;
			} else {
				definition.spawnflags.append(flag);
			}
			continue;
		}
		EntityKeyChoice choice;
		choice.value = valueToken.text;
		choice.label = label;
		key.choices.append(choice);
	}
	takeSymbol(lexer, u']');
}

void parseFgdKey(FgdLexer& lexer, EntityClassDefinition& definition, EntityDefinitionCatalogue& catalogue, const QString& path)
{
	const FgdToken nameToken = lexer.take();
	EntityKeyDefinition key;
	key.key = nameToken.text;

	QStringList typeParts;
	if (takeSymbol(lexer, u'(')) {
		int guard = 0;
		while (!peekSymbol(lexer, u')') && lexer.peek().kind != FgdTokenKind::End && guard < 64) {
			typeParts.append(lexer.take().text);
			++guard;
		}
		takeSymbol(lexer, u')');
	}
	key.typeId = typeParts.join(QString()).toLower();
	key.type = entityKeyTypeFromId(key.typeId);

	// `readonly`, `report` and similar modifiers sit between the type and the
	// first colon.
	while (lexer.peek().kind == FgdTokenKind::Identifier && !peekSymbol(lexer, u'(', 1)) {
		lexer.take();
	}

	int field = 0;
	while (peekSymbol(lexer, u':')) {
		lexer.take();
		QString captured;
		if (!peekSymbol(lexer, u':') && !peekSymbol(lexer, u'=') && !peekSymbol(lexer, u']') && !atKeyStart(lexer)) {
			captured = takeValue(lexer);
		}
		if (field == 0) {
			key.displayName = captured;
		} else if (field == 1) {
			key.defaultValue = captured;
		} else if (field == 2) {
			key.description = captured;
		}
		++field;
	}
	if (key.displayName.isEmpty()) {
		key.displayName = key.key;
	}
	applyRequiredMarker(key);

	const bool flagsBlock = key.type == EntityKeyType::Flags && key.key.compare(QStringLiteral("spawnflags"), Qt::CaseInsensitive) == 0;
	if (peekSymbol(lexer, u'=')) {
		lexer.take();
		parseFgdRowBlock(lexer, key, definition, flagsBlock, catalogue, path);
	}

	for (EntityKeyDefinition& existing : definition.keys) {
		if (existing.key.compare(key.key, Qt::CaseInsensitive) == 0) {
			existing = key;
			return;
		}
	}
	if (definition.keys.size() >= kMaxKeysPerClass) {
		return;
	}
	definition.keys.append(key);
}

void parseFgdBody(FgdLexer& lexer, EntityClassDefinition& definition, EntityDefinitionCatalogue& catalogue, const QString& path)
{
	if (!takeSymbol(lexer, u'[')) {
		return;
	}
	while (!peekSymbol(lexer, u']')) {
		const FgdToken& probe = lexer.peek();
		if (probe.kind == FgdTokenKind::End) {
			return;
		}
		if (probe.kind != FgdTokenKind::Identifier) {
			lexer.take();
			continue;
		}
		const QString lowered = probe.text.toLower();
		if ((lowered == QStringLiteral("input") || lowered == QStringLiteral("output")) && lexer.peek(1).kind == FgdTokenKind::Identifier) {
			lexer.take();
			lexer.take();
			if (peekSymbol(lexer, u'(')) {
				skipBalanced(lexer, u'(', u')');
			}
			while (peekSymbol(lexer, u':')) {
				lexer.take();
				if (!peekSymbol(lexer, u':') && !peekSymbol(lexer, u']') && !atKeyStart(lexer)) {
					takeValue(lexer);
				}
			}
			continue;
		}
		if (!peekSymbol(lexer, u'(', 1)) {
			lexer.take();
			continue;
		}
		parseFgdKey(lexer, definition, catalogue, path);
	}
	takeSymbol(lexer, u']');
}

void applyFgdHelper(EntityClassDefinition& definition, const QString& name, const QVector<FgdToken>& arguments)
{
	const QString lowered = name.toLower();
	if (lowered == QStringLiteral("base")) {
		for (const FgdToken& token : arguments) {
			if (token.kind == FgdTokenKind::Identifier || token.kind == FgdTokenKind::String) {
				if (!definition.baseClasses.contains(token.text, Qt::CaseInsensitive)) {
					definition.baseClasses.append(token.text);
				}
			}
		}
		return;
	}
	if (lowered == QStringLiteral("size")) {
		QVector<double> numbers;
		for (const FgdToken& token : arguments) {
			if (token.kind == FgdTokenKind::Number) {
				numbers.append(token.text.toDouble());
			}
		}
		setBounds(definition, numbers);
		return;
	}
	if (lowered == QStringLiteral("color")) {
		QVector<double> numbers;
		for (const FgdToken& token : arguments) {
			if (token.kind == FgdTokenKind::Number) {
				numbers.append(token.text.toDouble());
			}
		}
		setColor(definition, numbers, false);
		return;
	}
	if (lowered == QStringLiteral("model") || lowered == QStringLiteral("studio") || lowered == QStringLiteral("studioprop")
		|| lowered == QStringLiteral("iconsprite") || lowered == QStringLiteral("sprite")) {
		for (const FgdToken& token : arguments) {
			if (token.kind == FgdTokenKind::String && !token.text.isEmpty()) {
				if (definition.modelHint.isEmpty()) {
					definition.modelHint = token.text;
				}
				return;
			}
		}
	}
}

EntityClassKind fgdClassKind(const QString& token)
{
	const QString lowered = token.toLower();
	if (lowered == QStringLiteral("@baseclass")) {
		return EntityClassKind::Base;
	}
	if (lowered == QStringLiteral("@solidclass")) {
		return EntityClassKind::Brush;
	}
	if (lowered == QStringLiteral("@pointclass") || lowered == QStringLiteral("@npcclass") || lowered == QStringLiteral("@keyframeclass")
		|| lowered == QStringLiteral("@moveclass") || lowered == QStringLiteral("@filterclass") || lowered == QStringLiteral("@pathclass")
		|| lowered == QStringLiteral("@overrideclass")) {
		return EntityClassKind::Point;
	}
	return EntityClassKind::Unknown;
}

// Doom 3 entityDefs gathered across every file of a load: a declaration can
// inherit from one in any other file, so classes are only built once all of
// them are read. The first declaration of a name wins, as Doom 3's
// declaration manager keeps it.
struct Doom3DeclTable {
	QVector<IdTech4EntityDecl> decls;
	QHash<QString, int> index;
};

struct DefinitionLoadContext {
	QSet<QString> visitedFiles;
	// The files being read right now, outermost first: an @include of one of them is a cycle,
	// while an @include of a file read earlier by another route (a diamond) is simply done.
	QStringList includeStack;
	int depth = 0;
	int fileBudget = kMaxDefinitionFiles;
	bool budgetWarned = false;
	Doom3DeclTable doom3;
};

void parseFileInto(EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index, const QString& path, const QByteArray& bytes, EntityDefinitionFormat format, DefinitionLoadContext& context);

void handleFgdInclude(FgdLexer& lexer, EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index, const QString& path, DefinitionLoadContext& context)
{
	const QString relative = takeValue(lexer);
	if (relative.isEmpty()) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: an @include has no file name.").arg(path);
		return;
	}
	if (context.depth >= kMaxIncludeDepth) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: @include \"%2\" was skipped; the include depth limit of %3 was reached.")
								  .arg(path, relative)
								  .arg(kMaxIncludeDepth);
		return;
	}
	const QFileInfo parent(path);
	const QString resolved = QDir(parent.absolutePath()).absoluteFilePath(relative);
	const QFileInfo info(resolved);
	if (!info.exists() || !info.isFile()) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: @include \"%2\" was not found.").arg(path, relative);
		return;
	}
	const QString canonical = info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath();
	if (context.visitedFiles.contains(canonical)) {
		if (context.includeStack.contains(canonical)) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: @include \"%2\" was already loaded; the cycle was broken.").arg(path, relative);
		}
		return;
	}
	if (context.fileBudget <= 0) {
		if (!context.budgetWarned) {
			context.budgetWarned = true;
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 definition files.").arg(kMaxDefinitionFiles);
		}
		return;
	}
	QFile file(info.absoluteFilePath());
	if (!file.open(QIODevice::ReadOnly)) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: @include \"%2\" could not be opened.").arg(path, relative);
		return;
	}
	if (file.size() > kMaxDefinitionFileBytes) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: @include \"%2\" is larger than the %3 byte limit.").arg(path, relative).arg(kMaxDefinitionFileBytes);
		return;
	}
	const QByteArray includedBytes = file.read(kMaxDefinitionFileBytes);
	file.close();
	context.visitedFiles.insert(canonical);
	--context.fileBudget;
	++context.depth;
	context.includeStack.push_back(canonical);
	parseFileInto(catalogue, index, info.absoluteFilePath(), includedBytes, EntityDefinitionFormat::Unknown, context);
	context.includeStack.pop_back();
	--context.depth;
}

void parseFgdDefinitions(const QString& text, const QString& path, EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index, DefinitionLoadContext& context)
{
	FgdLexer lexer(text);
	int classCount = 0;
	while (true) {
		const FgdToken& probe = lexer.peek();
		if (probe.kind == FgdTokenKind::End) {
			break;
		}
		if (probe.kind != FgdTokenKind::Identifier || !probe.text.startsWith(u'@')) {
			lexer.take();
			continue;
		}
		const FgdToken classToken = lexer.take();
		const QString lowered = classToken.text.toLower();
		if (lowered == QStringLiteral("@include")) {
			handleFgdInclude(lexer, catalogue, index, path, context);
			continue;
		}
		const EntityClassKind kind = fgdClassKind(classToken.text);
		if (kind == EntityClassKind::Unknown) {
			skipStatement(lexer);
			continue;
		}

		EntityClassDefinition definition;
		definition.kind = kind;
		definition.sourcePath = path;
		definition.sourceLine = classToken.line;

		while (lexer.peek().kind == FgdTokenKind::Identifier && !lexer.peek().text.startsWith(u'@')) {
			const FgdToken helper = lexer.take();
			QVector<FgdToken> arguments;
			if (takeSymbol(lexer, u'(')) {
				int guard = 0;
				while (!peekSymbol(lexer, u')') && lexer.peek().kind != FgdTokenKind::End && guard < kMaxHelperTokens) {
					const FgdToken argument = lexer.take();
					if (argument.kind != FgdTokenKind::Symbol) {
						arguments.append(argument);
					}
					++guard;
				}
				takeSymbol(lexer, u')');
			}
			applyFgdHelper(definition, helper.text, arguments);
		}

		if (!takeSymbol(lexer, u'=')) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: an entity class has no \"= classname\" tail.").arg(path).arg(classToken.line);
			skipStatement(lexer);
			continue;
		}
		const FgdToken& nameProbe = lexer.peek();
		if (nameProbe.kind != FgdTokenKind::Identifier && nameProbe.kind != FgdTokenKind::String) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: an entity class name is missing.").arg(path).arg(classToken.line);
			skipStatement(lexer);
			continue;
		}
		definition.className = lexer.take().text;

		int descriptionField = 0;
		while (peekSymbol(lexer, u':')) {
			lexer.take();
			QString captured;
			if (!peekSymbol(lexer, u':') && !peekSymbol(lexer, u'[')) {
				captured = takeValue(lexer);
			}
			if (!captured.isEmpty()) {
				if (definition.description.isEmpty()) {
					definition.description = captured;
				} else if (descriptionField < 3) {
					definition.description += QStringLiteral("\n") + captured;
				}
			}
			++descriptionField;
		}

		if (peekSymbol(lexer, u'[')) {
			parseFgdBody(lexer, definition, catalogue, path);
		}

		std::sort(definition.spawnflags.begin(), definition.spawnflags.end(), [](const EntitySpawnflagDefinition& a, const EntitySpawnflagDefinition& b) {
			return a.bit < b.bit;
		});
		definition.sourceFormat = EntityDefinitionFormat::ValveFgd;
		insertParsedClass(catalogue, index, definition, false);
		++classCount;
		if (classCount >= kMaxClasses) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: stopped after %2 entity classes in one file.").arg(path).arg(kMaxClasses);
			break;
		}
	}
	if (lexer.overflowed()) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: stopped after %2 tokens.").arg(path).arg(kMaxFgdTokens);
	}
	if (lexer.unterminatedString()) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: a quoted string is never closed.").arg(path);
	}
	if (classCount == 0) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: no entity classes were found.").arg(path);
	}
}

// ---------------------------------------------------------------------------
// Quake III `.ent`
//
// q3map2 writes the BSP entity lump back out as plain `{ "key" "value" }`
// blocks. It is an entity list rather than a definition file: there are no key
// types, descriptions or spawnflag names in it, so this reader recovers the
// classnames and the set of keys each class was seen with and warns about what
// the format cannot carry.
// Reference: the Quake III Arena BSP entity lump, described in the released
// q3map2 sources and in the Quake III Arena shader/entity documentation at
// https://www.qeradiant.com/manual/Q3AShader_Manual/
// ---------------------------------------------------------------------------

void parseEntDefinitions(const QString& text, const QString& path, EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index)
{
	qsizetype cursor = 0;
	int line = 1;
	int blocks = 0;
	int recovered = 0;
	bool unterminatedString = false;

	auto readToken = [&](QString* out, bool* quoted, int* tokenLine) -> bool {
		while (cursor < text.size()) {
			const QChar ch = text.at(cursor);
			if (ch == u'\n') {
				++line;
				++cursor;
				continue;
			}
			if (ch.isSpace()) {
				++cursor;
				continue;
			}
			if (ch == u'/' && (cursor + 1) < text.size() && text.at(cursor + 1) == u'/') {
				while (cursor < text.size() && text.at(cursor) != u'\n') {
					++cursor;
				}
				continue;
			}
			break;
		}
		if (cursor >= text.size()) {
			return false;
		}
		*tokenLine = line;
		const QChar ch = text.at(cursor);
		if (ch == u'"') {
			++cursor;
			const qsizetype begin = cursor;
			while (cursor < text.size() && text.at(cursor) != u'"') {
				if (text.at(cursor) == u'\n') {
					++line;
				}
				++cursor;
			}
			*out = text.mid(begin, cursor - begin);
			if (cursor >= text.size()) {
				unterminatedString = true;
			} else {
				++cursor;
			}
			*quoted = true;
			return true;
		}
		const qsizetype begin = cursor;
		while (cursor < text.size() && !text.at(cursor).isSpace()) {
			++cursor;
		}
		*out = text.mid(begin, cursor - begin);
		*quoted = false;
		return true;
	};

	QString token;
	bool quoted = false;
	int tokenLine = 1;
	while (readToken(&token, &quoted, &tokenLine)) {
		if (quoted || token != QStringLiteral("{")) {
			continue;
		}
		EntityClassDefinition definition;
		definition.sourcePath = path;
		definition.sourceLine = tokenLine;
		QString modelValue;
		int pairs = 0;
		while (readToken(&token, &quoted, &tokenLine)) {
			if (!quoted && token == QStringLiteral("}")) {
				break;
			}
			if (!quoted) {
				continue;
			}
			const QString key = token;
			QString value;
			if (!readToken(&value, &quoted, &tokenLine) || !quoted) {
				break;
			}
			if (++pairs > kMaxKeysPerClass) {
				break;
			}
			if (key.compare(QStringLiteral("classname"), Qt::CaseInsensitive) == 0) {
				definition.className = value;
				continue;
			}
			if (key.compare(QStringLiteral("model"), Qt::CaseInsensitive) == 0) {
				modelValue = value;
			}
			EntityKeyDefinition entry;
			entry.key = key;
			entry.type = inferKeyTypeFromName(key);
			entry.typeId = entityKeyTypeId(entry.type);
			entry.displayName = key;
			bool duplicate = false;
			for (const EntityKeyDefinition& existing : definition.keys) {
				if (existing.key.compare(key, Qt::CaseInsensitive) == 0) {
					duplicate = true;
					break;
				}
			}
			if (!duplicate && definition.keys.size() < kMaxKeysPerClass) {
				definition.keys.append(entry);
			}
		}
		++blocks;
		if (definition.className.isEmpty()) {
			continue;
		}
		// An inline `*N` model reference is what a brush entity looks like in a
		// compiled entity lump.
		definition.kind = modelValue.startsWith(u'*') ? EntityClassKind::Brush : EntityClassKind::Point;
		definition.sourceFormat = EntityDefinitionFormat::Quake3Ent;
		insertParsedClass(catalogue, index, definition, true);
		++recovered;
		if (blocks >= kMaxEntBlocks) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: stopped after %2 entity blocks.").arg(path).arg(kMaxEntBlocks);
			break;
		}
	}
	if (unterminatedString) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: a quoted string is never closed.").arg(path);
	}
	if (recovered == 0) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: no classnames were found.").arg(path);
	} else {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: .ent files list placed entities, so key types, defaults, descriptions and spawnflag names are unavailable.").arg(path);
	}
}

// ---------------------------------------------------------------------------
// Doom 3 entityDef declarations
//
// The text, the declarations and `inherit` follow core/idtech4_decl. A class
// is then made from each resolved declaration the way DoomEdit makes one in
// EClass_InitFromDict (neo/tools/radiant/ECLASS.CPP in id Software's GPL
// DOOM-3 source at a9c49da5, GPL-3.0 or later with id's additional terms;
// read for behaviour, original implementation):
// - a declaration with no editor_ key is not offered in the editor (Base);
// - editor_color is the class colour, 0..1, blue when missing;
// - editor_mins of "?" makes a sizeable brush class, anything else a point
//   class with editor_mins/editor_maxs as its box;
// - editor_usage, editor_usage1 ... make the description, in key order;
// - editor_var, editor_int, editor_float, editor_bool, editor_color,
//   editor_mat, editor_model, editor_gui and editor_snd followed by a key
//   document that key, typed by the prefix;
// - editor_light, editor_rotatable, editor_showangle, editor_mover,
//   editor_env, editor_combatnode and editor_ragdoll, and the classes light,
//   path, target_null, worldspawn, speaker, func_emitter, func_splat and
//   func_liquid set the editor flags.
// Two keys DoomEdit does not read also hide a class: editor_ignore, which
// some def files set on internal declarations, and `editor_visibility`
// "hidden" on the declaration itself (not inherited), as DarkRadiant 3.9.0
// reads it (radiantcore/eclass/EntityClass.cpp,
// https://github.com/codereader/DarkRadiant, GPL-2.0 or later; behaviour
// only).
// Every other key of the declaration becomes a key of the class with the
// declaration's value as its default.
// ---------------------------------------------------------------------------

// idDict::GetBool: the value read as a whole number (atoi), true when not 0.
bool idTech4Bool(const QString& value)
{
	const QString trimmed = value.trimmed();
	qsizetype at = 0;
	if (at < trimmed.size() && (trimmed.at(at) == u'+' || trimmed.at(at) == u'-')) {
		++at;
	}
	bool nonZero = false;
	for (; at < trimmed.size() && trimmed.at(at).isDigit(); ++at) {
		nonZero = nonZero || trimmed.at(at) != u'0';
	}
	return nonZero;
}

struct Doom3VarPrefix {
	const char* prefix;
	EntityKeyType type;
	const char* typeId;
};

// DoomEdit's EvarPrefixes, in its order.
constexpr Doom3VarPrefix kDoom3VarPrefixes[] = {
	{"editor_var ", EntityKeyType::String, "var"},
	{"editor_int ", EntityKeyType::Integer, "int"},
	{"editor_float ", EntityKeyType::Real, "float"},
	{"editor_bool ", EntityKeyType::Boolean, "bool"},
	{"editor_color ", EntityKeyType::Color, "color"},
	{"editor_mat ", EntityKeyType::Texture, "mat"},
	{"editor_model ", EntityKeyType::Model, "model"},
	{"editor_gui ", EntityKeyType::String, "gui"},
	{"editor_snd ", EntityKeyType::Sound, "snd"},
};

// The type of a Doom 3 spawn key no editor_ key documents, from the naming
// the game code follows: `name` is the entity's identity, target and bind
// keys name other entities (level_idtech4.h), snd_ keys are sound shaders,
// mtr_ keys materials, def_ keys other entityDefs, and so on.
EntityKeyType inferIdTech4KeyType(const QString& key, QString* typeId)
{
	const QString lower = key.toLower();
	const auto typed = [typeId](EntityKeyType type, const QString& id) {
		if (typeId) {
			*typeId = id.isEmpty() ? entityKeyTypeId(type) : id;
		}
		return type;
	};
	if (lower == QLatin1String(kLevelMapIdTech4NameKey)) {
		return typed(EntityKeyType::TargetSource, QStringLiteral("name"));
	}
	if (const QString link = levelMapIdTech4LinkKind(key); !link.isEmpty()) {
		return typed(EntityKeyType::TargetDestination, link);
	}
	if (lower == QStringLiteral("origin")) {
		return typed(EntityKeyType::Vector, QString());
	}
	if (lower == QStringLiteral("angle")) {
		return typed(EntityKeyType::Angle, QString());
	}
	if (lower == QStringLiteral("rotation")) {
		return typed(EntityKeyType::String, QStringLiteral("matrix"));
	}
	if (lower == QStringLiteral("_color") || lower == QStringLiteral("color")) {
		return typed(EntityKeyType::Color, QString());
	}
	if (lower == QStringLiteral("model") || lower.startsWith(QStringLiteral("model_"))) {
		return typed(EntityKeyType::Model, QString());
	}
	if (lower.startsWith(QStringLiteral("snd_")) || lower == QStringLiteral("s_shader")) {
		return typed(EntityKeyType::Sound, QString());
	}
	if (lower.startsWith(QStringLiteral("mtr_")) || lower == QStringLiteral("texture") || lower == QStringLiteral("shader")) {
		return typed(EntityKeyType::Texture, QStringLiteral("material"));
	}
	if (lower == QStringLiteral("skin") || lower.startsWith(QStringLiteral("skin_"))) {
		return typed(EntityKeyType::String, QStringLiteral("skin"));
	}
	if (lower.startsWith(QStringLiteral("def_"))) {
		return typed(EntityKeyType::String, QStringLiteral("entitydef"));
	}
	if (lower == QStringLiteral("gui") || lower == QStringLiteral("gui2") || lower == QStringLiteral("gui3")) {
		return typed(EntityKeyType::String, QStringLiteral("gui"));
	}
	return typed(EntityKeyType::String, QString());
}

// Keys the class records in its own fields rather than as keys to edit.
bool isDoom3ClassFieldKey(const QString& key)
{
	return key.compare(QStringLiteral("classname"), Qt::CaseInsensitive) == 0 || key.compare(QStringLiteral("spawnclass"), Qt::CaseInsensitive) == 0
		|| key.compare(QStringLiteral("scriptobject"), Qt::CaseInsensitive) == 0 || key.compare(QStringLiteral("spawnfunc"), Qt::CaseInsensitive) == 0
		|| key.startsWith(QStringLiteral("editor_"), Qt::CaseInsensitive) || idTech4IsInheritKey(key);
}

QVector<double> threeNumbers(const QString& text)
{
	// idDict::GetVector's sscanf leaves the components it cannot read at 0.
	QVector<double> numbers = numbersIn(text);
	numbers.resize(3, 0.0);
	return numbers;
}

EntityClassDefinition classFromIdTech4Decl(const IdTech4ResolvedEntityDecl& resolved)
{
	EntityClassDefinition definition;
	const QString& name = resolved.decl.name;
	definition.className = name;
	definition.sourcePath = resolved.decl.sourcePath;
	definition.sourceLine = resolved.decl.line;
	definition.sourceFormat = EntityDefinitionFormat::Doom3EntityDef;
	definition.baseClasses = resolved.parents;
	definition.spawnClass = resolved.value(QStringLiteral("spawnclass"));
	definition.scriptObject = resolved.value(QStringLiteral("scriptobject"));
	definition.spawnFunction = resolved.value(QStringLiteral("spawnfunc"));
	definition.defaultMaterial = resolved.value(QStringLiteral("editor_material"));
	definition.modelHint = resolved.value(QStringLiteral("model"));

	bool editorKeys = false;
	for (const QPair<QString, QString>& pair : resolved.keys) {
		if (pair.first.startsWith(QStringLiteral("editor_"), Qt::CaseInsensitive)) {
			editorKeys = true;
			break;
		}
	}
	const QString mins = resolved.value(QStringLiteral("editor_mins")).trimmed();
	const bool hidden = idTech4Bool(resolved.value(QStringLiteral("editor_ignore")))
		|| resolved.decl.value(QStringLiteral("editor_visibility")).trimmed().compare(QStringLiteral("hidden"), Qt::CaseInsensitive) == 0;
	if (!editorKeys || hidden) {
		definition.kind = EntityClassKind::Base;
	} else if (mins == QStringLiteral("?")) {
		definition.kind = EntityClassKind::Brush;
	} else {
		definition.kind = EntityClassKind::Point;
	}
	// A box only when the declaration gives one: DoomEdit's zero box for a
	// class with neither key would hide the entity in the views.
	if (mins != QStringLiteral("?") && (resolved.contains(QStringLiteral("editor_mins")) || resolved.contains(QStringLiteral("editor_maxs")))) {
		QVector<double> bounds = threeNumbers(resolved.value(QStringLiteral("editor_mins")));
		bounds += threeNumbers(resolved.value(QStringLiteral("editor_maxs")));
		setBounds(definition, bounds);
	}
	if (resolved.contains(QStringLiteral("editor_color"))) {
		setColor(definition, threeNumbers(resolved.value(QStringLiteral("editor_color"))), true);
	} else if (definition.kind != EntityClassKind::Base) {
		setColor(definition, {0.0, 0.0, 1.0}, true);
	}

	QString usage;
	for (const QPair<QString, QString>& pair : resolved.keys) {
		if (!pair.first.startsWith(QStringLiteral("editor_usage"), Qt::CaseInsensitive)) {
			continue;
		}
		usage += pair.second;
		if (pair.second.isEmpty() || !usage.endsWith(u'\n')) {
			usage += u'\n';
		}
	}
	definition.description = usage.trimmed();

	using Flag = EntityClassEditorFlag;
	const auto setFlag = [&definition](Flag flag) {
		definition.editorFlags |= static_cast<quint32>(flag);
	};
	const auto flagKey = [&resolved](const char* key) {
		return idTech4Bool(resolved.value(QString::fromLatin1(key)));
	};
	if (flagKey("editor_rotatable")) {
		setFlag(Flag::Rotatable);
	}
	if (flagKey("editor_showangle")) {
		setFlag(Flag::ShowAngle);
	}
	if (flagKey("editor_mover")) {
		setFlag(Flag::Mover);
	}
	if (flagKey("editor_env") || name.startsWith(QStringLiteral("env_"), Qt::CaseInsensitive)) {
		setFlag(Flag::Environment);
		setFlag(Flag::Rotatable);
		if (flagKey("editor_ragdoll")) {
			setFlag(Flag::Ragdoll);
		}
	}
	if (flagKey("editor_combatnode")) {
		setFlag(Flag::CombatNode);
	}
	if (flagKey("editor_light")) {
		setFlag(Flag::Light);
	}
	const auto named = [&name](const char* className) {
		return name.compare(QLatin1String(className), Qt::CaseInsensitive) == 0;
	};
	if (named("light")) {
		setFlag(Flag::Light);
	} else if (named("path")) {
		setFlag(Flag::Path);
	} else if (named("target_null")) {
		setFlag(Flag::CameraView);
	} else if (named("worldspawn")) {
		setFlag(Flag::Worldspawn);
	} else if (named("speaker")) {
		setFlag(Flag::Speaker);
	} else if (named("func_emitter") || named("func_splat")) {
		setFlag(Flag::Particle);
	} else if (named("func_liquid")) {
		setFlag(Flag::Liquid);
	}

	// The keys the editor_ prefixes document first, in DoomEdit's order, then
	// the declaration's other keys in its own order.
	QSet<QString> declared;
	for (const Doom3VarPrefix& prefix : kDoom3VarPrefixes) {
		const QString marker = QString::fromLatin1(prefix.prefix);
		for (const QPair<QString, QString>& pair : resolved.keys) {
			if (!pair.first.startsWith(marker, Qt::CaseInsensitive)) {
				continue;
			}
			const QString key = pair.first.mid(marker.size()).trimmed();
			if (key.isEmpty() || declared.contains(key.toLower()) || definition.keys.size() >= kMaxKeysPerClass) {
				continue;
			}
			declared.insert(key.toLower());
			EntityKeyDefinition entry;
			entry.key = key;
			entry.type = prefix.type;
			entry.typeId = QString::fromLatin1(prefix.typeId);
			entry.displayName = key;
			entry.description = pair.second.trimmed();
			applyRequiredMarker(entry);
			// An entity's name and the keys that name other entities keep their
			// link meaning whatever prefix documents them.
			const EntityKeyType inferred = inferIdTech4KeyType(key, nullptr);
			if (inferred == EntityKeyType::TargetSource || inferred == EntityKeyType::TargetDestination) {
				entry.type = inferred;
			}
			entry.defaultValue = resolved.value(key);
			definition.keys.append(entry);
		}
	}
	for (const QPair<QString, QString>& pair : resolved.keys) {
		if (isDoom3ClassFieldKey(pair.first) || declared.contains(pair.first.toLower()) || definition.keys.size() >= kMaxKeysPerClass) {
			continue;
		}
		declared.insert(pair.first.toLower());
		EntityKeyDefinition entry;
		entry.key = pair.first;
		entry.type = inferIdTech4KeyType(pair.first, &entry.typeId);
		entry.displayName = pair.first;
		entry.defaultValue = pair.second;
		definition.keys.append(entry);
	}
	return definition;
}

QString declProblemText(const IdTech4DeclProblem& problem, const QString& path)
{
	switch (problem.kind) {
	case IdTech4DeclProblemKind::UnterminatedString:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: a quoted string is never closed.").arg(path).arg(problem.line);
	case IdTech4DeclProblemKind::NewlineInString:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: a quoted string runs over a line break, which Doom 3 refuses.").arg(path).arg(problem.line);
	case IdTech4DeclProblemKind::UnterminatedComment:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: a /* comment is never closed.").arg(path);
	case IdTech4DeclProblemKind::BrokenConcatenation:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: a backslash between strings is not followed by another string.").arg(path).arg(problem.line);
	case IdTech4DeclProblemKind::TokenLimit:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: stopped after %2 tokens.").arg(path).arg(kMaxDeclTokens);
	}
	return QString();
}

// Adds one file's entityDefs to the load's table, with Doom 3's warnings.
void addDoom3Decls(EntityDefinitionCatalogue& catalogue, Doom3DeclTable& table, const QString& path, const QString& text)
{
	const IdTech4ParsedDeclFile file = parseIdTech4DeclFile(text, kMaxDeclTokens);
	for (const IdTech4DeclProblem& problem : file.problems) {
		catalogue.warnings << declProblemText(problem, path);
	}
	if (file.strayTokenLine > 0) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: text outside any declaration was skipped.").arg(path).arg(file.strayTokenLine);
	}
	for (const int line : file.unnamedBlockLines) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: a block with no declaration name was skipped.").arg(path).arg(line);
	}
	for (const IdTech4ParsedDecl& decl : file.decls) {
		if (!decl.closed) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: declaration \"%3\" is not closed.").arg(path).arg(decl.line).arg(decl.name);
		}
	}
	if (file.decls.isEmpty()) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1: no declarations were found.").arg(path);
	}
	for (IdTech4EntityDecl& decl : idTech4EntityDecls(file, path)) {
		if (decl.defaulted) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: entityDef \"%3\" expects a quoted key but found \"%4\"; Doom 3 rejects the declaration and keeps an empty default in its place.")
									  .arg(path)
									  .arg(decl.problemLine)
									  .arg(decl.name, decl.problemToken);
		}
		for (const QString& key : std::as_const(decl.repeatedKeys)) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: entityDef \"%3\" sets \"%4\" more than once; the last value is used.")
									  .arg(path)
									  .arg(decl.line)
									  .arg(decl.name, key);
		}
		for (const QString& key : std::as_const(decl.keysWithoutValue)) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: key \"%3\" in entityDef \"%4\" has no value.")
									  .arg(path)
									  .arg(decl.line)
									  .arg(key, decl.name);
		}
		const QString lower = decl.name.toLower();
		if (const auto existing = table.index.constFind(lower); existing != table.index.cend()) {
			const IdTech4EntityDecl& first = table.decls.at(existing.value());
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1:%2: entityDef \"%3\" was already defined at %4:%5; Doom 3 keeps the first declaration and ignores this one.")
									  .arg(path)
									  .arg(decl.line)
									  .arg(decl.name, first.sourcePath)
									  .arg(first.line);
			continue;
		}
		if (table.decls.size() >= kMaxClasses) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 entity classes.").arg(kMaxClasses);
			break;
		}
		table.index.insert(lower, static_cast<int>(table.decls.size()));
		table.decls.append(std::move(decl));
	}
}

// Builds the classes of every gathered entityDef, once all files are read.
void flushDoom3Decls(EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index, Doom3DeclTable& table)
{
	if (table.decls.isEmpty()) {
		return;
	}
	const QVector<IdTech4ResolvedEntityDecl> resolved = resolveIdTech4EntityDecls(table.decls);
	for (const IdTech4ResolvedEntityDecl& decl : resolved) {
		insertParsedClass(catalogue, index, classFromIdTech4Decl(decl), false);
	}
	table = {};
}

// ---------------------------------------------------------------------------
// Shared file entry point and inheritance resolution
// ---------------------------------------------------------------------------

void parseFileInto(EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index, const QString& path, const QByteArray& bytes, EntityDefinitionFormat format, DefinitionLoadContext& context)
{
	if (bytes.size() > kMaxDefinitionFileBytes) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1 is larger than the %2 byte limit and was skipped.").arg(path).arg(kMaxDefinitionFileBytes);
		return;
	}
	EntityDefinitionFormat resolved = format;
	if (resolved == EntityDefinitionFormat::Unknown) {
		resolved = detectEntityDefinitionFormat(path, bytes);
	}
	if (resolved == EntityDefinitionFormat::Unknown) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1 is not a recognized entity definition file.").arg(path);
		return;
	}
	catalogue.sourcePaths.append(path);
	catalogue.sourceFormats.append(resolved);

	const QString text = decodeDefinitionText(bytes);
	switch (resolved) {
	case EntityDefinitionFormat::RadiantDef:
		parseRadiantDefinitions(text, path, catalogue, index);
		break;
	case EntityDefinitionFormat::ValveFgd:
		parseFgdDefinitions(text, path, catalogue, index, context);
		break;
	case EntityDefinitionFormat::Quake3Ent:
		parseEntDefinitions(text, path, catalogue, index);
		break;
	case EntityDefinitionFormat::Doom3EntityDef:
		// Classes are built by flushDoom3Decls once every file is read.
		addDoom3Decls(catalogue, context.doom3, path, text);
		break;
	case EntityDefinitionFormat::Unknown:
		break;
	}
}

void finalizeCatalogue(EntityDefinitionCatalogue& catalogue)
{
	std::sort(catalogue.classes.begin(), catalogue.classes.end(), classLessThan);
	catalogue.pointClassCount = 0;
	catalogue.brushClassCount = 0;
	catalogue.baseClassCount = 0;
	for (const EntityClassDefinition& definition : catalogue.classes) {
		switch (definition.kind) {
		case EntityClassKind::Point:
			++catalogue.pointClassCount;
			break;
		case EntityClassKind::Brush:
			++catalogue.brushClassCount;
			break;
		case EntityClassKind::Base:
			++catalogue.baseClassCount;
			break;
		case EntityClassKind::Unknown:
			break;
		}
	}
}

enum class ResolveState {
	Pending,
	Active,
	Done,
	Cyclic,
};

void resolveClassInheritance(EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index, QVector<ResolveState>& states, QStringList& chain, int classIndex)
{
	if (classIndex < 0 || classIndex >= catalogue.classes.size()) {
		return;
	}
	if (states.at(classIndex) == ResolveState::Done || states.at(classIndex) == ResolveState::Cyclic) {
		return;
	}
	if (states.at(classIndex) == ResolveState::Active) {
		QStringList cycle = chain;
		cycle.append(catalogue.classes.at(classIndex).className);
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity class inheritance cycle: %1.").arg(cycle.join(QStringLiteral(" -> ")));
		states[classIndex] = ResolveState::Cyclic;
		return;
	}
	if (chain.size() >= kMaxIncludeDepth * 4) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity class \"%1\" inherits too deeply; the chain was cut.").arg(catalogue.classes.at(classIndex).className);
		states[classIndex] = ResolveState::Done;
		return;
	}

	states[classIndex] = ResolveState::Active;
	chain.append(catalogue.classes.at(classIndex).className);

	const QStringList bases = catalogue.classes.at(classIndex).baseClasses;
	QVector<EntityKeyDefinition> inheritedKeys;
	QVector<EntitySpawnflagDefinition> inheritedFlags;
	QString inheritedDescription;
	QString inheritedModel;
	bool inheritedHasSize = false;
	double inheritedMins[3] = {0.0, 0.0, 0.0};
	double inheritedMaxs[3] = {0.0, 0.0, 0.0};
	bool inheritedHasColor = false;
	int inheritedColor[3] = {0, 0, 0};

	for (const QString& base : bases) {
		const int baseIndex = index.value(base.toLower(), -1);
		if (baseIndex < 0) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity class \"%1\" inherits unknown base class \"%2\".").arg(catalogue.classes.at(classIndex).className, base);
			continue;
		}
		if (baseIndex == classIndex) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity class inheritance cycle: %1.").arg(catalogue.classes.at(classIndex).className);
			continue;
		}
		resolveClassInheritance(catalogue, index, states, chain, baseIndex);
		if (states.at(baseIndex) == ResolveState::Cyclic) {
			states[classIndex] = ResolveState::Cyclic;
			continue;
		}
		const EntityClassDefinition& resolvedBase = catalogue.classes.at(baseIndex);
		for (const EntityKeyDefinition& key : resolvedBase.keys) {
			bool present = false;
			for (const EntityKeyDefinition& existing : inheritedKeys) {
				if (existing.key.compare(key.key, Qt::CaseInsensitive) == 0) {
					present = true;
					break;
				}
			}
			if (!present && inheritedKeys.size() < kMaxKeysPerClass) {
				inheritedKeys.append(key);
			}
		}
		for (const EntitySpawnflagDefinition& flag : resolvedBase.spawnflags) {
			bool present = false;
			for (const EntitySpawnflagDefinition& existing : inheritedFlags) {
				if (existing.bit == flag.bit) {
					present = true;
					break;
				}
			}
			if (!present) {
				inheritedFlags.append(flag);
			}
		}
		if (inheritedDescription.isEmpty()) {
			inheritedDescription = resolvedBase.description;
		}
		if (inheritedModel.isEmpty()) {
			inheritedModel = resolvedBase.modelHint;
		}
		if (!inheritedHasSize && resolvedBase.hasSize) {
			inheritedHasSize = true;
			for (int axis = 0; axis < 3; ++axis) {
				inheritedMins[axis] = resolvedBase.mins[axis];
				inheritedMaxs[axis] = resolvedBase.maxs[axis];
			}
		}
		if (!inheritedHasColor && resolvedBase.hasColor) {
			inheritedHasColor = true;
			for (int axis = 0; axis < 3; ++axis) {
				inheritedColor[axis] = resolvedBase.color[axis];
			}
		}
	}

	EntityClassDefinition& definition = catalogue.classes[classIndex];
	// The derived class wins for anything it declares itself; inherited entries
	// keep the order their bases declared them in.
	QVector<EntityKeyDefinition> mergedKeys = inheritedKeys;
	for (const EntityKeyDefinition& key : definition.keys) {
		bool replaced = false;
		for (EntityKeyDefinition& existing : mergedKeys) {
			if (existing.key.compare(key.key, Qt::CaseInsensitive) == 0) {
				existing = key;
				replaced = true;
				break;
			}
		}
		if (!replaced && mergedKeys.size() < kMaxKeysPerClass) {
			mergedKeys.append(key);
		}
	}
	definition.keys = mergedKeys;

	QVector<EntitySpawnflagDefinition> mergedFlags = inheritedFlags;
	for (const EntitySpawnflagDefinition& flag : definition.spawnflags) {
		bool replaced = false;
		for (EntitySpawnflagDefinition& existing : mergedFlags) {
			if (existing.bit == flag.bit) {
				existing = flag;
				replaced = true;
				break;
			}
		}
		if (!replaced) {
			mergedFlags.append(flag);
		}
	}
	// A name the derived class reused on a different bit must not appear twice.
	QVector<EntitySpawnflagDefinition> deduped;
	for (const EntitySpawnflagDefinition& flag : mergedFlags) {
		bool shadowed = false;
		for (const EntitySpawnflagDefinition& own : definition.spawnflags) {
			if (own.bit != flag.bit && own.name.compare(flag.name, Qt::CaseInsensitive) == 0) {
				shadowed = true;
				break;
			}
		}
		if (!shadowed) {
			deduped.append(flag);
		}
	}
	std::sort(deduped.begin(), deduped.end(), [](const EntitySpawnflagDefinition& a, const EntitySpawnflagDefinition& b) {
		return a.bit < b.bit;
	});
	definition.spawnflags = deduped;

	if (definition.description.isEmpty()) {
		definition.description = inheritedDescription;
	}
	if (definition.modelHint.isEmpty()) {
		definition.modelHint = inheritedModel;
	}
	if (!definition.hasSize && inheritedHasSize) {
		definition.hasSize = true;
		for (int axis = 0; axis < 3; ++axis) {
			definition.mins[axis] = inheritedMins[axis];
			definition.maxs[axis] = inheritedMaxs[axis];
		}
	}
	if (!definition.hasColor && inheritedHasColor) {
		definition.hasColor = true;
		for (int axis = 0; axis < 3; ++axis) {
			definition.color[axis] = inheritedColor[axis];
		}
	}

	chain.removeLast();
	if (states.at(classIndex) != ResolveState::Cyclic) {
		states[classIndex] = ResolveState::Done;
	}
}

void resolveInheritance(EntityDefinitionCatalogue& catalogue, QHash<QString, int>& index)
{
	QVector<ResolveState> states(catalogue.classes.size(), ResolveState::Pending);
	QStringList chain;
	for (int classIndex = 0; classIndex < catalogue.classes.size(); ++classIndex) {
		chain.clear();
		resolveClassInheritance(catalogue, index, states, chain, classIndex);
	}
}

// ---------------------------------------------------------------------------
// Validation helpers
// ---------------------------------------------------------------------------

bool isDoomThingClassName(const QString& className)
{
	if (!className.startsWith(QStringLiteral("thing:"))) {
		return false;
	}
	const QString suffix = className.mid(6);
	if (suffix.isEmpty()) {
		return false;
	}
	for (const QChar ch : suffix) {
		if (!ch.isDigit()) {
			return false;
		}
	}
	return true;
}

bool parseIntegerValue(const QString& value, qint64* out)
{
	bool ok = false;
	const qint64 parsed = value.trimmed().toLongLong(&ok);
	if (ok && out) {
		*out = parsed;
	}
	return ok;
}

bool parseRealValue(const QString& value)
{
	bool ok = false;
	const double parsed = value.trimmed().toDouble(&ok);
	return ok && std::isfinite(parsed);
}

bool parseBooleanValue(const QString& value)
{
	const QString lower = value.trimmed().toLower();
	return lower == QStringLiteral("0") || lower == QStringLiteral("1") || lower == QStringLiteral("true")
		|| lower == QStringLiteral("false") || lower == QStringLiteral("yes") || lower == QStringLiteral("no");
}

// Returns an empty string when the value parses, or a reason when it does not.
QString describeValueProblem(const EntityKeyDefinition& key, const QString& value)
{
	const QString trimmed = value.trimmed();
	if (trimmed.isEmpty()) {
		return QString();
	}
	switch (key.type) {
	case EntityKeyType::Integer:
	case EntityKeyType::Flags: {
		qint64 parsed = 0;
		if (!parseIntegerValue(trimmed, &parsed)) {
			return QCoreApplication::translate("SlopStudioEntityDefinitions", "expected a whole number");
		}
		return QString();
	}
	case EntityKeyType::Real:
		return parseRealValue(trimmed) ? QString() : QCoreApplication::translate("SlopStudioEntityDefinitions", "expected a number");
	case EntityKeyType::Boolean:
		return parseBooleanValue(trimmed) ? QString() : QCoreApplication::translate("SlopStudioEntityDefinitions", "expected 0 or 1");
	case EntityKeyType::Vector: {
		bool clean = false;
		const QVector<double> numbers = numbersIn(trimmed, &clean);
		if (!clean || numbers.size() != 3) {
			return QCoreApplication::translate("SlopStudioEntityDefinitions", "expected three numbers");
		}
		return QString();
	}
	case EntityKeyType::Color: {
		bool clean = false;
		const QVector<double> numbers = numbersIn(trimmed, &clean);
		if (!clean || (numbers.size() != 3 && numbers.size() != 4)) {
			return QCoreApplication::translate("SlopStudioEntityDefinitions", "expected three or four numbers");
		}
		return QString();
	}
	case EntityKeyType::Angle: {
		bool clean = false;
		const QVector<double> numbers = numbersIn(trimmed, &clean);
		if (!clean || (numbers.size() != 1 && numbers.size() != 3)) {
			return QCoreApplication::translate("SlopStudioEntityDefinitions", "expected one angle or three angles");
		}
		return QString();
	}
	case EntityKeyType::Choices: {
		if (key.choices.isEmpty()) {
			return QString();
		}
		for (const EntityKeyChoice& choice : key.choices) {
			if (choice.value.compare(trimmed, Qt::CaseInsensitive) == 0) {
				return QString();
			}
		}
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "not one of the declared choices");
	}
	case EntityKeyType::String:
	case EntityKeyType::TargetSource:
	case EntityKeyType::TargetDestination:
	case EntityKeyType::Sound:
	case EntityKeyType::Model:
	case EntityKeyType::Texture:
		break;
	}
	return QString();
}

bool isFallbackTargetKey(const QString& key)
{
	const QString lower = key.toLower();
	return lower == QStringLiteral("target") || lower == QStringLiteral("killtarget") || lower == QStringLiteral("pathtarget")
		|| lower == QStringLiteral("target2") || lower == QStringLiteral("target3") || lower == QStringLiteral("target4");
}

bool isFallbackTargetNameKey(const QString& key)
{
	return key.compare(QStringLiteral("targetname"), Qt::CaseInsensitive) == 0;
}

QJsonArray stringArray(const QStringList& values)
{
	QJsonArray array;
	for (const QString& value : values) {
		array.append(value);
	}
	return array;
}

QString severityId(EntityIssueSeverity severity)
{
	switch (severity) {
	case EntityIssueSeverity::Info:
		return QStringLiteral("info");
	case EntityIssueSeverity::Warning:
		return QStringLiteral("warning");
	case EntityIssueSeverity::Error:
		return QStringLiteral("error");
	}
	return QStringLiteral("warning");
}

} // namespace

// ---------------------------------------------------------------------------
// Struct helpers
// ---------------------------------------------------------------------------

bool EntityClassDefinition::keyForName(const QString& key, EntityKeyDefinition* out) const
{
	for (const EntityKeyDefinition& entry : keys) {
		if (entry.key.compare(key, Qt::CaseInsensitive) == 0) {
			if (out) {
				*out = entry;
			}
			return true;
		}
	}
	return false;
}

bool EntityClassDefinition::hasEditorFlag(EntityClassEditorFlag flag) const
{
	return (editorFlags & static_cast<quint32>(flag)) != 0;
}

bool EntityClassDefinition::isSpawnable() const
{
	if (sourceFormat != EntityDefinitionFormat::Doom3EntityDef) {
		return true;
	}
	return !spawnClass.isEmpty() || !spawnFunction.isEmpty();
}

bool IdTech4EntityDefinitionSources::isEmpty() const
{
	return packagePaths.isEmpty() && folderPaths.isEmpty();
}

bool EntityDefinitionCatalogue::isEmpty() const
{
	return classes.isEmpty();
}

bool EntityDefinitionCatalogue::classForName(const QString& className, EntityClassDefinition* out) const
{
	// Loaded catalogues are sorted by name, case first ignored (finalizeCatalogue), so a binary
	// search finds the first match the scan below would; the scan stays for a catalogue a caller
	// assembled by hand in another order.
	const auto found = std::lower_bound(classes.cbegin(), classes.cend(), className, [](const EntityClassDefinition& definition, const QString& name) {
		return QString::compare(definition.className, name, Qt::CaseInsensitive) < 0;
	});
	if (found != classes.cend() && found->className.compare(className, Qt::CaseInsensitive) == 0) {
		if (out) {
			*out = *found;
		}
		return true;
	}
	for (const EntityClassDefinition& definition : classes) {
		if (definition.className.compare(className, Qt::CaseInsensitive) == 0) {
			if (out) {
				*out = definition;
			}
			return true;
		}
	}
	return false;
}

QStringList EntityDefinitionCatalogue::classNames() const
{
	QStringList names;
	names.reserve(classes.size());
	for (const EntityClassDefinition& definition : classes) {
		names.append(definition.className);
	}
	return names;
}

OperationState EntityValidationReport::state() const
{
	return issues.isEmpty() ? OperationState::Completed : OperationState::Warning;
}

// ---------------------------------------------------------------------------
// Ids and display names
// ---------------------------------------------------------------------------

QString entityDefinitionFormatId(EntityDefinitionFormat format)
{
	switch (format) {
	case EntityDefinitionFormat::RadiantDef:
		return QStringLiteral("radiant-def");
	case EntityDefinitionFormat::ValveFgd:
		return QStringLiteral("valve-fgd");
	case EntityDefinitionFormat::Quake3Ent:
		return QStringLiteral("quake3-ent");
	case EntityDefinitionFormat::Doom3EntityDef:
		return QStringLiteral("doom3-entitydef");
	case EntityDefinitionFormat::Unknown:
		break;
	}
	return QStringLiteral("unknown");
}

QString entityDefinitionFormatDisplayName(EntityDefinitionFormat format)
{
	switch (format) {
	case EntityDefinitionFormat::RadiantDef:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "Radiant definitions (.def/.qc)");
	case EntityDefinitionFormat::ValveFgd:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "Forge game data (.fgd)");
	case EntityDefinitionFormat::Quake3Ent:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "Quake III entity list (.ent)");
	case EntityDefinitionFormat::Doom3EntityDef:
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "Doom 3 entityDef (.def)");
	case EntityDefinitionFormat::Unknown:
		break;
	}
	return QCoreApplication::translate("SlopStudioEntityDefinitions", "Unknown");
}

QStringList entityClassEditorFlagIds(quint32 flags)
{
	static const QPair<EntityClassEditorFlag, const char*> names[] = {
		{EntityClassEditorFlag::Light, "light"},
		{EntityClassEditorFlag::Rotatable, "rotatable"},
		{EntityClassEditorFlag::ShowAngle, "show-angle"},
		{EntityClassEditorFlag::Mover, "mover"},
		{EntityClassEditorFlag::Environment, "environment"},
		{EntityClassEditorFlag::CombatNode, "combat-node"},
		{EntityClassEditorFlag::Path, "path"},
		{EntityClassEditorFlag::CameraView, "camera-view"},
		{EntityClassEditorFlag::Worldspawn, "worldspawn"},
		{EntityClassEditorFlag::Speaker, "speaker"},
		{EntityClassEditorFlag::Particle, "particle"},
		{EntityClassEditorFlag::Liquid, "liquid"},
		{EntityClassEditorFlag::Ragdoll, "ragdoll"},
	};
	QStringList ids;
	for (const auto& [flag, id] : names) {
		if ((flags & static_cast<quint32>(flag)) != 0) {
			ids << QString::fromLatin1(id);
		}
	}
	return ids;
}

QString entityClassKindId(EntityClassKind kind)
{
	switch (kind) {
	case EntityClassKind::Point:
		return QStringLiteral("point");
	case EntityClassKind::Brush:
		return QStringLiteral("brush");
	case EntityClassKind::Base:
		return QStringLiteral("base");
	case EntityClassKind::Unknown:
		break;
	}
	return QStringLiteral("unknown");
}

QString entityKeyTypeId(EntityKeyType type)
{
	switch (type) {
	case EntityKeyType::String:
		return QStringLiteral("string");
	case EntityKeyType::Integer:
		return QStringLiteral("integer");
	case EntityKeyType::Real:
		return QStringLiteral("real");
	case EntityKeyType::Choices:
		return QStringLiteral("choices");
	case EntityKeyType::Flags:
		return QStringLiteral("flags");
	case EntityKeyType::TargetSource:
		return QStringLiteral("target_source");
	case EntityKeyType::TargetDestination:
		return QStringLiteral("target_destination");
	case EntityKeyType::Color:
		return QStringLiteral("color");
	case EntityKeyType::Vector:
		return QStringLiteral("vector");
	case EntityKeyType::Angle:
		return QStringLiteral("angle");
	case EntityKeyType::Sound:
		return QStringLiteral("sound");
	case EntityKeyType::Model:
		return QStringLiteral("model");
	case EntityKeyType::Texture:
		return QStringLiteral("texture");
	case EntityKeyType::Boolean:
		return QStringLiteral("boolean");
	}
	return QStringLiteral("string");
}

EntityKeyType entityKeyTypeFromId(const QString& id)
{
	const QString lower = id.trimmed().toLower();
	if (lower == QStringLiteral("integer") || lower == QStringLiteral("int")) {
		return EntityKeyType::Integer;
	}
	if (lower == QStringLiteral("real") || lower == QStringLiteral("float") || lower == QStringLiteral("double")) {
		return EntityKeyType::Real;
	}
	if (lower == QStringLiteral("choices")) {
		return EntityKeyType::Choices;
	}
	if (lower == QStringLiteral("flags")) {
		return EntityKeyType::Flags;
	}
	if (lower == QStringLiteral("target_source") || lower == QStringLiteral("targetname") || lower == QStringLiteral("targetsource")) {
		return EntityKeyType::TargetSource;
	}
	if (lower == QStringLiteral("target_destination") || lower == QStringLiteral("target_name_or_class")
		|| lower == QStringLiteral("targetdestination") || lower == QStringLiteral("target")) {
		return EntityKeyType::TargetDestination;
	}
	if (lower == QStringLiteral("color") || lower == QStringLiteral("color255") || lower == QStringLiteral("color1")) {
		return EntityKeyType::Color;
	}
	if (lower == QStringLiteral("vector") || lower == QStringLiteral("origin") || lower == QStringLiteral("vecline")) {
		return EntityKeyType::Vector;
	}
	if (lower == QStringLiteral("angle") || lower == QStringLiteral("angles") || lower == QStringLiteral("angle_negative_pitch")) {
		return EntityKeyType::Angle;
	}
	if (lower == QStringLiteral("sound") || lower == QStringLiteral("soundscape")) {
		return EntityKeyType::Sound;
	}
	if (lower == QStringLiteral("model") || lower == QStringLiteral("studio") || lower == QStringLiteral("sprite")
		|| lower == QStringLiteral("iconsprite") || lower == QStringLiteral("decal")) {
		return EntityKeyType::Model;
	}
	if (lower == QStringLiteral("texture") || lower == QStringLiteral("material") || lower == QStringLiteral("shader")) {
		return EntityKeyType::Texture;
	}
	if (lower == QStringLiteral("boolean") || lower == QStringLiteral("bool")) {
		return EntityKeyType::Boolean;
	}
	return EntityKeyType::String;
}

// ---------------------------------------------------------------------------
// Detection, parsing and loading
// ---------------------------------------------------------------------------

EntityDefinitionFormat detectEntityDefinitionFormat(const QString& path, const QByteArray& bytes)
{
	// Content wins over the extension: `.def` files in the wild sometimes hold
	// FGD text and vice versa. Whichever marker appears first decides.
	qsizetype fgdAt = -1;
	static const char* const fgdMarkers[] = {"@PointClass", "@BaseClass", "@SolidClass", "@NPCClass", "@include"};
	for (const char* marker : fgdMarkers) {
		const qsizetype at = bytes.indexOf(marker);
		if (at >= 0 && (fgdAt < 0 || at < fgdAt)) {
			fgdAt = at;
		}
	}
	const qsizetype radiantAt = bytes.indexOf("/*QUAKED");
	if (fgdAt >= 0 && (radiantAt < 0 || fgdAt < radiantAt)) {
		return EntityDefinitionFormat::ValveFgd;
	}
	const QString suffix = QFileInfo(path).suffix().toLower();

	// Doom 3 declarations: a declaration keyword outside comments, or in a
	// .def file with no QUAKED block, an untyped `name { "key" ...` body,
	// which def/*.def reads as an entityDef. A QUAKED block that comes first
	// still makes a Radiant file.
	if (fgdAt < 0 && suffix != QStringLiteral("qc") && suffix != QStringLiteral("fgd") && suffix != QStringLiteral("ent")
		&& (suffix == QStringLiteral("def") || bytes.contains("entityDef") || bytes.contains("entitydef"))) {
		int declLine = 0;
		if (idTech4DeclTextLooksLikeDecls(decodeDefinitionText(bytes), &declLine, radiantAt < 0)) {
			const int radiantLine = radiantAt < 0 ? -1 : static_cast<int>(bytes.left(radiantAt).count('\n')) + 1;
			if (radiantLine < 0 || declLine < radiantLine) {
				return EntityDefinitionFormat::Doom3EntityDef;
			}
		}
	}
	if (radiantAt >= 0) {
		return EntityDefinitionFormat::RadiantDef;
	}

	if (suffix == QStringLiteral("fgd")) {
		return EntityDefinitionFormat::ValveFgd;
	}
	if (suffix == QStringLiteral("def") || suffix == QStringLiteral("qc")) {
		return EntityDefinitionFormat::RadiantDef;
	}
	if (suffix == QStringLiteral("ent")) {
		return EntityDefinitionFormat::Quake3Ent;
	}
	if (bytes.contains("\"classname\"")) {
		return EntityDefinitionFormat::Quake3Ent;
	}
	return EntityDefinitionFormat::Unknown;
}

EntityDefinitionCatalogue parseEntityDefinitions(const QString& path, const QByteArray& bytes, EntityDefinitionFormat format)
{
	EntityDefinitionCatalogue catalogue;
	if (bytes.isEmpty()) {
		catalogue.error = QCoreApplication::translate("SlopStudioEntityDefinitions", "The entity definition file is empty.");
		return catalogue;
	}
	if (bytes.size() > kMaxDefinitionFileBytes) {
		catalogue.error = QCoreApplication::translate("SlopStudioEntityDefinitions", "The entity definition file is larger than the %1 byte limit.").arg(kMaxDefinitionFileBytes);
		return catalogue;
	}
	EntityDefinitionFormat resolved = format;
	if (resolved == EntityDefinitionFormat::Unknown) {
		resolved = detectEntityDefinitionFormat(path, bytes);
	}
	if (resolved == EntityDefinitionFormat::Unknown) {
		catalogue.error = QCoreApplication::translate("SlopStudioEntityDefinitions", "The entity definition format could not be recognized.");
		return catalogue;
	}

	QHash<QString, int> index;
	DefinitionLoadContext context;
	const QFileInfo info(path);
	if (!path.isEmpty()) {
		const QString canonical = info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath();
		context.visitedFiles.insert(canonical);
	}
	--context.fileBudget;
	parseFileInto(catalogue, index, path, bytes, resolved, context);
	// Base classes are folded by loadEntityDefinitions, which can see every
	// file: a single file may legitimately inherit from a sibling that has not
	// been read yet, so parsing one file never reports a missing base class.
	// Doom 3 entityDefs resolve the parents this file defines.
	flushDoom3Decls(catalogue, index, context.doom3);
	finalizeCatalogue(catalogue);
	return catalogue;
}

namespace {

// ---------------------------------------------------------------------------
// def/*.def files of packages and folders
//
// Doom 3's file system (neo/framework/FileSystem.cpp, AddGameDirectory and
// ListFiles in id's GPL DOOM-3 source) mounts a game folder's .pk4 packages in
// name order, each later one shadowing the earlier ones, with the loose folder
// above them all; the declaration manager (DeclManager.cpp) lists `def` for
// `.def` without descending into subfolders and reads the surviving files in
// name order.
// ---------------------------------------------------------------------------

bool isDefinitionPackagePath(const QFileInfo& info)
{
	const QString suffix = info.suffix().toLower();
	return suffix == QStringLiteral("pk4") || suffix == QStringLiteral("pk3") || suffix == QStringLiteral("zip");
}

QString normalizedDefEntryPath(const QString& virtualPath)
{
	QString normalized = virtualPath;
	normalized.replace(u'\\', u'/');
	while (normalized.startsWith(u'/')) {
		normalized.remove(0, 1);
	}
	return normalized;
}

// `def/<name>.def`, directly inside def/.
bool isIdTech4DefEntryPath(const QString& normalized)
{
	return normalized.size() > 8 && normalized.startsWith(QStringLiteral("def/"), Qt::CaseInsensitive)
		&& normalized.endsWith(QStringLiteral(".def"), Qt::CaseInsensitive) && normalized.indexOf(u'/', 4) < 0;
}

struct IdTech4DefFile {
	QString relative;
	QString displayPath;
	QString filePath;
	int package = -1;
	qsizetype entry = -1;
	quint64 sizeBytes = 0;
};

struct IdTech4DefCollection {
	std::vector<std::unique_ptr<PackageArchive>> packages;
	// By lower-case relative path; a later source replaces an earlier one.
	QHash<QString, IdTech4DefFile> winners;
};

bool loadCancelled(const EntityDefinitionLoadControl& control)
{
	return control.isCancelled && control.isCancelled();
}

void reportLoadProgress(const EntityDefinitionLoadControl& control, int completed, int total, const QString& item)
{
	if (control.progress) {
		control.progress(completed, total, item);
	}
}

void collectPackageDefFiles(IdTech4DefCollection& collection, const QStringList& packagePaths, EntityDefinitionCatalogue& catalogue,
	const EntityDefinitionLoadControl& control, int& step, int total)
{
	for (const QString& raw : packagePaths) {
		if (loadCancelled(control)) {
			return;
		}
		const QString trimmed = raw.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		if (collection.packages.size() >= static_cast<std::size_t>(kMaxIdTech4Packages)) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 packages.").arg(kMaxIdTech4Packages);
			return;
		}
		const QString path = QFileInfo(trimmed).absoluteFilePath();
		reportLoadProgress(control, step, total, path);
		++step;
		auto archive = std::make_unique<PackageArchive>();
		PackageReadControl readControl;
		readControl.isCancelled = control.isCancelled;
		QString error;
		if (!archive->load(path, &error, readControl)) {
			if (loadCancelled(control)) {
				return;
			}
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Unable to read package %1: %2").arg(QDir::toNativeSeparators(path), error);
			continue;
		}
		const int packageIndex = static_cast<int>(collection.packages.size());
		const QVector<PackageEntry> entries = archive->entries();
		for (qsizetype at = 0; at < entries.size(); ++at) {
			const PackageEntry& entry = entries.at(at);
			if (entry.kind != PackageEntryKind::File) {
				continue;
			}
			const QString relative = normalizedDefEntryPath(entry.virtualPath);
			if (!isIdTech4DefEntryPath(relative)) {
				continue;
			}
			IdTech4DefFile file;
			file.relative = relative;
			file.displayPath = path + u'!' + entry.virtualPath;
			file.package = packageIndex;
			file.entry = at;
			file.sizeBytes = entry.sizeBytes;
			collection.winners.insert(relative.toLower(), file);
		}
		collection.packages.push_back(std::move(archive));
	}
}

void collectFolderDefFiles(IdTech4DefCollection& collection, const QStringList& folderPaths, EntityDefinitionCatalogue& catalogue,
	const EntityDefinitionLoadControl& control, int& step, int total)
{
	for (const QString& raw : folderPaths) {
		if (loadCancelled(control)) {
			return;
		}
		const QString trimmed = raw.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		const QFileInfo info(trimmed);
		reportLoadProgress(control, step, total, info.absoluteFilePath());
		++step;
		if (!info.exists() || !info.isDir()) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Definition path not found: %1").arg(QDir::toNativeSeparators(trimmed));
			continue;
		}
		const QDir folder(info.absoluteFilePath());
		QString defPath;
		for (const QFileInfo& child : folder.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
			if (child.fileName().compare(QStringLiteral("def"), Qt::CaseInsensitive) == 0) {
				defPath = child.absoluteFilePath();
				break;
			}
		}
		if (defPath.isEmpty() && info.fileName().compare(QStringLiteral("def"), Qt::CaseInsensitive) == 0) {
			defPath = info.absoluteFilePath();
		}
		if (defPath.isEmpty()) {
			continue;
		}
		const QFileInfoList children = QDir(defPath).entryInfoList(QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
		int seen = 0;
		for (const QFileInfo& child : children) {
			if (++seen > kMaxDirectoryEntries) {
				catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 files while scanning %2.")
										  .arg(kMaxDirectoryEntries)
										  .arg(QDir::toNativeSeparators(defPath));
				break;
			}
			if (child.suffix().compare(QStringLiteral("def"), Qt::CaseInsensitive) != 0) {
				continue;
			}
			IdTech4DefFile file;
			file.relative = QStringLiteral("def/") + child.fileName();
			file.displayPath = child.absoluteFilePath();
			file.filePath = child.absoluteFilePath();
			file.sizeBytes = static_cast<quint64>(std::max<qint64>(0, child.size()));
			collection.winners.insert(file.relative.toLower(), file);
		}
	}
}

// Reads the surviving files in name order into the load's declarations.
// Returns how many were read.
int readIdTech4DefFiles(IdTech4DefCollection& collection, EntityDefinitionCatalogue& catalogue, DefinitionLoadContext& context,
	const EntityDefinitionLoadControl& control, int& step, int total)
{
	QVector<IdTech4DefFile> files = collection.winners.values();
	std::sort(files.begin(), files.end(), [](const IdTech4DefFile& left, const IdTech4DefFile& right) {
		const int compared = QString::compare(left.relative, right.relative, Qt::CaseInsensitive);
		return compared != 0 ? compared < 0 : left.relative < right.relative;
	});
	int read = 0;
	for (const IdTech4DefFile& file : std::as_const(files)) {
		if (loadCancelled(control)) {
			return read;
		}
		if (read >= kMaxIdTech4DefFiles) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 definition files.").arg(kMaxIdTech4DefFiles);
			break;
		}
		reportLoadProgress(control, step, total, file.displayPath);
		++step;
		if (file.sizeBytes > static_cast<quint64>(kMaxDefinitionFileBytes)) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1 is larger than the %2 byte limit and was skipped.")
									  .arg(QDir::toNativeSeparators(file.displayPath))
									  .arg(kMaxDefinitionFileBytes);
			continue;
		}
		QByteArray bytes;
		QString error;
		bool ok = false;
		if (file.package >= 0) {
			ok = collection.packages.at(static_cast<std::size_t>(file.package))->readEntryAt(file.entry, &bytes, &error, kMaxDefinitionFileBytes);
		} else {
			QFile handle(file.filePath);
			ok = handle.open(QIODevice::ReadOnly);
			if (ok) {
				bytes = handle.read(kMaxDefinitionFileBytes);
			}
		}
		if (!ok) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Unable to read %1.").arg(QDir::toNativeSeparators(file.displayPath));
			continue;
		}
		++read;
		--context.fileBudget;
		catalogue.sourcePaths.append(file.displayPath);
		catalogue.sourceFormats.append(EntityDefinitionFormat::Doom3EntityDef);
		addDoom3Decls(catalogue, context.doom3, file.displayPath, decodeDefinitionText(bytes));
	}
	return read;
}

EntityDefinitionCatalogue cancelledCatalogue()
{
	EntityDefinitionCatalogue catalogue;
	catalogue.cancelled = true;
	catalogue.error = QCoreApplication::translate("SlopStudioEntityDefinitions", "Loading the entity definitions was cancelled.");
	return catalogue;
}

} // namespace

EntityDefinitionCatalogue loadEntityDefinitions(const QStringList& paths, bool recursive)
{
	EntityDefinitionCatalogue catalogue;
	QHash<QString, int> index;
	DefinitionLoadContext context;
	QStringList packagePaths;

	static const QStringList supportedSuffixes = {QStringLiteral("def"), QStringLiteral("fgd"), QStringLiteral("ent"), QStringLiteral("qc")};

	QStringList files;
	bool sawAnyPath = false;
	for (const QString& rawPath : paths) {
		const QString trimmed = rawPath.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		sawAnyPath = true;
		const QFileInfo info(trimmed);
		if (!info.exists()) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Definition path not found: %1").arg(QDir::toNativeSeparators(trimmed));
			continue;
		}
		if (info.isFile() && isDefinitionPackagePath(info)) {
			packagePaths.append(info.absoluteFilePath());
			continue;
		}
		if (info.isFile()) {
			files.append(info.absoluteFilePath());
			continue;
		}
		if (!info.isDir()) {
			continue;
		}
		QStringList found;
		QDirIterator iterator(info.absoluteFilePath(), QDir::Files | QDir::Readable,
			recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
		int seen = 0;
		while (iterator.hasNext()) {
			const QString candidate = iterator.next();
			if (++seen > kMaxDirectoryEntries) {
				catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 files while scanning %2.")
										  .arg(kMaxDirectoryEntries)
										  .arg(QDir::toNativeSeparators(info.absoluteFilePath()));
				break;
			}
			const QFileInfo candidateInfo(candidate);
			if (!supportedSuffixes.contains(candidateInfo.suffix().toLower())) {
				continue;
			}
			found.append(candidateInfo.absoluteFilePath());
		}
		// Directory iteration order is filesystem defined; sorting keeps the
		// merge, the warnings and the duplicate resolution deterministic.
		std::sort(found.begin(), found.end());
		files.append(found);
	}

	if (!sawAnyPath) {
		catalogue.error = QCoreApplication::translate("SlopStudioEntityDefinitions", "No definition path was supplied.");
		return catalogue;
	}

	int loaded = 0;
	int quakeCSources = 0;
	bool quakeCDefinedClasses = false;
	for (const QString& file : files) {
		if (context.fileBudget <= 0) {
			if (!context.budgetWarned) {
				context.budgetWarned = true;
				catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 definition files.").arg(kMaxDefinitionFiles);
			}
			break;
		}
		const QFileInfo info(file);
		const QString canonical = info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath();
		if (context.visitedFiles.contains(canonical)) {
			continue;
		}
		QFile handle(file);
		if (!handle.open(QIODevice::ReadOnly)) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Unable to read %1.").arg(QDir::toNativeSeparators(file));
			continue;
		}
		if (handle.size() > kMaxDefinitionFileBytes) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1 is larger than the %2 byte limit and was skipped.").arg(QDir::toNativeSeparators(file)).arg(kMaxDefinitionFileBytes);
			handle.close();
			continue;
		}
		const QByteArray bytes = handle.read(kMaxDefinitionFileBytes);
		handle.close();
		context.visitedFiles.insert(canonical);
		--context.fileBudget;
		++loaded;
		const bool quakeC = info.suffix().compare(QStringLiteral("qc"), Qt::CaseInsensitive) == 0;
		const qsizetype classesBefore = catalogue.classes.size();
		context.includeStack.push_back(canonical);
		parseFileInto(catalogue, index, file, bytes, EntityDefinitionFormat::Unknown, context);
		context.includeStack.pop_back();
		if (quakeC) {
			++quakeCSources;
			quakeCDefinedClasses = quakeCDefinedClasses || catalogue.classes.size() > classesBefore;
		}
		if (catalogue.classes.size() >= kMaxClasses) {
			catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 entity classes.").arg(kMaxClasses);
			break;
		}
	}
	if (quakeCSources > 0 && !quakeCDefinedClasses) {
		catalogue.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "No /*QUAKED blocks were found in %n QuakeC source(s).", nullptr, quakeCSources);
	}

	// Packages last, so a loose file's entityDef keeps the name it declares
	// first (Doom 3's first declaration wins), as loose files shadow packages.
	if (!packagePaths.isEmpty()) {
		IdTech4DefCollection collection;
		int step = 0;
		const EntityDefinitionLoadControl control;
		collectPackageDefFiles(collection, packagePaths, catalogue, control, step, static_cast<int>(packagePaths.size()));
		loaded += readIdTech4DefFiles(collection, catalogue, context, control, step, step + static_cast<int>(collection.winners.size()));
	}
	flushDoom3Decls(catalogue, index, context.doom3);

	if (loaded == 0 && catalogue.classes.isEmpty()) {
		catalogue.error = QCoreApplication::translate("SlopStudioEntityDefinitions", "No entity definition files were found.");
		return catalogue;
	}

	// Index by name before folding: base classes can live in any loaded file.
	index.clear();
	for (int classIndex = 0; classIndex < catalogue.classes.size(); ++classIndex) {
		index.insert(catalogue.classes.at(classIndex).className.toLower(), classIndex);
	}
	resolveInheritance(catalogue, index);
	finalizeCatalogue(catalogue);
	return catalogue;
}

EntityDefinitionCatalogue loadIdTech4EntityDefinitions(const QStringList& packagePaths, const QStringList& folderPaths, const EntityDefinitionLoadControl& control)
{
	EntityDefinitionCatalogue catalogue;
	if (packagePaths.isEmpty() && folderPaths.isEmpty()) {
		catalogue.error = QCoreApplication::translate("SlopStudioEntityDefinitions", "No definition path was supplied.");
		return catalogue;
	}
	QHash<QString, int> index;
	DefinitionLoadContext context;
	context.fileBudget = kMaxIdTech4DefFiles;
	IdTech4DefCollection collection;
	int step = 0;
	int total = static_cast<int>(packagePaths.size() + folderPaths.size());
	collectPackageDefFiles(collection, packagePaths, catalogue, control, step, total);
	collectFolderDefFiles(collection, folderPaths, catalogue, control, step, total);
	if (loadCancelled(control)) {
		return cancelledCatalogue();
	}
	total = step + static_cast<int>(collection.winners.size());
	const int read = readIdTech4DefFiles(collection, catalogue, context, control, step, total);
	if (loadCancelled(control)) {
		return cancelledCatalogue();
	}
	collection.packages.clear();
	flushDoom3Decls(catalogue, index, context.doom3);
	if (catalogue.classes.isEmpty()) {
		catalogue.error = read == 0 ? QCoreApplication::translate("SlopStudioEntityDefinitions", "No def/*.def files were found in the packages or folders.")
									: QCoreApplication::translate("SlopStudioEntityDefinitions", "The def/*.def files declare no entityDef.");
	}
	index.clear();
	for (int classIndex = 0; classIndex < catalogue.classes.size(); ++classIndex) {
		index.insert(catalogue.classes.at(classIndex).className.toLower(), classIndex);
	}
	resolveInheritance(catalogue, index);
	finalizeCatalogue(catalogue);
	reportLoadProgress(control, total, total, QString());
	return catalogue;
}

IdTech4EntityDefinitionSources idTech4EntityDefinitionSources(const GameInstallationProfile* installation, const QString& projectRootPath)
{
	IdTech4EntityDefinitionSources sources;
	QSet<QString> seen;
	const auto keyFor = [](const QString& path) {
		return QDir::cleanPath(path).toLower();
	};
	const auto addPackage = [&](const QString& path) {
		const QFileInfo info(path);
		if (info.isFile() && !seen.contains(keyFor(info.absoluteFilePath()))) {
			seen.insert(keyFor(info.absoluteFilePath()));
			sources.packagePaths << info.absoluteFilePath();
		}
	};
	// Only a folder with a def/ folder (or the def folder itself) has
	// anything to read, so an empty source list means nothing to load.
	const auto holdsDefFolder = [](const QFileInfo& info) {
		if (info.fileName().compare(QStringLiteral("def"), Qt::CaseInsensitive) == 0) {
			return true;
		}
		const QStringList children = QDir(info.absoluteFilePath()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
		return std::any_of(children.cbegin(), children.cend(), [](const QString& child) {
			return child.compare(QStringLiteral("def"), Qt::CaseInsensitive) == 0;
		});
	};
	const auto addFolder = [&](const QString& path) {
		const QFileInfo info(path);
		if (info.isDir() && holdsDefFolder(info) && !seen.contains(keyFor(info.absoluteFilePath()))) {
			seen.insert(keyFor(info.absoluteFilePath()));
			sources.folderPaths << info.absoluteFilePath();
		}
	};
	// The .pk4 packages directly in a folder, in name order as Doom 3 mounts
	// them.
	const auto folderPackages = [](const QString& folder) {
		QStringList found;
		if (folder.isEmpty() || !QFileInfo(folder).isDir()) {
			return found;
		}
		const QFileInfoList children = QDir(folder).entryInfoList(QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
		for (const QFileInfo& child : children) {
			if (child.suffix().compare(QStringLiteral("pk4"), Qt::CaseInsensitive) == 0) {
				found << child.absoluteFilePath();
			}
		}
		return found;
	};

	if (installation && installation->engineFamily == GameEngineFamily::IdTech4) {
		const QDir root(installation->rootPath);
		QStringList basePackages;
		for (const QString& path : installation->basePackagePaths) {
			if (!path.trimmed().isEmpty()) {
				basePackages << QFileInfo(root.absoluteFilePath(path)).absoluteFilePath();
			}
		}
		// The base game folder: the game's own, else the one the listed base
		// packages sit in.
		QString gameFolder;
		const QString gameDirectory = defaultGameDirectory(*installation);
		if (!gameDirectory.isEmpty() && !installation->rootPath.isEmpty()) {
			gameFolder = QDir::cleanPath(root.absoluteFilePath(gameDirectory));
		} else if (!basePackages.isEmpty()) {
			gameFolder = QFileInfo(basePackages.constFirst()).absolutePath();
		}
		basePackages += folderPackages(gameFolder);
		std::stable_sort(basePackages.begin(), basePackages.end(), [](const QString& left, const QString& right) {
			return QString::compare(QFileInfo(left).fileName(), QFileInfo(right).fileName(), Qt::CaseInsensitive) < 0;
		});
		for (const QString& path : std::as_const(basePackages)) {
			addPackage(path);
		}
		for (const QString& path : installation->modPackagePaths) {
			if (!path.trimmed().isEmpty()) {
				addPackage(root.absoluteFilePath(path));
			}
		}
		addFolder(gameFolder);
	}
	const QString project = projectRootPath.trimmed();
	if (!project.isEmpty() && QFileInfo(project).isDir()) {
		for (const QString& path : folderPackages(project)) {
			addPackage(path);
		}
		addFolder(project);
	}
	return sources;
}

EntityDefinitionCatalogue entityDefinitionsFromIdTech4Decls(const QVector<IdTech4EntityDecl>& decls)
{
	EntityDefinitionCatalogue catalogue;
	QHash<QString, int> index;
	Doom3DeclTable table;
	for (const IdTech4EntityDecl& decl : decls) {
		const QString lower = decl.name.toLower();
		if (decl.name.isEmpty() || table.index.contains(lower)) {
			continue;
		}
		table.index.insert(lower, static_cast<int>(table.decls.size()));
		table.decls.append(decl);
	}
	flushDoom3Decls(catalogue, index, table);
	finalizeCatalogue(catalogue);
	return catalogue;
}

bool entityDefinitionSourceInPackage(const QString& sourcePath, QString* packagePath, QString* entryPath)
{
	// `<package>!<entry>`: the package path ends in a package suffix before
	// the mark, which a plain file path never has.
	static const QStringList suffixes = {QStringLiteral(".pk4!"), QStringLiteral(".pk3!"), QStringLiteral(".zip!")};
	for (const QString& suffix : suffixes) {
		const qsizetype at = sourcePath.indexOf(suffix, 0, Qt::CaseInsensitive);
		if (at < 0) {
			continue;
		}
		const qsizetype mark = at + suffix.size() - 1;
		if (packagePath) {
			*packagePath = sourcePath.left(mark);
		}
		if (entryPath) {
			*entryPath = sourcePath.mid(mark + 1);
		}
		return true;
	}
	return false;
}

QStringList entityDefinitionSearchPaths(const QString& projectRootPath)
{
	static const QStringList relative = {
		QStringLiteral(".slopstudio/definitions"),
		QStringLiteral("definitions"),
		QStringLiteral("defs"),
		QStringLiteral("scripts"),
		QStringLiteral("base/scripts"),
		QStringLiteral("entities"),
	};
	const QString root = projectRootPath.trimmed();
	if (root.isEmpty()) {
		return relative;
	}
	const QDir directory(root);
	QStringList paths;
	for (const QString& entry : relative) {
		const QString candidate = QDir::cleanPath(directory.absoluteFilePath(entry));
		if (!paths.contains(candidate)) {
			paths.append(candidate);
		}
	}
	return paths;
}

// ---------------------------------------------------------------------------
// Map validation
// ---------------------------------------------------------------------------

namespace {

// Keys idEntity reads for every entity (neo/game/Entity.cpp: idEntity::Spawn,
// InitDefaultPhysics, the bind and target lookups, ParseSpawnArgsToRenderEntity
// and ParseSpawnArgsToRefSound), the skill and multiplayer keys
// idGameLocal::InhibitEntitySpawn reads, and the editor and compiler keys
// (editor_, and `_` as q3map2 and dmap use it). They are never reported as
// undeclared on an idTech4 map.
bool isIdTech4UniversalEntityKey(const QString& key)
{
	static const QSet<QString> exact = {
		QStringLiteral("classname"), QStringLiteral("name"), QStringLiteral("origin"), QStringLiteral("rotation"), QStringLiteral("angle"),
		QStringLiteral("model"), QStringLiteral("skin"), QStringLiteral("shader"), QStringLiteral("spawnclass"), QStringLiteral("scriptobject"),
		QStringLiteral("spawnfunc"), QStringLiteral("health"), QStringLiteral("hide"), QStringLiteral("cinematic"), QStringLiteral("neverdormant"),
		QStringLiteral("solidforteam"), QStringLiteral("networksync"), QStringLiteral("noclipmodel"), QStringLiteral("clipmodel"), QStringLiteral("mins"),
		QStringLiteral("maxs"), QStringLiteral("size"), QStringLiteral("cylinder"), QStringLiteral("cone"), QStringLiteral("noshadows"),
		QStringLiteral("noselfshadows"), QStringLiteral("nodynamicinteractions"), QStringLiteral("gui"), QStringLiteral("gui2"), QStringLiteral("gui3"),
		QStringLiteral("gui_noninteractive"), QStringLiteral("bind"), QStringLiteral("bindorientated"), QStringLiteral("bindtojoint"),
		QStringLiteral("bindtobody"), QStringLiteral("bindanim"), QStringLiteral("cameratarget"), QStringLiteral("not_easy"), QStringLiteral("not_medium"),
		QStringLiteral("not_hard"), QStringLiteral("not_multiplayer"), QStringLiteral("call"),
	};
	const QString lower = key.toLower();
	if (exact.contains(lower)) {
		return true;
	}
	static const QStringList prefixes = {
		QStringLiteral("target"), QStringLiteral("guitarget"), QStringLiteral("gui_parm"), QStringLiteral("shaderparm"), QStringLiteral("s_"),
		QStringLiteral("editor_"), QStringLiteral("_"),
	};
	for (const QString& prefix : prefixes) {
		if (lower.startsWith(prefix)) {
			return true;
		}
	}
	return false;
}

// The last value of a key, as idDict keeps it (and as level_idtech4.h reads
// `name`).
QString idTech4PropertyValue(const LevelMapEntity& entity, const QString& key, bool* present = nullptr)
{
	const LevelMapProperty* found = nullptr;
	for (const LevelMapProperty& property : entity.properties) {
		if (property.key.compare(key, Qt::CaseInsensitive) == 0) {
			found = &property;
		}
	}
	if (present) {
		*present = found != nullptr;
	}
	return found ? found->value : QString();
}

void finalizeValidationReport(EntityValidationReport& report, int knownClassCount)
{
	std::sort(report.unknownClassNames.begin(), report.unknownClassNames.end());
	std::sort(report.danglingTargets.begin(), report.danglingTargets.end());
	std::sort(report.unreachableTargetNames.begin(), report.unreachableTargetNames.end());
	std::sort(report.danglingBindTargets.begin(), report.danglingBindTargets.end());
	report.knownClassCount = knownClassCount;
	report.unknownClassCount = static_cast<int>(report.unknownClassNames.size());
	report.issueCount = static_cast<int>(report.issues.size());
	report.warningCount = 0;
	report.errorCount = 0;
	for (const EntityValidationIssue& issue : report.issues) {
		if (issue.severity == EntityIssueSeverity::Warning) {
			++report.warningCount;
		} else if (issue.severity == EntityIssueSeverity::Error) {
			++report.errorCount;
		}
	}
}

// idTech4's rules, from id Software's GPL DOOM-3 source at a9c49da5 (read for
// behaviour): idGameLocal::AddEntityToHash refuses a second entity of one
// name ("Multiple entities named"); idEntity::Spawn names an unnamed entity
// after its spawn class, class and entity number; idEntity::FindTargets stops
// on an entity that targets itself, and idEntity::InitBind on one bound to
// itself; idEntity::SpawnBind leaves a bind to a missing entity unbound;
// dmap's WriteOutputEntity (tools/compilers/dmap/output.cpp) stops on an
// entity with surfaces but no name and names its compiled model after the
// entity, which the game only shows through the entity's `model` key
// (idGameEdit::ParseSpawnArgsToRenderEntity); dmap's CreateMapLight
// (tools/compilers/dmap/map.cpp) stops on a light with no name; a worldspawn
// `forceEntityNames` key makes idMapFile::Parse name every unnamed entity;
// idGameLocal::SpawnEntityDef spawns nothing for a class with neither a
// spawnclass nor a spawnfunc.
EntityValidationReport validateIdTech4LevelMapEntities(const LevelMapDocument& document, const EntityDefinitionCatalogue& catalogue)
{
	EntityValidationReport report;
	report.mapName = document.mapName;
	report.entityCount = static_cast<int>(document.entities.size());

	QHash<QString, int> classIndex;
	for (int index = 0; index < catalogue.classes.size(); ++index) {
		classIndex.insert(catalogue.classes.at(index).className.toLower(), index);
	}
	QSet<int> entitiesWithGeometry;
	for (const LevelMapBrush& brush : document.brushes) {
		entitiesWithGeometry.insert(brush.entityId);
	}
	for (const LevelMapPatch& patch : document.patches) {
		entitiesWithGeometry.insert(patch.entityId);
	}

	bool truncated = false;
	auto addIssue = [&](EntityIssueSeverity severity, const QString& code, const QString& message, int entityId, const QString& className, const QString& key, int line) {
		if (report.issues.size() >= kMaxValidationIssues) {
			if (!truncated) {
				truncated = true;
				report.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 entity issues.").arg(kMaxValidationIssues);
			}
			return;
		}
		EntityValidationIssue issue;
		issue.severity = severity;
		issue.code = code;
		issue.message = message;
		issue.entityId = entityId;
		issue.className = className;
		issue.key = key;
		issue.line = line;
		report.issues.append(issue);
	};
	const auto classNameOf = [](const LevelMapEntity& entity) {
		return idTech4PropertyValue(entity, QStringLiteral("classname")).trimmed();
	};

	// The game looks names up through a case-sensitive hash, so names match
	// exactly; a name that differs only in case is pointed out.
	bool forceNames = false;
	QHash<QString, QVector<int>> entitiesByName;
	QHash<QString, QString> nameByLowerCase;
	QSet<QString> linkedNames;
	for (int entityIndex = 0; entityIndex < document.entities.size(); ++entityIndex) {
		const LevelMapEntity& entity = document.entities.at(entityIndex);
		if (classNameOf(entity).compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
			forceNames = forceNames || idTech4Bool(idTech4PropertyValue(entity, QStringLiteral("forceEntityNames")));
		}
		const QString name = levelMapIdTech4EntityName(entity);
		if (!name.isEmpty()) {
			entitiesByName[name].append(entityIndex);
			if (!nameByLowerCase.contains(name.toLower())) {
				nameByLowerCase.insert(name.toLower(), name);
			}
		}
		for (const LevelMapProperty& property : entity.properties) {
			if (!levelMapIdTech4LinkKind(property.key).isEmpty() && !property.value.isEmpty()) {
				linkedNames.insert(property.value);
			}
		}
	}

	QStringList knownClassNames;
	QSet<QString> knownSeen;
	QSet<QString> unknownSeen;
	for (int entityIndex = 0; entityIndex < document.entities.size(); ++entityIndex) {
		const LevelMapEntity& entity = document.entities.at(entityIndex);
		const QString className = classNameOf(entity);
		const bool world = className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0;
		const int index = className.isEmpty() ? -1 : classIndex.value(className.toLower(), -1);
		const bool ownsGeometry = entitiesWithGeometry.contains(entity.id);

		if (className.isEmpty()) {
			addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-missing-classname"),
				QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 has no classname.").arg(entity.id), entity.id, QString(), QStringLiteral("classname"), entity.startLine);
		} else if (index < 0) {
			if (!catalogue.isEmpty()) {
				if (!unknownSeen.contains(className.toLower())) {
					unknownSeen.insert(className.toLower());
					report.unknownClassNames.append(className);
				}
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-unknown-class"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 uses classname \"%2\", which no loaded definition declares; the game will not spawn it.").arg(entity.id).arg(className),
					entity.id, className, QStringLiteral("classname"), entity.startLine);
			}
		} else if (!knownSeen.contains(className.toLower())) {
			knownSeen.insert(className.toLower());
			knownClassNames.append(className);
		}

		bool light = className.compare(QStringLiteral("light"), Qt::CaseInsensitive) == 0;
		if (index >= 0) {
			const EntityClassDefinition& definition = catalogue.classes.at(index);
			light = light || definition.hasEditorFlag(EntityClassEditorFlag::Light);
			bool ownSpawn = false;
			bool ownFunction = false;
			idTech4PropertyValue(entity, QStringLiteral("spawnclass"), &ownSpawn);
			idTech4PropertyValue(entity, QStringLiteral("spawnfunc"), &ownFunction);
			if (!definition.isSpawnable() && !ownSpawn && !ownFunction) {
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-idtech4-not-spawnable"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 uses \"%2\", which has no spawnclass or spawnfunc, so the game will not spawn it.").arg(entity.id).arg(className),
					entity.id, className, QStringLiteral("classname"), entity.startLine);
			}
			if (definition.kind == EntityClassKind::Point && ownsGeometry) {
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-class-kind-mismatch"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 is a point class (\"%2\") but owns brushes.").arg(entity.id).arg(className),
					entity.id, className, QString(), entity.startLine);
			}
			for (const LevelMapProperty& property : entity.properties) {
				if (property.key.compare(QStringLiteral("classname"), Qt::CaseInsensitive) == 0) {
					continue;
				}
				EntityKeyDefinition definitionKey;
				if (!definition.keyForName(property.key, &definitionKey)) {
					if (!isIdTech4UniversalEntityKey(property.key) && !(world && levelMapIdTech4IsScriptCallKey(property.key, true))) {
						addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-undeclared-key"),
							QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") sets \"%3\", which the class does not declare. Maps legitimately carry extra keys, so this is informational.")
								.arg(entity.id)
								.arg(className, property.key),
							entity.id, className, property.key, property.line);
					}
					continue;
				}
				const QString problem = describeValueProblem(definitionKey, property.value);
				if (!problem.isEmpty()) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-key-value-invalid"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") sets \"%3\" to \"%4\": %5 for type %6.")
							.arg(entity.id)
							.arg(className, property.key, property.value.trimmed(), problem, entityKeyTypeId(definitionKey.type)),
						entity.id, className, property.key, property.line);
				}
			}
			for (const EntityKeyDefinition& definitionKey : definition.keys) {
				if (!definitionKey.required || !idTech4PropertyValue(entity, definitionKey.key).trimmed().isEmpty()) {
					continue;
				}
				addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-required-key-missing"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") is missing required key \"%3\".").arg(entity.id).arg(className, definitionKey.key),
					entity.id, className, definitionKey.key, entity.startLine);
			}
		}

		const QString name = levelMapIdTech4EntityName(entity);
		if (!world) {
			if (name.isEmpty() && !forceNames) {
				if (ownsGeometry) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-idtech4-missing-name"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") owns brushes or patches but has no \"name\"; dmap stops with \"Entity has surfaces, but no name key\".").arg(entity.id).arg(className),
						entity.id, className, QLatin1String(kLevelMapIdTech4NameKey), entity.startLine);
				} else if (light) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-idtech4-missing-name"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Light entity %1 has no \"name\"; dmap stops because every light needs one to name its shadows.").arg(entity.id),
						entity.id, className, QLatin1String(kLevelMapIdTech4NameKey), entity.startLine);
				} else {
					addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-idtech4-missing-name"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") has no \"name\". The game names it after its spawn class, class and entity number, which change as the map changes, so nothing can target or bind to it reliably.").arg(entity.id).arg(className),
						entity.id, className, QLatin1String(kLevelMapIdTech4NameKey), entity.startLine);
				}
			}
			if (!name.isEmpty()) {
				const QVector<int> sameName = entitiesByName.value(name);
				if (sameName.size() > 1 && sameName.constFirst() != entityIndex) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-idtech4-duplicate-name"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 is named \"%2\", like entity %3; Doom 3 stops loading the map with \"Multiple entities named\".")
							.arg(entity.id)
							.arg(name)
							.arg(document.entities.at(sameName.constFirst()).id),
						entity.id, className, QLatin1String(kLevelMapIdTech4NameKey), entity.startLine);
				}
			}
			if (ownsGeometry && !name.isEmpty()) {
				bool hasModel = false;
				const QString model = idTech4PropertyValue(entity, QStringLiteral("model"), &hasModel);
				if (!hasModel || model.trimmed().isEmpty()) {
					addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-idtech4-model-mismatch"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") owns brushes or patches but has no \"model\" key. dmap names their compiled model \"%3\" after the entity, and the game shows only the model \"model\" names, so they would be invisible and not solid; set \"model\" to \"%3\".")
							.arg(entity.id)
							.arg(className, name),
						entity.id, className, QStringLiteral("model"), entity.startLine);
				} else if (model.trimmed().compare(name, Qt::CaseInsensitive) != 0) {
					addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-idtech4-model-mismatch"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") owns brushes or patches, but its \"model\" is \"%3\", not its name \"%4\". dmap names the compiled brushes \"%4\", so the game shows \"%3\" in their place.")
							.arg(entity.id)
							.arg(className, model.trimmed(), name),
						entity.id, className, QStringLiteral("model"), entity.startLine);
				}
			}
		}

		for (const LevelMapProperty& property : entity.properties) {
			const QString kind = levelMapIdTech4LinkKind(property.key);
			const QString value = property.value;
			if (kind.isEmpty() || value.isEmpty()) {
				continue;
			}
			const QString caseOnly = entitiesByName.contains(value) ? QString() : nameByLowerCase.value(value.toLower());
			if (kind == QStringLiteral("target")) {
				if (!name.isEmpty() && value == name) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-idtech4-target-self"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") targets itself with \"%3\"; Doom 3 stops with \"is targeting itself\".").arg(entity.id).arg(name, property.key),
						entity.id, className, property.key, property.line);
				} else if (!entitiesByName.contains(value)) {
					if (!report.danglingTargets.contains(value)) {
						report.danglingTargets.append(value);
					}
					const QString message = caseOnly.isEmpty()
						? QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 targets \"%2\" with \"%3\", but no entity in the map is named that.").arg(entity.id).arg(value, property.key)
						: QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 targets \"%2\" with \"%3\", but only \"%4\" differs from it in case, and the game matches names exactly.").arg(entity.id).arg(value, property.key, caseOnly);
					addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-dangling-target"), message, entity.id, className, property.key, property.line);
				}
			} else if (kind == QStringLiteral("bind")) {
				// idEntity::SpawnBind binds to the world for "worldspawn"; the
				// world entity itself is named "world".
				if (value.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0 || value == QStringLiteral("world")) {
					continue;
				}
				if (!name.isEmpty() && value == name) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-idtech4-bind-self"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") is bound to itself; Doom 3 stops with \"Tried to bind an object to itself\".").arg(entity.id).arg(name),
						entity.id, className, property.key, property.line);
				} else if (!entitiesByName.contains(value)) {
					if (!report.danglingBindTargets.contains(value)) {
						report.danglingBindTargets.append(value);
					}
					const QString message = caseOnly.isEmpty()
						? QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 binds to \"%2\", but no entity in the map is named that, so the game leaves it unbound.").arg(entity.id).arg(value)
						: QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 binds to \"%2\", but only \"%3\" differs from it in case, and the game matches names exactly, so it stays unbound.").arg(entity.id).arg(value, caseOnly);
					addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-idtech4-dangling-bind"), message, entity.id, className, property.key, property.line);
				}
			}
		}
	}

	// Every idTech4 entity has a name, so a name nothing links to is normal;
	// only a target_ entity, which does nothing until something triggers it,
	// is pointed out.
	for (const LevelMapEntity& entity : document.entities) {
		const QString name = levelMapIdTech4EntityName(entity);
		const QString className = classNameOf(entity);
		if (name.isEmpty() || !className.startsWith(QStringLiteral("target_"), Qt::CaseInsensitive) || linkedNames.contains(name)
			|| report.unreachableTargetNames.contains(name)) {
			continue;
		}
		report.unreachableTargetNames.append(name);
		addIssue(EntityIssueSeverity::Info, QStringLiteral("entity-unreachable-targetname"),
			QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") is named \"%3\", but no target or bind key in the map names it; it does nothing until something triggers it, though a script can still use it by name.")
				.arg(entity.id)
				.arg(className, name),
			entity.id, className, QLatin1String(kLevelMapIdTech4NameKey), entity.startLine);
	}

	if (catalogue.isEmpty()) {
		report.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "No entity definitions are loaded, so classnames and keys were not checked.");
	}
	finalizeValidationReport(report, static_cast<int>(knownClassNames.size()));
	return report;
}

} // namespace

EntityValidationReport validateLevelMapEntities(const LevelMapDocument& document, const EntityDefinitionCatalogue& catalogue)
{
	if (levelMapIsIdTech4(document)) {
		return validateIdTech4LevelMapEntities(document, catalogue);
	}
	EntityValidationReport report;
	report.mapName = document.mapName;
	report.entityCount = static_cast<int>(document.entities.size());

	QHash<QString, int> classIndex;
	for (int index = 0; index < catalogue.classes.size(); ++index) {
		classIndex.insert(catalogue.classes.at(index).className.toLower(), index);
	}

	QSet<int> entitiesWithGeometry;
	for (const LevelMapBrush& brush : document.brushes) {
		entitiesWithGeometry.insert(brush.entityId);
	}
	for (const LevelMapPatch& patch : document.patches) {
		entitiesWithGeometry.insert(patch.entityId);
	}

	const bool doomDocument = document.format == LevelMapFormat::DoomWad;
	const bool quakeSkillBits = document.format == LevelMapFormat::QuakeMap;

	bool truncated = false;
	auto addIssue = [&](EntityIssueSeverity severity, const QString& code, const QString& message, int entityId, const QString& className, const QString& key, int line) {
		if (report.issues.size() >= kMaxValidationIssues) {
			if (!truncated) {
				truncated = true;
				report.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "Stopped after %1 entity issues.").arg(kMaxValidationIssues);
			}
			return;
		}
		EntityValidationIssue issue;
		issue.severity = severity;
		issue.code = code;
		issue.message = message;
		issue.entityId = entityId;
		issue.className = className;
		issue.key = key;
		issue.line = line;
		report.issues.append(issue);
	};

	// Pass one: resolve classes and build the target graph.
	QVector<int> resolvedClass(document.entities.size(), -1);
	QSet<QString> providedTargetNames;
	QSet<QString> referencedTargets;
	QStringList knownClassNames;
	QSet<QString> knownSeen;
	QSet<QString> unknownSeen;
	int doomThingsWithoutDefinition = 0;

	for (int entityIndex = 0; entityIndex < document.entities.size(); ++entityIndex) {
		const LevelMapEntity& entity = document.entities.at(entityIndex);
		const int index = classIndex.value(entity.className.toLower(), -1);
		resolvedClass[entityIndex] = index;
		for (const LevelMapProperty& property : entity.properties) {
			const QString value = property.value.trimmed();
			if (value.isEmpty()) {
				continue;
			}
			EntityKeyType type = EntityKeyType::String;
			bool typed = false;
			if (index >= 0) {
				EntityKeyDefinition definitionKey;
				if (catalogue.classes.at(index).keyForName(property.key, &definitionKey)) {
					type = definitionKey.type;
					typed = true;
				}
			}
			if ((typed && type == EntityKeyType::TargetSource) || isFallbackTargetNameKey(property.key)) {
				providedTargetNames.insert(value.toLower());
			}
			if ((typed && type == EntityKeyType::TargetDestination) || isFallbackTargetKey(property.key)) {
				referencedTargets.insert(value.toLower());
			}
		}
	}

	// Pass two: per-entity issues, in document order.
	QVector<QPair<int, QString>> providedInOrder;
	for (int entityIndex = 0; entityIndex < document.entities.size(); ++entityIndex) {
		const LevelMapEntity& entity = document.entities.at(entityIndex);
		const int index = resolvedClass.at(entityIndex);
		const bool doomThing = doomDocument && isDoomThingClassName(entity.className);

		QString className;
		for (const LevelMapProperty& property : entity.properties) {
			if (property.key.compare(QStringLiteral("classname"), Qt::CaseInsensitive) == 0) {
				className = property.value.trimmed();
				break;
			}
		}
		if (doomThing) {
			className = entity.className;
		}
		if (className.isEmpty()) {
			addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-missing-classname"),
				QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 has no classname.").arg(entity.id), entity.id, QString(), QStringLiteral("classname"), entity.startLine);
		} else if (index < 0) {
			if (doomThing) {
				// Doom things are mirrored into entities as `thing:<type>`.
				// A Quake-style catalogue never defines those, and reporting
				// every thing as an unknown class would bury the real issues.
				++doomThingsWithoutDefinition;
			} else if (!catalogue.isEmpty()) {
				if (!unknownSeen.contains(className.toLower())) {
					unknownSeen.insert(className.toLower());
					report.unknownClassNames.append(className);
				}
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-unknown-class"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 uses classname \"%2\", which no loaded definition declares.").arg(entity.id).arg(className),
					entity.id, className, QStringLiteral("classname"), entity.startLine);
			}
		} else if (!knownSeen.contains(className.toLower())) {
			knownSeen.insert(className.toLower());
			knownClassNames.append(className);
		}

		if (index >= 0) {
			const EntityClassDefinition& definition = catalogue.classes.at(index);

			if (!doomDocument && definition.kind == EntityClassKind::Base) {
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-base-class-used"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 uses \"%2\", which is a base class and is never placed in a map.").arg(entity.id).arg(className),
					entity.id, className, QStringLiteral("classname"), entity.startLine);
			} else if (!doomDocument && definition.kind == EntityClassKind::Point && entitiesWithGeometry.contains(entity.id)) {
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-class-kind-mismatch"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 is a point class (\"%2\") but owns brushes.").arg(entity.id).arg(className),
					entity.id, className, QString(), entity.startLine);
			} else if (!doomDocument && definition.kind == EntityClassKind::Brush && !entitiesWithGeometry.contains(entity.id)) {
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-class-kind-mismatch"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 is a brush class (\"%2\") but owns no brushes.").arg(entity.id).arg(className),
					entity.id, className, QString(), entity.startLine);
			}

			for (const LevelMapProperty& property : entity.properties) {
				if (property.key.compare(QStringLiteral("classname"), Qt::CaseInsensitive) == 0) {
					continue;
				}
				EntityKeyDefinition definitionKey;
				const bool declared = definition.keyForName(property.key, &definitionKey);
				if (!declared) {
					// Doom entity properties are mirrors of the binary THINGS
					// record, not authored keys, so they are never reported.
					if (!doomThing && !isUniversalEntityKey(property.key)) {
						addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-undeclared-key"),
							QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") sets \"%3\", which the class does not declare. Maps legitimately carry extra keys, so this is informational.")
								.arg(entity.id)
								.arg(className, property.key),
							entity.id, className, property.key, property.line);
					}
					continue;
				}
				if (property.key.compare(QStringLiteral("spawnflags"), Qt::CaseInsensitive) == 0) {
					continue;
				}
				const QString problem = describeValueProblem(definitionKey, property.value);
				if (!problem.isEmpty()) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-key-value-invalid"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") sets \"%3\" to \"%4\": %5 for type %6.")
							.arg(entity.id)
							.arg(className, property.key, property.value.trimmed(), problem, entityKeyTypeId(definitionKey.type)),
						entity.id, className, property.key, property.line);
				}
			}

			if (!doomThing) {
				for (const EntityKeyDefinition& definitionKey : definition.keys) {
					if (!definitionKey.required) {
						continue;
					}
					bool present = false;
					for (const LevelMapProperty& property : entity.properties) {
						if (property.key.compare(definitionKey.key, Qt::CaseInsensitive) == 0 && !property.value.trimmed().isEmpty()) {
							present = true;
							break;
						}
					}
					if (!present) {
						addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-required-key-missing"),
							QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") is missing required key \"%3\".").arg(entity.id).arg(className, definitionKey.key),
							entity.id, className, definitionKey.key, entity.startLine);
					}
				}
			}

			for (const LevelMapProperty& property : entity.properties) {
				if (property.key.compare(QStringLiteral("spawnflags"), Qt::CaseInsensitive) != 0) {
					continue;
				}
				const QString trimmed = property.value.trimmed();
				if (trimmed.isEmpty()) {
					break;
				}
				qint64 parsed = 0;
				if (!parseIntegerValue(trimmed, &parsed) || parsed < 0 || parsed > 0xFFFFFFFFLL) {
					addIssue(EntityIssueSeverity::Error, QStringLiteral("entity-key-value-invalid"),
						QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") sets \"spawnflags\" to \"%3\", which is not a 32-bit flag value.").arg(entity.id).arg(className, trimmed),
						entity.id, className, QStringLiteral("spawnflags"), property.line);
					break;
				}
				for (int bit = 0; bit < kSpawnflagBitCount; ++bit) {
					if ((parsed & (1LL << bit)) == 0) {
						continue;
					}
					if (quakeSkillBits && bit >= kQuakeSkillFlagFirstBit && bit <= kQuakeSkillFlagLastBit) {
						continue;
					}
					bool declared = false;
					for (const EntitySpawnflagDefinition& flag : definition.spawnflags) {
						if (flag.bit == bit) {
							declared = true;
							break;
						}
					}
					if (!declared) {
						addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-unknown-spawnflag-bit"),
							QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 (\"%2\") sets spawnflag bit %3 (value %4), which the class does not define.")
								.arg(entity.id)
								.arg(className)
								.arg(bit)
								.arg(1LL << bit),
							entity.id, className, QStringLiteral("spawnflags"), property.line);
					}
				}
				break;
			}
		}

		for (const LevelMapProperty& property : entity.properties) {
			const QString value = property.value.trimmed();
			if (value.isEmpty()) {
				continue;
			}
			EntityKeyType type = EntityKeyType::String;
			bool typed = false;
			if (index >= 0) {
				EntityKeyDefinition definitionKey;
				if (catalogue.classes.at(index).keyForName(property.key, &definitionKey)) {
					type = definitionKey.type;
					typed = true;
				}
			}
			const bool isTargetRef = (typed && type == EntityKeyType::TargetDestination) || isFallbackTargetKey(property.key);
			const bool isTargetName = (typed && type == EntityKeyType::TargetSource) || isFallbackTargetNameKey(property.key);
			if (isTargetRef && !providedTargetNames.contains(value.toLower())) {
				if (!report.danglingTargets.contains(value)) {
					report.danglingTargets.append(value);
				}
				addIssue(EntityIssueSeverity::Warning, QStringLiteral("entity-dangling-target"),
					QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 targets \"%2\", but no entity in the map carries that targetname.").arg(entity.id).arg(value),
					entity.id, className, property.key, property.line);
			}
			if (isTargetName) {
				providedInOrder.append(qMakePair(entity.id, value));
			}
		}
	}

	QSet<QString> reportedUnreachable;
	for (const QPair<int, QString>& provided : providedInOrder) {
		const QString lower = provided.second.toLower();
		if (referencedTargets.contains(lower) || reportedUnreachable.contains(lower)) {
			continue;
		}
		reportedUnreachable.insert(lower);
		report.unreachableTargetNames.append(provided.second);
		addIssue(EntityIssueSeverity::Info, QStringLiteral("entity-unreachable-targetname"),
			QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity %1 carries targetname \"%2\", which nothing in the map targets.").arg(provided.first).arg(provided.second),
			provided.first, QString(), QStringLiteral("targetname"), 0);
	}

	if (doomThingsWithoutDefinition > 0) {
		report.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1 Doom thing(s) were not checked: the loaded definitions declare no \"thing:<type>\" classes.")
							   .arg(doomThingsWithoutDefinition);
	}
	if (catalogue.isEmpty()) {
		report.warnings << QCoreApplication::translate("SlopStudioEntityDefinitions", "No entity definitions are loaded, so classnames and keys were not checked.");
	}

	std::sort(report.unknownClassNames.begin(), report.unknownClassNames.end());
	std::sort(report.danglingTargets.begin(), report.danglingTargets.end());
	std::sort(report.unreachableTargetNames.begin(), report.unreachableTargetNames.end());
	report.knownClassCount = static_cast<int>(knownClassNames.size());
	report.unknownClassCount = static_cast<int>(report.unknownClassNames.size());
	report.issueCount = static_cast<int>(report.issues.size());
	for (const EntityValidationIssue& issue : report.issues) {
		if (issue.severity == EntityIssueSeverity::Warning) {
			++report.warningCount;
		} else if (issue.severity == EntityIssueSeverity::Error) {
			++report.errorCount;
		}
	}
	return report;
}

// ---------------------------------------------------------------------------
// Presentation
// ---------------------------------------------------------------------------

QString entityKeyHelpText(const EntityClassDefinition& definition, const QString& key)
{
	EntityKeyDefinition entry;
	if (!definition.keyForName(key, &entry)) {
		return QCoreApplication::translate("SlopStudioEntityDefinitions", "\"%1\" is not declared by %2.").arg(key, definition.className);
	}
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "%1 (%2)").arg(entry.displayName.isEmpty() ? entry.key : entry.displayName, entityKeyTypeId(entry.type));
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Key: %1").arg(entry.key);
	if (entry.required) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Required: yes");
	}
	if (!entry.defaultValue.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Default: %1").arg(entry.defaultValue);
	}
	if (!entry.description.isEmpty()) {
		lines << entry.description;
	}
	if (!entry.choices.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Choices:");
		for (const EntityKeyChoice& choice : entry.choices) {
			lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "  %1 - %2").arg(choice.value, choice.label.isEmpty() ? choice.value : choice.label);
		}
	}
	return lines.join(QStringLiteral("\n"));
}

QStringList entityClassSummaryLines(const EntityClassDefinition& definition)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Class: %1").arg(definition.className);
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Kind: %1").arg(entityClassKindId(definition.kind));
	if (!definition.baseClasses.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Inherits: %1").arg(definition.baseClasses.join(QStringLiteral(", ")));
	}
	if (!definition.description.isEmpty()) {
		lines << definition.description;
	}
	if (definition.hasSize) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Size: %1 %2 %3 to %4 %5 %6")
					 .arg(definition.mins[0])
					 .arg(definition.mins[1])
					 .arg(definition.mins[2])
					 .arg(definition.maxs[0])
					 .arg(definition.maxs[1])
					 .arg(definition.maxs[2]);
	}
	if (definition.hasColor) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Colour: %1 %2 %3").arg(definition.color[0]).arg(definition.color[1]).arg(definition.color[2]);
	}
	if (!definition.modelHint.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Model: %1").arg(definition.modelHint);
	}
	if (!definition.spawnClass.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Spawn class: %1").arg(definition.spawnClass);
	}
	if (!definition.scriptObject.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Script object: %1").arg(definition.scriptObject);
	}
	if (!definition.spawnFunction.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Spawn function: %1").arg(definition.spawnFunction);
	}
	if (!definition.defaultMaterial.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Default material: %1").arg(definition.defaultMaterial);
	}
	if (definition.editorFlags != 0) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Editor: %1").arg(entityClassEditorFlagIds(definition.editorFlags).join(QStringLiteral(", ")));
	}
	if (!definition.sourcePath.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Source: %1:%2").arg(definition.sourcePath).arg(definition.sourceLine);
	}
	if (!definition.keys.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Keys (%1)").arg(definition.keys.size());
		for (const EntityKeyDefinition& key : definition.keys) {
			QString line = QStringLiteral("  %1 (%2)").arg(key.key, entityKeyTypeId(key.type));
			if (key.required) {
				line += QCoreApplication::translate("SlopStudioEntityDefinitions", " [required]");
			}
			if (!key.defaultValue.isEmpty()) {
				line += QCoreApplication::translate("SlopStudioEntityDefinitions", " default=%1").arg(key.defaultValue);
			}
			lines << line;
		}
	}
	if (!definition.spawnflags.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Spawnflags (%1)").arg(definition.spawnflags.size());
		for (const EntitySpawnflagDefinition& flag : definition.spawnflags) {
			lines << QStringLiteral("  %1 = %2 (%3)").arg(flag.name).arg(1LL << flag.bit).arg(flag.bit);
		}
	}
	return lines;
}

QStringList entityValidationLines(const EntityValidationReport& report)
{
	QStringList lines;
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Entity validation: %1").arg(report.mapName.isEmpty() ? QCoreApplication::translate("SlopStudioEntityDefinitions", "(unnamed map)") : report.mapName);
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "State: %1").arg(operationStateDisplayName(report.state()));
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Entities: %1  Known classes: %2  Unknown classes: %3")
				 .arg(report.entityCount)
				 .arg(report.knownClassCount)
				 .arg(report.unknownClassCount);
	lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Issues: %1  Warnings: %2  Errors: %3").arg(report.issueCount).arg(report.warningCount).arg(report.errorCount);

	if (!report.unknownClassNames.isEmpty()) {
		lines << QString();
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Unknown classnames");
		for (const QString& name : report.unknownClassNames) {
			lines << QStringLiteral("  ") + name;
		}
	}
	if (!report.danglingTargets.isEmpty()) {
		lines << QString();
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Targets with no matching targetname");
		for (const QString& name : report.danglingTargets) {
			lines << QStringLiteral("  ") + name;
		}
	}
	if (!report.unreachableTargetNames.isEmpty()) {
		lines << QString();
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Targetnames nothing targets");
		for (const QString& name : report.unreachableTargetNames) {
			lines << QStringLiteral("  ") + name;
		}
	}
	if (!report.danglingBindTargets.isEmpty()) {
		lines << QString();
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Binds with no entity of that name");
		for (const QString& name : report.danglingBindTargets) {
			lines << QStringLiteral("  ") + name;
		}
	}
	if (!report.issues.isEmpty()) {
		lines << QString();
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Issues");
		for (const EntityValidationIssue& issue : report.issues) {
			lines << QStringLiteral("  [%1] %2").arg(issue.code, issue.message);
		}
	}
	if (!report.warnings.isEmpty()) {
		lines << QString();
		lines << QCoreApplication::translate("SlopStudioEntityDefinitions", "Warnings");
		for (const QString& warning : report.warnings) {
			lines << QStringLiteral("  ") + warning;
		}
	}
	return lines;
}

QString entityValidationText(const EntityValidationReport& report)
{
	return entityValidationLines(report).join(QStringLiteral("\n"));
}

QJsonObject entityDefinitionCatalogueJson(const EntityDefinitionCatalogue& catalogue)
{
	QJsonObject object;
	object.insert(QStringLiteral("sources"), stringArray(catalogue.sourcePaths));

	QJsonArray formats;
	for (const EntityDefinitionFormat format : catalogue.sourceFormats) {
		formats.append(entityDefinitionFormatId(format));
	}
	object.insert(QStringLiteral("formats"), formats);

	QJsonObject totals;
	totals.insert(QStringLiteral("classes"), static_cast<int>(catalogue.classes.size()));
	totals.insert(QStringLiteral("point"), catalogue.pointClassCount);
	totals.insert(QStringLiteral("brush"), catalogue.brushClassCount);
	totals.insert(QStringLiteral("base"), catalogue.baseClassCount);
	object.insert(QStringLiteral("totals"), totals);

	QJsonArray classes;
	for (const EntityClassDefinition& definition : catalogue.classes) {
		QJsonObject entry;
		entry.insert(QStringLiteral("className"), definition.className);
		entry.insert(QStringLiteral("kind"), entityClassKindId(definition.kind));
		entry.insert(QStringLiteral("description"), definition.description);
		entry.insert(QStringLiteral("baseClasses"), stringArray(definition.baseClasses));
		entry.insert(QStringLiteral("source"), definition.sourcePath);
		entry.insert(QStringLiteral("line"), definition.sourceLine);
		entry.insert(QStringLiteral("hasSize"), definition.hasSize);
		if (definition.hasSize) {
			QJsonArray mins;
			QJsonArray maxs;
			for (int axis = 0; axis < 3; ++axis) {
				mins.append(definition.mins[axis]);
				maxs.append(definition.maxs[axis]);
			}
			entry.insert(QStringLiteral("mins"), mins);
			entry.insert(QStringLiteral("maxs"), maxs);
		}
		if (definition.hasColor) {
			QJsonArray color;
			for (int axis = 0; axis < 3; ++axis) {
				color.append(definition.color[axis]);
			}
			entry.insert(QStringLiteral("color"), color);
		}
		if (!definition.modelHint.isEmpty()) {
			entry.insert(QStringLiteral("model"), definition.modelHint);
		}
		entry.insert(QStringLiteral("format"), entityDefinitionFormatId(definition.sourceFormat));
		if (definition.sourceFormat == EntityDefinitionFormat::Doom3EntityDef) {
			entry.insert(QStringLiteral("spawnClass"), definition.spawnClass);
			entry.insert(QStringLiteral("scriptObject"), definition.scriptObject);
			entry.insert(QStringLiteral("spawnFunction"), definition.spawnFunction);
			entry.insert(QStringLiteral("defaultMaterial"), definition.defaultMaterial);
			entry.insert(QStringLiteral("editorFlags"), stringArray(entityClassEditorFlagIds(definition.editorFlags)));
		}

		QJsonArray keys;
		for (const EntityKeyDefinition& key : definition.keys) {
			QJsonObject keyObject;
			keyObject.insert(QStringLiteral("key"), key.key);
			keyObject.insert(QStringLiteral("type"), entityKeyTypeId(key.type));
			keyObject.insert(QStringLiteral("typeId"), key.typeId);
			keyObject.insert(QStringLiteral("displayName"), key.displayName);
			keyObject.insert(QStringLiteral("description"), key.description);
			keyObject.insert(QStringLiteral("default"), key.defaultValue);
			keyObject.insert(QStringLiteral("required"), key.required);
			QJsonArray choices;
			for (const EntityKeyChoice& choice : key.choices) {
				QJsonObject choiceObject;
				choiceObject.insert(QStringLiteral("value"), choice.value);
				choiceObject.insert(QStringLiteral("label"), choice.label);
				choices.append(choiceObject);
			}
			keyObject.insert(QStringLiteral("choices"), choices);
			keys.append(keyObject);
		}
		entry.insert(QStringLiteral("keys"), keys);

		QJsonArray flags;
		for (const EntitySpawnflagDefinition& flag : definition.spawnflags) {
			QJsonObject flagObject;
			flagObject.insert(QStringLiteral("bit"), flag.bit);
			flagObject.insert(QStringLiteral("value"), static_cast<double>(1LL << flag.bit));
			flagObject.insert(QStringLiteral("name"), flag.name);
			flagObject.insert(QStringLiteral("description"), flag.description);
			flagObject.insert(QStringLiteral("defaultOn"), flag.defaultOn);
			flags.append(flagObject);
		}
		entry.insert(QStringLiteral("spawnflags"), flags);
		classes.append(entry);
	}
	object.insert(QStringLiteral("classes"), classes);
	object.insert(QStringLiteral("warnings"), stringArray(catalogue.warnings));
	object.insert(QStringLiteral("error"), catalogue.error);
	return object;
}

QJsonObject entityValidationReportJson(const EntityValidationReport& report)
{
	QJsonObject object;
	object.insert(QStringLiteral("map"), report.mapName);
	object.insert(QStringLiteral("state"), operationStateId(report.state()));

	QJsonObject totals;
	totals.insert(QStringLiteral("entities"), report.entityCount);
	totals.insert(QStringLiteral("knownClasses"), report.knownClassCount);
	totals.insert(QStringLiteral("unknownClasses"), report.unknownClassCount);
	totals.insert(QStringLiteral("issues"), report.issueCount);
	totals.insert(QStringLiteral("warnings"), report.warningCount);
	totals.insert(QStringLiteral("errors"), report.errorCount);
	object.insert(QStringLiteral("totals"), totals);

	object.insert(QStringLiteral("unknownClassNames"), stringArray(report.unknownClassNames));
	object.insert(QStringLiteral("danglingTargets"), stringArray(report.danglingTargets));
	object.insert(QStringLiteral("unreachableTargetNames"), stringArray(report.unreachableTargetNames));
	object.insert(QStringLiteral("danglingBindTargets"), stringArray(report.danglingBindTargets));

	QJsonArray issues;
	for (const EntityValidationIssue& issue : report.issues) {
		QJsonObject entry;
		entry.insert(QStringLiteral("severity"), severityId(issue.severity));
		entry.insert(QStringLiteral("code"), issue.code);
		entry.insert(QStringLiteral("message"), issue.message);
		entry.insert(QStringLiteral("entityId"), issue.entityId);
		entry.insert(QStringLiteral("className"), issue.className);
		entry.insert(QStringLiteral("key"), issue.key);
		entry.insert(QStringLiteral("line"), issue.line);
		issues.append(entry);
	}
	object.insert(QStringLiteral("issues"), issues);
	object.insert(QStringLiteral("warnings"), stringArray(report.warnings));
	return object;
}

} // namespace slopstudio
