#pragma once

#include "platform/platform.hpp"

namespace vq::app {

enum class InputAction {
    None,
    MoveLeft,
    MoveRight,
    MoveUp,
    MoveDown,
    Restart,
    ContinueAfterWin,
    Quit,
};

// Maps a platform key to the corresponding application action.
InputAction action_for_key(vq::platform::Key key);

enum class TouchAction {
    None,
    SwipeLeft,
    SwipeRight,
    SwipeUp,
    SwipeDown,
    Tap,
};

// Recognizes single-finger swipes and taps from touch events.
// The swipe/tap threshold is max(24, min_dimension * 0.06) pixels.
// Swipe direction follows the finger: swiping left produces SwipeLeft.
class TouchGesture {
public:
    void on_down(int pointer_id, float x, float y, float min_dimension);
    void on_move(int pointer_id, float x, float y);
    TouchAction on_up(int pointer_id, float x, float y);
    void on_cancel(int pointer_id);
    void reset();
    bool active() const;

private:
    bool active_ = false;
    int pointer_id_ = 0;
    float start_x_ = 0.0f;
    float start_y_ = 0.0f;
    float threshold_ = 0.0f;
};

} // namespace vq::app
