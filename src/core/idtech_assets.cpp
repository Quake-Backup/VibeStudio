#include "core/idtech_assets.h"
#include "core/deflate.h"

#include "core/idtech4_proc.h"

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace slopstudio {
namespace {

bool readU16Le(const QByteArray& bytes, int offset, quint16* out)
{
	if (!out || offset < 0 || offset + 2 > bytes.size()) { return false; }
	*out = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readI16Le(const QByteArray& bytes, int offset, qint16* out)
{
	if (!out || offset < 0 || offset + 2 > bytes.size()) { return false; }
	*out = qFromLittleEndian<qint16>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readU32Le(const QByteArray& bytes, int offset, quint32* out)
{
	if (!out || offset < 0 || offset + 4 > bytes.size()) { return false; }
	*out = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readI32Le(const QByteArray& bytes, int offset, qint32* out)
{
	if (!out || offset < 0 || offset + 4 > bytes.size()) { return false; }
	*out = qFromLittleEndian<qint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readU32Be(const QByteArray& bytes, int offset, quint32* out)
{
	if (!out || offset < 0 || offset + 4 > bytes.size()) { return false; }
	*out = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	return true;
}

bool readF32Le(const QByteArray& bytes, int offset, float* out)
{
	if (!out || offset < 0 || offset + 4 > bytes.size()) { return false; }
	const quint32 bits = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
	std::memcpy(out, &bits, sizeof(float));
	return true;
}

QString fixedCString(const char* data, int maxLen)
{
	int len = 0;
	while (len < maxLen && data[len] != '\0') { ++len; }
	return QString::fromLatin1(data, len).trimmed();
}

const quint32* crc32Table()
{
	static std::array<quint32, 256> table = [] {
		std::array<quint32, 256> t{};
		for (quint32 i = 0; i < 256; ++i) {
			quint32 c = i;
			for (int b = 0; b < 8; ++b) {
				c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
			}
			t[i] = c;
		}
		return t;
	}();
	return table.data();
}

void crc32Update(quint32* crc, const void* data, int len)
{
	const quint32* table = crc32Table();
	quint32 c = *crc;
	const auto* p = static_cast<const uchar*>(data);
	for (int i = 0; i < len; ++i) {
		c = table[(c ^ p[i]) & 0xFFu] ^ (c >> 8);
	}
	*crc = c;
}

quint32 crc32Block(const void* data, int len)
{
	quint32 c = 0xFFFFFFFFu;
	crc32Update(&c, data, len);
	return c ^ 0xFFFFFFFFu;
}

// ---------------------------------------------------------------------------
// Compact 8x8 ASCII + CP437 block glyph patterns for authentic ENDOOM rendering
// ---------------------------------------------------------------------------

std::array<quint8, 8> endoomGlyphRows(quint8 code)
{
	// Block and box-drawing glyphs widely used in Doom ENDOOM screens.
	switch (code) {
	case 0xB0: return {0x88, 0x22, 0x88, 0x22, 0x88, 0x22, 0x88, 0x22}; // light shade
	case 0xB1: return {0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55, 0xAA, 0x55}; // medium shade
	case 0xB2: return {0x77, 0xDD, 0x77, 0xDD, 0x77, 0xDD, 0x77, 0xDD}; // dark shade
	case 0xB3: return {0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18}; // vertical line
	case 0xBA: return {0x36, 0x36, 0x36, 0x36, 0x36, 0x36, 0x36, 0x36}; // double vertical
	case 0xC4: return {0x00, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00}; // horizontal line
	case 0xCD: return {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0x00, 0x00}; // double horizontal
	case 0xC9: return {0x00, 0x00, 0x3F, 0x30, 0x37, 0x36, 0x36, 0x36}; // double top-left
	case 0xBB: return {0x00, 0x00, 0xFC, 0x0C, 0xEC, 0x6C, 0x6C, 0x6C}; // double top-right
	case 0xC8: return {0x36, 0x36, 0x37, 0x30, 0x3F, 0x00, 0x00, 0x00}; // double bottom-left
	case 0xBC: return {0x6C, 0x6C, 0xEC, 0x0C, 0xFC, 0x00, 0x00, 0x00}; // double bottom-right
	case 0xDA: return {0x00, 0x00, 0x00, 0x1F, 0x18, 0x18, 0x18, 0x18}; // single top-left
	case 0xBF: return {0x00, 0x00, 0x00, 0xF8, 0x18, 0x18, 0x18, 0x18}; // single top-right
	case 0xC0: return {0x18, 0x18, 0x18, 0x1F, 0x00, 0x00, 0x00, 0x00}; // single bottom-left
	case 0xD9: return {0x18, 0x18, 0x18, 0xF8, 0x00, 0x00, 0x00, 0x00}; // single bottom-right
	case 0xDB: return {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}; // full block
	case 0xDC: return {0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF}; // lower half
	case 0xDD: return {0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0, 0xF0}; // left half
	case 0xDE: return {0x0F, 0x0F, 0x0F, 0x0F, 0x0F, 0x0F, 0x0F, 0x0F}; // right half
	case 0xDF: return {0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00}; // upper half
	case 0xFE: return {0x00, 0x00, 0x3C, 0x3C, 0x3C, 0x3C, 0x00, 0x00}; // center square
	default: break;
	}
	// Basic printable ASCII 5x7 bitmaps centered in 8x8.
	const quint8 upper = (code >= 'a' && code <= 'z') ? static_cast<quint8>(code - 32) : code;
	switch (upper) {
	case ' ': case 0: return {0, 0, 0, 0, 0, 0, 0, 0};
	case '!': return {0x18, 0x18, 0x18, 0x18, 0x18, 0x00, 0x18, 0x00};
	case '"': return {0x66, 0x66, 0x24, 0x00, 0x00, 0x00, 0x00, 0x00};
	case '#': return {0x24, 0x7E, 0x24, 0x24, 0x7E, 0x24, 0x00, 0x00};
	case '-': return {0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x00};
	case '.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00};
	case ',': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x30};
	case ':': return {0x00, 0x18, 0x18, 0x00, 0x18, 0x18, 0x00, 0x00};
	case '/': return {0x06, 0x0C, 0x18, 0x30, 0x60, 0x40, 0x00, 0x00};
	case '(': return {0x0C, 0x18, 0x30, 0x30, 0x30, 0x18, 0x0C, 0x00};
	case ')': return {0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x18, 0x30, 0x00};
	case '=': return {0x00, 0x00, 0x7E, 0x00, 0x7E, 0x00, 0x00, 0x00};
	case '*': return {0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00};
	case '+': return {0x00, 0x18, 0x18, 0x7E, 0x18, 0x18, 0x00, 0x00};
	case '?': return {0x3C, 0x66, 0x06, 0x1C, 0x18, 0x00, 0x18, 0x00};
	case '_': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00};
	case '0': return {0x3C, 0x66, 0x6E, 0x76, 0x66, 0x66, 0x3C, 0x00};
	case '1': return {0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x7E, 0x00};
	case '2': return {0x3C, 0x66, 0x06, 0x1C, 0x30, 0x60, 0x7E, 0x00};
	case '3': return {0x3C, 0x66, 0x06, 0x1C, 0x06, 0x66, 0x3C, 0x00};
	case '4': return {0x0C, 0x1C, 0x3C, 0x6C, 0x7E, 0x0C, 0x0C, 0x00};
	case '5': return {0x7E, 0x60, 0x7C, 0x06, 0x06, 0x66, 0x3C, 0x00};
	case '6': return {0x3C, 0x60, 0x7C, 0x66, 0x66, 0x66, 0x3C, 0x00};
	case '7': return {0x7E, 0x66, 0x0C, 0x18, 0x18, 0x18, 0x18, 0x00};
	case '8': return {0x3C, 0x66, 0x66, 0x3C, 0x66, 0x66, 0x3C, 0x00};
	case '9': return {0x3C, 0x66, 0x66, 0x3E, 0x06, 0x0C, 0x38, 0x00};
	case 'A': return {0x18, 0x3C, 0x66, 0x66, 0x7E, 0x66, 0x66, 0x00};
	case 'B': return {0x7C, 0x66, 0x66, 0x7C, 0x66, 0x66, 0x7C, 0x00};
	case 'C': return {0x3C, 0x66, 0x60, 0x60, 0x60, 0x66, 0x3C, 0x00};
	case 'D': return {0x78, 0x6C, 0x66, 0x66, 0x66, 0x6C, 0x78, 0x00};
	case 'E': return {0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x7E, 0x00};
	case 'F': return {0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x60, 0x00};
	case 'G': return {0x3C, 0x66, 0x60, 0x6E, 0x66, 0x66, 0x3E, 0x00};
	case 'H': return {0x66, 0x66, 0x66, 0x7E, 0x66, 0x66, 0x66, 0x00};
	case 'I': return {0x3C, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00};
	case 'J': return {0x1E, 0x0C, 0x0C, 0x0C, 0x6C, 0x6C, 0x38, 0x00};
	case 'K': return {0x66, 0x6C, 0x78, 0x70, 0x78, 0x6C, 0x66, 0x00};
	case 'L': return {0x60, 0x60, 0x60, 0x60, 0x60, 0x60, 0x7E, 0x00};
	case 'M': return {0x63, 0x77, 0x7F, 0x6B, 0x63, 0x63, 0x63, 0x00};
	case 'N': return {0x66, 0x76, 0x7E, 0x7E, 0x6E, 0x66, 0x66, 0x00};
	case 'O': return {0x3C, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x00};
	case 'P': return {0x7C, 0x66, 0x66, 0x7C, 0x60, 0x60, 0x60, 0x00};
	case 'Q': return {0x3C, 0x66, 0x66, 0x66, 0x6A, 0x6C, 0x36, 0x00};
	case 'R': return {0x7C, 0x66, 0x66, 0x7C, 0x6C, 0x66, 0x66, 0x00};
	case 'S': return {0x3C, 0x66, 0x60, 0x3C, 0x06, 0x66, 0x3C, 0x00};
	case 'T': return {0x7E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x00};
	case 'U': return {0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x00};
	case 'V': return {0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x00};
	case 'W': return {0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00};
	case 'X': return {0x66, 0x66, 0x3C, 0x18, 0x3C, 0x66, 0x66, 0x00};
	case 'Y': return {0x66, 0x66, 0x66, 0x3C, 0x18, 0x18, 0x18, 0x00};
	case 'Z': return {0x7E, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x7E, 0x00};
	default:
		if (code > 32) {
			return {0x00, 0x3C, 0x42, 0x5A, 0x5A, 0x42, 0x3C, 0x00};
		}
		return {0, 0, 0, 0, 0, 0, 0, 0};
	}
}

// ---------------------------------------------------------------------------
// Individual format inspectors (PakFu parity + extended formats)
// ---------------------------------------------------------------------------

// Derived from PakFu src/formats/idtech_asset_loader.cpp (commit 13111e4, GPL-3.0).
IdTechAssetInspection inspectCrc(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("crc");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom 3 BFG CRC Manifest");
	out.title = out.formatName;
	constexpr quint32 kCrcMagic = 0xCC00CC00u;
	if (bytes.size() < 16) { out.error = QCoreApplication::translate("SlopStudioIdTechAssets", "CRC file is too small."); return out; }
	quint32 magic = 0, version = 0, totalCrc = 0, numEntries = 0;
	readU32Be(bytes, 0, &magic);
	readU32Be(bytes, 4, &version);
	readU32Be(bytes, 8, &totalCrc);
	readU32Be(bytes, 12, &numEntries);
	if (magic != kCrcMagic) { return out; }

	const qint64 tableBytes = static_cast<qint64>(numEntries) * 4;
	if (16 + tableBytes > bytes.size()) {
		out.recognized = true;
		out.error = QCoreApplication::translate("SlopStudioIdTechAssets", "CRC table is truncated.");
		out.summary = out.error;
		out.detailLines << out.error;
		return out;
	}

	quint32 rollingLe = 0xFFFFFFFFu;
	for (quint32 i = 0; i < numEntries; ++i) {
		quint32 entryCrc = 0;
		readU32Be(bytes, 16 + static_cast<int>(i) * 4, &entryCrc);
		const uchar le[4] = {
			static_cast<uchar>(entryCrc & 0xFFu),
			static_cast<uchar>((entryCrc >> 8) & 0xFFu),
			static_cast<uchar>((entryCrc >> 16) & 0xFFu),
			static_cast<uchar>((entryCrc >> 24) & 0xFFu),
		};
		crc32Update(&rollingLe, le, 4);
	}
	const quint32 computedLe = rollingLe ^ 0xFFFFFFFFu;
	const quint32 computedBe = crc32Block(bytes.constData() + 16, static_cast<int>(tableBytes));
	const bool match = (computedLe == totalCrc) || (computedBe == totalCrc);

	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom 3 BFG CRC manifest, v%1, %2 entries (%3)")
		.arg(version).arg(numEntries).arg(match ? QCoreApplication::translate("SlopStudioIdTechAssets", "CRC verified")
		                                       : QCoreApplication::translate("SlopStudioIdTechAssets", "CRC mismatch"));
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Doom 3 BFG resource CRC manifest (v%1)").arg(version);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Entries: %1 (%2 bytes)").arg(numEntries).arg(tableBytes);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Stored aggregate CRC: 0x%1").arg(totalCrc, 8, 16, QLatin1Char('0'));
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Computed aggregate CRC (LE entries): 0x%1 (%2)")
		.arg(computedLe, 8, 16, QLatin1Char('0')).arg(computedLe == totalCrc ? QStringLiteral("match") : QStringLiteral("mismatch"));
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Computed aggregate CRC (BE table): 0x%1 (%2)")
		.arg(computedBe, 8, 16, QLatin1Char('0')).arg(computedBe == totalCrc ? QStringLiteral("match") : QStringLiteral("mismatch"));
	return out;
}

IdTechAssetInspection inspectBk(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("bk");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Heretic II Book Sprite (BK)");
	out.title = out.formatName;
	if (bytes.size() < 20) { return out; }
	quint32 ident = 0; qint32 version = 0, numFrames = 0, width = 0, height = 0;
	readU32Le(bytes, 0, &ident); readI32Le(bytes, 4, &version); readI32Le(bytes, 8, &numFrames);
	readI32Le(bytes, 12, &width); readI32Le(bytes, 16, &height);
	if (ident != 0x4B4F4F42u /* BOOK */ || version != 2) { return out; }
	if (numFrames <= 0 || numFrames > 8192 || 20 + static_cast<qint64>(numFrames) * 80 > bytes.size()) { return out; }

	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Heretic II book sprite, %1 x %2 canvas, %3 tiles").arg(width).arg(height).arg(numFrames);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Heretic II BOOK v%1").arg(version);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Canvas: %1 x %2 px").arg(width).arg(height);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Tile count: %1").arg(numFrames);
	const int preview = std::min<int>(numFrames, 12);
	for (int i = 0; i < preview; ++i) {
		const int off = 20 + i * 80;
		qint32 x = 0, y = 0, w = 0, h = 0;
		readI32Le(bytes, off, &x); readI32Le(bytes, off + 4, &y); readI32Le(bytes, off + 8, &w); readI32Le(bytes, off + 12, &h);
		const QString name = fixedCString(bytes.constData() + off + 16, 64);
		out.detailLines << QStringLiteral("  [%1] %2 (%3,%4 %5x%6)").arg(i).arg(name).arg(x).arg(y).arg(w).arg(h);
	}
	return out;
}

IdTechAssetInspection inspectDm2(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("dm2");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake II Demo (DM2)");
	out.title = out.formatName;
	if (bytes.size() < 4) { return out; }
	int offset = 0, packets = 0, maxPacket = 0;
	qint64 payloadBytes = 0;
	bool sawEnd = false;
	while (offset + 4 <= bytes.size() && packets < 200000) {
		qint32 blockLen = 0;
		readI32Le(bytes, offset, &blockLen);
		offset += 4;
		if (blockLen == -1) { sawEnd = true; break; }
		if (blockLen < 0 || offset + blockLen > bytes.size()) { break; }
		++packets;
		payloadBytes += blockLen;
		maxPacket = std::max(maxPacket, static_cast<int>(blockLen));
		offset += blockLen;
	}
	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake II DM2 demo, %1 packet(s), %2 payload bytes").arg(packets).arg(payloadBytes);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Quake II DM2 demo");
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Packets scanned: %1").arg(packets);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Payload bytes: %1 (largest packet: %2 bytes)").arg(payloadBytes).arg(maxPacket);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "End-of-stream marker (-1): %1").arg(sawEnd ? QStringLiteral("yes") : QStringLiteral("no"));
	return out;
}

IdTechAssetInspection inspectQuakeDem(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("dem");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake / Half-Life Demo (DEM)");
	out.title = out.formatName;
	if (bytes.size() < 8) { return out; }
	if (bytes.startsWith(QByteArrayView("HLDEMO\0\0", 8))) {
		qint32 demoProtocol = 0, netProtocol = 0;
		readI32Le(bytes, 8, &demoProtocol);
		readI32Le(bytes, 12, &netProtocol);
		const QString mapName = bytes.size() >= 276 ? fixedCString(bytes.constData() + 16, 260) : QString();
		const QString gameDir = bytes.size() >= 536 ? fixedCString(bytes.constData() + 276, 260) : QString();
		out.recognized = true;
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Half-Life Demo (HLDEMO)");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Half-Life demo (protocol %1/%2), map %3")
			.arg(demoProtocol).arg(netProtocol).arg(mapName.isEmpty() ? QStringLiteral("?") : mapName);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Half-Life HLDEMO");
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Demo / network protocol: %1 / %2").arg(demoProtocol).arg(netProtocol);
		if (!mapName.isEmpty()) { out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Map: %1").arg(mapName); }
		if (!gameDir.isEmpty()) { out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Game directory: %1").arg(gameDir); }
		return out;
	}
	const int nl = bytes.indexOf('\n');
	if (nl < 0 || nl > 16) { return out; }
	const QString cdTrack = QString::fromLatin1(bytes.constData(), nl).trimmed();
	int offset = nl + 1;
	int frames = 0;
	qint64 payloadBytes = 0;
	while (offset + 16 <= bytes.size() && frames < 100000) {
		quint32 msgLen = 0;
		readU32Le(bytes, offset, &msgLen);
		offset += 16; // 4-byte length + 3 floats view angles
		if (msgLen > 65536 || offset + static_cast<int>(msgLen) > bytes.size()) { break; }
		payloadBytes += msgLen;
		offset += static_cast<int>(msgLen);
		++frames;
	}
	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake DEM demo, CD track %1, %2 frame(s)").arg(cdTrack).arg(frames);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Quake DEM");
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "CD track header: %1").arg(cdTrack);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Message frames scanned: %1 (%2 bytes)").arg(frames).arg(payloadBytes);
	return out;
}

IdTechAssetInspection inspectQ3Demo(const QByteArray& bytes, const QString& ext)
{
	IdTechAssetInspection out;
	out.formatId = ext;
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake III Demo (%1)").arg(ext.toUpper());
	out.title = out.formatName;
	if (bytes.size() < 8) { return out; }
	int offset = 0, messages = 0, maxMessage = 0;
	qint64 payloadBytes = 0;
	bool sawEnd = false;
	while (offset + 8 <= bytes.size() && messages < 200000) {
		qint32 seq = 0, len = 0;
		readI32Le(bytes, offset, &seq);
		readI32Le(bytes, offset + 4, &len);
		offset += 8;
		if (seq == -1 && len == -1) { sawEnd = true; break; }
		if (len < 0 || offset + len > bytes.size()) { break; }
		++messages;
		payloadBytes += len;
		maxMessage = std::max(maxMessage, static_cast<int>(len));
		offset += len;
	}
	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake III %1 demo, %2 message(s)").arg(ext.toUpper()).arg(messages);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Quake III network demo (%1)").arg(ext.toUpper());
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Messages scanned: %1").arg(messages);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Payload bytes: %1 (largest message: %2 bytes)").arg(payloadBytes).arg(maxMessage);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "End-of-stream marker: %1").arg(sawEnd ? QStringLiteral("yes") : QStringLiteral("no"));
	return out;
}

IdTechAssetInspection inspectAas(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("aas");
	if (bytes.startsWith("DewmAAS")) {
		out.recognized = true;
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom 3 / idTech4 Bot Navigation (AAS)");
		out.title = out.formatName;
		const QString text = QString::fromLatin1(bytes.left(std::min<qsizetype>(bytes.size(), 4096)));
		const QString firstLine = text.section(QLatin1Char('\n'), 0, 0).trimmed();
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 AAS navigation mesh (%1)").arg(firstLine);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: idTech4 DewmAAS");
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Header: %1").arg(firstLine);
		return out;
	}
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake III Bot Navigation (AAS)");
	out.title = out.formatName;
	if (bytes.size() < 12) { return out; }
	quint32 ident = 0; qint32 version = 0, checksum = 0;
	readU32Le(bytes, 0, &ident); readI32Le(bytes, 4, &version); readI32Le(bytes, 8, &checksum);
	if (ident != 0x53414145u /* EAAS */) { return out; }

	const int maxLumps = std::min<int>(16, static_cast<int>(std::max<qsizetype>(0, (bytes.size() - 12) / 8)));
	int nonEmpty = 0, invalid = 0;
	qint32 largestBytes = 0;
	int largestIdx = -1;
	for (int i = 0; i < maxLumps; ++i) {
		qint32 ofs = 0, len = 0;
		readI32Le(bytes, 12 + i * 8, &ofs);
		readI32Le(bytes, 16 + i * 8, &len);
		if (len > 0) {
			++nonEmpty;
			if (len > largestBytes) { largestBytes = len; largestIdx = i; }
		}
		if (ofs < 0 || len < 0 || static_cast<qint64>(ofs) + len > bytes.size()) { ++invalid; }
	}
	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake III AAS v%1, %2/%3 non-empty lumps").arg(version).arg(nonEmpty).arg(maxLumps);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Quake III EAAS v%1").arg(version);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "BSP checksum: %1").arg(checksum);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Lumps: %1 non-empty out of %2").arg(nonEmpty).arg(maxLumps);
	if (largestIdx >= 0) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Largest lump: #%1 (%2 bytes)").arg(largestIdx).arg(largestBytes);
	}
	if (invalid > 0) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Lumps with out-of-bounds spans: %1").arg(invalid);
	}
	return out;
}

IdTechAssetInspection inspectQvm(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("qvm");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake III Virtual Machine (QVM)");
	out.title = out.formatName;
	if (bytes.size() < 32) { return out; }
	quint32 magic = 0;
	qint32 insCount = 0, codeOff = 0, codeLen = 0, dataOff = 0, dataLen = 0, litLen = 0, bssLen = 0;
	readU32Le(bytes, 0, &magic);
	readI32Le(bytes, 4, &insCount); readI32Le(bytes, 8, &codeOff); readI32Le(bytes, 12, &codeLen);
	readI32Le(bytes, 16, &dataOff); readI32Le(bytes, 20, &dataLen); readI32Le(bytes, 24, &litLen);
	readI32Le(bytes, 28, &bssLen);
	if (magic != 0x12721444u && magic != 0x12721445u) { return out; }

	const bool v2 = (magic == 0x12721445u);
	qint32 jtrgLen = 0;
	if (v2 && bytes.size() >= 36) { readI32Le(bytes, 32, &jtrgLen); }
	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Quake III %1 bytecode, %2 instructions, %3 B code")
		.arg(v2 ? QStringLiteral("QVM v2") : QStringLiteral("QVM")).arg(insCount).arg(codeLen);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: %1 (magic 0x%2)").arg(v2 ? QStringLiteral("QVM v2") : QStringLiteral("QVM")).arg(magic, 8, 16, QLatin1Char('0'));
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Instructions: %1").arg(insCount);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Code segment: offset %1, %2 bytes").arg(codeOff).arg(codeLen);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Data segment: offset %1, %2 bytes").arg(dataOff).arg(dataLen);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Literal segment: %1 bytes, BSS: %2 bytes").arg(litLen).arg(bssLen);
	if (v2) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Jump-target table (v2): %1 bytes").arg(jtrgLen);
	}
	return out;
}

IdTechAssetInspection inspectProgsDat(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("progs-dat");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "QuakeC Program (progs.dat)");
	out.title = out.formatName;
	if (bytes.size() < 60) { return out; }
	qint32 version = 0, crc = 0, ofsStmt = 0, numStmt = 0, ofsGDefs = 0, numGDefs = 0;
	qint32 ofsFDefs = 0, numFDefs = 0, ofsFuncs = 0, numFuncs = 0, ofsStrings = 0, numStrings = 0;
	qint32 ofsGlobals = 0, numGlobals = 0, entityFields = 0;
	readI32Le(bytes, 0, &version); readI32Le(bytes, 4, &crc);
	readI32Le(bytes, 8, &ofsStmt); readI32Le(bytes, 12, &numStmt);
	readI32Le(bytes, 16, &ofsGDefs); readI32Le(bytes, 20, &numGDefs);
	readI32Le(bytes, 24, &ofsFDefs); readI32Le(bytes, 28, &numFDefs);
	readI32Le(bytes, 32, &ofsFuncs); readI32Le(bytes, 36, &numFuncs);
	readI32Le(bytes, 40, &ofsStrings); readI32Le(bytes, 44, &numStrings);
	readI32Le(bytes, 48, &ofsGlobals); readI32Le(bytes, 52, &numGlobals);
	readI32Le(bytes, 56, &entityFields);
	if (version < 1 || version > 32 || numFuncs < 0 || numStmt < 0 || ofsFuncs < 0
		|| static_cast<qint64>(ofsFuncs) + static_cast<qint64>(numFuncs) * 36 > bytes.size()) {
		return out;
	}

	auto qcString = [&](qint32 strOff) -> QString {
		if (strOff < 0 || strOff >= numStrings || ofsStrings < 0 || ofsStrings + strOff >= bytes.size()) { return {}; }
		const int maxLen = static_cast<int>(std::min<qint64>(numStrings - strOff, bytes.size() - (ofsStrings + strOff)));
		return fixedCString(bytes.constData() + ofsStrings + strOff, maxLen);
	};

	int builtins = 0, bytecodeFns = 0;
	QStringList fnPreview;
	for (int i = 0; i < numFuncs; ++i) {
		const int base = ofsFuncs + i * 36;
		qint32 firstStmt = 0, nameOff = 0, parms = 0;
		readI32Le(bytes, base, &firstStmt);
		readI32Le(bytes, base + 16, &nameOff);
		readI32Le(bytes, base + 24, &parms);
		if (firstStmt < 0) { ++builtins; } else { ++bytecodeFns; }
		if (fnPreview.size() < 10) {
			const QString name = qcString(nameOff);
			if (!name.isEmpty()) {
				fnPreview << QStringLiteral("  [%1] %2 (%3, %4 params)").arg(i).arg(name)
					.arg(firstStmt < 0 ? QStringLiteral("builtin #%1").arg(-firstStmt) : QStringLiteral("stmt %1").arg(firstStmt)).arg(parms);
			}
		}
	}

	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "QuakeC progs v%1 (CRC %2), %3 functions, %4 statements")
		.arg(version).arg(crc).arg(numFuncs).arg(numStmt);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: QuakeC progs.dat v%1 (CRC %2)").arg(version).arg(crc);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Statements: %1, Global defs: %2, Field defs: %3").arg(numStmt).arg(numGDefs).arg(numFDefs);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Functions: %1 (%2 bytecode, %3 builtins)").arg(numFuncs).arg(bytecodeFns).arg(builtins);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Strings: %1 bytes, Globals: %2 floats, Entity fields: %3").arg(numStrings).arg(numGlobals).arg(entityFields);
	if (!fnPreview.isEmpty()) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Function preview:");
		out.detailLines << fnPreview;
	}
	return out;
}

IdTechAssetInspection inspectTag(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("tag");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "RtCW/ET Tag Table (TAG)");
	out.title = out.formatName;
	if (bytes.size() < 16) { return out; }
	quint32 ident = 0; qint32 version = 0, numTags = 0, ofsEnd = 0;
	readU32Le(bytes, 0, &ident); readI32Le(bytes, 4, &version); readI32Le(bytes, 8, &numTags); readI32Le(bytes, 12, &ofsEnd);
	if (ident != 0x31474154u /* TAG1 */ || version != 1 || numTags < 0 || ofsEnd <= 0 || ofsEnd > bytes.size()) { return out; }

	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "RtCW/ET TAG v%1, %2 tag entry/entries").arg(version).arg(numTags);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: RtCW/ET TAG1 v%1").arg(version);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Tag entries: %1 (end offset %2)").arg(numTags).arg(ofsEnd);
	for (int i = 0; i < std::min<int>(numTags, 12); ++i) {
		const int base = 16 + i * 72;
		if (base + 72 > bytes.size()) { break; }
		const QString name = fixedCString(bytes.constData() + base, 64);
		qint32 start = 0, count = 0;
		readI32Le(bytes, base + 64, &start); readI32Le(bytes, base + 68, &count);
		out.detailLines << QStringLiteral("  [%1] %2 (start %3, count %4)").arg(i).arg(name).arg(start).arg(count);
	}
	return out;
}

IdTechAssetInspection inspectSkan(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("skan");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "FAKK2/MOHAA Skeletal Animation (SKAN)");
	out.title = out.formatName;
	if (bytes.size() < 8) { return out; }
	quint32 ident = 0; qint32 version = 0;
	readU32Le(bytes, 0, &ident); readI32Le(bytes, 4, &version);
	if (ident != 0x4E414B53u /* SKAN */) { return out; }

	out.recognized = true;
	if (bytes.size() < 108) {
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "SKAN animation v%1 (%2 bytes)").arg(version).arg(bytes.size());
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Ritual SKAN v%1 (compact payload)").arg(version);
		return out;
	}
	const QString name = fixedCString(bytes.constData() + 8, 64);
	qint32 animType = 0, numFrames = 0, numBones = 0, ofsFrames = 0;
	float totalTime = 0.0f, frameTime = 0.0f;
	readI32Le(bytes, 72, &animType); readI32Le(bytes, 76, &numFrames); readI32Le(bytes, 80, &numBones);
	readF32Le(bytes, 84, &totalTime); readF32Le(bytes, 88, &frameTime); readI32Le(bytes, 104, &ofsFrames);

	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "SKAN v%1, %2 frame(s), %3 bone(s), %4 s")
		.arg(version).arg(numFrames).arg(numBones).arg(totalTime, 0, 'f', 2);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Ritual SKAN v%1").arg(version);
	if (!name.isEmpty()) { out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Name: %1").arg(name); }
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Frames: %1, Bones: %2, Animation type: %3").arg(numFrames).arg(numBones).arg(animType);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Frame time: %1 s, Total duration: %2 s").arg(frameTime, 0, 'f', 4).arg(totalTime, 0, 'f', 3);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Frame table offset: %1").arg(ofsFrames);
	return out;
}

IdTechAssetInspection inspectHeretic2Os(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("os");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Heretic II Object Script (OS)");
	out.title = out.formatName;
	if (bytes.size() < 4) { return out; }
	qint32 version = 0;
	readI32Le(bytes, 0, &version);

	static constexpr const char* kOpcodes[] = {
		"NEW_GLOBAL", "NEW_GLOBAL_ASSIGN", "NEW_LOCAL", "NEW_LOCAL_ASSIGN", "NEW_PARAM", "NEW_PARAM_DEFAULT",
		"FIELD", "ASSIGN", "ADD", "SUB", "MUL", "DIV", "ADD_ASSIGN", "SUB_ASSIGN", "MUL_ASSIGN", "DIV_ASSIGN",
		"GOTO", "PUSH", "POP", "IF", "EXIT", "SUSPEND", "WAIT_SECONDS", "WAIT_ALL", "WAIT_ANY",
		"MOVE", "DEBUG", "USE", "ROTATE", "PRINT", "PLAY_SOUND", "ENABLE", "DISABLE", "ANIMATE",
		"DEBUG_STMT", "CACHE_SOUND", "COPY_PLAYER_ATTRS", "SET_VIEW_ANGLES", "SET_CACHE_SIZE",
		"REMOVE", "HELICOPTER", "MOVEROTATE", "PLAYSONG"
	};

	int pos = 4;
	int instructions = 0;
	bool sawTerminal = false;
	QStringList preview;

	auto readCString = [&](QString* s) -> bool {
		const int start = pos;
		while (pos < bytes.size() && bytes.at(pos) != '\0' && pos - start < 4096) { ++pos; }
		if (pos >= bytes.size() || bytes.at(pos) != '\0') { return false; }
		if (s) { *s = QString::fromLatin1(bytes.constData() + start, pos - start); }
		++pos;
		return true;
	};
	auto skipValue = [&](int type) -> bool {
		switch (type) {
		case 0: case 1: case 3: pos += 4; return pos <= bytes.size();
		case 2: pos += 12; return pos <= bytes.size();
		case 4: return readCString(nullptr);
		case 5: return true;
		default: return false;
		}
	};

	while (pos < bytes.size() && instructions < 20000) {
		const int startOff = pos;
		const quint8 op = static_cast<quint8>(bytes.at(pos++));
		if (op > 42) { break; }
		bool ok = true;
		switch (op) {
		case 0: case 2: case 4: case 6: {
			QString nm;
			ok = readCString(&nm) && pos + 5 <= bytes.size();
			if (ok) { pos += 5; }
			break;
		}
		case 1: case 3: case 5: {
			QString nm;
			ok = readCString(&nm) && pos + 5 <= bytes.size();
			if (ok) {
				const int t = static_cast<quint8>(bytes.at(pos));
				pos += 5;
				ok = skipValue(t);
			}
			break;
		}
		case 16: pos += 4; ok = pos <= bytes.size(); break;
		case 17: {
			if (pos >= bytes.size()) { ok = false; break; }
			const quint8 ptype = static_cast<quint8>(bytes.at(pos++));
			if (ptype <= 4) { ok = skipValue(ptype); }
			else if (ptype == 5) { pos += 4; ok = pos <= bytes.size(); }
			else if (ptype == 6) { pos += 8; ok = pos <= bytes.size(); }
			else if (ptype == 7) {
				if (pos >= bytes.size()) { ok = false; break; }
				const quint8 fn = static_cast<quint8>(bytes.at(pos++));
				if (fn == 4) { ++pos; ok = pos <= bytes.size(); }
			} else { ok = false; }
			break;
		}
		case 19: pos += 5; ok = pos <= bytes.size(); break;
		case 20: case 21: sawTerminal = true; break;
		case 23: case 24: case 25: case 26: case 28: case 29: case 30: case 31: case 32: case 33:
			++pos; ok = pos <= bytes.size(); break;
		case 34: ok = readCString(nullptr); break;
		case 39: case 40: case 41: case 42: ok = false; break;
		default: break;
		}
		if (!ok) { break; }
		if (preview.size() < 24) {
			preview << QStringLiteral("  0x%1  %2").arg(startOff, 5, 16, QLatin1Char('0')).arg(QLatin1String(kOpcodes[op]));
		}
		++instructions;
	}

	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Heretic II OS bytecode v%1, %2 decoded instruction(s)").arg(version).arg(instructions);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Heretic II Raven Object Script v%1").arg(version);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Decoded instructions: %1 (terminal opcode seen: %2)")
		.arg(instructions).arg(sawTerminal ? QStringLiteral("yes") : QStringLiteral("no"));
	if (!preview.isEmpty()) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Bytecode preview:");
		out.detailLines << preview;
	}
	return out;
}

IdTechAssetInspection inspectAcsBehavior(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("acs-behavior");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Hexen / ZDoom ACS Bytecode");
	out.title = out.formatName;
	if (bytes.size() < 8) { return out; }
	const QByteArray magic = bytes.left(4);
	if (magic != QByteArray("ACS\0", 4) && magic != "ACSE" && magic != "ACSe") { return out; }

	quint32 dirOffset = 0;
	readU32Le(bytes, 4, &dirOffset);
	QString formatVariant = magic == QByteArray("ACS\0", 4) ? QStringLiteral("ACS0 (Hexen)") : QString::fromLatin1(magic);
	qint32 scriptCount = 0;
	qint32 stringCount = 0;
	if (magic == QByteArray("ACS\0", 4) && dirOffset <= static_cast<quint32>(bytes.size()) - 4) {
		readI32Le(bytes, static_cast<int>(dirOffset), &scriptCount);
		const qint64 strPos = static_cast<qint64>(dirOffset) + 4 + static_cast<qint64>(std::max(0, scriptCount)) * 12;
		if (strPos >= 0 && strPos + 4 <= bytes.size()) {
			readI32Le(bytes, static_cast<int>(strPos), &stringCount);
		}
	}

	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Compiled ACS bytecode (%1), directory at offset %2")
		.arg(formatVariant).arg(dirOffset);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: %1").arg(formatVariant);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Directory offset: %1 bytes").arg(dirOffset);
	if (magic == QByteArray("ACS\0", 4)) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Scripts: %1, Strings: %2").arg(scriptCount).arg(stringCount);
	}
	return out;
}

IdTechAssetInspection inspectDoomTables(const QString& upperName, const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (upperName == QStringLiteral("PNAMES") && bytes.size() >= 4) {
		qint32 count = 0;
		readI32Le(bytes, 0, &count);
		if (count >= 0 && 4 + static_cast<qint64>(count) * 8 <= bytes.size()) {
			out.recognized = true;
			out.formatId = QStringLiteral("pnames");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom Patch Name Table (PNAMES)");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom PNAMES table, %1 patch reference(s)").arg(count);
			out.detailLines << out.summary;
			QStringList names;
			for (int i = 0; i < std::min<int>(count, 16); ++i) {
				names << fixedCString(bytes.constData() + 4 + i * 8, 8);
			}
			if (!names.isEmpty()) {
				out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "First patches: %1").arg(names.join(QStringLiteral(", ")));
			}
			return out;
		}
	}
	if ((upperName == QStringLiteral("TEXTURE1") || upperName == QStringLiteral("TEXTURE2")) && bytes.size() >= 4) {
		qint32 count = 0;
		readI32Le(bytes, 0, &count);
		if (count >= 0 && count <= 65536 && 4 + static_cast<qint64>(count) * 4 <= bytes.size()) {
			const bool strifeLayout = count > 0 && [&]() {
				qint32 ofs0 = 0;
				if (!readI32Le(bytes, 4, &ofs0) || ofs0 < 0 || ofs0 + 22 > bytes.size()) { return false; }
				qint16 doomPatches = 0, strifePatches = 0;
				readI16Le(bytes, ofs0 + 20, &doomPatches);
				readI16Le(bytes, ofs0 + 16, &strifePatches);
				return (doomPatches < 0 || doomPatches > 4096) && strifePatches >= 0 && strifePatches <= 4096;
			}();
			out.recognized = true;
			out.formatId = upperName.toLower();
			out.formatName = strifeLayout
				? QCoreApplication::translate("SlopStudioIdTechAssets", "Strife Composite Texture Table (%1)").arg(upperName)
				: QCoreApplication::translate("SlopStudioIdTechAssets", "Doom Composite Texture Table (%1)").arg(upperName);
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "%1 table (%2), %3 composite texture(s)")
				.arg(upperName, strifeLayout ? QStringLiteral("Strife") : QStringLiteral("Doom")).arg(count);
			out.detailLines << out.summary;
			for (int i = 0; i < std::min<int>(count, 12); ++i) {
				qint32 ofs = 0;
				readI32Le(bytes, 4 + i * 4, &ofs);
				if (ofs >= 0 && ofs + (strifeLayout ? 18 : 22) <= bytes.size()) {
					const QString texName = fixedCString(bytes.constData() + ofs, 8);
					qint16 w = 0, h = 0, patchCount = 0;
					readI16Le(bytes, ofs + 12, &w);
					readI16Le(bytes, ofs + 14, &h);
					readI16Le(bytes, ofs + (strifeLayout ? 16 : 20), &patchCount);
					out.detailLines << QStringLiteral("  [%1] %2 (%3x%4, %5 patches)").arg(i).arg(texName).arg(w).arg(h).arg(patchCount);
				}
			}
			return out;
		}
	}
	if (bytes.startsWith("#OPL_II#")) {
		out.recognized = true;
		out.formatId = QStringLiteral("genmidi");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom OPL2 FM Instrument Bank (GENMIDI)");
		out.title = out.formatName;
		const int entries = static_cast<int>(std::max<qsizetype>(0, (bytes.size() - 8) / 36));
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom GENMIDI OPL2 bank (%1 bytes, %2 instrument slots)").arg(bytes.size()).arg(std::min(entries, 175));
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: DMX GENMIDI (#OPL_II#)");
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Expected layout: 175 instruments (128 melodic + 47 percussion)");
		return out;
	}
	if (upperName == QStringLiteral("ANIMATED") && bytes.size() >= 23) {
		int entries = 0;
		QStringList rows;
		for (qsizetype off = 0; off + 23 <= bytes.size() && entries < 1024; off += 23) {
			const quint8 type = static_cast<quint8>(bytes.at(off));
			if (type == 0xFFu) { break; }
			const QString lastName = fixedCString(bytes.constData() + off + 1, 9);
			const QString firstName = fixedCString(bytes.constData() + off + 10, 9);
			qint32 speed = 0;
			readI32Le(bytes, static_cast<int>(off + 19), &speed);
			++entries;
			if (rows.size() < 12) {
				rows << QStringLiteral("  [%1] %2: %3 -> %4 (speed %5 tics)")
					.arg(entries).arg((type & 1u) ? QStringLiteral("Texture") : QStringLiteral("Flat"), firstName, lastName).arg(speed);
			}
		}
		if (entries > 0) {
			out.recognized = true;
			out.formatId = QStringLiteral("boom-animated");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Boom ANIMATED Lump");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Boom ANIMATED table, %1 animation sequence(s)").arg(entries);
			out.detailLines << out.summary << rows;
			return out;
		}
	}
	if (upperName == QStringLiteral("SWITCHES") && bytes.size() >= 20) {
		int entries = 0;
		QStringList rows;
		for (qsizetype off = 0; off + 20 <= bytes.size() && entries < 1024; off += 20) {
			qint16 episode = 0;
			readI16Le(bytes, static_cast<int>(off + 18), &episode);
			if (episode == 0) { break; }
			const QString offName = fixedCString(bytes.constData() + off, 9);
			const QString onName = fixedCString(bytes.constData() + off + 9, 9);
			++entries;
			if (rows.size() < 12) {
				rows << QStringLiteral("  [%1] %2 <-> %3 (episode %4)").arg(entries).arg(offName, onName).arg(episode);
			}
		}
		if (entries > 0) {
			out.recognized = true;
			out.formatId = QStringLiteral("boom-switches");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Boom SWITCHES Lump");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Boom SWITCHES table, %1 switch pair(s)").arg(entries);
			out.detailLines << out.summary << rows;
			return out;
		}
	}
	if (upperName == QStringLiteral("BLOCKMAP") && bytes.size() >= 8) {
		qint16 ox = 0, oy = 0, cols = 0, rows = 0;
		readI16Le(bytes, 0, &ox); readI16Le(bytes, 2, &oy);
		readI16Le(bytes, 4, &cols); readI16Le(bytes, 6, &rows);
		if (cols > 0 && rows > 0 && 8 + qint64(cols) * rows * 2 <= bytes.size()) {
			out.recognized = true;
			out.formatId = QStringLiteral("doom-blockmap");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom BLOCKMAP Lump");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom BLOCKMAP grid: %1 × %2 blocks at (%3, %4)")
				.arg(cols).arg(rows).arg(ox).arg(oy);
			out.detailLines << out.summary;
			return out;
		}
	}
	if (upperName == QStringLiteral("REJECT")) {
		const int sectors = static_cast<int>(std::floor(std::sqrt(double(bytes.size()) * 8.0)));
		out.recognized = true;
		out.formatId = QStringLiteral("doom-reject");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom REJECT Visibility Matrix");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom REJECT bitmatrix (%1 bytes, up to ~%2 sectors)").arg(bytes.size()).arg(sectors);
		out.detailLines << out.summary;
		return out;
	}
	if (upperName == QStringLiteral("GL_VERT") || upperName == QStringLiteral("GL_SEGS")
		|| upperName == QStringLiteral("GL_SSECT") || upperName == QStringLiteral("GL_NODES")
		|| upperName == QStringLiteral("GL_PVS")) {
		out.recognized = true;
		out.formatId = QStringLiteral("gl-nodes");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom GL-Nodes Lump (%1)").arg(upperName);
		out.title = out.formatName;
		const QString magic = bytes.size() >= 4 ? QString::fromLatin1(bytes.left(4)) : QString();
		const bool versioned = magic.startsWith(QStringLiteral("gNd"));
		out.summary = versioned
			? QCoreApplication::translate("SlopStudioIdTechAssets", "GL-Nodes %1 (%2, %3 bytes)").arg(upperName, magic).arg(bytes.size())
			: QCoreApplication::translate("SlopStudioIdTechAssets", "GL-Nodes %1 (%2 bytes)").arg(upperName).arg(bytes.size());
		out.detailLines << out.summary;
		return out;
	}
	if (upperName.startsWith(QStringLiteral("SCRIPT")) && (bytes.size() % 1516 == 0 || bytes.size() % 1484 == 0) && bytes.size() >= 1484) {
		const int recSize = (bytes.size() % 1516 == 0) ? 1516 : 1484;
		const int count = static_cast<int>(bytes.size() / recSize);
		out.recognized = true;
		out.formatId = QStringLiteral("strife-script");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Strife Binary Dialogue Lump");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Strife %1 conversation table (%2 record(s), %3 bytes/record)")
			.arg(upperName).arg(count).arg(recSize);
		out.detailLines << out.summary;
		for (int i = 0; i < std::min(count, 8); ++i) {
			const int nameOff = (recSize == 1516) ? 16 : 12;
			const QString speaker = fixedCString(bytes.constData() + i * recSize + nameOff, 16);
			if (!speaker.isEmpty()) { out.detailLines << QStringLiteral("  [%1] %2").arg(i).arg(speaker); }
		}
		return out;
	}
	return out;
}

IdTechAssetInspection inspectDoomDemo(const QString& upperName, const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (bytes.size() < 14) { return out; }
	const quint8 ver = static_cast<quint8>(bytes[0]);
	const bool doom19 = (ver >= 104 && ver <= 111) || (ver >= 200 && ver <= 214);
	if (!doom19 && !upperName.startsWith(QStringLiteral("DEMO"))) { return out; }
	const int skill = static_cast<quint8>(bytes[1]);
	const int episode = static_cast<quint8>(bytes[2]);
	const int map = static_cast<quint8>(bytes[3]);
	const int mode = static_cast<quint8>(bytes[4]);
	int activePlayers = 0;
	for (int p = 0; p < 4 && 9 + p < bytes.size(); ++p) {
		if (bytes[9 + p] != 0) { ++activePlayers; }
	}
	if (skill > 5 || activePlayers <= 0) { return out; }
	const qsizetype ticStride = qsizetype(activePlayers) * 4;
	qsizetype pos = 13;
	int tics = 0;
	while (pos < bytes.size()) {
		if (static_cast<quint8>(bytes[pos]) == 0x80u) { break; }
		if (pos + ticStride > bytes.size()) { break; }
		pos += ticStride;
		++tics;
	}
	out.recognized = true;
	out.formatId = QStringLiteral("doom-demo");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom Engine Demo Lump");
	out.title = out.formatName;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom demo v%1.%2: E%3M%4 / MAP%4, skill %5, %6 player(s), %7 tics (%8 s)")
		.arg(ver / 100).arg(ver % 100).arg(episode).arg(map).arg(skill + 1).arg(activePlayers).arg(tics).arg(double(tics) / 35.0, 0, 'f', 1);
	out.detailLines << out.summary;
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Mode: %1 (0=single/coop, 1=deathmatch, 2=altdeath)").arg(mode);
	return out;
}

IdTechAssetInspection inspectIcarusIbi(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	out.formatId = QStringLiteral("icarus-ibi");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Raven ICARUS Compiled Script (.ibi)");
	out.title = out.formatName;
	if (bytes.size() < 8 || !bytes.startsWith(QByteArrayView("IBI\0", 4))) { return out; }
	float version = 0.0f;
	std::memcpy(&version, bytes.constData() + 4, 4);
	int blocks = 0;
	qsizetype pos = 8;
	while (pos + 9 <= bytes.size() && blocks < 10000) {
		++blocks;
		qint32 members = 0;
		readI32Le(bytes, static_cast<int>(pos + 4), &members);
		pos += 9;
		if (members < 0 || members > 256) { break; }
		for (int m = 0; m < members && pos + 8 <= bytes.size(); ++m) {
			qint32 mLen = 0;
			readI32Le(bytes, static_cast<int>(pos + 4), &mLen);
			pos += 8;
			if (mLen < 0 || pos + mLen > bytes.size()) { pos = bytes.size(); break; }
			pos += mLen;
		}
	}
	out.recognized = true;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Raven ICARUS bytecode v%1, %2 command block(s)")
		.arg(version, 0, 'f', 2).arg(blocks);
	out.detailLines << out.summary;
	return out;
}

IdTechAssetInspection inspectBinkOrSmacker(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (bytes.size() >= 44 && (bytes.startsWith("BIK") || bytes.startsWith("KB2"))) {
		const QString tag = QString::fromLatin1(bytes.left(4));
		quint32 fileSize = 0, frames = 0, w = 0, h = 0, fpsNum = 0, fpsDen = 0, tracks = 0;
		readU32Le(bytes, 4, &fileSize);
		readU32Le(bytes, 8, &frames);
		readU32Le(bytes, 20, &w);
		readU32Le(bytes, 24, &h);
		readU32Le(bytes, 28, &fpsNum);
		readU32Le(bytes, 32, &fpsDen);
		readU32Le(bytes, 40, &tracks);
		const double fps = fpsDen > 0 ? double(fpsNum) / double(fpsDen) : 0.0;
		out.recognized = true;
		out.formatId = QStringLiteral("bink");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "RAD Game Tools Bink Video (.bik)");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Bink (%1): %2 × %3, %4 frame(s) at %5 fps, %6 audio track(s)")
			.arg(tag).arg(w).arg(h).arg(frames).arg(fps, 0, 'f', 2).arg(tracks);
		out.detailLines << out.summary;
		return out;
	}
	if (bytes.size() >= 36 && (bytes.startsWith("SMK2") || bytes.startsWith("SMK4"))) {
		const QString tag = QString::fromLatin1(bytes.left(4));
		quint32 w = 0, h = 0, frames = 0;
		qint32 frameRate = 0;
		readU32Le(bytes, 4, &w);
		readU32Le(bytes, 8, &h);
		readU32Le(bytes, 12, &frames);
		readI32Le(bytes, 16, &frameRate);
		const double fps = frameRate > 0 ? (1000.0 / double(frameRate)) : (frameRate < 0 ? (100000.0 / double(-frameRate)) : 10.0);
		out.recognized = true;
		out.formatId = QStringLiteral("smacker");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "RAD Game Tools Smacker Video (.smk)");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Smacker (%1): %2 × %3, %4 frame(s) at %5 fps")
			.arg(tag).arg(w).arg(h).arg(frames).arg(fps, 0, 'f', 2);
		out.detailLines << out.summary;
		return out;
	}
	return out;
}

IdTechAssetInspection inspectIdTech4Extras(const QString& ext, const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (ext == QStringLiteral("bswf") || (bytes.size() >= 20 && bytes.startsWith("SWF"))) {
		if (bytes.size() >= 20) {
			const quint8 ver = static_cast<quint8>(bytes[3]);
			const float frameW = [&]() { quint32 u = qFromBigEndian<quint32>(bytes.constData() + 12); float f = 0; std::memcpy(&f, &u, 4); return f; }();
			const float frameH = [&]() { quint32 u = qFromBigEndian<quint32>(bytes.constData() + 16); float f = 0; std::memcpy(&f, &u, 4); return f; }();
			out.recognized = true;
			out.formatId = QStringLiteral("bswf");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom 3 BFG Binary SWF UI (.bswf)");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom 3 BFG idSWF v%1: stage %2 × %3")
				.arg(ver).arg(frameW, 0, 'f', 0).arg(frameH, 0, 'f', 0);
			out.detailLines << out.summary;
			return out;
		}
	}
	if (ext == QStringLiteral("mega") || (bytes.size() >= 16 && bytes.startsWith("MEGA"))) {
		if (bytes.size() >= 16) {
			quint32 version = 0, tileSize = 0, levels = 0;
			readU32Le(bytes, 4, &version);
			readU32Le(bytes, 8, &tileSize);
			readU32Le(bytes, 12, &levels);
			out.recognized = true;
			out.formatId = QStringLiteral("etqw-mega");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "ETQW MegaTexture (.mega)");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "ETQW MegaTexture v%1: tile %2 px, %3 level(s)")
				.arg(version).arg(tileSize).arg(levels);
			out.detailLines << out.summary;
			return out;
		}
	}
	if (ext == QStringLiteral("md5camera") && bytes.contains("MD5Version")) {
		const QString text = QString::fromUtf8(bytes.left(std::min<qsizetype>(bytes.size(), 65536)));
		int frames = 0, fps = 0, cuts = 0;
		for (const QString& rawLine : text.split(QLatin1Char('\n'))) {
			const QString line = rawLine.trimmed();
			if (line.startsWith(QStringLiteral("numFrames"))) { frames = line.section(QLatin1Char(' '), 1, 1, QString::SectionSkipEmpty).toInt(); }
			else if (line.startsWith(QStringLiteral("frameRate"))) { fps = line.section(QLatin1Char(' '), 1, 1, QString::SectionSkipEmpty).toInt(); }
			else if (line.startsWith(QStringLiteral("numCuts"))) { cuts = line.section(QLatin1Char(' '), 1, 1, QString::SectionSkipEmpty).toInt(); }
		}
		out.recognized = true;
		out.formatId = QStringLiteral("md5camera");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 MD5 Camera Animation (.md5camera)");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 MD5 camera: %1 frame(s) at %2 fps, %3 cut(s)")
			.arg(frames).arg(fps).arg(cuts);
		out.detailLines << out.summary;
		return out;
	}
	if ((ext == QStringLiteral("demo") || ext == QStringLiteral("netdemo")) && bytes.size() >= 8) {
		out.recognized = true;
		out.formatId = QStringLiteral("idtech4-demo");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 Demo Recording (.demo)");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 %1 stream (%2 bytes)").arg(ext.toUpper()).arg(bytes.size());
		out.detailLines << out.summary;
		return out;
	}
	if (ext == QStringLiteral("ghb") || bytes.startsWith("GBOL")) {
		out.recognized = true;
		out.formatId = QStringLiteral("sof-ghb");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Soldier of Fortune Ghoul 1 Model (.ghb)");
		out.title = out.formatName;
		qint32 ver = 0; readI32Le(bytes, 4, &ver);
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Raven Ghoul 1 binary model (v%1, %2 bytes)").arg(ver).arg(bytes.size());
		out.detailLines << out.summary;
		return out;
	}
	if (ext == QStringLiteral("sbm") || ext == QStringLiteral("sam") || bytes.startsWith("SBM ") || bytes.startsWith("SAM ")) {
		out.recognized = true;
		out.formatId = ext == QStringLiteral("sam") || bytes.startsWith("SAM ") ? QStringLiteral("sin-sam") : QStringLiteral("sin-sbm");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "SiN Skeletal Model / Animation (.sbm/.sam)");
		out.title = out.formatName;
		qint32 ver = 0; readI32Le(bytes, 4, &ver);
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Ritual SiN %1 v%2 (%3 bytes)")
			.arg(out.formatId.toUpper()).arg(ver).arg(bytes.size());
		out.detailLines << out.summary;
		return out;
	}
	return out;
}

IdTechAssetInspection inspectLitOrLux(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (bytes.size() < 8) { return out; }
	const bool isLit = bytes.startsWith("QLIT");
	const bool isLux = bytes.startsWith("QLUX");
	if (!isLit && !isLux) { return out; }
	qint32 version = 0;
	readI32Le(bytes, 4, &version);
	const bool hdrLit = isLit && (version == 2 || version == 0x00010002);
	const int bytesPerSample = hdrLit ? 4 : 3;
	const qint64 samples = (bytes.size() - 8) / bytesPerSample;
	out.recognized = true;
	out.formatId = isLit ? QStringLiteral("lit") : QStringLiteral("lux");
	out.formatName = isLit
		? (hdrLit ? QCoreApplication::translate("SlopStudioIdTechAssets", "Quake HDR Coloured Lightmap (LIT2)")
		          : QCoreApplication::translate("SlopStudioIdTechAssets", "Quake Coloured Lightmap (LIT)"))
		: QCoreApplication::translate("SlopStudioIdTechAssets", "Quake Deluxemap (LUX)");
	out.title = out.formatName;
	out.summary = hdrLit
		? QCoreApplication::translate("SlopStudioIdTechAssets", "QLIT v%1 (HDR RGB9E5), %2 luxel samples").arg(version).arg(samples)
		: QCoreApplication::translate("SlopStudioIdTechAssets", "%1 v%2, %3 RGB samples")
			.arg(isLit ? QStringLiteral("QLIT") : QStringLiteral("QLUX")).arg(version).arg(samples);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: %1 v%2").arg(out.formatName).arg(version);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Samples (%1 bytes/luxel): %2").arg(bytesPerSample).arg(samples);
	return out;
}

QString relightFamilyDisplayName(quint32 family)
{
	switch (family) {
	case 1: return QStringLiteral("q1_bsp29 (Quake BSP29)");
	case 2: return QStringLiteral("q1_bsp2 (Quake BSP2)");
	case 3: return QStringLiteral("q1_bsp2rmq (Quake BSP2-RMQ)");
	case 4: return QStringLiteral("h2_bsp29 (Hexen II BSP29)");
	case 5: return QStringLiteral("h2_bsp2 (Hexen II BSP2)");
	case 6: return QStringLiteral("h2_bsp2rmq (Hexen II BSP2-RMQ)");
	case 7: return QStringLiteral("hl_bsp30 (Half-Life BSP30)");
	case 8: return QStringLiteral("q2_ibsp38 (Quake II IBSP38)");
	case 9: return QStringLiteral("q2_qbism38 (Quake II QBSP38)");
	case 10: return QStringLiteral("q3_ibsp46 (Quake III IBSP46)");
	case 11: return QStringLiteral("q3_ibsp47 (Wolfenstein / ET IBSP47)");
	case 12: return QStringLiteral("ql_ibsp47 (Quake Live IBSP47)");
	case 13: return QStringLiteral("raven_rbsp1 (Raven RBSP v1)");
	case 14: return QStringLiteral("qfusion_fbsp1 (Qfusion FBSP v1)");
	default: return QStringLiteral("unknown (%1)").arg(family);
	}
}

IdTechAssetInspection inspectRelight(const QByteArray& bytes, quint64 totalBytes)
{
	IdTechAssetInspection out;
	constexpr quint32 kRelightMinHeaderBytes = 192u;
	constexpr quint32 kRelightMinEntryBytes = 72u;
	constexpr quint16 kRelightSupportedMajor = 1u;
	constexpr quint16 kRelightSupportedMinor = 0u;
	constexpr quint64 kRelightReqZlib = 1ULL << 0;
	constexpr quint64 kRelightSupportedReqFeatures = kRelightReqZlib;
	constexpr quint32 kRelightCompressionMask = 0x000000ffu;
	constexpr quint32 kRelightCompressionZlib = 1u;
	constexpr quint32 kRelightLumpCriticalMask = 0x0000ff00u;
	constexpr quint32 kRelightLumpRequiredBit = 1u << 8;
	constexpr quint64 kRelightMaxUncompressed = 512ULL * 1024ULL * 1024ULL;

	if (bytes.size() < static_cast<qsizetype>(kRelightMinHeaderBytes) || !bytes.startsWith("RLIT")) { return out; }
	const quint64 effectiveTotal = std::max<quint64>(totalBytes, static_cast<quint64>(bytes.size()));
	const quint16 versionMajor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 4));
	const quint16 versionMinor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 6));
	const quint16 minReaderMajor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 8));
	const quint16 minReaderMinor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 10));
	quint32 headerSize = 0, lumpEntrySize = 0, numLumps = 0, bspFamily = 0, md4 = 0;
	quint32 faceCount = 0, vertexCount = 0, modelCount = 0, headerCrc32 = 0;
	qint32 bspVersion = 0;
	readU32Le(bytes, 12, &headerSize);
	readU32Le(bytes, 16, &lumpEntrySize);
	readU32Le(bytes, 20, &numLumps);
	const quint64 tableOffset = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 24));
	const quint64 totalFileSize = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 32));
	const quint64 flags = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 40));
	const quint64 requiredFeatures = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 48));
	readI32Le(bytes, 60, &bspVersion);
	readU32Le(bytes, 64, &bspFamily);
	readU32Le(bytes, 68, &md4);
	const quint64 bspFileSize = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 72));
	readU32Le(bytes, 80, &faceCount);
	readU32Le(bytes, 84, &vertexCount);
	readU32Le(bytes, 88, &modelCount);
	readU32Le(bytes, 92, &headerCrc32);

	if (versionMajor != kRelightSupportedMajor ||
		minReaderMajor > kRelightSupportedMajor ||
		(minReaderMajor == kRelightSupportedMajor && minReaderMinor > kRelightSupportedMinor) ||
		headerSize < kRelightMinHeaderBytes || (headerSize & 7u) != 0u ||
		static_cast<quint64>(headerSize) > static_cast<quint64>(bytes.size()) ||
		lumpEntrySize < kRelightMinEntryBytes || (lumpEntrySize & 7u) != 0u ||
		numLumps > 4096u || bspFamily == 0u ||
		(requiredFeatures & ~kRelightSupportedReqFeatures) != 0ULL) {
		return out;
	}
	// Verify header CRC-32 over [0..headerSize) with bytes [92..95] zeroed.
	quint32 computedHeaderCrc = crc32View(QByteArrayView(bytes.constData(), 92), 0u);
	static constexpr char kZero4[4] = {0, 0, 0, 0};
	computedHeaderCrc = crc32View(QByteArrayView(kZero4, 4), computedHeaderCrc);
	computedHeaderCrc = crc32View(QByteArrayView(bytes.constData() + 96, static_cast<qsizetype>(headerSize) - 96), computedHeaderCrc);
	if (computedHeaderCrc != headerCrc32 || totalFileSize != effectiveTotal) {
		return out;
	}

	const quint64 tableBytes = static_cast<quint64>(numLumps) * static_cast<quint64>(lumpEntrySize);
	if (tableOffset < headerSize || (tableOffset & 7u) != 0u ||
		tableOffset > static_cast<quint64>(bytes.size()) ||
		tableBytes > static_cast<quint64>(bytes.size()) - tableOffset) {
		return out;
	}

	struct RelightLumpInfo {
		quint64 offset = 0;
		quint64 storedLength = 0;
		quint64 uncompressedLength = 0;
		quint32 flags = 0;
		quint32 payloadCrc32 = 0;
		quint16 lumpVersion = 1;
		quint16 minLumpVersion = 1;
	};
	QStringList lumpLines;
	QHash<QString, RelightLumpInfo> lumpTable;
	for (quint32 i = 0; i < numLumps; ++i) {
		const qsizetype entryOffset = static_cast<qsizetype>(tableOffset + static_cast<quint64>(i) * static_cast<quint64>(lumpEntrySize));
		const QByteArray rawName = bytes.mid(entryOffset, 32);
		const qsizetype nul = rawName.indexOf('\0');
		const QString name = QString::fromLatin1(nul >= 0 ? rawName.left(nul) : rawName).trimmed();
		const quint64 lumpOffset = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 32));
		const quint64 storedLength = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 40));
		const quint64 uncompressedLength = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 48));
		quint32 lumpFlags = 0, payloadCrc32 = 0;
		readU32Le(bytes, entryOffset + 56, &lumpFlags);
		readU32Le(bytes, entryOffset + 60, &payloadCrc32);
		const quint16 lumpVersion = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 64));
		const quint16 minLumpVersion = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 66));
		const quint32 compression = lumpFlags & kRelightCompressionMask;
		const quint32 criticalFlags = lumpFlags & kRelightLumpCriticalMask;
		if ((lumpOffset & 7u) != 0u || lumpOffset > effectiveTotal || storedLength > effectiveTotal - lumpOffset ||
			(criticalFlags & ~kRelightLumpRequiredBit) != 0u ||
			minLumpVersion == 0u || minLumpVersion > lumpVersion ||
			uncompressedLength > kRelightMaxUncompressed ||
			(compression == 0u && storedLength != uncompressedLength)) {
			return out;
		}
		if (!name.isEmpty()) {
			lumpTable.insert(name, {lumpOffset, storedLength, uncompressedLength, lumpFlags, payloadCrc32, lumpVersion, minLumpVersion});
		}
		const QString label = name.isEmpty() ? QString::number(i) : name;
		if (compression == kRelightCompressionZlib) {
			lumpLines << QStringLiteral("%1 (%2 bytes, zlib: %3 stored)").arg(label).arg(uncompressedLength).arg(storedLength);
		} else if (compression != 0u) {
			lumpLines << QStringLiteral("%1 (%2 bytes, codec #%3: %4 stored)").arg(label).arg(uncompressedLength).arg(compression).arg(storedLength);
		} else {
			lumpLines << QStringLiteral("%1 (%2 bytes)").arg(label).arg(uncompressedLength);
		}
	}

	auto readLumpBytes = [&](const QString& lumpName, QByteArray* payload) -> bool {
		const auto it = lumpTable.constFind(lumpName);
		if (it == lumpTable.constEnd()) { return false; }
		const RelightLumpInfo& info = it.value();
		const quint32 compression = info.flags & kRelightCompressionMask;
		if (compression != 0u && compression != kRelightCompressionZlib) { return false; }
		if (info.offset + info.storedLength > static_cast<quint64>(bytes.size())) {
			return false;
		}
		const QByteArray raw = bytes.mid(static_cast<qsizetype>(info.offset), static_cast<qsizetype>(info.storedLength));
		QByteArray decoded;
		if (compression == kRelightCompressionZlib) {
			const InflateResult inflated = inflateZlib(raw, static_cast<qint64>(info.uncompressedLength));
			if (!inflated.ok || static_cast<quint64>(inflated.data.size()) != info.uncompressedLength) {
				return false;
			}
			decoded = inflated.data;
		} else {
			decoded = raw;
		}
		if (crc32Bytes(decoded) != info.payloadCrc32) {
			return false;
		}
		*payload = std::move(decoded);
		return true;
	};

	QStringList flagLabels;
	if (flags & (1ULL << 0)) { flagLabels << QStringLiteral("lightmaps"); }
	if (flags & (1ULL << 1)) { flagLabels << QStringLiteral("hdr-e5bgr9"); }
	if (flags & (1ULL << 2)) { flagLabels << QStringLiteral("deluxemaps"); }
	if (flags & (1ULL << 3)) { flagLabels << QStringLiteral("lightgrid"); }
	if (flags & (1ULL << 4)) { flagLabels << QStringLiteral("decoupled-lm"); }
	if (flags & (1ULL << 5)) { flagLabels << QStringLiteral("vertex-light"); }
	if (flags & (1ULL << 6)) { flagLabels << QStringLiteral("normals"); }
	if (flags & (1ULL << 7)) { flagLabels << QStringLiteral("preserved-styles"); }
	if (flags & (1ULL << 8)) { flagLabels << QStringLiteral("entity-lighting"); }
	if (flags & (1ULL << 9)) { flagLabels << QStringLiteral("lightstyles"); }
	if (flags & (1ULL << 10)) { flagLabels << QStringLiteral("hdr-lightgrid"); }
	if (flags & (1ULL << 11)) { flagLabels << QStringLiteral("entity-only-lights"); }
	if (flags & (1ULL << 12)) { flagLabels << QStringLiteral("color-pipeline"); }
	if (flags & (1ULL << 13)) { flagLabels << QStringLiteral("atmosphere"); }
	if (flags & (1ULL << 14)) { flagLabels << QStringLiteral("surface-materials"); }
	if (flags & (1ULL << 15)) { flagLabels << QStringLiteral("indirect-lightmaps"); }
	if (flags & (1ULL << 16)) { flagLabels << QStringLiteral("reflection-probes"); }
	if (flags & (1ULL << 17)) { flagLabels << QStringLiteral("metadata"); }
	if (flags & (1ULL << 18)) { flagLabels << QStringLiteral("compressed-lumps"); }

	QStringList extraDetailLines;
	QByteArray lumpData;
	if (readLumpBytes(QStringLiteral("ENTITY_LIGHTS"), &lumpData)) {
		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(lumpData, &err);
		if (err.error == QJsonParseError::NoError && doc.isObject()) {
			const QJsonObject root = doc.object();
			const qsizetype lightsCount = root.value(QStringLiteral("lights")).toArray().size();
			const qsizetype modelsCount = root.value(QStringLiteral("models")).toArray().size();
			const qsizetype helpersCount = root.value(QStringLiteral("entities")).toArray().size();
			extraDetailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Entity lighting overrides: %1 light(s), %2 inline model(s), %3 helper entity/entities")
				.arg(lightsCount).arg(modelsCount).arg(helpersCount);
		}
	}
	if (readLumpBytes(QStringLiteral("LIGHTSTYLES"), &lumpData)) {
		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(lumpData, &err);
		if (err.error == QJsonParseError::NoError && doc.isObject()) {
			const qsizetype styleCount = doc.object().value(QStringLiteral("styles")).toArray().size();
			extraDetailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Lightstyle overrides: %1 style entry/entries").arg(styleCount);
		}
	}
	if (readLumpBytes(QStringLiteral("COLOR_PIPELINE"), &lumpData)) {
		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(lumpData, &err);
		if (err.error == QJsonParseError::NoError && doc.isObject()) {
			const QJsonObject root = doc.object();
			extraDetailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Colour pipeline: %1, overbright %2x, tonemap %3")
				.arg(root.value(QStringLiteral("colorspace")).toString(QStringLiteral("linear")))
				.arg(root.value(QStringLiteral("overbright_scale")).toDouble(1.0), 0, 'g', 3)
				.arg(root.value(QStringLiteral("sdr_tonemap")).toString(QStringLiteral("clamp")));
		}
	}
	if (readLumpBytes(QStringLiteral("ATMOSPHERE"), &lumpData)) {
		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(lumpData, &err);
		if (err.error == QJsonParseError::NoError && doc.isObject()) {
			const QJsonObject root = doc.object();
			QStringList parts;
			if (root.value(QStringLiteral("sky")).isObject()) { parts << QStringLiteral("sky"); }
			if (root.value(QStringLiteral("fog")).isObject()) { parts << QStringLiteral("fog"); }
			if (root.value(QStringLiteral("liquid_fog")).isObject()) { parts << QStringLiteral("liquid-fog"); }
			if (root.value(QStringLiteral("fog_volumes")).isArray() && !root.value(QStringLiteral("fog_volumes")).toArray().isEmpty()) { parts << QStringLiteral("fog-volumes"); }
			if (root.value(QStringLiteral("post_process")).isObject()) { parts << QStringLiteral("post-process"); }
			extraDetailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Atmosphere overrides: %1")
				.arg(parts.isEmpty() ? QStringLiteral("present") : parts.join(QStringLiteral(", ")));
		}
	}
	if (readLumpBytes(QStringLiteral("SURFACE_MATERIALS"), &lumpData)) {
		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(lumpData, &err);
		if (err.error == QJsonParseError::NoError && doc.isObject()) {
			const QJsonObject root = doc.object();
			extraDetailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Surface materials: %1 material(s), %2 mover rule(s)")
				.arg(root.value(QStringLiteral("materials")).toArray().size())
				.arg(root.value(QStringLiteral("movers")).toArray().size());
		}
	}
	if (readLumpBytes(QStringLiteral("REFLECTION_PROBES"), &lumpData)) {
		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(lumpData, &err);
		if (err.error == QJsonParseError::NoError && doc.isObject()) {
			extraDetailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Reflection probes: %1 probe(s)")
				.arg(doc.object().value(QStringLiteral("probes")).toArray().size());
		}
	}
	if (readLumpBytes(QStringLiteral("METADATA"), &lumpData)) {
		QJsonParseError err{};
		const QJsonDocument doc = QJsonDocument::fromJson(lumpData, &err);
		if (err.error == QJsonParseError::NoError && doc.isObject()) {
			const QJsonObject root = doc.object();
			QStringList metaParts;
			if (!root.value(QStringLiteral("title")).toString().isEmpty()) {
				metaParts << root.value(QStringLiteral("title")).toString();
			}
			if (!root.value(QStringLiteral("variant")).toString().isEmpty()) {
				metaParts << QStringLiteral("variant=%1").arg(root.value(QStringLiteral("variant")).toString());
			}
			if (!root.value(QStringLiteral("author")).toString().isEmpty()) {
				metaParts << QStringLiteral("author=%1").arg(root.value(QStringLiteral("author")).toString());
			}
			if (!metaParts.isEmpty()) {
				extraDetailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Relight metadata: %1").arg(metaParts.join(QStringLiteral(", ")));
			}
		}
	}

	const QByteArray rawCreator = bytes.mid(160, 16);
	const qsizetype creatorNul = rawCreator.indexOf('\0');
	const QString creator = QString::fromLatin1(creatorNul >= 0 ? rawCreator.left(creatorNul) : rawCreator).trimmed();
	const QString bspSha = QString::fromLatin1(bytes.mid(96, 32).toHex());
	const QString geomSha = QString::fromLatin1(bytes.mid(128, 32).toHex());
	const QString familyLabel = relightFamilyDisplayName(bspFamily);

	out.recognized = true;
	out.formatId = QStringLiteral("relight");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "External Relight Override (RLIT)");
	out.title = out.formatName;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "RLIT v%1.%2 for %3, %4 lumps, %5 faces")
		.arg(versionMajor)
		.arg(versionMinor)
		.arg(familyLabel)
		.arg(numLumps)
		.arg(faceCount);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Container: RLIT v%1.%2 (min reader v%3.%4, header %5 B, entry %6 B, CRC32 0x%7)")
		.arg(versionMajor).arg(versionMinor).arg(minReaderMajor).arg(minReaderMinor)
		.arg(headerSize).arg(lumpEntrySize).arg(QString::number(headerCrc32, 16).rightJustified(8, QLatin1Char('0')));
	if (!creator.isEmpty()) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Creator: %1").arg(creator);
	}
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Target BSP family: %1 (version %2, %3 bytes)")
		.arg(familyLabel).arg(bspVersion).arg(bspFileSize);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Geometry counts: %1 faces, %2 vertices, %3 models")
		.arg(faceCount).arg(vertexCount).arg(modelCount);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Target BSP MD4: 0x%1")
		.arg(QString::number(md4, 16).rightJustified(8, QLatin1Char('0')));
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Target BSP SHA-256: %1").arg(bspSha);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Geometry SHA-256: %1").arg(geomSha);
	if (requiredFeatures != 0ULL) {
		QStringList reqLabels;
		if (requiredFeatures & kRelightReqZlib) { reqLabels << QStringLiteral("zlib"); }
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Required features: %1").arg(reqLabels.join(QStringLiteral(", ")));
	}
	if (!flagLabels.isEmpty()) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Features: %1").arg(flagLabels.join(QStringLiteral(", ")));
	}
	for (const QString& line : extraDetailLines) {
		out.detailLines << line;
	}
	if (!lumpLines.isEmpty()) {
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Lumps (%1): %2").arg(numLumps).arg(lumpLines.join(QStringLiteral(", ")));
	}
	return out;
}

IdTechAssetInspection inspectSevenZipArchive(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	static const QByteArray kSig = QByteArray::fromHex("377abcaf271c");
	if (bytes.size() < 32 || !bytes.startsWith(kSig)) { return out; }
	const int major = static_cast<quint8>(bytes[6]);
	const int minor = static_cast<quint8>(bytes[7]);
	quint32 startCrc = 0;
	readU32Le(bytes, 8, &startCrc);
	const quint64 nextOff = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 12));
	const quint64 nextSize = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 20));
	quint32 nextCrc = 0;
	readU32Le(bytes, 28, &nextCrc);
	out.recognized = true;
	out.formatId = QStringLiteral("pk7");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "7-Zip / ZDoom PK7 Archive");
	out.title = out.formatName;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "7-Zip v%1.%2 archive (header at +%3, %4 B)")
		.arg(major).arg(minor).arg(nextOff + 32u).arg(nextSize);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: 7z / PK7 container v%1.%2").arg(major).arg(minor);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Start header CRC32: 0x%1").arg(startCrc, 8, 16, QLatin1Char('0'));
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Next header offset: %1 (%2 bytes, CRC 0x%3)")
		.arg(nextOff + 32u).arg(nextSize).arg(nextCrc, 8, 16, QLatin1Char('0'));
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Note: LZMA/7z extraction requires an external 7-Zip tool; SlopStudio inspects container headers without bundling LZMA.");
	return out;
}

IdTechAssetInspection inspectAviOrOgv(const QString& ext, const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (bytes.size() >= 64 && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "AVI ") {
		quint32 microSecPerFrame = 0, totalFrames = 0, streams = 0, width = 0, height = 0;
		const qsizetype avih = bytes.indexOf("avih");
		if (avih >= 12 && avih + 48 <= bytes.size()) {
			readU32Le(bytes, int(avih + 8), &microSecPerFrame);
			readU32Le(bytes, int(avih + 24), &totalFrames);
			readU32Le(bytes, int(avih + 32), &streams);
			readU32Le(bytes, int(avih + 40), &width);
			readU32Le(bytes, int(avih + 44), &height);
		}
		const double fps = microSecPerFrame > 0 ? (1000000.0 / double(microSecPerFrame)) : 0.0;
		out.recognized = true;
		out.formatId = QStringLiteral("avi");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "RIFF AVI Video Container");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "AVI video, %1 x %2, %3 frame(s), %4 fps")
			.arg(width).arg(height).arg(totalFrames).arg(fps, 0, 'f', 2);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: RIFF AVI");
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Dimensions: %1 x %2 px").arg(width).arg(height);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Frames: %1 (%2 fps) · Streams: %3").arg(totalFrames).arg(fps, 0, 'f', 2).arg(streams);
		return out;
	}
	if ((ext == QStringLiteral("ogv") || ext == QStringLiteral("ogg")) && bytes.size() >= 70 && bytes.startsWith("OggS")) {
		const qsizetype th = bytes.indexOf(QByteArray("\x80theora", 7));
		if (th >= 0 && th + 42 <= bytes.size()) {
			const int vmaj = static_cast<quint8>(bytes[th + 7]);
			const int vmin = static_cast<quint8>(bytes[th + 8]);
			const int vrev = static_cast<quint8>(bytes[th + 9]);
			const int mbW = int(qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + th + 10))) * 16;
			const int mbH = int(qFromBigEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + th + 12))) * 16;
			const quint32 fpsNum = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + th + 22));
			const quint32 fpsDen = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + th + 26));
			const double fps = fpsDen > 0 ? double(fpsNum) / double(fpsDen) : 0.0;
			out.recognized = true;
			out.formatId = QStringLiteral("ogv");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Ogg Theora Video (OGV)");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Ogg Theora v%1.%2.%3, %4 x %5, %6 fps")
				.arg(vmaj).arg(vmin).arg(vrev).arg(mbW).arg(mbH).arg(fps, 0, 'f', 2);
			out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: Ogg Theora video v%1.%2.%3").arg(vmaj).arg(vmin).arg(vrev);
			out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Coded frame: %1 x %2 px · %3 fps").arg(mbW).arg(mbH).arg(fps, 0, 'f', 2);
			return out;
		}
	}
	return out;
}

IdTechAssetInspection inspectOplMusic(const QString& ext, const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (bytes.size() >= 16 && bytes.startsWith("DBRAWOPL")) {
		quint16 verMaj = 0, verMin = 0;
		readU16Le(bytes, 8, &verMaj);
		readU16Le(bytes, 10, &verMin);
		quint32 lenPairs = 0, lenMs = 0;
		if (verMaj == 2 && bytes.size() >= 24) {
			readU32Le(bytes, 12, &lenPairs);
			readU32Le(bytes, 16, &lenMs);
		} else if (bytes.size() >= 16) {
			readU32Le(bytes, 12, &lenMs);
		}
		out.recognized = true;
		out.formatId = QStringLiteral("dro");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "DOSBox Raw OPL Music (DRO)");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "DOSBox DRO v%1.%2, %3 ms").arg(verMaj).arg(verMin).arg(lenMs);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: DOSBox Raw OPL v%1.%2").arg(verMaj).arg(verMin);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Duration: %1 ms · Command pairs: %2").arg(lenMs).arg(lenPairs);
		return out;
	}
	if ((ext == QStringLiteral("imf") || ext == QStringLiteral("wlf")) && bytes.size() >= 8) {
		quint16 type1Len = 0;
		readU16Le(bytes, 0, &type1Len);
		const bool type1 = type1Len > 0 && (2 + int(type1Len) <= bytes.size()) && (type1Len % 4 == 0);
		const int dataStart = type1 ? 2 : 0;
		const int dataBytes = type1 ? int(type1Len) : static_cast<int>(bytes.size() - (bytes.size() % 4));
		const int events = dataBytes / 4;
		quint64 totalTicks = 0;
		for (int off = dataStart; off + 4 <= dataStart + dataBytes; off += 4) {
			quint16 delay = 0;
			readU16Le(bytes, off + 2, &delay);
			totalTicks += delay;
		}
		const int rateHz = (ext == QStringLiteral("wlf")) ? 700 : 560;
		const double seconds = double(totalTicks) / double(rateHz);
		out.recognized = true;
		out.formatId = QStringLiteral("imf");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "id Software OPL2 Music (IMF/WLF)");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "IMF Type-%1, %2 OPL commands, %3 s @ %4 Hz")
			.arg(type1 ? 1 : 0).arg(events).arg(seconds, 0, 'f', 2).arg(rateHz);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: id Software IMF/WLF (Type-%1, %2 Hz)").arg(type1 ? 1 : 0).arg(rateHz);
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "OPL2 register writes: %1 · Total ticks: %2 (%3 s)").arg(events).arg(totalTicks).arg(seconds, 0, 'f', 2);
		return out;
	}
	return out;
}

IdTechAssetInspection inspectDeHackEd(const QString& upperName, const QString& ext, const QByteArray& bytes)
{
	IdTechAssetInspection out;
	const bool matchPath = ext == QStringLiteral("deh") || ext == QStringLiteral("bex") || upperName == QStringLiteral("DEHACKED");
	if (!matchPath && !bytes.startsWith("Patch File for DeHackEd")) { return out; }
	const QString text = QString::fromLatin1(bytes.left(std::min<qsizetype>(bytes.size(), 262144)));
	int things = 0, frames = 0, weapons = 0, texts = 0, bexSections = 0;
	for (const QString& rawLine : text.split(QLatin1Char('\n'))) {
		const QString line = rawLine.trimmed();
		if (line.startsWith(QStringLiteral("Thing "), Qt::CaseInsensitive)) { ++things; }
		else if (line.startsWith(QStringLiteral("Frame "), Qt::CaseInsensitive)) { ++frames; }
		else if (line.startsWith(QStringLiteral("Weapon "), Qt::CaseInsensitive)) { ++weapons; }
		else if (line.startsWith(QStringLiteral("Text "), Qt::CaseInsensitive)) { ++texts; }
		else if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) { ++bexSections; }
	}
	out.recognized = true;
	out.formatId = (ext == QStringLiteral("bex") || bexSections > 0) ? QStringLiteral("bex") : QStringLiteral("deh");
	out.formatName = (bexSections > 0 || ext == QStringLiteral("bex"))
		? QCoreApplication::translate("SlopStudioIdTechAssets", "Boom Extended DeHackEd Patch (BEX)")
		: QCoreApplication::translate("SlopStudioIdTechAssets", "Doom DeHackEd Patch (DEH)");
	out.title = out.formatName;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "DeHackEd patch: %1 Thing(s), %2 Frame(s), %3 Weapon(s), %4 Text(s)")
		.arg(things).arg(frames).arg(weapons).arg(texts);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: %1").arg(out.formatName);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Modified Things: %1 · Frames: %2 · Weapons: %3 · Text blocks: %4 · BEX sections: %5")
		.arg(things).arg(frames).arg(weapons).arg(texts).arg(bexSections);
	return out;
}

IdTechAssetInspection inspectIdTech4Cm(const QByteArray& bytes)
{
	IdTechAssetInspection out;
	if (!bytes.startsWith("CM \"")) { return out; }
	const QString text = QString::fromLatin1(bytes.left(std::min<qsizetype>(bytes.size(), 262144)));
	const int models = static_cast<int>(text.count(QRegularExpression(QStringLiteral(R"(\bcollisionModel\s+\")"))));
	const int brushes = static_cast<int>(text.count(QRegularExpression(QStringLiteral(R"(\bbrushes\s*\{)"))));
	const int polygons = static_cast<int>(text.count(QRegularExpression(QStringLiteral(R"(\bpolygons\s*\{)"))));
	out.recognized = true;
	out.formatId = QStringLiteral("cm");
	out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 Collision Model (CM)");
	out.title = out.formatName;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 collision model, %1 model(s), %2 polygon block(s), %3 brush block(s)")
		.arg(models).arg(polygons).arg(brushes);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: idTech4 CM text collision model");
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Collision models: %1").arg(models);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Polygon blocks: %1, Brush blocks: %2").arg(polygons).arg(brushes);
	return out;
}

} // namespace

bool isEndoomPath(const QString& virtualPath)
{
	const QString base = QFileInfo(virtualPath).fileName().toUpper();
	return base == QStringLiteral("ENDOOM") || base == QStringLiteral("ENDTEXT")
		|| base == QStringLiteral("ENDSTRF") || base == QStringLiteral("LOADING")
		|| base == QStringLiteral("ENDBETA") || base == QStringLiteral("ENDOOM.LMP")
		|| base == QStringLiteral("ENDTEXT.LMP");
}

QImage renderEndoomImage(const QByteArray& bytes, QString* plainText)
{
	if (bytes.size() < 4000) {
		return {};
	}
	// Classic CGA/VGA 16-color text-mode palette.
	static constexpr QRgb kVgaPalette[16] = {
		qRgb(0x00, 0x00, 0x00), qRgb(0x00, 0x00, 0xAA), qRgb(0x00, 0xAA, 0x00), qRgb(0x00, 0xAA, 0xAA),
		qRgb(0xAA, 0x00, 0x00), qRgb(0xAA, 0x00, 0xAA), qRgb(0xAA, 0x55, 0x00), qRgb(0xAA, 0xAA, 0xAA),
		qRgb(0x55, 0x55, 0x55), qRgb(0x55, 0x55, 0xFF), qRgb(0x55, 0xFF, 0x55), qRgb(0x55, 0xFF, 0xFF),
		qRgb(0xFF, 0x55, 0x55), qRgb(0xFF, 0x55, 0xFF), qRgb(0xFF, 0xFF, 0x55), qRgb(0xFF, 0xFF, 0xFF),
	};

	QImage image(80 * 8, 25 * 16, QImage::Format_RGB32);
	QStringList lines;
	lines.reserve(25);

	for (int row = 0; row < 25; ++row) {
		QString textRow;
		textRow.reserve(80);
		for (int col = 0; col < 80; ++col) {
			const int cellOff = (row * 80 + col) * 2;
			const quint8 ch = static_cast<quint8>(bytes.at(cellOff));
			const quint8 attr = static_cast<quint8>(bytes.at(cellOff + 1));
			const QRgb fg = kVgaPalette[attr & 0x0Fu];
			const QRgb bg = kVgaPalette[(attr >> 4) & 0x07u];
			textRow.append((ch >= 32 && ch < 127) ? QChar(ch) : QLatin1Char(' '));

			const auto bitmap = endoomGlyphRows(ch);
			for (int py = 0; py < 8; ++py) {
				const quint8 mask = bitmap[static_cast<size_t>(py)];
				auto* scan0 = reinterpret_cast<QRgb*>(image.scanLine(row * 16 + py * 2));
				auto* scan1 = reinterpret_cast<QRgb*>(image.scanLine(row * 16 + py * 2 + 1));
				for (int px = 0; px < 8; ++px) {
					const QRgb c = ((mask & (0x80u >> px)) != 0) ? fg : bg;
					scan0[col * 8 + px] = c;
					scan1[col * 8 + px] = c;
				}
			}
		}
		lines << textRow;
	}
	if (plainText) {
		*plainText = lines.join(QLatin1Char('\n'));
	}
	return image;
}

bool isKnownIdTechBinaryAssetPath(const QString& virtualPath)
{
	const QFileInfo fi(virtualPath);
	const QString ext = fi.suffix().toLower();
	const QString name = fi.fileName().toUpper();
	if (isEndoomPath(virtualPath) || name == QStringLiteral("BEHAVIOR") || name == QStringLiteral("PNAMES")
		|| name == QStringLiteral("TEXTURE1") || name == QStringLiteral("TEXTURE2")
		|| name == QStringLiteral("GENMIDI") || name == QStringLiteral("ANIMATED")
		|| name == QStringLiteral("SWITCHES") || name == QStringLiteral("BLOCKMAP")
		|| name == QStringLiteral("REJECT") || name == QStringLiteral("GL_VERT")
		|| name == QStringLiteral("GL_SEGS") || name == QStringLiteral("GL_SSECT")
		|| name == QStringLiteral("GL_NODES") || name == QStringLiteral("GL_PVS")
		|| name.startsWith(QStringLiteral("SCRIPT")) || name.startsWith(QStringLiteral("DEMO"))
		|| name == QStringLiteral("PROGS.DAT")
		|| name == QStringLiteral("CSPROGS.DAT") || name == QStringLiteral("MENU.DAT")
		|| name == QStringLiteral("QWPROGS.DAT")) {
		return true;
	}
	if (ext.startsWith(QStringLiteral("aas"))) {
		return true;
	}
	static const QStringList kExts {
		QStringLiteral("bk"), QStringLiteral("os"), QStringLiteral("crc"), QStringLiteral("dm2"),
		QStringLiteral("dem"), QStringLiteral("dm_66"), QStringLiteral("dm_67"), QStringLiteral("dm_68"),
		QStringLiteral("dm_73"), QStringLiteral("dm_84"), QStringLiteral("dm_91"),
		QStringLiteral("aas"), QStringLiteral("qvm"), QStringLiteral("tag"),
		QStringLiteral("skc"), QStringLiteral("ska"), QStringLiteral("o"),
		QStringLiteral("lit"), QStringLiteral("lux"), QStringLiteral("relight"), QStringLiteral("cm"), QStringLiteral("proc"),
		QStringLiteral("ibi"), QStringLiteral("bswf"), QStringLiteral("mega"), QStringLiteral("md5camera"),
		QStringLiteral("demo"), QStringLiteral("netdemo"), QStringLiteral("bik"), QStringLiteral("smk"),
		QStringLiteral("ghb"), QStringLiteral("sbm"), QStringLiteral("sam"),
		QStringLiteral("pk7"), QStringLiteral("ipk7"), QStringLiteral("7z"),
		QStringLiteral("avi"), QStringLiteral("ogv"), QStringLiteral("dro"), QStringLiteral("imf"), QStringLiteral("wlf"),
	};
	return kExts.contains(ext);
}

IdTechAssetInspection inspectIdTechAssetBytes(const QString& virtualPath, const QByteArray& bytes, quint64 totalBytes)
{
	if (bytes.isEmpty()) {
		return {};
	}
	const QFileInfo fi(virtualPath);
	const QString ext = fi.suffix().toLower();
	const QString upperName = fi.fileName().toUpper();
	const quint64 effectiveTotal = totalBytes > 0 ? totalBytes : static_cast<quint64>(bytes.size());
	auto finish = [&](IdTechAssetInspection res) {
		if (res.recognized && effectiveTotal > 0) {
			res.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Total bytes: %1").arg(effectiveTotal);
		}
		return res;
	};

	if ((isEndoomPath(virtualPath) && bytes.size() == 4000) || (upperName == QStringLiteral("ENDOOM") && bytes.size() >= 4000)) {
		QString text;
		const QImage img = renderEndoomImage(bytes, &text);
		IdTechAssetInspection out;
		out.recognized = true;
		out.formatId = QStringLiteral("endoom");
		out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom ENDOOM VGA Text Screen");
		out.title = out.formatName;
		out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom 80x25 16-colour VGA text screen (4000 bytes)");
		out.previewImage = img;
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: 80x25 CP437 VGA text-mode buffer (2 bytes/cell)");
		out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Rendered preview: %1 x %2 px").arg(img.width()).arg(img.height());
		const QStringList rows = text.split(QLatin1Char('\n'));
		for (const QString& row : rows) {
			if (!row.trimmed().isEmpty()) {
				out.detailLines << row.trimmed();
				if (out.detailLines.size() >= 14) { break; }
			}
		}
		return finish(out);
	}

	if (ext == QStringLiteral("proc") || looksLikeIdTech4Proc(bytes)) {
		const IdTech4ProcDocument proc = parseIdTech4ProcBytes(bytes);
		if (proc.valid) {
			IdTechAssetInspection out;
			out.recognized = true;
			out.formatId = QStringLiteral("proc");
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "idTech4 Precompiled Map (PROC)");
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "%1, %2 model(s), %3 surfaces, %4 portals")
				.arg(proc.headerToken).arg(proc.models.size())
				.arg(proc.totalSurfaceCount).arg(proc.portalCount);
			out.detailLines = proc.detailLines;
			return finish(out);
		}
	}

	if (ext == QStringLiteral("cm") || bytes.startsWith("CM \"")) {
		const auto res = inspectIdTech4Cm(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("crc") || (bytes.size() >= 16 && bytes.startsWith(QByteArrayView("\xCC\x00\xCC\x00", 4)))) {
		const auto res = inspectCrc(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("bk") || bytes.startsWith("BOOK")) {
		const auto res = inspectBk(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext.startsWith(QStringLiteral("aas")) || bytes.startsWith("EAAS") || bytes.startsWith("DewmAAS")) {
		const auto res = inspectAas(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("qvm") || (bytes.size() >= 32 && (bytes.startsWith("\x44\x14\x72\x12") || bytes.startsWith("\x45\x14\x72\x12")))) {
		const auto res = inspectQvm(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("tag") || bytes.startsWith("TAG1")) {
		const auto res = inspectTag(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("skc") || ext == QStringLiteral("ska") || bytes.startsWith("SKAN")) {
		const auto res = inspectSkan(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("os")) {
		const auto res = inspectHeretic2Os(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("dm2")) {
		const auto res = inspectDm2(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("dem") || bytes.startsWith(QByteArrayView("HLDEMO\0\0", 8))) {
		const auto res = inspectQuakeDem(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext.startsWith(QStringLiteral("dm_")) && ext.size() >= 5) {
		const auto res = inspectQ3Demo(bytes, ext);
		if (res.recognized) { return finish(res); }
	}
	if (upperName == QStringLiteral("PROGS.DAT") || upperName == QStringLiteral("CSPROGS.DAT")
		|| upperName == QStringLiteral("MENU.DAT") || upperName == QStringLiteral("QWPROGS.DAT")) {
		const auto res = inspectProgsDat(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (upperName == QStringLiteral("BEHAVIOR") || ext == QStringLiteral("o")
		|| bytes.startsWith(QByteArray("ACS\0", 4)) || bytes.startsWith("ACSE") || bytes.startsWith("ACSe")) {
		const auto res = inspectAcsBehavior(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (upperName == QStringLiteral("PNAMES") || upperName == QStringLiteral("TEXTURE1")
		|| upperName == QStringLiteral("TEXTURE2") || upperName == QStringLiteral("GENMIDI")
		|| upperName == QStringLiteral("ANIMATED") || upperName == QStringLiteral("SWITCHES")
		|| upperName == QStringLiteral("BLOCKMAP") || upperName == QStringLiteral("REJECT")
		|| upperName == QStringLiteral("GL_VERT") || upperName == QStringLiteral("GL_SEGS")
		|| upperName == QStringLiteral("GL_SSECT") || upperName == QStringLiteral("GL_NODES")
		|| upperName == QStringLiteral("GL_PVS") || upperName.startsWith(QStringLiteral("SCRIPT"))
		|| bytes.startsWith("#OPL_II#")) {
		const auto res = inspectDoomTables(upperName, bytes);
		if (res.recognized) { return finish(res); }
	}
	if (upperName.startsWith(QStringLiteral("DEMO")) || (ext == QStringLiteral("lmp") && bytes.size() >= 14 && bytes.contains('\x80'))) {
		const auto res = inspectDoomDemo(upperName, bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("ibi") || bytes.startsWith(QByteArrayView("IBI\0", 4))) {
		const auto res = inspectIcarusIbi(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("bik") || ext == QStringLiteral("smk") || bytes.startsWith("BIK") || bytes.startsWith("KB2") || bytes.startsWith("SMK2") || bytes.startsWith("SMK4")) {
		const auto res = inspectBinkOrSmacker(bytes);
		if (res.recognized) { return finish(res); }
	}
	{
		const auto res = inspectIdTech4Extras(ext, bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("relight") || bytes.startsWith("RLIT")) {
		const auto res = inspectRelight(bytes, effectiveTotal);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("lit") || ext == QStringLiteral("lux") || bytes.startsWith("QLIT") || bytes.startsWith("QLUX")) {
		const auto res = inspectLitOrLux(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("pk7") || ext == QStringLiteral("ipk7") || ext == QStringLiteral("7z") || bytes.startsWith(QByteArray::fromHex("377abcaf271c"))) {
		const auto res = inspectSevenZipArchive(bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("avi") || ext == QStringLiteral("ogv") || (bytes.startsWith("RIFF") && bytes.mid(8, 4) == "AVI ")) {
		const auto res = inspectAviOrOgv(ext, bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("dro") || ext == QStringLiteral("imf") || ext == QStringLiteral("wlf") || bytes.startsWith("DBRAWOPL")) {
		const auto res = inspectOplMusic(ext, bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("deh") || ext == QStringLiteral("bex") || upperName == QStringLiteral("DEHACKED") || bytes.startsWith("Patch File for DeHackEd")) {
		const auto res = inspectDeHackEd(upperName, ext, bytes);
		if (res.recognized) { return finish(res); }
	}
	return {};
}

} // namespace slopstudio
