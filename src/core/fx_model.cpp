#include "core/fx_model.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace slopstudio {

namespace {

QJsonArray vec3Json(const QVector3D& v)
{
	return QJsonArray {v.x(), v.y(), v.z()};
}

QJsonObject rangeJson(const FxRange& r)
{
	return QJsonObject {{QStringLiteral("min"), r.min}, {QStringLiteral("max"), r.max}};
}

QJsonArray colorJson(const FxColor& c)
{
	return QJsonArray {c.r, c.g, c.b, c.a};
}

} // namespace

QString fxSystemId(FxSystem system)
{
	switch (system) {
	case FxSystem::Unknown:
		return QStringLiteral("unknown");
	case FxSystem::Doom3Fx:
		return QStringLiteral("doom3-fx");
	case FxSystem::Doom3Particle:
		return QStringLiteral("doom3-prt");
	case FxSystem::Quake4Bse:
		return QStringLiteral("quake4-bse");
	case FxSystem::RavenEfx:
		return QStringLiteral("raven-efx");
	case FxSystem::CodEfx:
		return QStringLiteral("cod-efx");
	case FxSystem::IdTech3Particle:
		return QStringLiteral("idtech3-particle");
	}
	return QStringLiteral("unknown");
}

QString fxSystemDisplayName(FxSystem system)
{
	switch (system) {
	case FxSystem::Unknown:
		return QCoreApplication::translate("SlopStudioFxModel", "Unknown FX");
	case FxSystem::Doom3Fx:
		return QCoreApplication::translate("SlopStudioFxModel", "Doom 3 FX (.fx)");
	case FxSystem::Doom3Particle:
		return QCoreApplication::translate("SlopStudioFxModel", "Doom 3 Particles (.prt)");
	case FxSystem::Quake4Bse:
		return QCoreApplication::translate("SlopStudioFxModel", "Quake 4 BSE (.fx)");
	case FxSystem::RavenEfx:
		return QCoreApplication::translate("SlopStudioFxModel", "Raven idTech 3 EFX (.efx)");
	case FxSystem::CodEfx:
		return QCoreApplication::translate("SlopStudioFxModel", "Call of Duty EFX (.efx)");
	case FxSystem::IdTech3Particle:
		return QCoreApplication::translate("SlopStudioFxModel", "idTech 3 Particle System (.particle)");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Unknown FX");
}

QString fxSystemShortTag(FxSystem system)
{
	switch (system) {
	case FxSystem::Doom3Fx:
		return QStringLiteral("D3 FX");
	case FxSystem::Doom3Particle:
		return QStringLiteral("D3 PRT");
	case FxSystem::Quake4Bse:
		return QStringLiteral("Q4 BSE");
	case FxSystem::RavenEfx:
		return QStringLiteral("EFX");
	case FxSystem::CodEfx:
		return QStringLiteral("CoD EFX");
	case FxSystem::IdTech3Particle:
		return QStringLiteral("Q3 PRT");
	case FxSystem::Unknown:
		break;
	}
	return QStringLiteral("FX");
}

QString fxSystemDefaultExtension(FxSystem system)
{
	switch (system) {
	case FxSystem::Doom3Fx:
	case FxSystem::Quake4Bse:
		return QStringLiteral("fx");
	case FxSystem::Doom3Particle:
		return QStringLiteral("prt");
	case FxSystem::RavenEfx:
	case FxSystem::CodEfx:
		return QStringLiteral("efx");
	case FxSystem::IdTech3Particle:
		return QStringLiteral("particle");
	case FxSystem::Unknown:
		break;
	}
	return QStringLiteral("fx");
}

QString fxSystemDefaultFolder(FxSystem system)
{
	switch (system) {
	case FxSystem::Doom3Fx:
		return QStringLiteral("fx");
	case FxSystem::Doom3Particle:
		return QStringLiteral("particles");
	case FxSystem::Quake4Bse:
	case FxSystem::RavenEfx:
		return QStringLiteral("effects");
	case FxSystem::CodEfx:
		return QStringLiteral("fx");
	case FxSystem::IdTech3Particle:
		return QStringLiteral("scripts");
	case FxSystem::Unknown:
		break;
	}
	return QStringLiteral("effects");
}

bool fxSystemFromId(const QString& id, FxSystem* out)
{
	const QString key = id.trimmed().toLower();
	FxSystem parsed = FxSystem::Unknown;
	if (key == QStringLiteral("doom3-fx") || key == QStringLiteral("d3-fx") || key == QStringLiteral("doom3")) {
		parsed = FxSystem::Doom3Fx;
	} else if (key == QStringLiteral("doom3-prt") || key == QStringLiteral("d3-prt") || key == QStringLiteral("prt")
		|| key == QStringLiteral("doom3-particle")) {
		parsed = FxSystem::Doom3Particle;
	} else if (key == QStringLiteral("quake4-bse") || key == QStringLiteral("q4-bse") || key == QStringLiteral("bse")
		|| key == QStringLiteral("quake4")) {
		parsed = FxSystem::Quake4Bse;
	} else if (key == QStringLiteral("raven-efx") || key == QStringLiteral("efx") || key == QStringLiteral("openjk")
		|| key == QStringLiteral("jediknight") || key == QStringLiteral("jk")) {
		parsed = FxSystem::RavenEfx;
	} else if (key == QStringLiteral("cod-efx") || key == QStringLiteral("cod") || key == QStringLiteral("cod1")
		|| key == QStringLiteral("cod2")) {
		parsed = FxSystem::CodEfx;
	} else if (key == QStringLiteral("idtech3-particle") || key == QStringLiteral("q3-particle") || key == QStringLiteral("particle")
		|| key == QStringLiteral("tremulous") || key == QStringLiteral("unvanquished")) {
		parsed = FxSystem::IdTech3Particle;
	} else {
		return false;
	}
	if (out) {
		*out = parsed;
	}
	return true;
}

QVector<FxSystem> fxSystems()
{
	return {
		FxSystem::Doom3Fx,
		FxSystem::Doom3Particle,
		FxSystem::Quake4Bse,
		FxSystem::RavenEfx,
		FxSystem::CodEfx,
		FxSystem::IdTech3Particle,
	};
}

QString fxStageKindId(FxStageKind kind)
{
	switch (kind) {
	case FxStageKind::Particle:
		return QStringLiteral("particle");
	case FxStageKind::OrientedSprite:
		return QStringLiteral("oriented");
	case FxStageKind::Line:
		return QStringLiteral("line");
	case FxStageKind::Tail:
		return QStringLiteral("tail");
	case FxStageKind::Trail:
		return QStringLiteral("trail");
	case FxStageKind::Cylinder:
		return QStringLiteral("cylinder");
	case FxStageKind::Electricity:
		return QStringLiteral("electricity");
	case FxStageKind::Light:
		return QStringLiteral("light");
	case FxStageKind::Decal:
		return QStringLiteral("decal");
	case FxStageKind::Model:
		return QStringLiteral("model");
	case FxStageKind::Sound:
		return QStringLiteral("sound");
	case FxStageKind::CameraShake:
		return QStringLiteral("shake");
	case FxStageKind::ScreenFlash:
		return QStringLiteral("flash");
	case FxStageKind::SubEffect:
		return QStringLiteral("subeffect");
	}
	return QStringLiteral("particle");
}

QString fxStageKindDisplayName(FxStageKind kind)
{
	switch (kind) {
	case FxStageKind::Particle:
		return QCoreApplication::translate("SlopStudioFxModel", "Particle Sprite");
	case FxStageKind::OrientedSprite:
		return QCoreApplication::translate("SlopStudioFxModel", "Oriented Quad");
	case FxStageKind::Line:
		return QCoreApplication::translate("SlopStudioFxModel", "Beam / Line");
	case FxStageKind::Tail:
		return QCoreApplication::translate("SlopStudioFxModel", "Velocity Tail");
	case FxStageKind::Trail:
		return QCoreApplication::translate("SlopStudioFxModel", "Motion Trail");
	case FxStageKind::Cylinder:
		return QCoreApplication::translate("SlopStudioFxModel", "3D Cylinder");
	case FxStageKind::Electricity:
		return QCoreApplication::translate("SlopStudioFxModel", "Electricity Arc");
	case FxStageKind::Light:
		return QCoreApplication::translate("SlopStudioFxModel", "Dynamic Light");
	case FxStageKind::Decal:
		return QCoreApplication::translate("SlopStudioFxModel", "Surface Decal");
	case FxStageKind::Model:
		return QCoreApplication::translate("SlopStudioFxModel", "3D Model / Debris");
	case FxStageKind::Sound:
		return QCoreApplication::translate("SlopStudioFxModel", "Sound Cue");
	case FxStageKind::CameraShake:
		return QCoreApplication::translate("SlopStudioFxModel", "Camera Shake");
	case FxStageKind::ScreenFlash:
		return QCoreApplication::translate("SlopStudioFxModel", "Screen Flash");
	case FxStageKind::SubEffect:
		return QCoreApplication::translate("SlopStudioFxModel", "Sub-Effect / Launch");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Particle Sprite");
}

bool fxStageKindFromId(const QString& id, FxStageKind* out)
{
	const QString key = id.trimmed().toLower();
	FxStageKind kind = FxStageKind::Particle;
	if (key == QStringLiteral("particle") || key == QStringLiteral("sprite") || key == QStringLiteral("cloud")) {
		kind = FxStageKind::Particle;
	} else if (key == QStringLiteral("oriented") || key == QStringLiteral("orientedparticle") || key == QStringLiteral("orientedsprite")) {
		kind = FxStageKind::OrientedSprite;
	} else if (key == QStringLiteral("line") || key == QStringLiteral("beam")) {
		kind = FxStageKind::Line;
	} else if (key == QStringLiteral("tail") || key == QStringLiteral("streak")) {
		kind = FxStageKind::Tail;
	} else if (key == QStringLiteral("trail") || key == QStringLiteral("ribbon") || key == QStringLiteral("linked")) {
		kind = FxStageKind::Trail;
	} else if (key == QStringLiteral("cylinder") || key == QStringLiteral("cone")) {
		kind = FxStageKind::Cylinder;
	} else if (key == QStringLiteral("electricity") || key == QStringLiteral("lightning") || key == QStringLiteral("arc")) {
		kind = FxStageKind::Electricity;
	} else if (key == QStringLiteral("light") || key == QStringLiteral("attachlight")) {
		kind = FxStageKind::Light;
	} else if (key == QStringLiteral("decal")) {
		kind = FxStageKind::Decal;
	} else if (key == QStringLiteral("model") || key == QStringLiteral("debris") || key == QStringLiteral("shockwave")
		|| key == QStringLiteral("emitter")) {
		kind = FxStageKind::Model;
	} else if (key == QStringLiteral("sound") || key == QStringLiteral("audio")) {
		kind = FxStageKind::Sound;
	} else if (key == QStringLiteral("shake") || key == QStringLiteral("camerashake")) {
		kind = FxStageKind::CameraShake;
	} else if (key == QStringLiteral("flash") || key == QStringLiteral("screenflash")) {
		kind = FxStageKind::ScreenFlash;
	} else if (key == QStringLiteral("subeffect") || key == QStringLiteral("fxrunner") || key == QStringLiteral("runner")
		|| key == QStringLiteral("launch")) {
		kind = FxStageKind::SubEffect;
	} else {
		return false;
	}
	if (out) {
		*out = kind;
	}
	return true;
}

QVector<FxStageKind> fxStageKinds()
{
	return {
		FxStageKind::Particle,
		FxStageKind::OrientedSprite,
		FxStageKind::Line,
		FxStageKind::Tail,
		FxStageKind::Trail,
		FxStageKind::Cylinder,
		FxStageKind::Electricity,
		FxStageKind::Light,
		FxStageKind::Decal,
		FxStageKind::Model,
		FxStageKind::Sound,
		FxStageKind::CameraShake,
		FxStageKind::ScreenFlash,
		FxStageKind::SubEffect,
	};
}

bool fxStageKindIsVisual(FxStageKind kind)
{
	return kind != FxStageKind::Sound && kind != FxStageKind::CameraShake && kind != FxStageKind::SubEffect;
}

QString fxEmissionModeId(FxEmissionMode mode)
{
	switch (mode) {
	case FxEmissionMode::Single:
		return QStringLiteral("single");
	case FxEmissionMode::Burst:
		return QStringLiteral("burst");
	case FxEmissionMode::Continuous:
		return QStringLiteral("continuous");
	case FxEmissionMode::Trail:
		return QStringLiteral("trail");
	}
	return QStringLiteral("burst");
}

QString fxEmissionModeDisplayName(FxEmissionMode mode)
{
	switch (mode) {
	case FxEmissionMode::Single:
		return QCoreApplication::translate("SlopStudioFxModel", "Single (Effect)");
	case FxEmissionMode::Burst:
		return QCoreApplication::translate("SlopStudioFxModel", "Burst (Spawner)");
	case FxEmissionMode::Continuous:
		return QCoreApplication::translate("SlopStudioFxModel", "Continuous (Emitter)");
	case FxEmissionMode::Trail:
		return QCoreApplication::translate("SlopStudioFxModel", "Motion Trail");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Burst (Spawner)");
}

bool fxEmissionModeFromId(const QString& id, FxEmissionMode* out)
{
	const QString key = id.trimmed().toLower();
	FxEmissionMode mode = FxEmissionMode::Burst;
	if (key == QStringLiteral("single") || key == QStringLiteral("effect")) {
		mode = FxEmissionMode::Single;
	} else if (key == QStringLiteral("burst") || key == QStringLiteral("spawner")) {
		mode = FxEmissionMode::Burst;
	} else if (key == QStringLiteral("continuous") || key == QStringLiteral("emitter") || key == QStringLiteral("rate")) {
		mode = FxEmissionMode::Continuous;
	} else if (key == QStringLiteral("trail")) {
		mode = FxEmissionMode::Trail;
	} else {
		return false;
	}
	if (out) {
		*out = mode;
	}
	return true;
}

QString fxBlendModeId(FxBlendMode mode)
{
	switch (mode) {
	case FxBlendMode::Additive:
		return QStringLiteral("add");
	case FxBlendMode::Alpha:
		return QStringLiteral("alpha");
	case FxBlendMode::Multiply:
		return QStringLiteral("multiply");
	case FxBlendMode::Opaque:
		return QStringLiteral("opaque");
	case FxBlendMode::Screen:
		return QStringLiteral("screen");
	}
	return QStringLiteral("add");
}

QString fxBlendModeDisplayName(FxBlendMode mode)
{
	switch (mode) {
	case FxBlendMode::Additive:
		return QCoreApplication::translate("SlopStudioFxModel", "Additive");
	case FxBlendMode::Alpha:
		return QCoreApplication::translate("SlopStudioFxModel", "Alpha Blend");
	case FxBlendMode::Multiply:
		return QCoreApplication::translate("SlopStudioFxModel", "Multiply");
	case FxBlendMode::Opaque:
		return QCoreApplication::translate("SlopStudioFxModel", "Opaque");
	case FxBlendMode::Screen:
		return QCoreApplication::translate("SlopStudioFxModel", "Screen");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Additive");
}

bool fxBlendModeFromId(const QString& id, FxBlendMode* out)
{
	const QString key = id.trimmed().toLower();
	FxBlendMode mode = FxBlendMode::Additive;
	if (key == QStringLiteral("add") || key == QStringLiteral("additive") || key == QStringLiteral("gl_one")) {
		mode = FxBlendMode::Additive;
	} else if (key == QStringLiteral("alpha") || key == QStringLiteral("blend") || key == QStringLiteral("translucent")) {
		mode = FxBlendMode::Alpha;
	} else if (key == QStringLiteral("multiply") || key == QStringLiteral("filter") || key == QStringLiteral("modulate")) {
		mode = FxBlendMode::Multiply;
	} else if (key == QStringLiteral("opaque") || key == QStringLiteral("solid") || key == QStringLiteral("none")) {
		mode = FxBlendMode::Opaque;
	} else if (key == QStringLiteral("screen")) {
		mode = FxBlendMode::Screen;
	} else {
		return false;
	}
	if (out) {
		*out = mode;
	}
	return true;
}

QString fxOrientationId(FxOrientation orientation)
{
	switch (orientation) {
	case FxOrientation::View:
		return QStringLiteral("view");
	case FxOrientation::Aimed:
		return QStringLiteral("aimed");
	case FxOrientation::Oriented:
		return QStringLiteral("oriented");
	case FxOrientation::AxisX:
		return QStringLiteral("x");
	case FxOrientation::AxisY:
		return QStringLiteral("y");
	case FxOrientation::AxisZ:
		return QStringLiteral("z");
	case FxOrientation::DecalSurface:
		return QStringLiteral("decal");
	case FxOrientation::BeamCamera:
		return QStringLiteral("beam");
	}
	return QStringLiteral("view");
}

QString fxOrientationDisplayName(FxOrientation orientation)
{
	switch (orientation) {
	case FxOrientation::View:
		return QCoreApplication::translate("SlopStudioFxModel", "Camera Billboard");
	case FxOrientation::Aimed:
		return QCoreApplication::translate("SlopStudioFxModel", "Velocity Aimed");
	case FxOrientation::Oriented:
		return QCoreApplication::translate("SlopStudioFxModel", "World Oriented");
	case FxOrientation::AxisX:
		return QCoreApplication::translate("SlopStudioFxModel", "X Axis Plane");
	case FxOrientation::AxisY:
		return QCoreApplication::translate("SlopStudioFxModel", "Y Axis Plane");
	case FxOrientation::AxisZ:
		return QCoreApplication::translate("SlopStudioFxModel", "Z Axis Plane (Flat)");
	case FxOrientation::DecalSurface:
		return QCoreApplication::translate("SlopStudioFxModel", "Surface Decal");
	case FxOrientation::BeamCamera:
		return QCoreApplication::translate("SlopStudioFxModel", "Camera-Aligned Beam");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Camera Billboard");
}

bool fxOrientationFromId(const QString& id, FxOrientation* out)
{
	const QString key = id.trimmed().toLower();
	FxOrientation orientation = FxOrientation::View;
	if (key == QStringLiteral("view") || key == QStringLiteral("billboard") || key == QStringLiteral("sprite")) {
		orientation = FxOrientation::View;
	} else if (key == QStringLiteral("aimed") || key == QStringLiteral("velocity") || key == QStringLiteral("tail")) {
		orientation = FxOrientation::Aimed;
	} else if (key == QStringLiteral("oriented") || key == QStringLiteral("world")) {
		orientation = FxOrientation::Oriented;
	} else if (key == QStringLiteral("x")) {
		orientation = FxOrientation::AxisX;
	} else if (key == QStringLiteral("y")) {
		orientation = FxOrientation::AxisY;
	} else if (key == QStringLiteral("z")) {
		orientation = FxOrientation::AxisZ;
	} else if (key == QStringLiteral("decal")) {
		orientation = FxOrientation::DecalSurface;
	} else if (key == QStringLiteral("beam") || key == QStringLiteral("line")) {
		orientation = FxOrientation::BeamCamera;
	} else {
		return false;
	}
	if (out) {
		*out = orientation;
	}
	return true;
}

QString fxDistributionShapeId(FxDistributionShape shape)
{
	switch (shape) {
	case FxDistributionShape::Point:
		return QStringLiteral("point");
	case FxDistributionShape::Box:
		return QStringLiteral("box");
	case FxDistributionShape::Sphere:
		return QStringLiteral("sphere");
	case FxDistributionShape::Cylinder:
		return QStringLiteral("cylinder");
	case FxDistributionShape::Ring:
		return QStringLiteral("ring");
	case FxDistributionShape::Line:
		return QStringLiteral("line");
	case FxDistributionShape::Spiral:
		return QStringLiteral("spiral");
	}
	return QStringLiteral("point");
}

QString fxDistributionShapeDisplayName(FxDistributionShape shape)
{
	switch (shape) {
	case FxDistributionShape::Point:
		return QCoreApplication::translate("SlopStudioFxModel", "Point");
	case FxDistributionShape::Box:
		return QCoreApplication::translate("SlopStudioFxModel", "Box / Rect");
	case FxDistributionShape::Sphere:
		return QCoreApplication::translate("SlopStudioFxModel", "Sphere");
	case FxDistributionShape::Cylinder:
		return QCoreApplication::translate("SlopStudioFxModel", "Cylinder");
	case FxDistributionShape::Ring:
		return QCoreApplication::translate("SlopStudioFxModel", "Ring");
	case FxDistributionShape::Line:
		return QCoreApplication::translate("SlopStudioFxModel", "Line Segment");
	case FxDistributionShape::Spiral:
		return QCoreApplication::translate("SlopStudioFxModel", "Spiral");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Point");
}

bool fxDistributionShapeFromId(const QString& id, FxDistributionShape* out)
{
	const QString key = id.trimmed().toLower();
	FxDistributionShape shape = FxDistributionShape::Point;
	if (key == QStringLiteral("point")) {
		shape = FxDistributionShape::Point;
	} else if (key == QStringLiteral("box") || key == QStringLiteral("rect") || key == QStringLiteral("cube")) {
		shape = FxDistributionShape::Box;
	} else if (key == QStringLiteral("sphere")) {
		shape = FxDistributionShape::Sphere;
	} else if (key == QStringLiteral("cylinder")) {
		shape = FxDistributionShape::Cylinder;
	} else if (key == QStringLiteral("ring") || key == QStringLiteral("circle")) {
		shape = FxDistributionShape::Ring;
	} else if (key == QStringLiteral("line")) {
		shape = FxDistributionShape::Line;
	} else if (key == QStringLiteral("spiral")) {
		shape = FxDistributionShape::Spiral;
	} else {
		return false;
	}
	if (out) {
		*out = shape;
	}
	return true;
}

QString fxDirectionModeId(FxDirectionMode mode)
{
	switch (mode) {
	case FxDirectionMode::Cone:
		return QStringLiteral("cone");
	case FxDirectionMode::Outward:
		return QStringLiteral("outward");
	case FxDirectionMode::VelocityRange:
		return QStringLiteral("velocity");
	case FxDirectionMode::Directional:
		return QStringLiteral("directional");
	}
	return QStringLiteral("cone");
}

QString fxDirectionModeDisplayName(FxDirectionMode mode)
{
	switch (mode) {
	case FxDirectionMode::Cone:
		return QCoreApplication::translate("SlopStudioFxModel", "Cone");
	case FxDirectionMode::Outward:
		return QCoreApplication::translate("SlopStudioFxModel", "Outward Radial");
	case FxDirectionMode::VelocityRange:
		return QCoreApplication::translate("SlopStudioFxModel", "3D Velocity Box");
	case FxDirectionMode::Directional:
		return QCoreApplication::translate("SlopStudioFxModel", "Axis Directional");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Cone");
}

bool fxDirectionModeFromId(const QString& id, FxDirectionMode* out)
{
	const QString key = id.trimmed().toLower();
	FxDirectionMode mode = FxDirectionMode::Cone;
	if (key == QStringLiteral("cone")) {
		mode = FxDirectionMode::Cone;
	} else if (key == QStringLiteral("outward") || key == QStringLiteral("radial")) {
		mode = FxDirectionMode::Outward;
	} else if (key == QStringLiteral("velocity") || key == QStringLiteral("velocityrange") || key == QStringLiteral("box")) {
		mode = FxDirectionMode::VelocityRange;
	} else if (key == QStringLiteral("directional") || key == QStringLiteral("axis")) {
		mode = FxDirectionMode::Directional;
	} else {
		return false;
	}
	if (out) {
		*out = mode;
	}
	return true;
}

QString fxCurveKindId(FxCurveKind curve)
{
	switch (curve) {
	case FxCurveKind::Linear:
		return QStringLiteral("linear");
	case FxCurveKind::Constant:
		return QStringLiteral("constant");
	case FxCurveKind::EaseIn:
		return QStringLiteral("easein");
	case FxCurveKind::EaseOut:
		return QStringLiteral("easeout");
	case FxCurveKind::Bell:
		return QStringLiteral("bell");
	case FxCurveKind::Decay:
		return QStringLiteral("decay");
	case FxCurveKind::Spike:
		return QStringLiteral("spike");
	case FxCurveKind::Wave:
		return QStringLiteral("wave");
	case FxCurveKind::Random:
		return QStringLiteral("random");
	}
	return QStringLiteral("linear");
}

QString fxCurveKindDisplayName(FxCurveKind curve)
{
	switch (curve) {
	case FxCurveKind::Linear:
		return QCoreApplication::translate("SlopStudioFxModel", "Linear");
	case FxCurveKind::Constant:
		return QCoreApplication::translate("SlopStudioFxModel", "Constant");
	case FxCurveKind::EaseIn:
		return QCoreApplication::translate("SlopStudioFxModel", "Ease In (Quad)");
	case FxCurveKind::EaseOut:
		return QCoreApplication::translate("SlopStudioFxModel", "Ease Out (Smooth)");
	case FxCurveKind::Bell:
		return QCoreApplication::translate("SlopStudioFxModel", "Bell (Half-Sine)");
	case FxCurveKind::Decay:
		return QCoreApplication::translate("SlopStudioFxModel", "Exponential Decay");
	case FxCurveKind::Spike:
		return QCoreApplication::translate("SlopStudioFxModel", "Sharp Spike");
	case FxCurveKind::Wave:
		return QCoreApplication::translate("SlopStudioFxModel", "Oscillating Wave");
	case FxCurveKind::Random:
		return QCoreApplication::translate("SlopStudioFxModel", "Random Flicker");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Linear");
}

bool fxCurveKindFromId(const QString& id, FxCurveKind* out)
{
	const QString key = id.trimmed().toLower();
	FxCurveKind curve = FxCurveKind::Linear;
	if (key == QStringLiteral("linear") || key == QStringLiteral("ramp")) {
		curve = FxCurveKind::Linear;
	} else if (key == QStringLiteral("constant") || key == QStringLiteral("flat") || key == QStringLiteral("none")) {
		curve = FxCurveKind::Constant;
	} else if (key == QStringLiteral("easein") || key == QStringLiteral("rampup") || key == QStringLiteral("nonlinear")) {
		curve = FxCurveKind::EaseIn;
	} else if (key == QStringLiteral("easeout") || key == QStringLiteral("rampdown")) {
		curve = FxCurveKind::EaseOut;
	} else if (key == QStringLiteral("bell") || key == QStringLiteral("halfsin") || key == QStringLiteral("pulse")) {
		curve = FxCurveKind::Bell;
	} else if (key == QStringLiteral("decay") || key == QStringLiteral("expdecay")) {
		curve = FxCurveKind::Decay;
	} else if (key == QStringLiteral("spike") || key == QStringLiteral("flash")) {
		curve = FxCurveKind::Spike;
	} else if (key == QStringLiteral("wave") || key == QStringLiteral("sin") || key == QStringLiteral("sine")) {
		curve = FxCurveKind::Wave;
	} else if (key == QStringLiteral("random") || key == QStringLiteral("flicker")) {
		curve = FxCurveKind::Random;
	} else {
		return false;
	}
	if (out) {
		*out = curve;
	}
	return true;
}

double evaluateFxCurve(FxCurveKind curve, double t, double seedUnit)
{
	const double x = std::clamp(t, 0.0, 1.0);
	switch (curve) {
	case FxCurveKind::Linear:
		return x;
	case FxCurveKind::Constant:
		return 0.0;
	case FxCurveKind::EaseIn:
		return x * x;
	case FxCurveKind::EaseOut:
		return 1.0 - (1.0 - x) * (1.0 - x);
	case FxCurveKind::Bell:
		return std::sin(x * std::numbers::pi);
	case FxCurveKind::Decay:
		return 1.0 - std::exp(-4.0 * x);
	case FxCurveKind::Spike:
		return x < 0.15 ? (x / 0.15) : std::max(0.0, 1.0 - ((x - 0.15) / 0.85));
	case FxCurveKind::Wave:
		return 0.5 + 0.5 * std::sin(x * std::numbers::pi * 4.0);
	case FxCurveKind::Random: {
		const double phase = std::sin((x * 37.0 + seedUnit * 19.0) * 12.9898) * 43758.5453;
		return phase - std::floor(phase);
	}
	}
	return x;
}

QString fxCustomPathId(FxCustomPath path)
{
	switch (path) {
	case FxCustomPath::None:
		return QStringLiteral("standard");
	case FxCustomPath::Helix:
		return QStringLiteral("helix");
	case FxCustomPath::Orbit:
		return QStringLiteral("orbit");
	case FxCustomPath::Flies:
		return QStringLiteral("flies");
	case FxCustomPath::Drip:
		return QStringLiteral("drip");
	}
	return QStringLiteral("standard");
}

QString fxCustomPathDisplayName(FxCustomPath path)
{
	switch (path) {
	case FxCustomPath::None:
		return QCoreApplication::translate("SlopStudioFxModel", "Standard Physics");
	case FxCustomPath::Helix:
		return QCoreApplication::translate("SlopStudioFxModel", "Helix Spiral");
	case FxCustomPath::Orbit:
		return QCoreApplication::translate("SlopStudioFxModel", "Orbital Vortex");
	case FxCustomPath::Flies:
		return QCoreApplication::translate("SlopStudioFxModel", "Swarming Flies");
	case FxCustomPath::Drip:
		return QCoreApplication::translate("SlopStudioFxModel", "Gravity Drip");
	}
	return QCoreApplication::translate("SlopStudioFxModel", "Standard Physics");
}

bool fxCustomPathFromId(const QString& id, FxCustomPath* out)
{
	const QString key = id.trimmed().toLower();
	FxCustomPath path = FxCustomPath::None;
	if (key.isEmpty() || key == QStringLiteral("standard") || key == QStringLiteral("none")) {
		path = FxCustomPath::None;
	} else if (key == QStringLiteral("helix")) {
		path = FxCustomPath::Helix;
	} else if (key == QStringLiteral("orbit")) {
		path = FxCustomPath::Orbit;
	} else if (key == QStringLiteral("flies") || key == QStringLiteral("swarm")) {
		path = FxCustomPath::Flies;
	} else if (key == QStringLiteral("drip")) {
		path = FxCustomPath::Drip;
	} else {
		return false;
	}
	if (out) {
		*out = path;
	}
	return true;
}

QColor FxColor::toQColor() const
{
	return QColor::fromRgbF(std::clamp(r, 0.0f, 1.0f), std::clamp(g, 0.0f, 1.0f), std::clamp(b, 0.0f, 1.0f), std::clamp(a, 0.0f, 1.0f));
}

FxColor FxColor::fromQColor(const QColor& color)
{
	return {static_cast<float>(color.redF()), static_cast<float>(color.greenF()), static_cast<float>(color.blueF()),
		static_cast<float>(color.alphaF())};
}

double FxStage::effectiveEndTime() const
{
	const double start = std::max(0.0, delay.max);
	const double span = std::max(0.05, std::max(duration.max, life.max));
	if (emissionMode == FxEmissionMode::Continuous) {
		return start + std::max(0.05, duration.max) + std::max(0.0, life.max);
	}
	return start + span;
}

double FxDefinition::estimatedCycleSeconds() const
{
	double longest = 0.0;
	for (const FxStage& stage : stages) {
		if (!stage.enabled) {
			continue;
		}
		longest = std::max(longest, stage.effectiveEndTime());
	}
	if (repeatDelay > 0.0) {
		longest = std::max(longest, repeatDelay);
	}
	if (longest <= 0.01) {
		return 2.0;
	}
	return std::clamp(longest, 0.25, 30.0);
}

QStringList FxDefinition::referencedMaterials() const
{
	QStringList out;
	QSet<QString> seen;
	const auto add = [&](const QString& ref) {
		const QString trimmed = ref.trimmed();
		if (trimmed.isEmpty()) {
			return;
		}
		const QString key = trimmed.toLower();
		if (!seen.contains(key)) {
			seen.insert(key);
			out << trimmed;
		}
	};
	for (const FxStage& stage : stages) {
		add(stage.material);
		for (const QString& extra : stage.secondaryMaterials) {
			add(extra);
		}
	}
	return out;
}

QStringList FxDefinition::referencedModels() const
{
	QStringList out;
	QSet<QString> seen;
	for (const FxStage& stage : stages) {
		const QString trimmed = stage.model.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		const QString key = trimmed.toLower();
		if (!seen.contains(key)) {
			seen.insert(key);
			out << trimmed;
		}
	}
	return out;
}

QStringList FxDefinition::referencedSounds() const
{
	QStringList out;
	QSet<QString> seen;
	for (const FxStage& stage : stages) {
		const QString trimmed = stage.sound.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		const QString key = trimmed.toLower();
		if (!seen.contains(key)) {
			seen.insert(key);
			out << trimmed;
		}
	}
	return out;
}

QStringList FxDefinition::referencedSubEffects() const
{
	QStringList out;
	QSet<QString> seen;
	for (const FxStage& stage : stages) {
		const QString trimmed = stage.subEffect.trimmed();
		if (trimmed.isEmpty()) {
			continue;
		}
		const QString key = trimmed.toLower();
		if (!seen.contains(key)) {
			seen.insert(key);
			out << trimmed;
		}
	}
	return out;
}

int FxDefinition::errorCount() const
{
	int count = 0;
	for (const FxDiagnostic& d : diagnostics) {
		if (d.severity == FxDiagnosticSeverity::Error) {
			++count;
		}
	}
	return count;
}

int FxDefinition::warningCount() const
{
	int count = 0;
	for (const FxDiagnostic& d : diagnostics) {
		if (d.severity == FxDiagnosticSeverity::Warning) {
			++count;
		}
	}
	return count;
}

int FxDocument::indexOf(const QString& name) const
{
	const QString wanted = fxCanonicalName(name);
	for (int i = 0; i < effects.size(); ++i) {
		if (fxCanonicalName(effects.at(i).name) == wanted) {
			return i;
		}
	}
	return -1;
}

const FxDefinition* FxDocument::find(const QString& name) const
{
	const int idx = indexOf(name);
	return idx >= 0 ? &effects.at(idx) : nullptr;
}

bool isValidFxName(const QString& name, FxSystem system)
{
	const QString trimmed = name.trimmed();
	if (trimmed.isEmpty() || trimmed.size() > 160) {
		return false;
	}
	for (const QChar c : trimmed) {
		if (c.isSpace() || c == QLatin1Char('{') || c == QLatin1Char('}') || c == QLatin1Char('"') || c == QLatin1Char(';')) {
			return false;
		}
	}
	if (trimmed.startsWith(QStringLiteral("//")) || trimmed.startsWith(QStringLiteral("/*"))) {
		return false;
	}
	if (system == FxSystem::Doom3Fx || system == FxSystem::Doom3Particle || system == FxSystem::Quake4Bse) {
		const QString lower = trimmed.toLower();
		if (lower == QStringLiteral("fx") || lower == QStringLiteral("effect") || lower == QStringLiteral("particle")
			|| lower == QStringLiteral("segment")) {
			return false;
		}
	}
	return true;
}

QString fxCanonicalName(const QString& name)
{
	QString key = name.trimmed().toLower();
	key.replace(QLatin1Char('\\'), QLatin1Char('/'));
	while (key.startsWith(QLatin1Char('/'))) {
		key.remove(0, 1);
	}
	return key;
}

QJsonObject fxDiagnosticJson(const FxDiagnostic& diagnostic)
{
	QString severity = QStringLiteral("info");
	if (diagnostic.severity == FxDiagnosticSeverity::Error) {
		severity = QStringLiteral("error");
	} else if (diagnostic.severity == FxDiagnosticSeverity::Warning) {
		severity = QStringLiteral("warning");
	}
	return {
		{QStringLiteral("severity"), severity},
		{QStringLiteral("code"), diagnostic.code},
		{QStringLiteral("message"), diagnostic.message},
		{QStringLiteral("line"), diagnostic.line},
		{QStringLiteral("stageIndex"), diagnostic.stageIndex},
	};
}

QJsonObject fxStageJson(const FxStage& stage)
{
	QJsonArray secondary;
	for (const QString& mat : stage.secondaryMaterials) {
		secondary.append(mat);
	}
	return {
		{QStringLiteral("name"), stage.name},
		{QStringLiteral("kind"), fxStageKindId(stage.kind)},
		{QStringLiteral("emissionMode"), fxEmissionModeId(stage.emissionMode)},
		{QStringLiteral("enabled"), stage.enabled},
		{QStringLiteral("line"), stage.sourceLine},
		{QStringLiteral("delay"), rangeJson(stage.delay)},
		{QStringLiteral("duration"), rangeJson(stage.duration)},
		{QStringLiteral("life"), rangeJson(stage.life)},
		{QStringLiteral("count"), rangeJson(stage.count)},
		{QStringLiteral("rate"), rangeJson(stage.rate)},
		{QStringLiteral("material"), stage.material},
		{QStringLiteral("secondaryMaterials"), secondary},
		{QStringLiteral("model"), stage.model},
		{QStringLiteral("sound"), stage.sound},
		{QStringLiteral("subEffect"), stage.subEffect},
		{QStringLiteral("blend"), fxBlendModeId(stage.blend)},
		{QStringLiteral("orientation"), fxOrientationId(stage.orientation)},
		{QStringLiteral("distribution"), fxDistributionShapeId(stage.distribution)},
		{QStringLiteral("distributionSize"), vec3Json(stage.distributionSize)},
		{QStringLiteral("offsetMin"), vec3Json(stage.offset.min)},
		{QStringLiteral("offsetMax"), vec3Json(stage.offset.max)},
		{QStringLiteral("origin2"), vec3Json(stage.origin2)},
		{QStringLiteral("speed"), rangeJson(stage.speed)},
		{QStringLiteral("gravity"), rangeJson(stage.gravity)},
		{QStringLiteral("bounce"), stage.bounce},
		{QStringLiteral("sizeStart"), rangeJson(stage.size.start)},
		{QStringLiteral("sizeEnd"), rangeJson(stage.size.end)},
		{QStringLiteral("sizeCurve"), fxCurveKindId(stage.size.curve)},
		{QStringLiteral("colorStart"), colorJson(stage.color.startMin)},
		{QStringLiteral("colorEnd"), colorJson(stage.color.endMin)},
		{QStringLiteral("alphaStart"), rangeJson(stage.alpha.start)},
		{QStringLiteral("alphaEnd"), rangeJson(stage.alpha.end)},
		{QStringLiteral("lightRadiusStart"), rangeJson(stage.lightRadius.start)},
		{QStringLiteral("lightRadiusEnd"), rangeJson(stage.lightRadius.end)},
		{QStringLiteral("locked"), stage.locked},
		{QStringLiteral("usePhysics"), stage.usePhysics},
	};
}

QJsonObject fxDefinitionJson(const FxDefinition& definition)
{
	QJsonArray stagesArray;
	for (const FxStage& stage : definition.stages) {
		stagesArray.append(fxStageJson(stage));
	}
	QJsonArray diagnosticsArray;
	for (const FxDiagnostic& diagnostic : definition.diagnostics) {
		diagnosticsArray.append(fxDiagnosticJson(diagnostic));
	}
	QJsonArray materials;
	for (const QString& m : definition.referencedMaterials()) {
		materials.append(m);
	}
	QJsonArray models;
	for (const QString& m : definition.referencedModels()) {
		models.append(m);
	}
	QJsonArray sounds;
	for (const QString& s : definition.referencedSounds()) {
		sounds.append(s);
	}
	QJsonArray subEffects;
	for (const QString& fx : definition.referencedSubEffects()) {
		subEffects.append(fx);
	}
	return {
		{QStringLiteral("name"), definition.name},
		{QStringLiteral("system"), fxSystemId(definition.system)},
		{QStringLiteral("systemName"), fxSystemDisplayName(definition.system)},
		{QStringLiteral("sourcePath"), definition.sourcePath},
		{QStringLiteral("startLine"), definition.startLine},
		{QStringLiteral("endLine"), definition.endLine},
		{QStringLiteral("cycleSeconds"), definition.estimatedCycleSeconds()},
		{QStringLiteral("bindTo"), definition.bindTo},
		{QStringLiteral("boundRadius"), definition.boundRadius},
		{QStringLiteral("cutOffDistance"), definition.cutOffDistance},
		{QStringLiteral("repeatDelay"), definition.repeatDelay},
		{QStringLiteral("depthHack"), definition.depthHack},
		{QStringLiteral("stageCount"), static_cast<int>(definition.stages.size())},
		{QStringLiteral("stages"), stagesArray},
		{QStringLiteral("materials"), materials},
		{QStringLiteral("models"), models},
		{QStringLiteral("sounds"), sounds},
		{QStringLiteral("subEffects"), subEffects},
		{QStringLiteral("diagnostics"), diagnosticsArray},
	};
}

FxStage makeDefaultFxStage(FxStageKind kind, int stageNumber)
{
	FxStage stage;
	stage.kind = kind;
	stage.name = QStringLiteral("%1_%2").arg(fxStageKindId(kind)).arg(std::max(1, stageNumber));
	switch (kind) {
	case FxStageKind::Particle:
		stage.emissionMode = FxEmissionMode::Burst;
		stage.count = {18.0, 28.0};
		stage.duration = {0.8, 1.2};
		stage.life = {0.6, 1.1};
		stage.blend = FxBlendMode::Additive;
		stage.orientation = FxOrientation::View;
		stage.distribution = FxDistributionShape::Sphere;
		stage.distributionSize = {8.0f, 8.0f, 8.0f};
		stage.directionMode = FxDirectionMode::Cone;
		stage.coneAngle = 55.0;
		stage.speed = {75.0, 165.0};
		stage.gravity = {140.0, 200.0};
		stage.size = {{5.0, 9.0}, {0.5, 1.5}, FxCurveKind::Linear};
		stage.color = {{1.0f, 0.72f, 0.25f, 1.0f}, {1.0f, 0.85f, 0.4f, 1.0f}, {0.95f, 0.22f, 0.04f, 0.0f}, {0.9f, 0.15f, 0.02f, 0.0f},
			FxCurveKind::Linear};
		stage.alpha = {FxRange::uniform(1.0), FxRange::uniform(0.0), FxCurveKind::EaseOut};
		stage.material = QStringLiteral("gfx/effects/spark_orange");
		break;
	case FxStageKind::OrientedSprite:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(0.6);
		stage.life = FxRange::uniform(0.6);
		stage.blend = FxBlendMode::Additive;
		stage.orientation = FxOrientation::AxisZ;
		stage.offset = FxVec3Range::uniform({0.0f, 0.0f, 2.0f});
		stage.speed = FxRange::uniform(0.0);
		stage.size = {FxRange::uniform(10.0), FxRange::uniform(92.0), FxCurveKind::EaseOut};
		stage.color = {{1.0f, 0.65f, 0.2f, 1.0f}, {1.0f, 0.65f, 0.2f, 1.0f}, {0.9f, 0.25f, 0.05f, 0.0f}, {0.9f, 0.25f, 0.05f, 0.0f},
			FxCurveKind::EaseOut};
		stage.alpha = {FxRange::uniform(0.95), FxRange::uniform(0.0), FxCurveKind::EaseOut};
		stage.material = QStringLiteral("gfx/effects/shockwave_ring");
		break;
	case FxStageKind::Line:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(0.45);
		stage.life = FxRange::uniform(0.45);
		stage.blend = FxBlendMode::Additive;
		stage.orientation = FxOrientation::BeamCamera;
		stage.offset = FxVec3Range::uniform({0.0f, 0.0f, 18.0f});
		stage.origin2 = {0.0f, 128.0f, 44.0f};
		stage.size = {FxRange::uniform(9.0), FxRange::uniform(1.0), FxCurveKind::Linear};
		stage.color = {{0.25f, 0.85f, 1.0f, 1.0f}, {0.25f, 0.85f, 1.0f, 1.0f}, {0.1f, 0.35f, 0.95f, 0.0f}, {0.1f, 0.35f, 0.95f, 0.0f},
			FxCurveKind::Linear};
		stage.alpha = {FxRange::uniform(1.0), FxRange::uniform(0.0), FxCurveKind::EaseOut};
		stage.material = QStringLiteral("gfx/effects/energy_beam");
		break;
	case FxStageKind::Tail:
		stage.emissionMode = FxEmissionMode::Burst;
		stage.count = {14.0, 22.0};
		stage.duration = {0.7, 1.0};
		stage.life = {0.5, 0.9};
		stage.blend = FxBlendMode::Additive;
		stage.orientation = FxOrientation::Aimed;
		stage.directionMode = FxDirectionMode::Cone;
		stage.coneAngle = 65.0;
		stage.speed = {140.0, 260.0};
		stage.gravity = {260.0, 320.0};
		stage.bounce = 0.45;
		stage.usePhysics = true;
		stage.size = {{2.5, 4.0}, {0.5, 1.0}, FxCurveKind::Linear};
		stage.length = {{18.0, 32.0}, {4.0, 8.0}, FxCurveKind::Linear};
		stage.color = {{1.0f, 0.88f, 0.45f, 1.0f}, {1.0f, 0.95f, 0.65f, 1.0f}, {1.0f, 0.35f, 0.05f, 0.0f}, {1.0f, 0.25f, 0.02f, 0.0f},
			FxCurveKind::Linear};
		stage.material = QStringLiteral("gfx/effects/spark_streak");
		break;
	case FxStageKind::Trail:
		stage.emissionMode = FxEmissionMode::Trail;
		stage.rate = FxRange::uniform(32.0);
		stage.duration = FxRange::uniform(1.8);
		stage.life = FxRange::uniform(0.55);
		stage.blend = FxBlendMode::Additive;
		stage.orientation = FxOrientation::BeamCamera;
		stage.size = {FxRange::uniform(10.0), FxRange::uniform(0.5), FxCurveKind::Linear};
		stage.color = {{0.2f, 0.9f, 1.0f, 1.0f}, {0.2f, 0.9f, 1.0f, 1.0f}, {0.05f, 0.25f, 0.85f, 0.0f}, {0.05f, 0.25f, 0.85f, 0.0f},
			FxCurveKind::Linear};
		stage.material = QStringLiteral("gfx/effects/plasma_trail");
		break;
	case FxStageKind::Cylinder:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(0.7);
		stage.life = FxRange::uniform(0.7);
		stage.blend = FxBlendMode::Additive;
		stage.offset = FxVec3Range::uniform({0.0f, 0.0f, 0.0f});
		stage.origin2 = {0.0f, 0.0f, 72.0f};
		stage.size = {FxRange::uniform(8.0), FxRange::uniform(34.0), FxCurveKind::EaseOut};
		stage.color = {{0.3f, 0.85f, 1.0f, 0.9f}, {0.3f, 0.85f, 1.0f, 0.9f}, {0.1f, 0.35f, 0.9f, 0.0f}, {0.1f, 0.35f, 0.9f, 0.0f},
			FxCurveKind::Linear};
		stage.material = QStringLiteral("gfx/effects/energy_shell");
		break;
	case FxStageKind::Electricity:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(3.0);
		stage.duration = FxRange::uniform(1.2);
		stage.life = FxRange::uniform(1.2);
		stage.blend = FxBlendMode::Additive;
		stage.orientation = FxOrientation::BeamCamera;
		stage.offset = FxVec3Range::uniform({-48.0f, 0.0f, 24.0f});
		stage.origin2 = {48.0f, 0.0f, 56.0f};
		stage.deviation = 16.0;
		stage.forks = 3;
		stage.jitterRate = 18.0;
		stage.size = {FxRange::uniform(4.5), FxRange::uniform(1.2), FxCurveKind::Linear};
		stage.color = {{0.55f, 0.88f, 1.0f, 1.0f}, {0.75f, 0.95f, 1.0f, 1.0f}, {0.25f, 0.45f, 1.0f, 0.25f}, {0.3f, 0.55f, 1.0f, 0.25f},
			FxCurveKind::Bell};
		stage.material = QStringLiteral("gfx/effects/lightning_arc");
		break;
	case FxStageKind::Light:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(0.5);
		stage.life = FxRange::uniform(0.5);
		stage.offset = FxVec3Range::uniform({0.0f, 0.0f, 26.0f});
		stage.lightRadius = {FxRange::uniform(240.0), FxRange::uniform(24.0), FxCurveKind::Decay};
		stage.color = {{1.0f, 0.68f, 0.28f, 1.0f}, {1.0f, 0.68f, 0.28f, 1.0f}, {0.8f, 0.2f, 0.04f, 0.0f}, {0.8f, 0.2f, 0.04f, 0.0f},
			FxCurveKind::Decay};
		stage.fadeIn = 0.04;
		stage.fadeOut = 0.35;
		stage.material = QStringLiteral("lights/defaultPointLight");
		stage.noShadows = true;
		break;
	case FxStageKind::Decal:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(3.0);
		stage.life = FxRange::uniform(3.0);
		stage.blend = FxBlendMode::Alpha;
		stage.orientation = FxOrientation::DecalSurface;
		stage.size = {FxRange::uniform(44.0), FxRange::uniform(44.0), FxCurveKind::Constant};
		stage.color = {{0.12f, 0.10f, 0.09f, 0.9f}, {0.12f, 0.10f, 0.09f, 0.9f}, {0.12f, 0.10f, 0.09f, 0.0f}, {0.12f, 0.10f, 0.09f, 0.0f},
			FxCurveKind::Linear};
		stage.fadeIn = 0.02;
		stage.fadeOut = 0.3;
		stage.material = QStringLiteral("textures/decals/scorch01");
		break;
	case FxStageKind::Model:
		stage.emissionMode = FxEmissionMode::Burst;
		stage.count = {6.0, 10.0};
		stage.duration = {1.1, 1.6};
		stage.life = {1.1, 1.6};
		stage.blend = FxBlendMode::Opaque;
		stage.directionMode = FxDirectionMode::Cone;
		stage.coneAngle = 50.0;
		stage.speed = {90.0, 180.0};
		stage.gravity = {340.0, 420.0};
		stage.bounce = 0.42;
		stage.usePhysics = true;
		stage.size = {{5.0, 9.0}, {4.0, 8.0}, FxCurveKind::Constant};
		stage.rotationSpeed = {-320.0, 320.0};
		stage.color = {{0.58f, 0.54f, 0.50f, 1.0f}, {0.68f, 0.62f, 0.56f, 1.0f}, {0.42f, 0.38f, 0.35f, 1.0f}, {0.42f, 0.38f, 0.35f, 1.0f},
			FxCurveKind::Linear};
		stage.model = QStringLiteral("models/particles/debris_chunk.lwo");
		break;
	case FxStageKind::Sound:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(1.5);
		stage.life = FxRange::uniform(1.5);
		stage.sound = QStringLiteral("snd_explosion");
		stage.volume = 1.0;
		stage.pitchShift = {0.95, 1.05};
		break;
	case FxStageKind::CameraShake:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(0.45);
		stage.life = FxRange::uniform(0.45);
		stage.shakeAmplitude = 8.0;
		stage.shakeDistance = 512.0;
		break;
	case FxStageKind::ScreenFlash:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(0.25);
		stage.life = FxRange::uniform(0.25);
		stage.color = {{1.0f, 0.85f, 0.55f, 0.45f}, {1.0f, 0.85f, 0.55f, 0.45f}, {1.0f, 0.65f, 0.25f, 0.0f}, {1.0f, 0.65f, 0.25f, 0.0f},
			FxCurveKind::Decay};
		break;
	case FxStageKind::SubEffect:
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
		stage.duration = FxRange::uniform(0.5);
		stage.life = FxRange::uniform(0.5);
		stage.subEffect = QStringLiteral("fx/secondary_sparks");
		break;
	}
	return stage;
}

} // namespace slopstudio
