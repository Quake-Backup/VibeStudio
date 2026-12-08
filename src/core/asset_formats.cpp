#include "core/asset_formats.h"
#include "core/texture_export.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QImageWriter>

namespace slopstudio {

const QVector<AssetFormatDescriptor>& assetFormats()
{
	// PakFu's support-matrix distinction between decoding, metadata, conversion
	// and backend-dependent support informs this catalog.
	// Reference: docs/CREDITS.md, PakFu 13111e4, 2026-10-05.
	static const auto formats = [] {
		using K = AssetPreviewKind;
		QVector<AssetFormatDescriptor> result;
		const auto add = [&](const char* id, const char* suffixes, const char* module, K kind, const char* read,
			const char* outputs = "", const char* limitation = "") {
			result.push_back({QString::fromLatin1(id), QString::fromLatin1(suffixes).split(',', Qt::SkipEmptyParts),
				QString::fromLatin1(module), kind, QString::fromLatin1(read), QString::fromLatin1(outputs).split(',', Qt::SkipEmptyParts),
				QString::fromUtf8(limitation), true, outputs[0] != '\0'});
		};
		add("workspace", "slopworkspace", "workspace", K::Text, "document", "slopworkspace");
		add("texture-project", "vtexture", "textures", K::Binary, "document", "vtexture");
		add("audio-project", "vsaudio", "audio", K::Binary, "document", "vsaudio");
		add("audio-session", "vssession", "audio", K::Binary, "document", "vssession,wav");
		add("audio-take", "vstake", "audio", K::Binary, "document", "vsaudio,wav");
		add("mesh-project", "mesh.json", "models", K::Text, "document", "mesh.json,mdl,md2,md3,mdc,obj,md5mesh,md5anim,iqm,ase,mds,lwo,gltf,glb");
		add("model-design", "model.json", "models", K::Text, "document", "model.json,md3,mdc,obj,gltf,glb");
		add("model-assembly", "assembly.json", "models", K::Text, "document", "assembly.json,md3,mdc,obj,gltf,glb");
		add("prefab", "vprefab", "levels", K::Text, "document", "vprefab");
		add("package-draft", "sloppackage", "packages", K::Text, "document", "sloppackage,pak,sin,adat,pk3,zip,wad,resources");
		add("pak", "pak", "packages", K::Binary, "archive", "pak,sin,adat,pk3,zip,wad,resources",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake/Quake II/Heretic II/Kingpin PACK and Daikatana 72-byte LZSS-compressed PACK archives."));
		add("sin", "sin", "packages", K::Binary, "archive", "sin,pak,adat,pk3,zip,wad,resources",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "SiN SPAK archive (120-byte paths); full read and write support."));
		add("adat", "adat", "packages", K::Binary, "archive", "adat,pak,sin,pk3,zip,wad,resources",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Anachronox ADAT (.dat) archive with stored and zlib-deflated entries; full read and write support."));
		add("zip", "zip,pk3,pk4,pkz,dpk,ipk3,iwd,pke", "packages", K::Binary, "archive", "pak,sin,adat,pk3,zip,wad,resources",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Includes Call of Duty .iwd, Eternity .pke, and transparent Quake Live XOR-encrypted PK3 reading/writing."));
		add("wad", "wad,wad2,wad3", "packages", K::Binary, "archive", "wad,pak,sin,adat,pk3,zip,resources",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "IWAD/PWAD (including Console Doom/Doom64 0x80 LZSS lumps), Quake WAD2, and Half-Life WAD3."));
		add("resources", "resources", "packages", K::Binary, "archive", "resources,pak,sin,adat,pk3,zip,wad",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG .resources container; full read and write support."));
		add("map", "map", "levels", K::Text, "document", "map");
		add("bsp", "bsp", "levels", K::Binary, "metadata", "map",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Inspection across Quake, Half-Life, Quake II, SiN, Daikatana, SoF, Quake III, RtCW/ET, Quake Live, QFusion, FAKK2, EF2, MoHAA, and CoD, plus BSP-to-.map decompilation."));
		add("proc", "proc", "levels", K::Text, "geometry", "obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech4 precompiled map (mapProcFile003/004) inspection and Wavefront OBJ export."));
		add("cm", "cm", "levels", K::Text, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech4 collision model header and block inspection."));
		add("lit", "lit,lux", "levels", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake coloured lightmap (QLIT) and deluxemap (QLUX) header inspection."));
		add("entity-definitions", "def,fgd,ent", "levels", K::Text, "text", "text");
		add("shader", "shader", "shaders", K::Text, "text", "shader");
		add("fx", "fx", "effects", K::Text, "document", "fx",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 FX declarations and Quake 4 BSE effect scripts with real-time 3D preview and node graph editing."));
		add("efx", "efx", "effects", K::Text, "document", "efx",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Raven idTech 3 (Jedi Knight II/Academy, SoF2) and Call of Duty EFX scripts with real-time 3D preview and node graph editing."));
		add("idtech3-particle", "particle", "effects", K::Text, "document", "particle",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Later idTech 3 particleSystem/ejector scripts (Tremulous, Unvanquished) with real-time 3D preview and node graph editing."));
		for (const auto& entry : QVector<QPair<QByteArray, QStringList>>{
			{"png", {"png"}}, {"jpeg", {"jpg", "jpeg"}}, {"bmp", {"bmp"}}, {"gif", {"gif"}},
			{"tiff", {"tif", "tiff"}}, {"webp", {"webp"}}}) {
			add(entry.first.constData(), entry.second.join(',').toLatin1().constData(), "textures", K::Image, "pixels", "",
				QT_TRANSLATE_NOOP("SlopStudioFormats", "Qt image plugin availability is checked at runtime."));
			auto& format = result.last();
			const auto readers = QImageReader::supportedImageFormats(), writers = QImageWriter::supportedImageFormats();
			format.runtimeRead = readers.contains(entry.first);
			format.runtimeWrite = writers.contains(entry.first);
			if (format.runtimeWrite) { format.exportProfiles << format.id; }
		}
		add("qoi", "qoi", "textures", K::Image, "pixels", "qoi",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Lossless Quite OK Image (QOI v1.0) built-in encoder and decoder."));
		add("tga", "tga", "textures", K::Image, "pixels", "tga");
		add("pcx", "pcx", "textures", K::Image, "pixels", "pcx",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "8-bit indexed or 3/4-plane input; opaque indexed export."));
		add("wal", "wal", "textures", K::Image, "pixels", "quake2-wal",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake II WAL (4 mips) and Daikatana v3 WAL (9 mips + embedded palette); Quake II WAL export."));
		add("miptex", "mip", "textures", K::Image, "pixels", "quake-miptex,quake-wad2");
		add("lmp", "lmp", "textures", K::Image, "pixels", "quake-lmp",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Content and package namespace determine picture, palette, conchars, colormap, flat, demo or patch interpretation."));
		add("m8", "m8", "textures", K::Image, "pixels", "heretic2-m8");
		add("m32", "m32", "textures", K::Image, "pixels", "heretic2-m32");
		add("spr", "spr", "textures", K::Image, "pixels", "quake-spr,halflife-spr",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake v1 and Half-Life v2 sprite frames; import and export supported."));
		add("spr32", "spr32", "textures", K::Image, "pixels", "quake-spr32",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake/DarkPlaces 32-bit RGBA sprite (IDSP v32); import and export supported."));
		add("sp2", "sp2,spr2", "textures", K::Image, "pixels", "quake2-sp2",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake II SP2 frame table with companion PCX frame generation on export."));
		add("dds", "dds", "textures", K::Image, "pixels", "dds,dds-dxt1,dds-dxt5",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "2D textures with mipmaps: BC1-BC5, RXGB and RGB masks decode; BGRA8, DXT1 and DXT5 export."));
		add("bimage", "bimage", "textures", K::Image, "pixels", "doom3-bfg-bimage",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG binary image (.bimage v10: RGBA8, DXT1, DXT5, RxGB normal, YCoCg); import and export supported."));
		add("iwi", "iwi", "textures", K::Image, "pixels", "dds,tga,png",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Call of Duty Infinity Ward Image (.iwi v5-9: ARGB32, RGB24, DXT1/3/5); import and export via standard formats."));
		add("ftx", "ftx", "textures", K::Image, "pixels", "ftx");
		add("swl", "swl", "textures", K::Image, "pixels", "sin-swl",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "SiN embedded palette and four mip levels; import and export supported."));
		add("obj", "obj", "models", K::Model, "geometry", "obj");
		add("mdl", "mdl", "models", K::Model, "geometry", "mdl,obj,gltf,glb");
		add("md2", "md2", "models", K::Model, "geometry", "md2,obj,gltf,glb");
		add("md3", "md3", "models", K::Model, "geometry", "md3,mdc,obj,gltf,glb");
		add("md4", "md4", "models", K::Model, "geometry", "md3,md5mesh,iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake III IDP4 skeletal model; decodes all frames into baked geometry and skeleton."));
		add("mdc", "mdc", "models", K::Model, "geometry", "mdc,md3,obj,gltf,glb",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "RtCW/ET compressed vertex model; import and export supported."));
		add("iqm", "iqm", "models", K::Model, "geometry", "iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Joints, weights and animations; tangents, colours and extensions are not kept."));
		add("md5mesh", "md5mesh", "models", K::Model, "geometry", "md5mesh,iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Reads the md5anim files beside the mesh and those a Doom 3 .def names."));
		add("md5anim", "md5anim", "models", K::Model, "animation", "md5anim",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "A skeleton and one clip, without geometry."));
		add("ase", "ase", "models", K::Model, "geometry", "ase,obj,gltf,glb",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "The first mesh of each object; later animation samples are not kept."));
		add("mds", "mds", "models", K::Model, "geometry", "mds,md3,md5mesh,iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "RtCW/ET skeletal model; import and export supported."));
		add("lwo", "lwo", "models", K::Model, "geometry", "lwo,obj,gltf,glb",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "LightWave LWO2 static model; import and export supported."));
		add("gltf", "gltf,glb", "models", K::Model, "geometry", "gltf,glb,obj,md3,md5mesh,iqm",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Self-contained glTF 2.0 JSON and binary GLB import and export including skins and animations."));
		add("tan", "tan", "models", K::Model, "geometry", "md3,obj,gltf,glb",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Ritual/FAKK2 TAN vertex-animated model; read only, export via mesh source."));
		add("skb", "skb", "models", K::Model, "geometry", "md3,md5mesh,iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Ritual/FAKK2 SKB skeletal mesh; read only, export via mesh source."));
		add("skd", "skd", "models", K::Model, "geometry", "md3,md5mesh,iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Ritual/MoHAA SKD skeletal mesh; read only, export via mesh source."));
		add("blwo", "blwo,base", "models", K::Model, "geometry", "lwo,obj,gltf,glb",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG binary render model (.blwo/.base); read only, export via mesh source."));
		add("bmd5mesh", "bmd5mesh", "models", K::Model, "geometry", "md5mesh,iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG binary MD5 skeletal mesh (.bmd5mesh); read only, export via mesh source."));
		add("bmd5anim", "bmd5anim", "models", K::Model, "animation", "md5anim",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG binary MD5 skeletal animation (.bmd5anim); read only."));
		add("dkm", "dkm", "models", K::Model, "geometry", "md3,obj,gltf,glb",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Ion Storm Daikatana DKMD v1/v2 vertex-animated model; read only, export via mesh source."));
		add("dpm", "dpm", "models", K::Model, "geometry", "md3,md5mesh,iqm,gltf,glb,obj",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "DarkPlaces DPM skeletal model; read only, export via mesh source."));
		for (const auto* id : {"mdr", "mdm", "glm"}) {
			add(id, id, "models", K::Model, "geometry", "",
				QT_TRANSLATE_NOOP("SlopStudioFormats", "Skeletal, read only; edit as a mesh source and export MD3, MD5, IQM, MDS or glTF/GLB."));
		}
		add("mdx", "mdx", "models", K::Model, "geometry", "md3,obj,gltf,glb",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Kingpin IDPX vertex model (geometry) and Wolf:ET MDXW skeleton animation; auto-detected by magic."));
		add("gla", "gla", "models", K::Model, "animation", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Ghoul2 bones and frames without geometry; read only."));
		for (const auto* id : {"fm", "kvx"}) {
			add(id, id, "models", K::Model, "geometry", "",
				QT_TRANSLATE_NOOP("SlopStudioFormats", "Read only; edit as a mesh source and export a format the game loads."));
		}
		add("wav", "wav", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Supports PCM, IEEE float, MS-ADPCM, IMA-ADPCM, G.711 A-law and mu-law decoding."));
		add("dmx", "dmx", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Digital DMX read and write; PC-speaker lumps remain metadata-only."));
		add("idwav", "idwav", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG .idwav audio container; PCM16 encode and decode supported."));
		add("aiff", "aif,aiff", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "AIFF/AIFC PCM and float decode; canonical 16-bit AIFF export supported."));
		add("voc", "voc", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Creative Voice (.voc) PCM decoding and conversion to WAV/DMX/IDWAV/AIFF."));
		add("vorbis", "ogg", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio");
		add("mp3", "mp3", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio");
		add("flac", "flac", "audio", K::Audio, "samples", "wav,dmx,idwav,aiff,vsaudio");
		add("opus", "opus", "audio", K::Audio, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Playback depends on the host backend; sample editing and conversion are unavailable."));
		add("mus", "mus", "audio", K::Audio, "sequence", "mid",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom DMX MUS sequence inspection and bidirectional conversion with Standard MIDI."));
		add("midi", "mid,midi,rmi", "audio", K::Audio, "sequence", "mus,mid",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Standard MIDI and RIFF MIDI (.rmi) inspection and bidirectional conversion with Doom DMX MUS."));
		add("tracker", "mod,s3m,xm,it", "audio", K::Audio, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Tracker music module header inspector (ProTracker MOD, ScreamTracker 3 S3M, FastTracker II XM, Impulse Tracker IT)."));
		add("cin", "cin", "cinematics", K::Image, "frames", "cin,png,wav",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake II .cin video and PCM audio decode, inline frame preview, frame/WAV export and encoding."));
		add("roq", "roq", "cinematics", K::Image, "frames", "roq,png,wav",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech .roq VQ video and DPCM audio decode, inline frame preview, frame/WAV export and encoding."));
		add("bink-smacker", "bik,smk", "cinematics", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "RAD Video Bink (.bik) and Smacker (.smk) cinematic container header inspector."));
		add("font-project", "slopfont", "fonts", K::Image, "document", "slopfont,q3-dat,doom3-dat,fontdat,bmfont,grid16,png,tga",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "SlopStudio lossless font atlas authoring project with multi-page atlases, glyph metrics, kerning and export profiles."));
		add("fontdat", "fontdat", "fonts", K::Image, "glyphs", "fontdat,q3-dat,doom3-dat,bmfont,png,tga",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "OpenJK .fontdat, Quake III/idTech4 fontInfo_t .dat and Doom 3 BFG idFont glyph parser, writer and companion atlas preview."));
		add("zdoom-font", "fon", "fonts", K::Image, "glyphs", "png",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "ZDoom/Hexen FON1 console font and FON2 paletted big font glyph-sheet decoder."));
		add("bmfont", "fnt", "fonts", K::Image, "glyphs", "bmfont,q3-dat,doom3-dat,fontdat,png,tga",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "AngelCode BMFont text descriptor for cross-engine and Doom 3 BFG font pipelines."));
		add("font", "ttf,otf", "fonts", K::Image, "glyphs", "q3-dat,doom3-dat,fontdat,bmfont,grid16,png",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "TrueType/OpenType SFNT inspector, specimen renderer and font atlas generator source."));
		add("bk", "bk", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Heretic II BOOK tiled sprite inspector."));
		add("os", "os", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Heretic II Raven Object Script bytecode inspector and disassembler."));
		add("crc", "crc", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG resource CRC manifest verifier."));
		add("bswf", "bswf", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom 3 BFG binary Flash GUI (.bswf) header and dictionary inspector."));
		add("mega", "mega", "textures", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Enemy Territory: Quake Wars MegaTexture (.mega) page pyramid header inspector."));
		add("dm2", "dm2", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake II demo packet inspector."));
		add("dem", "dem", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake and Half-Life demo header and frame inspector."));
		add("q3demo", "dm_66,dm_67,dm_68,dm_73,dm_84,dm_91", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake III network demo message inspector."));
		add("idtech4-demo", "demo,netdemo", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech4 .demo and .netdemo recording header inspector."));
		add("aas", "aas,aas48,aas96,aas32,aas24,aas100,aas_cyberdemon,aas_sabaoth,aas_mancubus,aas_guardian,aas_monster,aas_rat", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake III EAAS and idTech4 DewmAAS (.aas*) bot navigation inspector."));
		add("qvm", "qvm", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Quake III QVM/QVM2 bytecode header and segment inspector."));
		add("ibi", "ibi", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Raven Software ICARUS compiled script (.ibi) bytecode inspector."));
		add("tag", "tag", "packages", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "RtCW/ET TAG1 tag-table inspector."));
		add("skan", "skc,ska", "models", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "FAKK2/MoHAA SKAN skeletal animation inspector."));
		add("ghb", "ghb", "models", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Soldier of Fortune Ghoul 1 (.ghb) binary model inspector."));
		add("sbm", "sbm,sam", "models", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "SiN skeletal mesh (.sbm) and animation (.sam) binary inspector."));
		add("acs-object", "o", "levels", K::Binary, "metadata", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Hexen/ZDoom compiled ACS bytecode inspector."));
		add("idtech4-material", "mtr", "shaders", K::Text, "text", "mtr",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech4 material declaration (Doom 3, Quake 4, Prey, ETQW, The Dark Mod)."));
		add("idtech4-decls", "sndshd,gui,pda,pd,prt,fx,af,lang,lip,lipsync,playback,reverb,dict,xd,vfp,vp,fp,arb,glsl,cg,md5camera", "levels", K::Text, "text", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech4 text declarations, GUIs, particles, articulated figures, shaders, and camera tracks."));
		add("idtech3-scripts", "menu,bot,efx,sab,npc,veh,wpn,str,tik,scr,urc,ai,voice,weap,char,campaign,gsc,script", "levels", K::Text, "text", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech3 title scripts, menus, bot/character configs, effects, TIKI/URC definitions, and Call of Duty GSC."));
		add("idtech1-scripts", "deh,bex,acs,dec,decorate,zs,zsc,udmf", "levels", K::Text, "text", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "Doom/Heretic/Hexen/ZDoom DeHackEd patches, ACS/DECORATE/ZScript sources, and UDMF text maps."));
		add("idtech2-scripts", "res,rc,loc,rtlights,pts,lin,src", "levels", K::Text, "text", "",
			QT_TRANSLATE_NOOP("SlopStudioFormats", "idTech2/DarkPlaces resource lists, pointfiles, lighting tables, and source definitions."));
		return result;
	}();
	return formats;
}

const AssetFormatDescriptor* assetFormatForPath(const QString& path)
{
	static const auto bySuffix = [] {
		QHash<QString, const AssetFormatDescriptor*> index;
		for (const auto& format : assetFormats()) { for (const auto& suffix : format.suffixes) { index.insert(suffix, &format); } }
		return index;
	}();
	const auto name = QFileInfo(path).fileName().toLower();
	// Longest suffix first, so .mesh.json never opens as generic JSON.
	for (auto dot = name.indexOf('.'); dot >= 0; dot = name.indexOf('.', dot + 1)) {
		const auto found = bySuffix.constFind(name.mid(dot + 1));
		if (found != bySuffix.cend()) { return found.value(); }
	}
	return nullptr;
}

QStringList assetFormatSuffixes(AssetPreviewKind kind)
{
	QStringList suffixes;
	for (const auto& format : assetFormats()) { if (format.preview == kind && format.runtimeRead) { suffixes << format.suffixes; } }
	return suffixes;
}

QJsonObject assetFormatJson(const AssetFormatDescriptor& format)
{
	QJsonArray conversions;
	if (format.preview == AssetPreviewKind::Image && format.module == QStringLiteral("textures") && format.runtimeRead) {
		for (const auto& profile : textureExportProfiles()) { conversions.append(profile.id); }
	}
	return {{"id", format.id}, {"suffixes", QJsonArray::fromStringList(format.suffixes)}, {"module", format.module},
		{"preview", assetPreviewKindId(format.preview)}, {"read", format.readCapability},
		{"exportProfiles", QJsonArray::fromStringList(format.exportProfiles)}, {"conversionProfiles", conversions}, {"availableRead", format.runtimeRead},
		{"availableWrite", format.runtimeWrite}, {"limitation", QCoreApplication::translate("SlopStudioFormats", format.limitation.toUtf8().constData())}};
}
QJsonArray assetFormatsJson() { QJsonArray result; for (const auto& format : assetFormats()) { result.append(assetFormatJson(format)); } return result; }

QString assetImageOpenFilter(bool includeDocuments)
{
	QStringList patterns;
	if (includeDocuments) { patterns << QStringLiteral("*.vtexture"); }
	for (const auto& format : assetFormats()) {
		if (format.preview == AssetPreviewKind::Image && format.module == QStringLiteral("textures") && format.runtimeRead) {
			for (const auto& suffix : format.suffixes) { patterns << QStringLiteral("*.") + suffix; }
		}
	}
	return QCoreApplication::translate("SlopStudioFormats", "Textures (%1);;All files (*)").arg(patterns.join(' '));
}

QString assetPackageOpenFilter()
{
	QStringList patterns;
	for (const auto& format : assetFormats()) {
		if (format.readCapability != QStringLiteral("archive") || !format.runtimeRead) { continue; }
		for (const auto& suffix : format.suffixes) { patterns << QStringLiteral("*.") + suffix; }
	}
	return QCoreApplication::translate("SlopStudioFormats", "Package archives (%1);;All files (*)").arg(patterns.join(' '));
}
} // namespace slopstudio
