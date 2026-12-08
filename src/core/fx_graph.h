#pragma once

// Node graphs for visual effects, and the edits a graph makes.
//
// Just like Materials (core/material_graph.h), the script text is the single
// source of truth: a graph is built deterministically from a parsed
// FxDefinition, and every graph edit (property change, adding/duplicating/
// moving/removing a stage, toggling enabled, renaming, converting system)
// translates cleanly into a text update, re-parsed so text, graph, timeline
// and 3D preview never disagree.
//
// Node ids are stable paths ("output", "stage/0", "stage/0/appearance",
// "stage/0/emission", "stage/0/motion", "stage/0/size", "stage/0/color",
// "stage/0/event") so user-dragged positions and selection survive edits.

#include "core/fx_model.h"

#include <QColor>
#include <QJsonObject>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

inline constexpr double kFxGraphNodeWidth = 212.0;
inline constexpr double kFxGraphHeader = 26.0;
inline constexpr double kFxGraphSubtitle = 18.0;
inline constexpr double kFxGraphPortRow = 18.0;
inline constexpr double kFxGraphVisualPreview = 36.0;
inline constexpr double kFxGraphPadding = 7.0;

enum class FxGraphPortType {
	Stage,
	Appearance,
	Emission,
	Motion,
	Curve,
	Color,
	Event,
	Scalar,
};

[[nodiscard]] QString fxGraphPortTypeId(FxGraphPortType type);

struct FxGraphPort {
	QString id;
	QString label;
	FxGraphPortType type = FxGraphPortType::Scalar;
};

enum class FxGraphPropertyType {
	Text,
	Number,
	Integer,
	Bool,
	Enum,
	Range,
	Vec3,
	Color,
	Material,
	Model,
	Sound,
	SubEffect,
	ReadOnly,
};

[[nodiscard]] QString fxGraphPropertyTypeId(FxGraphPropertyType type);

struct FxGraphProperty {
	QString id;
	QString label;
	FxGraphPropertyType type = FxGraphPropertyType::Text;
	QString value;
	QStringList options;
	QStringList optionLabels;
	QString help;
	double minValue = -1e6;
	double maxValue = 1e6;
	double step = 0.1;
};

struct FxGraphNode {
	QString id;
	// "output", "stage", "appearance", "emission", "motion", "size", "color", "event".
	QString kind;
	QString title;
	QString subtitle;
	FxStageKind stageKind = FxStageKind::Particle;
	QVector<FxGraphPort> inputs;
	QVector<FxGraphPort> outputs;
	QVector<FxGraphProperty> properties;
	int stageIndex = -1;
	int line = 0;
	QPointF position;
	bool removable = false;
	bool reorderable = false;
	bool inactive = false;

	// Optional inline visual preview rendered directly inside the node box.
	QString materialReference;
	bool hasCurvePreview = false;
	FxCurveKind previewCurve = FxCurveKind::Linear;
	double previewCurveStart = 1.0;
	double previewCurveEnd = 0.0;
	bool hasColorPreview = false;
	QColor previewStartColor;
	QColor previewEndColor;
	bool hasTimingBar = false;
	double timingStartFraction = 0.0;
	double timingEndFraction = 1.0;

	[[nodiscard]] const FxGraphProperty* property(const QString& id) const;
};

[[nodiscard]] QSizeF fxGraphNodeSize(const FxGraphNode& node);
[[nodiscard]] QString fxGraphNodeLabel(const FxGraphNode& node);

struct FxGraphLink {
	QString fromNode;
	QString fromPort;
	QString toNode;
	QString toPort;
};

struct FxGraph {
	FxSystem system = FxSystem::Unknown;
	QString effectName;
	QVector<FxGraphNode> nodes;
	QVector<FxGraphLink> links;

	[[nodiscard]] int indexOf(const QString& nodeId) const;
	[[nodiscard]] const FxGraphNode* node(const QString& nodeId) const;
};

[[nodiscard]] FxGraph buildFxGraph(const FxDefinition& definition);

struct FxGraphStageTemplate {
	QString id;
	FxStageKind kind = FxStageKind::Particle;
	QString category;
	QString title;
	QString description;
};

[[nodiscard]] QVector<FxGraphStageTemplate> fxGraphStageTemplates();

enum class FxGraphEditKind {
	SetProperty,
	AddStage,
	DuplicateStage,
	RemoveStage,
	MoveStage,
	ToggleStageEnabled,
	RenameEffect,
	ConvertSystem,
};

[[nodiscard]] QString fxGraphEditKindId(FxGraphEditKind kind);
[[nodiscard]] bool fxGraphEditKindFromId(const QString& id, FxGraphEditKind* out);

struct FxGraphEdit {
	FxGraphEditKind kind = FxGraphEditKind::SetProperty;
	QString node;
	QString property;
	QString value;
	FxStageKind stageKind = FxStageKind::Particle;
	int step = 0; // MoveStage: -1 earlier, +1 later
};

struct FxGraphIdMove {
	QString from;
	QString to;
};

[[nodiscard]] QVector<FxGraphIdMove> fxGraphIdMoves(const FxGraph& graph, const FxGraphEdit& edit);
[[nodiscard]] QString remapFxGraphId(const QString& id, const QVector<FxGraphIdMove>& moves);

struct FxGraphEditResult {
	bool ok = false;
	QString error;
	QString text;
	FxDefinition definition;
	QString focusNode;
	QString renamedTo;
	QVector<FxGraphIdMove> idMoves;
};

// Applies one graph edit directly to `definition` (in-memory) or to `scriptText`.
[[nodiscard]] FxGraphEditResult applyFxGraphEdit(const QString& scriptText, const QString& sourcePath, const QString& effectName,
	const FxGraphEdit& edit, FxSystem systemHint = FxSystem::Unknown);

[[nodiscard]] QJsonObject fxGraphJson(const FxGraph& graph);
[[nodiscard]] bool parseFxGraphEditsJson(const QByteArray& json, QVector<FxGraphEdit>* edits, QString* error);

} // namespace slopstudio
