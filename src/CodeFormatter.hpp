#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

class CodeFormatter
{
public:
    static std::string format(const std::string &source, const std::filesystem::path &path)
    {
        const std::string ext = path.extension().string();
        if (ext == ".log" || ext == ".txt")
            return normalizeNewlines(source);

        // Split lines (normalize CRLF -> LF)
        std::vector<std::string> lines;
        std::string current;
        for (char ch : source) {
            if (ch == '\r')
                continue;
            if (ch == '\n') {
                lines.push_back(current);
                current.clear();
            } else {
                current.push_back(ch);
            }
        }
        lines.push_back(current);

        constexpr int kIndentSpaces = 4;
        int indentLevel = 0;
        bool inBlockComment = false;
        bool prevBlank = false;
        bool wroteAnyLine = false;

        std::ostringstream out;

        for (const std::string &rawLine : lines) {
            const std::string trimmed = trim(rawLine);

            // Collapse multiple consecutive blank lines into one
            if (trimmed.empty()) {
                if (!wroteAnyLine || prevBlank)
                    continue;
                prevBlank = true;
                out << '\n';
                continue;
            }
            prevBlank = false;

            // Count leading closing braces on this line
            int leadingClosers = 0;
            if (!inBlockComment) {
                for (char ch : trimmed) {
                    if (ch == '}')
                        ++leadingClosers;
                    else if (!std::isspace(static_cast<unsigned char>(ch)))
                        break;
                }
            }

            indentLevel = std::max(0, indentLevel - leadingClosers);

            // Outdent case/default and access labels by 1 level on their own line
            int lineIndent = indentLevel;
            if (!inBlockComment && isOutdentLabel(trimmed) && lineIndent > 0) {
                --lineIndent;
            }

            const std::string pad(static_cast<size_t>(lineIndent * kIndentSpaces), ' ');
            out << pad << trimmed << '\n';
            wroteAnyLine = true;

            // Scan line for brace depth changes outside strings and comments
            int delta = 0;
            bool inString = false;
            char quoteChar = '\0';

            for (size_t i = 0; i < trimmed.size(); ++i) {
                const char c = trimmed[i];
                const char next = (i + 1 < trimmed.size()) ? trimmed[i + 1] : '\0';

                if (inBlockComment) {
                    if (c == '*' && next == '/') {
                        inBlockComment = false;
                        ++i;
                    }
                    continue;
                }

                if (inString) {
                    if (c == '\\' && i + 1 < trimmed.size()) {
                        ++i;
                        continue;
                    }
                    if (c == quoteChar)
                        inString = false;
                    continue;
                }

                if (c == '/' && next == '/')
                    break;

                if (c == '/' && next == '*') {
                    inBlockComment = true;
                    ++i;
                    continue;
                }

                if (c == '"' || c == '\'') {
                    inString = true;
                    quoteChar = c;
                    continue;
                }

                if (c == '{')
                    ++delta;
                else if (c == '}')
                    --delta;
            }

            // Leading closers were already subtracted before outputting this line
            const int netAfterLine = delta + leadingClosers;
            indentLevel = std::max(0, indentLevel + netAfterLine);
        }

        std::string result = out.str();
        while (result.size() >= 2 && result[result.size() - 1] == '\n'
               && result[result.size() - 2] == '\n') {
            result.pop_back();
        }
        return result;
    }

private:
    static std::string trim(const std::string &s)
    {
        size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
            ++start;

        size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
            --end;

        return s.substr(start, end - start);
    }

    static bool startsWithWord(const std::string &line, const std::string &word)
    {
        if (line.size() < word.size() || line.compare(0, word.size(), word) != 0)
            return false;
        if (line.size() == word.size())
            return true;
        const unsigned char next = static_cast<unsigned char>(line[word.size()]);
        return !std::isalnum(next) && next != '_';
    }

    static bool isOutdentLabel(const std::string &trimmed)
    {
        if (trimmed.back() != ':')
            return false;

        return startsWithWord(trimmed, "case") || startsWithWord(trimmed, "default")
               || startsWithWord(trimmed, "public") || startsWithWord(trimmed, "private")
               || startsWithWord(trimmed, "protected");
    }

    static std::string normalizeNewlines(const std::string &source)
    {
        std::string out;
        out.reserve(source.size());
        for (char ch : source) {
            if (ch != '\r')
                out.push_back(ch);
        }
        return out;
    }
};