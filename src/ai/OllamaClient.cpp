#include "ai/OllamaClient.hpp"

#include <curl/curl.h>
#include <json-c/json.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <mutex>
#include <sstream>
#include <utility>

namespace kiesel::ai {
namespace {

std::once_flag curlInitFlag;
CURLcode curlInitResult = CURLE_FAILED_INIT;

void initializeCurl() {
    std::call_once(curlInitFlag, [] {
        curlInitResult = curl_global_init(CURL_GLOBAL_DEFAULT);
    });
}

struct HttpResponse {
    std::string body;
    std::string error;
    long status = 0;
    bool cancelled = false;
};

struct StreamContext {
    std::string pending;
    StreamCallback callback;
    std::string error;
    bool cancelled = false;
    bool finished = false;
    std::shared_ptr<std::atomic<bool>> cancellation;
};

size_t writeBody(
    char* data,
    size_t size,
    size_t count,
    void* userdata
) {
    const size_t bytes = size * count;
    auto* response = static_cast<HttpResponse*>(userdata);
    response->body.append(data, bytes);
    return bytes;
}

bool parseStreamLine(
    const std::string& line,
    StreamContext& context
) {
    if (line.empty()) return true;

    json_tokener* tokener = json_tokener_new();
    if (!tokener) {
        context.error = "Could not allocate JSON parser.";
        return false;
    }

    const std::string jsonLine = line + "\n";
    json_object* root = json_tokener_parse_ex(
        tokener, jsonLine.c_str(), static_cast<int>(jsonLine.size())
    );

    const auto parseError = json_tokener_get_error(tokener);
    json_tokener_free(tokener);

    if (parseError != json_tokener_success || !root) {
        if (root) json_object_put(root);
        context.error = "Ollama returned malformed streaming JSON.";
        return false;
    }

    json_object* errorObject = nullptr;
    if (json_object_object_get_ex(root, "error", &errorObject)) {
        const char* message = json_object_get_string(errorObject);
        context.error = message ? message : "Ollama reported a streaming error.";
        json_object_put(root);
        return false;
    }

    json_object* message = nullptr;
    json_object* content = nullptr;

    if (json_object_object_get_ex(root, "message", &message) &&
        json_object_object_get_ex(message, "content", &content)) {
        const char* value = json_object_get_string(content);
        if (value && context.callback && !context.callback(value)) {
            context.cancelled = true;
            json_object_put(root);
            return false;
        }
    }

    json_object* done = nullptr;
    if (json_object_object_get_ex(root, "done", &done)) {
        context.finished = json_object_get_boolean(done) != 0;
    }

    json_object_put(root);
    return true;
}

int streamProgress(
    void* userdata,
    curl_off_t,
    curl_off_t,
    curl_off_t,
    curl_off_t
) {
    auto* context = static_cast<StreamContext*>(userdata);

    if (context->cancellation &&
        context->cancellation->load(std::memory_order_relaxed)) {
        context->cancelled = true;
        return 1;
    }

    return 0;
}

size_t writeStream(
    char* data,
    size_t size,
    size_t count,
    void* userdata
) {
    const size_t bytes = size * count;
    auto* context = static_cast<StreamContext*>(userdata);

    if (context->finished) return bytes;

    context->pending.append(data, bytes);

    std::size_t newline;
    while ((newline = context->pending.find('\n')) != std::string::npos) {
        std::string line = context->pending.substr(0, newline);
        context->pending.erase(0, newline + 1);

        if (!parseStreamLine(line, *context)) {
            return 0;
        }

        if (context->finished) {
            context->pending.clear();
            return bytes;
        }
    }

    return bytes;
}


json_object* makeChatPayload(const ChatOptions& options, bool stream) {
    json_object* root = json_object_new_object();
    json_object* messages = json_object_new_array();

    json_object_object_add(
        root, "model", json_object_new_string(options.model.c_str())
    );

    for (const auto& entry : options.messages) {
        json_object* message = json_object_new_object();

        json_object_object_add(
            message, "role", json_object_new_string(entry.role.c_str())
        );

        json_object_object_add(
            message, "content", json_object_new_string(entry.content.c_str())
        );

        json_object_array_add(messages, message);
    }

    json_object_object_add(root, "messages", messages);
    json_object_object_add(root, "stream", json_object_new_boolean(stream));

    json_object* modelOptions = json_object_new_object();
    json_object_object_add(
        modelOptions,
        "temperature",
        json_object_new_double(options.temperature)
    );
    json_object_object_add(root, "options", modelOptions);

    if (options.think) {
        json_object_object_add(
            root, "think", json_object_new_boolean(true)
        );
    }

    return root;
}

std::string jsonString(json_object* object) {
    if (!object) return {};
    const char* value = json_object_to_json_string_ext(
        object, JSON_C_TO_STRING_PLAIN
    );
    return value ? value : "";
}

HttpResponse performRequest(
    const std::string& url,
    const std::string* payload,
    long timeoutMs
) {
    HttpResponse response;
    initializeCurl();

    if (curlInitResult != CURLE_OK) {
        response.error = "Could not initialize libcurl.";
        return response;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        response.error = "Could not create HTTP request.";
        return response;
    }

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeoutMs);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    if (payload) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload->data());
        curl_easy_setopt(
            curl, CURLOPT_POSTFIELDSIZE,
            static_cast<long>(payload->size())
        );
    }

    const CURLcode result = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);

    if (result != CURLE_OK) {
        response.error = curl_easy_strerror(result);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return response;
}

bool parseRoot(
    const std::string& body,
    json_object** root,
    std::string& error
) {
    json_tokener* tokener = json_tokener_new();
    if (!tokener) {
        error = "Could not allocate JSON parser.";
        return false;
    }

    *root = json_tokener_parse_ex(
        tokener, body.c_str(), static_cast<int>(body.size())
    );

    const auto result = json_tokener_get_error(tokener);
    json_tokener_free(tokener);

    if (result != json_tokener_success || !*root) {
        error = "Ollama returned invalid JSON.";
        if (*root) {
            json_object_put(*root);
            *root = nullptr;
        }
        return false;
    }

    return true;
}

std::string serverError(const std::string& body) {
    json_object* root = nullptr;
    std::string error;

    if (!parseRoot(body, &root, error)) {
        return {};
    }

    json_object* value = nullptr;
    std::string result;

    if (json_object_object_get_ex(root, "error", &value)) {
        const char* text = json_object_get_string(value);
        if (text) result = text;
    }

    json_object_put(root);
    return result;
}

std::string httpError(const HttpResponse& response) {
    if (!response.error.empty()) return response.error;

    const std::string detail = serverError(response.body);
    if (!detail.empty()) return detail;

    return "HTTP request failed with status " +
           std::to_string(response.status) + ".";
}

} // namespace

OllamaClient::OllamaClient(std::string baseUrl, long timeoutMs)
    : baseUrl_(std::move(baseUrl)),
      timeoutMs_(std::max(1000L, timeoutMs)) {
    while (!baseUrl_.empty() && baseUrl_.back() == '/') {
        baseUrl_.pop_back();
    }
}

const std::string& OllamaClient::baseUrl() const {
    return baseUrl_;
}

bool OllamaClient::isAvailable(std::string* error) const {
    const auto response = performRequest(
        baseUrl_ + "/api/tags", nullptr, 5000
    );

    const bool success =
        response.error.empty() &&
        response.status >= 200 &&
        response.status < 300;

    if (!success && error) {
        *error = httpError(response);
    }

    return success;
}

ModelsResult OllamaClient::listModels() const {
    ModelsResult result;

    const auto response = performRequest(
        baseUrl_ + "/api/tags", nullptr, timeoutMs_
    );

    if (!response.error.empty() ||
        response.status < 200 || response.status >= 300) {
        result.error = httpError(response);
        return result;
    }

    json_object* root = nullptr;
    if (!parseRoot(response.body, &root, result.error)) {
        return result;
    }

    json_object* models = nullptr;

    if (!json_object_object_get_ex(root, "models", &models) ||
        !json_object_is_type(models, json_type_array)) {
        result.error = "Ollama model response has no models array.";
        json_object_put(root);
        return result;
    }

    const auto count = json_object_array_length(models);

    for (std::size_t i = 0; i < count; ++i) {
        json_object* item = json_object_array_get_idx(models, i);
        json_object* name = nullptr;
        json_object* size = nullptr;

        if (!json_object_object_get_ex(item, "name", &name)) {
            continue;
        }

        const char* modelName = json_object_get_string(name);
        if (!modelName || !*modelName) continue;

        ModelInfo info;
        info.name = modelName;

        if (json_object_object_get_ex(item, "size", &size)) {
            info.sizeBytes = json_object_get_uint64(size);
        }

        result.models.push_back(std::move(info));
    }

    json_object_put(root);
    result.success = true;
    return result;
}

ChatResult OllamaClient::chat(const ChatOptions& options) const {
    ChatResult result;

    if (options.model.empty() || options.messages.empty()) {
        result.error = "A model and at least one message are required.";
        return result;
    }

    json_object* payload = makeChatPayload(options, false);
    const std::string body = jsonString(payload);
    json_object_put(payload);

    const auto response = performRequest(
        baseUrl_ + "/api/chat", &body, timeoutMs_
    );

    if (!response.error.empty() ||
        response.status < 200 || response.status >= 300) {
        result.error = httpError(response);
        return result;
    }

    json_object* root = nullptr;
    if (!parseRoot(response.body, &root, result.error)) {
        return result;
    }

    json_object* error = nullptr;
    if (json_object_object_get_ex(root, "error", &error)) {
        const char* value = json_object_get_string(error);
        result.error = value ? value : "Ollama returned an error.";
        json_object_put(root);
        return result;
    }

    json_object* message = nullptr;
    json_object* content = nullptr;

    if (!json_object_object_get_ex(root, "message", &message) ||
        !json_object_object_get_ex(message, "content", &content)) {
        result.error = "Ollama response has no message content.";
        json_object_put(root);
        return result;
    }

    const char* value = json_object_get_string(content);
    if (value) result.content = value;

    json_object_put(root);
    result.success = true;
    return result;
}

ChatResult OllamaClient::streamChat(
    const ChatOptions& options,
    const StreamCallback& onContent
) const {
    ChatResult result;

    if (options.model.empty() || options.messages.empty()) {
        result.error = "A model and at least one message are required.";
        return result;
    }

    if (!onContent) {
        result.error = "A streaming callback is required.";
        return result;
    }

    json_object* payload = makeChatPayload(options, true);
    const std::string body = jsonString(payload);
    json_object_put(payload);

    initializeCurl();

    if (curlInitResult != CURLE_OK) {
        result.error = "Could not initialize libcurl.";
        return result;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        result.error = "Could not create HTTP request.";
        return result;
    }

    StreamContext context;
    context.callback = onContent;
    context.cancellation = options.cancellation;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, (baseUrl_ + "/api/chat").c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeStream);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &context);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeoutMs_);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, streamProgress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &context);
    const CURLcode transfer = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

    if (context.cancelled) {
        result.success = true;
    } else {
        if (!context.pending.empty() && context.error.empty()) {
            parseStreamLine(context.pending, context);
            context.pending.clear();
        }

        if (!context.error.empty()) {
            result.error = context.error;
        } else if (transfer != CURLE_OK) {
            result.error = curl_easy_strerror(transfer);
        } else if (status < 200 || status >= 300) {
            result.error = "HTTP request failed with status " +
                           std::to_string(status) + ".";
        } else {
            result.success = true;
        }
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return result;
}

} // namespace kiesel::ai
