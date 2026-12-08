#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace slopstudio::cli {

struct FormatCliResult {
	int exitCode = 0;
	QString error;
	QJsonObject payload;
	QStringList lines;
};

FormatCliResult runCinematicInspectCli(const QStringList& args);
FormatCliResult runCinematicExportCli(const QStringList& args);
FormatCliResult runCinematicEncodeCli(const QStringList& args);
FormatCliResult runFontInspectCli(const QStringList& args);
FormatCliResult runAudioConvertCli(const QStringList& args);
FormatCliResult runPaletteConvertCli(const QStringList& args);
FormatCliResult runBspDecompileCli(const QStringList& args);
FormatCliResult runBspEntitiesCli(const QStringList& args);
FormatCliResult runBspExtractTexturesCli(const QStringList& args);
FormatCliResult runProcInspectCli(const QStringList& args);
FormatCliResult runProcExportCli(const QStringList& args);
FormatCliResult runCmExportCli(const QStringList& args);
FormatCliResult runMapConvertUdmfCli(const QStringList& args);
FormatCliResult runModelConvertCli(const QStringList& args);

} // namespace slopstudio::cli
