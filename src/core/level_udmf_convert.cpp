// SPDX-License-Identifier: GPL-3.0-only
// Doom/Hexen binary map -> UDMF 1.1 TEXTMAP converter.
// Follows the Universal Doom Map Format 1.1 specification
// (https://github.com/ZDoom/gzdoom/blob/master/specs/udmf.txt); see docs/CREDITS.md.
#include "core/level_udmf_convert.h"

#include <QCoreApplication>
#include <QTextStream>

#include <cmath>

namespace slopstudio {
namespace {

QString quoteUdmfString(QString text)
{
	text.replace('\\', QStringLiteral("\\\\"));
	text.replace('"', QStringLiteral("\\\""));
	return QStringLiteral("\"%1\"").arg(text);
}

QString formatUdmfFloat(double value)
{
	if (!std::isfinite(value)) { return QStringLiteral("0.0"); }
	const double r = std::round(value);
	if (std::abs(value - r) < 1e-6) { return QStringLiteral("%1.0").arg(qint64(r)); }
	return QString::number(value, 'f', 3);
}

} // namespace

QByteArray convertDoomMapToUdmfText(const LevelMapDocument& document, const LevelUdmfConvertOptions& options, QString* error)
{
	if (error) { error->clear(); }
	if (document.doomVertices.isEmpty() && document.doomLinedefs.isEmpty() && document.doomSectors.isEmpty() && document.doomThings.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioUdmf", "No Doom or Hexen map geometry is present to convert to UDMF.");
		}
		return {};
	}

	const bool sourceHexen = document.doomFormat == LevelMapDoomFormat::Hexen;
	QString ns = options.targetNamespace.trimmed().toLower();
	if (ns.isEmpty()) { ns = sourceHexen ? QStringLiteral("hexen") : QStringLiteral("doom"); }
	if (ns != QStringLiteral("doom") && ns != QStringLiteral("hexen") && ns != QStringLiteral("zdoom")
		&& ns != QStringLiteral("heretic") && ns != QStringLiteral("strife")) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioUdmf", "Unsupported UDMF target namespace '%1'. Choose doom, hexen, heretic, strife, or zdoom.").arg(ns);
		}
		return {};
	}
	const bool hexenFields = (ns == QStringLiteral("hexen") || ns == QStringLiteral("zdoom"));

	QString text;
	QTextStream ts(&text);
	ts << "namespace = " << quoteUdmfString(ns) << ";\n";
	ts << "// Converted by SlopStudio\n\n";

	for (const LevelMapDoomThing& th : document.doomThings) {
		ts << "thing\n{\n";
		if (hexenFields && th.tid != 0) { ts << "\tid = " << th.tid << ";\n"; }
		ts << "\tx = " << formatUdmfFloat(th.x) << ";\n";
		ts << "\ty = " << formatUdmfFloat(th.y) << ";\n";
		if (hexenFields && std::abs(th.z) > 1e-6) { ts << "\theight = " << formatUdmfFloat(th.z) << ";\n"; }
		ts << "\tangle = " << th.angle << ";\n";
		ts << "\ttype = " << th.type << ";\n";
		if (th.flags & 0x0001) { ts << "\tskill1 = true;\n\tskill2 = true;\n"; }
		if (th.flags & 0x0002) { ts << "\tskill3 = true;\n"; }
		if (th.flags & 0x0004) { ts << "\tskill4 = true;\n\tskill5 = true;\n"; }
		if (th.flags & 0x0008) { ts << "\tambush = true;\n"; }
		if (sourceHexen) {
			if (th.flags & 0x0010) { ts << "\tdormant = true;\n"; }
			if (th.flags & 0x0020) { ts << "\tclass1 = true;\n"; }
			if (th.flags & 0x0040) { ts << "\tclass2 = true;\n"; }
			if (th.flags & 0x0080) { ts << "\tclass3 = true;\n"; }
			if (th.flags & 0x0100) { ts << "\tsingle = true;\n"; }
			if (th.flags & 0x0200) { ts << "\tcoop = true;\n"; }
			if (th.flags & 0x0400) { ts << "\tdm = true;\n"; }
		} else {
			if ((th.flags & 0x0010) == 0) { ts << "\tsingle = true;\n"; }
			if ((th.flags & 0x0040) == 0) { ts << "\tcoop = true;\n"; }
			if ((th.flags & 0x0020) == 0) { ts << "\tdm = true;\n"; }
		}
		if (hexenFields && th.special != 0) {
			ts << "\tspecial = " << th.special << ";\n";
			for (int i = 0; i < 5; ++i) {
				if (th.args[size_t(i)] != 0) { ts << "\targ" << i << " = " << th.args[size_t(i)] << ";\n"; }
			}
		}
		ts << "}\n";
	}

	for (const LevelMapDoomVertex& v : document.doomVertices) {
		ts << "vertex\n{\n";
		ts << "\tx = " << formatUdmfFloat(v.x) << ";\n";
		ts << "\ty = " << formatUdmfFloat(v.y) << ";\n";
		ts << "}\n";
	}

	for (const LevelMapDoomLinedef& l : document.doomLinedefs) {
		ts << "linedef\n{\n";
		if (!hexenFields && l.tag != 0) { ts << "\tid = " << l.tag << ";\n"; }
		ts << "\tv1 = " << l.startVertex << ";\n";
		ts << "\tv2 = " << l.endVertex << ";\n";
		ts << "\tsidefront = " << l.frontSidedef << ";\n";
		if (l.backSidedef >= 0) { ts << "\tsideback = " << l.backSidedef << ";\n"; }
		if (l.flags & 0x0001) { ts << "\tblocking = true;\n"; }
		if (l.flags & 0x0002) { ts << "\tblockmonsters = true;\n"; }
		if (l.flags & 0x0004) { ts << "\ttwosided = true;\n"; }
		if (l.flags & 0x0008) { ts << "\tdontpegtop = true;\n"; }
		if (l.flags & 0x0010) { ts << "\tdontpegbottom = true;\n"; }
		if (l.flags & 0x0020) { ts << "\tsecret = true;\n"; }
		if (l.flags & 0x0040) { ts << "\tblocksound = true;\n"; }
		if (l.flags & 0x0080) { ts << "\tdontdraw = true;\n"; }
		if (l.flags & 0x0100) { ts << "\tmapped = true;\n"; }
		if (sourceHexen && hexenFields) {
			if (l.flags & 0x0200) { ts << "\trepeatspecial = true;\n"; }
			const int spac = (l.flags >> 10) & 0x07;
			if (spac == 0) { ts << "\tplayercross = true;\n"; }
			else if (spac == 1) { ts << "\tplayeruse = true;\n"; }
			else if (spac == 2) { ts << "\tmonstercross = true;\n"; }
			else if (spac == 3) { ts << "\timpact = true;\n"; }
			else if (spac == 4) { ts << "\tplayerpush = true;\n"; }
			else if (spac == 5) { ts << "\tprojectilecross = true;\n"; }
			if (l.flags & 0x2000) { ts << "\tmonsteractivate = true;\n"; }
		}
		if (l.special != 0) { ts << "\tspecial = " << l.special << ";\n"; }
		if (hexenFields) {
			for (int i = 0; i < 5; ++i) {
				if (l.args[size_t(i)] != 0) { ts << "\targ" << i << " = " << l.args[size_t(i)] << ";\n"; }
			}
		} else if (l.tag != 0) {
			ts << "\targ0 = " << l.tag << ";\n";
		}
		ts << "}\n";
	}

	for (const LevelMapDoomSidedef& s : document.doomSidedefs) {
		ts << "sidedef\n{\n";
		ts << "\tsector = " << s.sector << ";\n";
		if (int(std::lround(s.offsetX)) != 0) { ts << "\toffsetx = " << int(std::lround(s.offsetX)) << ";\n"; }
		if (int(std::lround(s.offsetY)) != 0) { ts << "\toffsety = " << int(std::lround(s.offsetY)) << ";\n"; }
		if (!s.upperTexture.isEmpty() && s.upperTexture != QStringLiteral("-")) { ts << "\ttexturetop = " << quoteUdmfString(s.upperTexture) << ";\n"; }
		if (!s.lowerTexture.isEmpty() && s.lowerTexture != QStringLiteral("-")) { ts << "\ttexturebottom = " << quoteUdmfString(s.lowerTexture) << ";\n"; }
		if (!s.middleTexture.isEmpty() && s.middleTexture != QStringLiteral("-")) { ts << "\ttexturemiddle = " << quoteUdmfString(s.middleTexture) << ";\n"; }
		ts << "}\n";
	}

	for (const LevelMapDoomSector& sec : document.doomSectors) {
		ts << "sector\n{\n";
		ts << "\theightfloor = " << int(std::lround(sec.floorHeight)) << ";\n";
		ts << "\theightceiling = " << int(std::lround(sec.ceilingHeight)) << ";\n";
		ts << "\ttexturefloor = " << quoteUdmfString(sec.floorTexture.isEmpty() ? QStringLiteral("FLOOR4_8") : sec.floorTexture) << ";\n";
		ts << "\ttextureceiling = " << quoteUdmfString(sec.ceilingTexture.isEmpty() ? QStringLiteral("CEIL3_5") : sec.ceilingTexture) << ";\n";
		ts << "\tlightlevel = " << sec.lightLevel << ";\n";
		if (sec.special != 0) { ts << "\tspecial = " << sec.special << ";\n"; }
		if (sec.tag != 0) { ts << "\tid = " << sec.tag << ";\n"; }
		ts << "}\n";
	}

	return text.toUtf8();
}

} // namespace slopstudio
