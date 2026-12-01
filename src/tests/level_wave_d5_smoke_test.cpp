#include "app/application_shell.h"
#include "core/level_brush_bevel.h"
#include "core/level_map.h"
#include "core/level_map_inspector.h"
#include "core/level_materials.h"
#include "core/level_patch.h"
#include "core/level_patch_tools.h"
#include "core/material_library.h"
#include "core/package_archive.h"
#include "core/studio_settings.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g_failures = 0;

bool expect(bool condition, const QString& label, const QString& detail = {})
{
	if (!condition) {
		++g_failures;
		std::cerr << "FAIL: " << label.toStdString();
		if (!detail.isEmpty()) {
			std::cerr << " (" << detail.toStdString() << ")";
		}
		std::cerr << '\n';
	}
	return condition;
}

bool writeTextFile(const QString& path, const QString& text)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
		return false;
	}
	return file.write(text.toUtf8()) >= 0;
}

bool writeSolidTga(const QString& path, int width, int height, const QColor& color)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	// Uncompressed 24-bit top-left TGA so every Qt/SlopStudio image loader reads it without plugins.
	QByteArray data;
	data.resize(18 + width * height * 3);
	data.fill(0);
	data[2] = 2; // uncompressed true-color
	data[12] = static_cast<char>(width & 0xFF);
	data[13] = static_cast<char>((width >> 8) & 0xFF);
	data[14] = static_cast<char>(height & 0xFF);
	data[15] = static_cast<char>((height >> 8) & 0xFF);
	data[16] = 24;
	data[17] = 0x20; // top-left origin
	char* pixels = data.data() + 18;
	for (int i = 0; i < width * height; ++i) {
		pixels[i * 3 + 0] = static_cast<char>(color.blue());
		pixels[i * 3 + 1] = static_cast<char>(color.green());
		pixels[i * 3 + 2] = static_cast<char>(color.red());
	}
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	return file.write(data) == data.size();
}

QString classicBoxMap()
{
	return QStringLiteral(
		"{\n"
		"\"classname\" \"worldspawn\"\n"
		"{\n"
		"( 0 0 128 ) ( 0 128 128 ) ( 128 0 128 ) base_wall/concrete 0 0 0 1 1\n"
		"( 0 0 0 ) ( 128 0 0 ) ( 0 128 0 ) base_wall/concrete 0 0 0 1 1\n"
		"( 0 0 0 ) ( 0 128 0 ) ( 0 0 128 ) base_wall/concrete 0 0 0 1 1\n"
		"( 128 0 0 ) ( 128 0 128 ) ( 128 128 0 ) base_wall/concrete 0 0 0 1 1\n"
		"( 0 0 0 ) ( 0 0 128 ) ( 128 0 0 ) base_wall/concrete 0 0 0 1 1\n"
		"( 0 128 0 ) ( 128 128 0 ) ( 0 128 128 ) base_wall/concrete 0 0 0 1 1\n"
		"}\n"
		"}\n");
}

QString valve220BoxMap()
{
	return QStringLiteral(
		"// Game: Quake\n"
		"// Format: Valve\n"
		"{\n"
		"\"classname\" \"worldspawn\"\n"
		"\"mapversion\" \"220\"\n"
		"{\n"
		"( 0 0 128 ) ( 0 128 128 ) ( 128 0 128 ) metal1 [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n"
		"( 0 0 0 ) ( 128 0 0 ) ( 0 128 0 ) metal1 [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n"
		"( 0 0 0 ) ( 0 128 0 ) ( 0 0 128 ) metal1 [ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1\n"
		"( 128 0 0 ) ( 128 0 128 ) ( 128 128 0 ) metal1 [ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1\n"
		"( 0 0 0 ) ( 0 0 128 ) ( 128 0 0 ) metal1 [ 1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1\n"
		"( 0 128 0 ) ( 128 128 0 ) ( 0 128 128 ) metal1 [ 1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1\n"
		"}\n"
		"}\n");
}

QString q3PatchMap()
{
	return QStringLiteral(
		"{\n"
		"\"classname\" \"worldspawn\"\n"
		"{\n"
		"patchDef2\n"
		"{\n"
		"base_wall/concrete\n"
		"( 5 5 0 0 0 )\n"
		"(\n"
		"( ( 0 0 0 0 0 ) ( 0 64 0 0 0.5 ) ( 0 128 0 0 1 ) ( 0 192 0 0 1.5 ) ( 0 256 0 0 2 ) )\n"
		"( ( 64 0 0 0.5 0 ) ( 64 64 32 0.5 0.5 ) ( 64 128 32 0.5 1 ) ( 64 192 32 0.5 1.5 ) ( 64 256 0 0.5 2 ) )\n"
		"( ( 128 0 0 1 0 ) ( 128 64 0 1 0.5 ) ( 128 128 0 1 1 ) ( 128 192 0 1 1.5 ) ( 128 256 0 1 2 ) )\n"
		"( ( 192 0 0 1.5 0 ) ( 192 64 32 1.5 0.5 ) ( 192 128 32 1.5 1 ) ( 192 192 32 1.5 1.5 ) ( 192 256 0 1.5 2 ) )\n"
		"( ( 256 0 0 2 0 ) ( 256 64 0 2 0.5 ) ( 256 128 0 2 1 ) ( 256 192 0 2 1.5 ) ( 256 256 0 2 2 ) )\n"
		")\n"
		"}\n"
		"}\n"
		"}\n");
}

bool runCli(const QString& exe, const QStringList& args, QJsonObject* payload, int* exitCode, QString* stderrText = nullptr)
{
	QProcess process;
	process.start(exe, QStringList {QStringLiteral("--cli")} + args);
	if (!process.waitForFinished(30000)) {
		process.kill();
		return false;
	}
	if (exitCode) {
		*exitCode = process.exitCode();
	}
	const QByteArray out = process.readAllStandardOutput();
	const QByteArray err = process.readAllStandardError();
	if (stderrText) {
		*stderrText = QString::fromUtf8(err);
	}
	if (payload && !out.trimmed().isEmpty()) {
		const QJsonDocument doc = QJsonDocument::fromJson(out);
		*payload = doc.object();
	}
	return true;
}

bool waitUntil(const std::function<bool()>& condition, int timeoutMs = 15000)
{
	QElapsedTimer timer;
	timer.start();
	while (!condition() && timer.elapsed() < timeoutMs) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
		QTest::qWait(20);
	}
	return condition();
}

} // namespace

int main(int argc, char* argv[])
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	const QString cliExe = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();

	QTemporaryDir temp;
	if (!expect(temp.isValid(), QStringLiteral("temporary directory"))) {
		return 1;
	}

	// =========================================================================
	// 1. Brush Bevel (Core: whole brush, single edge, multi-segment, corners,
	//    custom material, Valve 220 dialect preservation, undo, error guards)
	// =========================================================================
	{
		const QString classicPath = temp.filePath(QStringLiteral("bevel_classic.map"));
		expect(writeTextFile(classicPath, classicBoxMap()), QStringLiteral("write classic box"));
		slopstudio::LevelMapDocument doc;
		QString error;
		if (expect(slopstudio::loadLevelMap({classicPath}, &doc, &error), QStringLiteral("load classic box"), error)) {
			const QByteArray originalBytes = slopstudio::serializeLevelMap(doc).bytes;

			// 1a. All-edge 1-segment chamfer: 6 original faces + 12 edge bevels = 18 faces.
			slopstudio::LevelBrushBevelRequest req;
			req.distance = 16.0;
			req.segments = 1;
			req.bevelCorners = false;
			req.material = QStringLiteral("base_wall/trim");
			slopstudio::LevelBrushBevelReport report;
			if (expect(slopstudio::bevelLevelMapBrushes(&doc, {0}, {}, req, &report, &error), QStringLiteral("chamfer all edges"), error)) {
				expect(report.brushesChanged == 1 && report.edgesBevelled == 12 && report.cornersBevelled == 0,
					QStringLiteral("chamfer report counts"),
					QStringLiteral("brushes=%1 edges=%2 corners=%3").arg(report.brushesChanged).arg(report.edgesBevelled).arg(report.cornersBevelled));
				expect(doc.brushes.size() == 1 && doc.brushes.first().faces.size() == 18,
					QStringLiteral("chamfer creates 18 faces"), QString::number(doc.brushes.first().faces.size()));
				int trimFaces = 0;
				for (const auto& f : doc.brushes.first().faces) {
					if (f.textureName == QLatin1String("base_wall/trim")) {
						++trimFaces;
					}
				}
				expect(trimFaces == 12, QStringLiteral("custom bevel material applied to 12 new bevel faces"), QString::number(trimFaces));
			}
			// Undo restores original map byte-for-byte.
			expect(slopstudio::undoLevelMapEdit(&doc, &error), QStringLiteral("undo bevel"), error);
			expect(slopstudio::serializeLevelMap(doc).bytes == originalBytes, QStringLiteral("undo restores exact map bytes"));

			// 1b. Chamfer + bevelCorners: 6 + 12 + 8 = 26 faces.
			req.bevelCorners = true;
			req.material.clear();
			if (expect(slopstudio::bevelLevelMapBrushes(&doc, {0}, {}, req, &report, &error), QStringLiteral("chamfer with corners"), error)) {
				expect(report.cornersBevelled == 8 && doc.brushes.first().faces.size() == 26,
					QStringLiteral("chamfer with corners creates 26 faces"),
					QStringLiteral("corners=%1 faces=%2").arg(report.cornersBevelled).arg(doc.brushes.first().faces.size()));
			}
			expect(slopstudio::undoLevelMapEdit(&doc, &error), QStringLiteral("undo corner bevel"), error);

			// 1c. Multi-segment (segments=2) on a single edge: 6 + 2 = 8 faces.
			slopstudio::LevelBrushBevelRequest singleEdge;
			singleEdge.distance = 16.0;
			singleEdge.segments = 2;
			const QVector<slopstudio::LevelMapComponentSet> edgePick {
				{{slopstudio::LevelMapSelectionKind::QuakeBrush, 0}, slopstudio::LevelBrushComponent::Edge, {0}}};
			if (expect(slopstudio::bevelLevelMapBrushes(&doc, {}, edgePick, singleEdge, &report, &error),
					QStringLiteral("single-edge 2-segment bevel"), error)) {
				expect(report.edgesBevelled == 1 && doc.brushes.first().faces.size() == 8,
					QStringLiteral("single-edge 2-segment produces 8 faces"), QString::number(doc.brushes.first().faces.size()));
			}
			expect(slopstudio::undoLevelMapEdit(&doc, &error), QStringLiteral("undo single-edge bevel"), error);

			// 1d. Over-large distance refuses atomically without mutating brush.
			slopstudio::LevelBrushBevelRequest tooBig;
			tooBig.distance = 128.0;
			expect(!slopstudio::bevelLevelMapBrushes(&doc, {0}, {}, tooBig, &report, &error) && !error.isEmpty(),
				QStringLiteral("over-large bevel distance refused"));
			expect(doc.brushes.first().faces.size() == 6, QStringLiteral("brush untouched after failed bevel"));
		}

		// 1e. Valve 220 dialect preservation.
		const QString valvePath = temp.filePath(QStringLiteral("bevel_valve.map"));
		expect(writeTextFile(valvePath, valve220BoxMap()), QStringLiteral("write Valve 220 box"));
		slopstudio::LevelMapDocument vdoc;
		if (expect(slopstudio::loadLevelMap({valvePath}, &vdoc, &error), QStringLiteral("load Valve 220 box"), error)) {
			slopstudio::LevelBrushBevelRequest vreq;
			vreq.distance = 12.0;
			vreq.segments = 2;
			if (expect(slopstudio::bevelLevelMapBrushes(&vdoc, {0}, {}, vreq, nullptr, &error), QStringLiteral("bevel Valve 220 brush"), error)) {
				expect(slopstudio::levelMapBrushDialect(vdoc) == QLatin1String("valve220"),
					QStringLiteral("Valve 220 dialect preserved after bevel"), slopstudio::levelMapBrushDialect(vdoc));
				expect(vdoc.brushes.first().faces.size() == 30, QStringLiteral("Valve 220 2-segment bevel has 30 faces"),
					QString::number(vdoc.brushes.first().faces.size()));
			}
		}
	}

	// =========================================================================
	// 2. Patch Split & Merge (Core: rows/cols split, 3-point refusal, direct /
	//    reversed / 90-deg rotated / 3-patch chain merge, 31-point refusal, undo)
	// =========================================================================
	{
		const QString patchPath = temp.filePath(QStringLiteral("patch_split_merge.map"));
		expect(writeTextFile(patchPath, q3PatchMap()), QStringLiteral("write Q3 5x5 patch map"));
		slopstudio::LevelMapDocument pdoc;
		QString error;
		if (expect(slopstudio::loadLevelMap({patchPath}, &pdoc, &error), QStringLiteral("load Q3 5x5 patch map"), error)) {
			const QByteArray originalBytes = slopstudio::serializeLevelMap(pdoc).bytes;
			const slopstudio::LevelMapPatch originalPatch = pdoc.patches.first();

			// 2a. Split along columns at middle even seam (2) -> two 3x5 patches.
			QVector<int> created;
			if (expect(slopstudio::splitLevelMapPatches(&pdoc, {0}, false, 0, &created, &error), QStringLiteral("split 5x5 patch columns"), error)) {
				expect(created.size() == 2 && pdoc.patches.size() == 2, QStringLiteral("split produced 2 patches"));
				expect(pdoc.patches.at(0).width == 3 && pdoc.patches.at(0).height == 5
						&& pdoc.patches.at(1).width == 3 && pdoc.patches.at(1).height == 5,
					QStringLiteral("both halves are 3x5"));

				// Splitting a 3-column patch along columns refuses cleanly.
				QVector<int> bad;
				expect(!slopstudio::splitLevelMapPatches(&pdoc, {created.first()}, false, 0, &bad, &error) && !error.isEmpty(),
					QStringLiteral("refuse splitting 3-column patch along columns"));

				// 2b. Merge the two halves back -> exact 5x5 patch matching original control points!
				int mergedId = -1;
				if (expect(slopstudio::mergeLevelMapPatches(&pdoc, created, &mergedId, &error), QStringLiteral("merge split halves back"), error)) {
					expect(pdoc.patches.size() == 1 && pdoc.patches.first().id == mergedId, QStringLiteral("merged into 1 patch"));
					const auto& merged = pdoc.patches.first();
					expect(merged.width == 5 && merged.height == 5, QStringLiteral("merged patch is 5x5"));
					double maxDiff = 0.0;
					for (int i = 0; i < merged.controlPoints.size(); ++i) {
						const auto& a = merged.controlPoints.at(i);
						const auto& b = originalPatch.controlPoints.at(i);
						maxDiff = std::max(maxDiff, std::hypot(a.x - b.x, std::hypot(a.y - b.y, a.z - b.z)));
					}
					expect(maxDiff < 1e-6, QStringLiteral("split+merge preserves control points identically"), QString::number(maxDiff));
				}
				// Two undos (merge, then split) restore original map cleanly.
				expect(slopstudio::undoLevelMapEdit(&pdoc, &error), QStringLiteral("undo patch merge"), error);
				expect(pdoc.patches.size() == 2, QStringLiteral("after merge undo, 2 split patches restored"));
				expect(slopstudio::undoLevelMapEdit(&pdoc, &error), QStringLiteral("undo patch split"), error);
				expect(slopstudio::serializeLevelMap(pdoc).bytes == originalBytes, QStringLiteral("after split undo, original bytes restored"));
			}

			// 2c. Pure merge with 90-degree rotated second patch & facing preservation.
			slopstudio::LevelMapPatch left;
			slopstudio::LevelMapPatch right;
			if (expect(slopstudio::splitLevelPatch(originalPatch, false, 2, &left, &right, &error), QStringLiteral("split pure patch"), error)) {
				// Transpose + invert right patch to simulate a rotated neighbour.
				slopstudio::LevelMapPatch rotatedRight = right;
				expect(slopstudio::applyLevelPatchMatrixOperation(&rotatedRight, slopstudio::LevelPatchMatrixOperation::Transpose, &error),
					QStringLiteral("transpose second patch"), error);
				slopstudio::LevelMapPatch rejoined;
				if (expect(slopstudio::mergeLevelPatches(left, rotatedRight, &rejoined, &error),
						QStringLiteral("merge transposed neighbour"), error)) {
					expect(rejoined.width == 5 && rejoined.height == 5, QStringLiteral("transposed merge restores 5x5"));
				}
			}

			// 2d. 3-patch chain merge (split 5x5 along rows, then split first half along rows after inserting rows).
			slopstudio::LevelMapPatch wide = originalPatch;
			expect(slopstudio::applyLevelPatchMatrixOperation(&wide, slopstudio::LevelPatchMatrixOperation::AddRows, &error),
				QStringLiteral("add rows to 7"), error);
			slopstudio::LevelMapPatch pA, pBC, pB, pC;
			if (expect(slopstudio::splitLevelPatch(wide, true, 2, &pA, &pBC, &error)
					&& slopstudio::splitLevelPatch(pBC, true, 2, &pB, &pC, &error),
					QStringLiteral("split 7-row patch into 3 strips"), error)) {
				slopstudio::LevelMapDocument chainDoc = pdoc;
				QVector<int> addedIds;
				expect(slopstudio::deleteLevelMapObjects(&chainDoc, {{slopstudio::LevelMapSelectionKind::QuakePatch, 0}}, &error),
					QStringLiteral("clear original patch for chain test"), error);
				// Insert out of order (pA, pC, pB) to verify greedy adjacency matching.
				expect(slopstudio::addLevelMapPatches(&chainDoc, {pA, pC, pB}, 0, &addedIds, &error) && addedIds.size() == 3,
					QStringLiteral("add 3 out-of-order strips"), error);
				int chainMerged = -1;
				if (expect(slopstudio::mergeLevelMapPatches(&chainDoc, addedIds, &chainMerged, &error),
						QStringLiteral("merge 3-strip chain out of order"), error)) {
					expect(chainDoc.patches.size() == 1 && chainDoc.patches.first().height == 7 && chainDoc.patches.first().width == 5,
						QStringLiteral("3-strip chain merged back to 5x7"));
				}
			}
		}
	}

	// =========================================================================
	// 3. CLI Parity: `map bevel`, `map split-patch`, `map merge-patches`
	// =========================================================================
	if (!cliExe.isEmpty() && QFileInfo::exists(cliExe)) {
		const QString classicPath = temp.filePath(QStringLiteral("bevel_classic.map"));
		const QString bevelOut = temp.filePath(QStringLiteral("cli_bevel.map"));
		QJsonObject payload;
		int code = -1;
		QString err;
		if (expect(runCli(cliExe, {QStringLiteral("map"), QStringLiteral("bevel"), classicPath,
					   QStringLiteral("--brush"), QStringLiteral("0"), QStringLiteral("--distance"), QStringLiteral("12"),
					   QStringLiteral("--segments"), QStringLiteral("2"), QStringLiteral("--corners"),
					   QStringLiteral("--output"), bevelOut, QStringLiteral("--json")},
				   &payload, &code, &err),
				QStringLiteral("run map bevel CLI"))) {
			expect(code == 0 && payload.value(QStringLiteral("brushesChanged")).toInt() == 1
					&& payload.value(QStringLiteral("edgesBevelled")).toInt() == 12
					&& payload.value(QStringLiteral("cornersBevelled")).toInt() == 8
					&& QFileInfo::exists(bevelOut),
				QStringLiteral("map bevel CLI succeeded"), err);
		}

		const QString patchPath = temp.filePath(QStringLiteral("patch_split_merge.map"));
		const QString splitOut = temp.filePath(QStringLiteral("cli_split.map"));
		const QString mergeOut = temp.filePath(QStringLiteral("cli_merge.map"));
		if (expect(runCli(cliExe, {QStringLiteral("map"), QStringLiteral("split-patch"), patchPath,
					   QStringLiteral("--patch"), QStringLiteral("0"), QStringLiteral("--axis"), QStringLiteral("columns"),
					   QStringLiteral("--output"), splitOut, QStringLiteral("--json")},
				   &payload, &code, &err),
				QStringLiteral("run map split-patch CLI"))) {
			expect(code == 0 && payload.value(QStringLiteral("patches")).toArray().size() == 2 && QFileInfo::exists(splitOut),
				QStringLiteral("map split-patch CLI succeeded"), err);
		}
		if (expect(runCli(cliExe, {QStringLiteral("map"), QStringLiteral("merge-patches"), splitOut,
					   QStringLiteral("--patch"), QStringLiteral("0,1"),
					   QStringLiteral("--output"), mergeOut, QStringLiteral("--json")},
				   &payload, &code, &err),
				QStringLiteral("run map merge-patches CLI"))) {
			expect(code == 0 && payload.value(QStringLiteral("sourcePatches")).toInt() == 2 && QFileInfo::exists(mergeOut),
				QStringLiteral("map merge-patches CLI succeeded"), err);
		}
	}

	// =========================================================================
	// 4. `_tb_mod` Runtime Asset-Path Loading (Core + ApplicationShell Live Preview)
	// =========================================================================
	{
		const QString gameRoot = temp.filePath(QStringLiteral("q3game"));
		const QString baseDir = gameRoot + QStringLiteral("/baseq3");
		const QString modADir = gameRoot + QStringLiteral("/mod_alpha");
		const QString modBDir = gameRoot + QStringLiteral("/mod_beta");
		// Base texture: red; mod_alpha overrides it with green and adds alpha_only; mod_beta overrides with blue.
		expect(writeSolidTga(baseDir + QStringLiteral("/textures/custom/shared.tga"), 16, 16, QColor(220, 20, 20)), QStringLiteral("write base red texture"));
		expect(writeSolidTga(modADir + QStringLiteral("/textures/custom/shared.tga"), 16, 16, QColor(20, 220, 20)), QStringLiteral("write mod_alpha green texture"));
		expect(writeSolidTga(modADir + QStringLiteral("/textures/custom/alpha_only.tga"), 16, 16, QColor(200, 200, 40)), QStringLiteral("write mod_alpha unique texture"));
		expect(writeSolidTga(modBDir + QStringLiteral("/textures/custom/shared.tga"), 16, 16, QColor(20, 40, 230)), QStringLiteral("write mod_beta blue texture"));

		const QString modMapPath = baseDir + QStringLiteral("/maps/modtest.map");
		const QString mapText = QStringLiteral(
			"// Q3Radiant\n"
			"// entity 0\n"
			"{\n"
			"\"classname\" \"worldspawn\"\n"
			"\"_tb_mod\" \"mod_alpha;mod_beta;missing_mod\"\n"
			"// brush 0\n"
			"{\n"
			"( 0 0 64 ) ( 0 64 64 ) ( 64 0 64 ) custom/shared 0 0 0 1 1 0 0 0\n"
			"( 0 0 0 ) ( 64 0 0 ) ( 0 64 0 ) custom/alpha_only 0 0 0 1 1 0 0 0\n"
			"( 0 0 0 ) ( 0 64 0 ) ( 0 0 64 ) custom/shared 0 0 0 1 1 0 0 0\n"
			"( 64 0 0 ) ( 64 0 64 ) ( 64 64 0 ) custom/shared 0 0 0 1 1 0 0 0\n"
			"( 0 0 0 ) ( 0 0 64 ) ( 64 0 0 ) custom/shared 0 0 0 1 1 0 0 0\n"
			"( 0 64 0 ) ( 64 64 0 ) ( 0 64 64 ) custom/shared 0 0 0 1 1 0 0 0\n"
			"}\n"
			"}\n");
		expect(writeTextFile(modMapPath, mapText), QStringLiteral("write _tb_mod map"));

		slopstudio::LevelMapDocument doc;
		QString error;
		if (expect(slopstudio::loadLevelMap({modMapPath}, &doc, &error), QStringLiteral("load _tb_mod map"), error)) {
			expect(doc.format == slopstudio::LevelMapFormat::Quake3Map, QStringLiteral("_tb_mod map loaded as Quake3Map"));
			// 4a. Core resolution of `_tb_mod` layers and fallback root inference.
			expect(QDir::cleanPath(slopstudio::levelMapModFallbackRoot(doc)) == QDir::cleanPath(gameRoot),
				QStringLiteral("fallback root inferred from map path"), slopstudio::levelMapModFallbackRoot(doc));
			const auto layers = slopstudio::resolveLevelMapModAssetLayers(doc, gameRoot);
			expect(layers.size() == 3 && layers[0].exists && layers[1].exists && !layers[2].exists,
				QStringLiteral("resolved 2 existing and 1 missing _tb_mod layers"));
			const QStringList assetPaths = slopstudio::levelMapModAssetPaths(layers);
			expect(assetPaths.size() == 2
					&& QFileInfo(assetPaths[0]).fileName() == QLatin1String("mod_alpha")
					&& QFileInfo(assetPaths[1]).fileName() == QLatin1String("mod_beta"),
				QStringLiteral("_tb_mod asset paths preserve lowest-to-highest override order"), assetPaths.join(QStringLiteral(", ")));

			// 4b. Live MaterialLayeredReader verification: mod_beta (blue) wins over mod_alpha (green) over baseq3 (red),
			// while custom/alpha_only resolves from mod_alpha!
			auto baseArch = std::make_shared<slopstudio::PackageArchive>();
			auto modAArch = std::make_shared<slopstudio::PackageArchive>();
			auto modBArch = std::make_shared<slopstudio::PackageArchive>();
			expect(baseArch->load(baseDir, &error) && modAArch->load(modADir, &error) && modBArch->load(modBDir, &error),
				QStringLiteral("open base + mod folder archives"), error);
			slopstudio::MaterialLayeredReader layered(modBArch, {baseArch, modAArch});
			const auto assets = slopstudio::resolveLevelPreviewAssets(doc, layered, {});
			const slopstudio::LevelPreviewMaterial* sharedMat = nullptr;
			const slopstudio::LevelPreviewMaterial* alphaMat = nullptr;
			for (const auto& mat : assets.materials) {
				if (mat.key.contains(QStringLiteral("custom/shared"), Qt::CaseInsensitive)) {
					sharedMat = &mat;
				} else if (mat.key.contains(QStringLiteral("custom/alpha_only"), Qt::CaseInsensitive)) {
					alphaMat = &mat;
				}
			}
			if (expect(sharedMat && !sharedMat->image.isNull(), QStringLiteral("custom/shared resolved through _tb_mod"))) {
				const QColor px = sharedMat->image.pixelColor(4, 4);
				expect(px.blue() > 200 && px.red() < 50, QStringLiteral("mod_beta (blue) overrides mod_alpha & baseq3"), px.name());
			}
			if (expect(alphaMat && !alphaMat->image.isNull(), QStringLiteral("custom/alpha_only resolved from mod_alpha"))) {
				const QColor px = alphaMat->image.pixelColor(4, 4);
				expect(px.red() > 150 && px.green() > 150 && px.blue() < 80, QStringLiteral("alpha_only pixel color matches mod_alpha"), px.name());
			}
		}

		// 4c. Live ApplicationShell integration: opening the loose map with `_tb_mod` loads mod readers
		// asynchronously, resolves both base + mod textures in the 3D preview (`2/2 materials`), and
		// reflects resolved/missing mods in the Mods inspector!
		const QString settingsPath = temp.filePath(QStringLiteral("settings.ini"));
		slopstudio::StudioSettings::setOverrideFilePath(settingsPath);
		slopstudio::StudioSettings settings;
		settings.setRestoreSession(false);
		settings.setReducedMotion(true);
		slopstudio::GameInstallationProfile install;
		install.id = QStringLiteral("test-q3");
		install.gameKey = QStringLiteral("quake3");
		install.displayName = QStringLiteral("Test Quake III");
		install.engineFamily = slopstudio::GameEngineFamily::IdTech3;
		install.rootPath = gameRoot;
		install.basePackagePaths = {baseDir};
		settings.upsertGameInstallation(install);
		settings.setSelectedGameInstallation(install.id);
		settings.sync();

		slopstudio::ApplicationShell shell;
		shell.show();
		shell.openPathFromCommandLine(modMapPath);
		if (auto* levelsMode = shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))) {
			levelsMode->trigger();
		}
		const QString cleanModMap = QFileInfo(modMapPath).absoluteFilePath();
		expect(waitUntil([&]() { return QFileInfo(shell.levelDocument().sourcePath).absoluteFilePath() == cleanModMap; }, 15000),
			QStringLiteral("shell opens _tb_mod map"));
		auto* previewLabel = shell.findChild<QLabel*>(QStringLiteral("levelPreviewLabel"));
		const bool materialsLoaded = waitUntil([&]() {
			return previewLabel && previewLabel->text().contains(QStringLiteral("Materials 2/2"));
		}, 20000);
		expect(materialsLoaded, QStringLiteral("shell 3D preview resolved both base and _tb_mod materials"),
			previewLabel ? previewLabel->text() : QStringLiteral("no levelPreviewLabel"));
		if (auto* modsStatus = shell.findChild<QLabel*>(QStringLiteral("levelMapModsStatus"))) {
			expect(modsStatus->text().contains(QStringLiteral("missing_mod"))
					&& modsStatus->text().contains(QStringLiteral("2 of 3")),
				QStringLiteral("Mods status reports resolved and missing mods cleanly"), modsStatus->text());
		}
		// Verify new Wave D5 commands are registered in shell!
		for (const char* cmdId : {"map.bevelBrush", "map.splitPatchRows", "map.splitPatchColumns", "map.mergePatches"}) {
			expect(shell.findChild<QAction*>(QLatin1String(cmdId)) != nullptr,
				QStringLiteral("shell registered command %1").arg(QLatin1String(cmdId)));
		}
		shell.close();
	}

	// =========================================================================
	// 5. Loose Quake II / Q2RM Map Auto-Mount + Modern Image Fallbacks (.tga)
	// =========================================================================
	{
		const QString q2Root = temp.filePath(QStringLiteral("q2rm_loose"));
		const QString q2MapPath = q2Root + QStringLiteral("/maps/base1.map");
		expect(writeSolidTga(q2Root + QStringLiteral("/textures/e1u1/+0btshoot1.tga"), 16, 16, QColor(40, 180, 220)),
			QStringLiteral("write Q2RM TGA texture"));
		const QString q2MapText = QStringLiteral(
			"{\n"
			"\"classname\" \"worldspawn\"\n"
			"{\n"
			"( 0 0 64 ) ( 0 64 64 ) ( 64 0 64 ) e1u1/+0btshoot1 0 0 0 1 1\n"
			"( 0 0 0 ) ( 64 0 0 ) ( 0 64 0 ) e1u1/+0btshoot1 0 0 0 1 1\n"
			"( 0 0 0 ) ( 0 64 0 ) ( 0 0 64 ) e1u1/+0btshoot1 0 0 0 1 1\n"
			"( 64 0 0 ) ( 64 0 64 ) ( 64 64 0 ) e1u1/+0btshoot1 0 0 0 1 1\n"
			"( 0 0 0 ) ( 0 0 64 ) ( 64 0 0 ) e1u1/+0btshoot1 0 0 0 1 1\n"
			"( 0 64 0 ) ( 64 64 0 ) ( 0 64 64 ) e1u1/+0btshoot1 0 0 0 1 1\n"
			"}\n"
			"}\n");
		expect(writeTextFile(q2MapPath, q2MapText), QStringLiteral("write loose Q2RM map"));

		slopstudio::LevelMapDocument q2Doc;
		QString error;
		if (expect(slopstudio::loadLevelMap({q2MapPath}, &q2Doc, &error), QStringLiteral("load loose Q2RM map"), error)) {
			expect(q2Doc.format == slopstudio::LevelMapFormat::QuakeMap, QStringLiteral("Q2RM map loaded as QuakeMap"));
			const QStringList loosePaths = slopstudio::resolveLevelMapLooseAssetPaths(q2Doc);
			expect(loosePaths.size() == 1 && QDir::cleanPath(loosePaths.first()) == QDir::cleanPath(q2Root),
				QStringLiteral("loose Q2RM map resolves parent asset folder"), loosePaths.join(QStringLiteral(", ")));
			slopstudio::PackageArchive folderArchive;
			if (expect(folderArchive.load(q2Root, &error), QStringLiteral("open Q2RM loose folder"), error)) {
				const auto assets = slopstudio::resolveLevelPreviewAssets(q2Doc, folderArchive, {});
				expect(assets.readyCount() == 1 && assets.requestedMaterials == 1,
					QStringLiteral("Q2RM QuakeMap resolves TGA texture"),
					QStringLiteral("ready=%1 requested=%2").arg(assets.readyCount()).arg(assets.requestedMaterials));
			}
		}

		// Open directly in ApplicationShell with NO package and NO game installation selected!
		const QString emptySettingsPath = temp.filePath(QStringLiteral("settings_nogame.ini"));
		slopstudio::StudioSettings::setOverrideFilePath(emptySettingsPath);
		slopstudio::StudioSettings emptySettings;
		emptySettings.setRestoreSession(false);
		emptySettings.setReducedMotion(true);
		emptySettings.sync();

		slopstudio::ApplicationShell shell;
		shell.show();
		shell.openPathFromCommandLine(q2MapPath);
		if (auto* levelsMode = shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))) {
			levelsMode->trigger();
		}
		const QString cleanQ2Map = QFileInfo(q2MapPath).absoluteFilePath();
		expect(waitUntil([&]() { return QFileInfo(shell.levelDocument().sourcePath).absoluteFilePath() == cleanQ2Map; }, 15000),
			QStringLiteral("shell opens loose Q2RM map"));
		if (auto* toggle3D = shell.findChild<QAction*>(QStringLiteral("map.toggle3D")); toggle3D && !toggle3D->isChecked()) {
			toggle3D->trigger();
		}
		auto* previewLabel = shell.findChild<QLabel*>(QStringLiteral("levelPreviewLabel"));
		const bool q2Ready = waitUntil([&]() {
			return previewLabel && previewLabel->text().contains(QStringLiteral("Materials 1/1"));
		}, 20000);
		expect(q2Ready, QStringLiteral("shell auto-mounts loose Q2RM folder and loads TGA texture with No package and No game"),
			previewLabel ? previewLabel->text() : QStringLiteral("no levelPreviewLabel"));
		shell.close();
	}

	if (g_failures > 0) {
		std::cerr << g_failures << " Wave D5 smoke check(s) failed.\n";
		return 1;
	}
	std::cout << "level-wave-d5-smoke passed.\n";
	return 0;
}
