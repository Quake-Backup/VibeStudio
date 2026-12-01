#include "core/ai_transport.h"

#include "core/ai_connectors.h"
#include "core/ai_gguf_runtime.h"
#include "core/ai_harness.h"
#include "core/process_tree.h"
#include "core/ai_json_grammar.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QThread>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace slopstudio {

namespace {

enum class WireFormat {
	None,
	OpenAiChat,
	AnthropicMessages,
	GeminiGenerate,
};

WireFormat wireFormatFor(const QString& connectorId)
{
	const QString id = normalizedAiId(connectorId);
	if (id == QStringLiteral("openai") || id == QStringLiteral("local-offline") || id == QStringLiteral("custom-http")) {
		return WireFormat::OpenAiChat;
	}
	if (id == QStringLiteral("claude")) {
		return WireFormat::AnthropicMessages;
	}
	if (id == QStringLiteral("gemini")) {
		return WireFormat::GeminiGenerate;
	}
	return WireFormat::None;
}

QString trimmedBase(const QString& endpoint)
{
	QString base = endpoint.trimmed();
	while (base.endsWith(QLatin1Char('/'))) {
		base.chop(1);
	}
	return base;
}

// Models that take Anthropic's server-side refusal fallback: when the model
// declines, the API routes the request by the refusal's category instead of
// returning the refusal. Only on the first-party API.
bool anthropicModelTakesFallback(const QString& model)
{
	static const QStringList models = {
		QStringLiteral("claude-fable-5-1"),
		QStringLiteral("claude-opus-5-5"),
		QStringLiteral("claude-opus-5"),
		QStringLiteral("claude-sonnet-5-5"),
	};
	return models.contains(model.trimmed());
}

QString jsonErrorMessage(const QJsonObject& root)
{
	const QJsonValue error = root.value(QStringLiteral("error"));
	if (error.isObject()) {
		const QString message = error.toObject().value(QStringLiteral("message")).toString();
		if (!message.isEmpty()) {
			return message;
		}
		return error.toObject().value(QStringLiteral("type")).toString();
	}
	if (error.isString()) {
		return error.toString();
	}
	return root.value(QStringLiteral("message")).toString();
}

AiChatFailure failureForStatus(int status)
{
	if (status == 401 || status == 403) {
		return AiChatFailure::Credential;
	}
	// 529 is Anthropic's "overloaded"; 503 is how Gemini and many proxies say
	// the same. Both pass with time, like a rate limit.
	if (status == 429 || status == 529 || status == 503) {
		return AiChatFailure::RateLimited;
	}
	return AiChatFailure::Provider;
}

int intOr(const QJsonValue& value, int fallback)
{
	return value.isDouble() ? value.toInt() : fallback;
}

void parseOpenAiChat(const QJsonObject& root, AiChatResponse* response)
{
	const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
	if (choices.isEmpty()) {
		response->failure = AiChatFailure::BadResponse;
		response->errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The provider's answer had no choices in it.");
		return;
	}
	const QJsonObject choice = choices.first().toObject();
	const QJsonObject message = choice.value(QStringLiteral("message")).toObject();
	response->text = message.value(QStringLiteral("content")).toString();
	response->finishReason = choice.value(QStringLiteral("finish_reason")).toString();
	response->truncated = response->finishReason == QStringLiteral("length");
	const QJsonObject usage = root.value(QStringLiteral("usage")).toObject();
	response->inputTokens = intOr(usage.value(QStringLiteral("prompt_tokens")), -1);
	response->outputTokens = intOr(usage.value(QStringLiteral("completion_tokens")), -1);
	response->model = root.value(QStringLiteral("model")).toString();
	if (response->finishReason == QStringLiteral("content_filter")) {
		response->failure = AiChatFailure::Refused;
		const QString refusal = message.value(QStringLiteral("refusal")).toString();
		response->errorMessage = refusal.isEmpty() ? QCoreApplication::translate("SlopStudioAiTransport", "The provider's content filter stopped the answer.") : refusal;
		return;
	}
	if (const QString refusal = message.value(QStringLiteral("refusal")).toString(); !refusal.isEmpty() && response->text.isEmpty()) {
		response->failure = AiChatFailure::Refused;
		response->errorMessage = refusal;
	}
}

void parseAnthropicMessages(const QJsonObject& root, AiChatResponse* response)
{
	// The answer is the text blocks in order; thinking blocks and anything
	// newer are not part of it.
	QStringList parts;
	for (const QJsonValue& value : root.value(QStringLiteral("content")).toArray()) {
		const QJsonObject block = value.toObject();
		if (block.value(QStringLiteral("type")).toString() == QStringLiteral("text")) {
			parts << block.value(QStringLiteral("text")).toString();
		}
	}
	response->text = parts.join(QString());
	response->finishReason = root.value(QStringLiteral("stop_reason")).toString();
	response->truncated = response->finishReason == QStringLiteral("max_tokens");
	const QJsonObject usage = root.value(QStringLiteral("usage")).toObject();
	response->inputTokens = intOr(usage.value(QStringLiteral("input_tokens")), -1);
	response->outputTokens = intOr(usage.value(QStringLiteral("output_tokens")), -1);
	response->model = root.value(QStringLiteral("model")).toString();
	if (response->finishReason == QStringLiteral("refusal")) {
		response->failure = AiChatFailure::Refused;
		const QJsonObject details = root.value(QStringLiteral("stop_details")).toObject();
		QString explanation = details.value(QStringLiteral("explanation")).toString();
		const QString category = details.value(QStringLiteral("category")).toString();
		if (explanation.isEmpty()) {
			explanation = category.isEmpty() ? QCoreApplication::translate("SlopStudioAiTransport", "The model declined to answer.")
											 : QCoreApplication::translate("SlopStudioAiTransport", "The model declined to answer (%1).").arg(category);
		}
		response->errorMessage = explanation;
	}
}

void parseGeminiGenerate(const QJsonObject& root, AiChatResponse* response)
{
	const QJsonArray candidates = root.value(QStringLiteral("candidates")).toArray();
	response->model = root.value(QStringLiteral("modelVersion")).toString();
	const QJsonObject usage = root.value(QStringLiteral("usageMetadata")).toObject();
	response->inputTokens = intOr(usage.value(QStringLiteral("promptTokenCount")), -1);
	response->outputTokens = intOr(usage.value(QStringLiteral("candidatesTokenCount")), -1);
	if (candidates.isEmpty()) {
		const QString blocked = root.value(QStringLiteral("promptFeedback")).toObject().value(QStringLiteral("blockReason")).toString();
		response->failure = blocked.isEmpty() ? AiChatFailure::BadResponse : AiChatFailure::Refused;
		response->errorMessage = blocked.isEmpty() ? QCoreApplication::translate("SlopStudioAiTransport", "The provider's answer had no candidates in it.")
												   : QCoreApplication::translate("SlopStudioAiTransport", "The provider blocked the prompt (%1).").arg(blocked);
		return;
	}
	const QJsonObject candidate = candidates.first().toObject();
	QStringList parts;
	for (const QJsonValue& value : candidate.value(QStringLiteral("content")).toObject().value(QStringLiteral("parts")).toArray()) {
		const QJsonObject part = value.toObject();
		// Parts marked as thought are the model's working, not its answer.
		if (!part.value(QStringLiteral("thought")).toBool()) {
			parts << part.value(QStringLiteral("text")).toString();
		}
	}
	response->text = parts.join(QString());
	response->finishReason = candidate.value(QStringLiteral("finishReason")).toString();
	response->truncated = response->finishReason == QStringLiteral("MAX_TOKENS");
	static const QStringList refusals = {
		QStringLiteral("SAFETY"),
		QStringLiteral("RECITATION"),
		QStringLiteral("BLOCKLIST"),
		QStringLiteral("PROHIBITED_CONTENT"),
		QStringLiteral("SPII"),
	};
	if (refusals.contains(response->finishReason)) {
		response->failure = AiChatFailure::Refused;
		response->errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The provider stopped the answer (%1).").arg(response->finishReason);
	}
}

bool isAuthorizationHeader(const QByteArray& name)
{
	const QByteArray lowered = name.toLower();
	return lowered == "authorization" || lowered == "x-api-key" || lowered == "x-goog-api-key" || lowered == "api-key" || lowered == "xi-api-key";
}

// The schema keywords every structured-output provider accepts: the strict
// subset OpenAI and Claude enforce. Bounds are checked after the answer.
QJsonObject strictResponseSchema(const QJsonObject& schema)
{
	static const QStringList dropped = {
		QStringLiteral("$schema"),
		QStringLiteral("title"),
		QStringLiteral("default"),
		QStringLiteral("examples"),
		QStringLiteral("minimum"),
		QStringLiteral("maximum"),
		QStringLiteral("exclusiveMinimum"),
		QStringLiteral("exclusiveMaximum"),
		QStringLiteral("multipleOf"),
		QStringLiteral("minLength"),
		QStringLiteral("maxLength"),
		QStringLiteral("pattern"),
		QStringLiteral("minItems"),
		QStringLiteral("maxItems"),
		QStringLiteral("uniqueItems"),
	};
	QJsonObject out;
	for (auto it = schema.constBegin(); it != schema.constEnd(); ++it) {
		const QString key = it.key();
		if (dropped.contains(key)) {
			continue;
		}
		if (key == QStringLiteral("properties") && it.value().isObject()) {
			QJsonObject properties;
			const QJsonObject source = it.value().toObject();
			for (auto property = source.constBegin(); property != source.constEnd(); ++property) {
				properties.insert(property.key(), strictResponseSchema(property.value().toObject()));
			}
			out.insert(key, properties);
		} else if (key == QStringLiteral("items") && it.value().isObject()) {
			out.insert(key, strictResponseSchema(it.value().toObject()));
		} else if ((key == QStringLiteral("anyOf") || key == QStringLiteral("allOf")) && it.value().isArray()) {
			QJsonArray alternatives;
			for (const QJsonValue& alternative : it.value().toArray()) {
				alternatives.append(strictResponseSchema(alternative.toObject()));
			}
			out.insert(key, alternatives);
		} else {
			out.insert(key, it.value());
		}
	}
	return out;
}

// Gemini's responseSchema is an OpenAPI-style subset: upper-case type names,
// "nullable" instead of a null type, and no additionalProperties.
// https://ai.google.dev/api/generate-content#v1beta.GenerationConfig
QJsonObject geminiResponseSchema(const QJsonObject& schema)
{
	QJsonObject out;
	const QJsonValue type = schema.value(QStringLiteral("type"));
	QString typeName;
	bool nullable = false;
	if (type.isString()) {
		typeName = type.toString();
	} else if (type.isArray()) {
		for (const QJsonValue& entry : type.toArray()) {
			if (entry.toString() == QStringLiteral("null")) {
				nullable = true;
			} else if (typeName.isEmpty()) {
				typeName = entry.toString();
			}
		}
	}
	if (!typeName.isEmpty()) {
		out.insert(QStringLiteral("type"), typeName.toUpper());
	}
	if (nullable || schema.value(QStringLiteral("nullable")).toBool()) {
		out.insert(QStringLiteral("nullable"), true);
	}
	static const QStringList kept = {
		QStringLiteral("format"),
		QStringLiteral("description"),
		QStringLiteral("enum"),
		QStringLiteral("required"),
		QStringLiteral("minItems"),
		QStringLiteral("maxItems"),
		QStringLiteral("minimum"),
		QStringLiteral("maximum"),
	};
	for (const QString& key : kept) {
		if (schema.contains(key)) {
			out.insert(key, schema.value(key));
		}
	}
	if (schema.contains(QStringLiteral("const")) && !schema.contains(QStringLiteral("enum"))) {
		out.insert(QStringLiteral("enum"), QJsonArray {schema.value(QStringLiteral("const"))});
	}
	if (schema.value(QStringLiteral("properties")).isObject()) {
		QJsonObject properties;
		const QJsonObject source = schema.value(QStringLiteral("properties")).toObject();
		for (auto property = source.constBegin(); property != source.constEnd(); ++property) {
			properties.insert(property.key(), geminiResponseSchema(property.value().toObject()));
		}
		out.insert(QStringLiteral("properties"), properties);
	}
	if (schema.value(QStringLiteral("items")).isObject()) {
		out.insert(QStringLiteral("items"), geminiResponseSchema(schema.value(QStringLiteral("items")).toObject()));
	}
	if (schema.value(QStringLiteral("anyOf")).isArray()) {
		QJsonArray alternatives;
		for (const QJsonValue& alternative : schema.value(QStringLiteral("anyOf")).toArray()) {
			alternatives.append(geminiResponseSchema(alternative.toObject()));
		}
		out.insert(QStringLiteral("anyOf"), alternatives);
	}
	return out;
}

// OpenAI names a schema with letters, digits, underscores and dashes.
QString responseSchemaName(const QString& name)
{
	QString cleaned;
	for (const QChar character : name.trimmed()) {
		cleaned += character.isLetterOrNumber() && character.unicode() < 128 ? character : QLatin1Char('_');
	}
	cleaned = cleaned.left(64);
	return cleaned.isEmpty() ? QStringLiteral("answer") : cleaned;
}

// A long run of base64 is image or audio data: a reviewer needs its size,
// not its characters.
bool looksLikeBase64Payload(const QString& text)
{
	if (text.size() < 2048) {
		return false;
	}
	static const QRegularExpression base64(QStringLiteral("^[A-Za-z0-9+/=\\r\\n]+$"));
	return base64.match(text.left(4096)).hasMatch();
}

QJsonValue elidedPayloads(const QJsonValue& value)
{
	if (value.isString() && looksLikeBase64Payload(value.toString())) {
		// The count is worked out first: template brackets inside a translate()
		// call send lupdate's parser into a minutes-long backtrack.
		const qsizetype bytes = value.toString().size() * 3 / 4;
		const int count = static_cast<int>(std::min<qsizetype>(bytes, std::numeric_limits<int>::max()));
		return QCoreApplication::translate("SlopStudioAiTransport", "<%n bytes of base64 data>", nullptr, count);
	}
	if (value.isArray()) {
		QJsonArray array;
		for (const QJsonValue& entry : value.toArray()) {
			array.append(elidedPayloads(entry));
		}
		return array;
	}
	if (value.isObject()) {
		QJsonObject object;
		const QJsonObject source = value.toObject();
		for (auto it = source.constBegin(); it != source.constEnd(); ++it) {
			object.insert(it.key(), elidedPayloads(it.value()));
		}
		return object;
	}
	return value;
}

// A setting's value on one line: nested objects and arrays as compact JSON.
QString settingText(const QJsonValue& value)
{
	if (value.isObject() || value.isArray()) {
		const QJsonValue elided = elidedPayloads(value);
		const QByteArray json = elided.isObject() ? QJsonDocument(elided.toObject()).toJson(QJsonDocument::Compact)
												 : QJsonDocument(elided.toArray()).toJson(QJsonDocument::Compact);
		QString text = QString::fromUtf8(json);
		if (text.size() > 240) {
			text = text.left(237) + QStringLiteral("...");
		}
		return text;
	}
	return value.toVariant().toString();
}

// The parts of a multipart/form-data body, one line each: a file part by its
// name, type and size, a text part by its value.
QStringList multipartSummary(const QByteArray& contentType, const QByteArray& body)
{
	QStringList lines;
	const qsizetype at = contentType.indexOf("boundary=");
	if (at < 0) {
		return lines;
	}
	QByteArray boundary = contentType.mid(at + 9).trimmed();
	if (boundary.startsWith('"') && boundary.endsWith('"') && boundary.size() >= 2) {
		boundary = boundary.mid(1, boundary.size() - 2);
	}
	const QByteArray delimiter = QByteArrayLiteral("--") + boundary;
	qsizetype position = body.indexOf(delimiter);
	while (position >= 0) {
		qsizetype partStart = position + delimiter.size();
		if (body.mid(partStart, 2) == "--") {
			break;
		}
		partStart = body.indexOf("\r\n", partStart);
		if (partStart < 0) {
			break;
		}
		partStart += 2;
		const qsizetype next = body.indexOf(delimiter, partStart);
		if (next < 0) {
			break;
		}
		const QByteArray part = body.mid(partStart, next - partStart);
		const qsizetype headerEnd = part.indexOf("\r\n\r\n");
		const QByteArray headers = headerEnd >= 0 ? part.left(headerEnd) : QByteArray();
		QByteArray content = headerEnd >= 0 ? part.mid(headerEnd + 4) : part;
		if (content.endsWith("\r\n")) {
			content.chop(2);
		}
		static const QRegularExpression nameField(QStringLiteral("name=\"([^\"]*)\""));
		static const QRegularExpression fileField(QStringLiteral("filename=\"([^\"]*)\""));
		static const QRegularExpression typeField(QStringLiteral("Content-Type:\\s*([^\\r\\n]+)"), QRegularExpression::CaseInsensitiveOption);
		const QString headerText = QString::fromUtf8(headers);
		const QString name = nameField.match(headerText).captured(1);
		const QRegularExpressionMatch file = fileField.match(headerText);
		if (file.hasMatch()) {
			// Counted outside translate(), whose arguments lupdate parses slowly.
			const int size = int(content.size());
			lines << QStringLiteral("%1: %2 (%3, %4)")
						 .arg(name, file.captured(1), typeField.match(headerText).captured(1).trimmed(),
							 QCoreApplication::translate("SlopStudioAiTransport", "%n byte(s)", nullptr, size));
		} else {
			lines << QStringLiteral("%1: %2").arg(name, QString::fromUtf8(content));
		}
		position = next;
	}
	return lines;
}

// The most a GGUF run writes: the review shows the limit the run keeps.
int ggufOutputLimit(const AiChatRequest& request)
{
	return std::clamp(request.maxOutputTokens, 16, 32768);
}

} // namespace

AiTextTransport aiTextTransport(const QString& connectorId)
{
	if (wireFormatFor(connectorId) != WireFormat::None) {
		return AiTextTransport::Http;
	}
	if (aiConnectorIsHarness(connectorId)) {
		return AiTextTransport::Harness;
	}
	if (normalizedAiId(connectorId) == QStringLiteral("local-gguf")) {
		return AiTextTransport::Gguf;
	}
	return AiTextTransport::None;
}

bool aiConnectorHasChatTransport(const QString& connectorId)
{
	return aiTextTransport(connectorId) != AiTextTransport::None;
}

QString aiDefaultEndpoint(const QString& connectorId)
{
	const QString id = normalizedAiId(connectorId);
	if (id == QStringLiteral("openai")) {
		return QStringLiteral("https://api.openai.com/v1");
	}
	if (id == QStringLiteral("claude")) {
		return QStringLiteral("https://api.anthropic.com");
	}
	if (id == QStringLiteral("gemini")) {
		return QStringLiteral("https://generativelanguage.googleapis.com");
	}
	if (id == QStringLiteral("local-offline")) {
		// Ollama's OpenAI-compatible endpoint; LM Studio and llama.cpp's server
		// listen elsewhere and are set in Settings.
		return QStringLiteral("http://localhost:11434/v1");
	}
	return {};
}

QString aiSuggestedModel(const QString& connectorId)
{
	const QString id = normalizedAiId(connectorId);
	if (id == QStringLiteral("claude") || id == QStringLiteral("claude-code")) {
		return QStringLiteral("claude-opus-5-5");
	}
	return {};
}

QString aiEffectiveEndpoint(const QString& connectorId, const QString& endpoint)
{
	const QString configured = endpoint.trimmed();
	return configured.isEmpty() ? aiDefaultEndpoint(connectorId) : configured;
}

bool aiEndpointIsLocal(const QString& endpoint)
{
	const QUrl url = QUrl::fromUserInput(endpoint.trimmed());
	const QString host = url.host().toLower();
	if (host.isEmpty()) {
		return false;
	}
	if (host == QStringLiteral("localhost") || host.endsWith(QStringLiteral(".localhost"))) {
		return true;
	}
	const QHostAddress address(host);
	return !address.isNull() && address.isLoopback();
}

bool buildAiHttpRequest(const AiChatRequest& request, const QString& apiKey, AiHttpRequest* out, QString* error)
{
	const auto fail = [error](const QString& message) {
		if (error) {
			*error = message;
		}
		return false;
	};
	if (!out) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "No request to fill."));
	}
	const AiTextTransport transport = aiTextTransport(request.connectorId);
	if (transport == AiTextTransport::Harness) {
		AiHarnessInvocation invocation;
		const QString program = aiHarnessKind(request.connectorId) == AiHarnessKind::CustomCommand ? request.endpoint
																								   : aiHarnessProgram(request.connectorId, request.endpoint);
		if (!buildAiHarnessInvocation(request, program, &invocation, error)) {
			return false;
		}
		*out = aiHarnessRequestRecord(invocation);
		return true;
	}
	if (transport == AiTextTransport::Gguf) {
		if (request.messages.isEmpty()) {
			return fail(QCoreApplication::translate("SlopStudioAiTransport", "There is nothing to ask."));
		}
		if (const QString problem = aiGgufModelProblem(request.model); !problem.isEmpty()) {
			return fail(problem);
		}
		// Recorded in the Chat Completions shape, so the review reads it the same way.
		QJsonArray messages;
		if (!request.system.isEmpty()) {
			messages.append(QJsonObject {{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), request.system}});
		}
		for (const AiChatMessage& message : request.messages) {
			messages.append(QJsonObject {{QStringLiteral("role"), message.role}, {QStringLiteral("content"), message.text}});
		}
		QString grammar = request.grammar;
		if (grammar.isEmpty() && !request.responseSchema.isEmpty()) {
			grammar = aiJsonSchemaGrammar(request.responseSchema);
		}
		QJsonObject body {
			{QStringLiteral("model"), QFileInfo(request.model).fileName()},
			{QStringLiteral("max_tokens"), ggufOutputLimit(request)},
			{QStringLiteral("messages"), messages},
		};
		if (!grammar.isEmpty()) {
			body.insert(QStringLiteral("grammar"), grammar);
		}
		AiHttpRequest record;
		record.modelFile = request.model;
		record.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
		*out = record;
		return true;
	}
	const WireFormat format = wireFormatFor(request.connectorId);
	if (format == WireFormat::None) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "The %1 connector does not answer text requests.").arg(request.connectorId));
	}
	const QString model = request.model.trimmed();
	if (model.isEmpty()) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "No model is set for this connector."));
	}
	const QString base = trimmedBase(aiEffectiveEndpoint(request.connectorId, request.endpoint));
	if (base.isEmpty()) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "No endpoint is set for this connector."));
	}
	const QUrl baseUrl(base);
	if (!baseUrl.isValid() || (baseUrl.scheme() != QStringLiteral("http") && baseUrl.scheme() != QStringLiteral("https"))) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "The endpoint must be an http:// or https:// address."));
	}
	// A key over plain http can be read by anything between here and there.
	if (!apiKey.isEmpty() && baseUrl.scheme() == QStringLiteral("http") && !aiEndpointIsLocal(base)) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport",
			"This connector sends an API key, so its endpoint must be an https:// address unless it is on this computer. %1 would receive the key unencrypted.")
				.arg(baseUrl.host()));
	}
	if (request.messages.isEmpty()) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "There is nothing to ask."));
	}
	const int maxTokens = std::clamp(request.maxOutputTokens, 16, 128000);

	AiHttpRequest http;
	http.headers.append({QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json")});
	QJsonObject body;
	const bool wantStream = request.stream && request.responseSchema.isEmpty();
	if (format == WireFormat::OpenAiChat) {
		http.url = QUrl(base.endsWith(QStringLiteral("/chat/completions")) ? base : base + QStringLiteral("/chat/completions"));
		if (!apiKey.isEmpty()) {
			http.headers.append({QByteArrayLiteral("Authorization"), QByteArrayLiteral("Bearer ") + apiKey.toUtf8()});
		}
		QJsonArray messages;
		if (!request.system.isEmpty()) {
			messages.append(QJsonObject {{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), request.system}});
		}
		for (const AiChatMessage& message : request.messages) {
			messages.append(QJsonObject {{QStringLiteral("role"), message.role}, {QStringLiteral("content"), message.text}});
		}
		body.insert(QStringLiteral("model"), model);
		body.insert(QStringLiteral("messages"), messages);
		// OpenAI's own endpoint takes max_completion_tokens (its reasoning
		// models refuse max_tokens); compatible runtimes know max_tokens.
		const bool openAiItself = normalizedAiId(request.connectorId) == QStringLiteral("openai") && baseUrl.host() == QStringLiteral("api.openai.com");
		body.insert(openAiItself ? QStringLiteral("max_completion_tokens") : QStringLiteral("max_tokens"), maxTokens);
		body.insert(QStringLiteral("stream"), wantStream);
		if (wantStream && openAiItself) {
			body.insert(QStringLiteral("stream_options"), QJsonObject {{QStringLiteral("include_usage"), true}});
		}
		if (!request.responseSchema.isEmpty()) {
			// https://platform.openai.com/docs/guides/structured-outputs; Ollama,
			// LM Studio, llama.cpp's server and vLLM take the same field.
			body.insert(QStringLiteral("response_format"), QJsonObject {
				{QStringLiteral("type"), QStringLiteral("json_schema")},
				{QStringLiteral("json_schema"), QJsonObject {
					{QStringLiteral("name"), responseSchemaName(request.responseSchemaName)},
					{QStringLiteral("strict"), true},
					{QStringLiteral("schema"), aiProviderResponseSchema(request.connectorId, request.responseSchema)},
				}},
			});
		}
	} else if (format == WireFormat::AnthropicMessages) {
		http.url = QUrl(base.endsWith(QStringLiteral("/v1/messages")) ? base : base + QStringLiteral("/v1/messages"));
		if (!apiKey.isEmpty()) {
			http.headers.append({QByteArrayLiteral("x-api-key"), apiKey.toUtf8()});
		}
		http.headers.append({QByteArrayLiteral("anthropic-version"), QByteArrayLiteral("2023-06-01")});
		QJsonArray messages;
		for (const AiChatMessage& message : request.messages) {
			messages.append(QJsonObject {{QStringLiteral("role"), message.role}, {QStringLiteral("content"), message.text}});
		}
		body.insert(QStringLiteral("model"), model);
		body.insert(QStringLiteral("max_tokens"), maxTokens);
		if (!request.system.isEmpty()) {
			body.insert(QStringLiteral("system"), request.system);
		}
		body.insert(QStringLiteral("messages"), messages);
		if (wantStream) {
			body.insert(QStringLiteral("stream"), true);
		}
		if (anthropicModelTakesFallback(model) && baseUrl.host() == QStringLiteral("api.anthropic.com")) {
			http.headers.append({QByteArrayLiteral("anthropic-beta"), QByteArrayLiteral("server-side-fallback-2026-07-01")});
			body.insert(QStringLiteral("fallbacks"), QStringLiteral("default"));
		}
		if (!request.responseSchema.isEmpty()) {
			// Structured outputs: https://platform.claude.com/docs/en/build-with-claude/structured-outputs
			body.insert(QStringLiteral("output_config"), QJsonObject {
				{QStringLiteral("format"), QJsonObject {
					{QStringLiteral("type"), QStringLiteral("json_schema")},
					{QStringLiteral("schema"), aiProviderResponseSchema(request.connectorId, request.responseSchema)},
				}},
			});
		}
	} else {
		// Gemini's own listings name models "models/<id>"; either form works here.
		const QString geminiModel = model.startsWith(QStringLiteral("models/")) ? model.mid(7) : model;
		const QString action = wantStream ? QStringLiteral(":streamGenerateContent?alt=sse") : QStringLiteral(":generateContent");
		http.url = QUrl(QStringLiteral("%1/v1beta/models/%2%3").arg(base, QString::fromUtf8(QUrl::toPercentEncoding(geminiModel)), action));
		if (!apiKey.isEmpty()) {
			http.headers.append({QByteArrayLiteral("x-goog-api-key"), apiKey.toUtf8()});
		}
		QJsonArray contents;
		for (const AiChatMessage& message : request.messages) {
			const QString role = message.role == QStringLiteral("assistant") ? QStringLiteral("model") : QStringLiteral("user");
			contents.append(QJsonObject {
				{QStringLiteral("role"), role},
				{QStringLiteral("parts"), QJsonArray {QJsonObject {{QStringLiteral("text"), message.text}}}},
			});
		}
		if (!request.system.isEmpty()) {
			body.insert(QStringLiteral("systemInstruction"), QJsonObject {{QStringLiteral("parts"), QJsonArray {QJsonObject {{QStringLiteral("text"), request.system}}}}});
		}
		body.insert(QStringLiteral("contents"), contents);
		QJsonObject generationConfig {{QStringLiteral("maxOutputTokens"), maxTokens}};
		if (!request.responseSchema.isEmpty()) {
			generationConfig.insert(QStringLiteral("responseMimeType"), QStringLiteral("application/json"));
			generationConfig.insert(QStringLiteral("responseSchema"), aiProviderResponseSchema(request.connectorId, request.responseSchema));
		}
		body.insert(QStringLiteral("generationConfig"), generationConfig);
	}
	if (!http.url.isValid()) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "The endpoint does not make a valid address."));
	}
	http.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
	*out = http;
	return true;
}

AiChatResponse parseAiChatResponse(const QString& connectorId, int httpStatus, const QByteArray& body)
{
	AiChatResponse response;
	response.httpStatus = httpStatus;
	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
	const QJsonObject root = document.isObject() ? document.object() : QJsonObject();
	if (httpStatus < 200 || httpStatus >= 300) {
		response.failure = failureForStatus(httpStatus);
		QString message = root.isEmpty() ? QString::fromUtf8(body.left(400)).trimmed() : jsonErrorMessage(root);
		if (message.isEmpty()) {
			message = QCoreApplication::translate("SlopStudioAiTransport", "The provider answered HTTP %1.").arg(httpStatus);
		}
		response.errorMessage = redactAiText(message);
		return response;
	}
	if (root.isEmpty()) {
		response.failure = AiChatFailure::BadResponse;
		response.errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The provider's answer was not JSON: %1").arg(parseError.errorString());
		return response;
	}
	switch (wireFormatFor(connectorId)) {
	case WireFormat::OpenAiChat:
		parseOpenAiChat(root, &response);
		break;
	case WireFormat::AnthropicMessages:
		parseAnthropicMessages(root, &response);
		break;
	case WireFormat::GeminiGenerate:
		parseGeminiGenerate(root, &response);
		break;
	case WireFormat::None:
		response.failure = AiChatFailure::NotConfigured;
		response.errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The %1 connector does not answer text requests.").arg(connectorId);
		return response;
	}
	if (response.failure == AiChatFailure::None && response.text.trimmed().isEmpty()) {
		response.failure = AiChatFailure::BadResponse;
		response.errorMessage = response.truncated ? QCoreApplication::translate("SlopStudioAiTransport", "The answer hit the output limit before any text came.")
												   : QCoreApplication::translate("SlopStudioAiTransport", "The provider's answer had no text in it.");
	}
	response.ok = response.failure == AiChatFailure::None;
	return response;
}

bool parseAiStreamSseData(const QString& connectorId, const QString& eventName, const QByteArray& data, AiChatResponse* accumulated, QString* textDelta)
{
	if (textDelta) {
		textDelta->clear();
	}
	const QByteArray trimmed = data.trimmed();
	if (trimmed.isEmpty()) {
		return false;
	}
	if (trimmed == "[DONE]") {
		return true;
	}
	const QJsonDocument doc = QJsonDocument::fromJson(trimmed);
	if (!doc.isObject()) {
		return false;
	}
	const QJsonObject root = doc.object();
	const WireFormat format = wireFormatFor(connectorId);
	if (format == WireFormat::OpenAiChat) {
		if (accumulated && accumulated->model.isEmpty()) {
			accumulated->model = root.value(QStringLiteral("model")).toString();
		}
		const QJsonObject usage = root.value(QStringLiteral("usage")).toObject();
		if (accumulated && !usage.isEmpty()) {
			accumulated->inputTokens = intOr(usage.value(QStringLiteral("prompt_tokens")), accumulated->inputTokens);
			accumulated->outputTokens = intOr(usage.value(QStringLiteral("completion_tokens")), accumulated->outputTokens);
			const QJsonObject details = usage.value(QStringLiteral("prompt_tokens_details")).toObject();
			if (details.contains(QStringLiteral("cached_tokens"))) {
				accumulated->cachedInputTokens = intOr(details.value(QStringLiteral("cached_tokens")), accumulated->cachedInputTokens);
			}
		}
		const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
		if (!choices.isEmpty()) {
			const QJsonObject choice = choices.first().toObject();
			const QJsonObject delta = choice.value(QStringLiteral("delta")).toObject();
			const QString piece = delta.value(QStringLiteral("content")).toString();
			if (!piece.isEmpty()) {
				if (accumulated) {
					accumulated->text += piece;
				}
				if (textDelta) {
					*textDelta = piece;
				}
			}
			const QString refusal = delta.value(QStringLiteral("refusal")).toString();
			if (!refusal.isEmpty() && accumulated) {
				accumulated->errorMessage += refusal;
			}
			const QString reason = choice.value(QStringLiteral("finish_reason")).toString();
			if (!reason.isEmpty() && accumulated) {
				accumulated->finishReason = reason;
				accumulated->truncated = reason == QStringLiteral("length");
				if (reason == QStringLiteral("content_filter")) {
					accumulated->failure = AiChatFailure::Refused;
					if (accumulated->errorMessage.isEmpty()) {
						accumulated->errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The provider's content filter stopped the answer.");
					}
				}
			}
		}
		return true;
	}
	if (format == WireFormat::AnthropicMessages) {
		const QString type = root.value(QStringLiteral("type")).toString(eventName);
		if (type == QStringLiteral("message_start")) {
			const QJsonObject message = root.value(QStringLiteral("message")).toObject();
			if (accumulated) {
				if (accumulated->model.isEmpty()) {
					accumulated->model = message.value(QStringLiteral("model")).toString();
				}
				const QJsonObject usage = message.value(QStringLiteral("usage")).toObject();
				if (!usage.isEmpty()) {
					accumulated->inputTokens = intOr(usage.value(QStringLiteral("input_tokens")), accumulated->inputTokens);
					if (usage.contains(QStringLiteral("cache_read_input_tokens"))) {
						accumulated->cachedInputTokens = intOr(usage.value(QStringLiteral("cache_read_input_tokens")), accumulated->cachedInputTokens);
					}
				}
			}
			return true;
		}
		if (type == QStringLiteral("content_block_delta")) {
			const QJsonObject delta = root.value(QStringLiteral("delta")).toObject();
			if (delta.value(QStringLiteral("type")).toString() == QStringLiteral("text_delta")) {
				const QString piece = delta.value(QStringLiteral("text")).toString();
				if (!piece.isEmpty()) {
					if (accumulated) {
						accumulated->text += piece;
					}
					if (textDelta) {
						*textDelta = piece;
					}
				}
			}
			return true;
		}
		if (type == QStringLiteral("message_delta")) {
			if (accumulated) {
				const QJsonObject delta = root.value(QStringLiteral("delta")).toObject();
				const QString reason = delta.value(QStringLiteral("stop_reason")).toString();
				if (!reason.isEmpty()) {
					accumulated->finishReason = reason;
					accumulated->truncated = reason == QStringLiteral("max_tokens");
					if (reason == QStringLiteral("refusal")) {
						accumulated->failure = AiChatFailure::Refused;
						accumulated->errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The model declined to answer.");
					}
				}
				const QJsonObject usage = root.value(QStringLiteral("usage")).toObject();
				if (!usage.isEmpty()) {
					accumulated->outputTokens = intOr(usage.value(QStringLiteral("output_tokens")), accumulated->outputTokens);
				}
			}
			return true;
		}
		if (type == QStringLiteral("error")) {
			if (accumulated) {
				accumulated->failure = AiChatFailure::Provider;
				accumulated->errorMessage = jsonErrorMessage(root);
			}
			return true;
		}
		return type == QStringLiteral("ping") || type == QStringLiteral("content_block_start") || type == QStringLiteral("content_block_stop") || type == QStringLiteral("message_stop");
	}
	if (format == WireFormat::GeminiGenerate) {
		if (accumulated && accumulated->model.isEmpty()) {
			accumulated->model = root.value(QStringLiteral("modelVersion")).toString();
		}
		const QJsonObject usage = root.value(QStringLiteral("usageMetadata")).toObject();
		if (accumulated && !usage.isEmpty()) {
			accumulated->inputTokens = intOr(usage.value(QStringLiteral("promptTokenCount")), accumulated->inputTokens);
			accumulated->outputTokens = intOr(usage.value(QStringLiteral("candidatesTokenCount")), accumulated->outputTokens);
			if (usage.contains(QStringLiteral("cachedContentTokenCount"))) {
				accumulated->cachedInputTokens = intOr(usage.value(QStringLiteral("cachedContentTokenCount")), accumulated->cachedInputTokens);
			}
		}
		const QJsonArray candidates = root.value(QStringLiteral("candidates")).toArray();
		if (!candidates.isEmpty()) {
			const QJsonObject candidate = candidates.first().toObject();
			QString piece;
			for (const QJsonValue& value : candidate.value(QStringLiteral("content")).toObject().value(QStringLiteral("parts")).toArray()) {
				const QJsonObject part = value.toObject();
				if (!part.value(QStringLiteral("thought")).toBool()) {
					piece += part.value(QStringLiteral("text")).toString();
				}
			}
			if (!piece.isEmpty()) {
				if (accumulated) {
					accumulated->text += piece;
				}
				if (textDelta) {
					*textDelta = piece;
				}
			}
			const QString reason = candidate.value(QStringLiteral("finishReason")).toString();
			if (!reason.isEmpty() && accumulated) {
				accumulated->finishReason = reason;
				accumulated->truncated = reason == QStringLiteral("MAX_TOKENS");
				static const QStringList refusals = {
					QStringLiteral("SAFETY"),
					QStringLiteral("RECITATION"),
					QStringLiteral("BLOCKLIST"),
					QStringLiteral("PROHIBITED_CONTENT"),
					QStringLiteral("SPII"),
				};
				if (refusals.contains(reason)) {
					accumulated->failure = AiChatFailure::Refused;
					accumulated->errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The provider stopped the answer (%1).").arg(reason);
				}
			}
		}
		return true;
	}
	return false;
}

bool buildAiModelListRequest(const QString& connectorId, const QString& endpoint, const QString& apiKey, AiHttpRequest* out, QString* error)
{
	const auto fail = [error](const QString& message) {
		if (error) {
			*error = message;
		}
		return false;
	};
	if (!out) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "No request to fill."));
	}
	const WireFormat format = wireFormatFor(connectorId);
	if (format == WireFormat::None) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "The %1 connector does not list models over HTTP.").arg(connectorId));
	}
	QString base = trimmedBase(aiEffectiveEndpoint(connectorId, endpoint));
	if (base.isEmpty()) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "No endpoint is set for this connector."));
	}
	if (base.endsWith(QStringLiteral("/chat/completions"))) {
		base.chop(QStringLiteral("/chat/completions").size());
	} else if (base.endsWith(QStringLiteral("/v1/messages"))) {
		base.chop(QStringLiteral("/v1/messages").size());
	}
	const QUrl baseUrl(base);
	if (!baseUrl.isValid() || (baseUrl.scheme() != QStringLiteral("http") && baseUrl.scheme() != QStringLiteral("https"))) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "The endpoint must be an http:// or https:// address."));
	}
	if (!apiKey.isEmpty() && baseUrl.scheme() == QStringLiteral("http") && !aiEndpointIsLocal(base)) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport",
			"This connector sends an API key, so its endpoint must be an https:// address unless it is on this computer. %1 would receive the key unencrypted.")
				.arg(baseUrl.host()));
	}
	AiHttpRequest http;
	if (format == WireFormat::OpenAiChat) {
		http.url = QUrl(base.endsWith(QStringLiteral("/models")) ? base : base + QStringLiteral("/models"));
		if (!apiKey.isEmpty()) {
			http.headers.append({QByteArrayLiteral("Authorization"), QByteArrayLiteral("Bearer ") + apiKey.toUtf8()});
		}
	} else if (format == WireFormat::AnthropicMessages) {
		http.url = QUrl(base.endsWith(QStringLiteral("/v1/models")) ? base : base + QStringLiteral("/v1/models"));
		if (!apiKey.isEmpty()) {
			http.headers.append({QByteArrayLiteral("x-api-key"), apiKey.toUtf8()});
		}
		http.headers.append({QByteArrayLiteral("anthropic-version"), QByteArrayLiteral("2023-06-01")});
	} else {
		http.url = QUrl(base + QStringLiteral("/v1beta/models"));
		if (!apiKey.isEmpty()) {
			http.headers.append({QByteArrayLiteral("x-goog-api-key"), apiKey.toUtf8()});
		}
	}
	if (!http.url.isValid()) {
		return fail(QCoreApplication::translate("SlopStudioAiTransport", "The endpoint does not make a valid address."));
	}
	*out = http;
	return true;
}

AiModelListResponse parseAiModelListResponse(const QString& connectorId, int httpStatus, const QByteArray& body)
{
	AiModelListResponse response;
	response.httpStatus = httpStatus;
	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
	const QJsonObject root = document.isObject() ? document.object() : QJsonObject();
	if (httpStatus < 200 || httpStatus >= 300) {
		response.failure = failureForStatus(httpStatus);
		QString message = root.isEmpty() ? QString::fromUtf8(body.left(400)).trimmed() : jsonErrorMessage(root);
		if (message.isEmpty()) {
			message = QCoreApplication::translate("SlopStudioAiTransport", "The provider answered HTTP %1.").arg(httpStatus);
		}
		response.errorMessage = redactAiText(message);
		return response;
	}
	if (root.isEmpty()) {
		response.failure = AiChatFailure::BadResponse;
		response.errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "The model list was not JSON: %1").arg(parseError.errorString());
		return response;
	}
	QStringList models;
	const WireFormat format = wireFormatFor(connectorId);
	if (format == WireFormat::GeminiGenerate) {
		for (const QJsonValue& entry : root.value(QStringLiteral("models")).toArray()) {
			const QJsonObject item = entry.toObject();
			const QJsonArray methods = item.value(QStringLiteral("supportedGenerationMethods")).toArray();
			if (!methods.isEmpty() && !methods.contains(QStringLiteral("generateContent"))) {
				continue;
			}
			QString name = item.value(QStringLiteral("name")).toString().trimmed();
			if (name.startsWith(QStringLiteral("models/"))) {
				name = name.mid(7);
			}
			if (!name.isEmpty()) {
				models << name;
			}
		}
	} else {
		// OpenAI & Anthropic: {"data": [{"id": "..."}]}; Ollama /api/tags: {"models": [{"name": "..."}]}.
		for (const QJsonValue& entry : root.value(QStringLiteral("data")).toArray()) {
			const QString id = entry.toObject().value(QStringLiteral("id")).toString().trimmed();
			if (!id.isEmpty()) {
				models << id;
			}
		}
		if (models.isEmpty()) {
			for (const QJsonValue& entry : root.value(QStringLiteral("models")).toArray()) {
				const QJsonObject item = entry.toObject();
				const QString name = item.value(QStringLiteral("name")).toString(item.value(QStringLiteral("id")).toString()).trimmed();
				if (!name.isEmpty()) {
					models << name;
				}
			}
		}
	}
	models.removeDuplicates();
	models.sort(Qt::CaseInsensitive);
	response.models = models;
	response.ok = true;
	return response;
}

QJsonObject aiProviderResponseSchema(const QString& connectorId, const QJsonObject& schema)
{
	return wireFormatFor(connectorId) == WireFormat::GeminiGenerate ? geminiResponseSchema(schema) : strictResponseSchema(schema);
}

bool extractAiJsonObject(const QString& text, QJsonObject* out, QString* error)
{
	QString firstProblem;
	const auto tryParse = [&firstProblem, out](const QString& candidate) {
		QJsonParseError parseError;
		const QJsonDocument document = QJsonDocument::fromJson(candidate.trimmed().toUtf8(), &parseError);
		if (document.isObject()) {
			if (out) {
				*out = document.object();
			}
			return true;
		}
		if (firstProblem.isEmpty()) {
			firstProblem = document.isNull() ? parseError.errorString() : QCoreApplication::translate("SlopStudioAiTransport", "the JSON is not an object");
		}
		return false;
	};
	if (tryParse(text)) {
		return true;
	}
	// A fenced block, as models often answer even when told not to.
	static const QRegularExpression fence(QStringLiteral("```[^\\n`]*\\n(.*?)```"), QRegularExpression::DotMatchesEverythingOption);
	for (auto matches = fence.globalMatch(text); matches.hasNext();) {
		if (tryParse(matches.next().captured(1))) {
			return true;
		}
	}
	// The first balanced object, skipping braces inside strings. A bounded
	// number of starts keeps a long answer of prose cheap.
	int starts = 0;
	for (qsizetype start = text.indexOf(QLatin1Char('{')); start >= 0 && starts < 64; start = text.indexOf(QLatin1Char('{'), start + 1), ++starts) {
		int depth = 0;
		bool inString = false;
		bool escaped = false;
		for (qsizetype index = start; index < text.size(); ++index) {
			const QChar character = text.at(index);
			if (inString) {
				if (escaped) {
					escaped = false;
				} else if (character == QLatin1Char('\\')) {
					escaped = true;
				} else if (character == QLatin1Char('"')) {
					inString = false;
				}
				continue;
			}
			if (character == QLatin1Char('"')) {
				inString = true;
			} else if (character == QLatin1Char('{')) {
				++depth;
			} else if (character == QLatin1Char('}') && --depth == 0) {
				if (tryParse(text.mid(start, index - start + 1))) {
					return true;
				}
				break;
			}
		}
	}
	if (error) {
		*error = firstProblem.isEmpty() ? QCoreApplication::translate("SlopStudioAiTransport", "The answer held no JSON object.")
										: QCoreApplication::translate("SlopStudioAiTransport", "The answer held no JSON object (%1).").arg(firstProblem);
	}
	return false;
}

QStringList aiJsonSchemaProblems(const QJsonValue& value, const QJsonObject& schema, const QString& path)
{
	QStringList problems;
	if (schema.value(QStringLiteral("anyOf")).isArray()) {
		for (const QJsonValue& alternative : schema.value(QStringLiteral("anyOf")).toArray()) {
			if (aiJsonSchemaProblems(value, alternative.toObject(), path).isEmpty()) {
				return {};
			}
		}
		problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 matches none of the allowed shapes.").arg(path);
		return problems;
	}
	QStringList types;
	const QJsonValue type = schema.value(QStringLiteral("type"));
	if (type.isString()) {
		types << type.toString();
	} else {
		for (const QJsonValue& entry : type.toArray()) {
			types << entry.toString();
		}
	}
	if (!types.isEmpty()) {
		bool typed = false;
		for (const QString& name : types) {
			typed = typed || (name == QStringLiteral("object") && value.isObject()) || (name == QStringLiteral("array") && value.isArray())
				|| (name == QStringLiteral("string") && value.isString()) || (name == QStringLiteral("boolean") && value.isBool())
				|| (name == QStringLiteral("null") && value.isNull()) || (name == QStringLiteral("number") && value.isDouble())
				|| (name == QStringLiteral("integer") && value.isDouble() && std::floor(value.toDouble()) == value.toDouble());
		}
		if (!typed) {
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 should be %2.").arg(path, types.join(QStringLiteral(" or ")));
			return problems;
		}
	}
	// Values as JSON writes them, so a string reads as one.
	const auto literal = [](const QJsonValue& entry) {
		return entry.isString() ? QStringLiteral("\"%1\"").arg(entry.toString()) : settingText(entry);
	};
	if (schema.contains(QStringLiteral("const")) && value != schema.value(QStringLiteral("const"))) {
		problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 should be %2.").arg(path, literal(schema.value(QStringLiteral("const"))));
	}
	if (schema.value(QStringLiteral("enum")).isArray()) {
		const QJsonArray allowed = schema.value(QStringLiteral("enum")).toArray();
		if (!allowed.contains(value)) {
			QStringList names;
			for (const QJsonValue& entry : allowed) {
				names << literal(entry);
			}
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 is %2, not one of: %3.").arg(path, literal(value), names.join(QStringLiteral(", ")));
		}
	}
	if (value.isString()) {
		const qsizetype length = value.toString().size();
		if (schema.contains(QStringLiteral("minLength")) && length < schema.value(QStringLiteral("minLength")).toInt()) {
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 is shorter than %2 characters.").arg(path).arg(schema.value(QStringLiteral("minLength")).toInt());
		}
		if (schema.contains(QStringLiteral("maxLength")) && length > schema.value(QStringLiteral("maxLength")).toInt()) {
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 is longer than %2 characters.").arg(path).arg(schema.value(QStringLiteral("maxLength")).toInt());
		}
	}
	if (value.isDouble()) {
		if (schema.contains(QStringLiteral("minimum")) && value.toDouble() < schema.value(QStringLiteral("minimum")).toDouble()) {
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 is below %2.").arg(path, settingText(schema.value(QStringLiteral("minimum"))));
		}
		if (schema.contains(QStringLiteral("maximum")) && value.toDouble() > schema.value(QStringLiteral("maximum")).toDouble()) {
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 is above %2.").arg(path, settingText(schema.value(QStringLiteral("maximum"))));
		}
	}
	if (value.isArray()) {
		const QJsonArray array = value.toArray();
		if (schema.contains(QStringLiteral("minItems")) && array.size() < schema.value(QStringLiteral("minItems")).toInt()) {
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 has fewer than %2 entries.").arg(path).arg(schema.value(QStringLiteral("minItems")).toInt());
		}
		if (schema.contains(QStringLiteral("maxItems")) && array.size() > schema.value(QStringLiteral("maxItems")).toInt()) {
			problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 has more than %2 entries.").arg(path).arg(schema.value(QStringLiteral("maxItems")).toInt());
		}
		if (schema.value(QStringLiteral("items")).isObject()) {
			const QJsonObject items = schema.value(QStringLiteral("items")).toObject();
			for (qsizetype index = 0; index < array.size(); ++index) {
				problems << aiJsonSchemaProblems(array.at(index), items, QStringLiteral("%1[%2]").arg(path).arg(index));
			}
		}
	}
	if (value.isObject()) {
		const QJsonObject object = value.toObject();
		const QJsonObject properties = schema.value(QStringLiteral("properties")).toObject();
		for (const QJsonValue& required : schema.value(QStringLiteral("required")).toArray()) {
			if (!object.contains(required.toString())) {
				problems << QCoreApplication::translate("SlopStudioAiTransport", "%1.%2 is missing.").arg(path, required.toString());
			}
		}
		const bool closed = schema.value(QStringLiteral("additionalProperties")) == QJsonValue(false);
		for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
			const QString childPath = QStringLiteral("%1.%2").arg(path, it.key());
			if (properties.contains(it.key())) {
				problems << aiJsonSchemaProblems(it.value(), properties.value(it.key()).toObject(), childPath);
			} else if (closed) {
				problems << QCoreApplication::translate("SlopStudioAiTransport", "%1 is not expected.").arg(childPath);
			}
		}
	}
	return problems;
}

QString aiChatFailureId(AiChatFailure failure)
{
	switch (failure) {
	case AiChatFailure::None:
		return QStringLiteral("none");
	case AiChatFailure::NotConfigured:
		return QStringLiteral("not-configured");
	case AiChatFailure::Credential:
		return QStringLiteral("credential");
	case AiChatFailure::RateLimited:
		return QStringLiteral("rate-limited");
	case AiChatFailure::Refused:
		return QStringLiteral("refused");
	case AiChatFailure::Network:
		return QStringLiteral("network");
	case AiChatFailure::Timeout:
		return QStringLiteral("timeout");
	case AiChatFailure::Cancelled:
		return QStringLiteral("cancelled");
	case AiChatFailure::Provider:
		return QStringLiteral("provider");
	case AiChatFailure::BadResponse:
		return QStringLiteral("bad-response");
	}
	return QStringLiteral("provider");
}

QString aiChatFailureText(AiChatFailure failure)
{
	switch (failure) {
	case AiChatFailure::None:
		return QCoreApplication::translate("SlopStudioAiTransport", "Answered.");
	case AiChatFailure::NotConfigured:
		return QCoreApplication::translate("SlopStudioAiTransport", "The connector is not set up.");
	case AiChatFailure::Credential:
		return QCoreApplication::translate("SlopStudioAiTransport", "The provider did not accept the credential.");
	case AiChatFailure::RateLimited:
		return QCoreApplication::translate("SlopStudioAiTransport", "The provider is busy or rate-limited; try again shortly.");
	case AiChatFailure::Refused:
		return QCoreApplication::translate("SlopStudioAiTransport", "The model declined to answer.");
	case AiChatFailure::Network:
		return QCoreApplication::translate("SlopStudioAiTransport", "The endpoint could not be reached.");
	case AiChatFailure::Timeout:
		return QCoreApplication::translate("SlopStudioAiTransport", "The provider took too long to answer.");
	case AiChatFailure::Cancelled:
		return QCoreApplication::translate("SlopStudioAiTransport", "Cancelled.");
	case AiChatFailure::Provider:
		return QCoreApplication::translate("SlopStudioAiTransport", "The provider reported an error.");
	case AiChatFailure::BadResponse:
		return QCoreApplication::translate("SlopStudioAiTransport", "The provider's answer could not be read.");
	}
	return {};
}

QString redactAiText(const QString& text, const QStringList& secrets)
{
	QString redacted = text;
	for (const QString& secret : secrets) {
		// Short values would blank out ordinary words.
		if (secret.size() >= 8) {
			redacted.replace(secret, QStringLiteral("***"));
		}
	}
	// Shapes of provider keys that may sit in pasted logs or config files. The
	// last two are the connectors' own: ElevenLabs' "sk_" and Meshy's "msy_"
	// keys, each followed by a long run of letters and digits with no further
	// underscore, which a snake_case identifier does not have.
	static const QRegularExpression keyShapes(QStringLiteral(
		"\\b(sk-(?:ant-|proj-)?[A-Za-z0-9_\\-]{12,}|AIza[0-9A-Za-z_\\-]{20,}|xai-[A-Za-z0-9]{20,}|gsk_[A-Za-z0-9]{20,}"
		"|sk_[A-Za-z0-9]{20,}|msy_[A-Za-z0-9]{20,})"));
	redacted.replace(keyShapes, QStringLiteral("***"));
	return redacted;
}

QString redactAiContextPaths(const QString& text, const QString& projectRoot, const QString& homeDirectory)
{
	QString redacted = text;
	const auto replaceFolder = [&redacted](QString folder, const QString& token) {
		folder = folder.trimmed();
		while (folder.endsWith(QLatin1Char('/')) || folder.endsWith(QLatin1Char('\\'))) {
			folder.chop(1);
		}
		if (folder.size() < 3) {
			return;
		}
		const auto isSeparator = [](QChar ch) { return ch == QLatin1Char('/') || ch == QLatin1Char('\\'); };
		// A separator as text carries it: a slash, a backslash, or the doubled
		// backslash of JSON, C strings and many logs. Each of the folder's
		// separators may be written any of those ways, so mixed paths match too.
		const QString separator = QStringLiteral("(?:\\\\\\\\|[/\\\\])");
		// A network share (\\server\share) opens with two separators.
		qsizetype leading = 0;
		while (leading < folder.size() && isSeparator(folder.at(leading))) {
			++leading;
		}
		const bool share = leading >= 2;
		QString pattern = separator.repeated(std::min<qsizetype>(leading, 2));
		const QStringList parts = folder.mid(leading).split(QRegularExpression(QStringLiteral("[/\\\\]+")), Qt::SkipEmptyParts);
		if (parts.isEmpty()) {
			return;
		}
		for (qsizetype index = 0; index < parts.size(); ++index) {
			pattern += (index > 0 ? separator : QString()) + QRegularExpression::escape(parts.at(index));
		}
		// The folder itself, not a neighbour whose name only starts the same way
		// (C:/Users/dj inside C:/Users/djones, or dj-old, or dj.bak): what follows
		// must not carry the name on.
		pattern += QStringLiteral("(?![\\p{L}\\p{N}_\\-]|\\.[\\p{L}\\p{N}_\\-])");
		// Windows drive and share paths compare without case; the rest are left as they are.
		QRegularExpression::PatternOptions options = QRegularExpression::UseUnicodePropertiesOption;
		if (share || folder.contains(QLatin1Char(':'))) {
			options |= QRegularExpression::CaseInsensitiveOption;
		}
		redacted.replace(QRegularExpression(pattern, options), token);
	};
	// The project first: it usually sits inside the home folder.
	replaceFolder(projectRoot, QStringLiteral("<project>"));
	replaceFolder(homeDirectory, QStringLiteral("~"));
	return redacted;
}

QString describeAiHttpRequest(const AiHttpRequest& request, AiRequestView view)
{
	QStringList lines;
	if (!request.command.isEmpty()) {
		// A harness: the command, what is kept from it, then the files and input it is given.
		QStringList words;
		for (const QString& word : request.command) {
			const QString shown = word.isEmpty() ? QStringLiteral("\"\"")
				: word.contains(QLatin1Char(' ')) || word.contains(QLatin1Char('"')) ? QStringLiteral("'%1'").arg(word) : word;
			words << (view == AiRequestView::Readable && shown.size() > 160 ? shown.left(157) + QStringLiteral("...") : shown);
		}
		lines << QStringLiteral("RUN %1").arg(words.join(QLatin1Char(' ')).replace(QStringLiteral("{dir}"), QStringLiteral("<run folder>")));
		lines << QCoreApplication::translate("SlopStudioAiTransport", "Runs in a new, empty folder that is removed afterwards.");
		if (!request.removedEnvironment.isEmpty()) {
			lines << QCoreApplication::translate("SlopStudioAiTransport", "Not passed on: %1.").arg(request.removedEnvironment.join(QStringLiteral(", ")));
		}
		for (const auto& file : request.files) {
			lines << QString() << QStringLiteral("=== %1 ===").arg(file.first) << QString::fromUtf8(file.second);
		}
		lines << QString() << QStringLiteral("=== %1 ===").arg(QCoreApplication::translate("SlopStudioAiTransport", "standard input")) << QString::fromUtf8(request.body);
		return lines.join(QLatin1Char('\n'));
	}
	if (!request.modelFile.isEmpty()) {
		lines << QStringLiteral("RUN %1 %2").arg(aiGgufRuntimeVersion().isEmpty() ? QStringLiteral("llama.cpp") : aiGgufRuntimeVersion(), QDir::toNativeSeparators(request.modelFile));
		lines << QCoreApplication::translate("SlopStudioAiTransport", "Runs inside SlopStudio; nothing leaves this machine.");
	} else {
		lines << QStringLiteral("POST %1").arg(request.url.toString(QUrl::RemoveUserInfo));
	}
	QByteArray contentType;
	for (const auto& header : request.headers) {
		lines << QStringLiteral("%1: %2").arg(QString::fromUtf8(header.first),
			isAuthorizationHeader(header.first) ? QStringLiteral("***") : QString::fromUtf8(header.second));
		if (header.first.toLower() == "content-type") {
			contentType = header.second;
		}
	}
	lines << QString();
	// A form with files in it: the parts by name, the files by size.
	if (contentType.toLower().startsWith("multipart/form-data")) {
		lines << multipartSummary(contentType, request.body);
		return lines.join(QLatin1Char('\n'));
	}
	const QJsonDocument parsed = QJsonDocument::fromJson(request.body);
	// Image and audio payloads are shown by size in either view.
	const QJsonDocument document = parsed.isObject() ? QJsonDocument(elidedPayloads(parsed.object()).toObject()) : parsed;
	if (view == AiRequestView::Raw || !document.isObject()) {
		lines << (document.isNull() ? QString::fromUtf8(request.body) : QString::fromUtf8(document.toJson(QJsonDocument::Indented)).trimmed());
		return lines.join(QLatin1Char('\n'));
	}
	// The text of a message or a system instruction, in any provider's shape:
	// a string, content blocks with "text", or Gemini's parts.
	const auto textOf = [](const QJsonValue& value) {
		if (value.isString()) {
			return value.toString();
		}
		QStringList parts;
		const QJsonArray blocks = value.isArray() ? value.toArray() : value.toObject().value(QStringLiteral("parts")).toArray();
		for (const QJsonValue& block : blocks) {
			const QJsonObject part = block.toObject();
			// An attached image is named by its type and size; its data was
			// elided above.
			const QJsonObject inlineData = part.value(QStringLiteral("inlineData")).toObject();
			if (!inlineData.isEmpty()) {
				parts << QStringLiteral("[%1 %2]\n").arg(inlineData.value(QStringLiteral("mimeType")).toString(), inlineData.value(QStringLiteral("data")).toString());
			} else {
				parts << part.value(QStringLiteral("text")).toString();
			}
		}
		return parts.join(QString());
	};
	const QJsonObject body = document.object();
	QStringList settings;
	QStringList system;
	QStringList messages;
	for (auto it = body.constBegin(); it != body.constEnd(); ++it) {
		const QString key = it.key();
		const QJsonValue value = it.value();
		if (key == QStringLiteral("messages") || key == QStringLiteral("contents")) {
			for (const QJsonValue& entry : value.toArray()) {
				const QJsonObject message = entry.toObject();
				const QJsonValue content = message.contains(QStringLiteral("content")) ? message.value(QStringLiteral("content")) : message.value(QStringLiteral("parts"));
				messages << QStringLiteral("=== %1 ===\n%2").arg(message.value(QStringLiteral("role")).toString(), textOf(content));
			}
		} else if (key == QStringLiteral("system") || key == QStringLiteral("systemInstruction")) {
			system << QStringLiteral("=== system ===\n%1").arg(textOf(value));
		} else if (key == QStringLiteral("grammar") && view == AiRequestView::Readable) {
			settings << QCoreApplication::translate("SlopStudioAiTransport", "grammar: %n line(s) of GBNF", nullptr, int(value.toString().count(QLatin1Char('\n'))));
		} else if (value.isObject()) {
			const QJsonObject group = value.toObject();
			for (auto inner = group.constBegin(); inner != group.constEnd(); ++inner) {
				settings << QStringLiteral("%1.%2: %3").arg(key, inner.key(), settingText(inner.value()));
			}
		} else {
			settings << QStringLiteral("%1: %2").arg(key, settingText(value));
		}
	}
	lines << settings;
	lines << QString();
	lines << (system + messages).join(QStringLiteral("\n\n"));
	return lines.join(QLatin1Char('\n'));
}

AiTextConnection resolveAiTextConnection(const AiAutomationPreferences& preferences, const QString& connectorOverride)
{
	const AiAutomationPreferences normalized = normalizedAiAutomationPreferences(preferences);
	AiTextConnection connection;
	connection.connectorId = normalizedAiId(connectorOverride);
	if (connection.connectorId.isEmpty()) {
		// The reasoning connector, unless it would leave the machine while
		// cloud connectors are off and a local one is set: then the local one.
		const QString reasoning = normalized.preferredReasoningConnectorId;
		const QString local = normalized.preferredLocalConnectorId;
		const bool reasoningAllowed = !reasoning.isEmpty() && (normalized.cloudConnectorsEnabled || aiTextConnectorRunsLocally(reasoning, normalized));
		connection.connectorId = reasoningAllowed || local.isEmpty() ? reasoning : local;
	}
	AiConnectorDescriptor descriptor;
	const bool known = !connection.connectorId.isEmpty() && aiConnectorForId(connection.connectorId, &descriptor);
	connection.displayName = known ? descriptor.displayName : connection.connectorId;
	if (normalized.aiFreeMode) {
		connection.block = AiTextConnectionBlock::AiFreeMode;
		return connection;
	}
	if (normalized.projectAiFree) {
		connection.block = AiTextConnectionBlock::ProjectAiFree;
		return connection;
	}
	if (!known) {
		connection.block = AiTextConnectionBlock::NoConnector;
		return connection;
	}
	if (!aiConnectorHasChatTransport(connection.connectorId)) {
		connection.block = AiTextConnectionBlock::NoTextTransport;
		return connection;
	}
	const AiTextTransport transport = aiTextTransport(connection.connectorId);
	if (transport == AiTextTransport::Harness) {
		// The tool's own login answers; it reaches its provider, off this machine.
		connection.endpoint = normalized.connectorEndpoints.value(connection.connectorId);
		connection.program = aiHarnessProgram(connection.connectorId, connection.endpoint);
		connection.model = normalized.connectorModels.value(connection.connectorId, aiSuggestedModel(connection.connectorId));
		connection.local = false;
		if (connection.program.isEmpty()) {
			connection.block = AiTextConnectionBlock::NoProgram;
		} else if (!normalized.cloudConnectorsEnabled) {
			connection.block = AiTextConnectionBlock::CloudNotAllowed;
		}
		return connection;
	}
	if (transport == AiTextTransport::Gguf) {
		// The model is a .gguf file, run here.
		connection.model = normalized.connectorModels.value(connection.connectorId);
		connection.local = true;
		if (!aiGgufRuntimeAvailable()) {
			connection.block = AiTextConnectionBlock::NoRuntime;
		} else if (!aiGgufModelProblem(connection.model).isEmpty()) {
			connection.block = AiTextConnectionBlock::NoModel;
		}
		return connection;
	}
	connection.endpoint = aiEffectiveEndpoint(connection.connectorId, normalized.connectorEndpoints.value(connection.connectorId));
	connection.model = normalized.connectorModels.value(connection.connectorId, aiSuggestedModel(connection.connectorId));
	if (connection.endpoint.isEmpty()) {
		connection.block = AiTextConnectionBlock::NoEndpoint;
		return connection;
	}
	connection.local = aiEndpointIsLocal(connection.endpoint);
	if (!connection.local && !normalized.cloudConnectorsEnabled) {
		connection.block = AiTextConnectionBlock::CloudNotAllowed;
		return connection;
	}
	if (connection.model.isEmpty()) {
		connection.block = AiTextConnectionBlock::NoModel;
		return connection;
	}
	// A local runtime needs no key; a cloud provider does, and a custom
	// endpoint only when the user named a variable for one.
	connection.credentialVariable = aiCredentialEnvironmentVariableForConnector(connection.connectorId, normalized);
	if (connection.local && descriptor.cloudBased) {
		connection.credentialVariable.clear();
	}
	if (!descriptor.cloudBased) {
		connection.credentialVariable.clear();
	}
	if (!connection.credentialVariable.isEmpty()) {
		connection.credentialFound = !qEnvironmentVariable(connection.credentialVariable.toUtf8().constData()).trimmed().isEmpty();
		if (!connection.credentialFound) {
			connection.block = AiTextConnectionBlock::NoCredential;
		}
	}
	return connection;
}

QString aiTextConnectionBlockId(AiTextConnectionBlock block)
{
	switch (block) {
	case AiTextConnectionBlock::None:
		return QStringLiteral("ready");
	case AiTextConnectionBlock::AiFreeMode:
		return QStringLiteral("ai-free-mode");
	case AiTextConnectionBlock::ProjectAiFree:
		return QStringLiteral("project-ai-free");
	case AiTextConnectionBlock::NoConnector:
		return QStringLiteral("no-connector");
	case AiTextConnectionBlock::NoTextTransport:
		return QStringLiteral("no-text-transport");
	case AiTextConnectionBlock::NoEndpoint:
		return QStringLiteral("no-endpoint");
	case AiTextConnectionBlock::CloudNotAllowed:
		return QStringLiteral("cloud-not-allowed");
	case AiTextConnectionBlock::NoModel:
		return QStringLiteral("no-model");
	case AiTextConnectionBlock::NoCredential:
		return QStringLiteral("no-credential");
	case AiTextConnectionBlock::NoProgram:
		return QStringLiteral("no-program");
	case AiTextConnectionBlock::NoRuntime:
		return QStringLiteral("no-runtime");
	}
	return QStringLiteral("no-connector");
}

QString aiProjectAiFreeText()
{
	return QCoreApplication::translate("SlopStudioAiTransport",
		"This project turns AI off in its manifest. To allow AI here, run: slopstudio --cli project init <project folder> --project-ai-free off");
}

QString aiTextConnectionBlockText(const AiTextConnection& connection)
{
	switch (connection.block) {
	case AiTextConnectionBlock::None:
		if (aiTextTransport(connection.connectorId) == AiTextTransport::Gguf) {
			return QCoreApplication::translate("SlopStudioAiTransport", "Ready: %1, %2, run inside SlopStudio.").arg(connection.displayName, QFileInfo(connection.model).fileName());
		}
		if (aiTextTransport(connection.connectorId) == AiTextTransport::Harness) {
			return connection.model.isEmpty()
				? QCoreApplication::translate("SlopStudioAiTransport", "Ready: %1 with its own default model; requests go to %2.").arg(connection.displayName, aiTextConnectionDestinationText(connection))
				: QCoreApplication::translate("SlopStudioAiTransport", "Ready: %1, model %2; requests go to %3.").arg(connection.displayName, connection.model, aiTextConnectionDestinationText(connection));
		}
		return connection.local
			? QCoreApplication::translate("SlopStudioAiTransport", "Ready: %1, model %2, on this machine.").arg(connection.displayName, connection.model)
			: QCoreApplication::translate("SlopStudioAiTransport", "Ready: %1, model %2, at %3.").arg(connection.displayName, connection.model, QUrl(connection.endpoint).host());
	case AiTextConnectionBlock::AiFreeMode:
		return QCoreApplication::translate("SlopStudioAiTransport", "AI-free mode is on. Turn it off in Settings > AI and Automation to ask a model.");
	case AiTextConnectionBlock::ProjectAiFree:
		return aiProjectAiFreeText();
	case AiTextConnectionBlock::NoConnector:
		return QCoreApplication::translate("SlopStudioAiTransport", "No connector is chosen. Pick a Reasoning or Local connector in Settings > AI and Automation.");
	case AiTextConnectionBlock::NoTextTransport:
		return QCoreApplication::translate("SlopStudioAiTransport",
			"%1 does not answer text questions. Pick a connector listed under Text Model: a provider, Claude Code or Codex with your own login, a local runtime, or a GGUF model.")
			.arg(connection.displayName);
	case AiTextConnectionBlock::NoEndpoint:
		return QCoreApplication::translate("SlopStudioAiTransport", "%1 has no endpoint. Set one in Settings > AI and Automation.").arg(connection.displayName);
	case AiTextConnectionBlock::CloudNotAllowed:
		return QCoreApplication::translate("SlopStudioAiTransport", "%1 sends to %2, off this machine, and cloud connectors are not allowed. Allow them in Settings > AI and Automation, or use a local runtime.")
			.arg(connection.displayName, aiTextConnectionDestinationText(connection));
	case AiTextConnectionBlock::NoModel:
		if (aiTextTransport(connection.connectorId) == AiTextTransport::Gguf) {
			return aiGgufModelProblem(connection.model);
		}
		return QCoreApplication::translate("SlopStudioAiTransport", "No model is set for %1. Name one in Settings > AI and Automation.").arg(connection.displayName);
	case AiTextConnectionBlock::NoProgram:
		if (aiHarnessKind(connection.connectorId) == AiHarnessKind::CustomCommand) {
			return connection.endpoint.trimmed().isEmpty()
				? QCoreApplication::translate("SlopStudioAiTransport", "No command is set for %1. %2").arg(connection.displayName, aiHarnessSetupHint(connection.connectorId))
				: QCoreApplication::translate("SlopStudioAiTransport", "The program of %1's command line was not found: %2").arg(connection.displayName, connection.endpoint);
		}
		return QCoreApplication::translate("SlopStudioAiTransport", "%1 was not found (looked in: %2). %3")
			.arg(aiHarnessToolName(connection.connectorId), aiHarnessSearchLocations(connection.connectorId).join(QStringLiteral(", ")), aiHarnessSetupHint(connection.connectorId));
	case AiTextConnectionBlock::NoRuntime:
		return aiGgufRuntimeMissingText();
	case AiTextConnectionBlock::NoCredential:
		return QCoreApplication::translate("SlopStudioAiTransport", "%1 needs an API key in the %2 environment variable, which is not set.").arg(connection.displayName, connection.credentialVariable);
	}
	return {};
}

QString aiTextConnectionDestinationText(const AiTextConnection& connection)
{
	switch (aiTextTransport(connection.connectorId)) {
	case AiTextTransport::Gguf:
		return QCoreApplication::translate("SlopStudioAiTransport", "this machine");
	case AiTextTransport::Harness:
		// The provider the tool's own login reaches, or the custom command's program; never
		// translated, so a remembered consent survives a change of language.
		if (const QString provider = aiHarnessProvider(connection.connectorId); !provider.isEmpty()) {
			return provider;
		}
		return QFileInfo(connection.program).fileName();
	case AiTextTransport::Http:
	case AiTextTransport::None:
		break;
	}
	return connection.local ? QCoreApplication::translate("SlopStudioAiTransport", "this machine") : QUrl(connection.endpoint).host();
}

QString aiTextConnectionConsentKey(const AiTextConnection& connection)
{
	QString key = QStringLiteral("%1@%2").arg(connection.connectorId, aiTextConnectionDestinationText(connection));
	if (aiHarnessKind(connection.connectorId) == AiHarnessKind::CustomCommand) {
		// The destination is only the program's file name ("python.exe"), which
		// says nothing of the script it runs: a yes to one command line must
		// not cover another.
		const QByteArray digest = QCryptographicHash::hash(connection.endpoint.trimmed().toUtf8(), QCryptographicHash::Sha1).toHex();
		key += QLatin1Char('#') + QString::fromLatin1(digest.left(12));
	}
	return key;
}

QString aiTextConnectionLabel(const AiTextConnection& connection)
{
	if (connection.model.isEmpty()) {
		return connection.displayName;
	}
	if (aiTextTransport(connection.connectorId) == AiTextTransport::Gguf) {
		return QCoreApplication::translate("SlopStudioAiTransport", "%1 with %2").arg(connection.displayName, QFileInfo(connection.model).fileName());
	}
	return QStringLiteral("%1 (%2)").arg(connection.displayName, connection.model);
}

QString aiTextRequestPreviewNote(const AiTextConnection& connection, const QString& action)
{
	switch (aiTextTransport(connection.connectorId)) {
	case AiTextTransport::Harness:
		return QCoreApplication::translate("SlopStudioAiTransport", "Nothing has been run. This is the command %1 would run, with the files and input it would get; %2 signs in with its own login.")
			.arg(action, aiHarnessToolName(connection.connectorId));
	case AiTextTransport::Gguf:
		return QCoreApplication::translate("SlopStudioAiTransport", "Nothing has been run. This is what %1 would give the model on this machine.").arg(action);
	case AiTextTransport::Http:
	case AiTextTransport::None:
		break;
	}
	return QCoreApplication::translate("SlopStudioAiTransport", "Nothing has been sent. This is the request %1 would send, without your API key.").arg(action);
}

bool aiTextConnectorRunsLocally(const QString& connectorId, const AiAutomationPreferences& preferences)
{
	switch (aiTextTransport(connectorId)) {
	case AiTextTransport::Gguf:
		return true;
	case AiTextTransport::Http:
		return aiEndpointIsLocal(aiEffectiveEndpoint(connectorId, preferences.connectorEndpoints.value(normalizedAiId(connectorId))));
	case AiTextTransport::Harness:
	case AiTextTransport::None:
		break;
	}
	return false;
}

QString aiTextConnectorUnavailableReason(const QString& connectorId, const AiAutomationPreferences& preferences)
{
	if (preferences.aiFreeMode) {
		return QCoreApplication::translate("SlopStudioAiTransport", "AI-free mode is on.");
	}
	if (aiTextTransport(connectorId) == AiTextTransport::Gguf && !aiGgufRuntimeAvailable()) {
		return QCoreApplication::translate("SlopStudioAiTransport", "Not in this build: it needs -Dggml=enabled. Local/Offline Runtime can reach llama.cpp's own server instead.");
	}
	if (!preferences.cloudConnectorsEnabled && !aiTextConnectorRunsLocally(connectorId, preferences)) {
		return QCoreApplication::translate("SlopStudioAiTransport", "It leaves this machine; tick Allow cloud AI connectors first.");
	}
	return {};
}

QString aiTextConnectionApiKey(const AiTextConnection& connection)
{
	return connection.credentialVariable.isEmpty() ? QString() : qEnvironmentVariable(connection.credentialVariable.toUtf8().constData()).trimmed();
}

AiContextItem makeAiContextItem(const QString& id, const QString& label, const QString& text, int maxLines, int maxBytes)
{
	AiContextItem item;
	item.id = id;
	item.label = label;
	QStringList lines = text.split(QLatin1Char('\n'));
	while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) {
		lines.removeLast();
	}
	const int totalLines = static_cast<int>(lines.size());
	QStringList kept;
	int bytes = 0;
	for (const QString& line : lines) {
		const int lineBytes = static_cast<int>(line.toUtf8().size()) + 1;
		if (kept.size() >= maxLines || bytes + lineBytes > maxBytes) {
			break;
		}
		kept << line;
		bytes += lineBytes;
	}
	item.text = kept.join(QLatin1Char('\n'));
	if (kept.size() < totalLines) {
		item.omittedNote = QCoreApplication::translate("SlopStudioAiTransport", "The first %1 of %2 lines; the rest was not sent.").arg(kept.size()).arg(totalLines);
	}
	return item;
}

QString aiContextPromptText(const QVector<AiContextItem>& items)
{
	QStringList sections;
	for (const AiContextItem& item : items) {
		if (item.text.trimmed().isEmpty()) {
			continue;
		}
		QString section = QStringLiteral("## %1\n").arg(item.label);
		if (!item.omittedNote.isEmpty()) {
			section += QStringLiteral("(%1)\n").arg(item.omittedNote);
		}
		// A fence longer than any run of backticks inside keeps the text whole.
		QString fence = QStringLiteral("```");
		while (item.text.contains(fence)) {
			fence += QLatin1Char('`');
		}
		section += fence + QLatin1Char('\n') + item.text + QLatin1Char('\n') + fence;
		sections << section;
	}
	return sections.join(QStringLiteral("\n\n"));
}

QString studioAssistantSystemPrompt()
{
	// Kept in English: it instructs the model, and the user sees it in the
	// request preview as it is sent.
	return QStringLiteral(
		"You are the assistant inside SlopStudio, an integrated development environment for idTech1, idTech2, and idTech3 games "
		"(Doom, Quake, Quake II, Quake III Arena, and their source ports). The user makes maps, models, textures, sounds, "
		"packages, QuakeC and other game code, shaders, and compiles them with SlopStudio's SlopMap2 (Quake, Quake II) and SlopMap3 (Quake III) compilers and the ZDBSP and ZokumBSP node builders.\n"
		"Answer the user's question, using the project context they chose to include. Be concise and practical: name the files, "
		"entities, keys, compiler options, and exact steps involved. When you suggest code, map, or shader changes, give them as "
		"snippets the user can review and apply; you cannot change their files yourself, so never claim to have done so. "
		"If the context does not hold what you need to answer, say what is missing.");
}

// ---------------------------------------------------------------------------
// AiChatClient

struct AiChatClient::State {
	QNetworkAccessManager* network = nullptr;
	std::unique_ptr<QNetworkAccessManager> ownedNetwork;
	QPointer<QNetworkReply> reply;
	// A harness run: its process, the processes it starts, and the empty folder it runs in.
	QPointer<QProcess> process;
	std::unique_ptr<ProcessTree> processTree;
	std::unique_ptr<QTemporaryDir> runFolder;
	QString answerFile;
	QByteArray harnessStdout;
	QByteArray harnessLineBuffer;
	// A GGUF run: its worker, and the flag that stops it.
	QPointer<QThread> worker;
	std::shared_ptr<std::atomic_bool> stop;
	// Lives on the client's thread, so a worker's result is delivered there.
	std::unique_ptr<QObject> context = std::make_unique<QObject>();
	QElapsedTimer clock;
	QString connectorId;
	QStringList secrets;
	Callback done;
	StreamCallback onStream;
	// HTTP SSE streaming accumulation.
	bool streamingHttp = false;
	bool sawSse = false;
	QByteArray httpRawBody;
	QByteArray sseLineBuffer;
	QString sseEventName;
	AiChatResponse streamedResponse;
	int timeoutMsecs = 5 * 60 * 1000;
	bool cancelled = false;
	bool timedOut = false;

	// Hands the answer over, last, so the callback may start the next request.
	void finish(AiChatResponse response)
	{
		response.errorMessage = redactAiText(response.errorMessage, secrets);
		response.elapsedMsecs = clock.elapsed();
		Callback callback = std::move(done);
		done = nullptr;
		onStream = nullptr;
		secrets.clear();
		harnessStdout.clear();
		harnessLineBuffer.clear();
		httpRawBody.clear();
		sseLineBuffer.clear();
		sseEventName.clear();
		streamedResponse = {};
		streamingHttp = false;
		sawSse = false;
		if (callback) {
			callback(response);
		}
	}
};

AiChatClient::AiChatClient(QNetworkAccessManager* network)
	: m_state(std::make_unique<State>())
{
	if (network) {
		m_state->network = network;
	} else {
		m_state->ownedNetwork = std::make_unique<QNetworkAccessManager>();
		m_state->network = m_state->ownedNetwork.get();
	}
}

AiChatClient::~AiChatClient()
{
	if (QNetworkReply* reply = m_state->reply) {
		// The callback belongs to whoever is being destroyed with us.
		QObject::disconnect(reply, nullptr, nullptr, nullptr);
		reply->abort();
		reply->deleteLater();
	}
	if (QProcess* process = m_state->process) {
		QObject::disconnect(process, nullptr, nullptr, nullptr);
		m_state->processTree->kill();
		process->waitForFinished(3000);
		m_state->processTree.reset();
		delete process;
	}
	if (QThread* worker = m_state->worker) {
		QObject::disconnect(worker, nullptr, nullptr, nullptr);
		m_state->stop->store(true);
		worker->wait();
		delete worker;
	}
}

bool AiChatClient::send(const AiChatRequest& request, const QString& apiKey, Callback done, QString* error, StreamCallback onStream)
{
	if (busy()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAiTransport", "A request is already running.");
		}
		return false;
	}
	AiChatRequest effective = request;
	if (onStream && effective.responseSchema.isEmpty()) {
		effective.stream = true;
	}
	const AiTextTransport transport = aiTextTransport(effective.connectorId);
	if (transport == AiTextTransport::Harness) {
		return sendHarness(effective, std::move(done), std::move(onStream), error);
	}
	if (transport == AiTextTransport::Gguf) {
		return sendGguf(effective, std::move(done), std::move(onStream), error);
	}
	AiHttpRequest http;
	if (!buildAiHttpRequest(effective, apiKey, &http, error)) {
		return false;
	}
	QNetworkRequest networkRequest(http.url);
	for (const auto& header : http.headers) {
		networkRequest.setRawHeader(header.first, header.second);
	}
	// Never follow a redirect from https to http with the key attached.
	networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

	m_state->connectorId = effective.connectorId;
	m_state->secrets = apiKey.isEmpty() ? QStringList() : QStringList {apiKey};
	m_state->done = std::move(done);
	m_state->onStream = std::move(onStream);
	m_state->streamingHttp = effective.stream && effective.responseSchema.isEmpty() && static_cast<bool>(m_state->onStream);
	m_state->sawSse = false;
	m_state->httpRawBody.clear();
	m_state->sseLineBuffer.clear();
	m_state->sseEventName.clear();
	m_state->streamedResponse = {};
	m_state->cancelled = false;
	m_state->timedOut = false;
	m_state->clock.start();
	QNetworkReply* reply = m_state->network->post(networkRequest, http.body);
	m_state->reply = reply;

	auto* timer = new QTimer(reply);
	timer->setSingleShot(true);
	QObject::connect(timer, &QTimer::timeout, reply, [this, reply]() {
		m_state->timedOut = true;
		reply->abort();
	});
	timer->start(m_state->timeoutMsecs);

	const auto consumeSseBuffer = [this](bool flushTail) {
		if (!m_state->streamingHttp) {
			return;
		}
		while (true) {
			const qsizetype nl = m_state->sseLineBuffer.indexOf('\n');
			if (nl < 0 && !flushTail) {
				break;
			}
			QByteArray line = nl >= 0 ? m_state->sseLineBuffer.left(nl) : m_state->sseLineBuffer;
			if (nl >= 0) {
				m_state->sseLineBuffer.remove(0, nl + 1);
			} else {
				m_state->sseLineBuffer.clear();
			}
			if (line.endsWith('\r')) {
				line.chop(1);
			}
			if (line.isEmpty()) {
				m_state->sseEventName.clear();
				if (flushTail && m_state->sseLineBuffer.isEmpty()) {
					break;
				}
				continue;
			}
			if (line.startsWith("event:")) {
				m_state->sseEventName = QString::fromUtf8(line.mid(6).trimmed());
			} else if (line.startsWith("data:")) {
				QString delta;
				if (parseAiStreamSseData(m_state->connectorId, m_state->sseEventName, line.mid(5), &m_state->streamedResponse, &delta)) {
					m_state->sawSse = true;
					if (!delta.isEmpty() && m_state->onStream) {
						m_state->onStream({AiChatStreamEventKind::TextDelta, delta});
					}
				}
			}
			if (flushTail && m_state->sseLineBuffer.isEmpty()) {
				break;
			}
		}
	};

	QObject::connect(reply, &QNetworkReply::readyRead, reply, [this, reply, consumeSseBuffer]() {
		const QByteArray chunk = reply->readAll();
		if (chunk.isEmpty()) {
			return;
		}
		m_state->httpRawBody.append(chunk);
		if (!m_state->streamingHttp) {
			return;
		}
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QByteArray contentType = reply->header(QNetworkRequest::ContentTypeHeader).toByteArray().toLower();
		const bool looksSse = contentType.contains("text/event-stream") || m_state->sawSse
			|| m_state->httpRawBody.trimmed().startsWith("data:") || m_state->httpRawBody.trimmed().startsWith("event:");
		if (status >= 200 && status < 300 && looksSse) {
			m_state->sseLineBuffer.append(chunk);
			consumeSseBuffer(false);
		}
	});

	QObject::connect(reply, &QNetworkReply::finished, reply, [this, reply, consumeSseBuffer]() {
		const QByteArray tail = reply->readAll();
		if (!tail.isEmpty()) {
			m_state->httpRawBody.append(tail);
			if (m_state->streamingHttp && m_state->sawSse) {
				m_state->sseLineBuffer.append(tail);
			}
		}
		if (m_state->streamingHttp && m_state->sawSse) {
			consumeSseBuffer(true);
		}
		AiChatResponse response;
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (m_state->cancelled) {
			response.failure = AiChatFailure::Cancelled;
			response.errorMessage = aiChatFailureText(AiChatFailure::Cancelled);
		} else if (m_state->timedOut) {
			response.failure = AiChatFailure::Timeout;
			response.errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "No answer after %1 seconds.").arg(m_state->timeoutMsecs / 1000);
		} else if (status >= 200 && status < 300 && m_state->sawSse) {
			response = m_state->streamedResponse;
			response.httpStatus = status;
			if (response.failure == AiChatFailure::None && response.text.trimmed().isEmpty()) {
				response.failure = AiChatFailure::BadResponse;
				response.errorMessage = response.truncated ? QCoreApplication::translate("SlopStudioAiTransport", "The answer hit the output limit before any text came.")
														   : QCoreApplication::translate("SlopStudioAiTransport", "The provider's answer had no text in it.");
			}
			response.ok = response.failure == AiChatFailure::None;
		} else if (status > 0) {
			// An HTTP error, or a provider/proxy that answered regular JSON instead of SSE.
			response = parseAiChatResponse(m_state->connectorId, status, m_state->httpRawBody);
			if (response.ok && m_state->onStream && !response.text.isEmpty()) {
				m_state->onStream({AiChatStreamEventKind::TextDelta, response.text});
			}
		} else {
			response.failure = AiChatFailure::Network;
			response.errorMessage = reply->errorString();
		}
		m_state->reply = nullptr;
		reply->deleteLater();
		m_state->finish(response);
	});
	return true;
}

bool AiChatClient::sendHarness(const AiChatRequest& request, Callback done, StreamCallback onStream, QString* error)
{
	const QString program = aiHarnessKind(request.connectorId) == AiHarnessKind::CustomCommand ? request.endpoint : aiHarnessProgram(request.connectorId, request.endpoint);
	AiHarnessInvocation invocation;
	if (!buildAiHarnessInvocation(request, program, &invocation, error)) {
		return false;
	}
	auto folder = std::make_unique<QTemporaryDir>(QDir(QDir::tempPath()).filePath(QStringLiteral("slopstudio-harness-XXXXXX")));
	if (!folder->isValid()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAiTransport", "Could not make a folder for %1 to run in.").arg(request.connectorId);
		}
		return false;
	}
	const QString root = QDir::toNativeSeparators(folder->path());
	for (const auto& file : invocation.files) {
		QFile out(QDir(folder->path()).filePath(file.first));
		if (!out.open(QIODevice::WriteOnly) || out.write(file.second) != file.second.size()) {
			if (error) {
				*error = QCoreApplication::translate("SlopStudioAiTransport", "Could not write %1 for %2.").arg(file.first, request.connectorId);
			}
			return false;
		}
	}
	QStringList arguments;
	for (QString argument : invocation.arguments) {
		arguments << argument.replace(QStringLiteral("{dir}/"), root + QDir::separator()).replace(QStringLiteral("{dir}"), root);
	}
	QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	for (const QString& name : invocation.removedEnvironment) {
		environment.remove(name);
	}
	for (const auto& variable : invocation.setEnvironment) {
		environment.insert(variable.first, variable.second);
	}

	auto* process = new QProcess;
	process->setProgram(invocation.program);
	process->setArguments(arguments);
	process->setWorkingDirectory(folder->path());
	process->setProcessEnvironment(environment);
	m_state->connectorId = request.connectorId;
	m_state->secrets.clear();
	m_state->done = std::move(done);
	m_state->onStream = std::move(onStream);
	m_state->harnessStdout.clear();
	m_state->harnessLineBuffer.clear();
	m_state->cancelled = false;
	m_state->timedOut = false;
	m_state->answerFile = invocation.answerFile.isEmpty() ? QString() : QDir(folder->path()).filePath(invocation.answerFile);
	m_state->runFolder = std::move(folder);
	m_state->process = process;
	m_state->processTree = std::make_unique<ProcessTree>(process);
	m_state->clock.start();

	const bool rawCustomStream = aiHarnessKind(request.connectorId) == AiHarnessKind::CustomCommand && m_state->answerFile.isEmpty();
	QObject::connect(process, &QProcess::readyReadStandardOutput, process, [this, process, rawCustomStream]() {
		const QByteArray chunk = process->readAllStandardOutput();
		if (chunk.isEmpty()) {
			return;
		}
		m_state->harnessStdout.append(chunk);
		if (!m_state->onStream) {
			return;
		}
		if (rawCustomStream) {
			m_state->onStream({AiChatStreamEventKind::TextDelta, QString::fromUtf8(chunk)});
			return;
		}
		m_state->harnessLineBuffer.append(chunk);
		while (true) {
			const qsizetype nl = m_state->harnessLineBuffer.indexOf('\n');
			if (nl < 0) {
				break;
			}
			const QByteArray line = m_state->harnessLineBuffer.left(nl);
			m_state->harnessLineBuffer.remove(0, nl + 1);
			AiChatStreamEvent event;
			if (parseAiHarnessStreamLine(m_state->connectorId, line, &event) && m_state->onStream) {
				m_state->onStream(event);
			}
		}
	});

	auto* timer = new QTimer(process);
	timer->setSingleShot(true);
	QObject::connect(timer, &QTimer::timeout, process, [this]() {
		m_state->timedOut = true;
		m_state->processTree->kill();
	});
	const auto conclude = [this, process, timer](int exitCode, bool crashed, const QString& startError) {
		timer->stop();
		const QByteArray remaining = process->readAllStandardOutput();
		if (!remaining.isEmpty()) {
			m_state->harnessStdout.append(remaining);
		}
		AiChatResponse response;
		if (m_state->cancelled) {
			response.failure = AiChatFailure::Cancelled;
			response.errorMessage = aiChatFailureText(AiChatFailure::Cancelled);
		} else if (m_state->timedOut) {
			response.failure = AiChatFailure::Timeout;
			response.errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "No answer after %1 seconds.").arg(m_state->timeoutMsecs / 1000);
		} else if (!startError.isEmpty()) {
			response.failure = AiChatFailure::NotConfigured;
			response.errorMessage = startError;
		} else {
			QByteArray answer;
			if (!m_state->answerFile.isEmpty()) {
				QFile file(m_state->answerFile);
				if (file.open(QIODevice::ReadOnly)) {
					answer = file.readAll();
				}
			}
			response = parseAiHarnessOutput(m_state->connectorId, crashed ? -1 : exitCode, m_state->harnessStdout, process->readAllStandardError(), answer);
		}
		m_state->process = nullptr;
		// Ends anything the tool left running, so its folder can go too.
		m_state->processTree.reset();
		m_state->runFolder.reset();
		process->deleteLater();
		m_state->finish(response);
	};
	QObject::connect(process, &QProcess::finished, process, [conclude](int exitCode, QProcess::ExitStatus status) {
		conclude(exitCode, status == QProcess::CrashExit, QString());
	});
	QObject::connect(process, &QProcess::errorOccurred, process, [conclude, process](QProcess::ProcessError failure) {
		if (failure == QProcess::FailedToStart) {
			// Later, so a failure inside start() still answers after send() returns.
			const QString message = QCoreApplication::translate("SlopStudioAiTransport", "Could not start %1: %2").arg(QDir::toNativeSeparators(process->program()), process->errorString());
			QMetaObject::invokeMethod(process, [conclude, message]() { conclude(-1, false, message); }, Qt::QueuedConnection);
		}
	});
	process->start();
	m_state->processTree->adopt();
	if (process->state() != QProcess::NotRunning) {
		process->write(invocation.input);
		process->closeWriteChannel();
	}
	timer->start(m_state->timeoutMsecs);
	return true;
}

bool AiChatClient::sendGguf(const AiChatRequest& request, Callback done, StreamCallback onStream, QString* error)
{
	if (!aiGgufRuntimeAvailable()) {
		if (error) {
			*error = aiGgufRuntimeMissingText();
		}
		return false;
	}
	if (const QString problem = aiGgufModelProblem(request.model); !problem.isEmpty()) {
		if (error) {
			*error = problem;
		}
		return false;
	}
	AiGgufRequest run;
	run.modelPath = request.model;
	run.system = request.system;
	run.messages = request.messages;
	run.grammar = !request.grammar.isEmpty() ? request.grammar : request.responseSchema.isEmpty() ? QString() : aiJsonSchemaGrammar(request.responseSchema);
	run.maxOutputTokens = ggufOutputLimit(request);
	auto stop = std::make_shared<std::atomic_bool>(false);
	auto result = std::make_shared<AiGgufResult>();
	m_state->connectorId = request.connectorId;
	m_state->secrets.clear();
	m_state->done = std::move(done);
	m_state->onStream = std::move(onStream);
	m_state->cancelled = false;
	m_state->timedOut = false;
	m_state->stop = stop;
	QObject* ctx = m_state->context.get();
	std::function<void(const QString&)> tokenRelay;
	if (m_state->onStream && run.grammar.isEmpty()) {
		tokenRelay = [this, ctx](const QString& piece) {
			QMetaObject::invokeMethod(ctx, [this, piece]() {
				if (m_state->onStream && !m_state->cancelled && !m_state->timedOut) {
					m_state->onStream({AiChatStreamEventKind::TextDelta, piece});
				}
			}, Qt::QueuedConnection);
		};
	}
	QThread* worker = QThread::create([run, stop, result, tokenRelay]() { *result = runAiGguf(run, stop.get(), tokenRelay); });
	m_state->worker = worker;
	m_state->clock.start();
	auto* timer = new QTimer(m_state->context.get());
	timer->setSingleShot(true);
	QObject::connect(timer, &QTimer::timeout, m_state->context.get(), [this, stop]() {
		m_state->timedOut = true;
		stop->store(true);
	});
	QObject::connect(worker, &QThread::finished, m_state->context.get(), [this, worker, timer, result]() {
		timer->deleteLater();
		AiChatResponse response;
		if (m_state->cancelled || (result->cancelled && !m_state->timedOut)) {
			response.failure = AiChatFailure::Cancelled;
			response.errorMessage = aiChatFailureText(AiChatFailure::Cancelled);
		} else if (m_state->timedOut) {
			response.failure = AiChatFailure::Timeout;
			response.errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "No answer after %1 seconds.").arg(m_state->timeoutMsecs / 1000);
		} else if (!result->ok) {
			response.failure = AiChatFailure::Provider;
			response.errorMessage = result->error;
		} else {
			response.ok = true;
			response.text = result->text;
			response.truncated = result->truncated;
			response.finishReason = result->truncated ? QStringLiteral("length") : QStringLiteral("stop");
		}
		response.inputTokens = result->promptTokens;
		response.outputTokens = result->outputTokens;
		response.model = result->modelName;
		response.modelSha256 = result->modelSha256;
		response.contextTokens = result->contextTokens;
		response.threads = result->threads;
		response.sampling = result->sampling;
		m_state->worker = nullptr;
		m_state->stop.reset();
		worker->deleteLater();
		m_state->finish(response);
	});
	worker->start();
	timer->start(m_state->timeoutMsecs);
	return true;
}

void AiChatClient::cancel()
{
	// One request runs at a time. The answer always comes from the event loop: an aborted reply
	// finishes inside abort(), so the abort waits for it, and a callback that starts the next
	// request cannot have it cancelled here too.
	if (QNetworkReply* reply = m_state->reply) {
		m_state->cancelled = true;
		QMetaObject::invokeMethod(reply, &QNetworkReply::abort, Qt::QueuedConnection);
	} else if (m_state->process) {
		m_state->cancelled = true;
		m_state->processTree->kill();
	} else if (m_state->worker && m_state->stop) {
		m_state->cancelled = true;
		m_state->stop->store(true);
	}
}

bool AiChatClient::busy() const
{
	return !m_state->reply.isNull() || !m_state->process.isNull() || !m_state->worker.isNull();
}

void AiChatClient::setTimeoutMsecs(int msecs)
{
	m_state->timeoutMsecs = std::max(1000, msecs);
}

int AiChatClient::timeoutMsecs() const
{
	return m_state->timeoutMsecs;
}

// ---------------------------------------------------------------------------
// AiModelListClient

struct AiModelListClient::State {
	QNetworkAccessManager* network = nullptr;
	std::unique_ptr<QNetworkAccessManager> ownedNetwork;
	QPointer<QNetworkReply> reply;
	QString connectorId;
	QString fallbackUrl;
	QStringList secrets;
	Callback done;
	bool cancelled = false;
	bool timedOut = false;

	void finish(AiModelListResponse response)
	{
		response.errorMessage = redactAiText(response.errorMessage, secrets);
		Callback cb = std::move(done);
		done = nullptr;
		secrets.clear();
		fallbackUrl.clear();
		if (cb) {
			cb(response);
		}
	}
};

AiModelListClient::AiModelListClient(QNetworkAccessManager* network)
	: m_state(std::make_unique<State>())
{
	if (network) {
		m_state->network = network;
	} else {
		m_state->ownedNetwork = std::make_unique<QNetworkAccessManager>();
		m_state->network = m_state->ownedNetwork.get();
	}
}

AiModelListClient::~AiModelListClient()
{
	if (QNetworkReply* reply = m_state->reply) {
		QObject::disconnect(reply, nullptr, nullptr, nullptr);
		reply->abort();
		reply->deleteLater();
	}
}

bool AiModelListClient::fetch(const QString& connectorId, const QString& endpoint, const QString& apiKey, Callback done, QString* error)
{
	if (busy()) {
		if (error) {
			*error = QCoreApplication::translate("SlopStudioAiTransport", "A model list request is already running.");
		}
		return false;
	}
	const QString id = normalizedAiId(connectorId);
	if (id == QStringLiteral("claude-code")) {
		AiModelListResponse presets;
		presets.ok = true;
		presets.models = {QStringLiteral("claude-opus-5-5"), QStringLiteral("opus"), QStringLiteral("sonnet"), QStringLiteral("haiku")};
		if (done) {
			done(presets);
		}
		return true;
	}
	if (id == QStringLiteral("local-gguf")) {
		AiModelListResponse local;
		local.ok = true;
		const QFileInfo info(endpoint.trimmed());
		const QDir dir = info.isDir() ? QDir(info.absoluteFilePath()) : info.absoluteDir();
		if (dir.exists()) {
			for (const QFileInfo& file : dir.entryInfoList({QStringLiteral("*.gguf")}, QDir::Files, QDir::Name)) {
				local.models << QDir::toNativeSeparators(file.absoluteFilePath());
			}
		}
		if (done) {
			done(local);
		}
		return true;
	}
	AiHttpRequest http;
	if (!buildAiModelListRequest(id, endpoint, apiKey, &http, error)) {
		return false;
	}
	m_state->connectorId = id;
	m_state->secrets = apiKey.isEmpty() ? QStringList() : QStringList {apiKey};
	m_state->done = std::move(done);
	m_state->cancelled = false;
	m_state->timedOut = false;
	// For local OpenAI-compatible servers like Ollama, fall back to /api/tags if /v1/models is empty or 404.
	m_state->fallbackUrl.clear();
	if (id == QStringLiteral("local-offline") && http.url.path().endsWith(QStringLiteral("/v1/models"))) {
		QUrl tags = http.url;
		tags.setPath(QStringLiteral("/api/tags"));
		m_state->fallbackUrl = tags.toString();
	}

	auto startGet = std::make_shared<std::function<void(const QUrl&, const QList<QPair<QByteArray, QByteArray>>&)>>();
	*startGet = [this, startGet](const QUrl& url, const QList<QPair<QByteArray, QByteArray>>& headers) {
		QNetworkRequest networkRequest(url);
		for (const auto& header : headers) {
			networkRequest.setRawHeader(header.first, header.second);
		}
		networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
		QNetworkReply* reply = m_state->network->get(networkRequest);
		m_state->reply = reply;
		auto* timer = new QTimer(reply);
		timer->setSingleShot(true);
		QObject::connect(timer, &QTimer::timeout, reply, [this, reply]() {
			m_state->timedOut = true;
			reply->abort();
		});
		timer->start(15000);
		QObject::connect(reply, &QNetworkReply::finished, reply, [this, reply, startGet]() {
			const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
			const QByteArray body = reply->readAll();
			m_state->reply = nullptr;
			reply->deleteLater();
			if (m_state->cancelled) {
				AiModelListResponse response;
				response.failure = AiChatFailure::Cancelled;
				response.errorMessage = aiChatFailureText(AiChatFailure::Cancelled);
				m_state->finish(response);
				return;
			}
			if (m_state->timedOut) {
				AiModelListResponse response;
				response.failure = AiChatFailure::Timeout;
				response.errorMessage = QCoreApplication::translate("SlopStudioAiTransport", "Timed out fetching models.");
				m_state->finish(response);
				return;
			}
			AiModelListResponse response;
			if (status > 0) {
				response = parseAiModelListResponse(m_state->connectorId, status, body);
			} else {
				response.failure = AiChatFailure::Network;
				response.errorMessage = reply->errorString();
			}
			if ((!response.ok || response.models.isEmpty()) && !m_state->fallbackUrl.isEmpty()) {
				const QUrl fallback(m_state->fallbackUrl);
				m_state->fallbackUrl.clear();
				(*startGet)(fallback, {});
				return;
			}
			m_state->finish(response);
		});
	};
	(*startGet)(http.url, http.headers);
	return true;
}

void AiModelListClient::cancel()
{
	if (QNetworkReply* reply = m_state->reply) {
		m_state->cancelled = true;
		QMetaObject::invokeMethod(reply, &QNetworkReply::abort, Qt::QueuedConnection);
	}
}

bool AiModelListClient::busy() const
{
	return !m_state->reply.isNull();
}

} // namespace slopstudio
