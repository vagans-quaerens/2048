#include "game/game.hpp"

#include <cassert>
#include <iostream>

using namespace game2048;

namespace {

Grid grid_from_rows(const std::array<std::array<int, 4>, 4>& rows) {
    return rows;
}

void test_initial_board() {
    Game game(12345);
    int tiles = 0;
    int sum = 0;
    for (const auto& row : game.grid()) {
        for (int value : row) {
            if (value != 0) {
                ++tiles;
                sum += value;
            }
        }
    }
    assert(tiles == 2);
    assert(sum == 4 || sum == 6);
    assert(game.score() == 0);
    assert(game.status() == Status::Playing);
}

void test_merge_without_double_merge() {
    // Board is full, so no spawn occurs after the move.
    Grid grid = grid_from_rows({{
        {{4, 4, 4, 4}},
        {{2, 2, 4, 8}},
        {{16, 32, 64, 128}},
        {{256, 512, 1024, 2}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Left);
    assert(result.moved);
    assert(result.gained == 8 + 4 + 4 + 4);
    assert(game.grid()[0][0] == 8);
    assert(game.grid()[0][1] == 8);
    assert(game.grid()[1][0] == 4);
    assert(game.grid()[1][1] == 4);
    assert(game.grid()[1][2] == 8);
    // Merges freed three cells; exactly one spawn (2 or 4) fills one of them.
    int spawned = 0;
    const int empty_positions[3][2] = {{0, 2}, {0, 3}, {1, 3}};
    for (const auto& pos : empty_positions) {
        const int value = game.grid()[pos[0]][pos[1]];
        if (value != 0) {
            assert(value == 2 || value == 4);
            ++spawned;
        }
    }
    assert(spawned == 1);
    assert(game.grid()[2][0] == 16 && game.grid()[2][3] == 128);
    assert(game.grid()[3][0] == 256 && game.grid()[3][3] == 2);
    assert(game.score() == 20);
    assert(game.best_score() == 20);
}

void test_right_move() {
    Grid grid = grid_from_rows({{
        {{2, 0, 2, 4}},
        {{8, 8, 0, 0}},
        {{0, 0, 0, 0}},
        {{0, 0, 0, 0}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Right);
    assert(result.moved);
    assert(result.gained == 4 + 16);
    assert(game.grid()[0][3] == 4);
    assert(game.grid()[0][2] == 4);
    assert(game.grid()[1][3] == 16);
    // A new tile must have spawned since the board has empty cells.
    int nonzero = 0;
    for (const auto& row : game.grid()) {
        for (int value : row) {
            nonzero += value != 0 ? 1 : 0;
        }
    }
    assert(nonzero == 4);
}

void test_up_and_down_moves() {
    Grid grid = grid_from_rows({{
        {{2, 0, 0, 0}},
        {{2, 4, 0, 0}},
        {{4, 0, 0, 0}},
        {{4, 0, 0, 0}},
    }});
    Game game = Game::from_grid(grid);
    // Moving up: column 0 becomes [4, 8, 0, 0] before spawning; column 1 keeps 4.
    const MoveResult up = game.move(Direction::Up);
    assert(up.moved);
    assert(game.grid()[0][0] == 4);
    assert(game.grid()[1][0] == 8);
    assert(game.grid()[2][0] == 0);
    assert(game.grid()[3][0] == 0);

    Grid down_grid = grid_from_rows({{
        {{2, 0, 0, 0}},
        {{2, 4, 0, 0}},
        {{4, 0, 0, 0}},
        {{4, 0, 0, 0}},
    }});
    Game down_game = Game::from_grid(down_grid);
    const MoveResult down = down_game.move(Direction::Down);
    assert(down.moved);
    assert(down_game.grid()[2][0] == 4);
    assert(down_game.grid()[3][0] == 8);
    assert(down_game.grid()[0][0] == 0);
    assert(down_game.grid()[1][0] == 0);
}

void test_invalid_move_does_not_spawn() {
    Grid grid = grid_from_rows({{
        {{2, 4, 8, 16}},
        {{32, 64, 128, 256}},
        {{512, 1024, 2, 4}},
        {{8, 16, 32, 64}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Left);
    assert(!result.moved);
    assert(result.gained == 0);
    assert(game.grid() == grid);
    assert(game.status() == Status::Lost);
}

void test_win_and_continue() {
    Grid grid = grid_from_rows({{
        {{1024, 1024, 0, 0}},
        {{0, 0, 0, 0}},
        {{0, 0, 0, 0}},
        {{0, 0, 0, 0}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Left);
    assert(result.moved);
    assert(result.gained == 2048);
    assert(game.grid()[0][0] == 2048);
    assert(game.status() == Status::Won);

    // No moves are accepted while the win overlay is shown.
    const MoveResult blocked = game.move(Direction::Right);
    assert(!blocked.moved);
    assert(game.status() == Status::Won);

    game.continue_after_win();
    assert(game.status() == Status::Playing);
    const MoveResult after = game.move(Direction::Right);
    assert(after.moved);
}

void test_lost_detection() {
    Grid lost = grid_from_rows({{
        {{2, 4, 2, 4}},
        {{4, 2, 4, 2}},
        {{2, 4, 2, 4}},
        {{4, 2, 4, 2}},
    }});
    assert(!can_move(lost));
    Game game = Game::from_grid(lost);
    assert(game.move(Direction::Left).moved == false);
    assert(game.status() == Status::Lost);
}

void test_seed_reproducibility_and_best_score() {
    Game a(999);
    Game b(999);
    assert(a.grid() == b.grid());
    for (int i = 0; i < 20; ++i) {
        const Direction d = static_cast<Direction>(i % 4);
        const MoveResult ma = a.move(d);
        const MoveResult mb = b.move(d);
        assert(ma.moved == mb.moved);
        assert(ma.gained == mb.gained);
        assert(a.grid() == b.grid());
        assert(a.score() == b.score());
    }
    const int best = a.best_score();
    a.reset();
    assert(a.score() == 0);
    assert(a.best_score() == best);
    a.reset(42);
    assert(a.score() == 0);
    assert(a.best_score() == 0);
}

} // namespace

int main() {
    test_initial_board();
    test_merge_without_double_merge();
    test_right_move();
    test_up_and_down_moves();
    test_invalid_move_does_not_spawn();
    test_win_and_continue();
    test_lost_detection();
    test_seed_reproducibility_and_best_score();
    std::cout << "All 2048 game logic tests passed.\n";
    return 0;
}
