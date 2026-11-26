// idTech4 builds: the idtech4-dmap profile (the game's own dmap), its staging
// and output collection, the doom3-source-port launch, test-map deployment,
// trust in an installation's executable, the doom3 prepared build target and
// its .pk4, release formats and stock package discovery. The "game" is this
// test program started again with the engine's arguments: it reads the +set
// and +dmap words as a Doom 3-engine game would and writes stand-in outputs.
// No real game is ever started, and no game data is used.

#include "core/build_pipeline.h"
#include "core/build_program_trust.h"
#include "core/compiler_profiles.h"
#include "core/compiler_runner.h"
#include "core/game_asset_register.h"
#include "core/game_installation.h"
#include "core/level_build_artifacts.h"
#include "core/level_build_deployment.h"
#include "core/level_build_workspace.h"
#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/package_archive.h"
#include "core/project_manifest.h"
#include "core/release_plan.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcess>
#include <QTemporaryDir>
#include <QtEndian>

#include <cstdlib>
#include <iostream>

namespace {

using namespace slopstudio;

int fail(const char* message)
{
	std::cerr << message << "\n";
	return EXIT_FAILURE;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
		return false;
	}
	QFile file(path);
	return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

bool hasEntry(const PackageArchive& archive, const QString& virtualPath)
{
	for (const PackageEntry& entry : archive.entries()) {
		if (entry.kind == PackageEntryKind::File && entry.virtualPath.compare(virtualPath, Qt::CaseInsensitive) == 0) {
			return true;
		}
	}
	return false;
}

QByteArray readFile(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

quint32 crc32(const QByteArray& bytes)
{
	quint32 crc = 0xffffffffu;
	for (const char byte : bytes) {
		crc ^= quint8(byte);
		for (int bit = 0; bit < 8; ++bit) {
			crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
		}
	}
	return ~crc;
}

void appendLe16(QByteArray* bytes, quint16 value)
{
	char buffer[2];
	qToLittleEndian(value, buffer);
	bytes->append(buffer, 2);
}

void appendLe32(QByteArray* bytes, quint32 value)
{
	char buffer[4];
	qToLittleEndian(value, buffer);
	bytes->append(buffer, 4);
}

// A stored (uncompressed) ZIP archive, the form of a .pk4.
QByteArray storedZip(const QMap<QString, QByteArray>& files)
{
	QByteArray archive;
	QByteArray directory;
	for (auto it = files.cbegin(); it != files.cend(); ++it) {
		const QByteArray name = it.key().toUtf8();
		const quint32 offset = quint32(archive.size());
		const quint32 crc = crc32(it.value());
		appendLe32(&archive, 0x04034b50u);
		appendLe16(&archive, 10);
		appendLe16(&archive, 0);
		appendLe16(&archive, 0);
		appendLe16(&archive, 0);
		appendLe16(&archive, 0x21);
		appendLe32(&archive, crc);
		appendLe32(&archive, quint32(it.value().size()));
		appendLe32(&archive, quint32(it.value().size()));
		appendLe16(&archive, quint16(name.size()));
		appendLe16(&archive, 0);
		archive += name;
		archive += it.value();
		appendLe32(&directory, 0x02014b50u);
		appendLe16(&directory, 20);
		appendLe16(&directory, 10);
		appendLe16(&directory, 0);
		appendLe16(&directory, 0);
		appendLe16(&directory, 0);
		appendLe16(&directory, 0x21);
		appendLe32(&directory, crc);
		appendLe32(&directory, quint32(it.value().size()));
		appendLe32(&directory, quint32(it.value().size()));
		appendLe16(&directory, quint16(name.size()));
		appendLe16(&directory, 0);
		appendLe16(&directory, 0);
		appendLe16(&directory, 0);
		appendLe16(&directory, 0);
		appendLe32(&directory, 0);
		appendLe32(&directory, offset);
		directory += name;
	}
	const quint32 directoryOffset = quint32(archive.size());
	archive += directory;
	appendLe32(&archive, 0x06054b50u);
	appendLe16(&archive, 0);
	appendLe16(&archive, 0);
	appendLe16(&archive, quint16(files.size()));
	appendLe16(&archive, quint16(files.size()));
	appendLe32(&archive, quint32(directory.size()));
	appendLe32(&archive, directoryOffset);
	appendLe16(&archive, 0);
	return archive;
}

// The stand-in game: "+set name value" words set cvars and "+dmap [options]
// map" compiles maps/<map> found in <fs_savepath>/<game folder>, writing what
// dmap writes there, then "+quit" ends it. Its console log is written as the
// Windows builds write theirs, and nothing is printed unless asked.
int runFakeGame(const QStringList& args)
{
	QMap<QString, QString> cvars;
	QStringList dmap;
	for (qsizetype index = 1; index < args.size(); ++index) {
		if (args.at(index) == QStringLiteral("+set") && index + 2 < args.size()) {
			cvars.insert(args.at(index + 1), args.at(index + 2));
			index += 2;
		} else if (args.at(index) == QStringLiteral("+dmap")) {
			while (index + 1 < args.size() && !args.at(index + 1).startsWith(QLatin1Char('+'))) {
				dmap << args.at(++index);
			}
		}
	}
	if (args.last() != QStringLiteral("+quit") || dmap.isEmpty() || cvars.value(QStringLiteral("r_fullscreen")) != QStringLiteral("0")) {
		return 3;
	}
	const QString save = cvars.value(QStringLiteral("fs_savepath"));
	if (save.isEmpty() || cvars.value(QStringLiteral("fs_devpath")) != save || !QFileInfo(cvars.value(QStringLiteral("fs_basepath"))).isDir()) {
		return 4;
	}
	const QString game = cvars.value(QStringLiteral("fs_game"), QStringLiteral("base"));
	const QString mapPath = QDir(save).filePath(game + QLatin1Char('/') + dmap.last());
	const QString base = mapPath.chopped(4);
	QByteArray log = "^3WARNING: ^1fake dmap warning about textures/test/missing\n";
	const QByteArray map = readFile(mapPath);
	if (map.isEmpty()) {
		log += "ERROR: Couldn't open " + dmap.last().toUtf8() + "\n";
	} else if (map.contains("// LEAK")) {
		writeFile(base + QStringLiteral(".lin"), "0 0 0\n64 0 0\n");
		log += "**********************\n******* leaked *******\n**********************\n";
	} else {
		writeFile(base + QStringLiteral(".proc"), "mapProcFile003\n");
		if (!dmap.contains(QStringLiteral("-noCM"))) {
			writeFile(base + QStringLiteral(".cm"), "CM \"1.00\"\n");
		}
		if (!dmap.contains(QStringLiteral("-noAAS"))) {
			writeFile(base + QStringLiteral(".aas48"), "DewmAAS 1.07\n");
			writeFile(base + QStringLiteral(".aas96"), "DewmAAS 1.07\n");
		}
		log += "writing " + dmap.last().toUtf8() + "\n";
	}
	// What the game writes into its save path while it runs.
	writeFile(QDir(save).filePath(game + QStringLiteral("/DoomConfig.cfg")), "seta r_fullscreen \"0\"\n");
	writeFile(QDir(save).filePath(game + QStringLiteral("/qconsole.log")), log);
	if (!qEnvironmentVariableIsEmpty("SLOPSTUDIO_FAKE_GAME_PRINT")) {
		std::cout << "dhewm3 stand-in\n" << std::flush;
	}
	return EXIT_SUCCESS;
}

GameInstallationProfile doom3Installation(const QString& root)
{
	GameInstallationProfile installation;
	installation.rootPath = root;
	installation.gameKey = QStringLiteral("doom3");
	installation.displayName = QStringLiteral("Doom 3 fixture");
	installation.executablePath = QCoreApplication::applicationFilePath();
	installation.readOnly = false;
	return normalizedGameInstallationProfile(installation);
}

const char* kMapText =
	"Version 2\n"
	"// entity 0\n"
	"{\n"
	"\"classname\" \"worldspawn\"\n"
	"}\n"
	"// entity 1\n"
	"{\n"
	"\"classname\" \"info_player_start\"\n"
	"\"name\" \"info_player_start_1\"\n"
	"\"origin\" \"0 0 32\"\n"
	"}\n";

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	const QStringList appArgs = QCoreApplication::arguments();
	if (appArgs.contains(QStringLiteral("+dmap"))) {
		return runFakeGame(appArgs);
	}

	QTemporaryDir tempDir;
	if (!tempDir.isValid()) {
		return fail("Expected a temporary folder.");
	}
	const QDir temp(tempDir.path());
	const QString gameRoot = temp.filePath(QStringLiteral("Doom 3"));
	const QString projectMaps = temp.filePath(QStringLiteral("project/maps"));
	const QString mapPath = QDir(projectMaps).filePath(QStringLiteral("test.map"));
	if (!writeFile(QDir(gameRoot).filePath(QStringLiteral("base/pak000.pk4")),
			storedZip({{QStringLiteral("materials/test.mtr"), "textures/test/wall\n{\n\tdiffusemap textures/test/wall.tga\n}\n"}}))
		|| !writeFile(QDir(gameRoot).filePath(QStringLiteral("base/pak001.pk4")), storedZip({{QStringLiteral("maps/stock.map"), "Version 2\n"}}))
		|| !writeFile(mapPath, kMapText) || !writeFile(QDir(projectMaps).filePath(QStringLiteral("test.script")), "void main() {}\n")) {
		return fail("Expected the installation and map fixtures.");
	}
	const GameInstallationProfile installation = doom3Installation(gameRoot);
	if (installation.engineFamily != GameEngineFamily::IdTech4 || installation.compilerProfileId != QStringLiteral("idtech4-dmap")) {
		return fail("Expected a Doom 3 installation to be idTech4 and built by idtech4-dmap.");
	}

	// The Levels page asks for an idTech4 map's compile like any other map's.
	LevelMapLoadRequest load;
	load.path = mapPath;
	LevelMapDocument document;
	QString error;
	if (!loadLevelMap(load, &document, &error) || !levelMapIsIdTech4(document)) {
		std::cerr << error.toStdString() << "\n";
		return fail("Expected the Version 2 map to load as idTech4.");
	}
	CompilerCommandRequest request = compilerRequestForLevelMap(document, QString());
	if (request.profileId != QStringLiteral("idtech4-dmap") || !request.workingDirectory.isEmpty() || !compilerProfileRunsGame(request.profileId)) {
		return fail("Expected an idTech4 map to be compiled by idtech4-dmap from the game's own folder.");
	}

	// The plan: the game's command line, the staged map, outputs beside the map.
	request.gameInstallation = installation;
	const CompilerCommandPlan plan = buildCompilerCommandPlan(request);
	const QString stagingRoot = idTech4DmapStagingRoot(mapPath);
	const QStringList expectedArguments {
		QStringLiteral("+set"), QStringLiteral("fs_basepath"), QDir::toNativeSeparators(QDir::cleanPath(gameRoot)),
		QStringLiteral("+set"), QStringLiteral("fs_savepath"), QDir::toNativeSeparators(stagingRoot),
		QStringLiteral("+set"), QStringLiteral("fs_devpath"), QDir::toNativeSeparators(stagingRoot),
		QStringLiteral("+set"), QStringLiteral("r_fullscreen"), QStringLiteral("0"),
		QStringLiteral("+set"), QStringLiteral("logFile"), QStringLiteral("2"),
		QStringLiteral("+dmap"), QStringLiteral("maps/test.map"), QStringLiteral("+quit")};
	if (!plan.isRunnable() || plan.arguments != expectedArguments) {
		std::cerr << plan.commandLine.toStdString() << "\n" << plan.errors.join(QLatin1Char('\n')).toStdString() << "\n";
		return fail("Expected dmap's command line: paths, a window, the console log, +dmap maps/<map> and +quit.");
	}
	if (QFileInfo(plan.program) != QFileInfo(QCoreApplication::applicationFilePath())
		|| QFileInfo(plan.workingDirectory) != QFileInfo(QCoreApplication::applicationDirPath())) {
		return fail("Expected the installation's executable, run from its own folder.");
	}
	if (QFileInfo(plan.expectedOutputPath) != QFileInfo(QDir(projectMaps).filePath(QStringLiteral("test.proc")))
		|| plan.gameStaging.inputs.size() != 2 || QFileInfo(plan.gameStaging.collectDirectory) != QFileInfo(projectMaps)
		|| QFileInfo(plan.gameStaging.inputs.front().destinationPath) != QFileInfo(QDir(stagingRoot).filePath(QStringLiteral("base/maps/test.map")))
		|| plan.knownIssueNotes.join(QLatin1Char(' ')).indexOf(QStringLiteral("window")) < 0) {
		return fail("Expected the map and its script staged in the game folder, the .proc beside the map, and a note that the game opens a window.");
	}
	CompilerCommandRequest modRequest = request;
	modRequest.gameModDirectory = QStringLiteral("mymod");
	modRequest.extraArguments = {QStringLiteral("-noAAS")};
	const CompilerCommandPlan modPlan = buildCompilerCommandPlan(modRequest);
	const qsizetype dmapAt = modPlan.arguments.indexOf(QStringLiteral("+dmap"));
	if (modPlan.arguments.indexOf(QStringLiteral("fs_game")) < 0 || modPlan.arguments.value(modPlan.arguments.indexOf(QStringLiteral("fs_game")) + 1) != QStringLiteral("mymod")
		|| modPlan.arguments.value(dmapAt + 1) != QStringLiteral("-noAAS") || modPlan.arguments.value(dmapAt + 2) != QStringLiteral("maps/test.map")
		|| !modPlan.gameStaging.outputDirectory.endsWith(QStringLiteral("mymod/maps"))) {
		return fail("Expected a mod as fs_game, staged in its folder, and dmap's switches before the map.");
	}
	CompilerCommandRequest noGame = request;
	noGame.gameInstallation = {};
	if (buildCompilerCommandPlan(noGame).isRunnable()) {
		return fail("Expected dmap without an installation not to run.");
	}
	CompilerCommandRequest quakeGame = request;
	quakeGame.gameInstallation.engineFamily = GameEngineFamily::IdTech2;
	if (buildCompilerCommandPlan(quakeGame).errors.isEmpty()) {
		return fail("Expected dmap to refuse a Quake installation.");
	}
	const QString spacedMap = QDir(projectMaps).filePath(QStringLiteral("two words.map"));
	writeFile(spacedMap, kMapText);
	CompilerCommandRequest spaced = request;
	spaced.inputPath = spacedMap;
	if (buildCompilerCommandPlan(spaced).errors.isEmpty()) {
		return fail("Expected dmap to refuse a map name with a space, which the game's console would split.");
	}

	// The run: staged, compiled by the stand-in, collected beside the map.
	CompilerRunRequest run;
	run.command = request;
	run.registerOutputs = true;
	run.timeoutMs = 60000;
	run.manifestPath = temp.filePath(QStringLiteral("runs/test.json"));
	const CompilerRunResult result = runCompilerCommand(run);
	if (result.state != OperationState::Warning && result.state != OperationState::Completed) {
		std::cerr << compilerRunResultText(result).toStdString() << "\n";
		return fail("Expected the dmap run to finish.");
	}
	for (const QString& name : {QStringLiteral("test.proc"), QStringLiteral("test.cm"), QStringLiteral("test.aas48"), QStringLiteral("test.aas96")}) {
		if (!QFileInfo(QDir(projectMaps).filePath(name)).isFile()) {
			return fail("Expected dmap's outputs copied back beside the map.");
		}
	}
	if (!QFileInfo(QDir(stagingRoot).filePath(QStringLiteral("base/maps/test.script"))).isFile() || QFileInfo::exists(QDir(gameRoot).filePath(QStringLiteral("base/maps/test.map")))
		|| QFileInfo::exists(QDir(gameRoot).filePath(QStringLiteral("base/DoomConfig.cfg")))) {
		return fail("Expected the map staged under .slopstudio/dmap and nothing written into the installation.");
	}
	bool aasRegistered = false;
	for (const QString& path : result.registeredOutputPaths) {
		aasRegistered = aasRegistered || path.endsWith(QStringLiteral("test.aas96"));
	}
	bool warningRead = false;
	for (const CompilerDiagnostic& diagnostic : result.diagnostics) {
		warningRead = warningRead || (diagnostic.message.contains(QStringLiteral("fake dmap warning")) && !diagnostic.rawLine.contains(QLatin1Char('^')));
	}
	if (!aasRegistered || !warningRead || !result.stdoutText.contains(QStringLiteral("writing maps/test.map"))) {
		return fail("Expected the AAS files registered and the game's console log read, without its colour codes.");
	}

	// The saved run stages and collects again when it is replayed.
	CompilerCommandManifest saved;
	if (!loadCompilerCommandManifest(run.manifestPath, &saved, &error) || !saved.gameStaging.isActive() || saved.gameStaging.inputs.size() != 2) {
		return fail("Expected the manifest to keep the staging.");
	}
	QFile::remove(QDir(projectMaps).filePath(QStringLiteral("test.proc")));
	CompilerManifestRerunRequest rerun;
	rerun.timeoutMs = 60000;
	const CompilerRunResult replayed = rerunCompilerCommandManifest(saved, rerun);
	if ((replayed.state != OperationState::Warning && replayed.state != OperationState::Completed) || !QFileInfo(QDir(projectMaps).filePath(QStringLiteral("test.proc"))).isFile()) {
		std::cerr << compilerRunResultText(replayed).toStdString() << "\n";
		return fail("Expected the replayed run to compile and collect again.");
	}

	// A leaking map: no .proc, the leak line beside the map, a failed run.
	const QString leakPath = QDir(projectMaps).filePath(QStringLiteral("leaky.map"));
	writeFile(leakPath, QByteArray(kMapText) + "// LEAK\n");
	CompilerRunRequest leakRun = run;
	leakRun.manifestPath.clear();
	leakRun.command.inputPath = leakPath;
	const CompilerRunResult leaked = runCompilerCommand(leakRun);
	if (leaked.state != OperationState::Failed || !leaked.leakDetected || !QFileInfo(QDir(projectMaps).filePath(QStringLiteral("leaky.lin"))).isFile()
		|| !leaked.error.contains(QStringLiteral("leaked"))) {
		std::cerr << compilerRunResultText(leaked).toStdString() << "\n";
		return fail("Expected a leaking map to fail with its leak line beside it.");
	}

	// The installation's executable is the user's own compiler for dmap.
	const QString scope = QCoreApplication::applicationDirPath();
	const QVector<BuildProgramUse> uses {compilerPlanProgramUse(plan)};
	const BuildProgramReview withoutInstallations = reviewBuildPrograms(uses, scope, knownCompilerPrograms(userCompilerRegistryOptions({})), {});
	const BuildProgramReview withInstallations = reviewBuildPrograms(uses, scope, knownCompilerPrograms(userCompilerRegistryOptions({}), {installation}), {});
	if (withoutInstallations.trust.value(0) != BuildProgramTrust::Untrusted || withInstallations.trust.value(0) != BuildProgramTrust::Known) {
		return fail("Expected the installation's executable to be known only through the user's installations.");
	}
	GameInstallationProfile quakeInstallation = installation;
	quakeInstallation.engineFamily = GameEngineFamily::IdTech2;
	if (reviewBuildPrograms(uses, scope, knownCompilerPrograms(userCompilerRegistryOptions({}), {quakeInstallation}), {}).trust.value(0) != BuildProgramTrust::Untrusted) {
		return fail("Expected a non-idTech4 game's executable not to count as a dmap compiler.");
	}

	// The pipeline for idTech4 maps.
	if (!buildPipelineIdsForInput(mapPath).contains(QStringLiteral("idtech4-dmap"))) {
		return fail("Expected an idtech4-dmap pipeline for .map files.");
	}
	BuildPipelineRequest pipelineRequest;
	pipelineRequest.pipelineId = QStringLiteral("idtech4-dmap");
	pipelineRequest.inputPath = mapPath;
	pipelineRequest.gameInstallation = installation;
	const BuildPipelineResult pipelinePlan = planBuildPipeline(pipelineRequest);
	if (pipelinePlan.plannedStageCount != 1 || !pipelinePlan.stages.value(0).plan.isRunnable() || !pipelinePlan.finalOutputPath.endsWith(QStringLiteral("maps/test.proc"))) {
		return fail("Expected the dmap pipeline to plan one runnable stage ending in the .proc.");
	}

	// Launching: the doom3-source-port profile, and the map named by the build.
	if (defaultGameLaunchProfileId(GameEngineFamily::IdTech4) != QStringLiteral("doom3-source-port") || !gameLaunchProfileIds().contains(QStringLiteral("doom3-source-port"))) {
		return fail("Expected doom3-source-port as idTech4's launch profile.");
	}
	if (launchMapNameForBuiltMap(pipelinePlan.finalOutputPath, GameEngineFamily::IdTech4) != QStringLiteral("test")
		|| launchMapNameForBuiltMap(mapPath, GameEngineFamily::IdTech4) != QStringLiteral("test")
		|| !launchMapNameForBuiltMap(mapPath, GameEngineFamily::IdTech2).isEmpty()
		|| launchMapNameForBuiltMap(QStringLiteral("maps/start.bsp")) != QStringLiteral("start")) {
		return fail("Expected a .proc or an idTech4 .map to name the map, and a .map not to for Quake.");
	}
	GameLaunchRequest launch;
	launch.mapName = QStringLiteral("test");
	launch.bspPath = pipelinePlan.finalOutputPath;
	const GameLaunchPlan launchPlan = buildGameLaunchPlan(launch, installation);
	const QStringList launchArguments {QStringLiteral("+set"), QStringLiteral("fs_basepath"), QDir::cleanPath(gameRoot), QStringLiteral("+map"), QStringLiteral("test")};
	if (!launchPlan.runnable || launchPlan.profile.id != QStringLiteral("doom3-source-port") || launchPlan.arguments != launchArguments) {
		std::cerr << launchPlan.commandLine.toStdString() << "\n";
		return fail("Expected Doom 3's launch to set the base path and load the map, leaving fs_game out for the base game.");
	}
	launch.modDirectory = QStringLiteral("mymod");
	if (!buildGameLaunchPlan(launch, installation).arguments.join(QLatin1Char(' ')).contains(QStringLiteral("+set fs_game mymod"))) {
		return fail("Expected a mod launch to set fs_game.");
	}

	// Test-map deployment copies the map, its script and dmap's outputs.
	const GameMapDeployPlan deploy = planGameMapDeploy(installation, QString(), pipelinePlan.finalOutputPath);
	QStringList deployed;
	for (const GameMapDeployFile& file : deploy.files) {
		deployed << QFileInfo(file.destinationPath).fileName();
	}
	deployed.sort();
	if (!deploy.runnable() || QFileInfo(deploy.targetDirectory) != QFileInfo(QDir(gameRoot).filePath(QStringLiteral("base/maps")))
		|| deployed != QStringList {QStringLiteral("test.aas48"), QStringLiteral("test.aas96"), QStringLiteral("test.cm"), QStringLiteral("test.map"), QStringLiteral("test.proc"), QStringLiteral("test.script")}) {
		std::cerr << deployed.join(QLatin1Char(' ')).toStdString() << "\n";
		return fail("Expected the map, script, .proc, .cm and .aas files to be copied into base/maps.");
	}
	GameInstallationProfile readOnly = installation;
	readOnly.readOnly = true;
	if (planGameMapDeploy(readOnly, QString(), pipelinePlan.finalOutputPath).runnable() || !deployGameMap(deploy, &deployed, &error)
		|| !QFileInfo(QDir(gameRoot).filePath(QStringLiteral("base/maps/test.proc"))).isFile()) {
		return fail("Expected a read-only installation to refuse the copy and a writable one to receive it.");
	}

	// Release formats and stock packages.
	if (defaultReleaseFormatId(QStringLiteral("doom3"), ReleaseScope::Maps) != QStringLiteral("pk4")
		|| defaultReleasePackageFormat(QStringLiteral("quake4")) != QStringLiteral("pk4") || defaultReleasePackageFormat(QStringLiteral("quake3")) != QStringLiteral("pk3")) {
		return fail("Expected pk4 as the idTech4 games' release format.");
	}
	if (gameStockPackageCandidates(QStringLiteral("doom3")).value(0).relativePath != QStringLiteral("base/*.pk4")
		|| gameStockPackageCandidates(QStringLiteral("quake4")).value(0).relativePath != QStringLiteral("q4base/*.pk4")) {
		return fail("Expected the idTech4 stock packages as pk4 globs in their base folders.");
	}
	GameAssetRegisterBuildRequest registerRequest;
	registerRequest.installation = installation;
	const GameAssetRegisterBuildResult registered = buildGameAssetRegister(registerRequest);
	bool materialIndexed = false;
	for (const GameAssetRegisterName& name : registered.registerData.shaders) {
		materialIndexed = materialIndexed || name.name == QStringLiteral("textures/test/wall");
	}
	if (!registered.succeeded || registered.registerData.sources.size() != 2 || !registered.registerData.sources.at(0).relativePath.endsWith(QStringLiteral("pak000.pk4"))
		|| !materialIndexed || !registered.registerData.file(QStringLiteral("maps/stock.map"))) {
		std::cerr << registered.error.toStdString() << "\n";
		return fail("Expected both stock pk4s in name order, with the .mtr material names indexed.");
	}

	// A prepared Doom 3 build: captured, compiled in its own game folder,
	// published as a .pk4 that holds the map and dmap's outputs.
	const QString assets = temp.filePath(QStringLiteral("assets"));
	if (!writeFile(QDir(assets).filePath(QStringLiteral("materials/mine.mtr")), "textures/mine/floor\n{\n}\n")) {
		return fail("Expected the asset folder fixture.");
	}
	PackageArchive archive;
	if (!archive.load(assets, &error)) {
		return fail("Expected the asset folder to open.");
	}
	if (levelBuildTargetForDocument(document) != QStringLiteral("doom3")) {
		return fail("Expected an idTech4 map's prepared build target to be doom3.");
	}
	LevelBuildWorkspaceRequest prepare;
	prepare.directory = temp.filePath(QStringLiteral("workspace"));
	prepare.mapName = QStringLiteral("test");
	const LevelBuildWorkspace workspace = prepareLevelBuildWorkspace(document, archive, prepare);
	if (!workspace.ready || workspace.target != QStringLiteral("doom3") || workspace.assetPrefix() != QStringLiteral("game/base/")
		|| workspace.defaultPipeline() != QStringLiteral("idtech4-dmap") || workspace.packageSuffix() != QStringLiteral("pk4")) {
		std::cerr << workspace.error.toStdString() << "\n";
		return fail("Expected a doom3 workspace under game/base built by dmap into a .pk4.");
	}
	if (levelBuildArtifactKind(QStringLiteral("game/base/maps/test.proc"), QStringLiteral("test"), QStringLiteral("doom3")) != LevelBuildArtifactKind::CompiledMap
		|| levelBuildArtifactKind(QStringLiteral("game/base/maps/test.aas48"), QStringLiteral("test"), QStringLiteral("doom3")) != LevelBuildArtifactKind::CompiledCompanion
		|| levelBuildArtifactKind(QStringLiteral("game/base/qconsole.log"), QStringLiteral("test"), QStringLiteral("doom3")) != LevelBuildArtifactKind::EngineState
		|| levelBuildArtifactKind(QStringLiteral("game/base/maps/test.map"), QStringLiteral("test"), QStringLiteral("doom3")) != LevelBuildArtifactKind::Unknown) {
		return fail("Expected dmap outputs, the game's own files and the map itself to be told apart.");
	}
	BuildPipelineRequest preparedRequest;
	preparedRequest.pipelineId = workspace.defaultPipeline();
	preparedRequest.gameInstallation = installation;
	preparedRequest.gameModDirectory = QStringLiteral("ignored");
	preparedRequest.stageTimeoutMs = 60000;
	BuildPipelineRequest configured = preparedRequest;
	if (!configureLevelBuildPipeline(workspace, &configured, &error) || QFileInfo(configured.gameStagingRootPath) != QFileInfo(QDir(workspace.directory).filePath(QStringLiteral("game")))
		|| !configured.gameModDirectory.isEmpty()) {
		return fail("Expected the prepared build to compile in its own game folder for the base game.");
	}
	BuildPipelineRequest injected = preparedRequest;
	injected.stageExtraArguments.insert(QStringLiteral("dmap"), {QStringLiteral("+set"), QStringLiteral("fs_savepath"), QStringLiteral("x")});
	if (configureLevelBuildPipeline(workspace, &injected, &error)) {
		return fail("Expected a prepared dmap stage to refuse console commands among its switches.");
	}
	const BuildPipelineResult built = runLevelBuildWorkspace(workspace, preparedRequest);
	if (!built.succeeded()) {
		std::cerr << buildPipelineResultText(built).toStdString() << "\n";
		return fail("Expected the prepared dmap build to succeed.");
	}
	const QString package = temp.filePath(QStringLiteral("published/test.pk4"));
	QDir().mkpath(QFileInfo(package).absolutePath());
	LevelBuildPackageRequest publish;
	publish.outputPath = package;
	const LevelBuildPackageResult published = publishLevelBuildPackage(workspace, publish);
	PackageArchive pk4;
	if (!published.succeeded() || !pk4.load(package, &error) || pk4.format() != PackageArchiveFormat::Zip || !hasEntry(pk4, QStringLiteral("maps/test.map"))
		|| !hasEntry(pk4, QStringLiteral("maps/test.proc")) || !hasEntry(pk4, QStringLiteral("maps/test.aas48")) || !hasEntry(pk4, QStringLiteral("materials/mine.mtr"))
		|| hasEntry(pk4, QStringLiteral("qconsole.log")) || hasEntry(pk4, QStringLiteral("DoomConfig.cfg"))) {
		std::cerr << published.error.toStdString() << "\n";
		return fail("Expected a ZIP .pk4 with the map, its outputs and assets, and none of the game's own files.");
	}
	GameInstallationProfile deployTarget = installation;
	deployTarget.readOnly = true;
	const LevelBuildDeploymentPlan deployment = planLevelBuildDeployment(workspace, deployTarget);
	if (!deployment.ready || QFileInfo(deployment.packagePath).fileName() != QStringLiteral("zz_slopstudio_test.pk4")
		|| deployment.launch.profile.id != QStringLiteral("doom3-source-port") || !deployment.launch.arguments.contains(QStringLiteral("+map"))) {
		std::cerr << deployment.error.toStdString() << "\n";
		return fail("Expected a reviewed deployment of zz_slopstudio_test.pk4 into base, after the stock packs, with a windowed launch.");
	}
	LevelBuildDeploymentOptions options;
	options.allowReadOnlyWrite = true;
	const LevelBuildDeploymentResult deployedBuild = deployLevelBuild(workspace, deployment, options);
	if (!deployedBuild.succeeded() || !QFileInfo(QDir(gameRoot).filePath(QStringLiteral("base/zz_slopstudio_test.pk4"))).isFile() || deployedBuild.launched) {
		std::cerr << deployedBuild.error.toStdString() << "\n";
		return fail("Expected the .pk4 deployed into the game folder without launching.");
	}
	GameInstallationProfile quake3 = installation;
	quake3.gameKey = QStringLiteral("quake3");
	quake3.engineFamily = GameEngineFamily::IdTech3;
	if (levelBuildDeploymentInstallationCompatible(workspace, quake3)) {
		return fail("Expected a Doom 3 build not to deploy into Quake III.");
	}

	// The command line, when the slopstudio program is given: an installation
	// added by hand, a dmap plan for it, the pipeline and the launch plan.
	if (appArgs.size() < 2) {
		return EXIT_SUCCESS;
	}
	const QString settingsFile = temp.filePath(QStringLiteral("cli-settings.ini"));
	const auto cli = [&](const QStringList& args, int expectedCode, QJsonObject* json) {
		QProcess process;
		process.setWorkingDirectory(temp.path());
		process.start(appArgs.at(1), QStringList {QStringLiteral("--cli"), QStringLiteral("--json"), QStringLiteral("--settings-file"), settingsFile} + args);
		const bool done = process.waitForStarted() && process.waitForFinished(120000);
		const QByteArray out = process.readAllStandardOutput();
		if (!done || process.exitCode() != expectedCode) {
			std::cerr << args.join(QLatin1Char(' ')).toStdString() << " -> " << process.exitCode() << "\n" << out.constData() << process.readAllStandardError().constData() << "\n";
			process.kill();
			process.waitForFinished();
			return false;
		}
		*json = QJsonDocument::fromJson(out).object();
		return true;
	};
	QJsonObject json;
	if (!cli({QStringLiteral("install"), QStringLiteral("add"), gameRoot, QStringLiteral("--install-game"), QStringLiteral("doom3"),
			QStringLiteral("--install-name"), QStringLiteral("Doom 3 CLI fixture"), QStringLiteral("--install-executable"), QCoreApplication::applicationFilePath()}, 0, &json)) {
		return fail("Expected install add to save a Doom 3 installation.");
	}
	const QString installationId = json.value(QStringLiteral("installation")).toObject().value(QStringLiteral("id")).toString();
	if (installationId.isEmpty() || json.value(QStringLiteral("installation")).toObject().value(QStringLiteral("engineFamily")).toString() != QStringLiteral("idtech4")) {
		return fail("Expected the added installation to be idTech4.");
	}
	if (!cli({QStringLiteral("compiler"), QStringLiteral("plan"), QStringLiteral("idtech4-dmap"), QStringLiteral("--input"), mapPath,
			QStringLiteral("--installation"), installationId, QStringLiteral("--mod"), QStringLiteral("mymod")}, 0, &json)) {
		return fail("Expected compiler plan idtech4-dmap to plan the game's dmap.");
	}
	const QJsonObject cliPlan = json.value(QStringLiteral("plan")).toObject();
	QStringList cliArguments;
	for (const QJsonValue& value : cliPlan.value(QStringLiteral("arguments")).toArray()) {
		cliArguments << value.toString();
	}
	if (!cliPlan.value(QStringLiteral("runnable")).toBool() || cliArguments.value(cliArguments.indexOf(QStringLiteral("fs_game")) + 1) != QStringLiteral("mymod")
		|| cliArguments.last() != QStringLiteral("+quit") || !cliPlan.value(QStringLiteral("gameStaging")).toObject().value(QStringLiteral("outputDirectory")).toString().endsWith(QStringLiteral("mymod/maps"))) {
		return fail("Expected the CLI plan to run the installation with its mod and show the staging.");
	}
	if (!cli({QStringLiteral("build"), QStringLiteral("plan"), QStringLiteral("idtech4-dmap"), QStringLiteral("--input"), mapPath, QStringLiteral("--installation"), installationId}, 0, &json)
		|| !json.value(QStringLiteral("pipeline")).toObject().value(QStringLiteral("finalOutputPath")).toString().endsWith(QStringLiteral("test.proc"))
		|| json.value(QStringLiteral("programTrust")).toObject().value(QStringLiteral("needsConfirmation")).toBool()) {
		return fail("Expected build plan idtech4-dmap to end in the .proc without asking to trust the installation's game.");
	}
	if (!cli({QStringLiteral("launch"), QStringLiteral("plan"), QStringLiteral("--bsp"), pipelinePlan.finalOutputPath, QStringLiteral("--installation"), installationId}, 0, &json)) {
		return fail("Expected launch plan for the installation.");
	}
	const QJsonObject cliLaunch = json.value(QStringLiteral("plan")).toObject();
	QStringList cliLaunchArguments;
	for (const QJsonValue& value : cliLaunch.value(QStringLiteral("arguments")).toArray()) {
		cliLaunchArguments << value.toString();
	}
	if (cliLaunch.value(QStringLiteral("profileId")).toString() != QStringLiteral("doom3-source-port") || cliLaunchArguments.mid(cliLaunchArguments.indexOf(QStringLiteral("+map")), 2) != QStringList {QStringLiteral("+map"), QStringLiteral("test")}) {
		return fail("Expected the CLI launch plan to use doom3-source-port and name the map from the .proc.");
	}

	return EXIT_SUCCESS;
}
