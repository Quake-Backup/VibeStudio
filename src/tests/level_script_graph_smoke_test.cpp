// idTech4 map script flow graph (core/level_script_graph.h), graphical node
// chart widget (app/level_script_graph_view.h), and Map Script workbench
// (app/level_script_workbench.h). Exercises Quake 4 script discovery,
// script_* callbacks, .def animation frame hooks, dynamic sys.getEntity
// prefix matching, $null_entity, layered graph layout, scopes, SVG/JSON export,
// offscreen rendering, keyboard navigation, and Qt Accessibility children.

#include "app/level_script_graph_view.h"
#include "app/level_script_workbench.h"
#include "app/studio_theme.h"
#include "app/ui_primitives.h"
#include "core/idtech4_script.h"
#include "core/level_idtech4.h"
#include "core/level_map.h"
#include "core/level_map_script.h"
#include "core/level_script_graph.h"
#include "core/package_archive.h"
#include "core/package_staging.h"

#include <QAccessible>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <cstdio>

using namespace slopstudio;

namespace {

bool ok = true;

bool expect(bool condition, const char* label, const QString& detail = QString())
{
	if (!condition) {
		ok = false;
		std::fprintf(stderr, "FAIL: %s%s%s\n", label, detail.isEmpty() ? "" : ": ", qPrintable(detail));
	}
	return condition;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath("Fonts").toLocal8Bit());
#endif
	QApplication app(argc, argv);

	// Verify offscreen platform font resolution both before and after applying
	// the studio theme so screenshots and widgets never fall back to Agency FB.
	if (!QFontDatabase::families().isEmpty()) {
		const QString startupResolved = QFontInfo(QApplication::font()).family();
		expect(startupResolved.compare(QStringLiteral("Agency FB"), Qt::CaseInsensitive) != 0,
			"offscreen startup font avoids Agency FB", startupResolved);
	}
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
	if (!QFontDatabase::families().isEmpty()) {
		const QString themedFamily = QApplication::font().family();
		const QString themedResolved = QFontInfo(QApplication::font()).family();
		const QString monoResolved = QFontInfo(studioMonospaceFont()).family();
		expect(themedFamily.compare(QStringLiteral("Sans Serif"), Qt::CaseInsensitive) != 0
				&& themedResolved.compare(QStringLiteral("Agency FB"), Qt::CaseInsensitive) != 0,
			"themed offscreen UI font resolves cleanly", themedFamily + QStringLiteral(" -> ") + themedResolved);
		expect(monoResolved.compare(QStringLiteral("Agency FB"), Qt::CaseInsensitive) != 0,
			"studioMonospaceFont avoids Agency FB in offscreen mode", monoResolved);
	}

	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temporary folder created")) {
		return 1;
	}

	// Build a synthetic Quake 4 (Version 3) map + scripts/maps/*.script + .def
	// anim hooks inside a real .pk4 ZIP archive, testing the exact Quake 4
	// patterns observed in game/airdefense1 without shipping commercial data.
	const QByteArray mapBytes = QByteArrayLiteral(
		"Version 3\n"
		"// entity 0\n{\n\"classname\" \"worldspawn\"\n\"call\" \"map_q4demo::main\"\n\"script\" \"maps/shared_unused.script\"\n}\n"
		"// entity 1\n{\n\"classname\" \"ai_marine_medic\"\n\"name\" \"npc_medic\"\n\"origin\" \"0 0 0\"\n\"script_postHeal\" \"map_q4demo::afterHeal\"\n}\n"
		"// entity 2\n{\n\"classname\" \"trigger_once\"\n\"name\" \"tgr_bridge\"\n\"origin\" \"64 0 0\"\n\"call\" \"map_q4demo::openBridge\"\n\"target\" \"door_bridge\"\n}\n"
		"// entity 3\n{\n\"classname\" \"func_door\"\n\"name\" \"door_bridge\"\n\"origin\" \"128 0 0\"\n}\n"
		"// entity 4\n{\n\"classname\" \"func_mover\"\n\"name\" \"debris_1\"\n\"origin\" \"160 0 0\"\n}\n"
		"// entity 5\n{\n\"classname\" \"func_mover\"\n\"name\" \"debris_2\"\n\"origin\" \"192 0 0\"\n}\n"
		"// entity 6\n{\n\"classname\" \"func_mover\"\n\"name\" \"debris_3\"\n\"origin\" \"224 0 0\"\n}\n"
		"// entity 7\n{\n\"classname\" \"func_static\"\n\"name\" \"light_a\"\n\"origin\" \"0 32 0\"\n}\n"
		"// entity 8\n{\n\"classname\" \"func_static\"\n\"name\" \"light_b\"\n\"origin\" \"0 64 0\"\n}\n"
		"// entity 9\n{\n\"classname\" \"func_static\"\n\"name\" \"light_c\"\n\"origin\" \"0 96 0\"\n}\n"
		"// entity 10\n{\n\"classname\" \"func_static\"\n\"name\" \"light_d\"\n\"origin\" \"0 128 0\"\n}\n"
		"// entity 11\n{\n\"classname\" \"trigger_once\"\n\"name\" \"tgr_broken\"\n\"origin\" \"0 160 0\"\n\"call\" \"map_q4demo::missing_cb\"\n}\n");

	const QByteArray scriptBytes = QByteArrayLiteral(
		"namespace map_q4demo {\n"
		"\tfloat g_stage = 0;\n"
		"\n"
		"\tvoid openBridge() {\n"
		"\t\tg_stage = 2;\n"
		"\t\t$door_bridge.open();\n"
		"\t\t$light_a.hide();\n"
		"\t\t$light_b.hide();\n"
		"\t\t$light_c.hide();\n"
		"\t\t$light_d.hide();\n"
		"\t\t$null_entity.remove();\n"
		"\t}\n"
		"\n"
		"\tvoid afterHeal() {\n"
		"\t\tg_stage = g_stage + 1;\n"
		"\t\tsys.trigger($tgr_bridge);\n"
		"\t}\n"
		"\n"
		"\tvoid spawnDebris() {\n"
		"\t\tfloat i;\n"
		"\t\tfor ( i = 1; i <= 3; i++ ) {\n"
		"\t\t\tentity e = sys.getEntity(\"debris_\" + i);\n"
		"\t\t\te.show();\n"
		"\t\t}\n"
		"\t\tsys.wait( 1.0 );\n"
		"\t\tmap_shared::flyby();\n"
		"\t}\n"
		"\n"
		"\tvoid main() {\n"
		"\t\t$npc_medic.show();\n"
		"\t\tthread spawnDebris();\n"
		"\t}\n"
		"\n"
		"\tvoid unusedHelper() {\n"
		"\t\tsys.waitFrame();\n"
		"\t}\n"
		"}\n");

	const QByteArray sharedScriptBytes = QByteArrayLiteral(
		"namespace map_shared {\n"
		"\tvoid flyby() {\n"
		"\t\tsys.wait( 0.5 );\n"
		"\t}\n"
		"}\n");

	const QByteArray mainScriptBytes = QByteArrayLiteral(
		"#include \"scripts/maps/shared.script\"\n"
		"#include \"scripts/maps/q4demo.script\"\n");

	const QByteArray defBytes = QByteArrayLiteral(
		"model q4demo_dropship {\n"
		"\tmesh models/dropship.md5mesh\n"
		"\tanim intro models/intro.md5anim {\n"
		"\t\tframe 120 call map_q4demo::spawnDebris\n"
		"\t}\n"
		"}\n");

	const QString mapPath = temp.filePath(QStringLiteral("q4base/maps/game/q4demo.map"));
	expect(writeFile(mapPath, mapBytes), "synthetic Q4 map written");

	// Package the scripts and .def into a real .pk4 archive using PackageStagingModel.
	const QString pk4Path = temp.filePath(QStringLiteral("q4base/pak001.pk4"));
	{
		PackageStagingModel staging;
		QString err;
		expect(staging.createEmpty(PackageArchiveFormat::Pk3, QString(), &err), "staging created", err);
		expect(staging.addBytes(scriptBytes, QStringLiteral("scripts/maps/q4demo.script"), &err), "q4demo.script staged", err);
		expect(staging.addBytes(sharedScriptBytes, QStringLiteral("scripts/maps/shared.script"), &err), "shared.script staged", err);
		expect(staging.addBytes(mainScriptBytes, QStringLiteral("scripts/main.script"), &err), "main.script staged", err);
		expect(staging.addBytes(defBytes, QStringLiteral("def/levels/q4demo.def"), &err), "q4demo.def staged", err);
		PackageWriteRequest writeReq;
		writeReq.format = PackageArchiveFormat::Pk3;
		writeReq.destinationPath = pk4Path;
		writeReq.allowOverwrite = true;
		const PackageWriteReport writeRep = staging.writeArchive(writeReq);
		expect(writeRep.succeeded(), "pak001.pk4 saved", writeRep.blockedMessages.join(QStringLiteral("; ")));
	}

	LevelMapDocument document;
	QString loadErr;
	expect(loadLevelMap({mapPath, QString(), QString()}, &document, &loadErr), "Q4 map loaded", loadErr);
	expect(levelMapIsIdTech4(document) && levelMapIdTech4Version(document) == kLevelMapQuake4MapVersion, "map recognised as idTech4 Version 3");

	PackageArchive archive;
	expect(archive.load(pk4Path, &loadErr), "pak001.pk4 loaded", loadErr);

	LevelMapScriptDiscoveryOptions discOpts;
	discOpts.mapPath = mapPath;
	discOpts.archive = &archive;
	discOpts.scanGameScripts = true;
	discOpts.scanDefFrameCalls = true;

	const LevelMapScriptDiscoveryResult discovered = levelMapDiscoverScripts(document, discOpts);
	expect(discovered.error.isEmpty(), "discovery succeeded", discovered.error);
	expect(discovered.request.scriptExists && discovered.request.scriptVirtualPath == QStringLiteral("scripts/maps/q4demo.script"),
		"discovery picked scripts/maps/q4demo.script over worldspawn script key", discovered.request.scriptVirtualPath);

	const LevelMapScriptReport report = levelMapScriptReport(document, discovered.request);
	expect(report.scriptFound && report.scriptFromArchive, "report records script from archive");
	expect(report.errorCount() == 0 && report.warningCount() == 1, "only missing_cb warning ($null_entity and debris_* clean)",
		QStringLiteral("errors=%1 warnings=%2").arg(report.errorCount()).arg(report.warningCount()));
	expect(report.animHooks.size() == 1 && report.animHooks.first().resolved
			&& report.animHooks.first().functionQualifiedName == QStringLiteral("map_q4demo::spawnDebris"),
		".def animation frame hook discovered and resolved");
	expect(report.variables.size() == 1 && report.variables.first().qualifiedName == QStringLiteral("map_q4demo::g_stage"),
		"namespace variable captured");
	expect(report.variableUses.size() >= 2, "variable read/write uses captured");

	// Verify script_postHeal resolved and npc_medic has both outgoing call and incoming ref.
	int medicId = -1;
	for (const LevelMapEntity& ent : document.entities) {
		if (levelMapIdTech4EntityName(ent) == QStringLiteral("npc_medic")) {
			medicId = ent.id;
			break;
		}
	}
	expect(medicId >= 0 && report.callsOfEntity(medicId).size() == 1 && report.referencesOfEntity(medicId).size() == 1,
		"npc_medic has both script_postHeal call and $npc_medic reference");

	// --- Graph model, clustering, unification, scopes, JSON & SVG ---
	LevelScriptGraphOptions allOpts;
	allOpts.includeVariables = true;
	const LevelScriptGraph fullGraph = buildLevelScriptGraph(document, report, allOpts);
	expect(fullGraph.idTech4 && !fullGraph.nodes.isEmpty() && !fullGraph.edges.isEmpty() && !fullGraph.clusters.isEmpty(),
		"full script graph built with nodes, edges, and swimlane clusters");
	expect(fullGraph.bounds.width() > 100.0 && fullGraph.bounds.height() > 100.0, "graph bounds computed");

	// Verify unified entity node for npc_medic (both ref'd by main and calling afterHeal).
	const int medicNodeIdx = fullGraph.nodeForEntity(medicId);
	expect(medicNodeIdx >= 0 && fullGraph.nodes.at(medicNodeIdx).id == QStringLiteral("entity:%1").arg(medicId),
		"npc_medic unified as single graph node");

	// Verify entity clustering (>3 plain lights in openBridge + dynamic debris_* prefix).
	bool hasLightCluster = false;
	bool hasDebrisCluster = false;
	bool hasAnimNode = false;
	bool hasExternalNode = false;
	bool hasVarNode = false;
	bool hasMissingFnNode = false;
	for (const LevelScriptGraphNode& n : fullGraph.nodes) {
		if (n.kind == LevelScriptGraphNodeKind::EntityCluster && n.title.contains(QStringLiteral("debris_"))) {
			hasDebrisCluster = true;
			expect(n.entityIds.size() == 3, "debris_* prefix cluster matches all 3 debris entities");
		}
		if (n.kind == LevelScriptGraphNodeKind::EntityCluster && !n.title.contains(QStringLiteral("debris_")) && n.entityIds.size() >= 4) {
			hasLightCluster = true;
		}
		hasAnimNode |= n.kind == LevelScriptGraphNodeKind::AnimHook;
		hasExternalNode |= n.kind == LevelScriptGraphNodeKind::ExternalFunction && n.qualifiedName == QStringLiteral("map_shared::flyby");
		hasVarNode |= n.kind == LevelScriptGraphNodeKind::Variable && n.qualifiedName == QStringLiteral("map_q4demo::g_stage");
		hasMissingFnNode |= n.kind == LevelScriptGraphNodeKind::MissingFunction && n.canCreateFunction;
	}
	expect(hasDebrisCluster, "dynamic getEntity prefix grouped into cluster node");
	expect(hasLightCluster, ">3 plain leaf entity refs grouped into cluster node");
	expect(hasAnimNode, ".def anim hook node present");
	expect(hasExternalNode, "external namespaced function node present");
	expect(hasVarNode, "variable node present when includeVariables=true");
	expect(hasMissingFnNode, "missing function node flagged with canCreateFunction");

	// Verify scopes: FromStart, Focus, Problems.
	LevelScriptGraphOptions startOpts;
	startOpts.scope = LevelScriptGraphScope::FromStart;
	const LevelScriptGraph startGraph = buildLevelScriptGraph(document, report, startOpts);
	expect(startGraph.nodeForFunction(QStringLiteral("map_q4demo::main")) >= 0
			&& startGraph.nodeForFunction(QStringLiteral("map_q4demo::unusedHelper")) < 0,
		"FromStart scope keeps main() flow and excludes unusedHelper()");

	LevelScriptGraphOptions focusOpts;
	focusOpts.scope = LevelScriptGraphScope::Focus;
	focusOpts.focusEntityId = medicId;
	const LevelScriptGraph focusGraph = buildLevelScriptGraph(document, report, focusOpts);
	expect(focusGraph.focusNodeId == QStringLiteral("entity:%1").arg(medicId)
			&& focusGraph.nodeForFunction(QStringLiteral("map_q4demo::afterHeal")) >= 0,
		"Focus scope centres on npc_medic and includes afterHeal()");

	LevelScriptGraphOptions probOpts;
	probOpts.scope = LevelScriptGraphScope::Problems;
	const LevelScriptGraph probGraph = buildLevelScriptGraph(document, report, probOpts);
	expect(!probGraph.nodes.isEmpty() && probGraph.nodes.size() < fullGraph.nodes.size(),
		"Problems scope isolates missing_cb and its caller");

	// JSON & deterministic SVG export.
	const QJsonObject json = levelScriptGraphJson(fullGraph);
	expect(json.value(QStringLiteral("nodes")).toArray().size() == fullGraph.nodes.size()
			&& json.value(QStringLiteral("edges")).toArray().size() == fullGraph.edges.size()
			&& json.value(QStringLiteral("clusters")).toArray().size() == fullGraph.clusters.size(),
		"graph JSON matches nodes, edges, and clusters");
	const QString svgDark = levelScriptGraphSvg(fullGraph, true);
	const QString svgLight = levelScriptGraphSvg(fullGraph, false);
	expect(svgDark.contains(QStringLiteral("<svg ")) && svgDark.contains(QStringLiteral("spawnDebris")) && svgDark != svgLight,
		"deterministic dark and light SVG export");

	// --- Interactive LevelScriptGraphView & LevelScriptWorkbench UI ---
	LevelScriptWorkbench workbench;
	workbench.resize(1200, 620);
	workbench.show();
	workbench.setData(&document, report);

	expect(workbench.graphView() && workbench.graphView()->nodeCount() > 0, "workbench populates graph view");
	expect(workbench.functionsTree()->topLevelItemCount() >= 5, "outline functions tab populated");
	expect(workbench.callsTree()->topLevelItemCount() == 4, "outline entity calls tab populated");
	expect(workbench.animHooksTree()->topLevelItemCount() == 1, "outline anim hooks tab populated");
	expect(workbench.issuesTree()->topLevelItemCount() >= 1, "outline issues tab populated");
	expect(workbench.sourcePreview()->toPlainText().contains(QStringLiteral("namespace map_q4demo")),
		"live syntax-highlighted source preview loaded");
	if (!QFontDatabase::families().isEmpty()) {
		const QFontInfo previewInfo(workbench.sourcePreview()->font());
		expect(previewInfo.family().compare(QStringLiteral("Agency FB"), Qt::CaseInsensitive) != 0 && previewInfo.fixedPitch(),
			"source preview uses a real fixed-pitch font instead of Agency FB", previewInfo.family());
	}

	// Paint offscreen image of workbench to verify zero crashes or layout glitches.
	QImage img(1200, 620, QImage::Format_ARGB32);
	img.fill(Qt::transparent);
	workbench.render(&img);
	expect(!img.isNull(), "workbench rendered offscreen");

	// Test keyboard navigation & QAccessible interface on LevelScriptGraphView.
	LevelScriptGraphView* gv = workbench.graphView();
	gv->selectIndex(0, true);
	const QString firstSelected = gv->selectedNodeId();
	expect(!firstSelected.isEmpty(), "graph view selects initial node");
	if (QAccessibleInterface* iface = QAccessible::queryAccessibleInterface(gv)) {
		expect(iface->childCount() == gv->nodeCount(), "accessible interface exposes one child per node");
		if (QAccessibleInterface* child = iface->child(0)) {
			expect(!child->text(QAccessible::Name).isEmpty(), "accessible node child has non-empty name");
		}
	}
	QKeyEvent rightKey(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
	QApplication::sendEvent(gv, &rightKey);
	expect(gv->selectedIndex() >= 0, "keyboard arrow navigation maintains valid selection");

	// Test scope/view switches and SVG export through workbench.
	workbench.setScope(LevelScriptGraphScope::FromStart);
	expect(workbench.scope() == LevelScriptGraphScope::FromStart, "workbench switches to Map Start scope");
	workbench.focusEntity(medicId);
	expect(workbench.scope() == LevelScriptGraphScope::Focus && workbench.graph().focusNodeId == QStringLiteral("entity:%1").arg(medicId),
		"workbench focuses entity flow");
	workbench.setViewMode(LevelScriptWorkbench::ViewMode::Outline);
	expect(workbench.viewMode() == LevelScriptWorkbench::ViewMode::Outline, "workbench switches to Outline view");
	const QString svgOut = temp.filePath(QStringLiteral("q4demo.svg"));
	QString svgErr;
	expect(workbench.exportSvgToFile(svgOut, true, &svgErr) && QFileInfo(svgOut).size() > 200,
		"workbench exports standalone SVG file", svgErr);

	if (!ok) {
		return 1;
	}
	std::fprintf(stdout, "level-script-graph-smoke: ok\n");
	return 0;
}
