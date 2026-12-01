#include "cli/level_brush_bevel.h"

#include "core/level_brush_bevel.h"
#include "core/level_hollow.h"
#include "core/level_scene.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QSet>

namespace slopstudio::cli {
namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(LevelBrushBevelCli)
};

struct Parsed {
	QSet<QString> seen;
	QHash<QString, QStringList> values;
	QStringList positional;
};

bool parseArguments(const QStringList& arguments, const QSet<QString>& flags, const QSet<QString>& options, const QSet<QString>& repeated,
	const QString& command, Parsed* parsed, QString* error)
{
	for (qsizetype i = 1; i < arguments.size(); ++i) {
		const QString argument = arguments[i];
		if (!argument.startsWith(QLatin1Char('-'))) {
			parsed->positional << argument;
			continue;
		}
		const auto equals = argument.indexOf(QLatin1Char('='));
		const QString name = equals < 0 ? argument : argument.left(equals);
		if (parsed->seen.contains(name) && !repeated.contains(name)) {
			*error = Text::tr("Repeated option: %1.").arg(name);
			return false;
		}
		parsed->seen.insert(name);
		if (flags.contains(name)) {
			if (equals >= 0) {
				*error = Text::tr("Flag %1 does not take a value.").arg(name);
				return false;
			}
			continue;
		}
		if (!options.contains(name)) {
			*error = Text::tr("Unknown option for %1: %2").arg(command, name);
			return false;
		}
		QString value;
		if (equals >= 0) {
			value = argument.mid(equals + 1);
		} else if (i + 1 < arguments.size() && !arguments[i + 1].startsWith(QStringLiteral("--"))) {
			value = arguments[++i];
		}
		if (value.trimmed().isEmpty()) {
			*error = Text::tr("Missing value for %1.").arg(name);
			return false;
		}
		parsed->values[name] << value;
	}
	return true;
}

bool parseSelectors(const QStringList& values, QVector<LevelMapSelectionRef>* selection, QString* error)
{
	for (const QString& value : values) {
		for (const QString& selector : value.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			const QStringList parts = selector.trimmed().split(QLatin1Char(':'));
			bool valid = false;
			const int id = parts.value(1).toInt(&valid);
			const LevelMapSelectionKind kind =
				parts.size() == 2 ? levelMapSelectionKindFromId(parts.first().trimmed().toLower()) : LevelMapSelectionKind::None;
			if (kind == LevelMapSelectionKind::None || !valid || id < 0) {
				*error = Text::tr("Unknown map object selector: %1").arg(selector.trimmed());
				return false;
			}
			selection->removeAll(LevelMapSelectionRef {kind, id});
			*selection << LevelMapSelectionRef {kind, id};
		}
	}
	return true;
}

} // namespace

LevelBrushBevelCliResult runLevelBrushBevel(const QStringList& arguments)
{
	LevelBrushBevelCliResult result;
	const auto fail = [&result](int code, const QString& message) {
		result.exitCode = code;
		result.error = message;
		return result;
	};
	const QString command = QStringLiteral("map bevel");
	Parsed parsed;
	QString error;
	if (!parseArguments(arguments, {"--cli", "--json", "--quiet", "--verbose", "--overwrite", "--dry-run", "--corners"},
			{"--input", "--object", "--brush", "--edge", "--distance", "--segments", "--material", "--context", "--output", "--engine",
				"--map-name", "--settings-file", "--locale", "--catalog-root"},
			{"--object", "--brush", "--edge"}, command, &parsed, &error)) {
		return fail(2, error);
	}
	const bool hasInput = parsed.seen.contains(QStringLiteral("--input"));
	if (parsed.positional.size() != (hasInput ? 2 : 3)) {
		return fail(2, Text::tr("map bevel needs one input map, positionally or with --input, and --output."));
	}
	const QString path = hasInput ? parsed.values.value(QStringLiteral("--input")).first() : parsed.positional[2];
	const QString output = parsed.values.value(QStringLiteral("--output")).value(0);
	if (output.isEmpty()) {
		return fail(2, Text::tr("map bevel requires --output <save-as path>."));
	}

	LevelBrushBevelRequest request;
	if (parsed.seen.contains(QStringLiteral("--distance"))) {
		bool ok = false;
		request.distance = parsed.values.value(QStringLiteral("--distance")).first().toDouble(&ok);
		if (!ok || !std::isfinite(request.distance) || request.distance < 0.25 || request.distance > 4096.0) {
			return fail(2, Text::tr("--distance takes a number from 0.25 to 4096 map units."));
		}
	}
	if (parsed.seen.contains(QStringLiteral("--segments"))) {
		bool ok = false;
		request.segments = parsed.values.value(QStringLiteral("--segments")).first().toInt(&ok);
		if (!ok || request.segments < 1 || request.segments > kLevelBrushBevelMaxSegments) {
			return fail(2, Text::tr("--segments takes a whole number from 1 to %1.").arg(kLevelBrushBevelMaxSegments));
		}
	}
	request.bevelCorners = parsed.seen.contains(QStringLiteral("--corners"));
	request.material = parsed.values.value(QStringLiteral("--material")).value(0).trimmed();

	QVector<int> brushIds;
	for (const QString& value : parsed.values.value(QStringLiteral("--brush"))) {
		for (const QString& part : value.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			bool ok = false;
			const int id = part.trimmed().toInt(&ok);
			if (!ok || id < 0) {
				return fail(2, Text::tr("--brush takes a non-negative brush ID."));
			}
			if (!brushIds.contains(id)) {
				brushIds << id;
			}
		}
	}
	QVector<LevelMapSelectionRef> selection;
	if (!parseSelectors(parsed.values.value(QStringLiteral("--object")), &selection, &error)) {
		return fail(2, error);
	}
	QVector<int> edges;
	for (const QString& value : parsed.values.value(QStringLiteral("--edge"))) {
		for (const QString& part : value.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			bool ok = false;
			const int id = part.trimmed().toInt(&ok);
			if (!ok || id < 0) {
				return fail(2, Text::tr("--edge takes a non-negative brush edge index."));
			}
			if (!edges.contains(id)) {
				edges << id;
			}
		}
	}

	LevelMapDocument document;
	if (!loadLevelMap({QFileInfo(path).absoluteFilePath(), parsed.values.value(QStringLiteral("--map-name")).value(0),
						  parsed.values.value(QStringLiteral("--engine")).value(0)},
			&document, &error)) {
		return fail(QFileInfo::exists(path) ? 1 : 3, error);
	}
	if (parsed.seen.contains(QStringLiteral("--context"))
		&& !openLevelSceneGroup(&document, parsed.values.value(QStringLiteral("--context")).first(), &error)) {
		return fail(4, error);
	}

	if (!selection.isEmpty()) {
		setLevelMapSelection(&document, selection);
		for (const int id : levelCsgReachedBrushIds(document)) {
			if (!brushIds.contains(id)) {
				brushIds << id;
			}
		}
	}
	if (brushIds.isEmpty()) {
		return fail(2, Text::tr("map bevel requires at least one --brush ID or --object brush:ID/entity:ID."));
	}

	QVector<LevelMapComponentSet> edgeSets;
	QVector<int> wholeBrushes;
	if (!edges.isEmpty()) {
		if (brushIds.size() != 1) {
			return fail(2, Text::tr("--edge targets specific edges of one brush; pass a single --brush or --object brush:ID."));
		}
		edgeSets << LevelMapComponentSet {LevelMapSelectionRef {LevelMapSelectionKind::QuakeBrush, brushIds.first()}, LevelBrushComponent::Edge, edges};
	} else {
		wholeBrushes = brushIds;
	}

	LevelBrushBevelReport report;
	if (!bevelLevelMapBrushes(&document, wholeBrushes, edgeSets, request, &report, &error)) {
		return fail(4, error);
	}
	const LevelMapSaveReport saved =
		saveLevelMapAs(document, output, parsed.seen.contains(QStringLiteral("--dry-run")), parsed.seen.contains(QStringLiteral("--overwrite")));
	if (!saved.succeeded()) {
		return fail(4, saved.errors.join(QLatin1Char('\n')));
	}

	result.payload = levelBrushBevelReportJson(report);
	result.payload.insert(QStringLiteral("distance"), request.distance);
	result.payload.insert(QStringLiteral("segments"), request.segments);
	result.payload.insert(QStringLiteral("corners"), request.bevelCorners);
	if (!request.material.isEmpty()) {
		result.payload.insert(QStringLiteral("material"), request.material);
	}
	result.payload.insert(QStringLiteral("output"), saved.outputPath);
	result.payload.insert(QStringLiteral("written"), saved.written);
	result.payload.insert(QStringLiteral("dryRun"), saved.dryRun);
	result.payload.insert(QStringLiteral("warnings"), QJsonArray::fromStringList(saved.warnings));

	result.lines << Text::tr("Bevelled %n brush(es)", nullptr, report.brushesChanged) + QLatin1Char(' ')
			+ Text::tr("(%1 edges, %2 corners, +%3 faces).")
				  .arg(report.edgesBevelled)
				  .arg(report.cornersBevelled)
				  .arg(report.facesAdded);
	for (const QString& reason : std::as_const(report.skipped)) {
		result.lines << Text::tr("Left as it was: %1").arg(reason);
	}
	result.lines << levelMapSaveReportText(saved);
	return result;
}

} // namespace slopstudio::cli
