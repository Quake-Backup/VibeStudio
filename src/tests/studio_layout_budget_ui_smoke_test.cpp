#include "app/application_shell.h"
#include "app/material_property_panel.h"
#include "app/model_editor_dialog.h"
#include "app/model_viewport.h"
#include "app/studio_layout.h"
#include "app/studio_sidebar.h"
#include "app/studio_theme.h"
#include "app/studio_widgets.h"
#include "app/ui_primitives.h"
#include "app/workspace_widgets.h"
#include "core/level_map.h"
#include "core/studio_settings.h"

#include <QAbstractButton>
#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cmath>
#include <iostream>

using namespace slopstudio;

namespace {

bool g_ok = true;

bool expect(bool condition, const char* message, const QString& detail = {})
{
	if (!condition) {
		g_ok = false;
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << " [" << detail.toStdString() << "]";
		}
		std::cerr << '\n';
	}
	return condition;
}

void settle(int passes = 6)
{
	for (int i = 0; i < passes; ++i) {
		QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
	}
}

bool until(const std::function<bool()>& ready, int timeoutMs = 15000)
{
	QElapsedTimer timer;
	timer.start();
	while (!ready() && timer.elapsed() < timeoutMs) {
		QEventLoop loop;
		QTimer::singleShot(20, &loop, &QEventLoop::quit);
		loop.exec(QEventLoop::ExcludeUserInputEvents);
	}
	return ready();
}

bool hasVisibleOverflowChevron(const QWidget* scope, QString* offender = nullptr)
{
	if (!scope) {
		return false;
	}
	for (const QToolBar* bar : scope->findChildren<QToolBar*>()) {
		if (!bar->isVisible()) {
			continue;
		}
		for (const QToolButton* ext : bar->findChildren<QToolButton*>(QStringLiteral("qt_toolbar_ext_button"))) {
			if (ext->isVisible()) {
				if (offender) {
					*offender = QStringLiteral("%1 (%2)").arg(bar->objectName(), bar->windowTitle());
				}
				return true;
			}
		}
	}
	return false;
}

double areaRatio(const QWidget* child, const QWidget* window)
{
	if (!child || !window || !child->isVisible() || window->width() <= 0 || window->height() <= 0) {
		return 0.0;
	}
	const double childArea = static_cast<double>(child->width()) * static_cast<double>(child->height());
	const double windowArea = static_cast<double>(window->width()) * static_cast<double>(window->height());
	return childArea / windowArea;
}

void writeTextFile(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	if (f.open(QIODevice::WriteOnly)) {
		f.write(bytes);
	}
}

void testSharedWidgets()
{
	// Math expression evaluator & clean number formatter
	double evaluated = 0.0;
	expect(evaluateStudioMathExpression(QStringLiteral("128 / 2"), &evaluated) && std::abs(evaluated - 64.0) < 1e-6,
		"math evaluator computes division");
	expect(evaluateStudioMathExpression(QStringLiteral("(16 + 8) * 3"), &evaluated) && std::abs(evaluated - 72.0) < 1e-6,
		"math evaluator respects parentheses");
	expect(!evaluateStudioMathExpression(QStringLiteral("12 / 0"), &evaluated),
		"math evaluator rejects division by zero");
	expect(formatCleanNumber(10.0, 2) == QStringLiteral("10"), "clean formatter strips trailing zero decimals");
	expect(formatCleanNumber(10.2500, 4) == QStringLiteral("10.25"), "clean formatter preserves significant digits");
	expect(formatCleanNumber(-0.0, 2) == QStringLiteral("0"), "clean formatter normalizes negative zero");

	// StudioNumberField accessibility, clamping, and value interface
	QWidget host;
	host.resize(640, 400);
	auto* hostLayout = new QVBoxLayout(&host);

	auto* field = new StudioNumberField(&host);
	field->setLabel(QStringLiteral("X"));
	field->setAxis(StudioNumberField::Axis::X);
	field->setRange(-512.0, 512.0);
	field->setSingleStep(8.0);
	field->setDecimals(2);
	field->setValue(128.0);
	hostLayout->addWidget(field);

	auto* seg = new SegmentedControl(QStringLiteral("Test mode"), &host);
	seg->addOption(0, QStringLiteral("Alpha"));
	seg->addOption(1, QStringLiteral("Beta"));
	seg->setCurrentId(1);
	hostLayout->addWidget(seg);

	auto* swatch = new ColorSwatchButton(&host);
	swatch->setColor(QColor(0xE8, 0x84, 0x1A));
	swatch->setAccessibleName(QStringLiteral("Accent swatch"));
	hostLayout->addWidget(swatch);

	auto* anchor = new QToolButton(&host);
	anchor->setText(QStringLiteral("Options"));
	anchor->setCheckable(true);
	hostLayout->addWidget(anchor);

	auto* popover = new StudioPopover(&host);
	popover->setAccessibleName(QStringLiteral("Test popover"));
	popover->addSectionTitle(QStringLiteral("Toggles"));
	auto* checkA = new QCheckBox(QStringLiteral("Option A"));
	popover->contentLayout()->addWidget(checkA);
	popover->attachToButton(anchor);

	auto* split = new QSplitter(Qt::Vertical, &host);
	auto* topArea = new QWidget(split);
	topArea->setMinimumHeight(80);
	auto* drawerBody = new QLabel(QStringLiteral("Drawer contents"));
	auto* drawer = new CollapsibleDrawer(QStringLiteral("Output"), drawerBody, split);
	split->addWidget(topArea);
	split->addWidget(drawer);
	drawer->setPreferredHeight(140);
	drawer->attachToSplitter(split);
	hostLayout->addWidget(split, 1);

	host.show();
	settle();

	field->setValue(999.0);
	expect(std::abs(field->value() - 512.0) < 1e-6, "StudioNumberField clamps to maximum");
	QAccessibleInterface* accessible = QAccessible::queryAccessibleInterface(field);
	expect(accessible != nullptr && accessible->role() == QAccessible::SpinBox, "StudioNumberField exposes SpinBox role");
	if (accessible) {
		QAccessibleValueInterface* valueIface = accessible->valueInterface();
		expect(valueIface != nullptr && std::abs(valueIface->currentValue().toDouble() - 512.0) < 1e-6,
			"StudioNumberField exposes QAccessibleValueInterface");
	}
	expect(seg->currentId() == 1, "SegmentedControl tracks active option");
	expect(swatch->color() == QColor(0xE8, 0x84, 0x1A), "ColorSwatchButton stores color");

	anchor->click();
	settle();
	expect(popover->isVisible(), "StudioPopover opens from attached button");
	checkA->setChecked(true);
	settle();
	expect(popover->isVisible() && checkA->isChecked(), "StudioPopover stays open across checkbox toggle");
	popover->hide();
	settle();

	drawer->setExpanded(false);
	settle();
	expect(!drawer->isExpanded() && drawer->height() <= 40, "CollapsibleDrawer folds to slim bar height",
		QStringLiteral("height=%1").arg(drawer->height()));
	drawer->setExpanded(true);
	settle();
	expect(drawer->isExpanded() && drawer->height() >= 80, "CollapsibleDrawer expands when toggled open",
		QStringLiteral("height=%1").arg(drawer->height()));

	// Round 2 widgets: StudioCleanDoubleSpinBox, StudioColorPopover, checkable SidebarSection
	auto* cleanSpin = new StudioCleanDoubleSpinBox(&host);
	cleanSpin->setRange(-1000.0, 1000.0);
	cleanSpin->setDecimals(6);
	cleanSpin->setValue(0.0);
	expect(cleanSpin->textFromValue(0.0) == QStringLiteral("0"), "StudioCleanDoubleSpinBox strips trailing zeros on zero");
	expect(cleanSpin->textFromValue(1.5) == QStringLiteral("1.5"), "StudioCleanDoubleSpinBox trims trailing zeros cleanly");
	expect(std::abs(cleanSpin->valueFromText(QStringLiteral("128/2")) - 64.0) < 1e-6, "StudioCleanDoubleSpinBox evaluates inline math");

	auto* colorPopover = new StudioColorPopover(&host);
	colorPopover->setAlphaEnabled(true);
	colorPopover->setColor(QColor(0xE8, 0x84, 0x1A, 0xFF));
	QColor liveColor;
	QObject::connect(colorPopover, &StudioColorPopover::colorChanged, [&liveColor](const QColor& c) { liveColor = c; });
	auto* hexField = colorPopover->findChild<QLineEdit*>(QStringLiteral("colorPopoverHex"));
	expect(hexField != nullptr, "StudioColorPopover exposes hex input");
	if (hexField) {
		hexField->setText(QStringLiteral("#80336699"));
		QMetaObject::invokeMethod(hexField, "editingFinished");
		expect(liveColor.isValid() && liveColor.red() == 0x33 && liveColor.green() == 0x66 && liveColor.blue() == 0x99 && liveColor.alpha() == 0x80,
			"StudioColorPopover hex edit emits live RGBA update");
	}

	auto* secBody = new QLabel(QStringLiteral("Feature body"));
	SidebarSection checkSec(QStringLiteral("feat"), QStringLiteral("Feature"), secBody, &host);
	auto* secCheck = checkSec.setCheckable(QStringLiteral("Enable feature"), true, true);
	expect(secCheck != nullptr && checkSec.isExpanded() && secBody->isEnabled(), "checkable SidebarSection starts enabled and expanded");
	secCheck->setChecked(false);
	expect(!checkSec.isExpanded() && !secBody->isEnabled(), "unchecking SidebarSection folds and disables its body");

	// Embedded Mesh Editor chrome integration
	ModelEditorDialog embeddedMesh;
	embeddedMesh.setAttribute(Qt::WA_DeleteOnClose, false);
	embeddedMesh.setProperty("studioShellEmbedded", true);
	embeddedMesh.resize(1440, 860);
	embeddedMesh.show();
	settle(8);
	auto* meshMenuBar = embeddedMesh.findChild<QMenuBar*>(QStringLiteral("meshMenuBar"));
	auto* meshEmbeddedMenus = embeddedMesh.findChild<QToolButton*>(QStringLiteral("meshEmbeddedMenus"));
	auto* meshHeader = embeddedMesh.findChild<QToolBar*>(QStringLiteral("meshToolHeader"));
	auto* meshSceneTree = embeddedMesh.findChild<QTreeWidget*>(QStringLiteral("meshSceneTree"));
	expect(meshMenuBar && !meshMenuBar->isVisible(), "embedded Mesh Editor hides duplicate QMenuBar");
	expect(meshEmbeddedMenus && meshEmbeddedMenus->isVisible(), "embedded Mesh Editor shows compact Menu button");
	QString meshOffender;
	expect(meshHeader && !hasVisibleOverflowChevron(meshHeader, &meshOffender), "embedded Mesh Editor header has zero overflow at 1440px", meshOffender);
	expect(meshSceneTree && meshSceneTree->topLevelItemCount() >= 2, "Mesh Editor Outliner populates Scene hierarchy tree");
	embeddedMesh.close();
}

} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
	qputenv("QT_QPA_FONTDIR", QDir(qEnvironmentVariable("SystemRoot")).filePath(QStringLiteral("Fonts")).toLocal8Bit());
#endif
	QApplication app(argc, argv);

	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temporary fixture dir")) {
		return 1;
	}
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));
	StudioSettings settings;
	settings.setRestoreSession(false);
	settings.setReducedMotion(true);
	settings.setTheme(StudioTheme::Dark);
	settings.setTextScalePercent(100);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	testSharedWidgets();

	// Build a minimal real project fixture covering Levels, Code, Materials, Packages, Textures, Models, Audio, Build.
	const QString projectDir = temp.filePath(QStringLiteral("project"));
	const QString mapPath = QDir(projectDir).filePath(QStringLiteral("maps/test_room.map"));
	const QString qcPath = QDir(projectDir).filePath(QStringLiteral("progs/main.qc"));
	const QString shaderPath = QDir(projectDir).filePath(QStringLiteral("scripts/test.shader"));
	const QString texPath = QDir(projectDir).filePath(QStringLiteral("textures/test/brick.png"));
	writeTextFile(qcPath, QByteArrayLiteral("void() main = {\n\treturn;\n};\n"));
	writeTextFile(shaderPath, QByteArrayLiteral("textures/test/brick\n{\n\t{\n\t\tmap textures/test/brick.png\n\t}\n}\n"));
	QDir().mkpath(QFileInfo(texPath).absolutePath());
	QImage img(64, 64, QImage::Format_RGBA8888);
	img.fill(QColor(180, 90, 60));
	img.save(texPath);

	ApplicationShell shell;
	shell.resize(1440, 900);
	shell.show();
	settle();

	LevelMapCreateRequest createReq;
	createReq.starterRoom = true;
	QString error;
	expect(shell.createLevelDocument(createReq, &error), "create starter map", error);
	QDir().mkpath(QFileInfo(mapPath).absolutePath());
	expect(shell.saveLevelDocument(mapPath, false, &error), "write starter map", error);

	shell.openPathFromCommandLine(projectDir);
	shell.openPathFromCommandLine(mapPath);
	shell.openPathFromCommandLine(qcPath);
	shell.openPathFromCommandLine(shaderPath);
	expect(until([&]() { return shell.levelDocument().format != LevelMapFormat::Unknown; }), "map loaded into shell");
	settle(10);

	// 1. Shell topbar & status bar checks at 1440x900
	auto* topBar = shell.findChild<QToolBar*>(QStringLiteral("studioToolBar"));
	QString offender;
	expect(topBar && !hasVisibleOverflowChevron(topBar, &offender), "no topbar overflow at 1440x900", offender);
	auto* assistantToggle = shell.findChild<QToolButton*>(QStringLiteral("assistantPanelToggle"));
	auto* assistantDock = shell.findChild<QDockWidget*>(QStringLiteral("assistantDock"));
	expect(assistantToggle && assistantToggle->isCheckable() && !assistantToggle->accessibleName().isEmpty(),
		"status bar exposes accessible Assistant dock toggle");
	if (assistantToggle && assistantDock) {
		assistantToggle->click();
		settle();
		expect(assistantDock->isVisible(), "clicking Assistant status toggle opens Assistant dock");
		assistantToggle->click();
		settle();
		expect(!assistantDock->isVisible(), "clicking Assistant status toggle hides Assistant dock");
	}

	// 2. Levels layout budget at 1440x900
	shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))->trigger();
	settle(10);
	auto* mapViews = shell.findChild<QSplitter*>(QStringLiteral("levelMapViews"));
	auto* materialTools = shell.findChild<QWidget*>(QStringLiteral("levelMaterialTools"));
	auto* mapContextPill = shell.findChild<QToolButton*>(QStringLiteral("mapContextPill"));
	auto* mapContextPopover = shell.findChild<StudioPopover*>(QStringLiteral("levelMapContextPopover"));
	auto* showBtn = shell.findChild<QToolButton*>(QStringLiteral("levelMapShowButton"));
	auto* showPopover = shell.findChild<StudioPopover*>(QStringLiteral("levelShowPopover"));
	const double levelsRatio1440 = areaRatio(mapViews, &shell);
	expect(levelsRatio1440 >= 0.45, "Levels viewport area >= 45% at 1440x900",
		QStringLiteral("ratio=%1% (%2x%3)").arg(levelsRatio1440 * 100.0, 0, 'f', 1).arg(mapViews ? mapViews->width() : 0).arg(mapViews ? mapViews->height() : 0));
	expect(materialTools && !materialTools->isVisible(), "levelMaterialTools stays hidden at idle");
	expect(mapContextPill && mapContextPill->isVisible() && mapContextPopover, "Levels Map context pill exists");
	if (mapContextPill && mapContextPopover) {
		mapContextPill->click();
		settle();
		expect(mapContextPopover->isVisible(), "Map context pill opens popover");
		mapContextPopover->hide();
		settle();
	}
	if (showBtn && showPopover) {
		expect(showBtn->findChildren<QMenu*>().isEmpty(), "Show button does not embed QMenu as a child widget");
		showBtn->click();
		settle();
		expect(showPopover->isVisible(), "Show button opens non-closing overlay popover");
		showPopover->hide();
		settle();
	}
	expect(!hasVisibleOverflowChevron(shell.centralWidget(), &offender), "no Levels toolbar overflow at 1440x900", offender);

	// Test Focus Workspace toggle (Ctrl+Alt+Space)
	if (auto* focusAction = shell.findChild<QAction*>(QStringLiteral("shell.focusWorkspace"))) {
		const double beforeFocus = areaRatio(mapViews, &shell);
		focusAction->trigger();
		settle();
		const double duringFocus = areaRatio(mapViews, &shell);
		expect(duringFocus >= beforeFocus + 0.08, "Focus Workspace expands Levels canvas area",
			QStringLiteral("%1% -> %2%").arg(beforeFocus * 100.0, 0, 'f', 1).arg(duringFocus * 100.0, 0, 'f', 1));
		focusAction->trigger();
		settle();
	}

	// 3. Levels layout budget at 1280x720 + Topbar Launch Game visibility
	shell.resize(1280, 720);
	settle(10);
	expect(!hasVisibleOverflowChevron(topBar, &offender), "no topbar overflow at 1280x720", offender);
	const double levelsRatio1280 = areaRatio(mapViews, &shell);
	expect(levelsRatio1280 >= 0.42, "Levels viewport area >= 42% at 1280x720",
		QStringLiteral("ratio=%1% (%2x%3)").arg(levelsRatio1280 * 100.0, 0, 'f', 1).arg(mapViews ? mapViews->width() : 0).arg(mapViews ? mapViews->height() : 0));

	shell.resize(1440, 900);
	settle(8);

	// 4. Code workbench layout budget
	shell.findChild<QAction*>(QStringLiteral("shell.mode.code"))->trigger();
	settle(10);
	auto* codeEditor = shell.findChild<QPlainTextEdit*>(QStringLiteral("codeEditor"));
	auto* codeDrawer = shell.findChild<CollapsibleDrawer*>(QStringLiteral("codeOutputDrawer"));
	auto* codeSidebar = shell.findChild<StudioSidebar*>(QStringLiteral("codeSideTabs"));
	auto* codeCaret = shell.findChild<QToolButton*>(QStringLiteral("codeCaretReadout"));
	const double codeRatio = areaRatio(codeEditor, &shell);
	expect(codeDrawer && !codeDrawer->isExpanded(), "Code output drawer starts collapsed with zero problems");
	expect(codeSidebar != nullptr, "Code leading panel uses foldable StudioSidebar");
	expect(codeCaret && shell.statusBar() && shell.statusBar()->isAncestorOf(codeCaret),
		"Code status readouts are hosted in the shell QStatusBar");
	expect(codeRatio >= 0.50, "Code editor area >= 50% at 1440x900",
		QStringLiteral("ratio=%1%").arg(codeRatio * 100.0, 0, 'f', 1));

	// 5. Materials workbench layout budget & flattened navigation
	shell.findChild<QAction*>(QStringLiteral("shell.mode.shaders"))->trigger();
	settle(10);
	auto* propPanel = shell.findChild<MaterialPropertyPanel*>();
	auto* shaderSwitcher = shell.findChild<SegmentedControl*>(QStringLiteral("shaderPageSwitcher"));
	auto* shaderTabs = shell.findChild<QTabWidget*>(QStringLiteral("shaderPageTabs"));
	auto* matLibSidebar = shell.findChild<StudioSidebar*>(QStringLiteral("materialLibrarySidebar"));
	expect(propPanel && !propPanel->isVisible(), "MaterialPropertyPanel hides when no node is selected");
	expect(shaderSwitcher != nullptr && shaderTabs && shaderTabs->tabBar()->isHidden(),
		"Materials uses PageHeader SegmentedControl instead of double top tab bars");
	expect(matLibSidebar != nullptr, "Materials library wraps inside a foldable StudioSidebar");

	// 6. Packages toolbar overflow & foldable inspector
	shell.findChild<QAction*>(QStringLiteral("shell.mode.packages"))->trigger();
	settle(10);
	auto* saveAsBtn = shell.findChild<QToolButton*>(QStringLiteral("packageSaveAsButton"));
	auto* pkgSidebar = shell.findChild<StudioSidebar*>(QStringLiteral("packageTrailingSidebar"));
	expect(saveAsBtn && saveAsBtn->isVisible(), "Packages Save As stays visible without overflow at 1440x900");
	expect(!hasVisibleOverflowChevron(shell.centralWidget(), &offender), "no Packages toolbar overflow at 1440x900", offender);
	expect(pkgSidebar && pkgSidebar->currentPageId() == QStringLiteral("preview"), "Packages inspector leads with Preview tab");

	// 7. Models viewport gizmo & zero overflow
	shell.findChild<QAction*>(QStringLiteral("shell.mode.models"))->trigger();
	settle(10);
	auto* modelView = shell.findChild<ModelViewport*>(QStringLiteral("modelViewport"));
	expect(modelView && modelView->showOrientationGizmo(), "Model browser viewport enables 3D orientation gizmo");
	expect(!hasVisibleOverflowChevron(shell.centralWidget(), &offender), "no Models toolbar overflow at 1440x900", offender);

	// 8. Textures & Audio foldable sidebars
	shell.findChild<QAction*>(QStringLiteral("shell.mode.textures"))->trigger();
	settle(8);
	expect(shell.findChild<StudioSidebar*>(QStringLiteral("textureTrailingSidebar")) != nullptr, "Textures uses foldable StudioSidebar");
	auto* textureState = shell.findChild<QWidget*>(QStringLiteral("textureBrowserState"));
	expect(textureState && textureState->property("suppressPlaceholders").toBool(), "Textures LoadingPane suppresses skeleton placeholders");
	shell.findChild<QAction*>(QStringLiteral("shell.mode.audio"))->trigger();
	settle(8);
	expect(shell.findChild<StudioSidebar*>(QStringLiteral("audioTrailingSidebar")) != nullptr, "Audio browser uses foldable StudioSidebar");

	// 9. Build page toolbar scoping, collapsed raw details & Workspace/Docks/Settings checks
	shell.findChild<QAction*>(QStringLiteral("shell.mode.build"))->trigger();
	settle(8);
	auto* buildTabs = shell.findChild<QTabWidget*>(QStringLiteral("buildSections"));
	auto* buildInput = shell.findChild<QLineEdit*>(QStringLiteral("buildPipelineInput"));
	auto* buildRawDrawer = shell.findChild<CollapsibleDrawer*>(QStringLiteral("buildRawDetailsDrawer"));
	auto* buildSummaryCard = shell.findChild<QFrame*>(QStringLiteral("stageSummaryCard"));
	auto* workspaceDrawer = shell.findChild<CollapsibleDrawer*>(QStringLiteral("workspaceDetailsDrawer"));
	auto* workspaceAiDrawer = shell.findChild<CollapsibleDrawer*>(QStringLiteral("workspaceAiDrawer"));
	auto* activityDrawer = shell.findChild<CollapsibleDrawer*>(QStringLiteral("activityDetailsDrawer"));
	auto* inspectorDrawer = shell.findChild<CollapsibleDrawer*>(QStringLiteral("inspectorDetailsDrawer"));
	auto* texRecoveryPrefs = shell.findChild<QWidget*>(QStringLiteral("textureRecoveryPreferences"));
	auto* settingsSplit = shell.findChild<QSplitter*>(QStringLiteral("settingsWorkbench"));
	expect(buildTabs && buildInput && buildInput->isVisible(), "Build pipeline input visible on Pipeline tab");
	expect(buildSummaryCard && buildRawDrawer && !buildRawDrawer->isExpanded(), "Build shows summary card with raw details collapsed");
	expect(workspaceDrawer && !workspaceDrawer->isExpanded() && workspaceDrawer->property("cardDrawer").toBool(),
		"Workspace Details drawer starts collapsed with card styling");
	expect(workspaceAiDrawer && !workspaceAiDrawer->isExpanded() && workspaceAiDrawer->property("cardDrawer").toBool(),
		"Workspace Assistant Proposals drawer starts collapsed with card styling");
	expect(activityDrawer && !activityDrawer->isExpanded(), "Activity dock details drawer starts collapsed");
	expect(inspectorDrawer && !inspectorDrawer->isExpanded(), "Inspector dock raw diagnostics drawer starts collapsed");
	expect(texRecoveryPrefs != nullptr && settingsSplit != nullptr, "Settings exposes Texture Recovery and resizable splitter");
	if (buildTabs && buildInput) {
		buildTabs->setCurrentIndex(1);
		settle();
		expect(!buildInput->isVisible(), "Build pipeline toolbar hidden on Toolchain tab");
		buildTabs->setCurrentIndex(2);
		settle();
		expect(!buildInput->isVisible(), "Build pipeline toolbar hidden on Launch tab");
		buildTabs->setCurrentIndex(0);
		settle();
	}

	// 9b. Streamlined Workspace module checks (balanced jump tiles, readiness banner, context popover, activity switcher)
	const QString captureRoot = qEnvironmentVariable("SLOPSTUDIO_TEST_CAPTURE_ROOT");
	const auto captureFrame = [&](const QString& fileName) {
		if (captureRoot.isEmpty()) {
			return;
		}
		QDir().mkpath(captureRoot);
		settle(6);
		shell.grab().save(QDir(captureRoot).filePath(fileName));
	};
	shell.findChild<QAction*>(QStringLiteral("shell.mode.workspace"))->trigger();
	settle(10);
	auto* workspaceBanner = shell.findChild<WorkspaceHealthBanner*>(QStringLiteral("workspaceHealthBanner"));
	auto* workspacePill = shell.findChild<QToolButton*>(QStringLiteral("workspaceContextPill"));
	auto* workspacePopover = shell.findChild<StudioPopover*>(QStringLiteral("workspaceContextPopover"));
	auto* workspaceTiles = shell.findChild<QWidget*>(QStringLiteral("workspaceTiles"));
	auto* workspaceActivitySwitcher = shell.findChild<SegmentedControl*>(QStringLiteral("workspaceActivityViewSwitcher"));
	auto* workspaceActivityStack = shell.findChild<QStackedWidget*>(QStringLiteral("workspaceActivityStack"));
	expect(workspaceBanner && workspaceBanner->isVisible(), "Workspace readiness banner is visible");
	expect(workspacePill && workspacePill->isVisible() && workspacePopover, "Workspace context pill and popover exist");
	if (workspacePill && workspacePopover) {
		workspacePill->click();
		settle();
		expect(workspacePopover->isVisible(), "Workspace context pill opens non-blocking popover");
		workspacePopover->hide();
		settle();
	}
	if (workspaceTiles) {
		const auto tileButtons = workspaceTiles->findChildren<QAbstractButton*>(QStringLiteral("navigationTile"));
		QSet<int> tileRows;
		int activeTiles = 0;
		for (const QAbstractButton* button : tileButtons) {
			tileRows.insert(button->y());
			if (const auto* tile = dynamic_cast<const NavigationTile*>(button); tile && tile->isActiveContent()) {
				++activeTiles;
			}
		}
		expect(tileButtons.size() == 9, "Workspace shows all 9 work-surface jump tiles", QStringLiteral("count=%1").arg(tileButtons.size()));
		expect(tileRows.size() == 2, "Workspace jump tiles balance cleanly into 2 rows at 1440x900 (no orphan row)",
			QStringLiteral("rows=%1").arg(tileRows.size()));
		expect(activeTiles >= 3, "Workspace jump tiles highlight surfaces holding active content",
			QStringLiteral("active=%1").arg(activeTiles));
	}
	if (workspaceActivitySwitcher && workspaceActivityStack) {
		expect(workspaceActivityStack->currentIndex() == 0, "Workspace Recent Activity defaults to Chart view");
		if (QToolButton* logBtn = workspaceActivitySwitcher->buttonForId(1)) {
			logBtn->click();
			settle();
		}
		expect(workspaceActivityStack->currentIndex() == 1, "Workspace Recent Activity header switcher toggles to Event Log");
		if (QToolButton* chartBtn = workspaceActivitySwitcher->buttonForId(0)) {
			chartBtn->click();
			settle();
		}
		expect(workspaceActivityStack->currentIndex() == 0, "Workspace Recent Activity header switcher toggles back to Chart");
	}
	expect(!hasVisibleOverflowChevron(shell.centralWidget(), &offender), "no Workspace toolbar overflow at 1440x900", offender);
	captureFrame(QStringLiteral("workspace-dark-1440.png"));

	shell.resize(1280, 720);
	settle(10);
	if (workspaceTiles) {
		QSet<int> tileRows1280;
		for (const QAbstractButton* button : workspaceTiles->findChildren<QAbstractButton*>(QStringLiteral("navigationTile"))) {
			tileRows1280.insert(button->y());
		}
		expect(tileRows1280.size() == 2, "Workspace jump tiles stay balanced in 2 rows at 1280x720",
			QStringLiteral("rows=%1").arg(tileRows1280.size()));
	}
	bool releaseMetaPreserved = false;
	for (const QLabel* label : shell.findChildren<QLabel*>(QStringLiteral("cardMeta"))) {
		if (label->accessibleName() == QLatin1String("Release summary")) {
			releaseMetaPreserved = !label->text().trimmed().isEmpty();
			break;
		}
	}
	expect(releaseMetaPreserved, "Releases card meta summary survives resize to 1280x720");
	captureFrame(QStringLiteral("workspace-dark-1280.png"));

	shell.resize(1440, 900);
	settings.setTheme(StudioTheme::Light);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Light, UiDensity::Standard, 100));
	settle(10);
	captureFrame(QStringLiteral("workspace-light-1440.png"));

	settings.setTheme(StudioTheme::HighContrastDark);
	settings.setTextScalePercent(150);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::HighContrastDark, UiDensity::Standard, 150));
	settle(10);
	captureFrame(QStringLiteral("workspace-hc150-1440.png"));

	// 10. 200% High Contrast RTL resilience check
	settings.setTheme(StudioTheme::HighContrastDark);
	settings.setTextScalePercent(200);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::HighContrastDark, UiDensity::Standard, 200));
	shell.setLayoutDirection(Qt::RightToLeft);
	shell.resize(2000, 1200);
	settle(10);
	captureFrame(QStringLiteral("workspace-hc200-rtl.png"));
	shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))->trigger();
	settle(10);
	expect(mapViews && mapViews->width() >= 400 && mapViews->height() >= 400, "Levels viewport remains usable at 200% High Contrast RTL");

	if (g_ok) {
		std::cout << "Studio layout budget UI smoke test passed.\n";
	}
	return g_ok ? 0 : 1;
}
