#pragma once

#include "imgui.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

#if __has_include("stb_image.h")
#include "stb_image.h"
#else
#include "ui/stb_image.h"
#endif

#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#else
#include <GL/gl.h>
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

class ImageViewer {
public:
    // Original pixel size, or (0, 0) if nothing is loaded. Never touches GL.
    static ImVec2 size(const std::filesystem::path &path) {
        const std::string key = normalizeKey(path);
        const auto it = cache().find(key);
        if (it == cache().end()) return {0.0f, 0.0f};
        return {static_cast<float>(it->second.width), static_cast<float>(it->second.height)};
    }

    static void render(const std::filesystem::path &path) {
        static std::string shownKey;
        static std::filesystem::file_time_type shownTime{};
        static float zoom = 1.0f;
        static bool fit = true;

        const std::string key = normalizeKey(path);
        const Texture &tex = load(path, key);

        // Reset zoom/scroll when switching files or when a newer file replaces it.
        const bool reset = (shownKey != key) || (shownTime != tex.time && tex.id != 0);
        if (reset) {
            shownKey = key;
            shownTime = tex.time;
            zoom = 1.0f;
            fit = true;
        }

        ImGui::SetCursorPos(ImVec2(12.0f, 10.0f));
        const bool toggle = ImGui::SmallButton(fit ? "Mode: Fit###mode" : "Mode: Zoom###mode");
        ImGui::SameLine(0.0f, 6.0f);
        const bool wasFit = fit;
        ImGui::BeginDisabled(wasFit);
        if (ImGui::SmallButton("-")) zoom *= 0.8f;
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::SetNextItemWidth(120.0f);
        ImGui::SliderFloat("##ImgZoom", &zoom, 0.05f, 6.0f, "%.2fx");
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::SmallButton("+")) zoom *= 1.25f;
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::SmallButton("100%")) zoom = 1.0f;
        ImGui::EndDisabled();
        zoom = std::clamp(zoom, 0.05f, 6.0f);
        ImGui::SameLine(0.0f, 12.0f);
        ImGui::TextDisabled("%s", path.filename().string().c_str());
        ImGui::Separator();

        // Only surface decode/file errors when no usable texture is available.
        if (tex.id == 0) {
            if (!tex.error.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.52f, 0.48f, 1.0f), "%s", tex.error.c_str());
            } else {
                ImGui::TextDisabled("No image loaded.");
            }
            return;
        }

        const float w = static_cast<float>(std::max(1, tex.width));
        const float h = static_cast<float>(std::max(1, tex.height));

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float fitScale = std::max(0.01f, std::min({
                                            1.0f,
                                            (avail.x - 24.0f) / w,
                                            (avail.y - 24.0f) / h
                                        }));
        if (toggle) {
            if (fit) zoom = std::clamp(fitScale, 0.05f, 6.0f);
            fit = !fit;
        }
        const float scale = fit ? fitScale : zoom;
        const ImVec2 draw(w * scale, h * scale);

        ImGui::BeginChild("ImageCanvas", ImVec2(0.0f, 0.0f), false,
                          ImGuiWindowFlags_HorizontalScrollbar);
        if (reset) {
            ImGui::SetScrollX(0.0f);
            ImGui::SetScrollY(0.0f);
        }

        const ImVec2 view = ImGui::GetContentRegionAvail();
        ImGui::SetCursorPos(ImVec2(std::max(12.0f, (view.x - draw.x) * 0.5f),
                                   std::max(12.0f, (view.y - draw.y) * 0.5f)));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        checkerboard(p, draw);
        ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(tex.id)), draw);
        ImGui::EndChild();
    }

private:
    struct Texture {
        GLuint id = 0;
        int width = 0;
        int height = 0;
        std::filesystem::file_time_type time{};
        std::uintmax_t bytes = 0;
        bool tried = false;
        std::string error;
    };

    static std::unordered_map<std::string, Texture> &cache() {
        static std::unordered_map<std::string, Texture> c;
        return c;
    }

    static std::string normalizeKey(const std::filesystem::path &path) {
        std::error_code ec;
        const std::filesystem::path abs = std::filesystem::weakly_canonical(path, ec);
        return ec ? path.lexically_normal().string() : abs.string();
    }

    static void checkerboard(ImVec2 p, ImVec2 s) {
        ImDrawList *dl = ImGui::GetWindowDrawList();
        const ImVec2 lo = dl->GetClipRectMin();
        const ImVec2 hi = dl->GetClipRectMax();
        constexpr float cell = 10.0f;
        const int c0 = std::max(0, static_cast<int>((lo.x - p.x) / cell));
        const int r0 = std::max(0, static_cast<int>((lo.y - p.y) / cell));
        const float right = std::min(p.x + s.x, hi.x);
        const float bottom = std::min(p.y + s.y, hi.y);
        for (int r = r0; p.y + r * cell < bottom; ++r) {
            for (int c = c0; p.x + c * cell < right; ++c) {
                const ImVec2 a(p.x + c * cell, p.y + r * cell);
                const ImVec2 b(std::min(a.x + cell, p.x + s.x), std::min(a.y + cell, p.y + s.y));
                dl->AddRectFilled(a, b, ((r + c) & 1)
                                            ? IM_COL32(48, 53, 64, 255)
                                            : IM_COL32(34, 38, 46, 255));
            }
        }
    }

    static std::vector<stbi_uc> downsampleHalf(const std::vector<stbi_uc> &src,
                                               int srcW, int srcH,
                                               int dstW, int dstH) {
        std::vector<stbi_uc> dst(static_cast<size_t>(dstW) * dstH * 4);
        for (int y = 0; y < dstH; ++y) {
            const int sy = std::min(y * 2, srcH - 1);
            for (int x = 0; x < dstW; ++x) {
                const int sx = std::min(x * 2, srcH > 0 ? srcW - 1 : 0);
                const size_t si = (static_cast<size_t>(sy) * srcW + sx) * 4;
                const size_t di = (static_cast<size_t>(y) * dstW + x) * 4;
                dst[di + 0] = src[si + 0];
                dst[di + 1] = src[si + 1];
                dst[di + 2] = src[si + 2];
                dst[di + 3] = src[si + 3];
            }
        }
        return dst;
    }

    static const Texture &load(const std::filesystem::path &path, const std::string &key) {
        Texture &t = cache()[key];

        std::error_code ec;
        const auto time = std::filesystem::last_write_time(path, ec);
        if (ec) {
            if (t.id == 0) t.error = "File not found: " + path.string();
            return t;
        }

        const auto bytes = std::filesystem::file_size(path, ec);
        if (ec) {
            if (t.id == 0) t.error = "Unable to read file size: " + path.string();
            return t;
        }

        if (bytes == 0) {
            if (t.id == 0) t.error = "File is empty: " + path.string();
            return t;
        }

        if (t.tried && time == t.time && bytes == t.bytes) {
            return t;
        }

        int w = 0, h = 0, channels = 0;
        stbi_uc *data = stbi_load(path.string().c_str(), &w, &h, &channels, 4);
        if (!data) {
            const char *why = stbi_failure_reason();
            // Do not mark transient/partial writes as permanently tried so a later frame retries.
            t.error = std::string("Failed to decode PNG: ") + (why ? why : "unknown error");
            return t;
        }

        t.tried = true;
        t.time = time;
        t.bytes = bytes;
        t.error.clear();

        std::vector<stbi_uc> pixels(data, data + static_cast<size_t>(w) * h * 4);
        stbi_image_free(data);

        GLint limit = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
        int tw = w;
        int th = h;
        while (limit > 0 && (tw > limit || th > limit)) {
            const int nw = std::max(1, tw / 2);
            const int nh = std::max(1, th / 2);
            pixels = downsampleHalf(pixels, tw, th, nw, nh);
            tw = nw;
            th = nh;
        }

        GLint previous = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
        if (t.id == 0) glGenTextures(1, &t.id);
        glBindTexture(GL_TEXTURE_2D, t.id);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
#ifdef __APPLE__
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
#endif
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));

        t.width = w;
        t.height = h;
        return t;
    }
};
