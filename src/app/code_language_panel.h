#pragma once

#include "core/language_server.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QPointer>
#include <QWidget>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QProgressBar;
class QThread;
class QTimer;
class QToolButton;

namespace slopstudio {

// The open project's language servers: one profile per language family
// (clangd for C and C++, a QuakeC server, ...), each with a connection of its
// own, so several can run at once. A project's profiles are remembered for it
// (loadProjectProfiles / saveProjectProfiles: the user's settings, keyed by
// project root); a project with none shows the studio-wide profile
// (setFallbackPreferences) until the user connects, adds, removes or opts in.
// Nothing starts unless the user chooses Connect, or opted in to Connect
// automatically for this project for a program whose path and SHA-256 are
// still the ones approved.
class CodeLanguagePanel final : public QWidget {
	Q_OBJECT
public:
	explicit CodeLanguagePanel(QWidget* parent = nullptr);
	~CodeLanguagePanel() override;
	// The connection for the document `activeDocument` names: a running server
	// whose profile reads its extension, else the shown profile's.
	LanguageServerClient* client() const;
	// The shown profile's connection.
	LanguageServerClient* shownClient() const;
	// Every profile's connection, in profile order.
	QVector<LanguageServerClient*> clients() const;
	// Another project: its connections end (none restarts itself), and its
	// own profiles, or the studio-wide one, are shown.
	void setRootPath(const QString& root);
	// The studio-wide profile, shown for a project that has none of its own.
	void setFallbackPreferences(const QJsonObject& preferences);
	// The shown profile's setup, while its server is stopped; and as shown.
	void setPreferences(const QJsonObject& preferences);
	QJsonObject preferences() const;
	int profileCount() const;
	int currentProfile() const;
	void setCurrentProfile(int index);
	// Shows the profile that reads `path`'s extension, if one does.
	void showProfileFor(const QString& path);
	// Adds a profile ("cpp" for clangd's C and C++ files, "quakec", or empty
	// for another language) and shows it; returns its index, or -1.
	int addProfile(const QString& preset = {});
	// Removes the shown profile while its server is stopped. Removing the
	// project's last one returns it to the studio-wide profile.
	bool removeProfile();
	// Connect automatically for this project, for the shown profile. Turning
	// it on records the program's path and SHA-256 (read off the GUI thread);
	// Connect records them again, approving the program as it is then.
	void setAutomaticConnection(bool enabled);
	bool automaticConnection() const;
	// The shown profile's approval: the program and its SHA-256 in hex.
	QString approvedProgram() const;
	QString approvedSha256() const;
	void connectServer();
	void disconnectServer();
	// Stops the shown profile's server and starts it again with the current
	// settings, or starts it when it is not running.
	void restartServer();
	void scheduleSync();
	// Shares the open documents with every ready server; true when the
	// connection for the current document is synchronized.
	bool synchronizeNow();
	void documentSaved(const QString& path, const QString& text);
	// Connects, now, every profile that may connect automatically and has a
	// matching document open: after its program's SHA-256 is read again and
	// still matches. Run a moment after the project or a document opens.
	void connectAutomatically();
	// Which automatic restart after a crash the current start is (1 to 3),
	// or 0 when the user started it: for client(), or for `client`.
	int autoRestartAttempt() const;
	int autoRestartAttempt(const LanguageServerClient* client) const;
	// The start of `client` was an automatic connection.
	bool startedAutomatically(const LanguageServerClient* client) const;
	// Open documents left out of the shown profile's last synchronization.
	QStringList unsharedDocuments() const;
	// Open documents of the server's language, or those that cannot be
	// shared (read-only previews, over the limits) listed in `skipped`.
	std::function<QVector<LanguageDocument>(const QString& language, const QStringList& extensions, QStringList* skipped)> snapshots;
	// The current document's path, which client() follows.
	std::function<QString()> activeDocument;
	// The open documents' paths, for automatic connection.
	std::function<QStringList()> openDocuments;
	// A project's remembered profiles: {"profiles": [...], "current": n}.
	std::function<QJsonObject(const QString& root)> loadProjectProfiles;
	std::function<void(const QString& root, const QJsonObject& profiles)> saveProjectProfiles;
	// The studio-wide profile became the one last connected.
	std::function<void(const QJsonObject&)> preferencesChanged;
	std::function<void(LanguageServerClient* client)> connectionChanged;
	// Any connection's diagnostics changed (while connectionChanged is set).
	std::function<void(const LanguageDiagnostics&)> diagnosticsChanged;
	// An automatic connection was refused: its program changed, moved or is gone.
	std::function<void(const QString& message)> automaticConnectionRefused;
	// A server's reported work began, moved or ended.
	std::function<void()> progressChanged;
	static constexpr int autoRestartLimit = 3;
	static constexpr int profileLimit = 16;

private:
	struct Profile;
	Profile& shown() const;
	Profile* profileOf(const LanguageServerClient* client) const;
	Profile* profileWithId(quint64 id) const;
	std::shared_ptr<Profile> makeProfile(const QJsonObject& values, bool fallback);
	void destroyProfile(Profile& profile);
	void retireClient(LanguageServerClient* client);
	void showProfile(int index);
	void showFields(const QJsonObject& values);
	// The fields into the shown profile; false (with `error`) for a JSON field
	// that is not an object.
	bool commitFields(QString* error = nullptr);
	// The project now keeps its own profiles; written through saveProjectProfiles.
	void persist();
	// The user's own start (Connect, Restart): restart counts reset, and with
	// Connect automatically on, the program approved as it is now.
	void userStart(Profile& profile);
	void startServer(Profile& profile, int automaticAttempt, bool automatic);
	void scheduleAutoRestart(Profile& profile);
	bool synchronizeProfile(Profile& profile);
	void approve(Profile& profile);
	void refuseAutomatic(Profile& profile, const QString& message);
	void readSha256(const QString& program, std::function<void(const QString&)> done);
	void refresh();
	void refreshProfileNames();
	void refreshProgress(Profile& profile);
	void appendLog();
	QString profileLabel(const Profile& profile) const;
	QVector<std::shared_ptr<Profile>> m_profiles;
	int m_current = 0;
	quint64 m_nextProfileId = 0;
	// The profile whose log the view shows, and how much of it.
	quint64 m_logProfile = 0;
	quint64 m_logSeen = 0;
	QJsonObject m_fallback;
	QPushButton* m_refreshDiagnostics = nullptr;
	QString m_root;
	QComboBox* m_profile = nullptr;
	QToolButton* m_addProfile = nullptr;
	QPushButton* m_removeProfile = nullptr;
	QCheckBox* m_automatic = nullptr;
	QLabel* m_approval = nullptr;
	QLineEdit *m_program, *m_language, *m_extensions;
	QPlainTextEdit *m_arguments, *m_log, *m_initializationOptions, *m_serverSettings;
	QLabel* m_status;
	QPushButton *m_connect, *m_disconnect, *m_browse;
	QProgressBar* m_progress;
	QTimer *m_syncTimer, *m_refreshTimer, *m_automaticTimer;
	QElapsedTimer m_clock;
	QVector<QPointer<QThread>> m_hashing;
};

} // namespace slopstudio
