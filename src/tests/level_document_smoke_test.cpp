#include "core/level_document.h"
#include "core/entity_builtin_catalogue.h"
#include "core/level_build_workspace.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <iostream>

using namespace slopstudio;
namespace
{
bool expect(bool value, const char* message, const QString& error = {})
{
	if (!value) {
		std::cerr << message << ": " << error.toStdString() << '\n';
	}
	return value;
}
bool put(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}
QByteArray read(const QString& path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		return {};
	}
	return file.readAll();
}
QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return EXIT_FAILURE;
	}
	QDir root(temp.path());
	bool ok = true;
	QString error;
	for (const auto& game :
		 {QStringLiteral("quake"), QStringLiteral("quake2"), QStringLiteral("quake3"), QStringLiteral("doom"), QStringLiteral("hexen")}) {
		for (bool room : {false, true}) {
			LevelMapCreateRequest request;
			request.game = game;
			request.starterRoom = room;
			LevelMapDocument document;
			if (!expect(createLevelMap(request, &document, &error), "create every game/preset", error)) {
				return EXIT_FAILURE;
			}
			const bool doom = game == QStringLiteral("doom") || game == QStringLiteral("hexen");
			ok &= expect(document.sourcePath.isEmpty() && document.sourceContentHash.isEmpty() &&
							 document.editState == QStringLiteral("modified") && document.undoStack.isEmpty(),
						 "new documents are unsaved and have no synthetic undo history");
			ok &= expect(doom ? document.doomSectors.size() == (room ? 1 : 0) && document.doomThings.size() == (room ? 1 : 0)
							  : document.brushes.size() == (room ? 6 : 0) && document.entities.size() == (room ? 3 : 1),
						 "starter room geometry and player starts");
			if (game == QStringLiteral("quake2")) {
				ok &= expect(compilerRequestForLevelMap(document, {}).extraArguments.contains(QStringLiteral("-q2bsp")),
							 "new Quake II maps request Quake II BSP output");
			}
			const auto serialized = serializeLevelMap(document);
			ok &= expect(serialized.succeeded(), "serialize new map", serialized.errors.join(','));
			LevelMapDocument reopened;
			ok &= expect(
				loadLevelMapBytes({root.filePath(doom ? QStringLiteral("new.wad") : QStringLiteral("new.map")), {}, document.engineFamily},
								  serialized.bytes, &reopened, &error),
				"round trip new map", error);
			ok &= expect(reopened.format == document.format && reopened.doomFormat == document.doomFormat &&
							 reopened.brushes.size() == document.brushes.size() && reopened.entities.size() == document.entities.size() &&
							 reopened.doomThings.size() == document.doomThings.size(),
						 "format and object counts survive serialization");
			if (doom && room) {
				// A starter room left at its defaults names textures the game's
				// IWAD holds, not placeholders that exist nowhere.
				const bool hexen = game == QStringLiteral("hexen");
				const LevelMapDoomDefaultTextures stock = levelMapDoomDefaultTextures(document.doomFormat);
				ok &= expect(stock.wall == (hexen ? QStringLiteral("FOREST01") : QStringLiteral("STARTAN3")) &&
								 stock.floor == (hexen ? QStringLiteral("F_009") : QStringLiteral("FLOOR4_8")) &&
								 stock.ceiling == (hexen ? QStringLiteral("F_082") : QStringLiteral("CEIL3_5")),
							 "stock Doom and Hexen texture names");
				for (const LevelMapDocument* map : {&document, &reopened}) {
					ok &= expect(map->doomSidedefs.size() == 4 && map->doomSectors.size() == 1 &&
									 std::all_of(map->doomSidedefs.cbegin(), map->doomSidedefs.cend(),
												 [&stock](const LevelMapDoomSidedef& side) { return side.middleTexture == stock.wall; }) &&
									 map->doomSectors.first().floorTexture == stock.floor &&
									 map->doomSectors.first().ceilingTexture == stock.ceiling,
								 "a default starter room uses the stock textures of its format, before and after saving");
				}
				LevelMapCreateRequest named = request;
				named.wallTexture = QStringLiteral("BRICK1");
				named.ceilingTexture = QStringLiteral("FLAT5");
				LevelMapDocument chosen;
				ok &= expect(createLevelMap(named, &chosen, &error) && chosen.doomSidedefs.size() == 4 &&
								 chosen.doomSidedefs.first().middleTexture == QStringLiteral("BRICK1") &&
								 chosen.doomSectors.size() == 1 && chosen.doomSectors.first().ceilingTexture == QStringLiteral("FLAT5") &&
								 chosen.doomSectors.first().floorTexture == stock.floor && chosen.undoStack.isEmpty(),
							 "requested textures replace the stock ones, each on its own", error);
			}
			if (game == QStringLiteral("quake2")) {
				LevelMapDocument autodetected;
				auto crlf = serialized.bytes;
				crlf.replace("\n", "\r\n");
				ok &= expect(loadLevelMapBytes({QStringLiteral("q2.map"), {}, {}}, crlf, &autodetected, &error) &&
								 autodetected.format == LevelMapFormat::QuakeMap &&
								 compilerRequestForLevelMap(autodetected, {}).extraArguments.contains(QStringLiteral("-q2bsp")),
							 "Quake II target survives reopening with CRLF and no engine hint");
			}
			const QString checkpoint = writeLevelMapRecovery(document, root.filePath(QStringLiteral("recovery")), uuid(), &error);
			ok &= expect(!checkpoint.isEmpty() && inspectLevelMapRecovery(checkpoint).isValid(), "all map dialects checkpoint", error);
			ok &= expect(restoreLevelMapRecovery(checkpoint, &reopened, &error) && reopened.sourcePath.isEmpty() &&
							 reopened.editState == QStringLiteral("modified") && reopened.doomFormat == document.doomFormat &&
							 reopened.doomGeometryChanged == document.doomGeometryChanged,
						 "all dialects recover unsaved state", error);
		}
	}
	// One reading decides whether a map is compiled for Quake II, for Run
	// Profile and for the build target alike: the map's own first line, then
	// what only one of the two games has. A Quake map never gets the switch.
	{
		const auto compilesAsQuake2 = [&](const QByteArray& text, const QString& hint = QStringLiteral("idtech2")) {
			LevelMapDocument map;
			if (!loadLevelMapBytes({root.filePath(QStringLiteral("target.map")), {}, hint}, text, &map, &error)) {
				return -1;
			}
			const bool flag = compilerRequestForLevelMap(map, {}).extraArguments.contains(QStringLiteral("-q2bsp"));
			const bool target = levelBuildTargetForDocument(map) == QStringLiteral("quake2");
			return flag == target && flag == levelMapTargetsQuake2(map) ? (flag ? 1 : 0) : -1;
		};
		const QByteArray flatBrush = "{\n( 1 0 64 ) ( 0 0 64 ) ( 0 1 64 ) city2_3 0 0 0 1 1\n( 0 1 0 ) ( 0 0 0 ) ( 1 0 0 ) city2_3 0 0 0 1 1\n"
									 "( 64 1 0 ) ( 64 0 0 ) ( 64 0 1 ) city2_3 0 0 0 1 1\n( 0 0 1 ) ( 0 0 0 ) ( 0 1 0 ) city2_3 0 0 0 1 1\n"
									 "( 0 64 1 ) ( 0 64 0 ) ( 1 64 0 ) city2_3 0 0 0 1 1\n( 1 0 0 ) ( 0 0 0 ) ( 0 0 1 ) city2_3 0 0 0 1 1\n}\n";
		QByteArray folderBrush = flatBrush;
		folderBrush.replace("city2_3 0 0 0 1 1", "e1u1/floor1_3 0 0 0 1 1");
		QByteArray quake2Brush = flatBrush;
		quake2Brush.replace("city2_3 0 0 0 1 1", "e1u1/floor1_3 0 0 0 1 1 0 0 0");
		const auto world = [](const QByteArray& keys, const QByteArray& brush) -> QByteArray {
			return QByteArray("{\n\"classname\" \"worldspawn\"\n") + keys + brush + QByteArray("}\n");
		};
		const QByteArray wad = "\"wad\" \"gfx/base.wad\"\n";
		const QByteArray soldier = "{\n\"classname\" \"monster_soldier\"\n\"origin\" \"0 0 24\"\n}\n";
		ok &= expect(compilesAsQuake2(QByteArray(kQuake2MapTargetHeader) + world(wad, flatBrush)) == 1, "SlopStudio's header targets Quake II");
		ok &= expect(compilesAsQuake2("// Game: Quake 2\n// Format: Quake2\n" + world({}, quake2Brush)) == 1,
					 "TrenchBroom's Quake 2 header targets Quake II");
		ok &= expect(compilesAsQuake2("// Game: Quake 2\r\n// Format: Quake2\r\n" + world({}, flatBrush).replace("\n", "\r\n"), {}) == 1,
					 "TrenchBroom's header is read with CRLF and no engine hint");
		ok &= expect(compilesAsQuake2("// Game: Quake\n// Format: Standard\n" + world(wad, flatBrush)) == 0, "TrenchBroom's Quake header is a Quake build");
		ok &= expect(compilesAsQuake2("// Game: Quake\n// Format: Valve\n" + world({}, quake2Brush) + soldier) == 0,
					 "a declared Quake map stays a Quake build whatever it holds");
		ok &= expect(compilesAsQuake2(world(wad, flatBrush)) == 0, "a plain Quake map is a Quake build");
		ok &= expect(compilesAsQuake2(world({}, flatBrush) + soldier) == 1, "an undeclared map with a Quake II class targets Quake II");
		ok &= expect(compilesAsQuake2(world(wad, flatBrush) + soldier) == 0, "a wad key keeps an undeclared map a Quake build");
		ok &= expect(compilesAsQuake2(world({}, quake2Brush)) == 1, "Quake II face fields with folder textures target Quake II");
		ok &= expect(compilesAsQuake2(world({}, folderBrush)) == 0, "folder textures alone do not choose the compiler target");
		ok &= expect(compilesAsQuake2("// Generated by GtkRadiant\n" + world({}, quake2Brush), QStringLiteral("idtech3")) == 0,
					 "a Quake III map is never a Quake II build");
		LevelMapDocument declared;
		ok &= expect(loadLevelMapBytes({root.filePath(QStringLiteral("target.map")), {}, QStringLiteral("idtech2")},
									   "// Game: Quake 2\n" + world({}, flatBrush), &declared, &error) &&
						 !compilerRequestForLevelMap(declared, QStringLiteral("slopmap2-light")).extraArguments.contains(QStringLiteral("-q2bsp")) &&
						 compilerRequestForLevelMap(declared, QStringLiteral("slopmap2-bsp")).extraArguments ==
							 QStringList{QStringLiteral("-q2bsp")},
					 "only the BSP profile is told the target");
	}

	LevelMapDocument document;
	createLevelMap({}, &document, &error);
	const QByteArray initial = serializeLevelMap(document).bytes;
	LevelMapCreateRequest invalid;
	invalid.game = QStringLiteral("unsupported");
	ok &= expect(!createLevelMap(invalid, &document, &error) && serializeLevelMap(document).bytes == initial,
				 "failed creation preserves the previous document");
	invalid.game = QStringLiteral("doom");
	invalid.wallTexture = QStringLiteral("TOO-LONG-NAME");
	ok &= expect(!createLevelMap(invalid, &document, &error), "Doom texture names are validated without truncation");
	ok &= expect(!loadLevelMap({root.filePath(QStringLiteral("absent.map")), {}, {}}, &document, &error) &&
					 serializeLevelMap(document).bytes == initial,
				 "failed open preserves edits");
	ok &= expect(!loadLevelMapBytes({QStringLiteral("bad.wad"), {}, {}}, QByteArray("PWAD"), &document, &error) &&
					 serializeLevelMap(document).bytes == initial,
				 "bad WAD load is transactional");
	LevelDocumentSaveRequest save;
	save.path = root.filePath(QStringLiteral("never-created/dry.map"));
	save.dryRun = true;
	const auto dry = writeLevelDocument(document, save);
	ok &= expect(dry.succeeded() && !dry.written && !QFileInfo::exists(root.filePath(QStringLiteral("never-created"))),
				 "dry run validates without creating output directories");
	LevelMapDocument unknown;
	ok &= expect(!writeLevelDocument(unknown, save).succeeded(), "dry run rejects unsupported documents");
	save.path = root.filePath(QStringLiteral("arena.map"));
	save.dryRun = false;
	auto report = writeLevelDocument(document, save);
	ok &= expect(report.succeeded() && report.written && report.contentHash.size() == 32, "first save succeeds", report.errors.join(','));
	adoptLevelDocumentSave(&document, report);
	ok &= expect(document.sourcePath == save.path && document.editState == QStringLiteral("saved"), "first save adopts the file identity");
	ok &= expect(setLevelMapEntityProperty(&document, 0, QStringLiteral("message"), QStringLiteral("First edit"), &error),
				 "edit before repeat save", error);
	save.overwrite = true;
	report = writeLevelDocument(document, save);
	ok &=
		expect(report.succeeded() && read(report.backupPath) == initial, "overwrite keeps the exact prior bytes", report.errors.join(','));
	adoptLevelDocumentSave(&document, report);
	ok &= expect(document.undoStack.size() == 1 && undoLevelMapEdit(&document, &error) && document.editState == QStringLiteral("modified"),
				 "save preserves undo", error);
	ok &= expect(redoLevelMapEdit(&document, &error) && document.editState == QStringLiteral("saved"), "redo returns to the saved state",
				 error);
	const QByteArray saved = read(save.path);
	QByteArray changed = saved;
	changed.replace("First edit", "Other edit");
	put(save.path, changed);
	ok &=
		expect(!writeLevelDocument(document, save).succeeded() && read(save.path) == changed, "same-size external changes block overwrite");
	save.dryRun = true;
	ok &= expect(!writeLevelDocument(document, save).succeeded(), "dry run catches source conflicts too");
	save.dryRun = false;
	save.path = root.filePath(QStringLiteral("copy.map"));
	save.overwrite = false;
	report = writeLevelDocument(document, save);
	ok &= expect(report.succeeded() && read(save.path) == saved, "Save As preserves the loaded edits despite source changes");
	ok &= expect(!writeLevelDocument(document, save).succeeded(), "existing outputs require explicit overwrite");
	save.overwrite = true;
	save.isCancelled = []() { return true; };
	ok &= expect(!writeLevelDocument(document, save).succeeded() && read(save.path) == saved, "cancelled save preserves output");
	save.isCancelled = {};
	save.path = document.sourcePath;
	QFile::remove(save.path);
	ok &= expect(!writeLevelDocument(document, save).succeeded() && !QFileInfo::exists(save.path),
				 "deleted original is not silently recreated");

	// A WAD save uses its loaded snapshot, including duplicate resource lumps
	// and the other map, even when the source is subsequently removed.
	LevelMapCreateRequest doom;
	doom.game = QStringLiteral("doom");
	LevelMapDocument wad;
	createLevelMap(doom, &wad, &error);
	LevelMapDocument second;
	doom.mapName = QStringLiteral("MAP02");
	createLevelMap(doom, &second, &error);
	LevelMapDocument secondSerialized;
	loadLevelMapBytes({QStringLiteral("second.wad"), {}, {}}, serializeLevelMap(second).bytes, &secondSerialized, &error);
	wad.doomArchiveLumps += secondSerialized.doomArchiveLumps;
	wad.doomArchiveLumps << LevelMapWadSourceLump{QStringLiteral("EXTRA"), QByteArray("one")}
						 << LevelMapWadSourceLump{QStringLiteral("EXTRA"), QByteArray("two")};
	const QString wadPath = root.filePath(QStringLiteral("maps.wad"));
	put(wadPath, serializeLevelMap(wad).bytes);
	ok &= expect(loadLevelMap({wadPath, QStringLiteral("MAP01"), {}}, &wad, &error), "multi-map WAD loads", error);
	const auto archiveBefore = serializeLevelMap(wad).bytes;
	QFile::remove(wadPath);
	ok &= expect(serializeLevelMap(wad).bytes == archiveBefore, "serialization does not reread a disappeared WAD");
	save.path = root.filePath(QStringLiteral("maps-copy.wad"));
	save.overwrite = false;
	ok &= expect(writeLevelDocument(wad, save).succeeded(), "WAD copy saves from the owned archive snapshot");
	LevelMapDocument copied;
	ok &= expect(loadLevelMap({save.path, QStringLiteral("MAP02"), {}}, &copied, &error) &&
					 copied.doomThings.size() == second.doomThings.size(),
				 "other WAD map survives", error);
	ok &= expect(copied.doomArchiveLumps.at(copied.doomArchiveLumps.size() - 2).bytes == QByteArray("one") &&
					 copied.doomArchiveLumps.last().bytes == QByteArray("two"),
				 "duplicate unrelated lumps retain order and content");

	const QString recoveryDirectory = root.filePath(QStringLiteral("saved-recovery")), id = uuid();
	const QString checkpoint = writeLevelMapRecovery(document, recoveryDirectory, id, &error);
	const auto record = inspectLevelMapRecovery(checkpoint);
	ok &= expect(record.isValid() && record.sourceContentHash == document.sourceContentHash && record.sourcePath == document.sourcePath,
				 "checkpoint retains source conflict baseline", error);
	LevelMapDocument restored;
	ok &= expect(restoreLevelMapRecovery(checkpoint, &restored, &error) && restored.editState == QStringLiteral("modified") &&
					 restored.savedUndoDepth == -1,
				 "recovered map requires an explicit save", error);
	const QString originalRecovery = root.filePath(QStringLiteral("original.vsrecovery"));
	put(originalRecovery, read(checkpoint));
	auto damaged = read(checkpoint);
	damaged[damaged.size() - 1] ^= 1;
	put(checkpoint, damaged);
	const auto restoredBefore = serializeLevelMap(restored).bytes;
	ok &= expect(!restoreLevelMapRecovery(checkpoint, &restored, &error) && serializeLevelMap(restored).bytes == restoredBefore,
				 "damaged payload fails integrity check without replacing the document");
	put(checkpoint, QByteArray("VSR1\xff\xff\xff\xff", 8));
	ok &= expect(!inspectLevelMapRecovery(checkpoint).isValid(), "oversized recovery metadata is rejected");
	ok &= expect(writeLevelMapRecovery(document, recoveryDirectory, QStringLiteral("../escape"), &error).isEmpty(),
				 "checkpoint IDs cannot traverse directories");
	ok &= expect(removeLevelMapRecovery(recoveryDirectory, id, &error) && !QFileInfo::exists(checkpoint),
				 "only the selected owned checkpoint is removed", error);

	if (argc > 1) {
		const auto cli = [&](const QStringList& arguments, int expected) {
			QProcess process;
			process.start(QString::fromLocal8Bit(argv[1]),
						  QStringList{QStringLiteral("--cli")} + arguments + QStringList{QStringLiteral("--json")});
			if (!process.waitForFinished(30000) || process.exitCode() != expected) {
				ok &= expect(false, "CLI execution", QString::fromUtf8(process.readAllStandardError()));
				return QJsonObject();
			}
			return QJsonDocument::fromJson(process.readAllStandardOutput()).object();
		};
		const QString cliPath = root.filePath(QStringLiteral("cli-room.map"));
		auto result = cli({QStringLiteral("map"), QStringLiteral("new"), QStringLiteral("--game"), QStringLiteral("quake3"),
						   QStringLiteral("--output"), cliPath, QStringLiteral("--dry-run")},
						  0);
		ok &= expect(result.value(QStringLiteral("save")).toObject().value(QStringLiteral("succeeded")).toBool() &&
						 !QFileInfo::exists(cliPath),
					 "CLI new dry run matches the shared service");
		cli({QStringLiteral("map"), QStringLiteral("new"), QStringLiteral("--game"), QStringLiteral("quake3"), QStringLiteral("--output"),
			 cliPath},
			0);
		ok &= expect(read(cliPath) == initial, "CLI and GUI core generate identical starter rooms");
		cli({QStringLiteral("map"), QStringLiteral("recover"), originalRecovery, QStringLiteral("--output"),
			 root.filePath(QStringLiteral("cli-recovered.map"))},
			0);
		ok &= expect(read(root.filePath(QStringLiteral("cli-recovered.map"))) == saved, "CLI recovery writes the verified snapshot");
		cli({QStringLiteral("map"), QStringLiteral("new"), QStringLiteral("--preset"), QStringLiteral("bad"), QStringLiteral("--output"),
			 cliPath},
			2);
	}
	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
