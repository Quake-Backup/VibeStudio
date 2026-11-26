#include "app/code_language_panel.h"
#include "app/studio_progress.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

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
} // namespace

CodeLanguagePanel::CodeLanguagePanel(QWidget* parent) : QWidget(parent), m_client(new LanguageServerClient(this))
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
	m_extensions = new QLineEdit(QStringLiteral("c;cc;cpp;cxx;h;hh;hpp;hxx"));
	m_extensions->setObjectName(QStringLiteral("languageServerExtensions")); m_extensions->setAccessibleName(tr("Language server file extensions"));
	m_extensions->setToolTip(tr("Semicolon-separated file extensions. Only matching named documents inside this project are shared."));
	auto* extensionsLabel = new QLabel(tr("File e&xtensions")); extensionsLabel->setBuddy(m_extensions);
	form->addRow(extensionsLabel, m_extensions);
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
	connect(m_refreshDiagnostics, &QPushButton::clicked, this, [this]() { if (synchronizeNow()) { m_client->refreshDiagnostics(); refresh(); } });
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
	m_syncTimer = new QTimer(this); m_syncTimer->setSingleShot(true); m_syncTimer->setInterval(250);
	connect(m_syncTimer, &QTimer::timeout, this, [this]() { synchronizeNow(); });
	m_refreshTimer = new QTimer(this); m_refreshTimer->setInterval(300);
	connect(m_refreshTimer, &QTimer::timeout, this, [this]() { refresh(); });
	m_restartTimer = new QTimer(this); m_restartTimer->setSingleShot(true);
	connect(m_restartTimer, &QTimer::timeout, this, [this]() {
		const QString state = m_client->state();
		if (state == QStringLiteral("failed") || state == QStringLiteral("stopped")) { startServer(m_pendingAttempt); }
	});
	m_client->changed = [this]() {
		const QString state = m_client->state();
		if (state == QStringLiteral("failed") && m_client->exitedUnexpectedly()) { scheduleAutoRestart(); }
		if (state == QStringLiteral("ready")) { m_restartNote.clear(); }
		refresh();
		if (m_client->ready()) { scheduleSync(); }
		if (connectionChanged) { connectionChanged(); }
		if (state == QStringLiteral("stopped") && m_restartRequested) {
			m_restartRequested = false;
			QTimer::singleShot(0, this, [this]() { if (m_client->state() == QStringLiteral("stopped")) { connectServer(); } });
		}
	};
	m_client->progressChanged = [this]() { refreshProgress(); refresh(); if (progressChanged) { progressChanged(); } };
	refresh();
}
CodeLanguagePanel::~CodeLanguagePanel()
{
	m_client->changed = {}; m_client->progressChanged = {};
	if (m_workToken) { studioWorkTracker().end(m_workToken); m_workToken = 0; }
}
void CodeLanguagePanel::setRootPath(const QString& root)
{
	const QString path = root.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(root).absoluteFilePath());
	if (m_root == path) { return; }
	// Another project: the old connection ends and does not restart itself.
	m_root = path; m_syncError.clear(); m_unshared.clear(); m_syncTimer->stop();
	m_restartTimer->stop(); m_restartTimes.clear(); m_restartNote.clear(); m_restartRequested = false; m_automaticAttempt = 0;
	m_client->stop(); refresh();
}
void CodeLanguagePanel::setPreferences(const QJsonObject& preferences)
{
	if (m_client->state() != QStringLiteral("stopped") && m_client->state() != QStringLiteral("failed")) { return; }
	m_program->setText(preferences.value(QStringLiteral("program")).toString());
	m_language->setText(preferences.value(QStringLiteral("language")).toString(QStringLiteral("cpp")));
	m_extensions->setText(preferences.value(QStringLiteral("extensions")).toString(QStringLiteral("c;cc;cpp;cxx;h;hh;hpp;hxx")));
	QStringList arguments;
	for (const auto& argument : preferences.value(QStringLiteral("arguments")).toArray()) { if (argument.isString()) { arguments << argument.toString(); } }
	m_arguments->setPlainText(arguments.join(QLatin1Char('\n')));
	m_initializationOptions->setPlainText(jsonObjectText(preferences.value(QStringLiteral("initializationOptions"))));
	m_serverSettings->setPlainText(jsonObjectText(preferences.value(QStringLiteral("settings"))));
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
void CodeLanguagePanel::connectServer()
{
	// The user's own start: earlier crashes no longer count against restarts.
	m_restartTimer->stop(); m_restartTimes.clear(); m_restartNote.clear();
	startServer(0);
}
void CodeLanguagePanel::startServer(int automaticAttempt)
{
	const auto values = preferences();
	static const QRegularExpression language(QStringLiteral("^[A-Za-z][A-Za-z0-9_+.-]{0,63}$"));
	static const QRegularExpression extensions(QStringLiteral("^[A-Za-z0-9_+.-]+(?:;[A-Za-z0-9_+.-]+)*$"));
	if (!language.match(m_language->text().trimmed()).hasMatch() || !extensions.match(m_extensions->text().trimmed()).hasMatch() || m_extensions->text().size() > 512) {
		m_syncError = tr("Enter a language identifier and semicolon-separated file extensions."); refresh(); return;
	}
	LanguageServerConfig config; config.program = values.value(QStringLiteral("program")).toString(); config.rootPath = m_root;
	for (const auto& argument : values.value(QStringLiteral("arguments")).toArray()) { config.arguments << argument.toString(); }
	if (!jsonObjectField(m_initializationOptions->toPlainText(), &config.initializationOptions)) {
		m_syncError = tr("Initialization options must be a JSON object, or empty."); refresh(); return;
	}
	if (!jsonObjectField(m_serverSettings->toPlainText(), &config.settings)) {
		m_syncError = tr("Settings must be a JSON object, or empty."); refresh(); return;
	}
	m_syncError.clear(); m_unshared.clear();
	m_automaticAttempt = automaticAttempt;
	if (m_client->start(config) && preferencesChanged && automaticAttempt == 0) { preferencesChanged(values); }
	refresh();
}
void CodeLanguagePanel::disconnectServer()
{
	m_syncTimer->stop(); m_restartTimer->stop(); m_restartRequested = false; m_restartNote.clear(); m_automaticAttempt = 0;
	m_client->stop();
	refresh();
}
void CodeLanguagePanel::restartServer()
{
	m_restartTimer->stop(); m_restartTimes.clear(); m_restartNote.clear();
	const QString state = m_client->state();
	if (state == QStringLiteral("stopped") || state == QStringLiteral("failed")) { connectServer(); return; }
	m_syncTimer->stop(); m_restartRequested = true;
	if (state != QStringLiteral("stopping")) { m_client->stop(); }
}
void CodeLanguagePanel::scheduleAutoRestart()
{
	if (m_root.isEmpty() || m_restartTimer->isActive()) { return; }
	// At most three automatic restarts in three minutes, each a little later
	// than the one before; then the panel says so and waits for the user.
	const qint64 now = m_clock.elapsed();
	m_restartTimes.erase(std::remove_if(m_restartTimes.begin(), m_restartTimes.end(), [now](qint64 at) { return now - at > 180000; }), m_restartTimes.end());
	if (m_restartTimes.size() >= autoRestartLimit) {
		m_restartNote = tr("The server exited unexpectedly %n time(s) in three minutes and was not restarted again. Choose Restart Language Server to try again.", nullptr, int(m_restartTimes.size()) + 1);
		m_automaticAttempt = 0;
		return;
	}
	m_restartTimes << now;
	m_pendingAttempt = int(m_restartTimes.size());
	m_restartNote = tr("The server exited unexpectedly. Restarting it (attempt %1 of %2)…").arg(m_pendingAttempt).arg(autoRestartLimit);
	m_restartTimer->start(500 * (1 << (m_pendingAttempt - 1)));
}
void CodeLanguagePanel::scheduleSync()
{
	if (m_client->ready()) { m_syncTimer->start(); }
}
bool CodeLanguagePanel::synchronizeNow()
{
	m_syncTimer->stop();
	if (!m_client->ready() || !snapshots) { return false; }
	QStringList extensions = m_extensions->text().trimmed().toLower().split(QLatin1Char(';'), Qt::SkipEmptyParts);
	for (auto& extension : extensions) { while (extension.startsWith(QLatin1Char('.'))) { extension.remove(0, 1); } }
	// A document that cannot be shared is left out and named in the status;
	// requests on it use the built-in index instead of ending the connection.
	QStringList skipped, refused;
	const auto documents = snapshots(m_language->text().trimmed(), extensions, &skipped);
	const QString error = m_client->synchronize(documents, &refused);
	skipped += refused;
	const bool changedUnshared = skipped != m_unshared;
	m_unshared = skipped;
	if (!error.isEmpty()) { m_syncError = error; refresh(); return false; }
	if (changedUnshared) { refresh(); }
	return true;
}
void CodeLanguagePanel::documentSaved(const QString& path, const QString& text)
{
	if (synchronizeNow()) { m_client->documentSaved(path, text); refresh(); }
}
void CodeLanguagePanel::refreshProgress()
{
	const auto work = m_client->progress();
	if (work.isEmpty()) {
		if (m_workToken) { studioWorkTracker().end(m_workToken); m_workToken = 0; }
		return;
	}
	const auto& first = work.first();
	const QString label = first.title.isEmpty() ? tr("Language server") : first.title;
	const OperationProgress amount = first.percentage >= 0 ? OperationProgress {first.percentage, 100} : OperationProgress {};
	if (!m_workToken) { m_workToken = studioWorkTracker().begin(label, amount); }
	else { studioWorkTracker().update(m_workToken, label, amount); }
}
void CodeLanguagePanel::appendLog()
{
	const quint64 serial = m_client->logSerial();
	if (serial == m_logSeen) { return; }
	const QStringList lines = m_client->logLines();
	const qsizetype fresh = qsizetype(std::min<quint64>(serial - m_logSeen, quint64(lines.size())));
	m_logSeen = serial;
	if (fresh <= 0) { return; }
	auto* bar = m_log->verticalScrollBar();
	const bool following = bar->value() >= bar->maximum();
	const int place = bar->value();
	m_log->appendPlainText(lines.mid(lines.size() - fresh).join(QLatin1Char('\n')));
	bar->setValue(following ? bar->maximum() : place);
}
void CodeLanguagePanel::refresh()
{
	const QString state = m_client->state();
	const bool active = state != QStringLiteral("stopped") && state != QStringLiteral("failed");
	for (QWidget* field : QVector<QWidget*> {m_program, m_language, m_extensions, m_arguments, m_initializationOptions, m_serverSettings, m_browse}) { field->setEnabled(!active); }
	m_connect->setEnabled(!active && !m_root.isEmpty()); m_disconnect->setEnabled((active && state != QStringLiteral("stopping")) || m_restartTimer->isActive());
	m_refreshDiagnostics->setVisible(m_client->ready() && m_client->supportsPullDiagnostics());
	const auto work = m_client->progress();
	const int percentage = work.isEmpty() ? -1 : work.first().percentage;
	m_progress->setVisible((active && (!m_client->ready() || m_client->pendingRequests() > 0 || !work.isEmpty())) || m_restartTimer->isActive());
	if (percentage >= 0) { m_progress->setRange(0, 100); m_progress->setValue(percentage); }
	else { m_progress->setRange(0, 0); }
	QString text = languageServerStateLabel(state);
	if (!m_client->serverName().isEmpty()) { text += QStringLiteral(" · ") + m_client->serverName(); }
	if (m_client->ready()) {
		text += tr(" · Shared documents: %1").arg(m_client->synchronizedDocuments());
		text += m_client->supportsPullDiagnostics() ? tr(" · Diagnostics requested by the editor") : tr(" · Diagnostics published by the server");
	}
	for (const auto& item : work) {
		QString line = item.title.isEmpty() ? tr("Working") : item.title;
		if (item.percentage >= 0) { line += tr(" · %1%").arg(item.percentage); }
		if (!item.message.isEmpty()) { line += QStringLiteral(" · ") + item.message; }
		text += QLatin1Char('\n') + line;
	}
	if (m_root.isEmpty()) { text += tr(" · Open a project to connect."); }
	else { text += QStringLiteral("\n") + QDir::toNativeSeparators(m_root); }
	if (!m_unshared.isEmpty() && m_client->ready()) {
		QStringList names;
		for (const auto& path : m_unshared.mid(0, 5)) { names << QFileInfo(path).fileName(); }
		if (m_unshared.size() > 5) { names << QStringLiteral("…"); }
		text += QLatin1Char('\n') + tr("%n open file(s) not shared with the server (read-only, linked, too large or over the limits); they use the built-in index: %1", nullptr, int(m_unshared.size()))
			.arg(names.join(QStringLiteral(", ")));
	}
	if (!m_client->error().isEmpty()) { text += QLatin1Char('\n') + m_client->error(); }
	if (!m_restartNote.isEmpty()) { text += QLatin1Char('\n') + m_restartNote; }
	if (!m_syncError.isEmpty()) { text += QLatin1Char('\n') + m_syncError; }
	if (m_status->text() != text) { m_status->setText(text); }
	appendLog();
	if (active || m_restartTimer->isActive()) { if (!m_refreshTimer->isActive()) { m_refreshTimer->start(); } }
	else { m_refreshTimer->stop(); }
}

} // namespace slopstudio
