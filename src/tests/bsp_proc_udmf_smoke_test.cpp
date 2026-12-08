#include "core/bsp_decompiler.h"
#include "core/bsp_inspect.h"
#include "core/build_pipeline.h"
#include "core/compiler_profiles.h"
#include "core/compiler_registry.h"
#include "core/idtech4_proc.h"
#include "core/level_map.h"
#include "core/level_udmf.h"
#include "core/level_udmf_convert.h"

#include <QCoreApplication>
#include <QtEndian>

#include <cstdlib>
#include <cstring>
#include <iostream>

using namespace slopstudio;

namespace {

bool check(bool cond, const char* msg)
{
	if (!cond) {
		std::cerr << "FAIL: " << msg << "\n";
		return false;
	}
	return true;
}

void putI32Le(QByteArray* out, qint32 v)
{
	uchar b[4]; qToLittleEndian<qint32>(v, b); out->append(reinterpret_cast<const char*>(b), 4);
}

void putF32Le(QByteArray* out, float v)
{
	quint32 bits = 0; std::memcpy(&bits, &v, 4);
	uchar b[4]; qToLittleEndian<quint32>(bits, b); out->append(reinterpret_cast<const char*>(b), 4);
}

void putFixed(QByteArray* out, const char* s, int len)
{
	QByteArray buf(len, '\0');
	const int n = std::min<int>(len - 1, static_cast<int>(std::strlen(s)));
	std::memcpy(buf.data(), s, static_cast<size_t>(n));
	out->append(buf);
}

// Build a synthetic Quake III IBSP v46 with 1 entity and 1 6-plane box brush.
QByteArray buildSyntheticQ3Bsp()
{
	const QByteArray entities = "{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"info_player_deathmatch\"\n\"origin\" \"0 0 24\"\n}\n\0";
	QByteArray textures;
	putFixed(&textures, "textures/base/brick", 64);
	putI32Le(&textures, 0); // flags
	putI32Le(&textures, 0); // contents

	// 6 axis-aligned box planes (-64..64)
	const float planeData[6][4] = {
		{1, 0, 0, 64}, {-1, 0, 0, 64},
		{0, 1, 0, 64}, {0, -1, 0, 64},
		{0, 0, 1, 64}, {0, 0, -1, 64},
	};
	QByteArray planes;
	for (const auto& p : planeData) {
		putF32Le(&planes, p[0]); putF32Le(&planes, p[1]); putF32Le(&planes, p[2]); putF32Le(&planes, p[3]);
	}

	// 1 model (40 bytes: mins 3f, maxs 3f, firstSurf, numSurf, firstBrush, numBrushes)
	QByteArray models;
	putF32Le(&models, -64); putF32Le(&models, -64); putF32Le(&models, -64);
	putF32Le(&models, 64);  putF32Le(&models, 64);  putF32Le(&models, 64);
	putI32Le(&models, 0); putI32Le(&models, 0); putI32Le(&models, 0); putI32Le(&models, 1);

	// 1 brush (12 bytes: firstSide, numSides, shaderNum)
	QByteArray brushes;
	putI32Le(&brushes, 0); putI32Le(&brushes, 6); putI32Le(&brushes, 0);

	// 6 brush sides (8 bytes each: planeNum, shaderNum)
	QByteArray brushSides;
	for (int i = 0; i < 6; ++i) { putI32Le(&brushSides, i); putI32Le(&brushSides, 0); }

	QByteArray lumps[17];
	lumps[0] = entities;
	lumps[1] = textures;
	lumps[2] = planes;
	lumps[7] = models;
	lumps[8] = brushes;
	lumps[9] = brushSides;

	QByteArray bsp;
	bsp.append("IBSP", 4);
	putI32Le(&bsp, 46);
	int offset = 8 + 17 * 8;
	for (int i = 0; i < 17; ++i) {
		putI32Le(&bsp, offset);
		putI32Le(&bsp, lumps[i].size());
		offset += lumps[i].size();
	}
	for (int i = 0; i < 17; ++i) { bsp.append(lumps[i]); }
	return bsp;
}

QByteArray buildHeaderOnlyBsp(const char magic[4], qint32 version, int lumpCount, int entityLumpIdx, bool hasChecksum = false)
{
	const QByteArray ents = "{\n\"classname\" \"worldspawn\"\n}\n\0";
	QByteArray bsp;
	bsp.append(magic, 4);
	putI32Le(&bsp, version);
	if (hasChecksum) { putI32Le(&bsp, 0); }
	const int dataOff = (hasChecksum ? 12 : 8) + lumpCount * 8;
	for (int i = 0; i < lumpCount; ++i) {
		if (i == entityLumpIdx) {
			putI32Le(&bsp, dataOff);
			putI32Le(&bsp, ents.size());
		} else {
			putI32Le(&bsp, dataOff + ents.size());
			putI32Le(&bsp, 0);
		}
	}
	bsp.append(ents);
	return bsp;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);

	// 1. Extended BSP variant inspection (SiN v41, QFusion FBSP, FAKK, EF2!, MoHAA 2015).
	{
		const auto sinBsp = inspectBspBytes(QStringLiteral("sin.bsp"), buildHeaderOnlyBsp("IBSP", 41, 20, 0));
		if (!check(sinBsp.valid && sinBsp.version == 41, "inspect SiN IBSP v41")) { return EXIT_FAILURE; }

		const auto fbsp = inspectBspBytes(QStringLiteral("qf.bsp"), buildHeaderOnlyBsp("FBSP", 1, 18, 0));
		if (!check(fbsp.valid && fbsp.magic == QStringLiteral("FBSP"), "inspect QFusion FBSP v1")) { return EXIT_FAILURE; }

		const auto fakk = inspectBspBytes(QStringLiteral("fakk.bsp"), buildHeaderOnlyBsp("FAKK", 12, 20, 14));
		if (!check(fakk.valid && fakk.magic == QStringLiteral("FAKK"), "inspect Ritual FAKK v12")) { return EXIT_FAILURE; }

		const auto ef2 = inspectBspBytes(QStringLiteral("ef2.bsp"), buildHeaderOnlyBsp("EF2!", 20, 20, 14, true));
		if (!check(ef2.valid && ef2.magic == QStringLiteral("EF2!"), "inspect Ritual EF2! v20")) { return EXIT_FAILURE; }

		const auto mohaa = inspectBspBytes(QStringLiteral("moh.bsp"), buildHeaderOnlyBsp("2015", 4, 28, 14, true));
		if (!check(mohaa.valid && mohaa.magic == QStringLiteral("2015"), "inspect MoHAA 2015 v4")) { return EXIT_FAILURE; }
	}

	// 2. Standalone BSP -> .map decompiler across all 4 modes, re-parsed by loadLevelMapBytes.
	{
		const QByteArray q3 = buildSyntheticQ3Bsp();
		for (BspDecompileMode mode : {BspDecompileMode::Best, BspDecompileMode::GeometryOnly,
			BspDecompileMode::EntitiesOnly, BspDecompileMode::Hull}) {
			BspDecompileOptions opts;
			opts.mode = mode;
			const BspDecompileResult dec = decompileBspBytes(q3, opts);
			if (!check(dec.succeeded && !dec.mapText.isEmpty(), "decompile Q3 BSP")) { return EXIT_FAILURE; }
			if (mode == BspDecompileMode::Best) {
				if (!check(dec.brushCount == 1 && dec.entityCount == 2, "decompile Q3 BSP brush & entity counts")) {
					return EXIT_FAILURE;
				}
				LevelMapLoadRequest req;
				req.path = QStringLiteral("recovered.map");
				req.engineHint = QStringLiteral("idTech3");
				LevelMapDocument parsed;
				QString err;
				if (!check(loadLevelMapBytes(req, dec.mapText.toUtf8(), &parsed, &err) && parsed.brushes.size() == 1,
					"decompiled .map loads cleanly into LevelMapDocument")) {
					return EXIT_FAILURE;
				}
			}
		}
	}

	// 3. idTech4 .proc parser + Wavefront OBJ exporter.
	{
		const QByteArray procBytes =
			"mapProcFile003\n\n"
			"model { /* name = */ \"_area0\" /* numSurfaces = */ 1\n"
			"  /* surface 0 */ { \"textures/base_wall/metal\" /* numVerts = */ 3 /* numIndexes = */ 3\n"
			"    ( 0 0 0 0 0 0 0 1 ) ( 64 0 0 1 0 0 0 1 ) ( 0 64 0 0 1 0 0 1 )\n"
			"    0 1 2\n"
			"  }\n"
			"}\n"
			"interAreaPortals { /* numAreas = */ 1 /* numIAP = */ 0 }\n"
			"nodes { /* numNodes = */ 0 }\n";
		if (!check(looksLikeIdTech4Proc(procBytes), "detect idTech4 PROC")) { return EXIT_FAILURE; }
		const IdTech4ProcDocument doc = parseIdTech4ProcBytes(procBytes);
		if (!check(doc.valid && doc.models.size() == 1 && doc.totalTriangleCount == 1 && doc.materials.contains(QStringLiteral("textures/base_wall/metal")),
			"parse idTech4 PROC")) {
			return EXIT_FAILURE;
		}
		QString err;
		const QString obj = exportIdTech4ProcToObj(doc, &err);
		if (!check(!obj.isEmpty() && obj.contains(QStringLiteral("usemtl textures/base_wall/metal")) && obj.contains(QStringLiteral("f 1/1/1")),
			"export idTech4 PROC to OBJ")) {
			return EXIT_FAILURE;
		}
	}

	// 4. Doom/Hexen -> UDMF 1.1 conversion + round-trip parse via readLevelUdmfText.
	{
		LevelMapDocument doom;
		doom.format = LevelMapFormat::DoomWad;
		doom.doomFormat = LevelMapDoomFormat::Doom;
		doom.mapName = QStringLiteral("E1M1");
		doom.doomVertices = {{0, 0, 0}, {1, 128, 0}, {2, 128, 128}, {3, 0, 128}};
		LevelMapDoomSector sec;
		sec.id = 0; sec.floorHeight = 0; sec.ceilingHeight = 128;
		sec.floorTexture = QStringLiteral("FLOOR0_1"); sec.ceilingTexture = QStringLiteral("CEIL1_1"); sec.lightLevel = 192;
		doom.doomSectors = {sec};
		for (int i = 0; i < 4; ++i) {
			LevelMapDoomSidedef sd; sd.id = i; sd.sector = 0; sd.middleTexture = QStringLiteral("STARTAN2");
			doom.doomSidedefs.push_back(sd);
			LevelMapDoomLinedef ld; ld.id = i; ld.startVertex = i; ld.endVertex = (i + 1) % 4; ld.flags = 1; ld.frontSidedef = i; ld.backSidedef = -1;
			doom.doomLinedefs.push_back(ld);
		}
		LevelMapDoomThing th; th.id = 0; th.x = 64; th.y = 64; th.angle = 90; th.type = 1; th.flags = 7;
		doom.doomThings = {th};

		QString err;
		const QByteArray udmf = convertDoomMapToUdmfText(doom, {}, &err);
		if (!check(!udmf.isEmpty() && udmf.contains("namespace = \"doom\";"), "convert Doom map to UDMF TEXTMAP")) {
			return EXIT_FAILURE;
		}
		LevelMapDocument reparsed;
		if (!check(readLevelUdmfText(udmf, &reparsed, &err) && reparsed.doomVertices.size() == 4
			&& reparsed.doomLinedefs.size() == 4 && reparsed.doomSectors.size() == 1 && reparsed.doomThings.size() == 1,
			"round-trip converted UDMF TEXTMAP through readLevelUdmfText")) {
			return EXIT_FAILURE;
		}
	}

	// 5. New compiler tools, profiles, and build pipelines registered cleanly.
	{
		const auto tools = compilerToolDescriptors();
		for (const QString& id : {QStringLiteral("acs-acc"), QStringLiteral("q3-lcc"), QStringLiteral("q3-asm"), QStringLiteral("goldsrc-studiomdl")}) {
			bool found = false;
			for (const auto& t : tools) { if (t.id == id) { found = true; break; } }
			if (!check(found, "new compiler tool registered")) { return EXIT_FAILURE; }
		}
		const auto profiles = compilerProfileDescriptors();
		for (const QString& id : {QStringLiteral("acs-compile"), QStringLiteral("q3-lcc-compile"), QStringLiteral("q3-asm-link"), QStringLiteral("goldsrc-studiomdl-compile")}) {
			bool found = false;
			for (const auto& p : profiles) { if (p.id == id) { found = true; break; } }
			if (!check(found, "new compiler profile registered")) { return EXIT_FAILURE; }
		}
		const auto pipelines = buildPipelineDescriptors();
		for (const QString& id : {QStringLiteral("quake2-full"), QStringLiteral("quake2-fast"), QStringLiteral("halflife-full"),
			QStringLiteral("hexen2-full"), QStringLiteral("doom-acs"), QStringLiteral("quake3-qvm"), QStringLiteral("goldsrc-model")}) {
			bool found = false;
			for (const auto& pl : pipelines) { if (pl.id == id) { found = true; break; } }
			if (!check(found, "new build pipeline registered")) { return EXIT_FAILURE; }
		}
	}

	return EXIT_SUCCESS;
}
