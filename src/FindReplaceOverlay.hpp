#pragma once

#include "TextEditor.h"
#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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

        // Visual spice state
        float animOpen = 0.0f;
        float animReplace = 0.0f;
        float shakeTime = 0.0f;
        double flashUntil = 0.0;
        int lastReplacedCount = 0;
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
        const float targetOpen = st.open ? 1.0f : 0.0f;
        const float targetReplace = st.showReplace ? 1.0f : 0.0f;
        st.animOpen = glide(st.animOpen, targetOpen, 18.0f);
        st.animReplace = glide(st.animReplace, targetReplace, 18.0f);

        if (st.shakeTime > 0.0f) {
            st.shakeTime = std::max(0.0f, st.shakeTime - std::min(ImGui::GetIO().DeltaTime, 0.05f));
        }

        if (!st.open && st.animOpen < 0.01f)
            return;

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList *fg = ImGui::GetWindowDrawList();

        // Match-density minimap rail along the right edge of the editor
        if (!st.matches.empty() && st.animOpen > 0.05f) {
            const int totalLines = std::max(1, static_cast<int>(editor.GetTextLines().size()));
            const float railX = origin.x + avail.x - 5.0f;
            const float railTop = origin.y + 6.0f;
            const float railH = std::max(24.0f, avail.y - 12.0f);

            fg->AddRectFilled(ImVec2(railX - 1.0f, railTop),
                              ImVec2(railX + 3.0f, railTop + railH),
                              IM_COL32(255, 255, 255, static_cast<int>(18.0f * st.animOpen)),
                              2.0f);

            for (int i = 0; i < static_cast<int>(st.matches.size()); ++i) {
                const float frac = static_cast<float>(st.matches[i].line) / static_cast<float>(totalLines);
                const float ty = railTop + std::clamp(frac, 0.0f, 1.0f) * railH;
                const bool active = (i == st.currentIndex);
                fg->AddRectFilled(ImVec2(railX - (active ? 3.0f : 1.0f), ty - 1.5f),
                                  ImVec2(railX + 3.0f, ty + 1.5f),
                                  active
                                      ? ImGui::GetColorU32(accent(st.animOpen))
                                      : IM_COL32(66, 150, 250, static_cast<int>(125.0f * st.animOpen)),
                                  1.5f);
            }
        }

        const float barWidth = std::min(450.0f, std::max(290.0f, avail.x - 28.0f));
        const float barHeight = 42.0f + 34.0f * st.animReplace;

        const float shakeOffset = (st.shakeTime > 0.0f)
                                      ? std::sin(st.shakeTime * 58.0f) * 4.5f * (st.shakeTime / 0.28f)
                                      : 0.0f;
        const float slideY = (1.0f - st.animOpen) * -10.0f;

        const ImVec2 barPos(origin.x + avail.x - barWidth - 18.0f + shakeOffset,
                            origin.y + 8.0f + slideY);

        // Soft ambient drop shadow beneath the floating bar
        fg->AddRectFilled(ImVec2(barPos.x + 2.0f, barPos.y + 6.0f),
                          ImVec2(barPos.x + barWidth + 2.0f, barPos.y + barHeight + 6.0f),
                          IM_COL32(0, 0, 0, static_cast<int>(110.0f * st.animOpen)),
                          10.0f);

        const bool noResults = st.findBuf[0] != '\0' && st.matches.empty();
        const bool flashed = ImGui::GetTime() < st.flashUntil;
        const ImVec4 borderCol = flashed
                                     ? ImVec4(0.28f, 0.86f, 0.62f, 0.75f * st.animOpen)
                                     : noResults
                                           ? ImVec4(0.95f, 0.42f, 0.45f, 0.65f * st.animOpen)
                                           : ImVec4(1.0f, 1.0f, 1.0f, 0.16f * st.animOpen);

        ImGui::SetNextWindowPos(barPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(barWidth, barHeight), ImGuiCond_Always);

        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, st.animOpen);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 9.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 4.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 6.0f));

        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.10f, 0.11f, 0.15f, 0.98f));
        ImGui::PushStyleColor(ImGuiCol_Border, borderCol);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1.0f, 1.0f, 1.0f, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1.0f, 1.0f, 1.0f, 0.14f));

        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar
                                           | ImGuiWindowFlags_NoResize
                                           | ImGuiWindowFlags_NoMove
                                           | ImGuiWindowFlags_NoScrollbar
                                           | ImGuiWindowFlags_NoSavedSettings;

        if (ImGui::Begin("##KieselFindReplace", nullptr, flags)) {
            ImDrawList *wdl = ImGui::GetWindowDrawList();
            const ImVec2 wpos = ImGui::GetWindowPos();
            const ImVec2 wsz = ImGui::GetWindowSize();

            // Accent top hairline
            const ImVec4 topAccent = flashed
                                         ? ImVec4(0.28f, 0.86f, 0.62f, 0.9f)
                                         : noResults
                                               ? ImVec4(0.95f, 0.42f, 0.45f, 0.9f)
                                               : accent(0.75f);
            wdl->AddRectFilled(ImVec2(wpos.x + 9.0f, wpos.y),
                               ImVec2(wpos.x + wsz.x - 9.0f, wpos.y + 2.0f),
                               ImGui::GetColorU32(topAccent),
                               1.5f);

            constexpr float kBtn = 24.0f;

            if (iconBtn(st.showReplace ? "v##ToggleReplace" : ">##ToggleReplace",
                        false,
                        "Toggle Replace",
                        kBtn)) {
                st.showReplace = !st.showReplace;
            }
            ImGui::SameLine();

            constexpr float rightControlsWidth = kBtn * 5 + 78.0f + 4.0f * 6;
            const float inputWidth = std::max(100.0f, ImGui::GetContentRegionAvail().x - rightControlsWidth);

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
                if (st.findBuf[0] != '\0' && st.matches.empty()) st.shakeTime = 0.28f;
                refocus(st);
            } else if (editor.IsTextChanged()) {
                rebuildMatches(st, editor, false);
            }

            if (enterPressed) {
                stepMatch(st, editor, ImGui::GetIO().KeyShift ? -1 : +1);
                if (st.matches.empty()) st.shakeTime = 0.28f;
                refocus(st);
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

            // Match counter / flash badge
            ImGui::SameLine();
            char countLabel[32];
            if (flashed && st.lastReplacedCount > 0) {
                std::snprintf(countLabel, sizeof(countLabel), "Replaced %d", st.lastReplacedCount);
            } else if (st.findBuf[0] == '\0') {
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
                                  flashed
                                      ? ImVec4(0.28f, 0.86f, 0.62f, 1.0f)
                                      : noResults
                                            ? ImVec4(0.95f, 0.42f, 0.45f, 1.0f)
                                            : ImVec4(1.0f, 1.0f, 1.0f, 0.68f));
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

            // Replace row (fades in with expand)
            if (st.showReplace && st.animReplace > 0.25f) {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha,
                                    ImGui::GetStyle().Alpha * std::clamp((st.animReplace - 0.25f) / 0.75f, 0.0f, 1.0f));
                ImGui::Dummy(ImVec2(kBtn, kBtn));
                ImGui::SameLine();

                constexpr float replaceButtonsWidth = 34.0f * 2 + 4.0f * 2;
                const float replaceInputWidth = std::max(100.0f,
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
                if (iconBtn("->##ReplaceOne", false, "Replace Current", 34.0f) || replaceEnter) {
                    replaceCurrent(st, editor);
                }
                ImGui::SameLine();
                if (iconBtn("All", false, "Replace All", 34.0f)) {
                    replaceAll(st, editor);
                }
                ImGui::EndDisabled();
                ImGui::PopStyleVar();
            }
        }
        ImGui::End();

        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(7);
    }

private:
    static ImVec4 accent(float a = 1.0f) { return {0.26f, 0.59f, 0.98f, a}; }

    static float glide(float now, float to, float speed) {
        const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
        return now + (to - now) * (1.0f - std::exp(-speed * dt));
    }

    static bool iconBtn(const char *label, bool active, const char *tooltip, float width) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              active
                                  ? ImVec4(0.26f, 0.59f, 0.98f, 0.24f)
                                  : ImVec4(1.0f, 1.0f, 1.0f, 0.04f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.0f, 1.0f, 1.0f, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_Text,
                              active ? accent() : ImVec4(1.0f, 1.0f, 1.0f, 0.86f));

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
            std::size_t done = 0;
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

        st.currentIndex = 0;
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
        rebuildMatches(st, editor, false);
        if (st.currentIndex < 0)
            return;

        const auto m = st.matches[st.currentIndex];
        auto lines = editor.GetTextLines();
        if (m.line < 0 || m.line >= static_cast<int>(lines.size()))
            return;

        lines[m.line].replace(m.colStart, m.colEnd - m.colStart, st.replaceBuf);
        editor.SetTextLines(lines);
        st.lastReplacedCount = 1;
        st.flashUntil = ImGui::GetTime() + 0.8;
        rebuildMatches(st, editor, false);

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

        const int count = static_cast<int>(st.matches.size());
        auto lines = editor.GetTextLines();
        for (int i = count - 1; i >= 0; --i) {
            const auto &m = st.matches[i];
            if (m.line >= 0 && m.line < static_cast<int>(lines.size())) {
                lines[m.line].replace(m.colStart, m.colEnd - m.colStart, st.replaceBuf);
            }
        }
        editor.SetTextLines(lines);
        st.lastReplacedCount = count;
        st.flashUntil = ImGui::GetTime() + 1.1;
        rebuildMatches(st, editor, true);
    }
};
