#include "app/model_skin_paint_dialog.h"

#include "app/studio_accessibility.h"
#include "core/texture_export.h"

#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QVBoxLayout>

namespace slopstudio
{

// The model, drawn from the paint view, with the brush outline under the
// pointer. Left drag paints; the dialog does the work.
class ModelSkinPaintCanvas final : public QWidget
{
  public:
	explicit ModelSkinPaintCanvas(ModelSkinPaintDialog *dialog) : m_dialog(dialog)
	{
		setObjectName(QStringLiteral("modelSkinPaintCanvas"));
		setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Paint view"));
		setAccessibleDescription(QCoreApplication::translate("SlopStudioModelSkinPaint",
			"Drag with the left button to paint the skin on the model; Escape cancels a stroke. Change the view with Yaw, Pitch and Zoom."));
		setMouseTracking(true);
		setFocusPolicy(Qt::StrongFocus);
	}
	QImage image;
	QPointF pointer{-1000, -1000};

  protected:
	QSize sizeHint() const override { return image.isNull() ? QSize(512, 512) : image.size(); }
	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.drawImage(0, 0, image);
		if (rect().contains(pointer.toPoint()))
		{
			// The brush outline, in two tones so it shows on any skin.
			const double radius = m_dialog->brush().radius;
			painter.setRenderHint(QPainter::Antialiasing);
			painter.setPen(QPen(Qt::black, 3));
			painter.drawEllipse(pointer, radius, radius);
			painter.setPen(QPen(Qt::white, 1));
			painter.drawEllipse(pointer, radius, radius);
		}
	}
	void mousePressEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::LeftButton)
			m_dialog->beginStroke(event->position());
	}
	void mouseMoveEvent(QMouseEvent *event) override
	{
		pointer = event->position();
		if (m_dialog->strokeActive())
			m_dialog->extendStroke(event->position());
		update();
	}
	void mouseReleaseEvent(QMouseEvent *event) override
	{
		if (event->button() == Qt::LeftButton && m_dialog->strokeActive())
			m_dialog->finishStroke(true);
	}
	void leaveEvent(QEvent *) override
	{
		pointer = {-1000, -1000};
		update();
	}

  private:
	ModelSkinPaintDialog *m_dialog;
};

ModelSkinPaintDialog::ModelSkinPaintDialog(const ModelMesh &mesh, int surface, int frame, const QImage &skin, QWidget *parent)
	: QDialog(parent), m_mesh(mesh), m_surface(surface), m_frame(frame), m_skin(skin)
{
	setObjectName(QStringLiteral("modelSkinPaintDialog"));
	setWindowTitle(QCoreApplication::translate("SlopStudioModelSkinPaint", "Paint Skin"));
	setAccessibleName(windowTitle());
	if (m_skin.isNull())
	{
		m_skin = QImage(256, 256, QImage::Format_ARGB32);
		m_skin.fill(Qt::white);
	}
	else if (m_skin.format() != QImage::Format_Indexed8)
	{
		m_skin = m_skin.convertToFormat(QImage::Format_ARGB32);
	}
	m_kept = m_skin;
	auto *layout = new QHBoxLayout(this);
	m_canvas = new ModelSkinPaintCanvas(this);
	layout->addWidget(m_canvas, 1);
	auto *side = new QVBoxLayout;
	auto *form = new QFormLayout;
	m_colourButton = new QPushButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "Colour…"));
	m_colourButton->setObjectName(QStringLiteral("modelSkinPaintColour"));
	m_colourButton->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Brush colour"));
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Colour"), m_colourButton);
	m_index = new QSpinBox;
	m_index->setObjectName(QStringLiteral("modelSkinPaintIndex"));
	m_index->setRange(-1, 255);
	m_index->setValue(-1);
	m_index->setSpecialValueText(QCoreApplication::translate("SlopStudioModelSkinPaint", "Nearest to colour"));
	m_index->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Palette index"));
	m_index->setEnabled(m_skin.format() == QImage::Format_Indexed8);
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Index"), m_index);
	m_radius = new QSpinBox;
	m_radius->setObjectName(QStringLiteral("modelSkinPaintRadius"));
	m_radius->setRange(1, 256);
	m_radius->setValue(12);
	m_radius->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Brush radius in view pixels"));
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Radius"), m_radius);
	m_opacity = new QDoubleSpinBox;
	m_opacity->setObjectName(QStringLiteral("modelSkinPaintOpacity"));
	m_opacity->setRange(0.0, 1.0);
	m_opacity->setSingleStep(0.05);
	m_opacity->setValue(1.0);
	m_opacity->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Brush opacity, or smudge strength"));
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Opacity"), m_opacity);
	m_hardness = new QDoubleSpinBox;
	m_hardness->setObjectName(QStringLiteral("modelSkinPaintHardness"));
	m_hardness->setRange(0.0, 1.0);
	m_hardness->setSingleStep(0.1);
	m_hardness->setValue(0.5);
	m_hardness->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Brush hardness"));
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Hardness"), m_hardness);
	m_mode = new QComboBox;
	m_mode->setObjectName(QStringLiteral("modelSkinPaintMode"));
	m_mode->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Brush blend"));
	m_mode->addItem(QCoreApplication::translate("SlopStudioModelSkinPaint", "Mix"));
	m_mode->addItem(QCoreApplication::translate("SlopStudioModelSkinPaint", "Replace"));
	m_mode->addItem(QCoreApplication::translate("SlopStudioModelSkinPaint", "Smudge"));
	m_mode->setItemData(2, QCoreApplication::translate("SlopStudioModelSkinPaint", "Drag the skin along the stroke; the mirror axis and stamp do not apply."),
		Qt::ToolTipRole);
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Blend"), m_mode);
	m_mirror = new QComboBox;
	m_mirror->setObjectName(QStringLiteral("modelSkinPaintMirror"));
	m_mirror->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Mirror axis"));
	m_mirror->addItem(QCoreApplication::translate("SlopStudioModelSkinPaint", "No mirror"));
	m_mirror->addItem(QCoreApplication::translate("SlopStudioModelSkinPaint", "Across X"));
	m_mirror->addItem(QCoreApplication::translate("SlopStudioModelSkinPaint", "Across Y"));
	m_mirror->addItem(QCoreApplication::translate("SlopStudioModelSkinPaint", "Across Z"));
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Mirror"), m_mirror);
	auto *stampRow = new QHBoxLayout;
	m_stampButton = new QPushButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "Stamp…"));
	m_stampButton->setObjectName(QStringLiteral("modelSkinPaintStamp"));
	m_stampButton->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Choose a stamp image"));
	m_stampButton->setToolTip(QCoreApplication::translate("SlopStudioModelSkinPaint",
		"Paint with an image: its colours and transparency, scaled to the brush and centred on the pointer."));
	m_clearStamp = new QPushButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "No Stamp"));
	m_clearStamp->setObjectName(QStringLiteral("modelSkinPaintClearStamp"));
	m_clearStamp->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Paint with the colour instead of a stamp"));
	stampRow->addWidget(m_stampButton);
	stampRow->addWidget(m_clearStamp);
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "S&tamp"), stampRow);
	const auto angle = [&](const QString &name, const QString &accessible, double low, double high, double value) {
		auto *spin = new QDoubleSpinBox;
		spin->setObjectName(name);
		spin->setRange(low, high);
		spin->setValue(value);
		spin->setSingleStep(15.0);
		spin->setAccessibleName(accessible);
		return spin;
	};
	m_yaw = angle(QStringLiteral("modelSkinPaintYaw"), QCoreApplication::translate("SlopStudioModelSkinPaint", "View yaw in degrees"), -360, 360, m_camera.yaw);
	m_pitch = angle(QStringLiteral("modelSkinPaintPitch"), QCoreApplication::translate("SlopStudioModelSkinPaint", "View pitch in degrees"), -89, 89, m_camera.pitch);
	m_zoom = angle(QStringLiteral("modelSkinPaintZoom"), QCoreApplication::translate("SlopStudioModelSkinPaint", "View zoom"), 0.1, 20, m_camera.zoom);
	m_zoom->setSingleStep(0.25);
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Yaw"), m_yaw);
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Pitch"), m_pitch);
	form->addRow(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Zoom"), m_zoom);
	side->addLayout(form);
	m_status = new QLabel;
	m_status->setObjectName(QStringLiteral("modelSkinPaintStatus"));
	m_status->setWordWrap(true);
	m_status->setTextFormat(Qt::PlainText);
	m_status->setAccessibleName(QCoreApplication::translate("SlopStudioModelSkinPaint", "Paint status"));
	side->addWidget(m_status);
	side->addStretch(1);
	auto *buttons = new QDialogButtonBox(Qt::Vertical);
	m_inView = buttons->addButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "Paint in &View"), QDialogButtonBox::ActionRole);
	m_inView->setObjectName(QStringLiteral("modelSkinPaintInView"));
	m_inView->setCheckable(true);
	m_inView->setToolTip(QCoreApplication::translate("SlopStudioModelSkinPaint",
		"Paint by dragging in the Mesh Editor's viewport, through its camera; the other mouse buttons still move the view."));
	m_undoButton = buttons->addButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Undo Stroke"), QDialogButtonBox::ActionRole);
	m_undoButton->setObjectName(QStringLiteral("modelSkinPaintUndo"));
	m_redoButton = buttons->addButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Redo Stroke"), QDialogButtonBox::ActionRole);
	m_redoButton->setObjectName(QStringLiteral("modelSkinPaintRedo"));
	m_applyButton = buttons->addButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Apply to Model"), QDialogButtonBox::ActionRole);
	m_applyButton->setObjectName(QStringLiteral("modelSkinPaintApply"));
	m_save = buttons->addButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Save Skin…"), QDialogButtonBox::ActionRole);
	m_save->setObjectName(QStringLiteral("modelSkinPaintSave"));
	auto *close = buttons->addButton(QDialogButtonBox::Close);
	close->setObjectName(QStringLiteral("modelSkinPaintClose"));
	for (auto *button : {m_inView, m_undoButton, m_redoButton, m_applyButton, m_save, close})
		button->setAccessibleName(button->text().remove(QLatin1Char('&')));
	side->addWidget(buttons);
	layout->addLayout(side);
	setApplyTarget(QCoreApplication::translate("SlopStudioModelSkinPaint", "This skin has nowhere to go back to in the model; use Save Skin…"), {});
	connect(m_colourButton, &QPushButton::clicked, this, [this] {
		const QColor chosen = QColorDialog::getColor(m_colour, this, QCoreApplication::translate("SlopStudioModelSkinPaint", "Brush Colour"));
		if (chosen.isValid())
		{
			m_colour = chosen;
			refresh();
		}
	});
	connect(m_stampButton, &QPushButton::clicked, this, [this] {
		const auto path = QFileDialog::getOpenFileName(this, QCoreApplication::translate("SlopStudioModelSkinPaint", "Choose a Stamp"), QString(),
			QCoreApplication::translate("SlopStudioModelSkinPaint", "Images (*.png *.tga *.jpg *.jpeg *.bmp)"));
		QImage stamp;
		if (path.isEmpty())
			return;
		if (!stamp.load(path))
		{
			announce(QCoreApplication::translate("SlopStudioModelSkinPaint", "The stamp image cannot be read: %1").arg(QDir::toNativeSeparators(path)));
			return;
		}
		setStamp(stamp);
	});
	connect(m_clearStamp, &QPushButton::clicked, this, [this] { setStamp({}); });
	for (auto *spin : {m_yaw, m_pitch, m_zoom})
		connect(spin, &QDoubleSpinBox::valueChanged, this, [this] { rebuildView(); });
	connect(m_radius, &QSpinBox::valueChanged, this, [this] { m_canvas->update(); });
	connect(m_undoButton, &QPushButton::clicked, this, [this] { undo(); });
	connect(m_redoButton, &QPushButton::clicked, this, [this] { redo(); });
	connect(m_applyButton, &QPushButton::clicked, this, [this] { applyToModel(); });
	connect(m_inView, &QPushButton::toggled, this, [this](bool on) {
		if (paintInView)
			paintInView(on);
		refresh();
	});
	connect(close, &QPushButton::clicked, this, [this] { reject(); });
	connect(this, &QDialog::finished, this, [this] {
		if (m_active)
			finishStroke(false);
		if (m_inView->isChecked())
			m_inView->setChecked(false);
	});
	connect(m_save, &QPushButton::clicked, this, [this] {
		const auto path = QFileDialog::getSaveFileName(this, QCoreApplication::translate("SlopStudioModelSkinPaint", "Save Painted Skin"), QString(),
			QCoreApplication::translate("SlopStudioModelSkinPaint", "PNG images (*.png);;Targa images (*.tga);;PCX images (*.pcx);;JPEG images (*.jpg)"));
		if (!path.isEmpty())
			saveTo(path);
	});
	rebuildView();
}

ModelSkinBrush ModelSkinPaintDialog::brush() const
{
	ModelSkinBrush brush;
	brush.radius = m_radius->value();
	brush.colour = m_colour;
	brush.paletteIndex = m_index->value();
	brush.opacity = m_opacity->value();
	brush.hardness = m_hardness->value();
	brush.mode = m_mode->currentIndex() == 2 ? ModelSkinPaintMode::Smudge
		: m_mode->currentIndex() == 1		 ? ModelSkinPaintMode::Replace
											 : ModelSkinPaintMode::Mix;
	brush.mirrorAxis = m_mirror->currentIndex() - 1;
	brush.stamp = m_stamp;
	return brush;
}

void ModelSkinPaintDialog::setStamp(const QImage &stamp)
{
	if (!stamp.isNull() && (stamp.width() > 1024 || stamp.height() > 1024))
	{
		m_stamp = stamp.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
	}
	else
	{
		m_stamp = stamp.isNull() ? QImage() : stamp.convertToFormat(QImage::Format_ARGB32);
	}
	m_clearStamp->setEnabled(!m_stamp.isNull());
	announce(m_stamp.isNull() ? QCoreApplication::translate("SlopStudioModelSkinPaint", "Painting with the colour.")
							  : QCoreApplication::translate("SlopStudioModelSkinPaint", "Painting with a %1 x %2 stamp.").arg(m_stamp.width()).arg(m_stamp.height()));
}

void ModelSkinPaintDialog::setMode(ModelSkinPaintMode mode)
{
	m_mode->setCurrentIndex(mode == ModelSkinPaintMode::Smudge ? 2 : mode == ModelSkinPaintMode::Replace ? 1 : 0);
}

void ModelSkinPaintDialog::rebuildView()
{
	if (m_active)
		finishStroke(false);
	m_camera.yaw = m_yaw->value();
	m_camera.pitch = m_pitch->value();
	m_camera.zoom = m_zoom->value();
	m_camera.size = QSize(512, 512);
	QString error;
	if (!buildModelSkinPaintView(m_mesh, m_frame, m_camera, &m_view, &error))
		m_status->setText(error);
	// What every view pixel shows, so painting redraws the preview without
	// projecting the model again.
	m_previewMap = modelSkinPaintPreviewMap(m_mesh, m_frame, m_view, {{m_surface, m_skin.size()}});
	refresh();
}

void ModelSkinPaintDialog::updateModel(const ModelMesh &mesh)
{
	if (m_surface >= mesh.surfaces.size() || m_frame >= mesh.frames.size())
		return;
	if (m_active)
		finishStroke(false);
	m_mesh = mesh;
	rebuildView();
}

void ModelSkinPaintDialog::refresh()
{
	m_canvas->image = preview();
	m_canvas->setFixedSize(m_canvas->image.size());
	m_canvas->update();
	m_undoButton->setEnabled(!m_undo.isEmpty() && !m_active);
	m_redoButton->setEnabled(!m_redo.isEmpty() && !m_active);
	m_applyButton->setEnabled(bool(m_apply) && !m_active);
	m_colourButton->setText(QCoreApplication::translate("SlopStudioModelSkinPaint", "Colour %1…").arg(m_colour.name()));
	m_colourButton->setAccessibleDescription(m_colour.name());
	m_clearStamp->setEnabled(!m_stamp.isNull());
	const int strokes = int(m_strokes.size());
	m_status->setText(paintingInView()
			? QCoreApplication::translate("SlopStudioModelSkinPaint", "%n stroke(s) painted. Drag in the Mesh Editor's view to paint; Escape cancels a stroke.", nullptr, strokes)
			: QCoreApplication::translate("SlopStudioModelSkinPaint", "%n stroke(s) painted. Escape cancels a stroke in progress.", nullptr, strokes));
	m_status->setAccessibleDescription(m_status->text());
}

void ModelSkinPaintDialog::announce(const QString &text)
{
	setLiveStatus(m_status, text, LiveStatus::Result);
}

QImage ModelSkinPaintDialog::preview() const
{
	return renderModelSkinPaintPreview(m_previewMap, {{m_surface, m_skin}}, palette().color(QPalette::Base));
}

bool ModelSkinPaintDialog::beginStroke(QPointF point)
{
	if (m_active)
		return false;
	m_active = true;
	m_viewStroke = false;
	m_before = m_skin;
	m_pending = {};
	m_pending.brush = brush();
	m_pending.samples = {point};
	m_pending.hasProjection = true;
	m_pending.projection = m_view.projection;
	repaintStroke({});
	return true;
}

bool ModelSkinPaintDialog::beginViewStroke(QPointF point, const ModelSkinPaintView &view)
{
	if (m_active)
		return false;
	m_active = true;
	m_viewStroke = true;
	m_externalView = view;
	m_before = m_skin;
	m_pending = {};
	m_pending.brush = brush();
	m_pending.samples = {point};
	m_pending.hasProjection = true;
	m_pending.projection = view.projection;
	repaintStroke({});
	return true;
}

bool ModelSkinPaintDialog::extendStroke(QPointF point)
{
	if (!m_active)
		return false;
	// Samples a third of the radius apart keep the stroke continuous.
	const QPointF last = m_pending.samples.last();
	const double spacing = std::max(1.0, m_pending.brush.radius / 3.0);
	const double distance = std::hypot(point.x() - last.x(), point.y() - last.y());
	QVector<QPointF> added;
	for (int step = 1; step <= int(distance / spacing); ++step)
		added.append(last + (point - last) * (step * spacing / distance));
	added.append(point);
	m_pending.samples += added;
	repaintStroke(added);
	return true;
}

void ModelSkinPaintDialog::repaintStroke(const QVector<QPointF> &added)
{
	// The session paints only what the new samples reach, yet always holds
	// what model paint-skin paints when it replays the whole recorded stroke
	// from the skin it started on, so the result never depends on pointer
	// timing.
	QString error;
	const bool painted = m_session.active() && !added.isEmpty()
							 ? m_session.extend(added, &error)
							 : m_session.begin(m_mesh, m_surface, m_frame, strokeView(), m_pending, m_before, &error);
	if (!painted)
	{
		m_status->setText(error);
		return;
	}
	m_skin = m_session.skin();
	if (!m_viewStroke)
	{
		m_canvas->image = preview();
		m_canvas->update();
	}
	if (skinChanged)
		skinChanged(m_skin);
}

bool ModelSkinPaintDialog::finishStroke(bool commit)
{
	if (!m_active)
		return false;
	m_active = false;
	m_viewStroke = false;
	m_session.clear();
	if (!commit)
	{
		m_skin = m_before;
		refresh();
		if (skinChanged)
			skinChanged(m_skin);
		announce(QCoreApplication::translate("SlopStudioModelSkinPaint", "Stroke cancelled."));
		return true;
	}
	m_undo.append(m_before);
	m_strokes.append(m_pending);
	m_redo.clear();
	m_redoStrokes.clear();
	constexpr qint64 kUndoByteBudget = 128LL * 1024 * 1024;
	qint64 undoBytes = 0;
	for (const QImage &entry : std::as_const(m_undo))
		undoBytes += entry.sizeInBytes();
	while (m_undo.size() > 1 && undoBytes > kUndoByteBudget)
	{
		undoBytes -= m_undo.first().sizeInBytes();
		m_undo.removeFirst();
	}
	refresh();
	return true;
}

void ModelSkinPaintDialog::undo()
{
	if (m_active || m_undo.isEmpty())
		return;
	m_redo.append(m_skin);
	m_redoStrokes.append(m_strokes.takeLast());
	m_skin = m_undo.takeLast();
	refresh();
	if (skinChanged)
		skinChanged(m_skin);
}

void ModelSkinPaintDialog::redo()
{
	if (m_active || m_redo.isEmpty())
		return;
	m_undo.append(m_skin);
	m_strokes.append(m_redoStrokes.takeLast());
	m_skin = m_redo.takeLast();
	refresh();
	if (skinChanged)
		skinChanged(m_skin);
}

QJsonObject ModelSkinPaintDialog::strokesJson() const
{
	return modelSkinPaintStrokesJson(m_camera, m_strokes);
}

void ModelSkinPaintDialog::setApplyTarget(const QString &description, std::function<bool(const QImage &, QString *)> apply)
{
	m_apply = std::move(apply);
	m_applyButton->setToolTip(description);
	m_applyButton->setAccessibleDescription(description);
	m_applyButton->setEnabled(bool(m_apply) && !m_active);
}

bool ModelSkinPaintDialog::applyToModel()
{
	if (!m_apply || m_active)
		return false;
	QString error;
	if (!m_apply(m_skin, &error))
	{
		setLiveStatus(m_status, error.isEmpty() ? QCoreApplication::translate("SlopStudioModelSkinPaint", "The painted skin was not applied.") : error,
			LiveStatus::Problem);
		return false;
	}
	m_kept = m_skin;
	announce(QCoreApplication::translate("SlopStudioModelSkinPaint", "Applied the painted skin: %1").arg(m_applyButton->toolTip()));
	return true;
}

bool ModelSkinPaintDialog::hasUnsavedStrokes() const
{
	return m_skin != m_kept;
}

void ModelSkinPaintDialog::reject()
{
	if (m_active)
		finishStroke(false);
	if (hasUnsavedStrokes())
	{
		bool discard = false;
		if (discardPrompt)
		{
			discard = discardPrompt();
		}
		else
		{
			QMessageBox box(QMessageBox::Question, QCoreApplication::translate("SlopStudioModelSkinPaint", "Discard Painted Strokes?"),
				QCoreApplication::translate("SlopStudioModelSkinPaint",
					"The painted skin has been neither applied to the model nor saved. Close and discard the strokes?"),
				QMessageBox::NoButton, this);
			auto *discardButton = box.addButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Discard Strokes"), QMessageBox::DestructiveRole);
			auto *keepButton = box.addButton(QCoreApplication::translate("SlopStudioModelSkinPaint", "&Keep Editing"), QMessageBox::RejectRole);
			discardButton->setObjectName(QStringLiteral("modelSkinPaintDiscard"));
			keepButton->setObjectName(QStringLiteral("modelSkinPaintKeepEditing"));
			box.setDefaultButton(keepButton);
			box.setEscapeButton(keepButton);
			box.exec();
			discard = box.clickedButton() == discardButton;
		}
		if (!discard)
		{
			announce(QCoreApplication::translate("SlopStudioModelSkinPaint", "Kept the painted strokes; apply or save them before closing."));
			return;
		}
	}
	QDialog::reject();
}

void ModelSkinPaintDialog::setPaintInView(bool on)
{
	m_inView->setChecked(on);
}

bool ModelSkinPaintDialog::paintingInView() const
{
	return m_inView && m_inView->isChecked();
}

bool ModelSkinPaintDialog::saveTo(const QString &path)
{
	QByteArray bytes;
	QString error;
	const bool written = [&] {
		if (!encodeModelPaintedSkin(m_skin, path, &bytes, &error))
			return false;
		QSaveFile file(path);
		return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
	}();
	if (written)
	{
		m_kept = m_skin;
		announce(QCoreApplication::translate("SlopStudioModelSkinPaint", "Saved the skin to %1.").arg(QDir::toNativeSeparators(path)));
	}
	else
		setLiveStatus(m_status, error.isEmpty() ? QCoreApplication::translate("SlopStudioModelSkinPaint", "The skin could not be saved to %1.").arg(QDir::toNativeSeparators(path)) : error,
			LiveStatus::Problem);
	return written;
}

void ModelSkinPaintDialog::keyPressEvent(QKeyEvent *event)
{
	// Escape cancels the stroke in progress before it closes the dialog.
	if (event->key() == Qt::Key_Escape && m_active)
	{
		finishStroke(false);
		event->accept();
		return;
	}
	QDialog::keyPressEvent(event);
}

} // namespace slopstudio
