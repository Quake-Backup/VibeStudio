#include "app/model_editor_dialog.h"
#include "app/model_material_slots_dialog.h"
#include "app/model_viewport.h"
#include "app/wrapping_action_button.h"
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <algorithm>

namespace slopstudio
{
void ModelEditorDialog::addMaterialSlotControls(QFormLayout *surface)
{
	m_materialSlot = new QComboBox;
	m_materialSlot->setObjectName("meshMaterialSlot");
	m_materialSlot->setLayoutDirection(Qt::LeftToRight);
	m_materialSlot->setAccessibleName(QCoreApplication::translate("SlopStudioModelEditor", "Material preview slot"));
	m_materialSlot->setAccessibleDescription(
		QCoreApplication::translate("SlopStudioModelEditor", "Choose which external slot this surface previews. This does not change the "
															 "saved material order. Assign Material edits this slot."));
	m_materialSlot->setToolTip(m_materialSlot->accessibleDescription());
	m_materialSlot->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_materialSlot->setMinimumContentsLength(16);
	surface->addRow(QCoreApplication::translate("SlopStudioModelEditor", "Preview slot"), m_materialSlot);
	m_manageMaterialSlots = new WrappingActionButton(QCoreApplication::translate("SlopStudioModelEditor", "Manage Material Slots…"), 2);
	m_manageMaterialSlots->setObjectName("manageMeshMaterialSlots");
	m_manageMaterialSlots->setAccessibleName(m_manageMaterialSlots->text());
	m_manageMaterialSlots->setAccessibleDescription(
		QCoreApplication::translate("SlopStudioModelEditor", "Add, replace, remove or reorder this surface's external material bindings."));
	m_manageMaterialSlots->setToolTip(m_manageMaterialSlots->accessibleDescription());
	surface->addRow(m_manageMaterialSlots);
	m_skinVariants = new QPushButton(QCoreApplication::translate("SlopStudioModelEditor", "Skin Variants…"));
	m_skinVariants->setObjectName("meshSkinVariants");
	m_skinVariants->setAccessibleName(m_skinVariants->text());
	m_skinVariants->setAccessibleDescription(QCoreApplication::translate(
		"SlopStudioModelEditor", "Name skins such as red and blue that give some surfaces other materials, and write their skin files."));
	m_skinVariants->setToolTip(m_skinVariants->accessibleDescription());
	surface->addRow(m_skinVariants);
	connect(m_skinVariants, &QPushButton::clicked, this, [this] { editSkinVariants(); });
	connect(m_materialSlot, &QComboBox::currentIndexChanged, this, [this](int slot) {
		if (m_refreshing || m_working || slot < 0 || m_document.mesh().surfaces.isEmpty())
			return;
		const auto &item = m_document.mesh().surfaces[m_document.selection().surface];
		m_previewMaterialSlots.insert(item.name, slot);
		m_material->setText(item.skinPaths.value(slot));
		m_materialFieldKey = m_document.revisionFingerprint() + '|' + QByteArray::number(m_document.selection().surface) + '|' +
							 QByteArray::number(slot);
		refreshMaterial();
	});
	connect(m_manageMaterialSlots, &QPushButton::clicked, this, [this] {
		if (m_working || !supportsModelMaterialSlots(m_document.mesh()))
			return;
		m_preview->finishEditTransform(false);
		m_preview->pause();
		const auto revision = m_document.revisionFingerprint();
		ModelMaterialSlotsDialog dialog(m_document.mesh(), m_document.selection(), this);
		if (dialog.exec() != QDialog::Accepted)
			return;
		if (revision != m_document.revisionFingerprint())
		{
			m_status->setText(QCoreApplication::translate(
				"SlopStudioModelEditor", "The model changed while reviewing material slots. Reopen Manage Material Slots."));
			return;
		}
		QString error;
		if (!applyEdit(dialog.edit(), &error))
			m_status->setText(error);
	});
}
QHash<int, int> ModelEditorDialog::materialPreviewSlots() const
{
	QHash<int, int> result;
	if (!supportsModelMaterialSlots(m_document.mesh()))
		return result;
	for (int i = 0; i < m_document.mesh().surfaces.size(); ++i)
	{
		const auto &surface = m_document.mesh().surfaces[i];
		if (!surface.skinPaths.isEmpty())
			result.insert(i, std::clamp(m_previewMaterialSlots.value(surface.name, 0), 0, int(surface.skinPaths.size()) - 1));
	}
	return result;
}
void ModelEditorDialog::refreshMaterialSlots()
{
	const auto &mesh = m_document.mesh();
	const bool external = supportsModelMaterialSlots(mesh);
	QHash<QString, int> retained;
	for (const auto &surface : mesh.surfaces)
		if (external && !surface.skinPaths.isEmpty())
			retained.insert(surface.name, std::clamp(m_previewMaterialSlots.value(surface.name, 0), 0, int(surface.skinPaths.size()) - 1));
	m_previewMaterialSlots = std::move(retained);
	const int surfaceIndex = m_document.selection().surface;
	if (surfaceIndex < 0 || surfaceIndex >= mesh.surfaces.size())
	{
		const QSignalBlocker block(m_materialSlot);
		m_materialSlot->clear();
		m_materialSlot->setEnabled(false);
		m_manageMaterialSlots->setEnabled(false);
		m_skinVariants->setEnabled(false);
		return;
	}
	const auto &surface = mesh.surfaces[surfaceIndex];
	const QSignalBlocker block(m_materialSlot);
	m_materialSlot->clear();
	if (!external)
		m_materialSlot->addItem(QCoreApplication::translate("SlopStudioModelEditor", "Embedded skins (Animation)"));
	else
		for (int i = 0; i < surface.skinPaths.size(); ++i)
		{
			// QComboBox's style can use the application's bidi paragraph direction
			// even with a left-to-right widget. Keep the technical ordinal first.
			m_materialSlot->addItem(QStringLiteral("\u200e%1: %2").arg(i).arg(surface.skinPaths[i]), i);
			m_materialSlot->setItemData(i, surface.skinPaths[i], Qt::ToolTipRole);
		}
	if (m_materialSlot->count() == 0)
		m_materialSlot->addItem(QCoreApplication::translate("SlopStudioModelEditor", "Unassigned"));
	const int slot = m_previewMaterialSlots.value(surface.name, 0);
	m_materialSlot->setCurrentIndex(slot);
	m_materialSlot->setEnabled(external && !surface.skinPaths.isEmpty());
	m_manageMaterialSlots->setEnabled(external);
	m_skinVariants->setEnabled(external);
	m_manageMaterialSlots->setAccessibleDescription(
		external ? QCoreApplication::translate("SlopStudioModelEditor",
											   "Add, replace, remove or reorder this surface's external material bindings.")
				 : QCoreApplication::translate("SlopStudioModelEditor", "Embedded MDL skins use the Animation inspector's skin controls."));
	m_manageMaterialSlots->setToolTip(m_manageMaterialSlots->accessibleDescription());
	// A path typed into the field stays while the user picks faces; another
	// surface, slot or edit shows that slot's path again.
	const auto fieldKey = m_document.revisionFingerprint() + '|' + QByteArray::number(m_document.selection().surface) + '|' +
						  QByteArray::number(slot);
	if (fieldKey != m_materialFieldKey)
	{
		m_materialFieldKey = fieldKey;
		m_material->setText(surface.skinPaths.value(slot));
	}
	m_material->setEnabled(external);
	m_assignMaterial->setEnabled(external);
	m_showMaterial->setEnabled(external && !surface.skinPaths.isEmpty());
	refreshShowInMaterials();
}
void ModelEditorDialog::refreshShowInMaterials()
{
	if (!m_showInMaterials)
		return;
	// Materials come from the open package; the surface must name one.
	const bool package = context && !context().packagePath.isEmpty();
	const bool named = m_showMaterial->isEnabled();
	m_showInMaterials->setEnabled(bool(showInMaterials) && package && named);
	m_showInMaterials->setAccessibleDescription(
		!package ? QCoreApplication::translate("SlopStudioModelEditor", "Open the package that holds the material first.")
		: !named ? QCoreApplication::translate("SlopStudioModelEditor", "This surface has no material slot to show.")
				 : QCoreApplication::translate("SlopStudioModelEditor",
											   "Open the surface's shader or material in the Materials workbench to edit its stages and maps."));
	m_showInMaterials->setToolTip(m_showInMaterials->accessibleDescription());
}
} // namespace slopstudio
