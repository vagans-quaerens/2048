#include "game/game.hpp"

#include <algorithm>
#include <random>
#include <utility>
#include <vector>

namespace game2048 {

namespace {

bool slide_line_left(std::array<int, 4>& line, int& gained) {
    std::array<int, 4> out{0, 0, 0, 0};
    int write = 0;
    bool merged_previous = false;
    bool moved = false;

    for (int value : line) {
        if (value == 0) {
            continue;
        }
        if (write > 0 && out[write - 1] == value && !merged_previous) {
            out[write - 1] *= 2;
            gained += out[write - 1];
            merged_previous = true;
            moved = true;
        } else {
            out[write++] = value;
            merged_previous = false;
        }
    }

    for (int i = 0; i < 4; ++i) {
        if (out[i] != line[i]) {
            moved = true;
        }
    }
    line = out;
    return moved;
}

void transpose(Grid& grid) {
    for (int r = 0; r < 4; ++r) {
        for (int c = r + 1; c < 4; ++c) {
            std::swap(grid[r][c], grid[c][r]);
        }
    }
}

} // namespace

Grid empty_grid() {
    Grid grid{};
    for (auto& row : grid) {
        row.fill(0);
    }
    return grid;
}

bool can_move(const Grid& grid) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (grid[r][c] == 0) {
                return true;
            }
            if (c + 1 < 4 && grid[r][c] == grid[r][c + 1]) {
                return true;
            }
            if (r + 1 < 4 && grid[r][c] == grid[r + 1][c]) {
                return true;
            }
        }
    }
    return false;
}

Game::Game(std::uint64_t seed) : rng_(seed == 0 ? 0x9E3779B97F4A7C15ULL : seed) {
    reset();
}

void Game::reset() {
    // Keep the best score and reseed deterministically from the existing state.
    const std::uint64_t seed = rng_;
    rng_ = seed;
    score_ = 0;
    won_once_ = false;
    status_ = Status::Playing;
    grid_ = empty_grid();
    spawn_tile();
    spawn_tile();
}

void Game::reset(std::uint64_t seed) {
    rng_ = seed == 0 ? 0x9E3779B97F4A7C15ULL : seed;
    best_ = 0;
    reset();
}

Game Game::from_grid(const Grid& grid, int score, Status status) {
    Game game(1);
    game.grid_ = grid;
    game.score_ = score;
    game.best_ = score;
    game.status_ = status;
    game.won_once_ = (status == Status::Won);
    return game;
}

std::uint32_t Game::next_random() {
    // splitmix64: small, portable, and good enough for tile spawning.
    rng_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = rng_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return static_cast<std::uint32_t>((z ^ (z >> 31)) & 0xFFFFFFFFULL);
}

void Game::spawn_tile() {
    std::vector<std::pair<int, int>> empty;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            if (grid_[r][c] == 0) {
                empty.emplace_back(r, c);
            }
        }
    }
    if (empty.empty()) {
        return;
    }
    const std::uint32_t pos_roll = next_random();
    const std::uint32_t value_roll = next_random();
    const auto [r, c] = empty[pos_roll % empty.size()];
    grid_[r][c] = (value_roll % 10 == 0) ? 4 : 2;
}

void Game::update_status_after_move() {
    if (status_ == Status::Playing) {
        for (const auto& row : grid_) {
            for (int value : row) {
                if (value >= 2048 && !won_once_) {
                    won_once_ = true;
                    status_ = Status::Won;
                    break;
                }
            }
            if (status_ == Status::Won) {
                break;
            }
        }
    }
    if (status_ == Status::Playing && !can_move(grid_)) {
        status_ = Status::Lost;
    }
}

void Game::continue_after_win() {
    if (status_ == Status::Won) {
        status_ = Status::Playing;
        if (!can_move(grid_)) {
            status_ = Status::Lost;
        }
    }
}

MoveResult Game::move(Direction direction) {
    MoveResult result;
    if (status_ != Status::Playing) {
        return result;
    }

    Grid next = grid_;
    int gained = 0;
    bool moved = false;

    if (direction == Direction::Left || direction == Direction::Right) {
        for (auto& row : next) {
            std::array<int, 4> line = row;
            if (direction == Direction::Right) {
                std::reverse(line.begin(), line.end());
            }
            if (slide_line_left(line, gained)) {
                moved = true;
            }
            if (direction == Direction::Right) {
                std::reverse(line.begin(), line.end());
            }
            row = line;
        }
    } else {
        transpose(next);
        for (auto& row : next) {
            std::array<int, 4> line = row;
            if (direction == Direction::Down) {
                std::reverse(line.begin(), line.end());
            }
            if (slide_line_left(line, gained)) {
                moved = true;
            }
            if (direction == Direction::Down) {
                std::reverse(line.begin(), line.end());
            }
            row = line;
        }
        transpose(next);
    }

    if (!moved) {
        if (status_ == Status::Playing && !can_move(grid_)) {
            status_ = Status::Lost;
        }
        return result;
    }

    grid_ = next;
    result.moved = true;
    result.gained = gained;
    score_ += gained;
    if (score_ > best_) {
        best_ = score_;
    }
    spawn_tile();
    update_status_after_move();
    return result;
}

} // namespace game2048
