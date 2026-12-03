#pragma once

#include "app/live_status_label.h"
#include "core/model_design.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QPointer>
#include <functional>

class QAction;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace slopstudio
{
class ModelViewport;

struct ModelDesignContext {
	QString packagePath;
	QString mapPath;
	bool canStage = false;
	bool canPlace = false;
	bool canPlaceCollision = false;
	// The model suffixes the open map places (core/level_model_placement.h).
	QStringList placeSuffixes;
	// Changes whenever the open map does (an edit, an undo, another map):
	// Stage and Place refuses when it changed while the model was prepared.
	quint64 mapRevision = 0;
};

class ModelDesignDialog final : public QDialog
{
  public:
	explicit ModelDesignDialog(QWidget* parent = nullptr);
	std::function<ModelDesignContext()> context;
	std::function<bool(const ModelDesign&, const QString&, bool, const LevelMapVec3&, bool, QString*)> handoff;
	std::function<void(const QString&)> showMaterial;
	// Show in Materials: the part's shader or material in the Materials
	// workbench (the shell falls back to its image when none declares it).
	std::function<void(const QString&)> showInMaterials;
	std::function<void(const ModelMesh&)> editMesh;
	[[nodiscard]] const ModelDesign& design() const { return m_design; }
	bool setDesign(const ModelDesign& design, QString* error = nullptr);
	void addPart(const QString& primitive);
	void duplicatePart();
	void removePart();
	void undo();
	void redo();
	void refreshContext();
	// Opens a saved .model.json after resolving unsaved changes (dropping a
	// design on the studio, Quick Open, recent files).
	bool openDesignPath(const QString& path, QString* error = nullptr);
	[[nodiscard]] QString path() const { return m_path; }
	// Runs after a design is opened from or saved to a file, with its path.
	std::function<void(const QString&)> sourcePathChanged;

  protected:
	void closeEvent(QCloseEvent* event) override;
	void reject() override;
	void changeEvent(QEvent* event) override;

  private:
	void commit(ModelDesign next, int selected, bool refreshFields = true, QObject* coalescedField = nullptr);
	void refreshParts(int selected);
	void loadPart(bool rebuildPreview = false);
	void editPart(QObject* field);
	void refreshPreview();
	void refreshSelection();
	bool confirmDiscard();
	bool saveDesign();
	bool loadDesignPath(const QString& path, QString* error);
	void openDesign();
	void exportDesign(const QString& format);
	void stage(bool place);
	QString uniqueName(const QString& prefix) const;
	ModelDesign m_design;
	struct HistoryEntry {
		ModelDesign design;
		int selected = 0;
	};
	QVector<HistoryEntry> m_undo, m_redo;
	QPointer<QObject> m_lastTextField;
	int m_lastTextPart = -1;
	QElapsedTimer m_lastTextTime;
	QJsonObject m_savedDesign;
	QString m_path;
	QString m_contextKey;
	// SHA-256 of the design file as opened or last saved.
	QByteArray m_sourceSha256;
	bool m_dirty = false, m_refreshing = false;
	QListWidget* m_parts = nullptr;
	ModelViewport* m_preview = nullptr;
	LiveStatusLabel* m_status = nullptr;
	QLabel* m_contextLabel = nullptr;
	QLabel* m_selectionStatus = nullptr;
	QLineEdit* m_name = nullptr;
	QLineEdit* m_partName = nullptr;
	QLineEdit* m_material = nullptr;
	QLineEdit* m_virtualPath = nullptr;
	QComboBox* m_primitive = nullptr;
	QDoubleSpinBox* m_size[3]{};
	QDoubleSpinBox* m_origin[3]{};
	QDoubleSpinBox* m_placement[3]{};
	QDoubleSpinBox* m_yaw = nullptr;
	QDoubleSpinBox* m_pitch = nullptr;
	QDoubleSpinBox* m_roll = nullptr;
	QDoubleSpinBox* m_uvScale[2]{};
	QDoubleSpinBox* m_uvOffset[2]{};
	QDoubleSpinBox* m_uvRotation = nullptr;
	QSpinBox* m_segments = nullptr;
	QCheckBox* m_replace = nullptr;
	QAction* m_undoAction = nullptr;
	QAction* m_redoAction = nullptr;
	QAction* m_exportMd3 = nullptr;
	QAction* m_exportObj = nullptr;
	QAction* m_stageAction = nullptr;
	QAction* m_placeAction = nullptr;
	QPushButton* m_showInMaterials = nullptr;
};
} // namespace slopstudio
