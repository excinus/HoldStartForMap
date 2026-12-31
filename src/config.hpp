#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace hsm {

struct Config {
    bool enabled = true;
    uint32_t hold_ms = 500;
    bool keyboard = false;
};

inline constexpr uint32_t kMinHoldMs = 150, kMaxHoldMs = 3000;

inline constexpr const char* kDefaultIni =
    "; HoldStartForMap - hold Start / Options to open the map, tap it for the pause menu.\r\n"
    "; Changes apply while the game runs: save this file and go back to the game.\r\n"
    "\r\n"
    "; 1 = on, 0 = off (Start works as in the original game).\r\n"
    "enabled = 1\r\n"
    "\r\n"
    "; How long to hold the button, in milliseconds (150 to 3000).\r\n"
    "hold_ms = 500\r\n"
    "\r\n"
    "; 1 = holding Esc on the keyboard opens the map too.\r\n"
    "keyboard = 0\r\n";

// Unknown keys and bad values are ignored, so the defaults stand.
inline Config parse_config(std::string_view text)
{
    const auto trim = [](std::string_view s) {
        constexpr std::string_view ws = " \t\r\n";
        const auto a = s.find_first_not_of(ws);
        return a == s.npos ? std::string_view{} : s.substr(a, s.find_last_not_of(ws) - a + 1);
    };
    Config c;
    while (!text.empty()) {
        const auto nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == text.npos ? std::string_view{} : text.substr(nl + 1);
        line = trim(line.substr(0, line.find_first_of(";#")));
        const auto eq = line.find('=');
        if (eq == line.npos)
            continue;
        const auto key = trim(line.substr(0, eq));
        const std::string value(trim(line.substr(eq + 1)));
        char* end = nullptr;
        const long n = std::strtol(value.c_str(), &end, 10);
        if (value.empty() || *end != '\0')
            continue;
        if (key == "enabled")
            c.enabled = n != 0;
        else if (key == "keyboard")
            c.keyboard = n != 0;
        else if (key == "hold_ms")
            c.hold_ms = n < long(kMinHoldMs) ? kMinHoldMs : n > long(kMaxHoldMs) ? kMaxHoldMs : uint32_t(n);
    }
    return c;
}

} // namespace hsm
