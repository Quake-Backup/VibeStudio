#pragma once
#include "core/level_udmf.h"
#include <QCoreApplication>
#include <QDialog>
#include <functional>
#include <memory>

class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTableView;
class QTabWidget;
namespace slopstudio {
class UdmfPropertyModel;
struct UdmfEditTask;
class LevelUdmfDialog final : public QDialog {
	Q_DECLARE_TR_FUNCTIONS(LevelUdmfDialog)
  public:
	explicit LevelUdmfDialog(const LevelMapDocument& document, QWidget* parent = nullptr);
	void setApplyHandler(std::function<bool(const LevelMapDocument&, QString*)> handler);
	void reject() override;

  private:
	void loadObject();
	void loadSectorVisualFields(int sectorId);
	void loadFlatVisualFields();
	void loadSlopeVisualFields();
	void stageSectorHeights();
	void stageFlatAlignment();
	void stageSlopePlane(bool flatten);
	void stage(bool remove);
	void stageEdit(const QString& key, const QString& literal, bool remove);
	void apply();
	void setBusy(bool busy);
	LevelMapDocument m_source;
	std::function<bool(const LevelMapDocument&, QString*)> m_apply;
	std::shared_ptr<UdmfEditTask> m_task;
	UdmfPropertyModel* m_model;
	QWidget* m_controls;
	QLineEdit* m_object;
	QTabWidget* m_tabs = nullptr;
	QWidget* m_sectorTab = nullptr;
	QLineEdit* m_key;
	QPlainTextEdit* m_literal;
	QTableView* m_table;
	QSpinBox* m_floorHeight = nullptr;
	QSpinBox* m_ceilingHeight = nullptr;
	QSpinBox* m_lightLevel = nullptr;
	QComboBox* m_flatTarget = nullptr;
	QDoubleSpinBox* m_flatPanX = nullptr;
	QDoubleSpinBox* m_flatPanY = nullptr;
	QDoubleSpinBox* m_flatScaleX = nullptr;
	QDoubleSpinBox* m_flatScaleY = nullptr;
	QDoubleSpinBox* m_flatRotation = nullptr;
	QComboBox* m_slopeTarget = nullptr;
	QDoubleSpinBox* m_slopePitch = nullptr;
	QDoubleSpinBox* m_slopeDirection = nullptr;
	QDoubleSpinBox* m_slopePivotX = nullptr;
	QDoubleSpinBox* m_slopePivotY = nullptr;
	QDoubleSpinBox* m_slopePivotZ = nullptr;
	int m_loadedSectorId = -1;
	QLabel* m_status;
	QProgressBar* m_progress;
	QDialogButtonBox* m_buttons;
};
} // namespace slopstudio
