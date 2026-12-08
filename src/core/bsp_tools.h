#pragma once

#include "core/idtech_image.h"

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVector>

namespace slopstudio {

// Standalone BSP entity lump extraction and copy-patching (works across all
// idTech 1-3 BSP variants recognised by inspectBspBytes: BSP29/30/BSP2/2PSB,
// Quake II IBSP38/QBSP/SiN IBSP41/SoF IBSP46, Quake III IBSP46/47/RBSP/FBSP,
// Call of Duty IBSP59, and Ritual FAKK/EF2/2015).
bool extractBspEntities(const QByteArray& bspBytes, QString* entitiesTextOut, QString* error = nullptr);
bool patchBspEntities(const QByteArray& bspBytes, const QString& newEntitiesText, QByteArray* patchedOut, QString* error = nullptr);

// Extracted embedded miptex texture from Quake (BSP29/BSP2/2PSB) or Half-Life (BSP30).
struct BspExtractedTexture {
	QString name;
	int width = 0;
	int height = 0;
	bool isExternalReference = false; // Half-Life WAD3 external texture (offsets[0] == 0)
	bool hasEmbeddedPalette = false;  // Half-Life BSP30 embedded 256-colour WAD3 palette
	QImage image;
	QByteArray rawMiptexBytes;        // Raw miptex_t + mips (+ HL palette tail) for WAD2/WAD3 packing
};

bool extractBspEmbeddedTextures(const QByteArray& bspBytes, const IdTechPalette& fallbackPalette,
	QVector<BspExtractedTexture>* texturesOut, QString* error = nullptr);

} // namespace slopstudio
