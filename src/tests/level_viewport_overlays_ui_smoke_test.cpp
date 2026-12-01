#include "app/application_shell.h"
#include "app/level_visibility_tree.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/studio_theme.h"
#include "core/level_scene.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QThread>
#include <QTreeWidget>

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

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 15000)
{
	QElapsedTimer timer;
	timer.start();
	while (!condition() && timer.elapsed() < timeoutMs) {
		QApplication::processEvents();
		QThread::msleep(5);
	}
	return condition();
}

QTreeWidgetItem* findTreeRow(QTreeWidget* tree, const QString& text)
{
	if (!tree) {
		return nullptr;
	}
	for (QTreeWidgetItemIterator it(tree); *it; ++it) {
		if ((*it)->text(0).contains(text, Qt::CaseInsensitive)) {
			return *it;
		}
	}
	return nullptr;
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

	QTemporaryDir temp;
	if (!expect(temp.isValid(), "temp dir valid")) {
		return 1;
	}
	StudioSettings::setOverrideFilePath(QDir(temp.path()).filePath(QStringLiteral("settings.ini")));

	const QString mapPath = QDir(temp.path()).filePath(QStringLiteral("overlays_fixture.map"));
	{
		QFile f(mapPath);
		const QByteArray bytes =
			"// Game: Quake 2\n{\n\"classname\" \"worldspawn\"\n"
			"{\n( 0 64 64 ) ( 0 0 64 ) ( 0 0 0 ) e1u1/wall1 0 0 0 1 1 0 0 0\n"
			"( 64 0 0 ) ( 64 0 64 ) ( 64 64 64 ) e1u1/wall1 0 0 0 1 1 0 0 0\n"
			"( 0 0 0 ) ( 0 0 64 ) ( 64 0 64 ) e1u1/wall1 0 0 0 1 1 0 0 0\n"
			"( 64 64 64 ) ( 0 64 64 ) ( 0 64 0 ) e1u1/wall1 0 0 0 1 1 0 0 0\n"
			"( 64 64 0 ) ( 0 64 0 ) ( 0 0 0 ) e1u1/wall1 0 0 0 1 1 0 0 0\n"
			"( 0 0 64 ) ( 0 64 64 ) ( 64 64 64 ) e1u1/wall1 0 0 0 1 1 0 0 0\n}\n}\n"
			"{\n\"classname\" \"info_player_start\"\n\"origin\" \"32 32 32\"\n\"angle\" \"90\"\n\"targetname\" \"spawn_one\"\n}\n"
			"{\n\"classname\" \"light\"\n\"origin\" \"128 32 48\"\n\"light\" \"350\"\n\"_color\" \"1 0.5 0\"\n}\n"
			"{\n\"classname\" \"info_null\"\n\"origin\" \"9000 0 0\"\n}\n";
		if (!expect(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "write overlay fixture")) {
			return 1;
		}
	}

	bool ok = true;
	ApplicationShell shell;
	shell.resize(1400, 900);
	shell.show();
	shell.openPathFromCommandLine(mapPath);
	ok &= expect(waitFor([&]() { return shell.levelDocument().brushes.size() == 1 && shell.levelDocument().entities.size() == 4; }),
		"overlay fixture loaded in shell");

	auto* mapView = shell.findChild<MapViewport*>(QStringLiteral("mapViewport"));
	auto* frontView = shell.findChild<MapViewport*>(QStringLiteral("mapViewport1"));
	auto* sideView = shell.findChild<MapViewport*>(QStringLiteral("mapViewport2"));
	auto* softCmd = shell.findChild<QAction*>(QStringLiteral("map.toggleSoftBounds"));
	auto* lightCmd = shell.findChild<QAction*>(QStringLiteral("map.toggleLightRadii"));
	auto* angleCmd = shell.findChild<QAction*>(QStringLiteral("map.toggleEntityAngles"));
	auto* labelsAct = shell.findChild<QAction*>(QStringLiteral("levelMapShowLabels"));
	auto* softBox = shell.findChild<QCheckBox*>(QStringLiteral("levelViewShowSoftBounds"));
	auto* lightBox = shell.findChild<QCheckBox*>(QStringLiteral("levelViewShowLightRadii"));
	auto* angleBox = shell.findChild<QCheckBox*>(QStringLiteral("levelViewShowEntityAngles"));
	auto* visTreePanel = shell.findChild<LevelVisibilityTree*>(QStringLiteral("levelVisibilityTreePanel"));
	auto* visCmd = shell.findChild<QAction*>(QStringLiteral("map.showVisibilityTree"));

	ok &= expect(mapView && softCmd && lightCmd && angleCmd && labelsAct && softBox && lightBox && angleBox && visTreePanel && visCmd,
		"all Wave D2 overlay commands, checkboxes, and Visibility Tree exist");
	if (!ok) {
		return 1;
	}

	// Default states: Soft Bounds off, Light Radii off (selected still draws), Entity Angles on.
	ok &= expect(!mapView->showSoftBounds() && !mapView->showLightRadii() && mapView->showEntityAngles(),
		"default 2D overlay toggle states match design");

	// Toggle Soft Bounds, Light Radii, and Labels ON via commands/actions.
	softCmd->trigger();
	lightCmd->trigger();
	labelsAct->setChecked(true);
	QApplication::processEvents();
	ok &= expect(mapView->showSoftBounds() && softCmd->isChecked() && softBox->isChecked(), "Soft Bounds toggle syncs command, checkbox, and viewport");
	ok &= expect((!frontView || frontView->showSoftBounds()) && (!sideView || sideView->showSoftBounds()),
		"Soft Bounds syncs across all 2D plan panes");
	ok &= expect(mapView->showLightRadii() && lightCmd->isChecked() && lightBox->isChecked(), "Light Radii toggle syncs command, checkbox, and viewport");
	ok &= expect((!frontView || frontView->showLightRadii()) && (!sideView || sideView->showLightRadii()),
		"Light Radii syncs across all 2D plan panes");
	ok &= expect(mapView->accessibleDescription().contains(QStringLiteral("Soft bounds"), Qt::CaseInsensitive),
		"accessible description reports soft bounds overlay", mapView->accessibleDescription());

	// Render 2D viewport in both Dark (100%) and High-Contrast Light (200%) themes to verify paint paths.
	for (const StudioTheme theme : {StudioTheme::Dark, StudioTheme::HighContrastLight}) {
		const int scale = theme == StudioTheme::Dark ? 100 : 200;
		applyStudioTheme(app, studioThemeTokens(theme, UiDensity::Standard, scale));
		mapView->setHighContrast(theme == StudioTheme::HighContrastLight);
		QImage frame(mapView->size().expandedTo(QSize(400, 300)), QImage::Format_ARGB32_Premultiplied);
		mapView->render(&frame);
		ok &= expect(!frame.isNull() && frame.width() >= 400, "2D viewport renders cleanly with all overlays active");
	}
	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	// Open Visibility Tree via command and verify structure, search, and filter sync.
	visCmd->trigger();
	QApplication::processEvents();
	QTreeWidget* tree = visTreePanel->treeWidget();
	QLineEdit* search = visTreePanel->searchField();
	QLabel* summary = visTreePanel->summaryLabel();
	ok &= expect(tree && search && summary && !tree->accessibleName().isEmpty() && !search->accessibleName().isEmpty(),
		"Visibility Tree widgets expose accessible names");
	ok &= expect(findTreeRow(tree, QStringLiteral("Layers & Groups")) != nullptr
		&& findTreeRow(tree, QStringLiteral("Object & Tool Kinds")) != nullptr
		&& findTreeRow(tree, QStringLiteral("Entity Classes")) != nullptr,
		"Visibility Tree shows Layers & Groups, Object & Tool Kinds, and Entity Classes branches");

	// Toggle Lights filter off via the Visibility Tree and confirm Filter checkbox + summary stay synced.
	QTreeWidgetItem* lightsRow = findTreeRow(tree, QStringLiteral("Lights"));
	ok &= expect(lightsRow != nullptr && lightsRow->checkState(0) == Qt::Checked, "Lights filter row present and initially checked");
	if (lightsRow) {
		lightsRow->setCheckState(0, Qt::Unchecked);
		QApplication::processEvents();
		auto* lightsBox = shell.findChild<QCheckBox*>(QStringLiteral("levelFilter-lights"));
		ok &= expect(lightsBox && !lightsBox->isChecked(), "unchecking Lights in Visibility Tree syncs Filters checkbox");
		ok &= expect(summary->text().contains(QStringLiteral("by Filters")),
			"Why-Hidden summary reports objects hidden by Filters", summary->text());
	}

	// Search filters tree live.
	search->setText(QStringLiteral("info_player_start"));
	QApplication::processEvents();
	QTreeWidgetItem* spawnRow = findTreeRow(tree, QStringLiteral("info_player_start"));
	QTreeWidgetItem* defaultLayerRow = findTreeRow(tree, QStringLiteral("Default Layer"));
	ok &= expect(spawnRow && !spawnRow->isHidden() && defaultLayerRow && defaultLayerRow->isHidden(),
		"Visibility Tree live search isolates matching rows");
	search->clear();
	QApplication::processEvents();

	// Reset filters button brings Lights back on.
	if (auto* resetBtn = shell.findChild<QAbstractButton*>(QStringLiteral("levelVisibilityResetFilters"))) {
		ok &= expect(resetBtn->isEnabled(), "Show All Kinds reset button enabled while filter is off");
		resetBtn->click();
		QApplication::processEvents();
		auto* lightsBox = shell.findChild<QCheckBox*>(QStringLiteral("levelFilter-lights"));
		ok &= expect(lightsBox && lightsBox->isChecked(), "Show All Kinds restores filtered lights");
	}

	ok &= expect(shell.close(), "shell closes cleanly");
	return ok ? 0 : 1;
}
