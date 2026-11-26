// Forwarding `slopstudio --open` to a studio that is already running
// (app/single_instance.h): command-line places, server names, delivery, a
// studio that keeps its name, a crashed studio's name, a hung or busy studio,
// a client that gives up, and requests the studio refuses. Headless: a
// QCoreApplication and local sockets only, no window.
#include "app/single_instance.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>

using namespace slopstudio;
namespace {

bool expect(bool condition, const char* message)
{
	if (!condition) { std::cerr << message << '\n'; }
	return condition;
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
	QFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QString uniqueName()
{
	return QStringLiteral("SlopStudioTest-") + QUuid::createUuid().toString(QUuid::Id128).left(20);
}

void pump(int milliseconds)
{
	QElapsedTimer clock;
	clock.start();
	while (clock.elapsed() < milliseconds) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
		QThread::msleep(1);
	}
}

bool pumpUntil(const std::function<bool()>& done, int milliseconds = 15000)
{
	QElapsedTimer clock;
	clock.start();
	while (!done() && clock.elapsed() < milliseconds) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
		QThread::msleep(1);
	}
	return done();
}

// Runs work on its own thread, as the second process would, while this
// thread's event loop is the running studio. A studio that is busy first
// sleeps; a hung one does not serve at all until the client has finished.
enum class Studio { Serving, Hung };
void runAsClient(const std::function<void()>& work, Studio studio = Studio::Serving, int busyMilliseconds = 0)
{
	std::atomic_bool done = false;
	QThread* thread = QThread::create([&]() {
		work();
		done = true;
	});
	thread->start();
	if (busyMilliseconds > 0) { QThread::msleep(static_cast<unsigned long>(busyMilliseconds)); }
	if (studio == Studio::Hung) { thread->wait(); }
	pumpUntil([&]() { return done.load(); }, 30000);
	thread->wait();
	delete thread;
}

StudioForwardResult forward(const QString& name, const QVector<StudioOpenRequest>& requests, int timeoutMs,
	Studio studio = Studio::Serving, int busyMilliseconds = 0, qint64* elapsed = nullptr)
{
	StudioForwardResult result = StudioForwardResult::NoInstance;
	runAsClient([&]() {
		QElapsedTimer clock;
		clock.start();
		result = forwardToRunningStudio(name, requests, timeoutMs);
		if (elapsed) { *elapsed = clock.elapsed(); }
	}, studio, busyMilliseconds);
	return result;
}

QByteArray line(const QJsonObject& object)
{
	return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

QJsonObject openMessage(const QString& path)
{
	return QJsonObject {{QStringLiteral("application"), QStringLiteral("SlopStudio")}, {QStringLiteral("protocol"), 1}, {QStringLiteral("kind"), QStringLiteral("open")},
		{QStringLiteral("requests"), QJsonArray {QJsonObject {{QStringLiteral("path"), path}, {QStringLiteral("line"), 3}, {QStringLiteral("column"), 0}}}}};
}

// Sends bytes as a client that speaks for itself and returns the studio's
// first reply line, then hangs up.
QByteArray exchangeRaw(const QString& name, const QByteArray& bytes)
{
	QByteArray reply;
	runAsClient([&]() {
		QLocalSocket socket;
		socket.connectToServer(name);
		if (!socket.waitForConnected(5000)) { return; }
		socket.write(bytes);
		socket.waitForBytesWritten(5000);
		while (!socket.canReadLine() && socket.waitForReadyRead(5000)) {}
		reply = socket.readLine();
		socket.abort();
	});
	return reply;
}

} // namespace

int main(int argc, char** argv)
{
	// A studio that listens and then ends without closing anything, as a crash
	// does: on macOS and Linux its socket file stays behind.
	if (argc == 3 && QByteArray(argv[1]) == "--listen-and-crash") {
		QCoreApplication child(argc, argv);
		StudioInstanceServer server;
		if (!server.listen(QString::fromLocal8Bit(argv[2]))) { return 2; }
		std::fputs("listening\n", stdout);
		std::fflush(stdout);
		std::_Exit(0);
	}
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) { return 1; }
	bool ok = true;
	const QDir root(temp.path());
	ok &= expect(root.mkpath(QStringLiteral("progs")) && writeFile(root.filePath(QStringLiteral("progs/client.qc")), "void() main = {};\n"), "write the source fixture");
	const QString client = QDir::cleanPath(root.filePath(QStringLiteral("progs/client.qc")));

	// The places --open names, resolved where the process was started.
	{
		const QStringList args {QStringLiteral("slopstudio"), QStringLiteral("--open"), QStringLiteral("progs/client.qc:120"),
			QStringLiteral("--open=progs/client.qc:120:8"), QStringLiteral("--settings-file"), QStringLiteral("settings.ini"),
			QStringLiteral("--open"), QStringLiteral("progs/client.qc(12,3)"), QStringLiteral("--open"), QStringLiteral("missing.qc:5"),
			QStringLiteral("--open"), QStringLiteral("progs/client.qc"), QStringLiteral("--open"), client + QStringLiteral(":7"),
			QStringLiteral("--open=")};
		const QVector<StudioOpenRequest> requests = studioOpenRequests(args, temp.path());
		const QVector<StudioOpenRequest> expected {{client, 120, 0}, {client, 120, 8}, {client, 12, 3},
			{QDir::cleanPath(root.filePath(QStringLiteral("missing.qc:5"))), 0, 0}, {client, 0, 0}, {client, 7, 0}};
		ok &= expect(requests == expected, "every --open becomes an absolute place in order, split into a line and column only when the file exists");
		ok &= expect(studioOpenRequests({QStringLiteral("slopstudio"), QStringLiteral("--open")}, temp.path()).isEmpty()
			&& studioOpenRequests({QStringLiteral("slopstudio"), QStringLiteral("--new-window")}, temp.path()).isEmpty(), "--open without a path asks for nothing");
	}

	// Names: one per user and settings store.
	{
		const QString settings = root.filePath(QStringLiteral("settings.ini"));
		const QString name = studioInstanceServerName(settings);
		ok &= expect(name == studioInstanceServerName(settings) && name != studioInstanceServerName(root.filePath(QStringLiteral("other.ini")))
			&& name.startsWith(QStringLiteral("SlopStudio-")) && name.size() <= 40, "the server name is stable, short, and differs between settings stores");
#ifdef Q_OS_WIN
		ok &= expect(name == studioInstanceServerName(settings.toUpper()), "on Windows the settings path compares without case");
#endif
	}

	const QVector<StudioOpenRequest> places {{client, 120, 8}, {client, 0, 0}, {QDir::cleanPath(root.filePath(QStringLiteral("progs"))), 0, 0}};
	const QString name = uniqueName();
	QVector<QVector<StudioOpenRequest>> received;
	auto studio = std::make_unique<StudioInstanceServer>();
	studio->openRequested = [&received](const QVector<StudioOpenRequest>& requests) { received.push_back(requests); };
	QString error;
	ok &= expect(studio->listen(name, &error) && studio->isListening() && studio->serverName() == name, "the studio listens on its name");

	// A running studio takes the request and is handed every place in order.
	ok &= expect(forward(name, places, 10000) == StudioForwardResult::Forwarded, "the client forwards to the running studio");
	ok &= expect(pumpUntil([&]() { return received.size() == 1; }) && received.value(0) == places, "the studio receives every place, in order, with its line and column");

	// A studio that is already listening keeps its name.
	{
		StudioInstanceServer second;
		ok &= expect(!second.listen(name, &error) && !second.isListening() && !error.isEmpty() && studio->isListening(),
			"a second studio does not take the name from one that is running");
	}
	ok &= expect(forward(name, {places.first()}, 10000) == StudioForwardResult::Forwarded
		&& pumpUntil([&]() { return received.size() == 2; }), "the first studio still takes requests after a second one tried its name");

	// A hung studio: the client gives up after its timeout, and the request
	// is not opened when the studio wakes up.
	{
		qint64 elapsed = 0;
		ok &= expect(forward(name, places, 400, Studio::Hung, 0, &elapsed) == StudioForwardResult::Unresponsive && elapsed < 400 + 5000,
			"a studio that does not answer in time is reported unresponsive after the short timeout");
		pump(800);
		ok &= expect(received.size() == 2, "a request whose client gave up is never opened");
	}
	// A busy studio that answers within the timeout still gets it.
	ok &= expect(forward(name, {places.last()}, 10000, Studio::Serving, 300) == StudioForwardResult::Forwarded
		&& pumpUntil([&]() { return received.size() == 3; }) && received.value(2) == QVector<StudioOpenRequest> {places.last()},
		"a busy studio that answers within the timeout opens the request");

	// The studio refuses what it cannot trust, and never opens it.
	ok &= expect(exchangeRaw(name, "not json\n").contains("refused"), "a line that is not the protocol is refused");
	ok &= expect(exchangeRaw(name, line(openMessage(QStringLiteral("progs/client.qc")))).contains("refused"), "a relative path is refused");
	{
		QJsonObject future = openMessage(client);
		future.insert(QStringLiteral("protocol"), 99);
		ok &= expect(exchangeRaw(name, line(future)).contains("refused"), "another protocol version is refused");
	}
	// A client that hangs up after "ready" without "go" opens nothing.
	ok &= expect(exchangeRaw(name, line(openMessage(client))).contains("ready"), "a valid request is answered ready");
	pump(500);
	ok &= expect(received.size() == 3, "a request without its go is never opened");
	ok &= expect(forwardToRunningStudio(name, {}, 1000) == StudioForwardResult::Refused
		&& forwardToRunningStudio(name, QVector<StudioOpenRequest>(studioForwardRequestLimit + 1, places.first()), 1000) == StudioForwardResult::Refused,
		"an empty or oversized request is not sent");

	// No studio: the name is free again, quickly.
	studio.reset();
	{
		qint64 elapsed = 0;
		ok &= expect(forward(name, places, 3000, Studio::Serving, 0, &elapsed) == StudioForwardResult::NoInstance && elapsed < 3000,
			"with no studio running the client is told so without waiting out the timeout");
	}

	// A studio that crashed: its name does not stop the next one.
	{
		const QString crashed = uniqueName();
		QProcess child;
		child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--listen-and-crash"), crashed});
		ok &= expect(child.waitForFinished(60000) && child.exitCode() == 0 && child.readAllStandardOutput().contains("listening"), "the crashing studio listened");
		ok &= expect(forward(crashed, places, 3000) == StudioForwardResult::NoInstance, "a crashed studio's name has nobody behind it");
		StudioInstanceServer next;
		received.clear();
		next.openRequested = [&received](const QVector<StudioOpenRequest>& requests) { received.push_back(requests); };
		ok &= expect(next.listen(crashed, &error), "the next studio listens on the name a crashed one left behind");
		ok &= expect(forward(crashed, places, 10000) == StudioForwardResult::Forwarded && pumpUntil([&]() { return received.size() == 1; }),
			"and takes requests on it");
	}
	return ok ? 0 : 1;
}
