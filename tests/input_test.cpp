#include "app/input.hpp"

#include <gtest/gtest.h>

namespace {

using vq::app::action_for_key;
using vq::app::InputAction;
using vq::app::TouchAction;
using vq::app::TouchGesture;
using vq::platform::Key;

TEST(InputTest, KeyMapping) {
    EXPECT_EQ(action_for_key(Key::Left), InputAction::MoveLeft);
    EXPECT_EQ(action_for_key(Key::A), InputAction::MoveLeft);
    EXPECT_EQ(action_for_key(Key::Right), InputAction::MoveRight);
    EXPECT_EQ(action_for_key(Key::D), InputAction::MoveRight);
    EXPECT_EQ(action_for_key(Key::Up), InputAction::MoveUp);
    EXPECT_EQ(action_for_key(Key::W), InputAction::MoveUp);
    EXPECT_EQ(action_for_key(Key::Down), InputAction::MoveDown);
    EXPECT_EQ(action_for_key(Key::S), InputAction::MoveDown);
    EXPECT_EQ(action_for_key(Key::R), InputAction::Restart);
    EXPECT_EQ(action_for_key(Key::Enter), InputAction::ContinueAfterWin);
    EXPECT_EQ(action_for_key(Key::Escape), InputAction::Quit);
    EXPECT_EQ(action_for_key(Key::Unknown), InputAction::None);
}

TEST(InputTest, SwipeFourDirections) {
    TouchGesture gesture;

    gesture.on_down(1, 100.0f, 100.0f, 100.0f); // threshold 24
    EXPECT_TRUE(gesture.active());
    gesture.on_move(1, 70.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 40.0f, 100.0f), TouchAction::SwipeLeft);
    EXPECT_FALSE(gesture.active());

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_TRUE(gesture.active());
    gesture.on_move(1, 130.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 160.0f, 100.0f), TouchAction::SwipeRight);
    EXPECT_FALSE(gesture.active());

    // Screen coordinates have y pointing down.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_TRUE(gesture.active());
    gesture.on_move(1, 100.0f, 70.0f);
    EXPECT_EQ(gesture.on_up(1, 100.0f, 40.0f), TouchAction::SwipeUp);
    EXPECT_FALSE(gesture.active());

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_TRUE(gesture.active());
    gesture.on_move(1, 100.0f, 130.0f);
    EXPECT_EQ(gesture.on_up(1, 100.0f, 160.0f), TouchAction::SwipeDown);
    EXPECT_FALSE(gesture.active());
}

TEST(InputTest, TapAndThreshold) {
    TouchGesture gesture;

    // Movement within the 24 px threshold is a tap.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 110.0f, 110.0f), TouchAction::Tap);
    EXPECT_FALSE(gesture.active());

    // Just below and exactly at the minimum threshold of 24 px.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 123.9f, 100.0f), TouchAction::Tap);
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 124.0f, 100.0f), TouchAction::SwipeRight);

    // Larger min dimension raises the threshold: max(24, 1000 * 0.06) = 60.
    gesture.on_down(1, 100.0f, 100.0f, 1000.0f);
    EXPECT_EQ(gesture.on_up(1, 159.0f, 100.0f), TouchAction::Tap);
    gesture.on_down(1, 100.0f, 100.0f, 1000.0f);
    EXPECT_EQ(gesture.on_up(1, 160.0f, 100.0f), TouchAction::SwipeRight);

    // Small min dimension keeps the 24 px floor.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 100.0f, 76.0f), TouchAction::SwipeUp);
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 100.0f, 77.0f), TouchAction::Tap);
}

TEST(InputTest, DominantAxis) {
    TouchGesture gesture;

    // Horizontal delta dominates even with a sizeable vertical delta.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 150.0f, 140.0f), TouchAction::SwipeRight);

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 50.0f, 60.0f), TouchAction::SwipeLeft);

    // Vertical delta dominates.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 130.0f, 50.0f), TouchAction::SwipeUp);

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    EXPECT_EQ(gesture.on_up(1, 70.0f, 150.0f), TouchAction::SwipeDown);
}

TEST(InputTest, WrongPointerAndInactive) {
    TouchGesture gesture;

    // No gesture is active yet.
    EXPECT_EQ(gesture.on_up(1, 100.0f, 100.0f), TouchAction::None);
    gesture.on_cancel(1);
    EXPECT_FALSE(gesture.active());

    gesture.on_down(5, 10.0f, 10.0f, 100.0f);
    EXPECT_TRUE(gesture.active());

    // Moves and ups from other pointers are ignored and leave the gesture active.
    gesture.on_move(6, -100.0f, -100.0f);
    EXPECT_TRUE(gesture.active());
    EXPECT_EQ(gesture.on_up(6, -100.0f, 0.0f), TouchAction::None);
    EXPECT_TRUE(gesture.active());

    // The active pointer still completes its gesture.
    EXPECT_EQ(gesture.on_up(5, -100.0f, 10.0f), TouchAction::SwipeLeft);
    EXPECT_FALSE(gesture.active());
}

TEST(InputTest, NewDownReplacesGesture) {
    TouchGesture gesture;

    gesture.on_down(1, 0.0f, 0.0f, 100.0f);
    gesture.on_down(2, 500.0f, 500.0f, 100.0f);
    EXPECT_TRUE(gesture.active());

    // The first pointer no longer owns the gesture.
    EXPECT_EQ(gesture.on_up(1, 200.0f, 0.0f), TouchAction::None);
    EXPECT_TRUE(gesture.active());

    EXPECT_EQ(gesture.on_up(2, 500.0f, 460.0f), TouchAction::SwipeUp);
    EXPECT_FALSE(gesture.active());
}

TEST(InputTest, CancelAndReset) {
    TouchGesture gesture;

    gesture.on_down(2, 0.0f, 0.0f, 100.0f);
    // A cancel for a different pointer must not cancel the active gesture.
    gesture.on_cancel(3);
    EXPECT_TRUE(gesture.active());
    // A matching cancel clears the active gesture.
    gesture.on_cancel(2);
    EXPECT_FALSE(gesture.active());
    EXPECT_EQ(gesture.on_up(2, -100.0f, 0.0f), TouchAction::None);

    gesture.on_down(1, 0.0f, 0.0f, 100.0f);
    gesture.reset();
    EXPECT_FALSE(gesture.active());
    EXPECT_EQ(gesture.on_up(1, 100.0f, 0.0f), TouchAction::None);

    // Cancelling when inactive is harmless.
    gesture.on_cancel(1);
    EXPECT_FALSE(gesture.active());
}

} // namespace
