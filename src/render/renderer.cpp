#include "render/renderer.hpp"

#include <glad/gl.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "game/game.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <expected>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

constexpr int kAtlasWidth = 1024;
constexpr int kAtlasHeight = 1024;
constexpr int kFirstChar = 32;
constexpr int kNumChars = 96; // ASCII 32..127; 127 maps to '?'
constexpr float kBakedPixelHeight = 64.0f;

struct Color {
    float r;
    float g;
    float b;
    float a;
};

Color hex(std::uint32_t rgb, float alpha = 1.0f) {
    return Color{static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                 static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                 static_cast<float>(rgb & 0xFF) / 255.0f, alpha};
}

const Color kBackground = hex(0xFAF8EF);
const Color kBoard = hex(0xBBADA0);
const Color kEmptyCell = hex(0xCDC1B4);
const Color kDarkText = hex(0x776E65);
const Color kLightText = hex(0xF9F6F2);
const Color kLabelText = hex(0xEEE4DA);
const Color kOverlay = hex(0xEEE4DA, 0.78f);

Color tile_color(int value) {
    switch (value) {
    case 2:
        return hex(0xEEE4DA);
    case 4:
        return hex(0xEDE0C8);
    case 8:
        return hex(0xF2B179);
    case 16:
        return hex(0xF59563);
    case 32:
        return hex(0xF67C5F);
    case 64:
        return hex(0xF65E3B);
    case 128:
        return hex(0xEDCF72);
    case 256:
        return hex(0xEDCC61);
    case 512:
        return hex(0xEDC850);
    case 1024:
        return hex(0xEDC53F);
    case 2048:
        return hex(0xEDC22E);
    default:
        return hex(0x3C3A32);
    }
}

Color tile_text_color(int value) {
    return value <= 4 ? kDarkText : kLightText;
}

const char* kShapeVertexSrc = R"GLSL(
#version 330 core
layout(location = 0) in vec2 a_pos;
uniform vec4 u_rect;
uniform vec2 u_viewport;
out vec2 v_local;
void main() {
    vec2 p = u_rect.xy + a_pos * u_rect.zw;
    vec2 clip = vec2(p.x / u_viewport.x * 2.0 - 1.0,
                     1.0 - p.y / u_viewport.y * 2.0);
    gl_Position = vec4(clip, 0.0, 1.0);
    v_local = a_pos;
}
)GLSL";

const char* kShapeFragmentSrc = R"GLSL(
#version 330 core
in vec2 v_local;
uniform vec2 u_rect_size;
uniform float u_radius;
uniform vec4 u_color;
out vec4 out_color;
void main() {
    vec2 p = (v_local - 0.5) * u_rect_size;
    float r = min(u_radius, min(u_rect_size.x, u_rect_size.y) * 0.5);
    vec2 q = abs(p) - (u_rect_size * 0.5 - r);
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    float aa = max(fwidth(d), 0.0001);
    float alpha = 1.0 - smoothstep(-aa, aa, d);
    out_color = vec4(u_color.rgb, u_color.a * alpha);
}
)GLSL";

const char* kTextVertexSrc = R"GLSL(
#version 330 core
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
uniform vec2 u_viewport;
out vec2 v_uv;
void main() {
    vec2 clip = vec2(a_pos.x / u_viewport.x * 2.0 - 1.0,
                     1.0 - a_pos.y / u_viewport.y * 2.0);
    gl_Position = vec4(clip, 0.0, 1.0);
    v_uv = a_uv;
}
)GLSL";

const char* kTextFragmentSrc = R"GLSL(
#version 330 core
in vec2 v_uv;
uniform sampler2D u_atlas;
uniform vec4 u_color;
out vec4 out_color;
void main() {
    float alpha = texture(u_atlas, v_uv).r;
    out_color = vec4(u_color.rgb, u_color.a * alpha);
}
)GLSL";

[[nodiscard]] std::expected<GLuint, std::string> compile_shader(GLenum type,
                                                            const char* source) {
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok == GL_FALSE) {
        char log[2048];
        GLsizei len = 0;
        glGetShaderInfoLog(shader, sizeof(log) - 1, &len, log);
        log[len > 0 ? len : 0] = '\0';
        const std::string message = std::string("shader compile failed: ") + log;
        glDeleteShader(shader);
        return std::unexpected(message);
    }
    return shader;
}

[[nodiscard]] std::expected<GLuint, std::string> link_program(const char* vertex_src,
                                                            const char* fragment_src) {
    const auto vs = compile_shader(GL_VERTEX_SHADER, vertex_src);
    if (!vs) {
        return std::unexpected(vs.error());
    }
    const auto fs = compile_shader(GL_FRAGMENT_SHADER, fragment_src);
    if (!fs) {
        glDeleteShader(*vs);
        return std::unexpected(fs.error());
    }
    const GLuint program = glCreateProgram();
    glAttachShader(program, *vs);
    glAttachShader(program, *fs);
    glLinkProgram(program);
    glDeleteShader(*vs);
    glDeleteShader(*fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok == GL_FALSE) {
        char log[2048];
        GLsizei len = 0;
        glGetProgramInfoLog(program, sizeof(log) - 1, &len, log);
        log[len > 0 ? len : 0] = '\0';
        const std::string message = std::string("program link failed: ") + log;
        glDeleteProgram(program);
        return std::unexpected(message);
    }
    return program;
}

struct GlyphQuad {
    float x0, y0, x1, y1;
    float s0, t0, s1, t1;
};

struct TextLayout {
    std::vector<GlyphQuad> glyphs;
    float width = 0.0f;
    float min_y = 0.0f;
    float max_y = 0.0f;
};

enum class Align { Left, Center, Right };

} // namespace

namespace vq::render {

struct Renderer::Impl {
    GLuint shape_program = 0;
    GLuint shape_vao = 0;
    GLuint shape_vbo = 0;
    GLint shape_rect_loc = -1;
    GLint shape_size_loc = -1;
    GLint shape_radius_loc = -1;
    GLint shape_color_loc = -1;
    GLint shape_vp_loc = -1;

    GLuint text_program = 0;
    GLuint text_vao = 0;
    GLuint text_vbo = 0;
    GLuint atlas_texture = 0;
    GLint text_atlas_loc = -1;
    GLint text_color_loc = -1;
    GLint text_vp_loc = -1;

    std::array<stbtt_bakedchar, kNumChars> baked{};
    bool ready = false;

    void destroy() {
        if (shape_vbo != 0) {
            glDeleteBuffers(1, &shape_vbo);
            shape_vbo = 0;
        }
        if (shape_vao != 0) {
            glDeleteVertexArrays(1, &shape_vao);
            shape_vao = 0;
        }
        if (shape_program != 0) {
            glDeleteProgram(shape_program);
            shape_program = 0;
        }
        if (text_vbo != 0) {
            glDeleteBuffers(1, &text_vbo);
            text_vbo = 0;
        }
        if (text_vao != 0) {
            glDeleteVertexArrays(1, &text_vao);
            text_vao = 0;
        }
        if (text_program != 0) {
            glDeleteProgram(text_program);
            text_program = 0;
        }
        if (atlas_texture != 0) {
            glDeleteTextures(1, &atlas_texture);
            atlas_texture = 0;
        }
        ready = false;
    }

    [[nodiscard]] std::expected<void, std::string> initialize(const std::string& font_path) {
        const auto shape_result = link_program(kShapeVertexSrc, kShapeFragmentSrc);
        if (!shape_result) {
            return std::unexpected(shape_result.error());
        }
        shape_program = *shape_result;
        shape_rect_loc = glGetUniformLocation(shape_program, "u_rect");
        shape_size_loc = glGetUniformLocation(shape_program, "u_rect_size");
        shape_radius_loc = glGetUniformLocation(shape_program, "u_radius");
        shape_color_loc = glGetUniformLocation(shape_program, "u_color");
        shape_vp_loc = glGetUniformLocation(shape_program, "u_viewport");

        const auto text_result = link_program(kTextVertexSrc, kTextFragmentSrc);
        if (!text_result) {
            return std::unexpected(text_result.error());
        }
        text_program = *text_result;
        text_atlas_loc = glGetUniformLocation(text_program, "u_atlas");
        text_color_loc = glGetUniformLocation(text_program, "u_color");
        text_vp_loc = glGetUniformLocation(text_program, "u_viewport");

        // Unit quad for rounded rectangles.
        glGenVertexArrays(1, &shape_vao);
        glBindVertexArray(shape_vao);
        glGenBuffers(1, &shape_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, shape_vbo);
        const float quad[] = {
            0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f,
            1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f,
        };
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

        // Dynamic buffer for text vertices (position + uv).
        glGenVertexArrays(1, &text_vao);
        glBindVertexArray(text_vao);
        glGenBuffers(1, &text_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, text_vbo);
        glBufferData(GL_ARRAY_BUFFER, 6 * 4 * sizeof(float) * 128, nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                              reinterpret_cast<void*>(2 * sizeof(float)));
        glBindVertexArray(0);

        // Load font and bake ASCII atlas.
        std::ifstream file(font_path, std::ios::binary);
        if (!file) {
            return std::unexpected("could not open font file: " + font_path);
        }
        std::vector<unsigned char> font_bytes((std::istreambuf_iterator<char>(file)),
                                              std::istreambuf_iterator<char>());
        if (font_bytes.empty()) {
            return std::unexpected("font file is empty: " + font_path);
        }
        std::vector<unsigned char> bitmap(static_cast<size_t>(kAtlasWidth) * kAtlasHeight, 0);
        const int baked_rows = stbtt_BakeFontBitmap(
            font_bytes.data(), 0, kBakedPixelHeight, bitmap.data(), kAtlasWidth, kAtlasHeight,
            kFirstChar, kNumChars, baked.data());
        if (baked_rows <= 0) {
            return std::unexpected(
                "stbtt_BakeFontBitmap failed (font may be invalid or atlas too small)");
        }

        glGenTextures(1, &atlas_texture);
        glBindTexture(GL_TEXTURE_2D, atlas_texture);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, kAtlasWidth, kAtlasHeight, 0, GL_RED,
                     GL_UNSIGNED_BYTE, bitmap.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);

        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        ready = true;
        return {};
    }

    TextLayout layout_text(const std::string& text, float pixel_size) const {
        TextLayout layout;
        if (text.empty()) {
            return layout;
        }
        const float scale = pixel_size / kBakedPixelHeight;
        float x = 0.0f;
        float y = 0.0f;
        float min_y = 1e9f;
        float max_y = -1e9f;
        layout.glyphs.reserve(text.size());
        for (unsigned char raw_ch : text) {
            int ch = raw_ch;
            if (ch < kFirstChar || ch >= kFirstChar + kNumChars) {
                ch = '?';
            }
            stbtt_aligned_quad q{};
            stbtt_GetBakedQuad(baked.data(), kAtlasWidth, kAtlasHeight, ch - kFirstChar, &x, &y,
                               &q, 1);
            GlyphQuad g;
            g.x0 = q.x0 * scale;
            g.y0 = q.y0 * scale;
            g.x1 = q.x1 * scale;
            g.y1 = q.y1 * scale;
            g.s0 = q.s0;
            g.t0 = q.t0;
            g.s1 = q.s1;
            g.t1 = q.t1;
            // Ignore zero-area glyphs (such as spaces) for vertical bounds.
            if (g.x1 > g.x0 && g.y1 > g.y0) {
                min_y = std::min(min_y, g.y0);
                max_y = std::max(max_y, g.y1);
            }
            layout.glyphs.push_back(g);
        }
        layout.width = x * scale;
        if (min_y > max_y) {
            min_y = 0.0f;
            max_y = 0.0f;
        }
        layout.min_y = min_y;
        layout.max_y = max_y;
        return layout;
    }

    void draw_rect(float x, float y, float w, float h, float radius, const Color& color,
                   float viewport_w, float viewport_h) {
        glUseProgram(shape_program);
        glBindVertexArray(shape_vao);
        glUniform4f(shape_rect_loc, x, y, w, h);
        glUniform2f(shape_size_loc, w, h);
        glUniform1f(shape_radius_loc, radius);
        glUniform4f(shape_color_loc, color.r, color.g, color.b, color.a);
        glUniform2f(shape_vp_loc, viewport_w, viewport_h);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    void draw_text(float anchor_x, float center_y, const std::string& text, float pixel_size,
                   const Color& color, Align align, float viewport_w, float viewport_h) {
        const TextLayout layout = layout_text(text, pixel_size);
        if (layout.glyphs.empty()) {
            return;
        }
        float offset_x = anchor_x;
        if (align == Align::Center) {
            offset_x = anchor_x - layout.width * 0.5f;
        } else if (align == Align::Right) {
            offset_x = anchor_x - layout.width;
        }
        const float offset_y = center_y - (layout.min_y + layout.max_y) * 0.5f;

        std::vector<float> vertices;
        vertices.reserve(layout.glyphs.size() * 6 * 4);
        auto push = [&](float px, float py, float s, float t) {
            vertices.push_back(px);
            vertices.push_back(py);
            vertices.push_back(s);
            vertices.push_back(t);
        };
        for (const GlyphQuad& g : layout.glyphs) {
            if (g.x1 <= g.x0 || g.y1 <= g.y0) {
                continue;
            }
            const float x0 = offset_x + g.x0;
            const float y0 = offset_y + g.y0;
            const float x1 = offset_x + g.x1;
            const float y1 = offset_y + g.y1;
            push(x0, y0, g.s0, g.t0);
            push(x1, y0, g.s1, g.t0);
            push(x0, y1, g.s0, g.t1);
            push(x1, y0, g.s1, g.t0);
            push(x1, y1, g.s1, g.t1);
            push(x0, y1, g.s0, g.t1);
        }
        if (vertices.empty()) {
            return;
        }
        glUseProgram(text_program);
        glBindVertexArray(text_vao);
        glBindBuffer(GL_ARRAY_BUFFER, text_vbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                     vertices.data(), GL_DYNAMIC_DRAW);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, atlas_texture);
        glUniform1i(text_atlas_loc, 0);
        glUniform4f(text_color_loc, color.r, color.g, color.b, color.a);
        glUniform2f(text_vp_loc, viewport_w, viewport_h);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 4));
    }

    void draw_fit_text(float anchor_x, float center_y, const std::string& text,
                       float max_width, float initial_size, float min_size, const Color& color,
                       Align align, float viewport_w, float viewport_h) {
        float size = initial_size;
        float width = layout_text(text, size).width;
        while (width > max_width && size > min_size) {
            size = std::max(min_size, size * 0.92f);
            width = layout_text(text, size).width;
            if (size <= min_size) {
                break;
            }
        }
        draw_text(anchor_x, center_y, text, size, color, align, viewport_w, viewport_h);
    }

    void render(const vq::game::Game& game, int pixel_width, int pixel_height) {
        if (!ready || pixel_width <= 0 || pixel_height <= 0) {
            return;
        }
        const float w = static_cast<float>(pixel_width);
        const float h = static_cast<float>(pixel_height);
        glViewport(0, 0, pixel_width, pixel_height);
        glClearColor(kBackground.r, kBackground.g, kBackground.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        const float margin = std::clamp(std::min(w, h) * 0.04f, 12.0f, 32.0f);
        const float title_size = std::clamp(w * 0.105f, 30.0f, 68.0f);
        const float header_height = title_size * 1.25f + margin * 0.3f;
        const float avail_width = w - 2.0f * margin;
        const float avail_height = h - header_height - 2.0f * margin;
        const float board_size = std::max(40.0f, std::min(avail_width, avail_height));
        const float board_x = (w - board_size) * 0.5f;
        const float board_y = margin + header_height;

        const float title_width = layout_text("2048", title_size).width;
        const float header_top = margin;
        const float header_bottom = board_y - margin * 0.35f;
        const float header_center_y = (header_top + header_bottom) * 0.5f;

        // Title
        draw_text(board_x, header_center_y, "2048", title_size, kDarkText, Align::Left, w, h);

        // Score boxes on the right
        float box_width = std::clamp(w * 0.145f, 56.0f, 104.0f);
        const float box_gap = std::max(5.0f, box_width * 0.1f);
        const float max_boxes_width = std::max(60.0f, avail_width - title_width - 12.0f);
        if (box_width * 2.0f + box_gap > max_boxes_width) {
            box_width = std::max(28.0f, (max_boxes_width - box_gap) * 0.5f);
        }
        const float box_height = std::clamp(title_size * 0.95f, 36.0f, 76.0f);
        const float box_y = header_center_y - box_height * 0.5f;
        const float box2_x = board_x + board_size - box_width;
        const float box1_x = box2_x - box_gap - box_width;
        const float box_radius = box_height * 0.14f;
        const float label_size = std::max(9.0f, box_height * 0.22f);
        const float value_size = std::max(12.0f, box_height * 0.44f);

        const auto draw_score_box = [&](float bx, const char* label, int value) {
            draw_rect(bx, box_y, box_width, box_height, box_radius, kBoard, w, h);
            draw_fit_text(bx + box_width * 0.5f, box_y + box_height * 0.25f, label,
                          box_width - 8.0f, label_size, 7.0f, kLabelText, Align::Center, w, h);
            draw_fit_text(bx + box_width * 0.5f, box_y + box_height * 0.64f,
                          std::to_string(value), box_width - 10.0f, value_size, 9.0f,
                          kLightText, Align::Center, w, h);
        };
        draw_score_box(box1_x, "SCORE", game.score());
        draw_score_box(box2_x, "BEST", game.best_score());

        // Board
        draw_rect(board_x, board_y, board_size, board_size, board_size * 0.022f, kBoard, w, h);
        const float padding = board_size * 0.025f;
        const float gap = board_size * 0.025f;
        const float cell = (board_size - 2.0f * padding - 3.0f * gap) / 4.0f;
        const float cell_radius = cell * 0.085f;

        const auto& grid = game.grid();
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                const float x = board_x + padding + static_cast<float>(c) * (cell + gap);
                const float y = board_y + padding + static_cast<float>(r) * (cell + gap);
                const int value = grid[r][c];
                if (value == 0) {
                    draw_rect(x, y, cell, cell, cell_radius, kEmptyCell, w, h);
                    continue;
                }
                draw_rect(x, y, cell, cell, cell_radius, tile_color(value), w, h);
                const std::string text = std::to_string(value);
                const int digits = static_cast<int>(text.size());
                float font_size = cell * 0.46f;
                if (digits >= 3) {
                    font_size = cell * 0.38f;
                }
                if (digits >= 4) {
                    font_size = cell * 0.31f;
                }
                if (digits >= 5) {
                    font_size = cell * 0.25f;
                }
                draw_fit_text(x + cell * 0.5f, y + cell * 0.5f, text, cell * 0.82f, font_size,
                              8.0f, tile_text_color(value), Align::Center, w, h);
            }
        }

        // Win / loss overlay
        if (game.status() != vq::game::Status::Playing) {
            draw_rect(board_x, board_y, board_size, board_size, board_size * 0.022f, kOverlay,
                      w, h);
            const bool won = game.status() == vq::game::Status::Won;
            const float center_x = board_x + board_size * 0.5f;
            const float center_y = board_y + board_size * 0.5f;
            draw_fit_text(center_x, center_y - cell * 0.2f, won ? "YOU WIN!" : "GAME OVER",
                          board_size * 0.86f, cell * 0.32f, 12.0f, kDarkText, Align::Center,
                          w, h);
            const char* hint = won ? "Enter: keep going   R: restart" : "R: restart";
            draw_fit_text(center_x, center_y + cell * 0.38f, hint, board_size * 0.86f,
                          cell * 0.105f, 9.0f, kDarkText, Align::Center, w, h);
        }
    }
};

Renderer::Renderer() : impl_(std::make_unique<Impl>()) {}

Renderer::~Renderer() { shutdown(); }

std::expected<void, std::string> Renderer::init(const std::string& font_path) {
    if (impl_->ready) {
        return {};
    }
    if (auto initialized = impl_->initialize(font_path); !initialized) {
        impl_->destroy();
        return std::unexpected(initialized.error());
    }
    return {};
}

void Renderer::render(const vq::game::Game& game, int width, int height) {
    impl_->render(game, width, height);
}

void Renderer::shutdown() {
    if (impl_) {
        impl_->destroy();
    }
}

} // namespace vq::render
