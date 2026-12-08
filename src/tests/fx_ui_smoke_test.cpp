#include "app/application_shell.h"
#include "app/code_editor.h"
#include "app/fx_graph_view.h"
#include "app/fx_preview_view.h"
#include "app/fx_property_panel.h"
#include "app/fx_timeline_view.h"
#include "app/fx_workbench.h"
#include "core/studio_settings.h"
#include "tests/render_test_support.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QImage>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeWidget>

#include <iostream>

namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << "FAIL: " << message << '\n';
		return false;
	}
	return true;
}

bool captureWindow(QWidget& widget, const QString& filePath)
{
	QImage image(widget.size(), QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	widget.render(&image);
	return image.save(filePath);
}

} // namespace

int main(int argc, char** argv)
{
	QApplication app(argc, argv);

	QString screenshotDir;
	for (int i = 1; i + 1 < argc; ++i) {
		if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--screenshot-dir")) {
			screenshotDir = QString::fromLocal8Bit(argv[i + 1]);
		}
	}

	QTemporaryDir tmpSettings;
	if (!tmpSettings.isValid()) {
		return 1;
	}
	slopstudio::StudioSettings::setOverrideFilePath(tmpSettings.filePath(QStringLiteral("fx_ui_test.ini")));
	{
		slopstudio::StudioSettings settings;
		settings.setRestoreSession(false);
		settings.setAudioRecoveryEnabled(false);
		settings.setTextureRecoveryEnabled(false);
		settings.setModelRecoveryEnabled(false);
		settings.setPackageRecoveryEnabled(false);
		settings.setLevelRecoveryEnabled(false);
		settings.setCodeRecoveryEnabled(false);
		auto prefs = settings.accessibilityPreferences();
		prefs.theme = slopstudio::StudioTheme::Dark;
		prefs.textScalePercent = 100;
		settings.setAccessibilityPreferences(prefs);
		settings.sync();
	}

	bool ok = true;
	slopstudio::ApplicationShell shell;
	shell.resize(1480, 920);
	shell.show();
	QTest::qWait(80);

	// 1. Switch to Effects mode via the registered shell command.
	QAction* effectsAction = shell.findChild<QAction*>(QStringLiteral("shell.mode.effects"));
	ok &= expect(effectsAction != nullptr, "shell.mode.effects action must exist.");
	if (effectsAction) {
		effectsAction->trigger();
		QTest::qWait(80);
	}

	auto* wb = shell.findChild<slopstudio::FxWorkbench*>(QStringLiteral("fxWorkbench"));
	ok &= expect(wb != nullptr, "FxWorkbench must be mounted in Effects mode.");
	if (!wb) {
		return 1;
	}

	ok &= expect(wb->hasContent(), "FxWorkbench should boot with default showcase FX loaded.");
	ok &= expect(wb->graphView()->nodeCount() >= 6, "Node graph should display stages and module nodes.");

	// 2. Render synchronously at an active moment (0.16s) and check GPU frame if renderer exists.
	const int noRenderer = slopstudio::test_support::exitCodeWithoutRenderer("fx_ui_smoke_test");
	wb->previewView()->setPlaying(false);
	wb->previewView()->setTime(0.16);
	if (noRenderer < 0) {
		const auto rr = wb->previewView()->renderNow();
		ok &= expect(!rr.image.isNull(), "FxPreviewView should render live 3D GPU pixels.");
	}
	QTest::qWait(60);

	if (!screenshotDir.isEmpty()) {
		QDir().mkpath(screenshotDir);
		wb->graphView()->fitToView();
		QTest::qWait(50);
		ok &= expect(captureWindow(shell, screenshotDir + QStringLiteral("/effects_studio_q4_bse_graph.png")),
			"Save effects_studio_q4_bse_graph.png screenshot.");
	}

	// 3. Edit via Node Graph: add an Electricity stage and check live sync to graph, timeline & script!
	const int beforeStages = static_cast<int>(wb->currentDefinition().stages.size());
	slopstudio::FxGraphEdit addEdit;
	addEdit.kind = slopstudio::FxGraphEditKind::AddStage;
	addEdit.stageKind = slopstudio::FxStageKind::Electricity;
	addEdit.value = QStringLiteral("live_arc");
	QString err;
	ok &= expect(wb->applyGraphEdit(addEdit, &err), "Adding Electricity stage via graph edit should succeed.");
	ok &= expect(wb->currentDefinition().stages.size() == beforeStages + 1, "Stage count should increment after graph edit.");
	ok &= expect(wb->currentScriptText().contains(QStringLiteral("live_arc")), "Script text must immediately reflect graph edit.");
	ok &= expect(wb->hasUnsavedChanges(), "Workbench should mark modified after graph edit.");

	// 4. Switch to Quake 4 Lightning Arc template with Impact Wall & Bounds overlay and capture screenshot.
	ok &= expect(wb->loadTemplate(QStringLiteral("q4-lightning-arc")), "Loading q4-lightning-arc template should succeed.");
	wb->previewView()->setPlaying(false);
	if (auto* backdropBox = wb->findChild<QComboBox*>(QStringLiteral("fxBackdropCombo"))) {
		const int idx = backdropBox->findData(QStringLiteral("impact-wall"));
		if (idx >= 0) {
			backdropBox->setCurrentIndex(idx);
		}
	} else {
		wb->previewView()->setBackdrop(slopstudio::FxStageBackdrop::ImpactWall);
	}
	wb->previewView()->setShowBounds(true);
	wb->previewView()->setTime(0.55);
	if (noRenderer < 0) {
		const auto rr2 = wb->previewView()->renderNow();
		ok &= expect(!rr2.image.isNull(), "Lightning Arc 3D frame should render.");
	}
	wb->graphView()->fitToView();
	QTest::qWait(50);
	if (!screenshotDir.isEmpty()) {
		ok &= expect(captureWindow(shell, screenshotDir + QStringLiteral("/effects_studio_lightning_3d.png")),
			"Save effects_studio_lightning_3d.png screenshot.");
	}

	// 5. Switch to Raven EFX template and view Script tab.
	ok &= expect(wb->loadTemplate(QStringLiteral("raven-saber-clash")), "Loading raven-saber-clash template should succeed.");
	wb->editorTabs()->setCurrentIndex(1); // Script tab
	wb->previewView()->setPlaying(false);
	if (auto* backdropBox = wb->findChild<QComboBox*>(QStringLiteral("fxBackdropCombo"))) {
		const int idx = backdropBox->findData(QStringLiteral("grid-floor"));
		if (idx >= 0) {
			backdropBox->setCurrentIndex(idx);
		}
	} else {
		wb->previewView()->setBackdrop(slopstudio::FxStageBackdrop::GridFloor);
	}
	wb->previewView()->setShowBounds(false);
	wb->previewView()->setTime(0.20);
	if (noRenderer < 0) {
		(void)wb->previewView()->renderNow();
	}
	QTest::qWait(50);
	if (!screenshotDir.isEmpty()) {
		ok &= expect(captureWindow(shell, screenshotDir + QStringLiteral("/effects_studio_raven_efx_script.png")),
			"Save effects_studio_raven_efx_script.png screenshot.");
	}

	// 6. Discard changes cleanly so closing doesn't prompt.
	wb->discardUnsavedChanges();
	ok &= expect(!wb->hasUnsavedChanges(), "discardUnsavedChanges should clear modified state.");

	if (!ok) {
		return 1;
	}
	std::cout << "fx_ui_smoke_test passed.\n";
	return 0;
}
