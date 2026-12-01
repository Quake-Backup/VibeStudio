#include "app/application_shell.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/studio_actions.h"
#include "app/wrapping_action_button.h"
#include "core/level_idtech4.h"
#include "core/level_model_placement.h"
#include "core/level_placement.h"
#include "core/level_prefab.h"
#include "core/level_scene_locks.h"
#include <QAction>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace slopstudio
{

namespace
{

QString cameraSoundKeyValue(const LevelMapDocument &document, const QString &path)
{
	if (document.format != LevelMapFormat::Quake3Map && path.startsWith(QStringLiteral("sound/"), Qt::CaseInsensitive))
	{
		return path.mid(6);
	}
	return path;
}

ResizeBox entityBoundsForClass(const EntityDefinitionCatalogue &definitions, const QString &className)
{
	ResizeBox bounds{{-8, -8, -8}, {8, 8, 8}};
	EntityClassDefinition definition;
	if (definitions.classForName(className, &definition) && definition.hasSize)
	{
		for (int axis = 0; axis < 3; ++axis)
		{
			bounds.mins[axis] = definition.mins[axis];
			bounds.maxs[axis] = definition.maxs[axis];
		}
	}
	return bounds;
}

ResizeBox prefabRelativeBounds(const LevelPrefab &prefab)
{
	ResizeBox bounds{{-8, -8, -8}, {8, 8, 8}};
	LevelMapDocument preview;
	if (!inspectLevelPrefab(prefab, &preview, nullptr, nullptr))
	{
		return bounds;
	}
	QVector<LevelMapSelectionRef> objects;
	for (const auto &brush : std::as_const(preview.brushes))
	{
		objects.push_back({LevelMapSelectionKind::QuakeBrush, brush.id});
	}
	for (const auto &patch : std::as_const(preview.patches))
	{
		objects.push_back({LevelMapSelectionKind::QuakePatch, patch.id});
	}
	for (const auto &entity : std::as_const(preview.entities))
	{
		if (entity.id > 0)
		{
			objects.push_back({LevelMapSelectionKind::Entity, entity.id});
		}
	}
	LevelMapVec3 low, high;
	if (!objects.isEmpty() && levelMapObjectsBounds(preview, objects, &low, &high) && prefab.anchor.valid)
	{
		bounds.mins = {low.x - prefab.anchor.x, low.y - prefab.anchor.y, low.z - prefab.anchor.z};
		bounds.maxs = {high.x - prefab.anchor.x, high.y - prefab.anchor.y, high.z - prefab.anchor.z};
	}
	return bounds;
}

} // namespace

QWidget *ApplicationShell::buildLevelCameraPlacementTools()
{
	auto *panel = new QWidget;
	panel->setObjectName(QStringLiteral("levelCameraPlacementTools"));
	panel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
	auto *layout = new QVBoxLayout(panel);
	layout->setContentsMargins(0, 4, 0, 0);
	auto *label = new QLabel(tr("Clearance"));
	label->setObjectName(QStringLiteral("levelCameraPlacementLabel"));
	label->setWordWrap(true);
	layout->addWidget(label);
	m_levelCameraClearance = new QDoubleSpinBox;
	m_levelCameraClearance->setObjectName(QStringLiteral("levelCameraPlacementClearance"));
	m_levelCameraClearance->setRange(0, 4096);
	m_levelCameraClearance->setDecimals(3);
	m_levelCameraClearance->setKeyboardTracking(false);
	m_levelCameraClearance->setAccessibleName(tr("Camera placement clearance"));
	m_levelCameraClearance->setToolTip(
		tr("Extra distance from the camera surface. Entity definition bounds stay outside the surface; classes without bounds use an "
		   "8-unit marker. Placement follows the map grid. Doom and Hexen things use the floor and ignore clearance."));
	label->setBuddy(m_levelCameraClearance);
	layout->addWidget(m_levelCameraClearance);
	m_levelCameraPlace = new WrappingActionButton(tr("Place at Camera Surface"));
	m_levelCameraPlace->setObjectName(QStringLiteral("levelCameraPlace"));
	m_levelCameraPlace->setFocusPolicy(Qt::TabFocus);
	m_levelCameraPlace->setAccessibleName(tr("Place selected class at camera surface"));
	m_levelCameraPlace->setToolTip(tr("Aim the camera at map geometry, select a class above, then place it on the surface at the camera "
									  "centre. Doom and Hexen things require a floor. Undo removes the placement."));
	layout->addWidget(m_levelCameraPlace);
	connect(m_levelCameraPlace, &QAbstractButton::clicked, this, &ApplicationShell::placeLevelMapPaletteAtCamera);
	connect(m_levelMapPalette, &QTreeWidget::currentItemChanged, this, [this] { refreshLevelCameraPlacementTools(); });
	refreshLevelCameraPlacementTools();
	return panel;
}

void ApplicationShell::connectLevelCameraPlacement()
{
	connect(m_levelMap3D, &ModelViewport::paletteDropped, this, &ApplicationShell::placeFromLevelMapPaletteAtCameraPoint);
	m_levelMap3D->setOverlayPainter(
		[this](QPainter &painter)
		{
			paintLevelCameraPortals(painter);
			paintLevelCameraUvTool(painter);
			if (!m_levelCameraPlace || !m_levelCameraPlace->isEnabled() || m_levelMap3D->isRendering() || !m_levelMap3D->acceptsSceneInput() ||
				m_levelMap3D->brushDrawTool() || m_levelMap3D->isLooking() || m_levelMap3D->isMovingSelection() ||
				m_levelMap3D->isResizingSelection() || m_levelMap3D->editingMove() || m_levelMap3D->surfaceStrokeActive() ||
				m_levelMap3D->materialStrokeActive() || m_levelMap3D->paletteDropActive())
			{
				return;
			}
			const QPointF centre(m_levelMap3D->width() * 0.5, m_levelMap3D->height() * 0.5);
			painter.save();
			// Two tones retain a visible shape on both bright and dark surfaces.
			for (bool outline : {true, false})
			{
				painter.setPen(QPen(outline ? Qt::black : Qt::white, outline ? 3.5 : 1.5));
				for (const QPointF &direction : {QPointF(1, 0), QPointF(-1, 0), QPointF(0, 1), QPointF(0, -1)})
				{
					painter.drawLine(centre + direction * 4, centre + direction * 10);
				}
			}
			painter.restore();
		});
}

void ApplicationShell::refreshLevelCameraPlacementTools()
{
	if (!m_levelCameraPlace)
	{
		return;
	}
	const auto *item = m_levelMapPalette->currentItem();
	const QString payload = item ? item->data(0, Qt::UserRole).toString() : QString();
	const bool quake = m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map;
	const bool doom = m_levelMapDocument.format == LevelMapFormat::DoomWad
		&& (m_levelMapDocument.doomFormat != LevelMapDoomFormat::Udmf || m_levelMapDocument.doomUdmf != nullptr);
	const bool ready = m_levelMap3D && m_levelMap3D->acceptsSceneInput() && levelMap3DShowing();
	const bool enabled =
		ready && ((quake && payload.startsWith(QStringLiteral("entity:"))) || (doom && payload.startsWith(QStringLiteral("thing:"))));
	m_levelCameraPlace->setEnabled(enabled);
	m_levelCameraClearance->setEnabled(quake);
	if (m_levelMap3D)
	{
		m_levelMap3D->update();
	}
	if (m_levelMapViewport)
	{
		m_levelCameraClearance->setSingleStep(m_levelMapViewport->snapToGrid() ? m_levelMapViewport->gridSize() : 1.0);
	}
	if (m_commands)
	{
		if (auto *action = m_commands->action(QStringLiteral("map.placeAtCamera")))
		{
			action->setEnabled(enabled);
		}
	}
}

void ApplicationShell::placeLevelMapPaletteAtCamera()
{
	const auto *item = m_levelMapPalette ? m_levelMapPalette->currentItem() : nullptr;
	const QString payload = item ? item->data(0, Qt::UserRole).toString() : QString();
	if (!m_levelMap3D || !m_levelMapViewport || !levelMap3DShowing() || !m_levelMap3D->acceptsSceneInput() || payload.isEmpty())
	{
		statusBar()->showMessage(tr("Show the camera and select a class in Create before placing it."));
		return;
	}
	CameraSurfacePoint surface;
	int triangle = -1;
	if (!m_levelMap3D->surfacePointAt({m_levelMap3D->width() * 0.5, m_levelMap3D->height() * 0.5}, &surface, &triangle) || triangle < 0 ||
		triangle >= m_levelMap3DOwners.size())
	{
		statusBar()->showMessage(m_levelMap3D->isRendering()
									 ? tr("Wait for the camera to finish rendering before placing an object.")
									 : tr("No current surface at the camera centre. Finish active tools and aim at map geometry."));
		return;
	}
	const auto owner = m_levelMap3DOwners.at(triangle);
	const double grid = m_levelMapViewport->snapToGrid() ? m_levelMapViewport->gridSize() : 0.0;
	LevelPlacementRequest request;
	BoxResizePoint origin;
	QString what;
	if (payload.startsWith(QStringLiteral("entity:")) &&
		(m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map))
	{
		if (owner.kind != LevelMapSelectionKind::QuakeBrush && owner.kind != LevelMapSelectionKind::QuakePatch)
		{
			statusBar()->showMessage(tr("Aim at a brush or patch surface to place an entity."));
			return;
		}
		request.operation = LevelPlacementOperation::AddEntity;
		request.className = payload.mid(7).trimmed();
		what = request.className;
		ResizeBox bounds{{-8, -8, -8}, {8, 8, 8}};
		EntityClassDefinition definition;
		if (m_entityDefinitions.classForName(request.className, &definition))
		{
			if (definition.kind != EntityClassKind::Point)
			{
				statusBar()->showMessage(tr("Select a point entity class in Create."));
				return;
			}
			if (definition.hasSize)
			{
				for (int axis = 0; axis < 3; ++axis)
				{
					bounds.mins[axis] = definition.mins[axis];
					bounds.maxs[axis] = definition.maxs[axis];
				}
			}
		}
		if (!cameraSurfacePlacement(surface, bounds, m_levelCameraClearance ? m_levelCameraClearance->value() : 0, grid, &origin))
		{
			statusBar()->showMessage(tr("The entity bounds, clearance or grid would place it outside the editable map range."));
			return;
		}
	}
	else if (payload.startsWith(QStringLiteral("thing:")) && m_levelMapDocument.format == LevelMapFormat::DoomWad &&
			 (m_levelMapDocument.doomFormat != LevelMapDoomFormat::Udmf || m_levelMapDocument.doomUdmf != nullptr))
	{
		const bool udmf = m_levelMapDocument.doomFormat == LevelMapDoomFormat::Udmf;
		const double minNormalZ = udmf ? 0.25 : 0.999;
		if (owner.kind != LevelMapSelectionKind::DoomSector || surface.normal[2] < minNormalZ ||
			triangle >= m_levelPreviewMaterialTargets.size() ||
			m_levelPreviewMaterialTargets[triangle].kind != LevelMaterialKind::SectorFloor)
		{
			statusBar()->showMessage(tr("Aim at a Doom, Hexen or UDMF sector floor to place a thing."));
			return;
		}
		request.operation = LevelPlacementOperation::AddThing;
		bool validType = false;
		request.thingType = payload.mid(6).toInt(&validType);
		if (!validType || request.thingType <= 0)
		{
			statusBar()->showMessage(tr("Select a valid thing type in Create."));
			return;
		}
		what = tr("Thing %1").arg(request.thingType);
		origin = surface.position;
		if (grid > 0)
		{
			origin[0] = snapLevelMapCoordinate(origin[0], grid);
			origin[1] = snapLevelMapCoordinate(origin[1], grid);
		}
		// Binary Doom/Hexen stores integer coordinates even with snapping off.
		// UDMF keeps fractional coordinates. Validate the final stored location.
		if (!udmf)
		{
			origin[0] = std::round(origin[0]);
			origin[1] = std::round(origin[1]);
		}
		QPointF snappedScreen;
		CameraSurfacePoint snappedSurface;
		int snappedTriangle = -1;
		if (!m_levelMap3D->projectToView({float(origin[0]), float(origin[1]), float(origin[2])}, &snappedScreen) ||
			!m_levelMap3D->surfacePointAt(snappedScreen, &snappedSurface, &snappedTriangle) || snappedTriangle < 0 ||
			snappedTriangle >= m_levelPreviewMaterialTargets.size() ||
			m_levelPreviewMaterialTargets[snappedTriangle].kind != LevelMaterialKind::SectorFloor ||
			snappedTriangle >= m_levelMap3DOwners.size() || m_levelMap3DOwners[snappedTriangle] != owner)
		{
			statusBar()->showMessage(
				tr("The snapped position leaves the visible floor. Reduce the grid or aim further inside the sector."));
			return;
		}
	}
	else
	{
		statusBar()->showMessage(tr("Select a class supported by the open map."));
		return;
	}
	request.offset = {origin[0], origin[1], origin[2], true};
	QString error;
	if (!runLevelPlacementFromUi(request, &error))
	{
		statusBar()->showMessage(tr("Could not place at the camera surface: %1").arg(error));
		return;
	}
	if (request.operation == LevelPlacementOperation::AddEntity)
	{
		m_lastAddedEntityClass = request.className;
	}
	else
	{
		m_lastAddedThingType = request.thingType;
	}
	recordActivity(tr("Object placed at camera surface"), what, QStringLiteral("level-map"), OperationState::Warning,
				   tr("Unsaved map edit"));
	refreshLevelMapWorkbench();
	statusBar()->showMessage(tr("Placed %1 at %2 %3 %4. Undo removes it; save the map before building.")
								 .arg(what)
								 .arg(origin[0], 0, 'g', 8)
								 .arg(origin[1], 0, 'g', 8)
								 .arg(origin[2], 0, 'g', 8));
}

void ApplicationShell::placeFromLevelMapPaletteAtCameraPoint(const QString &payload, const QPointF &viewPoint)
{
	if (!m_levelMap3D || !m_levelMapViewport || !levelMap3DShowing() || !m_levelMap3D->acceptsSceneInput() || payload.isEmpty())
	{
		statusBar()->showMessage(tr("Show the camera and wait for its current frame before dropping into it."));
		return;
	}
	const bool quake = m_levelMapDocument.format == LevelMapFormat::QuakeMap || m_levelMapDocument.format == LevelMapFormat::Quake3Map;
	const bool doom = m_levelMapDocument.format == LevelMapFormat::DoomWad
		&& (m_levelMapDocument.doomFormat != LevelMapDoomFormat::Udmf || m_levelMapDocument.doomUdmf != nullptr);
	const double grid = m_levelMapViewport->snapToGrid() ? m_levelMapViewport->gridSize() : 0.0;
	const double clearance = m_levelCameraClearance ? m_levelCameraClearance->value() : 0.0;

	// Texture drop: paint the hit brush face, patch, or Doom surface directly.
	if (payload.startsWith(QStringLiteral("texture:")))
	{
		const QString texture = payload.mid(8).trimmed();
		if (texture.isEmpty())
		{
			return;
		}
		CameraSurfacePoint surface;
		int triangle = -1;
		if (!m_levelMap3D->surfacePointAt(viewPoint, &surface, &triangle) || triangle < 0 ||
			triangle >= m_levelPreviewMaterialTargets.size())
		{
			statusBar()->showMessage(m_levelMap3D->isRendering()
										 ? tr("Wait for the camera to finish rendering before dropping a texture.")
										 : tr("Drop a texture onto a brush face, patch, or Doom surface in the camera."));
			return;
		}
		const auto target = m_levelPreviewMaterialTargets.at(triangle);
		if (target.kind == LevelMaterialKind::None)
		{
			showLevelMaterialPaintMessage(tr("Placed model materials are edited in Models."));
			return;
		}
		QString error;
		if (!applyLevelMaterialPaint({target}, texture, &error))
		{
			showLevelMaterialPaintMessage(error);
			return;
		}
		rememberLevelMaterial(texture);
		if (m_levelMaterialTargetInput)
		{
			m_levelMaterialTargetInput->setText(levelMaterialTargetId(target));
		}
		showLevelMaterialPaintMessage(tr("Applied %1 to %2. Undo removes it.").arg(texture, levelMaterialTargetId(target)));
		return;
	}

	const auto resolveQuakeDropOrigin = [&](const ResizeBox &bounds, BoxResizePoint *originOut, bool *onSurfaceOut, QString *errorOut) -> bool
	{
		CameraSurfacePoint surface;
		int triangle = -1;
		if (m_levelMap3D->surfacePointAt(viewPoint, &surface, &triangle) && triangle >= 0 && triangle < m_levelMap3DOwners.size())
		{
			const auto owner = m_levelMap3DOwners.at(triangle);
			if (owner.kind == LevelMapSelectionKind::QuakeBrush || owner.kind == LevelMapSelectionKind::QuakePatch)
			{
				if (!cameraSurfacePlacement(surface, bounds, clearance, grid, originOut))
				{
					if (errorOut)
					{
						*errorOut = tr("The object bounds, clearance or grid would place it outside the editable map range.");
					}
					return false;
				}
				if (onSurfaceOut)
				{
					*onSurfaceOut = true;
				}
				return true;
			}
		}
		// Fallback over empty space (for example on an empty map): place along the
		// camera ray at a sensible working distance snapped to the active grid.
		const ModelPickRay ray = m_levelMap3D->viewRay(viewPoint);
		const double distance = 256.0;
		BoxResizePoint point{static_cast<double>(ray.origin.x) + static_cast<double>(ray.direction.x) * distance,
							 static_cast<double>(ray.origin.y) + static_cast<double>(ray.direction.y) * distance,
							 static_cast<double>(ray.origin.z) + static_cast<double>(ray.direction.z) * distance};
		if (grid > 0.0)
		{
			for (double &coord : point)
			{
				coord = snapLevelMapCoordinate(coord, grid);
			}
		}
		*originOut = point;
		if (onSurfaceOut)
		{
			*onSurfaceOut = false;
		}
		return true;
	};

	if (payload.startsWith(QStringLiteral("entity:")))
	{
		if (!quake)
		{
			statusBar()->showMessage(tr("Open a Quake-family map to place point entities."));
			return;
		}
		const QString className = payload.mid(7).trimmed();
		EntityClassDefinition definition;
		if (m_entityDefinitions.classForName(className, &definition) && definition.kind != EntityClassKind::Point)
		{
			statusBar()->showMessage(tr("Drop a point entity class, or drag a brush entity to create a new brush."));
			return;
		}
		BoxResizePoint origin;
		bool onSurface = false;
		QString error;
		if (!resolveQuakeDropOrigin(entityBoundsForClass(m_entityDefinitions, className), &origin, &onSurface, &error))
		{
			statusBar()->showMessage(error);
			return;
		}
		LevelPlacementRequest request;
		request.operation = LevelPlacementOperation::AddEntity;
		request.className = className;
		request.offset = {origin[0], origin[1], origin[2], true};
		if (!runLevelPlacementFromUi(request, &error))
		{
			statusBar()->showMessage(tr("Could not place %1: %2").arg(className, error));
			return;
		}
		m_lastAddedEntityClass = className;
		recordActivity(onSurface ? tr("Object dropped onto camera surface") : tr("Object dropped in camera"), className,
					   QStringLiteral("level-map"), OperationState::Completed, tr("Unsaved map edit"));
		refreshLevelMapWorkbench();
		statusBar()->showMessage(tr("Placed %1 at %2 %3 %4. Undo removes it.")
									 .arg(className)
									 .arg(origin[0], 0, 'g', 8)
									 .arg(origin[1], 0, 'g', 8)
									 .arg(origin[2], 0, 'g', 8));
		return;
	}

	if (payload.startsWith(QStringLiteral("thing:")))
	{
		if (!doom)
		{
			statusBar()->showMessage(tr("Open a Doom, Hexen or UDMF map to drop things."));
			return;
		}
		const bool udmf = m_levelMapDocument.doomFormat == LevelMapDoomFormat::Udmf;
		const double minNormalZ = udmf ? 0.25 : 0.999;
		CameraSurfacePoint surface;
		int triangle = -1;
		if (!m_levelMap3D->surfacePointAt(viewPoint, &surface, &triangle) || triangle < 0 || triangle >= m_levelMap3DOwners.size() ||
			triangle >= m_levelPreviewMaterialTargets.size() || m_levelMap3DOwners.at(triangle).kind != LevelMapSelectionKind::DoomSector ||
			surface.normal[2] < minNormalZ || m_levelPreviewMaterialTargets.at(triangle).kind != LevelMaterialKind::SectorFloor)
		{
			statusBar()->showMessage(tr("Drop onto a Doom, Hexen or UDMF sector floor to place a thing."));
			return;
		}
		const auto owner = m_levelMap3DOwners.at(triangle);
		bool validType = false;
		const int thingType = payload.mid(6).toInt(&validType);
		if (!validType || thingType <= 0)
		{
			statusBar()->showMessage(tr("Select a valid thing type before dropping."));
			return;
		}
		BoxResizePoint origin = surface.position;
		if (grid > 0.0)
		{
			origin[0] = snapLevelMapCoordinate(origin[0], grid);
			origin[1] = snapLevelMapCoordinate(origin[1], grid);
		}
		if (!udmf)
		{
			origin[0] = std::round(origin[0]);
			origin[1] = std::round(origin[1]);
		}
		QPointF snappedScreen;
		CameraSurfacePoint snappedSurface;
		int snappedTriangle = -1;
		if (!m_levelMap3D->projectToView({float(origin[0]), float(origin[1]), float(origin[2])}, &snappedScreen) ||
			!m_levelMap3D->surfacePointAt(snappedScreen, &snappedSurface, &snappedTriangle) || snappedTriangle < 0 ||
			snappedTriangle >= m_levelPreviewMaterialTargets.size() ||
			m_levelPreviewMaterialTargets[snappedTriangle].kind != LevelMaterialKind::SectorFloor ||
			snappedTriangle >= m_levelMap3DOwners.size() || m_levelMap3DOwners[snappedTriangle] != owner)
		{
			statusBar()->showMessage(
				tr("The snapped position leaves the visible floor. Reduce the grid or drop further inside the sector."));
			return;
		}
		LevelPlacementRequest request;
		request.operation = LevelPlacementOperation::AddThing;
		request.thingType = thingType;
		request.offset = {origin[0], origin[1], origin[2], true};
		QString error;
		if (!runLevelPlacementFromUi(request, &error))
		{
			statusBar()->showMessage(tr("Could not place thing %1: %2").arg(thingType).arg(error));
			return;
		}
		m_lastAddedThingType = thingType;
		recordActivity(tr("Thing dropped onto camera floor"), tr("Thing %1").arg(thingType), QStringLiteral("level-map"),
					   OperationState::Completed, tr("Unsaved map edit"));
		refreshLevelMapWorkbench();
		statusBar()->showMessage(tr("Placed thing %1 at %2 %3. Undo removes it.")
									 .arg(thingType)
									 .arg(origin[0], 0, 'g', 8)
									 .arg(origin[1], 0, 'g', 8));
		return;
	}

	if (payload.startsWith(QStringLiteral("brush-entity:")))
	{
		if (!quake)
		{
			statusBar()->showMessage(tr("Open a Quake-family map to place brush entities."));
			return;
		}
		const QString className = payload.mid(13).trimmed();
		const double step = std::max(1.0, levelMapGridUnits());
		const double half = std::max(16.0, step * 2.0);
		BoxResizePoint origin;
		bool onSurface = false;
		QString error;
		if (!resolveQuakeDropOrigin({{-half, -half, -half}, {half, half, half}}, &origin, &onSurface, &error))
		{
			statusBar()->showMessage(error);
			return;
		}
		const LevelMapVec3 mins{origin[0] - half, origin[1] - half, origin[2] - half, true};
		const LevelMapVec3 maxs{origin[0] + half, origin[1] + half, origin[2] + half, true};
		const qsizetype undoBefore = m_levelMapDocument.undoStack.size();
		int brushId = -1;
		if (!addLevelMapBoxBrush(&m_levelMapDocument, mins, maxs, levelBrushMaterial(), &brushId, &error))
		{
			statusBar()->showMessage(tr("Could not place %1: %2").arg(className, error));
			return;
		}
		setLevelMapSelection(&m_levelMapDocument, {{LevelMapSelectionKind::QuakeBrush, brushId}});
		int entityId = -1;
		if (!tieLevelMapSelectionToEntity(&m_levelMapDocument, className, {}, &entityId, &error))
		{
			QString ignored;
			if (undoLevelMapEdit(&m_levelMapDocument, &ignored) && !m_levelMapDocument.redoStack.isEmpty())
			{
				m_levelMapDocument.redoStack.removeLast();
			}
			refreshLevelMapWorkbench();
			statusBar()->showMessage(tr("Could not place %1: %2").arg(className, error));
			return;
		}
		const int undoAdded = static_cast<int>(m_levelMapDocument.undoStack.size() - undoBefore);
		if (undoAdded > 0)
		{
			collapseLevelMapUndoSteps(&m_levelMapDocument, undoAdded,
									  tr("Place %1").arg(className), tr("Remove the placed %1").arg(className));
		}
		m_lastTiedEntityClass = className;
		recordActivity(onSurface ? tr("Brush entity dropped onto camera surface") : tr("Brush entity dropped in camera"),
					   QStringLiteral("entity:%1 %2").arg(entityId).arg(className), QStringLiteral("level-map"),
					   OperationState::Completed, tr("Unsaved map edit"));
		refreshLevelMapWorkbench();
		statusBar()->showMessage(tr("Placed a %1 brush at %2 %3 %4; drag its handles to size it.")
									 .arg(className)
									 .arg(origin[0], 0, 'g', 8)
									 .arg(origin[1], 0, 'g', 8)
									 .arg(origin[2], 0, 'g', 8),
								 6000);
		return;
	}

	if (payload.startsWith(QStringLiteral("model:")))
	{
		if (!quake)
		{
			statusBar()->showMessage(tr("Open a Quake-family map to place models."));
			return;
		}
		const QString virtualPath = payload.mid(6).trimmed();
		LevelModelPlacementRequest checkReq;
		checkReq.virtualPath = virtualPath;
		checkReq.origin = {0, 0, 0, true};
		checkReq.definitions = &m_entityDefinitions;
		LevelModelPlacementResult checked;
		QString error;
		if (!checkLevelModelPlacement(m_levelMapDocument, checkReq, &checked, &error))
		{
			statusBar()->showMessage(tr("Could not place model: %1").arg(error));
			return;
		}
		BoxResizePoint origin;
		bool onSurface = false;
		if (!resolveQuakeDropOrigin(entityBoundsForClass(m_entityDefinitions, checked.entityClass), &origin, &onSurface, &error))
		{
			statusBar()->showMessage(error);
			return;
		}
		const QString normalizedPath = normalizePackageVirtualPath(virtualPath, false).normalizedPath;
		LevelPlacementRequest request;
		request.operation = LevelPlacementOperation::AddEntity;
		request.className = checked.entityClass;
		request.offset = {origin[0], origin[1], origin[2], true};
		request.properties.push_back({QStringLiteral("model"), normalizedPath, 0});
		if (!runLevelPlacementFromUi(request, &error))
		{
			statusBar()->showMessage(tr("Could not place model: %1").arg(error));
			return;
		}
		recordActivity(onSurface ? tr("Model dropped onto camera surface") : tr("Model dropped in camera"),
					   QStringLiteral("%1 (%2)").arg(normalizedPath, checked.entityClass), QStringLiteral("level-map"),
					   OperationState::Completed, tr("Unsaved map edit"));
		refreshLevelMapWorkbench();
		const QString done = tr("Placed %1 as %2 at %3 %4 %5. Undo removes it.")
								 .arg(QFileInfo(normalizedPath).fileName(), checked.entityClass)
								 .arg(origin[0], 0, 'g', 8)
								 .arg(origin[1], 0, 'g', 8)
								 .arg(origin[2], 0, 'g', 8);
		statusBar()->showMessage(checked.warnings.isEmpty() ? done : done + QLatin1Char(' ') + checked.warnings.join(QLatin1Char(' ')), 6000);
		return;
	}

	if (payload.startsWith(QStringLiteral("sound:")))
	{
		if (!quake)
		{
			statusBar()->showMessage(tr("Open a Quake-family map to place sounds."));
			return;
		}
		const QString soundPath = payload.mid(6).trimmed();
		const QString className = levelSoundEntityClass();
		const QString soundKey = levelMapIsIdTech4(m_levelMapDocument) ? QStringLiteral("s_shader") : QStringLiteral("noise");
		BoxResizePoint origin;
		bool onSurface = false;
		QString error;
		if (!resolveQuakeDropOrigin(entityBoundsForClass(m_entityDefinitions, className), &origin, &onSurface, &error))
		{
			statusBar()->showMessage(error);
			return;
		}
		LevelPlacementRequest request;
		request.operation = LevelPlacementOperation::AddEntity;
		request.className = className;
		request.offset = {origin[0], origin[1], origin[2], true};
		request.properties.push_back({soundKey, cameraSoundKeyValue(m_levelMapDocument, soundPath), 0});
		if (!runLevelPlacementFromUi(request, &error))
		{
			statusBar()->showMessage(tr("Could not place sound: %1").arg(error));
			return;
		}
		recordActivity(onSurface ? tr("Sound dropped onto camera surface") : tr("Sound dropped in camera"),
					   QStringLiteral("%1 (%2)").arg(soundPath, className), QStringLiteral("level-map"),
					   OperationState::Completed, tr("Unsaved map edit"));
		refreshLevelMapWorkbench();
		statusBar()->showMessage(tr("Placed %1 as %2 at %3 %4 %5. Undo removes it.")
									 .arg(QFileInfo(soundPath).fileName(), className)
									 .arg(origin[0], 0, 'g', 8)
									 .arg(origin[1], 0, 'g', 8)
									 .arg(origin[2], 0, 'g', 8),
								 6000);
		return;
	}

	if (payload.startsWith(QStringLiteral("prefab-file:")) || payload.startsWith(QStringLiteral("prefab-entry:")))
	{
		if (!quake)
		{
			statusBar()->showMessage(tr("Open a Quake-family map to place prefabs."));
			return;
		}
		const bool entry = payload.startsWith(QStringLiteral("prefab-entry:"));
		const QString path = payload.mid(entry ? 13 : 12);
		LevelPrefab prefab;
		QString error;
		if (entry)
		{
			auto archive = m_packageStaging.isLoaded() ? std::make_shared<PackageStagingArchive>(m_packageStaging) : m_packageArchive.snapshotReader();
			if (!archive && m_packageArchive.isOpen())
			{
				archive = std::make_shared<const PackageArchive>(m_packageArchive);
			}
			QByteArray bytes;
			if (!archive || !archive->readEntryBytes(path, &bytes, &error, levelPrefabByteLimit) || !parseLevelPrefab(bytes, &prefab, &error))
			{
				statusBar()->showMessage(
					tr("Could not read the prefab: %1").arg(error.isEmpty() ? tr("open the package that holds it") : error), 6000);
				return;
			}
		}
		else if (!readLevelPrefab(path, &prefab, &error))
		{
			statusBar()->showMessage(tr("Could not read the prefab: %1").arg(error), 6000);
			return;
		}
		BoxResizePoint origin;
		bool onSurface = false;
		if (!resolveQuakeDropOrigin(prefabRelativeBounds(prefab), &origin, &onSurface, &error))
		{
			statusBar()->showMessage(error);
			return;
		}
		LevelPrefabPlacement placement;
		placement.position = {origin[0], origin[1], origin[2], true};
		placement.textureLock = m_settings.levelTextureLock();
		LevelPrefabReport report;
		if (!insertLevelPrefab(&m_levelMapDocument, prefab, placement, &report, &error))
		{
			statusBar()->showMessage(tr("Could not place the prefab: %1").arg(error), 6000);
			return;
		}
		recordActivity(onSurface ? tr("Prefab dropped onto camera surface") : tr("Prefab dropped in camera"), prefab.name,
					   QStringLiteral("level-map"), OperationState::Completed, tr("Unsaved map edit"));
		refreshLevelMapWorkbench();
		QString message = tr("Placed %1 at %2, %3, %4. Undo removes it.")
							  .arg(prefab.name)
							  .arg(origin[0], 0, 'g', 8)
							  .arg(origin[1], 0, 'g', 8)
							  .arg(origin[2], 0, 'g', 8);
		if (!report.externalTargets.isEmpty())
		{
			message += QLatin1Char(' ') + tr("%n link(s) name objects outside the prefab.", nullptr, static_cast<int>(report.externalTargets.size()));
		}
		statusBar()->showMessage(message, 6000);
	}
}

} // namespace slopstudio
