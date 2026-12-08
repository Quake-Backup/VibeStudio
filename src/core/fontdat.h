#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

struct FontDatGlyph {
	int code = 0;
	int width = 0;
	int height = 0;
	int horizAdvance = 0;
	int horizOffset = 0;
	int baseline = 0;
	float s = 0.0f;
	float t = 0.0f;
	float s2 = 0.0f;
	float t2 = 0.0f;
	QString shaderName;

	[[nodiscard]] bool hasPixels() const { return width > 0 && height > 0; }
};

struct FontDatDocument {
	QVector<FontDatGlyph> glyphs;
	QString formatVariant = QStringLiteral("openjk-fontdat");
	QString fontName;
	float glyphScale = 1.0f;
	int pointSize = 0;
	int height = 0;
	int ascender = 0;
	int descender = 0;
	int koreanHack = 0;
	int trailingBytes = 0;

	[[nodiscard]] int activeGlyphCount() const;
	[[nodiscard]] int maxGlyphWidth() const;
	[[nodiscard]] int maxGlyphHeight() const;
	[[nodiscard]] int maxAdvance() const;
};

struct FontDatParseResult {
	bool parsed = false;
	FontDatDocument document;
	QString error;
};

struct SfntFontInfo {
	bool parsed = false;
	QString formatId;
	QString formatName;
	QString family;
	QString subfamily;
	QString fullName;
	QString versionString;
	int numTables = 0;
	int numGlyphs = 0;
	int unitsPerEm = 0;
	int ascender = 0;
	int descender = 0;
	int lineGap = 0;
	QStringList tableTags;
	QStringList detailLines;
	QString error;
};

[[nodiscard]] bool isFontDatPath(const QString& virtualPath);
[[nodiscard]] bool looksLikeQ3FontInfoBytes(const QString& virtualPath, const QByteArray& bytes);
[[nodiscard]] QStringList fontDatAtlasCandidates(const QString& fontDatPath, const FontDatDocument* document = nullptr);
[[nodiscard]] FontDatParseResult parseFontDatBytes(const QByteArray& bytes);
[[nodiscard]] QByteArray encodeFontDatBytes(const FontDatDocument& document, QString* error = nullptr);
[[nodiscard]] QByteArray encodeQ3FontInfoBytes(const FontDatDocument& document, const QString& shaderName = {}, QString* error = nullptr);
[[nodiscard]] QImage renderFontDatPreview(const FontDatDocument& document, const QImage& atlas = {}, int glyphScale = 2);
[[nodiscard]] QStringList fontDatSummaryLines(const FontDatDocument& document, const QString& atlasName = {}, const QSize& atlasSize = {});

[[nodiscard]] bool looksLikeSfntFont(const QByteArray& bytes);
[[nodiscard]] SfntFontInfo inspectSfntFontBytes(const QByteArray& bytes);
[[nodiscard]] QImage renderSfntSpecimen(const QByteArray& bytes, const SfntFontInfo& info);

} // namespace slopstudio
