#pragma once

// Unified Visibility & Filters Tree for the Levels View tab: brings together
// Layers & Groups (visible + lock toggles), Object & Tool Kinds, Entity
// Classes, and Filter Tags in one searchable tree, headed by a live Why-Hidden
// precedence summary (Region -> Layers/Groups -> Filters -> Manual Hide) and
// one-click reset actions.

#include "core/level_filter_tags.h"
#include "core/level_map.h"
#include "core/level_view_filters.h"
#include "core/level_viewport_overlays.h"

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace slopstudio {

struct LevelVisibilityTreeData {
	const LevelMapDocument* document = nullptr;
	QStringList filtersOff;
	QVector<LevelViewFilter> kinds;
	QHash<QString, int> kindCounts;
	QVector<LevelFilterClass> classes;
	QVector<LevelFilterTag> tags;
	QHash<QString, int> tagCounts;
	LevelVisibilityBreakdown breakdown;
	bool regionActive = false;
};

class LevelVisibilityTree final : public QWidget {
	Q_OBJECT

public:
	explicit LevelVisibilityTree(QWidget* parent = nullptr);

	void setData(const LevelVisibilityTreeData& data);
	void focusSearch();
	[[nodiscard]] QTreeWidget* treeWidget() const { return m_tree; }
	[[nodiscard]] QLineEdit* searchField() const { return m_search; }
	[[nodiscard]] QLabel* summaryLabel() const { return m_summary; }

Q_SIGNALS:
	void sceneVisibilityToggled(const QString& nodeId, bool visible);
	void sceneLockToggled(const QString& nodeId, bool locked);
	void sceneNodeActivated(const QString& nodeId);
	void filterToggled(const QString& filterId, bool shown);
	void entityClassActivated(const QString& className);
	void showAllHiddenRequested();
	void resetFiltersRequested();
	void clearRegionRequested();

private:
	void applySearchFilter();
	void handleItemChanged(QTreeWidgetItem* item, int column);
	void handleItemActivated(QTreeWidgetItem* item, int column);

	QLabel* m_summary = nullptr;
	QToolButton* m_showAllHidden = nullptr;
	QToolButton* m_resetFilters = nullptr;
	QToolButton* m_clearRegion = nullptr;
	QLineEdit* m_search = nullptr;
	QTreeWidget* m_tree = nullptr;
	bool m_populating = false;
	QSet<QString> m_collapsedKeys;
};

} // namespace slopstudio
