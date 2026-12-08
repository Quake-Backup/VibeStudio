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

// idTech4 collision model (.cm: CM "1.00") parser and Wavefront OBJ exporter.
struct IdTech4CmVertex {
	float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct IdTech4CmEdge {
	int v0 = 0;
	int v1 = 0;
};

struct IdTech4CmPolygon {
	QVector<int> vertexIndices;
	float nx = 0.0f, ny = 0.0f, nz = 1.0f;
	QString material;
};

struct IdTech4CmModel {
	QString name;
	QVector<IdTech4CmVertex> vertices;
	QVector<IdTech4CmEdge> edges;
	QVector<IdTech4CmPolygon> polygons;
};

struct IdTech4CmDocument {
	bool valid = false;
	QString version;
	QVector<IdTech4CmModel> models;
	int totalVertexCount = 0;
	int totalEdgeCount = 0;
	int totalPolygonCount = 0;
	int totalTriangleCount = 0;
	QStringList materials;
	QString error;
};

bool looksLikeIdTech4Cm(const QByteArray& bytes);
IdTech4CmDocument parseIdTech4CmBytes(const QByteArray& bytes);
IdTech4CmDocument parseIdTech4CmFile(const QString& path);
QJsonObject idTech4CmJson(const IdTech4CmDocument& doc);
QString exportIdTech4CmToObj(const IdTech4CmDocument& doc, QString* error = nullptr);

} // namespace slopstudio
