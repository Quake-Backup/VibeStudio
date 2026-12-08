# Shared Asset Formats

`core/asset_formats` is the capability catalog shared by filename routing,
project file classification, texture/package import filters, package composition
summaries and the CLI. Content
decoders remain authoritative: a suffix identifies a candidate, not a valid
payload. Package namespaces still resolve extensionless WAD assets and exact
directory occurrences. Longest suffix matching distinguishes `.mesh.json`,
`.model.json` and `.assembly.json` from ordinary code JSON.

```sh
slopstudio --cli asset formats --json
slopstudio --cli asset formats --module textures --json
slopstudio --cli asset route textures/wall.dds --json
```

Each descriptor reports its owning module, suffixes, preview family, read
capability, native export profiles, conversion profiles, availability and limitations. `metadata`
means inspection only; it never implies decoded geometry or sample editing.
Qt image codec availability is checked in the running application. Native
editor documents report `document`; their payloads are not raster/audio previews.
Code extensions continue through the shared text-language classifier. Unknown
assets can still be extracted as original bytes by the package manager.

Recorded `.vstake` files report an Audio document capability. Local Open Audio
routes them to verified take review; selected ranges export to `.vsaudio` or WAV
and enter ordinary session/waveform workflows. They are not game-ready sample
previews or an implicit microphone action. See [Recording](AUDIO_EDITOR.md#recording-and-recorded-takes).

## Image exchange

The shared decoder now supports these additional formats in package previews,
the texture browser/editor, explicit model-skin references and CLI imports:

| Format | Import | Native export | Limits |
|---|---|---|---|
| DDS | 2D base surface and mip levels: BC1/2/3, BC4/5 UNORM/SNORM, RXGB, supported RGB/luminance masks and DX10 variants | Uncompressed BGRA8 (`dds`, `dds-mipmaps`), BC1/DXT1 (`dds-dxt1`), and BC3/DXT5 (`dds-dxt5`) with mipmaps | Cube, array and volume textures and BC6/7 remain unsupported. |
| QOI | Lossless QOI v1.0 RGB/RGBA | Lossless QOI v1.0 (`qoi`) | Built-in encoder and decoder; no external Qt plugin required. |
| FTX | RGBA8 with the header's alpha flag | RGBA8 with alpha (`ftx`) | Exact payload and positive dimensions required. |
| SiN SWL | Indexed image, embedded palette, four mip levels | `sin-swl`: four mips, stored palette, name, animation, flags, contents, 16-bit value | Index 255 transparency; non-overlapping, ordered in-bounds mip payloads. |
| Quake LMP | 2D indexed `qpic_t` pictures, palettes and colormaps | `quake-lmp`: indexed `qpic_t` writer | Content and package namespace still distinguish picture, palette, flat and patch lumps. |
| Heretic II M8 / M32 | Indexed `.m8` (embedded palette + mips) and RGBA `.m32` | `heretic2-m8` (indexed + embedded palette + mips) and `heretic2-m32` (RGBA8 + mips) | Up to 16 mip levels; tested on synthetic fixtures. |

DDS data is presented as an 8-bit preview: signed channels are remapped to the
visible range, BC4 is grayscale, and BC5 reconstructs the blue normal component
from red/green. Import does not preserve compressed blocks, HDR data or color-space
metadata. Extract the original package bytes when byte-for-byte fidelity is needed.

These use the same 64 MiB input, per-surface and aggregate pixel limits,
cancellation checks and smaller texture-authoring limits as existing imports.
DDS/FTX exports are selectable in the texture editor and in `texture export`,
`texture validate` and `asset convert`, and stage through the existing package service.
No original Quake/Quake II/Quake III compatibility is implied for DDS/FTX;
their level-placement options remain disabled where the target cannot use them.
SWL imports can export PNG, TGA, DDS, FTX or the existing validated indexed game
profiles; native SWL metadata is not round-tripped.

```sh
slopstudio --cli texture export ./wall.vtexture --profile dds --output ./wall.dds
slopstudio --cli texture export ./wall.swl --profile ftx --output ./wall.ftx
slopstudio --cli texture validate ./wall.dds --profile quake2-wal --palette-file ./palette.lmp
```

Existing native image codecs include Doom patches/flats/palettes/colormaps,
Quake LMP and WAD2/WAD3 miptex, WAL, M8/M32, PCX, TGA, SPR and SP2. Qt supplies
PNG/JPEG/BMP/GIF/TIFF/WebP where its plugins are available. TIFF now reaches the
same image classifier and import filter as these other raster formats.
See [the support matrix](SUPPORT_MATRIX.md) for exact variants and limits.

Synthetic `extra-image-smoke` fixtures assert decoded pixels, RGBA export
round trips, block formats, embedded palette/mip behavior, cancellation,
truncation and oversized input rejection. No commercial game assets are used.

## Module handoffs

The project remains the source of installation, palette, compiler and output
choices. Package readers provide shared asset paths and palettes; native editor
documents retain authoring state. Export profiles turn those documents into
engine assets. Existing staging and placement services validate exports before
they enter a package/map, dependency review feeds prepared builds, and verified
build outputs feed publication and launch. A [portable workspace](WORKSPACES.md)
restores the saved references around that workflow without duplicating them.

The catalog deliberately does not bypass a parser, dirty-document decision,
staging transaction, target-engine check or build validation. The GUI's map/WAD
content probes still choose between Levels and Packages. Native model design
and assembly sources can be opened from their editor; the catalog reports their
owner without claiming every native document has a generic preview.

## PakFu comparison and extended format coverage

Reviewed against the local [PakFu support matrix](https://github.com/themuffinator/PakFu/blob/13111e4c07513548a29fd7eb74fc9d004c44aa59/docs/SUPPORT_MATRIX.md)
on 2026-12-08. All new codecs are verified against synthetic smoke-test fixtures
and remain pre-alpha until tested across real commercial game corpora.

| Area | SlopStudio coverage (PakFu parity + full idTech 1–4 title extensions) | Remaining verification / limits |
|---|---|---|
| Packages | Folder, Quake/Q2/Heretic II/Kingpin `PACK` (`.pak`), Daikatana 72-byte LZSS-compressed `PACK` read **and** write (`--daikatana-compressed`), SiN `SPAK` (`.sin`, 120-byte paths) read/write, Anachronox `ADAT` (`.dat`/`.adat`, stored & zlib-deflated) read/write, ZIP/PK3/PK4/PKZ/DPK/IPK3/IWD/PKE (including transparent Quake Live XOR-encrypted PK3 read **and** write), Doom/WAD2/WAD3 (including Console Doom/Doom 64 `0x80` LZSS lumps), Doom 3 BFG `.resources` read **and** write, and 7-Zip `.pk7`/`.ipk7`/`.7z` header inspection | Real-game-corpus archive validation; `.pk7` remains header metadata; nested container editing still opens extracted copies. |
| Images, Textures & Palettes | Qt native (`png`, `jpg`, `bmp`, `gif`, `tif`, `webp`), lossless `qoi`, `tga`, `pcx`, `wal` (Quake II + Daikatana v3 9-mip embedded palette read **and** write `daikatana-wal` & 8-mip read), `mip`, `lmp` (including Quake `conchars.lmp`/`colormap.lmp`), `m8`, `m32`, `spr` (Quake v1 & Half-Life v2), `spr32` (DarkPlaces `IDSP` v32 RGBA8 read/write), `sp2`, `dds` (BC1–BC5/RXGB read; BGRA8, DXT1, DXT5 mipmapped write), Khronos `ktx` (KTX1 RGBA8/RGB8/BGRA8/R8 & BC1–BC5 read; DXT5/RGBA8 mipmapped `ktx1` write), Radiance `.hdr` (RGBE RLE + Reinhard tone-mapping), Netpbm `P1`–`P6` (`.ppm`/`.pgm`/`.pbm`), Heretic II `.bk` (BOOK v2 live archive tile compositor), Doom 64 4-bit/8-bit N64 RGBA5551 sprites, Doom 3 BFG `.bimage` v10 (read + DXT5/RGBA8 mipmapped write), Call of Duty `.iwi` v5–9 read & v6 write (`cod-iwi`), `ftx`, `swl`, Doom flat/patch/palette/colormap, Hexen 640×480 planar `STARTUP`, Heretic/Hexen `AUTOPAGE`/`TINTTAB`/`FOGMAP`, ZDoom `FON1`/`FON2`, and external 256-colour palettes (JASC-PAL, RIFF PAL, GIMP `.gpl`, Adobe `.act`, raw 768B) with swatch previews and `asset palette-convert` — all 29 native export profiles wired into `texture export` and batch `asset convert` | DDS/KTX1 cubes/volumes/arrays and BC6/7 remain unsupported; engine acceptance pending real-game tests. |
| Models | Read: `obj`, `mdl` (Quake/Hexen II/Half-Life), `smd` (Half-Life/GoldSrc), `md2`, `md3`, `md4`, `mdc`, `mdr`, `mds`, `mdm`/`mdx` (Wolf:ET `MDXW` and Kingpin `IDPX` v4), `dkm` (Daikatana `DKMD` v1/v2), `dpm` & `zym` (DarkPlaces big-endian skeletal), `mda` (Anachronox `MDA!` wrapper + MD2), `glm`/`gla`, `md5mesh`/`md5anim`, `bmd5mesh`/`bmd5anim` (Doom 3 BFG), `iqm`, `iqe`, `gltf`/`glb`, `ase`, `lwo`, `blwo`/`base` (Doom 3 BFG `BRM`), `tan`, `skb`, `skd`, `fm`, `kvx`, `vox` (MagicaVoxel), `stl` (binary & ASCII), `ply` (ASCII & binary). Write: `mdl`, `md2`, `md3`, `mdc`, `obj`, `md5mesh`, `md5anim`, `iqm`, `iqe`, `ase`, `mds`, `lwo`, `smd`, `gltf`, `glb`, `stl`, `ply` (static & skeletal) | Decoders and writers are verified on synthetic fixtures; read-only formats export via `model convert` or Mesh Editor. |
| Audio & Music | PCM/float/MS-ADPCM/IMA-ADPCM/A-law/mu-law WAV, Doom DMX (read/write) + explicit Doom PC speaker (`DP*`) square-wave PCM synthesis (`asset audio-convert`), Doom 3 BFG `.idwav` (PCM16 **and** MS-ADPCM full PCM decode; PCM16 encode), AIFF/AIFC (read/write), Creative Voice `.voc` (read), Sun/NeXT `.au`/`.snd` (mu-law, A-law, 8–32 bit BE PCM, 32/64-bit float read; 16-bit BE PCM write), native MP3/FLAC/Vorbis decode, Opus metadata, bidirectional Doom `MUS` ↔ Standard MIDI (`.mid`) / RIFF MIDI (`.rmi`), Miles Sound System `.xmi` → `.mid`/`.mus` conversion, OPL `.dro`/`.imf`/`.wlf` inspectors, and tracker module header inspection (`.mod`, `.s3m`, `.xm`, `.it`) | Opus, OPL streams, and tracker modules remain header metadata rather than native sample editing. |
| Maps, Cinematics & Compilers | Source-map authoring, extended BSP inspection (Quake/HL/Q2/SiN & Daikatana v41/SoF v46/Q3/RtCW-ET-QL v47/RBSP/FBSP/FAKK/EF2/MoHAA/CoD v59), standalone BSP → `.map` decompiler (`bsp decompile`, including `2PSB`/`BSP2`/CoD `IBSP` v59), `bsp entities` (inspect/extract/copy-patch), `bsp extract-textures` (Quake/HL embedded miptex to PNG/TGA or `WAD2`/`WAD3`), idTech4 `.proc` inspection + OBJ export, idTech4 `.cm` collision polygon OBJ export (`cm export`), Doom/Hexen → UDMF 1.1 conversion (`map convert-udmf`), Quake II `.cin` and id `.roq` decode/preview/export/encode, Bink `.bik`, Smacker `.smk`, RIFF `.avi`, & Ogg Theora `.ogv` header inspection, plus ACC, `q3lcc`/`q3asm`, GoldSrc `studiomdl`, and Q2/HL/Hexen II build pipelines | Decompilation is best-effort; Bink/Smacker/AVI/OGV remain metadata-only; external user-installed compilers require local executables. |
| Fonts, Decl/Scripts & Specialized Inspectors | Full **Font Atlas Editor** & CLI (`asset font-generate`, `font-convert`, `font-validate`, `font-render`, `font-inspect`) for Quake III / Doom 3 `fontInfo_t` `.dat`, Doom 3 BFG `idFont` (`FON*`/`FONT`), OpenJK `.fontdat`, ZDoom `FON1`/`FON2`, fixed 16×16 `conchars`/`bigchars`, AngelCode BMFont `.fnt`, `.slopfont` projects, and `.ttf`/`.otf` SFNT; full idTech 1–4 text/decl/script recognition (`.mtr`, `.sndshd`, `.gui`, `.gsc`, `.tik`, `.deh`/`.bex` structured patch inspector, `.zs`/`.acs`, `.rtlights`, and extensionless WAD text lumps); plus `.os`, `.crc`, `.bswf`, `.mega`, `.dm2`/`.dem`/`.dm_*`/`.demo`/`.netdemo`, `.aas*`, `.qvm`, `.ibi`, `progs.dat`, `.tag`, `.skc`/`.ska`, `.ghb`, `.sbm`/`.sam`, `.md5camera`, Doom `ENDOOM`/`LOADING`/`ENDBETA`, `DEMO*`, `BEHAVIOR`, `BLOCKMAP`/`REJECT`/GL-Nodes, `ANIMATED`/`SWITCHES`, Strife `TEXTURE1`/`SCRIPTxx`, `PNAMES`, `TEXTURE1`/`2`, `GENMIDI`, `.lit` (v1 & v2 HDR)/`.lux`, `.cm` | Real-corpus engine verification pending; non-font binary inspectors remain read-only. |

Prioritize format additions that complete authoring → placement → dependency
review → compile/package workflows. Keep inspectors read-only until an actual
encoder and round-trip fixtures exist. General model import would need its own
dependency/license decision, material and animation loss reporting, and native
editable-mesh validation; it is not enabled by listing an extension.
