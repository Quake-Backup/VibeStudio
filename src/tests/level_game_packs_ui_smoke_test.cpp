#include "app/application_shell.h"
#include "app/level_document_dialog.h"
#include "app/level_game_packs_dialog.h"
#include "app/level_object_list.h"
#include "app/studio_theme.h"
#include "core/studio_settings.h"
#include "tests/level_object_test_helpers.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFrame>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QThread>
#include <QToolButton>
#include <QTranslator>
#include <QTreeWidget>

#include <cstdlib>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* message, const QString& detail = {})
{
	if (!condition) {
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << " (" << detail.toStdString() << ")";
		}
		std::cerr << "\n";
	}
	return condition;
}

class ExpandedLabels final : public QTranslator {
public:
	QString translate(const char*, const char* sourceText, const char*, int) const override
	{
		const QString text = QString::fromUtf8(sourceText);
		return text.isEmpty() ? text : text + QStringLiteral(" — ") + text.left(12);
	}
};

} // namespace

int main(int argc, char** argv)
{
	if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
		qputenv("QT_QPA_PLATFORM", "offscreen");
	}
	QApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return EXIT_FAILURE;
	}
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));

	const QString captureDir = qEnvironmentVariable("SLOPSTUDIO_CAPTURE_DIR").trimmed();
	const auto captureWidget = [&captureDir](QWidget* widget, const QString& fileName) {
		if (captureDir.isEmpty() || !widget) {
			return;
		}
		QDir().mkpath(captureDir);
		QImage image(widget->size(), QImage::Format_ARGB32_Premultiplied);
		image.fill(Qt::transparent);
		widget->render(&image);
		image.save(QDir(captureDir).filePath(fileName), "PNG");
	};

	bool ok = true;

	// 1. Test LevelGamePacksDialog across 100% Dark and 200% High-Contrast Dark + RTL + expanded strings.
	for (int scale : {100, 200}) {
		ExpandedLabels translator;
		if (scale == 200) {
			app.installTranslator(&translator);
		}
		applyStudioTheme(app, studioThemeTokens(scale == 100 ? StudioTheme::Dark : StudioTheme::HighContrastDark, UiDensity::Standard, scale));

		LevelGamePacksDialog dialog(QStringLiteral("quake"), {QStringLiteral("mod-quake-ad")});
		if (scale == 200) {
			dialog.setLayoutDirection(Qt::RightToLeft);
			dialog.resize(1120, 760);
		}
		dialog.show();
		app.processEvents();

		auto* filter = dialog.findChild<QLineEdit*>(QStringLiteral("packBrowserFilter"));
		auto* engine = dialog.findChild<QComboBox*>(QStringLiteral("packBrowserEngine"));
		auto* tree = dialog.findChild<QTreeWidget*>(QStringLiteral("packBrowserTree"));
		auto* mods = dialog.findChild<QListWidget*>(QStringLiteral("packBrowserMods"));
		auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("packBrowserPreviewTabs"));
		auto* entitiesKind = dialog.findChild<QComboBox*>(QStringLiteral("packBrowserEntitiesKind"));
		auto* entitiesTree = dialog.findChild<QTreeWidget*>(QStringLiteral("packBrowserEntitiesTree"));
		auto* entityDetails = dialog.findChild<QTextBrowser*>(QStringLiteral("packBrowserEntityDetails"));
		auto* applyBtn = dialog.findChild<QPushButton*>(QStringLiteral("packBrowserApply"));

		ok &= expect(filter && engine && tree && mods && tabs && entitiesKind && entitiesTree && entityDetails && applyBtn,
			"pack browser core widgets exist");
		if (!filter || !engine || !tree || !mods || !tabs || !entitiesKind || !entitiesTree || !entityDetails || !applyBtn) {
			return EXIT_FAILURE;
		}
		ok &= expect(!filter->accessibleName().isEmpty() && !tree->accessibleName().isEmpty() && !mods->accessibleName().isEmpty()
				&& !entitiesKind->accessibleName().isEmpty() && !entityDetails->accessibleName().isEmpty(),
			"pack browser controls expose accessible names");
		ok &= expect(dialog.selectedGamePackId() == QStringLiteral("quake"), "initial game pack selected");
		ok &= expect(dialog.selectedModPackIds().contains(QStringLiteral("mod-quake-ad")), "initial mod pack checked");
		const int allQuakeEntities = entitiesTree->topLevelItemCount();
		ok &= expect(allQuakeEntities > 50, "Quake + AD preview lists merged entities", QString::number(allQuakeEntities));
		ok &= expect(entitiesTree->isSortingEnabled(), "pack browser entities tree enables column sorting");
		ok &= expect(!entityDetails->toPlainText().trimmed().isEmpty(), "entity details pane populates automatically for selected entity");
		if (scale == 100) {
			tabs->setCurrentIndex(1);
			app.processEvents();
			captureWidget(&dialog, QStringLiteral("pack-browser-entities.png"));
		}

		// Verify Kind / Category filter combo filters Brush and Mod-Added classes accurately.
		entitiesKind->setCurrentIndex(entitiesKind->findData(QStringLiteral("brush")));
		app.processEvents();
		ok &= expect(entitiesTree->topLevelItemCount() > 0 && entitiesTree->topLevelItemCount() < allQuakeEntities,
			"Brush kind filter narrows resolved entity list", QString::number(entitiesTree->topLevelItemCount()));
		entitiesKind->setCurrentIndex(entitiesKind->findData(QStringLiteral("mod")));
		app.processEvents();
		ok &= expect(entitiesTree->topLevelItemCount() > 0 && entitiesTree->topLevelItemCount() < allQuakeEntities,
			"Mod-Added kind filter isolates Arcane Dimensions entities", QString::number(entitiesTree->topLevelItemCount()));
		entitiesKind->setCurrentIndex(entitiesKind->findData(QString()));
		app.processEvents();
		ok &= expect(entitiesTree->topLevelItemCount() == allQuakeEntities, "All Kinds restores full resolved entity list");

		// Check a second compatible mod pack (Copper) live and verify composition updates.
		for (int row = 0; row < mods->count(); ++row) {
			QListWidgetItem* item = mods->item(row);
			if (item->data(Qt::UserRole).toString() == QStringLiteral("mod-quake-copper")) {
				item->setCheckState(Qt::Checked);
				break;
			}
		}
		app.processEvents();
		ok &= expect(dialog.selectedModPackIds().contains(QStringLiteral("mod-quake-copper")), "checking Copper mod updates selection");
		EntityClassDefinition triggerVoid;
		ok &= expect(dialog.resolvedPack().entities.classForName(QStringLiteral("trigger_void"), &triggerVoid),
			"live preview reflects newly checked Copper mod");

		// Filter by engine generation (idTech 1) and verify Hexen shows things and specials.
		engine->setCurrentIndex(engine->findData(QStringLiteral("idtech1")));
		app.processEvents();
		ok &= expect(tree->topLevelItemCount() == 1 && tree->topLevelItem(0)->childCount() >= 7, "idTech 1 filter shows all 7 idTech 1 packs");
		filter->setText(QStringLiteral("Hexen"));
		app.processEvents();
		ok &= expect(tree->topLevelItemCount() == 1 && tree->topLevelItem(0)->childCount() >= 1, "text filter finds Hexen");
		tree->setCurrentItem(tree->topLevelItem(0)->child(0));
		app.processEvents();
		ok &= expect(dialog.selectedGamePackId() == QStringLiteral("hexen"), "selecting Hexen updates active preview");
		ok &= expect(!dialog.resolvedPack().doomThings.isEmpty() && !dialog.resolvedPack().doomLineSpecials.isEmpty(),
			"Hexen preview populates DoomEd things and ACS specials");
		int monstersCategoryIndex = -1;
		for (int i = 0; i < entitiesKind->count(); ++i) {
			if (entitiesKind->itemData(i).toString().startsWith(QStringLiteral("cat:Monsters"), Qt::CaseInsensitive)) {
				monstersCategoryIndex = i;
				break;
			}
		}
		ok &= expect(monstersCategoryIndex >= 0, "Hexen populates Monsters category in kind filter");
		if (monstersCategoryIndex >= 0) {
			const int allHexenThings = entitiesTree->topLevelItemCount();
			entitiesKind->setCurrentIndex(monstersCategoryIndex);
			app.processEvents();
			ok &= expect(entitiesTree->topLevelItemCount() > 0 && entitiesTree->topLevelItemCount() < allHexenThings,
				"Hexen Monsters category filter narrows things list", QString::number(entitiesTree->topLevelItemCount()));
			entitiesKind->setCurrentIndex(0);
			app.processEvents();
		}

		applyBtn->click();
		ok &= expect(dialog.result() == QDialog::Accepted && !dialog.resetToAutoRequested(), "Apply Pack accepts dialog");

		if (scale == 200) {
			app.removeTranslator(&translator);
		}
	}

	applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));

	// 2. Test NewLevelMapDialog with game packs and compatible mod packs.
	{
		NewLevelMapDialog dialog;
		dialog.show();
		app.processEvents();
		auto* game = dialog.findChild<QComboBox*>(QStringLiteral("newMapGame"));
		auto* mods = dialog.findChild<QListWidget*>(QStringLiteral("newMapMods"));
		auto* marker = dialog.findChild<QLineEdit*>(QStringLiteral("newMapMarker"));
		ok &= expect(game && mods && marker, "NewLevelMapDialog includes game, mods, and marker controls");
		if (game && mods && marker) {
			ok &= expect(game->count() >= 38, "NewLevelMapDialog offers all 38+ game packs", QString::number(game->count()));
			game->setCurrentIndex(game->findData(QStringLiteral("quake")));
			app.processEvents();
			ok &= expect(mods->isVisible() && mods->count() >= 12, "Quake displays compatible mod packs including Re-release and MG1 in New Map dialog");
			for (int row = 0; row < mods->count(); ++row) {
				if (mods->item(row)->data(Qt::UserRole).toString() == QStringLiteral("mod-quake-ad")) {
					mods->item(row)->setCheckState(Qt::Checked);
					break;
				}
			}
			const LevelMapCreateRequest req = dialog.request();
			ok &= expect(req.game == QStringLiteral("quake") && req.modPacks == QStringList({QStringLiteral("mod-quake-ad")}),
				"NewLevelMapDialog request carries selected mod packs");

			game->setCurrentIndex(game->findData(QStringLiteral("doom-udmf")));
			app.processEvents();
			ok &= expect(marker->isVisible(), "doom-udmf displays WAD map marker field");
		}
	}

	// 3. Test ApplicationShell live pack switching, document bar badge, Map sidebar controls, palette, and smart tags.
	{
		ApplicationShell shell;
		shell.resize(1380, 860);
		shell.show();
		app.processEvents();

		LevelMapCreateRequest req;
		req.game = QStringLiteral("quake");
		req.modPacks = {QStringLiteral("mod-quake-ad")};
		req.name = QStringLiteral("ad_test");
		req.starterRoom = true;
		QString error;
		ok &= expect(shell.createLevelDocument(req, &error), "ApplicationShell creates Quake + AD document", error);
		app.processEvents();

		auto* badge = shell.findChild<QToolButton*>(QStringLiteral("levelMapPackButton"));
		auto* packCombo = shell.findChild<QComboBox*>(QStringLiteral("levelMapGamePackCombo"));
		auto* modList = shell.findChild<QListWidget*>(QStringLiteral("levelMapModPackList"));
		auto* palette = shell.findChild<QTreeWidget*>(QStringLiteral("levelMapPalette"));
		ok &= expect(badge && packCombo && modList && palette, "ApplicationShell exposes pack toolbar badge, Map sidebar pack controls, and palette");
		const auto paletteContains = [palette](const QString& needle) {
			if (!palette) {
				return false;
			}
			for (int i = 0; i < palette->topLevelItemCount(); ++i) {
				QTreeWidgetItem* group = palette->topLevelItem(i);
				for (int j = 0; j < group->childCount(); ++j) {
					if (group->child(j)->text(0).contains(needle, Qt::CaseInsensitive)) {
						return true;
					}
				}
			}
			return false;
		};
		if (badge) {
			ok &= expect(badge->text().contains(QStringLiteral("Quake")) && badge->text().contains(QStringLiteral("AD")),
				"document bar badge reflects Quake + AD", badge->text());
		}
		ok &= expect(paletteContains(QStringLiteral("monster_drole")),
			"shell entity palette exposes Arcane Dimensions classes (monster_drole)");

		// Check Copper live in the Map sidebar mod list and verify trigger_void appears in the palette!
		if (modList) {
			for (int row = 0; row < modList->count(); ++row) {
				if (modList->item(row)->data(Qt::UserRole).toString() == QStringLiteral("mod-quake-copper")) {
					modList->item(row)->setCheckState(Qt::Checked);
					break;
				}
			}
			app.processEvents();
			ok &= expect(paletteContains(QStringLiteral("trigger_void")),
				"toggling Copper mod in Map sidebar updates entity palette with trigger_void");
		}

		// Verify modernised Entity Palette controls: kind chips, count label, Select in Map, and rich HTML preview card.
		auto* paletteCount = shell.findChild<QLabel*>(QStringLiteral("levelMapPaletteCount"));
		auto* paletteBrushChip = shell.findChild<QToolButton*>(QStringLiteral("levelPaletteKindChip-brush"));
		auto* paletteAllChip = shell.findChild<QToolButton*>(QStringLiteral("levelPaletteKindChip-all"));
		auto* paletteSelectBtn = shell.findChild<QPushButton*>(QStringLiteral("levelPaletteSelectInMap"));
		auto* classInfo = shell.findChild<QTextBrowser*>(QStringLiteral("levelEntityClassInfo"));
		ok &= expect(paletteCount && paletteBrushChip && paletteAllChip && paletteSelectBtn && classInfo,
			"modernised Entity Palette controls exist (count, kind chips, select in map, QTextBrowser preview)");
		if (palette && paletteBrushChip && paletteAllChip && classInfo) {
			const auto paletteRowVisible = [palette](const QString& clsName) {
				for (int i = 0; i < palette->topLevelItemCount(); ++i) {
					QTreeWidgetItem* group = palette->topLevelItem(i);
					for (int j = 0; j < group->childCount(); ++j) {
						QTreeWidgetItem* child = group->child(j);
						if (child->text(0).compare(clsName, Qt::CaseInsensitive) == 0) {
							return !group->isHidden() && !child->isHidden();
						}
					}
				}
				return false;
			};
			paletteBrushChip->click();
			app.processEvents();
			ok &= expect(paletteRowVisible(QStringLiteral("func_door")) && !paletteRowVisible(QStringLiteral("info_player_start")),
				"Palette Brush filter chip hides point entities and keeps brush entities");
			paletteAllChip->click();
			app.processEvents();
			ok &= expect(paletteRowVisible(QStringLiteral("info_player_start")),
				"Palette All filter chip restores point entities");

			// Select monster_drole in palette and verify rich HTML preview card updates.
			for (int i = 0; i < palette->topLevelItemCount(); ++i) {
				QTreeWidgetItem* group = palette->topLevelItem(i);
				for (int j = 0; j < group->childCount(); ++j) {
					if (group->child(j)->text(0) == QStringLiteral("monster_drole")) {
						palette->setCurrentItem(group->child(j));
						break;
					}
				}
			}
			app.processEvents();
			ok &= expect(classInfo->toPlainText().contains(QStringLiteral("monster_drole")),
				"rich Entity Palette preview card describes highlighted class", classInfo->toPlainText().left(80));
		}

		// Verify Map Objects Outliner kind chips and DecorationRole swatches.
		auto* objectsView = shell.findChild<LevelObjectList*>(QStringLiteral("levelMapObjects"));
		auto* objEntityChip = shell.findChild<QToolButton*>(QStringLiteral("levelObjectKindChip-entity"));
		auto* objAllChip = shell.findChild<QToolButton*>(QStringLiteral("levelObjectKindChip-all"));
		ok &= expect(objectsView && objEntityChip && objAllChip, "Map Objects Outliner exposes kind filter chips");
		if (objectsView && objectsView->model() && objectsView->model()->rowCount() > 0) {
			const QVariant deco = objectsView->model()->data(objectsView->model()->index(0, 0), Qt::DecorationRole);
			ok &= expect(deco.canConvert<QIcon>() && !deco.value<QIcon>().isNull(), "Map Objects Outliner rows expose visual icons/swatches");
			const auto waitForObjectFilter = [&app, objectsView]() {
				QElapsedTimer timer;
				timer.start();
				while (objectsView->isFiltering() && timer.elapsed() < 3000) {
					app.processEvents();
					QThread::msleep(10);
				}
				app.processEvents();
			};
			const int allRows = objectsView->matchingCount();
			objEntityChip->click();
			waitForObjectFilter();
			const int entityRows = objectsView->matchingCount();
			ok &= expect(entityRows > 0 && entityRows < allRows, "Outliner Entities chip filters to entities only",
				QStringLiteral("%1 / %2").arg(entityRows).arg(allRows));
			objAllChip->click();
			waitForObjectFilter();
			ok &= expect(objectsView->matchingCount() == allRows, "Outliner All chip restores full object list");
		}

		// Verify Worldspawn remove button exists and exposes accessible name.
		auto* worldspawnTree = shell.findChild<QTreeWidget*>(QStringLiteral("levelWorldspawn"));
		auto* worldspawnRemove = shell.findChild<QToolButton*>(QStringLiteral("levelWorldspawnRemove"));
		ok &= expect(worldspawnTree && worldspawnRemove && !worldspawnRemove->accessibleName().isEmpty(),
			"Worldspawn editor exposes tree and accessible Remove Key button");

		// Select the starter room's point entity (info_player_start) and exercise the modernised Entity Inspector!
		int pointEntityId = -1;
		for (const LevelMapEntity& ent : shell.levelDocument().entities) {
			if (ent.className.compare(QStringLiteral("info_player_start"), Qt::CaseInsensitive) == 0) {
				pointEntityId = ent.id;
				break;
			}
		}
		ok &= expect(pointEntityId >= 0, "starter room contains info_player_start");
		if (pointEntityId >= 0 && objectsView) {
			const int entityRow = objectsView->rowForSelector(QStringLiteral("entity:%1").arg(pointEntityId));
			ok &= expect(entityRow >= 0, "Outliner lists info_player_start row");
			if (entityRow >= 0) {
				tests::setObjectCurrentRow(objectsView, entityRow);
			}
			app.processEvents();

			auto* inspHeader = shell.findChild<QFrame*>(QStringLiteral("entityInspectorHeader"));
			auto* inspTitle = shell.findChild<QLabel*>(QStringLiteral("entityInspectorTitle"));
			auto* inspFilter = shell.findChild<QLineEdit*>(QStringLiteral("entityInspectorFilter"));
			auto* inspTree = shell.findChild<QTreeWidget*>(QStringLiteral("entityInspector"));
			auto* addBar = shell.findChild<QWidget*>(QStringLiteral("entityInspectorAddBar"));
			auto* addKey = shell.findChild<QComboBox*>(QStringLiteral("entityInspectorAddKey"));
			auto* addValue = shell.findChild<QComboBox*>(QStringLiteral("entityInspectorAddValue"));
			auto* addButton = shell.findChild<QToolButton*>(QStringLiteral("entityInspectorAddButton"));
			auto* keyHelp = shell.findChild<QFrame*>(QStringLiteral("entityInspectorKeyHelp"));
			ok &= expect(inspHeader && inspTitle && inspFilter && inspTree && addBar && addKey && addValue && addButton && keyHelp,
				"modernised Entity Inspector controls exist");
			if (inspHeader && inspTitle && inspFilter && inspTree && addBar && addKey && addValue && addButton && keyHelp) {
				ok &= expect(inspHeader->isVisible() && inspTitle->text().contains(QStringLiteral("info_player_start")),
					"Entity Inspector header displays selected classname", inspTitle->text());
				ok &= expect(!inspFilter->accessibleName().isEmpty() && !addKey->accessibleName().isEmpty() && !addValue->accessibleName().isEmpty(),
					"Entity Inspector filter and inline add controls expose accessible names");

				// Inline quick-add key: add targetname = entry_spawn.
				addKey->setEditText(QStringLiteral("targetname"));
				addValue->setEditText(QStringLiteral("entry_spawn"));
				addButton->click();
				app.processEvents();
				bool foundTargetname = false;
				for (const LevelMapEntity& ent : shell.levelDocument().entities) {
					if (ent.id == pointEntityId) {
						for (const LevelMapProperty& p : ent.properties) {
							if (p.key == QStringLiteral("targetname") && p.value == QStringLiteral("entry_spawn")) {
								foundTargetname = true;
							}
						}
					}
				}
				ok &= expect(foundTargetname, "inline quick-add bar sets new key on selected entity");

				// Live property filter: filter to "targetname" and verify filtering works.
				inspFilter->setText(QStringLiteral("targetname"));
				app.processEvents();
				bool targetnameVisible = false;
				bool originHidden = false;
				for (int i = 0; i < inspTree->topLevelItemCount(); ++i) {
					QTreeWidgetItem* group = inspTree->topLevelItem(i);
					for (int j = 0; j < group->childCount(); ++j) {
						QTreeWidgetItem* row = group->child(j);
						const QString k = row->data(0, Qt::UserRole).toString();
						if (k == QStringLiteral("targetname") && !row->isHidden() && !group->isHidden()) {
							targetnameVisible = true;
						}
						if (k == QStringLiteral("origin") && row->isHidden()) {
							originHidden = true;
						}
					}
				}
				ok &= expect(targetnameVisible && originHidden, "Entity Inspector live filter isolates matching key rows");
				inspFilter->clear();
				app.processEvents();

				// Contextual key help & 1-click Angle compass chip: highlight angle row and click 90 (N).
				QTreeWidgetItem* angleRow = nullptr;
				for (int i = 0; i < inspTree->topLevelItemCount() && !angleRow; ++i) {
					QTreeWidgetItem* group = inspTree->topLevelItem(i);
					for (int j = 0; j < group->childCount(); ++j) {
						if (group->child(j)->data(0, Qt::UserRole).toString() == QStringLiteral("angle")) {
							angleRow = group->child(j);
							break;
						}
					}
				}
				ok &= expect(angleRow != nullptr, "Entity Inspector includes angle row for info_player_start");
				if (angleRow) {
					inspTree->setCurrentItem(angleRow);
					app.processEvents();
					ok &= expect(keyHelp->isVisible(), "highlighting angle row shows contextual key help footer");
					auto* chip90 = shell.findChild<QToolButton*>(QStringLiteral("entityAngleChip-90"));
					ok &= expect(chip90 != nullptr, "angle key help exposes 1-click 90-degree (N) compass chip");
					if (chip90) {
						chip90->click();
						app.processEvents();
						bool angleIs90 = false;
						for (const LevelMapEntity& ent : shell.levelDocument().entities) {
							if (ent.id == pointEntityId) {
								for (const LevelMapProperty& p : ent.properties) {
									if (p.key == QStringLiteral("angle") && p.value == QStringLiteral("90")) {
										angleIs90 = true;
									}
								}
							}
						}
						ok &= expect(angleIs90, "clicking angle compass chip updates entity angle to 90");
						// Re-select angle row after workbench refresh so screenshot captures contextual angle chips.
						for (int i = 0; i < inspTree->topLevelItemCount(); ++i) {
							QTreeWidgetItem* group = inspTree->topLevelItem(i);
							for (int j = 0; j < group->childCount(); ++j) {
								if (group->child(j)->data(0, Qt::UserRole).toString() == QStringLiteral("angle")) {
									inspTree->setCurrentItem(group->child(j));
									break;
								}
							}
						}
						shell.showLevelSidebarTab(QStringLiteral("entities"));
						shell.showLevelSidebarTab(QStringLiteral("inspector"));
						if (!captureDir.isEmpty()) {
							if (auto* inspPage = shell.findChild<QWidget*>(QStringLiteral("levelSidebarPage-inspector"))) {
								if (auto* scroll = inspPage->findChild<QScrollArea*>(QStringLiteral("sidebarPageScroll"))) {
									app.processEvents();
									scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
								}
							}
						}
						app.processEvents();
						captureWidget(&shell, QStringLiteral("levels-entity-palette-and-inspector.png"));
					}
				}
			}

			// Verify 200% High-Contrast Dark + RTL + expanded labels keep modernised controls intact with positive geometry.
			ExpandedLabels rtlTranslator;
			app.installTranslator(&rtlTranslator);
			applyStudioTheme(app, studioThemeTokens(StudioTheme::HighContrastDark, UiDensity::Standard, 200));
			shell.setLayoutDirection(Qt::RightToLeft);
			app.processEvents();
			if (inspHeader && addBar) {
				ok &= expect(inspHeader->isVisible() && inspHeader->height() > 16 && addBar->isVisible() && addBar->height() > 16,
					"Entity Inspector header and quick-add bar remain visible at 200% High-Contrast Dark + RTL");
			}
			shell.setLayoutDirection(Qt::LeftToRight);
			app.removeTranslator(&rtlTranslator);
			applyStudioTheme(app, studioThemeTokens(StudioTheme::Dark, UiDensity::Standard, 100));
			app.processEvents();
		}

		// Save the modified Quake map so switching to a new Hexen map does not open an unsaved-edits prompt.
		ok &= expect(shell.saveLevelDocument(temp.filePath(QStringLiteral("ad_test.map")), true, &error),
			"ApplicationShell saves Quake + AD document", error);

		// Switch to Hexen map and verify Doom/Hexen pack activates cleanly in the palette, Outliner, and Inspector.
		LevelMapCreateRequest hexenReq;
		hexenReq.game = QStringLiteral("hexen");
		hexenReq.name = QStringLiteral("hexen_test");
		hexenReq.mapName = QStringLiteral("MAP01");
		hexenReq.starterRoom = true;
		ok &= expect(shell.createLevelDocument(hexenReq, &error), "ApplicationShell creates Hexen document", error);
		app.processEvents();
		if (badge) {
			ok &= expect(badge->text().contains(QStringLiteral("Hexen")), "document bar badge switches to Hexen", badge->text());
		}
		ok &= expect(paletteContains(QStringLiteral("Ettin")) && paletteContains(QStringLiteral("Korax")),
			"shell palette switches to Hexen DoomEd things");
		if (objectsView && objectsView->model()) {
			bool resolvedThingRow = false;
			for (int row = 0; row < objectsView->model()->rowCount(); ++row) {
				const QString label = objectsView->model()->data(objectsView->model()->index(row, 0), Qt::DisplayRole).toString();
				if (label.contains(QStringLiteral("Thing ")) && label.contains(QStringLiteral("Player 1 start"), Qt::CaseInsensitive)) {
					resolvedThingRow = true;
					break;
				}
			}
			ok &= expect(resolvedThingRow, "Outliner resolves Hexen Doom Thing names (Player 1 start)");
		}
		// Select Hexen Thing 0 and test 1-click Doom Thing Angle compass chip!
		if (!shell.levelDocument().doomThings.isEmpty() && objectsView) {
			const int thingId = shell.levelDocument().doomThings.first().id;
			const int thingRow = objectsView->rowForSelector(QStringLiteral("thing:%1").arg(thingId));
			ok &= expect(thingRow >= 0, "Outliner lists Hexen thing row");
			if (thingRow >= 0) {
				tests::setObjectCurrentRow(objectsView, thingRow);
			}
			app.processEvents();
			auto* inspTree = shell.findChild<QTreeWidget*>(QStringLiteral("entityInspector"));
			QTreeWidgetItem* doomAngleRow = nullptr;
			if (inspTree) {
				for (int i = 0; i < inspTree->topLevelItemCount() && !doomAngleRow; ++i) {
					QTreeWidgetItem* group = inspTree->topLevelItem(i);
					for (int j = 0; j < group->childCount(); ++j) {
						if (group->child(j)->text(0).compare(QStringLiteral("Angle"), Qt::CaseInsensitive) == 0) {
							doomAngleRow = group->child(j);
							break;
						}
					}
				}
			}
			if (doomAngleRow && inspTree) {
				inspTree->setCurrentItem(doomAngleRow);
				app.processEvents();
				auto* chip180 = shell.findChild<QToolButton*>(QStringLiteral("entityAngleChip-180"));
				ok &= expect(chip180 != nullptr, "Hexen thing Angle row shows 1-click 180-degree (W) compass chip");
				if (chip180) {
					chip180->click();
					app.processEvents();
					bool angleUpdated = false;
					for (const LevelMapDoomThing& t : shell.levelDocument().doomThings) {
						if (t.id == thingId && t.angle == 180) {
							angleUpdated = true;
						}
					}
					ok &= expect(angleUpdated, "clicking Hexen angle compass chip updates thing angle to 180");
					for (int i = 0; i < inspTree->topLevelItemCount(); ++i) {
						QTreeWidgetItem* group = inspTree->topLevelItem(i);
						for (int j = 0; j < group->childCount(); ++j) {
							if (group->child(j)->text(0).compare(QStringLiteral("Angle"), Qt::CaseInsensitive) == 0) {
								inspTree->setCurrentItem(group->child(j));
								break;
							}
						}
					}
					shell.showLevelSidebarTab(QStringLiteral("outliner"));
					shell.showLevelSidebarTab(QStringLiteral("inspector"));
					if (!captureDir.isEmpty()) {
						if (auto* inspPage = shell.findChild<QWidget*>(QStringLiteral("levelSidebarPage-inspector"))) {
							if (auto* scroll = inspPage->findChild<QScrollArea*>(QStringLiteral("sidebarPageScroll"))) {
								app.processEvents();
								scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
							}
						}
					}
					app.processEvents();
					captureWidget(&shell, QStringLiteral("levels-doom-outliner-and-inspector.png"));
				}
			}
		}

		// Switch to Quake II + Muff Mode and verify Entity Inspector exposes Choices / Boolean key metadata cleanly.
		ok &= expect(shell.saveLevelDocument(temp.filePath(QStringLiteral("hexen_test.wad")), true, &error),
			"ApplicationShell saves Hexen document", error);
		LevelMapCreateRequest muffReq;
		muffReq.game = QStringLiteral("quake2");
		muffReq.modPacks = {QStringLiteral("mod-q2-rerelease"), QStringLiteral("mod-q2-muffmode")};
		muffReq.name = QStringLiteral("muff_arena");
		muffReq.starterRoom = true;
		ok &= expect(shell.createLevelDocument(muffReq, &error), "ApplicationShell creates Quake II + Muff Mode document", error);
		app.processEvents();
		if (badge) {
			ok &= expect(badge->text().contains(QStringLiteral("Quake II")) && badge->text().contains(QStringLiteral("Muff Mode")),
				"document bar badge reflects Quake II + Muff Mode", badge->text());
		}
		ok &= expect(paletteContains(QStringLiteral("info_player_arena")) && paletteContains(QStringLiteral("info_eyecam")),
			"shell palette exposes Muff Mode entities (info_player_arena, info_eyecam)");
	}

	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
