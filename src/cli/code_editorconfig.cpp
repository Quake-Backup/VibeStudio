#include "cli/code_editorconfig.h"

#include "core/editor_config.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <algorithm>

namespace slopstudio::cli {
namespace {
struct Text {
	Q_DECLARE_TR_FUNCTIONS(CodeEditorConfigCli)
};
} // namespace

CodeEditorConfigCliResult runCodeEditorConfig(const QString& path, const QStringList& arguments)
{
	Q_UNUSED(arguments);
	CodeEditorConfigCliResult result;
	if (path.trimmed().isEmpty() || path.startsWith(QStringLiteral("--"))) {
		result.exitCode = 2;
		result.error = Text::tr("code editorconfig requires a file path.");
		return result;
	}
	const QFileInfo info(path);
	if (info.isDir()) {
		result.exitCode = 2;
		result.error = Text::tr("%1 is a folder. Name a file in it; the file need not exist yet.").arg(QDir::toNativeSeparators(info.absoluteFilePath()));
		return result;
	}
	if (!QFileInfo(info.absolutePath()).isDir()) {
		result.exitCode = 1;
		result.error = Text::tr("There is no folder at %1.").arg(QDir::toNativeSeparators(info.absolutePath()));
		return result;
	}
	const EditorConfigSettings settings = resolveEditorConfig(path);
	result.payload.insert(QStringLiteral("editorconfig"), editorConfigJson(settings));
	const QString shown = QDir::toNativeSeparators(settings.path);
	if (!settings.applies()) {
		result.lines << Text::tr("No .editorconfig property applies to %1.").arg(shown);
	} else {
		result.lines << Text::tr("EditorConfig for %1:").arg(shown);
		qsizetype width = 0;
		for (const EditorConfigProperty& property : settings.properties) {
			width = std::max(width, property.name.size() + property.value.size() + 3);
		}
		for (const EditorConfigProperty& property : settings.properties) {
			const QString pair = QStringLiteral("%1 = %2").arg(property.name, property.value);
			result.lines << QStringLiteral("  %1  %2:%3 [%4]").arg(pair.leftJustified(width), QDir::toNativeSeparators(property.file)).arg(property.line).arg(property.section);
		}
		result.lines << Text::tr("In effect: %1").arg(editorConfigSummary(settings));
	}
	QStringList read;
	for (const EditorConfigFile& file : settings.files) {
		QString entry = QDir::toNativeSeparators(file.path);
		if (file.root) {
			entry = Text::tr("%1 (root)").arg(entry);
		}
		if (!file.error.isEmpty()) {
			entry = Text::tr("%1 (not read: %2)").arg(entry, file.error);
		}
		read << entry;
	}
	result.lines << (read.isEmpty() ? Text::tr("No .editorconfig file was found above it.") : Text::tr("Read: %1").arg(read.join(QStringLiteral(", "))));
	for (const QString& warning : settings.warnings) {
		result.lines << Text::tr("Warning: %1").arg(warning);
	}
	return result;
}

} // namespace slopstudio::cli
