#include "app/input.hpp"

#include <algorithm>
#include <cmath>

namespace vq::app {

InputAction action_for_key(vq::platform::Key key) {
    switch (key) {
    case vq::platform::Key::Left:
    case vq::platform::Key::A:
        return InputAction::MoveLeft;
    case vq::platform::Key::Right:
    case vq::platform::Key::D:
        return InputAction::MoveRight;
    case vq::platform::Key::Up:
    case vq::platform::Key::W:
        return InputAction::MoveUp;
    case vq::platform::Key::Down:
    case vq::platform::Key::S:
        return InputAction::MoveDown;
    case vq::platform::Key::R:
        return InputAction::Restart;
    case vq::platform::Key::Enter:
        return InputAction::ContinueAfterWin;
    case vq::platform::Key::Escape:
        return InputAction::Quit;
    case vq::platform::Key::Unknown:
        return InputAction::None;
    }
    return InputAction::None;
}

void TouchGesture::on_down(int pointer_id, float x, float y, float min_dimension) {
    active_ = true;
    pointer_id_ = pointer_id;
    start_x_ = x;
    start_y_ = y;
    threshold_ = std::max(24.0f, min_dimension * 0.06f);
}

void TouchGesture::on_move(int, float, float) {
    // Swipe/tap recognition is decided from the down and up positions.
}

TouchAction TouchGesture::on_up(int pointer_id, float x, float y) {
    if (!active_ || pointer_id != pointer_id_) {
        return TouchAction::None;
    }
    const float dx = x - start_x_;
    const float dy = y - start_y_;
    active_ = false;
    if (std::max(std::fabs(dx), std::fabs(dy)) >= threshold_) {
        if (std::fabs(dx) >= std::fabs(dy)) {
            return dx < 0.0f ? TouchAction::SwipeLeft : TouchAction::SwipeRight;
        }
        return dy < 0.0f ? TouchAction::SwipeUp : TouchAction::SwipeDown;
    }
    return TouchAction::Tap;
}

void TouchGesture::on_cancel(int pointer_id) {
    if (active_ && pointer_id == pointer_id_) {
        active_ = false;
    }
}

void TouchGesture::reset() {
    active_ = false;
    pointer_id_ = 0;
    start_x_ = 0.0f;
    start_y_ = 0.0f;
    threshold_ = 0.0f;
}

bool TouchGesture::active() const {
    return active_;
}

} // namespace vq::app
