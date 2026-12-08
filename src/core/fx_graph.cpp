#include "core/fx_graph.h"

#include "core/fx_script.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

QString fmtNum(double v)
{
	if (std::abs(v) < 1e-6) {
		v = 0.0;
	}
	QString s = QString::number(v, 'f', 3);
	while (s.contains(QLatin1Char('.')) && s.endsWith(QLatin1Char('0'))) {
		s.chop(1);
	}
	if (s.endsWith(QLatin1Char('.'))) {
		s.chop(1);
	}
	return s;
}

QString fmtRange(const FxRange& r)
{
	if (std::abs(r.min - r.max) < 1e-5) {
		return fmtNum(r.min);
	}
	return QStringLiteral("%1 .. %2").arg(fmtNum(r.min), fmtNum(r.max));
}

QString fmtVec3(const QVector3D& v)
{
	return QStringLiteral("%1, %2, %3").arg(fmtNum(v.x()), fmtNum(v.y()), fmtNum(v.z()));
}

QString fmtColor(const FxColor& c)
{
	return QStringLiteral("%1, %2, %3, %4").arg(fmtNum(c.r), fmtNum(c.g), fmtNum(c.b), fmtNum(c.a));
}

bool parseDouble(const QString& text, double* out)
{
	bool ok = false;
	const double v = text.trimmed().toDouble(&ok);
	if (!ok || !std::isfinite(v)) {
		return false;
	}
	*out = v;
	return true;
}

bool parseRangeText(const QString& text, FxRange* out)
{
	QString s = text.trimmed();
	s.replace(QStringLiteral(".."), QStringLiteral(" "));
	s.replace(QLatin1Char(','), QLatin1Char(' '));
	s.replace(QStringLiteral("to"), QStringLiteral(" "), Qt::CaseInsensitive);
	const QStringList parts = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	if (parts.isEmpty()) {
		return false;
	}
	double a = 0.0;
	if (!parseDouble(parts.at(0), &a)) {
		return false;
	}
	double b = a;
	if (parts.size() >= 2 && !parseDouble(parts.at(1), &b)) {
		return false;
	}
	out->min = std::min(a, b);
	out->max = std::max(a, b);
	return true;
}

bool parseVec3Text(const QString& text, QVector3D* out)
{
	QString s = text.trimmed();
	s.replace(QLatin1Char(','), QLatin1Char(' '));
	const QStringList parts = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	if (parts.size() < 3) {
		return false;
	}
	double x = 0.0, y = 0.0, z = 0.0;
	if (!parseDouble(parts.at(0), &x) || !parseDouble(parts.at(1), &y) || !parseDouble(parts.at(2), &z)) {
		return false;
	}
	*out = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
	return true;
}

bool parseColorText(const QString& text, FxColor* out)
{
	const QString trimmed = text.trimmed();
	if (trimmed.startsWith(QLatin1Char('#'))) {
		const QColor qc(trimmed);
		if (!qc.isValid()) {
			return false;
		}
		*out = FxColor::fromQColor(qc);
		return true;
	}
	QString s = trimmed;
	s.replace(QLatin1Char(','), QLatin1Char(' '));
	const QStringList parts = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
	if (parts.size() < 3) {
		return false;
	}
	double r = 1.0, g = 1.0, b = 1.0, a = out->a;
	if (!parseDouble(parts.at(0), &r) || !parseDouble(parts.at(1), &g) || !parseDouble(parts.at(2), &b)) {
		return false;
	}
	if (parts.size() >= 4 && !parseDouble(parts.at(3), &a)) {
		return false;
	}
	// Accept 0..255 inputs cleanly if any component exceeds 1.0.
	if (r > 1.0 || g > 1.0 || b > 1.0) {
		r /= 255.0;
		g /= 255.0;
		b /= 255.0;
		if (parts.size() >= 4 && a > 1.0) {
			a /= 255.0;
		}
	}
	out->r = static_cast<float>(std::clamp(r, 0.0, 2.0));
	out->g = static_cast<float>(std::clamp(g, 0.0, 2.0));
	out->b = static_cast<float>(std::clamp(b, 0.0, 2.0));
	out->a = static_cast<float>(std::clamp(a, 0.0, 1.0));
	return true;
}

bool parseBoolText(const QString& text)
{
	const QString s = text.trimmed().toLower();
	return s == QStringLiteral("true") || s == QStringLiteral("1") || s == QStringLiteral("yes") || s == QStringLiteral("on");
}

void addEnumOptions(FxGraphProperty& prop, const QVector<QPair<QString, QString>>& pairs)
{
	for (const auto& pair : pairs) {
		prop.options << pair.first;
		prop.optionLabels << pair.second;
	}
}

FxGraphProperty makeCurveProperty(const QString& id, const QString& label, FxCurveKind value)
{
	FxGraphProperty p;
	p.id = id;
	p.label = label;
	p.type = FxGraphPropertyType::Enum;
	p.value = fxCurveKindId(value);
	for (FxCurveKind c : {FxCurveKind::Linear, FxCurveKind::Constant, FxCurveKind::EaseIn, FxCurveKind::EaseOut, FxCurveKind::Bell,
			 FxCurveKind::Decay, FxCurveKind::Spike, FxCurveKind::Wave, FxCurveKind::Random}) {
		p.options << fxCurveKindId(c);
		p.optionLabels << fxCurveKindDisplayName(c);
	}
	return p;
}

} // namespace

QString fxGraphPortTypeId(FxGraphPortType type)
{
	switch (type) {
	case FxGraphPortType::Stage:
		return QStringLiteral("stage");
	case FxGraphPortType::Appearance:
		return QStringLiteral("appearance");
	case FxGraphPortType::Emission:
		return QStringLiteral("emission");
	case FxGraphPortType::Motion:
		return QStringLiteral("motion");
	case FxGraphPortType::Curve:
		return QStringLiteral("curve");
	case FxGraphPortType::Color:
		return QStringLiteral("color");
	case FxGraphPortType::Event:
		return QStringLiteral("event");
	case FxGraphPortType::Scalar:
		return QStringLiteral("scalar");
	}
	return QStringLiteral("scalar");
}

QString fxGraphPropertyTypeId(FxGraphPropertyType type)
{
	switch (type) {
	case FxGraphPropertyType::Text:
		return QStringLiteral("text");
	case FxGraphPropertyType::Number:
		return QStringLiteral("number");
	case FxGraphPropertyType::Integer:
		return QStringLiteral("integer");
	case FxGraphPropertyType::Bool:
		return QStringLiteral("bool");
	case FxGraphPropertyType::Enum:
		return QStringLiteral("enum");
	case FxGraphPropertyType::Range:
		return QStringLiteral("range");
	case FxGraphPropertyType::Vec3:
		return QStringLiteral("vec3");
	case FxGraphPropertyType::Color:
		return QStringLiteral("color");
	case FxGraphPropertyType::Material:
		return QStringLiteral("material");
	case FxGraphPropertyType::Model:
		return QStringLiteral("model");
	case FxGraphPropertyType::Sound:
		return QStringLiteral("sound");
	case FxGraphPropertyType::SubEffect:
		return QStringLiteral("subeffect");
	case FxGraphPropertyType::ReadOnly:
		return QStringLiteral("readonly");
	}
	return QStringLiteral("text");
}

const FxGraphProperty* FxGraphNode::property(const QString& propId) const
{
	for (const FxGraphProperty& p : properties) {
		if (p.id == propId) {
			return &p;
		}
	}
	return nullptr;
}

QSizeF fxGraphNodeSize(const FxGraphNode& node)
{
	const int rows = std::max(static_cast<int>(node.inputs.size()), static_cast<int>(node.outputs.size()));
	double height = kFxGraphHeader + kFxGraphPadding;
	if (!node.subtitle.isEmpty()) {
		height += kFxGraphSubtitle;
	}
	height += std::max(1, rows) * kFxGraphPortRow;
	if (node.hasCurvePreview || node.hasColorPreview || node.hasTimingBar || !node.materialReference.isEmpty()) {
		height += kFxGraphVisualPreview + 4.0;
	}
	height += kFxGraphPadding;
	return {kFxGraphNodeWidth, height};
}

QString fxGraphNodeLabel(const FxGraphNode& node)
{
	if (node.stageIndex >= 0 && node.kind != QStringLiteral("stage")) {
		return QCoreApplication::translate("SlopStudioFxGraph", "Stage %1: %2").arg(node.stageIndex + 1).arg(node.title);
	}
	if (node.kind == QStringLiteral("output")) {
		return QCoreApplication::translate("SlopStudioFxGraph", "Effect Output: %1").arg(node.subtitle);
	}
	return node.title;
}

int FxGraph::indexOf(const QString& nodeId) const
{
	for (int i = 0; i < nodes.size(); ++i) {
		if (nodes.at(i).id == nodeId) {
			return i;
		}
	}
	return -1;
}

const FxGraphNode* FxGraph::node(const QString& nodeId) const
{
	const int idx = indexOf(nodeId);
	return idx >= 0 ? &nodes.at(idx) : nullptr;
}

FxGraph buildFxGraph(const FxDefinition& definition)
{
	FxGraph graph;
	graph.system = definition.system;
	graph.effectName = definition.name;

	const double cycle = std::max(0.25, definition.estimatedCycleSeconds());

	// 1. Effect Output Node (rightmost column).
	FxGraphNode output;
	output.id = QStringLiteral("output");
	output.kind = QStringLiteral("output");
	output.title = QCoreApplication::translate("SlopStudioFxGraph", "Effect Output");
	output.subtitle = QStringLiteral("%1 · %2").arg(fxSystemShortTag(definition.system), definition.name);
	output.line = definition.startLine;

	{
		FxGraphProperty nameProp;
		nameProp.id = QStringLiteral("name");
		nameProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Effect Name");
		nameProp.type = FxGraphPropertyType::Text;
		nameProp.value = definition.name;
		output.properties.push_back(nameProp);

		FxGraphProperty sysProp;
		sysProp.id = QStringLiteral("system");
		sysProp.label = QCoreApplication::translate("SlopStudioFxGraph", "FX System");
		sysProp.type = FxGraphPropertyType::Enum;
		sysProp.value = fxSystemId(definition.system);
		for (FxSystem s : fxSystems()) {
			sysProp.options << fxSystemId(s);
			sysProp.optionLabels << fxSystemDisplayName(s);
		}
		output.properties.push_back(sysProp);

		FxGraphProperty boundProp;
		boundProp.id = QStringLiteral("boundRadius");
		boundProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Bound Radius");
		boundProp.type = FxGraphPropertyType::Number;
		boundProp.value = fmtNum(definition.boundRadius);
		boundProp.minValue = 1.0;
		boundProp.maxValue = 8192.0;
		boundProp.step = 8.0;
		output.properties.push_back(boundProp);

		FxGraphProperty cutoffProp;
		cutoffProp.id = QStringLiteral("cutOffDistance");
		cutoffProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Cut-Off Distance");
		cutoffProp.type = FxGraphPropertyType::Number;
		cutoffProp.value = fmtNum(definition.cutOffDistance);
		cutoffProp.minValue = 0.0;
		cutoffProp.maxValue = 32768.0;
		cutoffProp.step = 64.0;
		output.properties.push_back(cutoffProp);

		FxGraphProperty repeatProp;
		repeatProp.id = QStringLiteral("repeatDelay");
		repeatProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Repeat Delay (s)");
		repeatProp.type = FxGraphPropertyType::Number;
		repeatProp.value = fmtNum(definition.repeatDelay);
		repeatProp.minValue = 0.0;
		repeatProp.maxValue = 60.0;
		repeatProp.step = 0.1;
		output.properties.push_back(repeatProp);

		FxGraphProperty bindProp;
		bindProp.id = QStringLiteral("bindTo");
		bindProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Bind Joint");
		bindProp.type = FxGraphPropertyType::Text;
		bindProp.value = definition.bindTo;
		output.properties.push_back(bindProp);

		FxGraphProperty cycleProp;
		cycleProp.id = QStringLiteral("cycle");
		cycleProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Estimated Cycle");
		cycleProp.type = FxGraphPropertyType::ReadOnly;
		cycleProp.value = QStringLiteral("%1 s").arg(fmtNum(cycle));
		output.properties.push_back(cycleProp);
	}

	// Layout coordinates (left -> right: module sub-nodes at X=40, stage nodes at X=340, output at X=640).
	constexpr double kColModules = 40.0;
	constexpr double kColStages = 340.0;
	constexpr double kColOutput = 640.0;
	constexpr double kRowGap = 16.0;
	constexpr double kStageGap = 28.0;

	double cursorY = 36.0;
	QVector<double> stageCentersY;

	for (int i = 0; i < definition.stages.size(); ++i) {
		const FxStage& s = definition.stages.at(i);
		const QString stageId = QStringLiteral("stage/%1").arg(i);
		output.inputs.push_back({stageId, s.name.isEmpty() ? QStringLiteral("Stage %1").arg(i + 1) : s.name, FxGraphPortType::Stage});

		const double stageTopY = cursorY;
		QVector<FxGraphNode> modules;

		// --- Appearance / Asset module ---
		if (fxStageKindIsVisual(s.kind)) {
			FxGraphNode app;
			app.id = stageId + QStringLiteral("/appearance");
			app.kind = QStringLiteral("appearance");
			app.stageKind = s.kind;
			app.stageIndex = i;
			app.line = s.sourceLine;
			app.inactive = !s.enabled;
			app.title = QCoreApplication::translate("SlopStudioFxGraph", "Appearance");
			app.subtitle = !s.material.isEmpty() ? s.material : (!s.model.isEmpty() ? s.model : fxBlendModeDisplayName(s.blend));
			app.materialReference = s.material;
			app.outputs.push_back({QStringLiteral("out"), QCoreApplication::translate("SlopStudioFxGraph", "Surface"), FxGraphPortType::Appearance});

			FxGraphProperty matProp;
			matProp.id = QStringLiteral("material");
			matProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Material / Shader");
			matProp.type = FxGraphPropertyType::Material;
			matProp.value = s.material;
			app.properties.push_back(matProp);

			if (s.kind == FxStageKind::Model) {
				FxGraphProperty modelProp;
				modelProp.id = QStringLiteral("model");
				modelProp.label = QCoreApplication::translate("SlopStudioFxGraph", "3D Model");
				modelProp.type = FxGraphPropertyType::Model;
				modelProp.value = s.model;
				app.properties.push_back(modelProp);
			}

			FxGraphProperty blendProp;
			blendProp.id = QStringLiteral("blend");
			blendProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Blend Mode");
			blendProp.type = FxGraphPropertyType::Enum;
			blendProp.value = fxBlendModeId(s.blend);
			addEnumOptions(blendProp, {
				{fxBlendModeId(FxBlendMode::Additive), fxBlendModeDisplayName(FxBlendMode::Additive)},
				{fxBlendModeId(FxBlendMode::Alpha), fxBlendModeDisplayName(FxBlendMode::Alpha)},
				{fxBlendModeId(FxBlendMode::Multiply), fxBlendModeDisplayName(FxBlendMode::Multiply)},
				{fxBlendModeId(FxBlendMode::Opaque), fxBlendModeDisplayName(FxBlendMode::Opaque)},
				{fxBlendModeId(FxBlendMode::Screen), fxBlendModeDisplayName(FxBlendMode::Screen)},
			});
			app.properties.push_back(blendProp);

			FxGraphProperty oriProp;
			oriProp.id = QStringLiteral("orientation");
			oriProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Orientation");
			oriProp.type = FxGraphPropertyType::Enum;
			oriProp.value = fxOrientationId(s.orientation);
			addEnumOptions(oriProp, {
				{fxOrientationId(FxOrientation::View), fxOrientationDisplayName(FxOrientation::View)},
				{fxOrientationId(FxOrientation::Aimed), fxOrientationDisplayName(FxOrientation::Aimed)},
				{fxOrientationId(FxOrientation::Oriented), fxOrientationDisplayName(FxOrientation::Oriented)},
				{fxOrientationId(FxOrientation::AxisX), fxOrientationDisplayName(FxOrientation::AxisX)},
				{fxOrientationId(FxOrientation::AxisY), fxOrientationDisplayName(FxOrientation::AxisY)},
				{fxOrientationId(FxOrientation::AxisZ), fxOrientationDisplayName(FxOrientation::AxisZ)},
				{fxOrientationId(FxOrientation::BeamCamera), fxOrientationDisplayName(FxOrientation::BeamCamera)},
				{fxOrientationId(FxOrientation::DecalSurface), fxOrientationDisplayName(FxOrientation::DecalSurface)},
			});
			app.properties.push_back(oriProp);

			FxGraphProperty tilingProp;
			tilingProp.id = QStringLiteral("tiling");
			tilingProp.label = QCoreApplication::translate("SlopStudioFxGraph", "UV Tiling");
			tilingProp.type = FxGraphPropertyType::Number;
			tilingProp.value = fmtNum(s.tiling);
			tilingProp.minValue = 0.1;
			tilingProp.maxValue = 32.0;
			tilingProp.step = 0.25;
			app.properties.push_back(tilingProp);

			if (s.kind == FxStageKind::Light) {
				FxGraphProperty noShadowProp;
				noShadowProp.id = QStringLiteral("noShadows");
				noShadowProp.label = QCoreApplication::translate("SlopStudioFxGraph", "No Shadows");
				noShadowProp.type = FxGraphPropertyType::Bool;
				noShadowProp.value = s.noShadows ? QStringLiteral("true") : QStringLiteral("false");
				app.properties.push_back(noShadowProp);
			}
			modules.push_back(std::move(app));
		}

		// --- Emission & Distribution module ---
		if (s.kind != FxStageKind::Sound && s.kind != FxStageKind::CameraShake && s.kind != FxStageKind::ScreenFlash) {
			FxGraphNode emitNode;
			emitNode.id = stageId + QStringLiteral("/emission");
			emitNode.kind = QStringLiteral("emission");
			emitNode.stageKind = s.kind;
			emitNode.stageIndex = i;
			emitNode.line = s.sourceLine;
			emitNode.inactive = !s.enabled;
			emitNode.title = QCoreApplication::translate("SlopStudioFxGraph", "Emission & Shape");
			if (s.emissionMode == FxEmissionMode::Continuous) {
				emitNode.subtitle = QCoreApplication::translate("SlopStudioFxGraph", "%1 /s · %2")
										.arg(fmtRange(s.rate), fxDistributionShapeDisplayName(s.distribution));
			} else {
				emitNode.subtitle = QCoreApplication::translate("SlopStudioFxGraph", "Count %1 · %2")
										.arg(fmtRange(s.count), fxDistributionShapeDisplayName(s.distribution));
			}
			emitNode.outputs.push_back({QStringLiteral("out"), QCoreApplication::translate("SlopStudioFxGraph", "Spawn"), FxGraphPortType::Emission});

			FxGraphProperty modeProp;
			modeProp.id = QStringLiteral("emissionMode");
			modeProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Emission Mode");
			modeProp.type = FxGraphPropertyType::Enum;
			modeProp.value = fxEmissionModeId(s.emissionMode);
			addEnumOptions(modeProp, {
				{fxEmissionModeId(FxEmissionMode::Single), fxEmissionModeDisplayName(FxEmissionMode::Single)},
				{fxEmissionModeId(FxEmissionMode::Burst), fxEmissionModeDisplayName(FxEmissionMode::Burst)},
				{fxEmissionModeId(FxEmissionMode::Continuous), fxEmissionModeDisplayName(FxEmissionMode::Continuous)},
				{fxEmissionModeId(FxEmissionMode::Trail), fxEmissionModeDisplayName(FxEmissionMode::Trail)},
			});
			emitNode.properties.push_back(modeProp);

			FxGraphProperty countProp;
			countProp.id = QStringLiteral("count");
			countProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Count (min .. max)");
			countProp.type = FxGraphPropertyType::Range;
			countProp.value = fmtRange(s.count);
			emitNode.properties.push_back(countProp);

			FxGraphProperty rateProp;
			rateProp.id = QStringLiteral("rate");
			rateProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Rate / sec");
			rateProp.type = FxGraphPropertyType::Range;
			rateProp.value = fmtRange(s.rate);
			emitNode.properties.push_back(rateProp);

			FxGraphProperty shapeProp;
			shapeProp.id = QStringLiteral("distribution");
			shapeProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Volume Shape");
			shapeProp.type = FxGraphPropertyType::Enum;
			shapeProp.value = fxDistributionShapeId(s.distribution);
			addEnumOptions(shapeProp, {
				{fxDistributionShapeId(FxDistributionShape::Point), fxDistributionShapeDisplayName(FxDistributionShape::Point)},
				{fxDistributionShapeId(FxDistributionShape::Box), fxDistributionShapeDisplayName(FxDistributionShape::Box)},
				{fxDistributionShapeId(FxDistributionShape::Sphere), fxDistributionShapeDisplayName(FxDistributionShape::Sphere)},
				{fxDistributionShapeId(FxDistributionShape::Cylinder), fxDistributionShapeDisplayName(FxDistributionShape::Cylinder)},
				{fxDistributionShapeId(FxDistributionShape::Ring), fxDistributionShapeDisplayName(FxDistributionShape::Ring)},
				{fxDistributionShapeId(FxDistributionShape::Line), fxDistributionShapeDisplayName(FxDistributionShape::Line)},
				{fxDistributionShapeId(FxDistributionShape::Spiral), fxDistributionShapeDisplayName(FxDistributionShape::Spiral)},
			});
			emitNode.properties.push_back(shapeProp);

			FxGraphProperty extProp;
			extProp.id = QStringLiteral("distributionSize");
			extProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Volume Size");
			extProp.type = FxGraphPropertyType::Vec3;
			extProp.value = fmtVec3(s.distributionSize);
			emitNode.properties.push_back(extProp);

			FxGraphProperty offProp;
			offProp.id = QStringLiteral("offset");
			offProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Origin Offset");
			offProp.type = FxGraphPropertyType::Vec3;
			offProp.value = fmtVec3(s.offset.min);
			emitNode.properties.push_back(offProp);

			if (s.kind == FxStageKind::Line || s.kind == FxStageKind::Cylinder || s.kind == FxStageKind::Electricity) {
				FxGraphProperty endProp;
				endProp.id = QStringLiteral("origin2");
				endProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Target Endpoint");
				endProp.type = FxGraphPropertyType::Vec3;
				endProp.value = fmtVec3(s.origin2);
				emitNode.properties.push_back(endProp);
			}
			modules.push_back(std::move(emitNode));
		}

		// --- Motion & Physics module ---
		if (s.kind == FxStageKind::Particle || s.kind == FxStageKind::Tail || s.kind == FxStageKind::Model
			|| s.kind == FxStageKind::Electricity || s.kind == FxStageKind::OrientedSprite) {
			FxGraphNode mot;
			mot.id = stageId + QStringLiteral("/motion");
			mot.kind = QStringLiteral("motion");
			mot.stageKind = s.kind;
			mot.stageIndex = i;
			mot.line = s.sourceLine;
			mot.inactive = !s.enabled;
			mot.title = s.kind == FxStageKind::Electricity
				? QCoreApplication::translate("SlopStudioFxGraph", "Lightning Jitter")
				: QCoreApplication::translate("SlopStudioFxGraph", "Motion & Physics");
			if (s.kind == FxStageKind::Electricity) {
				mot.subtitle = QCoreApplication::translate("SlopStudioFxGraph", "%1 forks · dev %2")
								   .arg(s.forks)
								   .arg(fmtNum(s.deviation));
			} else if (s.customPath != FxCustomPath::None) {
				mot.subtitle = fxCustomPathDisplayName(s.customPath);
			} else {
				mot.subtitle = QCoreApplication::translate("SlopStudioFxGraph", "%1 · grav %2")
								   .arg(fxDirectionModeDisplayName(s.directionMode), fmtRange(s.gravity));
			}
			mot.outputs.push_back({QStringLiteral("out"), QCoreApplication::translate("SlopStudioFxGraph", "Motion"), FxGraphPortType::Motion});

			if (s.kind == FxStageKind::Electricity) {
				FxGraphProperty forksProp;
				forksProp.id = QStringLiteral("forks");
				forksProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Branch Forks");
				forksProp.type = FxGraphPropertyType::Integer;
				forksProp.value = QString::number(s.forks);
				forksProp.minValue = 0;
				forksProp.maxValue = 12;
				forksProp.step = 1;
				mot.properties.push_back(forksProp);

				FxGraphProperty devProp;
				devProp.id = QStringLiteral("deviation");
				devProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Jitter Amplitude");
				devProp.type = FxGraphPropertyType::Number;
				devProp.value = fmtNum(s.deviation);
				devProp.minValue = 0.0;
				devProp.maxValue = 128.0;
				devProp.step = 1.0;
				mot.properties.push_back(devProp);

				FxGraphProperty rateProp;
				rateProp.id = QStringLiteral("jitterRate");
				rateProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Jitter Rate (Hz)");
				rateProp.type = FxGraphPropertyType::Number;
				rateProp.value = fmtNum(s.jitterRate);
				rateProp.minValue = 1.0;
				rateProp.maxValue = 60.0;
				rateProp.step = 1.0;
				mot.properties.push_back(rateProp);
			} else {
				FxGraphProperty dirProp;
				dirProp.id = QStringLiteral("directionMode");
				dirProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Direction Mode");
				dirProp.type = FxGraphPropertyType::Enum;
				dirProp.value = fxDirectionModeId(s.directionMode);
				addEnumOptions(dirProp, {
					{fxDirectionModeId(FxDirectionMode::Cone), fxDirectionModeDisplayName(FxDirectionMode::Cone)},
					{fxDirectionModeId(FxDirectionMode::Outward), fxDirectionModeDisplayName(FxDirectionMode::Outward)},
					{fxDirectionModeId(FxDirectionMode::VelocityRange), fxDirectionModeDisplayName(FxDirectionMode::VelocityRange)},
					{fxDirectionModeId(FxDirectionMode::Directional), fxDirectionModeDisplayName(FxDirectionMode::Directional)},
				});
				mot.properties.push_back(dirProp);

				FxGraphProperty speedProp;
				speedProp.id = QStringLiteral("speed");
				speedProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Speed (min .. max)");
				speedProp.type = FxGraphPropertyType::Range;
				speedProp.value = fmtRange(s.speed);
				mot.properties.push_back(speedProp);

				FxGraphProperty coneProp;
				coneProp.id = QStringLiteral("coneAngle");
				coneProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Cone Spread (deg)");
				coneProp.type = FxGraphPropertyType::Number;
				coneProp.value = fmtNum(s.coneAngle);
				coneProp.minValue = 0.0;
				coneProp.maxValue = 180.0;
				coneProp.step = 5.0;
				mot.properties.push_back(coneProp);

				FxGraphProperty velMinProp;
				velMinProp.id = QStringLiteral("velocityMin");
				velMinProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Velocity Min");
				velMinProp.type = FxGraphPropertyType::Vec3;
				velMinProp.value = fmtVec3(s.velocity.min);
				mot.properties.push_back(velMinProp);

				FxGraphProperty velMaxProp;
				velMaxProp.id = QStringLiteral("velocityMax");
				velMaxProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Velocity Max");
				velMaxProp.type = FxGraphPropertyType::Vec3;
				velMaxProp.value = fmtVec3(s.velocity.max);
				mot.properties.push_back(velMaxProp);

				FxGraphProperty gravProp;
				gravProp.id = QStringLiteral("gravity");
				gravProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Gravity");
				gravProp.type = FxGraphPropertyType::Range;
				gravProp.value = fmtRange(s.gravity);
				mot.properties.push_back(gravProp);

				FxGraphProperty bounceProp;
				bounceProp.id = QStringLiteral("bounce");
				bounceProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Ground Bounce");
				bounceProp.type = FxGraphPropertyType::Number;
				bounceProp.value = fmtNum(s.bounce);
				bounceProp.minValue = 0.0;
				bounceProp.maxValue = 1.0;
				bounceProp.step = 0.05;
				mot.properties.push_back(bounceProp);

				FxGraphProperty pathProp;
				pathProp.id = QStringLiteral("customPath");
				pathProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Custom Path");
				pathProp.type = FxGraphPropertyType::Enum;
				pathProp.value = fxCustomPathId(s.customPath);
				addEnumOptions(pathProp, {
					{fxCustomPathId(FxCustomPath::None), fxCustomPathDisplayName(FxCustomPath::None)},
					{fxCustomPathId(FxCustomPath::Helix), fxCustomPathDisplayName(FxCustomPath::Helix)},
					{fxCustomPathId(FxCustomPath::Orbit), fxCustomPathDisplayName(FxCustomPath::Orbit)},
					{fxCustomPathId(FxCustomPath::Flies), fxCustomPathDisplayName(FxCustomPath::Flies)},
					{fxCustomPathId(FxCustomPath::Drip), fxCustomPathDisplayName(FxCustomPath::Drip)},
				});
				mot.properties.push_back(pathProp);
			}
			modules.push_back(std::move(mot));
		}

		// --- Size / Radius Envelope module (with inline curve plot) ---
		if (fxStageKindIsVisual(s.kind) && s.kind != FxStageKind::ScreenFlash) {
			const bool isLight = (s.kind == FxStageKind::Light);
			const FxScalarEnvelope& env = isLight ? s.lightRadius : s.size;
			FxGraphNode sz;
			sz.id = stageId + QStringLiteral("/size");
			sz.kind = QStringLiteral("size");
			sz.stageKind = s.kind;
			sz.stageIndex = i;
			sz.line = s.sourceLine;
			sz.inactive = !s.enabled;
			sz.title = isLight ? QCoreApplication::translate("SlopStudioFxGraph", "Light Radius Curve")
							   : QCoreApplication::translate("SlopStudioFxGraph", "Size Curve");
			sz.subtitle = QStringLiteral("%1 → %2 (%3)").arg(fmtRange(env.start), fmtRange(env.end), fxCurveKindDisplayName(env.curve));
			sz.hasCurvePreview = true;
			sz.previewCurve = env.curve;
			sz.previewCurveStart = env.start.max;
			sz.previewCurveEnd = env.end.max;
			sz.outputs.push_back({QStringLiteral("out"), QCoreApplication::translate("SlopStudioFxGraph", "Size"), FxGraphPortType::Curve});

			FxGraphProperty startProp;
			startProp.id = QStringLiteral("sizeStart");
			startProp.label = isLight ? QCoreApplication::translate("SlopStudioFxGraph", "Start Radius")
									  : QCoreApplication::translate("SlopStudioFxGraph", "Start Size");
			startProp.type = FxGraphPropertyType::Range;
			startProp.value = fmtRange(env.start);
			sz.properties.push_back(startProp);

			FxGraphProperty endProp;
			endProp.id = QStringLiteral("sizeEnd");
			endProp.label = isLight ? QCoreApplication::translate("SlopStudioFxGraph", "End Radius")
									: QCoreApplication::translate("SlopStudioFxGraph", "End Size");
			endProp.type = FxGraphPropertyType::Range;
			endProp.value = fmtRange(env.end);
			sz.properties.push_back(endProp);

			sz.properties.push_back(makeCurveProperty(QStringLiteral("sizeCurve"),
				QCoreApplication::translate("SlopStudioFxGraph", "Curve Shape"), env.curve));

			if (s.kind == FxStageKind::Tail || s.kind == FxStageKind::Line) {
				FxGraphProperty lenStart;
				lenStart.id = QStringLiteral("lengthStart");
				lenStart.label = QCoreApplication::translate("SlopStudioFxGraph", "Start Length");
				lenStart.type = FxGraphPropertyType::Range;
				lenStart.value = fmtRange(s.length.start);
				sz.properties.push_back(lenStart);

				FxGraphProperty lenEnd;
				lenEnd.id = QStringLiteral("lengthEnd");
				lenEnd.label = QCoreApplication::translate("SlopStudioFxGraph", "End Length");
				lenEnd.type = FxGraphPropertyType::Range;
				lenEnd.value = fmtRange(s.length.end);
				sz.properties.push_back(lenEnd);
			}
			modules.push_back(std::move(sz));
		}

		// --- Colour & Alpha Ramp module (with inline gradient bar) ---
		if (fxStageKindIsVisual(s.kind)) {
			FxGraphNode col;
			col.id = stageId + QStringLiteral("/color");
			col.kind = QStringLiteral("color");
			col.stageKind = s.kind;
			col.stageIndex = i;
			col.line = s.sourceLine;
			col.inactive = !s.enabled;
			col.title = QCoreApplication::translate("SlopStudioFxGraph", "Colour & Alpha");
			col.subtitle = QStringLiteral("α %1 → %2 · %3")
							   .arg(fmtRange(s.alpha.start), fmtRange(s.alpha.end), fxCurveKindDisplayName(s.color.curve));
			col.hasColorPreview = true;
			FxColor sc = s.color.startMin;
			sc.a = static_cast<float>(std::clamp(s.alpha.start.max, 0.0, 1.0));
			FxColor ec = s.color.endMin;
			ec.a = static_cast<float>(std::clamp(s.alpha.end.min, 0.0, 1.0));
			col.previewStartColor = sc.toQColor();
			col.previewEndColor = ec.toQColor();
			col.outputs.push_back({QStringLiteral("out"), QCoreApplication::translate("SlopStudioFxGraph", "Colour"), FxGraphPortType::Color});

			FxGraphProperty scProp;
			scProp.id = QStringLiteral("colorStart");
			scProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Start Colour");
			scProp.type = FxGraphPropertyType::Color;
			scProp.value = fmtColor(s.color.startMin);
			col.properties.push_back(scProp);

			FxGraphProperty ecProp;
			ecProp.id = QStringLiteral("colorEnd");
			ecProp.label = QCoreApplication::translate("SlopStudioFxGraph", "End Colour");
			ecProp.type = FxGraphPropertyType::Color;
			ecProp.value = fmtColor(s.color.endMin);
			col.properties.push_back(ecProp);

			FxGraphProperty asProp;
			asProp.id = QStringLiteral("alphaStart");
			asProp.label = QCoreApplication::translate("SlopStudioFxGraph", "Start Alpha");
			asProp.type = FxGraphPropertyType::Range;
			asProp.value = fmtRange(s.alpha.start);
			col.properties.push_back(asProp);

			FxGraphProperty aeProp;
			aeProp.id = QStringLiteral("alphaEnd");
			aeProp.label = QCoreApplication::translate("SlopStudioFxGraph", "End Alpha");
			aeProp.type = FxGraphPropertyType::Range;
			aeProp.value = fmtRange(s.alpha.end);
			col.properties.push_back(aeProp);

			col.properties.push_back(makeCurveProperty(QStringLiteral("colorCurve"),
				QCoreApplication::translate("SlopStudioFxGraph", "Colour Curve"), s.color.curve));
			col.properties.push_back(makeCurveProperty(QStringLiteral("alphaCurve"),
				QCoreApplication::translate("SlopStudioFxGraph", "Alpha Curve"), s.alpha.curve));
			modules.push_back(std::move(col));
		}

		// --- Non-visual Event module (Sound / Camera Shake / Sub-Effect) ---
		if (!fxStageKindIsVisual(s.kind) || !s.fireSibling.isEmpty()) {
			FxGraphNode ev;
			ev.id = stageId + QStringLiteral("/event");
			ev.kind = QStringLiteral("event");
			ev.stageKind = s.kind;
			ev.stageIndex = i;
			ev.line = s.sourceLine;
			ev.inactive = !s.enabled;
			if (s.kind == FxStageKind::Sound) {
				ev.title = QCoreApplication::translate("SlopStudioFxGraph", "Sound Cue");
				ev.subtitle = s.sound.isEmpty() ? QCoreApplication::translate("SlopStudioFxGraph", "(no sound)") : s.sound;
				FxGraphProperty snd;
				snd.id = QStringLiteral("sound");
				snd.label = QCoreApplication::translate("SlopStudioFxGraph", "Sound Shader / File");
				snd.type = FxGraphPropertyType::Sound;
				snd.value = s.sound;
				ev.properties.push_back(snd);

				FxGraphProperty vol;
				vol.id = QStringLiteral("volume");
				vol.label = QCoreApplication::translate("SlopStudioFxGraph", "Volume");
				vol.type = FxGraphPropertyType::Number;
				vol.value = fmtNum(s.volume);
				vol.minValue = 0.0;
				vol.maxValue = 2.0;
				vol.step = 0.05;
				ev.properties.push_back(vol);

				FxGraphProperty pitch;
				pitch.id = QStringLiteral("pitchShift");
				pitch.label = QCoreApplication::translate("SlopStudioFxGraph", "Pitch Shift");
				pitch.type = FxGraphPropertyType::Range;
				pitch.value = fmtRange(s.pitchShift);
				ev.properties.push_back(pitch);
			} else if (s.kind == FxStageKind::CameraShake) {
				ev.title = QCoreApplication::translate("SlopStudioFxGraph", "Camera Impulse");
				ev.subtitle = QCoreApplication::translate("SlopStudioFxGraph", "Amp %1 · Radius %2")
								  .arg(fmtNum(s.shakeAmplitude), fmtNum(s.shakeDistance));
				FxGraphProperty amp;
				amp.id = QStringLiteral("shakeAmplitude");
				amp.label = QCoreApplication::translate("SlopStudioFxGraph", "Shake Amplitude");
				amp.type = FxGraphPropertyType::Number;
				amp.value = fmtNum(s.shakeAmplitude);
				amp.minValue = 0.0;
				amp.maxValue = 64.0;
				amp.step = 0.5;
				ev.properties.push_back(amp);

				FxGraphProperty dist;
				dist.id = QStringLiteral("shakeDistance");
				dist.label = QCoreApplication::translate("SlopStudioFxGraph", "Shake Radius");
				dist.type = FxGraphPropertyType::Number;
				dist.value = fmtNum(s.shakeDistance);
				dist.minValue = 16.0;
				dist.maxValue = 8192.0;
				dist.step = 32.0;
				ev.properties.push_back(dist);
			} else {
				ev.title = QCoreApplication::translate("SlopStudioFxGraph", "Trigger / Sub-Effect");
				ev.subtitle = !s.subEffect.isEmpty() ? s.subEffect : s.fireSibling;
				FxGraphProperty sub;
				sub.id = QStringLiteral("subEffect");
				sub.label = QCoreApplication::translate("SlopStudioFxGraph", "Sub-Effect / Entity");
				sub.type = FxGraphPropertyType::SubEffect;
				sub.value = s.subEffect;
				ev.properties.push_back(sub);

				FxGraphProperty fire;
				fire.id = QStringLiteral("fireSibling");
				fire.label = QCoreApplication::translate("SlopStudioFxGraph", "Fire Sibling");
				fire.type = FxGraphPropertyType::Text;
				fire.value = s.fireSibling;
				ev.properties.push_back(fire);
			}
			ev.outputs.push_back({QStringLiteral("out"), QCoreApplication::translate("SlopStudioFxGraph", "Event"), FxGraphPortType::Event});
			modules.push_back(std::move(ev));
		}

		// Place module nodes vertically in column 0.
		for (FxGraphNode& mod : modules) {
			mod.position = {kColModules, cursorY};
			cursorY += fxGraphNodeSize(mod).height() + kRowGap;
		}
		const double stageBottomY = std::max(stageTopY + 90.0, cursorY - kRowGap);

		// --- Stage node (column 1) ---
		FxGraphNode st;
		st.id = stageId;
		st.kind = QStringLiteral("stage");
		st.stageKind = s.kind;
		st.stageIndex = i;
		st.line = s.sourceLine;
		st.removable = true;
		st.reorderable = true;
		st.inactive = !s.enabled;
		st.title = s.name.isEmpty() ? QCoreApplication::translate("SlopStudioFxGraph", "Stage %1").arg(i + 1) : s.name;
		st.subtitle = QStringLiteral("%1 · %2s → %3s")
						  .arg(fxStageKindDisplayName(s.kind), fmtNum(s.delay.min), fmtNum(s.effectiveEndTime()));
		st.hasTimingBar = true;
		st.timingStartFraction = std::clamp(s.delay.min / cycle, 0.0, 1.0);
		st.timingEndFraction = std::clamp(s.effectiveEndTime() / cycle, st.timingStartFraction + 0.02, 1.0);

		for (const FxGraphNode& mod : modules) {
			const FxGraphPortType ptype = mod.outputs.isEmpty() ? FxGraphPortType::Scalar : mod.outputs.first().type;
			const QString plabel = mod.outputs.isEmpty() ? mod.title : mod.outputs.first().label;
			st.inputs.push_back({mod.kind, plabel, ptype});
			graph.links.push_back({mod.id, QStringLiteral("out"), stageId, mod.kind});
		}
		st.outputs.push_back({QStringLiteral("out"), QCoreApplication::translate("SlopStudioFxGraph", "Stage"), FxGraphPortType::Stage});

		{
			FxGraphProperty nameP;
			nameP.id = QStringLiteral("name");
			nameP.label = QCoreApplication::translate("SlopStudioFxGraph", "Stage Name");
			nameP.type = FxGraphPropertyType::Text;
			nameP.value = s.name;
			st.properties.push_back(nameP);

			FxGraphProperty kindP;
			kindP.id = QStringLiteral("kind");
			kindP.label = QCoreApplication::translate("SlopStudioFxGraph", "Stage Type");
			kindP.type = FxGraphPropertyType::Enum;
			kindP.value = fxStageKindId(s.kind);
			for (FxStageKind k : fxStageKinds()) {
				kindP.options << fxStageKindId(k);
				kindP.optionLabels << fxStageKindDisplayName(k);
			}
			st.properties.push_back(kindP);

			FxGraphProperty enP;
			enP.id = QStringLiteral("enabled");
			enP.label = QCoreApplication::translate("SlopStudioFxGraph", "Enabled");
			enP.type = FxGraphPropertyType::Bool;
			enP.value = s.enabled ? QStringLiteral("true") : QStringLiteral("false");
			st.properties.push_back(enP);

			FxGraphProperty delayP;
			delayP.id = QStringLiteral("delay");
			delayP.label = QCoreApplication::translate("SlopStudioFxGraph", "Delay (s)");
			delayP.type = FxGraphPropertyType::Range;
			delayP.value = fmtRange(s.delay);
			st.properties.push_back(delayP);

			FxGraphProperty durP;
			durP.id = QStringLiteral("duration");
			durP.label = QCoreApplication::translate("SlopStudioFxGraph", "Duration (s)");
			durP.type = FxGraphPropertyType::Range;
			durP.value = fmtRange(s.duration);
			st.properties.push_back(durP);

			FxGraphProperty lifeP;
			lifeP.id = QStringLiteral("life");
			lifeP.label = QCoreApplication::translate("SlopStudioFxGraph", "Particle Life (s)");
			lifeP.type = FxGraphPropertyType::Range;
			lifeP.value = fmtRange(s.life);
			st.properties.push_back(lifeP);

			FxGraphProperty lockedP;
			lockedP.id = QStringLiteral("locked");
			lockedP.label = QCoreApplication::translate("SlopStudioFxGraph", "Locked to Emitter");
			lockedP.type = FxGraphPropertyType::Bool;
			lockedP.value = s.locked ? QStringLiteral("true") : QStringLiteral("false");
			st.properties.push_back(lockedP);

			FxGraphProperty physP;
			physP.id = QStringLiteral("usePhysics");
			physP.label = QCoreApplication::translate("SlopStudioFxGraph", "Ground Physics");
			physP.type = FxGraphPropertyType::Bool;
			physP.value = s.usePhysics ? QStringLiteral("true") : QStringLiteral("false");
			st.properties.push_back(physP);
		}

		const QSizeF stSize = fxGraphNodeSize(st);
		const double stageCenterY = (stageTopY + stageBottomY) * 0.5;
		st.position = {kColStages, std::max(stageTopY, stageCenterY - stSize.height() * 0.5)};
		stageCentersY.push_back(st.position.y() + stSize.height() * 0.5);

		for (FxGraphNode& mod : modules) {
			graph.nodes.push_back(std::move(mod));
		}
		graph.nodes.push_back(std::move(st));
		graph.links.push_back({stageId, QStringLiteral("out"), QStringLiteral("output"), stageId});

		cursorY = std::max(cursorY, stageBottomY) + kStageGap;
	}

	const QSizeF outSize = fxGraphNodeSize(output);
	const double midY = stageCentersY.isEmpty() ? 48.0 : (stageCentersY.first() + stageCentersY.last()) * 0.5 - outSize.height() * 0.5;
	output.position = {kColOutput, std::max(36.0, midY)};
	graph.nodes.push_back(std::move(output));
	return graph;
}

QVector<FxGraphStageTemplate> fxGraphStageTemplates()
{
	return {
		{QStringLiteral("particle"), FxStageKind::Particle, QCoreApplication::translate("SlopStudioFxGraph", "Particles"),
			QCoreApplication::translate("SlopStudioFxGraph", "Particle Burst / Emitter"),
			QCoreApplication::translate("SlopStudioFxGraph", "Camera-facing billboard sparks, embers, fireballs or smoke puffs.")},
		{QStringLiteral("oriented"), FxStageKind::OrientedSprite, QCoreApplication::translate("SlopStudioFxGraph", "Particles"),
			QCoreApplication::translate("SlopStudioFxGraph", "Oriented Quad / Shockwave Ring"),
			QCoreApplication::translate("SlopStudioFxGraph", "World-aligned ring or flare expanding on a fixed plane.")},
		{QStringLiteral("tail"), FxStageKind::Tail, QCoreApplication::translate("SlopStudioFxGraph", "Particles"),
			QCoreApplication::translate("SlopStudioFxGraph", "Velocity Streak / Tail"),
			QCoreApplication::translate("SlopStudioFxGraph", "Sparks stretched dynamically along their velocity vector.")},
		{QStringLiteral("line"), FxStageKind::Line, QCoreApplication::translate("SlopStudioFxGraph", "Beams & Trails"),
			QCoreApplication::translate("SlopStudioFxGraph", "Energy Beam / Line"),
			QCoreApplication::translate("SlopStudioFxGraph", "Camera-aligned beam connecting origin to target endpoint.")},
		{QStringLiteral("trail"), FxStageKind::Trail, QCoreApplication::translate("SlopStudioFxGraph", "Beams & Trails"),
			QCoreApplication::translate("SlopStudioFxGraph", "Motion Ribbon Trail"),
			QCoreApplication::translate("SlopStudioFxGraph", "Continuous linked ribbon trailing a moving emitter.")},
		{QStringLiteral("electricity"), FxStageKind::Electricity, QCoreApplication::translate("SlopStudioFxGraph", "Beams & Trails"),
			QCoreApplication::translate("SlopStudioFxGraph", "Electricity / Lightning Arc"),
			QCoreApplication::translate("SlopStudioFxGraph", "Procedural jagged 3D lightning bolt with branching forks.")},
		{QStringLiteral("cylinder"), FxStageKind::Cylinder, QCoreApplication::translate("SlopStudioFxGraph", "Geometry"),
			QCoreApplication::translate("SlopStudioFxGraph", "3D Energy Cylinder"),
			QCoreApplication::translate("SlopStudioFxGraph", "Tapered 3D cylinder or blast shell mesh.")},
		{QStringLiteral("model"), FxStageKind::Model, QCoreApplication::translate("SlopStudioFxGraph", "Geometry"),
			QCoreApplication::translate("SlopStudioFxGraph", "3D Model / Debris Chunks"),
			QCoreApplication::translate("SlopStudioFxGraph", "Tumbling 3D mesh or physics debris chunks.")},
		{QStringLiteral("light"), FxStageKind::Light, QCoreApplication::translate("SlopStudioFxGraph", "Lighting & Surface"),
			QCoreApplication::translate("SlopStudioFxGraph", "Dynamic 3D Point Light"),
			QCoreApplication::translate("SlopStudioFxGraph", "Illuminates the 3D floor, wall and debris with animated radius and colour.")},
		{QStringLiteral("decal"), FxStageKind::Decal, QCoreApplication::translate("SlopStudioFxGraph", "Lighting & Surface"),
			QCoreApplication::translate("SlopStudioFxGraph", "Surface Decal / Scorch"),
			QCoreApplication::translate("SlopStudioFxGraph", "Impact decal projected onto the ground or wall surface.")},
		{QStringLiteral("sound"), FxStageKind::Sound, QCoreApplication::translate("SlopStudioFxGraph", "Events & Audio"),
			QCoreApplication::translate("SlopStudioFxGraph", "Sound Cue"),
			QCoreApplication::translate("SlopStudioFxGraph", "Plays a sound shader or WAV sample on trigger.")},
		{QStringLiteral("shake"), FxStageKind::CameraShake, QCoreApplication::translate("SlopStudioFxGraph", "Events & Audio"),
			QCoreApplication::translate("SlopStudioFxGraph", "Camera Shake"),
			QCoreApplication::translate("SlopStudioFxGraph", "Applies distance-attenuated camera impact shake.")},
		{QStringLiteral("flash"), FxStageKind::ScreenFlash, QCoreApplication::translate("SlopStudioFxGraph", "Events & Audio"),
			QCoreApplication::translate("SlopStudioFxGraph", "Screen Flash"),
			QCoreApplication::translate("SlopStudioFxGraph", "Brief full-frame flash tint on detonation.")},
		{QStringLiteral("subeffect"), FxStageKind::SubEffect, QCoreApplication::translate("SlopStudioFxGraph", "Events & Audio"),
			QCoreApplication::translate("SlopStudioFxGraph", "Sub-Effect / Launch"),
			QCoreApplication::translate("SlopStudioFxGraph", "Triggers a child FX, particle declaration or entity launch.")},
	};
}

QString fxGraphEditKindId(FxGraphEditKind kind)
{
	switch (kind) {
	case FxGraphEditKind::SetProperty:
		return QStringLiteral("set");
	case FxGraphEditKind::AddStage:
		return QStringLiteral("add-stage");
	case FxGraphEditKind::DuplicateStage:
		return QStringLiteral("duplicate-stage");
	case FxGraphEditKind::RemoveStage:
		return QStringLiteral("remove-stage");
	case FxGraphEditKind::MoveStage:
		return QStringLiteral("move-stage");
	case FxGraphEditKind::ToggleStageEnabled:
		return QStringLiteral("toggle-stage");
	case FxGraphEditKind::RenameEffect:
		return QStringLiteral("rename");
	case FxGraphEditKind::ConvertSystem:
		return QStringLiteral("convert-system");
	}
	return QStringLiteral("set");
}

bool fxGraphEditKindFromId(const QString& id, FxGraphEditKind* out)
{
	const QString k = id.trimmed().toLower();
	FxGraphEditKind kind = FxGraphEditKind::SetProperty;
	if (k == QStringLiteral("set") || k == QStringLiteral("set-property")) {
		kind = FxGraphEditKind::SetProperty;
	} else if (k == QStringLiteral("add-stage") || k == QStringLiteral("add")) {
		kind = FxGraphEditKind::AddStage;
	} else if (k == QStringLiteral("duplicate-stage") || k == QStringLiteral("duplicate")) {
		kind = FxGraphEditKind::DuplicateStage;
	} else if (k == QStringLiteral("remove-stage") || k == QStringLiteral("remove")) {
		kind = FxGraphEditKind::RemoveStage;
	} else if (k == QStringLiteral("move-stage") || k == QStringLiteral("move")) {
		kind = FxGraphEditKind::MoveStage;
	} else if (k == QStringLiteral("toggle-stage") || k == QStringLiteral("toggle")) {
		kind = FxGraphEditKind::ToggleStageEnabled;
	} else if (k == QStringLiteral("rename")) {
		kind = FxGraphEditKind::RenameEffect;
	} else if (k == QStringLiteral("convert-system") || k == QStringLiteral("convert")) {
		kind = FxGraphEditKind::ConvertSystem;
	} else {
		return false;
	}
	if (out) {
		*out = kind;
	}
	return true;
}

QVector<FxGraphIdMove> fxGraphIdMoves(const FxGraph& graph, const FxGraphEdit& edit)
{
	QVector<FxGraphIdMove> moves;
	const FxGraphNode* target = graph.node(edit.node);
	if (!target || target->stageIndex < 0) {
		return moves;
	}
	int stageCount = 0;
	for (const FxGraphNode& n : graph.nodes) {
		if (n.kind == QStringLiteral("stage")) {
			stageCount = std::max(stageCount, n.stageIndex + 1);
		}
	}
	const int idx = target->stageIndex;
	if (edit.kind == FxGraphEditKind::RemoveStage) {
		moves.push_back({QStringLiteral("stage/%1").arg(idx), QString()});
		for (int s = idx + 1; s < stageCount; ++s) {
			moves.push_back({QStringLiteral("stage/%1").arg(s), QStringLiteral("stage/%1").arg(s - 1)});
		}
	} else if (edit.kind == FxGraphEditKind::MoveStage && edit.step != 0) {
		const int dst = std::clamp(idx + (edit.step < 0 ? -1 : 1), 0, stageCount - 1);
		if (dst != idx) {
			moves.push_back({QStringLiteral("stage/%1").arg(idx), QStringLiteral("stage/%1").arg(dst)});
			moves.push_back({QStringLiteral("stage/%1").arg(dst), QStringLiteral("stage/%1").arg(idx)});
		}
	} else if (edit.kind == FxGraphEditKind::DuplicateStage) {
		for (int s = idx + 1; s < stageCount; ++s) {
			moves.push_back({QStringLiteral("stage/%1").arg(s), QStringLiteral("stage/%1").arg(s + 1)});
		}
	}
	return moves;
}

QString remapFxGraphId(const QString& id, const QVector<FxGraphIdMove>& moves)
{
	for (const FxGraphIdMove& move : moves) {
		if (id == move.from) {
			return move.to;
		}
		const QString prefix = move.from + QLatin1Char('/');
		if (id.startsWith(prefix)) {
			if (move.to.isEmpty()) {
				return {};
			}
			return move.to + id.mid(move.from.size());
		}
	}
	return id;
}

namespace {

int stageIndexFromNodeId(const QString& nodeId)
{
	if (!nodeId.startsWith(QStringLiteral("stage/"))) {
		return -1;
	}
	const QString rest = nodeId.mid(6);
	const qsizetype slash = rest.indexOf(QLatin1Char('/'));
	bool ok = false;
	const int idx = (slash >= 0 ? rest.left(slash) : rest).toInt(&ok);
	return ok ? idx : -1;
}

bool applyPropertyToDefinition(FxDefinition& def, const QString& nodeId, const QString& propId, const QString& value, QString* error)
{
	if (nodeId == QStringLiteral("output")) {
		if (propId == QStringLiteral("name")) {
			if (!isValidFxName(value, def.system)) {
				if (error) {
					*error = QCoreApplication::translate("SlopStudioFxGraph", "Invalid effect name '%1'.").arg(value);
				}
				return false;
			}
			def.name = value.trimmed();
			return true;
		}
		if (propId == QStringLiteral("system")) {
			FxSystem sys = FxSystem::Unknown;
			if (!fxSystemFromId(value, &sys)) {
				if (error) {
					*error = QCoreApplication::translate("SlopStudioFxGraph", "Unknown FX system '%1'.").arg(value);
				}
				return false;
			}
			def.system = sys;
			return true;
		}
		if (propId == QStringLiteral("boundRadius")) {
			double v = 64.0;
			if (!parseDouble(value, &v)) {
				return false;
			}
			def.boundRadius = std::clamp(v, 1.0, 16384.0);
			return true;
		}
		if (propId == QStringLiteral("cutOffDistance")) {
			double v = 0.0;
			if (!parseDouble(value, &v)) {
				return false;
			}
			def.cutOffDistance = std::max(0.0, v);
			return true;
		}
		if (propId == QStringLiteral("repeatDelay")) {
			double v = 0.0;
			if (!parseDouble(value, &v)) {
				return false;
			}
			def.repeatDelay = std::max(0.0, v);
			return true;
		}
		if (propId == QStringLiteral("bindTo")) {
			def.bindTo = value.trimmed();
			return true;
		}
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFxGraph", "Unknown effect property '%1'.").arg(propId);
		}
		return false;
	}

	const int idx = stageIndexFromNodeId(nodeId);
	if (idx < 0 || idx >= def.stages.size()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFxGraph", "Stage node '%1' was not found.").arg(nodeId);
		}
		return false;
	}
	FxStage& s = def.stages[idx];

	if (propId == QStringLiteral("name")) {
		s.name = value.trimmed();
		return true;
	}
	if (propId == QStringLiteral("kind")) {
		FxStageKind k = FxStageKind::Particle;
		if (!fxStageKindFromId(value, &k)) {
			return false;
		}
		s.kind = k;
		return true;
	}
	if (propId == QStringLiteral("enabled")) {
		s.enabled = parseBoolText(value);
		return true;
	}
	if (propId == QStringLiteral("delay")) {
		return parseRangeText(value, &s.delay);
	}
	if (propId == QStringLiteral("duration")) {
		if (!parseRangeText(value, &s.duration)) {
			return false;
		}
		s.duration.min = std::max(0.02, s.duration.min);
		s.duration.max = std::max(s.duration.min, s.duration.max);
		return true;
	}
	if (propId == QStringLiteral("life")) {
		if (!parseRangeText(value, &s.life)) {
			return false;
		}
		s.life.min = std::max(0.02, s.life.min);
		s.life.max = std::max(s.life.min, s.life.max);
		return true;
	}
	if (propId == QStringLiteral("locked")) {
		s.locked = parseBoolText(value);
		return true;
	}
	if (propId == QStringLiteral("usePhysics")) {
		s.usePhysics = parseBoolText(value);
		return true;
	}
	if (propId == QStringLiteral("material")) {
		s.material = value.trimmed();
		return true;
	}
	if (propId == QStringLiteral("model")) {
		s.model = value.trimmed();
		return true;
	}
	if (propId == QStringLiteral("sound")) {
		s.sound = value.trimmed();
		return true;
	}
	if (propId == QStringLiteral("subEffect")) {
		s.subEffect = value.trimmed();
		return true;
	}
	if (propId == QStringLiteral("fireSibling")) {
		s.fireSibling = value.trimmed();
		return true;
	}
	if (propId == QStringLiteral("blend")) {
		return fxBlendModeFromId(value, &s.blend);
	}
	if (propId == QStringLiteral("orientation")) {
		return fxOrientationFromId(value, &s.orientation);
	}
	if (propId == QStringLiteral("tiling")) {
		double v = 1.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.tiling = std::clamp(v, 0.05, 64.0);
		return true;
	}
	if (propId == QStringLiteral("noShadows")) {
		s.noShadows = parseBoolText(value);
		return true;
	}
	if (propId == QStringLiteral("emissionMode")) {
		return fxEmissionModeFromId(value, &s.emissionMode);
	}
	if (propId == QStringLiteral("count")) {
		if (!parseRangeText(value, &s.count)) {
			return false;
		}
		s.count.min = std::clamp(s.count.min, 1.0, 2000.0);
		s.count.max = std::clamp(s.count.max, s.count.min, 2000.0);
		return true;
	}
	if (propId == QStringLiteral("rate")) {
		if (!parseRangeText(value, &s.rate)) {
			return false;
		}
		s.rate.min = std::clamp(s.rate.min, 0.1, 1000.0);
		s.rate.max = std::clamp(s.rate.max, s.rate.min, 1000.0);
		return true;
	}
	if (propId == QStringLiteral("distribution")) {
		return fxDistributionShapeFromId(value, &s.distribution);
	}
	if (propId == QStringLiteral("distributionSize")) {
		return parseVec3Text(value, &s.distributionSize);
	}
	if (propId == QStringLiteral("offset")) {
		QVector3D v;
		if (!parseVec3Text(value, &v)) {
			return false;
		}
		s.offset = FxVec3Range::uniform(v);
		return true;
	}
	if (propId == QStringLiteral("origin2")) {
		return parseVec3Text(value, &s.origin2);
	}
	if (propId == QStringLiteral("directionMode")) {
		return fxDirectionModeFromId(value, &s.directionMode);
	}
	if (propId == QStringLiteral("speed")) {
		return parseRangeText(value, &s.speed);
	}
	if (propId == QStringLiteral("coneAngle")) {
		double v = 35.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.coneAngle = std::clamp(v, 0.0, 180.0);
		return true;
	}
	if (propId == QStringLiteral("velocityMin")) {
		return parseVec3Text(value, &s.velocity.min);
	}
	if (propId == QStringLiteral("velocityMax")) {
		return parseVec3Text(value, &s.velocity.max);
	}
	if (propId == QStringLiteral("gravity")) {
		return parseRangeText(value, &s.gravity);
	}
	if (propId == QStringLiteral("bounce")) {
		double v = 0.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.bounce = std::clamp(v, 0.0, 1.0);
		if (s.bounce > 0.0) {
			s.usePhysics = true;
		}
		return true;
	}
	if (propId == QStringLiteral("customPath")) {
		return fxCustomPathFromId(value, &s.customPath);
	}
	if (propId == QStringLiteral("forks")) {
		double v = 2.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.forks = std::clamp(static_cast<int>(std::lround(v)), 0, 12);
		return true;
	}
	if (propId == QStringLiteral("deviation")) {
		double v = 12.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.deviation = std::clamp(v, 0.0, 256.0);
		return true;
	}
	if (propId == QStringLiteral("jitterRate")) {
		double v = 18.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.jitterRate = std::clamp(v, 1.0, 120.0);
		return true;
	}
	if (propId == QStringLiteral("sizeStart")) {
		return parseRangeText(value, s.kind == FxStageKind::Light ? &s.lightRadius.start : &s.size.start);
	}
	if (propId == QStringLiteral("sizeEnd")) {
		return parseRangeText(value, s.kind == FxStageKind::Light ? &s.lightRadius.end : &s.size.end);
	}
	if (propId == QStringLiteral("sizeCurve")) {
		return fxCurveKindFromId(value, s.kind == FxStageKind::Light ? &s.lightRadius.curve : &s.size.curve);
	}
	if (propId == QStringLiteral("lengthStart")) {
		return parseRangeText(value, &s.length.start);
	}
	if (propId == QStringLiteral("lengthEnd")) {
		return parseRangeText(value, &s.length.end);
	}
	if (propId == QStringLiteral("colorStart")) {
		if (!parseColorText(value, &s.color.startMin)) {
			return false;
		}
		s.color.startMax = s.color.startMin;
		return true;
	}
	if (propId == QStringLiteral("colorEnd")) {
		if (!parseColorText(value, &s.color.endMin)) {
			return false;
		}
		s.color.endMax = s.color.endMin;
		return true;
	}
	if (propId == QStringLiteral("alphaStart")) {
		return parseRangeText(value, &s.alpha.start);
	}
	if (propId == QStringLiteral("alphaEnd")) {
		return parseRangeText(value, &s.alpha.end);
	}
	if (propId == QStringLiteral("colorCurve")) {
		return fxCurveKindFromId(value, &s.color.curve);
	}
	if (propId == QStringLiteral("alphaCurve")) {
		return fxCurveKindFromId(value, &s.alpha.curve);
	}
	if (propId == QStringLiteral("volume")) {
		double v = 1.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.volume = std::clamp(v, 0.0, 2.0);
		return true;
	}
	if (propId == QStringLiteral("pitchShift")) {
		return parseRangeText(value, &s.pitchShift);
	}
	if (propId == QStringLiteral("shakeAmplitude")) {
		double v = 6.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.shakeAmplitude = std::clamp(v, 0.0, 128.0);
		return true;
	}
	if (propId == QStringLiteral("shakeDistance")) {
		double v = 512.0;
		if (!parseDouble(value, &v)) {
			return false;
		}
		s.shakeDistance = std::clamp(v, 16.0, 16384.0);
		return true;
	}

	if (error) {
		*error = QCoreApplication::translate("SlopStudioFxGraph", "Unknown stage property '%1'.").arg(propId);
	}
	return false;
}

} // namespace

FxGraphEditResult applyFxGraphEdit(const QString& scriptText, const QString& sourcePath, const QString& effectName,
	const FxGraphEdit& edit, FxSystem systemHint)
{
	FxGraphEditResult result;
	const FxDocument doc = parseFxScript(scriptText, sourcePath, systemHint);
	const FxDefinition* found = effectName.isEmpty() ? (doc.effects.isEmpty() ? nullptr : &doc.effects.first()) : doc.find(effectName);
	if (!found) {
		result.error = QCoreApplication::translate("SlopStudioFxGraph", "Effect '%1' was not found in the script.").arg(effectName);
		return result;
	}

	const FxGraph beforeGraph = buildFxGraph(*found);
	result.idMoves = fxGraphIdMoves(beforeGraph, edit);

	FxDefinition updated = *found;
	result.focusNode = edit.node;

	switch (edit.kind) {
	case FxGraphEditKind::SetProperty: {
		const QString oldName = updated.name;
		const FxSystem oldSystem = updated.system;
		if (!applyPropertyToDefinition(updated, edit.node, edit.property, edit.value, &result.error)) {
			if (result.error.isEmpty()) {
				result.error = QCoreApplication::translate("SlopStudioFxGraph", "Invalid value '%1' for property '%2'.").arg(edit.value, edit.property);
			}
			return result;
		}
		if (updated.name != oldName) {
			result.renamedTo = updated.name;
		}
		if (updated.system != oldSystem) {
			result.focusNode = QStringLiteral("output");
		}
		break;
	}
	case FxGraphEditKind::AddStage: {
		FxStage added = makeDefaultFxStage(edit.stageKind, static_cast<int>(updated.stages.size()) + 1);
		if (!edit.value.trimmed().isEmpty()) {
			added.name = edit.value.trimmed();
		}
		updated.stages.push_back(std::move(added));
		result.focusNode = QStringLiteral("stage/%1").arg(updated.stages.size() - 1);
		break;
	}
	case FxGraphEditKind::DuplicateStage: {
		const int idx = stageIndexFromNodeId(edit.node);
		if (idx < 0 || idx >= updated.stages.size()) {
			result.error = QCoreApplication::translate("SlopStudioFxGraph", "Select a stage to duplicate.");
			return result;
		}
		FxStage copy = updated.stages.at(idx);
		copy.name = copy.name + QStringLiteral("_copy");
		updated.stages.insert(idx + 1, std::move(copy));
		result.focusNode = QStringLiteral("stage/%1").arg(idx + 1);
		break;
	}
	case FxGraphEditKind::RemoveStage: {
		const int idx = stageIndexFromNodeId(edit.node);
		if (idx < 0 || idx >= updated.stages.size()) {
			result.error = QCoreApplication::translate("SlopStudioFxGraph", "Select a stage to remove.");
			return result;
		}
		updated.stages.removeAt(idx);
		result.focusNode = updated.stages.isEmpty()
			? QStringLiteral("output")
			: QStringLiteral("stage/%1").arg(std::min(idx, static_cast<int>(updated.stages.size()) - 1));
		break;
	}
	case FxGraphEditKind::MoveStage: {
		const int idx = stageIndexFromNodeId(edit.node);
		if (idx < 0 || idx >= updated.stages.size()) {
			result.error = QCoreApplication::translate("SlopStudioFxGraph", "Select a stage to reorder.");
			return result;
		}
		const int dst = std::clamp(idx + (edit.step < 0 ? -1 : 1), 0, static_cast<int>(updated.stages.size()) - 1);
		if (dst == idx) {
			result.error = QCoreApplication::translate("SlopStudioFxGraph", "Stage is already at the boundary.");
			return result;
		}
		updated.stages.swapItemsAt(idx, dst);
		result.focusNode = QStringLiteral("stage/%1").arg(dst);
		break;
	}
	case FxGraphEditKind::ToggleStageEnabled: {
		const int idx = stageIndexFromNodeId(edit.node);
		if (idx < 0 || idx >= updated.stages.size()) {
			result.error = QCoreApplication::translate("SlopStudioFxGraph", "Select a stage to toggle.");
			return result;
		}
		updated.stages[idx].enabled = !updated.stages[idx].enabled;
		result.focusNode = QStringLiteral("stage/%1").arg(idx);
		break;
	}
	case FxGraphEditKind::RenameEffect: {
		if (!isValidFxName(edit.value, updated.system)) {
			result.error = QCoreApplication::translate("SlopStudioFxGraph", "Invalid effect name '%1'.").arg(edit.value);
			return result;
		}
		updated.name = edit.value.trimmed();
		result.renamedTo = updated.name;
		result.focusNode = QStringLiteral("output");
		break;
	}
	case FxGraphEditKind::ConvertSystem: {
		FxSystem target = FxSystem::Unknown;
		if (!fxSystemFromId(edit.value, &target)) {
			result.error = QCoreApplication::translate("SlopStudioFxGraph", "Unknown target FX system '%1'.").arg(edit.value);
			return result;
		}
		updated.system = target;
		result.text = serializeFxDefinition(updated, target);
		result.definition = updated;
		result.focusNode = QStringLiteral("output");
		result.ok = true;
		return result;
	}
	}

	result.text = replaceFxDefinitionText(scriptText, *found, updated);
	const FxDocument reparsed = parseFxScript(result.text, sourcePath, updated.system);
	if (const FxDefinition* after = reparsed.find(updated.name)) {
		result.definition = *after;
	} else if (!reparsed.effects.isEmpty()) {
		result.definition = reparsed.effects.first();
	} else {
		result.definition = updated;
	}
	result.ok = true;
	return result;
}

QJsonObject fxGraphJson(const FxGraph& graph)
{
	QJsonArray nodesArr;
	for (const FxGraphNode& n : graph.nodes) {
		QJsonArray inArr;
		for (const FxGraphPort& p : n.inputs) {
			inArr.append(QJsonObject {{QStringLiteral("id"), p.id}, {QStringLiteral("label"), p.label},
				{QStringLiteral("type"), fxGraphPortTypeId(p.type)}});
		}
		QJsonArray outArr;
		for (const FxGraphPort& p : n.outputs) {
			outArr.append(QJsonObject {{QStringLiteral("id"), p.id}, {QStringLiteral("label"), p.label},
				{QStringLiteral("type"), fxGraphPortTypeId(p.type)}});
		}
		QJsonArray propArr;
		for (const FxGraphProperty& p : n.properties) {
			propArr.append(QJsonObject {{QStringLiteral("id"), p.id}, {QStringLiteral("label"), p.label},
				{QStringLiteral("type"), fxGraphPropertyTypeId(p.type)}, {QStringLiteral("value"), p.value}});
		}
		nodesArr.append(QJsonObject {
			{QStringLiteral("id"), n.id},
			{QStringLiteral("kind"), n.kind},
			{QStringLiteral("title"), n.title},
			{QStringLiteral("subtitle"), n.subtitle},
			{QStringLiteral("stageIndex"), n.stageIndex},
			{QStringLiteral("x"), n.position.x()},
			{QStringLiteral("y"), n.position.y()},
			{QStringLiteral("inputs"), inArr},
			{QStringLiteral("outputs"), outArr},
			{QStringLiteral("properties"), propArr},
		});
	}
	QJsonArray linksArr;
	for (const FxGraphLink& l : graph.links) {
		linksArr.append(QJsonObject {
			{QStringLiteral("fromNode"), l.fromNode},
			{QStringLiteral("fromPort"), l.fromPort},
			{QStringLiteral("toNode"), l.toNode},
			{QStringLiteral("toPort"), l.toPort},
		});
	}
	return {
		{QStringLiteral("effect"), graph.effectName},
		{QStringLiteral("system"), fxSystemId(graph.system)},
		{QStringLiteral("nodeCount"), static_cast<int>(graph.nodes.size())},
		{QStringLiteral("linkCount"), static_cast<int>(graph.links.size())},
		{QStringLiteral("nodes"), nodesArr},
		{QStringLiteral("links"), linksArr},
	};
}

bool parseFxGraphEditsJson(const QByteArray& json, QVector<FxGraphEdit>* edits, QString* error)
{
	QJsonParseError parseError;
	const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
	if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioFxGraph", "Expected a JSON array of FX graph edits: %1").arg(parseError.errorString());
		}
		return false;
	}
	QVector<FxGraphEdit> parsed;
	for (const QJsonValue& item : doc.array()) {
		if (!item.isObject()) {
			continue;
		}
		const QJsonObject obj = item.toObject();
		FxGraphEdit edit;
		if (!fxGraphEditKindFromId(obj.value(QStringLiteral("edit")).toString(QStringLiteral("set")), &edit.kind)) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioFxGraph", "Unknown FX graph edit kind '%1'.")
							 .arg(obj.value(QStringLiteral("edit")).toString());
			}
			return false;
		}
		edit.node = obj.value(QStringLiteral("node")).toString();
		edit.property = obj.value(QStringLiteral("property")).toString();
		edit.value = obj.value(QStringLiteral("value")).toString();
		edit.step = obj.value(QStringLiteral("step")).toInt(0);
		if (obj.contains(QStringLiteral("stageKind"))) {
			(void)fxStageKindFromId(obj.value(QStringLiteral("stageKind")).toString(), &edit.stageKind);
		}
		parsed.push_back(std::move(edit));
	}
	if (edits) {
		*edits = std::move(parsed);
	}
	return true;
}

} // namespace slopstudio
