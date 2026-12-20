// Lyric text rendering with no font library: GDI loads the embedded .otf out
// of memory and rasterises each line once into a texture, which the GPU then
// draws as a glowing quad. Whole lines are cached rather than glyphs, so the
// shaping and kerning are whatever the font designer intended.
#pragma once

#include <string>
#include <unordered_map>

#include "gl46.h"
#include "math3d.h"
#include "shader.h"

class TextRenderer {
public:
    TextRenderer() = default;
    ~TextRenderer();
    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;

    bool init();
    void shutdown();

    // Registers a font held in memory. `error` is filled on failure.
    bool loadFont(const void* data, std::size_t bytes, std::string& error);
    const std::string& fontFamily() const { return family_; }
    bool ready() const { return fontHandle_ != nullptr && program_.valid(); }

    struct Line {
        GLuint texture = 0;
        int width = 0;
        int height = 0;
        int pad = 0;       // transparent margin left for the glow
    };

    // Rasterises (once) and returns a cached line. Null if the font is missing.
    const Line* line(const std::string& text);

    // Stamps a line flat into the snow at `centre`. `worldHeight` is the cap
    // height in metres, `cover` how far the falling snow has filled it in.
    // Draws a line in screen space, right-aligned at `rightEdge` with its
    // baseline centred on `centreY` (both 0..1, origin bottom left).
    // `heightFrac` is the glyph height as a fraction of the screen height and
    // `snow` how much settled snow it is carrying.
    // `extraBelow` extends the quad downwards (as a fraction of the screen
    // height) to give shed snow room to keep falling past the line below.
    void drawScreen(const Line& line, int screenW, int screenH, float rightEdge, float centreY,
                    float heightFrac, float opacity, float snow, float extraBelow, float time);

    bool reloadShader() { return program_.reload(); }

private:
    void* fontHandle_ = nullptr;  // HANDLE from AddFontMemResourceEx
    std::string family_;
    int renderHeight_ = 128;      // rasterisation size; scaled on the GPU
    int charWidth_ = 0;           // widened glyph width; 0 = the font's own
    Shader program_;
    GLuint vao_ = 0;
    std::unordered_map<std::string, Line> cache_;
};
