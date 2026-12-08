#include "core/fx_script.h"

#include "core/package_archive.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <optional>

namespace slopstudio {

namespace {

struct FxToken {
	QString text;
	int line = 1;
	qsizetype offset = 0;
	qsizetype end = 0;
	bool quoted = false;
	bool newlineBefore = false;
};

QVector<FxToken> tokenizeFx(const QString& text, QVector<FxDiagnostic>* diagnostics = nullptr)
{
	QVector<FxToken> tokens;
	const qsizetype n = text.size();
	qsizetype i = 0;
	int line = 1;
	bool sawNewline = true;

	while (i < n) {
		const QChar ch = text.at(i);
		if (ch == QLatin1Char('\n')) {
			++line;
			++i;
			sawNewline = true;
			continue;
		}
		if (ch.isSpace()) {
			++i;
			continue;
		}
		// Line comment `//`
		if (ch == QLatin1Char('/') && i + 1 < n && text.at(i + 1) == QLatin1Char('/')) {
			i += 2;
			while (i < n && text.at(i) != QLatin1Char('\n')) {
				++i;
			}
			continue;
		}
		// Block comment `/* ... */`
		if (ch == QLatin1Char('/') && i + 1 < n && text.at(i + 1) == QLatin1Char('*')) {
			const int startLine = line;
			i += 2;
			bool closed = false;
			while (i + 1 < n) {
				if (text.at(i) == QLatin1Char('\n')) {
					++line;
					sawNewline = true;
				}
				if (text.at(i) == QLatin1Char('*') && text.at(i + 1) == QLatin1Char('/')) {
					i += 2;
					closed = true;
					break;
				}
				++i;
			}
			if (!closed) {
				i = n;
				if (diagnostics) {
					diagnostics->push_back({FxDiagnosticSeverity::Warning, QStringLiteral("unterminated-comment"),
						QCoreApplication::translate("SlopStudioFxScript", "Block comment opened on line %1 is never closed.").arg(startLine),
						startLine, -1});
				}
			}
			continue;
		}
		// Single-char structural punctuation.
		if (ch == QLatin1Char('{') || ch == QLatin1Char('}') || ch == QLatin1Char('[') || ch == QLatin1Char(']')
			|| ch == QLatin1Char(',') || ch == QLatin1Char(';')) {
			tokens.push_back({QString(ch), line, i, i + 1, false, sawNewline});
			++i;
			sawNewline = false;
			continue;
		}
		// Quoted string.
		if (ch == QLatin1Char('"')) {
			const qsizetype start = i;
			const int startLine = line;
			++i;
			QString value;
			bool closed = false;
			while (i < n) {
				const QChar c = text.at(i);
				if (c == QLatin1Char('"')) {
					++i;
					closed = true;
					break;
				}
				if (c == QLatin1Char('\n')) {
					++line;
					break;
				}
				value.append(c);
				++i;
			}
			if (!closed && diagnostics) {
				diagnostics->push_back({FxDiagnosticSeverity::Error, QStringLiteral("unterminated-string"),
					QCoreApplication::translate("SlopStudioFxScript", "Unterminated quoted string on line %1.").arg(startLine),
					startLine, -1});
			}
			tokens.push_back({value, startLine, start, i, true, sawNewline});
			sawNewline = false;
			continue;
		}
		// Bare word / number / path.
		const qsizetype start = i;
		const int startLine = line;
		while (i < n) {
			const QChar c = text.at(i);
			if (c.isSpace() || c == QLatin1Char('{') || c == QLatin1Char('}') || c == QLatin1Char('[') || c == QLatin1Char(']')
				|| c == QLatin1Char(',') || c == QLatin1Char(';') || c == QLatin1Char('"')) {
				break;
			}
			if (c == QLatin1Char('/') && i + 1 < n && (text.at(i + 1) == QLatin1Char('/') || text.at(i + 1) == QLatin1Char('*'))) {
				break;
			}
			++i;
		}
		tokens.push_back({text.mid(start, i - start), startLine, start, i, false, sawNewline});
		sawNewline = false;
	}
	return tokens;
}

class TokenCursor {
public:
	explicit TokenCursor(const QVector<FxToken>& tokens)
		: m_tokens(tokens)
	{
	}

	[[nodiscard]] bool atEnd() const { return m_pos >= m_tokens.size(); }
	[[nodiscard]] qsizetype position() const { return m_pos; }
	void setPosition(qsizetype pos) { m_pos = std::clamp<qsizetype>(pos, 0, m_tokens.size()); }

	[[nodiscard]] const FxToken* peek(qsizetype offset = 0) const
	{
		const qsizetype idx = m_pos + offset;
		return (idx >= 0 && idx < m_tokens.size()) ? &m_tokens.at(idx) : nullptr;
	}

	const FxToken* next()
	{
		return m_pos < m_tokens.size() ? &m_tokens.at(m_pos++) : nullptr;
	}

	bool consumePunct(QChar ch)
	{
		if (const FxToken* t = peek(); t && !t->quoted && t->text.size() == 1 && t->text.at(0) == ch) {
			++m_pos;
			return true;
		}
		return false;
	}

	void skipSeparators()
	{
		while (const FxToken* t = peek()) {
			if (!t->quoted && (t->text == QLatin1String(",") || t->text == QLatin1String(";"))) {
				++m_pos;
			} else {
				break;
			}
		}
	}

	void skipBlock()
	{
		if (!consumePunct(QLatin1Char('{'))) {
			return;
		}
		int depth = 1;
		while (!atEnd() && depth > 0) {
			const FxToken* t = next();
			if (!t->quoted && t->text == QLatin1String("{")) {
				++depth;
			} else if (!t->quoted && t->text == QLatin1String("}")) {
				--depth;
			}
		}
	}

	// Reads numbers on the same line (ignoring commas between numbers).
	QVector<double> readLineNumbers(int maxCount = 12)
	{
		QVector<double> out;
		while (!atEnd() && out.size() < maxCount) {
			const FxToken* t = peek();
			if (!t) {
				break;
			}
			if (!t->quoted && t->text == QLatin1String(",")) {
				++m_pos;
				continue;
			}
			if (!t->quoted && (t->text == QLatin1String(";") || t->text == QLatin1String("{") || t->text == QLatin1String("}"))) {
				break;
			}
			if (t->newlineBefore && !out.isEmpty()) {
				break;
			}
			bool ok = false;
			const double v = t->text.toDouble(&ok);
			if (!ok) {
				break;
			}
			out.push_back(v);
			++m_pos;
		}
		return out;
	}

	// Reads up to `maxCount` numbers even across commas, stopping at non-numeric or braces/semicolon.
	QVector<double> readNumbers(int maxCount = 12)
	{
		QVector<double> out;
		while (!atEnd() && out.size() < maxCount) {
			const FxToken* t = peek();
			if (!t) {
				break;
			}
			if (!t->quoted && t->text == QLatin1String(",")) {
				++m_pos;
				continue;
			}
			if (!t->quoted && (t->text == QLatin1String(";") || t->text == QLatin1String("{") || t->text == QLatin1String("}"))) {
				break;
			}
			bool ok = false;
			const double v = t->text.toDouble(&ok);
			if (!ok) {
				break;
			}
			out.push_back(v);
			++m_pos;
		}
		return out;
	}

	// Reads string list enclosed in `[ ... ]` (Raven / CoD .efx).
	QStringList readBracketList()
	{
		QStringList items;
		if (!consumePunct(QLatin1Char('['))) {
			return items;
		}
		while (!atEnd()) {
			const FxToken* t = next();
			if (!t) {
				break;
			}
			if (!t->quoted && t->text == QLatin1String("]")) {
				break;
			}
			if (!t->quoted && (t->text == QLatin1String(",") || t->text == QLatin1String(";"))) {
				continue;
			}
			if (!t->text.isEmpty()) {
				items << t->text;
			}
		}
		return items;
	}

	// Reads remainder of tokens on the current line (until newline, `{`, `}`, or `;`).
	QStringList readLineTokens()
	{
		QStringList items;
		while (!atEnd()) {
			const FxToken* t = peek();
			if (!t) {
				break;
			}
			if (t->newlineBefore && !items.isEmpty()) {
				break;
			}
			if (!t->quoted && (t->text == QLatin1String("{") || t->text == QLatin1String("}") || t->text == QLatin1String(";"))) {
				break;
			}
			if (!t->quoted && t->text == QLatin1String(",")) {
				++m_pos;
				continue;
			}
			items << t->text;
			++m_pos;
		}
		return items;
	}

	// Reads Doom 3 `"from" [to "to"]` range (numbers may be quoted or bare).
	FxRange readDoom3Range(double fallback = 0.0)
	{
		FxRange r = FxRange::uniform(fallback);
		const FxToken* first = peek();
		if (!first || (!first->quoted && (first->text == QLatin1String("{") || first->text == QLatin1String("}")))) {
			return r;
		}
		bool ok = false;
		const double a = first->text.toDouble(&ok);
		if (!ok) {
			return r;
		}
		++m_pos;
		r.min = a;
		r.max = a;
		if (const FxToken* mid = peek(); mid && !mid->quoted && mid->text.compare(QStringLiteral("to"), Qt::CaseInsensitive) == 0) {
			++m_pos;
			if (const FxToken* second = peek()) {
				bool ok2 = false;
				const double b = second->text.toDouble(&ok2);
				if (ok2) {
					r.max = b;
					++m_pos;
				}
			}
		}
		return r;
	}

private:
	const QVector<FxToken>& m_tokens;
	qsizetype m_pos = 0;
};

QString formatNum(double value)
{
	if (std::abs(value) < 1e-6) {
		value = 0.0;
	}
	QString s = QString::number(value, 'f', 3);
	while (s.contains(QLatin1Char('.')) && s.endsWith(QLatin1Char('0'))) {
		s.chop(1);
	}
	if (s.endsWith(QLatin1Char('.'))) {
		s.chop(1);
	}
	return s;
}

QString formatRangePair(const FxRange& r, bool commaSeparated)
{
	const QString sep = commaSeparated ? QStringLiteral(", ") : QStringLiteral(" ");
	if (std::abs(r.min - r.max) < 1e-5) {
		return formatNum(r.min);
	}
	return formatNum(r.min) + sep + formatNum(r.max);
}

QString formatVec3(const QVector3D& v, bool commaSeparated)
{
	const QString sep = commaSeparated ? QStringLiteral(", ") : QStringLiteral(" ");
	return formatNum(v.x()) + sep + formatNum(v.y()) + sep + formatNum(v.z());
}

QString defaultEffectNameFromPath(const QString& sourcePath)
{
	if (sourcePath.isEmpty()) {
		return QStringLiteral("effects/untitled");
	}
	QString clean = sourcePath;
	clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
	const qsizetype dot = clean.lastIndexOf(QLatin1Char('.'));
	if (dot > clean.lastIndexOf(QLatin1Char('/'))) {
		clean.truncate(dot);
	}
	const qsizetype fxPos = clean.toLower().indexOf(QStringLiteral("/effects/"));
	if (fxPos >= 0) {
		return clean.mid(fxPos + 1);
	}
	const qsizetype d3Pos = clean.toLower().indexOf(QStringLiteral("/fx/"));
	if (d3Pos >= 0) {
		return clean.mid(d3Pos + 1);
	}
	const QFileInfo info(sourcePath);
	return QStringLiteral("effects/") + info.completeBaseName();
}

FxRange pairToRange(const QVector<double>& nums, double def)
{
	if (nums.isEmpty()) {
		return FxRange::uniform(def);
	}
	if (nums.size() == 1) {
		return FxRange::uniform(nums.at(0));
	}
	return {std::min(nums.at(0), nums.at(1)), std::max(nums.at(0), nums.at(1))};
}

QVector3D numsToVec3(const QVector<double>& nums, int startIndex = 0)
{
	const float x = startIndex < nums.size() ? static_cast<float>(nums.at(startIndex)) : 0.0f;
	const float y = startIndex + 1 < nums.size() ? static_cast<float>(nums.at(startIndex + 1)) : 0.0f;
	const float z = startIndex + 2 < nums.size() ? static_cast<float>(nums.at(startIndex + 2)) : 0.0f;
	return {x, y, z};
}

FxColor numsToColor(const QVector<double>& nums, int startIndex = 0, float defaultAlpha = 1.0f)
{
	FxColor c;
	c.r = startIndex < nums.size() ? static_cast<float>(nums.at(startIndex)) : 1.0f;
	c.g = startIndex + 1 < nums.size() ? static_cast<float>(nums.at(startIndex + 1)) : c.r;
	c.b = startIndex + 2 < nums.size() ? static_cast<float>(nums.at(startIndex + 2)) : c.g;
	c.a = startIndex + 3 < nums.size() ? static_cast<float>(nums.at(startIndex + 3)) : defaultAlpha;
	return c;
}

// ---------------------------------------------------------------------------
// 1. Doom 3 FX (`fx <name> { ... }`)
// ---------------------------------------------------------------------------

FxStage parseDoom3FxAction(TokenCursor& cur, int stageNumber, QVector<FxDiagnostic>& diagnostics)
{
	FxStage stage = makeDefaultFxStage(FxStageKind::Particle, stageNumber);
	stage.name = QStringLiteral("action_%1").arg(stageNumber);
	stage.emissionMode = FxEmissionMode::Single;
	stage.count = FxRange::uniform(1.0);
	stage.duration = FxRange::uniform(1.0);
	stage.life = FxRange::uniform(1.0);
	stage.delay = FxRange::uniform(0.0);
	stage.material.clear();
	stage.model.clear();
	stage.sound.clear();

	const FxToken* open = cur.next(); // `{`
	if (open) {
		stage.sourceLine = open->line;
		stage.startOffset = open->offset;
	}

	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			stage.endOffset = tok->end;
			break;
		}
		if (!tok->quoted && (tok->text == QLatin1String(",") || tok->text == QLatin1String(";"))) {
			continue;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("name")) {
			if (const FxToken* val = cur.next()) {
				stage.name = val->text;
			}
		} else if (key == QStringLiteral("delay")) {
			const auto nums = cur.readLineNumbers(2);
			stage.delay = pairToRange(nums, 0.0);
		} else if (key == QStringLiteral("duration")) {
			const auto nums = cur.readLineNumbers(2);
			stage.duration = pairToRange(nums, 1.0);
			stage.life = stage.duration;
		} else if (key == QStringLiteral("restart")) {
			const auto nums = cur.readLineNumbers(1);
			stage.restart = nums.isEmpty() ? 1.0 : nums.at(0);
			stage.cycles = 0.0;
		} else if (key == QStringLiteral("fadein")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.fadeIn = nums.at(0);
			}
		} else if (key == QStringLiteral("fadeout")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.fadeOut = nums.at(0);
			}
		} else if (key == QStringLiteral("size")) {
			const auto nums = cur.readLineNumbers(2);
			stage.size.start = pairToRange(nums, 32.0);
			stage.size.end = stage.size.start;
		} else if (key == QStringLiteral("offset")) {
			const auto nums = cur.readLineNumbers(3);
			stage.offset = FxVec3Range::uniform(numsToVec3(nums));
		} else if (key == QStringLiteral("axis")) {
			const auto nums = cur.readLineNumbers(3);
			stage.axis = numsToVec3(nums);
		} else if (key == QStringLiteral("angle")) {
			const auto nums = cur.readLineNumbers(3);
			stage.angle = numsToVec3(nums);
		} else if (key == QStringLiteral("random")) {
			const auto nums = cur.readLineNumbers(2);
			if (nums.size() >= 2) {
				stage.delay = {stage.delay.min + nums.at(0), stage.delay.max + nums.at(1)};
			}
		} else if (key == QStringLiteral("fire")) {
			if (const FxToken* val = cur.next()) {
				stage.fireSibling = val->text;
			}
		} else if (key == QStringLiteral("light") || key == QStringLiteral("attachlight")) {
			stage.kind = FxStageKind::Light;
			stage.emissionMode = FxEmissionMode::Single;
			if (const FxToken* mat = cur.next()) {
				stage.material = mat->text;
			}
			const auto nums = cur.readLineNumbers(4);
			if (nums.size() >= 3) {
				stage.color.startMin = {static_cast<float>(nums.at(0)), static_cast<float>(nums.at(1)), static_cast<float>(nums.at(2)), 1.0f};
				stage.color.startMax = stage.color.startMin;
				stage.color.endMin = {stage.color.startMin.r * 0.4f, stage.color.startMin.g * 0.4f, stage.color.startMin.b * 0.4f, 0.0f};
				stage.color.endMax = stage.color.endMin;
			}
			if (nums.size() >= 4) {
				stage.lightRadius.start = FxRange::uniform(nums.at(3));
				stage.lightRadius.end = FxRange::uniform(nums.at(3) * 0.15);
			}
		} else if (key == QStringLiteral("noshadows")) {
			stage.noShadows = true;
		} else if (key == QStringLiteral("particle")) {
			stage.kind = FxStageKind::Particle;
			stage.emissionMode = FxEmissionMode::Burst;
			stage.count = {18.0, 26.0};
			if (const FxToken* val = cur.next()) {
				stage.material = val->text;
				if (val->text.endsWith(QStringLiteral(".prt"), Qt::CaseInsensitive)) {
					stage.subEffect = val->text;
				}
			}
		} else if (key == QStringLiteral("model")) {
			stage.kind = FxStageKind::Model;
			stage.emissionMode = FxEmissionMode::Single;
			stage.count = FxRange::uniform(1.0);
			if (const FxToken* val = cur.next()) {
				stage.model = val->text;
				if (val->text.endsWith(QStringLiteral(".prt"), Qt::CaseInsensitive)) {
					stage.kind = FxStageKind::Particle;
					stage.emissionMode = FxEmissionMode::Burst;
					stage.count = {20.0, 28.0};
					stage.subEffect = val->text;
				}
			}
		} else if (key == QStringLiteral("decal")) {
			stage.kind = FxStageKind::Decal;
			stage.emissionMode = FxEmissionMode::Single;
			stage.blend = FxBlendMode::Alpha;
			stage.orientation = FxOrientation::DecalSurface;
			if (const FxToken* val = cur.next()) {
				stage.material = val->text;
			}
		} else if (key == QStringLiteral("sound")) {
			stage.kind = FxStageKind::Sound;
			stage.emissionMode = FxEmissionMode::Single;
			if (const FxToken* val = cur.next()) {
				stage.sound = val->text;
			}
		} else if (key == QStringLiteral("launch") || key == QStringLiteral("shockwave") || key == QStringLiteral("attachentity")) {
			stage.kind = key == QStringLiteral("shockwave") ? FxStageKind::OrientedSprite : FxStageKind::SubEffect;
			stage.emissionMode = FxEmissionMode::Single;
			if (const FxToken* val = cur.next()) {
				stage.subEffect = val->text;
			}
			if (key == QStringLiteral("shockwave")) {
				stage.orientation = FxOrientation::AxisZ;
				stage.size = {FxRange::uniform(12.0), FxRange::uniform(96.0), FxCurveKind::EaseOut};
			}
		} else if (key == QStringLiteral("shakes")) {
			const auto nums = cur.readLineNumbers(5);
			if (stage.sound.isEmpty() && stage.material.isEmpty() && stage.model.isEmpty()) {
				stage.kind = FxStageKind::CameraShake;
			}
			if (!nums.isEmpty()) {
				stage.shakeAmplitude = nums.size() >= 2 ? nums.at(1) : std::max(2.0, nums.at(0) * 12.0);
			}
			if (nums.size() >= 3) {
				stage.shakeDistance = nums.at(2);
			}
		} else if (key == QStringLiteral("trackorigin")) {
			stage.trackOrigin = true;
			stage.locked = true;
		} else if (key == QStringLiteral("usemodel") || key == QStringLiteral("uselight") || key == QStringLiteral("ignoremaster")
			|| key == QStringLiteral("explicitaxis") || key == QStringLiteral("soundstarted") || key == QStringLiteral("nosound")) {
			const QStringList rest = cur.readLineTokens();
			stage.extraProperties.push_back({tok->text, rest.join(QLatin1Char(' '))});
		} else if (!tok->quoted && tok->text == QLatin1String("{")) {
			cur.setPosition(cur.position() - 1);
			cur.skipBlock();
			diagnostics.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("unexpected-nested-block"),
				QCoreApplication::translate("SlopStudioFxScript", "Unexpected nested block inside Doom 3 FX action on line %1.").arg(tok->line),
				tok->line, stageNumber - 1});
		} else {
			const QStringList rest = cur.readLineTokens();
			stage.extraProperties.push_back({tok->text, rest.join(QLatin1Char(' '))});
		}
	}
	return stage;
}

void parseDoom3FxDocument(const QVector<FxToken>& tokens, FxDocument& doc)
{
	TokenCursor cur(tokens);
	while (!cur.atEnd()) {
		const FxToken* first = cur.next();
		if (!first) {
			break;
		}
		if (!first->quoted && (first->text == QLatin1String(";") || first->text == QLatin1String(","))) {
			continue;
		}
		qsizetype defStart = first->offset;
		int startLine = first->line;
		QString name;
		if (!first->quoted && first->text.compare(QStringLiteral("fx"), Qt::CaseInsensitive) == 0) {
			const FxToken* nameTok = cur.next();
			if (!nameTok) {
				break;
			}
			name = nameTok->text;
		} else if (const FxToken* nextTok = cur.peek(); nextTok && !nextTok->quoted && nextTok->text == QLatin1String("{")) {
			name = first->text;
		} else {
			continue;
		}
		if (!cur.consumePunct(QLatin1Char('{'))) {
			doc.diagnostics.push_back({FxDiagnosticSeverity::Error, QStringLiteral("missing-brace"),
				QCoreApplication::translate("SlopStudioFxScript", "Expected '{' after Doom 3 FX declaration '%1' on line %2.").arg(name).arg(startLine),
				startLine, -1});
			continue;
		}
		FxDefinition def;
		def.name = name;
		def.system = FxSystem::Doom3Fx;
		def.sourcePath = doc.sourcePath;
		def.startLine = startLine;
		def.startOffset = defStart;

		while (!cur.atEnd()) {
			const FxToken* tok = cur.peek();
			if (!tok) {
				break;
			}
			if (!tok->quoted && tok->text == QLatin1String("}")) {
				cur.next();
				def.endLine = tok->line;
				def.endOffset = tok->end;
				break;
			}
			if (!tok->quoted && tok->text == QLatin1String("{")) {
				def.stages.push_back(parseDoom3FxAction(cur, static_cast<int>(def.stages.size()) + 1, def.diagnostics));
				continue;
			}
			cur.next();
			if (tok->text.compare(QStringLiteral("bindto"), Qt::CaseInsensitive) == 0) {
				if (const FxToken* joint = cur.next()) {
					def.bindTo = joint->text;
				}
			}
		}
		doc.effects.push_back(std::move(def));
	}
}

// ---------------------------------------------------------------------------
// 2. Doom 3 Particle Declaration (`particle <name> { ... }`)
// ---------------------------------------------------------------------------

FxStage parseDoom3PrtStage(TokenCursor& cur, int stageNumber)
{
	FxStage stage = makeDefaultFxStage(FxStageKind::Particle, stageNumber);
	stage.name = QStringLiteral("stage_%1").arg(stageNumber);
	stage.emissionMode = FxEmissionMode::Burst;
	stage.directionMode = FxDirectionMode::Cone;
	stage.distribution = FxDistributionShape::Point;
	stage.blend = FxBlendMode::Additive;
	stage.material.clear();

	const FxToken* open = cur.next();
	if (open) {
		stage.sourceLine = open->line;
		stage.startOffset = open->offset;
	}

	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			stage.endOffset = tok->end;
			break;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("count")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.count = FxRange::uniform(nums.at(0));
			}
		} else if (key == QStringLiteral("material")) {
			if (const FxToken* val = cur.next()) {
				stage.material = val->text;
			}
		} else if (key == QStringLiteral("time")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.duration = FxRange::uniform(nums.at(0));
				stage.life = stage.duration;
			}
		} else if (key == QStringLiteral("cycles")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.cycles = nums.at(0);
			}
		} else if (key == QStringLiteral("timeoffset")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.delay = FxRange::uniform(std::max(0.0, nums.at(0)));
			}
		} else if (key == QStringLiteral("deadtime")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.restart = nums.at(0);
			}
		} else if (key == QStringLiteral("bunching")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.bunching = std::clamp(nums.at(0), 0.0, 1.0);
				stage.emissionMode = stage.bunching < 0.85 ? FxEmissionMode::Continuous : FxEmissionMode::Burst;
			}
		} else if (key == QStringLiteral("distribution")) {
			if (const FxToken* shapeTok = cur.next()) {
				(void)fxDistributionShapeFromId(shapeTok->text, &stage.distribution);
				const auto nums = cur.readLineNumbers(4);
				stage.distributionSize = numsToVec3(nums);
				if (nums.size() >= 4) {
					stage.ringFraction = nums.at(3);
				}
			}
		} else if (key == QStringLiteral("direction")) {
			if (const FxToken* dirTok = cur.next()) {
				const QString d = dirTok->text.toLower();
				const auto nums = cur.readLineNumbers(2);
				if (d == QStringLiteral("cone")) {
					stage.directionMode = FxDirectionMode::Cone;
					if (!nums.isEmpty()) {
						stage.coneAngle = nums.at(0);
					}
				} else if (d == QStringLiteral("outward")) {
					stage.directionMode = FxDirectionMode::Outward;
					if (!nums.isEmpty()) {
						stage.outwardBias = nums.at(0);
					}
				}
			}
		} else if (key == QStringLiteral("orientation")) {
			if (const FxToken* oriTok = cur.next()) {
				(void)fxOrientationFromId(oriTok->text, &stage.orientation);
				if (stage.orientation == FxOrientation::Aimed) {
					stage.kind = FxStageKind::Tail;
					cur.readLineNumbers(2);
				} else if (stage.orientation == FxOrientation::AxisX || stage.orientation == FxOrientation::AxisY
					|| stage.orientation == FxOrientation::AxisZ) {
					stage.kind = FxStageKind::OrientedSprite;
				}
			}
		} else if (key == QStringLiteral("speed")) {
			const FxRange r = cur.readDoom3Range(60.0);
			stage.speed = {std::min(r.min, r.max), std::max(r.min, r.max)};
		} else if (key == QStringLiteral("size")) {
			const FxRange r = cur.readDoom3Range(8.0);
			stage.size.start = FxRange::uniform(r.min);
			stage.size.end = FxRange::uniform(r.max);
		} else if (key == QStringLiteral("aspect")) {
			const FxRange r = cur.readDoom3Range(1.0);
			stage.aspect.start = FxRange::uniform(r.min);
			stage.aspect.end = FxRange::uniform(r.max);
		} else if (key == QStringLiteral("rotation")) {
			const FxRange r = cur.readDoom3Range(0.0);
			stage.rotationSpeed = r;
		} else if (key == QStringLiteral("angle")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.rotation = FxRange::uniform(nums.at(0));
			}
		} else if (key == QStringLiteral("fadein")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.fadeIn = nums.at(0);
			}
		} else if (key == QStringLiteral("fadeout")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.fadeOut = nums.at(0);
			}
		} else if (key == QStringLiteral("color")) {
			const auto nums = cur.readLineNumbers(4);
			stage.color.startMin = numsToColor(nums);
			stage.color.startMax = stage.color.startMin;
			stage.alpha.start = FxRange::uniform(stage.color.startMin.a);
		} else if (key == QStringLiteral("fadecolor")) {
			const auto nums = cur.readLineNumbers(4);
			stage.color.endMin = numsToColor(nums, 0, 0.0f);
			stage.color.endMax = stage.color.endMin;
			stage.alpha.end = FxRange::uniform(stage.color.endMin.a);
		} else if (key == QStringLiteral("offset")) {
			const auto nums = cur.readLineNumbers(3);
			stage.offset = FxVec3Range::uniform(numsToVec3(nums));
		} else if (key == QStringLiteral("gravity")) {
			if (const FxToken* maybeWorld = cur.peek(); maybeWorld && maybeWorld->text.compare(QStringLiteral("world"), Qt::CaseInsensitive) == 0) {
				cur.next();
			}
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.gravity = FxRange::uniform(nums.at(0));
			}
		} else if (key == QStringLiteral("animationframes")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.animFrames = static_cast<int>(nums.at(0));
			}
		} else if (key == QStringLiteral("animationrate")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.animRate = nums.at(0);
			}
		} else if (key == QStringLiteral("entitycolor")) {
			stage.useEntityColor = true;
		} else if (key == QStringLiteral("custompath")) {
			if (const FxToken* pathTok = cur.next()) {
				(void)fxCustomPathFromId(pathTok->text, &stage.customPath);
				const auto nums = cur.readLineNumbers(6);
				if (!nums.isEmpty()) {
					stage.pathRadius = std::abs(nums.at(0));
				}
				if (nums.size() >= 3) {
					stage.pathSpeed = std::max(0.25, std::abs(nums.at(2)));
				}
			}
		} else if (key == QStringLiteral("worldgravity")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.gravity = FxRange::uniform(nums.at(0));
			}
		} else {
			const QStringList rest = cur.readLineTokens();
			stage.extraProperties.push_back({tok->text, rest.join(QLatin1Char(' '))});
		}
	}
	if (stage.emissionMode == FxEmissionMode::Continuous && stage.duration.max > 0.01) {
		stage.rate = FxRange::uniform(std::max(1.0, stage.count.max / stage.duration.max));
	}
	return stage;
}

void parseDoom3PrtDocument(const QVector<FxToken>& tokens, FxDocument& doc)
{
	TokenCursor cur(tokens);
	while (!cur.atEnd()) {
		const FxToken* first = cur.next();
		if (!first) {
			break;
		}
		qsizetype defStart = first->offset;
		int startLine = first->line;
		QString name;
		if (!first->quoted && first->text.compare(QStringLiteral("particle"), Qt::CaseInsensitive) == 0) {
			const FxToken* nameTok = cur.next();
			if (!nameTok) {
				break;
			}
			name = nameTok->text;
		} else if (const FxToken* nextTok = cur.peek(); nextTok && !nextTok->quoted && nextTok->text == QLatin1String("{")) {
			name = first->text;
		} else {
			continue;
		}
		if (!cur.consumePunct(QLatin1Char('{'))) {
			continue;
		}
		FxDefinition def;
		def.name = name;
		def.system = FxSystem::Doom3Particle;
		def.sourcePath = doc.sourcePath;
		def.startLine = startLine;
		def.startOffset = defStart;

		while (!cur.atEnd()) {
			const FxToken* tok = cur.peek();
			if (!tok) {
				break;
			}
			if (!tok->quoted && tok->text == QLatin1String("}")) {
				cur.next();
				def.endLine = tok->line;
				def.endOffset = tok->end;
				break;
			}
			if (!tok->quoted && tok->text == QLatin1String("{")) {
				def.stages.push_back(parseDoom3PrtStage(cur, static_cast<int>(def.stages.size()) + 1));
				continue;
			}
			cur.next();
			if (tok->text.compare(QStringLiteral("depthhack"), Qt::CaseInsensitive) == 0) {
				const auto nums = cur.readLineNumbers(1);
				if (!nums.isEmpty()) {
					def.depthHack = nums.at(0);
				}
			}
		}
		doc.effects.push_back(std::move(def));
	}
}

// ---------------------------------------------------------------------------
// 3. Quake 4 / OpenQ4 BSE (`effect <name> { segment ... }`)
// ---------------------------------------------------------------------------

void parseBseEnvelopeBlock(TokenCursor& cur, FxScalarEnvelope& env)
{
	if (!cur.consumePunct(QLatin1Char('{'))) {
		const auto nums = cur.readLineNumbers(2);
		if (!nums.isEmpty()) {
			env.start = pairToRange(nums, env.start.min);
			env.end = env.start;
		}
		return;
	}
	bool hasEnd = false;
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			break;
		}
		if (!tok->quoted && (tok->text == QLatin1String(";") || tok->text == QLatin1String(","))) {
			continue;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("envelope")) {
			if (const FxToken* c = cur.next()) {
				(void)fxCurveKindFromId(c->text, &env.curve);
			}
		} else if (key == QStringLiteral("start")) {
			const auto nums = cur.readNumbers(4);
			if (!nums.isEmpty()) {
				env.start = pairToRange(nums, env.start.min);
			}
		} else if (key == QStringLiteral("end")) {
			const auto nums = cur.readNumbers(4);
			if (!nums.isEmpty()) {
				env.end = pairToRange(nums, env.end.min);
				hasEnd = true;
			}
		} else if (key == QStringLiteral("point") || key == QStringLiteral("line") || key == QStringLiteral("box")) {
			const auto nums = cur.readNumbers(6);
			if (!nums.isEmpty()) {
				env.start = pairToRange(nums, env.start.min);
			}
		}
	}
	if (!hasEnd) {
		env.end = env.start;
	}
}

void parseBseColorEnvelopeBlock(TokenCursor& cur, FxColorEnvelope& env)
{
	if (!cur.consumePunct(QLatin1Char('{'))) {
		const auto nums = cur.readLineNumbers(4);
		if (!nums.isEmpty()) {
			env.startMin = numsToColor(nums);
			env.startMax = env.startMin;
			env.endMin = env.startMin;
			env.endMax = env.startMin;
		}
		return;
	}
	bool hasEnd = false;
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			break;
		}
		if (!tok->quoted && (tok->text == QLatin1String(";") || tok->text == QLatin1String(","))) {
			continue;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("envelope")) {
			if (const FxToken* c = cur.next()) {
				(void)fxCurveKindFromId(c->text, &env.curve);
			}
		} else if (key == QStringLiteral("start")) {
			const auto nums = cur.readNumbers(6);
			if (nums.size() >= 6) {
				env.startMin = numsToColor(nums, 0, env.startMin.a);
				env.startMax = numsToColor(nums, 3, env.startMax.a);
			} else if (nums.size() >= 3) {
				env.startMin = numsToColor(nums, 0, env.startMin.a);
				env.startMax = env.startMin;
			}
		} else if (key == QStringLiteral("end")) {
			const auto nums = cur.readNumbers(6);
			if (nums.size() >= 6) {
				env.endMin = numsToColor(nums, 0, env.endMin.a);
				env.endMax = numsToColor(nums, 3, env.endMax.a);
				hasEnd = true;
			} else if (nums.size() >= 3) {
				env.endMin = numsToColor(nums, 0, env.endMin.a);
				env.endMax = env.endMin;
				hasEnd = true;
			}
		}
	}
	if (!hasEnd) {
		env.endMin = env.startMin;
		env.endMax = env.startMax;
	}
}

void parseBseVec3ParmBlock(TokenCursor& cur, FxVec3Range& range, FxDistributionShape* shapeOut = nullptr, QVector3D* extentsOut = nullptr)
{
	if (!cur.consumePunct(QLatin1Char('{'))) {
		const auto nums = cur.readLineNumbers(6);
		if (nums.size() >= 6) {
			range.min = numsToVec3(nums, 0);
			range.max = numsToVec3(nums, 3);
		} else if (nums.size() >= 3) {
			range = FxVec3Range::uniform(numsToVec3(nums, 0));
		}
		return;
	}
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			break;
		}
		if (!tok->quoted && (tok->text == QLatin1String(";") || tok->text == QLatin1String(","))) {
			continue;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("box") || key == QStringLiteral("sphere") || key == QStringLiteral("cylinder")
			|| key == QStringLiteral("line") || key == QStringLiteral("point") || key == QStringLiteral("spiral")
			|| key == QStringLiteral("start")) {
			if (shapeOut && key != QStringLiteral("start")) {
				(void)fxDistributionShapeFromId(key, shapeOut);
			}
			const auto nums = cur.readNumbers(6);
			if (nums.size() >= 6) {
				range.min = numsToVec3(nums, 0);
				range.max = numsToVec3(nums, 3);
				if (extentsOut) {
					*extentsOut = (range.max - range.min) * 0.5f;
				}
			} else if (nums.size() >= 3) {
				range = FxVec3Range::uniform(numsToVec3(nums, 0));
				if (extentsOut) {
					*extentsOut = {std::abs(range.min.x()), std::abs(range.min.y()), std::abs(range.min.z())};
				}
			}
		} else if (key == QStringLiteral("surface")) {
			// Distribution surface flag handled by caller if needed.
		}
	}
}

void parseBseElementBlock(TokenCursor& cur, FxStage& stage)
{
	if (!cur.consumePunct(QLatin1Char('{'))) {
		return;
	}
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			break;
		}
		if (!tok->quoted && (tok->text == QLatin1String(";") || tok->text == QLatin1String(","))) {
			continue;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("material")) {
			if (const FxToken* val = cur.next()) {
				stage.material = val->text;
			}
		} else if (key == QStringLiteral("model")) {
			if (const FxToken* val = cur.next()) {
				stage.model = val->text;
			}
		} else if (key == QStringLiteral("blend")) {
			if (const FxToken* val = cur.next()) {
				(void)fxBlendModeFromId(val->text, &stage.blend);
			}
		} else if (key == QStringLiteral("duration")) {
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty()) {
				stage.life = pairToRange(nums, stage.life.min);
			}
		} else if (key == QStringLiteral("size")) {
			if (stage.kind == FxStageKind::Light) {
				parseBseEnvelopeBlock(cur, stage.lightRadius);
			} else {
				parseBseEnvelopeBlock(cur, stage.size);
			}
		} else if (key == QStringLiteral("tint") || key == QStringLiteral("color")) {
			parseBseColorEnvelopeBlock(cur, stage.color);
		} else if (key == QStringLiteral("fade") || key == QStringLiteral("alpha")) {
			parseBseEnvelopeBlock(cur, stage.alpha);
		} else if (key == QStringLiteral("length")) {
			parseBseEnvelopeBlock(cur, stage.length);
			if (stage.kind == FxStageKind::Line || stage.kind == FxStageKind::Electricity) {
				stage.origin2 = {0.0f, static_cast<float>(stage.length.start.max), 0.0f};
			}
		} else if (key == QStringLiteral("velocity")) {
			stage.directionMode = FxDirectionMode::VelocityRange;
			parseBseVec3ParmBlock(cur, stage.velocity);
		} else if (key == QStringLiteral("position") || key == QStringLiteral("offset")) {
			parseBseVec3ParmBlock(cur, stage.offset, &stage.distribution, &stage.distributionSize);
		} else if (key == QStringLiteral("acceleration")) {
			FxVec3Range acc;
			parseBseVec3ParmBlock(cur, acc);
			stage.acceleration = (acc.min + acc.max) * 0.5f;
		} else if (key == QStringLiteral("gravity")) {
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty()) {
				// Quake 4 BSE gravity is often a multiplier of world gravity (~300 u/s^2) or direct units.
				const double scale = (std::abs(nums.at(0)) <= 10.0) ? 240.0 : 1.0;
				stage.gravity = pairToRange(nums, 0.0);
				stage.gravity.min *= scale;
				stage.gravity.max *= scale;
			}
		} else if (key == QStringLiteral("friction") || key == QStringLiteral("drag")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.drag = nums.at(0);
			}
		} else if (key == QStringLiteral("bounce")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.bounce = nums.at(0);
				stage.usePhysics = true;
			}
		} else if (key == QStringLiteral("rotate") || key == QStringLiteral("angle")) {
			FxScalarEnvelope rot;
			parseBseEnvelopeBlock(cur, rot);
			stage.rotation = rot.start;
			stage.rotationSpeed = {rot.end.min - rot.start.min, rot.end.max - rot.start.max};
		} else if (key == QStringLiteral("forks")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.forks = static_cast<int>(nums.at(0));
			}
		} else if (key == QStringLiteral("jittersize")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.deviation = nums.at(0);
			}
		} else if (key == QStringLiteral("jitterrate")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.jitterRate = nums.at(0);
			}
		} else if (key == QStringLiteral("tiling")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.tiling = nums.at(0);
			}
		} else if (key == QStringLiteral("shadows")) {
			const auto nums = cur.readLineNumbers(1);
			stage.noShadows = !nums.isEmpty() && nums.at(0) == 0.0;
		} else if (key == QStringLiteral("entitydef") || key == QStringLiteral("effect")) {
			if (const FxToken* val = cur.next()) {
				stage.subEffect = val->text;
			}
		} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
			cur.skipBlock();
		}
	}
}

FxStage parseQuake4BseSegment(TokenCursor& cur, int stageNumber)
{
	FxStage stage = makeDefaultFxStage(FxStageKind::Particle, stageNumber);
	const FxToken* startTok = cur.peek(-1);
	if (startTok) {
		stage.sourceLine = startTok->line;
		stage.startOffset = startTok->offset;
	}
	stage.material.clear();
	stage.model.clear();
	stage.sound.clear();

	// `segment <segType> ["name"] { ... }`
	QString segType = QStringLiteral("spawner");
	if (const FxToken* t1 = cur.peek(); t1 && !(!t1->quoted && t1->text == QLatin1String("{"))) {
		segType = t1->text.toLower();
		cur.next();
	}
	if (const FxToken* t2 = cur.peek(); t2 && !(!t2->quoted && t2->text == QLatin1String("{"))) {
		stage.name = t2->text;
		cur.next();
	} else {
		stage.name = QStringLiteral("%1_%2").arg(segType).arg(stageNumber);
	}

	if (segType == QStringLiteral("effect")) {
		stage.emissionMode = FxEmissionMode::Single;
		stage.count = FxRange::uniform(1.0);
	} else if (segType == QStringLiteral("emitter")) {
		stage.emissionMode = FxEmissionMode::Continuous;
	} else if (segType == QStringLiteral("spawner")) {
		stage.emissionMode = FxEmissionMode::Burst;
	} else if (segType == QStringLiteral("trail")) {
		stage.emissionMode = FxEmissionMode::Trail;
		stage.kind = FxStageKind::Trail;
	} else if (segType == QStringLiteral("sound")) {
		stage.kind = FxStageKind::Sound;
		stage.emissionMode = FxEmissionMode::Single;
	} else if (segType == QStringLiteral("decal")) {
		stage.kind = FxStageKind::Decal;
		stage.emissionMode = FxEmissionMode::Single;
		stage.blend = FxBlendMode::Alpha;
		stage.orientation = FxOrientation::DecalSurface;
	} else if (segType == QStringLiteral("light")) {
		stage.kind = FxStageKind::Light;
		stage.emissionMode = FxEmissionMode::Single;
	} else if (segType == QStringLiteral("shake")) {
		stage.kind = FxStageKind::CameraShake;
		stage.emissionMode = FxEmissionMode::Single;
	} else if (segType == QStringLiteral("delay")) {
		stage.kind = FxStageKind::SubEffect;
		stage.emissionMode = FxEmissionMode::Single;
	}

	if (!cur.consumePunct(QLatin1Char('{'))) {
		return stage;
	}
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			stage.endOffset = tok->end;
			break;
		}
		if (!tok->quoted && (tok->text == QLatin1String(";") || tok->text == QLatin1String(","))) {
			continue;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("count")) {
			stage.count = pairToRange(cur.readLineNumbers(2), 16.0);
		} else if (key == QStringLiteral("rate")) {
			stage.rate = pairToRange(cur.readLineNumbers(2), 20.0);
			stage.emissionMode = FxEmissionMode::Continuous;
		} else if (key == QStringLiteral("duration")) {
			stage.duration = pairToRange(cur.readLineNumbers(2), 1.0);
			if (stage.emissionMode != FxEmissionMode::Continuous) {
				stage.life = stage.duration;
			}
		} else if (key == QStringLiteral("delay") || key == QStringLiteral("start")) {
			stage.delay = pairToRange(cur.readLineNumbers(2), 0.0);
		} else if (key == QStringLiteral("locked")) {
			stage.locked = true;
		} else if (key == QStringLiteral("persist")) {
			stage.persist = true;
		} else if (key == QStringLiteral("soundshader")) {
			stage.kind = FxStageKind::Sound;
			if (const FxToken* val = cur.next()) {
				stage.sound = val->text;
			}
		} else if (key == QStringLiteral("volume")) {
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty()) {
				stage.volume = std::clamp(1.0 + nums.at(0) / 24.0, 0.0, 2.0);
			}
		} else if (key == QStringLiteral("freqshift")) {
			stage.pitchShift = pairToRange(cur.readLineNumbers(2), 1.0);
		} else if (key == QStringLiteral("magnitude") || key == QStringLiteral("amplitude")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.shakeAmplitude = nums.at(0);
			}
		} else if (key == QStringLiteral("sprite")) {
			stage.kind = FxStageKind::Particle;
			stage.orientation = FxOrientation::View;
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("line")) {
			stage.kind = stage.emissionMode == FxEmissionMode::Trail ? FxStageKind::Trail : FxStageKind::Line;
			stage.orientation = FxOrientation::BeamCamera;
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("oriented")) {
			stage.kind = FxStageKind::OrientedSprite;
			stage.orientation = FxOrientation::Oriented;
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("linked") || key == QStringLiteral("orientedlinked")) {
			stage.kind = FxStageKind::Trail;
			stage.emissionMode = FxEmissionMode::Trail;
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("electricity")) {
			stage.kind = FxStageKind::Electricity;
			stage.orientation = FxOrientation::BeamCamera;
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("light")) {
			stage.kind = FxStageKind::Light;
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("decal")) {
			stage.kind = FxStageKind::Decal;
			stage.blend = FxBlendMode::Alpha;
			stage.orientation = FxOrientation::DecalSurface;
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("model") || key == QStringLiteral("debris")) {
			stage.kind = FxStageKind::Model;
			stage.blend = FxBlendMode::Opaque;
			if (key == QStringLiteral("debris")) {
				stage.usePhysics = true;
				stage.bounce = 0.45;
			}
			parseBseElementBlock(cur, stage);
		} else if (key == QStringLiteral("spawner")) {
			stage.kind = FxStageKind::SubEffect;
			parseBseElementBlock(cur, stage);
		} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
			cur.skipBlock();
		}
	}
	return stage;
}

void parseQuake4BseDocument(const QVector<FxToken>& tokens, FxDocument& doc)
{
	TokenCursor cur(tokens);
	while (!cur.atEnd()) {
		const FxToken* first = cur.next();
		if (!first) {
			break;
		}
		if (!first->quoted && (first->text == QLatin1String(";") || first->text == QLatin1String(","))) {
			continue;
		}
		qsizetype defStart = first->offset;
		int startLine = first->line;
		QString name;
		if (!first->quoted && first->text.compare(QStringLiteral("effect"), Qt::CaseInsensitive) == 0) {
			const FxToken* nameTok = cur.next();
			if (!nameTok) {
				break;
			}
			name = nameTok->text;
		} else if (const FxToken* nextTok = cur.peek(); nextTok && !nextTok->quoted && nextTok->text == QLatin1String("{")) {
			name = first->text;
		} else {
			continue;
		}
		if (!cur.consumePunct(QLatin1Char('{'))) {
			continue;
		}
		FxDefinition def;
		def.name = name;
		def.system = FxSystem::Quake4Bse;
		def.sourcePath = doc.sourcePath;
		def.startLine = startLine;
		def.startOffset = defStart;

		while (!cur.atEnd()) {
			const FxToken* tok = cur.next();
			if (!tok) {
				break;
			}
			if (!tok->quoted && tok->text == QLatin1String("}")) {
				def.endLine = tok->line;
				def.endOffset = tok->end;
				break;
			}
			const QString key = tok->text.toLower();
			if (key == QStringLiteral("size")) {
				const auto nums = cur.readLineNumbers(1);
				if (!nums.isEmpty()) {
					def.boundRadius = nums.at(0);
				}
			} else if (key == QStringLiteral("cutoffdistance") || key == QStringLiteral("cutoff")) {
				const auto nums = cur.readLineNumbers(1);
				if (!nums.isEmpty()) {
					def.cutOffDistance = nums.at(0);
				}
			} else if (key == QStringLiteral("segment")) {
				def.stages.push_back(parseQuake4BseSegment(cur, static_cast<int>(def.stages.size()) + 1));
			} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
				cur.skipBlock();
			}
		}
		doc.effects.push_back(std::move(def));
	}
}

// ---------------------------------------------------------------------------
// 4 & 5. Raven idTech 3 EFX & Call of Duty EFX (`.efx`)
// ---------------------------------------------------------------------------

void parseEfxScalarSubBlock(TokenCursor& cur, FxScalarEnvelope& env)
{
	if (!cur.consumePunct(QLatin1Char('{'))) {
		const auto nums = cur.readLineNumbers(2);
		if (!nums.isEmpty()) {
			env.start = pairToRange(nums, env.start.min);
			env.end = env.start;
		}
		return;
	}
	bool hasEnd = false;
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			break;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("start")) {
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty()) {
				env.start = pairToRange(nums, env.start.min);
			}
		} else if (key == QStringLiteral("end")) {
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty()) {
				env.end = pairToRange(nums, env.end.min);
				hasEnd = true;
			}
		} else if (key == QStringLiteral("flags")) {
			for (const QString& flag : cur.readLineTokens()) {
				(void)fxCurveKindFromId(flag, &env.curve);
			}
		}
	}
	if (!hasEnd) {
		env.end = env.start;
	}
}

void parseEfxRgbSubBlock(TokenCursor& cur, FxColorEnvelope& env)
{
	if (!cur.consumePunct(QLatin1Char('{'))) {
		const auto nums = cur.readLineNumbers(3);
		if (nums.size() >= 3) {
			env.startMin = numsToColor(nums, 0, env.startMin.a);
			env.startMax = env.startMin;
			env.endMin = env.startMin;
			env.endMax = env.startMin;
		}
		return;
	}
	bool hasEnd = false;
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			break;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("start")) {
			const auto nums = cur.readLineNumbers(6);
			if (nums.size() >= 6) {
				env.startMin = numsToColor(nums, 0, env.startMin.a);
				env.startMax = numsToColor(nums, 3, env.startMax.a);
			} else if (nums.size() >= 3) {
				env.startMin = numsToColor(nums, 0, env.startMin.a);
				env.startMax = env.startMin;
			}
		} else if (key == QStringLiteral("end")) {
			const auto nums = cur.readLineNumbers(6);
			if (nums.size() >= 6) {
				env.endMin = numsToColor(nums, 0, env.endMin.a);
				env.endMax = numsToColor(nums, 3, env.endMax.a);
				hasEnd = true;
			} else if (nums.size() >= 3) {
				env.endMin = numsToColor(nums, 0, env.endMin.a);
				env.endMax = env.endMin;
				hasEnd = true;
			}
		} else if (key == QStringLiteral("flags")) {
			for (const QString& flag : cur.readLineTokens()) {
				(void)fxCurveKindFromId(flag, &env.curve);
			}
		}
	}
	if (!hasEnd) {
		env.endMin = env.startMin;
		env.endMax = env.startMax;
	}
}

FxStage parseEfxBlock(TokenCursor& cur, const FxToken& blockTok, int stageNumber, FxSystem system)
{
	FxStageKind kind = FxStageKind::Particle;
	const QString blk = blockTok.text.toLower();
	if (blk == QStringLiteral("particle") || blk == QStringLiteral("cloud")) {
		kind = FxStageKind::Particle;
	} else if (blk == QStringLiteral("orientedparticle")) {
		kind = FxStageKind::OrientedSprite;
	} else if (blk == QStringLiteral("line")) {
		kind = FxStageKind::Line;
	} else if (blk == QStringLiteral("tail")) {
		kind = FxStageKind::Tail;
	} else if (blk == QStringLiteral("cylinder")) {
		kind = FxStageKind::Cylinder;
	} else if (blk == QStringLiteral("electricity")) {
		kind = FxStageKind::Electricity;
	} else if (blk == QStringLiteral("light")) {
		kind = FxStageKind::Light;
	} else if (blk == QStringLiteral("decal")) {
		kind = FxStageKind::Decal;
	} else if (blk == QStringLiteral("emitter")) {
		kind = FxStageKind::Model;
	} else if (blk == QStringLiteral("sound")) {
		kind = FxStageKind::Sound;
	} else if (blk == QStringLiteral("camerashake")) {
		kind = FxStageKind::CameraShake;
	} else if (blk == QStringLiteral("screenflash") || blk == QStringLiteral("flash")) {
		kind = FxStageKind::ScreenFlash;
	} else if (blk == QStringLiteral("fxrunner") || blk == QStringLiteral("runner")) {
		kind = FxStageKind::SubEffect;
	}

	FxStage stage = makeDefaultFxStage(kind, stageNumber);
	stage.name = QStringLiteral("%1_%2").arg(blockTok.text.toLower()).arg(stageNumber);
	stage.sourceLine = blockTok.line;
	stage.startOffset = blockTok.offset;
	stage.material.clear();
	stage.model.clear();
	stage.sound.clear();
	stage.subEffect.clear();
	if (blk == QStringLiteral("cloud")) {
		stage.blend = FxBlendMode::Alpha;
		stage.count = {16.0, 24.0};
	}

	if (!cur.consumePunct(QLatin1Char('{'))) {
		return stage;
	}
	bool hasLife = false;
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			stage.endOffset = tok->end;
			break;
		}
		if (!tok->quoted && (tok->text == QLatin1String(";") || tok->text == QLatin1String(","))) {
			continue;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("name")) {
			if (const FxToken* v = cur.next()) {
				stage.name = v->text;
			}
		} else if (key == QStringLiteral("flags")) {
			for (const QString& flag : cur.readLineTokens()) {
				const QString fl = flag.toLower();
				if (fl == QStringLiteral("usealpha")) {
					stage.blend = FxBlendMode::Alpha;
				} else if (fl == QStringLiteral("usephysics")) {
					stage.usePhysics = true;
				} else if (fl == QStringLiteral("relative")) {
					stage.relative = true;
					stage.locked = true;
				} else if (fl == QStringLiteral("killonimpact")) {
					stage.killOnImpact = true;
				} else if (fl == QStringLiteral("usemodel")) {
					stage.kind = FxStageKind::Model;
				}
			}
		} else if (key == QStringLiteral("count")) {
			stage.count = pairToRange(cur.readLineNumbers(2), 1.0);
			if (stage.count.max > 1.0 && stage.emissionMode == FxEmissionMode::Single) {
				stage.emissionMode = FxEmissionMode::Burst;
			}
		} else if (key == QStringLiteral("life")) {
			// Raven / CoD EFX uses milliseconds!
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty()) {
				stage.life = pairToRange(nums, 500.0);
				stage.life.min *= 0.001;
				stage.life.max *= 0.001;
				stage.duration = stage.life;
				hasLife = true;
			}
		} else if (key == QStringLiteral("delay") || key == QStringLiteral("spawnflags")) {
			if (key == QStringLiteral("delay")) {
				const auto nums = cur.readLineNumbers(2);
				if (!nums.isEmpty()) {
					stage.delay = pairToRange(nums, 0.0);
					stage.delay.min *= 0.001;
					stage.delay.max *= 0.001;
				}
			}
		} else if (key == QStringLiteral("origin") || key == QStringLiteral("origin1")) {
			const auto nums = cur.readLineNumbers(6);
			if (nums.size() >= 6) {
				stage.offset.min = numsToVec3(nums, 0);
				stage.offset.max = numsToVec3(nums, 3);
				stage.distribution = FxDistributionShape::Box;
				stage.distributionSize = (stage.offset.max - stage.offset.min) * 0.5f;
			} else if (nums.size() >= 3) {
				stage.offset = FxVec3Range::uniform(numsToVec3(nums, 0));
			}
		} else if (key == QStringLiteral("origin2")) {
			const auto nums = cur.readLineNumbers(3);
			if (nums.size() >= 3) {
				stage.origin2 = numsToVec3(nums, 0);
			}
		} else if (key == QStringLiteral("velocity") || key == QStringLiteral("velocity1")) {
			const auto nums = cur.readLineNumbers(6);
			stage.directionMode = FxDirectionMode::VelocityRange;
			if (nums.size() >= 6) {
				stage.velocity.min = numsToVec3(nums, 0);
				stage.velocity.max = numsToVec3(nums, 3);
			} else if (nums.size() >= 3) {
				stage.velocity.min = numsToVec3(nums, 0);
				if (key == QStringLiteral("velocity")) {
					stage.velocity.max = stage.velocity.min;
				}
			}
		} else if (key == QStringLiteral("velocity2")) {
			const auto nums = cur.readLineNumbers(3);
			if (nums.size() >= 3) {
				stage.directionMode = FxDirectionMode::VelocityRange;
				stage.velocity.max = numsToVec3(nums, 0);
			}
		} else if (key == QStringLiteral("acceleration")) {
			const auto nums = cur.readLineNumbers(3);
			if (nums.size() >= 3) {
				stage.acceleration = numsToVec3(nums, 0);
			}
		} else if (key == QStringLiteral("gravity")) {
			stage.gravity = pairToRange(cur.readLineNumbers(2), 0.0);
		} else if (key == QStringLiteral("bounce") || key == QStringLiteral("elasticity")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.bounce = nums.at(0);
				stage.usePhysics = true;
			}
		} else if (key == QStringLiteral("rotation")) {
			stage.rotation = pairToRange(cur.readLineNumbers(2), 0.0);
		} else if (key == QStringLiteral("rotationdelta")) {
			stage.rotationSpeed = pairToRange(cur.readLineNumbers(2), 0.0);
		} else if (key == QStringLiteral("deviation")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				stage.deviation = nums.at(0);
			}
		} else if (key == QStringLiteral("size") || key == QStringLiteral("size1")) {
			if (stage.kind == FxStageKind::Light) {
				parseEfxScalarSubBlock(cur, stage.lightRadius);
			} else {
				parseEfxScalarSubBlock(cur, stage.size);
			}
		} else if (key == QStringLiteral("size2")) {
			FxScalarEnvelope s2;
			parseEfxScalarSubBlock(cur, s2);
			if (stage.kind == FxStageKind::Light) {
				stage.lightRadius.end = s2.start;
			} else {
				stage.size.end = s2.start;
			}
		} else if (key == QStringLiteral("length") || key == QStringLiteral("length1")) {
			parseEfxScalarSubBlock(cur, stage.length);
		} else if (key == QStringLiteral("rgb") || key == QStringLiteral("color") || key == QStringLiteral("color1")) {
			parseEfxRgbSubBlock(cur, stage.color);
		} else if (key == QStringLiteral("color2")) {
			FxColorEnvelope c2;
			parseEfxRgbSubBlock(cur, c2);
			stage.color.endMin = c2.startMin;
			stage.color.endMax = c2.startMax;
		} else if (key == QStringLiteral("alpha") || key == QStringLiteral("alpha1")) {
			parseEfxScalarSubBlock(cur, stage.alpha);
		} else if (key == QStringLiteral("alpha2")) {
			FxScalarEnvelope a2;
			parseEfxScalarSubBlock(cur, a2);
			stage.alpha.end = a2.start;
		} else if (key == QStringLiteral("intensity") || key == QStringLiteral("radius")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				if (stage.kind == FxStageKind::CameraShake) {
					if (key == QStringLiteral("intensity")) {
						stage.shakeAmplitude = nums.at(0);
					} else {
						stage.shakeDistance = nums.at(0);
					}
				} else if (stage.kind == FxStageKind::Light) {
					stage.lightRadius.start = FxRange::uniform(nums.at(0));
				}
			}
		} else if (key == QStringLiteral("shaders")) {
			const QStringList list = cur.readBracketList();
			if (!list.isEmpty()) {
				stage.material = list.first();
				stage.secondaryMaterials = list.mid(1);
			}
		} else if (key == QStringLiteral("models")) {
			const QStringList list = cur.readBracketList();
			if (!list.isEmpty()) {
				stage.model = list.first();
			}
		} else if (key == QStringLiteral("sounds")) {
			const QStringList list = cur.readBracketList();
			if (!list.isEmpty()) {
				stage.sound = list.first();
			}
		} else if (key == QStringLiteral("playfx") || key == QStringLiteral("fx") || key == QStringLiteral("impactfx")
			|| key == QStringLiteral("deathfx")) {
			const QStringList list = cur.readBracketList();
			if (!list.isEmpty()) {
				stage.subEffect = list.first();
			}
		} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
			cur.skipBlock();
		} else {
			const QStringList rest = cur.readLineTokens();
			if (!rest.isEmpty()) {
				stage.extraProperties.push_back({tok->text, rest.join(QLatin1Char(' '))});
			}
		}
	}
	if (!hasLife && stage.kind == FxStageKind::Sound) {
		stage.duration = FxRange::uniform(1.0);
		stage.life = stage.duration;
	}
	Q_UNUSED(system);
	return stage;
}

void parseEfxDocument(const QVector<FxToken>& tokens, FxDocument& doc, FxSystem system)
{
	FxDefinition def;
	def.name = defaultEffectNameFromPath(doc.sourcePath);
	def.system = system;
	def.sourcePath = doc.sourcePath;
	def.startLine = 1;
	def.startOffset = 0;
	def.endOffset = doc.text.size();

	TokenCursor cur(tokens);
	int lastLine = 1;
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		lastLine = tok->line;
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("repeatdelay")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				def.repeatDelay = nums.at(0) * 0.001;
			}
		} else if (key == QStringLiteral("cullrange") || key == QStringLiteral("spawnrange")) {
			const auto nums = cur.readLineNumbers(1);
			if (!nums.isEmpty()) {
				def.cutOffDistance = nums.at(0);
			}
		} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
			def.stages.push_back(parseEfxBlock(cur, *tok, static_cast<int>(def.stages.size()) + 1, system));
		}
	}
	def.endLine = lastLine;
	if (!def.stages.isEmpty() || !tokens.isEmpty()) {
		doc.effects.push_back(std::move(def));
	}
}

// ---------------------------------------------------------------------------
// 6. Later idTech 3 Particle Systems (`particleSystem <name> { ejector { ... } }`)
// ---------------------------------------------------------------------------

FxStage parseIdTech3Ejector(TokenCursor& cur, int stageNumber)
{
	FxStage stage = makeDefaultFxStage(FxStageKind::Particle, stageNumber);
	stage.name = QStringLiteral("ejector_%1").arg(stageNumber);
	stage.emissionMode = FxEmissionMode::Continuous;
	stage.material.clear();

	const FxToken* startTok = cur.peek(-1);
	if (startTok) {
		stage.sourceLine = startTok->line;
		stage.startOffset = startTok->offset;
	}
	if (!cur.consumePunct(QLatin1Char('{'))) {
		return stage;
	}
	double periodMs = 80.0;
	while (!cur.atEnd()) {
		const FxToken* tok = cur.next();
		if (!tok) {
			break;
		}
		if (!tok->quoted && tok->text == QLatin1String("}")) {
			stage.endOffset = tok->end;
			break;
		}
		const QString key = tok->text.toLower();
		if (key == QStringLiteral("count")) {
			if (const FxToken* v = cur.peek(); v && v->text.compare(QStringLiteral("infinite"), Qt::CaseInsensitive) == 0) {
				cur.next();
				stage.cycles = 0.0;
				stage.count = FxRange::uniform(32.0);
			} else {
				stage.count = pairToRange(cur.readLineNumbers(2), 16.0);
			}
		} else if (key == QStringLiteral("delay")) {
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty()) {
				stage.delay = pairToRange(nums, 0.0);
				stage.delay.min *= 0.001;
				stage.delay.max *= 0.001;
			}
		} else if (key == QStringLiteral("period")) {
			const auto nums = cur.readLineNumbers(2);
			if (!nums.isEmpty() && nums.at(0) > 0.0) {
				periodMs = nums.at(0);
				stage.rate = FxRange::uniform(std::clamp(1000.0 / periodMs, 1.0, 200.0));
			}
		} else if (key == QStringLiteral("particle")) {
			if (!cur.consumePunct(QLatin1Char('{'))) {
				continue;
			}
			while (!cur.atEnd()) {
				const FxToken* pt = cur.next();
				if (!pt) {
					break;
				}
				if (!pt->quoted && pt->text == QLatin1String("}")) {
					break;
				}
				const QString pkey = pt->text.toLower();
				if (pkey == QStringLiteral("shader")) {
					const QStringList args = cur.readLineTokens();
					if (!args.isEmpty()) {
						stage.material = args.last();
					}
				} else if (pkey == QStringLiteral("model")) {
					const QStringList args = cur.readLineTokens();
					if (!args.isEmpty()) {
						stage.kind = FxStageKind::Model;
						stage.model = args.last();
					}
				} else if (pkey == QStringLiteral("displacement")) {
					const auto nums = cur.readLineNumbers(4);
					if (nums.size() >= 3) {
						stage.offset = FxVec3Range::uniform(numsToVec3(nums, 0));
					}
					if (nums.size() >= 4 && nums.at(3) > 0.0) {
						stage.distribution = FxDistributionShape::Sphere;
						const float r = static_cast<float>(nums.at(3));
						stage.distributionSize = {r, r, r};
					}
				} else if (pkey == QStringLiteral("velocitydir")) {
					const auto nums = cur.readLineNumbers(3);
					if (nums.size() >= 3) {
						stage.axis = numsToVec3(nums, 0);
					}
				} else if (pkey == QStringLiteral("velocitymagnitude")) {
					stage.speed = pairToRange(cur.readLineNumbers(2), 80.0);
					stage.directionMode = FxDirectionMode::Cone;
				} else if (pkey == QStringLiteral("velocitycone")) {
					const auto nums = cur.readLineNumbers(1);
					if (!nums.isEmpty()) {
						stage.coneAngle = nums.at(0);
					}
				} else if (pkey == QStringLiteral("acceleration")) {
					const auto nums = cur.readLineNumbers(4);
					if (nums.size() >= 4) {
						const QVector3D dir = numsToVec3(nums, 0);
						stage.acceleration = dir * static_cast<float>(nums.at(3));
					} else if (nums.size() >= 3) {
						stage.acceleration = numsToVec3(nums, 0);
					}
				} else if (pkey == QStringLiteral("radius")) {
					const auto nums = cur.readLineNumbers(3);
					if (nums.size() >= 3) {
						stage.size.start = FxRange::uniform(nums.at(1));
						stage.size.end = FxRange::uniform(nums.at(2));
					} else if (!nums.isEmpty()) {
						stage.size.start = FxRange::uniform(nums.at(0));
						stage.size.end = stage.size.start;
					}
				} else if (pkey == QStringLiteral("alpha")) {
					const auto nums = cur.readLineNumbers(3);
					if (nums.size() >= 3) {
						stage.alpha.start = FxRange::uniform(nums.at(1));
						stage.alpha.end = FxRange::uniform(nums.at(2));
					}
				} else if (pkey == QStringLiteral("rotation")) {
					const auto nums = cur.readLineNumbers(3);
					if (nums.size() >= 3) {
						stage.rotation = FxRange::uniform(nums.at(1));
						stage.rotationSpeed = FxRange::uniform(nums.at(2));
					}
				} else if (pkey == QStringLiteral("bounce")) {
					const auto nums = cur.readLineNumbers(1);
					if (!nums.isEmpty()) {
						stage.bounce = nums.at(0);
						stage.usePhysics = true;
					}
				} else if (pkey == QStringLiteral("lifetime")) {
					const auto nums = cur.readLineNumbers(2);
					if (!nums.isEmpty()) {
						stage.life = pairToRange(nums, 1000.0);
						stage.life.min *= 0.001;
						stage.life.max *= 0.001;
					}
				} else if (pkey == QStringLiteral("color")) {
					const auto nums = cur.readLineNumbers(6);
					if (nums.size() >= 3) {
						stage.color.startMin = numsToColor(nums, 0, 1.0f);
						stage.color.startMax = stage.color.startMin;
						stage.color.endMin = nums.size() >= 6 ? numsToColor(nums, 3, 0.0f) : stage.color.startMin;
						stage.color.endMax = stage.color.endMin;
					}
				} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
					cur.skipBlock();
				}
			}
		} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
			cur.skipBlock();
		}
	}
	stage.duration = FxRange::uniform(std::clamp(stage.count.max * (periodMs * 0.001), 0.4, 8.0));
	return stage;
}

void parseIdTech3ParticleDocument(const QVector<FxToken>& tokens, FxDocument& doc)
{
	TokenCursor cur(tokens);
	while (!cur.atEnd()) {
		const FxToken* first = cur.next();
		if (!first) {
			break;
		}
		if (first->quoted) {
			continue;
		}
		qsizetype defStart = first->offset;
		int startLine = first->line;
		QString name;
		if (first->text.compare(QStringLiteral("particleSystem"), Qt::CaseInsensitive) == 0) {
			const FxToken* nameTok = cur.next();
			if (!nameTok) {
				break;
			}
			name = nameTok->text;
		} else if (const FxToken* nextTok = cur.peek(); nextTok && !nextTok->quoted && nextTok->text == QLatin1String("{")) {
			name = first->text;
		} else {
			continue;
		}
		if (!cur.consumePunct(QLatin1Char('{'))) {
			continue;
		}
		FxDefinition def;
		def.name = name;
		def.system = FxSystem::IdTech3Particle;
		def.sourcePath = doc.sourcePath;
		def.startLine = startLine;
		def.startOffset = defStart;

		while (!cur.atEnd()) {
			const FxToken* tok = cur.next();
			if (!tok) {
				break;
			}
			if (!tok->quoted && tok->text == QLatin1String("}")) {
				def.endLine = tok->line;
				def.endOffset = tok->end;
				break;
			}
			if (tok->text.compare(QStringLiteral("ejector"), Qt::CaseInsensitive) == 0) {
				def.stages.push_back(parseIdTech3Ejector(cur, static_cast<int>(def.stages.size()) + 1));
			} else if (const FxToken* brace = cur.peek(); brace && !brace->quoted && brace->text == QLatin1String("{")) {
				cur.skipBlock();
			}
		}
		doc.effects.push_back(std::move(def));
	}
}

// ---------------------------------------------------------------------------
// Serializers (one clean idiomatic writer per engine system)
// ---------------------------------------------------------------------------

QString serializeDoom3Fx(const FxDefinition& def)
{
	QString out;
	out += QStringLiteral("fx %1\n{\n").arg(def.name);
	if (!def.bindTo.isEmpty()) {
		out += QStringLiteral("\tbindto \"%1\"\n").arg(def.bindTo);
	}
	for (const FxStage& s : def.stages) {
		out += QStringLiteral("\t{\n");
		if (!s.name.isEmpty()) {
			out += QStringLiteral("\t\tname \"%1\"\n").arg(s.name);
		}
		if (s.delay.max > 1e-5) {
			out += QStringLiteral("\t\tdelay %1\n").arg(formatNum(s.delay.min));
		}
		out += QStringLiteral("\t\tduration %1\n").arg(formatNum(std::max(0.05, s.duration.max)));
		if (s.restart > 0.0 || s.cycles == 0.0) {
			out += s.restart > 0.0 ? QStringLiteral("\t\trestart %1\n").arg(formatNum(s.restart)) : QStringLiteral("\t\trestart\n");
		}
		switch (s.kind) {
		case FxStageKind::Light:
			out += QStringLiteral("\t\tlight \"%1\", %2, %3, %4, %5\n")
					   .arg(s.material.isEmpty() ? QStringLiteral("lights/defaultPointLight") : s.material)
					   .arg(formatNum(s.color.startMin.r))
					   .arg(formatNum(s.color.startMin.g))
					   .arg(formatNum(s.color.startMin.b))
					   .arg(formatNum(std::max(16.0, s.lightRadius.start.max)));
			if (s.noShadows) {
				out += QStringLiteral("\t\tnoshadows\n");
			}
			break;
		case FxStageKind::Decal:
			out += QStringLiteral("\t\tdecal \"%1\"\n").arg(s.material.isEmpty() ? QStringLiteral("textures/decals/scorch01") : s.material);
			out += QStringLiteral("\t\tsize %1\n").arg(formatNum(s.size.start.max));
			break;
		case FxStageKind::Model:
			out += QStringLiteral("\t\tmodel \"%1\"\n").arg(s.model.isEmpty() ? QStringLiteral("models/particles/debris_chunk.lwo") : s.model);
			out += QStringLiteral("\t\tsize %1\n").arg(formatNum(s.size.start.max));
			break;
		case FxStageKind::Sound:
			out += QStringLiteral("\t\tsound \"%1\"\n").arg(s.sound.isEmpty() ? QStringLiteral("snd_explosion") : s.sound);
			break;
		case FxStageKind::CameraShake:
			out += QStringLiteral("\t\tshakes %1, %2, %3\n")
					   .arg(formatNum(std::max(0.05, s.duration.max)))
					   .arg(formatNum(s.shakeAmplitude))
					   .arg(formatNum(s.shakeDistance));
			break;
		case FxStageKind::SubEffect:
			out += QStringLiteral("\t\tlaunch \"%1\"\n").arg(s.subEffect.isEmpty() ? QStringLiteral("fx/secondary") : s.subEffect);
			break;
		case FxStageKind::OrientedSprite:
			out += QStringLiteral("\t\tshockwave \"%1\"\n").arg(s.subEffect.isEmpty() ? (s.material.isEmpty() ? QStringLiteral("shockwave") : s.material) : s.subEffect);
			out += QStringLiteral("\t\tsize %1\n").arg(formatNum(s.size.end.max));
			break;
		default:
			out += QStringLiteral("\t\tparticle \"%1\"\n")
					   .arg(!s.subEffect.isEmpty() ? s.subEffect
						   : (!s.material.isEmpty() ? s.material : QStringLiteral("particles/spark_burst.prt")));
			if (s.size.start.max > 0.0) {
				out += QStringLiteral("\t\tsize %1\n").arg(formatNum(s.size.start.max));
			}
			break;
		}
		if (!s.offset.min.isNull()) {
			out += QStringLiteral("\t\toffset %1\n").arg(formatVec3(s.offset.min, true));
		}
		if (s.fadeIn > 1e-5) {
			out += QStringLiteral("\t\tfadeIn %1\n").arg(formatNum(s.fadeIn));
		}
		if (s.fadeOut > 1e-5) {
			out += QStringLiteral("\t\tfadeOut %1\n").arg(formatNum(s.fadeOut));
		}
		if (s.trackOrigin || s.locked) {
			out += QStringLiteral("\t\ttrackOrigin\n");
		}
		if (!s.fireSibling.isEmpty()) {
			out += QStringLiteral("\t\tfire \"%1\"\n").arg(s.fireSibling);
		}
		for (const FxExtraProperty& extra : s.extraProperties) {
			out += extra.value.isEmpty() ? QStringLiteral("\t\t%1\n").arg(extra.key)
										 : QStringLiteral("\t\t%1 %2\n").arg(extra.key, extra.value);
		}
		out += QStringLiteral("\t}\n");
	}
	out += QStringLiteral("}\n");
	return out;
}

QString serializeDoom3Prt(const FxDefinition& def)
{
	QString out;
	out += QStringLiteral("particle %1\n{\n").arg(def.name);
	if (std::abs(def.depthHack) > 1e-5) {
		out += QStringLiteral("\tdepthHack %1\n").arg(formatNum(def.depthHack));
	}
	for (const FxStage& s : def.stages) {
		out += QStringLiteral("\t{\n");
		out += QStringLiteral("\t\tcount %1\n").arg(std::max(1, static_cast<int>(std::lround(s.count.max))));
		if (!s.material.isEmpty()) {
			out += QStringLiteral("\t\tmaterial %1\n").arg(s.material);
		}
		out += QStringLiteral("\t\ttime %1\n").arg(formatNum(std::max(0.05, s.life.max)));
		out += QStringLiteral("\t\tcycles %1\n").arg(formatNum(s.cycles));
		if (s.delay.min > 1e-5) {
			out += QStringLiteral("\t\ttimeOffset %1\n").arg(formatNum(s.delay.min));
		}
		if (s.restart > 1e-5) {
			out += QStringLiteral("\t\tdeadTime %1\n").arg(formatNum(s.restart));
		}
		out += QStringLiteral("\t\tbunching %1\n").arg(formatNum(s.emissionMode == FxEmissionMode::Continuous ? std::min(s.bunching, 0.25) : s.bunching));
		if (s.distribution != FxDistributionShape::Point) {
			const QString shapeWord = s.distribution == FxDistributionShape::Box ? QStringLiteral("rect") : fxDistributionShapeId(s.distribution);
			out += QStringLiteral("\t\tdistribution %1 %2\n").arg(shapeWord, formatVec3(s.distributionSize, false));
		}
		if (s.directionMode == FxDirectionMode::Outward) {
			out += QStringLiteral("\t\tdirection outward %1\n").arg(formatNum(s.outwardBias));
		} else {
			out += QStringLiteral("\t\tdirection cone %1\n").arg(formatNum(s.coneAngle));
		}
		out += QStringLiteral("\t\torientation %1\n").arg(fxOrientationId(s.orientation));
		out += QStringLiteral("\t\tspeed \"%1\" to \"%2\"\n").arg(formatNum(s.speed.min), formatNum(s.speed.max));
		out += QStringLiteral("\t\tsize \"%1\" to \"%2\"\n").arg(formatNum(s.size.start.max), formatNum(s.size.end.max));
		if (std::abs(s.aspect.start.max - 1.0) > 1e-4 || std::abs(s.aspect.end.max - 1.0) > 1e-4) {
			out += QStringLiteral("\t\taspect \"%1\" to \"%2\"\n").arg(formatNum(s.aspect.start.max), formatNum(s.aspect.end.max));
		}
		if (std::abs(s.rotationSpeed.min) > 1e-4 || std::abs(s.rotationSpeed.max) > 1e-4) {
			out += QStringLiteral("\t\trotation \"%1\" to \"%2\"\n").arg(formatNum(s.rotationSpeed.min), formatNum(s.rotationSpeed.max));
		}
		out += QStringLiteral("\t\tfadeIn %1\n").arg(formatNum(s.fadeIn));
		out += QStringLiteral("\t\tfadeOut %1\n").arg(formatNum(s.fadeOut));
		out += QStringLiteral("\t\tcolor %1 %2 %3 %4\n")
				   .arg(formatNum(s.color.startMin.r), formatNum(s.color.startMin.g), formatNum(s.color.startMin.b), formatNum(s.alpha.start.max));
		out += QStringLiteral("\t\tfadeColor %1 %2 %3 %4\n")
				   .arg(formatNum(s.color.endMin.r), formatNum(s.color.endMin.g), formatNum(s.color.endMin.b), formatNum(s.alpha.end.min));
		if (!s.offset.min.isNull()) {
			out += QStringLiteral("\t\toffset %1\n").arg(formatVec3(s.offset.min, false));
		}
		if (std::abs(s.gravity.max) > 1e-4) {
			out += QStringLiteral("\t\tgravity %1\n").arg(formatNum(s.gravity.max));
		}
		if (s.animFrames > 0) {
			out += QStringLiteral("\t\tanimationFrames %1\n").arg(s.animFrames);
			if (s.animRate > 0.0) {
				out += QStringLiteral("\t\tanimationRate %1\n").arg(formatNum(s.animRate));
			}
		}
		if (s.customPath != FxCustomPath::None) {
			out += QStringLiteral("\t\tcustomPath %1 %2 0 %3\n")
					   .arg(fxCustomPathId(s.customPath), formatNum(s.pathRadius), formatNum(s.pathSpeed));
		}
		if (s.useEntityColor) {
			out += QStringLiteral("\t\tentityColor\n");
		}
		out += QStringLiteral("\t}\n");
	}
	out += QStringLiteral("}\n");
	return out;
}

QString serializeQuake4Bse(const FxDefinition& def)
{
	QString out;
	out += QStringLiteral("effect %1\n{\n").arg(def.name);
	out += QStringLiteral("\tsize %1\n").arg(formatNum(def.boundRadius));
	if (def.cutOffDistance > 0.0) {
		out += QStringLiteral("\tcutOffDistance %1\n").arg(formatNum(def.cutOffDistance));
	}
	for (const FxStage& s : def.stages) {
		QString segType = QStringLiteral("spawner");
		if (s.kind == FxStageKind::Sound) {
			segType = QStringLiteral("sound");
		} else if (s.kind == FxStageKind::Light) {
			segType = QStringLiteral("effect");
		} else if (s.kind == FxStageKind::Decal) {
			segType = QStringLiteral("decal");
		} else if (s.kind == FxStageKind::CameraShake) {
			segType = QStringLiteral("shake");
		} else if (s.emissionMode == FxEmissionMode::Single) {
			segType = QStringLiteral("effect");
		} else if (s.emissionMode == FxEmissionMode::Continuous) {
			segType = QStringLiteral("emitter");
		} else if (s.emissionMode == FxEmissionMode::Trail || s.kind == FxStageKind::Trail) {
			segType = QStringLiteral("trail");
		}
		out += QStringLiteral("\tsegment %1 \"%2\"\n\t{\n").arg(segType, s.name.isEmpty() ? QStringLiteral("stage") : s.name);
		if (s.delay.max > 1e-5) {
			out += QStringLiteral("\t\tdelay %1\n").arg(formatRangePair(s.delay, true));
		}
		if (s.kind == FxStageKind::Sound) {
			out += QStringLiteral("\t\tsoundShader \"%1\"\n").arg(s.sound.isEmpty() ? QStringLiteral("snd_effect") : s.sound);
			out += QStringLiteral("\t\tfreqShift %1\n").arg(formatRangePair(s.pitchShift, true));
			out += QStringLiteral("\t}\n");
			continue;
		}
		if (s.kind == FxStageKind::CameraShake) {
			out += QStringLiteral("\t\tduration %1\n").arg(formatRangePair(s.duration, true));
			out += QStringLiteral("\t\tmagnitude %1\n").arg(formatNum(s.shakeAmplitude));
			out += QStringLiteral("\t}\n");
			continue;
		}
		if (segType == QStringLiteral("spawner")) {
			out += QStringLiteral("\t\tcount %1\n").arg(formatRangePair(s.count, true));
		} else if (segType == QStringLiteral("emitter")) {
			out += QStringLiteral("\t\trate %1\n").arg(formatRangePair(s.rate, true));
		}
		out += QStringLiteral("\t\tduration %1\n").arg(formatRangePair(s.duration, true));
		if (s.locked) {
			out += QStringLiteral("\t\tlocked\n");
		}
		if (s.persist) {
			out += QStringLiteral("\t\tpersist\n");
		}

		QString elem = QStringLiteral("sprite");
		switch (s.kind) {
		case FxStageKind::Line:
		case FxStageKind::Tail:
			elem = QStringLiteral("line");
			break;
		case FxStageKind::Trail:
			elem = QStringLiteral("linked");
			break;
		case FxStageKind::OrientedSprite:
			elem = QStringLiteral("oriented");
			break;
		case FxStageKind::Electricity:
			elem = QStringLiteral("electricity");
			break;
		case FxStageKind::Light:
			elem = QStringLiteral("light");
			break;
		case FxStageKind::Decal:
			elem = QStringLiteral("decal");
			break;
		case FxStageKind::Model:
			elem = s.usePhysics ? QStringLiteral("debris") : QStringLiteral("model");
			break;
		case FxStageKind::SubEffect:
			elem = QStringLiteral("spawner");
			break;
		default:
			elem = QStringLiteral("sprite");
			break;
		}

		out += QStringLiteral("\t\t%1\n\t\t{\n").arg(elem);
		if (!s.material.isEmpty()) {
			out += QStringLiteral("\t\t\tmaterial \"%1\"\n").arg(s.material);
		}
		if (!s.model.isEmpty()) {
			out += QStringLiteral("\t\t\tmodel \"%1\"\n").arg(s.model);
		}
		if (!s.subEffect.isEmpty() && s.kind == FxStageKind::SubEffect) {
			out += QStringLiteral("\t\t\teffect \"%1\"\n").arg(s.subEffect);
		}
		if (s.kind != FxStageKind::Light && s.kind != FxStageKind::Model) {
			out += QStringLiteral("\t\t\tblend %1\n").arg(fxBlendModeId(s.blend));
		}
		if (segType == QStringLiteral("emitter") || segType == QStringLiteral("trail")) {
			out += QStringLiteral("\t\t\tduration %1\n").arg(formatRangePair(s.life, true));
		}
		const FxScalarEnvelope& sizeEnv = (s.kind == FxStageKind::Light) ? s.lightRadius : s.size;
		out += QStringLiteral("\t\t\tsize { envelope %1; start %2; end %3; }\n")
				   .arg(fxCurveKindId(sizeEnv.curve), formatRangePair(sizeEnv.start, true), formatRangePair(sizeEnv.end, true));
		out += QStringLiteral("\t\t\ttint { envelope %1; start %2, %3, %4; end %5, %6, %7; }\n")
				   .arg(fxCurveKindId(s.color.curve), formatNum(s.color.startMin.r), formatNum(s.color.startMin.g), formatNum(s.color.startMin.b),
					   formatNum(s.color.endMin.r), formatNum(s.color.endMin.g), formatNum(s.color.endMin.b));
		if (s.kind != FxStageKind::Light) {
			out += QStringLiteral("\t\t\tfade { envelope %1; start %2; end %3; }\n")
					   .arg(fxCurveKindId(s.alpha.curve), formatRangePair(s.alpha.start, true), formatRangePair(s.alpha.end, true));
		}
		if (s.kind == FxStageKind::Line || s.kind == FxStageKind::Tail) {
			out += QStringLiteral("\t\t\tlength { start %1; end %2; }\n")
					   .arg(formatRangePair(s.length.start, true), formatRangePair(s.length.end, true));
		}
		if (s.kind == FxStageKind::Electricity) {
			out += QStringLiteral("\t\t\tforks %1\n").arg(s.forks);
			out += QStringLiteral("\t\t\tjitterSize %1\n").arg(formatNum(s.deviation));
			out += QStringLiteral("\t\t\tjitterRate %1\n").arg(formatNum(s.jitterRate));
		}
		if (!s.offset.min.isNull() || s.distribution != FxDistributionShape::Point) {
			const QVector3D lo = s.offset.min - s.distributionSize;
			const QVector3D hi = s.offset.max + s.distributionSize;
			const QString shape = s.distribution == FxDistributionShape::Point ? QStringLiteral("point") : fxDistributionShapeId(s.distribution);
			out += QStringLiteral("\t\t\toffset { %1 %2, %3; }\n").arg(shape, formatVec3(lo, true), formatVec3(hi, true));
		}
		if (s.directionMode == FxDirectionMode::VelocityRange && (!s.velocity.min.isNull() || !s.velocity.max.isNull())) {
			out += QStringLiteral("\t\t\tvelocity { box %1, %2; }\n").arg(formatVec3(s.velocity.min, true), formatVec3(s.velocity.max, true));
		} else if (s.speed.max > 1e-3 && s.kind != FxStageKind::Light && s.kind != FxStageKind::Decal) {
			const float sp = static_cast<float>(s.speed.max);
			out += QStringLiteral("\t\t\tvelocity { sphere %1, %2, %3, %4, %5, %6; }\n")
					   .arg(formatNum(-sp * 0.5), formatNum(-sp * 0.5), formatNum(sp * 0.25), formatNum(sp * 0.5), formatNum(sp * 0.5),
						   formatNum(sp));
		}
		if (std::abs(s.gravity.max) > 1e-4) {
			out += QStringLiteral("\t\t\tgravity %1\n").arg(formatRangePair({s.gravity.min / 240.0, s.gravity.max / 240.0}, true));
		}
		if (s.bounce > 1e-4) {
			out += QStringLiteral("\t\t\tbounce %1\n").arg(formatNum(s.bounce));
		}
		if (s.kind == FxStageKind::Light && s.noShadows) {
			out += QStringLiteral("\t\t\tshadows 0\n");
		}
		if (std::abs(s.tiling - 1.0) > 1e-4) {
			out += QStringLiteral("\t\t\ttiling %1\n").arg(formatNum(s.tiling));
		}
		out += QStringLiteral("\t\t}\n");
		out += QStringLiteral("\t}\n");
	}
	out += QStringLiteral("}\n");
	return out;
}

QString serializeRavenOrCodEfx(const FxDefinition& def, bool isCod)
{
	QString out;
	if (def.repeatDelay > 1e-4) {
		out += QStringLiteral("repeatDelay %1\n\n").arg(static_cast<int>(std::lround(def.repeatDelay * 1000.0)));
	}
	if (def.cutOffDistance > 1e-4) {
		out += QStringLiteral("%1 %2\n\n")
				   .arg(isCod ? QStringLiteral("cullRange") : QStringLiteral("cullrange"))
				   .arg(formatNum(def.cutOffDistance));
	}
	for (const FxStage& s : def.stages) {
		QString blockName = QStringLiteral("Particle");
		switch (s.kind) {
		case FxStageKind::Particle:
			blockName = (isCod && s.blend == FxBlendMode::Alpha) ? QStringLiteral("Cloud") : QStringLiteral("Particle");
			break;
		case FxStageKind::OrientedSprite:
			blockName = QStringLiteral("OrientedParticle");
			break;
		case FxStageKind::Line:
		case FxStageKind::Trail:
			blockName = QStringLiteral("Line");
			break;
		case FxStageKind::Tail:
			blockName = QStringLiteral("Tail");
			break;
		case FxStageKind::Cylinder:
			blockName = QStringLiteral("Cylinder");
			break;
		case FxStageKind::Electricity:
			blockName = QStringLiteral("Electricity");
			break;
		case FxStageKind::Light:
			blockName = QStringLiteral("Light");
			break;
		case FxStageKind::Decal:
			blockName = QStringLiteral("Decal");
			break;
		case FxStageKind::Model:
			blockName = QStringLiteral("Emitter");
			break;
		case FxStageKind::Sound:
			blockName = QStringLiteral("Sound");
			break;
		case FxStageKind::CameraShake:
			blockName = QStringLiteral("CameraShake");
			break;
		case FxStageKind::ScreenFlash:
			blockName = QStringLiteral("ScreenFlash");
			break;
		case FxStageKind::SubEffect:
			blockName = QStringLiteral("FxRunner");
			break;
		}
		out += QStringLiteral("%1\n{\n").arg(blockName);
		if (!s.name.isEmpty()) {
			out += QStringLiteral("\tname \"%1\"\n").arg(s.name);
		}
		QStringList flags;
		if (s.blend == FxBlendMode::Alpha) {
			flags << QStringLiteral("useAlpha");
		}
		if (s.usePhysics) {
			flags << QStringLiteral("usePhysics");
		}
		if (s.relative || s.locked) {
			flags << QStringLiteral("relative");
		}
		if (s.killOnImpact) {
			flags << QStringLiteral("killOnImpact");
		}
		if (!flags.isEmpty()) {
			out += QStringLiteral("\tflags %1\n").arg(flags.join(QLatin1Char(' ')));
		}
		if (s.count.max > 1.0) {
			out += QStringLiteral("\tcount %1\n").arg(formatRangePair(s.count, false));
		}
		if (s.kind != FxStageKind::Sound) {
			const FxRange lifeMs {std::max(10.0, s.life.min * 1000.0), std::max(10.0, s.life.max * 1000.0)};
			out += QStringLiteral("\tlife %1\n").arg(formatRangePair(lifeMs, false));
		}
		if (s.delay.max > 1e-4) {
			out += QStringLiteral("\tdelay %1\n").arg(formatRangePair({s.delay.min * 1000.0, s.delay.max * 1000.0}, false));
		}
		if (!s.offset.min.isNull() || s.offset.isRange()) {
			if (s.offset.isRange()) {
				out += QStringLiteral("\t%1 %2 %3\n")
						   .arg(isCod ? QStringLiteral("origin1") : QStringLiteral("origin"), formatVec3(s.offset.min, false),
							   formatVec3(s.offset.max, false));
			} else {
				out += QStringLiteral("\t%1 %2\n").arg(isCod ? QStringLiteral("origin1") : QStringLiteral("origin"), formatVec3(s.offset.min, false));
			}
		}
		if (s.kind == FxStageKind::Line || s.kind == FxStageKind::Cylinder || s.kind == FxStageKind::Electricity) {
			out += QStringLiteral("\torigin2 %1\n").arg(formatVec3(s.origin2, false));
		}
		if (s.kind == FxStageKind::Particle || s.kind == FxStageKind::Tail || s.kind == FxStageKind::Model) {
			if (s.directionMode == FxDirectionMode::VelocityRange) {
				if (isCod) {
					out += QStringLiteral("\tvelocity1 %1\n").arg(formatVec3(s.velocity.min, false));
					out += QStringLiteral("\tvelocity2 %1\n").arg(formatVec3(s.velocity.max, false));
				} else {
					out += QStringLiteral("\tvelocity %1 %2\n").arg(formatVec3(s.velocity.min, false), formatVec3(s.velocity.max, false));
				}
			} else if (s.speed.max > 1e-3) {
				const float sp = static_cast<float>(s.speed.max);
				out += QStringLiteral("\tvelocity %1 %2\n")
						   .arg(formatVec3({-sp * 0.55f, -sp * 0.55f, sp * 0.35f}, false), formatVec3({sp * 0.55f, sp * 0.55f, sp}, false));
			}
		}
		if (!s.acceleration.isNull()) {
			out += QStringLiteral("\tacceleration %1\n").arg(formatVec3(s.acceleration, false));
		}
		if (std::abs(s.gravity.max) > 1e-4) {
			out += QStringLiteral("\tgravity %1\n").arg(formatRangePair(s.gravity, false));
		}
		if (s.bounce > 1e-4) {
			out += QStringLiteral("\tbounce %1\n").arg(formatNum(s.bounce));
		}
		if (s.kind == FxStageKind::Electricity) {
			out += QStringLiteral("\tdeviation %1\n").arg(formatNum(s.deviation));
		}
		if (s.kind == FxStageKind::CameraShake) {
			out += QStringLiteral("\tintensity %1\n").arg(formatNum(s.shakeAmplitude));
			out += QStringLiteral("\tradius %1\n").arg(formatNum(s.shakeDistance));
		} else if (s.kind != FxStageKind::Sound && s.kind != FxStageKind::SubEffect) {
			const FxScalarEnvelope& sizeEnv = (s.kind == FxStageKind::Light) ? s.lightRadius : s.size;
			out += QStringLiteral("\tsize\n\t{\n\t\tstart %1\n\t\tend %2\n\t\tflags %3\n\t}\n")
					   .arg(formatRangePair(sizeEnv.start, false), formatRangePair(sizeEnv.end, false), fxCurveKindId(sizeEnv.curve));
			if (s.kind == FxStageKind::Tail) {
				out += QStringLiteral("\tlength\n\t{\n\t\tstart %1\n\t\tend %2\n\t\tflags %3\n\t}\n")
						   .arg(formatRangePair(s.length.start, false), formatRangePair(s.length.end, false), fxCurveKindId(s.length.curve));
			}
			out += QStringLiteral("\trgb\n\t{\n\t\tstart %1 %2 %3\n\t\tend %4 %5 %6\n\t\tflags %7\n\t}\n")
					   .arg(formatNum(s.color.startMin.r), formatNum(s.color.startMin.g), formatNum(s.color.startMin.b),
						   formatNum(s.color.endMin.r), formatNum(s.color.endMin.g), formatNum(s.color.endMin.b),
						   fxCurveKindId(s.color.curve));
			if (s.kind != FxStageKind::Light) {
				out += QStringLiteral("\talpha\n\t{\n\t\tstart %1\n\t\tend %2\n\t\tflags %3\n\t}\n")
						   .arg(formatRangePair(s.alpha.start, false), formatRangePair(s.alpha.end, false), fxCurveKindId(s.alpha.curve));
			}
		}
		if (!s.material.isEmpty()) {
			out += QStringLiteral("\tshaders\n\t[\n\t\t%1\n").arg(s.material);
			for (const QString& extra : s.secondaryMaterials) {
				out += QStringLiteral("\t\t%1\n").arg(extra);
			}
			out += QStringLiteral("\t]\n");
		}
		if (!s.model.isEmpty()) {
			out += QStringLiteral("\tmodels\n\t[\n\t\t%1\n\t]\n").arg(s.model);
		}
		if (!s.sound.isEmpty()) {
			out += QStringLiteral("\tsounds\n\t[\n\t\t%1\n\t]\n").arg(s.sound);
		}
		if (!s.subEffect.isEmpty()) {
			out += QStringLiteral("\tplayFx\n\t[\n\t\t%1\n\t]\n").arg(s.subEffect);
		}
		out += QStringLiteral("}\n\n");
	}
	return out;
}

QString serializeIdTech3Particle(const FxDefinition& def)
{
	QString out;
	out += QStringLiteral("particleSystem %1\n{\n").arg(def.name);
	for (const FxStage& s : def.stages) {
		out += QStringLiteral("\tejector\n\t{\n");
		out += QStringLiteral("\t\tparticle\n\t\t{\n");
		if (!s.material.isEmpty()) {
			out += QStringLiteral("\t\t\tshader sync %1\n").arg(s.material);
		}
		if (!s.model.isEmpty()) {
			out += QStringLiteral("\t\t\tmodel %1\n").arg(s.model);
		}
		out += QStringLiteral("\t\t\tdisplacement %1 %2\n").arg(formatVec3(s.offset.min, false), formatNum(s.distributionSize.length()));
		out += QStringLiteral("\t\t\tvelocityType static\n");
		out += QStringLiteral("\t\t\tvelocityDir %1\n").arg(formatVec3(s.axis.isNull() ? QVector3D(0.0f, 0.0f, 1.0f) : s.axis, false));
		out += QStringLiteral("\t\t\tvelocityMagnitude %1\n").arg(formatNum(std::max(10.0, s.speed.max)));
		out += QStringLiteral("\t\t\tvelocityCone %1\n").arg(formatNum(s.coneAngle));
		if (std::abs(s.gravity.max) > 1e-4) {
			out += QStringLiteral("\t\t\tacceleration 0 0 -1 %1\n").arg(formatNum(s.gravity.max));
		}
		out += QStringLiteral("\t\t\tradius 0 %1 %2\n").arg(formatNum(s.size.start.max), formatNum(s.size.end.max));
		out += QStringLiteral("\t\t\talpha 0 %1 %2\n").arg(formatNum(s.alpha.start.max), formatNum(s.alpha.end.min));
		out += QStringLiteral("\t\t\tcolor %1 %2 %3 %4 %5 %6\n")
				   .arg(formatNum(s.color.startMin.r), formatNum(s.color.startMin.g), formatNum(s.color.startMin.b),
					   formatNum(s.color.endMin.r), formatNum(s.color.endMin.g), formatNum(s.color.endMin.b));
		out += QStringLiteral("\t\t\trotation 0 %1 %2\n").arg(formatNum(s.rotation.min), formatNum(s.rotationSpeed.max));
		if (s.bounce > 1e-4) {
			out += QStringLiteral("\t\t\tbounce %1\n").arg(formatNum(s.bounce));
		}
		out += QStringLiteral("\t\t\tlifeTime %1\n").arg(static_cast<int>(std::lround(std::max(50.0, s.life.max * 1000.0))));
		out += QStringLiteral("\t\t}\n");
		if (s.cycles == 0.0) {
			out += QStringLiteral("\t\tcount infinite\n");
		} else {
			out += QStringLiteral("\t\tcount %1\n").arg(std::max(1, static_cast<int>(std::lround(s.count.max))));
		}
		out += QStringLiteral("\t\tdelay %1\n").arg(static_cast<int>(std::lround(s.delay.min * 1000.0)));
		const double periodMs = s.rate.max > 0.1 ? (1000.0 / s.rate.max) : 60.0;
		out += QStringLiteral("\t\tperiod %1 0 0\n").arg(static_cast<int>(std::lround(std::clamp(periodMs, 10.0, 2000.0))));
		out += QStringLiteral("\t}\n");
	}
	out += QStringLiteral("}\n");
	return out;
}

} // namespace

FxSystem detectFxSystem(const QString& text, const QString& sourcePath)
{
	const QString lowerPath = sourcePath.trimmed().toLower();
	const QVector<FxToken> tokens = tokenizeFx(text);

	bool hasFxDecl = false;
	bool hasEffectDecl = false;
	bool hasSegment = false;
	bool hasParticleDecl = false;
	bool hasParticleSystem = false;
	bool hasEjector = false;
	bool hasRavenBlock = false;
	bool hasCodMarker = false;

	for (qsizetype i = 0; i < tokens.size(); ++i) {
		const FxToken& t = tokens.at(i);
		if (t.quoted) {
			continue;
		}
		const QString w = t.text.toLower();
		if (w == QStringLiteral("particlesystem")) {
			hasParticleSystem = true;
		} else if (w == QStringLiteral("ejector")) {
			hasEjector = true;
		} else if (w == QStringLiteral("effect") && i + 2 < tokens.size() && tokens.at(i + 2).text == QLatin1String("{")) {
			hasEffectDecl = true;
		} else if (w == QStringLiteral("segment")) {
			hasSegment = true;
		} else if (w == QStringLiteral("fx") && i + 2 < tokens.size() && tokens.at(i + 2).text == QLatin1String("{")) {
			hasFxDecl = true;
		} else if (w == QStringLiteral("particle") && i + 2 < tokens.size() && tokens.at(i + 2).text == QLatin1String("{")) {
			hasParticleDecl = true;
		} else if ((w == QStringLiteral("particle") || w == QStringLiteral("line") || w == QStringLiteral("tail")
					   || w == QStringLiteral("cylinder") || w == QStringLiteral("electricity") || w == QStringLiteral("orientedparticle")
					   || w == QStringLiteral("fxrunner") || w == QStringLiteral("camerashake") || w == QStringLiteral("screenflash")
					   || w == QStringLiteral("light") || w == QStringLiteral("decal") || w == QStringLiteral("sound")
					   || w == QStringLiteral("emitter") || w == QStringLiteral("cloud"))
			&& i + 1 < tokens.size() && tokens.at(i + 1).text == QLatin1String("{")) {
			hasRavenBlock = true;
			if (w == QStringLiteral("cloud")) {
				hasCodMarker = true;
			}
		} else if (w == QStringLiteral("velocity1") || w == QStringLiteral("velocity2") || w == QStringLiteral("spawnrange")
			|| w == QStringLiteral("windfactor") || w == QStringLiteral("lightingfrac")) {
			hasCodMarker = true;
		}
	}

	if (hasParticleSystem || (hasEjector && lowerPath.endsWith(QStringLiteral(".particle")))) {
		return FxSystem::IdTech3Particle;
	}
	if (hasEffectDecl || hasSegment) {
		return FxSystem::Quake4Bse;
	}
	if (hasFxDecl) {
		return FxSystem::Doom3Fx;
	}
	if (hasParticleDecl) {
		return FxSystem::Doom3Particle;
	}
	if (hasRavenBlock) {
		return hasCodMarker ? FxSystem::CodEfx : FxSystem::RavenEfx;
	}

	// Extension fallback for empty/new files.
	if (lowerPath.endsWith(QStringLiteral(".prt"))) {
		return FxSystem::Doom3Particle;
	}
	if (lowerPath.endsWith(QStringLiteral(".efx"))) {
		return hasCodMarker ? FxSystem::CodEfx : FxSystem::RavenEfx;
	}
	if (lowerPath.endsWith(QStringLiteral(".particle"))) {
		return FxSystem::IdTech3Particle;
	}
	if (lowerPath.endsWith(QStringLiteral(".fx"))) {
		if (lowerPath.contains(QStringLiteral("effects/"))) {
			return FxSystem::Quake4Bse;
		}
		return FxSystem::Doom3Fx;
	}
	return FxSystem::Unknown;
}

FxDocument parseFxScript(const QString& text, const QString& sourcePath, FxSystem hint)
{
	FxDocument doc;
	doc.sourcePath = sourcePath;
	doc.text = text;
	doc.system = hint != FxSystem::Unknown ? hint : detectFxSystem(text, sourcePath);

	const QVector<FxToken> tokens = tokenizeFx(text, &doc.diagnostics);
	if (doc.system == FxSystem::Unknown && !tokens.isEmpty()) {
		doc.diagnostics.push_back({FxDiagnosticSeverity::Error, QStringLiteral("unknown-fx-format"),
			QCoreApplication::translate("SlopStudioFxScript",
				"Could not recognise an idTech 3 or idTech 4 FX format in this script (expected Doom 3 fx/particle, Quake 4 BSE effect, Raven/CoD .efx, or idTech 3 particleSystem)."),
			1, -1});
		return doc;
	}

	switch (doc.system) {
	case FxSystem::Doom3Fx:
		parseDoom3FxDocument(tokens, doc);
		break;
	case FxSystem::Doom3Particle:
		parseDoom3PrtDocument(tokens, doc);
		break;
	case FxSystem::Quake4Bse:
		parseQuake4BseDocument(tokens, doc);
		break;
	case FxSystem::RavenEfx:
	case FxSystem::CodEfx:
		parseEfxDocument(tokens, doc, doc.system);
		break;
	case FxSystem::IdTech3Particle:
		parseIdTech3ParticleDocument(tokens, doc);
		break;
	case FxSystem::Unknown:
		break;
	}

	for (FxDefinition& def : doc.effects) {
		const QVector<FxDiagnostic> issues = validateFxDefinition(def, nullptr);
		def.diagnostics.append(issues);
	}
	return doc;
}

QVector<FxDiagnostic> validateFxDefinition(const FxDefinition& definition, const PackageArchiveReader* package)
{
	QVector<FxDiagnostic> issues;
	if (!isValidFxName(definition.name, definition.system)) {
		issues.push_back({FxDiagnosticSeverity::Error, QStringLiteral("invalid-effect-name"),
			QCoreApplication::translate("SlopStudioFxScript", "Effect name '%1' is empty or contains characters the engine lexer splits.").arg(definition.name),
			definition.startLine, -1});
	}
	if (definition.stages.isEmpty()) {
		issues.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("empty-effect"),
			QCoreApplication::translate("SlopStudioFxScript", "Effect '%1' has no active stages or actions and will draw nothing.").arg(definition.name),
			definition.startLine, -1});
	}

	QSet<QString> stageNames;
	for (const FxStage& stage : definition.stages) {
		if (!stage.name.isEmpty()) {
			stageNames.insert(stage.name.toLower());
		}
	}

	QSet<QString> seenNames;
	double totalPeakParticles = 0.0;
	for (int i = 0; i < definition.stages.size(); ++i) {
		const FxStage& s = definition.stages.at(i);
		if (!s.name.isEmpty()) {
			const QString key = s.name.toLower();
			if (seenNames.contains(key)) {
				issues.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("duplicate-stage-name"),
					QCoreApplication::translate("SlopStudioFxScript", "Stage name '%1' is used more than once in this effect.").arg(s.name),
					s.sourceLine, i});
			}
			seenNames.insert(key);
		}
		if (s.duration.max <= 0.0 && s.life.max <= 0.0) {
			issues.push_back({FxDiagnosticSeverity::Error, QStringLiteral("zero-duration"),
				QCoreApplication::translate("SlopStudioFxScript", "Stage '%1' has a zero or negative lifetime.").arg(s.name),
				s.sourceLine, i});
		}
		if (s.delay.min < 0.0) {
			issues.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("negative-delay"),
				QCoreApplication::translate("SlopStudioFxScript", "Stage '%1' has a negative start delay.").arg(s.name),
				s.sourceLine, i});
		}
		if (!s.fireSibling.isEmpty() && !stageNames.contains(s.fireSibling.toLower())) {
			issues.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("missing-fire-target"),
				QCoreApplication::translate("SlopStudioFxScript", "Stage '%1' triggers sibling '%2', which is not defined in this effect.")
					.arg(s.name, s.fireSibling),
				s.sourceLine, i});
		}
		if (s.kind == FxStageKind::Sound && s.sound.isEmpty()) {
			issues.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("missing-sound"),
				QCoreApplication::translate("SlopStudioFxScript", "Sound stage '%1' does not name a sound shader or audio file.").arg(s.name),
				s.sourceLine, i});
		}
		if (s.kind == FxStageKind::Model && s.model.isEmpty()) {
			issues.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("missing-model"),
				QCoreApplication::translate("SlopStudioFxScript", "Model stage '%1' does not specify a mesh asset.").arg(s.name),
				s.sourceLine, i});
		}
		if (s.emissionMode == FxEmissionMode::Continuous) {
			totalPeakParticles += std::max(0.0, s.rate.max) * std::max(0.1, s.life.max);
		} else {
			totalPeakParticles += std::max(0.0, s.count.max);
		}

		// Optional package asset existence check.
		if (package) {
			QSet<QString> packagePaths;
			for (const PackageEntry& pe : package->entries()) {
				if (pe.kind == PackageEntryKind::File) {
					QString vp = pe.virtualPath.toLower();
					vp.replace(QLatin1Char('\\'), QLatin1Char('/'));
					packagePaths.insert(vp);
				}
			}
			const auto existsCandidate = [&](const QString& ref, const QStringList& exts) {
				QString clean = ref.trimmed().toLower();
				clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
				if (clean.isEmpty() || clean.startsWith(QLatin1Char('_'))) {
					return true;
				}
				if (packagePaths.contains(clean)) {
					return true;
				}
				for (const QString& ext : exts) {
					if (packagePaths.contains(clean + ext)) {
						return true;
					}
				}
				return false;
			};
			if (!s.model.isEmpty() && !existsCandidate(s.model, {QStringLiteral(".lwo"), QStringLiteral(".ase"), QStringLiteral(".md3"), QStringLiteral(".md5mesh")})) {
				issues.push_back({FxDiagnosticSeverity::Info, QStringLiteral("unresolved-model"),
					QCoreApplication::translate("SlopStudioFxScript", "Model '%1' was not found in the open package (procedural preview used).").arg(s.model),
					s.sourceLine, i});
			}
		}
	}

	if (totalPeakParticles > 1024.0) {
		issues.push_back({FxDiagnosticSeverity::Warning, QStringLiteral("high-particle-budget"),
			QCoreApplication::translate("SlopStudioFxScript",
				"Estimated peak particle count (%1) exceeds 1024; preview clamps per-stage bursts for real-time responsiveness.")
				.arg(static_cast<int>(std::lround(totalPeakParticles))),
			definition.startLine, -1});
	}
	return issues;
}

QString serializeFxDefinition(const FxDefinition& definition, FxSystem targetSystem)
{
	const FxSystem sys = targetSystem != FxSystem::Unknown ? targetSystem : definition.system;
	switch (sys) {
	case FxSystem::Doom3Fx:
		return serializeDoom3Fx(definition);
	case FxSystem::Doom3Particle:
		return serializeDoom3Prt(definition);
	case FxSystem::Quake4Bse:
		return serializeQuake4Bse(definition);
	case FxSystem::RavenEfx:
		return serializeRavenOrCodEfx(definition, false);
	case FxSystem::CodEfx:
		return serializeRavenOrCodEfx(definition, true);
	case FxSystem::IdTech3Particle:
		return serializeIdTech3Particle(definition);
	case FxSystem::Unknown:
		break;
	}
	return serializeQuake4Bse(definition);
}

QString replaceFxDefinitionText(const QString& documentText, const FxDefinition& existing, const FxDefinition& updated)
{
	const QString replacement = serializeFxDefinition(updated);
	if (existing.system == FxSystem::RavenEfx || existing.system == FxSystem::CodEfx || documentText.isEmpty()
		|| existing.endOffset <= existing.startOffset || existing.endOffset > documentText.size()) {
		return replacement;
	}
	QString out = documentText;
	QString trimmed = replacement;
	while (trimmed.endsWith(QLatin1Char('\n'))) {
		trimmed.chop(1);
	}
	out.replace(existing.startOffset, existing.endOffset - existing.startOffset, trimmed);
	return out;
}

QString appendFxDefinitionText(const QString& documentText, const FxDefinition& addition)
{
	const QString block = serializeFxDefinition(addition);
	if (addition.system == FxSystem::RavenEfx || addition.system == FxSystem::CodEfx || documentText.trimmed().isEmpty()) {
		return block;
	}
	QString out = documentText;
	if (!out.endsWith(QLatin1Char('\n'))) {
		out += QLatin1Char('\n');
	}
	if (!out.endsWith(QStringLiteral("\n\n"))) {
		out += QLatin1Char('\n');
	}
	out += block;
	return out;
}

QString removeFxDefinitionText(const QString& documentText, const FxDefinition& existing)
{
	if (existing.endOffset <= existing.startOffset || existing.endOffset > documentText.size()) {
		return {};
	}
	QString out = documentText;
	qsizetype end = existing.endOffset;
	while (end < out.size() && (out.at(end) == QLatin1Char('\r') || out.at(end) == QLatin1Char('\n'))) {
		++end;
	}
	out.remove(existing.startOffset, end - existing.startOffset);
	return out;
}

QVector<FxTemplate> fxTemplates(FxSystem filter)
{
	static const QVector<FxTemplate> all = [] {
		QVector<FxTemplate> list;
		list.push_back({
			QStringLiteral("q4-blaster-impact"),
			FxSystem::Quake4Bse,
			QCoreApplication::translate("SlopStudioFxScript", "Quake 4 BSE: Plasma Blaster Impact"),
			QCoreApplication::translate("SlopStudioFxScript", "Weapons"),
			QCoreApplication::translate("SlopStudioFxScript",
				"Multi-segment BSE impact with glowing additive sparks, dynamic orange point light, expanding plasma ring, rising smoke plume, and sound cue."),
			QStringLiteral("effects/weapons/blaster/impact"),
			QStringLiteral(
				"effect effects/weapons/blaster/impact\n"
				"{\n"
				"\tsize 96\n"
				"\tcutOffDistance 1536\n"
				"\tsegment effect \"core_flash\"\n"
				"\t{\n"
				"\t\tduration 0.35\n"
				"\t\tlight\n"
				"\t\t{\n"
				"\t\t\tmaterial \"lights/defaultPointLight\"\n"
				"\t\t\tsize { envelope decay; start 280; end 24; }\n"
				"\t\t\ttint { envelope decay; start 1.0, 0.62, 0.18; end 0.9, 0.18, 0.02; }\n"
				"\t\t\toffset { point 0, 0, 22; }\n"
				"\t\t\tshadows 0\n"
				"\t\t}\n"
				"\t}\n"
				"\tsegment effect \"shockwave_ring\"\n"
				"\t{\n"
				"\t\tduration 0.55\n"
				"\t\toriented\n"
				"\t\t{\n"
				"\t\t\tmaterial \"gfx/effects/shockwave_ring\"\n"
				"\t\t\tblend add\n"
				"\t\t\tsize { envelope easeout; start 8; end 92; }\n"
				"\t\t\ttint { envelope linear; start 1.0, 0.72, 0.25; end 0.95, 0.28, 0.05; }\n"
				"\t\t\tfade { envelope easeout; start 0.95; end 0.0; }\n"
				"\t\t\toffset { point 0, 0, 4; }\n"
				"\t\t}\n"
				"\t}\n"
				"\tsegment spawner \"sparks_burst\"\n"
				"\t{\n"
				"\t\tcount 28, 42\n"
				"\t\tduration 0.75, 1.25\n"
				"\t\tsprite\n"
				"\t\t{\n"
				"\t\t\tmaterial \"gfx/effects/spark_orange\"\n"
				"\t\t\tblend add\n"
				"\t\t\tsize { envelope linear; start 5, 9; end 0.6, 1.4; }\n"
				"\t\t\ttint { envelope linear; start 1.0, 0.85, 0.4; end 1.0, 0.25, 0.02; }\n"
				"\t\t\tfade { envelope easeout; start 1.0; end 0.0; }\n"
				"\t\t\tvelocity { box -150, -150, 70, 150, 150, 240; }\n"
				"\t\t\tgravity 1.2, 1.6\n"
				"\t\t\tbounce 0.45\n"
				"\t\t}\n"
				"\t}\n"
				"\tsegment emitter \"smoke_plume\"\n"
				"\t{\n"
				"\t\trate 18, 26\n"
				"\t\tdelay 0.05\n"
				"\t\tduration 1.1\n"
				"\t\tsprite\n"
				"\t\t{\n"
				"\t\t\tmaterial \"gfx/effects/smoke_puff\"\n"
				"\t\t\tblend alpha\n"
				"\t\t\tduration 1.2, 1.6\n"
				"\t\t\tsize { envelope easeout; start 14, 22; end 54, 72; }\n"
				"\t\t\ttint { envelope linear; start 0.42, 0.38, 0.36; end 0.14, 0.14, 0.16; }\n"
				"\t\t\tfade { envelope bell; start 0.55; end 0.0; }\n"
				"\t\t\tvelocity { sphere -26, -26, 35, 26, 26, 85; }\n"
				"\t\t\tgravity -0.12\n"
				"\t\t}\n"
				"\t}\n"
				"\tsegment decal \"scorch_mark\"\n"
				"\t{\n"
				"\t\tduration 2.2\n"
				"\t\tdecal\n"
				"\t\t{\n"
				"\t\t\tmaterial \"textures/decals/scorch01\"\n"
				"\t\t\tblend alpha\n"
				"\t\t\tsize { envelope constant; start 52; end 52; }\n"
				"\t\t\ttint { start 0.12, 0.10, 0.09; end 0.12, 0.10, 0.09; }\n"
				"\t\t\tfade { envelope linear; start 0.9; end 0.0; }\n"
				"\t\t}\n"
				"\t}\n"
				"\tsegment sound \"impact_sfx\"\n"
				"\t{\n"
				"\t\tsoundShader \"weapon_blaster_impact\"\n"
				"\t\tfreqShift 0.92, 1.08\n"
				"\t}\n"
				"}\n"),
		});
		list.push_back({
			QStringLiteral("q4-lightning-arc"),
			FxSystem::Quake4Bse,
			QCoreApplication::translate("SlopStudioFxScript", "Quake 4 BSE: Strogg Lightning Arc"),
			QCoreApplication::translate("SlopStudioFxScript", "Energy"),
			QCoreApplication::translate("SlopStudioFxScript",
				"Procedural 3D branching electricity arc with jitter, electric cyan point light, and orbiting plasma trail."),
			QStringLiteral("effects/weapons/lightning/arc"),
			QStringLiteral(
				"effect effects/weapons/lightning/arc\n"
				"{\n"
				"\tsize 128\n"
				"\tcutOffDistance 2048\n"
				"\tsegment effect \"arc_bolt\"\n"
				"\t{\n"
				"\t\tduration 1.8\n"
				"\t\telectricity\n"
				"\t\t{\n"
				"\t\t\tmaterial \"gfx/effects/lightning_arc\"\n"
				"\t\t\tblend add\n"
				"\t\t\tsize { envelope bell; start 5; end 2; }\n"
				"\t\t\ttint { envelope linear; start 0.55, 0.90, 1.0; end 0.20, 0.50, 1.0; }\n"
				"\t\t\tfade { envelope bell; start 1.0; end 0.35; }\n"
				"\t\t\toffset { point -56, 0, 28; }\n"
				"\t\t\tforks 4\n"
				"\t\t\tjitterSize 18\n"
				"\t\t\tjitterRate 20\n"
				"\t\t}\n"
				"\t}\n"
				"\tsegment effect \"arc_light\"\n"
				"\t{\n"
				"\t\tduration 1.8\n"
				"\t\tlight\n"
				"\t\t{\n"
				"\t\t\tmaterial \"lights/defaultPointLight\"\n"
				"\t\t\tsize { envelope wave; start 260; end 190; }\n"
				"\t\t\ttint { envelope wave; start 0.35, 0.80, 1.0; end 0.15, 0.50, 0.95; }\n"
				"\t\t\toffset { point 0, 0, 38; }\n"
				"\t\t\tshadows 0\n"
				"\t\t}\n"
				"\t}\n"
				"\tsegment emitter \"ion_sparks\"\n"
				"\t{\n"
				"\t\trate 26\n"
				"\t\tduration 1.6\n"
				"\t\tsprite\n"
				"\t\t{\n"
				"\t\t\tmaterial \"gfx/effects/spark_cyan\"\n"
				"\t\t\tblend add\n"
				"\t\t\tduration 0.55, 0.9\n"
				"\t\t\tsize { envelope linear; start 4, 7; end 0.5, 1.0; }\n"
				"\t\t\ttint { start 0.7, 0.95, 1.0; end 0.15, 0.45, 1.0; }\n"
				"\t\t\tfade { envelope easeout; start 1.0; end 0.0; }\n"
				"\t\t\toffset { sphere -32, -12, 24, 32, 12, 52; }\n"
				"\t\t\tvelocity { box -80, -80, 15, 80, 80, 120; }\n"
				"\t\t\tgravity 0.9\n"
				"\t\t}\n"
				"\t}\n"
				"}\n"),
		});
		list.push_back({
			QStringLiteral("d3-barrel-explosion"),
			FxSystem::Doom3Fx,
			QCoreApplication::translate("SlopStudioFxScript", "Doom 3 FX: Barrel Explosion"),
			QCoreApplication::translate("SlopStudioFxScript", "Explosions"),
			QCoreApplication::translate("SlopStudioFxScript",
				"Classic Doom 3 fx declaration combining flash light, fireball particle action, shockwave ring, scorch decal, camera shake, and explosion sound."),
			QStringLiteral("fx/barrel_explosion"),
			QStringLiteral(
				"fx fx/barrel_explosion\n"
				"{\n"
				"\t{\n"
				"\t\tname \"flash_light\"\n"
				"\t\tdelay 0\n"
				"\t\tduration 0.45\n"
				"\t\tlight \"lights/defaultPointLight\", 1.0, 0.65, 0.2, 320\n"
				"\t\toffset 0, 0, 24\n"
				"\t\tfadeIn 0.04\n"
				"\t\tfadeOut 0.35\n"
				"\t\tnoshadows\n"
				"\t}\n"
				"\t{\n"
				"\t\tname \"fireball\"\n"
				"\t\tdelay 0.02\n"
				"\t\tduration 1.4\n"
				"\t\tparticle \"particles/barrel_fireball.prt\"\n"
				"\t\tsize 28\n"
				"\t\toffset 0, 0, 14\n"
				"\t}\n"
				"\t{\n"
				"\t\tname \"shockwave\"\n"
				"\t\tdelay 0\n"
				"\t\tduration 0.55\n"
				"\t\tshockwave \"shockwave_ring\"\n"
				"\t\tsize 96\n"
				"\t\toffset 0, 0, 4\n"
				"\t}\n"
				"\t{\n"
				"\t\tname \"scorch\"\n"
				"\t\tdelay 0.05\n"
				"\t\tduration 2.5\n"
				"\t\tdecal \"textures/decals/burn01\"\n"
				"\t\tsize 64\n"
				"\t\tfadeOut 0.6\n"
				"\t}\n"
				"\t{\n"
				"\t\tname \"boom_shake\"\n"
				"\t\tdelay 0\n"
				"\t\tduration 0.5\n"
				"\t\tshakes 0.5, 9, 512\n"
				"\t}\n"
				"\t{\n"
				"\t\tname \"boom_sound\"\n"
				"\t\tdelay 0\n"
				"\t\tduration 1.8\n"
				"\t\tsound \"snd_barrel_explode\"\n"
				"\t}\n"
				"}\n"),
		});
		list.push_back({
			QStringLiteral("d3-prt-vortex"),
			FxSystem::Doom3Particle,
			QCoreApplication::translate("SlopStudioFxScript", "Doom 3 Particle (.prt): Hellgate Vortex"),
			QCoreApplication::translate("SlopStudioFxScript", "Ambient"),
			QCoreApplication::translate("SlopStudioFxScript",
				"Multi-stage Doom 3 .prt particle system using helix custom paths, conical embers, and warm rising flames."),
			QStringLiteral("hellgate_vortex.prt"),
			QStringLiteral(
				"particle hellgate_vortex.prt\n"
				"{\n"
				"\t{\n"
				"\t\tcount 36\n"
				"\t\tmaterial textures/particles/flame_glow\n"
				"\t\ttime 1.8\n"
				"\t\tcycles 0\n"
				"\t\tbunching 0.15\n"
				"\t\tdistribution cylinder 24 24 4\n"
				"\t\tdirection cone 18\n"
				"\t\torientation view\n"
				"\t\tspeed \"35\" to \"75\"\n"
				"\t\tsize \"14\" to \"4\"\n"
				"\t\trotation \"-90\" to \"90\"\n"
				"\t\tfadeIn 0.15\n"
				"\t\tfadeOut 0.45\n"
				"\t\tcolor 1.0 0.48 0.12 0.95\n"
				"\t\tfadeColor 0.95 0.12 0.02 0.0\n"
				"\t\tcustomPath helix 22 0 3.2\n"
				"\t}\n"
				"\t{\n"
				"\t\tcount 28\n"
				"\t\tmaterial textures/particles/spark_ember\n"
				"\t\ttime 1.5\n"
				"\t\tcycles 0\n"
				"\t\tbunching 0.1\n"
				"\t\tdistribution sphere 18 18 10\n"
				"\t\tdirection cone 42\n"
				"\t\torientation aimed\n"
				"\t\tspeed \"70\" to \"135\"\n"
				"\t\tsize \"3.5\" to \"0.8\"\n"
				"\t\tfadeIn 0.05\n"
				"\t\tfadeOut 0.4\n"
				"\t\tcolor 1.0 0.85 0.35 1.0\n"
				"\t\tfadeColor 1.0 0.28 0.04 0.0\n"
				"\t\tgravity -25\n"
				"\t}\n"
				"}\n"),
		});
		list.push_back({
			QStringLiteral("raven-saber-clash"),
			FxSystem::RavenEfx,
			QCoreApplication::translate("SlopStudioFxScript", "Raven EFX (.efx): Energy Blade Clash"),
			QCoreApplication::translate("SlopStudioFxScript", "Weapons"),
			QCoreApplication::translate("SlopStudioFxScript",
				"OpenJK / Jedi Academy style .efx with velocity tails, branching electricity arc, oriented lens ring, dynamic light, and sound."),
			QStringLiteral("effects/saber/clash"),
			QStringLiteral(
				"repeatDelay 1400\n"
				"\n"
				"Light\n"
				"{\n"
				"\tname \"clash_light\"\n"
				"\tlife 320\n"
				"\torigin 0 0 28\n"
				"\tsize\n"
				"\t{\n"
				"\t\tstart 260\n"
				"\t\tend 16\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\trgb\n"
				"\t{\n"
				"\t\tstart 0.45 0.85 1.0\n"
				"\t\tend 0.1 0.3 0.9\n"
				"\t\tflags linear\n"
				"\t}\n"
				"}\n"
				"\n"
				"Tail\n"
				"{\n"
				"\tname \"plasma_sparks\"\n"
				"\tflags usePhysics\n"
				"\tcount 24 34\n"
				"\tlife 450 950\n"
				"\torigin 0 0 28\n"
				"\tvelocity -160 -160 60 160 160 220\n"
				"\tgravity 310\n"
				"\tbounce 0.48\n"
				"\tsize\n"
				"\t{\n"
				"\t\tstart 3.5 5.5\n"
				"\t\tend 0.5 1.0\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\tlength\n"
				"\t{\n"
				"\t\tstart 20 34\n"
				"\t\tend 4 8\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\trgb\n"
				"\t{\n"
				"\t\tstart 1.0 0.92 0.65\n"
				"\t\tend 0.25 0.65 1.0\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\talpha\n"
				"\t{\n"
				"\t\tstart 1.0\n"
				"\t\tend 0.0\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\tshaders\n"
				"\t[\n"
				"\t\tgfx/effects/saber_spark\n"
				"\t]\n"
				"}\n"
				"\n"
				"Electricity\n"
				"{\n"
				"\tname \"clash_arc\"\n"
				"\tlife 480\n"
				"\torigin -28 0 22\n"
				"\torigin2 28 0 46\n"
				"\tdeviation 14\n"
				"\tsize\n"
				"\t{\n"
				"\t\tstart 4.5\n"
				"\t\tend 1.0\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\trgb\n"
				"\t{\n"
				"\t\tstart 0.75 0.95 1.0\n"
				"\t\tend 0.2 0.5 1.0\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\talpha\n"
				"\t{\n"
				"\t\tstart 1.0\n"
				"\t\tend 0.0\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\tshaders\n"
				"\t[\n"
				"\t\tgfx/effects/lightning\n"
				"\t]\n"
				"}\n"
				"\n"
				"OrientedParticle\n"
				"{\n"
				"\tname \"flare_ring\"\n"
				"\tlife 360\n"
				"\torigin 0 0 28\n"
				"\tsize\n"
				"\t{\n"
				"\t\tstart 8\n"
				"\t\tend 68\n"
				"\t\tflags easeout\n"
				"\t}\n"
				"\trgb\n"
				"\t{\n"
				"\t\tstart 0.65 0.92 1.0\n"
				"\t\tend 0.15 0.35 0.95\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\talpha\n"
				"\t{\n"
				"\t\tstart 0.95\n"
				"\t\tend 0.0\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\tshaders\n"
				"\t[\n"
				"\t\tgfx/effects/shockwave_ring\n"
				"\t]\n"
				"}\n"
				"\n"
				"Sound\n"
				"{\n"
				"\tname \"clash_sfx\"\n"
				"\tsounds\n"
				"\t[\n"
				"\t\tsound/weapons/saber/clash.wav\n"
				"\t]\n"
				"}\n"),
		});
		list.push_back({
			QStringLiteral("cod-artillery-burst"),
			FxSystem::CodEfx,
			QCoreApplication::translate("SlopStudioFxScript", "Call of Duty EFX (.efx): Artillery Blast"),
			QCoreApplication::translate("SlopStudioFxScript", "Explosions"),
			QCoreApplication::translate("SlopStudioFxScript",
				"idTech 3 Call of Duty .efx with billowing smoke cloud, bouncing shrapnel debris, fireball flash, and ground shock light."),
			QStringLiteral("fx/explosions/artillery_burst"),
			QStringLiteral(
				"cullRange 2400\n"
				"\n"
				"Light\n"
				"{\n"
				"\tname \"blast_flash\"\n"
				"\tlife 420\n"
				"\torigin1 0 0 24\n"
				"\tsize\n"
				"\t{\n"
				"\t\tstart 320\n"
				"\t\tend 18\n"
				"\t\tflags decay\n"
				"\t}\n"
				"\trgb\n"
				"\t{\n"
				"\t\tstart 1.0 0.72 0.28\n"
				"\t\tend 0.85 0.25 0.04\n"
				"\t\tflags linear\n"
				"\t}\n"
				"}\n"
				"\n"
				"Cloud\n"
				"{\n"
				"\tname \"dirt_smoke\"\n"
				"\tflags useAlpha\n"
				"\tcount 22 30\n"
				"\tlife 1400 2200\n"
				"\torigin1 -18 -18 4 18 18 18\n"
				"\tvelocity1 -55 -55 75\n"
				"\tvelocity2 55 55 180\n"
				"\tgravity 65\n"
				"\tsize\n"
				"\t{\n"
				"\t\tstart 18 28\n"
				"\t\tend 68 96\n"
				"\t\tflags easeout\n"
				"\t}\n"
				"\trgb\n"
				"\t{\n"
				"\t\tstart 0.42 0.36 0.30\n"
				"\t\tend 0.16 0.15 0.15\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\talpha\n"
				"\t{\n"
				"\t\tstart 0.72\n"
				"\t\tend 0.0\n"
				"\t\tflags easeout\n"
				"\t}\n"
				"\tshaders\n"
				"\t[\n"
				"\t\tgfx/effects/smoke_cloud\n"
				"\t]\n"
				"}\n"
				"\n"
				"Emitter\n"
				"{\n"
				"\tname \"shrapnel_debris\"\n"
				"\tflags usePhysics\n"
				"\tcount 10 14\n"
				"\tlife 1300 1900\n"
				"\torigin1 0 0 8\n"
				"\tvelocity1 -140 -140 160\n"
				"\tvelocity2 140 140 290\n"
				"\tgravity 420\n"
				"\tbounce 0.38\n"
				"\tsize\n"
				"\t{\n"
				"\t\tstart 5 9\n"
				"\t\tend 4 8\n"
				"\t\tflags constant\n"
				"\t}\n"
				"\trgb\n"
				"\t{\n"
				"\t\tstart 0.55 0.48 0.42\n"
				"\t\tend 0.35 0.30 0.28\n"
				"\t\tflags linear\n"
				"\t}\n"
				"\tmodels\n"
				"\t[\n"
				"\t\tmodels/debris/rock_chunk.md3\n"
				"\t]\n"
				"}\n"),
		});
		list.push_back({
			QStringLiteral("q3-plasma-fountain"),
			FxSystem::IdTech3Particle,
			QCoreApplication::translate("SlopStudioFxScript", "idTech 3 Particle (.particle): Plasma Fountain"),
			QCoreApplication::translate("SlopStudioFxScript", "Ambient"),
			QCoreApplication::translate("SlopStudioFxScript",
				"Tremulous / Unvanquished style particleSystem with dual ejectors: glowing cyan plasma core and bouncing droplets."),
			QStringLiteral("fx/plasmaFountainPS"),
			QStringLiteral(
				"particleSystem fx/plasmaFountainPS\n"
				"{\n"
				"\tejector\n"
				"\t{\n"
				"\t\tparticle\n"
				"\t\t{\n"
				"\t\t\tshader sync gfx/particles/plasma_orb\n"
				"\t\t\tdisplacement 0 0 4 6\n"
				"\t\t\tvelocityType static\n"
				"\t\t\tvelocityDir 0 0 1\n"
				"\t\t\tvelocityMagnitude 145\n"
				"\t\t\tvelocityCone 28\n"
				"\t\t\tacceleration 0 0 -1 220\n"
				"\t\t\tradius 0 8 2\n"
				"\t\t\talpha 0 1.0 0.0\n"
				"\t\t\tcolor 0.25 0.92 1.0 0.08 0.32 0.95\n"
				"\t\t\trotation 0 0 120\n"
				"\t\t\tbounce 0.55\n"
				"\t\t\tlifeTime 1300\n"
				"\t\t}\n"
				"\t\tcount 36\n"
				"\t\tdelay 0\n"
				"\t\tperiod 45 0 0\n"
				"\t}\n"
				"\tejector\n"
				"\t{\n"
				"\t\tparticle\n"
				"\t\t{\n"
				"\t\t\tshader sync gfx/particles/mist_glow\n"
				"\t\t\tdisplacement 0 0 10 10\n"
				"\t\t\tvelocityType static\n"
				"\t\t\tvelocityDir 0 0 1\n"
				"\t\t\tvelocityMagnitude 48\n"
				"\t\t\tvelocityCone 40\n"
				"\t\t\tradius 0 14 34\n"
				"\t\t\talpha 0 0.55 0.0\n"
				"\t\t\tcolor 0.2 0.72 0.95 0.05 0.18 0.5\n"
				"\t\t\trotation 0 0 45\n"
				"\t\t\tlifeTime 1100\n"
				"\t\t}\n"
				"\t\tcount 18\n"
				"\t\tdelay 100\n"
				"\t\tperiod 85 0 0\n"
				"\t}\n"
				"}\n"),
		});
		return list;
	}();

	if (filter == FxSystem::Unknown) {
		return all;
	}
	QVector<FxTemplate> out;
	for (const FxTemplate& tpl : all) {
		if (tpl.system == filter) {
			out.push_back(tpl);
		}
	}
	return out;
}

const FxTemplate* findFxTemplate(const QString& id)
{
	const QVector<FxTemplate> all = fxTemplates();
	static const QVector<FxTemplate> storage = all;
	const QString key = id.trimmed().toLower();
	for (const FxTemplate& tpl : storage) {
		if (tpl.id.compare(key, Qt::CaseInsensitive) == 0) {
			return &tpl;
		}
	}
	return nullptr;
}

QString instantiateFxTemplate(const FxTemplate& tpl, const QString& effectName)
{
	const QString desired = effectName.trimmed();
	if (desired.isEmpty() || desired == tpl.defaultName) {
		return tpl.scriptText;
	}
	if (tpl.system == FxSystem::RavenEfx || tpl.system == FxSystem::CodEfx) {
		return tpl.scriptText;
	}
	QString out = tpl.scriptText;
	const qsizetype pos = out.indexOf(tpl.defaultName);
	if (pos >= 0) {
		out.replace(pos, tpl.defaultName.size(), desired);
	}
	return out;
}

} // namespace slopstudio
