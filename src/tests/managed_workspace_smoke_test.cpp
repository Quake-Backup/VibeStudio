#include "cli/workspace.h"
#include "core/build_pipeline.h"
#include "core/game_asset_register.h"
#include "core/game_installation.h"
#include "core/managed_workspace.h"
#include "core/project_manifest.h"
#include "core/release_notes.h"
#include "core/release_plan.h"
#include "core/studio_settings.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <iostream>

using namespace slopstudio;

namespace {

bool g_ok = true;

bool expect(bool condition, const char* message, const QString& detail = {})
{
	if (!condition) {
		g_ok = false;
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << " [" << detail.toStdString() << "]";
		}
		std::cerr << '\n';
	}
	return condition;
}

bool writeBytes(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QByteArray readBytes(const QString& path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temporary directory")) {
		return 1;
	}

	const QString workspacesRoot = temp.filePath(QStringLiteral("workspaces"));
	qputenv("SLOPSTUDIO_WORKSPACES_DIR", workspacesRoot.toUtf8());
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	expect(QDir::cleanPath(managedWorkspacesDirectory()) == QDir::cleanPath(workspacesRoot),
		"SLOPSTUDIO_WORKSPACES_DIR overrides storage root", managedWorkspacesDirectory());

	// 1. Game key to game pack mapping
	expect(gamePackIdForGameKey(QStringLiteral("quake")) == QStringLiteral("quake"), "quake game pack mapping");
	expect(gamePackIdForGameKey(QStringLiteral("quake2")) == QStringLiteral("quake2"), "quake2 game pack mapping");
	expect(gamePackIdForGameKey(QStringLiteral("quake3")) == QStringLiteral("quake3"), "quake3 game pack mapping");
	expect(gamePackIdForGameKey(QStringLiteral("doom")) == QStringLiteral("doom"), "doom game pack mapping");

	// 2. Create managed workspace bound to an installation (inheriting game pack & mod)
	GameInstallationProfile installation;
	installation.id = QStringLiteral("q2-steam-main");
	installation.gameKey = QStringLiteral("quake2");
	installation.displayName = QStringLiteral("Quake II (Steam)");
	installation.rootPath = temp.filePath(QStringLiteral("games/quake2"));
	QDir().mkpath(QDir(installation.rootPath).filePath(QStringLiteral("baseq2")));

	WorkspaceCreateRequest createReq;
	createReq.name = QStringLiteral("Iron Foundry");
	createReq.description = QStringLiteral("Quake II industrial single-player episode.");
	createReq.installationId = installation.id;
	createReq.modDirectory = QStringLiteral("foundry");
	createReq.modPackIds = {QStringLiteral("mod-q2-rogue")};
	createReq.standalone = false;
	createReq.createInitialSavePoint = true;

	ManagedWorkspace ws;
	QString error;
	expect(createManagedWorkspace(createReq, &installation, &ws, &error), "create managed workspace", error);
	expect(!ws.id.isEmpty() && ws.name == QStringLiteral("Iron Foundry"), "workspace id and name");
	expect(ws.installationId == installation.id && ws.gameKey == QStringLiteral("quake2")
			&& ws.gamePackId == QStringLiteral("quake2"),
		"workspace inherits installation game key and game pack");
	expect(ws.modPackIds == QStringList{QStringLiteral("mod-q2-rogue")} && ws.modDirectory == QStringLiteral("foundry"),
		"workspace stores mod packs and mod directory");
	expect(!ws.headSnapshotId.isEmpty(), "initial save point created");
	expect(QDir(ws.contentPath).exists() && QDir(ws.snapshotsPath).exists() && QDir(ws.releasesPath).exists(),
		"workspace directory structure created");

	QString detectedId;
	QString detectedRoot;
	expect(isManagedWorkspaceContentPath(ws.contentPath, &detectedId, &detectedRoot)
			&& detectedId == ws.id && QDir::cleanPath(detectedRoot) == QDir::cleanPath(ws.rootPath),
		"content path resolves back to managed workspace");

	ProjectManifest manifest;
	expect(loadProjectManifest(ws.contentPath, &manifest, &error), "synced project manifest readable", error);
	expect(manifest.gameKey == QStringLiteral("quake2") && manifest.selectedInstallationId == installation.id,
		"synced project manifest mirrors workspace installation");

	// 3. Persist settings and full resumable session state
	ws.settings.editorProfileId = QStringLiteral("trenchbroom");
	ws.settings.levelAssetScope = WorkspaceAssetScope::WorkspaceOnly;
	ws.settings.levelGridSize = 16.0;
	ws.settings.levelGridSnapSet = true;
	ws.settings.levelGridSnap = true;
	ws.session.activeModule = QStringLiteral("levels");
	ws.session.mapPath = QStringLiteral("maps/foundry01.map");
	ws.session.codeFiles = {QStringLiteral("scripts/foundry.shader")};
	ws.session.currentCodeFile = QStringLiteral("scripts/foundry.shader");
	ws.session.secondCodeFiles = {QStringLiteral("scripts/extra.cfg")};
	ws.session.currentSecondCodeFile = QStringLiteral("scripts/extra.cfg");
	ws.session.activeCodeGroup = 1;
	ws.session.modelSources = {QStringLiteral("models/crate.mesh.json")};
	ws.session.textureSources = {QStringLiteral("textures/iron/plate.png")};
	ws.session.audioSources = {QStringLiteral("sound/ambient/forge.wav")};
	ws.session.recentTextures = {QStringLiteral("iron/plate")};
	expect(saveManagedWorkspace(ws, &error), "save workspace settings and session", error);

	ManagedWorkspace reloaded;
	expect(loadManagedWorkspace(ws.id, &reloaded, &error), "reload workspace by id", error);
	expect(reloaded.settings.editorProfileId == QStringLiteral("trenchbroom")
			&& reloaded.settings.levelAssetScope == WorkspaceAssetScope::WorkspaceOnly
			&& reloaded.settings.levelGridSize == 16.0,
		"workspace studio settings round-trip");
	expect(reloaded.session.activeModule == QStringLiteral("levels")
			&& reloaded.session.mapPath == QStringLiteral("maps/foundry01.map")
			&& reloaded.session.secondCodeFiles == ws.session.secondCodeFiles
			&& reloaded.session.activeCodeGroup == 1
			&& reloaded.session.textureSources == ws.session.textureSources
			&& reloaded.session.recentTextures == ws.session.recentTextures,
		"workspace resumable session round-trip");

	// 4. Incorporate external assets (individual files + folder with LICENSE.txt)
	const QString externalPack = temp.filePath(QStringLiteral("external_pack_secret_user_dir"));
	const QString extTex = QDir(externalPack).filePath(QStringLiteral("steel_grate.png"));
	const QString extSound = QDir(externalPack).filePath(QStringLiteral("forge_hum.wav"));
	const QString extLicense = QDir(externalPack).filePath(QStringLiteral("LICENSE.txt"));
	expect(writeBytes(extTex, QByteArrayLiteral("PNG_FAKE_TEXTURE_V1")), "write external texture");
	expect(writeBytes(extSound, QByteArrayLiteral("RIFF_FAKE_SOUND_V1")), "write external sound");
	expect(writeBytes(extLicense, QByteArrayLiteral("Creative Commons Attribution 4.0 International (CC-BY-4.0)\nAuthor: Makkon\n")),
		"write adjacent licence file");

	WorkspaceIncorporateOptions incOpts;
	incOpts.targetSubfolder = QStringLiteral("foundry");
	incOpts.status = WorkspaceAttributionStatus::NeedsReview;
	const WorkspaceIncorporateResult incRes = incorporateFilesIntoWorkspace(reloaded, {extTex, extSound}, incOpts);
	expect(incRes.succeeded && incRes.copiedCount == 2 && incRes.failedCount == 0,
		"incorporate external texture and sound", incRes.error);

	QString texVpath;
	QString soundVpath;
	bool sawLicenseHint = false;
	for (const WorkspaceIncorporateItemResult& item : incRes.items) {
		if (item.virtualPath.endsWith(QStringLiteral("steel_grate.png"))) {
			texVpath = item.virtualPath;
		} else if (item.virtualPath.endsWith(QStringLiteral("forge_hum.wav"))) {
			soundVpath = item.virtualPath;
		}
		if (item.detectedLicenseHint.contains(QStringLiteral("LICENSE.txt"), Qt::CaseInsensitive)) {
			sawLicenseHint = true;
		}
	}
	expect(texVpath == QStringLiteral("textures/foundry/steel_grate.png"), "texture routed into textures/foundry", texVpath);
	expect(soundVpath == QStringLiteral("sound/foundry/forge_hum.wav"), "sound routed into sound/foundry", soundVpath);
	expect(sawLicenseHint, "adjacent LICENSE.txt hint detected during incorporation");
	expect(QFileInfo::exists(QDir(reloaded.contentPath).filePath(texVpath)), "incorporated texture copied into content/");

	// 5. Attribution ledger & CREDITS.txt generation
	WorkspaceAttributionLedger ledger;
	expect(loadWorkspaceAttributions(reloaded, &ledger, &error), "load attribution ledger", error);
	expect(ledger.needsReviewCount() == 2, "both incorporated files start as NeedsReview",
		QStringLiteral("count=%1").arg(ledger.needsReviewCount()));

	expect(updateWorkspaceAttributions(reloaded, {texVpath}, WorkspaceAttributionStatus::Verified,
		QStringLiteral("Makkon"), QStringLiteral("CC-BY-4.0"), QStringLiteral("https://example.org/makkon"),
		QStringLiteral("Attribution verified from pack licence."), &error), "verify texture attribution", error);
	expect(loadWorkspaceAttributions(reloaded, &ledger, &error), "reload ledger after update", error);
	expect(ledger.verifiedCount() == 1 && ledger.needsReviewCount() == 1, "verified and needsReview counts updated");

	const QString creditsText = generateWorkspaceCreditsText(reloaded, ledger);
	expect(creditsText.contains(QStringLiteral("Makkon")) && creditsText.contains(QStringLiteral("CC-BY-4.0"))
			&& creditsText.contains(texVpath),
		"CREDITS.txt contains verified author, licence and path");
	expect(!creditsText.contains(QStringLiteral("external_pack_secret_user_dir")),
		"CREDITS.txt does not leak private local source directories");

	// 6. Release plan & release notes integration with attributions
	{
		ReleaseRequest relReq;
		relReq.manifest = manifest;
		relReq.gameKey = QStringLiteral("quake2");
		relReq.scope = ReleaseScope::Project;
		relReq.release.title = QStringLiteral("Iron Foundry");
		relReq.release.version = QStringLiteral("1.0.0");
		const ReleasePlan plan = planRelease(relReq);

		bool hasAttributionProblem = false;
		for (const ReleaseProblem& problem : plan.problems) {
			if (problem.kind == QStringLiteral("attribution-review") && !problem.blocking) {
				hasAttributionProblem = true;
			}
		}
		expect(hasAttributionProblem, "release plan reports advisory attribution-review problem for unverified asset");
		expect(!plan.creditLines.isEmpty() && plan.creditLines.first().contains(QStringLiteral("Makkon")),
			"release plan collects verified third-party credit lines");

		const ReleaseNotesInput notesInput = releaseNotesInput(plan, {}, {}, QDate(2026, 12, 11));
		const QString notesMd = releaseNotesMarkdown(notesInput);
		const QString readmeTxt = releaseReadmeText(notesInput);
		expect(notesMd.contains(QStringLiteral("Third-party credits and licences")) && notesMd.contains(QStringLiteral("Makkon")),
			"release notes Markdown includes verified third-party credits");
		expect(readmeTxt.contains(QStringLiteral("Third-party Credits")) && readmeTxt.contains(QStringLiteral("Makkon")),
			"release readme text includes verified third-party credits");
	}

	// Standalone workspace ignores retail stock register filtering
	{
		reloaded.standalone = true;
		expect(saveManagedWorkspace(reloaded, &error), "toggle workspace standalone", error);

		auto stock = std::make_shared<GameAssetRegister>();
		stock->gameKey = QStringLiteral("quake2");
		GameAssetRegisterSource stockSource;
		stockSource.id = QStringLiteral("baseq2/pak0.pak");
		stockSource.role = QStringLiteral("base");
		stockSource.label = QStringLiteral("pak0.pak");
		stock->sources.push_back(stockSource);
		GameAssetRegisterFile stockEntry;
		stockEntry.path = texVpath;
		stockEntry.sizeBytes = static_cast<quint64>(readBytes(QDir(reloaded.contentPath).filePath(texVpath)).size());
		stockEntry.source = 0;
		stock->files.push_back(stockEntry);
		stock->rebuildIndex();

		ReleaseRequest standaloneReq;
		standaloneReq.manifest = manifest;
		standaloneReq.gameKey = QStringLiteral("quake2");
		standaloneReq.scope = ReleaseScope::Project;
		standaloneReq.release.title = QStringLiteral("Iron Foundry Standalone");
		standaloneReq.release.version = QStringLiteral("1.0.0");
		standaloneReq.stock = stock;
		const ReleasePlan standalonePlan = planRelease(standaloneReq);
		expect(standalonePlan.entry(texVpath) != nullptr, "standalone workspace keeps all files without stock pruning");

		reloaded.standalone = false;
		expect(saveManagedWorkspace(reloaded, &error), "restore workspace non-standalone", error);
	}

	// 7. Git-like save points: diff, create, modify, restore (with safety save point), delete + GC
	const WorkspaceWorkingDiff diffBeforeSave = computeWorkspaceWorkingDiff(reloaded, &error);
	expect(diffBeforeSave.isDirty() && diffBeforeSave.addedCount() >= 2,
		"working diff sees incorporated files as added", QStringLiteral("added=%1").arg(diffBeforeSave.addedCount()));

	WorkspaceSnapshot snap2;
	expect(createWorkspaceSavePoint(&reloaded, QStringLiteral("Incorporated foundry assets"), QStringLiteral("v0.1"), false, &snap2, &error),
		"create save point", error);
	expect(reloaded.headSnapshotId == snap2.id && snap2.tag == QStringLiteral("v0.1"), "head updated to new save point");

	const WorkspaceWorkingDiff diffClean = computeWorkspaceWorkingDiff(reloaded, &error);
	expect(!diffClean.isDirty(), "working tree clean immediately after save point");

	// Mutate texture & add a map, then restore back to snap2
	const QString mapFile = QDir(reloaded.contentPath).filePath(QStringLiteral("maps/foundry01.map"));
	expect(writeBytes(QDir(reloaded.contentPath).filePath(texVpath), QByteArrayLiteral("PNG_MUTATED_BROKEN")), "mutate texture");
	expect(writeBytes(mapFile, QByteArrayLiteral("// temp map\n")), "write new map");

	const WorkspaceWorkingDiff diffDirty = computeWorkspaceWorkingDiff(reloaded, &error);
	expect(diffDirty.modifiedCount() == 1 && diffDirty.addedCount() == 1,
		"working diff detects modified texture and added map");

	WorkspaceSnapshot safetySnap;
	expect(restoreWorkspaceSavePoint(&reloaded, snap2.id, true, &safetySnap, &error),
		"restore save point with safety snapshot", error);
	expect(safetySnap.automatic && !safetySnap.id.isEmpty(), "safety save point created automatically before restore");
	expect(readBytes(QDir(reloaded.contentPath).filePath(texVpath)) == QByteArrayLiteral("PNG_FAKE_TEXTURE_V1"),
		"restored texture bytes match saved snapshot");
	expect(!QFileInfo::exists(mapFile), "untracked file added after snapshot removed on restore");
	expect(!computeWorkspaceWorkingDiff(reloaded, &error).isDirty(), "working tree clean after restore");

	QVector<WorkspaceSnapshot> snapshots;
	expect(loadWorkspaceSnapshots(reloaded, &snapshots, &error) && snapshots.size() == 3,
		"three snapshots recorded (initial, v0.1, safety)", QStringLiteral("count=%1").arg(snapshots.size()));
	const QVector<WorkspaceFileChange> between = diffWorkspaceSnapshots(snap2, safetySnap);
	expect(between.size() == 2, "diff between two snapshots reports 2 changes", QStringLiteral("changes=%1").arg(between.size()));

	expect(deleteWorkspaceSavePoint(&reloaded, safetySnap.id, &error), "delete safety save point and GC blobs", error);
	expect(loadWorkspaceSnapshots(reloaded, &snapshots, &error) && snapshots.size() == 2, "snapshot count reduced to 2");

	// 8. Remove content file & duplicate workspace
	int removedCount = 0;
	expect(removeWorkspaceContentFiles(reloaded, {soundVpath}, &removedCount, &error) && removedCount == 1,
		"remove workspace content file", error);
	expect(!QFileInfo::exists(QDir(reloaded.contentPath).filePath(soundVpath)), "removed file deleted from content/");
	expect(loadWorkspaceAttributions(reloaded, &ledger, &error) && ledger.find(soundVpath) == nullptr,
		"attribution pruned for removed file");

	ManagedWorkspace copy;
	expect(duplicateManagedWorkspace(reloaded.id, QStringLiteral("Iron Foundry Fork"), &copy, &error),
		"duplicate managed workspace", error);
	expect(copy.id != reloaded.id && copy.name == QStringLiteral("Iron Foundry Fork")
			&& QFileInfo::exists(QDir(copy.contentPath).filePath(texVpath)),
		"duplicated workspace has distinct id and copied content");

	// 9. CLI managed workspace commands
	auto cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("--cli"),
		QStringLiteral("workspace"), QStringLiteral("new"), QStringLiteral("CLI Arena"),
		QStringLiteral("--game"), QStringLiteral("quake3"), QStringLiteral("--standalone"), QStringLiteral("--json")});
	expect(cli.exitCode == 0, "CLI workspace new succeeds", cli.error);
	const QString cliWsId = cli.payload.value(QStringLiteral("workspace")).toObject().value(QStringLiteral("id")).toString();
	expect(!cliWsId.isEmpty(), "CLI workspace new returns workspace id");

	cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("workspace"), QStringLiteral("list"), QStringLiteral("--json")});
	expect(cli.exitCode == 0 && cli.payload.value(QStringLiteral("workspaces")).toArray().size() >= 3,
		"CLI workspace list returns all managed workspaces", cli.error);

	cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("workspace"), QStringLiteral("incorporate"),
		cliWsId, extTex, QStringLiteral("--subfolder"), QStringLiteral("arena"), QStringLiteral("--author"), QStringLiteral("Clin"),
		QStringLiteral("--license"), QStringLiteral("CC0-1.0"), QStringLiteral("--attribution-status"), QStringLiteral("verified"), QStringLiteral("--json")});
	expect(cli.exitCode == 0 && cli.payload.value(QStringLiteral("copiedCount")).toInt() == 1,
		"CLI workspace incorporate copies file with attribution", cli.error);

	cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("workspace"), QStringLiteral("credits"),
		cliWsId, QStringLiteral("--write-credits"), QStringLiteral("--json")});
	expect(cli.exitCode == 0 && cli.payload.value(QStringLiteral("attributions")).toObject().value(QStringLiteral("verifiedCount")).toInt() == 1,
		"CLI workspace credits inspects and writes CREDITS.txt", cli.error);

	cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("workspace"), QStringLiteral("save-point"),
		cliWsId, QStringLiteral("--message"), QStringLiteral("First arena blockout"), QStringLiteral("--tag"), QStringLiteral("v0.1"), QStringLiteral("--json")});
	expect(cli.exitCode == 0 && !cli.payload.value(QStringLiteral("savePoint")).toObject().value(QStringLiteral("id")).toString().isEmpty(),
		"CLI workspace save-point create succeeds", cli.error);

	cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("workspace"), QStringLiteral("save-point"),
		cliWsId, QStringLiteral("--list"), QStringLiteral("--json")});
	expect(cli.exitCode == 0 && cli.payload.value(QStringLiteral("savePoints")).toArray().size() >= 2,
		"CLI workspace save-point list succeeds", cli.error);

	cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("workspace"), QStringLiteral("info"),
		cliWsId, QStringLiteral("--json")});
	expect(cli.exitCode == 0 && cli.payload.value(QStringLiteral("workspace")).toObject().value(QStringLiteral("standalone")).toBool(),
		"CLI workspace info returns standalone metadata", cli.error);

	cli = cli::runWorkspaceCommand({QStringLiteral("slopstudio"), QStringLiteral("workspace"), QStringLiteral("delete"),
		cliWsId, QStringLiteral("--yes"), QStringLiteral("--json")});
	expect(cli.exitCode == 0 && !loadManagedWorkspace(cliWsId, &reloaded, nullptr),
		"CLI workspace delete removes workspace", cli.error);

	// 10. Clean installation management: auto-assigned game pack, per-install settings, read-only mod discovery
	{
		const QString cleanQ2Root = temp.filePath(QStringLiteral("clean_games/quake2"));
		expect(writeBytes(QDir(cleanQ2Root).filePath(QStringLiteral("baseq2/pak0.pak")), QByteArrayLiteral("PACK")), "write clean baseq2 pak");
		expect(writeBytes(QDir(cleanQ2Root).filePath(QStringLiteral("xatrix/pak0.pak")), QByteArrayLiteral("PACK")), "write xatrix mod pak");
		expect(writeBytes(QDir(cleanQ2Root).filePath(QStringLiteral("custom_mod/maps/dm1.bsp")), QByteArrayLiteral("IBSP")), "write custom mod loose map");
		expect(writeBytes(QDir(cleanQ2Root).filePath(QStringLiteral("docs/readme.txt")), QByteArrayLiteral("not a mod")), "write non-mod docs folder");
		const QString portExe = QDir(cleanQ2Root).filePath(QStringLiteral("yquake2.exe"));
		expect(writeBytes(portExe, QByteArrayLiteral("MZ")), "write mock source port executable");

		GameInstallationProfile profile;
		profile.id = QStringLiteral("clean-q2");
		profile.gameKey = QStringLiteral("quake2");
		profile.rootPath = cleanQ2Root;
		profile.executablePath = portExe;
		profile.launchProfileId = QStringLiteral("quake2-source-port");
		profile.launchExtraArguments = QStringLiteral("+set developer 1");
		profile.defaultModId = QStringLiteral("xatrix");
		profile = normalizedGameInstallationProfile(profile);

		expect(profile.gamePackId == QStringLiteral("quake2"), "installation automatically assigns Quake II game pack", profile.gamePackId);
		expect(profile.sourcePortName == QStringLiteral("Yamagi Quake II"), "installation infers source port display name", profile.sourcePortName);
		expect(profile.readOnly, "installation stays read-only by default");

		StudioSettings installSettings;
		installSettings.upsertGameInstallation(profile);
		installSettings.sync();
		StudioSettings reloadedSettings;
		const QVector<GameInstallationProfile> savedInstalls = reloadedSettings.gameInstallations();
		GameInstallationProfile restoredInstall;
		bool foundInstall = false;
		for (const GameInstallationProfile& p : savedInstalls) {
			if (p.id == profile.id) { restoredInstall = p; foundInstall = true; break; }
		}
		expect(foundInstall && restoredInstall.gamePackId == QStringLiteral("quake2")
				&& restoredInstall.sourcePortName == QStringLiteral("Yamagi Quake II")
				&& restoredInstall.launchProfileId == QStringLiteral("quake2-source-port")
				&& restoredInstall.launchExtraArguments == QStringLiteral("+set developer 1")
				&& restoredInstall.defaultModId == QStringLiteral("xatrix"),
			"per-installation settings persist across StudioSettings reload");

		const QVector<DiscoveredGameMod> mods = discoverGameInstallationMods(restoredInstall);
		QStringList modNames;
		for (const DiscoveredGameMod& m : mods) { modNames << m.directoryName; }
		expect(modNames.contains(QStringLiteral("xatrix")) && modNames.contains(QStringLiteral("custom_mod"))
				&& !modNames.contains(QStringLiteral("baseq2")) && !modNames.contains(QStringLiteral("docs")),
			"mod discovery pulls all installed mods while excluding base game and non-mod folders", modNames.join(QStringLiteral(", ")));

		// Creating a workspace linked to this installation inherits auto-assigned game pack & default mod without placing files in install root.
		WorkspaceCreateRequest modWsReq;
		modWsReq.name = QStringLiteral("Reckoning Episode");
		modWsReq.installationId = restoredInstall.id;
		ManagedWorkspace modWs;
		expect(createManagedWorkspace(modWsReq, &restoredInstall, &modWs, &error), "create workspace inheriting install settings", error);
		expect(modWs.gamePackId == QStringLiteral("quake2") && modWs.selectedMods.contains(QStringLiteral("xatrix"))
				&& modWs.modDirectory == QStringLiteral("xatrix"),
			"workspace inherits auto-assigned game pack and installation default mod");
		expect(!QFileInfo::exists(QDir(cleanQ2Root).filePath(QStringLiteral(".slopstudio")))
				&& !QFileInfo::exists(QDir(cleanQ2Root).filePath(QStringLiteral("workspace.json"))),
			"no workspace or game pack files are placed inside the game installation directory");

		GameLaunchRequest launchReq;
		launchReq.mapName = QStringLiteral("base1");
		launchReq.modDirectory = modWs.modDirectory;
		const GameLaunchPlan launchPlan = buildGameLaunchPlan(launchReq, restoredInstall);
		expect(launchPlan.profile.id == QStringLiteral("quake2-source-port")
				&& launchPlan.arguments.contains(QStringLiteral("+set"))
				&& launchPlan.arguments.contains(QStringLiteral("developer")),
			"launch plan inherits per-installation launch profile and extra arguments", launchPlan.commandLine);
	}

	if (g_ok) {
		std::cout << "Managed workspace core and CLI smoke test passed.\n";
	}
	return g_ok ? 0 : 1;
}
