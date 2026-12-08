#pragma once

#include "core/font_atlas.h"

#include <QDialog>
#include <QPointer>
#include <QVector>

#include <functional>

class QAction;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QSplitter;
class QTabWidget;
class QToolBar;
class QToolButton;

namespace slopstudio {

class ColorSwatchButton;
class FontAtlasCanvas;
class FontCharacterGridWidget;
class FontGlyphPreviewWidget;
class PackageArchiveReader;
class SidebarPage;
class SidebarSection;
class StudioPopover;
class StudioSidebar;

struct FontEditorContext {
	QString packagePath;
	QString projectDirectory;
	bool canStage = false;
	IdTechPaletteResolution palette;
};

class FontEditorDialog final : public QDialog {
	Q_OBJECT

public:
	explicit FontEditorDialog(QWidget* parent = nullptr);
	~FontEditorDialog() override;

	std::function<FontEditorContext()> context;
	// Stages every file in the exported font atlas bundle as one package undo step.
	std::function<bool(const FontAtlasExportBundle& bundle, bool replaceExisting, QString* error)> stageBundle;
	// Hands an atlas page image to the Texture Editor, optionally with a callback
	// to pull painted changes back.
	std::function<void(const QImage& image, const QString& label)> editPageInTextureEditor;
	// Reports saves, exports, and staging to the studio Activity Center.
	std::function<void(const QString& title, const QString& path, const QString& summary)> activity;

	[[nodiscard]] const FontAtlasDocument& document() const { return m_document; }
	[[nodiscard]] int selectedGlyph() const { return m_selectedGlyph; }
	[[nodiscard]] int activePage() const;
	[[nodiscard]] bool hasUnsavedChanges() const { return m_dirty; }
	[[nodiscard]] bool canUndo() const { return m_undoIndex > 0; }
	[[nodiscard]] bool canRedo() const { return m_undoIndex + 1 < m_history.size(); }
	[[nodiscard]] QVector<FontAtlasIssue> validationIssues() const { return m_issues; }

	void setDocument(FontAtlasDocument document, const QString& sourcePath = {}, bool markClean = true);
	bool openFromPath(const QString& filePath, QString* error = nullptr);
	bool openFromBytes(const QString& virtualPath, const QByteArray& bytes,
		const PackageArchiveReader* archive = nullptr, QString* error = nullptr);
	void loadTtfForGeneration(const QString& sourceLabel, const QByteArray& ttfBytes, bool generateImmediately = true);
	void replacePageImage(int pageIndex, const QImage& image);

	bool saveProjectToPath(const QString& filePath, bool overwrite = true, QString* error = nullptr);
	bool exportBundleToDirectory(const QString& directory, bool overwrite = true, QString* error = nullptr);
	bool exportDoom3SetToDirectory(const QString& directory, bool overwrite = true, QString* error = nullptr);
	bool stageCurrentBundle(QString* error = nullptr);
	bool stageDoom3Set(QString* error = nullptr);

	bool generateFromCurrentSettings(QString* error = nullptr);
	bool repackFromCurrentSettings(QString* error = nullptr);
	bool autoFitSelectedGlyph();
	int autoFitAllGlyphs();
	void applyGlobalTracking(int deltaXSkip);

	void selectGlyph(int glyphIndex, bool centerCanvas = false);
	void undo();
	void redo();
	void refreshContext();
	void setHighContrast(bool enabled);

	bool requestClose(std::function<void()> afterDeferredSave = {});

	[[nodiscard]] FontAtlasCanvas* canvas() const { return m_canvas; }
	[[nodiscard]] StudioSidebar* sidebar() const { return m_sidebar; }
	[[nodiscard]] QToolBar* headerToolBar() const { return m_header; }
	[[nodiscard]] QLabel* livePreviewLabel() const { return m_livePreviewLabel; }

protected:
	void closeEvent(QCloseEvent* event) override;
	void reject() override;

private:
	struct HistoryEntry {
		QString label;
		FontAtlasDocument document;
		int selectedGlyph = -1;
	};

	void buildUi();
	void buildHeader();
	void buildWorkspace();
	void buildSidebar();
	SidebarPage* buildGlyphPage();
	SidebarPage* buildGeneratePage();
	SidebarPage* buildExportPage();
	SidebarPage* buildProblemsPage();

	void pushHistory(const QString& label);
	void commitMutation(const QString& label, const std::function<void(FontAtlasDocument&)>& mutator);
	void refreshAll();
	void refreshPageSelector();
	void refreshGlyphInspector();
	void refreshFontSettings();
	void refreshPageList();
	void refreshValidation();
	void refreshLivePreview();
	void refreshWindowTitle();
	void updateUndoActions();
	void setStatusMessage(const QString& text);

	[[nodiscard]] FontAtlasGenerateOptions gatherGenerateOptions() const;
	void applyGlyphMetricControls();
	void applyGlyphRectControls();
	void openFileDialog();
	void saveProjectDialog(bool saveAs = false);
	void exportBundleDialog();
	void exportDoom3SetDialog();
	void importPageImageDialog();
	bool confirmDiscardChanges();

	FontAtlasDocument m_document;
	QVector<HistoryEntry> m_history;
	int m_undoIndex = -1;
	int m_savedUndoIndex = 0;
	bool m_dirty = false;
	bool m_closeApproved = false;
	bool m_updatingUi = false;

	QString m_projectPath;
	QString m_sourceLabel;
	QByteArray m_loadedTtfBytes;
	int m_selectedGlyph = -1;
	QVector<FontAtlasIssue> m_issues;
	FontEditorContext m_context;

	// Header widgets
	QToolBar* m_header = nullptr;
	QAction* m_undoAction = nullptr;
	QAction* m_redoAction = nullptr;
	QAction* m_stageAction = nullptr;
	QComboBox* m_formatCombo = nullptr;
	QComboBox* m_pageCombo = nullptr;
	QToolButton* m_viewPopoverButton = nullptr;
	StudioPopover* m_viewPopover = nullptr;
	QComboBox* m_channelCombo = nullptr;
	QCheckBox* m_checkerCheck = nullptr;
	QCheckBox* m_pixelGridCheck = nullptr;
	QCheckBox* m_glyphBoxesCheck = nullptr;
	QCheckBox* m_overlapsCheck = nullptr;
	QToolButton* m_healthButton = nullptr;

	// Central workspace
	QSplitter* m_mainSplitter = nullptr;
	QSplitter* m_verticalSplitter = nullptr;
	FontAtlasCanvas* m_canvas = nullptr;
	QTabWidget* m_bottomTabs = nullptr;
	QLineEdit* m_sampleTextEdit = nullptr;
	QCheckBox* m_colorCodesCheck = nullptr;
	QCheckBox* m_guidesCheck = nullptr;
	QComboBox* m_previewScaleCombo = nullptr;
	QComboBox* m_previewBackdropCombo = nullptr;
	QLabel* m_livePreviewLabel = nullptr;
	QComboBox* m_charFilterCombo = nullptr;
	FontCharacterGridWidget* m_charGrid = nullptr;
	QLabel* m_statusLabel = nullptr;

	// Trailing sidebar
	StudioSidebar* m_sidebar = nullptr;
	SidebarPage* m_problemsPage = nullptr;

	// Glyph tab controls
	FontGlyphPreviewWidget* m_glyphPreview = nullptr;
	QSpinBox* m_glyphPageSpin = nullptr;
	QSpinBox* m_glyphXSpin = nullptr;
	QSpinBox* m_glyphYSpin = nullptr;
	QSpinBox* m_glyphWSpin = nullptr;
	QSpinBox* m_glyphHSpin = nullptr;
	QLabel* m_glyphUvLabel = nullptr;
	QSpinBox* m_glyphXSkipSpin = nullptr;
	QSpinBox* m_glyphTopSpin = nullptr;
	QSpinBox* m_glyphBottomSpin = nullptr;
	QSpinBox* m_glyphHorizOffsetSpin = nullptr;
	QSpinBox* m_glyphPitchSpin = nullptr;
	QSpinBox* m_glyphBaselineSpin = nullptr;
	QLineEdit* m_glyphShaderEdit = nullptr;
	QLabel* m_glyphShaderLenLabel = nullptr;
	QSpinBox* m_trackingDeltaSpin = nullptr;
	QComboBox* m_repackSizeCombo = nullptr;
	QSpinBox* m_repackPadSpin = nullptr;
	QCheckBox* m_repackMultiPageCheck = nullptr;

	// Generate tab controls
	QComboBox* m_genSourceCombo = nullptr;
	QComboBox* m_genFamilyCombo = nullptr;
	QLineEdit* m_genTtfPathEdit = nullptr;
	QPushButton* m_genBrowseTtfButton = nullptr;
	QSpinBox* m_genPointSizeSpin = nullptr;
	QCheckBox* m_genBoldCheck = nullptr;
	QCheckBox* m_genItalicCheck = nullptr;
	QCheckBox* m_genAntialiasCheck = nullptr;
	QComboBox* m_genCharsetCombo = nullptr;
	QLineEdit* m_genCustomCharsEdit = nullptr;
	QComboBox* m_genPageSizeCombo = nullptr;
	QSpinBox* m_genPaddingSpin = nullptr;
	QCheckBox* m_genMultiPageCheck = nullptr;
	QComboBox* m_genChannelCombo = nullptr;
	ColorSwatchButton* m_genFillColor = nullptr;
	QCheckBox* m_genOutlineCheck = nullptr;
	QSpinBox* m_genOutlineWidthSpin = nullptr;
	ColorSwatchButton* m_genOutlineColor = nullptr;
	QCheckBox* m_genShadowCheck = nullptr;
	QSpinBox* m_genShadowXSpin = nullptr;
	QSpinBox* m_genShadowYSpin = nullptr;
	ColorSwatchButton* m_genShadowColor = nullptr;
	QPushButton* m_stageDoom3SetButton = nullptr;

	// Font & Export tab controls
	QLineEdit* m_fontNameEdit = nullptr;
	QLabel* m_fontNameLenLabel = nullptr;
	QSpinBox* m_fontPointSizeSpin = nullptr;
	QDoubleSpinBox* m_fontGlyphScaleSpin = nullptr;
	QSpinBox* m_fontLineHeightSpin = nullptr;
	QSpinBox* m_fontAscenderSpin = nullptr;
	QSpinBox* m_fontDescenderSpin = nullptr;
	QListWidget* m_pagesList = nullptr;
	QLineEdit* m_pageShaderEdit = nullptr;
	QLabel* m_pageShaderLenLabel = nullptr;
	QPushButton* m_editPageInTexButton = nullptr;
	QLineEdit* m_pageTemplateEdit = nullptr;
	QComboBox* m_atlasFormatCombo = nullptr;
	QLineEdit* m_exportPathEdit = nullptr;
	QCheckBox* m_replaceExistingCheck = nullptr;
	QPushButton* m_stageBundleButton = nullptr;

	// Problems tab
	QListWidget* m_problemsList = nullptr;
};

} // namespace slopstudio
