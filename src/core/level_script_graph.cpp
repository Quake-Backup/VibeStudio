#include "core/level_script_graph.h"

#include "core/level_idtech4.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QQueue>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

struct Text {
	Q_DECLARE_TR_FUNCTIONS(SlopStudioLevelScriptGraph)
};

QString shortFunctionName(const QString& qualified)
{
	const qsizetype sep = qualified.lastIndexOf(QStringLiteral("::"));
	return sep >= 0 ? qualified.mid(sep + 2) : qualified;
}

QString namespaceOf(const QString& qualified)
{
	const qsizetype sep = qualified.lastIndexOf(QStringLiteral("::"));
	return sep >= 0 ? qualified.left(sep) : QString();
}

QString entityDisplayName(const LevelMapEntity& entity)
{
	if (entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
		return QStringLiteral("worldspawn");
	}
	const QString name = levelMapIdTech4EntityName(entity).trimmed();
	if (!name.isEmpty()) {
		return name;
	}
	return QStringLiteral("%1 #%2").arg(entity.className).arg(entity.id);
}

QString escapeXml(const QString& text)
{
	QString out;
	out.reserve(text.size() + 16);
	for (const QChar c : text) {
		switch (c.unicode()) {
		case u'&': out += QStringLiteral("&amp;"); break;
		case u'<': out += QStringLiteral("&lt;"); break;
		case u'>': out += QStringLiteral("&gt;"); break;
		case u'"': out += QStringLiteral("&quot;"); break;
		case u'\'': out += QStringLiteral("&apos;"); break;
		default: out += c; break;
		}
	}
	return out;
}

QString elideSvgText(const QString& text, int maxChars)
{
	if (text.size() <= maxChars || maxChars <= 3) {
		return text;
	}
	return text.left(maxChars - 1) + QChar(0x2026);
}

bool isStartKind(LevelScriptGraphNodeKind kind)
{
	return kind == LevelScriptGraphNodeKind::MapStart
		|| kind == LevelScriptGraphNodeKind::EntityCaller
		|| kind == LevelScriptGraphNodeKind::AnimHook;
}

int nodeKindOrder(LevelScriptGraphNodeKind kind)
{
	switch (kind) {
	case LevelScriptGraphNodeKind::MapStart: return 0;
	case LevelScriptGraphNodeKind::EntityCaller: return 1;
	case LevelScriptGraphNodeKind::AnimHook: return 2;
	case LevelScriptGraphNodeKind::Function: return 3;
	case LevelScriptGraphNodeKind::ExternalFunction: return 4;
	case LevelScriptGraphNodeKind::MissingFunction: return 5;
	case LevelScriptGraphNodeKind::EntityTarget: return 6;
	case LevelScriptGraphNodeKind::EntityCluster: return 7;
	case LevelScriptGraphNodeKind::MissingEntity: return 8;
	case LevelScriptGraphNodeKind::Variable: return 9;
	}
	return 10;
}

} // namespace

QString levelScriptGraphNodeKindId(LevelScriptGraphNodeKind kind)
{
	switch (kind) {
	case LevelScriptGraphNodeKind::MapStart: return QStringLiteral("map-start");
	case LevelScriptGraphNodeKind::EntityCaller: return QStringLiteral("entity-caller");
	case LevelScriptGraphNodeKind::AnimHook: return QStringLiteral("anim-hook");
	case LevelScriptGraphNodeKind::Function: return QStringLiteral("function");
	case LevelScriptGraphNodeKind::ExternalFunction: return QStringLiteral("external-function");
	case LevelScriptGraphNodeKind::MissingFunction: return QStringLiteral("missing-function");
	case LevelScriptGraphNodeKind::EntityTarget: return QStringLiteral("entity-target");
	case LevelScriptGraphNodeKind::EntityCluster: return QStringLiteral("entity-cluster");
	case LevelScriptGraphNodeKind::MissingEntity: return QStringLiteral("missing-entity");
	case LevelScriptGraphNodeKind::Variable: return QStringLiteral("variable");
	}
	return QStringLiteral("function");
}

QString levelScriptGraphEdgeKindId(LevelScriptGraphEdgeKind kind)
{
	switch (kind) {
	case LevelScriptGraphEdgeKind::EntityCall: return QStringLiteral("entity-call");
	case LevelScriptGraphEdgeKind::AnimCall: return QStringLiteral("anim-call");
	case LevelScriptGraphEdgeKind::DirectCall: return QStringLiteral("direct-call");
	case LevelScriptGraphEdgeKind::ThreadCall: return QStringLiteral("thread-call");
	case LevelScriptGraphEdgeKind::TriggerEntity: return QStringLiteral("trigger-entity");
	case LevelScriptGraphEdgeKind::RefEntity: return QStringLiteral("ref-entity");
	case LevelScriptGraphEdgeKind::EntityTargetLink: return QStringLiteral("entity-target-link");
	case LevelScriptGraphEdgeKind::VariableUse: return QStringLiteral("variable-use");
	}
	return QStringLiteral("direct-call");
}

QString levelScriptGraphScopeId(LevelScriptGraphScope scope)
{
	switch (scope) {
	case LevelScriptGraphScope::All: return QStringLiteral("all");
	case LevelScriptGraphScope::FromStart: return QStringLiteral("start");
	case LevelScriptGraphScope::Focus: return QStringLiteral("focus");
	case LevelScriptGraphScope::Problems: return QStringLiteral("problems");
	}
	return QStringLiteral("all");
}

bool levelScriptGraphScopeFromId(const QString& id, LevelScriptGraphScope* out)
{
	const QString lowered = id.trimmed().toLower();
	LevelScriptGraphScope value = LevelScriptGraphScope::All;
	if (lowered == QLatin1String("all")) {
		value = LevelScriptGraphScope::All;
	} else if (lowered == QLatin1String("start") || lowered == QLatin1String("from-start")) {
		value = LevelScriptGraphScope::FromStart;
	} else if (lowered == QLatin1String("focus") || lowered == QLatin1String("selection")) {
		value = LevelScriptGraphScope::Focus;
	} else if (lowered == QLatin1String("problems") || lowered == QLatin1String("issues")) {
		value = LevelScriptGraphScope::Problems;
	} else {
		return false;
	}
	if (out) {
		*out = value;
	}
	return true;
}

int LevelScriptGraph::indexOfNode(const QString& id) const
{
	for (int i = 0; i < nodes.size(); ++i) {
		if (nodes.at(i).id == id) {
			return i;
		}
	}
	return -1;
}

const LevelScriptGraphNode* LevelScriptGraph::node(const QString& id) const
{
	const int idx = indexOfNode(id);
	return idx >= 0 ? &nodes.at(idx) : nullptr;
}

int LevelScriptGraph::nodeForEntity(int entityId) const
{
	if (entityId < 0) {
		return -1;
	}
	// Prefer dedicated entity/caller node over a cluster or function node.
	for (int i = 0; i < nodes.size(); ++i) {
		if (nodes.at(i).entityId == entityId) {
			return i;
		}
	}
	for (int i = 0; i < nodes.size(); ++i) {
		const LevelScriptGraphNode& n = nodes.at(i);
		if (n.kind == LevelScriptGraphNodeKind::EntityCluster && n.entityIds.contains(entityId)) {
			return i;
		}
	}
	for (int i = 0; i < nodes.size(); ++i) {
		const LevelScriptGraphNode& n = nodes.at(i);
		if ((n.kind == LevelScriptGraphNodeKind::Function || n.kind == LevelScriptGraphNodeKind::ExternalFunction)
			&& n.entityIds.contains(entityId)) {
			return i;
		}
	}
	return -1;
}

int LevelScriptGraph::nodeForFunction(const QString& qualifiedName) const
{
	if (qualifiedName.isEmpty()) {
		return -1;
	}
	for (int i = 0; i < nodes.size(); ++i) {
		const LevelScriptGraphNode& n = nodes.at(i);
		if (n.qualifiedName.compare(qualifiedName, Qt::CaseInsensitive) == 0) {
			return i;
		}
	}
	return -1;
}

QSizeF levelScriptGraphNodeSize(const LevelScriptGraphNode& node)
{
	double height = kLevelScriptNodeHeader + kLevelScriptNodePadding;
	if (!node.subtitle.isEmpty()) {
		height += kLevelScriptNodeSubtitle;
	}
	if (!node.badges.isEmpty()) {
		height += kLevelScriptNodeBadgeRow;
	}
	return QSizeF(kLevelScriptNodeWidth, std::max(54.0, height));
}

LevelScriptGraph buildLevelScriptGraph(const LevelMapDocument& document, const LevelMapScriptReport& report,
	const LevelScriptGraphOptions& options)
{
	LevelScriptGraph graph;
	graph.idTech4 = report.idTech4;
	graph.scope = options.scope;
	graph.scriptPath = report.scriptPath;
	if (!report.idTech4) {
		return graph;
	}

	// Fast lookup of map entities by id and name.
	QHash<int, const LevelMapEntity*> entityById;
	QHash<QString, int> entityIdByFoldedName;
	int worldspawnId = -1;
	entityById.reserve(document.entities.size());
	for (const LevelMapEntity& entity : document.entities) {
		entityById.insert(entity.id, &entity);
		if (worldspawnId < 0 && entity.className.compare(QStringLiteral("worldspawn"), Qt::CaseInsensitive) == 0) {
			worldspawnId = entity.id;
		}
		const QString name = levelMapIdTech4EntityName(entity).trimmed();
		if (!name.isEmpty()) {
			const QString folded = name.toCaseFolded();
			if (!entityIdByFoldedName.contains(folded)) {
				entityIdByFoldedName.insert(folded, entity.id);
			}
		}
	}

	// Collect per-entity / per-function issues so nodes carry accurate badges.
	QHash<int, LevelMapIssueSeverity> entityIssueSeverity;
	QHash<QString, LevelMapIssueSeverity> functionIssueSeverity;
	QHash<QString, QStringList> functionIssueMessages;
	for (const LevelMapScriptIssue& issue : report.issues) {
		if (issue.severity == LevelMapIssueSeverity::Info) {
			continue;
		}
		if (issue.entityId >= 0) {
			auto it = entityIssueSeverity.find(issue.entityId);
			if (it == entityIssueSeverity.end() || issue.severity == LevelMapIssueSeverity::Error) {
				entityIssueSeverity.insert(issue.entityId, issue.severity);
			}
		}
		if (!issue.functionName.isEmpty()) {
			auto it = functionIssueSeverity.find(issue.functionName);
			if (it == functionIssueSeverity.end() || issue.severity == LevelMapIssueSeverity::Error) {
				functionIssueSeverity.insert(issue.functionName, issue.severity);
			}
			functionIssueMessages[issue.functionName] << issue.message;
		}
	}

	// Track which entities call scripts and which entities are referenced by how many functions.
	QSet<int> callerEntityIds;
	for (const LevelMapScriptCall& call : report.calls) {
		if (!call.worldspawn && call.entityId >= 0) {
			callerEntityIds.insert(call.entityId);
		}
	}
	QHash<int, QSet<int>> functionsReferencingEntity;
	QSet<int> triggeredEntityIds;
	for (const LevelMapScriptFunction& fn : report.functions) {
		if (fn.source != 0) {
			continue;
		}
		for (int id : fn.triggeredEntityIds) {
			triggeredEntityIds.insert(id);
		}
	}
	for (const LevelMapScriptEntityReference& ref : report.entityReferences) {
		if (ref.function < 0) {
			continue;
		}
		if (ref.prefixMatch) {
			for (int id : ref.matchedEntityIds) {
				functionsReferencingEntity[id].insert(ref.function);
			}
		} else if (ref.resolved && ref.entityId >= 0) {
			functionsReferencingEntity[ref.entityId].insert(ref.function);
		}
	}

	// Step 1: Build the full raw graph before scope filtering.
	QVector<LevelScriptGraphNode> rawNodes;
	QHash<QString, int> rawNodeIndex;
	QVector<LevelScriptGraphEdge> rawEdges;
	QSet<QString> rawEdgeDedup;

	const auto ensureNode = [&](LevelScriptGraphNode node) -> int {
		const auto it = rawNodeIndex.constFind(node.id);
		if (it != rawNodeIndex.constEnd()) {
			return it.value();
		}
		const int idx = static_cast<int>(rawNodes.size());
		rawNodeIndex.insert(node.id, idx);
		rawNodes.push_back(std::move(node));
		return idx;
	};

	const auto addEdge = [&](const QString& fromId, const QString& toId, LevelScriptGraphEdgeKind kind, const QString& label, int line, bool broken) {
		if (fromId.isEmpty() || toId.isEmpty() || fromId == toId) {
			return;
		}
		const QString dedupKey = QStringLiteral("%1|%2|%3|%4").arg(fromId, toId).arg(static_cast<int>(kind)).arg(label);
		if (rawEdgeDedup.contains(dedupKey)) {
			return;
		}
		rawEdgeDedup.insert(dedupKey);
		LevelScriptGraphEdge edge;
		edge.id = QStringLiteral("e:%1").arg(rawEdges.size());
		edge.fromNode = fromId;
		edge.toNode = toId;
		edge.kind = kind;
		edge.label = label;
		edge.line = line;
		edge.broken = broken;
		rawEdges.push_back(std::move(edge));
	};

	// Decide which functions become graph nodes:
	// - Every companion script function (source == 0)
	// - External functions called directly by entities OR qualified module functions (contain "::"),
	//   or all external functions when includeUtilityExternalCalls is true.
	QSet<int> includedFunctionIndexes;
	for (int i = 0; i < report.functions.size(); ++i) {
		const LevelMapScriptFunction& fn = report.functions.at(i);
		if (fn.source == 0) {
			if (!options.includeUnreferencedFunctions && !fn.reachable && fn.callers.isEmpty() && fn.callees.isEmpty()
				&& fn.calledByEntities.isEmpty() && fn.animHookIndexes.isEmpty() && !report.startFunctions.contains(i)) {
				continue;
			}
			includedFunctionIndexes.insert(i);
		} else if (options.includeExternalFunctions) {
			const bool entityCalled = !fn.calledByEntities.isEmpty();
			const bool namespacedExternal = fn.qualifiedName.contains(QStringLiteral("::"));
			if (entityCalled || namespacedExternal || options.includeUtilityExternalCalls) {
				includedFunctionIndexes.insert(i);
			}
		}
	}

	// Create Function / ExternalFunction nodes.
	for (int fnIdx : std::as_const(includedFunctionIndexes)) {
		const LevelMapScriptFunction& fn = report.functions.at(fnIdx);
		LevelScriptGraphNode node;
		node.id = QStringLiteral("fn:%1").arg(fn.qualifiedName);
		node.kind = fn.source == 0 ? LevelScriptGraphNodeKind::Function : LevelScriptGraphNodeKind::ExternalFunction;
		node.title = shortFunctionName(fn.qualifiedName);
		const QString ns = namespaceOf(fn.qualifiedName);
		QStringList subParts;
		if (!ns.isEmpty()) {
			subParts << ns;
		}
		if (fn.bodyStartLine > 0 && fn.bodyEndLine >= fn.bodyStartLine) {
			subParts << QStringLiteral("L%1–%2").arg(fn.bodyStartLine).arg(fn.bodyEndLine);
		} else if (fn.line > 0) {
			subParts << QStringLiteral("L%1").arg(fn.line);
		}
		if (fn.source != 0 && !fn.path.isEmpty()) {
			subParts << QFileInfo(fn.path).fileName();
		}
		node.subtitle = subParts.join(QStringLiteral(" · "));
		node.scriptPath = fn.path;
		node.archivePath = fn.archivePath;
		node.virtualPath = fn.virtualPath;
		node.line = fn.line;
		node.column = fn.column;
		node.bodyStartLine = fn.bodyStartLine;
		node.bodyEndLine = fn.bodyEndLine;
		node.functionIndex = fnIdx;
		node.qualifiedName = fn.qualifiedName;
		node.entityIds = fn.entityIds;

		if (report.startFunctions.contains(fnIdx)) {
			node.badges << Text::tr("START");
		}
		if (fn.source != 0) {
			node.badges << Text::tr("EXT");
		}
		if (!fn.definition) {
			node.badges << Text::tr("DECL");
			node.hasWarning = true;
			node.issueSeverity = LevelMapIssueSeverity::Warning;
		}
		int threadCount = 0;
		for (const LevelMapScriptFunctionEdge& outEdge : fn.outgoingCalls) {
			threadCount += outEdge.threaded ? 1 : 0;
		}
		if (threadCount > 0) {
			node.badges << Text::tr("%1 THREAD").arg(threadCount);
		}
		if (fn.hasWait) {
			node.badges << Text::tr("WAITS");
		}
		if (!fn.entityIds.isEmpty()) {
			node.badges << Text::tr("%1 ENTS").arg(fn.entityIds.size());
		}
		if (functionIssueSeverity.contains(fn.qualifiedName)) {
			const LevelMapIssueSeverity sev = functionIssueSeverity.value(fn.qualifiedName);
			if (sev == LevelMapIssueSeverity::Error) {
				node.hasError = true;
				node.issueSeverity = LevelMapIssueSeverity::Error;
				node.badges << Text::tr("ERROR");
			} else {
				node.hasWarning = true;
				node.issueSeverity = LevelMapIssueSeverity::Warning;
				node.badges << Text::tr("WARN");
			}
		}
		QStringList detailLines;
		detailLines << (fn.signature.isEmpty() ? fn.qualifiedName : fn.signature);
		if (!fn.path.isEmpty()) {
			detailLines << QStringLiteral("%1:%2").arg(fn.path).arg(fn.line);
		}
		if (!fn.calledByEntities.isEmpty()) {
			const int count = static_cast<int>(fn.calledByEntities.size());
			detailLines << (count == 1 ? Text::tr("Called by 1 map entity.") : Text::tr("Called by %1 map entities.").arg(count));
		}
		if (!fn.animHookIndexes.isEmpty()) {
			const int count = static_cast<int>(fn.animHookIndexes.size());
			detailLines << (count == 1 ? Text::tr("Triggered by 1 animation frame hook.") : Text::tr("Triggered by %1 animation frame hooks.").arg(count));
		}
		if (!fn.entityNames.isEmpty()) {
			const int count = static_cast<int>(fn.entityNames.size());
			detailLines << (count == 1 ? Text::tr("References 1 entity.") : Text::tr("References %1 entities.").arg(count));
		}
		if (functionIssueMessages.contains(fn.qualifiedName)) {
			detailLines << functionIssueMessages.value(fn.qualifiedName);
		}
		node.detail = detailLines.join(QLatin1Char('\n'));
		ensureNode(std::move(node));
	}

	// Create Map Start node if worldspawn has calls or there is a global main().
	const QString startNodeId = QStringLiteral("start:worldspawn");
	bool hasWorldspawnCalls = false;
	for (const LevelMapScriptCall& call : report.calls) {
		if (call.worldspawn) {
			hasWorldspawnCalls = true;
			break;
		}
	}
	if (hasWorldspawnCalls || report.hasMain()) {
		LevelScriptGraphNode startNode;
		startNode.id = startNodeId;
		startNode.kind = LevelScriptGraphNodeKind::MapStart;
		startNode.title = Text::tr("Map Start");
		startNode.subtitle = QStringLiteral("worldspawn");
		startNode.entityId = worldspawnId;
		if (worldspawnId >= 0) {
			startNode.entityIds << worldspawnId;
		}
		startNode.className = QStringLiteral("worldspawn");
		startNode.badges << Text::tr("ENTRY");
		if (entityIssueSeverity.contains(worldspawnId)) {
			const LevelMapIssueSeverity sev = entityIssueSeverity.value(worldspawnId);
			startNode.issueSeverity = sev;
			startNode.hasError = sev == LevelMapIssueSeverity::Error;
			startNode.hasWarning = sev == LevelMapIssueSeverity::Warning;
			startNode.badges << (startNode.hasError ? Text::tr("ERROR") : Text::tr("WARN"));
		}
		startNode.detail = Text::tr("Runs automatically when the map loads (global main and worldspawn call* keys).");
		ensureNode(std::move(startNode));
		if (report.hasMain() && report.mainFunction >= 0 && report.mainFunction < report.functions.size()) {
			const QString targetId = QStringLiteral("fn:%1").arg(report.functions.at(report.mainFunction).qualifiedName);
			if (rawNodeIndex.contains(targetId)) {
				addEdge(startNodeId, targetId, LevelScriptGraphEdgeKind::EntityCall, QStringLiteral("main"), 0, false);
			}
		}
	}

	// Helper to ensure an entity node (unified id "entity:<id>" so callers and targets share one node!).
	const auto ensureEntityNode = [&](int entityId, LevelScriptGraphNodeKind preferredKind) -> QString {
		const QString id = QStringLiteral("entity:%1").arg(entityId);
		const auto existing = rawNodeIndex.constFind(id);
		if (existing != rawNodeIndex.constEnd()) {
			// Upgrade EntityTarget -> EntityCaller if this entity also calls scripts.
			if (preferredKind == LevelScriptGraphNodeKind::EntityCaller) {
				rawNodes[existing.value()].kind = LevelScriptGraphNodeKind::EntityCaller;
			}
			return id;
		}
		const LevelMapEntity* entity = entityById.value(entityId, nullptr);
		LevelScriptGraphNode node;
		node.id = id;
		node.kind = preferredKind;
		node.entityId = entityId;
		node.entityIds << entityId;
		node.className = entity ? entity->className : QString();
		node.title = entity ? entityDisplayName(*entity) : id;
		node.subtitle = entity ? entity->className : QString();
		if (triggeredEntityIds.contains(entityId)) {
			node.badges << Text::tr("TRIGGERED");
		}
		if (entityIssueSeverity.contains(entityId)) {
			const LevelMapIssueSeverity sev = entityIssueSeverity.value(entityId);
			node.issueSeverity = sev;
			node.hasError = sev == LevelMapIssueSeverity::Error;
			node.hasWarning = sev == LevelMapIssueSeverity::Warning;
		}
		node.detail = entity
			? QStringLiteral("%1 (%2)\nentity:%3").arg(node.title, entity->className).arg(entityId)
			: id;
		ensureNode(std::move(node));
		return id;
	};

	// Entity script calls -> Function (or MissingFunction).
	for (const LevelMapScriptCall& call : report.calls) {
		if (call.value.isEmpty()) {
			continue;
		}
		const QString fromId = call.worldspawn ? startNodeId : ensureEntityNode(call.entityId, LevelScriptGraphNodeKind::EntityCaller);
		QString toId;
		bool broken = false;
		if (call.resolved && call.function >= 0 && call.function < report.functions.size()) {
			const QString fnQName = report.functions.at(call.function).qualifiedName;
			toId = QStringLiteral("fn:%1").arg(fnQName);
			if (!rawNodeIndex.contains(toId)) {
				// Ensure external function called directly by an entity is present.
				const LevelMapScriptFunction& fn = report.functions.at(call.function);
				LevelScriptGraphNode ext;
				ext.id = toId;
				ext.kind = fn.source == 0 ? LevelScriptGraphNodeKind::Function : LevelScriptGraphNodeKind::ExternalFunction;
				ext.title = shortFunctionName(fn.qualifiedName);
				ext.subtitle = fn.path.isEmpty() ? namespaceOf(fn.qualifiedName) : QStringLiteral("%1 · L%2").arg(QFileInfo(fn.path).fileName()).arg(fn.line);
				ext.scriptPath = fn.path;
				ext.archivePath = fn.archivePath;
				ext.virtualPath = fn.virtualPath;
				ext.line = fn.line;
				ext.column = fn.column;
				ext.functionIndex = call.function;
				ext.qualifiedName = fn.qualifiedName;
				if (fn.source != 0) {
					ext.badges << Text::tr("EXT");
				}
				ensureNode(std::move(ext));
			}
		} else {
			broken = !call.objectMethod;
			toId = QStringLiteral("missing_fn:%1").arg(call.value);
			LevelScriptGraphNode missing;
			missing.id = toId;
			missing.kind = LevelScriptGraphNodeKind::MissingFunction;
			missing.title = shortFunctionName(call.value);
			missing.subtitle = call.objectMethod ? Text::tr("Object method") : namespaceOf(call.value);
			missing.qualifiedName = call.value;
			missing.canCreateFunction = call.canCreateFunction;
			missing.hasError = call.worldspawn;
			missing.hasWarning = !call.worldspawn && !call.objectMethod;
			missing.issueSeverity = call.worldspawn ? LevelMapIssueSeverity::Error
				: call.objectMethod                 ? LevelMapIssueSeverity::Info
													: LevelMapIssueSeverity::Warning;
			missing.badges << (call.objectMethod ? Text::tr("METHOD") : (call.worldspawn ? Text::tr("ERROR") : Text::tr("MISSING")));
			missing.detail = call.objectMethod
				? Text::tr("Method %1 invoked on targeted entities' script objects.").arg(call.value)
				: Text::tr("Missing function %1 — right-click to create a stub in the map script.").arg(call.value);
			const int idx = ensureNode(std::move(missing));
			if (call.worldspawn) {
				rawNodes[idx].hasError = true;
				rawNodes[idx].issueSeverity = LevelMapIssueSeverity::Error;
			}
		}
		addEdge(fromId, toId, LevelScriptGraphEdgeKind::EntityCall, call.key, call.mapLine, broken);
	}

	// Animation frame hooks from `.def` files (grouped by model + anim for readability).
	if (options.includeAnimHooks) {
		for (const LevelMapScriptAnimHook& hook : report.animHooks) {
			if (!hook.resolved || hook.function < 0 || hook.function >= report.functions.size()) {
				continue;
			}
			const QString targetId = QStringLiteral("fn:%1").arg(report.functions.at(hook.function).qualifiedName);
			if (!rawNodeIndex.contains(targetId)) {
				continue;
			}
			const QString modelKey = hook.modelName.isEmpty() ? QFileInfo(hook.defPath).completeBaseName() : hook.modelName;
			const QString animKey = hook.animName.isEmpty() ? QStringLiteral("anim") : hook.animName;
			const QString hookId = QStringLiteral("anim:%1:%2").arg(modelKey, animKey);
			LevelScriptGraphNode node;
			node.id = hookId;
			node.kind = LevelScriptGraphNodeKind::AnimHook;
			node.title = modelKey;
			node.subtitle = hook.animName.isEmpty() ? QFileInfo(hook.defPath).fileName() : QStringLiteral("%1 · %2").arg(hook.animName, QFileInfo(hook.defPath).fileName());
			node.scriptPath = hook.defPath;
			node.archivePath = hook.archivePath;
			node.virtualPath = hook.virtualPath;
			node.line = hook.line;
			node.column = hook.column;
			node.badges << Text::tr("ANIM");
			node.detail = Text::tr("Animation frame command in %1 (%2 · %3)").arg(hook.defPath, modelKey, animKey);
			ensureNode(std::move(node));
			addEdge(hookId, targetId, LevelScriptGraphEdgeKind::AnimCall, Text::tr("f%1").arg(hook.frames), hook.line, false);
		}
	}

	// Function-to-function calls (direct and threaded).
	for (int fnIdx : std::as_const(includedFunctionIndexes)) {
		const LevelMapScriptFunction& fn = report.functions.at(fnIdx);
		if (fn.source != 0) {
			continue;
		}
		const QString fromId = QStringLiteral("fn:%1").arg(fn.qualifiedName);
		for (const LevelMapScriptFunctionEdge& out : fn.outgoingCalls) {
			const QString toId = QStringLiteral("fn:%1").arg(out.targetQualifiedName);
			if (!rawNodeIndex.contains(toId)) {
				continue;
			}
			addEdge(fromId, toId, out.threaded ? LevelScriptGraphEdgeKind::ThreadCall : LevelScriptGraphEdgeKind::DirectCall,
				out.threaded ? QStringLiteral("thread") : QString(), out.line, false);
		}
	}

	// Entity references and triggers from script functions.
	if (options.includeEntityTargets) {
		// Group references per function so we can cluster large leaf entity sets cleanly.
		struct RefSummary {
			int entityId = -1;
			QString name;
			bool resolved = false;
			bool prefixMatch = false;
			QVector<int> matchedIds;
			bool triggered = false;
			QString action;
			int line = 0;
		};
		QHash<int, QVector<RefSummary>> refsByFn;
		QHash<int, QHash<QString, int>> refKeyByFn;
		for (const LevelMapScriptEntityReference& ref : report.entityReferences) {
			if (ref.function < 0 || ref.runtimeEntity) {
				continue;
			}
			if (!includedFunctionIndexes.contains(ref.function)) {
				continue;
			}
			const QString key = ref.prefixMatch ? QStringLiteral("p:%1").arg(ref.name.toCaseFolded())
				: ref.resolved                  ? QStringLiteral("e:%1").arg(ref.entityId)
												: QStringLiteral("m:%1").arg(ref.name.toCaseFolded());
			auto& keyMap = refKeyByFn[ref.function];
			const auto found = keyMap.constFind(key);
			if (found != keyMap.constEnd()) {
				RefSummary& existing = refsByFn[ref.function][found.value()];
				existing.triggered = existing.triggered || ref.triggered;
				if (existing.action.isEmpty() && !ref.action.isEmpty()) {
					existing.action = ref.action;
				}
				continue;
			}
			keyMap.insert(key, static_cast<int>(refsByFn[ref.function].size()));
			refsByFn[ref.function].push_back({ref.entityId, ref.name, ref.resolved, ref.prefixMatch, ref.matchedEntityIds, ref.triggered, ref.action, ref.line});
		}

		for (auto it = refsByFn.cbegin(); it != refsByFn.cend(); ++it) {
			const int fnIdx = it.key();
			const LevelMapScriptFunction& fn = report.functions.at(fnIdx);
			const QString fromId = QStringLiteral("fn:%1").arg(fn.qualifiedName);
			if (!rawNodeIndex.contains(fromId)) {
				continue;
			}
			QVector<RefSummary> individual;
			QVector<RefSummary> leafRefs;
			for (const RefSummary& ref : it.value()) {
				if (!ref.resolved) {
					individual.push_back(ref);
					continue;
				}
				if (ref.prefixMatch) {
					// Dynamic prefix (`vista_debris_*`) becomes its own clean cluster card.
					const QString clusterId = QStringLiteral("cluster:%1:%2").arg(fnIdx).arg(ref.name);
					LevelScriptGraphNode cluster;
					cluster.id = clusterId;
					cluster.kind = LevelScriptGraphNodeKind::EntityCluster;
					cluster.title = QStringLiteral("$%1*").arg(ref.name);
					const int matches = static_cast<int>(ref.matchedIds.size());
					cluster.subtitle = matches == 1
						? Text::tr("Dynamic getEntity (1 match)")
						: Text::tr("Dynamic getEntity (%1 matches)").arg(matches);
					cluster.entityIds = ref.matchedIds;
					cluster.entityId = ref.matchedIds.isEmpty() ? -1 : ref.matchedIds.first();
					cluster.badges << Text::tr("%1 ENTS").arg(ref.matchedIds.size());
					QStringList names;
					for (int id : ref.matchedIds) {
						if (const LevelMapEntity* ent = entityById.value(id, nullptr)) {
							names << entityDisplayName(*ent);
						}
					}
					cluster.detail = names.join(QStringLiteral(", "));
					ensureNode(std::move(cluster));
					addEdge(fromId, clusterId, LevelScriptGraphEdgeKind::RefEntity, QStringLiteral("getEntity"), ref.line, false);
					continue;
				}
				const bool isCaller = callerEntityIds.contains(ref.entityId);
				const bool isShared = functionsReferencingEntity.value(ref.entityId).size() > 1;
				const bool isFocusedEntity = options.focusEntityId >= 0 && options.focusEntityId == ref.entityId;
				if (!options.groupEntityTargets || isCaller || ref.triggered || isShared || isFocusedEntity) {
					individual.push_back(ref);
				} else {
					leafRefs.push_back(ref);
				}
			}
			if (leafRefs.size() <= 3) {
				for (const RefSummary& ref : std::as_const(leafRefs)) {
					individual.push_back(ref);
				}
				leafRefs.clear();
			}
			for (const RefSummary& ref : std::as_const(individual)) {
				if (!ref.resolved) {
					const QString missingId = QStringLiteral("missing_entity:%1").arg(ref.name);
					LevelScriptGraphNode missing;
					missing.id = missingId;
					missing.kind = LevelScriptGraphNodeKind::MissingEntity;
					missing.title = QStringLiteral("$%1").arg(ref.name);
					missing.subtitle = Text::tr("Not found in map");
					missing.scriptPath = report.scriptPath;
					missing.archivePath = report.scriptArchivePath;
					missing.virtualPath = report.scriptVirtualPath;
					missing.line = ref.line;
					missing.hasWarning = true;
					missing.issueSeverity = LevelMapIssueSeverity::Warning;
					missing.badges << Text::tr("MISSING");
					missing.detail = Text::tr("$%1 is referenced in the script (line %2) but no entity in this map has that name.").arg(ref.name).arg(ref.line);
					ensureNode(std::move(missing));
					addEdge(fromId, missingId, ref.triggered ? LevelScriptGraphEdgeKind::TriggerEntity : LevelScriptGraphEdgeKind::RefEntity,
						ref.triggered ? QStringLiteral("trigger") : ref.action, ref.line, true);
				} else {
					const QString targetId = ensureEntityNode(ref.entityId, LevelScriptGraphNodeKind::EntityTarget);
					addEdge(fromId, targetId, ref.triggered ? LevelScriptGraphEdgeKind::TriggerEntity : LevelScriptGraphEdgeKind::RefEntity,
						ref.triggered ? QStringLiteral("trigger") : ref.action, ref.line, false);
				}
			}
			if (!leafRefs.isEmpty()) {
				const QString clusterId = QStringLiteral("cluster:%1:leaves").arg(fnIdx);
				LevelScriptGraphNode cluster;
				cluster.id = clusterId;
				cluster.kind = LevelScriptGraphNodeKind::EntityCluster;
				QStringList sampleNames;
				for (const RefSummary& ref : std::as_const(leafRefs)) {
					if (ref.entityId >= 0) {
						cluster.entityIds.push_back(ref.entityId);
					}
					if (sampleNames.size() < 3) {
						sampleNames << (QStringLiteral("$") + ref.name);
					}
				}
				cluster.title = Text::tr("%n Scripted Entities", nullptr, static_cast<int>(leafRefs.size()));
				cluster.subtitle = sampleNames.join(QStringLiteral(", ")) + (leafRefs.size() > 3 ? QStringLiteral(", …") : QString());
				cluster.badges << Text::tr("%1 ENTS").arg(leafRefs.size());
				QStringList allNames;
				for (const RefSummary& ref : std::as_const(leafRefs)) {
					allNames << (QStringLiteral("$") + ref.name + (ref.action.isEmpty() ? QString() : QStringLiteral(".%1()").arg(ref.action)));
				}
				cluster.detail = allNames.join(QLatin1Char('\n'));
				ensureNode(std::move(cluster));
				addEdge(fromId, clusterId, LevelScriptGraphEdgeKind::RefEntity, QStringLiteral("%1 refs").arg(leafRefs.size()), leafRefs.first().line, false);
			}
		}

		// Close entity `target*` chains between entities already participating in the script graph!
		// (e.g., a trigger_relay triggered by script targeting another script-calling relay or entity.)
		const QVector<LevelScriptGraphNode> snapshotNodes = rawNodes;
		for (const LevelScriptGraphNode& node : snapshotNodes) {
			if (node.entityId < 0 || node.kind == LevelScriptGraphNodeKind::MapStart) {
				continue;
			}
			const LevelMapEntity* entity = entityById.value(node.entityId, nullptr);
			if (!entity) {
				continue;
			}
			for (const LevelMapProperty& prop : entity->properties) {
				const QString linkKind = levelMapIdTech4LinkKind(prop.key);
				if (linkKind != QLatin1String("target")) {
					continue;
				}
				const int destId = entityIdByFoldedName.value(prop.value.trimmed().toCaseFolded(), -1);
				if (destId < 0 || destId == node.entityId) {
					continue;
				}
				const QString destNodeId = QStringLiteral("entity:%1").arg(destId);
				if (rawNodeIndex.contains(destNodeId)) {
					addEdge(node.id, destNodeId, LevelScriptGraphEdgeKind::EntityTargetLink, prop.key, prop.line, false);
				}
			}
		}
	}

	// Optional global/namespace state variables.
	if (options.includeVariables && !report.variables.isEmpty()) {
		QHash<QString, const IdTech4ScriptVariable*> varByQName;
		for (const IdTech4ScriptVariable& var : report.variables) {
			varByQName.insert(var.qualifiedName, &var);
		}
		for (const IdTech4ScriptVariableUse& use : report.variableUses) {
			if (use.function < 0 || use.function >= report.outlines.first().functions.size()) {
				continue;
			}
			const QString fnQName = report.outlines.first().functions.at(use.function).qualifiedName;
			const QString fnNodeId = QStringLiteral("fn:%1").arg(fnQName);
			if (!rawNodeIndex.contains(fnNodeId)) {
				continue;
			}
			const IdTech4ScriptVariable* var = varByQName.value(use.name, nullptr);
			const QString varNodeId = QStringLiteral("var:%1").arg(use.name);
			LevelScriptGraphNode vnode;
			vnode.id = varNodeId;
			vnode.kind = LevelScriptGraphNodeKind::Variable;
			vnode.title = var ? var->name : shortFunctionName(use.name);
			vnode.subtitle = var ? QStringLiteral("%1 · L%2").arg(var->type).arg(var->line) : namespaceOf(use.name);
			vnode.scriptPath = report.scriptPath;
			vnode.archivePath = report.scriptArchivePath;
			vnode.virtualPath = report.scriptVirtualPath;
			vnode.line = var ? var->line : use.line;
			vnode.qualifiedName = use.name;
			vnode.badges << Text::tr("GLOBAL");
			vnode.detail = var ? QStringLiteral("%1 %2 (line %3)").arg(var->type, var->qualifiedName).arg(var->line) : use.name;
			ensureNode(std::move(vnode));
			if (use.write) {
				addEdge(fnNodeId, varNodeId, LevelScriptGraphEdgeKind::VariableUse, Text::tr("set"), use.line, false);
			} else {
				addEdge(varNodeId, fnNodeId, LevelScriptGraphEdgeKind::VariableUse, Text::tr("read"), use.line, false);
			}
		}
	}

	// Step 2: Apply scope & search filtering.
	QVector<QVector<int>> adjOut(rawNodes.size());
	QVector<QVector<int>> adjIn(rawNodes.size());
	for (int e = 0; e < rawEdges.size(); ++e) {
		const int u = rawNodeIndex.value(rawEdges.at(e).fromNode, -1);
		const int v = rawNodeIndex.value(rawEdges.at(e).toNode, -1);
		if (u >= 0 && v >= 0) {
			adjOut[u].push_back(v);
			adjIn[v].push_back(u);
		}
	}

	QSet<int> keep;
	QString resolvedFocusId;
	if (!options.focusNodeId.isEmpty() && rawNodeIndex.contains(options.focusNodeId)) {
		resolvedFocusId = options.focusNodeId;
	} else if (!options.focusFunction.isEmpty()) {
		const QString candidate = QStringLiteral("fn:%1").arg(options.focusFunction);
		if (rawNodeIndex.contains(candidate)) {
			resolvedFocusId = candidate;
		} else {
			const QString missing = QStringLiteral("missing_fn:%1").arg(options.focusFunction);
			if (rawNodeIndex.contains(missing)) {
				resolvedFocusId = missing;
			}
		}
	} else if (options.focusEntityId >= 0) {
		const QString entKey = QStringLiteral("entity:%1").arg(options.focusEntityId);
		if (rawNodeIndex.contains(entKey)) {
			resolvedFocusId = entKey;
		} else if (options.focusEntityId == worldspawnId && rawNodeIndex.contains(startNodeId)) {
			resolvedFocusId = startNodeId;
		} else {
			for (int i = 0; i < rawNodes.size(); ++i) {
				if (rawNodes.at(i).entityIds.contains(options.focusEntityId)) {
					resolvedFocusId = rawNodes.at(i).id;
					break;
				}
			}
		}
	}
	graph.focusNodeId = resolvedFocusId;

	if (options.scope == LevelScriptGraphScope::All) {
		for (int i = 0; i < rawNodes.size(); ++i) {
			keep.insert(i);
		}
	} else if (options.scope == LevelScriptGraphScope::FromStart) {
		QQueue<int> queue;
		if (rawNodeIndex.contains(startNodeId)) {
			const int s = rawNodeIndex.value(startNodeId);
			keep.insert(s);
			queue.enqueue(s);
		}
		for (int fnIdx : report.startFunctions) {
			const QString fid = QStringLiteral("fn:%1").arg(report.functions.at(fnIdx).qualifiedName);
			if (rawNodeIndex.contains(fid)) {
				const int idx = rawNodeIndex.value(fid);
				if (!keep.contains(idx)) {
					keep.insert(idx);
					queue.enqueue(idx);
				}
			}
		}
		while (!queue.isEmpty()) {
			const int cur = queue.dequeue();
			for (int next : adjOut.at(cur)) {
				if (!keep.contains(next)) {
					keep.insert(next);
					queue.enqueue(next);
				}
			}
		}
	} else if (options.scope == LevelScriptGraphScope::Focus) {
		const int seed = resolvedFocusId.isEmpty() ? -1 : rawNodeIndex.value(resolvedFocusId, -1);
		if (seed >= 0) {
			const int maxDepth = std::clamp(options.focusDepth, 1, 12);
			keep.insert(seed);
			// Upstream BFS
			QQueue<QPair<int, int>> upQueue;
			QSet<int> upSeen {seed};
			upQueue.enqueue({seed, 0});
			while (!upQueue.isEmpty()) {
				const auto [cur, d] = upQueue.dequeue();
				if (d >= maxDepth) {
					continue;
				}
				for (int prev : adjIn.at(cur)) {
					keep.insert(prev);
					if (!upSeen.contains(prev)) {
						upSeen.insert(prev);
						upQueue.enqueue({prev, d + 1});
					}
				}
			}
			// Downstream BFS
			QQueue<QPair<int, int>> downQueue;
			QSet<int> downSeen {seed};
			downQueue.enqueue({seed, 0});
			while (!downQueue.isEmpty()) {
				const auto [cur, d] = downQueue.dequeue();
				if (d >= maxDepth) {
					continue;
				}
				for (int next : adjOut.at(cur)) {
					keep.insert(next);
					if (!downSeen.contains(next)) {
						downSeen.insert(next);
						downQueue.enqueue({next, d + 1});
					}
				}
			}
		}
	} else if (options.scope == LevelScriptGraphScope::Problems) {
		QVector<int> seeds;
		for (int i = 0; i < rawNodes.size(); ++i) {
			const LevelScriptGraphNode& n = rawNodes.at(i);
			if (n.hasError || n.hasWarning || n.kind == LevelScriptGraphNodeKind::MissingFunction
				|| n.kind == LevelScriptGraphNodeKind::MissingEntity) {
				seeds.push_back(i);
				keep.insert(i);
			}
		}
		// Include direct callers/callees of problem nodes for immediate context.
		for (int s : std::as_const(seeds)) {
			for (int prev : adjIn.at(s)) {
				keep.insert(prev);
			}
			for (int next : adjOut.at(s)) {
				keep.insert(next);
			}
		}
	}

	// Optional substring search narrows to matches + 1-hop context and dims non-direct matches.
	const QString needle = options.searchText.trimmed();
	QSet<int> directMatches;
	if (!needle.isEmpty()) {
		for (int idx : std::as_const(keep)) {
			const LevelScriptGraphNode& n = rawNodes.at(idx);
			if (n.title.contains(needle, Qt::CaseInsensitive)
				|| n.subtitle.contains(needle, Qt::CaseInsensitive)
				|| n.qualifiedName.contains(needle, Qt::CaseInsensitive)
				|| n.className.contains(needle, Qt::CaseInsensitive)
				|| n.detail.contains(needle, Qt::CaseInsensitive)) {
				directMatches.insert(idx);
			}
		}
		QSet<int> expanded = directMatches;
		for (int m : std::as_const(directMatches)) {
			for (int prev : adjIn.at(m)) {
				if (keep.contains(prev)) {
					expanded.insert(prev);
				}
			}
			for (int next : adjOut.at(m)) {
				if (keep.contains(next)) {
					expanded.insert(next);
				}
			}
		}
		keep = expanded;
	}

	// Build filtered node and edge lists.
	QHash<int, int> oldToNew;
	for (int i = 0; i < rawNodes.size(); ++i) {
		if (!keep.contains(i)) {
			continue;
		}
		LevelScriptGraphNode node = rawNodes.at(i);
		if (!needle.isEmpty() && !directMatches.contains(i)) {
			node.dimmed = true;
		}
		node.size = levelScriptGraphNodeSize(node);
		const int newIdx = static_cast<int>(graph.nodes.size());
		oldToNew.insert(i, newIdx);
		graph.nodes.push_back(std::move(node));
	}
	QHash<QString, int> nodeIndex;
	nodeIndex.reserve(graph.nodes.size());
	for (int i = 0; i < graph.nodes.size(); ++i) {
		nodeIndex.insert(graph.nodes.at(i).id, i);
	}
	for (const LevelScriptGraphEdge& edge : std::as_const(rawEdges)) {
		if (nodeIndex.contains(edge.fromNode) && nodeIndex.contains(edge.toNode)) {
			LevelScriptGraphEdge copy = edge;
			copy.id = QStringLiteral("e:%1").arg(graph.edges.size());
			graph.edges.push_back(std::move(copy));
		}
	}

	if (graph.nodes.isEmpty()) {
		return graph;
	}

	// Step 3: Connected components -> swimlanes/clusters -> layered Sugiyama-style layout.
	const int nCount = static_cast<int>(graph.nodes.size());
	QVector<QVector<int>> outEdges(nCount);
	QVector<QVector<int>> inEdges(nCount);
	QVector<QVector<int>> undirected(nCount);
	for (int e = 0; e < graph.edges.size(); ++e) {
		const int u = nodeIndex.value(graph.edges.at(e).fromNode, -1);
		const int v = nodeIndex.value(graph.edges.at(e).toNode, -1);
		if (u >= 0 && v >= 0) {
			outEdges[u].push_back(e);
			inEdges[v].push_back(e);
			undirected[u].push_back(v);
			undirected[v].push_back(u);
		}
	}

	// Connected components.
	QVector<int> compOf(nCount, -1);
	QVector<QVector<int>> components;
	for (int i = 0; i < nCount; ++i) {
		if (compOf[i] >= 0) {
			continue;
		}
		const int cid = static_cast<int>(components.size());
		QVector<int> members;
		QQueue<int> q;
		compOf[i] = cid;
		q.enqueue(i);
		while (!q.isEmpty()) {
			const int cur = q.dequeue();
			members.push_back(cur);
			for (int nb : undirected.at(cur)) {
				if (compOf[nb] < 0) {
					compOf[nb] = cid;
					q.enqueue(nb);
				}
			}
		}
		components.push_back(std::move(members));
	}

	// Separate isolated singletons (unconnected standalone functions) into one compact grid lane
	// so they don't create dozens of tiny single-node swimlanes!
	QVector<QVector<int>> multiComponents;
	QVector<int> standaloneNodes;
	for (QVector<int>& comp : components) {
		if (comp.size() == 1 && !graph.nodes.at(comp.first()).hasError && !graph.nodes.at(comp.first()).hasWarning
			&& graph.nodes.at(comp.first()).kind == LevelScriptGraphNodeKind::Function) {
			standaloneNodes.push_back(comp.first());
		} else {
			multiComponents.push_back(std::move(comp));
		}
	}

	// Sort multi-node components: MapStart first, then problems, then largest/entry flows.
	struct CompMeta {
		QVector<int> nodes;
		bool hasStart = false;
		bool hasProblem = false;
		bool hasAnim = false;
		QString title;
		QString subtitle;
	};
	QVector<CompMeta> lanes;
	lanes.reserve(multiComponents.size() + (standaloneNodes.isEmpty() ? 0 : 1));
	for (QVector<int>& comp : multiComponents) {
		CompMeta meta;
		meta.nodes = std::move(comp);
		QString firstTrigger;
		QString firstAnim;
		QString firstFn;
		for (int idx : std::as_const(meta.nodes)) {
			const LevelScriptGraphNode& node = graph.nodes.at(idx);
			if (node.kind == LevelScriptGraphNodeKind::MapStart) {
				meta.hasStart = true;
			}
			if (node.hasError || node.hasWarning || node.kind == LevelScriptGraphNodeKind::MissingFunction
				|| node.kind == LevelScriptGraphNodeKind::MissingEntity) {
				meta.hasProblem = true;
			}
			if (node.kind == LevelScriptGraphNodeKind::AnimHook) {
				meta.hasAnim = true;
				if (firstAnim.isEmpty()) {
					firstAnim = node.title;
				}
			} else if (node.kind == LevelScriptGraphNodeKind::EntityCaller && firstTrigger.isEmpty()) {
				firstTrigger = node.title;
			} else if ((node.kind == LevelScriptGraphNodeKind::Function || node.kind == LevelScriptGraphNodeKind::MissingFunction) && firstFn.isEmpty()) {
				firstFn = node.title;
			}
		}
		if (meta.hasStart) {
			meta.title = Text::tr("Map Start & Startup Flow");
		} else if (!firstAnim.isEmpty()) {
			meta.title = Text::tr("Animation Hooks: %1").arg(firstAnim);
		} else if (!firstTrigger.isEmpty()) {
			meta.title = Text::tr("Trigger Flow: %1").arg(firstTrigger);
		} else if (!firstFn.isEmpty()) {
			meta.title = Text::tr("Script Flow: %1").arg(firstFn);
		} else {
			meta.title = Text::tr("Script Flow");
		}
		const int laneNodes = static_cast<int>(meta.nodes.size());
		meta.subtitle = laneNodes == 1 ? Text::tr("1 node") : Text::tr("%1 nodes").arg(laneNodes);
		lanes.push_back(std::move(meta));
	}
	std::stable_sort(lanes.begin(), lanes.end(), [](const CompMeta& a, const CompMeta& b) {
		if (a.hasStart != b.hasStart) {
			return a.hasStart;
		}
		if (a.nodes.size() != b.nodes.size()) {
			return a.nodes.size() > b.nodes.size();
		}
		if (a.hasProblem != b.hasProblem) {
			return a.hasProblem;
		}
		return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
	});

	double cursorY = 0.0;
	for (int laneIdx = 0; laneIdx < lanes.size(); ++laneIdx) {
		const CompMeta& lane = lanes.at(laneIdx);
		const QSet<int> memberSet(lane.nodes.cbegin(), lane.nodes.cend());

		// DFS to break cycles (mark back-edges).
		QHash<int, int> color; // 0 = white, 1 = gray, 2 = black
		QVector<int> roots;
		for (int u : lane.nodes) {
			if (isStartKind(graph.nodes.at(u).kind) || inEdges.at(u).isEmpty()) {
				roots.push_back(u);
			}
		}
		std::stable_sort(roots.begin(), roots.end(), [&](int a, int b) {
			const int ka = nodeKindOrder(graph.nodes.at(a).kind);
			const int kb = nodeKindOrder(graph.nodes.at(b).kind);
			return ka != kb ? ka < kb : graph.nodes.at(a).title.compare(graph.nodes.at(b).title, Qt::CaseInsensitive) < 0;
		});
		const auto runDfs = [&](auto&& self, int u) -> void {
			color.insert(u, 1);
			for (int e : outEdges.at(u)) {
				const int v = nodeIndex.value(graph.edges.at(e).toNode, -1);
				if (v < 0 || !memberSet.contains(v)) {
					continue;
				}
				const int c = color.value(v, 0);
				if (c == 1) {
					graph.edges[e].backEdge = true;
				} else if (c == 0) {
					self(self, v);
				}
			}
			color.insert(u, 2);
		};
		for (int r : roots) {
			if (color.value(r, 0) == 0) {
				runDfs(runDfs, r);
			}
		}
		for (int u : lane.nodes) {
			if (color.value(u, 0) == 0) {
				runDfs(runDfs, u);
			}
		}

		// Longest-path layering on the DAG (ignoring back-edges).
		QHash<int, int> inDeg;
		for (int u : lane.nodes) {
			inDeg.insert(u, 0);
		}
		for (int u : lane.nodes) {
			for (int e : outEdges.at(u)) {
				if (graph.edges.at(e).backEdge) {
					continue;
				}
				const int v = nodeIndex.value(graph.edges.at(e).toNode, -1);
				if (v >= 0 && memberSet.contains(v)) {
					inDeg[v] += 1;
				}
			}
		}
		QQueue<int> topo;
		QHash<int, int> rank;
		for (int u : lane.nodes) {
			if (inDeg.value(u) == 0) {
				rank.insert(u, 0);
				topo.enqueue(u);
			}
		}
		while (!topo.isEmpty()) {
			const int u = topo.dequeue();
			const int ru = rank.value(u, 0);
			for (int e : outEdges.at(u)) {
				if (graph.edges.at(e).backEdge) {
					continue;
				}
				const int v = nodeIndex.value(graph.edges.at(e).toNode, -1);
				if (v < 0 || !memberSet.contains(v)) {
					continue;
				}
				if (ru + 1 > rank.value(v, 0)) {
					rank.insert(v, ru + 1);
				}
				if (--inDeg[v] == 0) {
					topo.enqueue(v);
				}
			}
		}
		int maxRank = 0;
		for (int u : lane.nodes) {
			const int r = rank.value(u, 0);
			graph.nodes[u].layer = r;
			graph.nodes[u].clusterIndex = laneIdx;
			maxRank = std::max(maxRank, r);
		}

		// Group nodes by column (rank) and reduce wire crossings with barycenter passes.
		QVector<QVector<int>> columns(maxRank + 1);
		for (int u : lane.nodes) {
			columns[graph.nodes.at(u).layer].push_back(u);
		}
		for (QVector<int>& col : columns) {
			std::stable_sort(col.begin(), col.end(), [&](int a, int b) {
				const int ka = nodeKindOrder(graph.nodes.at(a).kind);
				const int kb = nodeKindOrder(graph.nodes.at(b).kind);
				return ka != kb ? ka < kb : graph.nodes.at(a).title.compare(graph.nodes.at(b).title, Qt::CaseInsensitive) < 0;
			});
		}
		QHash<int, double> orderPos;
		const auto refreshOrder = [&]() {
			orderPos.clear();
			for (const QVector<int>& col : std::as_const(columns)) {
				for (int pos = 0; pos < col.size(); ++pos) {
					orderPos.insert(col.at(pos), static_cast<double>(pos));
				}
			}
		};
		refreshOrder();
		for (int pass = 0; pass < 3; ++pass) {
			// Forward sweep (order column c by average predecessor y-order).
			for (int c = 1; c <= maxRank; ++c) {
				QHash<int, double> bary;
				for (int pos = 0; pos < columns[c].size(); ++pos) {
					const int u = columns[c].at(pos);
					double sum = 0.0;
					int cnt = 0;
					for (int e : inEdges.at(u)) {
						if (graph.edges.at(e).backEdge) {
							continue;
						}
						const int p = nodeIndex.value(graph.edges.at(e).fromNode, -1);
						if (p >= 0 && orderPos.contains(p)) {
							sum += orderPos.value(p);
							++cnt;
						}
					}
					bary.insert(u, cnt > 0 ? sum / cnt : static_cast<double>(pos));
				}
				std::stable_sort(columns[c].begin(), columns[c].end(), [&](int a, int b) {
					return bary.value(a) < bary.value(b);
				});
				refreshOrder();
			}
			// Backward sweep (order column c by average successor y-order).
			for (int c = maxRank - 1; c >= 0; --c) {
				QHash<int, double> bary;
				for (int pos = 0; pos < columns[c].size(); ++pos) {
					const int u = columns[c].at(pos);
					double sum = 0.0;
					int cnt = 0;
					for (int e : outEdges.at(u)) {
						if (graph.edges.at(e).backEdge) {
							continue;
						}
						const int nxt = nodeIndex.value(graph.edges.at(e).toNode, -1);
						if (nxt >= 0 && orderPos.contains(nxt)) {
							sum += orderPos.value(nxt);
							++cnt;
						}
					}
					bary.insert(u, cnt > 0 ? sum / cnt : static_cast<double>(pos));
				}
				std::stable_sort(columns[c].begin(), columns[c].end(), [&](int a, int b) {
					return bary.value(a) < bary.value(b);
				});
				refreshOrder();
			}
		}

		// Compute column heights so shorter columns vertically centre within the lane!
		QVector<double> colHeights(maxRank + 1, 0.0);
		double maxColHeight = 0.0;
		for (int c = 0; c <= maxRank; ++c) {
			double h = 0.0;
			for (int i = 0; i < columns[c].size(); ++i) {
				if (i > 0) {
					h += kLevelScriptRowGap;
				}
				h += graph.nodes.at(columns[c].at(i)).size.height();
			}
			colHeights[c] = h;
			maxColHeight = std::max(maxColHeight, h);
		}

		const double laneContentTop = cursorY + kLevelScriptClusterHeader + kLevelScriptClusterPadding;
		const double laneLeft = kLevelScriptClusterPadding;
		double maxRight = laneLeft + kLevelScriptNodeWidth;
		for (int c = 0; c <= maxRank; ++c) {
			const double x = laneLeft + c * (kLevelScriptNodeWidth + kLevelScriptColumnGap);
			double y = laneContentTop + (maxColHeight - colHeights[c]) * 0.5;
			for (int u : columns[c]) {
				graph.nodes[u].position = QPointF(x, y);
				y += graph.nodes.at(u).size.height() + kLevelScriptRowGap;
				maxRight = std::max(maxRight, x + graph.nodes.at(u).size.width());
			}
		}

		const double laneHeight = kLevelScriptClusterHeader + kLevelScriptClusterPadding * 2.0 + std::max(60.0, maxColHeight);
		LevelScriptGraphCluster cluster;
		cluster.id = QStringLiteral("cluster:%1").arg(laneIdx);
		cluster.title = lane.title;
		cluster.subtitle = lane.subtitle;
		cluster.bounds = QRectF(0.0, cursorY, maxRight + kLevelScriptClusterPadding, laneHeight);
		cluster.nodeCount = static_cast<int>(lane.nodes.size());
		cluster.hasProblems = lane.hasProblem;
		graph.clusters.push_back(cluster);
		cursorY += laneHeight + kLevelScriptClusterGap;
	}

	// Lay out standalone unreferenced functions neatly in a multi-column grid at the bottom.
	if (!standaloneNodes.isEmpty()) {
		std::stable_sort(standaloneNodes.begin(), standaloneNodes.end(), [&](int a, int b) {
			return graph.nodes.at(a).line != graph.nodes.at(b).line
				? graph.nodes.at(a).line < graph.nodes.at(b).line
				: graph.nodes.at(a).title.compare(graph.nodes.at(b).title, Qt::CaseInsensitive) < 0;
		});
		const int clusterIdx = static_cast<int>(graph.clusters.size());
		constexpr int kGridCols = 4;
		constexpr double kGridGapX = 28.0;
		const double contentTop = cursorY + kLevelScriptClusterHeader + kLevelScriptClusterPadding;
		double maxRight = kLevelScriptClusterPadding + kLevelScriptNodeWidth;
		double rowY = contentTop;
		for (int i = 0; i < standaloneNodes.size(); i += kGridCols) {
			double rowH = 0.0;
			for (int col = 0; col < kGridCols && (i + col) < standaloneNodes.size(); ++col) {
				const int u = standaloneNodes.at(i + col);
				const double x = kLevelScriptClusterPadding + col * (kLevelScriptNodeWidth + kGridGapX);
				graph.nodes[u].position = QPointF(x, rowY);
				graph.nodes[u].clusterIndex = clusterIdx;
				graph.nodes[u].layer = col;
				rowH = std::max(rowH, graph.nodes.at(u).size.height());
				maxRight = std::max(maxRight, x + graph.nodes.at(u).size.width());
			}
			rowY += rowH + kLevelScriptRowGap;
		}
		const double totalH = (rowY - kLevelScriptRowGap) - cursorY + kLevelScriptClusterPadding;
		LevelScriptGraphCluster cluster;
		cluster.id = QStringLiteral("cluster:standalone");
		cluster.title = Text::tr("Standalone & Helper Functions");
		const int standCount = static_cast<int>(standaloneNodes.size());
		cluster.subtitle = standCount == 1
			? Text::tr("1 function with no detected caller in this map")
			: Text::tr("%1 functions with no detected caller in this map").arg(standCount);
		cluster.bounds = QRectF(0.0, cursorY, maxRight + kLevelScriptClusterPadding, std::max(96.0, totalH));
		cluster.nodeCount = static_cast<int>(standaloneNodes.size());
		graph.clusters.push_back(cluster);
	}

	QRectF totalBounds;
	for (const LevelScriptGraphCluster& cluster : std::as_const(graph.clusters)) {
		totalBounds = totalBounds.isNull() ? cluster.bounds : totalBounds.united(cluster.bounds);
	}
	for (const LevelScriptGraphNode& node : std::as_const(graph.nodes)) {
		const QRectF r(node.position, node.size);
		totalBounds = totalBounds.isNull() ? r : totalBounds.united(r);
	}
	graph.bounds = totalBounds;
	return graph;
}

QJsonObject levelScriptGraphJson(const LevelScriptGraph& graph)
{
	QJsonArray nodes;
	for (const LevelScriptGraphNode& n : graph.nodes) {
		QJsonArray entIds;
		for (int id : n.entityIds) {
			entIds.append(id);
		}
		nodes.append(QJsonObject {
			{QStringLiteral("id"), n.id},
			{QStringLiteral("kind"), levelScriptGraphNodeKindId(n.kind)},
			{QStringLiteral("title"), n.title},
			{QStringLiteral("subtitle"), n.subtitle},
			{QStringLiteral("badges"), QJsonArray::fromStringList(n.badges)},
			{QStringLiteral("qualifiedName"), n.qualifiedName},
			{QStringLiteral("scriptPath"), n.scriptPath},
			{QStringLiteral("line"), n.line},
			{QStringLiteral("entityId"), n.entityId},
			{QStringLiteral("entityIds"), entIds},
			{QStringLiteral("className"), n.className},
			{QStringLiteral("hasError"), n.hasError},
			{QStringLiteral("hasWarning"), n.hasWarning},
			{QStringLiteral("canCreateFunction"), n.canCreateFunction},
			{QStringLiteral("cluster"), n.clusterIndex},
			{QStringLiteral("layer"), n.layer},
			{QStringLiteral("x"), n.position.x()},
			{QStringLiteral("y"), n.position.y()},
			{QStringLiteral("width"), n.size.width()},
			{QStringLiteral("height"), n.size.height()},
		});
	}
	QJsonArray edges;
	for (const LevelScriptGraphEdge& e : graph.edges) {
		edges.append(QJsonObject {
			{QStringLiteral("id"), e.id},
			{QStringLiteral("from"), e.fromNode},
			{QStringLiteral("to"), e.toNode},
			{QStringLiteral("kind"), levelScriptGraphEdgeKindId(e.kind)},
			{QStringLiteral("label"), e.label},
			{QStringLiteral("line"), e.line},
			{QStringLiteral("broken"), e.broken},
			{QStringLiteral("backEdge"), e.backEdge},
		});
	}
	QJsonArray clusters;
	for (const LevelScriptGraphCluster& c : graph.clusters) {
		clusters.append(QJsonObject {
			{QStringLiteral("id"), c.id},
			{QStringLiteral("title"), c.title},
			{QStringLiteral("subtitle"), c.subtitle},
			{QStringLiteral("nodeCount"), c.nodeCount},
			{QStringLiteral("hasProblems"), c.hasProblems},
			{QStringLiteral("x"), c.bounds.x()},
			{QStringLiteral("y"), c.bounds.y()},
			{QStringLiteral("width"), c.bounds.width()},
			{QStringLiteral("height"), c.bounds.height()},
		});
	}
	return QJsonObject {
		{QStringLiteral("idTech4"), graph.idTech4},
		{QStringLiteral("scope"), levelScriptGraphScopeId(graph.scope)},
		{QStringLiteral("script"), graph.scriptPath},
		{QStringLiteral("focusNode"), graph.focusNodeId},
		{QStringLiteral("nodeCount"), static_cast<int>(graph.nodes.size())},
		{QStringLiteral("edgeCount"), static_cast<int>(graph.edges.size())},
		{QStringLiteral("clusterCount"), static_cast<int>(graph.clusters.size())},
		{QStringLiteral("nodes"), nodes},
		{QStringLiteral("edges"), edges},
		{QStringLiteral("clusters"), clusters},
	};
}

QString levelScriptGraphSvg(const LevelScriptGraph& graph, bool darkTheme)
{
	const QString bg = darkTheme ? QStringLiteral("#15181E") : QStringLiteral("#F6F7F9");
	const QString laneBg = darkTheme ? QStringLiteral("#1C212A") : QStringLiteral("#ECEFF3");
	const QString laneStroke = darkTheme ? QStringLiteral("#2D3442") : QStringLiteral("#D2D7E0");
	const QString cardBg = darkTheme ? QStringLiteral("#222834") : QStringLiteral("#FFFFFF");
	const QString cardStroke = darkTheme ? QStringLiteral("#394254") : QStringLiteral("#C5CCD8");
	const QString textPrimary = darkTheme ? QStringLiteral("#ECEFF4") : QStringLiteral("#1D222B");
	const QString textMuted = darkTheme ? QStringLiteral("#9CA6B8") : QStringLiteral("#5C6678");
	const QString accent = QStringLiteral("#E8841A");
	const QString info = darkTheme ? QStringLiteral("#5AA9FA") : QStringLiteral("#1A73E8");
	const QString teal = darkTheme ? QStringLiteral("#4CC9B0") : QStringLiteral("#0F8B78");
	const QString green = darkTheme ? QStringLiteral("#5CC77B") : QStringLiteral("#1E8E3E");
	const QString warn = darkTheme ? QStringLiteral("#F2B84B") : QStringLiteral("#C57B00");
	const QString danger = darkTheme ? QStringLiteral("#EF6B6B") : QStringLiteral("#D93025");
	const QString purple = darkTheme ? QStringLiteral("#B48BF2") : QStringLiteral("#7C4DFF");

	const auto accentForNode = [&](LevelScriptGraphNodeKind kind) -> QString {
		switch (kind) {
		case LevelScriptGraphNodeKind::MapStart: return accent;
		case LevelScriptGraphNodeKind::EntityCaller: return info;
		case LevelScriptGraphNodeKind::AnimHook: return teal;
		case LevelScriptGraphNodeKind::Function: return green;
		case LevelScriptGraphNodeKind::ExternalFunction: return purple;
		case LevelScriptGraphNodeKind::MissingFunction: return danger;
		case LevelScriptGraphNodeKind::EntityTarget: return warn;
		case LevelScriptGraphNodeKind::EntityCluster: return warn;
		case LevelScriptGraphNodeKind::MissingEntity: return danger;
		case LevelScriptGraphNodeKind::Variable: return purple;
		}
		return green;
	};

	const auto colorForEdge = [&](const LevelScriptGraphEdge& e) -> QString {
		if (e.broken) {
			return danger;
		}
		switch (e.kind) {
		case LevelScriptGraphEdgeKind::EntityCall: return accent;
		case LevelScriptGraphEdgeKind::AnimCall: return teal;
		case LevelScriptGraphEdgeKind::DirectCall: return green;
		case LevelScriptGraphEdgeKind::ThreadCall: return info;
		case LevelScriptGraphEdgeKind::TriggerEntity: return warn;
		case LevelScriptGraphEdgeKind::RefEntity: return textMuted;
		case LevelScriptGraphEdgeKind::EntityTargetLink: return info;
		case LevelScriptGraphEdgeKind::VariableUse: return purple;
		}
		return textMuted;
	};

	const double pad = 28.0;
	const QRectF b = graph.bounds.isNull() ? QRectF(0, 0, 640, 200) : graph.bounds;
	const double viewX = b.left() - pad;
	const double viewY = b.top() - pad;
	const double viewW = std::max(320.0, b.width() + pad * 2.0);
	const double viewH = std::max(160.0, b.height() + pad * 2.0);

	QHash<QString, int> nodeIndex;
	for (int i = 0; i < graph.nodes.size(); ++i) {
		nodeIndex.insert(graph.nodes.at(i).id, i);
	}

	QString svg;
	svg.reserve(4096 + graph.nodes.size() * 600 + graph.edges.size() * 300);
	svg += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
	svg += QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"%1 %2 %3 %4\" width=\"%3\" height=\"%4\">\n")
			   .arg(viewX, 0, 'f', 1)
			   .arg(viewY, 0, 'f', 1)
			   .arg(viewW, 0, 'f', 1)
			   .arg(viewH, 0, 'f', 1);
	svg += QStringLiteral("<style>text{font-family:Inter,Manrope,'Segoe UI',sans-serif;}</style>\n");
	svg += QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" fill=\"%5\"/>\n")
			   .arg(viewX, 0, 'f', 1)
			   .arg(viewY, 0, 'f', 1)
			   .arg(viewW, 0, 'f', 1)
			   .arg(viewH, 0, 'f', 1)
			   .arg(bg);

	for (const LevelScriptGraphCluster& c : graph.clusters) {
		svg += QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" rx=\"10\" fill=\"%5\" stroke=\"%6\" stroke-width=\"1\"/>\n")
				   .arg(c.bounds.x(), 0, 'f', 1)
				   .arg(c.bounds.y(), 0, 'f', 1)
				   .arg(c.bounds.width(), 0, 'f', 1)
				   .arg(c.bounds.height(), 0, 'f', 1)
				   .arg(laneBg, laneStroke);
		svg += QStringLiteral("<text x=\"%1\" y=\"%2\" fill=\"%3\" font-size=\"12\" font-weight=\"700\">%4</text>\n")
				   .arg(c.bounds.x() + 14.0, 0, 'f', 1)
				   .arg(c.bounds.y() + 21.0, 0, 'f', 1)
				   .arg(textPrimary, escapeXml(c.title));
	}

	// Edges
	for (const LevelScriptGraphEdge& e : graph.edges) {
		const int u = nodeIndex.value(e.fromNode, -1);
		const int v = nodeIndex.value(e.toNode, -1);
		if (u < 0 || v < 0) {
			continue;
		}
		const LevelScriptGraphNode& from = graph.nodes.at(u);
		const LevelScriptGraphNode& to = graph.nodes.at(v);
		const QPointF p1(from.position.x() + from.size.width(), from.position.y() + from.size.height() * 0.5);
		const QPointF p2(to.position.x(), to.position.y() + to.size.height() * 0.5);
		const double reach = std::max(44.0, std::abs(p2.x() - p1.x()) * 0.45);
		const QString col = colorForEdge(e);
		const QString dash = (e.kind == LevelScriptGraphEdgeKind::ThreadCall || e.broken || e.backEdge)
			? QStringLiteral(" stroke-dasharray=\"6 4\"")
			: (e.kind == LevelScriptGraphEdgeKind::RefEntity ? QStringLiteral(" stroke-dasharray=\"2 3\"") : QString());
		const double sw = (e.kind == LevelScriptGraphEdgeKind::EntityCall || e.kind == LevelScriptGraphEdgeKind::TriggerEntity) ? 2.2 : 1.7;
		svg += QStringLiteral("<path d=\"M %1 %2 C %3 %4, %5 %6, %7 %8\" fill=\"none\" stroke=\"%9\" stroke-width=\"%10\"%11 opacity=\"0.88\"/>\n")
				   .arg(p1.x(), 0, 'f', 1).arg(p1.y(), 0, 'f', 1)
				   .arg(p1.x() + reach, 0, 'f', 1).arg(p1.y(), 0, 'f', 1)
				   .arg(p2.x() - reach, 0, 'f', 1).arg(p2.y(), 0, 'f', 1)
				   .arg(p2.x(), 0, 'f', 1).arg(p2.y(), 0, 'f', 1)
				   .arg(col).arg(sw, 0, 'f', 1).arg(dash);
		// Arrowhead
		svg += QStringLiteral("<polygon points=\"%1,%2 %3,%4 %5,%6\" fill=\"%7\"/>\n")
				   .arg(p2.x(), 0, 'f', 1).arg(p2.y(), 0, 'f', 1)
				   .arg(p2.x() - 7.0, 0, 'f', 1).arg(p2.y() - 3.8, 0, 'f', 1)
				   .arg(p2.x() - 7.0, 0, 'f', 1).arg(p2.y() + 3.8, 0, 'f', 1)
				   .arg(col);
	}

	// Nodes
	for (const LevelScriptGraphNode& n : graph.nodes) {
		const QString strip = accentForNode(n.kind);
		const QString stroke = (n.hasError || n.kind == LevelScriptGraphNodeKind::MissingFunction) ? danger
			: (n.hasWarning || n.kind == LevelScriptGraphNodeKind::MissingEntity)                  ? warn
																								   : cardStroke;
		const QString dash = (n.kind == LevelScriptGraphNodeKind::MissingFunction || n.kind == LevelScriptGraphNodeKind::MissingEntity)
			? QStringLiteral(" stroke-dasharray=\"5 3\"")
			: QString();
		svg += QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" rx=\"7\" fill=\"%5\" stroke=\"%6\" stroke-width=\"1.4\"%7/>\n")
				   .arg(n.position.x(), 0, 'f', 1).arg(n.position.y(), 0, 'f', 1)
				   .arg(n.size.width(), 0, 'f', 1).arg(n.size.height(), 0, 'f', 1)
				   .arg(cardBg, stroke, dash);
		svg += QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"4\" height=\"%3\" rx=\"2\" fill=\"%4\"/>\n")
				   .arg(n.position.x() + 3.0, 0, 'f', 1).arg(n.position.y() + 6.0, 0, 'f', 1)
				   .arg(std::max(12.0, n.size.height() - 12.0), 0, 'f', 1).arg(strip);
		svg += QStringLiteral("<text x=\"%1\" y=\"%2\" fill=\"%3\" font-size=\"12\" font-weight=\"700\">%4</text>\n")
				   .arg(n.position.x() + 14.0, 0, 'f', 1).arg(n.position.y() + 19.0, 0, 'f', 1)
				   .arg(textPrimary, escapeXml(elideSvgText(n.title, 28)));
		if (!n.subtitle.isEmpty()) {
			svg += QStringLiteral("<text x=\"%1\" y=\"%2\" fill=\"%3\" font-size=\"10.5\">%4</text>\n")
					   .arg(n.position.x() + 14.0, 0, 'f', 1).arg(n.position.y() + 35.0, 0, 'f', 1)
					   .arg(textMuted, escapeXml(elideSvgText(n.subtitle, 34)));
		}
		if (!n.badges.isEmpty()) {
			const QString badgeLine = n.badges.mid(0, 3).join(QStringLiteral(" · "));
			svg += QStringLiteral("<text x=\"%1\" y=\"%2\" fill=\"%3\" font-size=\"9.5\" font-weight=\"600\">%4</text>\n")
					   .arg(n.position.x() + 14.0, 0, 'f', 1).arg(n.position.y() + n.size.height() - 9.0, 0, 'f', 1)
					   .arg(strip, escapeXml(elideSvgText(badgeLine, 34)));
		}
	}
	svg += QStringLiteral("</svg>\n");
	return svg;
}

} // namespace slopstudio
