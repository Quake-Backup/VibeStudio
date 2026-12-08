// SPDX-License-Identifier: GPL-3.0-only
// idTech4 compiled render-world (.proc: mapProcFile003 / mapProcFile004) parser
// and Wavefront OBJ geometry exporter.
// Format derived from Doom 3 GPLv3 idRenderWorldLocal::InitFromMap / ParseModel
// and PakFu src/formats/idtech4_map.cpp; see docs/CREDITS.md.
#include "core/idtech4_proc.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QSet>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <limits>

namespace slopstudio {
namespace {

struct ProcToken {
	enum class Kind { End, Word, String, LBrace, RBrace, LParen, RParen };
	Kind kind = Kind::End;
	QString text;
};

class ProcLexer {
public:
	explicit ProcLexer(QString src) : m_src(std::move(src)) {}

	ProcToken next()
	{
		if (m_hasPeek) { m_hasPeek = false; return m_peek; }
		return readToken();
	}

	ProcToken peek()
	{
		if (!m_hasPeek) { m_peek = readToken(); m_hasPeek = true; }
		return m_peek;
	}

	bool readInt(int* out)
	{
		const ProcToken t = next();
		bool ok = false;
		const int v = t.text.toInt(&ok);
		if (ok && out) { *out = v; }
		return ok;
	}

	bool readFloat(float* out)
	{
		const ProcToken t = next();
		bool ok = false;
		const float v = t.text.toFloat(&ok);
		if (ok && std::isfinite(v) && out) { *out = v; }
		return ok && std::isfinite(v);
	}

	void skipBalancedBlock()
	{
		int depth = 1;
		while (depth > 0) {
			const ProcToken t = next();
			if (t.kind == ProcToken::Kind::End) { break; }
			if (t.kind == ProcToken::Kind::LBrace) { ++depth; }
			else if (t.kind == ProcToken::Kind::RBrace) { --depth; }
		}
	}

private:
	void skipWs()
	{
		const qsizetype n = m_src.size();
		for (;;) {
			while (m_pos < n && m_src.at(m_pos).isSpace()) { ++m_pos; }
			if (m_pos + 1 >= n) { return; }
			if (m_src.at(m_pos) == '/' && m_src.at(m_pos + 1) == '/') {
				m_pos += 2;
				while (m_pos < n && m_src.at(m_pos) != '\n') { ++m_pos; }
				continue;
			}
			if (m_src.at(m_pos) == '/' && m_src.at(m_pos + 1) == '*') {
				m_pos += 2;
				while (m_pos + 1 < n && !(m_src.at(m_pos) == '*' && m_src.at(m_pos + 1) == '/')) { ++m_pos; }
				m_pos = std::min(n, m_pos + 2);
				continue;
			}
			return;
		}
	}

	ProcToken readToken()
	{
		skipWs();
		if (m_pos >= m_src.size()) { return {}; }
		const QChar c = m_src.at(m_pos++);
		if (c == '{') { return {ProcToken::Kind::LBrace, QStringLiteral("{")}; }
		if (c == '}') { return {ProcToken::Kind::RBrace, QStringLiteral("}")}; }
		if (c == '(') { return {ProcToken::Kind::LParen, QStringLiteral("(")}; }
		if (c == ')') { return {ProcToken::Kind::RParen, QStringLiteral(")")}; }
		if (c == '"') {
			QString s;
			while (m_pos < m_src.size()) {
				const QChar ch = m_src.at(m_pos++);
				if (ch == '"') { break; }
				s += ch;
			}
			return {ProcToken::Kind::String, s};
		}
		QString w(c);
		while (m_pos < m_src.size()) {
			const QChar ch = m_src.at(m_pos);
			if (ch.isSpace() || ch == '{' || ch == '}' || ch == '(' || ch == ')' || ch == '"') { break; }
			w += ch;
			++m_pos;
		}
		return {ProcToken::Kind::Word, w};
	}

	QString m_src;
	qsizetype m_pos = 0;
	bool m_hasPeek = false;
	ProcToken m_peek;
};

} // namespace

bool looksLikeIdTech4Proc(const QByteArray& bytes)
{
	const QByteArray head = bytes.left(64).trimmed();
	return head.startsWith("mapProcFile");
}

IdTech4ProcDocument parseIdTech4ProcBytes(const QByteArray& bytes)
{
	IdTech4ProcDocument doc;
	if (bytes.isEmpty() || bytes.size() > 128 * 1024 * 1024) {
		doc.error = QCoreApplication::translate("SlopStudioProc", "The .proc file is empty or exceeds the 128 MiB limit.");
		return doc;
	}
	ProcLexer lex(QString::fromUtf8(bytes));
	const ProcToken header = lex.next();
	if (header.kind != ProcToken::Kind::Word || !header.text.startsWith(QStringLiteral("mapProcFile"))) {
		doc.error = QCoreApplication::translate("SlopStudioProc", "Expected an idTech4 mapProcFile header.");
		return doc;
	}
	doc.headerToken = header.text;
	QSet<QString> seenMaterials;

	for (;;) {
		const ProcToken tok = lex.next();
		if (tok.kind == ProcToken::Kind::End) { break; }
		if (tok.kind != ProcToken::Kind::Word) { continue; }

		if (tok.text == QStringLiteral("model")) {
			if (lex.next().kind != ProcToken::Kind::LBrace) { continue; }
			IdTech4ProcModel model;
			model.name = lex.next().text;
			int numSurfaces = 0;
			if (!lex.readInt(&numSurfaces) || numSurfaces < 0 || numSurfaces > 65536) {
				lex.skipBalancedBlock();
				continue;
			}
			for (int s = 0; s < numSurfaces; ++s) {
				if (lex.next().kind != ProcToken::Kind::LBrace) { break; }
				IdTech4ProcSurface surf;
				surf.material = lex.next().text;
				int numVerts = 0, numIndices = 0;
				if (!lex.readInt(&numVerts) || !lex.readInt(&numIndices)
					|| numVerts < 0 || numVerts > 1048576 || numIndices < 0 || numIndices > 4194304) {
					lex.skipBalancedBlock();
					continue;
				}
				surf.vertices.reserve(numVerts);
				for (int v = 0; v < numVerts; ++v) {
					if (lex.next().kind != ProcToken::Kind::LParen) { break; }
					IdTech4ProcVertex pv;
					lex.readFloat(&pv.x); lex.readFloat(&pv.y); lex.readFloat(&pv.z);
					lex.readFloat(&pv.u); lex.readFloat(&pv.v);
					lex.readFloat(&pv.nx); lex.readFloat(&pv.ny); lex.readFloat(&pv.nz);
					if (lex.peek().kind == ProcToken::Kind::RParen) { lex.next(); }
					if (!doc.hasBounds) {
						doc.mins[0] = doc.maxs[0] = pv.x;
						doc.mins[1] = doc.maxs[1] = pv.y;
						doc.mins[2] = doc.maxs[2] = pv.z;
						doc.hasBounds = true;
					} else {
						doc.mins[0] = std::min(doc.mins[0], pv.x); doc.maxs[0] = std::max(doc.maxs[0], pv.x);
						doc.mins[1] = std::min(doc.mins[1], pv.y); doc.maxs[1] = std::max(doc.maxs[1], pv.y);
						doc.mins[2] = std::min(doc.mins[2], pv.z); doc.maxs[2] = std::max(doc.maxs[2], pv.z);
					}
					surf.vertices.append(pv);
				}
				surf.indices.reserve(numIndices);
				for (int i = 0; i < numIndices; ++i) {
					int idx = 0;
					if (!lex.readInt(&idx)) { break; }
					surf.indices.append(idx);
				}
				if (lex.peek().kind == ProcToken::Kind::RBrace) { lex.next(); }
				if (!surf.material.isEmpty() && !seenMaterials.contains(surf.material)) {
					seenMaterials.insert(surf.material);
					doc.materials << surf.material;
				}
				doc.totalSurfaceCount += 1;
				doc.totalVertexCount += int(surf.vertices.size());
				doc.totalTriangleCount += int(surf.indices.size()) / 3;
				model.surfaces.append(std::move(surf));
			}
			if (lex.peek().kind == ProcToken::Kind::RBrace) { lex.next(); }
			doc.models.append(std::move(model));
		} else if (tok.text == QStringLiteral("interAreaPortals")) {
			if (lex.next().kind == ProcToken::Kind::LBrace) {
				lex.readInt(&doc.areaCount);
				lex.readInt(&doc.portalCount);
				lex.skipBalancedBlock();
			}
		} else if (tok.text == QStringLiteral("nodes")) {
			if (lex.next().kind == ProcToken::Kind::LBrace) {
				lex.readInt(&doc.nodeCount);
				lex.skipBalancedBlock();
			}
		} else if (tok.text == QStringLiteral("shadowModel")) {
			if (lex.next().kind == ProcToken::Kind::LBrace) {
				++doc.shadowModelCount;
				lex.skipBalancedBlock();
			}
		}
	}

	doc.valid = true;
	doc.detailLines << QCoreApplication::translate("SlopStudioProc", "Header: %1").arg(doc.headerToken);
	doc.detailLines << QCoreApplication::translate("SlopStudioProc", "Models: %1 · Surfaces: %2 · Triangles: %3")
		.arg(doc.models.size()).arg(doc.totalSurfaceCount).arg(doc.totalTriangleCount);
	doc.detailLines << QCoreApplication::translate("SlopStudioProc", "Areas: %1 · Portals: %2 · BSP nodes: %3 · Shadow models: %4")
		.arg(doc.areaCount).arg(doc.portalCount).arg(doc.nodeCount).arg(doc.shadowModelCount);
	doc.detailLines << QCoreApplication::translate("SlopStudioProc", "Materials: %1").arg(doc.materials.size());
	return doc;
}

IdTech4ProcDocument parseIdTech4ProcFile(const QString& path)
{
	IdTech4ProcDocument doc;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		doc.error = QCoreApplication::translate("SlopStudioProc", "Unable to open .proc file: %1").arg(path);
		return doc;
	}
	return parseIdTech4ProcBytes(f.readAll());
}

QJsonObject idTech4ProcJson(const IdTech4ProcDocument& doc)
{
	return {
		{QStringLiteral("valid"), doc.valid},
		{QStringLiteral("header"), doc.headerToken},
		{QStringLiteral("models"), int(doc.models.size())},
		{QStringLiteral("surfaces"), doc.totalSurfaceCount},
		{QStringLiteral("vertices"), doc.totalVertexCount},
		{QStringLiteral("triangles"), doc.totalTriangleCount},
		{QStringLiteral("areas"), doc.areaCount},
		{QStringLiteral("portals"), doc.portalCount},
		{QStringLiteral("nodes"), doc.nodeCount},
		{QStringLiteral("shadowModels"), doc.shadowModelCount},
		{QStringLiteral("materials"), QJsonArray::fromStringList(doc.materials)},
		{QStringLiteral("error"), doc.error},
	};
}

QString exportIdTech4ProcToObj(const IdTech4ProcDocument& doc, QString* error)
{
	if (error) { error->clear(); }
	if (!doc.valid || doc.totalTriangleCount <= 0) {
		if (error) { *error = QCoreApplication::translate("SlopStudioProc", "The .proc document contains no triangles to export."); }
		return {};
	}
	QString out;
	QTextStream ts(&out);
	ts << "# Exported from idTech4 " << doc.headerToken << " by SlopStudio\n";
	int vBase = 1;
	for (const IdTech4ProcModel& model : doc.models) {
		ts << "o " << (model.name.isEmpty() ? QStringLiteral("proc_model") : model.name) << "\n";
		for (int s = 0; s < model.surfaces.size(); ++s) {
			const IdTech4ProcSurface& surf = model.surfaces.at(s);
			if (surf.vertices.isEmpty() || surf.indices.size() < 3) { continue; }
			ts << "g " << model.name << "_surf" << s << "\n";
			if (!surf.material.isEmpty()) { ts << "usemtl " << surf.material << "\n"; }
			for (const IdTech4ProcVertex& v : surf.vertices) {
				ts << "v " << v.x << " " << v.y << " " << v.z << "\n";
				ts << "vt " << v.u << " " << (1.0f - v.v) << "\n";
				ts << "vn " << v.nx << " " << v.ny << " " << v.nz << "\n";
			}
			for (int i = 0; i + 2 < surf.indices.size(); i += 3) {
				const int i0 = surf.indices[i], i1 = surf.indices[i + 1], i2 = surf.indices[i + 2];
				if (i0 < 0 || i1 < 0 || i2 < 0 || i0 >= surf.vertices.size() || i1 >= surf.vertices.size() || i2 >= surf.vertices.size()) { continue; }
				const int a = vBase + i0, b = vBase + i2, c = vBase + i1;
				ts << "f " << a << "/" << a << "/" << a << " "
				   << b << "/" << b << "/" << b << " "
				   << c << "/" << c << "/" << c << "\n";
			}
			vBase += int(surf.vertices.size());
		}
	}
	return out;
}

} // namespace slopstudio
