#include "core/idtech_assets.h"

#include "core/idtech4_proc.h"

#include <QColor>
#include <QCoreApplication>
#include <QFileInfo>
#include <QRegularExpression>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cstring>

namespace slopstudio {
namespace {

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
			out.recognized = true;
			out.formatId = upperName.toLower();
			out.formatName = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom Composite Texture Table (%1)").arg(upperName);
			out.title = out.formatName;
			out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "Doom %1 table, %2 composite texture(s)").arg(upperName).arg(count);
			out.detailLines << out.summary;
			for (int i = 0; i < std::min<int>(count, 12); ++i) {
				qint32 ofs = 0;
				readI32Le(bytes, 4 + i * 4, &ofs);
				if (ofs >= 0 && ofs + 22 <= bytes.size()) {
					const QString texName = fixedCString(bytes.constData() + ofs, 8);
					qint16 w = 0, h = 0, patchCount = 0;
					readI16Le(bytes, ofs + 12, &w);
					readI16Le(bytes, ofs + 14, &h);
					readI16Le(bytes, ofs + 20, &patchCount);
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
	const qint64 samples = (bytes.size() - 8) / 3;
	out.recognized = true;
	out.formatId = isLit ? QStringLiteral("lit") : QStringLiteral("lux");
	out.formatName = isLit
		? QCoreApplication::translate("SlopStudioIdTechAssets", "Quake Coloured Lightmap (LIT)")
		: QCoreApplication::translate("SlopStudioIdTechAssets", "Quake Deluxemap (LUX)");
	out.title = out.formatName;
	out.summary = QCoreApplication::translate("SlopStudioIdTechAssets", "%1 v%2, %3 RGB samples")
		.arg(isLit ? QStringLiteral("QLIT") : QStringLiteral("QLUX")).arg(version).arg(samples);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Format: %1 v%2").arg(out.formatName).arg(version);
	out.detailLines << QCoreApplication::translate("SlopStudioIdTechAssets", "Samples (3 bytes/luxel): %1").arg(samples);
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
		|| base == QStringLiteral("ENDSTRF") || base == QStringLiteral("ENDOOM.LMP")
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
		|| name == QStringLiteral("GENMIDI") || name == QStringLiteral("PROGS.DAT")
		|| name == QStringLiteral("CSPROGS.DAT") || name == QStringLiteral("MENU.DAT")
		|| name == QStringLiteral("QWPROGS.DAT")) {
		return true;
	}
	static const QStringList kExts {
		QStringLiteral("bk"), QStringLiteral("os"), QStringLiteral("crc"), QStringLiteral("dm2"),
		QStringLiteral("dem"), QStringLiteral("dm_66"), QStringLiteral("dm_67"), QStringLiteral("dm_68"),
		QStringLiteral("dm_73"), QStringLiteral("dm_84"), QStringLiteral("dm_91"),
		QStringLiteral("aas"), QStringLiteral("qvm"), QStringLiteral("tag"),
		QStringLiteral("skc"), QStringLiteral("ska"), QStringLiteral("o"),
		QStringLiteral("lit"), QStringLiteral("lux"), QStringLiteral("cm"), QStringLiteral("proc"),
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
	if (ext == QStringLiteral("aas") || bytes.startsWith("EAAS") || bytes.startsWith("DewmAAS")) {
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
		|| bytes.startsWith("#OPL_II#")) {
		const auto res = inspectDoomTables(upperName, bytes);
		if (res.recognized) { return finish(res); }
	}
	if (ext == QStringLiteral("lit") || ext == QStringLiteral("lux") || bytes.startsWith("QLIT") || bytes.startsWith("QLUX")) {
		const auto res = inspectLitOrLux(bytes);
		if (res.recognized) { return finish(res); }
	}
	return {};
}

} // namespace slopstudio
