// SPDX-License-Identifier: GPL-3.0-only
// Round 3 comprehensive smoke test for full idTech 1-4 filetype coverage:
// - Daikatana 72-byte LZSS PAK writing & readback
// - 7-Zip/PK7, Quake QLIT v2 HDR, DeHackEd/BEX, OPL DRO/IMF, AVI/OGV, LOADING/ENDBETA inspectors
// - External palettes (JASC-PAL, RIFF PAL, GIMP GPL, Adobe ACT, raw 768B) read/write/swatch preview
// - KTX1 (DXT5/RGBA8), Radiance HDR, Netpbm P1-P6, Heretic II BOOK v2 compositing, Doom 64 sprites
// - Daikatana WAL v3 writer & Call of Duty IWI v6 writer (29 total texture export profiles)
// - 3D models: GoldSrc SMD (R/W), IQE (R/W), MagicaVoxel VOX (R), DarkPlaces ZYM (R),
//              Anachronox MDA (R), binary/ASCII STL (R/W), ASCII/binary PLY (R/W)
// - Audio/Music: BFG MS-ADPCM .idwav full PCM decode, Sun/NeXT .au/.snd (R/W), Miles .xmi -> .mid
// - BSP/World: bsp entities extract/patch, bsp embedded miptex extract (BSP29 & HL BSP30),
//              2PSB/BSP2/CoD59 decompiler, idTech4 .cm -> Wavefront OBJ exporter.
#include "core/asset_formats.h"
#include "core/asset_tools.h"
#include "core/audio_clip.h"
#include "core/audio_extra.h"
#include "core/audio_midi.h"
#include "core/bsp_decompiler.h"
#include "core/bsp_inspect.h"
#include "core/bsp_tools.h"
#include "core/deflate.h"
#include "core/idtech4_proc.h"
#include "core/idtech_assets.h"
#include "core/idtech_image.h"
#include "core/idtech_round3_images.h"
#include "core/model_document.h"
#include "core/model_extra_writers.h"
#include "core/model_mesh.h"
#include "core/model_skeleton.h"
#include "core/package_archive.h"
#include "core/package_staging.h"
#include "core/texture_export.h"

#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QImage>
#include <QTemporaryDir>
#include <QtEndian>

#include <cmath>
#include <cstring>
#include <iostream>

using namespace slopstudio;

namespace {

int g_failures = 0;

void check(bool cond, const char* msg)
{
	if (!cond) {
		std::cerr << "FAIL: " << msg << "\n";
		++g_failures;
	}
}

void putLe16(QByteArray& out, quint16 v) { char b[2]; qToLittleEndian(v, b); out.append(b, 2); }
void putLe32(QByteArray& out, quint32 v) { char b[4]; qToLittleEndian(v, b); out.append(b, 4); }
void putLeF32(QByteArray& out, float v) { quint32 bits = 0; std::memcpy(&bits, &v, 4); putLe32(out, bits); }
void putBe16(QByteArray& out, quint16 v) { char b[2]; qToBigEndian(v, b); out.append(b, 2); }
void putBe32(QByteArray& out, quint32 v) { char b[4]; qToBigEndian(v, b); out.append(b, 4); }
void putBe64(QByteArray& out, quint64 v) { char b[8]; qToBigEndian(v, b); out.append(b, 8); }
void putBeF32(QByteArray& out, float v) { quint32 bits = 0; std::memcpy(&bits, &v, 4); putBe32(out, bits); }

QImage makeTestImage(int w = 32, int h = 32)
{
	QImage img(w, h, QImage::Format_RGBA8888);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const int r = (x * 255) / std::max(1, w - 1);
			const int g = (y * 255) / std::max(1, h - 1);
			const int b = ((x ^ y) & 8) ? 220 : 60;
			img.setPixelColor(x, y, QColor(r, g, b, 255));
		}
	}
	return img;
}

ModelMesh makeSkeletalTestMesh()
{
	ModelMesh mesh;
	mesh.geometryAvailable = true;
	mesh.skeleton.sourceFormat = QStringLiteral("test");

	ModelJoint root;
	root.name = QStringLiteral("root");
	root.parent = -1;
	root.bind = modelJointIdentity();

	ModelJoint child;
	child.name = QStringLiteral("arm");
	child.parent = 0;
	child.bind = modelJointMatrix(ModelQuat{0, 0, 0, 1}, ModelVec3{0, 0, 16});
	mesh.skeleton.joints = {root, child};

	ModelSkeletalClip clip;
	clip.name = QStringLiteral("wave");
	clip.framesPerSecond = 24.0;
	clip.loops = true;
	clip.frames.append({root.bind, child.bind});
	const ModelJointMatrix bentChild = modelJointMatrix(ModelQuat{0.0f, 0.258819f, 0.0f, 0.965926f}, ModelVec3{0, 0, 16});
	clip.frames.append({root.bind, bentChild});
	mesh.skeleton.clips = {clip};

	ModelSurface surf;
	surf.index = 0;
	surf.name = QStringLiteral("body");
	surf.skinPaths << QStringLiteral("textures/body.tga");
	surf.vertexCount = 4;
	surf.texCoords = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
	surf.triangles = {{0, 1, 2}, {0, 2, 3}};

	const QVector<ModelVec3> bindPos = {{0, 0, 0}, {16, 0, 0}, {16, 0, 24}, {0, 0, 24}};
	const QVector<ModelVec3> bindNorm = {{0, -1, 0}, {0, -1, 0}, {0, -1, 0}, {0, -1, 0}};
	const QVector<int> jIdx = {0, 0, 1, 1};
	const QVector<float> jWt = {1.0f, 1.0f, 1.0f, 1.0f};
	QString err;
	check(modelSkinningFromBindPose(mesh.skeleton, bindPos, bindNorm, jIdx, jWt, 1, &surf.skinning, &err),
		"makeSkeletalTestMesh skinning");
	mesh.surfaces = {surf};
	check(bakeModelSkeleton(&mesh, {}, &err), "makeSkeletalTestMesh bake");
	updateEditableModelMetadata(&mesh);
	return mesh;
}

// Build a valid Quake BSP29 or 2PSB or Half-Life BSP30 with embedded miptex + entities + 1 face.
QByteArray makeTestQuakeBsp(quint32 magicOrVer, bool halfLifePalette)
{
	const bool is2psb = (magicOrVer == 0x42535032u); // "2PSB"
	const bool isBsp2 = (magicOrVer == 0x32505342u); // "BSP2"
	QByteArray entities = "{\n\"classname\" \"worldspawn\"\n\"message\" \"Round3 Map\"\n}\n{\n\"classname\" \"info_player_start\"\n\"origin\" \"0 0 32\"\n}\n\0";

	// Embedded miptex lump (16x16 texture)
	QByteArray texLump;
	putLe32(texLump, 1); // nummiptex
	putLe32(texLump, 8); // offset to miptex 0
	QByteArray mip(40, '\0');
	const QByteArray tname = halfLifePalette ? QByteArrayLiteral("{fence") : QByteArrayLiteral("brick1");
	std::memcpy(mip.data(), tname.constData(), size_t(tname.size()));
	qToLittleEndian<quint32>(16, mip.data() + 16);
	qToLittleEndian<quint32>(16, mip.data() + 20);
	qToLittleEndian<quint32>(40, mip.data() + 24);
	qToLittleEndian<quint32>(40 + 256, mip.data() + 28);
	qToLittleEndian<quint32>(40 + 256 + 64, mip.data() + 32);
	qToLittleEndian<quint32>(40 + 256 + 64 + 16, mip.data() + 36);
	for (int i = 0; i < 256; ++i) { mip.append(char((i == 0 && halfLifePalette) ? 255 : (i & 63))); }
	mip.append(QByteArray(64 + 16 + 4, char(12)));
	if (halfLifePalette) {
		putLe16(mip, 256);
		for (int c = 0; c < 256; ++c) {
			mip.append(char(c));
			mip.append(char(255 - c));
			mip.append(char((c * 3) & 255));
		}
	}
	texLump.append(mip);

	// Vertices (3)
	QByteArray verts;
	putLeF32(verts, 0); putLeF32(verts, 0); putLeF32(verts, 0);
	putLeF32(verts, 64); putLeF32(verts, 0); putLeF32(verts, 0);
	putLeF32(verts, 64); putLeF32(verts, 64); putLeF32(verts, 0);

	// Texinfo (1 * 40 bytes)
	QByteArray texinfo(40, '\0');
	putLeF32(texinfo, 1.0f); // unused pad after; rewrite first 40B cleanly:
	texinfo.resize(40);
	qToLittleEndian<qint32>(0, texinfo.data() + 32); // miptex index 0

	// Edges (4 entries: edge 0 unused, edges 1..3 form triangle)
	QByteArray edges;
	const int ev[4][2] = {{0, 0}, {0, 1}, {1, 2}, {2, 0}};
	for (int i = 0; i < 4; ++i) {
		if (is2psb || isBsp2) { putLe32(edges, quint32(ev[i][0])); putLe32(edges, quint32(ev[i][1])); }
		else { putLe16(edges, quint16(ev[i][0])); putLe16(edges, quint16(ev[i][1])); }
	}

	// Surfedges (3)
	QByteArray surfEdges;
	putLe32(surfEdges, 1); putLe32(surfEdges, 2); putLe32(surfEdges, 3);

	// Faces (1)
	QByteArray faces;
	if (isBsp2) {
		putLe32(faces, 0); // planenum
		putLe32(faces, 0); // side
		putLe32(faces, 0); // firstedge
		putLe32(faces, 3); // numedges
		putLe32(faces, 0); // texinfo
		faces.append(QByteArray(4, '\0')); // styles
		putLe32(faces, 0xffffffffu); // lightofs
	} else {
		// BSP29, BSP30, and 2PSB all use 20-byte dface_t!
		putLe16(faces, 0); // planenum
		putLe16(faces, 0); // side
		putLe32(faces, 0); // firstedge
		putLe16(faces, 3); // numedges
		putLe16(faces, 0); // texinfo
		faces.append(QByteArray(4, '\0')); // styles
		putLe32(faces, 0xffffffffu); // lightofs
	}

	// Models (1 * 64 bytes)
	QByteArray models(64, '\0');
	qToLittleEndian<qint32>(0, models.data() + 56); // firstface
	qToLittleEndian<qint32>(1, models.data() + 60); // numfaces

	QByteArray bsp(4 + 15 * 8, '\0');
	qToLittleEndian<quint32>(magicOrVer, bsp.data());
	auto writeLump = [&](int idx, const QByteArray& data) {
		while ((bsp.size() & 3) != 0) { bsp.append('\0'); }
		const quint32 off = quint32(bsp.size());
		bsp.append(data);
		qToLittleEndian<quint32>(off, bsp.data() + 4 + idx * 8);
		qToLittleEndian<quint32>(quint32(data.size()), bsp.data() + 4 + idx * 8 + 4);
	};
	writeLump(0, entities);
	writeLump(2, texLump);
	writeLump(3, verts);
	writeLump(6, texinfo);
	writeLump(7, faces);
	writeLump(12, edges);
	writeLump(13, surfEdges);
	writeLump(14, models);
	return bsp;
}

// Build a minimal Call of Duty 1 IBSP v59 (33 lumps) with 1 box brush + 1 world model + entities.
QByteArray makeTestCod59Bsp()
{
	QByteArray materials(72, '\0');
	std::memcpy(materials.data(), "textures/cod/wall", 17);

	QByteArray planes;
	const float pData[6][4] = {
		{1, 0, 0, 64}, {-1, 0, 0, 64},
		{0, 1, 0, 64}, {0, -1, 0, 64},
		{0, 0, 1, 64}, {0, 0, -1, 0},
	};
	for (int i = 0; i < 6; ++i) {
		for (int k = 0; k < 4; ++k) { putLeF32(planes, pData[i][k]); }
	}
	QByteArray brushSides;
	for (int i = 0; i < 6; ++i) { putLe32(brushSides, quint32(i)); putLe32(brushSides, 0); }

	QByteArray brushes;
	putLe32(brushes, 0); // firstSide
	putLe32(brushes, 6); // numSides
	putLe32(brushes, 0); // shader

	QByteArray models(48, '\0');
	qToLittleEndian<qint32>(0, models.data() + 40); // firstBrush
	qToLittleEndian<qint32>(1, models.data() + 44); // numBrushes

	QByteArray entities = "{\n\"classname\" \"worldspawn\"\n\"message\" \"CoD59 Test\"\n}\n\0";

	QByteArray bsp(8 + 33 * 8, '\0');
	std::memcpy(bsp.data(), "IBSP", 4);
	qToLittleEndian<quint32>(59, bsp.data() + 4);
	auto writeLump = [&](int idx, const QByteArray& data) {
		while ((bsp.size() & 3) != 0) { bsp.append('\0'); }
		const quint32 off = quint32(bsp.size());
		bsp.append(data);
		qToLittleEndian<quint32>(off, bsp.data() + 8 + idx * 8);
		qToLittleEndian<quint32>(quint32(data.size()), bsp.data() + 8 + idx * 8 + 4);
	};
	writeLump(0, materials);
	writeLump(4, planes);
	writeLump(5, brushSides);
	writeLump(6, brushes);
	writeLump(27, models);
	writeLump(29, entities);
	return bsp;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir tmp;
	check(tmp.isValid(), "create temp dir");
	QString err;

	// -----------------------------------------------------------------------
	// 1. Daikatana 72-byte LZSS-compressed PAK write & read-back
	// -----------------------------------------------------------------------
	{
		QByteArray repetitive(2048, 'A');
		for (int i = 0; i < 2048; i += 64) { repetitive[i] = char('A' + (i / 64) % 26); }
		QByteArray smallData = QByteArrayLiteral("hello daikatana");

		PackageStagingModel staging;
		check(staging.createEmpty(PackageArchiveFormat::Pak, {}, &err), "create PAK staging");
		check(staging.addBytes(repetitive, QStringLiteral("maps/demo.txt"), &err), "stage repetitive text");
		check(staging.addBytes(smallData, QStringLiteral("notes.txt"), &err), "stage small text");

		PackageWriteRequest req;
		req.destinationPath = tmp.filePath(QStringLiteral("daikatana_lzss.pak"));
		req.format = PackageArchiveFormat::Pak;
		req.daikatanaCompressed = true;
		const PackageWriteReport rep = staging.writeArchive(req);
		check(rep.succeeded() && rep.daikatanaCompressed, "write Daikatana LZSS PAK");

		PackageArchive reader;
		check(reader.load(req.destinationPath, &err), "open written Daikatana LZSS PAK");
		int fileCount = 0;
		for (const PackageEntry& e : reader.entries()) {
			if (e.typeHint != QStringLiteral("directory")) { ++fileCount; }
		}
		check(fileCount == 2, "Daikatana PAK has 2 file entries");
		QByteArray readBack;
		check(reader.readEntryBytes(QStringLiteral("maps/demo.txt"), &readBack, &err) && readBack == repetitive,
			"Daikatana LZSS repetitive entry matches byte-for-byte");
		check(reader.readEntryBytes(QStringLiteral("notes.txt"), &readBack, &err) && readBack == smallData,
			"Daikatana LZSS small entry matches byte-for-byte");
		// Verify LZSS actually shrank the repetitive entry
		bool foundLzss = false;
		for (const PackageEntry& e : reader.entries()) {
			if (e.virtualPath == QStringLiteral("maps/demo.txt") && e.storageMethod == QStringLiteral("daikatana-lzss")) {
				foundLzss = true;
			}
		}
		check(foundLzss, "repetitive entry uses daikatana-lzss storage");
	}

	// -----------------------------------------------------------------------
	// 2. Round 3 Inspectors: PK7/7z, QLIT v2 HDR, DeHackEd/BEX, OPL DRO/IMF, AVI/OGV, LOADING
	// -----------------------------------------------------------------------
	{
		// 7-Zip / PK7
		QByteArray pk7(32, '\0');
		const uchar sig7z[6] = {0x37, 0x7A, 0xBC, 0xAF, 0x27, 0x1C};
		std::memcpy(pk7.data(), sig7z, 6);
		pk7[6] = 0; pk7[7] = 4; // v0.4
		const IdTechAssetInspection r7z = inspectIdTechAssetBytes(QStringLiteral("mod.pk7"), pk7);
		check(r7z.recognized && r7z.formatId == QStringLiteral("pk7"), "PK7 7-Zip header recognized");

		// Quake QLIT v2 HDR
		QByteArray lit2;
		lit2.append("QLIT", 4);
		putLe32(lit2, 2);
		lit2.append(QByteArray(400, '\x11'));
		const IdTechAssetInspection rLit2 = inspectIdTechAssetBytes(QStringLiteral("maps/e1m1.lit"), lit2);
		check(rLit2.recognized && rLit2.summary.contains(QStringLiteral("HDR")), "QLIT v2 HDR recognized");

		// Unified future-proof RLIT v1.0 external relight override (192-byte header, 72-byte lump directory, CRC-32)
		const QByteArray entLightsJson = QByteArrayLiteral(
			R"({"schema":"slopstudio.relight.entity-lights","schema_version":1,"worldspawn":{},"lights":[{"kind":"point"}],"models":[{"model_index":1}],"entities":[]})");
		const QByteArray lightstylesJson = QByteArrayLiteral(
			R"({"schema":"slopstudio.relight.lightstyles","schema_version":1,"styles":[{"style":0},{"style":32}]})");
		const QByteArray colorPipelineJson = QByteArrayLiteral(
			R"({"schema":"slopstudio.relight.color-pipeline","schema_version":1,"colorspace":"linear","overbright_scale":2.0,"sdr_tonemap":"aces"})");
		const QByteArray atmosphereJson = QByteArrayLiteral(
			R"({"schema":"slopstudio.relight.atmosphere","schema_version":1,"sky":{"skybox":"unit1_"},"fog":{"enabled":true}})");
		const QByteArray surfMatsJson = QByteArrayLiteral(
			R"({"schema":"slopstudio.relight.surface-materials","schema_version":1,"materials":[{"name":"e1u1/light1"}],"movers":[{"model_index":1,"dynamic_lightgrid":true}]})");
		const QByteArray probesJson = QByteArrayLiteral(
			R"({"schema":"slopstudio.relight.reflection-probes","schema_version":1,"probes":[{"name":"p0","origin":[0,0,64]}]})");
		const QByteArray metaJson = QByteArrayLiteral(
			R"({"schema":"slopstudio.relight.metadata","schema_version":1,"title":"Dusk","variant":"dusk","author":"Tester"})");
		const QVector<QPair<QByteArray, QByteArray>> rlLumps = {
			{"RGBLIGHTING", QByteArray(12, '\x20')},
			{"ENTITY_LIGHTS", entLightsJson},
			{"LIGHTSTYLES", lightstylesJson},
			{"COLOR_PIPELINE", colorPipelineJson},
			{"ATMOSPHERE", atmosphereJson},
			{"SURFACE_MATERIALS", surfMatsJson},
			{"REFLECTION_PROBES", probesJson},
			{"METADATA", metaJson},
		};
		const quint64 tableBytes = static_cast<quint64>(rlLumps.size()) * 72u;
		QByteArray relight(192 + static_cast<qsizetype>(tableBytes), '\0');
		std::memcpy(relight.data(), "RLIT", 4);
		qToLittleEndian<quint16>(1u, relight.data() + 4);
		qToLittleEndian<quint16>(0u, relight.data() + 6);
		qToLittleEndian<quint16>(1u, relight.data() + 8);
		qToLittleEndian<quint16>(0u, relight.data() + 10);
		qToLittleEndian<quint32>(192u, relight.data() + 12);
		qToLittleEndian<quint32>(72u, relight.data() + 16);
		qToLittleEndian<quint32>(static_cast<quint32>(rlLumps.size()), relight.data() + 20);
		qToLittleEndian<quint64>(192u, relight.data() + 24);
		const quint64 allFeatureFlags = 0x07ULL | (1ULL << 8) | (1ULL << 9) | (1ULL << 10) | (1ULL << 11) |
			(1ULL << 12) | (1ULL << 13) | (1ULL << 14) | (1ULL << 15) | (1ULL << 16) | (1ULL << 17);
		qToLittleEndian<quint64>(allFeatureFlags, relight.data() + 40);
		qToLittleEndian<quint64>(0ULL, relight.data() + 48);
		std::memcpy(relight.data() + 56, "IBSP", 4);
		qToLittleEndian<qint32>(38, relight.data() + 60);
		qToLittleEndian<quint32>(8u, relight.data() + 64); // q2_ibsp38
		qToLittleEndian<quint32>(0x12345678u, relight.data() + 68);
		qToLittleEndian<quint64>(4096u, relight.data() + 72);
		qToLittleEndian<quint32>(42u, relight.data() + 80);
		qToLittleEndian<quint32>(128u, relight.data() + 84);
		qToLittleEndian<quint32>(2u, relight.data() + 88);
		std::memcpy(relight.data() + 160, "slopmap2", 8);
		quint64 cursor = 192u + tableBytes;
		for (qsizetype idx = 0; idx < rlLumps.size(); ++idx) {
			const qsizetype eofs = 192 + idx * 72;
			const QByteArray& lname = rlLumps.at(idx).first;
			const QByteArray& ldata = rlLumps.at(idx).second;
			std::memcpy(relight.data() + eofs, lname.constData(), static_cast<size_t>(lname.size()));
			qToLittleEndian<quint64>(cursor, relight.data() + eofs + 32);
			qToLittleEndian<quint64>(static_cast<quint64>(ldata.size()), relight.data() + eofs + 40);
			qToLittleEndian<quint64>(static_cast<quint64>(ldata.size()), relight.data() + eofs + 48);
			qToLittleEndian<quint32>(0u, relight.data() + eofs + 56);
			qToLittleEndian<quint32>(crc32Bytes(ldata), relight.data() + eofs + 60);
			qToLittleEndian<quint16>(1u, relight.data() + eofs + 64);
			qToLittleEndian<quint16>(1u, relight.data() + eofs + 66);
			relight.append(ldata);
			cursor += static_cast<quint64>(ldata.size());
			while (cursor % 8u != 0u) {
				relight.append('\0');
				++cursor;
			}
		}
		qToLittleEndian<quint64>(cursor, relight.data() + 32);
		qToLittleEndian<quint32>(0u, relight.data() + 92);
		qToLittleEndian<quint32>(crc32View(QByteArrayView(relight.constData(), 192), 0u), relight.data() + 92);

		const IdTechAssetInspection rRelight = inspectIdTechAssetBytes(QStringLiteral("maps/base1.relight"), relight);
		const QString relightDetails = rRelight.detailLines.join(QLatin1Char('\n'));
		check(rRelight.recognized && rRelight.formatId == QStringLiteral("relight")
			&& rRelight.summary.contains(QStringLiteral("RLIT v1.0"))
			&& rRelight.summary.contains(QStringLiteral("q2_ibsp38"))
			&& rRelight.summary.contains(QStringLiteral("42 faces"))
			&& relightDetails.contains(QStringLiteral("Creator: slopmap2"))
			&& relightDetails.contains(QStringLiteral("entity-lighting"))
			&& relightDetails.contains(QStringLiteral("lightstyles"))
			&& relightDetails.contains(QStringLiteral("hdr-lightgrid"))
			&& relightDetails.contains(QStringLiteral("entity-only-lights"))
			&& relightDetails.contains(QStringLiteral("color-pipeline"))
			&& relightDetails.contains(QStringLiteral("atmosphere"))
			&& relightDetails.contains(QStringLiteral("surface-materials"))
			&& relightDetails.contains(QStringLiteral("indirect-lightmaps"))
			&& relightDetails.contains(QStringLiteral("reflection-probes"))
			&& relightDetails.contains(QStringLiteral("metadata"))
			&& relightDetails.contains(QStringLiteral("1 light(s), 1 inline model(s)"))
			&& relightDetails.contains(QStringLiteral("2 style entry/entries"))
			&& relightDetails.contains(QStringLiteral("overbright 2x"))
			&& relightDetails.contains(QStringLiteral("sky, fog"))
			&& relightDetails.contains(QStringLiteral("1 material(s), 1 mover rule(s)"))
			&& relightDetails.contains(QStringLiteral("1 probe(s)"))
			&& relightDetails.contains(QStringLiteral("variant=dusk")),
			"RLIT v1.0 external relight with all optional lumps recognized");
		// Sampled package preview (header + lump directory in sample, payload beyond sample within totalBytes)
		QByteArray relightSample = relight.left(192 + 72);
		qToLittleEndian<quint32>(1u, relightSample.data() + 20);
		qToLittleEndian<quint64>(131072u, relightSample.data() + 32);
		qToLittleEndian<quint32>(0u, relightSample.data() + 92);
		qToLittleEndian<quint32>(crc32View(QByteArrayView(relightSample.constData(), 192), 0u), relightSample.data() + 92);
		qToLittleEndian<quint64>(65536u, relightSample.data() + 192 + 32);
		qToLittleEndian<quint64>(32768u, relightSample.data() + 192 + 40);
		qToLittleEndian<quint64>(32768u, relightSample.data() + 192 + 48);
		qToLittleEndian<quint32>(0u, relightSample.data() + 192 + 56);
		const IdTechAssetInspection rRelightSample = inspectIdTechAssetBytes(QStringLiteral("maps/large.relight"), relightSample, 131072u);
		check(rRelightSample.recognized && rRelightSample.formatId == QStringLiteral("relight"), "RLIT v1.0 sampled large preview recognized");
		// Corrupted header CRC-32 must be rejected.
		QByteArray badHeaderRelight = relight;
		badHeaderRelight[176] = static_cast<char>(badHeaderRelight[176] ^ 0x01);
		check(!inspectIdTechAssetBytes(QStringLiteral("maps/badcrc.relight"), badHeaderRelight).recognized, "corrupted RLIT header CRC-32 rejected");
		check(!inspectIdTechAssetBytes(QStringLiteral("maps/bad.relight"), relight.left(100)).recognized, "truncated RLIT rejected");

		// DeHackEd / BEX
		const QByteArray deh = QByteArrayLiteral(
			"Patch File for DeHackEd v3.0\nDoom version = 19\nPatch format = 6\n"
			"Thing 2 (Trooper)\nHit points = 40\nFrame 175\nDuration = 4\n"
			"Weapon 2 (Shotgun)\nAmmo per shot = 1\n[STRINGS]\nHUSTR_E1M1 = Hangar Prime\n");
		const IdTechAssetInspection rDeh = inspectIdTechAssetBytes(QStringLiteral("patch.bex"), deh);
		check(rDeh.recognized && rDeh.formatId == QStringLiteral("bex") && rDeh.summary.contains(QStringLiteral("1 Thing(s)")),
			"DeHackEd/BEX structured inspector works");

		// DOSBox Raw OPL .dro v2
		QByteArray dro(28, '\0');
		std::memcpy(dro.data(), "DBRAWOPL", 8);
		qToLittleEndian<quint16>(2, dro.data() + 8);
		qToLittleEndian<quint32>(120, dro.data() + 12);
		qToLittleEndian<quint32>(2500, dro.data() + 16);
		dro[20] = 2; // OPL3
		const IdTechAssetInspection rDro = inspectIdTechAssetBytes(QStringLiteral("music/e1m1.dro"), dro);
		check(rDro.recognized && rDro.formatId == QStringLiteral("dro"), "DOSBox DRO OPL inspector works");

		// id IMF music
		QByteArray imf;
		putLe16(imf, 16); // length 16 bytes (4 cmds)
		for (int i = 0; i < 4; ++i) { imf.append(char(0x20)); imf.append(char(0x01)); putLe16(imf, 14); }
		const IdTechAssetInspection rImf = inspectIdTechAssetBytes(QStringLiteral("music/getthem.imf"), imf);
		check(rImf.recognized && rImf.formatId == QStringLiteral("imf"), "id IMF OPL inspector works");

		// RIFF AVI & Ogg Theora OGV
		QByteArray avi(64, '\0');
		std::memcpy(avi.data(), "RIFF", 4);
		std::memcpy(avi.data() + 8, "AVI ", 4);
		std::memcpy(avi.data() + 12, "avih", 4);
		qToLittleEndian<quint32>(40000, avi.data() + 20); // 25 fps
		qToLittleEndian<quint32>(100, avi.data() + 36); // frames
		qToLittleEndian<quint32>(640, avi.data() + 52);
		qToLittleEndian<quint32>(480, avi.data() + 56);
		const IdTechAssetInspection rAvi = inspectIdTechAssetBytes(QStringLiteral("video/intro.avi"), avi);
		check(rAvi.recognized && rAvi.formatId == QStringLiteral("avi"), "RIFF AVI inspector works");

		QByteArray ogv(72, '\0');
		std::memcpy(ogv.data(), "OggS", 4);
		ogv[28] = char(0x80);
		std::memcpy(ogv.data() + 29, "theora", 6);
		ogv[35] = 3; ogv[36] = 2; ogv[37] = 1;
		qToBigEndian<quint16>(20, ogv.data() + 38); // 320px
		qToBigEndian<quint16>(15, ogv.data() + 40); // 240px
		qToBigEndian<quint32>(30, ogv.data() + 50); // fpsNum
		qToBigEndian<quint32>(1, ogv.data() + 54);  // fpsDen
		const IdTechAssetInspection rOgv = inspectIdTechAssetBytes(QStringLiteral("video/cutscene.ogv"), ogv);
		check(rOgv.recognized && rOgv.formatId == QStringLiteral("ogv"), "Ogg Theora OGV inspector works");

		// Hexen LOADING / Doom ENDBETA 4000B text screen
		QByteArray loading(4000, ' ');
		const IdTechAssetInspection rLoad = inspectIdTechAssetBytes(QStringLiteral("LOADING"), loading);
		check(rLoad.recognized && rLoad.formatId == QStringLiteral("endoom") && !rLoad.previewImage.isNull(),
			"LOADING renders as ENDOOM screen");
	}

	// -----------------------------------------------------------------------
	// 3. External Palettes (JASC-PAL, RIFF PAL, GIMP GPL, Adobe ACT, raw 768B)
	// -----------------------------------------------------------------------
	{
		const IdTechPalette basePal = generatedIdTechPalette(QStringLiteral("quake"));
		const QVector<QPair<QString, QByteArray>> palCases = {
			{QStringLiteral("test.pal"), encodeJascPalette(basePal.colors)},
			{QStringLiteral("riff.pal"), encodeRiffPalette(basePal.colors)},
			{QStringLiteral("test.gpl"), encodeGimpPalette(basePal.colors, QStringLiteral("SlopTest"))},
			{QStringLiteral("test.act"), encodeActPalette(basePal.colors)},
			{QStringLiteral("raw.pal"), encodeRaw768Palette(basePal.colors)},
		};
		for (const auto& [name, bytes] : palCases) {
			QVector<QRgb> parsed;
			QString fmt;
			check(parseExternalPaletteBytes(name, bytes, &parsed, &fmt), "parse external palette");
			check(parsed.size() == 256 && parsed.at(42) == basePal.colors.at(42), "palette colour 42 matches exactly");
			const IdTechImageDecodeResult dec = decodeIdTechImage(name, bytes, {});
			check(dec.decoded && dec.format == IdTechImageFormat::ExternalPalette && dec.image.size() == QSize(256, 256),
				"external palette renders 256x256 swatch grid");
		}
	}

	// -----------------------------------------------------------------------
	// 4. Textures: KTX1, Radiance HDR, Netpbm, Heretic II BK compositor, Doom 64 sprites,
	//              Daikatana WAL v3 writer, Call of Duty IWI v6 writer (29 profiles)
	// -----------------------------------------------------------------------
	{
		const QImage img = makeTestImage(32, 32);
		check(textureExportProfiles().size() == 29, "29 native texture export profiles registered");

		// KTX1 DXT5 + RGBA8
		const QVector<QImage> mipChain = {img, img.scaled(16, 16), img.scaled(8, 8), img.scaled(4, 4), img.scaled(2, 2), img.scaled(1, 1)};
		const QByteArray ktxDxt5 = encodeKtx1Image(mipChain, true);
		check(!ktxDxt5.isEmpty() && looksLikeKtx1(ktxDxt5), "encode KTX1 DXT5");
		const IdTechImageDecodeResult decKtx = decodeIdTechImage(QStringLiteral("tex.ktx"), ktxDxt5, {});
		check(decKtx.decoded && decKtx.format == IdTechImageFormat::Ktx1 && decKtx.width == 32 && decKtx.height == 32
			&& decKtx.mipLevels.size() >= 5, "decode KTX1 DXT5 with mipmaps");

		const QByteArray ktxRgba = encodeKtx1Image({img}, false);
		const IdTechImageDecodeResult decKtxRgba = decodeIdTechImage(QStringLiteral("raw.ktx"), ktxRgba, {});
		check(decKtxRgba.decoded && decKtxRgba.image.pixelColor(16, 16) == img.pixelColor(16, 16), "KTX1 RGBA8 exact pixel round-trip");

		// Radiance HDR (uncompressed + RLE)
		QByteArray hdr("#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 8\n");
		for (int i = 0; i < 32; ++i) { hdr.append(char(160)); hdr.append(char(110)); hdr.append(char(60)); hdr.append(char(129)); }
		const IdTechImageDecodeResult decHdr = decodeIdTechImage(QStringLiteral("sky.hdr"), hdr, {});
		check(decHdr.decoded && decHdr.format == IdTechImageFormat::RadianceHdr && decHdr.width == 8 && decHdr.height == 4,
			"decode Radiance HDR image");

		// Netpbm P3 ASCII & P6 Binary
		const QByteArray p3 = QByteArrayLiteral("P3\n2 2\n255\n255 0 0  0 255 0\n0 0 255  255 255 255\n");
		const IdTechImageDecodeResult decP3 = decodeIdTechImage(QStringLiteral("a.ppm"), p3, {});
		check(decP3.decoded && decP3.format == IdTechImageFormat::Netpbm && decP3.image.pixelColor(0, 0) == QColor(255, 0, 0),
			"decode Netpbm P3 ASCII");
		QByteArray p6 = QByteArrayLiteral("P6\n2 2\n255\n");
		p6.append(QByteArray("\x10\x20\x30\x40\x50\x60\x70\x80\x90\xa0\xb0\xc0", 12));
		const IdTechImageDecodeResult decP6 = decodeIdTechImage(QStringLiteral("b.ppm"), p6, {});
		check(decP6.decoded && decP6.image.pixelColor(0, 0) == QColor(0x10, 0x20, 0x30), "decode Netpbm P6 binary");

		// Doom 64 4-bit sprite with big-endian RGBA5551 embedded palette
		QByteArray d64;
		putLe16(d64, 1);  // tiles
		putLe16(d64, 0);  // compressed=0 (4-bit)
		putLe16(d64, 8);  // cmpsize (stride)
		putLe16(d64, 0);  // xoffs
		putLe16(d64, 0);  // yoffs
		putLe16(d64, 16); // width (16-pixel N64 TMEM aligned)
		putLe16(d64, 8);  // height
		putLe16(d64, 8);  // tileheight
		// 16x8 4-bit pixels = 64 bytes (all index 1)
		d64.append(QByteArray(64, char(0x11)));
		// 16-colour big-endian RGBA5551 palette (index 1 = pure red opaque: r=31<<11 | a=1 = 0xF801)
		putBe16(d64, 0x0000);
		putBe16(d64, 0xF801);
		for (int c = 2; c < 16; ++c) { putBe16(d64, 0x07C1); }
		const IdTechImageDecodeResult decD64 = decodeIdTechImage(QStringLiteral("playa1.d64spr"), d64, {});
		check(decD64.decoded && decD64.format == IdTechImageFormat::Doom64Sprite
			&& decD64.image.pixelColor(2, 2).red() > 240 && decD64.image.pixelColor(2, 2).alpha() == 255,
			"decode Doom 64 4-bit sprite");

		// Heretic II BOOK v2 (.bk) composited from real archive tiles!
		QByteArray tilePng1, tilePng2;
		{ QBuffer b(&tilePng1); b.open(QIODevice::WriteOnly); QImage t1(16, 16, QImage::Format_RGBA8888); t1.fill(QColor(220, 40, 30)); t1.save(&b, "PNG"); }
		{ QBuffer b(&tilePng2); b.open(QIODevice::WriteOnly); QImage t2(16, 16, QImage::Format_RGBA8888); t2.fill(QColor(30, 120, 230)); t2.save(&b, "PNG"); }
		QByteArray bk;
		bk.append("BOOK", 4);
		putLe32(bk, 2);  // BOOK version 2
		putLe32(bk, 2);  // numTiles
		putLe32(bk, 32); // total canvas width
		putLe32(bk, 16); // total canvas height
		auto appendBkFrame = [&](const char* name, int x, int y, int w, int h) {
			putLe32(bk, quint32(x)); putLe32(bk, quint32(y)); putLe32(bk, quint32(w)); putLe32(bk, quint32(h));
			QByteArray nm(64, '\0'); std::memcpy(nm.data(), name, std::strlen(name)); bk.append(nm);
		};
		appendBkFrame("book/tile_left.png", 0, 0, 16, 16);
		appendBkFrame("book/tile_right.png", 16, 0, 16, 16);

		PackageStagingModel bkStage;
		check(bkStage.createEmpty(PackageArchiveFormat::Pak, {}, &err), "create BK test PAK");
		check(bkStage.addBytes(bk, QStringLiteral("book/page.bk"), &err), "stage page.bk");
		check(bkStage.addBytes(tilePng1, QStringLiteral("book/tile_left.png"), &err), "stage tile_left.png");
		check(bkStage.addBytes(tilePng2, QStringLiteral("book/tile_right.png"), &err), "stage tile_right.png");
		PackageWriteRequest bkReq;
		bkReq.destinationPath = tmp.filePath(QStringLiteral("heretic2_bk.pak"));
		bkReq.format = PackageArchiveFormat::Pak;
		check(bkStage.writeArchive(bkReq).succeeded(), "write BK test PAK");

		PackageArchive bkReader;
		check(bkReader.load(bkReq.destinationPath, &err), "open BK test PAK");
		const IdTechImageDecodeResult decBk = decodeIdTechImageFromArchive(bkReader, QStringLiteral("book/page.bk"), QStringLiteral("auto"));
		check(decBk.decoded && decBk.format == IdTechImageFormat::Heretic2Book
			&& decBk.image.size() == QSize(32, 16)
			&& decBk.image.pixelColor(4, 4) == QColor(220, 40, 30)
			&& decBk.image.pixelColor(24, 4) == QColor(30, 120, 230),
			"Heretic II BOOK v2 composites archived tiles accurately");

		// Daikatana WAL v3 writer + readback
		TextureExportOptions dkWalOpts;
		dkWalOpts.format = TextureExportFormat::DaikatanaWal;
		dkWalOpts.name = QStringLiteral("e1/iron");
		const TextureExportResult dkWalRes = encodeTextureExport(img, dkWalOpts);
		check(dkWalRes.succeeded && dkWalRes.bytes.size() > 892, "export Daikatana WAL v3");
		const IdTechImageDecodeResult decDkWal = decodeIdTechImage(QStringLiteral("iron.wal"), dkWalRes.bytes, {});
		check(decDkWal.decoded && decDkWal.format == IdTechImageFormat::DaikatanaWal
			&& decDkWal.width == 32 && decDkWal.height == 32 && decDkWal.mipLevels.size() >= 4,
			"decode written Daikatana WAL v3 with embedded palette and mips");

		// Call of Duty IWI v6 writer + readback
		TextureExportOptions iwiOpts;
		iwiOpts.format = TextureExportFormat::CodIwi;
		const TextureExportResult iwiRes = encodeTextureExport(img, iwiOpts);
		check(iwiRes.succeeded && iwiRes.bytes.startsWith("IWi\x06"), "export CoD IWI v6");
		const IdTechImageDecodeResult decIwi = decodeIdTechImage(QStringLiteral("wall.iwi"), iwiRes.bytes, {});
		check(decIwi.decoded && decIwi.format == IdTechImageFormat::CodIwi && decIwi.width == 32 && decIwi.height == 32,
			"decode written CoD IWI v6");
	}

	// -----------------------------------------------------------------------
	// 5. 3D Models: SMD (R/W), IQE (R/W), VOX (R), ZYM (R), MDA (R), STL (R/W), PLY (R/W)
	// -----------------------------------------------------------------------
	{
		const ModelMesh skelMesh = makeSkeletalTestMesh();
		const QStringList exportIds = modelExportFormatIds();
		check(exportIds.contains(QStringLiteral("smd")) && exportIds.contains(QStringLiteral("iqe"))
			&& exportIds.contains(QStringLiteral("stl")) && exportIds.contains(QStringLiteral("ply")),
			"modelExportFormatIds includes smd, iqe, stl, ply");

		// GoldSrc SMD round-trip
		const QByteArray smdBytes = exportEditableModel(skelMesh, QStringLiteral("smd"), 0, &err);
		check(!smdBytes.isEmpty() && smdBytes.startsWith("version 1"), "export GoldSrc SMD");
		const ModelMesh backSmd = decodeModelMesh(QStringLiteral("soldier.smd"), smdBytes);
		check(backSmd.isValid() && backSmd.format == ModelMeshFormat::GoldSrcSmd
			&& backSmd.triangleCount == 2 && backSmd.skeleton.joints.size() == 2 && !backSmd.skeleton.clips.isEmpty(),
			"decode written GoldSrc SMD with skeleton and clip");

		// Inter-Quake IQE round-trip
		const QByteArray iqeBytes = exportEditableModel(skelMesh, QStringLiteral("iqe"), 0, &err);
		check(!iqeBytes.isEmpty() && iqeBytes.startsWith("# Inter-Quake Export"), "export IQE");
		const ModelMesh backIqe = decodeModelMesh(QStringLiteral("soldier.iqe"), iqeBytes);
		check(backIqe.isValid() && backIqe.format == ModelMeshFormat::Iqe
			&& backIqe.triangleCount == 2 && backIqe.skeleton.joints.size() == 2 && !backIqe.skeleton.clips.isEmpty(),
			"decode written IQE with skeleton and clip");

		// Binary STL round-trip + ASCII STL decode
		const QByteArray stlBytes = exportEditableModel(skelMesh, QStringLiteral("stl"), 0, &err);
		check(stlBytes.size() == 84 + 2 * 50, "export binary STL");
		const ModelMesh backStl = decodeModelMesh(QStringLiteral("mesh.stl"), stlBytes);
		check(backStl.isValid() && backStl.format == ModelMeshFormat::Stl && backStl.triangleCount == 2,
			"decode written binary STL");

		const QByteArray asciiStl = QByteArrayLiteral(
			"solid tri\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 10 0 0\nvertex 0 10 0\nendloop\nendfacet\nendsolid tri\n");
		const ModelMesh decAsciiStl = decodeModelMesh(QStringLiteral("tri.stl"), asciiStl);
		check(decAsciiStl.isValid() && decAsciiStl.triangleCount == 1, "decode ASCII STL");

		// ASCII PLY round-trip + binary LE PLY decode
		const QByteArray plyBytes = exportEditableModel(skelMesh, QStringLiteral("ply"), 0, &err);
		check(plyBytes.startsWith("ply\nformat ascii 1.0"), "export ASCII PLY");
		const ModelMesh backPly = decodeModelMesh(QStringLiteral("mesh.ply"), plyBytes);
		check(backPly.isValid() && backPly.format == ModelMeshFormat::Ply && backPly.triangleCount == 2,
			"decode written ASCII PLY");

		QByteArray binPly = QByteArrayLiteral(
			"ply\nformat binary_little_endian 1.0\nelement vertex 3\n"
			"property float x\nproperty float y\nproperty float z\n"
			"element face 1\nproperty list uchar int vertex_indices\nend_header\n");
		putLeF32(binPly, 0); putLeF32(binPly, 0); putLeF32(binPly, 0);
		putLeF32(binPly, 8); putLeF32(binPly, 0); putLeF32(binPly, 0);
		putLeF32(binPly, 0); putLeF32(binPly, 8); putLeF32(binPly, 0);
		binPly.append(char(3)); putLe32(binPly, 0); putLe32(binPly, 1); putLe32(binPly, 2);
		const ModelMesh decBinPly = decodeModelMesh(QStringLiteral("bin.ply"), binPly);
		check(decBinPly.isValid() && decBinPly.triangleCount == 1, "decode binary little-endian PLY");

		// MagicaVoxel VOX (2 adjacent voxels -> 10 exposed faces -> 20 triangles!)
		QByteArray sizeChunk;
		sizeChunk.append("SIZE", 4); putLe32(sizeChunk, 12); putLe32(sizeChunk, 0);
		putLe32(sizeChunk, 2); putLe32(sizeChunk, 1); putLe32(sizeChunk, 1);
		QByteArray xyziChunk;
		xyziChunk.append("XYZI", 4); putLe32(xyziChunk, 12); putLe32(xyziChunk, 0);
		putLe32(xyziChunk, 2);
		xyziChunk.append(QByteArray("\x00\x00\x00\x01\x01\x00\x00\x02", 8));
		QByteArray vox;
		vox.append("VOX ", 4); putLe32(vox, 150);
		vox.append("MAIN", 4); putLe32(vox, 0); putLe32(vox, quint32(sizeChunk.size() + xyziChunk.size()));
		vox.append(sizeChunk); vox.append(xyziChunk);
		const ModelMesh decVox = decodeModelMesh(QStringLiteral("crate.vox"), vox);
		check(decVox.isValid() && decVox.format == ModelMeshFormat::MagicaVoxel
			&& decVox.triangleCount == 20 && !decVox.embeddedSkins.isEmpty(),
			"decode MagicaVoxel VOX (2 adjacent voxels -> 20 exposed triangles + embedded palette)");

		// DarkPlaces ZYM type 1 big-endian skeletal
		QByteArray zym(140, '\0');
		std::memcpy(zym.data(), "ZYMOTICMODEL", 12);
		qToBigEndian<quint32>(1, zym.data() + 12); // type 1
		qToBigEndian<quint32>(3, zym.data() + 48); // numverts
		qToBigEndian<quint32>(1, zym.data() + 52); // numtris
		qToBigEndian<quint32>(1, zym.data() + 56); // numshaders
		qToBigEndian<quint32>(1, zym.data() + 60); // numbones
		qToBigEndian<quint32>(1, zym.data() + 64); // numscenes
		auto addZymLump = [&](int idx, const QByteArray& d) {
			const quint32 start = quint32(zym.size());
			zym.append(d);
			qToBigEndian<quint32>(start, zym.data() + 68 + idx * 8);
			qToBigEndian<quint32>(quint32(d.size()), zym.data() + 72 + idx * 8);
		};
		QByteArray zScene(72, '\0'); std::memcpy(zScene.data(), "idle", 4);
		qToBigEndian<quint32>(1, zScene.data() + 68); // length=1
		addZymLump(0, zScene);
		QByteArray zPose;
		const float ident[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0};
		for (float f : ident) { putBeF32(zPose, f); }
		addZymLump(1, zPose);
		QByteArray zBone(40, '\0'); std::memcpy(zBone.data(), "root", 4);
		qToBigEndian<quint32>(0xffffffffu, zBone.data() + 36); // parent = -1
		addZymLump(2, zBone);
		QByteArray zVbc; putBe32(zVbc, 1); putBe32(zVbc, 1); putBe32(zVbc, 1);
		addZymLump(3, zVbc);
		QByteArray zVerts;
		putBe32(zVerts, 0); putBeF32(zVerts, 0); putBeF32(zVerts, 0); putBeF32(zVerts, 0);
		putBe32(zVerts, 0); putBeF32(zVerts, 16); putBeF32(zVerts, 0); putBeF32(zVerts, 0);
		putBe32(zVerts, 0); putBeF32(zVerts, 0); putBeF32(zVerts, 16); putBeF32(zVerts, 0);
		addZymLump(4, zVerts);
		QByteArray zUvs;
		putBeF32(zUvs, 0); putBeF32(zUvs, 0); putBeF32(zUvs, 1); putBeF32(zUvs, 0); putBeF32(zUvs, 0); putBeF32(zUvs, 1);
		addZymLump(5, zUvs);
		QByteArray zRender; putBe32(zRender, 1); putBe32(zRender, 0); putBe32(zRender, 1); putBe32(zRender, 2);
		addZymLump(6, zRender);
		QByteArray zShad(32, '\0'); std::memcpy(zShad.data(), "textures/zym", 12);
		addZymLump(7, zShad);
		qToBigEndian<quint32>(quint32(zym.size()), zym.data() + 16);
		const ModelMesh decZym = decodeModelMesh(QStringLiteral("monster.zym"), zym);
		check(decZym.isValid() && decZym.format == ModelMeshFormat::DarkPlacesZym && decZym.triangleCount == 1,
			"decode DarkPlaces ZYM skeletal model");

		// Anachronox MDA ("MDA!" wrapper with embedded MD2)
		ModelMesh staticMd2Src = skelMesh;
		staticMd2Src.skeleton = {};
		staticMd2Src.frames = {staticMd2Src.frames.first()};
		staticMd2Src.surfaces[0].frames = {staticMd2Src.surfaces[0].frames.first()};
		staticMd2Src.surfaces[0].skinPaths = {QStringLiteral("models/boots.pcx")};
		staticMd2Src.animations.clear();
		updateEditableModelMetadata(&staticMd2Src);
		const QByteArray md2Payload = exportEditableModel(staticMd2Src, QStringLiteral("md2"), 0, &err);
		check(!md2Payload.isEmpty(), "build MD2 payload for MDA test");
		QByteArray mda(84, '\0');
		std::memcpy(mda.data(), "MDA!", 4);
		qToLittleEndian<quint32>(3, mda.data() + 4);
		qToLittleEndian<quint32>(1, mda.data() + 8);
		qToLittleEndian<quint32>(1, mda.data() + 12);
		std::memcpy(mda.data() + 16, "boots.md2", 9);
		mda.append("skins/boots.tga\0", 16);
		mda.append(md2Payload);
		const ModelMesh decMda = decodeModelMesh(QStringLiteral("models/boots.mda"), mda);
		check(decMda.isValid() && decMda.format == ModelMeshFormat::AnachronoxMda
			&& decMda.triangleCount == 2 && decMda.skinPaths.contains(QStringLiteral("skins/boots.tga")),
			"decode Anachronox MDA wrapper + embedded MD2 + skin metadata");
	}

	// -----------------------------------------------------------------------
	// 6. Audio & Music: BFG MS-ADPCM .idwav full PCM decode, Sun/NeXT .au/.snd, Miles .xmi
	// -----------------------------------------------------------------------
	{
		// Doom 3 BFG MS-ADPCM .idwav (mono, 1 block of 16 bytes -> 2 header + 18 nibble samples = 20 samples)
		QByteArray msAdpcmIdWav;
		putBe32(msAdpcmIdWav, 0x6d7a7274u); // "mzrt"
		putBe64(msAdpcmIdWav, 0);
		msAdpcmIdWav.append(char(1)); // loaded
		putBe32(msAdpcmIdWav, 0); // playBegin
		putBe32(msAdpcmIdWav, 20); // playLength
		putLe16(msAdpcmIdWav, 0x0002u); // MS-ADPCM
		putLe16(msAdpcmIdWav, 1); // mono
		putLe32(msAdpcmIdWav, 22050);
		putLe32(msAdpcmIdWav, 11025);
		putLe16(msAdpcmIdWav, 16); // blockAlign
		putLe16(msAdpcmIdWav, 4);  // 4-bit ADPCM
		putLe16(msAdpcmIdWav, 2);  // extraSize = 2 (samplesPerBlock only!)
		putLe16(msAdpcmIdWav, 20); // samplesPerBlock
		putBe32(msAdpcmIdWav, 0);  // ampSize
		putBe32(msAdpcmIdWav, 16); // totalBufSize
		putBe32(msAdpcmIdWav, 1);  // bufferCount
		putBe32(msAdpcmIdWav, 20); // numSamples
		putBe32(msAdpcmIdWav, 16); // bufSize
		// 16-byte MS-ADPCM mono block: pred=0, delta=64, s1=1000, s2=500, 9 nibble bytes
		msAdpcmIdWav.append(char(0));
		putLe16(msAdpcmIdWav, 64);
		putLe16(msAdpcmIdWav, 1000);
		putLe16(msAdpcmIdWav, 500);
		msAdpcmIdWav.append(QByteArray(9, char(0x21)));

		IdWavInfo idInfo;
		check(decodeIdWavToWav(msAdpcmIdWav, &idInfo, &err) && !idInfo.wavBytes.isEmpty(),
			"decode Doom 3 BFG MS-ADPCM .idwav to PCM16 WAV");
		// Verify decoded output WAV is canonical PCM (format tag 1, 16-bit)
		check(qFromLittleEndian<quint16>(idInfo.wavBytes.constData() + 20) == 1u,
			"BFG MS-ADPCM .idwav decoded to canonical PCM16 WAV");
		const AudioClipResult adpcmClip = decodeAudioClip(QStringLiteral("imp.idwav"), msAdpcmIdWav);
		check(adpcmClip.succeeded() && adpcmClip.clip.frameCount() == 20,
			"decodeAudioClip decodes BFG MS-ADPCM .idwav frames");

		// Sun/NeXT .au/.snd write + decode + mu-law decode
		AudioClip clip;
		clip.channels = 1;
		clip.sampleRate = 22050;
		clip.samples.resize(256);
		for (int i = 0; i < 256; ++i) { clip.samples[i] = std::sin(float(i) * 0.15f) * 0.5f; }
		const QByteArray auBytes = encodeAudioSunAu(clip, &err);
		check(looksLikeSunAu(auBytes), "encode Sun/NeXT .au");
		const AudioClipResult decAu = decodeAudioClip(QStringLiteral("beep.au"), auBytes);
		check(decAu.succeeded() && decAu.clip.frameCount() == 256 && decAu.clip.sampleRate == 22050,
			"decode Sun/NeXT .au PCM16");
		const AssetAudioPlaybackSource playAu = assetAudioPlaybackSource(QStringLiteral("beep.au"), auBytes);
		check(playAu.playable() && playAu.format == QStringLiteral("AU"), "Sun/NeXT .au playable source");

		// Sun/NeXT 8-bit mu-law .snd
		QByteArray mulawAu;
		mulawAu.append(".snd", 4);
		putBe32(mulawAu, 24); putBe32(mulawAu, 64); putBe32(mulawAu, 1); putBe32(mulawAu, 8000); putBe32(mulawAu, 1);
		mulawAu.append(QByteArray(64, char(0x3f)));
		const AudioClipResult decMulaw = decodeSunAuClip(mulawAu);
		check(decMulaw.succeeded() && decMulaw.clip.frameCount() == 64, "decode Sun/NeXT mu-law .snd");

		// Miles Sound System .xmi -> .mid -> Doom .mus
		QByteArray evnt;
		evnt.append(char(0xc0)); evnt.append(char(24));       // Program change ch 0 -> guitar
		evnt.append(char(0x90)); evnt.append(char(60)); evnt.append(char(100)); evnt.append(char(30)); // Note 60 dur 30 ticks
		evnt.append(char(30));                                // Delay 30 ticks
		evnt.append(char(0x90)); evnt.append(char(64)); evnt.append(char(100)); evnt.append(char(30)); // Note 64 dur 30 ticks
		evnt.append("\xff\x2f\x00", 3);                       // End of track
		QByteArray xmidBody;
		xmidBody.append("XMID", 4);
		xmidBody.append("EVNT", 4); putBe32(xmidBody, quint32(evnt.size())); xmidBody.append(evnt);
		if (evnt.size() & 1) { xmidBody.append('\0'); }
		QByteArray xmi;
		xmi.append("FORM", 4); putBe32(xmi, quint32(xmidBody.size())); xmi.append(xmidBody);
		check(looksLikeXmi(xmi), "detect Miles XMI");
		MidiSequenceInfo xmiSeq;
		check(inspectXmi(xmi, &xmiSeq, &err) && xmiSeq.noteOnCount == 2, "inspect Miles XMI");
		const QByteArray midiFromXmi = convertXmiToMidi(xmi, &err);
		check(looksLikeStandardMidi(midiFromXmi), "convert Miles XMI -> Standard MIDI");
		const QByteArray musFromXmi = convertMidiToDoomMus(midiFromXmi, &err);
		check(looksLikeDoomMus(musFromXmi), "convert Miles XMI -> MIDI -> Doom MUS");
	}

	// -----------------------------------------------------------------------
	// 7. BSP Tools (entities extract/patch, embedded miptex extract, 2PSB/BSP2/CoD59 decompile)
	//    + idTech4 .cm -> Wavefront OBJ
	// -----------------------------------------------------------------------
	{
		const QByteArray bsp29 = makeTestQuakeBsp(29, false);
		const QByteArray bsp30 = makeTestQuakeBsp(30, true);
		const QByteArray bsp2psb = makeTestQuakeBsp(0x42535032u, false); // "2PSB"
		const QByteArray bsp2 = makeTestQuakeBsp(0x32505342u, false);    // "BSP2"
		const QByteArray cod59 = makeTestCod59Bsp();

		// Entity extract + copy-patch on BSP29 and CoD59
		QString entText;
		check(extractBspEntities(bsp29, &entText, &err) && entText.contains(QStringLiteral("Round3 Map")),
			"extract entities from Quake BSP29");
		QByteArray patched29;
		const QString newEnt = QStringLiteral("{\n\"classname\" \"worldspawn\"\n\"message\" \"Patched Round3\"\n}\n");
		check(patchBspEntities(bsp29, newEnt, &patched29, &err), "patch entities in Quake BSP29");
		QString entAfter;
		check(extractBspEntities(patched29, &entAfter, &err) && entAfter.contains(QStringLiteral("Patched Round3")),
			"patched Quake BSP29 entities read back");

		QByteArray patchedCod;
		check(patchBspEntities(cod59, newEnt, &patchedCod, &err), "patch entities in CoD IBSP v59");
		check(extractBspEntities(patchedCod, &entAfter, &err) && entAfter.contains(QStringLiteral("Patched Round3")),
			"patched CoD IBSP v59 entities read back");

		// Embedded miptex extraction (Quake BSP29 + Half-Life BSP30 with embedded palette & transparency)
		QVector<BspExtractedTexture> q1Tex, hlTex;
		check(extractBspEmbeddedTextures(bsp29, generatedIdTechPalette(QStringLiteral("quake")), &q1Tex, &err)
			&& q1Tex.size() == 1 && q1Tex.first().name == QStringLiteral("brick1")
			&& q1Tex.first().image.size() == QSize(16, 16),
			"extract embedded miptex from Quake BSP29");
		check(extractBspEmbeddedTextures(bsp30, {}, &hlTex, &err)
			&& hlTex.size() == 1 && hlTex.first().hasEmbeddedPalette
			&& hlTex.first().image.pixelColor(0, 0).alpha() == 0,
			"extract embedded miptex from Half-Life BSP30 with embedded palette and '{' alpha");

		// 2PSB, BSP2, and CoD59 decompilation
		const BspDecompileResult dec2psb = decompileBspBytes(bsp2psb);
		check(dec2psb.succeeded && dec2psb.brushCount >= 1, "decompile 2PSB (RMQ 20B faces + 32-bit edges)");
		const BspDecompileResult decBsp2 = decompileBspBytes(bsp2);
		check(decBsp2.succeeded && decBsp2.brushCount >= 1, "decompile BSP2 (28B faces + 32-bit edges)");
		const BspDecompileResult decCod59 = decompileBspBytes(cod59);
		check(decCod59.succeeded && decCod59.brushCount == 1 && decCod59.mapText.contains(QStringLiteral("cod/wall")),
			"decompile Call of Duty IBSP v59 brushes");

		// idTech4 .cm -> Wavefront OBJ
		const QByteArray cm = QByteArrayLiteral(
			"CM \"1.00\"\n"
			"collisionModel \"worldMap\" {\n"
			"\tvertices { 4\n"
			"\t\t( 0 0 0 ) ( 64 0 0 ) ( 64 64 0 ) ( 0 64 0 )\n"
			"\t}\n"
			"\tedges { 5\n"
			"\t\t( 0 0 ) 0 0\n"
			"\t\t( 0 1 ) 0 1\n"
			"\t\t( 1 2 ) 0 1\n"
			"\t\t( 2 3 ) 0 1\n"
			"\t\t( 3 0 ) 0 1\n"
			"\t}\n"
			"\tpolygons {\n"
			"\t\t4 ( 1 2 3 4 ) ( 0 0 1 ) 0 ( 0 0 0 ) ( 64 64 0 ) \"textures/common/collision\"\n"
			"\t}\n"
			"}\n");
		check(looksLikeIdTech4Cm(cm), "detect idTech4 CM");
		const IdTech4CmDocument cmDoc = parseIdTech4CmBytes(cm);
		check(cmDoc.valid && cmDoc.models.size() == 1 && cmDoc.totalPolygonCount == 1 && cmDoc.totalTriangleCount == 2,
			"parse idTech4 CM collision polygons");
		const QString cmObj = exportIdTech4CmToObj(cmDoc, &err);
		check(cmObj.contains(QStringLiteral("o worldMap")) && cmObj.contains(QStringLiteral("usemtl textures/common/collision"))
			&& cmObj.contains(QStringLiteral("f 1 2 3")),
			"export idTech4 CM polygons to Wavefront OBJ");
	}

	// -----------------------------------------------------------------------
	// 8. Format catalog registration check
	// -----------------------------------------------------------------------
	{
		for (const QString& path : {
			QStringLiteral("a.ktx"), QStringLiteral("a.hdr"), QStringLiteral("a.ppm"), QStringLiteral("a.pal"),
			QStringLiteral("a.gpl"), QStringLiteral("a.act"), QStringLiteral("a.d64spr"), QStringLiteral("a.bk"),
			QStringLiteral("a.smd"), QStringLiteral("a.iqe"), QStringLiteral("a.vox"), QStringLiteral("a.zym"),
			QStringLiteral("a.mda"), QStringLiteral("a.stl"), QStringLiteral("a.ply"), QStringLiteral("a.au"),
			QStringLiteral("a.xmi"), QStringLiteral("a.dro"), QStringLiteral("a.imf"), QStringLiteral("a.pk7"),
			QStringLiteral("a.avi"), QStringLiteral("a.ogv")}) {
			check(assetFormatForPath(path) != nullptr, "Round 3 format registered in assetFormats catalog");
		}
	}

	if (g_failures > 0) {
		std::cerr << "idtech14_round3_formats_smoke_test failed with " << g_failures << " error(s).\n";
		return EXIT_FAILURE;
	}
	std::cout << "idtech14_round3_formats_smoke_test: ALL CHECKS PASSED\n";
	return EXIT_SUCCESS;
}
