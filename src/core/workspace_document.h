#pragma once

#include <QJsonObject>
#include <QStringList>

namespace slopstudio {

// Portable references to saved work, distinct from the project build manifest
// and from each editor's native document, undo history and recovery store.
struct WorkspaceDocument {
	QString projectPath, packagePath, mapPath, mapName;
	QStringList codeFiles;
	QString currentCodeFile;
	// Split Code editor state (optional). Stored in extensions under
	// "slopstudio.codeSplit" so version-1 readers without it stay compatible.
	QStringList secondCodeFiles;
	QString currentSecondCodeFile;
	int activeCodeGroup = 0;
	QString activeModule = QStringLiteral("workspace");
	QJsonObject assetSelections; // textures/models/audio -> package virtual path
	// Editable model sources open in the modeller (.mesh.json, .model.json,
	// .assembly.json). Stored in extensions under "slopstudio.modelSources",
	// so version-1 readers without it keep the file readable.
	QStringList modelSources;
	QJsonObject extensions; // opaque, preserved by version-1 readers/writers
};

QStringList workspaceModuleIds();
QJsonObject workspaceDocumentJson(const WorkspaceDocument& document, const QString& workspacePath);
bool parseWorkspaceDocument(const QByteArray& bytes, const QString& workspacePath, WorkspaceDocument* document, QString* error = nullptr);
bool readWorkspaceDocument(const QString& path, WorkspaceDocument* document, QByteArray* revision = nullptr, QString* error = nullptr);
// Empty expectedRevision requires a new file. A SHA-256 revision permits
// replacement only of the exact compatible workspace that was reviewed.
bool writeWorkspaceDocument(const QString& path, const WorkspaceDocument& document, const QByteArray& expectedRevision = {},
	QByteArray* revision = nullptr, QString* error = nullptr);
QStringList workspaceMissingReferences(const WorkspaceDocument& document);

} // namespace slopstudio
