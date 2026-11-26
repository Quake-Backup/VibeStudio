#include "app/level_light_dialog.h"

#include "core/level_entity_colour.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace slopstudio {

QWidget* LevelLightDialog::vectorRow(const QString& objectName, const QString& label, const LevelMapVec3& value, double minimum, VectorFields* fields)
{
	auto* row = new QWidget;
	auto* layout = new QHBoxLayout(row);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	const auto spin = [&](const QString& axis, double number) {
		auto* box = new QDoubleSpinBox;
		box->setObjectName(objectName + axis);
		box->setRange(minimum, 1000000.0);
		box->setDecimals(3);
		box->setSingleStep(8.0);
		box->setValue(number);
		box->setAccessibleName(QStringLiteral("%1 %2").arg(label, axis));
		layout->addWidget(box, 1);
		return box;
	};
	fields->x = spin(QStringLiteral("X"), value.x);
	fields->y = spin(QStringLiteral("Y"), value.y);
	fields->z = spin(QStringLiteral("Z"), value.z);
	return row;
}

LevelLightDialog::LevelLightDialog(const LevelMapIdTech4LightSettings& settings, const QString& lightName, QWidget* parent)
	: QDialog(parent)
{
	setObjectName(QStringLiteral("levelLightDialog"));
	setWindowTitle(QCoreApplication::translate("SlopStudioLevelLightDialog", "Light %1").arg(lightName));
	setAccessibleName(QCoreApplication::translate("SlopStudioLevelLightDialog", "Light editor"));
	setAccessibleDescription(QCoreApplication::translate("SlopStudioLevelLightDialog", "Edit what an idTech4 light lights: a point light's radius and shadow centre, or a projected light's pyramid, "
								  "and its colour, material and switches. OK applies every change as one undo step."));
	auto* layout = new QVBoxLayout(this);

	auto* general = new QFormLayout;
	m_kind = new QComboBox;
	m_kind->setObjectName(QStringLiteral("lightKind"));
	m_kind->setAccessibleName(QCoreApplication::translate("SlopStudioLevelLightDialog", "Light kind"));
	m_kind->addItem(QCoreApplication::translate("SlopStudioLevelLightDialog", "Point light"), false);
	m_kind->addItem(QCoreApplication::translate("SlopStudioLevelLightDialog", "Projected light"), true);
	m_kind->setCurrentIndex(settings.projected ? 1 : 0);
	general->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Kind"), m_kind);
	layout->addLayout(general);

	m_pointGroup = new QGroupBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "Point light"));
	m_pointGroup->setObjectName(QStringLiteral("lightPointGroup"));
	auto* point = new QFormLayout(m_pointGroup);
	point->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Radius"), vectorRow(QStringLiteral("lightRadius"), QCoreApplication::translate("SlopStudioLevelLightDialog", "Radius"), settings.radius, 0.0, &m_radius));
	point->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Shadow centre"), vectorRow(QStringLiteral("lightCenter"), QCoreApplication::translate("SlopStudioLevelLightDialog", "Shadow centre"), settings.center, -1000000.0, &m_center));
	m_parallel = new QCheckBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "Parallel rays, as from the sun"));
	m_parallel->setObjectName(QStringLiteral("lightParallel"));
	m_parallel->setChecked(settings.parallel);
	point->addRow(QString(), m_parallel);
	layout->addWidget(m_pointGroup);

	m_projectedGroup = new QGroupBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "Projected light"));
	m_projectedGroup->setObjectName(QStringLiteral("lightProjectedGroup"));
	auto* projected = new QFormLayout(m_projectedGroup);
	projected->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Target"), vectorRow(QStringLiteral("lightTarget"), QCoreApplication::translate("SlopStudioLevelLightDialog", "Target"), settings.target, -1000000.0, &m_target));
	projected->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Right"), vectorRow(QStringLiteral("lightRight"), QCoreApplication::translate("SlopStudioLevelLightDialog", "Right"), settings.right, -1000000.0, &m_right));
	projected->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Up"), vectorRow(QStringLiteral("lightUp"), QCoreApplication::translate("SlopStudioLevelLightDialog", "Up"), settings.up, -1000000.0, &m_up));
	m_hasStart = new QCheckBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "Start"));
	m_hasStart->setObjectName(QStringLiteral("lightHasStart"));
	m_hasStart->setChecked(settings.hasStart);
	projected->addRow(m_hasStart, vectorRow(QStringLiteral("lightStart"), QCoreApplication::translate("SlopStudioLevelLightDialog", "Start"), settings.start, -1000000.0, &m_start));
	m_hasEnd = new QCheckBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "End"));
	m_hasEnd->setObjectName(QStringLiteral("lightHasEnd"));
	m_hasEnd->setChecked(settings.hasEnd);
	projected->addRow(m_hasEnd, vectorRow(QStringLiteral("lightEnd"), QCoreApplication::translate("SlopStudioLevelLightDialog", "End"), settings.end, -1000000.0, &m_end));
	layout->addWidget(m_projectedGroup);

	auto* look = new QFormLayout;
	auto* colourRow = new QWidget;
	auto* colourLayout = new QHBoxLayout(colourRow);
	colourLayout->setContentsMargins(0, 0, 0, 0);
	m_colour = new QLineEdit(settings.colour);
	m_colour->setObjectName(QStringLiteral("lightColour"));
	m_colour->setAccessibleName(QCoreApplication::translate("SlopStudioLevelLightDialog", "Colour"));
	m_colour->setPlaceholderText(QStringLiteral("1 1 1"));
	m_colour->setToolTip(QCoreApplication::translate("SlopStudioLevelLightDialog", "Red, green and blue from 0 to 1, as the _color key holds them. Empty is white."));
	auto* choose = new QPushButton(QCoreApplication::translate("SlopStudioLevelLightDialog", "Choose…"));
	choose->setObjectName(QStringLiteral("lightChooseColour"));
	choose->setAccessibleName(QCoreApplication::translate("SlopStudioLevelLightDialog", "Choose the light's colour"));
	connect(choose, &QPushButton::clicked, this, [this]() { chooseColour(); });
	colourLayout->addWidget(m_colour, 1);
	colourLayout->addWidget(choose);
	look->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Colour"), colourRow);
	m_material = new QLineEdit(settings.material);
	m_material->setObjectName(QStringLiteral("lightMaterial"));
	m_material->setAccessibleName(QCoreApplication::translate("SlopStudioLevelLightDialog", "Light material"));
	m_material->setPlaceholderText(QStringLiteral("lights/defaultPointLight"));
	m_material->setToolTip(QCoreApplication::translate("SlopStudioLevelLightDialog", "The light material that shapes and falls the light off (the texture key). Empty uses the game's default."));
	look->addRow(QCoreApplication::translate("SlopStudioLevelLightDialog", "Material"), m_material);
	m_shadows = new QCheckBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "Casts shadows"));
	m_shadows->setObjectName(QStringLiteral("lightShadows"));
	m_shadows->setChecked(!settings.noShadows);
	m_specular = new QCheckBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "Lights specular highlights"));
	m_specular->setObjectName(QStringLiteral("lightSpecular"));
	m_specular->setChecked(!settings.noSpecular);
	m_diffuse = new QCheckBox(QCoreApplication::translate("SlopStudioLevelLightDialog", "Lights diffuse surfaces"));
	m_diffuse->setObjectName(QStringLiteral("lightDiffuse"));
	m_diffuse->setChecked(!settings.noDiffuse);
	look->addRow(QString(), m_shadows);
	look->addRow(QString(), m_specular);
	look->addRow(QString(), m_diffuse);
	layout->addLayout(look);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	connect(m_kind, &QComboBox::currentIndexChanged, this, [this]() { updateKind(); });
	connect(m_hasStart, &QCheckBox::toggled, this, [this]() { updateKind(); });
	connect(m_hasEnd, &QCheckBox::toggled, this, [this]() { updateKind(); });
	updateKind();
}

void LevelLightDialog::updateKind()
{
	const bool projected = m_kind->currentData().toBool();
	m_pointGroup->setVisible(!projected);
	m_projectedGroup->setVisible(projected);
	for (QDoubleSpinBox* box : {m_start.x, m_start.y, m_start.z}) {
		box->setEnabled(m_hasStart->isChecked());
	}
	for (QDoubleSpinBox* box : {m_end.x, m_end.y, m_end.z}) {
		box->setEnabled(m_hasEnd->isChecked());
	}
}

void LevelLightDialog::chooseColour()
{
	LevelEntityColour current;
	const bool known = parseLevelEntityColour(m_colour->text(), &current);
	const QColor chosen = QColorDialog::getColor(known ? current.color() : QColor(Qt::white), this, QCoreApplication::translate("SlopStudioLevelLightDialog", "Light colour"));
	if (chosen.isValid()) {
		// idTech4 reads _color as fractions from 0 to 1.
		LevelEntityColour fractions;
		fractions.fractions = true;
		m_colour->setText(formatLevelEntityColourLike({chosen.redF(), chosen.greenF(), chosen.blueF()}, known && current.fractions ? &current : &fractions));
	}
}

LevelMapIdTech4LightSettings LevelLightDialog::settings() const
{
	const auto vec = [](const VectorFields& fields) { return LevelMapVec3 {fields.x->value(), fields.y->value(), fields.z->value(), true}; };
	LevelMapIdTech4LightSettings settings;
	settings.projected = m_kind->currentData().toBool();
	settings.radius = vec(m_radius);
	settings.center = vec(m_center);
	settings.target = vec(m_target);
	settings.right = vec(m_right);
	settings.up = vec(m_up);
	settings.hasStart = m_hasStart->isChecked();
	settings.start = vec(m_start);
	settings.hasEnd = m_hasEnd->isChecked();
	settings.end = vec(m_end);
	settings.colour = m_colour->text().trimmed();
	settings.material = m_material->text().trimmed();
	settings.noShadows = !m_shadows->isChecked();
	settings.noSpecular = !m_specular->isChecked();
	settings.noDiffuse = !m_diffuse->isChecked();
	settings.parallel = m_parallel->isChecked();
	return settings;
}

} // namespace slopstudio
