#pragma once

#include "core/ai_workflows.h"
#include "core/operation_state.h"
#include "core/package_archive.h"

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace slopstudio {

struct AdvancedStudioIssue {
	QString severity = QStringLiteral("warning");
	QString code;
	QString message;
	QString objectId;
	int line = 0;
};

struct ShaderStage {
	int id = -1;
	QString shaderName;
	int startLine = 0;
	int endLine = 0;
	QString mapDirective;
	QString blendFunc;
	QString rgbGen;
	QString alphaGen;
	QString tcMod;
	QStringList directives;
	QStringList textureReferences;
	QString rawText;
	bool selected = false;
};

struct ShaderDefinition {
	int id = -1;
	QString name;
	int startLine = 0;
	int endLine = 0;
	QStringList directives;
	QVector<ShaderStage> stages;
	QStringList textureReferences;
	QString rawText;
	bool selected = false;
};

struct ShaderDocument {
	QString sourcePath;
	QString originalText;
	QVector<ShaderDefinition> shaders;
	QVector<AdvancedStudioIssue> issues;
	QString editState = QStringLiteral("clean");
};

struct ShaderReferenceValidation {
	QString textureReference;
	QStringList candidatePaths;
	bool found = false;
	QString foundInPackage;
};

struct ShaderSaveReport {
	QString sourcePath;
	QString outputPath;
	bool dryRun = false;
	bool written = false;
	QString editState;
	QStringList summaryLines;
	QStringList warnings;
	QStringList errors;

	[[nodiscard]] bool succeeded() const;
};

struct SpriteFramePlan {
	int index = 0;
	QString frameId;
	QString rotationId;
	QString lumpName;
	QString sourcePath;
	QString virtualPath;
	QString paletteAction;
};

struct SpriteWorkflowRequest {
	QString engineFamily = QStringLiteral("doom");
	QString spriteName;
	int frameCount = 1;
	int rotations = 1;
	QString paletteId = QStringLiteral("generic");
	QString outputPackageRoot = QStringLiteral("sprites");
	QStringList sourceFramePaths;
	bool stageForPackage = true;
};

struct SpriteWorkflowPlan {
	QString engineFamily;
	QString spriteName;
	QString paletteId;
	QString outputPackageRoot;
	QVector<SpriteFramePlan> frames;
	QStringList palettePreviewLines;
	QStringList sequenceLines;
	QStringList stagingLines;
	QStringList warnings;
	OperationState state = OperationState::Completed;
};

struct CodeSourceFile {
	QString filePath;
	QString relativePath;
	QString languageId;
	qint64 bytes = 0;
	int lineCount = 0;
	bool fromBuffer = false;
};

struct CodeSymbol {
	QString name;
	// A stable id, never shown as it is (codeSymbolKindLabel gives the words):
	// function, builtin, prototype, declaration, field, member, global,
	// constant, macro, frame, type, namespace, object, event, shader,
	// entity class, base class, class, sound, map, editor number, menu,
	// menu item, window, alias, cvar, script, bot.
	QString kind;
	QString filePath;
	QString relativePath;
	int line = 0;
	int column = 0;
	// The declaration as written, on one line: "void(entity targ) ai_face",
	// "#define MAX_CLIENTS 64", "actor PlasmaZombie : ZombieMan 3004".
	QString signature;
	// The comment just above the declaration (or after it on its line), or the
	// QUAKED comment of a QuakeC spawn function, without comment markers.
	QString documentation;
	// What holds it: a member's struct, a constant's enum, a menu item's menu,
	// a method's object, an editor number's class.
	QString container;
	// A QuakeC builtin's number (`= #23`); 0 for everything else.
	int builtinNumber = 0;
};

struct LanguageServiceHook {
	QString languageId;
	QString displayName;
	QStringList extensions;
	QStringList capabilities;
	QString serverCommand;
	bool available = false;
	QString status;
};

struct CodeDiagnostic {
	QString severity = QStringLiteral("info");
	QString message;
	QString filePath;
	QString relativePath;
	int line = 0;
	int column = 0;
	// What found it, a stable id: "check" (the editor's text check, as the
	// Problems list and `code check` run it), "task" (a TODO, FIXME or XXX in
	// a comment) or "read" (the file could not be indexed).
	QString source;
};

// A file that builds or drives the project's code, found while indexing: a
// QuakeC progs.src, a Makefile, CMakeLists.txt, meson.build, an ACS script, a
// Quake III .q3asm list.
struct CodeBuildEntryPoint {
	QString filePath;
	QString relativePath;
	// progs-src, makefile, cmake, meson, acs, q3asm.
	QString kind;
};

struct CodeSourceBuffer {
	QString filePath;
	QString text;
	// An unavailable live buffer suppresses its stale saved counterpart.
	QString error;
};

// What one saved file gave a scan, kept so the next scan of the same root can
// reuse it without reading the file again while its size and modification
// time are unchanged. Files read from an editor snapshot, files that could not
// be read and files cut short by a limit are not kept.
struct CodeIndexedFile {
	QString filePath;
	// On disk when it was read: bytes, and milliseconds since the epoch (UTC).
	qint64 size = -1;
	qint64 modifiedMs = 0;
	CodeSourceFile file;
	// The file's symbols (the scan's own query applied) and every finding,
	// before the scan's overall limits.
	QVector<CodeSymbol> symbols;
	QVector<CodeDiagnostic> diagnostics;
	// Its symbols were cut short (a line past the scanner's length limit, or
	// more than the scan's symbol limit): the index is partial.
	bool partial = false;
};

// The per-file results of one scan. A later scan reuses them only for the same
// root read with the same extensions, symbol query and file and symbol limits
// (`settingsKey`).
struct CodeWorkspaceIndexCache {
	QString rootPath;
	QString settingsKey;
	QVector<CodeIndexedFile> files;
};

struct CodeWorkspaceIndexRequest {
	QString rootPath;
	QStringList extensions;
	QString symbolQuery;
	// The previous scan's results (CodeWorkspaceIndex::cache). A saved file
	// whose size and modification time match its entry is not read again; a
	// changed or new file is, a deleted one drops out, and an editor snapshot
	// still takes precedence over both. A file modified within two seconds of
	// the scan that read it is never kept for reuse, so an edit in the same
	// clock tick as that read (or on a FAT drive's two-second clock) is never
	// missed.
	CodeWorkspaceIndexCache previous;
	int maxFiles = 4096;
	int maxEntries = 100000;
	qint64 maxFileBytes = 4ll * 1024 * 1024;
	qint64 maxTotalBytes = 64ll * 1024 * 1024;
	int maxSymbols = 20000;
	int maxDiagnostics = 10000;
	// How many folder levels below the root are read: 0 reads only the root's
	// own files (a loose file's siblings), -1 every level.
	int maxDepth = -1;
	// Immutable editor snapshots override the matching saved files. Paths
	// must stay inside the root; untitled documents do not join the index.
	QVector<CodeSourceBuffer> buffers;
	std::function<bool()> isCancelled;
	std::function<void(int files, int symbols)> progress;
};

struct CodeWorkspaceIndex {
	QString rootPath;
	bool complete = true;
	bool cancelled = false;
	int filesSkipped = 0;
	int entriesVisited = 0;
	// The source the index holds, in bytes: files read, files reused from the
	// previous scan and editor snapshots (counted against maxTotalBytes alike,
	// so an incremental scan indexes exactly what a full one would).
	qint64 bytesRead = 0;
	// Of those, what this scan actually read from disk, and how many saved
	// files it took from the previous scan unread.
	qint64 bytesReadFromDisk = 0;
	int filesReused = 0;
	// What this scan gives the next scan of the same root to reuse.
	CodeWorkspaceIndexCache cache;
	QVector<CodeSourceFile> files;
	QVector<CodeSymbol> symbols;
	QVector<LanguageServiceHook> languageHooks;
	QVector<CodeDiagnostic> diagnostics;
	QStringList treeLines;
	QVector<CodeBuildEntryPoint> buildEntryPoints;
	// The build entry points as lines ("progs/progs.src: QuakeC progs.src").
	QStringList buildTaskLines;
	// Kept for the JSON shape; the index no longer invents launch advice.
	// Launch profiles live in the Build page and `launch profiles`.
	QStringList launchProfileLines;
	QStringList warnings;
	OperationState state = OperationState::Completed;
};

struct ExtensionGeneratedFile {
	QString virtualPath;
	QString sourceDescription;
	QString summary;
	bool staged = true;
};

struct ExtensionCommandDescriptor {
	QString id;
	QString displayName;
	QString description;
	QString program;
	QStringList arguments;
	QString workingDirectory;
	QStringList capabilities;
	QVector<ExtensionGeneratedFile> generatedFiles;
	bool requiresApproval = true;
};

struct ExtensionManifest {
	static constexpr int kSchemaVersion = 1;

	int schemaVersion = kSchemaVersion;
	QString manifestPath;
	QString rootPath;
	QString id;
	QString displayName;
	QString version;
	QString description;
	QString trustLevel = QStringLiteral("workspace");
	QString sandboxModel = QStringLiteral("command-plan");
	QStringList capabilities;
	QVector<ExtensionCommandDescriptor> commands;
	QStringList warnings;
};

struct ExtensionDiscoveryResult {
	QStringList searchRoots;
	QVector<ExtensionManifest> manifests;
	QStringList warnings;
	OperationState state = OperationState::Completed;
};

struct ExtensionCommandPlan {
	ExtensionManifest manifest;
	ExtensionCommandDescriptor command;
	QString program;
	QStringList arguments;
	QString workingDirectory;
	bool dryRun = true;
	bool executionAllowed = false;
	OperationState state = OperationState::Warning;
	QStringList warnings;
	QStringList stagingLines;
};

struct ExtensionCommandResult {
	ExtensionCommandPlan plan;
	bool started = false;
	bool dryRun = true;
	int exitCode = -1;
	QString stdoutText;
	QString stderrText;
	QString error;
	OperationState state = OperationState::Warning;
	QDateTime finishedUtc;
};

QStringList advancedStudioCapabilityLines();

ShaderDocument parseShaderScriptText(const QString& text, const QString& sourcePath = QString());
bool loadShaderScript(const QString& path, ShaderDocument* document, QString* error = nullptr);
bool setShaderStageDirective(ShaderDocument* document, const QString& shaderName, int stageIndex, const QString& directive, const QString& value, QString* error = nullptr);
QString shaderDocumentText(const ShaderDocument& document);
QStringList shaderGraphLines(const ShaderDocument& document);
QStringList shaderStagePreviewLines(const ShaderDocument& document, const QString& shaderName = QString(), int stageIndex = -1);
QVector<ShaderReferenceValidation> validateShaderReferences(const ShaderDocument& document, const QStringList& mountedPackagePaths, QStringList* warnings = nullptr);
QStringList shaderReferenceValidationLines(const QVector<ShaderReferenceValidation>& validation, const QStringList& warnings = {});
ShaderSaveReport saveShaderScriptAs(const ShaderDocument& document, const QString& outputPath, bool dryRun = false, bool overwriteExisting = false);
QString shaderDocumentReportText(const ShaderDocument& document, const QVector<ShaderReferenceValidation>& validation = {}, const QStringList& validationWarnings = {});
QString shaderSaveReportText(const ShaderSaveReport& report);

SpriteWorkflowPlan buildSpriteWorkflowPlan(const SpriteWorkflowRequest& request);
QString spriteWorkflowPlanText(const SpriteWorkflowPlan& plan);

QVector<LanguageServiceHook> defaultLanguageServiceHooks();
CodeWorkspaceIndex indexCodeWorkspace(const CodeWorkspaceIndexRequest& request);
// The symbols of one file's text, in line order, read from tokens so that
// comments, strings and function bodies never yield one: QuakeC functions,
// builtins, prototypes, fields, globals, constants and $frame macros; C
// macros, types, members, enum constants, globals, prototypes and functions;
// shader names; entity classes in .def and .fgd files; DECORATE and ZScript
// classes, SNDINFO sounds and MAPINFO maps; Quake III menus; config aliases
// and cvars; ACS scripts; Doom 3 script objects and GUI windows. Used by the
// code editor's outline, Go to Symbol, completion and Go to Definition.
QVector<CodeSymbol> codeSymbolsInText(const QString& filePath, const QString& text);
// A symbol kind in words, translated, for lists, tooltips and screen readers.
QString codeSymbolKindLabel(const QString& kind);
// How surely a kind is where a name is defined, lowest first: 0 a definition
// (function body, shader, class, macro...), 1 a builtin, 2 a type, 3 a field
// or global, 4 an entity class, 5 a base class, 6 a prototype or declaration.
int codeSymbolDefinitionRank(const QString& kind);
// The symbols in that order, keeping their order within a rank. `bestCount`
// receives how many share the best rank: when it is one, Go to Definition can
// go straight there.
QVector<CodeSymbol> rankedCodeDefinitions(QVector<CodeSymbol> symbols, int* bestCount = nullptr);
// The checks the Code page's Problems list runs on a document, the same ones
// `code check` runs (unterminated strings, unbalanced braces, unknown shader
// directives, malformed key/value pairs; comments and literals skipped), with
// TODO, FIXME and XXX in comments added as "task" findings when asked.
QVector<CodeDiagnostic> codeTextDiagnostics(const QString& rootPath, const QString& filePath, const QString& text, bool taskMarkers = false);
// A build entry point's kind (CodeBuildEntryPoint::kind) in words, translated.
QString codeBuildEntryPointLabel(const QString& kind);
// What a place in a source file's text is, as the script tokenizer reads the
// file's language (its path's suffix or lump name): code, a comment, or a
// string (a quoted literal, a QuakeC vector or C character, an #include path).
// Text of no language the scanner knows is all code. For reference lists and
// rename, which leave comments and strings alone unless asked.
enum class CodeTextRegion { Code, Comment, String };
// The region of each offset into `text`, in the order the offsets are given.
QVector<CodeTextRegion> codeTextRegions(const QString& filePath, const QString& text, const QVector<qsizetype>& offsets);
QString codeWorkspaceIndexText(const CodeWorkspaceIndex& index);

QStringList extensionTrustModelLines();
bool loadExtensionManifest(const QString& manifestPath, ExtensionManifest* manifest, QString* error = nullptr);
ExtensionDiscoveryResult discoverExtensions(const QStringList& searchRoots);
ExtensionCommandPlan buildExtensionCommandPlan(const ExtensionManifest& manifest, const QString& commandId, const QStringList& extraArguments = {}, bool dryRun = true, bool allowExecution = false);
ExtensionCommandResult runExtensionCommand(const ExtensionCommandPlan& plan, int timeoutMs = 30000);
QString extensionManifestText(const ExtensionManifest& manifest);
QString extensionDiscoveryText(const ExtensionDiscoveryResult& result);
QString extensionCommandPlanText(const ExtensionCommandPlan& plan);
QString extensionCommandResultText(const ExtensionCommandResult& result);

AiWorkflowResult promptToShaderScaffoldAiExperiment(const QString& prompt, const AiAutomationPreferences& preferences, const QString& providerId = QString(), const QString& modelId = QString());
AiWorkflowResult promptToEntityDefinitionAiExperiment(const QString& prompt, const AiAutomationPreferences& preferences, const QString& providerId = QString(), const QString& modelId = QString());
AiWorkflowResult promptToPackageValidationPlanAiExperiment(const QString& prompt, const QString& packagePath, const AiAutomationPreferences& preferences, const QString& providerId = QString(), const QString& modelId = QString());
AiWorkflowResult promptToBatchConversionRecipeAiExperiment(const QString& prompt, const AiAutomationPreferences& preferences, const QString& providerId = QString(), const QString& modelId = QString());
QString aiProposalReviewSurfaceText(const AiWorkflowResult& result);

} // namespace slopstudio
