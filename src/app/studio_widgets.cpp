#include "app/studio_widgets.h"

#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_theme.h"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QApplication>
#include <QButtonGroup>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QEnterEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSplitter>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>

namespace slopstudio {

namespace {

class ExpressionParser final {
public:
	explicit ExpressionParser(const QString& input)
		: m_text(input)
	{
	}

	bool parse(double* result)
	{
		if (!result) {
			return false;
		}
		skipSpaces();
		if (m_pos >= m_text.size()) {
			return false;
		}
		double value = 0.0;
		if (!parseAddSub(&value)) {
			return false;
		}
		skipSpaces();
		if (m_pos != m_text.size() || !std::isfinite(value)) {
			return false;
		}
		*result = value;
		return true;
	}

private:
	void skipSpaces()
	{
		while (m_pos < m_text.size() && m_text.at(m_pos).isSpace()) {
			++m_pos;
		}
	}

	bool parseAddSub(double* out)
	{
		double lhs = 0.0;
		if (!parseMulDiv(&lhs)) {
			return false;
		}
		for (;;) {
			skipSpaces();
			if (m_pos >= m_text.size()) {
				break;
			}
			const QChar ch = m_text.at(m_pos);
			if (ch != QLatin1Char('+') && ch != QLatin1Char('-')) {
				break;
			}
			++m_pos;
			double rhs = 0.0;
			if (!parseMulDiv(&rhs)) {
				return false;
			}
			lhs = (ch == QLatin1Char('+')) ? (lhs + rhs) : (lhs - rhs);
		}
		*out = lhs;
		return true;
	}

	bool parseMulDiv(double* out)
	{
		double lhs = 0.0;
		if (!parseUnary(&lhs)) {
			return false;
		}
		for (;;) {
			skipSpaces();
			if (m_pos >= m_text.size()) {
				break;
			}
			const QChar ch = m_text.at(m_pos);
			if (ch != QLatin1Char('*') && ch != QLatin1Char('/')) {
				break;
			}
			++m_pos;
			double rhs = 0.0;
			if (!parseUnary(&rhs)) {
				return false;
			}
			if (ch == QLatin1Char('*')) {
				lhs *= rhs;
			} else {
				if (std::abs(rhs) < 1e-12) {
					return false;
				}
				lhs /= rhs;
			}
		}
		*out = lhs;
		return true;
	}

	bool parseUnary(double* out)
	{
		skipSpaces();
		if (m_pos < m_text.size()) {
			const QChar ch = m_text.at(m_pos);
			if (ch == QLatin1Char('+')) {
				++m_pos;
				return parseUnary(out);
			}
			if (ch == QLatin1Char('-')) {
				++m_pos;
				double val = 0.0;
				if (!parseUnary(&val)) {
					return false;
				}
				*out = -val;
				return true;
			}
		}
		return parsePrimary(out);
	}

	bool parsePrimary(double* out)
	{
		skipSpaces();
		if (m_pos >= m_text.size()) {
			return false;
		}
		if (m_text.at(m_pos) == QLatin1Char('(')) {
			++m_pos;
			double inner = 0.0;
			if (!parseAddSub(&inner)) {
				return false;
			}
			skipSpaces();
			if (m_pos >= m_text.size() || m_text.at(m_pos) != QLatin1Char(')')) {
				return false;
			}
			++m_pos;
			*out = inner;
			return true;
		}
		const qsizetype start = m_pos;
		bool seenDigit = false;
		bool seenDot = false;
		while (m_pos < m_text.size()) {
			const QChar ch = m_text.at(m_pos);
			if (ch.isDigit()) {
				seenDigit = true;
				++m_pos;
			} else if ((ch == QLatin1Char('.') || ch == QLatin1Char(',')) && !seenDot) {
				seenDot = true;
				++m_pos;
			} else {
				break;
			}
		}
		if (!seenDigit) {
			return false;
		}
		QString token = m_text.mid(start, m_pos - start);
		token.replace(QLatin1Char(','), QLatin1Char('.'));
		bool ok = false;
		const double number = token.toDouble(&ok);
		if (!ok) {
			return false;
		}
		*out = number;
		return true;
	}

	QString m_text;
	qsizetype m_pos = 0;
};

QColor axisAccentColor(StudioNumberField::Axis axis)
{
	const StudioThemeTokens& theme = currentStudioTheme();
	switch (axis) {
	case StudioNumberField::Axis::X:
		return theme.colors.danger;
	case StudioNumberField::Axis::Y:
		return theme.colors.success;
	case StudioNumberField::Axis::Z:
		return theme.colors.info;
	case StudioNumberField::Axis::None:
		break;
	}
	return {};
}

class AccessibleStudioNumberField final : public QAccessibleWidget, public QAccessibleValueInterface {
public:
	explicit AccessibleStudioNumberField(StudioNumberField* field)
		: QAccessibleWidget(field, QAccessible::SpinBox)
		, m_field(field)
	{
	}

	void* interface_cast(QAccessible::InterfaceType type) override
	{
		if (type == QAccessible::ValueInterface) {
			return static_cast<QAccessibleValueInterface*>(this);
		}
		return QAccessibleWidget::interface_cast(type);
	}

	QString text(QAccessible::Text t) const override
	{
		if (t == QAccessible::Value && m_field) {
			return m_field->displayText();
		}
		return QAccessibleWidget::text(t);
	}

	QVariant currentValue() const override { return m_field ? m_field->value() : 0.0; }
	void setCurrentValue(const QVariant& value) override
	{
		if (m_field) {
			m_field->setValue(value.toDouble());
		}
	}
	QVariant maximumValue() const override { return m_field ? m_field->maximum() : 0.0; }
	QVariant minimumValue() const override { return m_field ? m_field->minimum() : 0.0; }
	QVariant minimumStepSize() const override { return m_field ? m_field->singleStep() : 1.0; }

private:
	QPointer<StudioNumberField> m_field;
};

QAccessibleInterface* studioWidgetAccessibleFactory(const QString& className, QObject* object)
{
	if (className == QLatin1String("slopstudio::StudioNumberField")) {
		if (auto* field = qobject_cast<StudioNumberField*>(object)) {
			return new AccessibleStudioNumberField(field);
		}
	}
	return nullptr;
}

void ensureStudioWidgetAccessibilityRegistered()
{
	static bool installed = false;
	if (!installed) {
		QAccessible::installFactory(studioWidgetAccessibleFactory);
		installed = true;
	}
}

void repolishWidget(QWidget* widget)
{
	if (widget && widget->style()) {
		widget->style()->unpolish(widget);
		widget->style()->polish(widget);
	}
}

} // namespace

bool evaluateStudioMathExpression(const QString& expression, double* result)
{
	ExpressionParser parser(expression.trimmed());
	return parser.parse(result);
}

QString formatCleanNumber(double value, int maxDecimals)
{
	if (std::abs(value) < 1e-11) {
		value = 0.0;
	}
	const int prec = std::clamp(maxDecimals, 0, 6);
	QString formatted = QString::number(value, 'f', prec);
	if (prec > 0 && formatted.contains(QLatin1Char('.'))) {
		while (formatted.endsWith(QLatin1Char('0'))) {
			formatted.chop(1);
		}
		if (formatted.endsWith(QLatin1Char('.'))) {
			formatted.chop(1);
		}
	}
	const QString dec = QLocale().decimalPoint();
	if (dec != QLatin1String(".")) {
		formatted.replace(QLatin1Char('.'), dec);
	}
	return formatted;
}

// ---------------------------------------------------------------------------
// StudioNumberField
// ---------------------------------------------------------------------------

StudioNumberField::StudioNumberField(QWidget* parent)
	: QWidget(parent)
{
	ensureStudioWidgetAccessibilityRegistered();
	setObjectName(QStringLiteral("studioNumberField"));
	setFocusPolicy(Qt::StrongFocus);
	setAttribute(Qt::WA_Hover, true);
	setMouseTracking(true);
	setCursor(Qt::SizeHorCursor);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void StudioNumberField::setRange(double minimum, double maximum)
{
	if (minimum > maximum) {
		std::swap(minimum, maximum);
	}
	m_minimum = minimum;
	m_maximum = maximum;
	applyValue(m_value, false);
	update();
}

void StudioNumberField::setValue(double value)
{
	applyValue(value, false);
}

void StudioNumberField::setSingleStep(double step)
{
	m_step = std::max(1e-6, std::abs(step));
}

void StudioNumberField::setDecimals(int decimals)
{
	m_decimals = std::clamp(decimals, 0, 6);
	update();
}

void StudioNumberField::setLabel(const QString& label)
{
	m_label = label;
	if (accessibleName().isEmpty() && !label.isEmpty()) {
		setAccessibleName(label);
	}
	updateGeometry();
	update();
}

void StudioNumberField::setSuffix(const QString& suffix)
{
	m_suffix = suffix;
	updateGeometry();
	update();
}

void StudioNumberField::setAxis(Axis axis)
{
	m_axis = axis;
	update();
}

void StudioNumberField::setBoundedFill(bool enabled)
{
	m_boundedFill = enabled;
	update();
}

void StudioNumberField::setGroupPosition(GroupPosition position)
{
	m_groupPosition = position;
	update();
}

QString StudioNumberField::displayText() const
{
	const QString num = formatCleanNumber(m_value, m_decimals);
	return m_suffix.isEmpty() ? num : (num + m_suffix);
}

QSize StudioNumberField::sizeHint() const
{
	const StudioThemeMetrics& metrics = currentStudioTheme().metrics;
	const QFontMetrics fm(font());
	const int labelW = m_label.isEmpty() ? 0 : (fm.horizontalAdvance(m_label) + 10);
	const int valueW = std::max(fm.horizontalAdvance(QStringLiteral("-0000.0") + m_suffix), fm.horizontalAdvance(displayText())) + 16;
	const int h = std::max(metrics.controlHeight, fm.height() + 8);
	return {std::max(58, labelW + valueW + 18), h};
}

QSize StudioNumberField::minimumSizeHint() const
{
	const StudioThemeMetrics& metrics = currentStudioTheme().metrics;
	const QFontMetrics fm(font());
	const int h = std::max(metrics.controlHeight, fm.height() + 8);
	return {48, h};
}

double StudioNumberField::normalizedRatio() const
{
	if (!m_boundedFill || m_maximum <= m_minimum) {
		return 0.0;
	}
	return std::clamp((m_value - m_minimum) / (m_maximum - m_minimum), 0.0, 1.0);
}

QRect StudioNumberField::decrementRect() const
{
	const int w = std::min(16, width() / 4);
	const bool rtl = layoutDirection() == Qt::RightToLeft;
	return rtl ? QRect(width() - w, 0, w, height()) : QRect(0, 0, w, height());
}

QRect StudioNumberField::incrementRect() const
{
	const int w = std::min(16, width() / 4);
	const bool rtl = layoutDirection() == Qt::RightToLeft;
	return rtl ? QRect(0, 0, w, height()) : QRect(width() - w, 0, w, height());
}

void StudioNumberField::paintEvent(QPaintEvent*)
{
	const StudioThemeTokens& theme = currentStudioTheme();
	const StudioThemeColors& c = theme.colors;
	const bool rtl = layoutDirection() == Qt::RightToLeft;
	const bool enabled = isEnabled();
	const bool focused = hasFocus() || (m_editor && m_editor->hasFocus());

	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const qreal r = theme.metrics.radiusSmall;
	const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

	// Build outer path with group-aware corner radii.
	const bool roundLeft = m_groupPosition == GroupPosition::Standalone
		|| (!rtl && m_groupPosition == GroupPosition::First)
		|| (rtl && m_groupPosition == GroupPosition::Last);
	const bool roundRight = m_groupPosition == GroupPosition::Standalone
		|| (!rtl && m_groupPosition == GroupPosition::Last)
		|| (rtl && m_groupPosition == GroupPosition::First);

	QPainterPath bgPath;
	const qreal rL = roundLeft ? r : 0.0;
	const qreal rR = roundRight ? r : 0.0;
	bgPath.moveTo(bounds.left() + rL, bounds.top());
	bgPath.lineTo(bounds.right() - rR, bounds.top());
	if (rR > 0.0) {
		bgPath.quadTo(bounds.right(), bounds.top(), bounds.right(), bounds.top() + rR);
	}
	bgPath.lineTo(bounds.right(), bounds.bottom() - rR);
	if (rR > 0.0) {
		bgPath.quadTo(bounds.right(), bounds.bottom(), bounds.right() - rR, bounds.bottom());
	}
	bgPath.lineTo(bounds.left() + rL, bounds.bottom());
	if (rL > 0.0) {
		bgPath.quadTo(bounds.left(), bounds.bottom(), bounds.left(), bounds.bottom() - rL);
	}
	bgPath.lineTo(bounds.left(), bounds.top() + rL);
	if (rL > 0.0) {
		bgPath.quadTo(bounds.left(), bounds.top(), bounds.left() + rL, bounds.top());
	}
	bgPath.closeSubpath();

	QColor bg = !enabled ? c.panel : (m_hovered || m_scrubbing ? c.panelRaised : c.input);
	painter.fillPath(bgPath, bg);

	// Proportional bounded fill bar.
	const double ratio = normalizedRatio();
	if (m_boundedFill && ratio > 0.0 && enabled) {
		painter.save();
		painter.setClipPath(bgPath);
		QColor fillColor = c.accent;
		fillColor.setAlpha(theme.highContrast ? 100 : (theme.light ? 54 : 68));
		const qreal fillW = bounds.width() * ratio;
		const QRectF fillRect = rtl ? QRectF(bounds.right() - fillW, bounds.top(), fillW, bounds.height())
									: QRectF(bounds.left(), bounds.top(), fillW, bounds.height());
		painter.fillRect(fillRect, fillColor);
		painter.restore();
	}

	// Axis leading colour stripe (3px).
	const QColor axisColor = axisAccentColor(m_axis);
	if (axisColor.isValid()) {
		painter.save();
		painter.setClipPath(bgPath);
		const QRectF stripe = rtl ? QRectF(bounds.right() - 3.0, bounds.top(), 3.0, bounds.height())
								  : QRectF(bounds.left(), bounds.top(), 3.0, bounds.height());
		painter.fillRect(stripe, enabled ? axisColor : c.borderSubtle);
		painter.restore();
	}

	// Border & focus ring.
	QColor borderColor = focused ? c.focus : (m_hovered || m_scrubbing ? c.borderStrong : c.border);
	const qreal borderW = focused ? std::max<qreal>(1.5, theme.metrics.focusWidth) : (theme.highContrast ? 2.0 : 1.0);
	painter.setPen(QPen(borderColor, borderW));
	painter.setBrush(Qt::NoBrush);
	painter.drawPath(bgPath);

	// Inline editor covers text when active.
	if (m_editor && m_editor->isVisible()) {
		return;
	}

	// Text layout: leading label + trailing numeric value (isolated LTR for numbers).
	const int stepInset = (m_hovered && enabled && width() >= 76) ? 14 : 6;
	const int axisInset = axisColor.isValid() ? 4 : 0;
	const QRect inner = rect().adjusted(
		(rtl ? stepInset : stepInset + axisInset), 0,
		-(rtl ? stepInset + axisInset : stepInset), 0);

	if (!m_label.isEmpty()) {
		painter.setPen(enabled ? (axisColor.isValid() && !theme.highContrast ? axisColor : c.textMuted) : c.textFaint);
		const Qt::Alignment labelAlign = Qt::AlignVCenter | (rtl ? Qt::AlignRight : Qt::AlignLeft);
		painter.drawText(inner, labelAlign, m_label);
	}

	painter.setPen(enabled ? c.text : c.textFaint);
	const QString numText = QStringLiteral("\u2066") + displayText() + QStringLiteral("\u2069");
	const Qt::Alignment valAlign = Qt::AlignVCenter | (m_label.isEmpty() ? Qt::AlignCenter : (rtl ? Qt::AlignLeft : Qt::AlignRight));
	painter.drawText(inner, valAlign, numText);

	// Subtle hover step chevrons on the edges when wide enough.
	if (m_hovered && enabled && width() >= 76) {
		painter.setPen(QPen(c.textMuted, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		const auto drawArrow = [&](const QRect& box, bool pointsRight) {
			const QPointF center = box.center();
			const qreal s = 3.0;
			QPolygonF poly;
			if (pointsRight) {
				poly << QPointF(center.x() - s * 0.5, center.y() - s) << QPointF(center.x() + s * 0.6, center.y()) << QPointF(center.x() - s * 0.5, center.y() + s);
			} else {
				poly << QPointF(center.x() + s * 0.5, center.y() - s) << QPointF(center.x() - s * 0.6, center.y()) << QPointF(center.x() + s * 0.5, center.y() + s);
			}
			painter.drawPolyline(poly);
		};
		drawArrow(decrementRect(), rtl);
		drawArrow(incrementRect(), !rtl);
	}
}

void StudioNumberField::mousePressEvent(QMouseEvent* event)
{
	if (event->button() != Qt::LeftButton || !isEnabled()) {
		QWidget::mousePressEvent(event);
		return;
	}
	setFocus(Qt::MouseFocusReason);
	if (width() >= 76 && decrementRect().contains(event->position().toPoint())) {
		stepBy(-1, event->modifiers());
		emit editingFinished();
		return;
	}
	if (width() >= 76 && incrementRect().contains(event->position().toPoint())) {
		stepBy(1, event->modifiers());
		emit editingFinished();
		return;
	}
	m_pressing = true;
	m_scrubbing = false;
	m_pressPos = event->position();
	m_pressValue = m_value;
	event->accept();
}

void StudioNumberField::mouseMoveEvent(QMouseEvent* event)
{
	if (!m_pressing) {
		if (width() >= 76 && (decrementRect().contains(event->position().toPoint()) || incrementRect().contains(event->position().toPoint()))) {
			setCursor(Qt::PointingHandCursor);
		} else {
			setCursor(Qt::SizeHorCursor);
		}
		QWidget::mouseMoveEvent(event);
		return;
	}
	const double dx = event->position().x() - m_pressPos.x();
	if (!m_scrubbing && std::abs(dx) >= 3.0) {
		m_scrubbing = true;
	}
	if (m_scrubbing) {
		const bool rtl = layoutDirection() == Qt::RightToLeft;
		const double signedDx = rtl ? -dx : dx;
		double scale = m_step / 4.0;
		if (m_boundedFill && m_maximum > m_minimum && width() > 0) {
			scale = (m_maximum - m_minimum) / std::max(80.0, static_cast<double>(width()));
		}
		if (event->modifiers().testFlag(Qt::ShiftModifier)) {
			scale *= 0.1;
		}
		double next = m_pressValue + signedDx * scale;
		if (event->modifiers().testFlag(Qt::ControlModifier) && m_step > 0.0) {
			next = std::round(next / m_step) * m_step;
		}
		applyValue(next, true);
	}
	event->accept();
}

void StudioNumberField::mouseReleaseEvent(QMouseEvent* event)
{
	if (event->button() != Qt::LeftButton || !m_pressing) {
		QWidget::mouseReleaseEvent(event);
		return;
	}
	const bool wasScrubbing = m_scrubbing;
	m_pressing = false;
	m_scrubbing = false;
	if (!wasScrubbing) {
		beginInlineEdit();
	} else {
		emit editingFinished();
	}
	update();
	event->accept();
}

void StudioNumberField::enterEvent(QEnterEvent* event)
{
	m_hovered = true;
	update();
	QWidget::enterEvent(event);
}

void StudioNumberField::leaveEvent(QEvent* event)
{
	m_hovered = false;
	update();
	QWidget::leaveEvent(event);
}

void StudioNumberField::keyPressEvent(QKeyEvent* event)
{
	if (m_scrubbing && event->key() == Qt::Key_Escape) {
		m_pressing = false;
		m_scrubbing = false;
		applyValue(m_pressValue, true);
		update();
		event->accept();
		return;
	}
	switch (event->key()) {
	case Qt::Key_Up:
	case Qt::Key_Right:
		stepBy(1, event->modifiers());
		emit editingFinished();
		event->accept();
		return;
	case Qt::Key_Down:
	case Qt::Key_Left:
		stepBy(-1, event->modifiers());
		emit editingFinished();
		event->accept();
		return;
	case Qt::Key_Home:
		if (m_minimum > -1e8) {
			applyValue(m_minimum, true);
			emit editingFinished();
			event->accept();
			return;
		}
		break;
	case Qt::Key_End:
		if (m_maximum < 1e8) {
			applyValue(m_maximum, true);
			emit editingFinished();
			event->accept();
			return;
		}
		break;
	case Qt::Key_Return:
	case Qt::Key_Enter:
	case Qt::Key_Space:
		beginInlineEdit();
		event->accept();
		return;
	default:
		if (!event->text().isEmpty() && (event->text().at(0).isDigit() || event->text() == QLatin1String("-") || event->text() == QLatin1String(".") || event->text() == QLatin1String("("))) {
			beginInlineEdit(event->text());
			event->accept();
			return;
		}
		break;
	}
	QWidget::keyPressEvent(event);
}

void StudioNumberField::wheelEvent(QWheelEvent* event)
{
	if (!hasFocus()) {
		event->ignore();
		return;
	}
	const int delta = event->angleDelta().y();
	if (delta != 0) {
		stepBy(delta > 0 ? 1 : -1, event->modifiers());
		emit editingFinished();
		event->accept();
	}
}

void StudioNumberField::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	if (m_editor && m_editor->isVisible()) {
		m_editor->setGeometry(rect().adjusted(2, 1, -2, -1));
	}
}

bool StudioNumberField::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_editor) {
		if (event->type() == QEvent::KeyPress) {
			const auto* key = static_cast<QKeyEvent*>(event);
			if (key->key() == Qt::Key_Escape) {
				cancelInlineEdit();
				return true;
			}
			if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
				commitInlineEdit();
				return true;
			}
		} else if (event->type() == QEvent::FocusOut) {
			commitInlineEdit();
		}
	}
	return QWidget::eventFilter(watched, event);
}

void StudioNumberField::beginInlineEdit(const QString& initialText)
{
	if (!m_editor) {
		m_editor = new QLineEdit(this);
		m_editor->setFrame(false);
		m_editor->setAlignment(Qt::AlignCenter);
		m_editor->setLayoutDirection(Qt::LeftToRight);
		m_editor->setAccessibleName(accessibleName().isEmpty() ? m_label : accessibleName());
		m_editor->installEventFilter(this);
	}
	m_editor->setGeometry(rect().adjusted(2, 1, -2, -1));
	if (initialText.isEmpty()) {
		m_editor->setText(formatCleanNumber(m_value, m_decimals));
		m_editor->selectAll();
	} else {
		m_editor->setText(initialText);
		m_editor->setCursorPosition(initialText.size());
	}
	m_editor->show();
	m_editor->setFocus(Qt::OtherFocusReason);
	update();
}

void StudioNumberField::commitInlineEdit()
{
	if (!m_editor || !m_editor->isVisible()) {
		return;
	}
	const QString text = m_editor->text().trimmed();
	m_editor->hide();
	double parsed = 0.0;
	if (evaluateStudioMathExpression(text, &parsed)) {
		applyValue(parsed, true);
		emit editingFinished();
	}
	setFocus(Qt::OtherFocusReason);
	update();
}

void StudioNumberField::cancelInlineEdit()
{
	if (!m_editor || !m_editor->isVisible()) {
		return;
	}
	m_editor->hide();
	setFocus(Qt::OtherFocusReason);
	update();
}

void StudioNumberField::stepBy(int steps, Qt::KeyboardModifiers modifiers)
{
	double mult = 1.0;
	if (modifiers.testFlag(Qt::ShiftModifier)) {
		mult = 0.1;
	} else if (modifiers.testFlag(Qt::ControlModifier)) {
		mult = 10.0;
	}
	applyValue(m_value + steps * m_step * mult, true);
}

void StudioNumberField::applyValue(double nextValue, bool notify)
{
	const double clamped = std::clamp(nextValue, m_minimum, m_maximum);
	const double factor = std::pow(10.0, m_decimals);
	const double rounded = std::round(clamped * factor) / factor;
	const double normalized = std::abs(rounded) < 1e-11 ? 0.0 : rounded;
	if (std::abs(normalized - m_value) < 1e-11) {
		return;
	}
	m_value = normalized;
	update();
	QAccessibleValueChangeEvent event(this, m_value);
	QAccessible::updateAccessibility(&event);
	if (notify) {
		emit valueChanged(m_value);
	}
}

// ---------------------------------------------------------------------------
// VectorFieldGroup
// ---------------------------------------------------------------------------

VectorFieldGroup::VectorFieldGroup(Qt::Orientation orientation, QWidget* parent)
	: QWidget(parent)
	, m_orientation(orientation)
{
	setObjectName(QStringLiteral("vectorFieldGroup"));
	QBoxLayout* layout = orientation == Qt::Horizontal
		? static_cast<QBoxLayout*>(new QHBoxLayout(this))
		: static_cast<QBoxLayout*>(new QVBoxLayout(this));
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
}

void VectorFieldGroup::addField(StudioNumberField* field)
{
	if (!field) {
		return;
	}
	m_fields.append(field);
	if (auto* box = qobject_cast<QBoxLayout*>(layout())) {
		box->addWidget(field, 1);
	}
	refreshPositions();
}

StudioNumberField* VectorFieldGroup::field(int index) const
{
	return (index >= 0 && index < m_fields.size()) ? m_fields.at(index) : nullptr;
}

void VectorFieldGroup::refreshPositions()
{
	const int n = static_cast<int>(m_fields.size());
	for (int i = 0; i < n; ++i) {
		if (m_orientation == Qt::Vertical || n <= 1) {
			m_fields.at(i)->setGroupPosition(StudioNumberField::GroupPosition::Standalone);
		} else if (i == 0) {
			m_fields.at(i)->setGroupPosition(StudioNumberField::GroupPosition::First);
		} else if (i == n - 1) {
			m_fields.at(i)->setGroupPosition(StudioNumberField::GroupPosition::Last);
		} else {
			m_fields.at(i)->setGroupPosition(StudioNumberField::GroupPosition::Middle);
		}
	}
}

void styleAxisSpinBox(QDoubleSpinBox* spin, const QString& axisId, const QString& prefix, int decimals)
{
	if (!spin) {
		return;
	}
	spin->setDecimals(decimals);
	spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
	spin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	spin->setLayoutDirection(Qt::LeftToRight);
	if (!prefix.isEmpty()) {
		spin->setPrefix(prefix);
	}
	if (!axisId.isEmpty()) {
		spin->setProperty("axis", axisId);
		repolishWidget(spin);
	}
	spin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	spin->setMinimumWidth(52);
}

QWidget* createCompactAxisRow(const QVector<QDoubleSpinBox*>& spins, QWidget* parent)
{
	auto* row = new QWidget(parent);
	row->setObjectName(QStringLiteral("compactAxisRow"));
	auto* layout = new QHBoxLayout(row);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(3);
	for (QDoubleSpinBox* spin : spins) {
		if (spin) {
			layout->addWidget(spin, 1);
		}
	}
	return row;
}

// ---------------------------------------------------------------------------
// StudioPopover
// ---------------------------------------------------------------------------

StudioPopover::StudioPopover(QWidget* parent)
	: QFrame(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
{
	setObjectName(QStringLiteral("studioPopover"));
	m_shadowMargin = prepareFloatingPanel(this);
	auto* outer = new QVBoxLayout(this);
	outer->setContentsMargins(m_shadowMargin + 12, m_shadowMargin + 10, m_shadowMargin + 12, m_shadowMargin + 12);
	outer->setSpacing(6);
	m_contentLayout = outer;
}

QLabel* StudioPopover::addSectionTitle(const QString& title)
{
	auto* label = new QLabel(title, this);
	label->setObjectName(QStringLiteral("sectionLabel"));
	m_contentLayout->addWidget(label);
	return label;
}

void StudioPopover::attachToButton(QToolButton* anchor)
{
	if (!anchor) {
		return;
	}
	m_anchor = anchor;
	anchor->installEventFilter(this);
	connect(anchor, &QToolButton::clicked, this, [this]() {
		// If clicking the anchor button just dismissed this popup, do not reopen it immediately.
		if (QDateTime::currentMSecsSinceEpoch() - m_lastHideMsecs < 180) {
			if (m_anchor && m_anchor->isCheckable()) {
				m_anchor->setChecked(false);
			}
			return;
		}
		if (isVisible()) {
			hide();
		} else {
			showAnchoredTo(m_anchor);
		}
	});
}

void StudioPopover::showAnchoredTo(QWidget* anchor)
{
	emit aboutToShow();
	ensurePolished();
	adjustSize();
	const QSize popupSize = sizeHint().expandedTo(minimumSizeHint());
	resize(popupSize);
	if (anchor) {
		const bool rtl = anchor->layoutDirection() == Qt::RightToLeft;
		const QPoint anchorBottomLeft = anchor->mapToGlobal(QPoint(0, anchor->height()));
		const QPoint anchorBottomRight = anchor->mapToGlobal(QPoint(anchor->width(), anchor->height()));
		int x = rtl ? (anchorBottomRight.x() - popupSize.width() + m_shadowMargin) : (anchorBottomLeft.x() - m_shadowMargin);
		int y = anchorBottomLeft.y() - m_shadowMargin + 2;
		if (QScreen* screen = QGuiApplication::screenAt(anchorBottomLeft)) {
			const QRect avail = screen->availableGeometry();
			const int maxX = avail.right() - popupSize.width() + m_shadowMargin;
			const int minX = avail.left() - m_shadowMargin;
			x = std::clamp(x, minX, std::max(minX, maxX));
			if (y + popupSize.height() - m_shadowMargin > avail.bottom()) {
				const QPoint anchorTop = anchor->mapToGlobal(QPoint(0, 0));
				y = std::max(avail.top() - m_shadowMargin, anchorTop.y() - popupSize.height() + m_shadowMargin - 2);
			}
		}
		move(x, y);
	}
	if (m_anchor && m_anchor->isCheckable()) {
		m_anchor->setChecked(true);
	}
	show();
	raise();
	activateWindow();
}

void StudioPopover::paintEvent(QPaintEvent* event)
{
	if (m_shadowMargin > 0) {
		paintFloatingPanel(this, m_shadowMargin);
		return;
	}
	QFrame::paintEvent(event);
}

void StudioPopover::keyPressEvent(QKeyEvent* event)
{
	if (event->key() == Qt::Key_Escape) {
		hide();
		if (m_anchor) {
			m_anchor->setFocus(Qt::OtherFocusReason);
		}
		event->accept();
		return;
	}
	QFrame::keyPressEvent(event);
}

void StudioPopover::hideEvent(QHideEvent* event)
{
	m_lastHideMsecs = QDateTime::currentMSecsSinceEpoch();
	if (m_anchor && m_anchor->isCheckable()) {
		m_anchor->setChecked(false);
	}
	QFrame::hideEvent(event);
	emit closed();
}

bool StudioPopover::eventFilter(QObject* watched, QEvent* event)
{
	return QFrame::eventFilter(watched, event);
}

// ---------------------------------------------------------------------------
// SegmentedControl
// ---------------------------------------------------------------------------

SegmentedControl::SegmentedControl(const QString& accessibleName, QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("segmentedControl"));
	setAccessibleName(accessibleName);
	m_layout = new QHBoxLayout(this);
	m_layout->setContentsMargins(0, 0, 0, 0);
	m_layout->setSpacing(0);
	m_group = new QButtonGroup(this);
	m_group->setExclusive(true);
	connect(m_group, &QButtonGroup::idClicked, this, &SegmentedControl::currentIdChanged);
}

QToolButton* SegmentedControl::addOption(int id, const QString& label, const QString& iconName, const QString& toolTip)
{
	auto* button = createToolButton(iconName, label, toolTip, !label.isEmpty());
	button->setCheckable(true);
	button->setAutoRaise(false);
	button->setProperty("segment", true);
	m_group->addButton(button, id);
	m_layout->addWidget(button);
	m_buttons.append(button);
	refreshPositions();
	return button;
}

void SegmentedControl::setCurrentId(int id)
{
	if (QAbstractButton* btn = m_group->button(id)) {
		btn->setChecked(true);
	}
}

int SegmentedControl::currentId() const
{
	return m_group->checkedId();
}

QToolButton* SegmentedControl::buttonForId(int id) const
{
	return qobject_cast<QToolButton*>(m_group->button(id));
}

void SegmentedControl::refreshPositions()
{
	const int n = static_cast<int>(m_buttons.size());
	for (int i = 0; i < n; ++i) {
		QToolButton* b = m_buttons.at(i);
		QString pos;
		if (n == 1) {
			pos = QStringLiteral("only");
		} else if (i == 0) {
			pos = QStringLiteral("first");
		} else if (i == n - 1) {
			pos = QStringLiteral("last");
		}
		b->setProperty("segmentPosition", pos);
		repolishWidget(b);
	}
}

// ---------------------------------------------------------------------------
// ColorSwatchButton
// ---------------------------------------------------------------------------

ColorSwatchButton::ColorSwatchButton(QWidget* parent)
	: QAbstractButton(parent)
{
	setObjectName(QStringLiteral("colorSwatchButton"));
	setFocusPolicy(Qt::TabFocus);
	setCursor(Qt::PointingHandCursor);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void ColorSwatchButton::setColor(const QColor& color)
{
	if (!color.isValid() || m_color == color) {
		return;
	}
	m_color = color;
	setAccessibleDescription(color.name(color.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb).toUpper());
	update();
	emit colorChanged(m_color);
}

void ColorSwatchButton::setShowHexLabel(bool show)
{
	if (m_showHex == show) {
		return;
	}
	m_showHex = show;
	updateGeometry();
	update();
}

QSize ColorSwatchButton::sizeHint() const
{
	const int h = std::max(24, currentStudioTheme().metrics.controlHeight);
	if (m_showHex) {
		const int w = fontMetrics().horizontalAdvance(QStringLiteral("#RRGGBBAA")) + h + 16;
		return {w, h};
	}
	return {h + 10, h};
}

QSize ColorSwatchButton::minimumSizeHint() const
{
	return sizeHint();
}

void ColorSwatchButton::paintEvent(QPaintEvent*)
{
	const StudioThemeTokens& theme = currentStudioTheme();
	const StudioThemeColors& c = theme.colors;
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const qreal r = theme.metrics.radiusSmall;
	const QRectF frame = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

	const QRectF swatchRect = m_showHex
		? QRectF(frame.left() + 3.0, frame.top() + 3.0, frame.height() - 6.0, frame.height() - 6.0)
		: frame.adjusted(2.0, 2.0, -2.0, -2.0);

	if (m_showHex) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(underMouse() ? c.panelRaised : c.input);
		painter.drawRoundedRect(frame, r, r);
	}

	// Checkerboard backdrop for alpha visibility.
	painter.save();
	QPainterPath clip;
	clip.addRoundedRect(swatchRect, std::max(1.0, r - 1.0), std::max(1.0, r - 1.0));
	painter.setClipPath(clip);
	const int cell = 5;
	for (int y = static_cast<int>(swatchRect.top()); y < static_cast<int>(swatchRect.bottom()) + cell; y += cell) {
		for (int x = static_cast<int>(swatchRect.left()); x < static_cast<int>(swatchRect.right()) + cell; x += cell) {
			const bool light = (((x / cell) + (y / cell)) % 2) == 0;
			painter.fillRect(QRect(x, y, cell, cell), light ? QColor(0xc8, 0xc8, 0xc8) : QColor(0x88, 0x88, 0x88));
		}
	}
	painter.fillRect(swatchRect, m_color);
	painter.restore();

	// Outer border / focus ring.
	const QColor border = hasFocus() ? c.focus : (underMouse() ? c.accent : c.borderStrong);
	const qreal bw = hasFocus() ? std::max<qreal>(1.5, theme.metrics.focusWidth) : (theme.highContrast ? 2.0 : 1.0);
	painter.setPen(QPen(border, bw));
	painter.setBrush(Qt::NoBrush);
	painter.drawRoundedRect(frame, r, r);

	if (m_showHex) {
		const QRectF textRect(swatchRect.right() + 6.0, frame.top(), frame.right() - swatchRect.right() - 10.0, frame.height());
		painter.setPen(isEnabled() ? c.text : c.textFaint);
		const QString hexText = m_color.name(m_color.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb).toUpper();
		painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, hexText);
	}
}

// ---------------------------------------------------------------------------
// CollapsibleDrawer
// ---------------------------------------------------------------------------

CollapsibleDrawer::CollapsibleDrawer(const QString& title, QWidget* body, QWidget* parent)
	: QWidget(parent)
	, m_body(body)
{
	setObjectName(QStringLiteral("collapsibleDrawer"));
	auto* root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	m_bar = new QWidget(this);
	m_bar->setObjectName(QStringLiteral("collapsibleDrawerBar"));
	m_bar->setAttribute(Qt::WA_StyledBackground, true);
	m_barLayout = new QHBoxLayout(m_bar);
	m_barLayout->setContentsMargins(8, 2, 8, 2);
	m_barLayout->setSpacing(6);

	m_toggle = new QToolButton(m_bar);
	m_toggle->setObjectName(QStringLiteral("collapsibleDrawerToggle"));
	m_toggle->setText(title);
	m_toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_toggle->setAutoRaise(true);
	m_toggle->setFocusPolicy(Qt::TabFocus);
	m_toggle->setAccessibleName(title);
	setBaseIconSize(m_toggle, QSize(14, 14));
	connect(m_toggle, &QToolButton::clicked, this, [this]() {
		setExpanded(!m_expanded);
	});
	m_barLayout->addWidget(m_toggle);

	m_badge = new QLabel(m_bar);
	m_badge->setObjectName(QStringLiteral("sidebarPageBadge"));
	m_badge->hide();
	m_barLayout->addWidget(m_badge);

	m_barLayout->addStretch(1);
	root->addWidget(m_bar);

	if (m_body) {
		m_body->setParent(this);
		root->addWidget(m_body, 1);
		m_body->setVisible(false);
	}

	refreshToggleIcon();
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void CollapsibleDrawer::setTitle(const QString& title)
{
	m_toggle->setText(title);
	m_toggle->setAccessibleName(title);
}

void CollapsibleDrawer::setBadge(const QString& badge)
{
	m_badge->setText(badge);
	m_badge->setVisible(!badge.trimmed().isEmpty());
}

void CollapsibleDrawer::addHeaderWidget(QWidget* widget)
{
	if (widget) {
		m_barLayout->addWidget(widget);
	}
}

void CollapsibleDrawer::setPreferredHeight(int height)
{
	m_preferredHeight = std::max(80, height);
}

void CollapsibleDrawer::setExpanded(bool expanded)
{
	if (m_expanded == expanded) {
		return;
	}
	if (!expanded && height() > m_bar->sizeHint().height() + 24) {
		m_preferredHeight = height();
	}
	m_expanded = expanded;
	if (m_body) {
		m_body->setVisible(expanded);
	}
	setSizePolicy(QSizePolicy::Expanding, expanded ? QSizePolicy::Preferred : QSizePolicy::Fixed);
	if (!expanded) {
		const int barH = std::max(26, m_bar->sizeHint().height());
		setMinimumHeight(barH);
		setMaximumHeight(barH);
	} else {
		setMinimumHeight(std::max(100, m_bar->sizeHint().height() + 72));
		setMaximumHeight(QWIDGETSIZE_MAX);
	}
	refreshToggleIcon();
	syncSplitterSizes();
	emit expandedChanged(expanded);
}

void CollapsibleDrawer::attachToSplitter(QSplitter* splitter)
{
	m_splitter = splitter;
	if (!m_expanded) {
		const int barH = std::max(26, m_bar->sizeHint().height());
		setMinimumHeight(barH);
		setMaximumHeight(barH);
	}
	syncSplitterSizes();
}

void CollapsibleDrawer::resizeEvent(QResizeEvent* event)
{
	QWidget::resizeEvent(event);
	if (m_expanded && !m_syncing && height() > m_bar->sizeHint().height() + 36) {
		m_preferredHeight = height();
	}
}

void CollapsibleDrawer::syncSplitterSizes()
{
	if (!m_splitter || m_syncing) {
		return;
	}
	const int myIndex = m_splitter->indexOf(this);
	if (myIndex < 0) {
		return;
	}
	QList<int> sizes = m_splitter->sizes();
	int total = 0;
	for (int s : sizes) {
		total += s;
	}
	if (total <= 0) {
		return;
	}
	m_syncing = true;
	const int barH = std::max(26, m_bar->sizeHint().height());
	const int target = m_expanded ? std::min(m_preferredHeight, std::max(120, total / 3)) : barH;
	const int delta = target - sizes.at(myIndex);
	const int neighbour = myIndex > 0 ? myIndex - 1 : (myIndex + 1 < sizes.size() ? myIndex + 1 : -1);
	if (neighbour >= 0) {
		sizes[myIndex] = target;
		sizes[neighbour] = std::max(80, sizes[neighbour] - delta);
		m_splitter->setSizes(sizes);
	}
	m_syncing = false;
}

void CollapsibleDrawer::refreshToggleIcon()
{
	m_toggle->setIcon(studioIcon(m_expanded ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right")));
}

} // namespace slopstudio
