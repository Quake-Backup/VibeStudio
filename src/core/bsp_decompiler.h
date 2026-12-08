#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace slopstudio {

// Standalone best-effort BSP -> .map decompiler covering Quake (BSP29/BSP2/2PSB),
// Half-Life (BSP30), Quake II (IBSP38/QBSP/SiN IBSP41), Quake III (IBSP46/47,
// RBSP, FBSP), and Ritual FAKK/EF2 entity recovery.
// Decompilation conventions follow ericw-tools bsputil --decompile and
// NetRadiant-Custom/q3map2 -convert (GPL); see docs/CREDITS.md.
enum class BspDecompileMode {
	Best,         // Brush planes (Q2/Q3) or extruded faces (Q1/HL) + entities
	GeometryOnly, // World geometry without point entities
	EntitiesOnly, // Entity lump only
	Hull,         // Bounding-box hull brushes per model + entities
};

struct BspDecompileOptions {
	BspDecompileMode mode = BspDecompileMode::Best;
	double faceExtrudeThickness = 4.0; // Used when reconstructing faces without brush lumps (Q1/HL)
	int maxBrushes = 65536;
};

struct BspDecompileResult {
	bool succeeded = false;
	QString formatId;
	QString mapText;
	int entityCount = 0;
	int brushCount = 0;
	int modelCount = 0;
	QStringList warnings;
	QString error;
};

QString bspDecompileModeId(BspDecompileMode mode);
bool parseBspDecompileMode(const QString& text, BspDecompileMode* mode);

BspDecompileResult decompileBspBytes(const QByteArray& bytes, const BspDecompileOptions& options = {});
BspDecompileResult decompileBspFile(const QString& path, const BspDecompileOptions& options = {});

} // namespace slopstudio
