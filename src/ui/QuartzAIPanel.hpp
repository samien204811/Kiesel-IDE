#pragma once

#include "AppState.hpp"
#include "ai/OllamaClient.hpp"
#include "ai/QuartzAIAssistant.hpp"
#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// Layout: toolbar, then conversation (scrolls), then composer pinned at the bottom.
// Colours and rounding are inherited from ConsolePanel's theme.
class QuartzAIPanel {
public:
    static void render(const AppState &state, const std::string &editorText,
                       const std::string &selectedText) {
        static bool discovered = false;
        if (!discovered) {
            discovered = true;
            refreshModels();
        }

        const auto snapshot = kiesel::ai::QuartzAIAssistant::snapshot();

        renderToolbar(state, selectedText);

        const float composerH = ImGui::GetTextLineHeight() * 3.0f + 16.0f
                                + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 3.0f;
        const float chatH = std::max(60.0f, ImGui::GetContentRegionAvail().y - composerH);

        renderConversation(state, editorText, selectedText, snapshot, chatH);
        renderComposer(state, editorText, selectedText, snapshot.running, snapshot.status);
    }

    static void shutdown() {
        kiesel::ai::QuartzAIAssistant::shutdown();
        if (discovery().worker.joinable()) discovery().worker.join();
    }

private:
    struct Discovery {
        std::mutex mutex;
        std::thread worker;
        bool loading = false;
        std::vector<std::string> names;
        std::string error;
    };

    static Discovery &discovery() {
        static Discovery instance;
        return instance;
    }

    static inline char question_[4096] = {};
    static inline char model_[128] = "qwen3.5:4b";
    static inline std::string asked_; // question the current answer belongs to
    static inline bool focusInput_ = false;
    static inline bool jumpToEnd_ = false;
    static inline float shown_ = 0.0f; // bytes of the answer revealed so far
    static inline bool typing_ = false;
    static inline ImVec2 caret_{0.0f, 0.0f};

    static ImVec4 accent() { return {0.26f, 0.59f, 0.98f, 1.0f}; }
    static ImVec4 caution() { return {0.93f, 0.68f, 0.30f, 1.0f}; }
    static ImVec4 danger() { return {0.93f, 0.38f, 0.40f, 1.0f}; }

    // ---------------- Models ----------------
    static void refreshModels() {
        auto &d = discovery();
        {
            std::lock_guard<std::mutex> lock(d.mutex);
            if (d.loading) return;
        }
        if (d.worker.joinable()) d.worker.join();
        {
            std::lock_guard<std::mutex> lock(d.mutex);
            d.loading = true;
            d.error.clear();
        }

        d.worker = std::thread([] {
            std::vector<std::string> names;
            std::string error;
            try {
                auto result = kiesel::ai::OllamaClient().listModels();
                if (result.success)
                    for (const auto &m: result.models) names.push_back(m.name);
                else
                    error = result.error;
            } catch (const std::exception &e) {
                error = e.what();
            } catch (...) {
                error = "Unknown error while contacting Ollama.";
            }

            auto &out = discovery();
            std::lock_guard<std::mutex> lock(out.mutex);
            out.names = std::move(names);
            out.error = std::move(error);
            out.loading = false;
        });
    }

    static void renderModelPicker() {
        bool loading;
        std::vector<std::string> names;
        std::string error;
        {
            auto &d = discovery();
            std::lock_guard<std::mutex> lock(d.mutex);
            loading = d.loading;
            names = d.names;
            error = d.error;
        }

        // If the configured model isn't installed, fall back to one that is
        if (!names.empty() && std::find(names.begin(), names.end(), model_) == names.end())
            std::snprintf(model_, sizeof(model_), "%s", names.front().c_str());

        ImGui::SetNextItemWidth(200.0f);
        if (names.empty()) {
            ImGui::InputTextWithHint("##Model", "Model name", model_, sizeof(model_));
        } else if (ImGui::BeginCombo("##Model", model_)) {
            for (const auto &name: names)
                if (ImGui::Selectable(name.c_str(), name == model_))
                    std::snprintf(model_, sizeof(model_), "%s", name.c_str());
            ImGui::EndCombo();
        }

        ImGui::SameLine();
        ImGui::BeginDisabled(loading);
        if (ImGui::Button(loading ? "Loading...###refresh" : "Refresh###refresh")) refreshModels();
        ImGui::EndDisabled();
        if (!error.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", error.c_str());
    }

    // ---------------- Toolbar ----------------
    static void renderToolbar(const AppState &state, const std::string &selectedText) {
        ImGui::AlignTextToFramePadding();
        if (state.hasActiveQrz()) {
            ImGui::TextUnformatted(state.currentFile.filename().string().c_str());
            ImGui::SameLine();
            if (selectedText.empty()) {
                ImGui::TextDisabled("whole file");
            } else {
                const auto lines = std::count(selectedText.begin(), selectedText.end(), '\n')
                                   + (selectedText.back() == '\n' ? 0 : 1);
                ImGui::TextColored(accent(), "selection, %d line%s", static_cast<int>(lines),
                                   lines == 1 ? "" : "s");
            }
        } else {
            ImGui::TextColored(caution(), "Open a .qrz file to ask about it");
        }

        // Right-align the picker, or wrap it when the panel is narrow
        const float pickerW = 200.0f + ImGui::CalcTextSize("Loading...").x + 32.0f;
        ImGui::SameLine();
        if (ImGui::GetContentRegionAvail().x >= pickerW)
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - pickerW);
        else
            ImGui::NewLine();
        renderModelPicker();
        ImGui::Separator();
    }

    // ---------------- Asking ----------------
    static bool canAsk(const AppState &state, const std::string &editorText, bool running) {
        return !running && state.hasActiveQrz() && !editorText.empty() && model_[0] != '\0';
    }

    static void ask(const std::string &question, const std::string &editorText,
                    const std::string &selectedText) {
#ifdef KIESEL_PROJECT_ROOT
        const std::filesystem::path root = KIESEL_PROJECT_ROOT;
#else
        const std::filesystem::path root = std::filesystem::current_path();
#endif
        asked_ = question;
        jumpToEnd_ = true;
        shown_ = 0.0f;
        kiesel::ai::QuartzAIAssistant::start(root, model_, asked_,
                                             selectedText.empty() ? editorText : selectedText);
    }

    // ---------------- Conversation ----------------
    static void wrapped(std::string_view s) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(s.data(), s.data() + s.size());
        ImGui::PopTextWrapPos();
    }

    static void codeBlock(const std::string &code, int id) {
        ImGui::PushID(id);
        if (ImGui::SmallButton("Copy code")) ImGui::SetClipboardText(code.c_str());

        const auto lines = std::count(code.begin(), code.end(), '\n');
        const float h = std::max<float>(1.0f, static_cast<float>(lines)) * ImGui::GetTextLineHeight()
                        + ImGui::GetStyle().WindowPadding.y * 2.0f + ImGui::GetStyle().ScrollbarSize;
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.22f));
        ImGui::BeginChild("##code", ImVec2(0.0f, h), true, ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::TextUnformatted(code.c_str());
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopID();
    }

    // ---------------- Markdown ----------------
    static void pushHeading(float scale) {
#if IMGUI_VERSION_NUM >= 19200
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * scale);
#else
        ImGui::SetWindowFontScale(scale);
#endif
    }

    static void popHeading() {
#if IMGUI_VERSION_NUM >= 19200
        ImGui::PopFont();
#else
        ImGui::SetWindowFontScale(1.0f);
#endif
    }

    // Word-wrapped text with **bold** and `code` drawn inline
    static void rich(std::string_view s, bool strong = false) {
        const float width = std::max(20.0f, ImGui::GetContentRegionAvail().x);
        const float lineH = ImGui::GetTextLineHeight() + 4.0f;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImU32 normal = ImGui::GetColorU32(ImGuiCol_Text);
        const ImU32 codeText = ImGui::GetColorU32(ImVec4(0.62f, 0.80f, 1.0f, 1.0f));
        const ImU32 codeBg = ImGui::GetColorU32(ImVec4(0.26f, 0.59f, 0.98f, 0.16f));

        float x = 0.0f, y = 0.0f;
        bool bold = false, code = false;
        for (std::size_t i = 0; i < s.size();) {
            if (s[i] == '`') {
                code = !code;
                ++i;
                continue;
            }
            if (!code && s.compare(i, 2, "**") == 0 && (bold || s.find("**", i + 2) != std::string_view::npos)) {
                bold = !bold;
                i += 2;
                continue;
            }

            // Next token: one space, or a run up to a space or marker
            std::size_t end = i + 1;
            if (s[i] != ' ')
                while (end < s.size() && s[end] != ' ' && s[end] != '`' && (code || s.compare(end, 2, "**") != 0))
                    ++end;

            float w = ImGui::CalcTextSize(s.data() + i, s.data() + end).x;
            if (x > 0.0f && x + w > width) {
                x = 0.0f;
                y += lineH;
                if (s[i] == ' ') {
                    i = end;
                    continue;
                }
            }
            // A word wider than the line is split between characters
            while (w > width && end - i > 1) {
                do --end; while (end > i + 1 && (static_cast<unsigned char>(s[end]) & 0xC0) == 0x80);
                w = ImGui::CalcTextSize(s.data() + i, s.data() + end).x;
            }

            const ImVec2 at(origin.x + x, origin.y + y);
            if (code)
                dl->AddRectFilled(ImVec2(at.x, at.y - 1.0f), ImVec2(at.x + w, at.y + lineH - 3.0f), codeBg, 3.0f);
            dl->AddText(at, code ? codeText : normal, s.data() + i, s.data() + end);
            if (bold || strong) // second pass thickens the glyphs; no bold font needed
                dl->AddText(ImVec2(at.x + 0.7f, at.y), code ? codeText : normal, s.data() + i, s.data() + end);
            x += w;
            i = end;
        }
        caret_ = ImVec2(origin.x + x + 2.0f, origin.y + y);
        ImGui::Dummy(ImVec2(width, y + lineH - ImGui::GetStyle().ItemSpacing.y * 0.5f));
    }

    static std::string_view trim(std::string_view s) {
        const auto a = s.find_first_not_of(" \t\r");
        if (a == std::string_view::npos) return {};
        return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
    }

    static std::vector<std::string> cells(std::string_view row) {
        row = trim(row);
        if (!row.empty() && row.front() == '|') row.remove_prefix(1);
        if (!row.empty() && row.back() == '|') row.remove_suffix(1);

        std::vector<std::string> out(1);
        bool code = false;
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (row[i] == '\\' && i + 1 < row.size() && row[i + 1] == '|') out.back() += row[++i];
            else if (row[i] == '|' && !code) out.emplace_back();
            else {
                if (row[i] == '`') code = !code;
                out.back() += row[i];
            }
        }
        for (auto &cell: out) cell = std::string(trim(cell));
        return out;
    }

    static bool isDivider(std::string_view s) {
        s = trim(s);
        return !s.empty() && s.front() == '|' && s.find('-') != std::string_view::npos &&
               s.find_first_not_of("|-: ") == std::string_view::npos;
    }

    static void table(const std::vector<std::vector<std::string> > &rows, int id) {
        const int columns = static_cast<int>(std::min<std::size_t>(rows.front().size(), 32));
        ImGui::PushID(id);
        ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, ImVec4(1.0f, 1.0f, 1.0f, 0.035f));
        if (ImGui::BeginTable("##md", columns, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                                               ImGuiTableFlags_SizingStretchProp)) {
            for (int c = 0; c < columns; ++c) {
                std::size_t longest = 4;
                for (const auto &row: rows)
                    if (c < static_cast<int>(row.size())) longest = std::max(longest, row[c].size());
                ImGui::PushID(c);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch,
                                        static_cast<float>(std::min<std::size_t>(longest, 40)));
                ImGui::PopID();
            }
            for (std::size_t r = 0; r < rows.size(); ++r) {
                ImGui::TableNextRow();
                if (r == 0)
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                           ImGui::GetColorU32(ImGuiCol_TableHeaderBg));
                for (int c = 0; c < columns; ++c) {
                    ImGui::TableSetColumnIndex(c);
                    if (c < static_cast<int>(rows[r].size())) rich(rows[r][c], r == 0);
                }
            }
            ImGui::EndTable();
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
    }

    static void markdown(std::string_view text) {
        std::vector<std::string_view> lines;
        for (std::size_t pos = 0; pos < text.size();) {
            std::size_t end = text.find('\n', pos);
            if (end == std::string_view::npos) end = text.size();
            lines.push_back(text.substr(pos, end - pos));
            pos = end + 1;
        }

        bool inCode = false;
        std::string code;
        int blocks = 0;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const std::string_view body = trim(lines[i]);

            if (body.substr(0, 3) == "```") {
                if (inCode) codeBlock(code, blocks++);
                code.clear();
                inCode = !inCode;
                continue;
            }
            if (inCode) {
                code.append(lines[i]).push_back('\n');
                continue;
            }
            if (body.empty()) {
                ImGui::Spacing();
                continue;
            }

            if (body.front() == '|') {
                if (i + 1 < lines.size() && isDivider(lines[i + 1])) {
                    std::vector<std::vector<std::string> > rows{cells(body)};
                    for (i += 2; i < lines.size() && !trim(lines[i]).empty() && trim(lines[i]).front() == '|'; ++i)
                        rows.push_back(cells(lines[i]));
                    --i;
                    table(rows, 1000 + blocks++);
                    continue;
                }
                if (i + 1 == lines.size() && typing_) continue; // header still arriving
            }

            const std::size_t hashes = body.find_first_not_of('#');
            if (body.front() == '#' && (hashes == std::string_view::npos || body[hashes] == ' ')) {
                if (hashes == std::string_view::npos) continue;
                ImGui::Spacing();
                pushHeading(hashes == 1 ? 1.4f : hashes == 2 ? 1.25f : 1.1f);
                ImGui::PushStyleColor(ImGuiCol_Text, accent());
                rich(trim(body.substr(hashes)), true);
                ImGui::PopStyleColor();
                popHeading();
                if (hashes <= 2) ImGui::Separator();
                continue;
            }
            if (body == "---" || body == "***" || body == "___") {
                ImGui::Separator();
                continue;
            }

            const float nest = static_cast<float>(lines[i].find_first_not_of(" \t")) * 6.0f;
            if (nest > 0.0f) ImGui::Indent(nest);

            const std::size_t digits = body.find_first_not_of("0123456789");
            if (body.substr(0, 2) == "- " || body.substr(0, 2) == "* ") {
                ImGui::Bullet();
                rich(body.substr(2));
            } else if (digits != 0 && digits != std::string_view::npos && body.substr(digits, 2) == ". ") {
                ImGui::TextUnformatted(body.data(), body.data() + digits + 1);
                ImGui::SameLine();
                rich(body.substr(digits + 2));
            } else if (body.front() == '>') {
                ImGui::Indent(12.0f);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                rich(trim(body.substr(1)));
                ImGui::PopStyleColor();
                ImGui::Unindent(12.0f);
            } else {
                rich(body);
            }

            if (nest > 0.0f) ImGui::Unindent(nest);
        }
        if (inCode) {
            codeBlock(code, blocks); // still streaming
            caret_ = ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2.0f);
        }
    }

    // ---------------- Live typing ----------------
    static std::string_view reveal(const std::string &answer) {
        if (shown_ > static_cast<float>(answer.size())) shown_ = 0.0f;
        const float backlog = static_cast<float>(answer.size()) - shown_;
        // Steady pace, faster when far behind so it never drags
        shown_ += std::min(backlog, std::max(60.0f, backlog * 2.0f) * ImGui::GetIO().DeltaTime);

        std::size_t n = static_cast<std::size_t>(shown_);
        while (n < answer.size() && (static_cast<unsigned char>(answer[n]) & 0xC0) == 0x80) ++n;
        typing_ = n < answer.size();
        return std::string_view(answer).substr(0, n);
    }

    template<class Passages>
    static void sources(const Passages &passages) {
        if (passages.empty()) return;
        ImGui::Spacing();
        char header[48];
        std::snprintf(header, sizeof(header), "Lecture sources (%d)###sources",
                      static_cast<int>(passages.size()));
        if (!ImGui::CollapsingHeader(header)) return;

        for (std::size_t i = 0; i < passages.size(); ++i) {
            const auto &p = passages[i];
            std::string label = p.source + (p.pageStart == p.pageEnd ? ", page " : ", pages ")
                                + std::to_string(p.pageStart);
            if (p.pageStart != p.pageEnd) label += "-" + std::to_string(p.pageEnd);

            ImGui::PushID(static_cast<int>(i));
            if (ImGui::TreeNode("##passage", "%s", label.c_str())) {
                wrapped(p.content);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

    template<class Snapshot>
    static void renderConversation(const AppState &state, const std::string &editorText,
                                   const std::string &selectedText, const Snapshot &snapshot,
                                   float height) {
        ImGui::BeginChild("##Chat", ImVec2(0.0f, height), false);
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f;

        if (asked_.empty() && snapshot.answer.empty() && snapshot.error.empty() && !snapshot.running) {
            ImGui::Spacing();
            wrapped("Ask about your code or the Quartz lectures. The assistant only reads; "
                "it never edits your file.");
            ImGui::Spacing();

            static const char *const starters[] = {
                "Explain what this code does",
                "Find mistakes in this code",
                "Which Quartz rules apply here?"
            };
            ImGui::BeginDisabled(!canAsk(state, editorText, false));
            for (const char *starter: starters)
                if (ImGui::Button(starter)) ask(starter, editorText, selectedText);
            ImGui::EndDisabled();
        } else {
            if (!asked_.empty()) {
                ImGui::TextColored(accent(), "You");
                wrapped(asked_);
                ImGui::Spacing();
                ImGui::Spacing();
            }

            ImGui::TextColored(accent(), "Quartz AI");
            if (!snapshot.answer.empty()) {
                ImGui::SameLine();
                if (ImGui::SmallButton("Copy answer")) ImGui::SetClipboardText(snapshot.answer.c_str());
                const std::string_view visible = reveal(snapshot.answer);
                markdown(visible);
                if ((typing_ || snapshot.running) && std::fmod(ImGui::GetTime(), 0.9) < 0.55)
                    ImGui::GetWindowDrawList()->AddRectFilled(
                        caret_, ImVec2(caret_.x + 7.0f, caret_.y + ImGui::GetTextLineHeight()),
                        ImGui::GetColorU32(accent()), 1.0f);
            } else {
                typing_ = false;
            }
            if (snapshot.running && snapshot.answer.empty()) {
                static const char *const dots[] = {".", "..", "..."};
                ImGui::TextDisabled("%s%s",
                                    snapshot.status.empty() ? "Thinking" : snapshot.status.c_str(),
                                    dots[static_cast<int>(ImGui::GetTime() * 3.0) % 3]);
            }
            if (!snapshot.error.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, danger());
                wrapped(snapshot.error);
                ImGui::PopStyleColor();
                if (!asked_.empty() && canAsk(state, editorText, snapshot.running)
                    && ImGui::Button("Try again"))
                    ask(std::string(asked_), editorText, selectedText);
            }
            if (!typing_) sources(snapshot.passages);
        }

        // Follow the answer unless the reader has scrolled up
        if (jumpToEnd_ || ((snapshot.running || typing_) && atBottom)) ImGui::SetScrollHereY(1.0f);
        jumpToEnd_ = false;
        ImGui::EndChild();
    }

    // ---------------- Composer ----------------
    static void renderComposer(const AppState &state, const std::string &editorText,
                               const std::string &selectedText, bool running,
                               const std::string &status) {
        ImGui::Separator();
        if (focusInput_) {
            ImGui::SetKeyboardFocusHere();
            focusInput_ = false;
        }
        const bool entered = ImGui::InputTextMultiline(
            "##Question", question_, sizeof(question_),
            ImVec2(-1.0f, ImGui::GetTextLineHeight() * 3.0f + 16.0f),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CtrlEnterForNewLine);

        const bool hasText = std::strspn(question_, " \t\r\n") != std::strlen(question_);
        const bool ready = hasText && canAsk(state, editorText, running);

        bool send = false;
        if (running) {
            if (ImGui::Button("Stop", ImVec2(90.0f, 0.0f))) kiesel::ai::QuartzAIAssistant::cancel();
        } else {
            ImGui::BeginDisabled(!ready);
            send = ImGui::Button("Send", ImVec2(90.0f, 0.0f));
            ImGui::EndDisabled();
        }

        ImGui::SameLine();
        if (!running && !status.empty())
            ImGui::TextDisabled("%s", status.c_str());
        else
            ImGui::TextDisabled("Enter to send, Ctrl+Enter for a new line");

        if ((send || entered) && ready) {
            ask(question_, editorText, selectedText);
            question_[0] = '\0';
            focusInput_ = true;
        }
    }
};
