#include "app/model_assembly_dialog.h"
#include "app/locale_number.h"
#include "app/dialog_screen_fit.h"
#include "app/model_assembly_recovery_dialog.h"
#include "app/model_assembly_recovery_writer.h"
#include "app/model_viewport.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_sidebar.h"
#include "app/studio_widgets.h"
#include "core/model_document.h"
#include "core/studio_settings.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace slopstudio
{
namespace
{
void field(QFormLayout *form, const QString &name, QWidget *widget, const char *id)
{
	widget->setObjectName(QString::fromLatin1(id));
	widget->setAccessibleName(name);
	auto *label = new QLabel(name);
	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);
	label->setBuddy(widget);
	form->addRow(label, widget);
}
QDoubleSpinBox *number(double min, double max, double value, int decimals = 3)
{
	auto *box = new StudioCleanDoubleSpinBox;
	box->setRange(min, max);
	box->setDecimals(decimals);
	box->setValue(value);
	box->setKeyboardTracking(false);
	box->setLayoutDirection(Qt::LeftToRight);
	return box;
}
QWidget *vectorFields(QDoubleSpinBox **values, const QString &name, const char *prefix)
{
	auto *row = new QWidget;
	auto *layout = new QVBoxLayout(row);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(3);
	const QStringList axisIds{QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z")};
	for (int i = 0; i < 3; ++i)
	{
		values[i] = number(-1000000, 1000000, 0);
		values[i]->setObjectName(QString::fromLatin1(prefix) + QString::number(i));
		values[i]->setAccessibleName(name + QLatin1Char(' ') + QString::fromLatin1("XYZ").mid(i, 1));
		styleAxisSpinBox(values[i], axisIds[i], QString::fromLatin1("XYZ").mid(i, 1) + QLatin1Char(' '), 3);
		values[i]->setMinimumWidth(0);
		layout->addWidget(values[i]);
	}
	return row;
}
ModelVec3 vectorValue(QDoubleSpinBox *const *values)
{
	return {float(values[0]->value()), float(values[1]->value()), float(values[2]->value())};
}
void setVector(QDoubleSpinBox **fields, ModelVec3 value)
{
	fields[0]->setValue(value.x);
	fields[1]->setValue(value.y);
	fields[2]->setValue(value.z);
}
void fitAssemblySidebarWidth(QWidget *inspector, QScrollArea *scroll)
{
	auto *sidebar = qobject_cast<StudioSidebar *>(inspector);
	if (!sidebar || !scroll || !scroll->widget() || sidebar->isFolded())
	{
		return;
	}
	auto *splitter = qobject_cast<QSplitter *>(sidebar->parentWidget());
	if (!splitter)
	{
		return;
	}
	QList<int> sizes = splitter->sizes();
	if (sizes.size() != 3 || sizes[0] + sizes[1] + sizes[2] <= 0)
	{
		return;
	}
	const int contentMin = scroll->widget()->minimumSizeHint().width();
	const int viewportW = scroll->viewport() ? scroll->viewport()->width() : 0;
	const int scrollOverflow = scroll->horizontalScrollBar() ? scroll->horizontalScrollBar()->maximum() : 0;
	const int chrome = (viewportW > 0 && sidebar->width() > viewportW)
						   ? (sidebar->width() - viewportW)
						   : (sidebar->foldedWidth() + scroll->verticalScrollBar()->sizeHint().width() + 20);
	int needed = std::max(340, contentMin + chrome + 12);
	if (scrollOverflow > 0)
	{
		needed = std::max(needed, sizes[2] + scrollOverflow + 12);
	}
	sidebar->setExpandedWidth(needed);
	if (sizes[2] < needed)
	{
		const int give = std::min(needed - sizes[2], std::max(0, sizes[1] - 240));
		if (give > 0)
		{
			sizes[2] += give;
			sizes[1] -= give;
			splitter->setSizes(sizes);
		}
	}
}
} // namespace

ModelAssemblyDialog::ModelAssemblyDialog(QWidget *parent) : QDialog(parent)
{
	setObjectName(QStringLiteral("modelAssemblyDialog"));
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowTitle(QCoreApplication::translate("ModelAssemblyDialog", "Model Assembly"));
	setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Model Assembly"));
	ModelAssembly empty;
	empty.name = QCoreApplication::translate("ModelAssemblyDialog", "Assembly");
	m_document.setAssembly(empty, QDir::currentPath());
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 4);
	layout->setSpacing(4);
	m_toolbar = new QToolBar;
	m_toolbar->setObjectName(QStringLiteral("assemblyToolbar"));
	m_toolbar->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly actions"));
	m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	layout->addWidget(m_toolbar);
	const auto makeAction = [&](const QString &title, const char *id, auto callback, const QKeySequence &shortcut = QKeySequence(),
								const QString &iconName = QString()) {
		auto *a = iconName.isEmpty() ? new QAction(title, this) : new QAction(studioIcon(iconName), title, this);
		a->setObjectName(QString::fromLatin1(id));
		a->setShortcut(shortcut);
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		addAction(a);
		connect(a, &QAction::triggered, this, callback);
		return a;
	};
	const auto action = [&](const QString &title, const char *id, auto callback, const QKeySequence &shortcut = QKeySequence(),
							const QString &iconName = QString()) {
		auto *a = makeAction(title, id, callback, shortcut, iconName);
		m_toolbar->addAction(a);
		if (auto *button = m_toolbar->widgetForAction(a))
			button->setFocusPolicy(Qt::StrongFocus);
		return a;
	};
	const auto addMenuButton = [&](const QString &title, const char *id, const QString &iconName, QAction *defaultAction,
								   QToolButton::ToolButtonPopupMode mode) {
		auto *button = new QToolButton(m_toolbar);
		button->setObjectName(QString::fromLatin1(id));
		button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		button->setPopupMode(mode);
		button->setFocusPolicy(Qt::StrongFocus);
		auto *menu = new QMenu(button);
		if (defaultAction)
		{
			button->setDefaultAction(defaultAction);
		}
		else
		{
			button->setText(title);
			if (!iconName.isEmpty())
				button->setIcon(studioIcon(iconName));
		}
		button->setAccessibleName(title);
		button->setMenu(menu);
		m_toolbar->addWidget(button);
		return menu;
	};

	auto *openAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Open…"), "assemblyOpen", [this] { chooseOpen(); },
								  QKeySequence::Open, QStringLiteral("folder-open"));
	auto *openPlayerAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Open Player…"), "assemblyOpenPlayer",
										[this] { choosePlayer(); }, {}, QStringLiteral("folder-open"));
	openPlayerAction->setToolTip(QCoreApplication::translate(
		"ModelAssemblyDialog", "Open a Quake III player of the current package or folder as a new assembly. The package is not changed."));
	auto *openDoom3Action = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Open Doom 3 Entity…"), "assemblyOpenDoom3Entity",
									   [this] { chooseDoom3Entity(); }, {}, QStringLiteral("layers"));
	openDoom3Action->setToolTip(QCoreApplication::translate("ModelAssemblyDialog", "Open a Doom 3 entityDef's body, head and attachments from the current "
																				   "package's def files as a new assembly. The package is not changed."));
	auto *recoveriesAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Recoveries…"), "assemblyRecoveries",
										[this] { chooseRecovery(); }, {}, QStringLiteral("refresh"));
	auto *openMenu = addMenuButton(QCoreApplication::translate("ModelAssemblyDialog", "Open"), "assemblyOpenMenu",
								   QStringLiteral("folder-open"), openAction, QToolButton::MenuButtonPopup);
	openMenu->addAction(openAction);
	openMenu->addAction(openPlayerAction);
	openMenu->addAction(openDoom3Action);
	openMenu->addSeparator();
	openMenu->addAction(recoveriesAction);

	auto *saveAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Save"), "assemblySave", [this] { chooseSave(); },
								  QKeySequence::Save, QStringLiteral("save"));
	auto *saveAsAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Save As…"), "assemblySaveAs",
									[this] { chooseSave(true); }, QKeySequence::SaveAs, QStringLiteral("save"));
	auto *saveMenu = addMenuButton(QCoreApplication::translate("ModelAssemblyDialog", "Save"), "assemblySaveMenu", QStringLiteral("save"),
								   saveAction, QToolButton::MenuButtonPopup);
	saveMenu->addAction(saveAction);
	saveMenu->addAction(saveAsAction);

	m_toolbar->addSeparator();
	m_undo = action(
		QCoreApplication::translate("ModelAssemblyDialog", "Undo"), "assemblyUndo",
		[this] {
			QString e;
			undo(&e);
		},
		QKeySequence::Undo, QStringLiteral("undo"));
	m_redo = action(
		QCoreApplication::translate("ModelAssemblyDialog", "Redo"), "assemblyRedo",
		[this] {
			QString e;
			redo(&e);
		},
		QKeySequence::Redo, QStringLiteral("redo"));
	m_toolbar->addSeparator();
	action(QCoreApplication::translate("ModelAssemblyDialog", "Add Part"), "assemblyAdd", [this] { newPart(); }, {},
		   QStringLiteral("plus"));
	m_remove = action(QCoreApplication::translate("ModelAssemblyDialog", "Remove Branch"), "assemblyRemove", [this] {
		QString e;
		removeBranch(m_document.selectedPart(), &e);
	}, {}, QStringLiteral("trash"));
	m_remove->setToolTip(QCoreApplication::translate("ModelAssemblyDialog",
													 "Remove the selected part and its descendants. Undo restores the complete branch."));
	action(QCoreApplication::translate("ModelAssemblyDialog", "Reload Inputs"), "assemblyReload", [this] {
		QString e;
		reloadInputs(&e);
	}, {}, QStringLiteral("refresh"));
	m_toolbar->addSeparator();

	m_bake = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Bake Pose to Mesh"), "assemblyBake", [this] { bake(); }, {},
						QStringLiteral("cube"));
	m_export = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Export Pose…"), "assemblyExport", [this] { chooseExport(); },
						  {}, QStringLiteral("export"));
	m_bakeAnimation = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Bake Animation…"), "assemblyBakeAnimation",
								 [this] { chooseAnimationBake(false); }, {}, QStringLiteral("film"));
	m_exportAnimation = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Export Animation…"), "assemblyExportAnimation",
								   [this] { chooseAnimationBake(true); }, {}, QStringLiteral("export"));
	auto *q3AnimAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Native Animation…"), "assemblyQ3Animation",
									[this] { chooseQ3Animation(); }, {}, QStringLiteral("film"));
	auto *bakeMenu = addMenuButton(QCoreApplication::translate("ModelAssemblyDialog", "Bake && Export"), "assemblyBakeMenu",
								   QStringLiteral("export"), nullptr, QToolButton::InstantPopup);
	bakeMenu->addAction(m_bake);
	bakeMenu->addAction(m_export);
	bakeMenu->addSeparator();
	bakeMenu->addAction(m_bakeAnimation);
	bakeMenu->addAction(m_exportAnimation);
	bakeMenu->addAction(q3AnimAction);

	auto *playerBundleAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Player Package…"), "assemblyPlayerBundle",
										  [this] { choosePlayerBundle(); }, {}, QStringLiteral("package"));
	auto *q2PlayerAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Quake II Player…"), "assemblyQ2Player",
									  [this] { chooseQ2PlayerBundle(); }, {}, QStringLiteral("package"));
	q2PlayerAction->setToolTip(QCoreApplication::translate("ModelAssemblyDialog", "Review and publish a Quake II player: tris.md2, weapon.md2, PCX "
																				  "skins and icons, sounds and view weapons."));
	auto *weaponBundleAction = makeAction(QCoreApplication::translate("ModelAssemblyDialog", "Weapon Package…"), "assemblyWeaponBundle",
										  [this] { chooseWeaponBundle(); }, {}, QStringLiteral("package"));
	weaponBundleAction->setToolTip(QCoreApplication::translate("ModelAssemblyDialog", "Review and publish a Quake III weapon set: the weapon with its hand, "
																					  "barrel and flash models."));
	auto *publishMenu = addMenuButton(QCoreApplication::translate("ModelAssemblyDialog", "Publish"), "assemblyPublishMenu",
									  QStringLiteral("package"), nullptr, QToolButton::InstantPopup);
	publishMenu->addAction(playerBundleAction);
	publishMenu->addAction(q2PlayerAction);
	publishMenu->addAction(weaponBundleAction);

	auto *details = action(QCoreApplication::translate("ModelAssemblyDialog", "Details"), "assemblyDetails",
						   [this](bool checked) { m_details->setVisible(checked); }, {}, QStringLiteral("info"));
	details->setCheckable(true);

	auto *splitter = createSplitter(Qt::Horizontal, QStringLiteral("assemblyWorkbench"),
									QCoreApplication::translate("ModelAssemblyDialog", "Assembly workspace layout"));
	splitter->setChildrenCollapsible(false);
	layout->addWidget(splitter, 1);
	m_tree = new QTreeWidget;
	m_tree->setObjectName(QStringLiteral("assemblyParts"));
	m_tree->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly parts"));
	m_tree->setAccessibleDescription(QCoreApplication::translate(
		"ModelAssemblyDialog", "Parent and child attachment hierarchy. Select a part to edit its source, transform and animation."));
	m_tree->setHeaderLabel(QCoreApplication::translate("ModelAssemblyDialog", "Parts"));
	m_tree->setMinimumWidth(140);
	m_tree->setUniformRowHeights(true);
	splitter->addWidget(m_tree);
	auto *centre = new QWidget;
	auto *centreLayout = new QVBoxLayout(centre);
	centreLayout->setContentsMargins(0, 0, 0, 0);
	centreLayout->setSpacing(4);
	m_preview = new ModelViewport;
	m_preview->setObjectName(QStringLiteral("assemblyPreview"));
	m_preview->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly preview"));
	m_preview->setShowOrientationGizmo(true);
	// Small enough that, with the playback bar below it, the dialog still fits
	// a 1280x720 screen at 200% text; it grows with the window.
	m_preview->setMinimumSize(240, 150);
	centreLayout->addWidget(m_preview, 1);
	auto *playbar = new QToolBar;
	playbar->setObjectName(QStringLiteral("viewportToolBar"));
	playbar->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly playback"));
	playbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_play = playbar->addAction(studioIcon(QStringLiteral("play")), QCoreApplication::translate("ModelAssemblyDialog", "Play"));
	m_play->setObjectName(QStringLiteral("assemblyPlay"));
	m_play->setCheckable(true);
	if (auto *playBtn = playbar->widgetForAction(m_play))
		playBtn->setFocusPolicy(Qt::StrongFocus);
	connect(m_play, &QAction::toggled, this, [this](bool enabled) { play(enabled); });
	m_time = number(0, 1000000, 0, 4);
	m_time->setObjectName(QStringLiteral("assemblyTime"));
	m_time->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly time in seconds"));
	m_time->setSuffix(QCoreApplication::translate("ModelAssemblyDialog", " s"));
	playbar->addWidget(m_time);
	playbar->addSeparator();
	auto *frame = new QPushButton(QCoreApplication::translate("ModelAssemblyDialog", "Frame All"));
	frame->setAutoDefault(false);
	connect(frame, &QPushButton::clicked, m_preview, &ModelViewport::frameModel);
	playbar->addWidget(frame);
	m_render = new QComboBox;
	m_render->setObjectName(QStringLiteral("assemblyRenderMode"));
	m_render->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly render mode"));
	m_render->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_render->setMinimumContentsLength(10);
	m_render->addItems({QCoreApplication::translate("ModelAssemblyDialog", "Shaded"),
						QCoreApplication::translate("ModelAssemblyDialog", "Wireframe"),
						QCoreApplication::translate("ModelAssemblyDialog", "Materials")});
	playbar->addWidget(m_render);
	m_timeline = playbar;
	centreLayout->addWidget(m_timeline);
	m_materialStatus = new QLabel;
	m_materialStatus->setTextFormat(Qt::PlainText);
	m_materialStatus->setWordWrap(true);
	m_materialStatus->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly material status"));
	centreLayout->addWidget(m_materialStatus);
	m_details = new QPlainTextEdit;
	m_details->setReadOnly(true);
	m_details->setObjectName(QStringLiteral("assemblyDependencyDetails"));
	m_details->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly inputs and bake details"));
	m_details->hide();
	centreLayout->addWidget(m_details, 1);
	splitter->addWidget(centre);

	auto *sidebar = new StudioSidebar(QCoreApplication::translate("ModelAssemblyDialog", "Assembly inspector"),
									  StudioSidebar::TabEdge::Leading, this);
	sidebar->setObjectName(QStringLiteral("assemblySidebar"));
	m_inspector = sidebar;

	auto *partPage = new SidebarPage(
		QStringLiteral("part"), QStringLiteral("cube"), QCoreApplication::translate("ModelAssemblyDialog", "Part"),
		QCoreApplication::translate("ModelAssemblyDialog", "Selected part source, materials, attachment transform, and playback."));
	const auto makeSectionForm = []() {
		auto *body = new QWidget;
		auto *form = new QFormLayout(body);
		form->setContentsMargins(0, 0, 0, 0);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		form->setRowWrapPolicy(QFormLayout::WrapAllRows);
		return std::pair{body, form};
	};

	auto [sourceBody, sourceForm] = makeSectionForm();
	m_id = new QLineEdit;
	m_id->setMaxLength(32);
	m_id->setLayoutDirection(Qt::LeftToRight);
	field(sourceForm, QCoreApplication::translate("ModelAssemblyDialog", "Part ID"), m_id, "assemblyPartId");
	m_kind = new QComboBox;
	m_kind->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_kind->setMinimumContentsLength(10);
	m_kind->addItems({QCoreApplication::translate("ModelAssemblyDialog", "File"),
					  QCoreApplication::translate("ModelAssemblyDialog", "Current package")});
	field(sourceForm, QCoreApplication::translate("ModelAssemblyDialog", "Source kind"), m_kind, "assemblySourceKind");
	m_source = new QLineEdit;
	m_source->setMaxLength(4096);
	m_source->setLayoutDirection(Qt::LeftToRight);
	field(sourceForm, QCoreApplication::translate("ModelAssemblyDialog", "Model source"), m_source, "assemblySource");
	auto *browse = new QPushButton(QCoreApplication::translate("ModelAssemblyDialog", "Browse…"));
	browse->setToolTip(QCoreApplication::translate("ModelAssemblyDialog", "Choose a model file or current-package entry."));
	browse->setAutoDefault(false);
	sourceForm->addRow(browse);
	connect(browse, &QPushButton::clicked, this, [this] {
		if (m_kind->currentIndex() == 1)
		{
			if (!m_materialSource.archive || !m_materialSource.archive->isOpen())
			{
				report(QCoreApplication::translate("ModelAssemblyDialog", "Open a package before choosing a package model."));
				return;
			}
			QStringList models;
			for (const auto &entry : m_materialSource.archive->entries())
			{
				const auto name = entry.virtualPath.toLower();
				if (entry.kind == PackageEntryKind::File &&
					(name.endsWith(".mesh.json") || name.endsWith(".obj") || name.endsWith(".mdl") || name.endsWith(".md2") ||
					 name.endsWith(".md3") || name.endsWith(".mdc") || name.endsWith(".mdr") || name.endsWith(".mds") ||
					 name.endsWith(".mdm") || name.endsWith(".md5mesh") || name.endsWith(".glm") || name.endsWith(".iqm") ||
					 name.endsWith(".ase") || name.endsWith(".lwo") || name.endsWith(".fm") || name.endsWith(".kvx") ||
					 name.endsWith(".gltf") || name.endsWith(".glb")))
				{
					models << entry.virtualPath;
				}
			}
			models.removeDuplicates();
			models.sort(Qt::CaseInsensitive);
			if (models.isEmpty())
			{
				report(QCoreApplication::translate("ModelAssemblyDialog", "The current package has no supported model entries."));
				return;
			}
			bool accepted = false;
			const auto selected =
				QInputDialog::getItem(this, QCoreApplication::translate("ModelAssemblyDialog", "Choose Package Model"),
									  QCoreApplication::translate("ModelAssemblyDialog", "Model source"), models, 0, false, &accepted);
			if (accepted)
			{
				m_source->setText(selected);
			}
			return;
		}
		const auto path = QFileDialog::getOpenFileName(
			this, QCoreApplication::translate("ModelAssemblyDialog", "Choose Assembly Model"), m_source->text(),
			QCoreApplication::translate(
				"ModelAssemblyDialog",
				"Models (*.mesh.json *.obj *.mdl *.md2 *.md3 *.mdc *.mdr *.mds *.mdm *.md5mesh *.glm *.iqm *.ase *.lwo *.fm *.kvx *.gltf *.glb)"));
		if (!path.isEmpty())
		{
			m_kind->setCurrentIndex(0);
			m_source->setText(path);
		}
	});
	partPage->addSection(QStringLiteral("source"), QCoreApplication::translate("ModelAssemblyDialog", "Source"), sourceBody);

	auto [skinBody, skinForm] = makeSectionForm();
	addSkinControls(skinForm);
	partPage->addSection(QStringLiteral("skin"), QCoreApplication::translate("ModelAssemblyDialog", "Materials & Skin"), skinBody);

	auto [transformBody, transformForm] = makeSectionForm();
	m_parent = new QComboBox;
	m_parent->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_parent->setMinimumContentsLength(10);
	field(transformForm, QCoreApplication::translate("ModelAssemblyDialog", "Parent part"), m_parent, "assemblyParent");
	m_tag = new QComboBox;
	m_tag->setEditable(true);
	m_tag->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_tag->setMinimumContentsLength(10);
	m_tag->lineEdit()->setMaxLength(63);
	m_tag->lineEdit()->setLayoutDirection(Qt::LeftToRight);
	field(transformForm, QCoreApplication::translate("ModelAssemblyDialog", "Parent tag"), m_tag, "assemblyTag");
	connect(m_parent, &QComboBox::currentIndexChanged, this, [this] {
		if (!m_refreshing)
		{
			refreshTags();
		}
	});
	field(transformForm, QCoreApplication::translate("ModelAssemblyDialog", "Local translation"),
		  vectorFields(m_translation, QCoreApplication::translate("ModelAssemblyDialog", "Local translation"), "assemblyTranslate"),
		  "assemblyTranslation");
	field(transformForm, QCoreApplication::translate("ModelAssemblyDialog", "Local rotation in degrees"),
		  vectorFields(m_rotation, QCoreApplication::translate("ModelAssemblyDialog", "Local rotation"), "assemblyRotate"),
		  "assemblyRotation");
	m_scale = number(.000001, 1000, 1, 6);
	field(transformForm, QCoreApplication::translate("ModelAssemblyDialog", "Uniform scale"), m_scale, "assemblyScale");
	m_spin = number(-10000, 10000, 0, 2);
	m_spin->setToolTip(QCoreApplication::translate("ModelAssemblyDialog", "Preview spin about the part's own X axis, as Quake III rolls a "
																		 "weapon's barrel model. Native exports leave it out."));
	field(transformForm, QCoreApplication::translate("ModelAssemblyDialog", "Spin about X (rpm)"), m_spin, "assemblySpin");
	m_spin->setAccessibleDescription(m_spin->toolTip());
	partPage->addSection(QStringLiteral("attachment"), QCoreApplication::translate("ModelAssemblyDialog", "Attachment & Transform"),
						 transformBody);

	auto [animBody, animForm] = makeSectionForm();
	m_first = new QSpinBox;
	m_first->setLayoutDirection(Qt::LeftToRight);
	m_first->setRange(0, 1023);
	field(animForm, QCoreApplication::translate("ModelAssemblyDialog", "First frame"), m_first, "assemblyFirstFrame");
	m_last = new QSpinBox;
	m_last->setLayoutDirection(Qt::LeftToRight);
	m_last->setRange(-1, 1023);
	m_last->setSpecialValueText(QCoreApplication::translate("ModelAssemblyDialog", "Last available"));
	m_last->setValue(-1);
	field(animForm, QCoreApplication::translate("ModelAssemblyDialog", "Last frame"), m_last, "assemblyLastFrame");
	m_fps = number(0, 1000, 10);
	field(animForm, QCoreApplication::translate("ModelAssemblyDialog", "Frames per second"), m_fps, "assemblyFps");
	m_phase = number(0, 1000000, 0);
	field(animForm, QCoreApplication::translate("ModelAssemblyDialog", "Phase in frames"), m_phase, "assemblyPhase");
	m_loop = new QCheckBox;
	field(animForm, QCoreApplication::translate("ModelAssemblyDialog", "Loop this part"), m_loop, "assemblyLoop");
	m_interpolate = new QCheckBox;
	field(animForm, QCoreApplication::translate("ModelAssemblyDialog", "Interpolate this part"), m_interpolate, "assemblyInterpolate");
	partPage->addSection(QStringLiteral("animation"), QCoreApplication::translate("ModelAssemblyDialog", "Playback & Frames"), animBody);

	auto *apply = new QPushButton(QCoreApplication::translate("ModelAssemblyDialog", "Apply"));
	apply->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Apply Part"));
	apply->setToolTip(
		QCoreApplication::translate("ModelAssemblyDialog", "Commit the part's source, attachment, transform and playback settings."));
	apply->setObjectName(QStringLiteral("assemblyApplyPart"));
	apply->setProperty("primary", true);
	apply->setAutoDefault(false);
	connect(apply, &QPushButton::clicked, this, [this] { applyInspector(); });
	partPage->addWidget(apply);

	m_inspectorScroll = partPage->findChild<QScrollArea *>();
	if (m_inspectorScroll)
	{
		m_inspectorScroll->setObjectName(QStringLiteral("assemblyInspectorScroll"));
	}
	sidebar->addPage(partPage);

	auto *optionsPage = new SidebarPage(
		QStringLiteral("options"), QStringLiteral("sliders"), QCoreApplication::translate("ModelAssemblyDialog", "Options"),
		QCoreApplication::translate("ModelAssemblyDialog", "Preview interpolation, bake collision, muzzle flash, and local recovery."));
	auto [bakeOptBody, bakeOptForm] = makeSectionForm();
	auto *interpolationLabel = new QLabel(QCoreApplication::translate("ModelAssemblyDialog", "&Attachment blend"));
	interpolationLabel->setWordWrap(true);
	m_tagInterpolation = new QComboBox;
	m_tagInterpolation->setObjectName(QStringLiteral("assemblyTagInterpolation"));
	m_tagInterpolation->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_tagInterpolation->setMinimumContentsLength(10);
	m_tagInterpolation->addItem(QCoreApplication::translate("ModelAssemblyDialog", "Quake III renderer"),
								int(ModelTagInterpolation::Quake3Renderer));
	m_tagInterpolation->addItem(QCoreApplication::translate("ModelAssemblyDialog", "Shortest arc"), int(ModelTagInterpolation::ShortestArc));
	m_tagInterpolation->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Attachment tag interpolation"));
	m_tagInterpolation->setAccessibleDescription(QCoreApplication::translate(
		"ModelAssemblyDialog", "How attachment tags blend between stored frames in the preview and in bakes."));
	m_tagInterpolation->setToolTip(QCoreApplication::translate(
		"ModelAssemblyDialog", "Quake III renderer blends origin and each axis linearly, then normalises each axis, as the game does. "
							   "Shortest arc rotates along the shortest path and keeps the basis rigid."));
	interpolationLabel->setBuddy(m_tagInterpolation);
	bakeOptForm->addRow(interpolationLabel, m_tagInterpolation);
	connect(m_tagInterpolation, &QComboBox::currentIndexChanged, this, [this] {
		if (m_refreshing || m_working)
			return;
		QString error;
		applyTagInterpolation(static_cast<ModelTagInterpolation>(m_tagInterpolation->currentData().toInt()), &error);
	});
	m_includeCollision = new QCheckBox(QCoreApplication::translate("ModelAssemblyDialog", "Include part collision in bakes"));
	m_includeCollision->setObjectName(QStringLiteral("assemblyIncludeCollision"));
	m_includeCollision->setAccessibleName(m_includeCollision->text());
	m_includeCollision->setToolTip(QCoreApplication::translate(
		"ModelAssemblyDialog", "Carry each part's collision boxes and hulls into Bake Pose to Mesh, Export Pose and the animation bakes, "
							   "placed as the parts are and named part_volume. Animation bakes give each one a pose per sample."));
	m_includeCollision->setAccessibleDescription(m_includeCollision->toolTip());
	bakeOptForm->addRow(m_includeCollision);
	m_showFlash = new QCheckBox(QCoreApplication::translate("ModelAssemblyDialog", "Show muzzle flash"));
	m_showFlash->setObjectName(QStringLiteral("assemblyShowFlash"));
	m_showFlash->setChecked(true);
	m_showFlash->setAccessibleName(m_showFlash->text());
	m_showFlash->setToolTip(QCoreApplication::translate(
		"ModelAssemblyDialog", "Draw parts attached to a tag_flash. Quake III shows a weapon's flash only for a moment after each shot; "
							   "clear this to see the weapon between shots. Bakes and packages are not affected."));
	m_showFlash->setAccessibleDescription(m_showFlash->toolTip());
	bakeOptForm->addRow(m_showFlash);
	connect(m_showFlash, &QCheckBox::toggled, this, [this] {
		if (m_refreshing)
			return;
		refresh(false);
		applyMaterialImages();
	});
	optionsPage->addSection(QStringLiteral("previewBake"), QCoreApplication::translate("ModelAssemblyDialog", "Preview & Bake"),
							bakeOptBody);

	auto *recoveryBody = new QWidget;
	auto *recoveryLayout = new QVBoxLayout(recoveryBody);
	recoveryLayout->setContentsMargins(0, 0, 0, 0);
	recoveryLayout->setSpacing(4);
	m_recoveryEnabled = new QCheckBox(QCoreApplication::translate("ModelAssemblyDialog", "Keep local recovery copies"));
	m_recoveryEnabled->setObjectName(QStringLiteral("assemblyRecoveryEnabled"));
	m_recoveryEnabled->setAccessibleName(m_recoveryEnabled->text());
	m_recoveryEnabled->setToolTip(QCoreApplication::translate(
		"ModelAssemblyDialog", "Keep committed assembly edits, selected part and timeline position locally. Model inputs are linked, not "
							   "copied. This preference is shared with the Mesh Editor."));
	m_recoveryEnabled->setChecked(StudioSettings().modelRecoveryEnabled());
	recoveryLayout->addWidget(m_recoveryEnabled);
	m_recoveryStatus = new QLabel;
	m_recoveryStatus->setObjectName(QStringLiteral("assemblyRecoveryStatus"));
	m_recoveryStatus->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly recovery status"));
	m_recoveryStatus->setTextFormat(Qt::PlainText);
	m_recoveryStatus->setWordWrap(true);
	recoveryLayout->addWidget(m_recoveryStatus);
	optionsPage->addSection(QStringLiteral("recovery"), QCoreApplication::translate("ModelAssemblyDialog", "Local Recovery"), recoveryBody);
	sidebar->addPage(optionsPage);

	const int contentMin = m_inspectorScroll && m_inspectorScroll->widget() ? m_inspectorScroll->widget()->minimumSizeHint().width() : 280;
	const int initialSidebarWidth = std::max(340, contentMin + sidebar->foldedWidth() + 96);
	sidebar->setExpandedWidth(initialSidebarWidth);
	splitter->addWidget(sidebar);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({185, 630, initialSidebarWidth});
	m_status = new LiveStatusLabel;
	m_status->setObjectName(QStringLiteral("assemblyStatus"));
	m_status->setTextFormat(Qt::PlainText);
	m_status->setWordWrap(true);
	m_status->setAccessibleName(QCoreApplication::translate("ModelAssemblyDialog", "Assembly status"));
	layout->addWidget(m_status);
	m_recoveryTimer = new QTimer(this);
	m_recoveryTimer->setInterval(5000);
	connect(m_recoveryTimer, &QTimer::timeout, this, [this] { checkpointRecovery(); });
	connect(m_recoveryEnabled, &QCheckBox::toggled, this, [this](bool enabled) {
		StudioSettings settings;
		settings.setModelRecoveryEnabled(enabled);
		settings.sync();
		if (enabled)
		{
			checkpointRecovery();
		}
		else
		{
			if (m_recoveryWriter)
			{
				m_recoveryWriter->pause();
			}
			m_recoveryStatus->setText(
				QCoreApplication::translate("ModelAssemblyDialog", "Local recovery is off. Existing copies are retained."));
		}
	});
	m_recoveryTimer->start();

	m_timer = new QTimer(this);
	m_timer->setInterval(66);
	connect(m_timer, &QTimer::timeout, this, [this] {
		// Let a displayed pose finish rendering before replacing its mesh.
		// The elapsed clock skips obsolete samples on slower machines.
		if (m_working || m_playbackPending || m_preview->isRendering())
		{
			return;
		}
		samplePlayback(std::min(1000000.0, m_playStart + m_clock.elapsed() / 1000.0));
	});
	connect(m_time, &QDoubleSpinBox::valueChanged, this, [this](double time) {
		if (m_refreshing)
		{
			return;
		}
		play(false);
		QString error;
		setTime(time, &error);
	});
	connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
		if (!m_refreshing && item && !m_working)
		{
			selectPart(item->data(0, Qt::UserRole).toString());
		}
	});
	connect(m_preview, &ModelViewport::trianglePicked, this, [this](int surface, int, int) {
		// The preview may leave out hidden flash surfaces.
		const int posed = m_displaySurfaces.value(surface, -1);
		if (!m_working && posed >= 0 && posed < m_pose.surfaceParts.size())
		{
			const int partIndex = m_pose.surfaceParts[posed];
			const auto &parts = m_document.assembly().parts;
			if (partIndex >= 0 && partIndex < parts.size())
				selectPart(parts[partIndex].id);
		}
	});
	m_materialWorker = new ModelMaterialWorker(this);
	m_materialWorker->started = [this] {
		m_materialStatus->setText(QCoreApplication::translate("ModelAssemblyDialog", "Loading material previews…"));
	};
	m_materialWorker->progress = [this](int done, int total) {
		m_materialStatus->setText(QCoreApplication::translate("ModelAssemblyDialog", "Material previews: %1 of %2").arg(done).arg(total));
	};
	m_materialWorker->completed = [this](const ModelMaterialResult &result) {
		m_materialAssets = result.assets;
		m_materialImages.clear();
		for (int surface = 0; surface < m_pose.mesh.surfaces.size(); ++surface)
		{
			const auto key = modelPreviewSurfaceMaterialKey(surface);
			for (const auto &material : result.assets.materials)
				if (material.key == key && material.ready())
				{
					m_materialImages.insert(surface, material.image);
					break;
				}
		}
		applyMaterialImages();
		// One message per count, so each takes its own plural form.
		const int ready = int(result.assets.readyCount()), problems = int(result.assets.problemCount());
		m_materialStatus->setText(result.error.isEmpty()
									  ? QCoreApplication::translate("ModelAssemblyDialog", "%Ln material preview(s) ready; %1", nullptr, ready)
											.arg(QCoreApplication::translate("ModelAssemblyDialog", "%Ln problem(s)", nullptr, problems))
									  : result.error);
		refreshDetails();
	};
	connect(m_render, &QComboBox::currentIndexChanged, this, [this] { refreshMaterials(); });
	refresh();
	newPart();
	fitDialogToScreen(this, QSize(1180, 760));
}
ModelAssemblyDialog::~ModelAssemblyDialog()
{
	m_recoveryTimer->stop();
	// Playback samples report to this dialog: cancel and wait for every live thread.
	for (const auto &cancel : std::as_const(m_playbackCancels))
	{
		if (cancel)
			*cancel = true;
	}
	for (const auto &thread : std::as_const(m_playbackThreads))
	{
		if (thread)
			thread->wait();
	}
	m_playbackThreads.clear();
	m_playbackCancels.clear();
	if (!m_approvedClose)
	{
		checkpointRecovery();
	}
	// Flush while the document and callbacks still exist. QObject then owns only
	// retired writers, which cannot resurrect an explicitly discarded copy.
	delete m_recoveryWriter;
	m_recoveryWriter = nullptr;
}

void ModelAssemblyDialog::report(const QString &message, LiveStatus kind)
{
	m_status->setText(message, kind);
}
bool ModelAssemblyDialog::performWork(const QString &title, ModelTask task, QString *error, bool durableWrite)
{
	if (m_working)
	{
		if (error)
		{
			*error = QCoreApplication::translate("ModelAssemblyDialog", "Wait for the current assembly operation to finish.");
		}
		return false;
	}
	m_working = true;
	const QPointer<QWidget> focus = focusWidget();
	QWidget *activeModal = QApplication::activeModalWidget();
	const QPointer<QWidget> childModal = (activeModal && activeModal != this && isAncestorOf(activeModal)) ? activeModal : nullptr;
	if (childModal)
		childModal->setEnabled(false);
	m_toolbar->setEnabled(false);
	m_inspector->setEnabled(false);
	m_tree->setEnabled(false);
	m_timeline->setEnabled(false);
	m_recoveryEnabled->setEnabled(false);
	QString failure;
	report(title);
	const bool success = runModelTask(childModal ? childModal.data() : static_cast<QWidget *>(this), title, std::move(task), &failure, durableWrite, &m_cancelWork);
	m_working = false;
	if (childModal)
		childModal->setEnabled(true);
	m_toolbar->setEnabled(true);
	m_inspector->setEnabled(true);
	m_tree->setEnabled(true);
	m_timeline->setEnabled(true);
	m_recoveryEnabled->setEnabled(true);
	if (focus && focus->isEnabled() && !m_closeAfterWork)
	{
		focus->setFocus(Qt::OtherFocusReason);
	}
	if (error)
	{
		*error = failure;
	}
	if (!success)
	{
		report(failure, LiveStatus::Problem);
	}
	if (m_closeAfterWork)
	{
		m_closeAfterWork = false;
		QTimer::singleShot(0, this, [this] { close(); });
	}
	else if (m_contextPending)
	{
		m_contextPending = false;
		QTimer::singleShot(0, this, [this] {
			QString e;
			reloadInputs(&e);
		});
	}
	return success;
}
bool ModelAssemblyDialog::adopt(ModelAssemblyDocument candidate, QString *error, bool replacement,
								const ModelAssemblyRecoverySnapshot *recovery, const QString &preservedCopy)
{
	if (m_working)
	{
		if (error)
		{
			*error = QCoreApplication::translate("ModelAssemblyDialog", "Wait for the current assembly operation to finish.");
		}
		return false;
	}
	play(false);
	ModelAssemblyResolved resolved;
	ModelAssemblyPose pose;
	QString inputError;
	const ModelAssemblyContext context{candidate.directory(), m_materialSource.archive, m_materialSource.paletteId};
	const double seconds = recovery ? recovery->seconds : m_seconds;
	// Missing inputs do not discard a valid recipe. Cancellation still leaves
	// the complete document, selection and preview unchanged.
	if (!candidate.assembly().parts.isEmpty())
	{
		if (!performWork(
				QCoreApplication::translate("ModelAssemblyDialog", "Resolve Assembly Inputs"),
				[&](QString *failure, const ModelWorkControl &control) {
					if (!resolveModelAssembly(candidate.assembly(), context, &resolved, &inputError, control) ||
						!sampleModelAssembly(candidate.assembly(), resolved, seconds, &pose, &inputError, control))
					{
						resolved = {};
						pose = {};
						if (control.cancelled && control.cancelled())
						{
							*failure = inputError;
							return false;
						}
					}
					return true;
				},
				error))
		{
			return false;
		}
	}
	if (replacement)
	{
		retireRecovery(preservedCopy);
		m_recoveredSourceHash = recovery ? recovery->sourceSha256 : QByteArray();
	}
	m_document = std::move(candidate);
	m_seconds = seconds;
	m_resolved = std::move(resolved);
	m_pose = std::move(pose);
	m_previewError = inputError;
	m_materialWorker->reset();
	m_materialImages.clear();
	m_materialAssets = {};
	refresh();
	refreshMaterials();
	checkpointRecovery();
	watchAssemblyFiles();
	if (error)
	{
		*error = inputError;
	}
	return true;
}
bool ModelAssemblyDialog::setAssembly(const ModelAssembly &assembly, const QString &directory, QString *error)
{
	ModelAssemblyDocument candidate;
	if (!candidate.setAssembly(assembly, directory, error))
	{
		return false;
	}
	return adopt(std::move(candidate), error, true);
}
bool ModelAssemblyDialog::openSource(const QString &path, QString *error)
{
	play(false);
	ModelAssemblyDocument candidate;
	if (!performWork(
			QCoreApplication::translate("ModelAssemblyDialog", "Open Assembly"),
			[&](QString *failure, const ModelWorkControl &control) { return candidate.load(path, failure, control); }, error))
	{
		return false;
	}
	return adopt(std::move(candidate), error, true);
}
bool ModelAssemblyDialog::saveSource(const QString &path, bool overwrite, QString *error)
{
	play(false);
	auto candidate = m_document;
	const auto archive = m_materialSource.archive;
	if (!performWork(
			QCoreApplication::translate("ModelAssemblyDialog", "Save Assembly"),
			[&](QString *failure, const ModelWorkControl &control) {
				return candidate.save(path, overwrite, failure, control, false, archive);
			},
			error, true))
	{
		return false;
	}
	m_document = std::move(candidate);
	retireRecovery();
	refresh(false);
	report(QCoreApplication::translate("ModelAssemblyDialog", "Saved assembly source: %1").arg(m_document.path()), LiveStatus::Result);
	return true;
}
bool ModelAssemblyDialog::applyPart(const QString &previousId, const ModelAssemblyPart &part, QString *error)
{
	auto candidate = m_document;
	if (!candidate.setPart(previousId, part, error))
	{
		if (error)
		{
			report(*error, LiveStatus::Problem);
		}
		return false;
	}
	return adopt(std::move(candidate), error);
}
bool ModelAssemblyDialog::applyTagInterpolation(ModelTagInterpolation mode, QString *error)
{
	if (mode == m_document.assembly().tagInterpolation)
		return true;
	auto candidate = m_document;
	if (!candidate.setTagInterpolation(mode, error) || !adopt(std::move(candidate), error))
	{
		refresh(false);
		if (error)
			report(*error, LiveStatus::Problem);
		return false;
	}
	if (m_previewError.isEmpty())
		report(mode == ModelTagInterpolation::Quake3Renderer
				   ? QCoreApplication::translate("ModelAssemblyDialog", "Attachment tags now blend as the Quake III renderer does.")
				   : QCoreApplication::translate("ModelAssemblyDialog", "Attachment tags now blend along the shortest arc."),
			   LiveStatus::Result);
	return true;
}
bool ModelAssemblyDialog::includesCollision() const
{
	return m_includeCollision && m_includeCollision->isChecked();
}
void ModelAssemblyDialog::setIncludeCollision(bool include)
{
	if (m_includeCollision)
		m_includeCollision->setChecked(include);
}
bool ModelAssemblyDialog::removeBranch(const QString &id, QString *error)
{
	auto candidate = m_document;
	if (!candidate.removeBranch(id, error))
	{
		if (error)
		{
			report(*error, LiveStatus::Problem);
		}
		return false;
	}
	return adopt(std::move(candidate), error);
}
bool ModelAssemblyDialog::undo(QString *error)
{
	auto candidate = m_document;
	return candidate.undo() && adopt(std::move(candidate), error);
}
bool ModelAssemblyDialog::redo(QString *error)
{
	auto candidate = m_document;
	return candidate.redo() && adopt(std::move(candidate), error);
}
bool ModelAssemblyDialog::reloadInputs(QString *error)
{
	if (!adopt(m_document, error))
	{
		return false;
	}
	return m_document.assembly().parts.isEmpty() || previewReady();
}
bool ModelAssemblyDialog::setTime(double seconds, QString *error)
{
	const auto assembly = m_document.assembly();
	const auto resolved = m_resolved;
	ModelAssemblyPose candidate;
	if (!performWork(
			QCoreApplication::translate("ModelAssemblyDialog", "Sample Assembly Pose"),
			[&](QString *failure, const ModelWorkControl &control) {
				return sampleModelAssembly(assembly, resolved, seconds, &candidate, failure, control);
			},
			error))
	{
		const QSignalBlocker block(m_time);
		m_time->setValue(m_seconds);
		return false;
	}
	m_seconds = seconds;
	m_pose = std::move(candidate);
	refresh(false);
	applyMaterialImages();
	return true;
}
void ModelAssemblyDialog::samplePlayback(double seconds)
{
	// Prune completed playback threads before spawning another.
	for (int i = int(m_playbackThreads.size()) - 1; i >= 0; --i)
	{
		if (!m_playbackThreads[i] || m_playbackThreads[i]->isFinished())
		{
			m_playbackThreads.removeAt(i);
			m_playbackCancels.removeAt(i);
		}
	}
	const auto assembly = m_document.assembly();
	const auto resolved = m_resolved;
	const quint64 generation = m_playbackGeneration;
	auto cancel = std::make_shared<std::atomic_bool>(false);
	m_playbackPending = true;
	const QPointer<ModelAssemblyDialog> self(this);
	auto *thread = QThread::create([self, assembly, resolved, seconds, generation, cancel] {
		ModelAssemblyPose pose;
		QString failure;
		ModelWorkControl control;
		control.cancelled = [cancel] { return cancel->load(); };
		const bool ok = sampleModelAssembly(assembly, resolved, seconds, &pose, &failure, control);
		if (!self)
			return;
		QMetaObject::invokeMethod(
			self.data(),
			[self, generation, seconds, ok, pose = std::move(pose), failure]() mutable {
				if (self)
					self->finishPlaybackSample(generation, seconds, ok, std::move(pose), failure);
			},
			Qt::QueuedConnection);
	});
	m_playbackThreads.append(thread);
	m_playbackCancels.append(cancel);
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();
}
void ModelAssemblyDialog::finishPlaybackSample(quint64 generation, double seconds, bool ok, ModelAssemblyPose pose, const QString &failure)
{
	m_playbackPending = false;
	// Stopped, restarted or edited since the sample began: it is stale.
	if (generation != m_playbackGeneration || !m_timer->isActive() || m_working)
	{
		return;
	}
	if (!ok)
	{
		play(false);
		report(failure, LiveStatus::Problem);
		return;
	}
	m_seconds = seconds;
	m_pose = std::move(pose);
	refresh(false);
	applyMaterialImages();
	if (seconds >= 1000000.0)
	{
		play(false);
	}
}
bool ModelAssemblyDialog::exportPose(const QString &path, bool overwrite, QString *error)
{
	play(false);
	const auto assembly = m_document.assembly();
	const auto resolved = m_resolved;
	const auto source = m_document.recoverySource().isEmpty() ? m_document.path() : m_document.recoverySource();
	const auto archive = m_materialSource.archive;
	const auto seconds = m_seconds;
	const bool includeCollision = includesCollision();
	ModelExportReport result;
	if (!performWork(
			QCoreApplication::translate("ModelAssemblyDialog", "Export Assembly Pose"),
			[&](QString *failure, const ModelWorkControl &control) {
				return exportModelAssemblyPose(assembly, resolved, seconds, path, source, overwrite, false, failure, control, &result, archive,
											   includeCollision);
			},
			error, true))
	{
		return false;
	}
	report(QCoreApplication::translate("ModelAssemblyDialog", "Exported pose: %1. %2").arg(path, result.notes.join(QLatin1Char(' '))),
		   LiveStatus::Result);
	return true;
}
void ModelAssemblyDialog::checkpointRecovery()
{
	if (!m_document.isModified())
	{
		retireRecovery();
		return;
	}
	if (!m_recoveryEnabled->isChecked() || m_approvedClose)
	{
		return;
	}
	if (!m_recoveryWriter)
	{
		m_recoveryWriter = new ModelAssemblyRecoveryWriter(modelAssemblyRecoveryDirectory(), this);
		m_recoveryWriter->finished = [this](const QString &path, const QString &error) {
			if (!m_recoveryEnabled->isChecked())
			{
				return;
			}
			m_recoveryStatus->setText(error.isEmpty() ? QCoreApplication::translate("ModelAssemblyDialog", "Local recovery copy ready.")
													  : error);
			m_recoveryStatus->setToolTip(path);
		};
	}
	ModelAssemblyRecoverySnapshot snapshot;
	snapshot.assembly = m_document.assembly();
	snapshot.directory = m_document.directory();
	snapshot.selectedPart = m_document.selectedPart();
	snapshot.seconds = m_seconds;
	snapshot.sourcePath = m_document.path().isEmpty() ? m_document.recoverySource() : m_document.path();
	snapshot.sourceSha256 = m_document.path().isEmpty() ? m_recoveredSourceHash : m_document.sourceFingerprint();
	if (m_recoveryWriter->checkpoint(std::move(snapshot)))
	{
		m_recoveryStatus->setText(QCoreApplication::translate("ModelAssemblyDialog", "Updating local recovery…"));
	}
}
bool ModelAssemblyDialog::recoveryBusy() const
{
	return m_recoveryWriter && m_recoveryWriter->busy();
}
QString ModelAssemblyDialog::recoveryPath() const
{
	return m_recoveryWriter ? m_recoveryWriter->path() : QString();
}
void ModelAssemblyDialog::retireRecovery(const QString &preservedCopy)
{
	if (!m_recoveryWriter)
	{
		return;
	}
	auto *writer = m_recoveryWriter;
	m_recoveryWriter = nullptr;
	writer->retired = [writer] { writer->deleteLater(); };
	m_recoveryStatus->clear();
	m_recoveryStatus->setToolTip({});
	if (modelPathsReferToSameFile(writer->path(), preservedCopy))
	{
		writer->preserve();
	}
	else
	{
		writer->retire();
	}
}
bool ModelAssemblyDialog::restoreRecovery(const QString &path, const QByteArray &sha256, QString *error)
{
	play(false);
	ModelAssemblyDocument candidate;
	ModelAssemblyRecoverySnapshot snapshot;
	if (!performWork(
			QCoreApplication::translate("ModelAssemblyDialog", "Restore Assembly Recovery"),
			[&](QString *failure, const ModelWorkControl &control) {
				return restoreModelAssemblyRecovery(path, sha256, &candidate, &snapshot, failure, control);
			},
			error))
	{
		return false;
	}
	return adopt(std::move(candidate), error, true, &snapshot, path);
}
void ModelAssemblyDialog::chooseRecovery()
{
	if (m_working)
	{
		return;
	}
	play(false);
	if (!maybeSave())
	{
		return;
	}
	m_recoveryTimer->stop();
	auto restored = chooseModelAssemblyRecovery(this, modelAssemblyRecoveryDirectory());
	m_recoveryTimer->start();
	if (!restored)
	{
		return;
	}
	QString error;
	if (adopt(std::move(restored->document), &error, true, &restored->snapshot, restored->record.path))
	{
		report(QCoreApplication::translate("ModelAssemblyDialog", "Recovered an unsaved assembly draft. Save it to a new source path.") +
			   (error.isEmpty() ? QString() : QLatin1Char(' ') + error));
	}
}
void ModelAssemblyDialog::selectPart(const QString &id)
{
	if (m_working)
	{
		return;
	}
	m_document.selectPart(id);
	const QSignalBlocker block(m_tree);
	QTreeWidgetItemIterator it(m_tree);
	while (*it)
	{
		if ((*it)->data(0, Qt::UserRole).toString() == m_document.selectedPart())
		{
			m_tree->setCurrentItem(*it);
			break;
		}
		++it;
	}
	refreshInspector();
	refreshSelection();
}
void ModelAssemblyDialog::refresh(bool rebuildTree)
{
	m_refreshing = true;
	setWindowTitle(QCoreApplication::translate("ModelAssemblyDialog", "Model Assembly — %1%2")
					   .arg(m_document.assembly().name, m_document.isModified() ? QStringLiteral(" *") : QString()));
	m_undo->setEnabled(m_document.canUndo());
	m_redo->setEnabled(m_document.canRedo());
	m_remove->setEnabled(!m_document.selectedPart().isEmpty());
	m_bake->setEnabled(previewReady());
	m_export->setEnabled(previewReady());
	m_bakeAnimation->setEnabled(previewReady());
	m_exportAnimation->setEnabled(previewReady());
	m_play->setEnabled(previewReady() && !m_reducedMotion);
	m_time->setEnabled(previewReady());
	m_time->setValue(m_seconds);
	m_tagInterpolation->setCurrentIndex(std::max(0, m_tagInterpolation->findData(int(m_document.assembly().tagInterpolation))));
	if (rebuildTree)
	{
		m_tree->clear();
		QVector<int> order;
		validateModelAssembly(m_document.assembly(), nullptr, &order);
		QHash<QString, QTreeWidgetItem *> items;
		for (int index : order)
		{
			const auto &part = m_document.assembly().parts[index];
			auto *item = part.parent.isEmpty() ? new QTreeWidgetItem(m_tree) : new QTreeWidgetItem(items.value(part.parent));
			item->setText(0, part.id);
			item->setData(0, Qt::UserRole, part.id);
			item->setToolTip(
				0, part.parent.isEmpty()
					   ? part.source
					   : QCoreApplication::translate("ModelAssemblyDialog", "%1 at %2 / %3").arg(part.source, part.parent, part.tag));
			items.insert(part.id, item);
		}
		m_tree->expandAll();
		if (items.contains(m_document.selectedPart()))
		{
			m_tree->setCurrentItem(items.value(m_document.selectedPart()));
		}
		refreshInspector();
	}
	if (previewReady())
	{
		m_preview->setMesh(displayMesh(), m_preview->hasMesh());
	}
	else
	{
		m_displaySurfaces.clear();
		m_preview->clearMesh();
	}
	refreshSelection();
	refreshDetails();
	m_refreshing = false;
	if (isVisible())
	{
		fitAssemblySidebarWidth(m_inspector, m_inspectorScroll);
		QTimer::singleShot(0, this, [this] { fitAssemblySidebarWidth(m_inspector, m_inspectorScroll); });
	}
	report(!m_previewError.isEmpty() ? QCoreApplication::translate("ModelAssemblyDialog", "Preview unavailable: %1").arg(m_previewError)
		   : m_document.assembly().parts.isEmpty()
			   ? QCoreApplication::translate("ModelAssemblyDialog", "Add a root model to start an assembly.")
			   : QCoreApplication::translate("ModelAssemblyDialog", "%1 · %2 · %3 · %4 s", "part, vertex and triangle counts, then the time")
					 .arg(QCoreApplication::translate("ModelAssemblyDialog", "%Ln part(s)", nullptr, int(m_document.assembly().parts.size())),
						  QCoreApplication::translate("ModelAssemblyDialog", "%Ln vert(ex)(ices)", nullptr, int(m_pose.mesh.vertexCount)),
						  QCoreApplication::translate("ModelAssemblyDialog", "%Ln triangle(s)", nullptr, int(m_pose.mesh.triangleCount)))
					 .arg(localeNumber(m_seconds, 3, 'f')));
}
void ModelAssemblyDialog::refreshInspector()
{
	const bool wasRefreshing = m_refreshing;
	m_refreshing = true;
	ModelAssemblyPart selected;
	for (const auto &part : m_document.assembly().parts)
	{
		if (part.id == m_document.selectedPart())
		{
			selected = part;
			break;
		}
	}
	m_editingId = selected.id;
	m_id->setText(selected.id);
	m_source->setText(selected.source);
	m_kind->setCurrentIndex(selected.sourceKind == ModelAssemblySource::File ? 0 : 1);
	refreshSkinControls(selected);
	m_parent->clear();
	m_parent->addItem(QCoreApplication::translate("ModelAssemblyDialog", "Root (no parent)"), QString());
	for (const auto &part : m_document.assembly().parts)
	{
		if (part.id != selected.id)
		{
			m_parent->addItem(part.id, part.id);
		}
	}
	m_parent->setCurrentIndex(std::max(0, m_parent->findData(selected.parent)));
	refreshTags(selected.tag);
	setVector(m_translation, selected.translation);
	setVector(m_rotation, selected.rotation);
	m_scale->setValue(selected.scale);
	m_spin->setValue(selected.spinRpm);
	m_first->setValue(selected.firstFrame);
	m_last->setValue(selected.lastFrame);
	m_fps->setValue(selected.framesPerSecond);
	m_phase->setValue(selected.phase);
	m_loop->setChecked(selected.loop);
	m_interpolate->setChecked(selected.interpolate);
	const auto &native = m_document.assembly().q3Animation;
	const bool nativePart = native && (native->lowerPart == selected.id || native->upperPart == selected.id);
	for (QWidget *field : std::array<QWidget *, 5>{m_first, m_last, m_fps, m_phase, m_loop})
		field->setEnabled(!nativePart);
	m_refreshing = wasRefreshing;
}
void ModelAssemblyDialog::refreshTags(const QString &selected)
{
	m_tag->clear();
	const auto parent = m_parent->currentData().toString();
	m_tag->setEnabled(!parent.isEmpty());
	for (const auto &input : m_resolved.inputs)
	{
		if (input.part != parent)
		{
			continue;
		}
		QSet<QString> seen;
		for (const auto &tag : input.mesh.tags)
		{
			if (!seen.contains(tag.name))
			{
				m_tag->addItem(tag.name);
				seen.insert(tag.name);
			}
		}
		// A skeletal parent offers every joint as joint:<name>.
		for (const auto &joint : input.mesh.skeleton.joints)
		{
			const auto name = modelAssemblyJointPrefix() + joint.name;
			if (!seen.contains(name) && name.size() <= 63)
			{
				m_tag->addItem(name);
				seen.insert(name);
			}
		}
	}
	if (!selected.isEmpty())
	{
		m_tag->setCurrentText(selected);
	}
}
ModelMesh ModelAssemblyDialog::displayMesh()
{
	m_displaySurfaces.clear();
	const auto &parts = m_document.assembly().parts;
	const auto flash = [&](int surface) {
		const int part = m_pose.surfaceParts.value(surface, -1);
		return part >= 0 && part < parts.size() && parts[part].tag == QStringLiteral("tag_flash");
	};
	bool hide = m_showFlash && !m_showFlash->isChecked();
	// Never hide everything: an assembly of flashes alone stays visible.
	if (hide)
	{
		bool other = false;
		for (int surface = 0; surface < m_pose.mesh.surfaces.size(); ++surface)
			other |= !flash(surface);
		hide = other;
	}
	if (!hide)
	{
		for (int surface = 0; surface < m_pose.mesh.surfaces.size(); ++surface)
			m_displaySurfaces << surface;
		return m_pose.mesh;
	}
	auto mesh = m_pose.mesh;
	mesh.surfaces.clear();
	for (int surface = 0; surface < m_pose.mesh.surfaces.size(); ++surface)
	{
		if (flash(surface))
			continue;
		mesh.surfaces << m_pose.mesh.surfaces[surface];
		m_displaySurfaces << surface;
	}
	updateEditableModelMetadata(&mesh);
	return mesh;
}
void ModelAssemblyDialog::refreshSelection()
{
	QVector<int> triangles;
	int offset = 0;
	const auto &parts = m_document.assembly().parts;
	for (const int surface : std::as_const(m_displaySurfaces))
	{
		if (surface < 0 || surface >= m_pose.mesh.surfaces.size() || surface >= m_pose.surfaceParts.size())
			break;
		const auto count = m_pose.mesh.surfaces[surface].triangles.size();
		const int partIndex = m_pose.surfaceParts[surface];
		if (partIndex >= 0 && partIndex < parts.size() && parts[partIndex].id == m_document.selectedPart())
		{
			for (int i = 0; i < count; ++i)
			{
				triangles.append(offset + i);
			}
		}
		offset += int(count);
	}
	m_preview->setHighlightedTriangles(triangles);
}
void ModelAssemblyDialog::refreshDetails()
{
	QStringList lines = m_pose.notes;
	if (m_document.assembly().tagInterpolation == ModelTagInterpolation::Quake3Renderer)
		lines.prepend(QCoreApplication::translate("ModelAssemblyDialog", "Attachment blend: Quake III renderer (per-axis, as the game)."));
	else
		lines.prepend(QCoreApplication::translate("ModelAssemblyDialog", "Attachment blend: shortest arc (rigid rotation)."));
	if (m_document.assembly().q3Animation)
	{
		const auto &binding = *m_document.assembly().q3Animation;
		lines.prepend(QCoreApplication::translate("ModelAssemblyDialog", "Native animation: %1 uses %2; %3 uses %4.")
						  .arg(binding.lowerPart, modelQ3AnimationName(binding.lowerAnimation), binding.upperPart,
							   modelQ3AnimationName(binding.upperAnimation)));
	}
	if (!m_previewError.isEmpty())
	{
		lines << m_previewError;
	}
	for (int i = 0; i < m_resolved.inputs.size(); ++i)
	{
		const auto &input = m_resolved.inputs[i];
		const auto sample = m_pose.samples.value(i);
		lines << QCoreApplication::translate("ModelAssemblyDialog", "%1: %2\nSHA-256: %3\n%4; frame %L5 → %L6, blend %7")
					 .arg(input.part, input.source, QString::fromLatin1(input.sha256.toHex()), QLocale().formattedDataSize(input.bytes))
					 .arg(sample.frame)
					 .arg(sample.nextFrame)
					 .arg(localeNumber(sample.fraction, 4, 'f'));
		if (input.skin)
		{
			const auto &skin = *input.skin;
			lines << QCoreApplication::translate("ModelAssemblyDialog", "Skin: %1\nSHA-256: %2\n%3; package entry: %4")
						 .arg(skin.source, QString::fromLatin1(skin.sha256.toHex()), QLocale().formattedDataSize(skin.bytes))
						 .arg(skin.entryIndex);
			lines += modelSkinBindingPlanText(skin.bindings);
		}
	}
	if (!m_materialAssets.materials.isEmpty())
	{
		lines << levelPreviewAssetsText(m_materialAssets);
	}
	m_details->setPlainText(lines.join(QStringLiteral("\n\n")));
}
void ModelAssemblyDialog::newPart()
{
	if (m_working)
	{
		return;
	}
	const auto parent = m_document.selectedPart();
	refreshInspector();
	m_editingId.clear();
	m_id->clear();
	m_source->clear();
	refreshSkinControls({});
	m_parent->clear();
	m_parent->addItem(QCoreApplication::translate("ModelAssemblyDialog", "Root (no parent)"), QString());
	for (const auto &part : m_document.assembly().parts)
	{
		m_parent->addItem(part.id, part.id);
	}
	m_parent->setCurrentIndex(std::max(0, m_parent->findData(parent)));
	setVector(m_translation, {});
	setVector(m_rotation, {});
	m_scale->setValue(1);
	m_spin->setValue(0);
	m_first->setValue(0);
	m_last->setValue(-1);
	m_fps->setValue(10);
	m_phase->setValue(0);
	m_loop->setChecked(true);
	m_interpolate->setChecked(true);
	refreshTags();
	m_id->setFocus(Qt::OtherFocusReason);
}
void ModelAssemblyDialog::applyInspector()
{
	ModelAssemblyPart part;
	part.id = m_id->text().trimmed();
	part.source = m_source->text().trimmed();
	part.sourceKind = m_kind->currentIndex() == 0 ? ModelAssemblySource::File : ModelAssemblySource::Package;
	part.skin = skinFromInspector();
	part.parent = m_parent->currentData().toString();
	part.tag = part.parent.isEmpty() ? QString() : m_tag->currentText();
	part.translation = vectorValue(m_translation);
	part.rotation = vectorValue(m_rotation);
	part.scale = m_scale->value();
	part.spinRpm = m_spin->value();
	part.firstFrame = m_first->value();
	part.lastFrame = m_last->value();
	part.framesPerSecond = m_fps->value();
	part.phase = m_phase->value();
	part.loop = m_loop->isChecked();
	part.interpolate = m_interpolate->isChecked();
	QString error;
	applyPart(m_editingId, part, &error);
}
void ModelAssemblyDialog::setMaterialSource(ModelMaterialSource source)
{
	if (source.revision == m_materialSource.revision && source.paletteId == m_materialSource.paletteId &&
		bool(source.archive) == bool(m_materialSource.archive))
	{
		return;
	}
	m_materialSource = std::move(source);
	if (m_working)
	{
		m_contextPending = true;
		return;
	}
	QString error;
	reloadInputs(&error);
}
void ModelAssemblyDialog::refreshMaterials()
{
	m_materialStatus->setVisible(m_render->currentIndex() == 2);
	if (m_render->currentIndex() == 2 && previewReady())
	{
		m_materialWorker->request(m_pose.mesh, m_materialSource);
	}
	else
	{
		m_materialWorker->reset();
	}
	applyMaterialImages();
}
void ModelAssemblyDialog::applyMaterialImages()
{
	auto images = m_render->currentIndex() == 2 ? m_materialImages : QHash<int, QImage>();
	if (m_render->currentIndex() == 2)
	{
		for (auto i = m_pose.embeddedSkins.cbegin(); i != m_pose.embeddedSkins.cend(); ++i)
		{
			images.insert(i.key(), i.value());
		}
	}
	// Images are keyed by pose surface; the preview may leave some out.
	QHash<int, QImage> shown;
	QHash<int, qint64> shownKeys;
	for (int surface = 0; surface < m_displaySurfaces.size(); ++surface)
	{
		if (images.contains(m_displaySurfaces[surface]))
		{
			const auto image = images.value(m_displaySurfaces[surface]);
			shown.insert(surface, image);
			shownKeys.insert(surface, image.cacheKey());
		}
	}
	if (shownKeys != m_appliedSurfaceSkinKeys)
	{
		m_appliedSurfaceSkinKeys = std::move(shownKeys);
		m_preview->setSurfaceSkins(shown);
	}
	m_preview->setRenderMode(m_render->currentIndex() == 0	 ? ModelViewportRenderMode::FlatShaded
							 : m_render->currentIndex() == 1 ? ModelViewportRenderMode::Wireframe
															 : ModelViewportRenderMode::Textured);
}
void ModelAssemblyDialog::setAccessibility(bool highContrast, bool reducedMotion)
{
	m_preview->setHighContrast(highContrast);
	m_preview->setReducedMotion(reducedMotion);
	m_reducedMotion = reducedMotion;
	if (reducedMotion)
	{
		play(false);
	}
	m_play->setEnabled(previewReady() && !reducedMotion);
}
void ModelAssemblyDialog::play(bool playing)
{
	const bool enabled = playing && previewReady() && !m_reducedMotion;
	// A sample still running belongs to the playback before this call.
	++m_playbackGeneration;
	for (const auto &cancel : std::as_const(m_playbackCancels))
	{
		if (cancel)
			*cancel = true;
	}
	const QSignalBlocker block(m_play);
	m_play->setChecked(enabled);
	m_play->setText(enabled ? QCoreApplication::translate("ModelAssemblyDialog", "Pause")
							: QCoreApplication::translate("ModelAssemblyDialog", "Play"));
	if (enabled)
	{
		m_playStart = m_seconds;
		m_clock.restart();
		m_timer->start();
	}
	else
	{
		m_timer->stop();
	}
}
bool ModelAssemblyDialog::maybeSave()
{
	if (m_working)
	{
		return false;
	}
	if (!m_document.isModified())
	{
		return true;
	}
	const auto answer =
		QMessageBox::question(this, QCoreApplication::translate("ModelAssemblyDialog", "Unsaved Assembly"),
							  QCoreApplication::translate("ModelAssemblyDialog", "Save the assembly source before continuing?"),
							  QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
	return answer == QMessageBox::Discard || (answer == QMessageBox::Save && chooseSave());
}
bool ModelAssemblyDialog::chooseSave(bool saveAs)
{
	if (m_working)
	{
		return false;
	}
	play(false);
	QString path = m_document.path();
	if (saveAs || path.isEmpty())
	{
		path = QFileDialog::getSaveFileName(this, QCoreApplication::translate("ModelAssemblyDialog", "Save Assembly"), path,
											QCoreApplication::translate("ModelAssemblyDialog", "Model assemblies (*.assembly.json)"));
	}
	if (path.isEmpty())
	{
		return false;
	}
	QString error;
	return saveSource(path, true, &error);
}
void ModelAssemblyDialog::chooseOpen()
{
	if (m_working)
	{
		return;
	}
	play(false);
	if (!maybeSave())
	{
		return;
	}
	const auto path =
		QFileDialog::getOpenFileName(this, QCoreApplication::translate("ModelAssemblyDialog", "Open Assembly"), m_document.path(),
									 QCoreApplication::translate("ModelAssemblyDialog", "Model assemblies (*.assembly.json)"));
	if (path.isEmpty())
	{
		return;
	}
	QString error;
	openSource(path, &error);
}
void ModelAssemblyDialog::chooseExport()
{
	if (!previewReady() || m_working)
	{
		return;
	}
	play(false);
	const auto answer =
		QMessageBox::question(this, QCoreApplication::translate("ModelAssemblyDialog", "Bake One Pose"),
							  m_pose.notes.join(QStringLiteral("\n\n")), QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel);
	if (answer != QMessageBox::Ok)
	{
		return;
	}
	const auto path = QFileDialog::getSaveFileName(this, QCoreApplication::translate("ModelAssemblyDialog", "Export Assembly Pose"), {},
												   QCoreApplication::translate("ModelAssemblyDialog", "Model pose (*.obj *.md2 *.md3)"));
	if (path.isEmpty())
	{
		return;
	}
	QString error;
	exportPose(path, true, &error);
}
void ModelAssemblyDialog::bake()
{
	if (!previewReady() || m_working || !editBakedPose)
	{
		return;
	}
	play(false);
	// With part collision, sample the same pose again with its volumes.
	auto baked = m_pose;
	if (includesCollision())
	{
		const auto assembly = m_document.assembly();
		const auto resolved = m_resolved;
		const auto seconds = m_seconds;
		QString failure;
		if (!performWork(
				QCoreApplication::translate("ModelAssemblyDialog", "Sample Assembly Pose"),
				[&](QString *problem, const ModelWorkControl &control) {
					return sampleModelAssembly(assembly, resolved, seconds, &baked, problem, control, true);
				},
				&failure))
			return;
	}
	const auto answer =
		QMessageBox::question(this, QCoreApplication::translate("ModelAssemblyDialog", "Bake One Pose"),
							  baked.notes.join(QStringLiteral("\n\n")), QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel);
	if (answer != QMessageBox::Ok)
	{
		return;
	}
	QString error;
	if (!editBakedPose(baked.mesh, &error))
	{
		report(error, LiveStatus::Problem);
		return;
	}
	report(QCoreApplication::translate(
		"ModelAssemblyDialog",
		"Opened the baked pose in the Mesh Editor. The assembly source retains the original links and animation settings."));
}
void ModelAssemblyDialog::cancelOperation()
{
	if (m_cancelWork)
	{
		m_cancelWork();
	}
}
bool ModelAssemblyDialog::requestClose(std::function<void()> afterDeferredClose)
{
	if (m_working || m_decidingClose)
	{
		m_afterDeferredClose = std::move(afterDeferredClose);
		close();
		return false;
	}
	return close();
}
void ModelAssemblyDialog::closeEvent(QCloseEvent *event)
{
	if (m_approvedClose)
	{
		event->accept();
		return;
	}
	if (m_decidingClose)
	{
		event->ignore();
		return;
	}
	if (m_working)
	{
		m_closeAfterWork = true;
		cancelOperation();
		event->ignore();
		return;
	}
	play(false);
	m_decidingClose = true;
	const bool approved = maybeSave();
	m_decidingClose = false;
	if (approved)
	{
		m_approvedClose = true;
		m_recoveryTimer->stop();
		retireRecovery();
		m_materialWorker->cancel();
		event->accept();
		if (m_afterDeferredClose)
		{
			auto resume = std::move(m_afterDeferredClose);
			m_afterDeferredClose = {};
			QTimer::singleShot(0, QCoreApplication::instance(), std::move(resume));
		}
	}
	else
	{
		m_afterDeferredClose = {};
		m_closeAfterWork = false;
		event->ignore();
	}
}
void ModelAssemblyDialog::reject()
{
	close();
}
void ModelAssemblyDialog::changeEvent(QEvent *event)
{
	QDialog::changeEvent(event);
	if (m_inspectorScroll &&
		(event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange || event->type() == QEvent::LayoutDirectionChange))
	{
		QTimer::singleShot(0, this, [this] { fitAssemblySidebarWidth(m_inspector, m_inspectorScroll); });
	}
}
} // namespace slopstudio
