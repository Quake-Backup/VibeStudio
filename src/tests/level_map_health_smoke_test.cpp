#include "core/level_document.h"
#include "core/level_map.h"
#include "core/level_map_health.h"
#include "core/level_scene.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>

#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* label, const QString& detail = {})
{
	if (!condition) {
		std::cerr << "FAIL: " << label;
		if (!detail.isEmpty()) {
			std::cerr << " (" << detail.toStdString() << ")";
		}
		std::cerr << '\n';
	}
	return condition;
}

QByteArray makeBoxBrush(double x0, double y0, double z0, double x1, double y1, double z1, const QString& tex = QStringLiteral("e1u1/wall1"),
	const QString& extraFaceLine = {}, const QString& face0Suffix = QStringLiteral(" 0 0 0 1 1 0 0 0"),
	const QString& otherSuffix = QStringLiteral(" 0 0 0 1 1 0 0 0"))
{
	const auto n = [](double v) { return QString::number(v, 'g', 10); };
	QString out;
	out += QStringLiteral("{\n");
	// 6 outward-facing half-spaces for Quake/Quake II .map: normal = (p0 - p1) x (p2 - p1)
	out += QStringLiteral("( %1 %2 %3 ) ( %1 %4 %3 ) ( %1 %4 %5 ) %6%7\n").arg(n(x0), n(y1), n(z1), n(y0), n(z0), tex, face0Suffix);
	out += QStringLiteral("( %1 %2 %3 ) ( %1 %2 %4 ) ( %1 %5 %4 ) %6%7\n").arg(n(x1), n(y0), n(z0), n(z1), n(y1), tex, otherSuffix);
	out += QStringLiteral("( %1 %2 %3 ) ( %1 %2 %4 ) ( %5 %2 %4 ) %6%7\n").arg(n(x0), n(y0), n(z0), n(z1), n(x1), tex, otherSuffix);
	out += QStringLiteral("( %1 %2 %3 ) ( %4 %2 %3 ) ( %4 %2 %5 ) %6%7\n").arg(n(x1), n(y1), n(z1), n(x0), n(z0), tex, otherSuffix);
	out += QStringLiteral("( %1 %2 %3 ) ( %4 %2 %3 ) ( %4 %5 %3 ) %6%7\n").arg(n(x1), n(y1), n(z0), n(x0), n(y0), tex, otherSuffix);
	out += QStringLiteral("( %1 %2 %3 ) ( %1 %4 %3 ) ( %5 %4 %3 ) %6%7\n").arg(n(x0), n(y0), n(z1), n(y1), n(x1), tex, otherSuffix);
	if (!extraFaceLine.isEmpty()) {
		out += extraFaceLine + QLatin1Char('\n');
	}
	out += QStringLiteral("}\n");
	return out.toUtf8();
}

QByteArray buildHealthFixtureMap()
{
	QByteArray map;
	map += "// Game: Quake 2\n";
	map += "{\n\"classname\" \"worldspawn\"\n";
	// Brush 0: healthy brush
	map += makeBoxBrush(0, 0, 0, 64, 64, 64);
	// Brush 1: exact duplicate of Brush 0
	map += makeBoxBrush(0, 0, 0, 64, 64, 64);
	// Brush 2: micro brush (0.25 units thick)
	map += makeBoxBrush(128, 0, 0, 128.25, 16, 16);
	// Brush 3: redundant duplicate plane (7th face duplicates first face)
	map += makeBoxBrush(256, 0, 0, 320, 64, 64, QStringLiteral("e1u1/wall1"),
		QStringLiteral("( 256 64 64 ) ( 256 0 64 ) ( 256 0 0 ) e1u1/wall1 0 0 0 1 1 0 0 0"));
	// Brush 4: off-grid vertices (384.5)
	map += makeBoxBrush(384.5, 0, 0, 448, 64, 64);
	// Brush 5: broken texture axes (zero scale on face 0)
	map += makeBoxBrush(512, 0, 0, 576, 64, 64, QStringLiteral("e1u1/wall1"), {}, QStringLiteral(" 0 0 0 0 0 0 0 0"));
	// Brush 6: mixed content flags (detail on face 0, 0 on others)
	map += makeBoxBrush(640, 0, 0, 704, 64, 64, QStringLiteral("e1u1/wall1"), {}, QStringLiteral(" 0 0 0 1 1 134217728 0 0"));
	map += "}\n";
	// Entity 1: empty func_wall without model
	map += "{\n\"classname\" \"func_wall\"\n}\n";
	// Entity 2: point entity outside ±4096 soft bounds
	map += "{\n\"classname\" \"info_player_start\"\n\"origin\" \"9000 0 0\"\n}\n";
	return map;
}

QSet<QString> issueKinds(const LevelHealthReport& report)
{
	QSet<QString> kinds;
	for (const LevelHealthIssue& issue : report.issues) {
		kinds.insert(issue.kindId);
	}
	return kinds;
}

bool runCli(const QString& binary, const QStringList& args, int* exitCode, QByteArray* out, QByteArray* err)
{
	QProcess proc;
	proc.start(binary, args);
	if (!proc.waitForFinished(30000)) {
		proc.kill();
		return false;
	}
	*exitCode = proc.exitCode();
	*out = proc.readAllStandardOutput();
	*err = proc.readAllStandardError();
	return true;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temp dir is valid")) {
		return 1;
	}

	const QString fixturePath = QDir(temp.path()).filePath(QStringLiteral("health_fixture.map"));
	{
		QFile f(fixturePath);
		if (!expect(f.open(QIODevice::WriteOnly) && f.write(buildHealthFixtureMap()) > 0, "write fixture map")) {
			return 1;
		}
	}

	bool ok = true;
	QString error;
	LevelMapDocument doc;
	ok &= expect(loadLevelMap({fixturePath}, &doc, &error), "load health fixture map", error);
	if (!ok) {
		return 1;
	}

	// Add an empty scene group so all 9 validators are exercised.
	QString emptyGroupId;
	ok &= expect(createLevelSceneNode(&doc, LevelSceneNodeKind::Group, QStringLiteral("Unused Props"), QString(), &emptyGroupId, &error),
		"create empty scene group", error);

	const LevelHealthReport initial = analyzeLevelMapHealth(doc);
	const QSet<QString> kinds = issueKinds(initial);
	const QStringList quakeKinds {
		QStringLiteral("duplicate-brush"),
		QStringLiteral("micro-brush"),
		QStringLiteral("redundant-planes"),
		QStringLiteral("off-grid-vertices"),
		QStringLiteral("broken-texture-axes"),
		QStringLiteral("mixed-contents-brush"),
		QStringLiteral("empty-entity"),
		QStringLiteral("empty-group"),
		QStringLiteral("outside-soft-bounds"),
	};
	for (const QString& expectedKind : quakeKinds) {
		ok &= expect(kinds.contains(expectedKind), "detected all 9 Quake health kinds", expectedKind);
	}
	for (const QString& id : allLevelHealthKindIds()) {
		LevelHealthIssueKind parsed = LevelHealthIssueKind::DuplicateBrush;
		ok &= expect(levelHealthKindFromId(id, &parsed) && levelHealthKindId(parsed) == id, "health kind id round-trips", id);
	}
	ok &= expect(initial.fixableCount >= 7, "at least 7 fixable issues detected", QString::number(initial.fixableCount));

	// Verify single-undo repair fixes all fixable kinds cleanly.
	const qsizetype undoBefore = doc.undoStack.size();
	LevelHealthRepairReport repairReport;
	ok &= expect(repairLevelMapHealth(&doc, initial.issues, {}, &repairReport, &error), "repair all fixable issues", error);
	ok &= expect(doc.undoStack.size() == undoBefore + 1, "repair collapses into exactly one undo step",
		QStringLiteral("%1 -> %2").arg(undoBefore).arg(doc.undoStack.size()));
	ok &= expect(repairReport.deletedObjects >= 3, "deleted duplicate, micro, and empty entity", QString::number(repairReport.deletedObjects));
	ok &= expect(repairReport.removedGroups == 1, "removed empty group", QString::number(repairReport.removedGroups));
	ok &= expect(repairReport.roundedObjects >= 1, "rounded off-grid brush", QString::number(repairReport.roundedObjects));
	ok &= expect(repairReport.resetFaces >= 1, "reset broken texture axis face", QString::number(repairReport.resetFaces));
	ok &= expect(repairReport.unifiedBrushes >= 1, "unified mixed brush content flags", QString::number(repairReport.unifiedBrushes));
	ok &= expect(repairReport.prunedBrushes >= 1, "pruned redundant brush planes", QString::number(repairReport.prunedBrushes));

	const LevelHealthReport afterRepair = analyzeLevelMapHealth(doc);
	const QSet<QString> remainingKinds = issueKinds(afterRepair);
	ok &= expect(afterRepair.fixableCount == 0, "zero fixable issues remain after repair",
		QStringList(remainingKinds.cbegin(), remainingKinds.cend()).join(QStringLiteral(", ")));
	ok &= expect(!remainingKinds.contains(QStringLiteral("redundant-planes")), "redundant-planes were pruned by repair");
	ok &= expect(remainingKinds.contains(QStringLiteral("outside-soft-bounds")), "non-fixable outside-soft-bounds still reported");
	ok &= expect(!setLevelMapHealthIssueIgnored(nullptr, QStringLiteral("x"), true, &error), "null document rejected safely by setLevelMapHealthIssueIgnored");

	// Undo restores every single issue; redo reapplies all fixes.
	ok &= expect(undoLevelMapEdit(&doc, &error), "undo map health repair", error);
	const LevelHealthReport afterUndo = analyzeLevelMapHealth(doc);
	ok &= expect(issueKinds(afterUndo) == kinds, "undo restores all 9 health issue kinds");

	ok &= expect(redoLevelMapEdit(&doc, &error), "redo map health repair", error);
	ok &= expect(analyzeLevelMapHealth(doc).fixableCount == 0, "redo leaves zero fixable issues");

	// Per-map ignore persistence across save and reload.
	QString outsideId;
	for (const LevelHealthIssue& issue : afterRepair.issues) {
		if (issue.kind == LevelHealthIssueKind::OutsideSoftBounds) {
			outsideId = issue.id;
			break;
		}
	}
	ok &= expect(!outsideId.isEmpty(), "found outside-soft-bounds issue id");
	ok &= expect(setLevelMapHealthIssueIgnored(&doc, outsideId, true, &error), "ignore outside-soft-bounds issue", error);
	const LevelHealthReport hiddenIgnored = analyzeLevelMapHealth(doc);
	ok &= expect(hiddenIgnored.ignoredCount == 1 && !issueKinds(hiddenIgnored).contains(QStringLiteral("outside-soft-bounds")),
		"ignored issue hidden by default");
	LevelHealthOptions showIgnoredOpts;
	showIgnoredOpts.includeIgnored = true;
	const LevelHealthReport shownIgnored = analyzeLevelMapHealth(doc, showIgnoredOpts);
	ok &= expect(shownIgnored.ignoredCount == 1 && issueKinds(shownIgnored).contains(QStringLiteral("outside-soft-bounds")),
		"ignored issue visible when includeIgnored is true");

	const QString savedPath = QDir(temp.path()).filePath(QStringLiteral("health_saved.map"));
	const LevelMapSaveReport saved = saveLevelMapAs(doc, savedPath, false, true);
	ok &= expect(saved.succeeded() && saved.written, "save repaired map with ignored key", saved.errors.join(QStringLiteral("; ")));
	LevelMapDocument reloaded;
	ok &= expect(loadLevelMap({savedPath}, &reloaded, &error), "reload saved map", error);
	ok &= expect(levelMapIgnoredHealthIssues(reloaded).contains(outsideId), "ignored health issue persists after save & reload");
	ok &= expect(analyzeLevelMapHealth(reloaded).fixableCount == 0, "reloaded map stays clean of fixable issues");

	// Doom binary & UDMF LinedefFlagMismatch validation and auto-fix.
	{
		LevelMapCreateRequest doomOpts;
		doomOpts.game = QStringLiteral("doom2");
		doomOpts.mapName = QStringLiteral("MAP01");
		LevelMapDocument doomDoc;
		ok &= expect(createLevelMap(doomOpts, &doomDoc, &error), "create starter Doom map for flag-mismatch check", error);
		if (!doomDoc.doomLinedefs.isEmpty()) {
			// Mark a 1-sided linedef with the two-sided flag (0x0004) so it mismatches.
			ok &= expect(setLevelMapLinedefProperty(&doomDoc, doomDoc.doomLinedefs.first().id, QStringLiteral("flags"), QStringLiteral("4"), &error),
				"inject stray two-sided flag on 1-sided linedef", error);
			const LevelHealthReport doomReport = analyzeLevelMapHealth(doomDoc);
			ok &= expect(issueKinds(doomReport).contains(QStringLiteral("linedef-flag-mismatch")),
				"detected linedef-flag-mismatch on binary Doom map");
			LevelHealthRepairReport doomRepair;
			ok &= expect(repairLevelMapHealth(&doomDoc, doomReport.issues, {}, &doomRepair, &error),
				"repair linedef-flag-mismatch on binary Doom map", error);
			ok &= expect(doomRepair.repairedLinedefs >= 1, "repaired at least 1 mismatched linedef",
				QString::number(doomRepair.repairedLinedefs));
			ok &= expect(!issueKinds(analyzeLevelMapHealth(doomDoc)).contains(QStringLiteral("linedef-flag-mismatch")),
				"linedef-flag-mismatch cleared after repair");
			ok &= expect(undoLevelMapEdit(&doomDoc, &error) && issueKinds(analyzeLevelMapHealth(doomDoc)).contains(QStringLiteral("linedef-flag-mismatch")),
				"undo restores linedef-flag-mismatch");
		}
		// UDMF creation mirrors doomThings into entities and supports twosided flag repair.
		LevelMapCreateRequest udmfOpts;
		udmfOpts.game = QStringLiteral("doom-udmf");
		udmfOpts.mapName = QStringLiteral("MAP01");
		LevelMapDocument udmfDoc;
		ok &= expect(createLevelMap(udmfOpts, &udmfDoc, &error), "create starter UDMF map", error);
		ok &= expect(udmfDoc.entities.size() == udmfDoc.doomThings.size() && !udmfDoc.entities.isEmpty(),
			"new UDMF map mirrors doomThings into entities");
	}

	// CLI checks (if slopstudio binary passed in argv[1]).
	if (argc >= 2 && QFileInfo::exists(QString::fromLocal8Bit(argv[1]))) {
		const QString cliBin = QString::fromLocal8Bit(argv[1]);
		int code = -1;
		QByteArray out;
		QByteArray err;

		// 1. map inspect --json includes healthReport
		ok &= expect(runCli(cliBin, {QStringLiteral("--cli"), QStringLiteral("map"), QStringLiteral("inspect"), fixturePath, QStringLiteral("--json")},
			&code, &out, &err), "run map inspect --json");
		ok &= expect(code == 0, "map inspect exits 0", QString::fromUtf8(err));
		const QJsonObject inspectObj = QJsonDocument::fromJson(out).object();
		const QJsonObject healthObj = inspectObj.value(QStringLiteral("map")).toObject().value(QStringLiteral("healthReport")).toObject();
		ok &= expect(healthObj.value(QStringLiteral("issueCount")).toInt() >= 8, "map inspect JSON includes healthReport issues",
			QString::number(healthObj.value(QStringLiteral("issueCount")).toInt()));

		// 2. map repair inspect-only
		ok &= expect(runCli(cliBin, {QStringLiteral("--cli"), QStringLiteral("map"), QStringLiteral("repair"), fixturePath, QStringLiteral("--json")},
			&code, &out, &err), "run map repair inspect-only");
		ok &= expect(code == 0, "map repair inspect exits 0", QString::fromUtf8(err));
		const QJsonObject repairInspect = QJsonDocument::fromJson(out).object();
		ok &= expect(!repairInspect.value(QStringLiteral("mapWritten")).toBool(), "inspect-only does not write map");
		ok &= expect(repairInspect.value(QStringLiteral("health")).toObject().value(QStringLiteral("fixableCount")).toInt() >= 6,
			"inspect-only reports fixable count");

		// 3. map repair --dry-run with --kind filter
		const QString dryOut = QDir(temp.path()).filePath(QStringLiteral("dry_out.map"));
		ok &= expect(runCli(cliBin, {QStringLiteral("--cli"), QStringLiteral("map"), QStringLiteral("repair"), fixturePath,
			QStringLiteral("--kind"), QStringLiteral("duplicate-brush"), QStringLiteral("--output"), dryOut, QStringLiteral("--dry-run"),
			QStringLiteral("--json")}, &code, &out, &err), "run map repair --dry-run");
		ok &= expect(code == 0, "map repair --dry-run exits 0", QString::fromUtf8(err));
		const QJsonObject dryObj = QJsonDocument::fromJson(out).object();
		ok &= expect(dryObj.value(QStringLiteral("dryRun")).toBool() && !dryObj.value(QStringLiteral("mapWritten")).toBool()
			&& !QFileInfo::exists(dryOut), "dry-run does not create output file");
		ok &= expect(dryObj.value(QStringLiteral("repair")).toObject().value(QStringLiteral("deletedObjects")).toInt() == 1,
			"kind-filtered repair deletes only the duplicate brush");

		// 4. map repair full write + --ignore
		const QString repairedOut = QDir(temp.path()).filePath(QStringLiteral("cli_repaired.map"));
		ok &= expect(runCli(cliBin, {QStringLiteral("--cli"), QStringLiteral("map"), QStringLiteral("repair"), fixturePath,
			QStringLiteral("--ignore"), outsideId, QStringLiteral("--output"), repairedOut, QStringLiteral("--json")}, &code, &out, &err),
			"run map repair write + ignore");
		ok &= expect(code == 0, "map repair write exits 0", QString::fromUtf8(err));
		const QJsonObject writeObj = QJsonDocument::fromJson(out).object();
		ok &= expect(writeObj.value(QStringLiteral("mapWritten")).toBool() && QFileInfo::exists(repairedOut), "map repair writes output map");
		ok &= expect(writeObj.value(QStringLiteral("health")).toObject().value(QStringLiteral("fixableCount")).toInt() == 0,
			"repaired output has zero fixable issues");
		ok &= expect(writeObj.value(QStringLiteral("ignoredIssues")).toArray().contains(outsideId), "CLI persisted ignored issue id");

		// 5. Invalid --kind exits 2
		ok &= expect(runCli(cliBin, {QStringLiteral("--cli"), QStringLiteral("map"), QStringLiteral("repair"), fixturePath,
			QStringLiteral("--kind"), QStringLiteral("not-a-real-kind")}, &code, &out, &err), "run map repair with invalid kind");
		ok &= expect(code == 2, "invalid --kind exits with usage error 2", QString::number(code));
	}

	return ok ? 0 : 1;
}
