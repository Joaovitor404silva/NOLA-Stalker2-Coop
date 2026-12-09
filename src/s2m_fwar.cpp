// Faction-war teardown guard (#33).
// When a world is torn down (in-world save load, LoadMap, a manager reset before a load) the game destroys each faction war
// and FUN_1467a7a06 takes the war out of its participants: war guid (+0xa0) -> prototype -> the prototype's guid array
// (+0xa0, count +0xa8). When the guid resolves to no prototype the game reads that array from the wrong object and dies
// with an access violation in CityHash (FUN_1422a0aa0 < FUN_1457eed86 < FUN_1467a7a06), build 26123434.
// Seen on a guest whose own world (another campaign) was replaced by the host's world in-world; reproduced on pair 2 by
// giving a live war an unknown guid and reloading. The guard runs the stock function and swallows that one fault: the war
// is still destroyed by its caller, only the participant bookkeeping of a world that is going away is skipped.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <string>

#include <polyhook2/Detour/x64Detour.hpp>
#include "s2x_hot.h"

#include "s2x.h"

namespace
{
    uint8_t* exe() { return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); }

    bool rd_seh(const void* p, void* out, size_t n)
    {
        __try { std::memcpy(out, p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    const uintptr_t kLeave = 0x67a7a06;
    const uintptr_t kWorld = 0xb0f6530;

    using LeaveFn = void (*)(void*);

    x0::Flag F_fwar("fwarsafe");

    uint64_t g_tramp = 0;
    PLH::x64Detour* g_det = nullptr;
    bool g_tried = false;
    int g_n = 0;

    bool match(const uint8_t* p)
    {
        uint8_t b[35];
        if (!rd_seh(p, b, sizeof b)) return false;
        const uint8_t a0[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x38, 0x48, 0x89, 0xce, 0x48, 0x8b, 0x05};
        const uint8_t a1[] = {0x48, 0x31, 0xe0, 0x48, 0x89, 0x44, 0x24, 0x30, 0x48, 0x8b, 0x0d};
        if (std::memcmp(b, a0, sizeof a0) || std::memcmp(b + 19, a1, sizeof a1) || b[34] != 0xe8) return false;
        int32_t r;
        std::memcpy(&r, b + 30, 4);
        return p + 34 + r == exe() + kWorld;
    }

    bool leave_seh(void* war)
    {
        __try
        {
            reinterpret_cast<LeaveFn>(g_tramp)(war);
            return true;
        }
        __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
        {
            return false;
        }
    }

    void leave_detour(void* war)
    {
        if (!F_fwar.on())
        {
            reinterpret_cast<LeaveFn>(g_tramp)(war);
            return;
        }
        if (leave_seh(war)) return;
        ++g_n;
        x0::logf("NOLA fwar: a faction war with no usable prototype was being removed (exe+0x67a7a06 faulted, #%d): fault swallowed, the war is dropped without its participant list and the load goes on", g_n);
    }

    void install()
    {
        if (g_det || g_tried) return;
        g_tried = true;
        uint8_t* b = exe();
        if (!match(b + kLeave))
        {
            x0::log("NOLA fwar: faction war removal exe+0x67a7a06 with unexpected bytes: teardown guard NOT installed");
            return;
        }
        g_det = new x0::hot::Detour((uint64_t)(b + kLeave), (uint64_t)&leave_detour, &g_tramp);
        if (!g_det->hook())
        {
            delete g_det;
            g_det = nullptr;
            g_tramp = 0;
            x0::log("NOLA fwar: detour of the faction war removal exe+0x67a7a06 failed: teardown guard NOT installed");
            return;
        }
        x0::logf("NOLA fwar: faction war removal exe+0x67a7a06 hooked (fwarsafe=%d)", (int)F_fwar.i());
    }

    void init()
    {
        x0::every(x0::Mod::save, "fwarInstall", x0::Rate::t1000, [] { install(); });
        x0::status(x0::Mod::save, [] { return std::string("fwar: ") + (g_det ? "hooked" : "off") + " flag=" + std::to_string(F_fwar.i()) + " faults=" + std::to_string(g_n); });
    }

    ::x0::ModReg g_reg(::x0::Mod::save, "fwar", &init);
}
