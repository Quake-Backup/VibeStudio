#pragma once

// Contextual property inspector for the selected node in Effects Studio.
// Displays native accessible controls for text, numbers, ranges, 3D vectors,
// colours (with swatch + QColorDialog picker), enums, booleans, and asset
// paths (materials, models, sounds, sub-effects).

#include "core/fx_graph.h"

#include <QHash>
#include <QPointer>
#include <QStringList>
#include <QWidget>

class QFormLayout;
class QLabel;
class QScrollArea;

namespace slopstudio {

class FxPropertyPanel final : public QWidget {
	Q_OBJECT

public:
	explicit FxPropertyPanel(QWidget* parent = nullptr);

	void setNode(const FxGraphNode* node, bool readOnly);
	[[nodiscard]] QString nodeId() const { return m_hasNode ? m_node.id : QString(); }
	void setMaterialChoices(const QStringList& materials);
	void focusFirstField();

Q_SIGNALS:
	void propertyEdited(const QString& nodeId, const QString& propertyId, const QString& value);
	void openMaterialRequested(const QString& reference);

private:
	void rebuild();
	QWidget* createEditor(const FxGraphProperty& property);
	void emitEditLater(const QString& propertyId, const QString& value);
	[[nodiscard]] QString signature(const FxGraphNode& node) const;

	QLabel* m_title = nullptr;
	QLabel* m_subtitle = nullptr;
	QLabel* m_empty = nullptr;
	QScrollArea* m_scroll = nullptr;
	QWidget* m_formHost = nullptr;
	QFormLayout* m_form = nullptr;

	FxGraphNode m_node;
	bool m_hasNode = false;
	bool m_readOnly = false;
	QString m_lastSignature;
	QStringList m_materials;
	QHash<QString, QPointer<QWidget>> m_editors;
};

} // namespace slopstudio
