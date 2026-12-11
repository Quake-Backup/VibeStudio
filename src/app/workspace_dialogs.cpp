#include "app/workspace_dialogs.h"

#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "core/editor_profiles.h"
#include "core/level_game_packs.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace slopstudio {

namespace {

QString shortEngineLabel(GameEngineFamily family)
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

// ---------------------------------------------------------------------------
// ManagedWorkspaceDialog
// ---------------------------------------------------------------------------

ManagedWorkspaceDialog::ManagedWorkspaceDialog(const QVector<GameInstallationProfile>& installations, const QString& defaultInstallationId,
	const ManagedWorkspace* editingWorkspace, QWidget* parent)
	: QDialog(parent)
	, m_installations(installations)
	, m_editMode(editingWorkspace != nullptr)
{
	setObjectName(QStringLiteral("managedWorkspaceDialog"));
	setWindowTitle(m_editMode ? tr("Workspace Settings") : tr("New Workspace"));
	setAccessibleName(windowTitle());
	setMinimumWidth(660);

	auto* root = new QVBoxLayout(this);
	root->setSpacing(10);

	auto* intro = new QLabel(m_editMode
			? tr("Update this workspace's target installation, inherited game/mod packs, standalone mode, and studio settings.")
			: tr("Create an isolated, auto-saved workspace in user data. It links to a game installation, inherits its game pack and optional mods, tracks credits, and supports Git-like save points."));
	intro->setWordWrap(true);
	intro->setProperty("secondary", true);
	root->addWidget(intro);

	constexpr int kLabelColWidth = 112;

	auto* basicGrid = new QGridLayout;
	basicGrid->setHorizontalSpacing(12);
	basicGrid->setVerticalSpacing(8);
	basicGrid->setColumnMinimumWidth(0, kLabelColWidth);
	basicGrid->setColumnStretch(1, 1);

	auto* nameLabel = new QLabel(tr("&Name:"));
	m_name = new QLineEdit;
	m_name->setObjectName(QStringLiteral("workspaceNameInput"));
	m_name->setAccessibleName(tr("Workspace name"));
	m_name->setPlaceholderText(tr("e.g. Foundry DM, Base Expansion, Custom Episode"));
	if (editingWorkspace) {
		m_name->setText(editingWorkspace->name);
	}
	nameLabel->setBuddy(m_name);
	basicGrid->addWidget(nameLabel, 0, 0);
	basicGrid->addWidget(m_name, 0, 1);

	auto* descLabel = new QLabel(tr("&Description:"));
	m_description = new QLineEdit;
	m_description->setObjectName(QStringLiteral("workspaceDescriptionInput"));
	m_description->setAccessibleName(tr("Workspace description"));
	m_description->setPlaceholderText(tr("Short summary of this map pack, mod, or episode (optional)"));
	if (editingWorkspace) {
		m_description->setText(editingWorkspace->description);
	}
	descLabel->setBuddy(m_description);
	basicGrid->addWidget(descLabel, 1, 0);
	basicGrid->addWidget(m_description, 1, 1);
	root->addLayout(basicGrid);

	auto* targetCard = new QFrame;
	targetCard->setObjectName(QStringLiteral("card"));
	auto* targetCardLayout = new QVBoxLayout(targetCard);
	targetCardLayout->setContentsMargins(14, 12, 14, 12);
	targetCardLayout->setSpacing(10);

	auto* targetHeading = new QLabel(tr("Target Game & Mods"));
	targetHeading->setObjectName(QStringLiteral("cardTitle"));
	targetCardLayout->addWidget(targetHeading);

	auto* targetGrid = new QGridLayout;
	targetGrid->setHorizontalSpacing(12);
	targetGrid->setVerticalSpacing(8);
	targetGrid->setColumnMinimumWidth(0, kLabelColWidth);
	targetGrid->setColumnStretch(1, 1);

	auto* installLabel = new QLabel(tr("&Installation:"));
	auto* installRow = new QHBoxLayout;
	installRow->setContentsMargins(0, 0, 0, 0);
	installRow->setSpacing(6);
	m_installation = new QComboBox;
	m_installation->setObjectName(QStringLiteral("workspaceInstallationCombo"));
	m_installation->setAccessibleName(tr("Game installation"));
	m_installation->addItem(tr("No linked installation (pick game pack manually)"), QString());
	for (const GameInstallationProfile& profile : m_installations) {
		const QString gameName = gameDefinitionForKey(profile.gameKey).displayName;
		const QString portLabel = profile.sourcePortName.trimmed();
		const QString label = portLabel.isEmpty()
			? QStringLiteral("%1 — %2").arg(profile.displayName, gameName)
			: QStringLiteral("%1 — %2 (%3)").arg(profile.displayName, gameName, portLabel);
		m_installation->addItem(label, profile.id);
	}
	installLabel->setBuddy(m_installation);
	installRow->addWidget(m_installation, 1);
	auto* manageInstallsBtn = createButton(tr("Manage…"), QStringLiteral("settings"), QStringLiteral("ghost"));
	manageInstallsBtn->setObjectName(QStringLiteral("workspaceManageInstallsBtn"));
	manageInstallsBtn->setToolTip(tr("Open Settings > Game Installations to add installations, choose source ports, or inspect mods."));
	connect(manageInstallsBtn, &QPushButton::clicked, this, [this]() {
		emit manageInstallationsRequested();
		reject();
	});
	installRow->addWidget(manageInstallsBtn);
	targetGrid->addWidget(installLabel, 0, 0);
	targetGrid->addLayout(installRow, 0, 1);

	m_installationHint = new QLabel;
	m_installationHint->setProperty("secondary", true);
	m_installationHint->setWordWrap(true);
	m_installationHint->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
	targetGrid->addWidget(m_installationHint, 1, 1);

	m_packInheritanceHint = new QLabel;
	m_packInheritanceHint->setProperty("secondary", true);
	m_packInheritanceHint->setWordWrap(true);
	m_packInheritanceHint->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
	targetGrid->addWidget(m_packInheritanceHint, 2, 1);

	m_gamePackLabel = new QLabel(tr("&Game pack:"));
	m_gamePack = new QComboBox;
	m_gamePack->setObjectName(QStringLiteral("workspaceGamePackCombo"));
	m_gamePack->setAccessibleName(tr("Game pack"));
	m_gamePack->addItem(tr("Custom / None"), QString());
	for (const LevelGamePack& pack : builtinLevelGamePacks()) {
		m_gamePack->addItem(QStringLiteral("[%1] %2").arg(shortEngineLabel(pack.engineFamily), pack.displayName), pack.id);
	}
	m_gamePackLabel->setBuddy(m_gamePack);
	targetGrid->addWidget(m_gamePackLabel, 3, 0);
	targetGrid->addWidget(m_gamePack, 3, 1);

	m_modsLabel = new QLabel(tr("&Available mods:"));
	m_modPacks = new QListWidget;
	m_modPacks->setObjectName(QStringLiteral("workspaceModPacksList"));
	m_modPacks->setAccessibleName(tr("Available mods"));
	m_modPacks->setFixedHeight(112);
	m_modPacks->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_modPacks->setAlternatingRowColors(true);
	m_modsLabel->setBuddy(m_modPacks);
	targetGrid->addWidget(m_modsLabel, 4, 0, Qt::AlignTop);
	targetGrid->addWidget(m_modPacks, 4, 1);

	auto* modDirLabel = new QLabel(tr("Mod &folder:"));
	m_modDirectory = new QLineEdit;
	m_modDirectory->setObjectName(QStringLiteral("workspaceModDirectoryInput"));
	m_modDirectory->setAccessibleName(tr("Output mod folder"));
	m_modDirectory->setPlaceholderText(tr("Optional: mod folder name for packaging (auto-filled when selecting a mod)"));
	if (editingWorkspace) {
		m_modDirectory->setText(editingWorkspace->modDirectory);
	}
	modDirLabel->setBuddy(m_modDirectory);
	targetGrid->addWidget(modDirLabel, 5, 0);
	targetGrid->addWidget(m_modDirectory, 5, 1);

	m_standalone = new QCheckBox(tr("Standalone workspace (hide retail and mod game assets)"));
	m_standalone->setObjectName(QStringLiteral("workspaceStandaloneCheck"));
	m_standalone->setAccessibleName(tr("Standalone workspace"));
	m_standalone->setChecked(editingWorkspace ? editingWorkspace->standalone : false);
	targetGrid->addWidget(m_standalone, 6, 1);

	targetCardLayout->addLayout(targetGrid);
	root->addWidget(targetCard);

	auto* prefsCard = new QFrame;
	prefsCard->setObjectName(QStringLiteral("card"));
	auto* prefsCardLayout = new QVBoxLayout(prefsCard);
	prefsCardLayout->setContentsMargins(14, 12, 14, 12);
	prefsCardLayout->setSpacing(10);

	auto* prefsHeading = new QLabel(tr("Workspace Studio Settings"));
	prefsHeading->setObjectName(QStringLiteral("cardTitle"));
	prefsCardLayout->addWidget(prefsHeading);

	auto* prefsGrid = new QGridLayout;
	prefsGrid->setHorizontalSpacing(12);
	prefsGrid->setVerticalSpacing(8);
	prefsGrid->setColumnMinimumWidth(0, kLabelColWidth);
	prefsGrid->setColumnStretch(1, 1);

	auto* profileLabel = new QLabel(tr("Editor &profile:"));
	m_editorProfile = new QComboBox;
	m_editorProfile->setObjectName(QStringLiteral("workspaceEditorProfileCombo"));
	m_editorProfile->setAccessibleName(tr("Editor interaction profile"));
	m_editorProfile->addItem(tr("Use global studio profile"), QString());
	for (const EditorProfileDescriptor& profile : editorProfileDescriptors()) {
		m_editorProfile->addItem(profile.displayName, profile.id);
	}
	if (editingWorkspace && !editingWorkspace->settings.editorProfileId.isEmpty()) {
		const int idx = m_editorProfile->findData(editingWorkspace->settings.editorProfileId);
		if (idx >= 0) {
			m_editorProfile->setCurrentIndex(idx);
		}
	}
	profileLabel->setBuddy(m_editorProfile);
	prefsGrid->addWidget(profileLabel, 0, 0);
	prefsGrid->addWidget(m_editorProfile, 0, 1);

	auto* scopeLabel = new QLabel(tr("Level &assets:"));
	m_assetScope = new QComboBox;
	m_assetScope->setObjectName(QStringLiteral("workspaceAssetScopeCombo"));
	m_assetScope->setAccessibleName(tr("Default level asset filter"));
	m_assetScope->addItem(workspaceAssetScopeDisplayName(WorkspaceAssetScope::WorkspaceAndGame),
		workspaceAssetScopeId(WorkspaceAssetScope::WorkspaceAndGame));
	m_assetScope->addItem(workspaceAssetScopeDisplayName(WorkspaceAssetScope::WorkspaceOnly),
		workspaceAssetScopeId(WorkspaceAssetScope::WorkspaceOnly));
	m_assetScope->addItem(workspaceAssetScopeDisplayName(WorkspaceAssetScope::GameOnly),
		workspaceAssetScopeId(WorkspaceAssetScope::GameOnly));
	if (editingWorkspace) {
		const int idx = m_assetScope->findData(workspaceAssetScopeId(editingWorkspace->settings.levelAssetScope));
		if (idx >= 0) {
			m_assetScope->setCurrentIndex(idx);
		}
	}
	scopeLabel->setBuddy(m_assetScope);
	prefsGrid->addWidget(scopeLabel, 1, 0);
	prefsGrid->addWidget(m_assetScope, 1, 1);

	if (!m_editMode) {
		auto* importLabel = new QLabel(tr("Import &from:"));
		auto* importRow = new QHBoxLayout;
		importRow->setContentsMargins(0, 0, 0, 0);
		importRow->setSpacing(6);
		m_importFolder = new QLineEdit;
		m_importFolder->setObjectName(QStringLiteral("workspaceImportFolderInput"));
		m_importFolder->setAccessibleName(tr("Import existing folder into workspace"));
		m_importFolder->setPlaceholderText(tr("Optional: copy files from an existing project or mod folder"));
		importLabel->setBuddy(m_importFolder);
		auto* browse = createButton(tr("Browse…"), QStringLiteral("folder-open"), QStringLiteral("ghost"));
		connect(browse, &QPushButton::clicked, this, [this]() {
			const QString chosen = QFileDialog::getExistingDirectory(this, tr("Choose Folder to Import into Workspace"), m_importFolder->text());
			if (!chosen.isEmpty()) {
				m_importFolder->setText(QDir::toNativeSeparators(chosen));
				if (m_name->text().trimmed().isEmpty()) {
					m_name->setText(QFileInfo(chosen).fileName());
				}
			}
		});
		importRow->addWidget(m_importFolder, 1);
		importRow->addWidget(browse);
		prefsGrid->addWidget(importLabel, 2, 0);
		prefsGrid->addLayout(importRow, 2, 1);
	}
	prefsCardLayout->addLayout(prefsGrid);
	root->addWidget(prefsCard);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	m_okButton = buttons->button(QDialogButtonBox::Ok);
	m_okButton->setText(m_editMode ? tr("Save Settings") : tr("Create Workspace"));
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	root->addWidget(buttons);

	// Select initial installation / game pack cleanly.
	const QString initialInstall = editingWorkspace ? editingWorkspace->installationId : defaultInstallationId;
	if (!initialInstall.isEmpty()) {
		for (int i = 1; i < m_installation->count(); ++i) {
			if (sameGameInstallationId(m_installation->itemData(i).toString(), initialInstall)) {
				m_installation->setCurrentIndex(i);
				break;
			}
		}
	}

	connect(m_name, &QLineEdit::textChanged, this, &ManagedWorkspaceDialog::updateValidation);
	connect(m_installation, &QComboBox::currentIndexChanged, this, &ManagedWorkspaceDialog::onInstallationChanged);
	connect(m_gamePack, &QComboBox::currentIndexChanged, this, &ManagedWorkspaceDialog::onGamePackChanged);
	connect(m_standalone, &QCheckBox::toggled, this, &ManagedWorkspaceDialog::onStandaloneToggled);

	onInstallationChanged();
	if (editingWorkspace) {
		const QScopedValueRollback<bool> guard(m_updating, true);
		if (!editingWorkspace->gamePackId.isEmpty()) {
			const int idx = m_gamePack->findData(editingWorkspace->gamePackId);
			if (idx >= 0) {
				m_gamePack->setCurrentIndex(idx);
			}
		}
		refreshAvailableMods(editingWorkspace->selectedMods, editingWorkspace->modPackIds);
	}
	onStandaloneToggled(m_standalone->isChecked());
	updateValidation();
}

void ManagedWorkspaceDialog::onInstallationChanged()
{
	const QScopedValueRollback<bool> guard(m_updating, true);
	const QString installId = m_installation->currentData().toString();
	const GameInstallationProfile* matched = nullptr;
	for (const GameInstallationProfile& profile : m_installations) {
		if (sameGameInstallationId(profile.id, installId)) {
			matched = &profile;
			break;
		}
	}
	QStringList defaultCheckedMods;
	if (matched) {
		const QString inheritedPack = !matched->gamePackId.trimmed().isEmpty()
			? matched->gamePackId.trimmed()
			: gamePackIdForGameKey(matched->gameKey);
		const int idx = m_gamePack->findData(inheritedPack);
		const bool autoAssigned = idx > 0;
		if (autoAssigned) {
			m_gamePack->setCurrentIndex(idx);
		}
		// Hide redundant manual Game Pack picker when the installation already auto-assigns one.
		if (m_gamePackLabel) { m_gamePackLabel->setVisible(!autoAssigned); }
		m_gamePack->setVisible(!autoAssigned);

		QStringList bits;
		if (autoAssigned) {
			LevelGamePack pack;
			const QString packName = levelGamePackForId(inheritedPack, &pack) ? pack.displayName : inheritedPack;
			bits << tr("Game pack: %1 (auto-assigned)").arg(packName);
		}
		if (!matched->sourcePortName.trimmed().isEmpty()) {
			bits << tr("Source port: %1").arg(matched->sourcePortName.trimmed());
		}
		m_installationHint->setText(bits.isEmpty()
				? tr("Read-only installation: %1").arg(QDir::toNativeSeparators(matched->rootPath))
				: bits.join(QStringLiteral("  ·  ")));
		m_packInheritanceHint->setText(autoAssigned
				? tr("Installation stays read-only — workspace content and game packs stay isolated in user data.")
				: tr("Choose a matching game pack for this custom installation."));
		if (!m_editMode && !matched->defaultModId.trimmed().isEmpty()) {
			defaultCheckedMods << matched->defaultModId.trimmed();
		}
	} else {
		if (m_gamePackLabel) { m_gamePackLabel->setVisible(true); }
		m_gamePack->setVisible(true);
		m_installationHint->setText(m_installations.isEmpty()
				? tr("No game installations configured yet. Click Manage… to add or detect installations.")
				: tr("Select an installation to auto-assign its game pack, source port, and available mods."));
		m_packInheritanceHint->setText(tr("Pick the game pack that matches your maps and entities."));
	}
	refreshAvailableMods(defaultCheckedMods, {});
}

void ManagedWorkspaceDialog::onGamePackChanged()
{
	if (m_updating) {
		return;
	}
	m_packInheritanceHint->setText(tr("Using selected game pack and any checked mods below."));
	refreshAvailableMods({}, {});
}

void ManagedWorkspaceDialog::onStandaloneToggled(bool standalone)
{
	if (standalone) {
		const int idx = m_assetScope->findData(workspaceAssetScopeId(WorkspaceAssetScope::WorkspaceOnly));
		if (idx >= 0) {
			m_assetScope->setCurrentIndex(idx);
		}
		m_assetScope->setEnabled(false);
	} else {
		m_assetScope->setEnabled(true);
	}
}

void ManagedWorkspaceDialog::refreshAvailableMods(const QStringList& checkedInstalledMods, const QStringList& checkedPackIds)
{
	const QSignalBlocker blocker(m_modPacks);
	m_modPacks->clear();
	const QString installId = m_installation->currentData().toString();
	const GameInstallationProfile* matched = nullptr;
	for (const GameInstallationProfile& profile : m_installations) {
		if (sameGameInstallationId(profile.id, installId)) {
			matched = &profile;
			break;
		}
	}
	const QString packId = m_gamePack->currentData().toString();
	const QVector<LevelModPack> builtinMods = packId.isEmpty() ? QVector<LevelModPack>() : levelModPacksForGame(packId);
	QStringList matchedBuiltinIds;
	int addedCount = 0;

	// 1. Pull ALL mods discovered inside the selected game installation (read-only) first.
	if (matched) {
		const QVector<DiscoveredGameMod> installedMods = discoverGameInstallationMods(*matched);
		for (const DiscoveredGameMod& mod : installedMods) {
			QString matchedPackId;
			for (const LevelModPack& builtin : builtinMods) {
				if (!builtin.modDirectory.isEmpty()
					&& builtin.modDirectory.compare(mod.directoryName, Qt::CaseInsensitive) == 0) {
					matchedPackId = builtin.id;
					if (!matchedBuiltinIds.contains(builtin.id)) {
						matchedBuiltinIds << builtin.id;
					}
					break;
				}
			}
			QString label = mod.displayName;
			if (!mod.packagePaths.isEmpty()) {
				label += tr(" · %n package(s)", nullptr, int(mod.packagePaths.size()));
			}
			auto* item = new QListWidgetItem(label, m_modPacks);
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
			item->setData(Qt::UserRole, mod.directoryName);
			item->setData(Qt::UserRole + 1, QStringLiteral("installed"));
			item->setData(Qt::UserRole + 2, matchedPackId);
			const bool isChecked = checkedInstalledMods.contains(mod.directoryName, Qt::CaseInsensitive)
				|| checkedInstalledMods.contains(mod.id, Qt::CaseInsensitive)
				|| (!matchedPackId.isEmpty() && checkedPackIds.contains(matchedPackId, Qt::CaseInsensitive));
			item->setCheckState(isChecked ? Qt::Checked : Qt::Unchecked);
			item->setToolTip(tr("Installed mod in %1 (mounted read-only).").arg(QDir::toNativeSeparators(mod.absolutePath)));
			++addedCount;
		}
	}

	// 2. Offer remaining built-in mod definitions (useful when authoring for a mod pack not yet installed).
	QVector<LevelModPack> extraBuiltins;
	for (const LevelModPack& builtin : builtinMods) {
		if (!matchedBuiltinIds.contains(builtin.id)) {
			extraBuiltins.push_back(builtin);
		}
	}
	if (!extraBuiltins.isEmpty()) {
		if (addedCount > 0) {
			auto* sep = new QListWidgetItem(tr("Additional built-in mod definitions"), m_modPacks);
			sep->setFlags(Qt::NoItemFlags);
		}
		for (const LevelModPack& mod : extraBuiltins) {
			QString label = mod.displayName;
			if (!mod.modDirectory.isEmpty()) {
				label += QStringLiteral(" [%1]").arg(mod.modDirectory);
			}
			auto* item = new QListWidgetItem(label, m_modPacks);
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
			item->setData(Qt::UserRole, mod.id);
			item->setData(Qt::UserRole + 1, QStringLiteral("pack"));
			item->setCheckState(checkedPackIds.contains(mod.id, Qt::CaseInsensitive) ? Qt::Checked : Qt::Unchecked);
			if (!mod.description.isEmpty()) {
				item->setToolTip(mod.description);
			}
			++addedCount;
		}
	}

	if (addedCount == 0) {
		auto* empty = new QListWidgetItem(matched
				? tr("No mods found in this installation — using base game content.")
				: tr("Choose a game installation or game pack to select mods."),
			m_modPacks);
		empty->setFlags(Qt::NoItemFlags);
		m_modPacks->setEnabled(false);
		return;
	}
	m_modPacks->setEnabled(true);
}

void ManagedWorkspaceDialog::updateValidation()
{
	if (m_okButton) {
		m_okButton->setEnabled(!m_name->text().trimmed().isEmpty());
	}
}

WorkspaceCreateRequest ManagedWorkspaceDialog::createRequest() const
{
	WorkspaceCreateRequest req;
	req.name = m_name->text().trimmed();
	req.description = m_description->text().trimmed();
	req.installationId = m_installation->currentData().toString();
	req.gamePackId = m_gamePack->currentData().toString();
	LevelGamePack pack;
	if (!req.gamePackId.isEmpty() && levelGamePackForId(req.gamePackId, &pack)) {
		req.gameKey = pack.gameKey;
	}
	for (const GameInstallationProfile& profile : m_installations) {
		if (sameGameInstallationId(profile.id, req.installationId) && !profile.gameKey.isEmpty()) {
			req.gameKey = profile.gameKey;
			break;
		}
	}
	for (int i = 0; i < m_modPacks->count(); ++i) {
		const QListWidgetItem* item = m_modPacks->item(i);
		if (!item || item->checkState() != Qt::Checked) {
			continue;
		}
		const QString kind = item->data(Qt::UserRole + 1).toString();
		const QString id = item->data(Qt::UserRole).toString();
		if (kind == QLatin1String("installed")) {
			if (!id.isEmpty() && !req.selectedMods.contains(id, Qt::CaseInsensitive)) {
				req.selectedMods << id;
			}
			const QString matchedPack = item->data(Qt::UserRole + 2).toString();
			if (!matchedPack.isEmpty() && !req.modPackIds.contains(matchedPack, Qt::CaseInsensitive)) {
				req.modPackIds << matchedPack;
			}
		} else if (!id.isEmpty() && !req.modPackIds.contains(id, Qt::CaseInsensitive)) {
			req.modPackIds << id;
		}
	}
	req.modDirectory = m_modDirectory->text().trimmed();
	if (req.modDirectory.isEmpty() && !req.selectedMods.isEmpty()) {
		const QString first = req.selectedMods.first();
		if (!first.contains(QLatin1Char('.')) && !first.contains(QLatin1Char('/'))) {
			req.modDirectory = first;
		}
	}
	req.standalone = m_standalone->isChecked();
	if (m_importFolder) {
		req.importFromFolder = m_importFolder->text().trimmed();
	}
	return req;
}

void ManagedWorkspaceDialog::applyEditsTo(ManagedWorkspace* workspace) const
{
	if (!workspace) {
		return;
	}
	const WorkspaceCreateRequest req = createRequest();
	workspace->name = req.name;
	workspace->description = req.description;
	workspace->installationId = req.installationId;
	workspace->gameKey = req.gameKey;
	workspace->gamePackId = req.gamePackId;
	workspace->modPackIds = req.modPackIds;
	workspace->selectedMods = req.selectedMods;
	workspace->modDirectory = req.modDirectory;
	workspace->standalone = req.standalone;
	workspace->settings.editorProfileId = m_editorProfile->currentData().toString();
	workspace->settings.levelAssetScope = req.standalone
		? WorkspaceAssetScope::WorkspaceOnly
		: workspaceAssetScopeFromId(m_assetScope->currentData().toString());
	workspace->updatedUtc = QDateTime::currentDateTimeUtc();
}

// ---------------------------------------------------------------------------
// IncorporateAssetsDialog
// ---------------------------------------------------------------------------

IncorporateAssetsDialog::IncorporateAssetsDialog(const ManagedWorkspace& workspace, const QStringList& sourcePaths,
	const QString& suggestedSubfolder, QWidget* parent)
	: QDialog(parent)
	, m_workspace(workspace)
	, m_sourcePaths(sourcePaths)
{
	setObjectName(QStringLiteral("incorporateAssetsDialog"));
	setWindowTitle(tr("Incorporate Files into %1").arg(workspace.name));
	setAccessibleName(windowTitle());
	setMinimumWidth(540);

	auto* root = new QVBoxLayout(this);
	root->setSpacing(10);

	auto* note = new QLabel(tr("Selected files will be copied into your isolated workspace and flagged for credits and licence review before packaging. You can confirm attribution now or review it later on the Workspace page."));
	note->setWordWrap(true);
	note->setProperty("secondary", true);
	root->addWidget(note);

	auto* destForm = new QFormLayout;
	destForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
	m_subfolder = new QLineEdit;
	m_subfolder->setObjectName(QStringLiteral("incorporateSubfolderInput"));
	m_subfolder->setAccessibleName(tr("Destination subfolder inside workspace"));
	m_subfolder->setPlaceholderText(tr("Auto-sort by file type, or enter a subfolder (e.g. industrial, textures/custom)"));
	m_subfolder->setText(suggestedSubfolder);
	destForm->addRow(tr("&Subfolder:"), m_subfolder);
	root->addLayout(destForm);

	m_previewList = new QListWidget;
	m_previewList->setObjectName(QStringLiteral("incorporatePreviewList"));
	m_previewList->setAccessibleName(tr("Destination preview"));
	m_previewList->setMaximumHeight(130);
	m_previewList->setAlternatingRowColors(true);
	root->addWidget(m_previewList);

	auto* creditsBox = new QGroupBox(tr("Credits & Licence Notes"));
	auto* creditsForm = new QFormLayout(creditsBox);
	creditsForm->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);

	m_status = new QComboBox;
	m_status->setObjectName(QStringLiteral("incorporateStatusCombo"));
	m_status->setAccessibleName(tr("Attribution status"));
	m_status->addItem(tr("Flag for credits & licence review before packaging (Recommended)"),
		workspaceAttributionStatusId(WorkspaceAttributionStatus::NeedsReview));
	m_status->addItem(tr("Verified third-party (credits filled below)"),
		workspaceAttributionStatusId(WorkspaceAttributionStatus::Verified));
	m_status->addItem(tr("Original / my own work"),
		workspaceAttributionStatusId(WorkspaceAttributionStatus::Original));
	creditsForm->addRow(tr("S&tatus:"), m_status);

	m_author = new QLineEdit;
	m_author->setObjectName(QStringLiteral("incorporateAuthorInput"));
	m_author->setAccessibleName(tr("Author or creator"));
	m_author->setPlaceholderText(tr("Optional — leave blank if you will check later"));
	creditsForm->addRow(tr("&Author:"), m_author);

	m_license = new QComboBox;
	m_license->setObjectName(QStringLiteral("incorporateLicenseCombo"));
	m_license->setAccessibleName(tr("Licence"));
	m_license->setEditable(true);
	m_license->addItem(QString());
	for (const QString& preset : commonWorkspaceLicensePresets()) {
		m_license->addItem(preset);
	}
	creditsForm->addRow(tr("&Licence:"), m_license);

	m_sourceUrl = new QLineEdit;
	m_sourceUrl->setObjectName(QStringLiteral("incorporateSourceUrlInput"));
	m_sourceUrl->setAccessibleName(tr("Source URL or pack reference"));
	m_sourceUrl->setPlaceholderText(tr("Optional upstream URL or texture pack name"));
	creditsForm->addRow(tr("Source &URL:"), m_sourceUrl);

	m_notes = new QLineEdit;
	m_notes->setObjectName(QStringLiteral("incorporateNotesInput"));
	m_notes->setAccessibleName(tr("Attribution notes"));
	m_notes->setPlaceholderText(tr("Optional reminder note for packaging review"));
	creditsForm->addRow(tr("&Notes:"), m_notes);
	root->addWidget(creditsBox);

	m_overwrite = new QCheckBox(tr("Replace existing files with the same path in this workspace"));
	m_overwrite->setObjectName(QStringLiteral("incorporateOverwriteCheck"));
	root->addWidget(m_overwrite);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Incorporate into Workspace"));
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	root->addWidget(buttons);

	connect(m_subfolder, &QLineEdit::textChanged, this, &IncorporateAssetsDialog::refreshPreview);
	refreshPreview();
}

void IncorporateAssetsDialog::refreshPreview()
{
	m_previewList->clear();
	const QString sub = m_subfolder->text().trimmed();
	int shown = 0;
	for (const QString& path : m_sourcePaths) {
		const QFileInfo info(path);
		if (info.isDir()) {
			m_previewList->addItem(tr("[Folder] %1 → %2")
				.arg(info.fileName(), sub.isEmpty() ? info.fileName() : sub));
		} else {
			const QString dest = suggestedWorkspaceDestination(path, sub, m_workspace.gameKey);
			m_previewList->addItem(QStringLiteral("%1  →  %2").arg(info.fileName(), dest));
		}
		if (++shown >= 50) {
			m_previewList->addItem(tr("… and %n more item(s)", nullptr, int(m_sourcePaths.size()) - shown));
			break;
		}
	}
}

WorkspaceIncorporateOptions IncorporateAssetsDialog::options() const
{
	WorkspaceIncorporateOptions opts;
	opts.targetSubfolder = m_subfolder->text().trimmed();
	opts.overwriteExisting = m_overwrite->isChecked();
	opts.status = workspaceAttributionStatusFromId(m_status->currentData().toString());
	opts.author = m_author->text().trimmed();
	opts.license = m_license->currentText().trimmed();
	opts.sourceUrl = m_sourceUrl->text().trimmed();
	opts.notes = m_notes->text().trimmed();
	opts.origin = opts.status == WorkspaceAttributionStatus::Original ? QStringLiteral("authored") : QStringLiteral("incorporated");
	return opts;
}

// ---------------------------------------------------------------------------
// SavePointDiffDialog
// ---------------------------------------------------------------------------

SavePointDiffDialog::SavePointDiffDialog(const QString& title, const QString& subtitle,
	const QVector<WorkspaceFileChange>& changes, QWidget* parent)
	: QDialog(parent)
{
	setObjectName(QStringLiteral("savePointDiffDialog"));
	setWindowTitle(title);
	setAccessibleName(title);
	setMinimumSize(520, 360);

	auto* root = new QVBoxLayout(this);
	root->setSpacing(8);

	auto* heading = new QLabel(subtitle);
	heading->setWordWrap(true);
	heading->setProperty("secondary", true);
	root->addWidget(heading);

	auto* list = new QListWidget;
	list->setObjectName(QStringLiteral("savePointDiffList"));
	list->setAccessibleName(tr("Changed workspace files"));
	list->setAlternatingRowColors(true);
	if (changes.isEmpty()) {
		auto* item = new QListWidgetItem(tr("No differences — working files match this save point."), list);
		item->setFlags(Qt::NoItemFlags);
	} else {
		const QLocale locale;
		for (const WorkspaceFileChange& change : changes) {
			QString prefix;
			QString iconName;
			if (change.kind == QLatin1String("added")) {
				prefix = QStringLiteral("+ ");
				iconName = QStringLiteral("plus");
			} else if (change.kind == QLatin1String("removed")) {
				prefix = QStringLiteral("- ");
				iconName = QStringLiteral("minus");
			} else {
				prefix = QStringLiteral("~ ");
				iconName = QStringLiteral("edit");
			}
			const QString sizeDetail = change.kind == QLatin1String("removed")
				? tr("removed (%1)").arg(locale.formattedDataSize(change.previousBytes))
				: change.kind == QLatin1String("added")
					? tr("added (%1)").arg(locale.formattedDataSize(change.currentBytes))
					: tr("modified (%1 → %2)").arg(locale.formattedDataSize(change.previousBytes), locale.formattedDataSize(change.currentBytes));
			auto* item = new QListWidgetItem(studioIcon(iconName, StudioIconTone::Muted),
				QStringLiteral("%1%2   [%3]").arg(prefix, change.virtualPath, sizeDetail), list);
			item->setToolTip(QStringLiteral("%1 (%2)").arg(change.virtualPath, sizeDetail));
		}
	}
	root->addWidget(list, 1);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	root->addWidget(buttons);
}

// ---------------------------------------------------------------------------
// CreditsPreviewDialog
// ---------------------------------------------------------------------------

CreditsPreviewDialog::CreditsPreviewDialog(const QString& workspaceName, const QString& creditsText, QWidget* parent)
	: QDialog(parent)
{
	setObjectName(QStringLiteral("creditsPreviewDialog"));
	setWindowTitle(tr("Credits & Licences — %1").arg(workspaceName));
	setAccessibleName(windowTitle());
	setMinimumSize(580, 420);

	auto* root = new QVBoxLayout(this);
	root->setSpacing(8);

	auto* text = new QPlainTextEdit;
	text->setObjectName(QStringLiteral("creditsPreviewText"));
	text->setAccessibleName(tr("Generated CREDITS.txt preview"));
	text->setReadOnly(true);
	text->setPlainText(creditsText);
	root->addWidget(text, 1);

	auto* row = new QHBoxLayout;
	auto* copyBtn = createButton(tr("Copy Text"), QStringLiteral("copy"), QStringLiteral("ghost"));
	connect(copyBtn, &QPushButton::clicked, this, [creditsText]() {
		if (QClipboard* cb = QApplication::clipboard()) {
			cb->setText(creditsText);
		}
	});
	auto* includeBtn = createButton(tr("Write CREDITS.txt into Content"), QStringLiteral("file"));
	includeBtn->setToolTip(tr("Write CREDITS.txt directly into the workspace content folder so it ships inside your package."));
	connect(includeBtn, &QPushButton::clicked, this, [this]() {
		m_copyIntoContent = true;
		accept();
	});
	auto* closeBtn = createButton(tr("Close"), QString(), QStringLiteral("ghost"));
	connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
	row->addWidget(copyBtn);
	row->addWidget(includeBtn);
	row->addStretch(1);
	row->addWidget(closeBtn);
	root->addLayout(row);
}

} // namespace slopstudio
