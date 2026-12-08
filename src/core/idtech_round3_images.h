#pragma once

#include "core/idtech_image.h"
#include "core/texture_paint.h"

#include <QByteArray>
#include <QImage>
#include <QRgb>
#include <QString>
#include <QVector>

namespace slopstudio {

// Detection helpers (bounded magic/header checks).
[[nodiscard]] bool looksLikeKtx1(const QByteArray& bytes);
[[nodiscard]] bool looksLikeRadianceHdr(const QByteArray& bytes);
[[nodiscard]] bool looksLikeNetpbm(const QByteArray& bytes);
[[nodiscard]] bool looksLikeHeretic2Book(const QByteArray& bytes);
[[nodiscard]] bool looksLikeDoom64Sprite(const QString& virtualPath, const QByteArray& bytes);
[[nodiscard]] bool looksLikeExternalPalette(const QString& virtualPath, const QByteArray& bytes);

// External palette parsing and serialization (JASC-PAL, Microsoft RIFF PAL,
// GIMP .gpl, Adobe .act, raw 768-byte RGB .pal).
[[nodiscard]] bool parseExternalPaletteBytes(const QString& virtualPath, const QByteArray& bytes,
	QVector<QRgb>* colorsOut, QString* formatNameOut = nullptr, QString* error = nullptr);
[[nodiscard]] QByteArray encodeJascPalette(const QVector<QRgb>& colors);
[[nodiscard]] QByteArray encodeGimpPalette(const QVector<QRgb>& colors, const QString& name = QStringLiteral("SlopStudio Palette"));
[[nodiscard]] QByteArray encodeActPalette(const QVector<QRgb>& colors);
[[nodiscard]] QByteArray encodeRiffPalette(const QVector<QRgb>& colors);
[[nodiscard]] QByteArray encodeRaw768Palette(const QVector<QRgb>& colors);

// Image decoders returning standard IdTechImageDecodeResult.
[[nodiscard]] IdTechImageDecodeResult decodeKtx1(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeRadianceHdr(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeNetpbm(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeHeretic2Book(const QString& virtualPath, const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeDoom64Sprite(const QByteArray& bytes, const IdTechPalette& palette, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeExternalPaletteImage(const QString& virtualPath, const QByteArray& bytes, const IdTechImageDecodeContext& context);

// Encoders for Khronos KTX1 (.ktx), Daikatana WAL v3 (.wal, 892-byte header
// with embedded 256-colour palette), and Call of Duty IWI v6 (.iwi).
[[nodiscard]] QByteArray encodeKtx1Image(const QVector<QImage>& mips, bool useDxt5 = true, const TextureProgress& progress = {});
[[nodiscard]] QByteArray encodeDaikatanaWalV3(const QVector<QImage>& indexedMips, const QVector<QRgb>& palette,
	const QString& name, const QString& animNext = {}, quint32 flags = 0, quint32 contents = 0, qint32 value = 0);
[[nodiscard]] QByteArray encodeCodIwiV6(const QVector<QImage>& mips, bool useDxt5 = true, const TextureProgress& progress = {});

} // namespace slopstudio
