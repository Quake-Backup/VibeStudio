#pragma once

#include "core/model_document.h"
#include "core/model_mesh.h"
#include "core/model_work.h"

#include <QByteArray>
#include <QString>

namespace slopstudio {

// Self-contained glTF 2.0 writer (.gltf with embedded base64 data URI, or binary .glb).
// Exports meshes (positions, normals, UVs, triangles), materials, skins (joints,
// inverse bind matrices, JOINTS_0/WEIGHTS_0), and skeletal animations.
QByteArray exportModelGltf(const ModelMesh& mesh, bool binaryGlb, int frame, QString* error = nullptr,
	const ModelWorkControl& control = {}, ModelExportReport* report = nullptr);

// LightWave LWO2 static object writer (FORM LWO2: TAGS, LAYR, PNTS, VMAP TXUV, POLS FACE, PTAG SURF, SURF).
QByteArray exportModelLwo(const ModelMesh& mesh, int frame, QString* error = nullptr,
	const ModelWorkControl& control = {}, ModelExportReport* report = nullptr);

// RTCW / Wolfenstein: Enemy Territory compressed MD3 writer (IDPC version 2).
QByteArray exportModelMdc(const ModelMesh& mesh, QString* error = nullptr,
	const ModelWorkControl& control = {}, ModelExportReport* report = nullptr);

// Half-Life / GoldSrc Valve Studiomdl Data writer (.smd v1: nodes, skeleton, triangles).
QByteArray exportModelSmd(const ModelMesh& mesh, int frame, QString* error = nullptr,
	const ModelWorkControl& control = {}, ModelExportReport* report = nullptr);

// Inter-Quake Export text writer (.iqe: joints, poses, meshes, weights, animations).
QByteArray exportModelIqe(const ModelMesh& mesh, int frame, QString* error = nullptr,
	const ModelWorkControl& control = {}, ModelExportReport* report = nullptr);

// Binary Stereolithography writer (.stl: 80-byte header + triangle count + 50B/triangle).
QByteArray exportModelStl(const ModelMesh& mesh, int frame, QString* error = nullptr,
	const ModelWorkControl& control = {}, ModelExportReport* report = nullptr);

// Stanford Polygon File Format ASCII writer (.ply: vertices, normals, UVs, faces).
QByteArray exportModelPly(const ModelMesh& mesh, int frame, QString* error = nullptr,
	const ModelWorkControl& control = {}, ModelExportReport* report = nullptr);

} // namespace slopstudio
