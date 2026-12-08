#pragma once

// Interactive multi-stage FX timeline and scrubber.
// Displays each stage's [delay .. end] bar, allows scrubbing the playhead in
// real time, clicking to select a stage, dragging bars to edit delay/duration,
// and toggling per-stage Solo or Mute directly.

#include "core/fx_model.h"

#include <QVector>
#include <QWidget>

namespace slopstudio {

class FxTimelineView final : public QWidget {
	Q_OBJECT

public:
	explicit FxTimelineView(QWidget* parent = nullptr);

	void setDefinition(const FxDefinition& definition);
	void clearDefinition();
	void setTime(double seconds);
	[[nodiscard]] double time() const { return m_time; }
	void setSelectedStage(int stageIndex);
	[[nodiscard]] int selectedStage() const { return m_selectedStage; }
	void setSoloStage(int stageIndex);
	[[nodiscard]] int soloStage() const { return m_soloStage; }
	void setMutedStages(const QVector<bool>& muted);
	[[nodiscard]] const QVector<bool>& mutedStages() const { return m_muted; }

	[[nodiscard]] QSize sizeHint() const override;
	[[nodiscard]] QSize minimumSizeHint() const override;

Q_SIGNALS:
	void scrubRequested(double seconds);
	void stageSelected(int stageIndex);
	void soloStageToggled(int stageIndex);
	void muteStageToggled(int stageIndex);
	void stageTimingEdited(int stageIndex, double newDelay, double newDuration);

protected:
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;

private:
	[[nodiscard]] int headerWidth() const { return 184; }
	[[nodiscard]] int rulerHeight() const { return 22; }
	[[nodiscard]] int rowHeight() const { return 24; }
	[[nodiscard]] double timeForX(double x) const;
	[[nodiscard]] double xForTime(double seconds) const;
	[[nodiscard]] int rowAtY(int y) const;
	[[nodiscard]] QRectF barRectForRow(int row) const;
	[[nodiscard]] QRect soloButtonRect(int row) const;
	[[nodiscard]] QRect muteButtonRect(int row) const;

	FxDefinition m_definition;
	bool m_hasDefinition = false;
	double m_cycle = 2.0;
	double m_time = 0.0;
	int m_selectedStage = -1;
	int m_soloStage = -1;
	QVector<bool> m_muted;

	enum class DragMode { None, Scrub, MoveBar, ResizeBar };
	DragMode m_drag = DragMode::None;
	int m_dragRow = -1;
	double m_dragStartX = 0.0;
	double m_origDelay = 0.0;
	double m_origDuration = 1.0;
	double m_previewDelay = 0.0;
	double m_previewDuration = 1.0;
};

} // namespace slopstudio
