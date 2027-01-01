#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kiesel::ai {

struct ModelInfo {
    std::string name;
    std::uint64_t sizeBytes = 0;
};

struct ChatMessage {
    std::string role;
    std::string content;
};

struct ChatOptions {
    std::string model;
    std::vector<ChatMessage> messages;
    double temperature = 0.2;
    bool think = false;
    std::shared_ptr<std::atomic<bool>> cancellation;
};

struct ChatResult {
    bool success = false;
    std::string content;
    std::string error;
};

struct ModelsResult {
    bool success = false;
    std::vector<ModelInfo> models;
    std::string error;
};

using StreamCallback = std::function<bool(const std::string&)>;

class OllamaClient {
public:
    explicit OllamaClient(
        std::string baseUrl = "http://localhost:11434",
        long timeoutMs = 120000
    );

    bool isAvailable(std::string* error = nullptr) const;

    ModelsResult listModels() const;

    ChatResult chat(const ChatOptions& options) const;

    ChatResult streamChat(
        const ChatOptions& options,
        const StreamCallback& onContent
    ) const;

    const std::string& baseUrl() const;

private:
    std::string baseUrl_;
    long timeoutMs_;
};

} // namespace kiesel::ai
