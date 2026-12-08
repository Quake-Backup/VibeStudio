#include "cli/level_map_script.h"

#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/level_map_script.h"
#include "core/level_script_graph.h"
#include "core/material_library.h"
#include "core/package_archive.h"
#include "core/text_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QSet>

#include <memory>

namespace slopstudio::cli {
namespace {
struct Text {
	Q_DECLARE_TR_FUNCTIONS(LevelMapScriptCli)
};

// Bounds on what --script-folder reads, so a mistaken root does not read a
// whole drive.
constexpr int kFolderFileLimit = 4000;
constexpr qint64 kFolderByteLimit = 64ll * 1024 * 1024;

std::shared_ptr<const PackageArchiveReader> loadPackageReaders(const QStringList& packagePaths, QString* error)
{
	if (packagePaths.isEmpty()) {
		return nullptr;
	}
	QVector<std::shared_ptr<const PackageArchiveReader>> layers;
	const auto loadOne = [&](const QString& path, bool required) -> bool {
		auto archive = std::make_shared<PackageArchive>();
		QString loadError;
		if (!archive->load(path, &loadError)) {
			if (required && error) {
				*error = Text::tr("Could not open package %1: %2").arg(QDir::toNativeSeparators(path), loadError);
			}
			return !required;
		}
		layers.push_back(std::move(archive));
		return true;
	};

	for (const QString& raw : packagePaths) {
		const QFileInfo info(raw);
		if (!info.exists()) {
			if (error) {
				*error = Text::tr("The package or game folder does not exist: %1").arg(QDir::toNativeSeparators(raw));
			}
			return nullptr;
		}
		const QString absPath = info.absoluteFilePath();
		if (info.isDir()) {
			// Load any .pk4/.pk3/.pak archives inside the folder in ascending order,
			// followed by loose files in the folder itself (highest precedence).
			const QDir dir(absPath);
			const QStringList archives = dir.entryList({QStringLiteral("*.pk4"), QStringLiteral("*.pk3"), QStringLiteral("*.pak")},
				QDir::Files, QDir::Name | QDir::IgnoreCase);
			for (const QString& name : archives) {
				loadOne(dir.filePath(name), false);
			}
			loadOne(absPath, false);
		} else {
			if (!loadOne(absPath, true)) {
				return nullptr;
			}
		}
	}
	if (layers.isEmpty()) {
		return nullptr;
	}
	if (layers.size() == 1) {
		return layers.first();
	}
	// MaterialLayeredReader treats the first argument as top priority and base
	// layers as lowest-first, so the last element in `layers` overrides earlier ones.
	return std::make_shared<MaterialLayeredReader>(layers.last(), layers.mid(0, layers.size() - 1));
}

} // namespace

LevelMapScriptCliResult runLevelMapScript(const QStringList& arguments)
{
	LevelMapScriptCliResult result;
	const auto fail = [&](int code, const QString& message) {
		result.exitCode = code;
		result.error = message;
		return result;
	};
	const QSet<QString> flags {
		"--cli", "--json", "--quiet", "--verbose", "--dry-run", "--overwrite",
		"--include-vars", "--include-utilities", "--no-entities", "--no-group-entities",
		"--no-anim-hooks", "--no-external", "--no-unreferenced", "--light",
	};
	const QSet<QString> options {
		"--script", "--include-script", "--script-folder", "--package", "--output", "--svg",
		"--scope", "--focus", "--depth", "--search",
		"--engine", "--settings-file", "--locale", "--catalog-root",
	};
	const QSet<QString> repeatable {"--include-script", "--script-folder", "--package"};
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
	// positional: map, script|script-graph|script-add-function|script-new, <map>[, <name>]
	const QString action = positional.value(1).toLower();
	const bool report = action == QStringLiteral("script");
	const bool graphCmd = action == QStringLiteral("script-graph");
	const bool addFunction = action == QStringLiteral("script-add-function");
	const bool create = action == QStringLiteral("script-new");
	if (report && positional.size() != 3) {
		return fail(2, Text::tr("Expected map script <map>, with optional --script, --include-script, --script-folder and --package."));
	}
	if (graphCmd && positional.size() != 3) {
		return fail(2, Text::tr("Expected map script-graph <map>, with optional --scope, --focus, --svg, --package and --json."));
	}
	if (addFunction && positional.size() != 4) {
		return fail(2, Text::tr("Expected map script-add-function <map> <name> --output <script>; --dry-run checks without writing."));
	}
	if (create && positional.size() != 3) {
		return fail(2, Text::tr("Expected map script-new <map> --output <script>; --dry-run checks without writing."));
	}
	if (!report && !graphCmd && !addFunction && !create) {
		return fail(2, Text::tr("Expected map script, map script-graph, map script-add-function or map script-new."));
	}

	const QSet<QString> graphOnlyOptions {
		"--svg", "--scope", "--focus", "--depth", "--search",
		"--include-vars", "--include-utilities", "--no-entities", "--no-group-entities",
		"--no-anim-hooks", "--no-external", "--no-unreferenced", "--light",
	};
	if (!graphCmd) {
		for (const QString& opt : graphOnlyOptions) {
			if (seen.contains(opt)) {
				return fail(2, Text::tr("%1 only applies to map script-graph.").arg(opt));
			}
		}
	}

	const bool writesScript = addFunction || create;
	if (writesScript && values.value(QStringLiteral("--output")).isEmpty()) {
		return fail(2, Text::tr("This command writes a script and requires --output; --dry-run checks without writing."));
	}
	const bool writesAny = writesScript || (graphCmd && seen.contains(QStringLiteral("--svg")));
	if (!writesScript && seen.contains(QStringLiteral("--output"))) {
		return fail(2, Text::tr("--output goes with map script-add-function and map script-new (use --svg with map script-graph)."));
	}
	if (!writesAny && (seen.contains(QStringLiteral("--dry-run")) || seen.contains(QStringLiteral("--overwrite")))) {
		return fail(2, Text::tr("--dry-run and --overwrite require a write option (--output or --svg)."));
	}
	if (create && (seen.contains(QStringLiteral("--script")) || seen.contains(QStringLiteral("--include-script"))
					  || seen.contains(QStringLiteral("--script-folder")) || seen.contains(QStringLiteral("--package")))) {
		return fail(2, Text::tr("map script-new writes a new script; --script, --include-script, --script-folder and --package do not apply."));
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

	// Validate explicit script, include-script, and script-folder paths upfront so
	// missing inputs exit cleanly with code 3.
	if (seen.contains(QStringLiteral("--script"))) {
		const QString explicitScript = QFileInfo(values.value(QStringLiteral("--script")).first()).absoluteFilePath();
		if (!QFileInfo(explicitScript).isFile()) {
			return fail(3, Text::tr("The script does not exist: %1").arg(QDir::toNativeSeparators(explicitScript)));
		}
	}
	for (const QString& path : values.value(QStringLiteral("--include-script"))) {
		const QString abs = QFileInfo(path).absoluteFilePath();
		const TextFileDocument source = readTextFile(abs);
		if (!source.editable()) {
			return fail(3, Text::tr("The script could not be read: %1 (%2)").arg(QDir::toNativeSeparators(abs), source.error));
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
		while (iterator.hasNext()) {
			const QString path = iterator.next();
			if (++folderFiles > kFolderFileLimit || folderBytes + QFileInfo(path).size() > kFolderByteLimit) {
				return fail(4, Text::tr("--script-folder holds more scripts than this command reads (%1 files or 64 MiB).").arg(kFolderFileLimit));
			}
			folderBytes += QFileInfo(path).size();
		}
	}

	QString packageError;
	const std::shared_ptr<const PackageArchiveReader> packageReader = loadPackageReaders(values.value(QStringLiteral("--package")), &packageError);
	if (!packageError.isEmpty()) {
		return fail(3, packageError);
	}

	// Discover the map's script, #include targets, game scripts, and `.def` frame hooks.
	LevelMapScriptDiscoveryOptions discoverOptions;
	discoverOptions.mapPath = mapPath;
	if (seen.contains(QStringLiteral("--script"))) {
		discoverOptions.overrideScriptPath = QFileInfo(values.value(QStringLiteral("--script")).first()).absoluteFilePath();
	}
	discoverOptions.extraScriptFiles = values.value(QStringLiteral("--include-script"));
	discoverOptions.extraScriptFolders = values.value(QStringLiteral("--script-folder"));
	discoverOptions.archive = packageReader.get();
	discoverOptions.scanGameScripts = true;
	discoverOptions.scanDefFrameCalls = true;

	const LevelMapScriptDiscoveryResult discovered = levelMapDiscoverScripts(document, discoverOptions);
	if (!discovered.error.isEmpty()) {
		return fail(3, discovered.error);
	}
	const LevelMapScriptRequest& request = discovered.request;
	const LevelMapScriptReport scriptReport = levelMapScriptReport(document, request);

	if (report) {
		result.payload = levelMapScriptReportJson(scriptReport);
		result.payload.insert(QStringLiteral("missingIncludes"), QJsonArray::fromStringList(discovered.missingIncludes));
		result.lines = levelMapScriptReportLines(scriptReport);
		if (!discovered.missingIncludes.isEmpty()) {
			result.lines << Text::tr("Includes not found in the game folder: %1").arg(discovered.missingIncludes.join(QStringLiteral(", ")));
		}
		return result;
	}

	if (graphCmd) {
		LevelScriptGraphOptions graphOpts;
		if (seen.contains(QStringLiteral("--scope"))) {
			const QString rawScope = values.value(QStringLiteral("--scope")).first();
			if (!levelScriptGraphScopeFromId(rawScope, &graphOpts.scope)) {
				return fail(2, Text::tr("Unknown --scope value: %1 (expected all, start, focus, or problems).").arg(rawScope));
			}
		}
		if (seen.contains(QStringLiteral("--focus"))) {
			const QString focus = values.value(QStringLiteral("--focus")).first().trimmed();
			if (!seen.contains(QStringLiteral("--scope"))) {
				graphOpts.scope = LevelScriptGraphScope::Focus;
			}
			if (focus.startsWith(QStringLiteral("entity:"), Qt::CaseInsensitive)) {
				bool ok = false;
				const int id = focus.mid(7).toInt(&ok);
				if (ok && id >= 0) {
					graphOpts.focusEntityId = id;
				}
			} else if (focus.startsWith(QStringLiteral("fn:"), Qt::CaseInsensitive)
				|| focus.startsWith(QStringLiteral("anim:"), Qt::CaseInsensitive)
				|| focus.startsWith(QStringLiteral("start:"), Qt::CaseInsensitive)
				|| focus.startsWith(QStringLiteral("missing:"), Qt::CaseInsensitive)) {
				graphOpts.focusNodeId = focus;
			} else {
				// Match entity name or function qualified/short name.
				bool matchedEntity = false;
				for (const LevelMapEntity& ent : document.entities) {
					if (levelMapIdTech4EntityName(ent).compare(focus, Qt::CaseInsensitive) == 0) {
						graphOpts.focusEntityId = ent.id;
						matchedEntity = true;
						break;
					}
				}
				if (!matchedEntity) {
					graphOpts.focusFunction = focus;
				}
			}
		}
		if (seen.contains(QStringLiteral("--depth"))) {
			bool ok = false;
			const int d = values.value(QStringLiteral("--depth")).first().toInt(&ok);
			if (!ok || d < 1 || d > 12) {
				return fail(2, Text::tr("--depth must be an integer between 1 and 12."));
			}
			graphOpts.focusDepth = d;
		}
		if (seen.contains(QStringLiteral("--search"))) {
			graphOpts.searchText = values.value(QStringLiteral("--search")).first().trimmed();
		}
		graphOpts.includeEntityTargets = !seen.contains(QStringLiteral("--no-entities"));
		graphOpts.groupEntityTargets = !seen.contains(QStringLiteral("--no-group-entities"));
		graphOpts.includeAnimHooks = !seen.contains(QStringLiteral("--no-anim-hooks"));
		graphOpts.includeExternalFunctions = !seen.contains(QStringLiteral("--no-external"));
		graphOpts.includeUtilityExternalCalls = seen.contains(QStringLiteral("--include-utilities"));
		graphOpts.includeVariables = seen.contains(QStringLiteral("--include-vars"));
		graphOpts.includeUnreferencedFunctions = !seen.contains(QStringLiteral("--no-unreferenced"));

		const LevelScriptGraph graph = buildLevelScriptGraph(document, scriptReport, graphOpts);
		result.payload = levelScriptGraphJson(graph);
		result.payload.insert(QStringLiteral("map"), mapPath);
		result.payload.insert(QStringLiteral("scriptFound"), scriptReport.scriptFound);
		result.payload.insert(QStringLiteral("scriptFromArchive"), scriptReport.scriptFromArchive);

		if (seen.contains(QStringLiteral("--svg"))) {
			const QString svgPath = QFileInfo(values.value(QStringLiteral("--svg")).first()).absoluteFilePath();
			const TextFileWriteTarget target = inspectTextWriteTarget(svgPath);
			if (!target.isValid()) {
				return fail(4, target.error);
			}
			if (target.existed && !seen.contains(QStringLiteral("--overwrite"))) {
				return fail(4, Text::tr("%1 already exists; pass --overwrite to replace it.").arg(QDir::toNativeSeparators(svgPath)));
			}
			const QString svg = levelScriptGraphSvg(graph, !seen.contains(QStringLiteral("--light")));
			const TextFileSaveResult saved = saveTextFileAs(decodeTextFile(QByteArray()), svg, target, seen.contains(QStringLiteral("--dry-run")));
			if (!saved.succeeded) {
				return fail(4, saved.error);
			}
			const bool written = !saved.dryRun && saved.changed;
			result.payload.insert(QStringLiteral("svg"), svgPath);
			result.payload.insert(QStringLiteral("dryRun"), saved.dryRun);
			result.payload.insert(QStringLiteral("svgWritten"), written);
			result.lines << (written
					? Text::tr("Wrote script flow chart SVG to %1.").arg(QDir::toNativeSeparators(svgPath))
					: Text::tr("Would write script flow chart SVG to %1 (dry run).").arg(QDir::toNativeSeparators(svgPath)));
		}

		result.lines << Text::tr("Script flow graph (%1): %2 nodes, %3 edges, %4 swimlanes.")
							.arg(levelScriptGraphScopeId(graph.scope))
							.arg(graph.nodes.size())
							.arg(graph.edges.size())
							.arg(graph.clusters.size());
		if (!graph.scriptPath.isEmpty()) {
			result.lines << Text::tr("Primary script: %1%2")
								.arg(QDir::toNativeSeparators(graph.scriptPath),
									scriptReport.scriptFromArchive ? Text::tr(" (PK4)") : QString());
		}
		for (const LevelScriptGraphCluster& cluster : graph.clusters) {
			result.lines << Text::tr("  [%1] %2 (%3)").arg(cluster.id, cluster.title, cluster.subtitle);
		}
		return result;
	}

	// map script-add-function
	const QString functionName = positional[3].trimmed();
	const QString output = QFileInfo(values.value(QStringLiteral("--output")).first()).absoluteFilePath();
	TextFileDocument scriptDocument = request.scriptExists && request.scriptArchivePath.isEmpty() && QFileInfo(request.scriptPath).isFile()
		? readTextFile(request.scriptPath)
		: decodeTextFile(request.scriptText.toUtf8());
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
