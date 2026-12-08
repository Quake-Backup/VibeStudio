#pragma once

#include "core/level_map.h"

#include <QByteArray>
#include <QString>

namespace slopstudio {

// Converts a Doom or Hexen binary map (already loaded into a LevelMapDocument,
// or read directly from a WAD archive) into Universal Doom Map Format (UDMF)
// TEXTMAP bytes following the UDMF 1.1 specification.
struct LevelUdmfConvertOptions {
	// Target UDMF namespace: "doom", "hexen", or "zdoom" (auto-selects "hexen"
	// for Hexen binary maps and "doom" for Doom binary maps when empty).
	QString targetNamespace;
};

QByteArray convertDoomMapToUdmfText(const LevelMapDocument& document, const LevelUdmfConvertOptions& options = {},
	QString* error = nullptr);

} // namespace slopstudio
