#include "core/level_map_script.h"

// Map-script behaviour from id Software's DOOM-3 GPL source
// (https://github.com/id-Software/DOOM-3, GPL-3.0-or-later), read and written
// afresh: neo/game/WorldSpawn.cpp idWorldspawn::Spawn (the companion
// `.script`, `main`, worldspawn's `call*` keys, an error for a missing one),
// neo/game/Trigger.cpp idTrigger::Spawn (a trigger's `call`, a warning for a
// missing one) and neo/game/Target.cpp idTarget_CallObjectFunction (`call`
// names a method of the targets' script objects).

#include "core/level_idtech4.h"
#include "core/package_archive.h"
#include "core/text_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace slopstudio {
namespace {

bool isWorldspawn(const LevelMapEntity& entity)
{
	return entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0;
}

// How messages name an entity: its name, else its class and id.
QString entityLabel(const LevelMapEntity& entity)
{
	if (isWorldspawn(entity)) {
		return QStringLiteral("worldspawn");
	}
	const QString name = levelMapIdTech4EntityName(entity);
	return name.isEmpty() ? QStringLiteral("%1 %2").arg(entity.className).arg(entity.id) : name;
}

QString entityObjectId(int id)
{
	return QStringLiteral("entity:%1").arg(id);
}

// Names the game spawns itself, which no map holds.
bool isRuntimeEntityName(const QString& name)
{
	static const QRegularExpression player(QStringLiteral("^player[0-9]+$"), QRegularExpression::CaseInsensitiveOption);
	return player.match(name).hasMatch()
		|| name.compare(QStringLiteral("world"), Qt::CaseInsensitive) == 0
		|| name.compare(QStringLiteral("null_entity"), Qt::CaseInsensitive) == 0;
}

bool callLooksLikeWait(const IdTech4ScriptCall& call)
{
	if (call.member && call.receiver.compare(QStringLiteral("sys"), Qt::CaseInsensitive) == 0) {
		return call.name.compare(QStringLiteral("wait"), Qt::CaseInsensitive) == 0
			|| call.name.compare(QStringLiteral("waitFrame"), Qt::CaseInsensitive) == 0
			|| call.name.compare(QStringLiteral("waitFor"), Qt::CaseInsensitive) == 0;
	}
	if (!call.member) {
		const QString leaf = call.name.section(QStringLiteral("::"), -1);
		return leaf.endsWith(QStringLiteral("Wait"), Qt::CaseSensitive)
			|| leaf.compare(QStringLiteral("waitFor"), Qt::CaseInsensitive) == 0;
	}
	return false;
}

QString normalizeVirtualPath(QString path)
{
	path = path.trimmed();
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (path.startsWith(QLatin1Char('/'))) {
		path.remove(0, 1);
	}
	return path;
}

QString relativeMapPathFrom(const QString& mapPath)
{
	if (mapPath.isEmpty()) {
		return QString();
	}
	QString clean = mapPath;
	clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
	const qsizetype idx = clean.lastIndexOf(QStringLiteral("/maps/"), -1, Qt::CaseInsensitive);
	if (idx >= 0) {
		return clean.mid(idx + 1); // "maps/game/airdefense1.map"
	}
	if (clean.startsWith(QStringLiteral("maps/"), Qt::CaseInsensitive)) {
		return clean;
	}
	return QString();
}

QString severityId(LevelMapIssueSeverity severity)
{
	switch (severity) {
	case LevelMapIssueSeverity::Error: return QStringLiteral("error");
	case LevelMapIssueSeverity::Warning: return QStringLiteral("warning");
	case LevelMapIssueSeverity::Info: return QStringLiteral("info");
	}
	return QStringLiteral("warning");
}

LevelMapIssueSeverity severityFromId(const QString& id)
{
	if (id == QStringLiteral("error")) {
		return LevelMapIssueSeverity::Error;
	}
	if (id == QStringLiteral("info")) {
		return LevelMapIssueSeverity::Info;
	}
	return LevelMapIssueSeverity::Warning;
}

template<typename T>
void appendUnique(QList<T>* values, const T& value)
{
	if (!values->contains(value)) {
		values->push_back(value);
	}
}

} // namespace

// --- Files --------------------------------------------------------------------------

QString levelMapCompanionScriptPath(const QString& mapPath)
{
	if (mapPath.isEmpty()) {
		return QString();
	}
	// idStr::SetFileExtension strips the extension after the last dot of the
	// file name, then appends the new one.
	const qsizetype slash = std::max(mapPath.lastIndexOf(QLatin1Char('/')), mapPath.lastIndexOf(QLatin1Char('\\')));
	const qsizetype dot = mapPath.lastIndexOf(QLatin1Char('.'));
	const QString stem = dot > slash ? mapPath.left(dot) : mapPath;
	return stem + QStringLiteral(".script");
}

QString levelMapScriptGameFolder(const QString& mapPath)
{
	if (mapPath.isEmpty()) {
		return QString();
	}
	QDir directory = QFileInfo(mapPath).absoluteDir();
	for (int guard = 0; guard < 64; ++guard) {
		if (directory.dirName().compare(QStringLiteral("maps"), Qt::CaseInsensitive) == 0) {
			QDir parent = directory;
			if (parent.cdUp()) {
				return QDir::cleanPath(parent.absolutePath());
			}
			return QString();
		}
		if (!directory.cdUp()) {
			break;
		}
	}
	return QString();
}

QStringList levelMapScriptCandidateVirtualPaths(const QString& mapPath, const QString& worldspawnScriptKey)
{
	QStringList candidates;
	const auto addUnique = [&](const QString& raw) {
		const QString clean = normalizeVirtualPath(raw);
		if (!clean.isEmpty() && !candidates.contains(clean, Qt::CaseInsensitive)) {
			candidates << clean;
		}
	};
	const QString relMap = relativeMapPathFrom(mapPath);
	const QString stem = QFileInfo(mapPath).completeBaseName();
	if (!relMap.isEmpty()) {
		addUnique(levelMapCompanionScriptPath(relMap));
	}
	if (!stem.isEmpty()) {
		addUnique(QStringLiteral("scripts/maps/%1.script").arg(stem));
		addUnique(QStringLiteral("script/maps/%1.script").arg(stem));
	}
	if (!relMap.isEmpty()) {
		const QString relScript = levelMapCompanionScriptPath(relMap);
		addUnique(QStringLiteral("scripts/%1").arg(relScript));
		addUnique(QStringLiteral("script/%1").arg(relScript));
	}
	const QString ws = normalizeVirtualPath(worldspawnScriptKey);
	if (!ws.isEmpty()) {
		const QString withExt = ws.endsWith(QStringLiteral(".script"), Qt::CaseInsensitive) ? ws : ws + QStringLiteral(".script");
		if (withExt.startsWith(QStringLiteral("scripts/"), Qt::CaseInsensitive)
			|| withExt.startsWith(QStringLiteral("script/"), Qt::CaseInsensitive)) {
			addUnique(withExt);
		} else {
			addUnique(QStringLiteral("scripts/%1").arg(withExt));
			addUnique(QStringLiteral("script/%1").arg(withExt));
			addUnique(withExt);
		}
	}
	return candidates;
}

bool levelMapReadCompanionScript(const QString& mapPath, QString* text, QString* error)
{
	if (text) {
		text->clear();
	}
	const QString path = levelMapCompanionScriptPath(mapPath);
	const QFileInfo info(path);
	if (path.isEmpty() || !info.exists()) {
		return false;
	}
	QFile file(path);
	if (!info.isFile() || !file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioLevelMapScript", "The map's script could not be read: %1").arg(QDir::toNativeSeparators(path));
		}
		return false;
	}
	// A map script is a few hundred kilobytes at most; anything far larger is
	// not one and is refused rather than read whole.
	constexpr qint64 kLimit = 16ll * 1024 * 1024;
	if (file.size() > kLimit) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioLevelMapScript", "The map's script is too large to read: %1").arg(QDir::toNativeSeparators(path));
		}
		return false;
	}
	const QByteArray bytes = file.readAll();
	if (text) {
		*text = QString::fromUtf8(bytes);
	}
	return true;
}

LevelMapScriptDiscoveryResult levelMapDiscoverScripts(const LevelMapDocument& document, const LevelMapScriptDiscoveryOptions& options)
{
	LevelMapScriptDiscoveryResult result;
	const QString mapPath = options.mapPath.isEmpty() ? document.sourcePath : options.mapPath;
	result.request.mapPath = mapPath;
	result.request.scriptPath = options.overrideScriptPath.isEmpty() ? levelMapCompanionScriptPath(mapPath) : options.overrideScriptPath;

	const QString gameFolder = levelMapScriptGameFolder(mapPath);
	QString wsScriptKey;
	QStringList wsCalls;
	for (const LevelMapEntity& entity : document.entities) {
		if (isWorldspawn(entity)) {
			wsScriptKey = levelMapIdTech4WorldspawnScriptKey(entity);
			for (const LevelMapProperty& prop : entity.properties) {
				if (levelMapIdTech4IsScriptCallKey(prop.key, true)) {
					QString fn;
					levelMapIdTech4ParseScriptCallValue(prop.value, &fn);
					if (!fn.isEmpty()) {
						wsCalls << fn;
					}
				}
			}
			break;
		}
	}

	// Build a fast case-insensitive lookup of archive entries when a reader is given.
	QHash<QString, qsizetype> archiveIndex;
	QVector<PackageEntry> archiveEntries;
	if (options.archive && options.archive->isOpen()) {
		archiveEntries = options.archive->entries();
		archiveIndex.reserve(archiveEntries.size());
		for (qsizetype i = 0; i < archiveEntries.size(); ++i) {
			const PackageEntry& e = archiveEntries.at(i);
			if (e.kind != PackageEntryKind::File) {
				continue;
			}
			const QString key = normalizeVirtualPath(e.virtualPath).toCaseFolded();
			if (!archiveIndex.contains(key)) {
				archiveIndex.insert(key, i);
			}
		}
	}

	constexpr qint64 kScriptFileLimit = 16ll * 1024 * 1024;
	const auto readArchiveEntry = [&](const QString& virtualPath, QString* outText, QString* outArchive, QString* outVirtual) -> bool {
		if (!options.archive || archiveIndex.isEmpty()) {
			return false;
		}
		const auto it = archiveIndex.constFind(normalizeVirtualPath(virtualPath).toCaseFolded());
		if (it == archiveIndex.constEnd()) {
			return false;
		}
		QByteArray bytes;
		QString readError;
		if (!options.archive->readEntryAt(it.value(), &bytes, &readError, kScriptFileLimit)) {
			return false;
		}
		const PackageEntry& entry = archiveEntries.at(it.value());
		if (outText) {
			*outText = QString::fromUtf8(bytes);
		}
		if (outArchive) {
			*outArchive = !entry.sourceArchiveId.isEmpty() ? entry.sourceArchiveId : options.archive->sourcePath();
		}
		if (outVirtual) {
			*outVirtual = normalizeVirtualPath(entry.virtualPath);
		}
		return true;
	};

	const auto readDiskFile = [&](const QString& path, QString* outText) -> bool {
		const QFileInfo info(path);
		if (path.isEmpty() || !info.isFile() || info.size() > kScriptFileLimit) {
			return false;
		}
		const TextFileDocument doc = readTextFile(path);
		if (!doc.readable) {
			return false;
		}
		if (outText) {
			*outText = doc.text;
		}
		return true;
	};

	struct CandidateScript {
		QString path;
		QString text;
		QString archivePath;
		QString virtualPath;
		bool fromArchive = false;
	};

	QVector<CandidateScript> foundCandidates;
	QSet<QString> candidateKeys;
	const auto tryCandidateDisk = [&](const QString& filePath) {
		if (filePath.isEmpty()) {
			return;
		}
		const QString clean = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
		const QString key = QStringLiteral("disk:") + clean.toCaseFolded();
		if (candidateKeys.contains(key)) {
			return;
		}
		QString text;
		if (readDiskFile(clean, &text)) {
			candidateKeys.insert(key);
			foundCandidates.push_back({clean, std::move(text), QString(), QString(), false});
		}
	};
	const auto tryCandidateArchive = [&](const QString& virtualPath) {
		const QString norm = normalizeVirtualPath(virtualPath);
		const QString key = QStringLiteral("arc:") + norm.toCaseFolded();
		if (norm.isEmpty() || candidateKeys.contains(key)) {
			return;
		}
		QString text;
		QString archivePath;
		QString actualVirtual;
		if (readArchiveEntry(norm, &text, &archivePath, &actualVirtual)) {
			candidateKeys.insert(key);
			const QString displayPath = actualVirtual;
			foundCandidates.push_back({displayPath, std::move(text), archivePath, actualVirtual, true});
		}
	};

	if (!options.overrideScriptPath.isEmpty()) {
		tryCandidateDisk(options.overrideScriptPath);
		if (foundCandidates.isEmpty()) {
			result.error = QCoreApplication::translate("SlopStudioLevelMapScript", "The script does not exist: %1")
							   .arg(QDir::toNativeSeparators(options.overrideScriptPath));
			return result;
		}
	} else {
		// 1. Companion beside the map on disk.
		tryCandidateDisk(levelMapCompanionScriptPath(mapPath));
		// 2. Game-folder disk candidates (Quake 4 scripts/maps/<stem>.script, worldspawn script key).
		const QStringList virtualCandidates = levelMapScriptCandidateVirtualPaths(mapPath, wsScriptKey);
		if (!gameFolder.isEmpty()) {
			const QDir gameDir(gameFolder);
			for (const QString& rel : virtualCandidates) {
				tryCandidateDisk(gameDir.filePath(rel));
			}
		}
		// 3. Archive candidates (mounted .pk4 / base packages).
		for (const QString& rel : virtualCandidates) {
			tryCandidateArchive(rel);
		}
	}

	// Pick the best primary map script when multiple candidates exist (e.g.
	// Quake 4's airdefense1.map has worldspawn "call" "map_airdefense1::main"
	// and "script" "maps/airdefense.script", while scripts/maps/airdefense1.script
	// defines map_airdefense1::main).
	int chosenIndex = foundCandidates.isEmpty() ? -1 : 0;
	if (foundCandidates.size() > 1) {
		const QString expectedNs = levelMapScriptNamespaceName(mapPath);
		int bestScore = -1;
		for (int i = 0; i < foundCandidates.size(); ++i) {
			const IdTech4ScriptOutline outline = parseIdTech4Script(foundCandidates.at(i).text);
			const IdTech4ScriptSymbolIndex symbols = idTech4ScriptSymbolIndex({outline});
			int score = 0;
			for (const QString& callName : std::as_const(wsCalls)) {
				const IdTech4ScriptFunctionLocation loc = idTech4ScriptFindFunction(symbols, callName);
				if (loc.isValid() && outline.functions.at(loc.function).definition) {
					score += 100;
				}
			}
			if (symbols.namespaces.contains(expectedNs)) {
				score += 20;
			}
			// Prefer loose disk files on tie.
			if (!foundCandidates.at(i).fromArchive) {
				score += 5;
			}
			if (score > bestScore) {
				bestScore = score;
				chosenIndex = i;
			}
		}
	}

	QSet<QString> addedExtraKeys;
	if (chosenIndex >= 0) {
		const CandidateScript& primary = foundCandidates.at(chosenIndex);
		result.request.scriptExists = true;
		result.request.scriptPath = primary.path;
		result.request.scriptText = primary.text;
		result.request.scriptArchivePath = primary.archivePath;
		result.request.scriptVirtualPath = primary.virtualPath;
		addedExtraKeys.insert((primary.fromArchive ? QStringLiteral("arc:") + primary.virtualPath : QStringLiteral("disk:") + QDir::cleanPath(primary.path)).toCaseFolded());
		if (primary.fromArchive && !primary.virtualPath.isEmpty()) {
			addedExtraKeys.insert(QStringLiteral("vpath:") + primary.virtualPath.toCaseFolded());
		}
	}

	constexpr int kAutoFileLimit = 256;
	constexpr qint64 kAutoByteLimit = 16ll * 1024 * 1024;
	int autoFiles = 0;
	qint64 autoBytes = 0;

	const auto addExtra = [&](const QString& path, const QString& text, const QString& archivePath, const QString& virtualPath, bool autoDiscovered) {
		const QString key = (!archivePath.isEmpty() ? QStringLiteral("arc:") + virtualPath : QStringLiteral("disk:") + QDir::cleanPath(path)).toCaseFolded();
		if (addedExtraKeys.contains(key)) {
			return false;
		}
		if (!virtualPath.isEmpty()) {
			const QString vkey = QStringLiteral("vpath:") + normalizeVirtualPath(virtualPath).toCaseFolded();
			if (addedExtraKeys.contains(vkey)) {
				return false;
			}
			addedExtraKeys.insert(vkey);
		}
		if (autoDiscovered) {
			if (autoFiles >= kAutoFileLimit || autoBytes + text.size() > kAutoByteLimit) {
				return false;
			}
			++autoFiles;
			autoBytes += text.size();
		}
		addedExtraKeys.insert(key);
		result.request.extraSources.push_back({path, text, archivePath, virtualPath});
		return true;
	};

	// Other found candidate scripts become extra sources (e.g. maps/airdefense.script).
	for (int i = 0; i < foundCandidates.size(); ++i) {
		if (i != chosenIndex) {
			const CandidateScript& c = foundCandidates.at(i);
			addExtra(c.path, c.text, c.archivePath, c.virtualPath, true);
		}
	}

	// Explicit --include-script files.
	for (const QString& filePath : options.extraScriptFiles) {
		const QString abs = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
		QString text;
		if (!readDiskFile(abs, &text)) {
			result.error = QCoreApplication::translate("SlopStudioLevelMapScript", "The script could not be read: %1").arg(QDir::toNativeSeparators(abs));
			return result;
		}
		addExtra(abs, text, QString(), QString(), false);
	}

	// Explicit --script-folder directories.
	constexpr int kFolderFileLimit = 4000;
	constexpr qint64 kFolderByteLimit = 64ll * 1024 * 1024;
	int folderFiles = 0;
	qint64 folderBytes = 0;
	for (const QString& folder : options.extraScriptFolders) {
		const QString root = QFileInfo(folder).absoluteFilePath();
		if (!QFileInfo(root).isDir()) {
			result.error = QCoreApplication::translate("SlopStudioLevelMapScript", "The script folder does not exist: %1").arg(QDir::toNativeSeparators(root));
			return result;
		}
		QDirIterator iterator(root, {QStringLiteral("*.script")}, QDir::Files, QDirIterator::Subdirectories);
		QStringList found;
		while (iterator.hasNext()) {
			found << iterator.next();
		}
		found.sort(Qt::CaseInsensitive);
		for (const QString& path : std::as_const(found)) {
			if (++folderFiles > kFolderFileLimit || folderBytes + QFileInfo(path).size() > kFolderByteLimit) {
				result.error = QCoreApplication::translate("SlopStudioLevelMapScript", "--script-folder holds more scripts than this command reads (%1 files or 64 MiB).").arg(kFolderFileLimit);
				return result;
			}
			folderBytes += QFileInfo(path).size();
			QString text;
			if (readDiskFile(path, &text)) {
				addExtra(QDir::cleanPath(path), text, QString(), QString(), false);
			}
		}
	}

	// Lightweight `#include "..."` extractor (avoids full lex+parse during discovery).
	const auto extractIncludePaths = [](const QString& text) -> QStringList {
		QStringList out;
		const QStringList lines = text.split(QLatin1Char('\n'));
		bool inBlockComment = false;
		for (const QString& rawLine : lines) {
			QString line = rawLine.trimmed();
			if (inBlockComment) {
				const qsizetype end = line.indexOf(QStringLiteral("*/"));
				if (end < 0) {
					continue;
				}
				inBlockComment = false;
				line = line.mid(end + 2).trimmed();
			}
			if (line.startsWith(QStringLiteral("/*"))) {
				const qsizetype end = line.indexOf(QStringLiteral("*/"), 2);
				if (end < 0) {
					inBlockComment = true;
					continue;
				}
				line = line.mid(end + 2).trimmed();
			}
			if (line.startsWith(QStringLiteral("//")) || !line.startsWith(QLatin1Char('#'))) {
				continue;
			}
			QString rest = line.mid(1).trimmed();
			if (!rest.startsWith(QStringLiteral("include"), Qt::CaseInsensitive)) {
				continue;
			}
			rest = rest.mid(7).trimmed();
			if (rest.startsWith(QLatin1Char('"'))) {
				const qsizetype close = rest.indexOf(QLatin1Char('"'), 1);
				if (close > 1) {
					out << rest.mid(1, close - 1).trimmed();
				}
			}
		}
		return out;
	};

	// Collect map-relevant tokens so scripts/main.script skips unrelated campaign
	// map scripts (e.g. hub1.script when inspecting airdefense1.map) while
	// keeping shared utility scripts and any referenced sibling map scripts.
	const QString primaryStem = QFileInfo(mapPath).completeBaseName().toLower();
	QString referencedCorpus = result.request.scriptText;
	for (const LevelMapEntity& ent : document.entities) {
		for (const LevelMapProperty& prop : ent.properties) {
			if (prop.value.contains(QStringLiteral("::")) || prop.key.compare(QStringLiteral("script"), Qt::CaseInsensitive) == 0) {
				referencedCorpus += QLatin1Char('\n') + prop.value;
			}
		}
	}
	const auto isRelevantMainMapScript = [&](const QString& normPath) -> bool {
		const QString lower = normPath.toLower();
		if (!lower.startsWith(QStringLiteral("scripts/maps/")) && !lower.startsWith(QStringLiteral("script/maps/"))) {
			return true;
		}
		const QString stem = QFileInfo(lower).completeBaseName();
		if (stem.isEmpty() || stem == primaryStem || (!primaryStem.isEmpty() && primaryStem.startsWith(stem))) {
			return true;
		}
		return referencedCorpus.contains(stem, Qt::CaseInsensitive);
	};

	// Follow #include lines from the primary script (and optionally scripts/main.script or script/doom_main.script).
	QQueue<QPair<QString, int>> includeQueue;
	const auto enqueueIncludes = [&](const QString& text, int depth, bool trackMissing, bool filterUnrelatedMaps) {
		if (depth > 5) {
			return;
		}
		for (const QString& incPath : extractIncludePaths(text)) {
			const QString norm = normalizeVirtualPath(incPath);
			if (norm.isEmpty()) {
				continue;
			}
			if (filterUnrelatedMaps && !isRelevantMainMapScript(norm)) {
				continue;
			}
			bool resolved = false;
			if (!gameFolder.isEmpty()) {
				const QString diskPath = QDir::cleanPath(QDir(gameFolder).filePath(norm));
				QString incText;
				if (readDiskFile(diskPath, &incText)) {
					resolved = true;
					if (addExtra(diskPath, incText, QString(), QString(), true)) {
						includeQueue.enqueue({incText, depth + 1});
					}
				}
			}
			if (!resolved) {
				QString incText;
				QString arcPath;
				QString virtPath;
				if (readArchiveEntry(norm, &incText, &arcPath, &virtPath)) {
					resolved = true;
					if (addExtra(virtPath, incText, arcPath, virtPath, true)) {
						includeQueue.enqueue({incText, depth + 1});
					}
				}
			}
			if (!resolved && trackMissing && !result.missingIncludes.contains(incPath)) {
				result.missingIncludes << incPath;
			}
		}
	};

	if (result.request.scriptExists) {
		enqueueIncludes(result.request.scriptText, 0, true, false);
	}
	if (options.scanGameScripts) {
		// Base game main scripts (Quake 4 scripts/main.script, Doom 3 script/doom_main.script).
		const QStringList entryScripts {QStringLiteral("scripts/main.script"), QStringLiteral("script/doom_main.script")};
		for (const QString& entryPath : entryScripts) {
			QString mainText;
			QString arcPath;
			QString virtPath;
			bool loaded = false;
			if (!gameFolder.isEmpty()) {
				const QString diskPath = QDir::cleanPath(QDir(gameFolder).filePath(entryPath));
				if (readDiskFile(diskPath, &mainText)) {
					loaded = true;
					addExtra(diskPath, mainText, QString(), QString(), true);
				}
			}
			if (!loaded && readArchiveEntry(entryPath, &mainText, &arcPath, &virtPath)) {
				loaded = true;
				addExtra(virtPath, mainText, arcPath, virtPath, true);
			}
			if (loaded) {
				enqueueIncludes(mainText, 1, false, true);
			}
		}
	}
	while (!includeQueue.isEmpty()) {
		const auto [incText, depth] = includeQueue.dequeue();
		enqueueIncludes(incText, depth, false, true);
	}

	// Scan `.def` files for model animation `frame <n> call <fn>` commands
	// referencing functions in the map script's namespaces.
	if (options.scanDefFrameCalls && result.request.scriptExists) {
		const IdTech4ScriptOutline primaryOutline = parseIdTech4Script(result.request.scriptText);
		QStringList searchTokens;
		for (const IdTech4ScriptNamespace& ns : primaryOutline.namespaces) {
			if (!ns.qualifiedName.isEmpty() && !searchTokens.contains(ns.qualifiedName, Qt::CaseInsensitive)) {
				searchTokens << (ns.qualifiedName + QStringLiteral("::"));
			}
		}
		if (searchTokens.isEmpty()) {
			const QString ns = levelMapScriptNamespaceName(mapPath);
			if (!ns.isEmpty()) {
				searchTokens << (ns + QStringLiteral("::"));
			}
		}
		if (!searchTokens.isEmpty()) {
			const auto matchesAnyNamespace = [&](const QString& text) {
				for (const QString& token : std::as_const(searchTokens)) {
					if (text.contains(token, Qt::CaseInsensitive)) {
						return true;
					}
				}
				return false;
			};
			QSet<QString> seenDefs;
			if (!gameFolder.isEmpty()) {
				const QString defDir = QDir(gameFolder).filePath(QStringLiteral("def"));
				if (QFileInfo(defDir).isDir()) {
					QDirIterator it(defDir, {QStringLiteral("*.def")}, QDir::Files, QDirIterator::Subdirectories);
					int defCount = 0;
					while (it.hasNext() && defCount < 512) {
						const QString path = QDir::cleanPath(it.next());
						++defCount;
						QString text;
						if (readDiskFile(path, &text) && matchesAnyNamespace(text)) {
							const QString rel = normalizeVirtualPath(QDir(gameFolder).relativeFilePath(path)).toCaseFolded();
							seenDefs.insert(rel);
							result.request.defSources.push_back({path, std::move(text), QString(), QString()});
						}
					}
				}
			}
			if (options.archive && !archiveEntries.isEmpty()) {
				int defCount = 0;
				for (qsizetype i = 0; i < archiveEntries.size() && defCount < 1024; ++i) {
					const PackageEntry& e = archiveEntries.at(i);
					if (e.kind != PackageEntryKind::File) {
						continue;
					}
					const QString vpath = normalizeVirtualPath(e.virtualPath);
					if (!vpath.startsWith(QStringLiteral("def/"), Qt::CaseInsensitive)
						|| !vpath.endsWith(QStringLiteral(".def"), Qt::CaseInsensitive)) {
						continue;
					}
					if (seenDefs.contains(vpath.toCaseFolded())) {
						continue;
					}
					++defCount;
					QByteArray bytes;
					if (!options.archive->readEntryAt(i, &bytes, nullptr, 4ll * 1024 * 1024)) {
						continue;
					}
					const QString text = QString::fromUtf8(bytes);
					if (matchesAnyNamespace(text)) {
						seenDefs.insert(vpath.toCaseFolded());
						const QString arcPath = !e.sourceArchiveId.isEmpty() ? e.sourceArchiveId : options.archive->sourcePath();
						result.request.defSources.push_back({vpath, text, arcPath, vpath});
					}
				}
			}
		}
	}

	return result;
}

// --- Report ----------------------------------------------------------------------------

int LevelMapScriptReport::functionIndex(const QString& qualifiedName) const
{
	for (int index = 0; index < functions.size(); ++index) {
		if (functions.at(index).qualifiedName == qualifiedName) {
			return index;
		}
	}
	return -1;
}

QVector<int> LevelMapScriptReport::callsOfEntity(int entityId) const
{
	QVector<int> indexes;
	for (int index = 0; index < calls.size(); ++index) {
		if (calls.at(index).entityId == entityId) {
			indexes.push_back(index);
		}
	}
	return indexes;
}

QVector<int> LevelMapScriptReport::referencesOfEntity(int entityId) const
{
	QVector<int> indexes;
	for (int index = 0; index < entityReferences.size(); ++index) {
		const LevelMapScriptEntityReference& ref = entityReferences.at(index);
		if (ref.entityId == entityId || ref.matchedEntityIds.contains(entityId)) {
			indexes.push_back(index);
		}
	}
	return indexes;
}

QVector<int> LevelMapScriptReport::functionsOfEntity(int entityId) const
{
	QVector<int> indexes;
	for (int index = 0; index < functions.size(); ++index) {
		const LevelMapScriptFunction& fn = functions.at(index);
		if (fn.calledByEntities.contains(entityId) || fn.entityIds.contains(entityId) || fn.triggeredEntityIds.contains(entityId)) {
			indexes.push_back(index);
		}
	}
	return indexes;
}

QVector<int> LevelMapScriptReport::issuesOfEntity(int entityId) const
{
	QVector<int> indexes;
	for (int index = 0; index < issues.size(); ++index) {
		if (issues.at(index).entityId == entityId) {
			indexes.push_back(index);
		}
	}
	return indexes;
}

int LevelMapScriptReport::errorCount() const
{
	return static_cast<int>(std::count_if(issues.cbegin(), issues.cend(), [](const LevelMapScriptIssue& issue) { return issue.severity == LevelMapIssueSeverity::Error; }));
}

int LevelMapScriptReport::warningCount() const
{
	return static_cast<int>(std::count_if(issues.cbegin(), issues.cend(), [](const LevelMapScriptIssue& issue) { return issue.severity == LevelMapIssueSeverity::Warning; }));
}

LevelMapScriptReport levelMapScriptReport(const LevelMapDocument& document, const LevelMapScriptRequest& request)
{
	LevelMapScriptReport report;
	report.idTech4 = levelMapIsIdTech4(document);
	if (!report.idTech4) {
		return report;
	}
	report.mapPath = request.mapPath.isEmpty() ? document.sourcePath : request.mapPath;
	report.scriptPath = request.scriptPath.isEmpty() ? levelMapCompanionScriptPath(report.mapPath) : request.scriptPath;
	report.scriptArchivePath = request.scriptArchivePath;
	report.scriptVirtualPath = request.scriptVirtualPath;
	report.scriptFromArchive = !request.scriptArchivePath.isEmpty();
	report.scriptFound = request.scriptExists;
	report.scriptText = request.scriptExists ? request.scriptText : QString();
	report.gameFolder = levelMapScriptGameFolder(report.mapPath);

	report.outlines.reserve(request.extraSources.size() + 1);
	report.outlines.push_back(report.scriptFound ? parseIdTech4Script(request.scriptText) : IdTech4ScriptOutline());
	report.sources.push_back({report.scriptPath, report.scriptArchivePath, report.scriptVirtualPath, true, 0, 0, 0});
	for (const LevelMapScriptSource& source : request.extraSources) {
		report.outlines.push_back(parseIdTech4Script(source.text));
		report.sources.push_back({source.path, source.archivePath, source.virtualPath, false, 0, 0, 0});
	}
	for (int index = 0; index < report.sources.size(); ++index) {
		const IdTech4ScriptOutline& outline = report.outlines.at(index);
		LevelMapScriptSourceInfo& info = report.sources[index];
		info.lineCount = outline.lineCount;
		info.functionCount = static_cast<int>(std::count_if(outline.functions.cbegin(), outline.functions.cend(), [](const IdTech4ScriptFunction& function) { return function.definition; }));
		info.diagnosticCount = static_cast<int>(outline.diagnostics.size());
	}
	const IdTech4ScriptOutline& companion = report.outlines.first();
	for (const IdTech4ScriptInclude& include : companion.includes) {
		report.includes << include.path;
	}
	report.variables = companion.variables;
	report.variableUses = companion.variableUses;
	const IdTech4ScriptSymbolIndex symbols = idTech4ScriptSymbolIndex(report.outlines);

	// Report rows for functions, made once each.
	QHash<quint64, int> rowOf;
	const auto rowFor = [&](const IdTech4ScriptFunctionLocation& location) {
		const quint64 key = (quint64(quint32(location.source)) << 32) | quint32(location.function);
		const auto found = rowOf.constFind(key);
		if (found != rowOf.constEnd()) {
			return *found;
		}
		const IdTech4ScriptFunction& function = report.outlines.at(location.source).functions.at(location.function);
		const LevelMapScriptSourceInfo& srcInfo = report.sources.at(location.source);
		LevelMapScriptFunction row;
		row.name = function.name;
		row.qualifiedName = function.qualifiedName;
		row.signature = function.signature;
		row.objectName = function.objectName;
		row.path = srcInfo.path;
		row.archivePath = srcInfo.archivePath;
		row.virtualPath = srcInfo.virtualPath;
		row.source = location.source;
		row.line = function.line;
		row.column = function.column;
		row.bodyStartLine = function.bodyStartLine;
		row.bodyEndLine = function.bodyEndLine;
		row.definition = function.definition;
		report.functions.push_back(row);
		const int index = static_cast<int>(report.functions.size() - 1);
		rowOf.insert(key, index);
		return index;
	};
	// The map script's own functions first, in file order: each definition,
	// and each declaration that nothing defines.
	for (int index = 0; index < companion.functions.size(); ++index) {
		const IdTech4ScriptFunction& function = companion.functions.at(index);
		const IdTech4ScriptFunctionLocation preferred = symbols.functions.value(function.qualifiedName);
		if (function.definition || (preferred.source == 0 && preferred.function == index)) {
			rowFor({0, index});
		}
	}

	// Entities by name, exact first, then without regard to case.
	QHash<QString, int> entityByName;
	QHash<QString, int> entityByFoldedName;
	int worldspawnId = -1;
	for (const LevelMapEntity& entity : document.entities) {
		if (worldspawnId < 0 && isWorldspawn(entity)) {
			worldspawnId = entity.id;
		}
		const QString name = levelMapIdTech4EntityName(entity);
		if (!name.isEmpty()) {
			if (!entityByName.contains(name)) {
				entityByName.insert(name, entity.id);
			}
			if (!entityByFoldedName.contains(name.toCaseFolded())) {
				entityByFoldedName.insert(name.toCaseFolded(), entity.id);
			}
		}
	}
	const auto entityIdNamed = [&](const QString& name) {
		const auto exact = entityByName.constFind(name);
		if (exact != entityByName.constEnd()) {
			return *exact;
		}
		return entityByFoldedName.value(name.toCaseFolded(), -1);
	};
	const bool companionBalanced = std::none_of(companion.diagnostics.cbegin(), companion.diagnostics.cend(), [](const IdTech4ScriptDiagnostic& diagnostic) {
		return diagnostic.code == QStringLiteral("unclosed-brace") || diagnostic.code == QStringLiteral("unexpected-closing-brace");
	});
	const auto addIssue = [&](LevelMapIssueSeverity severity, const QString& code, const QString& message) -> LevelMapScriptIssue& {
		LevelMapScriptIssue issue;
		issue.severity = severity;
		issue.code = code;
		issue.message = message;
		report.issues.push_back(issue);
		return report.issues.last();
	};

	// Every script-call key of every entity.
	const bool quake4Map = levelMapIdTech4Version(document) >= kLevelMapQuake4MapVersion;
	int functionKeyCount = 0;
	for (const LevelMapEntity& entity : document.entities) {
		const bool world = isWorldspawn(entity);
		const bool objectMethodCall = !world && entity.className.compare(QStringLiteral("target_callobjectfunction"), Qt::CaseInsensitive) == 0;
		for (const LevelMapProperty& property : entity.properties) {
			if (!levelMapIdTech4IsEntityScriptCall(property, world, quake4Map)) {
				continue;
			}
			LevelMapScriptCall call;
			call.entityId = entity.id;
			call.entityName = levelMapIdTech4EntityName(entity);
			call.className = entity.className;
			call.worldspawn = world;
			call.key = property.key;
			levelMapIdTech4ParseScriptCallValue(property.value, &call.value, &call.arguments);
			call.mapLine = property.line;
			call.objectMethod = objectMethodCall;
			const auto locate = [&](LevelMapScriptIssue& issue) {
				issue.objectId = entityObjectId(entity.id);
				issue.entityId = entity.id;
				issue.mapLine = property.line;
			};
			if (call.value.isEmpty()) {
				LevelMapScriptIssue& issue = addIssue(LevelMapIssueSeverity::Warning, QStringLiteral("script-call-empty"),
					QCoreApplication::translate("SlopStudioLevelMapScript", "%1's %2 key is empty; it names no function.").arg(entityLabel(entity), property.key));
				locate(issue);
				report.calls.push_back(call);
				continue;
			}
			if (objectMethodCall) {
				// The method lives on each target's script object; any object
				// method of that name in the scripts read counts.
				const QString suffix = QStringLiteral("::") + call.value;
				for (auto it = symbols.functions.constBegin(); it != symbols.functions.constEnd() && !call.resolved; ++it) {
					if (it.key().endsWith(suffix) && symbols.objectBases.contains(it.key().left(it.key().size() - suffix.size()))) {
						call.resolved = true;
						call.function = rowFor(it.value());
					}
				}
				if (!call.resolved) {
					LevelMapScriptIssue& issue = addIssue(LevelMapIssueSeverity::Info, QStringLiteral("script-object-method-unknown"),
						QCoreApplication::translate("SlopStudioLevelMapScript", "%1 calls method %2 on its targets' script objects; no script read here declares it.").arg(entityLabel(entity), call.value));
					locate(issue);
				}
			} else {
				++functionKeyCount;
				IdTech4ScriptFunctionLocation location = idTech4ScriptFindFunction(symbols, call.value);
				// Quake 4 entities may omit the map namespace on `call` keys (e.g.
				// `call "openPanel"` resolving to `map_airdefense1::openPanel`).
				if (!location.isValid() && quake4Map && !call.value.contains(QStringLiteral("::")) && report.scriptFound
					&& !report.outlines.isEmpty()) {
					for (const IdTech4ScriptNamespace& ns : report.outlines.first().namespaces) {
						if (ns.parentPath.isEmpty() && !ns.qualifiedName.isEmpty()) {
							location = idTech4ScriptFindFunction(symbols, ns.qualifiedName + QStringLiteral("::") + call.value);
							if (location.isValid()) {
								break;
							}
						}
					}
				}
				if (location.isValid()) {
					call.resolved = true;
					call.function = rowFor(location);
					if (!report.functions.at(call.function).definition) {
						LevelMapScriptIssue& issue = addIssue(LevelMapIssueSeverity::Warning, QStringLiteral("script-call-declared-only"),
							QCoreApplication::translate("SlopStudioLevelMapScript", "%1's %2 key names %3, which is declared but never given a body.").arg(entityLabel(entity), property.key, call.value));
						locate(issue);
						issue.path = report.functions.at(call.function).path;
						issue.line = report.functions.at(call.function).line;
						issue.column = report.functions.at(call.function).column;
					}
				} else {
					// idWorldspawn stops the map on a missing function; a
					// trigger only warns and does nothing when it fires.
					call.canCreateFunction = idTech4ScriptIsQualifiedName(call.value) && (!report.scriptFound || companionBalanced);
					if (call.canCreateFunction && call.value.contains(QStringLiteral("::"))) {
						const QString prefix = call.value.left(call.value.lastIndexOf(QStringLiteral("::")));
						call.canCreateFunction = !symbols.objectBases.contains(prefix);
					}
					LevelMapScriptIssue& issue = addIssue(world ? LevelMapIssueSeverity::Error : LevelMapIssueSeverity::Warning,
						QStringLiteral("script-call-missing"),
						world ? QCoreApplication::translate("SlopStudioLevelMapScript", "worldspawn's %1 key names %2, which no script defines; the map stops loading.").arg(property.key, call.value)
							  : QCoreApplication::translate("SlopStudioLevelMapScript", "%1's %2 key names %3, which no script defines; it does nothing when it fires.").arg(entityLabel(entity), property.key, call.value));
					locate(issue);
					issue.functionName = call.value;
					issue.canCreateFunction = call.canCreateFunction;
				}
			}
			if (call.resolved && call.function >= 0) {
				const LevelMapScriptFunction& function = report.functions.at(call.function);
				call.functionQualifiedName = function.qualifiedName;
				call.path = function.path;
				call.archivePath = function.archivePath;
				call.virtualPath = function.virtualPath;
				call.line = function.line;
				call.column = function.column;
				appendUnique(&report.functions[call.function].calledByEntities, entity.id);
			}
			report.calls.push_back(call);
		}
	}

	// Model animation frame calls from `.def` sources (`frame <n> call <fn>`).
	for (const LevelMapScriptSource& defSource : request.defSources) {
		for (const IdTech4DefFrameCall& defCall : parseIdTech4DefFrameCalls(defSource.text)) {
			const IdTech4ScriptFunctionLocation location = idTech4ScriptFindFunction(symbols, defCall.functionName);
			if (!location.isValid() || location.source != 0) {
				continue;
			}
			LevelMapScriptAnimHook hook;
			hook.defPath = defSource.path;
			hook.archivePath = defSource.archivePath;
			hook.virtualPath = defSource.virtualPath;
			hook.modelName = defCall.modelName;
			hook.animName = defCall.animName;
			hook.frames = defCall.frames;
			hook.functionName = defCall.functionName;
			hook.line = defCall.line;
			hook.column = defCall.column;
			hook.resolved = true;
			hook.function = rowFor(location);
			hook.functionQualifiedName = report.functions.at(hook.function).qualifiedName;
			const int hookIdx = static_cast<int>(report.animHooks.size());
			report.animHooks.push_back(hook);
			appendUnique(&report.functions[hook.function].animHookIndexes, hookIdx);
		}
	}

	if (!report.scriptFound) {
		LevelMapScriptIssue& issue = addIssue(functionKeyCount > 0 ? LevelMapIssueSeverity::Warning : LevelMapIssueSeverity::Info, QStringLiteral("script-missing"),
			QCoreApplication::translate("SlopStudioLevelMapScript", "This map has no script; idTech4 looks for %1.").arg(QDir::toNativeSeparators(report.scriptPath)));
		issue.path = report.scriptPath;
	}

	// Calls inside the map's script: callers, callees, threads, waits,
	// sys.trigger($ent) and member actions on `$entity`.
	QHash<QString, QString> entityActionsByLine; // "fn|line|name" -> action
	QSet<QString> triggeredByLine;               // "fn|line|name"
	for (const IdTech4ScriptCall& call : companion.calls) {
		if (call.function < 0) {
			continue;
		}
		const int from = rowFor({0, call.function});
		if (callLooksLikeWait(call)) {
			report.functions[from].hasWait = true;
		}
		// Member call on a `$entity` receiver: `$door.open()`, `$npc.lookAt(...)`.
		if (call.member && call.receiver.startsWith(QLatin1Char('$'))) {
			const QString entName = call.receiver.mid(1);
			entityActionsByLine.insert(QStringLiteral("%1|%2|%3").arg(call.function).arg(call.line).arg(entName), call.name);
		}
		// `sys.trigger($ent)` or helper calls taking `$ent` arguments.
		const bool isTriggerCall = call.member && call.receiver.compare(QStringLiteral("sys"), Qt::CaseInsensitive) == 0
			&& call.name.compare(QStringLiteral("trigger"), Qt::CaseInsensitive) == 0;
		for (const QString& argEnt : call.entityArguments) {
			const QString key = QStringLiteral("%1|%2|%3").arg(call.function).arg(call.line).arg(argEnt);
			if (isTriggerCall) {
				triggeredByLine.insert(key);
				entityActionsByLine.insert(key, QStringLiteral("trigger"));
				appendUnique(&report.functions[from].triggeredEntityNames, argEnt);
				const int entId = entityIdNamed(argEnt);
				if (entId >= 0) {
					appendUnique(&report.functions[from].triggeredEntityIds, entId);
				}
			} else if (!entityActionsByLine.contains(key)) {
				entityActionsByLine.insert(key, call.member ? call.name : call.name.section(QStringLiteral("::"), -1));
			}
		}
		if (call.member) {
			continue;
		}
		const IdTech4ScriptFunction& caller = companion.functions.at(call.function);
		const IdTech4ScriptFunctionLocation location = idTech4ScriptResolveCall(symbols, call.name, caller.namespacePath, caller.objectName);
		if (!location.isValid()) {
			continue;
		}
		const int to = rowFor(location);
		const QString targetName = report.functions.at(to).qualifiedName;
		appendUnique(&report.functions[from].callees, targetName);
		appendUnique(&report.functions[to].callers, report.functions.at(from).qualifiedName);
		LevelMapScriptFunctionEdge edge;
		edge.targetQualifiedName = targetName;
		edge.targetFunction = to;
		edge.line = call.line;
		edge.column = call.column;
		edge.threaded = call.thread;
		edge.external = location.source != 0;
		report.functions[from].outgoingCalls.push_back(edge);
	}

	// Global/namespace variable uses per function.
	for (const IdTech4ScriptVariableUse& use : companion.variableUses) {
		if (use.function >= 0) {
			const int fnRow = rowFor({0, use.function});
			appendUnique(&report.functions[fnRow].variableNames, use.name);
		}
	}

	// Entities the map's script names.
	for (const IdTech4ScriptEntityReference& reference : companion.entityReferences) {
		LevelMapScriptEntityReference row;
		row.name = reference.name;
		row.form = reference.form;
		row.path = report.scriptPath;
		row.line = reference.line;
		row.column = reference.column;
		const QString actionKey = QStringLiteral("%1|%2|%3").arg(reference.function).arg(reference.line).arg(reference.name);
		row.triggered = triggeredByLine.contains(actionKey);
		row.action = entityActionsByLine.value(actionKey);
		if (reference.form == IdTech4ScriptEntityReferenceForm::GetEntityPrefix) {
			row.prefixMatch = true;
			const QString foldedPrefix = reference.name.toCaseFolded();
			if (!foldedPrefix.isEmpty()) {
				for (const LevelMapEntity& entity : document.entities) {
					const QString name = levelMapIdTech4EntityName(entity);
					if (!name.isEmpty() && name.toCaseFolded().startsWith(foldedPrefix)) {
						row.matchedEntityIds.push_back(entity.id);
					}
				}
			}
			row.resolved = !row.matchedEntityIds.isEmpty();
			row.entityId = row.matchedEntityIds.isEmpty() ? -1 : row.matchedEntityIds.first();
		} else {
			row.entityId = entityIdNamed(reference.name);
			row.resolved = row.entityId >= 0;
			row.runtimeEntity = !row.resolved && isRuntimeEntityName(reference.name);
		}
		if (reference.function >= 0) {
			row.function = rowFor({0, reference.function});
			LevelMapScriptFunction& function = report.functions[row.function];
			row.functionQualifiedName = function.qualifiedName;
			appendUnique(&function.entityNames, row.prefixMatch ? (reference.name + QStringLiteral("*")) : reference.name);
			if (row.prefixMatch) {
				for (int matchedId : std::as_const(row.matchedEntityIds)) {
					appendUnique(&function.entityIds, matchedId);
				}
			} else if (row.resolved) {
				appendUnique(&function.entityIds, row.entityId);
			}
		}
		if (!row.resolved && !row.runtimeEntity) {
			LevelMapScriptIssue& issue = addIssue(LevelMapIssueSeverity::Warning, QStringLiteral("script-entity-missing"),
				reference.form == IdTech4ScriptEntityReferenceForm::Dollar
					? QCoreApplication::translate("SlopStudioLevelMapScript", "$%1 names no entity in this map.").arg(reference.name)
					: reference.form == IdTech4ScriptEntityReferenceForm::GetEntityPrefix
						? QCoreApplication::translate("SlopStudioLevelMapScript", "sys.getEntity(\"%1\" + …) matches no entity in this map.").arg(reference.name)
						: QCoreApplication::translate("SlopStudioLevelMapScript", "sys.getEntity(\"%1\") names no entity in this map.").arg(reference.name));
			issue.path = report.scriptPath;
			issue.line = reference.line;
			issue.column = reference.column;
		}
		report.entityReferences.push_back(row);
	}

	// What runs at map start.
	const IdTech4ScriptFunctionLocation main = idTech4ScriptFindFunction(symbols, QStringLiteral("main"));
	if (main.isValid() && report.outlines.at(main.source).functions.at(main.function).definition) {
		report.mainFunction = rowFor(main);
		report.startFunctions.push_back(report.mainFunction);
	}
	for (const LevelMapScriptCall& call : std::as_const(report.calls)) {
		if (call.worldspawn && call.resolved && call.function >= 0) {
			appendUnique(&report.startFunctions, call.function);
		}
	}

	// Mark entry points and propagate reachability across function calls.
	QQueue<int> reachQueue;
	for (int i = 0; i < report.functions.size(); ++i) {
		LevelMapScriptFunction& fn = report.functions[i];
		fn.isEntryPoint = report.startFunctions.contains(i) || !fn.calledByEntities.isEmpty() || !fn.animHookIndexes.isEmpty();
		if (fn.isEntryPoint) {
			fn.reachable = true;
			reachQueue.enqueue(i);
		}
	}
	while (!reachQueue.isEmpty()) {
		const int current = reachQueue.dequeue();
		for (const LevelMapScriptFunctionEdge& edge : report.functions.at(current).outgoingCalls) {
			if (edge.targetFunction >= 0 && edge.targetFunction < report.functions.size() && !report.functions[edge.targetFunction].reachable) {
				report.functions[edge.targetFunction].reachable = true;
				reachQueue.enqueue(edge.targetFunction);
			}
		}
	}
	if (report.scriptFound) {
		if (report.startFunctions.isEmpty()) {
			LevelMapScriptIssue& issue = addIssue(LevelMapIssueSeverity::Info, QStringLiteral("script-no-entry"),
				QCoreApplication::translate("SlopStudioLevelMapScript", "Nothing in the map's script runs when the map starts: it has no main at global scope and no worldspawn call key names one of its functions."));
			issue.path = report.scriptPath;
			if (worldspawnId >= 0) {
				issue.objectId = entityObjectId(worldspawnId);
				issue.entityId = worldspawnId;
			}
		}
		// A main inside a namespace runs only when a key names it.
		for (int index = 0; index < companion.functions.size(); ++index) {
			const IdTech4ScriptFunction& function = companion.functions.at(index);
			if (!function.definition || function.name != QStringLiteral("main") || function.namespacePath.isEmpty() || !function.objectName.isEmpty()) {
				continue;
			}
			const int row = rowFor({0, index});
			if (report.startFunctions.contains(row) || !report.functions.at(row).callers.isEmpty()
				|| !report.functions.at(row).calledByEntities.isEmpty() || !report.functions.at(row).animHookIndexes.isEmpty()) {
				continue;
			}
			LevelMapScriptIssue& issue = addIssue(LevelMapIssueSeverity::Warning, QStringLiteral("script-main-not-called"),
				QCoreApplication::translate("SlopStudioLevelMapScript", "%1 never runs: worldspawn needs a call key naming it.").arg(function.qualifiedName));
			issue.path = report.scriptPath;
			issue.line = function.line;
			issue.column = function.column;
			issue.functionName = function.qualifiedName;
			if (worldspawnId >= 0) {
				issue.objectId = entityObjectId(worldspawnId);
				issue.entityId = worldspawnId;
			}
		}
	}

	// The map script's own syntax problems.
	for (const IdTech4ScriptDiagnostic& diagnostic : companion.diagnostics) {
		LevelMapScriptIssue& issue = addIssue(severityFromId(diagnostic.severity), QStringLiteral("script-") + diagnostic.code, diagnostic.message);
		issue.path = report.scriptPath;
		issue.line = diagnostic.line;
		issue.column = diagnostic.column;
	}
	return report;
}

QVector<LevelMapIssue> levelMapScriptLevelIssues(const LevelMapScriptReport& report)
{
	QVector<LevelMapIssue> issues;
	issues.reserve(report.issues.size());
	for (const LevelMapScriptIssue& issue : report.issues) {
		LevelMapIssue row;
		row.severity = issue.severity;
		row.code = issue.code;
		row.message = issue.message;
		row.objectId = issue.objectId;
		row.line = issue.mapLine;
		issues.push_back(row);
	}
	return issues;
}

QJsonObject levelMapScriptReportJson(const LevelMapScriptReport& report)
{
	QJsonObject object;
	object.insert(QStringLiteral("idTech4"), report.idTech4);
	object.insert(QStringLiteral("map"), report.mapPath);
	object.insert(QStringLiteral("script"), report.scriptPath);
	if (report.scriptFromArchive) {
		object.insert(QStringLiteral("scriptArchive"), report.scriptArchivePath);
		object.insert(QStringLiteral("scriptVirtualPath"), report.scriptVirtualPath);
	}
	object.insert(QStringLiteral("scriptFound"), report.scriptFound);
	object.insert(QStringLiteral("gameFolder"), report.gameFolder);
	object.insert(QStringLiteral("hasMain"), report.hasMain());
	object.insert(QStringLiteral("includes"), QJsonArray::fromStringList(report.includes));
	QJsonArray sources;
	for (const LevelMapScriptSourceInfo& source : report.sources) {
		sources.append(QJsonObject {
			{QStringLiteral("path"), source.path},
			{QStringLiteral("companion"), source.companion},
			{QStringLiteral("lines"), source.lineCount},
			{QStringLiteral("functions"), source.functionCount},
			{QStringLiteral("diagnostics"), source.diagnosticCount},
		});
	}
	object.insert(QStringLiteral("sources"), sources);
	QJsonArray functions;
	for (const LevelMapScriptFunction& function : report.functions) {
		QJsonArray entityIds;
		for (int id : function.entityIds) {
			entityIds.append(id);
		}
		QJsonArray calledBy;
		for (int id : function.calledByEntities) {
			calledBy.append(id);
		}
		QJsonArray triggeredIds;
		for (int id : function.triggeredEntityIds) {
			triggeredIds.append(id);
		}
		QJsonArray threadedCallees;
		for (const LevelMapScriptFunctionEdge& edge : function.outgoingCalls) {
			if (edge.threaded && !threadedCallees.contains(edge.targetQualifiedName)) {
				threadedCallees.append(edge.targetQualifiedName);
			}
		}
		functions.append(QJsonObject {
			{QStringLiteral("name"), function.name},
			{QStringLiteral("qualifiedName"), function.qualifiedName},
			{QStringLiteral("signature"), function.signature},
			{QStringLiteral("object"), function.objectName},
			{QStringLiteral("path"), function.path},
			{QStringLiteral("companion"), function.source == 0},
			{QStringLiteral("line"), function.line},
			{QStringLiteral("column"), function.column},
			{QStringLiteral("bodyStartLine"), function.bodyStartLine},
			{QStringLiteral("bodyEndLine"), function.bodyEndLine},
			{QStringLiteral("definition"), function.definition},
			{QStringLiteral("callers"), QJsonArray::fromStringList(function.callers)},
			{QStringLiteral("callees"), QJsonArray::fromStringList(function.callees)},
			{QStringLiteral("threadedCallees"), threadedCallees},
			{QStringLiteral("calledByEntities"), calledBy},
			{QStringLiteral("animHooks"), static_cast<int>(function.animHookIndexes.size())},
			{QStringLiteral("entityNames"), QJsonArray::fromStringList(function.entityNames)},
			{QStringLiteral("entityIds"), entityIds},
			{QStringLiteral("triggeredEntityNames"), QJsonArray::fromStringList(function.triggeredEntityNames)},
			{QStringLiteral("triggeredEntityIds"), triggeredIds},
			{QStringLiteral("variables"), QJsonArray::fromStringList(function.variableNames)},
			{QStringLiteral("hasWait"), function.hasWait},
			{QStringLiteral("reachable"), function.reachable},
		});
	}
	object.insert(QStringLiteral("functions"), functions);
	QJsonArray calls;
	for (const LevelMapScriptCall& call : report.calls) {
		calls.append(QJsonObject {
			{QStringLiteral("entityId"), call.entityId},
			{QStringLiteral("objectId"), entityObjectId(call.entityId)},
			{QStringLiteral("entityName"), call.entityName},
			{QStringLiteral("className"), call.className},
			{QStringLiteral("worldspawn"), call.worldspawn},
			{QStringLiteral("key"), call.key},
			{QStringLiteral("value"), call.value},
			{QStringLiteral("mapLine"), call.mapLine},
			{QStringLiteral("objectMethod"), call.objectMethod},
			{QStringLiteral("resolved"), call.resolved},
			{QStringLiteral("function"), call.functionQualifiedName},
			{QStringLiteral("path"), call.path},
			{QStringLiteral("line"), call.line},
			{QStringLiteral("column"), call.column},
			{QStringLiteral("canCreateFunction"), call.canCreateFunction},
		});
	}
	object.insert(QStringLiteral("calls"), calls);
	QJsonArray references;
	for (const LevelMapScriptEntityReference& reference : report.entityReferences) {
		const QString form = reference.form == IdTech4ScriptEntityReferenceForm::Dollar ? QStringLiteral("dollar")
			: reference.form == IdTech4ScriptEntityReferenceForm::GetEntityPrefix     ? QStringLiteral("getEntityPrefix")
																					  : QStringLiteral("getEntity");
		QJsonObject refObj {
			{QStringLiteral("name"), reference.name},
			{QStringLiteral("form"), form},
			{QStringLiteral("path"), reference.path},
			{QStringLiteral("line"), reference.line},
			{QStringLiteral("column"), reference.column},
			{QStringLiteral("function"), reference.functionQualifiedName},
			{QStringLiteral("resolved"), reference.resolved},
			{QStringLiteral("entityId"), reference.entityId},
			{QStringLiteral("runtimeEntity"), reference.runtimeEntity},
		};
		if (reference.triggered) {
			refObj.insert(QStringLiteral("triggered"), true);
		}
		if (!reference.action.isEmpty()) {
			refObj.insert(QStringLiteral("action"), reference.action);
		}
		if (reference.prefixMatch) {
			QJsonArray matched;
			for (int id : reference.matchedEntityIds) {
				matched.append(id);
			}
			refObj.insert(QStringLiteral("prefixMatch"), true);
			refObj.insert(QStringLiteral("matchedEntityIds"), matched);
		}
		references.append(refObj);
	}
	object.insert(QStringLiteral("entityReferences"), references);
	if (!report.animHooks.isEmpty()) {
		QJsonArray hooks;
		for (const LevelMapScriptAnimHook& hook : report.animHooks) {
			hooks.append(QJsonObject {
				{QStringLiteral("def"), hook.defPath},
				{QStringLiteral("model"), hook.modelName},
				{QStringLiteral("anim"), hook.animName},
				{QStringLiteral("frames"), hook.frames},
				{QStringLiteral("function"), hook.functionQualifiedName.isEmpty() ? hook.functionName : hook.functionQualifiedName},
				{QStringLiteral("line"), hook.line},
				{QStringLiteral("resolved"), hook.resolved},
			});
		}
		object.insert(QStringLiteral("animHooks"), hooks);
	}
	QJsonArray starts;
	for (int index : report.startFunctions) {
		starts.append(report.functions.at(index).qualifiedName);
	}
	object.insert(QStringLiteral("startFunctions"), starts);
	QJsonArray issues;
	for (const LevelMapScriptIssue& issue : report.issues) {
		issues.append(QJsonObject {
			{QStringLiteral("severity"), severityId(issue.severity)},
			{QStringLiteral("code"), issue.code},
			{QStringLiteral("message"), issue.message},
			{QStringLiteral("objectId"), issue.objectId},
			{QStringLiteral("mapLine"), issue.mapLine},
			{QStringLiteral("path"), issue.path},
			{QStringLiteral("line"), issue.line},
			{QStringLiteral("column"), issue.column},
			{QStringLiteral("functionName"), issue.functionName},
			{QStringLiteral("canCreateFunction"), issue.canCreateFunction},
		});
	}
	object.insert(QStringLiteral("issues"), issues);
	object.insert(QStringLiteral("errorCount"), report.errorCount());
	object.insert(QStringLiteral("warningCount"), report.warningCount());
	return object;
}

QStringList levelMapScriptReportLines(const LevelMapScriptReport& report)
{
	QStringList lines;
	if (!report.idTech4) {
		lines << QCoreApplication::translate("SlopStudioLevelMapScript", "Map scripts belong to idTech4 maps; this map is not one.");
		return lines;
	}
	lines << (report.scriptFound ? QCoreApplication::translate("SlopStudioLevelMapScript", "Map script: %1").arg(QDir::toNativeSeparators(report.scriptPath))
								 : QCoreApplication::translate("SlopStudioLevelMapScript", "Map script: none (idTech4 looks for %1)").arg(QDir::toNativeSeparators(report.scriptPath)));
	if (report.sources.size() > 1) {
		lines << QCoreApplication::translate("SlopStudioLevelMapScript", "Other scripts read: %1").arg(report.sources.size() - 1);
	}
	QStringList starts;
	for (int index : report.startFunctions) {
		starts << report.functions.at(index).qualifiedName;
	}
	lines << (starts.isEmpty() ? QCoreApplication::translate("SlopStudioLevelMapScript", "Runs at map start: nothing")
							   : QCoreApplication::translate("SlopStudioLevelMapScript", "Runs at map start: %1").arg(starts.join(QStringLiteral(", "))));
	lines << QCoreApplication::translate("SlopStudioLevelMapScript", "Functions:");
	int shown = 0;
	for (const LevelMapScriptFunction& function : report.functions) {
		if (function.source != 0) {
			continue;
		}
		++shown;
		QStringList details;
		if (!function.definition) {
			details << QCoreApplication::translate("SlopStudioLevelMapScript", "declared only");
		}
		const int entityCallers = int(function.calledByEntities.size());
		if (entityCallers > 0) {
			details << QCoreApplication::translate("SlopStudioLevelMapScript", "called by %n entity(s)", nullptr, entityCallers);
		}
		if (!function.callers.isEmpty()) {
			details << QCoreApplication::translate("SlopStudioLevelMapScript", "called by %1").arg(function.callers.join(QStringLiteral(", ")));
		}
		if (!function.entityNames.isEmpty()) {
			details << QCoreApplication::translate("SlopStudioLevelMapScript", "names %1").arg(function.entityNames.join(QStringLiteral(", ")));
		}
		const QString where = QCoreApplication::translate("SlopStudioLevelMapScript", "line %1").arg(function.line);
		const QString head = QStringLiteral("  %1  %2  %3").arg(function.qualifiedName, function.signature, where);
		lines << (details.isEmpty() ? head : QStringLiteral("%1  (%2)").arg(head, details.join(QStringLiteral("; "))));
	}
	if (shown == 0) {
		lines << QCoreApplication::translate("SlopStudioLevelMapScript", "  none");
	}
	lines << QCoreApplication::translate("SlopStudioLevelMapScript", "Entity calls:");
	for (const LevelMapScriptCall& call : report.calls) {
		const QString who = call.worldspawn ? QStringLiteral("worldspawn") : (call.entityName.isEmpty() ? QStringLiteral("%1 %2").arg(call.className).arg(call.entityId) : call.entityName);
		QString state;
		if (call.resolved) {
			state = QStringLiteral("%1:%2").arg(QFileInfo(call.path).fileName()).arg(call.line);
		} else if (call.objectMethod) {
			state = QCoreApplication::translate("SlopStudioLevelMapScript", "method of its targets");
		} else {
			state = QCoreApplication::translate("SlopStudioLevelMapScript", "missing");
		}
		lines << QStringLiteral("  %1  %2 = %3  -> %4").arg(who, call.key, call.value, state);
	}
	if (report.calls.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioLevelMapScript", "  none");
	}
	if (!report.animHooks.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioLevelMapScript", "Animation frame hooks (%1):").arg(report.animHooks.size());
		for (const LevelMapScriptAnimHook& hook : report.animHooks) {
			lines << QStringLiteral("  %1 (%2 frame %3) -> %4")
						 .arg(hook.modelName.isEmpty() ? QFileInfo(hook.defPath).fileName() : hook.modelName,
							 hook.animName.isEmpty() ? QStringLiteral("anim") : hook.animName, hook.frames,
							 hook.functionQualifiedName.isEmpty() ? hook.functionName : hook.functionQualifiedName);
		}
	}
	int unresolved = 0;
	for (const LevelMapScriptEntityReference& reference : report.entityReferences) {
		unresolved += !reference.resolved && !reference.runtimeEntity ? 1 : 0;
	}
	lines << QCoreApplication::translate("SlopStudioLevelMapScript", "Entity references: %1 (%2 not in the map)").arg(report.entityReferences.size()).arg(unresolved);
	if (report.issues.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioLevelMapScript", "No script problems found.");
	} else {
		lines << QCoreApplication::translate("SlopStudioLevelMapScript", "Issues:");
		for (const LevelMapScriptIssue& issue : report.issues) {
			QString where;
			if (issue.line > 0) {
				where = QStringLiteral(" [%1:%2]").arg(QFileInfo(issue.path).fileName()).arg(issue.line);
			} else if (!issue.objectId.isEmpty()) {
				where = QStringLiteral(" [%1]").arg(issue.objectId);
			}
			lines << QStringLiteral("  %1 %2: %3%4").arg(severityId(issue.severity), issue.code, issue.message, where);
		}
	}
	return lines;
}

// --- Edits -------------------------------------------------------------------------------

namespace {

// The leading whitespace of the line holding `offset`.
QString indentationAt(const QString& text, qsizetype offset)
{
	qsizetype start = offset;
	while (start > 0 && text.at(start - 1) != QLatin1Char('\n') && text.at(start - 1) != QLatin1Char('\r')) {
		--start;
	}
	qsizetype end = start;
	while (end < text.size() && (text.at(end) == QLatin1Char(' ') || text.at(end) == QLatin1Char('\t'))) {
		++end;
	}
	return text.mid(start, end - start);
}

qsizetype lineStartOf(const QString& text, qsizetype offset)
{
	qsizetype start = offset;
	while (start > 0 && text.at(start - 1) != QLatin1Char('\n') && text.at(start - 1) != QLatin1Char('\r')) {
		--start;
	}
	return start;
}

// The text's indentation step: a tab, or the smallest run of leading spaces.
QString indentUnit(const QString& text)
{
	int smallest = 0;
	qsizetype at = 0;
	while (at < text.size()) {
		qsizetype end = at;
		while (end < text.size() && text.at(end) != QLatin1Char('\n')) {
			++end;
		}
		if (at < end) {
			if (text.at(at) == QLatin1Char('\t')) {
				return QStringLiteral("\t");
			}
			int spaces = 0;
			while (at + spaces < end && text.at(at + spaces) == QLatin1Char(' ')) {
				++spaces;
			}
			if (spaces > 0 && at + spaces < end && !text.at(at + spaces).isSpace() && (smallest == 0 || spaces < smallest)) {
				smallest = spaces;
			}
		}
		at = end + 1;
	}
	return smallest > 0 ? QString(std::min(smallest, 8), QLatin1Char(' ')) : QStringLiteral("\t");
}

int lineOfOffset(const QString& text, qsizetype offset)
{
	return static_cast<int>(QStringView(text).left(offset).count(QLatin1Char('\n'))) + 1;
}

bool bracesOnOwnLine(const IdTech4ScriptOutline& outline)
{
	int ownLine = 0;
	int sameLine = 0;
	for (const IdTech4ScriptFunction& function : outline.functions) {
		if (function.definition) {
			(function.bodyStartLine > function.line ? ownLine : sameLine) += 1;
		}
	}
	return ownLine > sameLine;
}

// Whether the text's namespaces indent their functions further than the
// `namespace` line itself; without one to judge by, they do not.
bool namespacesIndentContents(const QString& text, const IdTech4ScriptOutline& outline)
{
	int indented = 0;
	int flush = 0;
	for (const IdTech4ScriptFunction& function : outline.functions) {
		if (function.namespacePath.isEmpty() || !function.objectName.isEmpty()) {
			continue;
		}
		for (const IdTech4ScriptNamespace& space : outline.namespaces) {
			if (space.qualifiedName == function.namespacePath && function.startOffset > space.openBraceOffset
				&& (space.closeBraceOffset < 0 || function.startOffset < space.closeBraceOffset)) {
				const qsizetype keyword = space.openBraceOffset;
				(indentationAt(text, function.startOffset).size() > indentationAt(text, keyword).size() ? indented : flush) += 1;
				break;
			}
		}
	}
	return indented > flush;
}

// The text of a new empty function at `indent`, its caret line (0-based
// within the block) and the caret's indentation.
QStringList functionStubLines(const QString& name, const QString& indent, const QString& unit, bool ownLineBraces, int* caretLine)
{
	QStringList lines;
	if (ownLineBraces) {
		lines << indent + QStringLiteral("void %1()").arg(name) << indent + QStringLiteral("{");
	} else {
		lines << indent + QStringLiteral("void %1() {").arg(name);
	}
	*caretLine = static_cast<int>(lines.size());
	lines << indent + unit << indent + QStringLiteral("}");
	return lines;
}

} // namespace

LevelMapScriptEdit levelMapScriptAddFunction(const QString& scriptText, const QString& functionName)
{
	LevelMapScriptEdit edit;
	const QString name = functionName.trimmed();
	if (!idTech4ScriptIsQualifiedName(name)) {
		edit.error = QCoreApplication::translate("SlopStudioLevelMapScript", "\"%1\" is not a function name the script language accepts.").arg(name);
		return edit;
	}
	const IdTech4ScriptOutline outline = parseIdTech4Script(scriptText);
	for (const IdTech4ScriptDiagnostic& diagnostic : outline.diagnostics) {
		if (diagnostic.code == QStringLiteral("unclosed-brace") || diagnostic.code == QStringLiteral("unexpected-closing-brace")
			|| diagnostic.code == QStringLiteral("unterminated-comment")) {
			edit.error = QCoreApplication::translate("SlopStudioLevelMapScript", "The script's braces or comments do not balance (line %1); fix that first, then add the function.").arg(diagnostic.line);
			return edit;
		}
	}
	const QVector<IdTech4ScriptOutline> sources {outline};
	const IdTech4ScriptSymbolIndex symbols = idTech4ScriptSymbolIndex(sources);
	const IdTech4ScriptFunctionLocation existing = idTech4ScriptFindFunction(symbols, name);
	if (existing.isValid() && outline.functions.at(existing.function).definition) {
		const IdTech4ScriptFunction& function = outline.functions.at(existing.function);
		edit.succeeded = true;
		edit.alreadyDefined = true;
		edit.text = scriptText;
		edit.line = function.line;
		edit.column = function.column;
		return edit;
	}
	const QStringList parts = name.split(QStringLiteral("::"));
	const QStringList namespaceParts = parts.mid(0, parts.size() - 1);
	if (!namespaceParts.isEmpty() && symbols.objectBases.contains(namespaceParts.join(QStringLiteral("::")))) {
		edit.error = QCoreApplication::translate("SlopStudioLevelMapScript", "%1 names a method of object %2; declare it in the object and write its body in the Code page.")
						 .arg(name, namespaceParts.join(QStringLiteral("::")));
		return edit;
	}

	// The deepest namespace on the way that the text already has (its last
	// block), and the ones still to open inside it.
	int target = -1;
	int existingDepth = 0;
	for (int depth = static_cast<int>(namespaceParts.size()); depth > 0 && target < 0; --depth) {
		const QString qualified = namespaceParts.mid(0, depth).join(QStringLiteral("::"));
		for (int index = 0; index < outline.namespaces.size(); ++index) {
			const IdTech4ScriptNamespace& space = outline.namespaces.at(index);
			if (space.qualifiedName == qualified && space.closeBraceOffset >= 0) {
				target = index;
				existingDepth = depth;
			}
		}
	}
	const QStringList openParts = namespaceParts.mid(existingDepth);
	const QString eol = outline.lineEnding;
	const QString unit = indentUnit(scriptText);
	const bool ownLine = bracesOnOwnLine(outline);

	// Whether this text indents what a namespace holds; id's own map scripts
	// mostly do not, and nor does levelMapScriptTemplate().
	const bool indentsContents = namespacesIndentContents(scriptText, outline);
	QString baseIndent;
	qsizetype offset = scriptText.size();
	QString lead;
	QString trail = eol;
	if (target >= 0) {
		const IdTech4ScriptNamespace& space = outline.namespaces.at(target);
		// Indent as the namespace's own functions are, else as the text does.
		bool found = false;
		for (const IdTech4ScriptFunction& function : outline.functions) {
			if (function.namespacePath == space.qualifiedName && function.objectName.isEmpty() && function.startOffset > space.openBraceOffset
				&& function.startOffset < space.closeBraceOffset) {
				baseIndent = indentationAt(scriptText, function.startOffset);
				found = true;
			}
		}
		if (!found) {
			baseIndent = indentationAt(scriptText, space.openBraceOffset) + (indentsContents ? unit : QString());
		}
		const qsizetype closeLineStart = lineStartOf(scriptText, space.closeBraceOffset);
		const bool braceStartsLine = QStringView(scriptText).mid(closeLineStart, space.closeBraceOffset - closeLineStart).trimmed().isEmpty();
		if (braceStartsLine) {
			offset = closeLineStart;
			// Keep the spacing the namespace had: a blank line before the new
			// function unless the namespace opens just above, and a blank
			// line after it when one stood before the closing brace.
			qsizetype previousEnd = closeLineStart;
			if (previousEnd > 0 && scriptText.at(previousEnd - 1) == QLatin1Char('\n')) {
				--previousEnd;
			}
			if (previousEnd > 0 && scriptText.at(previousEnd - 1) == QLatin1Char('\r')) {
				--previousEnd;
			}
			const qsizetype previousStart = lineStartOf(scriptText, previousEnd);
			const QString previous = scriptText.mid(previousStart, previousEnd - previousStart).trimmed();
			if (previous.isEmpty()) {
				trail = eol + eol;
			} else if (!previous.endsWith(QLatin1Char('{'))) {
				lead = eol;
			}
		} else {
			offset = space.closeBraceOffset;
			lead = eol;
		}
	} else if (!scriptText.isEmpty()) {
		// At the end of the file, after a blank line.
		qsizetype contentEnd = scriptText.size();
		if (scriptText.endsWith(QStringLiteral("\r\n"))) {
			contentEnd -= 2;
		} else if (scriptText.endsWith(QLatin1Char('\n')) || scriptText.endsWith(QLatin1Char('\r'))) {
			contentEnd -= 1;
		} else {
			lead = eol;
		}
		const qsizetype lastStart = lineStartOf(scriptText, contentEnd);
		if (!QStringView(scriptText).mid(lastStart, contentEnd - lastStart).trimmed().isEmpty()) {
			lead += eol;
		}
	}

	QStringList block;
	QStringList indents;
	QString indent = baseIndent;
	QString openedPath = target >= 0 ? outline.namespaces.at(target).qualifiedName : QString();
	for (const QString& part : openParts) {
		block << indent + QStringLiteral("namespace %1 {").arg(part) << QString();
		indents << indent;
		openedPath = openedPath.isEmpty() ? part : openedPath + QStringLiteral("::") + part;
		edit.createdNamespaces << openedPath;
		if (indentsContents) {
			indent += unit;
		}
	}
	int caret = 0;
	const QStringList stub = functionStubLines(parts.last(), indent, unit, ownLine, &caret);
	const int caretInBlock = static_cast<int>(block.size()) + caret;
	block << stub;
	for (qsizetype index = indents.size() - 1; index >= 0; --index) {
		block << QString() << indents.at(index) + QStringLiteral("}");
	}
	edit.insertedText = lead + block.join(eol) + trail;
	edit.offset = offset;
	edit.text = scriptText.left(offset) + edit.insertedText + scriptText.mid(offset);
	edit.line = lineOfOffset(scriptText, offset) + static_cast<int>(QStringView(lead).count(QLatin1Char('\n'))) + caretInBlock;
	edit.column = static_cast<int>(stub.at(caret).size()) + 1;
	edit.succeeded = true;
	edit.changed = true;
	return edit;
}

QString levelMapScriptNamespaceName(const QString& mapPath)
{
	QString stem = QFileInfo(mapPath).completeBaseName().toLower();
	if (stem.isEmpty()) {
		stem = QStringLiteral("untitled");
	}
	for (QChar& c : stem) {
		const char16_t u = c.unicode();
		const bool ok = (u >= u'a' && u <= u'z') || (u >= u'0' && u <= u'9') || u == u'_';
		if (!ok) {
			c = QLatin1Char('_');
		}
	}
	return QStringLiteral("map_") + stem;
}

LevelMapScriptTemplate levelMapScriptTemplate(const QString& mapPath, const LevelMapDocument* document, const QString& lineEnding)
{
	LevelMapScriptTemplate result;
	result.namespaceName = levelMapScriptNamespaceName(mapPath);
	result.mainFunction = result.namespaceName + QStringLiteral("::main");
	QSet<QString> used;
	if (document) {
		for (const LevelMapEntity& entity : document->entities) {
			if (isWorldspawn(entity)) {
				for (const LevelMapProperty& property : entity.properties) {
					used.insert(property.key.toLower());
				}
				break;
			}
		}
	}
	result.worldspawnKey = QStringLiteral("call");
	for (int number = 2; used.contains(result.worldspawnKey) && number < 10000; ++number) {
		result.worldspawnKey = QStringLiteral("call%1").arg(number);
	}
	const QString eol = lineEnding.isEmpty() ? QStringLiteral("\n") : lineEnding;
	const QStringList lines {
		QStringLiteral("namespace %1 {").arg(result.namespaceName),
		QString(),
		QStringLiteral("void main() {"),
		QStringLiteral("\t"),
		QStringLiteral("}"),
		QString(),
		QStringLiteral("}"),
	};
	result.text = lines.join(eol) + eol;
	result.line = 4;
	result.column = 2;
	return result;
}

} // namespace slopstudio
