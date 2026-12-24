#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

// Brace-language formatter (Quartz, C/C++ and friends).
//   * Lexer-aware: comments, strings, char literals (incl. L'x') and raw strings
//     never confuse indentation or spacing.
//   * Multi-line raw and backslash-continued strings are emitted untouched.
//   * `// clang-format off` / `on` leaves a region as written.
//   * Indents by bracket nesting, braceless bodies and wrapped expressions.
//   * Normalises spacing, aligns trailing comments, collapses blank lines.
class CodeFormatter {
public:
    struct Options {
        int indentWidth = 4;
        bool useTabs = false;
        int maxBlankLines = 1;
        bool normalizeSpacing = true;
        bool spaceArithmetic = true; // turn off for kebab-case identifiers
        bool normalizeCommentSpacing = true;
        bool alignTrailingComments = true;
        bool trimBlockEdges = true;
        bool continuationIndent = true;
        bool indentCaseLabels = false;
        bool ensureFinalNewline = true;
        int commentGap = 2;
        int maxAlignColumn = 72;
    };

    static std::string format(const std::string &source, const std::filesystem::path &path) {
        return format(source, path, Options{});
    }

    static std::string format(const std::string &source,
                              const std::filesystem::path &path,
                              const Options &opt) {
        std::string ext = path.extension().string();
        for (char &c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext == ".log" || ext == ".txt" || ext == ".md") {
            std::string out = source;
            out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
            return out;
        }
        const bool cppLike = oneOf(ext, {".cpp", ".hpp", ".h", ".cc", ".cxx", ".hxx", ".c"});

        State st;
        std::vector<Line> lines;
        lines.reserve(static_cast<std::size_t>(std::count(source.begin(), source.end(), '\n')) + 1);
        std::vector<Tok> toks; // reused for every line
        const std::string_view all(source);
        for (std::size_t pos = 0, idx = 0;; ++idx) {
            const std::size_t nl = all.find('\n', pos);
            std::string_view raw = all.substr(pos, nl == std::string_view::npos ? nl : nl - pos);
            if (!raw.empty() && raw.back() == '\r') raw.remove_suffix(1);
            lines.push_back(processLine(raw, idx, st, toks, opt, cppLike));
            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }

        if (opt.alignTrailingComments) alignComments(lines, opt);
        return render(lines, opt, source.size());
    }

private:
    enum class TokType { Word, Number, Text, Op, Comment };

    struct Tok {
        TokType type;
        std::string_view text; // points into the source, no copy
        bool spaceBefore;
    };

    enum class Kind { Blank, Code, CommentOnly, Verbatim };

    struct Line {
        Kind kind = Kind::Blank;
        int level = 0;
        std::string code, comment; // Verbatim lines are stored in code
        int width = 0;             // indent + code, in columns
        int commentColumn = 0;
    };

    struct Bracket {
        char ch;
        std::size_t line;
    };

    struct State {
        bool inBlock = false; // inside /* ... */
        std::string rawEnd;   // closer of an open raw string, e.g. )x"
        char quote = 0;       // quote of a backslash-continued string
        bool inMacro = false;
        bool off = false;     // clang-format off
        int commentLevel = 0;
        int pendingBody = 0;
        bool contNext = false;
        int headerDepth = -1;
        std::vector<Bracket> stack;
    };

    static bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
    static bool isDigit(char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; }
    static bool isAlnum(char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; }
    static bool isIdent(char c) {
        return isAlnum(c) || c == '_' || static_cast<unsigned char>(c) >= 0x80;
    }

    static std::string_view trim(std::string_view s) {
        while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
        while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
        return s;
    }

    static bool oneOf(std::string_view s, std::initializer_list<std::string_view> list) {
        return std::find(list.begin(), list.end(), s) != list.end();
    }

    // Returns the index past the closing quote, or npos if the line ends first
    static std::size_t closeQuote(std::string_view s, std::size_t i, char quote) {
        for (; i < s.size(); ++i) {
            if (s[i] == '\\') ++i;
            else if (s[i] == quote) return i + 1;
        }
        return std::string_view::npos;
    }

    static void lex(std::string_view s, State &st, std::vector<Tok> &toks) {
        static constexpr std::string_view kOps[] = { // longest first
            "<<=", ">>=", "...", "->*", "<=>",
            "==", "!=", "<=", ">=", "&&", "||", "++", "--", "+=", "-=", "*=", "/=",
            "%=", "&=", "|=", "^=", "<<", ">>", "->", "::", "=>", ":="};
        constexpr auto npos = std::string_view::npos;
        toks.clear();
        const std::size_t n = s.size();
        std::size_t i = 0;
        bool space = false;
        const auto push = [&](TokType type, std::size_t end) {
            end = std::min(end, n);
            toks.push_back({type, s.substr(i, end - i), space});
            space = false;
            i = end;
        };
        const auto openString = [&](std::size_t from, char quote) {
            const std::size_t end = closeQuote(s, from, quote);
            if (end == npos && !s.empty() && s.back() == '\\') st.quote = quote;
            else st.quote = 0;
            push(TokType::Text, end);
        };

        if (st.quote && n > 0) openString(0, st.quote);
        else st.quote = 0;

        while (i < n) {
            const char c = s[i];
            const char next = i + 1 < n ? s[i + 1] : '\0';

            if (st.inBlock || !st.rawEnd.empty()) {
                const std::string_view closer = st.inBlock ? std::string_view("*/") : std::string_view(st.rawEnd);
                const TokType type = st.inBlock ? TokType::Comment : TokType::Text;
                const std::size_t j = s.find(closer, i);
                const std::size_t end = j == npos ? n : j + closer.size();
                if (j != npos) {
                    st.inBlock = false;
                    st.rawEnd.clear();
                }
                push(type, end);
            } else if (isSpace(c)) {
                space = true;
                ++i;
            } else if (c == '/' && next == '/') {
                push(TokType::Comment, n);
            } else if (c == '/' && next == '*') {
                const std::size_t j = s.find("*/", i + 2);
                st.inBlock = j == npos;
                push(TokType::Comment, j == npos ? n : j + 2);
            } else if (c == '"') {
                openString(i + 1, '"');
            } else if (c == '\'') {
                const std::size_t end = closeQuote(s, i + 1, '\'');
                const bool prime = i > 0 && isIdent(s[i - 1]);
                if (!prime && end != npos && end - i <= 12) push(TokType::Text, end);
                else push(TokType::Op, i + 1);
            } else if (isIdent(c) && !isDigit(c)) {
                std::size_t j = i + 1;
                while (j < n && isIdent(s[j])) ++j;
                const std::string_view word = s.substr(i, j - i);
                const std::size_t paren = j < n && s[j] == '"' ? s.find('(', j) : npos;
                if (paren != npos && oneOf(word, {"R", "LR", "uR", "UR", "u8R"})) {
                    st.rawEnd = ")" + std::string(s.substr(j + 1, paren - j - 1)) + "\"";
                    const std::size_t k = s.find(st.rawEnd, paren + 1);
                    const std::size_t end = k == npos ? n : k + st.rawEnd.size();
                    if (k != npos) st.rawEnd.clear();
                    push(TokType::Text, end);
                } else if (j < n && s[j] == '\'' && oneOf(word, {"L", "u", "U", "u8"})
                           && closeQuote(s, j + 1, '\'') != npos) {
                    push(TokType::Text, closeQuote(s, j + 1, '\''));
                } else {
                    push(TokType::Word, j);
                }
            } else if (isDigit(c) || (c == '.' && isDigit(next))) {
                const bool hex = c == '0' && (next == 'x' || next == 'X');
                std::size_t j = i + 1;
                for (; j < n; ++j) {
                    const char ch = s[j];
                    const bool exponent = (ch == '+' || ch == '-') && !hex
                                          && (s[j - 1] == 'e' || s[j - 1] == 'E');
                    const bool separator = ch == '\'' && j + 1 < n && isAlnum(s[j + 1]);
                    if (!(isAlnum(ch) || ch == '.' || ch == '_' || exponent || separator)) break;
                }
                push(TokType::Number, j);
            } else {
                std::size_t len = 1;
                for (const std::string_view op : kOps) {
                    if (s.compare(i, op.size(), op) == 0) {
                        len = op.size();
                        break;
                    }
                }
                push(TokType::Op, i + len);
            }
        }
    }

    static bool isOp(const Tok &t, std::string_view s) { return t.type == TokType::Op && t.text == s; }

    static bool isPreserveWord(std::string_view w) {
        return oneOf(w, {"return", "case", "else", "do", "and", "or", "not", "in", "is", "new",
                         "delete", "throw", "await", "yield", "co_return", "co_await", "co_yield"});
    }

    static bool isSpacedOp(std::string_view s) {
        return oneOf(s, {"==", "!=", "<=", ">=", "&&", "||", "=", "+=", "-=", "*=", "/=", "%=",
                         "&=", "|=", "^=", "<<=", ">>="});
    }

    static bool isOperandBefore(const Tok &t, std::string_view op) {
        if (t.type == TokType::Number || t.type == TokType::Text) return true;
        if (t.type == TokType::Word) return !isPreserveWord(t.text);
        return isOp(t, "]") || (isOp(t, ")") && (op == "/" || op == "%"));
    }

    static bool spaceBetween(const std::vector<Tok> &t, std::size_t k, const Options &opt) {
        const Tok &prev = t[k - 1], &cur = t[k];
        const Tok *next = k + 1 < t.size() ? &t[k + 1] : nullptr;
        const bool keep = cur.spaceBefore;
        const bool prevOp = prev.type == TokType::Op, curOp = cur.type == TokType::Op;
        const std::string_view p = prev.text, c = cur.text;

        if (prev.type == TokType::Word && p == "operator" && curOp) return false;
        if (k >= 2 && t[k - 2].text == "operator" && prevOp) return false;
        if (prevOp && (p == "(" || p == "[")) return false;
        if (curOp && oneOf(c, {")", "]", ",", ";"})) return false;
        if (prevOp && (p == "," || p == ";")) return true;

        // `T&& x` / `T &&x` is a reference, not a logical AND: keep it as written
        if (curOp && c == "&&" && next && cur.spaceBefore != next->spaceBefore) return keep;
        if (prevOp && p == "&&" && prev.spaceBefore != cur.spaceBefore) return keep;

        if (curOp && c == "(" && prev.type == TokType::Word) {
            if (oneOf(p, {"if", "for", "while", "switch", "catch", "foreach"})) return true;
            return isPreserveWord(p) && keep;
        }
        if (curOp && c == "{") {
            if (prevOp && p == ")") return true;
            if (prev.type == TokType::Word && oneOf(p, {"else", "do", "try"})) return true;
        }
        if ((curOp && isSpacedOp(c)) || (prevOp && isSpacedOp(p))) return true;

        if (opt.spaceArithmetic) {
            const auto arith = [](std::string_view s) { return oneOf(s, {"+", "-", "/", "%"}); };
            if (curOp && arith(c) && next && isOperandBefore(prev, c)
                && cur.spaceBefore == next->spaceBefore)
                return true;
            if (prevOp && arith(p) && k >= 2 && isOperandBefore(t[k - 2], p)
                && prev.spaceBefore == cur.spaceBefore)
                return true;
        }
        return keep;
    }

    // One indent level per *line* that left brackets open
    static int levelOf(const std::vector<Bracket> &stack) {
        int n = 0;
        auto last = static_cast<std::size_t>(-1);
        for (const Bracket &b : stack) {
            if (b.line != last) {
                ++n;
                last = b.line;
            }
        }
        return n;
    }

    static void trackBrackets(const std::vector<Tok> &toks, std::size_t from, State &st,
                              std::size_t idx) {
        for (std::size_t k = from; k < toks.size(); ++k) {
            if (toks[k].type != TokType::Op || toks[k].text.size() != 1) continue;
            const char c = toks[k].text[0];
            if (c == '(' || c == '[' || c == '{') st.stack.push_back({c, idx});
            else if ((c == ')' || c == ']' || c == '}') && !st.stack.empty()) st.stack.pop_back();
        }
    }

    static Line verbatim(std::string_view s) {
        Line line;
        line.kind = Kind::Verbatim;
        line.code = s;
        return line;
    }

    static Line processLine(std::string_view raw, std::size_t idx, State &st, std::vector<Tok> &toks,
                            const Options &opt, bool cppLike) {
        // Inside a multi-line string: every byte matters
        if (st.quote || !st.rawEnd.empty()) {
            lex(raw, st, toks);
            trackBrackets(toks, 0, st, idx);
            return verbatim(raw);
        }

        const std::string_view trimmed = trim(raw);
        std::string_view kept = raw; // right-trimmed
        while (!kept.empty() && isSpace(kept.back())) kept.remove_suffix(1);
        const bool startsInComment = st.inBlock;

        const bool turnsOff = !startsInComment && trimmed == "// clang-format off";
        if (st.off || turnsOff) {
            st.off = trimmed != "// clang-format on";
            lex(trimmed, st, toks);
            trackBrackets(toks, 0, st, idx);
            return verbatim(st.rawEnd.empty() && !st.quote ? kept : raw);
        }

        if (st.inMacro) {
            st.inMacro = !trimmed.empty() && trimmed.back() == '\\';
            lex(trimmed, st, toks); // keeps comment state correct
            return verbatim(kept);
        }
        if (trimmed.empty()) return {};
        if (!startsInComment && cppLike && trimmed.front() == '#') {
            st.inMacro = trimmed.back() == '\\';
            lex(trimmed, st, toks); // a directive may open a block comment
            return verbatim(trimmed);
        }

        lex(trimmed, st, toks);
        Line line;

        if (startsInComment) {
            trackBrackets(toks, 0, st, idx);
            if (toks.size() == 1 && trimmed.front() == '*') {
                line.kind = Kind::CommentOnly;
                line.level = st.commentLevel;
                line.comment = " " + std::string(trimmed);
                return line;
            }
            return verbatim(kept);
        }

        std::string trailing;
        if (toks.back().type == TokType::Comment) {
            const std::string_view c = toks.back().text;
            toks.pop_back();
            if (opt.normalizeCommentSpacing && c.size() > 2 && c[1] == '/' && isAlnum(c[2]))
                trailing = "// " + std::string(c.substr(2));
            else
                trailing = c;
        }

        if (toks.empty()) {
            line.kind = Kind::CommentOnly;
            line.comment = std::move(trailing);
            line.level = std::max(0, levelOf(st.stack) + st.pendingBody);
            if (st.inBlock) st.commentLevel = line.level;
            return line;
        }

        std::size_t lead = 0;
        while (lead < toks.size()
               && (isOp(toks[lead], ")") || isOp(toks[lead], "]") || isOp(toks[lead], "}")))
            ++lead;
        for (std::size_t k = 0; k < lead && !st.stack.empty(); ++k) st.stack.pop_back();

        const std::size_t depthAfterLead = st.stack.size();
        const int level = levelOf(st.stack);
        const bool inBraces = st.stack.empty() || st.stack.back().ch == '{';
        const std::string_view firstWord =
            lead < toks.size() && toks[lead].type == TokType::Word ? toks[lead].text : std::string_view();

        int extra = 0;
        if (lead == 0 && !isOp(toks[0], "{")) {
            extra = st.pendingBody;
            const bool leadsOn = isOp(toks[0], "&&") || isOp(toks[0], "||") || isOp(toks[0], "?");
            if (opt.continuationIndent && inBraces && (st.contNext || leadsOn)) ++extra;
        }
        const bool label = isOp(toks.back(), ":")
                           && (oneOf(firstWord, {"public", "private", "protected"})
                               || (!opt.indentCaseLabels && oneOf(firstWord, {"case", "default"})));
        line.level = std::max(0, level + extra - (level > 0 && label ? 1 : 0));

        trackBrackets(toks, lead, st, idx);

        if (st.headerDepth < 0 && oneOf(firstWord, {"if", "for", "while", "else", "do"}))
            st.headerDepth = static_cast<int>(depthAfterLead);

        bool becameHeader = false;
        if (st.headerDepth >= 0) {
            const int depth = static_cast<int>(st.stack.size());
            if (depth > st.headerDepth) {
                if (st.stack.back().ch == '{') st.headerDepth = -1;
            } else {
                const Tok &last = toks.back();
                becameHeader = depth == st.headerDepth
                               && (isOp(last, ")") || last.text == "else" || last.text == "do");
                st.headerDepth = -1;
            }
        }

        const bool bracesAfter = st.stack.empty() || st.stack.back().ch == '{';
        if (becameHeader) ++st.pendingBody;
        else if (bracesAfter) st.pendingBody = 0;

        st.contNext = opt.continuationIndent && bracesAfter && !becameHeader
                      && toks.back().type == TokType::Op
                      && oneOf(toks.back().text, {"&&", "||", "+", "-", "*", "/", "%", "=", "+=",
                                                  "-=", "*=", "/=", "%=", "|=", "&=", "^=", "==",
                                                  "!=", "<<", "?", "|", ":="});
        if (st.inBlock) st.commentLevel = line.level;

        line.kind = Kind::Code;
        line.comment = std::move(trailing);
        line.code.reserve(trimmed.size() + 8);
        if (opt.normalizeSpacing) {
            for (std::size_t k = 0; k < toks.size(); ++k) {
                if (k > 0 && spaceBetween(toks, k, opt)) line.code.push_back(' ');
                line.code.append(toks[k].text);
            }
        } else {
            const char *begin = toks.front().text.data();
            line.code.assign(begin, toks.back().text.data() + toks.back().text.size() - begin);
        }
        // Trailing blanks belong to a string that continues on the next line
        if (!st.rawEnd.empty()) line.code.append(raw.substr(kept.size()));

        line.width = line.level * std::max(1, opt.indentWidth);
        for (const unsigned char ch : line.code) line.width += (ch & 0xC0) != 0x80;
        return line;
    }

    static void alignComments(std::vector<Line> &lines, const Options &opt) {
        const auto trails = [](const Line &l) { return l.kind == Kind::Code && !l.comment.empty(); };
        for (std::size_t i = 0, j = 0; i < lines.size(); i = std::max(j, i + 1)) {
            int target = 0;
            for (j = i; j < lines.size() && trails(lines[j]); ++j)
                if (lines[j].width <= opt.maxAlignColumn) target = std::max(target, lines[j].width);
            if (j - i < 2) continue;
            for (std::size_t k = i; k < j; ++k)
                lines[k].commentColumn = target + opt.commentGap;
        }
    }

    static std::string render(const std::vector<Line> &lines, const Options &opt, std::size_t hint) {
        std::string out;
        out.reserve(hint + hint / 4);
        int blanks = 0;
        const Line *prev = nullptr;
        const auto indent = [&](int level) {
            if (level <= 0) return;
            if (opt.useTabs) out.append(static_cast<std::size_t>(level), '\t');
            else out.append(static_cast<std::size_t>(level * std::max(1, opt.indentWidth)), ' ');
        };

        for (const Line &line : lines) {
            if (line.kind == Kind::Blank) {
                ++blanks;
                continue;
            }
            if (prev && blanks > 0) {
                int allowed = std::min(blanks, std::max(0, opt.maxBlankLines));
                const bool afterOpen = prev->kind == Kind::Code && !prev->code.empty()
                                       && prev->code.back() == '{';
                const bool beforeClose = line.kind == Kind::Code && !line.code.empty()
                                         && line.code.front() == '}';
                if (opt.trimBlockEdges && (afterOpen || beforeClose)) allowed = 0;
                out.append(static_cast<std::size_t>(allowed), '\n');
            }
            blanks = 0;
            prev = &line;

            if (line.kind != Kind::Verbatim) indent(line.level);
            out += line.code;
            if (line.kind == Kind::Code && !line.comment.empty()) {
                const int pad = std::max(opt.commentGap, line.commentColumn - line.width);
                out.append(static_cast<std::size_t>(std::max(0, pad)), ' ');
            }
            out += line.comment;
            out.push_back('\n');
        }

        if (!opt.ensureFinalNewline && !out.empty() && out.back() == '\n') out.pop_back();
        return out;
    }
};
