#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

// idTech4 compiled render-world (.proc: mapProcFile003 / mapProcFile004)
// parser, inspector, and Wavefront OBJ geometry exporter.
// Format follows id Software Doom 3 GPLv3 neo/renderer/Model_local.h and
// PakFu src/formats/idtech4_map.cpp; see docs/CREDITS.md.
struct IdTech4ProcVertex {
	float x = 0.0f, y = 0.0f, z = 0.0f;
	float u = 0.0f, v = 0.0f;
	float nx = 0.0f, ny = 0.0f, nz = 1.0f;
};

struct IdTech4ProcSurface {
	QString material;
	QVector<IdTech4ProcVertex> vertices;
	QVector<int> indices;
};

struct IdTech4ProcModel {
	QString name;
	QVector<IdTech4ProcSurface> surfaces;
};

struct IdTech4ProcDocument {
	bool valid = false;
	QString headerToken; // e.g. "mapProcFile003"
	QVector<IdTech4ProcModel> models;
	int areaCount = 0;
	int portalCount = 0;
	int nodeCount = 0;
	int shadowModelCount = 0;
	int totalSurfaceCount = 0;
	int totalVertexCount = 0;
	int totalTriangleCount = 0;
	float mins[3]{0.0f, 0.0f, 0.0f};
	float maxs[3]{0.0f, 0.0f, 0.0f};
	bool hasBounds = false;
	QStringList materials;
	QStringList detailLines;
	QString error;
};

bool looksLikeIdTech4Proc(const QByteArray& bytes);
IdTech4ProcDocument parseIdTech4ProcBytes(const QByteArray& bytes);
IdTech4ProcDocument parseIdTech4ProcFile(const QString& path);
QJsonObject idTech4ProcJson(const IdTech4ProcDocument& doc);
QString exportIdTech4ProcToObj(const IdTech4ProcDocument& doc, QString* error = nullptr);

} // namespace slopstudio
