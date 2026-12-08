#include "core/package_archive.h"
#include "core/package_quakelive.h"
#include "core/package_staging.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cstdlib>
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

bool writeTempFile(const QString& path, const QByteArray& bytes)
{
	QFile f(path);
	return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir tmp;
	if (!check(tmp.isValid(), "create temporary dir")) { return EXIT_FAILURE; }

	const QByteArray payloadA = QByteArray("hello from extended archive tests\n");
	const QByteArray payloadB(2048, '\x5A');
	const QString srcA = tmp.filePath(QStringLiteral("a.txt"));
	const QString srcB = tmp.filePath(QStringLiteral("b.bin"));
	if (!check(writeTempFile(srcA, payloadA) && writeTempFile(srcB, payloadB), "write source fixtures")) {
		return EXIT_FAILURE;
	}

	// 1. SiN SPAK (.sin) with >56-char path (exceeds Quake PACK 56-byte limit, fits SPAK 120-byte limit).
	{
		const QString longPath = QStringLiteral("textures/custom_sin_episode_directory_exceeding_56_bytes/panel_wall_01.txt");
		PackageStagingModel staging;
		QString err;
		if (!check(staging.createEmpty(PackageArchiveFormat::Sin, {}, &err), "create empty SPAK")) { return EXIT_FAILURE; }
		if (!check(staging.addFile(srcA, longPath, &err), "stage long path in SPAK")) { return EXIT_FAILURE; }
		if (!check(staging.addFile(srcB, QStringLiteral("data/blob.bin"), &err), "stage blob in SPAK")) { return EXIT_FAILURE; }

		PackageWriteRequest req;
		req.destinationPath = tmp.filePath(QStringLiteral("test.sin"));
		req.format = PackageArchiveFormat::Sin;
		const PackageWriteReport rep = staging.writeArchive(req);
		if (!check(rep.succeeded(), "write .sin SPAK archive")) { return EXIT_FAILURE; }

		PackageArchive archive;
		if (!check(archive.load(req.destinationPath, &err), "load .sin SPAK archive")) { return EXIT_FAILURE; }
		if (!check(archive.format() == PackageArchiveFormat::Sin, "detect .sin format")) { return EXIT_FAILURE; }
		QByteArray readA, readB;
		if (!check(archive.readEntryBytes(longPath, &readA, &err) && readA == payloadA, "read long SPAK entry")) { return EXIT_FAILURE; }
		if (!check(archive.readEntryBytes(QStringLiteral("data/blob.bin"), &readB, &err) && readB == payloadB, "read SPAK blob")) { return EXIT_FAILURE; }
	}

	// 2. Doom 3 BFG .resources round-trip write and read.
	{
		PackageStagingModel staging;
		QString err;
		if (!check(staging.createEmpty(PackageArchiveFormat::Resources, {}, &err), "create empty .resources")) { return EXIT_FAILURE; }
		if (!check(staging.addFile(srcA, QStringLiteral("strings/english.lang"), &err), "stage entry A in .resources")) { return EXIT_FAILURE; }
		if (!check(staging.addFile(srcB, QStringLiteral("generated/data.bin"), &err), "stage entry B in .resources")) { return EXIT_FAILURE; }

		PackageWriteRequest req;
		req.destinationPath = tmp.filePath(QStringLiteral("base.resources"));
		req.format = PackageArchiveFormat::Resources;
		const PackageWriteReport rep = staging.writeArchive(req);
		if (!check(rep.succeeded(), "write .resources archive")) { return EXIT_FAILURE; }

		PackageArchive archive;
		if (!check(archive.load(req.destinationPath, &err), "load .resources archive")) { return EXIT_FAILURE; }
		if (!check(archive.format() == PackageArchiveFormat::Resources, "detect .resources format")) { return EXIT_FAILURE; }
		QByteArray readA, readB;
		if (!check(archive.readEntryBytes(QStringLiteral("strings/english.lang"), &readA, &err) && readA == payloadA, "read .resources entry A")) { return EXIT_FAILURE; }
		if (!check(archive.readEntryBytes(QStringLiteral("generated/data.bin"), &readB, &err) && readB == payloadB, "read .resources entry B")) { return EXIT_FAILURE; }
	}

	// 3. Quake Live XOR-encrypted PK3 write and transparent read.
	{
		PackageStagingModel staging;
		QString err;
		if (!check(staging.createEmpty(PackageArchiveFormat::Pk3, {}, &err), "create empty PK3")) { return EXIT_FAILURE; }
		if (!check(staging.addFile(srcA, QStringLiteral("scripts/arena.txt"), &err), "stage entry A in QL PK3")) { return EXIT_FAILURE; }
		if (!check(staging.addFile(srcB, QStringLiteral("data/big.bin"), &err), "stage entry B in QL PK3")) { return EXIT_FAILURE; }

		PackageWriteRequest req;
		req.destinationPath = tmp.filePath(QStringLiteral("pak99.pk3"));
		req.format = PackageArchiveFormat::Pk3;
		req.quakeLiveEncrypted = true;
		const PackageWriteReport rep = staging.writeArchive(req);
		if (!check(rep.succeeded(), "write Quake Live XOR PK3")) { return EXIT_FAILURE; }

		QFile rawFile(req.destinationPath);
		if (!check(rawFile.open(QIODevice::ReadOnly), "open raw QL PK3")) { return EXIT_FAILURE; }
		const QByteArray rawHead = rawFile.read(16);
		if (!check(!rawHead.startsWith("PK\x03\x04"), "raw QL PK3 must be XOR-obfuscated")) { return EXIT_FAILURE; }
		if (!check(looksLikeQuakeLiveEncryptedZip(rawHead), "detect Quake Live XOR PK3")) { return EXIT_FAILURE; }

		PackageArchive archive;
		if (!check(archive.load(req.destinationPath, &err), "load Quake Live XOR PK3 transparently")) { return EXIT_FAILURE; }
		if (!check(archive.isQuakeLiveEncrypted(), "archive reports Quake Live encryption")) { return EXIT_FAILURE; }
		QByteArray readA, readB;
		if (!check(archive.readEntryBytes(QStringLiteral("scripts/arena.txt"), &readA, &err) && readA == payloadA, "read QL PK3 entry A")) { return EXIT_FAILURE; }
		if (!check(archive.readEntryBytes(QStringLiteral("data/big.bin"), &readB, &err) && readB == payloadB, "read QL PK3 entry B")) { return EXIT_FAILURE; }
	}

	// 4. .dpk and .ipk3 ZIP-family extension detection.
	{
		if (!check(packageArchiveFormatFromFileName(QStringLiteral("map-test.dpk")) == PackageArchiveFormat::Zip, ".dpk maps to Zip")) { return EXIT_FAILURE; }
		if (!check(packageArchiveFormatFromFileName(QStringLiteral("game.ipk3")) == PackageArchiveFormat::Pk3, ".ipk3 maps to Pk3")) { return EXIT_FAILURE; }
	}

	return EXIT_SUCCESS;
}
