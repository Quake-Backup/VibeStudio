#pragma once

#include "core/idtech_image.h"
#include "core/texture_paint.h"

#include <QByteArray>
#include <QImage>
#include <QPoint>
#include <QString>
#include <QVector>

namespace slopstudio {

// Detection helpers (magic/header verified, strictly bounded).
[[nodiscard]] bool looksLikeDoom3Bimage(const QByteArray& bytes);
[[nodiscard]] bool looksLikeCodIwi(const QByteArray& bytes);
[[nodiscard]] bool looksLikeDaikatanaWal(const QByteArray& bytes);
[[nodiscard]] bool looksLikeQuakeSprite32(const QByteArray& bytes);
[[nodiscard]] bool looksLikeHexenStartup(const QString& virtualPath, const QByteArray& bytes);
[[nodiscard]] bool looksLikeZDoomFont(const QByteArray& bytes);
[[nodiscard]] bool looksLikeSpecialIdTechLumpImage(const QString& virtualPath, const QByteArray& bytes);

// Decoders returning standard IdTechImageDecodeResult.
[[nodiscard]] IdTechImageDecodeResult decodeDoom3Bimage(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeCodIwi(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeDaikatanaWal(const QByteArray& bytes, const IdTechPalette& palette, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeQuakeSprite32(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeHexenStartup(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeZDoomFont(const QByteArray& bytes, const IdTechImageDecodeContext& context);
[[nodiscard]] IdTechImageDecodeResult decodeSpecialIdTechLumpImage(const QString& virtualPath, const QByteArray& bytes, const IdTechPalette& palette, const IdTechImageDecodeContext& context);

// Encoders for Doom 3 BFG .bimage (big-endian v10, DXT5 or RGBA8 mip chain)
// and DarkPlaces/FTEQW IDSP v32 RGBA8 sprites (.spr32).
[[nodiscard]] QByteArray encodeDoom3Bimage(const QVector<QImage>& mips, bool useDxt5 = true, const TextureProgress& progress = {});
[[nodiscard]] QByteArray encodeQuakeSprite32(const QVector<QImage>& frames, const QVector<QPoint>& origins, int type = 2, int syncType = 0);

} // namespace slopstudio
