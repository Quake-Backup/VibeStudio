#pragma once
#include "app/live_status_label.h"
#include "core/model_document.h"
#include <QDialog>
#include <functional>
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableView;
class QTabWidget;
namespace slopstudio
{
class ModelViewport;
class ModelAnimationCurveView;
class ModelCurveKeyTable;
class ModelAnimationCurvesDialog final : public QDialog
{
  public:
	ModelAnimationCurvesDialog(const ModelMesh &mesh, const QString &joint, int frame, QWidget *parent = nullptr);
	ModelEdit edit() const
	{
		return m_reviewed;
	}
	bool ready() const
	{
		return m_ready;
	}
	bool busy() const
	{
		return m_busy;
	}
	const ModelMesh &previewMesh() const
	{
		return m_result;
	}
	void capture();
	void review();
	void reject() override;
	// Copy Keys (Ctrl+C) puts the shown channel's draft keys on the pose
	// clipboard; Paste Keys (Ctrl+V) splices a key or pose copy into the draft
	// from the key sample, replacing the keys in the pasted span.
	void copyKeys();
	void pasteKeys();
	// Recovery (app/model_session_drafts.cpp): the staged draft of the chosen
	// clip and joint (false when nothing is staged), a callback after the
	// staged state may have changed, and a draft recovered after a crash.
	bool stagedDraft(int *clip, ModelPoseCurves *group, bool *bake) const;
	bool restoreDraft(int clip, const ModelPoseCurves &group, bool bake, QString *error = nullptr);
	std::function<void()> draftChanged;

  private:
	struct Draft
	{
		ModelPoseCurves group;
		bool bake = false;
		bool operator==(const Draft &) const = default;
	};
	ModelMesh m_source, m_result;
	// The mesh last handed to the preview: a sample of the same mesh moves
	// only its frame (showPreview).
	ModelMesh m_shownPreview;
	ModelEdit m_reviewed;
	// Staged drafts for Undo and Redo, at most draftLimit; the oldest go
	// first. m_initial is the clip's stored curve, which marks the draft dirty.
	static constexpr int draftLimit = 256;
	Draft m_initial;
	QVector<Draft> m_history;
	int m_historyIndex = 0;
	bool m_ready = false, m_busy = false, m_closeAfter = false, m_updating = false;
	std::function<void()> m_cancel;
	QComboBox *m_clip = nullptr, *m_joint = nullptr, *m_channel = nullptr, *m_mode = nullptr, *m_tangent = nullptr, *m_view = nullptr,
			  *m_rotationMode = nullptr;
	QCheckBox *m_everySample = nullptr;
	QSpinBox *m_frame = nullptr, *m_sample = nullptr;
	QDoubleSpinBox *m_value = nullptr, *m_in = nullptr, *m_out = nullptr;
	QPushButton *m_capture = nullptr, *m_bake = nullptr, *m_set = nullptr, *m_move = nullptr, *m_remove = nullptr, *m_undo = nullptr,
				*m_redo = nullptr, *m_discard = nullptr, *m_review = nullptr, *m_apply = nullptr, *m_copyKeys = nullptr, *m_pasteKeys = nullptr;
	LiveStatusLabel *m_status = nullptr;
	QTabWidget *m_tabs = nullptr;
	QTableView *m_keys = nullptr;
	ModelCurveKeyTable *m_table = nullptr;
	ModelAnimationCurveView *m_graph = nullptr;
	ModelViewport *m_preview = nullptr;
	int clip() const;
	int frameCount() const;
	const Draft &draft() const;
	void choose();
	void stage(Draft next, int selectedFrame);
	void refresh(int selectedFrame = 0);
	void selectedKey(int row);
	void showPreview();
	void commitKey(int oldFrame, const ModelPoseCurveKey &key);
	void removeKey(int frame);
	ModelPoseCurveKey keyFromControls() const;
	// A rotation channel of a joint with quaternion rotation keys: the table
	// and graph show its angle view and edits set quaternion keys.
	[[nodiscard]] bool quaternionChannel() const;
	[[nodiscard]] QVector<ModelPoseCurveKey> shownKeys() const;
	void convertRotation();
};
} // namespace slopstudio
