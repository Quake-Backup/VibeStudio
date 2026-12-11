#include "cli/workspace.h"

#include "core/asset_formats.h"
#include "core/game_installation.h"
#include "core/managed_workspace.h"
#include "core/studio_settings.h"
#include "core/workspace_document.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

namespace slopstudio::cli {

namespace {

WorkspaceCliResult runManagedWorkspaceSubcommand(const QString& action, const QStringList& arguments)
{
	const auto fail = [](int code, const QString& text) {
		return WorkspaceCliResult {code, text, {}, {}};
	};
	const QSet<QString> globals {QStringLiteral("--settings-file"), QStringLiteral("--locale"), QStringLiteral("--catalog-root")};
	const QSet<QString> flags {
		QStringLiteral("--cli"), QStringLiteral("--json"), QStringLiteral("--quiet"), QStringLiteral("--verbose"),
		QStringLiteral("--standalone"), QStringLiteral("--overwrite"), QStringLiteral("--pending"),
		QStringLiteral("--write-credits"), QStringLiteral("--list"), QStringLiteral("--status"),
		QStringLiteral("--no-safety"), QStringLiteral("--yes"),
	};
	const QSet<QString> options {
		QStringLiteral("--installation"), QStringLiteral("--game"), QStringLiteral("--game-pack"),
		QStringLiteral("--mod-pack"), QStringLiteral("--mod"), QStringLiteral("--mod-dir"), QStringLiteral("--from-folder"),
		QStringLiteral("--description"), QStringLiteral("--subfolder"), QStringLiteral("--author"),
		QStringLiteral("--license"), QStringLiteral("--url"), QStringLiteral("--notes"),
		QStringLiteral("--set"), QStringLiteral("--attribution-status"), QStringLiteral("--message"),
		QStringLiteral("--tag"), QStringLiteral("--restore"), QStringLiteral("--delete"),
	};
	const QSet<QString> repeatable {QStringLiteral("--mod-pack"), QStringLiteral("--mod"), QStringLiteral("--set")};

	QStringList positional;
	QStringList modPacks;
	QStringList selectedMods;
	QStringList setPaths;
	QHash<QString, QString> values;
	QSet<QString> seen;

	for (qsizetype i = 1; i < arguments.size(); ++i) {
		const QString arg = arguments.at(i);
		if (!arg.startsWith(QLatin1Char('-'))) {
			positional << arg;
			continue;
		}
		const qsizetype eq = arg.indexOf(QLatin1Char('='));
		const QString key = eq < 0 ? arg : arg.left(eq);
		if (seen.contains(key) && !repeatable.contains(key)) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Repeated workspace option: %1.").arg(key));
		}
		seen.insert(key);
		if (flags.contains(key) && eq < 0) {
			continue;
		}
		if (!options.contains(key) && !globals.contains(key)) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Unknown workspace option: %1.").arg(key));
		}
		QString value;
		if (eq >= 0) {
			value = arg.mid(eq + 1);
		} else if (i + 1 < arguments.size() && !arguments.at(i + 1).startsWith(QLatin1Char('-'))) {
			value = arguments.at(++i);
		}
		if (value.isEmpty()) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Missing value for workspace option %1.").arg(key));
		}
		if (key == QStringLiteral("--mod-pack")) {
			modPacks << value;
		} else if (key == QStringLiteral("--mod")) {
			selectedMods << value;
		} else if (key == QStringLiteral("--set")) {
			setPaths << value;
		} else {
			values.insert(key, value);
		}
	}

	WorkspaceCliResult result;

	if (action == QStringLiteral("list")) {
		if (positional.size() != 2) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Usage: workspace list"));
		}
		QStringList warnings;
		const QVector<ManagedWorkspace> workspaces = listManagedWorkspaces(&warnings);
		QJsonArray arr;
		for (const ManagedWorkspace& ws : workspaces) {
			QJsonObject entry = managedWorkspaceJson(ws);
			entry.insert(QStringLiteral("rootPath"), ws.rootPath);
			entry.insert(QStringLiteral("contentPath"), ws.contentPath);
			arr.append(entry);
			result.lines << QStringLiteral("%1  %2  [%3%4]")
				.arg(ws.id, ws.name, ws.gameKey.isEmpty() ? QStringLiteral("custom") : ws.gameKey,
					ws.standalone ? QStringLiteral(", standalone") : QString());
		}
		if (workspaces.isEmpty()) {
			result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "No managed workspaces yet.");
		}
		result.payload = {
			{QStringLiteral("directory"), managedWorkspacesDirectory()},
			{QStringLiteral("workspaces"), arr},
			{QStringLiteral("warnings"), QJsonArray::fromStringList(warnings)},
		};
		return result;
	}

	if (action == QStringLiteral("new")) {
		if (positional.size() != 3) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli",
				"Usage: workspace new <name> [--installation <id>] [--game <key>] [--game-pack <id>] [--mod-pack <id>] [--standalone] [--from-folder <dir>]"));
		}
		WorkspaceCreateRequest req;
		req.name = positional.at(2);
		req.description = values.value(QStringLiteral("--description"));
		req.installationId = values.value(QStringLiteral("--installation"));
		req.gameKey = values.value(QStringLiteral("--game"));
		req.gamePackId = values.value(QStringLiteral("--game-pack"));
		req.modPackIds = modPacks;
		req.selectedMods = selectedMods;
		req.modDirectory = values.value(QStringLiteral("--mod-dir"));
		req.standalone = seen.contains(QStringLiteral("--standalone"));
		req.importFromFolder = values.value(QStringLiteral("--from-folder"));

		StudioSettings settings;
		GameInstallationProfile installProfile;
		const GameInstallationProfile* installPtr = nullptr;
		const QString requestedInstall = !req.installationId.isEmpty() ? req.installationId : settings.selectedGameInstallationId();
		if (!requestedInstall.isEmpty() && req.gameKey.isEmpty()) {
			for (const GameInstallationProfile& candidate : settings.gameInstallations()) {
				if (sameGameInstallationId(candidate.id, requestedInstall)) {
					installProfile = candidate;
					installPtr = &installProfile;
					break;
				}
			}
		} else if (!req.installationId.isEmpty()) {
			for (const GameInstallationProfile& candidate : settings.gameInstallations()) {
				if (sameGameInstallationId(candidate.id, req.installationId)) {
					installProfile = candidate;
					installPtr = &installProfile;
					break;
				}
			}
		}

		ManagedWorkspace created;
		QString error;
		if (!createManagedWorkspace(req, installPtr, &created, &error)) {
			return fail(4, error);
		}
		result.payload = {
			{QStringLiteral("workspace"), managedWorkspaceJson(created)},
			{QStringLiteral("rootPath"), created.rootPath},
			{QStringLiteral("contentPath"), created.contentPath},
		};
		result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Created workspace %1 (%2)").arg(created.name, created.id)
			<< created.rootPath;
		return result;
	}

	if (action == QStringLiteral("info")) {
		if (positional.size() != 3) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Usage: workspace info <id>"));
		}
		ManagedWorkspace ws;
		QString error;
		if (!loadManagedWorkspace(positional.at(2), &ws, &error)) {
			return fail(3, error);
		}
		const QVector<WorkspaceContentEntry> content = listManagedWorkspaceContent(ws);
		const WorkspaceWorkingDiff diff = computeWorkspaceWorkingDiff(ws);
		WorkspaceAttributionLedger ledger;
		loadWorkspaceAttributions(ws, &ledger);
		QVector<WorkspaceSnapshot> snapshots;
		loadWorkspaceSnapshots(ws, &snapshots);

		result.payload = {
			{QStringLiteral("workspace"), managedWorkspaceJson(ws)},
			{QStringLiteral("rootPath"), ws.rootPath},
			{QStringLiteral("contentPath"), ws.contentPath},
			{QStringLiteral("contentCount"), int(content.size())},
			{QStringLiteral("savePointCount"), int(snapshots.size())},
			{QStringLiteral("workingDiff"), workspaceWorkingDiffJson(diff)},
			{QStringLiteral("attributions"), workspaceAttributionLedgerJson(ledger)},
		};
		result.lines << QStringLiteral("%1 (%2)").arg(ws.name, ws.id)
			<< QCoreApplication::translate("SlopStudioWorkspaceCli", "Path: %1").arg(ws.rootPath)
			<< QCoreApplication::translate("SlopStudioWorkspaceCli", "Game: %1 | Pack: %2 | Standalone: %3")
				.arg(ws.gameKey, ws.gamePackId.isEmpty() ? QStringLiteral("-") : ws.gamePackId, ws.standalone ? QStringLiteral("yes") : QStringLiteral("no"));
		if (!ws.selectedMods.isEmpty()) {
			result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Mods: %1").arg(ws.selectedMods.join(QStringLiteral(", ")));
		}
		result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Files: %1 | Save points: %2 | Pending credits: %3 | Unsaved changes: %4")
			.arg(content.size()).arg(snapshots.size()).arg(ledger.needsReviewCount()).arg(diff.changes.size());
		return result;
	}

	if (action == QStringLiteral("incorporate")) {
		if (positional.size() < 4) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli",
				"Usage: workspace incorporate <id> <source...> [--subfolder <dir>] [--author <name>] [--license <lic>] [--notes <text>] [--overwrite]"));
		}
		ManagedWorkspace ws;
		QString error;
		if (!loadManagedWorkspace(positional.at(2), &ws, &error)) {
			return fail(3, error);
		}
		WorkspaceIncorporateOptions opts;
		opts.targetSubfolder = values.value(QStringLiteral("--subfolder"));
		opts.overwriteExisting = seen.contains(QStringLiteral("--overwrite"));
		opts.author = values.value(QStringLiteral("--author"));
		opts.license = values.value(QStringLiteral("--license"));
		opts.sourceUrl = values.value(QStringLiteral("--url"));
		opts.notes = values.value(QStringLiteral("--notes"));
		if (values.contains(QStringLiteral("--attribution-status"))) {
			bool statusOk = false;
			opts.status = workspaceAttributionStatusFromId(values.value(QStringLiteral("--attribution-status")), &statusOk);
			if (!statusOk) {
				return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Unknown attribution status. Use original, needs-review, or verified."));
			}
		}
		const QStringList sources = positional.mid(3);
		const WorkspaceIncorporateResult outcome = incorporateFilesIntoWorkspace(ws, sources, opts);
		if (!outcome.succeeded && outcome.copiedCount == 0) {
			return fail(4, outcome.error.isEmpty() ? QCoreApplication::translate("SlopStudioWorkspaceCli", "No files were incorporated.") : outcome.error);
		}
		QJsonArray itemsJson;
		for (const WorkspaceIncorporateItemResult& item : outcome.items) {
			itemsJson.append(QJsonObject {
				{QStringLiteral("sourcePath"), item.sourcePath},
				{QStringLiteral("virtualPath"), item.virtualPath},
				{QStringLiteral("copied"), item.copied},
				{QStringLiteral("skipped"), item.skipped},
				{QStringLiteral("needsAttributionReview"), item.needsAttributionReview},
				{QStringLiteral("detectedLicenseHint"), item.detectedLicenseHint},
				{QStringLiteral("error"), item.error},
			});
			if (item.copied) {
				result.lines << QStringLiteral("+ %1%2").arg(item.virtualPath,
					item.needsAttributionReview ? QStringLiteral("  [needs credits/licence review]") : QString());
			}
		}
		result.payload = {
			{QStringLiteral("workspaceId"), ws.id},
			{QStringLiteral("copiedCount"), outcome.copiedCount},
			{QStringLiteral("skippedCount"), outcome.skippedCount},
			{QStringLiteral("failedCount"), outcome.failedCount},
			{QStringLiteral("items"), itemsJson},
		};
		return result;
	}

	if (action == QStringLiteral("remove-file")) {
		if (positional.size() < 4) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Usage: workspace remove-file <id> <virtual-path...>"));
		}
		ManagedWorkspace ws;
		QString error;
		if (!loadManagedWorkspace(positional.at(2), &ws, &error)) {
			return fail(3, error);
		}
		int removed = 0;
		if (!removeWorkspaceContentFiles(ws, positional.mid(3), &removed, &error)) {
			return fail(4, error);
		}
		result.payload = {{QStringLiteral("workspaceId"), ws.id}, {QStringLiteral("removedCount"), removed}};
		result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Removed %n file(s) from %1.", nullptr, removed).arg(ws.name);
		return result;
	}

	if (action == QStringLiteral("credits")) {
		if (positional.size() != 3) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli",
				"Usage: workspace credits <id> [--pending] [--set <vpath> --attribution-status <status> --author <name> --license <lic>] [--write-credits]"));
		}
		ManagedWorkspace ws;
		QString error;
		if (!loadManagedWorkspace(positional.at(2), &ws, &error)) {
			return fail(3, error);
		}
		if (!setPaths.isEmpty()) {
			WorkspaceAttributionStatus status = WorkspaceAttributionStatus::Verified;
			if (values.contains(QStringLiteral("--attribution-status"))) {
				bool statusOk = false;
				status = workspaceAttributionStatusFromId(values.value(QStringLiteral("--attribution-status")), &statusOk);
				if (!statusOk) {
					return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Unknown attribution status. Use original, needs-review, or verified."));
				}
			}
			if (!updateWorkspaceAttributions(ws, setPaths, status, values.value(QStringLiteral("--author")),
					values.value(QStringLiteral("--license")), values.value(QStringLiteral("--url")),
					values.value(QStringLiteral("--notes")), &error)) {
				return fail(4, error);
			}
		}
		WorkspaceAttributionLedger ledger;
		if (!loadWorkspaceAttributions(ws, &ledger, &error)) {
			return fail(4, error);
		}
		QString creditsPath;
		if (seen.contains(QStringLiteral("--write-credits"))) {
			if (!writeWorkspaceCreditsFile(ws, ledger, &creditsPath, &error)) {
				return fail(4, error);
			}
		}
		const bool pendingOnly = seen.contains(QStringLiteral("--pending"));
		const QVector<WorkspaceAttributionEntry> rows = pendingOnly ? ledger.pendingEntries() : ledger.entries;
		for (const WorkspaceAttributionEntry& entry : rows) {
			result.lines << QStringLiteral("[%1] %2  %3  %4")
				.arg(workspaceAttributionStatusId(entry.status), entry.virtualPath, entry.author, entry.license);
		}
		if (rows.isEmpty()) {
			result.lines << (pendingOnly
				? QCoreApplication::translate("SlopStudioWorkspaceCli", "No files awaiting credit/licence review.")
				: QCoreApplication::translate("SlopStudioWorkspaceCli", "No attribution records yet."));
		}
		result.payload = {
			{QStringLiteral("workspaceId"), ws.id},
			{QStringLiteral("attributions"), workspaceAttributionLedgerJson(ledger)},
			{QStringLiteral("creditsPath"), creditsPath},
			{QStringLiteral("creditsText"), generateWorkspaceCreditsText(ws, ledger)},
		};
		return result;
	}

	if (action == QStringLiteral("save-point")) {
		if (positional.size() != 3) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli",
				"Usage: workspace save-point <id> [--list | --status | --message <msg> [--tag <tag>] | --restore <snap-id> | --delete <snap-id>]"));
		}
		ManagedWorkspace ws;
		QString error;
		if (!loadManagedWorkspace(positional.at(2), &ws, &error)) {
			return fail(3, error);
		}
		if (seen.contains(QStringLiteral("--status"))) {
			const WorkspaceWorkingDiff diff = computeWorkspaceWorkingDiff(ws, &error);
			result.payload = {
				{QStringLiteral("workspaceId"), ws.id},
				{QStringLiteral("headSnapshotId"), ws.headSnapshotId},
				{QStringLiteral("workingDiff"), workspaceWorkingDiffJson(diff)},
			};
			result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Head: %1 | Changes: %2 (+%3 ~%4 -%5)")
				.arg(ws.headSnapshotId.isEmpty() ? QStringLiteral("(none)") : ws.headSnapshotId)
				.arg(diff.changes.size()).arg(diff.addedCount()).arg(diff.modifiedCount()).arg(diff.removedCount());
			for (const WorkspaceFileChange& change : diff.changes) {
				result.lines << QStringLiteral("  %1  %2").arg(change.kind, change.virtualPath);
			}
			return result;
		}
		if (values.contains(QStringLiteral("--restore"))) {
			const QString targetId = values.value(QStringLiteral("--restore"));
			WorkspaceSnapshot safety;
			if (!restoreWorkspaceSavePoint(&ws, targetId, !seen.contains(QStringLiteral("--no-safety")), &safety, &error)) {
				return fail(4, error);
			}
			result.payload = {
				{QStringLiteral("workspaceId"), ws.id},
				{QStringLiteral("restoredId"), targetId},
				{QStringLiteral("safetySavePointId"), safety.id},
			};
			result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Restored workspace %1 to save point %2.").arg(ws.name, targetId);
			return result;
		}
		if (values.contains(QStringLiteral("--delete"))) {
			const QString targetId = values.value(QStringLiteral("--delete"));
			if (!deleteWorkspaceSavePoint(&ws, targetId, &error)) {
				return fail(4, error);
			}
			result.payload = {{QStringLiteral("workspaceId"), ws.id}, {QStringLiteral("deletedId"), targetId}};
			result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Deleted save point %1.").arg(targetId);
			return result;
		}
		if (values.contains(QStringLiteral("--message"))) {
			WorkspaceSnapshot created;
			if (!createWorkspaceSavePoint(&ws, values.value(QStringLiteral("--message")), values.value(QStringLiteral("--tag")), false, &created, &error)) {
				return fail(4, error);
			}
			result.payload = {
				{QStringLiteral("workspaceId"), ws.id},
				{QStringLiteral("savePoint"), workspaceSnapshotJson(created)},
			};
			result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Created save point %1: %2").arg(created.id, created.message);
			return result;
		}
		// Default / --list: list save points newest first.
		QVector<WorkspaceSnapshot> snapshots;
		if (!loadWorkspaceSnapshots(ws, &snapshots, &error)) {
			return fail(4, error);
		}
		QJsonArray arr;
		for (auto it = snapshots.crbegin(); it != snapshots.crend(); ++it) {
			arr.append(workspaceSnapshotJson(*it));
			const QString headMark = it->id == ws.headSnapshotId ? QStringLiteral("* ") : QStringLiteral("  ");
			result.lines << QStringLiteral("%1%2  %3  (+%4 ~%5 -%6)")
				.arg(headMark, it->id, it->message).arg(it->addedCount).arg(it->modifiedCount).arg(it->removedCount);
		}
		result.payload = {
			{QStringLiteral("workspaceId"), ws.id},
			{QStringLiteral("headSnapshotId"), ws.headSnapshotId},
			{QStringLiteral("savePoints"), arr},
		};
		return result;
	}

	if (action == QStringLiteral("delete")) {
		if (positional.size() != 3) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Usage: workspace delete <id> --yes"));
		}
		if (!seen.contains(QStringLiteral("--yes"))) {
			return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Pass --yes to confirm deleting the managed workspace."));
		}
		QString error;
		if (!deleteManagedWorkspace(positional.at(2), &error)) {
			return fail(4, error);
		}
		result.payload = {{QStringLiteral("deleted"), positional.at(2)}};
		result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Deleted workspace %1.").arg(positional.at(2));
		return result;
	}

	return fail(2, QCoreApplication::translate("SlopStudioWorkspaceCli", "Unknown workspace subcommand."));
}

} // namespace

WorkspaceCliResult runWorkspaceCommand(const QStringList& arguments)
{
	// Detect managed workspace subcommands cleanly before portable .slopworkspace parsing.
	QStringList barePositional;
	const QSet<QString> globalWithVal {QStringLiteral("--settings-file"), QStringLiteral("--locale"), QStringLiteral("--catalog-root")};
	for (qsizetype i = 1; i < arguments.size(); ++i) {
		const QString arg = arguments.at(i);
		if (arg.startsWith(QLatin1Char('-'))) {
			const qsizetype eq = arg.indexOf(QLatin1Char('='));
			const QString key = eq < 0 ? arg : arg.left(eq);
			if (globalWithVal.contains(key) && eq < 0 && i + 1 < arguments.size()) {
				++i;
			}
			continue;
		}
		barePositional << arg;
		if (barePositional.size() >= 2) {
			break;
		}
	}
	if (barePositional.value(0) == QStringLiteral("workspace")) {
		const QString sub = barePositional.value(1);
		static const QSet<QString> managedActions {
			QStringLiteral("list"), QStringLiteral("new"), QStringLiteral("info"),
			QStringLiteral("incorporate"), QStringLiteral("remove-file"), QStringLiteral("credits"),
			QStringLiteral("save-point"), QStringLiteral("delete"),
		};
		if (managedActions.contains(sub)) {
			return runManagedWorkspaceSubcommand(sub, arguments);
		}
	}

	const auto fail = [](int code, const char* text) {
		return WorkspaceCliResult {code, QCoreApplication::translate("SlopStudioWorkspaceCli", text), {}, {}};
	};
	const QSet<QString> globals {"--settings-file", "--locale", "--catalog-root"};
	const QSet<QString> flags {"--cli", "--json", "--quiet", "--verbose", "--overwrite", "--dry-run", "--from-session"};
	const QSet<QString> options {"--project", "--package", "--map", "--map-name", "--code", "--current-code", "--active-module", "--module", "--model"};
	QStringList positional, codeFiles, modelSources; QHash<QString, QString> values; QSet<QString> seen;
	for (qsizetype i = 1; i < arguments.size(); ++i) {
		const auto arg = arguments[i];
		if (!arg.startsWith('-')) { positional << arg; continue; }
		const auto equal = arg.indexOf('='); const auto key = equal < 0 ? arg : arg.left(equal);
		if (seen.contains(key) && key != QStringLiteral("--code") && key != QStringLiteral("--model")) { return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "Repeated workspace or format option.")); }
		seen.insert(key);
		if (flags.contains(key) && equal < 0) { continue; }
		if (!options.contains(key) && !globals.contains(key)) { return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "Unknown workspace or format option.")); }
		QString value;
		if (equal >= 0) { value = arg.mid(equal + 1); }
		else if (i + 1 < arguments.size() && !arguments[i + 1].startsWith('-')) { value = arguments[++i]; }
		if (value.isEmpty()) { return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "Missing workspace or format option value.")); }
		if (key == QStringLiteral("--code")) { codeFiles << value; } else if (key == QStringLiteral("--model")) { modelSources << value; } else { values.insert(key, value); }
	}
	const auto family = positional.value(0), action = positional.value(1);
	const bool catalog = family == QStringLiteral("asset") && action == QStringLiteral("formats");
	const bool route = family == QStringLiteral("asset") && action == QStringLiteral("route");
	const bool create = family == QStringLiteral("workspace") && action == QStringLiteral("create");
	const bool inspect = family == QStringLiteral("workspace") && action == QStringLiteral("inspect");
	if ((!catalog && !route && !create && !inspect) || positional.size() != (catalog ? 2 : 3)) {
		return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "Expected workspace list|new|info|incorporate|remove-file|credits|save-point|delete|create|inspect, asset formats, or asset route <path>."));
	}
	for (const auto& key : seen) {
		if (globals.contains(key) || QStringList {"--cli", "--json", "--quiet", "--verbose"}.contains(key)) { continue; }
		if ((catalog && key == QStringLiteral("--module")) || (create && key != QStringLiteral("--module"))) { continue; }
		return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "This option does not apply to the selected operation."));
	}
	WorkspaceCliResult result;
	if (catalog) {
		const auto module = values.value(QStringLiteral("--module"));
		if (!module.isEmpty() && !workspaceModuleIds().contains(module)) { return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "Unknown module identifier.")); }
		QJsonArray formats;
		for (const auto& format : assetFormats()) {
			if (!module.isEmpty() && format.module != module) { continue; }
			formats.append(assetFormatJson(format));
			result.lines << QStringLiteral("%1  [%2]  read=%3  export=%4").arg(format.id, format.module,
				format.runtimeRead ? format.readCapability : QStringLiteral("unavailable"), format.exportProfiles.join(','));
		}
		result.payload = {{"formats", formats}}; return result;
	}
	if (route) {
		const auto* descriptor = assetFormatForPath(positional[2]);
		const auto kind = assetPreviewKindForPath(positional[2]);
		const auto module = descriptor ? descriptor->module : kind == AssetPreviewKind::Text ? QStringLiteral("code") : QStringLiteral("packages");
		result.payload = {{"path", positional[2]}, {"module", module}, {"recognized", descriptor != nullptr || kind == AssetPreviewKind::Text},
			{"format", descriptor ? QJsonValue(assetFormatJson(*descriptor)) : QJsonValue(QJsonValue::Null)}};
		result.lines << module; return result;
	}
	const auto path = QFileInfo(positional[2]).absoluteFilePath();
	WorkspaceDocument document; QByteArray revision; QString error;
	if (inspect) {
		if (!QFileInfo::exists(path)) { return fail(3, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "Workspace file not found.")); }
		if (!readWorkspaceDocument(path, &document, &revision, &error)) { return {4, error, {}, {}}; }
	} else {
		if (seen.contains(QStringLiteral("--from-session"))) {
			StudioSettings settings; const auto session = settings.lastSession();
			document.projectPath = settings.currentProjectPath(); document.packagePath = session.packagePath;
			document.mapPath = session.mapPath; document.mapName = session.mapName; document.codeFiles = session.codeFiles; document.currentCodeFile = session.currentCodeFile;
			for (const StudioSession::CodeView& view : session.codeViews) {
				if (view.group == 1 && !view.path.isEmpty() && !document.secondCodeFiles.contains(view.path)) {
					document.secondCodeFiles << view.path;
				}
			}
			if (!document.secondCodeFiles.isEmpty()) {
				document.currentSecondCodeFile = document.secondCodeFiles.contains(session.currentSecondCodeFile) ? session.currentSecondCodeFile : document.secondCodeFiles.first();
				document.activeCodeGroup = session.activeCodeGroup == 1 ? 1 : 0;
			}
		}
		const auto setPath = [&](const char* key, QString* target) { if (values.contains(QLatin1String(key))) { *target = QFileInfo(values.value(QLatin1String(key))).absoluteFilePath(); } };
		setPath("--project", &document.projectPath); setPath("--package", &document.packagePath); setPath("--map", &document.mapPath); setPath("--current-code", &document.currentCodeFile);
		if (values.contains(QStringLiteral("--map-name"))) { document.mapName = values.value(QStringLiteral("--map-name")); }
		if (values.contains(QStringLiteral("--active-module"))) { document.activeModule = values.value(QStringLiteral("--active-module")); }
		for (const auto& code : codeFiles) { const auto file = QFileInfo(code).absoluteFilePath(); if (!document.codeFiles.contains(file)) { document.codeFiles << file; } }
		for (const auto& model : modelSources) { const auto file = QFileInfo(model).absoluteFilePath(); if (!document.modelSources.contains(file)) { document.modelSources << file; } }
		if (QFileInfo::exists(path)) {
			if (!seen.contains(QStringLiteral("--overwrite"))) { return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "The workspace exists. Use --overwrite after reviewing it.")); }
			WorkspaceDocument existing;
			if (!readWorkspaceDocument(path, &existing, &revision, &error)) { return {4, error, {}, {}}; }
			document.extensions = existing.extensions;
		}
		WorkspaceDocument checked;
		if (!parseWorkspaceDocument(QJsonDocument(workspaceDocumentJson(document, path)).toJson(), path, &checked, &error)) { return {2, error, {}, {}}; }
		if (QFileInfo(path).suffix().compare(QStringLiteral("slopworkspace"), Qt::CaseInsensitive) != 0 || !QDir(QFileInfo(path).absolutePath()).exists() || QFileInfo(path).isSymLink()) {
			return fail(2, QT_TRANSLATE_NOOP("SlopStudioWorkspaceCli", "Choose a .slopworkspace file in an existing folder, with no symbolic-link destination."));
		}
		if (!seen.contains(QStringLiteral("--dry-run")) && !writeWorkspaceDocument(path, document, revision, &revision, &error)) { return {4, error, {}, {}}; }
	}
	result.payload = {{"path", path}, {"workspace", workspaceDocumentJson(document, path)}, {"missingReferences", QJsonArray::fromStringList(workspaceMissingReferences(document))},
		{"revision", QString::fromLatin1(revision.toHex())}, {"dryRun", seen.contains(QStringLiteral("--dry-run"))}};
	result.lines << path << QCoreApplication::translate("SlopStudioWorkspaceCli", "Active module: %1").arg(document.activeModule);
	for (const auto& missing : workspaceMissingReferences(document)) { result.lines << QCoreApplication::translate("SlopStudioWorkspaceCli", "Missing: %1").arg(missing); }
	return result;
}

} // namespace slopstudio::cli
