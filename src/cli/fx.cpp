#include "cli/fx.h"

#include "core/fx_graph.h"
#include "core/fx_library.h"
#include "core/fx_model.h"
#include "core/fx_render.h"
#include "core/fx_script.h"
#include "core/material_library.h"
#include "core/package_archive.h"
#include "core/render_device.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>
#include <memory>

namespace slopstudio::cli {

namespace {

bool hasFlag(const QStringList& args, const QString& flag)
{
	return args.contains(flag);
}

QString optValue(const QStringList& args, const QString& flag, const QString& fallback = QString())
{
	for (int i = 0; i < args.size(); ++i) {
		if (args.at(i) == flag && i + 1 < args.size()) {
			return args.at(i + 1);
		}
		const QString prefix = flag + QLatin1Char('=');
		if (args.at(i).startsWith(prefix)) {
			return args.at(i).mid(prefix.size());
		}
	}
	return fallback;
}

QStringList optValues(const QStringList& args, const QString& flag)
{
	QStringList out;
	for (int i = 0; i < args.size(); ++i) {
		if (args.at(i) == flag && i + 1 < args.size()) {
			out << args.at(i + 1);
		} else if (args.at(i).startsWith(flag + QLatin1Char('='))) {
			out << args.at(i).mid(flag.size() + 1);
		}
	}
	return out;
}

QString firstPositionalSource(const QStringList& args)
{
	static const QSet<QString> valueFlags {
		QStringLiteral("--name"), QStringLiteral("--effect"), QStringLiteral("--system"), QStringLiteral("--base"),
		QStringLiteral("--output"), QStringLiteral("-o"), QStringLiteral("--time"), QStringLiteral("--frames"),
		QStringLiteral("--size"), QStringLiteral("--yaw"), QStringLiteral("--pitch"), QStringLiteral("--distance"),
		QStringLiteral("--motion"), QStringLiteral("--backdrop"), QStringLiteral("--edits"), QStringLiteral("--to"),
		QStringLiteral("--template"), QStringLiteral("--settings-file"), QStringLiteral("--renderer"),
	};
	int positionalCount = 0;
	for (int i = 0; i < args.size(); ++i) {
		const QString& a = args.at(i);
		if (a.startsWith(QLatin1Char('-'))) {
			if (valueFlags.contains(a) && i + 1 < args.size()) {
				++i;
			}
			continue;
		}
		++positionalCount;
		// Skip `fx` and `<action>` (first two positional tokens).
		if (positionalCount == 3) {
			return a;
		}
	}
	return {};
}

struct LoadedSource {
	bool ok = false;
	QString error;
	FxLibrary library;
	std::shared_ptr<const PackageArchiveReader> reader;
};

LoadedSource loadFxSource(const QString& path, const QStringList& basePaths)
{
	LoadedSource loaded;
	const QFileInfo info(path);
	if (!info.exists()) {
		loaded.error = QCoreApplication::translate("SlopStudioFxCli", "Source path does not exist: %1").arg(path);
		return loaded;
	}
	if (info.isDir() || packageArchiveFormatFromFileName(info.fileName()) != PackageArchiveFormat::Unknown) {
		auto pkg = std::make_shared<PackageArchive>();
		QString err;
		if (!pkg->load(path, &err)) {
			loaded.error = err;
			return loaded;
		}
		QVector<std::shared_ptr<const PackageArchiveReader>> bases;
		for (const QString& bp : basePaths) {
			auto b = std::make_shared<PackageArchive>();
			QString bErr;
			if (b->load(bp, &bErr)) {
				bases.push_back(std::move(b));
			}
		}
		loaded.reader = bases.isEmpty() ? std::static_pointer_cast<const PackageArchiveReader>(pkg)
										: std::make_shared<MaterialLayeredReader>(pkg, bases);
		loaded.library = scanFxLibrary(*loaded.reader);
		loaded.ok = true;
		return loaded;
	}
	QString err;
	loaded.library = scanLooseFxFile(path, &err);
	if (loaded.library.scripts.isEmpty()) {
		loaded.error = err.isEmpty() ? QCoreApplication::translate("SlopStudioFxCli", "Could not read FX script: %1").arg(path) : err;
		return loaded;
	}
	loaded.ok = true;
	return loaded;
}

const FxLibraryEntry* pickEntry(const FxLibrary& lib, const QString& wantedName)
{
	if (!wantedName.isEmpty()) {
		return lib.findWinner(wantedName);
	}
	const auto winners = lib.winners();
	return winners.isEmpty() ? nullptr : winners.first();
}

bool writeTextFile(const QString& path, const QString& text, QString* error)
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFxCli", "Could not write %1: %2").arg(path, file.errorString());
		}
		return false;
	}
	file.write(text.toUtf8());
	if (!file.commit()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFxCli", "Could not commit %1: %2").arg(path, file.errorString());
		}
		return false;
	}
	return true;
}

QSize parseSizeOpt(const QString& value, const QSize& fallback)
{
	const QStringList parts = value.toLower().split(QLatin1Char('x'), Qt::SkipEmptyParts);
	if (parts.size() == 2) {
		bool okW = false, okH = false;
		const int w = parts.at(0).toInt(&okW);
		const int h = parts.at(1).toInt(&okH);
		if (okW && okH && w >= 16 && h >= 16) {
			return {std::min(w, 4096), std::min(h, 4096)};
		}
	}
	return fallback;
}

} // namespace

QStringList fxCommandActions()
{
	return {
		QStringLiteral("list"),
		QStringLiteral("inspect"),
		QStringLiteral("validate"),
		QStringLiteral("render"),
		QStringLiteral("graph"),
		QStringLiteral("edit"),
		QStringLiteral("convert"),
		QStringLiteral("templates"),
		QStringLiteral("new"),
	};
}

FxCliResult runFxCommand(const QString& action, const QStringList& arguments)
{
	FxCliResult res;
	const QString act = action.trimmed().toLower();
	if (act.isEmpty()) {
		res.exitCode = 2;
		res.error = QCoreApplication::translate("SlopStudioFxCli", "Expected an fx action: %1.").arg(fxCommandActions().join(QStringLiteral(", ")));
		return res;
	}

	if (act == QStringLiteral("templates")) {
		FxSystem filter = FxSystem::Unknown;
		const QString sysStr = optValue(arguments, QStringLiteral("--system"));
		if (!sysStr.isEmpty() && !fxSystemFromId(sysStr, &filter)) {
			res.exitCode = 2;
			res.error = QCoreApplication::translate("SlopStudioFxCli", "Unknown FX system '%1'.").arg(sysStr);
			return res;
		}
		QJsonArray arr;
		for (const FxTemplate& tpl : fxTemplates(filter)) {
			arr.append(QJsonObject {
				{QStringLiteral("id"), tpl.id},
				{QStringLiteral("system"), fxSystemId(tpl.system)},
				{QStringLiteral("title"), tpl.title},
				{QStringLiteral("category"), tpl.category},
				{QStringLiteral("defaultName"), tpl.defaultName},
				{QStringLiteral("description"), tpl.description},
			});
			res.lines << QStringLiteral("%1\t[%2]\t%3").arg(tpl.id, fxSystemShortTag(tpl.system), tpl.title);
		}
		res.payload.insert(QStringLiteral("templates"), arr);
		return res;
	}

	if (act == QStringLiteral("new")) {
		const QString tplId = optValue(arguments, QStringLiteral("--template"));
		if (tplId.isEmpty()) {
			res.exitCode = 2;
			res.error = QCoreApplication::translate("SlopStudioFxCli", "Usage: fx new --template <id> [--name <effect>] [--output <path>]");
			return res;
		}
		const FxTemplate* tpl = findFxTemplate(tplId);
		if (!tpl) {
			res.exitCode = 3;
			res.error = QCoreApplication::translate("SlopStudioFxCli", "Unknown FX template '%1'.").arg(tplId);
			return res;
		}
		const QString customName = optValue(arguments, QStringLiteral("--name"), tpl->defaultName);
		const QString text = instantiateFxTemplate(*tpl, customName);
		const QString outPath = optValue(arguments, QStringLiteral("--output"), optValue(arguments, QStringLiteral("-o")));
		if (!outPath.isEmpty()) {
			QString err;
			if (!writeTextFile(outPath, text, &err)) {
				res.exitCode = 1;
				res.error = err;
				return res;
			}
			res.lines << QCoreApplication::translate("SlopStudioFxCli", "Wrote FX script to %1").arg(outPath);
			res.payload.insert(QStringLiteral("output"), outPath);
		} else {
			res.lines << text;
		}
		res.payload.insert(QStringLiteral("template"), tpl->id);
		res.payload.insert(QStringLiteral("system"), fxSystemId(tpl->system));
		res.payload.insert(QStringLiteral("name"), customName);
		res.payload.insert(QStringLiteral("script"), text);
		return res;
	}

	const QString source = firstPositionalSource(arguments);
	if (source.isEmpty()) {
		res.exitCode = 2;
		res.error = QCoreApplication::translate("SlopStudioFxCli", "Missing FX script or package path for 'fx %1'.").arg(act);
		return res;
	}

	const LoadedSource loaded = loadFxSource(source, optValues(arguments, QStringLiteral("--base")));
	if (!loaded.ok) {
		res.exitCode = 3;
		res.error = loaded.error;
		return res;
	}

	const QString effectName = optValue(arguments, QStringLiteral("--name"), optValue(arguments, QStringLiteral("--effect")));

	if (act == QStringLiteral("list")) {
		FxSystem filterSys = FxSystem::Unknown;
		const QString sysOpt = optValue(arguments, QStringLiteral("--system"));
		if (!sysOpt.isEmpty() && !fxSystemFromId(sysOpt, &filterSys)) {
			res.exitCode = 2;
			res.error = QCoreApplication::translate("SlopStudioFxCli", "Unknown FX system '%1'.").arg(sysOpt);
			return res;
		}
		QJsonArray arr;
		for (const FxLibraryEntry& e : loaded.library.entries) {
			if (e.shadowed && !hasFlag(arguments, QStringLiteral("--include-shadowed"))) {
				continue;
			}
			if (filterSys != FxSystem::Unknown && e.system != filterSys) {
				continue;
			}
			arr.append(QJsonObject {
				{QStringLiteral("name"), e.name},
				{QStringLiteral("system"), fxSystemId(e.system)},
				{QStringLiteral("sourcePath"), e.sourcePath},
				{QStringLiteral("stageCount"), e.stageCount},
				{QStringLiteral("cycleSeconds"), e.cycleSeconds},
				{QStringLiteral("base"), e.base},
				{QStringLiteral("shadowed"), e.shadowed},
				{QStringLiteral("errors"), e.errorCount},
				{QStringLiteral("warnings"), e.warningCount},
			});
			res.lines << QStringLiteral("%1\t[%2]\t%3 stages\t%4")
							 .arg(e.name, fxSystemShortTag(e.system))
							 .arg(e.stageCount)
							 .arg(e.sourcePath);
		}
		res.payload.insert(QStringLiteral("count"), arr.size());
		res.payload.insert(QStringLiteral("effects"), arr);
		return res;
	}

	const FxLibraryEntry* entry = pickEntry(loaded.library, effectName);
	if (!entry) {
		res.exitCode = 3;
		res.error = effectName.isEmpty()
			? QCoreApplication::translate("SlopStudioFxCli", "No FX definitions were found in %1.").arg(source)
			: QCoreApplication::translate("SlopStudioFxCli", "Effect '%1' was not found in %2.").arg(effectName, source);
		return res;
	}

	if (act == QStringLiteral("inspect")) {
		res.payload = fxDefinitionJson(entry->definition);
		res.lines << QStringLiteral("%1 (%2) — %3 stages, cycle %4s")
						 .arg(entry->name, fxSystemDisplayName(entry->system))
						 .arg(entry->stageCount)
						 .arg(QString::number(entry->cycleSeconds, 'f', 2));
		for (int i = 0; i < entry->definition.stages.size(); ++i) {
			const FxStage& s = entry->definition.stages.at(i);
			res.lines << QStringLiteral("  [%1] %2 (%3) delay=%4s dur=%5s")
							 .arg(i)
							 .arg(s.name, fxStageKindId(s.kind), QString::number(s.delay.min, 'f', 2),
								 QString::number(s.duration.max, 'f', 2));
		}
		return res;
	}

	if (act == QStringLiteral("validate")) {
		QVector<FxDiagnostic> allDiags;
		QJsonArray effectsArr;
		int errors = 0;
		int warnings = 0;
		const QVector<const FxLibraryEntry*> targets = effectName.isEmpty() ? loaded.library.winners() : QVector<const FxLibraryEntry*> {entry};
		for (const FxLibraryEntry* e : targets) {
			QJsonArray dArr;
			for (const FxDiagnostic& d : e->definition.diagnostics) {
				dArr.append(fxDiagnosticJson(d));
				allDiags.push_back(d);
				if (d.severity == FxDiagnosticSeverity::Error) {
					++errors;
				} else if (d.severity == FxDiagnosticSeverity::Warning) {
					++warnings;
				}
				res.lines << QStringLiteral("%1:%2: %3").arg(e->name).arg(d.line).arg(d.message);
			}
			effectsArr.append(QJsonObject {{QStringLiteral("name"), e->name}, {QStringLiteral("diagnostics"), dArr}});
		}
		res.payload.insert(QStringLiteral("errors"), errors);
		res.payload.insert(QStringLiteral("warnings"), warnings);
		res.payload.insert(QStringLiteral("effects"), effectsArr);
		const bool strict = hasFlag(arguments, QStringLiteral("--strict"));
		if (errors > 0 || (strict && warnings > 0)) {
			res.exitCode = 4;
			res.error = QCoreApplication::translate("SlopStudioFxCli", "Validation found %1 error(s) and %2 warning(s).").arg(errors).arg(warnings);
		}
		return res;
	}

	if (act == QStringLiteral("graph")) {
		const FxGraph g = buildFxGraph(entry->definition);
		res.payload = fxGraphJson(g);
		res.lines << QStringLiteral("FX graph for %1: %2 nodes, %3 links").arg(g.effectName).arg(g.nodes.size()).arg(g.links.size());
		return res;
	}

	if (act == QStringLiteral("edit")) {
		const QString editsSpec = optValue(arguments, QStringLiteral("--edits"));
		if (editsSpec.isEmpty()) {
			res.exitCode = 2;
			res.error = QCoreApplication::translate("SlopStudioFxCli", "Missing --edits <json-or-file> for 'fx edit'.");
			return res;
		}
		QByteArray jsonBytes;
		if (QFileInfo::exists(editsSpec)) {
			QFile f(editsSpec);
			if (!f.open(QIODevice::ReadOnly)) {
				res.exitCode = 3;
				res.error = f.errorString();
				return res;
			}
			jsonBytes = f.readAll();
		} else {
			jsonBytes = editsSpec.toUtf8();
		}
		QVector<FxGraphEdit> edits;
		QString parseErr;
		if (!parseFxGraphEditsJson(jsonBytes, &edits, &parseErr)) {
			res.exitCode = 2;
			res.error = parseErr;
			return res;
		}
		QString text = (entry->scriptIndex >= 0 && entry->scriptIndex < loaded.library.scripts.size())
			? loaded.library.scripts.at(entry->scriptIndex).text
			: serializeFxDefinition(entry->definition);
		QString curName = entry->name;
		FxSystem curSys = entry->system;
		for (const FxGraphEdit& edit : edits) {
			const FxGraphEditResult applied = applyFxGraphEdit(text, entry->sourcePath, curName, edit, curSys);
			if (!applied.ok) {
				res.exitCode = 4;
				res.error = applied.error;
				return res;
			}
			text = applied.text;
			curSys = applied.definition.system;
			if (!applied.renamedTo.isEmpty()) {
				curName = applied.renamedTo;
			}
		}
		const QString outPath = optValue(arguments, QStringLiteral("--output"), optValue(arguments, QStringLiteral("-o")));
		if (!outPath.isEmpty() && !hasFlag(arguments, QStringLiteral("--dry-run"))) {
			QString err;
			if (!writeTextFile(outPath, text, &err)) {
				res.exitCode = 1;
				res.error = err;
				return res;
			}
			res.payload.insert(QStringLiteral("output"), outPath);
			res.lines << QCoreApplication::translate("SlopStudioFxCli", "Applied %1 edit(s) and wrote %2.").arg(edits.size()).arg(outPath);
		} else {
			res.lines << text;
		}
		res.payload.insert(QStringLiteral("appliedEdits"), static_cast<int>(edits.size()));
		res.payload.insert(QStringLiteral("effect"), curName);
		res.payload.insert(QStringLiteral("script"), text);
		return res;
	}

	if (act == QStringLiteral("convert")) {
		const QString targetId = optValue(arguments, QStringLiteral("--to"));
		FxSystem targetSys = FxSystem::Unknown;
		if (targetId.isEmpty() || !fxSystemFromId(targetId, &targetSys)) {
			res.exitCode = 2;
			res.error = QCoreApplication::translate("SlopStudioFxCli",
				"Specify --to <doom3-fx|doom3-prt|quake4-bse|raven-efx|cod-efx|idtech3-particle>.");
			return res;
		}
		const QString converted = serializeFxDefinition(entry->definition, targetSys);
		const QString outPath = optValue(arguments, QStringLiteral("--output"), optValue(arguments, QStringLiteral("-o")));
		if (!outPath.isEmpty()) {
			QString err;
			if (!writeTextFile(outPath, converted, &err)) {
				res.exitCode = 1;
				res.error = err;
				return res;
			}
			res.payload.insert(QStringLiteral("output"), outPath);
			res.lines << QCoreApplication::translate("SlopStudioFxCli", "Converted %1 to %2 and wrote %3.")
							 .arg(entry->name, fxSystemDisplayName(targetSys), outPath);
		} else {
			res.lines << converted;
		}
		res.payload.insert(QStringLiteral("fromSystem"), fxSystemId(entry->system));
		res.payload.insert(QStringLiteral("toSystem"), fxSystemId(targetSys));
		res.payload.insert(QStringLiteral("script"), converted);
		return res;
	}

	if (act == QStringLiteral("render")) {
		const QString outPath = optValue(arguments, QStringLiteral("--output"), optValue(arguments, QStringLiteral("-o")));
		if (outPath.isEmpty()) {
			res.exitCode = 2;
			res.error = QCoreApplication::translate("SlopStudioFxCli", "Specify --output <file.png> for 'fx render'.");
			return res;
		}
		FxRenderOptions opts;
		opts.size = parseSizeOpt(optValue(arguments, QStringLiteral("--size")), QSize(640, 400));
		opts.time = optValue(arguments, QStringLiteral("--time"), QStringLiteral("0.35")).toDouble();
		opts.yaw = optValue(arguments, QStringLiteral("--yaw"), QStringLiteral("38")).toDouble();
		opts.pitch = optValue(arguments, QStringLiteral("--pitch"), QStringLiteral("22")).toDouble();
		opts.distance = optValue(arguments, QStringLiteral("--distance"), QStringLiteral("190")).toDouble();
		(void)fxEmitterMotionFromId(optValue(arguments, QStringLiteral("--motion"), QStringLiteral("stationary")), &opts.motion);
		(void)fxStageBackdropFromId(optValue(arguments, QStringLiteral("--backdrop"), QStringLiteral("grid-floor")), &opts.backdrop);
		opts.showBounds = hasFlag(arguments, QStringLiteral("--bounds"));
		opts.resolveSubEffect = [&](const QString& ref) -> const FxDefinition* {
			if (const FxLibraryEntry* child = loaded.library.findWinner(ref)) {
				return &child->definition;
			}
			return nullptr;
		};
		const int frames = std::clamp(optValue(arguments, QStringLiteral("--frames"), QStringLiteral("1")).toInt(), 1, 64);

		const FxAssetBundle assets = resolveFxAssets(entry->definition, loaded.reader.get());
		const FxRenderResult rr = frames > 1
			? renderFxContactSheet(entry->definition, &assets, opts, frames)
			: renderFxFrame(entry->definition, &assets, opts);
		if (rr.image.isNull()) {
			res.exitCode = 5;
			res.error = rr.error.isEmpty() ? QCoreApplication::translate("SlopStudioFxCli", "3D renderer unavailable.") : rr.error;
			return res;
		}
		QSaveFile file(outPath);
		if (!file.open(QIODevice::WriteOnly)) {
			res.exitCode = 1;
			res.error = file.errorString();
			return res;
		}
		QImageWriter writer(&file, QByteArrayLiteral("png"));
		if (!writer.write(rr.image) || !file.commit()) {
			res.exitCode = 1;
			res.error = writer.errorString();
			return res;
		}
		res.payload.insert(QStringLiteral("output"), outPath);
		res.payload.insert(QStringLiteral("renderer"), rr.renderer);
		res.payload.insert(QStringLiteral("particles"), rr.frameState.activeParticleCount);
		res.payload.insert(QStringLiteral("activeStages"), rr.frameState.activeStageCount);
		res.payload.insert(QStringLiteral("milliseconds"), rr.milliseconds);
		res.lines << QStringLiteral("Rendered %1 (%2 particles, %3 ms) -> %4")
						 .arg(entry->name)
						 .arg(rr.frameState.activeParticleCount)
						 .arg(QString::number(rr.milliseconds, 'f', 1), outPath);
		return res;
	}

	res.exitCode = 2;
	res.error = QCoreApplication::translate("SlopStudioFxCli", "Unknown fx action '%1'. Expected one of: %2.")
					.arg(act, fxCommandActions().join(QStringLiteral(", ")));
	return res;
}

} // namespace slopstudio::cli
