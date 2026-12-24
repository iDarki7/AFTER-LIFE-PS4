#pragma once

namespace afterlife {

// Tracks keyboard controls that may miss key-up events when the window loses focus.
struct KeyboardState {
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool run = false;
    bool brake = false;
    bool interact = false;
    bool pause = false;
    bool confirm = false;
    bool cancel = false;

    void Clear() { *this = KeyboardState{}; }
};

// Converts a polled button level into a single-frame action on its rising edge.
class ButtonEdge {
public:
    bool Pressed(bool down) {
        const bool pressed = down && !down_;
        down_ = down;
        return pressed;
    }

private:
    bool down_ = false;
};

}  // namespace afterlife
