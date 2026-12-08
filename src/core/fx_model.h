#pragma once

// Unified data model for idTech 3 and idTech 4 visual effects systems:
// - Doom 3 FX declarations (`fx/*.fx`: `fx <name> { ... }`)
// - Doom 3 particle declarations (`particles/*.prt`: `particle <name> { ... }`)
// - Quake 4 / OpenQ4 BSE effects (`effects/*.fx`: `effect <name> { segment ... }`)
// - Raven idTech 3 EFX (`effects/**/*.efx`: Jedi Knight II/Academy, SoF2, Elite Force)
// - Call of Duty idTech 3 EFX (`fx/**/*.efx`: CoD 1 / UO / CoD 2)
// - Later idTech 3 particle systems (`scripts/**/*.particle`: Tremulous / Unvanquished)
//
// Behaviour references (studied for format layout and engine semantics; all
// code is SlopStudio's own):
// - id Software DOOM-3 GPL source (neo/framework/DeclFX.h/.cpp,
//   neo/framework/DeclParticle.h/.cpp, neo/game/EntityFx.cpp)
// - OpenJK GPL-2.0 source (code/cgame/FxParsing.cpp, FxTemplate.cpp, FxPrimitives.cpp)
// - Quake 4 SDK / OpenQ4 BSE declaration layout (`rvDeclEffect`, segments, envelopes)
// - Tremulous / Unvanquished GPL particle script syntax (`particleSystem`/`ejector`)
// See docs/CREDITS.md for links and licensing details.

#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QVector3D>

namespace slopstudio {

enum class FxSystem {
	Unknown,
	Doom3Fx,
	Doom3Particle,
	Quake4Bse,
	RavenEfx,
	CodEfx,
	IdTech3Particle,
};

[[nodiscard]] QString fxSystemId(FxSystem system);
[[nodiscard]] QString fxSystemDisplayName(FxSystem system);
[[nodiscard]] QString fxSystemShortTag(FxSystem system);
[[nodiscard]] QString fxSystemDefaultExtension(FxSystem system);
[[nodiscard]] QString fxSystemDefaultFolder(FxSystem system);
[[nodiscard]] bool fxSystemFromId(const QString& id, FxSystem* out);
[[nodiscard]] QVector<FxSystem> fxSystems();

enum class FxStageKind {
	Particle,
	OrientedSprite,
	Line,
	Tail,
	Trail,
	Cylinder,
	Electricity,
	Light,
	Decal,
	Model,
	Sound,
	CameraShake,
	ScreenFlash,
	SubEffect,
};

[[nodiscard]] QString fxStageKindId(FxStageKind kind);
[[nodiscard]] QString fxStageKindDisplayName(FxStageKind kind);
[[nodiscard]] bool fxStageKindFromId(const QString& id, FxStageKind* out);
[[nodiscard]] QVector<FxStageKind> fxStageKinds();
[[nodiscard]] bool fxStageKindIsVisual(FxStageKind kind);

enum class FxEmissionMode {
	Single,
	Burst,
	Continuous,
	Trail,
};

[[nodiscard]] QString fxEmissionModeId(FxEmissionMode mode);
[[nodiscard]] QString fxEmissionModeDisplayName(FxEmissionMode mode);
[[nodiscard]] bool fxEmissionModeFromId(const QString& id, FxEmissionMode* out);

enum class FxBlendMode {
	Additive,
	Alpha,
	Multiply,
	Opaque,
	Screen,
};

[[nodiscard]] QString fxBlendModeId(FxBlendMode mode);
[[nodiscard]] QString fxBlendModeDisplayName(FxBlendMode mode);
[[nodiscard]] bool fxBlendModeFromId(const QString& id, FxBlendMode* out);

enum class FxOrientation {
	View,
	Aimed,
	Oriented,
	AxisX,
	AxisY,
	AxisZ,
	DecalSurface,
	BeamCamera,
};

[[nodiscard]] QString fxOrientationId(FxOrientation orientation);
[[nodiscard]] QString fxOrientationDisplayName(FxOrientation orientation);
[[nodiscard]] bool fxOrientationFromId(const QString& id, FxOrientation* out);

enum class FxDistributionShape {
	Point,
	Box,
	Sphere,
	Cylinder,
	Ring,
	Line,
	Spiral,
};

[[nodiscard]] QString fxDistributionShapeId(FxDistributionShape shape);
[[nodiscard]] QString fxDistributionShapeDisplayName(FxDistributionShape shape);
[[nodiscard]] bool fxDistributionShapeFromId(const QString& id, FxDistributionShape* out);

enum class FxDirectionMode {
	Cone,
	Outward,
	VelocityRange,
	Directional,
};

[[nodiscard]] QString fxDirectionModeId(FxDirectionMode mode);
[[nodiscard]] QString fxDirectionModeDisplayName(FxDirectionMode mode);
[[nodiscard]] bool fxDirectionModeFromId(const QString& id, FxDirectionMode* out);

enum class FxCurveKind {
	Linear,
	Constant,
	EaseIn,
	EaseOut,
	Bell,
	Decay,
	Spike,
	Wave,
	Random,
};

[[nodiscard]] QString fxCurveKindId(FxCurveKind curve);
[[nodiscard]] QString fxCurveKindDisplayName(FxCurveKind curve);
[[nodiscard]] bool fxCurveKindFromId(const QString& id, FxCurveKind* out);
[[nodiscard]] double evaluateFxCurve(FxCurveKind curve, double t, double seedUnit = 0.5);

enum class FxCustomPath {
	None,
	Helix,
	Orbit,
	Flies,
	Drip,
};

[[nodiscard]] QString fxCustomPathId(FxCustomPath path);
[[nodiscard]] QString fxCustomPathDisplayName(FxCustomPath path);
[[nodiscard]] bool fxCustomPathFromId(const QString& id, FxCustomPath* out);

struct FxRange {
	double min = 0.0;
	double max = 0.0;

	static constexpr FxRange uniform(double value) { return {value, value}; }
	[[nodiscard]] bool isRange() const { return min != max; }
	[[nodiscard]] double lerp(double u) const { return min + (max - min) * u; }
};

struct FxVec3Range {
	QVector3D min {0.0f, 0.0f, 0.0f};
	QVector3D max {0.0f, 0.0f, 0.0f};

	static FxVec3Range uniform(const QVector3D& value) { return {value, value}; }
	[[nodiscard]] bool isRange() const { return min != max; }
};

struct FxColor {
	float r = 1.0f;
	float g = 1.0f;
	float b = 1.0f;
	float a = 1.0f;

	[[nodiscard]] QColor toQColor() const;
	static FxColor fromQColor(const QColor& color);
};

struct FxScalarEnvelope {
	FxRange start = FxRange::uniform(1.0);
	FxRange end = FxRange::uniform(1.0);
	FxCurveKind curve = FxCurveKind::Linear;
};

struct FxColorEnvelope {
	FxColor startMin {1.0f, 1.0f, 1.0f, 1.0f};
	FxColor startMax {1.0f, 1.0f, 1.0f, 1.0f};
	FxColor endMin {1.0f, 1.0f, 1.0f, 0.0f};
	FxColor endMax {1.0f, 1.0f, 1.0f, 0.0f};
	FxCurveKind curve = FxCurveKind::Linear;
};

enum class FxDiagnosticSeverity {
	Error,
	Warning,
	Info,
};

struct FxDiagnostic {
	FxDiagnosticSeverity severity = FxDiagnosticSeverity::Warning;
	QString code;
	QString message;
	int line = 0;
	int stageIndex = -1;
};

struct FxExtraProperty {
	QString key;
	QString value;
};

struct FxStage {
	QString name;
	FxStageKind kind = FxStageKind::Particle;
	FxEmissionMode emissionMode = FxEmissionMode::Burst;
	bool enabled = true;
	int sourceLine = 0;
	qsizetype startOffset = 0;
	qsizetype endOffset = 0;

	// Timing (always stored in seconds internally; Raven/CoD .efx converts ms <-> s at parse/serialize).
	FxRange delay = FxRange::uniform(0.0);
	FxRange duration = FxRange::uniform(1.0);
	FxRange life = FxRange::uniform(0.8);
	double restart = 0.0;
	double cycles = 1.0; // 0 = infinite loop
	double bunching = 1.0; // Doom 3 particle bunching 0..1
	FxRange count = FxRange::uniform(16.0);
	FxRange rate = FxRange::uniform(20.0);

	// Appearance & assets.
	QString material;
	QStringList secondaryMaterials;
	QString model;
	QString sound;
	QString subEffect;
	FxBlendMode blend = FxBlendMode::Additive;
	FxOrientation orientation = FxOrientation::View;
	int animFrames = 0;
	double animRate = 0.0;
	double tiling = 1.0;
	bool noShadows = false;
	bool useEntityColor = false;

	// Distribution & placement.
	FxDistributionShape distribution = FxDistributionShape::Point;
	QVector3D distributionSize {0.0f, 0.0f, 0.0f};
	double ringFraction = 0.0;
	bool distributionSurface = false;
	FxVec3Range offset;
	QVector3D origin2 {0.0f, 0.0f, 64.0f}; // endpoint for Line / Cylinder / Electricity
	QVector3D axis {0.0f, 0.0f, 1.0f};
	QVector3D angle {0.0f, 0.0f, 0.0f};

	// Motion & physics.
	FxDirectionMode directionMode = FxDirectionMode::Cone;
	double coneAngle = 35.0; // degrees
	double outwardBias = 0.0;
	FxRange speed = FxRange::uniform(80.0);
	FxVec3Range velocity {QVector3D(-40.0f, -40.0f, 40.0f), QVector3D(40.0f, 40.0f, 120.0f)};
	QVector3D acceleration {0.0f, 0.0f, 0.0f};
	FxRange gravity = FxRange::uniform(0.0); // positive pulls downward in preview (-Z)
	double drag = 0.0;
	double bounce = 0.0;
	FxRange rotation = {0.0, 360.0};
	FxRange rotationSpeed = {-60.0, 60.0};
	FxCustomPath customPath = FxCustomPath::None;
	double pathRadius = 24.0;
	double pathSpeed = 2.5;
	double deviation = 12.0; // Electricity midpoint jitter amplitude
	int forks = 2;
	double jitterRate = 18.0; // Electricity re-seed Hz

	// Over-life envelopes.
	FxScalarEnvelope size {FxRange::uniform(8.0), FxRange::uniform(2.0), FxCurveKind::Linear};
	FxScalarEnvelope aspect {FxRange::uniform(1.0), FxRange::uniform(1.0), FxCurveKind::Constant};
	FxScalarEnvelope length {FxRange::uniform(32.0), FxRange::uniform(8.0), FxCurveKind::Linear};
	FxColorEnvelope color;
	FxScalarEnvelope alpha {FxRange::uniform(1.0), FxRange::uniform(0.0), FxCurveKind::Linear};
	double fadeIn = 0.1; // normalized 0..1 of particle life, or seconds for D3 fx action
	double fadeOut = 0.35;
	FxScalarEnvelope lightRadius {FxRange::uniform(180.0), FxRange::uniform(0.0), FxCurveKind::Linear};
	double shakeAmplitude = 6.0;
	double shakeDistance = 512.0;
	double volume = 1.0;
	FxRange pitchShift = FxRange::uniform(1.0);

	// Behaviour flags & triggers.
	bool locked = false;
	bool usePhysics = false;
	bool relative = false;
	bool persist = false;
	bool trackOrigin = false;
	bool killOnImpact = false;
	QString fireSibling;

	QVector<FxExtraProperty> extraProperties;

	[[nodiscard]] double effectiveEndTime() const;
};

struct FxDefinition {
	QString name;
	FxSystem system = FxSystem::Unknown;
	QString sourcePath;
	int startLine = 0;
	int endLine = 0;
	qsizetype startOffset = 0;
	qsizetype endOffset = 0;

	// Effect-level metadata.
	QString bindTo; // Doom 3 FX joint
	double boundRadius = 64.0; // Quake 4 BSE `size`
	double cutOffDistance = 0.0; // Quake 4 BSE `cutOffDistance`, Raven `cullrange`
	double repeatDelay = 0.0; // Raven/CoD `repeatDelay` (seconds)
	double depthHack = 0.0; // Doom 3 `.prt` `depthHack`

	QVector<FxStage> stages;
	QVector<FxDiagnostic> diagnostics;

	[[nodiscard]] bool isValid() const { return !name.isEmpty() && system != FxSystem::Unknown; }
	[[nodiscard]] double estimatedCycleSeconds() const;
	[[nodiscard]] QStringList referencedMaterials() const;
	[[nodiscard]] QStringList referencedModels() const;
	[[nodiscard]] QStringList referencedSounds() const;
	[[nodiscard]] QStringList referencedSubEffects() const;
	[[nodiscard]] int errorCount() const;
	[[nodiscard]] int warningCount() const;
};

struct FxDocument {
	QString sourcePath;
	QString text;
	FxSystem system = FxSystem::Unknown;
	QVector<FxDefinition> effects;
	QVector<FxDiagnostic> diagnostics;

	[[nodiscard]] int indexOf(const QString& name) const;
	[[nodiscard]] const FxDefinition* find(const QString& name) const;
};

[[nodiscard]] bool isValidFxName(const QString& name, FxSystem system);
[[nodiscard]] QString fxCanonicalName(const QString& name);
[[nodiscard]] QJsonObject fxDefinitionJson(const FxDefinition& definition);
[[nodiscard]] QJsonObject fxStageJson(const FxStage& stage);
[[nodiscard]] QJsonObject fxDiagnosticJson(const FxDiagnostic& diagnostic);

// Creates a sensible default stage of `kind` for adding via node graph or CLI.
[[nodiscard]] FxStage makeDefaultFxStage(FxStageKind kind, int stageNumber = 1);

} // namespace slopstudio
