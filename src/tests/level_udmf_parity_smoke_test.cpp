#include "app/application_shell.h"
#include "app/level_udmf_dialog.h"
#include "app/model_viewport.h"
#include "app/studio_theme.h"
#include "core/doom_preview_geometry.h"
#include "core/level_map.h"
#include "core/level_map_health.h"
#include "core/level_material_paint.h"
#include "core/level_scene.h"
#include "core/level_scene_locks.h"
#include "core/level_udmf.h"
#include "tests/doom_preview_test_helpers.h"
#include "tests/level_udmf_test_helpers.h"
#include "tests/render_test_support.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFont>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

#include <cmath>
#include <iostream>

using namespace slopstudio;
namespace f = slopstudio::tests::udmf;
namespace d = slopstudio::tests::doom;

namespace {

bool ok = true;

bool expect(bool value, const char* message, const QString& detail = {})
{
	if (!value) {
		ok = false;
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << ": " << detail.toStdString();
		}
		std::cerr << '\n';
	}
	return value;
}

bool until(const std::function<bool()>& ready)
{
	QElapsedTimer timer;
	timer.start();
	while (!ready() && timer.elapsed() < 30000) {
		QEventLoop loop;
		QTimer::singleShot(15, &loop, &QEventLoop::quit);
		loop.exec(QEventLoop::ExcludeUserInputEvents);
	}
	return ready();
}

bool settle(ModelViewport& view)
{
	return until([&] {
		QImage target(view.size(), QImage::Format_ARGB32_Premultiplied);
		target.fill(Qt::transparent);
		view.render(&target);
		return view.acceptsSceneInput() && !view.isRendering();
	});
}

bool hasIssueKind(const LevelHealthReport& report, const QString& kindId)
{
	for (const LevelHealthIssue& issue : report.issues) {
		if (issue.kindId == kindId) {
			return true;
		}
	}
	return false;
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath("Fonts").toLocal8Bit());
#endif
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	QApplication::setFont(QFont(QStringLiteral("Segoe UI")));
#endif
	QTemporaryDir temp;
	QString error;
	expect(temp.isValid(), "temp dir valid");
	StudioSettings::setOverrideFilePath(temp.filePath("settings.ini"));
	StudioSettings settings;
	settings.setReducedMotion(true);
	settings.setRestoreSession(false);
	settings.setSelectedEditorProfileId(QStringLiteral("trenchbroom"));
	settings.setLevelViewLayoutPreference(QStringLiteral("four-views"));
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	// 1. Binary Doom Map Health validators & one-undo repair.
	{
		LevelMapCreateRequest create;
		create.game = QStringLiteral("doom");
		create.starterRoom = true;
		LevelMapDocument doom;
		expect(createLevelMap(create, &doom, &error), "create starter Doom map", error);

		// Inject inverted sector height, missing 1-sided middle texture, zero-length linedef,
		// unclosed sector, unused vertex, and unused sector directly into the fixture.
		doom.doomSectors[0].floorHeight = 96;
		doom.doomSectors[0].ceilingHeight = 32;
		doom.doomSidedefs[0].middleTexture = QStringLiteral("-");

		LevelMapDoomSector unusedSector;
		unusedSector.id = static_cast<int>(doom.doomSectors.size());
		unusedSector.floorHeight = 0;
		unusedSector.ceilingHeight = 128;
		unusedSector.floorTexture = QStringLiteral("FLOOR4_8");
		unusedSector.ceilingTexture = QStringLiteral("CEIL3_5");
		doom.doomSectors.push_back(unusedSector);

		LevelMapDoomSector openSector;
		openSector.id = static_cast<int>(doom.doomSectors.size());
		openSector.floorHeight = 0;
		openSector.ceilingHeight = 128;
		openSector.floorTexture = QStringLiteral("FLOOR4_8");
		openSector.ceilingTexture = QStringLiteral("CEIL3_5");
		doom.doomSectors.push_back(openSector);

		const int vBase = static_cast<int>(doom.doomVertices.size());
		doom.doomVertices.push_back({vBase, 512, 0, false});
		doom.doomVertices.push_back({vBase + 1, 640, 0, false});
		doom.doomVertices.push_back({vBase + 2, 768, 768, false}); // unused vertex

		LevelMapDoomSidedef openSide;
		openSide.id = static_cast<int>(doom.doomSidedefs.size());
		openSide.sector = openSector.id;
		openSide.middleTexture = QStringLiteral("STARTAN3");
		doom.doomSidedefs.push_back(openSide);

		LevelMapDoomLinedef openLine;
		openLine.id = static_cast<int>(doom.doomLinedefs.size());
		openLine.startVertex = vBase;
		openLine.endVertex = vBase + 1;
		openLine.frontSidedef = openSide.id;
		doom.doomLinedefs.push_back(openLine);

		LevelMapDoomLinedef zeroLine;
		zeroLine.id = static_cast<int>(doom.doomLinedefs.size());
		zeroLine.startVertex = vBase;
		zeroLine.endVertex = vBase;
		zeroLine.frontSidedef = openSide.id;
		doom.doomLinedefs.push_back(zeroLine);

		const QByteArray beforeBinary = serializeLevelMap(doom).bytes;
		const LevelHealthReport report = analyzeLevelMapHealth(doom);
		expect(hasIssueKind(report, QStringLiteral("unclosed-sector")), "Doom detects unclosed sector");
		expect(hasIssueKind(report, QStringLiteral("inverted-sector-height")), "Doom detects inverted sector height");
		expect(hasIssueKind(report, QStringLiteral("zero-length-linedef")), "Doom detects zero-length linedef");
		expect(hasIssueKind(report, QStringLiteral("missing-wall-texture")), "Doom detects missing wall texture");
		expect(hasIssueKind(report, QStringLiteral("unused-vertex")), "Doom detects unused vertex");
		expect(hasIssueKind(report, QStringLiteral("unused-sector")), "Doom detects unused sector");

		LevelHealthRepairReport repair;
		expect(repairLevelMapHealth(&doom, report.issues, {}, &repair, &error), "Doom Map Health repair succeeds", error);
		expect(repair.repairedSectors == 1 && repair.repairedTextures == 1 && repair.deletedObjects >= 3,
			"Doom Map Health repairs sector height, missing texture, and deletes degenerate/unused objects");
		expect(doom.undoStack.size() == 1, "Doom Map Health repair collapses into one undo step");
		const LevelHealthReport afterReport = analyzeLevelMapHealth(doom);
		expect(!hasIssueKind(afterReport, QStringLiteral("inverted-sector-height"))
				&& !hasIssueKind(afterReport, QStringLiteral("missing-wall-texture"))
				&& !hasIssueKind(afterReport, QStringLiteral("zero-length-linedef"))
				&& !hasIssueKind(afterReport, QStringLiteral("unused-vertex"))
				&& !hasIssueKind(afterReport, QStringLiteral("unused-sector")),
			"Doom fixable issues cleared after repair");
		expect(undoLevelMapEdit(&doom, &error) && serializeLevelMap(doom).bytes == beforeBinary,
			"Single undo reverts entire Doom Map Health repair", error);
	}

	// 2. UDMF Map Health, lossless thing placement, lossless material paint, and slope math/preview.
	const QString udmfPath = temp.filePath("udmf_parity.wad");
	expect(d::write(udmfPath, f::fixture()), "write UDMF WAD fixture");
	LevelMapDocument udmf;
	expect(loadLevelMap({udmfPath, QStringLiteral("MAP01"), {}}, &udmf, &error) && udmf.doomUdmf != nullptr,
		"load UDMF WAD fixture", error);
	const QByteArray initialUdmfText = udmf.doomUdmf->source;

	// 2a. UDMF Map Health detect + lossless repair + single undo.
	{
		LevelMapDocument broken = udmf;
		expect(editLevelMapUdmfProperties(&broken,
				   {{"sector:0", "heightfloor", "160"}, {"sector:0", "heightceiling", "64"}, {"sidedef:0", "texturemiddle", "\"-\""}}, &error),
			"inject UDMF health issues", error);
		const QByteArray brokenText = broken.doomUdmf->source;
		const qsizetype undoBefore = broken.undoStack.size();
		const LevelHealthReport report = analyzeLevelMapHealth(broken);
		expect(hasIssueKind(report, QStringLiteral("inverted-sector-height")) && hasIssueKind(report, QStringLiteral("missing-wall-texture")),
			"UDMF detects inverted sector height and missing wall texture");
		LevelHealthRepairReport repair;
		expect(repairLevelMapHealth(&broken, report.issues, {}, &repair, &error), "UDMF Map Health repair succeeds", error);
		expect(repair.repairedSectors == 1 && repair.repairedTextures == 1 && broken.undoStack.size() == undoBefore + 1,
			"UDMF Map Health repairs height and missing texture in one undo step");
		expect(broken.doomSectors[0].ceilingHeight == 160 && broken.doomSidedefs[0].middleTexture == QStringLiteral("STONE")
				&& broken.doomUdmf->source.contains("// Original generated room")
				&& broken.doomUdmf->source.contains("extension { version = 9007199254740993;"),
			"UDMF repair preserves comments and unknown extension blocks");
		expect(undoLevelMapEdit(&broken, &error) && broken.doomUdmf->source == brokenText,
			"Single undo restores exact UDMF TEXTMAP after repair", error);
	}

	// 2b. Lossless UDMF thing placement with fractional coordinates + round-trip save/reload + undo.
	{
		LevelMapDocument doc = udmf;
		int newThingId = -1;
		expect(addLevelMapDoomThing(&doc, 3004, 48.25, 96.5, 135, &newThingId, &error) && newThingId == 1,
			"addLevelMapDoomThing appends lossless UDMF thing", error);
		expect(doc.doomThings.size() == 2 && doc.doomThings.last().type == 3004
				&& std::abs(doc.doomThings.last().x - 48.25) < 1e-6 && std::abs(doc.doomThings.last().y - 96.5) < 1e-6
				&& doc.doomThings.last().angle == 135
				&& doc.doomUdmf->source.startsWith(initialUdmfText),
			"new UDMF thing preserves fractional coords and every untouched source byte");
		const QString savedUdmf = temp.filePath("udmf_thing_saved.wad");
		expect(saveLevelMapAs(doc, savedUdmf).succeeded(), "save UDMF WAD with new thing");
		LevelMapDocument reloaded;
		expect(loadLevelMap({savedUdmf, QStringLiteral("MAP01"), {}}, &reloaded, &error) && reloaded.doomThings.size() == 2
				&& std::abs(reloaded.doomThings.last().x - 48.25) < 1e-6 && reloaded.doomThings.last().type == 3004,
			"reloaded UDMF WAD keeps added fractional thing", error);
		expect(undoLevelMapEdit(&doc, &error) && doc.doomUdmf->source == initialUdmfText && doc.doomThings.size() == 1,
			"single undo reverts UDMF thing placement", error);
	}

	// 2c. UDMF Material Paint & Sample (including long >8-char texture paths + scene locks).
	{
		LevelMapDocument doc = udmf;
		QString sampled;
		expect(sampleLevelMaterial(doc, {LevelMaterialKind::SectorFloor, 0}, &sampled, &error) && sampled == QStringLiteral("STONE"),
			"sampleLevelMaterial reads UDMF sector floor", error);
		LevelMaterialPaintPlan plan;
		expect(prepareLevelMaterialPaint(doc, {{LevelMaterialKind::SectorFloor, 0}, {LevelMaterialKind::WallMiddle, 0}},
				   QStringLiteral("textures/custom_udmf_wall"), &plan, &error)
				&& commitLevelMaterialPaint(&doc, plan, &error),
			"paint long UDMF material name onto sector floor and wall", error);
		expect(doc.doomSectors[0].floorTexture == QStringLiteral("textures/custom_udmf_wall")
				&& doc.doomSidedefs[0].middleTexture == QStringLiteral("textures/custom_udmf_wall")
				&& doc.doomUdmf->source.contains("user_style = Fancy;"),
			"UDMF material paint updates floor and wall losslessly");
		expect(undoLevelMapEdit(&doc, &error) && doc.doomUdmf->source == initialUdmfText,
			"single undo restores UDMF painted materials", error);

		// Scene lock refuses UDMF paint on locked sector.
		QString lockGroup;
		expect(createLevelSceneNode(&doc, LevelSceneNodeKind::Group, QStringLiteral("Locked"), {}, &lockGroup, &error)
				&& assignLevelSceneObjects(&doc, lockGroup, {QStringLiteral("sector:0")}, &error)
				&& setLevelSceneLocked(&doc, lockGroup, true, &error),
			"setup locked UDMF sector", error);
		LevelMaterialPaintPlan lockedPlan;
		expect(prepareLevelMaterialPaint(doc, {{LevelMaterialKind::SectorFloor, 0}}, QStringLiteral("BLOCKED"), &lockedPlan, &error)
				&& !commitLevelMaterialPaint(&doc, lockedPlan, &error),
			"locked UDMF sector refuses material paint");
	}

	// 2d. UDMF Slope Math round-trip & 3D sloped geometry + flat transform preview.
	{
		for (bool ceiling : {false, true}) {
			const LevelUdmfSlopePlane plane = computeLevelUdmfSlopePlane(30.0, 45.0, 128.0, 128.0, ceiling ? 128.0 : 16.0, ceiling);
			expect(plane.valid && (ceiling ? plane.c < 0.0 : plane.c > 0.0), "UDMF slope plane has valid unit normal orientation");
			double pitch = 0.0, dir = 0.0, pz = 0.0;
			expect(decomposeLevelUdmfSlopePlane(plane.a, plane.b, plane.c, plane.d, 128.0, 128.0, ceiling, &pitch, &dir, &pz)
					&& std::abs(pitch - 30.0) < 1e-6 && std::abs(dir - 45.0) < 1e-6
					&& std::abs(pz - (ceiling ? 128.0 : 16.0)) < 1e-6,
				"UDMF slope plane round-trips pitch, direction, and pivot Z");
		}

		LevelMapDocument sloped = udmf;
		const LevelUdmfSlopePlane floorSlope = computeLevelUdmfSlopePlane(30.0, 0.0, 128.25, 128.25, 16.0, false);
		expect(editLevelMapUdmfProperties(&sloped,
				   {{"sector:0", "floorplane_a", QString::number(floorSlope.a, 'g', 12)},
					   {"sector:0", "floorplane_b", QString::number(floorSlope.b, 'g', 12)},
					   {"sector:0", "floorplane_c", QString::number(floorSlope.c, 'g', 12)},
					   {"sector:0", "floorplane_d", QString::number(floorSlope.d, 'g', 12)},
					   {"sector:0", "xpanningfloor", "16"}, {"sector:0", "xscalefloor", "2"}, {"sector:0", "rotationfloor", "90"}},
				   &error),
			"apply UDMF floor slope and flat transforms", error);
		const DoomPreviewGeometry geom = buildDoomPreviewGeometry(sloped);
		expect(geom.floors == 1 && geom.ceilings == 1 && geom.walls == 4, "sloped UDMF sector builds floor, ceiling, and 4 walls");
		bool sawSlopedFloor = false;
		bool sawSlopedWall = false;
		for (const DoomPreviewPolygon& poly : geom.polygons) {
			if (poly.target.kind == LevelMaterialKind::SectorFloor) {
				double minZ = 1e9, maxZ = -1e9;
				for (const LevelMapVec3& pt : poly.points) {
					const double expectedZ = -(floorSlope.a * pt.x + floorSlope.b * pt.y + floorSlope.d) / floorSlope.c;
					expect(std::abs(pt.z - expectedZ) < 1e-4, "sloped floor vertex matches UDMF plane equation");
					minZ = std::min(minZ, pt.z);
					maxZ = std::max(maxZ, pt.z);
				}
				expect(maxZ - minZ > 100.0 && poly.normal.z > 0.8 && poly.normal.z < 0.9 && poly.normal.x < -0.4,
					"sloped floor spans real height delta with tilted normal");
				sawSlopedFloor = true;
			} else if (poly.target.kind == LevelMaterialKind::WallMiddle) {
				double minZ = 1e9, maxZ = -1e9;
				for (const LevelMapVec3& pt : poly.points) {
					minZ = std::min(minZ, pt.z);
					maxZ = std::max(maxZ, pt.z);
				}
				if (minZ < -20.0) {
					sawSlopedWall = true;
				}
			}
		}
		expect(sawSlopedFloor && sawSlopedWall, "3D preview reconstructs sloped UDMF floor and matching wall endpoints");

		// Triangular vertex-height slope (zfloor on vertex 0).
		QByteArray triText = "namespace = \"zdoom\";\n"
							 "vertex { x = 0; y = 0; zfloor = 64; }\n"
							 "vertex { x = 0; y = 128; }\n"
							 "vertex { x = 128; y = 0; }\n"
							 "linedef { v1 = 0; v2 = 1; sidefront = 0; }\n"
							 "linedef { v1 = 1; v2 = 2; sidefront = 1; }\n"
							 "linedef { v1 = 2; v2 = 0; sidefront = 2; }\n"
							 "sidedef { sector = 0; texturemiddle = \"STONE\"; }\n"
							 "sidedef { sector = 0; texturemiddle = \"STONE\"; }\n"
							 "sidedef { sector = 0; texturemiddle = \"STONE\"; }\n"
							 "sector { heightfloor = 0; heightceiling = 128; texturefloor = \"STONE\"; textureceiling = \"CEIL\"; }\n";
		const QString triPath = temp.filePath("tri_slope.wad");
		expect(d::write(triPath, f::fixture(triText)), "write triangular UDMF slope WAD");
		LevelMapDocument triDoc;
		expect(loadLevelMap({triPath, QStringLiteral("MAP01"), {}}, &triDoc, &error), "load triangular UDMF slope WAD", error);
		const DoomPreviewGeometry triGeom = buildDoomPreviewGeometry(triDoc);
		bool sawTriSlope = false;
		for (const DoomPreviewPolygon& poly : triGeom.polygons) {
			if (poly.target.kind == LevelMaterialKind::SectorFloor) {
				for (const LevelMapVec3& pt : poly.points) {
					if (std::abs(pt.x) < 1e-4 && std::abs(pt.y) < 1e-4 && std::abs(pt.z - 64.0) < 1e-4) {
						sawTriSlope = true;
					}
				}
			}
		}
		expect(sawTriSlope, "3D preview reconstructs triangular UDMF zfloor vertex height slope");
	}

	// 3. LevelUdmfDialog Surface & Slopes tab UI smoke (stage heights, flat alignment, slope, flatten).
	{
		LevelMapDocument doc = udmf;
		LevelUdmfDialog dialog(doc);
		dialog.resize(820, 680);
		dialog.show();
		bool applied = false;
		dialog.setApplyHandler([&](const LevelMapDocument& candidate, QString*) {
			doc = candidate;
			applied = true;
			return true;
		});
		dialog.findChild<QLineEdit*>("udmfObject")->setText(QStringLiteral("sector:0"));
		dialog.findChild<QPushButton*>("udmfLoad")->click();
		auto* tabs = dialog.findChild<QTabWidget*>("udmfTabs");
		expect(tabs && tabs->isTabEnabled(1), "Surface & Slopes tab enabled when sector:0 is loaded");
		if (tabs) {
			tabs->setCurrentIndex(1);
			QApplication::processEvents();
		}
		dialog.findChild<QSpinBox*>("udmfSectorFloorHeight")->setValue(16);
		dialog.findChild<QSpinBox*>("udmfSectorCeilingHeight")->setValue(144);
		dialog.findChild<QSpinBox*>("udmfSectorLightLevel")->setValue(208);
		dialog.findChild<QPushButton*>("udmfStageHeights")->click();
		dialog.findChild<QDoubleSpinBox*>("udmfFlatRotation")->setValue(45.0);
		dialog.findChild<QPushButton*>("udmfStageFlat")->click();
		dialog.findChild<QDoubleSpinBox*>("udmfSlopePitch")->setValue(20.0);
		dialog.findChild<QDoubleSpinBox*>("udmfSlopeDirection")->setValue(90.0);
		dialog.findChild<QPushButton*>("udmfStageSlope")->click();
		for (auto* button : dialog.findChildren<QPushButton*>()) {
			expect(dialog.rect().contains(QRect(button->mapTo(&dialog, QPoint()), button->size())),
				"Surface & Slopes dialog buttons stay inside dialog bounds");
		}
		dialog.findChild<QPushButton*>("udmfApply")->click();
		expect(until([&] { return !dialog.isVisible(); }) && applied, "Surface & Slopes edits apply cleanly");
		expect(doc.doomSectors[0].floorHeight == 16 && doc.doomSectors[0].ceilingHeight == 144 && doc.doomSectors[0].lightLevel == 208
				&& doc.doomUdmf->source.contains("floorplane_a =") && doc.doomUdmf->source.contains("rotationfloor = 45;"),
			"Surface & Slopes tab writes lossless height, flat alignment, and slope keys");

		// Flatten removes the 4 floorplane_* keys cleanly.
		LevelUdmfDialog flattenDlg(doc);
		flattenDlg.resize(820, 680);
		flattenDlg.show();
		applied = false;
		flattenDlg.setApplyHandler([&](const LevelMapDocument& candidate, QString*) {
			doc = candidate;
			applied = true;
			return true;
		});
		flattenDlg.findChild<QLineEdit*>("udmfObject")->setText(QStringLiteral("sector:0"));
		flattenDlg.findChild<QPushButton*>("udmfLoad")->click();
		flattenDlg.findChild<QTabWidget*>("udmfTabs")->setCurrentIndex(1);
		flattenDlg.findChild<QPushButton*>("udmfFlattenSlope")->click();
		flattenDlg.findChild<QPushButton*>("udmfApply")->click();
		expect(until([&] { return !flattenDlg.isVisible(); }) && applied
				&& !doc.doomUdmf->source.contains("floorplane_a"),
			"Flatten button removes floorplane_* keys cleanly");
	}

	// 4. Shell 3D UDMF thing drop + texture drop (if GPU renderer is available).
	if (slopstudio::test_support::exitCodeWithoutRenderer("level-udmf-parity-smoke-gpu") < 0) {
		ApplicationShell shell;
		shell.resize(1600, 1000);
		shell.show();
		shell.openPathFromCommandLine(udmfPath);
		shell.findChild<QAction*>("shell.mode.levels")->trigger();
		auto* camera = shell.findChild<ModelViewport*>("mapPreview3D");
		auto* palette = shell.findChild<QTreeWidget*>("levelMapPalette");
		auto* addThingAction = shell.findChild<QAction*>("map.addThing");
		auto* undoAction = shell.findChild<QAction*>("map.undo");
		expect(until([&] { return shell.levelDocument().doomUdmf != nullptr && camera && camera->acceptsSceneInput() && camera->hasMesh(); }),
			"shell opens UDMF map in 3D camera");
		expect(addThingAction && addThingAction->isEnabled() && palette && palette->topLevelItemCount() >= 2,
			"UDMF map enables Add Thing and populates Things palette");

		const QByteArray shellBefore = shell.levelDocument().doomUdmf->source;
		const QPointF aim(camera->width() * 0.5, camera->height() * 0.5);
		camera->setCameraView({128, 128, 80}, 0, -89);
		expect(settle(*camera), "settle UDMF camera aiming at floor");
		expect(camera->dropPalettePayloadAt(QStringLiteral("thing:3004"), aim), "drop thing onto UDMF floor");
		expect(shell.levelDocument().doomThings.size() == 2 && shell.levelDocument().doomThings.last().type == 3004,
			"3D floor drop adds UDMF thing", shell.statusBar()->currentMessage());
		undoAction->trigger();
		expect(shell.levelDocument().doomUdmf->source == shellBefore, "undo reverts 3D UDMF thing drop");
		expect(settle(*camera), "re-settle UDMF camera");

		expect(camera->dropPalettePayloadAt(QStringLiteral("texture:BIGBRIK1"), aim), "drop texture onto UDMF floor");
		expect(shell.levelDocument().doomSectors[0].floorTexture == QStringLiteral("BIGBRIK1"),
			"3D texture drop paints UDMF floor", shell.statusBar()->currentMessage());
		undoAction->trigger();
		expect(shell.levelDocument().doomUdmf->source == shellBefore, "undo reverts 3D UDMF texture drop");
	}

	return ok ? 0 : 1;
}
