#include "app/font_editor_dialog.h"

#include "app/font_atlas_canvas.h"
#include "app/studio_icons.h"
#include "app/studio_layout.h"
#include "app/studio_sidebar.h"
#include "app/studio_widgets.h"
#include "core/fontdat.h"
#include "core/idtech_image.h"

#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace slopstudio {
namespace {

constexpr int kMaxHistoryEntries = 64;

QSpinBox* makeSpin(int lo, int hi, int val, const QString& accessibleName, const QString& suffix = {})
{
	auto* spin = new QSpinBox;
	spin->setMinimumWidth(0);
	spin->setRange(lo, hi);
	spin->setValue(val);
	spin->setAccessibleName(accessibleName);
	if (!suffix.isEmpty()) {
		spin->setSuffix(suffix);
	}
	return spin;
}

void attachColorDialog(ColorSwatchButton* swatch, const QString& title, QWidget* parent)
{
	swatch->setShowHexLabel(true);
	QObject::connect(swatch, &QAbstractButton::clicked, parent, [swatch, title, parent]() {
		const QColor picked = QColorDialog::getColor(swatch->color(), parent, title, QColorDialog::ShowAlphaChannel);
		if (picked.isValid()) {
			swatch->setColor(picked);
		}
	});
}

void configureSidebarCombo(QComboBox* combo)
{
	combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	combo->setMinimumContentsLength(8);
	combo->setMinimumWidth(0);
	combo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}

void populatePageSizeCombo(QComboBox* combo, int defaultSize)
{
	configureSidebarCombo(combo);
	combo->clear();
	for (const int sz : {128, 256, 512, 1024}) {
		combo->addItem(QStringLiteral("%1 × %1").arg(sz), sz);
	}
	const int idx = combo->findData(defaultSize);
	combo->setCurrentIndex(idx >= 0 ? idx : 1);
}

void populateAtlasFormatCombo(QComboBox* combo)
{
	configureSidebarCombo(combo);
	combo->clear();
	combo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Targa (.tga)"), QStringLiteral("tga"));
	combo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "PNG (.png)"), QStringLiteral("png"));
	combo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "DDS BGRA8 (.dds)"), QStringLiteral("dds"));
	combo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "DDS DXT5 (.dds)"), QStringLiteral("dds-dxt5"));
	combo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "PCX (.pcx)"), QStringLiteral("pcx"));
	combo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Quake LMP (.lmp)"), QStringLiteral("lmp"));
	combo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "QOI (.qoi)"), QStringLiteral("qoi"));
}

} // namespace

FontEditorDialog::FontEditorDialog(QWidget* parent)
	: QDialog(parent)
{
	setObjectName(QStringLiteral("fontEditorDialog"));
	setWindowTitle(QCoreApplication::translate("SlopStudioFontEditor", "Font Atlas Editor[*]"));
	setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font atlas editor"));
	setAttribute(Qt::WA_DeleteOnClose);
	resize(1240, 820);

	buildUi();

	// Start with a ready-to-inspect 24 pt Quake III Arena sample atlas so the
	// canvas, live preview, and inspector are immediately productive.
	FontAtlasGenerateOptions starter;
	starter.format = FontAtlasFormat::Quake3Dat;
	starter.pointSize = 24;
	starter.pageWidth = 256;
	starter.pageHeight = 256;
	starter.padding = 2;
	starter.allowMultiPage = true;
	starter.charset = FontAtlasCharset::AsciiPrintable;
	starter.atlasImageFormat = QStringLiteral("tga");
	starter.fontName = QStringLiteral("fonts/fontImage_24.dat");
	starter.shaderPrefix = QStringLiteral("fonts/fontImage_%p_%s.tga");
	QString err;
	FontAtlasDocument initial = generateFontAtlas(starter, &err);
	setDocument(std::move(initial), {}, true);
}

FontEditorDialog::~FontEditorDialog() = default;

void FontEditorDialog::buildUi()
{
	auto* root = new QVBoxLayout(this);
	root->setContentsMargins(6, 4, 6, 4);
	root->setSpacing(4);

	buildHeader();
	root->addWidget(m_header);

	m_mainSplitter = createSplitter(Qt::Horizontal, QStringLiteral("fontEditorSplitter"), QCoreApplication::translate("SlopStudioFontEditor", "Atlas canvas and inspector"));
	buildWorkspace();
	buildSidebar();
	m_mainSplitter->addWidget(m_verticalSplitter);
	m_mainSplitter->addWidget(m_sidebar);
	m_mainSplitter->setStretchFactor(0, 1);
	m_mainSplitter->setStretchFactor(1, 0);
	m_mainSplitter->setSizes({860, 356});
	root->addWidget(m_mainSplitter, 1);

	m_statusLabel = new QLabel(QCoreApplication::translate("SlopStudioFontEditor", "Ready. Click any glyph box to inspect or drag to adjust its UV bounds."));
	m_statusLabel->setObjectName(QStringLiteral("fontEditorStatus"));
	m_statusLabel->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font editor status"));
	m_statusLabel->setTextFormat(Qt::PlainText);
	root->addWidget(m_statusLabel);
}

void FontEditorDialog::buildHeader()
{
	m_header = new QToolBar(QCoreApplication::translate("SlopStudioFontEditor", "Font atlas actions"), this);
	m_header->setObjectName(QStringLiteral("fontEditorHeader"));
	m_header->setAccessibleName(m_header->windowTitle());
	m_header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_header->setIconSize(QSize(16, 16));

	const auto addAct = [&](const QString& icon, const QString& label, const QString& objName, auto callback, QKeySequence shortcut = {}) {
		auto* act = m_header->addAction(studioIcon(icon), label);
		act->setObjectName(objName);
		connect(act, &QAction::triggered, this, callback);
		if (!shortcut.isEmpty()) {
			act->setShortcut(shortcut);
			act->setShortcutContext(Qt::WidgetWithChildrenShortcut);
			addAction(act);
		}
		return act;
	};

	addAct(QStringLiteral("folder-open"), QCoreApplication::translate("SlopStudioFontEditor", "Open…"), QStringLiteral("fontOpenAction"),
		[this]() { openFileDialog(); }, QKeySequence::Open);
	addAct(QStringLiteral("save"), QCoreApplication::translate("SlopStudioFontEditor", "Save"), QStringLiteral("fontSaveAction"),
		[this]() { saveProjectDialog(false); }, QKeySequence::Save);
	addAct(QStringLiteral("export"), QCoreApplication::translate("SlopStudioFontEditor", "Export…"), QStringLiteral("fontExportAction"),
		[this]() { exportBundleDialog(); });
	m_stageAction = addAct(QStringLiteral("package"), QCoreApplication::translate("SlopStudioFontEditor", "Stage"), QStringLiteral("fontStageAction"),
		[this]() {
			QString err;
			if (!stageCurrentBundle(&err)) {
				setStatusMessage(err);
			}
		});
	m_stageAction->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Stage the font metrics file and all atlas pages into the open package as one undo step."));

	m_header->addSeparator();
	m_undoAction = addAct(QStringLiteral("undo"), QCoreApplication::translate("SlopStudioFontEditor", "Undo"), QStringLiteral("fontUndoAction"),
		[this]() { undo(); }, QKeySequence::Undo);
	m_redoAction = addAct(QStringLiteral("redo"), QCoreApplication::translate("SlopStudioFontEditor", "Redo"), QStringLiteral("fontRedoAction"),
		[this]() { redo(); }, QKeySequence::Redo);

	m_header->addSeparator();
	m_formatCombo = new QComboBox;
	m_formatCombo->setObjectName(QStringLiteral("fontFormatCombo"));
	m_formatCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Target font atlas format"));
	m_formatCombo->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Choose the idTech target format used for validation, templates, and export."));
	m_formatCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Q3A .dat"), static_cast<int>(FontAtlasFormat::Quake3Dat));
	m_formatCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Doom 3 .dat"), static_cast<int>(FontAtlasFormat::Doom3Dat));
	m_formatCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "OpenJK .fontdat"), static_cast<int>(FontAtlasFormat::OpenJkFontDat));
	m_formatCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "16×16 Grid"), static_cast<int>(FontAtlasFormat::FixedGrid16x16));
	m_formatCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "BMFont .fnt"), static_cast<int>(FontAtlasFormat::BmFontText));
	connect(m_formatCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (m_updatingUi || idx < 0) { return; }
		const auto nextFmt = static_cast<FontAtlasFormat>(m_formatCombo->itemData(idx).toInt());
		if (nextFmt == m_document.format) { return; }
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Change target format"), [nextFmt](FontAtlasDocument& doc) {
			doc.format = nextFmt;
			doc.pagePathTemplate = defaultPageTemplateForFormat(nextFmt, doc.familyName, doc.atlasImageFormat);
			doc.name = defaultMetricsPathForFormat(nextFmt, doc.familyName, doc.pointSize);
			for (int p = 0; p < doc.pages.size(); ++p) {
				doc.pages[p].shaderName = formatPageShaderName(doc.pagePathTemplate, p, doc.pointSize, doc.familyName, doc.atlasImageFormat);
			}
			doc.syncPageShaderNames();
		});
	});
	m_header->addWidget(m_formatCombo);

	m_pageCombo = new QComboBox;
	m_pageCombo->setObjectName(QStringLiteral("fontPageCombo"));
	m_pageCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Active atlas page"));
	m_pageCombo->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Switch between pages of a multi-page font atlas (such as 48 pt Q3A/Doom 3 fonts)."));
	connect(m_pageCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (m_updatingUi || idx < 0) { return; }
		m_canvas->setActivePage(idx);
		if (m_pagesList && idx < m_pagesList->count()) {
			const QSignalBlocker b(m_pagesList);
			m_pagesList->setCurrentRow(idx);
		}
		refreshPageList();
	});
	m_header->addWidget(m_pageCombo);

	// View & Overlays popover (Blender-style slim header discipline).
	m_viewPopoverButton = new QToolButton;
	m_viewPopoverButton->setObjectName(QStringLiteral("fontViewPopoverButton"));
	m_viewPopoverButton->setIcon(studioIcon(QStringLiteral("eye")));
	m_viewPopoverButton->setText(QCoreApplication::translate("SlopStudioFontEditor", "View"));
	m_viewPopoverButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_viewPopoverButton->setCheckable(true);
	m_viewPopoverButton->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Atlas view and overlay options"));
	m_viewPopoverButton->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Zoom, channel inspection (RGBA, Alpha, White-on-Dark), grid, and glyph overlays."));

	m_viewPopover = new StudioPopover(this);
	m_viewPopover->setObjectName(QStringLiteral("fontViewPopover"));
	m_viewPopover->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Atlas view options"));
	m_viewPopover->addSectionTitle(QCoreApplication::translate("SlopStudioFontEditor", "Zoom"));
	auto* zoomRow = new QHBoxLayout;
	zoomRow->setSpacing(4);
	auto addZoomBtn = [&](const QString& label, auto fn) {
		auto* b = new QPushButton(label);
		b->setAccessibleName(label);
		connect(b, &QPushButton::clicked, this, fn);
		zoomRow->addWidget(b);
	};
	addZoomBtn(QCoreApplication::translate("SlopStudioFontEditor", "Fit"), [this]() { m_canvas->zoomToFit(); });
	addZoomBtn(QStringLiteral("1:1"), [this]() { m_canvas->zoomToActual(); });
	addZoomBtn(QStringLiteral("+"), [this]() { m_canvas->setZoom(m_canvas->zoom() * 1.25); });
	addZoomBtn(QStringLiteral("-"), [this]() { m_canvas->setZoom(m_canvas->zoom() / 1.25); });
	m_viewPopover->contentLayout()->addLayout(zoomRow);

	m_viewPopover->addSectionTitle(QCoreApplication::translate("SlopStudioFontEditor", "Channel & Overlays"));
	m_channelCombo = new QComboBox;
	m_channelCombo->setObjectName(QStringLiteral("fontChannelCombo"));
	m_channelCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Atlas channel inspection"));
	m_channelCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Composite RGBA"), static_cast<int>(FontAtlasViewChannel::Rgba));
	m_channelCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "White on Dark (Q3A/D3 Tint)"), static_cast<int>(FontAtlasViewChannel::WhiteOnDark));
	m_channelCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Alpha Channel Only"), static_cast<int>(FontAtlasViewChannel::AlphaOnly));
	m_channelCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "RGB Channels Only"), static_cast<int>(FontAtlasViewChannel::RgbOnly));
	connect(m_channelCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (idx >= 0) {
			m_canvas->setChannelMode(static_cast<FontAtlasViewChannel>(m_channelCombo->itemData(idx).toInt()));
		}
	});
	m_viewPopover->contentLayout()->addWidget(m_channelCombo);

	m_checkerCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Transparency checkerboard"));
	m_checkerCheck->setChecked(true);
	connect(m_checkerCheck, &QCheckBox::toggled, this, [this](bool on) { m_canvas->setShowCheckerboard(on); });
	m_viewPopover->contentLayout()->addWidget(m_checkerCheck);

	m_pixelGridCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Pixel grid (at 500%+ zoom)"));
	m_pixelGridCheck->setChecked(true);
	connect(m_pixelGridCheck, &QCheckBox::toggled, this, [this](bool on) { m_canvas->setShowPixelGrid(on); });
	m_viewPopover->contentLayout()->addWidget(m_pixelGridCheck);

	m_glyphBoxesCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Glyph bounding boxes"));
	m_glyphBoxesCheck->setChecked(true);
	connect(m_glyphBoxesCheck, &QCheckBox::toggled, this, [this](bool on) { m_canvas->setShowGlyphBoxes(on); });
	m_viewPopover->contentLayout()->addWidget(m_glyphBoxesCheck);

	m_overlapsCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Highlight overlaps and issues"));
	m_overlapsCheck->setChecked(true);
	connect(m_overlapsCheck, &QCheckBox::toggled, this, [this](bool on) { m_canvas->setShowOverlaps(on); });
	m_viewPopover->contentLayout()->addWidget(m_overlapsCheck);

	m_viewPopover->attachToButton(m_viewPopoverButton);
	m_header->addWidget(m_viewPopoverButton);

	// Right-aligned clickable validation health chip.
	auto* spacer = new QWidget;
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	m_header->addWidget(spacer);

	m_healthButton = new QToolButton;
	m_healthButton->setObjectName(QStringLiteral("fontHealthButton"));
	m_healthButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_healthButton->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font validation status"));
	m_healthButton->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Open the Problems sidebar tab to review validation findings."));
	connect(m_healthButton, &QToolButton::clicked, this, [this]() {
		if (m_sidebar) {
			m_sidebar->showPage(QStringLiteral("problems"));
		}
	});
	m_header->addWidget(m_healthButton);
}

void FontEditorDialog::buildWorkspace()
{
	m_verticalSplitter = createSplitter(Qt::Vertical, QStringLiteral("fontWorkspaceSplitter"), QCoreApplication::translate("SlopStudioFontEditor", "Atlas view and live preview"));

	m_canvas = new FontAtlasCanvas;
	connect(m_canvas, &FontAtlasCanvas::glyphSelected, this, [this](int idx) {
		selectGlyph(idx, false);
	});
	connect(m_canvas, &FontAtlasCanvas::glyphRectPreviewed, this, [this](int idx, const QRect& rect) {
		if (idx != m_selectedGlyph) { return; }
		const QSignalBlocker bx(m_glyphXSpin), by(m_glyphYSpin), bw(m_glyphWSpin), bh(m_glyphHSpin);
		m_glyphXSpin->setValue(rect.left());
		m_glyphYSpin->setValue(rect.top());
		m_glyphWSpin->setValue(rect.width());
		m_glyphHSpin->setValue(rect.height());
	});
	connect(m_canvas, &FontAtlasCanvas::glyphRectCommitted, this, [this](int idx, const QRect& /*oldRect*/, const QRect& newRect) {
		if (idx < 0 || idx >= m_document.glyphs.size()) { return; }
		const int pageIdx = m_canvas->activePage();
		const QSize ps = (pageIdx >= 0 && pageIdx < m_document.pages.size() && !m_document.pages.at(pageIdx).image.isNull())
			? m_document.pages.at(pageIdx).size() : QSize(256, 256);
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Adjust glyph UV bounds"), [idx, pageIdx, newRect, ps](FontAtlasDocument& doc) {
			if (idx >= 0 && idx < doc.glyphs.size()) {
				FontAtlasGlyph& g = doc.glyphs[idx];
				g.pageIndex = pageIdx;
				if (pageIdx >= 0 && pageIdx < doc.pages.size()) {
					g.shaderName = doc.pages.at(pageIdx).shaderName;
				}
				g.setPixelRect(newRect, ps);
				if (g.xSkip <= 0) {
					g.xSkip = newRect.width() + 1;
				}
			}
		});
	});
	m_verticalSplitter->addWidget(m_canvas);

	// Bottom pane: Live Text Preview + Character Map.
	m_bottomTabs = new QTabWidget;
	m_bottomTabs->setObjectName(QStringLiteral("fontBottomTabs"));
	m_bottomTabs->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Live text preview and character map"));
	m_bottomTabs->setDocumentMode(true);

	// Tab 1: Live Text Preview
	auto* previewTab = new QWidget;
	auto* previewLayout = new QVBoxLayout(previewTab);
	previewLayout->setContentsMargins(6, 4, 6, 4);
	previewLayout->setSpacing(4);

	auto* previewControls = new QHBoxLayout;
	previewControls->setSpacing(6);
	m_sampleTextEdit = new QLineEdit(QStringLiteral("^1HEALTH 100  ^2ARMOR 75  ^3AMMO 50  ^7The quick brown fox 0123456789"));
	m_sampleTextEdit->setObjectName(QStringLiteral("fontSampleText"));
	m_sampleTextEdit->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Sample preview text"));
	m_sampleTextEdit->setPlaceholderText(QCoreApplication::translate("SlopStudioFontEditor", "Type sample text (supports Q3A ^0–^9 colour codes)"));
	connect(m_sampleTextEdit, &QLineEdit::textChanged, this, [this]() { refreshLivePreview(); });
	previewControls->addWidget(m_sampleTextEdit, 1);

	m_colorCodesCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "^0–^9 Colours"));
	m_colorCodesCheck->setObjectName(QStringLiteral("fontPreviewColorCodes"));
	m_colorCodesCheck->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Interpret Quake III colour codes"));
	m_colorCodesCheck->setChecked(true);
	connect(m_colorCodesCheck, &QCheckBox::toggled, this, [this]() { refreshLivePreview(); });
	previewControls->addWidget(m_colorCodesCheck);

	m_guidesCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Guides"));
	m_guidesCheck->setObjectName(QStringLiteral("fontPreviewGuides"));
	m_guidesCheck->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Show baseline and advance metric guides"));
	m_guidesCheck->setChecked(true);
	connect(m_guidesCheck, &QCheckBox::toggled, this, [this]() { refreshLivePreview(); });
	previewControls->addWidget(m_guidesCheck);

	m_previewScaleCombo = new QComboBox;
	m_previewScaleCombo->setObjectName(QStringLiteral("fontPreviewScale"));
	m_previewScaleCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Preview scale"));
	m_previewScaleCombo->addItem(QStringLiteral("1×"), 1);
	m_previewScaleCombo->addItem(QStringLiteral("2×"), 2);
	m_previewScaleCombo->addItem(QStringLiteral("3×"), 3);
	m_previewScaleCombo->setCurrentIndex(1);
	connect(m_previewScaleCombo, &QComboBox::currentIndexChanged, this, [this]() { refreshLivePreview(); });
	previewControls->addWidget(m_previewScaleCombo);

	m_previewBackdropCombo = new QComboBox;
	m_previewBackdropCombo->setObjectName(QStringLiteral("fontPreviewBackdrop"));
	m_previewBackdropCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Preview backdrop"));
	m_previewBackdropCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Dark"), 0);
	m_previewBackdropCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Light"), 1);
	m_previewBackdropCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Checker"), 2);
	connect(m_previewBackdropCombo, &QComboBox::currentIndexChanged, this, [this]() { refreshLivePreview(); });
	previewControls->addWidget(m_previewBackdropCombo);
	previewLayout->addLayout(previewControls);

	auto* previewScroll = new QScrollArea;
	previewScroll->setWidgetResizable(true);
	previewScroll->setFrameShape(QFrame::StyledPanel);
	m_livePreviewLabel = new QLabel;
	m_livePreviewLabel->setObjectName(QStringLiteral("fontLivePreviewLabel"));
	m_livePreviewLabel->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Rendered text preview"));
	m_livePreviewLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	previewScroll->setWidget(m_livePreviewLabel);
	previewLayout->addWidget(previewScroll, 1);

	m_bottomTabs->addTab(previewTab, studioIcon(QStringLiteral("eye")), QCoreApplication::translate("SlopStudioFontEditor", "Live Text Preview"));

	// Tab 2: Character Map
	auto* charTab = new QWidget;
	auto* charLayout = new QVBoxLayout(charTab);
	charLayout->setContentsMargins(6, 4, 6, 4);
	charLayout->setSpacing(4);

	auto* charBar = new QHBoxLayout;
	charBar->setSpacing(6);
	auto* filterLbl = new QLabel(QCoreApplication::translate("SlopStudioFontEditor", "Show"));
	m_charFilterCombo = new QComboBox;
	m_charFilterCombo->setObjectName(QStringLiteral("fontCharFilterCombo"));
	m_charFilterCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Character map filter"));
	m_charFilterCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Printable ASCII (32–126)"), static_cast<int>(FontCharacterGridWidget::FilterMode::PrintableAscii));
	m_charFilterCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Active Glyphs"), static_cast<int>(FontCharacterGridWidget::FilterMode::ActiveOnly));
	m_charFilterCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "All Slots (0–255)"), static_cast<int>(FontCharacterGridWidget::FilterMode::All));
	m_charFilterCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Glyphs with Issues"), static_cast<int>(FontCharacterGridWidget::FilterMode::IssuesOnly));
	filterLbl->setBuddy(m_charFilterCombo);
	connect(m_charFilterCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (idx >= 0) {
			m_charGrid->setFilterMode(static_cast<FontCharacterGridWidget::FilterMode>(m_charFilterCombo->itemData(idx).toInt()));
		}
	});
	charBar->addWidget(filterLbl);
	charBar->addWidget(m_charFilterCombo);
	charBar->addStretch(1);
	charLayout->addLayout(charBar);

	m_charGrid = new FontCharacterGridWidget;
	connect(m_charGrid, &FontCharacterGridWidget::glyphSelected, this, [this](int idx) {
		selectGlyph(idx, true);
	});
	charLayout->addWidget(m_charGrid, 1);
	m_bottomTabs->addTab(charTab, studioIcon(QStringLiteral("grid")), QCoreApplication::translate("SlopStudioFontEditor", "Character Map"));

	m_verticalSplitter->addWidget(m_bottomTabs);
	m_verticalSplitter->setStretchFactor(0, 3);
	m_verticalSplitter->setStretchFactor(1, 1);
	m_verticalSplitter->setSizes({520, 190});
}

void FontEditorDialog::buildSidebar()
{
	m_sidebar = new StudioSidebar(QCoreApplication::translate("SlopStudioFontEditor", "Font atlas inspector"), StudioSidebar::TabEdge::Leading, this);
	m_sidebar->setObjectName(QStringLiteral("fontEditorSidebar"));
	m_sidebar->setExpandedWidth(356);

	m_sidebar->addPage(buildGlyphPage());
	m_sidebar->addPage(buildGeneratePage());
	m_sidebar->addPage(buildExportPage());
	m_problemsPage = buildProblemsPage();
	m_sidebar->addPage(m_problemsPage, true);
	m_sidebar->setCurrentIndex(0);
}

SidebarPage* FontEditorDialog::buildGlyphPage()
{
	auto* page = new SidebarPage(QStringLiteral("glyph"), QStringLiteral("edit"), QCoreApplication::translate("SlopStudioFontEditor", "Glyph"),
		QCoreApplication::translate("SlopStudioFontEditor", "Inspect and adjust the selected glyph's atlas UV crop, advance width, and baseline offsets."));

	m_glyphPreview = new FontGlyphPreviewWidget;
	page->addWidget(m_glyphPreview);

	// Section 1: Atlas Rect & UVs
	auto* uvBody = new QWidget;
	auto* uvForm = new QFormLayout(uvBody);
	uvForm->setContentsMargins(0, 0, 0, 0);
	uvForm->setSpacing(6);

	m_glyphPageSpin = makeSpin(0, 63, 0, QCoreApplication::translate("SlopStudioFontEditor", "Glyph atlas page index"));
	m_glyphXSpin = makeSpin(0, 4096, 0, QCoreApplication::translate("SlopStudioFontEditor", "Glyph atlas X"), QStringLiteral(" px"));
	m_glyphYSpin = makeSpin(0, 4096, 0, QCoreApplication::translate("SlopStudioFontEditor", "Glyph atlas Y"), QStringLiteral(" px"));
	m_glyphWSpin = makeSpin(0, 4096, 0, QCoreApplication::translate("SlopStudioFontEditor", "Glyph width"), QStringLiteral(" px"));
	m_glyphHSpin = makeSpin(0, 4096, 0, QCoreApplication::translate("SlopStudioFontEditor", "Glyph height"), QStringLiteral(" px"));
	m_glyphPageSpin->setObjectName(QStringLiteral("fontGlyphPageSpin"));
	m_glyphXSpin->setObjectName(QStringLiteral("fontGlyphXSpin"));
	m_glyphYSpin->setObjectName(QStringLiteral("fontGlyphYSpin"));
	m_glyphWSpin->setObjectName(QStringLiteral("fontGlyphWSpin"));
	m_glyphHSpin->setObjectName(QStringLiteral("fontGlyphHSpin"));

	for (QSpinBox* sp : {m_glyphPageSpin, m_glyphXSpin, m_glyphYSpin, m_glyphWSpin, m_glyphHSpin}) {
		connect(sp, &QSpinBox::editingFinished, this, [this]() { applyGlyphRectControls(); });
	}

	auto* xyRow = new QHBoxLayout;
	xyRow->setSpacing(4);
	xyRow->addWidget(m_glyphXSpin);
	xyRow->addWidget(m_glyphYSpin);
	auto* whRow = new QHBoxLayout;
	whRow->setSpacing(4);
	whRow->addWidget(m_glyphWSpin);
	whRow->addWidget(m_glyphHSpin);

	m_glyphUvLabel = new QLabel(QStringLiteral("0.000, 0.000 -> 0.000, 0.000"));
	m_glyphUvLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_glyphUvLabel->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Normalized UV coordinates"));

	auto* uvBtnRow = new QHBoxLayout;
	uvBtnRow->setSpacing(4);
	auto* autoFitBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Auto-Fit Pixels"));
	autoFitBtn->setObjectName(QStringLiteral("fontAutoFitGlyphButton"));
	autoFitBtn->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Auto-fit selected glyph bounds to visible pixels"));
	connect(autoFitBtn, &QPushButton::clicked, this, [this]() { autoFitSelectedGlyph(); });
	auto* clearBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Clear"));
	clearBtn->setObjectName(QStringLiteral("fontClearGlyphButton"));
	clearBtn->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Clear selected glyph pixel bounds"));
	connect(clearBtn, &QPushButton::clicked, this, [this]() {
		if (m_selectedGlyph < 0 || m_selectedGlyph >= m_document.glyphs.size()) { return; }
		const int idx = m_selectedGlyph;
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Clear glyph bounds"), [idx](FontAtlasDocument& doc) {
			if (idx >= 0 && idx < doc.glyphs.size()) {
				FontAtlasGlyph& g = doc.glyphs[idx];
				g.width = g.height = g.pitch = 0;
				g.s = g.t = g.s2 = g.t2 = 0.0f;
			}
		});
	});
	uvBtnRow->addWidget(autoFitBtn);
	uvBtnRow->addWidget(clearBtn);

	uvForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Page"), m_glyphPageSpin);
	uvForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "X / Y"), xyRow);
	uvForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "W / H"), whRow);
	uvForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "UVs"), m_glyphUvLabel);
	uvForm->addRow(uvBtnRow);
	page->addSection(QStringLiteral("glyphRect"), QCoreApplication::translate("SlopStudioFontEditor", "Atlas Rect & UVs"), uvBody);

	// Section 2: Metrics & Spacing
	auto* metBody = new QWidget;
	auto* metForm = new QFormLayout(metBody);
	metForm->setContentsMargins(0, 0, 0, 0);
	metForm->setSpacing(6);

	m_glyphXSkipSpin = makeSpin(-512, 512, 0, QCoreApplication::translate("SlopStudioFontEditor", "Horizontal advance (xSkip)"), QStringLiteral(" px"));
	m_glyphTopSpin = makeSpin(-512, 512, 0, QCoreApplication::translate("SlopStudioFontEditor", "Top bearing from baseline"), QStringLiteral(" px"));
	m_glyphBottomSpin = makeSpin(-512, 512, 0, QCoreApplication::translate("SlopStudioFontEditor", "Bottom offset"), QStringLiteral(" px"));
	m_glyphHorizOffsetSpin = makeSpin(-512, 512, 0, QCoreApplication::translate("SlopStudioFontEditor", "Horizontal offset (left bearing)"), QStringLiteral(" px"));
	m_glyphPitchSpin = makeSpin(0, 4096, 0, QCoreApplication::translate("SlopStudioFontEditor", "Copy pitch"), QStringLiteral(" px"));
	m_glyphBaselineSpin = makeSpin(-512, 512, 0, QCoreApplication::translate("SlopStudioFontEditor", "OpenJK baseline"), QStringLiteral(" px"));
	m_glyphXSkipSpin->setObjectName(QStringLiteral("fontGlyphXSkipSpin"));
	m_glyphTopSpin->setObjectName(QStringLiteral("fontGlyphTopSpin"));

	for (QSpinBox* sp : {m_glyphXSkipSpin, m_glyphTopSpin, m_glyphBottomSpin, m_glyphHorizOffsetSpin, m_glyphPitchSpin, m_glyphBaselineSpin}) {
		connect(sp, &QSpinBox::editingFinished, this, [this]() { applyGlyphMetricControls(); });
	}

	m_glyphShaderEdit = new QLineEdit;
	m_glyphShaderEdit->setMinimumWidth(0);
	m_glyphShaderEdit->setObjectName(QStringLiteral("fontGlyphShaderEdit"));
	m_glyphShaderEdit->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Glyph shader path"));
	connect(m_glyphShaderEdit, &QLineEdit::editingFinished, this, [this]() { applyGlyphMetricControls(); });
	m_glyphShaderLenLabel = new QLabel(QStringLiteral("0 / 31"));
	m_glyphShaderLenLabel->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Shader path length against Q3A/Doom 3 limit"));

	auto* shaderRow = new QHBoxLayout;
	shaderRow->setSpacing(4);
	shaderRow->addWidget(m_glyphShaderEdit, 1);
	shaderRow->addWidget(m_glyphShaderLenLabel);

	metForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Advance (xSkip)"), m_glyphXSkipSpin);
	metForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Top / Bearing Y"), m_glyphTopSpin);
	metForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Bottom"), m_glyphBottomSpin);
	metForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Offset X"), m_glyphHorizOffsetSpin);
	metForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Pitch"), m_glyphPitchSpin);
	metForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Baseline (JK)"), m_glyphBaselineSpin);
	metForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Shader"), shaderRow);
	page->addSection(QStringLiteral("glyphMetrics"), QCoreApplication::translate("SlopStudioFontEditor", "Metrics & Spacing"), metBody);

	// Section 3: Batch Tools & Repacking (folded by default for progressive disclosure).
	auto* batchBody = new QWidget;
	auto* batchForm = new QFormLayout(batchBody);
	batchForm->setContentsMargins(0, 0, 0, 0);
	batchForm->setSpacing(6);

	m_trackingDeltaSpin = makeSpin(-32, 32, 0, QCoreApplication::translate("SlopStudioFontEditor", "Global tracking delta"), QStringLiteral(" px"));
	auto* trackBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Apply"));
	trackBtn->setObjectName(QStringLiteral("fontApplyTrackingButton"));
	connect(trackBtn, &QPushButton::clicked, this, [this]() {
		const int d = m_trackingDeltaSpin->value();
		if (d != 0) {
			applyGlobalTracking(d);
			m_trackingDeltaSpin->setValue(0);
		}
	});
	auto* trackRow = new QHBoxLayout;
	trackRow->setSpacing(4);
	trackRow->addWidget(m_trackingDeltaSpin, 1);
	trackRow->addWidget(trackBtn);

	auto* fitAllBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Auto-Fit All Glyphs"));
	fitAllBtn->setObjectName(QStringLiteral("fontAutoFitAllButton"));
	connect(fitAllBtn, &QPushButton::clicked, this, [this]() { autoFitAllGlyphs(); });

	m_repackSizeCombo = new QComboBox;
	m_repackSizeCombo->setObjectName(QStringLiteral("fontRepackSizeCombo"));
	m_repackSizeCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Repack atlas page size"));
	populatePageSizeCombo(m_repackSizeCombo, 256);

	m_repackPadSpin = makeSpin(0, 16, 2, QCoreApplication::translate("SlopStudioFontEditor", "Repack padding"), QStringLiteral(" px"));
	m_repackMultiPageCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Allow multiple pages"));
	m_repackMultiPageCheck->setChecked(true);

	auto* repackBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Repack Atlas"));
	repackBtn->setObjectName(QStringLiteral("fontRepackButton"));
	connect(repackBtn, &QPushButton::clicked, this, [this]() {
		QString err;
		if (!repackFromCurrentSettings(&err)) {
			setStatusMessage(err);
		}
	});

	batchForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Tracking Δ"), trackRow);
	batchForm->addRow(fitAllBtn);
	batchForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Page size"), m_repackSizeCombo);
	batchForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Padding"), m_repackPadSpin);
	batchForm->addRow(m_repackMultiPageCheck);
	batchForm->addRow(repackBtn);

	auto* batchSection = page->addSection(QStringLiteral("glyphBatch"), QCoreApplication::translate("SlopStudioFontEditor", "Batch & Repack"), batchBody);
	batchSection->setExpanded(false);

	return page;
}

SidebarPage* FontEditorDialog::buildGeneratePage()
{
	auto* page = new SidebarPage(QStringLiteral("generate"), QStringLiteral("sparkle"), QCoreApplication::translate("SlopStudioFontEditor", "Generate"),
		QCoreApplication::translate("SlopStudioFontEditor", "Bake a TrueType/OpenType or system font into a packed single- or multi-page idTech font atlas."));

	// Source section
	auto* srcBody = new QWidget;
	auto* srcForm = new QFormLayout(srcBody);
	srcForm->setContentsMargins(0, 0, 0, 0);
	srcForm->setSpacing(6);

	m_genSourceCombo = new QComboBox;
	configureSidebarCombo(m_genSourceCombo);
	m_genSourceCombo->setObjectName(QStringLiteral("fontGenSourceCombo"));
	m_genSourceCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font source type"));
	m_genSourceCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "System Font"), 0);
	m_genSourceCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "TTF / OTF File"), 1);

	m_genFamilyCombo = new QComboBox;
	configureSidebarCombo(m_genFamilyCombo);
	m_genFamilyCombo->setObjectName(QStringLiteral("fontGenFamilyCombo"));
	m_genFamilyCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "System font family"));
	const QStringList families = QFontDatabase::families();
	for (const QString& fam : families) {
		if (!QFontDatabase::isPrivateFamily(fam)) {
			m_genFamilyCombo->addItem(fam);
		}
	}
	if (m_genFamilyCombo->count() == 0) {
		m_genFamilyCombo->addItem(QStringLiteral("Sans Serif"));
	} else {
		static const QStringList kPreferredFamilies = {
			QStringLiteral("Segoe UI"), QStringLiteral("Arial"), QStringLiteral("DejaVu Sans"),
			QStringLiteral("Liberation Sans"), QStringLiteral("Noto Sans"), QStringLiteral("Helvetica"),
		};
		int chosen = -1;
		for (const QString& pref : kPreferredFamilies) {
			chosen = m_genFamilyCombo->findText(pref, Qt::MatchFixedString);
			if (chosen >= 0) { break; }
		}
		if (chosen < 0) {
			chosen = m_genFamilyCombo->findText(QFontDatabase::systemFont(QFontDatabase::GeneralFont).family(), Qt::MatchFixedString);
		}
		if (chosen >= 0) {
			m_genFamilyCombo->setCurrentIndex(chosen);
		}
	}

	m_genTtfPathEdit = new QLineEdit;
	m_genTtfPathEdit->setMinimumWidth(0);
	m_genTtfPathEdit->setObjectName(QStringLiteral("fontGenTtfPathEdit"));
	m_genTtfPathEdit->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "TrueType or OpenType file path"));
	m_genTtfPathEdit->setPlaceholderText(QCoreApplication::translate("SlopStudioFontEditor", "Select .ttf / .otf…"));
	m_genBrowseTtfButton = new QPushButton(studioIcon(QStringLiteral("folder")), QString());
	m_genBrowseTtfButton->setFixedWidth(30);
	m_genBrowseTtfButton->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Browse for a TrueType (.ttf) or OpenType (.otf) font file…"));
	m_genBrowseTtfButton->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Browse for TrueType or OpenType font file"));
	connect(m_genBrowseTtfButton, &QPushButton::clicked, this, [this]() {
		const QString path = QFileDialog::getOpenFileName(this, QCoreApplication::translate("SlopStudioFontEditor", "Choose TrueType or OpenType Font"),
			m_context.projectDirectory, QCoreApplication::translate("SlopStudioFontEditor", "Fonts (*.ttf *.otf);;All files (*)"));
		if (!path.isEmpty()) {
			m_loadedTtfBytes.clear();
			m_genTtfPathEdit->setText(path);
			m_genSourceCombo->setCurrentIndex(1);
		}
	});
	auto* ttfRow = new QHBoxLayout;
	ttfRow->setSpacing(4);
	ttfRow->addWidget(m_genTtfPathEdit, 1);
	ttfRow->addWidget(m_genBrowseTtfButton);

	connect(m_genSourceCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		const bool isFile = (idx == 1);
		m_genFamilyCombo->setEnabled(!isFile);
		m_genTtfPathEdit->setEnabled(isFile);
		m_genBrowseTtfButton->setEnabled(isFile);
	});
	m_genTtfPathEdit->setEnabled(false);
	m_genBrowseTtfButton->setEnabled(false);

	srcForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Source"), m_genSourceCombo);
	srcForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Family"), m_genFamilyCombo);
	srcForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "TTF / OTF"), ttfRow);
	page->addSection(QStringLiteral("genSource"), QCoreApplication::translate("SlopStudioFontEditor", "Font Source"), srcBody);

	// Typography & Layout section
	auto* typoBody = new QWidget;
	auto* typoForm = new QFormLayout(typoBody);
	typoForm->setContentsMargins(0, 0, 0, 0);
	typoForm->setSpacing(6);

	m_genPointSizeSpin = makeSpin(6, 128, 24, QCoreApplication::translate("SlopStudioFontEditor", "Point size"), QStringLiteral(" pt"));
	m_genPointSizeSpin->setObjectName(QStringLiteral("fontGenPointSizeSpin"));

	auto* styleRow = new QHBoxLayout;
	styleRow->setSpacing(4);
	m_genBoldCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Bold"));
	m_genItalicCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Italic"));
	m_genAntialiasCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "AA"));
	m_genAntialiasCheck->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Antialiased smooth glyph rendering"));
	m_genAntialiasCheck->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Antialiased rendering"));
	m_genAntialiasCheck->setChecked(true);
	styleRow->addWidget(m_genBoldCheck);
	styleRow->addWidget(m_genItalicCheck);
	styleRow->addWidget(m_genAntialiasCheck);
	styleRow->addStretch(1);

	m_genCharsetCombo = new QComboBox;
	configureSidebarCombo(m_genCharsetCombo);
	m_genCharsetCombo->setObjectName(QStringLiteral("fontGenCharsetCombo"));
	m_genCharsetCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Character set"));
	m_genCharsetCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "ASCII (32–126)"), static_cast<int>(FontAtlasCharset::AsciiPrintable));
	m_genCharsetCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Latin-1 (32–255)"), static_cast<int>(FontAtlasCharset::Latin1));
	m_genCharsetCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Upper & Digits"), static_cast<int>(FontAtlasCharset::UpperAndDigits));
	m_genCharsetCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Custom"), static_cast<int>(FontAtlasCharset::Custom));

	m_genCustomCharsEdit = new QLineEdit;
	m_genCustomCharsEdit->setMinimumWidth(0);
	m_genCustomCharsEdit->setPlaceholderText(QCoreApplication::translate("SlopStudioFontEditor", "Custom characters"));
	m_genCustomCharsEdit->setEnabled(false);
	connect(m_genCharsetCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		m_genCustomCharsEdit->setEnabled(idx >= 0 && m_genCharsetCombo->itemData(idx).toInt() == static_cast<int>(FontAtlasCharset::Custom));
	});

	m_genPageSizeCombo = new QComboBox;
	m_genPageSizeCombo->setObjectName(QStringLiteral("fontGenPageSizeCombo"));
	m_genPageSizeCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Atlas page dimensions"));
	populatePageSizeCombo(m_genPageSizeCombo, 256);

	m_genPaddingSpin = makeSpin(0, 16, 2, QCoreApplication::translate("SlopStudioFontEditor", "Glyph padding"), QStringLiteral(" px"));
	m_genMultiPageCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Auto multi-page packing"));
	m_genMultiPageCheck->setChecked(true);

	typoForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Size"), m_genPointSizeSpin);
	typoForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Style"), styleRow);
	typoForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Charset"), m_genCharsetCombo);
	typoForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Custom"), m_genCustomCharsEdit);
	typoForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Page size"), m_genPageSizeCombo);
	typoForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Padding"), m_genPaddingSpin);
	typoForm->addRow(m_genMultiPageCheck);
	page->addSection(QStringLiteral("genTypo"), QCoreApplication::translate("SlopStudioFontEditor", "Typography & Packing"), typoBody);

	// Appearance & Effects section
	auto* fxBody = new QWidget;
	auto* fxForm = new QFormLayout(fxBody);
	fxForm->setContentsMargins(0, 0, 0, 0);
	fxForm->setSpacing(6);

	m_genChannelCombo = new QComboBox;
	configureSidebarCombo(m_genChannelCombo);
	m_genChannelCombo->setObjectName(QStringLiteral("fontGenChannelCombo"));
	m_genChannelCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Output pixel channel mode"));
	m_genChannelCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "White + Alpha (Q3/D3)"), static_cast<int>(FontAtlasChannelMode::WhiteOnTransparent));
	m_genChannelCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Coloured RGBA"), static_cast<int>(FontAtlasChannelMode::ColoredOnTransparent));
	m_genChannelCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "White on Black"), static_cast<int>(FontAtlasChannelMode::WhiteOnBlack));

	m_genFillColor = new ColorSwatchButton;
	m_genFillColor->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Glyph fill colour"));
	m_genFillColor->setColor(QColor(255, 255, 255, 255));
	attachColorDialog(m_genFillColor, QCoreApplication::translate("SlopStudioFontEditor", "Choose Glyph Fill Colour"), this);

	m_genOutlineCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Outline stroke"));
	m_genOutlineWidthSpin = makeSpin(1, 6, 1, QCoreApplication::translate("SlopStudioFontEditor", "Outline stroke width"), QStringLiteral(" px"));
	m_genOutlineColor = new ColorSwatchButton;
	m_genOutlineColor->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Outline colour"));
	m_genOutlineColor->setColor(QColor(0, 0, 0, 255));
	attachColorDialog(m_genOutlineColor, QCoreApplication::translate("SlopStudioFontEditor", "Choose Outline Colour"), this);

	auto* outRow = new QHBoxLayout;
	outRow->setSpacing(4);
	outRow->addWidget(m_genOutlineWidthSpin);
	outRow->addWidget(m_genOutlineColor, 1);

	m_genShadowCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Drop shadow"));
	m_genShadowXSpin = makeSpin(-8, 8, 1, QCoreApplication::translate("SlopStudioFontEditor", "Shadow X offset"), QStringLiteral(" px"));
	m_genShadowYSpin = makeSpin(-8, 8, 1, QCoreApplication::translate("SlopStudioFontEditor", "Shadow Y offset"), QStringLiteral(" px"));
	m_genShadowColor = new ColorSwatchButton;
	m_genShadowColor->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Drop shadow colour"));
	m_genShadowColor->setColor(QColor(0, 0, 0, 180));
	attachColorDialog(m_genShadowColor, QCoreApplication::translate("SlopStudioFontEditor", "Choose Shadow Colour"), this);

	auto* shRow = new QHBoxLayout;
	shRow->setSpacing(4);
	shRow->addWidget(m_genShadowXSpin);
	shRow->addWidget(m_genShadowYSpin);
	shRow->addWidget(m_genShadowColor, 1);

	fxForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Channels"), m_genChannelCombo);
	fxForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Fill"), m_genFillColor);
	fxForm->addRow(m_genOutlineCheck);
	fxForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Outline"), outRow);
	fxForm->addRow(m_genShadowCheck);
	fxForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Shadow"), shRow);
	auto* fxSec = page->addSection(QStringLiteral("genEffects"), QCoreApplication::translate("SlopStudioFontEditor", "Appearance & Effects"), fxBody);
	fxSec->setExpanded(false);

	// Generate action buttons
	auto* actionsBox = new QWidget;
	auto* actionsLayout = new QVBoxLayout(actionsBox);
	actionsLayout->setContentsMargins(0, 4, 0, 0);
	actionsLayout->setSpacing(6);

	auto* genBtn = new QPushButton(studioIcon(QStringLiteral("sparkle")), QCoreApplication::translate("SlopStudioFontEditor", "Generate Atlas"));
	genBtn->setObjectName(QStringLiteral("fontGenerateButton"));
	genBtn->setProperty("variant", QStringLiteral("primary"));
	genBtn->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Generate font atlas from settings"));
	connect(genBtn, &QPushButton::clicked, this, [this]() {
		QString err;
		if (!generateFromCurrentSettings(&err)) {
			setStatusMessage(err);
		}
	});
	actionsLayout->addWidget(genBtn);

	auto* d3ExportBtn = new QPushButton(studioIcon(QStringLiteral("export")), QCoreApplication::translate("SlopStudioFontEditor", "Export Doom 3 Set…"));
	d3ExportBtn->setObjectName(QStringLiteral("fontExportDoom3SetButton"));
	d3ExportBtn->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Generate and write fontImage_12.dat, fontImage_24.dat, fontImage_48.dat and all atlas pages."));
	connect(d3ExportBtn, &QPushButton::clicked, this, [this]() { exportDoom3SetDialog(); });
	actionsLayout->addWidget(d3ExportBtn);

	m_stageDoom3SetButton = new QPushButton(studioIcon(QStringLiteral("package")), QCoreApplication::translate("SlopStudioFontEditor", "Stage Doom 3 Set"));
	m_stageDoom3SetButton->setObjectName(QStringLiteral("fontStageDoom3SetButton"));
	m_stageDoom3SetButton->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Generate all three Doom 3 font sizes (12, 24, 48 pt) and stage them into the open package."));
	connect(m_stageDoom3SetButton, &QPushButton::clicked, this, [this]() {
		QString err;
		if (!stageDoom3Set(&err)) {
			setStatusMessage(err);
		}
	});
	actionsLayout->addWidget(m_stageDoom3SetButton);

	page->addWidget(actionsBox);
	return page;
}

SidebarPage* FontEditorDialog::buildExportPage()
{
	auto* page = new SidebarPage(QStringLiteral("export"), QStringLiteral("export"), QCoreApplication::translate("SlopStudioFontEditor", "Font & Export"),
		QCoreApplication::translate("SlopStudioFontEditor", "Configure font-wide metrics, manage atlas pages, edit pixels in Texture Editor, and export or stage."));

	// Font Properties section
	auto* propBody = new QWidget;
	auto* propForm = new QFormLayout(propBody);
	propForm->setContentsMargins(0, 0, 0, 0);
	propForm->setSpacing(6);

	m_fontNameEdit = new QLineEdit;
	m_fontNameEdit->setMinimumWidth(0);
	m_fontNameEdit->setObjectName(QStringLiteral("fontNameEdit"));
	m_fontNameEdit->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font metrics name"));
	m_fontNameLenLabel = new QLabel(QStringLiteral("0 / 63"));
	auto* nameRow = new QHBoxLayout;
	nameRow->setSpacing(4);
	nameRow->addWidget(m_fontNameEdit, 1);
	nameRow->addWidget(m_fontNameLenLabel);

	m_fontPointSizeSpin = makeSpin(4, 256, 24, QCoreApplication::translate("SlopStudioFontEditor", "Font point size"), QStringLiteral(" pt"));
	m_fontGlyphScaleSpin = new QDoubleSpinBox;
	m_fontGlyphScaleSpin->setMinimumWidth(0);
	m_fontGlyphScaleSpin->setRange(0.05, 64.0);
	m_fontGlyphScaleSpin->setDecimals(4);
	m_fontGlyphScaleSpin->setSingleStep(0.25);
	m_fontGlyphScaleSpin->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Quake III / Doom 3 glyphScale"));
	auto* autoScaleBtn = new QPushButton(QStringLiteral("48/pt"));
	autoScaleBtn->setMinimumWidth(0);
	autoScaleBtn->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Set glyphScale to 48 / pointSize (standard Q3A and Doom 3 formula)."));
	connect(autoScaleBtn, &QPushButton::clicked, this, [this]() {
		const int pt = std::max(1, m_fontPointSizeSpin->value());
		m_fontGlyphScaleSpin->setValue(48.0 / static_cast<double>(pt));
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Auto glyphScale"), [pt](FontAtlasDocument& doc) {
			doc.glyphScale = 48.0f / static_cast<float>(pt);
		});
	});
	auto* scaleRow = new QHBoxLayout;
	scaleRow->setSpacing(4);
	scaleRow->addWidget(m_fontGlyphScaleSpin, 1);
	scaleRow->addWidget(autoScaleBtn);

	m_fontLineHeightSpin = makeSpin(4, 512, 28, QCoreApplication::translate("SlopStudioFontEditor", "Line height"), QStringLiteral(" px"));
	m_fontAscenderSpin = makeSpin(-256, 512, 22, QCoreApplication::translate("SlopStudioFontEditor", "Ascender"), QStringLiteral(" px"));
	m_fontDescenderSpin = makeSpin(-256, 256, -6, QCoreApplication::translate("SlopStudioFontEditor", "Descender"), QStringLiteral(" px"));

	const auto commitProps = [this]() {
		if (m_updatingUi) { return; }
		const QString name = m_fontNameEdit->text().trimmed();
		const int pt = m_fontPointSizeSpin->value();
		const float sc = static_cast<float>(m_fontGlyphScaleSpin->value());
		const int lh = m_fontLineHeightSpin->value();
		const int asc = m_fontAscenderSpin->value();
		const int desc = m_fontDescenderSpin->value();
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Edit font metrics"), [=](FontAtlasDocument& doc) {
			doc.name = name;
			doc.pointSize = pt;
			doc.glyphScale = sc;
			doc.lineHeight = lh;
			doc.ascender = asc;
			doc.descender = desc;
		});
	};
	connect(m_fontNameEdit, &QLineEdit::editingFinished, this, commitProps);
	connect(m_fontPointSizeSpin, &QSpinBox::editingFinished, this, commitProps);
	connect(m_fontGlyphScaleSpin, &QDoubleSpinBox::editingFinished, this, commitProps);
	connect(m_fontLineHeightSpin, &QSpinBox::editingFinished, this, commitProps);
	connect(m_fontAscenderSpin, &QSpinBox::editingFinished, this, commitProps);
	connect(m_fontDescenderSpin, &QSpinBox::editingFinished, this, commitProps);

	propForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Name"), nameRow);
	propForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Point size"), m_fontPointSizeSpin);
	propForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "glyphScale"), scaleRow);
	propForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Line height"), m_fontLineHeightSpin);
	propForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Ascender"), m_fontAscenderSpin);
	propForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Descender"), m_fontDescenderSpin);
	page->addSection(QStringLiteral("fontProps"), QCoreApplication::translate("SlopStudioFontEditor", "Font Properties"), propBody);

	// Pages section
	auto* pagesBody = new QWidget;
	auto* pagesLayout = new QVBoxLayout(pagesBody);
	pagesLayout->setContentsMargins(0, 0, 0, 0);
	pagesLayout->setSpacing(6);

	m_pagesList = new QListWidget;
	m_pagesList->setMinimumWidth(0);
	m_pagesList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_pagesList->setTextElideMode(Qt::ElideMiddle);
	m_pagesList->setObjectName(QStringLiteral("fontPagesList"));
	m_pagesList->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font atlas texture pages"));
	m_pagesList->setMaximumHeight(96);
	connect(m_pagesList, &QListWidget::currentRowChanged, this, [this](int row) {
		if (m_updatingUi || row < 0 || row >= m_document.pages.size()) { return; }
		m_canvas->setActivePage(row);
		if (m_pageCombo && row < m_pageCombo->count()) {
			const QSignalBlocker b(m_pageCombo);
			m_pageCombo->setCurrentIndex(row);
		}
		refreshPageList();
	});
	pagesLayout->addWidget(m_pagesList);

	m_pageShaderEdit = new QLineEdit;
	m_pageShaderEdit->setMinimumWidth(0);
	m_pageShaderEdit->setObjectName(QStringLiteral("fontPageShaderEdit"));
	m_pageShaderEdit->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Selected page shaderName"));
	m_pageShaderLenLabel = new QLabel(QStringLiteral("0 / 31"));
	connect(m_pageShaderEdit, &QLineEdit::editingFinished, this, [this]() {
		if (m_updatingUi) { return; }
		const int p = activePage();
		const QString nextName = m_pageShaderEdit->text().trimmed();
		if (p < 0 || p >= m_document.pages.size() || nextName == m_document.pages.at(p).shaderName) { return; }
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Rename atlas page shader"), [p, nextName](FontAtlasDocument& doc) {
			if (p >= 0 && p < doc.pages.size()) {
				doc.pages[p].shaderName = nextName;
				doc.syncPageShaderNames();
			}
		});
	});
	auto* pgShaderRow = new QHBoxLayout;
	pgShaderRow->setSpacing(4);
	pgShaderRow->addWidget(m_pageShaderEdit, 1);
	pgShaderRow->addWidget(m_pageShaderLenLabel);
	pagesLayout->addLayout(pgShaderRow);

	auto* pgBtns1 = new QHBoxLayout;
	pgBtns1->setSpacing(4);
	auto* importPgBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Import…"));
	importPgBtn->setMinimumWidth(0);
	importPgBtn->setObjectName(QStringLiteral("fontImportPageButton"));
	connect(importPgBtn, &QPushButton::clicked, this, [this]() { importPageImageDialog(); });
	m_editPageInTexButton = new QPushButton(studioIcon(QStringLiteral("image")), QCoreApplication::translate("SlopStudioFontEditor", "Edit Pixels"));
	m_editPageInTexButton->setMinimumWidth(0);
	m_editPageInTexButton->setObjectName(QStringLiteral("fontEditPageInTextureEditorButton"));
	m_editPageInTexButton->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Open the active atlas page in SlopStudio's Texture Editor."));
	connect(m_editPageInTexButton, &QPushButton::clicked, this, [this]() {
		const int p = activePage();
		if (editPageInTextureEditor && p >= 0 && p < m_document.pages.size() && !m_document.pages.at(p).image.isNull()) {
			editPageInTextureEditor(m_document.pages.at(p).image, m_document.pages.at(p).shaderName);
		}
	});
	pgBtns1->addWidget(importPgBtn, 1);
	pgBtns1->addWidget(m_editPageInTexButton, 1);
	pagesLayout->addLayout(pgBtns1);

	auto* pgBtns2 = new QHBoxLayout;
	pgBtns2->setSpacing(4);
	auto* addPgBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Add Page"));
	addPgBtn->setMinimumWidth(0);
	connect(addPgBtn, &QPushButton::clicked, this, [this]() {
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Add atlas page"), [](FontAtlasDocument& doc) {
			const QSize sz = (!doc.pages.isEmpty() && !doc.pages.first().image.isNull()) ? doc.pages.first().size() : QSize(256, 256);
			FontAtlasPage np;
			np.image = QImage(sz, QImage::Format_RGBA8888);
			np.image.fill(Qt::transparent);
			np.shaderName = formatPageShaderName(doc.pagePathTemplate, static_cast<int>(doc.pages.size()), doc.pointSize, doc.familyName, doc.atlasImageFormat);
			doc.pages.push_back(std::move(np));
		});
		m_canvas->setActivePage(static_cast<int>(m_document.pages.size()) - 1);
		refreshAll();
	});
	auto* remPgBtn = new QPushButton(QCoreApplication::translate("SlopStudioFontEditor", "Remove"));
	remPgBtn->setMinimumWidth(0);
	remPgBtn->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Remove active atlas page"));
	connect(remPgBtn, &QPushButton::clicked, this, [this]() {
		const int p = activePage();
		if (m_document.pages.size() <= 1 || p < 0 || p >= m_document.pages.size()) { return; }
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Remove atlas page"), [p](FontAtlasDocument& doc) {
			doc.pages.removeAt(p);
			for (FontAtlasGlyph& g : doc.glyphs) {
				if (g.pageIndex == p) {
					g.width = g.height = g.pitch = 0;
					g.s = g.t = g.s2 = g.t2 = 0.0f;
					g.pageIndex = 0;
				} else if (g.pageIndex > p) {
					--g.pageIndex;
				}
			}
			doc.syncPageShaderNames();
		});
	});
	pgBtns2->addWidget(addPgBtn, 1);
	pgBtns2->addWidget(remPgBtn, 1);
	pagesLayout->addLayout(pgBtns2);
	page->addSection(QStringLiteral("fontPages"), QCoreApplication::translate("SlopStudioFontEditor", "Atlas Pages"), pagesBody);

	// Export & Package Staging section
	auto* expBody = new QWidget;
	auto* expForm = new QFormLayout(expBody);
	expForm->setContentsMargins(0, 0, 0, 0);
	expForm->setSpacing(6);

	m_atlasFormatCombo = new QComboBox;
	m_atlasFormatCombo->setObjectName(QStringLiteral("fontAtlasImageFormatCombo"));
	m_atlasFormatCombo->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Atlas page image format"));
	populateAtlasFormatCombo(m_atlasFormatCombo);
	connect(m_atlasFormatCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
		if (m_updatingUi || idx < 0) { return; }
		const QString fmt = m_atlasFormatCombo->itemData(idx).toString();
		if (fmt == m_document.atlasImageFormat) { return; }
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Change atlas image format"), [fmt](FontAtlasDocument& doc) {
			doc.atlasImageFormat = fmt;
			doc.pagePathTemplate = defaultPageTemplateForFormat(doc.format, doc.familyName, fmt);
			for (int p = 0; p < doc.pages.size(); ++p) {
				doc.pages[p].shaderName = formatPageShaderName(doc.pagePathTemplate, p, doc.pointSize, doc.familyName, fmt);
			}
			doc.syncPageShaderNames();
		});
	});

	m_pageTemplateEdit = new QLineEdit;
	m_pageTemplateEdit->setMinimumWidth(0);
	m_pageTemplateEdit->setObjectName(QStringLiteral("fontPageTemplateEdit"));
	m_pageTemplateEdit->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Atlas page path template"));
	m_pageTemplateEdit->setToolTip(QCoreApplication::translate("SlopStudioFontEditor", "Placeholders: %1 page index, %2 point size, %3 family name.")
		.arg(QStringLiteral("%p"), QStringLiteral("%s"), QStringLiteral("%n")));
	connect(m_pageTemplateEdit, &QLineEdit::editingFinished, this, [this]() {
		if (m_updatingUi) { return; }
		const QString tmpl = m_pageTemplateEdit->text().trimmed();
		if (tmpl.isEmpty() || tmpl == m_document.pagePathTemplate) { return; }
		commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Update page path template"), [tmpl](FontAtlasDocument& doc) {
			doc.pagePathTemplate = tmpl;
			for (int p = 0; p < doc.pages.size(); ++p) {
				doc.pages[p].shaderName = formatPageShaderName(tmpl, p, doc.pointSize, doc.familyName, doc.atlasImageFormat);
			}
			doc.syncPageShaderNames();
		});
	});

	m_exportPathEdit = new QLineEdit;
	m_exportPathEdit->setMinimumWidth(0);
	m_exportPathEdit->setObjectName(QStringLiteral("fontExportVirtualPathEdit"));
	m_exportPathEdit->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Metrics file output path"));

	m_replaceExistingCheck = new QCheckBox(QCoreApplication::translate("SlopStudioFontEditor", "Replace existing entries"));
	m_replaceExistingCheck->setChecked(true);

	auto* expBtn = new QPushButton(studioIcon(QStringLiteral("export")), QCoreApplication::translate("SlopStudioFontEditor", "Export to Folder…"));
	expBtn->setMinimumWidth(0);
	expBtn->setObjectName(QStringLiteral("fontExportBundleButton"));
	connect(expBtn, &QPushButton::clicked, this, [this]() { exportBundleDialog(); });

	m_stageBundleButton = new QPushButton(studioIcon(QStringLiteral("package")), QCoreApplication::translate("SlopStudioFontEditor", "Stage in Package"));
	m_stageBundleButton->setMinimumWidth(0);
	m_stageBundleButton->setObjectName(QStringLiteral("fontStageBundleButton"));
	m_stageBundleButton->setProperty("variant", QStringLiteral("primary"));
	connect(m_stageBundleButton, &QPushButton::clicked, this, [this]() {
		QString err;
		if (!stageCurrentBundle(&err)) {
			setStatusMessage(err);
		}
	});

	expForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Page format"), m_atlasFormatCombo);
	expForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Template"), m_pageTemplateEdit);
	expForm->addRow(QCoreApplication::translate("SlopStudioFontEditor", "Output path"), m_exportPathEdit);
	expForm->addRow(m_replaceExistingCheck);
	expForm->addRow(expBtn);
	expForm->addRow(m_stageBundleButton);
	page->addSection(QStringLiteral("fontExport"), QCoreApplication::translate("SlopStudioFontEditor", "Export & Package Staging"), expBody);

	return page;
}

SidebarPage* FontEditorDialog::buildProblemsPage()
{
	auto* page = new SidebarPage(QStringLiteral("problems"), QStringLiteral("warning"), QCoreApplication::translate("SlopStudioFontEditor", "Problems"),
		QCoreApplication::translate("SlopStudioFontEditor", "Engine-compatibility checks for Q3A, Doom 3, OpenJK, and fixed-grid font atlases. Click an issue to jump to it."));
	page->setScrollable(false);

	m_problemsList = new QListWidget;
	m_problemsList->setObjectName(QStringLiteral("fontProblemsList"));
	m_problemsList->setAccessibleName(QCoreApplication::translate("SlopStudioFontEditor", "Font atlas validation issues"));
	m_problemsList->setWordWrap(true);
	connect(m_problemsList, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
		if (!item) { return; }
		const int gIdx = item->data(Qt::UserRole).toInt();
		const int pIdx = item->data(Qt::UserRole + 1).toInt();
		if (pIdx >= 0 && pIdx < m_document.pages.size()) {
			m_canvas->setActivePage(pIdx);
			refreshPageSelector();
		}
		if (gIdx >= 0 && gIdx < m_document.glyphs.size()) {
			selectGlyph(gIdx, true);
		}
	});
	connect(m_problemsList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
		if (!item) { return; }
		const int gIdx = item->data(Qt::UserRole).toInt();
		const int pIdx = item->data(Qt::UserRole + 1).toInt();
		if (pIdx >= 0 && pIdx < m_document.pages.size()) {
			m_canvas->setActivePage(pIdx);
			refreshPageSelector();
		}
		if (gIdx >= 0 && gIdx < m_document.glyphs.size()) {
			selectGlyph(gIdx, true);
		}
	});
	page->addWidget(m_problemsList, 1);
	return page;
}

// ---------------------------------------------------------------------------
// Document lifecycle & Undo/Redo
// ---------------------------------------------------------------------------

int FontEditorDialog::activePage() const
{
	return m_canvas ? m_canvas->activePage() : 0;
}

void FontEditorDialog::setDocument(FontAtlasDocument document, const QString& sourcePath, bool markClean)
{
	m_document = std::move(document);
	m_sourceLabel = sourcePath;
	m_projectPath = isSlopFontPath(sourcePath) ? sourcePath : QString();
	m_selectedGlyph = m_document.glyphIndexForCode('A');
	if (m_selectedGlyph < 0) {
		for (int i = 0; i < m_document.glyphs.size(); ++i) {
			if (m_document.glyphs.at(i).hasPixels()) {
				m_selectedGlyph = i;
				break;
			}
		}
	}

	m_history.clear();
	m_history.push_back({QCoreApplication::translate("SlopStudioFontEditor", "Initial state"), m_document, m_selectedGlyph});
	m_undoIndex = 0;
	m_savedUndoIndex = markClean ? 0 : -1;
	m_dirty = !markClean;

	if (m_canvas) {
		m_canvas->setDocument(&m_document);
		m_canvas->setActivePage(0);
		m_canvas->setSelectedGlyph(m_selectedGlyph);
		m_canvas->zoomToFit();
	}
	refreshAll();
	refreshContext();
}

void FontEditorDialog::pushHistory(const QString& label)
{
	if (m_undoIndex + 1 < m_history.size()) {
		m_history.resize(m_undoIndex + 1);
	}
	m_history.push_back({label, m_document, m_selectedGlyph});
	if (m_history.size() > kMaxHistoryEntries) {
		m_history.removeFirst();
		--m_savedUndoIndex;
	}
	m_undoIndex = static_cast<int>(m_history.size()) - 1;
	m_dirty = (m_undoIndex != m_savedUndoIndex);
	updateUndoActions();
	refreshWindowTitle();
}

void FontEditorDialog::commitMutation(const QString& label, const std::function<void(FontAtlasDocument&)>& mutator)
{
	mutator(m_document);
	pushHistory(label);
	if (m_canvas) {
		m_canvas->invalidatePageCache();
	}
	refreshAll();
	setStatusMessage(label);
}

void FontEditorDialog::undo()
{
	if (!canUndo()) {
		return;
	}
	--m_undoIndex;
	m_document = m_history.at(m_undoIndex).document;
	m_selectedGlyph = m_history.at(m_undoIndex).selectedGlyph;
	m_dirty = (m_undoIndex != m_savedUndoIndex);
	if (m_canvas) {
		m_canvas->setDocument(&m_document);
		m_canvas->setSelectedGlyph(m_selectedGlyph);
		m_canvas->invalidatePageCache();
	}
	refreshAll();
	setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Undid: %1").arg(m_history.at(m_undoIndex + 1).label));
}

void FontEditorDialog::redo()
{
	if (!canRedo()) {
		return;
	}
	++m_undoIndex;
	m_document = m_history.at(m_undoIndex).document;
	m_selectedGlyph = m_history.at(m_undoIndex).selectedGlyph;
	m_dirty = (m_undoIndex != m_savedUndoIndex);
	if (m_canvas) {
		m_canvas->setDocument(&m_document);
		m_canvas->setSelectedGlyph(m_selectedGlyph);
		m_canvas->invalidatePageCache();
	}
	refreshAll();
	setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Redid: %1").arg(m_history.at(m_undoIndex).label));
}

bool FontEditorDialog::openFromPath(const QString& filePath, QString* error)
{
	const QFileInfo fi(filePath);
	const QString ext = fi.suffix().toLower();
	if (ext == QStringLiteral("ttf") || ext == QStringLiteral("otf")) {
		QFile f(filePath);
		if (!f.open(QIODevice::ReadOnly)) {
			const QString msg = QCoreApplication::translate("SlopStudioFontEditor", "Unable to read %1: %2").arg(filePath, f.errorString());
			if (error) { *error = msg; }
			setStatusMessage(msg);
			return false;
		}
		loadTtfForGeneration(filePath, f.readAll(), true);
		return true;
	}

	const FontAtlasLoadResult loaded = loadFontAtlasFromDisk(filePath, m_context.palette.palette);
	if (!loaded.loaded) {
		if (error) { *error = loaded.error; }
		setStatusMessage(loaded.error);
		return false;
	}
	setDocument(loaded.document, filePath, true);
	setStatusMessage(loaded.warnings.isEmpty()
		? QCoreApplication::translate("SlopStudioFontEditor", "Opened %1 (%2 active glyphs, %3 page(s)).").arg(fi.fileName()).arg(m_document.activeGlyphCount()).arg(m_document.pages.size())
		: loaded.warnings.first());
	return true;
}

bool FontEditorDialog::openFromBytes(const QString& virtualPath, const QByteArray& bytes,
	const PackageArchiveReader* archive, QString* error)
{
	const QString ext = QFileInfo(virtualPath).suffix().toLower();
	if (ext == QStringLiteral("ttf") || ext == QStringLiteral("otf") || looksLikeSfntFont(bytes)) {
		loadTtfForGeneration(virtualPath, bytes, true);
		return true;
	}

	const FontAtlasLoadResult loaded = loadFontAtlasBytes(virtualPath, bytes, archive, m_context.palette.palette);
	if (!loaded.loaded) {
		if (error) { *error = loaded.error; }
		setStatusMessage(loaded.error);
		return false;
	}
	setDocument(loaded.document, virtualPath, true);
	setStatusMessage(loaded.warnings.isEmpty()
		? QCoreApplication::translate("SlopStudioFontEditor", "Opened %1 (%2 active glyphs, %3 page(s)).").arg(virtualPath).arg(m_document.activeGlyphCount()).arg(m_document.pages.size())
		: loaded.warnings.first());
	return true;
}

void FontEditorDialog::loadTtfForGeneration(const QString& sourceLabel, const QByteArray& ttfBytes, bool generateImmediately)
{
	m_loadedTtfBytes = ttfBytes;
	m_genTtfPathEdit->setText(sourceLabel);
	m_genSourceCombo->setCurrentIndex(1);
	if (m_sidebar) {
		m_sidebar->showPage(QStringLiteral("generate"));
	}
	if (generateImmediately) {
		QString err;
		if (!generateFromCurrentSettings(&err)) {
			setStatusMessage(err);
		}
	}
}

void FontEditorDialog::replacePageImage(int pageIndex, const QImage& image)
{
	if (pageIndex < 0 || pageIndex >= m_document.pages.size() || image.isNull()) {
		return;
	}
	const QImage rgba = image.convertToFormat(QImage::Format_RGBA8888);
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Replace atlas page %1 pixels").arg(pageIndex), [pageIndex, rgba](FontAtlasDocument& doc) {
		if (pageIndex >= 0 && pageIndex < doc.pages.size()) {
			doc.pages[pageIndex].image = rgba;
		}
	});
}

bool FontEditorDialog::saveProjectToPath(const QString& filePath, bool overwrite, QString* error)
{
	if (QFileInfo::exists(filePath) && !overwrite) {
		const QString msg = QCoreApplication::translate("SlopStudioFontEditor", "Destination already exists: %1").arg(filePath);
		if (error) { *error = msg; }
		return false;
	}
	QString err;
	const QByteArray bytes = encodeSlopFontProjectBytes(m_document, &err);
	if (bytes.isEmpty()) {
		if (error) { *error = err; }
		return false;
	}
	QSaveFile sf(filePath);
	if (!sf.open(QIODevice::WriteOnly) || sf.write(bytes) != bytes.size() || !sf.commit()) {
		const QString msg = QCoreApplication::translate("SlopStudioFontEditor", "Unable to save %1: %2").arg(filePath, sf.errorString());
		if (error) { *error = msg; }
		return false;
	}
	m_projectPath = filePath;
	m_sourceLabel = filePath;
	m_savedUndoIndex = m_undoIndex;
	m_dirty = false;
	refreshWindowTitle();
	setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Saved font project to %1.").arg(QFileInfo(filePath).fileName()));
	if (activity) {
		activity(QCoreApplication::translate("SlopStudioFontEditor", "Font Atlas Saved"), filePath,
			QCoreApplication::translate("SlopStudioFontEditor", "Saved %1 (%2 active glyphs, %3 page(s)).").arg(QFileInfo(filePath).fileName()).arg(m_document.activeGlyphCount()).arg(m_document.pages.size()));
	}
	return true;
}

bool FontEditorDialog::exportBundleToDirectory(const QString& directory, bool overwrite, QString* error)
{
	const QString outPath = m_exportPathEdit ? m_exportPathEdit->text().trimmed() : m_document.name;
	const FontAtlasExportBundle bundle = exportFontAtlasBundle(m_document, outPath, m_context.palette);
	if (!bundle.succeeded) {
		if (error) { *error = bundle.error; }
		return false;
	}
	QStringList written;
	QString err;
	if (!writeFontAtlasBundleToDirectory(bundle, directory, overwrite, false, &written, &err)) {
		if (error) { *error = err; }
		return false;
	}
	const QString msg = QCoreApplication::translate("SlopStudioFontEditor", "Exported %1 file(s) to %2.").arg(written.size()).arg(directory);
	setStatusMessage(msg);
	if (activity) {
		activity(QCoreApplication::translate("SlopStudioFontEditor", "Font Atlas Exported"), written.isEmpty() ? directory : written.first(), msg);
	}
	return true;
}

bool FontEditorDialog::exportDoom3SetToDirectory(const QString& directory, bool overwrite, QString* error)
{
	const FontAtlasGenerateOptions opts = gatherGenerateOptions();
	const FontAtlasExportBundle bundle = generateDoom3FontSetBundle(opts, m_document.familyName, m_context.palette);
	if (!bundle.succeeded) {
		if (error) { *error = bundle.error; }
		return false;
	}
	QStringList written;
	QString err;
	if (!writeFontAtlasBundleToDirectory(bundle, directory, overwrite, false, &written, &err)) {
		if (error) { *error = err; }
		return false;
	}
	const QString msg = QCoreApplication::translate("SlopStudioFontEditor", "Exported Doom 3 12/24/48 pt font set (%1 files) to %2.").arg(written.size()).arg(directory);
	setStatusMessage(msg);
	if (activity) {
		activity(QCoreApplication::translate("SlopStudioFontEditor", "Doom 3 Font Set Exported"), directory, msg);
	}
	return true;
}

bool FontEditorDialog::stageCurrentBundle(QString* error)
{
	refreshContext();
	if (!stageBundle || !m_context.canStage) {
		const QString msg = QCoreApplication::translate("SlopStudioFontEditor", "Open a package in Packages before staging a font atlas.");
		if (error) { *error = msg; }
		return false;
	}
	const QString outPath = m_exportPathEdit ? m_exportPathEdit->text().trimmed() : m_document.name;
	const FontAtlasExportBundle bundle = exportFontAtlasBundle(m_document, outPath, m_context.palette);
	if (!bundle.succeeded) {
		if (error) { *error = bundle.error; }
		return false;
	}
	const bool replace = m_replaceExistingCheck ? m_replaceExistingCheck->isChecked() : true;
	QString err;
	if (!stageBundle(bundle, replace, &err)) {
		if (error) { *error = err; }
		return false;
	}
	setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Staged %1 font atlas file(s) into package. Save the package to write changes.").arg(bundle.files.size()));
	return true;
}

bool FontEditorDialog::stageDoom3Set(QString* error)
{
	refreshContext();
	if (!stageBundle || !m_context.canStage) {
		const QString msg = QCoreApplication::translate("SlopStudioFontEditor", "Open a package in Packages before staging a Doom 3 font set.");
		if (error) { *error = msg; }
		return false;
	}
	const FontAtlasGenerateOptions opts = gatherGenerateOptions();
	const FontAtlasExportBundle bundle = generateDoom3FontSetBundle(opts, m_document.familyName, m_context.palette);
	if (!bundle.succeeded) {
		if (error) { *error = bundle.error; }
		return false;
	}
	const bool replace = m_replaceExistingCheck ? m_replaceExistingCheck->isChecked() : true;
	QString err;
	if (!stageBundle(bundle, replace, &err)) {
		if (error) { *error = err; }
		return false;
	}
	setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Staged Doom 3 12/24/48 pt font set (%1 files) into package.").arg(bundle.files.size()));
	return true;
}

FontAtlasGenerateOptions FontEditorDialog::gatherGenerateOptions() const
{
	FontAtlasGenerateOptions opts;
	opts.format = m_document.format;
	opts.atlasImageFormat = m_document.atlasImageFormat;
	const bool useFile = m_genSourceCombo && m_genSourceCombo->currentIndex() == 1;
	if (useFile) {
		if (!m_loadedTtfBytes.isEmpty()) {
			opts.ttfBytes = m_loadedTtfBytes;
		} else if (m_genTtfPathEdit) {
			opts.ttfPath = m_genTtfPathEdit->text().trimmed();
		}
	} else if (m_genFamilyCombo) {
		opts.familyName = m_genFamilyCombo->currentText();
	}
	if (m_genPointSizeSpin) { opts.pointSize = m_genPointSizeSpin->value(); }
	if (m_genBoldCheck) { opts.bold = m_genBoldCheck->isChecked(); }
	if (m_genItalicCheck) { opts.italic = m_genItalicCheck->isChecked(); }
	if (m_genAntialiasCheck) { opts.antialiased = m_genAntialiasCheck->isChecked(); }
	if (m_genCharsetCombo) {
		opts.charset = static_cast<FontAtlasCharset>(m_genCharsetCombo->currentData().toInt());
	}
	if (m_genCustomCharsEdit) { opts.customCharacters = m_genCustomCharsEdit->text(); }
	if (m_genPageSizeCombo) {
		const int sz = m_genPageSizeCombo->currentData().toInt();
		opts.pageWidth = sz > 0 ? sz : 256;
		opts.pageHeight = opts.pageWidth;
	}
	if (m_genPaddingSpin) { opts.padding = m_genPaddingSpin->value(); }
	if (m_genMultiPageCheck) { opts.allowMultiPage = m_genMultiPageCheck->isChecked(); }
	if (m_genChannelCombo) {
		opts.channelMode = static_cast<FontAtlasChannelMode>(m_genChannelCombo->currentData().toInt());
	}
	if (m_genFillColor) { opts.fillColor = m_genFillColor->color(); }
	if (m_genOutlineCheck) { opts.outlineEnabled = m_genOutlineCheck->isChecked(); }
	if (m_genOutlineWidthSpin) { opts.outlineWidth = m_genOutlineWidthSpin->value(); }
	if (m_genOutlineColor) { opts.outlineColor = m_genOutlineColor->color(); }
	if (m_genShadowCheck) { opts.shadowEnabled = m_genShadowCheck->isChecked(); }
	if (m_genShadowXSpin) { opts.shadowOffsetX = m_genShadowXSpin->value(); }
	if (m_genShadowYSpin) { opts.shadowOffsetY = m_genShadowYSpin->value(); }
	if (m_genShadowColor) { opts.shadowColor = m_genShadowColor->color(); }
	return opts;
}

bool FontEditorDialog::generateFromCurrentSettings(QString* error)
{
	const FontAtlasGenerateOptions opts = gatherGenerateOptions();
	QString err;
	FontAtlasDocument generated = generateFontAtlas(opts, &err);
	if (generated.pages.isEmpty() || !err.isEmpty()) {
		if (error) { *error = err.isEmpty() ? QCoreApplication::translate("SlopStudioFontEditor", "Unable to generate font atlas.") : err; }
		return false;
	}
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Generate %1 pt %2 atlas").arg(generated.pointSize).arg(generated.familyName),
		[generated = std::move(generated)](FontAtlasDocument& doc) mutable {
			doc = std::move(generated);
		});
	if (m_canvas) {
		m_canvas->setActivePage(0);
		m_canvas->zoomToFit();
	}
	setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Generated %1 pt atlas: %2 active glyphs across %3 page(s).")
		.arg(m_document.pointSize).arg(m_document.activeGlyphCount()).arg(m_document.pages.size()));
	return true;
}

bool FontEditorDialog::repackFromCurrentSettings(QString* error)
{
	const int sz = m_repackSizeCombo ? m_repackSizeCombo->currentData().toInt() : 256;
	const int pad = m_repackPadSpin ? m_repackPadSpin->value() : 2;
	const bool multi = m_repackMultiPageCheck ? m_repackMultiPageCheck->isChecked() : true;
	FontAtlasDocument copy = m_document;
	QString err;
	if (!repackFontAtlas(&copy, sz, sz, pad, multi, &err)) {
		if (error) { *error = err; }
		return false;
	}
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Repack atlas (%1×%1)").arg(sz), [copy = std::move(copy)](FontAtlasDocument& doc) mutable {
		doc = std::move(copy);
	});
	if (m_canvas) {
		m_canvas->setActivePage(0);
		m_canvas->zoomToFit();
	}
	return true;
}

bool FontEditorDialog::autoFitSelectedGlyph()
{
	if (m_selectedGlyph < 0 || m_selectedGlyph >= m_document.glyphs.size()) {
		return false;
	}
	FontAtlasDocument copy = m_document;
	if (!autoFitGlyphBounds(&copy, m_selectedGlyph)) {
		setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Selected glyph bounds are already tight to its pixels."));
		return false;
	}
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Auto-fit glyph bounds"), [copy = std::move(copy)](FontAtlasDocument& doc) mutable {
		doc = std::move(copy);
	});
	return true;
}

int FontEditorDialog::autoFitAllGlyphs()
{
	FontAtlasDocument copy = m_document;
	const int changed = autoFitAllGlyphBounds(&copy);
	if (changed <= 0) {
		setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "All glyph bounds are already tight."));
		return 0;
	}
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Auto-fit %1 glyph(s)").arg(changed), [copy = std::move(copy)](FontAtlasDocument& doc) mutable {
		doc = std::move(copy);
	});
	return changed;
}

void FontEditorDialog::applyGlobalTracking(int deltaXSkip)
{
	if (deltaXSkip == 0) {
		return;
	}
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Adjust tracking (%1%2 px)").arg(deltaXSkip > 0 ? QStringLiteral("+") : QString()).arg(deltaXSkip),
		[deltaXSkip](FontAtlasDocument& doc) { adjustGlobalTracking(&doc, deltaXSkip); });
}

void FontEditorDialog::selectGlyph(int glyphIndex, bool centerCanvas)
{
	if (glyphIndex < 0 || glyphIndex >= m_document.glyphs.size()) {
		return;
	}
	m_selectedGlyph = glyphIndex;
	const FontAtlasGlyph& g = m_document.glyphs.at(glyphIndex);
	if (g.pageIndex >= 0 && g.pageIndex < m_document.pages.size() && g.pageIndex != activePage()) {
		m_canvas->setActivePage(g.pageIndex);
		refreshPageSelector();
	}
	if (m_canvas) {
		m_canvas->setSelectedGlyph(glyphIndex);
		if (centerCanvas) {
			m_canvas->centerOnGlyph(glyphIndex);
		}
	}
	if (m_charGrid) {
		m_charGrid->setSelectedGlyph(glyphIndex);
	}
	refreshGlyphInspector();
	refreshLivePreview();
}

void FontEditorDialog::refreshContext()
{
	if (context) {
		m_context = context();
	}
	const bool canStage = stageBundle && m_context.canStage;
	if (m_stageAction) { m_stageAction->setEnabled(canStage); }
	if (m_stageBundleButton) { m_stageBundleButton->setEnabled(canStage); }
	if (m_stageDoom3SetButton) { m_stageDoom3SetButton->setEnabled(canStage); }
	if (m_editPageInTexButton) { m_editPageInTexButton->setEnabled(static_cast<bool>(editPageInTextureEditor)); }
}

void FontEditorDialog::setHighContrast(bool enabled)
{
	if (m_canvas) {
		m_canvas->setHighContrast(enabled);
	}
}

bool FontEditorDialog::requestClose(std::function<void()> afterDeferredSave)
{
	if (!m_dirty || confirmDiscardChanges()) {
		m_closeApproved = true;
		close();
		if (afterDeferredSave) {
			afterDeferredSave();
		}
		return true;
	}
	return false;
}

void FontEditorDialog::closeEvent(QCloseEvent* event)
{
	if (m_closeApproved || !m_dirty || confirmDiscardChanges()) {
		m_closeApproved = true;
		event->accept();
		return;
	}
	event->ignore();
}

void FontEditorDialog::reject()
{
	close();
}

// ---------------------------------------------------------------------------
// UI refresh helpers
// ---------------------------------------------------------------------------

void FontEditorDialog::refreshAll()
{
	m_updatingUi = true;
	if (m_formatCombo) {
		const int fmtIdx = m_formatCombo->findData(static_cast<int>(m_document.format));
		if (fmtIdx >= 0) { m_formatCombo->setCurrentIndex(fmtIdx); }
	}
	if (m_canvas) {
		m_canvas->setDocument(&m_document);
		m_canvas->setSelectedGlyph(m_selectedGlyph);
	}
	if (m_charGrid) {
		m_charGrid->setDocument(&m_document);
		m_charGrid->setSelectedGlyph(m_selectedGlyph);
	}
	m_updatingUi = false;

	refreshPageSelector();
	refreshGlyphInspector();
	refreshFontSettings();
	refreshPageList();
	refreshValidation();
	refreshLivePreview();
	updateUndoActions();
	refreshWindowTitle();
}

void FontEditorDialog::refreshPageSelector()
{
	if (!m_pageCombo) { return; }
	const QSignalBlocker b(m_pageCombo);
	m_pageCombo->clear();
	const int count = std::max(1, static_cast<int>(m_document.pages.size()));
	for (int p = 0; p < count; ++p) {
		QString dim;
		if (p < m_document.pages.size() && !m_document.pages.at(p).image.isNull()) {
			const QSize sz = m_document.pages.at(p).size();
			dim = QStringLiteral(" (%1×%2)").arg(sz.width()).arg(sz.height());
		}
		m_pageCombo->addItem(QCoreApplication::translate("SlopStudioFontEditor", "Page %1/%2%3").arg(p + 1).arg(count).arg(dim), p);
	}
	const int cur = std::clamp(activePage(), 0, count - 1);
	m_pageCombo->setCurrentIndex(cur);
}

void FontEditorDialog::refreshGlyphInspector()
{
	if (m_glyphPreview) {
		m_glyphPreview->setDocument(&m_document);
		m_glyphPreview->setSelectedGlyph(m_selectedGlyph);
	}
	const bool valid = m_selectedGlyph >= 0 && m_selectedGlyph < m_document.glyphs.size();
	m_updatingUi = true;
	if (valid) {
		const FontAtlasGlyph& g = m_document.glyphs.at(m_selectedGlyph);
		const QSize ps = (g.pageIndex >= 0 && g.pageIndex < m_document.pages.size() && !m_document.pages.at(g.pageIndex).image.isNull())
			? m_document.pages.at(g.pageIndex).size() : QSize(256, 256);
		const QRect pr = g.pixelRect(ps);
		m_glyphPageSpin->setValue(std::max(0, g.pageIndex));
		m_glyphXSpin->setValue(pr.left());
		m_glyphYSpin->setValue(pr.top());
		m_glyphWSpin->setValue(pr.width());
		m_glyphHSpin->setValue(pr.height());
		m_glyphUvLabel->setText(QStringLiteral("%1, %2 → %3, %4")
			.arg(g.s, 0, 'f', 3).arg(g.t, 0, 'f', 3).arg(g.s2, 0, 'f', 3).arg(g.t2, 0, 'f', 3));
		m_glyphXSkipSpin->setValue(g.xSkip);
		m_glyphTopSpin->setValue(g.top);
		m_glyphBottomSpin->setValue(g.bottom);
		m_glyphHorizOffsetSpin->setValue(g.horizOffset);
		m_glyphPitchSpin->setValue(g.pitch);
		m_glyphBaselineSpin->setValue(g.baseline);
		m_glyphShaderEdit->setText(g.shaderName);
		m_glyphShaderLenLabel->setText(QStringLiteral("%1 / 31").arg(g.shaderName.toLatin1().size()));
	}
	m_updatingUi = false;
}

void FontEditorDialog::refreshFontSettings()
{
	m_updatingUi = true;
	if (m_fontNameEdit) {
		m_fontNameEdit->setText(m_document.name);
		m_fontNameLenLabel->setText(QStringLiteral("%1 / 63").arg(m_document.name.toLatin1().size()));
	}
	if (m_fontPointSizeSpin) { m_fontPointSizeSpin->setValue(m_document.pointSize); }
	if (m_fontGlyphScaleSpin) { m_fontGlyphScaleSpin->setValue(static_cast<double>(m_document.glyphScale)); }
	if (m_fontLineHeightSpin) { m_fontLineHeightSpin->setValue(m_document.lineHeight); }
	if (m_fontAscenderSpin) { m_fontAscenderSpin->setValue(m_document.ascender); }
	if (m_fontDescenderSpin) { m_fontDescenderSpin->setValue(m_document.descender); }
	if (m_pageTemplateEdit) { m_pageTemplateEdit->setText(m_document.pagePathTemplate); }
	if (m_exportPathEdit) { m_exportPathEdit->setText(m_document.name); }
	if (m_atlasFormatCombo) {
		const int idx = m_atlasFormatCombo->findData(m_document.atlasImageFormat);
		if (idx >= 0) { m_atlasFormatCombo->setCurrentIndex(idx); }
	}
	m_updatingUi = false;
}

void FontEditorDialog::refreshPageList()
{
	if (!m_pagesList) { return; }
	m_updatingUi = true;
	m_pagesList->clear();
	for (int p = 0; p < m_document.pages.size(); ++p) {
		const FontAtlasPage& pg = m_document.pages.at(p);
		const QString dim = pg.image.isNull() ? QCoreApplication::translate("SlopStudioFontEditor", "missing") : QStringLiteral("%1×%2").arg(pg.image.width()).arg(pg.image.height());
		m_pagesList->addItem(QStringLiteral("[%1] %2 (%3)").arg(p).arg(pg.shaderName, dim));
	}
	const int cur = std::clamp(activePage(), 0, std::max(0, static_cast<int>(m_document.pages.size()) - 1));
	if (cur < m_pagesList->count()) {
		m_pagesList->setCurrentRow(cur);
	}
	if (m_pageShaderEdit && cur >= 0 && cur < m_document.pages.size()) {
		const QString sn = m_document.pages.at(cur).shaderName;
		m_pageShaderEdit->setText(sn);
		m_pageShaderLenLabel->setText(QStringLiteral("%1 / 31").arg(sn.toLatin1().size()));
	}
	m_updatingUi = false;
}

void FontEditorDialog::refreshValidation()
{
	m_issues = validateFontAtlas(m_document);
	const int errs = fontAtlasErrorCount(m_issues);
	const int warns = fontAtlasWarningCount(m_issues);

	QSet<int> badGlyphs;
	if (m_problemsList) {
		m_problemsList->clear();
	}
	for (const FontAtlasIssue& issue : m_issues) {
		if (issue.glyphIndex >= 0) {
			badGlyphs.insert(issue.glyphIndex);
		}
		if (m_problemsList) {
			const QString icon = issue.severity == FontAtlasIssueSeverity::Error ? QStringLiteral("close")
				: issue.severity == FontAtlasIssueSeverity::Warning ? QStringLiteral("warning") : QStringLiteral("info");
			const StudioIconTone tone = issue.severity == FontAtlasIssueSeverity::Error ? StudioIconTone::Danger
				: issue.severity == FontAtlasIssueSeverity::Warning ? StudioIconTone::Warning : StudioIconTone::Accent;
			auto* item = new QListWidgetItem(studioIcon(icon, tone), issue.message);
			item->setData(Qt::UserRole, issue.glyphIndex);
			item->setData(Qt::UserRole + 1, issue.pageIndex);
			m_problemsList->addItem(item);
		}
	}
	if (m_problemsList && m_issues.isEmpty()) {
		m_problemsList->addItem(new QListWidgetItem(studioIcon(QStringLiteral("check"), StudioIconTone::Success),
			QCoreApplication::translate("SlopStudioFontEditor", "No compatibility issues detected for %1.").arg(fontAtlasFormatDisplayName(m_document.format))));
	}

	if (m_canvas) { m_canvas->setProblemGlyphs(badGlyphs); }
	if (m_charGrid) { m_charGrid->setProblemGlyphs(badGlyphs); }
	if (m_problemsPage) {
		m_problemsPage->setBadge(m_issues.isEmpty() ? QString() : QString::number(m_issues.size()));
	}

	if (m_healthButton) {
		if (errs > 0) {
			m_healthButton->setIcon(studioIcon(QStringLiteral("warning"), StudioIconTone::Danger));
			m_healthButton->setText(QCoreApplication::translate("SlopStudioFontEditor", "%1 error(s)").arg(errs));
		} else if (warns > 0) {
			m_healthButton->setIcon(studioIcon(QStringLiteral("warning"), StudioIconTone::Warning));
			m_healthButton->setText(QCoreApplication::translate("SlopStudioFontEditor", "%1 warning(s)").arg(warns));
		} else {
			m_healthButton->setIcon(studioIcon(QStringLiteral("check"), StudioIconTone::Success));
			m_healthButton->setText(QCoreApplication::translate("SlopStudioFontEditor", "Ready"));
		}
	}
}

void FontEditorDialog::refreshLivePreview()
{
	if (!m_livePreviewLabel) { return; }
	FontAtlasRenderOptions opts;
	opts.scale = m_previewScaleCombo ? m_previewScaleCombo->currentData().toInt() : 2;
	opts.interpretColorCodes = m_colorCodesCheck ? m_colorCodesCheck->isChecked() : true;
	opts.drawGuides = m_guidesCheck ? m_guidesCheck->isChecked() : true;
	opts.padding = 10;
	if (m_selectedGlyph >= 0 && m_selectedGlyph < m_document.glyphs.size()) {
		opts.highlightGlyphCode = static_cast<int>(m_document.glyphs.at(m_selectedGlyph).code);
	}
	const int backdrop = m_previewBackdropCombo ? m_previewBackdropCombo->currentData().toInt() : 0;
	if (backdrop == 1) {
		opts.background = QColor(236, 238, 242);
		opts.defaultForeground = QColor(28, 32, 38);
	} else if (backdrop == 2) {
		opts.checkerboard = true;
		opts.defaultForeground = QColor(246, 248, 252);
	} else {
		opts.background = QColor(20, 22, 28);
		opts.defaultForeground = QColor(246, 248, 252);
	}

	const QString sample = m_sampleTextEdit ? m_sampleTextEdit->text() : QString();
	const QImage rendered = renderFontAtlasText(m_document, sample, opts);
	m_livePreviewLabel->setPixmap(QPixmap::fromImage(rendered));
}

void FontEditorDialog::refreshWindowTitle()
{
	const QString base = !m_sourceLabel.isEmpty()
		? QFileInfo(m_sourceLabel).fileName()
		: (!m_document.name.isEmpty() ? QFileInfo(m_document.name).fileName() : QCoreApplication::translate("SlopStudioFontEditor", "Untitled Font"));
	setWindowTitle(QCoreApplication::translate("SlopStudioFontEditor", "Font Atlas — %1[*]").arg(base));
	setWindowModified(m_dirty);
}

void FontEditorDialog::updateUndoActions()
{
	if (m_undoAction) { m_undoAction->setEnabled(canUndo()); }
	if (m_redoAction) { m_redoAction->setEnabled(canRedo()); }
}

void FontEditorDialog::setStatusMessage(const QString& text)
{
	if (m_statusLabel) {
		m_statusLabel->setText(text);
	}
}

void FontEditorDialog::applyGlyphRectControls()
{
	if (m_updatingUi || m_selectedGlyph < 0 || m_selectedGlyph >= m_document.glyphs.size()) {
		return;
	}
	const int idx = m_selectedGlyph;
	const int pageIdx = std::clamp(m_glyphPageSpin->value(), 0, std::max(0, static_cast<int>(m_document.pages.size()) - 1));
	const QRect nextRect(m_glyphXSpin->value(), m_glyphYSpin->value(), m_glyphWSpin->value(), m_glyphHSpin->value());
	const QSize ps = (pageIdx < m_document.pages.size() && !m_document.pages.at(pageIdx).image.isNull())
		? m_document.pages.at(pageIdx).size() : QSize(256, 256);
	const FontAtlasGlyph& cur = m_document.glyphs.at(idx);
	if (cur.pageIndex == pageIdx && cur.pixelRect(ps) == nextRect) {
		return;
	}
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Edit glyph atlas rect"), [idx, pageIdx, nextRect, ps](FontAtlasDocument& doc) {
		FontAtlasGlyph& g = doc.glyphs[idx];
		g.pageIndex = pageIdx;
		if (pageIdx < doc.pages.size()) {
			g.shaderName = doc.pages.at(pageIdx).shaderName;
		}
		g.setPixelRect(nextRect, ps);
	});
}

void FontEditorDialog::applyGlyphMetricControls()
{
	if (m_updatingUi || m_selectedGlyph < 0 || m_selectedGlyph >= m_document.glyphs.size()) {
		return;
	}
	const int idx = m_selectedGlyph;
	const int xSkip = m_glyphXSkipSpin->value();
	const int top = m_glyphTopSpin->value();
	const int bottom = m_glyphBottomSpin->value();
	const int horizOffset = m_glyphHorizOffsetSpin->value();
	const int pitch = m_glyphPitchSpin->value();
	const int baseline = m_glyphBaselineSpin->value();
	const QString shader = m_glyphShaderEdit->text().trimmed();
	const FontAtlasGlyph& cur = m_document.glyphs.at(idx);
	if (cur.xSkip == xSkip && cur.top == top && cur.bottom == bottom
		&& cur.horizOffset == horizOffset && cur.pitch == pitch
		&& cur.baseline == baseline && cur.shaderName == shader) {
		return;
	}
	commitMutation(QCoreApplication::translate("SlopStudioFontEditor", "Edit glyph metrics"), [=](FontAtlasDocument& doc) {
		FontAtlasGlyph& g = doc.glyphs[idx];
		g.xSkip = xSkip;
		g.top = top;
		g.bottom = bottom;
		g.horizOffset = horizOffset;
		g.pitch = pitch;
		g.baseline = baseline;
		g.shaderName = shader;
	});
}

void FontEditorDialog::openFileDialog()
{
	if (m_dirty && !confirmDiscardChanges()) {
		return;
	}
	const QString path = QFileDialog::getOpenFileName(this, QCoreApplication::translate("SlopStudioFontEditor", "Open Font Atlas or TrueType Font"),
		m_context.projectDirectory,
		QCoreApplication::translate("SlopStudioFontEditor", "Font Atlases & Fonts (*.slopfont *.dat *.fontdat *.fnt *.ttf *.otf *.tga *.png *.pcx *.lmp);;All files (*)"));
	if (!path.isEmpty()) {
		openFromPath(path);
	}
}

void FontEditorDialog::saveProjectDialog(bool saveAs)
{
	QString dest = (!saveAs && !m_projectPath.isEmpty()) ? m_projectPath : QString();
	if (dest.isEmpty()) {
		const QString suggested = QDir(m_context.projectDirectory.isEmpty() ? QDir::homePath() : m_context.projectDirectory)
			.filePath(QStringLiteral("%1_%2.slopfont").arg(m_document.familyName).arg(m_document.pointSize));
		dest = QFileDialog::getSaveFileName(this, QCoreApplication::translate("SlopStudioFontEditor", "Save Font Atlas Project"),
			suggested, QCoreApplication::translate("SlopStudioFontEditor", "SlopStudio Font Project (*.slopfont);;All files (*)"));
	}
	if (dest.isEmpty()) {
		return;
	}
	if (!dest.endsWith(QStringLiteral(".slopfont"), Qt::CaseInsensitive)) {
		dest += QStringLiteral(".slopfont");
	}
	QString err;
	if (!saveProjectToPath(dest, true, &err)) {
		setStatusMessage(err);
	}
}

void FontEditorDialog::exportBundleDialog()
{
	const QString dir = QFileDialog::getExistingDirectory(this, QCoreApplication::translate("SlopStudioFontEditor", "Export Font Atlas Bundle to Folder"),
		m_context.projectDirectory);
	if (dir.isEmpty()) {
		return;
	}
	QString err;
	if (!exportBundleToDirectory(dir, true, &err)) {
		setStatusMessage(err);
	}
}

void FontEditorDialog::exportDoom3SetDialog()
{
	const QString dir = QFileDialog::getExistingDirectory(this, QCoreApplication::translate("SlopStudioFontEditor", "Export Doom 3 Font Set (12 / 24 / 48 pt) to Folder"),
		m_context.projectDirectory);
	if (dir.isEmpty()) {
		return;
	}
	QString err;
	if (!exportDoom3SetToDirectory(dir, true, &err)) {
		setStatusMessage(err);
	}
}

void FontEditorDialog::importPageImageDialog()
{
	const int p = activePage();
	if (p < 0 || p >= m_document.pages.size()) {
		return;
	}
	const QString path = QFileDialog::getOpenFileName(this, QCoreApplication::translate("SlopStudioFontEditor", "Import Atlas Page Image"),
		m_context.projectDirectory, QCoreApplication::translate("SlopStudioFontEditor", "Images (*.tga *.png *.dds *.qoi *.pcx *.lmp *.bmp);;All files (*)"));
	if (path.isEmpty()) {
		return;
	}
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Unable to read %1: %2").arg(path, f.errorString()));
		return;
	}
	const QByteArray bytes = f.readAll();
	const IdTechImageDecodeResult dec = decodeIdTechImage(path, bytes, m_context.palette.palette);
	const QImage img = dec.decoded ? dec.image : QImage::fromData(bytes);
	if (img.isNull()) {
		setStatusMessage(QCoreApplication::translate("SlopStudioFontEditor", "Unable to decode image %1.").arg(path));
		return;
	}
	replacePageImage(p, img);
}

bool FontEditorDialog::confirmDiscardChanges()
{
	QMessageBox box(this);
	box.setIcon(QMessageBox::Question);
	box.setWindowTitle(QCoreApplication::translate("SlopStudioFontEditor", "Unsaved Font Atlas Changes"));
	box.setText(QCoreApplication::translate("SlopStudioFontEditor", "The open font atlas has unsaved edits. Save the .slopfont project before closing?"));
	auto* saveBtn = box.addButton(QCoreApplication::translate("SlopStudioFontEditor", "Save Project…"), QMessageBox::AcceptRole);
	auto* discardBtn = box.addButton(QCoreApplication::translate("SlopStudioFontEditor", "Discard"), QMessageBox::DestructiveRole);
	box.addButton(QMessageBox::Cancel);
	box.exec();
	if (box.clickedButton() == saveBtn) {
		saveProjectDialog(false);
		return !m_dirty;
	}
	return box.clickedButton() == discardBtn;
}

} // namespace slopstudio
