#pragma once

// Git repository and worktree inspection, plus clean-worktree hygiene for
// SlopStudio project metadata (.slopstudio/.gitignore).
//
// Everything here is read-only unless ensureProjectMetadataGitignore() is
// called explicitly. Discovery handles both normal repositories (.git
// directory) and linked Git worktrees (.git file pointing at a gitdir).
// When the git executable is unavailable or slow, local file checks still
// identify the repository root, linked worktree flag and current HEAD.

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace slopstudio {

struct GitWorktreeChange {
	// Two-character porcelain status code (index, worktree), e.g. "M ", " M", "??", "R ".
	QString code;
	// Human-readable localized status label (Modified, Staged, Untracked, Conflict...).
	QString statusLabel;
	// Path relative to the Git repository root, with '/' separators.
	QString repoRelativePath;
	// Path relative to the inspected project folder when inside it, else repoRelativePath.
	QString displayPath;
	// Absolute local path.
	QString absolutePath;
	bool staged = false;
	bool unstaged = false;
	bool untracked = false;
	bool conflict = false;
};

struct GitWorktreeEntry {
	QString rootPath;
	// Matching project folder inside this worktree when the project lives in a
	// subdirectory of the repository (equals rootPath when project == repo root).
	QString projectPath;
	QString headCommit;
	QString branch;
	bool current = false;
	bool bare = false;
	bool detached = false;
	bool locked = false;
	bool prunable = false;
	bool projectExists = false;
};

struct GitWorktreeInfo {
	bool isGitRepository = false;
	bool isLinkedWorktree = false;
	bool gitExecutableAvailable = false;
	bool statusAvailable = false;
	// Project path that was inspected (cleaned absolute path).
	QString projectPath;
	// Top-level directory of the active checkout/worktree.
	QString repoRoot;
	// Relative path of projectPath inside repoRoot, or empty when equal.
	QString projectSubpath;
	// Shared Git common directory (resolves linked worktrees to the same repo).
	QString commonDir;
	// Active branch name, or empty when detached.
	QString branch;
	// Short HEAD commit SHA (7-12 hex chars) when available.
	QString headCommit;
	bool detachedHead = false;
	// Changes scoped to projectPath (or the whole worktree when project == repoRoot).
	QVector<GitWorktreeChange> changes;
	int stagedCount = 0;
	int unstagedCount = 0;
	int untrackedCount = 0;
	int conflictCount = 0;
	// All worktrees belonging to this repository (when git is available).
	QVector<GitWorktreeEntry> worktrees;
	QString error;

	[[nodiscard]] bool isDirty() const { return !changes.isEmpty(); }
	[[nodiscard]] int changeCount() const { return static_cast<int>(changes.size()); }
	[[nodiscard]] int siblingWorktreeCount() const;
	[[nodiscard]] QString branchDisplayName() const;
};

// Walks upward from `startPath` looking for a `.git` directory or linked-worktree
// `.git` file. Returns the cleaned absolute root path, or empty when none exists.
QString findGitWorktreeRoot(const QString& startPath);

// Fast local-only inspection (no subprocess): fills isGitRepository,
// isLinkedWorktree, repoRoot, projectSubpath, commonDir, branch and detachedHead.
GitWorktreeInfo inspectGitWorktreeLocal(const QString& projectPath);

// Full bounded inspection (runs `git status --porcelain=v1` scoped to projectPath
// and `git worktree list --porcelain` when git is available). Safe to call on a
// worker thread; never mutates the repository or index (`--no-optional-locks`).
GitWorktreeInfo inspectGitWorktree(const QString& projectPath, int timeoutMs = 8000);

// Decodes one line of `git status --porcelain=v1` (including C-quoted paths and
// renames `old -> new`) into a structured change entry.
GitWorktreeChange parseGitPorcelainStatusLine(const QString& line, const QString& repoRoot, const QString& projectPath = QString());

// Single-line human-readable summary, e.g. "main (linked worktree) · clean"
// or "feature/a · 3 uncommitted changes".
QString gitWorktreeSummaryText(const GitWorktreeInfo& info);
QJsonObject gitWorktreeInfoJson(const GitWorktreeInfo& info);

// Clean-worktree hygiene for `.slopstudio/.gitignore`: ignores ephemeral
// studio caches, prepared builds, compiler runs, backups and lock files while
// keeping `project.json` and `releases/` trackable in version control.
QString projectMetadataGitignorePath(const QString& projectRootPath);
QByteArray defaultProjectMetadataGitignoreContent();
bool hasProjectMetadataGitignore(const QString& projectRootPath);
// Creates `.slopstudio/.gitignore` if missing; never overwrites an existing file.
// Returns true when the file already existed or was written cleanly.
bool ensureProjectMetadataGitignore(const QString& projectRootPath, bool* created = nullptr, QString* error = nullptr);

} // namespace slopstudio
