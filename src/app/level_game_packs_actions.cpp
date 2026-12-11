// Level editor Game & Mod Pack orchestration: active pack auto-detection and
// manual selection, Map sidebar Game & Mod Pack section, document bar badge,
// Pack Browser dialog launch, custom pack import, and `_tb_mod` sync.

#include "app/application_shell.h"

#include "app/level_game_packs_dialog.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_sidebar.h"
#include "core/level_game_packs.h"
#include "core/level_map_inspector.h"
#include "core/project_manifest.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr int kPackComboIdRole = Qt::UserRole;
constexpr int kModRowIdRole = Qt::UserRole;

QString shortEngineTag(GameEngineFamily family)
{
	switch (family) {
	case GameEngineFamily::IdTech1:
		return QStringLiteral("idTech 1");
	case GameEngineFamily::IdTech2:
		return QStringLiteral("idTech 2");
	case GameEngineFamily::IdTech3:
		return QStringLiteral("idTech 3");
	case GameEngineFamily::IdTech4:
		return QStringLiteral("idTech 4");
	case GameEngineFamily::Unknown:
		break;
	}
	return QStringLiteral("Custom");
}

} // namespace

void ApplicationShell::registerLevelGamePackCommands()
{
	if (!m_commands) {
		return;
	}
	StudioCommandRegistration command;
	command.commandId = QStringLiteral("map.gamePacks");
	command.label = tr("Game & Mod Packs…");
	command.group = StudioCommandGroup::Tools;
	command.menuSection = tr("Level Editor");
	command.iconName = QStringLiteral("gamepad");
	command.statusTip = tr("Browse idTech 1-4 game packs and compatible mod packs, inspect entities, things, specials, flags and smart tags, or import/export custom packs.");
	command.handler = [this]() {
		setMode(StudioMode::Levels);
		openLevelGamePacksDialog();
	};
	m_commands->registerCommand(command);
}

void ApplicationShell::buildLevelGamePackSection(SidebarPage* page)
{
	auto* panel = new QWidget;
	panel->setObjectName(QStringLiteral("levelMapGamePackPanel"));
	auto* layout = new QVBoxLayout(panel);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(6);

	m_levelMapGamePackCombo = new QComboBox;
	m_levelMapGamePackCombo->setObjectName(QStringLiteral("levelMapGamePackCombo"));
	m_levelMapGamePackCombo->setAccessibleName(tr("Active game pack"));
	m_levelMapGamePackCombo->setAccessibleDescription(tr("Select Auto-detect or an idTech 1-4 game pack for entity definitions, things, specials, flags, and smart tags."));
	m_levelMapGamePackCombo->setToolTip(tr("Choose Auto-detect or a specific idTech 1-4 game pack."));
	m_levelMapGamePackCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_levelMapGamePackCombo->setMinimumContentsLength(14);
	layout->addWidget(m_levelMapGamePackCombo);

	m_levelMapGamePackSummary = new QLabel(tr("Auto-detecting game pack from open map."));
	m_levelMapGamePackSummary->setObjectName(QStringLiteral("moduleMeta"));
	m_levelMapGamePackSummary->setAccessibleName(tr("Active game and mod pack summary"));
	m_levelMapGamePackSummary->setWordWrap(true);
	layout->addWidget(m_levelMapGamePackSummary);

	auto* modsCaption = new QLabel(tr("Compatible mod packs"));
	modsCaption->setObjectName(QStringLiteral("levelMapModPacksCaption"));
	layout->addWidget(modsCaption);

	m_levelMapModPackList = new QListWidget;
	m_levelMapModPackList->setObjectName(QStringLiteral("levelMapModPackList"));
	m_levelMapModPackList->setAccessibleName(tr("Compatible mod packs"));
	m_levelMapModPackList->setAccessibleDescription(tr("Check mod packs to layer their entities, things, specials, smart tags, and compiler flags onto the active game pack."));
	m_levelMapModPackList->setAlternatingRowColors(true);
	m_levelMapModPackList->setWordWrap(true);
	m_levelMapModPackList->setResizeMode(QListView::Adjust);
	m_levelMapModPackList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_levelMapModPackList->setTextElideMode(Qt::ElideNone);
	m_levelMapModPackList->setMinimumHeight(68);
	m_levelMapModPackList->setMaximumHeight(168);
	modsCaption->setBuddy(m_levelMapModPackList);
	layout->addWidget(m_levelMapModPackList);

	connect(m_levelMapGamePackCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
		if (m_updatingLevelPackControls || index < 0) {
			return;
		}
		const QString chosenId = m_levelMapGamePackCombo->itemData(index, kPackComboIdRole).toString();
		if (chosenId.isEmpty()) {
			m_levelPackAutoDetect = true;
			m_levelGamePackId.clear();
			m_levelModPackIds.clear();
			refreshActiveLevelPack(true);
			refreshLevelMapWorkbench();
			statusBar()->showMessage(tr("Game pack set to automatic detection."), 4000);
			return;
		}
		setActiveLevelGamePack(chosenId, {}, false, true);
	});

	connect(m_levelMapModPackList, &QListWidget::itemChanged, this, [this](QListWidgetItem*) {
		if (m_updatingLevelPackControls || !m_activeLevelPack.valid) {
			return;
		}
		QStringList checked;
		for (int row = 0; row < m_levelMapModPackList->count(); ++row) {
			const QListWidgetItem* item = m_levelMapModPackList->item(row);
			if (item && item->checkState() == Qt::Checked) {
				const QString id = item->data(kModRowIdRole).toString();
				if (!id.isEmpty()) {
					checked << id;
				}
			}
		}
		setActiveLevelGamePack(m_activeLevelPack.game.id, checked, false, true);
	});

	SidebarSection* section = addLevelSidebarSection(page, QStringLiteral("map.gamePack"), tr("Game & Mod Pack"), panel, 0, true);
	auto* browse = section->addHeaderButton(QStringLiteral("gamepad"), tr("Browse Packs…"),
		tr("Open the Game & Mod Packs browser to search all idTech 1-4 packs, preview entities, specials and smart tags, or import/export packs."));
	browse->setObjectName(QStringLiteral("levelMapGamePackBrowse"));
	connect(browse, &QToolButton::clicked, this, [this]() { openLevelGamePacksDialog(); });

	auto* importBtn = section->addHeaderButton(QStringLiteral("import"), tr("Import Pack…"),
		tr("Import a custom .sloppack.json or TrenchBroom GameConfig.cfg pack."));
	importBtn->setObjectName(QStringLiteral("levelMapGamePackImport"));
	connect(importBtn, &QToolButton::clicked, this, [this]() { importCustomLevelPackFromUi(); });

	m_levelMapSyncModsButton = section->addHeaderButton(QStringLiteral("layers"), tr("Sync _tb_mod"),
		tr("Write the active mod packs' directories into the map's _tb_mod worldspawn key in one undo step."));
	m_levelMapSyncModsButton->setObjectName(QStringLiteral("levelMapGamePackSyncMods"));
	connect(m_levelMapSyncModsButton, &QToolButton::clicked, this, [this]() { syncActiveLevelPackModsToMap(); });

	refreshLevelGamePackControls();
}

void ApplicationShell::refreshActiveLevelPack(bool forceReloadDefinitions)
{
	QString projectGameKey;
	QString projectPackId;
	QStringList projectModIds;
	if (m_activeManagedWorkspace) {
		projectGameKey = m_activeManagedWorkspace->gameKey;
		projectPackId = m_activeManagedWorkspace->gamePackId;
		projectModIds = m_activeManagedWorkspace->modPackIds;
	} else {
		const QString projectPath = m_settings.currentProjectPath();
		if (!projectPath.isEmpty()) {
			ProjectManifest manifest;
			if (loadProjectManifest(projectPath, &manifest)) {
				projectGameKey = manifest.gameKey;
				projectPackId = projectLevelGamePackId(manifest);
				projectModIds = projectLevelModPackIds(manifest);
			}
		}
	}
	QString installGameKey;
	GameInstallationProfile installation;
	if (selectedGameInstallation(&installation)) {
		installGameKey = installation.gameKey;
	}

	QString targetGameId = m_levelGamePackId;
	QStringList targetModIds = m_levelModPackIds;
	QString reason;

	if (m_levelPackAutoDetect) {
		if (m_levelMapDocument.format != LevelMapFormat::Unknown) {
			const LevelPackDetectionResult detected = detectLevelGamePackForMap(m_levelMapDocument, projectGameKey, installGameKey);
			targetGameId = detected.gamePackId;
			targetModIds = detected.modPackIds;
			reason = detected.reason;
			// If the active workspace or project specifies compatible mods for the detected game, include them.
			if (!projectModIds.isEmpty() && (projectPackId.isEmpty() || projectPackId.compare(targetGameId, Qt::CaseInsensitive) == 0)) {
				for (const QString& modId : std::as_const(projectModIds)) {
					if (!targetModIds.contains(modId, Qt::CaseInsensitive)) {
						targetModIds << modId;
					}
				}
				if (m_activeManagedWorkspace) {
					reason = tr("Inherited from workspace %1.").arg(m_activeManagedWorkspace->name);
				}
			}
		} else if (!projectPackId.isEmpty()) {
			targetGameId = projectPackId;
			targetModIds = projectModIds;
			reason = m_activeManagedWorkspace
				? tr("Inherited from workspace %1.").arg(m_activeManagedWorkspace->name)
				: tr("From project manifest.");
		} else if (!projectGameKey.isEmpty() || !installGameKey.isEmpty()) {
			const LevelPackDetectionResult detected = detectLevelGamePackForMap(m_levelMapDocument, projectGameKey, installGameKey);
			targetGameId = detected.gamePackId;
			targetModIds = detected.modPackIds;
			reason = detected.reason;
		} else {
			targetGameId = QStringLiteral("quake3");
			targetModIds.clear();
			reason = tr("Default pack (open a map to auto-detect).");
		}
	} else {
		reason = tr("Manually selected.");
	}

	const QString nextKey = QStringLiteral("%1|%2|%3|%4|%5")
								.arg(m_levelPackAutoDetect ? QStringLiteral("auto") : QStringLiteral("manual"), targetGameId,
									targetModIds.join(QLatin1Char(',')), QString::number(m_customLevelGamePacks.size()),
									QString::number(m_customLevelModPacks.size()));

	if (forceReloadDefinitions || nextKey != m_levelPackResolvedKey || !m_activeLevelPack.valid) {
		m_activeLevelPack = resolveLevelGamePack(targetGameId, targetModIds, m_customLevelGamePacks, m_customLevelModPacks);
		m_levelPackResolvedKey = nextKey;
		m_levelPackDetectionReason = reason;
		if (m_activeLevelPack.valid) {
			m_levelGamePackId = m_activeLevelPack.game.id;
			m_levelModPackIds = m_activeLevelPack.modIds();
		}
		if (forceReloadDefinitions) {
			m_entityDefinitionsBuiltinGame.clear();
			m_levelMapPaletteKey.clear();
		}
	} else {
		m_levelPackDetectionReason = reason;
	}

	refreshLevelGamePackControls();
}

void ApplicationShell::refreshLevelGamePackControls()
{
	const QScopedValueRollback<bool> guard(m_updatingLevelPackControls, true);

	if (m_levelMapPackButton) {
		const QString badge = m_activeLevelPack.valid ? m_activeLevelPack.badgeText() : tr("Game Pack");
		m_levelMapPackButton->setText(badge);
		QString tip = m_activeLevelPack.valid
			? tr("Active Game & Mod Pack: %1\n%2\nClick to browse, switch, or layer mod packs.")
				  .arg(m_activeLevelPack.compositeDisplayName(), m_levelPackDetectionReason)
			: tr("Browse and select idTech 1-4 game and mod packs.");
		m_levelMapPackButton->setToolTip(tip);
		m_levelMapPackButton->setAccessibleName(tr("Active game and mod pack: %1").arg(badge));
	}

	if (m_levelMapGamePackCombo) {
		const QSignalBlocker blocker(m_levelMapGamePackCombo);
		const int expectedCount = 1 + static_cast<int>(builtinLevelGamePacks().size() + m_customLevelGamePacks.size());
		if (m_levelMapGamePackCombo->count() != expectedCount) {
			m_levelMapGamePackCombo->clear();
			m_levelMapGamePackCombo->addItem(tr("Auto-detect"), QString());
			for (const LevelGamePack& pack : builtinLevelGamePacks()) {
				m_levelMapGamePackCombo->addItem(QStringLiteral("[%1] %2").arg(shortEngineTag(pack.engineFamily), pack.displayName), pack.id);
			}
			for (const LevelGamePack& pack : std::as_const(m_customLevelGamePacks)) {
				m_levelMapGamePackCombo->addItem(tr("[Custom] %1").arg(pack.displayName), pack.id);
			}
		}
		if (m_levelPackAutoDetect) {
			m_levelMapGamePackCombo->setCurrentIndex(0);
		} else {
			const int idx = m_levelMapGamePackCombo->findData(m_activeLevelPack.game.id, kPackComboIdRole);
			m_levelMapGamePackCombo->setCurrentIndex(idx >= 0 ? idx : 0);
		}
	}

	if (m_levelMapGamePackSummary) {
		if (!m_activeLevelPack.valid) {
			m_levelMapGamePackSummary->setText(tr("No active game pack resolved."));
		} else if (m_activeLevelPack.game.engineFamily == GameEngineFamily::IdTech1) {
			m_levelMapGamePackSummary->setText(tr("%1 (%2)\n%n thing(s), %3 line specials, %4 sector specials · %5",
				nullptr, static_cast<int>(m_activeLevelPack.doomThings.size()))
					.arg(m_activeLevelPack.compositeDisplayName(), levelPackMapDialectDisplayName(m_activeLevelPack.game.defaultDialect))
					.arg(m_activeLevelPack.doomLineSpecials.size())
					.arg(m_activeLevelPack.doomSectorSpecials.size())
					.arg(m_levelPackDetectionReason));
		} else {
			m_levelMapGamePackSummary->setText(tr("%1 (%2)\n%n class(es), %3 smart tags · %4",
				nullptr, static_cast<int>(m_activeLevelPack.entities.classes.size()))
					.arg(m_activeLevelPack.compositeDisplayName(), levelPackMapDialectDisplayName(m_activeLevelPack.game.defaultDialect))
					.arg(m_activeLevelPack.filterTags.tags.size())
					.arg(m_levelPackDetectionReason));
		}
	}

	if (m_levelMapModPackList) {
		const QSignalBlocker blocker(m_levelMapModPackList);
		m_levelMapModPackList->clear();
		if (m_activeLevelPack.valid) {
			const QVector<LevelModPack> mods = levelModPacksForGame(m_activeLevelPack.game.id, m_customLevelModPacks);
			const QStringList activeMods = m_activeLevelPack.modIds();
			for (const LevelModPack& mod : mods) {
				QString label = mod.displayName;
				if (!mod.modDirectory.isEmpty()) {
					label += QStringLiteral(" [%1]").arg(mod.modDirectory);
				}
				auto* item = new QListWidgetItem(label, m_levelMapModPackList);
				item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
				item->setData(kModRowIdRole, mod.id);
				item->setCheckState(activeMods.contains(mod.id, Qt::CaseInsensitive) ? Qt::Checked : Qt::Unchecked);
				item->setToolTip(mod.description.isEmpty() ? label : QStringLiteral("%1\n%2").arg(label, mod.description));
			}
			m_levelMapModPackList->setEnabled(!mods.isEmpty());
			if (mods.isEmpty()) {
				auto* none = new QListWidgetItem(tr("No built-in mod packs for this game."), m_levelMapModPackList);
				none->setFlags(Qt::NoItemFlags);
			}
		}
	}

	if (m_levelMapSyncModsButton) {
		const bool quakeFamily = m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map;
		m_levelMapSyncModsButton->setEnabled(quakeFamily && m_activeLevelPack.valid);
	}
	refreshLevelMapContextPill();
}

void ApplicationShell::setActiveLevelGamePack(const QString& gamePackId, const QStringList& modPackIds, bool syncMapMods, bool userChosen)
{
	m_levelPackAutoDetect = !userChosen;
	m_levelGamePackId = gamePackId.trimmed();
	m_levelModPackIds = modPackIds;
	refreshActiveLevelPack(true);

	if (syncMapMods && m_activeLevelPack.valid
		&& (m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map)) {
		syncActiveLevelPackModsToMap();
	}

	refreshLevelMapWorkbench();
	if (m_activeLevelPack.valid) {
		statusBar()->showMessage(tr("Active pack: %1.").arg(m_activeLevelPack.compositeDisplayName()), 5000);
	}
}

void ApplicationShell::openLevelGamePacksDialog()
{
	refreshActiveLevelPack(false);
	const bool quakeFamily = m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map;
	LevelGamePacksDialog dialog(m_activeLevelPack.valid ? m_activeLevelPack.game.id : QStringLiteral("quake3"),
		m_activeLevelPack.valid ? m_activeLevelPack.modIds() : QStringList(), m_customLevelGamePacks, m_customLevelModPacks, quakeFamily, this);
	if (dialog.exec() != QDialog::Accepted) {
		// Still keep any custom packs the user imported while browsing.
		if (dialog.customGamePacks().size() != m_customLevelGamePacks.size() || dialog.customModPacks().size() != m_customLevelModPacks.size()) {
			m_customLevelGamePacks = dialog.customGamePacks();
			m_customLevelModPacks = dialog.customModPacks();
			refreshLevelGamePackControls();
		}
		return;
	}
	m_customLevelGamePacks = dialog.customGamePacks();
	m_customLevelModPacks = dialog.customModPacks();
	if (dialog.resetToAutoRequested()) {
		m_levelPackAutoDetect = true;
		m_levelGamePackId.clear();
		m_levelModPackIds.clear();
		refreshActiveLevelPack(true);
		refreshLevelMapWorkbench();
		statusBar()->showMessage(tr("Game pack reset to automatic detection."), 4000);
		return;
	}
	setActiveLevelGamePack(dialog.selectedGamePackId(), dialog.selectedModPackIds(), dialog.syncMapModsRequested(), true);
}

void ApplicationShell::importCustomLevelPackFromUi()
{
	const QString path = QFileDialog::getOpenFileName(this, tr("Import Game or Mod Pack"), QString(),
		tr("Game & Mod Packs (*.sloppack.json *.json GameConfig.cfg *.cfg);;All Files (*)"));
	if (path.isEmpty()) {
		return;
	}
	LevelGamePack game;
	LevelModPack mod;
	LevelPackKind kind = LevelPackKind::Game;
	QString error;
	if (!loadCustomLevelPackFile(path, &game, &mod, &kind, &error)) {
		statusBar()->showMessage(tr("Could not import pack: %1").arg(error), 6000);
		return;
	}
	if (kind == LevelPackKind::Game) {
		m_customLevelGamePacks.erase(std::remove_if(m_customLevelGamePacks.begin(), m_customLevelGamePacks.end(),
										 [&game](const LevelGamePack& item) { return item.id.compare(game.id, Qt::CaseInsensitive) == 0; }),
			m_customLevelGamePacks.end());
		m_customLevelGamePacks.push_back(game);
		setActiveLevelGamePack(game.id, {}, false, true);
		statusBar()->showMessage(tr("Imported and activated custom game pack %1.").arg(game.displayName), 5000);
	} else {
		m_customLevelModPacks.erase(std::remove_if(m_customLevelModPacks.begin(), m_customLevelModPacks.end(),
										[&mod](const LevelModPack& item) { return item.id.compare(mod.id, Qt::CaseInsensitive) == 0; }),
			m_customLevelModPacks.end());
		m_customLevelModPacks.push_back(mod);
		QString targetGame = m_activeLevelPack.valid ? m_activeLevelPack.game.id : QString();
		QStringList targetMods = m_activeLevelPack.valid ? m_activeLevelPack.modIds() : QStringList();
		if (!mod.parentGamePackIds.contains(targetGame, Qt::CaseInsensitive) && !mod.parentGamePackIds.isEmpty()) {
			targetGame = mod.parentGamePackIds.first();
			targetMods.clear();
		}
		if (!targetMods.contains(mod.id, Qt::CaseInsensitive)) {
			targetMods << mod.id;
		}
		setActiveLevelGamePack(targetGame, targetMods, false, true);
		statusBar()->showMessage(tr("Imported and enabled custom mod pack %1.").arg(mod.displayName), 5000);
	}
}

void ApplicationShell::syncActiveLevelPackModsToMap()
{
	if (!m_activeLevelPack.valid) {
		return;
	}
	if (m_levelMapDocument.format != LevelMapFormat::QuakeMap && m_levelMapDocument.format != LevelMapFormat::Quake3Map) {
		statusBar()->showMessage(tr("Mod folder sync (_tb_mod) applies to Quake, idTech 3, and idTech 4 maps."), 5000);
		return;
	}
	QString error;
	if (!applyLevelMapEnabledMods(m_activeLevelPack.modDirectories, &error) && !error.isEmpty()) {
		statusBar()->showMessage(error, 6000);
	}
}

} // namespace slopstudio
