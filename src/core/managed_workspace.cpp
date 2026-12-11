#include "core/managed_workspace.h"

#include "core/asset_formats.h"
#include "core/level_game_packs.h"
#include "core/package_archive.h"
#include "core/project_content.h"
#include "core/studio_settings.h"
#include "core/workspace_document.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr qint64 kMaximumMetadataBytes = 4ll * 1024 * 1024;
constexpr qint64 kMaximumSnapshotsIndexBytes = 32ll * 1024 * 1024;
constexpr qint64 kMaximumSnapshotFileBytes = 256ll * 1024 * 1024;
constexpr qsizetype kMaximumContentFiles = 50000;
constexpr qsizetype kMaximumIncorporateFiles = 5000;
constexpr qint64 kMaximumIncorporateBytes = 2ll * 1024 * 1024 * 1024;
constexpr qint64 kLicenseScanMaxBytes = 16384;

constexpr auto kWorkspaceFileName = "workspace.json";
constexpr auto kAttributionsFileName = "attributions.json";
constexpr auto kCreditsFileName = "CREDITS.txt";
constexpr auto kSnapshotsDirName = ".snapshots";
constexpr auto kSnapshotsIndexName = "snapshots.json";
constexpr auto kSnapshotsObjectsDir = "objects";
constexpr auto kContentDirName = "content";
constexpr auto kReleasesDirName = "releases";

QString foldedKey(const QString& text)
{
	QString normalized = text.trimmed();
	normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
	return normalized.toCaseFolded();
}

bool validWorkspaceId(const QString& id)
{
	if (id.isEmpty() || id.size() > 96 || id.startsWith(QLatin1Char('.')) || id.startsWith(QLatin1Char('-'))) {
		return false;
	}
	for (const QChar ch : id) {
		const bool ok = (ch >= QLatin1Char('a') && ch <= QLatin1Char('z'))
			|| (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))
			|| ch == QLatin1Char('-') || ch == QLatin1Char('_');
		if (!ok) {
			return false;
		}
	}
	return true;
}

QString slugifyWorkspaceId(const QString& name)
{
	QString slug = releaseSlug(name);
	if (slug.isEmpty()) {
		slug = QStringLiteral("workspace");
	}
	while (slug.startsWith(QLatin1Char('-')) || slug.startsWith(QLatin1Char('_'))) {
		slug.remove(0, 1);
	}
	if (slug.isEmpty()) {
		slug = QStringLiteral("workspace");
	}
	return slug.left(64);
}

QString allocateWorkspaceId(const QString& preferredName)
{
	const QString base = slugifyWorkspaceId(preferredName);
	const QDir root(managedWorkspacesDirectory());
	if (!root.exists(base)) {
		return base;
	}
	for (int suffix = 2; suffix < 10000; ++suffix) {
		const QString candidate = QStringLiteral("%1-%2").arg(base).arg(suffix);
		if (!root.exists(candidate)) {
			return candidate;
		}
	}
	return base + QLatin1Char('-') + QString::number(QDateTime::currentMSecsSinceEpoch());
}

bool writeAtomicBytes(const QString& path, const QByteArray& bytes, QString* error)
{
	const QFileInfo info(path);
	if (!QDir().mkpath(info.absolutePath())) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to create directory for %1.").arg(QDir::toNativeSeparators(path));
		}
		return false;
	}
	QSaveFile file(path);
	file.setDirectWriteFallback(false);
	if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to save %1: %2")
				.arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	return true;
}

bool readBoundedFile(const QString& path, qint64 maxBytes, QByteArray* out, QString* error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to open %1: %2")
				.arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	if (file.size() > maxBytes) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "%1 exceeds the size limit.").arg(QDir::toNativeSeparators(path));
		}
		return false;
	}
	const QByteArray data = file.read(maxBytes + 1);
	if (file.error() != QFile::NoError || data.size() > maxBytes) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to read %1.").arg(QDir::toNativeSeparators(path));
		}
		return false;
	}
	*out = data;
	return true;
}

bool hashFileSha256(const QString& path, QString* hexOut, qint64* sizeOut, QString* error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to read %1: %2")
				.arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	QCryptographicHash hash(QCryptographicHash::Sha256);
	qint64 total = 0;
	QByteArray buffer(64 * 1024, Qt::Uninitialized);
	while (!file.atEnd()) {
		const qint64 count = file.read(buffer.data(), buffer.size());
		if (count < 0) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Error reading %1.").arg(QDir::toNativeSeparators(path));
			}
			return false;
		}
		if (count > 0) {
			hash.addData(QByteArrayView(buffer.constData(), count));
			total += count;
		}
	}
	if (hexOut) {
		*hexOut = QString::fromLatin1(hash.result().toHex());
	}
	if (sizeOut) {
		*sizeOut = total;
	}
	return true;
}

QJsonArray stringArray(const QStringList& list)
{
	QJsonArray arr;
	for (const QString& s : list) {
		arr.append(s);
	}
	return arr;
}

QStringList parseStringArray(const QJsonValue& value, int maxCount = 512)
{
	QStringList out;
	if (!value.isArray()) {
		return out;
	}
	const QJsonArray arr = value.toArray();
	for (qsizetype i = 0; i < arr.size() && out.size() < maxCount; ++i) {
		const QString item = arr.at(i).toString().trimmed();
		if (!item.isEmpty() && !out.contains(item)) {
			out << item;
		}
	}
	return out;
}

void populateDerivedPaths(ManagedWorkspace* ws, const QString& rootDir)
{
	const QString cleanRoot = QDir::cleanPath(QFileInfo(rootDir).absoluteFilePath());
	ws->rootPath = cleanRoot;
	ws->contentPath = QDir(cleanRoot).filePath(QString::fromLatin1(kContentDirName));
	ws->snapshotsPath = QDir(cleanRoot).filePath(QString::fromLatin1(kSnapshotsDirName));
	ws->releasesPath = QDir(cleanRoot).filePath(QString::fromLatin1(kReleasesDirName));
}

QString resolveWorkspaceRoot(const QString& workspaceIdOrPath)
{
	const QString trimmed = workspaceIdOrPath.trimmed();
	if (trimmed.isEmpty()) {
		return {};
	}
	const QFileInfo info(trimmed);
	if (info.isFile() && info.fileName().compare(QString::fromLatin1(kWorkspaceFileName), Qt::CaseInsensitive) == 0) {
		return QDir::cleanPath(info.absolutePath());
	}
	if (info.isDir() && QFileInfo::exists(QDir(info.absoluteFilePath()).filePath(QString::fromLatin1(kWorkspaceFileName)))) {
		return QDir::cleanPath(info.absoluteFilePath());
	}
	if (validWorkspaceId(trimmed)) {
		return QDir::cleanPath(QDir(managedWorkspacesDirectory()).filePath(trimmed));
	}
	return QDir::cleanPath(info.absoluteFilePath());
}

QJsonObject sessionToJson(const WorkspaceSessionState& session)
{
	QJsonObject obj;
	obj.insert(QStringLiteral("activeModule"), session.activeModule.isEmpty() ? QStringLiteral("workspace") : session.activeModule);
	obj.insert(QStringLiteral("mapPath"), session.mapPath);
	obj.insert(QStringLiteral("mapName"), session.mapName);
	obj.insert(QStringLiteral("codeFiles"), stringArray(session.codeFiles));
	obj.insert(QStringLiteral("currentCodeFile"), session.currentCodeFile);
	obj.insert(QStringLiteral("secondCodeFiles"), stringArray(session.secondCodeFiles));
	obj.insert(QStringLiteral("currentSecondCodeFile"), session.currentSecondCodeFile);
	obj.insert(QStringLiteral("activeCodeGroup"), session.activeCodeGroup == 1 ? 1 : 0);
	obj.insert(QStringLiteral("modelSources"), stringArray(session.modelSources));
	obj.insert(QStringLiteral("textureSources"), stringArray(session.textureSources));
	obj.insert(QStringLiteral("audioSources"), stringArray(session.audioSources));
	obj.insert(QStringLiteral("assetSelections"), session.assetSelections);
	obj.insert(QStringLiteral("recentTextures"), stringArray(session.recentTextures));
	return obj;
}

WorkspaceSessionState sessionFromJson(const QJsonObject& obj)
{
	WorkspaceSessionState s;
	const QString mod = obj.value(QStringLiteral("activeModule")).toString().trimmed();
	s.activeModule = workspaceModuleIds().contains(mod) ? mod : QStringLiteral("workspace");
	s.mapPath = obj.value(QStringLiteral("mapPath")).toString().trimmed();
	s.mapName = obj.value(QStringLiteral("mapName")).toString().trimmed();
	s.codeFiles = parseStringArray(obj.value(QStringLiteral("codeFiles")), 128);
	s.currentCodeFile = obj.value(QStringLiteral("currentCodeFile")).toString().trimmed();
	if (!s.currentCodeFile.isEmpty() && !s.codeFiles.contains(s.currentCodeFile)) {
		s.currentCodeFile = s.codeFiles.isEmpty() ? QString() : s.codeFiles.first();
	}
	s.secondCodeFiles = parseStringArray(obj.value(QStringLiteral("secondCodeFiles")), 128);
	s.currentSecondCodeFile = obj.value(QStringLiteral("currentSecondCodeFile")).toString().trimmed();
	if (!s.currentSecondCodeFile.isEmpty() && !s.secondCodeFiles.contains(s.currentSecondCodeFile)) {
		s.currentSecondCodeFile = s.secondCodeFiles.isEmpty() ? QString() : s.secondCodeFiles.first();
	}
	s.activeCodeGroup = obj.value(QStringLiteral("activeCodeGroup")).toInt(0) == 1 ? 1 : 0;
	s.modelSources = parseStringArray(obj.value(QStringLiteral("modelSources")), 32);
	s.textureSources = parseStringArray(obj.value(QStringLiteral("textureSources")), 32);
	s.audioSources = parseStringArray(obj.value(QStringLiteral("audioSources")), 32);
	if (obj.value(QStringLiteral("assetSelections")).isObject()) {
		s.assetSelections = obj.value(QStringLiteral("assetSelections")).toObject();
	}
	s.recentTextures = parseStringArray(obj.value(QStringLiteral("recentTextures")), 48);
	return s;
}

QJsonObject settingsToJson(const WorkspaceStudioSettings& settings)
{
	QJsonObject obj;
	obj.insert(QStringLiteral("editorProfileId"), settings.editorProfileId);
	obj.insert(QStringLiteral("paletteId"), settings.paletteId);
	obj.insert(QStringLiteral("compilerProfileId"), settings.compilerProfileId);
	obj.insert(QStringLiteral("levelViewLayout"), settings.levelViewLayout);
	obj.insert(QStringLiteral("levelGridSize"), settings.levelGridSize);
	if (settings.levelGridSnapSet) {
		obj.insert(QStringLiteral("levelGridSnap"), settings.levelGridSnap);
	}
	if (settings.levelTextureLockSet) {
		obj.insert(QStringLiteral("levelTextureLock"), settings.levelTextureLock);
	}
	if (settings.levelTextureScaleLockSet) {
		obj.insert(QStringLiteral("levelTextureScaleLock"), settings.levelTextureScaleLock);
	}
	obj.insert(QStringLiteral("levelAssetScope"), workspaceAssetScopeId(settings.levelAssetScope));
	if (settings.aiFreeModeSet) {
		obj.insert(QStringLiteral("aiFreeMode"), settings.aiFreeMode);
	}
	return obj;
}

WorkspaceStudioSettings settingsFromJson(const QJsonObject& obj, bool standalone)
{
	WorkspaceStudioSettings s;
	s.editorProfileId = obj.value(QStringLiteral("editorProfileId")).toString().trimmed();
	s.paletteId = obj.value(QStringLiteral("paletteId")).toString().trimmed();
	s.compilerProfileId = obj.value(QStringLiteral("compilerProfileId")).toString().trimmed();
	s.levelViewLayout = obj.value(QStringLiteral("levelViewLayout")).toString().trimmed();
	s.levelGridSize = obj.value(QStringLiteral("levelGridSize")).toDouble(0.0);
	if (obj.contains(QStringLiteral("levelGridSnap")) && obj.value(QStringLiteral("levelGridSnap")).isBool()) {
		s.levelGridSnapSet = true;
		s.levelGridSnap = obj.value(QStringLiteral("levelGridSnap")).toBool(true);
	}
	if (obj.contains(QStringLiteral("levelTextureLock")) && obj.value(QStringLiteral("levelTextureLock")).isBool()) {
		s.levelTextureLockSet = true;
		s.levelTextureLock = obj.value(QStringLiteral("levelTextureLock")).toBool(false);
	}
	if (obj.contains(QStringLiteral("levelTextureScaleLock")) && obj.value(QStringLiteral("levelTextureScaleLock")).isBool()) {
		s.levelTextureScaleLockSet = true;
		s.levelTextureScaleLock = obj.value(QStringLiteral("levelTextureScaleLock")).toBool(false);
	}
	bool scopeOk = false;
	const WorkspaceAssetScope parsedScope = workspaceAssetScopeFromId(obj.value(QStringLiteral("levelAssetScope")).toString(), &scopeOk);
	s.levelAssetScope = standalone ? WorkspaceAssetScope::WorkspaceOnly : (scopeOk ? parsedScope : WorkspaceAssetScope::WorkspaceAndGame);
	if (obj.contains(QStringLiteral("aiFreeMode")) && obj.value(QStringLiteral("aiFreeMode")).isBool()) {
		s.aiFreeModeSet = true;
		s.aiFreeMode = obj.value(QStringLiteral("aiFreeMode")).toBool(false);
	}
	return s;
}

bool isSkippedWorkspaceContentFile(const QString& relativePath)
{
	const QString lower = relativePath.toLower();
	if (lower.startsWith(QStringLiteral(".slopstudio/"))
		|| lower.startsWith(QStringLiteral(".vibestudio/"))
		|| lower.startsWith(QStringLiteral(".git/"))
		|| lower.startsWith(QStringLiteral(".snapshots/"))
		|| lower.endsWith(QStringLiteral(".bak"))
		|| lower.endsWith(QStringLiteral(".lock"))) {
		return true;
	}
	const QString fileName = QFileInfo(lower).fileName();
	if (fileName == QStringLiteral(".ds_store") || fileName == QStringLiteral("thumbs.db") || fileName == QStringLiteral("desktop.ini")) {
		return true;
	}
	return false;
}

QString snapshotBlobPath(const ManagedWorkspace& workspace, const QString& sha256)
{
	const QString clean = sha256.trimmed().toLower();
	if (clean.size() < 4) {
		return {};
	}
	return QDir(workspace.snapshotsPath).filePath(QStringLiteral("%1/%2/%3")
		.arg(QString::fromLatin1(kSnapshotsObjectsDir), clean.left(2), clean));
}

bool writeSnapshotBlob(const ManagedWorkspace& workspace, const QByteArray& rawBytes, QString* sha256Out, QString* error)
{
	const QString hex = QString::fromLatin1(QCryptographicHash::hash(rawBytes, QCryptographicHash::Sha256).toHex());
	const QString path = snapshotBlobPath(workspace, hex);
	if (QFileInfo::exists(path)) {
		if (sha256Out) {
			*sha256Out = hex;
		}
		return true;
	}
	const QByteArray compressed = qCompress(rawBytes, 6);
	if (!writeAtomicBytes(path, compressed, error)) {
		return false;
	}
	if (sha256Out) {
		*sha256Out = hex;
	}
	return true;
}

bool readSnapshotBlob(const ManagedWorkspace& workspace, const QString& expectedSha256, QByteArray* rawOut, QString* error)
{
	const QString path = snapshotBlobPath(workspace, expectedSha256);
	QByteArray compressed;
	if (!readBoundedFile(path, kMaximumSnapshotFileBytes, &compressed, error)) {
		return false;
	}
	const QByteArray uncompressed = qUncompress(compressed);
	// qUncompress returns empty on corruption, except for genuinely 0-byte input (which compresses to 4 zero length bytes + zlib header).
	const QString actualHex = QString::fromLatin1(QCryptographicHash::hash(uncompressed, QCryptographicHash::Sha256).toHex());
	if (actualHex.compare(expectedSha256, Qt::CaseInsensitive) != 0) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Save point object %1 failed integrity verification.")
				.arg(expectedSha256.left(12));
		}
		return false;
	}
	if (rawOut) {
		*rawOut = uncompressed;
	}
	return true;
}

bool collectLiveContentFiles(const ManagedWorkspace& workspace, QVector<QPair<QString, QString>>* out, QStringList* warnings = nullptr)
{
	out->clear();
	const QDir root(workspace.contentPath);
	if (!root.exists()) {
		return true;
	}
	QSet<QString> seen;
	QDirIterator it(workspace.contentPath, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString absPath = it.next();
		const QString rel = QDir::fromNativeSeparators(root.relativeFilePath(absPath));
		if (isSkippedWorkspaceContentFile(rel)) {
			continue;
		}
		const QStringList parts = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
		bool skipDir = false;
		for (int i = 0; i + 1 < parts.size(); ++i) {
			if (isProjectNonContentFolderName(parts.at(i))) {
				skipDir = true;
				break;
			}
		}
		if (skipDir) {
			continue;
		}
		const PackageVirtualPath vp = normalizePackageVirtualPath(rel, false);
		if (!vp.isSafe()) {
			if (warnings) {
				*warnings << QCoreApplication::translate("SlopStudioManagedWorkspace", "Skipped unsafe path %1.").arg(rel);
			}
			continue;
		}
		const QString key = foldedKey(vp.normalizedPath);
		if (seen.contains(key)) {
			continue;
		}
		if (out->size() >= kMaximumContentFiles) {
			if (warnings) {
				*warnings << QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace file limit reached; remaining files were not listed.");
			}
			break;
		}
		seen.insert(key);
		out->push_back({vp.normalizedPath, QDir::cleanPath(absPath)});
	}
	std::sort(out->begin(), out->end(), [](const auto& a, const auto& b) {
		return a.first.compare(b.first, Qt::CaseInsensitive) < 0;
	});
	return true;
}

QString detectLicenseHintNearPath(const QString& sourcePath)
{
	const QFileInfo info(sourcePath);
	QStringList dirsToScan;
	dirsToScan << info.absolutePath();
	QDir parent(info.absolutePath());
	if (parent.cdUp()) {
		dirsToScan << parent.absolutePath();
	}
	static const QStringList kLicenseNames {
		QStringLiteral("LICENSE"), QStringLiteral("LICENSE.txt"), QStringLiteral("LICENSE.md"),
		QStringLiteral("LICENCE"), QStringLiteral("LICENCE.txt"), QStringLiteral("LICENCE.md"),
		QStringLiteral("COPYING"), QStringLiteral("COPYING.txt"),
		QStringLiteral("CREDITS"), QStringLiteral("CREDITS.txt"), QStringLiteral("CREDITS.md"),
		QStringLiteral("README.txt"), QStringLiteral("README.md"),
	};
	for (const QString& dirPath : dirsToScan) {
		const QDir dir(dirPath);
		const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Readable);
		for (const QFileInfo& candidate : entries) {
			bool matchedName = false;
			for (const QString& pattern : kLicenseNames) {
				if (candidate.fileName().compare(pattern, Qt::CaseInsensitive) == 0) {
					matchedName = true;
					break;
				}
			}
			if (!matchedName) {
				continue;
			}
			QFile file(candidate.absoluteFilePath());
			if (!file.open(QIODevice::ReadOnly)) {
				continue;
			}
			const QString sample = QString::fromUtf8(file.read(kLicenseScanMaxBytes));
			const QString upper = sample.toUpper();
			QString detected;
			if (upper.contains(QStringLiteral("CC0")) || upper.contains(QStringLiteral("CREATIVE COMMONS ZERO")) || upper.contains(QStringLiteral("PUBLIC DOMAIN"))) {
				detected = QStringLiteral("CC0 / Public Domain");
			} else if (upper.contains(QStringLiteral("CC-BY-SA")) || upper.contains(QStringLiteral("CC BY-SA")) || upper.contains(QStringLiteral("ATTRIBUTION-SHAREALIKE"))) {
				detected = QStringLiteral("CC-BY-SA");
			} else if (upper.contains(QStringLiteral("CC-BY")) || upper.contains(QStringLiteral("CC BY")) || upper.contains(QStringLiteral("CREATIVE COMMONS ATTRIBUTION"))) {
				detected = QStringLiteral("CC-BY");
			} else if (upper.contains(QStringLiteral("MIT LICENSE")) || upper.contains(QStringLiteral("PERMISSION IS HEREBY GRANTED, FREE OF CHARGE"))) {
				detected = QStringLiteral("MIT");
			} else if (upper.contains(QStringLiteral("GNU GENERAL PUBLIC LICENSE")) || upper.contains(QStringLiteral("GPL"))) {
				detected = QStringLiteral("GPL");
			} else if (upper.contains(QStringLiteral("BSD"))) {
				detected = QStringLiteral("BSD");
			}
			if (!detected.isEmpty()) {
				return QCoreApplication::translate("SlopStudioManagedWorkspace", "Found %1 mentioning %2").arg(candidate.fileName(), detected);
			}
			return QCoreApplication::translate("SlopStudioManagedWorkspace", "Found adjacent %1").arg(candidate.fileName());
		}
	}
	return {};
}

bool isKnownGameRootSubfolder(const QString& folder)
{
	static const QSet<QString> roots {
		QStringLiteral("maps"), QStringLiteral("textures"), QStringLiteral("models"),
		QStringLiteral("sound"), QStringLiteral("sounds"), QStringLiteral("music"),
		QStringLiteral("scripts"), QStringLiteral("script"), QStringLiteral("materials"),
		QStringLiteral("prefabs"), QStringLiteral("sprites"), QStringLiteral("gfx"),
		QStringLiteral("env"), QStringLiteral("progs"), QStringLiteral("video"),
		QStringLiteral("effects"), QStringLiteral("fx"), QStringLiteral("fonts"),
		QStringLiteral("levelshots"), QStringLiteral("pics"), QStringLiteral("graphics"),
		QStringLiteral("assets"), QStringLiteral("def"), QStringLiteral("skins"),
	};
	const QString first = folder.section(QLatin1Char('/'), 0, 0).toLower();
	return roots.contains(first);
}

QString defaultCategoryFolderForFile(const QString& sourcePath, const QString& gameKey)
{
	const QString lower = QFileInfo(sourcePath).fileName().toLower();
	const QString ext = QFileInfo(lower).suffix();
	const bool idTech4 = gameDefinitionForKey(gameKey).engineFamily == GameEngineFamily::IdTech4;
	const bool idTech1 = gameDefinitionForKey(gameKey).engineFamily == GameEngineFamily::IdTech1;

	if (ext == QStringLiteral("map") || ext == QStringLiteral("bsp") || ext == QStringLiteral("wad") || ext == QStringLiteral("pk3")
		|| ext == QStringLiteral("pk4") || ext == QStringLiteral("pak")) {
		return QStringLiteral("maps");
	}
	if (ext == QStringLiteral("vprefab")) {
		return QStringLiteral("prefabs");
	}
	if (ext == QStringLiteral("shader") || ext == QStringLiteral("mtr") || ext == QStringLiteral("fx") || ext == QStringLiteral("efx")
		|| ext == QStringLiteral("prt") || ext == QStringLiteral("particle")) {
		if (ext == QStringLiteral("mtr") || idTech4) {
			return QStringLiteral("materials");
		}
		return QStringLiteral("scripts");
	}
	if (lower.endsWith(QStringLiteral(".mesh.json")) || lower.endsWith(QStringLiteral(".model.json")) || lower.endsWith(QStringLiteral(".assembly.json"))) {
		return QStringLiteral("models");
	}
	if (ext == QStringLiteral("vtexture")) {
		return QStringLiteral("textures");
	}
	if (ext == QStringLiteral("vsaudio")) {
		return idTech1 ? QStringLiteral("sounds") : QStringLiteral("sound");
	}
	const AssetPreviewKind kind = assetPreviewKindForPath(sourcePath);
	switch (kind) {
	case AssetPreviewKind::Image:
		return idTech1 ? QStringLiteral("graphics") : QStringLiteral("textures");
	case AssetPreviewKind::Model:
		return QStringLiteral("models");
	case AssetPreviewKind::Audio:
		return idTech1 ? QStringLiteral("sounds") : QStringLiteral("sound");
	case AssetPreviewKind::Text:
		return idTech4 ? QStringLiteral("script") : QStringLiteral("scripts");
	default:
		break;
	}
	return QStringLiteral("assets");
}

void createStarterFolders(const ManagedWorkspace& workspace)
{
	const QDir content(workspace.contentPath);
	content.mkpath(QStringLiteral("."));
	const GameEngineFamily family = gameDefinitionForKey(workspace.gameKey).engineFamily;
	if (family == GameEngineFamily::IdTech1) {
		for (const QString& dir : {QStringLiteral("maps"), QStringLiteral("graphics"), QStringLiteral("sounds"), QStringLiteral("scripts")}) {
			content.mkpath(dir);
		}
	} else if (family == GameEngineFamily::IdTech4) {
		for (const QString& dir : {QStringLiteral("maps"), QStringLiteral("materials"), QStringLiteral("textures"), QStringLiteral("models"),
				 QStringLiteral("sound"), QStringLiteral("script")}) {
			content.mkpath(dir);
		}
	} else {
		for (const QString& dir : {QStringLiteral("maps"), QStringLiteral("textures"), QStringLiteral("models"), QStringLiteral("sound"),
				 QStringLiteral("scripts")}) {
			content.mkpath(dir);
		}
	}
}

bool saveSnapshotsIndex(const ManagedWorkspace& workspace, const QVector<WorkspaceSnapshot>& snapshots, QString* error)
{
	QJsonArray arr;
	for (const WorkspaceSnapshot& snap : snapshots) {
		arr.append(workspaceSnapshotJson(snap));
	}
	QJsonObject root;
	root.insert(QStringLiteral("format"), QStringLiteral("slopstudio-workspace-snapshots"));
	root.insert(QStringLiteral("version"), 1);
	root.insert(QStringLiteral("snapshots"), arr);
	const QString indexPath = QDir(workspace.snapshotsPath).filePath(QString::fromLatin1(kSnapshotsIndexName));
	return writeAtomicBytes(indexPath, QJsonDocument(root).toJson(QJsonDocument::Indented), error);
}

void garbageCollectSnapshotBlobs(const ManagedWorkspace& workspace, const QVector<WorkspaceSnapshot>& snapshots)
{
	QSet<QString> referenced;
	for (const WorkspaceSnapshot& snap : snapshots) {
		if (!snap.attributionsSha256.isEmpty()) {
			referenced.insert(snap.attributionsSha256.toLower());
		}
		for (const WorkspaceSnapshotFile& file : snap.files) {
			if (!file.sha256.isEmpty()) {
				referenced.insert(file.sha256.toLower());
			}
		}
	}
	const QString objectsRoot = QDir(workspace.snapshotsPath).filePath(QString::fromLatin1(kSnapshotsObjectsDir));
	if (!QFileInfo(objectsRoot).isDir()) {
		return;
	}
	QDirIterator it(objectsRoot, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString absPath = it.next();
		const QString name = QFileInfo(absPath).fileName().toLower();
		if (!referenced.contains(name)) {
			QFile::remove(absPath);
		}
	}
}

void pruneEmptyDirectoriesUnder(const QString& rootDir)
{
	QDir root(rootDir);
	if (!root.exists()) {
		return;
	}
	QStringList dirs;
	QDirIterator it(rootDir, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString dirPath = it.next();
		const QString rel = QDir::fromNativeSeparators(root.relativeFilePath(dirPath));
		if (rel.startsWith(QStringLiteral(".slopstudio")) || rel.startsWith(QStringLiteral(".git"))) {
			continue;
		}
		dirs << dirPath;
	}
	// Remove deepest directories first.
	std::sort(dirs.begin(), dirs.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
	for (const QString& dirPath : dirs) {
		QDir dir(dirPath);
		if (dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden).isEmpty()) {
			dir.rmdir(QStringLiteral("."));
		}
	}
}

} // namespace

QString workspaceAssetScopeId(WorkspaceAssetScope scope)
{
	switch (scope) {
	case WorkspaceAssetScope::WorkspaceOnly:
		return QStringLiteral("workspace");
	case WorkspaceAssetScope::WorkspaceAndGame:
		return QStringLiteral("workspace+game");
	case WorkspaceAssetScope::GameOnly:
		return QStringLiteral("game");
	}
	return QStringLiteral("workspace+game");
}

WorkspaceAssetScope workspaceAssetScopeFromId(const QString& id, bool* ok)
{
	const QString clean = id.trimmed().toLower();
	if (clean == QStringLiteral("workspace") || clean == QStringLiteral("workspace-only")) {
		if (ok) { *ok = true; }
		return WorkspaceAssetScope::WorkspaceOnly;
	}
	if (clean == QStringLiteral("workspace+game") || clean == QStringLiteral("workspace-and-game") || clean == QStringLiteral("all")) {
		if (ok) { *ok = true; }
		return WorkspaceAssetScope::WorkspaceAndGame;
	}
	if (clean == QStringLiteral("game") || clean == QStringLiteral("game-only") || clean == QStringLiteral("retail")) {
		if (ok) { *ok = true; }
		return WorkspaceAssetScope::GameOnly;
	}
	if (ok) { *ok = false; }
	return WorkspaceAssetScope::WorkspaceAndGame;
}

QString workspaceAssetScopeDisplayName(WorkspaceAssetScope scope)
{
	switch (scope) {
	case WorkspaceAssetScope::WorkspaceOnly:
		return QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace Only");
	case WorkspaceAssetScope::WorkspaceAndGame:
		return QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace + Game");
	case WorkspaceAssetScope::GameOnly:
		return QCoreApplication::translate("SlopStudioManagedWorkspace", "Game Content Only");
	}
	return QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace + Game");
}

QString workspaceAttributionStatusId(WorkspaceAttributionStatus status)
{
	switch (status) {
	case WorkspaceAttributionStatus::Original:
		return QStringLiteral("original");
	case WorkspaceAttributionStatus::NeedsReview:
		return QStringLiteral("needs-review");
	case WorkspaceAttributionStatus::Verified:
		return QStringLiteral("verified");
	}
	return QStringLiteral("needs-review");
}

WorkspaceAttributionStatus workspaceAttributionStatusFromId(const QString& id, bool* ok)
{
	const QString clean = id.trimmed().toLower();
	if (clean == QStringLiteral("original") || clean == QStringLiteral("own")) {
		if (ok) { *ok = true; }
		return WorkspaceAttributionStatus::Original;
	}
	if (clean == QStringLiteral("needs-review") || clean == QStringLiteral("review") || clean == QStringLiteral("pending")) {
		if (ok) { *ok = true; }
		return WorkspaceAttributionStatus::NeedsReview;
	}
	if (clean == QStringLiteral("verified") || clean == QStringLiteral("credited")) {
		if (ok) { *ok = true; }
		return WorkspaceAttributionStatus::Verified;
	}
	if (ok) { *ok = false; }
	return WorkspaceAttributionStatus::NeedsReview;
}

QString workspaceAttributionStatusDisplayName(WorkspaceAttributionStatus status)
{
	switch (status) {
	case WorkspaceAttributionStatus::Original:
		return QCoreApplication::translate("SlopStudioManagedWorkspace", "Original");
	case WorkspaceAttributionStatus::NeedsReview:
		return QCoreApplication::translate("SlopStudioManagedWorkspace", "Needs Credits");
	case WorkspaceAttributionStatus::Verified:
		return QCoreApplication::translate("SlopStudioManagedWorkspace", "Verified");
	}
	return QCoreApplication::translate("SlopStudioManagedWorkspace", "Needs Credits");
}

const WorkspaceAttributionEntry* WorkspaceAttributionLedger::find(const QString& virtualPath) const
{
	const QString target = foldedKey(virtualPath);
	for (const WorkspaceAttributionEntry& entry : entries) {
		if (foldedKey(entry.virtualPath) == target) {
			return &entry;
		}
	}
	return nullptr;
}

WorkspaceAttributionEntry* WorkspaceAttributionLedger::find(const QString& virtualPath)
{
	const QString target = foldedKey(virtualPath);
	for (WorkspaceAttributionEntry& entry : entries) {
		if (foldedKey(entry.virtualPath) == target) {
			return &entry;
		}
	}
	return nullptr;
}

int WorkspaceAttributionLedger::needsReviewCount() const
{
	int count = 0;
	for (const WorkspaceAttributionEntry& entry : entries) {
		if (entry.status == WorkspaceAttributionStatus::NeedsReview) {
			++count;
		}
	}
	return count;
}

int WorkspaceAttributionLedger::verifiedCount() const
{
	int count = 0;
	for (const WorkspaceAttributionEntry& entry : entries) {
		if (entry.status == WorkspaceAttributionStatus::Verified) {
			++count;
		}
	}
	return count;
}

int WorkspaceAttributionLedger::originalCount() const
{
	int count = 0;
	for (const WorkspaceAttributionEntry& entry : entries) {
		if (entry.status == WorkspaceAttributionStatus::Original) {
			++count;
		}
	}
	return count;
}

QVector<WorkspaceAttributionEntry> WorkspaceAttributionLedger::pendingEntries() const
{
	QVector<WorkspaceAttributionEntry> result;
	for (const WorkspaceAttributionEntry& entry : entries) {
		if (entry.status == WorkspaceAttributionStatus::NeedsReview) {
			result.push_back(entry);
		}
	}
	return result;
}

int WorkspaceWorkingDiff::addedCount() const
{
	int count = 0;
	for (const WorkspaceFileChange& change : changes) {
		if (change.kind == QLatin1String("added")) {
			++count;
		}
	}
	return count;
}

int WorkspaceWorkingDiff::modifiedCount() const
{
	int count = 0;
	for (const WorkspaceFileChange& change : changes) {
		if (change.kind == QLatin1String("modified")) {
			++count;
		}
	}
	return count;
}

int WorkspaceWorkingDiff::removedCount() const
{
	int count = 0;
	for (const WorkspaceFileChange& change : changes) {
		if (change.kind == QLatin1String("removed")) {
			++count;
		}
	}
	return count;
}

QString managedWorkspacesDirectory()
{
	const QString envOverride = qEnvironmentVariable("SLOPSTUDIO_WORKSPACES_DIR").trimmed();
	if (!envOverride.isEmpty()) {
		return QDir::cleanPath(QFileInfo(envOverride).absoluteFilePath());
	}
	const QString root = StudioSettings::overrideFilePath().isEmpty()
		? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
		: QFileInfo(StudioSettings::overrideFilePath()).absolutePath();
	return QDir::cleanPath(QDir(root).absoluteFilePath(QStringLiteral("workspaces")));
}

QString managedWorkspacePath(const QString& workspaceId)
{
	if (!validWorkspaceId(workspaceId)) {
		return {};
	}
	return QDir::cleanPath(QDir(managedWorkspacesDirectory()).absoluteFilePath(workspaceId));
}

QString gamePackIdForGameKey(const QString& gameKey)
{
	const QString normalized = normalizedGameKey(gameKey);
	if (normalized.isEmpty() || normalized == QStringLiteral("custom")) {
		return {};
	}
	for (const LevelGamePack& pack : builtinLevelGamePacks()) {
		if (pack.id.compare(normalized, Qt::CaseInsensitive) == 0) {
			return pack.id;
		}
	}
	for (const LevelGamePack& pack : builtinLevelGamePacks()) {
		if (normalizedGameKey(pack.gameKey) == normalized) {
			return pack.id;
		}
	}
	return {};
}

QStringList commonWorkspaceLicensePresets()
{
	return {
		QStringLiteral("Original / Own Work"),
		QStringLiteral("CC0 1.0 (Public Domain)"),
		QStringLiteral("CC-BY 4.0"),
		QStringLiteral("CC-BY-SA 4.0"),
		QStringLiteral("MIT"),
		QStringLiteral("BSD-3-Clause"),
		QStringLiteral("GPL-2.0-or-later"),
		QStringLiteral("Custom / See Notes"),
	};
}

bool createManagedWorkspace(const WorkspaceCreateRequest& request, const GameInstallationProfile* installation,
	ManagedWorkspace* out, QString* error)
{
	if (error) {
		error->clear();
	}
	const QString name = request.name.trimmed();
	if (name.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Give the workspace a name.");
		}
		return false;
	}
	const QString id = allocateWorkspaceId(name);
	const QString rootPath = managedWorkspacePath(id);
	if (rootPath.isEmpty() || !QDir().mkpath(rootPath)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to create workspace folder %1.")
				.arg(QDir::toNativeSeparators(rootPath));
		}
		return false;
	}

	ManagedWorkspace ws;
	ws.id = id;
	ws.name = name;
	ws.description = request.description.trimmed();
	ws.installationId = installation ? installation->id.trimmed() : request.installationId.trimmed();
	ws.gameKey = normalizedGameKey(installation && !installation->gameKey.isEmpty() ? installation->gameKey : request.gameKey);
	if (ws.gameKey.isEmpty()) {
		ws.gameKey = QStringLiteral("custom");
	}
	ws.gamePackId = request.gamePackId.trimmed();
	if (ws.gamePackId.isEmpty() && installation && !installation->gamePackId.trimmed().isEmpty()) {
		ws.gamePackId = installation->gamePackId.trimmed();
	}
	if (ws.gamePackId.isEmpty()) {
		ws.gamePackId = gamePackIdForGameKey(ws.gameKey);
	}
	QStringList requestedSelectedMods = request.selectedMods;
	if (requestedSelectedMods.isEmpty() && !request.standalone && installation && !installation->defaultModId.trimmed().isEmpty()) {
		requestedSelectedMods << installation->defaultModId.trimmed();
	}
	for (const QString& rawMod : std::as_const(requestedSelectedMods)) {
		const QString clean = rawMod.trimmed();
		if (!clean.isEmpty() && !ws.selectedMods.contains(clean, Qt::CaseInsensitive)) {
			ws.selectedMods << clean;
		}
	}
	if (!ws.gamePackId.isEmpty()) {
		const QVector<LevelModPack> availableMods = levelModPacksForGame(ws.gamePackId);
		const QStringList combinedRequests = request.modPackIds + ws.selectedMods;
		for (const QString& requestedMod : combinedRequests) {
			const QString cleanMod = requestedMod.trimmed();
			for (const LevelModPack& mod : availableMods) {
				if ((mod.id.compare(cleanMod, Qt::CaseInsensitive) == 0
						|| (!mod.modDirectory.isEmpty() && mod.modDirectory.compare(cleanMod, Qt::CaseInsensitive) == 0))
					&& !ws.modPackIds.contains(mod.id)) {
					ws.modPackIds << mod.id;
					if (ws.modDirectory.isEmpty() && !mod.modDirectory.isEmpty()) {
						ws.modDirectory = mod.modDirectory;
					}
					break;
				}
			}
		}
	}
	if (!request.modDirectory.trimmed().isEmpty()) {
		ws.modDirectory = request.modDirectory.trimmed();
	} else if (ws.modDirectory.isEmpty() && !ws.selectedMods.isEmpty()) {
		// Use the first folder-based selected mod as the default mod folder when not an archive file.
		const QString firstMod = ws.selectedMods.first();
		if (!firstMod.contains(QLatin1Char('.')) && !firstMod.contains(QLatin1Char('/'))) {
			ws.modDirectory = firstMod;
		}
	}
	ws.standalone = request.standalone;
	ws.settings.levelAssetScope = ws.standalone ? WorkspaceAssetScope::WorkspaceOnly : WorkspaceAssetScope::WorkspaceAndGame;
	if (installation && !installation->paletteId.isEmpty()) {
		ws.settings.paletteId = installation->paletteId;
	}
	if (installation && !installation->compilerProfileId.isEmpty()) {
		ws.settings.compilerProfileId = installation->compilerProfileId;
	}
	const QDateTime now = QDateTime::currentDateTimeUtc();
	ws.createdUtc = now;
	ws.updatedUtc = now;
	ws.lastOpenedUtc = now;
	populateDerivedPaths(&ws, rootPath);

	createStarterFolders(ws);
	QDir().mkpath(QDir(ws.snapshotsPath).filePath(QString::fromLatin1(kSnapshotsObjectsDir)));
	QDir().mkpath(ws.releasesPath);

	WorkspaceAttributionLedger ledger;
	if (!saveWorkspaceAttributions(ws, ledger, error)) {
		return false;
	}
	if (!syncManagedWorkspaceProjectManifest(ws, installation, error)) {
		return false;
	}
	if (!saveManagedWorkspace(ws, error)) {
		return false;
	}

	if (!request.importFromFolder.trimmed().isEmpty() && QFileInfo(request.importFromFolder.trimmed()).isDir()) {
		WorkspaceIncorporateOptions importOptions;
		importOptions.status = WorkspaceAttributionStatus::Original;
		importOptions.origin = QStringLiteral("imported-project");
		importOptions.notes = QCoreApplication::translate("SlopStudioManagedWorkspace", "Imported when creating the workspace.");
		importOptions.overwriteExisting = true;
		// Preserve exact folder layout from the source project root.
		const QDir srcRoot(request.importFromFolder.trimmed());
		QDirIterator it(srcRoot.absolutePath(), QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
		QVector<QPair<QString, QString>> files;
		while (it.hasNext() && files.size() < kMaximumIncorporateFiles) {
			const QString abs = it.next();
			const QString rel = QDir::fromNativeSeparators(srcRoot.relativeFilePath(abs));
			if (isSkippedWorkspaceContentFile(rel)) {
				continue;
			}
			const QStringList parts = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
			bool skip = false;
			for (int i = 0; i + 1 < parts.size(); ++i) {
				if (isProjectNonContentFolderName(parts.at(i)) || parts.at(i).compare(QStringLiteral("build"), Qt::CaseInsensitive) == 0
					|| parts.at(i).compare(QStringLiteral("releases"), Qt::CaseInsensitive) == 0) {
					skip = true;
					break;
				}
			}
			if (skip) {
				continue;
			}
			const PackageVirtualPath vp = normalizePackageVirtualPath(rel, false);
			if (vp.isSafe()) {
				files.push_back({abs, vp.normalizedPath});
			}
		}
		for (const auto& [srcAbs, vpath] : files) {
			const QString destAbs = QDir(ws.contentPath).filePath(vpath);
			QByteArray bytes;
			if (readBoundedFile(srcAbs, kMaximumSnapshotFileBytes, &bytes, nullptr)) {
				writeAtomicBytes(destAbs, bytes, nullptr);
			}
		}
	}

	writeWorkspaceCreditsFile(ws, ledger);

	if (request.createInitialSavePoint) {
		if (!createWorkspaceSavePoint(&ws, QCoreApplication::translate("SlopStudioManagedWorkspace", "Initial workspace"),
				QStringLiteral("initial"), true, nullptr, error)) {
			return false;
		}
	}

	if (out) {
		*out = ws;
	}
	return true;
}

bool loadManagedWorkspace(const QString& workspaceIdOrPath, ManagedWorkspace* out, QString* error)
{
	if (error) {
		error->clear();
	}
	const QString rootPath = resolveWorkspaceRoot(workspaceIdOrPath);
	const QString metaPath = QDir(rootPath).filePath(QString::fromLatin1(kWorkspaceFileName));
	if (rootPath.isEmpty() || !QFileInfo(metaPath).isFile()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace not found: %1.").arg(workspaceIdOrPath);
		}
		return false;
	}
	QByteArray bytes;
	if (!readBoundedFile(metaPath, kMaximumMetadataBytes, &bytes, error)) {
		return false;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace metadata is not valid JSON.");
		}
		return false;
	}
	const QJsonObject obj = doc.object();
	if (obj.value(QStringLiteral("format")).toString() != QStringLiteral("slopstudio-managed-workspace")) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unrecognised workspace metadata format.");
		}
		return false;
	}
	const int version = obj.value(QStringLiteral("version")).toInt(0);
	if (version < 1 || version > ManagedWorkspace::kFormatVersion) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unsupported workspace version %1.").arg(version);
		}
		return false;
	}

	ManagedWorkspace ws;
	ws.id = obj.value(QStringLiteral("id")).toString().trimmed();
	if (ws.id.isEmpty()) {
		ws.id = QFileInfo(rootPath).fileName();
	}
	ws.name = obj.value(QStringLiteral("name")).toString().trimmed();
	if (ws.name.isEmpty()) {
		ws.name = ws.id;
	}
	ws.description = obj.value(QStringLiteral("description")).toString();
	ws.installationId = obj.value(QStringLiteral("installationId")).toString().trimmed();
	ws.gameKey = normalizedGameKey(obj.value(QStringLiteral("gameKey")).toString());
	ws.gamePackId = obj.value(QStringLiteral("gamePackId")).toString().trimmed();
	if (ws.gamePackId.isEmpty() && !ws.gameKey.isEmpty()) {
		ws.gamePackId = gamePackIdForGameKey(ws.gameKey);
	}
	ws.modPackIds = parseStringArray(obj.value(QStringLiteral("modPackIds")), 32);
	ws.selectedMods = parseStringArray(obj.value(QStringLiteral("selectedMods")), 64);
	ws.modDirectory = obj.value(QStringLiteral("modDirectory")).toString().trimmed();
	ws.standalone = obj.value(QStringLiteral("standalone")).toBool(false);
	ws.headSnapshotId = obj.value(QStringLiteral("headSnapshotId")).toString().trimmed();
	ws.settings = settingsFromJson(obj.value(QStringLiteral("settings")).toObject(), ws.standalone);
	ws.session = sessionFromJson(obj.value(QStringLiteral("session")).toObject());
	ws.createdUtc = QDateTime::fromString(obj.value(QStringLiteral("createdUtc")).toString(), Qt::ISODate);
	ws.updatedUtc = QDateTime::fromString(obj.value(QStringLiteral("updatedUtc")).toString(), Qt::ISODate);
	ws.lastOpenedUtc = QDateTime::fromString(obj.value(QStringLiteral("lastOpenedUtc")).toString(), Qt::ISODate);
	populateDerivedPaths(&ws, rootPath);

	if (out) {
		*out = std::move(ws);
	}
	return true;
}

bool saveManagedWorkspace(const ManagedWorkspace& workspace, QString* error)
{
	if (error) {
		error->clear();
	}
	const QString rootPath = !workspace.rootPath.isEmpty() ? workspace.rootPath : managedWorkspacePath(workspace.id);
	if (rootPath.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace has no valid storage path.");
		}
		return false;
	}
	const QString metaPath = QDir(rootPath).filePath(QString::fromLatin1(kWorkspaceFileName));
	const QByteArray json = QJsonDocument(managedWorkspaceJson(workspace)).toJson(QJsonDocument::Indented);
	return writeAtomicBytes(metaPath, json, error);
}

bool deleteManagedWorkspace(const QString& workspaceIdOrPath, QString* error)
{
	if (error) {
		error->clear();
	}
	ManagedWorkspace loaded;
	if (!loadManagedWorkspace(workspaceIdOrPath, &loaded, error)) {
		return false;
	}
	QDir dir(loaded.rootPath);
	if (!dir.exists() || !QFileInfo::exists(dir.filePath(QString::fromLatin1(kWorkspaceFileName)))) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Refused to delete a folder that is not a managed workspace.");
		}
		return false;
	}
	if (!dir.removeRecursively()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to remove workspace folder %1.")
				.arg(QDir::toNativeSeparators(loaded.rootPath));
		}
		return false;
	}
	return true;
}

bool duplicateManagedWorkspace(const QString& sourceIdOrPath, const QString& newName, ManagedWorkspace* out, QString* error)
{
	if (error) {
		error->clear();
	}
	ManagedWorkspace source;
	if (!loadManagedWorkspace(sourceIdOrPath, &source, error)) {
		return false;
	}
	WorkspaceCreateRequest req;
	req.name = newName.trimmed().isEmpty()
		? QCoreApplication::translate("SlopStudioManagedWorkspace", "%1 (Copy)").arg(source.name)
		: newName.trimmed();
	req.description = source.description;
	req.installationId = source.installationId;
	req.gameKey = source.gameKey;
	req.gamePackId = source.gamePackId;
	req.modPackIds = source.modPackIds;
	req.selectedMods = source.selectedMods;
	req.modDirectory = source.modDirectory;
	req.standalone = source.standalone;
	req.importFromFolder = source.contentPath;
	req.createInitialSavePoint = false;

	ManagedWorkspace created;
	if (!createManagedWorkspace(req, nullptr, &created, error)) {
		return false;
	}
	created.settings = source.settings;
	created.session = source.session;

	WorkspaceAttributionLedger ledger;
	if (loadWorkspaceAttributions(source, &ledger)) {
		saveWorkspaceAttributions(created, ledger);
		writeWorkspaceCreditsFile(created, ledger);
	}
	if (!saveManagedWorkspace(created, error)) {
		return false;
	}
	if (!createWorkspaceSavePoint(&created,
			QCoreApplication::translate("SlopStudioManagedWorkspace", "Duplicated from %1").arg(source.name),
			QStringLiteral("initial"), true, nullptr, error)) {
		return false;
	}
	if (out) {
		*out = created;
	}
	return true;
}

QVector<ManagedWorkspace> listManagedWorkspaces(QStringList* warnings)
{
	QVector<ManagedWorkspace> result;
	const QDir root(managedWorkspacesDirectory());
	if (!root.exists()) {
		return result;
	}
	const QFileInfoList dirs = root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
	for (const QFileInfo& dir : dirs) {
		const QString metaPath = QDir(dir.absoluteFilePath()).filePath(QString::fromLatin1(kWorkspaceFileName));
		if (!QFileInfo::exists(metaPath)) {
			continue;
		}
		ManagedWorkspace ws;
		QString error;
		if (loadManagedWorkspace(dir.absoluteFilePath(), &ws, &error)) {
			result.push_back(std::move(ws));
		} else if (warnings) {
			*warnings << QCoreApplication::translate("SlopStudioManagedWorkspace", "Skipped %1: %2").arg(dir.fileName(), error);
		}
	}
	std::sort(result.begin(), result.end(), [](const ManagedWorkspace& left, const ManagedWorkspace& right) {
		const QDateTime a = left.lastOpenedUtc.isValid() ? left.lastOpenedUtc : left.updatedUtc;
		const QDateTime b = right.lastOpenedUtc.isValid() ? right.lastOpenedUtc : right.updatedUtc;
		if (a != b) {
			return a > b;
		}
		return left.name.compare(right.name, Qt::CaseInsensitive) < 0;
	});
	return result;
}

bool isManagedWorkspaceContentPath(const QString& path, QString* workspaceIdOut, QString* workspaceRootOut)
{
	if (path.trimmed().isEmpty()) {
		return false;
	}
	const QFileInfo info(QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
	if (info.fileName().compare(QString::fromLatin1(kContentDirName), Qt::CaseInsensitive) != 0) {
		return false;
	}
	const QString parent = QDir::cleanPath(info.absolutePath());
	const QString metaPath = QDir(parent).filePath(QString::fromLatin1(kWorkspaceFileName));
	if (!QFileInfo::exists(metaPath)) {
		return false;
	}
	ManagedWorkspace ws;
	if (!loadManagedWorkspace(parent, &ws)) {
		return false;
	}
	if (workspaceIdOut) {
		*workspaceIdOut = ws.id;
	}
	if (workspaceRootOut) {
		*workspaceRootOut = ws.rootPath;
	}
	return true;
}

bool syncManagedWorkspaceProjectManifest(const ManagedWorkspace& workspace, const GameInstallationProfile* installation, QString* error)
{
	if (error) {
		error->clear();
	}
	if (workspace.contentPath.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Workspace content directory is unset.");
		}
		return false;
	}
	QDir().mkpath(workspace.contentPath);

	ProjectManifest manifest;
	if (!loadProjectManifest(workspace.contentPath, &manifest)) {
		manifest = defaultProjectManifest(workspace.contentPath, workspace.name);
	}
	manifest.rootPath = workspace.contentPath;
	manifest.projectId = workspace.id;
	manifest.displayName = workspace.name;
	manifest.gameKey = !workspace.gameKey.isEmpty() && workspace.gameKey != QStringLiteral("custom")
		? workspace.gameKey
		: (installation ? normalizedGameKey(installation->gameKey) : QString());
	manifest.selectedInstallationId = workspace.installationId;
	manifest.settingsOverrides.selectedInstallationId = workspace.installationId;
	manifest.settingsOverrides.editorProfileId = workspace.settings.editorProfileId;
	manifest.settingsOverrides.paletteId = workspace.settings.paletteId;
	manifest.settingsOverrides.compilerProfileId = workspace.settings.compilerProfileId;
	manifest.settingsOverrides.aiFreeModeSet = workspace.settings.aiFreeModeSet;
	manifest.settingsOverrides.aiFreeMode = workspace.settings.aiFreeMode;
	if (manifest.release.outputFolder.trimmed().isEmpty()) {
		manifest.release.outputFolder = QStringLiteral("../releases");
	}
	if (manifest.release.title.trimmed().isEmpty()) {
		manifest.release.title = workspace.name;
	}
	if (manifest.release.description.trimmed().isEmpty() && !workspace.description.isEmpty()) {
		manifest.release.description = workspace.description;
	}
	if (manifest.release.gameFolder.trimmed().isEmpty() && !workspace.modDirectory.isEmpty()) {
		manifest.release.gameFolder = workspace.modDirectory;
	}
	if (!workspace.gamePackId.isEmpty()) {
		setProjectLevelGamePack(&manifest, workspace.gamePackId, workspace.modPackIds);
	}
	manifest.extraFields.insert(QStringLiteral("managedWorkspaceId"), workspace.id);
	manifest.extraFields.insert(QStringLiteral("standalone"), workspace.standalone);
	return saveProjectManifest(manifest, error);
}

QString suggestedWorkspaceDestination(const QString& sourcePath, const QString& targetSubfolder, const QString& gameKey)
{
	const QString fileName = QFileInfo(sourcePath).fileName().trimmed();
	if (fileName.isEmpty()) {
		return {};
	}
	QString cleanSub = QDir::fromNativeSeparators(targetSubfolder.trimmed());
	while (cleanSub.startsWith(QLatin1Char('/'))) {
		cleanSub.remove(0, 1);
	}
	while (cleanSub.endsWith(QLatin1Char('/'))) {
		cleanSub.chop(1);
	}

	QString candidate;
	if (!cleanSub.isEmpty()) {
		if (isKnownGameRootSubfolder(cleanSub)) {
			candidate = cleanSub + QLatin1Char('/') + fileName;
		} else {
			candidate = defaultCategoryFolderForFile(sourcePath, gameKey) + QLatin1Char('/') + cleanSub + QLatin1Char('/') + fileName;
		}
	} else {
		candidate = defaultCategoryFolderForFile(sourcePath, gameKey) + QLatin1Char('/') + fileName;
	}
	const PackageVirtualPath vp = normalizePackageVirtualPath(candidate, false);
	return vp.isSafe() ? vp.normalizedPath : QString();
}

QString workspaceContentCategory(const QString& virtualPath)
{
	const QString lower = virtualPath.toLower();
	const QString ext = QFileInfo(lower).suffix();
	if (ext == QStringLiteral("map") || ext == QStringLiteral("bsp") || ext == QStringLiteral("wad")
		|| lower.startsWith(QStringLiteral("maps/"))) {
		return QStringLiteral("map");
	}
	if (ext == QStringLiteral("vprefab") || lower.startsWith(QStringLiteral("prefabs/"))) {
		return QStringLiteral("prefab");
	}
	if (ext == QStringLiteral("vtexture") || lower.startsWith(QStringLiteral("textures/")) || lower.startsWith(QStringLiteral("graphics/"))
		|| assetPreviewKindForPath(virtualPath) == AssetPreviewKind::Image) {
		return QStringLiteral("texture");
	}
	if (lower.endsWith(QStringLiteral(".mesh.json")) || lower.endsWith(QStringLiteral(".model.json"))
		|| lower.endsWith(QStringLiteral(".assembly.json")) || lower.startsWith(QStringLiteral("models/"))
		|| assetPreviewKindForPath(virtualPath) == AssetPreviewKind::Model) {
		return QStringLiteral("model");
	}
	if (ext == QStringLiteral("vsaudio") || lower.startsWith(QStringLiteral("sound/")) || lower.startsWith(QStringLiteral("sounds/"))
		|| lower.startsWith(QStringLiteral("music/")) || assetPreviewKindForPath(virtualPath) == AssetPreviewKind::Audio) {
		return QStringLiteral("sound");
	}
	if (ext == QStringLiteral("shader") || ext == QStringLiteral("mtr") || ext == QStringLiteral("fx") || ext == QStringLiteral("efx")
		|| lower.startsWith(QStringLiteral("scripts/")) || lower.startsWith(QStringLiteral("materials/"))
		|| lower.startsWith(QStringLiteral("script/")) || assetPreviewKindForPath(virtualPath) == AssetPreviewKind::Text) {
		return QStringLiteral("script");
	}
	return QStringLiteral("other");
}

QVector<WorkspaceContentEntry> listManagedWorkspaceContent(const ManagedWorkspace& workspace, QStringList* warnings)
{
	QVector<WorkspaceContentEntry> entries;
	QVector<QPair<QString, QString>> files;
	collectLiveContentFiles(workspace, &files, warnings);
	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(workspace, &ledger);

	entries.reserve(files.size());
	for (const auto& [vpath, absPath] : files) {
		const QFileInfo info(absPath);
		WorkspaceContentEntry entry;
		entry.virtualPath = vpath;
		entry.absolutePath = absPath;
		entry.category = workspaceContentCategory(vpath);
		entry.sizeBytes = info.size();
		entry.modifiedUtc = info.lastModified().toUTC();
		if (const WorkspaceAttributionEntry* attr = ledger.find(vpath)) {
			entry.hasExplicitAttribution = true;
			entry.attributionStatus = attr->status;
			entry.attributionAuthor = attr->author;
			entry.attributionLicense = attr->license;
			entry.attributionNotes = attr->notes;
		} else {
			entry.hasExplicitAttribution = false;
			entry.attributionStatus = WorkspaceAttributionStatus::Original;
		}
		entries.push_back(std::move(entry));
	}
	return entries;
}

WorkspaceIncorporateResult incorporateFilesIntoWorkspace(const ManagedWorkspace& workspace, const QStringList& sourcePaths,
	const WorkspaceIncorporateOptions& options)
{
	WorkspaceIncorporateResult result;
	if (workspace.contentPath.isEmpty() || !QFileInfo(workspace.contentPath).isDir()) {
		result.error = QCoreApplication::translate("SlopStudioManagedWorkspace", "The workspace content folder does not exist.");
		return result;
	}
	if (sourcePaths.isEmpty()) {
		result.error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Choose at least one file or folder to incorporate.");
		return result;
	}

	struct PendingCopy {
		QString sourcePath;
		QString virtualPath;
		QString sourceLabel;
	};
	QVector<PendingCopy> pending;
	qint64 totalBytes = 0;

	const QString cleanContentRoot = QDir::cleanPath(QFileInfo(workspace.contentPath).absoluteFilePath());
	const auto isInsideWorkspace = [&](const QString& candidatePath) {
		const QString clean = QDir::cleanPath(QFileInfo(candidatePath).absoluteFilePath());
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
		return clean.startsWith(cleanContentRoot + QLatin1Char('/'), Qt::CaseInsensitive)
			|| clean.compare(cleanContentRoot, Qt::CaseInsensitive) == 0;
#else
		return clean.startsWith(cleanContentRoot + QLatin1Char('/')) || clean == cleanContentRoot;
#endif
	};

	for (const QString& rawPath : sourcePaths) {
		const QFileInfo info(rawPath.trimmed());
		if (!info.exists()) {
			WorkspaceIncorporateItemResult item;
			item.sourcePath = rawPath;
			item.error = QCoreApplication::translate("SlopStudioManagedWorkspace", "File not found.");
			result.items.push_back(item);
			++result.failedCount;
			continue;
		}
		if (info.isDir()) {
			const QDir baseDir(info.absoluteFilePath());
			const QString folderName = info.fileName();
			QDirIterator it(info.absoluteFilePath(), QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
			while (it.hasNext()) {
				const QString abs = it.next();
				const QFileInfo childInfo(abs);
				if (isInsideWorkspace(abs)) {
					continue;
				}
				const QString rel = QDir::fromNativeSeparators(baseDir.relativeFilePath(abs));
				if (isSkippedWorkspaceContentFile(rel)) {
					continue;
				}
				if (pending.size() >= kMaximumIncorporateFiles || totalBytes + childInfo.size() > kMaximumIncorporateBytes) {
					result.error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Incorporation safety limit exceeded.");
					return result;
				}
				QString vpath;
				if (!options.targetSubfolder.trimmed().isEmpty()) {
					QString baseSub = QDir::fromNativeSeparators(options.targetSubfolder.trimmed());
					while (baseSub.startsWith(QLatin1Char('/'))) { baseSub.remove(0, 1); }
					while (baseSub.endsWith(QLatin1Char('/'))) { baseSub.chop(1); }
					const QString relDir = QFileInfo(rel).path();
					const QString sub = (relDir == QStringLiteral(".") || relDir.isEmpty()) ? baseSub : (baseSub + QLatin1Char('/') + relDir);
					vpath = suggestedWorkspaceDestination(abs, sub, workspace.gameKey);
				} else if (isKnownGameRootSubfolder(rel)) {
					const PackageVirtualPath vp = normalizePackageVirtualPath(rel, false);
					vpath = vp.isSafe() ? vp.normalizedPath : QString();
				} else {
					const QString relDir = QFileInfo(rel).path();
					const QString sub = (relDir == QStringLiteral(".") || relDir.isEmpty()) ? folderName : (folderName + QLatin1Char('/') + relDir);
					vpath = suggestedWorkspaceDestination(abs, sub, workspace.gameKey);
				}
				pending.push_back({abs, vpath, folderName + QLatin1Char('/') + rel});
				totalBytes += childInfo.size();
			}
		} else if (info.isFile()) {
			if (isInsideWorkspace(info.absoluteFilePath())) {
				WorkspaceIncorporateItemResult item;
				item.sourcePath = info.absoluteFilePath();
				item.virtualPath = QDir::fromNativeSeparators(QDir(workspace.contentPath).relativeFilePath(info.absoluteFilePath()));
				item.destinationPath = info.absoluteFilePath();
				item.skipped = true;
				result.items.push_back(item);
				++result.skippedCount;
				continue;
			}
			if (pending.size() >= kMaximumIncorporateFiles || totalBytes + info.size() > kMaximumIncorporateBytes) {
				result.error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Incorporation safety limit exceeded.");
				return result;
			}
			const QString vpath = suggestedWorkspaceDestination(info.absoluteFilePath(), options.targetSubfolder, workspace.gameKey);
			const QString parentName = QFileInfo(info.absolutePath()).fileName();
			const QString label = parentName.isEmpty() ? info.fileName() : (parentName + QLatin1Char('/') + info.fileName());
			pending.push_back({info.absoluteFilePath(), vpath, label});
			totalBytes += info.size();
		}
	}

	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(workspace, &ledger);
	QHash<QString, QString> licenseHintCache;
	const QDateTime now = QDateTime::currentDateTimeUtc();

	for (const PendingCopy& task : pending) {
		WorkspaceIncorporateItemResult item;
		item.sourcePath = task.sourcePath;
		if (task.virtualPath.isEmpty()) {
			item.error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Could not derive a safe destination path.");
			result.items.push_back(item);
			++result.failedCount;
			continue;
		}
		QString destVpath = task.virtualPath;
		QString destAbs = QDir(workspace.contentPath).filePath(destVpath);
		if (QFileInfo::exists(destAbs) && !options.overwriteExisting) {
			const QFileInfo destInfo(destVpath);
			const QString dirPrefix = destInfo.path() == QStringLiteral(".") ? QString() : (destInfo.path() + QLatin1Char('/'));
			const QString base = destInfo.completeBaseName();
			const QString ext = destInfo.suffix();
			bool allocated = false;
			for (int n = 2; n < 1000; ++n) {
				const QString candidate = dirPrefix + base + QStringLiteral("_%1").arg(n) + (ext.isEmpty() ? QString() : (QLatin1Char('.') + ext));
				const QString candidateAbs = QDir(workspace.contentPath).filePath(candidate);
				if (!QFileInfo::exists(candidateAbs)) {
					destVpath = candidate;
					destAbs = candidateAbs;
					allocated = true;
					break;
				}
			}
			if (!allocated) {
				item.virtualPath = destVpath;
				item.destinationPath = destAbs;
				item.skipped = true;
				result.items.push_back(item);
				++result.skippedCount;
				continue;
			}
		}

		QByteArray bytes;
		QString ioError;
		if (!readBoundedFile(task.sourcePath, kMaximumSnapshotFileBytes, &bytes, &ioError)
			|| !writeAtomicBytes(destAbs, bytes, &ioError)) {
			item.virtualPath = destVpath;
			item.destinationPath = destAbs;
			item.error = ioError;
			result.items.push_back(item);
			++result.failedCount;
			continue;
		}

		const QString sourceDir = QFileInfo(task.sourcePath).absolutePath();
		QString hint;
		if (licenseHintCache.contains(sourceDir)) {
			hint = licenseHintCache.value(sourceDir);
		} else {
			hint = detectLicenseHintNearPath(task.sourcePath);
			licenseHintCache.insert(sourceDir, hint);
		}

		WorkspaceAttributionEntry* entry = ledger.find(destVpath);
		WorkspaceAttributionEntry updated;
		if (entry) {
			updated = *entry;
		}
		updated.virtualPath = destVpath;
		updated.status = options.status;
		updated.origin = options.origin.isEmpty() ? QStringLiteral("incorporated") : options.origin;
		updated.sourceName = task.sourceLabel;
		if (!options.author.trimmed().isEmpty()) {
			updated.author = options.author.trimmed();
		}
		if (!options.license.trimmed().isEmpty()) {
			updated.license = options.license.trimmed();
		}
		if (!options.sourceUrl.trimmed().isEmpty()) {
			updated.sourceUrl = options.sourceUrl.trimmed();
		}
		if (!options.notes.trimmed().isEmpty()) {
			updated.notes = options.notes.trimmed();
		} else if (options.status == WorkspaceAttributionStatus::NeedsReview) {
			updated.notes = hint.isEmpty()
				? QCoreApplication::translate("SlopStudioManagedWorkspace", "Incorporated from external source — check credits and licence before packaging.")
				: QCoreApplication::translate("SlopStudioManagedWorkspace", "Incorporated from external source (%1) — verify credits and licence before packaging.").arg(hint);
		}
		updated.addedUtc = now;
		if (options.status != WorkspaceAttributionStatus::NeedsReview) {
			updated.reviewedUtc = now;
		}
		if (entry) {
			*entry = updated;
		} else {
			ledger.entries.push_back(updated);
		}

		item.virtualPath = destVpath;
		item.destinationPath = destAbs;
		item.copied = true;
		item.needsAttributionReview = (updated.status == WorkspaceAttributionStatus::NeedsReview);
		item.detectedLicenseHint = hint;
		result.items.push_back(item);
		++result.copiedCount;
	}

	if (result.copiedCount > 0) {
		QString attrError;
		if (!saveWorkspaceAttributions(workspace, ledger, &attrError)) {
			result.error = attrError;
			return result;
		}
		writeWorkspaceCreditsFile(workspace, ledger);
	}
	result.succeeded = result.failedCount == 0 || result.copiedCount > 0;
	return result;
}

bool removeWorkspaceContentFiles(const ManagedWorkspace& workspace, const QStringList& virtualPaths, int* removedCount, QString* error)
{
	if (error) {
		error->clear();
	}
	if (removedCount) {
		*removedCount = 0;
	}
	if (workspace.contentPath.isEmpty() || !QFileInfo(workspace.contentPath).isDir()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "The workspace content folder does not exist.");
		}
		return false;
	}
	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(workspace, &ledger);

	int removed = 0;
	QSet<QString> removedKeys;
	for (const QString& raw : virtualPaths) {
		const PackageVirtualPath vp = normalizePackageVirtualPath(raw, false);
		if (!vp.isSafe()) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Refused unsafe workspace path: %1.").arg(raw);
			}
			return false;
		}
		const QString absPath = QDir(workspace.contentPath).filePath(vp.normalizedPath);
		if (QFileInfo(absPath).isFile()) {
			if (!QFile::remove(absPath)) {
				if (error) {
					*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Unable to remove %1.").arg(vp.normalizedPath);
				}
				return false;
			}
			++removed;
			removedKeys.insert(foldedKey(vp.normalizedPath));
		}
	}
	if (!removedKeys.isEmpty()) {
		ledger.entries.erase(std::remove_if(ledger.entries.begin(), ledger.entries.end(),
			[&removedKeys](const WorkspaceAttributionEntry& entry) { return removedKeys.contains(foldedKey(entry.virtualPath)); }),
			ledger.entries.end());
		saveWorkspaceAttributions(workspace, ledger);
		writeWorkspaceCreditsFile(workspace, ledger);
		pruneEmptyDirectoriesUnder(workspace.contentPath);
	}
	if (removedCount) {
		*removedCount = removed;
	}
	return true;
}

bool loadWorkspaceAttributions(const ManagedWorkspace& workspace, WorkspaceAttributionLedger* ledger, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!ledger) {
		return false;
	}
	ledger->entries.clear();
	const QString path = QDir(workspace.rootPath).filePath(QString::fromLatin1(kAttributionsFileName));
	if (!QFileInfo::exists(path)) {
		return true;
	}
	QByteArray bytes;
	if (!readBoundedFile(path, kMaximumMetadataBytes, &bytes, error)) {
		return false;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Attribution ledger is not valid JSON.");
		}
		return false;
	}
	const QJsonArray arr = doc.object().value(QStringLiteral("entries")).toArray();
	for (const QJsonValue& val : arr) {
		const QJsonObject obj = val.toObject();
		const PackageVirtualPath vp = normalizePackageVirtualPath(obj.value(QStringLiteral("virtualPath")).toString(), false);
		if (!vp.isSafe()) {
			continue;
		}
		WorkspaceAttributionEntry entry;
		entry.virtualPath = vp.normalizedPath;
		entry.status = workspaceAttributionStatusFromId(obj.value(QStringLiteral("status")).toString());
		entry.origin = obj.value(QStringLiteral("origin")).toString(QStringLiteral("incorporated"));
		entry.sourceName = obj.value(QStringLiteral("sourceName")).toString();
		entry.author = obj.value(QStringLiteral("author")).toString();
		entry.license = obj.value(QStringLiteral("license")).toString();
		entry.sourceUrl = obj.value(QStringLiteral("sourceUrl")).toString();
		entry.notes = obj.value(QStringLiteral("notes")).toString();
		entry.addedUtc = QDateTime::fromString(obj.value(QStringLiteral("addedUtc")).toString(), Qt::ISODate);
		entry.reviewedUtc = QDateTime::fromString(obj.value(QStringLiteral("reviewedUtc")).toString(), Qt::ISODate);
		ledger->entries.push_back(std::move(entry));
	}
	std::sort(ledger->entries.begin(), ledger->entries.end(), [](const WorkspaceAttributionEntry& a, const WorkspaceAttributionEntry& b) {
		return a.virtualPath.compare(b.virtualPath, Qt::CaseInsensitive) < 0;
	});
	return true;
}

bool saveWorkspaceAttributions(const ManagedWorkspace& workspace, const WorkspaceAttributionLedger& ledger, QString* error)
{
	if (error) {
		error->clear();
	}
	const QString path = QDir(workspace.rootPath).filePath(QString::fromLatin1(kAttributionsFileName));
	const QByteArray bytes = QJsonDocument(workspaceAttributionLedgerJson(ledger)).toJson(QJsonDocument::Indented);
	return writeAtomicBytes(path, bytes, error);
}

bool updateWorkspaceAttributions(const ManagedWorkspace& workspace, const QStringList& virtualPaths,
	WorkspaceAttributionStatus status, const QString& author, const QString& license, const QString& sourceUrl,
	const QString& notes, QString* error)
{
	if (error) {
		error->clear();
	}
	WorkspaceAttributionLedger ledger;
	if (!loadWorkspaceAttributions(workspace, &ledger, error)) {
		return false;
	}
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const QString& raw : virtualPaths) {
		const PackageVirtualPath vp = normalizePackageVirtualPath(raw, false);
		if (!vp.isSafe()) {
			continue;
		}
		WorkspaceAttributionEntry* existing = ledger.find(vp.normalizedPath);
		WorkspaceAttributionEntry entry = existing ? *existing : WorkspaceAttributionEntry{};
		entry.virtualPath = vp.normalizedPath;
		entry.status = status;
		if (entry.origin.isEmpty()) {
			entry.origin = status == WorkspaceAttributionStatus::Original ? QStringLiteral("authored") : QStringLiteral("incorporated");
		}
		entry.author = author.trimmed();
		entry.license = license.trimmed();
		entry.sourceUrl = sourceUrl.trimmed();
		entry.notes = notes.trimmed();
		if (!entry.addedUtc.isValid()) {
			entry.addedUtc = now;
		}
		if (status != WorkspaceAttributionStatus::NeedsReview) {
			entry.reviewedUtc = now;
		} else {
			entry.reviewedUtc = {};
		}
		if (existing) {
			*existing = entry;
		} else {
			ledger.entries.push_back(entry);
		}
	}
	std::sort(ledger.entries.begin(), ledger.entries.end(), [](const WorkspaceAttributionEntry& a, const WorkspaceAttributionEntry& b) {
		return a.virtualPath.compare(b.virtualPath, Qt::CaseInsensitive) < 0;
	});
	if (!saveWorkspaceAttributions(workspace, ledger, error)) {
		return false;
	}
	writeWorkspaceCreditsFile(workspace, ledger);
	return true;
}

QString generateWorkspaceCreditsText(const ManagedWorkspace& workspace, const WorkspaceAttributionLedger& ledger)
{
	QStringList lines;
	lines << QStringLiteral("======================================================================");
	lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "CREDITS & LICENCES — %1").arg(workspace.name);
	lines << QStringLiteral("======================================================================");
	lines << QString();
	if (!workspace.gameKey.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Target Game: %1%2")
			.arg(gameDefinitionForKey(workspace.gameKey).displayName,
				workspace.standalone ? QCoreApplication::translate("SlopStudioManagedWorkspace", " (Standalone)") : QString());
	}
	lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Generated by SlopStudio Workspace Manager.");
	lines << QString();

	// Group verified third-party content neatly by (author, license, sourceUrl).
	struct CreditGroupKey {
		QString author;
		QString license;
		QString sourceUrl;
		bool operator<(const CreditGroupKey& other) const
		{
			if (author != other.author) { return author < other.author; }
			if (license != other.license) { return license < other.license; }
			return sourceUrl < other.sourceUrl;
		}
	};
	QMap<CreditGroupKey, QVector<const WorkspaceAttributionEntry*>> verifiedGroups;
	QVector<const WorkspaceAttributionEntry*> pending;
	int originalCount = 0;

	for (const WorkspaceAttributionEntry& entry : ledger.entries) {
		if (entry.status == WorkspaceAttributionStatus::Verified) {
			verifiedGroups[{entry.author, entry.license, entry.sourceUrl}].push_back(&entry);
		} else if (entry.status == WorkspaceAttributionStatus::NeedsReview) {
			pending.push_back(&entry);
		} else {
			++originalCount;
		}
	}

	if (!verifiedGroups.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "THIRD-PARTY CONTENT & LICENCES");
		lines << QStringLiteral("----------------------------------------------------------------------");
		for (auto it = verifiedGroups.cbegin(); it != verifiedGroups.cend(); ++it) {
			const CreditGroupKey& key = it.key();
			lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Author:  %1")
				.arg(key.author.isEmpty() ? QCoreApplication::translate("SlopStudioManagedWorkspace", "(Not specified)") : key.author);
			lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Licence: %1")
				.arg(key.license.isEmpty() ? QCoreApplication::translate("SlopStudioManagedWorkspace", "(Not specified)") : key.license);
			if (!key.sourceUrl.isEmpty()) {
				lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Source:  %1").arg(key.sourceUrl);
			}
			lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Files:");
			for (const WorkspaceAttributionEntry* item : it.value()) {
				const QString noteSuffix = item->notes.isEmpty() ? QString() : QStringLiteral(" — %1").arg(item->notes);
				lines << QStringLiteral("  - %1%2").arg(item->virtualPath, noteSuffix);
			}
			lines << QString();
		}
	}

	if (!pending.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "ACTION REQUIRED: PENDING ATTRIBUTION REVIEW (%n file(s))", nullptr, int(pending.size()));
		lines << QStringLiteral("----------------------------------------------------------------------");
		lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Verify the author, licence and redistribution terms for these files before shipping:");
		for (const WorkspaceAttributionEntry* item : pending) {
			lines << QStringLiteral("  [!] %1").arg(item->virtualPath);
			const QString bareSource = QFileInfo(item->sourceName).fileName();
			if (!bareSource.isEmpty() && bareSource.compare(QFileInfo(item->virtualPath).fileName(), Qt::CaseInsensitive) != 0) {
				lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "      Original file: %1").arg(bareSource);
			}
			if (!item->notes.isEmpty()) {
				lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "      Note:   %1").arg(item->notes);
			}
		}
		lines << QString();
	}

	if (verifiedGroups.isEmpty() && pending.isEmpty()) {
		lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "All tracked workspace content is marked as original work.");
		lines << QString();
	} else if (originalCount > 0) {
		lines << QCoreApplication::translate("SlopStudioManagedWorkspace", "Original workspace files explicitly recorded: %1").arg(originalCount);
		lines << QString();
	}

	return lines.join(QLatin1Char('\n'));
}

bool writeWorkspaceCreditsFile(const ManagedWorkspace& workspace, const WorkspaceAttributionLedger& ledger, QString* pathOut, QString* error)
{
	const QString path = QDir(workspace.rootPath).filePath(QString::fromLatin1(kCreditsFileName));
	const QString text = generateWorkspaceCreditsText(workspace, ledger);
	if (!writeAtomicBytes(path, text.toUtf8(), error)) {
		return false;
	}
	if (pathOut) {
		*pathOut = path;
	}
	return true;
}

bool loadWorkspaceSnapshots(const ManagedWorkspace& workspace, QVector<WorkspaceSnapshot>* snapshots, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!snapshots) {
		return false;
	}
	snapshots->clear();
	const QString indexPath = QDir(workspace.snapshotsPath).filePath(QString::fromLatin1(kSnapshotsIndexName));
	if (!QFileInfo::exists(indexPath)) {
		return true;
	}
	QByteArray bytes;
	if (!readBoundedFile(indexPath, kMaximumSnapshotsIndexBytes, &bytes, error)) {
		return false;
	}
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Save point history index is corrupted.");
		}
		return false;
	}
	const QJsonArray arr = doc.object().value(QStringLiteral("snapshots")).toArray();
	for (const QJsonValue& val : arr) {
		const QJsonObject obj = val.toObject();
		WorkspaceSnapshot snap;
		snap.id = obj.value(QStringLiteral("id")).toString().trimmed();
		if (snap.id.isEmpty()) {
			continue;
		}
		snap.parentId = obj.value(QStringLiteral("parentId")).toString().trimmed();
		snap.message = obj.value(QStringLiteral("message")).toString();
		snap.tag = obj.value(QStringLiteral("tag")).toString();
		snap.createdUtc = QDateTime::fromString(obj.value(QStringLiteral("createdUtc")).toString(), Qt::ISODate);
		snap.automatic = obj.value(QStringLiteral("automatic")).toBool(false);
		snap.attributionsSha256 = obj.value(QStringLiteral("attributionsSha256")).toString();
		snap.session = sessionFromJson(obj.value(QStringLiteral("session")).toObject());
		snap.addedCount = obj.value(QStringLiteral("addedCount")).toInt(0);
		snap.modifiedCount = obj.value(QStringLiteral("modifiedCount")).toInt(0);
		snap.removedCount = obj.value(QStringLiteral("removedCount")).toInt(0);
		snap.totalBytes = static_cast<qint64>(obj.value(QStringLiteral("totalBytes")).toDouble(0.0));
		for (const QJsonValue& fv : obj.value(QStringLiteral("files")).toArray()) {
			const QJsonObject fobj = fv.toObject();
			const PackageVirtualPath vp = normalizePackageVirtualPath(fobj.value(QStringLiteral("path")).toString(), false);
			if (!vp.isSafe()) {
				continue;
			}
			WorkspaceSnapshotFile f;
			f.virtualPath = vp.normalizedPath;
			f.sha256 = fobj.value(QStringLiteral("sha256")).toString().trimmed().toLower();
			f.sizeBytes = static_cast<qint64>(fobj.value(QStringLiteral("sizeBytes")).toDouble(0.0));
			snap.files.push_back(std::move(f));
		}
		snapshots->push_back(std::move(snap));
	}
	return true;
}

bool createWorkspaceSavePoint(ManagedWorkspace* workspace, const QString& message, const QString& tag,
	bool automatic, WorkspaceSnapshot* created, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!workspace || workspace->rootPath.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "No active workspace to snapshot.");
		}
		return false;
	}
	QVector<WorkspaceSnapshot> snapshots;
	if (!loadWorkspaceSnapshots(*workspace, &snapshots, error)) {
		return false;
	}
	const WorkspaceSnapshot* parentSnap = nullptr;
	if (!workspace->headSnapshotId.isEmpty()) {
		for (const WorkspaceSnapshot& s : snapshots) {
			if (s.id == workspace->headSnapshotId) {
				parentSnap = &s;
				break;
			}
		}
	}

	QVector<QPair<QString, QString>> liveFiles;
	collectLiveContentFiles(*workspace, &liveFiles);

	WorkspaceSnapshot snap;
	snap.parentId = parentSnap ? parentSnap->id : QString();
	snap.message = message.trimmed().isEmpty()
		? QCoreApplication::translate("SlopStudioManagedWorkspace", "Save point")
		: message.trimmed();
	snap.tag = tag.trimmed();
	snap.createdUtc = QDateTime::currentDateTimeUtc();
	snap.automatic = automatic;
	snap.session = workspace->session;

	QCryptographicHash treeHash(QCryptographicHash::Sha256);
	treeHash.addData(snap.parentId.toUtf8());
	treeHash.addData(snap.message.toUtf8());
	treeHash.addData(snap.createdUtc.toString(Qt::ISODateWithMs).toUtf8());

	for (const auto& [vpath, absPath] : liveFiles) {
		QByteArray rawBytes;
		if (!readBoundedFile(absPath, kMaximumSnapshotFileBytes, &rawBytes, error)) {
			return false;
		}
		QString sha;
		if (!writeSnapshotBlob(*workspace, rawBytes, &sha, error)) {
			return false;
		}
		WorkspaceSnapshotFile f;
		f.virtualPath = vpath;
		f.sha256 = sha;
		f.sizeBytes = rawBytes.size();
		snap.totalBytes += f.sizeBytes;
		snap.files.push_back(f);
		treeHash.addData(vpath.toUtf8());
		treeHash.addData(sha.toUtf8());
	}

	// Also snapshot attributions.json so restoring a save point restores credit notes too.
	const QString attrPath = QDir(workspace->rootPath).filePath(QString::fromLatin1(kAttributionsFileName));
	if (QFileInfo::exists(attrPath)) {
		QByteArray attrBytes;
		if (readBoundedFile(attrPath, kMaximumMetadataBytes, &attrBytes, nullptr)) {
			writeSnapshotBlob(*workspace, attrBytes, &snap.attributionsSha256, nullptr);
		}
	}

	const QString idBase = QStringLiteral("sp-") + QString::fromLatin1(treeHash.result().toHex().left(8));
	snap.id = idBase;
	int disambig = 2;
	while (std::any_of(snapshots.cbegin(), snapshots.cend(), [&snap](const WorkspaceSnapshot& existing) { return existing.id == snap.id; })) {
		snap.id = QStringLiteral("%1-%2").arg(idBase).arg(disambig++);
	}

	const WorkspaceSnapshot emptyBase;
	const QVector<WorkspaceFileChange> delta = diffWorkspaceSnapshots(parentSnap ? *parentSnap : emptyBase, snap);
	for (const WorkspaceFileChange& change : delta) {
		if (change.kind == QLatin1String("added")) {
			++snap.addedCount;
		} else if (change.kind == QLatin1String("modified")) {
			++snap.modifiedCount;
		} else if (change.kind == QLatin1String("removed")) {
			++snap.removedCount;
		}
	}

	snapshots.push_back(snap);
	if (!saveSnapshotsIndex(*workspace, snapshots, error)) {
		return false;
	}
	workspace->headSnapshotId = snap.id;
	workspace->updatedUtc = snap.createdUtc;
	if (!saveManagedWorkspace(*workspace, error)) {
		return false;
	}
	if (created) {
		*created = snap;
	}
	return true;
}

QVector<WorkspaceFileChange> diffWorkspaceSnapshots(const WorkspaceSnapshot& from, const WorkspaceSnapshot& to)
{
	QHash<QString, const WorkspaceSnapshotFile*> prevByPath;
	for (const WorkspaceSnapshotFile& f : from.files) {
		prevByPath.insert(foldedKey(f.virtualPath), &f);
	}
	QHash<QString, const WorkspaceSnapshotFile*> nextByPath;
	for (const WorkspaceSnapshotFile& f : to.files) {
		nextByPath.insert(foldedKey(f.virtualPath), &f);
	}

	QVector<WorkspaceFileChange> changes;
	for (const WorkspaceSnapshotFile& next : to.files) {
		const QString key = foldedKey(next.virtualPath);
		const WorkspaceSnapshotFile* prev = prevByPath.value(key, nullptr);
		if (!prev) {
			changes.push_back({next.virtualPath, QStringLiteral("added"), 0, next.sizeBytes});
		} else if (prev->sha256 != next.sha256) {
			changes.push_back({next.virtualPath, QStringLiteral("modified"), prev->sizeBytes, next.sizeBytes});
		}
	}
	for (const WorkspaceSnapshotFile& prev : from.files) {
		if (!nextByPath.contains(foldedKey(prev.virtualPath))) {
			changes.push_back({prev.virtualPath, QStringLiteral("removed"), prev.sizeBytes, 0});
		}
	}
	std::sort(changes.begin(), changes.end(), [](const WorkspaceFileChange& a, const WorkspaceFileChange& b) {
		return a.virtualPath.compare(b.virtualPath, Qt::CaseInsensitive) < 0;
	});
	return changes;
}

WorkspaceWorkingDiff computeWorkspaceWorkingDiff(const ManagedWorkspace& workspace, QString* error)
{
	WorkspaceWorkingDiff diff;
	diff.baseSnapshotId = workspace.headSnapshotId;

	QVector<WorkspaceSnapshot> snapshots;
	loadWorkspaceSnapshots(workspace, &snapshots, error);
	QHash<QString, WorkspaceSnapshotFile> baseFiles;
	if (!workspace.headSnapshotId.isEmpty()) {
		for (const WorkspaceSnapshot& snap : snapshots) {
			if (snap.id == workspace.headSnapshotId) {
				for (const WorkspaceSnapshotFile& f : snap.files) {
					baseFiles.insert(foldedKey(f.virtualPath), f);
				}
				break;
			}
		}
	}

	QVector<QPair<QString, QString>> liveFiles;
	collectLiveContentFiles(workspace, &liveFiles);
	QSet<QString> seenLive;

	for (const auto& [vpath, absPath] : liveFiles) {
		const QString key = foldedKey(vpath);
		seenLive.insert(key);
		QString sha;
		qint64 size = 0;
		if (!hashFileSha256(absPath, &sha, &size, nullptr)) {
			continue;
		}
		++diff.totalFileCount;
		diff.totalBytes += size;
		const auto it = baseFiles.constFind(key);
		if (it == baseFiles.cend()) {
			diff.changes.push_back({vpath, QStringLiteral("added"), 0, size});
		} else if (it->sha256 != sha) {
			diff.changes.push_back({vpath, QStringLiteral("modified"), it->sizeBytes, size});
		} else {
			++diff.unchangedCount;
		}
	}

	for (auto it = baseFiles.cbegin(); it != baseFiles.cend(); ++it) {
		if (!seenLive.contains(it.key())) {
			diff.changes.push_back({it->virtualPath, QStringLiteral("removed"), it->sizeBytes, 0});
		}
	}

	std::sort(diff.changes.begin(), diff.changes.end(), [](const WorkspaceFileChange& a, const WorkspaceFileChange& b) {
		return a.virtualPath.compare(b.virtualPath, Qt::CaseInsensitive) < 0;
	});
	return diff;
}

bool restoreWorkspaceSavePoint(ManagedWorkspace* workspace, const QString& snapshotId, bool createSafetySavePoint,
	WorkspaceSnapshot* safetySnapshot, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!workspace || workspace->rootPath.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "No active workspace to restore.");
		}
		return false;
	}
	QVector<WorkspaceSnapshot> snapshots;
	if (!loadWorkspaceSnapshots(*workspace, &snapshots, error)) {
		return false;
	}
	const WorkspaceSnapshot* target = nullptr;
	for (const WorkspaceSnapshot& snap : snapshots) {
		if (snap.id == snapshotId) {
			target = &snap;
			break;
		}
	}
	if (!target) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Save point '%1' was not found.").arg(snapshotId);
		}
		return false;
	}

	// Copy target value before possibly appending a safety snapshot.
	const WorkspaceSnapshot chosen = *target;

	// Verify every object blob before modifying the working tree.
	QVector<QPair<QString, QByteArray>> verifiedFiles;
	verifiedFiles.reserve(chosen.files.size());
	for (const WorkspaceSnapshotFile& file : chosen.files) {
		QByteArray raw;
		if (!readSnapshotBlob(*workspace, file.sha256, &raw, error)) {
			return false;
		}
		verifiedFiles.push_back({file.virtualPath, std::move(raw)});
	}
	QByteArray restoredAttributions;
	bool hasRestoredAttributions = false;
	if (!chosen.attributionsSha256.isEmpty()) {
		if (readSnapshotBlob(*workspace, chosen.attributionsSha256, &restoredAttributions, nullptr)) {
			hasRestoredAttributions = true;
		}
	}

	// Protect uncommitted working tree edits with an automatic safety save point.
	if (createSafetySavePoint) {
		const WorkspaceWorkingDiff liveDiff = computeWorkspaceWorkingDiff(*workspace);
		if (liveDiff.isDirty()) {
			const QString safetyMsg = QCoreApplication::translate("SlopStudioManagedWorkspace", "Auto-save before restoring \"%1\"").arg(chosen.message);
			if (!createWorkspaceSavePoint(workspace, safetyMsg, QString(), true, safetySnapshot, error)) {
				return false;
			}
		}
	}

	// Build target path set so extra files not in the snapshot are removed cleanly.
	QSet<QString> targetKeys;
	for (const auto& [vpath, bytes] : verifiedFiles) {
		targetKeys.insert(foldedKey(vpath));
		const QString absPath = QDir(workspace->contentPath).filePath(vpath);
		if (!writeAtomicBytes(absPath, bytes, error)) {
			return false;
		}
	}

	QVector<QPair<QString, QString>> liveFiles;
	collectLiveContentFiles(*workspace, &liveFiles);
	for (const auto& [vpath, absPath] : liveFiles) {
		if (!targetKeys.contains(foldedKey(vpath))) {
			QFile::remove(absPath);
		}
	}
	pruneEmptyDirectoriesUnder(workspace->contentPath);

	if (hasRestoredAttributions) {
		const QString attrPath = QDir(workspace->rootPath).filePath(QString::fromLatin1(kAttributionsFileName));
		writeAtomicBytes(attrPath, restoredAttributions, nullptr);
	}
	WorkspaceAttributionLedger ledger;
	loadWorkspaceAttributions(*workspace, &ledger);
	writeWorkspaceCreditsFile(*workspace, ledger);

	workspace->headSnapshotId = chosen.id;
	workspace->updatedUtc = QDateTime::currentDateTimeUtc();
	syncManagedWorkspaceProjectManifest(*workspace);
	return saveManagedWorkspace(*workspace, error);
}

bool deleteWorkspaceSavePoint(ManagedWorkspace* workspace, const QString& snapshotId, QString* error)
{
	if (error) {
		error->clear();
	}
	if (!workspace || workspace->rootPath.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "No active workspace.");
		}
		return false;
	}
	QVector<WorkspaceSnapshot> snapshots;
	if (!loadWorkspaceSnapshots(*workspace, &snapshots, error)) {
		return false;
	}
	int foundIndex = -1;
	for (int i = 0; i < snapshots.size(); ++i) {
		if (snapshots.at(i).id == snapshotId) {
			foundIndex = i;
			break;
		}
	}
	if (foundIndex < 0) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioManagedWorkspace", "Save point '%1' was not found.").arg(snapshotId);
		}
		return false;
	}
	const QString deletedParent = snapshots.at(foundIndex).parentId;
	snapshots.removeAt(foundIndex);
	for (WorkspaceSnapshot& snap : snapshots) {
		if (snap.parentId == snapshotId) {
			snap.parentId = deletedParent;
		}
	}
	if (!saveSnapshotsIndex(*workspace, snapshots, error)) {
		return false;
	}
	if (workspace->headSnapshotId == snapshotId) {
		workspace->headSnapshotId = deletedParent;
		saveManagedWorkspace(*workspace);
	}
	garbageCollectSnapshotBlobs(*workspace, snapshots);
	return true;
}

QString workspaceRelativeOrAbsolutePath(const ManagedWorkspace& workspace, const QString& path)
{
	const QString trimmed = path.trimmed();
	if (trimmed.isEmpty() || workspace.contentPath.isEmpty()) {
		return trimmed;
	}
	const QString cleanContent = QDir::cleanPath(QFileInfo(workspace.contentPath).absoluteFilePath());
	const QString cleanTarget = QDir::cleanPath(QFileInfo(trimmed).absoluteFilePath());
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
	const bool inside = cleanTarget.startsWith(cleanContent + QLatin1Char('/'), Qt::CaseInsensitive);
#else
	const bool inside = cleanTarget.startsWith(cleanContent + QLatin1Char('/'));
#endif
	if (inside) {
		return QDir::fromNativeSeparators(QDir(cleanContent).relativeFilePath(cleanTarget));
	}
	return cleanTarget;
}

QString workspaceResolvedSessionPath(const ManagedWorkspace& workspace, const QString& storedPath)
{
	const QString trimmed = storedPath.trimmed();
	if (trimmed.isEmpty()) {
		return {};
	}
	const QString normalized = QDir::fromNativeSeparators(trimmed);
	if (QDir::isAbsolutePath(normalized)) {
		return QDir::cleanPath(normalized);
	}
	return QDir::cleanPath(QDir(workspace.contentPath).absoluteFilePath(normalized));
}

QJsonObject managedWorkspaceJson(const ManagedWorkspace& workspace)
{
	QJsonObject obj;
	obj.insert(QStringLiteral("format"), QStringLiteral("slopstudio-managed-workspace"));
	obj.insert(QStringLiteral("version"), ManagedWorkspace::kFormatVersion);
	obj.insert(QStringLiteral("id"), workspace.id);
	obj.insert(QStringLiteral("name"), workspace.name);
	obj.insert(QStringLiteral("description"), workspace.description);
	obj.insert(QStringLiteral("installationId"), workspace.installationId);
	obj.insert(QStringLiteral("gameKey"), workspace.gameKey);
	obj.insert(QStringLiteral("gamePackId"), workspace.gamePackId);
	obj.insert(QStringLiteral("modPackIds"), stringArray(workspace.modPackIds));
	obj.insert(QStringLiteral("selectedMods"), stringArray(workspace.selectedMods));
	obj.insert(QStringLiteral("modDirectory"), workspace.modDirectory);
	obj.insert(QStringLiteral("standalone"), workspace.standalone);
	obj.insert(QStringLiteral("headSnapshotId"), workspace.headSnapshotId);
	obj.insert(QStringLiteral("settings"), settingsToJson(workspace.settings));
	obj.insert(QStringLiteral("session"), sessionToJson(workspace.session));
	obj.insert(QStringLiteral("createdUtc"), workspace.createdUtc.toUTC().toString(Qt::ISODate));
	obj.insert(QStringLiteral("updatedUtc"), workspace.updatedUtc.toUTC().toString(Qt::ISODate));
	obj.insert(QStringLiteral("lastOpenedUtc"), workspace.lastOpenedUtc.toUTC().toString(Qt::ISODate));
	return obj;
}

QJsonObject workspaceSnapshotJson(const WorkspaceSnapshot& snapshot)
{
	QJsonArray files;
	for (const WorkspaceSnapshotFile& f : snapshot.files) {
		files.append(QJsonObject {
			{QStringLiteral("path"), f.virtualPath},
			{QStringLiteral("sha256"), f.sha256},
			{QStringLiteral("sizeBytes"), static_cast<double>(f.sizeBytes)},
		});
	}
	return QJsonObject {
		{QStringLiteral("id"), snapshot.id},
		{QStringLiteral("parentId"), snapshot.parentId},
		{QStringLiteral("message"), snapshot.message},
		{QStringLiteral("tag"), snapshot.tag},
		{QStringLiteral("createdUtc"), snapshot.createdUtc.toUTC().toString(Qt::ISODate)},
		{QStringLiteral("automatic"), snapshot.automatic},
		{QStringLiteral("attributionsSha256"), snapshot.attributionsSha256},
		{QStringLiteral("session"), sessionToJson(snapshot.session)},
		{QStringLiteral("addedCount"), snapshot.addedCount},
		{QStringLiteral("modifiedCount"), snapshot.modifiedCount},
		{QStringLiteral("removedCount"), snapshot.removedCount},
		{QStringLiteral("totalBytes"), static_cast<double>(snapshot.totalBytes)},
		{QStringLiteral("fileCount"), int(snapshot.files.size())},
		{QStringLiteral("files"), files},
	};
}

QJsonObject workspaceWorkingDiffJson(const WorkspaceWorkingDiff& diff)
{
	QJsonArray changes;
	for (const WorkspaceFileChange& change : diff.changes) {
		changes.append(QJsonObject {
			{QStringLiteral("path"), change.virtualPath},
			{QStringLiteral("kind"), change.kind},
			{QStringLiteral("previousBytes"), static_cast<double>(change.previousBytes)},
			{QStringLiteral("currentBytes"), static_cast<double>(change.currentBytes)},
		});
	}
	return QJsonObject {
		{QStringLiteral("baseSnapshotId"), diff.baseSnapshotId},
		{QStringLiteral("dirty"), diff.isDirty()},
		{QStringLiteral("addedCount"), diff.addedCount()},
		{QStringLiteral("modifiedCount"), diff.modifiedCount()},
		{QStringLiteral("removedCount"), diff.removedCount()},
		{QStringLiteral("unchangedCount"), diff.unchangedCount},
		{QStringLiteral("totalFileCount"), diff.totalFileCount},
		{QStringLiteral("totalBytes"), static_cast<double>(diff.totalBytes)},
		{QStringLiteral("changes"), changes},
	};
}

QJsonObject workspaceAttributionLedgerJson(const WorkspaceAttributionLedger& ledger)
{
	QJsonArray arr;
	for (const WorkspaceAttributionEntry& entry : ledger.entries) {
		arr.append(QJsonObject {
			{QStringLiteral("virtualPath"), entry.virtualPath},
			{QStringLiteral("status"), workspaceAttributionStatusId(entry.status)},
			{QStringLiteral("origin"), entry.origin},
			{QStringLiteral("sourceName"), entry.sourceName},
			{QStringLiteral("author"), entry.author},
			{QStringLiteral("license"), entry.license},
			{QStringLiteral("sourceUrl"), entry.sourceUrl},
			{QStringLiteral("notes"), entry.notes},
			{QStringLiteral("addedUtc"), entry.addedUtc.isValid() ? entry.addedUtc.toUTC().toString(Qt::ISODate) : QString()},
			{QStringLiteral("reviewedUtc"), entry.reviewedUtc.isValid() ? entry.reviewedUtc.toUTC().toString(Qt::ISODate) : QString()},
		});
	}
	return QJsonObject {
		{QStringLiteral("format"), QStringLiteral("slopstudio-workspace-attributions")},
		{QStringLiteral("version"), WorkspaceAttributionLedger::kFormatVersion},
		{QStringLiteral("needsReviewCount"), ledger.needsReviewCount()},
		{QStringLiteral("verifiedCount"), ledger.verifiedCount()},
		{QStringLiteral("originalCount"), ledger.originalCount()},
		{QStringLiteral("entries"), arr},
	};
}

} // namespace slopstudio
