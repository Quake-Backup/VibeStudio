#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct CodeCheckCliResult {
	// 0 when nothing was found, 4 when a problem was found or not every file
	// could be listed, 1 when the path cannot be read, 2 for a usage error.
	int exitCode = 0;
	// A usage or read failure; nothing else is reported then.
	QString error;
	QJsonObject payload;
	QStringList lines;
};

// code check <file|folder> [--max-files N]: the checks the Code page's
// Problems list runs on an open document (core/advanced_studio.h,
// codeTextDiagnostics), on one file or on every file the Code page's Files
// panel lists under a folder. Each finding names its file, line and column.
CodeCheckCliResult runCodeCheck(const QString& path, const QStringList& arguments);

} // namespace slopstudio::cli
