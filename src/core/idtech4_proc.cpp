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

// ---------------------------------------------------------------------------
// idTech4 collision model (.cm: CM "1.00") parser & Wavefront OBJ exporter
// Format derived from Doom 3 GPLv3 neo/cm/CollisionModel_files.cpp.
// ---------------------------------------------------------------------------

bool looksLikeIdTech4Cm(const QByteArray& bytes)
{
	const QByteArray head = bytes.left(64).trimmed();
	return head.startsWith("CM ") || head.startsWith("CM\t") || head.startsWith("CM\"");
}

IdTech4CmDocument parseIdTech4CmBytes(const QByteArray& bytes)
{
	IdTech4CmDocument doc;
	if (bytes.isEmpty() || bytes.size() > 128 * 1024 * 1024) {
		doc.error = QCoreApplication::translate("SlopStudioProc", "The .cm file is empty or exceeds the 128 MiB limit.");
		return doc;
	}
	ProcLexer lex(QString::fromUtf8(bytes));
	const ProcToken magic = lex.next();
	if (magic.kind != ProcToken::Kind::Word || magic.text != QStringLiteral("CM")) {
		doc.error = QCoreApplication::translate("SlopStudioProc", "Expected an idTech4 CM header.");
		return doc;
	}
	const ProcToken ver = lex.next();
	doc.version = ver.text;
	QSet<QString> seenMaterials;

	for (;;) {
		const ProcToken tok = lex.next();
		if (tok.kind == ProcToken::Kind::End) { break; }
		if (tok.kind != ProcToken::Kind::Word) { continue; }
		if (tok.text != QStringLiteral("collisionModel")) { continue; }

		IdTech4CmModel model;
		model.name = lex.next().text;
		if (lex.next().kind != ProcToken::Kind::LBrace) { continue; }

		while (true) {
			const ProcToken sec = lex.next();
			if (sec.kind == ProcToken::Kind::End || sec.kind == ProcToken::Kind::RBrace) { break; }
			if (sec.kind != ProcToken::Kind::Word) { continue; }

			if (sec.text == QStringLiteral("vertices")) {
				if (lex.next().kind != ProcToken::Kind::LBrace) { continue; }
				int numVerts = 0;
				if (!lex.readInt(&numVerts) || numVerts < 0 || numVerts > 1048576) {
					lex.skipBalancedBlock();
					continue;
				}
				model.vertices.reserve(numVerts);
				for (int i = 0; i < numVerts; ++i) {
					if (lex.next().kind != ProcToken::Kind::LParen) { break; }
					IdTech4CmVertex v;
					lex.readFloat(&v.x);
					lex.readFloat(&v.y);
					lex.readFloat(&v.z);
					if (lex.peek().kind == ProcToken::Kind::RParen) { lex.next(); }
					model.vertices.append(v);
				}
				while (lex.peek().kind != ProcToken::Kind::End && lex.peek().kind != ProcToken::Kind::RBrace) {
					lex.next();
				}
				if (lex.peek().kind == ProcToken::Kind::RBrace) { lex.next(); }
			} else if (sec.text == QStringLiteral("edges")) {
				if (lex.next().kind != ProcToken::Kind::LBrace) { continue; }
				int numEdges = 0;
				if (!lex.readInt(&numEdges) || numEdges < 0 || numEdges > 2097152) {
					lex.skipBalancedBlock();
					continue;
				}
				model.edges.reserve(numEdges);
				for (int i = 0; i < numEdges; ++i) {
					if (lex.next().kind != ProcToken::Kind::LParen) { break; }
					IdTech4CmEdge e;
					lex.readInt(&e.v0);
					lex.readInt(&e.v1);
					if (lex.peek().kind == ProcToken::Kind::RParen) { lex.next(); }
					// Optional internal-edge flag + numUsers ints after ')'
					while (lex.peek().kind == ProcToken::Kind::Word) {
						lex.next();
					}
					model.edges.append(e);
				}
				while (lex.peek().kind != ProcToken::Kind::End && lex.peek().kind != ProcToken::Kind::RBrace) {
					lex.next();
				}
				if (lex.peek().kind == ProcToken::Kind::RBrace) { lex.next(); }
			} else if (sec.text == QStringLiteral("polygons")) {
				if (lex.next().kind != ProcToken::Kind::LBrace) { continue; }
				while (true) {
					const ProcToken pt = lex.next();
					if (pt.kind == ProcToken::Kind::End || pt.kind == ProcToken::Kind::RBrace) { break; }
					if (pt.kind != ProcToken::Kind::Word) { continue; }
					bool okCount = false;
					const int edgeCount = pt.text.toInt(&okCount);
					if (!okCount || edgeCount < 3 || edgeCount > 512) { continue; }
					if (lex.next().kind != ProcToken::Kind::LParen) { continue; }
					QVector<int> polyEdges;
					polyEdges.reserve(edgeCount);
					for (int k = 0; k < edgeCount; ++k) {
						int eIdx = 0;
						if (!lex.readInt(&eIdx)) { break; }
						polyEdges.append(eIdx);
					}
					if (lex.peek().kind == ProcToken::Kind::RParen) { lex.next(); }

					// Plane normal ( nx ny nz ) + dist
					IdTech4CmPolygon poly;
					if (lex.peek().kind == ProcToken::Kind::LParen) {
						lex.next();
						lex.readFloat(&poly.nx);
						lex.readFloat(&poly.ny);
						lex.readFloat(&poly.nz);
						if (lex.peek().kind == ProcToken::Kind::RParen) { lex.next(); }
						float dist = 0.0f;
						lex.readFloat(&dist);
					}
					// Bounding box: ( minx miny minz ) ( maxx maxy maxz )
					for (int b = 0; b < 2 && lex.peek().kind == ProcToken::Kind::LParen; ++b) {
						lex.next();
						while (lex.peek().kind != ProcToken::Kind::End && lex.peek().kind != ProcToken::Kind::RParen) {
							lex.next();
						}
						if (lex.peek().kind == ProcToken::Kind::RParen) { lex.next(); }
					}
					// Material string
					if (lex.peek().kind == ProcToken::Kind::String) {
						poly.material = lex.next().text;
					}

					// Resolve signed edge indices into an ordered vertex index ring.
					for (int signedEdge : polyEdges) {
						const int absEdge = std::abs(signedEdge);
						if (absEdge < 0 || absEdge >= model.edges.size()) { continue; }
						const IdTech4CmEdge& ed = model.edges.at(absEdge);
						const int vStart = (signedEdge >= 0) ? ed.v0 : ed.v1;
						if (vStart >= 0 && vStart < model.vertices.size()) {
							poly.vertexIndices.append(vStart);
						}
					}
					if (poly.vertexIndices.size() >= 3) {
						if (!poly.material.isEmpty() && !seenMaterials.contains(poly.material)) {
							seenMaterials.insert(poly.material);
							doc.materials << poly.material;
						}
						doc.totalPolygonCount += 1;
						doc.totalTriangleCount += int(poly.vertexIndices.size()) - 2;
						model.polygons.append(std::move(poly));
					}
				}
			} else if (lex.peek().kind == ProcToken::Kind::LBrace) {
				lex.next();
				lex.skipBalancedBlock();
			}
		}

		doc.totalVertexCount += int(model.vertices.size());
		doc.totalEdgeCount += int(model.edges.size());
		doc.models.append(std::move(model));
	}

	if (doc.models.isEmpty()) {
		doc.error = QCoreApplication::translate("SlopStudioProc", "The .cm file contains no collisionModel sections.");
		return doc;
	}
	doc.valid = true;
	return doc;
}

IdTech4CmDocument parseIdTech4CmFile(const QString& path)
{
	IdTech4CmDocument doc;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		doc.error = QCoreApplication::translate("SlopStudioProc", "Unable to open .cm file: %1").arg(path);
		return doc;
	}
	return parseIdTech4CmBytes(f.readAll());
}

QJsonObject idTech4CmJson(const IdTech4CmDocument& doc)
{
	return {
		{QStringLiteral("valid"), doc.valid},
		{QStringLiteral("version"), doc.version},
		{QStringLiteral("models"), int(doc.models.size())},
		{QStringLiteral("vertices"), doc.totalVertexCount},
		{QStringLiteral("edges"), doc.totalEdgeCount},
		{QStringLiteral("polygons"), doc.totalPolygonCount},
		{QStringLiteral("triangles"), doc.totalTriangleCount},
		{QStringLiteral("materials"), QJsonArray::fromStringList(doc.materials)},
		{QStringLiteral("error"), doc.error},
	};
}

QString exportIdTech4CmToObj(const IdTech4CmDocument& doc, QString* error)
{
	if (error) { error->clear(); }
	if (!doc.valid || doc.totalTriangleCount <= 0) {
		if (error) { *error = QCoreApplication::translate("SlopStudioProc", "The .cm collision file contains no polygon geometry to export."); }
		return {};
	}
	QString out;
	QTextStream ts(&out);
	ts << "# Exported from idTech4 CM " << doc.version << " by SlopStudio\n";
	int vBase = 1;
	for (const IdTech4CmModel& model : doc.models) {
		if (model.vertices.isEmpty() || model.polygons.isEmpty()) { continue; }
		ts << "o " << (model.name.isEmpty() ? QStringLiteral("collisionModel") : model.name) << "\n";
		for (const IdTech4CmVertex& v : model.vertices) {
			ts << "v " << v.x << " " << v.y << " " << v.z << "\n";
		}
		QString currentMat;
		for (const IdTech4CmPolygon& poly : model.polygons) {
			if (!poly.material.isEmpty() && poly.material != currentMat) {
				currentMat = poly.material;
				ts << "usemtl " << currentMat << "\n";
			}
			for (int k = 1; k + 1 < poly.vertexIndices.size(); ++k) {
				const int a = vBase + poly.vertexIndices.at(0);
				const int b = vBase + poly.vertexIndices.at(k);
				const int c = vBase + poly.vertexIndices.at(k + 1);
				ts << "f " << a << " " << b << " " << c << "\n";
			}
		}
		vBase += int(model.vertices.size());
	}
	return out;
}

} // namespace slopstudio
