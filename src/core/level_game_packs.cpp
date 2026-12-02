#include "core/level_game_packs.h"
#include "core/level_game_packs_p.h"

#include "core/entity_builtin_catalogue.h"
#include "core/entity_builtin_idtech4.h"
#include "core/level_document.h"
#include "core/level_idtech4.h"
#include "core/level_map_inspector.h"
#include "core/level_udmf.h"
#include "core/project_manifest.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

constexpr qint64 kMaxCustomPackFileBytes = 8ll * 1024ll * 1024ll;
constexpr int kMaxCustomPackFiles = 256;

QString normalizePackId(const QString& id)
{
	QString out = id.trimmed().toLower();
	out.replace(QLatin1Char('_'), QLatin1Char('-'));
	out.replace(QLatin1Char(' '), QLatin1Char('-'));
	while (out.contains(QStringLiteral("--"))) {
		out.replace(QStringLiteral("--"), QStringLiteral("-"));
	}
	return out;
}

QString translatePack(const char* text)
{
	if (!text || !text[0]) {
		return {};
	}
	return QCoreApplication::translate("SlopStudioGamePacks", text);
}

int toColorChannel(float value)
{
	return std::clamp(static_cast<int>(std::lround(value * 255.0f)), 0, 255);
}

void recountCatalogue(EntityDefinitionCatalogue* catalogue)
{
	if (!catalogue) {
		return;
	}
	std::sort(catalogue->classes.begin(), catalogue->classes.end(),
		[](const EntityClassDefinition& left, const EntityClassDefinition& right) {
			return QString::compare(left.className, right.className, Qt::CaseInsensitive) < 0;
		});
	catalogue->pointClassCount = 0;
	catalogue->brushClassCount = 0;
	catalogue->baseClassCount = 0;
	for (const EntityClassDefinition& def : std::as_const(catalogue->classes)) {
		if (def.kind == EntityClassKind::Point) {
			++catalogue->pointClassCount;
		} else if (def.kind == EntityClassKind::Brush) {
			++catalogue->brushClassCount;
		} else if (def.kind == EntityClassKind::Base) {
			++catalogue->baseClassCount;
		}
	}
}

void mergeExternalCatalogue(EntityDefinitionCatalogue* into, const EntityDefinitionCatalogue& from)
{
	if (!into || from.isEmpty()) {
		return;
	}
	QHash<QString, qsizetype> indexByName;
	indexByName.reserve(into->classes.size());
	for (qsizetype i = 0; i < into->classes.size(); ++i) {
		indexByName.insert(into->classes.at(i).className.toLower(), i);
	}
	for (const EntityClassDefinition& incoming : from.classes) {
		const QString key = incoming.className.toLower();
		const auto found = indexByName.constFind(key);
		if (found == indexByName.cend()) {
			indexByName.insert(key, into->classes.size());
			into->classes.push_back(incoming);
		} else {
			into->classes[found.value()] = incoming;
		}
	}
	for (const QString& source : from.sourcePaths) {
		if (!into->sourcePaths.contains(source)) {
			into->sourcePaths.push_back(source);
		}
	}
	for (const EntityDefinitionFormat fmt : from.sourceFormats) {
		if (!into->sourceFormats.contains(fmt)) {
			into->sourceFormats.push_back(fmt);
		}
	}
	into->warnings += from.warnings;
	recountCatalogue(into);
}

void applyRowList(EntityClassDefinition* current, std::span<const detail::PackEntityRow> rows, bool overwriteDefaults,
	qsizetype* activeKeyIndex = nullptr)
{
	if (!current) {
		return;
	}
	qsizetype localKeyIndex = activeKeyIndex ? *activeKeyIndex : (current->keys.isEmpty() ? -1 : current->keys.size() - 1);
	for (const detail::PackEntityRow& row : rows) {
		switch (row.kind) {
		case detail::PackEntityRowKind::Shared:
			if (row.rows && row.rowCount > 0) {
				applyRowList(current, std::span<const detail::PackEntityRow>(row.rows, row.rowCount), overwriteDefaults, &localKeyIndex);
			}
			break;
		case detail::PackEntityRowKind::Key: {
			const QString keyName = QString::fromLatin1(row.name);
			auto existing = std::find_if(current->keys.begin(), current->keys.end(),
				[&keyName](const EntityKeyDefinition& item) { return item.key.compare(keyName, Qt::CaseInsensitive) == 0; });
			if (existing != current->keys.end()) {
				localKeyIndex = static_cast<qsizetype>(std::distance(current->keys.begin(), existing));
				if (overwriteDefaults) {
					existing->type = row.type;
					existing->typeId = entityKeyTypeId(row.type);
					if (row.value && row.value[0]) {
						existing->defaultValue = QString::fromLatin1(row.value);
					}
					if (row.text && row.text[0]) {
						existing->description = translatePack(row.text);
					}
					existing->required = row.required;
				}
				break;
			}
			EntityKeyDefinition keyDef;
			keyDef.key = keyName;
			keyDef.type = row.type;
			keyDef.typeId = entityKeyTypeId(row.type);
			keyDef.displayName = keyName;
			keyDef.defaultValue = QString::fromLatin1(row.value);
			keyDef.description = translatePack(row.text);
			keyDef.required = row.required;
			localKeyIndex = current->keys.size();
			current->keys.push_back(std::move(keyDef));
			break;
		}
		case detail::PackEntityRowKind::Choice: {
			const qsizetype targetKeyIdx = (localKeyIndex >= 0 && localKeyIndex < current->keys.size())
				? localKeyIndex
				: (current->keys.isEmpty() ? -1 : current->keys.size() - 1);
			if (targetKeyIdx >= 0) {
				EntityKeyDefinition& targetKey = current->keys[targetKeyIdx];
				const QString val = QString::fromLatin1(row.name);
				auto foundChoice = std::find_if(targetKey.choices.begin(), targetKey.choices.end(),
					[&val](const EntityKeyChoice& choice) { return choice.value == val; });
				if (foundChoice == targetKey.choices.end()) {
					targetKey.choices.push_back({val, translatePack(row.text)});
				} else if (overwriteDefaults && row.text && row.text[0]) {
					foundChoice->label = translatePack(row.text);
				}
			}
			break;
		}
		case detail::PackEntityRowKind::Default: {
			const QString keyName = QString::fromLatin1(row.name);
			for (qsizetype i = 0; i < current->keys.size(); ++i) {
				if (current->keys[i].key.compare(keyName, Qt::CaseInsensitive) == 0) {
					current->keys[i].defaultValue = QString::fromLatin1(row.value);
					localKeyIndex = i;
					break;
				}
			}
			break;
		}
		case detail::PackEntityRowKind::Flag: {
			auto existing = std::find_if(current->spawnflags.begin(), current->spawnflags.end(),
				[bit = row.bit](const EntitySpawnflagDefinition& item) { return item.bit == bit; });
			if (existing != current->spawnflags.end()) {
				if (overwriteDefaults) {
					existing->name = QString::fromLatin1(row.name);
					existing->description = translatePack(row.text);
				}
				break;
			}
			EntitySpawnflagDefinition flagDef;
			flagDef.bit = row.bit;
			flagDef.name = QString::fromLatin1(row.name);
			flagDef.description = translatePack(row.text);
			current->spawnflags.push_back(std::move(flagDef));
			std::sort(current->spawnflags.begin(), current->spawnflags.end(),
				[](const EntitySpawnflagDefinition& left, const EntitySpawnflagDefinition& right) { return left.bit < right.bit; });
			break;
		}
		case detail::PackEntityRowKind::SpawnClass:
			if (row.name && row.name[0]) {
				current->spawnClass = QString::fromLatin1(row.name);
			}
			if (row.value && row.value[0]) {
				current->defaultMaterial = QString::fromLatin1(row.value);
			}
			break;
		case detail::PackEntityRowKind::ScriptObject:
			if (row.name && row.name[0]) {
				current->scriptObject = QString::fromLatin1(row.name);
			}
			break;
		case detail::PackEntityRowKind::EditorFlags:
			current->editorFlags |= static_cast<quint32>(row.bit);
			break;
		case detail::PackEntityRowKind::Class:
		case detail::PackEntityRowKind::Extend:
		case detail::PackEntityRowKind::ExtendPrefix:
			break;
		}
	}
	if (activeKeyIndex) {
		*activeKeyIndex = localKeyIndex;
	}
}

void mergeMaterialFlags(QVector<MaterialFlagDescriptor>* into, const QVector<MaterialFlagDescriptor>& extra)
{
	if (!into || extra.isEmpty()) {
		return;
	}
	for (const MaterialFlagDescriptor& incoming : extra) {
		auto existing = std::find_if(into->begin(), into->end(),
			[&incoming](const MaterialFlagDescriptor& item) { return item.bit == incoming.bit; });
		if (existing != into->end()) {
			*existing = incoming;
		} else {
			into->push_back(incoming);
		}
	}
	std::sort(into->begin(), into->end(),
		[](const MaterialFlagDescriptor& left, const MaterialFlagDescriptor& right) { return left.bit < right.bit; });
}

void mergeDoomFlags(QVector<LevelPackFlagBit>* into, const QVector<LevelPackFlagBit>& extra)
{
	if (!into || extra.isEmpty()) {
		return;
	}
	for (const LevelPackFlagBit& incoming : extra) {
		auto existing = std::find_if(into->begin(), into->end(),
			[&incoming](const LevelPackFlagBit& item) { return item.mask == incoming.mask; });
		if (existing != into->end()) {
			*existing = incoming;
		} else {
			into->push_back(incoming);
		}
	}
	std::sort(into->begin(), into->end(),
		[](const LevelPackFlagBit& left, const LevelPackFlagBit& right) { return left.mask < right.mask; });
}

void mergeDoomThings(QVector<LevelPackDoomThing>* into, const QVector<LevelPackDoomThing>& extra)
{
	if (!into || extra.isEmpty()) {
		return;
	}
	QHash<int, qsizetype> byType;
	byType.reserve(into->size());
	for (qsizetype i = 0; i < into->size(); ++i) {
		byType.insert(into->at(i).type, i);
	}
	for (const LevelPackDoomThing& incoming : extra) {
		const auto found = byType.constFind(incoming.type);
		if (found != byType.cend()) {
			(*into)[found.value()] = incoming;
		} else {
			byType.insert(incoming.type, into->size());
			into->push_back(incoming);
		}
	}
}

void mergeDoomSpecials(QVector<LevelPackDoomSpecial>* into, const QVector<LevelPackDoomSpecial>& extra)
{
	if (!into || extra.isEmpty()) {
		return;
	}
	QHash<int, qsizetype> byNumber;
	byNumber.reserve(into->size());
	for (qsizetype i = 0; i < into->size(); ++i) {
		byNumber.insert(into->at(i).number, i);
	}
	for (const LevelPackDoomSpecial& incoming : extra) {
		const auto found = byNumber.constFind(incoming.number);
		if (found != byNumber.cend()) {
			(*into)[found.value()] = incoming;
		} else {
			byNumber.insert(incoming.number, into->size());
			into->push_back(incoming);
		}
	}
	std::sort(into->begin(), into->end(),
		[](const LevelPackDoomSpecial& left, const LevelPackDoomSpecial& right) { return left.number < right.number; });
}

QString firstMapHeaderPackId(const LevelMapDocument& document)
{
	const QString& text = document.originalText;
	if (text.isEmpty()) {
		return {};
	}
	// Check the first few comment lines for "// SlopStudio pack: <id>" or
	// TrenchBroom's "// Game: <name>".
	qsizetype offset = 0;
	if (text.startsWith(QChar(0xFEFF))) {
		offset = 1;
	}
	for (int lineCount = 0; lineCount < 6 && offset < text.size(); ++lineCount) {
		const qsizetype nl = text.indexOf(QLatin1Char('\n'), offset);
		const QString line = text.mid(offset, nl < 0 ? text.size() - offset : nl - offset).trimmed();
		offset = nl < 0 ? text.size() : nl + 1;
		if (line.isEmpty() || line.startsWith(QStringLiteral("Version "), Qt::CaseInsensitive)) {
			continue;
		}
		if (!line.startsWith(QStringLiteral("//"))) {
			break;
		}
		const QString body = line.mid(2).trimmed();
		if (body.startsWith(QStringLiteral("SlopStudio pack:"), Qt::CaseInsensitive)) {
			return normalizePackId(body.mid(16));
		}
		if (body.startsWith(QStringLiteral("Game:"), Qt::CaseInsensitive)) {
			const QString game = body.mid(5).trimmed().toLower();
			if (game == QStringLiteral("quake") || game.startsWith(QStringLiteral("quake "))) {
				if (game.contains(QStringLiteral("quake 2")) || game.contains(QStringLiteral("quake ii"))) {
					return QStringLiteral("quake2");
				}
				if (game.contains(QStringLiteral("quake 3")) || game.contains(QStringLiteral("quake iii"))) {
					return QStringLiteral("quake3");
				}
				if (game.contains(QStringLiteral("quake 4"))) {
					return QStringLiteral("quake4");
				}
				return QStringLiteral("quake");
			}
			if (game.contains(QStringLiteral("hexen 2")) || game.contains(QStringLiteral("hexen ii"))) {
				return QStringLiteral("hexen2");
			}
			if (game.contains(QStringLiteral("half-life")) || game.contains(QStringLiteral("halflife")) || game == QStringLiteral("hl")) {
				return QStringLiteral("halflife");
			}
			if (game.contains(QStringLiteral("heretic 2")) || game.contains(QStringLiteral("heretic ii"))) {
				return QStringLiteral("heretic2");
			}
			if (game == QStringLiteral("sin")) {
				return QStringLiteral("sin");
			}
			if (game.contains(QStringLiteral("kingpin"))) {
				return QStringLiteral("kingpin");
			}
			if (game.contains(QStringLiteral("daikatana"))) {
				return QStringLiteral("daikatana");
			}
			if (game.contains(QStringLiteral("soldier of fortune 2")) || game.contains(QStringLiteral("sof2"))) {
				return QStringLiteral("sof2");
			}
			if (game.contains(QStringLiteral("soldier of fortune"))) {
				return QStringLiteral("sof");
			}
			if (game.contains(QStringLiteral("wolfenstein")) && game.contains(QStringLiteral("enemy territory"))) {
				return QStringLiteral("wolfet");
			}
			if (game.contains(QStringLiteral("return to castle")) || game == QStringLiteral("rtcw")) {
				return QStringLiteral("rtcw");
			}
			if (game.contains(QStringLiteral("jedi academy")) || game == QStringLiteral("ja")) {
				return QStringLiteral("ja");
			}
			if (game.contains(QStringLiteral("jedi outcast")) || game.contains(QStringLiteral("jedi knight ii")) || game == QStringLiteral("jk2")) {
				return QStringLiteral("jk2");
			}
			if (game.contains(QStringLiteral("elite force 2")) || game.contains(QStringLiteral("elite force ii")) || game == QStringLiteral("ef2")) {
				return QStringLiteral("ef2");
			}
			if (game.contains(QStringLiteral("elite force")) || game == QStringLiteral("stvef")) {
				return QStringLiteral("stvef");
			}
			if (game.contains(QStringLiteral("call of duty")) || game == QStringLiteral("cod") || game == QStringLiteral("cod1")) {
				return QStringLiteral("cod1");
			}
			if (game.contains(QStringLiteral("alice"))) {
				return QStringLiteral("alice");
			}
			if (game.contains(QStringLiteral("fakk")) || game.contains(QStringLiteral("heavy metal"))) {
				return QStringLiteral("fakk2");
			}
			if (game.contains(QStringLiteral("tremulous")) || game.contains(QStringLiteral("unvanquished"))) {
				return QStringLiteral("tremulous");
			}
			if (game.contains(QStringLiteral("medal of honor")) || game == QStringLiteral("mohaa")) {
				return QStringLiteral("mohaa");
			}
			if (game.contains(QStringLiteral("openarena"))) {
				return QStringLiteral("openarena");
			}
			if (game.contains(QStringLiteral("xonotic")) || game.contains(QStringLiteral("nexuiz"))) {
				return QStringLiteral("xonotic");
			}
			if (game.contains(QStringLiteral("wolfenstein")) && game.contains(QStringLiteral("2009"))) {
				return QStringLiteral("wolf2009");
			}
			if (game.contains(QStringLiteral("dark mod")) || game == QStringLiteral("darkmod") || game == QStringLiteral("tdm")) {
				return QStringLiteral("darkmod");
			}
			if (game.contains(QStringLiteral("quake wars")) || game == QStringLiteral("etqw")) {
				return QStringLiteral("etqw");
			}
			if (game.contains(QStringLiteral("prey"))) {
				return QStringLiteral("prey");
			}
			if (game.contains(QStringLiteral("doom 64")) || game == QStringLiteral("doom64")) {
				return QStringLiteral("doom64");
			}
			if (game.contains(QStringLiteral("doom 3")) || game == QStringLiteral("doom3")) {
				return QStringLiteral("doom3");
			}
		}
	}
	return {};
}

QSet<QString> mapEntityClassSet(const LevelMapDocument& document)
{
	QSet<QString> classes;
	for (const LevelMapEntity& entity : document.entities) {
		classes.insert(entity.className.trimmed().toLower());
	}
	return classes;
}

bool hasAnyClass(const QSet<QString>& set, std::initializer_list<const char*> names)
{
	for (const char* name : names) {
		if (set.contains(QString::fromLatin1(name))) {
			return true;
		}
	}
	return false;
}

bool hasAnyClassPrefix(const QSet<QString>& set, std::initializer_list<const char*> prefixes)
{
	for (const QString& cls : set) {
		for (const char* prefix : prefixes) {
			if (cls.startsWith(QLatin1String(prefix))) {
				return true;
			}
		}
	}
	return false;
}

QSet<int> mapDoomThingSet(const LevelMapDocument& document)
{
	QSet<int> things;
	for (const LevelMapDoomThing& thing : document.doomThings) {
		things.insert(thing.type);
	}
	return things;
}

bool hasAnyThing(const QSet<int>& set, std::initializer_list<int> types)
{
	for (int type : types) {
		if (set.contains(type)) {
			return true;
		}
	}
	return false;
}

bool mapHasPropertyKey(const LevelMapDocument& document, std::initializer_list<const char*> keys)
{
	for (const LevelMapEntity& entity : document.entities) {
		for (const LevelMapProperty& prop : entity.properties) {
			for (const char* target : keys) {
				if (prop.key.compare(QLatin1String(target), Qt::CaseInsensitive) == 0) {
					return true;
				}
			}
		}
	}
	return false;
}

bool isNumericLiteral(const QString& text)
{
	bool ok = false;
	text.trimmed().toDouble(&ok);
	return ok;
}

QString idTech4EditorKeyPrefix(EntityKeyType type)
{
	switch (type) {
	case EntityKeyType::Integer:
	case EntityKeyType::Flags:
		return QStringLiteral("editor_int");
	case EntityKeyType::Real:
	case EntityKeyType::Angle:
		return QStringLiteral("editor_float");
	case EntityKeyType::Boolean:
		return QStringLiteral("editor_bool");
	case EntityKeyType::Color:
		return QStringLiteral("editor_color");
	case EntityKeyType::Texture:
		return QStringLiteral("editor_mat");
	case EntityKeyType::Model:
		return QStringLiteral("editor_model");
	case EntityKeyType::Sound:
		return QStringLiteral("editor_snd");
	case EntityKeyType::String:
	case EntityKeyType::Choices:
	case EntityKeyType::TargetSource:
	case EntityKeyType::TargetDestination:
	case EntityKeyType::Vector:
		break;
	}
	return QStringLiteral("editor_var");
}

QString fgdEscaped(QString text)
{
	text.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
	text.replace(QLatin1Char('"'), QStringLiteral("\\\""));
	text.replace(QLatin1Char('\n'), QStringLiteral(" "));
	text.replace(QLatin1Char('\r'), QString());
	return text;
}

QString fgdKeyType(EntityKeyType type)
{
	switch (type) {
	case EntityKeyType::Integer:
	case EntityKeyType::Boolean:
		return QStringLiteral("integer");
	case EntityKeyType::Real:
		return QStringLiteral("float");
	case EntityKeyType::Choices:
		return QStringLiteral("choices");
	case EntityKeyType::Flags:
		return QStringLiteral("flags");
	case EntityKeyType::TargetSource:
		return QStringLiteral("target_source");
	case EntityKeyType::TargetDestination:
		return QStringLiteral("target_destination");
	case EntityKeyType::Color:
		return QStringLiteral("color255");
	case EntityKeyType::Sound:
		return QStringLiteral("sound");
	case EntityKeyType::Model:
		return QStringLiteral("studio");
	case EntityKeyType::Texture:
		return QStringLiteral("material");
	case EntityKeyType::String:
	case EntityKeyType::Vector:
	case EntityKeyType::Angle:
		break;
	}
	return QStringLiteral("string");
}

QString packIdForGameKey(const QString& gameKey)
{
	const QString key = normalizePackId(gameKey);
	if (key.isEmpty() || key == QStringLiteral("custom")) {
		return {};
	}
	if (key == QStringLiteral("doom")) {
		return QStringLiteral("doom2");
	}
	if (key == QStringLiteral("heretic-hexen")) {
		return QStringLiteral("heretic");
	}
	if (levelGamePackForId(key)) {
		return key;
	}
	return {};
}

QJsonObject flagBitJson(const LevelPackFlagBit& bit)
{
	return QJsonObject {
		{QStringLiteral("mask"), static_cast<qint64>(bit.mask)},
		{QStringLiteral("id"), bit.id},
		{QStringLiteral("label"), bit.label},
		{QStringLiteral("description"), bit.description},
	};
}

QJsonObject materialFlagJson(const MaterialFlagDescriptor& flag)
{
	return QJsonObject {
		{QStringLiteral("bit"), static_cast<qint64>(flag.bit)},
		{QStringLiteral("id"), flag.id},
		{QStringLiteral("label"), flag.displayName},
		{QStringLiteral("description"), flag.description},
	};
}

QJsonObject doomThingJson(const LevelPackDoomThing& thing)
{
	QJsonObject object {
		{QStringLiteral("type"), thing.type},
		{QStringLiteral("name"), thing.name},
		{QStringLiteral("category"), thing.category},
		{QStringLiteral("radius"), thing.radius},
		{QStringLiteral("height"), thing.height},
		{QStringLiteral("color"), QJsonArray {thing.color[0], thing.color[1], thing.color[2]}},
		{QStringLiteral("description"), thing.description},
	};
	if (!thing.sourcePackId.isEmpty()) {
		object.insert(QStringLiteral("sourcePackId"), thing.sourcePackId);
	}
	return object;
}

QJsonObject doomSpecialJson(const LevelPackDoomSpecial& special)
{
	QJsonObject object {
		{QStringLiteral("number"), special.number},
		{QStringLiteral("name"), special.name},
		{QStringLiteral("category"), special.category},
		{QStringLiteral("description"), special.description},
	};
	QJsonArray args;
	bool anyArg = false;
	for (const QString& arg : special.argNames) {
		args.append(arg);
		anyArg = anyArg || !arg.isEmpty();
	}
	if (anyArg) {
		object.insert(QStringLiteral("argNames"), args);
	}
	if (!special.sourcePackId.isEmpty()) {
		object.insert(QStringLiteral("sourcePackId"), special.sourcePackId);
	}
	return object;
}

QJsonArray filterTagsJson(const LevelFilterTagSet& tagSet)
{
	QJsonArray array;
	for (const LevelFilterTag& tag : tagSet.tags) {
		QString match;
		switch (tag.match) {
		case LevelFilterTagMatch::Texture:
			match = QStringLiteral("texture");
			break;
		case LevelFilterTagMatch::SurfaceParm:
			match = QStringLiteral("surfaceparm");
			break;
		case LevelFilterTagMatch::ContentFlag:
			match = QStringLiteral("contentflag");
			break;
		case LevelFilterTagMatch::SurfaceFlag:
			match = QStringLiteral("surfaceflag");
			break;
		case LevelFilterTagMatch::ClassName:
			match = QStringLiteral("classname");
			break;
		}
		QJsonObject item {
			{QStringLiteral("id"), tag.id},
			{QStringLiteral("name"), tag.name},
			{QStringLiteral("match"), match},
		};
		if (!tag.patterns.isEmpty()) {
			item.insert(QStringLiteral("pattern"), QJsonArray::fromStringList(tag.patterns));
		}
		if (!tag.flagNames.isEmpty()) {
			item.insert(QStringLiteral("flags"), QJsonArray::fromStringList(tag.flagNames));
		}
		if (!tag.texture.isEmpty()) {
			item.insert(QStringLiteral("texture"), tag.texture);
		}
		array.append(item);
	}
	return array;
}

QStringList stringListFromJson(const QJsonValue& value)
{
	QStringList out;
	if (value.isString()) {
		const QString s = value.toString().trimmed();
		if (!s.isEmpty()) {
			out << s;
		}
	} else if (value.isArray()) {
		for (const QJsonValue& item : value.toArray()) {
			const QString s = item.toString().trimmed();
			if (!s.isEmpty()) {
				out << s;
			}
		}
	}
	return out;
}

QVector<LevelPackDoomThing> parseDoomThingsJson(const QJsonArray& array, const QString& sourcePackId = {})
{
	QVector<LevelPackDoomThing> out;
	for (const QJsonValue& val : array) {
		const QJsonObject obj = val.toObject();
		const int type = obj.value(QStringLiteral("type")).toInt(0);
		const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
		if (type <= 0 || name.isEmpty()) {
			continue;
		}
		LevelPackDoomThing thing;
		thing.type = type;
		thing.name = name;
		thing.category = obj.value(QStringLiteral("category")).toString(QCoreApplication::translate("SlopStudioGamePacks", "Custom"));
		thing.radius = std::clamp(obj.value(QStringLiteral("radius")).toInt(16), 4, 256);
		thing.height = std::clamp(obj.value(QStringLiteral("height")).toInt(56), 4, 512);
		const QJsonArray color = obj.value(QStringLiteral("color")).toArray();
		if (color.size() == 3) {
			thing.color = {
				std::clamp(color.at(0).toInt(210), 0, 255),
				std::clamp(color.at(1).toInt(210), 0, 255),
				std::clamp(color.at(2).toInt(210), 0, 255),
			};
		}
		thing.description = obj.value(QStringLiteral("description")).toString();
		thing.sourcePackId = sourcePackId;
		out.push_back(std::move(thing));
	}
	return out;
}

QVector<LevelPackDoomSpecial> parseDoomSpecialsJson(const QJsonArray& array, const QString& sourcePackId = {})
{
	QVector<LevelPackDoomSpecial> out;
	for (const QJsonValue& val : array) {
		const QJsonObject obj = val.toObject();
		const int number = obj.value(QStringLiteral("number")).toInt(-1);
		const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
		if (number < 0 || name.isEmpty()) {
			continue;
		}
		LevelPackDoomSpecial special;
		special.number = number;
		special.name = name;
		special.category = obj.value(QStringLiteral("category")).toString(QCoreApplication::translate("SlopStudioGamePacks", "Custom"));
		special.description = obj.value(QStringLiteral("description")).toString();
		const QJsonArray args = obj.value(QStringLiteral("argNames")).toArray();
		for (int i = 0; i < 5 && i < args.size(); ++i) {
			special.argNames[static_cast<size_t>(i)] = args.at(i).toString();
		}
		special.sourcePackId = sourcePackId;
		out.push_back(std::move(special));
	}
	return out;
}

QVector<MaterialFlagDescriptor> parseMaterialFlagsJson(const QJsonArray& array)
{
	QVector<MaterialFlagDescriptor> out;
	for (int i = 0; i < array.size() && i < 32; ++i) {
		const QJsonObject obj = array.at(i).toObject();
		const QString id = obj.value(QStringLiteral("id")).toString(obj.value(QStringLiteral("name")).toString()).trimmed().toLower();
		if (id.isEmpty()) {
			continue;
		}
		quint32 bit = static_cast<quint32>(obj.value(QStringLiteral("bit")).toInteger(0));
		if (bit == 0) {
			bit = 1u << static_cast<unsigned>(i);
		}
		MaterialFlagDescriptor desc;
		desc.bit = bit;
		desc.id = id;
		desc.displayName = obj.value(QStringLiteral("label")).toString(id);
		desc.description = obj.value(QStringLiteral("description")).toString();
		out.push_back(std::move(desc));
	}
	return out;
}

QVector<LevelPackFlagBit> parseDoomFlagsJson(const QJsonArray& array)
{
	QVector<LevelPackFlagBit> out;
	for (const QJsonValue& val : array) {
		const QJsonObject obj = val.toObject();
		const quint32 mask = static_cast<quint32>(obj.value(QStringLiteral("mask")).toInteger(0));
		const QString label = obj.value(QStringLiteral("label")).toString().trimmed();
		if (mask == 0 || label.isEmpty()) {
			continue;
		}
		LevelPackFlagBit bit;
		bit.mask = mask;
		bit.id = obj.value(QStringLiteral("id")).toString(QStringLiteral("0x%1").arg(mask, 4, 16, QLatin1Char('0')));
		bit.label = label;
		bit.description = obj.value(QStringLiteral("description")).toString();
		out.push_back(std::move(bit));
	}
	return out;
}

EntityDefinitionCatalogue parseInlineEntitiesJson(const QJsonValue& value, const QString& sourcePath)
{
	EntityDefinitionCatalogue cat;
	const QJsonArray array = value.isArray()
		? value.toArray()
		: (value.isObject() ? value.toObject().value(QStringLiteral("classes")).toArray() : QJsonArray());
	if (array.isEmpty()) {
		return cat;
	}
	cat.sourcePaths << sourcePath;
	for (const QJsonValue& val : array) {
		const QJsonObject obj = val.toObject();
		const QString className = obj.value(QStringLiteral("className")).toString(obj.value(QStringLiteral("name")).toString()).trimmed();
		if (className.isEmpty()) {
			continue;
		}
		EntityClassDefinition def;
		def.className = className;
		const QString kindStr = obj.value(QStringLiteral("kind")).toString(QStringLiteral("point")).trimmed().toLower();
		def.kind = kindStr == QStringLiteral("brush") ? EntityClassKind::Brush
			: kindStr == QStringLiteral("base")       ? EntityClassKind::Base
													  : EntityClassKind::Point;
		def.description = obj.value(QStringLiteral("description")).toString();
		def.baseClasses = stringListFromJson(obj.value(QStringLiteral("baseClasses")));
		def.modelHint = obj.value(QStringLiteral("model")).toString(obj.value(QStringLiteral("modelHint")).toString());
		def.spawnClass = obj.value(QStringLiteral("spawnClass")).toString();
		def.scriptObject = obj.value(QStringLiteral("scriptObject")).toString();
		def.defaultMaterial = obj.value(QStringLiteral("defaultMaterial")).toString();
		def.editorFlags = static_cast<quint32>(obj.value(QStringLiteral("editorFlags")).toInteger(0));
		def.sourcePath = sourcePath;
		const QJsonArray mins = obj.value(QStringLiteral("mins")).toArray();
		const QJsonArray maxs = obj.value(QStringLiteral("maxs")).toArray();
		if (mins.size() == 3 && maxs.size() == 3) {
			def.hasSize = true;
			for (int i = 0; i < 3; ++i) {
				def.mins[i] = mins.at(i).toDouble();
				def.maxs[i] = maxs.at(i).toDouble();
			}
		}
		const QJsonArray color = obj.value(QStringLiteral("color")).toArray();
		if (color.size() == 3) {
			def.hasColor = true;
			for (int i = 0; i < 3; ++i) {
				def.color[i] = std::clamp(color.at(i).toInt(210), 0, 255);
			}
		}
		for (const QJsonValue& keyVal : obj.value(QStringLiteral("keys")).toArray()) {
			const QJsonObject kObj = keyVal.toObject();
			const QString kName = kObj.value(QStringLiteral("key")).toString(kObj.value(QStringLiteral("name")).toString()).trimmed();
			if (kName.isEmpty()) {
				continue;
			}
			EntityKeyDefinition keyDef;
			keyDef.key = kName;
			keyDef.displayName = kObj.value(QStringLiteral("displayName")).toString(kName);
			const QString t = kObj.value(QStringLiteral("type")).toString(kObj.value(QStringLiteral("typeId")).toString(QStringLiteral("string"))).trimmed().toLower();
			keyDef.type = t == QStringLiteral("integer") || t == QStringLiteral("int")                       ? EntityKeyType::Integer
				: t == QStringLiteral("real") || t == QStringLiteral("float")                                ? EntityKeyType::Real
				: t == QStringLiteral("boolean") || t == QStringLiteral("bool")                              ? EntityKeyType::Boolean
				: t == QStringLiteral("color") || t == QStringLiteral("color255")                            ? EntityKeyType::Color
				: t == QStringLiteral("vector")                                                              ? EntityKeyType::Vector
				: t == QStringLiteral("angle")                                                               ? EntityKeyType::Angle
				: t == QStringLiteral("choices")                                                             ? EntityKeyType::Choices
				: t == QStringLiteral("flags")                                                               ? EntityKeyType::Flags
				: t == QStringLiteral("target_source") || t == QStringLiteral("targetsource")                ? EntityKeyType::TargetSource
				: t == QStringLiteral("target_destination") || t == QStringLiteral("targetdestination")      ? EntityKeyType::TargetDestination
				: t == QStringLiteral("sound")                                                               ? EntityKeyType::Sound
				: t == QStringLiteral("model") || t == QStringLiteral("studio")                              ? EntityKeyType::Model
				: t == QStringLiteral("texture") || t == QStringLiteral("material")                          ? EntityKeyType::Texture
																											 : EntityKeyType::String;
			keyDef.typeId = entityKeyTypeId(keyDef.type);
			keyDef.defaultValue = kObj.value(QStringLiteral("default")).toString(kObj.value(QStringLiteral("defaultValue")).toString());
			keyDef.description = kObj.value(QStringLiteral("description")).toString();
			keyDef.required = kObj.value(QStringLiteral("required")).toBool(false);
			for (const QJsonValue& choiceVal : kObj.value(QStringLiteral("choices")).toArray()) {
				const QJsonObject cObj = choiceVal.toObject();
				const QString cVal = cObj.value(QStringLiteral("value")).isString()
					? cObj.value(QStringLiteral("value")).toString()
					: (cObj.value(QStringLiteral("value")).isDouble() ? QString::number(cObj.value(QStringLiteral("value")).toInt()) : QString());
				const QString cLabel = cObj.value(QStringLiteral("label")).toString(cVal);
				if (!cVal.isEmpty()) {
					keyDef.choices.push_back({cVal, cLabel});
				}
			}
			def.keys.push_back(std::move(keyDef));
		}
		for (const QJsonValue& flagVal : obj.value(QStringLiteral("spawnflags")).toArray()) {
			const QJsonObject fObj = flagVal.toObject();
			EntitySpawnflagDefinition fDef;
			fDef.bit = std::clamp(fObj.value(QStringLiteral("bit")).toInt(0), 0, 31);
			fDef.name = fObj.value(QStringLiteral("name")).toString();
			fDef.description = fObj.value(QStringLiteral("description")).toString();
			fDef.defaultOn = fObj.value(QStringLiteral("defaultOn")).toBool(false);
			if (!fDef.name.isEmpty()) {
				def.spawnflags.push_back(std::move(fDef));
			}
		}
		cat.classes.push_back(std::move(def));
	}
	recountCatalogue(&cat);
	return cat;
}

} // namespace

namespace detail {

void applyPackEntityRows(EntityDefinitionCatalogue* catalogue, std::span<const PackEntityRow> rows, const QString& sourcePath,
	EntityDefinitionFormat sourceFormat)
{
	if (!catalogue || rows.empty()) {
		return;
	}
	QHash<QString, qsizetype> indexByName;
	indexByName.reserve(catalogue->classes.size() + 64);
	for (qsizetype i = 0; i < catalogue->classes.size(); ++i) {
		indexByName.insert(catalogue->classes.at(i).className.toLower(), i);
	}
	QVector<qsizetype> activeTargets;
	QVector<qsizetype> activeKeyIndices;
	bool extending = false;
	const auto setSingleTarget = [&](qsizetype idx, bool ext) {
		activeTargets.clear();
		activeKeyIndices.clear();
		if (idx >= 0 && idx < catalogue->classes.size()) {
			activeTargets.push_back(idx);
			activeKeyIndices.push_back(catalogue->classes[idx].keys.isEmpty() ? -1 : catalogue->classes[idx].keys.size() - 1);
		}
		extending = ext;
	};
	const auto processRows = [&](auto&& self, std::span<const PackEntityRow> span) -> void {
		for (const PackEntityRow& row : span) {
			if (row.kind == PackEntityRowKind::Shared) {
				if (row.rows && row.rowCount > 0) {
					self(self, std::span<const PackEntityRow>(row.rows, row.rowCount));
				}
				continue;
			}
			if (row.kind == PackEntityRowKind::Class) {
				const QString className = QString::fromLatin1(row.name);
				const QString lower = className.toLower();
				const auto found = indexByName.constFind(lower);
				EntityClassDefinition def;
				def.className = className;
				def.kind = row.classKind;
				def.description = translatePack(row.text);
				def.hasColor = true;
				def.color[0] = toColorChannel(row.color.red);
				def.color[1] = toColorChannel(row.color.green);
				def.color[2] = toColorChannel(row.color.blue);
				if (row.classKind == EntityClassKind::Point) {
					def.hasSize = true;
					for (int axis = 0; axis < 3; ++axis) {
						def.mins[axis] = row.box.mins[axis];
						def.maxs[axis] = row.box.maxs[axis];
					}
				}
				if (row.value && row.value[0]) {
					def.modelHint = QString::fromLatin1(row.value);
				}
				def.sourcePath = sourcePath;
				def.sourceFormat = sourceFormat;
				if (sourceFormat == EntityDefinitionFormat::Doom3EntityDef && def.spawnClass.isEmpty()) {
					def.spawnClass = QStringLiteral("idEntity");
				}
				qsizetype targetIndex = -1;
				if (found != indexByName.cend()) {
					targetIndex = found.value();
					catalogue->classes[targetIndex] = std::move(def);
				} else {
					targetIndex = catalogue->classes.size();
					indexByName.insert(lower, targetIndex);
					catalogue->classes.push_back(std::move(def));
				}
				setSingleTarget(targetIndex, false);
			} else if (row.kind == PackEntityRowKind::Extend) {
				const QString lower = QString::fromLatin1(row.name).toLower();
				const auto found = indexByName.constFind(lower);
				if (found != indexByName.cend()) {
					const qsizetype targetIndex = found.value();
					EntityClassDefinition& target = catalogue->classes[targetIndex];
					if (row.text && row.text[0]) {
						const QString note = translatePack(row.text);
						if (!target.description.contains(note)) {
							target.description = target.description.isEmpty() ? note : target.description + QStringLiteral(" ") + note;
						}
					}
					setSingleTarget(targetIndex, true);
				} else {
					setSingleTarget(-1, false);
				}
			} else if (row.kind == PackEntityRowKind::ExtendPrefix) {
				activeTargets.clear();
				activeKeyIndices.clear();
				const QStringList prefixes = QString::fromLatin1(row.name).split(QLatin1Char(','), Qt::SkipEmptyParts);
				const QString note = (row.text && row.text[0]) ? translatePack(row.text) : QString();
				for (qsizetype i = 0; i < catalogue->classes.size(); ++i) {
					const QString lower = catalogue->classes[i].className.toLower();
					if (catalogue->classes[i].kind == EntityClassKind::Base) {
						continue;
					}
					bool matches = false;
					for (const QString& rawPrefix : prefixes) {
						const QString prefix = rawPrefix.trimmed().toLower();
						if (prefix == QStringLiteral("*")) {
							if (lower != QStringLiteral("worldspawn")) {
								matches = true;
								break;
							}
						} else if (!prefix.isEmpty() && lower.startsWith(prefix)) {
							matches = true;
							break;
						}
					}
					if (!matches) {
						continue;
					}
					if (!note.isEmpty() && !catalogue->classes[i].description.contains(note)) {
						catalogue->classes[i].description = catalogue->classes[i].description.isEmpty()
							? note
							: catalogue->classes[i].description + QStringLiteral(" ") + note;
					}
					activeTargets.push_back(i);
					activeKeyIndices.push_back(catalogue->classes[i].keys.isEmpty() ? -1 : catalogue->classes[i].keys.size() - 1);
				}
				extending = true;
			} else if (!activeTargets.isEmpty()) {
				for (qsizetype t = 0; t < activeTargets.size(); ++t) {
					const qsizetype idx = activeTargets[t];
					if (idx >= 0 && idx < catalogue->classes.size()) {
						applyRowList(&catalogue->classes[idx], std::span<const PackEntityRow>(&row, 1), extending, &activeKeyIndices[t]);
					}
				}
			}
		}
	};
	processRows(processRows, rows);
	if (!sourcePath.isEmpty() && !catalogue->sourcePaths.contains(sourcePath)) {
		catalogue->sourcePaths.push_back(sourcePath);
	}
	if (sourceFormat != EntityDefinitionFormat::Unknown && !catalogue->sourceFormats.contains(sourceFormat)) {
		catalogue->sourceFormats.push_back(sourceFormat);
	}
	recountCatalogue(catalogue);
}

LevelFilterTagSet makePackFilterTags(std::span<const PackTagSpec> specs, const QString& source)
{
	LevelFilterTagSet set;
	if (!source.isEmpty()) {
		set.sources << source;
	}
	for (const PackTagSpec& spec : specs) {
		LevelFilterTag tag;
		tag.name = translatePack(spec.name);
		tag.id = levelFilterTagId(QString::fromLatin1(spec.name));
		tag.match = spec.match;
		tag.source = source;
		tag.texture = QString::fromLatin1(spec.texture ? spec.texture : "");
		const QStringList parts = QString::fromLatin1(spec.patterns).split(QLatin1Char(','), Qt::SkipEmptyParts);
		for (const QString& raw : parts) {
			const QString cleaned = raw.trimmed().toLower();
			if (cleaned.isEmpty()) {
				continue;
			}
			if (spec.match == LevelFilterTagMatch::ContentFlag || spec.match == LevelFilterTagMatch::SurfaceFlag) {
				tag.flagNames << cleaned;
			} else {
				tag.patterns << cleaned;
			}
		}
		if (!tag.id.isEmpty() && !set.find(tag.id)) {
			set.tags.push_back(std::move(tag));
		}
	}
	return set;
}

QVector<MaterialFlagDescriptor> makePackMaterialFlags(std::span<const PackFlagSpec> specs)
{
	QVector<MaterialFlagDescriptor> out;
	out.reserve(static_cast<qsizetype>(specs.size()));
	for (const PackFlagSpec& spec : specs) {
		out.push_back({spec.bit, QString::fromLatin1(spec.id), translatePack(spec.label), translatePack(spec.description)});
	}
	return out;
}

QVector<LevelPackFlagBit> makePackDoomFlags(std::span<const PackFlagSpec> specs)
{
	QVector<LevelPackFlagBit> out;
	out.reserve(static_cast<qsizetype>(specs.size()));
	for (const PackFlagSpec& spec : specs) {
		out.push_back({spec.bit, QString::fromLatin1(spec.id), translatePack(spec.label), translatePack(spec.description)});
	}
	return out;
}

QVector<LevelPackDoomThing> makePackDoomThings(std::span<const PackDoomThingSpec> specs, const QString& sourcePackId)
{
	QVector<LevelPackDoomThing> out;
	out.reserve(static_cast<qsizetype>(specs.size()));
	for (const PackDoomThingSpec& spec : specs) {
		LevelPackDoomThing thing;
		thing.type = spec.type;
		thing.name = translatePack(spec.name);
		thing.category = translatePack(spec.category);
		thing.radius = spec.radius;
		thing.height = spec.height;
		thing.color = {spec.r, spec.g, spec.b};
		thing.description = translatePack(spec.description);
		thing.sourcePackId = sourcePackId;
		out.push_back(std::move(thing));
	}
	return out;
}

QVector<LevelPackDoomSpecial> makePackDoomSpecials(std::span<const PackDoomSpecialSpec> specs, const QString& sourcePackId)
{
	QVector<LevelPackDoomSpecial> out;
	out.reserve(static_cast<qsizetype>(specs.size()));
	for (const PackDoomSpecialSpec& spec : specs) {
		LevelPackDoomSpecial special;
		special.number = spec.number;
		special.name = translatePack(spec.name);
		special.category = translatePack(spec.category);
		special.description = translatePack(spec.description);
		special.argNames = {
			translatePack(spec.arg0),
			translatePack(spec.arg1),
			translatePack(spec.arg2),
			translatePack(spec.arg3),
			translatePack(spec.arg4),
		};
		special.sourcePackId = sourcePackId;
		out.push_back(std::move(special));
	}
	return out;
}

} // namespace detail

QString LevelResolvedPack::compositeDisplayName() const
{
	if (!valid) {
		return {};
	}
	if (mods.isEmpty()) {
		return game.displayName;
	}
	QStringList modNames;
	for (const LevelModPack& mod : mods) {
		modNames << (mod.shortName.isEmpty() ? mod.displayName : mod.shortName);
	}
	return QStringLiteral("%1 + %2").arg(game.displayName, modNames.join(QStringLiteral(" + ")));
}

QString LevelResolvedPack::badgeText() const
{
	if (!valid) {
		return QCoreApplication::translate("SlopStudioGamePacks", "Auto Pack");
	}
	const QString base = game.shortName.isEmpty() ? game.displayName : game.shortName;
	if (mods.isEmpty()) {
		return base;
	}
	QStringList modShort;
	for (const LevelModPack& mod : mods) {
		modShort << (mod.shortName.isEmpty() ? mod.displayName : mod.shortName);
	}
	if (modShort.size() <= 2) {
		return QStringLiteral("%1 · %2").arg(base, modShort.join(QStringLiteral(", ")));
	}
	return QCoreApplication::translate("SlopStudioGamePacks", "%1 · %2 (+%3)")
		.arg(base, modShort.first())
		.arg(modShort.size() - 1);
}

QStringList LevelResolvedPack::modIds() const
{
	QStringList ids;
	for (const LevelModPack& mod : mods) {
		ids << mod.id;
	}
	return ids;
}

bool LevelResolvedPack::findDoomThing(int type, LevelPackDoomThing* out) const
{
	for (const LevelPackDoomThing& thing : doomThings) {
		if (thing.type == type) {
			if (out) {
				*out = thing;
			}
			return true;
		}
	}
	return false;
}

bool LevelResolvedPack::findDoomLineSpecial(int number, LevelPackDoomSpecial* out) const
{
	for (const LevelPackDoomSpecial& special : doomLineSpecials) {
		if (special.number == number) {
			if (out) {
				*out = special;
			}
			return true;
		}
	}
	return false;
}

bool LevelResolvedPack::findDoomSectorSpecial(int number, LevelPackDoomSpecial* out) const
{
	for (const LevelPackDoomSpecial& special : doomSectorSpecials) {
		if (special.number == number) {
			if (out) {
				*out = special;
			}
			return true;
		}
	}
	return false;
}

QString levelPackMapDialectId(LevelPackMapDialect dialect)
{
	switch (dialect) {
	case LevelPackMapDialect::DoomBinary:
		return QStringLiteral("doom-binary");
	case LevelPackMapDialect::HexenBinary:
		return QStringLiteral("hexen-binary");
	case LevelPackMapDialect::DoomUdmf:
		return QStringLiteral("doom-udmf");
	case LevelPackMapDialect::QuakeStandard:
		return QStringLiteral("quake-standard");
	case LevelPackMapDialect::QuakeValve220:
		return QStringLiteral("quake-valve220");
	case LevelPackMapDialect::Quake2Standard:
		return QStringLiteral("quake2-standard");
	case LevelPackMapDialect::Quake2Valve220:
		return QStringLiteral("quake2-valve220");
	case LevelPackMapDialect::Quake3BrushDef:
		return QStringLiteral("quake3-brushdef");
	case LevelPackMapDialect::IdTech4Version2:
		return QStringLiteral("idtech4-v2");
	case LevelPackMapDialect::IdTech4Version3:
		return QStringLiteral("idtech4-v3");
	}
	return QStringLiteral("quake-standard");
}

QString levelPackMapDialectDisplayName(LevelPackMapDialect dialect)
{
	switch (dialect) {
	case LevelPackMapDialect::DoomBinary:
		return QCoreApplication::translate("SlopStudioGamePacks", "Doom binary WAD");
	case LevelPackMapDialect::HexenBinary:
		return QCoreApplication::translate("SlopStudioGamePacks", "Hexen binary WAD (ACS)");
	case LevelPackMapDialect::DoomUdmf:
		return QCoreApplication::translate("SlopStudioGamePacks", "UDMF (TEXTMAP)");
	case LevelPackMapDialect::QuakeStandard:
		return QCoreApplication::translate("SlopStudioGamePacks", "Quake MAP (Standard)");
	case LevelPackMapDialect::QuakeValve220:
		return QCoreApplication::translate("SlopStudioGamePacks", "Quake MAP (Valve 220)");
	case LevelPackMapDialect::Quake2Standard:
		return QCoreApplication::translate("SlopStudioGamePacks", "Quake II MAP (Standard)");
	case LevelPackMapDialect::Quake2Valve220:
		return QCoreApplication::translate("SlopStudioGamePacks", "Quake II MAP (Valve 220)");
	case LevelPackMapDialect::Quake3BrushDef:
		return QCoreApplication::translate("SlopStudioGamePacks", "Quake III MAP (brushDef / patches)");
	case LevelPackMapDialect::IdTech4Version2:
		return QCoreApplication::translate("SlopStudioGamePacks", "idTech 4 MAP (Version 2 / brushDef3)");
	case LevelPackMapDialect::IdTech4Version3:
		return QCoreApplication::translate("SlopStudioGamePacks", "idTech 4 MAP (Version 3 / Quake 4)");
	}
	return {};
}

bool levelPackMapDialectFromId(const QString& id, LevelPackMapDialect* out)
{
	const QString norm = normalizePackId(id);
	for (const LevelPackMapDialect dialect : {
			 LevelPackMapDialect::DoomBinary,
			 LevelPackMapDialect::HexenBinary,
			 LevelPackMapDialect::DoomUdmf,
			 LevelPackMapDialect::QuakeStandard,
			 LevelPackMapDialect::QuakeValve220,
			 LevelPackMapDialect::Quake2Standard,
			 LevelPackMapDialect::Quake2Valve220,
			 LevelPackMapDialect::Quake3BrushDef,
			 LevelPackMapDialect::IdTech4Version2,
			 LevelPackMapDialect::IdTech4Version3,
		 }) {
		if (levelPackMapDialectId(dialect) == norm) {
			if (out) {
				*out = dialect;
			}
			return true;
		}
	}
	return false;
}

const QVector<LevelGamePack>& builtinLevelGamePacks()
{
	static QMutex mutex;
	static QString cachedLocaleKey;
	static QVector<LevelGamePack> cached;
	const QString key = QLocale().name() + QLatin1Char('|') + QCoreApplication::translate("SlopStudioGamePacks", "Doom / The Ultimate Doom");
	const QMutexLocker locker(&mutex);
	if (cachedLocaleKey != key || cached.isEmpty()) {
		QVector<LevelGamePack> built;
		detail::appendIdTech1GamePacks(&built);
		detail::appendIdTech2GamePacks(&built);
		detail::appendIdTech3GamePacks(&built);
		detail::appendIdTech4GamePacks(&built);
		cached = std::move(built);
		cachedLocaleKey = key;
	}
	return cached;
}

const QVector<LevelModPack>& builtinLevelModPacks()
{
	static QMutex mutex;
	static QString cachedLocaleKey;
	static QVector<LevelModPack> cached;
	const QString key = QLocale().name() + QLatin1Char('|') + QCoreApplication::translate("SlopStudioGamePacks", "Arcane Dimensions");
	const QMutexLocker locker(&mutex);
	if (cachedLocaleKey != key || cached.isEmpty()) {
		QVector<LevelModPack> built;
		detail::appendIdTech1ModPacks(&built);
		detail::appendIdTech2ModPacks(&built);
		detail::appendIdTech3ModPacks(&built);
		detail::appendIdTech4ModPacks(&built);
		cached = std::move(built);
		cachedLocaleKey = key;
	}
	return cached;
}

QStringList builtinLevelGamePackIds()
{
	QStringList ids;
	for (const LevelGamePack& pack : builtinLevelGamePacks()) {
		ids << pack.id;
	}
	return ids;
}

QStringList builtinLevelModPackIds()
{
	QStringList ids;
	for (const LevelModPack& pack : builtinLevelModPacks()) {
		ids << pack.id;
	}
	return ids;
}

bool levelGamePackForId(const QString& id, LevelGamePack* out, const QVector<LevelGamePack>& extraGamePacks)
{
	const QString target = normalizePackId(id);
	if (target.isEmpty()) {
		return false;
	}
	// Custom packs win when they share an id with a built-in pack, letting
	// users override defaults cleanly.
	for (const LevelGamePack& pack : extraGamePacks) {
		if (normalizePackId(pack.id) == target) {
			if (out) {
				*out = pack;
			}
			return true;
		}
	}
	for (const LevelGamePack& pack : builtinLevelGamePacks()) {
		if (normalizePackId(pack.id) == target) {
			if (out) {
				*out = pack;
			}
			return true;
		}
	}
	return false;
}

bool levelModPackForId(const QString& id, LevelModPack* out, const QVector<LevelModPack>& extraModPacks)
{
	const QString target = normalizePackId(id);
	if (target.isEmpty()) {
		return false;
	}
	for (const LevelModPack& pack : extraModPacks) {
		if (normalizePackId(pack.id) == target) {
			if (out) {
				*out = pack;
			}
			return true;
		}
	}
	for (const LevelModPack& pack : builtinLevelModPacks()) {
		if (normalizePackId(pack.id) == target) {
			if (out) {
				*out = pack;
			}
			return true;
		}
	}
	return false;
}

QVector<LevelModPack> levelModPacksForGame(const QString& gamePackId, const QVector<LevelModPack>& extraModPacks)
{
	const QString target = normalizePackId(gamePackId);
	QVector<LevelModPack> compatible;
	if (target.isEmpty()) {
		return compatible;
	}
	QSet<QString> seen;
	const auto collect = [&](const QVector<LevelModPack>& list) {
		for (const LevelModPack& mod : list) {
			const QString id = normalizePackId(mod.id);
			if (seen.contains(id)) {
				continue;
			}
			const bool matches = std::any_of(mod.parentGamePackIds.cbegin(), mod.parentGamePackIds.cend(),
				[&target](const QString& parent) { return normalizePackId(parent) == target; });
			if (matches) {
				seen.insert(id);
				compatible.push_back(mod);
			}
		}
	};
	collect(builtinLevelModPacks());
	collect(extraModPacks);
	return compatible;
}

LevelResolvedPack resolveLevelGamePack(const QString& gamePackId, const QStringList& modPackIds,
	const QVector<LevelGamePack>& extraGamePacks, const QVector<LevelModPack>& extraModPacks)
{
	LevelResolvedPack resolved;
	if (!levelGamePackForId(gamePackId, &resolved.game, extraGamePacks)) {
		resolved.warnings << QCoreApplication::translate("SlopStudioGamePacks", "Unknown game pack: %1.").arg(gamePackId);
		return resolved;
	}
	resolved.valid = true;
	resolved.filterTags = resolved.game.filterTags;
	resolved.surfaceFlags = resolved.game.surfaceFlags;
	resolved.contentFlags = resolved.game.contentFlags;
	resolved.doomThingFlags = resolved.game.doomThingFlags;
	resolved.doomLinedefFlags = resolved.game.doomLinedefFlags;
	resolved.doomThings = resolved.game.doomThings;
	resolved.doomLineSpecials = resolved.game.doomLineSpecials;
	resolved.doomSectorSpecials = resolved.game.doomSectorSpecials;
	resolved.udmfNamespace = resolved.game.udmfNamespace;
	resolved.compilerExtraArguments = resolved.game.compiler.extraArguments;

	// Build base entity catalogue for idTech 2, 3, and 4 packs.
	if (resolved.game.engineFamily == GameEngineFamily::IdTech2) {
		detail::buildIdTech2GameEntities(resolved.game.id, &resolved.entities);
	} else if (resolved.game.engineFamily == GameEngineFamily::IdTech3) {
		detail::buildIdTech3GameEntities(resolved.game.id, &resolved.entities);
	} else if (resolved.game.engineFamily == GameEngineFamily::IdTech4) {
		detail::buildIdTech4GameEntities(resolved.game.id, &resolved.entities);
	}
	if (!resolved.game.externalDefinitionPaths.isEmpty()) {
		mergeExternalCatalogue(&resolved.entities, loadEntityDefinitions(resolved.game.externalDefinitionPaths));
	}
	if (!resolved.game.customEntities.isEmpty()) {
		mergeExternalCatalogue(&resolved.entities, resolved.game.customEntities);
	}

	QSet<QString> appliedMods;
	for (const QString& rawModId : modPackIds) {
		const QString normModId = normalizePackId(rawModId);
		if (normModId.isEmpty() || appliedMods.contains(normModId)) {
			continue;
		}
		LevelModPack mod;
		if (!levelModPackForId(normModId, &mod, extraModPacks)) {
			resolved.warnings << QCoreApplication::translate("SlopStudioGamePacks", "Unknown mod pack skipped: %1.").arg(rawModId);
			continue;
		}
		const QString gameNorm = normalizePackId(resolved.game.id);
		const bool compatible = std::any_of(mod.parentGamePackIds.cbegin(), mod.parentGamePackIds.cend(),
			[&gameNorm](const QString& parent) { return normalizePackId(parent) == gameNorm; });
		if (!compatible) {
			resolved.warnings << QCoreApplication::translate("SlopStudioGamePacks", "Mod pack %1 is not compatible with %2 and was skipped.")
									 .arg(mod.displayName, resolved.game.displayName);
			continue;
		}
		appliedMods.insert(normModId);
		resolved.mods.push_back(mod);

		if (resolved.game.engineFamily == GameEngineFamily::IdTech2) {
			detail::applyIdTech2ModEntities(mod.id, &resolved.entities);
		} else if (resolved.game.engineFamily == GameEngineFamily::IdTech3) {
			detail::applyIdTech3ModEntities(mod.id, &resolved.entities);
		} else if (resolved.game.engineFamily == GameEngineFamily::IdTech4) {
			detail::applyIdTech4ModEntities(mod.id, &resolved.entities);
		}
		if (!mod.externalDefinitionPaths.isEmpty()) {
			mergeExternalCatalogue(&resolved.entities, loadEntityDefinitions(mod.externalDefinitionPaths));
		}
		if (!mod.customEntities.isEmpty()) {
			mergeExternalCatalogue(&resolved.entities, mod.customEntities);
		}
		if (!mod.extraFilterTags.isEmpty()) {
			mergeLevelFilterTags(&resolved.filterTags, mod.extraFilterTags);
		}
		mergeMaterialFlags(&resolved.surfaceFlags, mod.extraSurfaceFlags);
		mergeMaterialFlags(&resolved.contentFlags, mod.extraContentFlags);
		mergeDoomFlags(&resolved.doomThingFlags, mod.extraDoomThingFlags);
		mergeDoomFlags(&resolved.doomLinedefFlags, mod.extraDoomLinedefFlags);
		mergeDoomThings(&resolved.doomThings, mod.extraDoomThings);
		mergeDoomSpecials(&resolved.doomLineSpecials, mod.extraDoomLineSpecials);
		mergeDoomSpecials(&resolved.doomSectorSpecials, mod.extraDoomSectorSpecials);
		if (!mod.udmfNamespaceOverride.isEmpty()) {
			resolved.udmfNamespace = mod.udmfNamespaceOverride;
		}
		for (const QString& arg : mod.compilerExtraArguments) {
			if (!resolved.compilerExtraArguments.contains(arg)) {
				resolved.compilerExtraArguments << arg;
			}
		}
		if (!mod.modDirectory.isEmpty() && !resolved.modDirectories.contains(mod.modDirectory, Qt::CaseInsensitive)) {
			resolved.modDirectories << mod.modDirectory;
		}
	}

	return resolved;
}

QStringList matchLevelModPacksForFolders(const QString& gamePackId, const QStringList& modFolders, const QVector<LevelModPack>& extraModPacks)
{
	QStringList matched;
	const QVector<LevelModPack> compatible = levelModPacksForGame(gamePackId, extraModPacks);
	for (const QString& rawFolder : modFolders) {
		const QString folder = rawFolder.trimmed().toLower();
		if (folder.isEmpty()) {
			continue;
		}
		for (const LevelModPack& mod : compatible) {
			if (!mod.modDirectory.isEmpty() && mod.modDirectory.compare(folder, Qt::CaseInsensitive) == 0 && !matched.contains(mod.id)) {
				matched << mod.id;
				break;
			}
		}
	}
	return matched;
}

LevelPackDetectionResult detectLevelGamePackForMap(const LevelMapDocument& document, const QString& projectGameKey,
	const QString& installationGameKey, const QString& explicitPackHint)
{
	LevelPackDetectionResult result;
	const QStringList enabledFolders = levelMapEnabledMods(document);

	if (!explicitPackHint.trimmed().isEmpty()) {
		LevelGamePack explicitPack;
		if (levelGamePackForId(explicitPackHint, &explicitPack)) {
			result.gamePackId = explicitPack.id;
			result.modPackIds = matchLevelModPacksForFolders(explicitPack.id, enabledFolders);
			result.confidencePercent = 100;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Explicitly selected game pack.");
			return result;
		}
	}

	const QString headerPack = firstMapHeaderPackId(document);
	const QSet<QString> classes = mapEntityClassSet(document);

	// 1. Doom-family WADs (idTech 1).
	if (document.format == LevelMapFormat::DoomWad) {
		const QSet<int> things = mapDoomThingSet(document);
		if (document.doomFormat == LevelMapDoomFormat::Udmf) {
			const QString ns = document.doomUdmf ? document.doomUdmf->nameSpace.trimmed().toLower() : QString();
			if (ns == QStringLiteral("heretic")) {
				result.gamePackId = QStringLiteral("heretic");
				result.modPackIds << QStringLiteral("mod-gzdoom");
			} else if (ns == QStringLiteral("hexen")) {
				result.gamePackId = QStringLiteral("hexen");
				result.modPackIds << QStringLiteral("mod-gzdoom");
			} else if (ns == QStringLiteral("strife")) {
				result.gamePackId = QStringLiteral("strife");
				result.modPackIds << QStringLiteral("mod-gzdoom");
			} else {
				result.gamePackId = QStringLiteral("doom-udmf");
			}
			if (hasAnyThing(things, {5080, 5081, 5130, 5131, 5010, 5011, 5012, 5013})) {
				result.modPackIds << QStringLiteral("mod-zandronum-ctf");
			}
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected from UDMF namespace and thing types.");
			return result;
		}
		if (document.doomFormat == LevelMapDoomFormat::Hexen) {
			result.gamePackId = QStringLiteral("hexen");
			if (hasAnyThing(things, {9800, 9801, 9802, 9803, 9804, 9080, 9081, 9500, 9501})) {
				result.modPackIds << QStringLiteral("mod-gzdoom");
			}
			result.confidencePercent = 96;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected from Hexen binary map format.");
			return result;
		}
		// Binary Doom format: distinguish Doom, Doom II, Heretic, Strife, and mods.
		const QString keyHint = normalizePackId(!projectGameKey.isEmpty() ? projectGameKey : installationGameKey);
		if (keyHint == QStringLiteral("heretic")
			|| (hasAnyThing(things, {66, 68, 70, 90, 92, 94, 2003}) && keyHint == QStringLiteral("heretic-hexen"))) {
			result.gamePackId = QStringLiteral("heretic");
			result.confidencePercent = 86;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Matched Heretic installation and Doom binary format.");
			return result;
		}
		if (keyHint == QStringLiteral("strife")) {
			result.gamePackId = QStringLiteral("strife");
			result.confidencePercent = 88;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Matched Strife installation and Doom binary format.");
			return result;
		}
		if (keyHint == QStringLiteral("doom64") || hasAnyThing(things, {2008, 3007, 4001, 4002, 4003})) {
			if (keyHint == QStringLiteral("doom64") || hasAnyThing(things, {2008, 4001, 4002, 4003})) {
				result.gamePackId = QStringLiteral("doom64");
				result.confidencePercent = 90;
				result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Doom 64 game key or thing types.");
				return result;
			}
		}
		if (keyHint == QStringLiteral("chex-quest")) {
			result.gamePackId = QStringLiteral("chex-quest");
			result.confidencePercent = 88;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Matched Chex Quest game key.");
			return result;
		}
		const bool episodic = document.mapName.startsWith(QLatin1Char('E'), Qt::CaseInsensitive);
		const bool hasDoom2Things = hasAnyThing(things, {64, 65, 66, 67, 68, 69, 71, 82, 83, 84, 87, 88, 89});
		if (episodic && !hasDoom2Things) {
			result.gamePackId = QStringLiteral("doom");
			if (document.mapName.startsWith(QStringLiteral("E5"), Qt::CaseInsensitive)
				|| document.mapName.startsWith(QStringLiteral("E6"), Qt::CaseInsensitive)) {
				result.modPackIds << QStringLiteral("mod-sigil");
			}
			result.confidencePercent = 88;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Doom episodic map marker.");
		} else {
			result.gamePackId = QStringLiteral("doom2");
			result.confidencePercent = hasDoom2Things ? 92 : 82;
			result.reason = hasDoom2Things
				? QCoreApplication::translate("SlopStudioGamePacks", "Detected Doom II thing types.")
				: QCoreApplication::translate("SlopStudioGamePacks", "Defaulted binary Doom map to Doom II.");
		}
		// Check for Boom/MBF/ID24/GZDoom/Zandronum extensions.
		bool hasBoomLineSpecial = false;
		for (const LevelMapDoomLinedef& line : document.doomLinedefs) {
			if (line.special >= 142 && line.special <= 272) {
				hasBoomLineSpecial = true;
				break;
			}
		}
		if (hasBoomLineSpecial || hasAnyThing(things, {888, 5001, 5002})) {
			result.modPackIds << QStringLiteral("mod-boom-mbf21");
		}
		if (result.gamePackId == QStringLiteral("doom2") && hasAnyThing(things, {3007, 3008, 3009, 3010, 3011, 3012, 20001, 20002})) {
			result.modPackIds << QStringLiteral("mod-id24");
		}
		if (hasAnyThing(things, {9800, 9801, 9802, 9803, 9804, 9080, 9500, 9501})) {
			result.modPackIds << QStringLiteral("mod-gzdoom");
		}
		if (result.gamePackId == QStringLiteral("doom2") && hasAnyThing(things, {5080, 5081, 5130, 5131})) {
			result.modPackIds << QStringLiteral("mod-zandronum-ctf");
		}
		return result;
	}

	// 2. idTech 4 maps (Version header).
	if (levelMapIsIdTech4(document)) {
		if (!headerPack.isEmpty() && levelGamePackForId(headerPack)) {
			result.gamePackId = headerPack;
			result.confidencePercent = 96;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected from map header.");
		} else if (levelMapIdTech4Version(document) >= 3.0
			|| hasAnyClass(classes, {"monster_strogg_marine", "info_player_team_marine", "info_player_team_strogg", "item_ctf_marineflag", "func_jumppad", "char_marine"})) {
			result.gamePackId = QStringLiteral("quake4");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Quake 4 map version or entity classes.");
		} else if (hasAnyClassPrefix(classes, {"atdm:"}) || hasAnyClass(classes, {"info_tdm_objective_location", "info_portalsettings"})) {
			result.gamePackId = QStringLiteral("darkmod");
			result.confidencePercent = 96;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected The Dark Mod entity classes.");
		} else if (hasAnyClass(classes, {"func_gravityzone", "func_wallwalk", "func_spiritbridge", "monster_hunter", "trigger_spiritwalk"})) {
			result.gamePackId = QStringLiteral("prey");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Prey entity classes.");
		} else if (hasAnyClass(classes, {"info_player_gdf", "info_player_strogg", "func_constructible", "vehicle_husky", "deployable_apt"})) {
			result.gamePackId = QStringLiteral("etqw");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Enemy Territory: Quake Wars entity classes.");
		} else if (hasAnyClass(classes, {"func_veil_wall", "trigger_veil", "weapon_tesla", "weapon_particle_cannon", "monster_veil_assassin", "monster_scribe"})) {
			result.gamePackId = QStringLiteral("wolf2009");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Wolfenstein (2009) entity classes.");
		} else {
			const QString hintKey = packIdForGameKey(!projectGameKey.isEmpty() ? projectGameKey : installationGameKey);
			if (hintKey == QStringLiteral("quake4") || hintKey == QStringLiteral("prey") || hintKey == QStringLiteral("darkmod")
				|| hintKey == QStringLiteral("etqw") || hintKey == QStringLiteral("wolf2009")) {
				result.gamePackId = hintKey;
				result.confidencePercent = 84;
				result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Matched active project or installation game.");
			} else {
				result.gamePackId = QStringLiteral("doom3");
				result.confidencePercent = 85;
				result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected idTech 4 Version 2 map.");
			}
		}
		result.modPackIds = matchLevelModPacksForFolders(result.gamePackId, enabledFolders);
		if (result.gamePackId == QStringLiteral("doom3")
			&& hasAnyClass(classes, {"weapon_grabber", "weapon_shotgun_double", "monster_demon_vulgar", "monster_demon_bruiser", "monster_boss_maledict"})
			&& !result.modPackIds.contains(QStringLiteral("mod-d3-roe"))) {
			result.modPackIds << QStringLiteral("mod-d3-roe");
		}
		if (result.gamePackId == QStringLiteral("doom3") && hasAnyClass(classes, {"env_probe", "env_cubemap"})
			&& !result.modPackIds.contains(QStringLiteral("mod-d3-dhewm3-bfg"))) {
			result.modPackIds << QStringLiteral("mod-d3-dhewm3-bfg");
		}
		if (result.gamePackId == QStringLiteral("quake4")) {
			if ((hasAnyClass(classes, {"monster_valkaryne", "monster_pain_lord", "monster_wretch", "weapon_grapple", "weapon_gravity_turret", "weapon_concussion_gun", "weapon_core_cannon", "item_adrenaline", "vehicle_speeder_bike", "func_grapple_anchor", "char_marine_chase"})
					|| mapHasPropertyKey(document, {"awakening_campaign", "grapple_swing"}))
				&& !result.modPackIds.contains(QStringLiteral("mod-q4-awakening"))) {
				result.modPackIds << QStringLiteral("mod-q4-awakening");
			}
			if ((hasAnyClass(classes, {"info_player_clanarena", "item_armor_green"}) || mapHasPropertyKey(document, {"q4max_ruleset"}))
				&& !result.modPackIds.contains(QStringLiteral("mod-q4-q4max"))) {
				result.modPackIds << QStringLiteral("mod-q4-q4max");
			}
		}
		return result;
	}

	// 3. idTech 3 maps (Quake III Arena and licensed idTech 3 games).
	if (document.format == LevelMapFormat::Quake3Map) {
		if (!headerPack.isEmpty() && levelGamePackForId(headerPack)) {
			result.gamePackId = headerPack;
			result.confidencePercent = 96;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected from map header.");
		} else if (hasAnyClass(classes, {"func_constructible", "misc_commandmap_marker", "info_limbo_camera", "misc_cabinet_health", "misc_cabinet_supply"})) {
			result.gamePackId = QStringLiteral("wolfet");
			result.confidencePercent = 96;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Wolfenstein: Enemy Territory entity classes.");
		} else if (hasAnyClass(classes, {"ai_soldier", "ai_blackguard", "ai_loper", "ai_zombie", "team_wolf_objective", "trigger_aidoor"})) {
			result.gamePackId = QStringLiteral("rtcw");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Return to Castle Wolfenstein entity classes.");
		} else if (hasAnyClass(classes, {"info_player_siegeteam1", "info_siege_objective", "npc_vehicle", "npc_rancor", "misc_siege_item"})) {
			result.gamePackId = QStringLiteral("ja");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Jedi Academy entity classes.");
		} else if (hasAnyClass(classes, {"npc_stormtrooper", "npc_reborn", "npc_spawner", "fx_runner", "ref_tag", "weapon_bryar_pistol"})) {
			result.gamePackId = QStringLiteral("jk2");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Jedi Outcast entity classes.");
		} else if (hasAnyClass(classes, {"npc_borg", "npc_klingon", "npc_hirogen", "weapon_phaser", "weapon_imod"})) {
			result.gamePackId = QStringLiteral("stvef");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Star Trek: Voyager – Elite Force entity classes.");
		} else if (hasAnyClass(classes, {"gametype_player", "gametype_item", "gametype_trigger", "misc_g2model", "func_breakable_brush"})) {
			result.gamePackId = QStringLiteral("sof2");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Soldier of Fortune II entity classes.");
		} else if (hasAnyClass(classes, {"info_player_allied", "info_player_axis", "script_skyorigin", "info_splinepath"})) {
			result.gamePackId = QStringLiteral("mohaa");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Medal of Honor: Allied Assault entity classes.");
		} else if (hasAnyClass(classes, {"team_alien_spawn", "team_alien_overmind", "team_human_spawn", "team_human_reactor", "team_human_armoury", "pos_player_intermission"})) {
			result.gamePackId = QStringLiteral("tremulous");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Tremulous / Unvanquished entity classes.");
		} else if (hasAnyClass(classes, {"mp_deathmatch_spawn", "mp_teamdeathmatch_spawn", "mp_searchanddestroy_spawn", "script_brushmodel", "node_cover_left", "info_grenade_hint"})
			|| hasAnyClassPrefix(classes, {"actor_axis_", "actor_ally_"})) {
			result.gamePackId = QStringLiteral("cod1");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Call of Duty (2003) entity classes.");
		} else if (hasAnyClass(classes, {"weapon_compressionrifle", "weapon_quantumburst", "actor_exomorph", "info_ef2_spawn"})) {
			result.gamePackId = QStringLiteral("ef2");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Star Trek: Elite Force II entity classes.");
		} else if (hasAnyClass(classes, {"weapon_vorpalblade", "actor_cardguard", "actor_jabberwock", "actor_cheshirecat"})) {
			result.gamePackId = QStringLiteral("alice");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected American McGee's Alice entity classes.");
		} else if (hasAnyClass(classes, {"actor_gith", "weapon_fakk_sword", "info_julie_start", "func_fakk_beam"})) {
			result.gamePackId = QStringLiteral("fakk2");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Heavy Metal: F.A.K.K. 2 entity classes.");
		} else if (hasAnyClass(classes, {"onslaught_generator", "dom_controlpoint", "trigger_race_checkpoint", "weapon_electro", "weapon_crylink"})) {
			result.gamePackId = QStringLiteral("xonotic");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Xonotic entity classes.");
		} else {
			const QString hintKey = packIdForGameKey(!projectGameKey.isEmpty() ? projectGameKey : installationGameKey);
			LevelGamePack hintPack;
			if (!hintKey.isEmpty() && levelGamePackForId(hintKey, &hintPack) && hintPack.engineFamily == GameEngineFamily::IdTech3) {
				result.gamePackId = hintPack.id;
				result.confidencePercent = 85;
				result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Matched active project or installation game.");
			} else {
				result.gamePackId = QStringLiteral("quake3");
				result.confidencePercent = 86;
				result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Quake III-family map format.");
			}
		}
		result.modPackIds = matchLevelModPacksForFolders(result.gamePackId, enabledFolders);
		if (result.gamePackId == QStringLiteral("quake3")) {
			if (hasAnyClass(classes, {"target_starttimer", "target_stoptimer", "target_checkpoint", "target_speed"})
				&& !result.modPackIds.contains(QStringLiteral("mod-q3-defrag"))) {
				result.modPackIds << QStringLiteral("mod-q3-defrag");
			}
			if (hasAnyClass(classes, {"info_ut_spawn", "info_ut_bombsite", "ut_jump_pad", "func_ut_door"})
				&& !result.modPackIds.contains(QStringLiteral("mod-q3-urbanterror"))) {
				result.modPackIds << QStringLiteral("mod-q3-urbanterror");
			}
			if (hasAnyClass(classes, {"team_redobelisk", "team_blueobelisk", "team_ctf_neutralflag", "weapon_nailgun", "weapon_prox_launcher", "item_kamikaze"})
				&& !result.modPackIds.contains(QStringLiteral("mod-q3-teamarena"))) {
				result.modPackIds << QStringLiteral("mod-q3-teamarena");
			}
			if (hasAnyClass(classes, {"info_player_arena", "info_arena_selector"}) || mapHasPropertyKey(document, {"arenacount"})) {
				if (!result.modPackIds.contains(QStringLiteral("mod-q3-ra3"))) {
					result.modPackIds << QStringLiteral("mod-q3-ra3");
				}
			}
			if (hasAnyClass(classes, {"weapon_hmg", "ammo_hmg", "race_point", "info_player_race"})
				&& !result.modPackIds.contains(QStringLiteral("mod-q3-quakelive"))) {
				result.modPackIds << QStringLiteral("mod-q3-quakelive");
			} else if (hasAnyClass(classes, {"item_armor_jacket"}) && !result.modPackIds.contains(QStringLiteral("mod-q3-cpma"))) {
				result.modPackIds << QStringLiteral("mod-q3-cpma");
			}
		}
		return result;
	}

	// 4. idTech 2 maps (Quake, Hexen II, Half-Life, Quake II, Heretic II, SiN, Kingpin, Daikatana, SoF).
	if (document.format == LevelMapFormat::QuakeMap) {
		if (!headerPack.isEmpty() && levelGamePackForId(headerPack)) {
			result.gamePackId = headerPack;
			result.confidencePercent = 96;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected from map header.");
		} else if (hasAnyClass(classes, {"light_environment", "info_landmark", "multi_manager", "scripted_sequence", "func_wall_toggle", "func_bomb_target", "hostage_entity", "monster_headcrab", "monster_scientist"})) {
			result.gamePackId = QStringLiteral("halflife");
			result.confidencePercent = 96;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Half-Life (GoldSrc) entity classes.");
		} else if (hasAnyClass(classes, {"monster_archer", "monster_imp_fire", "monster_mummy", "monster_eidolon", "wp_weapon2", "brush_pushable", "puzzle_piece", "rider_path"})) {
			result.gamePackId = QStringLiteral("hexen2");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Hexen II entity classes.");
		} else if (hasAnyClass(classes, {"monster_plague_elf", "monster_gorgon", "monster_ssithra", "item_weapon_hellstaff", "item_weapon_redrain"})) {
			result.gamePackId = QStringLiteral("heretic2");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Heretic II entity classes.");
		} else if (hasAnyClass(classes, {"cast_punk", "cast_thug", "team_cash_spawn", "dm_cashspawn", "weapon_tommygun"})) {
			result.gamePackId = QStringLiteral("kingpin");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Kingpin entity classes.");
		} else if (hasAnyClass(classes, {"info_sidekick_superfly", "info_sidekick_mikiko", "monster_froginator", "monster_cambot"})) {
			result.gamePackId = QStringLiteral("daikatana");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Daikatana entity classes.");
		} else if (hasAnyClass(classes, {"m_x_mullins", "m_nyc_punk", "m_kos_grunt", "item_weapon_pistol1"})) {
			result.gamePackId = QStringLiteral("sof");
			result.confidencePercent = 95;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Soldier of Fortune entity classes.");
		} else if (hasAnyClass(classes, {"weapon_magnum", "monster_femmerc", "monster_merc", "weapon_heligun"})) {
			result.gamePackId = QStringLiteral("sin");
			result.confidencePercent = 94;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected SiN entity classes.");
		} else if (builtinEntityGameForMap(document) == BuiltinEntityGame::Quake2) {
			result.gamePackId = QStringLiteral("quake2");
			result.confidencePercent = 90;
			result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Quake II map target, classes, or texture folders.");
		} else {
			const QString hintKey = packIdForGameKey(!projectGameKey.isEmpty() ? projectGameKey : installationGameKey);
			LevelGamePack hintPack;
			if (!hintKey.isEmpty() && levelGamePackForId(hintKey, &hintPack) && hintPack.engineFamily == GameEngineFamily::IdTech2) {
				result.gamePackId = hintPack.id;
				result.confidencePercent = 82;
				result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Matched active project or installation game.");
			} else {
				result.gamePackId = QStringLiteral("quake");
				result.confidencePercent = 85;
				result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Detected Quake map format.");
			}
		}

		result.modPackIds = matchLevelModPacksForFolders(result.gamePackId, enabledFolders);
		if (result.gamePackId == QStringLiteral("quake")) {
			if (hasAnyClass(classes, {"hub_trigger_changelevel", "horde_manager", "info_horde_ammo", "info_horde_spawn", "info_monster_start", "info_player_horde"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-mg1"))) {
				result.modPackIds << QStringLiteral("mod-quake-mg1");
			}
			if ((hasAnyClass(classes, {"info_fog", "dynamiclight", "ambient_generic", "info_nav_point", "horde_manager", "func_bob", "func_explode", "func_toss"})
					|| mapHasPropertyKey(document, {"fog_density", "fog_color", "skyfog"}))
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-rerelease"))) {
				result.modPackIds << QStringLiteral("mod-quake-rerelease");
			}
			if (hasAnyClass(classes, {"func_breakable", "monster_ogre_marksman", "item_key_custom"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-progsdump"))) {
				result.modPackIds << QStringLiteral("mod-quake-progsdump");
			}
			if (hasAnyClass(classes, {"monster_drole", "monster_fumigator", "monster_golem", "monster_minotaur", "misc_textbook", "weapon_upgrade_ssg", "trigger_entitystate_on"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-ad"))) {
				result.modPackIds << QStringLiteral("mod-quake-ad");
			}
			if (hasAnyClass(classes, {"func_void", "target_autosave", "target_setskill", "target_lock", "trigger_timer"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-copper"))) {
				result.modPackIds << QStringLiteral("mod-quake-copper");
			}
			if (hasAnyClass(classes, {"monster_gremlin", "monster_scourge", "monster_armagon", "weapon_mjolnir", "weapon_laser_gun", "func_rotate_entity"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-hipnotic"))) {
				result.modPackIds << QStringLiteral("mod-quake-hipnotic");
			}
			if (hasAnyClass(classes, {"monster_wrath", "monster_eel", "monster_overlord", "func_new_plat", "func_earthquake", "item_lava_nails"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-rogue"))) {
				result.modPackIds << QStringLiteral("mod-quake-rogue");
			}
			if (hasAnyClass(classes, {"info_tfdetect", "info_tfgoal", "info_player_teamspawn"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-tf"))) {
				result.modPackIds << QStringLiteral("mod-quake-tf");
			}
			if (hasAnyClass(classes, {"item_flag_team1", "item_flag_team2", "item_artifact_rune1"})
				&& !result.modPackIds.contains(QStringLiteral("mod-quake-ctf"))) {
				result.modPackIds << QStringLiteral("mod-quake-ctf");
			}
		} else if (result.gamePackId == QStringLiteral("hexen2")) {
			if (hasAnyClass(classes, {"info_player_demoness", "monster_yakman", "monster_pentacles", "monster_snow_golem", "weather_snow"})
				&& !result.modPackIds.contains(QStringLiteral("mod-hexen2-portals"))) {
				result.modPackIds << QStringLiteral("mod-hexen2-portals");
			}
		} else if (result.gamePackId == QStringLiteral("halflife")) {
			if (hasAnyClass(classes, {"func_bomb_target", "func_buyzone", "hostage_entity", "info_vip_start"})
				&& !result.modPackIds.contains(QStringLiteral("mod-hl-cstrike"))) {
				result.modPackIds << QStringLiteral("mod-hl-cstrike");
			}
			if (hasAnyClass(classes, {"info_tfdetect", "info_tfgoal", "func_nobuild"})
				&& !result.modPackIds.contains(QStringLiteral("mod-hl-tfc"))) {
				result.modPackIds << QStringLiteral("mod-hl-tfc");
			}
			if (hasAnyClass(classes, {"dod_control_point", "info_player_allies", "info_player_axis"})
				&& !result.modPackIds.contains(QStringLiteral("mod-hl-dod"))) {
				result.modPackIds << QStringLiteral("mod-hl-dod");
			}
			if (hasAnyClass(classes, {"monster_gonome", "monster_pitdrone", "weapon_displacer", "weapon_shockrifle"})
				&& !result.modPackIds.contains(QStringLiteral("mod-hl-opfor"))) {
				result.modPackIds << QStringLiteral("mod-hl-opfor");
			}
			if (hasAnyClass(classes, {"monster_rosenberg", "monster_chumtoad", "monster_otis"})
				&& !result.modPackIds.contains(QStringLiteral("mod-hl-bshift"))) {
				result.modPackIds << QStringLiteral("mod-hl-bshift");
			}
		} else if (result.gamePackId == QStringLiteral("quake2")) {
			const bool hasMuffMode = hasAnyClass(classes, {"info_eyecam", "info_player_spectator", "horde_manager", "info_horde_spawn", "info_horde_boss", "trigger_horde_spawn"})
				|| mapHasPropertyKey(document, {"no_dm_spawnpads", "not_gametype", "ruleset"});
			if (hasMuffMode) {
				if (!result.modPackIds.contains(QStringLiteral("mod-q2-rerelease"))) {
					result.modPackIds << QStringLiteral("mod-q2-rerelease");
				}
				if (!result.modPackIds.contains(QStringLiteral("mod-q2-muffmode"))) {
					result.modPackIds << QStringLiteral("mod-q2-muffmode");
				}
			}
			if (hasAnyClass(classes, {"monster_arachnid", "monster_guncmdr", "monster_shambler", "monster_guardian", "trigger_flashlight", "target_poi", "target_autosave", "misc_flare", "func_eye"})
				&& !result.modPackIds.contains(QStringLiteral("mod-q2-rerelease"))) {
				result.modPackIds << QStringLiteral("mod-q2-rerelease");
			} else if (!hasMuffMode) {
				if (hasAnyClass(classes, {"monster_gekk", "monster_fixbot", "monster_gladb", "weapon_phalanx", "weapon_boomer", "item_quadfire"})
					&& !result.modPackIds.contains(QStringLiteral("mod-q2-xatrix"))) {
					result.modPackIds << QStringLiteral("mod-q2-xatrix");
				}
				if (hasAnyClass(classes, {"monster_stalker", "monster_carrier", "monster_widow", "weapon_proxlauncher", "weapon_etf_rifle", "func_force_wall"})
					&& !result.modPackIds.contains(QStringLiteral("mod-q2-rogue"))) {
					result.modPackIds << QStringLiteral("mod-q2-rogue");
				}
				if (hasAnyClass(classes, {"item_flag_team1", "item_flag_team2", "item_tech1", "misc_ctf_banner"})
					&& !result.modPackIds.contains(QStringLiteral("mod-q2-ctf"))) {
					result.modPackIds << QStringLiteral("mod-q2-ctf");
				}
			}
			if (hasAnyClass(classes, {"info_player_arena", "info_arena"}) && !hasMuffMode
				&& !result.modPackIds.contains(QStringLiteral("mod-q2-ra2"))) {
				result.modPackIds << QStringLiteral("mod-q2-ra2");
			}
			if (hasAnyClass(classes, {"monster_sentien", "monster_handler", "weapon_soniccannon"})
				&& !result.modPackIds.contains(QStringLiteral("mod-q2-zaero"))) {
				result.modPackIds << QStringLiteral("mod-q2-zaero");
			}
		}
		return result;
	}

	// Fallback when no map is open yet: use project or installation game key.
	const QString fallbackId = packIdForGameKey(!projectGameKey.isEmpty() ? projectGameKey : installationGameKey);
	if (!fallbackId.isEmpty()) {
		result.gamePackId = fallbackId;
		result.confidencePercent = 70;
		result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Matched active project or installation game.");
	} else {
		result.gamePackId = QStringLiteral("quake3");
		result.confidencePercent = 40;
		result.reason = QCoreApplication::translate("SlopStudioGamePacks", "Default level editor game pack.");
	}
	return result;
}

QString levelGamePackManifestKey()
{
	return QStringLiteral("levelGamePack");
}

QString levelModPacksManifestKey()
{
	return QStringLiteral("levelModPacks");
}

QString projectLevelGamePackId(const ProjectManifest& manifest)
{
	return normalizePackId(manifest.extraFields.value(levelGamePackManifestKey()).toString());
}

QStringList projectLevelModPackIds(const ProjectManifest& manifest)
{
	QStringList out;
	const QJsonValue val = manifest.extraFields.value(levelModPacksManifestKey());
	if (val.isArray()) {
		for (const QJsonValue& item : val.toArray()) {
			const QString id = normalizePackId(item.toString());
			if (!id.isEmpty() && !out.contains(id)) {
				out << id;
			}
		}
	}
	return out;
}

void setProjectLevelGamePack(ProjectManifest* manifest, const QString& gamePackId, const QStringList& modPackIds)
{
	if (!manifest) {
		return;
	}
	const QString normGame = normalizePackId(gamePackId);
	if (normGame.isEmpty()) {
		manifest->extraFields.remove(levelGamePackManifestKey());
	} else {
		manifest->extraFields.insert(levelGamePackManifestKey(), normGame);
	}
	QJsonArray mods;
	QSet<QString> seen;
	for (const QString& raw : modPackIds) {
		const QString id = normalizePackId(raw);
		if (!id.isEmpty() && !seen.contains(id)) {
			seen.insert(id);
			mods.append(id);
		}
	}
	if (mods.isEmpty()) {
		manifest->extraFields.remove(levelModPacksManifestKey());
	} else {
		manifest->extraFields.insert(levelModPacksManifestKey(), mods);
	}
}

bool loadCustomLevelPackFile(const QString& path, LevelGamePack* gameOut, LevelModPack* modOut, LevelPackKind* kindOut, QString* error)
{
	const auto fail = [error](const QString& message) {
		if (error) {
			*error = message;
		}
		return false;
	};
	const QFileInfo info(path);
	if (!info.isFile()) {
		return fail(QCoreApplication::translate("SlopStudioGamePacks", "Pack file not found: %1").arg(QDir::toNativeSeparators(path)));
	}
	if (info.size() > kMaxCustomPackFileBytes) {
		return fail(QCoreApplication::translate("SlopStudioGamePacks", "Pack file exceeds the 8 MiB limit: %1").arg(QDir::toNativeSeparators(path)));
	}
	QFile file(info.absoluteFilePath());
	if (!file.open(QIODevice::ReadOnly)) {
		return fail(QCoreApplication::translate("SlopStudioGamePacks", "Unable to read %1: %2").arg(QDir::toNativeSeparators(path), file.errorString()));
	}
	const QByteArray bytes = file.readAll();
	const QString baseDir = info.absolutePath();
	const auto resolveRelativePaths = [&baseDir](const QStringList& rawPaths) {
		QStringList resolved;
		for (const QString& raw : rawPaths) {
			if (raw.trimmed().isEmpty()) {
				continue;
			}
			const QFileInfo itemInfo(raw);
			resolved << QDir::cleanPath(itemInfo.isAbsolute() ? itemInfo.absoluteFilePath() : QDir(baseDir).absoluteFilePath(raw));
		}
		return resolved;
	};

	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
	if (doc.isObject()) {
		const QJsonObject root = doc.object();
		// TrenchBroom GameConfig.cfg parsed as JSON (has "fileformats" or "filesystem" without SlopStudio "kind").
		if (!root.contains(QStringLiteral("kind")) && (root.contains(QStringLiteral("fileformats")) || root.contains(QStringLiteral("filesystem")))) {
			LevelGamePack pack;
			pack.builtin = false;
			pack.sourcePath = info.absoluteFilePath();
			pack.displayName = root.value(QStringLiteral("name")).toString(info.completeBaseName()).trimmed();
			pack.shortName = pack.displayName;
			pack.id = normalizePackId(QStringLiteral("custom-") + pack.displayName);
			pack.engineFamily = GameEngineFamily::IdTech2;
			pack.mapFormat = LevelMapFormat::QuakeMap;
			pack.defaultDialect = LevelPackMapDialect::QuakeStandard;
			pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "Imported GameConfig");
			pack.description = QCoreApplication::translate("SlopStudioGamePacks", "Imported from TrenchBroom game configuration %1.").arg(info.fileName());
			const QJsonArray formats = root.value(QStringLiteral("fileformats")).toArray();
			for (const QJsonValue& fmtVal : formats) {
				const QString fmt = fmtVal.toObject().value(QStringLiteral("format")).toString().toLower();
				if (fmt.contains(QStringLiteral("quake3"))) {
					pack.engineFamily = GameEngineFamily::IdTech3;
					pack.mapFormat = LevelMapFormat::Quake3Map;
					pack.defaultDialect = LevelPackMapDialect::Quake3BrushDef;
					break;
				}
				if (fmt.contains(QStringLiteral("doom3"))) {
					pack.engineFamily = GameEngineFamily::IdTech4;
					pack.mapFormat = LevelMapFormat::Quake3Map;
					pack.defaultDialect = LevelPackMapDialect::IdTech4Version2;
					break;
				}
				if (fmt.contains(QStringLiteral("quake2"))) {
					pack.defaultDialect = LevelPackMapDialect::Quake2Standard;
					break;
				}
				if (fmt.contains(QStringLiteral("valve"))) {
					pack.defaultDialect = LevelPackMapDialect::QuakeValve220;
				}
			}
			const QJsonObject fs = root.value(QStringLiteral("filesystem")).toObject();
			pack.baseGameDirectory = fs.value(QStringLiteral("searchpath")).toString().trimmed();
			const QJsonObject entities = root.value(QStringLiteral("entities")).toObject();
			pack.externalDefinitionPaths = resolveRelativePaths(stringListFromJson(entities.value(QStringLiteral("definitions"))));
			const QJsonObject faceAttribs = root.value(QStringLiteral("faceattribs")).toObject();
			pack.surfaceFlags = parseMaterialFlagsJson(faceAttribs.value(QStringLiteral("surfaceflags")).toArray());
			pack.contentFlags = parseMaterialFlagsJson(faceAttribs.value(QStringLiteral("contentflags")).toArray());
			QString tagError;
			parseLevelFilterTags(root, info.absoluteFilePath(), &pack.filterTags, &tagError);
			pack.softBoundsExtent = pack.engineFamily == GameEngineFamily::IdTech3 || pack.engineFamily == GameEngineFamily::IdTech4 ? 65536.0 : 4096.0;
			if (gameOut) {
				*gameOut = std::move(pack);
			}
			if (kindOut) {
				*kindOut = LevelPackKind::Game;
			}
			return true;
		}

		// Native SlopStudio `.sloppack.json` format.
		const QString kindStr = root.value(QStringLiteral("kind")).toString(QStringLiteral("game")).trimmed().toLower();
		const QString id = normalizePackId(root.value(QStringLiteral("id")).toString(info.completeBaseName()));
		const QString displayName = root.value(QStringLiteral("displayName")).toString(root.value(QStringLiteral("name")).toString(id)).trimmed();
		if (id.isEmpty() || displayName.isEmpty()) {
			return fail(QCoreApplication::translate("SlopStudioGamePacks", "Custom pack %1 requires non-empty id and displayName.").arg(info.fileName()));
		}

		if (kindStr == QStringLiteral("mod")) {
			LevelModPack mod;
			mod.builtin = false;
			mod.sourcePath = info.absoluteFilePath();
			mod.id = id;
			mod.displayName = displayName;
			mod.shortName = root.value(QStringLiteral("shortName")).toString(displayName).trimmed();
			mod.parentGamePackIds = stringListFromJson(root.value(QStringLiteral("parentGamePacks")));
			if (mod.parentGamePackIds.isEmpty()) {
				mod.parentGamePackIds = stringListFromJson(root.value(QStringLiteral("parentGamePackIds")));
			}
			if (mod.parentGamePackIds.isEmpty()) {
				mod.parentGamePackIds = stringListFromJson(root.value(QStringLiteral("games")));
			}
			if (mod.parentGamePackIds.isEmpty()) {
				return fail(QCoreApplication::translate("SlopStudioGamePacks", "Mod pack %1 must list at least one parent game pack in parentGamePacks.").arg(info.fileName()));
			}
			mod.modDirectory = root.value(QStringLiteral("modDirectory")).toString().trimmed();
			mod.releaseYear = root.value(QStringLiteral("releaseYear")).toInt(0);
			mod.author = root.value(QStringLiteral("author")).toString().trimmed();
			mod.description = root.value(QStringLiteral("description")).toString().trimmed();
			mod.extraPackages = stringListFromJson(root.value(QStringLiteral("extraPackages")));
			mod.compilerExtraArguments = stringListFromJson(root.value(QStringLiteral("compilerExtraArguments")));
			mod.udmfNamespaceOverride = root.value(QStringLiteral("udmfNamespace")).toString().trimmed();
			mod.externalDefinitionPaths = resolveRelativePaths(stringListFromJson(root.value(QStringLiteral("entityDefinitions"))));
			if (root.contains(QStringLiteral("entities"))) {
				mod.customEntities = parseInlineEntitiesJson(root.value(QStringLiteral("entities")), info.absoluteFilePath());
			}
			if (root.contains(QStringLiteral("tags"))) {
				QString tagError;
				parseLevelFilterTags(root.value(QStringLiteral("tags")), info.absoluteFilePath(), &mod.extraFilterTags, &tagError);
			}
			mod.extraSurfaceFlags = parseMaterialFlagsJson(root.value(QStringLiteral("surfaceFlags")).toArray());
			mod.extraContentFlags = parseMaterialFlagsJson(root.value(QStringLiteral("contentFlags")).toArray());
			mod.extraDoomThingFlags = parseDoomFlagsJson(root.value(QStringLiteral("doomThingFlags")).toArray());
			mod.extraDoomLinedefFlags = parseDoomFlagsJson(root.value(QStringLiteral("doomLinedefFlags")).toArray());
			mod.extraDoomThings = parseDoomThingsJson(root.value(QStringLiteral("doomThings")).toArray(), mod.id);
			mod.extraDoomLineSpecials = parseDoomSpecialsJson(root.value(QStringLiteral("doomLineSpecials")).toArray(), mod.id);
			mod.extraDoomSectorSpecials = parseDoomSpecialsJson(root.value(QStringLiteral("doomSectorSpecials")).toArray(), mod.id);
			if (modOut) {
				*modOut = std::move(mod);
			}
			if (kindOut) {
				*kindOut = LevelPackKind::Mod;
			}
			return true;
		}

		LevelGamePack pack;
		pack.builtin = false;
		pack.sourcePath = info.absoluteFilePath();
		pack.id = id;
		pack.displayName = displayName;
		pack.shortName = root.value(QStringLiteral("shortName")).toString(displayName).trimmed();
		pack.engineFamily = gameEngineFamilyFromId(root.value(QStringLiteral("engineFamily")).toString(QStringLiteral("idtech2")));
		if (pack.engineFamily == GameEngineFamily::Unknown) {
			pack.engineFamily = GameEngineFamily::IdTech2;
		}
		pack.engineVariant = root.value(QStringLiteral("engineVariant")).toString(gameEngineFamilyDisplayName(pack.engineFamily));
		pack.releaseYear = root.value(QStringLiteral("releaseYear")).toInt(0);
		pack.developer = root.value(QStringLiteral("developer")).toString().trimmed();
		pack.description = root.value(QStringLiteral("description")).toString().trimmed();
		pack.gameKey = normalizePackId(root.value(QStringLiteral("gameKey")).toString(pack.id));
		pack.baseGameDirectory = root.value(QStringLiteral("baseGameDirectory")).toString().trimmed();
		pack.expectedPackages = stringListFromJson(root.value(QStringLiteral("expectedPackages")));
		pack.defaultMapMarker = root.value(QStringLiteral("defaultMapMarker")).toString(QStringLiteral("MAP01"));
		pack.udmfNamespace = root.value(QStringLiteral("udmfNamespace")).toString();
		pack.paletteId = root.value(QStringLiteral("paletteId")).toString();
		pack.defaultPlayerStartClass = root.value(QStringLiteral("defaultPlayerStartClass")).toString(QStringLiteral("info_player_start"));
		pack.mapHeaderComment = root.value(QStringLiteral("mapHeaderComment")).toString();
		if (!levelPackMapDialectFromId(root.value(QStringLiteral("defaultDialect")).toString(), &pack.defaultDialect)) {
			pack.defaultDialect = pack.engineFamily == GameEngineFamily::IdTech1 ? LevelPackMapDialect::DoomBinary
				: pack.engineFamily == GameEngineFamily::IdTech3 ? LevelPackMapDialect::Quake3BrushDef
				: pack.engineFamily == GameEngineFamily::IdTech4 ? LevelPackMapDialect::IdTech4Version2
				: LevelPackMapDialect::QuakeStandard;
		}
		pack.supportedDialects = {pack.defaultDialect};
		pack.mapFormat = pack.engineFamily == GameEngineFamily::IdTech1 ? LevelMapFormat::DoomWad
			: (pack.engineFamily == GameEngineFamily::IdTech3 || pack.engineFamily == GameEngineFamily::IdTech4) ? LevelMapFormat::Quake3Map
			: LevelMapFormat::QuakeMap;
		pack.softBoundsExtent = root.value(QStringLiteral("softBoundsExtent"))
									.toDouble(pack.engineFamily == GameEngineFamily::IdTech3 || pack.engineFamily == GameEngineFamily::IdTech4 ? 65536.0 : 4096.0);
		const QJsonObject mat = root.value(QStringLiteral("materials")).toObject();
		pack.materials.wall = mat.value(QStringLiteral("wall")).toString();
		pack.materials.floor = mat.value(QStringLiteral("floor")).toString();
		pack.materials.ceiling = mat.value(QStringLiteral("ceiling")).toString();
		pack.materials.caulk = mat.value(QStringLiteral("caulk")).toString();
		pack.materials.clip = mat.value(QStringLiteral("clip")).toString();
		pack.materials.trigger = mat.value(QStringLiteral("trigger")).toString();
		pack.materials.sky = mat.value(QStringLiteral("sky")).toString();
		pack.materials.defaultScale = mat.value(QStringLiteral("defaultScale")).toDouble(pack.engineFamily == GameEngineFamily::IdTech3 ? 0.5 : 1.0);
		const QJsonObject comp = root.value(QStringLiteral("compiler")).toObject();
		pack.compiler.compilerProfileId = comp.value(QStringLiteral("profileId")).toString();
		pack.compiler.extraArguments = stringListFromJson(comp.value(QStringLiteral("extraArguments")));
		pack.compiler.bspTargetFlag = comp.value(QStringLiteral("bspTargetFlag")).toString();
		pack.compiler.packageFormat = comp.value(QStringLiteral("packageFormat")).toString();
		pack.compiler.modDirectoryFlag = comp.value(QStringLiteral("modDirectoryFlag")).toString();
		pack.externalDefinitionPaths = resolveRelativePaths(stringListFromJson(root.value(QStringLiteral("entityDefinitions"))));
		if (root.contains(QStringLiteral("entities"))) {
			pack.customEntities = parseInlineEntitiesJson(root.value(QStringLiteral("entities")), info.absoluteFilePath());
		}
		if (root.contains(QStringLiteral("tags"))) {
			QString tagError;
			parseLevelFilterTags(root.value(QStringLiteral("tags")), info.absoluteFilePath(), &pack.filterTags, &tagError);
		}
		pack.surfaceFlags = parseMaterialFlagsJson(root.value(QStringLiteral("surfaceFlags")).toArray());
		pack.contentFlags = parseMaterialFlagsJson(root.value(QStringLiteral("contentFlags")).toArray());
		pack.doomThingFlags = parseDoomFlagsJson(root.value(QStringLiteral("doomThingFlags")).toArray());
		pack.doomLinedefFlags = parseDoomFlagsJson(root.value(QStringLiteral("doomLinedefFlags")).toArray());
		pack.doomThings = parseDoomThingsJson(root.value(QStringLiteral("doomThings")).toArray());
		pack.doomLineSpecials = parseDoomSpecialsJson(root.value(QStringLiteral("doomLineSpecials")).toArray());
		pack.doomSectorSpecials = parseDoomSpecialsJson(root.value(QStringLiteral("doomSectorSpecials")).toArray());
		if (gameOut) {
			*gameOut = std::move(pack);
		}
		if (kindOut) {
			*kindOut = LevelPackKind::Game;
		}
		return true;
	}

	// Non-strict TrenchBroom GameConfig.cfg (with // comments, bare identifiers, trailing commas):
	// reuse the TrenchBroom tag parser to verify and extract tags cleanly.
	LevelFilterTagSet tbTags;
	QString tbError;
	if (parseLevelFilterTagText(bytes, info.absoluteFilePath(), &tbTags, &tbError)) {
		LevelGamePack pack;
		pack.builtin = false;
		pack.sourcePath = info.absoluteFilePath();
		pack.displayName = info.completeBaseName();
		pack.shortName = pack.displayName;
		pack.id = normalizePackId(QStringLiteral("custom-") + pack.displayName);
		pack.engineFamily = GameEngineFamily::IdTech2;
		pack.engineVariant = QCoreApplication::translate("SlopStudioGamePacks", "TrenchBroom GameConfig");
		pack.description = QCoreApplication::translate("SlopStudioGamePacks", "Imported TrenchBroom game configuration %1.").arg(info.fileName());
		pack.mapFormat = LevelMapFormat::QuakeMap;
		pack.defaultDialect = LevelPackMapDialect::QuakeStandard;
		pack.supportedDialects = {LevelPackMapDialect::QuakeStandard, LevelPackMapDialect::QuakeValve220};
		pack.softBoundsExtent = 4096.0;
		pack.filterTags = std::move(tbTags);
		// Look beside the .cfg for .fgd/.def/.ent files.
		const QDir dir(baseDir);
		for (const QFileInfo& sibling : dir.entryInfoList({QStringLiteral("*.fgd"), QStringLiteral("*.def"), QStringLiteral("*.ent")}, QDir::Files, QDir::Name)) {
			pack.externalDefinitionPaths << sibling.absoluteFilePath();
		}
		if (gameOut) {
			*gameOut = std::move(pack);
		}
		if (kindOut) {
			*kindOut = LevelPackKind::Game;
		}
		return true;
	}

	return fail(QCoreApplication::translate("SlopStudioGamePacks", "Could not read %1 as a SlopStudio pack JSON or TrenchBroom GameConfig: %2")
					.arg(info.fileName(), parseError.errorString()));
}

void discoverCustomLevelPacks(const QStringList& searchPaths, QVector<LevelGamePack>* gamesOut, QVector<LevelModPack>* modsOut, QStringList* warnings)
{
	int loaded = 0;
	QSet<QString> seenFiles;
	const auto tryFile = [&](const QString& filePath) {
		if (loaded >= kMaxCustomPackFiles) {
			return;
		}
		const QString clean = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
		if (seenFiles.contains(clean)) {
			return;
		}
		seenFiles.insert(clean);
		LevelGamePack game;
		LevelModPack mod;
		LevelPackKind kind = LevelPackKind::Game;
		QString error;
		if (!loadCustomLevelPackFile(clean, &game, &mod, &kind, &error)) {
			if (warnings) {
				*warnings << error;
			}
			return;
		}
		++loaded;
		if (kind == LevelPackKind::Game && gamesOut) {
			gamesOut->push_back(std::move(game));
		} else if (kind == LevelPackKind::Mod && modsOut) {
			modsOut->push_back(std::move(mod));
		}
	};

	for (const QString& rawPath : searchPaths) {
		if (rawPath.trimmed().isEmpty()) {
			continue;
		}
		const QFileInfo info(rawPath);
		if (info.isFile()) {
			tryFile(info.absoluteFilePath());
			continue;
		}
		if (!info.isDir()) {
			continue;
		}
		QDirIterator it(info.absoluteFilePath(),
			{QStringLiteral("*.sloppack.json"), QStringLiteral("GameConfig.cfg")},
			QDir::Files,
			QDirIterator::Subdirectories);
		while (it.hasNext() && loaded < kMaxCustomPackFiles) {
			tryFile(it.next());
		}
	}
}

QJsonObject levelGamePackJson(const LevelGamePack& pack)
{
	QJsonArray dialects;
	for (const LevelPackMapDialect dialect : pack.supportedDialects) {
		dialects.append(levelPackMapDialectId(dialect));
	}
	QJsonObject object {
		{QStringLiteral("kind"), QStringLiteral("game")},
		{QStringLiteral("id"), pack.id},
		{QStringLiteral("displayName"), pack.displayName},
		{QStringLiteral("shortName"), pack.shortName},
		{QStringLiteral("engineFamily"), gameEngineFamilyId(pack.engineFamily)},
		{QStringLiteral("engineVariant"), pack.engineVariant},
		{QStringLiteral("releaseYear"), pack.releaseYear},
		{QStringLiteral("developer"), pack.developer},
		{QStringLiteral("description"), pack.description},
		{QStringLiteral("gameKey"), pack.gameKey},
		{QStringLiteral("baseGameDirectory"), pack.baseGameDirectory},
		{QStringLiteral("expectedPackages"), QJsonArray::fromStringList(pack.expectedPackages)},
		{QStringLiteral("defaultDialect"), levelPackMapDialectId(pack.defaultDialect)},
		{QStringLiteral("supportedDialects"), dialects},
		{QStringLiteral("defaultMapMarker"), pack.defaultMapMarker},
		{QStringLiteral("udmfNamespace"), pack.udmfNamespace},
		{QStringLiteral("paletteId"), pack.paletteId},
		{QStringLiteral("softBoundsExtent"), pack.softBoundsExtent},
		{QStringLiteral("defaultPlayerStartClass"), pack.defaultPlayerStartClass},
		{QStringLiteral("builtin"), pack.builtin},
		{QStringLiteral("materials"), QJsonObject {
			{QStringLiteral("wall"), pack.materials.wall},
			{QStringLiteral("floor"), pack.materials.floor},
			{QStringLiteral("ceiling"), pack.materials.ceiling},
			{QStringLiteral("caulk"), pack.materials.caulk},
			{QStringLiteral("clip"), pack.materials.clip},
			{QStringLiteral("playerClip"), pack.materials.playerClip},
			{QStringLiteral("monsterClip"), pack.materials.monsterClip},
			{QStringLiteral("trigger"), pack.materials.trigger},
			{QStringLiteral("skip"), pack.materials.skip},
			{QStringLiteral("hint"), pack.materials.hint},
			{QStringLiteral("nodraw"), pack.materials.nodraw},
			{QStringLiteral("visportal"), pack.materials.visportal},
			{QStringLiteral("sky"), pack.materials.sky},
			{QStringLiteral("defaultScale"), pack.materials.defaultScale},
		}},
		{QStringLiteral("compiler"), QJsonObject {
			{QStringLiteral("profileId"), pack.compiler.compilerProfileId},
			{QStringLiteral("extraArguments"), QJsonArray::fromStringList(pack.compiler.extraArguments)},
			{QStringLiteral("bspTargetFlag"), pack.compiler.bspTargetFlag},
			{QStringLiteral("packageFormat"), pack.compiler.packageFormat},
			{QStringLiteral("modDirectoryFlag"), pack.compiler.modDirectoryFlag},
		}},
		{QStringLiteral("playerHull"), QJsonObject {
			{QStringLiteral("mins"), QJsonArray {pack.playerHull.mins[0], pack.playerHull.mins[1], pack.playerHull.mins[2]}},
			{QStringLiteral("maxs"), QJsonArray {pack.playerHull.maxs[0], pack.playerHull.maxs[1], pack.playerHull.maxs[2]}},
			{QStringLiteral("eyeHeight"), pack.playerHull.eyeHeight},
		}},
		{QStringLiteral("filterTagCount"), static_cast<int>(pack.filterTags.tags.size())},
		{QStringLiteral("surfaceFlagCount"), static_cast<int>(pack.surfaceFlags.size())},
		{QStringLiteral("contentFlagCount"), static_cast<int>(pack.contentFlags.size())},
		{QStringLiteral("doomThingCount"), static_cast<int>(pack.doomThings.size())},
		{QStringLiteral("doomLineSpecialCount"), static_cast<int>(pack.doomLineSpecials.size())},
		{QStringLiteral("doomSectorSpecialCount"), static_cast<int>(pack.doomSectorSpecials.size())},
	};
	if (!pack.sourcePath.isEmpty()) {
		object.insert(QStringLiteral("sourcePath"), pack.sourcePath);
	}
	return object;
}

QJsonObject levelModPackJson(const LevelModPack& pack)
{
	QJsonObject object {
		{QStringLiteral("kind"), QStringLiteral("mod")},
		{QStringLiteral("id"), pack.id},
		{QStringLiteral("displayName"), pack.displayName},
		{QStringLiteral("shortName"), pack.shortName},
		{QStringLiteral("parentGamePacks"), QJsonArray::fromStringList(pack.parentGamePackIds)},
		{QStringLiteral("modDirectory"), pack.modDirectory},
		{QStringLiteral("releaseYear"), pack.releaseYear},
		{QStringLiteral("author"), pack.author},
		{QStringLiteral("description"), pack.description},
		{QStringLiteral("extraPackages"), QJsonArray::fromStringList(pack.extraPackages)},
		{QStringLiteral("compilerExtraArguments"), QJsonArray::fromStringList(pack.compilerExtraArguments)},
		{QStringLiteral("builtin"), pack.builtin},
		{QStringLiteral("extraDoomThingCount"), static_cast<int>(pack.extraDoomThings.size())},
		{QStringLiteral("extraDoomLineSpecialCount"), static_cast<int>(pack.extraDoomLineSpecials.size())},
		{QStringLiteral("extraDoomSectorSpecialCount"), static_cast<int>(pack.extraDoomSectorSpecials.size())},
		{QStringLiteral("extraFilterTagCount"), static_cast<int>(pack.extraFilterTags.tags.size())},
	};
	if (!pack.sourcePath.isEmpty()) {
		object.insert(QStringLiteral("sourcePath"), pack.sourcePath);
	}
	return object;
}

QJsonObject levelResolvedPackJson(const LevelResolvedPack& resolved, bool includeFullCatalogues)
{
	QJsonArray modsArray;
	for (const LevelModPack& mod : resolved.mods) {
		modsArray.append(levelModPackJson(mod));
	}
	QJsonObject object {
		{QStringLiteral("valid"), resolved.valid},
		{QStringLiteral("compositeDisplayName"), resolved.compositeDisplayName()},
		{QStringLiteral("badgeText"), resolved.badgeText()},
		{QStringLiteral("game"), levelGamePackJson(resolved.game)},
		{QStringLiteral("mods"), modsArray},
		{QStringLiteral("modDirectories"), QJsonArray::fromStringList(resolved.modDirectories)},
		{QStringLiteral("compilerExtraArguments"), QJsonArray::fromStringList(resolved.compilerExtraArguments)},
		{QStringLiteral("udmfNamespace"), resolved.udmfNamespace},
		{QStringLiteral("entityClassCount"), static_cast<int>(resolved.entities.classes.size())},
		{QStringLiteral("pointClassCount"), resolved.entities.pointClassCount},
		{QStringLiteral("brushClassCount"), resolved.entities.brushClassCount},
		{QStringLiteral("filterTagCount"), static_cast<int>(resolved.filterTags.tags.size())},
		{QStringLiteral("surfaceFlagCount"), static_cast<int>(resolved.surfaceFlags.size())},
		{QStringLiteral("contentFlagCount"), static_cast<int>(resolved.contentFlags.size())},
		{QStringLiteral("doomThingCount"), static_cast<int>(resolved.doomThings.size())},
		{QStringLiteral("doomLineSpecialCount"), static_cast<int>(resolved.doomLineSpecials.size())},
		{QStringLiteral("doomSectorSpecialCount"), static_cast<int>(resolved.doomSectorSpecials.size())},
		{QStringLiteral("warnings"), QJsonArray::fromStringList(resolved.warnings)},
	};
	if (includeFullCatalogues) {
		object.insert(QStringLiteral("entities"), entityDefinitionCatalogueJson(resolved.entities));
		object.insert(QStringLiteral("tags"), filterTagsJson(resolved.filterTags));
		QJsonArray surf;
		for (const MaterialFlagDescriptor& flag : resolved.surfaceFlags) {
			surf.append(materialFlagJson(flag));
		}
		object.insert(QStringLiteral("surfaceFlags"), surf);
		QJsonArray cont;
		for (const MaterialFlagDescriptor& flag : resolved.contentFlags) {
			cont.append(materialFlagJson(flag));
		}
		object.insert(QStringLiteral("contentFlags"), cont);
		QJsonArray dThings;
		for (const LevelPackDoomThing& thing : resolved.doomThings) {
			dThings.append(doomThingJson(thing));
		}
		object.insert(QStringLiteral("doomThings"), dThings);
		QJsonArray dLines;
		for (const LevelPackDoomSpecial& special : resolved.doomLineSpecials) {
			dLines.append(doomSpecialJson(special));
		}
		object.insert(QStringLiteral("doomLineSpecials"), dLines);
		QJsonArray dSectors;
		for (const LevelPackDoomSpecial& special : resolved.doomSectorSpecials) {
			dSectors.append(doomSpecialJson(special));
		}
		object.insert(QStringLiteral("doomSectorSpecials"), dSectors);
		QJsonArray dThingFlags;
		for (const LevelPackFlagBit& bit : resolved.doomThingFlags) {
			dThingFlags.append(flagBitJson(bit));
		}
		object.insert(QStringLiteral("doomThingFlags"), dThingFlags);
		QJsonArray dLineFlags;
		for (const LevelPackFlagBit& bit : resolved.doomLinedefFlags) {
			dLineFlags.append(flagBitJson(bit));
		}
		object.insert(QStringLiteral("doomLinedefFlags"), dLineFlags);
	}
	return object;
}

QByteArray exportLevelPackJson(const LevelResolvedPack& resolved)
{
	return QJsonDocument(levelResolvedPackJson(resolved, true)).toJson(QJsonDocument::Indented);
}

QString exportLevelPackFgd(const LevelResolvedPack& resolved)
{
	QString out;
	out += QStringLiteral("// Generated by SlopStudio Game & Mod Packs\n");
	out += QStringLiteral("// Pack: %1\n\n").arg(resolved.compositeDisplayName());
	for (const EntityClassDefinition& def : resolved.entities.classes) {
		if (def.kind == EntityClassKind::Base) {
			continue;
		}
		out += def.kind == EntityClassKind::Point ? QStringLiteral("@PointClass") : QStringLiteral("@SolidClass");
		if (def.hasColor) {
			out += QStringLiteral(" color(%1 %2 %3)").arg(def.color[0]).arg(def.color[1]).arg(def.color[2]);
		}
		if (def.kind == EntityClassKind::Point && def.hasSize) {
			out += QStringLiteral(" size(%1 %2 %3, %4 %5 %6)")
					   .arg(def.mins[0])
					   .arg(def.mins[1])
					   .arg(def.mins[2])
					   .arg(def.maxs[0])
					   .arg(def.maxs[1])
					   .arg(def.maxs[2]);
		}
		if (!def.modelHint.isEmpty()) {
			out += QStringLiteral(" model({ \"path\": \"%1\" })").arg(fgdEscaped(def.modelHint));
		}
		out += QStringLiteral(" = %1 : \"%2\"\n[\n").arg(def.className, fgdEscaped(def.description));
		for (const EntityKeyDefinition& key : def.keys) {
			const QString typeStr = fgdKeyType(key.type);
			out += QStringLiteral("\t%1(%2) : \"%3\"").arg(key.key, typeStr, fgdEscaped(key.description.isEmpty() ? key.key : key.description));
			if (!key.defaultValue.isEmpty()) {
				const bool numericType = key.type == EntityKeyType::Integer || key.type == EntityKeyType::Real || key.type == EntityKeyType::Boolean
					|| key.type == EntityKeyType::Choices || key.type == EntityKeyType::Flags;
				const bool numeric = numericType && isNumericLiteral(key.defaultValue);
				out += numeric ? QStringLiteral(" : %1").arg(key.defaultValue) : QStringLiteral(" : \"%1\"").arg(fgdEscaped(key.defaultValue));
			}
			if ((key.type == EntityKeyType::Choices || key.type == EntityKeyType::Flags) && !key.choices.isEmpty()) {
				out += QStringLiteral(" =\n\t[\n");
				for (const EntityKeyChoice& choice : key.choices) {
					const QString valExpr = isNumericLiteral(choice.value)
						? choice.value
						: QStringLiteral("\"%1\"").arg(fgdEscaped(choice.value));
					if (key.type == EntityKeyType::Flags) {
						out += QStringLiteral("\t\t%1 : \"%2\" : 0\n").arg(valExpr, fgdEscaped(choice.label));
					} else {
						out += QStringLiteral("\t\t%1 : \"%2\"\n").arg(valExpr, fgdEscaped(choice.label));
					}
				}
				out += QStringLiteral("\t]");
			}
			out += QLatin1Char('\n');
		}
		if (!def.spawnflags.isEmpty()) {
			out += QStringLiteral("\tspawnflags(flags) =\n\t[\n");
			for (const EntitySpawnflagDefinition& flag : def.spawnflags) {
				const quint32 mask = flag.bit >= 0 && flag.bit < 32 ? (1u << static_cast<unsigned>(flag.bit)) : 0u;
				out += QStringLiteral("\t\t%1 : \"%2\" : %3\n")
						   .arg(mask)
						   .arg(fgdEscaped(flag.description.isEmpty() ? flag.name : flag.name + QStringLiteral(" - ") + flag.description))
						   .arg(flag.defaultOn ? 1 : 0);
			}
			out += QStringLiteral("\t]\n");
		}
		out += QStringLiteral("]\n\n");
	}
	return out;
}

QString exportLevelPackDef(const LevelResolvedPack& resolved)
{
	QString out;
	out += QStringLiteral("// Generated by SlopStudio Game & Mod Packs\n");
	out += QStringLiteral("// Pack: %1\n\n").arg(resolved.compositeDisplayName());
	if (resolved.game.engineFamily == GameEngineFamily::IdTech4) {
		for (const EntityClassDefinition& def : resolved.entities.classes) {
			if (def.kind == EntityClassKind::Base) {
				continue;
			}
			const double r = def.hasColor ? def.color[0] / 255.0 : 0.8;
			const double g = def.hasColor ? def.color[1] / 255.0 : 0.8;
			const double b = def.hasColor ? def.color[2] / 255.0 : 0.8;
			out += QStringLiteral("entityDef %1 {\n").arg(def.className);
			out += QStringLiteral("\t\"editor_color\"\t\"%1 %2 %3\"\n").arg(r, 0, 'f', 2).arg(g, 0, 'f', 2).arg(b, 0, 'f', 2);
			if (def.kind == EntityClassKind::Point && def.hasSize) {
				out += QStringLiteral("\t\"editor_mins\"\t\"%1 %2 %3\"\n").arg(def.mins[0]).arg(def.mins[1]).arg(def.mins[2]);
				out += QStringLiteral("\t\"editor_maxs\"\t\"%1 %2 %3\"\n").arg(def.maxs[0]).arg(def.maxs[1]).arg(def.maxs[2]);
			} else {
				out += QStringLiteral("\t\"editor_mins\"\t\"?\"\n\t\"editor_maxs\"\t\"?\"\n");
			}
			if (!def.description.isEmpty()) {
				out += QStringLiteral("\t\"editor_usage\"\t\"%1\"\n").arg(fgdEscaped(def.description));
			}
			if (!def.spawnClass.isEmpty()) {
				out += QStringLiteral("\t\"spawnclass\"\t\"%1\"\n").arg(fgdEscaped(def.spawnClass));
			}
			if (!def.scriptObject.isEmpty()) {
				out += QStringLiteral("\t\"scriptobject\"\t\"%1\"\n").arg(fgdEscaped(def.scriptObject));
			}
			if (!def.defaultMaterial.isEmpty()) {
				out += QStringLiteral("\t\"editor_material\"\t\"%1\"\n").arg(fgdEscaped(def.defaultMaterial));
			}
			if (!def.modelHint.isEmpty()) {
				out += QStringLiteral("\t\"model\"\t\"%1\"\n").arg(fgdEscaped(def.modelHint));
			}
			for (const EntityKeyDefinition& key : def.keys) {
				QString desc = key.description;
				if (!key.choices.isEmpty()) {
					QStringList opts;
					for (const EntityKeyChoice& choice : key.choices) {
						opts << QStringLiteral("%1=%2").arg(choice.value, choice.label);
					}
					desc = desc.isEmpty() ? opts.join(QStringLiteral(", ")) : QStringLiteral("%1 (%2)").arg(desc, opts.join(QStringLiteral(", ")));
				}
				out += QStringLiteral("\t\"%1 %2\"\t\"%3\"\n").arg(idTech4EditorKeyPrefix(key.type), key.key, fgdEscaped(desc));
				if (!key.defaultValue.isEmpty()) {
					out += QStringLiteral("\t\"%1\"\t\"%2\"\n").arg(key.key, fgdEscaped(key.defaultValue));
				}
			}
			out += QStringLiteral("}\n\n");
		}
		return out;
	}
	for (const EntityClassDefinition& def : resolved.entities.classes) {
		if (def.kind == EntityClassKind::Base) {
			continue;
		}
		const double r = def.hasColor ? def.color[0] / 255.0 : 0.8;
		const double g = def.hasColor ? def.color[1] / 255.0 : 0.8;
		const double b = def.hasColor ? def.color[2] / 255.0 : 0.8;
		out += QStringLiteral("/*QUAKED %1 (%2 %3 %4) ")
				   .arg(def.className)
				   .arg(r, 0, 'f', 2)
				   .arg(g, 0, 'f', 2)
				   .arg(b, 0, 'f', 2);
		if (def.kind == EntityClassKind::Point && def.hasSize) {
			out += QStringLiteral("(%1 %2 %3) (%4 %5 %6)")
					   .arg(def.mins[0])
					   .arg(def.mins[1])
					   .arg(def.mins[2])
					   .arg(def.maxs[0])
					   .arg(def.maxs[1])
					   .arg(def.maxs[2]);
		} else {
			out += QStringLiteral("?");
		}
		int maxBit = -1;
		QHash<int, QString> flagByBit;
		for (const EntitySpawnflagDefinition& flag : def.spawnflags) {
			if (flag.bit >= 0 && flag.bit < 8) {
				maxBit = std::max(maxBit, flag.bit);
				flagByBit.insert(flag.bit, flag.name);
			}
		}
		for (int bit = 0; bit <= maxBit; ++bit) {
			out += QLatin1Char(' ') + flagByBit.value(bit, QStringLiteral("x"));
		}
		out += QLatin1Char('\n');
		if (!def.description.isEmpty()) {
			out += def.description + QLatin1Char('\n');
		}
		for (const EntityKeyDefinition& key : def.keys) {
			out += QStringLiteral("\"%1\" %2").arg(key.key, key.description);
			if (!key.defaultValue.isEmpty()) {
				out += QStringLiteral(" (default %1)").arg(key.defaultValue);
			}
			if (!key.choices.isEmpty()) {
				QStringList opts;
				for (const EntityKeyChoice& choice : key.choices) {
					opts << QStringLiteral("%1=%2").arg(choice.value, choice.label);
				}
				out += QStringLiteral(" [%1]").arg(opts.join(QStringLiteral(", ")));
			}
			out += QLatin1Char('\n');
		}
		for (const EntitySpawnflagDefinition& flag : def.spawnflags) {
			if (flag.bit >= 8 && flag.bit < 32) {
				out += QStringLiteral("spawnflag %1 (%2): %3\n").arg(1u << static_cast<unsigned>(flag.bit)).arg(flag.name, flag.description);
			}
		}
		out += QStringLiteral("*/\n\n");
	}
	return out;
}

QStringList levelResolvedPackSummaryLines(const LevelResolvedPack& resolved)
{
	QStringList lines;
	if (!resolved.valid) {
		lines << QCoreApplication::translate("SlopStudioGamePacks", "No game pack resolved.");
		return lines;
	}
	lines << QCoreApplication::translate("SlopStudioGamePacks", "Pack: %1").arg(resolved.compositeDisplayName());
	lines << QCoreApplication::translate("SlopStudioGamePacks", "Engine: %1 (%2)")
				 .arg(gameEngineFamilyDisplayName(resolved.game.engineFamily), resolved.game.engineVariant);
	lines << QCoreApplication::translate("SlopStudioGamePacks", "Map dialect: %1").arg(levelPackMapDialectDisplayName(resolved.game.defaultDialect));
	if (!resolved.game.baseGameDirectory.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioGamePacks", "Base folder: %1").arg(resolved.game.baseGameDirectory);
	}
	if (!resolved.modDirectories.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioGamePacks", "Mod folders: %1").arg(resolved.modDirectories.join(QStringLiteral(", ")));
	}
	if (!resolved.game.compiler.compilerProfileId.isEmpty()) {
		QString comp = resolved.game.compiler.compilerProfileId;
		if (!resolved.compilerExtraArguments.isEmpty()) {
			comp += QStringLiteral(" (%1)").arg(resolved.compilerExtraArguments.join(QLatin1Char(' ')));
		}
		lines << QCoreApplication::translate("SlopStudioGamePacks", "Compiler: %1").arg(comp);
	}
	if (resolved.game.engineFamily == GameEngineFamily::IdTech1) {
		lines << QCoreApplication::translate("SlopStudioGamePacks", "Catalogues: %1 things, %2 linedef specials, %3 sector specials")
					 .arg(resolved.doomThings.size())
					 .arg(resolved.doomLineSpecials.size())
					 .arg(resolved.doomSectorSpecials.size());
	} else {
		lines << QCoreApplication::translate("SlopStudioGamePacks", "Entities: %1 classes (%2 point, %3 brush)")
					 .arg(resolved.entities.classes.size())
					 .arg(resolved.entities.pointClassCount)
					 .arg(resolved.entities.brushClassCount);
	}
	if (!resolved.filterTags.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioGamePacks", "Smart tags: %1").arg(resolved.filterTags.tags.size());
	}
	if (!resolved.surfaceFlags.isEmpty() || !resolved.contentFlags.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioGamePacks", "Face flags: %1 surface, %2 content")
					 .arg(resolved.surfaceFlags.size())
					 .arg(resolved.contentFlags.size());
	}
	return lines;
}

} // namespace slopstudio
