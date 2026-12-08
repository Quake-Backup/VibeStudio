#pragma once

// Real-time 3D GPU renderer for Effects Studio (Vulkan & OpenGL via
// core/render_device.h and GpuProgram::FxStage + GpuProgram::ModelWire).
//
// Draws the 3D studio stage (floor grid, optional impact wall / pedestal),
// dynamic FX point lights, lit 3D models/debris, projected surface decals,
// depth-sorted alpha particles/smoke, HDR additive sparks/beams/ribbons/
// electricity/shockwaves, and optional 3D debug gizmos.

#include "core/fx_model.h"
#include "core/fx_sim.h"
#include "core/model_mesh.h"

#include <QColor>
#include <QHash>
#include <QImage>
#include <QSize>
#include <QString>
#include <QVector>
#include <QVector3D>

#include <atomic>
#include <functional>
#include <memory>

namespace slopstudio {

class PackageArchiveReader;

enum class FxStageBackdrop {
	GridFloor,
	ImpactWall,
	Pedestal,
	DarkVoid,
};

[[nodiscard]] QString fxStageBackdropId(FxStageBackdrop backdrop);
[[nodiscard]] QString fxStageBackdropDisplayName(FxStageBackdrop backdrop);
[[nodiscard]] bool fxStageBackdropFromId(const QString& id, FxStageBackdrop* out);
[[nodiscard]] QVector<FxStageBackdrop> fxStageBackdrops();

// Resolved textures and models from an open package (plus base packages).
struct FxAssetBundle {
	// Keyed by lower-case material reference -> decoded straight ARGB QImage.
	QHash<QString, QImage> textures;
	// Keyed by lower-case model path -> decoded ModelMesh (first frame used).
	QHash<QString, ModelMesh> models;
	// Keyed by lower-case reference -> status ("found", "base", "procedural").
	QHash<QString, QString> statuses;
};

// Resolves referenced textures and 3D models of `definition` against `reader`
// (may be null for standalone/template previews).
[[nodiscard]] FxAssetBundle resolveFxAssets(const FxDefinition& definition, const PackageArchiveReader* reader,
	const std::function<bool()>& cancelled = {});

struct FxRenderOptions {
	QSize size {640, 400};
	double time = 0.0;
	quint32 seed = 1337;
	// Orbit camera in degrees and world units.
	double yaw = 38.0;
	double pitch = 19.0;
	double distance = 120.0;
	QVector3D target {0.0f, 0.0f, 20.0f};
	double fieldOfView = 55.0;

	FxEmitterMotion motion = FxEmitterMotion::Stationary;
	FxStageBackdrop backdrop = FxStageBackdrop::GridFloor;
	bool showGrid = true;
	bool showBounds = false;
	bool showEmitterGizmo = true;
	bool applyCameraShake = true;
	bool loop = true;
	int soloStage = -1;
	QVector<bool> mutedStages;
	std::function<const FxDefinition*(const QString& name)> resolveSubEffect;
	const std::atomic_bool* cancelFlag = nullptr;
};

struct FxRenderResult {
	QImage image;
	FxFrameState frameState;
	int drawCalls = 0;
	double milliseconds = 0.0;
	bool cancelled = false;
	QString renderer;
	QString error;
	QString errorDetail;
};

[[nodiscard]] FxRenderResult renderFxFrame(const FxDefinition& definition, const FxAssetBundle* assets,
	const FxRenderOptions& options, const std::function<bool()>& cancelled = {});

// Renders a multi-frame animation contact sheet across one effect cycle.
[[nodiscard]] FxRenderResult renderFxContactSheet(const FxDefinition& definition, const FxAssetBundle* assets,
	const FxRenderOptions& options, int frameCount, const std::function<bool()>& cancelled = {});

} // namespace slopstudio
