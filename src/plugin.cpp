// HoldStartForMap - hold Start / Options to open the map, as in Red Dead Redemption 2.
//
// The game opens the pause menu the moment Start goes down. When its pause action reads
// pressed, this plugin disables that action for as long as the button stays down, then:
//   let go early   -> opens the pause menu
//   held long      -> opens the Map app (the full map, without the pause menu before it)
// Both go through UIAPPS::_PUSH_UI_NAVIGATION. Natives only: no hooks, no game offsets.
//
// A disabled action always reads as released, so the button itself comes from the game's
// GameInput device, where the runner joins every pad (Xbox, DualSense, DualShock).
// It is read once at the start, since Tequila Native only follows the pad from the first
// read on, and then only while the pause action is pressed: each extra read can use up a
// queued keyboard tap in VODKA. Without GameInput, XInput stands in for it.

#include "config.hpp"
#include "gameinput_lookup.hpp"
#include "hold_logic.hpp"

#include <game_input_pad.hpp> // windows.h
#include <vise.hpp>

#include <cstdio>
#include <initializer_list>
#include <string>

namespace {

constexpr char kName[] = "HoldStartForMap";
constexpr char kVersion[] = "1.0.1";

// Natives of build 1.0.2.1, resolved by hash through VISE.
constexpr uint64_t kIsControlPressed = 0x6A8DA5B50C5DE432ull;   // PAD::IS_CONTROL_PRESSED
constexpr uint64_t kDisableControl = 0xF863094301664992ull;     // PAD::DISABLE_CONTROL_ACTION
constexpr uint64_t kPushUiNavigation = 0xFA1DBFBD03C82A74ull;   // UIAPPS::_PUSH_UI_NAVIGATION
constexpr uint64_t kIsScreenFadedOut = 0x20D007B80AB8D37Full;   // CAMERA::IS_SCREEN_FADED_OUT
constexpr uint64_t kIsCutscenePlaying = 0x5729033625EDA6F2ull;  // ANIMSCENE::_IS_CUTSCENE_PLAYING

constexpr uint32_t kInputFrontendPause = 0xD82E0BD2u; // joaat("INPUT_FRONTEND_PAUSE")
constexpr uint32_t kAppMap = 0x8646B488u;             // joaat("Map")
constexpr uint32_t kAppPauseMenu = 0x01C46AD2u;       // joaat("pause_menu")

constexpr uint32_t kGameInputMenu = 0x1u; // GameInputGamepadMenu: Start / Options / Menu

struct Mod {
    vise::Host host{nullptr};
    vise_handle_t tick{};
    uint64_t image_base = 0;
    std::wstring ini;
    FILETIME ini_time{};
    uint64_t next_ini_check = 0;
    hsm::Config config;
    hsm::HoldLogic logic;
    bool pad_warned = false;
    bool game_input = false;
    uint64_t next_lookup = 0;
    uint32_t lookups = 0;
};

Mod g_mod;

void log(vise_log_level_t level, const char* text)
{
    char line[256];
    std::snprintf(line, sizeof(line), "[%s] %s", kName, text);
    g_mod.host.log(level, line);
}

bool call(uint64_t native, std::initializer_list<uint64_t> args, uint64_t* result = nullptr)
{
    vise::NativeCall c;
    c.ctx.arg_count = 0;
    for (const uint64_t a : args)
        c.ctx.args[c.ctx.arg_count++] = a;
    if (g_mod.host.invoke_native(native, c) != VISE_OK)
        return false;
    if (result)
        *result = c.ctx.returns[0];
    return true;
}

bool call_bool(uint64_t native, std::initializer_list<uint64_t> args)
{
    uint64_t r = 0;
    return call(native, args, &r) && (r & 0xFFu) != 0;
}

bool open_app(uint32_t app)
{
    // A 20-byte request: the app's hash, then zeros for its default page.
    return call_bool(kPushUiNavigation, {app, 0, 0});
}

// The runner may bind GameInput after the plugins load, so a miss is tried again: twice more
// on its own, then only when Start is pressed. A miss costs about 15 ms.
void connect_game_input(uint64_t now, bool pressed)
{
    if (g_mod.game_input || now < g_mod.next_lookup || (g_mod.lookups >= 3 && !pressed))
        return;
    ++g_mod.lookups;
    g_mod.next_lookup = now + 3000;
    const hsm::GameInputSlot slot = hsm::find_game_input(g_mod.image_base);
    if (!slot.create)
        return;
    g_mod.game_input = true;
    hsm::use_game_input(slot.create);
    vise::core::GameInputPadState pad;
    const bool ok = vise::core::read_game_input_pad(g_mod.image_base, pad);
    char line[160];
    std::snprintf(line, sizeof(line), "controller: GameInput from %s%s", slot.how, ok ? "" : " (no pad yet)");
    log(VISE_LOG_INFO, line);
}

// Xbox pads only, but it needs nothing from the runner. Asked only during a press: an empty
// slot can take milliseconds to answer.
hsm::Pad read_start_xinput()
{
    struct State {
        DWORD packet;
        WORD buttons;
        BYTE triggers[2];
        SHORT sticks[4];
    };
    using GetState = DWORD(WINAPI*)(DWORD, State*);
    static const GetState get_state = [] {
        const HMODULE m = GetModuleHandleW(L"xinput1_4.dll");
        return m ? reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState"))) : nullptr;
    }();
    constexpr WORD kXInputStart = 0x10;
    hsm::Pad result = hsm::Pad::Unknown;
    for (DWORD i = 0; get_state && i < 4; ++i) {
        State state{};
        if (get_state(i, &state) != ERROR_SUCCESS)
            continue;
        if (state.buttons & kXInputStart)
            return hsm::Pad::Down;
        result = hsm::Pad::Up;
    }
    return result;
}

hsm::Pad read_start()
{
    vise::core::GameInputPadState pad;
    if (g_mod.game_input && vise::core::read_game_input_pad(g_mod.image_base, pad) && pad.connected)
        return (pad.buttons & kGameInputMenu) ? hsm::Pad::Down : hsm::Pad::Up;
    return read_start_xinput();
}

// HoldStartForMap.ini beside the plugin (one up when VISE hot-reloads from plugins/.vise-hot).
std::wstring ini_path()
{
    HMODULE self = nullptr;
    wchar_t path[2048]{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&g_mod), &self))
        return {};
    const DWORD n = GetModuleFileNameW(self, path, 2048);
    if (n == 0 || n >= 2048)
        return {};
    std::wstring dir(path, n);
    dir.resize(dir.find_last_of(L"\\/"));
    const auto last = dir.find_last_of(L"\\/");
    if (last != dir.npos && dir.substr(last + 1) == L".vise-hot")
        dir.resize(last);
    return dir + L"\\HoldStartForMap.ini";
}

void load_config()
{
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (g_mod.ini.empty() || !GetFileAttributesExW(g_mod.ini.c_str(), GetFileExInfoStandard, &info) ||
        CompareFileTime(&info.ftLastWriteTime, &g_mod.ini_time) == 0)
        return;
    const HANDLE f = CreateFileW(g_mod.ini.c_str(), GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return; // an editor may be writing it: next check
    char text[8192];
    DWORD got = 0;
    const BOOL ok = ReadFile(f, text, sizeof(text), &got, nullptr);
    CloseHandle(f);
    if (!ok)
        return;
    g_mod.ini_time = info.ftLastWriteTime;
    g_mod.config = hsm::parse_config({text, got});
    char line[128];
    std::snprintf(line, sizeof(line), "settings: enabled=%d hold_ms=%u keyboard=%d",
                  g_mod.config.enabled, unsigned(g_mod.config.hold_ms), g_mod.config.keyboard);
    log(VISE_LOG_INFO, line);
}

void create_default_ini()
{
    if (g_mod.ini.empty())
        return;
    const HANDLE f = CreateFileW(g_mod.ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                 FILE_ATTRIBUTE_NORMAL, nullptr); // never overwrites
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD put = 0;
    WriteFile(f, hsm::kDefaultIni, DWORD(std::char_traits<char>::length(hsm::kDefaultIni)), &put, nullptr);
    CloseHandle(f);
}

void VISE_CALL on_tick(void*, double)
{
    hsm::Input in;
    in.now_ms = GetTickCount64();

    if (g_mod.logic.idle()) {
        connect_game_input(in.now_ms, false);
        if (in.now_ms >= g_mod.next_ini_check) {
            g_mod.next_ini_check = in.now_ms + 2000;
            load_config();
        }
        if (!g_mod.config.enabled || !call_bool(kIsControlPressed, {0, kInputFrontendPause}))
            return;
        in.pause_pressed = true;
        in.may_begin = !g_mod.host.is_menu_open() && !call_bool(kIsScreenFadedOut, {}) &&
                       !call_bool(kIsCutscenePlaying, {}) &&
                       (g_mod.config.keyboard || !(GetAsyncKeyState(VK_ESCAPE) & 0x8000));
        if (!in.may_begin)
            return;
        connect_game_input(in.now_ms, true);
    }

    in.start = read_start();
    if (in.start == hsm::Pad::Unknown && in.pause_pressed && !g_mod.pad_warned) {
        g_mod.pad_warned = true;
        char line[200];
        std::snprintf(line, sizeof(line), "cannot read the controller (GameInput: %s; XInput: no pad): Start keeps its normal behaviour",
                      !g_mod.game_input                                  ? "not found"
                      : GetModuleHandleW(L"native_input.dll") != nullptr ? "left to native_input.dll"
                                                                         : "no answer");
        log(VISE_LOG_WARN, line);
    }

    const hsm::Output out = g_mod.logic.step(in, g_mod.config.hold_ms);
    if (out.block_pause)
        call(kDisableControl, {0, kInputFrontendPause, 1});
    if (out.open_map && !open_app(kAppMap)) {
        log(VISE_LOG_WARN, "the game refused to open the map; opening the pause menu");
        open_app(kAppPauseMenu);
    }
    if (out.open_pause)
        open_app(kAppPauseMenu);
    if (out.open_map || out.open_pause)
        log(VISE_LOG_DEBUG, out.open_map ? "held: map" : "tapped: pause menu");
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto st = api.check(); st != VISE_OK)
        return st;
    if (g_mod.host)
        return VISE_ERR_ALREADY_REGISTERED;
    if (const auto st = vise::fill_info(info, kName, kVersion, "excinus"); st != VISE_OK)
        return st;

    g_mod.host = api;
    g_mod.ini = ini_path();
    create_default_ini();
    load_config();

    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (!api.has_natives() || api.target_image(&image) != VISE_OK) {
        log(VISE_LOG_INFO, "no game here (offline host): idle");
        return VISE_OK;
    }
    g_mod.image_base = image.base_address;

    if (const auto st = api.register_tick(&on_tick, nullptr, &g_mod.tick); st != VISE_OK) {
        g_mod.host = vise::Host(nullptr);
        return st;
    }
    log(VISE_LOG_INFO, "ready: hold Start / Options for the map, tap for the pause menu");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (g_mod.host.get() != host)
        return;
    (void)g_mod.host.unregister_tick(g_mod.tick);
    g_mod.tick = {};
    g_mod.host = vise::Host(nullptr);
}
