#pragma once

// Modern Blender-inspired studio widgets shared across editors and panels:
// - StudioNumberField: scrubbable numeric pill with proportional fill, axis stripe,
//   inline arithmetic expression editing, hover steppers, and QAccessible::SpinBox support.
// - VectorFieldGroup: zero-gap joined axis group for StudioNumberField or QDoubleSpinBox rows.
// - StudioPopover: frameless anchored floating panel that stays open for multi-toggle edits.
// - SegmentedControl: zero-gap exclusive pill bar.
// - ColorSwatchButton: alpha-checkerboard colour swatch button.
// - CollapsibleDrawer: slim 26px toggle bar controlling a bottom panel inside a QSplitter.

#include <QAbstractButton>
#include <QColor>
#include <QFrame>
#include <QPointer>
#include <QString>
#include <QVector>
#include <QWidget>

class QButtonGroup;
class QDoubleSpinBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QSplitter;
class QToolButton;
class QVBoxLayout;

namespace slopstudio {

// Evaluates a simple arithmetic expression ("128/2", "64+16", "32*1.5", "(10+2)/4").
// Returns true and writes `result` when the expression is valid and finite.
[[nodiscard]] bool evaluateStudioMathExpression(const QString& expression, double* result);

// Formats a floating-point number without noisy trailing zeros (e.g. "10" or "10.5"
// instead of "10.000000"), respecting the current locale decimal point.
[[nodiscard]] QString formatCleanNumber(double value, int maxDecimals);

class StudioNumberField final : public QWidget {
	Q_OBJECT

public:
	enum class Axis {
		None = -1,
		X = 0,
		Y = 1,
		Z = 2,
	};

	enum class GroupPosition {
		Standalone,
		First,
		Middle,
		Last,
	};

	explicit StudioNumberField(QWidget* parent = nullptr);

	void setRange(double minimum, double maximum);
	[[nodiscard]] double minimum() const { return m_minimum; }
	[[nodiscard]] double maximum() const { return m_maximum; }

	void setValue(double value);
	[[nodiscard]] double value() const { return m_value; }

	void setSingleStep(double step);
	[[nodiscard]] double singleStep() const { return m_step; }

	void setDecimals(int decimals);
	[[nodiscard]] int decimals() const { return m_decimals; }

	void setLabel(const QString& label);
	[[nodiscard]] QString label() const { return m_label; }

	void setSuffix(const QString& suffix);
	[[nodiscard]] QString suffix() const { return m_suffix; }

	void setAxis(Axis axis);
	[[nodiscard]] Axis axis() const { return m_axis; }

	void setBoundedFill(bool enabled);
	[[nodiscard]] bool boundedFill() const { return m_boundedFill; }

	void setGroupPosition(GroupPosition position);
	[[nodiscard]] GroupPosition groupPosition() const { return m_groupPosition; }

	[[nodiscard]] QString displayText() const;

	[[nodiscard]] QSize sizeHint() const override;
	[[nodiscard]] QSize minimumSizeHint() const override;

Q_SIGNALS:
	void valueChanged(double value);
	void editingFinished();

protected:
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void enterEvent(QEnterEvent* event) override;
	void leaveEvent(QEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void beginInlineEdit(const QString& initialText = QString());
	void commitInlineEdit();
	void cancelInlineEdit();
	void stepBy(int steps, Qt::KeyboardModifiers modifiers);
	void applyValue(double nextValue, bool notify);
	[[nodiscard]] QRect decrementRect() const;
	[[nodiscard]] QRect incrementRect() const;
	[[nodiscard]] double normalizedRatio() const;

	double m_minimum = -1e9;
	double m_maximum = 1e9;
	double m_value = 0.0;
	double m_step = 1.0;
	int m_decimals = 2;
	QString m_label;
	QString m_suffix;
	Axis m_axis = Axis::None;
	bool m_boundedFill = false;
	GroupPosition m_groupPosition = GroupPosition::Standalone;

	bool m_hovered = false;
	bool m_pressing = false;
	bool m_scrubbing = false;
	QPointF m_pressPos;
	double m_pressValue = 0.0;
	QLineEdit* m_editor = nullptr;
};

// Zero-gap joined horizontal or vertical container for StudioNumberFields.
class VectorFieldGroup final : public QWidget {
	Q_OBJECT

public:
	explicit VectorFieldGroup(Qt::Orientation orientation = Qt::Horizontal, QWidget* parent = nullptr);

	void addField(StudioNumberField* field);
	[[nodiscard]] StudioNumberField* field(int index) const;
	[[nodiscard]] int count() const { return static_cast<int>(m_fields.size()); }

private:
	void refreshPositions();

	Qt::Orientation m_orientation = Qt::Horizontal;
	QVector<StudioNumberField*> m_fields;
};

// Styles an existing QDoubleSpinBox with compact precision, axis colour stripe
// ("x", "y", "z"), and optional leading prefix without changing its class or objectName.
void styleAxisSpinBox(QDoubleSpinBox* spin, const QString& axisId, const QString& prefix = QString(), int decimals = 1);

// Places existing spinboxes (e.g. X, Y, Z) into a compact zero-gap horizontal row.
QWidget* createCompactAxisRow(const QVector<QDoubleSpinBox*>& spins, QWidget* parent = nullptr);

// Frameless anchored popover panel that stays open across multi-checkbox edits,
// dismisses on Escape or outside click, and clamps to the available screen geometry.
class StudioPopover final : public QFrame {
	Q_OBJECT

public:
	explicit StudioPopover(QWidget* parent = nullptr);

	[[nodiscard]] QVBoxLayout* contentLayout() const { return m_contentLayout; }
	QLabel* addSectionTitle(const QString& title);

	void attachToButton(QToolButton* anchor);
	void showAnchoredTo(QWidget* anchor);

Q_SIGNALS:
	void aboutToShow();
	void closed();

protected:
	void paintEvent(QPaintEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void hideEvent(QHideEvent* event) override;
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	int m_shadowMargin = 0;
	QVBoxLayout* m_contentLayout = nullptr;
	QPointer<QToolButton> m_anchor;
	qint64 m_lastHideMsecs = 0;
};

// First-class zero-gap exclusive pill bar styled with segment/segmentPosition tokens.
class SegmentedControl final : public QWidget {
	Q_OBJECT

public:
	explicit SegmentedControl(const QString& accessibleName, QWidget* parent = nullptr);

	QToolButton* addOption(int id, const QString& label, const QString& iconName = QString(), const QString& toolTip = QString());
	void setCurrentId(int id);
	[[nodiscard]] int currentId() const;
	[[nodiscard]] QToolButton* buttonForId(int id) const;

Q_SIGNALS:
	void currentIdChanged(int id);

private:
	void refreshPositions();

	QHBoxLayout* m_layout = nullptr;
	QButtonGroup* m_group = nullptr;
	QVector<QToolButton*> m_buttons;
};

// Clickable colour swatch button with checkerboard alpha backdrop and crisp focus ring.
class ColorSwatchButton final : public QAbstractButton {
	Q_OBJECT

public:
	explicit ColorSwatchButton(QWidget* parent = nullptr);

	void setColor(const QColor& color);
	[[nodiscard]] QColor color() const { return m_color; }

	void setShowHexLabel(bool show);
	[[nodiscard]] bool showsHexLabel() const { return m_showHex; }

	[[nodiscard]] QSize sizeHint() const override;
	[[nodiscard]] QSize minimumSizeHint() const override;

Q_SIGNALS:
	void colorChanged(const QColor& color);

protected:
	void paintEvent(QPaintEvent* event) override;

private:
	QColor m_color = Qt::white;
	bool m_showHex = false;
};

// Slim 26px collapsible bottom drawer wrapping a body widget inside a vertical QSplitter.
// Collapses to its toggle bar when closed and restores its remembered height when opened.
class CollapsibleDrawer final : public QWidget {
	Q_OBJECT

public:
	CollapsibleDrawer(const QString& title, QWidget* body, QWidget* parent = nullptr);

	void setTitle(const QString& title);
	void setBadge(const QString& badge);
	void addHeaderWidget(QWidget* widget);

	void setExpanded(bool expanded);
	[[nodiscard]] bool isExpanded() const { return m_expanded; }
	void setPreferredHeight(int height);

	// Connects this drawer to its parent vertical QSplitter so collapsing gives
	// every spare pixel back to the editor/viewport above.
	void attachToSplitter(QSplitter* splitter);

	[[nodiscard]] QToolButton* toggleButton() const { return m_toggle; }

Q_SIGNALS:
	void expandedChanged(bool expanded);

protected:
	void resizeEvent(QResizeEvent* event) override;

private:
	void syncSplitterSizes();
	void refreshToggleIcon();

	QWidget* m_bar = nullptr;
	QHBoxLayout* m_barLayout = nullptr;
	QToolButton* m_toggle = nullptr;
	QLabel* m_badge = nullptr;
	QWidget* m_body = nullptr;
	QPointer<QSplitter> m_splitter;
	bool m_expanded = false;
	bool m_syncing = false;
	int m_preferredHeight = 200;
};

} // namespace slopstudio
