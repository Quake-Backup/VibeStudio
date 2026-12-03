#include "core/level_document.h"

#include "core/level_game_packs.h"
#include "core/level_udmf.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <QtEndian>

#include <algorithm>

namespace slopstudio
{
namespace
{

bool fail(QString* error, const QString& message)
{
	if (error) {
		*error = message;
	}
	return false;
}

bool samePath(const QString& left, const QString& right)
{
	if (left.isEmpty() || right.isEmpty()) {
		return false;
	}
	const QFileInfo a(left), b(right);
	const auto normalized = [](const QFileInfo& info) {
		return QDir::cleanPath(info.canonicalFilePath().isEmpty() ? info.absoluteFilePath() : info.canonicalFilePath());
	};
#ifdef Q_OS_WIN
	return normalized(a).compare(normalized(b), Qt::CaseInsensitive) == 0;
#else
	return normalized(a) == normalized(b);
#endif
}

QByteArray fileHash(const QString& path, QString* error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		fail(error, file.errorString());
		return {};
	}
	QCryptographicHash hash(QCryptographicHash::Sha256);
	if (!hash.addData(&file)) {
		fail(error, file.errorString());
		return {};
	}
	return hash.result();
}

bool cancelled(const std::function<bool()>& check, QString* error)
{
	if (!check || !check()) {
		return false;
	}
	fail(error, QCoreApplication::translate("SlopStudioLevelDocument", "The operation was cancelled; the destination was left unchanged."));
	return true;
}

bool writeChunks(QSaveFile* file, const QByteArray& bytes, QString* error, const std::function<bool()>& check)
{
	for (qsizetype offset = 0; offset < bytes.size();) {
		if (cancelled(check, error)) {
			return false;
		}
		const auto size = std::min<qsizetype>(1024 * 1024, bytes.size() - offset);
		if (file->write(bytes.constData() + offset, size) != size) {
			return fail(error, file->errorString());
		}
		offset += size;
	}
	return !cancelled(check, error);
}

bool recoveryIdValid(const QString& id)
{
	return QRegularExpression(QStringLiteral("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"))
		.match(id)
		.hasMatch();
}

QString recoveryPath(const QString& directory, const QString& id)
{
	return QDir(directory).absoluteFilePath(id + QStringLiteral(".vsrecovery"));
}

bool safeDirectory(const QString& path, QString* error)
{
	QFileInfo info(path);
	// The managed directory itself cannot redirect. Its parent may use a
	// normal platform alias (for example /var on macOS) or a user-chosen link.
	if (info.isSymLink() || info.isJunction()) {
		return fail(error, QCoreApplication::translate("SlopStudioLevelDocument",
													   "A managed backup or recovery directory cannot be a symbolic link."));
	}
	if (!QDir().mkpath(path)) {
		return fail(error, QCoreApplication::translate("SlopStudioLevelDocument", "Unable to create the backup or recovery directory."));
	}
	return true;
}

bool readRecoveryMetadata(QFile* file, LevelMapRecovery* record)
{
	const auto bad = [&]() {
		return fail(&record->error,
					QCoreApplication::translate("SlopStudioLevelDocument",
												"The recovery record is invalid, incomplete, or from an unsupported version."));
	};
	if (!file->open(QIODevice::ReadOnly) || file->size() > kLevelMapMaxDocumentBytes + 65544) {
		return bad();
	}
	const auto header = file->read(8);
	if (header.size() != 8 || !header.startsWith("VSR1")) {
		return bad();
	}
	const quint32 length = qFromLittleEndian<quint32>(header.constData() + 4);
	if (length == 0 || length > 65536) {
		return bad();
	}
	const auto metadata = QJsonDocument::fromJson(file->read(length));
	if (!metadata.isObject()) {
		return bad();
	}
	const auto object = metadata.object();
	if (object.value(QStringLiteral("schemaVersion")) != QJsonValue(1)) {
		return bad();
	}
	record->sourcePath = object.value(QStringLiteral("sourcePath")).toString();
	record->mapName = object.value(QStringLiteral("mapName")).toString();
	record->engineFamily = object.value(QStringLiteral("engineFamily")).toString();
	record->format = object.value(QStringLiteral("format")).toString();
	record->writtenUtc = QDateTime::fromString(object.value(QStringLiteral("writtenUtc")).toString(), Qt::ISODateWithMs);
	record->revision = object.value(QStringLiteral("revision")).toString().toULongLong();
	record->payloadBytes = object.value(QStringLiteral("bytes")).toInteger();
	record->contentHash = QByteArray::fromHex(object.value(QStringLiteral("sha256")).toString().toLatin1());
	record->sourceContentHash = QByteArray::fromHex(object.value(QStringLiteral("sourceSha256")).toString().toLatin1());
	record->doomGeometryChanged = object.value(QStringLiteral("doomGeometryChanged")).toBool();
	if (!record->writtenUtc.isValid() || record->payloadBytes <= 0 || record->payloadBytes > kLevelMapMaxDocumentBytes ||
		record->payloadBytes != file->size() - file->pos() || record->contentHash.size() != 32 ||
		(!record->sourceContentHash.isEmpty() && record->sourceContentHash.size() != 32) ||
		(!record->sourcePath.isEmpty() && record->sourceContentHash.size() != 32) ||
		(record->format != QStringLiteral("doom-wad") && record->format != QStringLiteral("quake-map") &&
		 record->format != QStringLiteral("quake3-map"))) {
		return bad();
	}
	return true;
}

} // namespace

QuakeMapDeclaredGame quakeMapDeclaredGame(QStringView text)
{
	if (!text.isEmpty() && text.front() == QChar(0xFEFF)) {
		text = text.sliced(1);
	}
	const qsizetype newline = text.indexOf(QLatin1Char('\n'));
	const QStringView line = text.first(newline < 0 ? text.size() : newline).trimmed();
	if (line.compare(QLatin1StringView(kQuake2MapTargetHeader).trimmed()) == 0) {
		return QuakeMapDeclaredGame::Quake2;
	}
	if (!line.startsWith(QLatin1StringView("//"))) {
		return QuakeMapDeclaredGame::None;
	}
	// TrenchBroom opens every map with "// Game: <name>", the name being its
	// game configuration's: "Quake 2" for the stock Quake II configuration.
	const QStringView comment = line.sliced(2).trimmed();
	if (!comment.startsWith(QLatin1StringView("Game:"), Qt::CaseInsensitive)) {
		return QuakeMapDeclaredGame::None;
	}
	const QStringView game = comment.sliced(5).trimmed();
	for (const QLatin1StringView name : {QLatin1StringView("Quake 2"), QLatin1StringView("Quake II"), QLatin1StringView("Quake2")}) {
		if (game.startsWith(name, Qt::CaseInsensitive) && (game.size() == name.size() || game.at(name.size()).isSpace())) {
			return QuakeMapDeclaredGame::Quake2;
		}
	}
	return QuakeMapDeclaredGame::Other;
}

QuakeMapDeclaredGame quakeMapFileDeclaredGame(const QString& path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		return QuakeMapDeclaredGame::None;
	}
	// A header line is short; a first line longer than this is not one. A
	// UTF-8 byte order mark ahead of it is not part of the comment.
	QByteArray head = file.read(512);
	if (head.startsWith("\xEF\xBB\xBF")) {
		head.remove(0, 3);
	}
	return quakeMapDeclaredGame(QString::fromLatin1(head));
}

LevelMapDoomDefaultTextures levelMapDoomDefaultTextures(LevelMapDoomFormat format)
{
	// Lump names, checked against the games' own lists: STARTAN3, FLOOR4_8 and
	// CEIL3_5 are in every Doom and Doom II IWAD; FOREST01, F_009 and F_082 are
	// in HEXEN.WAD (they are among the names Eureka's Hexen game definition
	// lists, games/hexen.ugh, https://github.com/ioan-chera/eureka-editor).
	if (format == LevelMapDoomFormat::Hexen) {
		return {QStringLiteral("FOREST01"), QStringLiteral("F_009"), QStringLiteral("F_082")};
	}
	return {QStringLiteral("STARTAN3"), QStringLiteral("FLOOR4_8"), QStringLiteral("CEIL3_5")};
}

bool createLevelMap(const LevelMapCreateRequest& request, LevelMapDocument* document, QString* error)
{
	if (error) {
		error->clear();
	}
	const QString game = request.game.trimmed().toLower();
	const LevelResolvedPack resolved = resolveLevelGamePack(game, request.modPacks);
	if (!document || !resolved.valid) {
		return fail(error, QCoreApplication::translate("SlopStudioLevelDocument",
													   "Choose a valid idTech 1-4 game pack (for example doom, doom2, hexen, doom-udmf, quake, halflife, quake2, quake3, wolfet, doom3, quake4, prey, or darkmod) for the new map."));
	}
	if (request.name.trimmed().isEmpty() || request.name.size() > 128 ||
		request.name.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f/\\\\]")))) {
		return fail(error,
					QCoreApplication::translate("SlopStudioLevelDocument",
												"Choose a map name of 1 to 128 characters without path separators or control characters."));
	}
	const LevelGamePack& pack = resolved.game;
	const bool doom = pack.mapFormat == LevelMapFormat::DoomWad;
	const bool udmf = doom && pack.defaultDialect == LevelPackMapDialect::DoomUdmf;
	const bool hexen = doom && pack.defaultDialect == LevelPackMapDialect::HexenBinary;
	const bool idTech4 = pack.engineFamily == GameEngineFamily::IdTech4;
	const bool q3 = pack.engineFamily == GameEngineFamily::IdTech3 || idTech4;
	const bool quake2 = pack.id == QStringLiteral("quake2");

	LevelMapDocument result;
	if (doom) {
		if (!udmf) {
			for (const auto& texture : {request.wallTexture, request.floorTexture, request.ceilingTexture}) {
				if (!texture.isEmpty() && !QRegularExpression(QStringLiteral("^[!-~]{1,8}$")).match(texture).hasMatch()) {
					return fail(error, QCoreApplication::translate(
										   "SlopStudioLevelDocument",
										   "Doom texture names must contain one to eight printable ASCII characters without spaces."));
				}
			}
		} else {
			for (const auto& texture : {request.wallTexture, request.floorTexture, request.ceilingTexture}) {
				if (!texture.isEmpty() && texture.contains(QRegularExpression(QStringLiteral("[\\s\"\\\\\\x00-\\x1f]")))) {
					return fail(error, QCoreApplication::translate(
										   "SlopStudioLevelDocument",
										   "UDMF texture names cannot contain spaces, quotes, backslashes, or control characters."));
				}
			}
		}
		if (!QRegularExpression(QStringLiteral("^(E[0-9]+M[0-9]+|MAP[0-9]+)$")).match(request.mapName).hasMatch() ||
			request.mapName.size() > 8) {
			return fail(error, QCoreApplication::translate("SlopStudioLevelDocument",
														   "Doom map markers must use MAP01 or E1M1 form and fit eight characters."));
		}
		result.format = LevelMapFormat::DoomWad;
		result.engineFamily = QStringLiteral("idTech1");
		result.mapName = request.mapName;
		if (udmf) {
			result.doomFormat = LevelMapDoomFormat::Udmf;
			const QString ns = resolved.udmfNamespace.isEmpty() ? QStringLiteral("zdoom") : resolved.udmfNamespace;
			const QString wall = request.wallTexture.isEmpty() ? (pack.materials.wall.isEmpty() ? QStringLiteral("STARTAN3") : pack.materials.wall)
															   : request.wallTexture;
			const QString floor = request.floorTexture.isEmpty()
				? (pack.materials.floor.isEmpty() ? QStringLiteral("FLOOR4_8") : pack.materials.floor)
				: request.floorTexture;
			const QString ceiling = request.ceilingTexture.isEmpty()
				? (pack.materials.ceiling.isEmpty() ? QStringLiteral("CEIL3_5") : pack.materials.ceiling)
				: request.ceilingTexture;
			QString textMap = QStringLiteral("namespace = \"%1\";\n").arg(ns);
			if (request.starterRoom) {
				textMap += QStringLiteral(
					"vertex { x = -256.0; y = -256.0; }\n"
					"vertex { x = -256.0; y = 256.0; }\n"
					"vertex { x = 256.0; y = 256.0; }\n"
					"vertex { x = 256.0; y = -256.0; }\n"
					"sector { heightfloor = 0; heightceiling = 128; texturefloor = \"%1\"; textureceiling = \"%2\"; lightlevel = 160; }\n"
					"sidedef { sector = 0; texturemiddle = \"%3\"; }\n"
					"sidedef { sector = 0; texturemiddle = \"%3\"; }\n"
					"sidedef { sector = 0; texturemiddle = \"%3\"; }\n"
					"sidedef { sector = 0; texturemiddle = \"%3\"; }\n"
					"linedef { v1 = 0; v2 = 1; sidefront = 0; blocking = true; }\n"
					"linedef { v1 = 1; v2 = 2; sidefront = 1; blocking = true; }\n"
					"linedef { v1 = 2; v2 = 3; sidefront = 2; blocking = true; }\n"
					"linedef { v1 = 3; v2 = 0; sidefront = 3; blocking = true; }\n"
					"thing { x = 0.0; y = 0.0; angle = 90; type = 1; skill1 = true; skill2 = true; skill3 = true; skill4 = true; skill5 = true; single = true; coop = true; dm = true; }\n")
							   .arg(floor, ceiling, wall);
			}
			const QByteArray textMapBytes = textMap.toUtf8();
			result.doomArchiveLumps << LevelMapWadSourceLump{result.mapName, {}};
			result.doomArchiveLumps << LevelMapWadSourceLump{QStringLiteral("TEXTMAP"), textMapBytes};
			result.doomArchiveLumps << LevelMapWadSourceLump{QStringLiteral("ENDMAP"), {}};
			for (const auto& lump : result.doomArchiveLumps) {
				result.doomLumpOrder << lump.name;
				result.doomLumps.insert(lump.name, lump.bytes);
			}
			if (!readLevelUdmfText(textMapBytes, &result, error)) {
				return false;
			}
			result.entities.clear();
			for (const LevelMapDoomThing& thing : std::as_const(result.doomThings)) {
				LevelMapEntity entity;
				entity.id = thing.id;
				entity.className = QStringLiteral("thing:%1").arg(thing.type);
				entity.origin = {thing.x, thing.y, thing.z, true};
				entity.properties = {
					{QStringLiteral("type"), QString::number(thing.type), 0},
					{QStringLiteral("angle"), QString::number(thing.angle), 0},
					{QStringLiteral("flags"), QString::number(thing.flags), 0},
					{QStringLiteral("origin"),
						QStringLiteral("%1 %2 %3").arg(QString::number(thing.x, 'g', 17), QString::number(thing.y, 'g', 17), QString::number(thing.z, 'g', 17)),
						0},
					{QStringLiteral("x"), QString::number(thing.x, 'g', 17), 0},
					{QStringLiteral("y"), QString::number(thing.y, 'g', 17), 0},
				};
				result.entities.push_back(std::move(entity));
			}
		} else {
			result.doomFormat = hexen ? LevelMapDoomFormat::Hexen : LevelMapDoomFormat::Doom;
			result.doomArchiveLumps << LevelMapWadSourceLump{result.mapName, {}};
			for (const QString& name : {QStringLiteral("THINGS"), QStringLiteral("LINEDEFS"), QStringLiteral("SIDEDEFS"),
										QStringLiteral("VERTEXES"), QStringLiteral("SEGS"), QStringLiteral("SSECTORS"), QStringLiteral("NODES"),
										QStringLiteral("SECTORS"), QStringLiteral("REJECT"), QStringLiteral("BLOCKMAP")}) {
				result.doomArchiveLumps << LevelMapWadSourceLump{name, {}};
			}
			if (result.doomFormat == LevelMapDoomFormat::Hexen) {
				// Empty classic ACS object: directory at byte 8, no scripts or strings.
				// Layout verified against Chocolate Doom 3.1.0, src/hexen/p_acs.c
				// (GPL-2.0-or-later), P_LoadACScripts. No upstream code copied.
				// https://github.com/chocolate-doom/chocolate-doom/blob/chocolate-doom-3.1.0/src/hexen/p_acs.c
				result.doomArchiveLumps << LevelMapWadSourceLump{QStringLiteral("BEHAVIOR"),
																 QByteArray::fromHex("41435300080000000000000000000000")};
			}
			for (const auto& lump : result.doomArchiveLumps) {
				result.doomLumpOrder << lump.name;
				result.doomLumps.insert(lump.name, lump.bytes);
			}
			if (request.starterRoom) {
				if (!drawLevelMapDoomSector(&result, {{-256, -256, 0, true}, {-256, 256, 0, true}, {256, 256, 0, true}, {256, -256, 0, true}},
											nullptr, error) ||
					!addLevelMapDoomThing(&result, 1, 0, 0, 90, nullptr, error)) {
					return false;
				}
				const LevelMapDoomDefaultTextures formatStock = levelMapDoomDefaultTextures(result.doomFormat);
				const QString effectiveWall = !request.wallTexture.isEmpty()
					? request.wallTexture
					: (pack.materials.wall.isEmpty() || pack.materials.wall == formatStock.wall ? QString() : pack.materials.wall);
				const QString effectiveFloor = !request.floorTexture.isEmpty()
					? request.floorTexture
					: (pack.materials.floor.isEmpty() || pack.materials.floor == formatStock.floor ? QString() : pack.materials.floor);
				const QString effectiveCeiling = !request.ceilingTexture.isEmpty()
					? request.ceilingTexture
					: (pack.materials.ceiling.isEmpty() || pack.materials.ceiling == formatStock.ceiling ? QString() : pack.materials.ceiling);
				if (!effectiveWall.isEmpty()) {
					for (int side = 0; side < result.doomSidedefs.size(); ++side) {
						if (!setLevelMapSidedefProperty(&result, result.doomSidedefs.at(side).id, QStringLiteral("middle"), effectiveWall, error)) {
							return false;
						}
					}
				}
				if ((!effectiveFloor.isEmpty() && !setLevelMapSectorProperty(&result, 0, QStringLiteral("floorTexture"), effectiveFloor, error)) ||
					(!effectiveCeiling.isEmpty() &&
					 !setLevelMapSectorProperty(&result, 0, QStringLiteral("ceilingTexture"), effectiveCeiling, error))) {
					return false;
				}
			}
		}
	} else {
		QByteArray header;
		if (idTech4) {
			header = pack.defaultDialect == LevelPackMapDialect::IdTech4Version3 ? QByteArray("Version 3\n") : QByteArray("Version 2\n");
			if (!pack.mapHeaderComment.isEmpty()) {
				header += pack.mapHeaderComment.toUtf8();
			}
			header += QByteArray("// entity 0\n");
		} else if (q3) {
			header = pack.id == QStringLiteral("quake3")
				? QByteArray("// Q3Radiant\n")
				: (pack.mapHeaderComment.isEmpty() ? QByteArray("// Q3Radiant\n") : pack.mapHeaderComment.toUtf8());
		} else if (quake2) {
			header = QByteArray(kQuake2MapTargetHeader);
		} else if (pack.id != QStringLiteral("quake") && !pack.mapHeaderComment.isEmpty()) {
			header = pack.mapHeaderComment.toUtf8();
		}

		QByteArray worldBody = "{\n\"classname\" \"worldspawn\"\n";
		if (!resolved.modDirectories.isEmpty()) {
			worldBody += "\"_tb_mod\" \"" + resolved.modDirectories.join(QLatin1Char(';')).toUtf8() + "\"\n";
		}
		worldBody += "}\n";

		if (!loadLevelMapBytes({QStringLiteral("Untitled.map"), {}, idTech4 ? QStringLiteral("idTech4") : q3 ? QStringLiteral("idTech3") : QStringLiteral("idTech2")},
							   header + worldBody, &result, error)) {
			return false;
		}
		result.mapName = request.name.trimmed();
		if (request.starterRoom) {
			const bool legacyVanilla = pack.id == QStringLiteral("quake") || pack.id == QStringLiteral("quake2")
				|| pack.id == QStringLiteral("quake3") || pack.id == QStringLiteral("doom3") || pack.id == QStringLiteral("quake4")
				|| pack.id == QStringLiteral("prey") || pack.id == QStringLiteral("darkmod");
			const QString fallbackWall = idTech4 ? QStringLiteral("textures/common/caulk")
				: q3                             ? QStringLiteral("common/caulk")
												 : QStringLiteral("WALL");
			const QString wall = !request.wallTexture.isEmpty()
				? request.wallTexture
				: (legacyVanilla || pack.materials.wall.isEmpty() ? fallbackWall : pack.materials.wall);
			const QString floor = !request.floorTexture.isEmpty()
				? request.floorTexture
				: (legacyVanilla || pack.materials.floor.isEmpty() ? wall : pack.materials.floor);
			const QString ceiling = !request.ceilingTexture.isEmpty()
				? request.ceilingTexture
				: (legacyVanilla || pack.materials.ceiling.isEmpty() ? wall : pack.materials.ceiling);
			const QString startClass = pack.defaultPlayerStartClass.isEmpty()
				? (q3 && !idTech4 ? QStringLiteral("info_player_deathmatch") : QStringLiteral("info_player_start"))
				: pack.defaultPlayerStartClass;
			const auto box = [&](LevelMapVec3 mins, LevelMapVec3 maxs, const QString& texture) {
				return addLevelMapBoxBrush(&result, mins, maxs, texture, nullptr, error);
			};
			if (!box({-272, -272, -16, true}, {272, 272, 0, true}, floor) ||
				!box({-272, -272, 256, true}, {272, 272, 272, true}, ceiling) ||
				!box({-272, -272, 0, true}, {-256, 272, 256, true}, wall) || !box({256, -272, 0, true}, {272, 272, 256, true}, wall) ||
				!box({-256, -272, 0, true}, {256, -256, 256, true}, wall) || !box({-256, 256, 0, true}, {256, 272, 256, true}, wall) ||
				!addLevelMapEntity(&result, startClass, {0, 0, 32, true}, {}, nullptr, error) ||
				// An idTech4 light is a box of light_radius half-extents.
				!addLevelMapEntity(&result, QStringLiteral("light"), {0, 0, 192, true},
								   {idTech4 ? LevelMapProperty{QStringLiteral("light_radius"), QStringLiteral("300 300 300"), 0}
											: LevelMapProperty{QStringLiteral("light"), QStringLiteral("300"), 0}},
								   nullptr, error)) {
				return false;
			}
		}
	}
	result.sourcePath.clear();
	result.sourceContentHash.clear();
	result.outputPath.clear();
	result.undoStack.clear();
	result.redoStack.clear();
	result.savedUndoDepth = -1;
	result.editState = QStringLiteral("modified");
	result.revision = 1;
	clearLevelMapSelection(&result);
	*document = std::move(result);
	return true;
}

namespace
{
// Publishes serialized map bytes: refuses links, directories and `protectedPath`,
// checks a replaced source against its loaded hash, backs up replaced content
// and commits atomically. Nothing changes on failure or cancellation.
LevelMapSaveReport publishLevelMapBytes(LevelMapSaveReport report, const QByteArray& bytes, const LevelDocumentSaveRequest& request,
										const QString& sourcePath, const QByteArray& sourceContentHash, const QString& protectedPath)
{
	QString error;
	const auto stop = [&report, &error](const QString& message) {
		report.errors << (message.isEmpty() ? error : message);
		return report;
	};
	const QFileInfo target(report.outputPath);
	const bool existed = target.exists();
	if (target.isSymLink() || target.isDir()) {
		return stop(QCoreApplication::translate("SlopStudioLevelDocument", "A map output cannot be a directory or symbolic link."));
	}
	if (samePath(report.outputPath, protectedPath)) {
		return stop(QCoreApplication::translate("SlopStudioLevelDocument",
												"An export cannot replace the open map. Choose a different file name to export to."));
	}
	if (cancelled(request.isCancelled, &error)) {
		return stop(error);
	}
	report.contentHash = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
	const bool replacesSource = samePath(report.outputPath, sourcePath);
	const QByteArray before = existed ? fileHash(report.outputPath, &error) : QByteArray();
	if (existed && before.isEmpty()) {
		return stop(error);
	}
	if (replacesSource && !sourceContentHash.isEmpty() && before != sourceContentHash) {
		return stop(QCoreApplication::translate(
			"SlopStudioLevelDocument",
			"The map changed or was removed outside the editor. Save As to preserve these edits, or reload the changed file."));
	}
	if (existed && !request.overwrite && !request.dryRun) {
		return stop(QCoreApplication::translate("SlopStudioLevelDocument", "The output exists. Explicit overwrite is required."));
	}
	if (cancelled(request.isCancelled, &error)) {
		return stop(error);
	}
	if (request.dryRun) {
		report.warnings << (target.exists() ? QCoreApplication::translate("SlopStudioLevelDocument", "Would replace the map output.")
											: QCoreApplication::translate("SlopStudioLevelDocument", "Would write a new map output."));
		return report;
	}
	if (!QDir().mkpath(target.absolutePath())) {
		return stop(QCoreApplication::translate("SlopStudioLevelDocument", "Unable to create the map output directory."));
	}
	QSaveFile output(report.outputPath);
	output.setDirectWriteFallback(false);
	if (!output.open(QIODevice::WriteOnly) || !writeChunks(&output, bytes, &error, request.isCancelled)) {
		return stop(error.isEmpty() ? output.errorString() : error);
	}
	if (existed && request.keepBackup) {
		const QString directory = request.backupDirectory.isEmpty()
									  ? QDir(target.absolutePath()).filePath(QStringLiteral(".slopstudio/map-backups"))
									  : request.backupDirectory;
		if (!safeDirectory(directory, &error)) {
			return stop(error);
		}
		const QString name = target.fileName() + QLatin1Char('.') +
							 QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-hhmmsszzz")) + QLatin1Char('-') +
							 QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".bak");
		const QString backupPath = QDir(directory).absoluteFilePath(name);
		QFile input(report.outputPath);
		QSaveFile backup(backupPath);
		backup.setDirectWriteFallback(false);
		if (!input.open(QIODevice::ReadOnly) || !backup.open(QIODevice::WriteOnly)) {
			return stop(QCoreApplication::translate("SlopStudioLevelDocument", "Unable to create a backup; the map was not replaced."));
		}
		QCryptographicHash copied(QCryptographicHash::Sha256);
		while (!input.atEnd()) {
			if (cancelled(request.isCancelled, &error)) {
				return stop(error);
			}
			const auto chunk = input.read(1024 * 1024);
			if (input.error() != QFileDevice::NoError || backup.write(chunk) != chunk.size()) {
				return stop(
					QCoreApplication::translate("SlopStudioLevelDocument", "Unable to finish the backup; the map was not replaced."));
			}
			copied.addData(chunk);
		}
		if (copied.result() != before || !backup.commit()) {
			return stop(QCoreApplication::translate("SlopStudioLevelDocument",
													"The destination changed during backup, or its backup could not be committed."));
		}
		report.backupPath = backupPath;
	}
	if (cancelled(request.isCancelled, &error)) {
		return stop(error);
	}
	const bool existsNow = QFileInfo::exists(report.outputPath);
	if (existsNow != existed || (existsNow && fileHash(report.outputPath, &error) != before)) {
		return stop(QCoreApplication::translate("SlopStudioLevelDocument", "The destination changed while saving; it was left unchanged."));
	}
	if (!output.commit()) {
		return stop(output.errorString());
	}
	report.written = true;
	report.editState = QStringLiteral("saved");
	return report;
}
} // namespace

LevelMapSaveReport writeLevelDocument(const LevelMapDocument& document, const LevelDocumentSaveRequest& request)
{
	LevelMapSaveReport report;
	report.sourcePath = document.sourcePath;
	report.mapName = document.mapName;
	report.format = document.format;
	report.outputPath = QFileInfo(request.path).absoluteFilePath();
	report.dryRun = request.dryRun;
	report.editState = document.editState;
	report.summaryLines = levelMapStatisticsLines(document);
	QString error;
	const auto stop = [&report, &error](const QString& message) {
		report.errors << (message.isEmpty() ? error : message);
		return report;
	};
	if (request.path.trimmed().isEmpty()) {
		return stop(QCoreApplication::translate("SlopStudioLevelDocument", "Choose an output file for the map."));
	}
	const QFileInfo target(report.outputPath);
	if (target.isSymLink() || target.isDir()) {
		return stop(QCoreApplication::translate("SlopStudioLevelDocument", "A map output cannot be a directory or symbolic link."));
	}
	if (cancelled(request.isCancelled, &error)) {
		return stop(error);
	}
	if (document.format != LevelMapFormat::DoomWad) {
		report.sceneStorage = request.sceneStorage.value_or(document.sceneStorage);
	}
	const auto serialized = serializeLevelMap(document, report.sceneStorage);
	report.warnings = serialized.warnings;
	report.staleLumps = serialized.staleLumps;
	if (!serialized.succeeded()) {
		report.errors = serialized.errors;
		return report;
	}
	return publishLevelMapBytes(std::move(report), serialized.bytes, request, document.sourcePath, document.sourceContentHash, QString());
}

LevelMapSaveReport writeLevelMapBytes(const QByteArray& bytes, const LevelDocumentSaveRequest& request, const QString& protectedPath)
{
	LevelMapSaveReport report;
	report.outputPath = QFileInfo(request.path).absoluteFilePath();
	report.dryRun = request.dryRun;
	if (request.path.trimmed().isEmpty()) {
		report.errors << QCoreApplication::translate("SlopStudioLevelDocument", "Choose an output file for the map.");
		return report;
	}
	if (bytes.isEmpty() || bytes.size() > kLevelMapMaxDocumentBytes) {
		report.errors << QCoreApplication::translate("SlopStudioLevelDocument", "The map to write is empty or larger than 512 MiB.");
		return report;
	}
	return publishLevelMapBytes(std::move(report), bytes, request, QString(), QByteArray(), protectedPath);
}

void adoptLevelDocumentSave(LevelMapDocument* document, const LevelMapSaveReport& report)
{
	if (!document || !report.written || !report.succeeded()) {
		return;
	}
	document->sourcePath = report.outputPath;
	document->outputPath = report.outputPath;
	document->sourceContentHash = report.contentHash;
	document->sceneStorage = report.sceneStorage;
	if (document->format != LevelMapFormat::DoomWad) {
		document->mapName = QFileInfo(report.outputPath).fileName();
	}
	markLevelMapSaved(document);
}

QString writeLevelMapRecovery(const LevelMapDocument& document, const QString& directory, const QString& id, QString* error,
							  std::function<bool()> isCancelled)
{
	if (error) {
		error->clear();
	}
	if (directory.trimmed().isEmpty() || !recoveryIdValid(id)) {
		fail(error, QCoreApplication::translate("SlopStudioLevelDocument", "A recovery directory and document UUID are required."));
		return {};
	}
	if (!document.sourcePath.isEmpty() && document.sourceContentHash.size() != 32) {
		fail(error,
			 QCoreApplication::translate("SlopStudioLevelDocument",
										 "Recovery requires the loaded source fingerprint. Save this document to a new file first."));
		return {};
	}
	const auto serialized = serializeLevelMap(document);
	if (!serialized.succeeded()) {
		fail(error, serialized.errors.join(QLatin1Char('\n')));
		return {};
	}
	const QJsonObject metadata{
		{QStringLiteral("schemaVersion"), 1},
		{QStringLiteral("sourcePath"), document.sourcePath},
		{QStringLiteral("mapName"), document.mapName},
		{QStringLiteral("engineFamily"), document.engineFamily},
		{QStringLiteral("format"), levelMapFormatId(document.format)},
		{QStringLiteral("writtenUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
		{QStringLiteral("revision"), QString::number(document.revision)},
		{QStringLiteral("bytes"), serialized.bytes.size()},
		{QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(serialized.bytes, QCryptographicHash::Sha256).toHex())},
		{QStringLiteral("sourceSha256"), QString::fromLatin1(document.sourceContentHash.toHex())},
		{QStringLiteral("doomGeometryChanged"), document.doomGeometryChanged}};
	const auto json = QJsonDocument(metadata).toJson(QJsonDocument::Compact);
	if (json.size() > 65536 || cancelled(isCancelled, error) || !safeDirectory(directory, error)) {
		return {};
	}
	const QString path = recoveryPath(directory, id);
	if (QFileInfo(path).isSymLink()) {
		fail(error, QCoreApplication::translate("SlopStudioLevelDocument", "A recovery record cannot be a symbolic link."));
		return {};
	}
	QByteArray header("VSR1\0\0\0\0", 8);
	qToLittleEndian<quint32>(json.size(), header.data() + 4);
	QSaveFile file(path);
	file.setDirectWriteFallback(false);
	if (!file.open(QIODevice::WriteOnly) || file.write(header) != header.size() || file.write(json) != json.size() ||
		!writeChunks(&file, serialized.bytes, error, isCancelled) || !file.commit()) {
		if (error && error->isEmpty()) {
			*error = file.errorString();
		}
		return {};
	}
	return path;
}

LevelMapRecovery inspectLevelMapRecovery(const QString& path)
{
	LevelMapRecovery result;
	result.path = QFileInfo(path).absoluteFilePath();
	QFile file(result.path);
	readRecoveryMetadata(&file, &result);
	return result;
}

QVector<LevelMapRecovery> listLevelMapRecoveries(const QString& directory)
{
	QVector<LevelMapRecovery> result;
	if (directory.trimmed().isEmpty()) {
		return result;
	}
	for (const auto& info : QDir(directory).entryInfoList({QStringLiteral("*.vsrecovery")}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
		result << inspectLevelMapRecovery(info.absoluteFilePath());
	}
	return result;
}

bool restoreLevelMapRecovery(const QString& path, LevelMapDocument* document, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!document) {
		return fail(error, QCoreApplication::translate("SlopStudioLevelDocument", "No recovery document output was provided."));
	}
	LevelMapRecovery record;
	record.path = path;
	QFile file(path);
	if (!readRecoveryMetadata(&file, &record)) {
		return fail(error, record.error);
	}
	const auto bytes = file.read(kLevelMapMaxDocumentBytes + 1);
	if (bytes.size() != record.payloadBytes || QCryptographicHash::hash(bytes, QCryptographicHash::Sha256) != record.contentHash) {
		return fail(error, QCoreApplication::translate("SlopStudioLevelDocument",
													   "Recovery content failed its integrity check. The current map was not changed."));
	}
	const bool wad = record.format == QStringLiteral("doom-wad");
	const QString parsingPath = wad ? QStringLiteral("recovery.wad") : QStringLiteral("recovery.map");
	LevelMapDocument restored;
	if (!loadLevelMapBytes({parsingPath, wad ? record.mapName : QString(), record.engineFamily}, bytes, &restored, error)) {
		return false;
	}
	if (levelMapFormatId(restored.format) != record.format) {
		return fail(error,
					QCoreApplication::translate("SlopStudioLevelDocument", "Recovery metadata does not match the stored map format."));
	}
	restored.sourcePath = record.sourcePath;
	restored.sourceContentHash = record.sourceContentHash;
	restored.mapName = record.mapName;
	restored.editState = QStringLiteral("modified");
	restored.savedUndoDepth = -1;
	restored.revision = record.revision;
	restored.doomGeometryChanged = record.doomGeometryChanged;
	restored.doomGeometryEdits = record.doomGeometryChanged ? 1 : 0;
	*document = std::move(restored);
	return true;
}

bool removeLevelMapRecovery(const QString& directory, const QString& id, QString* error)
{
	if (error) {
		error->clear();
	}
	if (directory.trimmed().isEmpty() || !recoveryIdValid(id)) {
		return fail(error, QCoreApplication::translate("SlopStudioLevelDocument", "Invalid recovery directory or document UUID."));
	}
	const QString path = recoveryPath(directory, id);
	if (!QFileInfo::exists(path)) {
		return true;
	}
	if (QFileInfo(path).isSymLink() || !QFile::remove(path)) {
		return fail(error, QCoreApplication::translate("SlopStudioLevelDocument", "Unable to remove the recovery record."));
	}
	return true;
}

} // namespace slopstudio
