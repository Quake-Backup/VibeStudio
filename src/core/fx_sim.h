#pragma once

// Deterministic, scrubbable 3D visual-effects simulation engine.
//
// Evaluates an FxDefinition at any point in time `timeSeconds` with a seeded
// PRNG per (seed, stage, particle), so scrubbing backwards/forwards, pausing,
// stepping frames, real-time playback and headless CLI rendering produce
// identical, jump-free 3D results.

#include "core/fx_model.h"

#include <QHash>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QVector3D>

#include <functional>

namespace slopstudio {

enum class FxEmitterMotion {
	Stationary,
	Projectile,
	Orbit,
	Bounce,
};

[[nodiscard]] QString fxEmitterMotionId(FxEmitterMotion motion);
[[nodiscard]] QString fxEmitterMotionDisplayName(FxEmitterMotion motion);
[[nodiscard]] bool fxEmitterMotionFromId(const QString& id, FxEmitterMotion* out);
[[nodiscard]] QVector<FxEmitterMotion> fxEmitterMotions();

// Procedural fallback shape index matching fx_stage.frag (mode.y).
enum class FxProceduralShape : int {
	SampledTexture = 0,
	RadialGlow = 1,
	SmokePuff = 2,
	HotSpark = 3,
	ShockwaveRing = 4,
	EnergyBeam = 5,
	ScorchDecal = 6,
	LightningBolt = 7,
};

struct FxBillboardInstance {
	int stageIndex = -1;
	QVector3D position;
	QVector3D velocity;
	QVector3D normal {0.0f, 0.0f, 1.0f};
	float size = 8.0f;
	float aspect = 1.0f;
	float rotationDeg = 0.0f;
	FxColor color;
	QRectF uvRect {0.0, 0.0, 1.0, 1.0};
	FxBlendMode blend = FxBlendMode::Additive;
	FxOrientation orientation = FxOrientation::View;
	QString material;
	FxProceduralShape fallbackShape = FxProceduralShape::RadialGlow;
};

struct FxBeamInstance {
	int stageIndex = -1;
	QVector3D start;
	QVector3D end;
	float startWidth = 4.0f;
	float endWidth = 4.0f;
	FxColor colorStart;
	FxColor colorEnd;
	float tiling = 1.0f;
	FxBlendMode blend = FxBlendMode::Additive;
	QString material;
	FxProceduralShape fallbackShape = FxProceduralShape::EnergyBeam;
};

struct FxCylinderInstance {
	int stageIndex = -1;
	QVector3D start;
	QVector3D end;
	float startRadius = 8.0f;
	float endRadius = 24.0f;
	FxColor colorStart;
	FxColor colorEnd;
	FxBlendMode blend = FxBlendMode::Additive;
	QString material;
};

struct FxDecalInstance {
	int stageIndex = -1;
	QVector3D position;
	QVector3D normal {0.0f, 0.0f, 1.0f};
	float size = 48.0f;
	float rotationDeg = 0.0f;
	FxColor color;
	FxBlendMode blend = FxBlendMode::Alpha;
	QString material;
};

struct FxMeshInstance {
	int stageIndex = -1;
	QVector3D position;
	QVector3D rotationDeg;
	float scale = 1.0f;
	FxColor color;
	FxBlendMode blend = FxBlendMode::Opaque;
	QString model;
	QString material;
};

struct FxLightInstance {
	int stageIndex = -1;
	QVector3D position;
	float radius = 180.0f;
	FxColor color;
	float intensity = 1.0f;
	bool castsShadows = false;
};

struct FxSoundEvent {
	int stageIndex = -1;
	QString sound;
	double elapsed = 0.0;
	double duration = 1.0;
	double volume = 1.0;
	double pitch = 1.0;
};

struct FxSimulationOptions {
	double time = 0.0;
	quint32 seed = 1337;
	FxEmitterMotion motion = FxEmitterMotion::Stationary;
	// Isolate one stage (0-based), or -1 for all enabled stages.
	int soloStage = -1;
	// Per-stage runtime mute overrides (empty = honor stage.enabled).
	QVector<bool> mutedStages;
	bool loop = true;
	// Optional resolver for referenced sub-effects (e.g. Doom 3 `.fx` -> `.prt`).
	std::function<const FxDefinition*(const QString& name)> resolveSubEffect;
};

struct FxFrameState {
	double evaluatedTime = 0.0;
	double cycleSeconds = 2.0;
	QVector3D emitterPosition {0.0f, 0.0f, 0.0f};
	QVector3D emitterVelocity {0.0f, 0.0f, 0.0f};
	QVector<FxBillboardInstance> billboards;
	QVector<FxBeamInstance> beams;
	QVector<FxCylinderInstance> cylinders;
	QVector<FxDecalInstance> decals;
	QVector<FxMeshInstance> meshes;
	QVector<FxLightInstance> lights;
	QVector<FxSoundEvent> activeSounds;
	QVector3D cameraShakeOffset {0.0f, 0.0f, 0.0f};
	FxColor screenFlash {0.0f, 0.0f, 0.0f, 0.0f};
	QVector3D boundsMin {-32.0f, -32.0f, 0.0f};
	QVector3D boundsMax {32.0f, 32.0f, 64.0f};
	bool hasBounds = false;
	int activeParticleCount = 0;
	int activeStageCount = 0;
};

// Evaluates the deterministic emitter trajectory at time `t` over `cycle`.
[[nodiscard]] QVector3D evaluateFxEmitterPosition(FxEmitterMotion motion, double t, double cycle);

// Simulates `definition` at `options.time` and returns all active 3D render primitives.
[[nodiscard]] FxFrameState simulateFxFrame(const FxDefinition& definition, const FxSimulationOptions& options);

} // namespace slopstudio
