#pragma once

#include "core/build_pipeline.h"
#include "core/level_dependencies.h"

namespace slopstudio {
// The game a map builds for: "quake3" for a Quake III map, "quake2" for a
// Quake-format map that levelMapTargetsQuake2() says is Quake II, "quake" for
// any other Quake-format map, and empty for other formats. Pass it as
// BuildPipelineRequest::mapTarget when a pipeline builds the open document.
QString levelBuildTargetForDocument(const LevelMapDocument& document);

struct LevelBuildWorkspaceRequest {
	QString directory;
	QString mapName = QStringLiteral("studio_build");
	QString target; // Empty takes levelBuildTargetForDocument(): quake, quake2, quake3, or doom3 for an idTech4 map.
	bool dryRun = false;
	quint64 maximumBytes = 4ULL * 1024 * 1024 * 1024;
};

struct LevelBuildInput {
	QString path; // Portable path relative to the workspace.
	quint64 bytes = 0;
	QByteArray sha256;
};

struct LevelBuildWorkspace {
	QString directory;
	QString mapName;
	QString target = QStringLiteral("quake3");
	QString sourceMapPath;
	QString sourcePackagePath;
	quint64 sourceRevision = 0;
	QByteArray sourceContentHash;
	QVector<LevelBuildInput> inputs;
	LevelDependencyReport dependencies;
	QStringList omittedPaths;
	QStringList warnings;
	QString error;
	bool ready = false;
	bool dryRun = false;
	bool cancelled = false;
	[[nodiscard]] QString inputPath() const;
	[[nodiscard]] QString assetPrefix() const;
	[[nodiscard]] QString defaultPipeline() const;
	[[nodiscard]] QString packageSuffix() const;
	[[nodiscard]] QString textureWadPath() const;
	[[nodiscard]] bool supportsPipeline(const QString& pipeline) const;
	// The stage whose run rebuilds the map from scratch: qbsp, bsp or dmap.
	[[nodiscard]] QString primaryStageId() const;
	[[nodiscard]] QString assetsPath() const;
	[[nodiscard]] QString manifestPath() const;
};

// Captures the current Quake-family or idTech4 map and the complete immutable package reader
// as independent files. A new directory is published only after every input has
// been verified. Never saves the live map or changes the package draft.
// Progress/cancellation run on the calling worker. Dry runs read/hash without
// creating files. Quake generates a captured WAD2; Doom node builds remain separate.
LevelBuildWorkspace prepareLevelBuildWorkspace(const LevelMapDocument& document, const PackageArchiveReader& archive,
											   const LevelBuildWorkspaceRequest& request, const PackageReadControl& control = {});
LevelBuildWorkspace readLevelBuildWorkspace(const QString& directory, const PackageReadControl& control = {});
bool verifyLevelBuildWorkspace(const LevelBuildWorkspace& workspace, QString* error = nullptr, const PackageReadControl& control = {});
bool configureLevelBuildPipeline(const LevelBuildWorkspace& workspace, BuildPipelineRequest* request, QString* error = nullptr);
BuildPipelineResult runLevelBuildWorkspace(const LevelBuildWorkspace& workspace, BuildPipelineRequest request,
										   const BuildPipelineCallbacks& callbacks = {});
QJsonObject levelBuildWorkspaceJson(const LevelBuildWorkspace& workspace);
QString levelBuildWorkspaceText(const LevelBuildWorkspace& workspace);

} // namespace slopstudio
