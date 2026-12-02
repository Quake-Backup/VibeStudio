#pragma once

#include "core/level_game_packs.h"

#include <QDialog>
#include <QString>
#include <QStringList>
#include <QVector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;

namespace slopstudio {

// Two-pane browser and composer for built-in and custom idTech 1-4 level game
// packs and compatible mod packs. Shows live resolved entities/things,
// specials/flags, smart tags, compiler defaults, and supports importing custom
// `.sloppack.json` / TrenchBroom `GameConfig.cfg` packs and exporting JSON,
// FGD, or DEF catalogues.
class LevelGamePacksDialog final : public QDialog {
	Q_OBJECT
public:
	explicit LevelGamePacksDialog(const QString& activeGamePackId, const QStringList& activeModPackIds,
		const QVector<LevelGamePack>& customGamePacks = {}, const QVector<LevelModPack>& customModPacks = {}, bool allowModSync = true,
		QWidget* parent = nullptr);

	[[nodiscard]] QString selectedGamePackId() const;
	[[nodiscard]] QStringList selectedModPackIds() const;
	[[nodiscard]] bool resetToAutoRequested() const { return m_resetToAuto; }
	[[nodiscard]] bool syncMapModsRequested() const;
	[[nodiscard]] const QVector<LevelGamePack>& customGamePacks() const { return m_customGames; }
	[[nodiscard]] const QVector<LevelModPack>& customModPacks() const { return m_customMods; }
	[[nodiscard]] LevelResolvedPack resolvedPack() const { return m_resolved; }

private:
	void rebuildGameTree();
	void selectGamePack(const QString& gamePackId);
	void rebuildModList(const QString& gamePackId, const QStringList& checkedModIds);
	void refreshCompositionPreview();
	void rebuildEntitiesKindFilter();
	void refreshEntitiesTab();
	void refreshSelectedEntityDetails();
	void showEntitiesContextMenu(const QPoint& pos);
	void refreshSpecialsAndFlagsTab();
	void refreshTagsTab();
	void importCustomPack();
	void exportCurrentPack(const QString& format);
	[[nodiscard]] QStringList checkedModIds() const;

	QVector<LevelGamePack> m_customGames;
	QVector<LevelModPack> m_customMods;
	QString m_selectedGameId;
	QStringList m_initialModIds;
	LevelResolvedPack m_resolved;
	bool m_resetToAuto = false;
	bool m_updatingMods = false;

	QLineEdit* m_filter = nullptr;
	QComboBox* m_engineFilter = nullptr;
	QLabel* m_catalogCount = nullptr;
	QTreeWidget* m_gameTree = nullptr;

	QLabel* m_headerTitle = nullptr;
	QLabel* m_headerMeta = nullptr;
	QLabel* m_headerDescription = nullptr;
	QLabel* m_modsHeader = nullptr;
	QListWidget* m_modList = nullptr;

	QTabWidget* m_previewTabs = nullptr;
	QTextBrowser* m_overviewView = nullptr;
	QLineEdit* m_entitiesFilter = nullptr;
	QComboBox* m_entitiesKindFilter = nullptr;
	QLabel* m_entitiesCount = nullptr;
	QTreeWidget* m_entitiesTree = nullptr;
	QTextBrowser* m_entityDetails = nullptr;
	QTreeWidget* m_specialsTree = nullptr;
	QTreeWidget* m_tagsTree = nullptr;

	QCheckBox* m_syncModsCheck = nullptr;
	QPushButton* m_applyButton = nullptr;
	QPushButton* m_exportButton = nullptr;
};

} // namespace slopstudio
