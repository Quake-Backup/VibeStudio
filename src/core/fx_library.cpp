#include "core/fx_library.h"

#include "core/fx_script.h"
#include "core/package_archive.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QHash>

#include <algorithm>

namespace slopstudio {

namespace {

bool isBaseLayer(const QString& sourceId)
{
	return sourceId.startsWith(QStringLiteral("base:"));
}

QString entryKey(FxSystem system, const QString& canonicalName)
{
	return fxSystemId(system) + QLatin1Char('|') + canonicalName;
}

} // namespace

bool isFxScriptVirtualPath(const QString& virtualPath)
{
	QString p = virtualPath.trimmed().toLower();
	p.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (p.startsWith(QLatin1Char('/'))) {
		p.remove(0, 1);
	}
	if (p.endsWith(QStringLiteral(".fx")) || p.endsWith(QStringLiteral(".efx")) || p.endsWith(QStringLiteral(".particle"))) {
		return true;
	}
	// Distinguish Doom 3 particle declarations (`particles/*.prt`) from BSP portal files (`maps/*.prt`).
	if (p.endsWith(QStringLiteral(".prt"))) {
		return p.startsWith(QStringLiteral("particles/")) || p.contains(QStringLiteral("/particles/"));
	}
	return false;
}

const FxLibraryEntry* FxLibrary::findWinner(const QString& name, FxSystem system) const
{
	const QString canon = fxCanonicalName(name);
	const FxLibraryEntry* fallback = nullptr;
	for (const FxLibraryEntry& entry : entries) {
		if (entry.shadowed) {
			continue;
		}
		if (entry.canonicalName == canon) {
			if (system == FxSystem::Unknown || entry.system == system) {
				return &entry;
			}
			if (!fallback) {
				fallback = &entry;
			}
		}
	}
	// Try matching without extension (e.g. `barrel_fireball.prt` vs `barrel_fireball`).
	QString stem = canon;
	const qsizetype dot = stem.lastIndexOf(QLatin1Char('.'));
	if (dot > stem.lastIndexOf(QLatin1Char('/'))) {
		stem.truncate(dot);
		for (const FxLibraryEntry& entry : entries) {
			if (entry.shadowed) {
				continue;
			}
			QString eStem = entry.canonicalName;
			const qsizetype eDot = eStem.lastIndexOf(QLatin1Char('.'));
			if (eDot > eStem.lastIndexOf(QLatin1Char('/'))) {
				eStem.truncate(eDot);
			}
			if (eStem == stem && (system == FxSystem::Unknown || entry.system == system)) {
				return &entry;
			}
		}
	}
	return fallback;
}

QVector<const FxLibraryEntry*> FxLibrary::winners() const
{
	QVector<const FxLibraryEntry*> out;
	out.reserve(entries.size());
	for (const FxLibraryEntry& entry : entries) {
		if (!entry.shadowed) {
			out.push_back(&entry);
		}
	}
	return out;
}

FxLibrary scanFxLibrary(const PackageArchiveReader& reader, const FxLibraryScanOptions& options)
{
	FxLibrary library;
	struct Candidate {
		qsizetype entryIndex = -1;
		QString path;
		bool base = false;
	};
	QVector<Candidate> candidates;
	const QVector<PackageEntry>& pkgEntries = reader.entries();
	for (qsizetype i = 0; i < pkgEntries.size(); ++i) {
		const PackageEntry& pe = pkgEntries.at(i);
		if (pe.kind == PackageEntryKind::Directory) {
			continue;
		}
		if (!isFxScriptVirtualPath(pe.virtualPath)) {
			continue;
		}
		candidates.push_back({i, pe.virtualPath, isBaseLayer(pe.layerId)});
	}
	// Package entries before base entries so the package overrides base decls;
	// sorted case-insensitively within each layer.
	std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
		if (a.base != b.base) {
			return !a.base && b.base;
		}
		return a.path.compare(b.path, Qt::CaseInsensitive) < 0;
	});

	qint64 totalBytes = 0;
	QHash<QString, int> winnerByKey;

	for (const Candidate& cand : candidates) {
		if (options.cancelled && options.cancelled()) {
			library.cancelled = true;
			library.complete = false;
			break;
		}
		if (library.scripts.size() >= options.maxFiles) {
			library.complete = false;
			library.warnings << QCoreApplication::translate("SlopStudioFxLibrary",
				"Stopped scanning FX scripts after reaching the %1-file limit.").arg(options.maxFiles);
			break;
		}
		const PackageEntry& pe = pkgEntries.at(cand.entryIndex);
		if (static_cast<qint64>(pe.sizeBytes) > options.maxFileBytes) {
			library.warnings << QCoreApplication::translate("SlopStudioFxLibrary",
				"Skipped %1 because it exceeds the FX script size limit.").arg(cand.path);
			library.complete = false;
			continue;
		}
		if (totalBytes + static_cast<qint64>(pe.sizeBytes) > options.maxTotalBytes) {
			library.complete = false;
			library.warnings << QCoreApplication::translate("SlopStudioFxLibrary",
				"Stopped scanning FX scripts after reaching the total read budget.");
			break;
		}
		QByteArray bytes;
		QString error;
		if (!reader.readEntryAt(cand.entryIndex, &bytes, &error)) {
			library.warnings << QCoreApplication::translate("SlopStudioFxLibrary", "Could not read %1: %2").arg(cand.path, error);
			library.complete = false;
			continue;
		}
		totalBytes += bytes.size();
		const QString text = QString::fromUtf8(bytes);
		const FxDocument doc = parseFxScript(text, cand.path);
		if (doc.system == FxSystem::Unknown) {
			continue;
		}

		const int scriptIndex = static_cast<int>(library.scripts.size());
		library.scripts.push_back({cand.path, QString(), doc.system, cand.base, text, doc.diagnostics});

		for (int ei = 0; ei < doc.effects.size(); ++ei) {
			FxDefinition def = doc.effects.at(ei);
			// Re-validate with package context for asset references.
			def.diagnostics = validateFxDefinition(def, &reader);
			FxLibraryEntry entry;
			entry.name = def.name;
			entry.canonicalName = fxCanonicalName(def.name);
			entry.system = def.system;
			entry.scriptIndex = scriptIndex;
			entry.effectIndex = ei;
			entry.sourcePath = cand.path;
			entry.base = cand.base;
			entry.stageCount = static_cast<int>(def.stages.size());
			entry.cycleSeconds = def.estimatedCycleSeconds();
			entry.errorCount = def.errorCount();
			entry.warningCount = def.warningCount();
			entry.materials = def.referencedMaterials();
			entry.models = def.referencedModels();
			entry.sounds = def.referencedSounds();
			entry.definition = std::move(def);

			const QString key = entryKey(entry.system, entry.canonicalName);
			if (winnerByKey.contains(key)) {
				entry.shadowed = true;
			} else {
				winnerByKey.insert(key, static_cast<int>(library.entries.size()));
			}
			library.entries.push_back(std::move(entry));
		}
	}
	return library;
}

FxLibrary scanLooseFxFile(const QString& filePath, QString* error)
{
	FxLibrary library;
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFxLibrary", "Could not open %1: %2").arg(filePath, file.errorString());
		}
		library.complete = false;
		return library;
	}
	const QByteArray bytes = file.read(8LL * 1024 * 1024);
	const QString text = QString::fromUtf8(bytes);
	const FxDocument doc = parseFxScript(text, filePath);
	library.scripts.push_back({QFileInfo(filePath).fileName(), filePath, doc.system, false, text, doc.diagnostics});

	QHash<QString, int> seen;
	for (int ei = 0; ei < doc.effects.size(); ++ei) {
		const FxDefinition& def = doc.effects.at(ei);
		FxLibraryEntry entry;
		entry.name = def.name;
		entry.canonicalName = fxCanonicalName(def.name);
		entry.system = def.system;
		entry.scriptIndex = 0;
		entry.effectIndex = ei;
		entry.sourcePath = filePath;
		entry.base = false;
		entry.stageCount = static_cast<int>(def.stages.size());
		entry.cycleSeconds = def.estimatedCycleSeconds();
		entry.errorCount = def.errorCount();
		entry.warningCount = def.warningCount();
		entry.materials = def.referencedMaterials();
		entry.models = def.referencedModels();
		entry.sounds = def.referencedSounds();
		entry.definition = def;
		const QString key = entryKey(entry.system, entry.canonicalName);
		if (seen.contains(key)) {
			entry.shadowed = true;
		} else {
			seen.insert(key, static_cast<int>(library.entries.size()));
		}
		library.entries.push_back(std::move(entry));
	}
	return library;
}

QString fxOverrideVirtualPath(const FxLibraryEntry& entry)
{
	if (!entry.sourcePath.isEmpty() && (entry.system == FxSystem::RavenEfx || entry.system == FxSystem::CodEfx)) {
		return entry.sourcePath;
	}
	switch (entry.system) {
	case FxSystem::Doom3Fx:
		return QStringLiteral("fx/00_slopstudio_overrides.fx");
	case FxSystem::Doom3Particle:
		return QStringLiteral("particles/00_slopstudio_overrides.prt");
	case FxSystem::Quake4Bse:
		return QStringLiteral("effects/00_slopstudio_overrides.fx");
	case FxSystem::IdTech3Particle:
		return QStringLiteral("scripts/zz_slopstudio_overrides.particle");
	case FxSystem::RavenEfx:
	case FxSystem::CodEfx:
	case FxSystem::Unknown:
		break;
	}
	return QStringLiteral("effects/slopstudio_override.fx");
}

} // namespace slopstudio
