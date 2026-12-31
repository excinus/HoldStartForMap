#pragma once
// The tap/hold decision on its own: no game or VISE calls, so it can be unit tested.
#include <cstdint>

namespace hsm {

enum class Pad { Down, Up, Unknown };

struct Input {
    uint64_t now_ms = 0;
    bool pause_pressed = false; // the game's own pause action reads pressed (only while not blocked)
    Pad start = Pad::Unknown;   // the physical Start / Options button
    bool may_begin = false;     // gameplay, no mod menu, not a keyboard press...
};

struct Output {
    bool block_pause = false; // keep the game's pause action off this tick
    bool open_pause = false;
    bool open_map = false;
};

class HoldLogic {
public:
    [[nodiscard]] bool idle() const { return state_ == State::Idle; }

    Output step(const Input& in, uint32_t hold_ms)
    {
        Output out;
        switch (state_) {
        case State::Idle:
            if (!in.pause_pressed || !in.may_begin || in.start != Pad::Down)
                return out; // not ours: the game handles it as always
            state_ = State::Holding;
            since_ = in.now_ms;
            out.block_pause = true;
            return out;

        case State::Holding:
            out.block_pause = true;
            if (in.start != Pad::Down) { // let go early (or the pad is gone): a plain press
                state_ = State::Idle;
                out.open_pause = true;
            } else if (in.now_ms - since_ >= hold_ms) {
                state_ = State::Opened;
                out.open_map = true;
            }
            return out;

        case State::Opened: // the same press must not reach the game as well
            out.block_pause = true;
            if (in.start != Pad::Down)
                state_ = State::Idle;
            return out;
        }
        return out;
    }

private:
    enum class State { Idle, Holding, Opened };
    State state_ = State::Idle;
    uint64_t since_ = 0;
};

} // namespace hsm
