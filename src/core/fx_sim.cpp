#include "core/fx_sim.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace slopstudio {

namespace {

constexpr int kMaxParticlesPerStage = 384;
constexpr double kPi = std::numbers::pi;

// Deterministic SplitMix-inspired hash -> [0, 1).
quint32 hashU32(quint32 x)
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}

double randUnit(quint32 seed, quint32 a, quint32 b, quint32 c)
{
	const quint32 h = hashU32(seed ^ hashU32(a * 0x9e3779b1u + b * 0x85ebca77u + c * 0xc2b2ae3du));
	return static_cast<double>(h & 0x00ffffffu) / static_cast<double>(0x01000000u);
}

double randRange(const FxRange& r, quint32 seed, quint32 a, quint32 b, quint32 c)
{
	return r.lerp(randUnit(seed, a, b, c));
}

QVector3D randVec3(const FxVec3Range& r, quint32 seed, quint32 a, quint32 b, quint32 c)
{
	const float x = r.min.x() + (r.max.x() - r.min.x()) * static_cast<float>(randUnit(seed, a, b, c));
	const float y = r.min.y() + (r.max.y() - r.min.y()) * static_cast<float>(randUnit(seed, a, b, c + 17u));
	const float z = r.min.z() + (r.max.z() - r.min.z()) * static_cast<float>(randUnit(seed, a, b, c + 31u));
	return {x, y, z};
}

FxColor lerpColor(const FxColor& a, const FxColor& b, float t)
{
	return {
		a.r + (b.r - a.r) * t,
		a.g + (b.g - a.g) * t,
		a.b + (b.b - a.b) * t,
		a.a + (b.a - a.a) * t,
	};
}

void expandBounds(FxFrameState& state, const QVector3D& p, float pad = 0.0f)
{
	const QVector3D lo(p.x() - pad, p.y() - pad, p.z() - pad);
	const QVector3D hi(p.x() + pad, p.y() + pad, p.z() + pad);
	if (!state.hasBounds) {
		state.boundsMin = lo;
		state.boundsMax = hi;
		state.hasBounds = true;
		return;
	}
	state.boundsMin.setX(std::min(state.boundsMin.x(), lo.x()));
	state.boundsMin.setY(std::min(state.boundsMin.y(), lo.y()));
	state.boundsMin.setZ(std::min(state.boundsMin.z(), lo.z()));
	state.boundsMax.setX(std::max(state.boundsMax.x(), hi.x()));
	state.boundsMax.setY(std::max(state.boundsMax.y(), hi.y()));
	state.boundsMax.setZ(std::max(state.boundsMax.z(), hi.z()));
}

FxProceduralShape inferProceduralShape(const FxStage& stage)
{
	const QString lower = (stage.material + QLatin1Char(' ') + stage.name).toLower();
	if (stage.kind == FxStageKind::Decal) {
		return FxProceduralShape::ScorchDecal;
	}
	if (stage.kind == FxStageKind::Electricity) {
		return FxProceduralShape::LightningBolt;
	}
	if (stage.kind == FxStageKind::Line || stage.kind == FxStageKind::Trail) {
		return FxProceduralShape::EnergyBeam;
	}
	if (stage.kind == FxStageKind::OrientedSprite || lower.contains(QStringLiteral("ring")) || lower.contains(QStringLiteral("shock"))
		|| lower.contains(QStringLiteral("wave"))) {
		return FxProceduralShape::ShockwaveRing;
	}
	if (stage.blend == FxBlendMode::Alpha || lower.contains(QStringLiteral("smoke")) || lower.contains(QStringLiteral("cloud"))
		|| lower.contains(QStringLiteral("dust")) || lower.contains(QStringLiteral("steam"))) {
		return FxProceduralShape::SmokePuff;
	}
	if (stage.kind == FxStageKind::Tail || lower.contains(QStringLiteral("spark")) || lower.contains(QStringLiteral("ember"))) {
		return FxProceduralShape::HotSpark;
	}
	return FxProceduralShape::RadialGlow;
}

QVector3D sampleDistribution(const FxStage& stage, quint32 seed, quint32 stageId, quint32 particleId)
{
	const double u1 = randUnit(seed, stageId, particleId, 101u);
	const double u2 = randUnit(seed, stageId, particleId, 102u);
	const double u3 = randUnit(seed, stageId, particleId, 103u);
	const QVector3D ext = stage.distributionSize;

	switch (stage.distribution) {
	case FxDistributionShape::Point:
		return {};
	case FxDistributionShape::Box:
		return {
			static_cast<float>((u1 * 2.0 - 1.0) * ext.x()),
			static_cast<float>((u2 * 2.0 - 1.0) * ext.y()),
			static_cast<float>((u3 * 2.0 - 1.0) * ext.z()),
		};
	case FxDistributionShape::Sphere: {
		const double theta = u1 * 2.0 * kPi;
		const double z = u2 * 2.0 - 1.0;
		const double r = stage.distributionSurface ? 1.0 : std::cbrt(u3);
		const double xy = std::sqrt(std::max(0.0, 1.0 - z * z));
		return {
			static_cast<float>(r * xy * std::cos(theta) * ext.x()),
			static_cast<float>(r * xy * std::sin(theta) * ext.y()),
			static_cast<float>(r * z * ext.z()),
		};
	}
	case FxDistributionShape::Cylinder: {
		const double theta = u1 * 2.0 * kPi;
		const double r = stage.ringFraction > 0.0 ? (stage.ringFraction + (1.0 - stage.ringFraction) * std::sqrt(u2)) : std::sqrt(u2);
		return {
			static_cast<float>(r * std::cos(theta) * ext.x()),
			static_cast<float>(r * std::sin(theta) * ext.y()),
			static_cast<float>((u3 * 2.0 - 1.0) * ext.z()),
		};
	}
	case FxDistributionShape::Ring: {
		const double theta = u1 * 2.0 * kPi;
		const float rx = ext.x() > 0.0f ? ext.x() : 16.0f;
		const float ry = ext.y() > 0.0f ? ext.y() : rx;
		return {static_cast<float>(std::cos(theta) * rx), static_cast<float>(std::sin(theta) * ry), 0.0f};
	}
	case FxDistributionShape::Line:
		return (stage.origin2 - stage.offset.min) * static_cast<float>(u1);
	case FxDistributionShape::Spiral: {
		const double turns = 3.0 * u1 * 2.0 * kPi;
		const float r = static_cast<float>(u1) * (ext.x() > 0.0f ? ext.x() : 20.0f);
		return {static_cast<float>(std::cos(turns) * r), static_cast<float>(std::sin(turns) * r), static_cast<float>(u1 * ext.z())};
	}
	}
	return {};
}

QVector3D sampleVelocity(const FxStage& stage, const QVector3D& spawnOffset, quint32 seed, quint32 stageId, quint32 particleId)
{
	if (stage.directionMode == FxDirectionMode::VelocityRange) {
		return randVec3(stage.velocity, seed, stageId, particleId, 201u);
	}
	const float speed = static_cast<float>(randRange(stage.speed, seed, stageId, particleId, 205u));
	if (stage.directionMode == FxDirectionMode::Outward) {
		QVector3D dir = spawnOffset;
		if (dir.lengthSquared() < 1e-4f) {
			const double theta = randUnit(seed, stageId, particleId, 206u) * 2.0 * kPi;
			const double z = randUnit(seed, stageId, particleId, 207u) * 2.0 - 1.0;
			const double xy = std::sqrt(std::max(0.0, 1.0 - z * z));
			dir = {static_cast<float>(xy * std::cos(theta)), static_cast<float>(xy * std::sin(theta)), static_cast<float>(z)};
		} else {
			dir.normalize();
		}
		dir.setZ(dir.z() + static_cast<float>(stage.outwardBias));
		if (dir.lengthSquared() > 1e-6f) {
			dir.normalize();
		}
		return dir * speed;
	}
	QVector3D axis = stage.axis.lengthSquared() > 1e-4f ? stage.axis.normalized() : QVector3D(0.0f, 0.0f, 1.0f);
	if (stage.directionMode == FxDirectionMode::Directional || stage.coneAngle <= 0.1) {
		return axis * speed;
	}
	// Cone around `axis`.
	const double maxRad = std::clamp(stage.coneAngle, 0.0, 180.0) * (kPi / 180.0);
	const double cosTheta = 1.0 - randUnit(seed, stageId, particleId, 210u) * (1.0 - std::cos(maxRad));
	const double sinTheta = std::sqrt(std::max(0.0, 1.0 - cosTheta * cosTheta));
	const double phi = randUnit(seed, stageId, particleId, 211u) * 2.0 * kPi;

	const QVector3D up = std::abs(axis.z()) < 0.9f ? QVector3D(0.0f, 0.0f, 1.0f) : QVector3D(1.0f, 0.0f, 0.0f);
	const QVector3D tangent = QVector3D::crossProduct(up, axis).normalized();
	const QVector3D bitangent = QVector3D::crossProduct(axis, tangent);
	const QVector3D dir = (axis * static_cast<float>(cosTheta) + tangent * static_cast<float>(sinTheta * std::cos(phi))
		+ bitangent * static_cast<float>(sinTheta * std::sin(phi)))
							  .normalized();
	return dir * speed;
}

void integratePhysics(const FxStage& stage, const QVector3D& origin, const QVector3D& initialVel, double age,
	quint32 seed, quint32 stageId, quint32 particleId, QVector3D& outPos, QVector3D& outVel)
{
	const float gravZ = -static_cast<float>(randRange(stage.gravity, seed, stageId, particleId, 301u));
	const QVector3D accel = stage.acceleration + QVector3D(0.0f, 0.0f, gravZ);

	if (stage.customPath != FxCustomPath::None) {
		const double phase = randUnit(seed, stageId, particleId, 310u) * 2.0 * kPi;
		const double omega = stage.pathSpeed * 2.0 * kPi;
		const float r = static_cast<float>(stage.pathRadius) * (0.45f + 0.55f * static_cast<float>(randUnit(seed, stageId, particleId, 311u)));
		if (stage.customPath == FxCustomPath::Helix) {
			const double ang = phase + age * omega;
			outPos = origin + initialVel * static_cast<float>(age)
				+ QVector3D(static_cast<float>(std::cos(ang)) * r, static_cast<float>(std::sin(ang)) * r, 0.0f);
			outVel = initialVel + QVector3D(-static_cast<float>(std::sin(ang) * omega) * r, static_cast<float>(std::cos(ang) * omega) * r, 0.0f);
			return;
		}
		if (stage.customPath == FxCustomPath::Orbit) {
			const double ang = phase + age * omega;
			const float height = static_cast<float>(std::sin(ang * 0.5 + phase) * r * 0.45);
			outPos = origin + QVector3D(static_cast<float>(std::cos(ang)) * r, static_cast<float>(std::sin(ang)) * r, height);
			outVel = QVector3D(-static_cast<float>(std::sin(ang)) * r, static_cast<float>(std::cos(ang)) * r, 0.0f);
			return;
		}
		if (stage.customPath == FxCustomPath::Flies) {
			const double a1 = phase + age * omega;
			const double a2 = phase * 1.7 - age * omega * 0.73;
			outPos = origin
				+ QVector3D(static_cast<float>(std::sin(a1) * r), static_cast<float>(std::cos(a2) * r),
					static_cast<float>(std::sin(a1 * 0.6 + a2 * 0.4) * r * 0.6));
			outVel = initialVel;
			return;
		}
		if (stage.customPath == FxCustomPath::Drip) {
			const float t = static_cast<float>(age);
			outPos = origin + QVector3D(0.0f, 0.0f, -0.5f * std::max(180.0f, std::abs(gravZ)) * t * t);
			outVel = {0.0f, 0.0f, -std::max(180.0f, std::abs(gravZ)) * t};
			if (outPos.z() < 0.0f) {
				outPos.setZ(0.0f);
			}
			return;
		}
	}

	// Step analytically or in bounded substeps when ground bounce is active.
	if (stage.usePhysics && stage.bounce > 0.01 && age > 0.0) {
		constexpr int kSteps = 14;
		const float dt = static_cast<float>(age / kSteps);
		QVector3D p = origin;
		QVector3D v = initialVel;
		const float dragFactor = std::max(0.0f, 1.0f - static_cast<float>(stage.drag) * dt);
		for (int step = 0; step < kSteps; ++step) {
			v = (v + accel * dt) * dragFactor;
			p += v * dt;
			if (p.z() < 0.5f && v.z() < 0.0f) {
				p.setZ(0.5f);
				v.setZ(-v.z() * static_cast<float>(stage.bounce));
				v.setX(v.x() * 0.78f);
				v.setY(v.y() * 0.78f);
			}
		}
		outPos = p;
		outVel = v;
		return;
	}

	const float t = static_cast<float>(age);
	const float damp = stage.drag > 1e-4 ? static_cast<float>((1.0 - std::exp(-stage.drag * age)) / stage.drag) : t;
	outPos = origin + initialVel * damp + 0.5f * accel * t * t;
	outVel = initialVel * static_cast<float>(std::exp(-stage.drag * age)) + accel * t;
	if (stage.usePhysics && outPos.z() < 0.5f) {
		outPos.setZ(0.5f);
		outVel.setZ(0.0f);
	}
}

void emitLightningArc(FxFrameState& state, const FxStage& stage, int stageIdx, const QVector3D& start, const QVector3D& end,
	float widthStart, float widthEnd, const FxColor& colStart, const FxColor& colEnd, quint32 jitterTick, quint32 seed)
{
	const int mainSegments = 12;
	QVector<QVector3D> pts;
	pts.reserve(mainSegments + 1);
	const QVector3D delta = end - start;
	const QVector3D dir = delta.lengthSquared() > 1e-4f ? delta.normalized() : QVector3D(0.0f, 0.0f, 1.0f);
	const QVector3D up = std::abs(dir.z()) < 0.9f ? QVector3D(0.0f, 0.0f, 1.0f) : QVector3D(1.0f, 0.0f, 0.0f);
	const QVector3D side1 = QVector3D::crossProduct(dir, up).normalized();
	const QVector3D side2 = QVector3D::crossProduct(dir, side1);

	for (int s = 0; s <= mainSegments; ++s) {
		const float f = static_cast<float>(s) / static_cast<float>(mainSegments);
		QVector3D p = start + delta * f;
		if (s > 0 && s < mainSegments) {
			const float envelope = std::sin(f * static_cast<float>(kPi));
			const float j1 = static_cast<float>(randUnit(seed, static_cast<quint32>(stageIdx), jitterTick, static_cast<quint32>(s * 2)) * 2.0 - 1.0);
			const float j2 = static_cast<float>(randUnit(seed, static_cast<quint32>(stageIdx), jitterTick, static_cast<quint32>(s * 2 + 1)) * 2.0 - 1.0);
			p += (side1 * j1 + side2 * j2) * static_cast<float>(stage.deviation) * envelope;
		}
		pts.push_back(p);
		expandBounds(state, p, widthStart);
	}

	for (int s = 0; s < mainSegments; ++s) {
		const float f0 = static_cast<float>(s) / static_cast<float>(mainSegments);
		const float f1 = static_cast<float>(s + 1) / static_cast<float>(mainSegments);
		FxBeamInstance seg;
		seg.stageIndex = stageIdx;
		seg.start = pts.at(s);
		seg.end = pts.at(s + 1);
		seg.startWidth = widthStart + (widthEnd - widthStart) * f0;
		seg.endWidth = widthStart + (widthEnd - widthStart) * f1;
		seg.colorStart = lerpColor(colStart, colEnd, f0);
		seg.colorEnd = lerpColor(colStart, colEnd, f1);
		seg.blend = stage.blend;
		seg.material = stage.material;
		seg.fallbackShape = FxProceduralShape::LightningBolt;
		state.beams.push_back(seg);
	}

	// Secondary jagged forks branching off main arc.
	const int forks = std::clamp(stage.forks, 0, 8);
	for (int fk = 0; fk < forks; ++fk) {
		const int anchorIdx = 2 + static_cast<int>(randUnit(seed, static_cast<quint32>(stageIdx), jitterTick, 700u + static_cast<quint32>(fk)) * (mainSegments - 4));
		QVector3D prev = pts.at(std::clamp(anchorIdx, 1, mainSegments - 1));
		const float forkLen = std::max(12.0f, delta.length() * 0.28f);
		const float a1 = static_cast<float>(randUnit(seed, static_cast<quint32>(stageIdx), jitterTick, 740u + static_cast<quint32>(fk)) * 2.0 - 1.0);
		const float a2 = static_cast<float>(randUnit(seed, static_cast<quint32>(stageIdx), jitterTick, 780u + static_cast<quint32>(fk)) * 2.0 - 1.0);
		const QVector3D forkDir = (dir * 0.65f + side1 * a1 + side2 * a2).normalized();
		const int forkSegs = 4;
		for (int fs = 1; fs <= forkSegs; ++fs) {
			const float ff = static_cast<float>(fs) / static_cast<float>(forkSegs);
			const float jx = static_cast<float>(randUnit(seed, static_cast<quint32>(stageIdx), jitterTick, 820u + static_cast<quint32>(fk * 10 + fs)) * 2.0 - 1.0);
			const float jy = static_cast<float>(randUnit(seed, static_cast<quint32>(stageIdx), jitterTick, 860u + static_cast<quint32>(fk * 10 + fs)) * 2.0 - 1.0);
			const QVector3D next = prev + (forkDir * (forkLen / forkSegs)) + (side1 * jx + side2 * jy) * static_cast<float>(stage.deviation * 0.45);
			FxBeamInstance seg;
			seg.stageIndex = stageIdx;
			seg.start = prev;
			seg.end = next;
			seg.startWidth = widthStart * (0.55f * (1.0f - ff * 0.6f));
			seg.endWidth = widthStart * (0.35f * (1.0f - ff * 0.8f));
			seg.colorStart = colStart;
			seg.colorEnd = colEnd;
			seg.colorStart.a *= (1.0f - ff * 0.55f);
			seg.colorEnd.a *= (1.0f - ff * 0.85f);
			seg.blend = stage.blend;
			seg.material = stage.material;
			seg.fallbackShape = FxProceduralShape::LightningBolt;
			state.beams.push_back(seg);
			expandBounds(state, next, seg.startWidth);
			prev = next;
		}
	}
}

void simulateStage(const FxStage& stage, int stageIndex, double evalTime, double cycle, const FxSimulationOptions& options,
	FxFrameState& state, int recursionDepth)
{
	if (!stage.enabled) {
		return;
	}
	if (options.soloStage >= 0 && options.soloStage != stageIndex && recursionDepth == 0) {
		return;
	}
	if (recursionDepth == 0 && stageIndex >= 0 && stageIndex < options.mutedStages.size() && options.mutedStages.at(stageIndex)) {
		return;
	}

	const double startDelay = std::max(0.0, stage.delay.min);
	if (evalTime < startDelay) {
		return;
	}
	const double localTime = evalTime - startDelay;
	const double stageDuration = std::max(0.05, stage.duration.max);
	const quint32 stId = static_cast<quint32>(stageIndex + 1 + recursionDepth * 97);

	// Expand Doom 3 `.fx` -> `.prt` sub-effect reference if resolver finds it!
	if (recursionDepth < 2 && !stage.subEffect.isEmpty() && options.resolveSubEffect) {
		if (const FxDefinition* child = options.resolveSubEffect(stage.subEffect)) {
			if (localTime <= stageDuration + 0.5) {
				for (int ci = 0; ci < child->stages.size(); ++ci) {
					FxStage subStage = child->stages.at(ci);
					subStage.offset.min += stage.offset.min;
					subStage.offset.max += stage.offset.max;
					simulateStage(subStage, stageIndex, localTime, child->estimatedCycleSeconds(), options, state, recursionDepth + 1);
				}
				return;
			}
		}
	}

	// --- Non-particle single-element stages (Light, Decal, Sound, Shake, Flash, Line, Cylinder, Electricity) ---
	if (stage.kind == FxStageKind::Sound) {
		if (localTime <= stageDuration) {
			++state.activeStageCount;
			state.activeSounds.push_back({stageIndex, stage.sound, localTime, stageDuration, stage.volume,
				randRange(stage.pitchShift, options.seed, stId, 1u, 1u)});
		}
		return;
	}
	if (stage.kind == FxStageKind::CameraShake) {
		if (localTime <= stageDuration) {
			++state.activeStageCount;
			const double frac = std::clamp(localTime / stageDuration, 0.0, 1.0);
			const double decay = (1.0 - frac) * (1.0 - frac);
			const double amp = stage.shakeAmplitude * decay;
			const float sx = static_cast<float>(std::sin(localTime * 57.0) * amp);
			const float sy = static_cast<float>(std::cos(localTime * 71.0) * amp);
			const float sz = static_cast<float>(std::sin(localTime * 43.0 + 1.1) * amp * 0.7);
			state.cameraShakeOffset += QVector3D(sx, sy, sz);
		}
		return;
	}
	if (stage.kind == FxStageKind::ScreenFlash) {
		if (localTime <= stageDuration) {
			++state.activeStageCount;
			const double frac = std::clamp(localTime / stageDuration, 0.0, 1.0);
			const double cv = evaluateFxCurve(stage.color.curve, frac);
			const FxColor col = lerpColor(stage.color.startMin, stage.color.endMin, static_cast<float>(cv));
			const double alpha = (1.0 - frac) * std::max<double>(col.a, stage.alpha.start.max * 0.4);
			state.screenFlash.r = std::max(state.screenFlash.r, col.r);
			state.screenFlash.g = std::max(state.screenFlash.g, col.g);
			state.screenFlash.b = std::max(state.screenFlash.b, col.b);
			state.screenFlash.a = std::clamp(state.screenFlash.a + static_cast<float>(alpha), 0.0f, 0.75f);
		}
		return;
	}
	if (stage.kind == FxStageKind::Light) {
		if (localTime <= stageDuration) {
			++state.activeStageCount;
			const double frac = std::clamp(localTime / stageDuration, 0.0, 1.0);
			const double radT = evaluateFxCurve(stage.lightRadius.curve, frac);
			const double colT = evaluateFxCurve(stage.color.curve, frac);
			double envFade = 1.0;
			if (stage.fadeIn > 1e-4 && localTime < stage.fadeIn) {
				envFade *= std::clamp(localTime / stage.fadeIn, 0.0, 1.0);
			}
			if (stage.fadeOut > 1e-4 && localTime > stageDuration - stage.fadeOut) {
				envFade *= std::clamp((stageDuration - localTime) / stage.fadeOut, 0.0, 1.0);
			}
			const float radius = static_cast<float>(stage.lightRadius.start.max + (stage.lightRadius.end.max - stage.lightRadius.start.max) * radT);
			const FxColor col = lerpColor(stage.color.startMin, stage.color.endMin, static_cast<float>(colT));
			FxLightInstance light;
			light.stageIndex = stageIndex;
			light.position = state.emitterPosition + stage.offset.min;
			light.radius = std::max(4.0f, radius);
			light.color = col;
			light.intensity = static_cast<float>(std::clamp(envFade, 0.0, 1.5));
			light.castsShadows = !stage.noShadows;
			state.lights.push_back(light);
			expandBounds(state, light.position, 16.0f);
		}
		return;
	}
	if (stage.kind == FxStageKind::Decal) {
		if (localTime <= stageDuration) {
			++state.activeStageCount;
			const double frac = std::clamp(localTime / stageDuration, 0.0, 1.0);
			const double aT = evaluateFxCurve(stage.alpha.curve, frac);
			const float alpha = static_cast<float>(stage.alpha.start.max + (stage.alpha.end.min - stage.alpha.start.max) * aT);
			FxDecalInstance decal;
			decal.stageIndex = stageIndex;
			decal.position = QVector3D(state.emitterPosition.x() + stage.offset.min.x(), state.emitterPosition.y() + stage.offset.min.y(), 0.35f);
			decal.normal = {0.0f, 0.0f, 1.0f};
			decal.size = static_cast<float>(std::max(4.0, stage.size.start.max));
			decal.rotationDeg = static_cast<float>(stage.rotation.min);
			decal.color = stage.color.startMin;
			decal.color.a = std::clamp(alpha, 0.0f, 1.0f);
			decal.blend = stage.blend;
			decal.material = stage.material;
			state.decals.push_back(decal);
			expandBounds(state, decal.position, decal.size * 0.5f);
		}
		return;
	}
	if (stage.kind == FxStageKind::Line || stage.kind == FxStageKind::Electricity || stage.kind == FxStageKind::Cylinder) {
		if (localTime <= stageDuration) {
			++state.activeStageCount;
			const double frac = std::clamp(localTime / stageDuration, 0.0, 1.0);
			const double sT = evaluateFxCurve(stage.size.curve, frac);
			const double cT = evaluateFxCurve(stage.color.curve, frac);
			const double aT = evaluateFxCurve(stage.alpha.curve, frac);
			const float sz = static_cast<float>(std::max(0.5, stage.size.start.max + (stage.size.end.max - stage.size.start.max) * sT));
			FxColor c0 = lerpColor(stage.color.startMin, stage.color.endMin, static_cast<float>(cT));
			c0.a = static_cast<float>(std::clamp(stage.alpha.start.max + (stage.alpha.end.min - stage.alpha.start.max) * aT, 0.0, 1.0));
			FxColor c1 = c0;
			const QVector3D p0 = state.emitterPosition + stage.offset.min;
			const QVector3D p1 = state.emitterPosition + stage.origin2;
			if (stage.kind == FxStageKind::Electricity) {
				const quint32 tick = static_cast<quint32>(std::floor(localTime * std::max(1.0, stage.jitterRate)));
				emitLightningArc(state, stage, stageIndex, p0, p1, sz, sz * 0.55f, c0, c1, tick, options.seed);
			} else if (stage.kind == FxStageKind::Cylinder) {
				FxCylinderInstance cyl;
				cyl.stageIndex = stageIndex;
				cyl.start = p0;
				cyl.end = p1;
				cyl.startRadius = sz;
				cyl.endRadius = sz * 1.45f;
				cyl.colorStart = c0;
				cyl.colorEnd = c1;
				cyl.blend = stage.blend;
				cyl.material = stage.material;
				state.cylinders.push_back(cyl);
				expandBounds(state, p0, cyl.startRadius);
				expandBounds(state, p1, cyl.endRadius);
			} else {
				FxBeamInstance beam;
				beam.stageIndex = stageIndex;
				beam.start = p0;
				beam.end = p1;
				beam.startWidth = sz;
				beam.endWidth = sz * 0.7f;
				beam.colorStart = c0;
				beam.colorEnd = c1;
				beam.tiling = static_cast<float>(stage.tiling);
				beam.blend = stage.blend;
				beam.material = stage.material;
				beam.fallbackShape = FxProceduralShape::EnergyBeam;
				state.beams.push_back(beam);
				expandBounds(state, p0, sz);
				expandBounds(state, p1, sz);
			}
		}
		return;
	}
	if (stage.kind == FxStageKind::Trail || stage.emissionMode == FxEmissionMode::Trail) {
		if (localTime <= stageDuration + stage.life.max) {
			++state.activeStageCount;
			constexpr int kTrailSamples = 24;
			const double trailSpan = std::max(0.1, stage.life.max);
			QVector<QVector3D> trailPts;
			trailPts.reserve(kTrailSamples + 1);
			for (int k = 0; k <= kTrailSamples; ++k) {
				const double u = static_cast<double>(k) / static_cast<double>(kTrailSamples);
				const double sampleT = std::max(0.0, evalTime - u * trailSpan);
				QVector3D pos = evaluateFxEmitterPosition(options.motion, sampleT, cycle) + stage.offset.min;
				// If emitter is stationary, sweep a neat orbital arc so the trail ribbon is visibly inspectable!
				if (options.motion == FxEmitterMotion::Stationary) {
					const double ang = sampleT * 3.6;
					pos += QVector3D(static_cast<float>(std::cos(ang) * 32.0), static_cast<float>(std::sin(ang) * 32.0),
						static_cast<float>(20.0 + std::sin(ang * 2.0) * 10.0));
				}
				trailPts.push_back(pos);
			}
			for (int k = 0; k < kTrailSamples; ++k) {
				const float u0 = static_cast<float>(k) / static_cast<float>(kTrailSamples);
				const float u1 = static_cast<float>(k + 1) / static_cast<float>(kTrailSamples);
				FxBeamInstance seg;
				seg.stageIndex = stageIndex;
				seg.start = trailPts.at(k);
				seg.end = trailPts.at(k + 1);
				seg.startWidth = static_cast<float>(stage.size.start.max + (stage.size.end.max - stage.size.start.max) * u0);
				seg.endWidth = static_cast<float>(stage.size.start.max + (stage.size.end.max - stage.size.start.max) * u1);
				seg.colorStart = lerpColor(stage.color.startMin, stage.color.endMin, u0);
				seg.colorEnd = lerpColor(stage.color.startMin, stage.color.endMin, u1);
				seg.colorStart.a = static_cast<float>(std::clamp(stage.alpha.start.max * (1.0f - u0), 0.0, 1.0));
				seg.colorEnd.a = static_cast<float>(std::clamp(stage.alpha.start.max * (1.0f - u1), 0.0, 1.0));
				seg.blend = stage.blend;
				seg.material = stage.material;
				seg.fallbackShape = FxProceduralShape::EnergyBeam;
				state.beams.push_back(seg);
				expandBounds(state, seg.start, seg.startWidth);
			}
		}
		return;
	}

	// --- Multi-particle / Oriented / Tail / Model stages ---
	const bool isContinuous = (stage.emissionMode == FxEmissionMode::Continuous);
	int totalSpawnCount = 1;
	if (stage.emissionMode == FxEmissionMode::Single) {
		totalSpawnCount = 1;
	} else if (isContinuous) {
		const double rate = std::max(1.0, randRange(stage.rate, options.seed, stId, 1u, 2u));
		totalSpawnCount = std::clamp(static_cast<int>(std::ceil(rate * stageDuration)), 1, kMaxParticlesPerStage);
	} else {
		totalSpawnCount = std::clamp(static_cast<int>(std::lround(randRange(stage.count, options.seed, stId, 1u, 3u))), 1, kMaxParticlesPerStage);
	}

	const FxProceduralShape fallbackShape = inferProceduralShape(stage);
	bool anyAlive = false;

	for (int p = 0; p < totalSpawnCount; ++p) {
		const quint32 pid = static_cast<quint32>(p + 1);
		double spawnTime = 0.0;
		if (isContinuous && totalSpawnCount > 1) {
			spawnTime = (static_cast<double>(p) / static_cast<double>(totalSpawnCount)) * stageDuration;
		} else if (stage.bunching < 0.99 && totalSpawnCount > 1) {
			spawnTime = (1.0 - stage.bunching) * (static_cast<double>(p) / static_cast<double>(totalSpawnCount)) * stageDuration;
		}
		const double pLife = std::max(0.05, randRange(stage.life, options.seed, stId, pid, 10u));
		double age = localTime - spawnTime;
		if (stage.cycles == 0.0 && age >= pLife) {
			const double period = pLife + std::max(0.0, stage.restart);
			age = std::fmod(age, std::max(0.05, period));
		}
		if (age < 0.0 || age > pLife) {
			continue;
		}
		anyAlive = true;

		const double lifeFrac = std::clamp(age / pLife, 0.0, 1.0);
		const QVector3D emitterAtSpawn = stage.locked ? state.emitterPosition
													  : evaluateFxEmitterPosition(options.motion, startDelay + spawnTime, cycle);
		const QVector3D distOffset = sampleDistribution(stage, options.seed, stId, pid);
		const QVector3D baseOffset = randVec3(stage.offset, options.seed, stId, pid, 15u);
		const QVector3D spawnPos = emitterAtSpawn + baseOffset + distOffset;
		const QVector3D initVel = (stage.kind == FxStageKind::OrientedSprite && stage.emissionMode == FxEmissionMode::Single)
			? QVector3D(0.0f, 0.0f, 0.0f)
			: sampleVelocity(stage, distOffset, options.seed, stId, pid);

		QVector3D pos;
		QVector3D vel;
		integratePhysics(stage, spawnPos, initVel, age, options.seed, stId, pid, pos, vel);

		const double sizeT = evaluateFxCurve(stage.size.curve, lifeFrac, randUnit(options.seed, stId, pid, 40u));
		const double colT = evaluateFxCurve(stage.color.curve, lifeFrac, randUnit(options.seed, stId, pid, 41u));
		const double alphaT = evaluateFxCurve(stage.alpha.curve, lifeFrac, randUnit(options.seed, stId, pid, 42u));

		const double s0 = randRange(stage.size.start, options.seed, stId, pid, 43u);
		const double s1 = randRange(stage.size.end, options.seed, stId, pid, 44u);
		const float curSize = static_cast<float>(std::max(0.25, s0 + (s1 - s0) * sizeT));

		const FxColor cStart = lerpColor(stage.color.startMin, stage.color.startMax,
			static_cast<float>(randUnit(options.seed, stId, pid, 45u)));
		const FxColor cEnd = lerpColor(stage.color.endMin, stage.color.endMax,
			static_cast<float>(randUnit(options.seed, stId, pid, 46u)));
		FxColor curColor = lerpColor(cStart, cEnd, static_cast<float>(colT));

		const double a0 = randRange(stage.alpha.start, options.seed, stId, pid, 47u);
		const double a1 = randRange(stage.alpha.end, options.seed, stId, pid, 48u);
		double curAlpha = a0 + (a1 - a0) * alphaT;
		if (stage.fadeIn > 1e-4 && stage.fadeIn < 1.0 && lifeFrac < stage.fadeIn) {
			curAlpha *= std::clamp(lifeFrac / stage.fadeIn, 0.0, 1.0);
		}
		if (stage.fadeOut > 1e-4 && stage.fadeOut < 1.0 && lifeFrac > 1.0 - stage.fadeOut) {
			curAlpha *= std::clamp((1.0 - lifeFrac) / stage.fadeOut, 0.0, 1.0);
		}
		curColor.a = static_cast<float>(std::clamp(curAlpha, 0.0, 1.0));

		const float rot = static_cast<float>(randRange(stage.rotation, options.seed, stId, pid, 49u)
			+ randRange(stage.rotationSpeed, options.seed, stId, pid, 50u) * age);

		if (stage.kind == FxStageKind::Model) {
			FxMeshInstance m;
			m.stageIndex = stageIndex;
			m.position = pos;
			m.rotationDeg = {rot, rot * 0.7f, rot * 1.15f};
			m.scale = std::max(0.15f, curSize * 0.25f);
			m.color = curColor;
			m.blend = stage.blend;
			m.model = stage.model;
			m.material = stage.material;
			state.meshes.push_back(m);
			expandBounds(state, pos, curSize);
			++state.activeParticleCount;
			continue;
		}

		if (stage.kind == FxStageKind::Tail) {
			const double l0 = randRange(stage.length.start, options.seed, stId, pid, 55u);
			const double l1 = randRange(stage.length.end, options.seed, stId, pid, 56u);
			const float tailLen = static_cast<float>(std::max(2.0, l0 + (l1 - l0) * sizeT));
			const QVector3D tailDir = vel.lengthSquared() > 1e-3f ? vel.normalized() : QVector3D(0.0f, 0.0f, 1.0f);
			FxBeamInstance tail;
			tail.stageIndex = stageIndex;
			tail.start = pos;
			tail.end = pos - tailDir * tailLen;
			tail.startWidth = curSize;
			tail.endWidth = curSize * 0.15f;
			tail.colorStart = curColor;
			tail.colorEnd = curColor;
			tail.colorEnd.a = 0.0f;
			tail.blend = stage.blend;
			tail.material = stage.material;
			tail.fallbackShape = FxProceduralShape::HotSpark;
			state.beams.push_back(tail);
			expandBounds(state, pos, curSize);
			expandBounds(state, tail.end, curSize);
			++state.activeParticleCount;
			continue;
		}

		FxBillboardInstance bb;
		bb.stageIndex = stageIndex;
		bb.position = pos;
		bb.velocity = vel;
		bb.normal = stage.axis.lengthSquared() > 1e-4f ? stage.axis.normalized() : QVector3D(0.0f, 0.0f, 1.0f);
		bb.size = curSize;
		bb.aspect = static_cast<float>(std::max(0.1, stage.aspect.start.max + (stage.aspect.end.max - stage.aspect.start.max) * sizeT));
		bb.rotationDeg = rot;
		bb.color = curColor;
		bb.blend = stage.blend;
		bb.orientation = stage.orientation;
		bb.material = stage.material;
		bb.fallbackShape = fallbackShape;
		if (stage.animFrames > 1) {
			const int frame = stage.animRate > 0.0
				? (static_cast<int>(std::floor(age * stage.animRate)) % stage.animFrames)
				: std::min(stage.animFrames - 1, static_cast<int>(std::floor(lifeFrac * stage.animFrames)));
			const double inv = 1.0 / static_cast<double>(stage.animFrames);
			bb.uvRect = QRectF(frame * inv, 0.0, inv, 1.0);
		}
		state.billboards.push_back(bb);
		expandBounds(state, pos, curSize * 0.5f);
		++state.activeParticleCount;
	}
	if (anyAlive) {
		++state.activeStageCount;
	}
}

} // namespace

QString fxEmitterMotionId(FxEmitterMotion motion)
{
	switch (motion) {
	case FxEmitterMotion::Stationary:
		return QStringLiteral("stationary");
	case FxEmitterMotion::Projectile:
		return QStringLiteral("projectile");
	case FxEmitterMotion::Orbit:
		return QStringLiteral("orbit");
	case FxEmitterMotion::Bounce:
		return QStringLiteral("bounce");
	}
	return QStringLiteral("stationary");
}

QString fxEmitterMotionDisplayName(FxEmitterMotion motion)
{
	switch (motion) {
	case FxEmitterMotion::Stationary:
		return QCoreApplication::translate("SlopStudioFxSim", "Stationary Origin");
	case FxEmitterMotion::Projectile:
		return QCoreApplication::translate("SlopStudioFxSim", "Projectile Flight");
	case FxEmitterMotion::Orbit:
		return QCoreApplication::translate("SlopStudioFxSim", "Orbital Sweep");
	case FxEmitterMotion::Bounce:
		return QCoreApplication::translate("SlopStudioFxSim", "Bouncing Arc");
	}
	return QCoreApplication::translate("SlopStudioFxSim", "Stationary Origin");
}

bool fxEmitterMotionFromId(const QString& id, FxEmitterMotion* out)
{
	const QString k = id.trimmed().toLower();
	FxEmitterMotion m = FxEmitterMotion::Stationary;
	if (k == QStringLiteral("stationary") || k == QStringLiteral("static")) {
		m = FxEmitterMotion::Stationary;
	} else if (k == QStringLiteral("projectile") || k == QStringLiteral("fly")) {
		m = FxEmitterMotion::Projectile;
	} else if (k == QStringLiteral("orbit") || k == QStringLiteral("circle")) {
		m = FxEmitterMotion::Orbit;
	} else if (k == QStringLiteral("bounce") || k == QStringLiteral("arc")) {
		m = FxEmitterMotion::Bounce;
	} else {
		return false;
	}
	if (out) {
		*out = m;
	}
	return true;
}

QVector<FxEmitterMotion> fxEmitterMotions()
{
	return {FxEmitterMotion::Stationary, FxEmitterMotion::Projectile, FxEmitterMotion::Orbit, FxEmitterMotion::Bounce};
}

QVector3D evaluateFxEmitterPosition(FxEmitterMotion motion, double t, double cycle)
{
	const double c = std::max(0.25, cycle);
	const double frac = std::fmod(std::max(0.0, t), c) / c;
	switch (motion) {
	case FxEmitterMotion::Stationary:
		return {0.0f, 0.0f, 0.0f};
	case FxEmitterMotion::Projectile: {
		const float x = static_cast<float>(-96.0 + frac * 192.0);
		return {x, 0.0f, 32.0f};
	}
	case FxEmitterMotion::Orbit: {
		const double ang = frac * 2.0 * kPi;
		return {static_cast<float>(std::cos(ang) * 48.0), static_cast<float>(std::sin(ang) * 48.0),
			static_cast<float>(28.0 + std::sin(ang * 2.0) * 14.0)};
	}
	case FxEmitterMotion::Bounce: {
		const float x = static_cast<float>(-72.0 + frac * 144.0);
		const double hop = std::abs(std::sin(frac * 3.0 * kPi));
		return {x, 0.0f, static_cast<float>(8.0 + hop * 56.0)};
	}
	}
	return {};
}

FxFrameState simulateFxFrame(const FxDefinition& definition, const FxSimulationOptions& options)
{
	FxFrameState state;
	state.cycleSeconds = definition.estimatedCycleSeconds();
	double t = std::max(0.0, options.time);
	if (options.loop && state.cycleSeconds > 0.01) {
		t = std::fmod(t, state.cycleSeconds);
	}
	state.evaluatedTime = t;
	state.emitterPosition = evaluateFxEmitterPosition(options.motion, t, state.cycleSeconds);
	const QVector3D prevPos = evaluateFxEmitterPosition(options.motion, std::max(0.0, t - 0.02), state.cycleSeconds);
	state.emitterVelocity = (state.emitterPosition - prevPos) * 50.0f;

	for (int i = 0; i < definition.stages.size(); ++i) {
		simulateStage(definition.stages.at(i), i, t, state.cycleSeconds, options, state, 0);
	}
	return state;
}

} // namespace slopstudio
