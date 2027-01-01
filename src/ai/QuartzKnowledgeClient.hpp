#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>
#include <filesystem>

namespace kiesel::ai {

struct KnowledgeChunk {
    std::string source;
    int pageStart = 0;
    int pageEnd = 0;
    std::string content;
    double rrfScore = 0.0;
    int keywordRank = 0;
    int semanticRank = 0;
    double cosineSimilarity = 0.0;
};

struct KnowledgeSearchOptions {
    std::filesystem::path pythonExecutable;
    std::filesystem::path scriptPath;
    std::string query;
    std::string embeddingModel = "nomic-embed-text:latest";
    std::size_t topK = 8;
    int timeoutMs = 150000;
    std::shared_ptr<std::atomic<bool>> cancellation;
};

using KnowledgeOptions = KnowledgeSearchOptions;
using KnowledgePassage = KnowledgeChunk;

struct KnowledgeSearchResult {
    bool success = false;
    bool cancelled = false;
    std::string error;
    std::vector<KnowledgeChunk> passages;
};

class QuartzKnowledgeClient {
public:
    QuartzKnowledgeClient();
    explicit QuartzKnowledgeClient(std::filesystem::path projectRoot);
    KnowledgeSearchResult retrieve(const KnowledgeSearchOptions& options) const;

    KnowledgeSearchResult search(
        const std::string& query,
        const KnowledgeSearchOptions& options = {}
    ) const;

private:
    std::filesystem::path projectRoot_;
};

}
