// The Levels Tools tab, after Blender's Tool tab in the sidebar: every
// editing command in one place, grouped, each button the command itself, so
// its enabled state, check state and key follow the menus and command search.
// Groups a map's format cannot use are hidden.

#include "app/application_shell.h"
#include "app/studio_actions.h"
#include "app/studio_sidebar.h"
#include "core/level_idtech4.h"

#include <QAction>
#include <QCoreApplication>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace slopstudio {

namespace {

struct ToolGroup {
	const char* id;
	const char* title;
	QList<const char*> commands;
};

const QList<ToolGroup>& toolGroups()
{
	static const QList<ToolGroup> groups {
		{"clipboard", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Clipboard"),
			{"map.copySelection", "map.cutSelection", "map.copySurface", "map.paste", "map.pasteAtOriginal", "map.pasteAtCursor", "map.pasteToCamera", "map.pasteWithOffset", "map.pasteSurface",
				"map.importMap", "map.exportSelectionAsMap", "map.exportSelectionAsObj"}},
		{"brush", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Brush"),
			{"map.clipTool", "map.quickClip", "map.clipSelection", "map.clipperOptions", "map.hollowSelection", "map.hollowTouching", "map.makeRoom", "map.makeRoomOptions", "map.bevelBrush", "map.carve", "map.mergeBrushes",
				"map.wrapMerge", "map.wrapMergePoints", "map.intersect", "map.editBrushComponents", "map.makeDetail", "map.makeStructural"}},
		// NetRadiant Custom's Brush menu prefabs (app/level_prism_actions.cpp).
		{"brush-shapes", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Brush Shapes"),
			{"map.makePrism", "map.makeCone", "map.makeSphere", "map.make3SidedPrism", "map.make4SidedPrism", "map.make5SidedPrism",
				"map.make6SidedPrism", "map.make7SidedPrism", "map.make8SidedPrism", "map.make9SidedPrism",
				// TrenchBroom's Create Brush (app/level_brush_points_actions.cpp)
				// and Brush Tool (app/level_brush_assemble_actions.cpp).
				"map.createBrushFromPoints", "map.assembleBrushTool", "map.createAssembledBrush"}},
		{"vertices", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Vertices"),
			{"map.vertexTool", "map.edgeTool", "map.faceTool", "map.componentMoveTool", "map.componentRotateTool", "map.componentScaleTool", "map.componentShearTool", "map.componentPivotTool", "map.componentResetPivot", "map.componentGizmoOptions", "map.transformComponents", "map.snapPickedVertex", "map.componentUvLock", "map.componentUvFit", "map.componentXray", "map.insertVertexTool", "map.splitComponents", "map.extrudeFaces", "map.extrudeSplit", "map.extrudePrecisely", "map.sweepTool", "map.sweepApply", "map.sweepDecreaseScale", "map.sweepIncreaseScale", "map.sweepFaces", "map.removeComponents", "map.snapVertices", "map.copyVertexCoordinates"}},
		{"component-selection", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Component Selection"),
			{"map.nextComponent", "map.previousComponent", "map.componentTouchingEdges", "map.componentTouchingFaces", "map.growComponents", "map.shrinkComponents", "map.connectedComponents"}},
		{"transform", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Transform"),
			{"map.translateTool", "map.rotateTool", "map.scaleTool", "map.rotateOrScaleTool", "map.transformTool", "map.selectOrTransformTool", "map.buildTool", "map.setObjectPivot", "map.resetObjectPivot", "map.moveSelection", "map.resizeSelection", "map.scaleSelection", "map.rotatePrecisely", "map.rotateLeft", "map.rotateRight", "map.rollClockwise",
				"map.rollCounterclockwise", "map.pitchClockwise", "map.pitchCounterclockwise", "map.flipHorizontal",
				"map.flipVertical", "map.flipX", "map.flipY", "map.flipZ", "map.rotateX", "map.rotateY", "map.rotateZ", "map.shearTool", "map.shearSelection", "map.snapToGrid", "map.roundToGrid", "map.dropToFloor", "map.duplicateWithOffset", "map.duplicateUnique",
				"map.repeat", "map.clearRepeat", "map.copyRepeatRecipe", "map.repeatTransforms", "map.resetRepeatTransforms", "map.adjustLastOperation"}},
		{"nudge", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Nudge"),
			{"map.nudgeLeft", "map.nudgeRight", "map.nudgeForward", "map.nudgeBack", "map.nudgeDepthUp", "map.nudgeDepthDown", "map.nudgeWorldUp",
				"map.nudgeWorldDown"}},
		{"duplicate-move", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Duplicate and Move"),
			{"map.duplicateMoveLeft", "map.duplicateMoveRight", "map.duplicateMoveForward", "map.duplicateMoveBack", "map.duplicateMoveDepthUp",
				"map.duplicateMoveDepthDown", "map.moveToCamera"}},
		{"align", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Align"),
			{"map.alignLeft", "map.alignRight", "map.alignTop", "map.alignBottom", "map.alignCentreHorizontal", "map.alignCentreVertical"}},
		{"select", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Select"),
			{"map.selectAll", "map.selectNone", "map.invertSelection", "map.selectSiblings", "map.expandSelectionToLayers", "map.selectSourceLines", "map.selectConnectedEntities", "map.selectAllOfType", "map.selectTextured", "map.selectSimilar", "map.selectByTexture", "map.selectTargets", "map.selectSources",
				"map.selectWholeEntities", "map.selectInside", "map.selectTouching", "map.selectCompleteTall", "map.selectPartialTall", "map.hideSelection",
				"map.isolateSelection", "map.showAll"}},
		{"navigate", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Navigate"),
			{"map.frameSelection", "map.focusCameraOnSelection", "map.levelCamera", "map.resetCameraZoom", "map.cameraFloorUp", "map.cameraFloorDown", "map.cameraSpeedUp", "map.cameraSpeedDown", "map.centerOnSelection",
				"map.zoomToFit", "map.zoomActualSize", "map.resetPlanViews", "map.goToCoordinates", "map.findObject"}},
		{"entities", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Entities"),
			{"map.addEntity", "map.createEntity", "map.tieToEntity", "map.moveToWorld", "map.movePrimitivesToEntity", "map.movePrimitivesToFirstEntity", "map.moveSelectedToWorld",
				"map.explodeEntity", "map.explodeEntityUnique", "map.connectEntities", "map.killConnectEntities", "map.replaceKeyValues", "map.setEntityColour",
					"map.normaliseEntityColour", "map.replaceWithPrefab"}},
		{"idtech4", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "idTech4 Scripts & Lights"),
			{"map.toggleMapScript", "map.openMapScript", "map.createScriptFunction", "map.editLight"}},
		{"groups", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Groups"),
			{"map.openGroup", "map.closeGroup", "map.closeAllGroups", "map.moveToLayer", "map.createLinkedDuplicate", "map.selectLinkedGroups", "map.updateLinkedGroups", "map.separateLinkedGroups", "map.addProtectedProperty", "map.clearProtectedProperties", "map.extractLinkedGroups"}},
		{"surfaces", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Surfaces"),
			{"map.applyTexture", "map.replaceTexture", "map.revealMaterial", "map.alignSurfaces", "map.uvEditor", "map.showFaceInspector", "map.uvTool", "map.paintMaterial", "map.sampleMaterial",
				"map.surfaceReset", "map.surfaceRadiantReset", "map.resetTextures", "map.surfaceFitWidth", "map.surfaceFitHeight",
				"map.surfaceProjectAxial", "map.surfaceProjectView", "map.surfaceProjectCamera", "map.surfaceClearFlags"}},
		{"camera-textures", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Move Textures from Camera"),
			{"map.moveTexturesUp", "map.moveTexturesDown", "map.moveTexturesLeft", "map.moveTexturesRight", "map.moveTexturesUpCoarse",
				"map.moveTexturesDownCoarse", "map.moveTexturesLeftCoarse", "map.moveTexturesRightCoarse", "map.moveTexturesUpFine",
				"map.moveTexturesDownFine", "map.moveTexturesLeftFine", "map.moveTexturesRightFine", "map.flipTexturesHorizontally",
				"map.flipTexturesVertically"}},
		{"rotate-textures", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Rotate Textures"),
			{"map.rotateTexturesClockwise", "map.rotateTexturesClockwiseCoarse", "map.rotateTexturesClockwiseFine",
				"map.rotateTexturesCounterclockwise", "map.rotateTexturesCounterclockwiseCoarse", "map.rotateTexturesCounterclockwiseFine"}},
		{"patches", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Patches"),
			{"map.addPatch", "map.patchCylinder", "map.patchSquareCylinder", "map.patchEndCap", "map.patchBevel", "map.patchClassicCone",
				"map.patchSphere", "map.patchExactCylinder", "map.patchExactCone", "map.patchExactSphere", "map.editPatch", "map.stitchPatches", "map.splitPatchRows", "map.splitPatchColumns", "map.mergePatches", "map.capPatch", "map.thickenPatch", "map.deformPatch", "map.convertToPatches", "map.patchInvert", "map.patchTranspose"}},
		{"patchMatrix", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Patch Rows and Columns"),
			{"map.patchInsertColumns", "map.patchAddColumns", "map.patchInsertRows", "map.patchAddRows", "map.patchDeleteFirstColumns",
				"map.patchDeleteLastColumns", "map.patchDeleteFirstRows", "map.patchDeleteLastRows", "map.patchRedisperseColumns",
				"map.patchRedisperseRows", "map.patchSmoothColumns", "map.patchSmoothRows"}},
		{"doom", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Sectors and Lines"),
			{"map.drawSector", "map.makeSectorMode", "map.addSector", "map.addThing", "map.splitLinedefs", "map.curveLinedefs", "map.flipLinedefs", "map.mergeVertices",
				"map.joinSectors", "map.mergeSectors", "map.makeDoor", "map.raiseCameraSurface", "map.lowerCameraSurface", "map.brightenCameraSurface",
				"map.darkenCameraSurface", "map.nudgeCameraTextureLeft", "map.nudgeCameraTextureRight", "map.nudgeCameraTextureUp",
				"map.nudgeCameraTextureDown", "map.dragCameraTextures", "map.alignWallTexturesCrosshair", "map.alignWallTextures"}},
		{"region", QT_TRANSLATE_NOOP("SlopStudioLevelTools", "Region and Build"),
			{"map.regionSetSelection", "map.regionSetView", "map.regionDraw", "map.regionSetBrush", "map.regionBounds", "map.regionSelect",
				"map.regionClear", "map.regionSave", "map.regionCompile", "build.runLast", "compiler.rerunLast", "game.launch", "map.exportMap", "map.exportMapAsObj",
				"map.mapInfo", "map.repairHealth", "map.loadLeakTrail", "map.loadPortals"}},
	};
	return groups;
}

} // namespace

void ApplicationShell::buildLevelToolsPage(SidebarPage* page)
{
	m_levelToolsFilter = new QLineEdit;
	m_levelToolsFilter->setObjectName(QStringLiteral("levelToolsFilter"));
	m_levelToolsFilter->setPlaceholderText(tr("Filter tools…"));
	m_levelToolsFilter->setClearButtonEnabled(true);
	m_levelToolsFilter->setMinimumWidth(0);
	m_levelToolsFilter->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_levelToolsFilter->setAccessibleName(tr("Filter level tools"));
	m_levelToolsFilter->setAccessibleDescription(tr("Type part of a command or section name to filter the tools below."));
	connect(m_levelToolsFilter, &QLineEdit::textChanged, this, [this]() { filterLevelToolsPage(); });
	page->addWidget(m_levelToolsFilter);
	for (const ToolGroup& group : toolGroups()) {
		auto* body = new QWidget;
		body->setObjectName(QStringLiteral("levelTools-%1").arg(QLatin1String(group.id)));
		auto* layout = new QVBoxLayout(body);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(1);
		for (const char* id : group.commands) {
			QAction* action = m_commands ? m_commands->action(QString::fromLatin1(id)) : nullptr;
			if (!action) {
				continue;
			}
			auto* button = new QPushButton(action->icon(), QString(action->text()).remove(QLatin1Char('&')));
			button->setObjectName(QStringLiteral("levelToolsRow-") + QString::fromLatin1(id));
			button->setProperty("sidebarToolRow", true);
			button->setAccessibleName(button->text());
			button->setFocusPolicy(Qt::TabFocus);
			bindCommandButton(button, action);
			if (action->isCheckable()) {
				button->setCheckable(true);
				button->setChecked(action->isChecked());
				connect(action, &QAction::toggled, button, &QPushButton::setChecked);
			}
			layout->addWidget(button);
		}
		// The first two groups start open; the rest wait to be asked for.
		const QString groupId = QLatin1String(group.id);
		SidebarSection* section = addLevelSidebarSection(page, QStringLiteral("tools.") + groupId, QCoreApplication::translate("SlopStudioLevelTools", group.title), body, 0,
			groupId == QLatin1String("brush") || groupId == QLatin1String("transform"));
		m_levelToolSections.insert(groupId, section);
		// NetRadiant Custom's CSG Tool window, as the section after Brush
		// (level_csg_tool_actions.cpp); CSG Tool opens it.
		if (groupId == QLatin1String("brush")) {
			m_levelToolSections.insert(QStringLiteral("csg"), addLevelSidebarSection(page, QStringLiteral("tools.csg"),
				QCoreApplication::translate("SlopStudioLevelTools", "CSG Tool"), buildLevelCsgToolPanel(), 0, false));
		}
	}
	refreshLevelToolsPage();
}

void ApplicationShell::filterLevelToolsPage()
{
	if (m_levelToolSections.isEmpty()) {
		return;
	}
	const QString query = m_levelToolsFilter ? m_levelToolsFilter->text().trimmed() : QString();
	const bool filtering = !query.isEmpty();
	if (filtering && !m_levelToolsFilterActive) {
		m_levelToolSectionsPreFilter.clear();
		for (auto it = m_levelToolSections.cbegin(); it != m_levelToolSections.cend(); ++it) {
			if (it.value()) {
				m_levelToolSectionsPreFilter.insert(it.key(), it.value()->isExpanded());
			}
		}
		m_levelToolsFilterActive = true;
	}
	for (auto it = m_levelToolSections.cbegin(); it != m_levelToolSections.cend(); ++it) {
		SidebarSection* section = it.value();
		if (!section) {
			continue;
		}
		const bool allowed = section->property("formatAllowed").toBool();
		const auto buttons = section->body() ? section->body()->findChildren<QPushButton*>() : QList<QPushButton*>();
		bool toolRows = false;
		bool anyMatch = false;
		const bool titleMatch = !filtering || section->title().contains(query, Qt::CaseInsensitive);
		for (QPushButton* button : buttons) {
			if (!button->property("sidebarToolRow").toBool()) {
				continue;
			}
			toolRows = true;
			const bool match = titleMatch || button->text().contains(query, Qt::CaseInsensitive)
				|| button->toolTip().contains(query, Qt::CaseInsensitive)
				|| button->objectName().contains(query, Qt::CaseInsensitive);
			button->setVisible(!filtering || match);
			anyMatch |= match;
		}
		const bool showSection = allowed && (!filtering || (toolRows ? anyMatch : titleMatch));
		section->setVisible(showSection);
		if (filtering && showSection) {
			const QSignalBlocker blocker(section);
			section->setExpanded(true);
		} else if (!filtering && m_levelToolsFilterActive && m_levelToolSectionsPreFilter.contains(it.key())) {
			const QSignalBlocker blocker(section);
			section->setExpanded(m_levelToolSectionsPreFilter.value(it.key()));
		}
	}
	if (!filtering && m_levelToolsFilterActive) {
		m_levelToolSectionsPreFilter.clear();
		m_levelToolsFilterActive = false;
	}
}

void ApplicationShell::refreshLevelToolsPage()
{
	if (m_levelToolSections.isEmpty()) {
		return;
	}
	const bool quake = m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map;
	const bool doom = m_levelMapDocument.format == LevelMapFormat::DoomWad;
	const bool unknown = m_levelMapDocument.format == LevelMapFormat::Unknown;
	// What a format cannot use is hidden, not just disabled.
	const QHash<QString, bool> shown {
		{QStringLiteral("clipboard"), quake || unknown},
		{QStringLiteral("brush"), quake || unknown},
		{QStringLiteral("csg"), quake || unknown},
		{QStringLiteral("brush-shapes"), quake || unknown},
		{QStringLiteral("vertices"), quake || unknown},
		{QStringLiteral("component-selection"), quake || unknown},
		{QStringLiteral("patchMatrix"), m_levelMapDocument.format == LevelMapFormat::Quake3Map},
		{QStringLiteral("entities"), quake || unknown},
		{QStringLiteral("idtech4"), levelMapIsIdTech4(m_levelMapDocument)},
		{QStringLiteral("groups"), true},
		{QStringLiteral("patches"), m_levelMapDocument.format == LevelMapFormat::Quake3Map},
		{QStringLiteral("camera-textures"), quake || unknown},
		{QStringLiteral("rotate-textures"), quake || unknown},
		{QStringLiteral("doom"), doom},
		{QStringLiteral("region"), quake || unknown},
	};
	for (auto it = m_levelToolSections.cbegin(); it != m_levelToolSections.cend(); ++it) {
		const bool allowed = shown.value(it.key(), true);
		it.value()->setProperty("formatAllowed", allowed);
		it.value()->setVisible(allowed);
	}
	filterLevelToolsPage();
}

} // namespace slopstudio
