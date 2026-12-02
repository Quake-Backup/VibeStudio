#include "core/workspace_document.h"
#include "core/legacy_names.h"
#include "core/package_archive.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryFile>

namespace slopstudio {
namespace {
constexpr qint64 maximumBytes = 1024 * 1024;
bool fail(QString* error, const char* message)
{
	if (error) { *error = QCoreApplication::translate("SlopStudioWorkspace", message); } return false;
}
QString portable(const QString& path, const QString& workspacePath)
{
	return path.isEmpty() ? QString() : QDir(QFileInfo(workspacePath).absolutePath()).relativeFilePath(QFileInfo(path).absoluteFilePath());
}
bool validText(const QJsonValue& value, int maximum = 4096)
{
	if (!value.isString() || value.toString().size() > maximum) { return false; }
	for (const QChar ch : value.toString()) { if (ch.unicode() < 32) { return false; } }
	return true;
}
bool localReference(const QString& path)
{
	// No URIs, drive-relative paths or device namespaces. External local paths
	// and ../ references are intentional: opening never executes their contents.
	if (path.contains(QStringLiteral("://")) || path.startsWith(QStringLiteral("\\\\?\\")) || path.startsWith(QStringLiteral("\\\\.\\"))) { return false; }
	const auto colon = path.indexOf(':');
	return colon < 0 || (colon == 1 && path[0].isLetter() && path.size() > 2 && (path[2] == '/' || path[2] == '\\') && path.lastIndexOf(':') == 1);
}
QByteArray digest(const QByteArray& bytes) { return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256); }
}

QStringList workspaceModuleIds()
{
	return {QStringLiteral("workspace"), QStringLiteral("levels"), QStringLiteral("models"), QStringLiteral("textures"), QStringLiteral("audio"),
		QStringLiteral("packages"), QStringLiteral("code"), QStringLiteral("shaders"), QStringLiteral("build"), QStringLiteral("settings")};
}

QJsonObject workspaceDocumentJson(const WorkspaceDocument& document, const QString& path)
{
	QJsonArray code;
	for (const auto& file : document.codeFiles) { code.append(portable(file, path)); }
	auto extensions = document.extensions;
	if (!document.modelSources.isEmpty()) {
		QJsonArray models;
		for (const auto& file : document.modelSources) { models.append(portable(file, path)); }
		extensions.insert(QStringLiteral("slopstudio.modelSources"), models);
	}
	if (!document.secondCodeFiles.isEmpty()) {
		QJsonArray secondFiles;
		for (const auto& file : document.secondCodeFiles) { secondFiles.append(portable(file, path)); }
		QJsonObject split {{QStringLiteral("files"), secondFiles}, {QStringLiteral("activeGroup"), document.activeCodeGroup == 1 ? 1 : 0}};
		if (!document.currentSecondCodeFile.isEmpty()) {
			split.insert(QStringLiteral("currentFile"), portable(document.currentSecondCodeFile, path));
		}
		extensions.insert(QStringLiteral("slopstudio.codeSplit"), split);
	}
	return {{"format", QStringLiteral("slopstudio-workspace")}, {"version", 1},
		{"project", portable(document.projectPath, path)}, {"package", portable(document.packagePath, path)},
		{"map", portable(document.mapPath, path)}, {"mapName", document.mapName}, {"codeFiles", code},
		{"currentCodeFile", portable(document.currentCodeFile, path)}, {"activeModule", document.activeModule},
		{"assetSelections", document.assetSelections}, {"extensions", extensions}};
}

bool parseWorkspaceDocument(const QByteArray& bytes, const QString& path, WorkspaceDocument* document, QString* error)
{
	if (error) { error->clear(); }
	if (!document || path.isEmpty() || bytes.isEmpty() || bytes.size() > maximumBytes) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Workspace files must contain 1–1,048,576 bytes."));
	}
	QJsonParseError parseError;
	const auto json = QJsonDocument::fromJson(bytes, &parseError);
	if (parseError.error != QJsonParseError::NoError || !json.isObject()) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "The workspace is not a valid JSON object."));
	}
	const auto object = json.object();
	if (!isCurrentOrLegacyStudioName(object.value("format").toString(), QStringLiteral("slopstudio-workspace")) || !object.value("version").isDouble() || object.value("version").toDouble() != 1) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unsupported workspace format or version. This reader supports version 1."));
	}
	const QSet<QString> keys {"format", "version", "project", "package", "map", "mapName", "codeFiles", "currentCodeFile", "activeModule", "assetSelections", "extensions"};
	for (auto it = object.begin(); it != object.end(); ++it) {
		if (!keys.contains(it.key())) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unknown workspace field. Custom metadata belongs in extensions.")); }
	}
	WorkspaceDocument parsed;
	const auto resolve = [&](const char* key, QString* target) {
		const auto value = object.value(QLatin1String(key));
		if (value.isUndefined()) { return true; }
		if (!validText(value) || !localReference(value.toString())) { return false; }
		const auto relative = QDir::fromNativeSeparators(value.toString());
		*target = relative.isEmpty() ? QString() : QDir::cleanPath(QDir(QFileInfo(path).absolutePath()).absoluteFilePath(relative));
		return true;
	};
	if (!resolve("project", &parsed.projectPath) || !resolve("package", &parsed.packagePath) || !resolve("map", &parsed.mapPath) || !resolve("currentCodeFile", &parsed.currentCodeFile)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Workspace references must be bounded local filesystem paths."));
	}
	if (object.contains("mapName")) {
		if (!validText(object.value("mapName"), 64)) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace map name.")); }
		parsed.mapName = object.value("mapName").toString();
		if (!parsed.mapName.isEmpty() && parsed.mapPath.isEmpty()) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "A workspace map name requires a map path.")); }
	}
	if (object.contains("activeModule")) {
		if (!object.value("activeModule").isString() || !workspaceModuleIds().contains(object.value("activeModule").toString())) {
			return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unknown workspace module."));
		}
		parsed.activeModule = object.value("activeModule").toString();
	}
	if (object.contains("codeFiles")) {
		const auto value = object.value("codeFiles");
		if (!value.isArray() || value.toArray().size() > 128) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "A workspace supports at most 128 code files.")); }
		for (const auto& entry : value.toArray()) {
			if (!validText(entry) || entry.toString().isEmpty() || !localReference(entry.toString())) {
				return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace code file reference."));
			}
			const auto file = QDir::cleanPath(QDir(QFileInfo(path).absolutePath()).absoluteFilePath(QDir::fromNativeSeparators(entry.toString())));
			if (!parsed.codeFiles.contains(file)) { parsed.codeFiles << file; }
		}
	}
	if (!parsed.currentCodeFile.isEmpty() && !parsed.codeFiles.contains(parsed.currentCodeFile)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "The active code file must belong to the workspace code files."));
	}
	if (object.contains("assetSelections")) {
		if (!object.value("assetSelections").isObject()) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace asset selections.")); }
		parsed.assetSelections = object.value("assetSelections").toObject();
		for (auto it = parsed.assetSelections.begin(); it != parsed.assetSelections.end(); ++it) {
			if (!QStringList{"textures", "models", "audio"}.contains(it.key()) || !validText(it.value()) ||
				!normalizePackageVirtualPath(it.value().toString(), false).isSafe() || parsed.packagePath.isEmpty()) {
				return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Asset selections require a package and safe virtual paths for textures, models or audio."));
			}
		}
	}
	if (object.contains("extensions")) {
		if (!object.value("extensions").isObject()) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Workspace extensions must be an object.")); }
		parsed.extensions = object.value("extensions").toObject();
		// The modeller's open sources, kept in extensions for older readers.
		auto models = parsed.extensions.take(QStringLiteral("slopstudio.modelSources"));
		// VibeStudio, the studio's former name, wrote the same list under its own key.
		const auto legacyModels = parsed.extensions.take(legacyStudioId(QStringLiteral("slopstudio.modelSources")));
		if (models.isUndefined()) { models = legacyModels; }
		if (!models.isUndefined()) {
			if (!models.isArray() || models.toArray().size() > 32) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "A workspace keeps at most 32 model sources.")); }
			for (const auto& entry : models.toArray()) {
				const auto text = entry.toString();
				const bool source = text.endsWith(QStringLiteral(".mesh.json"), Qt::CaseInsensitive) || text.endsWith(QStringLiteral(".model.json"), Qt::CaseInsensitive) ||
					text.endsWith(QStringLiteral(".assembly.json"), Qt::CaseInsensitive);
				if (!validText(entry) || text.isEmpty() || !localReference(text) || !source) {
					return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace model source reference."));
				}
				const auto file = QDir::cleanPath(QDir(QFileInfo(path).absolutePath()).absoluteFilePath(QDir::fromNativeSeparators(text)));
				if (!parsed.modelSources.contains(file)) { parsed.modelSources << file; }
			}
		}
		// Split Code view state, kept in extensions for v1 backwards compatibility.
		const auto splitValue = parsed.extensions.take(QStringLiteral("slopstudio.codeSplit"));
		if (!splitValue.isUndefined()) {
			if (!splitValue.isObject()) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace split code layout.")); }
			const auto split = splitValue.toObject();
			const auto files = split.value(QStringLiteral("files"));
			if (!files.isArray() || files.toArray().size() > 128) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace split code files.")); }
			for (const auto& entry : files.toArray()) {
				if (!validText(entry) || entry.toString().isEmpty() || !localReference(entry.toString())) {
					return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace split code file reference."));
				}
				const auto file = QDir::cleanPath(QDir(QFileInfo(path).absolutePath()).absoluteFilePath(QDir::fromNativeSeparators(entry.toString())));
				if (!parsed.secondCodeFiles.contains(file)) { parsed.secondCodeFiles << file; }
			}
			if (split.contains(QStringLiteral("currentFile"))) {
				const auto current = split.value(QStringLiteral("currentFile"));
				if (!validText(current) || !localReference(current.toString())) {
					return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace active split code file."));
				}
				if (!current.toString().isEmpty()) {
					parsed.currentSecondCodeFile = QDir::cleanPath(QDir(QFileInfo(path).absolutePath()).absoluteFilePath(QDir::fromNativeSeparators(current.toString())));
					if (!parsed.secondCodeFiles.contains(parsed.currentSecondCodeFile)) {
						return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "The active split code file must belong to the split code files."));
					}
				}
			}
			if (split.contains(QStringLiteral("activeGroup"))) {
				const auto groupValue = split.value(QStringLiteral("activeGroup"));
				if (!groupValue.isDouble() || (groupValue.toDouble() != 0 && groupValue.toDouble() != 1)) {
					return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Invalid workspace active code group."));
				}
				parsed.activeCodeGroup = int(groupValue.toDouble());
			}
		}
	}
	*document = std::move(parsed); return true;
}

bool readWorkspaceDocument(const QString& path, WorkspaceDocument* document, QByteArray* revision, QString* error)
{
	QFile file(path);
	if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly) || file.size() > maximumBytes) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unable to read the workspace, or it exceeds 1 MiB."));
	}
	const auto bytes = file.read(maximumBytes + 1);
	if (file.error() != QFile::NoError) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unable to read the workspace, or it exceeds 1 MiB.")); }
	if (!parseWorkspaceDocument(bytes, path, document, error)) { return false; }
	if (revision) { *revision = digest(bytes); } return true;
}

bool writeWorkspaceDocument(const QString& path, const WorkspaceDocument& document, const QByteArray& expected, QByteArray* revision, QString* error)
{
	if (error) { error->clear(); }
	const QFileInfo info(path);
	const auto directory = QDir(info.absolutePath()).canonicalPath();
	if (path.isEmpty() || !isWorkspaceDocumentPath(info.fileName()) || directory.isEmpty() || info.isSymLink() ||
		(!expected.isEmpty() && expected.size() != 32)) {
		return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Choose a .slopworkspace file in an existing folder, with no symbolic-link destination."));
	}
	const auto bytes = QJsonDocument(workspaceDocumentJson(document, info.absoluteFilePath())).toJson();
	WorkspaceDocument checked;
	if (!parseWorkspaceDocument(bytes, info.absoluteFilePath(), &checked, error)) { return false; }
	const auto destination = QDir(directory).filePath(info.fileName());
	QLockFile lock(destination + QStringLiteral(".lock"));
	if (!lock.tryLock(0)) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Another writer is saving this workspace.")); }
	const auto unchanged = [&] {
		QFileInfo current(path);
		if (current.isSymLink() || QDir(current.absolutePath()).canonicalPath() != directory || current.exists() != !expected.isEmpty()) { return false; }
		if (expected.isEmpty()) { return true; }
		WorkspaceDocument existing; QByteArray actual;
		return readWorkspaceDocument(destination, &existing, &actual, error) && actual == expected;
	};
	if (!unchanged()) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "The workspace destination changed or already exists. Review it before replacing it.")); }
	if (expected.isEmpty()) {
		QTemporaryFile file(QDir(directory).filePath(QStringLiteral(".slopworkspace-XXXXXX.tmp")));
		if (!file.open() || file.write(bytes) != bytes.size() || !file.flush()) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unable to write the workspace.")); }
		file.close();
		if (!unchanged() || !file.rename(destination)) { return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unable to publish the workspace without replacing an existing file.")); }
		file.setAutoRemove(false);
	} else {
		QSaveFile file(destination); file.setDirectWriteFallback(false);
		if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !unchanged() || !file.commit()) {
			return fail(error, QT_TRANSLATE_NOOP("SlopStudioWorkspace", "Unable to commit the workspace; the saved version was retained."));
		}
	}
	if (revision) { *revision = digest(bytes); } return true;
}

QStringList workspaceMissingReferences(const WorkspaceDocument& document)
{
	QStringList paths = document.codeFiles + document.secondCodeFiles + document.modelSources;
	paths << document.projectPath << document.packagePath << document.mapPath;
	QStringList missing;
	for (const auto& path : paths) { if (!path.isEmpty() && !QFileInfo::exists(path) && !missing.contains(path)) { missing << path; } }
	return missing;
}
} // namespace slopstudio
