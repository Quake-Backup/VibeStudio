// View > Show Grid Coordinates and Show Block Grid: the Levels view bar's
// Show > Grid Coordinates and Show > Block Grid as bindable, checkable
// commands. The Show menu items own the saved choices (with the rest of the
// Show menu, in the shell layout state); the commands trigger them, follow
// their check marks and say in the status bar what is now drawn. They change
// only the picture: the map, its undo history, the selection, scene locks,
// hidden objects and the open group are untouched.
//
// Workflow reference: NRC ShowCoordinatesToggle and ShowBlocksToggle in
// radiant/xywindow.cpp at 449778b3 (GPL-2.0-or-later). Original Qt
// implementation; see docs/CREDITS.md.

#include "app/application_shell.h"
#include "app/studio_actions.h"
#include "core/level_block_grid.h"

#include <QAction>
#include <QStatusBar>

#include <utility>

namespace slopstudio {

void ApplicationShell::registerLevelGridOverlayCommands()
{
	if (!m_commands) {
		return;
	}
	const auto add = [this](const QString& id, const QString& label, const QString& tip, QAction* ApplicationShell::*toggle) {
		StudioCommandRegistration command;
		command.commandId = id;
		command.group = StudioCommandGroup::View;
		command.label = label;
		command.statusTip = tip;
		command.iconName = QStringLiteral("grid");
		command.checkable = true;
		command.handler = [this, toggle]() { toggleLevelGridOverlay(this->*toggle); };
		m_commands->registerCommand(command);
	};
	add(QStringLiteral("map.toggleGridCoordinates"), tr("Show Grid Coordinates"),
		tr("Label the grid lines with their coordinates along the bottom and leading edges of the 2D views, clear of the status tags."),
		&ApplicationShell::m_levelMapShowCoordinates);
	add(QStringLiteral("map.toggleBlockGrid"), tr("Show Block Grid"),
		tr("Draw dashed lines in the 2D views where the compiler splits the world into blocks, from worldspawn _blocksize (1024 units by default)."),
		&ApplicationShell::m_levelMapShowBlockGrid);
	add(QStringLiteral("map.toggleSoftBounds"), tr("Show Soft Map Bounds"),
		tr("Draw the map's active soft bounds box in the 2D views and 3D camera, highlighted when objects extend outside it."),
		&ApplicationShell::m_levelMapShowSoftBounds);
	add(QStringLiteral("map.toggleLightRadii"), tr("Show All Light Radii"),
		tr("Draw falloff rings around every visible Quake-family light in the 2D views and 3D camera. Selected lights show their radius either way."),
		&ApplicationShell::m_levelMapShowLightRadii);
	add(QStringLiteral("map.toggleEntityAngles"), tr("Show Entity Angles"),
		tr("Draw facing direction arrows on point entities in the 2D views and on selected entities in the 3D camera."),
		&ApplicationShell::m_levelMapShowEntityAngles);
	refreshLevelGridOverlayCommands();
}

void ApplicationShell::refreshLevelGridOverlayCommands()
{
	if (!m_commands) {
		return;
	}
	// Doom maps have no compiler block grid; coordinates suit every map and,
	// like Show Grid, can be chosen before one is open.
	const bool notDoom = m_levelMapDocument.format != LevelMapFormat::DoomWad;
	m_commands->setEnabled(QStringLiteral("map.toggleGridCoordinates"), true);
	m_commands->setEnabled(QStringLiteral("map.toggleBlockGrid"), notDoom);
	m_commands->setEnabled(QStringLiteral("map.toggleSoftBounds"), notDoom);
	m_commands->setEnabled(QStringLiteral("map.toggleLightRadii"), notDoom);
	m_commands->setEnabled(QStringLiteral("map.toggleEntityAngles"), notDoom);
	const std::pair<const char*, QAction*> checks[] = {
		{"map.toggleGridCoordinates", m_levelMapShowCoordinates},
		{"map.toggleBlockGrid", m_levelMapShowBlockGrid},
		{"map.toggleSoftBounds", m_levelMapShowSoftBounds},
		{"map.toggleLightRadii", m_levelMapShowLightRadii},
		{"map.toggleEntityAngles", m_levelMapShowEntityAngles},
	};
	for (const auto& [id, toggle] : checks) {
		QAction* command = m_commands->action(QString::fromLatin1(id));
		if (command && toggle && command->isChecked() != toggle->isChecked()) {
			command->setChecked(toggle->isChecked());
		}
	}
}

void ApplicationShell::toggleLevelGridOverlay(QAction* toggle)
{
	if (!toggle) {
		return;
	}
	// The Show menu item saves the choice, redraws the views and moves the
	// command's check mark (refreshLevelGridOverlayCommands()).
	toggle->trigger();
	refreshLevelGridOverlayCommands();
	QString message;
	if (toggle == m_levelMapShowCoordinates) {
		message = toggle->isChecked() ? tr("Grid coordinates on: the 2D views label their grid lines.") : tr("Grid coordinates off.");
	} else if (toggle == m_levelMapShowSoftBounds) {
		message = toggle->isChecked() ? tr("Soft map bounds overlay on.") : tr("Soft map bounds overlay off.");
	} else if (toggle == m_levelMapShowLightRadii) {
		message = toggle->isChecked() ? tr("Showing all light radii.") : tr("Light radii shown for selected lights only.");
	} else if (toggle == m_levelMapShowEntityAngles) {
		message = toggle->isChecked() ? tr("Entity facing arrows on.") : tr("Entity facing arrows off.");
	} else if (!toggle->isChecked()) {
		message = tr("Block grid off.");
	} else if (!levelMapHasBlockGrid(m_levelMapDocument)) {
		message = tr("Block grid on: it is drawn on Quake-family maps.");
	} else {
		const LevelMapBlockSize blocks = levelMapBlockSize(m_levelMapDocument);
		message = blocks.anyAxis()
			? tr("Block grid on: blocks of %1 units, from %2.").arg(levelBlockSizeText(blocks), levelBlockSizeSourceText(blocks))
			: tr("Block grid on, but %1 leaves every axis unsplit, so there are no block lines to draw.").arg(levelBlockSizeSourceText(blocks));
		if (m_levelMapDocument.format == LevelMapFormat::QuakeMap) {
			message += QLatin1Char(' ')
				+ tr("q3map2-family compilers such as SlopMap3 split the world on this grid; Quake and Quake II compilers such as SlopMap2 do not.");
		}
	}
	statusBar()->showMessage(message, 6000);
}

} // namespace slopstudio
