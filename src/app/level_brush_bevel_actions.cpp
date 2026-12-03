// Convex brush bevelling (chamfer and multi-segment rounded edge bevels, with
// optional corner facets) in the Levels editor. Uses core/level_brush_bevel.h,
// the same service as `map bevel`.

#include "app/application_shell.h"
#include "app/map_viewport.h"
#include "core/level_brush_bevel.h"
#include "core/level_hollow.h"

#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>

#include <algorithm>

namespace slopstudio {

namespace {

QVector<LevelMapComponentSet> pickedBrushEdges(const MapViewport* viewport)
{
	QVector<LevelMapComponentSet> edges;
	if (!viewport || viewport->componentMode() != MapViewport::ComponentMode::Edges) {
		return edges;
	}
	for (const LevelMapComponentSet& set : viewport->pickedComponents()) {
		if (set.object.kind == LevelMapSelectionKind::QuakeBrush && set.kind == LevelBrushComponent::Edge && !set.components.isEmpty()) {
			edges << set;
		}
	}
	return edges;
}

} // namespace

bool ApplicationShell::levelSelectionBevelable() const
{
	if (m_levelMapDocument.format != LevelMapFormat::QuakeMap && m_levelMapDocument.format != LevelMapFormat::Quake3Map) {
		return false;
	}
	if (!pickedBrushEdges(m_levelMapViewport).isEmpty()) {
		return true;
	}
	return levelMapSelectionClippable();
}

void ApplicationShell::bevelLevelBrushesFromUi()
{
	if (m_levelMapDocument.format != LevelMapFormat::QuakeMap && m_levelMapDocument.format != LevelMapFormat::Quake3Map) {
		statusBar()->showMessage(tr("Bevel Brush works on Quake-family maps."), 6000);
		return;
	}
	const QVector<LevelMapComponentSet> edgeSets = pickedBrushEdges(m_levelMapViewport);
	const QVector<int> wholeBrushes = edgeSets.isEmpty() ? levelCsgReachedBrushIds(m_levelMapDocument) : QVector<int>();
	if (edgeSets.isEmpty() && wholeBrushes.isEmpty()) {
		statusBar()->showMessage(tr("Select brushes, or pick brush edges in Edge mode, to bevel."), 6000);
		return;
	}

	const QString settingsKey = QStringLiteral("levelBrushBevel");
	const QJsonObject last = QJsonDocument::fromJson(m_settings.shellLayoutState(settingsKey)).object();

	QDialog dialog(this);
	dialog.setObjectName(QStringLiteral("levelBevelBrushDialog"));
	dialog.setWindowTitle(tr("Bevel Brush"));
	dialog.setAccessibleName(dialog.windowTitle());
	auto* form = new QFormLayout(&dialog);
	form->setRowWrapPolicy(QFormLayout::WrapLongRows);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

	auto* distance = new QDoubleSpinBox(&dialog);
	distance->setObjectName(QStringLiteral("levelBevelDistance"));
	distance->setRange(0.25, 4096.0);
	distance->setDecimals(2);
	const double grid = m_levelMapViewport ? m_levelMapViewport->gridSize() : 8.0;
	distance->setSingleStep(std::max(1.0, grid > 0.0 ? grid * 0.5 : 4.0));
	distance->setValue(std::clamp(last.value(QStringLiteral("distance")).toDouble(8.0), 0.25, 4096.0));
	distance->setSuffix(tr(" units"));
	distance->setAccessibleName(tr("Bevel distance in map units"));
	distance->setToolTip(tr("Setback distance measured inward along each face from the bevelled edge."));

	auto* segments = new QSpinBox(&dialog);
	segments->setObjectName(QStringLiteral("levelBevelSegments"));
	segments->setRange(1, kLevelBrushBevelMaxSegments);
	segments->setValue(std::clamp(last.value(QStringLiteral("segments")).toInt(1), 1, kLevelBrushBevelMaxSegments));
	segments->setAccessibleName(tr("Bevel segments"));
	segments->setToolTip(tr("1 creates a flat chamfer; 2 to %1 create a rounded multi-facet bevel.").arg(kLevelBrushBevelMaxSegments));

	auto* corners = new QCheckBox(tr("Bevel corners where three or more bevelled edges meet"), &dialog);
	corners->setObjectName(QStringLiteral("levelBevelCorners"));
	corners->setChecked(last.value(QStringLiteral("corners")).toBool(false));
	corners->setAccessibleName(tr("Bevel corners"));
	corners->setToolTip(tr("Slices pointed corner tips flush with the adjacent bevel facets."));

	auto* material = new QLineEdit(&dialog);
	material->setObjectName(QStringLiteral("levelBevelMaterial"));
	material->setText(last.value(QStringLiteral("material")).toString());
	material->setPlaceholderText(tr("Inherit from adjacent faces"));
	material->setClearButtonEnabled(true);
	material->setAccessibleName(tr("Optional bevel material"));
	material->setToolTip(tr("Leave empty to inherit the adjacent face's material, or enter a texture/material name for the new bevel faces."));

	form->addRow(tr("Distance"), distance);
	form->addRow(tr("Segments"), segments);
	form->addRow(QString(), corners);
	form->addRow(tr("Material"), material);

	auto* note = new QLabel(&dialog);
	note->setObjectName(QStringLiteral("levelBevelNote"));
	note->setWordWrap(true);
	note->setTextFormat(Qt::PlainText);
	if (!edgeSets.isEmpty()) {
		int edgeCount = 0;
		for (const LevelMapComponentSet& set : edgeSets) {
			edgeCount += static_cast<int>(set.components.size());
		}
		note->setText(tr("Bevels %n picked edge(s)", nullptr, edgeCount) + QLatin1Char(' ')
			+ tr("on %n brush(es) in one undo step.", nullptr, static_cast<int>(edgeSets.size())));
	} else {
		note->setText(tr("Bevels all sharp edges of %n selected brush(es) in one undo step.", nullptr, static_cast<int>(wholeBrushes.size())));
	}
	form->addRow(note);

	auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	buttons->setObjectName(QStringLiteral("levelBevelButtons"));
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Bevel"));
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

	if (dialog.exec() != QDialog::Accepted) {
		return;
	}

	LevelBrushBevelRequest request;
	request.distance = distance->value();
	request.segments = segments->value();
	request.bevelCorners = corners->isChecked();
	request.material = material->text().trimmed();

	m_settings.setShellLayoutState(settingsKey,
		QJsonDocument(QJsonObject {
			{QStringLiteral("distance"), request.distance},
			{QStringLiteral("segments"), request.segments},
			{QStringLiteral("corners"), request.bevelCorners},
			{QStringLiteral("material"), request.material},
		})
			.toJson(QJsonDocument::Compact));

	LevelBrushBevelReport report;
	QString error;
	if (!bevelLevelMapBrushes(&m_levelMapDocument, wholeBrushes, edgeSets, request, &report, &error)) {
		statusBar()->showMessage(tr("Could not bevel brush: %1").arg(error), 8000);
		return;
	}
	{
		LevelLastOperation op;
		op.kind = LevelLastOperationKind::BevelBrushes;
		op.title = tr("Bevel Brushes");
		op.bevelWholeBrushes = wholeBrushes;
		op.bevelEdgeSets = edgeSets;
		op.bevel = request;
		recordLevelLastOperation(std::move(op));
	}
	recordActivity(tr("Brush bevelled"), tr("%n brush(es), +%1 faces", nullptr, report.brushesChanged).arg(report.facesAdded),
		QStringLiteral("level-map"), OperationState::Warning, tr("Unsaved map edit"));
	refreshLevelMapWorkbench();
	QString message = tr("Bevelled %n brush(es)", nullptr, report.brushesChanged) + QLatin1Char(' ')
		+ tr("(%1 edges, %2 corners, +%3 faces).").arg(report.edgesBevelled).arg(report.cornersBevelled).arg(report.facesAdded);
	if (!report.skipped.isEmpty()) {
		message += QLatin1Char(' ') + tr("%n left as it was: %1", nullptr, static_cast<int>(report.skipped.size())).arg(report.skipped.join(QStringLiteral("; ")));
	}
	statusBar()->showMessage(message, 8000);
}

} // namespace slopstudio
