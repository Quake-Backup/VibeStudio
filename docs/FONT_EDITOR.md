# Font Atlas Editor

SlopStudio's Font Atlas Editor authors, inspects, edits, validates, repacks,
and exports bitmap font atlases across idTech 1–4 engines.

> [!NOTE]
> **Status: Partial (pre-alpha).** All codecs, multi-page bin packing,
> interactive UV editing, live coloured text previews, validation checks,
> package staging, and CLI commands are implemented and covered by synthetic
> smoke tests. Verification against real commercial game engines and corpora
> remains open.

## Supported Formats

| Format | Identifier | Layout & Engine Notes |
| --- | --- | --- |
| Quake III Arena / Team Arena / ioquake3 / RtCW / Wolf:ET `.dat` | `q3-dat` | Exact 20,548-byte `fontInfo_t`: 256 × 80-byte `glyphInfo_t` records + `float glyphScale` + `char name[64]`, little-endian. Multi-page atlases referenced by per-glyph `shaderName[32]` (`fonts/fontImage_0_24.tga`, `fonts/fontImage_1_24.tga`, …). |
| Doom 3 / Quake 4 / Prey / The Dark Mod `.dat` | `doom3-dat` | Same 20,548-byte `fontInfo_t` layout with idTech 4 directory conventions (`fonts/<family>/fontImage_12.dat`, `fontImage_24.dat`, `fontImage_48.dat`, `glyphScale = 48.0 / pointSize`). Supports one-click 3-size (12 / 24 / 48 pt) set generation and staging. |
| OpenJK / Jedi Outcast / Jedi Academy `.fontdat` | `fontdat` | 7,178-byte binary table (256 × 28-byte glyph records + 10-byte footer `pointSize`, `height`, `ascender`, `descender`, `koreanHack`) paired with one companion atlas image. Shares `core/fontdat.h`. |
| Fixed 16×16 Character Grid (`conchars` / `bigchars`) | `grid16` | Uniform 16×16 cell grid used by Quake (`gfx/conchars.lmp`), Quake II (`pics/conchars.pcx`), Quake III (`gfx/2d/bigchars.tga`), and HD source-port sheets (PNG/TGA/DDS). |
| AngelCode BMFont text `.fnt` | `bmfont` | Plain-text `info`/`common`/`page`/`char`/`kerning` format for round-tripping with external font tools and Doom 3 BFG (`BFGFontTool`), FTEQW, and DarkPlaces pipelines. |
| SlopStudio Font Project `.slopfont` | `slopfont` | Lossless JSON v1 authoring document storing target profile, font-wide metrics, glyph records, kerning pairs, and embedded lossless PNG atlas pages. |

Content detection (`looksLikeQ3FontDat`) checks exact byte length (20,548),
valid `glyphScale`, printable `name`/`shaderName` strings, and in-range UVs and
metrics so QuakeC `progs.dat`, `csprogs.dat`, `qwprogs.dat`, and `menu.dat`
are never misclassified as font atlases.

## Architecture

- **`src/core/font_atlas.h`, `src/core/font_atlas.cpp`**: Document model
  (`FontAtlasDocument`, `FontAtlasPage`, `FontAtlasGlyph`, `FontAtlasKerning`),
  binary/text codecs, TrueType/OpenType and system-font rasteriser (with
  outline, drop shadow, and channel modes), height-sorted multi-page shelf
  bin-packer, auto-fit/tracking helpers, validator (`validateFontAtlas`), live
  text/specimen renderer (with Quake III / Doom 3 `^0`–`^9` colour escapes and
  metric guides), and export bundle writer (reusing `encodeTextureExport` for
  TGA, PNG, DDS, DXT5, PCX, Quake LMP, and QOI).
- **`src/app/font_atlas_canvas.h`, `src/app/font_atlas_canvas.cpp`**:
  Interactive zoom/pan atlas viewport (`FontAtlasCanvas`) with channel
  inspection (`RGBA`, `White on Dark`, `Alpha Only`, `RGB Only`), direct-drag
  UV move/resize handles, overlap warnings, keyboard nudging, single-glyph
  metric preview (`FontGlyphPreviewWidget`), and painter-rendered character map
  (`FontCharacterGridWidget`).
- **`src/app/font_editor_dialog.h`, `src/app/font_editor_dialog.cpp`**:
  Blender-inspired single-header, single-trailing-`StudioSidebar` editor
  hosted as a tab inside the **Textures** workspace (`StudioEditorPage`).
  Includes 64-step undo/redo, live coloured text preview, non-modal generation,
  validation jump-to-glyph, Texture Editor page handoff, and atomic package
  staging.
- **`src/app/font_editor_actions.cpp`**: Shell integration connecting
  `ApplicationShell`, **Textures**, **Packages**, drag-and-drop file routing,
  high-contrast theme propagation, and close guards.
- **`src/cli/font_commands.h`, `src/cli/font_commands.cpp`**: Shared CLI
  surface (`asset font-generate`, `asset font-convert`, `asset font-validate`,
  `asset font-render`, plus extended `asset font-inspect`).

## Validation Checks

`validateFontAtlas` catches real idTech engine hazards before export or
staging:

- `shader-name-too-long` (error): Q3A/Doom 3 `glyphInfo_t.shaderName` is fixed
  at 32 bytes (`31` characters + NUL); longer paths truncate silently in game.
- `font-name-length` (warning): `fontInfo_t.name` truncates at 63 characters.
- `openjk-single-page` (error): `.fontdat` supports only one companion atlas
  page.
- `non-pot-page` (warning) and `large-q3-page` (info): power-of-two and classic
  256×256 page size guidance.
- `invalid-uv` (error), `invalid-page-index` (error), `glyph-overlap`
  (warning), `zero-advance` (warning), `missing-page-image` (warning), and
  `incomplete-ascii` (info).

## Known Integration Gaps

- Automatic live pixel round-trip back from **Texture Editor** after clicking
  **Texture Editor** on an atlas page currently requires saving/importing the
  edited page back into the Font Editor (**Import Image…**).
- Doom 3 BFG binary `idFont` writing is not yet exposed as a direct export
  target; export via **AngelCode BMFont (`.fnt`)** for BFG conversion tools.
- Interactive kerning-pair table editing in the GUI is not yet exposed
  (kerning pairs are preserved on BMFont and `.slopfont` round-trips and used
  during live text rendering).
