#include "app/model_editor_tools.h"
#include "app/locale_number.h"

#include "app/model_editor_dialog.h"
#include "app/model_editor_frames.h"
#include "app/model_viewport.h"
#include "app/studio_theme.h"
#include "app/viewport_hud.h"
#include "app/viewport_mouse_grab.h"
#include "core/model_bvh.h"
#include "core/model_collision.h"
#include "core/model_edge_slide.h"
#include "core/model_geometric_topology.h"
#include "core/model_tags.h"
#include "core/model_transform_axes.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace slopstudio
{
namespace
{
struct Text
{
	Q_DECLARE_TR_FUNCTIONS(SlopStudioModelTools)
};
using V = ModelVec3;
bool isSpin(ModelModalOperator op) { return op == ModelModalOperator::Spin || op == ModelModalOperator::SpinDuplicate; }
bool isRip(ModelModalOperator op) { return op == ModelModalOperator::Rip || op == ModelModalOperator::RipFill; }
bool isFaceExtrude(ModelModalOperator op) { return op == ModelModalOperator::ExtrudeNormals || op == ModelModalOperator::ExtrudeIndividual; }
double dot(V a, V b)
{
	return double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
}
V add(V a, V b)
{
	return {a.x + b.x, a.y + b.y, a.z + b.z};
}
V sub(V a, V b)
{
	return {a.x - b.x, a.y - b.y, a.z - b.z};
}
V scale(V a, double s)
{
	return {float(a.x * s), float(a.y * s), float(a.z * s)};
}
V cross(V a, V b)
{
	return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double length(V a)
{
	return std::sqrt(dot(a, a));
}
V unit(V a)
{
	const double l = length(a);
	return l > 1e-12 ? scale(a, 1 / l) : V{0, 0, 0};
}
V axisVector(int axis)
{
	return axis == 0 ? V{1, 0, 0} : axis == 1 ? V{0, 1, 0} : V{0, 0, 1};
}
// Parameter along the line (point, direction) closest to the ray.
bool closestOnLine(const ModelPickRay &ray, V point, V direction, double *t)
{
	const V w = sub(point, ray.origin);
	const double a = dot(direction, direction), b = dot(direction, ray.direction), c = dot(ray.direction, ray.direction);
	const double d = dot(direction, w), e = dot(ray.direction, w);
	const double denominator = a * c - b * b;
	if (std::abs(denominator) < 1e-12 * std::max(1.0, a * c))
		return false;
	*t = (b * e - c * d) / denominator;
	return std::isfinite(*t);
}
bool planeHit(const ModelPickRay &ray, V point, V normal, V *hit)
{
	const double denominator = dot(ray.direction, normal);
	if (std::abs(denominator) < 1e-12)
		return false;
	const double t = dot(sub(point, ray.origin), normal) / denominator;
	*hit = add(ray.origin, scale(ray.direction, t));
	return std::isfinite(hit->x) && std::isfinite(hit->y) && std::isfinite(hit->z);
}
// Where the ray meets the triangle in front of its origin (Moller-Trumbore),
// as a distance along the ray; false when it misses.
bool triangleHit(V origin, V direction, const std::array<V, 3> &triangle, double *t)
{
	const V e1 = sub(triangle[1], triangle[0]), e2 = sub(triangle[2], triangle[0]);
	const V p = cross(direction, e2);
	const double det = dot(e1, p);
	if (std::abs(det) < 1e-12)
		return false;
	const V s = sub(origin, triangle[0]);
	const double u = dot(s, p) / det;
	const V q = cross(s, e1);
	const double v = dot(direction, q) / det;
	*t = dot(e2, q) / det;
	return !(u < 0 || v < 0 || u + v > 1 || *t < 0);
}
// The nearest triangle the ray meets in front of its origin.
bool nearestTriangleHit(V origin, V direction, const QVector<std::array<V, 3>> &triangles, V *hit)
{
	double nearest = INFINITY;
	for (const auto &triangle : triangles)
	{
		double t = 0;
		if (!triangleHit(origin, direction, triangle, &t) || t >= nearest)
			continue;
		nearest = t;
		*hit = add(origin, scale(direction, t));
	}
	return std::isfinite(nearest);
}
// The same answer through the tree over the triangles: it names the nearest
// face, and the hit is measured on that face as nearestTriangleHit measures
// it. A face the tree finds that the scan's own test turns away (a nearly
// degenerate one) leaves the answer to the scan.
bool nearestTriangleHit(V origin, V direction, const QVector<std::array<V, 3>> &triangles, const ModelBvh *tree, V *hit)
{
	if (!tree)
		return nearestTriangleHit(origin, direction, triangles, hit);
	const auto found = tree->nearest(origin, direction, -std::numeric_limits<double>::denorm_min(), INFINITY);
	if (!found.hit)
		return false;
	double t = 0;
	if (found.index < 0 || found.index >= triangles.size() || !triangleHit(origin, direction, triangles[found.index], &t))
		return nearestTriangleHit(origin, direction, triangles, hit);
	*hit = add(origin, scale(direction, t));
	return true;
}
// Signed angle, in degrees, that turns `from` onto `to` about `axis`, both
// measured in the plane across the axis.
bool angleAbout(V axis, V from, V to, double *degrees)
{
	axis = unit(axis);
	from = sub(from, scale(axis, dot(from, axis)));
	to = sub(to, scale(axis, dot(to, axis)));
	if (length(from) < 1e-6 || length(to) < 1e-6)
		return false;
	*degrees = std::atan2(dot(axis, cross(from, to)), dot(from, to)) * 180 / std::numbers::pi;
	return std::isfinite(*degrees);
}
double snapValue(double value, double step)
{
	return step > 0 ? std::round(value / step) * step : value;
}
// Custom-axes angles that turn the basis X axis onto `axis`.
V axisRotationFor(V axis)
{
	axis = unit(axis);
	const double pitch = -std::asin(std::clamp(double(axis.z), -1.0, 1.0)) * 180 / std::numbers::pi;
	const double yaw = std::atan2(axis.y, axis.x) * 180 / std::numbers::pi;
	return {0, float(pitch), float(yaw)};
}
const QColor axisColours[3]{QColor(226, 104, 104), QColor(126, 206, 132), QColor(122, 158, 240)};
QString modalDocumentChangedText()
{
	return Text::tr("The tool was cancelled because the model changed while it ran. Start it again to work on the current mesh.");
}
} // namespace

ModelModalOperator ModelEditorTools::modalOperator() const
{
	return m_modal ? m_modal->op : ModelModalOperator::None;
}

bool ModelEditorTools::modalPreviewValid() const
{
	return m_modal && m_modal->valid;
}

const ModelMesh *ModelEditorTools::modalPreview() const
{
	if (!m_modal || !m_modal->previewShown)
		return nullptr;
	// A move, rotate or scale of every pose shows only the displayed pose
	// while it runs (updateModalPreview); whoever asks for the preview gets
	// every pose, as the commit makes them.
	auto &m = *m_modal;
	if (m.valid && (m.edit.kind == ModelEditKind::Transform || m.edit.kind == ModelEditKind::WeightedTransform) && m.edit.frame < 0 &&
		m_editor->m_document.mesh().frames.size() > 1)
	{
		auto whole = m_editor->m_document.mesh();
		QString error;
		if (applyModelEdit(&whole, m.edit, nullptr, &error))
			m.preview = std::move(whole);
	}
	return &m.preview;
}

double ModelEditorTools::worldPerPixel(const ModelVec3 &at)
{
	QPointF screen;
	if (!m_viewport->projectToView(at, &screen))
		screen = QPointF(m_viewport->width() / 2.0, m_viewport->height() / 2.0);
	const V forward = m_viewport->viewForward();
	V a, b;
	if (!planeHit(m_viewport->viewRay(screen), at, forward, &a) || !planeHit(m_viewport->viewRay(screen + QPointF(1, 0)), at, forward, &b))
		return 1;
	return std::max(length(sub(b, a)), 1e-6);
}

void ModelEditorTools::startModalAtPointer(ModelModalOperator op)
{
	const QPointF local = m_viewport->mapFromGlobal(QCursor::pos());
	if (beginModal(op, pointerInViewport(), m_viewport->rect().contains(local.toPoint())) && m_modal && m_modalGrab &&
		op != ModelModalOperator::PolyBuild && op != ModelModalOperator::Knife)
		m_modalGrab->beginWidgetGrab();
}

bool ModelEditorTools::loopCutSeed(ModelEdge *edge, int *surface) const
{
	// The selection's edges (vertex pairs and face sides count too), less quad
	// diagonals, must come down to one geometric edge.
	const auto selection = selectionFor(ModelEditKind::LoopCut);
	const auto &mesh = m_editor->m_document.mesh();
	if (selection.edges.isEmpty() || selection.surface < 0 || selection.surface >= mesh.surfaces.size())
		return false;
	const auto &active = mesh.surfaces[selection.surface];
	ModelQuadTopology quads;
	if (!buildModelQuadTopology(active, std::clamp(m_editor->m_frame->currentIndex(), 0, std::max(0, int(active.frames.size()) - 1)),
								ModelMeshToolOptions{}.maxAngle, &quads))
		return false;
	QSet<ModelEdge> geometric;
	ModelEdge first{-1, -1};
	for (const auto candidate : selection.edges)
	{
		const auto key = quads.geometry.geometricEdge(candidate.first, candidate.second);
		if (quads.diagonals.contains(key))
			continue;
		if (geometric.isEmpty() || candidate < first)
			first = candidate;
		geometric.insert(key);
	}
	if (geometric.size() != 1)
		return false;
	*edge = first;
	*surface = selection.surface;
	return true;
}

bool ModelEditorTools::beginModal(ModelModalOperator op, const QPointF &pointer, bool pointerOverView)
{
	if (m_modal || m_editor->m_working || op == ModelModalOperator::None)
		return false;
	if (!m_editor->m_document.selection().joint.isEmpty() &&
		(op == ModelModalOperator::Move || op == ModelModalOperator::Rotate || op == ModelModalOperator::Scale))
	{
		m_editor->m_transformTool->setCurrentIndex(op == ModelModalOperator::Move ? 0 : op == ModelModalOperator::Rotate ? 1 : 2);
		m_editor->m_moveGizmo->setChecked(true);
		showBanner(Text::tr("Joint transform tool selected. Use its viewport handles, or enter exact values in Geometry. Escape cancels a handle drag."));
		return true;
	}
	const auto &mesh = m_editor->m_document.mesh();
	if (mesh.frames.isEmpty() || mesh.surfaces.isEmpty())
		return false;
	auto modal = std::make_unique<Modal>();
	modal->op = op;
	modal->start = modal->pointer = modal->lastActual = pointer;
	modal->selection = m_editor->m_document.selection();
	const auto &selection = modal->selection;
	const int frame = std::clamp(m_editor->m_frame->currentIndex(), 0, int(mesh.frames.size()) - 1);
	const bool components = !selection.faces.isEmpty() || !selection.vertices.isEmpty() || !selection.edges.isEmpty();
	const bool transform = op == ModelModalOperator::Move || op == ModelModalOperator::Rotate || op == ModelModalOperator::Scale;
	QString refusal;
	if (isRip(op) && !initialiseRip(*modal, &refusal))
	{
		showBanner(Text::tr("Rip refused"), refusal, LiveStatus::Problem);
		return false;
	}
	if (transform && !components && selection.tag.isEmpty() && selection.collision.isEmpty() && selection.surfaces.isEmpty())
		refusal = Text::tr("Select something to transform first.");
	if (transform && op == ModelModalOperator::Scale && !selection.tag.isEmpty())
		refusal = Text::tr("Attachment tags are rigid; they can be moved and rotated but not scaled.");
	if (op == ModelModalOperator::Extrude)
	{
		const auto faces = selectionFor(ModelEditKind::Extrude);
		if (!faces.faces.isEmpty())
			modal->selection = faces;
		else if (!selectionFor(ModelEditKind::ExtrudeEdges).edges.isEmpty())
		{
			modal->selection = selectionFor(ModelEditKind::ExtrudeEdges);
			modal->edges = true;
		}
		else
			refusal = Text::tr("Extrude needs selected faces or open border edges.");
	}
	if (isFaceExtrude(op))
	{
		modal->selection = selectionFor(ModelEditKind::Extrude);
		modal->selection.vertices.clear();
		modal->selection.edges.clear();
		if (modal->selection.faces.isEmpty())
			refusal = Text::tr("Extrude along normals and extrude individual faces need selected faces.");
	}
	if (op == ModelModalOperator::Inset || op == ModelModalOperator::Duplicate)
	{
		modal->selection = selectionFor(ModelEditKind::InsetFaces);
		if (modal->selection.faces.isEmpty())
			refusal = op == ModelModalOperator::Inset ? Text::tr("Inset needs selected faces.") : Text::tr("Duplicate needs selected faces.");
	}
	if (isSpin(op))
	{
		modal->cuts = 8;
		modal->selection = selectionFor(ModelEditKind::Extrude);
		if (modal->selection.faces.isEmpty() && op == ModelModalOperator::Spin)
			modal->selection = selectionFor(ModelEditKind::ExtrudeEdges);
		if (!modal->selection.faces.isEmpty())
		{
			modal->selection.vertices.clear(); modal->selection.edges.clear();
		}
		else if (modal->selection.edges.isEmpty() || op == ModelModalOperator::SpinDuplicate)
			refusal = Text::tr("Spin needs selected faces or open border edges; duplication needs faces.");
	}
	if (op == ModelModalOperator::ShrinkFatten && !components)
		refusal = Text::tr("Select the vertices, edges or faces to shrink or fatten.");
	if (op == ModelModalOperator::BevelVertices && !components)
		refusal = Text::tr("Select the vertices to bevel.");
	if (op == ModelModalOperator::BevelEdges)
	{
		modal->selection = selectionFor(ModelEditKind::BevelEdges);
		if (modal->selection.edges.isEmpty())
			refusal = Text::tr("Select edges between two faces to bevel.");
	}
	if (op == ModelModalOperator::Knife)
	{
		modal->selection = selectionFor(ModelEditKind::Knife);
		if (modal->selection.surface < 0 || modal->selection.surface >= mesh.surfaces.size())
			refusal = Text::tr("Choose a surface to cut.");
		else initialiseKnife(*modal);
	}
	if (op == ModelModalOperator::EdgeSlide)
	{
		modal->selection = selectionFor(ModelEditKind::SlideEdges);
		ModelEdgeSlidePlan plan;
		if (modal->selection.surface < 0 || modal->selection.surface >= mesh.surfaces.size())
			refusal = Text::tr("Choose a valid surface before sliding edges.");
		else
		{
			const auto &surface = mesh.surfaces[modal->selection.surface];
			if (frame < surface.frames.size() &&
				planModelEdgeSlide(surface, modal->selection.edges, frame, ModelMeshToolOptions{}.maxAngle, &plan, &refusal))
			{
				const auto &positions = surface.frames[frame].positions;
				double longest = 0;
				for (const auto &entry : plan.vertices)
				{
					QPointF origin;
					if (entry.vertex < 0 || entry.vertex >= positions.size() || !m_viewport->projectToView(positions[entry.vertex], &origin))
						continue;
					for (int side = 0; side < 2; ++side)
					{
						QPointF target;
						if (entry.rails[side] < 0 || entry.rails[side] >= positions.size() ||
							!m_viewport->projectToView(positions[entry.rails[side]], &target))
							continue;
						modal->guides.append(QLineF(origin, target));
						const QPointF direction = (target - origin) * (side == 0 ? 1 : -1);
						const double pixels = std::hypot(direction.x(), direction.y());
						if (pixels > longest && pixels > 4)
						{
							longest = pixels;
							modal->slideVector = direction / pixels;
							modal->slidePixels = std::max(32.0, pixels);
						}
					}
				}
			}
		}
	}
	if (!refusal.isEmpty())
	{
		showBanner(refusal, {}, LiveStatus::Problem);
		return false;
	}
	// A fresh preview needs the viewport; F9 can reopen the retained operation.
	m_lastPanel->hide();
	// Pivot: the editor's pivot choice, or the selection's centre.
	V pivot{};
	const int pivotMode = m_editor->m_pivotMode->currentIndex();
	if (!selection.tag.isEmpty())
	{
		if (const auto tag = findModelTag(mesh, selection.tag, frame))
			pivot = tag->origin;
	}
	else if (!selection.collision.isEmpty())
	{
		ModelCollisionBox pose;
		if (const auto box = findModelCollisionBox(mesh, selection.collision); box && sampleModelCollisionBox(*box, frame, frame, 0, &pose))
			pivot = pose.centre;
	}
	else if (pivotMode == 2)
		pivot = {float(m_editor->m_pivot[0]->value()), float(m_editor->m_pivot[1]->value()), float(m_editor->m_pivot[2]->value())};
	else if (pivotMode == 1 || pivotMode == int(ModelTransformPivot::IndividualOrigins) || !transform)
	{
		if (!selectionCentre(&pivot))
			pivot = m_cursor;
	}
	if (isSpin(op)) pivot = m_cursor;
	modal->pivot = pivot;
	if (!m_viewport->projectToView(pivot, &modal->pivotScreen))
		modal->pivotScreen = QPointF(m_viewport->width() / 2.0, m_viewport->height() / 2.0);
	modal->startDistance = std::max(QLineF(pointer, modal->pivotScreen).length(), op == ModelModalOperator::Inset ? 48.0 : 1.0);
	const QPointF offset = pointer - modal->pivotScreen;
	modal->lastAngle = std::atan2(-offset.y(), offset.x());
	if ((op == ModelModalOperator::Extrude && !modal->edges) || isFaceExtrude(op))
	{
		const auto &surface = mesh.surfaces[modal->selection.surface];
		V normal{};
		for (int face : modal->selection.faces)
		{
			const auto &t = surface.triangles[face];
			const auto &p = surface.frames[frame].positions;
			normal = add(normal, cross(sub(p[t.b], p[t.a]), sub(p[t.c], p[t.a])));
		}
		modal->normal = unit(normal);
		if (length(modal->normal) <= 0)
			modal->normal = {0, 0, 1};
	}
	const bool moveLike = op == ModelModalOperator::Move || isRip(op) || op == ModelModalOperator::Duplicate || (op == ModelModalOperator::Extrude && modal->edges);
	// Rotate and Scale snap their pivot, and face extrusion its depth, to the same targets.
	const bool snapTargets = moveLike || op == ModelModalOperator::Rotate || op == ModelModalOperator::Scale || op == ModelModalOperator::Extrude;
	if (snapTargets && components && frame >= 0)
	{
		const int surfaceIndex = modal->selection.surface;
		const auto &active = mesh.surfaces[surfaceIndex];
		QSet<int> moving = modal->selection.vertices;
		for (auto edge : std::as_const(modal->selection.edges))
			moving << edge.first << edge.second;
		for (int face : std::as_const(modal->selection.faces))
		{
			const auto &t = active.triangles[face];
			moving << t.a << t.b << t.c;
		}
		ModelGeometricTopology topology;
		if (buildModelGeometricTopology(active, &topology))
		{
			QSet<int> expanded;
			for (int v : std::as_const(moving))
			{
				for (int copy : topology.copies.value(topology.group(v)))
					expanded.insert(copy);
			}
			for (int v : std::as_const(expanded))
			{
				modal->selectedPoints.append(active.frames[frame].positions[v]);
				modal->snapVertices.append(v);
			}
			// What the selection snaps to: vertices, edge midpoints or faces that do not move.
			const int element = m_snapElement ? m_snapElement->currentIndex() : 1;
			for (int s = 0; s < mesh.surfaces.size(); ++s)
			{
				const auto &positions = mesh.surfaces[s].frames[frame].positions;
				const auto still = [&](int v) { return !(s == surfaceIndex && expanded.contains(v)); };
				const auto offer = [&](const ModelVec3 &point)
				{
					QPointF screen;
					if (m_viewport->projectToView(point, &screen))
					{
						modal->snapScreen.append(screen);
						modal->snapWorld.append(point);
					}
				};
				if (element == 2)
				{
					QSet<ModelEdge> edges;
					for (const auto &t : mesh.surfaces[s].triangles)
						for (const auto &[a, b] : {std::pair{t.a, t.b}, std::pair{t.b, t.c}, std::pair{t.c, t.a}})
							if (still(a) && still(b) && !edges.contains(modelEdge(a, b)))
							{
								edges.insert(modelEdge(a, b));
								offer({(positions[a].x + positions[b].x) / 2, (positions[a].y + positions[b].y) / 2, (positions[a].z + positions[b].z) / 2});
							}
					continue;
				}
				if (element == 5)
				{
					QSet<ModelEdge> edges;
					for (const auto &t : mesh.surfaces[s].triangles)
						for (const auto &[a, b] : {std::pair{t.a, t.b}, std::pair{t.b, t.c}, std::pair{t.c, t.a}})
							if (still(a) && still(b) && !edges.contains(modelEdge(a, b)))
							{
								edges.insert(modelEdge(a, b));
								modal->snapSegments.append({positions[a], positions[b]});
							}
					continue;
				}
				if (element == 3 || element == 4)
				{
					for (const auto &t : mesh.surfaces[s].triangles)
						if (still(t.a) && still(t.b) && still(t.c))
							modal->snapTriangles.append({positions[t.a], positions[t.b], positions[t.c]});
					continue;
				}
				for (int v = 0; v < positions.size(); ++v)
					if (still(v))
						offer(positions[v]);
			}
		}
	}
	if (op == ModelModalOperator::LoopCut)
	{
		// One selected edge seeds the cut, so the keyboard alone can run it;
		// otherwise the edge under a pointer that is over the view.
		if (loopCutSeed(&modal->seedEdge, &modal->seedSurface))
		{
			modal->hoverEdge = modal->seedEdge;
			modal->hoverSurface = modal->seedSurface;
			modal->hoverFromSelection = true;
		}
		else if (pointerOverView)
		{
			modal->hoverEdge = edgeNear(pointer, &modal->hoverSurface);
		}
	}
	if (!modal->snapTriangles.isEmpty())
	{
		QVector<ModelBvhTriangle> triangles;
		triangles.reserve(modal->snapTriangles.size());
		for (int i = 0; i < modal->snapTriangles.size(); ++i)
			triangles.append({modal->snapTriangles[i], -1, i});
		auto tree = std::make_shared<ModelBvh>();
		if (tree->build(std::move(triangles)))
			modal->snapBvh = std::move(tree);
	}
	modal->revision = m_editor->m_document.revisionFingerprint();
	m_modal = std::move(modal);
	m_viewport->setFocus(Qt::OtherFocusReason);
	updateModalPreview();
	// The operator's prompt and keys are announced once as it starts; the
	// readouts that follow the pointer and typed values are not.
	announceStatus(m_editor->m_status, modalText(), LiveStatus::Result);
	return true;
}

QString ModelEditorTools::modalText() const
{
	if (!m_modal)
		return {};
	const auto &m = *m_modal;
	if (m.op == ModelModalOperator::Knife)
	{
		const auto status = Text::tr("Knife · %n segment(s) · %1", nullptr, m.edit.tool.knife.segments.size())
			.arg(m.knife.through ? Text::tr("Cut through") : Text::tr("Visible faces"));
		return status + QLatin1Char('\n') + m.error + QLatin1Char('\n') +
			Text::tr("Click or Insert adds a point · arrows move the point · Enter applies the preview · Esc cancels · N or right-click starts a new path · Backspace undoes a point · C toggles cut through · S toggles selected faces · A constrains angles; type degrees · Shift snaps midpoints · Ctrl ignores snapping");
	}
	QString name;
	switch (m.op)
	{
	case ModelModalOperator::Move:
		name = Text::tr("Move");
		break;
	case ModelModalOperator::Rotate:
		name = Text::tr("Rotate");
		break;
	case ModelModalOperator::Scale:
		name = Text::tr("Scale");
		break;
	case ModelModalOperator::Extrude:
		name = m.edges ? Text::tr("Extrude Edges") : Text::tr("Extrude Faces");
		break;
	case ModelModalOperator::Inset:
		name = m.individual ? Text::tr("Inset Individual Faces") : Text::tr("Inset Faces");
		break;
	case ModelModalOperator::ShrinkFatten:
		name = Text::tr("Shrink/Fatten");
		break;
	case ModelModalOperator::Duplicate:
		name = Text::tr("Duplicate");
		break;
	case ModelModalOperator::LoopCut:
		name = Text::tr("Loop Cut");
		break;
	case ModelModalOperator::BevelVertices:
		name = Text::tr("Bevel Vertices");
		break;
	case ModelModalOperator::BevelEdges:
		name = Text::tr("Bevel Edges");
		break;
	case ModelModalOperator::Knife:
		name = Text::tr("Knife");
		break;
	case ModelModalOperator::Spin:
		name = Text::tr("Spin");
		break;
	case ModelModalOperator::SpinDuplicate:
		name = Text::tr("Spin Duplicates");
		break;
	case ModelModalOperator::Rip:
	case ModelModalOperator::RipFill:
		name = m.ripFill ? Text::tr("Rip and Fill") : Text::tr("Rip");
		break;
	case ModelModalOperator::EdgeSlide:
		name = Text::tr("Edge Slide");
		break;
	case ModelModalOperator::ExtrudeNormals:
		name = Text::tr("Extrude Along Normals");
		break;
	case ModelModalOperator::ExtrudeIndividual:
		name = Text::tr("Extrude Individual Faces");
		break;
	case ModelModalOperator::PolyBuild:
		name = Text::tr("Poly Build");
		break;
	case ModelModalOperator::None:
		break;
	}
	QString value;
	const auto &e = m.edit;
	switch (m.op)
	{
	case ModelModalOperator::Move:
	case ModelModalOperator::Duplicate:
	case ModelModalOperator::Extrude:
	case ModelModalOperator::Rip:
	case ModelModalOperator::RipFill:
		value = Text::tr("D: %1").arg(localeNumberList({e.translation.x, e.translation.y, e.translation.z}, 3, 'f'));
		break;
	case ModelModalOperator::Rotate:
		value = Text::tr("%1°").arg(localeNumber(e.rotation.x + e.rotation.y + e.rotation.z, 2, 'f'));
		break;
	case ModelModalOperator::Spin:
	case ModelModalOperator::SpinDuplicate:
		value = Text::tr("%1° · steps %2").arg(localeNumber(e.tool.spinAngle, 2, 'f')).arg(e.tool.spinSteps);
		break;
	case ModelModalOperator::Scale:
		value = Text::tr("Scale %1").arg(localeNumberList({e.scale.x, e.scale.y, e.scale.z}, 3, 'f'));
		break;
	case ModelModalOperator::Inset:
		value = Text::tr("Thickness %1").arg(localeNumber(e.tool.insetThickness, 3, 'f'));
		break;
	case ModelModalOperator::ShrinkFatten:
	case ModelModalOperator::ExtrudeNormals:
	case ModelModalOperator::ExtrudeIndividual:
		value = Text::tr("Distance %1").arg(localeNumber(e.tool.offset, 3, 'f'));
		break;
	case ModelModalOperator::BevelVertices:
		value = Text::tr("Width %1").arg(localeNumber(e.tool.bevelWidth, 3, 'f'));
		break;
	case ModelModalOperator::BevelEdges:
		value = Text::tr("Width %1 · segments %2").arg(localeNumber(e.tool.bevelWidth, 3, 'f')).arg(e.tool.bevelSegments);
		break;
	case ModelModalOperator::EdgeSlide:
		value = Text::tr("Rail fraction %1").arg(localeNumber(e.tool.slide, 4, 'f'));
		break;
	case ModelModalOperator::LoopCut:
		value = m.hoverEdge.first >= 0 ? Text::tr("%n cut(s)", nullptr, m.cuts)
									   : Text::tr("Select one edge between quads, or point at one");
		break;
	case ModelModalOperator::PolyBuild:
	{
		const int placed = int(m.buildCorners.size());
		value = Text::tr("%n corner(s) placed", nullptr, placed);
		break;
	}
	case ModelModalOperator::Knife:
	case ModelModalOperator::None:
		break;
	}
	QString constraint;
	if (m.axis >= 0)
	{
		const QString axis = QStringLiteral("XYZ").mid(m.axis, 1);
		constraint = m.plane ? (m.local ? Text::tr("plane without local %1").arg(axis) : Text::tr("plane without %1").arg(axis))
							 : (m.local ? Text::tr("along local %1").arg(axis) : Text::tr("along %1").arg(axis));
	}
	QStringList parts{name, value};
	if (!constraint.isEmpty())
		parts << constraint;
	if (!m.typed.isEmpty())
		parts << Text::tr("typed %1").arg(QString(m.typed).replace(QLatin1Char('.'), QLocale().decimalPoint()));
	if (m.snapped && m_snapElement && m_snapElement->currentIndex() == 2)
		parts << Text::tr("snapped to an edge midpoint");
	else if (m.snapped && m_snapElement && m_snapElement->currentIndex() == 3)
		parts << Text::tr("snapped to a face");
	else if (m.snapped && m_snapElement && m_snapElement->currentIndex() == 4)
		parts << Text::tr("projected onto faces");
	else if (m.snapped && m_snapElement && m_snapElement->currentIndex() == 5)
		parts << Text::tr("snapped to an edge");
	else if (m.snapped)
		parts << Text::tr("snapped to a vertex");
	if (isRip(m.op))
		parts << (m.ripOpposite ? Text::tr("opposite side of face %1") : Text::tr("side of face %1")).arg(m.ripFace);
	if (m.op == ModelModalOperator::LoopCut && m.hoverEdge.first >= 0)
		parts << (m.hoverFromSelection ? Text::tr("across the selected edge %1:%2") : Text::tr("across edge %1:%2"))
					 .arg(m.hoverEdge.first)
					 .arg(m.hoverEdge.second);
	if (m.edit.kind == ModelEditKind::WeightedTransform)
		parts << Text::tr("proportional %1").arg(localeNumber(m_radius->value()));
	if (m.edit.kind == ModelEditKind::TransformFrameRange)
	{
		const auto weights = m_editor->m_animationPanel ? m_editor->m_animationPanel->rangeScopeWeights() : QVector<double>{};
		const int shown = m_editor->m_frame->currentIndex();
		parts << Text::tr("frames %1 to %2, %3% on this frame")
					 .arg(m.edit.poseRange.first)
					 .arg(m.edit.poseRange.last)
					 .arg(localeNumber(weights.value(shown, 0) * 100, 0, 'f'));
	}
	auto status = parts.join(QStringLiteral("  ·  "));
	if (!m.valid && !m.error.isEmpty())
		status += QStringLiteral("\n") + m.error;
	// Adjust Last Operation by the profile's key, or by the View menu where the
	// profile gives it none (3ds Max, MilkShape 3D).
	const QString adjust = commandKeys(QStringLiteral("meshAdjustLast"));
	const QString hints = isRip(m.op)
		? Text::tr("X/Y/Z constrain (Shift: plane) · type distance · B swaps side · F toggles fill · Ctrl snaps · Shift is precise · Enter confirms · Esc cancels")
		: isSpin(m.op)
		? Text::tr("Type degrees · X/Y/Z choose an axis · wheel or Page Up/Down sets steps · Ctrl snaps · Enter confirms · Esc cancels") + QStringLiteral(" · ") +
			  (adjust.isEmpty() ? Text::tr("View > Adjust Last Operation then sets the centre and axis") : Text::tr("%1 adjusts the centre and axis").arg(adjust))
		: m.op == ModelModalOperator::LoopCut
							  ? Text::tr("Wheel, +/-, Page Up/Down or a typed number sets the cuts · moving the pointer picks another edge · Enter or click confirms · Esc cancels")
							  : m.op == ModelModalOperator::BevelEdges
							  ? Text::tr("Type width · wheel or Page Up/Down sets segments · Ctrl snaps · Shift is precise · Enter confirms · Esc cancels") + QStringLiteral(" · ") +
									(adjust.isEmpty() ? Text::tr("View > Adjust Last Operation then sets the roundness") : Text::tr("%1 adjusts roundness").arg(adjust))
							  : m.op == ModelModalOperator::EdgeSlide
							  ? Text::tr("Follow the rails or type a signed fraction · Ctrl snaps to tenths · Shift is precise · Enter confirms · Esc cancels")
							  : m.op == ModelModalOperator::PolyBuild
							  ? Text::tr("Click to place corners; a vertex within reach is reused · every third corner makes a face · Ctrl+click extrudes the selected border edges to the pointer · arrows move the pointer and Insert places a corner · N starts a new face · Backspace removes a corner · Enter or Esc ends")
							  : isFaceExtrude(m.op)
							  ? Text::tr("Move along the normal or type a distance · Ctrl snaps · Shift is precise · Enter or click confirms · Esc cancels") + QStringLiteral(" · ") +
									(adjust.isEmpty() ? Text::tr("View > Adjust Last Operation then sets the mode and wall UVs") : Text::tr("%1 adjusts the mode and wall UVs").arg(adjust))
							  : Text::tr("X/Y/Z constrain (Shift: plane) · type a value · Ctrl snaps · Shift is precise · Enter or click confirms · Esc cancels");
	return status + QStringLiteral("\n") + hints;
}

void ModelEditorTools::moveModal(const QPointF &pointer, Qt::KeyboardModifiers modifiers)
{
	if (!m_modal || m_editor->m_working)
		return;
	if (m_modal->op == ModelModalOperator::Knife)
	{
		moveKnife(pointer, modifiers);
		return;
	}
	auto &m = *m_modal;
	// Shift slows the pointer to a tenth, from wherever it was pressed.
	const QPointF delta = pointer - m.lastActual;
	m.lastActual = pointer;
	m.pointer += held(modifiers, m_controls.transform.precisionModifiers) ? delta * 0.1 : delta;
	m.modifiers = modifiers;
	if (m.op == ModelModalOperator::Rotate || isSpin(m.op))
	{
		const QPointF offset = m.pointer - m.pivotScreen;
		if (QLineF(m.pointer, m.pivotScreen).length() > 2)
		{
			const double current = std::atan2(-offset.y(), offset.x());
			m.angle += std::remainder(current - m.lastAngle, 2 * std::numbers::pi);
			m.lastAngle = current;
		}
	}
	// Only a pointer that moves picks the edge, so a selected edge stays the
	// seed while modifier keys are pressed and released. Away from every
	// edge the cut goes back to the selected one.
	if (m.op == ModelModalOperator::LoopCut && !delta.isNull())
	{
		int surface = -1;
		auto edge = edgeNear(pointer, &surface);
		m.hoverFromSelection = edge.first < 0 && m.seedEdge.first >= 0;
		if (m.hoverFromSelection)
		{
			edge = m.seedEdge;
			surface = m.seedSurface;
		}
		m.hoverEdge = edge;
		m.hoverSurface = surface;
	}
	if (!m.pending)
	{
		m.pending = true;
		QTimer::singleShot(0, this,
						   [this]()
						   {
							   if (m_modal && m_modal->pending)
							   {
								   m_modal->pending = false;
								   updateModalPreview();
							   }
						   });
	}
}

void ModelEditorTools::constrainModal(int axis, bool plane)
{
	if (!m_modal || m_editor->m_working || m_modal->op == ModelModalOperator::Knife || m_modal->op == ModelModalOperator::EdgeSlide || m_modal->op == ModelModalOperator::BevelEdges || isFaceExtrude(m_modal->op) || axis < 0 || axis > 2)
		return;
	auto &m = *m_modal;
	if (isSpin(m.op)) plane = false;
	if (m.axis == axis && m.plane == plane)
	{
		// Second press: the selection's own axes; third: free again.
		if (!m.local)
			m.local = true;
		else
			m.axis = -1;
	}
	else
	{
		m.axis = axis;
		m.plane = plane;
		m.local = false;
	}
	if (m.local)
	{
		ModelEdit probe;
		probe.kind = ModelEditKind::Transform;
		probe.selection = m.selection;
		// The second press uses the selection's own axes, or its normal axes
		// when the editor's transform axes are Normal.
		probe.transformSpace = m_editor->m_transformSpace->currentIndex() == int(ModelTransformSpace::Normal) ? ModelTransformSpace::Normal
																										  : ModelTransformSpace::Selection;
		probe.axesFrame = std::max(0, m_editor->m_frame->currentIndex());
		QString error;
		if (!resolveModelTransformAxes(m_editor->m_document.mesh(), probe, &m.basis, &error))
		{
			m.local = false;
			m.axis = -1;
			showBanner(error, {}, LiveStatus::Problem);
		}
	}
	updateModalPreview();
}

void ModelEditorTools::typeModal(const QString &text)
{
	if (!m_modal || m_editor->m_working)
		return;
	auto &m = *m_modal;
	if (m.op == ModelModalOperator::Knife && !m.knifeAngle) return;
	if (m.op == ModelModalOperator::LoopCut)
	{
		if (text == QStringLiteral("\b"))
			m.typed.chop(1);
		else
		{
			for (QChar c : text)
			{
				if (c.isDigit())
					m.typed += c;
			}
		}
		if (m.typed.size() > 4)
			m.typed = m.typed.right(4);
		bool ok = false;
		const int cuts = m.typed.toInt(&ok);
		if (ok && cuts > 0)
			m.cuts = std::clamp(cuts, 1, 64);
		updateModalPreview();
		return;
	}
	if (text == QStringLiteral("\b"))
		m.typed.chop(1);
	else if (text == QStringLiteral("-"))
		m.typed = m.typed.startsWith(QLatin1Char('-')) ? m.typed.mid(1) : QStringLiteral("-") + m.typed;
	else if (text == QStringLiteral(",") || text == QStringLiteral("."))
	{
		if (!m.typed.contains(QLatin1Char('.')))
			m.typed += QLatin1Char('.');
	}
	else
	{
		for (QChar c : text)
		{
			if (c.isDigit())
				m.typed += c;
		}
	}
	if (m.typed == QStringLiteral("-"))
		m.typed = QStringLiteral("-");
	if (m.op == ModelModalOperator::Knife)
	{
		bool ok = false;
		const double angle = m.typed.toDouble(&ok);
		if (ok && angle >= 1 && angle <= 180) m.knifeAngleStep = angle;
		moveKnife(m.lastActual, m.modifiers);
		return;
	}
	updateModalPreview();
}

void ModelEditorTools::adjustModal(int steps)
{
	if (!m_modal || m_editor->m_working || steps == 0)
		return;
	if (m_modal->op == ModelModalOperator::Knife)
	{
		if (m_modal->knifeAngle) setKnifeAngleSnap(true, std::clamp(m_modal->knifeAngleStep + steps * 5, 1.0, 180.0));
		return;
	}
	if (m_modal->op == ModelModalOperator::LoopCut)
		m_modal->cuts = std::clamp(m_modal->cuts + steps, 1, 64);
	else if (m_modal->op == ModelModalOperator::BevelEdges)
		m_modal->cuts = std::clamp(m_modal->cuts + steps, 1, 32);
	else if (isSpin(m_modal->op))
		m_modal->cuts = std::clamp(m_modal->cuts + steps, 1, 256);
	else if (m_proportional->isChecked())
		m_radius->setValue(std::max(0.01, m_radius->value() * std::pow(1.1, steps)));
	updateModalPreview();
}

void ModelEditorTools::updateModalPreview()
{
	if (!m_modal || m_editor->m_working)
		return;
	if (m_modal->op == ModelModalOperator::Knife)
	{
		updateKnifePreview();
		return;
	}
	if (!m_modal->ownEdit && m_modal->revision != m_editor->m_document.revisionFingerprint())
	{
		cancelModalForDocumentChange();
		return;
	}
	auto &m = *m_modal;
	const auto &mesh = m_editor->m_document.mesh();
	if (mesh.frames.isEmpty())
		return;
	const int frame = std::clamp(m_editor->m_frame->currentIndex(), 0, int(mesh.frames.size()) - 1);
	const bool snapping = m_editor->m_snapTranslation->isChecked() != held(m.modifiers, m_controls.transform.snapModifiers);
	bool typedOk = false;
	const double typed = m.typed.toDouble(&typedOk);
	const bool hasTyped = typedOk && !m.typed.isEmpty() && m.typed != QStringLiteral("-");
	const auto ray = m_viewport->viewRay(m.pointer), startRay = m_viewport->viewRay(m.start);
	const V forward = m_viewport->viewForward();
	const auto axisDirection = [&](int axis) { return m.local ? m.basis.axes[axis] : axisVector(axis); };
	// The pointer's translation from its start, under the current constraint.
	const auto translation = [&](V freeNormal, bool *ok)
	{
		*ok = true;
		if (hasTyped)
		{
			if (m.axis >= 0)
			{
				const int axis = m.plane ? (m.axis + 1) % 3 : m.axis;
				return scale(axisDirection(axis), typed);
			}
			V a, b;
			if (planeHit(startRay, m.pivot, freeNormal, &a) && planeHit(ray, m.pivot, freeNormal, &b))
			{
				const V dragged = sub(b, a);
				const double dist = length(dragged);
				if (dist > 1e-6)
					return scale(dragged, typed / dist);
			}
			return scale(axisDirection(0), typed);
		}
		if (m.axis >= 0 && !m.plane)
		{
			double t0 = 0, t1 = 0;
			const V direction = axisDirection(m.axis);
			if (!closestOnLine(startRay, m.pivot, direction, &t0) || !closestOnLine(ray, m.pivot, direction, &t1))
			{
				*ok = false;
				return V{};
			}
			return scale(direction, t1 - t0);
		}
		const V normal = m.axis >= 0 ? axisDirection(m.axis) : freeNormal;
		V a, b;
		if (!planeHit(startRay, m.pivot, normal, &a) || !planeHit(ray, m.pivot, normal, &b))
		{
			*ok = false;
			return V{};
		}
		return sub(b, a);
	};
	// Snapping: the target under the pointer is a still vertex, edge midpoint,
	// the nearest point of a still edge, or the nearest still face.
	m.snapped = false;
	const int element = m_snapElement ? m_snapElement->currentIndex() : 0;
	const auto findTarget = [&](V *target, QPointF *screen)
	{
		if (!snapping || element == 0 || hasTyped || m.selectedPoints.isEmpty())
			return false;
		if (element == 3 || element == 4 || element == 5)
		{
			const auto ray = m_viewport->viewRay(m.lastActual);
			if (element == 5)
			{
				double bestDistance = 24;
				bool found = false;
				for (const auto &segment : std::as_const(m.snapSegments))
				{
					QPointF a, b;
					if (!m_viewport->projectToView(segment[0], &a) || !m_viewport->projectToView(segment[1], &b))
						continue;
					const QPointF ab = b - a;
					const double span = QPointF::dotProduct(ab, ab);
					const double f = span > 1e-9 ? std::clamp(QPointF::dotProduct(m.lastActual - a, ab) / span, 0.0, 1.0) : 0.0;
					const double d = QLineF(a + ab * f, m.lastActual).length();
					if (d >= bestDistance)
						continue;
					// The point of the edge nearest the view ray through the pointer.
					const V direction = sub(segment[1], segment[0]);
					double t = 0;
					if (!closestOnLine(ray, segment[0], direction, &t))
						t = f;
					*target = add(segment[0], scale(direction, std::clamp(t, 0.0, 1.0)));
					bestDistance = d;
					found = true;
				}
				if (!found)
					return false;
			}
			else if (!nearestTriangleHit(ray.origin, ray.direction, m.snapTriangles, m.snapBvh.get(), target))
				return false;
			if (!m_viewport->projectToView(*target, screen))
				*screen = m.lastActual;
			return true;
		}
		int best = -1;
		double bestDistance = 24;
		for (int i = 0; i < m.snapScreen.size(); ++i)
		{
			const double d = QLineF(m.snapScreen[i], m.lastActual).length();
			if (d < bestDistance)
			{
				bestDistance = d;
				best = i;
			}
		}
		if (best < 0)
			return false;
		*target = m.snapWorld[best];
		*screen = m.snapScreen[best];
		return true;
	};
	// The moving point nearest a target.
	const auto nearestSource = [&](V target)
	{
		V base = m.selectedPoints.first();
		double closest = INFINITY;
		for (const auto &p : std::as_const(m.selectedPoints))
		{
			const double d = length(sub(p, target));
			if (d < closest)
			{
				closest = d;
				base = p;
			}
		}
		return base;
	};
	// Moves: the moving point nearest the target lands on it, within any axis
	// or plane constraint.
	const auto snapToVertex = [&](V *delta)
	{
		V target{};
		QPointF screen;
		if (element == 4 || !findTarget(&target, &screen))
			return false;
		V move = sub(target, nearestSource(target));
		if (m.axis >= 0)
		{
			const V direction = unit(axisDirection(m.axis));
			move = m.plane ? sub(move, scale(direction, dot(move, direction))) : scale(direction, dot(move, direction));
		}
		*delta = move;
		m.snapped = true;
		m.snapPoint = screen;
		return true;
	};
	ModelEdit edit;
	m.editReady = false;
	m.error.clear();
	const double wpp = worldPerPixel(m.pivot);
	const double grid = m_editor->m_translationGrid->value();
	const bool components = !m.selection.faces.isEmpty() || !m.selection.vertices.isEmpty() || !m.selection.edges.isEmpty();
	// Auto Merge welds through the proportional transform, in every pose only.
	const bool autoMerge = m_autoMerge && m_editor->m_frameScope->currentIndex() == 0;
	const bool weighted = components && (m_proportional->isChecked() || m_mirror[0]->isChecked() || m_mirror[1]->isChecked() || m_mirror[2]->isChecked() || autoMerge);
	switch (m.op)
	{
	case ModelModalOperator::Move:
	case ModelModalOperator::Rotate:
	case ModelModalOperator::Scale:
	{
		const auto kind = !m.selection.collision.isEmpty() ? ModelEditKind::TransformCollisionBox
						  : !m.selection.tag.isEmpty()	   ? ModelEditKind::TransformTag
						  : weighted					   ? ModelEditKind::WeightedTransform
														   : ModelEditKind::Transform;
		edit = toolEdit(kind == ModelEditKind::WeightedTransform ? ModelEditKind::WeightedTransform : ModelEditKind::Transform);
		edit.kind = kind;
		edit.selection = m.selection;
		edit.transformSpace = ModelTransformSpace::World;
		edit.axisRotation = {};
		edit.axesFrame = -1;
		edit.pivotMode = ModelTransformPivot::Custom;
		edit.pivot = m.pivot;
		// Individual Origins: every connected piece about its own centre.
		if (m_editor->m_pivotMode->currentIndex() == int(ModelTransformPivot::IndividualOrigins) && m.selection.tag.isEmpty() &&
			m.selection.collision.isEmpty())
			edit.pivotMode = ModelTransformPivot::IndividualOrigins;
		if (kind == ModelEditKind::TransformCollisionBox)
		{
			const auto box = findModelCollisionBox(mesh, edit.selection.collision);
			edit.frame = box && box->framePoses.isEmpty() ? -1 : edit.frame;
		}
		if (kind == ModelEditKind::WeightedTransform)
		{
			edit.tool = {};
			edit.tool.referenceFrame = frame;
			if (m_proportional->isChecked())
			{
				edit.tool.proportionalRadius = m_radius->value();
				edit.tool.falloff = ModelFalloff(m_falloff->currentIndex());
				edit.tool.connectedOnly = m_connected->isChecked();
			}
			edit.tool.mirrorAxes = (m_mirror[0]->isChecked() ? 1 : 0) | (m_mirror[1]->isChecked() ? 2 : 0) | (m_mirror[2]->isChecked() ? 4 : 0);
			if (autoMerge)
				edit.tool.topology.autoMergeDistance = std::max(0.000001, m_editor->m_weldDistance->value());
		}
		if (m.local && m.axis >= 0)
		{
			edit.transformSpace = m_editor->m_transformSpace->currentIndex() == int(ModelTransformSpace::Normal) ? ModelTransformSpace::Normal
																											 : ModelTransformSpace::Selection;
			edit.axesFrame = frame;
		}
		if (m.op == ModelModalOperator::Move)
		{
			bool ok = false;
			V delta = translation(forward, &ok);
			if (!ok)
				break;
			const bool vertexSnap = snapToVertex(&delta);
			if (element == 4 && snapping && !hasTyped && kind == ModelEditKind::Transform && !m.snapVertices.isEmpty())
			{
				// Face Project: every moving vertex lands on the still face
				// behind it in the view, or keeps the move where none is.
				auto place = toolEdit(ModelEditKind::SetVertexPositions);
				place.selection = m.selection;
				int projected = 0;
				for (int i = 0; i < m.snapVertices.size(); ++i)
				{
					V p = add(m.selectedPoints[i], delta);
					QPointF screen;
					V hit{};
					if (m_viewport->projectToView(p, &screen))
					{
						const auto ray = m_viewport->viewRay(screen);
						if (nearestTriangleHit(ray.origin, ray.direction, m.snapTriangles, m.snapBvh.get(), &hit))
						{
							p = hit;
							++projected;
						}
					}
					place.tool.topology.vertices.append(m.snapVertices[i]);
					place.tool.topology.positions.append({p.x, p.y, p.z});
				}
				m.snapped = projected > 0;
				m.snapPoint = m.lastActual;
				edit = place;
				m.editReady = true;
				break;
			}
			if (edit.transformSpace == ModelTransformSpace::Selection || edit.transformSpace == ModelTransformSpace::Normal)
				delta = modelBasisFromWorld(delta, m.basis);
			edit.translation = delta;
			if (snapping && !vertexSnap)
				edit.translationGrid = grid;
			m.editReady = length(delta) > 1e-9;
		}
		else if (m.op == ModelModalOperator::Rotate)
		{
			double degrees = hasTyped ? typed : m.angle * 180 / std::numbers::pi;
			// Rotating in the plane perpendicular to an axis (Shift+X/Y/Z) turns about that axis.
			V axis = m.axis >= 0 ? axisDirection(m.axis) : scale(forward, -1);
			if (!hasTyped && dot(axis, forward) > 0)
				degrees = -degrees;
			V target{};
			QPointF screen;
			double turned = 0;
			// Snapping to a target turns the moving point nearest it onto the
			// target's direction from the pivot, about the rotation axis.
			if (!m.local && element != 4 && findTarget(&target, &screen) && angleAbout(axis, sub(nearestSource(target), m.pivot), sub(target, m.pivot), &turned))
			{
				degrees = turned;
				m.snapped = true;
				m.snapPoint = screen;
			}
			else if (snapping)
				degrees = snapValue(degrees, m_editor->m_rotationGrid->value());
			if (m.axis >= 0)
				(m.axis == 0 ? edit.rotation.x : m.axis == 1 ? edit.rotation.y : edit.rotation.z) = float(degrees);
			else
			{
				edit.transformSpace = ModelTransformSpace::Custom;
				edit.axesFrame = -1;
				edit.axisRotation = axisRotationFor(axis);
				edit.rotation = {float(degrees), 0, 0};
			}
			m.editReady = std::abs(degrees) > 1e-9;
		}
		else
		{
			double factor = hasTyped ? typed : QLineF(m.pointer, m.pivotScreen).length() / m.startDistance;
			V target{};
			QPointF screen;
			// Snapping to a target scales the moving point nearest it out to
			// the target's distance from the pivot, along the scaled axes.
			const auto measured = [&](V offset)
			{
				if (m.axis < 0)
					return length(offset);
				const V direction = axisDirection(m.axis);
				return m.plane ? length(sub(offset, scale(direction, dot(offset, direction)))) : std::abs(dot(offset, direction));
			};
			if (!m.local && element != 4 && findTarget(&target, &screen) && measured(sub(nearestSource(target), m.pivot)) > 1e-6)
			{
				factor = measured(sub(target, m.pivot)) / measured(sub(nearestSource(target), m.pivot));
				m.snapped = true;
				m.snapPoint = screen;
			}
			else if (snapping)
				factor = 1 + snapValue(factor - 1, m_editor->m_scaleGrid->value());
			factor = std::max(factor, 0.0001);
			V factors{float(factor), float(factor), float(factor)};
			if (m.axis >= 0)
			{
				for (int a = 0; a < 3; ++a)
				{
					if ((a == m.axis) == m.plane)
						(a == 0 ? factors.x : a == 1 ? factors.y : factors.z) = 1;
				}
			}
			edit.scale = factors;
			m.editReady = std::abs(factor - 1) > 1e-9;
		}
		break;
	}
	case ModelModalOperator::Spin:
	case ModelModalOperator::SpinDuplicate:
	{
		edit = toolEdit(ModelEditKind::Spin);
		edit.selection = m.selection;
		double degrees = hasTyped ? typed : std::clamp(m.angle * 180 / std::numbers::pi, -360.0, 360.0);
		const auto axis = m.axis >= 0 ? axisDirection(m.axis) : scale(forward, -1);
		if (!hasTyped && dot(axis, forward) > 0) degrees = -degrees;
		if (snapping) degrees = snapValue(degrees, m_editor->m_rotationGrid->value());
		edit.tool.point = {m.pivot.x, m.pivot.y, m.pivot.z};
		edit.tool.normal = {axis.x, axis.y, axis.z};
		edit.tool.spinAngle = degrees; edit.tool.spinSteps = m.cuts;
		edit.tool.spinDuplicate = m.op == ModelModalOperator::SpinDuplicate;
		m.editReady = std::abs(degrees) > 1e-9;
		break;
	}
	case ModelModalOperator::Extrude:
	case ModelModalOperator::Duplicate:
	case ModelModalOperator::Rip:
	case ModelModalOperator::RipFill:
	{
		const auto kind = isRip(m.op) ? ModelEditKind::Rip : m.op == ModelModalOperator::Duplicate ? ModelEditKind::DuplicateFaces
						  : m.edges							 ? ModelEditKind::ExtrudeEdges
															 : ModelEditKind::Extrude;
		edit = toolEdit(kind);
		edit.selection = m.selection;
		edit.transformSpace = ModelTransformSpace::World;
		edit.axisRotation = {};
		edit.axesFrame = -1;
		V delta{};
		if (m.op == ModelModalOperator::Extrude && !m.edges && m.axis < 0)
		{
			double distance = 0;
			V target{};
			QPointF screen;
			// Snapping to a target extrudes to the target's depth along the
			// normal, even when the view looks straight down the normal.
			if (element != 4 && findTarget(&target, &screen))
			{
				distance = dot(sub(target, nearestSource(target)), m.normal);
				m.snapped = true;
				m.snapPoint = screen;
			}
			else
			{
				if (hasTyped)
					distance = typed;
				else
				{
					double t0 = 0, t1 = 0;
					if (!closestOnLine(startRay, m.pivot, m.normal, &t0) || !closestOnLine(ray, m.pivot, m.normal, &t1))
						break;
					distance = t1 - t0;
				}
				if (snapping)
					distance = snapValue(distance, grid);
			}
			delta = scale(m.normal, distance);
		}
		else
		{
			bool ok = false;
			delta = translation(forward, &ok);
			if (!ok)
				break;
			if (!snapToVertex(&delta) && snapping)
				delta = {float(snapValue(delta.x, grid)), float(snapValue(delta.y, grid)), float(snapValue(delta.z, grid))};
		}
		edit.translation = delta;
		if (isRip(m.op))
		{
			edit.tool.ripFace = m.ripFace;
			edit.tool.ripOpposite = m.ripOpposite;
			edit.tool.ripFill = m.ripFill;
		}
		m.editReady = isRip(m.op) || length(delta) > 1e-6;
		break;
	}
	case ModelModalOperator::ExtrudeNormals:
	case ModelModalOperator::ExtrudeIndividual:
	{
		// The pointer's travel along the selection's averaged normal, or a typed distance.
		edit = toolEdit(ModelEditKind::ExtrudeFaces);
		edit.selection = m.selection;
		double distance = 0;
		if (hasTyped)
			distance = typed;
		else
		{
			double t0 = 0, t1 = 0;
			if (!closestOnLine(startRay, m.pivot, m.normal, &t0) || !closestOnLine(ray, m.pivot, m.normal, &t1))
				break;
			distance = t1 - t0;
		}
		if (snapping)
			distance = snapValue(distance, grid);
		edit.tool.offset = distance;
		edit.tool.extrudeMode = m.op == ModelModalOperator::ExtrudeNormals ? ModelExtrudeMode::AlongNormals : ModelExtrudeMode::Individual;
		edit.tool.extrudeTileSize = 64;
		m.editReady = std::abs(distance) > 1e-6;
		break;
	}
	case ModelModalOperator::Inset:
	{
		edit = toolEdit(ModelEditKind::InsetFaces);
		edit.selection = m.selection;
		double thickness = hasTyped ? typed : (m.startDistance - QLineF(m.pointer, m.pivotScreen).length()) * wpp;
		if (snapping)
			thickness = snapValue(thickness, grid);
		edit.tool.insetThickness = std::max(0.0, thickness);
		edit.tool.inset = m.individual ? ModelInsetMode::Individual : ModelInsetMode::Region;
		m.editReady = edit.tool.insetThickness > 1e-6;
		if (!m.editReady && !hasTyped)
			m.error = Text::tr("Move the pointer toward the selection's centre to inset.");
		break;
	}
	case ModelModalOperator::ShrinkFatten:
	{
		edit = toolEdit(ModelEditKind::ShrinkFatten);
		edit.selection = m.selection;
		double distance = hasTyped ? typed : (QLineF(m.pointer, m.pivotScreen).length() - m.startDistance) * wpp;
		if (snapping)
			distance = snapValue(distance, grid);
		edit.tool.offset = distance;
		m.editReady = std::abs(distance) > 1e-9;
		break;
	}
	case ModelModalOperator::BevelVertices:
	case ModelModalOperator::BevelEdges:
	{
		edit = toolEdit(m.op == ModelModalOperator::BevelEdges ? ModelEditKind::BevelEdges : ModelEditKind::BevelVertices);
		edit.selection = m.selection;
		double width = hasTyped ? typed : (QLineF(m.pointer, m.pivotScreen).length() - m.startDistance) * wpp;
		if (snapping)
			width = snapValue(width, grid);
		edit.tool.bevelWidth = m.op == ModelModalOperator::BevelEdges && hasTyped ? width : std::max(0.0, width);
		if (m.op == ModelModalOperator::BevelEdges)
			edit.tool.bevelSegments = m.cuts;
		m.editReady = std::abs(edit.tool.bevelWidth) > 1e-6;
		if (!m.editReady && !hasTyped)
			m.error = Text::tr("Move the pointer away from the selection to widen the bevel.");
		break;
	}
	case ModelModalOperator::EdgeSlide:
	{
		edit = toolEdit(ModelEditKind::SlideEdges);
		edit.selection = m.selection;
		const QPointF delta = m.pointer - m.start;
		double fraction = hasTyped ? typed : std::clamp(QPointF::dotProduct(delta, m.slideVector) / m.slidePixels, -.9999, .9999);
		if (snapping)
			fraction = snapValue(fraction, .1);
		edit.tool.slide = fraction;
		m.editReady = fraction != 0;
		break;
	}
	case ModelModalOperator::LoopCut:
	{
		m.guides.clear();
		edit = toolEdit(ModelEditKind::LoopCut);
		if (m.hoverEdge.first < 0 || m.hoverSurface < 0 || m.hoverSurface >= mesh.surfaces.size())
			break;
		edit.selection = {m.hoverSurface, {}, {}, {m.hoverEdge}};
		edit.tool.cuts = m.cuts;
		// Preview guides across each quad of the ring.
		const auto &surface = mesh.surfaces[m.hoverSurface];
		ModelQuadTopology quads;
		if (buildModelQuadTopology(surface, frame, edit.tool.maxAngle, &quads))
		{
			QVector<int> elements;
			const auto geometric = quads.geometry.geometricEdge(m.hoverEdge.first, m.hoverEdge.second);
			const auto ring = modelEdgeRing(quads, geometric, nullptr, &elements);
			const QSet<ModelEdge> ringEdges(ring.cbegin(), ring.cend());
			const auto &p = surface.frames[frame].positions;
			for (int element : std::as_const(elements))
			{
				const auto &c = quads.elements[element].corners;
				for (int side : {0, 1})
				{
					if (!ringEdges.contains(quads.geometry.geometricEdge(c[side], c[side + 1])) ||
						!ringEdges.contains(quads.geometry.geometricEdge(c[side + 2], c[(side + 3) % 4])))
						continue;
					// The opposite side runs backwards, so its points pair with this side's.
					for (int k = 1; k <= m.cuts; ++k)
					{
						const double s = double(k) / (m.cuts + 1);
						const V a = add(p[c[side]], scale(sub(p[c[side + 1]], p[c[side]]), s));
						const V b = add(p[c[(side + 3) % 4]], scale(sub(p[c[side + 2]], p[c[(side + 3) % 4]]), s));
						QPointF sa, sb;
						if (m_viewport->projectToView(a, &sa) && m_viewport->projectToView(b, &sb))
							m.guides.append(QLineF(sa, sb));
					}
				}
			}
		}
		m.editReady = !m.guides.isEmpty();
		if (!m.editReady)
			m.error = Text::tr("No quads run across this edge.");
		break;
	}
	case ModelModalOperator::PolyBuild:
	case ModelModalOperator::Knife:
	case ModelModalOperator::None:
		break;
	}
	// Geometry > Over the frame range: preview and apply the range transform,
	// so the displayed frame shows its falloff-weighted share.
	auto *range = m_editor->m_animationPanel;
	if (m.editReady && range && range->rangeScopeApplies(edit))
	{
		ModelEdit scoped;
		QString problem;
		if (range->rangeScoped(edit, &scoped, &problem))
			edit = scoped;
		else
		{
			m.editReady = false;
			m.error = problem;
		}
	}
	m.edit = edit;
	m.valid = false;
	if (m.op == ModelModalOperator::LoopCut)
	{
		// Loop cuts preview as guides; the mesh changes on confirmation.
		m.valid = m.editReady;
		if (m.previewShown)
			restoreDocumentView();
		m.previewShown = false;
	}
	else if (m.editReady)
	{
		auto copy = mesh;
		ModelSelection resulting;
		QString error;
		ModelEditReport report;
		// A move, rotate or scale of every pose previews the pose the view
		// shows, and no other: that pose comes out as the commit makes it,
		// since the pivot, axes and weights come from the pivot frame either
		// way. Skeletal models derive their poses from the bind pose, Auto
		// Merge welds across every pose, and playback shows other poses, so
		// those preview every pose.
		auto previewEdit = edit;
		const bool mirrored = double(edit.scale.x) * edit.scale.y * edit.scale.z < 0;
		if ((edit.kind == ModelEditKind::Transform || edit.kind == ModelEditKind::WeightedTransform) && edit.frame < 0 && !mirrored &&
			mesh.skeleton.isEmpty() && edit.tool.topology.autoMergeDistance <= 0 && !m_viewport->isPlaying() && edit.pivotFrame >= 0 &&
			edit.pivotFrame < mesh.frames.size() && edit.pivotFrame == m_viewport->frame())
			previewEdit.frame = edit.pivotFrame;
		const bool ready = m.op == ModelModalOperator::BevelEdges || isSpin(m.op) || isRip(m.op)
			? m_editor->performWork(isRip(m.op) ? Text::tr("Previewing rip…") : isSpin(m.op) ? Text::tr("Previewing spin…") : Text::tr("Previewing edge bevel…"),
				[&copy, &resulting, &report, edit](ModelDocument &, QString *failure, const ModelWorkControl &control) {
					return applyModelEdit(&copy, edit, ModelEditOptions{.trustedInput = true}, &resulting, failure, control, &report);
				}, &error, false, ModelEditorDialog::WorkKind::Preview)
			: applyModelEdit(&copy, previewEdit, ModelEditOptions{.trustedInput = true}, &resulting, &error);
		if (ready)
		{
			m.valid = true;
			m.preview = std::move(copy);
			m.previewSelection = resulting;
			m.report = std::move(report);
			showPreview(m.preview, m.previewSelection, isSpin(m.op) || isRip(m.op) ? &m.report : nullptr);
			m.previewShown = true;
		}
		else
		{
			m.error = error;
			if (isRip(m.op) && m.previewShown)
			{
				restoreDocumentView();
				m.previewShown = false;
			}
		}
	}
	else if (m.previewShown)
	{
		restoreDocumentView();
		m.previewShown = false;
	}
	if (isRip(m.op))
	{
		auto summary = m.ripFill ? Text::tr("Rip and Fill") : Text::tr("Rip");
		if (!m.valid && !m.error.isEmpty()) summary = Text::tr("Rip preview refused");
		showBanner(summary, modalText(), LiveStatus::Update);
	}
	else if (isSpin(m.op))
	{
		auto summary = Text::tr("Spin · %1° · steps %2").arg(localeNumber(m.edit.tool.spinAngle, 2, 'f')).arg(m.edit.tool.spinSteps);
		if (!m.valid && !m.error.isEmpty()) summary = Text::tr("Spin preview refused");
		showBanner(summary, modalText(), LiveStatus::Update);
	}
	else if (m.op == ModelModalOperator::EdgeSlide || m.op == ModelModalOperator::BevelEdges)
	{
		auto summary = m.op == ModelModalOperator::EdgeSlide
			? Text::tr("Edge Slide: %1").arg(localeNumber(m.edit.tool.slide, 4, 'f'))
			: Text::tr("Bevel Edges: %1 · segments %2").arg(localeNumber(m.edit.tool.bevelWidth, 3, 'f')).arg(m.edit.tool.bevelSegments);
		if (!m.valid && !m.error.isEmpty())
		{
			if (m.op == ModelModalOperator::BevelEdges && m.editReady)
				summary = Text::tr("Bevel refused");
			else if (m.op != ModelModalOperator::BevelEdges)
				summary += QLatin1Char('\n') + m.error;
		}
		showBanner(summary, modalText(), LiveStatus::Update);
	}
	else
		showBanner(modalText(), {}, LiveStatus::Update);
	m_viewport->update();
}

void ModelEditorTools::showPreview(const ModelMesh &mesh, const ModelSelection &selection, const ModelEditReport *report)
{
	// Keep the displayed frame: setMesh starts at frame 0, and a frame range
	// transform previews the displayed frame's share.
	const int frame = m_viewport->frame();
	const bool refreshing = m_editor->m_refreshing;
	m_editor->m_refreshing = true;
	m_viewport->setMesh(displayMesh(mesh, report), true);
	if (frame > 0 && frame < mesh.frames.size())
		m_viewport->setFrame(frame);
	m_editor->m_refreshing = refreshing;
	int base = 0;
	for (int s = 0; s < selection.surface && s < mesh.surfaces.size(); ++s)
		base += mesh.surfaces[s].triangles.size();
	QVector<int> highlighted;
	QSet<int> vertices = selection.vertices;
	if (selection.surface >= 0 && selection.surface < mesh.surfaces.size())
	{
		const auto &surface = mesh.surfaces[selection.surface];
		for (int face : selection.faces)
		{
			if (face < 0 || face >= surface.triangles.size())
				continue;
			highlighted.append(base + face);
			const auto &t = surface.triangles[face];
			vertices << t.a << t.b << t.c;
		}
		for (auto edge : selection.edges)
			vertices << edge.first << edge.second;
	}
	m_viewport->setHighlightedTriangles(highlighted);
	m_viewport->setHighlightedEdges(selection.surface, selection.edges);
	if (!selection.surfaces.isEmpty())
		m_viewport->setEditSurfaces(selection.surface, selection.surfaces);
	else
		m_viewport->setEditSelection(selection.surface, vertices);
}

void ModelEditorTools::restoreDocumentView()
{
	m_editor->m_presentedMeshRevision.clear();
	m_editor->m_highlightedRevision.clear();
	m_editor->refresh();
}

bool ModelEditorTools::finishModal(bool commit, QString *error)
{
	if (!m_modal || m_editor->m_working)
		return false;
	if (commit && m_modal->op != ModelModalOperator::Knife && !m_modal->ownEdit &&
		m_modal->revision != m_editor->m_document.revisionFingerprint())
	{
		cancelModalForDocumentChange();
		if (error)
			*error = modalDocumentChangedText();
		return false;
	}
	if (commit && m_modal->op == ModelModalOperator::Knife)
	{
		if (m_modal->pending || !knifeContextUnchanged()) { m_modal->pending = false; updateKnifePreview(); }
		if (!m_modal->valid || !m_modal->editReady)
		{
			if (error) *error = m_modal->error.isEmpty() ? Text::tr("Add a knife segment before applying.") : m_modal->error;
			showBanner(Text::tr("Knife refused"), modalText(), LiveStatus::Problem);
			return false;
		}
	}
	// A pointer move queues its preview for the next event-loop turn; Enter or
	// Space can arrive first, and must apply that move rather than the one before.
	if (commit && m_modal->op != ModelModalOperator::Knife && m_modal->pending)
	{
		m_modal->pending = false;
		updateModalPreview();
		if (!m_modal)
			return false;
	}
	auto modal = std::move(m_modal);
	m_modal.reset();
	if (m_modalGrab)
		m_modalGrab->end(false);
	m_viewport->update();
	if (!commit || !modal->valid || !modal->editReady)
	{
		if (modal->previewShown || modal->op == ModelModalOperator::Knife)
			restoreDocumentView();
		if (commit && !modal->error.isEmpty() && (modal->op == ModelModalOperator::BevelEdges || isSpin(modal->op) || isRip(modal->op)))
			showBanner(isRip(modal->op) ? Text::tr("Rip refused") : isSpin(modal->op) ? Text::tr("Spin refused") : Text::tr("Bevel refused"), modal->error,
					   LiveStatus::Problem);
		else
			showBanner(commit && !modal->error.isEmpty() ? modal->error : QString(), {}, LiveStatus::Problem);
		if (error && commit)
			*error = modal->error.isEmpty() ? Text::tr("Nothing to apply.") : modal->error;
		return false;
	}
	QString failure;
	const bool applied = runTool(modal->edit, &failure);
	if (!applied)
	{
		restoreDocumentView();
		if (error)
			*error = failure;
		return false;
	}
	if (modal->op == ModelModalOperator::LoopCut || modal->op == ModelModalOperator::Knife)
		setSelectionMode(2);
	if (isSpin(modal->op)) setSelectionMode(m_editor->m_document.selection().faces.isEmpty() ? 2 : 0);
	if (isRip(modal->op)) setSelectionMode(m_editor->m_document.selection().edges.isEmpty() ? 1 : 2);
	if (isFaceExtrude(modal->op)) setSelectionMode(0);
	return true;
}

void ModelEditorTools::cancelModalForDocumentChange()
{
	if (!m_modal || m_modal->ownEdit || m_modal->op == ModelModalOperator::Knife || m_editor->m_working)
		return;
	finishModal(false);
	showBanner(modalDocumentChangedText(), {}, LiveStatus::Problem);
}

bool ModelEditorTools::eventFilter(QObject *watched, QEvent *event)
{
	if (watched != m_viewport)
		return handleControlKey(watched, event);
	if (m_forwarding)
		return false;
	switch (event->type())
	{
	case QEvent::Resize:
	case QEvent::LayoutDirectionChange:
		placeOverlays();
		return false;
	case QEvent::ShortcutOverride:
		if (m_modal || m_circleMode || m_regionArmed)
		{
			event->accept();
			return true;
		}
		return false;
	case QEvent::KeyPress:
		return handleKey(static_cast<QKeyEvent *>(event));
	case QEvent::KeyRelease:
		if (m_modal)
		{
			const auto *key = static_cast<QKeyEvent *>(event);
			if (key->key() == Qt::Key_Shift || key->key() == Qt::Key_Control)
				moveModal(m_modal->lastActual, key->modifiers());
			return true;
		}
		return false;
	case QEvent::MouseButtonPress:
	case QEvent::MouseButtonRelease:
	case QEvent::MouseButtonDblClick:
	case QEvent::MouseMove:
	{
		// Paint Skin's Paint in View: a plain left drag is a paint stroke
		// (model_viewport_skin_paint.cpp), not a selection.
		const auto *mouse = static_cast<QMouseEvent *>(event);
		if (!m_modal && m_viewport->skinPaintEnabled() &&
			(m_viewport->skinPainting() ||
			 (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton && mouse->modifiers() == Qt::NoModifier)))
			return false;
		return handleMouse(static_cast<QMouseEvent *>(event));
	}
	case QEvent::Wheel:
	{
		const auto *wheel = static_cast<QWheelEvent *>(event);
		const int steps = wheel->angleDelta().y() > 0 ? 1 : wheel->angleDelta().y() < 0 ? -1 : 0;
		// Poly Build leaves the wheel to the view, to zoom while placing corners.
		if (m_modal && m_modal->op != ModelModalOperator::PolyBuild)
		{
			adjustModal(steps);
			return true;
		}
		if (m_circleMode)
		{
			m_circleRadius = std::clamp(m_circleRadius * std::pow(1.15, steps), 4.0, 400.0);
			m_viewport->update();
			return true;
		}
		return false;
	}
	case QEvent::FocusOut:
	case QEvent::WindowDeactivate:
	case QEvent::Hide:
		cancelTransientInteractions();
		return false;
	case QEvent::EnabledChange:
		if (!m_viewport->isEnabled())
			cancelTransientInteractions();
		return false;
	case QEvent::UngrabMouse:
		if (m_modalGrab && m_modalGrab->active() && !m_modalGrab->isReleasingGrab())
			cancelTransientInteractions();
		return false;
	default:
		return false;
	}
}

void ModelEditorTools::cancelTransientInteractions()
{
	if (m_modal)
		finishModal(false);
	if (m_modalGrab)
		m_modalGrab->end(false);
	if (m_pressButton == Qt::MiddleButton && m_viewportGuard)
	{
		m_forwarding = true;
		QMouseEvent release(QEvent::MouseButtonRelease, m_pointer, m_viewport->mapToGlobal(m_pointer), Qt::MiddleButton, Qt::NoButton,
							m_emulatedModifiers);
		QCoreApplication::sendEvent(m_viewport, &release);
		m_forwarding = false;
	}
	const bool hadOverlay = m_regionDragging || m_regionArmed || m_circleMode || m_region != Region::None || !m_lasso.isEmpty();
	m_toolPressed = false;
	m_toolDragging = false;
	m_subtractDragging = false;
	m_regionDragging = false;
	m_regionArmed = false;
	m_circleMode = false;
	m_swallowRelease = false;
	m_pressButton = Qt::NoButton;
	m_pressModifiers = Qt::NoModifier;
	m_emulatedModifiers = Qt::NoModifier;
	m_region = Region::None;
	m_lasso.clear();
	if (hadOverlay && m_viewportGuard)
	{
		showBanner({});
		m_viewport->update();
	}
}

bool ModelEditorTools::handleKey(QKeyEvent *event)
{
	if (m_modal)
		return handleModalKey(event);
	if (m_circleMode)
	{
		if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_C)
		{
			m_circleMode = false;
			showBanner({});
			m_viewport->update();
		}
		return true;
	}
	if (m_regionArmed && event->key() == Qt::Key_Escape)
	{
		m_regionArmed = false;
		m_regionDragging = false;
		m_region = Region::None;
		showBanner({});
		m_viewport->update();
		return true;
	}
	return false;
}

bool ModelEditorTools::handleModalKey(QKeyEvent *event)
{
	if (m_editor->m_working)
		return true;
	if (m_modal->op == ModelModalOperator::Knife) return handleKnifeKey(event);
	if (m_modal->op == ModelModalOperator::PolyBuild) return handlePolyBuildKey(event);
	const int key = event->key();
	const auto modifiers = event->modifiers();
	if (key == Qt::Key_Escape)
		finishModal(false);
	else if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)
		finishModal(true);
	else if (key == Qt::Key_X || key == Qt::Key_Y || key == Qt::Key_Z)
		constrainModal(key - Qt::Key_X, modifiers & Qt::ShiftModifier);
	else if (key == Qt::Key_Backspace)
		typeModal(QStringLiteral("\b"));
	else if (key == Qt::Key_Minus && m_modal->op != ModelModalOperator::LoopCut && m_modal->op != ModelModalOperator::BevelEdges)
		typeModal(QStringLiteral("-"));
	else if ((key == Qt::Key_Plus || key == Qt::Key_Equal || key == Qt::Key_PageUp) && m_modal)
		adjustModal(1);
	else if ((key == Qt::Key_Minus || key == Qt::Key_PageDown) && m_modal)
		adjustModal(-1);
	else if (key == Qt::Key_Period || key == Qt::Key_Comma)
		typeModal(QStringLiteral("."));
	else if (key >= Qt::Key_0 && key <= Qt::Key_9)
		typeModal(QString(QChar('0' + (key - Qt::Key_0))));
	else if (key == Qt::Key_I && m_modal->op == ModelModalOperator::Inset)
	{
		m_modal->individual = !m_modal->individual;
		updateModalPreview();
	}
	else if (isRip(m_modal->op) && (key == Qt::Key_B || key == Qt::Key_F))
		setRipOptions(key == Qt::Key_B ? !m_modal->ripOpposite : m_modal->ripOpposite,
			key == Qt::Key_F ? !m_modal->ripFill : m_modal->ripFill);
	else if (key == Qt::Key_O && !isRip(m_modal->op) && !isSpin(m_modal->op) && m_modal->op != ModelModalOperator::LoopCut && m_modal->op != ModelModalOperator::EdgeSlide && m_modal->op != ModelModalOperator::BevelEdges)
	{
		m_proportional->toggle();
		updateModalPreview();
	}
	else if (key == Qt::Key_Shift || key == Qt::Key_Control)
		moveModal(m_modal->lastActual, modifiers);
	return true;
}

void ModelEditorTools::forwardClick(const QMouseEvent &event, Qt::KeyboardModifiers modifiers)
{
	m_forwarding = true;
	const QPointF point = m_pressPoint;
	const QPointF global = m_viewport->mapToGlobal(point);
	QMouseEvent press(QEvent::MouseButtonPress, point, global, event.button(), event.button(), modifiers);
	QCoreApplication::sendEvent(m_viewport, &press);
	QMouseEvent release(QEvent::MouseButtonRelease, point, global, event.button(), Qt::NoButton, modifiers);
	QCoreApplication::sendEvent(m_viewport, &release);
	m_forwarding = false;
}

bool ModelEditorTools::handleMouse(QMouseEvent *event)
{
	const QPointF point = event->position();
	const auto keys = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
	const ModelSelectionControls &selection = m_controls.selection;
	const ModelTransformControls &transform = m_controls.transform;
	m_pointer = point;
	if (m_modal)
	{
		if (m_modal->op == ModelModalOperator::PolyBuild)
			return handlePolyBuildMouse(event);
		if (m_modal->op == ModelModalOperator::Knife)
		{
			if (event->type() == QEvent::MouseMove) moveModal(point, event->modifiers());
			else if (event->type() == QEvent::MouseButtonPress && event->button() == Qt::LeftButton)
				addKnifePoint(point, event->modifiers());
			else if (event->type() == QEvent::MouseButtonPress && event->button() == Qt::RightButton)
				newKnifePath();
			return true;
		}
		if (event->type() == QEvent::MouseMove)
		{
			if (m_toolDragging && !(event->buttons() & Qt::LeftButton))
			{
				m_toolDragging = false;
				finishModal(false);
				return true;
			}
			moveModal(point, event->modifiers());
		}
		else if (event->type() == QEvent::MouseButtonRelease && m_toolDragging && event->button() == Qt::LeftButton)
		{
			// A tool drag commits on release, as 3ds Max and MilkShape do.
			m_toolDragging = false;
			moveModal(point, event->modifiers());
			updateModalPreview();
			finishModal(true);
		}
		else if (event->type() == QEvent::MouseButtonPress && event->button() == Qt::LeftButton && !m_toolDragging)
		{
			moveModal(point, event->modifiers());
			updateModalPreview();
			finishModal(true);
			// The confirming click's release must not select anything.
			m_swallowRelease = true;
			m_regionArmed = false;
		}
		else if (event->type() == QEvent::MouseButtonPress && event->button() == Qt::RightButton)
		{
			m_toolDragging = false;
			finishModal(false);
			m_swallowRelease = true;
		}
		return true;
	}
	if (m_swallowRelease && event->type() == QEvent::MouseButtonRelease)
	{
		m_swallowRelease = false;
		return true;
	}
	if (m_circleMode)
	{
		if (event->type() == QEvent::MouseButtonPress && event->button() == Qt::RightButton)
		{
			m_circleMode = false;
			showBanner({});
		}
		else if ((event->buttons() & (Qt::LeftButton | Qt::MiddleButton)) &&
				 (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress))
			selectCircle(point, m_circleRadius, (keys & Qt::ShiftModifier) || (event->buttons() & Qt::MiddleButton));
		m_viewport->update();
		return true;
	}
	switch (event->type())
	{
	case QEvent::MouseButtonPress:
	{
		if (event->button() == Qt::LeftButton)
		{
			bool positive = true;
			const int axis = m_showGizmo ? gizmoAxisAt(point, &positive) : -1;
			if (axis >= 0)
			{
				alignView(axis, positive);
				return true;
			}
			// Transform handles keep their own drag.
			if (m_viewport->transformGizmoAt(point) >= 0 && keys == Qt::NoModifier)
				return false;
			// Navigation drags the profile puts on the left button (MilkShape's
			// 3D view rotation, Ctrl+left pan) belong to the view. A left-button
			// zoom drag (MilkShape's Shift+left) stays here until the drag
			// threshold passes so short Shift+left clicks still add to selection.
			const CameraNavigationDrag leftNav = cameraNavigationDrag(m_viewport->cameraControls(), Qt::LeftButton, keys);
			if (leftNav != CameraNavigationDrag::None && leftNav != CameraNavigationDrag::Zoom)
				return false;
			// A lasting tool drags the selection it starts on.
			const bool toolDrag = leftNav != CameraNavigationDrag::Zoom && transform.style == ModelTransformStyle::ToolMode &&
								  m_lastingTool != LastingTool::None && transform.dragSelectionTransforms &&
								  (keys == Qt::NoModifier ||
								   (m_lastingTool == LastingTool::Move && transform.duplicateDragModifiers != Qt::NoModifier &&
									keys == transform.duplicateDragModifiers)) &&
								  pointerOnSelection(point);
			m_pressPoint = point;
			m_pressButton = Qt::LeftButton;
			m_pressModifiers = keys;
			m_regionDragging = false;
			m_toolPressed = toolDrag;
			return true;
		}
		if (event->button() == selection.subtractDragButton && selection.subtractDragButton != Qt::NoButton &&
			keys == selection.subtractDragModifiers)
		{
			m_pressPoint = point;
			m_pressButton = event->button();
			m_pressModifiers = keys;
			m_subtractDragging = true;
			m_regionDragging = false;
			return true;
		}
		if (event->button() == selection.cursorButton && selection.cursorButton != Qt::NoButton && keys == selection.cursorModifiers &&
			selection.cursorModifiers != Qt::NoModifier)
		{
			placeCursor(point);
			m_pressButton = event->button();
			m_pressModifiers = keys;
			m_pressPoint = point;
			return true;
		}
		if (event->button() == selection.lassoButton && selection.lassoButton != Qt::NoButton && selection.lassoModifiers != Qt::NoModifier &&
			held(keys, selection.lassoModifiers))
		{
			m_pressPoint = point;
			m_pressButton = event->button();
			m_pressModifiers = keys;
			m_lasso = {point};
			m_region = Region::Lasso;
			return true;
		}
		return false;
	}
	case QEvent::MouseMove:
	{
		if (m_pressButton == Qt::LeftButton)
		{
			if (!(event->buttons() & Qt::LeftButton))
			{
				m_pressButton = Qt::NoButton;
				m_toolPressed = false;
				m_regionDragging = false;
				m_region = Region::None;
				m_viewport->update();
				return false;
			}
			if (!m_regionDragging && QLineF(point, m_pressPoint).length() >= 4)
			{
				if (m_toolPressed)
				{
					m_toolPressed = false;
					m_pressButton = Qt::NoButton;
					beginToolDrag(point, m_pressModifiers != Qt::NoModifier);
					return true;
				}
				if (!m_regionArmed &&
					cameraNavigationDrag(m_viewport->cameraControls(), Qt::LeftButton, m_pressModifiers) == CameraNavigationDrag::Zoom)
				{
					// Hand off left-button drag zoom (e.g. MilkShape Shift+left)
					// to the viewport so it shares ContinuousDrag edge wrapping.
					m_pressButton = Qt::NoButton;
					m_forwarding = true;
					QMouseEvent press(QEvent::MouseButtonPress, m_pressPoint, m_viewport->mapToGlobal(m_pressPoint), Qt::LeftButton,
									  Qt::LeftButton, m_pressModifiers);
					QCoreApplication::sendEvent(m_viewport, &press);
					m_forwarding = false;
					return false;
				}
				const Qt::KeyboardModifiers emulatedMods = m_pressModifiers & ~Qt::AltModifier;
				if ((m_pressModifiers & Qt::AltModifier) && !m_regionArmed && m_controls.navigation.emulateMiddleButton &&
					cameraNavigationDrag(m_viewport->cameraControls(), Qt::MiddleButton, emulatedMods) != CameraNavigationDrag::None)
				{
					// Alt+drag (plus Shift/Ctrl) stands in for the middle button
					// (Blender's three-button emulation: orbit, pan and drag zoom).
					m_regionDragging = false;
					m_pressButton = Qt::MiddleButton;
					m_emulatedModifiers = emulatedMods;
					m_forwarding = true;
					QMouseEvent press(QEvent::MouseButtonPress, m_pressPoint, m_viewport->mapToGlobal(m_pressPoint), Qt::MiddleButton,
									  Qt::MiddleButton, m_emulatedModifiers);
					QCoreApplication::sendEvent(m_viewport, &press);
					QMouseEvent move(QEvent::MouseMove, point, event->globalPosition(), Qt::NoButton, Qt::MiddleButton, m_emulatedModifiers);
					QCoreApplication::sendEvent(m_viewport, &move);
					m_forwarding = false;
					return true;
				}
				else if (selection.emptyDragBoxSelects || m_regionArmed)
				{
					m_regionDragging = true;
					m_region = Region::Box;
				}
				else
				{
					// Without box selection a plain drag belongs to the view.
					m_pressButton = Qt::NoButton;
					m_forwarding = true;
					QMouseEvent press(QEvent::MouseButtonPress, m_pressPoint, m_viewport->mapToGlobal(m_pressPoint), Qt::LeftButton,
									  Qt::LeftButton, m_pressModifiers);
					QCoreApplication::sendEvent(m_viewport, &press);
					m_forwarding = false;
					return false;
				}
			}
			m_viewport->update();
			return true;
		}
		if (m_subtractDragging)
		{
			if (!(event->buttons() & m_pressButton))
			{
				m_subtractDragging = false;
				m_pressButton = Qt::NoButton;
				m_regionDragging = false;
				m_region = Region::None;
				m_viewport->update();
				return false;
			}
			if (!m_regionDragging && QLineF(point, m_pressPoint).length() >= 4)
			{
				m_regionDragging = true;
				m_region = Region::Box;
			}
			m_viewport->update();
			return true;
		}
		if (m_pressButton == Qt::MiddleButton)
		{
			if (!(event->buttons() & Qt::LeftButton))
			{
				m_forwarding = true;
				QMouseEvent release(QEvent::MouseButtonRelease, point, event->globalPosition(), Qt::MiddleButton, Qt::NoButton, m_emulatedModifiers);
				QCoreApplication::sendEvent(m_viewport, &release);
				m_forwarding = false;
				m_pressButton = Qt::NoButton;
				m_emulatedModifiers = Qt::NoModifier;
				return false;
			}
			m_forwarding = true;
			QMouseEvent move(QEvent::MouseMove, point, event->globalPosition(), Qt::NoButton, Qt::MiddleButton, m_emulatedModifiers);
			QCoreApplication::sendEvent(m_viewport, &move);
			m_forwarding = false;
			return true;
		}
		if (m_pressButton == selection.lassoButton && m_region == Region::Lasso)
		{
			if (!(event->buttons() & selection.lassoButton))
			{
				m_pressButton = Qt::NoButton;
				m_region = Region::None;
				m_lasso.clear();
				m_viewport->update();
				return false;
			}
			if (m_lasso.isEmpty() || QLineF(m_lasso.last(), point).length() > 3)
				m_lasso << point;
			m_viewport->update();
			return true;
		}
		if (m_circleMode || m_modal)
			m_viewport->update();
		else if (m_showGizmo)
		{
			bool positive = true;
			const int axis = m_paintedGizmo.contains(point) ? gizmoAxisAt(point, &positive) : -1;
			const int hovered = axis >= 0 ? axis * 2 + int(positive) : -1;
			if (hovered != m_hoveredGizmo)
			{
				m_hoveredGizmo = hovered;
				if (hovered >= 0)
					m_viewport->setCursor(Qt::PointingHandCursor);
				else
					m_viewport->unsetCursor();
				m_viewport->update();
			}
		}
		return false;
	}
	case QEvent::MouseButtonRelease:
	{
		if (m_pressButton == Qt::MiddleButton && event->button() == Qt::LeftButton)
		{
			m_forwarding = true;
			QMouseEvent release(QEvent::MouseButtonRelease, point, event->globalPosition(), Qt::MiddleButton, Qt::NoButton, m_emulatedModifiers);
			QCoreApplication::sendEvent(m_viewport, &release);
			m_forwarding = false;
			m_pressButton = Qt::NoButton;
			m_emulatedModifiers = Qt::NoModifier;
			return true;
		}
		if (m_subtractDragging && event->button() == m_pressButton)
		{
			m_subtractDragging = false;
			m_pressButton = Qt::NoButton;
			if (m_regionDragging)
			{
				m_regionDragging = false;
				m_region = Region::None;
				selectRegion(QPolygonF(QRectF(m_pressPoint, point).normalized()), false, true);
				m_viewport->update();
			}
			return true;
		}
		if (m_pressButton == Qt::LeftButton && event->button() == Qt::LeftButton)
		{
			m_pressButton = Qt::NoButton;
			m_toolPressed = false;
			const auto modifiers = m_pressModifiers;
			const bool extend = held(modifiers, selection.extendModifiers);
			const bool subtract = held(modifiers, selection.subtractModifiers);
			if (m_regionDragging)
			{
				m_regionDragging = false;
				m_regionArmed = false;
				m_region = Region::None;
				const QRectF rect = QRectF(m_pressPoint, point).normalized();
				selectRegion(QPolygonF(rect), extend && !subtract, subtract);
				showBanner({});
				m_viewport->update();
				return true;
			}
			if (m_regionArmed)
			{
				m_regionArmed = false;
				m_region = Region::None;
				showBanner({});
			}
			if (selection.ringModifiers != Qt::NoModifier && modifiers == selection.ringModifiers)
				pickLoop(point, true, false);
			else if (selection.loopModifiers != Qt::NoModifier && held(modifiers, selection.loopModifiers) &&
					 (modifiers & ~(selection.loopModifiers | selection.extendModifiers)) == Qt::NoModifier)
				pickLoop(point, false, extend);
			else if (selection.pathModifiers != Qt::NoModifier && modifiers == selection.pathModifiers)
				pickPath(point);
			else if (m_borderMode && selectionMode() == 2)
				pickLoop(point, false, extend);
			else if (m_elementMode && selectionMode() == 0)
			{
				if (!extend && !subtract)
					applySelection({m_editor->m_document.selection().surface, {}, {}});
				pickLinked(point, subtract);
			}
			else
				clickSelect(*event, modifiers);
			return true;
		}
		if (m_pressButton != Qt::NoButton && m_pressButton == selection.lassoButton && event->button() == selection.lassoButton)
		{
			m_pressButton = Qt::NoButton;
			if (m_region == Region::Lasso)
			{
				m_region = Region::None;
				if (m_lasso.size() >= 3)
					selectRegion(m_lasso, true, held(m_pressModifiers, Qt::ShiftModifier));
				m_lasso.clear();
				m_viewport->update();
			}
			return true;
		}
		if (m_pressButton != Qt::NoButton && m_pressButton == selection.cursorButton && event->button() == selection.cursorButton)
		{
			m_pressButton = Qt::NoButton;
			return true;
		}
		return false;
	}
	case QEvent::MouseButtonDblClick:
		if (event->button() == Qt::LeftButton && selection.doubleClickSelectsLoop && selectionMode() == 2)
		{
			// 3ds Max: a double-click on an edge selects its loop.
			pickLoop(point, false, held(keys, selection.extendModifiers));
			m_swallowRelease = true;
			return true;
		}
		return m_pressButton != Qt::NoButton;
	default:
		return false;
	}
}

ModelNavigationGizmo ModelEditorTools::navigationGizmo()
{
	ModelNavigationGizmo gizmo;
	if (!m_showGizmo || !m_viewport->hasMesh())
		return gizmo;
	// The heads-up font sets the size, so the gizmo grows with the text; the
	// letters fit inside their bubbles.
	QFont font = viewportHudFont(m_viewport->font());
	font.setBold(true);
	const QFontMetricsF metrics(font, m_viewport);
	double letters = 0;
	for (const auto &letter : {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z")})
		letters = std::max(letters, metrics.horizontalAdvance(letter));
	constexpr double minimum = 12, margin = 8, gap = 6;
	const double natural = std::max({minimum, std::ceil(metrics.height() * 0.65), std::ceil(letters / 2 + 3)});
	const QRectF view(m_viewport->rect());
	const bool rtl = m_viewport->layoutDirection() == Qt::RightToLeft;
	// What the gizmo keeps clear of: the heads-up tags and the banner along the
	// top, Adjust Last Operation along the bottom.
	const auto hud = m_viewport->hudLayout();
	QVector<QRectF> above{hud.leading.bounds, hud.trailing.bounds};
	if (m_banner->isVisible())
		above << QRectF(m_banner->geometry());
	const QRectF panel = m_lastPanel->isVisible() ? QRectF(m_lastPanel->geometry()) : QRectF();
	// A small view takes a smaller gizmo, down to the minimum target size.
	for (double bubble = natural;; bubble = std::max(minimum, std::floor(bubble * 0.85)))
	{
		// Arms three bubbles long, then the bubble and a rim.
		const double radius = bubble * 4 + 4;
		QRectF box(rtl ? view.left() + margin : view.right() - margin - radius * 2, view.top() + margin, radius * 2, radius * 2);
		for (int pass = 0; pass < 8; ++pass)
		{
			bool moved = false;
			for (const auto &obstacle : std::as_const(above))
			{
				if (!obstacle.isEmpty() && box.intersects(obstacle.adjusted(-gap, -gap, gap, gap)))
				{
					box.moveTop(obstacle.bottom() + gap);
					moved = true;
				}
			}
			if (!moved)
				break;
		}
		const bool underPanel = !panel.isEmpty() && box.left() < panel.right() && box.right() > panel.left();
		const double bottom = underPanel ? panel.top() - gap : view.bottom() - margin;
		const bool fits = box.left() >= view.left() + margin - 0.5 && box.right() <= view.right() - margin + 0.5 && box.bottom() <= bottom;
		if (fits)
		{
			gizmo.bounds = box;
			gizmo.bubbleRadius = bubble;
			break;
		}
		if (bubble <= minimum)
			return gizmo;
	}
	const QPointF centre = gizmo.bounds.center();
	const double arm = gizmo.bubbleRadius * 3;
	const auto forward = m_viewport->viewForward();
	ModelVec3 right{}, up{};
	m_viewport->viewAxes(&right, &up);
	for (int axis = 0; axis < 3; ++axis)
	{
		const V v = axisVector(axis);
		// Project world axes onto the camera basis so the gizmo stays upright
		// and undistorted regardless of where the 3D cursor sits.
		const QPointF direction(dot(v, right), -dot(v, up));
		for (const bool positive : {true, false})
			gizmo.bubbles.append({axis, positive, centre + direction * arm * (positive ? 1 : -1), dot(v, forward) * (positive ? 1 : -1)});
	}
	std::sort(gizmo.bubbles.begin(), gizmo.bubbles.end(), [](const auto &a, const auto &b) { return a.depth > b.depth; });
	return gizmo;
}

int ModelEditorTools::gizmoAxisAt(const QPointF &point, bool *positive)
{
	const auto gizmo = navigationGizmo();
	int best = -1;
	double bestDepth = 1e9;
	for (const auto &bubble : std::as_const(gizmo.bubbles))
	{
		if (QLineF(bubble.at, point).length() <= gizmo.bubbleRadius && bubble.depth < bestDepth)
		{
			bestDepth = bubble.depth;
			best = bubble.axis;
			*positive = bubble.positive;
		}
	}
	return best;
}

void ModelEditorTools::paintOverlay(QPainter &painter)
{
	painter.setRenderHint(QPainter::Antialiasing, true);
	const QColor accent = m_viewport->palette().highlight().color();
	// Region selection gestures.
	if (m_regionDragging && (m_pressButton == Qt::LeftButton || m_subtractDragging))
	{
		const QColor boxColour = m_subtractDragging ? QColor(220, 80, 70) : accent;
		QPen pen(boxColour, 1.5, Qt::DashLine);
		painter.setPen(pen);
		QColor fill = boxColour;
		fill.setAlpha(36);
		painter.setBrush(fill);
		painter.drawRect(QRectF(m_pressPoint, m_pointer).normalized());
	}
	if (m_region == Region::Lasso && m_lasso.size() > 1)
	{
		painter.setPen(QPen(accent, 1.5, Qt::DashLine));
		painter.setBrush(Qt::NoBrush);
		painter.drawPolyline(m_lasso);
	}
	if (m_circleMode)
	{
		painter.setPen(QPen(accent, 1.5, Qt::DashLine));
		painter.setBrush(Qt::NoBrush);
		painter.drawEllipse(m_pointer, m_circleRadius, m_circleRadius);
	}
	// The 3D cursor: a red and white ring with crosshairs.
	QPointF cursor;
	if (m_viewport->hasMesh() && m_viewport->projectToView(m_cursor, &cursor))
	{
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(Qt::white, 2));
		painter.drawEllipse(cursor, 9, 9);
		painter.setPen(QPen(QColor(220, 60, 60), 2, Qt::DashLine));
		painter.drawEllipse(cursor, 9, 9);
		painter.setPen(QPen(Qt::black, 1));
		painter.drawLine(cursor + QPointF(-15, 0), cursor + QPointF(-5, 0));
		painter.drawLine(cursor + QPointF(5, 0), cursor + QPointF(15, 0));
		painter.drawLine(cursor + QPointF(0, -15), cursor + QPointF(0, -5));
		painter.drawLine(cursor + QPointF(0, 5), cursor + QPointF(0, 15));
	}
	if (m_modal)
	{
		const auto &m = *m_modal;
		if (m.op == ModelModalOperator::Knife)
			paintKnife(painter);
		else if (m.op == ModelModalOperator::PolyBuild)
			paintPolyBuild(painter);
		else if (m.op == ModelModalOperator::LoopCut || m.op == ModelModalOperator::EdgeSlide)
		{
			painter.setPen(QPen(QColor(250, 210, 80), 2));
			for (const auto &line : m.guides)
				painter.drawLine(line);
		}
		else
		{
			if (m.op != ModelModalOperator::Move && m.op != ModelModalOperator::Duplicate && m.op != ModelModalOperator::Extrude)
			{
				painter.setPen(QPen(m_viewport->palette().text().color(), 1, Qt::DashLine));
				painter.drawLine(m.pivotScreen, m.pointer);
			}
			if (m.snapped)
			{
				painter.setPen(QPen(m_viewport->palette().highlight().color(), 2));
				painter.setBrush(Qt::NoBrush);
				painter.drawEllipse(m.snapPoint, 7, 7);
				painter.drawLine(m.snapPoint + QPointF(-10, 0), m.snapPoint + QPointF(10, 0));
				painter.drawLine(m.snapPoint + QPointF(0, -10), m.snapPoint + QPointF(0, 10));
			}
			if (m.axis >= 0)
			{
				const V direction = m.local ? m.basis.axes[m.axis] : axisVector(m.axis);
				QPointF a, b;
				const double reach = worldPerPixel(m.pivot) * 4000;
				if (m_viewport->projectToView(add(m.pivot, scale(direction, -reach)), &a) &&
					m_viewport->projectToView(add(m.pivot, scale(direction, reach)), &b))
				{
					QColor colour = axisColours[m.axis];
					painter.setPen(QPen(colour, m.plane ? 1 : 2, m.plane ? Qt::DotLine : Qt::SolidLine));
					painter.drawLine(a, b);
				}
			}
			if (m.edit.kind == ModelEditKind::WeightedTransform && m.edit.tool.proportionalRadius > 0)
			{
				const double pixels = m.edit.tool.proportionalRadius / worldPerPixel(m.pivot);
				painter.setPen(QPen(m_viewport->palette().text().color(), 1, Qt::DotLine));
				painter.setBrush(Qt::NoBrush);
				painter.drawEllipse(m.pivotScreen, pixels, pixels);
			}
		}
	}
	// Navigation gizmo: click an axis to look along it.
	const auto gizmo = navigationGizmo();
	m_paintedGizmo = gizmo.bounds;
	if (!gizmo.bounds.isEmpty())
	{
		const QPointF centre = gizmo.bounds.center();
		const double r = gizmo.bubbleRadius;
		const StudioThemeTokens &theme = currentStudioTheme();
		const bool highContrast = m_viewport->highContrast() || theme.highContrast;
		QColor backdrop = theme.colors.panel;
		backdrop.setAlpha(highContrast ? 225 : 105);
		painter.setPen(highContrast ? QPen(theme.colors.border, 1.5) : QPen(QColor(255, 255, 255, 22), 1.0));
		painter.setBrush(backdrop);
		painter.drawEllipse(centre, gizmo.bounds.width() / 2, gizmo.bounds.height() / 2);
		QFont font = viewportHudFont(m_viewport->font());
		font.setBold(true);
		// A gizmo shrunk to fit a small view keeps its letters inside the bubbles.
		const QFontMetricsF metrics(font, m_viewport);
		const double letters = std::max({metrics.horizontalAdvance(QStringLiteral("X")), metrics.horizontalAdvance(QStringLiteral("Y")),
										 metrics.horizontalAdvance(QStringLiteral("Z")), metrics.capHeight()});
		if (letters > r * 2 - 6 && letters > 0)
		{
			if (font.pointSizeF() > 0)
				font.setPointSizeF(std::max(6.0, font.pointSizeF() * (r * 2 - 6) / letters));
			else
				font.setPixelSize(std::max(8, int(font.pixelSize() * (r * 2 - 6) / letters)));
		}
		QFont negFont = font;
		if (negFont.pointSizeF() > 0)
			negFont.setPointSizeF(std::max(6.0, font.pointSizeF() * 0.78));
		else if (negFont.pixelSize() > 0)
			negFont.setPixelSize(std::max(8, int(std::round(font.pixelSize() * 0.78))));
		const auto contrastText = [](const QColor &fill) -> QColor {
			const double luma = 0.2126 * fill.redF() + 0.7152 * fill.greenF() + 0.0722 * fill.blueF();
			return luma < 0.48 ? QColor(Qt::white) : QColor(Qt::black);
		};
		for (const auto &bubble : gizmo.bubbles)
		{
			const bool hovered = m_hoveredGizmo == bubble.axis * 2 + int(bubble.positive);
			QColor colour = axisColours[bubble.axis];
			if (hovered)
				colour = colour.lighter(120);
			if (bubble.positive)
			{
				painter.setPen(QPen(colour, hovered ? 2.5 : 2.0));
				painter.drawLine(centre, bubble.at);
				painter.setPen(hovered ? QPen(theme.colors.text, 1.5) : Qt::NoPen);
				painter.setBrush(colour);
				painter.drawEllipse(bubble.at, r, r);
				painter.setFont(font);
				painter.setPen(contrastText(colour));
				painter.drawText(QRectF(bubble.at - QPointF(r, r), QSizeF(r * 2, r * 2)), Qt::AlignCenter, QStringLiteral("XYZ").mid(bubble.axis, 1));
			}
			else
			{
				// The far end of an axis: smaller and darker, with a labelled -X/-Y/-Z target.
				colour.setAlpha(hovered ? 235 : 185);
				const QColor fill = hovered ? colour : colour.darker(155);
				const double br = hovered ? r * 0.90 : r * 0.80;
				painter.setPen(QPen(hovered ? theme.colors.text : colour, hovered ? 1.8 : 1.2));
				painter.setBrush(fill);
				painter.drawEllipse(bubble.at, br, br);
				painter.setFont(negFont);
				painter.setPen(contrastText(fill));
				painter.drawText(QRectF(bubble.at - QPointF(br, br), QSizeF(br * 2, br * 2)), Qt::AlignCenter,
								 QString(QChar(0x2212)) + QStringLiteral("XYZ").mid(bubble.axis, 1));
			}
		}
	}
}
} // namespace slopstudio
