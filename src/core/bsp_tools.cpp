// SPDX-License-Identifier: GPL-3.0-only
// BSP entity extraction/patching and Quake/Half-Life embedded miptex extraction.
// Derived from public idTech 1-3 BSP specifications and ericw-tools bsputil
// conventions (see docs/CREDITS.md).
#include "core/bsp_tools.h"

#include "core/bsp_inspect.h"

#include <QCoreApplication>
#include <QtEndian>

#include <algorithm>
#include <cstring>

namespace slopstudio {
namespace {

bool rangeOk(const QByteArray& bytes, qint64 offset, qint64 length)
{
	return offset >= 0 && length >= 0 && offset <= bytes.size() && length <= bytes.size() - offset;
}

quint32 u32(const QByteArray& bytes, qint64 offset)
{
	return qFromLittleEndian<quint32>(bytes.constData() + offset);
}

qint32 i32(const QByteArray& bytes, qint64 offset)
{
	return qint32(u32(bytes, offset));
}

quint16 u16(const QByteArray& bytes, qint64 offset)
{
	return qFromLittleEndian<quint16>(bytes.constData() + offset);
}

qint64 lumpTableOffsetForBsp(const QByteArray& bytes, const BspInspection& info)
{
	if (info.family == BspFamily::Quake) {
		return 4;
	}
	const QByteArray ident = bytes.left(4);
	if ((ident == "FAKK" && info.version >= 42) || ident == "EF2!" || ident == "2015") {
		return 12;
	}
	return 8;
}

const BspLumpInfo* findLumpByName(const BspInspection& info, const QString& name)
{
	for (const BspLumpInfo& lump : info.lumps) {
		if (lump.name.compare(name, Qt::CaseInsensitive) == 0) {
			return &lump;
		}
	}
	return nullptr;
}

QString readFixedName(const QByteArray& bytes, qint64 off, qint64 maxLen)
{
	QByteArray out;
	for (qint64 i = 0; i < maxLen && rangeOk(bytes, off + i, 1); ++i) {
		const char c = bytes.at(qsizetype(off + i));
		if (c == '\0') { break; }
		out.append(c);
	}
	return QString::fromLatin1(out).trimmed();
}

} // namespace

bool extractBspEntities(const QByteArray& bspBytes, QString* entitiesTextOut, QString* error)
{
	if (error) { error->clear(); }
	if (entitiesTextOut) { entitiesTextOut->clear(); }
	const BspInspection info = inspectBspBytes(QStringLiteral("<memory>.bsp"), bspBytes);
	if (!info.valid) {
		if (error) {
			*error = info.error.isEmpty()
				? QCoreApplication::translate("SlopStudioBspTools", "Unable to inspect BSP header.")
				: info.error;
		}
		return false;
	}
	const BspLumpInfo* entLump = findLumpByName(info, QStringLiteral("entities"));
	if (!entLump || !entLump->withinFile) {
		if (error) { *error = QCoreApplication::translate("SlopStudioBspTools", "The BSP does not have a valid entities lump."); }
		return false;
	}
	if (!rangeOk(bspBytes, entLump->offset, entLump->length)) {
		if (error) { *error = QCoreApplication::translate("SlopStudioBspTools", "The BSP entities lump extends past end of file."); }
		return false;
	}
	QByteArray raw = bspBytes.mid(qsizetype(entLump->offset), qsizetype(entLump->length));
	while (!raw.isEmpty() && raw.endsWith('\0')) {
		raw.chop(1);
	}
	if (entitiesTextOut) {
		*entitiesTextOut = QString::fromUtf8(raw);
	}
	return true;
}

bool patchBspEntities(const QByteArray& bspBytes, const QString& newEntitiesText, QByteArray* patchedOut, QString* error)
{
	if (error) { error->clear(); }
	if (patchedOut) { patchedOut->clear(); }
	const BspInspection info = inspectBspBytes(QStringLiteral("<memory>.bsp"), bspBytes);
	if (!info.valid) {
		if (error) {
			*error = info.error.isEmpty()
				? QCoreApplication::translate("SlopStudioBspTools", "Unable to inspect BSP header.")
				: info.error;
		}
		return false;
	}
	const BspLumpInfo* entLump = findLumpByName(info, QStringLiteral("entities"));
	if (!entLump) {
		if (error) { *error = QCoreApplication::translate("SlopStudioBspTools", "The BSP layout has no entities lump."); }
		return false;
	}
	const qint64 tblOffset = lumpTableOffsetForBsp(bspBytes, info);
	const qint64 dirEntryOffset = tblOffset + qint64(entLump->index) * 8;
	if (!rangeOk(bspBytes, dirEntryOffset, 8)) {
		if (error) { *error = QCoreApplication::translate("SlopStudioBspTools", "Entities lump directory offset is out of range."); }
		return false;
	}

	QByteArray payload = newEntitiesText.toUtf8();
	if (!payload.endsWith('\0')) {
		payload.append('\0');
	}
	if (qint64(bspBytes.size()) + payload.size() + 8 > 0x7fffffffLL) {
		if (error) { *error = QCoreApplication::translate("SlopStudioBspTools", "Patched BSP would exceed the 2 GiB offset limit."); }
		return false;
	}

	// Append the replacement entity lump at a 4-byte-aligned offset at EOF so no
	// other lump offsets in the BSP need to shift.
	QByteArray patched = bspBytes;
	while ((patched.size() & 3) != 0) {
		patched.append('\0');
	}
	const quint32 newOffset = quint32(patched.size());
	const quint32 newLength = quint32(payload.size());
	patched.append(payload);
	while ((patched.size() & 3) != 0) {
		patched.append('\0');
	}

	qToLittleEndian<quint32>(newOffset, patched.data() + dirEntryOffset);
	qToLittleEndian<quint32>(newLength, patched.data() + dirEntryOffset + 4);

	const BspInspection check = inspectBspBytes(QStringLiteral("<patched>.bsp"), patched);
	if (!check.valid) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioBspTools", "Patched BSP failed validation: %1").arg(check.error);
		}
		return false;
	}
	if (patchedOut) {
		*patchedOut = std::move(patched);
	}
	return true;
}

bool extractBspEmbeddedTextures(const QByteArray& bspBytes, const IdTechPalette& fallbackPalette,
	QVector<BspExtractedTexture>* texturesOut, QString* error)
{
	if (error) { error->clear(); }
	if (texturesOut) { texturesOut->clear(); }
	const BspInspection info = inspectBspBytes(QStringLiteral("<memory>.bsp"), bspBytes);
	if (!info.valid) {
		if (error) {
			*error = info.error.isEmpty()
				? QCoreApplication::translate("SlopStudioBspTools", "Unable to inspect BSP header.")
				: info.error;
		}
		return false;
	}
	if (info.family != BspFamily::Quake) {
		if (error) {
			*error = QCoreApplication::translate(
				"SlopStudioBspTools",
				"Embedded miptex extraction applies to Quake (BSP29/BSP2/2PSB) and Half-Life (BSP30) maps; %1 references external texture files.")
				.arg(info.familyId);
		}
		return false;
	}
	const BspLumpInfo* texLump = findLumpByName(info, QStringLiteral("textures"));
	if (!texLump || !texLump->withinFile || texLump->length < 4 || !rangeOk(bspBytes, texLump->offset, texLump->length)) {
		if (error) { *error = QCoreApplication::translate("SlopStudioBspTools", "The BSP has no valid embedded textures lump."); }
		return false;
	}

	const bool isHalfLife = (info.version == 30);
	const IdTechPalette effectivePalette = fallbackPalette.isValid()
		? fallbackPalette
		: generatedIdTechPalette(QStringLiteral("quake"));

	const qint64 lumpStart = texLump->offset;
	const qint64 lumpEnd = texLump->offset + texLump->length;
	const qint32 numMiptex = i32(bspBytes, lumpStart);
	if (numMiptex <= 0 || numMiptex > 16384 || lumpStart + 4 + qint64(numMiptex) * 4 > lumpEnd) {
		if (error) { *error = QCoreApplication::translate("SlopStudioBspTools", "The BSP miptex directory header is invalid."); }
		return false;
	}

	QVector<BspExtractedTexture> results;
	results.reserve(numMiptex);

	for (int i = 0; i < numMiptex; ++i) {
		const qint32 relOff = i32(bspBytes, lumpStart + 4 + qint64(i) * 4);
		if (relOff < 0) {
			continue;
		}
		const qint64 mipStart = lumpStart + relOff;
		if (mipStart + 40 > lumpEnd) {
			continue;
		}
		const QString name = readFixedName(bspBytes, mipStart, 16);
		const quint32 w = u32(bspBytes, mipStart + 16);
		const quint32 h = u32(bspBytes, mipStart + 20);
		const quint32 ofs0 = u32(bspBytes, mipStart + 24);
		const quint32 ofs1 = u32(bspBytes, mipStart + 28);
		const quint32 ofs2 = u32(bspBytes, mipStart + 32);
		const quint32 ofs3 = u32(bspBytes, mipStart + 36);
		Q_UNUSED(ofs1);
		Q_UNUSED(ofs2);

		BspExtractedTexture tex;
		tex.name = name.isEmpty() ? QStringLiteral("tex_%1").arg(i) : name;
		tex.width = int(w);
		tex.height = int(h);

		if (w == 0 || h == 0 || w > 4096 || h > 4096) {
			continue;
		}
		if (ofs0 == 0) {
			tex.isExternalReference = true;
			results.append(std::move(tex));
			continue;
		}
		const qint64 mip0Bytes = qint64(w) * qint64(h);
		const qint64 mip3Bytes = std::max<qint64>(1, qint64(w / 8)) * std::max<qint64>(1, qint64(h / 8));
		if (mipStart + qint64(ofs0) + mip0Bytes > lumpEnd) {
			continue;
		}

		// Determine total miptex lump slice size and check for Half-Life WAD3 embedded palette.
		qint64 rawEnd = mipStart + qint64(ofs0) + mip0Bytes;
		if (ofs3 > 0 && mipStart + qint64(ofs3) + mip3Bytes <= lumpEnd) {
			rawEnd = std::max(rawEnd, mipStart + qint64(ofs3) + mip3Bytes);
		}

		IdTechPalette texPalette = effectivePalette;
		const bool blueTransparent = isHalfLife && tex.name.startsWith(QLatin1Char('{'));
		if (isHalfLife && rawEnd + 2 <= lumpEnd) {
			const quint16 palCount = u16(bspBytes, rawEnd);
			if (palCount > 0 && palCount <= 256 && rawEnd + 2 + qint64(palCount) * 3 <= lumpEnd) {
				texPalette.colors.fill(qRgb(0, 0, 0));
				for (int c = 0; c < int(palCount); ++c) {
					const qint64 pOff = rawEnd + 2 + qint64(c) * 3;
					texPalette.colors[c] = qRgb(
						quint8(bspBytes.at(qsizetype(pOff))),
						quint8(bspBytes.at(qsizetype(pOff + 1))),
						quint8(bspBytes.at(qsizetype(pOff + 2))));
				}
				texPalette.generated = false;
				tex.hasEmbeddedPalette = true;
				rawEnd += 2 + qint64(palCount) * 3;
			}
		}

		QImage img(int(w), int(h), QImage::Format_RGBA8888);
		const auto* pixels = reinterpret_cast<const uchar*>(bspBytes.constData() + mipStart + ofs0);
		for (int y = 0; y < int(h); ++y) {
			uchar* dst = img.scanLine(y);
			for (int x = 0; x < int(w); ++x) {
				const quint8 idx = pixels[y * int(w) + x];
				const QRgb rgb = texPalette.colors.at(idx);
				const bool transparent = (blueTransparent && idx == 255)
					|| (!isHalfLife && idx == 255 && tex.name.startsWith(QLatin1Char('{')));
				dst[x * 4 + 0] = uchar(qRed(rgb));
				dst[x * 4 + 1] = uchar(qGreen(rgb));
				dst[x * 4 + 2] = uchar(qBlue(rgb));
				dst[x * 4 + 3] = transparent ? 0 : 255;
			}
		}
		tex.image = std::move(img);
		tex.rawMiptexBytes = bspBytes.mid(qsizetype(mipStart), qsizetype(rawEnd - mipStart));
		results.append(std::move(tex));
	}

	if (texturesOut) {
		*texturesOut = std::move(results);
	}
	return true;
}

} // namespace slopstudio
