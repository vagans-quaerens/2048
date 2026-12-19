#include "game/game.hpp"

#include <gtest/gtest.h>

namespace {

using vq::game::can_move;
using vq::game::Direction;
using vq::game::Game;
using vq::game::Grid;
using vq::game::MoveResult;
using vq::game::Status;

Grid grid_from_rows(const std::array<std::array<int, 4>, 4>& rows) {
    return rows;
}

TEST(GameTest, InitialBoard) {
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
    EXPECT_EQ(tiles, 2);
    EXPECT_TRUE(sum == 4 || sum == 6);
    EXPECT_EQ(game.score(), 0);
    EXPECT_EQ(game.status(), Status::Playing);
}

TEST(GameTest, MergeWithoutDoubleMerge) {
    // Board is full, so no spawn occurs after the move.
    Grid grid = grid_from_rows({{
        {{4, 4, 4, 4}},
        {{2, 2, 4, 8}},
        {{16, 32, 64, 128}},
        {{256, 512, 1024, 2}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Left);
    ASSERT_TRUE(result.moved);
    EXPECT_EQ(result.gained, 8 + 4 + 4 + 4);
    EXPECT_EQ(game.grid()[0][0], 8);
    EXPECT_EQ(game.grid()[0][1], 8);
    EXPECT_EQ(game.grid()[1][0], 4);
    EXPECT_EQ(game.grid()[1][1], 4);
    EXPECT_EQ(game.grid()[1][2], 8);
    // Merges freed three cells; exactly one spawn (2 or 4) fills one of them.
    int spawned = 0;
    const int empty_positions[3][2] = {{0, 2}, {0, 3}, {1, 3}};
    for (const auto& pos : empty_positions) {
        const int value = game.grid()[pos[0]][pos[1]];
        if (value != 0) {
            EXPECT_TRUE(value == 2 || value == 4);
            ++spawned;
        }
    }
    EXPECT_EQ(spawned, 1);
    EXPECT_EQ(game.grid()[2][0], 16);
    EXPECT_EQ(game.grid()[2][3], 128);
    EXPECT_EQ(game.grid()[3][0], 256);
    EXPECT_EQ(game.grid()[3][3], 2);
    EXPECT_EQ(game.score(), 20);
    EXPECT_EQ(game.best_score(), 20);
}

TEST(GameTest, RightMove) {
    Grid grid = grid_from_rows({{
        {{2, 0, 2, 4}},
        {{8, 8, 0, 0}},
        {{0, 0, 0, 0}},
        {{0, 0, 0, 0}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Right);
    ASSERT_TRUE(result.moved);
    EXPECT_EQ(result.gained, 4 + 16);
    EXPECT_EQ(game.grid()[0][3], 4);
    EXPECT_EQ(game.grid()[0][2], 4);
    EXPECT_EQ(game.grid()[1][3], 16);
    // A new tile must have spawned since the board has empty cells.
    int nonzero = 0;
    for (const auto& row : game.grid()) {
        for (int value : row) {
            nonzero += value != 0 ? 1 : 0;
        }
    }
    EXPECT_EQ(nonzero, 4);
}

TEST(GameTest, UpAndDownMoves) {
    Grid grid = grid_from_rows({{
        {{2, 0, 0, 0}},
        {{2, 4, 0, 0}},
        {{4, 0, 0, 0}},
        {{4, 0, 0, 0}},
    }});
    Game game = Game::from_grid(grid);
    // Moving up: column 0 becomes [4, 8, 0, 0] before spawning; column 1 keeps 4.
    const MoveResult up = game.move(Direction::Up);
    ASSERT_TRUE(up.moved);
    EXPECT_EQ(game.grid()[0][0], 4);
    EXPECT_EQ(game.grid()[1][0], 8);
    EXPECT_EQ(game.grid()[2][0], 0);
    EXPECT_EQ(game.grid()[3][0], 0);

    Grid down_grid = grid_from_rows({{
        {{2, 0, 0, 0}},
        {{2, 4, 0, 0}},
        {{4, 0, 0, 0}},
        {{4, 0, 0, 0}},
    }});
    Game down_game = Game::from_grid(down_grid);
    const MoveResult down = down_game.move(Direction::Down);
    ASSERT_TRUE(down.moved);
    EXPECT_EQ(down_game.grid()[2][0], 4);
    EXPECT_EQ(down_game.grid()[3][0], 8);
    EXPECT_EQ(down_game.grid()[0][0], 0);
    EXPECT_EQ(down_game.grid()[1][0], 0);
}

TEST(GameTest, InvalidMoveDoesNotSpawn) {
    Grid grid = grid_from_rows({{
        {{2, 4, 8, 16}},
        {{32, 64, 128, 256}},
        {{512, 1024, 2, 4}},
        {{8, 16, 32, 64}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Left);
    EXPECT_FALSE(result.moved);
    EXPECT_EQ(result.gained, 0);
    EXPECT_EQ(game.grid(), grid);
    EXPECT_EQ(game.status(), Status::Lost);
}

TEST(GameTest, WinAndContinue) {
    Grid grid = grid_from_rows({{
        {{1024, 1024, 0, 0}},
        {{0, 0, 0, 0}},
        {{0, 0, 0, 0}},
        {{0, 0, 0, 0}},
    }});
    Game game = Game::from_grid(grid);
    const MoveResult result = game.move(Direction::Left);
    ASSERT_TRUE(result.moved);
    EXPECT_EQ(result.gained, 2048);
    EXPECT_EQ(game.grid()[0][0], 2048);
    EXPECT_EQ(game.status(), Status::Won);

    // No moves are accepted while the win overlay is shown.
    const MoveResult blocked = game.move(Direction::Right);
    EXPECT_FALSE(blocked.moved);
    EXPECT_EQ(game.status(), Status::Won);

    game.continue_after_win();
    EXPECT_EQ(game.status(), Status::Playing);
    const MoveResult after = game.move(Direction::Right);
    EXPECT_TRUE(after.moved);
}

TEST(GameTest, LostDetection) {
    Grid lost = grid_from_rows({{
        {{2, 4, 2, 4}},
        {{4, 2, 4, 2}},
        {{2, 4, 2, 4}},
        {{4, 2, 4, 2}},
    }});
    EXPECT_FALSE(can_move(lost));
    Game game = Game::from_grid(lost);
    EXPECT_FALSE(game.move(Direction::Left).moved);
    EXPECT_EQ(game.status(), Status::Lost);
}

TEST(GameTest, SeedReproducibilityAndBestScore) {
    Game a(999);
    Game b(999);
    EXPECT_EQ(a.grid(), b.grid());
    for (int i = 0; i < 20; ++i) {
        const Direction d = static_cast<Direction>(i % 4);
        const MoveResult ma = a.move(d);
        const MoveResult mb = b.move(d);
        EXPECT_EQ(ma.moved, mb.moved);
        EXPECT_EQ(ma.gained, mb.gained);
        EXPECT_EQ(a.grid(), b.grid());
        EXPECT_EQ(a.score(), b.score());
    }
    const int best = a.best_score();
    a.reset();
    EXPECT_EQ(a.score(), 0);
    EXPECT_EQ(a.best_score(), best);
    a.reset(42);
    EXPECT_EQ(a.score(), 0);
    EXPECT_EQ(a.best_score(), 0);
}

} // namespace
