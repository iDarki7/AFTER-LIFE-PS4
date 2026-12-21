#pragma once

namespace afterlife {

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
