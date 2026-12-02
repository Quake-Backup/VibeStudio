#pragma once

#include "app/studio_layout.h"
#include "app/studio_theme.h"
#include "core/entity_definitions.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QColor>
#include <QComboBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QIcon>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyledItemDelegate>
#include <QTimer>

#include <algorithm>

namespace slopstudio {

// Values a property row suggests while its value is edited, on the Value
// column; see ApplicationShell::entityValueSuggestions().
inline constexpr int kValueSuggestionsRole = Qt::UserRole + 9;
// Set on a colour key's Value column: double-click picks the colour.
inline constexpr int kColorKeyRole = Qt::UserRole + 10;
// On an inspector row that edits a record's field: which record and field,
// as "sector:<id>:<field>", "linedef:<id>:<field>",
// "side:<linedef>:<front|back>:<field>", "vertex:<id>:<x|y>", or
// "face:<brush>:<face>:<field>"; on a face's group, "face:<brush>:<face>".
inline constexpr int kFieldPathRole = Qt::UserRole + 11;
// Set on a key row's Value column while several entities are selected and
// they do not all hold the same value: any value typed there is a change.
inline constexpr int kMultiValueRole = Qt::UserRole + 12;
// Structured choices (raw values + human-readable labels) for Choices, Boolean,
// Angle, and Doom type/special rows so the inspector displays "value — Label"
// and edits via a searchable combo box while writing pure raw values back.
inline constexpr int kChoiceValuesRole = Qt::UserRole + 13;
inline constexpr int kChoiceLabelsRole = Qt::UserRole + 14;
// Marks top-level section header rows in the entity/worldspawn inspector.
inline constexpr int kInspectorGroupRole = Qt::UserRole + 15;
// Schema metadata attached to column 0 of entity inspector key rows for the
// contextual documentation & quick-control footer.
inline constexpr int kKeyTypeRole = Qt::UserRole + 16;
inline constexpr int kKeyDescriptionRole = Qt::UserRole + 17;
inline constexpr int kKeyDefaultRole = Qt::UserRole + 18;
inline constexpr int kKeyRequiredRole = Qt::UserRole + 19;
// Extra search text, right-aligned pill badge, and category kind for rows in
// the Levels Entities palette tree.
inline constexpr int kPaletteSearchRole = Qt::UserRole + 20;
inline constexpr int kPaletteBadgeRole = Qt::UserRole + 21;
inline constexpr int kPaletteKindRole = Qt::UserRole + 22;

inline void populateEntityKeyChoices(const EntityKeyDefinition& key, QStringList* values, QStringList* labels)
{
	values->clear();
	labels->clear();
	if (key.type == EntityKeyType::Choices && !key.choices.isEmpty()) {
		for (const EntityKeyChoice& choice : key.choices) {
			*values << choice.value;
			*labels << (choice.label.isEmpty() ? choice.value : choice.label);
		}
		return;
	}
	if (key.type == EntityKeyType::Boolean) {
		*values << QStringLiteral("0") << QStringLiteral("1");
		*labels << QCoreApplication::translate("SlopStudioEntityInspector", "Off")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "On");
		return;
	}
	if (key.type == EntityKeyType::Angle) {
		*values << QStringLiteral("0") << QStringLiteral("45") << QStringLiteral("90") << QStringLiteral("135")
				<< QStringLiteral("180") << QStringLiteral("225") << QStringLiteral("270") << QStringLiteral("315")
				<< QStringLiteral("-1") << QStringLiteral("-2");
		*labels << QCoreApplication::translate("SlopStudioEntityInspector", "East")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "North-East")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "North")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "North-West")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "West")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "South-West")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "South")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "South-East")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "Up")
				<< QCoreApplication::translate("SlopStudioEntityInspector", "Down");
	}
}

inline QString choiceLabelForRawValue(const QString& rawValue, const QStringList& values, const QStringList& labels)
{
	const QString trimmed = rawValue.trimmed();
	if (trimmed.isEmpty()) {
		return {};
	}
	for (qsizetype i = 0; i < values.size() && i < labels.size(); ++i) {
		if (values.at(i).compare(trimmed, Qt::CaseInsensitive) == 0) {
			return labels.at(i);
		}
	}
	return {};
}

inline QIcon makeEntityColorSwatchIcon(const QColor& color, qreal ratio = 1.0, bool hollowBrush = false)
{
	if (!color.isValid()) {
		return {};
	}
	const qreal dpr = std::max<qreal>(1.0, ratio);
	const int side = scaledIconSize(QSize(16, 16)).width();
	QPixmap pixmap(QSize(qRound(side * dpr), qRound(side * dpr)));
	pixmap.setDevicePixelRatio(dpr);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing, true);
	const qreal inset = side * 0.18;
	const QRectF rect(inset, inset, side - 2.0 * inset, side - 2.0 * inset);
	if (hollowBrush) {
		QColor fill = color;
		fill.setAlpha(64);
		painter.setBrush(fill);
		painter.setPen(QPen(color, std::max<qreal>(1.5, side * 0.12)));
		painter.drawRoundedRect(rect, 2.0, 2.0);
	} else {
		painter.setPen(QPen(currentStudioTheme().colors.border, 1.0));
		painter.setBrush(color);
		painter.drawRoundedRect(rect, 2.5, 2.5);
	}
	return QIcon(pixmap);
}

// Renders section header banners, formatted "raw — Label" choices, subtle
// dropdown indicators, and searchable choice/suggestion editors for the Entity
// Inspector and Worldspawn editor.
class PropertyValueDelegate final : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		if (index.data(kInspectorGroupRole).toBool()) {
			const StudioThemeTokens& theme = currentStudioTheme();
			painter->save();
			painter->fillRect(option.rect, theme.colors.panelRaised);
			painter->setPen(QPen(theme.colors.borderSubtle, 1.0));
			painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
			painter->restore();
			QStyleOptionViewItem groupOpt = option;
			groupOpt.state &= ~QStyle::State_Selected;
			QStyledItemDelegate::paint(painter, groupOpt, index);
			return;
		}
		QStyledItemDelegate::paint(painter, option, index);
		if (index.column() == 1 && (index.flags() & Qt::ItemIsEditable)
			&& !index.data(kChoiceValuesRole).toStringList().isEmpty()) {
			const StudioThemeTokens& theme = currentStudioTheme();
			const bool rtl = option.direction == Qt::RightToLeft;
			const int pad = 6;
			const int size = 6;
			const int cx = rtl ? (option.rect.left() + pad + size / 2) : (option.rect.right() - pad - size / 2);
			const int cy = option.rect.center().y();
			if (option.rect.width() > 48) {
				painter->save();
				painter->setRenderHint(QPainter::Antialiasing, true);
				const bool selected = option.state.testFlag(QStyle::State_Selected);
				painter->setPen(QPen(selected ? theme.colors.selectionText : theme.colors.textMuted, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
				QPainterPath chevron;
				chevron.moveTo(cx - size * 0.5, cy - size * 0.25);
				chevron.lineTo(cx, cy + size * 0.35);
				chevron.lineTo(cx + size * 0.5, cy - size * 0.25);
				painter->drawPath(chevron);
				painter->restore();
			}
		}
	}

	void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
	{
		QStyledItemDelegate::initStyleOption(option, index);
		if (index.column() != 1) {
			return;
		}
		const QString raw = index.data(Qt::DisplayRole).toString();
		if (index.data(kMultiValueRole).toBool() && raw.trimmed().isEmpty()) {
			option->text = QCoreApplication::translate("SlopStudioEntityInspector", "(multiple values)");
			return;
		}
		const QStringList choiceValues = index.data(kChoiceValuesRole).toStringList();
		const QStringList choiceLabels = index.data(kChoiceLabelsRole).toStringList();
		if (choiceValues.isEmpty() || choiceLabels.isEmpty()) {
			return;
		}
		const QString label = choiceLabelForRawValue(raw, choiceValues, choiceLabels);
		if (!label.isEmpty() && label.compare(raw.trimmed(), Qt::CaseInsensitive) != 0) {
			option->text = QStringLiteral("%1 — %2").arg(raw, label);
		}
	}

	QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		if (index.column() != 1) {
			return nullptr;
		}
		const QStringList choiceValues = index.data(kChoiceValuesRole).toStringList();
		const QStringList choiceLabels = index.data(kChoiceLabelsRole).toStringList();
		if (!choiceValues.isEmpty() && choiceValues.size() == choiceLabels.size()) {
			auto* combo = new QComboBox(parent);
			combo->setObjectName(QStringLiteral("valueChoiceEditor"));
			combo->setEditable(true);
			combo->setInsertPolicy(QComboBox::NoInsert);
			QStringList displayItems;
			displayItems.reserve(choiceValues.size());
			for (qsizetype i = 0; i < choiceValues.size(); ++i) {
				const QString& val = choiceValues.at(i);
				const QString& lbl = choiceLabels.at(i);
				const QString text = lbl.compare(val, Qt::CaseInsensitive) == 0 ? val : QStringLiteral("%1 — %2").arg(val, lbl);
				combo->addItem(text, val);
				displayItems << text;
			}
			auto* completer = new QCompleter(displayItems, combo);
			completer->setCaseSensitivity(Qt::CaseInsensitive);
			completer->setFilterMode(Qt::MatchContains);
			completer->setCompletionMode(QCompleter::PopupCompletion);
			combo->setCompleter(completer);
			combo->setAccessibleDescription(QCoreApplication::translate("SlopStudioEntityInspector", "Choose a documented value or type a custom override."));
			QTimer::singleShot(0, combo, [combo]() {
				if (combo->hasFocus() || (combo->lineEdit() && combo->lineEdit()->hasFocus())) {
					combo->showPopup();
				}
			});
			return combo;
		}
		QWidget* editor = QStyledItemDelegate::createEditor(parent, option, index);
		const QStringList suggestions = index.data(kValueSuggestionsRole).toStringList();
		if (auto* line = qobject_cast<QLineEdit*>(editor); line && !suggestions.isEmpty()) {
			auto* completer = new QCompleter(suggestions, line);
			completer->setObjectName(QStringLiteral("valueCompleter"));
			completer->setCaseSensitivity(Qt::CaseInsensitive);
			completer->setFilterMode(Qt::MatchContains);
			completer->setCompletionMode(QCompleter::PopupCompletion);
			line->setCompleter(completer);
			line->setAccessibleDescription(QCoreApplication::translate("SlopStudioEntityInspector", "Suggestions: %1").arg(suggestions.join(QStringLiteral(", "))));
			QTimer::singleShot(0, completer, [completer]() {
				if (completer->widget() && completer->widget()->hasFocus()) {
					completer->setCompletionPrefix(QString());
					completer->complete();
				}
			});
		}
		return editor;
	}

	void setEditorData(QWidget* editor, const QModelIndex& index) const override
	{
		if (auto* combo = qobject_cast<QComboBox*>(editor)) {
			const QString raw = index.data(Qt::EditRole).toString();
			const int match = combo->findData(raw, Qt::UserRole, Qt::MatchFixedString);
			if (match >= 0) {
				combo->setCurrentIndex(match);
			} else {
				combo->setEditText(raw);
			}
			if (combo->lineEdit()) {
				combo->lineEdit()->selectAll();
			}
			return;
		}
		QStyledItemDelegate::setEditorData(editor, index);
	}

	void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override
	{
		if (auto* combo = qobject_cast<QComboBox*>(editor)) {
			const QString typed = combo->currentText().trimmed();
			QString raw = typed;
			const int byText = combo->findText(typed, Qt::MatchFixedString);
			if (byText >= 0) {
				raw = combo->itemData(byText, Qt::UserRole).toString();
			} else if (const qsizetype sep = typed.indexOf(QStringLiteral(" — ")); sep > 0) {
				raw = typed.left(sep).trimmed();
			}
			model->setData(index, raw, Qt::EditRole);
			return;
		}
		QStyledItemDelegate::setModelData(editor, model, index);
	}
};

// Paints crisp section headers with right-aligned count pills and optional
// subtle trailing tags ("×3", "Brush", mod short name) on the Entities palette
// while keeping Qt::DisplayRole pure for accessibility and filtering.
class PaletteTreeDelegate final : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
	{
		const bool isGroup = !index.parent().isValid() && index.data(Qt::UserRole).toString().isEmpty();
		const StudioThemeTokens& theme = currentStudioTheme();
		if (isGroup) {
			painter->save();
			painter->fillRect(option.rect, theme.colors.panelRaised);
			painter->setPen(QPen(theme.colors.borderSubtle, 1.0));
			painter->drawLine(option.rect.bottomLeft(), option.rect.bottomRight());
			painter->restore();
		}
		QStyledItemDelegate::paint(painter, option, index);
		const QString badge = index.data(kPaletteBadgeRole).toString();
		if (badge.isEmpty()) {
			return;
		}
		QFont badgeFont = option.font;
		badgeFont.setPointSizeF(std::max<qreal>(7.5, badgeFont.pointSizeF() - 1.5));
		badgeFont.setBold(false);
		const QFontMetrics badgeFm(badgeFont);
		const QFontMetrics mainFm(option.font);
		const int badgeTextW = badgeFm.horizontalAdvance(badge);
		const int pillW = badgeTextW + 10;
		const int mainW = mainFm.horizontalAdvance(index.data(Qt::DisplayRole).toString()) + 34;
		if (option.rect.width() < mainW + pillW + 10) {
			return;
		}
		const int pillH = std::min(option.rect.height() - 4, badgeFm.height() + 2);
		const bool rtl = option.direction == Qt::RightToLeft;
		const int x = rtl ? (option.rect.left() + 6) : (option.rect.right() - pillW - 6);
		const int y = option.rect.top() + (option.rect.height() - pillH) / 2;
		const QRect pillRect(x, y, pillW, pillH);
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing, true);
		const bool selected = option.state.testFlag(QStyle::State_Selected);
		QColor bg = selected ? theme.colors.accent : (isGroup ? theme.colors.panel : theme.colors.panelRaised);
		if (selected) {
			bg.setAlpha(60);
		}
		painter->setPen(QPen(selected ? theme.colors.selectionText : theme.colors.borderSubtle, 1.0));
		painter->setBrush(bg);
		painter->drawRoundedRect(pillRect, 3.0, 3.0);
		painter->setFont(badgeFont);
		painter->setPen(selected ? theme.colors.selectionText : theme.colors.textMuted);
		painter->drawText(pillRect, Qt::AlignCenter, badge);
		painter->restore();
	}
};

} // namespace slopstudio
