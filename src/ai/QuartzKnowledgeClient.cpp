#include "ai/QuartzKnowledgeClient.hpp"

#include <json-c/json.h>

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace kiesel::ai {
namespace {

using Clock = std::chrono::steady_clock;

bool setNonBlocking(int fd) {
    const int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

void drainPipe(int& fd, std::string& output) {
    if (fd < 0) return;

    char buffer[8192];

    for (;;) {
        const ssize_t count = read(fd, buffer, sizeof(buffer));

        if (count > 0) {
            output.append(buffer, static_cast<std::size_t>(count));
            continue;
        }

        if (count == 0) {
            close(fd);
            fd = -1;
        } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            close(fd);
            fd = -1;
        }

        break;
    }
}

bool readString(
    json_object* object,
    const char* key,
    std::string& output
) {
    json_object* value = nullptr;

    if (!json_object_object_get_ex(object, key, &value) ||
        !value || json_object_get_type(value) != json_type_string) {
        return false;
    }

    const char* text = json_object_get_string(value);
    if (!text) return false;

    output = text;
    return true;
}

bool readInteger(json_object* object, const char* key, int& output) {
    json_object* value = nullptr;

    if (!json_object_object_get_ex(object, key, &value) ||
        !value || json_object_get_type(value) != json_type_int) {
        return false;
    }

    output = json_object_get_int(value);
    return true;
}

double readNumber(json_object* object, const char* key) {
    json_object* value = nullptr;

    if (!json_object_object_get_ex(object, key, &value) || !value ||
        (json_object_get_type(value) != json_type_double &&
         json_object_get_type(value) != json_type_int)) {
        return 0.0;
    }

    return json_object_get_double(value);
}

bool parseResults(
    const std::string& output,
    std::vector<KnowledgeChunk>& chunks,
    std::string& error
) {
    json_tokener* tokener = json_tokener_new();
    if (!tokener) {
        error = "Could not allocate the knowledge-base JSON parser.";
        return false;
    }

    json_object* root = json_tokener_parse_ex(
        tokener,
        output.data(),
        static_cast<int>(output.size())
    );

    const auto parseError = json_tokener_get_error(tokener);
    json_tokener_free(tokener);

    if (parseError != json_tokener_success || !root) {
        if (root) json_object_put(root);
        error = "Knowledge retrieval returned malformed JSON.";
        return false;
    }

    if (json_object_get_type(root) != json_type_array) {
        json_object_put(root);
        error = "Knowledge retrieval returned an unexpected JSON structure.";
        return false;
    }

    const std::size_t count = json_object_array_length(root);
    chunks.reserve(count);

    for (std::size_t i = 0; i < count; ++i) {
        json_object* item = json_object_array_get_idx(root, i);

        KnowledgeChunk chunk;

        if (!item || json_object_get_type(item) != json_type_object ||
            !readString(item, "source", chunk.source) ||
            !readString(item, "content", chunk.content) ||
            !readInteger(item, "page_start", chunk.pageStart) ||
            !readInteger(item, "page_end", chunk.pageEnd)) {
            json_object_put(root);
            chunks.clear();
            error = "A knowledge result is missing required fields.";
            return false;
        }

        chunk.rrfScore = readNumber(item, "rrf_score");
        chunk.cosineSimilarity = readNumber(item, "cosine_similarity");

        readInteger(item, "keyword_rank", chunk.keywordRank);
        readInteger(item, "semantic_rank", chunk.semanticRank);

        if (chunk.pageStart < 1 || chunk.pageEnd < chunk.pageStart) {
            json_object_put(root);
            chunks.clear();
            error = "A knowledge result contains invalid page numbers.";
            return false;
        }

        chunks.push_back(std::move(chunk));
    }

    json_object_put(root);
    return true;
}

}

QuartzKnowledgeClient::QuartzKnowledgeClient()
    : projectRoot_(std::filesystem::current_path()) {}

QuartzKnowledgeClient::QuartzKnowledgeClient(
    std::filesystem::path projectRoot
) : projectRoot_(std::move(projectRoot)) {}

KnowledgeSearchResult QuartzKnowledgeClient::retrieve(
    const KnowledgeSearchOptions& options
) const {
    return search(options.query, options);
}

KnowledgeSearchResult QuartzKnowledgeClient::search(
    const std::string& query,
    const KnowledgeSearchOptions& options
) const {
    KnowledgeSearchResult result;

    if (query.empty()) {
        result.error = "Knowledge search query cannot be empty.";
        return result;
    }

    if (options.topK < 1 || options.topK > 50) {
        result.error = "Knowledge search top-k must be between 1 and 50.";
        return result;
    }

    if (options.timeoutMs <= 0) {
        result.error = "Knowledge search timeout must be positive.";
        return result;
    }

    if (options.cancellation &&
        options.cancellation->load(std::memory_order_relaxed)) {
        result.cancelled = true;
        result.error = "Knowledge search cancelled.";
        return result;
    }

    const auto python = options.pythonExecutable.empty()
        ? projectRoot_ / "internal/quartz-knowledge/.venv/bin/python"
        : options.pythonExecutable;
    const auto script = options.scriptPath.empty()
        ? projectRoot_ / "internal/quartz-knowledge/quartz_retrieval.py"
        : options.scriptPath;

    if (!std::filesystem::is_regular_file(python) ||
        !std::filesystem::is_regular_file(script)) {
        result.error = "Quartz knowledge retrieval environment was not found.";
        return result;
    }

    int stdoutPipe[2] = {-1, -1};
    int stderrPipe[2] = {-1, -1};

    if (pipe(stdoutPipe) != 0 || pipe(stderrPipe) != 0) {
        if (stdoutPipe[0] >= 0) close(stdoutPipe[0]);
        if (stdoutPipe[1] >= 0) close(stdoutPipe[1]);
        if (stderrPipe[0] >= 0) close(stderrPipe[0]);
        if (stderrPipe[1] >= 0) close(stderrPipe[1]);

        result.error = std::string("Could not create retrieval pipes: ") +
                       std::strerror(errno);
        return result;
    }

    const pid_t pid = fork();

    if (pid < 0) {
        close(stdoutPipe[0]);
        close(stdoutPipe[1]);
        close(stderrPipe[0]);
        close(stderrPipe[1]);
        result.error = std::string("Could not start knowledge retrieval: ") +
                       std::strerror(errno);
        return result;
    }

    if (pid == 0) {
        close(stdoutPipe[0]);
        close(stderrPipe[0]);

        dup2(stdoutPipe[1], STDOUT_FILENO);
        dup2(stderrPipe[1], STDERR_FILENO);

        close(stdoutPipe[1]);
        close(stderrPipe[1]);

        if (chdir(projectRoot_.c_str()) != 0) _exit(126);

        const std::string pythonPath = python.string();
        const std::string scriptPath = script.string();
        const std::string model = options.embeddingModel;
        const std::string topK = std::to_string(options.topK);

        std::vector<char*> arguments = {
            const_cast<char*>(pythonPath.c_str()),
            const_cast<char*>(scriptPath.c_str()),
            const_cast<char*>(query.c_str()),
            const_cast<char*>("--model"),
            const_cast<char*>(model.c_str()),
            const_cast<char*>("--top-k"),
            const_cast<char*>(topK.c_str()),
            const_cast<char*>("--json"),
            nullptr
        };

        execv(pythonPath.c_str(), arguments.data());
        _exit(127);
    }

    close(stdoutPipe[1]);
    close(stderrPipe[1]);

    int outFD = stdoutPipe[0];
    int errFD = stderrPipe[0];

    setNonBlocking(outFD);
    setNonBlocking(errFD);

    std::string standardOutput;
    std::string standardError;

    const auto started = Clock::now();
    bool childExited = false;
    bool terminated = false;
    auto terminationTime = Clock::time_point{};
    int status = 0;

    while (outFD >= 0 || errFD >= 0 || !childExited) {
        const bool cancelled =
            options.cancellation &&
            options.cancellation->load(std::memory_order_relaxed);

        const bool timedOut =
            Clock::now() - started >=
            std::chrono::milliseconds(options.timeoutMs);

        if ((cancelled || timedOut) && !terminated) {
            kill(pid, SIGTERM);
            terminated = true;
            terminationTime = Clock::now();
            result.cancelled = cancelled;

            if (timedOut && !cancelled) {
                result.error = "Knowledge retrieval timed out.";
            }
        }

        pollfd descriptors[2]{};
        nfds_t descriptorCount = 0;

        if (outFD >= 0) {
            descriptors[descriptorCount++] = {outFD, POLLIN | POLLHUP, 0};
        }

        if (errFD >= 0) {
            descriptors[descriptorCount++] = {errFD, POLLIN | POLLHUP, 0};
        }

        if (descriptorCount > 0) {
            poll(descriptors, descriptorCount, 50);
        } else {
            usleep(10000);
        }

        drainPipe(outFD, standardOutput);
        drainPipe(errFD, standardError);

        if (!childExited) {
            const pid_t waited = waitpid(pid, &status, WNOHANG);
            if (waited == pid) childExited = true;
            else if (waited < 0 && errno != EINTR) childExited = true;
        }

        if (terminated && !childExited &&
            Clock::now() - terminationTime >= std::chrono::milliseconds(500)) {
            kill(pid, SIGKILL);
        }
    }

    if (!childExited) {
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    }

    if (result.cancelled) {
        result.error = "Knowledge search cancelled.";
        return result;
    }

    if (!result.error.empty()) return result;

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        result.error = standardError.empty()
            ? "Knowledge retrieval process failed."
            : standardError;
        return result;
    }

    if (!parseResults(standardOutput, result.passages, result.error)) {
        return result;
    }

    result.success = true;
    return result;
}

}
