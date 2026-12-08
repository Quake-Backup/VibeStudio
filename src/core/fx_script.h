#pragma once

// Parsing, validation, serialization, system conversion and templates for
// idTech 3 and idTech 4 visual effects scripts:
// - Doom 3 FX (`fx/*.fx`)
// - Doom 3 Particles (`particles/*.prt`)
// - Quake 4 / OpenQ4 BSE (`effects/*.fx`)
// - Raven idTech 3 EFX (`effects/**/*.efx`: Jedi Knight II / Jedi Academy / SoF2)
// - Call of Duty idTech 3 EFX (`fx/**/*.efx`)
// - Later idTech 3 Particle Systems (`scripts/**/*.particle`: Tremulous / Unvanquished)

#include "core/fx_model.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

class PackageArchiveReader;

struct FxTemplate {
	QString id;
	FxSystem system = FxSystem::Doom3Fx;
	QString title;
	QString category;
	QString description;
	QString defaultName;
	QString scriptText;
};

// Detects which FX system a script belongs to from its path and text tokens.
[[nodiscard]] FxSystem detectFxSystem(const QString& text, const QString& sourcePath = QString());

// Parses all effect definitions in a script file. When `hint` is Unknown,
// detectFxSystem() chooses the parser automatically.
[[nodiscard]] FxDocument parseFxScript(const QString& text, const QString& sourcePath = QString(), FxSystem hint = FxSystem::Unknown);

// Validates a parsed FX definition, optionally checking referenced materials,
// models, sounds and sub-effects against an open package (or layered reader).
[[nodiscard]] QVector<FxDiagnostic> validateFxDefinition(const FxDefinition& definition, const PackageArchiveReader* package = nullptr);

// Serializes one FX definition back to idiomatic script text in its own system
// (or in `targetSystem` when converting between systems).
[[nodiscard]] QString serializeFxDefinition(const FxDefinition& definition, FxSystem targetSystem = FxSystem::Unknown);

// Replaces the span of `existing` inside `documentText` with the serialized
// `updated` definition, keeping surrounding comments and other effects intact.
// When `existing` has an empty span (e.g. a single-effect .efx file), returns
// the serialized definition directly.
[[nodiscard]] QString replaceFxDefinitionText(const QString& documentText, const FxDefinition& existing, const FxDefinition& updated);

// Appends a new effect block to `documentText` (or replaces for single-effect
// .efx files).
[[nodiscard]] QString appendFxDefinitionText(const QString& documentText, const FxDefinition& addition);

// Removes `existing` from `documentText`.
[[nodiscard]] QString removeFxDefinitionText(const QString& documentText, const FxDefinition& existing);

// Built-in starter and showcase FX templates across all supported systems.
[[nodiscard]] QVector<FxTemplate> fxTemplates(FxSystem filter = FxSystem::Unknown);
[[nodiscard]] const FxTemplate* findFxTemplate(const QString& id);
// Instantiates a template with a custom effect name (when the format names the
// effect inside the text).
[[nodiscard]] QString instantiateFxTemplate(const FxTemplate& tpl, const QString& effectName = QString());

} // namespace slopstudio
