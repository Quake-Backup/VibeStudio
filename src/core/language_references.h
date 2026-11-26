#pragma once

#include "core/language_server.h"
#include "core/project_text_search.h"

namespace slopstudio {

struct LanguageReferenceRequest {
	QString rootPath, symbol, provider;
	LanguageReferences references;
	QVector<AssetTextBuffer> buffers;
	std::function<bool()> isCancelled;
	std::function<void(int files, int matches)> progress;
};

// Reads only referenced project files through the shared text codec. Live
// snapshots override disk, including deleted open files. Returns navigation
// matches with hashes and exact ranges; never proposes or writes replacements.
// Run off the UI thread. Sources total at most 64 MiB; previews at most 4 MiB.
AssetTextSearchReport prepareLanguageReferences(const LanguageReferenceRequest& request);

// A place a name is defined: its file and 1-based line and column.
struct CodeTextReferenceLocation {
	QString filePath;
	int line = 0;
	int column = 0;
};

// The built-in Find All References and rename, for files no language server
// shares: a whole-word search of the language's files whose hits are each
// told apart as code, comment or string by the script tokenizer.
struct CodeTextReferenceRequest {
	// The search; for a rename, a dry-run replace with the new name.
	AssetTextSearchRequest search;
	// Where the name is defined, best first: those hits are listed first.
	QVector<CodeTextReferenceLocation> definitions;
	// A rename leaves hits in comments and strings unchanged unless set; a
	// reference list always lists them, tagged.
	bool includeCommentsAndStrings = false;
};

struct CodeTextReferenceReport {
	AssetTextSearchReport report;
	// One per report.matches entry: "code", "comment" or "string".
	QStringList contexts;
	// One per report.matches entry: a hit at one of the definitions.
	QVector<bool> definitions;
	// Rename hits left out because they lie in a comment or a string.
	int commentsLeftOut = 0;
	int stringsLeftOut = 0;
};

// Runs the search, reads each matched file's text (the open snapshot, or the
// saved file checked against the search's hash) as its language, tags the
// hits and puts the definitions first. For a rename without
// includeCommentsAndStrings, comment and string hits are dropped and each
// file's change is prepared again from the code hits alone. Run off the UI
// thread; never writes.
CodeTextReferenceReport prepareCodeTextReferences(const CodeTextReferenceRequest& request);
// A context id ("code", "comment", "string", or "definition") in words.
QString codeTextReferenceContextLabel(const QString& context);

} // namespace slopstudio
