#include "cli/level_map_repair.h"

#include "core/level_map.h"
#include "core/level_map_health.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QSet>

#include <cmath>

namespace slopstudio::cli {

namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(LevelMapRepairCli)
};

} // namespace

LevelMapRepairCliResult runLevelMapRepair(const QStringList& arguments)
{
	LevelMapRepairCliResult result;
	const auto fail = [&](int code, const QString& message) {
		result.exitCode = code;
		result.error = message;
		return result;
	};

	const QSet<QString> flags {"--cli", "--json", "--quiet", "--verbose", "--dry-run", "--overwrite", "--include-ignored"};
	const QSet<QString> options {"--kind", "--grid", "--ignore", "--unignore", "--output", "--engine", "--map-name", "--settings-file", "--locale",
		"--catalog-root"};
	const QSet<QString> repeatable {"--kind", "--ignore", "--unignore"};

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

	if (positional.size() != 3) {
		return fail(2, Text::tr("Expected map repair <map>, optionally with --kind, --grid, --include-ignored, --ignore, --unignore, and --output to apply fixes."));
	}

	const bool hasOutput = !values.value(QStringLiteral("--output")).isEmpty();
	const bool hasIgnoreEdits = !values.value(QStringLiteral("--ignore")).isEmpty() || !values.value(QStringLiteral("--unignore")).isEmpty();
	if (hasIgnoreEdits && !hasOutput) {
		return fail(2, Text::tr("Updating ignored issues with --ignore or --unignore requires --output; --dry-run checks without writing."));
	}
	if (!hasOutput && (seen.contains(QStringLiteral("--dry-run")) || seen.contains(QStringLiteral("--overwrite")))) {
		return fail(2, Text::tr("--dry-run and --overwrite require --output."));
	}

	LevelHealthOptions healthOptions;
	healthOptions.gridSize = 1.0;
	healthOptions.includeIgnored = seen.contains(QStringLiteral("--include-ignored"));

	if (seen.contains(QStringLiteral("--grid"))) {
		bool ok = false;
		const double grid = values.value(QStringLiteral("--grid")).first().toDouble(&ok);
		if (!ok || !std::isfinite(grid) || grid < 0.0) {
			return fail(2, Text::tr("--grid must be a non-negative number (0 disables off-grid checks)."));
		}
		healthOptions.gridSize = grid;
	}

	for (const QString& rawKind : values.value(QStringLiteral("--kind"))) {
		for (const QString& part : rawKind.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
			LevelHealthIssueKind parsedKind = LevelHealthIssueKind::DuplicateBrush;
			if (!levelHealthKindFromId(part, &parsedKind)) {
				return fail(2, Text::tr("Unknown health issue kind \"%1\". Valid kinds: %2.")
					.arg(part.trimmed(), allLevelHealthKindIds().join(QStringLiteral(", "))));
			}
			healthOptions.onlyKinds.insert(levelHealthKindId(parsedKind));
		}
	}

	const QString source = QFileInfo(positional[2]).absoluteFilePath();
	if (!QFileInfo(source).isFile()) {
		return fail(3, Text::tr("The map does not exist: %1").arg(source));
	}

	QString error;
	LevelMapDocument document;
	if (!loadLevelMap({source, values.value(QStringLiteral("--map-name")).value(0), values.value(QStringLiteral("--engine")).value(0)}, &document, &error)) {
		return fail(4, error);
	}

	result.payload.insert(QStringLiteral("map"), source);
	result.payload.insert(QStringLiteral("grid"), healthOptions.gridSize);

	if (!hasOutput) {
		const LevelHealthReport report = analyzeLevelMapHealth(document, healthOptions);
		result.payload.insert(QStringLiteral("health"), levelHealthReportJson(report));
		result.payload.insert(QStringLiteral("ignoredIssues"), QJsonArray::fromStringList(levelMapIgnoredHealthIssues(document)));
		result.payload.insert(QStringLiteral("mapWritten"), false);
		result.lines = levelHealthReportLines(report);
		return result;
	}

	const LevelHealthReport before = analyzeLevelMapHealth(document, healthOptions);
	result.payload.insert(QStringLiteral("healthBefore"), levelHealthReportJson(before));

	bool ignoredChanged = false;
	if (hasIgnoreEdits) {
		QStringList ignored = levelMapIgnoredHealthIssues(document);
		for (const QString& id : values.value(QStringLiteral("--ignore"))) {
			const QString trimmed = id.trimmed();
			if (!trimmed.isEmpty() && !ignored.contains(trimmed)) {
				ignored << trimmed;
			}
		}
		for (const QString& id : values.value(QStringLiteral("--unignore"))) {
			ignored.removeAll(id.trimmed());
		}
		const auto revBefore = document.revision;
		if (!setLevelMapIgnoredHealthIssues(&document, ignored, &error)) {
			return fail(4, error);
		}
		ignoredChanged = document.revision != revBefore;
	}

	LevelHealthOptions repairOptions = healthOptions;
	repairOptions.includeIgnored = false;
	const LevelHealthReport repairScan = analyzeLevelMapHealth(document, repairOptions);
	QVector<LevelHealthIssue> fixableTargets;
	for (const LevelHealthIssue& issue : repairScan.issues) {
		if (issue.fixable && !issue.ignored) {
			fixableTargets.push_back(issue);
		}
	}

	LevelHealthRepairReport repairReport;
	if (!fixableTargets.isEmpty()) {
		if (!repairLevelMapHealth(&document, fixableTargets, repairOptions, &repairReport, &error)) {
			return fail(4, error);
		}
	}

	const LevelHealthReport after = analyzeLevelMapHealth(document, healthOptions);
	const auto saved = saveLevelMapAs(document, values.value(QStringLiteral("--output")).first(), seen.contains(QStringLiteral("--dry-run")),
		seen.contains(QStringLiteral("--overwrite")));
	if (!saved.succeeded()) {
		return fail(4, saved.errors.join(QLatin1Char('\n')));
	}

	result.payload.insert(QStringLiteral("health"), levelHealthReportJson(after));
	result.payload.insert(QStringLiteral("repair"), levelHealthRepairReportJson(repairReport));
	result.payload.insert(QStringLiteral("ignoredIssues"), QJsonArray::fromStringList(levelMapIgnoredHealthIssues(document)));
	result.payload.insert(QStringLiteral("ignoredChanged"), ignoredChanged);
	result.payload.insert(QStringLiteral("mapWritten"), saved.written);
	result.payload.insert(QStringLiteral("output"), saved.outputPath);
	result.payload.insert(QStringLiteral("dryRun"), saved.dryRun);

	if (repairReport.changed()) {
		result.lines << repairReport.summaryLines;
	} else if (ignoredChanged) {
		result.lines << Text::tr("Updated ignored health issues; no geometric repairs were needed.");
	} else {
		result.lines << Text::tr("No automatic map health fixes were needed.");
	}
	for (const QString& skipped : repairReport.skipped) {
		result.lines << Text::tr("Skipped: %1").arg(skipped);
	}
	result.lines << levelHealthReportLines(after);
	result.lines << levelMapSaveReportText(saved);
	return result;
}

} // namespace slopstudio::cli
