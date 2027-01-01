#include "ai/OllamaClient.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
    using kiesel::ai::ChatMessage;
    using kiesel::ai::ChatOptions;
    using kiesel::ai::OllamaClient;

    void require(bool condition, const std::string &message) {
        if (!condition) {
            std::cerr << "[FAIL] " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }

    class MockServer {
    public:
        explicit MockServer(std::string response, bool holdOpen = false)
            : response_(std::move(response)), holdOpen_(holdOpen) {
            socket_ = ::socket(AF_INET, SOCK_STREAM, 0);
            if (socket_ < 0) throw std::runtime_error("socket failed");

            int reuse = 1;
            setsockopt(socket_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

            sockaddr_in address{};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            address.sin_port = 0;

            if (bind(socket_, reinterpret_cast<sockaddr *>(&address),
                     sizeof(address)) != 0) {
                close(socket_);
                throw std::runtime_error("bind failed");
            }

            if (listen(socket_, 1) != 0) {
                close(socket_);
                throw std::runtime_error("listen failed");
            }

            socklen_t length = sizeof(address);
            if (getsockname(socket_, reinterpret_cast<sockaddr *>(&address),
                            &length) != 0) {
                close(socket_);
                throw std::runtime_error("getsockname failed");
            }

            port_ = ntohs(address.sin_port);
            worker_ = std::thread([this] { serve(); });
        }

        MockServer(const MockServer &) = delete;

        MockServer &operator=(const MockServer &) = delete;

        ~MockServer() {
            if (worker_.joinable()) worker_.join();
            if (socket_ >= 0) close(socket_);
        }

        std::string url() const {
            return "http://127.0.0.1:" + std::to_string(port_);
        }

        void join() {
            if (worker_.joinable()) worker_.join();
        }

        const std::string &request() const {
            return request_;
        }

    private:
        int socket_ = -1;
        unsigned short port_ = 0;
        std::string response_;
        std::string request_;
        bool holdOpen_ = false;
        std::thread worker_;

        void serve() {
            const int client = accept(socket_, nullptr, nullptr);
            if (client < 0) return;

            char buffer[2048];
            std::size_t expectedBody = 0;

            for (;;) {
                const ssize_t count = recv(client, buffer, sizeof(buffer), 0);
                if (count <= 0) break;

                request_.append(buffer, static_cast<std::size_t>(count));

                const std::size_t headerEnd = request_.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    const std::string headers = request_.substr(0, headerEnd);
                    const std::string marker = "Content-Length:";
                    const std::size_t position = headers.find(marker);

                    if (position != std::string::npos) {
                        const std::size_t valueStart = position + marker.size();
                        expectedBody = static_cast<std::size_t>(
                            std::stoull(headers.substr(valueStart))
                        );
                    }

                    const std::size_t bodyStart = headerEnd + 4;
                    if (request_.size() >= bodyStart + expectedBody) break;
                }
            }

            if (holdOpen_) {
                char discard[256];
                while (recv(client, discard, sizeof(discard), 0) > 0) {
                }
                close(client);
                return;
            }

            std::string wire =
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Type: application/json\r\n"
                    "Connection: close\r\n"
                    "Content-Length: " + std::to_string(response_.size()) +
                    "\r\n\r\n" + response_;

            std::size_t sent = 0;
            while (sent < wire.size()) {
                const ssize_t count = send(
                    client, wire.data() + sent, wire.size() - sent, 0
                );
                if (count <= 0) break;
                sent += static_cast<std::size_t>(count);
            }

            shutdown(client, SHUT_RDWR);
            close(client);
        }
    };

    void testAvailability() {
        MockServer server(R"({"models":[]})");
        OllamaClient client(server.url());

        std::string error;
        require(client.isAvailable(&error),
                "Availability check should accept a valid Ollama response");
        server.join();
        require(server.request().find("GET /api/tags") != std::string::npos,
                "Availability check should request /api/tags");
    }

    void testModelListing() {
        MockServer server(
            R"({"models":[{"name":"qwen3.5:4b","size":4000000000},{"name":"gemma4:latest","size":9600000000}]})"
        );
        OllamaClient client(server.url());

        const auto result = client.listModels();

        require(result.success, "Model listing should succeed");
        require(result.models.size() == 2, "Model listing should return two models");
        require(result.models[0].name == "qwen3.5:4b",
                "First model name should be parsed");
        require(result.models[1].sizeBytes == 9600000000ULL,
                "Model size should be parsed");
        server.join();
    }

    void testChat() {
        MockServer server(
            R"({"message":{"role":"assistant","content":"Quartz explanation"},"done":true})"
        );
        OllamaClient client(server.url());

        ChatOptions options;
        options.model = "qwen3.5:4b";
        options.messages.push_back({"user", "Explain this Quartz statement."});

        const auto result = client.chat(options);

        require(result.success, "Chat request should succeed");
        require(result.content == "Quartz explanation",
                "Chat response content should be extracted");
        server.join();
        require(server.request().find("\"stream\":false") != std::string::npos,
                "Ordinary chat should disable streaming");
    }

    void testStreaming() {
        MockServer server(
            "{\"message\":{\"content\":\"Quartz \"},\"done\":false}\n"
            "{\"message\":{\"content\":\"execution flow\"},\"done\":false}\n"
            "{\"message\":{\"content\":\"\"},\"done\":true}\n"
        );
        OllamaClient client(server.url());

        ChatOptions options;
        options.model = "qwen3.5:4b";
        options.messages.push_back({"user", "Explain execution flow."});

        std::string received;
        const auto result = client.streamChat(
            options,
            [&received](const std::string &content) {
                received += content;
                return true;
            }
        );

        require(result.success, "Streaming request should succeed");
        require(received == "Quartz execution flow",
                "Streaming should deliver content in order");
        server.join();
    }

    void testStalledStreamCancellation() {
        MockServer server("{}", true);
        OllamaClient client(server.url(), 120000);

        ChatOptions options;
        options.model = "qwen3.5:4b";
        options.messages.push_back({"user", "Explain this code."});
        options.cancellation =
                std::make_shared<std::atomic<bool> >(false);

        kiesel::ai::ChatResult result;

        std::thread request([&] {
            result = client.streamChat(
                options,
                [](const std::string &) {
                    return true;
                }
            );
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        options.cancellation->store(true, std::memory_order_relaxed);

        request.join();
        server.join();

        require(result.success,
                "Cancelling a stalled stream should succeed");
        require(result.content.empty(),
                "A stalled stream should not produce content");
    }

    void testStreamingCancellation() {
        MockServer server(
            "{\"message\":{\"content\":\"First chunk\"},\"done\":false}\n"
            "{\"message\":{\"content\":\"Second chunk\"},\"done\":false}\n"
            "{\"message\":{\"content\":\"\"},\"done\":true}\n"
        );
        OllamaClient client(server.url());

        ChatOptions options;
        options.model = "qwen3.5:4b";
        options.messages.push_back({"user", "Explain this."});

        int callbacks = 0;
        const auto result = client.streamChat(
            options,
            [&callbacks](const std::string &) {
                ++callbacks;
                return false;
            }
        );

        require(result.success, "Intentional stream cancellation should succeed");
        require(callbacks == 1, "Cancellation should stop further callbacks");
        server.join();
    }
} // namespace

int main() {
    try {
        testAvailability();
        testModelListing();
        testChat();
        testStreaming();
        testStreamingCancellation();
        testStalledStreamCancellation();
    } catch (const std::exception &error) {
        std::cerr << "[FAIL] Test server exception: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "[PASS] Ollama availability\n";
    std::cout << "[PASS] Ollama model listing\n";
    std::cout << "[PASS] Ollama chat\n";
    std::cout << "[PASS] Ollama streaming\n";
    std::cout << "[PASS] Ollama stalled-transfer cancellation\n";
    std::cout << "[PASS] Ollama streaming cancellation\n";
    std::cout << "All Ollama client tests passed.\n";
    return EXIT_SUCCESS;
}
