#pragma once

#include "AppState.hpp"
#include "FileManager.hpp"
#include "TextEditor.h"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <filesystem>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#ifdef __APPLE__
#include <crt_externs.h>
#include <spawn.h>
#include <sys/wait.h>
#endif

class WorkspacePanel {
private:
    static constexpr float kRowHeight = 34.0f;
    static constexpr float kRowStride = 37.0f;
    static constexpr ImVec4 kAccentBase{0.26f, 0.59f, 0.98f, 1.0f};
    static constexpr ImVec4 kGood{0.30f, 0.74f, 0.55f, 1.0f};
    static constexpr ImVec4 kBad{0.93f, 0.38f, 0.40f, 1.0f};
    static constexpr ImVec4 kWarn{0.95f, 0.65f, 0.25f, 1.0f};

    static const char *fileIcon(const std::filesystem::path &path) {
        const std::string ext = path.extension().string();

        if (ext == ".mqrz") return "\xef\x8b\x9b"; // Microchip
        if (ext == ".mqb") return "\xef\x87\x89"; // Compiled bytecode

        if (ext == ".qrz" || ext == ".cpp" || ext == ".hpp" || ext == ".h")
            return "\xef\x87\x89";

        if (ext == ".log") return "\xef\x85\x9c";
        if (ext == ".dot" || ext == ".dpn") return "\xef\x95\x82";
        if (ext == ".png") return "\xef\x87\x85";

        return "\xef\x85\x9b";
    }

    static const char *trashIcon() { return "\xef\x87\xb8"; }
    static const char *clearCacheIcon() { return "\xee\x94\x94"; }

    static ImVec4 fileColor(const std::filesystem::path &path) {
        const std::string ext = path.extension().string();

        if (ext == ".qrz") return {0.28f, 0.82f, 0.98f, 1.0f};
        if (ext == ".mqrz") return {0.25f, 0.88f, 0.78f, 1.0f};
        if (ext == ".mqb") return {0.95f, 0.68f, 0.30f, 1.0f};

        if (ext == ".aifs") return {0.74f, 0.56f, 1.00f, 1.0f};
        if (ext == ".log") return {0.62f, 0.78f, 0.66f, 1.0f};

        if (ext == ".cpp" || ext == ".hpp" || ext == ".h")
            return {0.32f, 0.84f, 0.66f, 1.0f};

        if (ext == ".dot" || ext == ".dpn")
            return {0.36f, 0.62f, 1.00f, 1.0f};

        if (ext == ".png") return {1.00f, 0.72f, 0.28f, 1.0f};

        return ImGui::GetStyleColorVec4(ImGuiCol_Text);
    }

    static std::string stageBadge(const std::filesystem::path &path) {
        const std::string ext = path.extension().string();
        const std::string stem = path.stem().string();
        if (ext == ".qrz") return "QRZ";
        if (ext == ".aifs") return "AIFS";
        if (ext == ".dot" || ext == ".dpn") {
            if (stem.size() >= 4 && stem.substr(stem.size() - 4) == "_cfg") return "CFG";
            if (stem.size() >= 4 && stem.substr(stem.size() - 4) == "_dpn") return "DPN";
            return "DOT";
        }
        if (ext == ".png") return "PNG";
        if (ext == ".log") return "LOG";
        if (ext == ".mqrz") return "MQRZ";
        if (ext == ".mqb") return "MQB";
        return {};
    }

    static ImVec4 accent(float a = 1.0f) {
        ImVec4 c = kAccentBase;
        c.w = a;
        return c;
    }

    static ImU32 col(const ImVec4 &c) { return ImGui::GetColorU32(c); }

    static float glide(float now, float to, float speed) {
        const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
        return now + (to - now) * (1.0f - std::exp(-speed * dt));
    }

    static std::filesystem::path normalized(const std::filesystem::path &p) {
        std::error_code ec;
        const auto abs = std::filesystem::absolute(p, ec);
        return ec ? p.lexically_normal() : abs.lexically_normal();
    }

    static bool isSelected(const AppState &state, const std::filesystem::path &path) {
        if (state.currentFile.empty()) return false;
        return normalized(path) == normalized(state.currentFile);
    }

    static std::string lowercase(std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return value;
    }

    static std::string formatBytes(std::uintmax_t bytes) {
        if (bytes < 1024) return std::to_string(bytes) + " B";
        if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " KB";
        return std::to_string(bytes / (1024 * 1024)) + " MB";
    }

    struct Row {
        std::filesystem::path path, full;
        std::string name, lower, tag, key;
        const char *icon = nullptr;
        ImVec4 color{};
        int rank = 4;
        bool child = false;
        bool stale = false;
        std::uintmax_t sizeBytes = 0;
    };

    struct PanelState {
        AppState::SidebarView shownView = AppState::SidebarView::Explorer;
        float viewFade = 1.0f;

        std::vector<Row> rowCache;
        std::vector<std::filesystem::path> rowSource;

        std::filesystem::path currentFile;
        std::filesystem::path currentFull;
        std::filesystem::path armedDeleteFull;
        double armedDeleteUntil = 0.0;
        float selectionBarY = 0.0f;
        bool selectionBarInitialized = false;

        std::filesystem::path renameTarget;
        std::array<char, 128> renameBuffer{};
        bool renameOpenRequested = false;

        std::array<char, 64> moduleBuffer{};
        std::array<char, 128> searchBuffer{};

        double copiedUntil = 0.0;
        std::string debugBuffer;
        std::string debugSynced;
    };

    static PanelState &panel() {
        static PanelState state;
        return state;
    }

    static bool iconButton(const char *id,
                           const char *icon,
                           const char *tooltip,
                           const ImVec2 &size = ImVec2(24.0f, 24.0f)) {
        ImGui::PushID(id);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));

        const bool clicked = ImGui::Button(icon, size);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tooltip);

        ImGui::PopStyleVar(3);
        ImGui::PopID();
        return clicked;
    }

    static void refreshWorkspace(AppState &state) {
        if (!state.workDir.empty()) {
            state.workspaceFiles = FileManager::listFiles(state.workDir);
        }
    }

    static void openFile(AppState &state, TextEditor &editor, const std::filesystem::path &path) {
        std::error_code ec;
        if (!state.currentFile.empty() && std::filesystem::exists(state.currentFile, ec)) {
            FileManager::writeFile(state.currentFile, editor.GetText());
        }
        state.setCurrentFile(path);
        editor.SetText(FileManager::readFile(path));
    }

    static bool renameFile(AppState &state,
                           const std::filesystem::path &oldPath,
                           const std::string &newName) {
        if (newName.empty() || newName == "." || newName == ".."
            || newName.find('/') != std::string::npos
            || newName.find('\\') != std::string::npos) {
            state.appendLog("[Error] Invalid filename.\n");
            return false;
        }

        const std::filesystem::path newPath = oldPath.parent_path() / newName;
        if (newPath == oldPath) return true;

        std::error_code ec;
        if (std::filesystem::exists(newPath, ec)) {
            state.appendLog("[Error] Target already exists: " + newName + "\n");
            return false;
        }

        std::filesystem::rename(oldPath, newPath, ec);
        if (ec) {
            state.appendLog("[Error] Failed to rename " + oldPath.filename().string() + ": "
                            + ec.message() + "\n");
            return false;
        }

        if (isSelected(state, oldPath)) state.setCurrentFile(newPath);
        refreshWorkspace(state);
        state.appendLog("[Renamed] " + oldPath.filename().string() + " -> " + newName + "\n");
        return true;
    }

    static void renderRenamePopup(AppState &state, PanelState &ps) {
        if (ps.renameOpenRequested) {
            ImGui::OpenPopup("RenameFilePopup");
            ps.renameOpenRequested = false;
        }

        if (ImGui::BeginPopup("RenameFilePopup")) {
            ImGui::TextUnformatted("Rename File");
            ImGui::Separator();
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();

            const bool submitted = ImGui::InputTextWithHint(
                "##renameFileInput", "New filename...", ps.renameBuffer.data(), ps.renameBuffer.size(),
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);

            ImGui::SameLine();
            if ((submitted || ImGui::Button("Rename"))
                && renameFile(state, ps.renameTarget, ps.renameBuffer.data())) {
                ps.renameTarget.clear();
                ps.renameBuffer[0] = '\0';
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

#ifdef __APPLE__
    static void revealInFinder(AppState &state, const std::filesystem::path &path) {
        const std::string full = normalized(path).string();
        char cmd[] = "open";
        char flag[] = "-R";
        char *const argv[] = {cmd, flag, const_cast<char *>(full.c_str()), nullptr};

        pid_t pid = -1;
        int status = 0;
        bool ok = posix_spawn(&pid, "/usr/bin/open", nullptr, nullptr, argv, *_NSGetEnviron()) == 0;
        if (ok) {
            pid_t done;
            do { done = waitpid(pid, &status, 0); } while (done < 0 && errno == EINTR);
            ok = done == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        }
        if (!ok) state.appendLog("[Error] Could not reveal " + path.filename().string() + "\n");
    }
#endif

    static const std::vector<Row> &rows(const AppState &state, PanelState &ps) {
        const auto &files = state.workspaceFiles;
        const bool same = std::equal(ps.rowSource.begin(), ps.rowSource.end(),
                                     files.begin(), files.end(),
                                     [](const auto &a, const auto &b) { return a.native() == b.native(); });
        if (same) return ps.rowCache;

        ps.rowSource.assign(files.begin(), files.end());
        ps.rowCache.clear();
        std::unordered_map<std::string, std::filesystem::file_time_type> qrzTimes;

        for (const auto &p: ps.rowSource) {
            const std::string name = p.filename().string();
            const std::string ext = p.extension().string();
            std::string key = p.stem().string();

            const bool mqrzFamily = ext == ".mqrz" || ext == ".mqb";

            // Keep MQrz artifacts separate from Quartz artifacts,
            // even when both source files have the same filename.
            if (mqrzFamily) {
                key = "mqrz:" + key;
            } else {
                if (key.size() > 4) {
                    const std::string tail = key.substr(key.size() - 4);
                    if (tail == "_cfg" || tail == "_dpn")
                        key.resize(key.size() - 4);
                }

                key = "qrz:" + key;
            }

            const int rank =
                    (ext == ".qrz" || ext == ".mqrz")
                        ? 0
                        : (ext == ".aifs" || ext == ".mqb")
                              ? 1
                              : (ext == ".dot")
                                    ? 2
                                    : (ext == ".png")
                                          ? 3
                                          : 4;

            std::error_code ec;
            const std::uintmax_t sz = std::filesystem::is_regular_file(p, ec)
                                          ? std::filesystem::file_size(p, ec)
                                          : 0;
            const auto mtime = std::filesystem::last_write_time(p, ec);
            if (!ec && rank == 0) qrzTimes[key] = mtime;

            ps.rowCache.push_back({
                p, normalized(p), name, lowercase(name), stageBadge(p), key,
                fileIcon(p), fileColor(p), rank, false, false, sz
            });
        }

        std::sort(ps.rowCache.begin(), ps.rowCache.end(), [](const Row &a, const Row &b) {
            return std::tie(a.key, a.rank, a.name) < std::tie(b.key, b.rank, b.name);
        });

        bool hasSource = false;
        for (std::size_t i = 0; i < ps.rowCache.size(); ++i) {
            const bool first = i == 0 || ps.rowCache[i].key != ps.rowCache[i - 1].key;
            if (first) hasSource = ps.rowCache[i].rank == 0;
            ps.rowCache[i].child = !first && hasSource && ps.rowCache[i].rank > 0;

            if (ps.rowCache[i].child) {
                const auto it = qrzTimes.find(ps.rowCache[i].key);
                std::error_code ec;
                const auto mtime = std::filesystem::last_write_time(ps.rowCache[i].path, ec);
                if (it != qrzTimes.end() && !ec && mtime < it->second) {
                    ps.rowCache[i].stale = true;
                }
            }
        }
        return ps.rowCache;
    }

    static void renderFileRow(AppState &state,
                              PanelState &ps,
                              const Row &row,
                              const std::string &query,
                              int shown,
                              bool &afterChild,
                              float &targetY,
                              std::filesystem::path &openPath,
                              std::filesystem::path &removePath) {
        const bool selected = !ps.currentFile.empty() && row.full == ps.currentFull;

        ImGui::PushID(row.full.c_str());
        const float x = ImGui::GetCursorPosX();
        const float y = ImGui::GetCursorPosY();
        const float width = std::max(80.0f, ImGui::GetContentRegionAvail().x);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const ImVec2 b(a.x + width, a.y + kRowHeight);
        const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)
                             && ImGui::IsMouseHoveringRect(a, b);

        float *h = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("hover"), 0.0f);
        *h = glide(*h, hovered ? 1.0f : 0.0f, 14.0f);

        ImDrawList *dl = ImGui::GetWindowDrawList();
        const auto time = static_cast<float>(ImGui::GetTime());

        dl->AddRectFilled(a, b, col(accent((selected ? 0.18f : 0.0f) + 0.08f * *h)), 8.0f);
        if (selected || hovered) {
            dl->AddRect(a, b, col(accent(selected ? 0.42f : 0.16f)), 8.0f);
        }

        const bool child = row.child && query.empty();
        const float indent = child ? 22.0f : 0.0f;
        if (child) {
            const float lx = a.x + 20.0f;
            const float mid = a.y + kRowHeight * 0.5f;
            const float topY = a.y - (afterChild ? 20.0f : 7.0f);
            ImVec4 branchCol = row.stale ? kWarn : accent(0.45f);
            if (row.stale) branchCol.w = 0.55f;
            dl->AddLine(ImVec2(lx, topY), ImVec2(lx, mid), col(branchCol), 1.5f);
            dl->AddLine(ImVec2(lx, mid), ImVec2(a.x + indent + 7.0f, mid), col(branchCol), 1.5f);

            const float pulse = std::fmod(time * 0.65f + static_cast<float>(shown) * 0.19f, 1.0f);
            const float px = lx + pulse * (indent + 7.0f - 20.0f);
            dl->AddCircleFilled(ImVec2(px, mid), 2.1f, col(row.color));
        }
        afterChild = child;

        const float shift = 3.0f * *h;
        const ImVec2 tile(a.x + 8.0f + indent + shift, a.y + 5.0f);
        const ImVec2 mid(tile.x + 12.0f, tile.y + 12.0f);
        ImVec4 soft = row.color;
        soft.w = 0.16f + 0.16f * *h;
        dl->AddNgonFilled(mid, 14.0f, col(soft), 6);
        if (selected) dl->AddNgon(mid, 14.0f, col(row.color), 6, 1.6f);
        const ImVec2 iconSz = ImGui::CalcTextSize(row.icon);
        dl->AddText(ImVec2(mid.x - iconSz.x * 0.5f, mid.y - iconSz.y * 0.5f), col(row.color), row.icon);

        const double now = ImGui::GetTime();
        const bool confirming = !ps.armedDeleteFull.empty()
                                && ps.armedDeleteFull == row.full
                                && now < ps.armedDeleteUntil;
        const bool showDelete = hovered || confirming || selected;
        const float pillW = (!showDelete && !row.tag.empty())
                                ? ImGui::CalcTextSize(row.tag.c_str()).x + 12.0f
                                : 0.0f;

        if (pillW > 0.0f) {
            const ImVec2 p0(b.x - pillW - 6.0f, a.y + 9.0f);
            const ImVec2 p1(b.x - 6.0f, a.y + 27.0f);
            ImVec4 tagCol = row.stale ? kWarn : row.color;
            ImVec4 tagBg = tagCol;
            tagBg.w = 0.15f;
            dl->AddRectFilled(p0, p1, col(tagBg), 5.0f);
            const ImVec2 tsz = ImGui::CalcTextSize(row.tag.c_str());
            dl->AddText(ImVec2(p0.x + (pillW - tsz.x) * 0.5f, p0.y + (18.0f - tsz.y) * 0.5f),
                        col(tagCol), row.tag.c_str());
        }

        const float rightReserve = showDelete ? 34.0f : (pillW + 12.0f);
        dl->PushClipRect(a, ImVec2(b.x - rightReserve, b.y), true);
        dl->AddText(ImVec2(tile.x + 34.0f, a.y + (kRowHeight - ImGui::GetFontSize()) * 0.5f),
                    ImGui::GetColorU32(ImGuiCol_Text), row.name.c_str());
        dl->PopClipRect();

        if (ImGui::InvisibleButton("row", ImVec2(std::max(30.0f, width - rightReserve), kRowHeight))) {
            openPath = row.path;
            ps.armedDeleteFull.clear();
            ps.armedDeleteUntil = 0.0;
        }

        if (ImGui::BeginPopupContextItem("FileContextMenu")) {
            if (ImGui::MenuItem("Rename")) {
                ps.renameTarget = row.path;
                ps.renameBuffer.fill('\0');
                std::copy_n(row.name.data(), std::min(row.name.size(), ps.renameBuffer.size() - 1),
                            ps.renameBuffer.data());
                ps.renameOpenRequested = true;
            }
#ifdef __APPLE__
            if (ImGui::MenuItem("Reveal in Finder")) revealInFinder(state, row.path);
#endif
            ImGui::Separator();
            if (ImGui::MenuItem("Delete")) {
                removePath = row.full;
                ps.armedDeleteFull.clear();
                ps.armedDeleteUntil = 0.0;
            }
            ImGui::EndPopup();
        }

        if (showDelete) {
            ImGui::SetCursorPos(ImVec2(x + width - 30.0f, y + 5.0f));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.80f, 0.24f, 0.28f, confirming ? 1.0f : 0.35f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.22f, 0.26f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.95f, 0.16f, 0.22f, 1.0f));
            if (iconButton("delete", trashIcon(), confirming ? "Click again to delete" : "Delete file")) {
                if (confirming) {
                    removePath = row.full;
                    ps.armedDeleteFull.clear();
                    ps.armedDeleteUntil = 0.0;
                } else {
                    ps.armedDeleteFull = row.full;
                    ps.armedDeleteUntil = now + 4.0;
                }
            }
            ImGui::PopStyleColor(3);
        }

        if (selected) {
            targetY = y;
            if (!ps.selectionBarInitialized) {
                ps.selectionBarY = y;
                ps.selectionBarInitialized = true;
            }
        }

        ImGui::SetCursorPos(ImVec2(x, y + kRowStride));
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        ImGui::PopID();
    }

    static void fileList(AppState &state, TextEditor &editor, PanelState &ps, const std::string &query) {
        if (ps.currentFile.native() != state.currentFile.native()) {
            ps.currentFile = state.currentFile;
            ps.currentFull = ps.currentFile.empty() ? std::filesystem::path() : normalized(ps.currentFile);
        }

        if (!ps.armedDeleteFull.empty() && ImGui::GetTime() >= ps.armedDeleteUntil) {
            ps.armedDeleteFull.clear();
            ps.armedDeleteUntil = 0.0;
        }

        std::filesystem::path openPath, removePath;
        float targetY = -1.0f;
        int shown = 0;
        bool afterChild = false;

        for (const Row &row: rows(state, ps)) {
            if (!query.empty() && row.lower.find(query) == std::string::npos) continue;
            ++shown;
            renderFileRow(state, ps, row, query, shown, afterChild, targetY, openPath, removePath);
        }

        ImDrawList *dl = ImGui::GetWindowDrawList();
        if (targetY >= 0.0f) {
            ps.selectionBarY = glide(ps.selectionBarY, targetY, 16.0f);
            const ImVec2 win = ImGui::GetWindowPos();
            const float sx = win.x + ImGui::GetCursorPosX() - ImGui::GetScrollX();
            const float sy = win.y + ps.selectionBarY - ImGui::GetScrollY();
            dl->AddRectFilled(ImVec2(sx, sy + 7.0f), ImVec2(sx + 3.0f, sy + 27.0f), col(accent()), 2.0f);
        }

        if (shown == 0) {
            ImGui::TextDisabled(query.empty() ? "No files yet" : "No matching files");
        }

        if (!openPath.empty()) openFile(state, editor, openPath);

        if (!removePath.empty()) {
            const std::string name = removePath.filename().string();
            const bool wasOpen = isSelected(state, removePath);
            std::error_code ec;
            const bool removed = std::filesystem::remove(removePath, ec);
            if (removed) {
                if (wasOpen) {
                    state.currentFile.clear();
                    editor.SetText("");
                }
                ps.rowSource.clear(); // force row cache rebuild even if listFiles returns empty
                refreshWorkspace(state);
                state.appendLog("[Deleted] " + name + "\n");
            } else {
                state.appendLog("[Error] Failed to delete " + name + ": " + ec.message() + "\n");
            }
        }
    }

    static void clearCache(AppState &state, TextEditor &editor) {
        std::error_code ec;
        if (state.workDir.empty() || !std::filesystem::exists(state.workDir, ec)) return;

        int removed = 0;
        int failed = 0;
        for (const auto &entry: std::filesystem::directory_iterator(state.workDir, ec)) {
            if (ec || !entry.is_regular_file(ec)) continue;
            const std::string ext = lowercase(entry.path().extension().string());
            if (ext != ".aifs" && ext != ".log" && ext != ".dot" && ext != ".png") continue;
            if (isSelected(state, entry.path())) {
                state.currentFile.clear();
                editor.SetText("");
            }
            std::filesystem::remove(entry.path(), ec) ? ++removed : ++failed;
        }
        refreshWorkspace(state);
        state.appendLog("[Cache] Cleared " + std::to_string(removed) + " file(s), "
                        + std::to_string(failed) + " failed.\n");
    }

    static void heading(const char *title, const char *detail, int fileCount = -1) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        ImDrawList *dl = ImGui::GetWindowDrawList();

        dl->AddRectFilled(ImVec2(p.x - 4.0f, p.y - 4.0f),
                          ImVec2(p.x + w + 4.0f, p.y + 42.0f),
                          IM_COL32(255, 255, 255, 7), 9.0f);
        dl->AddLine(ImVec2(p.x - 4.0f, p.y + 42.0f),
                    ImVec2(p.x + w + 4.0f, p.y + 42.0f),
                    col(accent(0.22f)), 1.0f);

        ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + 6.0f, p.y - ImGui::GetWindowPos().y));
        ImGui::BeginGroup();
        ImGui::TextUnformatted(title);
        ImGui::TextDisabled("%s", detail);
        ImGui::EndGroup();

        if (fileCount >= 0) {
            const std::string badge = std::to_string(fileCount);
            const float bw = ImGui::CalcTextSize(badge.c_str()).x + 14.0f;
            const ImVec2 b0(p.x + w - bw, p.y + 8.0f);
            const ImVec2 b1(p.x + w, p.y + 28.0f);
            dl->AddRectFilled(b0, b1, col(accent(0.18f)), 6.0f);
            dl->AddText(ImVec2(b0.x + 7.0f, b0.y + 3.0f), col(accent()), badge.c_str());
        }

        ImGui::SetCursorPosY(p.y - ImGui::GetWindowPos().y + 50.0f);
    }

    static void renderExplorer(AppState &state, TextEditor &editor, PanelState &ps) {
        const std::string workspace = state.workDir.filename().string();
        heading("Explorer",
                workspace.empty() ? "Kiesel workspace" : workspace.c_str(),
                static_cast<int>(state.workspaceFiles.size()));

        const float wide = std::max(60.0f, ImGui::GetContentRegionAvail().x - 40.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.45f, 0.85f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        if (ImGui::Button("New module", ImVec2(wide, 32.0f))) {
            ps.moduleBuffer[0] = '\0';
            ImGui::OpenPopup("NewQuartzModule");
        }
        ImGui::PopStyleColor(2);

        const ImVec2 mn = ImGui::GetItemRectMin();
        const ImVec2 mx = ImGui::GetItemRectMax();
        const float phase = std::fmod(static_cast<float>(ImGui::GetTime()), 4.0f);
        const float sheenX = mn.x - 30.0f + phase * (mx.x - mn.x + 60.0f);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(mn, mx, true);
        if (phase < 1.0f) {
            dl->AddQuadFilled(ImVec2(sheenX, mn.y), ImVec2(sheenX + 16.0f, mn.y),
                              ImVec2(sheenX + 4.0f, mx.y), ImVec2(sheenX - 12.0f, mx.y),
                              col(ImVec4(1.0f, 1.0f, 1.0f, 0.20f)));
        }
        dl->PopClipRect();

        ImGui::SameLine();
        if (iconButton("clear", clearCacheIcon(), "Delete generated files (.aifs .log .dot .png)",
                       ImVec2(32.0f, 32.0f))) {
            clearCache(state, editor);
        }

        if (ImGui::BeginPopup("NewQuartzModule")) {
            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            const bool enter = ImGui::InputTextWithHint(
                "##module", "Module name...", ps.moduleBuffer.data(), ps.moduleBuffer.size(),
                ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            if ((ImGui::Button("Create") || enter) && ps.moduleBuffer[0] != '\0') {
                std::error_code ec;
                if (!state.currentFile.empty() && std::filesystem::exists(state.currentFile, ec)) {
                    FileManager::writeFile(state.currentFile, editor.GetText());
                }
                const std::filesystem::path made =
                        FileManager::createNewModule(state.workDir, ps.moduleBuffer.data());

                if (made.empty()) {
                    state.appendLog("[Error] File already exists or could not be created.\n");
                } else {
                    state.setCurrentFile(made);
                    editor.SetText(FileManager::readFile(made));

                    refreshWorkspace(state);
                    state.appendLog("[Created] " + made.filename().string() + "\n");

                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndPopup();
        }

        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        fileList(state, editor, ps, "");
    }

    static void renderSearch(AppState &state, TextEditor &editor, PanelState &ps) {
        heading("Search", "Find a file by name");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##search", "Type to filter...", ps.searchBuffer.data(), ps.searchBuffer.size());
        ImGui::Dummy(ImVec2(0.0f, 8.0f));
        fileList(state, editor, ps, lowercase(ps.searchBuffer.data()));
    }

    static void renderSourceControl() {
        heading("Source control", "Git is not connected yet");
        ImGui::TextWrapped("Changes, staged diffs, branches and history will appear here.");
    }

    static void renderDebug(const AppState &state, PanelState &ps) {
        const std::string file = state.validatedFile.filename().string();
        heading("Quartz validation", state.validationExecuted ? file.c_str() : "Not run yet");
        if (!state.validationExecuted) {
            ImGui::TextWrapped("Open a .qrz file and click Debug in the toolbar.");
            return;
        }

        const bool ok = state.validationSuccessful;
        const ImVec4 statusCol = ok ? kGood : kBad;
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 5.0f);

        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        ImVec4 wash = statusCol;
        wash.w = 0.16f;
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, ImVec2(a.x + width, a.y + 40.0f), col(wash), 8.0f);
        dl->AddCircleFilled(ImVec2(a.x + 15.0f, a.y + 20.0f), 4.0f + pulse, col(statusCol));
        dl->AddText(ImVec2(a.x + 28.0f, a.y + (40.0f - ImGui::GetFontSize()) * 0.5f),
                    col(statusCol), ok ? "Validation passed" : "Validation failed");
        ImGui::Dummy(ImVec2(width, 44.0f));

        const bool copied = ImGui::GetTime() < ps.copiedUntil;
        if (ImGui::Button(copied ? "Copied!" : "Copy output", ImVec2(-1.0f, 0))) {
            ImGui::SetClipboardText(state.validationOutput.c_str());
            ps.copiedUntil = ImGui::GetTime() + 1.2;
        }

        for (const auto &check: state.validationChecks) {
            ImGui::TextColored(check.passed ? kGood : kBad, "%s  %s",
                               check.passed ? "Pass" : "Fail", check.name.c_str());
        }

        for (const auto &d: state.validationDiagnostics) {
            const bool warn = d.severity == ValidationDiagnostic::Severity::Warning;
            const bool info = d.severity == ValidationDiagnostic::Severity::Info;
            const ImVec4 diagCol = info ? accent() : (warn ? kWarn : kBad);
            ImGui::Spacing();
            ImGui::TextColored(diagCol, "Line %d, col %d", d.line, d.column);
            ImGui::TextWrapped("%s", d.message.c_str());
        }

        if (ps.debugSynced != state.validationOutput) {
            ps.debugSynced = state.validationOutput;
            ps.debugBuffer = ps.debugSynced.empty() ? std::string("(no output)") : ps.debugSynced;
        }
        ImGui::Spacing();
        ImGui::InputTextMultiline("##output", ps.debugBuffer.data(), ps.debugBuffer.size() + 1,
                                  ImVec2(-1.0f, std::max(120.0f, ImGui::GetContentRegionAvail().y)),
                                  ImGuiInputTextFlags_ReadOnly);
    }

public:
    static void render(AppState &state, TextEditor &editor, float width) {
        PanelState &ps = panel();

        if (ps.shownView != state.activeSidebar) {
            ps.shownView = state.activeSidebar;
            ps.viewFade = 0.0f;
        }
        ps.viewFade = glide(ps.viewFade, 1.0f, 12.0f);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 14.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 7.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, accent(0.14f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accent(0.34f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, accent(0.48f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, accent(0.08f));

        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
        ImGui::BeginChild("WorkspacePane", ImVec2(std::max(40.0f, width - 4.0f), 0.0f), true,
                          ImGuiWindowFlags_NoScrollbar);
        ImGui::PopStyleVar();

        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * ps.viewFade);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (1.0f - ps.viewFade) * 12.0f);

        switch (state.activeSidebar) {
            case AppState::SidebarView::Explorer:
                renderExplorer(state, editor, ps);
                break;
            case AppState::SidebarView::Search:
                renderSearch(state, editor, ps);
                break;
            case AppState::SidebarView::SourceControl:
                renderSourceControl();
                break;
            case AppState::SidebarView::Debug:
                renderDebug(state, ps);
                break;
        }

        ImGui::PopStyleVar();
        renderRenamePopup(state, ps);

        ImGui::EndChild();
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);
    }
};
