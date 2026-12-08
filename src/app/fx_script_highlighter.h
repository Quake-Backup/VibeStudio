#pragma once

// Syntax highlighter for Doom 3 .fx/.prt, Quake 4 BSE, Raven/CoD .efx and
// idTech 3 .particle scripts.

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

namespace slopstudio {

class FxScriptHighlighter final : public QSyntaxHighlighter {
	Q_OBJECT

public:
	explicit FxScriptHighlighter(QTextDocument* parent = nullptr);
	void refreshTheme();

protected:
	void highlightBlock(const QString& text) override;

private:
	struct Rule {
		QRegularExpression pattern;
		QTextCharFormat format;
	};

	QVector<Rule> m_rules;
	QTextCharFormat m_commentFormat;
};

} // namespace slopstudio
