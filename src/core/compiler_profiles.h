#pragma once

#include "core/compiler_registry.h"
#include "core/game_installation.h"
#include "core/operation_state.h"

#include <QDateTime>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace slopstudio {

// How a profile's tool accepts an explicit output path.
enum class CompilerOutputArgumentStyle {
	// The tool has no way to receive an output path (SlopMap2 vis/light rewrite their input).
	None,
	// The output path is a trailing positional argument (SlopMap2 bsp: "sourcefile.map [destfile.bsp]").
	Positional,
	// The output path follows a flag, for example ZDBSP's "-o/--output=FILE" (see external/compilers/zdbsp/main.cpp).
	Flag,
};

// How a profile's tool is told which file to compile.
enum class CompilerInputArgumentStyle {
	// The input path is a trailing positional argument (every map compiler).
	Positional,
	// The input path follows `inputArgumentFlag`.
	Flag,
	// The tool compiles a file of a fixed name (`defaultInputFileName`) in its working folder, as a
	// QuakeC compiler run with no arguments compiles progs.src (FTEQCC's engine/qclib/qccmain.c). The
	// working folder is the input's; another file name is passed after `inputArgumentFlag` (FTEQCC's
	// -srcfile) or refused when the tool has none.
	WorkingDirectoryOnly,
	// The input's path inside the game's virtual file system, "maps/<file>",
	// as idTech4's dmap takes it.
	GameRelativePath,
};

// Where a tool writes when SlopStudio does not request an explicit output path.
enum class CompilerDefaultOutputMode {
	// "<input base>.<defaultOutputExtension>" beside the input.
	DerivedFromInput,
	// The tool rewrites its input file (SlopMap2 vis/light, SlopMap3 -vis/-light).
	InPlace,
	// A fixed file name in the working directory (ZDBSP writes "tmp.wad" when -o is absent).
	WorkingDirectoryFile,
	// The destination cannot be predicted from the command line (SlopMap3 -pk3 writes into the engine path).
	Unknown,
	// The tool reports to its console channels and writes no artifact (bsputil --check, SlopMap3 -help).
	NoArtifact,
	// The input names its own output: a QuakeC progs.src starts with the progs file it compiles to
	// ("../progs.dat", "qwprogs.dat", "csprogs.dat"), relative to the progs.src's folder; a newer
	// progs.src uses "#output" or "#pragma PROGS_DAT" (compilerSourceDeclaredOutput()).
	DeclaredBySource,
};

// Where a profile's program comes from.
enum class CompilerProgramSource {
	// A compiler from the registry (SlopMap2, SlopMap3, ZDBSP, ZokumBSP).
	RegistryTool,
	// The selected game installation's own executable: idTech4 maps are built
	// by the game's dmap console command, so the game itself is the compiler.
	GameInstallation,
	// The user's own program, named by the request (CompilerCommandRequest::
	// userProgram): a project pipeline's custom-program stage, such as make,
	// cmake --build, a Quake III game.bat running q3lcc and q3asm, or ZDoom's acc.
	UserProgram,
};

struct CompilerArgumentPreset {
	QString id;
	QString displayName;
	QString description;
	QStringList arguments;
	// True when the caller must append a value (directory, mod name, thread count) after `arguments`.
	bool requiresValue = false;
	QString valuePlaceholder;
	// The value is joined to the last argument instead of following it: FTEQCC reads "-DNAME" and
	// "-DNAME=VALUE" as one word (engine/qclib/qccmain.c).
	bool valueJoined = false;
};

struct CompilerProfileDescriptor {
	QString id;
	QString toolId;
	QString displayName;
	QString engineFamily;
	QString stageId;
	QString inputDescription;
	QStringList inputExtensions;
	QString defaultOutputExtension;
	QString description;
	QStringList defaultArguments;
	bool inputRequired = true;
	bool outputPathArgumentSupported = false;
	// Always emitted as argument 0, before default and user arguments. SlopMap3 dispatches on the first
	// remaining token (external/compilers/slopmap3/tools/quake3/q3map2/main.cpp), so the stage token
	// must never be pushed behind user extras.
	QString leadingStageArgument;
	CompilerOutputArgumentStyle outputArgumentStyle = CompilerOutputArgumentStyle::None;
	// Flag that introduces the output path when outputArgumentStyle is Flag, for example "-o".
	QString outputArgumentFlag;
	// True when the output flag has to follow the input path (ZokumBSP parses "-o" after the level list).
	bool outputArgumentAfterInput = false;
	CompilerDefaultOutputMode defaultOutputMode = CompilerDefaultOutputMode::DerivedFromInput;
	// File name used with CompilerDefaultOutputMode::WorkingDirectoryFile.
	QString defaultOutputFileName;
	// Optional sibling artifacts produced beside the main output (qbsp's .prt/.pts). These are registered
	// when present and never treated as required.
	QStringList relatedOutputExtensions;
	// Sibling inputs the stage needs beside its input file (vis needs the qbsp-written .prt).
	QStringList requiredCompanionInputExtensions;
	// Arguments that add a required sibling output, for example light's "-lit" writing "<base>.lit".
	QMap<QString, QString> argumentTriggeredOutputExtensions;
	QVector<CompilerArgumentPreset> argumentPresets;
	CompilerInputArgumentStyle inputArgumentStyle = CompilerInputArgumentStyle::Positional;
	// The flag before the input path (Flag), or before a source file not named
	// `defaultInputFileName` (WorkingDirectoryOnly). Empty: that tool cannot be told.
	QString inputArgumentFlag;
	// The file a WorkingDirectoryOnly tool compiles when given none, for example "progs.src".
	QString defaultInputFileName;
	// Patterns for output lines the generic diagnostic rules miss, tried first, in order. Each is a
	// regular expression with the named groups file, line, column, level and message (all optional);
	// a line that matches is a diagnostic, an error unless its level starts with "warn".
	QStringList diagnosticPatterns;
	CompilerProgramSource programSource = CompilerProgramSource::RegistryTool;
	// Emitted after the input path, for example "+quit" after dmap's map so the
	// game closes once the compile is done.
	QStringList trailingArguments;
	// Sibling inputs copied with the input when it is staged into a game folder
	// (idTech4's per-map .script).
	QStringList stagedCompanionInputExtensions;
};

struct CompilerCommandRequest {
	QString profileId;
	QString inputPath;
	QString outputPath;
	QString workingDirectory;
	QString workspaceRootPath;
	QStringList extraArguments;
	QStringList extraSearchPaths;
	QVector<CompilerToolPathOverride> executableOverrides;
	// For a profile whose program is the game itself
	// (CompilerProgramSource::GameInstallation, idTech4 dmap): the installation
	// to run, the mod folder (fs_game; empty for the base game) and the folder
	// the game reads the staged map from and writes its outputs to
	// (fs_savepath and fs_devpath). An empty staging root stages under the
	// map's folder, in .slopstudio/dmap, and copies the outputs back beside the
	// map; a map that already sits in <staging root>/<game folder>/maps is
	// compiled where it is.
	GameInstallationProfile gameInstallation;
	QString gameModDirectory;
	QString gameStagingRootPath;
	// For a profile whose program is the user's own (CompilerProgramSource::
	// UserProgram, the custom-program stage): the program as typed, a path
	// (absolute, or from the working folder) or a name looked up on PATH; the
	// files it writes, absolute or from the working folder (none: it declares
	// no artifact); and patterns for its diagnostic lines, as
	// CompilerProfileDescriptor::diagnosticPatterns. Its arguments are
	// extraArguments, and nothing else is added to them.
	QString userProgram;
	QStringList userOutputPaths;
	QStringList userDiagnosticPatterns;
	// For a preview plan drawn while the user types: leave out the map
	// preflight (a full read and parse of the .map), so the plan costs no file
	// reads beyond discovery. A run always inspects the map.
	bool skipPreflight = false;
};

struct CompilerFileCopy {
	QString sourcePath;
	QString destinationPath;
};

// How a run moves files for a tool that works inside a game's own file
// system (idTech4 dmap) rather than beside its input. Empty for every other
// profile.
struct CompilerGameStaging {
	// The folder the game reads from and writes to (fs_savepath, fs_devpath).
	QString rootPath;
	// The game folder inside it ("base", "q4base", or the mod).
	QString gameDirectory;
	// Copied in before the process starts: the map and its .script.
	QVector<CompilerFileCopy> inputs;
	// Where the tool writes, <root>/<game folder>/maps, and the prefix of the
	// files it writes for this map ("start.").
	QString outputDirectory;
	QString outputPrefix;
	// Where what the tool wrote is copied after it exits; empty leaves it in
	// outputDirectory.
	QString collectDirectory;
	// The output the tool must write in outputDirectory (dmap's .proc).
	QString requiredOutputName;
	// The game's console log, read when the program prints nothing (the
	// Windows builds of Doom 3 have no console output).
	QString consoleLogPath;

	[[nodiscard]] bool isActive() const { return !rootPath.isEmpty(); }
};

struct CompilerCommandPlan {
	CompilerProfileDescriptor profile;
	CompilerToolDiscovery tool;
	bool profileFound = false;
	bool toolFound = false;
	bool executableAvailable = false;
	QString program;
	QStringList arguments;
	QString workingDirectory;
	QString inputPath;
	QString expectedOutputPath;
	// False when the destination cannot be derived from the command line; artifact validation then skips it.
	bool expectedOutputKnown = true;
	// Further required artifacts, for example light's "<base>.lit".
	QStringList additionalExpectedOutputPaths;
	// Artifacts that may or may not appear (qbsp's .prt portal file and .pts leak file).
	QStringList relatedOutputPaths;
	QString commandLine;
	CompilerGameStaging gameStaging;
	// Informational known-issue context. Notes never change the run state.
	QStringList knownIssueNotes;
	QStringList knownIssueWarnings;
	QStringList preflightWarnings;
	QStringList warnings;
	QStringList errors;

	[[nodiscard]] bool isRunnable() const;
	[[nodiscard]] OperationState state() const;
};

struct CompilerTaskLogEntry {
	QDateTime timestampUtc;
	QString level;
	QString message;
};

struct CompilerFileHash {
	QString path;
	bool exists = false;
	qint64 sizeBytes = 0;
	QString sha256;
};

struct CompilerDiagnostic {
	QString level;
	QString message;
	QString filePath;
	int line = 0;
	int column = 0;
	QString rawLine;
	// "stdout" or "stderr"; kept so callers can tell the channels apart.
	QString channel;
};

struct CompilerCommandManifest {
	static constexpr int kSchemaVersion = 4;

	int schemaVersion = kSchemaVersion;
	QString manifestId;
	QDateTime createdUtc;
	QDateTime startedUtc;
	QDateTime finishedUtc;
	QString profileId;
	QString toolId;
	QString stageId;
	QString engineFamily;
	bool runnable = false;
	OperationState state = OperationState::Idle;
	int exitCode = -1;
	qint64 durationMs = -1;
	QString program;
	QStringList arguments;
	QString commandLine;
	QString workingDirectory;
	QMap<QString, QString> environmentSubset;
	QStringList inputPaths;
	QStringList expectedOutputPaths;
	bool expectedOutputKnown = true;
	QStringList optionalOutputPaths;
	QStringList registeredOutputPaths;
	// Written only when active, so a rerun stages and collects as the run did.
	CompilerGameStaging gameStaging;
	// The plan's own diagnostic patterns (a custom-program stage's), written
	// only when there are any, so a rerun reads the output as the run did.
	QStringList diagnosticPatterns;
	QVector<CompilerFileHash> inputHashes;
	QVector<CompilerFileHash> outputHashes;
	QVector<CompilerDiagnostic> diagnostics;
	QStringList knownIssueNotes;
	QStringList knownIssueWarnings;
	QStringList preflightWarnings;
	QString stdoutText;
	QString stderrText;
	QStringList warnings;
	QStringList errors;
	QVector<CompilerTaskLogEntry> taskLog;
};

QVector<CompilerProfileDescriptor> compilerProfileDescriptors();
QStringList compilerProfileIds();
bool compilerProfileForId(const QString& id, CompilerProfileDescriptor* out = nullptr);
// Whether the profile's program is the game installation's own executable
// (idtech4-dmap): such a request needs CompilerCommandRequest::gameInstallation.
bool compilerProfileRunsGame(const QString& profileId);
// The profile of a project pipeline's stage that runs the user's own program,
// "custom-program" (CompilerProgramSource::UserProgram). It is not one of
// compilerProfileDescriptors(), the registry's compilers, but
// compilerProfileForId() finds it.
QString customProgramCompilerProfileId();
CompilerProfileDescriptor customProgramCompilerProfile();
bool compilerProfileRunsUserProgram(const QString& profileId);
// The default staging root of an idTech4 dmap run for `inputPath`:
// <map folder>/.slopstudio/dmap.
QString idTech4DmapStagingRoot(const QString& inputPath);
QVector<CompilerArgumentPreset> compilerArgumentPresetsForProfile(const QString& profileId);
bool compilerArgumentPresetForId(const QString& profileId, const QString& presetId, CompilerArgumentPreset* out = nullptr);

// Tells a SlopMap2 BSP command to write a Quake II BSP: qbsp writes Quake's
// unless a target switch says otherwise, and Quake and Quake II maps share one
// compiler profile. Puts "-q2bsp" ahead of the request's extra arguments and
// returns true. Nothing changes, and false comes back, for any other profile
// or when the arguments already choose a BSP target (-q2bsp, -qbism, -q2rtx,
// -hlbsp, -hexen2, -bsp2 or -2psb). Call it for a map levelMapTargetsQuake2()
// or quakeMapDeclaredGame() says is Quake II, and for no other.
bool addQuake2BspTarget(CompilerCommandRequest* request);
CompilerCommandPlan buildCompilerCommandPlan(const CompilerCommandRequest& request);
// The output a QuakeC progs.src declares, as an absolute path resolved from the file's folder: its
// first word (comments and a leading "#!" line skipped, quotes allowed), or for a newer progs.src
// that starts with a directive, the file named by "#output" or "#pragma PROGS_DAT". Empty when the
// file cannot be read or names no output.
QString compilerSourceDeclaredOutput(const QString& sourcePath);
// The first file under `rootPaths` a profile can take, breadth first so the shallowest wins, names
// sorted within a folder. Version-control, build and SlopStudio folders are skipped (the Code file
// tree's rules), and at most `maxEntries` folder entries are read in all, so a huge tree costs a
// bounded walk. Meant for a worker thread; `cancelled` stops it early. Empty when none is found.
QString findCompilerProfileInput(const CompilerProfileDescriptor& profile, const QStringList& rootPaths, int maxEntries = 20000,
	const std::function<bool()>& cancelled = {});
QString compilerCommandLineText(const QString& program, const QStringList& arguments);
QString compilerCommandPlanText(const CompilerCommandPlan& plan);
CompilerCommandManifest compilerCommandManifestFromPlan(const CompilerCommandPlan& plan);
QJsonObject compilerCommandManifestJson(const CompilerCommandManifest& manifest);
// The staging block of a plan or manifest as `compiler plan --json` shows it.
QJsonObject compilerGameStagingJson(const CompilerGameStaging& staging);
QString compilerCommandManifestText(const CompilerCommandManifest& manifest);
bool saveCompilerCommandManifest(const CompilerCommandManifest& manifest, const QString& path, QString* error = nullptr);
bool loadCompilerCommandManifest(const QString& path, CompilerCommandManifest* manifest, QString* error = nullptr);

} // namespace slopstudio
