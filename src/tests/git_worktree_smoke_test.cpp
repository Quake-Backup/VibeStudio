#include "core/code_files.h"
#include "core/git_worktree.h"
#include "core/project_manifest.h"
#include "core/project_text_search.h"
#include "core/release_notes.h"
#include "core/release_plan.h"
#include "core/release_publish.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include <cstdlib>
#include <iostream>

using namespace slopstudio;

namespace {

int failures = 0;

bool expect(bool condition, const char* message, const QString& detail = {})
{
	if (!condition) {
		std::cerr << "FAIL: " << message;
		if (!detail.isEmpty()) {
			std::cerr << " (" << qUtf8Printable(detail) << ")";
		}
		std::cerr << '\n';
		++failures;
	}
	return condition;
}

bool writeText(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

bool runGit(const QString& cwd, const QStringList& args, QString* output = nullptr)
{
	QProcess process;
	process.setWorkingDirectory(cwd);
	process.start(QStringLiteral("git"), args);
	if (!process.waitForStarted(5000) || !process.waitForFinished(15000)) {
		return false;
	}
	if (output) {
		*output = QString::fromUtf8(process.readAllStandardOutput() + process.readAllStandardError());
	}
	return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return EXIT_FAILURE;
	}

	// Porcelain parser unit tests (independent of external git binary).
	{
		const QString root = QDir::cleanPath(temp.filePath(QStringLiteral("repo")));
		const QString proj = QDir::cleanPath(temp.filePath(QStringLiteral("repo/mod")));
		const auto modified = parseGitPorcelainStatusLine(QStringLiteral(" M mod/maps/a.map"), root, proj);
		expect(modified.unstaged && !modified.staged && !modified.untracked && modified.displayPath == QStringLiteral("maps/a.map"),
			"porcelain modified line trims project subpath", modified.displayPath);
		const auto renamed = parseGitPorcelainStatusLine(QStringLiteral("R  mod/old.cfg -> \"mod/dir/caf\\303\\251.cfg\""), root, proj);
		expect(renamed.staged && renamed.displayPath == QStringLiteral("dir/café.cfg"),
			"porcelain rename unquotes C-escaped UTF-8 paths", renamed.displayPath);
		const auto conflict = parseGitPorcelainStatusLine(QStringLiteral("UU mod/scripts/main.shader"), root, proj);
		expect(conflict.conflict && !conflict.staged && !conflict.unstaged, "porcelain conflict detected");
		const auto untracked = parseGitPorcelainStatusLine(QStringLiteral("?? mod/textures/new.tga"), root, proj);
		expect(untracked.untracked && untracked.displayPath == QStringLiteral("textures/new.tga"), "porcelain untracked detected");
	}

	// Congruent directory exclusion across Code files and Project Search.
	{
		const QString projectDir = temp.filePath(QStringLiteral("exclusions-mod"));
		QDir().mkpath(projectDir);
		ProjectManifest manifest = defaultProjectManifest(projectDir, QStringLiteral("Exclusions Mod"));
		manifest.outputFolder = QStringLiteral("custom_out");
		manifest.release.outputFolder = QStringLiteral("custom_releases");
		QString error;
		expect(saveProjectManifest(manifest, &error), "save exclusions manifest", error);
		expect(hasProjectMetadataGitignore(projectDir), "saveProjectManifest writes .slopstudio/.gitignore automatically");
		expect(writeText(QDir(projectDir).filePath(QStringLiteral("scripts/keep.cfg")), "target_token\n"), "write kept file");
		expect(writeText(QDir(projectDir).filePath(QStringLiteral("custom_out/gen.cfg")), "target_token\n"), "write output file");
		expect(writeText(QDir(projectDir).filePath(QStringLiteral("custom_releases/v1/rel.cfg")), "target_token\n"), "write release file");
		expect(writeText(QDir(projectDir).filePath(QStringLiteral("draft.sloppackage/scripts/draft.cfg")), "target_token\n"), "write draft file");

		CodeFilesRequest filesReq;
		filesReq.rootPath = projectDir;
		const CodeFilesResult files = listCodeFiles(filesReq);
		expect(files.files.size() == 1 && files.files.first().relativePath == QStringLiteral("scripts/keep.cfg"),
			"listCodeFiles skips manifest outputFolder, release.outputFolder and .sloppackage drafts",
			QString::number(files.files.size()));

		AssetTextSearchRequest searchReq;
		searchReq.rootPath = projectDir;
		searchReq.findText = QStringLiteral("target_token");
		const AssetTextSearchReport search = findReplaceProjectText(searchReq);
		expect(search.succeeded() && search.matchCount == 1 && search.filesWithMatches == 1,
			"findReplaceProjectText skips manifest outputFolder, release.outputFolder and .sloppackage drafts",
			QString::number(search.matchCount));
	}

	// Real Git repository & linked Git worktree tests (skip cleanly if git is absent).
	QString gitVersion;
	if (!runGit(temp.path(), {QStringLiteral("--version")}, &gitVersion)) {
		std::cout << "git binary unavailable; skipping live git worktree checks\n";
		return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	const QString mainRepo = QDir::cleanPath(temp.filePath(QStringLiteral("main-repo")));
	const QString projectInRepo = QDir(mainRepo).filePath(QStringLiteral("mod"));
	QDir().mkpath(projectInRepo);
	expect(runGit(mainRepo, {QStringLiteral("init")}), "git init");
	expect(runGit(mainRepo, {QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("dev@example.com")}), "git email");
	expect(runGit(mainRepo, {QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Dev")}), "git name");
	expect(writeText(QDir(mainRepo).filePath(QStringLiteral("unrelated.txt")), "outside\n"), "write repo root file");
	expect(writeText(QDir(projectInRepo).filePath(QStringLiteral("scripts/arena.cfg")), "echo hello\n"), "write project file");

	// Missing .slopstudio/.gitignore triggers worktree hygiene warning in Git repos.
	{
		ProjectManifest manifest = defaultProjectManifest(projectInRepo, QStringLiteral("Git Mod"));
		manifest.gameKey = QStringLiteral("quake3");
		QString error;
		expect(saveProjectManifest(manifest, &error), "save manifest in git repo", error);
		expect(hasProjectMetadataGitignore(projectInRepo), "metadata .gitignore created");
		const ProjectHealthSummary cleanHealth = buildProjectHealthSummary(manifest);
		bool hygieneOk = false;
		for (const ProjectHealthCheck& check : cleanHealth.checks) {
			if (check.id == QStringLiteral("worktree-hygiene") && check.state == OperationState::Completed) {
				hygieneOk = true;
			}
		}
		expect(hygieneOk, "project health reports clean worktree hygiene when .slopstudio/.gitignore exists");

		// Removing .slopstudio/.gitignore turns the hygiene check into a warning.
		QFile::remove(projectMetadataGitignorePath(projectInRepo));
		const ProjectHealthSummary missingHealth = buildProjectHealthSummary(manifest);
		bool hygieneWarn = false;
		for (const ProjectHealthCheck& check : missingHealth.checks) {
			if (check.id == QStringLiteral("worktree-hygiene") && check.state == OperationState::Warning) {
				hygieneWarn = true;
			}
		}
		expect(hygieneWarn, "project health warns when .slopstudio/.gitignore is missing inside a Git repo");
		bool created = false;
		expect(ensureProjectMetadataGitignore(projectInRepo, &created) && created, "ensureProjectMetadataGitignore recreates .gitignore");
		// Existing custom .gitignore is never overwritten.
		expect(writeText(projectMetadataGitignorePath(projectInRepo), "# custom\ntmp/\n"), "write custom .gitignore");
		created = true;
		expect(ensureProjectMetadataGitignore(projectInRepo, &created) && !created, "ensureProjectMetadataGitignore preserves existing file");
		// Restore default so runtime dirs below stay ignored.
		QFile::remove(projectMetadataGitignorePath(projectInRepo));
		expect(ensureProjectMetadataGitignore(projectInRepo), "restore default metadata .gitignore");
	}

	expect(runGit(mainRepo, {QStringLiteral("add"), QStringLiteral(".")}), "git add initial files");
	expect(runGit(mainRepo, {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("Initial commit")}), "git initial commit");

	// Ephemeral runtime artifacts inside .slopstudio/ keep the worktree clean!
	expect(writeText(QDir(projectInRepo).filePath(QStringLiteral(".slopstudio/tmp/scratch.bin")), "tmp"), "write tmp artifact");
	expect(writeText(QDir(projectInRepo).filePath(QStringLiteral(".slopstudio/builds/run1/build.log")), "log"), "write builds artifact");
	expect(writeText(QDir(projectInRepo).filePath(QStringLiteral(".slopstudio/compiler-runs/last.json")), "{}"), "write compiler-run artifact");
	expect(writeText(QDir(projectInRepo).filePath(QStringLiteral(".slopstudio/map-backups/old.map")), "//"), "write backup artifact");
	// An unrelated edit outside mod/ must not mark the mod project dirty!
	expect(writeText(QDir(mainRepo).filePath(QStringLiteral("unrelated.txt")), "changed outside\n"), "edit file outside project subpath");

	const GitWorktreeInfo mainInfo = inspectGitWorktree(projectInRepo);
	expect(mainInfo.isGitRepository && !mainInfo.isLinkedWorktree && mainInfo.statusAvailable && !mainInfo.isDirty(),
		"main repo project stays clean despite ephemeral .slopstudio artifacts and outside edits",
		gitWorktreeSummaryText(mainInfo));
	expect(!mainInfo.headCommit.isEmpty(), "headCommit resolved", mainInfo.headCommit);

	// Linked Git worktree discovery and release dirty-worktree advisory + provenance.
	const QString linkedRepo = QDir::cleanPath(temp.filePath(QStringLiteral("linked-wt")));
	expect(runGit(mainRepo, {QStringLiteral("worktree"), QStringLiteral("add"), QStringLiteral("-b"), QStringLiteral("feature/wt-check"), linkedRepo}),
		"git worktree add");
	const QString projectInLinked = QDir(linkedRepo).filePath(QStringLiteral("mod"));
	const GitWorktreeInfo linkedLocal = inspectGitWorktreeLocal(projectInLinked);
	expect(linkedLocal.isGitRepository && linkedLocal.isLinkedWorktree && linkedLocal.branch == QStringLiteral("feature/wt-check"),
		"local inspection detects linked worktree and branch", linkedLocal.branch);

	// Modify a file inside the linked worktree's project folder.
	expect(writeText(QDir(projectInLinked).filePath(QStringLiteral("scripts/arena.cfg")), "echo modified\n"), "modify file in linked worktree");
	const GitWorktreeInfo linkedInfo = inspectGitWorktree(projectInLinked);
	expect(linkedInfo.isGitRepository && linkedInfo.isLinkedWorktree && linkedInfo.statusAvailable && linkedInfo.isDirty()
			&& linkedInfo.changeCount() == 1 && linkedInfo.siblingWorktreeCount() == 1,
		"linked worktree inspection reports project-scoped dirty file and sibling worktree",
		gitWorktreeSummaryText(linkedInfo));
	expect(linkedInfo.changes.first().displayPath == QStringLiteral("scripts/arena.cfg") && linkedInfo.changes.first().unstaged,
		"change reports project-relative path", linkedInfo.changes.first().displayPath);

	// Release planning from dirty linked worktree adds non-blocking advisory and records Git provenance.
	{
		ProjectManifest manifest;
		expect(loadProjectManifest(projectInLinked, &manifest), "load manifest from linked worktree");
		ReleaseRequest request;
		request.manifest = manifest;
		request.gameKey = QStringLiteral("quake3");
		request.scope = ReleaseScope::Project;
		request.release = effectiveProjectReleaseSettings(manifest, request.gameKey);
		const ReleasePlan plan = planRelease(request);
		bool hasDirtyAdvisory = false;
		for (const ReleaseProblem& problem : plan.problems) {
			if (problem.kind == QStringLiteral("dirty-worktree") && !problem.blocking) {
				hasDirtyAdvisory = true;
			}
		}
		expect(plan.canPublish() && hasDirtyAdvisory && plan.gitDirty && plan.gitBranch == QStringLiteral("feature/wt-check") && !plan.gitCommit.isEmpty(),
			"dirty worktree emits non-blocking advisory and populates git provenance");
		const QJsonObject planJson = releasePlanJson(plan);
		expect(planJson.value(QStringLiteral("git")).toObject().value(QStringLiteral("dirty")).toBool(),
			"releasePlanJson includes git provenance");

		ReleasePublishRequest publish;
		publish.plan = plan;
		publish.projectRoot = projectInLinked;
		publish.outputDirectory = QDir(temp.path()).filePath(QStringLiteral("release-out"));
		publish.writeArchive = false;
		const ReleasePublishResult published = publishRelease(publish);
		expect(published.succeeded, "release publishes cleanly despite advisory", published.error);
		const QVector<ReleaseRecord> records = listReleaseRecords(projectInLinked);
		expect(records.size() == 1 && records.first().gitBranch == QStringLiteral("feature/wt-check")
				&& records.first().gitCommit == plan.gitCommit && records.first().gitDirty,
			"published release record persists git branch, commit and dirty state");
	}

	// Clean up linked worktree registration before temp dir removal.
	runGit(mainRepo, {QStringLiteral("worktree"), QStringLiteral("remove"), QStringLiteral("--force"), linkedRepo});

	if (failures > 0) {
		std::cerr << failures << " failure(s)\n";
		return EXIT_FAILURE;
	}
	std::cout << "git worktree smoke passed\n";
	return EXIT_SUCCESS;
}
