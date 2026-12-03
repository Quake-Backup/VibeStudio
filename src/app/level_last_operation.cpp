#include "app/level_last_operation.h"

#include "app/application_shell.h"
#include "app/map_viewport.h"
#include "app/model_viewport.h"
#include "app/studio_actions.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_theme.h"
#include "app/studio_widgets.h"
#include "core/level_primitive.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace slopstudio {

namespace {

class CleanLastOpSpinBox final : public QDoubleSpinBox {
public:
	explicit CleanLastOpSpinBox(QWidget* parent = nullptr)
		: QDoubleSpinBox(parent)
	{
	}

	QString textFromValue(double value) const override
	{
		if (std::abs(value) < 1e-12) {
			value = 0.0;
		}
		QString text = locale().toString(value, 'f', decimals());
		const QString dec = locale().decimalPoint();
		if (!dec.isEmpty() && text.contains(dec)) {
			const QString zero = locale().zeroDigit();
			while (!zero.isEmpty() && text.endsWith(zero)) {
				text.chop(zero.size());
			}
			if (text.endsWith(dec)) {
				text.chop(dec.size());
			}
		}
		return text;
	}
};

} // namespace

LevelLastOperationCard::LevelLastOperationCard(QWidget* host)
	: QFrame(host)
	, m_host(host)
{
	setObjectName(QStringLiteral("levelLastOperationCard"));
	setAccessibleName(tr("Adjust Last Operation"));
	setAccessibleDescription(tr("Adjust parameters of the most recent level edit live with undo-and-replay. Press Escape to collapse and return to the viewport."));
	setFrameShape(QFrame::StyledPanel);
	setAutoFillBackground(true);

	auto* root = new QVBoxLayout(this);
	root->setContentsMargins(6, 5, 6, 5);
	root->setSpacing(6);

	auto* headerRow = new QHBoxLayout;
	headerRow->setContentsMargins(0, 0, 0, 0);
	headerRow->setSpacing(4);

	m_toggle = new QToolButton(this);
	m_toggle->setObjectName(QStringLiteral("levelLastOperationToggle"));
	m_toggle->setCheckable(true);
	m_toggle->setChecked(false);
	m_toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_toggle->setIcon(studioIcon(QStringLiteral("chevron-right")));
	setBaseIconSize(m_toggle, QSize(14, 14));
	m_toggle->setFocusPolicy(Qt::TabFocus);
	m_toggle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_toggle->setAccessibleName(tr("Expand or collapse Adjust Last Operation"));
	connect(m_toggle, &QToolButton::toggled, this, [this](bool checked) { setExpanded(checked); });
	headerRow->addWidget(m_toggle, 1);

	m_dismiss = new QToolButton(this);
	m_dismiss->setObjectName(QStringLiteral("levelLastOperationDismiss"));
	m_dismiss->setIcon(studioIcon(QStringLiteral("close"), StudioIconTone::Muted));
	setBaseIconSize(m_dismiss, QSize(14, 14));
	m_dismiss->setAutoRaise(true);
	m_dismiss->setFocusPolicy(Qt::TabFocus);
	m_dismiss->setToolTip(tr("Dismiss Adjust Last Operation card"));
	m_dismiss->setAccessibleName(tr("Dismiss Adjust Last Operation"));
	connect(m_dismiss, &QToolButton::clicked, this, [this]() {
		clearOperation();
		Q_EMIT dismissed();
		Q_EMIT focusViewportRequested();
	});
	headerRow->addWidget(m_dismiss);
	root->addLayout(headerRow);

	m_body = new QWidget(this);
	m_body->setObjectName(QStringLiteral("levelLastOperationBody"));
	auto* bodyLayout = new QVBoxLayout(m_body);
	bodyLayout->setContentsMargins(2, 2, 2, 2);
	bodyLayout->setSpacing(5);

	m_form = new QFormLayout;
	m_form->setContentsMargins(0, 0, 0, 0);
	m_form->setHorizontalSpacing(8);
	m_form->setVerticalSpacing(4);
	m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	bodyLayout->addLayout(m_form);

	m_status = new QLabel(m_body);
	m_status->setObjectName(QStringLiteral("levelLastOperationStatus"));
	m_status->setProperty("sidebarHint", true);
	m_status->setWordWrap(true);
	m_status->setTextFormat(Qt::PlainText);
	m_status->hide();
	bodyLayout->addWidget(m_status);

	m_body->hide();
	root->addWidget(m_body);

	if (m_host) {
		m_host->installEventFilter(this);
	}
	hide();
}

void LevelLastOperationCard::setOperation(const LevelLastOperation& operation)
{
	const bool kindChanged = m_operation.kind != operation.kind
		|| m_operation.shape.shape != operation.shape.shape
		|| m_operation.title != operation.title;
	m_operation = operation;
	if (!m_operation.valid()) {
		clearOperation();
		return;
	}
	updateHeaderText();
	setStatusMessage({});
	if (kindChanged || m_form->rowCount() == 0) {
		rebuildForm();
	}
	show();
	raise();
	reposition();
}

void LevelLastOperationCard::clearOperation()
{
	m_operation = {};
	m_expanded = false;
	if (m_toggle) {
		const QSignalBlocker blocker(m_toggle);
		m_toggle->setChecked(false);
		m_toggle->setIcon(studioIcon(QStringLiteral("chevron-right")));
	}
	if (m_body) {
		m_body->hide();
	}
	setStatusMessage({});
	hide();
}

void LevelLastOperationCard::setExpanded(bool expanded)
{
	if (!m_operation.valid()) {
		expanded = false;
	}
	if (m_expanded == expanded && m_body->isVisible() == expanded) {
		return;
	}
	m_expanded = expanded;
	{
		const QSignalBlocker blocker(m_toggle);
		m_toggle->setChecked(expanded);
		m_toggle->setIcon(studioIcon(expanded ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right")));
	}
	m_body->setVisible(expanded);
	reposition();
}

void LevelLastOperationCard::setShortcutHint(const QString& shortcutText)
{
	m_shortcutHint = shortcutText.trimmed();
	updateHeaderText();
	reposition();
}

void LevelLastOperationCard::setStatusMessage(const QString& message, bool isError)
{
	if (!m_status) {
		return;
	}
	m_status->setText(message);
	m_status->setVisible(!message.isEmpty());
	m_status->setProperty("operationState", isError ? QStringLiteral("failed") : QString());
	if (m_status->style()) {
		m_status->style()->unpolish(m_status);
		m_status->style()->polish(m_status);
	}
	reposition();
}

void LevelLastOperationCard::focusFirstControl()
{
	if (!m_operation.valid()) {
		return;
	}
	setExpanded(true);
	for (int row = 0; row < m_form->rowCount(); ++row) {
		if (QLayoutItem* item = m_form->itemAt(row, QFormLayout::FieldRole)) {
			if (QWidget* field = item->widget(); field && field->isEnabled() && field->isVisible()) {
				field->setFocus(Qt::ShortcutFocusReason);
				return;
			}
		}
	}
	m_toggle->setFocus(Qt::ShortcutFocusReason);
}

void LevelLastOperationCard::updateHeaderText()
{
	if (!m_toggle) {
		return;
	}
	const QString title = m_operation.title.isEmpty() ? tr("Last Operation") : m_operation.title;
	const QString label = m_shortcutHint.isEmpty()
		? tr("Adjust: %1").arg(title)
		: tr("Adjust: %1 (%2)").arg(title, m_shortcutHint);
	m_toggle->setText(label);
	m_toggle->setToolTip(tr("Adjust %1 live without leaving the viewport. Press Escape to collapse.").arg(title));
}

void LevelLastOperationCard::reposition()
{
	if (!m_host || !isVisible()) {
		return;
	}
	const QRect hostRect = m_host->rect();
	if (hostRect.width() < 40 || hostRect.height() < 40) {
		return;
	}
	const int margin = 10;
	// Leave vertical breathing room above viewport coordinate labels or HUD tags.
	const int maxWidth = std::clamp(hostRect.width() - margin * 2, 180, m_expanded ? 290 : 260);
	setMaximumWidth(maxWidth);
	adjustSize();
	const QSize wanted = sizeHint().boundedTo(QSize(maxWidth, std::max(44, hostRect.height() - margin * 2)));
	const QRect logical(margin, std::max(margin, hostRect.height() - wanted.height() - margin), wanted.width(), wanted.height());
	const QRect placed = QStyle::visualRect(m_host->layoutDirection(), hostRect, logical);
	setGeometry(placed);
	raise();
}

bool LevelLastOperationCard::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == m_host && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutDirectionChange || event->type() == QEvent::Show)) {
		reposition();
	}
	return QFrame::eventFilter(watched, event);
}

void LevelLastOperationCard::keyPressEvent(QKeyEvent* event)
{
	if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier) {
		event->accept();
		if (m_expanded) {
			setExpanded(false);
		}
		Q_EMIT focusViewportRequested();
		return;
	}
	QFrame::keyPressEvent(event);
}

void LevelLastOperationCard::changeEvent(QEvent* event)
{
	QFrame::changeEvent(event);
	if (event->type() == QEvent::FontChange || event->type() == QEvent::PaletteChange || event->type() == QEvent::LayoutDirectionChange) {
		reposition();
	}
}

void LevelLastOperationCard::emitAdjusted()
{
	if (m_rebuilding || !m_operation.valid()) {
		return;
	}
	Q_EMIT operationAdjusted(m_operation);
}

void LevelLastOperationCard::rebuildForm()
{
	const QScopedValueRollback<bool> guard(m_rebuilding, true);
	while (m_form->rowCount() > 0) {
		m_form->removeRow(0);
	}

	const auto addDouble = [&](const QString& label, const QString& objName, double value, double minVal, double maxVal,
							   double step, int decimals, const QString& suffix, const QString& axisStripe,
							   std::function<void(double)> setter) {
		auto* spin = new CleanLastOpSpinBox(m_body);
		spin->setObjectName(objName);
		spin->setAccessibleName(label);
		spin->setLayoutDirection(Qt::LeftToRight);
		spin->setRange(minVal, maxVal);
		spin->setDecimals(decimals);
		spin->setSingleStep(step);
		spin->setSuffix(suffix);
		spin->setValue(value);
		spin->setKeyboardTracking(false);
		spin->setFocusPolicy(Qt::TabFocus);
		if (!axisStripe.isEmpty()) {
			styleAxisSpinBox(spin, axisStripe, suffix, decimals);
		}
		connect(spin, &QDoubleSpinBox::valueChanged, this, [this, setter = std::move(setter)](double next) {
			if (m_rebuilding) {
				return;
			}
			setter(next);
			emitAdjusted();
		});
		m_form->addRow(label, spin);
		return spin;
	};

	const auto addInt = [&](const QString& label, const QString& objName, int value, int minVal, int maxVal,
							int step, const QString& suffix, std::function<void(int)> setter) {
		auto* spin = new QSpinBox(m_body);
		spin->setObjectName(objName);
		spin->setAccessibleName(label);
		spin->setLayoutDirection(Qt::LeftToRight);
		spin->setRange(minVal, maxVal);
		spin->setSingleStep(step);
		spin->setSuffix(suffix);
		spin->setValue(value);
		spin->setKeyboardTracking(false);
		spin->setFocusPolicy(Qt::TabFocus);
		connect(spin, &QSpinBox::valueChanged, this, [this, setter = std::move(setter)](int next) {
			if (m_rebuilding) {
				return;
			}
			setter(next);
			emitAdjusted();
		});
		m_form->addRow(label, spin);
		return spin;
	};

	switch (m_operation.kind) {
	case LevelLastOperationKind::AddShape:
	case LevelLastOperationKind::ReplaceBrushesWithShape:
	case LevelLastOperationKind::ReplaceSelectionWithPatchShape: {
		const QStringList params = levelShapeParameters(m_operation.shape.shape);
		const bool patchShape = levelShapeIsPatch(m_operation.shape.shape);
		if (params.contains(QStringLiteral("axis"))) {
			auto* axis = new QComboBox(m_body);
			axis->setObjectName(QStringLiteral("lastOpShapeAxis"));
			axis->setAccessibleName(tr("Shape axis"));
			axis->addItem(tr("X"), 0);
			axis->addItem(tr("Y"), 1);
			axis->addItem(tr("Z"), 2);
			axis->setCurrentIndex(std::clamp(m_operation.shape.axis, 0, 2));
			connect(axis, &QComboBox::currentIndexChanged, this, [this, axis](int idx) {
				if (m_rebuilding || idx < 0) {
					return;
				}
				m_operation.shape.axis = axis->itemData(idx).toInt();
				emitAdjusted();
			});
			m_form->addRow(tr("Axis"), axis);
		}
		if (params.contains(QStringLiteral("sides"))) {
			const bool segments = patchShape || m_operation.shape.shape == QLatin1String("arch") || m_operation.shape.shape == QLatin1String("ring");
			const int minSides = patchShape ? 3 : (m_operation.shape.shape == QLatin1String("arch") ? 1 : 3);
			const int maxSides = patchShape ? 15 : std::max(64, levelBrushPrimitiveMaxSides(m_operation.shape.shape));
			addInt(segments ? tr("Segments") : tr("Sides"), QStringLiteral("lastOpShapeSides"), m_operation.shape.sides, minSides, maxSides, 1, {},
				[this](int v) { m_operation.shape.sides = v; });
		}
		if (params.contains(QStringLiteral("bands"))) {
			addInt(tr("Bands"), QStringLiteral("lastOpShapeBands"), m_operation.shape.bands, 2, patchShape ? 15 : 16, 1, {},
				[this](int v) { m_operation.shape.bands = v; });
		}
		if (params.contains(QStringLiteral("columns"))) {
			addInt(tr("Columns"), QStringLiteral("lastOpShapeColumns"), m_operation.shape.columns, 3, 31, 2, {},
				[this](int v) { m_operation.shape.columns = v | 1; });
		}
		if (params.contains(QStringLiteral("rows"))) {
			addInt(tr("Rows"), QStringLiteral("lastOpShapeRows"), m_operation.shape.rows, 3, 31, 2, {},
				[this](int v) { m_operation.shape.rows = v | 1; });
		}
		if (params.contains(QStringLiteral("fit"))) {
			auto* fit = new QComboBox(m_body);
			fit->setObjectName(QStringLiteral("lastOpShapeFit"));
			fit->setAccessibleName(tr("Shape fit"));
			fit->addItem(tr("Fill Box"), QStringLiteral("box"));
			fit->addItem(tr("Round on Larger Side"), QStringLiteral("circle"));
			fit->setCurrentIndex(m_operation.shape.fit == LevelBrushPrimitiveFit::Circle ? 1 : 0);
			connect(fit, &QComboBox::currentIndexChanged, this, [this, fit](int idx) {
				if (m_rebuilding || idx < 0) {
					return;
				}
				levelBrushPrimitiveFitFromId(fit->itemData(idx).toString(), &m_operation.shape.fit);
				emitAdjusted();
			});
			m_form->addRow(tr("Fit"), fit);
		}
		if (params.contains(QStringLiteral("thickness"))) {
			addDouble(tr("Wall thickness"), QStringLiteral("lastOpShapeThickness"), m_operation.shape.thickness, 1.0, 4096.0, 4.0, 2, {}, {},
				[this](double v) { m_operation.shape.thickness = v; });
		}
		if (params.contains(QStringLiteral("arc"))) {
			addDouble(tr("Sweep"), QStringLiteral("lastOpShapeArc"), m_operation.shape.arc, 1.0, 360.0, 15.0, 1, QStringLiteral("°"), {},
				[this](double v) { m_operation.shape.arc = v; });
		}
		if (params.contains(QStringLiteral("start"))) {
			addDouble(tr("Start angle"), QStringLiteral("lastOpShapeStart"), m_operation.shape.startAngle, -360.0, 360.0, 15.0, 1, QStringLiteral("°"), {},
				[this](double v) { m_operation.shape.startAngle = v; });
		}
		if (params.contains(QStringLiteral("steps"))) {
			addInt(tr("Steps"), QStringLiteral("lastOpShapeSteps"), m_operation.shape.steps, 2, 64, 1, {},
				[this](int v) { m_operation.shape.steps = v; });
		}
		if (params.contains(QStringLiteral("rise"))) {
			auto* rise = new QComboBox(m_body);
			rise->setObjectName(QStringLiteral("lastOpShapeRise"));
			rise->setAccessibleName(tr("Stairs climb direction"));
			rise->addItem(tr("Along Longer Side"), QStringLiteral("auto"));
			rise->addItem(tr("Up Towards +X"), QStringLiteral("+x"));
			rise->addItem(tr("Up Towards −X"), QStringLiteral("-x"));
			rise->addItem(tr("Up Towards +Y"), QStringLiteral("+y"));
			rise->addItem(tr("Up Towards −Y"), QStringLiteral("-y"));
			const int current = rise->findData(m_operation.shape.rise);
			rise->setCurrentIndex(current >= 0 ? current : 0);
			connect(rise, &QComboBox::currentIndexChanged, this, [this, rise](int idx) {
				if (m_rebuilding || idx < 0) {
					return;
				}
				m_operation.shape.rise = rise->itemData(idx).toString();
				emitAdjusted();
			});
			m_form->addRow(tr("Climbs"), rise);
		}
		if (params.contains(QStringLiteral("square"))) {
			auto* square = new QCheckBox(tr("Re-disperse (flat facets)"), m_body);
			square->setObjectName(QStringLiteral("lastOpShapeSquare"));
			square->setAccessibleName(tr("Square the patch"));
			square->setChecked(m_operation.shape.patchSquare);
			connect(square, &QCheckBox::toggled, this, [this](bool checked) {
				if (m_rebuilding) {
					return;
				}
				m_operation.shape.patchSquare = checked;
				emitAdjusted();
			});
			m_form->addRow(QString(), square);
		}
		break;
	}
	case LevelLastOperationKind::BevelBrushes: {
		addDouble(tr("Distance"), QStringLiteral("lastOpBevelDistance"), m_operation.bevel.distance, 0.5, 512.0, 2.0, 2, {}, {},
			[this](double v) { m_operation.bevel.distance = v; });
		addInt(tr("Segments"), QStringLiteral("lastOpBevelSegments"), m_operation.bevel.segments, 1, 8, 1, {},
			[this](int v) { m_operation.bevel.segments = v; });
		auto* corners = new QCheckBox(tr("Bevel corners"), m_body);
		corners->setObjectName(QStringLiteral("lastOpBevelCorners"));
		corners->setAccessibleName(tr("Bevel brush corners"));
		corners->setChecked(m_operation.bevel.bevelCorners);
		connect(corners, &QCheckBox::toggled, this, [this](bool checked) {
			if (m_rebuilding) {
				return;
			}
			m_operation.bevel.bevelCorners = checked;
			emitAdjusted();
		});
		m_form->addRow(QString(), corners);
		break;
	}
	case LevelLastOperationKind::Hollow: {
		addDouble(tr("Wall thickness"), QStringLiteral("lastOpHollowThickness"), m_operation.hollowThickness, 1.0, 4096.0, 4.0, 2, {}, {},
			[this](double v) { m_operation.hollowThickness = v; });
		auto* mode = new QComboBox(m_body);
		mode->setObjectName(QStringLiteral("lastOpHollowMode"));
		mode->setAccessibleName(tr("Hollow mode"));
		mode->addItem(tr("Overlap"), static_cast<int>(LevelMapHollowMode::Overlap));
		mode->addItem(tr("Touching"), static_cast<int>(LevelMapHollowMode::Touch));
		mode->addItem(tr("Make Room"), static_cast<int>(LevelMapHollowMode::Room));
		const int idx = mode->findData(static_cast<int>(m_operation.hollowMode));
		mode->setCurrentIndex(idx >= 0 ? idx : 0);
		connect(mode, &QComboBox::currentIndexChanged, this, [this, mode](int index) {
			if (m_rebuilding || index < 0) {
				return;
			}
			m_operation.hollowMode = static_cast<LevelMapHollowMode>(mode->itemData(index).toInt());
			emitAdjusted();
		});
		m_form->addRow(tr("Mode"), mode);
		break;
	}
	case LevelLastOperationKind::Move: {
		addDouble(tr("Offset X"), QStringLiteral("lastOpMoveX"), m_operation.placement.offset.x, -131072.0, 131072.0, 8.0, 2, {}, QStringLiteral("x"),
			[this](double v) { m_operation.placement.offset.x = v; m_operation.placement.snapMoveDelta = false; });
		addDouble(tr("Offset Y"), QStringLiteral("lastOpMoveY"), m_operation.placement.offset.y, -131072.0, 131072.0, 8.0, 2, {}, QStringLiteral("y"),
			[this](double v) { m_operation.placement.offset.y = v; m_operation.placement.snapMoveDelta = false; });
		addDouble(tr("Offset Z"), QStringLiteral("lastOpMoveZ"), m_operation.placement.offset.z, -131072.0, 131072.0, 8.0, 2, {}, QStringLiteral("z"),
			[this](double v) { m_operation.placement.offset.z = v; m_operation.placement.snapMoveDelta = false; });
		break;
	}
	case LevelLastOperationKind::Rotate: {
		if (m_operation.placement.rotation.euler) {
			addDouble(tr("Rotate X"), QStringLiteral("lastOpRotateX"), m_operation.placement.rotation.eulerDegrees[0], -360.0, 360.0, 15.0, 2,
				QStringLiteral("°"), QStringLiteral("x"), [this](double v) { m_operation.placement.rotation.eulerDegrees[0] = v; });
			addDouble(tr("Rotate Y"), QStringLiteral("lastOpRotateY"), m_operation.placement.rotation.eulerDegrees[1], -360.0, 360.0, 15.0, 2,
				QStringLiteral("°"), QStringLiteral("y"), [this](double v) { m_operation.placement.rotation.eulerDegrees[1] = v; });
			addDouble(tr("Rotate Z"), QStringLiteral("lastOpRotateZ"), m_operation.placement.rotation.eulerDegrees[2], -360.0, 360.0, 15.0, 2,
				QStringLiteral("°"), QStringLiteral("z"), [this](double v) { m_operation.placement.rotation.eulerDegrees[2] = v; });
		} else {
			auto* axis = new QComboBox(m_body);
			axis->setObjectName(QStringLiteral("lastOpRotateAxis"));
			axis->setAccessibleName(tr("Rotation axis"));
			axis->addItem(tr("X"), 0);
			axis->addItem(tr("Y"), 1);
			axis->addItem(tr("Z"), 2);
			axis->setCurrentIndex(std::clamp(m_operation.placement.rotation.axis, 0, 2));
			connect(axis, &QComboBox::currentIndexChanged, this, [this, axis](int idx) {
				if (m_rebuilding || idx < 0) {
					return;
				}
				m_operation.placement.rotation.axis = axis->itemData(idx).toInt();
				emitAdjusted();
			});
			m_form->addRow(tr("Axis"), axis);
			addDouble(tr("Angle"), QStringLiteral("lastOpRotateAngle"), m_operation.placement.rotation.degrees, -360.0, 360.0, 15.0, 2,
				QStringLiteral("°"), {}, [this](double v) { m_operation.placement.rotation.degrees = v; });
		}
		break;
	}
	case LevelLastOperationKind::Scale: {
		addDouble(tr("Scale X"), QStringLiteral("lastOpScaleX"), m_operation.placement.scale.factors[0], -64.0, 64.0, 0.1, 3, {}, QStringLiteral("x"),
			[this](double v) { m_operation.placement.scale.factors[0] = v; });
		addDouble(tr("Scale Y"), QStringLiteral("lastOpScaleY"), m_operation.placement.scale.factors[1], -64.0, 64.0, 0.1, 3, {}, QStringLiteral("y"),
			[this](double v) { m_operation.placement.scale.factors[1] = v; });
		addDouble(tr("Scale Z"), QStringLiteral("lastOpScaleZ"), m_operation.placement.scale.factors[2], -64.0, 64.0, 0.1, 3, {}, QStringLiteral("z"),
			[this](double v) { m_operation.placement.scale.factors[2] = v; });
		break;
	}
	case LevelLastOperationKind::Shear: {
		addDouble(tr("Shear factor"), QStringLiteral("lastOpShearFactor"), m_operation.shearFactor, -16.0, 16.0, 0.125, 3, {}, {},
			[this](double v) { m_operation.shearFactor = v; });
		break;
	}
	case LevelLastOperationKind::None:
		break;
	}
}

void ApplicationShell::registerLevelLastOperationCommand()
{
	if (!m_commands) {
		return;
	}
	StudioCommandRegistration command;
	command.commandId = QStringLiteral("map.adjustLastOperation");
	command.label = tr("Adjust Last Operation");
	command.group = StudioCommandGroup::Edit;
	command.menuSection = tr("Repeat");
	command.iconName = QStringLiteral("sliders");
	command.statusTip = tr("Expand and focus the floating Adjust Last Operation card to tweak the most recent shape, bevel, hollow or transform live.");
	command.handler = [this]() { toggleLevelLastOperationCard(); };
	m_commands->registerCommand(command);
	m_commands->setEnabled(command.commandId, false);
}

void ApplicationShell::recordLevelLastOperation(LevelLastOperation operation)
{
	if (!operation.valid()) {
		clearLevelLastOperation();
		return;
	}
	operation.documentRevision = m_levelMapDocument.revision;
	operation.loadSerial = m_levelMapLoadSerial;
	operation.historyRevision = m_levelMapDocument.historyRevision;
	m_levelLastOperation = std::move(operation);
	if (m_levelLastOperationCard) {
		if (QAction* action = m_commands ? m_commands->action(QStringLiteral("map.adjustLastOperation")) : nullptr) {
			m_levelLastOperationCard->setShortcutHint(action->shortcut().toString(QKeySequence::NativeText));
		}
		m_levelLastOperationCard->setOperation(m_levelLastOperation);
	}
	if (m_commands) {
		m_commands->setEnabled(QStringLiteral("map.adjustLastOperation"), true);
	}
}

void ApplicationShell::clearLevelLastOperation()
{
	m_levelLastOperation = {};
	if (m_levelLastOperationCard) {
		m_levelLastOperationCard->clearOperation();
	}
	if (m_commands) {
		m_commands->setEnabled(QStringLiteral("map.adjustLastOperation"), false);
	}
}

void ApplicationShell::refreshLevelLastOperationCard()
{
	const bool matches = m_levelLastOperation.valid()
		&& m_levelMapDocument.format != LevelMapFormat::Unknown
		&& m_levelMapDocument.revision == m_levelLastOperation.documentRevision
		&& m_levelMapLoadSerial == m_levelLastOperation.loadSerial
		&& m_levelMapDocument.historyRevision == m_levelLastOperation.historyRevision
		&& !m_levelMapDocument.undoStack.isEmpty();
	if (!matches) {
		if (m_levelLastOperation.valid() || (m_levelLastOperationCard && m_levelLastOperationCard->isVisible())) {
			clearLevelLastOperation();
		}
		return;
	}
	if (m_levelLastOperationCard) {
		if (QAction* action = m_commands ? m_commands->action(QStringLiteral("map.adjustLastOperation")) : nullptr) {
			m_levelLastOperationCard->setShortcutHint(action->shortcut().toString(QKeySequence::NativeText));
		}
	}
	if (m_commands) {
		m_commands->setEnabled(QStringLiteral("map.adjustLastOperation"), true);
	}
}

void ApplicationShell::toggleLevelLastOperationCard()
{
	if (!m_levelLastOperationCard) {
		return;
	}
	refreshLevelLastOperationCard();
	if (!m_levelLastOperation.valid()) {
		statusBar()->showMessage(tr("No adjustable level operation is active. Create a shape, bevel, hollow or transform first."), 5000);
		return;
	}
	setMode(StudioMode::Levels);
	if (m_levelLastOperationCard->isExpanded() && m_levelLastOperationCard->isAncestorOf(focusWidget())) {
		m_levelLastOperationCard->setExpanded(false);
		if (m_levelMapViewport) {
			m_levelMapViewport->setFocus(Qt::OtherFocusReason);
		}
		return;
	}
	m_levelLastOperationCard->show();
	m_levelLastOperationCard->focusFirstControl();
}

void ApplicationShell::replayLevelLastOperation(const LevelLastOperation& modified)
{
	if (!m_levelLastOperationCard || !m_levelLastOperation.valid()) {
		return;
	}
	if (m_levelMapDocument.revision != m_levelLastOperation.documentRevision
		|| m_levelMapLoadSerial != m_levelLastOperation.loadSerial
		|| m_levelMapDocument.historyRevision != m_levelLastOperation.historyRevision
		|| m_levelMapDocument.undoStack.isEmpty()) {
		clearLevelLastOperation();
		return;
	}

	LevelMapDocument candidate = m_levelMapDocument;
	if (!undoLevelMapEdit(&candidate)) {
		m_levelLastOperationCard->setStatusMessage(tr("Could not roll back the previous step to adjust it."), true);
		return;
	}
	const quint64 baseRevision = candidate.revision;
	QString error;
	bool ok = false;

	switch (modified.kind) {
	case LevelLastOperationKind::AddShape: {
		QVector<int> added;
		ok = addLevelMapShape(&candidate, modified.shape, &added, &error);
		break;
	}
	case LevelLastOperationKind::ReplaceBrushesWithShape: {
		QVector<int> added;
		ok = replaceLevelMapBrushesWithShape(&candidate, modified.replaceBrushes, modified.shape, &added, &error);
		break;
	}
	case LevelLastOperationKind::ReplaceSelectionWithPatchShape: {
		int patchId = -1;
		ok = replaceLevelMapSelectionWithPatchShape(&candidate, modified.shape, &patchId, &error);
		break;
	}
	case LevelLastOperationKind::BevelBrushes: {
		LevelBrushBevelReport report;
		ok = bevelLevelMapBrushes(&candidate, modified.bevelWholeBrushes, modified.bevelEdgeSets, modified.bevel, &report, &error);
		break;
	}
	case LevelLastOperationKind::Hollow: {
		LevelMapHollowReport report;
		ok = hollowLevelMapSelection(&candidate, modified.hollowThickness, modified.hollowMode, modified.hollowOptions, &report, &error);
		break;
	}
	case LevelLastOperationKind::Move:
	case LevelLastOperationKind::Rotate:
	case LevelLastOperationKind::Scale: {
		const LevelPlacementResult result = prepareLevelPlacement(candidate, modified.placement);
		ok = result.succeeded;
		if (ok) {
			candidate = result.document;
		} else {
			error = result.error;
		}
		break;
	}
	case LevelLastOperationKind::Shear: {
		ok = shearLevelMapSelectionAbout(&candidate, modified.shearAxis, modified.shearAlong, modified.shearFactor,
			modified.shearAnchor, modified.shearTextures, &error);
		if (!ok && modified.shearTextures.enabled) {
			QString retry;
			ok = shearLevelMapSelectionAbout(&candidate, modified.shearAxis, modified.shearAlong, modified.shearFactor,
				modified.shearAnchor, {false, false}, &retry);
			if (!ok && !retry.isEmpty()) {
				error = retry;
			}
		}
		break;
	}
	case LevelLastOperationKind::None:
		return;
	}

	if (!ok) {
		m_levelLastOperationCard->setStatusMessage(error.isEmpty() ? tr("Could not apply those parameters.") : error, true);
		return;
	}
	if (candidate.revision == baseRevision) {
		m_levelLastOperationCard->setStatusMessage(tr("Those values make no change."), false);
		return;
	}

	m_levelMapDocument = std::move(candidate);
	m_levelLastOperation = modified;
	m_levelLastOperation.documentRevision = m_levelMapDocument.revision;
	m_levelLastOperation.loadSerial = m_levelMapLoadSerial;
	m_levelLastOperation.historyRevision = m_levelMapDocument.historyRevision;
	m_levelLastOperationCard->setStatusMessage({});
	refreshLevelMapWorkbench();
	statusBar()->showMessage(tr("Adjusted %1.").arg(m_levelLastOperation.title), 3000);
}

} // namespace slopstudio
