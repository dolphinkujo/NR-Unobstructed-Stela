#pragma once

#include <windows.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace aob {

struct PatternByte {
    uint8_t value;
    bool wildcard;
};

inline std::vector<PatternByte> ParsePattern(const char* pat) {
    std::vector<PatternByte> out;
    const char* p = pat;
    while (*p) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) break;
        if (*p == '?') {
            out.push_back({0, true});
            while (*p == '?') ++p;
        } else {
            char buf[3] = {p[0], p[1], 0};
            uint8_t v = static_cast<uint8_t>(std::strtoul(buf, nullptr, 16));
            out.push_back({v, false});
            p += (p[1] ? 2 : 1);
        }
    }
    return out;
}

inline bool GetFirstTextSection(uintptr_t& out_base, size_t& out_size) {
    HMODULE mod = GetModuleHandleW(nullptr);
    if (!mod) return false;
    auto base = reinterpret_cast<uintptr_t>(mod);
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (std::memcmp(sec[i].Name, ".text", 5) == 0) {
            out_base = base + sec[i].VirtualAddress;
            out_size = sec[i].Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

inline uintptr_t ScanText(const char* pattern) {
    uintptr_t start = 0;
    size_t size = 0;
    if (!GetFirstTextSection(start, size)) return 0;

    auto bytes = ParsePattern(pattern);
    if (bytes.empty() || size < bytes.size()) return 0;

    const auto* mem = reinterpret_cast<const uint8_t*>(start);
    const size_t limit = size - bytes.size();
    const uint8_t first = bytes[0].value;
    const bool first_wc = bytes[0].wildcard;

    for (size_t i = 0; i <= limit; ++i) {
        if (!first_wc && mem[i] != first) continue;
        bool ok = true;
        for (size_t j = 1; j < bytes.size(); ++j) {
            if (!bytes[j].wildcard && mem[i + j] != bytes[j].value) {
                ok = false;
                break;
            }
        }
        if (ok) return start + i;
    }
    return 0;
}

inline uintptr_t ResolveRip(uintptr_t insn_addr, size_t disp_offset, size_t insn_len) {
    int32_t disp = *reinterpret_cast<const int32_t*>(insn_addr + disp_offset);
    return insn_addr + insn_len + static_cast<intptr_t>(disp);
}

inline bool IsValidUserPtr(uintptr_t p) {
    return p >= 0x10000ULL && p < 0x00007FFFFFFFFFFFULL;
}

template <typename T>
inline bool IsValidUserPtr(T* p) {
    return IsValidUserPtr(reinterpret_cast<uintptr_t>(p));
}

} // namespace aob
