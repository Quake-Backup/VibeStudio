// The Levels page's sidebars: which panels each tab holds, where the tabs sit
// (core/level_sidebar.h, by editor profile), what is remembered between
// sessions, and the commands that show each tab.

#include "app/application_shell.h"
#include "app/level_visibility_tree.h"
#include "app/level_surface_tools.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_progress.h"
#include "app/tile_grid.h"
#include "app/studio_layout.h"
#include "app/studio_sidebar.h"
#include "app/studio_theme.h"
#include "core/editor_profiles.h"
#include "core/idtech4_decls.h"
#include "core/level_idtech4.h"
#include "core/level_map_inspector.h"
#include "core/level_smart_tags.h"
#include "core/package_archive.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QThreadPool>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSet>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QTextBrowser>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {

namespace {

QString sidebarKey(const QString& name)
{
	return QStringLiteral("levelSidebar/") + name;
}

QByteArray onOff(bool on)
{
	return on ? QByteArrayLiteral("on") : QByteArrayLiteral("off");
}

// A check box that shows and drives a checkable action, so the sidebar, the
// menus and the command search never disagree about a setting.
QCheckBox* actionCheckBox(QAction* action, const QString& objectName, QWidget* owner, QWidget* parent)
{
	auto* box = new QCheckBox(parent);
	box->setObjectName(objectName);
	box->setFocusPolicy(Qt::TabFocus);
	const auto sync = [box, action]() {
		const QSignalBlocker blocker(box);
		QString text = action->text();
		text.remove(QLatin1Char('&'));
		box->setText(text);
		box->setToolTip(action->toolTip());
		box->setAccessibleDescription(action->toolTip());
		box->setChecked(action->isChecked());
		box->setEnabled(action->isEnabled());
		if (box->parentWidget() || !action->isVisible()) {
			box->setVisible(action->isVisible());
		}
	};
	sync();
	QObject::connect(action, &QAction::changed, owner, sync);
	QObject::connect(action, &QAction::toggled, owner, sync);
	QObject::connect(box, &QCheckBox::toggled, owner, [action](bool checked) {
		if (action->isChecked() != checked) {
			// Commands that act on a trigger (the view links) toggle there.
			action->trigger();
			if (action->isChecked() != checked && action->isCheckable()) {
				action->setChecked(checked);
			}
		}
	});
	return box;
}

QToolButton* actionButton(QAction* action, const QString& objectName)
{
	auto* button = new QToolButton;
	button->setObjectName(objectName);
	button->setDefaultAction(action);
	button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	button->setFocusPolicy(Qt::TabFocus);
	button->setAutoRaise(true);
	setBaseIconSize(button, QSize(16, 16));
	return button;
}

} // namespace

SidebarPage* ApplicationShell::createLevelSidebarPage(const QString& tabId, bool scrollable)
{
	LevelSidebarTab tab;
	if (!levelSidebarTabForId(tabId, &tab)) {
		tab.id = tabId;
		tab.iconName = QStringLiteral("list");
		tab.title = tabId;
	}
	auto* page = new SidebarPage(tab.id, tab.iconName, tab.title, tab.description);
	page->setObjectName(QStringLiteral("levelSidebarPage-%1").arg(tab.id));
	page->setScrollable(scrollable);
	m_levelSidebarPages.insert(tab.id, page);
	connect(page, &SidebarPage::sectionExpandedChanged, this, [this](const QString& sectionId, bool expanded) {
		if (!m_restoringLevelSidebars) {
			m_settings.setShellLayoutState(sidebarKey(QStringLiteral("section/") + sectionId), onOff(expanded));
		}
	});
	return page;
}

SidebarSection* ApplicationShell::addLevelSidebarSection(SidebarPage* page, const QString& sectionId, const QString& title, QWidget* body, int stretch,
	bool expandedByDefault)
{
	SidebarSection* section = page->addSection(sectionId, title, body, stretch);
	restoreLevelSidebarSection(section, expandedByDefault);
	return section;
}

void ApplicationShell::restoreLevelSidebarSection(SidebarSection* section, bool expandedByDefault)
{
	const QByteArray saved = m_settings.shellLayoutState(sidebarKey(QStringLiteral("section/") + section->sectionId()));
	const QScopedValueRollback<bool> restoring(m_restoringLevelSidebars, true);
	section->setExpanded(saved.isEmpty() ? expandedByDefault : saved == QByteArrayLiteral("on"));
}

void ApplicationShell::buildLevelSidebars(const LevelSidebarContent& content)
{
	// Outliner: every object, and the map's layers and groups.
	SidebarPage* outliner = createLevelSidebarPage(QStringLiteral("outliner"), false);
	m_levelObjectsSection = addLevelSidebarSection(outliner, QStringLiteral("outliner.objects"), tr("Objects"), content.objects, 3);
	addLevelSidebarSection(outliner, QStringLiteral("outliner.scene"), tr("Layers and Groups"), content.scene, 2, false);

	// Entities: the classes to place, what the chosen one is, and where it goes.
	SidebarPage* entities = createLevelSidebarPage(QStringLiteral("entities"), false);
	addLevelSidebarSection(entities, QStringLiteral("entities.classes"), tr("Classes"), content.palette, 2);
	m_levelEntityClassInfo = new QTextBrowser;
	m_levelEntityClassInfo->setObjectName(QStringLiteral("levelEntityClassInfo"));
	m_levelEntityClassInfo->setOpenExternalLinks(false);
	m_levelEntityClassInfo->setMinimumHeight(88);
	m_levelEntityClassInfo->setMaximumHeight(190);
	m_levelEntityClassInfo->setAccessibleName(tr("About the chosen class"));
	m_levelEntityClassInfo->setAccessibleDescription(tr("Displays description, bounds, keys, spawnflags, and source pack for the highlighted entity class or Doom thing."));
	addLevelSidebarSection(entities, QStringLiteral("entities.about"), tr("About"), m_levelEntityClassInfo);
	auto* place = new QWidget;
	auto* placeLayout = new QVBoxLayout(place);
	placeLayout->setContentsMargins(0, 0, 0, 0);
	placeLayout->setSpacing(6);
	auto* placeActionsWidget = new QWidget;
	auto* placeActions = new WrapFlowLayout(placeActionsWidget, 6, 6);
	placeActions->setContentsMargins(0, 0, 0, 0);
	auto* placeInView = createButton(tr("Place in View"), QStringLiteral("crosshair"));
	placeInView->setObjectName(QStringLiteral("levelPlaceInView"));
	placeInView->setAccessibleName(tr("Place the chosen class in the middle of the active view"));
	placeInView->setToolTip(tr("Place the chosen class or thing in the middle of the active 2D view. You can also drag it onto any view."));
	m_levelPlaceInView = placeInView;
	connect(placeInView, &QPushButton::clicked, this, &ApplicationShell::placeLevelPaletteInView);
	placeActions->addWidget(placeInView);
	auto* selectInMap = createButton(tr("Select in Map"), QStringLiteral("select-box"));
	selectInMap->setObjectName(QStringLiteral("levelPaletteSelectInMap"));
	selectInMap->setAccessibleName(tr("Select all instances of this class or thing in the map"));
	selectInMap->setToolTip(tr("Select every placed entity of this class (or thing of this type) in the open map."));
	m_levelPaletteSelectInMap = selectInMap;
	connect(selectInMap, &QPushButton::clicked, this, [this]() {
		const QTreeWidgetItem* cur = m_levelMapPalette ? m_levelMapPalette->currentItem() : nullptr;
		if (cur) {
			selectAllOfPaletteClassInMap(cur->data(0, Qt::UserRole).toString());
		}
	});
	placeActions->addWidget(selectInMap);
	placeLayout->addWidget(placeActionsWidget);
	if (content.placement) {
		placeLayout->addWidget(content.placement);
	}
	addLevelSidebarSection(entities, QStringLiteral("entities.place"), tr("Place"), place);
	connect(m_levelMapPalette, &QTreeWidget::currentItemChanged, this, [this]() { refreshLevelEntityClassInfo(); });

	// Shapes: the brush shapes to draw or add, and Doom's sector shapes.
	buildLevelShapesPage(createLevelSidebarPage(QStringLiteral("shapes"), false));

	// Textures: the map's, the workspace's, and (when not standalone) the game's.
	SidebarPage* textures = createLevelSidebarPage(QStringLiteral("textures"), false);
	m_levelTexturesSection = addLevelSidebarSection(textures, QStringLiteral("textures.browser"), tr("In This Map"), content.textures, 1);
	m_levelTexturesAll = m_settings.shellLayoutState(QStringLiteral("levelTextures/all")) == QByteArrayLiteral("on");
	if (const QByteArray savedScope = m_settings.shellLayoutState(QStringLiteral("levelAssets/scope")); !savedScope.isEmpty()) {
		bool scopeOk = false;
		const WorkspaceAssetScope parsed = workspaceAssetScopeFromId(QString::fromUtf8(savedScope), &scopeOk);
		if (scopeOk) {
			m_levelAssetScope = parsed;
		}
	}
	m_levelTextureScopeBtn = m_levelTexturesSection->addHeaderButton(QStringLiteral("filter"), tr("Asset Source"),
		tr("Filter textures: In This Map, Workspace Only, Workspace + Game, or Game Content Only."));
	m_levelTextureScopeBtn->setObjectName(QStringLiteral("levelTextureScope"));
	m_levelTextureScopeBtn->setPopupMode(QToolButton::InstantPopup);
	auto* scopeMenu = new QMenu(m_levelTextureScopeBtn);
	scopeMenu->setObjectName(QStringLiteral("levelTextureScopeMenu"));
	auto* scopeGroup = new QActionGroup(scopeMenu);
	const auto addScopeChoice = [&](const QString& objectName, const QString& label, const QString& data) {
		QAction* action = scopeMenu->addAction(label);
		action->setObjectName(objectName);
		action->setCheckable(true);
		action->setData(data);
		scopeGroup->addAction(action);
		connect(action, &QAction::triggered, this, [this, data]() {
			if (data == QLatin1String("map")) {
				m_levelTexturesAll = false;
				m_settings.setShellLayoutState(QStringLiteral("levelTextures/all"), QByteArrayLiteral("off"));
				refreshLevelAssetScopeControls();
				refreshLevelMapTextures();
				return;
			}
			m_levelTexturesAll = true;
			m_settings.setShellLayoutState(QStringLiteral("levelTextures/all"), QByteArrayLiteral("on"));
			setLevelAssetScope(workspaceAssetScopeFromId(data));
		});
	};
	addScopeChoice(QStringLiteral("levelTextureScopeMap"), tr("In This Map"), QStringLiteral("map"));
	addScopeChoice(QStringLiteral("levelTextureScopeWorkspace"), tr("Workspace Only"), workspaceAssetScopeId(WorkspaceAssetScope::WorkspaceOnly));
	addScopeChoice(QStringLiteral("levelTextureScopeWorkspaceGame"), tr("Workspace + Game"), workspaceAssetScopeId(WorkspaceAssetScope::WorkspaceAndGame));
	addScopeChoice(QStringLiteral("levelTextureScopeGame"), tr("Game Content Only"), workspaceAssetScopeId(WorkspaceAssetScope::GameOnly));
	m_levelTextureScopeBtn->setMenu(scopeMenu);

	m_levelTextureIncorporateBtn = m_levelTexturesSection->addHeaderButton(QStringLiteral("import"), tr("Incorporate Textures…"),
		tr("Copy external textures or shaders into the active workspace and flag them for credits and licence review before packaging."));
	m_levelTextureIncorporateBtn->setObjectName(QStringLiteral("levelTextureIncorporate"));
	connect(m_levelTextureIncorporateBtn, &QToolButton::clicked, this, [this]() {
		incorporateFilesFromUi(QStringLiteral("textures"),
			tr("Textures & Materials (*.tga *.png *.dds *.jpg *.jpeg *.wal *.pcx *.bmp *.webp *.lmp *.ftx *.qoi *.shader *.mtr *.wad);;All Files (*)"),
			tr("Incorporate Textures into Workspace"));
	});

	auto* tiles = m_levelTexturesSection->addHeaderButton(QStringLiteral("grid"), tr("Tile Size"), tr("Make the texture tiles smaller or larger."));
	tiles->setObjectName(QStringLiteral("levelTextureTileSize"));
	tiles->setPopupMode(QToolButton::InstantPopup);
	auto* sizes = new QMenu(tiles);
	sizes->setObjectName(QStringLiteral("levelTextureTileMenu"));
	auto* sizeGroup = new QActionGroup(sizes);
	bool savedSize = false;
	const int saved = m_settings.shellLayoutState(QStringLiteral("levelTextures/tile")).toInt(&savedSize);
	for (const auto& [pixels, label] : {std::pair {40, tr("Small")}, std::pair {56, tr("Medium")}, std::pair {80, tr("Large")}, std::pair {112, tr("Largest")}}) {
		QAction* choice = sizes->addAction(label);
		choice->setCheckable(true);
		choice->setChecked(savedSize ? saved == pixels : pixels == 56);
		sizeGroup->addAction(choice);
		connect(choice, &QAction::triggered, this, [this, pixels]() { setLevelTextureTileSize(pixels); });
	}
	tiles->setMenu(sizes);
	if (savedSize && saved >= 24 && saved <= 256) {
		setBaseIconSize(m_levelMapTextures, QSize(saved, saved));
	}

	// Models, sounds and prefabs browse the workspace and (when not standalone) retail game packages.
	buildLevelModelBrowser(createLevelSidebarPage(QStringLiteral("models"), false));
	buildLevelSoundBrowser(createLevelSidebarPage(QStringLiteral("sounds"), false));
	buildLevelPrefabBrowser(createLevelSidebarPage(QStringLiteral("prefabs"), false));
	refreshLevelAssetScopeControls();

	// Inspector: the selection's keys and fields.
	SidebarPage* inspector = createLevelSidebarPage(QStringLiteral("inspector"), false);
	m_levelTransformSection = addLevelSidebarSection(inspector, QStringLiteral("inspector.transform"), tr("Transform"), buildLevelTransformPanel());
	SidebarSection* properties = addLevelSidebarSection(inspector, QStringLiteral("inspector.properties"), tr("Properties"), content.inspector, 1);
	auto* editKey = properties->addHeaderButton(QStringLiteral("edit"), tr("Edit Key…"), tr("Change a key on the selected map object."));
	editKey->setObjectName(QStringLiteral("levelMapEditProperty"));
	editKey->setAccessibleName(tr("Edit selected entity key"));
	connect(editKey, &QToolButton::clicked, this, [this]() { editSelectedLevelMapProperty(); });
	m_levelMapEditProperty = editKey;
	auto* replaceKeys = properties->addHeaderButton(QStringLiteral("search"), tr("Replace Key Values…"),
		tr("Find a value of one key across the map's entities and replace it."));
	replaceKeys->setObjectName(QStringLiteral("levelReplaceKeyValues"));
	connect(replaceKeys, &QToolButton::clicked, this, [this]() { replaceLevelMapKeyValuesFromUi(); });
	auto* move = properties->addHeaderButton(QStringLiteral("move"), tr("Move…"), tr("Translate the selected map object by a delta."));
	move->setObjectName(QStringLiteral("levelMapMoveSelection"));
	move->setAccessibleName(tr("Move selected map object"));
	connect(move, &QToolButton::clicked, this, [this]() { moveSelectedLevelMapObject(); });
	m_levelMapMoveSelection = move;

	// Tools: every editing command, grouped.
	buildLevelToolsPage(createLevelSidebarPage(QStringLiteral("tools"), false));

	// Surfaces: texture alignment for the selection or the inspected face. The
	// surface tools scroll by themselves and bring their own sections.
	SidebarPage* surfaces = createLevelSidebarPage(QStringLiteral("surfaces"), false);
	surfaces->addWidget(content.surfaces, 1);
	if (m_levelSurfaceTools) {
		for (SidebarSection* section : m_levelSurfaceTools->sections()) {
			surfaces->adoptSection(section);
			const bool defaultOpen = section->sectionId() != QLatin1String("surfaces.flags");
			restoreLevelSidebarSection(section, defaultOpen);
		}
	}

	// Map: what the map is and what it is checked against.
	SidebarPage* map = createLevelSidebarPage(QStringLiteral("map"), true);
	buildLevelGamePackSection(map);
	buildLevelMapSettings(map);
	// Layers, Map Properties, Mods and Statistics with Map Info's class table
	// (level_map_inspector_actions.cpp).
	buildLevelMapInspector(map, content.statistics);
	addLevelSidebarSection(map, QStringLiteral("map.definitions"), tr("Entity Definitions"), content.definitions);
	if (content.details) {
		content.details->setMinimumHeight(220);
	}
	addLevelSidebarSection(map, QStringLiteral("map.details"), tr("Raw Details"), content.details, 0, false);
	if (content.outline) {
		content.outline->setMinimumHeight(180);
	}
	addLevelSidebarSection(map, QStringLiteral("map.outline"), tr("Text Outline"), content.outline, 0, false);

	// View: what the views draw, how they are laid out and linked.
	SidebarPage* view = createLevelSidebarPage(QStringLiteral("view"), true);
	addLevelSidebarSection(view, QStringLiteral("view.display"), tr("Display"), buildLevelViewOptions());
	addLevelSidebarSection(view, QStringLiteral("view.visibility"), tr("Visibility Tree"), buildLevelVisibilityTree());
	addLevelSidebarSection(view, QStringLiteral("view.filters"), tr("Filters"), buildLevelFilterOptions());
	addLevelSidebarSection(view, QStringLiteral("view.classFilters"), tr("Entity Classes"), buildLevelClassFilterPanel(), 0, false);
	addLevelSidebarSection(view, QStringLiteral("view.region"), tr("Region"), buildLevelRegionPanel());
	addLevelSidebarSection(view, QStringLiteral("view.layout"), tr("Layout"), buildLevelLayoutOptions());
	addLevelSidebarSection(view, QStringLiteral("view.navigation"), tr("Navigation"), buildLevelNavigationOptions());

	// Health and history.
	SidebarPage* health = createLevelSidebarPage(QStringLiteral("health"), false);
	addLevelSidebarSection(health, QStringLiteral("health.problems"), tr("Problems"), content.health, 1);
	SidebarPage* history = createLevelSidebarPage(QStringLiteral("history"), false);
	if (m_commands) {
		for (const auto& id : {QStringLiteral("map.undo"), QStringLiteral("map.redo")}) {
			if (QAction* action = m_commands->action(id)) {
				auto* button = new QToolButton;
				button->setObjectName(QStringLiteral("sidebarHeaderButton"));
				button->setDefaultAction(action);
				button->setToolButtonStyle(Qt::ToolButtonIconOnly);
				button->setAutoRaise(true);
				button->setFocusPolicy(Qt::TabFocus);
				setBaseIconSize(button, QSize(16, 16));
				history->addHeaderWidget(button);
			}
		}
	}
	history->addWidget(content.history, 1);

	m_levelLeadingSidebar = new StudioSidebar(tr("Level browsers"), StudioSidebar::TabEdge::Trailing, this);
	m_levelLeadingSidebar->setObjectName(QStringLiteral("levelLeadingSidebar"));
	m_levelTrailingSidebar = new StudioSidebar(tr("Level properties"), StudioSidebar::TabEdge::Leading, this);
	m_levelTrailingSidebar->setObjectName(QStringLiteral("levelTrailingSidebar"));
	for (StudioSidebar* sidebar : {m_levelLeadingSidebar, m_levelTrailingSidebar}) {
		connect(sidebar, &StudioSidebar::currentPageChanged, this, [this](const QString& pageId) {
			saveLevelSidebarState();
			refreshLevelSurfacesToggle();
			if (pageId == QLatin1String("models") || pageId == QLatin1String("sounds") || pageId == QLatin1String("prefabs")) {
				refreshLevelAssetBrowsers();
			} else if (pageId == QLatin1String("view")) {
				refreshLevelViewFilters();
			} else if (pageId == QLatin1String("map")) {
				refreshLevelMapSettings();
			}
		});
		connect(sidebar, &StudioSidebar::foldedChanged, this, [this, sidebar](bool folded) {
			saveLevelSidebarState();
			refreshLevelSurfacesToggle();
			if (!folded) {
				fitLevelSidebarsToWidth(sidebar);
			}
		});
		connect(sidebar, &StudioSidebar::tabMenuRequested, this, [this, sidebar](const QString& pageId, const QPoint& global) {
			showLevelSidebarTabMenu(sidebar, pageId, global);
		});
	}
	m_levelSidebarFamily = levelSidebarFamilyForProfile(m_settings.selectedEditorProfileId());
	arrangeLevelSidebars(savedLevelSidebarArrangement());
	const bool captions = m_settings.shellLayoutState(sidebarKey(QStringLiteral("captions"))) == QByteArrayLiteral("on");
	m_levelLeadingSidebar->setShowLabels(captions);
	m_levelTrailingSidebar->setShowLabels(captions);
	refreshLevelEntityClassInfo();
}

QWidget* ApplicationShell::buildLevelViewOptions()
{
	auto* panel = new QWidget;
	auto* layout = new QVBoxLayout(panel);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	const QList<QPair<QAction*, QString>> toggles {
		{m_levelMapShowGrid, QStringLiteral("levelViewShowGrid")},
		{m_levelMapShowCoordinates, QStringLiteral("levelViewShowCoordinates")},
		{m_levelMapShowBlockGrid, QStringLiteral("levelViewShowBlockGrid")},
		{m_levelMapShowSoftBounds, QStringLiteral("levelViewShowSoftBounds")},
		{m_levelMapShowLightRadii, QStringLiteral("levelViewShowLightRadii")},
		{m_levelMapShowEntityAngles, QStringLiteral("levelViewShowEntityAngles")},
		{m_levelMapShowThings, QStringLiteral("levelViewShowThings")},
		{m_levelMapShowSectors, QStringLiteral("levelViewShowSectors")},
		{m_levelMapShowVertices, QStringLiteral("levelViewShowVertices")},
		{m_levelMapShowLabels, QStringLiteral("levelViewShowLabels")},
		{m_levelMapShowLinks, QStringLiteral("levelViewShowLinks")},
		{m_levelMapShowLinkedGroups, QStringLiteral("levelViewShowLinkedGroups")},
		{m_levelPreviewTextured, QStringLiteral("levelViewTextured")},
	};
	for (const auto& [action, name] : toggles) {
		if (action) {
			layout->addWidget(actionCheckBox(action, name, this, panel));
		}
	}
	if (QAction* wireframe = m_commands ? m_commands->action(QStringLiteral("map.previewWireframe")) : nullptr) {
		layout->addWidget(actionCheckBox(wireframe, QStringLiteral("levelViewWireframe"), this, panel));
	}
	// Brush and patch outlines over the camera's faces (level_camera_render_actions.cpp).
	if (QAction* edges = m_commands ? m_commands->action(QStringLiteral("map.previewEdges")) : nullptr) {
		layout->addWidget(actionCheckBox(edges, QStringLiteral("levelViewEdges"), this, panel));
	}
	// Shading, fog with its distances, and the grid on brush faces
	// (level_camera_render_actions.cpp).
	if (QAction* shading = m_commands ? m_commands->action(QStringLiteral("map.previewShading")) : nullptr) {
		layout->addWidget(actionCheckBox(shading, QStringLiteral("levelViewShading"), this, panel));
	}
	if (QAction* fog = m_commands ? m_commands->action(QStringLiteral("map.previewFog")) : nullptr) {
		layout->addWidget(actionCheckBox(fog, QStringLiteral("levelViewFog"), this, panel));
		layout->addWidget(buildLevelCameraFogRange());
	}
	if (QAction* faceGrid = m_commands ? m_commands->action(QStringLiteral("map.previewFaceGrid")) : nullptr) {
		layout->addWidget(actionCheckBox(faceGrid, QStringLiteral("levelViewFaceGrid"), this, panel));
	}
	// The far clip with its draw distance (level_camera_render_actions.cpp).
	if (QAction* farClip = m_commands ? m_commands->action(QStringLiteral("map.previewFarClip")) : nullptr) {
		layout->addWidget(actionCheckBox(farClip, QStringLiteral("levelViewFarClip"), this, panel));
		layout->addWidget(buildLevelCameraFarClipRange());
	}

	// The grid and snapping, mirrored from the view bar so either one works.
	auto* gridRow = new QWidget;
	auto* gridForm = new QFormLayout(gridRow);
	gridForm->setContentsMargins(0, 6, 0, 0);
	gridForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
	auto* grid = new QComboBox;
	grid->setObjectName(QStringLiteral("levelViewGrid"));
	grid->setAccessibleName(tr("Grid size"));
	grid->setToolTip(tr("Grid spacing in world units, the same setting as the view bar's grid."));
	if (m_levelMapGrid) {
		const auto* bar = qobject_cast<const QStandardItemModel*>(m_levelMapGrid->model());
		for (int index = 0; index < m_levelMapGrid->count(); ++index) {
			const double units = m_levelMapGrid->itemData(index).toDouble();
			if (units < 1.0) {
				grid->addItem(tr("%1 units").arg(levelEditorGridSizeText(units)), units);
			} else {
				grid->addItem(tr("%n unit(s)", nullptr, static_cast<int>(units)), units);
			}
			// A grid the open map cannot store is greyed out here too.
			auto* items = qobject_cast<QStandardItemModel*>(grid->model());
			if (bar && items && bar->item(index) && !bar->item(index)->isEnabled() && items->item(index)) {
				items->item(index)->setEnabled(false);
			}
		}
		grid->setCurrentIndex(m_levelMapGrid->currentIndex());
		connect(grid, &QComboBox::currentIndexChanged, this, [this](int index) {
			if (m_levelMapGrid && m_levelMapGrid->currentIndex() != index) {
				m_levelMapGrid->setCurrentIndex(index);
			}
		});
		connect(m_levelMapGrid, &QComboBox::currentIndexChanged, grid, [grid](int index) {
			const QSignalBlocker blocker(grid);
			grid->setCurrentIndex(index);
		});
		// A choice here is a grid command, as one from the view bar is: it
		// follows the profile's snap policy (level_grid_actions.cpp).
		connect(grid, &QComboBox::activated, this, [this, grid](int index) {
			setLevelMapGridUnits(grid->itemData(index).toDouble());
		});
	}
	auto* gridLabel = new QLabel(tr("Grid"));
	gridLabel->setObjectName(QStringLiteral("sidebarFieldLabel"));
	gridLabel->setBuddy(grid);
	gridForm->addRow(gridLabel, grid);
	layout->addWidget(gridRow);
	if (m_levelMapSnap) {
		auto* snap = new QCheckBox(m_levelMapSnap->text());
		snap->setObjectName(QStringLiteral("levelViewSnap"));
		snap->setFocusPolicy(Qt::TabFocus);
		snap->setToolTip(m_levelMapSnap->toolTip());
		snap->setChecked(m_levelMapSnap->isChecked());
		connect(snap, &QCheckBox::toggled, m_levelMapSnap, &QCheckBox::setChecked);
		connect(m_levelMapSnap, &QCheckBox::toggled, snap, [snap](bool checked) {
			const QSignalBlocker blocker(snap);
			snap->setChecked(checked);
		});
		layout->addWidget(snap);
	}
	if (m_commands) {
		for (const auto& id : {QStringLiteral("map.textureLock"), QStringLiteral("map.textureScaleLock")}) {
			if (QAction* action = m_commands->action(id)) {
				layout->addWidget(actionCheckBox(action, QStringLiteral("levelView-") + id.section(QLatin1Char('.'), 1), this, panel));
			}
		}
	}
	return panel;
}

QWidget* ApplicationShell::buildLevelLayoutOptions()
{
	auto* panel = new QWidget;
	auto* layout = new QVBoxLayout(panel);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	if (!m_commands) {
		return panel;
	}
	// Tiles picturing the panes, filled where the camera is, with short names;
	// the full name is the tooltip and the accessible name.
	auto* group = new QButtonGroup(panel);
	group->setExclusive(true);
	auto* tiles = new TileGrid(4);
	tiles->setObjectName(QStringLiteral("levelLayoutTiles"));
	const QList<std::pair<QString, QString>> entries = {{QStringLiteral("profile"), tr("Profile")}, {QStringLiteral("single-2d"), tr("2D")},
		{QStringLiteral("single-3d"), tr("3D")}, {QStringLiteral("camera-and-plan"), tr("3D and 2D")}, {QStringLiteral("four-views"), tr("Four Views")},
		{QStringLiteral("camera-above-plans"), tr("3D Above")}, {QStringLiteral("camera-beside-plans"), tr("3D Beside")}};
	for (const auto& [id, label] : entries) {
		QAction* action = m_commands->action(QStringLiteral("map.layout.") + id);
		if (!action) {
			continue;
		}
		QString name = action->text();
		name.remove(QLatin1Char('&'));
		if (const int colon = name.indexOf(QStringLiteral(": ")); colon >= 0) {
			name = name.mid(colon + 2);
		}
		auto* tile = new QToolButton;
		tile->setObjectName(QStringLiteral("levelLayout-") + id);
		tile->setProperty("shapeTile", true);
		tile->setCheckable(true);
		tile->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
		tile->setIcon(studioIcon(QStringLiteral("layout-") + id));
		setBaseIconSize(tile, QSize(24, 24));
		tile->setText(label);
		tile->setToolTip(name);
		tile->setAccessibleName(name);
		tile->setAccessibleDescription(action->toolTip());
		tile->setFocusPolicy(Qt::TabFocus);
		tile->setMinimumWidth(48);
		tile->setChecked(action->isChecked());
		group->addButton(tile);
		connect(tile, &QToolButton::clicked, action, &QAction::trigger);
		connect(action, &QAction::toggled, tile, [tile](bool checked) {
			if (checked) {
				const QSignalBlocker blocker(tile);
				tile->setChecked(true);
			}
		});
		tiles->addTile(tile);
	}
	layout->addWidget(tiles);
	// Which plan panes the three-plan layouts show; unavailable in the other
	// layouts and for the last shown pane (app/level_plan_pane_actions.cpp).
	for (const auto& id : {QStringLiteral("map.showTopView"), QStringLiteral("map.showFrontView"), QStringLiteral("map.showSideView")}) {
		if (QAction* action = m_commands->action(id)) {
			layout->addWidget(actionCheckBox(action, QStringLiteral("levelLayoutPane-") + id.section(QLatin1Char('.'), 1), this, panel));
		}
	}
	// One per line, as in Navigation: side by side they outgrow a narrow sidebar.
	layout->addSpacing(4);
	for (const auto& id : {QStringLiteral("map.maximizeView"), QStringLiteral("map.equalizeViews")}) {
		if (QAction* action = m_commands->action(id)) {
			layout->addWidget(actionButton(action, QStringLiteral("levelLayoutAction-") + id.section(QLatin1Char('.'), 1)));
		}
	}
	return panel;
}

QWidget* ApplicationShell::buildLevelNavigationOptions()
{
	auto* panel = new QWidget;
	auto* layout = new QVBoxLayout(panel);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	if (!m_commands) {
		return panel;
	}
	for (const auto& id : {QStringLiteral("map.linkPlanCenters"), QStringLiteral("map.linkPlanZoom"), QStringLiteral("map.followCamera")}) {
		if (QAction* action = m_commands->action(id)) {
			layout->addWidget(actionCheckBox(action, QStringLiteral("levelNavigation-") + id.section(QLatin1Char('.'), 1), this, panel));
		}
	}
	for (const auto& id : {QStringLiteral("map.centerPlansOnCamera"), QStringLiteral("map.manageViews")}) {
		if (QAction* action = m_commands->action(id)) {
			layout->addWidget(actionButton(action, QStringLiteral("levelNavigation-") + id.section(QLatin1Char('.'), 1)));
		}
	}
	return panel;
}

SidebarPage* ApplicationShell::levelSidebarPage(const QString& tabId) const
{
	return m_levelSidebarPages.value(tabId);
}

StudioSidebar* ApplicationShell::levelSidebarHolding(const QString& tabId) const
{
	for (StudioSidebar* sidebar : {m_levelLeadingSidebar, m_levelTrailingSidebar}) {
		if (sidebar && sidebar->indexOfPage(tabId) >= 0) {
			return sidebar;
		}
	}
	return nullptr;
}

bool ApplicationShell::showLevelSidebarPage(const QString& tabId, const QString& sectionId, bool focus)
{
	StudioSidebar* sidebar = levelSidebarHolding(tabId);
	SidebarPage* page = levelSidebarPage(tabId);
	if (!sidebar || !page) {
		return false;
	}
	sidebar->showPage(tabId);
	QWidget* target = page;
	if (!sectionId.isEmpty()) {
		if (SidebarSection* section = page->section(sectionId)) {
			section->setExpanded(true);
			target = section;
		}
	}
	if (focus) {
		// A filter field first, then the list it filters, then anything that
		// takes the keyboard.
		QWidget* chosen = nullptr;
		for (QLineEdit* field : target->findChildren<QLineEdit*>()) {
			if (field->isVisibleTo(page) && field->isEnabled() && field->focusPolicy() != Qt::NoFocus) {
				chosen = field;
				break;
			}
		}
		if (!chosen) {
			for (QAbstractItemView* view : target->findChildren<QAbstractItemView*>()) {
				if (view->isVisibleTo(page) && view->isEnabled()) {
					chosen = view;
					break;
				}
			}
		}
		if (chosen) {
			chosen->setFocus(Qt::ShortcutFocusReason);
		} else if (SidebarTabBar* bar = sidebar->sidebarTabBar()) {
			bar->setFocus(Qt::ShortcutFocusReason);
		}
	}
	return true;
}

void ApplicationShell::arrangeLevelSidebars(const LevelSidebarArrangement& requested)
{
	if (!m_levelLeadingSidebar || !m_levelTrailingSidebar) {
		return;
	}
	const LevelSidebarArrangement arrangement = normalizedLevelSidebarArrangement(requested, m_settings.selectedEditorProfileId());
	const QScopedValueRollback<bool> arranging(m_arrangingLevelSidebars, true);
	const QSignalBlocker leadingBlocker(m_levelLeadingSidebar);
	const QSignalBlocker trailingBlocker(m_levelTrailingSidebar);
	for (StudioSidebar* sidebar : {m_levelLeadingSidebar, m_levelTrailingSidebar}) {
		for (const QString& id : sidebar->pageIds()) {
			sidebar->takePage(id);
		}
	}
	const auto place = [this, &arrangement](StudioSidebar* sidebar, const QStringList& ids, const QString& current) {
		for (const QString& id : ids) {
			if (SidebarPage* page = levelSidebarPage(id)) {
				sidebar->addPage(page, sidebar->count() > 0 && arrangement.groupStarts.contains(id));
			}
		}
		const int index = sidebar->indexOfPage(current);
		sidebar->setCurrentIndex(index >= 0 ? index : 0);
		if (sidebar->parentWidget() || sidebar->count() == 0) {
			sidebar->setVisible(sidebar->count() > 0);
		}
	};
	place(m_levelLeadingSidebar, arrangement.leading, arrangement.leadingCurrent);
	place(m_levelTrailingSidebar, arrangement.trailing, arrangement.trailingCurrent);
	refreshLevelSidebarTitles();
	refreshLevelSurfacesToggle();
}

LevelSidebarArrangement ApplicationShell::currentLevelSidebarArrangement() const
{
	LevelSidebarArrangement arrangement;
	if (!m_levelLeadingSidebar || !m_levelTrailingSidebar) {
		return levelSidebarArrangementForProfile(m_settings.selectedEditorProfileId());
	}
	const auto read = [&arrangement](const StudioSidebar* sidebar, QStringList* ids) {
		for (int index = 0; index < sidebar->count(); ++index) {
			if (const SidebarPage* page = sidebar->pageAt(index)) {
				*ids << page->pageId();
				if (sidebar->sidebarTabBar()->startsGroup(index)) {
					arrangement.groupStarts << page->pageId();
				}
			}
		}
	};
	read(m_levelLeadingSidebar, &arrangement.leading);
	read(m_levelTrailingSidebar, &arrangement.trailing);
	arrangement.leadingCurrent = m_levelLeadingSidebar->currentPageId();
	arrangement.trailingCurrent = m_levelTrailingSidebar->currentPageId();
	return arrangement;
}

LevelSidebarArrangement ApplicationShell::savedLevelSidebarArrangement() const
{
	const QString profile = m_settings.selectedEditorProfileId();
	const QByteArray saved = m_settings.shellLayoutState(sidebarKey(QStringLiteral("arrangement/") + levelSidebarFamilyForProfile(profile)));
	LevelSidebarArrangement arrangement;
	if (!saved.isEmpty()) {
		const QJsonDocument document = QJsonDocument::fromJson(saved);
		// A saved arrangement from an older build may lack newer tabs;
		// normalization adds them where the profile puts them.
		if (document.isObject()) {
			LevelSidebarArrangement read;
			const QJsonObject object = document.object();
			const auto ids = [](const QJsonValue& value) {
				QStringList list;
				for (const QJsonValue& entry : value.toArray()) {
					list << (entry.isObject() ? entry.toObject().value(QStringLiteral("id")).toString() : entry.toString());
				}
				return list;
			};
			read.leading = ids(object.value(QStringLiteral("leading")));
			read.trailing = ids(object.value(QStringLiteral("trailing")));
			for (const QString& side : {QStringLiteral("leading"), QStringLiteral("trailing")}) {
				for (const QJsonValue& entry : object.value(side).toArray()) {
					if (entry.isObject() && entry.toObject().value(QStringLiteral("startsGroup")).toBool()) {
						read.groupStarts << entry.toObject().value(QStringLiteral("id")).toString();
					}
				}
			}
			read.leadingCurrent = object.value(QStringLiteral("leadingCurrent")).toString();
			read.trailingCurrent = object.value(QStringLiteral("trailingCurrent")).toString();
			if (!read.leading.isEmpty() || !read.trailing.isEmpty()) {
				return normalizedLevelSidebarArrangement(read, profile);
			}
		}
	}
	arrangement = levelSidebarArrangementForProfile(profile);
	return arrangement;
}

void ApplicationShell::applyLevelSidebarProfile()
{
	if (!m_levelLeadingSidebar) {
		return;
	}
	const QString family = levelSidebarFamilyForProfile(m_settings.selectedEditorProfileId());
	if (family != m_levelSidebarFamily) {
		m_levelSidebarFamily = family;
		arrangeLevelSidebars(savedLevelSidebarArrangement());
	} else {
		refreshLevelSidebarTitles();
	}
}

void ApplicationShell::refreshLevelSidebarTitles()
{
	const QString profile = m_settings.selectedEditorProfileId();
	const bool doom = m_levelMapDocument.format == LevelMapFormat::DoomWad;
	for (auto it = m_levelSidebarPages.cbegin(); it != m_levelSidebarPages.cend(); ++it) {
		it.value()->setTitle(levelSidebarTabTitle(it.key(), profile, doom));
		if (QAction* action = m_commands ? m_commands->action(QStringLiteral("map.sidebar.") + it.key()) : nullptr) {
			it.value()->setShortcutText(action->shortcut().toString(QKeySequence::NativeText));
		}
	}
}

void ApplicationShell::saveLevelSidebarState()
{
	if (m_arrangingLevelSidebars || m_restoringLevelSidebars || !m_levelLeadingSidebar || !m_levelTrailingSidebar) {
		return;
	}
	const QString profile = m_settings.selectedEditorProfileId();
	m_settings.setShellLayoutState(sidebarKey(QStringLiteral("arrangement/") + levelSidebarFamilyForProfile(profile)),
		QJsonDocument(levelSidebarArrangementJson(currentLevelSidebarArrangement(), profile)).toJson(QJsonDocument::Compact));
	const auto side = [this](const StudioSidebar* sidebar, const QString& name) {
		m_settings.setShellLayoutState(sidebarKey(name + QStringLiteral("/folded")), onOff(sidebar->isFolded()));
		if (sidebar->expandedWidth() > 0) {
			m_settings.setShellLayoutState(sidebarKey(name + QStringLiteral("/width")), QByteArray::number(sidebar->expandedWidth()));
		}
	};
	side(m_levelLeadingSidebar, QStringLiteral("leading"));
	side(m_levelTrailingSidebar, QStringLiteral("trailing"));
}

void ApplicationShell::restoreLevelSidebarState()
{
	if (!m_levelLeadingSidebar || !m_levelTrailingSidebar) {
		return;
	}
	const QScopedValueRollback<bool> restoring(m_restoringLevelSidebars, true);
	auto* splitter = qobject_cast<QSplitter*>(m_levelLeadingSidebar->parentWidget());
	for (auto [sidebar, name] : {std::pair {m_levelLeadingSidebar, QStringLiteral("leading")}, std::pair {m_levelTrailingSidebar, QStringLiteral("trailing")}}) {
		bool ok = false;
		const int width = m_settings.shellLayoutState(sidebarKey(name + QStringLiteral("/width"))).toInt(&ok);
		if (ok && width > sidebar->foldedWidth()) {
			sidebar->setExpandedWidth(width);
		}
		const bool folded = m_settings.shellLayoutState(sidebarKey(name + QStringLiteral("/folded"))) == QByteArrayLiteral("on");
		if (folded) {
			sidebar->setFolded(true);
			continue;
		}
		// A splitter state saved while the sidebar was folded leaves it as
		// narrow as its tab column; give it its width back.
		if (splitter && sidebar->expandedWidth() > 0) {
			QList<int> sizes = splitter->sizes();
			const int self = splitter->indexOf(sidebar);
			if (self >= 0 && self < sizes.size() && sizes.at(self) < sidebar->foldedWidth() + 40) {
				const int centre = splitter->indexOf(m_levelLeadingSidebar) == 0 ? 1 : 0;
				sizes[centre] = std::max(0, sizes.at(centre) - (sidebar->expandedWidth() - sizes.at(self)));
				sizes[self] = sidebar->expandedWidth();
				splitter->setSizes(sizes);
			}
		}
	}
	fitLevelSidebarsToWidth();
}

void ApplicationShell::fitLevelSidebarsToWidth(StudioSidebar* opened)
{
	if (m_fittingLevelSidebars || !m_levelLeadingSidebar || !m_levelTrailingSidebar) {
		return;
	}
	auto* splitter = qobject_cast<QSplitter*>(m_levelLeadingSidebar->parentWidget());
	if (!splitter || !splitter->isVisible() || splitter->width() <= 0) {
		return;
	}
	const auto targetSidebarWidth = [](StudioSidebar* sidebar, bool trailing) {
		const double scale = std::clamp(currentStudioTheme().textScalePercent, 50, 400) / 100.0;
		const double base = trailing ? 304.0 : 276.0;
		const double factor = scale > 1.0 ? std::pow(scale, 0.72) : std::sqrt(scale);
		return static_cast<int>(std::lround(base * factor)) + sidebar->foldedWidth() + 16;
	};
	const int leadTarget = targetSidebarWidth(m_levelLeadingSidebar, false);
	const int trailTarget = targetSidebarWidth(m_levelTrailingSidebar, true);
	const int total = splitter->width();
	const int handles = 2 * splitter->handleWidth();

	const QScopedValueRollback<bool> fitting(m_fittingLevelSidebars, true);
	const QScopedValueRollback<bool> restoring(m_restoringLevelSidebars, true);

	if (!m_levelLeadingSidebar->isFolded() && !m_levelTrailingSidebar->isFolded()) {
		const int leadingW = std::max(m_levelLeadingSidebar->width(), std::max(m_levelLeadingSidebar->expandedWidth(), leadTarget));
		const int trailingW = std::max(m_levelTrailingSidebar->width(), std::max(m_levelTrailingSidebar->expandedWidth(), trailTarget));
		const double scale = std::clamp(currentStudioTheme().textScalePercent, 50, 400) / 100.0;
		const int minCanvas = std::max(static_cast<int>(std::lround(480.0 * scale)), total * 60 / 100);
		if (total - leadingW - trailingW - handles < minCanvas) {
			// Preserve whichever sidebar the user just opened; otherwise fold the
			// leading browser column so the viewport keeps at least 60% of the width.
			StudioSidebar* toFold = (opened == m_levelLeadingSidebar) ? m_levelTrailingSidebar : m_levelLeadingSidebar;
			if (toFold && !toFold->isFolded()) {
				const int preserveW = std::max(toFold->expandedWidth(), toFold == m_levelTrailingSidebar ? trailTarget : leadTarget);
				toFold->setFolded(true);
				if (toFold->expandedWidth() < preserveW) {
					toFold->setExpandedWidth(preserveW);
				}
			}
		}
	}

	// Ensure whichever sidebar is open has enough room for the current text
	// scale (e.g. after switching 100% -> 200% or unfolding from a pre-layout fold).
	StudioSidebar* active = (opened && !opened->isFolded()) ? opened
		: (!m_levelTrailingSidebar->isFolded() ? m_levelTrailingSidebar
		: (!m_levelLeadingSidebar->isFolded() ? m_levelLeadingSidebar : nullptr));
	if (active) {
		const int desired = active == m_levelTrailingSidebar ? trailTarget : leadTarget;
		const int selfIdx = splitter->indexOf(active);
		const int centreIdx = 1;
		QList<int> sizes = splitter->sizes();
		if (selfIdx >= 0 && selfIdx < sizes.size() && sizes.size() == 3 && sizes.at(selfIdx) < desired) {
			const int otherW = sizes.at(selfIdx == 0 ? 2 : 0);
			const int maxAllowed = std::max(desired, total - otherW - handles - 240);
			const int clamped = std::min(desired, std::max(sizes.at(selfIdx), maxAllowed));
			const int delta = clamped - sizes.at(selfIdx);
			if (delta > 0 && sizes.at(centreIdx) - delta >= 200) {
				sizes[centreIdx] -= delta;
				sizes[selfIdx] = clamped;
				splitter->setSizes(sizes);
				active->setExpandedWidth(clamped);
			}
		}
	}
}

void ApplicationShell::showLevelSidebarTabMenu(StudioSidebar* sidebar, const QString& tabId, const QPoint& globalPosition)
{
	if (!sidebar) {
		return;
	}
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("levelSidebarTabMenu"));
	const bool leading = sidebar == m_levelLeadingSidebar;
	const bool mirrored = layoutDirection() == Qt::RightToLeft;
	// Physical sides read better than reading-order ones here: the leading
	// sidebar is on the left left to right.
	const bool toRight = leading != mirrored;
	QAction* move = nullptr;
	if (!tabId.isEmpty()) {
		SidebarPage* page = levelSidebarPage(tabId);
		const QString title = page ? page->title() : tabId;
		move = menu.addAction(studioIcon(toRight ? QStringLiteral("sidebar-right") : QStringLiteral("sidebar-left")),
			toRight ? tr("Move %1 to the Right Sidebar").arg(title) : tr("Move %1 to the Left Sidebar").arg(title));
		move->setObjectName(QStringLiteral("levelSidebarMoveTab"));
	}
	QAction* fold = menu.addAction(sidebar->isFolded() ? tr("Open Sidebar") : tr("Fold Sidebar"));
	fold->setObjectName(QStringLiteral("levelSidebarFold"));
	QAction* captions = menu.addAction(tr("Show Tab Captions"));
	captions->setObjectName(QStringLiteral("levelSidebarCaptions"));
	captions->setCheckable(true);
	captions->setChecked(sidebar->showsLabels());
	menu.addSeparator();
	QAction* reset = menu.addAction(studioIcon(QStringLiteral("refresh")), tr("Reset Sidebars"));
	reset->setObjectName(QStringLiteral("levelSidebarReset"));
	QAction* chosen = menu.exec(globalPosition);
	if (!chosen) {
		return;
	}
	if (chosen == move) {
		moveLevelSidebarPage(tabId);
	} else if (chosen == fold) {
		sidebar->setFolded(!sidebar->isFolded());
	} else if (chosen == captions) {
		setLevelSidebarCaptions(captions->isChecked());
	} else if (chosen == reset) {
		resetLevelSidebars();
	}
}

void ApplicationShell::moveLevelSidebarPage(const QString& tabId)
{
	LevelSidebarArrangement arrangement = currentLevelSidebarArrangement();
	StudioSidebar* target = nullptr;
	if (arrangement.leading.removeAll(tabId) > 0) {
		arrangement.trailing << tabId;
		arrangement.trailingCurrent = tabId;
		target = m_levelTrailingSidebar;
	} else if (arrangement.trailing.removeAll(tabId) > 0) {
		arrangement.leading << tabId;
		arrangement.leadingCurrent = tabId;
		target = m_levelLeadingSidebar;
	}
	if (!target) {
		return;
	}
	arrangement.groupStarts.removeAll(tabId);
	arrangeLevelSidebars(arrangement);
	target->showPage(tabId);
	saveLevelSidebarState();
	if (SidebarPage* page = levelSidebarPage(tabId)) {
		statusBar()->showMessage(tr("%1 moved to the other sidebar. Reset Sidebars on its tab menu puts every tab back.").arg(page->title()), 5000);
	}
}

void ApplicationShell::resetLevelSidebars()
{
	if (!m_levelLeadingSidebar || !m_levelTrailingSidebar) {
		return;
	}
	const QString profile = m_settings.selectedEditorProfileId();
	m_settings.setShellLayoutState(sidebarKey(QStringLiteral("arrangement/") + levelSidebarFamilyForProfile(profile)), QByteArray());
	arrangeLevelSidebars(levelSidebarArrangementForProfile(profile));
	m_levelLeadingSidebar->setFolded(false);
	m_levelTrailingSidebar->setFolded(false);
	setLevelSidebarCaptions(false);
	saveLevelSidebarState();
	statusBar()->showMessage(tr("Sidebars reset to the %1 arrangement.").arg(editorProfileDisplayNameForId(profile)), 4000);
}

void ApplicationShell::setLevelSidebarCaptions(bool show)
{
	for (StudioSidebar* sidebar : {m_levelLeadingSidebar, m_levelTrailingSidebar}) {
		if (sidebar) {
			sidebar->setShowLabels(show);
		}
	}
	m_settings.setShellLayoutState(sidebarKey(QStringLiteral("captions")), onOff(show));
	if (m_commands) {
		m_commands->setChecked(QStringLiteral("map.sidebar.captions"), show);
	}
}

void ApplicationShell::toggleLevelSidebar(bool leading)
{
	StudioSidebar* sidebar = leading ? m_levelLeadingSidebar : m_levelTrailingSidebar;
	if (sidebar && sidebar->count() > 0) {
		sidebar->setFolded(!sidebar->isFolded());
	}
}

void ApplicationShell::registerLevelSidebarCommands()
{
	const QString section = tr("Level Sidebars");
	for (const LevelSidebarTab& tab : levelSidebarTabs()) {
		StudioCommandRegistration command;
		command.commandId = tab.commandId;
		command.group = StudioCommandGroup::View;
		command.menuSection = section;
		command.label = tr("Show %1").arg(tab.title);
		command.statusTip = tab.description;
		command.iconName = tab.iconName;
		command.handler = [this, id = tab.id]() {
			setMode(StudioMode::Levels);
			showLevelSidebarPage(id, QString(), true);
		};
		// Show Surfaces toggles, as NetRadiant Custom's S shows and hides its
		// Surface Inspector (level_face_flags_actions.cpp).
		const bool surfaces = tab.id == QLatin1String("surfaces");
		if (surfaces) {
			command.checkable = true;
			command.handler = [this]() { toggleLevelSurfacesTab(); };
		}
		m_commands->registerCommand(command);
		if (surfaces) {
			refreshLevelSurfacesToggle();
		}
	}
	const auto add = [this, &section](const QString& id, const QString& label, const QString& tip, const QString& icon, std::function<void()> handler) {
		StudioCommandRegistration command;
		command.commandId = id;
		command.group = StudioCommandGroup::View;
		command.menuSection = section;
		command.label = label;
		command.statusTip = tip;
		command.iconName = icon;
		command.handler = std::move(handler);
		return m_commands->registerCommand(command);
	};
	add(QStringLiteral("map.sidebar.toggleLeading"), tr("Fold or Open the Browser Sidebar"),
		tr("Fold the sidebar of browsers down to its tabs, or open it again."), QStringLiteral("sidebar-left"), [this]() {
			setMode(StudioMode::Levels);
			toggleLevelSidebar(true);
		});
	add(QStringLiteral("map.sidebar.toggleTrailing"), tr("Fold or Open the Properties Sidebar"),
		tr("Fold the sidebar of properties down to its tabs, or open it again."), QStringLiteral("sidebar-right"), [this]() {
			setMode(StudioMode::Levels);
			toggleLevelSidebar(false);
		});
	if (QAction* captions = add(QStringLiteral("map.sidebar.captions"), tr("Sidebar Tab Captions"),
			tr("Name each sidebar tab under its glyph."), QString(), [this]() {
				const bool show = !(m_levelLeadingSidebar && m_levelLeadingSidebar->showsLabels());
				setLevelSidebarCaptions(show);
			})) {
		captions->setCheckable(true);
		captions->setChecked(m_settings.shellLayoutState(sidebarKey(QStringLiteral("captions"))) == QByteArrayLiteral("on"));
	}
	add(QStringLiteral("map.sidebar.reset"), tr("Reset Sidebars"), tr("Put every Levels sidebar tab back where the editor profile places it."),
		QStringLiteral("refresh"), [this]() { resetLevelSidebars(); });
	// Direct routes to two Map tab sections, so the statistics and the
	// worldspawn keys can be reached from the palette or a key without
	// opening the tab and finding the section. Each brings the section up
	// expanded with keyboard focus in its list.
	add(QStringLiteral("map.statistics"), tr("Show Map Statistics"),
		tr("Open the Map tab's Statistics: entity, brush, face, patch and texture counts, bounds and issues."), QStringLiteral("report"), [this]() {
			setMode(StudioMode::Levels);
			showLevelSidebarPage(QStringLiteral("map"), QStringLiteral("map.statistics"), true);
		});
	// NetRadiant Custom's Map Info (M): the same section, at its class table
	// (level_map_inspector_actions.cpp).
	add(QStringLiteral("map.mapInfo"), tr("Map Info"),
		tr("Open the Map tab's Statistics at its class table: brush, patch and entity totals, group and in-game entities, and every entity class with "
		   "its count."),
		QStringLiteral("report"), [this]() { showLevelMapInfo(); });
	add(QStringLiteral("map.worldspawn"), tr("Show Worldspawn Keys"),
		tr("Open the Map tab's Worldspawn list to add or change worldspawn keys; each change is one undo step."), QStringLiteral("key"), [this]() {
			setMode(StudioMode::Levels);
			showLevelSidebarPage(QStringLiteral("map"), QStringLiteral("map.worldspawn"), true);
		});
	add(QStringLiteral("map.showVisibilityTree"), tr("Show Visibility Tree"),
		tr("Open the View tab's unified Visibility Tree to search and toggle layers, groups, locks, object kinds, entity classes, and filter tags."),
		QStringLiteral("eye"), [this]() {
			setMode(StudioMode::Levels);
			showLevelSidebarPage(QStringLiteral("view"), QStringLiteral("view.visibility"), false);
			refreshLevelVisibilityTree(true);
			if (m_levelVisibilityTree) {
				m_levelVisibilityTree->focusSearch();
			}
		});
	StudioCommandRegistration repairHealth;
	repairHealth.commandId = QStringLiteral("map.repairHealth");
	repairHealth.group = StudioCommandGroup::Tools;
	repairHealth.label = tr("Repair Map Health Issues");
	repairHealth.statusTip = tr("Apply all automatic fixes for geometric and structural map health issues as one undo step.");
	repairHealth.iconName = QStringLiteral("hammer");
	repairHealth.handler = [this]() {
		setMode(StudioMode::Levels);
		showLevelSidebarPage(QStringLiteral("health"), QStringLiteral("health.problems"), false);
		repairLevelHealthIssues();
	};
	m_commands->registerCommand(repairHealth);
}

void ApplicationShell::refreshLevelEntityClassInfo()
{
	if (!m_levelEntityClassInfo || !m_levelMapPalette) {
		return;
	}
	const StudioThemeTokens& theme = currentStudioTheme();
	const QString mutedHex = theme.colors.textMuted.name(QColor::HexRgb);
	const QString pillBgHex = theme.colors.panelRaised.name(QColor::HexRgb);
	const QString borderHex = theme.colors.borderSubtle.name(QColor::HexRgb);
	const QString warnHex = theme.colors.warning.name(QColor::HexRgb);
	const auto esc = [](const QString& text) { return text.toHtmlEscaped(); };
	const auto pill = [&](const QString& text, const QString& fgHex = QString()) {
		return QStringLiteral("<span style='background:%1;border:1px solid %2;padding:1px 5px;border-radius:3px;color:%3;'>%4</span>")
			.arg(pillBgHex, borderHex, fgHex.isEmpty() ? mutedHex : fgHex, esc(text));
	};

	const QTreeWidgetItem* item = m_levelMapPalette->currentItem();
	const QString payload = item ? item->data(0, Qt::UserRole).toString() : QString();
	const bool placeable = !payload.isEmpty();
	if (m_levelPlaceInView) {
		m_levelPlaceInView->setEnabled(placeable && m_levelMapViewport && m_levelMapDocument.format != LevelMapFormat::Unknown);
	}
	int placedInMap = 0;
	if (placeable && m_levelMapDocument.format != LevelMapFormat::Unknown) {
		if (payload.startsWith(QStringLiteral("thing:"))) {
			const int type = payload.mid(6).toInt();
			for (const LevelMapDoomThing& t : m_levelMapDocument.doomThings) {
				placedInMap += t.type == type ? 1 : 0;
			}
		} else {
			const QString clsName = payload.section(QLatin1Char(':'), 1);
			for (const LevelMapEntity& ent : m_levelMapDocument.entities) {
				placedInMap += ent.className.compare(clsName, Qt::CaseInsensitive) == 0 ? 1 : 0;
			}
		}
	}
	if (m_levelPaletteSelectInMap) {
		m_levelPaletteSelectInMap->setEnabled(placedInMap > 0);
		m_levelPaletteSelectInMap->setText(placedInMap > 0 ? tr("Select (%1)").arg(placedInMap) : tr("Select in Map"));
	}
	if (!placeable) {
		const QString emptyMsg = m_levelMapDocument.format == LevelMapFormat::Unknown
			? tr("Open a map to see what it can place.")
			: tr("Choose a class above to read about it. Double-click or drag it onto a view to place it.");
		m_levelEntityClassInfo->setHtml(QStringLiteral("<p style='margin:0;color:%1;'>%2</p>").arg(mutedHex, esc(emptyMsg)));
		return;
	}
	if (payload.startsWith(QStringLiteral("thing:"))) {
		const int type = payload.mid(6).toInt();
		LevelPackDoomThing packThing;
		if (m_activeLevelPack.valid && m_activeLevelPack.findDoomThing(type, &packThing)) {
			const QColor col(packThing.color[0], packThing.color[1], packThing.color[2]);
			QString html;
			html += QStringLiteral("<div style='margin:0 0 4px 0;font-weight:bold;'>"
								   "<span style='background:%1;border:1px solid %2;'>&nbsp;&nbsp;&nbsp;</span> %3 <code>#%4</code></div>")
						.arg(col.name(QColor::HexRgb), borderHex, esc(packThing.name))
						.arg(packThing.type);
			QStringList badges;
			badges << pill(packThing.category);
			badges << pill(tr("r%1 × h%2").arg(packThing.radius).arg(packThing.height));
			if (!packThing.sourcePackId.isEmpty()) {
				badges << pill(packThing.sourcePackId);
			}
			if (placedInMap > 0) {
				badges << pill(tr("%1 in map").arg(placedInMap));
			}
			html += QStringLiteral("<div style='margin:0 0 5px 0;'>%1</div>").arg(badges.join(QStringLiteral(" ")));
			if (!packThing.description.isEmpty()) {
				html += QStringLiteral("<p style='margin:0;'>%1</p>").arg(esc(packThing.description));
			}
			m_levelEntityClassInfo->setHtml(html);
			return;
		}
		for (const LevelMapDoomThingType& thing : levelMapDoomThingTypes(m_levelMapDocument.doomFormat)) {
			if (thing.type == type) {
				m_levelEntityClassInfo->setHtml(QStringLiteral("<div style='margin:0 0 4px 0;font-weight:bold;'>%1 <code>#%2</code></div>"
															   "<p style='margin:0;color:%3;'>%4</p>")
													.arg(esc(thing.name))
													.arg(thing.type)
													.arg(mutedHex, esc(thing.category)));
				return;
			}
		}
		m_levelEntityClassInfo->setHtml(QStringLiteral("<p style='margin:0;'>%1</p>").arg(esc(tr("DoomEd number %1.").arg(type))));
		return;
	}
	const QString className = payload.section(QLatin1Char(':'), 1);
	EntityClassDefinition definition;
	if (!m_entityDefinitions.classForName(className, &definition)) {
		m_levelEntityClassInfo->setHtml(
			QStringLiteral("<div style='margin:0 0 4px 0;font-weight:bold;'><code>%1</code></div>"
						   "<p style='margin:0;color:%2;'>%3</p>")
				.arg(esc(className), mutedHex,
					esc(tr("No definition is loaded for this class, so its keys are not known. Load entity definitions on the Map tab."))));
		return;
	}
	QString html;
	const QString swatchSpan = definition.hasColor
		? QStringLiteral("<span style='background:%1;border:1px solid %2;'>&nbsp;&nbsp;&nbsp;</span> ")
			  .arg(QColor(definition.color[0], definition.color[1], definition.color[2]).name(QColor::HexRgb), borderHex)
		: QString();
	html += QStringLiteral("<div style='margin:0 0 4px 0;font-weight:bold;'>%1<code>%2</code></div>").arg(swatchSpan, esc(definition.className));
	QStringList badges;
	badges << pill(definition.kind == EntityClassKind::Point ? tr("Point") : (definition.kind == EntityClassKind::Brush ? tr("Brush") : tr("Base")));
	if (definition.hasSize) {
		badges << pill(QStringLiteral("%1×%2×%3")
						   .arg(definition.maxs[0] - definition.mins[0])
						   .arg(definition.maxs[1] - definition.mins[1])
						   .arg(definition.maxs[2] - definition.mins[2]));
	}
	if (!definition.sourcePath.isEmpty() && definition.sourcePath.startsWith(QStringLiteral("builtin:pack:"))) {
		badges << pill(definition.sourcePath.section(QLatin1Char(':'), -1));
	}
	if (placedInMap > 0) {
		badges << pill(tr("%1 in map").arg(placedInMap));
	}
	html += QStringLiteral("<div style='margin:0 0 5px 0;'>%1</div>").arg(badges.join(QStringLiteral(" ")));
	if (!definition.description.trimmed().isEmpty()) {
		html += QStringLiteral("<p style='margin:0 0 5px 0;'>%1</p>").arg(esc(definition.description.simplified()));
	}
	if (!definition.keys.isEmpty()) {
		QStringList keyPills;
		const qsizetype limit = std::min<qsizetype>(definition.keys.size(), 12);
		for (qsizetype i = 0; i < limit; ++i) {
			const EntityKeyDefinition& k = definition.keys.at(i);
			keyPills << pill(k.required ? tr("%1*").arg(k.key) : k.key, k.required ? warnHex : QString());
		}
		if (definition.keys.size() > limit) {
			keyPills << pill(tr("+%1 more").arg(definition.keys.size() - limit));
		}
		html += QStringLiteral("<div style='margin:0 0 4px 0;color:%1;'><b>%2</b> %3</div>")
					.arg(mutedHex, esc(tr("Keys:")), keyPills.join(QStringLiteral(" ")));
	}
	if (!definition.spawnflags.isEmpty()) {
		QStringList flagNames;
		for (const EntitySpawnflagDefinition& flag : definition.spawnflags) {
			flagNames << flag.name;
		}
		html += QStringLiteral("<div style='margin:0 0 4px 0;color:%1;'><b>%2</b> %3</div>")
					.arg(mutedHex, esc(tr("Flags:")), esc(flagNames.join(QStringLiteral(", "))));
	}
	if (!definition.modelHint.isEmpty()) {
		html += QStringLiteral("<div style='margin:0;color:%1;'><b>%2</b> <code>%3</code></div>")
					.arg(mutedHex, esc(tr("Model:")), esc(definition.modelHint));
	}
	m_levelEntityClassInfo->setHtml(html);
}

void ApplicationShell::refreshLevelAssetScopeControls()
{
	const bool standalone = m_activeManagedWorkspace && m_activeManagedWorkspace->standalone;
	const WorkspaceAssetScope effectiveScope = standalone ? WorkspaceAssetScope::WorkspaceOnly : m_levelAssetScope;
	if (m_levelTexturesSection) {
		if (!m_levelTexturesAll) {
			m_levelTexturesSection->setTitle(tr("In This Map"));
		} else if (effectiveScope == WorkspaceAssetScope::WorkspaceOnly) {
			m_levelTexturesSection->setTitle(standalone ? tr("Workspace (Standalone)") : tr("Workspace Only"));
		} else if (effectiveScope == WorkspaceAssetScope::GameOnly) {
			m_levelTexturesSection->setTitle(tr("Game Content"));
		} else {
			m_levelTexturesSection->setTitle(tr("Workspace & Game"));
		}
	}
	const auto syncMenu = [&](QToolButton* btn, bool hasMapOption) {
		if (!btn || !btn->menu()) {
			return;
		}
		for (QAction* action : btn->menu()->actions()) {
			const QString id = action->data().toString();
			const bool isGameChoice = (id == workspaceAssetScopeId(WorkspaceAssetScope::WorkspaceAndGame)
				|| id == workspaceAssetScopeId(WorkspaceAssetScope::GameOnly));
			action->setEnabled(!standalone || !isGameChoice);
			if (hasMapOption && id == QLatin1String("map")) {
				action->setChecked(!m_levelTexturesAll);
			} else if (hasMapOption) {
				action->setChecked(m_levelTexturesAll && id == workspaceAssetScopeId(effectiveScope));
			} else {
				action->setChecked(id == workspaceAssetScopeId(effectiveScope));
			}
		}
		btn->setToolTip(standalone
				? tr("Asset source: Workspace Only (Standalone workspace — retail game content is hidden).")
				: tr("Asset source: %1").arg(hasMapOption && !m_levelTexturesAll ? tr("In This Map") : workspaceAssetScopeDisplayName(effectiveScope)));
	};
	syncMenu(m_levelTextureScopeBtn, true);
	syncMenu(m_levelModelScopeBtn, false);
	syncMenu(m_levelSoundScopeBtn, false);
}

QStringList ApplicationShell::levelPackageTextureNames()
{
	const PackageArchive& archive = packageViewArchive();
	const bool standalone = m_activeManagedWorkspace && m_activeManagedWorkspace->standalone;
	const WorkspaceAssetScope scope = standalone ? WorkspaceAssetScope::WorkspaceOnly : m_levelAssetScope;
	const bool includeWorkspace = (scope != WorkspaceAssetScope::GameOnly);
	const bool includeGame = (!standalone && scope != WorkspaceAssetScope::WorkspaceOnly);
	const bool idTech4 = levelMapIsIdTech4(m_levelMapDocument);
	const QStringList enabledMods = levelMapEnabledMods(m_levelMapDocument);
	const bool useMods = !enabledMods.isEmpty();
	const QStringList looseAssets = !archive.isOpen() ? resolveLevelMapLooseAssetPaths(m_levelMapDocument) : QStringList();
	const bool useLooseAssets = !looseAssets.isEmpty();
	if (idTech4 || useMods || useLooseAssets || includeGame) {
		refreshLevelBaseReaders();
	}
	const QVector<std::shared_ptr<const PackageArchiveReader>> bases = levelBaseReaders();
	const QString key = packageViewKey() + (archive.isOpen() ? QStringLiteral("|open") : QStringLiteral("|closed"))
		+ QLatin1Char('|') + workspaceAssetScopeId(scope)
		+ (standalone ? QStringLiteral("|standalone") : QString())
		+ QLatin1Char('|') + (bases.isEmpty() ? QString() : m_levelBaseReadersKey)
		+ (idTech4 ? QStringLiteral("|idtech4") : QString())
		+ ((useMods || useLooseAssets) ? QStringLiteral("|mods|") + enabledMods.join(QLatin1Char(';')) : QString());
	if (key == m_levelPackageTextureKey) {
		return m_levelPackageTextureNames;
	}
	if (idTech4 && ((includeWorkspace && archive.isOpen()) || (includeGame && !bases.isEmpty()))) {
		if (key == m_levelPackageTextureLoadingKey) {
			return {};
		}
		m_levelPackageTextureLoadingKey = key;
		std::shared_ptr<const PackageArchiveReader> reader;
		if (includeWorkspace && includeGame) {
			reader = levelMaterialReader(archive.isOpen() ? std::make_shared<PackageArchive>(archive) : nullptr);
		} else if (includeWorkspace) {
			reader = archive.isOpen() ? std::make_shared<PackageArchive>(archive) : nullptr;
		} else if (includeGame) {
			reader = levelMaterialReader(nullptr);
		}
		const int token = studioWorkTracker().begin(tr("Reading Doom 3 materials"));
		QPointer<ApplicationShell> self(this);
		QThreadPool::globalInstance()->start([self, reader, key, token, includeWorkspace]() {
			IdTech4DeclScanOptions options;
			options.maximumTotalBytes = 32LL * 1024 * 1024;
			const QVector<IdTech4PackageMaterial> materials = reader ? idTech4PackageMaterials(*reader, options) : QVector<IdTech4PackageMaterial>();
			QMetaObject::invokeMethod(QCoreApplication::instance(), [self, key, token, materials, includeWorkspace]() {
				studioWorkTracker().end(token);
				if (!self || self->m_levelPackageTextureLoadingKey != key) {
					return;
				}
				self->m_levelPackageTextureLoadingKey.clear();
				self->m_levelPackageTextureKey = key;
				self->m_levelPackageTextureNames.clear();
				self->m_levelPackageTextureImages.clear();
				self->m_levelPackageTextureSources.clear();
				for (const IdTech4PackageMaterial& material : materials) {
					self->m_levelPackageTextureNames << material.name;
					self->m_levelPackageTextureSources.insert(material.name.toCaseFolded(),
						(!material.base && includeWorkspace) ? QStringLiteral("workspace") : QStringLiteral("game:base"));
					if (!material.base && !material.image.isEmpty()) {
						self->m_levelPackageTextureImages.insert(material.name.toCaseFolded(), material.image);
					}
				}
				self->refreshLevelMapTextures();
			}, Qt::QueuedConnection);
		});
		return {};
	}
	m_levelPackageTextureLoadingKey.clear();
	m_levelPackageTextureKey = key;
	m_levelPackageTextureNames.clear();
	m_levelPackageTextureImages.clear();
	m_levelPackageTextureSources.clear();
	QSet<QString> seen;
	const auto appendFrom = [&](const PackageArchiveReader& reader, const QString& sourceTag) {
		for (const QString& name : levelSmartTagPackageMaterials(reader)) {
			const QString folded = name.toCaseFolded();
			if (!seen.contains(folded)) {
				seen.insert(folded);
				m_levelPackageTextureNames << name;
				m_levelPackageTextureSources.insert(folded, sourceTag);
			}
		}
	};
	if (includeWorkspace && archive.isOpen()) {
		appendFrom(archive, QStringLiteral("workspace"));
	}
	if (includeGame && !bases.isEmpty()) {
		for (auto it = bases.crbegin(); it != bases.crend(); ++it) {
			if (*it) {
				const QString label = QFileInfo((*it)->sourcePath()).fileName();
				appendFrom(**it, QStringLiteral("game:") + (label.isEmpty() ? QStringLiteral("base") : label));
			}
		}
	} else if ((useMods || useLooseAssets) && !bases.isEmpty() && !standalone) {
		GameInstallationProfile installation;
		const QString gameRoot = selectedGameInstallation(&installation) ? installation.rootPath : QString();
		const QString fallbackRoot = levelMapModFallbackRoot(m_levelMapDocument, archive.isOpen() ? packageOpenPath() : QString());
		QSet<QString> extraPaths;
		if (useLooseAssets) {
			for (const QString& p : looseAssets) {
				extraPaths.insert(QFileInfo(p).absoluteFilePath().toCaseFolded());
			}
		}
		if (useMods) {
			for (const QString& p : levelMapModAssetPaths(resolveLevelMapModAssetLayers(m_levelMapDocument, gameRoot, fallbackRoot))) {
				extraPaths.insert(QFileInfo(p).absoluteFilePath().toCaseFolded());
			}
		}
		for (const std::shared_ptr<const PackageArchiveReader>& base : bases) {
			if (base && extraPaths.contains(QFileInfo(base->sourcePath()).absoluteFilePath().toCaseFolded())) {
				appendFrom(*base, QStringLiteral("game:") + QFileInfo(base->sourcePath()).fileName());
			}
		}
	}
	return m_levelPackageTextureNames;
}

void ApplicationShell::setLevelTextureTileSize(int pixels)
{
	if (!m_levelMapTextures) {
		return;
	}
	setBaseIconSize(m_levelMapTextures, QSize(pixels, pixels));
	m_settings.setShellLayoutState(QStringLiteral("levelTextures/tile"), QByteArray::number(pixels));
	refreshLevelMapTextures();
}

void ApplicationShell::placeLevelPaletteInView()
{
	const QTreeWidgetItem* item = m_levelMapPalette ? m_levelMapPalette->currentItem() : nullptr;
	const QString payload = item ? item->data(0, Qt::UserRole).toString() : QString();
	if (payload.isEmpty()) {
		statusBar()->showMessage(tr("Choose a class in Entities before placing it."));
		return;
	}
	placeFromLevelMapPalette(payload, QPointF(-1.0, -1.0));
}

} // namespace slopstudio
