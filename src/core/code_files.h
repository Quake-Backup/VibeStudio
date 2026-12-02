#pragma once

#include "core/operation_state.h"
#include "core/studio_query.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace slopstudio {

struct CodeFileEntry {
	QString filePath;
	QString relativePath;
	QString languageId;
	qint64 sizeBytes = 0;
	QString kind;
};

struct CodeFilesRequest {
	QString rootPath;
	int maxFiles = 4000;
	int maxEntries = 100000;
	// Also discover assets and package files opened by the other studio surfaces.
	bool includeAssets = false;
	std::function<bool()> isCancelled;
	std::function<void(int files, int entries)> progress;
};

struct CodeFilesResult {
	QString rootPath;
	QVector<CodeFileEntry> files;
	bool complete = true;
	bool cancelled = false;
	int entriesVisited = 0;
	int directoriesExcluded = 0;
	int linksExcluded = 0;
	QString error;
	QStringList warnings;
	OperationState state = OperationState::Idle;
};

// Filename classification only. Opening a file still validates its encoding,
// size and editability through the text-document service. This is the one
// table of languages: the editor's highlighter (app/syntax_highlight) maps the
// same ids to its descriptors. A suffix decides first; an extensionless file,
// or one whose suffix says nothing (".txt", ".lmp"), is matched by its Doom
// lump name ("DECORATE", "zmapinfo.txt", "SNDINFO.lmp").
QString codeFileLanguageId(const QString& path);
// Every id codeFileLanguageId() can return, "plain-text" last.
QStringList codeFileLanguageIds();
// What selects a language, for display: ".qc" suffixes, "progs.src" file
// names and "DECORATE" lump names. Empty for an unknown id.
QStringList codeFileLanguagePatterns(const QString& languageId);
bool isCodeFileCandidate(const QString& path);
QString projectFileKindId(const QString& path);
bool isExcludedCodeDirectory(const QString& path);
// Manifest-configured generated/output folders under rootPath (outputFolder,
// tempFolder, release.outputFolder) that Code tree, Quick Open, Workspace
// Search and Project Search all skip congruently. Never excludes rootPath
// itself or an explicit source/package folder.
QStringList projectExcludedDirectoryPaths(const QString& rootPath);
bool isExcludedProjectDirectory(const QString& path, const QStringList& excludedPaths);
StudioQueryProperties codeFileQueryProperties(const CodeFileEntry& file);
CodeFilesResult listCodeFiles(const CodeFilesRequest& request);

} // namespace slopstudio
