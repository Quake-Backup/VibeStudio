#include "app/code_language_panel.h"
#include "app/studio_progress.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace slopstudio {
namespace {
// A JSON object typed into a profile field: empty text is an empty object.
bool jsonObjectField(const QString& text, QJsonObject* object)
{
	if (text.trimmed().isEmpty()) { *object = {}; return true; }
	QJsonParseError error;
	const auto document = QJsonDocument::fromJson(text.toUtf8(), &error);
	if (error.error != QJsonParseError::NoError || !document.isObject()) { return false; }
	*object = document.object();
	return true;
}
QString jsonObjectText(const QJsonValue& value)
{
	return value.isObject() && !value.toObject().isEmpty() ? QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Indented)).trimmed() : QString();
}
const QString kCppExtensions = QStringLiteral("c;cc;cpp;cxx;h;hh;hpp;hxx");
// A server that is starting, ready or stopping (not stopped or failed).
bool running(const QString& state) { return state != QStringLiteral("stopped") && state != QStringLiteral("failed"); }
QStringList extensionList(const QJsonObject& values)
{
	QStringList extensions = values.value(QStringLiteral("extensions")).toString().trimmed().toLower().split(QLatin1Char(';'), Qt::SkipEmptyParts);
	for (auto& extension : extensions) {
		extension = extension.trimmed();
		while (extension.startsWith(QLatin1Char('.'))) { extension.remove(0, 1); }
	}
	extensions.removeAll(QString());
	return extensions;
}
// A profile reads `path` when its extensions name the path's suffix.
bool reads(const QJsonObject& values, const QString& path)
{
	const QString suffix = QFileInfo(path).suffix().toLower();
	return !suffix.isEmpty() && extensionList(values).contains(suffix);
}
bool insideRoot(const QString& root, const QString& path)
{
	if (root.isEmpty() || path.isEmpty()) { return false; }
	const QString relative = QDir(root).relativeFilePath(QFileInfo(path).absoluteFilePath());
	return !QDir::isAbsolutePath(relative) && relative != QStringLiteral("..") && !relative.startsWith(QStringLiteral("../"));
}
// A stored or given setup with the studio's defaults where nothing is said.
QJsonObject withDefaults(QJsonObject values)
{
	if (!values.contains(QStringLiteral("language"))) { values.insert(QStringLiteral("language"), QStringLiteral("cpp")); }
	if (!values.contains(QStringLiteral("extensions"))) { values.insert(QStringLiteral("extensions"), kCppExtensions); }
	if (!values.value(QStringLiteral("program")).isString()) { values.insert(QStringLiteral("program"), QString()); }
	return values;
}
} // namespace

// One language server setup and its connection.
struct CodeLanguagePanel::Profile {
	quint64 id = 0;
	// program, arguments, language, extensions, initializationOptions,
	// settings, and automatic: {program, sha256} once approved.
	QJsonObject values;
	// The studio-wide profile, shown for a project with none of its own.
	bool fallback = false;
	LanguageServerClient* client = nullptr;
	QTimer* restartTimer = nullptr;
	QVector<qint64> restartTimes;
	int automaticAttempt = 0, pendingAttempt = 0, workToken = 0;
	bool restartRequested = false;
	bool startedAutomatically = false;
	// Automatic connection is not tried again this session: the user
	// disconnected, the start failed, or the program was refused.
	bool automaticHeld = false;
	// The program's SHA-256 is being read.
	bool checking = false;
	QString syncError, restartNote, automaticNote;
	QStringList unshared;
};

CodeLanguagePanel::CodeLanguagePanel(QWidget* parent) : QWidget(parent)
{
	setObjectName(QStringLiteral("codeLanguagePanel"));
	setAccessibleName(tr("Local language server"));
	m_clock.start();
	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	m_status = new QLabel(tr("Disconnected. Choose a local tool to enable diagnostics, completion and definitions."));
	m_status->setObjectName(QStringLiteral("languageServerStatus"));
	m_status->setAccessibleName(tr("Language server status"));
	m_status->setTextFormat(Qt::PlainText); m_status->setWordWrap(true);
	layout->addWidget(m_status);
	auto* form = new QFormLayout;
	form->setRowWrapPolicy(QFormLayout::WrapLongRows);
	// The project's profiles: one per language family, each its own connection.
	m_profile = new QComboBox;
	m_profile->setObjectName(QStringLiteral("languageServerProfile"));
	m_profile->setAccessibleName(tr("Language server profile"));
	m_profile->setAccessibleDescription(tr("This project's language servers, one for each language family. Choose one to see its setup and connection; each connects on its own."));
	m_profile->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_profile->setMinimumContentsLength(18);
	m_addProfile = new QToolButton;
	m_addProfile->setObjectName(QStringLiteral("languageServerAddProfile"));
	m_addProfile->setText(tr("Add Profile"));
	m_addProfile->setAccessibleName(tr("Add a language server profile for another language"));
	m_addProfile->setToolTip(tr("Add a server for another language family, such as clangd for C and a QuakeC server, each remembered for this project."));
	m_addProfile->setPopupMode(QToolButton::InstantPopup);
	m_addProfile->setFocusPolicy(Qt::StrongFocus);
	auto* presets = new QMenu(m_addProfile);
	connect(presets->addAction(tr("C and C++ (clangd)")), &QAction::triggered, this, [this]() { if (addProfile(QStringLiteral("cpp")) >= 0) { m_program->setFocus(Qt::OtherFocusReason); } });
	connect(presets->addAction(tr("QuakeC")), &QAction::triggered, this, [this]() { if (addProfile(QStringLiteral("quakec")) >= 0) { m_program->setFocus(Qt::OtherFocusReason); } });
	connect(presets->addAction(tr("Another Language")), &QAction::triggered, this, [this]() { if (addProfile() >= 0) { m_program->setFocus(Qt::OtherFocusReason); } });
	m_addProfile->setMenu(presets);
	m_removeProfile = new QPushButton(tr("Remove Profile"));
	m_removeProfile->setObjectName(QStringLiteral("languageServerRemoveProfile"));
	m_removeProfile->setAccessibleName(tr("Remove the shown language server profile"));
	m_removeProfile->setToolTip(tr("Forget this profile for the project. Disconnect it first. With none left, the project uses the studio default again."));
	auto* profileRow = new QHBoxLayout;
	profileRow->addWidget(m_profile, 1); profileRow->addWidget(m_addProfile); profileRow->addWidget(m_removeProfile);
	auto* profileLabel = new QLabel(tr("&Profile")); profileLabel->setBuddy(m_profile);
	form->addRow(profileLabel, profileRow);
	m_program = new QLineEdit;
	m_program->setObjectName(QStringLiteral("languageServerProgram"));
	m_program->setAccessibleName(tr("Language server executable"));
	m_program->setPlaceholderText(tr("Absolute path to clangd or another local server"));
	m_program->setToolTip(tr("Connect starts this trusted local executable in the project folder and shares matching open documents, including unsaved text. The server runs with your account's permissions."));
	m_browse = new QPushButton(tr("Browse…"));
	m_browse->setAccessibleName(tr("Choose language server executable"));
	auto* programRow = new QHBoxLayout;
	programRow->addWidget(m_program, 1); programRow->addWidget(m_browse);
	auto* programLabel = new QLabel(tr("&Executable")); programLabel->setBuddy(m_program);
	form->addRow(programLabel, programRow);
	m_language = new QLineEdit(QStringLiteral("cpp"));
	m_language->setObjectName(QStringLiteral("languageServerLanguage")); m_language->setAccessibleName(tr("Language identifier"));
	auto* languageLabel = new QLabel(tr("&Language")); languageLabel->setBuddy(m_language);
	form->addRow(languageLabel, m_language);
	m_extensions = new QLineEdit(kCppExtensions);
	m_extensions->setObjectName(QStringLiteral("languageServerExtensions")); m_extensions->setAccessibleName(tr("Language server file extensions"));
	m_extensions->setToolTip(tr("Semicolon-separated file extensions. Only matching named documents inside this project are shared."));
	auto* extensionsLabel = new QLabel(tr("File e&xtensions")); extensionsLabel->setBuddy(m_extensions);
	form->addRow(extensionsLabel, m_extensions);
	// Opt-in, per project: the program's path and SHA-256 are what is approved.
	m_automatic = new QCheckBox(tr("Connect a&utomatically for this project"));
	m_automatic->setObjectName(QStringLiteral("languageServerAutomatic"));
	m_automatic->setAccessibleName(tr("Connect this language server automatically for this project"));
	m_automatic->setToolTip(tr("Start this profile's server when the project opens a file it reads, after checking that the program is still the one you approved: the same path and SHA-256. A changed, moved or missing program is not started; Connect approves it again."));
	form->addRow(m_automatic);
	m_approval = new QLabel;
	m_approval->setObjectName(QStringLiteral("languageServerApproval"));
	m_approval->setAccessibleName(tr("Automatic connection approval"));
	m_approval->setTextFormat(Qt::PlainText); m_approval->setWordWrap(true);
	m_approval->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
	m_approval->hide();
	form->addRow(m_approval);
	auto* options = new QWidget;
	auto* optionLayout = new QFormLayout(options); optionLayout->setContentsMargins(0, 0, 0, 0);
	optionLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);
	m_arguments = new QPlainTextEdit;
	m_arguments->setObjectName(QStringLiteral("languageServerArguments")); m_arguments->setAccessibleName(tr("Server arguments, one per line"));
	m_arguments->setMaximumHeight(qMax(110, m_arguments->fontMetrics().lineSpacing() * 4));
	m_arguments->setToolTip(tr("One argument per line. Spaces remain inside that argument; no shell quoting or command substitution is performed."));
	auto* argumentLabel = new QLabel(tr("&Arguments")); argumentLabel->setBuddy(m_arguments);
	optionLayout->addRow(argumentLabel, m_arguments);
	m_initializationOptions = new QPlainTextEdit;
	m_initializationOptions->setObjectName(QStringLiteral("languageServerInitializationOptions"));
	m_initializationOptions->setAccessibleName(tr("Initialization options, as a JSON object"));
	m_initializationOptions->setPlaceholderText(tr("{ \"fallbackFlags\": [\"-Icode/game\"] }"));
	m_initializationOptions->setToolTip(tr("A JSON object sent to the server when it starts, such as clangd's fallbackFlags. Leave empty to send none."));
	m_initializationOptions->setMaximumHeight(qMax(110, m_initializationOptions->fontMetrics().lineSpacing() * 4));
	auto* initializationLabel = new QLabel(tr("&Initialization options")); initializationLabel->setBuddy(m_initializationOptions);
	optionLayout->addRow(initializationLabel, m_initializationOptions);
	m_serverSettings = new QPlainTextEdit;
	m_serverSettings->setObjectName(QStringLiteral("languageServerSettings"));
	m_serverSettings->setAccessibleName(tr("Server settings, as a JSON object"));
	m_serverSettings->setPlaceholderText(tr("{ \"section\": { \"setting\": \"value\" } }"));
	m_serverSettings->setToolTip(tr("A JSON object the server reads its settings from: each section it asks for is looked up by name. Leave empty to answer every request with no setting."));
	m_serverSettings->setMaximumHeight(qMax(110, m_serverSettings->fontMetrics().lineSpacing() * 4));
	auto* settingsLabel = new QLabel(tr("Se&ttings")); settingsLabel->setBuddy(m_serverSettings);
	optionLayout->addRow(settingsLabel, m_serverSettings);
	options->hide();
	auto* advanced = new QToolButton;
	advanced->setObjectName(QStringLiteral("languageServerDetails"));
	advanced->setText(tr("Arguments and log")); advanced->setAccessibleName(tr("Show server arguments and log")); advanced->setCheckable(true);
	layout->addLayout(form);
	auto* buttons = new QHBoxLayout;
	m_connect = new QPushButton(tr("Connect")); m_connect->setObjectName(QStringLiteral("languageServerConnect")); m_connect->setAccessibleName(tr("Start the configured local language server"));
	m_disconnect = new QPushButton(tr("Disconnect")); m_disconnect->setObjectName(QStringLiteral("languageServerDisconnect")); m_disconnect->setAccessibleName(tr("Stop language server and cancel requests"));
	buttons->addWidget(m_connect); buttons->addWidget(m_disconnect); buttons->addWidget(advanced); buttons->addStretch(); layout->addLayout(buttons);
	m_refreshDiagnostics = new QPushButton(tr("Refresh diagnostics")); m_refreshDiagnostics->setObjectName(QStringLiteral("languageServerRefreshDiagnostics"));
	m_refreshDiagnostics->setAccessibleName(tr("Refresh diagnostics for shared documents"));
	m_refreshDiagnostics->setToolTip(tr("Check the latest open documents again, including after a diagnostic request fails.")); layout->addWidget(m_refreshDiagnostics);
	connect(m_refreshDiagnostics, &QPushButton::clicked, this, [this]() {
		Profile& profile = shown();
		if (synchronizeProfile(profile)) { profile.client->refreshDiagnostics(); refresh(); }
	});
	layout->addWidget(options);
	// Append-only: new server lines are added at the end, and the view keeps
	// its place (and selection) unless it was already following the end.
	m_log = new QPlainTextEdit; m_log->setReadOnly(true); m_log->setMaximumBlockCount(512);
	m_log->setObjectName(QStringLiteral("languageServerLog")); m_log->setAccessibleName(tr("Language server log")); m_log->hide();
	layout->addWidget(m_log, 1);
	m_progress = new QProgressBar; m_progress->setObjectName(QStringLiteral("languageServerProgress"));
	m_progress->setRange(0, 0); m_progress->setTextVisible(false); m_progress->hide(); m_progress->setAccessibleName(tr("Language server operation in progress")); layout->addWidget(m_progress);
	auto* spare = new QWidget; spare->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding); layout->addWidget(spare, 1);
	connect(advanced, &QToolButton::toggled, spare, [spare](bool expanded) { spare->setVisible(!expanded); });
	connect(advanced, &QToolButton::toggled, options, &QWidget::setVisible);
	connect(advanced, &QToolButton::toggled, m_log, &QWidget::setVisible);
	connect(m_browse, &QPushButton::clicked, this, [this]() {
		const QString path = QFileDialog::getOpenFileName(this, tr("Choose Language Server"), m_program->text());
		if (!path.isEmpty()) { m_program->setText(QDir::toNativeSeparators(path)); }
	});
	connect(m_connect, &QPushButton::clicked, this, [this]() { connectServer(); });
	connect(m_disconnect, &QPushButton::clicked, this, [this]() { disconnectServer(); });
	connect(m_profile, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) { setCurrentProfile(index); });
	connect(m_removeProfile, &QPushButton::clicked, this, [this]() { removeProfile(); });
	connect(m_automatic, &QCheckBox::toggled, this, [this](bool enabled) { setAutomaticConnection(enabled); });
	m_syncTimer = new QTimer(this); m_syncTimer->setSingleShot(true); m_syncTimer->setInterval(250);
	connect(m_syncTimer, &QTimer::timeout, this, [this]() { synchronizeNow(); });
	m_refreshTimer = new QTimer(this); m_refreshTimer->setInterval(300);
	connect(m_refreshTimer, &QTimer::timeout, this, [this]() { refresh(); });
	// A moment after the project or a document opens (or anything else asks
	// for a sync), profiles that may connect automatically are looked at.
	m_automaticTimer = new QTimer(this); m_automaticTimer->setSingleShot(true); m_automaticTimer->setInterval(300);
	connect(m_automaticTimer, &QTimer::timeout, this, [this]() { connectAutomatically(); });
	m_profiles << makeProfile({}, true);
	showProfile(0);
}

CodeLanguagePanel::~CodeLanguagePanel()
{
	// Connections still stopping, as well as the profiles', call nothing back.
	for (QObject* child : children()) {
		if (auto* client = dynamic_cast<LanguageServerClient*>(child)) { client->changed = {}; client->diagnosticsChanged = {}; client->progressChanged = {}; }
	}
	for (const auto& profile : std::as_const(m_profiles)) {
		if (profile->workToken) { studioWorkTracker().end(profile->workToken); profile->workToken = 0; }
	}
	for (const QPointer<QThread>& thread : std::as_const(m_hashing)) {
		if (thread) { thread->wait(); }
	}
}

CodeLanguagePanel::Profile& CodeLanguagePanel::shown() const
{
	return *m_profiles.at(std::clamp(m_current, 0, int(m_profiles.size()) - 1));
}

CodeLanguagePanel::Profile* CodeLanguagePanel::profileOf(const LanguageServerClient* client) const
{
	for (const auto& profile : m_profiles) {
		if (profile->client == client) { return profile.get(); }
	}
	return nullptr;
}

CodeLanguagePanel::Profile* CodeLanguagePanel::profileWithId(quint64 id) const
{
	for (const auto& profile : m_profiles) {
		if (profile->id == id) { return profile.get(); }
	}
	return nullptr;
}

LanguageServerClient* CodeLanguagePanel::client() const
{
	const QString path = activeDocument ? activeDocument() : QString();
	if (!path.isEmpty()) {
		Profile& current = shown();
		if (running(current.client->state()) && reads(current.values, path)) { return current.client; }
		for (const auto& profile : m_profiles) {
			if (running(profile->client->state()) && reads(profile->values, path)) { return profile->client; }
		}
	}
	return shown().client;
}

LanguageServerClient* CodeLanguagePanel::shownClient() const
{
	return shown().client;
}

QVector<LanguageServerClient*> CodeLanguagePanel::clients() const
{
	QVector<LanguageServerClient*> result;
	for (const auto& profile : m_profiles) { result << profile->client; }
	return result;
}

std::shared_ptr<CodeLanguagePanel::Profile> CodeLanguagePanel::makeProfile(const QJsonObject& values, bool fallback)
{
	auto profile = std::make_shared<Profile>();
	profile->id = ++m_nextProfileId;
	profile->values = withDefaults(values);
	if (fallback) { profile->values.remove(QStringLiteral("automatic")); }
	profile->fallback = fallback;
	profile->client = new LanguageServerClient(this);
	profile->restartTimer = new QTimer(this);
	profile->restartTimer->setSingleShot(true);
	Profile* raw = profile.get();
	connect(profile->restartTimer, &QTimer::timeout, this, [this, raw]() {
		if (!running(raw->client->state())) { startServer(*raw, raw->pendingAttempt, raw->startedAutomatically); }
	});
	raw->client->changed = [this, raw]() {
		Profile& current = *raw;
		const QString state = current.client->state();
		if (state == QStringLiteral("failed") && current.client->exitedUnexpectedly()) { scheduleAutoRestart(current); }
		// An automatic start that fails is not tried again this session.
		if (state == QStringLiteral("failed") && current.startedAutomatically && !current.restartTimer->isActive()) { current.automaticHeld = true; }
		if (state == QStringLiteral("ready")) { current.restartNote.clear(); }
		refresh();
		if (current.client->ready()) { scheduleSync(); }
		if (connectionChanged) { connectionChanged(current.client); }
		if (state == QStringLiteral("stopped") && current.restartRequested) {
			current.restartRequested = false;
			QTimer::singleShot(0, this, [this, id = current.id]() {
				Profile* again = profileWithId(id);
				if (again && again->client->state() == QStringLiteral("stopped")) { userStart(*again); }
			});
		}
	};
	raw->client->progressChanged = [this, raw]() { refreshProgress(*raw); refresh(); if (progressChanged) { progressChanged(); } };
	// Forwarded while the host listens: it clears connectionChanged as it closes.
	raw->client->diagnosticsChanged = [this](const LanguageDiagnostics& report) { if (connectionChanged && diagnosticsChanged) { diagnosticsChanged(report); } };
	return profile;
}

void CodeLanguagePanel::destroyProfile(Profile& profile)
{
	if (profile.restartTimer) { profile.restartTimer->stop(); delete profile.restartTimer; profile.restartTimer = nullptr; }
	if (profile.workToken) { studioWorkTracker().end(profile.workToken); profile.workToken = 0; }
	if (profile.client) { retireClient(profile.client); profile.client = nullptr; }
}

void CodeLanguagePanel::retireClient(LanguageServerClient* client)
{
	// A connection that is going away ends without restarting; the host still
	// hears it stop, and it is deleted once it has.
	client->diagnosticsChanged = {}; client->progressChanged = {};
	client->changed = [this, client]() {
		if (connectionChanged) { connectionChanged(client); }
		if (!running(client->state())) { client->deleteLater(); }
	};
	if (running(client->state())) { client->stop(); }
	if (!running(client->state())) { client->deleteLater(); }
}

void CodeLanguagePanel::setRootPath(const QString& root)
{
	const QString path = root.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(root).absoluteFilePath());
	if (m_root == path) { return; }
	// Another project: the old connections end and do not restart themselves.
	m_root = path; m_syncTimer->stop(); m_automaticTimer->stop();
	// The new project's profiles are in place before the old connections end,
	// since a connection that stops tells the host, which asks for client().
	const QVector<std::shared_ptr<Profile>> previous = std::exchange(m_profiles, {});
	const QJsonObject stored = !m_root.isEmpty() && loadProjectProfiles ? loadProjectProfiles(m_root) : QJsonObject();
	for (const auto& value : stored.value(QStringLiteral("profiles")).toArray()) {
		if (value.isObject() && m_profiles.size() < profileLimit) { m_profiles << makeProfile(value.toObject(), false); }
	}
	if (m_profiles.isEmpty()) { m_profiles << makeProfile(m_fallback, true); }
	m_current = std::clamp(stored.value(QStringLiteral("current")).toInt(0), 0, int(m_profiles.size()) - 1);
	for (const auto& profile : previous) { destroyProfile(*profile); }
	showProfile(m_current);
	if (!m_root.isEmpty()) { m_automaticTimer->start(); }
}

void CodeLanguagePanel::setFallbackPreferences(const QJsonObject& preferences)
{
	m_fallback = preferences;
	m_fallback.remove(QStringLiteral("automatic"));
	for (const auto& profile : std::as_const(m_profiles)) {
		if (!profile->fallback || running(profile->client->state())) { continue; }
		profile->values = withDefaults(m_fallback);
		if (profile.get() == &shown()) { showFields(profile->values); }
	}
	refresh();
}

void CodeLanguagePanel::showFields(const QJsonObject& values)
{
	m_program->setText(QDir::toNativeSeparators(values.value(QStringLiteral("program")).toString()));
	m_language->setText(values.value(QStringLiteral("language")).toString(QStringLiteral("cpp")));
	m_extensions->setText(values.value(QStringLiteral("extensions")).toString(kCppExtensions));
	QStringList arguments;
	for (const auto& argument : values.value(QStringLiteral("arguments")).toArray()) { if (argument.isString()) { arguments << argument.toString(); } }
	m_arguments->setPlainText(arguments.join(QLatin1Char('\n')));
	m_initializationOptions->setPlainText(jsonObjectText(values.value(QStringLiteral("initializationOptions"))));
	m_serverSettings->setPlainText(jsonObjectText(values.value(QStringLiteral("settings"))));
}

void CodeLanguagePanel::setPreferences(const QJsonObject& preferences)
{
	Profile& profile = shown();
	if (running(profile.client->state())) { return; }
	QJsonObject values = withDefaults(preferences);
	if (!values.contains(QStringLiteral("automatic")) && profile.values.contains(QStringLiteral("automatic"))) {
		values.insert(QStringLiteral("automatic"), profile.values.value(QStringLiteral("automatic")));
	}
	if (profile.fallback) { values.remove(QStringLiteral("automatic")); }
	profile.values = values;
	showFields(values);
	refresh();
}

QJsonObject CodeLanguagePanel::preferences() const
{
	QJsonObject values {{QStringLiteral("program"), QDir::fromNativeSeparators(m_program->text().trimmed())}, {QStringLiteral("language"), m_language->text().trimmed()},
		{QStringLiteral("extensions"), m_extensions->text().trimmed()}, {QStringLiteral("arguments"), QJsonArray::fromStringList(m_arguments->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts))}};
	QJsonObject initialization, settings;
	if (jsonObjectField(m_initializationOptions->toPlainText(), &initialization) && !initialization.isEmpty()) { values.insert(QStringLiteral("initializationOptions"), initialization); }
	if (jsonObjectField(m_serverSettings->toPlainText(), &settings) && !settings.isEmpty()) { values.insert(QStringLiteral("settings"), settings); }
	return values;
}

bool CodeLanguagePanel::commitFields(QString* error)
{
	Profile& profile = shown();
	// While a server runs its fields are locked to what it started with.
	if (running(profile.client->state())) { return true; }
	QJsonObject values = preferences();
	if (profile.values.contains(QStringLiteral("automatic"))) { values.insert(QStringLiteral("automatic"), profile.values.value(QStringLiteral("automatic"))); }
	QJsonObject ignored;
	const bool initialization = jsonObjectField(m_initializationOptions->toPlainText(), &ignored);
	const bool settings = jsonObjectField(m_serverSettings->toPlainText(), &ignored);
	// A field that is not valid JSON keeps what the profile had.
	if (!initialization && profile.values.contains(QStringLiteral("initializationOptions"))) { values.insert(QStringLiteral("initializationOptions"), profile.values.value(QStringLiteral("initializationOptions"))); }
	if (!settings && profile.values.contains(QStringLiteral("settings"))) { values.insert(QStringLiteral("settings"), profile.values.value(QStringLiteral("settings"))); }
	profile.values = values;
	if (!initialization) { if (error) { *error = tr("Initialization options must be a JSON object, or empty."); } return false; }
	if (!settings) { if (error) { *error = tr("Settings must be a JSON object, or empty."); } return false; }
	return true;
}

int CodeLanguagePanel::profileCount() const { return int(m_profiles.size()); }
int CodeLanguagePanel::currentProfile() const { return m_current; }

void CodeLanguagePanel::setCurrentProfile(int index)
{
	if (index < 0 || index >= m_profiles.size() || index == m_current) { return; }
	commitFields();
	showProfile(index);
	// The project's own profiles remember which was shown.
	if (std::any_of(m_profiles.cbegin(), m_profiles.cend(), [](const auto& profile) { return !profile->fallback; })) { persist(); }
}

void CodeLanguagePanel::showProfileFor(const QString& path)
{
	if (path.isEmpty() || reads(shown().values, path)) { return; }
	for (int index = 0; index < m_profiles.size(); ++index) {
		if (reads(m_profiles.at(index)->values, path)) { setCurrentProfile(index); return; }
	}
}

void CodeLanguagePanel::showProfile(int index)
{
	m_current = std::clamp(index, 0, int(m_profiles.size()) - 1);
	refreshProfileNames();
	showFields(shown().values);
	shown().syncError.clear();
	refresh();
}

int CodeLanguagePanel::addProfile(const QString& preset)
{
	if (m_root.isEmpty() || m_profiles.size() >= profileLimit) { return -1; }
	commitFields();
	QJsonObject values {{QStringLiteral("program"), QString()}, {QStringLiteral("arguments"), QJsonArray()}};
	if (preset == QStringLiteral("cpp")) {
		values.insert(QStringLiteral("language"), QStringLiteral("cpp"));
		values.insert(QStringLiteral("extensions"), kCppExtensions);
	} else if (preset == QStringLiteral("quakec")) {
		values.insert(QStringLiteral("language"), QStringLiteral("quakec"));
		values.insert(QStringLiteral("extensions"), QStringLiteral("qc;qh"));
	} else {
		values.insert(QStringLiteral("language"), QString());
		values.insert(QStringLiteral("extensions"), QString());
	}
	m_profiles << makeProfile(values, false);
	showProfile(int(m_profiles.size()) - 1);
	persist();
	return m_current;
}

bool CodeLanguagePanel::removeProfile()
{
	Profile& profile = shown();
	if (m_root.isEmpty() || running(profile.client->state()) || (profile.fallback && m_profiles.size() == 1)) { return false; }
	const int index = m_current;
	const auto removed = m_profiles.takeAt(index);
	if (m_profiles.isEmpty()) {
		// The project has no profile of its own again: the studio default.
		m_profiles << makeProfile(m_fallback, true);
		m_current = 0;
		destroyProfile(*removed);
		if (saveProjectProfiles) { saveProjectProfiles(m_root, {}); }
		showProfile(0);
	} else {
		m_current = std::min(index, int(m_profiles.size()) - 1);
		destroyProfile(*removed);
		showProfile(m_current);
		persist();
	}
	return true;
}

void CodeLanguagePanel::persist()
{
	if (m_root.isEmpty() || !saveProjectProfiles) { return; }
	QJsonArray profiles;
	for (const auto& profile : std::as_const(m_profiles)) {
		profile->fallback = false;
		profiles << profile->values;
	}
	saveProjectProfiles(m_root, {{QStringLiteral("profiles"), profiles}, {QStringLiteral("current"), m_current}});
	refreshProfileNames();
}

void CodeLanguagePanel::setAutomaticConnection(bool enabled)
{
	Profile& profile = shown();
	const bool now = profile.values.contains(QStringLiteral("automatic"));
	if (enabled == now || profile.checking) { refresh(); return; }
	if (!enabled) {
		profile.values.remove(QStringLiteral("automatic"));
		profile.automaticNote.clear();
		persist();
		refresh();
		return;
	}
	commitFields();
	const QString program = profile.values.value(QStringLiteral("program")).toString();
	if (m_root.isEmpty() || !QDir::isAbsolutePath(program) || !QFileInfo(program).isFile()) {
		profile.automaticNote = tr("Choose the server's program before connecting it automatically.");
		refresh();
		return;
	}
	// Approved once its SHA-256 has been read; until then nothing can start.
	profile.values.insert(QStringLiteral("automatic"), QJsonObject {});
	approve(profile);
}

bool CodeLanguagePanel::automaticConnection() const
{
	return shown().values.contains(QStringLiteral("automatic"));
}

QString CodeLanguagePanel::approvedProgram() const
{
	return shown().values.value(QStringLiteral("automatic")).toObject().value(QStringLiteral("program")).toString();
}

QString CodeLanguagePanel::approvedSha256() const
{
	return shown().values.value(QStringLiteral("automatic")).toObject().value(QStringLiteral("sha256")).toString();
}

void CodeLanguagePanel::readSha256(const QString& program, std::function<void(const QString&)> done)
{
	auto digest = std::make_shared<QString>();
	QThread* thread = QThread::create([program, digest]() {
		QFile file(program);
		if (!file.open(QIODevice::ReadOnly)) { return; }
		QCryptographicHash hash(QCryptographicHash::Sha256);
		if (hash.addData(&file)) { *digest = QString::fromLatin1(hash.result().toHex()); }
	});
	m_hashing.removeIf([](const QPointer<QThread>& finished) { return finished.isNull(); });
	m_hashing << thread;
	connect(thread, &QThread::finished, this, [digest, done = std::move(done)]() { done(*digest); });
	connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();
}

void CodeLanguagePanel::approve(Profile& profile)
{
	const QString program = profile.values.value(QStringLiteral("program")).toString();
	profile.checking = true;
	profile.automaticNote.clear();
	refresh();
	readSha256(program, [this, id = profile.id, program](const QString& digest) {
		Profile* current = profileWithId(id);
		if (!current) { return; }
		current->checking = false;
		// Turned off, or another program chosen, while it was read.
		if (!current->values.contains(QStringLiteral("automatic")) || current->values.value(QStringLiteral("program")).toString() != program) { refresh(); return; }
		if (digest.isEmpty()) {
			current->values.remove(QStringLiteral("automatic"));
			current->automaticNote = tr("%1 could not be read, so it is not connected automatically.").arg(QDir::toNativeSeparators(program));
		} else {
			current->values.insert(QStringLiteral("automatic"), QJsonObject {{QStringLiteral("program"), program}, {QStringLiteral("sha256"), digest}});
		}
		persist();
		refresh();
	});
}

void CodeLanguagePanel::refuseAutomatic(Profile& profile, const QString& message)
{
	profile.automaticHeld = true;
	profile.automaticNote = message;
	refresh();
	if (automaticConnectionRefused) { automaticConnectionRefused(message); }
}

void CodeLanguagePanel::connectAutomatically()
{
	m_automaticTimer->stop();
	if (m_root.isEmpty() || !openDocuments) { return; }
	const QStringList open = openDocuments();
	bool checking = false;
	for (const auto& shared : std::as_const(m_profiles)) {
		Profile& profile = *shared;
		const QJsonObject approval = profile.values.value(QStringLiteral("automatic")).toObject();
		const QString digest = approval.value(QStringLiteral("sha256")).toString();
		if (digest.isEmpty() || profile.automaticHeld || profile.checking || running(profile.client->state()) || profile.restartTimer->isActive()) { continue; }
		if (std::none_of(open.cbegin(), open.cend(), [&](const QString& path) { return insideRoot(m_root, path) && reads(profile.values, path); })) { continue; }
		const QString program = profile.values.value(QStringLiteral("program")).toString();
		const QString approved = approval.value(QStringLiteral("program")).toString();
		if (program != approved) {
			refuseAutomatic(profile, tr("%1 was not connected automatically: its program is now %2, not %3, which you approved. Choose Connect to approve it.")
				.arg(profileLabel(profile), QDir::toNativeSeparators(program), QDir::toNativeSeparators(approved)));
			continue;
		}
		if (!QFileInfo(program).isFile()) {
			refuseAutomatic(profile, tr("%1 was not connected automatically: %2 is missing or has moved. Choose its program again and Connect to approve it.")
				.arg(profileLabel(profile), QDir::toNativeSeparators(program)));
			continue;
		}
		profile.checking = true;
		checking = true;
		readSha256(program, [this, id = profile.id, program, digest](const QString& now) {
			Profile* current = profileWithId(id);
			if (!current) { return; }
			current->checking = false;
			const QJsonObject still = current->values.value(QStringLiteral("automatic")).toObject();
			if (still.value(QStringLiteral("sha256")).toString() != digest || current->values.value(QStringLiteral("program")).toString() != program
				|| current->automaticHeld || running(current->client->state()) || m_root.isEmpty()) {
				refresh();
				return;
			}
			if (now != digest) {
				refuseAutomatic(*current, tr("%1 was not connected automatically: %2 has changed since you approved it. Choose Connect to approve this version, or clear Connect automatically.")
					.arg(profileLabel(*current), QDir::toNativeSeparators(program)));
				return;
			}
			startServer(*current, 0, true);
		});
	}
	// Run after every pause in typing, so it redraws only when it began a check.
	if (checking) { refresh(); }
}

void CodeLanguagePanel::connectServer()
{
	QString error;
	if (!commitFields(&error)) { shown().syncError = error; refresh(); return; }
	userStart(shown());
}

void CodeLanguagePanel::userStart(Profile& profile)
{
	// The user's own start: earlier crashes no longer count against restarts,
	// and with Connect automatically on, the program is approved as it is now.
	profile.restartTimer->stop(); profile.restartTimes.clear(); profile.restartNote.clear();
	profile.automaticHeld = false; profile.automaticNote.clear();
	startServer(profile, 0, false);
	if (profile.values.contains(QStringLiteral("automatic")) && running(profile.client->state())) { approve(profile); }
}

void CodeLanguagePanel::startServer(Profile& profile, int automaticAttempt, bool automatic)
{
	const QJsonObject& values = profile.values;
	static const QRegularExpression language(QStringLiteral("^[A-Za-z][A-Za-z0-9_+.-]{0,63}$"));
	static const QRegularExpression extensions(QStringLiteral("^[A-Za-z0-9_+.-]+(?:;[A-Za-z0-9_+.-]+)*$"));
	const QString languageId = values.value(QStringLiteral("language")).toString().trimmed();
	const QString extensionText = values.value(QStringLiteral("extensions")).toString().trimmed();
	if (!language.match(languageId).hasMatch() || !extensions.match(extensionText).hasMatch() || extensionText.size() > 512) {
		profile.syncError = tr("Enter a language identifier and semicolon-separated file extensions."); refresh(); return;
	}
	LanguageServerConfig config;
	config.program = values.value(QStringLiteral("program")).toString();
	config.rootPath = m_root;
	for (const auto& argument : values.value(QStringLiteral("arguments")).toArray()) { config.arguments << argument.toString(); }
	config.initializationOptions = values.value(QStringLiteral("initializationOptions")).toObject();
	config.settings = values.value(QStringLiteral("settings")).toObject();
	profile.syncError.clear(); profile.unshared.clear();
	profile.automaticAttempt = automaticAttempt;
	profile.startedAutomatically = automatic;
	const bool started = profile.client->start(config);
	if (started && automaticAttempt == 0 && !automatic) {
		// Remembered for the project, and the studio default becomes this setup.
		persist();
		QJsonObject global = values;
		global.remove(QStringLiteral("automatic"));
		m_fallback = global;
		if (preferencesChanged) { preferencesChanged(global); }
	}
	refresh();
}

void CodeLanguagePanel::disconnectServer()
{
	Profile& profile = shown();
	profile.restartTimer->stop(); profile.restartRequested = false; profile.restartNote.clear(); profile.automaticAttempt = 0;
	// Not reconnected automatically again this session.
	if (profile.values.contains(QStringLiteral("automatic"))) { profile.automaticHeld = true; }
	profile.client->stop();
	refresh();
}

void CodeLanguagePanel::restartServer()
{
	Profile& profile = shown();
	profile.restartTimer->stop(); profile.restartTimes.clear(); profile.restartNote.clear();
	const QString state = profile.client->state();
	if (!running(state)) { connectServer(); return; }
	profile.restartRequested = true;
	if (state != QStringLiteral("stopping")) { profile.client->stop(); }
}

void CodeLanguagePanel::scheduleAutoRestart(Profile& profile)
{
	if (m_root.isEmpty() || profile.restartTimer->isActive()) { return; }
	// At most three automatic restarts in three minutes, each a little later
	// than the one before; then the panel says so and waits for the user.
	const qint64 now = m_clock.elapsed();
	profile.restartTimes.erase(std::remove_if(profile.restartTimes.begin(), profile.restartTimes.end(), [now](qint64 at) { return now - at > 180000; }), profile.restartTimes.end());
	if (profile.restartTimes.size() >= autoRestartLimit) {
		profile.restartNote = tr("The server exited unexpectedly %n time(s) in three minutes and was not restarted again. Choose Restart Language Server to try again.", nullptr, int(profile.restartTimes.size()) + 1);
		profile.automaticAttempt = 0;
		return;
	}
	profile.restartTimes << now;
	profile.pendingAttempt = int(profile.restartTimes.size());
	profile.restartNote = tr("The server exited unexpectedly. Restarting it (attempt %1 of %2)…").arg(profile.pendingAttempt).arg(autoRestartLimit);
	profile.restartTimer->start(500 * (1 << (profile.pendingAttempt - 1)));
}

void CodeLanguagePanel::scheduleSync()
{
	if (std::any_of(m_profiles.cbegin(), m_profiles.cend(), [](const auto& profile) { return profile->client->ready(); })) { m_syncTimer->start(); }
	if (!m_root.isEmpty()) { m_automaticTimer->start(); }
}

bool CodeLanguagePanel::synchronizeProfile(Profile& profile)
{
	if (!profile.client->ready() || !snapshots) { return false; }
	// A document that cannot be shared is left out and named in the status;
	// requests on it use the built-in index instead of ending the connection.
	QStringList skipped, refused;
	const auto documents = snapshots(profile.values.value(QStringLiteral("language")).toString().trimmed(), extensionList(profile.values), &skipped);
	const QString error = profile.client->synchronize(documents, &refused);
	skipped += refused;
	const bool changedUnshared = skipped != profile.unshared;
	profile.unshared = skipped;
	if (!error.isEmpty()) { profile.syncError = error; refresh(); return false; }
	if (changedUnshared) { refresh(); }
	return true;
}

bool CodeLanguagePanel::synchronizeNow()
{
	m_syncTimer->stop();
	const LanguageServerClient* current = client();
	bool synchronized = false;
	for (const auto& profile : std::as_const(m_profiles)) {
		if (!profile->client->ready()) { continue; }
		const bool done = synchronizeProfile(*profile);
		if (profile->client == current) { synchronized = done; }
	}
	return synchronized;
}

void CodeLanguagePanel::documentSaved(const QString& path, const QString& text)
{
	for (const auto& profile : std::as_const(m_profiles)) {
		if (synchronizeProfile(*profile)) { profile->client->documentSaved(path, text); }
	}
	refresh();
}

int CodeLanguagePanel::autoRestartAttempt() const
{
	return autoRestartAttempt(client());
}

int CodeLanguagePanel::autoRestartAttempt(const LanguageServerClient* client) const
{
	const Profile* profile = profileOf(client);
	return profile ? profile->automaticAttempt : 0;
}

bool CodeLanguagePanel::startedAutomatically(const LanguageServerClient* client) const
{
	const Profile* profile = profileOf(client);
	return profile && profile->startedAutomatically;
}

QStringList CodeLanguagePanel::unsharedDocuments() const
{
	return shown().unshared;
}

void CodeLanguagePanel::refreshProgress(Profile& profile)
{
	const auto work = profile.client->progress();
	if (work.isEmpty()) {
		if (profile.workToken) { studioWorkTracker().end(profile.workToken); profile.workToken = 0; }
		return;
	}
	const auto& first = work.first();
	const QString label = first.title.isEmpty() ? tr("Language server") : first.title;
	const OperationProgress amount = first.percentage >= 0 ? OperationProgress {first.percentage, 100} : OperationProgress {};
	if (!profile.workToken) { profile.workToken = studioWorkTracker().begin(label, amount); }
	else { studioWorkTracker().update(profile.workToken, label, amount); }
}

void CodeLanguagePanel::appendLog()
{
	const Profile& profile = shown();
	if (m_logProfile != profile.id) {
		// Another profile's log: shown from its start.
		m_log->clear();
		m_logProfile = profile.id;
		m_logSeen = 0;
	}
	const quint64 serial = profile.client->logSerial();
	if (serial == m_logSeen) { return; }
	const QStringList lines = profile.client->logLines();
	const qsizetype fresh = qsizetype(std::min<quint64>(serial - m_logSeen, quint64(lines.size())));
	m_logSeen = serial;
	if (fresh <= 0) { return; }
	auto* bar = m_log->verticalScrollBar();
	const bool following = bar->value() >= bar->maximum();
	const int place = bar->value();
	m_log->appendPlainText(lines.mid(lines.size() - fresh).join(QLatin1Char('\n')));
	bar->setValue(following ? bar->maximum() : place);
}

QString CodeLanguagePanel::profileLabel(const Profile& profile) const
{
	if (profile.fallback) { return tr("Studio default"); }
	const QString language = profile.values.value(QStringLiteral("language")).toString().trimmed();
	const QString program = QFileInfo(profile.values.value(QStringLiteral("program")).toString()).completeBaseName();
	if (program.isEmpty()) { return language.isEmpty() ? tr("New profile") : tr("%1, no program chosen").arg(language); }
	return tr("%1 · %2").arg(language.isEmpty() ? tr("any language") : language, program);
}

void CodeLanguagePanel::refreshProfileNames()
{
	const QSignalBlocker blocker(m_profile);
	while (m_profile->count() > m_profiles.size()) { m_profile->removeItem(m_profile->count() - 1); }
	while (m_profile->count() < m_profiles.size()) { m_profile->addItem(QString()); }
	for (int index = 0; index < m_profiles.size(); ++index) {
		const Profile& profile = *m_profiles.at(index);
		const QString state = profile.client->state();
		// The state in words beside the name, not only in colour.
		const QString text = running(state) || state == QStringLiteral("failed") ? tr("%1 (%2)").arg(profileLabel(profile), languageServerStateLabel(state)) : profileLabel(profile);
		if (m_profile->itemText(index) != text) { m_profile->setItemText(index, text); }
	}
	if (m_profile->currentIndex() != m_current) { m_profile->setCurrentIndex(m_current); }
}

void CodeLanguagePanel::refresh()
{
	Profile& profile = shown();
	LanguageServerClient* current = profile.client;
	const QString state = current->state();
	const bool active = running(state);
	for (QWidget* field : QVector<QWidget*> {m_program, m_language, m_extensions, m_arguments, m_initializationOptions, m_serverSettings, m_browse}) { field->setEnabled(!active); }
	m_connect->setEnabled(!active && !m_root.isEmpty()); m_disconnect->setEnabled((active && state != QStringLiteral("stopping")) || profile.restartTimer->isActive());
	m_refreshDiagnostics->setVisible(current->ready() && current->supportsPullDiagnostics());
	const auto work = current->progress();
	const int percentage = work.isEmpty() ? -1 : work.first().percentage;
	m_progress->setVisible((active && (!current->ready() || current->pendingRequests() > 0 || !work.isEmpty())) || profile.restartTimer->isActive() || profile.checking);
	if (percentage >= 0) { m_progress->setRange(0, 100); m_progress->setValue(percentage); }
	else { m_progress->setRange(0, 0); }
	QString text = languageServerStateLabel(state);
	if (!current->serverName().isEmpty()) { text += QStringLiteral(" · ") + current->serverName(); }
	if (current->ready()) {
		text += tr(" · Shared documents: %1").arg(current->synchronizedDocuments());
		text += current->supportsPullDiagnostics() ? tr(" · Diagnostics requested by the editor") : tr(" · Diagnostics published by the server");
	}
	for (const auto& item : work) {
		QString line = item.title.isEmpty() ? tr("Working") : item.title;
		if (item.percentage >= 0) { line += tr(" · %1%").arg(item.percentage); }
		if (!item.message.isEmpty()) { line += QStringLiteral(" · ") + item.message; }
		text += QLatin1Char('\n') + line;
	}
	if (m_root.isEmpty()) { text += tr(" · Open a project to connect."); }
	else { text += QStringLiteral("\n") + QDir::toNativeSeparators(m_root); }
	if (!profile.unshared.isEmpty() && current->ready()) {
		QStringList names;
		for (const auto& path : profile.unshared.mid(0, 5)) { names << QFileInfo(path).fileName(); }
		if (profile.unshared.size() > 5) { names << QStringLiteral("…"); }
		text += QLatin1Char('\n') + tr("%n open file(s) not shared with the server (read-only, linked, too large or over the limits); they use the built-in index: %1", nullptr, int(profile.unshared.size()))
			.arg(names.join(QStringLiteral(", ")));
	}
	if (!current->error().isEmpty()) { text += QLatin1Char('\n') + current->error(); }
	if (!profile.restartNote.isEmpty()) { text += QLatin1Char('\n') + profile.restartNote; }
	if (!profile.syncError.isEmpty()) { text += QLatin1Char('\n') + profile.syncError; }
	if (!profile.automaticNote.isEmpty()) { text += QLatin1Char('\n') + profile.automaticNote; }
	// The project's other connections, so none runs unseen.
	QStringList others;
	for (const auto& other : std::as_const(m_profiles)) {
		if (other.get() != &profile && running(other->client->state())) { others << tr("%1: %2").arg(profileLabel(*other), languageServerStateLabel(other->client->state())); }
	}
	if (!others.isEmpty()) { text += QLatin1Char('\n') + tr("Also connected: %1").arg(others.join(QStringLiteral("; "))); }
	if (m_status->text() != text) { m_status->setText(text); }
	// Connect automatically and what it has approved.
	{
		const QSignalBlocker blocker(m_automatic);
		m_automatic->setChecked(profile.values.contains(QStringLiteral("automatic")));
	}
	m_automatic->setEnabled(!m_root.isEmpty() && !profile.checking);
	const QJsonObject approval = profile.values.value(QStringLiteral("automatic")).toObject();
	const QString sha256 = approval.value(QStringLiteral("sha256")).toString();
	const QString approvalText = profile.checking ? tr("Reading the program's SHA-256…")
		: !sha256.isEmpty() ? tr("Approved for automatic connection: %1 (SHA-256 %2…). It starts when this project opens a file it reads.")
			.arg(QDir::toNativeSeparators(approval.value(QStringLiteral("program")).toString()), sha256.left(16))
		: QString();
	if (m_approval->text() != approvalText) { m_approval->setText(approvalText); m_approval->setAccessibleDescription(approvalText); }
	m_approval->setVisible(!approvalText.isEmpty());
	m_addProfile->setEnabled(!m_root.isEmpty() && m_profiles.size() < profileLimit);
	m_removeProfile->setEnabled(!m_root.isEmpty() && !active && (!profile.fallback || m_profiles.size() > 1));
	refreshProfileNames();
	appendLog();
	const bool busy = std::any_of(m_profiles.cbegin(), m_profiles.cend(), [](const auto& other) {
		return running(other->client->state()) || other->restartTimer->isActive() || other->checking;
	});
	if (busy) { if (!m_refreshTimer->isActive()) { m_refreshTimer->start(); } }
	else { m_refreshTimer->stop(); }
}

} // namespace slopstudio
