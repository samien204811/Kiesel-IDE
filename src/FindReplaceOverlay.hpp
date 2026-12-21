#pragma once

#include "TextEditor.h"
#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

class FindReplaceOverlay {
public:
    struct State {
        bool open = false;
        bool showReplace = false;
        bool focusInput = false;
        int caretToEnd = 0; // frames in which to undo select-all after a refocus
        bool matchCase = false;
        bool wholeWord = false;

        char findBuf[256] = {};
        char replaceBuf[256] = {};

        struct Match {
            int line = 0;
            int colStart = 0; // byte offsets, used for replacing
            int colEnd = 0;
            int visStart = 0; // editor columns, used for selecting
            int visEnd = 0;
        };

        std::vector<Match> matches;
        int currentIndex = -1;

        std::string lastQuery;
        bool lastMatchCase = false;
        bool lastWholeWord = false;
    };

    static void openFind(State &st, TextEditor &editor) {
        st.open = true;
        st.focusInput = true;
        st.caretToEnd = 0;

        if (editor.HasSelection()) {
            const std::string sel = editor.GetSelectedText();
            if (!sel.empty() && sel.find('\n') == std::string::npos) {
                std::strncpy(st.findBuf, sel.c_str(), sizeof(st.findBuf) - 1);
                st.findBuf[sizeof(st.findBuf) - 1] = '\0';
            }
        }
        st.currentIndex = -1; // search from the cursor
        rebuildMatches(st, editor, true);
    }

    static void openReplace(State &st, TextEditor &editor) {
        openFind(st, editor);
        st.showReplace = true;
    }

    static void handleShortcuts(State &st, TextEditor &editor) {
#if defined(IMGUI_VERSION_NUM) && IMGUI_VERSION_NUM >= 18900
        const bool findPressed = ImGui::IsKeyChordPressed(ImGuiMod_Super | ImGuiKey_F)
                                 || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F);
        const bool replacePressed = ImGui::IsKeyChordPressed(ImGuiMod_Super | ImGuiMod_Alt | ImGuiKey_F)
                                    || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_H);
#else
        const ImGuiIO &io = ImGui::GetIO();
        const bool mod = io.KeySuper || io.KeyCtrl;
        const bool findPressed = mod && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_F, false);
        const bool replacePressed = (io.KeySuper && io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_F, false))
                                    || (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_H, false));
#endif

        if (replacePressed) {
            openReplace(st, editor);
        } else if (findPressed) {
            openFind(st, editor);
        } else if (st.open && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            st.open = false;
        }
    }

    // Call right BEFORE editor.Render(...) inside the editor child window so it floats top-right
    static void render(State &st, TextEditor &editor) {
        if (!st.open)
            return;

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float barWidth = std::min(430.0f, std::max(280.0f, avail.x - 24.0f));
        const float barHeight = st.showReplace ? 76.0f : 42.0f;

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 barPos(origin.x + avail.x - barWidth - 16.0f, origin.y + 8.0f);

        ImGui::SetNextWindowPos(barPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(barWidth, barHeight), ImGuiCond_Always);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 4.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 6.0f));

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.11f, 0.12f, 0.15f, 0.97f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.14f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.09f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1.0f, 1.0f, 1.0f, 0.12f));

        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar
                                           | ImGuiWindowFlags_NoResize
                                           | ImGuiWindowFlags_NoMove
                                           | ImGuiWindowFlags_NoScrollbar
                                           | ImGuiWindowFlags_NoSavedSettings;

        if (ImGui::Begin("##KieselFindReplace", nullptr, flags)) {
            constexpr float kBtn = 24.0f;

            // Expand/collapse replace row toggle
            // Expand/collapse replace row toggle
            if (iconBtn(st.showReplace ? "v##ToggleReplace" : ">##ToggleReplace",
                        false,
                        "Toggle Replace",
                        kBtn)) {
                st.showReplace = !st.showReplace;
            }
            ImGui::SameLine();

            // Find input
            const float rightControlsWidth = 24.0f * 2 + 24.0f * 3 + 74.0f + 4.0f * 6;
            const float inputWidth = std::max(110.0f, ImGui::GetContentRegionAvail().x - rightControlsWidth);

            if (st.focusInput) {
                ImGui::SetKeyboardFocusHere();
                st.focusInput = false;
            }

            ImGui::SetNextItemWidth(inputWidth);
            const bool enterPressed = ImGui::InputTextWithHint(
                "##FindQuery",
                "Find",
                st.findBuf,
                sizeof(st.findBuf),
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackAlways,
                keepCaret,
                &st);

            const bool queryChanged = (st.lastQuery != st.findBuf)
                                      || (st.lastMatchCase != st.matchCase)
                                      || (st.lastWholeWord != st.wholeWord);

            if (queryChanged) {
                rebuildMatches(st, editor, true);
                refocus(st); // selecting in the editor can take focus away
            } else if (editor.IsTextChanged()) {
                rebuildMatches(st, editor, false); // the document was edited
            }

            if (enterPressed) {
                stepMatch(st, editor, ImGui::GetIO().KeyShift ? -1 : +1);
                refocus(st); // Enter deactivates the input
            }

            ImGui::SameLine();
            if (iconBtn("Aa", st.matchCase, "Match Case", kBtn)) {
                st.matchCase = !st.matchCase;
                rebuildMatches(st, editor, true);
            }

            ImGui::SameLine();
            if (iconBtn("\\b", st.wholeWord, "Match Whole Word", kBtn)) {
                st.wholeWord = !st.wholeWord;
                rebuildMatches(st, editor, true);
            }

            // Match counter ("2 of 9" / "No results")
            ImGui::SameLine();
            char countLabel[32];
            if (st.findBuf[0] == '\0') {
                std::snprintf(countLabel, sizeof(countLabel), " ");
            } else if (st.matches.empty()) {
                std::snprintf(countLabel, sizeof(countLabel), "No results");
            } else {
                std::snprintf(countLabel,
                              sizeof(countLabel),
                              "%d of %d",
                              st.currentIndex + 1,
                              static_cast<int>(st.matches.size()));
            }
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  st.matches.empty() && st.findBuf[0] != '\0'
                                      ? ImVec4(0.95f, 0.42f, 0.42f, 1.0f)
                                      : ImVec4(1.0f, 1.0f, 1.0f, 0.62f));
            ImGui::Text("%-10s", countLabel);
            ImGui::PopStyleColor();

            ImGui::SameLine();
            ImGui::BeginDisabled(st.matches.empty());
            if (iconBtn("<##PrevMatch", false, "Previous Match (Shift+Enter)", kBtn)) {
                stepMatch(st, editor, -1);
            }
            ImGui::SameLine();
            if (iconBtn(">##NextMatch", false, "Next Match (Enter)", kBtn)) {
                stepMatch(st, editor, +1);
            }
            ImGui::EndDisabled();

            ImGui::SameLine();
            if (iconBtn("x##CloseFind", false, "Close (Esc)", kBtn)) {
                st.open = false;
            }

            // Replace row
            if (st.showReplace) {
                ImGui::Dummy(ImVec2(kBtn, kBtn)); // align under Find input
                ImGui::SameLine();

                const float replaceButtonsWidth = 28.0f * 2 + 4.0f * 2;
                const float replaceInputWidth = std::max(110.0f,
                                                         ImGui::GetContentRegionAvail().x - replaceButtonsWidth);

                ImGui::SetNextItemWidth(replaceInputWidth);
                const bool replaceEnter = ImGui::InputTextWithHint(
                    "##ReplaceText",
                    "Replace",
                    st.replaceBuf,
                    sizeof(st.replaceBuf),
                    ImGuiInputTextFlags_EnterReturnsTrue);

                ImGui::SameLine();
                ImGui::BeginDisabled(st.matches.empty() || st.currentIndex < 0);
                if (iconBtn("->##ReplaceOne", false, "Replace Current", 28.0f) || replaceEnter) {
                    replaceCurrent(st, editor);
                }
                ImGui::SameLine();
                if (iconBtn("All", false, "Replace All", 28.0f)) {
                    replaceAll(st, editor);
                }
                ImGui::EndDisabled();
            }
        }
        ImGui::End();

        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(6);
    }

private:
    static ImVec4 accent() { return ImVec4(0.26f, 0.59f, 0.98f, 1.0f); }

    static bool iconBtn(const char *label, bool active, const char *tooltip, float width) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              active
                                  ? ImVec4(0.26f, 0.59f, 0.98f, 0.24f)
                                  : ImVec4(1.0f, 1.0f, 1.0f, 0.04f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.11f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 1.0f, 1.0f, 0.16f));
        ImGui::PushStyleColor(ImGuiCol_Text,
                              active ? accent() : ImVec4(1.0f, 1.0f, 1.0f, 0.85f));

        const bool clicked = ImGui::Button(label, ImVec2(width, 24.0f));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tooltip);

        ImGui::PopStyleColor(4);
        return clicked;
    }

    static bool isWordChar(unsigned char c) {
        return std::isalnum(c) || c == '_';
    }

    static void refocus(State &st) {
        st.focusInput = true;
        st.caretToEnd = 3;
    }

    static int keepCaret(ImGuiInputTextCallbackData *data) {
        State &st = *static_cast<State *>(data->UserData);
        if (st.caretToEnd > 0) {
            data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
            --st.caretToEnd;
        }
        return 0;
    }

    // Byte offset -> editor column (tabs expand, a UTF-8 character is one column)
    static int advanceColumn(const std::string &line, std::size_t from, std::size_t to, int col, int tab) {
        for (std::size_t i = from; i < to; ++i) {
            const auto c = static_cast<unsigned char>(line[i]);
            if (c == '\t')
                col = (col / tab + 1) * tab;
            else if ((c & 0xC0) != 0x80)
                ++col;
        }
        return col;
    }

    static void rebuildMatches(State &st, TextEditor &editor, bool select) {
        // Anchor on the current match so typing more letters does not skip ahead
        const auto cur = editor.GetCursorPosition();
        int anchorLine = cur.mLine;
        int anchorCol = cur.mColumn;
        if (st.currentIndex >= 0 && st.currentIndex < static_cast<int>(st.matches.size())) {
            anchorLine = st.matches[st.currentIndex].line;
            anchorCol = st.matches[st.currentIndex].visStart + 1;
        }

        st.lastQuery = st.findBuf;
        st.lastMatchCase = st.matchCase;
        st.lastWholeWord = st.wholeWord;
        st.matches.clear();
        st.currentIndex = -1;

        const std::string &needle = st.lastQuery;
        if (needle.empty())
            return;

        const bool matchCase = st.matchCase;
        const auto same = [matchCase](char a, char b) {
            return matchCase
                       ? a == b
                       : std::tolower(static_cast<unsigned char>(a)) ==
                         std::tolower(static_cast<unsigned char>(b));
        };

        const int tab = std::max(1, static_cast<int>(editor.GetTabSize()));
        const auto lines = editor.GetTextLines();
        for (int r = 0; r < static_cast<int>(lines.size()); ++r) {
            const std::string &line = lines[r];
            std::size_t done = 0; // columns are counted once per line
            int col = 0;
            auto it = line.begin();
            while ((it = std::search(it, line.end(), needle.begin(), needle.end(), same)) != line.end()) {
                const auto pos = static_cast<std::size_t>(it - line.begin());
                const std::size_t end = pos + needle.size();
                if (st.wholeWord && ((pos > 0 && isWordChar(line[pos - 1])) ||
                                     (end < line.size() && isWordChar(line[end])))) {
                    ++it;
                    continue;
                }
                col = advanceColumn(line, done, pos, col, tab);
                done = pos;
                st.matches.push_back({
                    r, static_cast<int>(pos), static_cast<int>(end),
                    col, advanceColumn(line, pos, end, col, tab)
                });
                it += needle.size();
            }
        }

        if (st.matches.empty())
            return;

        st.currentIndex = 0; // wrap to the top if nothing follows the anchor
        for (int i = 0; i < static_cast<int>(st.matches.size()); ++i) {
            const auto &m = st.matches[i];
            if (m.line > anchorLine || (m.line == anchorLine && m.visEnd >= anchorCol)) {
                st.currentIndex = i;
                break;
            }
        }
        if (select)
            selectMatch(st, editor);
    }

    static void selectMatch(const State &st, TextEditor &editor) {
        if (st.currentIndex < 0 || st.currentIndex >= static_cast<int>(st.matches.size()))
            return;

        const auto &m = st.matches[st.currentIndex];
        const TextEditor::Coordinates start(m.line, m.visStart);
        const TextEditor::Coordinates end(m.line, m.visEnd);
        editor.SetSelection(start, end);
        editor.SetCursorPosition(end);
    }

    static void stepMatch(State &st, TextEditor &editor, int delta) {
        if (st.matches.empty())
            return;
        const int n = static_cast<int>(st.matches.size());
        st.currentIndex = (st.currentIndex + delta + n) % n;
        selectMatch(st, editor);
    }

    static void replaceCurrent(State &st, TextEditor &editor) {
        // Refresh first so stale offsets are never written into the document
        rebuildMatches(st, editor, false);
        if (st.currentIndex < 0)
            return;

        const auto m = st.matches[st.currentIndex];
        auto lines = editor.GetTextLines();
        if (m.line < 0 || m.line >= static_cast<int>(lines.size()))
            return;

        lines[m.line].replace(m.colStart, m.colEnd - m.colStart, st.replaceBuf);
        editor.SetTextLines(lines);
        rebuildMatches(st, editor, false);

        // Continue after the inserted text, even if it contains the query
        const int after = m.colStart + static_cast<int>(std::strlen(st.replaceBuf));
        st.currentIndex = st.matches.empty() ? -1 : 0;
        for (int i = 0; i < static_cast<int>(st.matches.size()); ++i) {
            const auto &n = st.matches[i];
            if (n.line > m.line || (n.line == m.line && n.colStart >= after)) {
                st.currentIndex = i;
                break;
            }
        }
        selectMatch(st, editor);
    }

    static void replaceAll(State &st, TextEditor &editor) {
        rebuildMatches(st, editor, false);
        if (st.matches.empty())
            return;

        auto lines = editor.GetTextLines();
        // Iterate in reverse so column offsets on the same line stay valid
        for (int i = static_cast<int>(st.matches.size()) - 1; i >= 0; --i) {
            const auto &m = st.matches[i];
            if (m.line >= 0 && m.line < static_cast<int>(lines.size())) {
                lines[m.line].replace(m.colStart, m.colEnd - m.colStart, st.replaceBuf);
            }
        }
        editor.SetTextLines(lines);
        rebuildMatches(st, editor, true);
    }
};
