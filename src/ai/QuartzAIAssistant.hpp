#pragma once

#include "ai/OllamaClient.hpp"
#include "ai/QuartzKnowledgeClient.hpp"

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace kiesel::ai {

struct QuartzAISnapshot {
    bool running = false;
    std::string status;
    std::string answer;
    std::string error;
    std::vector<KnowledgeChunk> passages;
};

class QuartzAIAssistant {
private:
    struct State {
        std::mutex mutex;
        std::thread worker;
        std::shared_ptr<std::atomic<bool>> cancellation;

        bool running = false;
        std::string status;
        std::string answer;
        std::string error;
        std::vector<KnowledgeChunk> passages;
    };

    static State& state() {
        static State instance;
        return instance;
    }

    static void updateStatus(State& s, const std::string& value) {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.status = value;
    }

public:
    static bool start(
        const std::filesystem::path& projectRoot,
        const std::string& model,
        const std::string& question,
        const std::string& sourceCode
    ) {
        State& s = state();

        {
            std::lock_guard<std::mutex> lock(s.mutex);
            if (s.running) return false;
        }

        if (s.worker.joinable()) s.worker.join();

        auto cancellation = std::make_shared<std::atomic<bool>>(false);

        {
            std::lock_guard<std::mutex> lock(s.mutex);
            s.running = true;
            s.cancellation = cancellation;
            s.status = "Searching Quartz lecture knowledge base...";
            s.answer.clear();
            s.error.clear();
            s.passages.clear();
        }

        s.worker = std::thread(
            [&s, projectRoot, model, question, sourceCode, cancellation]() {
                try {
                    QuartzKnowledgeClient knowledge(projectRoot);

                    KnowledgeSearchOptions searchOptions;
                    searchOptions.query = question;
                    searchOptions.topK = 8;
                    searchOptions.cancellation = cancellation;

                    const auto retrieval = knowledge.search(
                        question, searchOptions
                    );

                    if (cancellation->load(std::memory_order_relaxed)) {
                        updateStatus(s, "Cancelled.");
                    } else if (!retrieval.success) {
                        std::lock_guard<std::mutex> lock(s.mutex);
                        s.error = retrieval.error;
                        s.status = "Knowledge retrieval failed.";
                    } else {
                        {
                            std::lock_guard<std::mutex> lock(s.mutex);
                            s.passages = retrieval.passages;
                            s.status = "Generating grounded explanation...";
                        }

                        std::string context;
                        for (std::size_t i = 0;
                             i < retrieval.passages.size(); ++i) {
                            const auto& passage = retrieval.passages[i];

                            context += "\n[Source " + std::to_string(i + 1);
                            context += ": " + passage.source;
                            context += ", pages " +
                                std::to_string(passage.pageStart);

                            if (passage.pageEnd != passage.pageStart) {
                                context += "-" +
                                    std::to_string(passage.pageEnd);
                            }

                            context += "]\n";
                            context += passage.content;
                            context += "\n";
                        }

                        const std::string systemPrompt =
                            "You are the Quartz programming-language "
                            "assistant inside KieselIDE. "
                            "You are strictly read-only. Never modify files, "
                            "write replacement code into the project, execute "
                            "commands, run programs, flash hardware, or claim "
                            "to have performed actions. "
                            "Explain and evaluate Quartz code using the "
                            "provided lecture excerpts as the primary source. "
                            "Do not invent Quartz syntax, semantics, rules, "
                            "or language features. If the excerpts do not "
                            "establish an answer, explicitly say that the "
                            "available knowledge base does not establish it. "
                            "Clearly distinguish lecture-backed facts from "
                            "reasoned observations. Cite supporting material "
                            "using its exact PDF filename and page number. "
                            "If no relevant passages were retrieved, say so "
                            "and avoid presenting uncertain claims as facts.";

                        std::string userPrompt =
                            "QUESTION:\n" + question +
                            "\n\nACTIVE QUARTZ SOURCE CODE:\n"
                            "```quartz\n" + sourceCode +
                            "\n```\n\n"
                            "RETRIEVED QUARTZ LECTURE MATERIAL:\n";

                        if (context.empty()) {
                            userPrompt +=
                                "[No relevant lecture passages were retrieved.]\n";
                        } else {
                            userPrompt += context;
                        }

                        ChatOptions chatOptions;
                        chatOptions.model = model;
                        chatOptions.temperature = 0.2;
                        chatOptions.think = false;
                        chatOptions.cancellation = cancellation;
                        chatOptions.messages = {
                            {"system", systemPrompt},
                            {"user", userPrompt}
                        };

                        OllamaClient ollama;
                        const auto response = ollama.streamChat(
                            chatOptions,
                            [&s, cancellation](const std::string& fragment) {
                                if (cancellation->load(
                                    std::memory_order_relaxed)) {
                                    return false;
                                }

                                std::lock_guard<std::mutex> lock(s.mutex);
                                s.answer += fragment;
                                return true;
                            }
                        );

                        std::lock_guard<std::mutex> lock(s.mutex);

                        if (!response.success &&
                            !cancellation->load(std::memory_order_relaxed)) {
                            s.error = response.error;
                            s.status = "Ollama request failed.";
                        } else if (cancellation->load(
                                       std::memory_order_relaxed)) {
                            s.status = "Cancelled.";
                        } else {
                            s.status = "Completed.";
                        }
                    }
                } catch (const std::exception& exception) {
                    std::lock_guard<std::mutex> lock(s.mutex);
                    s.error = exception.what();
                    s.status = "Assistant error.";
                } catch (...) {
                    std::lock_guard<std::mutex> lock(s.mutex);
                    s.error = "An unknown assistant error occurred.";
                    s.status = "Assistant error.";
                }

                std::lock_guard<std::mutex> lock(s.mutex);
                s.running = false;
            }
        );

        return true;
    }

    static void cancel() {
        State& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);

        if (s.running && s.cancellation) {
            s.cancellation->store(true, std::memory_order_relaxed);
            s.status = "Cancelling...";
        }
    }

    static QuartzAISnapshot snapshot() {
        State& s = state();
        std::lock_guard<std::mutex> lock(s.mutex);

        QuartzAISnapshot result;
        result.running = s.running;
        result.status = s.status;
        result.answer = s.answer;
        result.error = s.error;
        result.passages = s.passages;
        return result;
    }

    static void shutdown() {
        State& s = state();

        {
            std::lock_guard<std::mutex> lock(s.mutex);
            if (s.cancellation) {
                s.cancellation->store(true, std::memory_order_relaxed);
            }
        }

        if (s.worker.joinable()) s.worker.join();
    }
};

}
