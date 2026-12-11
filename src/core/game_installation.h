#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace slopstudio {

enum class GameEngineFamily {
	Unknown,
	IdTech1,
	IdTech2,
	IdTech3,
	// Doom 3, Quake 4, Prey, The Dark Mod and their source ports: `.map`
	// files with a `Version` header, `.pk4` packages, maps built by the game's
	// own `dmap` command.
	IdTech4,
};

struct GameDefinition {
	QString gameKey;
	QString displayName;
	GameEngineFamily engineFamily = GameEngineFamily::Unknown;
	QStringList expectedBasePackages;
	QString defaultPaletteId;
	QString defaultCompilerProfileId;
	// The folder under the installation root the engine loads the base game
	// from ("id1" for Quake), which is also where a test map goes when no mod
	// folder is named. Empty for games that load maps from WAD files.
	QString baseGameDirectory;
};

struct GameInstallationProfile {
	QString id;
	QString gameKey;
	GameEngineFamily engineFamily = GameEngineFamily::Unknown;
	QString displayName;
	QString rootPath;
	QString executablePath;
	QStringList basePackagePaths;
	QStringList modPackagePaths;
	QString paletteId;
	QString compilerProfileId;
	// Automatically assigned built-in (or custom) level game pack ID. Stored
	// purely in SlopStudio settings — pack files are never placed inside the
	// game installation directory.
	QString gamePackId;
	// Per-installation source port & launch preferences.
	QString sourcePortName;
	QString launchProfileId;
	QString launchExtraArguments;
	QString defaultModId;
	bool readOnly = true;
	bool active = true;
	bool hidden = false;
	bool manual = true;
	QDateTime createdUtc;
	QDateTime updatedUtc;
};

struct GameInstallationValidation {
	bool rootExists = false;
	bool rootIsDirectory = false;
	bool executableExists = false;
	bool executableIsFile = false;
	QStringList warnings;
	QStringList errors;

	[[nodiscard]] bool isUsable() const;
};

struct GameInstallationDetectionCandidate {
	QString sourceId;
	QString sourceName;
	GameInstallationProfile profile;
	int confidencePercent = 0;
	QStringList matchedPaths;
	QStringList warnings;
};

// A read-only mod discovered inside a game installation (sibling mod folder,
// idTech4 fms/ mission, or Doom-family PWAD/PK3 archive).
struct DiscoveredGameMod {
	QString id;
	QString displayName;
	QString directoryName;
	QString absolutePath;
	QStringList packagePaths;
	bool isArchiveFile = false;
	int assetHintCount = 0;
};

QString gameEngineFamilyId(GameEngineFamily family);
QString gameEngineFamilyDisplayName(GameEngineFamily family);
GameEngineFamily gameEngineFamilyFromId(const QString& id);
QStringList gameEngineFamilyIds();

QVector<GameDefinition> knownGameDefinitions();
QStringList knownGameKeys();
GameDefinition gameDefinitionForKey(const QString& gameKey);
// The base game folder of the installation's game; empty when the game key does
// not name one (Doom-family games, custom installations).
QString defaultGameDirectory(const GameInstallationProfile& profile);
// Returns the built-in level game pack ID automatically assigned to `gameKey`
// (or empty for unknown/custom games). Never touches the installation folder.
QString defaultGamePackIdForGameKey(const QString& gameKey);
// Infers a friendly source port name (e.g. "Yamagi Quake II", "Ironwail",
// "GZDoom") from an executable path.
QString inferSourcePortDisplayName(const QString& executablePath);
// Non-destructively scans `profile.rootPath` (and `modPackagePaths`) for
// installed mods available to select in workspaces and level editing.
QVector<DiscoveredGameMod> discoverGameInstallationMods(const GameInstallationProfile& profile);

QString normalizedGameKey(const QString& gameKey);
QString normalizedInstallationPath(const QString& path, const QString& rootPath = QString());
// Finds the file `relativePath` under `rootPath`, matching each component
// without regard to case, so "id1/pak0.pak" finds "Id1/PAK0.PAK" on a
// case-sensitive filesystem. Empty when a component is missing or the last one
// is not a file.
QString findInstallationFile(const QString& rootPath, const QString& relativePath);
QString defaultGameInstallationDisplayName(const QString& rootPath, const QString& gameKey = QString(), const QString& preferredName = QString());
QString stableGameInstallationId(const GameInstallationProfile& profile);
GameInstallationProfile normalizedGameInstallationProfile(const GameInstallationProfile& profile);
GameInstallationValidation validateGameInstallationProfile(const GameInstallationProfile& profile);
bool sameGameInstallationId(const QString& left, const QString& right);
QStringList defaultSteamLibraryRoots();
QStringList defaultGogLibraryRoots();
// Detection reads each candidate folder's listing once per scan, however many
// games and packages are tried against it. `isCancelled`, asked between
// folders, stops the scan early: it then returns what it found so far.
using GameDetectionCancelled = std::function<bool()>;
QVector<GameInstallationDetectionCandidate> detectSteamGameInstallations(const QStringList& additionalRoots = {}, const GameDetectionCancelled& isCancelled = {});
QVector<GameInstallationDetectionCandidate> detectGogGameInstallations(const QStringList& additionalRoots = {}, const GameDetectionCancelled& isCancelled = {});
QVector<GameInstallationDetectionCandidate> detectGameInstallations(const QStringList& additionalSteamRoots = {}, const QStringList& additionalGogRoots = {}, const GameDetectionCancelled& isCancelled = {});

} // namespace slopstudio
