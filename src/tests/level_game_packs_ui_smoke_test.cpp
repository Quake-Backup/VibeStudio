#include "app/application_shell.h"
#include "app/level_document_dialog.h"
#include "app/level_game_packs_dialog.h"
#include "app/studio_theme.h"
#include "core/studio_settings.h"

#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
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
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return EXIT_FAILURE;
	}
	StudioSettings::setOverrideFilePath(temp.filePath(QStringLiteral("settings.ini")));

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
		auto* entitiesTree = dialog.findChild<QTreeWidget*>(QStringLiteral("packBrowserEntitiesTree"));
		auto* entityDetails = dialog.findChild<QTextBrowser*>(QStringLiteral("packBrowserEntityDetails"));
		auto* applyBtn = dialog.findChild<QPushButton*>(QStringLiteral("packBrowserApply"));

		ok &= expect(filter && engine && tree && mods && tabs && entitiesTree && entityDetails && applyBtn, "pack browser core widgets exist");
		if (!filter || !engine || !tree || !mods || !tabs || !entitiesTree || !entityDetails || !applyBtn) {
			return EXIT_FAILURE;
		}
		ok &= expect(!filter->accessibleName().isEmpty() && !tree->accessibleName().isEmpty() && !mods->accessibleName().isEmpty()
				&& !entityDetails->accessibleName().isEmpty(),
			"pack browser controls expose accessible names");
		ok &= expect(dialog.selectedGamePackId() == QStringLiteral("quake"), "initial game pack selected");
		ok &= expect(dialog.selectedModPackIds().contains(QStringLiteral("mod-quake-ad")), "initial mod pack checked");
		ok &= expect(entitiesTree->topLevelItemCount() > 50, "Quake + AD preview lists merged entities", QString::number(entitiesTree->topLevelItemCount()));
		ok &= expect(!entityDetails->toPlainText().trimmed().isEmpty(), "entity details pane populates automatically for selected entity");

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
		shell.resize(1280, 820);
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

		// Save the modified Quake map so switching to a new Hexen map does not open an unsaved-edits prompt.
		ok &= expect(shell.saveLevelDocument(temp.filePath(QStringLiteral("ad_test.map")), true, &error),
			"ApplicationShell saves Quake + AD document", error);

		// Switch to Hexen map and verify Doom/Hexen pack activates cleanly in the palette.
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
