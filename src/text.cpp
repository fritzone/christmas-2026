#include "text.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

std::uint16_t readU16(const unsigned char* p) {
    return static_cast<std::uint16_t>((p[0] << 8) | p[1]);
}
std::uint32_t readU32(const unsigned char* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

// Pulls the family name out of the sfnt 'name' table. AddFontMemResourceEx
// installs a font but will not tell you what it is called, and CreateFont needs
// the name, so we read it from the file ourselves.
bool readFontFamily(const unsigned char* data, std::size_t size, std::string& out) {
    if (size < 12) return false;
    const std::uint16_t numTables = readU16(data + 4);
    const std::size_t directoryEnd = 12 + static_cast<std::size_t>(numTables) * 16;
    if (directoryEnd > size) return false;

    std::size_t nameOffset = 0, nameLength = 0;
    for (std::uint16_t i = 0; i < numTables; ++i) {
        const unsigned char* rec = data + 12 + static_cast<std::size_t>(i) * 16;
        if (std::memcmp(rec, "name", 4) == 0) {
            nameOffset = readU32(rec + 8);
            nameLength = readU32(rec + 12);
            break;
        }
    }
    if (nameOffset == 0 || nameOffset + 6 > size || nameOffset + nameLength > size) return false;

    const unsigned char* table = data + nameOffset;
    const std::uint16_t count = readU16(table + 2);
    const std::uint16_t stringArea = readU16(table + 4);
    if (6 + static_cast<std::size_t>(count) * 12 > nameLength) return false;

    std::string best;
    int bestScore = -1;
    for (std::uint16_t i = 0; i < count; ++i) {
        const unsigned char* rec = table + 6 + static_cast<std::size_t>(i) * 12;
        const std::uint16_t platform = readU16(rec + 0);
        const std::uint16_t nameId = readU16(rec + 6);
        const std::uint16_t length = readU16(rec + 8);
        const std::uint16_t offset = readU16(rec + 10);
        if (nameId != 1) continue;  // 1 = font family
        const std::size_t at = nameOffset + stringArea + offset;
        if (at + length > size) continue;

        std::string value;
        if (platform == 3) {  // Windows: UTF-16BE
            for (std::uint16_t b = 0; b + 1 < length; b += 2) {
                const std::uint16_t ch = readU16(data + at + b);
                value.push_back(ch < 128 ? static_cast<char>(ch) : '?');
            }
        } else {  // Macintosh and friends: single byte
            value.assign(reinterpret_cast<const char*>(data + at), length);
        }
        if (value.empty()) continue;
        const int score = (platform == 3) ? 2 : 1;  // prefer the Windows record
        if (score > bestScore) {
            bestScore = score;
            best = value;
        }
    }
    if (best.empty()) return false;
    out = best;
    return true;
}

}  // namespace

TextRenderer::~TextRenderer() { shutdown(); }

bool TextRenderer::init() {
    if (!program_.loadGraphics("text.vert", "text.frag")) return false;
    if (!vao_) glGenVertexArrays(1, &vao_);
    return true;
}

void TextRenderer::shutdown() {
    for (auto& entry : cache_) {
        if (entry.second.texture) glDeleteTextures(1, &entry.second.texture);
    }
    cache_.clear();
    if (vao_) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    if (fontHandle_) {
        RemoveFontMemResourceEx(static_cast<HANDLE>(fontHandle_));
        fontHandle_ = nullptr;
    }
}

bool TextRenderer::loadFont(const void* data, std::size_t bytes, std::string& error) {
    if (!data || bytes < 12) {
        error = "font resource missing or too small";
        return false;
    }
    if (!readFontFamily(static_cast<const unsigned char*>(data), bytes, family_)) {
        error = "could not read the family name from the font";
        return false;
    }
    DWORD installed = 0;
    HANDLE handle = AddFontMemResourceEx(const_cast<void*>(data), static_cast<DWORD>(bytes),
                                         nullptr, &installed);
    if (!handle || installed == 0) {
        error = "AddFontMemResourceEx rejected the font";
        return false;
    }
    fontHandle_ = handle;

    // Ask GDI for slightly wider letterforms. The widening has to be done at
    // the outline, by giving CreateFont a non-zero width, rather than by
    // stretching the bitmap afterwards, which would only blur it. The face's
    // own average width is measured first so the factor means something.
    if (HDC probe = CreateCompatibleDC(nullptr)) {
        if (HFONT natural = CreateFontA(-renderHeight_, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        ANTIALIASED_QUALITY, DEFAULT_PITCH, family_.c_str())) {
            HGDIOBJ previous = SelectObject(probe, natural);
            TEXTMETRICA tm = {};
            if (GetTextMetricsA(probe, &tm) && tm.tmAveCharWidth > 0) {
                charWidth_ = static_cast<int>(std::lround(tm.tmAveCharWidth * 1.16));
            }
            SelectObject(probe, previous);
            DeleteObject(natural);
        }
        DeleteDC(probe);
    }
    return true;
}

const TextRenderer::Line* TextRenderer::line(const std::string& text) {
    auto cached = cache_.find(text);
    if (cached != cache_.end()) return &cached->second;
    if (!fontHandle_ || text.empty()) return nullptr;

    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return nullptr;

    HFONT font = CreateFontA(-renderHeight_, charWidth_, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH, family_.c_str());
    if (!font) {
        DeleteDC(dc);
        return nullptr;
    }
    HGDIOBJ oldFont = SelectObject(dc, font);

    SIZE extent = {};
    GetTextExtentPoint32A(dc, text.c_str(), static_cast<int>(text.size()), &extent);
    // Script faces routinely overhang their advance width, and the glow needs
    // room as well, so the bitmap is generously padded.
    const int pad = renderHeight_ / 2;
    const int width = extent.cx + pad * 2;
    const int height = extent.cy + pad * 2;

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;  // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!bitmap || !pixels) {
        SelectObject(dc, oldFont);
        DeleteObject(font);
        DeleteDC(dc);
        return nullptr;
    }
    HGDIOBJ oldBitmap = SelectObject(dc, bitmap);

    RECT all = {0, 0, width, height};
    FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    TextOutA(dc, pad, pad, text.c_str(), static_cast<int>(text.size()));
    GdiFlush();

    // White on black, so any channel is the coverage; store it as alpha.
    std::vector<unsigned char> rgba(static_cast<std::size_t>(width) * height * 4);
    const auto* src = static_cast<const unsigned char*>(pixels);
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * height; ++i) {
        const unsigned char coverage = src[i * 4];  // BGRA, all three equal here
        rgba[i * 4 + 0] = 255;
        rgba[i * 4 + 1] = 255;
        rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = coverage;
    }

    SelectObject(dc, oldBitmap);
    SelectObject(dc, oldFont);
    DeleteObject(bitmap);
    DeleteObject(font);
    DeleteDC(dc);

    Line out;
    out.width = width;
    out.height = height;
    out.pad = pad;
    glGenTextures(1, &out.texture);
    glBindTexture(GL_TEXTURE_2D, out.texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    return &cache_.emplace(text, out).first->second;
}

void TextRenderer::drawScreen(const Line& line, int screenW, int screenH, float rightEdge,
                              float centreY, float heightFrac, float opacity, float snow,
                              float extraBelow, float time) {
    if (!line.texture || opacity <= 0.001f || !program_.valid()) return;

    // Scale from the glyph body rather than the padded bitmap, so the
    // requested height means the letters and not the margins.
    const float bodyPixels = static_cast<float>(line.height - line.pad * 2);
    if (bodyPixels < 1.0f) return;
    const float scale = heightFrac * static_cast<float>(screenH) / bodyPixels;
    const float quadW = static_cast<float>(line.width) * scale / static_cast<float>(screenW);
    const float quadH = static_cast<float>(line.height) * scale / static_cast<float>(screenH);

    // The quad is taller than the glyphs so shed snow has somewhere to go.
    // Sampling past the bottom of the texture lands in its transparent
    // padding, so the letters themselves are unaffected.
    const float totalH = quadH + m3::maxf(extraBelow, 0.0f);
    const float vScale = (quadH > 1e-6f) ? totalH / quadH : 1.0f;

    program_.use();
    program_.set("uRect", rightEdge - quadW, centreY - quadH * 0.5f - m3::maxf(extraBelow, 0.0f));
    program_.set("uSize", quadW, totalH);
    program_.set("uVScale", vScale);
    program_.set("uTime", time);
    program_.set("uOpacity", opacity);
    program_.set("uSnow", snow);
    program_.set("uAspect", static_cast<float>(line.width) / static_cast<float>(line.height));
    program_.set("uPad", static_cast<float>(line.pad) / static_cast<float>(line.height));
    program_.set("uTexel", 1.0f / static_cast<float>(line.width),
                 1.0f / static_cast<float>(line.height));
    program_.set("uText", 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, line.texture);

    glEnable(GL_BLEND);
    // The shader writes premultiplied alpha.
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);
}
