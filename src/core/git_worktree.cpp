#include "core/git_worktree.h"
#include "core/project_manifest.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QSaveFile>

#include <algorithm>

namespace slopstudio {

namespace {

constexpr int kMaximumGitOutputBytes = 4 * 1024 * 1024;
constexpr int kMaximumReportedChanges = 2000;
constexpr int kMaximumWorktrees = 128;

QString cleanPath(const QString& path)
{
	if (path.trimmed().isEmpty()) {
		return {};
	}
	return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool sameCleanPath(const QString& left, const QString& right)
{
	if (left.isEmpty() || right.isEmpty()) {
		return false;
	}
	const QString a = cleanPath(left);
	const QString b = cleanPath(right);
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
	return a.compare(b, Qt::CaseInsensitive) == 0;
#else
	return a == b;
#endif
}

QString unquoteGitPath(const QString& raw)
{
	if (raw.size() < 2 || !raw.startsWith(QLatin1Char('"')) || !raw.endsWith(QLatin1Char('"'))) {
		return raw;
	}
	QByteArray utf8;
	const QByteArray input = raw.mid(1, raw.size() - 2).toUtf8();
	utf8.reserve(input.size());
	for (qsizetype i = 0; i < input.size(); ++i) {
		const char ch = input.at(i);
		if (ch != '\\' || i + 1 >= input.size()) {
			utf8.append(ch);
			continue;
		}
		const char next = input.at(++i);
		if (next >= '0' && next <= '7') {
			int value = next - '0';
			for (int k = 0; k < 2 && i + 1 < input.size(); ++k) {
				const char digit = input.at(i + 1);
				if (digit < '0' || digit > '7') {
					break;
				}
				value = value * 8 + (digit - '0');
				++i;
			}
			utf8.append(static_cast<char>(value & 0xff));
			continue;
		}
		switch (next) {
		case 'a': utf8.append('\a'); break;
		case 'b': utf8.append('\b'); break;
		case 'f': utf8.append('\f'); break;
		case 'n': utf8.append('\n'); break;
		case 'r': utf8.append('\r'); break;
		case 't': utf8.append('\t'); break;
		case 'v': utf8.append('\v'); break;
		case '\\': utf8.append('\\'); break;
		case '"': utf8.append('"'); break;
		default: utf8.append(next); break;
		}
	}
	return QString::fromUtf8(utf8);
}

QString readTrimmedSmallFile(const QString& path)
{
	QFile file(path);
	if (!file.exists() || file.size() > 64 * 1024 || !file.open(QIODevice::ReadOnly)) {
		return {};
	}
	return QString::fromUtf8(file.readAll()).trimmed();
}

void parseHeadFile(const QString& gitDir, GitWorktreeInfo* info)
{
	const QString head = readTrimmedSmallFile(QDir(gitDir).filePath(QStringLiteral("HEAD")));
	if (head.isEmpty()) {
		return;
	}
	if (head.startsWith(QStringLiteral("ref:"))) {
		QString ref = head.mid(4).trimmed();
		const QString headsPrefix = QStringLiteral("refs/heads/");
		if (ref.startsWith(headsPrefix)) {
			info->branch = ref.mid(headsPrefix.size());
		} else {
			info->branch = ref;
		}
		info->detachedHead = false;
		// Try reading the ref file directly for a fast short SHA without spawning git.
		const QString directRef = readTrimmedSmallFile(QDir(gitDir).filePath(ref));
		const QString commonRef = directRef.isEmpty() && !info->commonDir.isEmpty()
			? readTrimmedSmallFile(QDir(info->commonDir).filePath(ref))
			: directRef;
		if (commonRef.size() >= 7 && commonRef.size() <= 64) {
			info->headCommit = commonRef.left(8);
		}
	} else if (head.size() >= 7) {
		info->detachedHead = true;
		info->headCommit = head.left(8);
	}
}

bool runGitCommand(const QString& repoRoot, const QStringList& args, int timeoutMs, QByteArray* stdoutBytes, QString* error)
{
	if (stdoutBytes) {
		stdoutBytes->clear();
	}
	if (error) {
		error->clear();
	}
	QProcess process;
	// Disable optional index locks so read-only queries never contend with an
	// active git operation or leave stale index.lock files behind.
	QStringList fullArgs {
		QStringLiteral("--no-optional-locks"),
		QStringLiteral("-C"),
		repoRoot,
		QStringLiteral("-c"),
		QStringLiteral("core.quotepath=false"),
	};
	fullArgs += args;
	process.start(QStringLiteral("git"), fullArgs);
	if (!process.waitForStarted(std::clamp(timeoutMs, 500, 10000))) {
		if (error) {
			*error = process.errorString();
		}
		return false;
	}
	if (!process.waitForFinished(std::clamp(timeoutMs, 500, 30000))) {
		process.kill();
		process.waitForFinished(1000);
		if (error) {
			*error = QCoreApplication::translate("SlopStudioGitWorktree", "Git timed out while inspecting the repository.");
		}
		return false;
	}
	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
		if (error) {
			const QString err = QString::fromUtf8(process.readAllStandardError()).trimmed();
			*error = err.isEmpty() ? QCoreApplication::translate("SlopStudioGitWorktree", "Git exited with code %1.").arg(process.exitCode()) : err;
		}
		return false;
	}
	QByteArray output = process.readAllStandardOutput();
	if (output.size() > kMaximumGitOutputBytes) {
		output.truncate(kMaximumGitOutputBytes);
	}
	if (stdoutBytes) {
		*stdoutBytes = std::move(output);
	}
	return true;
}

QString statusLabelForCodes(QChar indexCode, QChar worktreeCode)
{
	const QString pair = QString(indexCode) + QString(worktreeCode);
	if (pair == QLatin1String("??")) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Untracked");
	}
	if (pair == QLatin1String("!!") ) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Ignored");
	}
	if (indexCode == QLatin1Char('U') || worktreeCode == QLatin1Char('U')
		|| pair == QLatin1String("AA") || pair == QLatin1String("DD")) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Conflict");
	}
	const bool hasIndex = indexCode != QLatin1Char(' ') && indexCode != QLatin1Char('?');
	const bool hasWorktree = worktreeCode != QLatin1Char(' ') && worktreeCode != QLatin1Char('?');
	if (hasIndex && hasWorktree) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Staged + Modified");
	}
	if (indexCode == QLatin1Char('A')) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Staged (Added)");
	}
	if (indexCode == QLatin1Char('R')) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Staged (Renamed)");
	}
	if (indexCode == QLatin1Char('C')) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Staged (Copied)");
	}
	if (indexCode == QLatin1Char('D')) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Staged (Deleted)");
	}
	if (indexCode == QLatin1Char('M')) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Staged");
	}
	if (worktreeCode == QLatin1Char('D')) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Deleted");
	}
	if (worktreeCode == QLatin1Char('M')) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Modified");
	}
	return QCoreApplication::translate("SlopStudioGitWorktree", "Changed");
}

QVector<GitWorktreeEntry> parseWorktreeListPorcelain(const QByteArray& bytes, const QString& currentRoot, const QString& projectSubpath)
{
	QVector<GitWorktreeEntry> entries;
	const QString text = QString::fromUtf8(bytes);
	const QStringList lines = text.split(QLatin1Char('\n'));
	GitWorktreeEntry current;
	bool active = false;
	const auto flush = [&]() {
		if (!active || current.rootPath.isEmpty() || entries.size() >= kMaximumWorktrees) {
			active = false;
			current = {};
			return;
		}
		current.rootPath = cleanPath(current.rootPath);
		current.current = sameCleanPath(current.rootPath, currentRoot);
		current.projectPath = projectSubpath.isEmpty() ? current.rootPath : cleanPath(QDir(current.rootPath).filePath(projectSubpath));
		current.projectExists = !current.bare && QFileInfo(current.projectPath).isDir();
		entries.push_back(current);
		active = false;
		current = {};
	};
	for (QString line : lines) {
		if (line.endsWith(QLatin1Char('\r'))) {
			line.chop(1);
		}
		if (line.isEmpty()) {
			flush();
			continue;
		}
		if (line.startsWith(QStringLiteral("worktree "))) {
			flush();
			active = true;
			current.rootPath = line.mid(9).trimmed();
		} else if (!active) {
			continue;
		} else if (line.startsWith(QStringLiteral("HEAD "))) {
			const QString sha = line.mid(5).trimmed();
			current.headCommit = sha.left(8);
		} else if (line.startsWith(QStringLiteral("branch "))) {
			QString ref = line.mid(7).trimmed();
			const QString prefix = QStringLiteral("refs/heads/");
			current.branch = ref.startsWith(prefix) ? ref.mid(prefix.size()) : ref;
		} else if (line == QLatin1String("detached")) {
			current.detached = true;
		} else if (line == QLatin1String("bare")) {
			current.bare = true;
		} else if (line == QLatin1String("locked") || line.startsWith(QStringLiteral("locked "))) {
			current.locked = true;
		} else if (line == QLatin1String("prunable") || line.startsWith(QStringLiteral("prunable "))) {
			current.prunable = true;
		}
	}
	flush();
	return entries;
}

} // namespace

int GitWorktreeInfo::siblingWorktreeCount() const
{
	int count = 0;
	for (const GitWorktreeEntry& entry : worktrees) {
		if (!entry.current && !entry.bare && entry.projectExists) {
			++count;
		}
	}
	return count;
}

QString GitWorktreeInfo::branchDisplayName() const
{
	if (!branch.isEmpty()) {
		return branch;
	}
	if (detachedHead) {
		return headCommit.isEmpty()
			? QCoreApplication::translate("SlopStudioGitWorktree", "detached HEAD")
			: QCoreApplication::translate("SlopStudioGitWorktree", "detached @ %1").arg(headCommit);
	}
	return QCoreApplication::translate("SlopStudioGitWorktree", "HEAD");
}

QString findGitWorktreeRoot(const QString& startPath)
{
	if (startPath.trimmed().isEmpty()) {
		return {};
	}
	const QFileInfo startInfo(startPath);
	QDir dir(startInfo.isFile() ? startInfo.absolutePath() : startInfo.absoluteFilePath());
	if (!dir.exists()) {
		return {};
	}
	while (!dir.path().isEmpty()) {
		if (QFileInfo::exists(dir.filePath(QStringLiteral(".git")))) {
			return QDir::cleanPath(dir.absolutePath());
		}
		if (!dir.cdUp()) {
			break;
		}
	}
	return {};
}

GitWorktreeInfo inspectGitWorktreeLocal(const QString& projectPath)
{
	GitWorktreeInfo info;
	info.projectPath = cleanPath(projectPath);
	if (info.projectPath.isEmpty()) {
		return info;
	}
	info.repoRoot = findGitWorktreeRoot(info.projectPath);
	if (info.repoRoot.isEmpty()) {
		return info;
	}
	info.isGitRepository = true;
	if (!sameCleanPath(info.projectPath, info.repoRoot)) {
		QString relative = QDir(info.repoRoot).relativeFilePath(info.projectPath);
		relative.replace(QLatin1Char('\\'), QLatin1Char('/'));
		if (!relative.isEmpty() && relative != QLatin1String(".") && !relative.startsWith(QStringLiteral(".."))) {
			info.projectSubpath = relative;
		}
	}
	const QString dotGitPath = QDir(info.repoRoot).filePath(QStringLiteral(".git"));
	const QFileInfo dotGit(dotGitPath);
	QString gitDir;
	if (dotGit.isDir()) {
		gitDir = cleanPath(dotGitPath);
		info.commonDir = gitDir;
		info.isLinkedWorktree = false;
	} else if (dotGit.isFile()) {
		const QString content = readTrimmedSmallFile(dotGitPath);
		if (content.startsWith(QStringLiteral("gitdir:"))) {
			const QString raw = content.mid(7).trimmed();
			gitDir = QDir::isAbsolutePath(raw) ? cleanPath(raw) : cleanPath(QDir(info.repoRoot).absoluteFilePath(raw));
			const QString commonRel = readTrimmedSmallFile(QDir(gitDir).filePath(QStringLiteral("commondir")));
			if (!commonRel.isEmpty()) {
				info.commonDir = QDir::isAbsolutePath(commonRel) ? cleanPath(commonRel) : cleanPath(QDir(gitDir).absoluteFilePath(commonRel));
				info.isLinkedWorktree = true;
			} else {
				// Submodule or standalone gitfile without commondir.
				info.commonDir = gitDir;
				info.isLinkedWorktree = gitDir.contains(QStringLiteral("/worktrees/"), Qt::CaseInsensitive);
			}
		}
	}
	if (!gitDir.isEmpty()) {
		parseHeadFile(gitDir, &info);
	}
	return info;
}

GitWorktreeChange parseGitPorcelainStatusLine(const QString& line, const QString& repoRoot, const QString& projectPath)
{
	GitWorktreeChange change;
	if (line.size() < 4) {
		return change;
	}
	change.code = line.left(2);
	const QChar indexCode = change.code.at(0);
	const QChar worktreeCode = change.code.at(1);
	change.statusLabel = statusLabelForCodes(indexCode, worktreeCode);
	change.untracked = change.code == QLatin1String("??");
	change.conflict = indexCode == QLatin1Char('U') || worktreeCode == QLatin1Char('U')
		|| change.code == QLatin1String("AA") || change.code == QLatin1String("DD");
	change.staged = !change.untracked && !change.conflict && indexCode != QLatin1Char(' ') && indexCode != QLatin1Char('!');
	change.unstaged = !change.untracked && !change.conflict && worktreeCode != QLatin1Char(' ') && worktreeCode != QLatin1Char('!');

	QString path = line.mid(3);
	if (path.endsWith(QLatin1Char('\r'))) {
		path.chop(1);
	}
	const qsizetype renameArrow = path.indexOf(QStringLiteral(" -> "));
	if (renameArrow >= 0 && (indexCode == QLatin1Char('R') || indexCode == QLatin1Char('C') || worktreeCode == QLatin1Char('R'))) {
		path = path.mid(renameArrow + 4);
	}
	path = unquoteGitPath(path.trimmed());
	path.replace(QLatin1Char('\\'), QLatin1Char('/'));
	change.repoRelativePath = path;
	change.absolutePath = repoRoot.isEmpty() ? path : cleanPath(QDir(repoRoot).absoluteFilePath(path));
	change.displayPath = path;
	if (!projectPath.isEmpty() && !repoRoot.isEmpty() && !sameCleanPath(projectPath, repoRoot)) {
		QString relative = QDir(projectPath).relativeFilePath(change.absolutePath);
		relative.replace(QLatin1Char('\\'), QLatin1Char('/'));
		if (!relative.isEmpty() && !relative.startsWith(QStringLiteral(".."))) {
			change.displayPath = relative;
		}
	}
	return change;
}

GitWorktreeInfo inspectGitWorktree(const QString& projectPath, int timeoutMs)
{
	GitWorktreeInfo info = inspectGitWorktreeLocal(projectPath);
	if (!info.isGitRepository) {
		return info;
	}
	QByteArray statusOutput;
	QString error;
	QStringList statusArgs {QStringLiteral("status"), QStringLiteral("--porcelain=v1"), QStringLiteral("--untracked-files=normal")};
	if (!info.projectSubpath.isEmpty()) {
		statusArgs << QStringLiteral("--") << info.projectSubpath;
	}
	if (!runGitCommand(info.repoRoot, statusArgs, timeoutMs, &statusOutput, &error)) {
		info.error = error;
		return info;
	}
	info.gitExecutableAvailable = true;
	info.statusAvailable = true;
	const QStringList lines = QString::fromUtf8(statusOutput).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
	for (const QString& line : lines) {
		if (info.changes.size() >= kMaximumReportedChanges) {
			break;
		}
		const GitWorktreeChange change = parseGitPorcelainStatusLine(line, info.repoRoot, info.projectPath);
		if (change.repoRelativePath.isEmpty()) {
			continue;
		}
		if (change.staged) {
			++info.stagedCount;
		}
		if (change.unstaged) {
			++info.unstagedCount;
		}
		if (change.untracked) {
			++info.untrackedCount;
		}
		if (change.conflict) {
			++info.conflictCount;
		}
		info.changes.push_back(change);
	}

	QByteArray headOutput;
	if (info.headCommit.isEmpty() && runGitCommand(info.repoRoot, {QStringLiteral("rev-parse"), QStringLiteral("--short=8"), QStringLiteral("HEAD")}, timeoutMs, &headOutput, nullptr)) {
		const QString sha = QString::fromUtf8(headOutput).trimmed();
		if (!sha.isEmpty()) {
			info.headCommit = sha;
		}
	}

	QByteArray worktreeOutput;
	if (runGitCommand(info.repoRoot, {QStringLiteral("worktree"), QStringLiteral("list"), QStringLiteral("--porcelain")}, timeoutMs, &worktreeOutput, nullptr)) {
		info.worktrees = parseWorktreeListPorcelain(worktreeOutput, info.repoRoot, info.projectSubpath);
		for (const GitWorktreeEntry& entry : std::as_const(info.worktrees)) {
			if (entry.current) {
				if (info.headCommit.isEmpty() && !entry.headCommit.isEmpty()) {
					info.headCommit = entry.headCommit;
				}
				if (info.branch.isEmpty() && !entry.branch.isEmpty()) {
					info.branch = entry.branch;
				}
				break;
			}
		}
	}
	return info;
}

QString gitWorktreeSummaryText(const GitWorktreeInfo& info)
{
	if (!info.isGitRepository) {
		return QCoreApplication::translate("SlopStudioGitWorktree", "Not a Git repository");
	}
	const QString separator = QStringLiteral("  %1  ").arg(QChar(0x00b7));
	QStringList parts;
	QString head = info.branchDisplayName();
	if (info.isLinkedWorktree) {
		head = QCoreApplication::translate("SlopStudioGitWorktree", "%1 (linked worktree)").arg(head);
	}
	parts << head;
	if (!info.headCommit.isEmpty() && !info.detachedHead) {
		parts << info.headCommit;
	}
	if (!info.statusAvailable) {
		parts << QCoreApplication::translate("SlopStudioGitWorktree", "status unavailable");
	} else if (!info.isDirty()) {
		parts << QCoreApplication::translate("SlopStudioGitWorktree", "clean worktree");
	} else {
		parts << QCoreApplication::translate("SlopStudioGitWorktree", "%n uncommitted change(s)", nullptr, info.changeCount());
	}
	const int siblings = info.siblingWorktreeCount();
	if (siblings > 0) {
		parts << QCoreApplication::translate("SlopStudioGitWorktree", "%n other worktree(s)", nullptr, siblings);
	}
	return parts.join(separator);
}

QJsonObject gitWorktreeInfoJson(const GitWorktreeInfo& info)
{
	QJsonArray changes;
	for (const GitWorktreeChange& change : info.changes) {
		changes.append(QJsonObject {
			{QStringLiteral("code"), change.code},
			{QStringLiteral("status"), change.statusLabel},
			{QStringLiteral("path"), change.displayPath},
			{QStringLiteral("repoPath"), change.repoRelativePath},
			{QStringLiteral("staged"), change.staged},
			{QStringLiteral("unstaged"), change.unstaged},
			{QStringLiteral("untracked"), change.untracked},
			{QStringLiteral("conflict"), change.conflict},
		});
	}
	QJsonArray worktrees;
	for (const GitWorktreeEntry& entry : info.worktrees) {
		worktrees.append(QJsonObject {
			{QStringLiteral("rootPath"), QDir::toNativeSeparators(entry.rootPath)},
			{QStringLiteral("projectPath"), QDir::toNativeSeparators(entry.projectPath)},
			{QStringLiteral("branch"), entry.branch},
			{QStringLiteral("head"), entry.headCommit},
			{QStringLiteral("current"), entry.current},
			{QStringLiteral("bare"), entry.bare},
			{QStringLiteral("detached"), entry.detached},
			{QStringLiteral("locked"), entry.locked},
			{QStringLiteral("prunable"), entry.prunable},
			{QStringLiteral("projectExists"), entry.projectExists},
		});
	}
	return {
		{QStringLiteral("isGitRepository"), info.isGitRepository},
		{QStringLiteral("isLinkedWorktree"), info.isLinkedWorktree},
		{QStringLiteral("gitAvailable"), info.gitExecutableAvailable},
		{QStringLiteral("statusAvailable"), info.statusAvailable},
		{QStringLiteral("repoRoot"), info.repoRoot.isEmpty() ? QString() : QDir::toNativeSeparators(info.repoRoot)},
		{QStringLiteral("projectSubpath"), info.projectSubpath},
		{QStringLiteral("branch"), info.branch},
		{QStringLiteral("headCommit"), info.headCommit},
		{QStringLiteral("detachedHead"), info.detachedHead},
		{QStringLiteral("dirty"), info.isDirty()},
		{QStringLiteral("changeCount"), info.changeCount()},
		{QStringLiteral("stagedCount"), info.stagedCount},
		{QStringLiteral("unstagedCount"), info.unstagedCount},
		{QStringLiteral("untrackedCount"), info.untrackedCount},
		{QStringLiteral("conflictCount"), info.conflictCount},
		{QStringLiteral("changes"), changes},
		{QStringLiteral("worktrees"), worktrees},
		{QStringLiteral("summary"), gitWorktreeSummaryText(info)},
		{QStringLiteral("error"), info.error},
	};
}

QString projectMetadataGitignorePath(const QString& projectRootPath)
{
	const QString root = normalizedProjectRootPath(projectRootPath);
	if (root.isEmpty()) {
		return {};
	}
	return QDir(root).filePath(QStringLiteral("%1/.gitignore").arg(projectManifestDirectoryName()));
}

QByteArray defaultProjectMetadataGitignoreContent()
{
	return QByteArrayLiteral(
		"# SlopStudio local runtime, build and cache artifacts.\n"
		"# Keep project.json, releases/ and this .gitignore under version control.\n"
		"tmp/\n"
		"cache/\n"
		"builds/\n"
		"compiler-runs/\n"
		"dmap/\n"
		"map-backups/\n"
		"model-skins/\n"
		"ai-staged/\n"
		"*.lock\n"
		"*.tmp\n"
		"*.bak\n");
}

bool hasProjectMetadataGitignore(const QString& projectRootPath)
{
	const QString path = projectMetadataGitignorePath(projectRootPath);
	return !path.isEmpty() && QFileInfo(path).isFile();
}

bool ensureProjectMetadataGitignore(const QString& projectRootPath, bool* created, QString* error)
{
	if (created) {
		*created = false;
	}
	if (error) {
		error->clear();
	}
	const QString path = projectMetadataGitignorePath(projectRootPath);
	if (path.isEmpty()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioGitWorktree", "Project root path is empty.");
		}
		return false;
	}
	if (QFileInfo::exists(path)) {
		return true;
	}
	const QString dir = QFileInfo(path).absolutePath();
	if (!QDir().mkpath(dir)) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioGitWorktree", "Unable to create %1.").arg(QDir::toNativeSeparators(dir));
		}
		return false;
	}
	const QByteArray bytes = defaultProjectMetadataGitignoreContent();
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioGitWorktree", "Unable to write %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
		}
		return false;
	}
	if (created) {
		*created = true;
	}
	return true;
}

} // namespace slopstudio
