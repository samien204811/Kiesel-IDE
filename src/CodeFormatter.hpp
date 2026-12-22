#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

// Brace-language formatter (Quartz, C/C++ and friends).
//
//   * Lexer-aware: strings, char literals, // and /* */ comments never confuse
//     indentation or spacing.
//   * Indentation follows ( [ { nesting (one level per opening *line*), plus
//     braceless if/else/for/while bodies and wrapped expressions.
//   * Spacing: commas, semicolons, assignment/comparison/logical operators,
//     `if (`, `) {`, binary + - / %.
//   * Trailing // comments are aligned in runs; `//text` becomes `// text`.
//   * Blank lines collapsed; none after `{` or before `}`.
//   * Block-comment continuation lines are re-aligned on their ` *`.
class CodeFormatter {
public:
    struct Options {
        int indentWidth = 4;
        bool useTabs = false;
        int maxBlankLines = 1;
        bool normalizeSpacing = true; // commas, operators, keywords, braces
        bool spaceArithmetic = true; // a+b -> a + b (turn off for kebab-case idents)
        bool normalizeCommentSpacing = true;
        bool alignTrailingComments = true;
        bool trimBlockEdges = true; // no blank line after '{' / before '}'
        bool continuationIndent = true; // wrapped expressions get +1 level
        bool indentCaseLabels = false; // false: case/default align with switch
        bool ensureFinalNewline = true;
        int commentGap = 2; // spaces before a trailing comment
        int maxAlignColumn = 72; // don't align comments past this column
    };

    static std::string format(const std::string &source, const std::filesystem::path &path) {
        return format(source, path, Options{});
    }

    static std::string format(const std::string &source,
                              const std::filesystem::path &path,
                              const Options &opt) {
        const std::string ext = lowercase(path.extension().string());
        if (ext == ".log" || ext == ".txt" || ext == ".md")
            return normalizeNewlines(source);

        const bool cppLike = ext == ".cpp" || ext == ".hpp" || ext == ".h" || ext == ".cc"
                             || ext == ".cxx" || ext == ".hxx" || ext == ".c";

        State st;
        std::vector<Line> lines;
        std::size_t idx = 0;

        for (const std::string &raw: splitLines(source))
            lines.push_back(processLine(raw, idx++, st, opt, cppLike));

        if (opt.alignTrailingComments)
            alignComments(lines, opt);

        return render(lines, opt);
    }

private:
    // ------------------------------------------------------------------
    // Types
    // ------------------------------------------------------------------

    enum class TokType { Word, Number, Text, Op, Comment };

    struct Tok {
        TokType type;
        std::string text;
        std::size_t begin;
        std::size_t end;
        bool spaceBefore;
    };

    enum class Kind { Blank, Code, CommentOnly, Verbatim };

    struct Line {
        Kind kind = Kind::Blank;
        int level = 0;
        std::string code; // Code: formatted code, without indentation or comment
        std::string comment; // Code: trailing comment / CommentOnly: the comment text
        std::string text; // Verbatim: emitted exactly as stored
        int commentColumn = 0;
    };

    struct Bracket {
        char ch;
        std::size_t line;
    };

    struct State {
        bool inBlock = false; // inside /* ... */
        bool inMacro = false; // inside a backslash-continued #define
        int commentLevel = 0; // level where the open block comment started
        int pendingBody = 0; // depth of braceless if/for/while/else bodies
        bool contNext = false; // previous line ended with a binary operator
        int headerDepth = -1; // bracket depth of an in-progress control header
        std::vector<Bracket> stack;
    };

    // ------------------------------------------------------------------
    // Small string helpers
    // ------------------------------------------------------------------

    static std::string lowercase(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return s;
    }

    static std::string trim(const std::string &s) {
        std::size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
            ++start;

        std::size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
            --end;

        return s.substr(start, end - start);
    }

    static std::string rtrim(const std::string &s) {
        std::size_t end = s.size();
        while (end > 0 && std::isspace(static_cast<unsigned char>(s[end - 1])))
            --end;
        return s.substr(0, end);
    }

    static std::string normalizeNewlines(const std::string &source) {
        std::string out;
        out.reserve(source.size());
        for (char ch: source) {
            if (ch != '\r')
                out.push_back(ch);
        }
        return out;
    }

    static std::vector<std::string> splitLines(const std::string &source) {
        std::vector<std::string> lines;
        std::string current;
        for (char ch: source) {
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
        return lines;
    }

    static bool oneOf(const std::string &s, std::initializer_list<const char *> list) {
        for (const char *item: list) {
            if (s == item)
                return true;
        }
        return false;
    }

    static int displayWidth(const std::string &s) {
        int w = 0;
        for (unsigned char c: s) {
            if ((c & 0xC0) != 0x80)
                ++w;
        }
        return w;
    }

    static std::string indentString(int level, const Options &opt) {
        if (level <= 0)
            return {};
        if (opt.useTabs)
            return std::string(static_cast<std::size_t>(level), '\t');
        return std::string(static_cast<std::size_t>(level * std::max(1, opt.indentWidth)), ' ');
    }

    static std::string tidyLineComment(const std::string &c) {
        if (c.size() > 2 && c[0] == '/' && c[1] == '/'
            && std::isalnum(static_cast<unsigned char>(c[2])))
            return "// " + c.substr(2);
        return c;
    }

    // ------------------------------------------------------------------
    // Lexer (one line at a time; block-comment state carries over)
    // ------------------------------------------------------------------

    static std::vector<Tok> lex(const std::string &s, bool &inBlock) {
        static const char *const kOps3[] = {"<<=", ">>=", "...", "->*", "<=>"};
        static const char *const kOps2[] = {
            "==", "!=", "<=", ">=", "&&", "||", "++", "--",
            "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=",
            "<<", ">>", "->", "::", "=>", ":="
        };

        std::vector<Tok> toks;
        const std::size_t n = s.size();
        std::size_t i = 0;
        bool space = false;

        auto push = [&](TokType type, std::size_t b, std::size_t e) {
            toks.push_back(Tok{type, s.substr(b, e - b), b, e, space});
            space = false;
        };

        while (i < n) {
            const char c = s[i];
            const char next = i + 1 < n ? s[i + 1] : '\0';

            if (inBlock) {
                const std::size_t j = s.find("*/", i);
                if (j == std::string::npos) {
                    push(TokType::Comment, i, n);
                    i = n;
                } else {
                    push(TokType::Comment, i, j + 2);
                    i = j + 2;
                    inBlock = false;
                }
                continue;
            }

            if (std::isspace(static_cast<unsigned char>(c))) {
                space = true;
                ++i;
                continue;
            }

            if (c == '/' && next == '/') {
                push(TokType::Comment, i, n);
                i = n;
                continue;
            }

            if (c == '/' && next == '*') {
                const std::size_t j = s.find("*/", i + 2);
                if (j == std::string::npos) {
                    push(TokType::Comment, i, n);
                    i = n;
                    inBlock = true;
                } else {
                    push(TokType::Comment, i, j + 2);
                    i = j + 2;
                }
                continue;
            }

            if (c == '"') {
                std::size_t j = i + 1;
                while (j < n && s[j] != '"') {
                    if (s[j] == '\\')
                        ++j;
                    ++j;
                }
                const std::size_t end = std::min(j + 1, n);
                push(TokType::Text, i, end);
                i = end;
                continue;
            }

            if (c == '\'') {
                const bool afterWord = i > 0
                                       && (std::isalnum(static_cast<unsigned char>(s[i - 1]))
                                           || s[i - 1] == '_');
                std::size_t j = i + 1;
                if (!afterWord) {
                    while (j < n && s[j] != '\'') {
                        if (s[j] == '\\')
                            ++j;
                        ++j;
                    }
                }
                if (!afterWord && j < n && j - i <= 10) {
                    push(TokType::Text, i, j + 1);
                    i = j + 1;
                } else {
                    // Digit separator or prime (x'), not a char literal.
                    push(TokType::Op, i, i + 1);
                    ++i;
                }
                continue;
            }

            if (std::isalpha(static_cast<unsigned char>(c)) || c == '_'
                || static_cast<unsigned char>(c) >= 0x80) {
                std::size_t j = i + 1;
                while (j < n
                       && (std::isalnum(static_cast<unsigned char>(s[j])) || s[j] == '_'
                           || static_cast<unsigned char>(s[j]) >= 0x80))
                    ++j;
                push(TokType::Word, i, j);
                i = j;
                continue;
            }

            if (std::isdigit(static_cast<unsigned char>(c))
                || (c == '.' && std::isdigit(static_cast<unsigned char>(next)))) {
                const bool hex = c == '0' && (next == 'x' || next == 'X');
                std::size_t j = i + 1;
                while (j < n) {
                    const char ch = s[j];
                    if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '.' || ch == '_')
                        ++j;
                    else if ((ch == '+' || ch == '-') && !hex
                             && (s[j - 1] == 'e' || s[j - 1] == 'E')) {
                        ++j;
                    } else if (ch == '\'' && j + 1 < n
                               && std::isalnum(static_cast<unsigned char>(s[j + 1]))) {
                        ++j;
                    } else {
                        break;
                    }
                }
                push(TokType::Number, i, j);
                i = j;
                continue;
            }

            std::size_t len = 1;
            for (const char *op: kOps3) {
                if (s.compare(i, 3, op) == 0) {
                    len = 3;
                    break;
                }
            }
            if (len == 1) {
                for (const char *op: kOps2) {
                    if (s.compare(i, 2, op) == 0) {
                        len = 2;
                        break;
                    }
                }
            }
            push(TokType::Op, i, i + len);
            i += len;
        }

        return toks;
    }

    // ------------------------------------------------------------------
    // Token predicates
    // ------------------------------------------------------------------

    static bool isOp(const Tok &t, const char *s) { return t.type == TokType::Op && t.text == s; }

    static bool isCloser(const Tok &t) { return isOp(t, ")") || isOp(t, "]") || isOp(t, "}"); }

    static bool isControlWord(const std::string &w) {
        return oneOf(w, {"if", "for", "while", "else", "do"});
    }

    static bool isPreserveWord(const std::string &w) {
        return oneOf(w,
                     {
                         "return",
                         "case",
                         "else",
                         "do",
                         "and",
                         "or",
                         "not",
                         "in",
                         "is",
                         "new",
                         "delete",
                         "throw",
                         "await",
                         "yield",
                         "co_return",
                         "co_await",
                         "co_yield"
                     });
    }

    static bool isSpacedOp(const std::string &s) {
        return oneOf(s,
                     {
                         "==",
                         "!=",
                         "<=",
                         ">=",
                         "&&",
                         "||",
                         "=",
                         "+=",
                         "-=",
                         "*=",
                         "/=",
                         "%=",
                         "&=",
                         "|=",
                         "^=",
                         "<<=",
                         ">>="
                     });
    }

    static bool isArith(const std::string &s) { return oneOf(s, {"+", "-", "/", "%"}); }

    static bool isOperandBefore(const Tok &t, const std::string &op) {
        switch (t.type) {
            case TokType::Number:
            case TokType::Text:
                return true;
            case TokType::Word:
                return !isPreserveWord(t.text);
            case TokType::Op:
                if (t.text == "]")
                    return true;
                if (t.text == ")")
                    return op == "/" || op == "%"; // `(int)-1` stays untouched
                return false;
            default:
                return false;
        }
    }

    static bool endsWithContinuation(const Tok &t) {
        return t.type == TokType::Op
               && oneOf(t.text, {
                            "&&", "||", "+", "-", "*", "/", "%", "=", "+=", "-=", "*=",
                            "/=", "%=", "|=", "&=", "^=", "==", "!=", "<<", "?", "|", ":="
                        });
    }

    static bool startsWithContinuation(const Tok &t) {
        return t.type == TokType::Op && oneOf(t.text, {"&&", "||", "?"});
    }

    static bool isLabelLine(const std::string &firstWord, const Tok &last, const Options &opt) {
        if (!isOp(last, ":"))
            return false;
        if (oneOf(firstWord, {"public", "private", "protected"}))
            return true;
        return !opt.indentCaseLabels && oneOf(firstWord, {"case", "default"});
    }

    // ------------------------------------------------------------------
    // Bracket bookkeeping
    // ------------------------------------------------------------------

    // One indent level per *line* that left brackets open, so `foo(bar({` is one level.
    static int levelOf(const std::vector<Bracket> &stack) {
        int n = 0;
        auto last = static_cast<std::size_t>(-1);
        for (const Bracket &b: stack) {
            if (b.line != last) {
                ++n;
                last = b.line;
            }
        }
        return n;
    }

    static void trackBrackets(const std::vector<Tok> &toks,
                              std::size_t from,
                              State &st,
                              std::size_t idx) {
        for (std::size_t k = from; k < toks.size(); ++k) {
            const Tok &t = toks[k];
            if (t.type != TokType::Op || t.text.size() != 1)
                continue;

            const char c = t.text[0];
            if (c == '(' || c == '[' || c == '{')
                st.stack.push_back({c, idx});
            else if ((c == ')' || c == ']' || c == '}') && !st.stack.empty())
                st.stack.pop_back();
        }
    }

    // ------------------------------------------------------------------
    // Token spacing
    // ------------------------------------------------------------------

    static bool spaceBetween(const std::vector<Tok> &t, std::size_t k, const Options &opt) {
        const Tok &prev = t[k - 1];
        const Tok &cur = t[k];
        const Tok *next = k + 1 < t.size() ? &t[k + 1] : nullptr;

        const bool keep = cur.spaceBefore;
        const bool prevOp = prev.type == TokType::Op;
        const bool curOp = cur.type == TokType::Op;
        const std::string &p = prev.text;
        const std::string &c = cur.text;

        // operator==, operator()
        if (prev.type == TokType::Word && p == "operator" && curOp)
            return false;
        if (k >= 2 && t[k - 2].type == TokType::Word && t[k - 2].text == "operator" && prevOp)
            return false;

        if (prevOp && (p == "(" || p == "["))
            return false;
        if (curOp && (c == ")" || c == "]" || c == "," || c == ";"))
            return false;
        if (prevOp && (p == "," || p == ";"))
            return true;

        if (curOp && c == "(" && prev.type == TokType::Word) {
            if (oneOf(p, {"if", "for", "while", "switch", "catch", "foreach"}))
                return true;
            if (isPreserveWord(p))
                return keep;
            return false; // foo (x) -> foo(x)
        }

        if (curOp && c == "{") {
            if (prevOp && p == ")")
                return true;
            if (prev.type == TokType::Word && oneOf(p, {"else", "do", "try"}))
                return true;
        }

        if (curOp && isSpacedOp(c))
            return true;
        if (prevOp && isSpacedOp(p))
            return true;

        if (opt.spaceArithmetic) {
            // Only normalise when the author was symmetric (a-b / a - b); `foo -1` is left alone.
            if (curOp && isArith(c) && next && isOperandBefore(prev, c)
                && cur.spaceBefore == next->spaceBefore)
                return true;

            if (prevOp && isArith(p) && k >= 2 && isOperandBefore(t[k - 2], p)
                && prev.spaceBefore == cur.spaceBefore)
                return true;
        }

        return keep;
    }

    static std::string joinTokens(const std::vector<Tok> &toks, const Options &opt) {
        std::string out;
        for (std::size_t k = 0; k < toks.size(); ++k) {
            if (k > 0 && spaceBetween(toks, k, opt))
                out.push_back(' ');
            out += toks[k].text;
        }
        return out;
    }

    // ------------------------------------------------------------------
    // Per-line analysis
    // ------------------------------------------------------------------

    static Line processLine(
        const std::string &raw, std::size_t idx, State &st, const Options &opt, bool cppLike) {
        Line line;
        const std::string trimmed = trim(raw);

        // Continuation of a multi-line #define: leave untouched.
        if (st.inMacro) {
            line.kind = Kind::Verbatim;
            line.text = rtrim(raw);
            st.inMacro = !trimmed.empty() && trimmed.back() == '\\';
            return line;
        }

        if (trimmed.empty())
            return line; // Blank

        const bool startsInComment = st.inBlock;

        // Preprocessor directives live at column 0.
        if (!startsInComment && cppLike && trimmed.front() == '#') {
            line.kind = Kind::Verbatim;
            line.text = trimmed;
            st.inMacro = trimmed.back() == '\\';
            return line;
        }

        std::vector<Tok> toks = lex(trimmed, st.inBlock);

        // Inside a block comment: re-align ` * ...` lines, keep everything else as written.
        if (startsInComment) {
            trackBrackets(toks, 0, st, idx);

            if (toks.size() == 1 && trimmed.front() == '*') {
                line.kind = Kind::CommentOnly;
                line.level = st.commentLevel;
                line.comment = " " + trimmed;
            } else {
                line.kind = Kind::Verbatim;
                line.text = rtrim(raw);
            }
            return line;
        }

        // Detach a trailing comment.
        std::string trailing;
        if (toks.back().type == TokType::Comment) {
            trailing = toks.back().text;
            toks.pop_back();
            if (opt.normalizeCommentSpacing)
                trailing = tidyLineComment(trailing);
        }

        // Comment-only line.
        if (toks.empty()) {
            line.kind = Kind::CommentOnly;
            line.comment = trailing;
            line.level = std::max(0, levelOf(st.stack) + st.pendingBody);
            if (st.inBlock)
                st.commentLevel = line.level;
            return line;
        }

        // Leading closers are popped before computing this line's indentation.
        std::size_t lead = 0;
        while (lead < toks.size() && isCloser(toks[lead]))
            ++lead;
        for (std::size_t k = 0; k < lead && !st.stack.empty(); ++k)
            st.stack.pop_back();

        const std::size_t depthAfterLead = st.stack.size();
        const int level = levelOf(st.stack);
        const bool topIsBraceBefore = st.stack.empty() || st.stack.back().ch == '{';

        const Tok *first = lead < toks.size() ? &toks[lead] : nullptr;
        const std::string firstWord = (first && first->type == TokType::Word)
                                          ? first->text
                                          : std::string();

        int extra = 0;
        if (lead == 0 && !isOp(toks[0], "{")) {
            extra += st.pendingBody;
            if (opt.continuationIndent && topIsBraceBefore
                && (st.contNext || startsWithContinuation(toks[0])))
                extra += 1;
        }

        const int outdent = (level > 0 && isLabelLine(firstWord, toks.back(), opt)) ? 1 : 0;
        line.level = std::max(0, level + extra - outdent);

        trackBrackets(toks, lead, st, idx);

        // Braceless control-statement bodies: `if (x)` / `else` followed by one statement.
        if (st.headerDepth < 0 && isControlWord(firstWord))
            st.headerDepth = static_cast<int>(depthAfterLead);

        bool becameHeader = false;
        if (st.headerDepth >= 0) {
            const int depth = static_cast<int>(st.stack.size());
            if (depth > st.headerDepth) {
                if (st.stack.back().ch == '{')
                    st.headerDepth = -1; // a block opened, braces carry the indent
            } else {
                const Tok &last = toks.back();
                becameHeader = depth == st.headerDepth
                               && (isOp(last, ")")
                                   || (last.type == TokType::Word
                                       && (last.text == "else" || last.text == "do")));
                st.headerDepth = -1;
            }
        }

        if (becameHeader)
            ++st.pendingBody;
        else if (!st.stack.empty() && st.stack.back().ch != '{') {
        }
        // unclosed ( or [ : the statement continues, keep pending depth
        else
            st.pendingBody = 0;

        const bool topIsBraceAfter = st.stack.empty() || st.stack.back().ch == '{';
        st.contNext = opt.continuationIndent && topIsBraceAfter && !becameHeader
                      && endsWithContinuation(toks.back());

        if (st.inBlock)
            st.commentLevel = line.level;

        line.kind = Kind::Code;
        line.comment = trailing;
        line.code = opt.normalizeSpacing
                        ? joinTokens(toks, opt)
                        : trimmed.substr(toks.front().begin, toks.back().end - toks.front().begin);
        return line;
    }

    // ------------------------------------------------------------------
    // Trailing-comment alignment
    // ------------------------------------------------------------------

    static bool hasTrailing(const Line &l) { return l.kind == Kind::Code && !l.comment.empty(); }

    static int codeWidth(const Line &l, const Options &opt) {
        return l.level * std::max(1, opt.indentWidth) + displayWidth(l.code);
    }

    static void alignComments(std::vector<Line> &lines, const Options &opt) {
        std::size_t i = 0;
        while (i < lines.size()) {
            if (!hasTrailing(lines[i])) {
                ++i;
                continue;
            }

            std::size_t j = i;
            while (j < lines.size() && hasTrailing(lines[j]))
                ++j;

            if (j - i >= 2) {
                int target = 0;
                for (std::size_t k = i; k < j; ++k) {
                    const int w = codeWidth(lines[k], opt);
                    if (w <= opt.maxAlignColumn)
                        target = std::max(target, w);
                }
                target += opt.commentGap;

                for (std::size_t k = i; k < j; ++k)
                    lines[k].commentColumn = std::max(target,
                                                      codeWidth(lines[k], opt) + opt.commentGap);
            }

            i = j;
        }
    }

    // ------------------------------------------------------------------
    // Output
    // ------------------------------------------------------------------

    static std::string render(const std::vector<Line> &lines, const Options &opt) {
        std::string out;
        int pendingBlank = 0;
        const Line *prev = nullptr;

        for (const Line &line: lines) {
            if (line.kind == Kind::Blank) {
                ++pendingBlank;
                continue;
            }

            if (prev && pendingBlank > 0) {
                int allowed = std::min(pendingBlank, std::max(0, opt.maxBlankLines));

                if (opt.trimBlockEdges) {
                    const bool afterOpen = prev->kind == Kind::Code && !prev->code.empty()
                                           && prev->code.back() == '{';
                    const bool beforeClose = line.kind == Kind::Code && !line.code.empty()
                                             && line.code.front() == '}';
                    if (afterOpen || beforeClose)
                        allowed = 0;
                }

                out.append(static_cast<std::size_t>(allowed), '\n');
            }

            pendingBlank = 0;
            prev = &line;

            switch (line.kind) {
                case Kind::Verbatim:
                    out += line.text;
                    break;

                case Kind::CommentOnly:
                    out += indentString(line.level, opt);
                    out += line.comment;
                    break;

                case Kind::Code: {
                    out += indentString(line.level, opt);
                    out += line.code;

                    if (!line.comment.empty()) {
                        const int pad = std::max(opt.commentGap,
                                                 line.commentColumn - codeWidth(line, opt));
                        out.append(static_cast<std::size_t>(pad), ' ');
                        out += line.comment;
                    }
                    break;
                }

                case Kind::Blank:
                    break;
            }

            out.push_back('\n');
        }

        if (!opt.ensureFinalNewline && !out.empty() && out.back() == '\n')
            out.pop_back();

        return out;
    }
};
