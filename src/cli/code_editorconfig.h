#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct CodeEditorConfigCliResult {
	// 0 once resolved (whether or not anything applies), 1 when neither the
	// file nor its folder exists, 2 for a usage error.
	int exitCode = 0;
	// A usage or path failure; nothing else is reported then.
	QString error;
	QJsonObject payload;
	QStringList lines;
};

// code editorconfig <file>: the .editorconfig properties that apply to a file
// (core/editor_config.h), as the Code page uses them, each with the file,
// line and section that set it, and the .editorconfig files read on the way
// up. The file need not exist yet; its folder must.
CodeEditorConfigCliResult runCodeEditorConfig(const QString& path, const QStringList& arguments);

} // namespace slopstudio::cli
