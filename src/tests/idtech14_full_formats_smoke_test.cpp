#include "core/asset_formats.h"
#include "core/asset_tools.h"
#include "core/audio_extra.h"
#include "core/audio_midi.h"
#include "core/bsp_inspect.h"
#include "core/fontdat.h"
#include "core/idtech_assets.h"
#include "core/idtech_extra_images.h"
#include "core/idtech_image.h"
#include "core/model_mesh.h"
#include "core/package_archive.h"
#include "core/package_extra_codecs.h"
#include "core/package_staging.h"
#include "core/texture_export.h"

#include <QColor>
#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QtEndian>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace slopstudio;

namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << "FAIL: " << message << "\n";
	}
	return condition;
}

void putLe16(QByteArray* out, quint16 v)
{
	uchar b[2];
	qToLittleEndian(v, b);
	out->append(reinterpret_cast<const char*>(b), 2);
}

void putLe32(QByteArray* out, quint32 v)
{
	uchar b[4];
	qToLittleEndian(v, b);
	out->append(reinterpret_cast<const char*>(b), 4);
}

void putBe16(QByteArray* out, quint16 v)
{
	uchar b[2];
	qToBigEndian(v, b);
	out->append(reinterpret_cast<const char*>(b), 2);
}

void putBe32(QByteArray* out, quint32 v)
{
	uchar b[4];
	qToBigEndian(v, b);
	out->append(reinterpret_cast<const char*>(b), 4);
}

void putLeF32(QByteArray* out, float f)
{
	quint32 bits = 0;
	std::memcpy(&bits, &f, 4);
	putLe32(out, bits);
}

void putBeF32(QByteArray* out, float f)
{
	quint32 bits = 0;
	std::memcpy(&bits, &f, 4);
	putBe32(out, bits);
}

void putFixed(QByteArray* out, const QByteArray& s, int len)
{
	QByteArray padded = s.left(len);
	padded.resize(len, '\0');
	out->append(padded);
}

bool writeFile(const QString& path, const QByteArray& data)
{
	QFile f(path);
	return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

// ---------------------------------------------------------------------------
// 1. Archives: Daikatana LZSS PACK, Anachronox ADAT, .iwd/.pke, Console Doom LZSS WAD
// ---------------------------------------------------------------------------

bool testArchives(const QTemporaryDir& tmp)
{
	bool ok = true;
	QString err;

	// Daikatana 72-byte compressed PACK
	const QByteArray payloadA = QByteArray("DAIKATANA_PAYLOAD_").repeated(40) + QByteArray(32, '\0') + QByteArray(24, 'Z');
	const QByteArray payloadB = QByteArray("stored entry bytes 0123456789");
	const QByteArray compA = compressDaikatanaPak(payloadA);
	QByteArray decompCheck;
	ok &= expect(decompressDaikatanaPak(compA, payloadA.size(), &decompCheck, &err) && decompCheck == payloadA,
		"Daikatana LZSS compress/decompress round-trip");

	{
		QByteArray pak;
		pak.append("PACK", 4);
		const quint32 dataOffset = 12;
		const quint32 offA = dataOffset;
		const quint32 offB = offA + quint32(compA.size());
		const quint32 dirOff = offB + quint32(payloadB.size());
		const quint32 dirLen = 2 * 72;
		putLe32(&pak, dirOff);
		putLe32(&pak, dirLen);
		pak.append(compA);
		pak.append(payloadB);
		// Entry A (compressed)
		putFixed(&pak, "textures/e1m1/metal.wal", 56);
		putLe32(&pak, offA);
		putLe32(&pak, quint32(payloadA.size()));
		putLe32(&pak, quint32(compA.size()));
		putLe32(&pak, 1u); // compressed flag
		// Entry B (stored)
		putFixed(&pak, "scripts/ep1.cfg", 56);
		putLe32(&pak, offB);
		putLe32(&pak, quint32(payloadB.size()));
		putLe32(&pak, quint32(payloadB.size()));
		putLe32(&pak, 0u);

		const QString dkPakPath = tmp.filePath(QStringLiteral("daikatana.pak"));
		ok &= expect(writeFile(dkPakPath, pak), "write synthetic Daikatana PACK");
		auto fileCount = [](const PackageArchive& a) {
			int n = 0;
			for (const auto& e : a.entries()) { if (e.kind == PackageEntryKind::File) { ++n; } }
			return n;
		};
		PackageArchive arc;
		ok &= expect(arc.load(dkPakPath, &err), "load Daikatana 72-byte compressed PACK");
		ok &= expect(fileCount(arc) == 2, "Daikatana PACK file count");
		QByteArray readA, readB;
		ok &= expect(arc.readEntryBytes(QStringLiteral("textures/e1m1/metal.wal"), &readA, &err) && readA == payloadA,
			"Daikatana LZSS entry reads exact uncompressed payload");
		ok &= expect(arc.readEntryBytes(QStringLiteral("scripts/ep1.cfg"), &readB, &err) && readB == payloadB,
			"Daikatana stored entry reads exact payload");
	}

	// Anachronox ADAT write + read (stored and zlib-deflated)
	{
		PackageStagingModel staging;
		ok &= expect(staging.createEmpty(PackageArchiveFormat::Adat, {}, &err), "create empty ADAT staging");
		ok &= expect(staging.addBytes(payloadA, QStringLiteral("maps/boots.cfg"), &err), "stage compressible ADAT entry");
		ok &= expect(staging.addBytes(payloadB, QStringLiteral("scripts/anox.txt"), &err), "stage small ADAT entry");
		PackageWriteRequest req;
		req.destinationPath = tmp.filePath(QStringLiteral("anox_test.adat"));
		req.format = PackageArchiveFormat::Adat;
		req.compression = DeflateLevel::Default;
		const PackageWriteReport rep = staging.writeArchive(req);
		ok &= expect(rep.succeeded(), "write Anachronox ADAT archive");

		PackageArchive arc;
		ok &= expect(arc.load(req.destinationPath, &err), "load Anachronox ADAT archive");
		int adatFiles = 0;
		for (const auto& e : arc.entries()) { if (e.kind == PackageEntryKind::File) { ++adatFiles; } }
		ok &= expect(arc.format() == PackageArchiveFormat::Adat && adatFiles == 2, "ADAT format & file count");
		QByteArray readA, readB;
		ok &= expect(arc.readEntryBytes(QStringLiteral("maps/boots.cfg"), &readA, &err) && readA == payloadA,
			"ADAT zlib-deflated entry round-trip");
		ok &= expect(arc.readEntryBytes(QStringLiteral("scripts/anox.txt"), &readB, &err) && readB == payloadB,
			"ADAT second entry round-trip");
	}

	// Call of Duty .iwd and Eternity .pke ZIP containers
	{
		PackageStagingModel staging;
		ok &= expect(staging.createEmpty(PackageArchiveFormat::Pk3, {}, &err), "create PK3 staging for .iwd/.pke");
		ok &= expect(staging.addBytes(QByteArray("main() { iprintln(\"cod\"); }\n"), QStringLiteral("maps/mp/mp_test.gsc"), &err), "stage .gsc");
		for (const QString& ext : {QStringLiteral("iwd"), QStringLiteral("pke")}) {
			PackageWriteRequest req;
			req.destinationPath = tmp.filePath(QStringLiteral("archive.") + ext);
			req.format = PackageArchiveFormat::Pk3;
			ok &= expect(staging.writeArchive(req).succeeded(), "write .iwd/.pke ZIP archive");
			PackageArchive arc;
			QByteArray gsc;
			ok &= expect(arc.load(req.destinationPath, &err) && arc.readEntryBytes(QStringLiteral("maps/mp/mp_test.gsc"), &gsc, &err) && gsc.contains("iprintln"), "load .iwd/.pke archive");
		}
	}

	// Console Doom / Doom64 0x80 high-bit LZSS WAD lump
	{
		const QByteArray rawLump = QByteArray("CONSOLE_DOOM_LZSS_DATA_").repeated(20);
		const QByteArray lzss = compressConsoleDoomLzss(rawLump);
		QByteArray roundTrip;
		ok &= expect(decompressConsoleDoomLzss(lzss, &roundTrip, &err) && roundTrip == rawLump,
			"Console Doom LZSS codec round-trip");

		QByteArray wad;
		wad.append("PWAD", 4);
		putLe32(&wad, 1); // 1 lump
		putLe32(&wad, quint32(12 + lzss.size())); // directory offset
		wad.append(lzss);
		putLe32(&wad, 12); // lump offset
		putLe32(&wad, quint32(lzss.size())); // compressed lump size
		QByteArray name8("MAPINFO\0", 8);
		name8[0] = static_cast<char>(static_cast<uchar>(name8[0]) | 0x80u);
		wad.append(name8);

		const QString wadPath = tmp.filePath(QStringLiteral("doom64_lzss.wad"));
		ok &= expect(writeFile(wadPath, wad), "write Console Doom LZSS WAD");
		PackageArchive arc;
		ok &= expect(arc.load(wadPath, &err) && arc.entries().size() == 1, "load Console Doom LZSS WAD");
		ok &= expect(arc.entries().first().virtualPath == QStringLiteral("MAPINFO"), "0x80 bit stripped from lump name");
		QByteArray decoded;
		ok &= expect(arc.readEntryBytes(QStringLiteral("MAPINFO"), &decoded, &err) && decoded == rawLump,
			"Console Doom LZSS lump transparently decompressed");
	}

	return ok;
}

// ---------------------------------------------------------------------------
// 2. Textures, Sprites & Special Lumps
// ---------------------------------------------------------------------------

bool testTexturesAndLumps()
{
	bool ok = true;

	QImage img(16, 16, QImage::Format_RGBA8888);
	for (int y = 0; y < 16; ++y) {
		for (int x = 0; x < 16; ++x) {
			img.setPixelColor(x, y, QColor((x * 16) & 255, (y * 16) & 255, 180, (x + y) % 2 == 0 ? 255 : 192));
		}
	}

	// Doom 3 BFG .bimage v10 (DXT5 and RGBA8) + exportTexture
	{
		QVector<QImage> mips {img, img.scaled(8, 8), img.scaled(4, 4)};
		const QByteArray bimgDxt5 = encodeDoom3Bimage(mips, true);
		ok &= expect(looksLikeDoom3Bimage(bimgDxt5), "detect Doom 3 BFG .bimage (DXT5)");
		ok &= expect(detectIdTechImageFormat(QStringLiteral("generated/images/wall.bimage"), bimgDxt5) == IdTechImageFormat::Doom3Bimage,
			"detectIdTechImageFormat -> Doom3Bimage");
		const IdTechImageDecodeResult dec = decodeIdTechImage(QStringLiteral("wall.bimage"), bimgDxt5, {});
		ok &= expect(dec.decoded && dec.width == 16 && dec.height == 16 && dec.mipLevels.size() == 3,
			"decode Doom 3 BFG .bimage DXT5 3-level mip chain");

		const QByteArray bimgRgba = encodeDoom3Bimage(mips, false);
		const IdTechImageDecodeResult decRgba = decodeIdTechImage(QStringLiteral("wall_rgba.bimage"), bimgRgba, {});
		ok &= expect(decRgba.decoded && decRgba.image.pixelColor(4, 4) == img.pixelColor(4, 4),
			"decode Doom 3 BFG .bimage RGBA8 exact pixel");

		// Test CFM_NORMAL_DXT5 (colorFormat == 4) and CFM_YCOCG_DXT5 (colorFormat == 2)
		QByteArray bimgNorm = bimgDxt5;
		qToBigEndian<qint32>(4, reinterpret_cast<uchar*>(bimgNorm.data() + 36)); // CFM_NORMAL_DXT5
		const IdTechImageDecodeResult decNorm = decodeIdTechImage(QStringLiteral("wall_local.bimage"), bimgNorm, {});
		ok &= expect(decNorm.decoded && decNorm.image.width() == 16, "decode Doom 3 BFG .bimage CFM_NORMAL_DXT5");

		QByteArray bimgYcocg = bimgDxt5;
		qToBigEndian<qint32>(2, reinterpret_cast<uchar*>(bimgYcocg.data() + 36)); // CFM_YCOCG_DXT5
		const IdTechImageDecodeResult decYcocg = decodeIdTechImage(QStringLiteral("wall_ycocg.bimage"), bimgYcocg, {});
		ok &= expect(decYcocg.decoded && decYcocg.image.width() == 16, "decode Doom 3 BFG .bimage CFM_YCOCG_DXT5");

		TextureExportOptions expOpts;
		expOpts.format = TextureExportFormat::Doom3Bimage;
		const TextureExportResult expRes = encodeTextureExport(img, expOpts);
		ok &= expect(expRes.succeeded && looksLikeDoom3Bimage(expRes.bytes), "encodeTextureExport Doom3Bimage profile");
	}

	// Call of Duty .iwi v6 (ARGB32)
	{
		QByteArray iwi;
		iwi.append("IWi", 3);
		iwi.append(char(6)); // v6
		iwi.append(char(0x01)); // ARGB32
		iwi.append(char(0)); // usage
		putLe16(&iwi, 4); // width
		putLe16(&iwi, 4); // height
		putLe16(&iwi, 1); // depth
		putLe32(&iwi, 28 + 4 * 4 * 4); // fileSizeForPicmip[0]
		putLe32(&iwi, 28 + 4 * 4 * 4);
		putLe32(&iwi, 28 + 4 * 4 * 4);
		putLe32(&iwi, 28 + 4 * 4 * 4);
		for (int i = 0; i < 16; ++i) {
			iwi.append(char(20)); // B
			iwi.append(char(140)); // G
			iwi.append(char(230)); // R
			iwi.append(char(255)); // A
		}
		ok &= expect(looksLikeCodIwi(iwi), "detect Call of Duty .iwi v6");
		const IdTechImageDecodeResult dec = decodeIdTechImage(QStringLiteral("images/brick.iwi"), iwi, {});
		ok &= expect(dec.decoded && dec.width == 4 && dec.height == 4 && dec.image.pixelColor(0, 0).red() == 230,
			"decode Call of Duty .iwi v6 ARGB32");
	}

	// Daikatana .wal v3 (9-mip embedded palette, 892-byte header)
	{
		QByteArray dkWal;
		dkWal.append(char(3)); // version 3
		putFixed(&dkWal, "e1m1_wall", 32);
		dkWal.append(3, '\0'); // pad[3]
		putLe32(&dkWal, 8); // width
		putLe32(&dkWal, 8); // height
		const quint32 mip0Off = 892;
		const quint32 mip1Off = mip0Off + 64;
		const quint32 mip2Off = mip1Off + 16;
		const quint32 mip3Off = mip2Off + 4;
		putLe32(&dkWal, mip0Off);
		putLe32(&dkWal, mip1Off);
		putLe32(&dkWal, mip2Off);
		putLe32(&dkWal, mip3Off);
		for (int m = 4; m < 9; ++m) { putLe32(&dkWal, 0); }
		putFixed(&dkWal, "e1m1_wall2", 32);
		putLe32(&dkWal, 0); // flags
		putLe32(&dkWal, 0); // contents
		for (int c = 0; c < 256; ++c) {
			dkWal.append(char(c));
			dkWal.append(char(255 - c));
			dkWal.append(char(64));
		}
		putLe32(&dkWal, 0); // value
		ok &= expect(dkWal.size() == 892, "Daikatana WAL v3 header exact 892 bytes");
		dkWal.append(QByteArray(64, char(200)));
		dkWal.append(QByteArray(16, char(200)));
		dkWal.append(QByteArray(4, char(200)));
		dkWal.append(QByteArray(1, char(200)));
		ok &= expect(looksLikeDaikatanaWal(dkWal), "detect Daikatana .wal v3");
		const IdTechImageDecodeResult dec = decodeIdTechImage(QStringLiteral("textures/e1m1_wall.wal"), dkWal, {});
		ok &= expect(dec.decoded && dec.width == 8 && dec.height == 8 && dec.image.pixelColor(0, 0).red() == 200,
			"decode Daikatana .wal v3 with embedded palette");
	}

	// DarkPlaces .spr32 (IDSP v32 RGBA8 multi-frame) + exportTexture
	{
		QImage f2(16, 16, QImage::Format_RGBA8888);
		f2.fill(QColor(40, 200, 120, 180));
		const QByteArray spr32 = encodeQuakeSprite32({img, f2}, {QPoint(-8, 8), QPoint(-8, 8)});
		ok &= expect(looksLikeQuakeSprite32(spr32), "detect DarkPlaces .spr32");
		const IdTechImageDecodeResult dec = decodeIdTechImage(QStringLiteral("progs/spark.spr32"), spr32, {});
		ok &= expect(dec.decoded && dec.frames.size() == 2 && dec.width == 16 && dec.frames[1].image.pixelColor(2, 2).green() == 200,
			"decode DarkPlaces .spr32 multi-frame RGBA8");

		TextureExportOptions expOpts;
		expOpts.format = TextureExportFormat::QuakeSprite32;
		const TextureExportResult expRes = encodeTextureExport(img, expOpts);
		ok &= expect(expRes.succeeded && looksLikeQuakeSprite32(expRes.bytes), "encodeTextureExport QuakeSprite32 profile");
	}

	// Hexen STARTUP (640x480 4-bit planar EGA/VGA = 153,648 bytes)
	{
		QByteArray startup(48 + 4 * 38400, '\0');
		// Color 1 = bright orange (6-bit VGA DAC: 58, 33, 6)
		startup[3] = 58; startup[4] = 33; startup[5] = 6;
		startup[48] = static_cast<char>(0xFF); // plane 0, first 8 pixels -> color index 1
		ok &= expect(looksLikeHexenStartup(QStringLiteral("STARTUP"), startup), "detect Hexen STARTUP");
		const IdTechImageDecodeResult dec = decodeIdTechImage(QStringLiteral("STARTUP"), startup, {});
		ok &= expect(dec.decoded && dec.width == 640 && dec.height == 480 && dec.image.pixelColor(0, 0).red() > 200,
			"decode Hexen STARTUP 640x480 4-bit planar");
	}

	// Special idTech 1/2 raw lumps: AUTOPAGE, TINTTAB, FOGMAP, conchars.lmp, colormap.lmp
	{
		const IdTechPalette pal = generatedIdTechPalette(QStringLiteral("doom"));
		const QByteArray autopage(320 * 158, char(42));
		const IdTechImageDecodeResult dAuto = decodeIdTechImage(QStringLiteral("AUTOPAGE"), autopage, pal);
		ok &= expect(dAuto.decoded && dAuto.width == 320 && dAuto.height == 158, "decode Heretic/Hexen AUTOPAGE");

		const QByteArray tinttab(256 * 256, char(77));
		const IdTechImageDecodeResult dTint = decodeIdTechImage(QStringLiteral("TINTTAB"), tinttab, pal);
		ok &= expect(dTint.decoded && dTint.width == 256 && dTint.height == 256, "decode Heretic/Hexen TINTTAB");

		const QByteArray fogmap(34 * 256, char(55));
		const IdTechImageDecodeResult dFog = decodeIdTechImage(QStringLiteral("FOGMAP"), fogmap, pal);
		ok &= expect(dFog.decoded && dFog.width == 256 && dFog.height == 34, "decode Hexen FOGMAP");

		QByteArray conchars(128 * 128, char(12));
		conchars[0] = char(0); // transparent
		const IdTechImageDecodeResult dCon = decodeIdTechImage(QStringLiteral("gfx/conchars.lmp"), conchars, generatedIdTechPalette(QStringLiteral("quake")));
		ok &= expect(dCon.decoded && dCon.width == 128 && dCon.height == 128 && dCon.image.pixelColor(0, 0).alpha() == 0,
			"decode Quake conchars.lmp with index-0 transparency");

		const QByteArray qcmap(64 * 256, char(33));
		const IdTechImageDecodeResult dQcm = decodeIdTechImage(QStringLiteral("gfx/colormap.lmp"), qcmap, generatedIdTechPalette(QStringLiteral("quake")));
		ok &= expect(dQcm.decoded && dQcm.width == 256 && dQcm.height == 64, "decode Quake colormap.lmp");
	}

	// ZDoom FON1 & FON2 (PackBits RLE)
	{
		QByteArray fon1;
		fon1.append("FON1", 4);
		putLe16(&fon1, 4); // charW
		putLe16(&fon1, 4); // charH
		// 256 glyphs * 16 pixels = 4096 pixels; encode as 32 runs of 128 pixels of index 1
		for (int i = 0; i < 32; ++i) {
			fon1.append(static_cast<char>(-127)); // repeat 128 times
			fon1.append(char(1));
		}
		ok &= expect(looksLikeZDoomFont(fon1), "detect ZDoom FON1");
		const IdTechImageDecodeResult dFon1 = decodeIdTechImage(QStringLiteral("CONFONT"), fon1, {});
		ok &= expect(dFon1.decoded && dFon1.width == 64 && dFon1.height == 64, "decode ZDoom FON1 console font");

		QByteArray fon2;
		fon2.append("FON2", 4);
		putLe16(&fon2, 8); // charH
		fon2.append(char('A')); // firstChar
		fon2.append(char('B')); // lastChar (2 glyphs)
		fon2.append(char(1)); // constantWidth
		fon2.append(char(0)); // shadingType
		fon2.append(char(2)); // palSize = 3 entries (0, 1, 2)
		fon2.append(char(0)); // flags (no kerning)
		putLe16(&fon2, 4); // constant width = 4
		// Palette: 3 RGB triples
		fon2.append(QByteArray("\x00\x00\x00\xE8\x84\x1A\xFF\xFF\xFF", 9));
		// 2 glyphs * 4 * 8 = 64 pixels -> repeat 64 times index 1
		fon2.append(static_cast<char>(-63));
		fon2.append(char(1));
		ok &= expect(looksLikeZDoomFont(fon2), "detect ZDoom FON2");
		const IdTechImageDecodeResult dFon2 = decodeIdTechImage(QStringLiteral("BIGFONT"), fon2, {});
		ok &= expect(dFon2.decoded && dFon2.width >= 8 && dFon2.height >= 8, "decode ZDoom FON2 big font");
	}

	return ok;
}

// ---------------------------------------------------------------------------
// 3. 3D Models: Kingpin MDX, Daikatana DKM v1/v2, DarkPlaces DPM, BFG BASE/BMD5
// ---------------------------------------------------------------------------

bool testModels()
{
	bool ok = true;

	// Kingpin IDPX v4 (.mdx)
	{
		QByteArray mdx;
		mdx.append("IDPX", 4);
		putLe32(&mdx, 4); // version (+4)
		putLe32(&mdx, 64); // skinW (+8)
		putLe32(&mdx, 64); // skinH (+12)
		const quint32 frameSize = 40 + 3 * 4; // 52 (+16)
		putLe32(&mdx, frameSize);
		putLe32(&mdx, 1); // numSkins (+20)
		putLe32(&mdx, 3); // numVerts (+24)
		putLe32(&mdx, 1); // numTris (+28)
		putLe32(&mdx, 0); // numGlCmds (+32)
		putLe32(&mdx, 1); // numFrames (+36)
		putLe32(&mdx, 0); // numSfxDefines (+40)
		putLe32(&mdx, 0); // numSfxEntries (+44)
		putLe32(&mdx, 1); // numSubObjects (+48)
		const quint32 ofsSkins = 92;
		const quint32 ofsTris = ofsSkins + 64;
		const quint32 ofsFrames = ofsTris + 12;
		const quint32 ofsEnd = ofsFrames + frameSize;
		putLe32(&mdx, ofsSkins); // +52
		putLe32(&mdx, ofsTris); // +56
		putLe32(&mdx, ofsFrames); // +60
		putLe32(&mdx, ofsEnd); // ofsGlCmds (+64)
		putLe32(&mdx, 0); // ofsVertexInfo (+68)
		putLe32(&mdx, 0); // ofsSfxDefines (+72)
		putLe32(&mdx, 0); // ofsSfxEntries (+76)
		putLe32(&mdx, 0); // ofsBBoxFrames (+80)
		putLe32(&mdx, 0); // ofsDummyEnd (+84)
		putLe32(&mdx, ofsEnd); // +88
		ok &= expect(mdx.size() == 92, "Kingpin MDX header 92 bytes");
		putFixed(&mdx, "models/thug/skin.pcx", 64);
		// 1 triangle (3 verts + 3 st indices)
		putLe16(&mdx, 0); putLe16(&mdx, 1); putLe16(&mdx, 2);
		putLe16(&mdx, 0); putLe16(&mdx, 1); putLe16(&mdx, 2);
		// 1 frame: scale(3f) + translate(3f) + name[16] + 3 verts (x,y,z,normalIdx)
		putLeF32(&mdx, 1.0f); putLeF32(&mdx, 1.0f); putLeF32(&mdx, 1.0f);
		putLeF32(&mdx, 0.0f); putLeF32(&mdx, 0.0f); putLeF32(&mdx, 0.0f);
		putFixed(&mdx, "idle01", 16);
		mdx.append(QByteArray("\x00\x00\x00\x00\x10\x00\x00\x00\x00\x10\x00\x00", 12));

		ok &= expect(detectModelMeshFormat(QStringLiteral("models/thug/body.mdx"), mdx) == ModelMeshFormat::KingpinMdx,
			"detect Kingpin IDPX .mdx (distinct from Wolf:ET MDXW)");
		const ModelMesh m = decodeModelMesh(QStringLiteral("models/thug/body.mdx"), mdx);
		ok &= expect(m.isValid() && m.format == ModelMeshFormat::KingpinMdx && !m.surfaces.isEmpty() && m.surfaces.first().triangles.size() == 1,
			"decode Kingpin IDPX .mdx geometry");
		const AssetAnalysis aa = analyzeAssetBytes(QStringLiteral("models/thug/body.mdx"), mdx);
		ok &= expect(aa.kind == AssetPreviewKind::Model && aa.modelFormat.contains(QStringLiteral("Kingpin")),
			"analyzeAssetBytes identifies Kingpin MDX");
	}

	// Daikatana DKMD v2 (.dkm) with 11/10/11-bit packed vertex coordinates
	{
		QByteArray dkm;
		dkm.append("DKMD", 4);
		putLe32(&dkm, 2); // version 2 (+4)
		putLeF32(&dkm, 0.0f); putLeF32(&dkm, 0.0f); putLeF32(&dkm, 0.0f); // origin (+8)
		const quint32 frameSize = 40 + 3 * 5; // 55 (+20)
		putLe32(&dkm, frameSize); // framesize (+20)
		putLe32(&dkm, 1); // numSkins (+24)
		putLe32(&dkm, 3); // numXyz (+28)
		putLe32(&dkm, 3); // numSt (+32)
		putLe32(&dkm, 1); // numTris (+36)
		putLe32(&dkm, 0); // numGlCmds (+40)
		putLe32(&dkm, 1); // numFrames (+44)
		putLe32(&dkm, 1); // numSurfaces (+48)
		const quint32 ofsSkins = 100;
		const quint32 ofsSt = ofsSkins + 64;
		const quint32 ofsTris = ofsSt + 3 * 4;
		const quint32 ofsFrames = ofsTris + 12;
		const quint32 ofsEnd = ofsFrames + frameSize;
		putLe32(&dkm, ofsSkins); // +52
		putLe32(&dkm, ofsSt); // +56
		putLe32(&dkm, ofsTris); // +60
		putLe32(&dkm, ofsFrames); // +64
		putLe32(&dkm, ofsEnd); // ofsGlCmds (+68)
		putLe32(&dkm, ofsEnd); // ofsSurfaces (+72)
		putLe32(&dkm, ofsEnd); // ofsEnd (+76)
		while (dkm.size() < 100) { dkm.append('\0'); }
		putFixed(&dkm, "skins/hiro.wal", 64);
		// ST coords (3 * 2x int16)
		putLe16(&dkm, 0); putLe16(&dkm, 0);
		putLe16(&dkm, 64); putLe16(&dkm, 0);
		putLe16(&dkm, 0); putLe16(&dkm, 64);
		// 1 triangle (12 bytes: 3*u16 xyz + 3*u16 st)
		putLe16(&dkm, 0); putLe16(&dkm, 1); putLe16(&dkm, 2);
		putLe16(&dkm, 0); putLe16(&dkm, 1); putLe16(&dkm, 2);
		// 1 frame
		putLeF32(&dkm, 1.0f); putLeF32(&dkm, 1.0f); putLeF32(&dkm, 1.0f);
		putLeF32(&dkm, 0.0f); putLeF32(&dkm, 0.0f); putLeF32(&dkm, 0.0f);
		putFixed(&dkm, "idle01", 16);
		auto packV2 = [](quint32 x, quint32 y, quint32 z) -> quint32 {
			return (x & 0x7FFu) | ((y & 0x3FFu) << 11) | ((z & 0x7FFu) << 21);
		};
		putLe32(&dkm, packV2(0, 0, 0)); dkm.append(char(0));
		putLe32(&dkm, packV2(32, 0, 0)); dkm.append(char(0));
		putLe32(&dkm, packV2(0, 32, 0)); dkm.append(char(0));

		ok &= expect(detectModelMeshFormat(QStringLiteral("models/hiro.dkm"), dkm) == ModelMeshFormat::DaikatanaDkm,
			"detect Daikatana DKMD v2 .dkm");
		const ModelMesh m = decodeModelMesh(QStringLiteral("models/hiro.dkm"), dkm);
		ok &= expect(m.isValid() && m.format == ModelMeshFormat::DaikatanaDkm && !m.surfaces.isEmpty() && m.surfaces.first().triangles.size() == 1,
			"decode Daikatana DKMD v2 .dkm geometry");
	}

	// DarkPlaces DPM (big-endian skeletal model)
	{
		QByteArray dpm;
		putFixed(&dpm, "DARKPLACESMODEL", 16);
		putBe32(&dpm, 2); // type 2 (+16)
		const int fileSizePos = dpm.size();
		putBe32(&dpm, 0); // filesize (+20)
		for (int i = 0; i < 8; ++i) { putBeF32(&dpm, 0.0f); } // mins/maxs/radii (+24..+55)
		putBe32(&dpm, 1); // numBones (+56)
		putBe32(&dpm, 1); // numMeshes (+60)
		putBe32(&dpm, 1); // numFrames (+64)
		const quint32 ofsBones = 80;
		const quint32 ofsMeshes = ofsBones + 40; // dpmbone_t = 40B
		const quint32 ofsVerts = ofsMeshes + 56; // dpmmesh_t = 56B
		// 3 verts, each numBones(4) + 1 dpmbonevert_t(32) = 36 bytes -> 108 bytes
		const quint32 ofsTexCoords = ofsVerts + 108;
		const quint32 ofsIndices = ofsTexCoords + 3 * 8; // 24 bytes
		const quint32 ofsFrames = ofsIndices + 3 * 4; // 12 bytes
		const quint32 ofsBonePose = ofsFrames + 68; // dpmframe_t = 68B
		const quint32 totalSize = ofsBonePose + 48; // 1 bone pose = 48B
		putBe32(&dpm, ofsBones); // +68
		putBe32(&dpm, ofsMeshes); // +72
		putBe32(&dpm, ofsFrames); // +76
		ok &= expect(dpm.size() == 80, "DarkPlaces DPM header 80 bytes");
		// Bone 0 (40B)
		putFixed(&dpm, "root", 32);
		putBe32(&dpm, quint32(-1));
		putBe32(&dpm, 0);
		// Mesh 0 (56B)
		putFixed(&dpm, "skins/dp_tex", 32);
		putBe32(&dpm, 3); // numVerts
		putBe32(&dpm, 1); // numTris
		putBe32(&dpm, ofsVerts);
		putBe32(&dpm, ofsTexCoords);
		putBe32(&dpm, ofsIndices);
		putBe32(&dpm, 0); // ofsGroupIds
		// 3 vertices (each numBones=1 + 32B dpmbonevert_t)
		const float coords[3][3] = {{0.0f, 0.0f, 0.0f}, {16.0f, 0.0f, 0.0f}, {0.0f, 16.0f, 0.0f}};
		for (int v = 0; v < 3; ++v) {
			putBe32(&dpm, 1);
			putBeF32(&dpm, coords[v][0]); putBeF32(&dpm, coords[v][1]); putBeF32(&dpm, coords[v][2]);
			putBeF32(&dpm, 1.0f);
			putBeF32(&dpm, 0.0f); putBeF32(&dpm, 0.0f); putBeF32(&dpm, 1.0f);
			putBe32(&dpm, 0);
		}
		// 3 texcoords (24B)
		putBeF32(&dpm, 0.0f); putBeF32(&dpm, 0.0f);
		putBeF32(&dpm, 1.0f); putBeF32(&dpm, 0.0f);
		putBeF32(&dpm, 0.0f); putBeF32(&dpm, 1.0f);
		// 3 indices (12B)
		putBe32(&dpm, 0); putBe32(&dpm, 1); putBe32(&dpm, 2);
		// Frame 0 (68B)
		putFixed(&dpm, "stand", 32);
		for (int i = 0; i < 8; ++i) { putBeF32(&dpm, 0.0f); }
		putBe32(&dpm, ofsBonePose);
		// Bone 0 identity 3x4 pose matrix (48B)
		const float idMat[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0};
		for (float m : idMat) { putBeF32(&dpm, m); }
		qToBigEndian<quint32>(quint32(dpm.size()), reinterpret_cast<uchar*>(dpm.data() + fileSizePos));
		ok &= expect(quint32(dpm.size()) == totalSize, "DarkPlaces DPM synthetic size check");

		ok &= expect(detectModelMeshFormat(QStringLiteral("models/dp.dpm"), dpm) == ModelMeshFormat::DarkPlacesDpm,
			"detect DarkPlaces DPM");
		const ModelMesh m = decodeModelMesh(QStringLiteral("models/dp.dpm"), dpm);
		ok &= expect(m.isValid() && m.format == ModelMeshFormat::DarkPlacesDpm && !m.surfaces.isEmpty() && m.surfaces.first().triangles.size() == 1 && m.skeleton.joints.size() == 1,
			"decode DarkPlaces DPM skeletal geometry");
	}

	// Doom 3 BFG .bmd5mesh + .md5camera guard
	{
		QByteArray bmesh;
		bmesh.append("MD5", 3);
		bmesh.append(char(107)); // version 107
		putBe32(&bmesh, 0); putBe32(&bmesh, 0); // timestamp (8B)
		putBe32(&bmesh, 1); // numJoints
		// Joint 0: LE string len + "root", int16_be parent (-1)
		putLe32(&bmesh, 4); bmesh.append("root", 4);
		putBe16(&bmesh, quint16(-1));
		// Default pose: numPoses=1, quat xyzw + trans xyz (28B)
		putBe32(&bmesh, 1);
		putBeF32(&bmesh, 0.0f); putBeF32(&bmesh, 0.0f); putBeF32(&bmesh, 0.0f); putBeF32(&bmesh, 1.0f);
		putBeF32(&bmesh, 0.0f); putBeF32(&bmesh, 0.0f); putBeF32(&bmesh, 0.0f);
		// 1 mesh
		putBe32(&bmesh, 1);
		putLe32(&bmesh, 11); bmesh.append("models/test", 11);
		putBe32(&bmesh, 3); // numVerts
		putBe32(&bmesh, 1); // numTris
		const float verts[3][3] = {{0,0,0}, {16,0,0}, {0,16,0}};
		for (int v = 0; v < 3; ++v) {
			putBeF32(&bmesh, verts[v][0]); putBeF32(&bmesh, verts[v][1]); putBeF32(&bmesh, verts[v][2]);
			putBeF32(&bmesh, 0.0f); putBeF32(&bmesh, 0.0f); // u, v
			bmesh.append(QByteArray("\xFF\xFF\xFF\xFF\xFF\x00\x00\x00\x00\x00\x00\x00", 12)); // color, weights, joints
		}
		putBe16(&bmesh, 0); putBe16(&bmesh, 1); putBe16(&bmesh, 2);

		ok &= expect(detectModelMeshFormat(QStringLiteral("generated/rendermodels/imp.bmd5mesh"), bmesh) == ModelMeshFormat::Bmd5Mesh,
			"detect Doom 3 BFG .bmd5mesh");
		const ModelMesh m = decodeModelMesh(QStringLiteral("generated/rendermodels/imp.bmd5mesh"), bmesh);
		ok &= expect(m.isValid() && m.format == ModelMeshFormat::Bmd5Mesh && !m.surfaces.isEmpty() && m.surfaces.first().triangles.size() == 1,
			"decode Doom 3 BFG .bmd5mesh");

		// Guard: .md5camera must NOT mis-detect as Md5Anim
		const QByteArray camText("MD5Version 10\nnumFrames 2\nframeRate 24\nnumCuts 0\ncamera {\n\t( 0 0 0 ) ( 0 0 0 ) 90\n}\n");
		ok &= expect(detectModelMeshFormat(QStringLiteral("cameras/intro.md5camera"), camText) == ModelMeshFormat::Unknown,
			".md5camera is not misclassified as Md5Anim");
	}

	return ok;
}

// ---------------------------------------------------------------------------
// 4. Audio & Music: PC Speaker synth, RIFF MIDI (.rmi), Tracker (.mod/.s3m/.xm/.it)
// ---------------------------------------------------------------------------

bool testAudioAndMusic()
{
	bool ok = true;
	QString err;

	// Doom PC speaker (DP*) explicit square-wave synthesis while keeping analyzeAsset metadata-only
	{
		QByteArray dp;
		putLe16(&dp, 0); // format 0 = PC speaker
		putLe16(&dp, 16); // 16 tones
		for (int i = 0; i < 16; ++i) { dp.append(char(40 + i * 2)); }
		ok &= expect(looksLikeDoomPcSpeaker(dp), "detect Doom PC speaker lump");
		const AudioClipResult synth = synthesizeDoomPcSpeakerClip(dp, 22050);
		ok &= expect(synth.succeeded() && synth.clip.sampleRate == 22050 && synth.clip.frameCount() > 2000,
			"synthesizeDoomPcSpeakerClip produces square-wave PCM");
		// Verify existing metadata-only regression contract on analyzeAssetBytes
		const AssetAnalysis aa = analyzeAssetBytes(QStringLiteral("DPPISTOL"), dp);
		ok &= expect(aa.kind == AssetPreviewKind::Audio && !aa.audioWavExportSupported && !aa.audioQtPlaybackCandidate,
			"DP* analyzeAssetBytes retains existing metadata-only contract");
	}

	// RIFF MIDI (.rmi) unwrap + inspect + convert to MUS
	{
		// Minimal valid SMF format-0 MIDI
		QByteArray smf;
		smf.append("MThd", 4);
		putBe32(&smf, 6);
		putBe16(&smf, 0); // format 0
		putBe16(&smf, 1); // 1 track
		putBe16(&smf, 140); // ticks/quarter
		QByteArray trk;
		trk.append(QByteArray("\x00\x90\x3C\x64\x40\x80\x3C\x00\x00\xFF\x2F\x00", 12));
		smf.append("MTrk", 4);
		putBe32(&smf, quint32(trk.size()));
		smf.append(trk);

		QByteArray rmi;
		rmi.append("RIFF", 4);
		putLe32(&rmi, quint32(4 + 8 + smf.size()));
		rmi.append("RMID", 4);
		rmi.append("data", 4);
		putLe32(&rmi, quint32(smf.size()));
		rmi.append(smf);

		ok &= expect(looksLikeRiffMidi(rmi) && looksLikeStandardMidi(rmi), "detect RIFF MIDI (.rmi)");
		ok &= expect(unwrapRiffMidi(rmi) == smf, "unwrapRiffMidi extracts exact SMF payload");
		MidiSequenceInfo info;
		ok &= expect(inspectStandardMidi(rmi, &info) && info.noteOnCount == 1, "inspectStandardMidi parses .rmi");
		const QByteArray mus = convertMidiToDoomMus(rmi, &err);
		ok &= expect(looksLikeDoomMus(mus), "convertMidiToDoomMus converts .rmi to Doom MUS");
		const AssetAnalysis aa = analyzeAssetBytes(QStringLiteral("music/theme.rmi"), rmi);
		ok &= expect(aa.kind == AssetPreviewKind::Audio && aa.audioFormat == QStringLiteral("RMI"),
			"analyzeAssetBytes recognizes RIFF MIDI (.rmi)");
	}

	// Tracker modules: MOD, S3M, XM, IT
	{
		QByteArray mod(1084, '\0');
		std::memcpy(mod.data(), "E1M1 TRACKER", 12);
		mod[950] = 4; // song length
		std::memcpy(mod.data() + 1080, "M.K.", 4);
		TrackerModuleInfo ti;
		ok &= expect(looksLikeTrackerModule(QStringLiteral("music/e1m1.mod"), mod)
			&& inspectTrackerModule(QStringLiteral("music/e1m1.mod"), mod, &ti)
			&& ti.formatId == QStringLiteral("mod") && ti.channels == 4,
			"inspect ProTracker .mod");

		QByteArray s3m(96, '\0');
		std::memcpy(s3m.data(), "S3M SONG", 8);
		s3m[28] = 0x1A; s3m[29] = 16;
		std::memcpy(s3m.data() + 44, "SCRM", 4);
		ok &= expect(inspectTrackerModule(QStringLiteral("music/level.s3m"), s3m, &ti) && ti.formatId == QStringLiteral("s3m"),
			"inspect ScreamTracker 3 .s3m");

		QByteArray xm(80, '\0');
		std::memcpy(xm.data(), "Extended Module: ", 17);
		std::memcpy(xm.data() + 17, "XM TITLE", 8);
		xm[37] = 0x1A;
		qToLittleEndian<quint16>(0x0104, reinterpret_cast<uchar*>(xm.data() + 58));
		qToLittleEndian<quint16>(8, reinterpret_cast<uchar*>(xm.data() + 68)); // 8 channels
		ok &= expect(inspectTrackerModule(QStringLiteral("music/boss.xm"), xm, &ti)
			&& ti.formatId == QStringLiteral("xm") && ti.channels == 8,
			"inspect FastTracker II .xm");

		QByteArray it(192, '\0');
		std::memcpy(it.data(), "IMPM", 4);
		std::memcpy(it.data() + 4, "IT THEME", 8);
		ok &= expect(inspectTrackerModule(QStringLiteral("music/title.it"), it, &ti) && ti.formatId == QStringLiteral("it"),
			"inspect Impulse Tracker .it");

		const AssetAnalysis aa = analyzeAssetBytes(QStringLiteral("music/boss.xm"), xm);
		ok &= expect(aa.kind == AssetPreviewKind::Audio && aa.audioFormat == QStringLiteral("XM"),
			"analyzeAssetBytes inspects tracker module");
	}

	return ok;
}

// ---------------------------------------------------------------------------
// 5. Fonts: Q3/RtCW/Doom 3 fontInfo_t .dat & Doom 3 BFG idFont .dat
// ---------------------------------------------------------------------------

bool testFonts()
{
	bool ok = true;

	// Quake III / Doom 3 fontInfo_t (20,548 bytes)
	{
		FontDatDocument doc;
		doc.fontName = QStringLiteral("fonts/q3_hud");
		doc.glyphScale = 1.0f;
		doc.glyphs.resize(256);
		for (int c = 32; c < 127; ++c) {
			doc.glyphs[c].code = c;
			doc.glyphs[c].width = 12;
			doc.glyphs[c].height = 16;
			doc.glyphs[c].horizAdvance = 13;
			doc.glyphs[c].baseline = 13;
			doc.glyphs[c].s = 0.0f; doc.glyphs[c].t = 0.0f;
			doc.glyphs[c].s2 = 0.1f; doc.glyphs[c].t2 = 0.1f;
			doc.glyphs[c].shaderName = QStringLiteral("fonts/fontImage_0_24.tga");
		}
		const QByteArray bytes = encodeQ3FontInfoBytes(doc);
		ok &= expect(bytes.size() == 20548, "Q3 fontInfo_t exact size 20,548 bytes");
		ok &= expect(looksLikeQ3FontInfoBytes(QStringLiteral("fonts/fontImage_24.dat"), bytes), "detect Q3 fontInfo_t");
		const FontDatParseResult parsed = parseFontDatBytes(bytes);
		ok &= expect(parsed.parsed && parsed.document.formatVariant == QStringLiteral("idtech34-fontinfo") && parsed.document.activeGlyphCount() == 95,
			"parse Q3/Doom 3 fontInfo_t");
		const QStringList cands = fontDatAtlasCandidates(QStringLiteral("fonts/fontImage_24.dat"), &parsed.document);
		ok &= expect(!cands.isEmpty() && cands.first().contains(QStringLiteral("fontImage_0_24")),
			"fontDatAtlasCandidates prioritizes glyph shaderName");
	}

	// Doom 3 BFG idFont ("FON*" big-endian)
	{
		QByteArray bfg;
		bfg.append("FON*", 4); // magic
		putBe16(&bfg, 24); // pointSize
		putBe16(&bfg, 20); // ascender
		putBe16(&bfg, 4); // descender
		putBe16(&bfg, 2); // numGlyphs
		// 2 glyphs (10 bytes each: width, height, top, left, xSkip, pad, s(u16), t(u16))
		for (int i = 0; i < 2; ++i) {
			bfg.append(char(12)); // width
			bfg.append(char(16)); // height
			bfg.append(char(14)); // top
			bfg.append(char(0)); // left
			bfg.append(char(13)); // xSkip
			bfg.append(char(0)); // pad
			putBe16(&bfg, quint16(i * 16)); // s
			putBe16(&bfg, 0); // t
		}
		// charIndex table: 2 * uint32
		putBe32(&bfg, quint32('A'));
		putBe32(&bfg, quint32('B'));
		ok &= expect(looksLikeQ3FontInfoBytes(QStringLiteral("generated/fonts/hud.dat"), bfg), "detect Doom 3 BFG idFont");
		const FontDatParseResult parsed = parseFontDatBytes(bfg);
		ok &= expect(parsed.parsed && parsed.document.formatVariant == QStringLiteral("doom3-bfg-idfont") && parsed.document.activeGlyphCount() == 2,
			"parse Doom 3 BFG idFont binary");
	}

	return ok;
}

// ---------------------------------------------------------------------------
// 6. BSPs, idTech 1-4 Inspectors & Text/Decl/Script Recognition
// ---------------------------------------------------------------------------

bool testBspsAndInspectors()
{
	bool ok = true;

	// Call of Duty 1/UO IBSP v59 (33 lumps)
	{
		QByteArray codBsp;
		codBsp.append("IBSP", 4);
		putLe32(&codBsp, 59);
		const quint32 headerEnd = 8 + 33 * 8;
		for (int i = 0; i < 33; ++i) {
			if (i == 29) { // Entities lump
				putLe32(&codBsp, headerEnd);
				putLe32(&codBsp, 32);
			} else {
				putLe32(&codBsp, 0);
				putLe32(&codBsp, 0);
			}
		}
		codBsp.append(QByteArray("{\"classname\" \"worldspawn\"}\n     ", 32));
		const BspInspection ins = inspectBspBytes(QStringLiteral("maps/mp/mp_carentan.bsp"), codBsp);
		ok &= expect(ins.valid && ins.version == 59 && ins.lumps.size() == 33 && ins.detailLines.join('\n').contains(QStringLiteral("Call of Duty")),
			"inspect Call of Duty IBSP v59 (33 lumps)");
	}

	// Soldier of Fortune IBSP v46 (Quake II-style 19+ lump layout vs Q3 17 lumps)
	{
		QByteArray sofBsp;
		sofBsp.append("IBSP", 4);
		putLe32(&sofBsp, 46);
		const quint32 headerEnd = 8 + 20 * 8;
		for (int i = 0; i < 20; ++i) {
			if (i == 0) {
				putLe32(&sofBsp, headerEnd);
				putLe32(&sofBsp, 32);
			} else if (i == 17) {
				putLe32(&sofBsp, headerEnd + 32);
				putLe32(&sofBsp, 16);
			} else {
				putLe32(&sofBsp, 0);
				putLe32(&sofBsp, 0);
			}
		}
		sofBsp.append(QByteArray("{\"classname\" \"worldspawn\"}\n     ", 32));
		sofBsp.append(QByteArray(16, '\0'));
		const BspInspection ins = inspectBspBytes(QStringLiteral("maps/nyc1.bsp"), sofBsp);
		ok &= expect(ins.valid && ins.family == BspFamily::Quake2 && ins.lumps.size() >= 19 && ins.detailLines.join('\n').contains(QStringLiteral("Soldier of Fortune")),
			"inspect Soldier of Fortune IBSP v46");
	}

	// Binary inspectors across idTech 1-4
	{
		// Wildcard .aas48 & .aas_cyberdemon
		const QByteArray dewmAas("DewmAAS \"1.07\"\n\nsettings {\n\tbboxes { ( -24 -24 0 ) - ( 24 24 82 ) }\n}\n");
		const IdTechAssetInspection iAas = inspectIdTechAssetBytes(QStringLiteral("maps/game/mars_city1.aas48"), dewmAas);
		ok &= expect(iAas.recognized && iAas.formatId == QStringLiteral("aas"), "inspect wildcard .aas48");
		const IdTechAssetInspection iAas2 = inspectIdTechAssetBytes(QStringLiteral("maps/hell.aas_cyberdemon"), dewmAas);
		ok &= expect(iAas2.recognized && iAas2.formatId == QStringLiteral("aas"), "inspect wildcard .aas_cyberdemon");

		// Boom ANIMATED & SWITCHES
		QByteArray anim;
		anim.append(char(1)); // texture
		putFixed(&anim, "FWATER4", 9);
		putFixed(&anim, "FWATER1", 9);
		putLe32(&anim, 8);
		anim.append(char(0xFF)); // terminator
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("ANIMATED"), anim).recognized, "inspect Boom ANIMATED");

		QByteArray sw;
		putFixed(&sw, "SW1BRCOM", 9);
		putFixed(&sw, "SW2BRCOM", 9);
		putLe16(&sw, 3); // commercial
		sw.append(QByteArray(20, '\0')); // type 0 terminator
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("SWITCHES"), sw).recognized, "inspect Boom SWITCHES");

		// Doom BLOCKMAP, REJECT, GL_VERT, DEMO1
		QByteArray bm;
		putLe16(&bm, 0); putLe16(&bm, 0); putLe16(&bm, 2); putLe16(&bm, 2);
		for (int i = 0; i < 4; ++i) { putLe16(&bm, 8); }
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("BLOCKMAP"), bm).recognized, "inspect Doom BLOCKMAP");
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("REJECT"), QByteArray(8, '\0')).recognized, "inspect Doom REJECT");
		QByteArray glv("gNd2", 4);
		putLe32(&glv, 0); putLe32(&glv, 0);
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("GL_VERT"), glv).recognized, "inspect GL_VERT gNd2");
		QByteArray doomDemo;
		doomDemo.append(char(109)); // v1.9
		doomDemo.append(char(3)); // skill 3 (UV)
		doomDemo.append(char(1)); // E1
		doomDemo.append(char(1)); // M1
		doomDemo.append(QByteArray(9, '\0'));
		doomDemo[9] = char(1); // player 1 present
		doomDemo.append(QByteArray(16, '\0'));
		doomDemo.append(char(0x80)); // end marker
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("DEMO1"), doomDemo).recognized, "inspect Doom DEMO1");

		// Strife SCRIPT01 (exact 1516-byte record)
		QByteArray script01(1516, '\0');
		qToLittleEndian<quint32>(1u, reinterpret_cast<uchar*>(script01.data()));
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("SCRIPT01"), script01).recognized, "inspect Strife SCRIPT01");

		// Raven ICARUS .ibi
		QByteArray ibi("IBI\0", 4);
		putLeF32(&ibi, 1.57f);
		ibi.append(16, '\0');
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("scripts/yavin/intro.ibi"), ibi).recognized, "inspect Raven ICARUS .ibi");

		// Bink .bik & Smacker .smk
		QByteArray bik("BIKi", 4);
		putLe32(&bik, 1024); putLe32(&bik, 30); putLe32(&bik, 64); putLe32(&bik, 30);
		putLe32(&bik, 640); putLe32(&bik, 480); putLe32(&bik, 30); putLe32(&bik, 1); putLe32(&bik, 0); putLe32(&bik, 1);
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("video/logo.bik"), bik).recognized, "inspect Bink .bik");
		QByteArray smk("SMK2", 4);
		putLe32(&smk, 320); putLe32(&smk, 200); putLe32(&smk, 60); putLe32(&smk, 33);
		smk.append(QByteArray(84, '\0'));
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("video/intro.smk"), smk).recognized, "inspect Smacker .smk");

		// Doom 3 BFG .bswf, ETQW .mega, idTech4 .md5camera, .demo, SoF .ghb, SiN .sbm
		QByteArray bswf(24, '\0');
		putBe32(&bswf, 0); putBe32(&bswf, 0);
		putBeF32(&bswf, 0.0f); putBeF32(&bswf, 0.0f); putBeF32(&bswf, 1280.0f); putBeF32(&bswf, 720.0f);
		putBe16(&bswf, 60); putBe16(&bswf, 2);
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("generated/swf/hud.bswf"), bswf).recognized, "inspect Doom 3 BFG .bswf");

		QByteArray mega;
		putLe32(&mega, 1); // version
		putLe32(&mega, 128); // tileSize
		putLe32(&mega, 15); // xLog2 -> 32768
		putLe32(&mega, 15); // yLog2 -> 32768
		putLe32(&mega, 8); // numLevels
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("megatextures/valley.mega"), mega).recognized, "inspect ETQW .mega");

		const QByteArray cam("MD5Version 10\nnumFrames 4\nframeRate 24\nnumCuts 1\ncuts {\n\t2\n}\ncamera {\n\t( 0 0 0 ) ( 0 0 0 ) 90\n}\n");
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("cameras/cut.md5camera"), cam).formatId == QStringLiteral("md5camera"),
			"inspect idTech4 .md5camera");

		QByteArray d3Demo(20, '\0');
		d3Demo[0] = 0; // DS_RENDERDEMO
		putLe32(&d3Demo, 1842);
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("demos/demo000.demo"), d3Demo).recognized, "inspect idTech4 .demo");

		QByteArray ghb("GHOUL\0\0\0", 8);
		ghb.append(QByteArray(32, '\0'));
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("ghoul/enemy/head.ghb"), ghb).recognized, "inspect SoF .ghb");

		QByteArray sbm("SBM\0", 4);
		putLe32(&sbm, 1); sbm.append(QByteArray(24, '\0'));
		ok &= expect(inspectIdTechAssetBytes(QStringLiteral("models/blade.sbm"), sbm).recognized, "inspect SiN .sbm");
	}

	// Text/decl/script recognition & shared format catalog filters
	{
		for (const QString& path : {
			QStringLiteral("materials/base.mtr"), QStringLiteral("sound/weapons.sndshd"),
			QStringLiteral("guis/mainmenu.gui"), QStringLiteral("maps/mp/mp_harbor.gsc"),
			QStringLiteral("models/weapons/colt.tik"), QStringLiteral("patch/mod.deh"),
			QStringLiteral("patch/boom.bex"), QStringLiteral("zscript/actor.zs"),
			QStringLiteral("maps/e1m1.rtlights"), QStringLiteral("glprogs/bumpy.vfp")}) {
			ok &= expect(assetPreviewKindForPath(path) == AssetPreviewKind::Text, "idTech 1-4 text/decl path recognized");
		}
		for (const QString& lump : {QStringLiteral("MAPINFO"), QStringLiteral("DECORATE"), QStringLiteral("ZSCRIPT"), QStringLiteral("DEHACKED")}) {
			ok &= expect(assetPreviewKindForEntry(lump, QStringLiteral("wad-lump")) == AssetPreviewKind::Text,
				"extensionless WAD text lump recognized");
		}
		const QString imgFilter = assetImageOpenFilter();
		ok &= expect(imgFilter.contains(QStringLiteral("*.bimage")) && imgFilter.contains(QStringLiteral("*.iwi"))
			&& imgFilter.contains(QStringLiteral("*.spr32")), "assetImageOpenFilter includes Round 2 texture formats");
		const QString pkgFilter = assetPackageOpenFilter();
		ok &= expect(pkgFilter.contains(QStringLiteral("*.adat")) && pkgFilter.contains(QStringLiteral("*.iwd"))
			&& pkgFilter.contains(QStringLiteral("*.pke")), "assetPackageOpenFilter includes Round 2 archive formats");
		ok &= expect(textureExportProfiles().size() >= 29, "29+ total native texture export profiles");
	}

	return ok;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir tmp;
	if (!expect(tmp.isValid(), "create temp dir")) { return EXIT_FAILURE; }

	bool ok = true;
	ok &= testArchives(tmp);
	ok &= testTexturesAndLumps();
	ok &= testModels();
	ok &= testAudioAndMusic();
	ok &= testFonts();
	ok &= testBspsAndInspectors();
	return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
