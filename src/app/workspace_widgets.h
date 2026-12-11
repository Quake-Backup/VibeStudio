#pragma once

// Purposeful graphical widgets and delegates for the Workspace dashboard:
// - WorkspaceHealthBanner: visual project readiness ring + semantic status pill
//   + inline quick-fix action when a project is open, or a compact quick-start
//   strip when no project is open.
// - WorkspaceProblemDelegate: scannable health/problem rows with semantic icon,
//   bold title, muted detail, and trailing clickable action pill.
// - WorkspaceRowDelegate: crisp two-line eliding rows (bold title + status
//   pills on line 1, middle-elided path + quiet metadata on line 2) with
//   deterministic font-metrics height that never clips wrapped lines.

#include "core/operation_state.h"

#include <QFrame>
#include <QString>
#include <QStringList>
#include <QStyledItemDelegate>

class QHBoxLayout;
class QLabel;
class QPushButton;
class QWidget;

namespace slopstudio {

class ElidedLabel;

namespace WorkspaceItemRole {
constexpr int Title = Qt::UserRole + 50;
constexpr int Detail = Qt::UserRole + 51;
constexpr int TrailingMeta = Qt::UserRole + 52;
constexpr int BadgeText = Qt::UserRole + 53;
constexpr int BadgeState = Qt::UserRole + 54;
constexpr int SecondaryBadgeText = Qt::UserRole + 55;
constexpr int SecondaryBadgeState = Qt::UserRole + 56;
constexpr int ActionLabel = Qt::UserRole + 57;
constexpr int MiddleElideDetail = Qt::UserRole + 58;
} // namespace WorkspaceItemRole

class WorkspaceReadinessRing final : public QWidget {
public:
	explicit WorkspaceReadinessRing(QWidget* parent = nullptr);

	void setCounts(int ready, int total, OperationState state);
	void setEmptyMode(bool empty);
	void setReducedMotion(bool reduced);

	[[nodiscard]] QSize sizeHint() const override;
	[[nodiscard]] QSize minimumSizeHint() const override;

protected:
	void paintEvent(QPaintEvent* event) override;
	void changeEvent(QEvent* event) override;

private:
	[[nodiscard]] int sideLength() const;

	int m_ready = 0;
	int m_total = 0;
	OperationState m_state = OperationState::Idle;
	bool m_empty = true;
	bool m_reducedMotion = false;
};

class WorkspaceHealthBanner final : public QFrame {
	Q_OBJECT

public:
	explicit WorkspaceHealthBanner(QWidget* parent = nullptr);

	void setEmptyProjectState();
	void setProjectHealthState(OperationState state, const QString& stateText, const QString& title, const QString& detail,
		int readyCount, int totalCount, const QString& quickActionLabel = QString(), const QString& quickActionIcon = QString(),
		const QString& quickActionToolTip = QString());
	void setReducedMotion(bool reduced);

	[[nodiscard]] QPushButton* quickActionButton() const { return m_quickAction; }

Q_SIGNALS:
	void quickActionTriggered();
	void newWorkspaceRequested();
	void openWorkspaceRequested();
	void openPackageRequested();
	void openMapRequested();

protected:
	void paintEvent(QPaintEvent* event) override;
	void changeEvent(QEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;

private:
	void refreshMargins();
	void refreshStateChipStyle();
	void updateActionPlacement();

	WorkspaceReadinessRing* m_ring = nullptr;
	QHBoxLayout* m_topRow = nullptr;
	QLabel* m_stateBadge = nullptr;
	ElidedLabel* m_title = nullptr;
	ElidedLabel* m_detail = nullptr;
	QPushButton* m_quickAction = nullptr;
	QWidget* m_emptyActions = nullptr;
	QPushButton* m_newWorkspaceBtn = nullptr;
	QPushButton* m_openWorkspaceBtn = nullptr;
	QPushButton* m_openPackageBtn = nullptr;
	QPushButton* m_openMapBtn = nullptr;
	OperationState m_state = OperationState::Idle;
	bool m_empty = true;
	bool m_emptyActionsStacked = false;
};

class WorkspaceProblemDelegate final : public QStyledItemDelegate {
public:
	explicit WorkspaceProblemDelegate(QObject* parent = nullptr);

	[[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

class WorkspaceRowDelegate final : public QStyledItemDelegate {
public:
	explicit WorkspaceRowDelegate(QObject* parent = nullptr);

	[[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

} // namespace slopstudio
