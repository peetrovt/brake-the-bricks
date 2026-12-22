#include "graphics/Renderer.h"

#include "core/GameConstants.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb/stb_truetype.h"

// GLFW pulls in the system GL/gl.h with whatever it needs first (on Windows that header wants windows.h).
#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <unordered_map>
#include <vector>

// Windows' GL/gl.h stops at OpenGL 1.1; these are 1.2 and 1.4 names the driver supports anyway.
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_GENERATE_MIPMAP
#define GL_GENERATE_MIPMAP 0x8191
#endif

namespace gfx {
namespace {

constexpr float kVirtualWidth = btb::kFieldWidth;
constexpr float kVirtualHeight = btb::kFieldHeight;
constexpr float kPi = 3.14159265358979f;
constexpr int kCircleSegments = 32;

constexpr int kFirstFontChar = 32;
constexpr int kAsciiGlyphs = 95;
constexpr int kTimesChar = 0xD7;  // the multiplication sign in Latin-1, written "\xD7" in strings
constexpr float kFontBakeSize = 96.0f;  // a little above the largest message
constexpr int kFontAtlasSize = 1024;
constexpr int kFontPadding = 4;  // keeps neighbouring glyphs from bleeding together in the mipmaps

void color(const Color& c) { glColor4f(c.r, c.g, c.b, c.a); }

using Glyph = std::array<const char*, 7>;

const std::unordered_map<char, Glyph>& font() {
    static const std::unordered_map<char, Glyph> glyphs = {
        {'A', {"01110", "10001", "10001", "11111", "10001", "10001", "10001"}},
        {'B', {"11110", "10001", "10001", "11110", "10001", "10001", "11110"}},
        {'C', {"01110", "10001", "10000", "10000", "10000", "10001", "01110"}},
        {'D', {"11110", "10001", "10001", "10001", "10001", "10001", "11110"}},
        {'E', {"11111", "10000", "10000", "11110", "10000", "10000", "11111"}},
        {'F', {"11111", "10000", "10000", "11110", "10000", "10000", "10000"}},
        {'G', {"01110", "10001", "10000", "10111", "10001", "10001", "01111"}},
        {'H', {"10001", "10001", "10001", "11111", "10001", "10001", "10001"}},
        {'I', {"01110", "00100", "00100", "00100", "00100", "00100", "01110"}},
        {'J', {"00111", "00010", "00010", "00010", "00010", "10010", "01100"}},
        {'K', {"10001", "10010", "10100", "11000", "10100", "10010", "10001"}},
        {'L', {"10000", "10000", "10000", "10000", "10000", "10000", "11111"}},
        {'M', {"10001", "11011", "10101", "10101", "10001", "10001", "10001"}},
        {'N', {"10001", "10001", "11001", "10101", "10011", "10001", "10001"}},
        {'O', {"01110", "10001", "10001", "10001", "10001", "10001", "01110"}},
        {'P', {"11110", "10001", "10001", "11110", "10000", "10000", "10000"}},
        {'Q', {"01110", "10001", "10001", "10001", "10101", "10010", "01101"}},
        {'R', {"11110", "10001", "10001", "11110", "10100", "10010", "10001"}},
        {'S', {"01111", "10000", "10000", "01110", "00001", "00001", "11110"}},
        {'T', {"11111", "00100", "00100", "00100", "00100", "00100", "00100"}},
        {'U', {"10001", "10001", "10001", "10001", "10001", "10001", "01110"}},
        {'V', {"10001", "10001", "10001", "10001", "10001", "01010", "00100"}},
        {'W', {"10001", "10001", "10001", "10101", "10101", "10101", "01010"}},
        {'X', {"10001", "10001", "01010", "00100", "01010", "10001", "10001"}},
        {'Y', {"10001", "10001", "01010", "00100", "00100", "00100", "00100"}},
        {'Z', {"11111", "00001", "00010", "00100", "01000", "10000", "11111"}},
        {'0', {"01110", "10001", "10011", "10101", "11001", "10001", "01110"}},
        {'1', {"00100", "01100", "00100", "00100", "00100", "00100", "01110"}},
        {'2', {"01110", "10001", "00001", "00010", "00100", "01000", "11111"}},
        {'3', {"11111", "00010", "00100", "00010", "00001", "10001", "01110"}},
        {'4', {"00010", "00110", "01010", "10010", "11111", "00010", "00010"}},
        {'5', {"11111", "10000", "11110", "00001", "00001", "10001", "01110"}},
        {'6', {"00110", "01000", "10000", "11110", "10001", "10001", "01110"}},
        {'7', {"11111", "00001", "00010", "00100", "01000", "01000", "01000"}},
        {'8', {"01110", "10001", "10001", "01110", "10001", "10001", "01110"}},
        {'9', {"01110", "10001", "10001", "01111", "00001", "00010", "01100"}},
        {':', {"00000", "01100", "01100", "00000", "01100", "01100", "00000"}},
        {'-', {"00000", "00000", "00000", "11111", "00000", "00000", "00000"}},
        {'.', {"00000", "00000", "00000", "00000", "00000", "01100", "01100"}},
        {'!', {"00100", "00100", "00100", "00100", "00100", "00000", "00100"}},
        {'/', {"00001", "00010", "00010", "00100", "01000", "01000", "10000"}},
        {'+', {"00000", "00100", "00100", "11111", "00100", "00100", "00000"}},
        {',', {"00000", "00000", "00000", "00000", "01100", "00100", "01000"}},
        {'(', {"00010", "00100", "01000", "01000", "01000", "00100", "00010"}},
        {')', {"01000", "00100", "00010", "00010", "00010", "00100", "01000"}},
    };
    return glyphs;
}

void drawGlyphs(const std::string& text, float x, float y, float scale) {
    const auto& glyphs = font();
    glBegin(GL_QUADS);
    for (size_t i = 0; i < text.size(); ++i) {
        auto it = glyphs.find(static_cast<char>(std::toupper(static_cast<unsigned char>(text[i]))));
        if (it == glyphs.end()) {
            continue;
        }
        float glyphX = x + i * 6.0f * scale;
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (it->second[row][col] != '1') {
                    continue;
                }
                float px = glyphX + col * scale;
                float py = y + row * scale;
                glVertex2f(px, py);
                glVertex2f(px + scale, py);
                glVertex2f(px + scale, py + scale);
                glVertex2f(px, py + scale);
            }
        }
    }
    glEnd();
}

// Textures are premultiplied, so additive blending only has to drop the "cover what is behind" term.
void beginTextured(const Texture& texture, float alpha, Blend blend) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture.id());
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBlendFunc(GL_ONE, blend == Blend::Additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(alpha, alpha, alpha, alpha);
    glBegin(GL_QUADS);
}

void endTextured() {
    glEnd();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

}  // namespace

void beginFrame(int framebufferWidth, int framebufferHeight) {
    framebufferWidth = std::max(framebufferWidth, 1);
    framebufferHeight = std::max(framebufferHeight, 1);

    float scale = std::min(framebufferWidth / kVirtualWidth, framebufferHeight / kVirtualHeight);
    int width = static_cast<int>(std::lround(kVirtualWidth * scale));
    int height = static_cast<int>(std::lround(kVirtualHeight * scale));

    glViewport(0, 0, framebufferWidth, framebufferHeight);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glViewport((framebufferWidth - width) / 2, (framebufferHeight - height) / 2, width, height);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, kVirtualWidth, kVirtualHeight, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

Point toField(double windowX, double windowY, int windowWidth, int windowHeight) {
    const float width = static_cast<float>(std::max(windowWidth, 1));
    const float height = static_cast<float>(std::max(windowHeight, 1));
    const float scale = std::min(width / kVirtualWidth, height / kVirtualHeight);
    return {(static_cast<float>(windowX) - width * 0.5f) / scale + kVirtualWidth * 0.5f,
            (static_cast<float>(windowY) - height * 0.5f) / scale + kVirtualHeight * 0.5f};
}

void fillRect(const Rect& rect, const Color& c) {
    color(c);
    glBegin(GL_QUADS);
    glVertex2f(rect.x, rect.y);
    glVertex2f(rect.x + rect.w, rect.y);
    glVertex2f(rect.x + rect.w, rect.y + rect.h);
    glVertex2f(rect.x, rect.y + rect.h);
    glEnd();
}

void fillCircle(float cx, float cy, float radius, const Color& c) {
    color(c);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx, cy);
    for (int i = 0; i <= kCircleSegments; ++i) {
        float angle = 2.0f * kPi * i / kCircleSegments;
        glVertex2f(cx + std::cos(angle) * radius, cy + std::sin(angle) * radius);
    }
    glEnd();
}

Texture::Texture(const std::string& path) {
    int channels = 0;
    stbi_uc* pixels = stbi_load(path.c_str(), &width_, &height_, &channels, 4);
    if (!pixels) {
        throw std::runtime_error("Cannot load image " + path + ": " + stbi_failure_reason());
    }
    // Premultiplied alpha, so filtering never bleeds the colour of transparent pixels into the edges.
    for (size_t i = 0; i < static_cast<size_t>(width_) * height_ * 4; i += 4) {
        for (int c = 0; c < 3; ++c) {
            pixels[i + c] = static_cast<stbi_uc>((pixels[i + c] * pixels[i + 3] + 127) / 255);
        }
    }

    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Mipmaps keep the Full HD art smooth in a smaller window.
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width_, height_, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(pixels);
}

Texture::~Texture() {
    glDeleteTextures(1, &id_);
}

void setOffset(float x, float y) {
    glLoadIdentity();
    glTranslatef(x, y, 0.0f);
}

void drawImage(const Texture& texture, const Rect& dest, float alpha, Blend blend) {
    beginTextured(texture, alpha, blend);
    glTexCoord2f(0.0f, 0.0f);
    glVertex2f(dest.x, dest.y);
    glTexCoord2f(1.0f, 0.0f);
    glVertex2f(dest.x + dest.w, dest.y);
    glTexCoord2f(1.0f, 1.0f);
    glVertex2f(dest.x + dest.w, dest.y + dest.h);
    glTexCoord2f(0.0f, 1.0f);
    glVertex2f(dest.x, dest.y + dest.h);
    endTextured();
}

void drawRegion(const Texture& texture, const Rect& source, float x, float y, float anchorX, float anchorY,
                float rotation, Blend blend) {
    const float c = std::cos(rotation);
    const float s = std::sin(rotation);
    auto corner = [&](float u, float v) {
        const float px = u * source.w - anchorX;
        const float py = v * source.h - anchorY;
        glTexCoord2f((source.x + u * source.w) / texture.width(), (source.y + v * source.h) / texture.height());
        glVertex2f(x + px * c - py * s, y + px * s + py * c);
    };
    beginTextured(texture, 1.0f, blend);
    corner(0.0f, 0.0f);
    corner(1.0f, 0.0f);
    corner(1.0f, 1.0f);
    corner(0.0f, 1.0f);
    endTextured();
}

float textWidth(const std::string& text, float scale) {
    if (text.empty()) {
        return 0.0f;
    }
    return (text.size() * 6.0f - 1.0f) * scale;
}

void drawText(const std::string& text, float x, float y, float scale, const Color& c) {
    float shadow = std::max(1.0f, scale * 0.5f);
    color({0.0f, 0.0f, 0.0f, 0.7f * c.a});
    drawGlyphs(text, x + shadow, y + shadow, scale);
    color(c);
    drawGlyphs(text, x, y, scale);
}

Font::Font(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open font " + path);
    }
    const std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    std::vector<unsigned char> atlas(static_cast<size_t>(kFontAtlasSize) * kFontAtlasSize);
    std::array<stbtt_packedchar, std::tuple_size<decltype(glyphs_)>::value> packed;
    stbtt_pack_context context;
    if (!stbtt_PackBegin(&context, atlas.data(), kFontAtlasSize, kFontAtlasSize, 0, kFontPadding, nullptr)) {
        throw std::runtime_error("Cannot bake font " + path);
    }
    const bool baked =
        stbtt_PackFontRange(&context, data.data(), 0, kFontBakeSize, kFirstFontChar, kAsciiGlyphs, packed.data()) &&
        stbtt_PackFontRange(&context, data.data(), 0, kFontBakeSize, kTimesChar, 1, &packed[kAsciiGlyphs]);
    stbtt_PackEnd(&context);
    if (!baked) {
        throw std::runtime_error("Cannot bake font " + path);
    }

    float descent = 0.0f;
    float lineGap = 0.0f;
    stbtt_GetScaledFontVMetrics(data.data(), 0, kFontBakeSize, &ascent_, &descent, &lineGap);
    for (size_t i = 0; i < packed.size(); ++i) {
        float penX = 0.0f;
        float penY = 0.0f;
        stbtt_aligned_quad q;
        stbtt_GetPackedQuad(packed.data(), kFontAtlasSize, kFontAtlasSize, static_cast<int>(i), &penX, &penY, &q, 0);
        glyphs_[i] = {q.x0, q.y0, q.x1, q.y1, q.s0, q.t0, q.s1, q.t1, penX};
    }

    glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, kFontAtlasSize, kFontAtlasSize, 0, GL_ALPHA, GL_UNSIGNED_BYTE,
                 atlas.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

Font::~Font() {
    glDeleteTextures(1, &id_);
}

const Font::Glyph* Font::glyph(char c) const {
    const int code = static_cast<unsigned char>(c);
    if (code == kTimesChar) {
        return &glyphs_[kAsciiGlyphs];
    }
    const int index = code - kFirstFontChar;
    if (index < 0 || index >= kAsciiGlyphs) {
        return nullptr;
    }
    return &glyphs_[index];
}

float Font::width(const std::string& text, float size) const {
    float pen = 0.0f;
    for (char c : text) {
        if (const Glyph* g = glyph(c)) {
            pen += g->advance;
        }
    }
    return pen * size / kFontBakeSize;
}

void Font::drawGlyphs(const std::string& text, float x, float baseline, float ratio) const {
    glBegin(GL_QUADS);
    for (char c : text) {
        const Glyph* g = glyph(c);
        if (!g) {
            continue;
        }
        glTexCoord2f(g->u0, g->v0);
        glVertex2f(x + g->x0 * ratio, baseline + g->y0 * ratio);
        glTexCoord2f(g->u1, g->v0);
        glVertex2f(x + g->x1 * ratio, baseline + g->y0 * ratio);
        glTexCoord2f(g->u1, g->v1);
        glVertex2f(x + g->x1 * ratio, baseline + g->y1 * ratio);
        glTexCoord2f(g->u0, g->v1);
        glVertex2f(x + g->x0 * ratio, baseline + g->y1 * ratio);
        x += g->advance * ratio;
    }
    glEnd();
}

void Font::draw(const std::string& text, float x, float y, float size, const Color& c) const {
    const float ratio = size / kFontBakeSize;
    const float baseline = y + ascent_ * ratio;
    const float shadow = std::max(1.0f, size / 14.0f);

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    color({0.0f, 0.0f, 0.0f, 0.7f * c.a});
    drawGlyphs(text, x + shadow, baseline + shadow, ratio);
    color(c);
    drawGlyphs(text, x, baseline, ratio);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

}  // namespace gfx
