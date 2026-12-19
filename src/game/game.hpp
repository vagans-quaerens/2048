#pragma once

#include <array>
#include <cstdint>

namespace vq::game {

using Grid = std::array<std::array<int, 4>, 4>;

enum class Direction { Up, Down, Left, Right };
enum class Status { Playing, Won, Lost };

struct MoveResult {
    bool moved = false;
    int gained = 0;
};

Grid empty_grid();
bool can_move(const Grid& grid);

class Game {
public:
    explicit Game(std::uint64_t seed = 0);

    void reset();
    void reset(std::uint64_t seed);
    MoveResult move(Direction direction);
    void continue_after_win();

    const Grid& grid() const { return grid_; }
    int score() const { return score_; }
    int best_score() const { return best_; }
    Status status() const { return status_; }

    // Test helper: builds a board without spawning initial tiles.
    static Game from_grid(const Grid& grid, int score = 0, Status status = Status::Playing);

private:
    Grid grid_{};
    int score_ = 0;
    int best_ = 0;
    Status status_ = Status::Playing;
    bool won_once_ = false;
    std::uint64_t rng_ = 0;

    std::uint32_t next_random();
    void spawn_tile();
    void update_status_after_move();
};

} // namespace vq::game
