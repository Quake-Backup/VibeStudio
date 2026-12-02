#include "app/level_game_packs_dialog.h"

#include "app/level_entity_property_delegate.h"
#include "app/studio_icons.h"
#include "app/studio_theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSet>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr int kPackIdRole = Qt::UserRole;
constexpr int kModIdRole = Qt::UserRole;
constexpr int kSortNumberRole = Qt::UserRole + 1;
constexpr int kEntityCopyPrimaryRole = Qt::UserRole + 2;
constexpr int kEntityCopySecondaryRole = Qt::UserRole + 3;

class PackEntityTreeItem final : public QTreeWidgetItem {
public:
	using QTreeWidgetItem::QTreeWidgetItem;

	bool operator<(const QTreeWidgetItem& other) const override
	{
		const QTreeWidget* tree = treeWidget();
		const int col = tree ? tree->sortColumn() : 0;
		if (col == 0) {
			const QVariant leftNum = data(0, kSortNumberRole);
			const QVariant rightNum = other.data(0, kSortNumberRole);
			if (leftNum.isValid() && rightNum.isValid()) {
				return leftNum.toInt() < rightNum.toInt();
			}
		}
		return text(col).compare(other.text(col), Qt::CaseInsensitive) < 0;
	}
};

QString engineGroupLabel(GameEngineFamily family)
{
	switch (family) {
	case GameEngineFamily::IdTech1:
		return LevelGamePacksDialog::tr("idTech 1 — Doom, Heretic, Hexen, Strife & UDMF");
	case GameEngineFamily::IdTech2:
		return LevelGamePacksDialog::tr("idTech 2 — Quake, Hexen II, Half-Life & Quake II");
	case GameEngineFamily::IdTech3:
		return LevelGamePacksDialog::tr("idTech 3 — Quake III, Wolfenstein, Jedi Knight & Derivatives");
	case GameEngineFamily::IdTech4:
		return LevelGamePacksDialog::tr("idTech 4 — Doom 3, Quake 4, Prey, Dark Mod & Quake Wars");
	case GameEngineFamily::Unknown:
		break;
	}
	return LevelGamePacksDialog::tr("Custom / Other");
}

bool isModEntitySource(const QString& sourcePath, const LevelResolvedPack& resolved)
{
	if (sourcePath.isEmpty()) {
		return false;
	}
	const QString tail = sourcePath.section(QLatin1Char(':'), -1).trimmed();
	for (const LevelModPack& mod : resolved.mods) {
		if (tail.compare(mod.id, Qt::CaseInsensitive) == 0
			|| (!mod.sourcePath.isEmpty() && sourcePath.compare(mod.sourcePath, Qt::CaseInsensitive) == 0)
			|| (!mod.shortName.isEmpty() && tail.compare(mod.shortName, Qt::CaseInsensitive) == 0)) {
			return true;
		}
	}
	return sourcePath.contains(QStringLiteral(":mod:"), Qt::CaseInsensitive)
		|| tail.startsWith(QStringLiteral("mod-"), Qt::CaseInsensitive);
}

QString tagMatchLabel(LevelFilterTagMatch match)
{
	switch (match) {
	case LevelFilterTagMatch::Texture:
		return LevelGamePacksDialog::tr("Texture");
	case LevelFilterTagMatch::SurfaceParm:
		return LevelGamePacksDialog::tr("Shader surfaceparm");
	case LevelFilterTagMatch::ClassName:
		return LevelGamePacksDialog::tr("Entity class");
	case LevelFilterTagMatch::SurfaceFlag:
		return LevelGamePacksDialog::tr("Surface flag");
	case LevelFilterTagMatch::ContentFlag:
		return LevelGamePacksDialog::tr("Content flag");
	}
	return {};
}

QString htmlEsc(const QString& text)
{
	return text.toHtmlEscaped();
}

} // namespace

LevelGamePacksDialog::LevelGamePacksDialog(const QString& activeGamePackId, const QStringList& activeModPackIds,
	const QVector<LevelGamePack>& customGamePacks, const QVector<LevelModPack>& customModPacks, bool allowModSync, QWidget* parent)
	: QDialog(parent)
	, m_customGames(customGamePacks)
	, m_customMods(customModPacks)
	, m_selectedGameId(activeGamePackId.trimmed().isEmpty() ? QStringLiteral("quake3") : activeGamePackId.trimmed())
	, m_initialModIds(activeModPackIds)
{
	setObjectName(QStringLiteral("levelGamePacksDialog"));
	setWindowTitle(tr("Game & Mod Packs"));
	setAccessibleName(windowTitle());
	setAccessibleDescription(tr("Choose an idTech 1-4 game pack and stack compatible mod packs for the level editor."));
	resize(1040, 700);
	setMinimumSize(640, 460);

	auto* rootLayout = new QVBoxLayout(this);
	rootLayout->setContentsMargins(12, 12, 12, 12);
	rootLayout->setSpacing(10);

	// Top search & generation filter bar
	auto* topBar = new QHBoxLayout;
	topBar->setSpacing(8);

	m_filter = new QLineEdit;
	m_filter->setObjectName(QStringLiteral("packBrowserFilter"));
	m_filter->setAccessibleName(tr("Filter game and mod packs"));
	m_filter->setAccessibleDescription(tr("Type a game name, engine, developer, or mod name to filter the pack list."));
	m_filter->setPlaceholderText(tr("Filter games and mods (for example Doom, Arcane Dimensions, CPMA, Dark Mod)…"));
	m_filter->setClearButtonEnabled(true);
	topBar->addWidget(m_filter, 1);

	m_engineFilter = new QComboBox;
	m_engineFilter->setObjectName(QStringLiteral("packBrowserEngine"));
	m_engineFilter->setAccessibleName(tr("Engine generation filter"));
	m_engineFilter->addItem(tr("All generations"), QString());
	m_engineFilter->addItem(tr("idTech 1"), QStringLiteral("idtech1"));
	m_engineFilter->addItem(tr("idTech 2"), QStringLiteral("idtech2"));
	m_engineFilter->addItem(tr("idTech 3"), QStringLiteral("idtech3"));
	m_engineFilter->addItem(tr("idTech 4"), QStringLiteral("idtech4"));
	topBar->addWidget(m_engineFilter);

	m_catalogCount = new QLabel;
	m_catalogCount->setObjectName(QStringLiteral("packBrowserCount"));
	m_catalogCount->setAccessibleName(tr("Available pack summary"));
	topBar->addWidget(m_catalogCount);

	rootLayout->addLayout(topBar);

	// Main two-pane splitter
	auto* splitter = new QSplitter(Qt::Horizontal);
	splitter->setObjectName(QStringLiteral("packBrowserSplitter"));
	splitter->setChildrenCollapsible(false);

	// Left pane: grouped Game Pack tree
	m_gameTree = new QTreeWidget;
	m_gameTree->setObjectName(QStringLiteral("packBrowserTree"));
	m_gameTree->setAccessibleName(tr("Game packs"));
	m_gameTree->setAccessibleDescription(tr("Built-in and custom idTech 1-4 game packs grouped by engine generation."));
	m_gameTree->setColumnCount(3);
	m_gameTree->setHeaderLabels({tr("Game Pack"), tr("Year"), tr("Mods")});
	m_gameTree->setUniformRowHeights(true);
	m_gameTree->setAlternatingRowColors(true);
	m_gameTree->setSelectionMode(QAbstractItemView::SingleSelection);
	m_gameTree->header()->setStretchLastSection(false);
	m_gameTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_gameTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_gameTree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	m_gameTree->setMinimumWidth(260);
	splitter->addWidget(m_gameTree);

	// Right pane: header summary + compatible mods + live preview tabs
	auto* rightPane = new QWidget;
	auto* rightLayout = new QVBoxLayout(rightPane);
	rightLayout->setContentsMargins(6, 0, 0, 0);
	rightLayout->setSpacing(8);

	auto* headerCard = new QFrame;
	headerCard->setObjectName(QStringLiteral("packBrowserHeaderCard"));
	headerCard->setFrameShape(QFrame::StyledPanel);
	auto* headerLayout = new QVBoxLayout(headerCard);
	headerLayout->setContentsMargins(10, 8, 10, 8);
	headerLayout->setSpacing(4);

	m_headerTitle = new QLabel;
	m_headerTitle->setObjectName(QStringLiteral("packBrowserTitle"));
	m_headerTitle->setWordWrap(true);
	QFont titleFont = m_headerTitle->font();
	titleFont.setBold(true);
	titleFont.setPointSizeF(titleFont.pointSizeF() + 2.0);
	m_headerTitle->setFont(titleFont);
	headerLayout->addWidget(m_headerTitle);

	m_headerMeta = new QLabel;
	m_headerMeta->setObjectName(QStringLiteral("moduleMeta"));
	m_headerMeta->setWordWrap(true);
	headerLayout->addWidget(m_headerMeta);

	m_headerDescription = new QLabel;
	m_headerDescription->setObjectName(QStringLiteral("packBrowserDescription"));
	m_headerDescription->setWordWrap(true);
	headerLayout->addWidget(m_headerDescription);

	rightLayout->addWidget(headerCard);

	// Compatible Mod Packs checklist
	m_modsHeader = new QLabel(tr("Compatible Mod Packs"));
	m_modsHeader->setObjectName(QStringLiteral("packBrowserModsHeader"));
	QFont boldFont = m_modsHeader->font();
	boldFont.setBold(true);
	m_modsHeader->setFont(boldFont);
	rightLayout->addWidget(m_modsHeader);

	m_modList = new QListWidget;
	m_modList->setObjectName(QStringLiteral("packBrowserMods"));
	m_modList->setAccessibleName(tr("Compatible mod packs"));
	m_modList->setAccessibleDescription(tr("Check one or more compatible mod packs to layer their entities, things, specials, smart tags, and compiler flags onto the game pack."));
	m_modList->setAlternatingRowColors(true);
	m_modList->setMaximumHeight(122);
	m_modList->setMinimumHeight(76);
	rightLayout->addWidget(m_modList);

	// Live composition preview tabs
	m_previewTabs = new QTabWidget;
	m_previewTabs->setObjectName(QStringLiteral("packBrowserPreviewTabs"));
	m_previewTabs->setAccessibleName(tr("Resolved pack preview"));

	// Tab 1: Overview
	m_overviewView = new QTextBrowser;
	m_overviewView->setObjectName(QStringLiteral("packBrowserOverview"));
	m_overviewView->setAccessibleName(tr("Resolved pack overview"));
	m_overviewView->setOpenExternalLinks(false);
	m_previewTabs->addTab(m_overviewView, tr("Overview"));

	// Tab 2: Entities / Things
	auto* entitiesTab = new QWidget;
	auto* entitiesLayout = new QVBoxLayout(entitiesTab);
	entitiesLayout->setContentsMargins(6, 6, 6, 6);
	entitiesLayout->setSpacing(6);
	auto* entitiesTop = new QHBoxLayout;
	entitiesTop->setSpacing(6);
	m_entitiesFilter = new QLineEdit;
	m_entitiesFilter->setObjectName(QStringLiteral("packBrowserEntitiesFilter"));
	m_entitiesFilter->setAccessibleName(tr("Filter entities or things"));
	m_entitiesFilter->setPlaceholderText(tr("Filter classes, key names, DoomEd numbers, or descriptions…"));
	m_entitiesFilter->setClearButtonEnabled(true);
	entitiesTop->addWidget(m_entitiesFilter, 1);

	m_entitiesKindFilter = new QComboBox;
	m_entitiesKindFilter->setObjectName(QStringLiteral("packBrowserEntitiesKind"));
	m_entitiesKindFilter->setAccessibleName(tr("Entity kind or category filter"));
	m_entitiesKindFilter->setAccessibleDescription(tr("Filter the resolved entities or things list by entity kind, category, or mod layer."));
	m_entitiesKindFilter->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	entitiesTop->addWidget(m_entitiesKindFilter);

	m_entitiesCount = new QLabel;
	m_entitiesCount->setObjectName(QStringLiteral("moduleMeta"));
	entitiesTop->addWidget(m_entitiesCount);
	entitiesLayout->addLayout(entitiesTop);

	auto* entitiesSplitter = new QSplitter(Qt::Vertical);
	entitiesSplitter->setObjectName(QStringLiteral("packBrowserEntitiesSplitter"));
	entitiesSplitter->setChildrenCollapsible(false);

	m_entitiesTree = new QTreeWidget;
	m_entitiesTree->setObjectName(QStringLiteral("packBrowserEntitiesTree"));
	m_entitiesTree->setAccessibleName(tr("Entities and things in the resolved pack"));
	m_entitiesTree->setRootIsDecorated(false);
	m_entitiesTree->setUniformRowHeights(true);
	m_entitiesTree->setAlternatingRowColors(true);
	m_entitiesTree->setSortingEnabled(true);
	m_entitiesTree->sortByColumn(0, Qt::AscendingOrder);
	m_entitiesTree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_entitiesTree->setColumnCount(4);
	m_entitiesTree->setHeaderLabels({tr("Name"), tr("Kind / Category"), tr("Source"), tr("Description")});
	m_entitiesTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	m_entitiesTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_entitiesTree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	m_entitiesTree->header()->setSectionResizeMode(3, QHeaderView::Stretch);
	m_entitiesTree->setMinimumHeight(135);
	entitiesSplitter->addWidget(m_entitiesTree);

	m_entityDetails = new QTextBrowser;
	m_entityDetails->setObjectName(QStringLiteral("packBrowserEntityDetails"));
	m_entityDetails->setAccessibleName(tr("Selected entity or thing schema details"));
	m_entityDetails->setAccessibleDescription(tr("Displays keys, types, choices, defaults, spawnflags, bounding box, and provenance for the highlighted entity or thing."));
	m_entityDetails->setOpenExternalLinks(false);
	m_entityDetails->setMinimumHeight(130);
	entitiesSplitter->addWidget(m_entityDetails);
	entitiesSplitter->setStretchFactor(0, 3);
	entitiesSplitter->setStretchFactor(1, 2);

	entitiesLayout->addWidget(entitiesSplitter, 1);
	m_previewTabs->addTab(entitiesTab, tr("Entities / Things"));

	// Tab 3: Specials & Flags
	m_specialsTree = new QTreeWidget;
	m_specialsTree->setObjectName(QStringLiteral("packBrowserSpecialsTree"));
	m_specialsTree->setAccessibleName(tr("Specials and flags in the resolved pack"));
	m_specialsTree->setUniformRowHeights(true);
	m_specialsTree->setAlternatingRowColors(true);
	m_specialsTree->setColumnCount(3);
	m_specialsTree->setHeaderLabels({tr("ID / Bit"), tr("Label"), tr("Details")});
	m_specialsTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	m_specialsTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_specialsTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
	m_previewTabs->addTab(m_specialsTree, tr("Specials & Flags"));

	// Tab 4: Smart Tags
	m_tagsTree = new QTreeWidget;
	m_tagsTree->setObjectName(QStringLiteral("packBrowserTagsTree"));
	m_tagsTree->setAccessibleName(tr("Smart filter tags in the resolved pack"));
	m_tagsTree->setRootIsDecorated(false);
	m_tagsTree->setUniformRowHeights(true);
	m_tagsTree->setAlternatingRowColors(true);
	m_tagsTree->setSortingEnabled(true);
	m_tagsTree->sortByColumn(0, Qt::AscendingOrder);
	m_tagsTree->setColumnCount(4);
	m_tagsTree->setHeaderLabels({tr("Tag"), tr("Match"), tr("Patterns / Flags"), tr("Texture")});
	m_tagsTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	m_tagsTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_tagsTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);
	m_tagsTree->header()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
	m_previewTabs->addTab(m_tagsTree, tr("Smart Tags"));

	rightLayout->addWidget(m_previewTabs, 1);
	splitter->addWidget(rightPane);
	splitter->setStretchFactor(0, 2);
	splitter->setStretchFactor(1, 3);
	rootLayout->addWidget(splitter, 1);

	// Footer action bar
	auto* footer = new QHBoxLayout;
	footer->setSpacing(8);

	auto* importButton = new QPushButton(studioIcon(QStringLiteral("import")), tr("Import Pack…"));
	importButton->setObjectName(QStringLiteral("packBrowserImport"));
	importButton->setAccessibleName(tr("Import custom pack file"));
	importButton->setToolTip(tr("Load a custom .sloppack.json pack or a TrenchBroom GameConfig.cfg file."));
	footer->addWidget(importButton);

	m_exportButton = new QPushButton(studioIcon(QStringLiteral("export")), tr("Export…"));
	m_exportButton->setObjectName(QStringLiteral("packBrowserExport"));
	m_exportButton->setAccessibleName(tr("Export resolved pack"));
	auto* exportMenu = new QMenu(m_exportButton);
	QAction* exportJson = exportMenu->addAction(tr("Export as SlopStudio Pack (.sloppack.json)…"));
	QAction* exportFgd = exportMenu->addAction(tr("Export Entities as Valve FGD (.fgd)…"));
	QAction* exportDef = exportMenu->addAction(tr("Export Entities as Radiant DEF (.def)…"));
	m_exportButton->setMenu(exportMenu);
	footer->addWidget(m_exportButton);

	m_syncModsCheck = new QCheckBox(tr("Sync mod folders to map (_tb_mod)"));
	m_syncModsCheck->setObjectName(QStringLiteral("packBrowserSyncMods"));
	m_syncModsCheck->setAccessibleName(tr("Synchronise selected mod folders to the map's _tb_mod key"));
	m_syncModsCheck->setChecked(false);
	m_syncModsCheck->setVisible(allowModSync);
	footer->addWidget(m_syncModsCheck);

	footer->addStretch(1);

	auto* autoButton = new QPushButton(tr("Use Auto-Detect"));
	autoButton->setObjectName(QStringLiteral("packBrowserAuto"));
	autoButton->setAccessibleName(tr("Reset to automatic game and mod pack detection"));
	footer->addWidget(autoButton);

	m_applyButton = new QPushButton(studioIcon(QStringLiteral("check")), tr("Apply Pack"));
	m_applyButton->setObjectName(QStringLiteral("packBrowserApply"));
	m_applyButton->setAccessibleName(tr("Apply selected game and mod pack to the level editor"));
	m_applyButton->setDefault(true);
	footer->addWidget(m_applyButton);

	auto* cancelButton = new QPushButton(tr("Close"));
	cancelButton->setObjectName(QStringLiteral("packBrowserClose"));
	footer->addWidget(cancelButton);

	rootLayout->addLayout(footer);

	// Signal wiring
	connect(m_filter, &QLineEdit::textChanged, this, &LevelGamePacksDialog::rebuildGameTree);
	connect(m_engineFilter, &QComboBox::currentIndexChanged, this, &LevelGamePacksDialog::rebuildGameTree);
	connect(m_entitiesFilter, &QLineEdit::textChanged, this, &LevelGamePacksDialog::refreshEntitiesTab);
	connect(m_entitiesKindFilter, &QComboBox::currentIndexChanged, this, &LevelGamePacksDialog::refreshEntitiesTab);
	connect(m_entitiesTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem*, QTreeWidgetItem*) { refreshSelectedEntityDetails(); });
	connect(m_entitiesTree, &QTreeWidget::customContextMenuRequested, this, &LevelGamePacksDialog::showEntitiesContextMenu);
	connect(m_gameTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
		if (!current) {
			return;
		}
		const QString id = current->data(0, kPackIdRole).toString();
		if (id.isEmpty()) {
			return;
		}
		const QStringList preserveMods = (id == m_selectedGameId) ? checkedModIds() : QStringList();
		m_selectedGameId = id;
		rebuildModList(id, preserveMods);
		refreshCompositionPreview();
	});
	connect(m_modList, &QListWidget::itemChanged, this, [this](QListWidgetItem*) {
		if (!m_updatingMods) {
			refreshCompositionPreview();
		}
	});
	connect(importButton, &QPushButton::clicked, this, &LevelGamePacksDialog::importCustomPack);
	connect(exportJson, &QAction::triggered, this, [this]() { exportCurrentPack(QStringLiteral("json")); });
	connect(exportFgd, &QAction::triggered, this, [this]() { exportCurrentPack(QStringLiteral("fgd")); });
	connect(exportDef, &QAction::triggered, this, [this]() { exportCurrentPack(QStringLiteral("def")); });
	connect(autoButton, &QPushButton::clicked, this, [this]() {
		m_resetToAuto = true;
		accept();
	});
	connect(m_applyButton, &QPushButton::clicked, this, [this]() {
		m_resetToAuto = false;
		accept();
	});
	connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);

	rebuildGameTree();
	selectGamePack(m_selectedGameId);
	rebuildModList(m_selectedGameId, m_initialModIds);
	refreshCompositionPreview();
}

QString LevelGamePacksDialog::selectedGamePackId() const
{
	return m_selectedGameId;
}

QStringList LevelGamePacksDialog::selectedModPackIds() const
{
	return checkedModIds();
}

bool LevelGamePacksDialog::syncMapModsRequested() const
{
	return m_syncModsCheck && m_syncModsCheck->isVisible() && m_syncModsCheck->isChecked();
}

QStringList LevelGamePacksDialog::checkedModIds() const
{
	QStringList ids;
	if (!m_modList) {
		return ids;
	}
	for (int row = 0; row < m_modList->count(); ++row) {
		const QListWidgetItem* item = m_modList->item(row);
		if (item && item->checkState() == Qt::Checked) {
			const QString id = item->data(kModIdRole).toString();
			if (!id.isEmpty()) {
				ids << id;
			}
		}
	}
	return ids;
}

void LevelGamePacksDialog::rebuildGameTree()
{
	const QString needle = m_filter ? m_filter->text().trimmed().toLower() : QString();
	const QString engineId = m_engineFilter ? m_engineFilter->currentData().toString() : QString();
	const QString previousId = m_selectedGameId;

	const QSignalBlocker blocker(m_gameTree);
	m_gameTree->clear();

	QVector<LevelGamePack> allGames = builtinLevelGamePacks();
	for (const LevelGamePack& custom : std::as_const(m_customGames)) {
		allGames.push_back(custom);
	}

	QHash<int, QTreeWidgetItem*> groups;
	int visibleGames = 0;
	int totalMods = builtinLevelModPacks().size() + m_customMods.size();
	QTreeWidgetItem* restoreItem = nullptr;

	for (const LevelGamePack& pack : std::as_const(allGames)) {
		if (!engineId.isEmpty() && gameEngineFamilyId(pack.engineFamily) != engineId) {
			continue;
		}
		const QVector<LevelModPack> mods = levelModPacksForGame(pack.id, m_customMods);
		if (!needle.isEmpty()) {
			bool matched = pack.displayName.toLower().contains(needle) || pack.id.toLower().contains(needle)
				|| pack.developer.toLower().contains(needle) || pack.engineVariant.toLower().contains(needle)
				|| pack.description.toLower().contains(needle);
			if (!matched) {
				for (const LevelModPack& mod : mods) {
					if (mod.displayName.toLower().contains(needle) || mod.shortName.toLower().contains(needle)
						|| mod.id.toLower().contains(needle) || mod.modDirectory.toLower().contains(needle)) {
						matched = true;
						break;
					}
				}
			}
			if (!matched) {
				continue;
			}
		}

		const int familyKey = static_cast<int>(pack.engineFamily);
		QTreeWidgetItem*& group = groups[familyKey];
		if (!group) {
			group = new QTreeWidgetItem(m_gameTree, {engineGroupLabel(pack.engineFamily), QString(), QString()});
			group->setFlags(Qt::ItemIsEnabled);
			QFont bold = group->font(0);
			bold.setBold(true);
			group->setFont(0, bold);
			group->setFirstColumnSpanned(true);
			group->setExpanded(true);
		}
		const QString title = pack.builtin ? pack.displayName : tr("%1 (Custom)").arg(pack.displayName);
		const QString year = pack.releaseYear > 0 ? QString::number(pack.releaseYear) : QStringLiteral("—");
		const QString modCountText = mods.isEmpty() ? QStringLiteral("—") : QString::number(mods.size());
		auto* item = new QTreeWidgetItem(group, {title, year, modCountText});
		item->setData(0, kPackIdRole, pack.id);
		item->setToolTip(0, tr("%1 (%2)\n%3").arg(pack.displayName, pack.engineVariant, pack.description));
		item->setTextAlignment(1, Qt::AlignCenter);
		item->setTextAlignment(2, Qt::AlignCenter);
		++visibleGames;
		if (pack.id == previousId) {
			restoreItem = item;
		}
	}

	if (m_catalogCount) {
		m_catalogCount->setText(tr("%n game pack(s), %1 mod pack(s)", nullptr, visibleGames).arg(totalMods));
	}
	if (restoreItem) {
		m_gameTree->setCurrentItem(restoreItem);
	}
}

void LevelGamePacksDialog::selectGamePack(const QString& gamePackId)
{
	if (!m_gameTree) {
		return;
	}
	for (int i = 0; i < m_gameTree->topLevelItemCount(); ++i) {
		QTreeWidgetItem* group = m_gameTree->topLevelItem(i);
		for (int j = 0; j < group->childCount(); ++j) {
			QTreeWidgetItem* item = group->child(j);
			if (item->data(0, kPackIdRole).toString().compare(gamePackId, Qt::CaseInsensitive) == 0) {
				const QSignalBlocker blocker(m_gameTree);
				m_gameTree->setCurrentItem(item);
				m_gameTree->scrollToItem(item);
				m_selectedGameId = item->data(0, kPackIdRole).toString();
				return;
			}
		}
	}
}

void LevelGamePacksDialog::rebuildModList(const QString& gamePackId, const QStringList& checkedModIds)
{
	const QScopedValueRollback<bool> guard(m_updatingMods, true);
	const QSignalBlocker blocker(m_modList);
	m_modList->clear();

	const QVector<LevelModPack> mods = levelModPacksForGame(gamePackId, m_customMods);
	if (m_modsHeader) {
		m_modsHeader->setText(mods.isEmpty()
				? tr("Compatible Mod Packs (none built in for this game — import a custom mod pack below)")
				: tr("Compatible Mod Packs (%n available)", nullptr, static_cast<int>(mods.size())));
	}
	for (const LevelModPack& mod : mods) {
		QString label = mod.displayName;
		if (!mod.modDirectory.isEmpty()) {
			label += QStringLiteral("  [%1]").arg(mod.modDirectory);
		}
		if (mod.releaseYear > 0) {
			label += QStringLiteral(" (%1)").arg(mod.releaseYear);
		}
		if (!mod.builtin) {
			label += tr(" — Custom");
		}
		auto* item = new QListWidgetItem(label, m_modList);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
		item->setData(kModIdRole, mod.id);
		item->setCheckState(checkedModIds.contains(mod.id, Qt::CaseInsensitive) ? Qt::Checked : Qt::Unchecked);
		item->setToolTip(tr("%1\nAuthor: %2\n%3").arg(mod.displayName, mod.author.isEmpty() ? tr("Community") : mod.author, mod.description));
	}
}

void LevelGamePacksDialog::refreshCompositionPreview()
{
	m_resolved = resolveLevelGamePack(m_selectedGameId, checkedModIds(), m_customGames, m_customMods);
	const bool valid = m_resolved.valid;
	if (m_applyButton) {
		m_applyButton->setEnabled(valid);
	}
	if (m_exportButton) {
		m_exportButton->setEnabled(valid);
	}
	if (!valid) {
		m_headerTitle->setText(tr("Select a game pack"));
		m_headerMeta->clear();
		m_headerDescription->clear();
		m_overviewView->clear();
		m_entitiesTree->clear();
		if (m_entityDetails) {
			m_entityDetails->clear();
		}
		m_specialsTree->clear();
		m_tagsTree->clear();
		return;
	}

	const LevelGamePack& game = m_resolved.game;
	m_headerTitle->setText(m_resolved.compositeDisplayName());
	QStringList metaParts;
	metaParts << gameEngineFamilyDisplayName(game.engineFamily);
	if (!game.engineVariant.isEmpty()) {
		metaParts << game.engineVariant;
	}
	if (game.releaseYear > 0) {
		metaParts << QString::number(game.releaseYear);
	}
	if (!game.developer.isEmpty()) {
		metaParts << game.developer;
	}
	metaParts << levelPackMapDialectDisplayName(game.defaultDialect);
	m_headerMeta->setText(metaParts.join(QStringLiteral(" · ")));
	m_headerDescription->setText(game.description);

	// Overview HTML summary
	QString html;
	html += QStringLiteral("<h3>%1</h3>").arg(htmlEsc(m_resolved.compositeDisplayName()));
	html += QStringLiteral("<p>%1</p>").arg(htmlEsc(game.description));
	html += QStringLiteral("<table>");
	const auto row = [&html](const QString& key, const QString& val) {
		if (!val.isEmpty()) {
			html += QStringLiteral("<tr><td style='padding:2px 12px 2px 0;font-weight:bold;'>%1</td><td style='padding:2px 0;'>%2</td></tr>")
						.arg(htmlEsc(key), htmlEsc(val));
		}
	};
	row(tr("Pack ID"), game.id);
	row(tr("Game Key"), game.gameKey);
	row(tr("Map Dialect"), levelPackMapDialectDisplayName(game.defaultDialect));
	if (!m_resolved.udmfNamespace.isEmpty()) {
		row(tr("UDMF Namespace"), m_resolved.udmfNamespace);
	}
	if (!game.defaultMapMarker.isEmpty()) {
		row(tr("Default Map Marker"), game.defaultMapMarker);
	}
	row(tr("Base Folder"), game.baseGameDirectory);
	if (!game.expectedPackages.isEmpty()) {
		row(tr("Expected Packages"), game.expectedPackages.join(QStringLiteral(", ")));
	}
	if (!m_resolved.modDirectories.isEmpty()) {
		row(tr("Active Mod Folders (_tb_mod)"), m_resolved.modDirectories.join(QStringLiteral("; ")));
	}
	row(tr("Compiler Profile"),
		m_resolved.compilerExtraArguments.isEmpty()
			? game.compiler.compilerProfileId
			: QStringLiteral("%1 (%2)").arg(game.compiler.compilerProfileId, m_resolved.compilerExtraArguments.join(QLatin1Char(' '))));
	row(tr("Package Format"), game.compiler.packageFormat);
	if (game.softBoundsExtent > 0.0) {
		row(tr("Soft Bounds"), QStringLiteral("±%1").arg(static_cast<int>(game.softBoundsExtent)));
	}
	if (!game.defaultPlayerStartClass.isEmpty()) {
		row(tr("Default Player Start"), game.defaultPlayerStartClass);
	}
	QStringList mats;
	if (!game.materials.wall.isEmpty()) {
		mats << tr("Wall: %1").arg(game.materials.wall);
	}
	if (!game.materials.floor.isEmpty()) {
		mats << tr("Floor: %1").arg(game.materials.floor);
	}
	if (!game.materials.ceiling.isEmpty()) {
		mats << tr("Ceiling: %1").arg(game.materials.ceiling);
	}
	if (!game.materials.caulk.isEmpty()) {
		mats << tr("Caulk: %1").arg(game.materials.caulk);
	}
	if (!game.materials.clip.isEmpty()) {
		mats << tr("Clip: %1").arg(game.materials.clip);
	}
	if (!game.materials.visportal.isEmpty()) {
		mats << tr("Visportal: %1").arg(game.materials.visportal);
	}
	row(tr("Starter & Utility Materials"), mats.join(QStringLiteral("  |  ")));
	html += QStringLiteral("</table>");

	if (!m_resolved.mods.isEmpty()) {
		html += QStringLiteral("<h4>%1</h4><ul>").arg(htmlEsc(tr("Active Mod Layers")));
		for (const LevelModPack& mod : std::as_const(m_resolved.mods)) {
			html += QStringLiteral("<li><b>%1</b>").arg(htmlEsc(mod.displayName));
			if (!mod.modDirectory.isEmpty()) {
				html += QStringLiteral(" (<code>%1</code>)").arg(htmlEsc(mod.modDirectory));
			}
			html += QStringLiteral(" — %1</li>").arg(htmlEsc(mod.description));
		}
		html += QStringLiteral("</ul>");
	}
	if (!m_resolved.warnings.isEmpty()) {
		html += QStringLiteral("<h4>%1</h4><ul>").arg(htmlEsc(tr("Warnings")));
		for (const QString& warn : std::as_const(m_resolved.warnings)) {
			html += QStringLiteral("<li>%1</li>").arg(htmlEsc(warn));
		}
		html += QStringLiteral("</ul>");
	}
	m_overviewView->setHtml(html);

	rebuildEntitiesKindFilter();
	refreshEntitiesTab();
	refreshSpecialsAndFlagsTab();
	refreshTagsTab();
}

void LevelGamePacksDialog::rebuildEntitiesKindFilter()
{
	if (!m_entitiesKindFilter) {
		return;
	}
	const QString previous = m_entitiesKindFilter->currentData().toString();
	const QSignalBlocker blocker(m_entitiesKindFilter);
	m_entitiesKindFilter->clear();

	if (m_resolved.game.engineFamily == GameEngineFamily::IdTech1) {
		m_entitiesKindFilter->addItem(tr("All Categories"), QString());
		QSet<QString> seen;
		QStringList categories;
		bool hasModThing = false;
		for (const LevelPackDoomThing& thing : std::as_const(m_resolved.doomThings)) {
			const QString cat = thing.category.trimmed();
			if (!cat.isEmpty() && !seen.contains(cat)) {
				seen.insert(cat);
				categories << cat;
			}
			if (isModEntitySource(thing.sourcePackId, m_resolved)) {
				hasModThing = true;
			}
		}
		std::sort(categories.begin(), categories.end(), [](const QString& a, const QString& b) {
			return a.compare(b, Qt::CaseInsensitive) < 0;
		});
		for (const QString& cat : std::as_const(categories)) {
			m_entitiesKindFilter->addItem(cat, QStringLiteral("cat:") + cat);
		}
		if (hasModThing || !m_resolved.mods.isEmpty()) {
			m_entitiesKindFilter->addItem(tr("Mod-Added Only"), QStringLiteral("mod"));
		}
	} else {
		m_entitiesKindFilter->addItem(tr("All Kinds"), QString());
		m_entitiesKindFilter->addItem(tr("Point Entities"), QStringLiteral("point"));
		m_entitiesKindFilter->addItem(tr("Brush Entities"), QStringLiteral("brush"));
		m_entitiesKindFilter->addItem(tr("Base Classes"), QStringLiteral("base"));
		if (!m_resolved.mods.isEmpty()) {
			m_entitiesKindFilter->addItem(tr("Mod-Added Only"), QStringLiteral("mod"));
		}
	}

	const int restoreIdx = m_entitiesKindFilter->findData(previous);
	m_entitiesKindFilter->setCurrentIndex(restoreIdx >= 0 ? restoreIdx : 0);
}

void LevelGamePacksDialog::refreshEntitiesTab()
{
	const QString previousKey = m_entitiesTree->currentItem() ? m_entitiesTree->currentItem()->data(0, Qt::UserRole).toString() : QString();
	const QSignalBlocker blocker(m_entitiesTree);
	const bool wasSorting = m_entitiesTree->isSortingEnabled();
	const int sortCol = m_entitiesTree->sortColumn();
	const Qt::SortOrder sortOrder = m_entitiesTree->header()->sortIndicatorOrder();
	m_entitiesTree->setSortingEnabled(false);
	m_entitiesTree->clear();

	const QString needle = m_entitiesFilter ? m_entitiesFilter->text().trimmed().toLower() : QString();
	const QString kindFilter = m_entitiesKindFilter ? m_entitiesKindFilter->currentData().toString() : QString();
	const qreal dpr = devicePixelRatioF();

	QTreeWidgetItem* toSelect = nullptr;
	if (m_resolved.game.engineFamily == GameEngineFamily::IdTech1) {
		m_entitiesTree->setHeaderLabels({tr("DoomEd # / Name"), tr("Category"), tr("Source"), tr("Description")});
		int shown = 0;
		for (const LevelPackDoomThing& thing : std::as_const(m_resolved.doomThings)) {
			if (kindFilter == QStringLiteral("mod")) {
				if (!isModEntitySource(thing.sourcePackId, m_resolved)) {
					continue;
				}
			} else if (kindFilter.startsWith(QStringLiteral("cat:"))) {
				const QString wantCat = kindFilter.mid(4);
				if (thing.category.compare(wantCat, Qt::CaseInsensitive) != 0) {
					continue;
				}
			}
			const QString numberStr = QString::number(thing.type);
			if (!needle.isEmpty() && !thing.name.toLower().contains(needle) && !numberStr.contains(needle)
				&& !thing.category.toLower().contains(needle) && !thing.description.toLower().contains(needle)
				&& !thing.sourcePackId.toLower().contains(needle)) {
				continue;
			}
			const QString source = thing.sourcePackId.isEmpty() ? m_resolved.game.shortName : thing.sourcePackId;
			auto* item = new PackEntityTreeItem(m_entitiesTree,
				{QStringLiteral("%1  %2").arg(thing.type).arg(thing.name), thing.category, source, thing.description});
			const QColor swatch(std::clamp(thing.color[0], 0, 255), std::clamp(thing.color[1], 0, 255), std::clamp(thing.color[2], 0, 255));
			item->setIcon(0, makeEntityColorSwatchIcon(swatch, dpr, false));
			item->setData(0, Qt::UserRole, numberStr);
			item->setData(0, kSortNumberRole, thing.type);
			item->setData(0, kEntityCopyPrimaryRole, numberStr);
			item->setData(0, kEntityCopySecondaryRole, thing.name);
			item->setToolTip(3, tr("Radius %1, Height %2 — %3").arg(thing.radius).arg(thing.height).arg(thing.description));
			if (!toSelect || numberStr == previousKey) {
				toSelect = item;
			}
			++shown;
		}
		if (wasSorting) {
			m_entitiesTree->setSortingEnabled(true);
			m_entitiesTree->sortItems(sortCol >= 0 ? sortCol : 0, sortOrder);
		}
		m_entitiesCount->setText(tr("%1 / %n thing(s)", nullptr, static_cast<int>(m_resolved.doomThings.size())).arg(shown));
		m_previewTabs->setTabText(1, tr("Things (%n)", nullptr, static_cast<int>(m_resolved.doomThings.size())));
		if (toSelect) {
			m_entitiesTree->setCurrentItem(toSelect);
		}
		refreshSelectedEntityDetails();
		return;
	}

	m_entitiesTree->setHeaderLabels({tr("Classname"), tr("Kind & Schema"), tr("Source"), tr("Description")});
	int shown = 0;
	for (const EntityClassDefinition& cls : std::as_const(m_resolved.entities.classes)) {
		if (kindFilter == QStringLiteral("point") && cls.kind != EntityClassKind::Point) {
			continue;
		}
		if (kindFilter == QStringLiteral("brush") && cls.kind != EntityClassKind::Brush) {
			continue;
		}
		if (kindFilter == QStringLiteral("base") && cls.kind != EntityClassKind::Base) {
			continue;
		}
		if (kindFilter == QStringLiteral("mod") && !isModEntitySource(cls.sourcePath, m_resolved)) {
			continue;
		}
		bool keyMatch = false;
		if (!needle.isEmpty()) {
			for (const EntityKeyDefinition& k : cls.keys) {
				if (k.key.toLower().contains(needle) || k.description.toLower().contains(needle)) {
					keyMatch = true;
					break;
				}
			}
		}
		if (!needle.isEmpty() && !cls.className.toLower().contains(needle) && !cls.description.toLower().contains(needle)
			&& !cls.spawnClass.toLower().contains(needle) && !cls.sourcePath.toLower().contains(needle) && !keyMatch) {
			continue;
		}
		const QString kindText = cls.kind == EntityClassKind::Point ? tr("Point")
			: cls.kind == EntityClassKind::Brush                    ? tr("Brush")
																	: tr("Base");
		const QString schema = tr("%1 (%2 keys, %3 flags)").arg(kindText).arg(cls.keys.size()).arg(cls.spawnflags.size());
		const QString src = cls.sourcePath.section(QLatin1Char(':'), -1);
		auto* item = new PackEntityTreeItem(m_entitiesTree, {cls.className, schema, src, cls.description.simplified()});
		item->setData(0, Qt::UserRole, cls.className);
		item->setData(0, kEntityCopyPrimaryRole, cls.className);
		item->setData(0, kEntityCopySecondaryRole, cls.description.simplified());
		if (cls.hasColor) {
			const QColor swatch(std::clamp(cls.color[0], 0, 255), std::clamp(cls.color[1], 0, 255), std::clamp(cls.color[2], 0, 255));
			item->setIcon(0, makeEntityColorSwatchIcon(swatch, dpr, cls.kind == EntityClassKind::Brush));
		}
		item->setToolTip(3, cls.description);
		if (!toSelect || cls.className.compare(previousKey, Qt::CaseInsensitive) == 0) {
			toSelect = item;
		}
		++shown;
	}
	if (wasSorting) {
		m_entitiesTree->setSortingEnabled(true);
		m_entitiesTree->sortItems(sortCol >= 0 ? sortCol : 0, sortOrder);
	}
	m_entitiesCount->setText(tr("%1 / %n class(es)", nullptr, static_cast<int>(m_resolved.entities.classes.size())).arg(shown));
	m_previewTabs->setTabText(1, tr("Entities (%n)", nullptr, static_cast<int>(m_resolved.entities.classes.size())));
	if (toSelect) {
		m_entitiesTree->setCurrentItem(toSelect);
	}
	refreshSelectedEntityDetails();
}

void LevelGamePacksDialog::showEntitiesContextMenu(const QPoint& pos)
{
	if (!m_entitiesTree) {
		return;
	}
	QTreeWidgetItem* item = m_entitiesTree->itemAt(pos);
	if (!item) {
		return;
	}
	m_entitiesTree->setCurrentItem(item);
	const bool isDoom = m_resolved.game.engineFamily == GameEngineFamily::IdTech1;
	const QString primary = item->data(0, kEntityCopyPrimaryRole).toString();
	const QString secondary = item->data(0, kEntityCopySecondaryRole).toString();
	const QString desc = item->text(3).trimmed();

	QMenu menu(this);
	if (!primary.isEmpty()) {
		menu.addAction(studioIcon(QStringLiteral("copy")), isDoom ? tr("Copy DoomEd Number (%1)").arg(primary) : tr("Copy Classname"), this,
			[primary]() {
				if (QClipboard* cb = QApplication::clipboard()) {
					cb->setText(primary);
				}
			});
	}
	if (isDoom && !secondary.isEmpty()) {
		menu.addAction(tr("Copy Thing Name"), this, [secondary]() {
			if (QClipboard* cb = QApplication::clipboard()) {
				cb->setText(secondary);
			}
		});
	}
	if (!desc.isEmpty()) {
		menu.addAction(tr("Copy Description"), this, [desc]() {
			if (QClipboard* cb = QApplication::clipboard()) {
				cb->setText(desc);
			}
		});
	}
	if (!menu.isEmpty()) {
		menu.exec(m_entitiesTree->viewport()->mapToGlobal(pos));
	}
}

void LevelGamePacksDialog::refreshSelectedEntityDetails()
{
	if (!m_entityDetails) {
		return;
	}
	const StudioThemeColors& colors = currentStudioTheme().colors;
	const QString muted = colors.textMuted.name();
	const QString border = colors.borderSubtle.name();
	const QString chipBg = colors.panelRaised.name();
	const QString accent = colors.accent.name();
	const QString warning = colors.warning.name();

	const auto pill = [&chipBg, &border](const QString& text, const QString& fg = {}) {
		const QString colorStyle = fg.isEmpty() ? QString() : QStringLiteral("color:%1;").arg(fg);
		return QStringLiteral("<span style='background:%1;border:1px solid %2;padding:1px 6px;font-size:90%;%3'>%4</span>")
			.arg(chipBg, border, colorStyle, htmlEsc(text));
	};

	const QTreeWidgetItem* current = m_entitiesTree ? m_entitiesTree->currentItem() : nullptr;
	if (!current || !m_resolved.valid) {
		m_entityDetails->setHtml(QStringLiteral("<p style='color:%1;'>%2</p>")
									 .arg(muted, htmlEsc(tr("Select an entity or thing above to inspect its full key schema, choices, defaults, and spawnflags."))));
		return;
	}
	const QString selectedKey = current->data(0, Qt::UserRole).toString();
	if (m_resolved.game.engineFamily == GameEngineFamily::IdTech1) {
		bool ok = false;
		const int type = selectedKey.toInt(&ok);
		LevelPackDoomThing thing;
		if (!ok || !m_resolved.findDoomThing(type, &thing)) {
			m_entityDetails->clear();
			return;
		}
		const QString source = thing.sourcePackId.isEmpty() ? m_resolved.game.displayName : thing.sourcePackId;
		const QColor swatch(std::clamp(thing.color[0], 0, 255), std::clamp(thing.color[1], 0, 255), std::clamp(thing.color[2], 0, 255));
		QString html;
		html += QStringLiteral("<div style='margin:0 0 6px 0;'>"
							   "<span style='color:%1;font-size:115%;'>&#9632;</span> "
							   "<b style='font-size:108%;'>%2</b> "
							   "%3 %4 %5</div>")
					.arg(swatch.name(), htmlEsc(thing.name), pill(QStringLiteral("#%1").arg(thing.type), accent), pill(thing.category), pill(source, muted));
		if (!thing.description.isEmpty()) {
			html += QStringLiteral("<p style='margin:0 0 6px 0;'>%1</p>").arg(htmlEsc(thing.description));
		}
		html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='2'>");
		html += QStringLiteral("<tr><td style='padding:2px 10px 2px 0;color:%1;white-space:nowrap;border-top:1px solid %2;'>%3</td>"
							   "<td style='padding:2px 0;border-top:1px solid %2;'>%4</td></tr>")
					.arg(muted, border, htmlEsc(tr("Footprint")), htmlEsc(tr("Radius %1 × Height %2").arg(thing.radius).arg(thing.height)));
		html += QStringLiteral("<tr><td style='padding:2px 10px 2px 0;color:%1;white-space:nowrap;border-top:1px solid %2;'>%3</td>"
							   "<td style='padding:2px 0;border-top:1px solid %2;'>%4</td></tr>")
					.arg(muted, border, htmlEsc(tr("Source Pack")), htmlEsc(source));
		html += QStringLiteral("</table>");
		m_entityDetails->setHtml(html);
		return;
	}

	EntityClassDefinition cls;
	if (!m_resolved.entities.classForName(selectedKey, &cls)) {
		m_entityDetails->clear();
		return;
	}
	const QString kindText = cls.kind == EntityClassKind::Point ? tr("Point entity")
		: cls.kind == EntityClassKind::Brush                    ? tr("Brush entity")
																: tr("Base class");
	const QString srcName = cls.sourcePath.section(QLatin1Char(':'), -1);
	QString swatchSpan;
	if (cls.hasColor) {
		const QColor swatch(std::clamp(cls.color[0], 0, 255), std::clamp(cls.color[1], 0, 255), std::clamp(cls.color[2], 0, 255));
		const QString glyph = cls.kind == EntityClassKind::Brush ? QStringLiteral("&#9633;") : QStringLiteral("&#9632;");
		swatchSpan = QStringLiteral("<span style='color:%1;font-size:115%;'>%2</span> ").arg(swatch.name(), glyph);
	}
	QString html;
	html += QStringLiteral("<div style='margin:0 0 6px 0;'>%1<b style='font-size:108%;'><code>%2</code></b> %3")
				.arg(swatchSpan, htmlEsc(cls.className), pill(kindText, accent));
	if (!srcName.isEmpty()) {
		html += QLatin1Char(' ') + pill(srcName, isModEntitySource(cls.sourcePath, m_resolved) ? warning : muted);
	}
	html += QStringLiteral("</div>");
	if (!cls.description.isEmpty()) {
		html += QStringLiteral("<p style='margin:0 0 6px 0;'>%1</p>").arg(htmlEsc(cls.description));
	}
	QStringList meta;
	if (cls.hasSize) {
		meta << tr("Bounds: (%1 %2 %3) to (%4 %5 %6)")
					.arg(cls.mins[0])
					.arg(cls.mins[1])
					.arg(cls.mins[2])
					.arg(cls.maxs[0])
					.arg(cls.maxs[1])
					.arg(cls.maxs[2]);
	}
	if (!cls.spawnClass.isEmpty()) {
		meta << tr("Spawn class: %1").arg(cls.spawnClass);
	}
	if (!cls.scriptObject.isEmpty()) {
		meta << tr("Script object: %1").arg(cls.scriptObject);
	}
	if (!cls.modelHint.isEmpty()) {
		meta << tr("Model: %1").arg(cls.modelHint);
	}
	if (!meta.isEmpty()) {
		html += QStringLiteral("<p style='margin:0 0 6px 0;color:%1;font-size:92%;'>%2</p>")
					.arg(muted, htmlEsc(meta.join(QStringLiteral("  ·  "))));
	}
	if (!cls.keys.isEmpty()) {
		html += QStringLiteral("<p style='margin:6px 0 3px 0;font-weight:bold;'>%1</p>")
					.arg(htmlEsc(tr("Keys (%n)", nullptr, static_cast<int>(cls.keys.size()))));
		html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='2'>");
		for (const EntityKeyDefinition& key : cls.keys) {
			QString desc = key.description;
			if (!key.choices.isEmpty()) {
				QStringList opts;
				for (const EntityKeyChoice& choice : key.choices) {
					opts << QStringLiteral("%1=%2").arg(choice.value, choice.label);
				}
				desc = desc.isEmpty() ? opts.join(QStringLiteral(", ")) : QStringLiteral("%1  [%2]").arg(desc, opts.join(QStringLiteral(", ")));
			}
			const QString keyHtml = key.required
				? QStringLiteral("<code><b>%1</b></code> <span style='color:%2;font-size:88%;'>(%3)</span>")
					  .arg(htmlEsc(key.key), warning, htmlEsc(tr("required")))
				: QStringLiteral("<code><b>%1</b></code>").arg(htmlEsc(key.key));
			const QString typeAndDef = key.defaultValue.isEmpty()
				? key.typeId
				: QStringLiteral("%1 = %2").arg(key.typeId, key.defaultValue);
			html += QStringLiteral("<tr><td style='padding:2px 8px 2px 0;white-space:nowrap;border-top:1px solid %1;'>%2</td>"
								   "<td style='padding:2px 8px 2px 0;white-space:nowrap;color:%3;border-top:1px solid %1;'><code>%4</code></td>"
								   "<td style='padding:2px 0;border-top:1px solid %1;'>%5</td></tr>")
						.arg(border, keyHtml, muted, htmlEsc(typeAndDef), htmlEsc(desc));
		}
		html += QStringLiteral("</table>");
	}
	if (!cls.spawnflags.isEmpty()) {
		html += QStringLiteral("<p style='margin:8px 0 3px 0;font-weight:bold;'>%1</p>")
					.arg(htmlEsc(tr("Spawnflags (%n)", nullptr, static_cast<int>(cls.spawnflags.size()))));
		html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='2'>");
		for (const EntitySpawnflagDefinition& flag : cls.spawnflags) {
			const quint32 mask = flag.bit >= 0 && flag.bit < 32 ? (1u << static_cast<unsigned>(flag.bit)) : 0u;
			html += QStringLiteral("<tr><td style='padding:2px 8px 2px 0;white-space:nowrap;border-top:1px solid %1;'><code>%2</code> <span style='color:%3;'>(bit %4)</span></td>"
								   "<td style='padding:2px 8px 2px 0;white-space:nowrap;font-weight:bold;border-top:1px solid %1;'>%5</td>"
								   "<td style='padding:2px 0;border-top:1px solid %1;'>%6</td></tr>")
						.arg(border)
						.arg(mask)
						.arg(muted)
						.arg(flag.bit)
						.arg(htmlEsc(flag.name), htmlEsc(flag.description));
		}
		html += QStringLiteral("</table>");
	}
	m_entityDetails->setHtml(html);
}

void LevelGamePacksDialog::refreshSpecialsAndFlagsTab()
{
	m_specialsTree->clear();
	const auto makeGroup = [this](const QString& title) {
		auto* group = new QTreeWidgetItem(m_specialsTree, {title, QString(), QString()});
		group->setFlags(Qt::ItemIsEnabled);
		QFont bold = group->font(0);
		bold.setBold(true);
		group->setFont(0, bold);
		group->setFirstColumnSpanned(true);
		group->setExpanded(true);
		return group;
	};

	if (m_resolved.game.engineFamily == GameEngineFamily::IdTech1) {
		if (!m_resolved.doomLineSpecials.isEmpty()) {
			QTreeWidgetItem* group = makeGroup(tr("Linedef Specials (%n)", nullptr, static_cast<int>(m_resolved.doomLineSpecials.size())));
			for (const LevelPackDoomSpecial& sp : std::as_const(m_resolved.doomLineSpecials)) {
				QString details = sp.description;
				QStringList args;
				for (const QString& arg : sp.argNames) {
					if (!arg.isEmpty()) {
						args << arg;
					}
				}
				if (!args.isEmpty()) {
					details += QStringLiteral("  [Args: %1]").arg(args.join(QStringLiteral(", ")));
				}
				new QTreeWidgetItem(group, {QString::number(sp.number), QStringLiteral("%1 (%2)").arg(sp.name, sp.category), details});
			}
		}
		if (!m_resolved.doomSectorSpecials.isEmpty()) {
			QTreeWidgetItem* group = makeGroup(tr("Sector Specials (%n)", nullptr, static_cast<int>(m_resolved.doomSectorSpecials.size())));
			for (const LevelPackDoomSpecial& sp : std::as_const(m_resolved.doomSectorSpecials)) {
				new QTreeWidgetItem(group, {QString::number(sp.number), QStringLiteral("%1 (%2)").arg(sp.name, sp.category), sp.description});
			}
		}
		if (!m_resolved.doomThingFlags.isEmpty()) {
			QTreeWidgetItem* group = makeGroup(tr("Thing Flags (%n)", nullptr, static_cast<int>(m_resolved.doomThingFlags.size())));
			for (const LevelPackFlagBit& bit : std::as_const(m_resolved.doomThingFlags)) {
				new QTreeWidgetItem(group, {QStringLiteral("0x%1").arg(bit.mask, 4, 16, QLatin1Char('0')), bit.label, bit.description});
			}
		}
		if (!m_resolved.doomLinedefFlags.isEmpty()) {
			QTreeWidgetItem* group = makeGroup(tr("Linedef Flags (%n)", nullptr, static_cast<int>(m_resolved.doomLinedefFlags.size())));
			for (const LevelPackFlagBit& bit : std::as_const(m_resolved.doomLinedefFlags)) {
				new QTreeWidgetItem(group, {QStringLiteral("0x%1").arg(bit.mask, 4, 16, QLatin1Char('0')), bit.label, bit.description});
			}
		}
		return;
	}

	if (!m_resolved.surfaceFlags.isEmpty()) {
		QTreeWidgetItem* group = makeGroup(tr("Surface Flags (%n)", nullptr, static_cast<int>(m_resolved.surfaceFlags.size())));
		for (const MaterialFlagDescriptor& flag : std::as_const(m_resolved.surfaceFlags)) {
			new QTreeWidgetItem(group, {QStringLiteral("0x%1").arg(flag.bit, 0, 16), QStringLiteral("%1 (%2)").arg(flag.displayName, flag.id), flag.description});
		}
	}
	if (!m_resolved.contentFlags.isEmpty()) {
		QTreeWidgetItem* group = makeGroup(tr("Content Flags (%n)", nullptr, static_cast<int>(m_resolved.contentFlags.size())));
		for (const MaterialFlagDescriptor& flag : std::as_const(m_resolved.contentFlags)) {
			new QTreeWidgetItem(group, {QStringLiteral("0x%1").arg(flag.bit, 0, 16), QStringLiteral("%1 (%2)").arg(flag.displayName, flag.id), flag.description});
		}
	}
	if (m_specialsTree->topLevelItemCount() == 0) {
		auto* note = new QTreeWidgetItem(m_specialsTree,
			{QStringLiteral("—"), tr("Material-driven surface properties"),
				tr("This engine controls collision, light, and rendering flags through material declarations or texture prefixes rather than per-face flag masks.")});
		note->setFlags(Qt::ItemIsEnabled);
	}
}

void LevelGamePacksDialog::refreshTagsTab()
{
	const bool wasSorting = m_tagsTree->isSortingEnabled();
	const int sortCol = m_tagsTree->sortColumn();
	const Qt::SortOrder sortOrder = m_tagsTree->header()->sortIndicatorOrder();
	m_tagsTree->setSortingEnabled(false);
	m_tagsTree->clear();
	for (const LevelFilterTag& tag : std::as_const(m_resolved.filterTags.tags)) {
		const QStringList rules = tag.patterns.isEmpty() ? tag.flagNames : tag.patterns;
		new QTreeWidgetItem(m_tagsTree, {tag.name, tagMatchLabel(tag.match), rules.join(QStringLiteral(", ")), tag.texture});
	}
	if (wasSorting) {
		m_tagsTree->setSortingEnabled(true);
		m_tagsTree->sortItems(sortCol >= 0 ? sortCol : 0, sortOrder);
	}
	m_previewTabs->setTabText(3, tr("Smart Tags (%n)", nullptr, static_cast<int>(m_resolved.filterTags.tags.size())));
}

void LevelGamePacksDialog::importCustomPack()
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
		QMessageBox::warning(this, tr("Import Pack Failed"), error);
		return;
	}
	if (kind == LevelPackKind::Game) {
		m_customGames.erase(std::remove_if(m_customGames.begin(), m_customGames.end(),
								[&game](const LevelGamePack& item) { return item.id.compare(game.id, Qt::CaseInsensitive) == 0; }),
			m_customGames.end());
		m_customGames.push_back(game);
		m_selectedGameId = game.id;
		rebuildGameTree();
		selectGamePack(game.id);
		rebuildModList(game.id, {});
		refreshCompositionPreview();
	} else {
		m_customMods.erase(std::remove_if(m_customMods.begin(), m_customMods.end(),
							   [&mod](const LevelModPack& item) { return item.id.compare(mod.id, Qt::CaseInsensitive) == 0; }),
			m_customMods.end());
		m_customMods.push_back(mod);
		QStringList nextMods = checkedModIds();
		if (mod.parentGamePackIds.contains(m_selectedGameId, Qt::CaseInsensitive)) {
			if (!nextMods.contains(mod.id, Qt::CaseInsensitive)) {
				nextMods << mod.id;
			}
		} else if (!mod.parentGamePackIds.isEmpty()) {
			m_selectedGameId = mod.parentGamePackIds.first();
			nextMods = {mod.id};
		}
		rebuildGameTree();
		selectGamePack(m_selectedGameId);
		rebuildModList(m_selectedGameId, nextMods);
		refreshCompositionPreview();
	}
}

void LevelGamePacksDialog::exportCurrentPack(const QString& format)
{
	if (!m_resolved.valid) {
		return;
	}
	QString filter;
	QString suffix;
	if (format == QStringLiteral("fgd")) {
		filter = tr("Valve FGD (*.fgd)");
		suffix = QStringLiteral(".fgd");
	} else if (format == QStringLiteral("def")) {
		filter = tr("Radiant DEF (*.def)");
		suffix = QStringLiteral(".def");
	} else {
		filter = tr("SlopStudio Pack (*.sloppack.json)");
		suffix = QStringLiteral(".sloppack.json");
	}
	const QString suggested = m_resolved.game.id + suffix;
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Resolved Pack"), suggested, filter);
	if (path.isEmpty()) {
		return;
	}
	QByteArray payload;
	if (format == QStringLiteral("fgd")) {
		payload = exportLevelPackFgd(m_resolved).toUtf8();
	} else if (format == QStringLiteral("def")) {
		payload = exportLevelPackDef(m_resolved).toUtf8();
	} else {
		payload = exportLevelPackJson(m_resolved);
	}
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(payload) != payload.size()) {
		QMessageBox::warning(this, tr("Export Failed"), tr("Could not write %1: %2").arg(QDir::toNativeSeparators(path), file.errorString()));
		return;
	}
	QMessageBox::information(this, tr("Pack Exported"), tr("Exported %1 to %2.").arg(m_resolved.compositeDisplayName(), QDir::toNativeSeparators(path)));
}

} // namespace slopstudio
