#include "core/compiler_artifact_validation.h"
#include "core/deflate.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>

#include <cstdlib>
#include <iostream>

namespace {

int fail(const char* message)
{
	std::cerr << message << "\n";
	return EXIT_FAILURE;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return false;
	}
	return file.write(bytes) == bytes.size();
}

QByteArray minimalQuakeBsp()
{
	QByteArray bytes(4 + 15 * 8, '\0');
	qToLittleEndian<qint32>(29, reinterpret_cast<uchar*>(bytes.data()));
	return bytes;
}

QByteArray minimalQuake3Bsp()
{
	QByteArray bytes(8 + 17 * 8, '\0');
	bytes[0] = 'I';
	bytes[1] = 'B';
	bytes[2] = 'S';
	bytes[3] = 'P';
	qToLittleEndian<qint32>(46, reinterpret_cast<uchar*>(bytes.data() + 4));
	return bytes;
}

QByteArray minimalQbismBsp()
{
	QByteArray bytes(8 + 19 * 8, '\0');
	bytes[0] = 'Q';
	bytes[1] = 'B';
	bytes[2] = 'S';
	bytes[3] = 'P';
	qToLittleEndian<qint32>(38, reinterpret_cast<uchar*>(bytes.data() + 4));
	return bytes;
}

QByteArray hexen2AlignedQuakeHeader()
{
	QByteArray bytes = minimalQuakeBsp();
	const int modelOffset = bytes.size();
	bytes.resize(bytes.size() + 80);
	qToLittleEndian<quint32>(modelOffset, reinterpret_cast<uchar*>(bytes.data() + 4 + 14 * 8));
	qToLittleEndian<quint32>(80, reinterpret_cast<uchar*>(bytes.data() + 4 + 14 * 8 + 4));
	return bytes;
}

slopstudio::CompilerCommandManifest manifestForOutput(const QString& path, const QString& profileId = QStringLiteral("slopmap2-bsp"))
{
	slopstudio::CompilerCommandManifest manifest;
	manifest.profileId = profileId;
	manifest.toolId = profileId.startsWith(QStringLiteral("slopmap3")) ? QStringLiteral("slopmap3") : profileId;
	manifest.engineFamily = profileId.startsWith(QStringLiteral("slopmap3")) ? QStringLiteral("idTech3") : QStringLiteral("idTech2");
	manifest.expectedOutputPaths = {path};
	return manifest;
}

bool containsText(const QStringList& values, const QString& text)
{
	return values.join('\n').contains(text, Qt::CaseInsensitive);
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir tempDir;
	if (!tempDir.isValid()) {
		return fail("Expected temporary directory.");
	}
	QDir root(tempDir.path());

	const QString missingPath = root.filePath(QStringLiteral("maps/convert.bsp"));
	if (!root.mkpath(QStringLiteral("maps")) || !writeFile(root.filePath(QStringLiteral("maps/convert-valve.bsp")), minimalQuakeBsp())) {
		return fail("Expected alternate output fixture.");
	}
	slopstudio::CompilerCommandManifest missingManifest = manifestForOutput(missingPath);
	missingManifest.arguments = {QStringLiteral("-convert"), QStringLiteral("valve")};
	const slopstudio::CompilerArtifactValidationReport missingReport = slopstudio::validateCompilerArtifacts(missingManifest);
	if (!missingReport.hasErrors() || !containsText(missingReport.warnings, QStringLiteral("#213"))) {
		return fail("Expected missing conversion output to report an error and #213 naming warning.");
	}

	const QString emptyPath = root.filePath(QStringLiteral("maps/empty.bsp"));
	if (!writeFile(emptyPath, QByteArray())) {
		return fail("Expected empty BSP fixture.");
	}
	const slopstudio::CompilerArtifactValidationReport emptyReport = slopstudio::validateCompilerArtifacts(manifestForOutput(emptyPath));
	if (!emptyReport.hasErrors() || !containsText(emptyReport.errors, QStringLiteral("empty"))) {
		return fail("Expected empty BSP output error.");
	}

	const QString q3Path = root.filePath(QStringLiteral("maps/q3.bsp"));
	if (!writeFile(q3Path, minimalQuake3Bsp())) {
		return fail("Expected Q3 BSP fixture.");
	}
	const slopstudio::CompilerArtifactValidationReport q3Report = slopstudio::validateCompilerArtifacts(manifestForOutput(q3Path, QStringLiteral("slopmap3-bsp")));
	if (q3Report.hasErrors()) {
		return fail("Expected minimal Quake III BSP header to validate for SlopMap3 profile.");
	}
	// A v46 payload begins after 17 lumps, not after the Quake Live extension.
	QByteArray q3Entities = minimalQuake3Bsp();
	const QByteArray entities = QByteArray("{\n\"classname\" \"worldspawn\"\n}\n") + '\0';
	qToLittleEndian<qint32>(q3Entities.size(), reinterpret_cast<uchar*>(q3Entities.data() + 8));
	qToLittleEndian<qint32>(entities.size(), reinterpret_cast<uchar*>(q3Entities.data() + 12));
	q3Entities += entities;
	if (!writeFile(q3Path, q3Entities) ||
		slopstudio::validateCompilerArtifacts(manifestForOutput(q3Path, QStringLiteral("slopmap3-bsp"))).hasErrors()) {
		return fail("Expected Quake III entity bytes immediately after its 17-lump header to validate.");
	}
	const slopstudio::CompilerArtifactValidationReport wrongProfileReport = slopstudio::validateCompilerArtifacts(manifestForOutput(q3Path, QStringLiteral("slopmap2-bsp")));
	if (!containsText(wrongProfileReport.warnings, QStringLiteral("#278"))) {
		return fail("Expected rough BSP family mismatch warning for SlopMap2 profile.");
	}

	// "-qbism" is a real qbsp target flag; substring matching on "q2bsp"/"quake2" used to miss it
	// and flag valid Qbism output as a family mismatch (ericw-tools qbsp/qbsp.cc).
	const QString qbismPath = root.filePath(QStringLiteral("maps/qbism.bsp"));
	if (!writeFile(qbismPath, minimalQbismBsp())) {
		return fail("Expected Qbism BSP fixture.");
	}
	slopstudio::CompilerCommandManifest qbismManifest = manifestForOutput(qbismPath);
	qbismManifest.arguments = {QStringLiteral("-qbism")};
	const slopstudio::CompilerArtifactValidationReport qbismReport = slopstudio::validateCompilerArtifacts(qbismManifest);
	if (qbismReport.hasErrors() || containsText(qbismReport.warnings, QStringLiteral("does not match the selected compiler profile"))) {
		return fail("Expected qbsp -qbism output to validate as a Quake II family BSP.");
	}
	slopstudio::CompilerCommandManifest qbismWithoutFlagManifest = manifestForOutput(qbismPath);
	if (!containsText(slopstudio::validateCompilerArtifacts(qbismWithoutFlagManifest).warnings, QStringLiteral("does not match the selected compiler profile"))) {
		return fail("Expected Qbism output without a Quake II target flag to still be flagged.");
	}
	const QString q2Path = root.filePath(QStringLiteral("maps/q2.bsp"));
	QByteArray q2 = minimalQbismBsp();
	q2.replace(0, 4, "IBSP");
	if (!writeFile(q2Path, q2)) {
		return fail("Expected Quake II BSP fixture.");
	}
	for (const auto& tool : QStringList{QStringLiteral("slopmap2-vis"), QStringLiteral("slopmap2-light")}) {
		for (const auto& path : QStringList{q2Path, qbismPath}) {
			const auto report = slopstudio::validateCompilerArtifacts(manifestForOutput(path, tool));
			if (report.hasErrors() || !report.warnings.isEmpty()) {
				return fail("Expected SlopMap2 VIS/LIGHT to preserve Quake II and Qbism without QBSP target flags.");
			}
		}
		if (!containsText(slopstudio::validateCompilerArtifacts(manifestForOutput(q3Path, tool)).warnings,
						  QStringLiteral("does not match the selected compiler profile"))) {
			return fail("Expected SlopMap2 VIS/LIGHT to still reject Quake III profile expectations.");
		}
	}
	qToLittleEndian<qint32>(999, reinterpret_cast<uchar*>(q2.data() + 4));
	if (!writeFile(q2Path, q2) ||
		!slopstudio::validateCompilerArtifacts(manifestForOutput(q2Path, QStringLiteral("slopmap2-light"))).hasErrors()) {
		return fail("Expected an unknown IBSP version to fail instead of being treated as Quake II.");
	}

	// "-convert quake2" is a conversion value, not a Quake II target flag.
	const QString convertedPath = root.filePath(QStringLiteral("maps/converted.bsp"));
	if (!writeFile(convertedPath, minimalQuakeBsp())) {
		return fail("Expected converted BSP fixture.");
	}
	slopstudio::CompilerCommandManifest convertedManifest = manifestForOutput(convertedPath);
	convertedManifest.arguments = {QStringLiteral("-convert"), QStringLiteral("quake2")};
	if (containsText(slopstudio::validateCompilerArtifacts(convertedManifest).warnings, QStringLiteral("does not match the selected compiler profile"))) {
		return fail("Expected a -convert value not to be mistaken for a Quake II target flag.");
	}

	const QString hexenPath = root.filePath(QStringLiteral("maps/hexenish.bsp"));
	if (!writeFile(hexenPath, hexen2AlignedQuakeHeader())) {
		return fail("Expected Hexen2-style BSP fixture.");
	}
	const slopstudio::CompilerArtifactValidationReport hexenReport = slopstudio::validateCompilerArtifacts(manifestForOutput(hexenPath));
	if (!containsText(hexenReport.warnings, QStringLiteral("#278"))) {
		return fail("Expected Hexen2-style model layout warning linked to #278.");
	}
	// "-hexen2" is the real flag; "h2bsp" is not an ericw-tools option at all.
	slopstudio::CompilerCommandManifest hexenFlagManifest = manifestForOutput(hexenPath);
	hexenFlagManifest.arguments = {QStringLiteral("-hexen2")};
	if (containsText(slopstudio::validateCompilerArtifacts(hexenFlagManifest).warnings, QStringLiteral("Hexen II"))) {
		return fail("Expected an explicit -hexen2 request to suppress the Hexen II layout warning.");
	}
	slopstudio::CompilerCommandManifest fakeHexenFlagManifest = manifestForOutput(hexenPath);
	fakeHexenFlagManifest.arguments = {QStringLiteral("-h2bsp")};
	if (!containsText(slopstudio::validateCompilerArtifacts(fakeHexenFlagManifest).warnings, QStringLiteral("Hexen II"))) {
		return fail("Expected a non-existent h2bsp flag not to suppress the Hexen II layout warning.");
	}

	const QString bspxPath = root.filePath(QStringLiteral("maps/light.bsp"));
	if (!writeFile(bspxPath, minimalQuakeBsp())) {
		return fail("Expected BSPX metadata gap fixture.");
	}
	slopstudio::CompilerCommandManifest bspxManifest = manifestForOutput(bspxPath, QStringLiteral("slopmap2-light"));
	bspxManifest.arguments = {QStringLiteral("-lmshift"), QStringLiteral("3"), QStringLiteral("-world_units_per_luxel"), QStringLiteral("8")};
	const slopstudio::CompilerArtifactValidationReport bspxReport = slopstudio::validateCompilerArtifacts(bspxManifest);
	if (!containsText(bspxReport.warnings, QStringLiteral("#309")) || !containsText(bspxReport.warnings, QStringLiteral("#399")) || !containsText(bspxReport.warnings, QStringLiteral("#415")) || !containsText(bspxReport.warnings, QStringLiteral("#249"))) {
		return fail("Expected missing BSPX lightmap metadata warnings linked to #309/#399/#415/#249.");
	}

	// "-bspx" is a bare flag; the old needle "-bspx " (with a trailing space) matched no real option.
	const QString bspxFlagPath = root.filePath(QStringLiteral("maps/bspxflag.bsp"));
	if (!writeFile(bspxFlagPath, minimalQuakeBsp())) {
		return fail("Expected bare -bspx fixture.");
	}
	slopstudio::CompilerCommandManifest bspxFlagManifest = manifestForOutput(bspxFlagPath, QStringLiteral("slopmap2-light"));
	bspxFlagManifest.arguments = {QStringLiteral("-bspx")};
	const slopstudio::CompilerArtifactValidationReport bspxFlagReport = slopstudio::validateCompilerArtifacts(bspxFlagManifest);
	if (!containsText(bspxFlagReport.warnings, QStringLiteral("RGBLIGHTING")) || !containsText(bspxFlagReport.warnings, QStringLiteral("LIGHTINGDIR"))) {
		return fail("Expected a bare -bspx request to expect both BSPX lightmap lumps.");
	}

	const QString truncatedPath = root.filePath(QStringLiteral("maps/truncated.bsp"));
	if (!writeFile(truncatedPath, QByteArray("IBSP"))) {
		return fail("Expected truncated BSP fixture.");
	}
	const slopstudio::CompilerArtifactValidationReport truncatedReport = slopstudio::validateCompilerArtifacts(manifestForOutput(truncatedPath));
	if (!truncatedReport.hasErrors() || !containsText(truncatedReport.errors, QStringLiteral("too small"))) {
		return fail("Expected truncated BSP header error.");
	}

	// Build a valid future-proof RLIT v1.0 container bound to a target BSP (192-byte header, 72-byte lump directory, CRC-32, optional zlib).
	const auto buildRelightContainer = [](quint32 family, const QByteArray& targetBspBytes, const QVector<QPair<QByteArray, QByteArray>>& lumps, quint64 flags = 1ULL, quint32 modelCount = 2u, bool compressLumps = false, quint16 versionMinor = 0u, quint16 minReaderMinor = 0u, quint32 headerBytes = 192u, quint32 entryBytes = 72u, quint64 requiredFeatures = 0ULL) {
		QByteArray out(static_cast<qsizetype>(headerBytes), '\0');
		out.replace(0, 4, "RLIT");
		qToLittleEndian<quint16>(1u, reinterpret_cast<uchar*>(out.data() + 4));
		qToLittleEndian<quint16>(versionMinor, reinterpret_cast<uchar*>(out.data() + 6));
		qToLittleEndian<quint16>(1u, reinterpret_cast<uchar*>(out.data() + 8));
		qToLittleEndian<quint16>(minReaderMinor, reinterpret_cast<uchar*>(out.data() + 10));
		qToLittleEndian<quint32>(headerBytes, reinterpret_cast<uchar*>(out.data() + 12));
		qToLittleEndian<quint32>(entryBytes, reinterpret_cast<uchar*>(out.data() + 16));
		qToLittleEndian<quint32>(static_cast<quint32>(lumps.size()), reinterpret_cast<uchar*>(out.data() + 20));
		qToLittleEndian<quint64>(static_cast<quint64>(headerBytes), reinterpret_cast<uchar*>(out.data() + 24));
		qToLittleEndian<quint32>(family, reinterpret_cast<uchar*>(out.data() + 64));
		qToLittleEndian<quint64>(static_cast<quint64>(targetBspBytes.size()), reinterpret_cast<uchar*>(out.data() + 72));
		qToLittleEndian<quint32>(modelCount, reinterpret_cast<uchar*>(out.data() + 88));
		const QByteArray sha = QCryptographicHash::hash(targetBspBytes, QCryptographicHash::Sha256);
		out.replace(96, 32, sha);
		out.replace(160, 8, "sloptest");

		const quint64 tableBytes = static_cast<quint64>(lumps.size()) * static_cast<quint64>(entryBytes);
		quint64 dataOffset = static_cast<quint64>(headerBytes) + tableBytes;
		QByteArray table(static_cast<qsizetype>(tableBytes), '\0');
		QByteArray payloads;
		bool anyCompressed = false;
		for (qsizetype i = 0; i < lumps.size(); ++i) {
			const qsizetype entryOffset = i * static_cast<qsizetype>(entryBytes);
			const QByteArray name = lumps.at(i).first.left(31);
			const QByteArray& raw = lumps.at(i).second;
			QByteArray stored = raw;
			quint32 lumpFlags = 0u;
			if (compressLumps && !raw.isEmpty()) {
				// RFC 1950 zlib stream: 0x78 0x9C + raw deflate + big-endian Adler-32.
				QByteArray z;
				z.append('\x78');
				z.append('\x9c');
				z.append(slopstudio::deflateRaw(raw));
				const quint32 adler = slopstudio::adler32Bytes(raw);
				uchar adlerBe[4];
				qToBigEndian<quint32>(adler, adlerBe);
				z.append(reinterpret_cast<const char*>(adlerBe), 4);
				stored = z;
				lumpFlags = 1u;
				anyCompressed = true;
			}
			table.replace(entryOffset, name.size(), name);
			qToLittleEndian<quint64>(dataOffset, reinterpret_cast<uchar*>(table.data() + entryOffset + 32));
			qToLittleEndian<quint64>(static_cast<quint64>(stored.size()), reinterpret_cast<uchar*>(table.data() + entryOffset + 40));
			qToLittleEndian<quint64>(static_cast<quint64>(raw.size()), reinterpret_cast<uchar*>(table.data() + entryOffset + 48));
			qToLittleEndian<quint32>(lumpFlags, reinterpret_cast<uchar*>(table.data() + entryOffset + 56));
			qToLittleEndian<quint32>(slopstudio::crc32Bytes(raw), reinterpret_cast<uchar*>(table.data() + entryOffset + 60));
			qToLittleEndian<quint16>(1u, reinterpret_cast<uchar*>(table.data() + entryOffset + 64));
			qToLittleEndian<quint16>(1u, reinterpret_cast<uchar*>(table.data() + entryOffset + 66));
			payloads.append(stored);
			dataOffset += static_cast<quint64>(stored.size());
			while (dataOffset % 8u != 0u) {
				payloads.append('\0');
				++dataOffset;
			}
		}
		if (anyCompressed) {
			flags |= (1ULL << 18);
			requiredFeatures |= (1ULL << 0);
		}
		qToLittleEndian<quint64>(dataOffset, reinterpret_cast<uchar*>(out.data() + 32));
		qToLittleEndian<quint64>(flags, reinterpret_cast<uchar*>(out.data() + 40));
		qToLittleEndian<quint64>(requiredFeatures, reinterpret_cast<uchar*>(out.data() + 48));
		qToLittleEndian<quint32>(0u, reinterpret_cast<uchar*>(out.data() + 92));
		const quint32 hdrCrc = slopstudio::crc32View(QByteArrayView(out.constData(), static_cast<qsizetype>(headerBytes)), 0u);
		qToLittleEndian<quint32>(hdrCrc, reinterpret_cast<uchar*>(out.data() + 92));
		out.append(table);
		out.append(payloads);
		return out;
	};

	// Valid SlopMap2 .relight bound to bspxPath; -relight must also suppress BSPX-on-BSP warnings.
	const QByteArray q1BspBytes = minimalQuakeBsp();
	const QString relightQ1Path = root.filePath(QStringLiteral("maps/light.relight"));
	if (!writeFile(relightQ1Path, buildRelightContainer(1u, q1BspBytes, {
		{"LIGHTING_SETTINGS", "{}"},
		{"LMOFFSET", QByteArray(4, '\0')},
		{"RGBLIGHTING", QByteArray(12, '\x20')},
	}))) {
		return fail("Expected SlopMap2 .relight fixture.");
	}
	slopstudio::CompilerCommandManifest relightQ1Manifest = manifestForOutput(bspxPath, QStringLiteral("slopmap2-light"));
	relightQ1Manifest.inputPaths = {bspxPath};
	relightQ1Manifest.expectedOutputPaths << relightQ1Path;
	relightQ1Manifest.arguments = {QStringLiteral("-relight"), QStringLiteral("-world_units_per_luxel"), QStringLiteral("8")};
	const slopstudio::CompilerArtifactValidationReport relightQ1Report = slopstudio::validateCompilerArtifacts(relightQ1Manifest);
	if (relightQ1Report.hasErrors() || relightQ1Report.hasWarnings()) {
		return fail("Expected valid SlopMap2 .relight with matching target BSP to validate cleanly without BSPX warnings.");
	}

	// Valid SlopMap3 .relight bound to q3Path (which currently holds q3Entities).
	const QString relightQ3Path = root.filePath(QStringLiteral("maps/q3.relight"));
	if (!writeFile(relightQ3Path, buildRelightContainer(10u, q3Entities, {
		{"LIGHTING_SETTINGS", "{}"},
		{"Q3_LIGHTMAPS", QByteArray(12, '\x30')},
		{"Q3_LIGHTMAPS_HDR", QByteArray(16, '\x01')},
		{"Q3_LIGHTMAP_INFO", QByteArray(24, '\0')},
		{"Q3_SURFACE_LIGHT", QByteArray(16, '\0')},
		{"Q3_VERTEX_LIGHT", QByteArray(16, '\0')},
	}))) {
		return fail("Expected SlopMap3 .relight fixture.");
	}
	slopstudio::CompilerCommandManifest relightQ3Manifest = manifestForOutput(relightQ3Path, QStringLiteral("slopmap3-light"));
	relightQ3Manifest.engineFamily = QStringLiteral("idTech3");
	relightQ3Manifest.inputPaths = {q3Path};
	relightQ3Manifest.arguments = {QStringLiteral("-light"), QStringLiteral("-relight"), QStringLiteral("-hdr")};
	const slopstudio::CompilerArtifactValidationReport relightQ3Report = slopstudio::validateCompilerArtifacts(relightQ3Manifest);
	if (relightQ3Report.hasErrors() || relightQ3Report.hasWarnings()) {
		return fail("Expected valid SlopMap3 .relight with matching target BSP to validate cleanly.");
	}

	// Mismatched target BSP SHA-256 must fail validation.
	relightQ3Manifest.inputPaths = {bspxPath};
	const slopstudio::CompilerArtifactValidationReport mismatchRelightReport = slopstudio::validateCompilerArtifacts(relightQ3Manifest);
	if (!mismatchRelightReport.hasErrors()) {
		return fail("Expected .relight bound to a different BSP to fail artifact validation.");
	}

	// Valid entity-lighting-only .relight (-relight -onlyents) without surface lightmaps must validate cleanly.
	const QString relightOnlyEntsPath = root.filePath(QStringLiteral("maps/onlyents.relight"));
	const QByteArray validEntityLights = QByteArrayLiteral(
		R"({"schema":"slopstudio.relight.entity-lights","schema_version":1,"worldspawn":{},"lights":[],"models":[{"model_index":1}]})");
	const QByteArray validLightingEnts = QByteArrayLiteral("{\n\"classname\" \"worldspawn\"\n}\n");
	const QByteArray validLightstyles = QByteArrayLiteral(
		R"({"schema":"slopstudio.relight.lightstyles","schema_version":1,"styles":[{"style":0,"kind":"normal"}]})");
	if (!writeFile(relightOnlyEntsPath, buildRelightContainer(8u, q1BspBytes, {
		{"ENTITY_LIGHTS", validEntityLights},
		{"LIGHTING_ENTITIES", validLightingEnts},
		{"LIGHTING_SETTINGS", "{}"},
		{"LIGHTSTYLES", validLightstyles},
	}, (1u << 8) | (1u << 9), 2u))) {
		return fail("Expected entity-lighting-only .relight fixture.");
	}
	slopstudio::CompilerCommandManifest onlyEntsManifest = manifestForOutput(relightOnlyEntsPath, QStringLiteral("slopmap2-light"));
	onlyEntsManifest.inputPaths = {bspxPath};
	onlyEntsManifest.arguments = {QStringLiteral("-relight"), QStringLiteral("-onlyents")};
	const slopstudio::CompilerArtifactValidationReport onlyEntsReport = slopstudio::validateCompilerArtifacts(onlyEntsManifest);
	if (onlyEntsReport.hasErrors() || onlyEntsReport.hasWarnings()) {
		return fail("Expected valid entity-lighting-only .relight to validate cleanly.");
	}

	// Out-of-range model_index in ENTITY_LIGHTS must fail validation.
	const QString badEntsRelightPath = root.filePath(QStringLiteral("maps/badents.relight"));
	if (!writeFile(badEntsRelightPath, buildRelightContainer(8u, q1BspBytes, {
		{"ENTITY_LIGHTS", QByteArrayLiteral(R"({"schema":"slopstudio.relight.entity-lights","schema_version":1,"worldspawn":{},"lights":[],"models":[{"model_index":9}]})")},
		{"LIGHTING_ENTITIES", validLightingEnts},
		{"LIGHTING_SETTINGS", "{}"},
	}, (1u << 8), 2u))) {
		return fail("Expected invalid ENTITY_LIGHTS fixture.");
	}
	slopstudio::CompilerCommandManifest badEntsManifest = manifestForOutput(badEntsRelightPath, QStringLiteral("slopmap2-light"));
	badEntsManifest.inputPaths = {bspxPath};
	badEntsManifest.arguments = {QStringLiteral("-relight"), QStringLiteral("-onlyents")};
	if (!slopstudio::validateCompilerArtifacts(badEntsManifest).hasErrors()) {
		return fail("Expected ENTITY_LIGHTS with out-of-range model_index to fail validation.");
	}

	// Compressed RLIT v1 with COLOR_PIPELINE, ATMOSPHERE, SURFACE_MATERIALS, INDIRECT_RGBLIGHTING,
	// REFLECTION_PROBES, METADATA, and LIGHTGRID_OCTREE_HDR must validate cleanly.
	const QString relightAllOptPath = root.filePath(QStringLiteral("maps/allopt.relight"));
	const quint32 allOptFlags = (1u << 0) | (1u << 10) | (1u << 12) | (1u << 13) | (1u << 14) | (1u << 15) | (1u << 16) | (1u << 17);
	if (!writeFile(relightAllOptPath, buildRelightContainer(8u, q1BspBytes, {
		{"ATMOSPHERE", QByteArrayLiteral(R"({"schema":"slopstudio.relight.atmosphere","schema_version":1,"fog":{"enabled":true,"density":0.002}})")},
		{"COLOR_PIPELINE", QByteArrayLiteral(R"({"schema":"slopstudio.relight.color-pipeline","schema_version":1,"colorspace":"linear","overbright_scale":2.0,"sdr_tonemap":"aces"})")},
		{"INDIRECT_RGBLIGHTING", QByteArray(12, '\x10')},
		{"LIGHTGRID_OCTREE_HDR", QByteArray(64, '\0')},
		{"LIGHTING_SETTINGS", "{}"},
		{"LMOFFSET", QByteArray(4, '\0')},
		{"METADATA", QByteArrayLiteral(R"({"schema":"slopstudio.relight.metadata","schema_version":1,"variant":"dusk","author":"tester"})")},
		{"REFLECTION_PROBES", QByteArrayLiteral(R"({"schema":"slopstudio.relight.reflection-probes","schema_version":1,"probes":[{"name":"p0","origin":[0,0,64]}]})")},
		{"RGBLIGHTING", QByteArray(12, '\x20')},
		{"SURFACE_MATERIALS", QByteArrayLiteral(R"({"schema":"slopstudio.relight.surface-materials","schema_version":1,"materials":[],"movers":[{"model_index":1,"dynamic_lightgrid":true}]})")},
	}, allOptFlags, 2u, true))) {
		return fail("Expected compressed all-optional .relight fixture.");
	}
	slopstudio::CompilerCommandManifest allOptManifest = manifestForOutput(relightAllOptPath, QStringLiteral("slopmap2-light"));
	allOptManifest.inputPaths = {bspxPath};
	allOptManifest.arguments = {QStringLiteral("-relight"), QStringLiteral("-relight_compress"), QStringLiteral("-relight_indirect")};
	const slopstudio::CompilerArtifactValidationReport allOptReport = slopstudio::validateCompilerArtifacts(allOptManifest);
	if (allOptReport.hasErrors() || allOptReport.hasWarnings()) {
		return fail("Expected compressed RLIT v1 with all optional lumps to validate cleanly.");
	}

	// Out-of-range mover model_index in SURFACE_MATERIALS must fail validation.
	const QString badMoverPath = root.filePath(QStringLiteral("maps/badmover.relight"));
	if (!writeFile(badMoverPath, buildRelightContainer(8u, q1BspBytes, {
		{"LIGHTING_SETTINGS", "{}"},
		{"LMOFFSET", QByteArray(4, '\0')},
		{"RGBLIGHTING", QByteArray(12, '\x20')},
		{"SURFACE_MATERIALS", QByteArrayLiteral(R"({"schema":"slopstudio.relight.surface-materials","schema_version":1,"materials":[],"movers":[{"model_index":9}]})")},
	}, (1u << 0) | (1u << 14), 2u, false))) {
		return fail("Expected bad mover .relight fixture.");
	}
	slopstudio::CompilerCommandManifest badMoverManifest = manifestForOutput(badMoverPath, QStringLiteral("slopmap2-light"));
	badMoverManifest.inputPaths = {bspxPath};
	badMoverManifest.arguments = {QStringLiteral("-relight")};
	if (!slopstudio::validateCompilerArtifacts(badMoverManifest).hasErrors()) {
		return fail("Expected SURFACE_MATERIALS with out-of-range mover model_index to fail validation.");
	}

	// Forward-compatible RLIT v1.2 container (extended 224-byte header, 88-byte lump entries, unknown advisory flag bit 40)
	// MUST validate cleanly on a v1.0 validator.
	const QString relightV12Path = root.filePath(QStringLiteral("maps/future_v12.relight"));
	const QByteArray v12Bytes = buildRelightContainer(1u, q1BspBytes, {
		{"FUTURE_GI_DATA", QByteArray(16, '\x5a')},
		{"LIGHTING_SETTINGS", "{}"},
		{"LMOFFSET", QByteArray(4, '\0')},
		{"RGBLIGHTING", QByteArray(12, '\x20')},
	}, (1ULL << 0) | (1ULL << 40), 2u, false, 2u, 0u, 224u, 88u, 0ULL);
	if (!writeFile(relightV12Path, v12Bytes)) {
		return fail("Expected forward-compatible RLIT v1.2 fixture.");
	}
	slopstudio::CompilerCommandManifest v12Manifest = manifestForOutput(relightV12Path, QStringLiteral("slopmap2-light"));
	v12Manifest.inputPaths = {bspxPath};
	v12Manifest.arguments = {QStringLiteral("-relight")};
	const slopstudio::CompilerArtifactValidationReport v12Report = slopstudio::validateCompilerArtifacts(v12Manifest);
	if (v12Report.hasErrors() || v12Report.hasWarnings()) {
		return fail("Expected forward-compatible RLIT v1.2 container to validate cleanly.");
	}

	// Corrupted payload byte (CRC-32 mismatch) MUST fail validation (RGBLIGHTING is 12 bytes + 4 bytes 8-byte alignment pad).
	const QString badCrcPath = root.filePath(QStringLiteral("maps/badcrc.relight"));
	QByteArray badCrcBytes = v12Bytes;
	badCrcBytes[badCrcBytes.size() - 8] = static_cast<char>(badCrcBytes[badCrcBytes.size() - 8] ^ 0x01);
	if (!writeFile(badCrcPath, badCrcBytes)) {
		return fail("Expected bad CRC RLIT fixture.");
	}
	slopstudio::CompilerCommandManifest badCrcManifest = manifestForOutput(badCrcPath, QStringLiteral("slopmap2-light"));
	badCrcManifest.inputPaths = {bspxPath};
	badCrcManifest.arguments = {QStringLiteral("-relight")};
	if (!slopstudio::validateCompilerArtifacts(badCrcManifest).hasErrors()) {
		return fail("Expected corrupted payload CRC-32 RLIT file to fail validation.");
	}

	// Incompatible min_reader_minor (v1.1) and unknown required_features bit MUST fail validation.
	const QString badMinReaderPath = root.filePath(QStringLiteral("maps/minreader11.relight"));
	if (!writeFile(badMinReaderPath, buildRelightContainer(1u, q1BspBytes, {
		{"LMOFFSET", QByteArray(4, '\0')},
		{"RGBLIGHTING", QByteArray(12, '\x20')},
	}, 1ULL, 2u, false, 1u, 1u))) {
		return fail("Expected min_reader 1.1 fixture.");
	}
	slopstudio::CompilerCommandManifest badMinReaderManifest = manifestForOutput(badMinReaderPath, QStringLiteral("slopmap2-light"));
	badMinReaderManifest.inputPaths = {bspxPath};
	badMinReaderManifest.arguments = {QStringLiteral("-relight")};
	if (!slopstudio::validateCompilerArtifacts(badMinReaderManifest).hasErrors()) {
		return fail("Expected RLIT file requiring reader v1.1 to fail validation.");
	}

	const QString badReqFeatPath = root.filePath(QStringLiteral("maps/badreqfeat.relight"));
	if (!writeFile(badReqFeatPath, buildRelightContainer(1u, q1BspBytes, {
		{"LMOFFSET", QByteArray(4, '\0')},
		{"RGBLIGHTING", QByteArray(12, '\x20')},
	}, 1ULL, 2u, false, 0u, 0u, 192u, 72u, (1ULL << 5)))) {
		return fail("Expected unknown required_features fixture.");
	}
	slopstudio::CompilerCommandManifest badReqFeatManifest = manifestForOutput(badReqFeatPath, QStringLiteral("slopmap2-light"));
	badReqFeatManifest.inputPaths = {bspxPath};
	badReqFeatManifest.arguments = {QStringLiteral("-relight")};
	if (!slopstudio::validateCompilerArtifacts(badReqFeatManifest).hasErrors()) {
		return fail("Expected RLIT file with unknown required_features bit to fail validation.");
	}

	// RBSP v1 output under slopmap3-bsp should validate cleanly.
	const QString rbspPath = root.filePath(QStringLiteral("maps/raven.bsp"));
	QByteArray rbspBytes(8 + 18 * 8, '\0');
	rbspBytes.replace(0, 4, "RBSP");
	qToLittleEndian<qint32>(1, reinterpret_cast<uchar*>(rbspBytes.data() + 4));
	if (!writeFile(rbspPath, rbspBytes)) {
		return fail("Expected RBSP fixture.");
	}
	slopstudio::CompilerCommandManifest rbspManifest = manifestForOutput(rbspPath, QStringLiteral("slopmap3-bsp"));
	rbspManifest.engineFamily = QStringLiteral("idTech3");
	if (slopstudio::validateCompilerArtifacts(rbspManifest).hasErrors() || slopstudio::validateCompilerArtifacts(rbspManifest).hasWarnings()) {
		return fail("Expected Raven RBSP v1 output to validate cleanly under slopmap3-bsp.");
	}

	return EXIT_SUCCESS;
}
