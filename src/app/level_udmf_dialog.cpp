#include "app/level_udmf_dialog.h"
#include "core/studio_settings.h"
#include <QAbstractTableModel>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableView>
#include <QThread>
#include <QVBoxLayout>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <exception>

namespace slopstudio {
namespace {
QString text(const char* value) { return QCoreApplication::translate("LevelUdmfDialog", value); }
QString udmfNumberLiteral(double value)
{
	if (std::abs(value) < 1e-12) {
		value = 0.0;
	}
	return QString::number(value, 'g', 12);
}
bool sectorCentreXY(const LevelMapDocument& document, int sectorId, double* cx, double* cy)
{
	double minX = 0.0, maxX = 0.0, minY = 0.0, maxY = 0.0;
	bool any = false;
	QHash<int, const LevelMapDoomVertex*> vertices;
	for (const auto& v : document.doomVertices) {
		vertices.insert(v.id, &v);
	}
	QHash<int, const LevelMapDoomSidedef*> sidedefs;
	for (const auto& s : document.doomSidedefs) {
		sidedefs.insert(s.id, &s);
	}
	const auto include = [&](const LevelMapDoomVertex* v) {
		if (!v || !std::isfinite(v->x) || !std::isfinite(v->y)) {
			return;
		}
		if (!any) {
			minX = maxX = v->x;
			minY = maxY = v->y;
			any = true;
		} else {
			minX = std::min(minX, v->x);
			maxX = std::max(maxX, v->x);
			minY = std::min(minY, v->y);
			maxY = std::max(maxY, v->y);
		}
	};
	for (const auto& line : document.doomLinedefs) {
		const auto* front = sidedefs.value(line.frontSidedef, nullptr);
		const auto* back = sidedefs.value(line.backSidedef, nullptr);
		if ((front && front->sector == sectorId) || (back && back->sector == sectorId)) {
			include(vertices.value(line.startVertex, nullptr));
			include(vertices.value(line.endVertex, nullptr));
		}
	}
	if (!any) {
		return false;
	}
	*cx = 0.5 * (minX + maxX);
	*cy = 0.5 * (minY + maxY);
	return true;
}
} // namespace
class UdmfPropertyModel final : public QAbstractTableModel {
  public:
	using QAbstractTableModel::QAbstractTableModel;
	QString object;
	const QVector<LevelUdmfProperty>* properties = nullptr;
	QMap<QString, LevelUdmfPropertyEdit> pending;
	QStringList added;
	int rowCount(const QModelIndex& parent = {}) const override {
		return parent.isValid() ? 0 : int((properties ? properties->size() : 0) + added.size());
	}
	int columnCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : 3; }
	QString key(int row) const {
		return properties && row < properties->size() ? properties->at(row).name : added.value(row - (properties ? properties->size() : 0));
	}
	QString literal(int row) const {
		const auto k = key(row);
		if (pending.contains(k)) {
			return pending[k].literal;
		}
		return properties && row < properties->size() ? properties->at(row).literal : QString();
	}
	QVariant data(const QModelIndex& index, int role) const override {
		if (!index.isValid() || (role != Qt::DisplayRole && role != Qt::AccessibleTextRole && role != Qt::ToolTipRole)) {
			return {};
		}
		const auto k = key(index.row());
		if (index.column() == 0) {
			return k;
		}
		if (index.column() == 1) {
			return literal(index.row());
		}
		if (!pending.contains(k)) {
			return {};
		}
		return pending[k].remove ? text(QT_TRANSLATE_NOOP("LevelUdmfDialog", "Remove")) : text(QT_TRANSLATE_NOOP("LevelUdmfDialog", "Set"));
	}
	QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
		if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
			return {};
		}
		return section == 0	  ? text(QT_TRANSLATE_NOOP("LevelUdmfDialog", "Property"))
			   : section == 1 ? text(QT_TRANSLATE_NOOP("LevelUdmfDialog", "Literal value"))
							  : text(QT_TRANSLATE_NOOP("LevelUdmfDialog", "Change"));
	}
	void reset(const QString& selector, const QVector<LevelUdmfProperty>* props) {
		beginResetModel();
		object = selector;
		properties = props;
		pending.clear();
		added.clear();
		endResetModel();
	}
	void stage(const QString& key, const QString& literal, bool remove) {
		bool exists = added.contains(key);
		if (properties) {
			for (const auto& p : *properties) {
				if (p.name == key) {
					exists = true;
					break;
				}
			}
		}
		beginResetModel();
		if (!exists) {
			added << key;
		}
		pending[key] = {object, key, literal, remove};
		endResetModel();
	}
};
struct UdmfEditTask {
	std::atomic_bool cancel{false};
	LevelMapDocument candidate;
	QString error;
	bool succeeded = false;
};
LevelUdmfDialog::LevelUdmfDialog(const LevelMapDocument& document, QWidget* parent) : QDialog(parent), m_source(document) {
	setObjectName(QStringLiteral("levelUdmfDialog"));
	setWindowTitle(tr("UDMF Properties"));
	setAccessibleName(windowTitle());
	setAccessibleDescription(tr("Edit native and extension properties of the selected text map. Changes form one undo step."));
	resize(720, 600);
	auto* layout = new QVBoxLayout(this);
	m_controls = new QWidget(this);
	auto* contents = new QVBoxLayout(m_controls);
	contents->setContentsMargins(0, 0, 0, 0);
	auto* objectRow = new QHBoxLayout;
	auto* objectLabel = new QLabel(tr("&Object"));
	m_object = new QLineEdit;
	m_object->setObjectName(QStringLiteral("udmfObject"));
	m_object->setAccessibleName(tr("UDMF object"));
	m_object->setToolTip(tr("global or a block selector such as vertex:0, linedef:0, sidedef:0, sector:0 or thing:0. Extension blocks use "
							"the same type:index form."));
	objectLabel->setBuddy(m_object);
	objectRow->addWidget(objectLabel);
	objectRow->addWidget(m_object, 1);
	auto* load = new QPushButton(tr("&Load"));
	load->setObjectName(QStringLiteral("udmfLoad"));
	objectRow->addWidget(load);
	contents->addLayout(objectRow);

	m_tabs = new QTabWidget;
	m_tabs->setObjectName(QStringLiteral("udmfTabs"));
	auto* propsPage = new QWidget;
	auto* propsLayout = new QVBoxLayout(propsPage);
	propsLayout->setContentsMargins(6, 6, 6, 6);

	m_model = new UdmfPropertyModel(this);
	m_table = new QTableView;
	m_table->setObjectName(QStringLiteral("udmfProperties"));
	m_table->setAccessibleName(tr("UDMF properties and pending changes"));
	m_table->setModel(m_model);
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::SingleSelection);
	m_table->setWordWrap(false);
	m_table->verticalHeader()->setVisible(false);
	m_table->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 12);
	m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
	m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
	m_table->horizontalHeader()->resizeSection(
		0,
		std::max(fontMetrics().horizontalAdvance(tr("Property")), fontMetrics().horizontalAdvance(QStringLiteral("textureceiling"))) + 32);
	m_table->horizontalHeader()->resizeSection(2, fontMetrics().horizontalAdvance(tr("Change")) + 32);
	propsLayout->addWidget(m_table, 1);
	auto* form = new QFormLayout;
	m_key = new QLineEdit;
	m_key->setMaxLength(128);
	m_key->setObjectName(QStringLiteral("udmfKey"));
	m_key->setAccessibleName(tr("Property name"));
	form->addRow(tr("&Property"), m_key);
	m_literal = new QPlainTextEdit;
	m_literal->setObjectName(QStringLiteral("udmfLiteral"));
	m_literal->setAccessibleName(tr("UDMF literal value"));
	m_literal->setAccessibleDescription(
		tr("One number, true, false, keyword or quoted string. Keep quotes around texture names and other strings."));
	m_literal->setMaximumHeight(fontMetrics().lineSpacing() * 4 + 16);
	form->addRow(tr("&Value"), m_literal);
	propsLayout->addLayout(form);
	auto* editRow = new QHBoxLayout;
	auto* set = new QPushButton(tr("&Set Property"));
	set->setObjectName(QStringLiteral("udmfSet"));
	auto* remove = new QPushButton(tr("&Remove Property"));
	remove->setObjectName(QStringLiteral("udmfRemove"));
	auto* reset = new QPushButton(tr("Reset Changes"));
	reset->setObjectName(QStringLiteral("udmfReset"));
	editRow->addWidget(set);
	editRow->addWidget(remove);
	editRow->addStretch();
	editRow->addWidget(reset);
	propsLayout->addLayout(editRow);
	m_tabs->addTab(propsPage, tr("Properties"));

	// Visual sector surface, flat alignment, and slope authoring tab.
	m_sectorTab = new QWidget;
	m_sectorTab->setObjectName(QStringLiteral("udmfSectorTab"));
	auto* sectorLayout = new QVBoxLayout(m_sectorTab);
	sectorLayout->setContentsMargins(6, 6, 6, 6);
	sectorLayout->setSpacing(6);

	auto* heightsGroup = new QGroupBox(tr("Heights & Light"));
	auto* heightsGrid = new QGridLayout(heightsGroup);
	m_floorHeight = new QSpinBox;
	m_floorHeight->setObjectName(QStringLiteral("udmfSectorFloorHeight"));
	m_floorHeight->setRange(-32768, 32767);
	m_floorHeight->setAccessibleName(tr("Sector floor height"));
	m_ceilingHeight = new QSpinBox;
	m_ceilingHeight->setObjectName(QStringLiteral("udmfSectorCeilingHeight"));
	m_ceilingHeight->setRange(-32768, 32767);
	m_ceilingHeight->setAccessibleName(tr("Sector ceiling height"));
	m_lightLevel = new QSpinBox;
	m_lightLevel->setObjectName(QStringLiteral("udmfSectorLightLevel"));
	m_lightLevel->setRange(0, 255);
	m_lightLevel->setAccessibleName(tr("Sector light level"));
	auto* stageHeightsButton = new QPushButton(tr("Stage Heights"));
	stageHeightsButton->setObjectName(QStringLiteral("udmfStageHeights"));
	heightsGrid->addWidget(new QLabel(tr("Floor")), 0, 0);
	heightsGrid->addWidget(m_floorHeight, 0, 1);
	heightsGrid->addWidget(new QLabel(tr("Ceiling")), 0, 2);
	heightsGrid->addWidget(m_ceilingHeight, 0, 3);
	heightsGrid->addWidget(new QLabel(tr("Light")), 0, 4);
	heightsGrid->addWidget(m_lightLevel, 0, 5);
	heightsGrid->addWidget(stageHeightsButton, 0, 6);
	sectorLayout->addWidget(heightsGroup);

	auto* flatGroup = new QGroupBox(tr("Flat Alignment"));
	auto* flatGrid = new QGridLayout(flatGroup);
	m_flatTarget = new QComboBox;
	m_flatTarget->setObjectName(QStringLiteral("udmfFlatTarget"));
	m_flatTarget->setAccessibleName(tr("Flat alignment surface"));
	m_flatTarget->addItems({tr("Floor"), tr("Ceiling")});
	const auto makeDouble = [](const QString& objectName, const QString& accessible, double low, double high, int decimals, double value) {
		auto* spin = new QDoubleSpinBox;
		spin->setObjectName(objectName);
		spin->setAccessibleName(accessible);
		spin->setRange(low, high);
		spin->setDecimals(decimals);
		spin->setValue(value);
		return spin;
	};
	m_flatPanX = makeDouble(QStringLiteral("udmfFlatPanX"), tr("Flat X panning"), -65536.0, 65536.0, 3, 0.0);
	m_flatPanY = makeDouble(QStringLiteral("udmfFlatPanY"), tr("Flat Y panning"), -65536.0, 65536.0, 3, 0.0);
	m_flatScaleX = makeDouble(QStringLiteral("udmfFlatScaleX"), tr("Flat X scale"), -100.0, 100.0, 4, 1.0);
	m_flatScaleY = makeDouble(QStringLiteral("udmfFlatScaleY"), tr("Flat Y scale"), -100.0, 100.0, 4, 1.0);
	m_flatRotation = makeDouble(QStringLiteral("udmfFlatRotation"), tr("Flat rotation degrees"), -360.0, 360.0, 2, 0.0);
	m_flatRotation->setSuffix(QStringLiteral("°"));
	auto* stageFlatButton = new QPushButton(tr("Stage Flat"));
	stageFlatButton->setObjectName(QStringLiteral("udmfStageFlat"));
	flatGrid->addWidget(new QLabel(tr("Surface")), 0, 0);
	flatGrid->addWidget(m_flatTarget, 0, 1);
	flatGrid->addWidget(new QLabel(tr("Pan X")), 0, 2);
	flatGrid->addWidget(m_flatPanX, 0, 3);
	flatGrid->addWidget(new QLabel(tr("Pan Y")), 0, 4);
	flatGrid->addWidget(m_flatPanY, 0, 5);
	flatGrid->addWidget(new QLabel(tr("Scale X")), 1, 0);
	flatGrid->addWidget(m_flatScaleX, 1, 1);
	flatGrid->addWidget(new QLabel(tr("Scale Y")), 1, 2);
	flatGrid->addWidget(m_flatScaleY, 1, 3);
	flatGrid->addWidget(new QLabel(tr("Rotation")), 1, 4);
	flatGrid->addWidget(m_flatRotation, 1, 5);
	flatGrid->addWidget(stageFlatButton, 1, 6);
	sectorLayout->addWidget(flatGroup);

	auto* slopeGroup = new QGroupBox(tr("Slope Plane (floorplane / ceilingplane)"));
	auto* slopeGrid = new QGridLayout(slopeGroup);
	m_slopeTarget = new QComboBox;
	m_slopeTarget->setObjectName(QStringLiteral("udmfSlopeTarget"));
	m_slopeTarget->setAccessibleName(tr("Slope target surface"));
	m_slopeTarget->addItems({tr("Floor"), tr("Ceiling")});
	m_slopePitch = makeDouble(QStringLiteral("udmfSlopePitch"), tr("Slope pitch degrees"), -85.0, 85.0, 2, 0.0);
	m_slopePitch->setSuffix(QStringLiteral("°"));
	m_slopeDirection = makeDouble(QStringLiteral("udmfSlopeDirection"), tr("Slope direction degrees"), 0.0, 360.0, 2, 0.0);
	m_slopeDirection->setSuffix(QStringLiteral("°"));
	m_slopePivotX = makeDouble(QStringLiteral("udmfSlopePivotX"), tr("Slope pivot X"), -1000000.0, 1000000.0, 3, 0.0);
	m_slopePivotY = makeDouble(QStringLiteral("udmfSlopePivotY"), tr("Slope pivot Y"), -1000000.0, 1000000.0, 3, 0.0);
	m_slopePivotZ = makeDouble(QStringLiteral("udmfSlopePivotZ"), tr("Slope pivot Z"), -1000000.0, 1000000.0, 3, 0.0);
	auto* stageSlopeButton = new QPushButton(tr("Stage Slope"));
	stageSlopeButton->setObjectName(QStringLiteral("udmfStageSlope"));
	auto* flattenSlopeButton = new QPushButton(tr("Flatten"));
	flattenSlopeButton->setObjectName(QStringLiteral("udmfFlattenSlope"));
	slopeGrid->addWidget(new QLabel(tr("Surface")), 0, 0);
	slopeGrid->addWidget(m_slopeTarget, 0, 1);
	slopeGrid->addWidget(new QLabel(tr("Pitch")), 0, 2);
	slopeGrid->addWidget(m_slopePitch, 0, 3);
	slopeGrid->addWidget(new QLabel(tr("Direction")), 0, 4);
	slopeGrid->addWidget(m_slopeDirection, 0, 5);
	slopeGrid->addWidget(new QLabel(tr("Pivot X")), 1, 0);
	slopeGrid->addWidget(m_slopePivotX, 1, 1);
	slopeGrid->addWidget(new QLabel(tr("Pivot Y")), 1, 2);
	slopeGrid->addWidget(m_slopePivotY, 1, 3);
	slopeGrid->addWidget(new QLabel(tr("Pivot Z")), 1, 4);
	slopeGrid->addWidget(m_slopePivotZ, 1, 5);
	auto* slopeActions = new QHBoxLayout;
	slopeActions->addWidget(stageSlopeButton);
	slopeActions->addWidget(flattenSlopeButton);
	slopeActions->addStretch();
	slopeGrid->addLayout(slopeActions, 2, 0, 1, 6);
	sectorLayout->addWidget(slopeGroup);
	sectorLayout->addStretch(1);
	m_tabs->addTab(m_sectorTab, tr("Surface & Slopes"));
	contents->addWidget(m_tabs, 1);

	layout->addWidget(m_controls, 1);
	m_status = new QLabel;
	m_status->setWordWrap(true);
	m_status->setObjectName(QStringLiteral("udmfStatus"));
	m_status->setAccessibleName(tr("UDMF edit status"));
	layout->addWidget(m_status);
	m_progress = new QProgressBar;
	m_progress->setAccessibleName(tr("UDMF validation progress"));
	m_progress->setTextVisible(false);
	m_progress->setRange(0, StudioSettings().accessibilityPreferences().reducedMotion ? 1 : 0);
	m_progress->hide();
	layout->addWidget(m_progress);
	m_buttons = new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Cancel);
	m_buttons->button(QDialogButtonBox::Apply)->setObjectName(QStringLiteral("udmfApply"));
	m_buttons->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("udmfCancel"));
	layout->addWidget(m_buttons);
	connect(load, &QPushButton::clicked, this, [this] { loadObject(); });
	connect(m_object, &QLineEdit::returnPressed, this, [this] { loadObject(); });
	connect(set, &QPushButton::clicked, this, [this] { stage(false); });
	connect(remove, &QPushButton::clicked, this, [this] { stage(true); });
	connect(reset, &QPushButton::clicked, this, [this] {
		m_model->reset(m_model->object, m_model->properties);
		loadObject();
	});
	connect(m_flatTarget, &QComboBox::currentIndexChanged, this, [this] { loadFlatVisualFields(); });
	connect(m_slopeTarget, &QComboBox::currentIndexChanged, this, [this] { loadSlopeVisualFields(); });
	connect(stageHeightsButton, &QPushButton::clicked, this, [this] { stageSectorHeights(); });
	connect(stageFlatButton, &QPushButton::clicked, this, [this] { stageFlatAlignment(); });
	connect(stageSlopeButton, &QPushButton::clicked, this, [this] { stageSlopePlane(false); });
	connect(flattenSlopeButton, &QPushButton::clicked, this, [this] { stageSlopePlane(true); });
	connect(m_buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this] { apply(); });
	connect(m_buttons, &QDialogButtonBox::rejected, this, &LevelUdmfDialog::reject);
	connect(m_table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex& index) {
		if (index.isValid()) {
			m_key->setText(m_model->key(index.row()));
			m_literal->setPlainText(m_model->literal(index.row()));
		}
	});
	m_object->setText(document.selectedObjectId < 0 || document.selectionKind == LevelMapSelectionKind::None
						  ? QStringLiteral("global")
						  : levelMapSelectionRefId({document.selectionKind, document.selectedObjectId}));
	loadObject();
	m_object->setFocus();
}
void LevelUdmfDialog::setApplyHandler(std::function<bool(const LevelMapDocument&, QString*)> handler) { m_apply = std::move(handler); }
void LevelUdmfDialog::loadObject() {
	if (!m_model->pending.isEmpty()) {
		m_status->setText(tr("Apply or reset pending changes before loading another object."));
		return;
	}
	const auto selector = m_object->text().trimmed().toLower();
	const QVector<LevelUdmfProperty>* props = nullptr;
	int sectorId = -1;
	if (m_source.doomUdmf) {
		if (selector == QStringLiteral("global")) {
			props = &m_source.doomUdmf->globals;
		} else {
			for (const auto& block : m_source.doomUdmf->blocks) {
				if (block.selector() == selector) {
					props = &block.properties;
					if (block.type == QLatin1String("sector")) {
						sectorId = block.index;
					}
					break;
				}
			}
		}
	}
	if (!props) {
		m_status->setText(tr("UDMF object '%1' was not found.").arg(selector));
		return;
	}
	m_model->reset(selector, props);
	m_loadedSectorId = sectorId;
	if (m_tabs) {
		const bool isSector = sectorId >= 0;
		m_tabs->setTabEnabled(1, isSector);
		if (!isSector) {
			m_tabs->setCurrentIndex(0);
		}
	}
	if (sectorId >= 0) {
		loadSectorVisualFields(sectorId);
	}
	m_key->clear();
	m_literal->clear();
	m_status->setText(
		tr("%1 · namespace %2 · %3 properties").arg(selector, m_source.doomUdmf->nameSpace).arg(locale().toString(props->size())));
	m_buttons->button(QDialogButtonBox::Apply)->setEnabled(false);
}
void LevelUdmfDialog::loadSectorVisualFields(int sectorId) {
	if (sectorId < 0 || !m_model->properties) {
		return;
	}
	const auto readDouble = [&](const QString& key, double fallback) {
		if (m_model->pending.contains(key)) {
			const auto& edit = m_model->pending[key];
			if (edit.remove) {
				return fallback;
			}
			bool ok = false;
			const double v = edit.literal.trimmed().toDouble(&ok);
			return ok && std::isfinite(v) ? v : fallback;
		}
		for (const auto& prop : *m_model->properties) {
			if (prop.name == key && prop.kind == LevelUdmfValueKind::Number && prop.value.isDouble()) {
				return prop.value.toDouble();
			}
		}
		return fallback;
	};
	int floorH = 0, ceilH = 128, light = 160;
	for (const auto& sector : m_source.doomSectors) {
		if (sector.id == sectorId) {
			floorH = sector.floorHeight;
			ceilH = sector.ceilingHeight;
			light = sector.lightLevel;
			break;
		}
	}
	const QSignalBlocker b1(m_floorHeight), b2(m_ceilingHeight), b3(m_lightLevel);
	m_floorHeight->setValue(static_cast<int>(std::llround(readDouble(QStringLiteral("heightfloor"), floorH))));
	m_ceilingHeight->setValue(static_cast<int>(std::llround(readDouble(QStringLiteral("heightceiling"), ceilH))));
	m_lightLevel->setValue(std::clamp(static_cast<int>(std::llround(readDouble(QStringLiteral("lightlevel"), light))), 0, 255));
	loadFlatVisualFields();
	loadSlopeVisualFields();
}
void LevelUdmfDialog::loadFlatVisualFields() {
	if (m_loadedSectorId < 0 || !m_model->properties) {
		return;
	}
	const bool ceiling = m_flatTarget && m_flatTarget->currentIndex() == 1;
	const QString suffix = ceiling ? QStringLiteral("ceiling") : QStringLiteral("floor");
	const auto readDouble = [&](const QString& key, double fallback) {
		if (m_model->pending.contains(key)) {
			const auto& edit = m_model->pending[key];
			if (edit.remove) { return fallback; }
			bool ok = false;
			const double v = edit.literal.trimmed().toDouble(&ok);
			return ok && std::isfinite(v) ? v : fallback;
		}
		for (const auto& prop : *m_model->properties) {
			if (prop.name == key && prop.kind == LevelUdmfValueKind::Number && prop.value.isDouble()) {
				return prop.value.toDouble();
			}
		}
		return fallback;
	};
	const QSignalBlocker b1(m_flatPanX), b2(m_flatPanY), b3(m_flatScaleX), b4(m_flatScaleY), b5(m_flatRotation);
	m_flatPanX->setValue(readDouble(QStringLiteral("xpanning") + suffix, 0.0));
	m_flatPanY->setValue(readDouble(QStringLiteral("ypanning") + suffix, 0.0));
	m_flatScaleX->setValue(readDouble(QStringLiteral("xscale") + suffix, 1.0));
	m_flatScaleY->setValue(readDouble(QStringLiteral("yscale") + suffix, 1.0));
	m_flatRotation->setValue(readDouble(QStringLiteral("rotation") + suffix, 0.0));
}
void LevelUdmfDialog::loadSlopeVisualFields() {
	if (m_loadedSectorId < 0 || !m_model->properties) {
		return;
	}
	const bool ceiling = m_slopeTarget && m_slopeTarget->currentIndex() == 1;
	const QString prefix = ceiling ? QStringLiteral("ceilingplane_") : QStringLiteral("floorplane_");
	double cx = 0.0, cy = 0.0;
	sectorCentreXY(m_source, m_loadedSectorId, &cx, &cy);
	const double fallbackZ = ceiling ? m_ceilingHeight->value() : m_floorHeight->value();
	const auto readOpt = [&](const QString& key, double* out) {
		if (m_model->pending.contains(key)) {
			const auto& edit = m_model->pending[key];
			if (edit.remove) { return false; }
			bool ok = false;
			const double v = edit.literal.trimmed().toDouble(&ok);
			if (ok && std::isfinite(v)) { *out = v; return true; }
			return false;
		}
		for (const auto& prop : *m_model->properties) {
			if (prop.name == key && prop.kind == LevelUdmfValueKind::Number && prop.value.isDouble()) {
				*out = prop.value.toDouble();
				return true;
			}
		}
		return false;
	};
	double a = 0, b = 0, c = 0, d = 0;
	double pitch = 0.0, dir = 0.0, pz = fallbackZ;
	if (readOpt(prefix + QLatin1Char('a'), &a) && readOpt(prefix + QLatin1Char('b'), &b)
		&& readOpt(prefix + QLatin1Char('c'), &c) && readOpt(prefix + QLatin1Char('d'), &d)) {
		decomposeLevelUdmfSlopePlane(a, b, c, d, cx, cy, ceiling, &pitch, &dir, &pz);
	}
	const QSignalBlocker b1(m_slopePitch), b2(m_slopeDirection), b3(m_slopePivotX), b4(m_slopePivotY), b5(m_slopePivotZ);
	m_slopePitch->setValue(pitch);
	m_slopeDirection->setValue(dir);
	m_slopePivotX->setValue(cx);
	m_slopePivotY->setValue(cy);
	m_slopePivotZ->setValue(pz);
}
void LevelUdmfDialog::stageEdit(const QString& key, const QString& literal, bool remove) {
	if (!m_model->properties || key.isEmpty() || literal.size() > 1024 * 1024 || m_model->pending.size() >= 4096) {
		m_status->setText(tr("Provide a property name. Edits are limited to 4,096 properties and 1 MiB per value."));
		return;
	}
	m_model->stage(key, literal, remove);
	m_status->setText(tr("%1 pending changes. Apply validates the map and records one undo step; rebuild nodes after saving.")
						  .arg(locale().toString(m_model->pending.size())));
	m_buttons->button(QDialogButtonBox::Apply)->setEnabled(true);
}
void LevelUdmfDialog::stageSectorHeights() {
	if (m_loadedSectorId < 0) { return; }
	stageEdit(QStringLiteral("heightfloor"), QString::number(m_floorHeight->value()), false);
	stageEdit(QStringLiteral("heightceiling"), QString::number(m_ceilingHeight->value()), false);
	stageEdit(QStringLiteral("lightlevel"), QString::number(m_lightLevel->value()), false);
}
void LevelUdmfDialog::stageFlatAlignment() {
	if (m_loadedSectorId < 0) { return; }
	const QString suffix = m_flatTarget->currentIndex() == 1 ? QStringLiteral("ceiling") : QStringLiteral("floor");
	stageEdit(QStringLiteral("xpanning") + suffix, udmfNumberLiteral(m_flatPanX->value()), false);
	stageEdit(QStringLiteral("ypanning") + suffix, udmfNumberLiteral(m_flatPanY->value()), false);
	stageEdit(QStringLiteral("xscale") + suffix, udmfNumberLiteral(m_flatScaleX->value()), false);
	stageEdit(QStringLiteral("yscale") + suffix, udmfNumberLiteral(m_flatScaleY->value()), false);
	stageEdit(QStringLiteral("rotation") + suffix, udmfNumberLiteral(m_flatRotation->value()), false);
}
void LevelUdmfDialog::stageSlopePlane(bool flatten) {
	if (m_loadedSectorId < 0) { return; }
	const bool ceiling = m_slopeTarget->currentIndex() == 1;
	const QString prefix = ceiling ? QStringLiteral("ceilingplane_") : QStringLiteral("floorplane_");
	if (flatten) {
		for (const char axis : {'a', 'b', 'c', 'd'}) {
			stageEdit(prefix + QLatin1Char(axis), QString(), true);
		}
		loadSlopeVisualFields();
		return;
	}
	const LevelUdmfSlopePlane plane = computeLevelUdmfSlopePlane(
		m_slopePitch->value(), m_slopeDirection->value(),
		m_slopePivotX->value(), m_slopePivotY->value(), m_slopePivotZ->value(), ceiling);
	if (!plane.valid) {
		m_status->setText(tr("Enter finite slope pitch, direction and pivot coordinates."));
		return;
	}
	stageEdit(prefix + QLatin1Char('a'), udmfNumberLiteral(plane.a), false);
	stageEdit(prefix + QLatin1Char('b'), udmfNumberLiteral(plane.b), false);
	stageEdit(prefix + QLatin1Char('c'), udmfNumberLiteral(plane.c), false);
	stageEdit(prefix + QLatin1Char('d'), udmfNumberLiteral(plane.d), false);
}
void LevelUdmfDialog::stage(bool remove) {
	if (!m_model->properties) {
		return;
	}
	const auto key = m_key->text().trimmed().toLower();
	if (key.isEmpty() || m_literal->toPlainText().size() > 1024 * 1024 || m_model->pending.size() >= 4096) {
		m_status->setText(tr("Provide a property name. Edits are limited to 4,096 properties and 1 MiB per value."));
		return;
	}
	stageEdit(key, m_literal->toPlainText(), remove);
}
void LevelUdmfDialog::setBusy(bool busy) {
	m_controls->setEnabled(!busy);
	m_progress->setVisible(busy);
	m_buttons->button(QDialogButtonBox::Apply)->setEnabled(!busy && !m_model->pending.isEmpty());
}
void LevelUdmfDialog::apply() {
	if (m_task || m_model->pending.isEmpty()) {
		return;
	}
	const auto state = std::make_shared<UdmfEditTask>();
	state->candidate = m_source;
	m_task = state;
	QVector<LevelUdmfPropertyEdit> edits;
	for (const auto& edit : m_model->pending) {
		edits << edit;
	}
	setBusy(true);
	m_status->setText(tr("Validating UDMF changes…"));
	auto* worker = QThread::create([state, edits] {
		try {
			state->succeeded =
				editLevelMapUdmfProperties(&state->candidate, edits, &state->error, [state] { return state->cancel.load(); });
		} catch (const std::exception&) {
			state->error = text(QT_TRANSLATE_NOOP("LevelUdmfDialog", "UDMF validation failed. The map was not changed."));
		}
	});
	connect(worker, &QThread::finished, worker, &QObject::deleteLater);
	connect(worker, &QThread::finished, this, [this, state] {
		m_task.reset();
		setBusy(false);
		if (state->cancel) {
			QDialog::reject();
			return;
		}
		if (!state->succeeded) {
			m_status->setText(state->error);
			return;
		}
		QString error;
		if (m_apply && !m_apply(state->candidate, &error)) {
			m_status->setText(error);
			return;
		}
		accept();
	});
	worker->start();
}
void LevelUdmfDialog::reject() {
	if (m_task) {
		m_task->cancel = true;
		m_status->setText(tr("Cancelling UDMF validation…"));
		return;
	}
	QDialog::reject();
}
} // namespace slopstudio
