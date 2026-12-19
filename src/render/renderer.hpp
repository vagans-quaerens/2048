#pragma once

#include <memory>
#include <string>
#include <vector>

namespace vq::game {
class Game;
}

namespace vq::render {

class Renderer {
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // Initializes GL resources using the given TrueType font bytes.
    // Requires a current OpenGL 3.3 core or OpenGL ES 3 context.
    bool init(const std::vector<unsigned char>& font_bytes, std::string& error);
    void render(const vq::game::Game& game, int width, int height);

    // Releases GL resources. Must be called while the GL context is current.
    void shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace vq::render
