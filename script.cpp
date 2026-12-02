#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "inc/main.h"
#include "inc/natives.h"
//LOD Light Limits Patch for GTA V (2026-12-01)
//by Hydraxonn and Gemini lol


// Visibility list cap (16-bit max safe)
constexpr uint32_t NEW_LIGHT_CAP = 0xFFF0;
constexpr uint8_t  NEW_SHIFT = 0x11;
constexpr size_t   NEW_BUFFER_SIZE = (3ULL << NEW_SHIFT) * 2;

// Downstream GPU vertex buffer caps (point / spot / capsule)
constexpr uint32_t NEW_POINT_CAP = 0x4000; // 512  -> 16,384
constexpr uint32_t NEW_SPOT_CAP = 0x8000; // 6144 -> 32,768
constexpr uint32_t NEW_CAPSULE_CAP = 0x1000; // 384  -> 4,096

static volatile uint32_t* g_lightCountPtr = nullptr;
static bool g_visPatchApplied = false;
static bool g_vbPatchApplied = false;

static uint8_t* FindPattern(uint8_t* base, size_t size, const uint8_t* pattern, const char* mask) {
    size_t len = std::strlen(mask);
    for (size_t i = 0; i <= size - len; ++i) {
        bool match = true;
        for (size_t j = 0; j < len; ++j) {
            if (mask[j] == 'x' && base[i + j] != pattern[j]) {
                match = false;
                break;
            }
        }
        if (match) return base + i;
    }
    return nullptr;
}

static void* AllocNearModule(uintptr_t moduleBase, size_t size) {
    constexpr uintptr_t STEP = 0x10000;
    constexpr uintptr_t MAX_RANGE = 0x70000000;
    for (uintptr_t offset = STEP; offset < MAX_RANGE; offset += STEP) {
        if (void* p = VirtualAlloc(reinterpret_cast<void*>(moduleBase + offset), size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))
            return p;
        if (moduleBase > offset) {
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(moduleBase - offset), size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))
                return p;
        }
    }
    return nullptr;
}

template <typename T>
static void WriteMem(void* addr, T value) {
    DWORD oldProtect;
    VirtualProtect(addr, sizeof(T), PAGE_EXECUTE_READWRITE, &oldProtect);
    *reinterpret_cast<T*>(addr) = value;
    VirtualProtect(addr, sizeof(T), oldProtect, &oldProtect);
}

static void PatchRipRel32(uint8_t* dispAddr, void* target) {
    intptr_t rel = reinterpret_cast<intptr_t>(target) - reinterpret_cast<intptr_t>(dispAddr + 4);
    WriteMem<int32_t>(dispAddr, static_cast<int32_t>(rel));
}

static void ApplyPatch() {
    auto* base = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr));
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    size_t imgSize = nt->OptionalHeader.SizeOfImage;

    // --- 1. Visibility list patch (6,144 -> 65,520) ---
    const uint8_t writerBufPat[] = {
        0x48, 0x8D, 0x05, 0x00, 0x00, 0x00, 0x00,
        0x4C, 0x8D, 0x34, 0x49,
        0x4D, 0x8D, 0x3C, 0x8F,
        0x65, 0x48, 0x8B, 0x0C, 0x25, 0x58, 0x00, 0x00, 0x00,
        0x49, 0xC1, 0xE6, 0x0D
    };
    uint8_t* writerBuf = FindPattern(base, imgSize, writerBufPat, "xxx????xxxxxxxxxxxxxxxxxxxxx");

    const uint8_t writerCmpPat[] = {
        0x41, 0x81, 0xF8, 0x00, 0x18, 0x00, 0x00,
        0x0F, 0x83, 0x00, 0x00, 0x00, 0x00,
        0x41, 0xBA, 0x80, 0x00, 0x00, 0x00
    };
    uint8_t* writerCmp = FindPattern(base, imgSize, writerCmpPat, "xxxxxxxxx????xxxxxx");

    const uint8_t readerBufPat[] = {
        0x48, 0x8D, 0x0D, 0x00, 0x00, 0x00, 0x00,
        0x48, 0xC1, 0xE7, 0x0D,
        0xF3, 0x0F, 0x10, 0x80
    };
    uint8_t* readerBuf = FindPattern(base, imgSize, readerBufPat, "xxx????xxxxxxxx");

    if (writerBuf && writerCmp && readerBuf) {
        int32_t countRva = *reinterpret_cast<int32_t*>(writerBuf - 7);
        g_lightCountPtr = reinterpret_cast<volatile uint32_t*>(base + countRva);

        if (void* newBuffer = AllocNearModule(reinterpret_cast<uintptr_t>(base), NEW_BUFFER_SIZE)) {
            PatchRipRel32(writerBuf + 3, newBuffer);
            PatchRipRel32(readerBuf + 3, newBuffer);
            WriteMem<uint8_t>(writerBuf + 27, NEW_SHIFT);
            WriteMem<uint8_t>(readerBuf + 10, NEW_SHIFT);
            WriteMem<uint32_t>(writerCmp + 3, NEW_LIGHT_CAP);
            g_visPatchApplied = true;
        }
    }

    // --- 2. Downstream GPU vertex buffer & render cap patches ---
    const uint8_t initPointPat[] = {
        0x45, 0x8B, 0xCC, 0x45, 0x8B, 0xC6, 0xB9, 0x00, 0x02, 0x00, 0x00,
        0x48, 0x8B, 0xD0, 0x40, 0x88, 0x74, 0x24, 0x28, 0x48, 0x89, 0x74, 0x24, 0x20
    };
    const uint8_t initSpotPat[] = {
        0x45, 0x8B, 0xCC, 0x45, 0x8B, 0xC6, 0xB9, 0x00, 0x18, 0x00, 0x00,
        0x48, 0x8B, 0xD0, 0x40, 0x88, 0x74, 0x24, 0x28, 0x48, 0x89, 0x74, 0x24, 0x20
    };
    const uint8_t initCapPat[] = {
        0x45, 0x8B, 0xCC, 0x45, 0x8B, 0xC6, 0xB9, 0x80, 0x01, 0x00, 0x00,
        0x48, 0x8B, 0xD0, 0x40, 0x88, 0x74, 0x24, 0x28, 0x48, 0x89, 0x74, 0x24, 0x20
    };

    const uint8_t cmpPointPat[] = {
        0x41, 0x81, 0xFE, 0x00, 0x02, 0x00, 0x00, 0x0F, 0x83, 0x00, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x10
    };
    const uint8_t cmpSpotPat[] = {
        0x41, 0x81, 0xFD, 0x00, 0x18, 0x00, 0x00, 0x0F, 0x83, 0x00, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x10
    };
    const uint8_t cmpCapPat[] = {
        0x41, 0x81, 0xF9, 0x80, 0x01, 0x00, 0x00, 0x0F, 0x83, 0x00, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0x54, 0x24
    };

    uint8_t* initPoint = FindPattern(base, imgSize, initPointPat, "xxxxxxxxxxxxxxxxxxxxxxxx");
    uint8_t* initSpot = FindPattern(base, imgSize, initSpotPat, "xxxxxxxxxxxxxxxxxxxxxxxx");
    uint8_t* initCap = FindPattern(base, imgSize, initCapPat, "xxxxxxxxxxxxxxxxxxxxxxxx");
    uint8_t* cmpPoint = FindPattern(base, imgSize, cmpPointPat, "xxxxxxxxx????xxx");
    uint8_t* cmpSpot = FindPattern(base, imgSize, cmpSpotPat, "xxxxxxxxx????xxx");
    uint8_t* cmpCap = FindPattern(base, imgSize, cmpCapPat, "xxxxxxxxx????xxxx");

    if (initPoint && initSpot && initCap && cmpPoint && cmpSpot && cmpCap) {
        WriteMem<uint32_t>(initPoint + 7, NEW_POINT_CAP);
        WriteMem<uint32_t>(cmpPoint + 3, NEW_POINT_CAP);

        WriteMem<uint32_t>(initSpot + 7, NEW_SPOT_CAP);
        WriteMem<uint32_t>(cmpSpot + 3, NEW_SPOT_CAP);

        WriteMem<uint32_t>(initCap + 7, NEW_CAPSULE_CAP);
        WriteMem<uint32_t>(cmpCap + 3, NEW_CAPSULE_CAP);

        g_vbPatchApplied = true;
    }
}

static void DrawDebugText(const char* text, float x, float y) {
    UI::SET_TEXT_FONT(0);
    UI::SET_TEXT_SCALE(0.35f, 0.35f);
    UI::SET_TEXT_COLOUR(255, 255, 255, 230);
    UI::SET_TEXT_OUTLINE();
    UI::_SET_TEXT_ENTRY("STRING");
    UI::_ADD_TEXT_COMPONENT_STRING(const_cast<char*>(text));
    UI::_DRAW_TEXT(x, y);
}

static void ScriptMain() {
    bool showHud = false;
    bool prevToggle = false;

    while (true) {
        bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        bool f12 = (GetAsyncKeyState(VK_F12) & 0x8000) != 0;
        bool down = ctrl && f12;

        if (down && !prevToggle) showHud = !showHud;
        prevToggle = down;

        if (showHud) {
            char buf[160];
            if (g_visPatchApplied && g_lightCountPtr) {
                std::snprintf(buf, sizeof(buf), "LOD Lights: %u / %u (Buf1: %u) | VB: %s",
                    g_lightCountPtr[0], NEW_LIGHT_CAP, g_lightCountPtr[1],
                    g_vbPatchApplied ? "OK" : "FAIL");
            }
            else {
                std::snprintf(buf, sizeof(buf), "LOD Lights: Patch FAIL | VB: %s",
                    g_vbPatchApplied ? "OK" : "FAIL");
            }
            DrawDebugText(buf, 0.015f, 0.08f);
        }

        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        ApplyPatch();
        scriptRegister(hModule, ScriptMain);
    }
    else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(hModule);
    }
    return TRUE;
}