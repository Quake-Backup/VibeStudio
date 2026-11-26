#pragma once

#include "core/project_text_search.h"
#include "core/language_references.h"

#include <QWidget>

#include <functional>
#include <memory>
#include <optional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTimer;

namespace slopstudio {

class ProjectSearchPanel final : public QWidget {
	Q_OBJECT
public:
	explicit ProjectSearchPanel(QWidget* parent = nullptr);
	~ProjectSearchPanel() override;
	void setRootPath(const QString& path);
	void startSearch();
	void startSearch(const AssetTextSearchRequest& request);
	// The built-in Find All References and rename: a whole-word search whose
	// rows each say code, comment or string, with the definition first. A
	// rename (request.search.replace) shows Include comments and strings,
	// which starts out as the request has it and prepares the preview again
	// when toggled.
	void startCodeReferences(const CodeTextReferenceRequest& request);
	// What each result row is ("definition", "code", "comment", "string"), or
	// empty for an ordinary search.
	[[nodiscard]] QStringList resultContexts() const;
	void cancel();
	// Protocol phase followed by background preparation of source previews.
	// The token prevents an obsolete reply from replacing a newer search.
	quint64 beginReferences(const QString& root, const QString& symbol, const QString& provider, std::function<void()> cancel, bool rename = false);
	void finishReferences(quint64 token, LanguageReferenceRequest request);
	void finishRename(quint64 token, LanguageRenameRequest request);
	quint64 beginCodeActions(const QString& root, const QString& provider, std::function<void()> cancel);
	void finishLanguageEdits(quint64 token, LanguageWorkspaceEditRequest request);
	bool semanticRequestCurrent(quint64 token) const { return m_waitingReferences && token == m_generation; }
	void invalidateReferences(const QString& reason);
	[[nodiscard]] bool referencesActive() const;
	// Apply is an explicit action over the visible, current preview.
	void applyPreview();
	[[nodiscard]] bool busy() const;
	[[nodiscard]] const AssetTextSearchReport& report() const;
	[[nodiscard]] QLineEdit* findField() const;
	[[nodiscard]] QLineEdit* replaceField() const;
	[[nodiscard]] QListWidget* resultsList() const;

	std::function<void(const AssetTextMatch&)> openMatch;
	// Captured on the GUI thread before the worker starts.
	std::function<QVector<AssetTextBuffer>()> captureBuffers;
	// Finish deferred editor edits on the GUI thread while the progress dialog
	// still protects the batch. The host revalidates every snapshot first.
	std::function<void(AssetTextSearchReport&)> applyBuffers;
	// Runs on the GUI thread immediately before writing; returns why a batch
	// is blocked (changed snapshots, a different project), or an empty string.
	std::function<QString(const AssetTextSearchReport&)> beforeApply;
	std::function<void(bool applying)> operationStarted;
	std::function<void(const AssetTextSearchReport&)> operationFinished;

private:
	struct Work;
	quint64 beginLanguageRequest(const QString& root, const QString& symbol, const QString& provider, std::function<void()> cancel, bool rename, const QString& actionTitle);
	void launch(AssetTextSearchRequest request, bool applying, std::optional<LanguageReferenceRequest> references = {}, std::optional<LanguageWorkspaceEditRequest> edits = {},
		std::optional<CodeTextReferenceRequest> codeReferences = {});
	// Sets the search fields to describe `request`, as the results will.
	void showRequest(const AssetTextSearchRequest& request);
	void setSearchControlsEnabled(bool enabled);
	void invalidatePreview();
	// Why the find text cannot be searched as typed (an expression that does
	// not compile), or an empty string.
	[[nodiscard]] QString patternError() const;
	void updateButtons();
	void presentReport();
	void showMatchDetails();

	QString m_root;
	AssetTextSearchReport m_report;
	// For a built-in reference list or rename: the request (prepared again
	// when Include comments and strings changes) and each row's context.
	std::optional<CodeTextReferenceRequest> m_codeReferences;
	QStringList m_contexts;
	int m_commentsLeftOut = 0;
	int m_stringsLeftOut = 0;
	QCheckBox* m_includeCommentsStrings = nullptr;
	std::shared_ptr<Work> m_work;
	quint64 m_generation = 0;
	bool m_previewCurrent = false;
	bool m_waitingReferences = false;
	std::function<void()> m_cancelReferences;
	QLineEdit* m_find = nullptr;
	QLineEdit* m_replace = nullptr;
	QCheckBox* m_replaceEnabled = nullptr;
	QCheckBox* m_caseSensitive = nullptr;
	QCheckBox* m_wholeWords = nullptr;
	QCheckBox* m_regularExpression = nullptr;
	QLineEdit* m_include = nullptr;
	QLineEdit* m_exclude = nullptr;
	QLabel* m_context = nullptr;
	QLabel* m_status = nullptr;
	QProgressBar* m_progress = nullptr;
	QPushButton* m_search = nullptr;
	QPushButton* m_cancel = nullptr;
	QPushButton* m_apply = nullptr;
	QListWidget* m_results = nullptr;
	QPlainTextEdit* m_details = nullptr;
	QTimer* m_progressTimer = nullptr;
};

} // namespace slopstudio
