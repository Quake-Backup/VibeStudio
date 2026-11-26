#include "app/code_index_worker.h"
#include "core/text_document.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>

#include <iostream>
#include <filesystem>

using namespace slopstudio;
namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) { std::cerr << message << '\n'; }
	return condition;
}

bool write(const QString& path, const QByteArray& bytes)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

bool contains(const CodeWorkspaceIndex& index, const QString& name)
{
	for (const auto& symbol : index.symbols) { if (symbol.name == name) { return true; } }
	return false;
}

bool wait(CodeIndexWorker& worker)
{
	QEventLoop loop;
	QTimer poll, timeout;
	timeout.setSingleShot(true);
	QObject::connect(&poll, &QTimer::timeout, &loop, [&]() { if (!worker.busy()) { loop.quit(); } });
	QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
	poll.start(5);
	timeout.start(15000);
	if (worker.busy()) { loop.exec(); }
	return !worker.busy();
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) { return 1; }
	bool ok = true;
	const QString root = temp.filePath(QStringLiteral("project"));
	const QString first = QDir(root).filePath(QStringLiteral("source.qc"));
	ok &= expect(write(first, "  void() saved_name = {\r\n};\r\n"), "write source fixture");
	for (const QString& folder : {QStringLiteral(".agents/tmp/deep"), QStringLiteral("builddir-debug/nested"), QStringLiteral("external/vendor"), QStringLiteral("node_modules/deep")}) {
		ok &= expect(write(QDir(root).filePath(folder + QStringLiteral("/hidden.qc")), "void() hidden_symbol = {\n};\n"), "write excluded source fixture");
	}
	TextFileDocument utf16 = decodeTextFile(QByteArray::fromHex("fffe"));
	QByteArray encoded;
	ok &= expect(encodeTextFile(utf16, QStringLiteral("void() unicode_source = {\n};\n"), &encoded), "encode UTF-16 fixture");
	ok &= expect(write(QDir(root).filePath(QStringLiteral("unicode.qc")), encoded), "write UTF-16 fixture");
	CodeWorkspaceIndexRequest request;
	request.rootPath = root;
	auto index = indexCodeWorkspace(request);
	ok &= expect(index.complete && index.files.size() == 2 && contains(index, QStringLiteral("unicode_source")) && !contains(index, QStringLiteral("hidden_symbol")), "index supported Unicode and prune whole generated subtrees");
	for (const auto& symbol : index.symbols) {
		if (symbol.name == QStringLiteral("saved_name")) { ok &= expect(symbol.column == 10, "definition columns must include source indentation"); }
	}
	const QString linked = QDir(root).filePath(QStringLiteral("linked.qc"));
	std::error_code linkError;
	const auto fsPath = [](const QString& path) {
#ifdef Q_OS_WIN
		return std::filesystem::path(path.toStdWString());
#else
		return std::filesystem::path(path.toUtf8().constData());
#endif
	};
	std::filesystem::create_symlink(fsPath(first), fsPath(linked), linkError);
	if (!linkError) {
		index = indexCodeWorkspace(request);
		ok &= expect(index.complete && index.files.size() == 2, "linked source files are excluded from the scan");
		ok &= expect(QFile::remove(linked), "remove only the test link before temporary-directory cleanup");
	} else { std::cout << "Symlink fixture unavailable on this host.\n"; }
	request.buffers = {{first, QStringLiteral("\nvoid() live_name = {\n};\n"), {}}};
	index = indexCodeWorkspace(request);
	ok &= expect(index.complete && contains(index, QStringLiteral("live_name")) && !contains(index, QStringLiteral("saved_name")), "editor snapshots replace disk definitions");
	bool fromBuffer = false;
	for (const auto& file : index.files) { fromBuffer |= file.fromBuffer; }
	ok &= expect(fromBuffer, "report source provenance for editor snapshots");
	ok &= expect(QFile::remove(first), "delete saved source while keeping the editor snapshot");
	index = indexCodeWorkspace(request);
	ok &= expect(contains(index, QStringLiteral("live_name")), "deleted open files retain their live definitions");
	ok &= expect(write(first, "void() saved_name = {\n};\n"), "restore source fixture");
	request.buffers = {{first, {}, QStringLiteral("Snapshot unavailable")}};
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && index.filesSkipped == 1 && !contains(index, QStringLiteral("saved_name")), "unavailable live snapshots must suppress stale disk symbols");
	request.buffers = {{temp.filePath(QStringLiteral("outside.qc")), QStringLiteral("void() outside = {\n};\n"), {}}};
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && !contains(index, QStringLiteral("outside")), "buffer paths cannot escape the source root");
	request.buffers.clear();
	request.maxFiles = 1;
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && index.files.size() == 1, "candidate file bounds produce an explicit partial index");
	request.maxFiles = 4096;
	request.maxFileBytes = 8;
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && index.files.isEmpty() && index.filesSkipped == 2, "oversized files are bounded and explained");
	request.maxFileBytes = textDocumentByteLimit;
	request.maxTotalBytes = 40;
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && index.bytesRead <= 40, "total read budget is enforced");
	request.maxTotalBytes = 64ll * 1024 * 1024;
	request.maxEntries = 1;
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && index.entriesVisited <= 2, "directory visits are bounded");
	request.maxEntries = 100000;
	request.maxSymbols = 1;
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && index.symbols.size() <= 1, "symbol output is bounded");
	request.maxSymbols = 20000;
	request.isCancelled = []() { return true; };
	index = indexCodeWorkspace(request);
	ok &= expect(index.cancelled && !index.complete && index.files.isEmpty(), "pre-cancelled scans do not read source files");
	bool stop = false;
	request.isCancelled = [&]() { return stop; };
	request.progress = [&](int, int) { stop = true; };
	index = indexCodeWorkspace(request);
	ok &= expect(index.cancelled && index.files.size() == 1, "cancellation between files retains only explicitly partial results");
	request.isCancelled = {};
	request.progress = {};
	ok &= expect(write(QDir(root).filePath(QStringLiteral("invalid.qc")), QByteArray::fromHex("fffe00")), "write malformed Unicode");
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete && index.filesSkipped == 1 && !index.diagnostics.isEmpty(), "invalid Unicode must be reported rather than decoded lossily");
	ok &= expect(QFile::remove(QDir(root).filePath(QStringLiteral("invalid.qc"))), "remove invalid test fixture");
	ok &= expect(write(QDir(root).filePath(QStringLiteral("long.qc")), QByteArray(100000, 'a') + "() {\n}\n"), "write pathological source line");
	index = indexCodeWorkspace(request);
	ok &= expect(!index.complete, "pathological long lines are bounded and reported");
	ok &= expect(QFile::remove(QDir(root).filePath(QStringLiteral("long.qc"))), "remove pathological test fixture");
	// A loose file's index reads only its own folder (maxDepth 0).
	const QString nested = QDir(root).filePath(QStringLiteral("nested/deep.qc"));
	ok &= expect(write(nested, "void() nested_symbol = {\n};\n"), "write nested source fixture");
	request.maxDepth = 0;
	index = indexCodeWorkspace(request);
	ok &= expect(!contains(index, QStringLiteral("nested_symbol")) && contains(index, QStringLiteral("saved_name")), "maxDepth 0 reads only the root's own files");
	request.maxDepth = -1;
	index = indexCodeWorkspace(request);
	ok &= expect(contains(index, QStringLiteral("nested_symbol")), "every folder level is read by default");
	ok &= expect(QFile::remove(nested), "remove nested source fixture");
	// The index runs the editor's checks: a brace in a string is no problem,
	// and a TODO in a comment is a task marker.
	const QString strings = QDir(root).filePath(QStringLiteral("strings.qc"));
	ok &= expect(write(strings, "void() braces = {\n\tbprint(\"{\");\n\t// TODO later\n};\n"), "write string-brace fixture");
	// ZDoom lumps without an extension are indexed too.
	const QString decorate = QDir(root).filePath(QStringLiteral("DECORATE"));
	ok &= expect(write(decorate, "actor FireImp : DoomImp 30001\n{\n}\n"), "write DECORATE fixture");
	index = indexCodeWorkspace(request);
	bool braceProblem = false;
	bool taskMarker = false;
	for (const auto& diagnostic : index.diagnostics) {
		if (!diagnostic.filePath.endsWith(QStringLiteral("strings.qc"))) { continue; }
		braceProblem |= diagnostic.source == QStringLiteral("check");
		taskMarker |= diagnostic.source == QStringLiteral("task") && diagnostic.line == 3;
	}
	ok &= expect(!braceProblem && taskMarker, "a brace in a string should not be a problem, and a TODO comment should be a task");
	ok &= expect(contains(index, QStringLiteral("FireImp")), "an extensionless DECORATE lump should be indexed");
	ok &= expect(QFile::remove(strings) && QFile::remove(decorate), "remove check fixtures");
	// Incremental refresh: saved files unchanged since the last scan (same size
	// and time) are reused unread; a changed or touched file is read again, a
	// deleted one drops out, a new one joins, and an open buffer still wins.
	{
		const QString tree = temp.filePath(QStringLiteral("incremental"));
		const QString alpha = QDir(tree).filePath(QStringLiteral("alpha.qc"));
		const QString beta = QDir(tree).filePath(QStringLiteral("progs/beta.qc"));
		const auto age = [](const QString& path, int seconds) {
			QFile file(path);
			return file.open(QIODevice::ReadWrite) && file.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-seconds), QFileDevice::FileModificationTime);
		};
		ok &= expect(write(alpha, "void() alpha = {\n};\n") && write(beta, "void() beta = {\n};\n// TODO beta\n") && age(alpha, 60) && age(beta, 60), "write incremental fixtures");
		CodeWorkspaceIndexRequest scan;
		scan.rootPath = tree;
		const CodeWorkspaceIndex first = indexCodeWorkspace(scan);
		ok &= expect(first.complete && first.filesReused == 0 && first.bytesReadFromDisk == first.bytesRead && first.bytesRead > 0 && first.cache.files.size() == 2,
			"a first scan reads every file and keeps their results");
		scan.previous = first.cache;
		const CodeWorkspaceIndex unchanged = indexCodeWorkspace(scan);
		ok &= expect(unchanged.complete && unchanged.bytesReadFromDisk == 0 && unchanged.filesReused == 2 && unchanged.bytesRead == first.bytesRead
				&& sameCodeSymbols(unchanged.symbols, first.symbols) && unchanged.diagnostics.size() == first.diagnostics.size() && unchanged.files.size() == 2,
			"a second scan of an unchanged tree reads nothing from disk and gives the same symbols");
		ok &= expect(write(beta, "void() gamma = {\n};\n") && age(beta, 30), "change one incremental fixture");
		scan.previous = unchanged.cache;
		const CodeWorkspaceIndex changed = indexCodeWorkspace(scan);
		ok &= expect(changed.filesReused == 1 && changed.bytesReadFromDisk == QFileInfo(beta).size() && contains(changed, QStringLiteral("gamma"))
				&& !contains(changed, QStringLiteral("beta")) && contains(changed, QStringLiteral("alpha")),
			"a changed file is read again and the unchanged one is not");
		ok &= expect(age(alpha, 20), "touch an incremental fixture");
		scan.previous = changed.cache;
		const CodeWorkspaceIndex touched = indexCodeWorkspace(scan);
		ok &= expect(touched.filesReused == 1 && touched.bytesReadFromDisk == QFileInfo(alpha).size() && contains(touched, QStringLiteral("alpha")),
			"a touched file of the same size is read again");
		ok &= expect(QFile::remove(alpha), "delete an incremental fixture");
		scan.previous = touched.cache;
		const CodeWorkspaceIndex deleted = indexCodeWorkspace(scan);
		ok &= expect(deleted.complete && !contains(deleted, QStringLiteral("alpha")) && deleted.files.size() == 1 && deleted.cache.files.size() == 1 && deleted.bytesReadFromDisk == 0,
			"a deleted file drops out of the index");
		const QString fresh = QDir(tree).filePath(QStringLiteral("fresh.qc"));
		ok &= expect(write(fresh, "void() delta = {\n};\n"), "add an incremental fixture");
		scan.previous = deleted.cache;
		const CodeWorkspaceIndex added = indexCodeWorkspace(scan);
		ok &= expect(contains(added, QStringLiteral("delta")) && contains(added, QStringLiteral("gamma")) && added.filesReused == 1 && added.cache.files.size() == 1,
			"a new file is read, and one changed just now is not kept for reuse");
		scan.previous = added.cache;
		scan.buffers = {{beta, QStringLiteral("void() live_gamma = {\n};\n"), {}}};
		const CodeWorkspaceIndex buffered = indexCodeWorkspace(scan);
		ok &= expect(contains(buffered, QStringLiteral("live_gamma")) && !contains(buffered, QStringLiteral("gamma")), "an open buffer still takes precedence over a reused file");
		scan.buffers.clear();
		scan.symbolQuery = QStringLiteral("gam");
		const CodeWorkspaceIndex queried = indexCodeWorkspace(scan);
		ok &= expect(queried.filesReused == 0 && contains(queried, QStringLiteral("gamma")) && !contains(queried, QStringLiteral("delta")),
			"results read with another symbol query are not reused");
	}
	const QString secondRoot = temp.filePath(QStringLiteral("second"));
	ok &= expect(write(QDir(secondRoot).filePath(QStringLiteral("fresh.qc")), "void() fresh_project = {\n};\n"), "write second project");
	CodeIndexWorker worker;
	int completions = 0;
	worker.completed = [&](const auto& result) { ++completions; index = result; };
	worker.start(request);
	ok &= expect(worker.busy() && completions == 0, "indexing returns before scanning or publishing");
	worker.cancel();
	ok &= expect(wait(worker) && completions == 1 && index.cancelled, "worker cancellation is terminal even if the scan raced with cancel");
	worker.start(request);
	worker.reset();
	CodeWorkspaceIndexRequest second;
	second.rootPath = secondRoot;
	worker.start(second);
	ok &= expect(wait(worker) && completions == 2 && contains(index, QStringLiteral("fresh_project")) && !contains(index, QStringLiteral("saved_name")), "a superseded scan cannot publish into another project");
	worker.start(request);
	worker.start(second);
	worker.cancel();
	ok &= expect(wait(worker) && completions == 3 && index.cancelled && index.rootPath == secondRoot, "cancelling a queued request reports that request, not obsolete work");
	worker.start(request);
	worker.reset();
	ok &= expect(wait(worker) && completions == 3, "reset discards in-flight results");
	if (argc > 1) {
		QProcess cli;
		cli.start(QString::fromLocal8Bit(argv[1]), {QStringLiteral("--cli"), QStringLiteral("--json"), QStringLiteral("code"), QStringLiteral("index"), root});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 0, "CLI complete Unicode indexes succeed");
		const QJsonObject completeReport = QJsonDocument::fromJson(cli.readAllStandardOutput()).object().value(QStringLiteral("code")).toObject();
		ok &= expect(completeReport.value(QStringLiteral("complete")).toBool(), "CLI complete state matches the scanner");
		cli.start(QString::fromLocal8Bit(argv[1]), {QStringLiteral("--cli"), QStringLiteral("--json"), QStringLiteral("code"), QStringLiteral("index"), root, QStringLiteral("--max-files"), QStringLiteral("1")});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 4, "CLI incomplete indexes return validation status");
		const QJsonObject report = QJsonDocument::fromJson(cli.readAllStandardOutput()).object().value(QStringLiteral("code")).toObject();
		ok &= expect(report.contains(QStringLiteral("bytesRead")) && !report.value(QStringLiteral("complete")).toBool(true), "CLI reports the same bounds and completion state");
		cli.start(QString::fromLocal8Bit(argv[1]), {QStringLiteral("--cli"), QStringLiteral("code"), QStringLiteral("index"), root, QStringLiteral("--max-files"), QStringLiteral("0")});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 2, "invalid CLI bounds produce usage errors");
		cli.start(QString::fromLocal8Bit(argv[1]), {QStringLiteral("--cli"), QStringLiteral("code"), QStringLiteral("index"), temp.filePath(QStringLiteral("missing"))});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 1, "unreadable roots produce a failed index exit");

		// code check runs the Problems list's checks: exit 0 when clean, 4 when a
		// problem is found, each finding with its file, line and column.
		const QString program = QString::fromLocal8Bit(argv[1]);
		const QString checkRoot = temp.filePath(QStringLiteral("check"));
		const QString cleanFile = QDir(checkRoot).filePath(QStringLiteral("clean.qc"));
		const QString openFile = QDir(checkRoot).filePath(QStringLiteral("open.qc"));
		ok &= expect(write(cleanFile, "void() f = {\n\tbprint(\"{\");\n\tlocal vector v = '0 0 1';\n};\n"), "write clean check fixture");
		cli.start(program, {QStringLiteral("--cli"), QStringLiteral("--json"), QStringLiteral("code"), QStringLiteral("check"), cleanFile});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 0, "code check of a clean file exits 0");
		const QJsonObject cleanCheck = QJsonDocument::fromJson(cli.readAllStandardOutput()).object().value(QStringLiteral("check")).toObject();
		ok &= expect(cleanCheck.value(QStringLiteral("problemCount")).toInt(-1) == 0 && cleanCheck.value(QStringLiteral("filesChecked")).toInt() == 1,
			"code check reports a clean file with no problems");
		ok &= expect(write(openFile, "void() g = {\n\tlocal string s = \"open;\n};\n"), "write problem check fixture");
		cli.start(program, {QStringLiteral("--cli"), QStringLiteral("--json"), QStringLiteral("code"), QStringLiteral("check"), checkRoot});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 4, "code check of a folder with a problem exits 4");
		const QJsonObject folderCheck = QJsonDocument::fromJson(cli.readAllStandardOutput()).object().value(QStringLiteral("check")).toObject();
		const QJsonArray problems = folderCheck.value(QStringLiteral("problems")).toArray();
		const QJsonObject problem = problems.isEmpty() ? QJsonObject() : problems.first().toObject();
		ok &= expect(folderCheck.value(QStringLiteral("filesChecked")).toInt() == 2 && problems.size() == 1 && problem.value(QStringLiteral("line")).toInt() == 2
				&& problem.value(QStringLiteral("column")).toInt() == 19 && problem.value(QStringLiteral("relativePath")).toString() == QStringLiteral("open.qc")
				&& problem.value(QStringLiteral("message")).toString() == QStringLiteral("unterminated quoted string"),
			"code check names each problem's file, line, column and message");
		cli.start(program, {QStringLiteral("--cli"), QStringLiteral("code"), QStringLiteral("check"), openFile});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 4
				&& QString::fromUtf8(cli.readAllStandardOutput()).contains(QStringLiteral(":2:19: warning: unterminated quoted string")),
			"code check prints file:line:column: severity: message");
		cli.start(program, {QStringLiteral("--cli"), QStringLiteral("code"), QStringLiteral("check"), temp.filePath(QStringLiteral("missing.qc"))});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 1, "code check of a missing path fails");
		cli.start(program, {QStringLiteral("--cli"), QStringLiteral("code"), QStringLiteral("check")});
		ok &= expect(cli.waitForFinished(15000) && cli.exitCode() == 2, "code check without a path is a usage error");
	}
	return ok ? 0 : 1;
}
