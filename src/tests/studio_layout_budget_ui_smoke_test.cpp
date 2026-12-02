#include "app/application_shell.h"
#include "app/material_property_panel.h"
#include "app/model_viewport.h"
#include "app/studio_sidebar.h"
#include "app/studio_theme.h"
#include "app/studio_widgets.h"
#include "app/ui_primitives.h"
#include "core/level_map.h"
#include "core/studio_settings.h"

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
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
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
	const double codeRatio = areaRatio(codeEditor, &shell);
	expect(codeDrawer && !codeDrawer->isExpanded(), "Code output drawer starts collapsed with zero problems");
	expect(codeSidebar != nullptr, "Code leading panel uses foldable StudioSidebar");
	expect(codeRatio >= 0.50, "Code editor area >= 50% at 1440x900",
		QStringLiteral("ratio=%1%").arg(codeRatio * 100.0, 0, 'f', 1));

	// 5. Materials workbench layout budget
	shell.findChild<QAction*>(QStringLiteral("shell.mode.shaders"))->trigger();
	settle(10);
	auto* propPanel = shell.findChild<MaterialPropertyPanel*>();
	expect(propPanel && !propPanel->isVisible(), "MaterialPropertyPanel hides when no node is selected");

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

	// 9. Build page toolbar scoping
	shell.findChild<QAction*>(QStringLiteral("shell.mode.build"))->trigger();
	settle(8);
	auto* buildTabs = shell.findChild<QTabWidget*>(QStringLiteral("buildSections"));
	auto* buildInput = shell.findChild<QLineEdit*>(QStringLiteral("buildPipelineInput"));
	expect(buildTabs && buildInput && buildInput->isVisible(), "Build pipeline input visible on Pipeline tab");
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

	// 10. 200% High Contrast RTL resilience check
	settings.setTheme(StudioTheme::HighContrastDark);
	settings.setTextScalePercent(200);
	settings.sync();
	applyStudioTheme(app, studioThemeTokens(StudioTheme::HighContrastDark, UiDensity::Standard, 200));
	shell.setLayoutDirection(Qt::RightToLeft);
	shell.resize(2000, 1200);
	shell.findChild<QAction*>(QStringLiteral("shell.mode.levels"))->trigger();
	settle(10);
	expect(mapViews && mapViews->width() >= 400 && mapViews->height() >= 400, "Levels viewport remains usable at 200% High Contrast RTL");

	if (g_ok) {
		std::cout << "Studio layout budget UI smoke test passed.\n";
	}
	return g_ok ? 0 : 1;
}
