#include "core/compiler_artifact_validation.h"
#include "core/deflate.h"
#include "core/level_doom_nodes.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QtEndian>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr qsizetype kQ1HeaderLumps = 15;
constexpr qsizetype kQ2HeaderLumps = 19;
// Quake III's qfiles.h specifies 17 lumps. q3map2 also supports an 18th
// advertisement lump for Quake Live v47; it is not part of the v46 header.
// See the existing BSP format references in docs/CREDITS.md.
constexpr qsizetype kQ3HeaderLumps = 17;
constexpr qsizetype kQuakeLiveHeaderLumps = 18;
constexpr qsizetype kLumpBytes = 8;
constexpr qsizetype kQ1HeaderBytes = 4 + kQ1HeaderLumps * kLumpBytes;
constexpr qsizetype kQ2HeaderBytes = 8 + kQ2HeaderLumps * kLumpBytes;
constexpr qsizetype kQ3HeaderBytes = 8 + kQ3HeaderLumps * kLumpBytes;
constexpr qsizetype kQuakeLiveHeaderBytes = 8 + kQuakeLiveHeaderLumps * kLumpBytes;
constexpr qsizetype kQ1ModelLump = 14;
constexpr qsizetype kQ1FaceLump = 7;
constexpr qsizetype kQ1TexinfoLump = 6;
constexpr qsizetype kQ1SurfedgesLump = 13;
constexpr qsizetype kQ2FaceLump = 6;
constexpr qsizetype kQ2TexinfoLump = 5;
constexpr qsizetype kQ2SurfedgesLump = 12;

struct BspLump {
	quint32 offset = 0;
	quint32 length = 0;
};

enum class BspFamily {
	Unknown,
	QuakeBsp29,
	HalfLifeBsp30,
	QuakeBsp2,
	QuakeBsp2Rmq,
	Quake2Ibsp,
	QbismIbsp,
	Quake3Ibsp,
	QuakeLiveIbsp,
	RavenRbsp,
	QfusionFbsp,
};

struct BspHeaderInfo {
	BspFamily family = BspFamily::Unknown;
	QString displayName;
	qsizetype headerBytes = 0;
	QVector<BspLump> lumps;
	bool usesQ1Layout = false;
	bool usesQ2Layout = false;
	bool usesQ3Layout = false;
};

QString nativePath(const QString& path)
{
	return QDir::toNativeSeparators(QDir::cleanPath(path));
}

void addFinding(CompilerArtifactValidationReport* report, const QString& level, const QString& path, const QString& message)
{
	if (!report || message.trimmed().isEmpty()) {
		return;
	}
	CompilerArtifactValidationFinding finding;
	finding.level = level;
	finding.path = QDir::cleanPath(path);
	finding.message = message.trimmed();
	report->findings.push_back(finding);
	if (level == QStringLiteral("error")) {
		report->errors.push_back(finding.message);
	} else {
		report->warnings.push_back(finding.message);
	}
}

void addWarning(CompilerArtifactValidationReport* report, const QString& path, const QString& message)
{
	addFinding(report, QStringLiteral("warning"), path, message);
}

void addError(CompilerArtifactValidationReport* report, const QString& path, const QString& message)
{
	addFinding(report, QStringLiteral("error"), path, message);
}

// Matches whole arguments only. Substring matching used to confuse "-convert quake2" (a conversion
// value) with a Quake II target flag and never matched "-qbism" at all.
bool containsArgument(const QStringList& arguments, const QStringList& candidates)
{
	for (const QString& argument : arguments) {
		const QString trimmed = argument.trimmed();
		for (const QString& candidate : candidates) {
			if (trimmed.compare(candidate, Qt::CaseInsensitive) == 0) {
				return true;
			}
		}
	}
	return false;
}

quint32 readU32(const QByteArray& bytes, qsizetype offset)
{
	if (offset < 0 || offset + 4 > bytes.size()) {
		return 0;
	}
	return qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
}

qint32 readI32(const QByteArray& bytes, qsizetype offset)
{
	return static_cast<qint32>(readU32(bytes, offset));
}

qint16 readI16(const QByteArray& bytes, qsizetype offset)
{
	if (offset < 0 || offset + 2 > bytes.size()) {
		return 0;
	}
	return qFromLittleEndian<qint16>(reinterpret_cast<const uchar*>(bytes.constData() + offset));
}

QString readAsciiName(const QByteArray& bytes, qsizetype offset, qsizetype length)
{
	QByteArray name;
	for (qsizetype i = 0; i < length && offset + i < bytes.size(); ++i) {
		const char ch = bytes.at(offset + i);
		if (ch == '\0') {
			break;
		}
		name.append(ch);
	}
	return QString::fromLatin1(name).trimmed();
}

QVector<BspLump> readLumps(const QByteArray& bytes, qsizetype offset, qsizetype count)
{
	QVector<BspLump> lumps;
	for (qsizetype i = 0; i < count; ++i) {
		const qsizetype lumpOffset = offset + i * kLumpBytes;
		lumps.push_back({readU32(bytes, lumpOffset), readU32(bytes, lumpOffset + 4)});
	}
	return lumps;
}

BspHeaderInfo inspectBspHeader(const QByteArray& bytes)
{
	BspHeaderInfo info;
	if (bytes.size() < 4) {
		return info;
	}

	const QByteArray ident = bytes.left(4);
	const qint32 firstWord = readI32(bytes, 0);
	if (ident == "IBSP" && bytes.size() >= 8) {
		const qint32 version = readI32(bytes, 4);
		if (version != 38 && version != 46 && version != 47) {
			return info;
		}
		const qsizetype headerBytes = version == 46 ? kQ3HeaderBytes : version == 47 ? kQuakeLiveHeaderBytes : kQ2HeaderBytes;
		if (bytes.size() < headerBytes) {
			return info;
		}
		info.family = version == 46 ? BspFamily::Quake3Ibsp : version == 47 ? BspFamily::QuakeLiveIbsp : BspFamily::Quake2Ibsp;
		info.displayName = version == 46 ? QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Quake III IBSP v46") : version == 47 ? QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Quake Live IBSP v47") : QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Quake II IBSP v%1").arg(version);
		info.headerBytes = headerBytes;
		info.lumps = readLumps(bytes, 8, version == 46 ? kQ3HeaderLumps : version == 47 ? kQuakeLiveHeaderLumps : kQ2HeaderLumps);
		info.usesQ2Layout = version != 46 && version != 47;
		info.usesQ3Layout = version == 46 || version == 47;
		return info;
	}
	if ((ident == "RBSP" || ident == "FBSP") && bytes.size() >= kQuakeLiveHeaderBytes && readI32(bytes, 4) == 1) {
		const bool isRaven = ident == "RBSP";
		info.family = isRaven ? BspFamily::RavenRbsp : BspFamily::QfusionFbsp;
		info.displayName = isRaven
			? QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Raven RBSP v1")
			: QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Qfusion FBSP v1");
		info.headerBytes = kQuakeLiveHeaderBytes;
		info.lumps = readLumps(bytes, 8, kQuakeLiveHeaderLumps);
		info.usesQ3Layout = true;
		return info;
	}
	if (ident == "QBSP" && bytes.size() >= kQ2HeaderBytes && readI32(bytes, 4) == 38) {
		info.family = BspFamily::QbismIbsp;
		info.displayName = QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Qbism IBSP v%1").arg(readI32(bytes, 4));
		info.headerBytes = kQ2HeaderBytes;
		info.lumps = readLumps(bytes, 8, kQ2HeaderLumps);
		info.usesQ2Layout = true;
		return info;
	}
	if (ident == "BSP2" && bytes.size() >= kQ1HeaderBytes) {
		info.family = BspFamily::QuakeBsp2;
		info.displayName = QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Quake BSP2");
		info.headerBytes = kQ1HeaderBytes;
		info.lumps = readLumps(bytes, 4, kQ1HeaderLumps);
		info.usesQ1Layout = true;
		return info;
	}
	if (ident == "2PSB" && bytes.size() >= kQ1HeaderBytes) {
		info.family = BspFamily::QuakeBsp2Rmq;
		info.displayName = QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Quake BSP2-RMQ");
		info.headerBytes = kQ1HeaderBytes;
		info.lumps = readLumps(bytes, 4, kQ1HeaderLumps);
		info.usesQ1Layout = true;
		return info;
	}
	if ((firstWord == 29 || firstWord == 30) && bytes.size() >= kQ1HeaderBytes) {
		info.family = firstWord == 30 ? BspFamily::HalfLifeBsp30 : BspFamily::QuakeBsp29;
		info.displayName = firstWord == 30 ? QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Half-Life BSP v30") : QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Quake BSP v29");
		info.headerBytes = kQ1HeaderBytes;
		info.lumps = readLumps(bytes, 4, kQ1HeaderLumps);
		info.usesQ1Layout = true;
		return info;
	}
	return info;
}

qsizetype alignedBspxOffset(const BspHeaderInfo& info)
{
	quint64 end = static_cast<quint64>(info.headerBytes);
	for (const BspLump& lump : info.lumps) {
		end = std::max<quint64>(end, static_cast<quint64>(lump.offset) + lump.length);
	}
	return static_cast<qsizetype>((end + 3u) & ~3u);
}

bool lumpLengthDivisible(const BspLump& lump, quint32 recordSize)
{
	return recordSize == 0 || lump.length == 0 || lump.length % recordSize == 0;
}

void validateLumpBounds(const QString& path, const QByteArray& bytes, const BspHeaderInfo& info, CompilerArtifactValidationReport* report)
{
	for (qsizetype i = 0; i < info.lumps.size(); ++i) {
		const BspLump& lump = info.lumps.at(i);
		if (lump.length == 0) {
			continue;
		}
		const quint64 end = static_cast<quint64>(lump.offset) + lump.length;
		if (lump.offset < static_cast<quint32>(info.headerBytes) || end > static_cast<quint64>(bytes.size()) || end < lump.offset) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSP lump %1 points outside %2; the output is truncated or corrupt (#278/#344).").arg(i).arg(nativePath(path)));
		}
	}
}

void validateRecordSize(const QString& path, const BspHeaderInfo& info, qsizetype lumpIndex, quint32 recordSize, const QString& label, CompilerArtifactValidationReport* report)
{
	if (lumpIndex >= info.lumps.size()) {
		return;
	}
	if (!lumpLengthDivisible(info.lumps.at(lumpIndex), recordSize)) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSP %1 lump has a non-record-aligned size; this can indicate crash-prone output (#344).").arg(label));
	}
}

void validateFaceReferences(const QString& path, const QByteArray& bytes, const BspHeaderInfo& info, qsizetype faceLumpIndex, qsizetype texinfoLumpIndex, qsizetype surfedgeLumpIndex, quint32 faceSize, quint32 texinfoSize, bool bsp2Face, CompilerArtifactValidationReport* report)
{
	if (faceLumpIndex >= info.lumps.size() || texinfoLumpIndex >= info.lumps.size() || surfedgeLumpIndex >= info.lumps.size()) {
		return;
	}
	const BspLump faceLump = info.lumps.at(faceLumpIndex);
	if (faceLump.length == 0 || !lumpLengthDivisible(faceLump, faceSize)) {
		return;
	}
	const quint32 texinfoCount = info.lumps.at(texinfoLumpIndex).length / texinfoSize;
	const quint32 surfedgeCount = info.lumps.at(surfedgeLumpIndex).length / 4;
	const quint32 faceCount = faceLump.length / faceSize;
	for (quint32 i = 0; i < faceCount; ++i) {
		const qsizetype offset = static_cast<qsizetype>(faceLump.offset) + static_cast<qsizetype>(i * faceSize);
		const qint32 firstedge = bsp2Face ? readI32(bytes, offset + 12) : readI32(bytes, offset + 4);
		const qint32 numedges = bsp2Face ? readI32(bytes, offset + 16) : readI16(bytes, offset + 8);
		const qint32 texinfo = bsp2Face ? readI32(bytes, offset + 20) : readI16(bytes, offset + 10);
		if (numedges < 0 || firstedge < 0 || static_cast<quint64>(firstedge) + static_cast<quint64>(std::max(0, numedges)) > surfedgeCount) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSP face %1 references surfedges outside the surfedge lump; this is a crash-risk sanity failure (#344).").arg(i));
			return;
		}
		if (texinfo < 0 || static_cast<quint32>(texinfo) >= texinfoCount) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSP face %1 references missing texture info; surface extents may be unsafe (#344).").arg(i));
			return;
		}
	}
}

QStringList parseBspxLumps(const QByteArray& bytes, const BspHeaderInfo& info, bool expectedBspx, const QString& path, CompilerArtifactValidationReport* report)
{
	QStringList names;
	const qsizetype offset = alignedBspxOffset(info);
	if (offset + 8 > bytes.size()) {
		return names;
	}
	if (bytes.mid(offset, 4) != "BSPX") {
		if (expectedBspx) {
			addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSPX metadata was requested, but the aligned extension header is absent or invalid (#309/#399/#415/#249)."));
		}
		return names;
	}
	const quint32 count = readU32(bytes, offset + 4);
	if (count > 4096 || offset + 8 + static_cast<qsizetype>(count) * 32 > bytes.size()) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSPX lump table is outside the file; lightmap metadata cannot be trusted (#309/#399/#415)."));
		return names;
	}
	for (quint32 i = 0; i < count; ++i) {
		const qsizetype entryOffset = offset + 8 + static_cast<qsizetype>(i) * 32;
		const QString name = readAsciiName(bytes, entryOffset, 24);
		const quint32 lumpOffset = readU32(bytes, entryOffset + 24);
		const quint32 lumpLength = readU32(bytes, entryOffset + 28);
		if (static_cast<quint64>(lumpOffset) + lumpLength > static_cast<quint64>(bytes.size())) {
			addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSPX lump %1 points outside the file; metadata validation is incomplete (#309/#399/#415).").arg(name.isEmpty() ? QString::number(i) : name));
			continue;
		}
		if (!name.isEmpty()) {
			names.push_back(name);
		}
	}
	return names;
}

QStringList expectedBspxLumps(const CompilerCommandManifest& manifest)
{
	QStringList expected;
	if (manifest.profileId.compare(QStringLiteral("slopmap2-light"), Qt::CaseInsensitive) != 0) {
		return expected;
	}
	const QStringList arguments = manifest.arguments;
	if (containsArgument(arguments, {QStringLiteral("-relight"), QStringLiteral("-relight_out"), QStringLiteral("-relightout")})) {
		return expected;
	}
	if (containsArgument(arguments, {QStringLiteral("-bspxlit"), QStringLiteral("-bspxonly"), QStringLiteral("-bspx"), QStringLiteral("-novanilla")})) {
		expected << QStringLiteral("RGBLIGHTING");
	}
	if (containsArgument(arguments, {QStringLiteral("-bspxlux"), QStringLiteral("-bspxonly"), QStringLiteral("-bspx")})) {
		expected << QStringLiteral("LIGHTINGDIR");
	}
	if (containsArgument(arguments, {QStringLiteral("-bspxhdr")})) {
		expected << QStringLiteral("LIGHTING_E5BGR9");
	}
	if (containsArgument(arguments, {QStringLiteral("-wrnormals")})) {
		expected << QStringLiteral("FACENORMALS");
	}
	if (containsArgument(arguments, {QStringLiteral("-world_units_per_luxel")})) {
		expected << QStringLiteral("DECOUPLED_LM");
	}
	if (containsArgument(arguments, {QStringLiteral("-lmshift"), QStringLiteral("-lightmap_scale")})) {
		expected << QStringLiteral("LMSHIFT");
	}
	if (containsArgument(arguments, {QStringLiteral("-lightgrid")})) {
		expected << QStringLiteral("LIGHTGRID_OCTREE");
	}
	expected.removeDuplicates();
	return expected;
}

bool outputLooksLikeRequestedFamily(const CompilerCommandManifest& manifest, BspFamily family)
{
	const bool idTech3Profile = manifest.engineFamily.compare(QStringLiteral("idTech3"), Qt::CaseInsensitive) == 0
		|| manifest.profileId.startsWith(QStringLiteral("slopmap3-"), Qt::CaseInsensitive);
	if (idTech3Profile) {
		return family == BspFamily::Quake3Ibsp || family == BspFamily::QuakeLiveIbsp ||
			family == BspFamily::RavenRbsp || family == BspFamily::QfusionFbsp;
	}
	const bool slopmap2Profile = manifest.toolId.startsWith(QStringLiteral("slopmap2-"), Qt::CaseInsensitive);
	if (!slopmap2Profile) {
		return true;
	}
	// SlopMap2 src/vis/vis.cc and src/light/light.cc load and preserve the input BSP's
	// dialect; unlike qbsp they do not accept a -q2bsp target switch.
	if ((manifest.toolId.compare(QStringLiteral("slopmap2-vis"), Qt::CaseInsensitive) == 0 ||
		 manifest.toolId.compare(QStringLiteral("slopmap2-light"), Qt::CaseInsensitive) == 0) &&
		(family == BspFamily::Quake2Ibsp || family == BspFamily::QbismIbsp)) {
		return true;
	}
	// qbsp's target flags are "-q2bsp", "-qbism", "-hlbsp", "-bsp2" and "-hexen2"
	// (external/compilers/slopmap2/src/qbsp/qbsp.cc, game_target_group).
	if (containsArgument(manifest.arguments, {QStringLiteral("-q2bsp"), QStringLiteral("-qbism")})) {
		return family == BspFamily::Quake2Ibsp || family == BspFamily::QbismIbsp;
	}
	if (containsArgument(manifest.arguments, {QStringLiteral("-hlbsp")})) {
		return family == BspFamily::HalfLifeBsp30;
	}
	return family == BspFamily::QuakeBsp29 || family == BspFamily::HalfLifeBsp30 || family == BspFamily::QuakeBsp2 || family == BspFamily::QuakeBsp2Rmq;
}

void validateHeaderFamily(const QString& path, const CompilerCommandManifest& manifest, const BspHeaderInfo& info, CompilerArtifactValidationReport* report)
{
	if (info.family == BspFamily::Unknown) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 does not begin with a recognized Quake-family BSP header; expected output may be corrupt (#278).").arg(nativePath(path)));
		return;
	}
	if (!outputLooksLikeRequestedFamily(manifest, info.family)) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 header looks like %2, which does not match the selected compiler profile; check conversion and destination expectations (#213/#278).").arg(nativePath(path), info.displayName));
	}
}

void validateHexen2Heuristic(const QString& path, const CompilerCommandManifest& manifest, const BspHeaderInfo& info, CompilerArtifactValidationReport* report)
{
	if (!info.usesQ1Layout || kQ1ModelLump >= info.lumps.size()) {
		return;
	}
	if (containsArgument(manifest.arguments, {QStringLiteral("-hexen2")})) {
		return;
	}
	const quint32 modelLength = info.lumps.at(kQ1ModelLump).length;
	if (modelLength == 0) {
		return;
	}
	const bool q1Aligned = modelLength % 64 == 0;
	const bool h2Aligned = modelLength % 80 == 0;
	if (!q1Aligned && h2Aligned) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: model data is aligned like Hexen II, not Quake, although the profile did not request Hexen II; inspect for the corrupt-BSP misidentification risk tracked as ericw-tools #278."));
	} else if (q1Aligned && h2Aligned) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: model data is ambiguous between Quake and Hexen II layouts; SlopStudio only performs a lightweight #278 header check, so use a BSP inspector before release if an engine reports Hexen II."));
	}
}

QStringList likelyAlternateOutputs(const QString& expectedPath)
{
	QStringList candidates;
	const QFileInfo expectedInfo(expectedPath);
	const QDir dir(expectedInfo.absolutePath());
	const QString base = expectedInfo.completeBaseName();
	const QString suffix = expectedInfo.suffix().isEmpty() ? QStringLiteral("bsp") : expectedInfo.suffix();
	for (const QString& stem : {QStringLiteral("%1-valve").arg(base), QStringLiteral("%1_valve").arg(base), QStringLiteral("%1-bsp2").arg(base)}) {
		const QString candidate = dir.filePath(QStringLiteral("%1.%2").arg(stem, suffix));
		if (QFileInfo(candidate).isFile()) {
			candidates.push_back(QDir::cleanPath(candidate));
		}
	}
	return candidates;
}

void validateBspArtifact(const QString& path, const CompilerCommandManifest& manifest, const QByteArray& bytes, CompilerArtifactValidationReport* report)
{
	const BspHeaderInfo info = inspectBspHeader(bytes);
	validateHeaderFamily(path, manifest, info, report);
	if (info.family == BspFamily::Unknown) {
		return;
	}
	validateLumpBounds(path, bytes, info, report);
	if (info.usesQ1Layout) {
		const bool bsp29 = info.family == BspFamily::QuakeBsp29 || info.family == BspFamily::HalfLifeBsp30;
		validateRecordSize(path, info, 1, 20, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "planes"), report);
		validateRecordSize(path, info, 3, 12, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "vertices"), report);
		validateRecordSize(path, info, 5, info.family == BspFamily::QuakeBsp2Rmq ? 32 : 24, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "nodes"), report);
		validateRecordSize(path, info, kQ1TexinfoLump, 40, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "texture info"), report);
		validateRecordSize(path, info, kQ1FaceLump, bsp29 ? 20 : 32, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "faces"), report);
		validateRecordSize(path, info, 9, bsp29 ? 8 : 12, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "clipnodes"), report);
		validateRecordSize(path, info, kQ1SurfedgesLump, 4, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "surfedges"), report);
		validateFaceReferences(path, bytes, info, kQ1FaceLump, kQ1TexinfoLump, kQ1SurfedgesLump, bsp29 ? 20 : 32, 40, !bsp29, report);
		validateHexen2Heuristic(path, manifest, info, report);
	}
	if (info.usesQ2Layout) {
		validateRecordSize(path, info, kQ2TexinfoLump, 76, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "texture info"), report);
		validateRecordSize(path, info, kQ2FaceLump, 20, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "faces"), report);
		validateRecordSize(path, info, kQ2SurfedgesLump, 4, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "surfedges"), report);
		validateFaceReferences(path, bytes, info, kQ2FaceLump, kQ2TexinfoLump, kQ2SurfedgesLump, 20, 76, false, report);
	}

	const QStringList expectedLumps = expectedBspxLumps(manifest);
	const QStringList actualLumps = parseBspxLumps(bytes, info, !expectedLumps.isEmpty(), path, report);
	for (const QString& expected : expectedLumps) {
		if (!actualLumps.contains(expected, Qt::CaseInsensitive)) {
			addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: expected BSPX lump %1 was not found; this preserves the validation gap around lightmap metadata compatibility (#309/#399/#415/#249).").arg(expected));
		}
	}
}

bool isKnownRelightV1LumpName(const QString& name)
{
	static const QSet<QString> kKnown = {
		QStringLiteral("LIGHTING"), QStringLiteral("RGBLIGHTING"), QStringLiteral("LIGHTING_E5BGR9"),
		QStringLiteral("LIGHTINGDIR"), QStringLiteral("LMOFFSET"), QStringLiteral("LMSHIFT"),
		QStringLiteral("LMSTYLE"), QStringLiteral("LMSTYLE16"), QStringLiteral("DECOUPLED_LM"),
		QStringLiteral("FACENORMALS"), QStringLiteral("LIGHTGRID_OCTREE"), QStringLiteral("LIGHTGRIDS"),
		QStringLiteral("LIGHTGRID_OCTREE_HDR"), QStringLiteral("LIGHTGRIDS_HDR"),
		QStringLiteral("INDIRECT_RGBLIGHTING"), QStringLiteral("INDIRECT_HDRLIGHTING"),
		QStringLiteral("Q3_LIGHTMAP_INFO"), QStringLiteral("Q3_LIGHTMAPS"), QStringLiteral("Q3_DELUXEMAPS"),
		QStringLiteral("Q3_LIGHTMAPS_HDR"), QStringLiteral("Q3_INDIRECT_LIGHTMAPS"), QStringLiteral("Q3_INDIRECT_HDR"),
		QStringLiteral("Q3_SURFACE_LIGHT"), QStringLiteral("Q3_VERTEX_LIGHT"), QStringLiteral("Q3_VERTEX_NORMALS"),
		QStringLiteral("Q3_LIGHTGRID_INFO"), QStringLiteral("Q3_LIGHTGRID"), QStringLiteral("RBSP_LIGHTARRAY"),
		QStringLiteral("Q3_LIGHTGRID_HDR"), QStringLiteral("ENTITY_LIGHTS"), QStringLiteral("LIGHTING_ENTITIES"),
		QStringLiteral("LIGHTSTYLES"), QStringLiteral("COLOR_PIPELINE"), QStringLiteral("ATMOSPHERE"),
		QStringLiteral("SURFACE_MATERIALS"), QStringLiteral("REFLECTION_PROBES"), QStringLiteral("METADATA"),
		QStringLiteral("LIGHTING_SETTINGS"),
	};
	return kKnown.contains(name);
}

quint32 computeRelightHeaderCrc32(const QByteArray& bytes, quint32 headerSize)
{
	constexpr qsizetype kHeaderCrcOffset = 92;
	quint32 crc = crc32View(QByteArrayView(bytes.constData(), kHeaderCrcOffset), 0u);
	static constexpr char kZero4[4] = {0, 0, 0, 0};
	crc = crc32View(QByteArrayView(kZero4, 4), crc);
	crc = crc32View(QByteArrayView(bytes.constData() + kHeaderCrcOffset + 4, static_cast<qsizetype>(headerSize) - (kHeaderCrcOffset + 4)), crc);
	return crc;
}

void validateRelightArtifact(const QString& path, const CompilerCommandManifest& manifest, const QByteArray& bytes, CompilerArtifactValidationReport* report)
{
	constexpr quint32 kRelightMinHeaderBytes = 192u;
	constexpr quint32 kRelightMinEntryBytes = 72u;
	constexpr quint16 kRelightSupportedMajor = 1u;
	constexpr quint16 kRelightSupportedMinor = 0u;
	constexpr quint16 kRelightSupportedLumpVersion = 1u;
	constexpr quint64 kRelightReqZlib = 1ULL << 0;
	constexpr quint64 kRelightSupportedReqFeatures = kRelightReqZlib;
	constexpr quint32 kRelightCompressionMask = 0x000000ffu;
	constexpr quint32 kRelightCompressionZlib = 1u;
	constexpr quint32 kRelightLumpCriticalMask = 0x0000ff00u;
	constexpr quint32 kRelightLumpRequiredBit = 1u << 8;
	constexpr quint64 kRelightMaxUncompressed = 512ULL * 1024ULL * 1024ULL;

	if (bytes.size() < static_cast<qsizetype>(kRelightMinHeaderBytes) || !bytes.startsWith("RLIT")) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 does not begin with a valid RLIT v1 external relight header.").arg(nativePath(path)));
		return;
	}
	const quint16 versionMajor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 4));
	const quint16 versionMinor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 6));
	const quint16 minReaderMajor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 8));
	const quint16 minReaderMinor = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + 10));
	const quint32 headerSize = readU32(bytes, 12);
	const quint32 lumpEntrySize = readU32(bytes, 16);
	const quint32 numLumps = readU32(bytes, 20);
	const quint64 tableOffset = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 24));
	const quint64 totalFileSize = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 32));
	const quint64 flags = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 40));
	const quint64 requiredFeatures = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 48));
	const quint32 bspFamily = readU32(bytes, 64);
	const quint64 bspFileSize = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + 72));
	const quint32 modelCount = readU32(bytes, 88);
	const quint32 headerCrc32 = readU32(bytes, 92);
	const QByteArray expectedSha256 = bytes.mid(96, 32);

	if (versionMajor != kRelightSupportedMajor) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 uses an unsupported RLIT major version (%2.%3).").arg(nativePath(path)).arg(versionMajor).arg(versionMinor));
		return;
	}
	if (minReaderMajor > kRelightSupportedMajor ||
		(minReaderMajor == kRelightSupportedMajor && minReaderMinor > kRelightSupportedMinor)) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 requires RLIT reader v%2.%3 (validator supports v%4.%5).").arg(nativePath(path)).arg(minReaderMajor).arg(minReaderMinor).arg(kRelightSupportedMajor).arg(kRelightSupportedMinor));
		return;
	}
	if (headerSize < kRelightMinHeaderBytes || (headerSize & 7u) != 0u ||
		static_cast<quint64>(headerSize) > static_cast<quint64>(bytes.size())) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 uses an invalid RLIT header size (%2).").arg(nativePath(path)).arg(headerSize));
		return;
	}
	if (computeRelightHeaderCrc32(bytes, headerSize) != headerCrc32) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 failed RLIT header CRC-32 verification.").arg(nativePath(path)));
		return;
	}
	if (totalFileSize != static_cast<quint64>(bytes.size())) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 size (%2 bytes) does not match RLIT header total_file_size (%3 bytes).").arg(nativePath(path)).arg(bytes.size()).arg(totalFileSize));
		return;
	}
	if ((requiredFeatures & ~kRelightSupportedReqFeatures) != 0ULL) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 requires unsupported RLIT feature bits (0x%2).").arg(nativePath(path), QString::number(requiredFeatures & ~kRelightSupportedReqFeatures, 16)));
		return;
	}
	if (lumpEntrySize < kRelightMinEntryBytes || (lumpEntrySize & 7u) != 0u) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 uses an invalid RLIT lump entry size (%2).").arg(nativePath(path)).arg(lumpEntrySize));
		return;
	}
	if (bspFamily == 0u) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares an unknown target BSP family (%2).").arg(nativePath(path)).arg(bspFamily));
		return;
	}
	const bool isKnownBspFamily = bspFamily >= 1u && bspFamily <= 14u;
	if (!isKnownBspFamily) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 targets newer RLIT BSP family %2; validating container integrity only.").arg(nativePath(path)).arg(bspFamily));
	}

	const quint64 tableBytes = static_cast<quint64>(numLumps) * static_cast<quint64>(lumpEntrySize);
	if (numLumps > 4096u || tableOffset < headerSize || (tableOffset & 7u) != 0u ||
		tableOffset > static_cast<quint64>(bytes.size()) ||
		tableBytes > static_cast<quint64>(bytes.size()) - tableOffset) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 has a truncated or out-of-bounds RLIT lump directory.").arg(nativePath(path)));
		return;
	}

	struct RelightLumpEntryInfo {
		quint64 offset = 0;
		quint64 storedLength = 0;
		quint64 uncompressedLength = 0;
		quint32 flags = 0;
		quint32 payloadCrc32 = 0;
		quint16 lumpVersion = 1;
		quint16 minLumpVersion = 1;
		bool decoded = true;
	};
	QVector<QPair<quint64, quint64>> spans;
	spans.reserve(static_cast<qsizetype>(numLumps));
	QStringList lumpNames;
	QHash<QString, RelightLumpEntryInfo> lumpEntries;
	QHash<QString, QByteArray> decodedLumps;
	const quint64 tableEnd = tableOffset + tableBytes;
	bool anyCompressed = false;
	for (quint32 i = 0; i < numLumps; ++i) {
		const qsizetype entryOffset = static_cast<qsizetype>(tableOffset + static_cast<quint64>(i) * static_cast<quint64>(lumpEntrySize));
		const QString name = readAsciiName(bytes, entryOffset, 32);
		const quint64 lumpOffset = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 32));
		const quint64 storedLength = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 40));
		const quint64 uncompressedLength = qFromLittleEndian<quint64>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 48));
		const quint32 lumpFlags = readU32(bytes, entryOffset + 56);
		const quint32 payloadCrc32 = readU32(bytes, entryOffset + 60);
		const quint16 lumpVersion = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 64));
		const quint16 minLumpVersion = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(bytes.constData() + entryOffset + 66));

		if (name.isEmpty()) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 has an empty name.").arg(i).arg(nativePath(path)));
			return;
		}
		if ((lumpOffset & 7u) != 0u || lumpOffset < tableEnd || lumpOffset > static_cast<quint64>(bytes.size()) ||
			storedLength > static_cast<quint64>(bytes.size()) - lumpOffset) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 points outside the file.").arg(name, nativePath(path)));
			return;
		}
		if (minLumpVersion == 0u || minLumpVersion > lumpVersion) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 has an invalid version range.").arg(name, nativePath(path)));
			return;
		}
		const quint32 criticalFlags = lumpFlags & kRelightLumpCriticalMask;
		if ((criticalFlags & ~kRelightLumpRequiredBit) != 0u) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 sets unsupported critical flag bits.").arg(name, nativePath(path)));
			return;
		}
		const bool isRequired = (lumpFlags & kRelightLumpRequiredBit) != 0u;
		const bool isKnown = isKnownRelightV1LumpName(name);
		if (isRequired && !isKnown) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 is marked required but is not supported by this validator.").arg(name, nativePath(path)));
			return;
		}
		if ((isRequired || isKnown) && minLumpVersion > kRelightSupportedLumpVersion) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 requires lump format v%3.").arg(name, nativePath(path)).arg(minLumpVersion));
			return;
		}
		if (lumpNames.contains(name, Qt::CaseSensitive)) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: duplicate RLIT lump %1 in %2.").arg(name, nativePath(path)));
			return;
		}
		lumpNames.push_back(name);
		if (storedLength > 0) {
			spans.push_back({lumpOffset, lumpOffset + storedLength});
		}

		const quint32 compression = lumpFlags & kRelightCompressionMask;
		if (compression != 0u) {
			anyCompressed = true;
		}
		if (compression != 0u && compression != kRelightCompressionZlib) {
			if (isRequired || isKnown) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 uses an unsupported compression codec (%3).").arg(name, nativePath(path)).arg(compression));
				return;
			}
			lumpEntries.insert(name, {lumpOffset, storedLength, uncompressedLength, lumpFlags, payloadCrc32, lumpVersion, minLumpVersion, false});
			continue;
		}
		if (!isKnown && minLumpVersion > kRelightSupportedLumpVersion) {
			lumpEntries.insert(name, {lumpOffset, storedLength, uncompressedLength, lumpFlags, payloadCrc32, lumpVersion, minLumpVersion, false});
			continue;
		}
		if (uncompressedLength > kRelightMaxUncompressed ||
			(compression == 0u && storedLength != uncompressedLength) ||
			(compression == kRelightCompressionZlib && (storedLength == 0u || uncompressedLength == 0u))) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 has invalid stored/uncompressed sizes.").arg(name, nativePath(path)));
			return;
		}

		const QByteArray raw = bytes.mid(static_cast<qsizetype>(lumpOffset), static_cast<qsizetype>(storedLength));
		QByteArray payloadBytes;
		if (compression == kRelightCompressionZlib) {
			const InflateResult inflated = inflateZlib(raw, static_cast<qint64>(uncompressedLength));
			if (!inflated.ok || static_cast<quint64>(inflated.data.size()) != uncompressedLength) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 failed zlib decompression.").arg(name, nativePath(path)));
				return;
			}
			payloadBytes = inflated.data;
		} else {
			payloadBytes = raw;
		}
		if (crc32Bytes(payloadBytes) != payloadCrc32) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: RLIT lump %1 in %2 failed payload CRC-32 verification.").arg(name, nativePath(path)));
			return;
		}

		lumpEntries.insert(name, {lumpOffset, storedLength, uncompressedLength, lumpFlags, payloadCrc32, lumpVersion, minLumpVersion, true});
		decodedLumps.insert(name, std::move(payloadBytes));
	}
	std::sort(spans.begin(), spans.end());
	for (qsizetype i = 1; i < spans.size(); ++i) {
		if (spans.at(i).first < spans.at(i - 1).second) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 contains overlapping RLIT lump payloads.").arg(nativePath(path)));
			return;
		}
	}

	auto readValidatedLump = [&](const QString& lumpName, QByteArray* outPayload) -> bool {
		const auto it = decodedLumps.constFind(lumpName);
		if (it == decodedLumps.constEnd()) { return false; }
		*outPayload = it.value();
		return true;
	};

	const bool isQ3Family = bspFamily >= 10u && bspFamily <= 14u;
	const bool hasLightmapsFlag = (flags & (1ULL << 0)) != 0ULL;
	const bool hasEntityLightingFlag = (flags & (1ULL << 8)) != 0ULL;
	const bool hasLightstylesFlag = (flags & (1ULL << 9)) != 0ULL;
	const bool hasHdrLightgridFlag = (flags & (1ULL << 10)) != 0ULL;
	const bool hasColorPipelineFlag = (flags & (1ULL << 12)) != 0ULL;
	const bool hasAtmosphereFlag = (flags & (1ULL << 13)) != 0ULL;
	const bool hasSurfaceMaterialsFlag = (flags & (1ULL << 14)) != 0ULL;
	const bool hasIndirectLightmapsFlag = (flags & (1ULL << 15)) != 0ULL;
	const bool hasReflectionProbesFlag = (flags & (1ULL << 16)) != 0ULL;
	const bool hasMetadataFlag = (flags & (1ULL << 17)) != 0ULL;
	const bool hasCompressedLumpsFlag = (flags & (1ULL << 18)) != 0ULL;
	const bool entityOnlyRun = containsArgument(manifest.arguments, {QStringLiteral("-onlyents")});
	const bool requireSurfaceLighting = isKnownBspFamily && (hasLightmapsFlag || (!hasEntityLightingFlag && !entityOnlyRun));

	if (hasCompressedLumpsFlag != anyCompressed) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 header compressed-lumps flag does not match lump directory compression state.").arg(nativePath(path)));
	}

	if (requireSurfaceLighting) {
		if (!isQ3Family) {
			for (const QString& req : {QStringLiteral("LMOFFSET"), QStringLiteral("RGBLIGHTING")}) {
				if (!decodedLumps.contains(req)) {
					addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: SlopMap2 .relight output %1 is missing required lump %2.").arg(nativePath(path), req));
				}
			}
		} else {
			for (const QString& req : {QStringLiteral("Q3_LIGHTMAP_INFO"), QStringLiteral("Q3_LIGHTMAPS"), QStringLiteral("Q3_SURFACE_LIGHT"), QStringLiteral("Q3_VERTEX_LIGHT")}) {
				if (!decodedLumps.contains(req)) {
					addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: SlopMap3 .relight output %1 is missing required lump %2.").arg(nativePath(path), req));
				}
			}
			if (containsArgument(manifest.arguments, {QStringLiteral("-hdr")}) && !decodedLumps.contains(QStringLiteral("Q3_LIGHTMAPS_HDR"))) {
				addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: -hdr was requested for %1, but Q3_LIGHTMAPS_HDR is absent.").arg(nativePath(path)));
			}
			if (containsArgument(manifest.arguments, {QStringLiteral("-hdr")}) &&
				decodedLumps.contains(QStringLiteral("Q3_LIGHTGRID_INFO")) &&
				!decodedLumps.contains(QStringLiteral("Q3_LIGHTGRID_HDR"))) {
				addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: -hdr was requested with lightgrid for %1, but Q3_LIGHTGRID_HDR is absent.").arg(nativePath(path)));
			}
			if (containsArgument(manifest.arguments, {QStringLiteral("-deluxe"), QStringLiteral("-deluxemap")}) && !decodedLumps.contains(QStringLiteral("Q3_DELUXEMAPS"))) {
				addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: deluxemaps were requested for %1, but Q3_DELUXEMAPS is absent.").arg(nativePath(path)));
			}
		}
	}

	if (isKnownBspFamily && hasHdrLightgridFlag) {
		const bool hasHdrGridLump = isQ3Family
			? decodedLumps.contains(QStringLiteral("Q3_LIGHTGRID_HDR"))
			: (decodedLumps.contains(QStringLiteral("LIGHTGRID_OCTREE_HDR")) || decodedLumps.contains(QStringLiteral("LIGHTGRIDS_HDR")));
		if (!hasHdrGridLump) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares hdr-lightgrid in its RLIT header, but the corresponding HDR lightgrid lump is missing.").arg(nativePath(path)));
		}
	}
	if (hasEntityLightingFlag) {
		for (const QString& req : {QStringLiteral("ENTITY_LIGHTS"), QStringLiteral("LIGHTING_ENTITIES")}) {
			if (!decodedLumps.contains(req)) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares entity-lighting overrides in its RLIT header, but %2 is missing.").arg(nativePath(path), req));
			}
		}
	}
	if (hasLightstylesFlag && !decodedLumps.contains(QStringLiteral("LIGHTSTYLES"))) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares lightstyles in its RLIT header, but LIGHTSTYLES is missing.").arg(nativePath(path)));
	}
	if (hasColorPipelineFlag && !decodedLumps.contains(QStringLiteral("COLOR_PIPELINE"))) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares color-pipeline in its RLIT header, but COLOR_PIPELINE is missing.").arg(nativePath(path)));
	}
	if (hasAtmosphereFlag && !decodedLumps.contains(QStringLiteral("ATMOSPHERE"))) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares atmosphere in its RLIT header, but ATMOSPHERE is missing.").arg(nativePath(path)));
	}
	if (hasSurfaceMaterialsFlag && !decodedLumps.contains(QStringLiteral("SURFACE_MATERIALS"))) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares surface-materials in its RLIT header, but SURFACE_MATERIALS is missing.").arg(nativePath(path)));
	}
	if (isKnownBspFamily && hasIndirectLightmapsFlag) {
		const bool hasIndirect = isQ3Family
			? (decodedLumps.contains(QStringLiteral("Q3_INDIRECT_LIGHTMAPS")) || decodedLumps.contains(QStringLiteral("Q3_INDIRECT_HDR")))
			: (decodedLumps.contains(QStringLiteral("INDIRECT_RGBLIGHTING")) || decodedLumps.contains(QStringLiteral("INDIRECT_HDRLIGHTING")));
		if (!hasIndirect) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares indirect-lightmaps in its RLIT header, but no indirect lightmap lump is present.").arg(nativePath(path)));
		}
	}
	if (hasReflectionProbesFlag && !decodedLumps.contains(QStringLiteral("REFLECTION_PROBES"))) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares reflection-probes in its RLIT header, but REFLECTION_PROBES is missing.").arg(nativePath(path)));
	}
	if (hasMetadataFlag && !decodedLumps.contains(QStringLiteral("METADATA"))) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 declares metadata in its RLIT header, but METADATA is missing.").arg(nativePath(path)));
	}
	if ((containsArgument(manifest.arguments, {QStringLiteral("-relight_entities"), QStringLiteral("-relightentities"), QStringLiteral("-override_entlights")}) || entityOnlyRun) &&
		(!decodedLumps.contains(QStringLiteral("ENTITY_LIGHTS")) || !decodedLumps.contains(QStringLiteral("LIGHTING_ENTITIES")))) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: runtime entity lighting overrides were requested for %1, but ENTITY_LIGHTS or LIGHTING_ENTITIES is absent.").arg(nativePath(path)));
	}
	if (containsArgument(manifest.arguments, {QStringLiteral("-relight_indirect"), QStringLiteral("-relightindirect")}) && !hasIndirectLightmapsFlag) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: -relight_indirect was requested for %1, but indirect lightmap lumps are absent.").arg(nativePath(path)));
	}

	// Verify indirect lightmap sizes align 1:1 with primary lightmaps when both are present.
	if (lumpEntries.contains(QStringLiteral("INDIRECT_RGBLIGHTING")) && lumpEntries.contains(QStringLiteral("RGBLIGHTING")) &&
		lumpEntries.value(QStringLiteral("INDIRECT_RGBLIGHTING")).uncompressedLength != lumpEntries.value(QStringLiteral("RGBLIGHTING")).uncompressedLength) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: INDIRECT_RGBLIGHTING size does not match RGBLIGHTING in %1.").arg(nativePath(path)));
	}
	if (lumpEntries.contains(QStringLiteral("INDIRECT_HDRLIGHTING")) && lumpEntries.contains(QStringLiteral("LIGHTING_E5BGR9")) &&
		lumpEntries.value(QStringLiteral("INDIRECT_HDRLIGHTING")).uncompressedLength != lumpEntries.value(QStringLiteral("LIGHTING_E5BGR9")).uncompressedLength) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: INDIRECT_HDRLIGHTING size does not match LIGHTING_E5BGR9 in %1.").arg(nativePath(path)));
	}
	if (lumpEntries.contains(QStringLiteral("Q3_INDIRECT_LIGHTMAPS")) && lumpEntries.contains(QStringLiteral("Q3_LIGHTMAPS")) &&
		lumpEntries.value(QStringLiteral("Q3_INDIRECT_LIGHTMAPS")).uncompressedLength != lumpEntries.value(QStringLiteral("Q3_LIGHTMAPS")).uncompressedLength) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: Q3_INDIRECT_LIGHTMAPS size does not match Q3_LIGHTMAPS in %1.").arg(nativePath(path)));
	}
	if (lumpEntries.contains(QStringLiteral("Q3_INDIRECT_HDR")) && lumpEntries.contains(QStringLiteral("Q3_LIGHTMAPS_HDR")) &&
		lumpEntries.value(QStringLiteral("Q3_INDIRECT_HDR")).uncompressedLength != lumpEntries.value(QStringLiteral("Q3_LIGHTMAPS_HDR")).uncompressedLength) {
		addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: Q3_INDIRECT_HDR size does not match Q3_LIGHTMAPS_HDR in %1.").arg(nativePath(path)));
	}

	QByteArray payload;
	if (readValidatedLump(QStringLiteral("ENTITY_LIGHTS"), &payload)) {
		QJsonParseError jsonError{};
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &jsonError);
		if (jsonError.error != QJsonParseError::NoError || !doc.isObject()) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: ENTITY_LIGHTS lump in %1 is not valid JSON.").arg(nativePath(path)));
		} else {
			const QJsonObject root = doc.object();
			if (root.value(QStringLiteral("schema")).toString() != QStringLiteral("slopstudio.relight.entity-lights") ||
				root.value(QStringLiteral("schema_version")).toInt() != 1 ||
				!root.value(QStringLiteral("worldspawn")).isObject() ||
				!root.value(QStringLiteral("lights")).isArray() ||
				!root.value(QStringLiteral("models")).isArray()) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: ENTITY_LIGHTS lump in %1 has an invalid schema or missing required sections.").arg(nativePath(path)));
			} else {
				for (const QJsonValue& mv : root.value(QStringLiteral("models")).toArray()) {
					const int idx = mv.toObject().value(QStringLiteral("model_index")).toInt(-1);
					if (idx < 0 || (modelCount > 0 && static_cast<quint32>(idx) >= modelCount)) {
						addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: ENTITY_LIGHTS lump in %1 references an out-of-range inline model index (%2).").arg(nativePath(path)).arg(idx));
						break;
					}
				}
			}
		}
	}
	if (readValidatedLump(QStringLiteral("LIGHTING_ENTITIES"), &payload)) {
		int depth = 0;
		bool inQuotes = false;
		bool sawEntity = false;
		bool malformed = false;
		for (const char ch : payload) {
			if (ch == '"') {
				inQuotes = !inQuotes;
			} else if (!inQuotes) {
				if (ch == '{') {
					++depth;
					sawEntity = true;
				} else if (ch == '}') {
					if (depth == 0) {
						malformed = true;
						break;
					}
					--depth;
				}
			}
		}
		if (malformed || inQuotes || depth != 0 || !sawEntity || !payload.contains("worldspawn")) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: LIGHTING_ENTITIES lump in %1 is malformed or missing worldspawn.").arg(nativePath(path)));
		}
	}
	if (readValidatedLump(QStringLiteral("LIGHTSTYLES"), &payload)) {
		QJsonParseError jsonError{};
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &jsonError);
		if (jsonError.error != QJsonParseError::NoError || !doc.isObject()) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: LIGHTSTYLES lump in %1 is not valid JSON.").arg(nativePath(path)));
		} else {
			const QJsonObject root = doc.object();
			if (root.value(QStringLiteral("schema")).toString() != QStringLiteral("slopstudio.relight.lightstyles") ||
				root.value(QStringLiteral("schema_version")).toInt() != 1 ||
				!root.value(QStringLiteral("styles")).isArray()) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: LIGHTSTYLES lump in %1 has an invalid schema or styles array.").arg(nativePath(path)));
			}
		}
	}
	if (readValidatedLump(QStringLiteral("COLOR_PIPELINE"), &payload)) {
		QJsonParseError jsonError{};
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &jsonError);
		const QJsonObject root = doc.object();
		const QString cs = root.value(QStringLiteral("colorspace")).toString();
		if (jsonError.error != QJsonParseError::NoError || !doc.isObject() ||
			root.value(QStringLiteral("schema")).toString() != QStringLiteral("slopstudio.relight.color-pipeline") ||
			root.value(QStringLiteral("schema_version")).toInt() != 1 ||
			(cs != QStringLiteral("linear") && cs != QStringLiteral("srgb")) ||
			root.value(QStringLiteral("overbright_scale")).toDouble(0.0) <= 0.0) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: COLOR_PIPELINE lump in %1 is malformed or has an invalid colours/overbright contract.").arg(nativePath(path)));
		}
	}
	if (readValidatedLump(QStringLiteral("ATMOSPHERE"), &payload)) {
		QJsonParseError jsonError{};
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &jsonError);
		const QJsonObject root = doc.object();
		if (jsonError.error != QJsonParseError::NoError || !doc.isObject() ||
			root.value(QStringLiteral("schema")).toString() != QStringLiteral("slopstudio.relight.atmosphere") ||
			root.value(QStringLiteral("schema_version")).toInt() != 1) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: ATMOSPHERE lump in %1 is malformed or has an invalid schema.").arg(nativePath(path)));
		}
	}
	if (readValidatedLump(QStringLiteral("SURFACE_MATERIALS"), &payload)) {
		QJsonParseError jsonError{};
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &jsonError);
		const QJsonObject root = doc.object();
		if (jsonError.error != QJsonParseError::NoError || !doc.isObject() ||
			root.value(QStringLiteral("schema")).toString() != QStringLiteral("slopstudio.relight.surface-materials") ||
			root.value(QStringLiteral("schema_version")).toInt() != 1) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: SURFACE_MATERIALS lump in %1 is malformed or has an invalid schema.").arg(nativePath(path)));
		} else if (root.contains(QStringLiteral("movers"))) {
			if (!root.value(QStringLiteral("movers")).isArray()) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: SURFACE_MATERIALS movers field in %1 must be an array.").arg(nativePath(path)));
			} else {
				for (const QJsonValue& mv : root.value(QStringLiteral("movers")).toArray()) {
					const int idx = mv.toObject().value(QStringLiteral("model_index")).toInt(-1);
					if (idx < 1 || (modelCount > 0 && static_cast<quint32>(idx) >= modelCount)) {
						addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: SURFACE_MATERIALS lump in %1 references an out-of-range mover model index (%2).").arg(nativePath(path)).arg(idx));
						break;
					}
				}
			}
		}
	}
	if (readValidatedLump(QStringLiteral("REFLECTION_PROBES"), &payload)) {
		QJsonParseError jsonError{};
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &jsonError);
		const QJsonObject root = doc.object();
		if (jsonError.error != QJsonParseError::NoError || !doc.isObject() ||
			root.value(QStringLiteral("schema")).toString() != QStringLiteral("slopstudio.relight.reflection-probes") ||
			root.value(QStringLiteral("schema_version")).toInt() != 1 ||
			!root.value(QStringLiteral("probes")).isArray()) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: REFLECTION_PROBES lump in %1 is malformed or missing probes array.").arg(nativePath(path)));
		} else {
			for (const QJsonValue& pv : root.value(QStringLiteral("probes")).toArray()) {
				const QJsonArray org = pv.toObject().value(QStringLiteral("origin")).toArray();
				if (org.size() != 3 || !org.at(0).isDouble() || !org.at(1).isDouble() || !org.at(2).isDouble()) {
					addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: REFLECTION_PROBES entry in %1 is missing a 3-element numeric origin.").arg(nativePath(path)));
					break;
				}
			}
		}
	}
	if (readValidatedLump(QStringLiteral("METADATA"), &payload)) {
		QJsonParseError jsonError{};
		const QJsonDocument doc = QJsonDocument::fromJson(payload, &jsonError);
		const QJsonObject root = doc.object();
		if (jsonError.error != QJsonParseError::NoError || !doc.isObject() ||
			root.value(QStringLiteral("schema")).toString() != QStringLiteral("slopstudio.relight.metadata") ||
			root.value(QStringLiteral("schema_version")).toInt() != 1) {
			addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: METADATA lump in %1 is malformed or has an invalid schema.").arg(nativePath(path)));
		}
	}

	if (!lumpNames.contains(QStringLiteral("LIGHTING_SETTINGS"))) {
		addWarning(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 does not contain a LIGHTING_SETTINGS metadata lump.").arg(nativePath(path)));
	}

	// Cross-check the bound target BSP fingerprint when an input BSP is available.
	QString targetBspPath;
	for (const QString& candidate : manifest.inputPaths) {
		const QFileInfo candidateInfo(candidate);
		if (candidateInfo.isFile() && candidateInfo.suffix().compare(QStringLiteral("bsp"), Qt::CaseInsensitive) == 0) {
			targetBspPath = candidateInfo.absoluteFilePath();
			break;
		}
	}
	if (!targetBspPath.isEmpty()) {
		QFile bspFile(targetBspPath);
		if (bspFile.open(QIODevice::ReadOnly)) {
			const QByteArray bspBytes = bspFile.readAll();
			if (static_cast<quint64>(bspBytes.size()) != bspFileSize) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 binds a %2-byte BSP, but target %3 is %4 bytes.")
					.arg(nativePath(path)).arg(bspFileSize).arg(nativePath(targetBspPath)).arg(bspBytes.size()));
			} else if (QCryptographicHash::hash(bspBytes, QCryptographicHash::Sha256) != expectedSha256) {
				addError(report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: %1 target BSP SHA-256 does not match %2.").arg(nativePath(path), nativePath(targetBspPath)));
			}
		}
	}
}

} // namespace

bool CompilerArtifactValidationReport::hasWarnings() const
{
	return !warnings.isEmpty();
}

bool CompilerArtifactValidationReport::hasErrors() const
{
	return !errors.isEmpty();
}

CompilerArtifactValidationReport validateCompilerArtifacts(const CompilerCommandManifest& manifest,
	const std::function<bool()>& isCancelled)
{
	CompilerArtifactValidationReport report;
	for (const QString& outputPath : manifest.expectedOutputPaths) {
		if (isCancelled && isCancelled()) { report.cancelled = true; break; }
		const QString path = QDir::cleanPath(outputPath);
		const QFileInfo info(path);
		if (!info.exists()) {
			addError(&report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: expected compiler output is missing after a successful process exit: %1").arg(nativePath(path)));
			if (containsArgument(manifest.arguments, {QStringLiteral("-convert")}) && containsArgument(manifest.arguments, {QStringLiteral("valve")})) {
				const QStringList alternates = likelyAlternateOutputs(path);
				const QString suffix = alternates.isEmpty() ? QString() : QCoreApplication::translate("SlopStudioCompilerArtifactValidation", " Alternate output found: %1").arg(nativePath(alternates.first()));
				addWarning(&report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: conversion output naming did not match SlopStudio's expected destination; check ericw-tools #213.%1").arg(suffix));
			}
			continue;
		}
		if (!info.isFile()) {
			addError(&report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: expected compiler output is not a file: %1").arg(nativePath(path)));
			continue;
		}
		if (info.size() == 0) {
			addError(&report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: expected compiler output is empty after a successful process exit: %1").arg(nativePath(path)));
			continue;
		}

		if (info.suffix().compare(QStringLiteral("wad"), Qt::CaseInsensitive) == 0 &&
			(manifest.toolId == QStringLiteral("zdbsp") || manifest.toolId == QStringLiteral("zokumbsp"))) {
			QStringList maps;
			if (manifest.toolId == QStringLiteral("zdbsp")) {
				for (int i = 0; i < manifest.arguments.size(); ++i) {
					const auto& arg = manifest.arguments[i];
					// ZDBSP uses the last map selector, matching its getopt parser.
					if ((arg == "-m" || arg == "--map") && i + 1 < manifest.arguments.size()) { maps = {manifest.arguments[++i]}; }
					else if (arg.startsWith("--map=")) { maps = {arg.mid(6)}; }
					else if (arg.startsWith("-m") && arg.size() > 2) { maps = {arg.mid(2)}; }
				}
			} else {
				// ZokumBSP's positional selector is MAP01+MAP02 (or E1M1+E1M2).
				const QRegularExpression selector(QStringLiteral("^(?:MAP[0-9]{2}|E[0-9]M[0-9])(?:\\+(?:MAP[0-9]{2}|E[0-9]M[0-9]))*$"),
					QRegularExpression::CaseInsensitiveOption);
				for (const auto& arg : manifest.arguments) { if (selector.match(arg).hasMatch()) { maps += arg.split('+'); } }
			}
			const auto nodes = inspectLevelDoomWadNodes(path, maps, isCancelled);
			report.cancelled = nodes.cancelled;
			for (const auto& error : nodes.errors) { addError(&report, path, error); }
			for (const auto& warning : nodes.warnings) { addWarning(&report, path, warning); }
			if (report.cancelled) { break; }
			continue;
		}
		if (info.suffix().compare(QStringLiteral("relight"), Qt::CaseInsensitive) == 0) {
			QFile relightFile(path);
			if (!relightFile.open(QIODevice::ReadOnly)) {
				addWarning(&report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: unable to read .relight output for header checks: %1").arg(nativePath(path)));
				continue;
			}
			validateRelightArtifact(path, manifest, relightFile.readAll(), &report);
			continue;
		}
		if (info.suffix().compare(QStringLiteral("bsp"), Qt::CaseInsensitive) != 0) {
			continue;
		}

		QFile file(path);
		if (!file.open(QIODevice::ReadOnly)) {
			addWarning(&report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: unable to read BSP output for header checks: %1").arg(nativePath(path)));
			continue;
		}
		const QByteArray bytes = file.readAll();
		if (bytes.size() < kQ1HeaderBytes) {
			addError(&report, path, QCoreApplication::translate("SlopStudioCompilerArtifactValidation", "Post-run artifact validation: BSP output is too small to contain a complete header: %1 (#278/#344).").arg(nativePath(path)));
			continue;
		}
		validateBspArtifact(path, manifest, bytes, &report);
	}
	report.warnings.removeDuplicates();
	report.errors.removeDuplicates();
	return report;
}

} // namespace slopstudio
