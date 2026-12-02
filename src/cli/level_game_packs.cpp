#include "cli/level_game_packs.h"

#include "core/level_game_packs.h"
#include "core/level_map.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSaveFile>

namespace slopstudio::cli {

namespace {

constexpr int kExitUsage = 2;
constexpr int kExitNotFound = 3;
constexpr int kExitValidation = 4;
constexpr int kExitIo = 5;

QString optionValue(const QStringList& args, const QString& flag)
{
	const QString prefix = flag + QLatin1Char('=');
	for (qsizetype i = 1; i < args.size(); ++i) {
		const QString& arg = args.at(i);
		if (arg == flag && i + 1 < args.size()) {
			return args.at(i + 1);
		}
		if (arg.startsWith(prefix)) {
			return arg.mid(prefix.size());
		}
	}
	return {};
}

QStringList optionValues(const QStringList& args, const QString& flag)
{
	QStringList values;
	const QString prefix = flag + QLatin1Char('=');
	for (qsizetype i = 1; i < args.size(); ++i) {
		const QString& arg = args.at(i);
		if (arg == flag && i + 1 < args.size()) {
			values << args.at(i + 1);
			++i;
		} else if (arg.startsWith(prefix)) {
			values << arg.mid(prefix.size());
		}
	}
	return values;
}

bool hasFlag(const QStringList& args, const QString& flag)
{
	for (qsizetype i = 1; i < args.size(); ++i) {
		if (args.at(i) == flag) {
			return true;
		}
	}
	return false;
}

QStringList positionalTokens(const QStringList& args, const QStringList& valueOptions)
{
	static const QStringList globalValueOptions {
		QStringLiteral("--settings-file"), QStringLiteral("--locale"), QStringLiteral("--catalog-root"),
	};
	QStringList tokens;
	for (qsizetype i = 1; i < args.size(); ++i) {
		const QString& arg = args.at(i);
		if (valueOptions.contains(arg) || globalValueOptions.contains(arg)) {
			++i;
			continue;
		}
		if (arg.startsWith(QStringLiteral("--"))) {
			continue;
		}
		tokens << arg;
	}
	return tokens;
}

QStringList parseModIds(const QStringList& args)
{
	QStringList modIds;
	for (const QString& csv : optionValues(args, QStringLiteral("--mods"))) {
		for (const QString& part : csv.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			const QString trimmed = part.trimmed();
			if (!trimmed.isEmpty() && !modIds.contains(trimmed, Qt::CaseInsensitive)) {
				modIds << trimmed;
			}
		}
	}
	for (const QString& single : optionValues(args, QStringLiteral("--mod"))) {
		const QString trimmed = single.trimmed();
		if (!trimmed.isEmpty() && !modIds.contains(trimmed, Qt::CaseInsensitive)) {
			modIds << trimmed;
		}
	}
	return modIds;
}

bool writeExportFile(const QString& path, const QByteArray& bytes, bool overwrite, QString* error)
{
	const QFileInfo info(path);
	if (info.exists() && !overwrite) {
		if (error) {
			*error = QStringLiteral("Output file already exists (pass --overwrite to replace): %1").arg(QDir::toNativeSeparators(path));
		}
		return false;
	}
	if (!info.dir().exists() && !QDir().mkpath(info.dir().absolutePath())) {
		if (error) {
			*error = QStringLiteral("Unable to create output directory: %1").arg(QDir::toNativeSeparators(info.dir().absolutePath()));
		}
		return false;
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
		if (error) {
			*error = QStringLiteral("Unable to write %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	return true;
}

} // namespace

LevelGamePacksCliResult runLevelMapPacks(const QStringList& arguments)
{
	LevelGamePacksCliResult result;
	const QString engineFilter = optionValue(arguments, QStringLiteral("--engine")).trimmed().toLower();
	const QString gameFilter = optionValue(arguments, QStringLiteral("--game")).trimmed().toLower();
	const QStringList customDirs = optionValues(arguments, QStringLiteral("--custom-dir"));

	QVector<LevelGamePack> customGames;
	QVector<LevelModPack> customMods;
	QStringList warnings;
	if (!customDirs.isEmpty()) {
		discoverCustomLevelPacks(customDirs, &customGames, &customMods, &warnings);
	}

	GameEngineFamily requiredFamily = GameEngineFamily::Unknown;
	if (!engineFilter.isEmpty()) {
		requiredFamily = gameEngineFamilyFromId(engineFilter);
		if (requiredFamily == GameEngineFamily::Unknown) {
			result.exitCode = kExitUsage;
			result.error = QStringLiteral("Unknown --engine value '%1'. Expected idtech1, idtech2, idtech3, or idtech4.").arg(engineFilter);
			return result;
		}
	}

	QVector<LevelGamePack> allGames = builtinLevelGamePacks();
	allGames += customGames;
	QVector<LevelModPack> allMods = builtinLevelModPacks();
	allMods += customMods;

	QJsonArray gamesArray;
	QJsonArray modsArray;

	for (const LevelGamePack& pack : std::as_const(allGames)) {
		if (requiredFamily != GameEngineFamily::Unknown && pack.engineFamily != requiredFamily) {
			continue;
		}
		if (!gameFilter.isEmpty() && pack.id.compare(gameFilter, Qt::CaseInsensitive) != 0) {
			continue;
		}
		gamesArray.append(levelGamePackJson(pack));
		const QVector<LevelModPack> compatible = levelModPacksForGame(pack.id, customMods);
		result.lines << QStringLiteral("%1\t%2\t%3\t%4\t%5 mod(s)")
							.arg(pack.id, gameEngineFamilyId(pack.engineFamily), pack.displayName, levelPackMapDialectId(pack.defaultDialect))
							.arg(compatible.size());
	}

	if (!gameFilter.isEmpty()) {
		const QVector<LevelModPack> compatible = levelModPacksForGame(gameFilter, customMods);
		if (gamesArray.isEmpty()) {
			result.exitCode = kExitNotFound;
			result.error = QStringLiteral("Unknown game pack: %1").arg(gameFilter);
			return result;
		}
		for (const LevelModPack& mod : compatible) {
			modsArray.append(levelModPackJson(mod));
			result.lines << QStringLiteral("  + %1\t%2\t%3").arg(mod.id, mod.displayName, mod.modDirectory.isEmpty() ? QStringLiteral("-") : mod.modDirectory);
		}
	} else {
		for (const LevelModPack& mod : std::as_const(allMods)) {
			if (requiredFamily != GameEngineFamily::Unknown) {
				bool matchesEngine = false;
				for (const QString& parentId : mod.parentGamePackIds) {
					LevelGamePack parent;
					if (levelGamePackForId(parentId, &parent, customGames) && parent.engineFamily == requiredFamily) {
						matchesEngine = true;
						break;
					}
				}
				if (!matchesEngine) {
					continue;
				}
			}
			modsArray.append(levelModPackJson(mod));
		}
	}

	result.payload.insert(QStringLiteral("gameCount"), gamesArray.size());
	result.payload.insert(QStringLiteral("modCount"), modsArray.size());
	result.payload.insert(QStringLiteral("games"), gamesArray);
	result.payload.insert(QStringLiteral("mods"), modsArray);
	if (!warnings.isEmpty()) {
		QJsonArray warnArray;
		for (const QString& warning : std::as_const(warnings)) {
			warnArray.append(warning);
		}
		result.payload.insert(QStringLiteral("warnings"), warnArray);
	}
	return result;
}

LevelGamePacksCliResult runLevelMapPackInspect(const QStringList& arguments)
{
	LevelGamePacksCliResult result;
	const QStringList valueOpts {
		QStringLiteral("--mods"), QStringLiteral("--mod"), QStringLiteral("--class"), QStringLiteral("--thing"),
		QStringLiteral("--custom-dir"), QStringLiteral("--export-json"), QStringLiteral("--export-fgd"), QStringLiteral("--export-def"),
	};
	const QStringList tokens = positionalTokens(arguments, valueOpts);
	// tokens[0] = "map", tokens[1] = "pack-inspect", tokens[2] = gamePackId
	const QString gamePackId = tokens.value(2).trimmed();
	if (gamePackId.isEmpty()) {
		result.exitCode = kExitUsage;
		result.error = QStringLiteral("map pack-inspect requires a <gamePackId> (for example quake, doom2, quake3, doom3). Run 'map packs' to list all ids.");
		return result;
	}

	const QStringList modIds = parseModIds(arguments);
	const QStringList customDirs = optionValues(arguments, QStringLiteral("--custom-dir"));
	QVector<LevelGamePack> customGames;
	QVector<LevelModPack> customMods;
	QStringList customWarnings;
	if (!customDirs.isEmpty()) {
		discoverCustomLevelPacks(customDirs, &customGames, &customMods, &customWarnings);
	}

	const LevelResolvedPack resolved = resolveLevelGamePack(gamePackId, modIds, customGames, customMods);
	if (!resolved.valid) {
		result.exitCode = kExitNotFound;
		result.error = resolved.warnings.isEmpty() ? QStringLiteral("Unknown game pack: %1").arg(gamePackId) : resolved.warnings.join(QLatin1Char(' '));
		return result;
	}

	const QString classQuery = optionValue(arguments, QStringLiteral("--class")).trimmed();
	const QString thingQuery = optionValue(arguments, QStringLiteral("--thing")).trimmed();
	const QString exportJsonPath = optionValue(arguments, QStringLiteral("--export-json")).trimmed();
	const QString exportFgdPath = optionValue(arguments, QStringLiteral("--export-fgd")).trimmed();
	const QString exportDefPath = optionValue(arguments, QStringLiteral("--export-def")).trimmed();
	const bool overwrite = hasFlag(arguments, QStringLiteral("--overwrite"));
	const bool fullCatalogues = hasFlag(arguments, QStringLiteral("--full"));

	if (!exportJsonPath.isEmpty()) {
		QString ioError;
		if (!writeExportFile(exportJsonPath, exportLevelPackJson(resolved), overwrite, &ioError)) {
			result.exitCode = kExitIo;
			result.error = ioError;
			return result;
		}
		result.payload.insert(QStringLiteral("exportedJson"), QDir::toNativeSeparators(exportJsonPath));
	}
	if (!exportFgdPath.isEmpty()) {
		QString ioError;
		if (!writeExportFile(exportFgdPath, exportLevelPackFgd(resolved).toUtf8(), overwrite, &ioError)) {
			result.exitCode = kExitIo;
			result.error = ioError;
			return result;
		}
		result.payload.insert(QStringLiteral("exportedFgd"), QDir::toNativeSeparators(exportFgdPath));
	}
	if (!exportDefPath.isEmpty()) {
		QString ioError;
		if (!writeExportFile(exportDefPath, exportLevelPackDef(resolved).toUtf8(), overwrite, &ioError)) {
			result.exitCode = kExitIo;
			result.error = ioError;
			return result;
		}
		result.payload.insert(QStringLiteral("exportedDef"), QDir::toNativeSeparators(exportDefPath));
	}

	if (!classQuery.isEmpty()) {
		EntityClassDefinition cls;
		if (!resolved.entities.classForName(classQuery, &cls)) {
			result.exitCode = kExitNotFound;
			result.error = QStringLiteral("Entity class '%1' is not defined in %2.").arg(classQuery, resolved.compositeDisplayName());
			return result;
		}
		result.payload.insert(QStringLiteral("pack"), levelResolvedPackJson(resolved, false));
		result.payload.insert(QStringLiteral("className"), cls.className);
		result.payload.insert(QStringLiteral("classKind"), entityClassKindId(cls.kind));
		result.payload.insert(QStringLiteral("description"), cls.description);
		result.payload.insert(QStringLiteral("keyCount"), cls.keys.size());
		result.payload.insert(QStringLiteral("spawnflagCount"), cls.spawnflags.size());
		result.lines = entityClassSummaryLines(cls);
		return result;
	}

	if (!thingQuery.isEmpty()) {
		bool ok = false;
		const int num = thingQuery.toInt(&ok);
		LevelPackDoomThing thing;
		if (!ok || !resolved.findDoomThing(num, &thing)) {
			result.exitCode = kExitNotFound;
			result.error = QStringLiteral("DoomEd thing '%1' is not defined in %2.").arg(thingQuery, resolved.compositeDisplayName());
			return result;
		}
		result.payload.insert(QStringLiteral("pack"), levelResolvedPackJson(resolved, false));
		result.payload.insert(QStringLiteral("thing"), QJsonObject {
			{QStringLiteral("type"), thing.type},
			{QStringLiteral("name"), thing.name},
			{QStringLiteral("category"), thing.category},
			{QStringLiteral("radius"), thing.radius},
			{QStringLiteral("height"), thing.height},
			{QStringLiteral("description"), thing.description},
			{QStringLiteral("sourcePackId"), thing.sourcePackId},
		});
		result.lines << QStringLiteral("%1  %2 [%3] (r=%4, h=%5) — %6")
							.arg(thing.type)
							.arg(thing.name, thing.category)
							.arg(thing.radius)
							.arg(thing.height)
							.arg(thing.description);
		return result;
	}

	result.payload.insert(QStringLiteral("pack"), levelResolvedPackJson(resolved, fullCatalogues));
	result.lines = levelResolvedPackSummaryLines(resolved);
	if (!customWarnings.isEmpty()) {
		result.lines += customWarnings;
	}
	return result;
}

LevelGamePacksCliResult runLevelMapPackDetect(const QStringList& arguments)
{
	LevelGamePacksCliResult result;
	const QStringList valueOpts {
		QStringLiteral("--input"), QStringLiteral("--engine"), QStringLiteral("--map"), QStringLiteral("--map-name"),
		QStringLiteral("--game"), QStringLiteral("--pack"),
	};
	const QStringList tokens = positionalTokens(arguments, valueOpts);
	const QString mapPath = hasFlag(arguments, QStringLiteral("--input")) ? optionValue(arguments, QStringLiteral("--input")) : tokens.value(2);
	if (mapPath.trimmed().isEmpty()) {
		result.exitCode = kExitUsage;
		result.error = QStringLiteral("map pack-detect requires a map or WAD path.");
		return result;
	}

	LevelMapLoadRequest loadRequest;
	loadRequest.path = mapPath;
	loadRequest.engineHint = optionValue(arguments, QStringLiteral("--engine"));
	loadRequest.mapName = hasFlag(arguments, QStringLiteral("--map-name")) ? optionValue(arguments, QStringLiteral("--map-name"))
																		   : optionValue(arguments, QStringLiteral("--map"));

	LevelMapDocument document;
	QString loadError;
	if (!loadLevelMap(loadRequest, &document, &loadError)) {
		result.exitCode = QFileInfo::exists(mapPath) ? kExitValidation : kExitNotFound;
		result.error = QStringLiteral("Unable to load map: %1").arg(loadError);
		return result;
	}

	const QString projectGameKey = optionValue(arguments, QStringLiteral("--game")).trimmed();
	const QString explicitHint = optionValue(arguments, QStringLiteral("--pack")).trimmed();
	const LevelPackDetectionResult detection = detectLevelGamePackForMap(document, projectGameKey, QString(), explicitHint);
	const LevelResolvedPack resolved = resolveLevelGamePack(detection.gamePackId, detection.modPackIds);

	QJsonArray modsArray;
	for (const QString& modId : std::as_const(detection.modPackIds)) {
		modsArray.append(modId);
	}
	result.payload.insert(QStringLiteral("gamePackId"), detection.gamePackId);
	result.payload.insert(QStringLiteral("modPackIds"), modsArray);
	result.payload.insert(QStringLiteral("confidencePercent"), detection.confidencePercent);
	result.payload.insert(QStringLiteral("reason"), detection.reason);
	result.payload.insert(QStringLiteral("pack"), levelResolvedPackJson(resolved, false));

	result.lines << QStringLiteral("Detected pack: %1 (%2%)").arg(resolved.valid ? resolved.compositeDisplayName() : detection.gamePackId).arg(detection.confidencePercent);
	result.lines << QStringLiteral("Game pack ID: %1").arg(detection.gamePackId);
	if (!detection.modPackIds.isEmpty()) {
		result.lines << QStringLiteral("Mod pack IDs: %1").arg(detection.modPackIds.join(QStringLiteral(", ")));
	}
	result.lines << QStringLiteral("Reason: %1").arg(detection.reason);
	return result;
}

} // namespace slopstudio::cli
