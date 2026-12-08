#include "core/fx_graph.h"
#include "core/fx_library.h"
#include "core/fx_model.h"
#include "core/fx_render.h"
#include "core/fx_script.h"
#include "core/fx_sim.h"
#include "core/material_library.h"
#include "core/package_archive.h"
#include "tests/render_test_support.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << "FAIL: " << message << '\n';
		return false;
	}
	return true;
}

bool writeFile(const QString& path, const QString& text)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly)) {
		return false;
	}
	f.write(text.toUtf8());
	return true;
}

} // namespace

int main(int argc, char** argv)
{
	QGuiApplication app(argc, argv);
	bool ok = true;

	// 1. Parse, validate, serialize and round-trip every built-in template across all 6 FX systems.
	const auto templates = slopstudio::fxTemplates();
	ok &= expect(templates.size() >= 6, "Expected at least 6 built-in FX templates across idTech 3 and 4 systems.");

	for (const slopstudio::FxTemplate& tpl : templates) {
		const QString syntheticPath = QStringLiteral("%1/%2.%3")
										  .arg(slopstudio::fxSystemDefaultFolder(tpl.system), tpl.id,
											  slopstudio::fxSystemDefaultExtension(tpl.system));
		const slopstudio::FxSystem detected = slopstudio::detectFxSystem(tpl.scriptText, syntheticPath);
		ok &= expect(detected == tpl.system, "detectFxSystem should identify every template system accurately.");

		const slopstudio::FxDocument doc = slopstudio::parseFxScript(tpl.scriptText, syntheticPath);
		ok &= expect(doc.system == tpl.system, "parseFxScript should keep detected FX system.");
		ok &= expect(!doc.effects.isEmpty(), "Template should parse at least one FxDefinition.");
		if (doc.effects.isEmpty()) {
			continue;
		}
		const slopstudio::FxDefinition& def = doc.effects.first();
		ok &= expect(def.isValid(), "Parsed template FxDefinition must be valid.");
		ok &= expect(!def.stages.isEmpty(), "Parsed template must contain stages.");
		ok &= expect(def.errorCount() == 0, "Built-in template should have zero validation errors.");

		// Round-trip serialization in the same system.
		const QString serialized = slopstudio::serializeFxDefinition(def, tpl.system);
		const slopstudio::FxDocument reparsed = slopstudio::parseFxScript(serialized, syntheticPath, tpl.system);
		ok &= expect(!reparsed.effects.isEmpty(), "Serialized FX script should re-parse cleanly.");
		if (!reparsed.effects.isEmpty()) {
			ok &= expect(reparsed.effects.first().stages.size() == def.stages.size(),
				"Round-trip serialization should preserve stage count.");
		}

		// Deterministic 3D simulation check (identical across repeated calls at same t).
		slopstudio::FxSimulationOptions simOpts;
		simOpts.time = std::min(0.25, def.estimatedCycleSeconds() * 0.3);
		simOpts.seed = 42;
		const slopstudio::FxFrameState frameA = slopstudio::simulateFxFrame(def, simOpts);
		const slopstudio::FxFrameState frameB = slopstudio::simulateFxFrame(def, simOpts);
		ok &= expect(frameA.activeStageCount > 0, "Simulation at active time should activate stages.");
		ok &= expect(frameA.billboards.size() == frameB.billboards.size() && frameA.beams.size() == frameB.beams.size()
				&& frameA.lights.size() == frameB.lights.size(),
			"Simulation must be 100% deterministic for scrubbing.");
	}

	// 2. Node graph construction and every graph-to-script edit kind.
	{
		const slopstudio::FxTemplate* q4 = slopstudio::findFxTemplate(QStringLiteral("q4-blaster-impact"));
		ok &= expect(q4 != nullptr, "Expected q4-blaster-impact template.");
		if (q4) {
			const slopstudio::FxDocument doc = slopstudio::parseFxScript(q4->scriptText, QStringLiteral("effects/blaster.fx"));
			const slopstudio::FxDefinition& def = doc.effects.first();
			const slopstudio::FxGraph graph = slopstudio::buildFxGraph(def);
			ok &= expect(graph.node(QStringLiteral("output")) != nullptr, "Graph must include output node.");
			ok &= expect(graph.node(QStringLiteral("stage/0")) != nullptr, "Graph must include stage/0 node.");
			ok &= expect(!graph.links.isEmpty(), "Graph must link modules to stages and stages to output.");

			// AddStage (Electricity)
			slopstudio::FxGraphEdit addEdit;
			addEdit.kind = slopstudio::FxGraphEditKind::AddStage;
			addEdit.stageKind = slopstudio::FxStageKind::Electricity;
			addEdit.value = QStringLiteral("bonus_arc");
			const auto addRes = slopstudio::applyFxGraphEdit(q4->scriptText, QStringLiteral("effects/blaster.fx"), def.name, addEdit);
			ok &= expect(addRes.ok, "AddStage edit should succeed.");
			ok &= expect(addRes.definition.stages.size() == def.stages.size() + 1, "AddStage should increase stage count by 1.");
			ok &= expect(addRes.definition.stages.last().kind == slopstudio::FxStageKind::Electricity, "Added stage should be Electricity.");

			// SetProperty on new stage
			slopstudio::FxGraphEdit propEdit;
			propEdit.kind = slopstudio::FxGraphEditKind::SetProperty;
			propEdit.node = addRes.focusNode + QStringLiteral("/motion");
			propEdit.property = QStringLiteral("forks");
			propEdit.value = QStringLiteral("5");
			const auto propRes = slopstudio::applyFxGraphEdit(addRes.text, QStringLiteral("effects/blaster.fx"), def.name, propEdit);
			ok &= expect(propRes.ok && propRes.definition.stages.last().forks == 5, "SetProperty should update electricity forks.");

			// DuplicateStage
			slopstudio::FxGraphEdit dupEdit;
			dupEdit.kind = slopstudio::FxGraphEditKind::DuplicateStage;
			dupEdit.node = addRes.focusNode;
			const auto dupRes = slopstudio::applyFxGraphEdit(propRes.text, QStringLiteral("effects/blaster.fx"), def.name, dupEdit);
			ok &= expect(dupRes.ok && dupRes.definition.stages.size() == def.stages.size() + 2, "DuplicateStage should clone stage.");

			// MoveStage earlier
			slopstudio::FxGraphEdit moveEdit;
			moveEdit.kind = slopstudio::FxGraphEditKind::MoveStage;
			moveEdit.node = dupRes.focusNode;
			moveEdit.step = -1;
			const auto moveRes = slopstudio::applyFxGraphEdit(dupRes.text, QStringLiteral("effects/blaster.fx"), def.name, moveEdit);
			ok &= expect(moveRes.ok && !moveRes.idMoves.isEmpty(), "MoveStage should swap stages and emit idMoves.");

			// RemoveStage
			slopstudio::FxGraphEdit delEdit;
			delEdit.kind = slopstudio::FxGraphEditKind::RemoveStage;
			delEdit.node = moveRes.focusNode;
			const auto delRes = slopstudio::applyFxGraphEdit(moveRes.text, QStringLiteral("effects/blaster.fx"), def.name, delEdit);
			ok &= expect(delRes.ok && delRes.definition.stages.size() == def.stages.size() + 1, "RemoveStage should remove stage.");

			// RenameEffect
			slopstudio::FxGraphEdit renEdit;
			renEdit.kind = slopstudio::FxGraphEditKind::RenameEffect;
			renEdit.node = QStringLiteral("output");
			renEdit.value = QStringLiteral("effects/custom/blaster_v2");
			const auto renRes = slopstudio::applyFxGraphEdit(delRes.text, QStringLiteral("effects/blaster.fx"), def.name, renEdit);
			ok &= expect(renRes.ok && renRes.renamedTo == QStringLiteral("effects/custom/blaster_v2"), "RenameEffect should rename decl.");

			// ConvertSystem (Quake 4 BSE -> Raven EFX)
			slopstudio::FxGraphEdit convEdit;
			convEdit.kind = slopstudio::FxGraphEditKind::ConvertSystem;
			convEdit.node = QStringLiteral("output");
			convEdit.value = QStringLiteral("raven-efx");
			const auto convRes = slopstudio::applyFxGraphEdit(renRes.text, QStringLiteral("effects/blaster.fx"), renRes.renamedTo, convEdit);
			ok &= expect(convRes.ok && convRes.definition.system == slopstudio::FxSystem::RavenEfx, "ConvertSystem should convert to Raven EFX.");
		}
	}

	// 3. Validation diagnostics test (bad sibling target + zero duration + missing sound).
	{
		const QString badScript = QStringLiteral(
			"fx fx/broken_test\n"
			"{\n"
			"\t{\n"
			"\t\tname \"silent_step\"\n"
			"\t\tduration 0\n"
			"\t\tsound \"\"\n"
			"\t\tfire \"nonexistent_sibling\"\n"
			"\t}\n"
			"}\n");
		const slopstudio::FxDocument badDoc = slopstudio::parseFxScript(badScript, QStringLiteral("fx/broken.fx"));
		ok &= expect(!badDoc.effects.isEmpty(), "Broken script should still parse resiliently.");
		if (!badDoc.effects.isEmpty()) {
			ok &= expect(badDoc.effects.first().errorCount() > 0, "Zero duration should report an error.");
			ok &= expect(badDoc.effects.first().warningCount() > 0, "Missing fire target / sound should report warnings.");
		}
	}

	// 4. Layered package + base package library scan & Doom 3 .fx -> .prt sub-effect resolution.
	{
		QTemporaryDir tmp;
		ok &= expect(tmp.isValid(), "Temporary directory should be created.");
		const QString baseDir = tmp.filePath(QStringLiteral("base"));
		const QString modDir = tmp.filePath(QStringLiteral("mod"));
		const auto* d3Fx = slopstudio::findFxTemplate(QStringLiteral("d3-barrel-explosion"));
		const auto* d3Prt = slopstudio::findFxTemplate(QStringLiteral("d3-prt-vortex"));
		const auto* ravenEfx = slopstudio::findFxTemplate(QStringLiteral("raven-saber-clash"));
		ok &= expect(writeFile(baseDir + QStringLiteral("/fx/barrel.fx"), d3Fx->scriptText), "Write base D3 fx");
		ok &= expect(writeFile(baseDir + QStringLiteral("/particles/barrel_fireball.prt"),
			slopstudio::instantiateFxTemplate(*d3Prt, QStringLiteral("particles/barrel_fireball.prt"))), "Write base D3 prt");
		ok &= expect(writeFile(modDir + QStringLiteral("/effects/saber/clash.efx"), ravenEfx->scriptText), "Write mod Raven efx");

		auto basePkg = std::make_shared<slopstudio::PackageArchive>();
		auto modPkg = std::make_shared<slopstudio::PackageArchive>();
		QString err;
		ok &= expect(basePkg->load(baseDir, &err), "Load base folder package");
		ok &= expect(modPkg->load(modDir, &err), "Load mod folder package");

		slopstudio::MaterialLayeredReader layered(modPkg, {basePkg});
		const slopstudio::FxLibrary lib = slopstudio::scanFxLibrary(layered);
		ok &= expect(lib.winners().size() == 3, "Layered library should scan all 3 FX scripts across mod and base.");
		const auto* foundFx = lib.findWinner(QStringLiteral("fx/barrel_explosion"));
		const auto* foundPrt = lib.findWinner(QStringLiteral("particles/barrel_fireball.prt"));
		ok &= expect(foundFx != nullptr && foundFx->base, "Base Doom 3 FX should be marked base.");
		ok &= expect(foundPrt != nullptr, "Referenced Doom 3 .prt should be found in library.");

		// Verify sub-effect expansion during simulation.
		if (foundFx) {
			slopstudio::FxSimulationOptions opts;
			opts.time = 0.25;
			opts.resolveSubEffect = [&](const QString& ref) -> const slopstudio::FxDefinition* {
				const auto* e = lib.findWinner(ref);
				return e ? &e->definition : nullptr;
			};
			const slopstudio::FxFrameState state = slopstudio::simulateFxFrame(foundFx->definition, opts);
			ok &= expect(state.activeParticleCount > 10, "Doom 3 .fx referencing .prt should expand child particles in 3D sim.");
			ok &= expect(!state.lights.isEmpty(), "Doom 3 barrel explosion should produce active dynamic light.");
		}
	}

	// 5. Real GPU 3D rendering smoke check (runs when Vulkan or OpenGL is available).
	const int noRenderer = slopstudio::test_support::exitCodeWithoutRenderer("fx_core_smoke_test");
	if (noRenderer < 0) {
		const auto* q4 = slopstudio::findFxTemplate(QStringLiteral("q4-blaster-impact"));
		const auto doc = slopstudio::parseFxScript(q4->scriptText, QStringLiteral("effects/blaster.fx"));
		slopstudio::FxRenderOptions ro;
		ro.size = QSize(320, 200);
		ro.time = 0.25;
		ro.showBounds = true;
		const slopstudio::FxRenderResult rr = slopstudio::renderFxFrame(doc.effects.first(), nullptr, ro);
		ok &= expect(!rr.image.isNull() && rr.image.width() == 320 && rr.image.height() == 200,
			"GPU 3D renderFxFrame should produce a 320x200 image.");
		ok &= expect(rr.drawCalls >= 4, "GPU 3D renderFxFrame should issue stage, particle, light and wire draw calls.");

		// Verify rendered image is not uniform/blank (has real visual contrast from FX + grid).
		QRgb first = rr.image.pixel(0, 0);
		bool hasContrast = false;
		for (int y = 0; y < rr.image.height() && !hasContrast; y += 4) {
			for (int x = 0; x < rr.image.width(); x += 4) {
				if (rr.image.pixel(x, y) != first) {
					hasContrast = true;
					break;
				}
			}
		}
		ok &= expect(hasContrast, "Rendered 3D FX frame should contain visible geometry and glowing particles.");

		const slopstudio::FxRenderResult sheet = slopstudio::renderFxContactSheet(doc.effects.first(), nullptr, ro, 4);
		ok &= expect(!sheet.image.isNull() && sheet.image.width() == 640 && sheet.image.height() == 400,
			"4-frame contact sheet should render 2x2 grid at 640x400.");
	}

	if (!ok) {
		return 1;
	}
	std::cout << "fx_core_smoke_test passed.\n";
	return 0;
}
