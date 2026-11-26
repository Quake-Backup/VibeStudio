#pragma once

#include "core/level_map.h"

namespace slopstudio::detail {
// Remap the copied entities' namespace properties as one set against the
// destination. Original entities and unrelated properties remain unchanged.
void makeLevelMapCopiesUnique(const QVector<LevelMapEntity>& destination, QVector<LevelMapEntity>* copies);
QString makeLevelMapNameUnique(const QVector<LevelMapEntity>& destination, const QString& proposed);

// idTech4 needs every entity's `name` to be unique, so copies always get one:
// a copy whose name is taken (or that has none) is renamed after its name or
// class with the lowest free number, a `model` key that named the copy's own
// brush model follows, and `target`/`bind` keys among the copies that pointed
// at a renamed copy point at its new name. Keys that point outside the copied
// set are left alone. Names compare without case, as the game finds them.
void makeLevelMapIdTech4NamesUnique(const QVector<LevelMapEntity>& destination, QVector<LevelMapEntity>* copies);
// A name not yet used by any entity of `destination`, made from `proposed`
// (or `fallbackClass` when that is empty) as above.
QString makeLevelMapIdTech4NameUnique(const QVector<LevelMapEntity>& destination, const QString& proposed, const QString& fallbackClass = {});
} // namespace slopstudio::detail
