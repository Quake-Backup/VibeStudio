#pragma once

#include "core/language_server.h"
#include <QElapsedTimer>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QProgressBar;
class QTimer;

namespace slopstudio {

class CodeLanguagePanel final : public QWidget {
	Q_OBJECT
public:
	explicit CodeLanguagePanel(QWidget* parent = nullptr);
	~CodeLanguagePanel() override;
	LanguageServerClient* client() const { return m_client; }
	void setRootPath(const QString& root);
	void setPreferences(const QJsonObject& preferences);
	QJsonObject preferences() const;
	void connectServer();
	void disconnectServer();
	// Stops a running server and starts it again with the current settings,
	// or starts it when it is not running.
	void restartServer();
	void scheduleSync();
	bool synchronizeNow();
	void documentSaved(const QString& path, const QString& text);
	// Which automatic restart after a crash the current start is (1 to 3),
	// or 0 when the user started it.
	int autoRestartAttempt() const { return m_automaticAttempt; }
	// Open documents left out of the last synchronization, and why.
	QStringList unsharedDocuments() const { return m_unshared; }
	// Open documents of the server's language, or those that cannot be
	// shared (read-only previews, over the limits) listed in `skipped`.
	std::function<QVector<LanguageDocument>(const QString& language, const QStringList& extensions, QStringList* skipped)> snapshots;
	std::function<void(const QJsonObject&)> preferencesChanged;
	std::function<void()> connectionChanged;
	// The server's reported work began, moved or ended.
	std::function<void()> progressChanged;
	static constexpr int autoRestartLimit = 3;
private:
	void startServer(int automaticAttempt);
	void scheduleAutoRestart();
	void refresh();
	void refreshProgress();
	void appendLog();
	QPushButton* m_refreshDiagnostics = nullptr;
	LanguageServerClient* m_client;
	QString m_root;
	QString m_syncError, m_restartNote;
	QStringList m_unshared;
	QLineEdit *m_program, *m_language, *m_extensions;
	QPlainTextEdit *m_arguments, *m_log, *m_initializationOptions, *m_serverSettings;
	QLabel* m_status;
	QPushButton *m_connect, *m_disconnect, *m_browse;
	QProgressBar* m_progress;
	QTimer *m_syncTimer, *m_refreshTimer, *m_restartTimer;
	QElapsedTimer m_clock;
	QVector<qint64> m_restartTimes;
	quint64 m_logSeen = 0;
	int m_automaticAttempt = 0, m_pendingAttempt = 0, m_workToken = 0;
	bool m_restartRequested = false;
};

} // namespace slopstudio
