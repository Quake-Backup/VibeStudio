#pragma once

// Scans an open package (and optional base packages underneath it) for visual
// effects scripts across Doom 3 (.fx, .prt), Quake 4 BSE (effects/*.fx),
// Raven / Call of Duty (.efx), and later idTech 3 (.particle) systems.

#include "core/fx_model.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace slopstudio {

class PackageArchiveReader;

struct FxLibraryScript {
	QString virtualPath;
	QString filePath; // non-empty for loose files
	FxSystem system = FxSystem::Unknown;
	bool base = false;
	QString text;
	QVector<FxDiagnostic> diagnostics;
};

struct FxLibraryEntry {
	QString name;
	QString canonicalName;
	FxSystem system = FxSystem::Unknown;
	int scriptIndex = -1;
	int effectIndex = -1;
	QString sourcePath;
	bool base = false;
	bool shadowed = false;
	int stageCount = 0;
	double cycleSeconds = 1.0;
	int errorCount = 0;
	int warningCount = 0;
	QStringList materials;
	QStringList models;
	QStringList sounds;
	FxDefinition definition;
};

struct FxLibraryScanOptions {
	int maxFiles = 2048;
	qint64 maxFileBytes = 4LL * 1024 * 1024;
	qint64 maxTotalBytes = 64LL * 1024 * 1024;
	std::function<bool()> cancelled;
};

struct FxLibrary {
	QVector<FxLibraryScript> scripts;
	QVector<FxLibraryEntry> entries;
	QStringList warnings;
	bool complete = true;
	bool cancelled = false;

	[[nodiscard]] const FxLibraryEntry* findWinner(const QString& name, FxSystem system = FxSystem::Unknown) const;
	[[nodiscard]] QVector<const FxLibraryEntry*> winners() const;
	[[nodiscard]] bool isEmpty() const { return entries.isEmpty(); }
};

[[nodiscard]] bool isFxScriptVirtualPath(const QString& virtualPath);
[[nodiscard]] FxLibrary scanFxLibrary(const PackageArchiveReader& reader, const FxLibraryScanOptions& options = {});
[[nodiscard]] FxLibrary scanLooseFxFile(const QString& filePath, QString* error = nullptr);
// Where "Override in Package" places a copy of a base FX script so the game loads it cleanly.
[[nodiscard]] QString fxOverrideVirtualPath(const FxLibraryEntry& entry);

} // namespace slopstudio
