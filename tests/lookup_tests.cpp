// Lays out import tables the way each runner does and checks that GameInputCreate is found
// and read. With a path to a mapped game image (larp-image-*.dll) it also runs on that.
#include "../src/gameinput_lookup.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(x) ((x) ? void() : (void)(++failures, std::printf("FAIL line %d: %s\n", __LINE__, #x)))

// ---- A GameInput like Tequila Native's: one device, a new reading each time ----
static uint32_t g_buttons = 0;
static int g_live_readings = 0;
using Raw = struct { uint32_t buttons; float axes[6]; };
struct Com { void** vtable; };
static uint32_t WINAPI one(void*) { return 1; }
static uint32_t WINAPI free_reading(void* self) { --g_live_readings; delete static_cast<Com*>(self); return 0; }
static void* g_dev_vt[32]; static Com g_dev{g_dev_vt};
static void WINAPI get_device(void*, void** out) { *out = &g_dev; }
static bool WINAPI gamepad(void*, Raw* out) { *out = {g_buttons, {}}; return true; }
static void* g_read_vt[32];
static int32_t WINAPI current(void*, uint32_t kind, const void*, void** out)
{
    CHECK(kind == 0x40000);
    ++g_live_readings;
    *out = new Com{g_read_vt};
    return 0;
}
static void* g_in_vt[32]; static Com g_in{g_in_vt};
static int32_t WINAPI create(void** out) { *out = &g_in; return 0; }
static int32_t WINAPI wrong(void**) { return -1; }

static void* fn(auto* f) { return reinterpret_cast<void*>(f); }

// ---- An image in memory ----
struct Img {
    uint8_t* b; uint32_t size;
    template <class T> T& at(uint32_t rva) { return *reinterpret_cast<T*>(b + rva); }
    IMAGE_NT_HEADERS64& nt() { return at<IMAGE_NT_HEADERS64>(at<IMAGE_DOS_HEADER>(0).e_lfanew); }
    IMAGE_DATA_DIRECTORY& dir() { return nt().OptionalHeader.DataDirectory[1]; }
    uint64_t base() const { return reinterpret_cast<uint64_t>(b); }
    void str(uint32_t rva, const char* s) { std::strcpy(reinterpret_cast<char*>(b + rva), s); }
};

static Img synthetic()
{
    Img m{static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)), 0x10000};
    m.at<IMAGE_DOS_HEADER>(0).e_magic = IMAGE_DOS_SIGNATURE;
    m.at<IMAGE_DOS_HEADER>(0).e_lfanew = 0x80;
    auto& nt = m.nt();
    nt.Signature = IMAGE_NT_SIGNATURE;
    nt.FileHeader.NumberOfSections = 2;
    nt.FileHeader.SizeOfOptionalHeader = sizeof(nt.OptionalHeader);
    nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt.OptionalHeader.SizeOfImage = m.size;
    auto* s = IMAGE_FIRST_SECTION(&nt);
    s[0] = {}; s[0].VirtualAddress = 0x1000; s[0].Misc.VirtualSize = 0x1000;
    s[0].Characteristics = IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE;
    s[1] = {}; s[1].VirtualAddress = 0x2000; s[1].Misc.VirtualSize = 0x6000;
    s[1].Characteristics = IMAGE_SCN_MEM_READ;
    // The original table: KERNEL32, GameInput (#5, #1), terminator.
    m.str(0x3000, "KERNEL32.dll"); m.str(0x3101, "GameInput.dll"); // an odd address, as in the game
    m.at<IMAGE_IMPORT_DESCRIPTOR>(0x2004) = {{0x4000}, 0, 0, 0x3000, 0x5000};
    m.at<IMAGE_IMPORT_DESCRIPTOR>(0x2018) = {{0x4100}, 0, 0, 0x3101, 0x5100};
    m.at<uint64_t>(0x4000) = 0x3200; m.str(0x3202, "Sleep");
    m.at<uint64_t>(0x4100) = IMAGE_ORDINAL_FLAG64 | 5; m.at<uint64_t>(0x4108) = IMAGE_ORDINAL_FLAG64 | 1;
    m.at<void*>(0x5000) = fn(&wrong); m.at<void*>(0x5100) = fn(&wrong); m.at<void*>(0x5108) = fn(&create);
    m.dir() = {0x2004, 60};
    return m;
}

// A new table elsewhere with the given DLL, as runners that rebuild it write one.
static void rebuilt(Img& m, uint32_t at, const char* dll, const char* function, void* address)
{
    m.str(at + 0x100, dll); m.str(at + 0x142, function);
    m.at<IMAGE_IMPORT_DESCRIPTOR>(at) = {{at + 0x200}, 0, 0, at + 0x100, at + 0x240};
    m.at<IMAGE_IMPORT_DESCRIPTOR>(at + 20) = {};
    m.at<uint64_t>(at + 0x200) = at + 0x140; m.at<uint64_t>(at + 0x208) = 0;
    m.at<void*>(at + 0x240) = address;
    m.dir() = {at, 40};
}

static bool found(const Img& m, const char* how)
{
    const auto s = hsm::find_game_input(m.base());
    if (s.create != fn(&create) || std::string(s.how).find(how) == std::string::npos)
        return std::printf("  got %p \"%s\"\n", s.create, s.how), false;
    return true;
}

static void reads(const Img& m)
{
    vise::core::reset_game_input_state_for_tests();
    hsm::use_game_input(hsm::find_game_input(m.base()).create);
    vise::core::GameInputPadState pad;
    g_buttons = 0x1;
    CHECK(vise::core::read_game_input_pad(m.base(), pad) && pad.connected && pad.buttons == 0x1);
    g_buttons = 0;
    CHECK(vise::core::read_game_input_pad(m.base(), pad) && pad.buttons == 0);
    CHECK(g_live_readings == 0);
    vise::core::reset_game_input_state_for_tests();
}

static Img load(const char* path)
{
    Img m{nullptr, 0};
    FILE* f = std::fopen(path, "rb");
    if (!f) return m;
    std::fseek(f, 0, SEEK_END); std::vector<uint8_t> raw(size_t(std::ftell(f))); std::rewind(f);
    const size_t got = std::fread(raw.data(), 1, raw.size(), f); std::fclose(f);
    if (got != raw.size()) return m;
    const auto& nt = *reinterpret_cast<IMAGE_NT_HEADERS64*>(raw.data() + reinterpret_cast<IMAGE_DOS_HEADER*>(raw.data())->e_lfanew);
    m = {static_cast<uint8_t*>(VirtualAlloc(nullptr, nt.OptionalHeader.SizeOfImage + 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)),
         nt.OptionalHeader.SizeOfImage};
    std::memcpy(m.b, raw.data(), nt.OptionalHeader.SizeOfHeaders);
    const auto* s = IMAGE_FIRST_SECTION(&nt);
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i)
        std::memcpy(m.b + s[i].VirtualAddress, raw.data() + s[i].PointerToRawData, std::min(s[i].SizeOfRawData, s[i].Misc.VirtualSize));
    return m;
}

int main(int argc, char** argv)
{
    g_in_vt[2] = g_dev_vt[2] = fn(&one); g_in_vt[4] = fn(&current);
    g_read_vt[2] = fn(&free_reading); g_read_vt[6] = fn(&get_device); g_read_vt[22] = fn(&gamepad);

    { Img m = synthetic(); CHECK(found(m, "import table")); reads(m); }                         // plain
    { Img m = synthetic(); m.dir() = {0x202C, 20}; CHECK(found(m, "import table")); reads(m); } // VODKA, LARP
    { // Tequila Native: a new table without GameInput
        Img m = synthetic(); rebuilt(m, 0x9000, "tequila_native.dll", "tequila_start", fn(&wrong));
        CHECK(vise::core::game_input_detail::find_game_input_create(m.base()) == nullptr); // the 1.0.0 bug
        CHECK(found(m, "original import slot")); reads(m);
        m.at<uint64_t>(0x5108) = IMAGE_ORDINAL_FLAG64 | 1; // not bound yet: found once it is
        CHECK(hsm::find_game_input(m.base()).create == nullptr);
        m.at<void*>(0x5108) = fn(&create); CHECK(found(m, "original import slot"));
    }
    { // Larp More Better: by name from larp_hal.dll, also with nothing left of the original
        Img m = synthetic(); rebuilt(m, 0x9000, "larp_hal.dll", "GameInputCreate", fn(&create));
        CHECK(found(m, "larp_hal")); reads(m);
        std::memset(m.b + 0x2000, 0, 0x3000); CHECK(found(m, "larp_hal"));
    }
    { Img m = synthetic(); m.dir() = {0, 0}; CHECK(found(m, "original import slot")); }
    { // nothing to find, or broken: no crash
        Img m = synthetic(); m.dir() = {0, 0}; m.str(0x3101, "SomeOther.dll"); CHECK(!hsm::find_game_input(m.base()).create);
        m.dir() = {0xFFFFFFF0, 40}; CHECK(!hsm::find_game_input(m.base()).create);
        m.at<IMAGE_DOS_HEADER>(0).e_magic = 0; CHECK(!hsm::find_game_input(m.base()).create);
        CHECK(!hsm::find_game_input(0).create);
        CHECK(!hsm::find_game_input(0x1000).create);
    }
    if (argc > 1) {
        Img m = load(argv[1]);
        CHECK(m.b);
        if (m.b) {
            const auto timed = [&](const char* what) {
                LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
                const auto s = hsm::find_game_input(m.base()); QueryPerformanceCounter(&b);
                std::printf("game image, %s: %s, %.2f ms\n", what, s.create ? s.how : "not found", 1000.0 * double(b.QuadPart - a.QuadPart) / double(f.QuadPart));
                return s.create;
            };
            const uint32_t slot = 0x06793F10; // GameInput.dll #1 in 1.0.2.1
            CHECK(timed("slot not bound") == nullptr);
            m.at<void*>(slot) = fn(&create);
            CHECK(timed("as VODKA prepares it") == fn(&create)); reads(m);
            m.nt().OptionalHeader.SizeOfImage += 0x10000; // .pcdata after the image
            rebuilt(m, m.size, "tequila_native.dll", "tequila_start", fn(&wrong));
            CHECK(vise::core::game_input_detail::find_game_input_create(m.base()) == nullptr);
            CHECK(timed("as Tequila Native makes it") == fn(&create)); reads(m);
        }
    }
    std::puts(failures ? "FAILED" : "all tests passed");
    return failures != 0;
}
