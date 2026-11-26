#pragma once

#include "core/level_idtech4.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLineEdit;

namespace slopstudio {

// The Light editor for idTech4 lights, as DoomEdit's light dialog edits them:
// point or projected, radius and shadow centre, the projection's target,
// right, up and optional start and end, colour, the light's material, and the
// shadow, specular, diffuse and parallel switches (core/level_idtech4.h). The
// dialog only gathers settings; the caller applies them as one undo step.
class LevelLightDialog final : public QDialog {
public:
	LevelLightDialog(const LevelMapIdTech4LightSettings& settings, const QString& lightName, QWidget* parent = nullptr);

	[[nodiscard]] LevelMapIdTech4LightSettings settings() const;

private:
	struct VectorFields {
		QDoubleSpinBox* x = nullptr;
		QDoubleSpinBox* y = nullptr;
		QDoubleSpinBox* z = nullptr;
	};
	QWidget* vectorRow(const QString& objectName, const QString& label, const LevelMapVec3& value, double minimum, VectorFields* fields);
	void updateKind();
	void chooseColour();

	QComboBox* m_kind = nullptr;
	QGroupBox* m_pointGroup = nullptr;
	QGroupBox* m_projectedGroup = nullptr;
	VectorFields m_radius;
	VectorFields m_center;
	VectorFields m_target;
	VectorFields m_right;
	VectorFields m_up;
	QCheckBox* m_hasStart = nullptr;
	VectorFields m_start;
	QCheckBox* m_hasEnd = nullptr;
	VectorFields m_end;
	QLineEdit* m_colour = nullptr;
	QLineEdit* m_material = nullptr;
	QCheckBox* m_shadows = nullptr;
	QCheckBox* m_specular = nullptr;
	QCheckBox* m_diffuse = nullptr;
	QCheckBox* m_parallel = nullptr;
};

} // namespace slopstudio
