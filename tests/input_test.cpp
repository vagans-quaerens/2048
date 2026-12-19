#ifdef NDEBUG
#undef NDEBUG
#endif

#include "app/input.hpp"

#include <cassert>
#include <iostream>

using app::InputAction;
using app::TouchAction;
using app::TouchGesture;
using platform::Key;

namespace {

void test_key_mapping() {
    assert(app::action_for_key(Key::Left) == InputAction::MoveLeft);
    assert(app::action_for_key(Key::A) == InputAction::MoveLeft);
    assert(app::action_for_key(Key::Right) == InputAction::MoveRight);
    assert(app::action_for_key(Key::D) == InputAction::MoveRight);
    assert(app::action_for_key(Key::Up) == InputAction::MoveUp);
    assert(app::action_for_key(Key::W) == InputAction::MoveUp);
    assert(app::action_for_key(Key::Down) == InputAction::MoveDown);
    assert(app::action_for_key(Key::S) == InputAction::MoveDown);
    assert(app::action_for_key(Key::R) == InputAction::Restart);
    assert(app::action_for_key(Key::Enter) == InputAction::ContinueAfterWin);
    assert(app::action_for_key(Key::Escape) == InputAction::Quit);
    assert(app::action_for_key(Key::Unknown) == InputAction::None);
}

void test_swipe_four_directions() {
    TouchGesture gesture;

    gesture.on_down(1, 100.0f, 100.0f, 100.0f); // threshold 24
    assert(gesture.active());
    gesture.on_move(1, 70.0f, 100.0f);
    assert(gesture.on_up(1, 40.0f, 100.0f) == TouchAction::SwipeLeft);
    assert(!gesture.active());

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.active());
    gesture.on_move(1, 130.0f, 100.0f);
    assert(gesture.on_up(1, 160.0f, 100.0f) == TouchAction::SwipeRight);
    assert(!gesture.active());

    // Screen coordinates have y pointing down.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.active());
    gesture.on_move(1, 100.0f, 70.0f);
    assert(gesture.on_up(1, 100.0f, 40.0f) == TouchAction::SwipeUp);
    assert(!gesture.active());

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.active());
    gesture.on_move(1, 100.0f, 130.0f);
    assert(gesture.on_up(1, 100.0f, 160.0f) == TouchAction::SwipeDown);
    assert(!gesture.active());
}

void test_tap_and_threshold() {
    TouchGesture gesture;

    // Movement within the 24 px threshold is a tap.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 110.0f, 110.0f) == TouchAction::Tap);
    assert(!gesture.active());

    // Just below and exactly at the minimum threshold of 24 px.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 123.9f, 100.0f) == TouchAction::Tap);
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 124.0f, 100.0f) == TouchAction::SwipeRight);

    // Larger min dimension raises the threshold: max(24, 1000 * 0.06) = 60.
    gesture.on_down(1, 100.0f, 100.0f, 1000.0f);
    assert(gesture.on_up(1, 159.0f, 100.0f) == TouchAction::Tap);
    gesture.on_down(1, 100.0f, 100.0f, 1000.0f);
    assert(gesture.on_up(1, 160.0f, 100.0f) == TouchAction::SwipeRight);

    // Small min dimension keeps the 24 px floor.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 100.0f, 76.0f) == TouchAction::SwipeUp);
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 100.0f, 77.0f) == TouchAction::Tap);
}

void test_dominant_axis() {
    TouchGesture gesture;

    // Horizontal delta dominates even with a sizeable vertical delta.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 150.0f, 140.0f) == TouchAction::SwipeRight);

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 50.0f, 60.0f) == TouchAction::SwipeLeft);

    // Vertical delta dominates.
    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 130.0f, 50.0f) == TouchAction::SwipeUp);

    gesture.on_down(1, 100.0f, 100.0f, 100.0f);
    assert(gesture.on_up(1, 70.0f, 150.0f) == TouchAction::SwipeDown);
}

void test_wrong_pointer_and_inactive() {
    TouchGesture gesture;

    // No gesture is active yet.
    assert(gesture.on_up(1, 100.0f, 100.0f) == TouchAction::None);
    gesture.on_cancel(1);
    assert(!gesture.active());

    gesture.on_down(5, 10.0f, 10.0f, 100.0f);
    assert(gesture.active());

    // Moves and ups from other pointers are ignored and leave the gesture active.
    gesture.on_move(6, -100.0f, -100.0f);
    assert(gesture.active());
    assert(gesture.on_up(6, -100.0f, 0.0f) == TouchAction::None);
    assert(gesture.active());

    // The active pointer still completes its gesture.
    assert(gesture.on_up(5, -100.0f, 10.0f) == TouchAction::SwipeLeft);
    assert(!gesture.active());
}

void test_new_down_replaces_gesture() {
    TouchGesture gesture;

    gesture.on_down(1, 0.0f, 0.0f, 100.0f);
    gesture.on_down(2, 500.0f, 500.0f, 100.0f);
    assert(gesture.active());

    // The first pointer no longer owns the gesture.
    assert(gesture.on_up(1, 200.0f, 0.0f) == TouchAction::None);
    assert(gesture.active());

    assert(gesture.on_up(2, 500.0f, 460.0f) == TouchAction::SwipeUp);
    assert(!gesture.active());
}

void test_cancel_and_reset() {
    TouchGesture gesture;

    gesture.on_down(2, 0.0f, 0.0f, 100.0f);
    // A cancel for a different pointer must not cancel the active gesture.
    gesture.on_cancel(3);
    assert(gesture.active());
    // A matching cancel clears the active gesture.
    gesture.on_cancel(2);
    assert(!gesture.active());
    assert(gesture.on_up(2, -100.0f, 0.0f) == TouchAction::None);

    gesture.on_down(1, 0.0f, 0.0f, 100.0f);
    gesture.reset();
    assert(!gesture.active());
    assert(gesture.on_up(1, 100.0f, 0.0f) == TouchAction::None);

    // Cancelling when inactive is harmless.
    gesture.on_cancel(1);
    assert(!gesture.active());
}

} // namespace

int main() {
    test_key_mapping();
    test_swipe_four_directions();
    test_tap_and_threshold();
    test_dominant_axis();
    test_wrong_pointer_and_inactive();
    test_new_down_replaces_gesture();
    test_cancel_and_reset();
    std::cout << "All 2048 input tests passed.\n";
    return 0;
}
