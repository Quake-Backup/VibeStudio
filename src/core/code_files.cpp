#include "core/code_files.h"
#include "core/asset_formats.h"
#include "core/asset_tools.h"
#include "core/legacy_names.h"
#include "core/package_archive.h"
#include "core/project_manifest.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <algorithm>

namespace slopstudio {
namespace {

// One row per language: its id, its suffixes, whole file names (lower case)
// and Doom lump names (upper case, matched on the name before the first dot).
// Lump names follow the ZDoom wiki's list of text lumps
// (https://zdoom.org/wiki/Category:Special_lumps).
struct LanguageRow {
	const char* id;
	const char* suffixes;
	const char* fileNames;
	const char* lumpNames;
};

constexpr LanguageRow kLanguageRows[] = {
	{"config", "cfg rc scr skin", "", "KEYCONF"},
	{"quakec", "qc qh", "progs.src csprogs.src menu.src", ""},
	{"shader", "shader", "", ""},
	// q3map2's exported entity lists (.ent) are "{ "key" "value" }" blocks.
	{"map-source", "map ent", "", ""},
	{"entity-def", "def fgd", "", ""},
	{"ini", "ini conf", "", ""},
	{"q3-menu", "menu", "", ""},
	{"info-block", "arena bot", "", ""},
	{"json", "json slopworkspace sloppackage vsproj vsmanifest", "", ""},
	{"cpp", "c cc cpp cxx h hh hpp hxx inl", "", ""},
	{"python", "py", "", ""},
	{"meson", "meson", "meson.build meson.options meson_options.txt", ""},
	{"lua", "lua", "", ""},
	{"acs", "acs", "", ""},
	{"decorate", "dec", "", "DECORATE"},
	{"zscript", "zs zsc", "", "ZSCRIPT"},
	{"mapinfo", "", "", "MAPINFO ZMAPINFO EMAPINFO UMAPINFO"},
	{"sndinfo", "", "", "SNDINFO"},
	{"animdefs", "", "", "ANIMDEFS"},
	{"dehacked", "deh bex", "", "DEHACKED"},
	{"zdoom-lump", "", "", "GLDEFS MENUDEF SBARINFO TEXTURES LOCKDEFS MODELDEF DECALDEF FONTDEFS TERRAIN CVARINFO LANGUAGE "
		"VOXELDEF SNDSEQ REVERBS GAMEINFO TRNSLATE LOADACS ALTHUDCF"},
	{"doom3-material", "mtr", "", ""},
	{"doom3-gui", "gui", "", ""},
	{"doom3-script", "script", "", ""},
	{"doom3-decl", "sndshd prt af fx pda lang guide", "", ""},
	{"plain-text", "txt md log csv tsv yaml yml toml xml cmake sh bat ps1 js ts", "cmakelists.txt .gitignore .editorconfig", ""},
};

struct LanguageTable {
	QHash<QString, QString> bySuffix;
	QHash<QString, QString> byFileName;
	QHash<QString, QString> byLumpName;
	QStringList ids;
};

QStringList splitWords(const char* words)
{
	return QString::fromLatin1(words).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

const LanguageTable& languageTable()
{
	static const LanguageTable table = []() {
		LanguageTable values;
		for (const LanguageRow& row : kLanguageRows) {
			const QString id = QString::fromLatin1(row.id);
			values.ids << id;
			for (const QString& suffix : splitWords(row.suffixes)) { values.bySuffix.insert(suffix, id); }
			for (const QString& name : splitWords(row.fileNames)) { values.byFileName.insert(name, id); }
			for (const QString& lump : splitWords(row.lumpNames)) { values.byLumpName.insert(lump, id); }
		}
		return values;
	}();
	return table;
}

// The language a Doom lump name gives a file whose suffix does not decide:
// "DECORATE", "zmapinfo.txt", "SNDINFO.lmp", "language.enu".
QString lumpLanguageId(const QFileInfo& info)
{
	const QString suffix = info.suffix().toLower();
	const LanguageTable& table = languageTable();
	const QString bySuffix = table.bySuffix.value(suffix);
	if (!suffix.isEmpty() && !bySuffix.isEmpty() && bySuffix != QStringLiteral("plain-text")) {
		return {};
	}
	return table.byLumpName.value(info.fileName().section(QLatin1Char('.'), 0, 0).toUpper());
}

} // namespace

QString codeFileLanguageId(const QString& path)
{
	const QFileInfo info(path);
	const LanguageTable& table = languageTable();
	if (const QString byName = table.byFileName.value(info.fileName().toLower()); !byName.isEmpty()) { return byName; }
	if (const QString byLump = lumpLanguageId(info); !byLump.isEmpty()) { return byLump; }
	return table.bySuffix.value(info.suffix().toLower(), QStringLiteral("plain-text"));
}

QStringList codeFileLanguageIds()
{
	return languageTable().ids;
}

QStringList codeFileLanguagePatterns(const QString& languageId)
{
	QStringList patterns;
	for (const LanguageRow& row : kLanguageRows) {
		if (languageId != QLatin1String(row.id)) { continue; }
		for (const QString& suffix : splitWords(row.suffixes)) { patterns << QLatin1Char('.') + suffix; }
		patterns << splitWords(row.fileNames) << splitWords(row.lumpNames);
	}
	return patterns;
}

bool isCodeFileCandidate(const QString& path)
{
	const QFileInfo info(path);
	const QString name = info.fileName().toLower();
	const LanguageTable& table = languageTable();
	return !name.isEmpty() && (info.suffix().isEmpty() || table.bySuffix.contains(info.suffix().toLower())
		|| table.byFileName.contains(name) || !lumpLanguageId(info).isEmpty());
}

QString projectFileKindId(const QString& path)
{
	if (const auto* format = assetFormatForPath(path)) {
		if (format->id == QStringLiteral("workspace")) { return QStringLiteral("workspace"); }
		if (format->module == QStringLiteral("models") && format->readCapability == QStringLiteral("document")) { return QStringLiteral("model-project"); }
	}
	const QString suffix = QFileInfo(path).suffix().toLower();
	if (suffix == QStringLiteral("vsaudio")) { return QStringLiteral("audio-project"); }
	if (suffix == QStringLiteral("vtexture")) { return QStringLiteral("texture-project"); }
	if (suffix == QStringLiteral("map")) { return QStringLiteral("map"); }
	if (packageArchiveFormatFromFileName(QFileInfo(path).fileName()) != PackageArchiveFormat::Unknown) { return QStringLiteral("package"); }
	switch (assetPreviewKindForPath(path)) {
	case AssetPreviewKind::Image: return QStringLiteral("image");
	case AssetPreviewKind::Model: return QStringLiteral("model");
	case AssetPreviewKind::Audio: return QStringLiteral("audio");
	default: break;
	}
	return isCodeFileCandidate(path) ? QStringLiteral("code") : QString();
}

bool isExcludedCodeDirectory(const QString& path)
{
	static const QSet<QString> excluded {
		QStringLiteral(".git"), QStringLiteral(".hg"), QStringLiteral(".svn"), QStringLiteral(".agents"),
		QStringLiteral(".slopstudio"), QStringLiteral(".vibestudio"), QStringLiteral("node_modules"), QStringLiteral("__pycache__"),
		QStringLiteral("__macosx"), QStringLiteral("$recycle.bin"), QStringLiteral("system volume information"),
		QStringLiteral("build"), QStringLiteral("dist"), QStringLiteral("external")
	};
	const QString name = QFileInfo(path).fileName().toLower();
	return excluded.contains(name) || name.startsWith(QStringLiteral("builddir")) || isPackageDraftPath(name);
}

QStringList projectExcludedDirectoryPaths(const QString& rootPath)
{
	const QString root = rootPath.trimmed().isEmpty() ? QString() : QDir::cleanPath(QFileInfo(rootPath).absoluteFilePath());
	if (root.isEmpty()) {
		return {};
	}
	// Read only an existing .slopstudio/project.json without triggering legacy
	// folder renames during a read-only file listing or search.
	const QString manifestFile = QDir(root).filePath(QStringLiteral("%1/%2").arg(projectManifestDirectoryName(), projectManifestFileName()));
	if (!QFileInfo(manifestFile).isFile()) {
		return {};
	}
	ProjectManifest manifest;
	if (!loadProjectManifest(root, &manifest)) {
		return {};
	}
	const Qt::CaseSensitivity sensitivity =
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
		Qt::CaseInsensitive;
#else
		Qt::CaseSensitive;
#endif
	const auto sameOrInside = [](const QString& folder, const QString& candidate) {
		return candidate.compare(folder, sensitivity) == 0 || candidate.startsWith(folder + QLatin1Char('/'), sensitivity);
	};
	const auto resolve = [&root](const QString& value) -> QString {
		const QString trimmed = value.trimmed();
		if (trimmed.isEmpty()) {
			return {};
		}
		const QFileInfo info(trimmed);
		return QDir::cleanPath(info.isAbsolute() ? info.absoluteFilePath() : QDir(root).absoluteFilePath(trimmed));
	};
	QStringList protectedFolders;
	for (const QString& folder : manifest.sourceFolders + manifest.packageFolders) {
		const QString resolved = resolve(folder);
		if (!resolved.isEmpty() && resolved.compare(root, sensitivity) != 0) {
			protectedFolders << resolved;
		}
	}
	QStringList candidates {manifest.outputFolder, manifest.tempFolder, manifest.release.outputFolder};
	if (manifest.release.outputFolder.trimmed().isEmpty() && !manifest.outputFolder.trimmed().isEmpty()) {
		candidates << (QDir::fromNativeSeparators(manifest.outputFolder.trimmed()) + QStringLiteral("/releases"));
	}
	QStringList excluded;
	for (const QString& folder : std::as_const(candidates)) {
		const QString resolved = resolve(folder);
		if (resolved.isEmpty() || resolved.compare(root, sensitivity) == 0 || !sameOrInside(root, resolved)) {
			continue;
		}
		bool overlapsProtected = false;
		for (const QString& kept : std::as_const(protectedFolders)) {
			if (sameOrInside(resolved, kept)) {
				overlapsProtected = true;
				break;
			}
		}
		if (!overlapsProtected && !excluded.contains(resolved, sensitivity)) {
			excluded << resolved;
		}
	}
	return excluded;
}

bool isExcludedProjectDirectory(const QString& path, const QStringList& excludedPaths)
{
	if (isExcludedCodeDirectory(path)) {
		return true;
	}
	if (excludedPaths.isEmpty()) {
		return false;
	}
	const QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
	const Qt::CaseSensitivity sensitivity =
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
		Qt::CaseInsensitive;
#else
		Qt::CaseSensitive;
#endif
	for (const QString& excluded : excludedPaths) {
		if (clean.compare(excluded, sensitivity) == 0 || clean.startsWith(excluded + QLatin1Char('/'), sensitivity)) {
			return true;
		}
	}
	return false;
}

StudioQueryProperties codeFileQueryProperties(const CodeFileEntry& file)
{
	const QFileInfo info(file.relativePath);
	return {{QStringLiteral("path"), file.relativePath}, {QStringLiteral("name"), info.fileName()},
		{QStringLiteral("folder"), info.path()}, {QStringLiteral("ext"), info.suffix().toLower()},
		{QStringLiteral("size"), QString::number(file.sizeBytes)}, {QStringLiteral("language"), file.languageId}, {QStringLiteral("kind"), file.kind}};
}

CodeFilesResult listCodeFiles(const CodeFilesRequest& request)
{
	CodeFilesResult result;
	result.rootPath = request.rootPath.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(request.rootPath).absoluteFilePath());
	const QFileInfo root(result.rootPath);
	const QString canonical = root.canonicalFilePath();
	if (request.rootPath.trimmed().isEmpty() || !root.isDir() || !root.isReadable() || root.isSymLink() || root.isJunction() || canonical.isEmpty()) {
		result.complete = false;
		result.state = OperationState::Failed;
		result.error = QCoreApplication::translate("SlopStudioCodeFiles", "The project root must be a readable directory, not a link.");
		return result;
	}
	const int maxFiles = std::clamp(request.maxFiles, 1, 20000);
	const int maxEntries = std::clamp(request.maxEntries, 1, 100000);
	const auto cancel = [&]() {
		if (request.isCancelled && request.isCancelled()) { result.cancelled = true; result.complete = false; }
		return result.cancelled;
	};
	const auto warn = [&](const QString& message) {
		result.complete = false;
		if (result.warnings.size() < 32 && !result.warnings.contains(message)) { result.warnings << message; }
	};
	const auto inside = [&](const QString& path) {
		if (path.isEmpty()) { return false; }
		const QString relative = QDir(canonical).relativeFilePath(path);
		return !QDir::isAbsolutePath(relative) && relative != QStringLiteral("..") && !relative.startsWith(QStringLiteral("../"));
	};
	const QStringList excludedPaths = projectExcludedDirectoryPaths(result.rootPath);
	bool stopped = false;
	QStringList pending {result.rootPath};
	while (!pending.isEmpty() && !stopped && !cancel()) {
		const QString directory = pending.takeLast();
		const QFileInfo info(directory);
		if (info.isSymLink() || info.isJunction()) { ++result.linksExcluded; continue; }
		if (!info.isDir() || !info.isReadable() || !inside(info.canonicalFilePath())) {
			warn(QCoreApplication::translate("SlopStudioCodeFiles", "Some folders were unavailable while listing project files. Refresh to try again."));
			continue;
		}
		QDirIterator iterator(directory, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
		while (iterator.hasNext() && !cancel()) {
			if (result.entriesVisited >= maxEntries) {
				warn(QCoreApplication::translate("SlopStudioCodeFiles", "The project file list reached its %1 directory-entry limit.").arg(maxEntries));
				stopped = true; break;
			}
			iterator.next();
			++result.entriesVisited;
			const QFileInfo entry = iterator.fileInfo();
			if (entry.isSymLink() || entry.isJunction()) { ++result.linksExcluded; }
			else if (entry.isDir()) {
				if (isExcludedProjectDirectory(entry.filePath(), excludedPaths)) { ++result.directoriesExcluded; }
				else { pending << entry.filePath(); }
			} else if (entry.isFile() && (request.includeAssets ? !projectFileKindId(entry.fileName()).isEmpty() : isCodeFileCandidate(entry.fileName()))) {
				if (!inside(entry.canonicalFilePath())) {
					warn(QCoreApplication::translate("SlopStudioCodeFiles", "A project file changed location during the scan and was skipped."));
				} else if (result.files.size() >= maxFiles) {
					warn(QCoreApplication::translate("SlopStudioCodeFiles", "The project file list reached its %1 file limit. More files may exist.").arg(maxFiles));
					stopped = true; break;
				} else {
					const QString path = entry.absoluteFilePath();
					result.files.push_back({path, QDir(result.rootPath).relativeFilePath(path), isCodeFileCandidate(path) ? codeFileLanguageId(path) : QString(), entry.size(), projectFileKindId(path)});
				}
			}
			if (request.progress) { request.progress(int(result.files.size()), result.entriesVisited); }
		}
	}
	cancel();
	std::sort(result.files.begin(), result.files.end(), [](const auto& a, const auto& b) { return a.relativePath < b.relativePath; });
	result.state = result.cancelled ? OperationState::Cancelled : result.complete ? OperationState::Completed : OperationState::Warning;
	return result;
}

} // namespace slopstudio
