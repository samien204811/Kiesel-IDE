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
#include <utility>
#include <vector>

// Royal blue and dark theme: deep navy surfaces, crisp ice-white type, and a royal blue accent.
// The panel styles itself and leaves the host theme alone.
class QuartzAIPanel {
public:
    // Optional: a serif (e.g. Source Serif 4) for the title and headings
    static void setDisplayFont(ImFont *font) { displayFont_ = font; }

    static void render(const AppState &state, const std::string &editorText,
                       const std::string &selectedText) {
        static bool discovered = false;
        if (!discovered) {
            discovered = true;
            refreshModels();
        }
        const auto snapshot = kiesel::ai::QuartzAIAssistant::snapshot();

        pushTheme();
        ImGui::BeginChild("##quartz", ImVec2(0.0f, 0.0f), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 p = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), col(bg()), 10.0f);

        renderToolbar(state, snapshot.running);
        const float chatH = std::max(60.0f, ImGui::GetContentRegionAvail().y - composerHeight()
                                            - ImGui::GetStyle().ItemSpacing.y * 2.0f - kPad);
        inset();
        renderConversation(state, editorText, selectedText, snapshot, chatH);
        inset();
        renderComposer(state, editorText, selectedText, snapshot.running, snapshot.status);

        ImGui::EndChild();
        popTheme();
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

    static constexpr float kPad = 16.0f;
    static inline ImFont *displayFont_ = nullptr;
    static inline bool composerActive_ = false;
    static inline int copiedId_ = -1;
    static inline double copiedAt_ = -10.0;

    // ---------------- Theme ----------------
    static ImVec4 hex(unsigned v, float a = 1.0f) {
        return {((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f, a};
    }

    static ImVec4 bg() { return hex(0x0B101B); }
    static ImVec4 surface() { return hex(0x11192B); }
    static ImVec4 raised() { return hex(0x18243D); }
    static ImVec4 edge() { return hex(0x26385C); }
    static ImVec4 ink() { return hex(0xE8EEF8); }
    static ImVec4 muted() { return hex(0x8899B8); }
    static ImVec4 accent() { return hex(0x3B82F6); }
    static ImVec4 caution() { return hex(0xE8995A); }
    static ImVec4 danger() { return hex(0xE57F76); }

    static ImU32 col(ImVec4 c, float a = 1.0f) {
        c.w *= a;
        return ImGui::GetColorU32(c);
    }

    static void pushTheme() {
        const std::pair<ImGuiCol, ImVec4> colors[] = {
            {ImGuiCol_Text, ink()}, {ImGuiCol_TextDisabled, muted()},
            {ImGuiCol_ChildBg, hex(0, 0.0f)}, {ImGuiCol_PopupBg, surface()},
            {ImGuiCol_Border, edge()}, {ImGuiCol_Separator, edge()},
            {ImGuiCol_FrameBg, surface()}, {ImGuiCol_FrameBgHovered, raised()},
            {ImGuiCol_FrameBgActive, raised()}, {ImGuiCol_Button, surface()},
            {ImGuiCol_ButtonHovered, raised()}, {ImGuiCol_ButtonActive, edge()},
            {ImGuiCol_Header, surface()}, {ImGuiCol_HeaderHovered, raised()},
            {ImGuiCol_HeaderActive, edge()}, {ImGuiCol_ScrollbarBg, hex(0, 0.0f)},
            {ImGuiCol_ScrollbarGrab, edge()}, {ImGuiCol_ScrollbarGrabHovered, muted()},
            {ImGuiCol_TableHeaderBg, raised()}, {ImGuiCol_TableBorderStrong, edge()},
            {ImGuiCol_TableBorderLight, edge()}, {ImGuiCol_TextSelectedBg, hex(0x3B82F6, 0.30f)}
        };
        for (const auto &c: colors) ImGui::PushStyleColor(c.first, c.second);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 9.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 6.0f));
    }

    static void popTheme() {
        ImGui::PopStyleVar(5);
        ImGui::PopStyleColor(22);
    }

    static void inset() { ImGui::SetCursorPosX(kPad); }
    static float innerWidth() { return ImGui::GetWindowWidth() - kPad * 2.0f; }

    // Small outlined button that confirms with "Copied"
    static void copyButton(const char *label, const std::string &value, int id) {
        const bool done = copiedId_ == id && ImGui::GetTime() - copiedAt_ < 1.4;
        ImGui::PushStyleColor(ImGuiCol_Text, done ? accent() : muted());
        ImGui::PushID(id);
        if (ImGui::SmallButton(done ? "Copied###copy" : (std::string(label) + "###copy").c_str())) {
            ImGui::SetClipboardText(value.c_str());
            copiedId_ = id;
            copiedAt_ = ImGui::GetTime();
        }
        ImGui::PopID();
        ImGui::PopStyleColor();
    }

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

    // ---------------- Header ----------------
    static void renderToolbar(const AppState &state, bool /*running*/) {
        ImGui::Dummy(ImVec2(0.0f, kPad * 0.5f));
        inset();
        ImGui::BeginGroup();
        pushHeading(1.25f);
        ImGui::TextUnformatted("Quartz AI");
        popHeading();
        if (state.hasActiveQrz())
            ImGui::TextDisabled("%s", state.currentFile.filename().string().c_str());
        else
            ImGui::TextColored(caution(), "Open a .qrz file to ask");
        ImGui::EndGroup();

        // Picker sits right of the title, or drops below when narrow
        const float pickerW = 200.0f + ImGui::CalcTextSize("Loading...").x + 32.0f;
        ImGui::SameLine();
        if (ImGui::GetWindowWidth() - ImGui::GetCursorPosX() - kPad >= pickerW)
            ImGui::SetCursorPosX(ImGui::GetWindowWidth() - kPad - pickerW + 8.0f);
        else {
            ImGui::NewLine();
            inset();
        }
        renderModelPicker();

        ImGui::Dummy(ImVec2(0.0f, 4.0f));
        const ImVec2 l = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(ImGui::GetWindowPos().x, l.y),
                                            ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), l.y),
                                            col(edge()));
        ImGui::Dummy(ImVec2(0.0f, 4.0f));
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
        const int lines = std::max(1, static_cast<int>(std::count(code.begin(), code.end(), '\n')));
        const float h = lines * ImGui::GetTextLineHeight() + 24.0f + ImGui::GetStyle().ScrollbarSize;

        ImGui::TextDisabled("Quartz");
        ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 76.0f);
        copyButton("Copy code", code, 100 + id);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, hex(0x070B13));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 12.0f));
        ImGui::BeginChild("##code", ImVec2(0.0f, h), true, ImGuiWindowFlags_HorizontalScrollbar);
        std::string numbers;
        for (int n = 1; n <= lines; ++n) numbers += std::to_string(n) + "\n";
        ImGui::PushStyleColor(ImGuiCol_Text, hex(0x8899B8, 0.55f));
        ImGui::TextUnformatted(numbers.c_str());
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::TextUnformatted(code.c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::PopID();
    }

    // ---------------- Markdown ----------------
    static void pushHeading(float scale) {
#if IMGUI_VERSION_NUM >= 19200
        ImGui::PushFont(displayFont_, ImGui::GetStyle().FontSizeBase * scale);
#else
        ImGui::PushFont(displayFont_ ? displayFont_ : ImGui::GetFont());
        ImGui::SetWindowFontScale(scale);
#endif
    }

    static void popHeading() {
#if IMGUI_VERSION_NUM < 19200
        ImGui::SetWindowFontScale(1.0f);
#endif
        ImGui::PopFont();
    }

    // Word-wrapped text with **bold** and `code` drawn inline
    static void rich(std::string_view s, bool strong = false) {
        const float width = std::max(20.0f, ImGui::GetContentRegionAvail().x);
        const float lineH = ImGui::GetTextLineHeight() + 4.0f;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImU32 normal = ImGui::GetColorU32(ImGuiCol_Text);
        const ImU32 codeText = col(hex(0x93C5FD));
        const ImU32 codeBg = col(accent(), 0.16f);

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
                rich(trim(body.substr(hashes)), true);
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

    // Full-width suggestion row with an eased hover
    static bool starterRow(const char *title, const char *detail) {
        const float lineH = ImGui::GetTextLineHeight();
        const ImVec2 size(ImGui::GetContentRegionAvail().x, lineH * 2.0f + 20.0f);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const bool clicked = ImGui::InvisibleButton(title, size);
        float *h = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetItemID());
        *h += ((ImGui::IsItemHovered() ? 1.0f : 0.0f) - *h) * std::min(1.0f, ImGui::GetIO().DeltaTime * 14.0f);

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 q(p.x + size.x, p.y + size.y);
        dl->AddRectFilled(p, q, col(surface(), 0.35f + 0.65f * *h), 8.0f);
        dl->AddRect(p, q, col(edge()), 8.0f);
        if (*h > 0.01f)
            dl->AddRectFilled(ImVec2(p.x, p.y + 10.0f), ImVec2(p.x + 3.0f, q.y - 10.0f), col(accent(), *h), 2.0f);
        dl->PushClipRect(p, ImVec2(q.x - 8.0f, q.y), true);
        dl->AddText(ImVec2(p.x + 14.0f + *h * 3.0f, p.y + 8.0f), col(ink()), title);
        dl->AddText(ImVec2(p.x + 14.0f + *h * 3.0f, p.y + 11.0f + lineH), col(muted()), detail);
        dl->PopClipRect();
        return clicked;
    }

    // The question, as a right-aligned bubble
    static void bubble(const std::string &text) {
        const float avail = ImGui::GetContentRegionAvail().x;
        const float maxW = avail * 0.82f - 28.0f;
        const ImVec2 t = ImGui::CalcTextSize(text.c_str(), nullptr, false, maxW);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        const ImVec2 p(o.x + avail - t.x - 28.0f, o.y);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(o.x + avail, o.y + t.y + 20.0f), col(raised()), 12.0f);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 14.0f, p.y + 10.0f),
                    col(ink()), text.c_str(), nullptr, maxW + 1.0f);
        ImGui::Dummy(ImVec2(avail, t.y + 20.0f));
    }

    template<class Snapshot>
    static void renderConversation(const AppState &state, const std::string &editorText,
                                   const std::string &selectedText, const Snapshot &snapshot,
                                   float height) {
        ImGui::BeginChild("##Chat", ImVec2(innerWidth(), height), false);
        const bool atBottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f;

        if (asked_.empty() && snapshot.answer.empty() && snapshot.error.empty() && !snapshot.running) {
            ImGui::Dummy(ImVec2(0.0f, 96.0f));
            pushHeading(1.7f);
            wrapped("What are you working on?");
            popHeading();
            ImGui::PushStyleColor(ImGuiCol_Text, muted());
            wrapped("Ask about your code or the Quartz lectures. "
                "The assistant only reads; it never edits your file.");
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0.0f, 10.0f));

            static const char *const starters[][2] = {
                {"Explain what this code does", "A walkthrough in plain language"},
                {"Find mistakes in this code", "Errors, and why they happen"},
                {"Which Quartz rules apply here?", "Grounded in your lecture notes"}
            };
            ImGui::BeginDisabled(!canAsk(state, editorText, false));
            for (const auto &s: starters)
                if (starterRow(s[0], s[1])) ask(s[0], editorText, selectedText);
            ImGui::EndDisabled();
        } else {
            if (!asked_.empty()) bubble(asked_);
            ImGui::Dummy(ImVec2(0.0f, 8.0f));

            const ImVec2 mark = ImGui::GetCursorScreenPos();
            ImGui::Indent(22.0f);
            ImGui::TextUnformatted("Quartz AI");
            if (!snapshot.answer.empty()) {
                ImGui::SameLine();
                copyButton("Copy answer", snapshot.answer, 1);
                ImGui::Spacing();
                const float top = ImGui::GetCursorScreenPos().y;
                const std::string_view visible = reveal(snapshot.answer);
                markdown(visible);
                // Thread line anchors the answer column
                ImGui::GetWindowDrawList()->AddLine(ImVec2(mark.x + 7.0f, top),
                                                    ImVec2(mark.x + 7.0f, ImGui::GetCursorScreenPos().y - 6.0f),
                                                    col(snapshot.running ? accent() : edge()), 1.5f);
                if ((typing_ || snapshot.running) && std::fmod(ImGui::GetTime(), 0.9) < 0.55)
                    ImGui::GetWindowDrawList()->AddRectFilled(
                        caret_, ImVec2(caret_.x + 7.0f, caret_.y + ImGui::GetTextLineHeight()),
                        col(accent()), 1.0f);
            } else {
                typing_ = false;
            }
            if (snapshot.running && snapshot.answer.empty()) {
                ImGui::TextDisabled("%s", snapshot.status.empty() ? "Thinking" : snapshot.status.c_str());
                // Shimmering placeholder lines
                const float w = ImGui::GetContentRegionAvail().x;
                for (int i = 0; i < 3; ++i) {
                    const ImVec2 p = ImGui::GetCursorScreenPos();
                    const float a = 0.55f + 0.45f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f - i * 0.8f);
                    ImGui::GetWindowDrawList()->AddRectFilled(
                        p, ImVec2(p.x + w * (0.9f - i * 0.18f), p.y + 8.0f), col(raised(), a), 4.0f);
                    ImGui::Dummy(ImVec2(w, 12.0f));
                }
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
            ImGui::Unindent(22.0f);
        }

        // Follow the answer unless the reader has scrolled up
        if (jumpToEnd_ || ((snapshot.running || typing_) && atBottom)) ImGui::SetScrollHereY(1.0f);
        jumpToEnd_ = false;
        ImGui::EndChild();
    }

    // ---------------- Composer ----------------
    static float inputHeight() { return ImGui::GetTextLineHeight() * 3.0f + 14.0f; }
    static float composerHeight() { return inputHeight() + ImGui::GetTextLineHeight() + 44.0f; }

    static void renderComposer(const AppState &state, const std::string &editorText,
                               const std::string &selectedText, bool running,
                               const std::string &status) {
        const ImVec2 start = ImGui::GetCursorPos();
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = innerWidth(), h = composerHeight();
        const ImVec2 q(p.x + w, p.y + h);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, q, col(surface()), 12.0f);
        if (composerActive_) // soft focus halo
            dl->AddRect(ImVec2(p.x - 2, p.y - 2), ImVec2(q.x + 2, q.y + 2), col(accent(), 0.18f), 14.0f, 0, 3.0f);
        dl->AddRect(p, q, col(composerActive_ ? accent() : edge()), 12.0f);

        ImGui::SetCursorPos(ImVec2(start.x + 4.0f, start.y + 6.0f));
        if (focusInput_) {
            ImGui::SetKeyboardFocusHere();
            focusInput_ = false;
        }
        if (question_[0] == '\0')
            dl->AddText(ImVec2(p.x + 14.0f, p.y + 12.0f), col(muted()), "Ask about your code");
        ImGui::PushStyleColor(ImGuiCol_FrameBg, hex(0, 0.0f));
        const bool entered = ImGui::InputTextMultiline(
            "##Question", question_, sizeof(question_), ImVec2(w - 8.0f, inputHeight()),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CtrlEnterForNewLine);
        composerActive_ = ImGui::IsItemActive();
        ImGui::PopStyleColor();

        const bool hasText = std::strspn(question_, " \t\r\n") != std::strlen(question_);
        const bool ready = hasText && canAsk(state, editorText, running);

        // Footer: what will be sent, then the key hint or status
        const float footY = q.y - 24.0f;
        std::string context = "No file open";
        if (state.hasActiveQrz()) {
            context = "Whole file";
            if (!selectedText.empty()) {
                const auto n = std::count(selectedText.begin(), selectedText.end(), '\n')
                               + (selectedText.back() == '\n' ? 0 : 1);
                context = "Selection, " + std::to_string(n) + (n == 1 ? " line" : " lines");
            }
        }
        const ImVec2 cs = ImGui::CalcTextSize(context.c_str());
        const float ty = footY - cs.y * 0.5f;
        dl->AddRectFilled(ImVec2(p.x + 10.0f, ty - 3.0f), ImVec2(p.x + 26.0f + cs.x, ty + cs.y + 3.0f),
                          col(selectedText.empty() ? raised() : accent(), selectedText.empty() ? 1.0f : 0.18f), 20.0f);
        dl->AddText(ImVec2(p.x + 18.0f, ty), col(selectedText.empty() ? muted() : accent()), context.c_str());

        const char *hint = !running && !status.empty() ? status.c_str() : "Enter to send, Ctrl+Enter for a new line";
        dl->PushClipRect(ImVec2(p.x + cs.x + 36.0f, p.y), ImVec2(q.x - 46.0f, q.y), true);
        dl->AddText(ImVec2(std::max(p.x + cs.x + 36.0f, q.x - 50.0f - ImGui::CalcTextSize(hint).x), ty),
                    col(muted(), 0.8f), hint);
        dl->PopClipRect();

        // Round send button; turns into stop while running
        const ImVec2 c(q.x - 24.0f, footY);
        ImGui::SetCursorScreenPos(ImVec2(c.x - 15.0f, c.y - 15.0f));
        ImGui::BeginDisabled(!running && !ready);
        const bool pressed = ImGui::InvisibleButton(running ? "Stop##go" : "Send##go", ImVec2(30.0f, 30.0f));
        const bool hover = ImGui::IsItemHovered();
        ImGui::EndDisabled();
        const bool lit = running || ready;
        dl->AddCircleFilled(c, hover ? 15.0f : 14.0f, col(lit ? accent() : raised()), 32);
        const ImU32 glyph = col(lit ? bg() : muted());
        if (running) {
            dl->AddRectFilled(ImVec2(c.x - 4.5f, c.y - 4.5f), ImVec2(c.x + 4.5f, c.y + 4.5f), glyph, 2.0f);
        } else {
            dl->AddLine(ImVec2(c.x, c.y + 6.0f), ImVec2(c.x, c.y - 5.0f), glyph, 2.0f);
            dl->AddLine(ImVec2(c.x - 5.0f, c.y - 1.0f), ImVec2(c.x, c.y - 6.0f), glyph, 2.0f);
            dl->AddLine(ImVec2(c.x + 5.0f, c.y - 1.0f), ImVec2(c.x, c.y - 6.0f), glyph, 2.0f);
        }
        if (hover) ImGui::SetTooltip(running ? "Stop" : "Send");

        ImGui::SetCursorPos(start);
        ImGui::Dummy(ImVec2(w, h));

        if (running && pressed) kiesel::ai::QuartzAIAssistant::cancel();
        if (((!running && pressed) || entered) && ready) {
            ask(question_, editorText, selectedText);
            question_[0] = '\0';
            focusInput_ = true;
        }
    }
};
