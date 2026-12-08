#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QString>

namespace slopstudio {

// Ion Storm Daikatana PAK byte-stream RLE/LZSS codec (public Daikatana 1.3
// archive specification: <64 literal, <128 zeros, <192 repeat byte,
// <254 back-reference, 255 end-of-stream).
[[nodiscard]] bool decompressDaikatanaPak(QByteArrayView compressed, qint64 expectedSize, QByteArray* out, QString* error = nullptr);
[[nodiscard]] QByteArray compressDaikatanaPak(QByteArrayView raw);

// Console Doom (Jaguar/PSX/3DO/GBA) WAD LZSS lump decompression for lumps
// whose first directory name byte sets the 0x80 compression bit.
[[nodiscard]] bool decompressConsoleDoomLzss(QByteArrayView compressed, QByteArray* out, QString* error = nullptr, qint64 maxOutputBytes = 64 * 1024 * 1024);
[[nodiscard]] QByteArray compressConsoleDoomLzss(QByteArrayView raw);

// Standard RFC 1950 Adler-32 checksum (used when wrapping raw DEFLATE in zlib
// streams for Anachronox ADAT archives).
[[nodiscard]] quint32 adler32Bytes(QByteArrayView data);

} // namespace slopstudio
