#include "core/fontdat.h"
#include "core/idtech_assets.h"
#include "core/idtech_image.h"

#include <QCoreApplication>
#include <QtEndian>

#include <array>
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

void putU16Be(QByteArray* out, quint16 v) { uchar b[2]; qToBigEndian<quint16>(v, b); out->append(reinterpret_cast<const char*>(b), 2); }
void putU32Be(QByteArray* out, quint32 v) { uchar b[4]; qToBigEndian<quint32>(v, b); out->append(reinterpret_cast<const char*>(b), 4); }
void putI32Le(QByteArray* out, qint32 v)  { uchar b[4]; qToLittleEndian<qint32>(v, b); out->append(reinterpret_cast<const char*>(b), 4); }
void putU32Le(QByteArray* out, quint32 v) { uchar b[4]; qToLittleEndian<quint32>(v, b); out->append(reinterpret_cast<const char*>(b), 4); }

quint32 crc32Le(const QByteArray& bytes)
{
	quint32 c = 0xFFFFFFFFu;
	for (char ch : bytes) {
		c ^= static_cast<uchar>(ch);
		for (int i = 0; i < 8; ++i) { c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); }
	}
	return c ^ 0xFFFFFFFFu;
}

QByteArray buildMinimalSfntTtf()
{
	// Minimal valid SFNT binary containing head, hhea, maxp, and name tables.
	QByteArray head(54, '\0');
	qToBigEndian<quint16>(1000, reinterpret_cast<uchar*>(head.data() + 18)); // unitsPerEm

	QByteArray hhea(36, '\0');
	qToBigEndian<qint16>(800, reinterpret_cast<uchar*>(hhea.data() + 4));
	qToBigEndian<qint16>(-200, reinterpret_cast<uchar*>(hhea.data() + 6));
	qToBigEndian<qint16>(100, reinterpret_cast<uchar*>(hhea.data() + 8));

	QByteArray maxp(6, '\0');
	qToBigEndian<quint16>(96, reinterpret_cast<uchar*>(maxp.data() + 4));

	const QByteArray fam = "SlopSynth";
	QByteArray name;
	putU16Be(&name, 0);  // format
	putU16Be(&name, 1);  // count
	putU16Be(&name, 18); // stringOffset (6 + 1*12)
	putU16Be(&name, 1);  // platformId = MacRoman
	putU16Be(&name, 0);  // encodingId
	putU16Be(&name, 0);  // languageId
	putU16Be(&name, 1);  // nameId = family
	putU16Be(&name, static_cast<quint16>(fam.size()));
	putU16Be(&name, 0);
	name.append(fam);

	struct Tbl { const char* tag; QByteArray data; };
	const Tbl tables[4] = {{"head", head}, {"hhea", hhea}, {"maxp", maxp}, {"name", name}};
	QByteArray out;
	putU32Be(&out, 0x00010000u); // TTF
	putU16Be(&out, 4); putU16Be(&out, 64); putU16Be(&out, 2); putU16Be(&out, 0);
	quint32 offset = 12 + 4 * 16;
	for (const auto& t : tables) {
		out.append(t.tag, 4);
		putU32Be(&out, 0);
		putU32Be(&out, offset);
		putU32Be(&out, static_cast<quint32>(t.data.size()));
		offset += static_cast<quint32>(t.data.size());
	}
	for (const auto& t : tables) { out.append(t.data); }
	return out;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);

	// 1. .fontdat encode -> parse -> render preview round-trip.
	{
		FontDatDocument doc;
		doc.pointSize = 16; doc.height = 18; doc.ascender = 14; doc.descender = -4;
		doc.glyphs.resize(256);
		for (int i = 0; i < 256; ++i) {
			doc.glyphs[i].code = i;
			if (i >= 32 && i < 127) {
				doc.glyphs[i].width = 8; doc.glyphs[i].height = 12;
				doc.glyphs[i].horizAdvance = 9; doc.glyphs[i].baseline = 12;
				doc.glyphs[i].s = 0.0f; doc.glyphs[i].t = 0.0f;
				doc.glyphs[i].s2 = 0.25f; doc.glyphs[i].t2 = 0.25f;
			}
		}
		QString err;
		const QByteArray bytes = encodeFontDatBytes(doc, &err);
		if (!check(bytes.size() == 7178 && err.isEmpty(), "encode .fontdat")) { return EXIT_FAILURE; }
		const FontDatParseResult parsed = parseFontDatBytes(bytes);
		if (!check(parsed.parsed && parsed.document.activeGlyphCount() == 95 && parsed.document.pointSize == 16, "parse encoded .fontdat")) {
			return EXIT_FAILURE;
		}
		QImage atlas(32, 32, QImage::Format_RGBA8888);
		atlas.fill(QColor(255, 255, 255, 255));
		const QImage rendered = renderFontDatPreview(parsed.document, atlas, 2);
		if (!check(!rendered.isNull() && rendered.width() > 100 && rendered.height() > 100, "render .fontdat preview")) {
			return EXIT_FAILURE;
		}
	}

	// 2. SFNT .ttf binary inspection.
	{
		const QByteArray ttf = buildMinimalSfntTtf();
		if (!check(looksLikeSfntFont(ttf), "detect SFNT TTF")) { return EXIT_FAILURE; }
		const SfntFontInfo info = inspectSfntFontBytes(ttf);
		if (!check(info.parsed && info.family == QStringLiteral("SlopSynth") && info.numGlyphs == 96 && info.unitsPerEm == 1000,
			"inspect SFNT TTF tables")) {
			return EXIT_FAILURE;
		}
	}

	// 3. Doom 3 BFG .crc manifest with live CRC32 verification.
	{
		QByteArray crc;
		putU32Be(&crc, 0xCC00CC00u);
		putU32Be(&crc, 1);
		QByteArray entriesBe;
		putU32Be(&entriesBe, 0x12345678u);
		putU32Be(&entriesBe, 0x9ABCDEF0u);
		putU32Be(&crc, crc32Le(entriesBe));
		putU32Be(&crc, 2);
		crc.append(entriesBe);
		const auto res = inspectIdTechAssetBytes(QStringLiteral("base.crc"), crc);
		if (!check(res.recognized && res.formatId == QStringLiteral("crc") && res.summary.contains(QStringLiteral("verified")),
			"inspect verified .crc manifest")) {
			return EXIT_FAILURE;
		}
	}

	// 4. Heretic II .bk & .os, Q2 .dm2, Q1 .dem, Q3 .dm_68, Q3/D3 .aas, Q3 .qvm, progs.dat, .tag, .skc.
	{
		// .bk
		QByteArray bk("BOOK", 4);
		putI32Le(&bk, 2); putI32Le(&bk, 1); putI32Le(&bk, 320); putI32Le(&bk, 240);
		putI32Le(&bk, 0); putI32Le(&bk, 0); putI32Le(&bk, 64); putI32Le(&bk, 64);
		bk.append(QByteArray("pics/tile0.m8").leftJustified(64, '\0', true));
		if (!check(inspectIdTechAssetBytes(QStringLiteral("book.bk"), bk).recognized, "inspect Heretic II .bk")) { return EXIT_FAILURE; }

		// .os (version 3 + CODE_EXIT)
		QByteArray os; putI32Le(&os, 3); os.append(char(20));
		if (!check(inspectIdTechAssetBytes(QStringLiteral("ds/test.os"), os).recognized, "inspect Heretic II .os")) { return EXIT_FAILURE; }

		// .dm2 (1 packet + -1 end marker)
		QByteArray dm2; putI32Le(&dm2, 4); dm2.append("abcd", 4); putI32Le(&dm2, -1);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("demos/d.dm2"), dm2).recognized, "inspect Quake II .dm2")) { return EXIT_FAILURE; }

		// .dem (Quake) & HLDEMO
		QByteArray dem = QByteArray("2\n");
		putU32Le(&dem, 4); dem.append(QByteArray(12, '\0')); dem.append("test", 4);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("demo1.dem"), dem).recognized, "inspect Quake .dem")) { return EXIT_FAILURE; }
		QByteArray hldem("HLDEMO\0\0", 8); putI32Le(&hldem, 5); putI32Le(&hldem, 48);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("hl.dem"), hldem).recognized, "inspect Half-Life HLDEMO")) { return EXIT_FAILURE; }

		// .dm_68
		QByteArray dm68; putI32Le(&dm68, 1); putI32Le(&dm68, 4); dm68.append("q3dm", 4); putI32Le(&dm68, -1); putI32Le(&dm68, -1);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("match.dm_68"), dm68).recognized, "inspect Quake III .dm_68")) { return EXIT_FAILURE; }

		// .aas (EAAS and DewmAAS)
		QByteArray aas("EAAS", 4); putI32Le(&aas, 5); putI32Le(&aas, 12345);
		for (int i = 0; i < 16; ++i) { putI32Le(&aas, 140); putI32Le(&aas, 0); }
		if (!check(inspectIdTechAssetBytes(QStringLiteral("maps/q3dm1.aas"), aas).recognized, "inspect Quake III EAAS")) { return EXIT_FAILURE; }
		if (!check(inspectIdTechAssetBytes(QStringLiteral("maps/lab.aas"), QByteArray("DewmAAS \"1.07\"\n")).recognized, "inspect Doom 3 DewmAAS")) {
			return EXIT_FAILURE;
		}

		// .qvm
		QByteArray qvm; putU32Le(&qvm, 0x12721444u); putI32Le(&qvm, 100); putI32Le(&qvm, 32); putI32Le(&qvm, 0);
		putI32Le(&qvm, 32); putI32Le(&qvm, 0); putI32Le(&qvm, 0); putI32Le(&qvm, 64);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("vm/qagame.qvm"), qvm).recognized, "inspect Quake III .qvm")) { return EXIT_FAILURE; }

		// progs.dat
		QByteArray progs(60, '\0');
		qToLittleEndian<qint32>(6, reinterpret_cast<uchar*>(progs.data()));
		if (!check(inspectIdTechAssetBytes(QStringLiteral("progs.dat"), progs).recognized, "inspect QuakeC progs.dat")) { return EXIT_FAILURE; }

		// .tag
		QByteArray tag("TAG1", 4); putI32Le(&tag, 1); putI32Le(&tag, 0); putI32Le(&tag, 16);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("body.tag"), tag).recognized, "inspect RtCW .tag")) { return EXIT_FAILURE; }

		// .skc (SKAN)
		QByteArray skan("SKAN", 4); putI32Le(&skan, 14);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("idle.skc"), skan).recognized, "inspect Ritual SKAN")) { return EXIT_FAILURE; }
	}

	// 5. Extended idTech assets: ENDOOM (4000B -> 640x400 image), BEHAVIOR (ACS), PNAMES, TEXTURE1, GENMIDI, LIT, LUX, CM.
	{
		QByteArray endoom(4000, '\0');
		const char* banner = "SLOPSTUDIO ENDOOM";
		for (int i = 0; banner[i] != '\0'; ++i) {
			endoom[i * 2] = banner[i];
			endoom[i * 2 + 1] = char(0x1E); // yellow on blue
		}
		const auto endRes = inspectIdTechAssetBytes(QStringLiteral("ENDOOM"), endoom);
		if (!check(endRes.recognized && endRes.previewImage.size() == QSize(640, 400), "inspect and render ENDOOM")) { return EXIT_FAILURE; }
		const IdTechImageDecodeResult endImg = decodeIdTechImage(QStringLiteral("ENDOOM"), endoom, {});
		if (!check(endImg.decoded && endImg.width == 640 && endImg.height == 400, "decodeIdTechImage ENDOOM")) { return EXIT_FAILURE; }

		QByteArray acs("ACS\0", 4); putI32Le(&acs, 8); putI32Le(&acs, 0); putI32Le(&acs, 0);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("BEHAVIOR"), acs).recognized, "inspect ACS BEHAVIOR")) { return EXIT_FAILURE; }

		QByteArray pnames; putI32Le(&pnames, 1); pnames.append("WALL00_1", 8);
		if (!check(inspectIdTechAssetBytes(QStringLiteral("PNAMES"), pnames).recognized, "inspect Doom PNAMES")) { return EXIT_FAILURE; }

		QByteArray genmidi("#OPL_II#", 8); genmidi.append(QByteArray(36, '\0'));
		if (!check(inspectIdTechAssetBytes(QStringLiteral("GENMIDI"), genmidi).recognized, "inspect Doom GENMIDI")) { return EXIT_FAILURE; }

		QByteArray lit("QLIT", 4); putI32Le(&lit, 1); lit.append(QByteArray(30, '\x7F'));
		if (!check(inspectIdTechAssetBytes(QStringLiteral("maps/e1m1.lit"), lit).recognized, "inspect Quake LIT")) { return EXIT_FAILURE; }

		QByteArray cm("CM \"1.00\"\ncollisionModel \"worldMap\" {\n}\n");
		if (!check(inspectIdTechAssetBytes(QStringLiteral("maps/lab.cm"), cm).recognized, "inspect idTech4 CM")) { return EXIT_FAILURE; }
	}

	return EXIT_SUCCESS;
}
