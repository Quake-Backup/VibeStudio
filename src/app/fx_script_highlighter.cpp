#include "app/fx_script_highlighter.h"

#include "app/studio_theme.h"

namespace slopstudio {

FxScriptHighlighter::FxScriptHighlighter(QTextDocument* parent)
	: QSyntaxHighlighter(parent)
{
	refreshTheme();
}

void FxScriptHighlighter::refreshTheme()
{
	const StudioThemeColors& c = currentStudioTheme().colors;
	m_rules.clear();

	QTextCharFormat declFmt;
	declFmt.setForeground(c.accent);
	declFmt.setFontWeight(QFont::DemiBold);
	m_rules.push_back({QRegularExpression(
						   QStringLiteral("\\b(fx|effect|particle|particleSystem|segment|ejector|Particle|OrientedParticle|Line|Tail|Cylinder|"
										  "Electricity|Light|Decal|Emitter|Cloud|Sound|CameraShake|ScreenFlash|FxRunner|Runner)\\b")),
		declFmt});

	QTextCharFormat kwFmt;
	kwFmt.setForeground(c.info);
	m_rules.push_back({QRegularExpression(
						   QStringLiteral("\\b(name|delay|duration|life|lifeTime|restart|cycles|bunching|count|rate|period|material|model|models|"
										  "shaders|sounds|sound|soundShader|playFx|launch|shockwave|shakes|light|decal|sprite|line|oriented|linked|"
										  "debris|spawner|emitter|trail|size|size1|size2|tint|color|color1|color2|rgb|fade|alpha|alpha1|alpha2|"
										  "fadeIn|fadeOut|fadeColor|velocity|velocity1|velocity2|acceleration|gravity|bounce|friction|drag|offset|"
										  "origin|origin1|origin2|position|distribution|direction|orientation|speed|rotation|rotationDelta|rotate|"
										  "angle|axis|length|envelope|start|end|flags|blend|tiling|forks|jitterSize|jitterRate|deviation|locked|"
										  "persist|trackOrigin|noshadows|shadows|bindto|cutOffDistance|cullRange|cullrange|repeatDelay|depthHack|"
										  "customPath|animationFrames|animationRate|entityColor|box|sphere|cylinder|rect|point|cone|outward|linear|"
										  "easein|easeout|bell|halfsin|decay|spike|wave|constant|add|useAlpha|usePhysics)\\b"),
						   QRegularExpression::CaseInsensitiveOption),
		kwFmt});

	QTextCharFormat numFmt;
	numFmt.setForeground(c.warning);
	m_rules.push_back({QRegularExpression(QStringLiteral("(?<![A-Za-z0-9_])-?\\d+(?:\\.\\d+)?\\b")), numFmt});

	QTextCharFormat strFmt;
	strFmt.setForeground(c.success);
	m_rules.push_back({QRegularExpression(QStringLiteral("\"[^\"\\n]*\"")), strFmt});

	m_commentFormat.setForeground(c.textMuted);
	m_commentFormat.setFontItalic(true);
	m_rules.push_back({QRegularExpression(QStringLiteral("//[^\\n]*")), m_commentFormat});

	rehighlight();
}

void FxScriptHighlighter::highlightBlock(const QString& text)
{
	for (const Rule& rule : m_rules) {
		QRegularExpressionMatchIterator it = rule.pattern.globalMatch(text);
		while (it.hasNext()) {
			const QRegularExpressionMatch m = it.next();
			setFormat(static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength()), rule.format);
		}
	}
	// Multi-line /* ... */ comments.
	setCurrentBlockState(0);
	int start = previousBlockState() == 1 ? 0 : static_cast<int>(text.indexOf(QStringLiteral("/*")));
	while (start >= 0) {
		const int end = static_cast<int>(text.indexOf(QStringLiteral("*/"), start + 2));
		int len = 0;
		if (end < 0) {
			setCurrentBlockState(1);
			len = static_cast<int>(text.length()) - start;
		} else {
			len = end - start + 2;
		}
		setFormat(start, len, m_commentFormat);
		start = static_cast<int>(text.indexOf(QStringLiteral("/*"), start + len));
	}
}

} // namespace slopstudio
