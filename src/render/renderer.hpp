#pragma once

#include <memory>
#include <string>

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

    bool init(const std::string& font_path, std::string& error);
    void render(const vq::game::Game& game, int width, int height);
    void shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace vq::render
