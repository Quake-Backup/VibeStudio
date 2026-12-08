#pragma once

// Font atlas document model, codecs, generator, bin-packer, validator, and
// renderer for idTech bitmap font atlases:
// - Quake III Arena / Team Arena / ioquake3 / RtCW / Wolf:ET `fontInfo_t`
//   (`.dat`, 20,548 bytes: 256 x 80-byte `glyphInfo_t` + `glyphScale` + `name[64]`)
//   Layout derived from id Software / ioquake3 `code/qcommon/q_shared.h` and
//   `code/renderer/tr_font.c` (GPL-2.0-or-later layout facts).
// - Doom 3 / Quake 4 / Prey / The Dark Mod (idTech 4) `fontInfo_t`
//   (`.dat`, 20,548 bytes) plus 3-size (12 / 24 / 48 pt) font-set generation.
//   Layout derived from id Software Doom 3 `neo/renderer/RenderSystem.h` and
//   `neo/renderer/tr_font.cpp` (GPL-3.0 layout facts).
// - OpenJK / Jedi Outcast / Jedi Academy `.fontdat` (7,178 bytes) via
//   `core/fontdat.h`.
// - Classic idTech 1/2/3 fixed 16x16 character grid sheets (`conchars.lmp`,
//   `conchars.pcx`, `bigchars.tga`, HD PNG/TGA/DDS sheets).
// - AngelCode BMFont text descriptor (`.fnt`) for cross-engine exchange
//   (including Doom 3 BFG / FTEQW / DarkPlaces tooling).
// - Native SlopStudio `.slopfont` lossless authoring project (JSON + embedded
//   lossless PNG atlas pages).

#include "core/idtech_image.h"

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

class PackageArchiveReader;

enum class FontAtlasFormat {
	Quake3Dat,
	Doom3Dat,
	OpenJkFontDat,
	FixedGrid16x16,
	BmFontText,
};

enum class FontAtlasChannelMode {
	WhiteOnTransparent,   // White RGB (255,255,255) + coverage alpha (Q3A / Doom 3 tintable)
	ColoredOnTransparent, // Custom fill RGBA on transparent background
	WhiteOnBlack,         // Opaque luminance on black (additive / legacy shaders)
};

enum class FontAtlasCharset {
	AsciiPrintable, // 32..126 (95 glyphs)
	Latin1,         // 32..126 + 160..255 (191 glyphs)
	UpperAndDigits, // Space + 0-9 + A-Z + basic punctuation
	Custom,         // User-supplied characters
};

enum class FontAtlasIssueSeverity {
	Error,
	Warning,
	Info,
};

struct FontAtlasIssue {
	FontAtlasIssueSeverity severity = FontAtlasIssueSeverity::Warning;
	QString code;
	QString message;
	int glyphIndex = -1; // Index into FontAtlasDocument::glyphs, or -1 for document/page level.
	int pageIndex = -1;
};

struct FontAtlasPage {
	QString shaderName; // e.g. "fonts/fontImage_0_24.tga"
	QImage image;       // RGBA8888 atlas texture (may be null if unresolved/missing)

	[[nodiscard]] QSize size() const { return image.isNull() ? QSize() : image.size(); }
};

struct FontAtlasGlyph {
	quint32 code = 0;   // Character code point (0..255 for idTech; full Unicode for BMFont/project)
	int pageIndex = 0;
	QString shaderName; // Per-glyph Q3A/D3 shader path (max 31 bytes + NUL on disk)

	int width = 0;       // Glyph bitmap width in pixels (Q3A/D3 imageWidth)
	int height = 0;      // Glyph bitmap height in pixels (Q3A/D3 height / imageHeight)
	int pitch = 0;       // Copy pitch in pixels (usually equals width)
	int xSkip = 0;       // Horizontal cursor advance (OpenJK horizAdvance, BMFont xadvance)
	int horizOffset = 0; // Left side bearing (OpenJK horizOffset, BMFont xoffset)
	int top = 0;         // Distance from baseline up to top of glyph (Q3A/D3 top)
	int bottom = 0;      // Bottom metric (Q3A/D3 bottom, usually top - height)
	int baseline = 0;    // OpenJK baseline metric

	float s = 0.0f;  // Left U [0..1]
	float t = 0.0f;  // Top V [0..1]
	float s2 = 0.0f; // Right U [0..1]
	float t2 = 0.0f; // Bottom V [0..1]

	[[nodiscard]] bool hasPixels() const { return width > 0 && height > 0; }
	[[nodiscard]] bool isActive() const { return hasPixels() || xSkip > 0; }
	[[nodiscard]] QRect pixelRect(const QSize& pageSize) const;
	void setPixelRect(const QRect& rect, const QSize& pageSize);
};

struct FontAtlasKerning {
	quint32 first = 0;
	quint32 second = 0;
	int amount = 0;
};

struct FontAtlasGenerateOptions {
	FontAtlasFormat format = FontAtlasFormat::Quake3Dat;
	QString familyName;       // System font family name (when ttfBytes/ttfPath empty)
	QString ttfPath;          // Optional path to a .ttf / .otf file on disk
	QByteArray ttfBytes;      // Optional in-memory .ttf / .otf payload (e.g. from a package)
	QString fontName;         // Internal/output name (e.g. "fonts/fontImage_24.dat")
	QString shaderPrefix;     // Path template/prefix (e.g. "fonts/fontImage_%p_%s.tga")
	QString atlasImageFormat = QStringLiteral("tga"); // tga, png, dds, pcx, lmp, qoi

	int pointSize = 24;
	bool bold = false;
	bool italic = false;
	bool antialiased = true;

	FontAtlasCharset charset = FontAtlasCharset::AsciiPrintable;
	QString customCharacters;

	int pageWidth = 256;
	int pageHeight = 256;
	int padding = 2;
	bool allowMultiPage = true;

	FontAtlasChannelMode channelMode = FontAtlasChannelMode::WhiteOnTransparent;
	QColor fillColor = QColor(255, 255, 255, 255);

	bool outlineEnabled = false;
	int outlineWidth = 1;
	QColor outlineColor = QColor(0, 0, 0, 255);

	bool shadowEnabled = false;
	int shadowOffsetX = 1;
	int shadowOffsetY = 1;
	QColor shadowColor = QColor(0, 0, 0, 180);
};

struct FontAtlasDocument {
	FontAtlasFormat format = FontAtlasFormat::Quake3Dat;
	QString name = QStringLiteral("fonts/fontImage_24.dat");
	QString familyName = QStringLiteral("default");
	int pointSize = 24;
	float glyphScale = 2.0f; // Q3A / Doom 3 scale factor (typically 48.0f / pointSize)
	int lineHeight = 28;
	int ascender = 22;
	int descender = -6;
	int koreanHack = 0;

	QString atlasImageFormat = QStringLiteral("tga");
	QString pagePathTemplate = QStringLiteral("fonts/fontImage_%p_%s.tga");

	QVector<FontAtlasPage> pages;
	QVector<FontAtlasGlyph> glyphs;
	QVector<FontAtlasKerning> kernings;
	FontAtlasGenerateOptions lastGenerateOptions;

	[[nodiscard]] int activeGlyphCount() const;
	[[nodiscard]] int visibleGlyphCount() const;
	[[nodiscard]] int glyphIndexForCode(quint32 code) const;
	[[nodiscard]] int maxGlyphWidth() const;
	[[nodiscard]] int maxGlyphHeight() const;
	[[nodiscard]] int maxAdvance() const;
	[[nodiscard]] int kerningAmount(quint32 first, quint32 second) const;
	void ensureAscii256Table();
	void syncPageShaderNames();
};

struct FontAtlasLoadResult {
	bool loaded = false;
	FontAtlasDocument document;
	QString sourceFormatId;
	QStringList warnings;
	QString error;
};

struct FontAtlasOutputFile {
	QString virtualPath; // Relative/package path (e.g. "fonts/fontImage_24.dat" or "fonts/fontImage_0_24.tga")
	QByteArray bytes;
	QString role; // "metrics", "atlas-page", "project"
};

struct FontAtlasExportBundle {
	bool succeeded = false;
	QVector<FontAtlasOutputFile> files;
	QStringList warnings;
	QString error;
};

struct FontAtlasRenderOptions {
	int scale = 2;
	bool interpretColorCodes = true; // Q3A / Doom 3 ^0-^9 colour escapes
	bool drawGuides = false;         // Baseline, ascender/descender, and per-glyph advance boxes
	int highlightGlyphCode = -1;     // Optional code point to outline in Slop Orange
	QColor background = QColor(24, 26, 30);
	QColor defaultForeground = QColor(244, 246, 250);
	bool checkerboard = false;
	int maxWidth = 0; // 0 = auto-fit to text width
	int padding = 14;
};

// Format identifiers and metadata helpers.
[[nodiscard]] QString fontAtlasFormatId(FontAtlasFormat format);
[[nodiscard]] QString fontAtlasFormatDisplayName(FontAtlasFormat format);
[[nodiscard]] bool fontAtlasFormatFromId(const QString& id, FontAtlasFormat* out);
[[nodiscard]] QString defaultPageTemplateForFormat(FontAtlasFormat format, const QString& familyName, const QString& atlasExt);
[[nodiscard]] QString defaultMetricsPathForFormat(FontAtlasFormat format, const QString& familyName, int pointSize);
[[nodiscard]] QString formatPageShaderName(const QString& tmpl, int pageIndex, int pointSize, const QString& familyName, const QString& atlasExt);

// Content & path sniffing (strictly avoids colliding with QuakeC progs.dat).
[[nodiscard]] bool isSlopFontPath(const QString& path);
[[nodiscard]] bool isBmFontPath(const QString& path);
[[nodiscard]] bool pathHintsFontAtlasDat(const QString& path);
[[nodiscard]] bool looksLikeQ3FontDat(const QByteArray& bytes);
[[nodiscard]] bool looksLikeBmFontText(const QByteArray& bytes);
[[nodiscard]] bool looksLikeSlopFontProject(const QByteArray& bytes);
[[nodiscard]] bool looksLikeFontAtlasPayload(const QString& virtualPath, const QByteArray& bytes);

// Companion atlas path discovery for archive & disk loading.
[[nodiscard]] QStringList fontAtlasPageCandidates(const QString& fontPath, const QString& shaderName, int pageIndex, int pointSize);

// Individual format codecs.
[[nodiscard]] FontAtlasLoadResult parseQ3FontDatBytes(const QByteArray& bytes, const QString& virtualPath = {});
[[nodiscard]] QByteArray encodeQ3FontDatBytes(const FontAtlasDocument& document, QString* error = nullptr);

[[nodiscard]] FontAtlasLoadResult parseOpenJkFontDatAsAtlas(const QByteArray& bytes, const QString& virtualPath = {});
[[nodiscard]] QByteArray encodeAtlasAsOpenJkFontDat(const FontAtlasDocument& document, QString* error = nullptr);

[[nodiscard]] FontAtlasLoadResult parseBmFontTextBytes(const QByteArray& bytes, const QString& virtualPath = {});
[[nodiscard]] QByteArray encodeBmFontTextBytes(const FontAtlasDocument& document, QString* error = nullptr);

[[nodiscard]] FontAtlasLoadResult parseSlopFontProjectBytes(const QByteArray& bytes);
[[nodiscard]] QByteArray encodeSlopFontProjectBytes(const FontAtlasDocument& document, QString* error = nullptr);

[[nodiscard]] FontAtlasDocument importFixedGrid16x16Atlas(const QImage& image, const QString& virtualPath = {}, bool autoFitBounds = false);

// Unified loader (auto-detects Q3A/D3 .dat, OpenJK .fontdat, BMFont .fnt, .slopfont, or 16x16 image).
[[nodiscard]] FontAtlasLoadResult loadFontAtlasBytes(const QString& virtualPath, const QByteArray& bytes,
	const PackageArchiveReader* archive = nullptr, const IdTechPalette& palette = {});
[[nodiscard]] FontAtlasLoadResult loadFontAtlasFromDisk(const QString& filePath, const IdTechPalette& palette = {});

// Atlas generation, repacking, and metric editing operations.
[[nodiscard]] FontAtlasDocument generateFontAtlas(const FontAtlasGenerateOptions& options, QString* error = nullptr);
[[nodiscard]] bool repackFontAtlas(FontAtlasDocument* document, int pageWidth, int pageHeight, int padding, bool allowMultiPage, QString* error = nullptr);
[[nodiscard]] bool autoFitGlyphBounds(FontAtlasDocument* document, int glyphIndex, int alphaThreshold = 8);
[[nodiscard]] int autoFitAllGlyphBounds(FontAtlasDocument* document, int alphaThreshold = 8);
void adjustGlobalTracking(FontAtlasDocument* document, int deltaXSkip);
void scaleFontMetrics(FontAtlasDocument* document, double factor);

// Validation diagnostics.
[[nodiscard]] QVector<FontAtlasIssue> validateFontAtlas(const FontAtlasDocument& document);
[[nodiscard]] int fontAtlasErrorCount(const QVector<FontAtlasIssue>& issues);
[[nodiscard]] int fontAtlasWarningCount(const QVector<FontAtlasIssue>& issues);

// Preview & live text rendering.
[[nodiscard]] QImage renderFontAtlasText(const FontAtlasDocument& document, const QString& text, const FontAtlasRenderOptions& options = {});
[[nodiscard]] QImage renderFontAtlasSpecimen(const FontAtlasDocument& document, int glyphScale = 2);
[[nodiscard]] QStringList fontAtlasSummaryLines(const FontAtlasDocument& document);
[[nodiscard]] QJsonObject fontAtlasSummaryJson(const FontAtlasDocument& document);

// Exporting & Doom 3 3-size set generation.
[[nodiscard]] FontAtlasExportBundle exportFontAtlasBundle(const FontAtlasDocument& document, const QString& metricsVirtualPath = {},
	const IdTechPaletteResolution& palette = {});
[[nodiscard]] FontAtlasExportBundle generateDoom3FontSetBundle(const FontAtlasGenerateOptions& baseOptions,
	const QString& familyFolder = {}, const IdTechPaletteResolution& palette = {});
[[nodiscard]] bool writeFontAtlasBundleToDirectory(const FontAtlasExportBundle& bundle, const QString& outputDirectory,
	bool overwrite, bool dryRun, QStringList* writtenPaths = nullptr, QString* error = nullptr);

} // namespace slopstudio
