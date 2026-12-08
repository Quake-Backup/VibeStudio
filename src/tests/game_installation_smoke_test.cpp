#include "core/game_installation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <cstdlib>
#include <iostream>

namespace {

int fail(const char* message)
{
	std::cerr << message << "\n";
	return EXIT_FAILURE;
}

bool writeFile(const QString& path)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	return file.write("fixture") > 0;
}

// The games a scan offered for one folder, in the order it reported them.
QStringList gameKeysAt(const QVector<slopstudio::GameInstallationDetectionCandidate>& candidates, const QString& rootPath)
{
	QStringList keys;
	for (const slopstudio::GameInstallationDetectionCandidate& candidate : candidates) {
		if (QFileInfo(candidate.profile.rootPath) == QFileInfo(rootPath)) {
			keys << candidate.profile.gameKey;
		}
	}
	return keys;
}

const slopstudio::GameInstallationDetectionCandidate* candidateAt(const QVector<slopstudio::GameInstallationDetectionCandidate>& candidates, const QString& rootPath)
{
	for (const slopstudio::GameInstallationDetectionCandidate& candidate : candidates) {
		if (QFileInfo(candidate.profile.rootPath) == QFileInfo(rootPath)) {
			return &candidate;
		}
	}
	return nullptr;
}

} // namespace

int main()
{
	QTemporaryDir tempDir;
	if (!tempDir.isValid()) {
		return fail("Expected temporary directory.");
	}

	QDir root(tempDir.path());
	if (!root.mkpath(QStringLiteral("id1")) || !writeFile(root.filePath(QStringLiteral("id1/pak0.pak")))) {
		return fail("Expected Quake package fixture.");
	}

	slopstudio::GameInstallationProfile profile;
	profile.rootPath = tempDir.path();
	profile.gameKey = QStringLiteral("quake");
	profile.displayName = QStringLiteral("Manual Quake");
	profile.basePackagePaths = {QStringLiteral("id1/pak0.pak")};
	profile = slopstudio::normalizedGameInstallationProfile(profile);

	if (profile.id.isEmpty() || profile.gameKey != QStringLiteral("quake")) {
		return fail("Expected stable Quake installation id and key.");
	}
	if (profile.engineFamily != slopstudio::GameEngineFamily::IdTech2) {
		return fail("Expected Quake to normalize to idTech2.");
	}
	if (profile.basePackagePaths.size() != 1 || !QFile::exists(profile.basePackagePaths.front())) {
		return fail("Expected relative base package path to normalize under root.");
	}
	if (profile.paletteId != QStringLiteral("quake") || profile.compilerProfileId != QStringLiteral("slopmap2")) {
		return fail("Expected Quake defaults.");
	}

	const slopstudio::GameInstallationValidation validation = slopstudio::validateGameInstallationProfile(profile);
	if (!validation.isUsable() || !validation.errors.isEmpty()) {
		return fail("Expected valid manual profile.");
	}

	slopstudio::GameInstallationProfile missingRoot;
	missingRoot.rootPath = root.filePath(QStringLiteral("missing"));
	const slopstudio::GameInstallationValidation missingValidation = slopstudio::validateGameInstallationProfile(missingRoot);
	if (missingValidation.isUsable() || missingValidation.errors.isEmpty()) {
		return fail("Expected missing root to block validation.");
	}

	if (slopstudio::gameEngineFamilyFromId(QStringLiteral("QUAKE3")) != slopstudio::GameEngineFamily::IdTech3) {
		return fail("Expected engine family aliases to normalize.");
	}
	if (!slopstudio::knownGameKeys().contains(QStringLiteral("doom")) || !slopstudio::knownGameKeys().contains(QStringLiteral("quake3"))) {
		return fail("Expected known idTech game keys.");
	}

	QTemporaryDir steamDir;
	if (!steamDir.isValid()) {
		return fail("Expected temporary Steam directory.");
	}
	QDir steamRoot(steamDir.path());
	if (!steamRoot.mkpath(QStringLiteral("steamapps/common/Quake/id1")) || !writeFile(steamRoot.filePath(QStringLiteral("steamapps/common/Quake/id1/pak0.pak")))) {
		return fail("Expected Steam Quake fixture.");
	}
	// Executables a folder or two below the root (bin/x64) are still found.
	const QString steamQuakeRoot = steamRoot.filePath(QStringLiteral("steamapps/common/Quake"));
	const QString steamQuakeExecutable = steamRoot.filePath(QStringLiteral("steamapps/common/Quake/bin/x64/quake.exe"));
	if (!steamRoot.mkpath(QStringLiteral("steamapps/common/Quake/bin/x64")) || !writeFile(steamQuakeExecutable)) {
		return fail("Expected nested Steam Quake executable fixture.");
	}
	const QVector<slopstudio::GameInstallationDetectionCandidate> steamCandidates = slopstudio::detectSteamGameInstallations({steamDir.path()});
	if (steamCandidates.isEmpty()) {
		return fail("Expected Steam detection candidate.");
	}
	bool foundSteamQuake = false;
	for (const slopstudio::GameInstallationDetectionCandidate& candidate : steamCandidates) {
		if (candidate.sourceId == QStringLiteral("steam") && candidate.profile.gameKey == QStringLiteral("quake") && QFileInfo(candidate.profile.rootPath) == QFileInfo(steamQuakeRoot)) {
			foundSteamQuake = true;
			if (candidate.profile.manual || candidate.confidencePercent < 80) {
				return fail("Expected detected Steam profile metadata.");
			}
			if (QFileInfo(candidate.profile.executablePath) != QFileInfo(steamQuakeExecutable)) {
				return fail("Expected the executable two folders below the Steam root.");
			}
			break;
		}
	}
	if (!foundSteamQuake) {
		return fail("Expected Steam Quake detection.");
	}
	// "Quake" is part of the names "Quake 2" and "Quake III", but a folder called
	// "Quake" is not those games: one folder, one candidate.
	if (gameKeysAt(steamCandidates, steamQuakeRoot) != QStringList {QStringLiteral("quake")}) {
		return fail("Expected a folder named Quake to be offered as Quake only, not as Quake II or Quake III too.");
	}
	// The scan can be cancelled: asked between folders, a cancelled scan stops
	// and finds nothing more; one never cancelled finds the same as before.
	{
		int asked = 0;
		const QVector<slopstudio::GameInstallationDetectionCandidate> cancelled = slopstudio::detectSteamGameInstallations({steamDir.path()}, [&asked]() {
			++asked;
			return true;
		});
		if (!cancelled.isEmpty() || asked != 1) {
			return fail("Expected a cancelled scan to stop at the first folder.");
		}
		asked = 0;
		const QVector<slopstudio::GameInstallationDetectionCandidate> uncancelled = slopstudio::detectGameInstallations({steamDir.path()}, {}, [&asked]() {
			++asked;
			return false;
		});
		if (asked < 2 || gameKeysAt(uncancelled, steamQuakeRoot) != QStringList {QStringLiteral("quake")}) {
			return fail("Expected a scan that is asked but not cancelled to find the Steam Quake folder.");
		}
	}

	QTemporaryDir gogDir;
	if (!gogDir.isValid()) {
		return fail("Expected temporary GOG directory.");
	}
	QDir gogRoot(gogDir.path());
	if (!gogRoot.mkpath(QStringLiteral("Quake III Arena/baseq3")) || !writeFile(gogRoot.filePath(QStringLiteral("Quake III Arena/baseq3/pak0.pk3")))) {
		return fail("Expected GOG Quake III fixture.");
	}
	// The executable search stops two folders below the root, so detection
	// never walks a whole install that only shares a name hint.
	const QString gogQuake3Root = gogRoot.filePath(QStringLiteral("Quake III Arena"));
	if (!gogRoot.mkpath(QStringLiteral("Quake III Arena/tools/build/x64")) || !writeFile(gogRoot.filePath(QStringLiteral("Quake III Arena/tools/build/x64/quake3.exe")))) {
		return fail("Expected deeply nested GOG Quake III executable fixture.");
	}
	const QVector<slopstudio::GameInstallationDetectionCandidate> gogCandidates = slopstudio::detectGogGameInstallations({gogDir.path()});
	if (gogCandidates.isEmpty()) {
		return fail("Expected GOG detection candidate.");
	}
	bool foundGogQuake3 = false;
	for (const slopstudio::GameInstallationDetectionCandidate& candidate : gogCandidates) {
		if (candidate.sourceId == QStringLiteral("gog") && candidate.profile.gameKey == QStringLiteral("quake3") && QFileInfo(candidate.profile.rootPath) == QFileInfo(gogQuake3Root)) {
			foundGogQuake3 = true;
			if (!candidate.profile.executablePath.isEmpty()) {
				return fail("Expected no executable search three folders below the GOG root.");
			}
			break;
		}
	}
	if (!foundGogQuake3) {
		return fail("Expected GOG Quake III detection.");
	}
	// "Quake III Arena" contains "Quake" and "Quake II" as well. The game whose
	// package is in the folder wins and the name-only guesses are dropped.
	if (gameKeysAt(gogCandidates, gogQuake3Root) != QStringList {QStringLiteral("quake3")}) {
		return fail("Expected a Quake III Arena folder with its package to be offered as Quake III only.");
	}

	// Folder names decide only when no package is found, and then the closest
	// name alone; packages found under another case still count.
	QTemporaryDir namesDir;
	if (!namesDir.isValid()) {
		return fail("Expected temporary folder-name directory.");
	}
	QDir namesRoot(namesDir.path());
	const QString emptyQuake2Root = namesRoot.filePath(QStringLiteral("Quake II"));
	const QString shortQuake3Root = namesRoot.filePath(QStringLiteral("Quake 3"));
	const QString mixedCaseRoot = namesRoot.filePath(QStringLiteral("retro"));
	if (!namesRoot.mkpath(QStringLiteral("Quake II"))
		|| !namesRoot.mkpath(QStringLiteral("Quake 3/baseq3")) || !writeFile(namesRoot.filePath(QStringLiteral("Quake 3/baseq3/pak0.pk3")))
		|| !namesRoot.mkpath(QStringLiteral("retro/Id1")) || !writeFile(namesRoot.filePath(QStringLiteral("retro/Id1/PAK0.PAK")))) {
		return fail("Expected folder-name fixtures.");
	}
	const QVector<slopstudio::GameInstallationDetectionCandidate> nameCandidates = slopstudio::detectGogGameInstallations({namesDir.path()});
	if (gameKeysAt(nameCandidates, emptyQuake2Root) != QStringList {QStringLiteral("quake2")}) {
		return fail("Expected an empty Quake II folder to be offered as Quake II only, not as Quake as well.");
	}
	const slopstudio::GameInstallationDetectionCandidate* emptyQuake2 = candidateAt(nameCandidates, emptyQuake2Root);
	if (!emptyQuake2 || emptyQuake2->confidencePercent >= 80 || emptyQuake2->warnings.isEmpty() || !emptyQuake2->matchedPaths.isEmpty()) {
		return fail("Expected a name-only candidate to stay a low-confidence guess with a warning.");
	}
	if (gameKeysAt(nameCandidates, shortQuake3Root) != QStringList {QStringLiteral("quake3")}) {
		return fail("Expected a folder named Quake 3 with its package to be offered as Quake III only.");
	}
	const slopstudio::GameInstallationDetectionCandidate* shortQuake3 = candidateAt(nameCandidates, shortQuake3Root);
	if (!shortQuake3 || shortQuake3->confidencePercent < 90) {
		return fail("Expected a folder named Quake 3 to match by name and by package.");
	}
	// On Windows and macOS the filesystem already ignores case, so this only
	// proves the lookup on a case-sensitive one.
	if (gameKeysAt(nameCandidates, mixedCaseRoot) != QStringList {QStringLiteral("quake")}) {
		return fail("Expected Id1/PAK0.PAK to be found as Quake's id1/pak0.pak.");
	}
	const slopstudio::GameInstallationDetectionCandidate* mixedCase = candidateAt(nameCandidates, mixedCaseRoot);
	if (!mixedCase || mixedCase->matchedPaths.size() != 1 || !QFileInfo(mixedCase->matchedPaths.front()).isFile()
		|| mixedCase->profile.basePackagePaths.size() != 1) {
		return fail("Expected the mixed-case package to be recorded as an existing file.");
	}
	const QString foundMixedCase = slopstudio::findInstallationFile(mixedCaseRoot, QStringLiteral("id1/pak0.pak"));
	if (foundMixedCase.isEmpty() || !QFileInfo(foundMixedCase).isFile()
		|| QFileInfo(foundMixedCase) != QFileInfo(namesRoot.filePath(QStringLiteral("retro/Id1/PAK0.PAK")))) {
		return fail("Expected the installation file lookup to ignore case.");
	}
	if (!slopstudio::findInstallationFile(mixedCaseRoot, QStringLiteral("id1/pak1.pak")).isEmpty()
		|| !slopstudio::findInstallationFile(mixedCaseRoot, QStringLiteral("id1")).isEmpty()
		|| !slopstudio::findInstallationFile(mixedCaseRoot, QString()).isEmpty()) {
		return fail("Expected the installation file lookup to refuse missing files, folders and empty paths.");
	}
	slopstudio::GameInstallationProfile mixedCaseProfile;
	mixedCaseProfile.rootPath = mixedCaseRoot;
	mixedCaseProfile.gameKey = QStringLiteral("quake");
	const slopstudio::GameInstallationValidation mixedCaseValidation = slopstudio::validateGameInstallationProfile(mixedCaseProfile);
	if (!mixedCaseValidation.isUsable() || !mixedCaseValidation.warnings.isEmpty()) {
		return fail("Expected validation to find the base package whatever its case.");
	}

	// idTech4: Doom 3, Quake 4, Prey and The Dark Mod, from synthetic folders
	// that hold empty stand-ins for the base folder, a stock package and the
	// executable. Nothing is ever started.
	for (const QString& key : {QStringLiteral("doom3"), QStringLiteral("quake4"), QStringLiteral("prey"), QStringLiteral("darkmod")}) {
		const slopstudio::GameDefinition definition = slopstudio::gameDefinitionForKey(key);
		if (!slopstudio::knownGameKeys().contains(key) || definition.engineFamily != slopstudio::GameEngineFamily::IdTech4
			|| definition.defaultCompilerProfileId != QStringLiteral("idtech4-dmap") || !definition.defaultPaletteId.isEmpty()) {
			return fail("Expected the idTech4 games to be known, idTech4, built by dmap and without a palette.");
		}
		if (slopstudio::gameEngineFamilyFromId(key) != slopstudio::GameEngineFamily::IdTech4) {
			return fail("Expected each idTech4 game key to name the idTech4 family.");
		}
	}
	if (slopstudio::gameDefinitionForKey(QStringLiteral("doom3")).baseGameDirectory != QStringLiteral("base")
		|| slopstudio::gameDefinitionForKey(QStringLiteral("quake4")).baseGameDirectory != QStringLiteral("q4base")
		|| slopstudio::gameDefinitionForKey(QStringLiteral("prey")).baseGameDirectory != QStringLiteral("base")
		|| slopstudio::gameDefinitionForKey(QStringLiteral("darkmod")).baseGameDirectory != QStringLiteral("darkmod")) {
		return fail("Expected the idTech4 base game folders base, q4base, base and darkmod.");
	}

	QTemporaryDir id4Dir;
	if (!id4Dir.isValid()) {
		return fail("Expected temporary idTech4 library.");
	}
	QDir id4Root(id4Dir.path());
	const auto makeFiles = [&id4Root](const QStringList& files) {
		for (const QString& file : files) {
			if (!id4Root.mkpath(QFileInfo(file).path()) || !writeFile(id4Root.filePath(file))) {
				return false;
			}
		}
		return true;
	};
	if (!makeFiles({QStringLiteral("steamapps/common/Doom 3/base/pak000.pk4"), QStringLiteral("steamapps/common/Doom 3/Doom3.exe"),
			QStringLiteral("steamapps/common/Quake 4/q4base/pak001.pk4"), QStringLiteral("steamapps/common/Quake 4/Quake4.exe"),
			QStringLiteral("steamapps/common/Prey/base/pak000.pk4"), QStringLiteral("steamapps/common/Prey/prey.exe"),
			QStringLiteral("steamapps/common/Prey 2017/Binaries/Danielle/Prey.exe"),
			QStringLiteral("steamapps/common/DOOM 3 BFG Edition/base/_common.resources"), QStringLiteral("steamapps/common/DOOM 3 BFG Edition/DOOM3BFG.exe"),
			QStringLiteral("steamapps/common/darkmod/TheDarkModx64.exe"), QStringLiteral("steamapps/common/darkmod/tdm_base01.pk4")})) {
		return fail("Expected idTech4 folder fixtures.");
	}
	const QString commonPath = id4Root.filePath(QStringLiteral("steamapps/common"));
	const QVector<slopstudio::GameInstallationDetectionCandidate> id4Candidates = slopstudio::detectSteamGameInstallations({id4Dir.path()});
	const QString doom3Root = id4Root.filePath(QStringLiteral("steamapps/common/Doom 3"));
	if (gameKeysAt(id4Candidates, doom3Root) != QStringList {QStringLiteral("doom3")}) {
		return fail("Expected a Doom 3 folder to be offered as Doom 3 only, not as Doom or Prey.");
	}
	const slopstudio::GameInstallationDetectionCandidate* doom3 = candidateAt(id4Candidates, doom3Root);
	if (!doom3 || doom3->profile.engineFamily != slopstudio::GameEngineFamily::IdTech4 || doom3->confidencePercent < 90
		|| QFileInfo(doom3->profile.executablePath).fileName().compare(QStringLiteral("Doom3.exe"), Qt::CaseInsensitive) != 0
		|| doom3->profile.compilerProfileId != QStringLiteral("idtech4-dmap") || doom3->matchedPaths.size() != 1
		|| slopstudio::defaultGameDirectory(doom3->profile) != QStringLiteral("base")) {
		return fail("Expected Doom 3 with its package, executable, dmap profile and base folder.");
	}
	// "Quake 4" contains Quake's hint "quake"; the exact name wins.
	const QString quake4Root = id4Root.filePath(QStringLiteral("steamapps/common/Quake 4"));
	if (gameKeysAt(id4Candidates, quake4Root) != QStringList {QStringLiteral("quake4")}) {
		return fail("Expected a Quake 4 folder to be offered as Quake 4 only, not as Quake.");
	}
	const slopstudio::GameInstallationDetectionCandidate* quake4 = candidateAt(id4Candidates, quake4Root);
	if (!quake4 || quake4->profile.executablePath.isEmpty() || slopstudio::defaultGameDirectory(quake4->profile) != QStringLiteral("q4base")) {
		return fail("Expected Quake 4 with its executable and q4base folder.");
	}
	// Prey shares Doom 3's base folder and package name; its name and
	// executable decide. A folder called Prey without a base folder is the
	// later game on another engine and is not offered.
	if (gameKeysAt(id4Candidates, id4Root.filePath(QStringLiteral("steamapps/common/Prey"))) != QStringList {QStringLiteral("prey")}) {
		return fail("Expected a Prey folder with Doom 3's package name to be offered as Prey only.");
	}
	if (!gameKeysAt(id4Candidates, id4Root.filePath(QStringLiteral("steamapps/common/Prey 2017"))).isEmpty()) {
		return fail("Expected a Prey folder without an idTech4 base folder not to be offered.");
	}
	const QString bfgRoot = id4Root.filePath(QStringLiteral("steamapps/common/DOOM 3 BFG Edition"));
	const slopstudio::GameInstallationDetectionCandidate* bfg = candidateAt(id4Candidates, bfgRoot);
	if (gameKeysAt(id4Candidates, bfgRoot) != QStringList {QStringLiteral("doom3")} || !bfg || !bfg->warnings.join(QLatin1Char('\n')).contains(QStringLiteral("dmap"))) {
		return fail("Expected Doom 3 BFG Edition as Doom 3, with a warning that its own executable has no dmap.");
	}
	// The Dark Mod runs from its "darkmod" folder; the engine's base path, and
	// so the installation root, is the folder that holds it.
	if (gameKeysAt(id4Candidates, commonPath) != QStringList {QStringLiteral("darkmod")}) {
		return fail("Expected The Dark Mod rooted at the folder that holds its darkmod folder.");
	}
	const slopstudio::GameInstallationDetectionCandidate* darkmod = candidateAt(id4Candidates, commonPath);
	if (!darkmod || QFileInfo(darkmod->profile.executablePath).fileName() != QStringLiteral("TheDarkModx64.exe")
		|| slopstudio::defaultGameDirectory(darkmod->profile) != QStringLiteral("darkmod")) {
		return fail("Expected The Dark Mod's executable inside its darkmod folder.");
	}
	// A manual Dark Mod root that is the darkmod folder itself is flagged.
	slopstudio::GameInstallationProfile wrongDarkmodRoot;
	wrongDarkmodRoot.rootPath = id4Root.filePath(QStringLiteral("steamapps/common/darkmod"));
	wrongDarkmodRoot.gameKey = QStringLiteral("darkmod");
	if (!slopstudio::validateGameInstallationProfile(wrongDarkmodRoot).warnings.join(QLatin1Char('\n')).contains(QStringLiteral("darkmod"))) {
		return fail("Expected a warning when an idTech4 root lacks its base game folder.");
	}
	slopstudio::GameInstallationProfile manualDoom3;
	manualDoom3.rootPath = doom3Root;
	manualDoom3.gameKey = QStringLiteral("doom3");
	manualDoom3 = slopstudio::normalizedGameInstallationProfile(manualDoom3);
	const slopstudio::GameInstallationValidation doom3Validation = slopstudio::validateGameInstallationProfile(manualDoom3);
	if (manualDoom3.engineFamily != slopstudio::GameEngineFamily::IdTech4 || manualDoom3.compilerProfileId != QStringLiteral("idtech4-dmap")
		|| !doom3Validation.isUsable() || !doom3Validation.warnings.isEmpty()) {
		return fail("Expected a manual Doom 3 profile to normalise to idTech4 and validate cleanly.");
	}

	// Quake II classic + Steam rerelease/ subfolder + GOG Enhanced + multi-PAK detection.
	QTemporaryDir q2Dir;
	if (!q2Dir.isValid()) {
		return fail("Expected temporary Quake II directory.");
	}
	QDir q2Root(q2Dir.path());
	const auto makeQ2Files = [&q2Root](const QStringList& files) {
		for (const QString& file : files) {
			if (!q2Root.mkpath(QFileInfo(file).path()) || !writeFile(q2Root.filePath(file))) {
				return false;
			}
		}
		return true;
	};
	if (!makeQ2Files({
			QStringLiteral("steamapps/common/Quake 2/quake2.exe"),
			QStringLiteral("steamapps/common/Quake 2/baseq2/pak0.pak"),
			QStringLiteral("steamapps/common/Quake 2/baseq2/pak1.pak"),
			QStringLiteral("steamapps/common/Quake 2/baseq2/pak2.pak"),
			QStringLiteral("steamapps/common/Quake 2/rerelease/quake2ex_steam.exe"),
			QStringLiteral("steamapps/common/Quake 2/rerelease/baseq2/pak0.pak"),
			QStringLiteral("steamapps/common/Quake II RTX/q2rtx.exe"),
			QStringLiteral("steamapps/common/Quake II RTX/baseq2/pak0.pak"),
			QStringLiteral("gog/Quake II Enhanced/quake2ex_gog.exe"),
			QStringLiteral("gog/Quake II Enhanced/baseq2/pak0.pak"),
		})) {
		return fail("Expected Quake II classic, rerelease, RTX and GOG Enhanced fixtures.");
	}
	const QVector<slopstudio::GameInstallationDetectionCandidate> q2Steam = slopstudio::detectSteamGameInstallations({q2Dir.path()});
	const QString q2ClassicRoot = q2Root.filePath(QStringLiteral("steamapps/common/Quake 2"));
	const QString q2RereleaseRoot = q2Root.filePath(QStringLiteral("steamapps/common/Quake 2/rerelease"));
	const QString q2RtxRoot = q2Root.filePath(QStringLiteral("steamapps/common/Quake II RTX"));
	const slopstudio::GameInstallationDetectionCandidate* q2Classic = candidateAt(q2Steam, q2ClassicRoot);
	const slopstudio::GameInstallationDetectionCandidate* q2Rerelease = candidateAt(q2Steam, q2RereleaseRoot);
	const slopstudio::GameInstallationDetectionCandidate* q2Rtx = candidateAt(q2Steam, q2RtxRoot);
	if (!q2Classic || q2Classic->profile.gameKey != QStringLiteral("quake2")
		|| q2Classic->profile.basePackagePaths.size() != 3
		|| QFileInfo(q2Classic->profile.executablePath).fileName().compare(QStringLiteral("quake2.exe"), Qt::CaseInsensitive) != 0) {
		return fail("Expected classic Steam Quake II with pak0/pak1/pak2 and quake2.exe.");
	}
	if (!q2Rerelease || q2Rerelease->profile.gameKey != QStringLiteral("quake2")
		|| q2Rerelease->confidencePercent < 90
		|| q2Rerelease->profile.basePackagePaths.size() != 1
		|| QFileInfo(q2Rerelease->profile.executablePath).fileName().compare(QStringLiteral("quake2ex_steam.exe"), Qt::CaseInsensitive) != 0
		|| !q2Rerelease->profile.displayName.contains(QStringLiteral("Rerelease"))) {
		return fail("Expected Steam Quake II rerelease/ subfolder to be detected with quake2ex_steam.exe and its baseq2/pak0.pak.");
	}
	if (!q2Rtx || QFileInfo(q2Rtx->profile.executablePath).fileName().compare(QStringLiteral("q2rtx.exe"), Qt::CaseInsensitive) != 0
		|| !q2Rtx->warnings.isEmpty()) {
		return fail("Expected Quake II RTX to detect q2rtx.exe without warnings.");
	}
	const QVector<slopstudio::GameInstallationDetectionCandidate> q2Gog = slopstudio::detectGogGameInstallations({q2Root.filePath(QStringLiteral("gog"))});
	const slopstudio::GameInstallationDetectionCandidate* q2GogEnhanced = candidateAt(q2Gog, q2Root.filePath(QStringLiteral("gog/Quake II Enhanced")));
	if (!q2GogEnhanced || q2GogEnhanced->profile.gameKey != QStringLiteral("quake2")
		|| QFileInfo(q2GogEnhanced->profile.executablePath).fileName().compare(QStringLiteral("quake2ex_gog.exe"), Qt::CaseInsensitive) != 0
		|| !q2GogEnhanced->warnings.isEmpty()) {
		return fail("Expected GOG Quake II Enhanced to detect quake2ex_gog.exe without warnings.");
	}

	return EXIT_SUCCESS;
}
