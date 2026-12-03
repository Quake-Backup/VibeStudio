#include "app/model_editor_dialog.h"
#include "app/wrapping_action_button.h"
#include "core/model_decode_issues.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>

#include <array>
#include <memory>

namespace slopstudio
{
namespace
{
QStringList findingNames()
{
	return {QCoreApplication::translate("SlopStudioModelEditor", "Duplicate faces"),
			QCoreApplication::translate("SlopStudioModelEditor", "Unused vertices"),
			QCoreApplication::translate("SlopStudioModelEditor", "Disconnected vertex fans"),
			QCoreApplication::translate("SlopStudioModelEditor", "Inconsistent winding"),
			QCoreApplication::translate("SlopStudioModelEditor", "Nonmanifold edges"),
			QCoreApplication::translate("SlopStudioModelEditor", "Boundary edges")};
}
QStringList findingDetails()
{
	return {QCoreApplication::translate("SlopStudioModelEditor",
										"Faces with the same three vertex indices, in any order. Repair keeps the lowest face index, "
										"including when a reversed copy was intentionally two-sided."),
			QCoreApplication::translate(
				"SlopStudioModelEditor",
				"Vertices used by no face. Repair removes their UVs and all animation samples; surviving attributes stay exact."),
			QCoreApplication::translate("SlopStudioModelEditor", "Face groups touching only at a vertex. Repair gives each disconnected "
																 "fan its own copy in every pose, preserving UVs, normals and seam marks."),
			QCoreApplication::translate("SlopStudioModelEditor",
										"Two faces traverse their shared edge in the same direction. Repair orients the whole surface from "
										"each component's lowest face. It preserves authored normals; use Recalculate Normals if needed. "
										"Remove duplicates and resolve nonmanifold edges first."),
			QCoreApplication::translate("SlopStudioModelEditor",
										"More than two faces share an indexed edge. Repair splits its endpoints into connected face fans, "
										"preserving existing two-face connections. It keeps every face, UV and animation sample, and can "
										"create open boundaries. Review the result before welding or exporting."),
			QCoreApplication::translate("SlopStudioModelEditor",
										"Edges belonging to one face. Open surfaces and indexed UV or normal seams commonly have "
										"boundaries. These are informational and are not closed automatically. To close a chosen hole, "
										"select an edge from it and use Geometry > Fill Boundary Loops.")};
}
QStringList repairNames()
{
	return {QCoreApplication::translate("SlopStudioModelEditor", "Remove Duplicate Faces"),
			QCoreApplication::translate("SlopStudioModelEditor", "Remove Unused Vertices"),
			QCoreApplication::translate("SlopStudioModelEditor", "Split Disconnected Fans"),
			QCoreApplication::translate("SlopStudioModelEditor", "Orient Faces"),
			QCoreApplication::translate("SlopStudioModelEditor", "Split Nonmanifold Edges")};
}
std::array<int, 6> counts(const ModelTopologyHealth &health)
{
	int duplicates = 0;
	for (const auto &group : health.duplicateFaces)
	{
		duplicates += int(group.size()) - 1;
	}
	return {duplicates,
			int(health.unusedVertices.size()),
			int(health.disconnectedFans.size()),
			int(health.windingEdges.size()),
			int(health.nonmanifoldEdges.size()),
			int(health.boundaryEdges.size())};
}
} // namespace

void ModelEditorDialog::addHealthControls(QFormLayout *form)
{
	m_healthInspect = new WrappingActionButton(QCoreApplication::translate("SlopStudioModelEditor", "Inspect Surface"), 2);
	m_healthInspect->setObjectName(QStringLiteral("inspectMeshTopology"));
	m_healthInspect->setToolTip(QCoreApplication::translate("SlopStudioModelEditor",
															"Inspect indexed topology on the active surface. Coincident seam copies "
															"remain separate. Inspection is cancellable and does not modify the source."));
	form->addRow(m_healthInspect);
	m_healthStatus = new QLabel;
	m_healthStatus->setObjectName(QStringLiteral("meshHealthStatus"));
	m_healthStatus->setTextFormat(Qt::PlainText);
	m_healthStatus->setWordWrap(true);
	m_healthStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_healthStatus->setMinimumWidth(0);
	m_healthStatus->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Surface topology health"));
	form->addRow(m_healthStatus);
	m_healthFinding = new QComboBox;
	m_healthFinding->setObjectName(QStringLiteral("meshHealthFinding"));
	m_healthFinding->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_healthFinding->setMinimumContentsLength(12);
	m_healthFinding->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Topology finding category"));
	m_healthFinding->setAccessibleDescription(QCoreApplication::translate(
		"SlopStudioModelEditor",
		"Choose a finding category to inspect its count, select the affected components, or repair the entire active surface."));
	m_healthFinding->addItems(findingNames());
	form->addRow(QCoreApplication::translate("SlopStudioModelEditor", "Findings"), m_healthFinding);
	m_healthDetail = new QLabel;
	m_healthDetail->setObjectName(QStringLiteral("meshHealthDetail"));
	m_healthDetail->setTextFormat(Qt::PlainText);
	m_healthDetail->setWordWrap(true);
	m_healthDetail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_healthDetail->setMinimumWidth(0);
	form->addRow(m_healthDetail);
	m_healthSelect = new WrappingActionButton(QCoreApplication::translate("SlopStudioModelEditor", "Select Findings"), 2);
	m_healthSelect->setObjectName(QStringLiteral("selectMeshHealthFinding"));
	m_healthSelect->setToolTip(QCoreApplication::translate(
		"SlopStudioModelEditor", "Select the affected faces, vertices, or edges in the component table and both previews."));
	form->addRow(m_healthSelect);
	m_healthRepair = new WrappingActionButton(QCoreApplication::translate("SlopStudioModelEditor", "Split Disconnected Fans"), 2);
	m_healthRepair->setObjectName(QStringLiteral("repairMeshHealthFinding"));
	m_healthRepair->setToolTip(QCoreApplication::translate(
		"SlopStudioModelEditor", "Repair every finding of this category on the active surface in one undo step. The current component "
								 "selection does not limit the repair. All animation poses are preserved."));
	form->addRow(m_healthRepair);
	for (auto *button : {m_healthInspect, m_healthSelect, m_healthRepair})
	{
		button->setAccessibleName(button->text());
		button->setAccessibleDescription(button->toolTip());
	}
	// The decode advisories and accepted omissions the source was imported
	// with (core/model_decode_issues.h); read-only, kept in the source.
	m_importIssues = new QLabel;
	m_importIssues->setObjectName(QStringLiteral("meshImportIssues"));
	m_importIssues->setTextFormat(Qt::PlainText);
	m_importIssues->setWordWrap(true);
	m_importIssues->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	m_importIssues->setMinimumWidth(0);
	m_importIssues->setFocusPolicy(Qt::TabFocus);
	m_importIssues->setTextInteractionFlags(Qt::TextSelectableByKeyboard | Qt::TextSelectableByMouse);
	m_importIssues->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Import issues"));
	form->addRow(QCoreApplication::translate("SlopStudioModelEditor", "Import"), m_importIssues);
	connect(m_healthInspect, &QPushButton::clicked, this, [this] {
		QString error;
		if (!inspectTopology(&error))
		{
			m_status->setText(error);
		}
	});
	connect(m_healthFinding, &QComboBox::currentIndexChanged, this, [this] { refreshHealth(); });
	connect(m_healthSelect, &QPushButton::clicked, this, [this] { selectHealthFinding(); });
	connect(m_healthRepair, &QPushButton::clicked, this, [this] { repairHealthFinding(); });
	addIntersectionControls(form);
}

bool ModelEditorDialog::inspectTopology(QString *error)
{
	const int surface = m_document.selection().surface;
	if (surface < 0 || surface >= m_document.mesh().surfaces.size())
	{
		return false;
	}
	auto health = std::make_shared<ModelTopologyHealth>();
	if (!performWork(
			QCoreApplication::translate("SlopStudioModelEditor", "Inspect Surface Topology"),
			[surface, health](ModelDocument &candidate, QString *failure, const ModelWorkControl &control) {
				return inspectModelTopology(candidate.mesh().surfaces[surface], health.get(), failure, control);
			},
			error))
	{
		return false;
	}
	m_health = std::move(*health);
	m_healthSurface = surface;
	m_healthRevision = m_document.revisionFingerprint();
	refreshSelection();
	return true;
}

void ModelEditorDialog::refreshHealth()
{
	if (!m_healthStatus)
	{
		return;
	}
	const bool current = m_healthSurface == m_document.selection().surface && m_healthRevision == m_document.revisionFingerprint() &&
						 !m_healthRevision.isEmpty();
	const auto total = counts(m_health);
	const auto names = findingNames();
	const QSignalBlocker block(m_healthFinding);
	for (int i = 0; i < names.size(); ++i)
	{
		m_healthFinding->setItemText(
			i, current ? QCoreApplication::translate("SlopStudioModelEditor", "%1 — %2").arg(names[i]).arg(total[i]) : names[i]);
	}
	const int category = m_healthFinding->currentIndex();
	const bool meshMode = m_selectionMode->currentIndex() < 3;
	m_healthInspect->setEnabled(meshMode);
	m_healthFinding->setEnabled(current && meshMode);
	m_healthSelect->setEnabled(current && meshMode && category >= 0 && total[category] > 0);
	const bool canRepair = category >= 0 && category < 5;
	m_healthRepair->setText(canRepair ? repairNames()[category] : QCoreApplication::translate("SlopStudioModelEditor", "Repair Surface"));
	m_healthRepair->setAccessibleName(m_healthRepair->text());
	m_healthRepair->setEnabled(current && meshMode && canRepair && total[category] > 0);
	m_healthDetail->setText(category >= 0 ? findingDetails()[category] : QString());
	m_healthDetail->setAccessibleName(m_healthDetail->text());
	m_healthStatus->setText(
		current ? QCoreApplication::translate("SlopStudioModelEditor", "%1 · %2\nRepair scope: entire active surface, all poses.",
											  "edge count, then face component count")
					  .arg(QCoreApplication::translate("SlopStudioModelEditor", "%Ln edge(s)", nullptr, int(m_health.edges.size())),
						   QCoreApplication::translate("SlopStudioModelEditor", "%Ln face component(s)", nullptr, int(m_health.faceComponents)))
				: QCoreApplication::translate("SlopStudioModelEditor", "Inspect the active surface to update topology findings."));
	m_healthStatus->setAccessibleDescription(m_healthStatus->text());
	if (m_importIssues)
	{
		const auto &mesh = m_document.mesh();
		QStringList names;
		for (const auto &surface : mesh.surfaces)
		{
			names << surface.name;
		}
		const auto lines = modelDecodeIssueLines(mesh.issues, names);
		m_importIssues->setText(lines.isEmpty() ? QCoreApplication::translate("SlopStudioModelEditor", "No decode issues were recorded.")
												: lines.join(QLatin1Char('\n')));
		m_importIssues->setAccessibleDescription(lines.isEmpty() ? m_importIssues->text()
																 : modelDecodeIssueSummary(mesh.issues));
	}
	refreshIntersections();
}

void ModelEditorDialog::selectHealthFinding()
{
	if (m_working || !m_healthSelect->isEnabled())
	{
		return;
	}
	ModelSelection selection;
	selection.surface = m_healthSurface;
	int mode = 0;
	switch (m_healthFinding->currentIndex())
	{
	case 0:
		mode = 0;
		for (const auto &group : m_health.duplicateFaces)
		{
			for (int face : group)
			{
				selection.faces.insert(face);
			}
		}
		break;
	case 1:
		mode = 1;
		selection.vertices = QSet<int>(m_health.unusedVertices.begin(), m_health.unusedVertices.end());
		break;
	case 2:
		mode = 1;
		for (const auto &fan : m_health.disconnectedFans)
		{
			selection.vertices.insert(fan.vertex);
		}
		break;
	case 3:
		mode = 2;
		selection.edges = QSet<ModelEdge>(m_health.windingEdges.begin(), m_health.windingEdges.end());
		break;
	case 4:
		mode = 2;
		selection.edges = QSet<ModelEdge>(m_health.nonmanifoldEdges.begin(), m_health.nonmanifoldEdges.end());
		break;
	case 5:
		mode = 2;
		selection.edges = QSet<ModelEdge>(m_health.boundaryEdges.begin(), m_health.boundaryEdges.end());
		break;
	default:
		return;
	}
	{
		const QSignalBlocker blocker(m_selectionMode);
		m_selectionMode->setCurrentIndex(mode);
	}
	m_document.setSelection(selection);
	refresh();
}

void ModelEditorDialog::repairHealthFinding()
{
	if (m_working || !m_healthRepair->isEnabled())
	{
		return;
	}
	constexpr std::array operations{ModelEditKind::RemoveDuplicateFaces, ModelEditKind::RemoveUnusedVertices,
									ModelEditKind::SplitDisconnectedFans, ModelEditKind::OrientFaces, ModelEditKind::SplitNonmanifoldEdges};
	const int index = m_healthFinding->currentIndex();
	if (index < 0 || index >= int(operations.size()))
	{
		return;
	}
	ModelEdit edit;
	edit.kind = operations[size_t(index)];
	edit.selection = m_document.selection();
	QString error;
	if (!applyEdit(edit, &error))
	{
		m_status->setText(error);
		return;
	}
	// The applied edit remains committed if the subsequent read-only scan is cancelled.
	if (!inspectTopology(&error))
	{
		m_status->setText(error);
	}
}
} // namespace slopstudio
