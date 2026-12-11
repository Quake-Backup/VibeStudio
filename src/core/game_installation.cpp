#include "core/game_installation.h"

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>

namespace slopstudio {

namespace {

QString normalizedId(const QString& id)
{
	QString normalized = id.trimmed().toLower();
	normalized.replace('_', '-');
	normalized.replace(' ', '-');
	while (normalized.contains(QStringLiteral("--"))) {
		normalized.replace(QStringLiteral("--"), QStringLiteral("-"));
	}
	return normalized.trimmed();
}

QString normalizedPathForHash(const QString& path)
{
#if defined(Q_OS_WIN)
	return path.toLower();
#else
	return path;
#endif
}

QString shortPathHash(const QString& path)
{
	const QByteArray bytes = normalizedPathForHash(path).toUtf8();
	return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex().left(10));
}

QStringList normalizedPathList(const QStringList& paths, const QString& rootPath)
{
	QStringList result;
	for (const QString& path : paths) {
		const QString normalized = normalizedInstallationPath(path, rootPath);
		if (!normalized.isEmpty() && !result.contains(normalized)) {
			result.push_back(normalized);
		}
	}
	return result;
}

bool pathExistsUnderRoot(const QString& rootPath, const QString& relativePath)
{
	return !findInstallationFile(rootPath, relativePath).isEmpty();
}

struct GameDetectionHint {
	QString gameKey;
	QStringList folderNames;
	QStringList executableNames;
};

QVector<GameDetectionHint> gameDetectionHints()
{
	return {
		{
			QStringLiteral("doom"),
			{
				QStringLiteral("Doom"),
				QStringLiteral("Doom 2"),
				QStringLiteral("Ultimate Doom"),
				QStringLiteral("Final Doom"),
				QStringLiteral("DOOM"),
			},
			{
				QStringLiteral("doom.exe"),
				QStringLiteral("doom2.exe"),
				QStringLiteral("chocolate-doom.exe"),
				QStringLiteral("gzdoom.exe"),
				QStringLiteral("doom"),
				QStringLiteral("chocolate-doom"),
				QStringLiteral("gzdoom"),
			},
		},
		{
			QStringLiteral("heretic-hexen"),
			{
				QStringLiteral("Heretic"),
				QStringLiteral("Hexen"),
				QStringLiteral("Heretic Shadow of the Serpent Riders"),
				QStringLiteral("Hexen Beyond Heretic"),
			},
			{
				QStringLiteral("heretic.exe"),
				QStringLiteral("hexen.exe"),
				QStringLiteral("chocolate-heretic.exe"),
				QStringLiteral("chocolate-hexen.exe"),
				QStringLiteral("heretic"),
				QStringLiteral("hexen"),
			},
		},
		{
			QStringLiteral("quake"),
			{
				QStringLiteral("Quake"),
				QStringLiteral("Quake Enhanced"),
				QStringLiteral("Quake Mission Pack 1"),
				QStringLiteral("Quake Mission Pack 2"),
			},
			{
				QStringLiteral("quake.exe"),
				QStringLiteral("winquake.exe"),
				QStringLiteral("glquake.exe"),
				QStringLiteral("ironwail.exe"),
				QStringLiteral("quakespasm.exe"),
				QStringLiteral("quake_x64_steam.exe"),
				QStringLiteral("quake_x64_gog.exe"),
				QStringLiteral("quake_x64_egs.exe"),
				QStringLiteral("quake_x64.exe"),
				QStringLiteral("quake"),
				QStringLiteral("ironwail"),
				QStringLiteral("quakespasm"),
			},
		},
		{
			QStringLiteral("quake2"),
			{
				QStringLiteral("Quake 2"),
				QStringLiteral("Quake II"),
				QStringLiteral("Quake II Enhanced"),
				QStringLiteral("Quake II RTX"),
				QStringLiteral("quake2"),
			},
			{
				QStringLiteral("quake2.exe"),
				QStringLiteral("q2pro.exe"),
				QStringLiteral("yquake2.exe"),
				QStringLiteral("quake2ex_steam.exe"),
				QStringLiteral("quake2ex_gog.exe"),
				QStringLiteral("quake2ex_egs.exe"),
				QStringLiteral("quake2ex.exe"),
				QStringLiteral("q2rtx.exe"),
				QStringLiteral("quake2"),
				QStringLiteral("q2pro"),
				QStringLiteral("yquake2"),
				QStringLiteral("q2rtx"),
			},
		},
		{
			QStringLiteral("quake3"),
			{
				QStringLiteral("Quake 3"),
				QStringLiteral("Quake 3 Arena"),
				QStringLiteral("Quake III Arena"),
				QStringLiteral("Quake III"),
				QStringLiteral("quake3"),
			},
			{
				QStringLiteral("quake3.exe"),
				QStringLiteral("quake3e.exe"),
				QStringLiteral("ioquake3.exe"),
				QStringLiteral("quake3"),
				QStringLiteral("quake3e"),
				QStringLiteral("ioquake3"),
			},
		},
		// idTech4 games. Store folder names as Steam and GOG install them; the
		// executables are the games' own and the source ports that keep the
		// engine's dmap command (dhewm3, RBDOOM-3-BFG). The original Doom 3 BFG
		// Edition executable is listed last for its folder: it runs the game but
		// has no dmap.
		{
			QStringLiteral("doom3"),
			{
				QStringLiteral("Doom 3"),
				QStringLiteral("DOOM 3"),
				QStringLiteral("Doom3"),
				QStringLiteral("Doom 3 BFG Edition"),
				QStringLiteral("DOOM 3 BFG Edition"),
				QStringLiteral("Doom 3 BFG"),
				QStringLiteral("dhewm3"),
				QStringLiteral("RBDOOM-3-BFG"),
			},
			{
				QStringLiteral("doom3.exe"),
				QStringLiteral("Doom3.exe"),
				QStringLiteral("dhewm3.exe"),
				QStringLiteral("RBDoom3BFG.exe"),
				QStringLiteral("DOOM3BFG.exe"),
				QStringLiteral("doom.x86"),
				QStringLiteral("doom.x86_64"),
				QStringLiteral("doom3"),
				QStringLiteral("dhewm3"),
				QStringLiteral("RBDoom3BFG"),
			},
		},
		{
			QStringLiteral("quake4"),
			{
				QStringLiteral("Quake 4"),
				QStringLiteral("QUAKE 4"),
				QStringLiteral("Quake4"),
			},
			{
				QStringLiteral("Quake4.exe"),
				QStringLiteral("quake4.exe"),
				QStringLiteral("quake4.x86"),
				QStringLiteral("quake4-smp.x86"),
				QStringLiteral("quake4"),
			},
		},
		{
			QStringLiteral("prey"),
			{
				QStringLiteral("Prey"),
				QStringLiteral("Prey 2006"),
			},
			{
				QStringLiteral("prey.exe"),
				QStringLiteral("Prey.exe"),
				QStringLiteral("prey.x86"),
				QStringLiteral("prey"),
			},
		},
		{
			QStringLiteral("darkmod"),
			{
				QStringLiteral("The Dark Mod"),
				QStringLiteral("TheDarkMod"),
				QStringLiteral("darkmod"),
			},
			{
				QStringLiteral("TheDarkModx64.exe"),
				QStringLiteral("TheDarkMod.exe"),
				QStringLiteral("thedarkmod.x64"),
				QStringLiteral("thedarkmod.x86"),
			},
		},
		{
			QStringLiteral("strife"),
			{
				QStringLiteral("Strife"),
				QStringLiteral("Strife Veteran Edition"),
				QStringLiteral("The Original Strife Veteran Edition"),
			},
			{
				QStringLiteral("strife-ve.exe"),
				QStringLiteral("chocolate-strife.exe"),
				QStringLiteral("strife-ve"),
				QStringLiteral("chocolate-strife"),
			},
		},
		{
			QStringLiteral("hexen2"),
			{
				QStringLiteral("Hexen 2"),
				QStringLiteral("Hexen II"),
				QStringLiteral("Hexen2"),
			},
			{
				QStringLiteral("h2.exe"),
				QStringLiteral("glh2.exe"),
				QStringLiteral("uhexen2.exe"),
				QStringLiteral("glhexen2"),
				QStringLiteral("hexen2"),
			},
		},
		{
			QStringLiteral("halflife"),
			{
				QStringLiteral("Half-Life"),
				QStringLiteral("HalfLife"),
			},
			{
				QStringLiteral("hl.exe"),
				QStringLiteral("xash3d.exe"),
				QStringLiteral("hl_linux"),
				QStringLiteral("xash3d"),
			},
		},
		{
			QStringLiteral("heretic2"),
			{
				QStringLiteral("Heretic 2"),
				QStringLiteral("Heretic II"),
				QStringLiteral("Heretic2"),
			},
			{
				QStringLiteral("heretic2.exe"),
				QStringLiteral("heretic2"),
			},
		},
		{
			QStringLiteral("sin"),
			{
				QStringLiteral("SiN"),
				QStringLiteral("SiN Gold"),
			},
			{
				QStringLiteral("sin.exe"),
				QStringLiteral("sin"),
			},
		},
		{
			QStringLiteral("kingpin"),
			{
				QStringLiteral("Kingpin"),
				QStringLiteral("Kingpin Life of Crime"),
			},
			{
				QStringLiteral("kingpin.exe"),
				QStringLiteral("kingpin"),
			},
		},
		{
			QStringLiteral("daikatana"),
			{
				QStringLiteral("Daikatana"),
			},
			{
				QStringLiteral("daikatana.exe"),
				QStringLiteral("daikatana"),
			},
		},
		{
			QStringLiteral("sof"),
			{
				QStringLiteral("Soldier of Fortune"),
				QStringLiteral("Soldier of Fortune Platinum"),
			},
			{
				QStringLiteral("SoF.exe"),
				QStringLiteral("sof.exe"),
				QStringLiteral("sof"),
			},
		},
		{
			QStringLiteral("rtcw"),
			{
				QStringLiteral("Return to Castle Wolfenstein"),
				QStringLiteral("RTCW"),
			},
			{
				QStringLiteral("WolfSP.exe"),
				QStringLiteral("WolfMP.exe"),
				QStringLiteral("iowolfsp.exe"),
				QStringLiteral("iowolfsp"),
			},
		},
		{
			QStringLiteral("wolfet"),
			{
				QStringLiteral("Wolfenstein Enemy Territory"),
				QStringLiteral("Wolfenstein - Enemy Territory"),
				QStringLiteral("ETLegacy"),
			},
			{
				QStringLiteral("ET.exe"),
				QStringLiteral("etl.exe"),
				QStringLiteral("et.x86"),
				QStringLiteral("etl"),
			},
		},
		{
			QStringLiteral("jk2"),
			{
				QStringLiteral("Jedi Outcast"),
				QStringLiteral("Star Wars Jedi Knight II Jedi Outcast"),
			},
			{
				QStringLiteral("jk2sp.exe"),
				QStringLiteral("jk2mp.exe"),
				QStringLiteral("openjk2_sp.exe"),
				QStringLiteral("openjk2_sp"),
			},
		},
		{
			QStringLiteral("ja"),
			{
				QStringLiteral("Jedi Academy"),
				QStringLiteral("Star Wars Jedi Knight Jedi Academy"),
			},
			{
				QStringLiteral("jasp.exe"),
				QStringLiteral("jamp.exe"),
				QStringLiteral("openjk_sp.exe"),
				QStringLiteral("openjk_sp"),
			},
		},
		{
			QStringLiteral("stvef"),
			{
				QStringLiteral("Star Trek Voyager Elite Force"),
				QStringLiteral("Elite Force"),
			},
			{
				QStringLiteral("stvoy.exe"),
				QStringLiteral("stvoyHM.exe"),
				QStringLiteral("stvoy"),
			},
		},
		{
			QStringLiteral("sof2"),
			{
				QStringLiteral("Soldier of Fortune II"),
				QStringLiteral("Soldier of Fortune 2"),
				QStringLiteral("Soldier of Fortune II Double Helix"),
			},
			{
				QStringLiteral("SoF2.exe"),
				QStringLiteral("SoF2MP.exe"),
				QStringLiteral("sof2"),
			},
		},
		{
			QStringLiteral("mohaa"),
			{
				QStringLiteral("Medal of Honor Allied Assault"),
				QStringLiteral("MOHAA"),
			},
			{
				QStringLiteral("MOHAA.exe"),
				QStringLiteral("openmohaa.exe"),
				QStringLiteral("openmohaa"),
			},
		},
		{
			QStringLiteral("openarena"),
			{
				QStringLiteral("OpenArena"),
				QStringLiteral("openarena"),
			},
			{
				QStringLiteral("openarena.exe"),
				QStringLiteral("openarena.x86_64"),
				QStringLiteral("openarena"),
			},
		},
		{
			QStringLiteral("xonotic"),
			{
				QStringLiteral("Xonotic"),
				QStringLiteral("Nexuiz"),
			},
			{
				QStringLiteral("xonotic.exe"),
				QStringLiteral("xonotic-sdl.exe"),
				QStringLiteral("xonotic-linux64-sdl"),
				QStringLiteral("xonotic-sdl"),
			},
		},
		{
			QStringLiteral("etqw"),
			{
				QStringLiteral("Enemy Territory Quake Wars"),
				QStringLiteral("ETQW"),
			},
			{
				QStringLiteral("etqw.exe"),
				QStringLiteral("etqw.x86"),
				QStringLiteral("etqw"),
			},
		},
		{
			QStringLiteral("doom64"),
			{
				QStringLiteral("DOOM 64"),
				QStringLiteral("Doom 64"),
			},
			{
				QStringLiteral("DOOM64_x64.exe"),
				QStringLiteral("doom64ex.exe"),
				QStringLiteral("doom64ex-plus.exe"),
			},
		},
		{
			QStringLiteral("cod1"),
			{
				QStringLiteral("Call of Duty"),
			},
			{
				QStringLiteral("CoDSP.exe"),
				QStringLiteral("CoDMP.exe"),
			},
		},
		{
			QStringLiteral("ef2"),
			{
				QStringLiteral("Star Trek Elite Force II"),
				QStringLiteral("Elite Force II"),
			},
			{
				QStringLiteral("EF2.exe"),
			},
		},
		{
			QStringLiteral("alice"),
			{
				QStringLiteral("American McGee's Alice"),
				QStringLiteral("Alice"),
			},
			{
				QStringLiteral("alice.exe"),
			},
		},
		{
			QStringLiteral("fakk2"),
			{
				QStringLiteral("Heavy Metal FAKK 2"),
				QStringLiteral("FAKK2"),
			},
			{
				QStringLiteral("fakk2.exe"),
			},
		},
		{
			QStringLiteral("tremulous"),
			{
				QStringLiteral("Tremulous"),
				QStringLiteral("Unvanquished"),
			},
			{
				QStringLiteral("tremulous.exe"),
				QStringLiteral("daemon.exe"),
				QStringLiteral("tremulous"),
			},
		},
		{
			QStringLiteral("wolf2009"),
			{
				QStringLiteral("Wolfenstein"),
				QStringLiteral("Wolfenstein 2009"),
			},
			{
				QStringLiteral("Wolf2.exe"),
			},
		},
	};
}

QStringList uniqueNormalizedPaths(const QStringList& paths)
{
	QStringList result;
	for (const QString& path : paths) {
		const QString normalized = normalizedInstallationPath(path);
		if (!normalized.isEmpty() && !result.contains(normalized)) {
			result.push_back(normalized);
		}
	}
	return result;
}

// The entries of each folder a detection scan has read: a candidate folder is
// tried against every game's hints and packages, and was listed again for
// each of them, which on a large library or a slow disk held the scan for
// seconds.
class DirectoryListings final {
public:
	// The folder's folders and files, hidden ones too, in QDir's default
	// order (by name, ignoring case).
	QFileInfoList entries(const QString& path)
	{
		auto found = m_entries.constFind(path);
		if (found == m_entries.cend()) {
			found = m_entries.insert(path, QDir(path).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden));
		}
		return found.value();
	}

private:
	QHash<QString, QFileInfoList> m_entries;
};

// QDir(path).entryInfoList(filters), from the scan's listings when there are
// any. Understands the filters detection uses: Dirs, Files, Hidden,
// NoSymLinks and NoDotAndDotDot.
QFileInfoList listedEntries(const QString& path, QDir::Filters filters, DirectoryListings* listings, const QStringList& nameFilters = {})
{
	if (!listings) {
		return nameFilters.isEmpty() ? QDir(path).entryInfoList(filters) : QDir(path).entryInfoList(nameFilters, filters);
	}
	QFileInfoList result;
	for (const QFileInfo& entry : listings->entries(path)) {
		const bool wanted = ((filters & QDir::Dirs) && entry.isDir()) || ((filters & QDir::Files) && entry.isFile());
		if (!wanted || (!(filters & QDir::Hidden) && entry.isHidden()) || ((filters & QDir::NoSymLinks) && entry.isSymLink())) {
			continue;
		}
		if (!nameFilters.isEmpty() && !QDir::match(nameFilters, entry.fileName())) {
			continue;
		}
		result.push_back(entry);
	}
	return result;
}

QString findInstallationFileIn(const QString& rootPath, const QString& relativePath, DirectoryListings* listings)
{
	QString current = QDir::cleanPath(rootPath);
	const QStringList parts = QDir::cleanPath(relativePath).split(QLatin1Char('/'), Qt::SkipEmptyParts);
	if (current.isEmpty() || parts.isEmpty()) {
		return {};
	}
	for (qsizetype i = 0; i < parts.size(); ++i) {
		const QString& part = parts[i];
		const bool last = i == parts.size() - 1;
		const QString direct = QDir(current).filePath(part);
		const QFileInfo directInfo(direct);
		if (directInfo.exists() && (last ? directInfo.isFile() : directInfo.isDir())) {
			current = direct;
			continue;
		}
		const QDir::Filters filters = (last ? QDir::Files : QDir::Dirs) | QDir::NoDotAndDotDot | QDir::Hidden;
		QString found;
		for (const QFileInfo& child : listedEntries(current, filters, listings)) {
			if (child.fileName().compare(part, Qt::CaseInsensitive) == 0) {
				found = child.absoluteFilePath();
				break;
			}
		}
		if (found.isEmpty()) {
			return {};
		}
		current = found;
	}
	return QFileInfo(current).absoluteFilePath();
}

QStringList existingChildPaths(const QString& rootPath, const QStringList& relativePaths, DirectoryListings* listings = nullptr)
{
	QStringList paths;
	for (const QString& relativePath : relativePaths) {
		// The definitions name packages in lower case ("id1/pak0.pak"); an
		// install copied from DOS media keeps "ID1/PAK0.PAK", which a plain
		// existence test misses on a case-sensitive filesystem.
		const QString absolutePath = findInstallationFileIn(rootPath, relativePath, listings);
		if (!absolutePath.isEmpty()) {
			paths.push_back(absolutePath);
		}
	}
	return paths;
}

QString findExecutablePath(const QString& rootPath, const QStringList& executableNames, DirectoryListings* listings = nullptr)
{
	const QDir root(rootPath);
	for (const QString& executableName : executableNames) {
		const QString directPath = QDir::cleanPath(root.filePath(executableName));
		const QFileInfo directInfo(directPath);
		if (directInfo.exists() && directInfo.isFile()) {
			return directInfo.absoluteFilePath();
		}
	}

	// Game and source-port executables sit at the installation root or a
	// folder or two below it (bin/x64, rerelease). Search those levels only,
	// shallowest first: a folder that merely shares a name hint, such as a
	// modern multi-gigabyte install in the same Steam library, must not be
	// walked file by file while the scan runs.
	constexpr int ExecutableSearchDepth = 2;
	QStringList folders {root.absolutePath()};
	for (int depth = 0; depth <= ExecutableSearchDepth && !folders.isEmpty(); ++depth) {
		QStringList children;
		for (const QString& folder : folders) {
			const QFileInfoList matches = listedEntries(folder, QDir::Files, listings, executableNames);
			if (!matches.isEmpty()) {
				return matches.front().absoluteFilePath();
			}
			if (depth < ExecutableSearchDepth) {
				for (const QFileInfo& child : listedEntries(folder, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, listings)) {
					children.push_back(child.absoluteFilePath());
				}
			}
		}
		folders = children;
	}
	return {};
}

// How well a folder name fits a game's hints: 0 for no fit, more for a closer
// one. A name that is a hint beats a name that only contains one, and a longer
// contained hint beats a shorter one, so "Quake III Arena", which also contains
// "quake" and "quake-ii", reads as Quake III. The test runs one way only: a
// hint that merely contains the folder name is no fit, or a folder called
// "Quake" would be Quake II and Quake III as well.
int folderNameMatchStrength(const QString& folderName, const GameDetectionHint& hint)
{
	constexpr int ExactMatch = 1 << 20;
	const QString normalizedFolder = normalizedId(folderName);
	if (normalizedFolder.isEmpty()) {
		return 0;
	}
	if (normalizedFolder == normalizedId(hint.gameKey)) {
		return ExactMatch;
	}
	int strength = 0;
	for (const QString& name : hint.folderNames) {
		const QString normalizedName = normalizedId(name);
		if (normalizedFolder == normalizedName) {
			return ExactMatch;
		}
		if (normalizedFolder.contains(normalizedName)) {
			strength = std::max(strength, static_cast<int>(normalizedName.size()));
		}
	}
	return strength;
}

// The child folder `name` of `rootPath`, matched without regard to case as
// findInstallationFile matches files; empty when there is none.
QString existingChildDirectory(const QString& rootPath, const QString& name, DirectoryListings* listings = nullptr)
{
	if (rootPath.isEmpty() || name.isEmpty()) {
		return {};
	}
	const QDir root(rootPath);
	const QFileInfo direct(root.filePath(name));
	if (direct.isDir()) {
		return direct.absoluteFilePath();
	}
	for (const QFileInfo& child : listedEntries(rootPath, QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, listings)) {
		if (child.fileName().compare(name, Qt::CaseInsensitive) == 0) {
			return child.absoluteFilePath();
		}
	}
	return {};
}

QVector<GameInstallationDetectionCandidate> candidatesForDirectory(const QString& rootPath, const QString& sourceId, const QString& sourceName, DirectoryListings* listings)
{
	QVector<GameInstallationDetectionCandidate> candidates;
	const QFileInfo rootInfo(rootPath);
	if (!rootInfo.exists() || !rootInfo.isDir()) {
		return candidates;
	}

	struct HintMatch {
		GameDetectionHint hint;
		GameDefinition definition;
		QString rootPath;
		int nameStrength = 0;
		QStringList packages;
		QString executablePath;
		bool executableSearched = false;
	};
	QVector<HintMatch> matches;
	for (const GameDetectionHint& hint : gameDetectionHints()) {
		HintMatch match;
		match.hint = hint;
		match.definition = gameDefinitionForKey(hint.gameKey);
		match.rootPath = rootInfo.absoluteFilePath();
		match.nameStrength = folderNameMatchStrength(rootInfo.fileName(), hint);
		if (match.definition.engineFamily == GameEngineFamily::IdTech4) {
			// An idTech4 game is offered only when its base game folder (base,
			// q4base, darkmod) is there and the folder name, a stock package or
			// the game's own executable also points at it: "Prey" alone also
			// names a later game on another engine, and Doom 3 and Prey share
			// the name of their base folder.
			const QString baseFolder = match.definition.baseGameDirectory;
			// The Dark Mod runs from inside its game folder, "darkmod", whose
			// parent is the engine's base path.
			if (rootInfo.fileName().compare(baseFolder, Qt::CaseInsensitive) == 0 && !existingChildDirectory(rootInfo.absolutePath(), baseFolder, listings).isEmpty()
				&& existingChildDirectory(match.rootPath, baseFolder, listings).isEmpty()) {
				match.rootPath = QDir::cleanPath(rootInfo.absolutePath());
			}
			if (existingChildDirectory(match.rootPath, baseFolder, listings).isEmpty()) {
				continue;
			}
			match.packages = existingChildPaths(match.rootPath, match.definition.expectedBasePackages, listings);
			match.executablePath = findExecutablePath(match.rootPath, hint.executableNames, listings);
			match.executableSearched = true;
			if (match.nameStrength == 0 && match.packages.isEmpty() && match.executablePath.isEmpty()) {
				continue;
			}
		} else {
			match.packages = existingChildPaths(match.rootPath, match.definition.expectedBasePackages, listings);
			if (match.nameStrength == 0 && match.packages.isEmpty()) {
				continue;
			}
		}
		matches.push_back(match);
	}

	// Within idTech4, a folder whose name or executable names one game is not
	// offered as the others merely because their stock package names are there
	// too (Doom 3 and Prey both ship base/pak000.pk4).
	const auto namedIdTech4 = [](const HintMatch& match) {
		return match.definition.engineFamily == GameEngineFamily::IdTech4 && (match.nameStrength > 0 || !match.executablePath.isEmpty());
	};
	if (std::any_of(matches.cbegin(), matches.cend(), namedIdTech4)) {
		matches.erase(std::remove_if(matches.begin(), matches.end(), [&namedIdTech4](const HintMatch& match) {
			return match.definition.engineFamily == GameEngineFamily::IdTech4 && !namedIdTech4(match);
		}), matches.end());
	}

	bool anyPackages = false;
	int strongestNameOnly = 0;
	for (const HintMatch& match : std::as_const(matches)) {
		if (match.packages.isEmpty()) {
			strongestNameOnly = std::max(strongestNameOnly, match.nameStrength);
		} else {
			anyPackages = true;
		}
	}

	for (const HintMatch& match : matches) {
		// A folder name alone is a guess. Once another game's packages are in
		// the folder the guess is wrong, and among guesses only the closest
		// name stands: one folder must not be offered as several games.
		if (match.packages.isEmpty() && (anyPackages || match.nameStrength < strongestNameOnly)) {
			continue;
		}
		const GameDetectionHint& hint = match.hint;
		const GameDefinition& definition = match.definition;
		const bool folderMatch = match.nameStrength > 0;
		const QStringList& packages = match.packages;

		GameInstallationProfile profile;
		profile.rootPath = match.rootPath;
		profile.gameKey = definition.gameKey;
		profile.engineFamily = definition.engineFamily;
		profile.displayName = QStringLiteral("%1 (%2)").arg(defaultGameInstallationDisplayName(profile.rootPath, profile.gameKey), sourceName);
		profile.executablePath = match.executableSearched ? match.executablePath : findExecutablePath(profile.rootPath, hint.executableNames, listings);
		profile.basePackagePaths = packages;
		profile.readOnly = true;
		profile.manual = false;
		profile = normalizedGameInstallationProfile(profile);

		GameInstallationDetectionCandidate candidate;
		candidate.sourceId = sourceId;
		candidate.sourceName = sourceName;
		candidate.profile = profile;
		const bool idTech4 = definition.engineFamily == GameEngineFamily::IdTech4;
		candidate.confidencePercent = !packages.isEmpty() ? (folderMatch ? 96 : 84) : (idTech4 && folderMatch && !profile.executablePath.isEmpty() ? 84 : 62);
		candidate.matchedPaths = packages;
		if (packages.isEmpty() && !definition.expectedBasePackages.isEmpty()) {
			candidate.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Folder name matched, but no expected base package was found.");
		} else if (packages.isEmpty()) {
			candidate.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Matched by the folder name, the base game folder and the executable; this game's stock packages are not checked.");
		}
		if (profile.executablePath.isEmpty()) {
			candidate.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Executable was not found in the detected folder.");
		} else if (idTech4 && QFileInfo(profile.executablePath).fileName().compare(QStringLiteral("DOOM3BFG.exe"), Qt::CaseInsensitive) == 0) {
			candidate.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Doom 3 BFG Edition's own executable has no dmap command, and SlopStudio does not read its .resources archives. Choose RBDOOM-3-BFG or another port that keeps dmap to compile maps.");
		}
		candidates.push_back(candidate);
	}

	// Steam ships the 2021 Quake and 2023 Quake II re-releases inside a
	// `rerelease/` subfolder beside the classic installation, with their own
	// base packages (such as `rerelease/baseq2/pak0.pak`) and executables.
	if (rootInfo.fileName().compare(QStringLiteral("rerelease"), Qt::CaseInsensitive) != 0) {
		const QString rereleaseDir = existingChildDirectory(rootInfo.absoluteFilePath(), QStringLiteral("rerelease"), listings);
		if (!rereleaseDir.isEmpty()) {
			const QVector<GameInstallationDetectionCandidate> subCandidates = candidatesForDirectory(rereleaseDir, sourceId, sourceName, listings);
			for (GameInstallationDetectionCandidate sub : subCandidates) {
				if (sub.matchedPaths.isEmpty()) {
					continue;
				}
				const QString parentBaseName = defaultGameInstallationDisplayName(rootInfo.absoluteFilePath(), sub.profile.gameKey);
				sub.profile.displayName = QStringLiteral("%1 (%2) (%3)").arg(
					parentBaseName,
					QCoreApplication::translate("SlopStudioGameInstallation", "Rerelease"),
					sourceName);
				const bool parentMatched = std::any_of(matches.cbegin(), matches.cend(), [&sub](const HintMatch& match) {
					return match.definition.gameKey == sub.profile.gameKey && match.nameStrength > 0;
				});
				if (parentMatched) {
					sub.confidencePercent = std::max(sub.confidencePercent, 96);
				}
				candidates.push_back(std::move(sub));
			}
		}
	}

	return candidates;
}

QVector<GameInstallationDetectionCandidate> deduplicateCandidates(QVector<GameInstallationDetectionCandidate> candidates)
{
	QVector<GameInstallationDetectionCandidate> deduplicated;
	for (const GameInstallationDetectionCandidate& candidate : candidates) {
		auto existing = std::find_if(deduplicated.begin(), deduplicated.end(), [&candidate](const GameInstallationDetectionCandidate& item) {
			return sameGameInstallationId(item.profile.id, candidate.profile.id);
		});
		if (existing == deduplicated.end()) {
			deduplicated.push_back(candidate);
		} else if (candidate.confidencePercent > existing->confidencePercent) {
			*existing = candidate;
		}
	}
	std::sort(deduplicated.begin(), deduplicated.end(), [](const GameInstallationDetectionCandidate& left, const GameInstallationDetectionCandidate& right) {
		if (left.confidencePercent == right.confidencePercent) {
			return left.profile.displayName < right.profile.displayName;
		}
		return left.confidencePercent > right.confidencePercent;
	});
	return deduplicated;
}

QStringList oneLevelCandidateDirectories(const QStringList& roots)
{
	QStringList directories;
	for (const QString& rootPath : uniqueNormalizedPaths(roots)) {
		const QFileInfo rootInfo(rootPath);
		if (!rootInfo.exists() || !rootInfo.isDir()) {
			continue;
		}
		if (!directories.contains(rootInfo.absoluteFilePath())) {
			directories.push_back(rootInfo.absoluteFilePath());
		}
		const QFileInfoList children = QDir(rootInfo.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
		for (const QFileInfo& child : children) {
			const QString childPath = child.absoluteFilePath();
			if (!directories.contains(childPath)) {
				directories.push_back(childPath);
			}
		}
	}
	return directories;
}

QStringList steamCommonRootsFromRoot(const QString& rootPath)
{
	QStringList roots;
	const QFileInfo info(rootPath);
	if (!info.exists() || !info.isDir()) {
		return roots;
	}

	const QDir root(info.absoluteFilePath());
	if (info.fileName().compare(QStringLiteral("common"), Qt::CaseInsensitive) == 0) {
		roots.push_back(info.absoluteFilePath());
	}
	if (info.fileName().compare(QStringLiteral("steamapps"), Qt::CaseInsensitive) == 0) {
		roots.push_back(root.filePath(QStringLiteral("common")));
	}
	if (QFileInfo::exists(root.filePath(QStringLiteral("steamapps")))) {
		roots.push_back(root.filePath(QStringLiteral("steamapps/common")));
	}

	const QString libraryFoldersPath = info.fileName().compare(QStringLiteral("steamapps"), Qt::CaseInsensitive) == 0
		? root.filePath(QStringLiteral("libraryfolders.vdf"))
		: root.filePath(QStringLiteral("steamapps/libraryfolders.vdf"));
	QFile file(libraryFoldersPath);
	if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		const QString content = QString::fromUtf8(file.readAll());
		const QRegularExpression pathPattern(QStringLiteral("\"path\"\\s+\"([^\"]+)\""));
		QRegularExpressionMatchIterator matches = pathPattern.globalMatch(content);
		while (matches.hasNext()) {
			const QRegularExpressionMatch match = matches.next();
			const QString libraryPath = match.captured(1).replace(QStringLiteral("\\\\"), QStringLiteral("/"));
			if (!libraryPath.trimmed().isEmpty()) {
				roots.push_back(QDir(libraryPath).filePath(QStringLiteral("steamapps/common")));
			}
		}
	}

	return uniqueNormalizedPaths(roots);
}

} // namespace

bool GameInstallationValidation::isUsable() const
{
	return errors.isEmpty() && rootExists && rootIsDirectory;
}

QString gameEngineFamilyId(GameEngineFamily family)
{
	switch (family) {
	case GameEngineFamily::IdTech1:
		return QStringLiteral("idtech1");
	case GameEngineFamily::IdTech2:
		return QStringLiteral("idtech2");
	case GameEngineFamily::IdTech3:
		return QStringLiteral("idtech3");
	case GameEngineFamily::IdTech4:
		return QStringLiteral("idtech4");
	case GameEngineFamily::Unknown:
		break;
	}
	return QStringLiteral("unknown");
}

QString gameEngineFamilyDisplayName(GameEngineFamily family)
{
	switch (family) {
	case GameEngineFamily::IdTech1:
		return QCoreApplication::translate("SlopStudioGameInstallation", "idTech1 / Doom-family");
	case GameEngineFamily::IdTech2:
		return QCoreApplication::translate("SlopStudioGameInstallation", "idTech2 / Quake-family");
	case GameEngineFamily::IdTech3:
		return QCoreApplication::translate("SlopStudioGameInstallation", "idTech3 / Quake III-family");
	case GameEngineFamily::IdTech4:
		return QCoreApplication::translate("SlopStudioGameInstallation", "idTech4 / Doom 3-family");
	case GameEngineFamily::Unknown:
		break;
	}
	return QCoreApplication::translate("SlopStudioGameInstallation", "Unknown");
}

GameEngineFamily gameEngineFamilyFromId(const QString& id)
{
	const QString normalized = normalizedId(id);
	if (normalized == QStringLiteral("idtech1") || normalized == QStringLiteral("doom") || normalized == QStringLiteral("doom2")
		|| normalized == QStringLiteral("heretic") || normalized == QStringLiteral("hexen") || normalized == QStringLiteral("heretic-hexen")
		|| normalized == QStringLiteral("strife") || normalized == QStringLiteral("chex-quest") || normalized == QStringLiteral("doom-udmf")
		|| normalized == QStringLiteral("doom64")) {
		return GameEngineFamily::IdTech1;
	}
	if (normalized == QStringLiteral("idtech2") || normalized == QStringLiteral("quake") || normalized == QStringLiteral("quake2")
		|| normalized == QStringLiteral("hexen2") || normalized == QStringLiteral("halflife") || normalized == QStringLiteral("heretic2")
		|| normalized == QStringLiteral("sin") || normalized == QStringLiteral("kingpin") || normalized == QStringLiteral("daikatana")
		|| normalized == QStringLiteral("sof")) {
		return GameEngineFamily::IdTech2;
	}
	if (normalized == QStringLiteral("idtech3") || normalized == QStringLiteral("quake3") || normalized == QStringLiteral("rtcw")
		|| normalized == QStringLiteral("wolfet") || normalized == QStringLiteral("jk2") || normalized == QStringLiteral("ja")
		|| normalized == QStringLiteral("stvef") || normalized == QStringLiteral("sof2") || normalized == QStringLiteral("mohaa")
		|| normalized == QStringLiteral("openarena") || normalized == QStringLiteral("xonotic") || normalized == QStringLiteral("cod1")
		|| normalized == QStringLiteral("ef2") || normalized == QStringLiteral("alice") || normalized == QStringLiteral("fakk2")
		|| normalized == QStringLiteral("tremulous")) {
		return GameEngineFamily::IdTech3;
	}
	if (normalized == QStringLiteral("idtech4") || normalized == QStringLiteral("doom3") || normalized == QStringLiteral("quake4")
		|| normalized == QStringLiteral("prey") || normalized == QStringLiteral("darkmod") || normalized == QStringLiteral("etqw")
		|| normalized == QStringLiteral("wolf2009")) {
		return GameEngineFamily::IdTech4;
	}
	return GameEngineFamily::Unknown;
}

QStringList gameEngineFamilyIds()
{
	return {
		gameEngineFamilyId(GameEngineFamily::Unknown),
		gameEngineFamilyId(GameEngineFamily::IdTech1),
		gameEngineFamilyId(GameEngineFamily::IdTech2),
		gameEngineFamilyId(GameEngineFamily::IdTech3),
		gameEngineFamilyId(GameEngineFamily::IdTech4),
	};
}

QVector<GameDefinition> knownGameDefinitions()
{
	// The profile-driven shape mirrors PakFu's durable game/install model while
	// keeping SlopStudio-owned defaults and Qt-native validation.
	return {
		{
			QStringLiteral("custom"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Custom / Unknown"),
			GameEngineFamily::Unknown,
			{},
			{},
			{},
			{},
		},
		{
			QStringLiteral("doom"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Doom-family"),
			GameEngineFamily::IdTech1,
			{
				QStringLiteral("doom.wad"),
				QStringLiteral("doom2.wad"),
				QStringLiteral("plutonia.wad"),
				QStringLiteral("tnt.wad"),
			},
			QStringLiteral("doom"),
			QStringLiteral("zdbsp"),
			{},
		},
		{
			QStringLiteral("heretic-hexen"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Heretic / Hexen-family"),
			GameEngineFamily::IdTech1,
			{
				QStringLiteral("heretic.wad"),
				QStringLiteral("hexen.wad"),
			},
			QStringLiteral("doom"),
			QStringLiteral("zdbsp"),
			{},
		},
		{
			QStringLiteral("quake"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Quake"),
			GameEngineFamily::IdTech2,
			{
				QStringLiteral("id1/pak0.pak"),
				QStringLiteral("id1/pak1.pak"),
			},
			QStringLiteral("quake"),
			QStringLiteral("slopmap2"),
			QStringLiteral("id1"),
		},
		{
			QStringLiteral("quake2"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Quake II"),
			GameEngineFamily::IdTech2,
			{
				QStringLiteral("baseq2/pak0.pak"),
				QStringLiteral("baseq2/pak1.pak"),
				QStringLiteral("baseq2/pak2.pak"),
			},
			QStringLiteral("quake2"),
			QStringLiteral("slopmap2"),
			QStringLiteral("baseq2"),
		},
		{
			QStringLiteral("quake3"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Quake III Arena"),
			GameEngineFamily::IdTech3,
			{
				QStringLiteral("baseq3/pak0.pk3"),
			},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("baseq3"),
		},
		// idTech4 games build their maps with the game's own dmap command
		// (compiler profile idtech4-dmap) and use no palette. Only Doom 3's
		// first stock package name is certain enough to be evidence; the other
		// games are recognised by their folders and executables. Doom 3 BFG
		// Edition ships .resources archives instead, which are not read.
		{
			QStringLiteral("doom3"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Doom 3"),
			GameEngineFamily::IdTech4,
			{
				QStringLiteral("base/pak000.pk4"),
			},
			QString(),
			QStringLiteral("idtech4-dmap"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("quake4"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Quake 4"),
			GameEngineFamily::IdTech4,
			{},
			QString(),
			QStringLiteral("idtech4-dmap"),
			QStringLiteral("q4base"),
		},
		{
			QStringLiteral("prey"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Prey (2006)"),
			GameEngineFamily::IdTech4,
			{},
			QString(),
			QStringLiteral("idtech4-dmap"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("darkmod"),
			QCoreApplication::translate("SlopStudioGameInstallation", "The Dark Mod"),
			GameEngineFamily::IdTech4,
			{},
			QString(),
			QStringLiteral("idtech4-dmap"),
			QStringLiteral("darkmod"),
		},
		{
			QStringLiteral("strife"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Strife"),
			GameEngineFamily::IdTech1,
			{
				QStringLiteral("strife1.wad"),
			},
			QStringLiteral("doom"),
			QStringLiteral("zdbsp"),
			{},
		},
		{
			QStringLiteral("hexen2"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Hexen II"),
			GameEngineFamily::IdTech2,
			{
				QStringLiteral("data1/pak0.pak"),
			},
			QStringLiteral("quake"),
			QStringLiteral("slopmap2"),
			QStringLiteral("data1"),
		},
		{
			QStringLiteral("halflife"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Half-Life (GoldSrc)"),
			GameEngineFamily::IdTech2,
			{
				QStringLiteral("valve/halflife.wad"),
			},
			QStringLiteral("quake"),
			QStringLiteral("slopmap2"),
			QStringLiteral("valve"),
		},
		{
			QStringLiteral("heretic2"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Heretic II"),
			GameEngineFamily::IdTech2,
			{
				QStringLiteral("base/htic2-0.pak"),
			},
			QStringLiteral("quake2"),
			QStringLiteral("slopmap2"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("sin"),
			QCoreApplication::translate("SlopStudioGameInstallation", "SiN"),
			GameEngineFamily::IdTech2,
			{
				QStringLiteral("base/pak0.sin"),
			},
			QStringLiteral("quake2"),
			QStringLiteral("slopmap2"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("kingpin"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Kingpin: Life of Crime"),
			GameEngineFamily::IdTech2,
			{},
			QStringLiteral("quake2"),
			QStringLiteral("slopmap2"),
			QStringLiteral("main"),
		},
		{
			QStringLiteral("daikatana"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Daikatana"),
			GameEngineFamily::IdTech2,
			{
				QStringLiteral("data/pak1.pak"),
			},
			QStringLiteral("quake2"),
			QStringLiteral("slopmap2"),
			QStringLiteral("data"),
		},
		{
			QStringLiteral("sof"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Soldier of Fortune"),
			GameEngineFamily::IdTech2,
			{},
			QStringLiteral("quake2"),
			QStringLiteral("slopmap2"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("rtcw"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Return to Castle Wolfenstein"),
			GameEngineFamily::IdTech3,
			{
				QStringLiteral("main/sp_pak1.pk3"),
			},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("main"),
		},
		{
			QStringLiteral("wolfet"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Wolfenstein: Enemy Territory"),
			GameEngineFamily::IdTech3,
			{
				QStringLiteral("etmain/pak0.pk3"),
			},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("etmain"),
		},
		{
			QStringLiteral("jk2"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Star Wars Jedi Knight II: Jedi Outcast"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("ja"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Star Wars Jedi Knight: Jedi Academy"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("stvef"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Star Trek: Voyager – Elite Force"),
			GameEngineFamily::IdTech3,
			{
				QStringLiteral("baseEF/pak0.pk3"),
			},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("baseEF"),
		},
		{
			QStringLiteral("sof2"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Soldier of Fortune II: Double Helix"),
			GameEngineFamily::IdTech3,
			{
				QStringLiteral("base/therest.pk3"),
			},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("mohaa"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Medal of Honor: Allied Assault"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("main"),
		},
		{
			QStringLiteral("openarena"),
			QCoreApplication::translate("SlopStudioGameInstallation", "OpenArena"),
			GameEngineFamily::IdTech3,
			{
				QStringLiteral("baseoa/pak0.pk3"),
			},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("baseoa"),
		},
		{
			QStringLiteral("xonotic"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Xonotic / Nexuiz"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("data"),
		},
		{
			QStringLiteral("etqw"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Enemy Territory: Quake Wars"),
			GameEngineFamily::IdTech4,
			{},
			QString(),
			QStringLiteral("idtech4-dmap"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("doom64"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Doom 64"),
			GameEngineFamily::IdTech1,
			{
				QStringLiteral("doom64.wad"),
			},
			QStringLiteral("doom"),
			QStringLiteral("zdbsp"),
			QString(),
		},
		{
			QStringLiteral("cod1"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Call of Duty (2003)"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("main"),
		},
		{
			QStringLiteral("ef2"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Star Trek: Elite Force II"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("alice"),
			QCoreApplication::translate("SlopStudioGameInstallation", "American McGee's Alice"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("fakk2"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Heavy Metal: F.A.K.K. 2"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("fakk"),
		},
		{
			QStringLiteral("tremulous"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Tremulous / Unvanquished"),
			GameEngineFamily::IdTech3,
			{},
			QStringLiteral("quake3"),
			QStringLiteral("slopmap3"),
			QStringLiteral("base"),
		},
		{
			QStringLiteral("wolf2009"),
			QCoreApplication::translate("SlopStudioGameInstallation", "Wolfenstein (2009)"),
			GameEngineFamily::IdTech4,
			{},
			QString(),
			QStringLiteral("idtech4-dmap"),
			QStringLiteral("base"),
		},
	};
}

QStringList knownGameKeys()
{
	QStringList keys;
	for (const GameDefinition& definition : knownGameDefinitions()) {
		keys.push_back(definition.gameKey);
	}
	return keys;
}

QString defaultGameDirectory(const GameInstallationProfile& profile)
{
	return gameDefinitionForKey(profile.gameKey).baseGameDirectory;
}

GameDefinition gameDefinitionForKey(const QString& gameKey)
{
	const QString normalized = normalizedGameKey(gameKey);
	for (const GameDefinition& definition : knownGameDefinitions()) {
		if (definition.gameKey == normalized) {
			return definition;
		}
	}
	return knownGameDefinitions().front();
}

QString normalizedGameKey(const QString& gameKey)
{
	const QString normalized = normalizedId(gameKey);
	if (normalized.isEmpty()) {
		return QStringLiteral("custom");
	}
	for (const GameDefinition& definition : knownGameDefinitions()) {
		if (definition.gameKey == normalized) {
			return normalized;
		}
	}
	return normalized;
}

QString normalizedInstallationPath(const QString& path, const QString& rootPath)
{
	const QString trimmed = path.trimmed();
	if (trimmed.isEmpty()) {
		return {};
	}

	const QFileInfo info(trimmed);
	const QString absolutePath = info.isAbsolute()
		? info.absoluteFilePath()
		: (rootPath.trimmed().isEmpty() ? QDir::current().absoluteFilePath(trimmed) : QDir(rootPath).absoluteFilePath(trimmed));
	return QDir::cleanPath(absolutePath);
}

QString findInstallationFile(const QString& rootPath, const QString& relativePath)
{
	return findInstallationFileIn(rootPath, relativePath, nullptr);
}

QString defaultGameInstallationDisplayName(const QString& rootPath, const QString& gameKey, const QString& preferredName)
{
	const QString trimmedName = preferredName.trimmed();
	if (!trimmedName.isEmpty()) {
		return trimmedName;
	}

	const GameDefinition definition = gameDefinitionForKey(gameKey);
	const QString folderName = QFileInfo(rootPath).fileName();
	if (!folderName.isEmpty() && definition.gameKey != QStringLiteral("custom")) {
		return QStringLiteral("%1 - %2").arg(definition.displayName, folderName);
	}
	if (!folderName.isEmpty()) {
		return folderName;
	}
	return rootPath.trimmed().isEmpty() ? definition.displayName : QDir::toNativeSeparators(rootPath);
}

QString stableGameInstallationId(const GameInstallationProfile& profile)
{
	const QString requested = normalizedId(profile.id);
	if (!requested.isEmpty()) {
		return requested;
	}

	const QString rootPath = normalizedInstallationPath(profile.rootPath);
	const QString gameKey = normalizedGameKey(profile.gameKey);
	if (rootPath.isEmpty()) {
		return QStringLiteral("%1-manual").arg(gameKey);
	}
	return QStringLiteral("%1-%2").arg(gameKey, shortPathHash(rootPath));
}

GameInstallationProfile normalizedGameInstallationProfile(const GameInstallationProfile& profile)
{
	GameInstallationProfile normalized = profile;
	const GameDefinition definition = gameDefinitionForKey(profile.gameKey);

	normalized.rootPath = normalizedInstallationPath(profile.rootPath);
	normalized.gameKey = normalizedGameKey(profile.gameKey);
	if (profile.engineFamily == GameEngineFamily::Unknown && definition.engineFamily != GameEngineFamily::Unknown) {
		normalized.engineFamily = definition.engineFamily;
	}
	if (normalized.paletteId.trimmed().isEmpty()) {
		normalized.paletteId = definition.defaultPaletteId;
	}
	// Installations saved before the move to SlopMap2 and SlopMap3 carry the old defaults.
	const QString storedCompilerProfileId = normalized.compilerProfileId.trimmed();
	if (storedCompilerProfileId.isEmpty()
		|| storedCompilerProfileId.compare(QStringLiteral("ericw-tools"), Qt::CaseInsensitive) == 0
		|| storedCompilerProfileId.compare(QStringLiteral("q3map2"), Qt::CaseInsensitive) == 0) {
		normalized.compilerProfileId = definition.defaultCompilerProfileId;
	}
	normalized.displayName = defaultGameInstallationDisplayName(normalized.rootPath, normalized.gameKey, profile.displayName);
	normalized.executablePath = normalizedInstallationPath(profile.executablePath, normalized.rootPath);
	normalized.basePackagePaths = normalizedPathList(profile.basePackagePaths, normalized.rootPath);
	normalized.modPackagePaths = normalizedPathList(profile.modPackagePaths, normalized.rootPath);
	normalized.gamePackId = profile.gamePackId.trimmed();
	if (normalized.gamePackId.isEmpty()) {
		normalized.gamePackId = defaultGamePackIdForGameKey(normalized.gameKey);
		// Distinguish Doom 1 vs Doom 2 and Heretic vs Hexen from base WADs when available.
		if (normalized.gameKey == QStringLiteral("doom") && !normalized.rootPath.isEmpty()) {
			const bool hasDoom2 = pathExistsUnderRoot(normalized.rootPath, QStringLiteral("doom2.wad"))
				|| pathExistsUnderRoot(normalized.rootPath, QStringLiteral("plutonia.wad"))
				|| pathExistsUnderRoot(normalized.rootPath, QStringLiteral("tnt.wad"));
			const bool hasDoom1 = pathExistsUnderRoot(normalized.rootPath, QStringLiteral("doom.wad"))
				|| pathExistsUnderRoot(normalized.rootPath, QStringLiteral("doomu.wad"));
			if (hasDoom1 && !hasDoom2) {
				normalized.gamePackId = QStringLiteral("doom");
			}
		} else if (normalized.gameKey == QStringLiteral("heretic-hexen") && !normalized.rootPath.isEmpty()) {
			const bool hasHexen = pathExistsUnderRoot(normalized.rootPath, QStringLiteral("hexen.wad"));
			const bool hasHeretic = pathExistsUnderRoot(normalized.rootPath, QStringLiteral("heretic.wad"));
			if (hasHexen && !hasHeretic) {
				normalized.gamePackId = QStringLiteral("hexen");
			}
		}
	}
	normalized.sourcePortName = profile.sourcePortName.trimmed();
	if (normalized.sourcePortName.isEmpty() && !normalized.executablePath.isEmpty()) {
		normalized.sourcePortName = inferSourcePortDisplayName(normalized.executablePath);
	}
	normalized.launchProfileId = profile.launchProfileId.trimmed();
	normalized.launchExtraArguments = profile.launchExtraArguments.trimmed();
	normalized.defaultModId = profile.defaultModId.trimmed();
	normalized.id = stableGameInstallationId(normalized);
	normalized.createdUtc = profile.createdUtc.isValid() ? profile.createdUtc.toUTC() : QDateTime();
	normalized.updatedUtc = profile.updatedUtc.isValid() ? profile.updatedUtc.toUTC() : QDateTime();
	return normalized;
}

GameInstallationValidation validateGameInstallationProfile(const GameInstallationProfile& profile)
{
	const GameInstallationProfile normalized = normalizedGameInstallationProfile(profile);
	GameInstallationValidation validation;

	if (normalized.rootPath.isEmpty()) {
		validation.errors << QCoreApplication::translate("SlopStudioGameInstallation", "Installation root is empty.");
		return validation;
	}

	const QFileInfo rootInfo(normalized.rootPath);
	validation.rootExists = rootInfo.exists();
	validation.rootIsDirectory = rootInfo.isDir();
	if (!validation.rootExists) {
		validation.errors << QCoreApplication::translate("SlopStudioGameInstallation", "Installation root does not exist.");
	} else if (!validation.rootIsDirectory) {
		validation.errors << QCoreApplication::translate("SlopStudioGameInstallation", "Installation root is not a directory.");
	}

	if (!normalized.executablePath.isEmpty()) {
		const QFileInfo executableInfo(normalized.executablePath);
		validation.executableExists = executableInfo.exists();
		validation.executableIsFile = executableInfo.isFile();
		if (!validation.executableExists) {
			validation.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Executable path does not exist yet.");
		} else if (!validation.executableIsFile) {
			validation.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Executable path is not a file.");
		}
	}

	for (const QString& packagePath : normalized.basePackagePaths + normalized.modPackagePaths) {
		if (!QFileInfo::exists(packagePath)) {
			validation.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Package path is missing: %1").arg(QDir::toNativeSeparators(packagePath));
		}
	}

	const GameDefinition definition = gameDefinitionForKey(normalized.gameKey);
	if (validation.rootExists && validation.rootIsDirectory && normalized.basePackagePaths.isEmpty() && !definition.expectedBasePackages.isEmpty()) {
		bool foundExpectedPackage = false;
		for (const QString& relativePath : definition.expectedBasePackages) {
			if (pathExistsUnderRoot(normalized.rootPath, relativePath)) {
				foundExpectedPackage = true;
				break;
			}
		}
		if (!foundExpectedPackage) {
			validation.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "No expected base package was found for %1.").arg(definition.displayName);
		}
	}

	// idTech4 engines take the installation root as fs_basepath and load the
	// game from a folder inside it; The Dark Mod's root is the folder that
	// holds its "darkmod" folder, not that folder itself.
	if (validation.rootExists && validation.rootIsDirectory && definition.engineFamily == GameEngineFamily::IdTech4
		&& !definition.baseGameDirectory.isEmpty() && existingChildDirectory(normalized.rootPath, definition.baseGameDirectory).isEmpty()) {
		validation.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "The base game folder %1 is not in the installation root. Choose the folder that contains it.").arg(definition.baseGameDirectory);
	}

	if (normalized.engineFamily == GameEngineFamily::Unknown) {
		validation.warnings << QCoreApplication::translate("SlopStudioGameInstallation", "Engine family is unknown; compiler and validation defaults will stay generic.");
	}

	return validation;
}

bool sameGameInstallationId(const QString& left, const QString& right)
{
	return normalizedId(left) == normalizedId(right);
}

QStringList defaultSteamLibraryRoots()
{
	QStringList roots;
	const QString home = QDir::homePath();
	const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)");
	const QString programFiles = qEnvironmentVariable("ProgramFiles");
	const QString steamPath = qEnvironmentVariable("STEAM_PATH");
	const QString steamHome = qEnvironmentVariable("STEAM_HOME");

	if (!programFilesX86.isEmpty()) {
		roots << QDir(programFilesX86).filePath(QStringLiteral("Steam"));
	}
	if (!programFiles.isEmpty()) {
		roots << QDir(programFiles).filePath(QStringLiteral("Steam"));
	}
	if (!steamPath.isEmpty()) {
		roots << steamPath;
	}
	if (!steamHome.isEmpty()) {
		roots << steamHome;
	}
	roots << QStringLiteral("C:/Program Files (x86)/Steam");
	roots << QStringLiteral("C:/Program Files/Steam");
	roots << QDir(home).filePath(QStringLiteral(".steam/steam"));
	roots << QDir(home).filePath(QStringLiteral(".local/share/Steam"));
	roots << QDir(home).filePath(QStringLiteral("Library/Application Support/Steam"));

	QStringList commonRoots;
	for (const QString& root : roots) {
		commonRoots += steamCommonRootsFromRoot(root);
	}
	return uniqueNormalizedPaths(commonRoots);
}

QStringList defaultGogLibraryRoots()
{
	const QString home = QDir::homePath();
	QStringList roots;
	const QString gogGames = qEnvironmentVariable("GOG_GAMES");
	if (!gogGames.isEmpty()) {
		roots << gogGames;
	}
	roots << QStringLiteral("C:/GOG Games");
	roots << QStringLiteral("C:/Program Files (x86)/GOG Galaxy/Games");
	roots << QStringLiteral("C:/Program Files/GOG Galaxy/Games");
	roots << QDir(home).filePath(QStringLiteral("GOG Games"));
	roots << QDir(home).filePath(QStringLiteral("Games/GOG"));
	roots << QStringLiteral("/Applications");
	return uniqueNormalizedPaths(roots);
}

namespace {

QVector<GameInstallationDetectionCandidate> detectSteam(const QStringList& additionalRoots, DirectoryListings* listings, const GameDetectionCancelled& isCancelled)
{
	QStringList roots = defaultSteamLibraryRoots();
	for (const QString& root : additionalRoots) {
		roots += steamCommonRootsFromRoot(root);
		roots << root;
	}

	QVector<GameInstallationDetectionCandidate> candidates;
	for (const QString& directory : oneLevelCandidateDirectories(roots)) {
		if (isCancelled && isCancelled()) {
			break;
		}
		candidates += candidatesForDirectory(directory, QStringLiteral("steam"), QCoreApplication::translate("SlopStudioGameInstallation", "Steam"), listings);
	}
	return deduplicateCandidates(candidates);
}

QVector<GameInstallationDetectionCandidate> detectGog(const QStringList& additionalRoots, DirectoryListings* listings, const GameDetectionCancelled& isCancelled)
{
	QStringList roots = defaultGogLibraryRoots();
	roots += additionalRoots;

	QVector<GameInstallationDetectionCandidate> candidates;
	for (const QString& directory : oneLevelCandidateDirectories(roots)) {
		if (isCancelled && isCancelled()) {
			break;
		}
		candidates += candidatesForDirectory(directory, QStringLiteral("gog"), QCoreApplication::translate("SlopStudioGameInstallation", "GOG"), listings);
	}
	return deduplicateCandidates(candidates);
}

} // namespace

QVector<GameInstallationDetectionCandidate> detectSteamGameInstallations(const QStringList& additionalRoots, const GameDetectionCancelled& isCancelled)
{
	DirectoryListings listings;
	return detectSteam(additionalRoots, &listings, isCancelled);
}

QVector<GameInstallationDetectionCandidate> detectGogGameInstallations(const QStringList& additionalRoots, const GameDetectionCancelled& isCancelled)
{
	DirectoryListings listings;
	return detectGog(additionalRoots, &listings, isCancelled);
}

QVector<GameInstallationDetectionCandidate> detectGameInstallations(const QStringList& additionalSteamRoots, const QStringList& additionalGogRoots, const GameDetectionCancelled& isCancelled)
{
	// One set of listings for both: a folder that is in a Steam library and
	// a GOG root is read once.
	DirectoryListings listings;
	QVector<GameInstallationDetectionCandidate> candidates = detectSteam(additionalSteamRoots, &listings, isCancelled);
	candidates += detectGog(additionalGogRoots, &listings, isCancelled);
	return deduplicateCandidates(candidates);
}

QString defaultGamePackIdForGameKey(const QString& gameKey)
{
	const QString normalized = normalizedGameKey(gameKey);
	if (normalized.isEmpty() || normalized == QStringLiteral("custom")) {
		return {};
	}
	if (normalized == QStringLiteral("doom")) {
		return QStringLiteral("doom2");
	}
	if (normalized == QStringLiteral("heretic-hexen")) {
		return QStringLiteral("heretic");
	}
	return normalized;
}

QString inferSourcePortDisplayName(const QString& executablePath)
{
	const QString trimmed = executablePath.trimmed();
	if (trimmed.isEmpty()) {
		return {};
	}
	const QString stem = QFileInfo(trimmed).completeBaseName().toLower();
	if (stem.contains(QStringLiteral("ironwail"))) { return QStringLiteral("Ironwail"); }
	if (stem.contains(QStringLiteral("vkquake"))) { return QStringLiteral("vkQuake"); }
	if (stem.contains(QStringLiteral("quakespasm-spiked")) || stem.contains(QStringLiteral("qss"))) { return QStringLiteral("QuakeSpasm-Spiked"); }
	if (stem.contains(QStringLiteral("quakespasm"))) { return QStringLiteral("QuakeSpasm"); }
	if (stem.contains(QStringLiteral("fteqw")) || stem == QStringLiteral("fte")) { return QStringLiteral("FTEQW"); }
	if (stem.contains(QStringLiteral("darkplaces"))) { return QStringLiteral("DarkPlaces"); }
	if (stem.contains(QStringLiteral("yquake2"))) { return QStringLiteral("Yamagi Quake II"); }
	if (stem.contains(QStringLiteral("q2pro"))) { return QStringLiteral("Q2PRO"); }
	if (stem.contains(QStringLiteral("q2rtx"))) { return QStringLiteral("Quake II RTX"); }
	if (stem.contains(QStringLiteral("quake2ex"))) { return QStringLiteral("Quake II Enhanced"); }
	if (stem.contains(QStringLiteral("quake_x64"))) { return QStringLiteral("Quake Enhanced"); }
	if (stem.contains(QStringLiteral("ioquake3"))) { return QStringLiteral("ioquake3"); }
	if (stem.contains(QStringLiteral("quake3e"))) { return QStringLiteral("Quake3e"); }
	if (stem.contains(QStringLiteral("uzdoom"))) { return QStringLiteral("UZDoom"); }
	if (stem.contains(QStringLiteral("gzdoom"))) { return QStringLiteral("GZDoom"); }
	if (stem.contains(QStringLiteral("dsda-doom")) || stem.contains(QStringLiteral("dsda"))) { return QStringLiteral("DSDA-Doom"); }
	if (stem.contains(QStringLiteral("chocolate-doom"))) { return QStringLiteral("Chocolate Doom"); }
	if (stem.contains(QStringLiteral("chocolate-heretic"))) { return QStringLiteral("Chocolate Heretic"); }
	if (stem.contains(QStringLiteral("chocolate-hexen"))) { return QStringLiteral("Chocolate Hexen"); }
	if (stem.contains(QStringLiteral("crispy-doom"))) { return QStringLiteral("Crispy Doom"); }
	if (stem.contains(QStringLiteral("prboom"))) { return QStringLiteral("PrBoom+"); }
	if (stem.contains(QStringLiteral("woof"))) { return QStringLiteral("Woof!"); }
	if (stem.contains(QStringLiteral("dhewm3"))) { return QStringLiteral("dhewm3"); }
	if (stem.contains(QStringLiteral("rbdoom"))) { return QStringLiteral("RBDOOM-3-BFG"); }
	if (stem.contains(QStringLiteral("thedarkmod"))) { return QStringLiteral("The Dark Mod"); }
	return QFileInfo(trimmed).completeBaseName();
}

namespace {

QString knownModFriendlyName(const QString& gameKey, const QString& folderLower)
{
	const QString key = normalizedGameKey(gameKey);
	if (key == QStringLiteral("quake")) {
		if (folderLower == QStringLiteral("hipnotic")) { return QStringLiteral("Scourge of Armagon"); }
		if (folderLower == QStringLiteral("rogue")) { return QStringLiteral("Dissolution of Eternity"); }
		if (folderLower == QStringLiteral("dopa")) { return QStringLiteral("Dimension of the Past"); }
		if (folderLower == QStringLiteral("mg1")) { return QStringLiteral("Dimension of the Machine"); }
		if (folderLower == QStringLiteral("ad")) { return QStringLiteral("Arcane Dimensions"); }
		if (folderLower == QStringLiteral("copper")) { return QStringLiteral("Copper"); }
		if (folderLower == QStringLiteral("alkaline")) { return QStringLiteral("Alkaline"); }
		if (folderLower == QStringLiteral("progs_dump")) { return QStringLiteral("progs_dump"); }
	} else if (key == QStringLiteral("quake2")) {
		if (folderLower == QStringLiteral("xatrix")) { return QStringLiteral("The Reckoning"); }
		if (folderLower == QStringLiteral("rogue")) { return QStringLiteral("Ground Zero"); }
		if (folderLower == QStringLiteral("ctf")) { return QStringLiteral("Capture the Flag"); }
		if (folderLower == QStringLiteral("zaero")) { return QStringLiteral("Zaero"); }
		if (folderLower == QStringLiteral("call_of_the_machine")) { return QStringLiteral("Call of the Machine"); }
	} else if (key == QStringLiteral("quake3")) {
		if (folderLower == QStringLiteral("missionpack")) { return QStringLiteral("Team Arena"); }
		if (folderLower == QStringLiteral("cpma")) { return QStringLiteral("Challenge ProMode Arena"); }
		if (folderLower == QStringLiteral("osp")) { return QStringLiteral("Orange Smoothie Productions"); }
		if (folderLower == QStringLiteral("defrag")) { return QStringLiteral("DeFRaG"); }
	} else if (key == QStringLiteral("doom3")) {
		if (folderLower == QStringLiteral("d3xp")) { return QStringLiteral("Resurrection of Evil"); }
	} else if (key == QStringLiteral("hexen2")) {
		if (folderLower == QStringLiteral("portals")) { return QStringLiteral("Portal of Praevus"); }
	} else if (key == QStringLiteral("halflife")) {
		if (folderLower == QStringLiteral("gearbox")) { return QStringLiteral("Opposing Force"); }
		if (folderLower == QStringLiteral("bshift")) { return QStringLiteral("Blue Shift"); }
		if (folderLower == QStringLiteral("cstrike")) { return QStringLiteral("Counter-Strike"); }
		if (folderLower == QStringLiteral("tfc")) { return QStringLiteral("Team Fortress Classic"); }
		if (folderLower == QStringLiteral("dod")) { return QStringLiteral("Day of Defeat"); }
	}
	return {};
}

bool isIgnoredNonModFolder(const QString& folderLower)
{
	static const QStringList kIgnored {
		QStringLiteral("docs"), QStringLiteral("doc"), QStringLiteral("manual"), QStringLiteral("manuals"),
		QStringLiteral("redist"), QStringLiteral("_commonredist"), QStringLiteral("directx"), QStringLiteral("vcredist"),
		QStringLiteral("logs"), QStringLiteral("log"), QStringLiteral("screenshots"), QStringLiteral("screenshot"),
		QStringLiteral("demos"), QStringLiteral("save"), QStringLiteral("saves"), QStringLiteral("savedgames"),
		QStringLiteral("bin"), QStringLiteral("bin32"), QStringLiteral("bin64"), QStringLiteral("x64"), QStringLiteral("x86"),
		QStringLiteral("lib"), QStringLiteral("libs"), QStringLiteral("soundtrack"), QStringLiteral("extras"),
		QStringLiteral("config"), QStringLiteral("configs"), QStringLiteral("support"), QStringLiteral("rerelease"),
		QStringLiteral("shaders"), QStringLiteral("cache"), QStringLiteral("temp"), QStringLiteral("tmp"),
	};
	return folderLower.startsWith(QLatin1Char('.')) || kIgnored.contains(folderLower);
}

bool isArchiveFileName(const QString& lowerName)
{
	return lowerName.endsWith(QStringLiteral(".pak"))
		|| lowerName.endsWith(QStringLiteral(".pk3"))
		|| lowerName.endsWith(QStringLiteral(".pk4"))
		|| lowerName.endsWith(QStringLiteral(".pk7"))
		|| lowerName.endsWith(QStringLiteral(".ipk3"))
		|| lowerName.endsWith(QStringLiteral(".wad"));
}

bool isStandardDoomIwad(const QString& lowerName)
{
	static const QStringList kIwads {
		QStringLiteral("doom.wad"), QStringLiteral("doom1.wad"), QStringLiteral("doomu.wad"),
		QStringLiteral("doom2.wad"), QStringLiteral("tnt.wad"), QStringLiteral("plutonia.wad"),
		QStringLiteral("heretic.wad"), QStringLiteral("hexen.wad"), QStringLiteral("hexdd.wad"),
		QStringLiteral("strife1.wad"), QStringLiteral("voices.wad"),
		QStringLiteral("freedoom1.wad"), QStringLiteral("freedoom2.wad"), QStringLiteral("chex.wad"),
	};
	return kIwads.contains(lowerName);
}

bool inspectModDirectory(const QString& dirPath, QStringList* packagesOut, int* assetHintsOut)
{
	QDir dir(dirPath);
	if (!dir.exists()) {
		return false;
	}
	static const QStringList kAssetDirs {
		QStringLiteral("maps"), QStringLiteral("textures"), QStringLiteral("sound"), QStringLiteral("sounds"),
		QStringLiteral("models"), QStringLiteral("scripts"), QStringLiteral("def"), QStringLiteral("materials"),
		QStringLiteral("progs"), QStringLiteral("gfx"), QStringLiteral("sprites"), QStringLiteral("vm"),
		QStringLiteral("music"), QStringLiteral("env"), QStringLiteral("particles"),
	};
	static const QStringList kModMarkers {
		QStringLiteral("progs.dat"), QStringLiteral("qwprogs.dat"), QStringLiteral("csprogs.dat"),
		QStringLiteral("gamex86.dll"), QStringLiteral("gamex86_64.dll"), QStringLiteral("game.dll"),
		QStringLiteral("game.so"), QStringLiteral("game.dylib"), QStringLiteral("liblist.gam"),
		QStringLiteral("description.txt"), QStringLiteral("darkmod.txt"), QStringLiteral("autoexec.cfg"),
	};
	QStringList packages;
	int hints = 0;
	const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
	for (const QFileInfo& entry : entries) {
		const QString lower = entry.fileName().toLower();
		if (entry.isFile()) {
			if (isArchiveFileName(lower)) {
				packages << QDir::cleanPath(entry.absoluteFilePath());
				++hints;
			} else if (kModMarkers.contains(lower) || lower.startsWith(QStringLiteral("qagame"))) {
				++hints;
			}
		} else if (entry.isDir()) {
			if (kAssetDirs.contains(lower)) {
				++hints;
			}
		}
	}
	if (packagesOut) {
		*packagesOut = packages;
	}
	if (assetHintsOut) {
		*assetHintsOut = hints;
	}
	return hints > 0;
}

} // namespace

QVector<DiscoveredGameMod> discoverGameInstallationMods(const GameInstallationProfile& profile)
{
	const GameInstallationProfile normalized = normalizedGameInstallationProfile(profile);
	QVector<DiscoveredGameMod> mods;
	if (normalized.rootPath.isEmpty() || !QFileInfo(normalized.rootPath).isDir()) {
		return mods;
	}

	QSet<QString> seenIds;
	const QString baseDirLower = defaultGameDirectory(normalized).toLower();
	const auto appendMod = [&](DiscoveredGameMod mod) {
		const QString key = mod.id.trimmed().toLower();
		if (key.isEmpty() || seenIds.contains(key)) {
			return;
		}
		seenIds.insert(key);
		mods.push_back(std::move(mod));
	};

	const QDir rootDir(normalized.rootPath);
	const bool doomFamily = normalized.engineFamily == GameEngineFamily::IdTech1;

	if (doomFamily) {
		// Scan mods/, pwads/, wads/ subfolders and loose non-IWAD archives.
		const auto scanArchiveDir = [&](const QString& dirPath, const QString& prefix) {
			QDir d(dirPath);
			if (!d.exists()) {
				return;
			}
			for (const QFileInfo& info : d.entryInfoList(QDir::Files, QDir::Name | QDir::IgnoreCase)) {
				const QString lower = info.fileName().toLower();
				if (!isArchiveFileName(lower) || isStandardDoomIwad(lower)) {
					continue;
				}
				DiscoveredGameMod mod;
				mod.id = (prefix.isEmpty() ? info.fileName() : prefix + QLatin1Char('/') + info.fileName()).toLower();
				mod.displayName = info.completeBaseName();
				mod.directoryName = prefix.isEmpty() ? info.fileName() : prefix + QLatin1Char('/') + info.fileName();
				mod.absolutePath = QDir::cleanPath(info.absoluteFilePath());
				mod.packagePaths << mod.absolutePath;
				mod.isArchiveFile = true;
				mod.assetHintCount = 1;
				appendMod(std::move(mod));
			}
		};
		scanArchiveDir(normalized.rootPath, QString());
		for (const QString& sub : {QStringLiteral("mods"), QStringLiteral("pwads"), QStringLiteral("wads")}) {
			const QString subPath = existingChildDirectory(normalized.rootPath, sub);
			if (!subPath.isEmpty()) {
				const QString actualSub = QFileInfo(subPath).fileName();
				scanArchiveDir(subPath, actualSub);
			}
		}
	}

	// Scan sibling mod directories (and fms/* for The Dark Mod).
	const QFileInfoList childDirs = rootDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
	for (const QFileInfo& entry : childDirs) {
		const QString dirName = entry.fileName();
		const QString lower = dirName.toLower();
		if (lower == baseDirLower || isIgnoredNonModFolder(lower)) {
			continue;
		}
		if (doomFamily && (lower == QStringLiteral("mods") || lower == QStringLiteral("pwads") || lower == QStringLiteral("wads"))) {
			continue;
		}
		if (normalized.gameKey == QStringLiteral("darkmod") && lower == QStringLiteral("fms")) {
			QDir fmsDir(entry.absoluteFilePath());
			for (const QFileInfo& fm : fmsDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
				QStringList packages;
				int hints = 0;
				if (!inspectModDirectory(fm.absoluteFilePath(), &packages, &hints)) {
					continue;
				}
				DiscoveredGameMod mod;
				mod.id = QStringLiteral("fms/%1").arg(fm.fileName()).toLower();
				mod.directoryName = QStringLiteral("fms/%1").arg(fm.fileName());
				mod.displayName = fm.fileName();
				mod.absolutePath = QDir::cleanPath(fm.absoluteFilePath());
				mod.packagePaths = packages;
				mod.assetHintCount = hints;
				appendMod(std::move(mod));
			}
			continue;
		}
		QStringList packages;
		int hints = 0;
		if (!inspectModDirectory(entry.absoluteFilePath(), &packages, &hints)) {
			continue;
		}
		DiscoveredGameMod mod;
		mod.id = lower;
		mod.directoryName = dirName;
		const QString friendly = knownModFriendlyName(normalized.gameKey, lower);
		mod.displayName = friendly.isEmpty() ? dirName : QStringLiteral("%1 (%2)").arg(friendly, dirName);
		mod.absolutePath = QDir::cleanPath(entry.absoluteFilePath());
		mod.packagePaths = packages;
		mod.assetHintCount = hints;
		appendMod(std::move(mod));
	}

	// Include manually registered modPackagePaths on the installation profile if not already discovered.
	for (const QString& rawPath : normalized.modPackagePaths) {
		const QFileInfo info(rawPath);
		if (!info.exists()) {
			continue;
		}
		DiscoveredGameMod mod;
		if (info.isDir()) {
			QStringList packages;
			int hints = 0;
			inspectModDirectory(info.absoluteFilePath(), &packages, &hints);
			mod.id = info.fileName().toLower();
			mod.directoryName = info.fileName();
			const QString friendly = knownModFriendlyName(normalized.gameKey, mod.id);
			mod.displayName = friendly.isEmpty() ? info.fileName() : QStringLiteral("%1 (%2)").arg(friendly, info.fileName());
			mod.absolutePath = QDir::cleanPath(info.absoluteFilePath());
			mod.packagePaths = packages;
			mod.assetHintCount = std::max(1, hints);
		} else {
			mod.id = info.fileName().toLower();
			mod.directoryName = info.fileName();
			mod.displayName = info.completeBaseName();
			mod.absolutePath = QDir::cleanPath(info.absoluteFilePath());
			mod.packagePaths << mod.absolutePath;
			mod.isArchiveFile = true;
			mod.assetHintCount = 1;
		}
		appendMod(std::move(mod));
	}

	return mods;
}

} // namespace slopstudio
