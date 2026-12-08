#include "app/application_shell.h"
#include "app/font_atlas_canvas.h"
#include "app/font_editor_dialog.h"
#include "app/studio_sidebar.h"
#include "app/studio_theme.h"
#include "core/font_atlas.h"
#include "core/package_staging.h"
#include "core/studio_semantics.h"
#include "core/studio_settings.h"

#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <cstdlib>
#include <iostream>

using namespace slopstudio;

namespace {

bool g_ok = true;

bool expect(bool cond, const char* msg)
{
	if (!cond) {
		g_ok = false;
		std::cerr << "FAIL: " << msg << '\n';
	}
	return cond;
}

void settle(int passes = 6)
{
	for (int i = 0; i < passes; ++i) {
		QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
	}
}

bool hasOverflowChevron(const QToolBar* bar)
{
	if (!bar || !bar->isVisible()) {
		return false;
	}
	for (const QToolButton* ext : bar->findChildren<QToolButton*>(QStringLiteral("qt_toolbar_ext_button"))) {
		if (ext->isVisible()) {
			return true;
		}
	}
	return false;
}

void captureWidget(QWidget* w, const QString& captureRoot, const QString& fileName)
{
	if (captureRoot.isEmpty() || !w) {
		return;
	}
	QDir().mkpath(captureRoot);
	QImage img(w->size(), QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	w->render(&img);
	img.save(QDir(captureRoot).filePath(fileName));
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);
#ifdef Q_OS_WIN
	app.setFont(QFont(QStringLiteral("Segoe UI"), 10));
#endif

	QTemporaryDir tmp;
	if (!expect(tmp.isValid(), "create temp dir")) {
		return EXIT_FAILURE;
	}
	const auto cleanup = qScopeGuard([] { QThreadPool::globalInstance()->waitForDone(); });

	StudioSettings::setOverrideFilePath(tmp.filePath(QStringLiteral("settings.ini")));
	StudioSettings settings;
	settings.setRestoreSession(false);
	settings.setReducedMotion(true);
	settings.setTextureRecoveryEnabled(false);
	settings.setModelRecoveryEnabled(false);
	settings.setAudioRecoveryEnabled(false);
	settings.setPackageRecoveryEnabled(false);
	settings.setLevelRecoveryEnabled(false);
	settings.setCodeRecoveryEnabled(false);
	auto acc = settings.accessibilityPreferences();
	acc.theme = StudioTheme::Dark;
	acc.textScalePercent = 100;
	settings.setAccessibilityPreferences(acc);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	const QString captureRoot = qEnvironmentVariable("SLOPSTUDIO_TEST_CAPTURE_ROOT");

	// Build a sample PK3 archive so staging and package handoffs are exercised live.
	QString err;
	PackageStagingModel staging;
	expect(staging.createEmpty(PackageArchiveFormat::Zip, {}, &err), "create empty PK3");
	expect(staging.addBytes(QByteArray("sample"), QStringLiteral("readme.txt"), &err), "stage readme.txt");
	PackageWriteRequest writeReq;
	writeReq.destinationPath = tmp.filePath(QStringLiteral("font_project.pk3"));
	writeReq.format = PackageArchiveFormat::Zip;
	expect(staging.writeArchive(writeReq).succeeded(), "write sample PK3");

	// 1. Verify command palette semantics and open Font Atlas Editor inside ApplicationShell.
	expect(commandPaletteEntryForCommandId(QStringLiteral("texture.fontEditor")), "texture.fontEditor in command palette");
	expect(commandPaletteEntryForCommandId(QStringLiteral("texture.editFont")), "texture.editFont in command palette");

	{
		ApplicationShell shell;
		shell.resize(1440, 900);
		shell.show();
		settle();

		shell.openPathFromCommandLine(writeReq.destinationPath);
		settle(12);

		auto* fontAction = shell.findChild<QAction*>(QStringLiteral("texture.fontEditor"));
		expect(fontAction != nullptr, "texture.fontEditor shell action registered");
		if (fontAction) {
			fontAction->trigger();
		}
		settle(10);

		auto* editor = shell.findChild<FontEditorDialog*>(QStringLiteral("fontEditorDialog"));
		auto* tabs = shell.findChild<QTabWidget*>(QStringLiteral("assetWorkspace%1").arg(int(StudioMode::Textures)));
		expect(editor != nullptr && tabs != nullptr && tabs->currentWidget()->isAncestorOf(editor) && editor->isVisible(),
			"FontEditorDialog is embedded and active inside Textures workspace");

		if (editor) {
			expect(!editor->hasUnsavedChanges(), "initial sample atlas starts clean");
			expect(editor->document().activeGlyphCount() >= 90, "initial 24pt Q3A sample atlas has active glyphs");
			expect(editor->livePreviewLabel() && !editor->livePreviewLabel()->pixmap().isNull(), "live coloured text preview rendered");
			expect(!hasOverflowChevron(editor->headerToolBar()), "FontEditor header has zero overflow chevrons at 1440x900");

			// Accessible metadata checks.
			expect(QAccessible::queryAccessibleInterface(editor->canvas()) && !editor->canvas()->accessibleName().isEmpty(),
				"FontAtlasCanvas exposes accessible identity");

			// Capture default Q3A 24pt atlas view with live coloured text preview!
			captureWidget(&shell, captureRoot, QStringLiteral("01_font_editor_q3a_24pt.png"));

			// Exercise glyph selection, tracking edit, undo/redo, and tab dirty marker.
			const int idxA = editor->document().glyphIndexForCode('A');
			expect(idxA >= 0, "glyph 'A' exists");
			const int oldAdv = editor->document().glyphs.at(idxA).xSkip;
			editor->selectGlyph(idxA, true);
			editor->applyGlobalTracking(2);
			settle();
			expect(editor->hasUnsavedChanges() && editor->canUndo(), "tracking edit marks document modified and pushes undo");
			expect(editor->document().glyphs.at(idxA).xSkip == oldAdv + 2, "tracking edit updated advance");
			expect(tabs->tabText(tabs->currentIndex()).endsWith(QLatin1Char('*')), "embedded tab displays modified marker");

			editor->undo();
			settle();
			expect(!editor->hasUnsavedChanges() && editor->canRedo()
				&& editor->document().glyphs.at(idxA).xSkip == oldAdv, "undo restores clean state and advance");
			editor->redo();
			settle();
			expect(editor->document().glyphs.at(idxA).xSkip == oldAdv + 2, "redo reapplies tracking edit");

			// Switch to Generate tab, configure 48pt multi-page Doom 3 atlas with Outline + Shadow, and generate!
			if (auto* fmtCombo = editor->findChild<QComboBox*>(QStringLiteral("fontFormatCombo"))) {
				fmtCombo->setCurrentIndex(fmtCombo->findData(static_cast<int>(FontAtlasFormat::Doom3Dat)));
			}
			editor->sidebar()->showPage(QStringLiteral("generate"));
			if (auto* ptSpin = editor->findChild<QSpinBox*>(QStringLiteral("fontGenPointSizeSpin"))) {
				ptSpin->setValue(48);
			}
			for (QCheckBox* cb : editor->sidebar()->findChildren<QCheckBox*>()) {
				if (cb->text().contains(QStringLiteral("Outline")) || cb->text().contains(QStringLiteral("shadow"), Qt::CaseInsensitive)) {
					cb->setChecked(true);
				}
			}
			expect(editor->generateFromCurrentSettings(&err), "generate 48pt Doom 3 multi-page atlas with effects");
			expect(editor->document().pages.size() >= 2, "48pt atlas generated multiple 256x256 pages");
			settle(8);
			captureWidget(&shell, captureRoot, QStringLiteral("02_font_editor_doom3_48pt_multipage.png"));

			// Switch bottom pane to Character Map and sidebar to Font & Export, then stage into the open PK3!
			if (auto* bottomTabs = editor->findChild<QTabWidget*>(QStringLiteral("fontBottomTabs"))) {
				bottomTabs->setCurrentIndex(1);
			}
			editor->sidebar()->showPage(QStringLiteral("export"));
			settle(6);
			captureWidget(&shell, captureRoot, QStringLiteral("03_font_editor_charmap_and_export.png"));

			expect(editor->stageCurrentBundle(&err), "stage font atlas bundle into open PK3");
			expect(editor->stageDoom3Set(&err), "stage Doom 3 12/24/48 pt set into open PK3");

			// Save .slopfont project and reload it cleanly.
			const QString projPath = tmp.filePath(QStringLiteral("marine.slopfont"));
			expect(editor->saveProjectToPath(projPath, true, &err), "save .slopfont project");
			expect(!editor->hasUnsavedChanges(), "saving clears dirty flag");
			expect(editor->openFromPath(projPath, &err), "reopen saved .slopfont project");

			// Test Problems tab with an intentional >31-char shaderName.
			if (auto* pageShader = editor->findChild<QLineEdit*>(QStringLiteral("fontPageShaderEdit"))) {
				pageShader->setText(QStringLiteral("fonts/very_long_directory_name/fontImage_0_48.tga"));
				QMetaObject::invokeMethod(pageShader, "editingFinished");
			}
			editor->sidebar()->showPage(QStringLiteral("problems"));
			settle(6);
			expect(fontAtlasErrorCount(editor->validationIssues()) >= 1, "validator flags >31-char shaderName error in UI");
			captureWidget(&shell, captureRoot, QStringLiteral("04_font_editor_validation_problems.png"));

			// Also verify 1280x720 laptop layout budget!
			shell.resize(1280, 720);
			settle(6);
			expect(!hasOverflowChevron(editor->headerToolBar()), "FontEditor header has zero overflow chevrons at 1280x720");

			// Clean up before closing so closeEvent never opens a modal confirmation.
			editor->saveProjectToPath(projPath, true, &err);
		}
	}

	return g_ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
