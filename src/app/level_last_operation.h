#pragma once

// Blender-style floating "Adjust Last Operation" (F9) card anchored to the
// bottom-leading corner of the Levels viewport host. Lets mappers tweak
// parameters of the most recent shape creation, brush bevel, hollow/make room,
// move, rotate, scale, or shear live via atomic undo-and-replay on a candidate
// document without opening a modal dialog.

#include "core/level_brush_bevel.h"
#include "core/level_hollow.h"
#include "core/level_map.h"
#include "core/level_placement.h"
#include "core/level_shapes.h"

#include <QFrame>
#include <QString>
#include <QVector>

class QFormLayout;
class QLabel;
class QToolButton;
class QWidget;

namespace slopstudio {

enum class LevelLastOperationKind {
	None,
	AddShape,
	ReplaceBrushesWithShape,
	ReplaceSelectionWithPatchShape,
	BevelBrushes,
	Hollow,
	Move,
	Rotate,
	Scale,
	Shear,
};

struct LevelLastOperation {
	LevelLastOperationKind kind = LevelLastOperationKind::None;
	QString title;
	quint64 documentRevision = 0;
	quint64 loadSerial = 0;
	quint64 historyRevision = 0;

	// Shape creation / replace.
	LevelShapeRequest shape;
	QVector<int> replaceBrushes;

	// Brush bevel.
	QVector<int> bevelWholeBrushes;
	QVector<LevelMapComponentSet> bevelEdgeSets;
	LevelBrushBevelRequest bevel;

	// Hollow / Make Room.
	double hollowThickness = 16.0;
	LevelMapHollowMode hollowMode = LevelMapHollowMode::Overlap;
	LevelMapHollowOptions hollowOptions;

	// Move / Rotate / Scale placement request.
	LevelPlacementRequest placement;

	// Shear.
	int shearAxis = 0;
	int shearAlong = 1;
	double shearFactor = 0.0;
	double shearAnchor = 0.0;
	LevelMapTextureLockOptions shearTextures;

	[[nodiscard]] bool valid() const { return kind != LevelLastOperationKind::None; }
};

class LevelLastOperationCard final : public QFrame {
	Q_OBJECT

public:
	explicit LevelLastOperationCard(QWidget* host);

	void setOperation(const LevelLastOperation& operation);
	void clearOperation();
	[[nodiscard]] bool hasOperation() const { return m_operation.valid(); }
	[[nodiscard]] const LevelLastOperation& operation() const { return m_operation; }

	void setExpanded(bool expanded);
	[[nodiscard]] bool isExpanded() const { return m_expanded; }
	void setShortcutHint(const QString& shortcutText);
	void setStatusMessage(const QString& message, bool isError = false);
	void focusFirstControl();
	void reposition();

Q_SIGNALS:
	void operationAdjusted(const slopstudio::LevelLastOperation& modified);
	void dismissed();
	void focusViewportRequested();

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;
	void keyPressEvent(QKeyEvent* event) override;
	void changeEvent(QEvent* event) override;

private:
	void rebuildForm();
	void emitAdjusted();
	void updateHeaderText();

	QWidget* m_host = nullptr;
	QToolButton* m_toggle = nullptr;
	QToolButton* m_dismiss = nullptr;
	QWidget* m_body = nullptr;
	QFormLayout* m_form = nullptr;
	QLabel* m_status = nullptr;
	LevelLastOperation m_operation;
	QString m_shortcutHint;
	bool m_expanded = false;
	bool m_rebuilding = false;
};

} // namespace slopstudio
