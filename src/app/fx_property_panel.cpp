#include "app/fx_property_panel.h"

#include "app/studio_icons.h"
#include "app/studio_theme.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace slopstudio {

namespace {

QColor parsePreviewSwatch(const QString& text)
{
	QString s = text.trimmed();
	if (s.startsWith(QLatin1Char('#'))) {
		const QColor c(s);
		if (c.isValid()) {
			return c;
		}
	}
	s.replace(QLatin1Char(','), QLatin1Char(' '));
	const QStringList parts = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	if (parts.size() >= 3) {
		double r = parts.at(0).toDouble();
		double g = parts.at(1).toDouble();
		double b = parts.at(2).toDouble();
		double a = parts.size() >= 4 ? parts.at(3).toDouble() : 1.0;
		if (r > 1.0 || g > 1.0 || b > 1.0) {
			r /= 255.0;
			g /= 255.0;
			b /= 255.0;
		}
		return QColor::fromRgbF(std::clamp(r, 0.0, 1.0), std::clamp(g, 0.0, 1.0), std::clamp(b, 0.0, 1.0), std::clamp(a, 0.0, 1.0));
	}
	return QColor(232, 132, 26);
}

QString formatColorText(const QColor& c)
{
	return QStringLiteral("%1, %2, %3, %4")
		.arg(QString::number(c.redF(), 'f', 2), QString::number(c.greenF(), 'f', 2),
			QString::number(c.blueF(), 'f', 2), QString::number(c.alphaF(), 'f', 2));
}

} // namespace

FxPropertyPanel::FxPropertyPanel(QWidget* parent)
	: QWidget(parent)
{
	setObjectName(QStringLiteral("fxPropertyPanel"));
	setAccessibleName(tr("Effect node properties"));

	auto* root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	m_title = new QLabel(tr("Properties"));
	QFont f = m_title->font();
	f.setWeight(QFont::DemiBold);
	m_title->setFont(f);
	root->addWidget(m_title);

	m_subtitle = new QLabel;
	m_subtitle->setWordWrap(true);
	m_subtitle->setProperty("role", QStringLiteral("muted"));
	root->addWidget(m_subtitle);

	m_empty = new QLabel(tr("Select any node in the graph or stage in the timeline to edit its parameters in real time."));
	m_empty->setWordWrap(true);
	m_empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	root->addWidget(m_empty);

	m_scroll = new QScrollArea;
	m_scroll->setWidgetResizable(true);
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_formHost = new QWidget;
	m_form = new QFormLayout(m_formHost);
	m_form->setContentsMargins(0, 4, 4, 4);
	m_form->setSpacing(6);
	m_form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
	m_scroll->setWidget(m_formHost);
	root->addWidget(m_scroll, 1);

	m_scroll->hide();
}

void FxPropertyPanel::setNode(const FxGraphNode* node, bool readOnly)
{
	if (!node) {
		m_hasNode = false;
		m_lastSignature.clear();
		m_title->setText(tr("Properties"));
		m_subtitle->clear();
		m_empty->show();
		m_scroll->hide();
		return;
	}
	const QString nextSig = signature(*node) + (readOnly ? QStringLiteral("|ro") : QStringLiteral("|rw"));
	m_node = *node;
	m_hasNode = true;
	m_readOnly = readOnly;
	m_title->setText(fxGraphNodeLabel(m_node));
	m_subtitle->setText(m_node.subtitle);
	m_empty->hide();
	m_scroll->show();

	if (nextSig != m_lastSignature) {
		m_lastSignature = nextSig;
		rebuild();
		return;
	}
	// Update existing editor values without disturbing the field currently focused by the user.
	for (const FxGraphProperty& prop : m_node.properties) {
		QWidget* editor = m_editors.value(prop.id);
		if (!editor || editor->hasFocus()) {
			continue;
		}
		if (auto* line = qobject_cast<QLineEdit*>(editor)) {
			if (line->text() != prop.value) {
				line->setText(prop.value);
			}
		} else if (auto* combo = qobject_cast<QComboBox*>(editor)) {
			const int idx = combo->findData(prop.value);
			if (idx >= 0 && combo->currentIndex() != idx) {
				combo->blockSignals(true);
				combo->setCurrentIndex(idx);
				combo->blockSignals(false);
			}
		} else if (auto* check = qobject_cast<QCheckBox*>(editor)) {
			const bool on = prop.value.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
			if (check->isChecked() != on) {
				check->blockSignals(true);
				check->setChecked(on);
				check->blockSignals(false);
			}
		} else if (auto* lbl = qobject_cast<QLabel*>(editor)) {
			lbl->setText(prop.value);
		}
	}
}

void FxPropertyPanel::setMaterialChoices(const QStringList& materials)
{
	m_materials = materials;
}

void FxPropertyPanel::focusFirstField()
{
	for (const FxGraphProperty& prop : m_node.properties) {
		if (QWidget* w = m_editors.value(prop.id); w && w->isEnabled() && w->focusPolicy() != Qt::NoFocus) {
			w->setFocus(Qt::OtherFocusReason);
			return;
		}
	}
}

QString FxPropertyPanel::signature(const FxGraphNode& node) const
{
	QString sig = node.id + QLatin1Char('|') + node.kind;
	for (const FxGraphProperty& p : node.properties) {
		sig += QLatin1Char('|') + p.id + QLatin1Char(':') + fxGraphPropertyTypeId(p.type);
	}
	return sig;
}

void FxPropertyPanel::rebuild()
{
	m_editors.clear();
	while (m_form->rowCount() > 0) {
		m_form->removeRow(0);
	}
	for (const FxGraphProperty& prop : m_node.properties) {
		QWidget* rowWidget = createEditor(prop);
		m_form->addRow(prop.label + QLatin1Char(':'), rowWidget);
	}
}

void FxPropertyPanel::emitEditLater(const QString& propertyId, const QString& value)
{
	if (!m_hasNode || m_readOnly) {
		return;
	}
	const QString node = m_node.id;
	QTimer::singleShot(0, this, [this, node, propertyId, value]() {
		Q_EMIT propertyEdited(node, propertyId, value);
	});
}

QWidget* FxPropertyPanel::createEditor(const FxGraphProperty& property)
{
	if (property.type == FxGraphPropertyType::ReadOnly) {
		auto* lbl = new QLabel(property.value);
		lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
		m_editors.insert(property.id, lbl);
		return lbl;
	}

	if (property.type == FxGraphPropertyType::Bool) {
		auto* check = new QCheckBox;
		check->setAccessibleName(property.label);
		check->setChecked(property.value.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0);
		check->setEnabled(!m_readOnly);
		connect(check, &QCheckBox::toggled, this, [this, propId = property.id](bool checked) {
			emitEditLater(propId, checked ? QStringLiteral("true") : QStringLiteral("false"));
		});
		m_editors.insert(property.id, check);
		return check;
	}

	if (property.type == FxGraphPropertyType::Enum) {
		auto* combo = new QComboBox;
		combo->setAccessibleName(property.label);
		combo->setEnabled(!m_readOnly);
		for (int i = 0; i < property.options.size(); ++i) {
			const QString label = i < property.optionLabels.size() ? property.optionLabels.at(i) : property.options.at(i);
			combo->addItem(label, property.options.at(i));
		}
		const int idx = combo->findData(property.value);
		if (idx >= 0) {
			combo->setCurrentIndex(idx);
		}
		connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, propId = property.id](int index) {
			if (index >= 0) {
				emitEditLater(propId, combo->itemData(index).toString());
			}
		});
		m_editors.insert(property.id, combo);
		return combo;
	}

	if (property.type == FxGraphPropertyType::Color) {
		auto* host = new QWidget;
		auto* h = new QHBoxLayout(host);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(4);

		auto* swatch = new QPushButton;
		swatch->setFixedSize(26, 24);
		swatch->setAccessibleName(tr("Choose %1").arg(property.label));
		swatch->setEnabled(!m_readOnly);
		const auto paintSwatch = [swatch](const QColor& c) {
			swatch->setStyleSheet(QStringLiteral("background-color: rgba(%1,%2,%3,%4); border: 1px solid #666; border-radius: 3px;")
									  .arg(c.red())
									  .arg(c.green())
									  .arg(c.blue())
									  .arg(c.alpha()));
		};
		paintSwatch(parsePreviewSwatch(property.value));

		auto* edit = new QLineEdit(property.value);
		edit->setAccessibleName(property.label);
		edit->setReadOnly(m_readOnly);
		connect(edit, &QLineEdit::editingFinished, this, [this, edit, paintSwatch, propId = property.id]() {
			paintSwatch(parsePreviewSwatch(edit->text()));
			emitEditLater(propId, edit->text());
		});
		connect(swatch, &QPushButton::clicked, this, [this, edit, paintSwatch, propId = property.id, label = property.label]() {
			const QColor chosen = QColorDialog::getColor(parsePreviewSwatch(edit->text()), this, label, QColorDialog::ShowAlphaChannel);
			if (chosen.isValid()) {
				const QString txt = formatColorText(chosen);
				edit->setText(txt);
				paintSwatch(chosen);
				emitEditLater(propId, txt);
			}
		});
		h->addWidget(swatch);
		h->addWidget(edit, 1);
		m_editors.insert(property.id, edit);
		return host;
	}

	if (property.type == FxGraphPropertyType::Material) {
		auto* host = new QWidget;
		auto* h = new QHBoxLayout(host);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(4);
		auto* edit = new QLineEdit(property.value);
		edit->setAccessibleName(property.label);
		edit->setReadOnly(m_readOnly);
		if (!m_materials.isEmpty()) {
			auto* comp = new QCompleter(m_materials, edit);
			comp->setCaseSensitivity(Qt::CaseInsensitive);
			comp->setFilterMode(Qt::MatchContains);
			edit->setCompleter(comp);
		}
		connect(edit, &QLineEdit::editingFinished, this, [this, edit, propId = property.id]() {
			emitEditLater(propId, edit->text());
		});
		auto* openBtn = new QToolButton;
		openBtn->setIcon(studioIcon(QStringLiteral("layers")));
		openBtn->setToolTip(tr("Open material in Materials Studio"));
		openBtn->setAccessibleName(tr("Open material in Materials Studio"));
		connect(openBtn, &QToolButton::clicked, this, [this, edit]() {
			if (!edit->text().trimmed().isEmpty()) {
				Q_EMIT openMaterialRequested(edit->text().trimmed());
			}
		});
		h->addWidget(edit, 1);
		h->addWidget(openBtn);
		m_editors.insert(property.id, edit);
		return host;
	}

	auto* edit = new QLineEdit(property.value);
	edit->setAccessibleName(property.label);
	edit->setReadOnly(m_readOnly);
	if (property.type == FxGraphPropertyType::Range) {
		edit->setPlaceholderText(tr("min .. max"));
	} else if (property.type == FxGraphPropertyType::Vec3) {
		edit->setPlaceholderText(tr("x, y, z"));
	}
	connect(edit, &QLineEdit::editingFinished, this, [this, edit, propId = property.id]() {
		emitEditLater(propId, edit->text());
	});
	m_editors.insert(property.id, edit);
	return edit;
}

} // namespace slopstudio
