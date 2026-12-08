# Font atlases

The **Font Atlas Editor** creates, inspects, edits, validates, repacks and
exports bitmap font atlases for Quake III Arena, Doom 3, OpenJK, Quake and
Quake II projects. It opens in a tab inside **Textures** so you can switch back
to **Browser** or **Texture Editor** without losing your place.

> [!NOTE]
> **Status: Partial.** Quake III and Doom 3 `.dat` (including multi-page
> atlases and 12 / 24 / 48 pt Doom 3 sets), OpenJK `.fontdat`, fixed 16×16
> `conchars` / `bigchars` grids, AngelCode BMFont `.fnt`, `.slopfont` projects,
> live previews, validation and CLI commands are implemented and tested on
> synthetic fixtures. Testing inside real commercial game engines remains open.

## Open the Font Atlas Editor

- On the **Textures** page header, choose **Font Editor** (or use **Tools** >
  **Textures** > **Font Atlas Editor** or Command Search <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>).
- In the **Textures** browser, right-click a font atlas (`.dat`, `.fontdat`,
  `.fnt`, `.slopfont`), a TrueType/OpenType font (`.ttf`, `.otf`), or a 16×16
  character sheet (`conchars`, `bigchars`) and choose **Edit in Font Atlas Editor**.
- Drop a loose `.slopfont`, `.fontdat`, `.fnt` or `fontImage_*.dat` file onto
  the window to open it directly with its companion atlas pages.

## Inspect and edit glyph bounds

The centre canvas displays the active atlas page with every glyph's UV
rectangle outlined:

- Click any glyph box (or pick a glyph in the **Character Map** tab below the
  canvas) to select it.
- Drag inside the selected box to move its UV crop, or drag any of its eight
  corner/edge handles to resize it in whole pixels.
- Hold <kbd>Shift</kbd> and drag on an imported sheet to carve a fresh UV box
  for the selected glyph.
- On the canvas, arrow keys nudge the selected glyph by 1 px
  (<kbd>Ctrl</kbd>+arrow by 4 px), <kbd>Shift</kbd>+arrow resizes it,
  <kbd>F</kbd> fits the page, <kbd>0</kbd> resets 1:1 zoom, and
  <kbd>+</kbd>/<kbd>-</kbd> zooms. Middle-drag or right-drag pans.
- Open the **View** popover in the header to switch channel inspection
  (**Composite RGBA**, **White on Dark**, **Alpha Channel Only**, **RGB
  Channels Only**), checkerboard transparency, pixel grid, glyph boxes and
  overlap highlights.

In the trailing sidebar's **Glyph** tab:

- The magnified preview at the top draws the selected glyph with orange
  baseline, blue ascender/descender and green origin/advance (`xSkip`) guides.
- **Atlas Rect & UVs** edits page index, `X/Y/W/H`, and offers **Auto-Fit
  Pixels** to tight-crop the UV rectangle to visible alpha pixels.
- **Metrics & Spacing** edits `xSkip`, `top`, `bottom`, `horizOffset`, `pitch`,
  `baseline` and per-glyph `shaderName` (with a live `31`-character counter for
  Quake III and Doom 3).
- **Batch & Repack** adjusts tracking (`ΔxSkip`) across all active glyphs, runs
  **Auto-Fit All Glyphs**, or repacks all glyphs cleanly into a new page size
  and padding.

## Live text preview

The **Live Text Preview** tab below the canvas renders your sample text using
the actual edited atlas pages and glyph metrics, outlining the selected glyph
in Slop Orange. Toggle **^0–^9 Colours** to test Quake III / Doom 3 colour
escape codes, toggle **Guides** to inspect baselines and advance boxes, and
switch scale (`1×`, `2×`, `3×`) or backdrop (**Dark**, **Light**, **Checker**).

## Generate atlases from TrueType or system fonts

Open the **Generate** tab in the sidebar:

1. Pick **System Font** (any installed family) or **TTF / OTF File** (browse
   for a `.ttf` or `.otf` file).
2. Choose point size, weight/style, smoothing, character set (**ASCII
   Printable**, **Extended Latin-1**, **Uppercase & Digits** or **Custom**),
   page size (`128`–`1024`), padding and **Auto multi-page packing** (for 48 pt
   Quake III / Doom 3 fonts that span several 256×256 pages).
3. Under **Appearance & Effects**, choose **White + Alpha (Q3A / Doom 3)** for
   engine-tintable HUD text, **Coloured RGBA**, or **White on Black**, and
   optionally enable **Outline stroke** or **Drop shadow**.
4. Choose **Generate Atlas** to bake the font into the editor (with full undo),
   or choose **Export Doom 3 Set (12 / 24 / 48 pt)…** / **Stage Doom 3 Set
   (12 / 24 / 48 pt)** to build all three standard Doom 3 sizes in one step.

## Validate, save, export and stage

- Check the health chip on the right of the header (**Ready** or error/warning
  count). Click it to open **Problems**, which checks for `shaderName` paths
  longer than 31 bytes, out-of-range or inverted UVs, overlapping glyphs,
  non-power-of-two pages, missing pages and zero advances. Clicking any issue
  jumps straight to the offending glyph and page.
- Choose **Save** (<kbd>Ctrl</kbd>+<kbd>S</kbd>) to keep a lossless `.slopfont`
  project with embedded PNG pages.
- In **Font & Export**, choose the page image format (**TGA**, **PNG**, **DDS**,
  **DDS DXT5**, **PCX**, **Quake LMP** or **QOI**), manage
  atlas pages (**Import Image…** or hand a page to **Texture Editor**), then
  choose **Export Bundle to Folder…** or **Stage Bundle in Package** to stage
  the metrics file and every companion atlas page together as one package undo
  step.

## Command line

The same font atlas services are available from the CLI:

```sh
slopstudio --cli asset font-generate --family "Segoe UI" --format q3-dat --size 24 --output ./out --json
slopstudio --cli asset font-generate --ttf ./myfont.ttf --doom3-set --output ./d3fonts --json
slopstudio --cli asset font-inspect ./out/fonts/fontImage_24.dat --preview ./specimen.png --json
slopstudio --cli asset font-validate ./out/fonts/fontImage_24.dat --strict --json
slopstudio --cli asset font-convert ./out/fonts/fontImage_24.dat --format bmfont --repack --page-size 512 --output ./bm --json
slopstudio --cli asset font-render ./out/fonts/fontImage_24.dat --text "^1HEALTH 100 ^7READY" --scale 2 --output ./hud.png --json
```
