#pragma once

// Internal builders and shared row tables for built-in idTech 1-4 game and mod
// packs (core/level_game_packs*.cpp). Not installed as public API.

#include "core/level_game_packs.h"

#include <cstddef>
#include <span>

namespace slopstudio::detail {

struct PackRgb {
	float red = 0.0f;
	float green = 0.0f;
	float blue = 0.0f;
};

struct PackBox {
	float mins[3] = {};
	float maxs[3] = {};
};

enum class PackEntityRowKind {
	Class,
	Extend,       // Overlay extra keys/flags/defaults onto an existing class (mods).
	ExtendPrefix, // Overlay extra keys/flags/defaults onto all classes matching comma-separated prefixes ("*" = all non-worldspawn).
	Key,
	Choice,
	Default,
	Flag,
	Shared,
	SpawnClass,
	ScriptObject,
	EditorFlags,
};

struct PackEntityRow {
	PackEntityRowKind kind = PackEntityRowKind::Class;
	const char* name = "";
	const char* text = "";
	const char* value = "";
	EntityClassKind classKind = EntityClassKind::Unknown;
	EntityKeyType type = EntityKeyType::String;
	bool required = false;
	int bit = 0;
	PackRgb color;
	PackBox box;
	const PackEntityRow* rows = nullptr;
	std::size_t rowCount = 0;
};

constexpr PackEntityRow packPoint(const char* name, PackRgb color, PackBox box, const char* description, const char* model = "")
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Class;
	row.classKind = EntityClassKind::Point;
	row.name = name;
	row.text = description;
	row.value = model;
	row.color = color;
	row.box = box;
	return row;
}

constexpr PackEntityRow packBrush(const char* name, PackRgb color, const char* description)
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Class;
	row.classKind = EntityClassKind::Brush;
	row.name = name;
	row.text = description;
	row.color = color;
	return row;
}

constexpr PackEntityRow packExtend(const char* name, const char* description = "")
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Extend;
	row.name = name;
	row.text = description;
	return row;
}

constexpr PackEntityRow packExtendPrefix(const char* prefixes, const char* description = "")
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::ExtendPrefix;
	row.name = prefixes;
	row.text = description;
	return row;
}

constexpr PackEntityRow packKey(const char* name, EntityKeyType type, const char* defaultValue, const char* description)
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Key;
	row.name = name;
	row.type = type;
	row.value = defaultValue;
	row.text = description;
	return row;
}

constexpr PackEntityRow packNeeds(const char* name, EntityKeyType type, const char* description)
{
	PackEntityRow row = packKey(name, type, "", description);
	row.required = true;
	return row;
}

constexpr PackEntityRow packChoice(const char* value, const char* label)
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Choice;
	row.name = value;
	row.text = label;
	return row;
}

constexpr PackEntityRow packDefault(const char* name, const char* value)
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Default;
	row.name = name;
	row.value = value;
	return row;
}

constexpr PackEntityRow packFlag(int bit, const char* name, const char* description)
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Flag;
	row.bit = bit;
	row.name = name;
	row.text = description;
	return row;
}

template <std::size_t Count>
constexpr PackEntityRow packUses(const PackEntityRow (&rows)[Count])
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::Shared;
	row.rows = rows;
	row.rowCount = Count;
	return row;
}

constexpr PackEntityRow packSpawnClass(const char* spawnClass, const char* defaultMaterial = "")
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::SpawnClass;
	row.name = spawnClass;
	row.value = defaultMaterial;
	return row;
}

constexpr PackEntityRow packScriptObject(const char* scriptObject)
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::ScriptObject;
	row.name = scriptObject;
	return row;
}

constexpr PackEntityRow packEditorFlags(quint32 flags)
{
	PackEntityRow row;
	row.kind = PackEntityRowKind::EditorFlags;
	row.bit = static_cast<int>(flags);
	return row;
}

struct PackTagSpec {
	const char* name;
	LevelFilterTagMatch match;
	const char* patterns; // comma-separated patterns or flag names
	const char* texture = "";
};

struct PackFlagSpec {
	quint32 bit;
	const char* id;
	const char* label;
	const char* description;
};

struct PackDoomThingSpec {
	int type;
	const char* name;
	const char* category;
	int radius;
	int height;
	int r;
	int g;
	int b;
	const char* description;
};

struct PackDoomSpecialSpec {
	int number;
	const char* name;
	const char* category;
	const char* description;
	const char* arg0 = "";
	const char* arg1 = "";
	const char* arg2 = "";
	const char* arg3 = "";
	const char* arg4 = "";
};

// Translates a row table and applies it onto `catalogue`, either adding new
// classes or extending existing ones (for mod packs). `context` is the Qt
// translation context ("SlopStudioGamePacks").
void applyPackEntityRows(EntityDefinitionCatalogue* catalogue, std::span<const PackEntityRow> rows, const QString& sourcePath,
	EntityDefinitionFormat sourceFormat = EntityDefinitionFormat::Unknown);

// Helper builders for tags, flags, and idTech 1 tables.
LevelFilterTagSet makePackFilterTags(std::span<const PackTagSpec> specs, const QString& source);
QVector<MaterialFlagDescriptor> makePackMaterialFlags(std::span<const PackFlagSpec> specs);
QVector<LevelPackFlagBit> makePackDoomFlags(std::span<const PackFlagSpec> specs);
QVector<LevelPackDoomThing> makePackDoomThings(std::span<const PackDoomThingSpec> specs, const QString& sourcePackId = {});
QVector<LevelPackDoomSpecial> makePackDoomSpecials(std::span<const PackDoomSpecialSpec> specs, const QString& sourcePackId = {});

// Per-generation game & mod pack builders.
void appendIdTech1GamePacks(QVector<LevelGamePack>* games);
void appendIdTech1ModPacks(QVector<LevelModPack>* mods);

void appendIdTech2GamePacks(QVector<LevelGamePack>* games);
void appendIdTech2ModPacks(QVector<LevelModPack>* mods);
bool buildIdTech2GameEntities(const QString& gamePackId, EntityDefinitionCatalogue* out);
bool applyIdTech2ModEntities(const QString& modPackId, EntityDefinitionCatalogue* into);

void appendIdTech3GamePacks(QVector<LevelGamePack>* games);
void appendIdTech3ModPacks(QVector<LevelModPack>* mods);
bool buildIdTech3GameEntities(const QString& gamePackId, EntityDefinitionCatalogue* out);
bool applyIdTech3ModEntities(const QString& modPackId, EntityDefinitionCatalogue* into);

void appendIdTech4GamePacks(QVector<LevelGamePack>* games);
void appendIdTech4ModPacks(QVector<LevelModPack>* mods);
bool buildIdTech4GameEntities(const QString& gamePackId, EntityDefinitionCatalogue* out);
bool applyIdTech4ModEntities(const QString& modPackId, EntityDefinitionCatalogue* into);

} // namespace slopstudio::detail
