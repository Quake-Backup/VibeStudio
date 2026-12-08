#pragma once

// Execution & entity flow graph for idTech4 map scripts.
//
// Builds a layered directed graph from a LevelMapDocument and its
// LevelMapScriptReport (core/level_map_script.h):
//   - Entry nodes: worldspawn (MapStart), trigger/NPC/spawner callers
//     (EntityCaller), and `.def` model animation frame hooks (AnimHook).
//   - Script nodes: map-script functions (Function), called external module
//     functions (ExternalFunction), missing functions (MissingFunction), and
//     optional global/namespace variables (Variable).
//   - Map entity nodes: triggered or referenced entities (EntityTarget),
//     clustered bulk entity references (EntityCluster), and missing `$name`
//     references (MissingEntity).
//
// Edges capture entity call keys (`call`, `script_postHeal`, `script_init`,
// ...), `.def` frame calls, direct calls, `thread` calls, `sys.trigger($ent)`,
// `$ent.method()` / `sys.getEntity()` references, entity `target*` links back
// into script callers, and variable reads/writes.
//
// Pure core module (no QtGui/QtWidgets): powers both the Levels page's
// graphical node chart (app/level_script_graph_view.h) and the CLI's
// `map script-graph` command (JSON and deterministic SVG export).

#include "core/level_map.h"
#include "core/level_map_script.h"

#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

// Layout metrics in scene units (pixels at zoom 1, 100% text scale).
inline constexpr double kLevelScriptNodeWidth = 228.0;
inline constexpr double kLevelScriptNodeHeader = 28.0;
inline constexpr double kLevelScriptNodeSubtitle = 18.0;
inline constexpr double kLevelScriptNodeBadgeRow = 22.0;
inline constexpr double kLevelScriptNodePadding = 8.0;
inline constexpr double kLevelScriptColumnGap = 96.0;
inline constexpr double kLevelScriptRowGap = 24.0;
inline constexpr double kLevelScriptClusterPadding = 20.0;
inline constexpr double kLevelScriptClusterHeader = 30.0;
inline constexpr double kLevelScriptClusterGap = 36.0;

enum class LevelScriptGraphNodeKind {
	MapStart,
	EntityCaller,
	AnimHook,
	Function,
	ExternalFunction,
	MissingFunction,
	EntityTarget,
	EntityCluster,
	MissingEntity,
	Variable,
};

QString levelScriptGraphNodeKindId(LevelScriptGraphNodeKind kind);

enum class LevelScriptGraphEdgeKind {
	EntityCall,
	AnimCall,
	DirectCall,
	ThreadCall,
	TriggerEntity,
	RefEntity,
	EntityTargetLink,
	VariableUse,
};

QString levelScriptGraphEdgeKindId(LevelScriptGraphEdgeKind kind);

enum class LevelScriptGraphScope {
	All,
	FromStart,
	Focus,
	Problems,
};

QString levelScriptGraphScopeId(LevelScriptGraphScope scope);
bool levelScriptGraphScopeFromId(const QString& id, LevelScriptGraphScope* out);

struct LevelScriptGraphOptions {
	LevelScriptGraphScope scope = LevelScriptGraphScope::All;
	// Focus scope targets (any one may be set).
	QString focusNodeId;
	int focusEntityId = -1;
	QString focusFunction;
	int focusDepth = 3;
	// Substring filter (highlights/filters matching nodes and their neighborhood).
	QString searchText;
	bool includeEntityTargets = true;
	bool groupEntityTargets = true;
	bool includeAnimHooks = true;
	bool includeExternalFunctions = true;
	bool includeUtilityExternalCalls = false;
	bool includeVariables = false;
	bool includeUnreferencedFunctions = true;
};

struct LevelScriptGraphNode {
	QString id;
	LevelScriptGraphNodeKind kind = LevelScriptGraphNodeKind::Function;
	QString title;
	QString subtitle;
	QStringList badges;
	QString detail;
	QString scriptPath;
	QString archivePath;
	QString virtualPath;
	int line = 0;
	int column = 0;
	int bodyStartLine = 0;
	int bodyEndLine = 0;
	int functionIndex = -1;
	QString qualifiedName;
	int entityId = -1;
	QVector<int> entityIds;
	QString className;
	LevelMapIssueSeverity issueSeverity = LevelMapIssueSeverity::Info;
	bool hasError = false;
	bool hasWarning = false;
	bool canCreateFunction = false;
	bool dimmed = false;
	int clusterIndex = -1;
	int layer = 0;
	QPointF position;
	QSizeF size;
};

struct LevelScriptGraphEdge {
	QString id;
	QString fromNode;
	QString toNode;
	LevelScriptGraphEdgeKind kind = LevelScriptGraphEdgeKind::DirectCall;
	QString label;
	int line = 0;
	bool broken = false;
	bool backEdge = false;
};

struct LevelScriptGraphCluster {
	QString id;
	QString title;
	QString subtitle;
	QRectF bounds;
	int nodeCount = 0;
	bool hasProblems = false;
};

struct LevelScriptGraph {
	bool idTech4 = false;
	LevelScriptGraphScope scope = LevelScriptGraphScope::All;
	QString scriptPath;
	QString focusNodeId;
	QVector<LevelScriptGraphNode> nodes;
	QVector<LevelScriptGraphEdge> edges;
	QVector<LevelScriptGraphCluster> clusters;
	QRectF bounds;

	[[nodiscard]] int indexOfNode(const QString& id) const;
	[[nodiscard]] const LevelScriptGraphNode* node(const QString& id) const;
	[[nodiscard]] int nodeForEntity(int entityId) const;
	[[nodiscard]] int nodeForFunction(const QString& qualifiedName) const;
};

[[nodiscard]] QSizeF levelScriptGraphNodeSize(const LevelScriptGraphNode& node);

// Builds and lays out the execution & entity flow graph.
[[nodiscard]] LevelScriptGraph buildLevelScriptGraph(const LevelMapDocument& document, const LevelMapScriptReport& report,
	const LevelScriptGraphOptions& options = {});

// Deterministic JSON representation for CLI and automated tests.
[[nodiscard]] QJsonObject levelScriptGraphJson(const LevelScriptGraph& graph);

// Deterministic standalone SVG export of the flow graph.
[[nodiscard]] QString levelScriptGraphSvg(const LevelScriptGraph& graph, bool darkTheme = true);

} // namespace slopstudio
