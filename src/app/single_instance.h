#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class QLocalServer;
class QLocalSocket;

namespace slopstudio {

// Opening files in a studio that is already running. `slopstudio --open
// progs/client.qc:120` started while a studio with the same settings runs
// hands the places to it over a local socket (QLocalServer/QLocalSocket: a
// named pipe on Windows, a socket file on macOS and Linux), and the second
// process ends at once. `--new-window` starts a separate studio instead;
// `--cli`, `--self-test`, `--ui-snapshot` and headless runs never forward.
//
// The exchange is three lines of JSON, so a request is opened only when
// both sides finished it: the client sends the request, the studio answers
// "ready", the client answers "go" and the studio confirms "opened". The
// studio takes connections on its GUI thread, so a studio that is busy or
// hung for longer than the client waits never answers "ready"; the client
// then starts a studio of its own, and the stale request, which never got
// its "go", is dropped when the old studio wakes up.

// One place `--open` asks for: an absolute path, and the line and column
// (from 1; 0 for none) when it was given as compilers print one.
struct StudioOpenRequest {
	QString path;
	int line = 0;
	int column = 0;
	friend bool operator==(const StudioOpenRequest&, const StudioOpenRequest&) = default;
};

// Every `--open <path>` and `--open=<path>` in args, in order. Paths are made
// absolute against workingDirectory in the process that was started, so a
// forwarded request names the same files. "progs/client.qc:120",
// "client.qc:120:8" or "client.qc(120,8)" is split into a place when the
// whole text names no file and the part before the line does.
QVector<StudioOpenRequest> studioOpenRequests(const QStringList& args, const QString& workingDirectory);

// The settings store this process uses: the --settings-file path, or the
// default store (the registry key on Windows). Call it once the application
// has its organisation and name.
QString studioInstanceSettingsLocation();
// The local server name studios with this settings store share, derived from
// the user and settingsLocation, so different users and different settings
// files never forward to each other.
QString studioInstanceServerName(const QString& settingsLocation);

enum class StudioForwardResult {
	Forwarded, // a running studio took the request
	NoInstance, // nothing listens on the name: no studio, or one that crashed
	Unresponsive, // a studio is there but did not answer in time (busy or hung)
	Refused, // it answered, but would not take this request
};

// How long a second studio waits for the first, in all, before starting on
// its own.
inline constexpr int studioForwardTimeoutMs = 3000;
// The most places one request may name.
inline constexpr int studioForwardRequestLimit = 256;

// The client side: hands requests to the studio listening on serverName,
// waiting at most timeoutMs in all. It blocks and needs no event loop.
StudioForwardResult forwardToRunningStudio(const QString& serverName, const QVector<StudioOpenRequest>& requests,
	int timeoutMs = studioForwardTimeoutMs, QString* error = nullptr);

// The studio side. Connections are served by the thread's event loop.
class StudioInstanceServer final : public QObject {
public:
	explicit StudioInstanceServer(QObject* parent = nullptr);
	~StudioInstanceServer() override;

	// Listens on serverName, readable by this user only, unless another
	// process already answers on it (a studio started earlier keeps it). A
	// name a crashed studio left behind, a socket file on macOS and Linux, is
	// removed first; on Windows a crashed studio's pipe goes with it.
	bool listen(const QString& serverName, QString* error = nullptr);
	void close();
	[[nodiscard]] bool isListening() const;
	[[nodiscard]] QString serverName() const;

	// Called from the event loop with each request the client finished, after
	// it was told the request was taken.
	std::function<void(const QVector<StudioOpenRequest>&)> openRequested;

private:
	struct Connection {
		quint64 serial = 0;
		QByteArray buffer;
		QVector<StudioOpenRequest> requests;
		bool ready = false;
	};
	void acceptConnections();
	void readFrom(QLocalSocket* socket);
	void refuse(QLocalSocket* socket, const QString& reason);
	void drop(QLocalSocket* socket);

	QLocalServer* m_server = nullptr;
	QHash<QLocalSocket*, Connection> m_connections;
	quint64 m_nextSerial = 0;
};

} // namespace slopstudio
