#include "../src/config.hpp"
#include "../src/hold_logic.hpp"
#include <cstdio>
#include <string>

static int failures = 0;
#define CHECK(x) ((x) ? void() : (void)(++failures, std::printf("FAIL line %d: %s\n", __LINE__, #x)))
using namespace hsm;

// Plays a press of `held` ms at 60 Hz; returns a letter per event: P pause, M map.
static std::string play(uint64_t held, uint32_t hold_ms, bool may = true, Pad first = Pad::Down, int* unblocked = nullptr)
{
    HoldLogic l;
    std::string s;
    for (uint64_t t = 0; t < held + 200; t += 16) {
        const bool down = t < held;
        const bool idle = l.idle();
        const Pad pad = down ? first : Pad::Up;
        const Output o = l.step({1000 + t, idle && down, pad, may}, hold_ms);
        if (o.open_pause) s += 'P';
        if (o.open_map) s += 'M';
        if (unblocked && down && !o.block_pause) ++*unblocked;
    }
    CHECK(l.idle());
    return s;
}

int main()
{
    int open = 0;
    CHECK(play(100, 500, true, Pad::Down, &open) == "P"); // tap
    CHECK(play(16, 500) == "P");                          // one-frame tap is not lost
    CHECK(play(2000, 500, true, Pad::Down, &open) == "M"); // hold: map once, no pause after it
    CHECK(open == 0);                                      // the game never sees the press
    CHECK(play(480, 500) == "P");
    CHECK(play(2000, 500, false) == "");                // not in gameplay: left to the game
    CHECK(play(2000, 500, true, Pad::Unknown) == "");   // unreadable pad: left to the game
    CHECK(play(2000, 500, true, Pad::Up) == "");

    { // the pad disappears mid-hold: falls back to the pause menu
        HoldLogic l;
        CHECK(l.step({0, true, Pad::Down, true}, 500).block_pause);
        CHECK(l.step({16, false, Pad::Unknown, true}, 500).open_pause);
        CHECK(l.idle());
    }

    CHECK(parse_config("").hold_ms == 500 && parse_config("").enabled && !parse_config("").keyboard);
    CHECK(parse_config(kDefaultIni).hold_ms == 500 && parse_config(kDefaultIni).enabled);
    CHECK(parse_config("hold_ms=700 ; slow\nkeyboard = 1\r\nenabled=0").hold_ms == 700);
    CHECK(parse_config("keyboard = 1").keyboard && !parse_config("enabled=0").enabled);
    CHECK(parse_config("hold_ms = 5").hold_ms == kMinHoldMs && parse_config("hold_ms = 99999").hold_ms == kMaxHoldMs);
    CHECK(parse_config("hold_ms = fast").hold_ms == 500 && parse_config("hold_ms =").hold_ms == 500);

    std::puts(failures ? "FAILED" : "all tests passed");
    return failures != 0;
}
