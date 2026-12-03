#include "app/level_visibility_tree.h"

#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "core/level_scene.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMetaObject>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr int kRowTypeRole = Qt::UserRole;
constexpr int kRowIdRole = Qt::UserRole + 1;
constexpr int kRowSearchRole = Qt::UserRole + 2;

enum RowType {
	RowCategory = 0,
	RowSceneNode = 1,
	RowFilterKind = 2,
	RowFilterClass = 3,
	RowFilterTag = 4,
};

bool filterTreeRecursive(QTreeWidgetItem* item, const QString& needle)
{
	if (!item) {
		return false;
	}
	bool childMatched = false;
	for (int i = 0; i < item->childCount(); ++i) {
		if (filterTreeRecursive(item->child(i), needle)) {
			childMatched = true;
		}
	}
	const bool selfMatched = needle.isEmpty() || item->data(0, kRowSearchRole).toString().contains(needle, Qt::CaseInsensitive);
	const bool visible = selfMatched || childMatched;
	item->setHidden(!visible);
	if (!needle.isEmpty() && childMatched) {
		item->setExpanded(true);
	}
	return visible;
}

} // namespace

LevelVisibilityTree::LevelVisibilityTree(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("levelVisibilityTreePanel"));
	setAccessibleName(tr("Visibility and filters tree"));

	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(6);

	m_summary = new QLabel(tr("Open a map to inspect visibility across layers, groups, filters, and regions."));
	m_summary->setObjectName(QStringLiteral("levelVisibilitySummary"));
	m_summary->setProperty("sidebarHint", true);
	m_summary->setWordWrap(true);
	m_summary->setTextFormat(Qt::PlainText);
	m_summary->setAccessibleName(tr("Hidden object summary and precedence"));
	layout->addWidget(m_summary);

	auto* quickRowWidget = new QWidget;
	auto* quickRow = new WrapFlowLayout(quickRowWidget, 4, 4);
	quickRow->setContentsMargins(0, 0, 0, 0);
	const auto makeResetBtn = [&](const QString& objName, const QString& text, const QString& tip) {
		auto* btn = new QToolButton;
		btn->setObjectName(objName);
		btn->setText(text);
		btn->setToolTip(tip);
		btn->setAccessibleName(text);
		btn->setAccessibleDescription(tip);
		btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
		btn->setAutoRaise(true);
		btn->setFocusPolicy(Qt::TabFocus);
		quickRow->addWidget(btn);
		return btn;
	};
	m_showAllHidden = makeResetBtn(QStringLiteral("levelVisibilityShowManual"), tr("Show Hidden"),
		tr("Unhide every object hidden manually with Hide or Isolate."));
	m_resetFilters = makeResetBtn(QStringLiteral("levelVisibilityResetFilters"), tr("Show All Kinds"),
		tr("Re-enable every switched-off kind, class, and tag filter."));
	m_clearRegion = makeResetBtn(QStringLiteral("levelVisibilityClearRegion"), tr("Clear Region"),
		tr("Clear the active region box so the whole map is shown again."));
	layout->addWidget(quickRowWidget);

	connect(m_showAllHidden, &QToolButton::clicked, this, &LevelVisibilityTree::showAllHiddenRequested);
	connect(m_resetFilters, &QToolButton::clicked, this, &LevelVisibilityTree::resetFiltersRequested);
	connect(m_clearRegion, &QToolButton::clicked, this, &LevelVisibilityTree::clearRegionRequested);

	m_search = new QLineEdit;
	m_search->setObjectName(QStringLiteral("levelVisibilitySearch"));
	m_search->setPlaceholderText(tr("Filter layers, groups, kinds, classes, tags…"));
	m_search->setClearButtonEnabled(true);
	m_search->setMinimumWidth(0);
	m_search->setAccessibleName(tr("Filter visibility tree"));
	m_search->setAccessibleDescription(tr("Type part of a layer, group, filter kind, entity class, or tag name."));
	connect(m_search, &QLineEdit::textChanged, this, [this]() { applySearchFilter(); });
	layout->addWidget(m_search);

	m_tree = new QTreeWidget;
	m_tree->setObjectName(QStringLiteral("levelVisibilityTree"));
	m_tree->setAccessibleName(tr("Unified visibility and filters tree"));
	m_tree->setAccessibleDescription(
		tr("Toggle visibility in column 1, lock layers or groups in column 3, and press Enter on a layer, group, or entity class to select its objects."));
	m_tree->setColumnCount(3);
	m_tree->setHeaderLabels({tr("Item"), tr("Count"), tr("Lock / State")});
	m_tree->setRootIsDecorated(true);
	m_tree->setUniformRowHeights(true);
	m_tree->setIndentation(14);
	m_tree->setMinimumHeight(210);
	m_tree->setMaximumHeight(360);
	m_tree->header()->setStretchLastSection(false);
	m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	connect(m_tree, &QTreeWidget::itemChanged, this, &LevelVisibilityTree::handleItemChanged);
	connect(m_tree, &QTreeWidget::itemActivated, this, &LevelVisibilityTree::handleItemActivated);
	connect(m_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) {
		if (!m_populating && item && !item->data(0, kRowIdRole).toString().isEmpty()) {
			m_collapsedKeys.insert(item->data(0, kRowIdRole).toString());
		}
	});
	connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
		if (!m_populating && item && !item->data(0, kRowIdRole).toString().isEmpty()) {
			m_collapsedKeys.remove(item->data(0, kRowIdRole).toString());
		}
	});
	layout->addWidget(m_tree, 1);

	m_showAllHidden->setEnabled(false);
	m_resetFilters->setEnabled(false);
	m_clearRegion->setEnabled(false);
}

void LevelVisibilityTree::focusSearch()
{
	if (m_search) {
		m_search->setFocus(Qt::ShortcutFocusReason);
		m_search->selectAll();
	}
}

void LevelVisibilityTree::setData(const LevelVisibilityTreeData& data)
{
	m_populating = true;
	const QSignalBlocker blocker(m_tree);
	int savedRowType = -1;
	QString savedRowId;
	if (const QTreeWidgetItem* cur = m_tree->currentItem()) {
		savedRowType = cur->data(0, kRowTypeRole).toInt();
		savedRowId = cur->data(0, kRowIdRole).toString();
	}
	const int savedScroll = m_tree->verticalScrollBar() ? m_tree->verticalScrollBar()->value() : 0;
	m_tree->clear();

	const bool hasMap = data.document && data.document->format != LevelMapFormat::Unknown;
	if (!hasMap) {
		m_summary->setText(tr("Open a map to inspect visibility across layers, groups, filters, and regions."));
		m_showAllHidden->setEnabled(false);
		m_resetFilters->setEnabled(false);
		m_clearRegion->setEnabled(false);
		m_populating = false;
		return;
	}

	m_summary->setText(data.breakdown.summaryText());
	m_showAllHidden->setEnabled(data.breakdown.manualHidden > 0);
	m_resetFilters->setEnabled(!data.filtersOff.isEmpty());
	m_clearRegion->setEnabled(data.regionActive);

	const LevelMapDocument& doc = *data.document;
	const auto makeCategory = [&](const QString& key, const QString& title, int count, const QIcon& icon) {
		auto* cat = new QTreeWidgetItem(m_tree);
		cat->setText(0, title);
		cat->setIcon(0, icon);
		cat->setText(1, QString::number(count));
		cat->setTextAlignment(1, Qt::AlignTrailing | Qt::AlignVCenter);
		cat->setData(0, kRowTypeRole, RowCategory);
		cat->setData(0, kRowIdRole, key);
		cat->setData(0, kRowSearchRole, title);
		cat->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
		cat->setExpanded(!m_collapsedKeys.contains(key));
		return cat;
	};

	// 1. Layers & Groups
	{
		const int totalObjects = static_cast<int>(levelSceneObjectCount(doc));
		QTreeWidgetItem* sceneCat = makeCategory(QStringLiteral("cat:scene"), tr("Layers & Groups"), totalObjects,
			studioIcon(QStringLiteral("tree")));

		// Implicit Default layer
		auto* defItem = new QTreeWidgetItem(sceneCat);
		const int defCount = static_cast<int>(levelSceneMembers(doc, QString(), false).size());
		defItem->setText(0, tr("Default Layer"));
		defItem->setIcon(0, studioIcon(QStringLiteral("layers")));
		defItem->setText(1, QString::number(defCount));
		defItem->setTextAlignment(1, Qt::AlignTrailing | Qt::AlignVCenter);
		defItem->setText(2, tr("Base"));
		defItem->setData(0, kRowTypeRole, RowSceneNode);
		defItem->setData(0, kRowIdRole, QString());
		defItem->setData(0, kRowSearchRole, tr("Default Layer"));
		defItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);

		QHash<QString, QTreeWidgetItem*> nodeItems;
		// Layers first, then groups, preserving hierarchy.
		QVector<const LevelSceneNode*> ordered;
		ordered.reserve(doc.scene.nodes.size());
		for (const LevelSceneNode& node : doc.scene.nodes) {
			if (node.kind == LevelSceneNodeKind::Layer) {
				ordered.push_back(&node);
			}
		}
		for (const LevelSceneNode& node : doc.scene.nodes) {
			if (node.kind == LevelSceneNodeKind::Group) {
				ordered.push_back(&node);
			}
		}
		for (const LevelSceneNode* node : ordered) {
			QTreeWidgetItem* parent = node->parentId.isEmpty() ? sceneCat : nodeItems.value(node->parentId, sceneCat);
			auto* row = new QTreeWidgetItem(parent);
			const bool isLayer = node->kind == LevelSceneNodeKind::Layer;
			const bool linked = !node->linkId.isEmpty();
			const QString label = linked ? tr("%1 [Linked]").arg(node->name) : node->name;
			const int count = static_cast<int>(levelSceneMembers(doc, node->id, true).size());
			QStringList stateParts;
			if (!node->visible) {
				stateParts << tr("Hidden");
			}
			if (node->locked) {
				stateParts << tr("Locked");
			}
			if (isLayer && levelSceneOmittedFromExport(*node)) {
				stateParts << tr("Omitted");
			}
			if (node->linkOutOfSync) {
				stateParts << tr("Out of sync");
			}
			row->setText(0, label);
			row->setIcon(0, studioIcon(isLayer ? QStringLiteral("layers") : QStringLiteral("cube")));
			row->setCheckState(0, node->visible ? Qt::Checked : Qt::Unchecked);
			row->setText(1, QString::number(count));
			row->setTextAlignment(1, Qt::AlignTrailing | Qt::AlignVCenter);
			row->setText(2, stateParts.isEmpty() ? tr("Unlocked") : stateParts.join(QStringLiteral(", ")));
			row->setCheckState(2, node->locked ? Qt::Checked : Qt::Unchecked);
			row->setData(0, kRowTypeRole, RowSceneNode);
			row->setData(0, kRowIdRole, node->id);
			row->setData(0, kRowSearchRole, label + QLatin1Char(' ') + stateParts.join(QLatin1Char(' ')));
			row->setData(0, Qt::AccessibleTextRole, tr("%1, %n object(s), %2", nullptr, count)
				.arg(label, stateParts.isEmpty() ? tr("visible and unlocked") : stateParts.join(QStringLiteral(", "))));
			row->setToolTip(0, tr("Tick column 1 to show or hide. Tick column 3 to lock. Press Enter to select members."));
			row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
			row->setExpanded(!m_collapsedKeys.contains(node->id));
			nodeItems.insert(node->id, row);
		}
	}

	// 2. Object & Tool Kinds
	if (!data.kinds.isEmpty()) {
		QTreeWidgetItem* kindCat = makeCategory(QStringLiteral("cat:kinds"), tr("Object & Tool Kinds"),
			static_cast<int>(data.kinds.size()), studioIcon(QStringLiteral("filter")));
		for (const LevelViewFilter& filter : data.kinds) {
			const bool shown = !data.filtersOff.contains(filter.id);
			const int count = data.kindCounts.value(filter.id, 0);
			auto* row = new QTreeWidgetItem(kindCat);
			row->setText(0, filter.title);
			row->setCheckState(0, shown ? Qt::Checked : Qt::Unchecked);
			row->setText(1, QString::number(count));
			row->setTextAlignment(1, Qt::AlignTrailing | Qt::AlignVCenter);
			row->setText(2, shown ? tr("Shown") : tr("Filtered"));
			row->setData(0, kRowTypeRole, RowFilterKind);
			row->setData(0, kRowIdRole, filter.id);
			row->setData(0, kRowSearchRole, filter.title + QLatin1Char(' ') + filter.id);
			row->setToolTip(0, filter.description);
			row->setData(0, Qt::AccessibleTextRole, tr("%1, %n object(s), %2", nullptr, count)
				.arg(filter.title, shown ? tr("shown") : tr("filtered out")));
			row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
		}
	}

	// 3. Entity Classes
	if (!data.classes.isEmpty()) {
		QTreeWidgetItem* classCat = makeCategory(QStringLiteral("cat:classes"), tr("Entity Classes"),
			static_cast<int>(data.classes.size()), studioIcon(QStringLiteral("entity")));
		for (const LevelFilterClass& cls : data.classes) {
			const QString filterId = levelFilterClassId(cls.className);
			if (filterId.isEmpty()) {
				continue;
			}
			const bool shown = !data.filtersOff.contains(filterId);
			auto* row = new QTreeWidgetItem(classCat);
			row->setText(0, cls.className);
			row->setCheckState(0, shown ? Qt::Checked : Qt::Unchecked);
			row->setText(1, QString::number(cls.count));
			row->setTextAlignment(1, Qt::AlignTrailing | Qt::AlignVCenter);
			row->setText(2, shown ? tr("Shown") : tr("Filtered"));
			row->setData(0, kRowTypeRole, RowFilterClass);
			row->setData(0, kRowIdRole, filterId);
			row->setData(0, kRowSearchRole, cls.className);
			row->setToolTip(0, tr("Tick to show or hide %1 entities. Press Enter to find them in the Outliner.").arg(cls.className));
			row->setData(0, Qt::AccessibleTextRole, tr("%1, %n entit(y)(ies), %2", nullptr, cls.count)
				.arg(cls.className, shown ? tr("shown") : tr("filtered out")));
			row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
		}
	}

	// 4. Filter Tags
	if (!data.tags.isEmpty()) {
		QTreeWidgetItem* tagCat = makeCategory(QStringLiteral("cat:tags"), tr("Filter Tags"),
			static_cast<int>(data.tags.size()), studioIcon(QStringLiteral("filter")));
		for (const LevelFilterTag& tag : data.tags) {
			const bool shown = !data.filtersOff.contains(tag.id);
			const int count = data.tagCounts.value(tag.id, 0);
			auto* row = new QTreeWidgetItem(tagCat);
			row->setText(0, tag.name);
			row->setCheckState(0, shown ? Qt::Checked : Qt::Unchecked);
			row->setText(1, QString::number(count));
			row->setTextAlignment(1, Qt::AlignTrailing | Qt::AlignVCenter);
			row->setText(2, shown ? tr("Shown") : tr("Filtered"));
			row->setData(0, kRowTypeRole, RowFilterTag);
			row->setData(0, kRowIdRole, tag.id);
			row->setData(0, kRowSearchRole, tag.name + QLatin1Char(' ') + tag.id);
			row->setToolTip(0, levelFilterTagDescription(tag));
			row->setData(0, Qt::AccessibleTextRole, tr("%1, %n object(s), %2", nullptr, count)
				.arg(tag.name, shown ? tr("shown") : tr("filtered out")));
			row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
		}
	}

	m_populating = false;
	applySearchFilter();
	if (savedRowType >= 0) {
		for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
			if ((*it)->data(0, kRowTypeRole).toInt() == savedRowType
				&& (*it)->data(0, kRowIdRole).toString() == savedRowId) {
				m_tree->setCurrentItem(*it);
				break;
			}
		}
	}
	if (m_tree->verticalScrollBar()) {
		m_tree->verticalScrollBar()->setValue(savedScroll);
	}
}

void LevelVisibilityTree::applySearchFilter()
{
	if (!m_tree || !m_search) {
		return;
	}
	const QString needle = m_search->text().trimmed();
	for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
		filterTreeRecursive(m_tree->topLevelItem(i), needle);
	}
}

void LevelVisibilityTree::handleItemChanged(QTreeWidgetItem* item, int column)
{
	if (m_populating || !item) {
		return;
	}
	const int rowType = item->data(0, kRowTypeRole).toInt();
	const QString id = item->data(0, kRowIdRole).toString();
	// Defer signal emission until QTreeWidgetItem::setData unwinds, because
	// listeners rebuild and clear the tree synchronously.
	if (rowType == RowSceneNode && !id.isEmpty()) {
		if (column == 0) {
			const bool visible = item->checkState(0) == Qt::Checked;
			QMetaObject::invokeMethod(this, [this, id, visible]() { Q_EMIT sceneVisibilityToggled(id, visible); }, Qt::QueuedConnection);
		} else if (column == 2) {
			const bool locked = item->checkState(2) == Qt::Checked;
			QMetaObject::invokeMethod(this, [this, id, locked]() { Q_EMIT sceneLockToggled(id, locked); }, Qt::QueuedConnection);
		}
	} else if ((rowType == RowFilterKind || rowType == RowFilterClass || rowType == RowFilterTag) && column == 0 && !id.isEmpty()) {
		const bool shown = item->checkState(0) == Qt::Checked;
		QMetaObject::invokeMethod(this, [this, id, shown]() { Q_EMIT filterToggled(id, shown); }, Qt::QueuedConnection);
	}
}

void LevelVisibilityTree::handleItemActivated(QTreeWidgetItem* item, int /*column*/)
{
	if (!item) {
		return;
	}
	const int rowType = item->data(0, kRowTypeRole).toInt();
	const QString id = item->data(0, kRowIdRole).toString();
	if (rowType == RowSceneNode) {
		QMetaObject::invokeMethod(this, [this, id]() { Q_EMIT sceneNodeActivated(id); }, Qt::QueuedConnection);
	} else if (rowType == RowFilterClass) {
		QString className;
		if (levelFilterClassForId(id, &className) && !className.isEmpty()) {
			QMetaObject::invokeMethod(this, [this, className]() { Q_EMIT entityClassActivated(className); }, Qt::QueuedConnection);
		}
	}
}

} // namespace slopstudio
