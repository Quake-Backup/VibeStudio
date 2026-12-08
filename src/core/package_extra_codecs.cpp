#include "core/package_extra_codecs.h"

#include <QCoreApplication>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr qint64 kMaximumDecompressedPakBytes = 128LL * 1024LL * 1024LL;

bool failCodec(QString* error, const QString& message)
{
	if (error) {
		*error = message;
	}
	return false;
}

} // namespace

bool decompressDaikatanaPak(QByteArrayView compressed, qint64 expectedSize, QByteArray* out, QString* error)
{
	if (error) {
		error->clear();
	}
	if (out) {
		out->clear();
	}
	if (expectedSize < 0 || expectedSize > kMaximumDecompressedPakBytes) {
		return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Daikatana PAK entry exceeds the 128 MiB decompression limit."));
	}

	QByteArray decoded;
	if (expectedSize > 0) {
		decoded.reserve(static_cast<qsizetype>(std::min<qint64>(expectedSize, 4 * 1024 * 1024)));
	}

	qsizetype pos = 0;
	const qsizetype size = compressed.size();
	while (pos < size) {
		const quint8 code = static_cast<quint8>(compressed[pos++]);
		if (code == 255) {
			break;
		}
		if (code < 64) {
			const qsizetype count = static_cast<qsizetype>(code) + 1;
			if (pos + count > size || decoded.size() + count > expectedSize) {
				return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Daikatana PAK literal run exceeds stream or entry bounds."));
			}
			decoded.append(compressed.data() + pos, count);
			pos += count;
		} else if (code < 128) {
			const qsizetype count = static_cast<qsizetype>(code) - 62;
			if (decoded.size() + count > expectedSize) {
				return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Daikatana PAK zero run exceeds entry bounds."));
			}
			decoded.append(count, '\0');
		} else if (code < 192) {
			const qsizetype count = static_cast<qsizetype>(code) - 126;
			if (pos >= size || decoded.size() + count > expectedSize) {
				return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Daikatana PAK repeat run exceeds stream or entry bounds."));
			}
			const char fill = compressed[pos++];
			decoded.append(count, fill);
		} else if (code < 254) {
			const qsizetype count = static_cast<qsizetype>(code) - 190;
			if (pos >= size || decoded.size() + count > expectedSize) {
				return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Daikatana PAK back-reference exceeds stream or entry bounds."));
			}
			const qsizetype distance = static_cast<qsizetype>(static_cast<quint8>(compressed[pos++])) + 2;
			if (distance > decoded.size()) {
				return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Daikatana PAK back-reference reaches before the start of output."));
			}
			for (qsizetype i = 0; i < count; ++i) {
				decoded.append(decoded[decoded.size() - distance]);
			}
		} else {
			return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Encountered reserved opcode 254 in Daikatana PAK stream."));
		}
	}

	if (decoded.size() != expectedSize) {
		return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Daikatana PAK decompressed size (%1) does not match directory record (%2).")
			.arg(decoded.size()).arg(expectedSize));
	}
	if (out) {
		*out = std::move(decoded);
	}
	return true;
}

QByteArray compressDaikatanaPak(QByteArrayView raw)
{
	QByteArray out;
	out.reserve(raw.size() + 16);
	qsizetype pos = 0;
	const qsizetype size = raw.size();
	while (pos < size) {
		// Check zero run (>= 2 zeros)
		if (raw[pos] == '\0') {
			qsizetype run = 1;
			while (pos + run < size && raw[pos + run] == '\0' && run < 65) {
				++run;
			}
			if (run >= 2) {
				out.append(static_cast<char>(run + 62));
				pos += run;
				continue;
			}
		}
		// Check repeated non-zero byte (>= 3 identical bytes)
		{
			qsizetype run = 1;
			while (pos + run < size && raw[pos + run] == raw[pos] && run < 65) {
				++run;
			}
			if (run >= 3) {
				out.append(static_cast<char>(run + 126));
				out.append(raw[pos]);
				pos += run;
				continue;
			}
		}
		// Check back-reference match (distance 2..257, length 3..63)
		qsizetype bestLen = 0;
		qsizetype bestDist = 0;
		const qsizetype maxDist = std::min<qsizetype>(pos, 257);
		for (qsizetype dist = 2; dist <= maxDist; ++dist) {
			qsizetype len = 0;
			const qsizetype limit = std::min<qsizetype>(63, size - pos);
			while (len < limit && raw[pos - dist + len] == raw[pos + len]) {
				++len;
			}
			if (len > bestLen) {
				bestLen = len;
				bestDist = dist;
			}
		}
		if (bestLen >= 3) {
			out.append(static_cast<char>(bestLen + 190));
			out.append(static_cast<char>(bestDist - 2));
			pos += bestLen;
			continue;
		}
		// Literal chunk up to 64 bytes (stop early before an obvious zero/repeat run)
		const qsizetype litStart = pos;
		++pos;
		while (pos < size && (pos - litStart) < 64) {
			if (pos + 2 < size && raw[pos] == raw[pos + 1] && raw[pos] == raw[pos + 2]) {
				break;
			}
			++pos;
		}
		const qsizetype litLen = pos - litStart;
		out.append(static_cast<char>(litLen - 1));
		out.append(raw.data() + litStart, litLen);
	}
	out.append(static_cast<char>(255));
	return out;
}

bool decompressConsoleDoomLzss(QByteArrayView compressed, QByteArray* out, QString* error, qint64 maxOutputBytes)
{
	if (error) {
		error->clear();
	}
	if (out) {
		out->clear();
	}
	if (maxOutputBytes < 0 || maxOutputBytes > kMaximumDecompressedPakBytes) {
		maxOutputBytes = kMaximumDecompressedPakBytes;
	}

	QByteArray decoded;
	decoded.reserve(static_cast<qsizetype>(std::min<qint64>(std::max<qint64>(compressed.size() * 2, 256), 1024 * 1024)));

	qsizetype pos = 0;
	const qsizetype size = compressed.size();
	while (pos < size) {
		const quint8 flags = static_cast<quint8>(compressed[pos++]);
		for (int bit = 0; bit < 8; ++bit) {
			const bool isMatch = (flags & (1u << bit)) != 0;
			if (!isMatch) {
				if (pos >= size) {
					return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Console Doom LZSS literal stream is truncated."));
				}
				if (decoded.size() >= maxOutputBytes) {
					return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Console Doom LZSS lump exceeds maximum decoded size."));
				}
				decoded.append(compressed[pos++]);
			} else {
				if (pos + 2 > size) {
					return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Console Doom LZSS match token is truncated."));
				}
				const quint8 b0 = static_cast<quint8>(compressed[pos++]);
				const quint8 b1 = static_cast<quint8>(compressed[pos++]);
				const qsizetype distance = (static_cast<qsizetype>(b0) << 4) | (static_cast<qsizetype>(b1) >> 4);
				const qsizetype length = (static_cast<qsizetype>(b1) & 0x0F) + 1;
				if (length == 1) {
					// End-of-stream sentinel (Jaguar/PSX Doom LZSS convention).
					if (out) {
						*out = std::move(decoded);
					}
					return true;
				}
				if (distance == 0 || distance > decoded.size()) {
					return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Console Doom LZSS back-reference distance is out of bounds."));
				}
				if (decoded.size() + length > maxOutputBytes) {
					return failCodec(error, QCoreApplication::translate("SlopStudioPackageArchive", "Console Doom LZSS lump exceeds maximum decoded size."));
				}
				for (qsizetype i = 0; i < length; ++i) {
					decoded.append(decoded[decoded.size() - distance]);
				}
			}
		}
	}

	if (out) {
		*out = std::move(decoded);
	}
	return true;
}

QByteArray compressConsoleDoomLzss(QByteArrayView raw)
{
	QByteArray out;
	out.reserve(raw.size() + raw.size() / 8 + 8);
	qsizetype pos = 0;
	const qsizetype size = raw.size();
	while (true) {
		const qsizetype flagPos = out.size();
		out.append('\0');
		quint8 flags = 0;
		bool finished = false;
		for (int bit = 0; bit < 8; ++bit) {
			if (pos >= size) {
				// Emit end-of-stream sentinel (length == 1 -> low nibble 0).
				flags |= static_cast<quint8>(1u << bit);
				out.append('\0');
				out.append('\0');
				finished = true;
				break;
			}
			qsizetype bestLen = 0;
			qsizetype bestDist = 0;
			const qsizetype maxDist = std::min<qsizetype>(pos, 4095);
			const qsizetype maxLen = std::min<qsizetype>(16, size - pos);
			for (qsizetype dist = 1; dist <= maxDist; ++dist) {
				qsizetype len = 0;
				while (len < maxLen && raw[pos - dist + len] == raw[pos + len]) {
					++len;
				}
				if (len > bestLen) {
					bestLen = len;
					bestDist = dist;
					if (bestLen == maxLen) {
						break;
					}
				}
			}
			if (bestLen >= 3) {
				flags |= static_cast<quint8>(1u << bit);
				out.append(static_cast<char>((bestDist >> 4) & 0xFF));
				out.append(static_cast<char>(((bestDist & 0x0F) << 4) | ((bestLen - 1) & 0x0F)));
				pos += bestLen;
			} else {
				out.append(raw[pos++]);
			}
		}
		out[flagPos] = static_cast<char>(flags);
		if (finished) {
			break;
		}
	}
	return out;
}

quint32 adler32Bytes(QByteArrayView data)
{
	constexpr quint32 kModAdler = 65521u;
	quint32 a = 1u;
	quint32 b = 0u;
	for (const char ch : data) {
		a = (a + static_cast<quint8>(ch)) % kModAdler;
		b = (b + a) % kModAdler;
	}
	return (b << 16) | a;
}

} // namespace slopstudio
