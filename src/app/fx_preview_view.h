#pragma once

// Real-time 3D GPU preview viewport for Effects Studio.
// Runs core/fx_render.h asynchronously on a dedicated MaterialTaskLane so
// 60 FPS playback, scrubbing and camera orbiting never stall the GUI thread.

#include "app/viewport_mouse_grab.h"
#include "core/fx_model.h"
#include "core/fx_render.h"
#include "core/fx_sim.h"

#include <QElapsedTimer>
#include <QImage>
#include <QPoint>
#include <QWidget>

#include <functional>
#include <memory>

class QTimer;

namespace slopstudio {

class MaterialTaskLane;

class FxPreviewView final : public QWidget {
	Q_OBJECT

public:
	explicit FxPreviewView(QWidget* parent = nullptr);
	~FxPreviewView() override;

	void setEffect(const FxDefinition& definition, std::shared_ptr<const FxAssetBundle> assets,
		std::function<const FxDefinition*(const QString&)> subEffectResolver = {});
	void clearEffect(const QString& message);
	[[nodiscard]] bool hasEffect() const { return m_hasEffect; }
	[[nodiscard]] const FxDefinition& definition() const { return m_definition; }

	void setPlaying(bool playing);
	[[nodiscard]] bool isPlaying() const { return m_playing; }
	void setLoop(bool loop);
	[[nodiscard]] bool loop() const { return m_loop; }
	void setTime(double seconds);
	[[nodiscard]] double time() const;
	void setSpeed(double speed);
	[[nodiscard]] double speed() const { return m_speed; }
	void restart();
	void stepTime(double deltaSeconds);

	void setEmitterMotion(FxEmitterMotion motion);
	[[nodiscard]] FxEmitterMotion emitterMotion() const { return m_options.motion; }
	void setBackdrop(FxStageBackdrop backdrop);
	[[nodiscard]] FxStageBackdrop backdrop() const { return m_options.backdrop; }
	void setShowGrid(bool show);
	[[nodiscard]] bool showGrid() const { return m_options.showGrid; }
	void setShowBounds(bool show);
	[[nodiscard]] bool showBounds() const { return m_options.showBounds; }
	void setSoloStage(int stage);
	[[nodiscard]] int soloStage() const { return m_options.soloStage; }
	void setMutedStages(const QVector<bool>& muted);
	void setReducedMotion(bool reduced);

	void resetCamera();
	void setCameraPreset(double yaw, double pitch, double distance, const QVector3D& target = {0.0f, 0.0f, 24.0f});
	[[nodiscard]] FxRenderOptions currentRenderOptions() const;
	[[nodiscard]] bool isMouseGrabbed() const { return m_mouseGrab.active(); }
	[[nodiscard]] ViewportMouseGrab::Mode mouseGrabMode() const { return m_mouseGrab.mode(); }
	[[nodiscard]] QImage lastImage() const { return m_image; }
	[[nodiscard]] const FxRenderResult& lastResult() const { return m_result; }
	[[nodiscard]] bool renderPending() const;
	// Synchronously renders the current frame (used for tests / screenshots / export).
	FxRenderResult renderNow(const QSize& size = QSize());
	void resetRendering();

Q_SIGNALS:
	void timeChanged(double seconds);
	void playingChanged(bool playing);
	void frameRendered();
	void cameraChanged();

protected:
	void paintEvent(QPaintEvent* event) override;
	void resizeEvent(QResizeEvent* event) override;
	void showEvent(QShowEvent* event) override;
	void hideEvent(QHideEvent* event) override;
	void focusOutEvent(QFocusEvent* event) override;
	bool event(QEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void mouseDoubleClickEvent(QMouseEvent* event) override;
	void wheelEvent(QWheelEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void changeEvent(QEvent* event) override;

private:
	void tick();
	void requestRender(bool supersede);
	void restartClock();
	void cancelInteraction();
	void refreshAccessibleDescription();

	FxDefinition m_definition;
	std::shared_ptr<const FxAssetBundle> m_assets;
	std::function<const FxDefinition*(const QString&)> m_subResolver;
	bool m_hasEffect = false;
	QString m_message;
	FxRenderOptions m_options;

	double m_time = 0.0;
	double m_clockBase = 0.0;
	double m_speed = 1.0;
	bool m_playing = false;
	bool m_loop = true;
	bool m_reducedMotion = false;
	QElapsedTimer m_clock;
	QTimer* m_timer = nullptr;

	MaterialTaskLane* m_lane = nullptr;
	QImage m_image;
	FxRenderResult m_result;
	double m_playScale = 1.0;
	bool m_dirty = false;
	quint64 m_renderGeneration = 0;

	ViewportMouseGrab m_mouseGrab;
	Qt::MouseButton m_dragButton = Qt::NoButton;
	bool m_orbiting = false;
	bool m_panning = false;
};

} // namespace slopstudio
