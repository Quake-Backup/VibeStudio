#pragma once

#include "cli/format_commands.h"

namespace slopstudio::cli {

FormatCliResult runFontGenerateCli(const QStringList& args);
FormatCliResult runFontConvertCli(const QStringList& args);
FormatCliResult runFontValidateCli(const QStringList& args);
FormatCliResult runFontRenderCli(const QStringList& args);

} // namespace slopstudio::cli
