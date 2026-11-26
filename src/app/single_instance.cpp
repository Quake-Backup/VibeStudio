#include "app/single_instance.h"

#include "app/studio_actions.h"
#include "core/studio_settings.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace slopstudio {
namespace {

constexpr int protocolVersion = 1;
const QString applicationTag = QStringLiteral("SlopStudio");
// One line of the exchange; a request of studioForwardRequestLimit long
// paths stays well inside it.
constexpr qint64 lineByteLimit = 4ll * 1024 * 1024;
constexpr int pathLengthLimit = 32 * 1024;
constexpr int placeNumberLimit = 1000000000;
// A connection that does not finish its exchange is closed after this long.
constexpr int idleConnectionMs = 10000;
// How long listen() waits for an earlier studio to answer on the name.
constexpr int probeTimeoutMs = 500;

QByteArray messageLine(const QJsonObject& object)
{
	return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

QJsonObject message(const QString& kind)
{
	return QJsonObject {{QStringLiteral("application"), applicationTag}, {QStringLiteral("protocol"), protocolVersion}, {QStringLiteral("kind"), kind}};
}

// The object on one line, when it is a message of this protocol.
bool parseMessage(const QByteArray& line, QJsonObject* object)
{
	QJsonParseError parse;
	const QJsonDocument document = QJsonDocument::fromJson(line, &parse);
	if (parse.error != QJsonParseError::NoError || !document.isObject()) { return false; }
	*object = document.object();
	return object->value(QStringLiteral("application")).toString() == applicationTag
		&& object->value(QStringLiteral("protocol")).toInt() == protocolVersion;
}

bool parseRequests(const QJsonValue& value, QVector<StudioOpenRequest>* requests)
{
	if (!value.isArray()) { return false; }
	const QJsonArray array = value.toArray();
	if (array.isEmpty() || array.size() > studioForwardRequestLimit) { return false; }
	requests->clear();
	for (const QJsonValue& entry : array) {
		const QJsonObject object = entry.toObject();
		StudioOpenRequest request;
		request.path = object.value(QStringLiteral("path")).toString();
		const double line = object.value(QStringLiteral("line")).toDouble(-1);
		const double column = object.value(QStringLiteral("column")).toDouble(-1);
		// Only absolute paths: the client resolved them where it was started.
		if (request.path.isEmpty() || request.path.size() > pathLengthLimit || !QDir::isAbsolutePath(request.path)
			|| line < 0 || line > placeNumberLimit || column < 0 || column > placeNumberLimit
			|| line != static_cast<int>(line) || column != static_cast<int>(column)) {
			return false;
		}
		request.line = static_cast<int>(line);
		request.column = static_cast<int>(column);
		requests->push_back(request);
	}
	return true;
}

} // namespace

QVector<StudioOpenRequest> studioOpenRequests(const QStringList& args, const QString& workingDirectory)
{
	const QDir base(workingDirectory);
	const auto absolute = [&base](const QString& path) { return QDir::cleanPath(base.absoluteFilePath(path)); };
	const QString flag = QStringLiteral("--open");
	QVector<StudioOpenRequest> requests;
	for (int index = 0; index < args.size(); ++index) {
		const QString& argument = args.at(index);
		QString given;
		if (argument == flag && index + 1 < args.size()) {
			given = args.at(++index);
		} else if (argument.startsWith(flag + QLatin1Char('='))) {
			given = argument.mid(flag.size() + 1);
		} else {
			continue;
		}
		if (given.trimmed().isEmpty()) { continue; }
		StudioOpenRequest request;
		request.path = absolute(given);
		// A file whose name really ends in ":12" opens as it is.
		TextLocation location;
		if (!QFileInfo::exists(request.path) && splitTextLocation(given, &location) && QFileInfo::exists(absolute(location.path))) {
			request.path = absolute(location.path);
			request.line = location.line;
			request.column = location.column;
		}
		requests.push_back(request);
	}
	return requests;
}

QString studioInstanceSettingsLocation()
{
	const QString override = StudioSettings::overrideFilePath();
	if (!override.isEmpty()) { return QDir::cleanPath(QFileInfo(override).absoluteFilePath()); }
	return QSettings().fileName();
}

QString studioInstanceServerName(const QString& settingsLocation)
{
	QString user = qEnvironmentVariable("USERNAME");
	if (user.isEmpty()) { user = qEnvironmentVariable("USER"); }
	if (user.isEmpty()) { user = QDir::homePath(); }
	QString location = settingsLocation;
#ifdef Q_OS_WIN
	// Paths, registry keys and user names compare without case on Windows.
	user = user.toCaseFolded();
	location = location.toCaseFolded();
#endif
	const QByteArray digest = QCryptographicHash::hash((user + QLatin1Char('\n') + location).toUtf8(), QCryptographicHash::Sha256).toHex();
	// Short enough for a socket path under any temporary folder.
	return QStringLiteral("SlopStudio-") + QString::fromLatin1(digest.left(24));
}

StudioForwardResult forwardToRunningStudio(const QString& serverName, const QVector<StudioOpenRequest>& requests, int timeoutMs, QString* error)
{
	if (error) { error->clear(); }
	const auto fail = [error](StudioForwardResult result, const QString& message) {
		if (error) { *error = message; }
		return result;
	};
	if (requests.isEmpty() || requests.size() > studioForwardRequestLimit) {
		return fail(StudioForwardResult::Refused, QCoreApplication::translate("SingleInstance", "A request names between 1 and %1 files.").arg(studioForwardRequestLimit));
	}
	QElapsedTimer clock;
	clock.start();
	const auto remaining = [&clock, timeoutMs]() { return std::max<qint64>(0, timeoutMs - clock.elapsed()); };
	const auto unresponsive = [&]() {
		return fail(StudioForwardResult::Unresponsive, QCoreApplication::translate("SingleInstance", "The running studio did not answer within %1 ms.").arg(timeoutMs));
	};
	QLocalSocket socket;
	socket.connectToServer(serverName);
	if (!socket.waitForConnected(static_cast<int>(std::max<qint64>(1, remaining())))) {
		const bool timedOut = socket.error() == QLocalSocket::SocketTimeoutError;
		socket.abort();
		return timedOut ? unresponsive()
			: fail(StudioForwardResult::NoInstance, QCoreApplication::translate("SingleInstance", "No studio is running with these settings."));
	}
	const auto send = [&](const QJsonObject& object) {
		const QByteArray bytes = messageLine(object);
		if (socket.write(bytes) != bytes.size()) { return false; }
		while (socket.bytesToWrite() > 0) {
			if (remaining() <= 0 || !socket.waitForBytesWritten(static_cast<int>(remaining()))) { return false; }
		}
		return true;
	};
	const auto receive = [&](QJsonObject* object) {
		while (!socket.canReadLine()) {
			if (socket.bytesAvailable() > lineByteLimit || remaining() <= 0) { return false; }
			if (!socket.waitForReadyRead(static_cast<int>(remaining()))) { return false; }
		}
		return parseMessage(socket.readLine(lineByteLimit), object);
	};
	QJsonObject request = message(QStringLiteral("open"));
	QJsonArray places;
	for (const StudioOpenRequest& place : requests) {
		places.push_back(QJsonObject {{QStringLiteral("path"), place.path}, {QStringLiteral("line"), place.line}, {QStringLiteral("column"), place.column}});
	}
	request.insert(QStringLiteral("requests"), places);
	QJsonObject reply;
	if (!send(request) || !receive(&reply)) {
		socket.abort();
		return unresponsive();
	}
	if (reply.value(QStringLiteral("kind")).toString() != QStringLiteral("ready")) {
		socket.abort();
		return fail(StudioForwardResult::Refused,
			QCoreApplication::translate("SingleInstance", "The running studio refused the request (%1).").arg(reply.value(QStringLiteral("reason")).toString()));
	}
	// From here the studio opens the files once it reads "go", even if its
	// confirmation is late.
	if (!send(message(QStringLiteral("go")))) {
		socket.abort();
		return unresponsive();
	}
	receive(&reply);
	socket.disconnectFromServer();
	return StudioForwardResult::Forwarded;
}

StudioInstanceServer::StudioInstanceServer(QObject* parent)
	: QObject(parent)
	, m_server(new QLocalServer(this))
{
	m_server->setObjectName(QStringLiteral("studioInstanceServer"));
	QObject::connect(m_server, &QLocalServer::newConnection, this, [this]() { acceptConnections(); });
}

StudioInstanceServer::~StudioInstanceServer()
{
	close();
}

bool StudioInstanceServer::listen(const QString& serverName, QString* error)
{
	if (error) { error->clear(); }
	close();
	{
		// A studio started earlier answers, even while it is busy: the system
		// accepts the connection for it.
		QLocalSocket probe;
		probe.connectToServer(serverName);
		if (probe.waitForConnected(probeTimeoutMs)) {
			probe.abort();
			if (error) { *error = QCoreApplication::translate("SingleInstance", "Another studio already opens the files started with these settings."); }
			return false;
		}
	}
	m_server->setSocketOptions(QLocalServer::UserAccessOption);
	if (m_server->listen(serverName)) { return true; }
	if (m_server->serverError() == QAbstractSocket::AddressInUseError) {
		// Nothing answered above, so the name is what a crashed studio left.
		QLocalServer::removeServer(serverName);
		if (m_server->listen(serverName)) { return true; }
	}
	if (error) { *error = m_server->errorString(); }
	return false;
}

void StudioInstanceServer::close()
{
	// Without this object's handlers first, so deleting a socket that emits
	// disconnected() reaches none of them.
	const auto connections = std::exchange(m_connections, {});
	for (auto it = connections.cbegin(); it != connections.cend(); ++it) {
		QObject::disconnect(it.key(), nullptr, this, nullptr);
		delete it.key();
	}
	if (m_server) { m_server->close(); }
}

bool StudioInstanceServer::isListening() const
{
	return m_server && m_server->isListening();
}

QString StudioInstanceServer::serverName() const
{
	return m_server ? m_server->serverName() : QString();
}

void StudioInstanceServer::acceptConnections()
{
	while (QLocalSocket* socket = m_server->nextPendingConnection()) {
		const quint64 serial = ++m_nextSerial;
		Connection connection;
		connection.serial = serial;
		m_connections.insert(socket, connection);
		QObject::connect(socket, &QLocalSocket::readyRead, this, [this, socket]() { readFrom(socket); });
		QObject::connect(socket, &QLocalSocket::disconnected, this, [this, socket]() {
			readFrom(socket);
			drop(socket);
		});
		// A client that never finishes is not kept.
		QTimer::singleShot(idleConnectionMs, this, [this, socket, serial]() {
			const auto it = m_connections.constFind(socket);
			if (it != m_connections.cend() && it->serial == serial) { drop(socket); }
		});
		// Bytes that came with the connection.
		readFrom(socket);
	}
}

void StudioInstanceServer::readFrom(QLocalSocket* socket)
{
	auto it = m_connections.find(socket);
	if (it == m_connections.end()) { return; }
	it->buffer += socket->readAll();
	while (true) {
		it = m_connections.find(socket);
		if (it == m_connections.end()) { return; }
		const qsizetype newline = it->buffer.indexOf('\n');
		if (newline < 0) {
			if (it->buffer.size() > lineByteLimit) { refuse(socket, QStringLiteral("too-large")); }
			return;
		}
		const QByteArray line = it->buffer.left(newline);
		it->buffer.remove(0, newline + 1);
		QJsonObject object;
		if (!parseMessage(line, &object)) { refuse(socket, QStringLiteral("protocol")); return; }
		const QString kind = object.value(QStringLiteral("kind")).toString();
		if (!it->ready) {
			QVector<StudioOpenRequest> requests;
			if (kind != QStringLiteral("open") || !parseRequests(object.value(QStringLiteral("requests")), &requests)) {
				refuse(socket, QStringLiteral("malformed"));
				return;
			}
			// A client that gave up before this studio read its request (a
			// studio that was busy or hung) has started a studio of its own.
			if (socket->state() != QLocalSocket::ConnectedState) { drop(socket); return; }
			it->requests = std::move(requests);
			it->ready = true;
			socket->write(messageLine(message(QStringLiteral("ready"))));
			socket->flush();
			continue;
		}
		if (kind != QStringLiteral("go")) { refuse(socket, QStringLiteral("protocol")); return; }
		const QVector<StudioOpenRequest> requests = std::move(it->requests);
		socket->write(messageLine(message(QStringLiteral("opened"))));
		socket->flush();
		drop(socket);
		// After this handler, so opening files (which may ask questions)
		// never runs inside the socket's signal.
		QMetaObject::invokeMethod(this, [this, requests]() {
			if (openRequested) { openRequested(requests); }
		}, Qt::QueuedConnection);
		return;
	}
}

void StudioInstanceServer::refuse(QLocalSocket* socket, const QString& reason)
{
	if (socket->state() == QLocalSocket::ConnectedState) {
		QJsonObject reply = message(QStringLiteral("refused"));
		reply.insert(QStringLiteral("reason"), reason);
		socket->write(messageLine(reply));
		socket->flush();
	}
	drop(socket);
}

void StudioInstanceServer::drop(QLocalSocket* socket)
{
	if (!m_connections.remove(socket)) { return; }
	QObject::disconnect(socket, nullptr, this, nullptr);
	// Deleted once what was written to it has gone out.
	if (socket->state() == QLocalSocket::UnconnectedState) {
		socket->deleteLater();
		return;
	}
	QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
	socket->disconnectFromServer();
}

} // namespace slopstudio
