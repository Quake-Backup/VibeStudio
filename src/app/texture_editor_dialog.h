#pragma once

#include "app/work_focus.h"
#include "core/texture_recovery.h"
#include "core/texture_export.h"
#include "core/level_map.h"

#include <QDialog>
#include <functional>
#include <memory>

class QAction;
class QActionGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QThread;
class QToolBar;
class QTimer;

namespace slopstudio {
class TextureCanvas;
class PaletteSwatchView;
class TextureRecoveryWriter;
class TextureExportPanel;
struct TextureEditorTask;
struct TexturePreviewSource;

struct TextureEditorContext {
	QString packagePath;
	QString mapPath;
	bool canStage = false;
	bool canApply = false;
	QString mapTargetKey;
	QString packageTargetKey;
	QString wadMagic;
	LevelMapFormat mapFormat = LevelMapFormat::Unknown;
};

class TextureEditorDialog final : public QDialog {
	Q_OBJECT
public:
	explicit TextureEditorDialog(QWidget* parent = nullptr);
	~TextureEditorDialog() override;
	std::function<TextureEditorContext()> context;
	// Capture immutable source values on the UI thread; resolution runs on the worker.
	std::function<TexturePreviewSource()> paletteSource;
	std::function<bool(const TextureExportResult&, const TextureExportOptions&, const QString&, bool, bool, QString*)> handoff;
	// Stage several generated files (package path, bytes) as one package step.
	std::function<bool(const QVector<TextureExportCompanion>&, bool, QString*)> stageFiles;
	// Saves and exports, for the studio's activity history: title, path, summary.
	std::function<void(const QString&, const QString&, const QString&)> activity;
	[[nodiscard]] const TextureDocument& document() const { return m_document; }
	[[nodiscard]] const IdTechPaletteResolution& paletteResolution() const { return m_palette; }
	[[nodiscard]] bool isBusy() const { return m_busy; }
	[[nodiscard]] bool hasUnsavedChanges() const;
	bool setImage(const QImage& image, const QString& source, QString* error = nullptr);
	bool editImage(const QImage& image, const QString& source, const IdTechPaletteResolution& palette);
	// Sprites open with every frame as a layer, aligned on their origins, and
	// the displayed frame selected; other images open their displayed level.
	bool editDecodedImage(const IdTechImageDecodeResult& decoded, const QString& source, const IdTechPaletteResolution& palette, int displayedFrame = -1);
	// Load a raw 768-byte palette (.lmp/.pal, PLAYPAL's first palette) or a
	// PCX palette as the document palette, or write it as a raw .lmp/.pal.
	void loadPaletteFromPath(const QString& path);
	bool savePaletteToPath(const QString& path, QString* error = nullptr) const;
	// Import images as layers (frames); smaller images are centred, larger refused.
	void importFramesFromPaths(const QStringList& paths);
	void analyzeColors();
	void setFramePlaying(bool playing);
	[[nodiscard]] bool framePlaying() const;
	void showFrame(int frame);
	[[nodiscard]] int frameCount() const { return int(m_frames.size()); }
	void swapColors();
	// Normal, gloss and (when something glows) glow maps from the composite,
	// named for DarkPlaces-family ports (_norm/_gloss/_glow) or ioquake3's
	// OpenGL2 renderer (_n/_s/_glow), beside the package path or a PNG file.
	// Deriving and encoding the maps takes seconds on a large canvas. The two
	// buttons therefore run it as a job, with progress and Cancel:
	// stageCompanionMaps() stages the maps when they are ready and
	// saveCompanionMapsToPath() writes them, as saveExportToPath() does an export.
	// companionMaps() and exportCompanionMaps() do the same work at once on the
	// calling thread, for automation and tests.
	[[nodiscard]] QVector<TextureExportCompanion> companionMaps(const QString& basePath) const;
	void stageCompanionMaps();
	void saveCompanionMapsToPath(const QString& basePngPath, bool overwrite, std::function<void()> completed = {});
	bool exportCompanionMaps(const QString& basePngPath, bool overwrite, QString* error = nullptr);
	void setPaletteResolution(const IdTechPaletteResolution& resolution, bool markChanged = true);
	void refreshPaletteSource(const QString& paletteId = {}, bool markChanged = true);
	void refreshContext();
	void applyOperations(const QJsonArray& operations);
	void saveToPath(const QString& path, bool overwrite, std::function<void()> completed = {});
	void saveExportToPath(const QString& path, bool overwrite, std::function<void()> completed = {});
	void previewExport();
	void setExportOptions(const TextureExportOptions& options);
	bool exportOptions(TextureExportOptions* options, QString* error = nullptr) const;
	void saveProjectToPath(const QString& path, bool overwrite, std::function<void()> completed = {});
	[[nodiscard]] QString projectPath() const { return m_projectIdentity.path; }
	void openFromPath(const QString& path);
	void selectLayer(int index);
	void stage(bool applyToMap = false);
	void undo();
	void redo();
	void newTexture();
	void cancelPending();
	void checkpointRecovery();
	void refreshRecoveries();
	void restoreRecovery(const QString& path, const QByteArray& expectedRecordSha256 = {});
	[[nodiscard]] QString recoveryPath() const;
	[[nodiscard]] bool recoveryBusy() const;
	// Returns immediately for a clean/discarded document; resumes the caller
	// only after a deferred Save has succeeded and this dialog has closed.
	bool requestClose(std::function<void()> afterDeferredSave = {});

protected:
	void closeEvent(QCloseEvent* event) override;
	void reject() override;
	void changeEvent(QEvent* event) override;

private:
	void runJob(const QString& title, std::function<bool(TextureDocument&, QString*, const TextureProgress&)> operation, std::function<void()> completed = {}, bool cancellable = true);
	void refresh();
	void updateCanvasEnabled();
	void setStatus(const QString& text);
	bool confirmDiscard(std::function<void()> afterSave = {});
	bool approveClose(std::function<void()> afterDeferredSave = {});
	void openFile();
	void saveAs(std::function<void()> completed = {});
	void exportFile();
	void loadExportSettings(const QJsonObject& metadata);
	void importLayer();
	void updateLayerProperties();
	void refreshLayers();
	void refreshTransforms();
	void updateInspectorWidth();
	void retireRecovery();
	void rememberColor(const QColor& color);
	void refreshRecentColors();
	void refreshFrames();
	void refreshOnionSkin();
	[[nodiscard]] QJsonObject projectMetadata() const;
	TextureDocument m_document;
	TextureProjectIdentity m_projectIdentity;
	QJsonObject m_extraMetadata, m_savedMetadata;
	IdTechPaletteResolution m_palette;
	QString m_source, m_savedPath, m_contextKey, m_packageTargetKey;
	bool m_busy = false, m_cancelled = false, m_cancellable = false;
	// A job disables the canvas and the inspector; this gives the focus back.
	WorkFocus m_jobFocus{this};
	bool m_closeApproved = false, m_recoveryScanned = false;
	bool m_recoveredDraft = false;
	QString m_recoveryDirectory, m_recoveryId;
	TextureRecoveryWriter* m_recovery = nullptr;
	QTimer* m_recoveryTimer = nullptr;
	QTimer* m_recoveryProgressTimer = nullptr;
	QCheckBox* m_recoveryEnabled = nullptr;
	QListWidget* m_recoveryList = nullptr;
	QLabel* m_recoveryStatus = nullptr;
	QThread* m_worker = nullptr;
	std::shared_ptr<TextureEditorTask> m_task;
	QTimer* m_progressTimer = nullptr;
	TextureCanvas* m_canvas = nullptr;
	TextureExportPanel* m_export = nullptr;
	quint64 m_previewRevision = 0;
	QToolBar* m_tools = nullptr;
	QWidget* m_properties = nullptr;
	QComboBox* m_tool = nullptr;
	QComboBox* m_paletteChoice = nullptr;
	QListWidget* m_layers = nullptr;
	QLineEdit* m_layerName = nullptr;
	QCheckBox* m_layerVisible = nullptr;
	QCheckBox* m_layerLocked = nullptr;
	QSpinBox* m_layerOpacity = nullptr;
	QComboBox* m_layerBlend = nullptr;
	QLineEdit* m_color = nullptr;
	QLineEdit* m_virtualPath = nullptr;
	QCheckBox* m_replace = nullptr;
	QCheckBox* m_smooth = nullptr;
	QCheckBox* m_dither = nullptr;
	QSpinBox* m_width = nullptr;
	QSpinBox* m_height = nullptr;
	QComboBox* m_canvasAnchor = nullptr;
	QLabel* m_canvasSizeHint = nullptr;
	QPushButton* m_canvasSizeButton = nullptr;
	QSpinBox* m_selectionWidth = nullptr;
	QSpinBox* m_selectionHeight = nullptr;
	QComboBox* m_selectionAnchor = nullptr;
	QCheckBox* m_selectionSmooth = nullptr;
	QLabel* m_selectionHint = nullptr;
	QPushButton* m_resizeSelection = nullptr;
	QPushButton* m_rotateSelection = nullptr;
	QRect m_transformSelection;
	QSpinBox* m_crop[4]{};
	PaletteSwatchView* m_swatches = nullptr;
	QLabel* m_paletteLabel = nullptr;
	QLabel* m_status = nullptr;
	QLabel* m_contextLabel = nullptr;
	QLabel* m_pixelLabel = nullptr;
	QLabel* m_dimensions = nullptr;
	QProgressBar* m_progress = nullptr;
	QPushButton* m_cancel = nullptr;
	QAction* m_undo = nullptr;
	QAction* m_redo = nullptr;
	QAction* m_stage = nullptr;
	QAction* m_apply = nullptr;
	QToolBar* m_toolStrip = nullptr;
	QActionGroup* m_toolActions = nullptr;
	QLabel* m_zoomLabel = nullptr;
	QLineEdit* m_secondaryColor = nullptr;
	QWidget* m_recentColors = nullptr;
	QStringList m_recent;
	QComboBox* m_mirror = nullptr;
	QComboBox* m_gradientShape = nullptr;
	QCheckBox* m_gradientDither = nullptr;
	QCheckBox* m_cloneAligned = nullptr;
	QLabel* m_colorStats = nullptr;
	QLabel* m_framePreview = nullptr;
	QLabel* m_frameStatus = nullptr;
	QSpinBox* m_frameIndex = nullptr;
	QSpinBox* m_frameRate = nullptr;
	QPushButton* m_framePlay = nullptr;
	QCheckBox* m_onionSkin = nullptr;
	QTimer* m_frameTimer = nullptr;
	QVector<QImage> m_frames;
	quint64 m_framesRevision = 0;
	QComboBox* m_companionNaming = nullptr;
};

} // namespace slopstudio
