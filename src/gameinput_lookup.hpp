#pragma once
// Finds the GameInputCreate a runner has bound for the game.
//
// VISE's game_input_pad.hpp only looks for GameInput.dll in the game's import directory.
// Some runners build a new import table:
//   Tequila Native    the new table leaves GameInput.dll out, but its own GameInputCreate
//                     is still written to the game's original import slot
//   Larp More Better  imports GameInputCreate by name from its larp_hal.dll
// The game's original import descriptor stays in its read-only data in both, so when the
// directory has no answer this looks for that descriptor itself.

#include <game_input_pad.hpp> // windows.h, and the checked memory helpers

#include <cstdint>
#include <cstring>

namespace hsm {

namespace gi = vise::core::game_input_detail;

struct GameInputSlot {
    void* create = nullptr;
    const char* how = "";
};

namespace lookup {

using Descriptor = IMAGE_IMPORT_DESCRIPTOR;

struct Image {
    const uint8_t* base = nullptr;
    uint64_t size = 0;
    IMAGE_NT_HEADERS64 nt{};
    uint64_t sections = 0; // offset of the section headers
};

inline bool open(uint64_t address, Image& image)
{
    image.base = reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(address));
    IMAGE_DOS_HEADER dos{};
    if (address == 0 || !gi::readable_memory(image.base, sizeof(dos)))
        return false;
    std::memcpy(&dos, image.base, sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < LONG(sizeof(dos)) || dos.e_lfanew > 0x100000 ||
        !gi::readable_memory(image.base + dos.e_lfanew, sizeof(image.nt)))
        return false;
    std::memcpy(&image.nt, image.base + dos.e_lfanew, sizeof(image.nt));
    if (image.nt.Signature != IMAGE_NT_SIGNATURE || image.nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return false;
    image.size = image.nt.OptionalHeader.SizeOfImage;
    image.sections = uint64_t(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                     image.nt.FileHeader.SizeOfOptionalHeader;
    return true;
}

inline bool readable(const Image& image, uint64_t rva, uint64_t bytes)
{
    return gi::region_readable(image.base, image.size, rva, bytes);
}

inline bool name_is(const Image& image, uint64_t rva, const char* expected)
{
    const size_t n = std::strlen(expected) + 1;
    return rva != 0 && readable(image, rva, n) &&
           _strnicmp(reinterpret_cast<const char*>(image.base + rva), expected, n) == 0;
}

// The address in the slot of ordinal 1, or of the name GameInputCreate.
inline void* bound(const Image& image, const Descriptor& d, bool by_ordinal)
{
    for (uint64_t i = 0; i < 4096; ++i) {
        const uint64_t name_at = d.OriginalFirstThunk + i * 8, slot_at = d.FirstThunk + i * 8;
        if (d.OriginalFirstThunk == 0 || d.FirstThunk == 0 || !readable(image, name_at, 8) || !readable(image, slot_at, 8))
            return nullptr;
        uint64_t entry = 0;
        std::memcpy(&entry, image.base + name_at, 8);
        if (entry == 0)
            return nullptr;
        const bool ours = IMAGE_SNAP_BY_ORDINAL64(entry) ? by_ordinal && IMAGE_ORDINAL64(entry) == 1
                                                         : name_is(image, entry + 2, "GameInputCreate");
        if (!ours)
            continue;
        void* address = nullptr;
        std::memcpy(&address, image.base + slot_at, 8);
        // A slot nobody has bound yet still holds the ordinal or a small RVA.
        return gi::executable_memory(address) ? address : nullptr;
    }
    return nullptr;
}

inline void* in_directory(const Image& image, const char* dll, bool by_ordinal)
{
    const uint64_t at = image.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (at == 0)
        return nullptr;
    const auto read = [&](uint64_t rva, Descriptor& d) {
        if (!readable(image, rva, sizeof(d)))
            return false;
        std::memcpy(&d, image.base + rva, sizeof(d));
        return d.Name != 0 && d.FirstThunk != 0 && d.Name < image.size && d.FirstThunk < image.size;
    };
    // larp-loader points the directory at its empty terminator: then the table is before it.
    Descriptor d{};
    const bool forward = read(at, d);
    for (uint64_t i = forward ? 0 : 1; i < 1024; ++i) {
        const uint64_t step = i * sizeof(d);
        if ((!forward && step > at) || !read(forward ? at + step : at - step, d))
            break;
        if (name_is(image, d.Name, dll))
            if (void* const found = bound(image, d, by_ordinal))
                return found;
    }
    return nullptr;
}

// The original descriptor, found by its DLL name in read-only data (about 9 MB in 1.0.2.1).
inline void* in_read_only_data(const Image& image)
{
    constexpr char kName[] = "gameinput.dll"; // with its terminator
    const auto each_section = [&](auto&& visit) -> void* {
        for (unsigned i = 0; i < image.nt.FileHeader.NumberOfSections; ++i) {
            IMAGE_SECTION_HEADER s{};
            const uint64_t at = image.sections + i * sizeof(s);
            if (!readable(image, at, sizeof(s)))
                break;
            std::memcpy(&s, image.base + at, sizeof(s));
            const DWORD kind = s.Characteristics & (IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_EXECUTE);
            if (kind != IMAGE_SCN_MEM_READ)
                continue;
            // Protections can differ inside a section: go by what is mapped alike.
            for (uint64_t rva = s.VirtualAddress, end = rva + s.Misc.VirtualSize; rva < end && rva < image.size;) {
                MEMORY_BASIC_INFORMATION m{};
                if (!VirtualQuery(image.base + rva, &m, sizeof(m)))
                    break;
                uint64_t stop = uint64_t(static_cast<const uint8_t*>(m.BaseAddress) - image.base) + m.RegionSize;
                stop = stop < end ? stop : end;
                stop = stop < image.size ? stop : image.size;
                if (stop <= rva)
                    break;
                if (gi::readable_memory(image.base + rva, size_t(stop - rva)))
                    if (void* const found = visit(rva, stop))
                        return found;
                rva = stop;
            }
        }
        return nullptr;
    };
    return each_section([&](uint64_t from, uint64_t to) -> void* {
        for (uint64_t p = from; p + sizeof(kName) <= to; ++p) {
            // Both cases of the first letter, by memchr's speed on the common one.
            const auto* g = static_cast<const uint8_t*>(std::memchr(image.base + p, 'G', size_t(to - p)));
            if (!g)
                break;
            p = uint64_t(g - image.base);
            if (p + sizeof(kName) > to || _strnicmp(reinterpret_cast<const char*>(g), kName, sizeof(kName)) != 0)
                continue;
            const uint32_t name = uint32_t(p);
            void* const found = each_section([&](uint64_t a, uint64_t b) -> void* {
                for (uint64_t q = (a + 3) & ~uint64_t(3); q + sizeof(Descriptor) <= b; q += 4) {
                    Descriptor d;
                    std::memcpy(&d, image.base + q, sizeof(d));
                    if (d.Name != name)
                        continue;
                    if (void* const create = bound(image, d, true))
                        return create;
                }
                return nullptr;
            });
            if (found)
                return found;
        }
        return nullptr;
    });
}

} // namespace lookup

inline GameInputSlot find_game_input(uint64_t image_base)
{
    lookup::Image image;
    if (!lookup::open(image_base, image))
        return {};
    if (void* const f = lookup::in_directory(image, "GameInput.dll", true))
        return {f, "the game's import table"};
    if (void* const f = lookup::in_directory(image, "larp_hal.dll", false))
        return {f, "larp_hal.dll"};
    if (void* const f = lookup::in_read_only_data(image))
        return {f, "the game's original import slot"};
    return {};
}

// VISE's reader uses the function in its cache before it looks for one.
inline void use_game_input(void* create)
{
    gi::cached_create_fn_slot().store(create, std::memory_order_release);
}

} // namespace hsm
