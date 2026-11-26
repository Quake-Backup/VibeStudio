#include "cli/level_map_script.h"

#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/level_map_script.h"
#include "core/text_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QSet>

namespace slopstudio::cli {
namespace {
struct Text {
	Q_DECLARE_TR_FUNCTIONS(LevelMapScriptCli)
};

// Bounds on what --script-folder reads, so a mistaken root does not read a
// whole drive.
constexpr int kFolderFileLimit = 4000;
constexpr qint64 kFolderByteLimit = 64ll * 1024 * 1024;

} // namespace

LevelMapScriptCliResult runLevelMapScript(const QStringList& arguments)
{
	LevelMapScriptCliResult result;
	const auto fail = [&](int code, const QString& message) {
		result.exitCode = code;
		result.error = message;
		return result;
	};
	const QSet<QString> flags {"--cli", "--json", "--quiet", "--verbose", "--dry-run", "--overwrite"};
	const QSet<QString> options {"--script", "--include-script", "--script-folder", "--output", "--engine", "--settings-file", "--locale", "--catalog-root"};
	const QSet<QString> repeatable {"--include-script", "--script-folder"};
	QSet<QString> seen;
	QHash<QString, QStringList> values;
	QStringList positional;
	for (qsizetype i = 1; i < arguments.size(); ++i) {
		const QString arg = arguments[i];
		if (!arg.startsWith(QStringLiteral("--"))) {
			positional << arg;
			continue;
		}
		const auto equal = arg.indexOf(QLatin1Char('='));
		const QString name = equal < 0 ? arg : arg.left(equal);
		if (seen.contains(name) && !repeatable.contains(name)) {
			return fail(2, Text::tr("Repeated option: %1.").arg(name));
		}
		seen.insert(name);
		if (flags.contains(name) && equal < 0) {
			continue;
		}
		if (!options.contains(name)) {
			return fail(2, Text::tr("Unexpected option: %1.").arg(arg));
		}
		QString value;
		if (equal >= 0) {
			value = arg.mid(equal + 1);
		} else if (i + 1 < arguments.size() && !arguments[i + 1].startsWith(QStringLiteral("--"))) {
			value = arguments[++i];
		}
		if (value.trimmed().isEmpty()) {
			return fail(2, Text::tr("Missing value for %1.").arg(name));
		}
		values[name] << value;
	}
	// positional: map, script|script-add-function|script-new, <map>[, <name>]
	const QString action = positional.value(1).toLower();
	const bool report = action == QStringLiteral("script");
	const bool addFunction = action == QStringLiteral("script-add-function");
	const bool create = action == QStringLiteral("script-new");
	if (report && positional.size() != 3) {
		return fail(2, Text::tr("Expected map script <map>, with --script, --include-script and --script-folder to choose the scripts read."));
	}
	if (addFunction && positional.size() != 4) {
		return fail(2, Text::tr("Expected map script-add-function <map> <name> --output <script>; --dry-run checks without writing."));
	}
	if (create && positional.size() != 3) {
		return fail(2, Text::tr("Expected map script-new <map> --output <script>; --dry-run checks without writing."));
	}
	if (!report && !addFunction && !create) {
		return fail(2, Text::tr("Expected map script, map script-add-function or map script-new."));
	}
	const bool writes = addFunction || create;
	if (writes && values.value(QStringLiteral("--output")).isEmpty()) {
		return fail(2, Text::tr("This command writes a script and requires --output; --dry-run checks without writing."));
	}
	if (!writes && (seen.contains(QStringLiteral("--output")) || seen.contains(QStringLiteral("--dry-run")) || seen.contains(QStringLiteral("--overwrite")))) {
		return fail(2, Text::tr("--output, --dry-run and --overwrite go with map script-add-function and map script-new."));
	}
	if (create && (seen.contains(QStringLiteral("--script")) || seen.contains(QStringLiteral("--include-script")) || seen.contains(QStringLiteral("--script-folder")))) {
		return fail(2, Text::tr("map script-new writes a new script; --script, --include-script and --script-folder do not apply."));
	}

	const QString mapPath = QFileInfo(positional[2]).absoluteFilePath();
	if (!QFileInfo(mapPath).isFile()) {
		return fail(3, Text::tr("The map does not exist: %1").arg(QDir::toNativeSeparators(mapPath)));
	}
	QString error;
	LevelMapDocument document;
	if (!loadLevelMap({mapPath, QString(), values.value(QStringLiteral("--engine")).value(0)}, &document, &error)) {
		return fail(4, error);
	}
	if (!levelMapIsIdTech4(document)) {
		return fail(4, Text::tr("Map scripts belong to idTech4 maps; %1 is not one (an idTech4 map starts with a Version line, or pass --engine doom3).")
						   .arg(QDir::toNativeSeparators(mapPath)));
	}

	if (create) {
		const LevelMapScriptTemplate made = levelMapScriptTemplate(mapPath, &document);
		const QString output = QFileInfo(values.value(QStringLiteral("--output")).first()).absoluteFilePath();
		const TextFileWriteTarget target = inspectTextWriteTarget(output);
		if (!target.isValid()) {
			return fail(4, target.error);
		}
		if (target.existed && !seen.contains(QStringLiteral("--overwrite"))) {
			return fail(4, Text::tr("%1 already exists; pass --overwrite to replace it.").arg(QDir::toNativeSeparators(output)));
		}
		const TextFileSaveResult saved = saveTextFileAs(decodeTextFile(QByteArray()), made.text, target, seen.contains(QStringLiteral("--dry-run")));
		if (!saved.succeeded) {
			return fail(4, saved.error);
		}
		const bool written = !saved.dryRun && saved.changed;
		result.payload.insert(QStringLiteral("map"), mapPath);
		result.payload.insert(QStringLiteral("output"), output);
		result.payload.insert(QStringLiteral("dryRun"), saved.dryRun);
		result.payload.insert(QStringLiteral("scriptWritten"), written);
		result.payload.insert(QStringLiteral("namespace"), made.namespaceName);
		result.payload.insert(QStringLiteral("mainFunction"), made.mainFunction);
		result.payload.insert(QStringLiteral("worldspawnKey"), made.worldspawnKey);
		result.payload.insert(QStringLiteral("line"), made.line);
		result.payload.insert(QStringLiteral("column"), made.column);
		result.payload.insert(QStringLiteral("text"), made.text);
		result.lines << (written ? Text::tr("Wrote a new map script to %1.").arg(QDir::toNativeSeparators(output))
								 : Text::tr("Would write a new map script to %1 (dry run).").arg(QDir::toNativeSeparators(output)));
		result.lines << Text::tr("Its main runs when worldspawn has the key %1 with the value %2.").arg(made.worldspawnKey, made.mainFunction);
		if (QDir::cleanPath(output).compare(QDir::cleanPath(levelMapCompanionScriptPath(mapPath)), Qt::CaseInsensitive) != 0) {
			result.lines << Text::tr("The game only reads the script beside the map: %1.").arg(QDir::toNativeSeparators(levelMapCompanionScriptPath(mapPath)));
		}
		return result;
	}

	// The map's script, and the scripts it is compiled with.
	LevelMapScriptRequest request;
	request.mapPath = mapPath;
	request.scriptPath = seen.contains(QStringLiteral("--script")) ? QFileInfo(values.value(QStringLiteral("--script")).first()).absoluteFilePath()
																	: levelMapCompanionScriptPath(mapPath);
	TextFileDocument scriptDocument = decodeTextFile(QByteArray());
	if (QFileInfo(request.scriptPath).isFile()) {
		scriptDocument = readTextFile(request.scriptPath);
		if (!scriptDocument.editable()) {
			return fail(3, Text::tr("The script could not be read: %1 (%2)").arg(QDir::toNativeSeparators(request.scriptPath), scriptDocument.error));
		}
		request.scriptExists = true;
		request.scriptText = scriptDocument.text;
	} else if (seen.contains(QStringLiteral("--script"))) {
		return fail(3, Text::tr("The script does not exist: %1").arg(QDir::toNativeSeparators(request.scriptPath)));
	}
	QSet<QString> added {QDir::cleanPath(request.scriptPath).toCaseFolded()};
	const auto addSource = [&](const QString& path, bool required) {
		const QString absolute = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
		if (added.contains(absolute.toCaseFolded())) {
			return true;
		}
		const TextFileDocument source = readTextFile(absolute);
		if (!source.editable()) {
			if (required) {
				error = Text::tr("The script could not be read: %1 (%2)").arg(QDir::toNativeSeparators(absolute), source.error);
				return false;
			}
			return true;
		}
		added.insert(absolute.toCaseFolded());
		request.extraSources.push_back({absolute, source.text});
		return true;
	};
	for (const QString& path : values.value(QStringLiteral("--include-script"))) {
		if (!addSource(path, true)) {
			return fail(3, error);
		}
	}
	qint64 folderBytes = 0;
	int folderFiles = 0;
	for (const QString& folder : values.value(QStringLiteral("--script-folder"))) {
		const QString root = QFileInfo(folder).absoluteFilePath();
		if (!QFileInfo(root).isDir()) {
			return fail(3, Text::tr("The script folder does not exist: %1").arg(QDir::toNativeSeparators(root)));
		}
		QDirIterator iterator(root, {QStringLiteral("*.script")}, QDir::Files, QDirIterator::Subdirectories);
		QStringList found;
		while (iterator.hasNext()) {
			found << iterator.next();
		}
		found.sort(Qt::CaseInsensitive);
		for (const QString& path : std::as_const(found)) {
			if (++folderFiles > kFolderFileLimit || folderBytes + QFileInfo(path).size() > kFolderByteLimit) {
				return fail(4, Text::tr("--script-folder holds more scripts than this command reads (%1 files or 64 MiB).").arg(kFolderFileLimit));
			}
			folderBytes += QFileInfo(path).size();
			addSource(path, false);
		}
	}
	// #include lines resolve against the game folder, as the game's file
	// system does; a missing one is listed, not an error.
	QStringList missingIncludes;
	if (request.scriptExists) {
		const QString gameFolder = levelMapScriptGameFolder(mapPath);
		for (const IdTech4ScriptInclude& include : parseIdTech4Script(request.scriptText).includes) {
			const QString candidate = gameFolder.isEmpty() ? QString() : QDir(gameFolder).filePath(include.path);
			if (!candidate.isEmpty() && QFileInfo(candidate).isFile()) {
				addSource(candidate, false);
			} else {
				missingIncludes << include.path;
			}
		}
	}
	const LevelMapScriptReport scriptReport = levelMapScriptReport(document, request);

	if (report) {
		result.payload = levelMapScriptReportJson(scriptReport);
		result.payload.insert(QStringLiteral("missingIncludes"), QJsonArray::fromStringList(missingIncludes));
		result.lines = levelMapScriptReportLines(scriptReport);
		if (!missingIncludes.isEmpty()) {
			result.lines << Text::tr("Includes not found in the game folder: %1").arg(missingIncludes.join(QStringLiteral(", ")));
		}
		return result;
	}

	// map script-add-function
	const QString functionName = positional[3].trimmed();
	const QString output = QFileInfo(values.value(QStringLiteral("--output")).first()).absoluteFilePath();
	result.payload.insert(QStringLiteral("map"), mapPath);
	result.payload.insert(QStringLiteral("script"), request.scriptPath);
	result.payload.insert(QStringLiteral("scriptFound"), request.scriptExists);
	result.payload.insert(QStringLiteral("function"), functionName);
	result.payload.insert(QStringLiteral("output"), output);
	// Already in the program (perhaps in another script): nothing to add.
	const IdTech4ScriptSymbolIndex symbols = idTech4ScriptSymbolIndex(scriptReport.outlines);
	const IdTech4ScriptFunctionLocation existing = idTech4ScriptFindFunction(symbols, functionName);
	if (existing.isValid() && scriptReport.outlines.at(existing.source).functions.at(existing.function).definition) {
		const IdTech4ScriptFunction& function = scriptReport.outlines.at(existing.source).functions.at(existing.function);
		const QString where = scriptReport.sources.at(existing.source).path;
		result.payload.insert(QStringLiteral("changed"), false);
		result.payload.insert(QStringLiteral("alreadyDefined"), true);
		result.payload.insert(QStringLiteral("definedIn"), where);
		result.payload.insert(QStringLiteral("line"), function.line);
		result.payload.insert(QStringLiteral("column"), function.column);
		result.payload.insert(QStringLiteral("scriptWritten"), false);
		result.payload.insert(QStringLiteral("dryRun"), seen.contains(QStringLiteral("--dry-run")));
		result.lines << Text::tr("%1 is already defined in %2 at line %3; nothing changed.").arg(function.qualifiedName, QDir::toNativeSeparators(where)).arg(function.line);
		return result;
	}
	const LevelMapScriptEdit edit = levelMapScriptAddFunction(request.scriptText, functionName);
	if (!edit.succeeded) {
		return fail(4, edit.error);
	}
	const TextFileWriteTarget target = inspectTextWriteTarget(output);
	if (!target.isValid()) {
		return fail(4, target.error);
	}
	if (target.existed && !seen.contains(QStringLiteral("--overwrite"))) {
		return fail(4, Text::tr("%1 already exists; pass --overwrite to replace it.").arg(QDir::toNativeSeparators(output)));
	}
	const TextFileSaveResult saved = saveTextFileAs(scriptDocument, edit.text, target, seen.contains(QStringLiteral("--dry-run")));
	if (!saved.succeeded) {
		return fail(4, saved.error);
	}
	const bool written = !saved.dryRun && saved.changed;
	result.payload.insert(QStringLiteral("changed"), edit.changed);
	result.payload.insert(QStringLiteral("alreadyDefined"), edit.alreadyDefined);
	result.payload.insert(QStringLiteral("line"), edit.line);
	result.payload.insert(QStringLiteral("column"), edit.column);
	result.payload.insert(QStringLiteral("createdNamespaces"), QJsonArray::fromStringList(edit.createdNamespaces));
	result.payload.insert(QStringLiteral("insertedText"), edit.insertedText);
	result.payload.insert(QStringLiteral("dryRun"), saved.dryRun);
	result.payload.insert(QStringLiteral("scriptWritten"), written);
	result.lines << (written ? Text::tr("Added %1 to %2; its body starts at line %3.").arg(functionName, QDir::toNativeSeparators(output)).arg(edit.line)
							 : Text::tr("Would add %1 to %2 at line %3 (dry run).").arg(functionName, QDir::toNativeSeparators(output)).arg(edit.line));
	if (!edit.createdNamespaces.isEmpty()) {
		result.lines << Text::tr("New namespaces: %1").arg(edit.createdNamespaces.join(QStringLiteral(", ")));
	}
	return result;
}

} // namespace slopstudio::cli
