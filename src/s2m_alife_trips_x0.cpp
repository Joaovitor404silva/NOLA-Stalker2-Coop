#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>

#include <polyhook2/Detour/x64Detour.hpp>
#include "s2x_hot.h"

#include "s2x.h"
#include "s2m_alife_trips_logic.h"

namespace
{
    x0::Flag F_life("alifelife");

    // exe+0xbd61b0: target lair choice of one squad member (squad brain, unit, min, max); returns nonzero when an order was given.
    // exe+0x25f9074: lair filter (registry, lair, unit), nonzero = not allowed; the call inside the search loop returns to exe+0xbd6701.
    // exe+0x9ee10d0: search radius, 70000 cm.
    // exe+0xbd7cbc: called once, right after a target was found and before the game uses the squad's camp again.
    // unit+0x98 squad ; squad+0x10 id, +0x88 members, +0x178 camp (lair).
    using PickFn = uint64_t(__fastcall*)(int64_t, int64_t, int, int);
    using FoundFn = void(__fastcall*)(int64_t);
    using SkipFn = uint64_t(__fastcall*)(int64_t, int64_t, int64_t);

    uint64_t g_ptramp = 0, g_stramp = 0, g_ftramp = 0;
    PLH::x64Detour* g_pdet = nullptr;
    PLH::x64Detour* g_sdet = nullptr;
    PLH::x64Detour* g_fdet = nullptr;
    bool g_tried = false;
    volatile LONG g_on = 0, g_share = 0;
    volatile LONG64 g_picks = 0, g_rolled = 0, g_trips = 0, g_back = 0, g_leaveTry = 0, g_left = 0;
    volatile LONG g_period = 0;
    std::mutex g_m;
    std::unordered_map<uint32_t, double> g_next;
    struct Player
    {
        bool on = false;
        float x = 0, y = 0;
        double next = 0;
        int fails = 0;
    };
    Player g_pl[1 + x0::kMaxClients];   // under g_m ; 0 = host
    volatile LONG g_visit = 0;
    double g_visitTry = 0;
    volatile LONG64 g_visitTries = 0, g_visits = 0;
    // The search changes two things other code can read (radius, the squad's camp). One search at a time; a second one gets the stock choice.
    volatile LONG g_busy = 0, g_tid = 0;
    volatile LONG64 g_otherThread = 0, g_overlap = 0, g_quest = 0;
    thread_local bool t_visit = false;
    thread_local float t_px = 0, t_py = 0, t_pass = 0;
    thread_local int64_t t_squad = 0, t_camp = 0;
    thread_local alife_trips::Trip t_trip;
    thread_local uint32_t t_seed = 0;

    uint8_t* exe() { return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); }
    volatile float* radius() { return reinterpret_cast<volatile float*>(exe() + 0x9ee10d0); }

    bool eq_seh(const uint8_t* p, const uint8_t* b, size_t n)
    {
        __try { return std::memcmp(p, b, n) == 0; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    uint64_t __fastcall skip_detour(int64_t reg, int64_t lair, int64_t unit)
    {
        if (t_visit && lair && unit && _ReturnAddress() == exe() + 0xbd6701)
        {
            const float* l = reinterpret_cast<const float*>(lair + 0x20);
            const float* u = reinterpret_cast<const float*>(unit + 0x28);
            if (!alife_trips::passes(u[0], u[1], l[0], l[1], t_px, t_py, t_pass)) return 1;
        }
        if (t_trip.on && lair && unit && _ReturnAddress() == exe() + 0xbd6701)
        {
            const float* l = reinterpret_cast<const float*>(lair + 0x20);
            const float* u = reinterpret_cast<const float*>(unit + 0x28);
            if (alife_trips::skip(t_trip, u[0], u[1], l[0], l[1])) return 1;
        }
        return reinterpret_cast<SkipFn>(g_stramp)(reg, lair, unit);
    }

    uint64_t wide(int64_t brain, int64_t unit, int lo, int hi, float stock)
    {
        uint64_t r = 0;
        *radius() = t_trip.radius;
        __try { r = reinterpret_cast<PickFn>(g_ptramp)(brain, unit, lo, hi); }
        __finally { *radius() = stock; t_trip.on = false; }
        return r;
    }

    void camp_back()
    {
        if (!t_squad) return;
        *reinterpret_cast<int64_t*>(t_squad + 0x178) = t_camp;
        t_squad = 0;
    }

    void __fastcall found_detour(int64_t brain)
    {
        camp_back();
        reinterpret_cast<FoundFn>(g_ftramp)(brain);
    }

    uint64_t leave_call(int64_t brain, int64_t unit, int lo, int hi, int64_t squad, int64_t camp)
    {
        uint64_t r = 0;
        t_camp = camp;
        t_squad = squad;
        *reinterpret_cast<int64_t*>(squad + 0x178) = 0;
        __try { r = reinterpret_cast<PickFn>(g_ptramp)(brain, unit, lo, hi); }
        __finally { camp_back(); }
        return r;
    }

    uint64_t visit_call(int64_t brain, int64_t unit, int lo, int hi, int64_t squad, int64_t camp)
    {
        uint64_t r = 0;
        float stock = *radius();
        *radius() = alife_trips::kVisitRadius;
        t_visit = true;
        __try { r = camp ? leave_call(brain, unit, lo, hi, squad, camp) : reinterpret_cast<PickFn>(g_ptramp)(brain, unit, lo, hi); }
        __finally { t_visit = false; *radius() = stock; }
        return r;
    }

    // The player who is owed a visitor and whom this unit could reach; at most one search a second.
    int visit_for(float ux, float uy)
    {
        std::lock_guard<std::mutex> l(g_m);
        double now = x0::now();
        if (now < g_visitTry) return -1;
        for (int i = 0; i < 1 + x0::kMaxClients; ++i)
        {
            Player& p = g_pl[i];
            if (!p.on || now < p.next || !alife_trips::visitor(ux, uy, p.x, p.y)) continue;
            g_visitTry = now + 1;
            t_px = p.x;
            t_py = p.y;
            t_pass = alife_trips::visit_pass(p.fails++);
            return i;
        }
        return -1;
    }

    void visit_done(int who, float ux, float uy, uint32_t squad, int most)
    {
        double now = x0::now(), period = g_visit;
        {
            std::lock_guard<std::mutex> l(g_m);
            for (int i = 0; i < 1 + x0::kMaxClients; ++i)   // players standing together share the visitor
                if (g_pl[i].on && (i == who || alife_trips::dist2(g_pl[i].x, g_pl[i].y, t_px, t_py) < 15000.f * 15000.f))
                {
                    g_pl[i].fails = 0;
                    g_pl[i].next = now + period * (0.7 + 0.6 * ((alife_trips::next(t_seed) >> 8) / 16777216.0));
                }
        }
        InterlockedIncrement64(&g_visits);
        float m = alife_trips::dist2(ux, uy, t_px, t_py);
        x0::logf("NOLA alifevisit: squad 0x%x (up to %d) sent past player %d, now %.0f m away, route within %.0f m", squad, most, who, std::sqrt(m) / 100.f, t_pass / 100.f);
    }

    bool leave_now(uint32_t id, double period)
    {
        std::lock_guard<std::mutex> l(g_m);
        if (g_next.size() > 4000) g_next.clear();
        return alife_trips::leave_due(g_next[id], x0::now(), period, t_seed);
    }

    // unit+0x660 AI -> +0x38 prototype -> +0x154 "marked as quest agent" (the game's own test). squad+0x80 members, stride 0x18, unit at +8.
    bool quest_squad(int64_t squad)
    {
        int n = *reinterpret_cast<int32_t*>(squad + 0x88);
        int64_t m = *reinterpret_cast<int64_t*>(squad + 0x80);
        if (!m || n < 0 || n > 64) return true;
        for (int i = 0; i < n; ++i)
        {
            int64_t u = *reinterpret_cast<int64_t*>(m + i * 0x18 + 8);
            int64_t ai = u ? *reinterpret_cast<int64_t*>(u + 0x660) : 0;
            int64_t proto = ai ? *reinterpret_cast<int64_t*>(ai + 0x38) : 0;
            if (proto && *reinterpret_cast<uint8_t*>(proto + 0x154)) return true;
        }
        return false;
    }

    uint64_t pick_alone(int64_t brain, int64_t unit, int lo, int hi);

    uint64_t __fastcall pick_detour(int64_t brain, int64_t unit, int lo, int hi)
    {
        if (!g_on || !unit) return reinterpret_cast<PickFn>(g_ptramp)(brain, unit, lo, hi);
        LONG me = (LONG)GetCurrentThreadId(), first = InterlockedCompareExchange(&g_tid, me, 0);
        if (first && first != me) InterlockedIncrement64(&g_otherThread);
        if (InterlockedCompareExchange(&g_busy, 1, 0))
        {
            InterlockedIncrement64(&g_overlap);
            return reinterpret_cast<PickFn>(g_ptramp)(brain, unit, lo, hi);
        }
        uint64_t r = 0;
        __try { r = pick_alone(brain, unit, lo, hi); }
        __finally { InterlockedExchange(&g_busy, 0); }
        return r;
    }

    uint64_t pick_alone(int64_t brain, int64_t unit, int lo, int hi)
    {
        PickFn stockPick = reinterpret_cast<PickFn>(g_ptramp);
        InterlockedIncrement64(&g_picks);
        int64_t own = *reinterpret_cast<int64_t*>(unit + 0x98);
        if (!own || quest_squad(own))
        {
            InterlockedIncrement64(&g_quest);
            return stockPick(brain, unit, lo, hi);
        }
        if (!t_seed) t_seed = (uint32_t)__rdtsc() | 1u;
        LONG period = g_period;
        if (int64_t squad = period > 0 || g_visit > 0 ? *reinterpret_cast<int64_t*>(unit + 0x98) : 0)
        {
            int64_t camp = *reinterpret_cast<int64_t*>(squad + 0x178);
            int most = camp ? alife_trips::leave_max(*reinterpret_cast<int32_t*>(squad + 0x88), lo, hi) : 0;
            int send = camp ? most : hi;
            const float* u = reinterpret_cast<const float*>(unit + 0x28);
            int who = send > 0 && g_visit > 0 ? visit_for(u[0], u[1]) : -1;
            if (who >= 0)
            {
                uint32_t id = *reinterpret_cast<uint32_t*>(squad + 0x10);
                float ux = u[0], uy = u[1];
                InterlockedIncrement64(&g_visitTries);
                if (uint64_t r = visit_call(brain, unit, lo, send, squad, camp); r & 0xff)
                {
                    visit_done(who, ux, uy, id, send);
                    return r;
                }
            }
            if (most && period > 0 && leave_now(*reinterpret_cast<uint32_t*>(squad + 0x10), period))
            {
                InterlockedIncrement64(&g_leaveTry);
                uint64_t r = leave_call(brain, unit, lo, most, squad, camp);
                if (r & 0xff) { InterlockedIncrement64(&g_left); return r; }
                return stockPick(brain, unit, lo, hi);
            }
        }
        float stock = *radius();
        alife_trips::Trip t = alife_trips::roll(true, (int)g_share, stock, t_seed);
        if (!t.on) return stockPick(brain, unit, lo, hi);
        InterlockedIncrement64(&g_rolled);
        t_trip = t;
        uint64_t r = wide(brain, unit, lo, hi, stock);
        if (r & 0xff) { InterlockedIncrement64(&g_trips); return r; }
        InterlockedIncrement64(&g_back);
        return stockPick(brain, unit, lo, hi);
    }

    bool hook_one(uint8_t* p, uint64_t cb, uint64_t* tramp, PLH::x64Detour*& det)
    {
        det = new x0::hot::Detour((uint64_t)p, cb, tramp);
        if (det->hook()) return true;
        delete det;
        det = nullptr;
        *tramp = 0;
        return false;
    }

    bool install()
    {
        if (g_pdet) return true;
        if (g_tried) return false;
        g_tried = true;
        static const uint8_t p[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xec, 0x58, 0x02, 0x00, 0x00, 0x44, 0x0f, 0x29, 0x8c, 0x24};
        static const uint8_t s[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x78, 0x66, 0x44, 0x0f, 0x29, 0x44, 0x24, 0x60};
        static const uint8_t f[] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xce, 0x8b, 0xb9, 0x6c, 0x01, 0x00, 0x00, 0x8b, 0x91, 0x68, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x89};
        static const uint8_t c[] = {0xe8, 0x73, 0x29, 0xa2, 0x01};
        if (!eq_seh(exe() + 0xbd61b0, p, sizeof p) || !eq_seh(exe() + 0x25f9074, s, sizeof s) || !eq_seh(exe() + 0xbd66fc, c, sizeof c) || !eq_seh(exe() + 0xbd7cbc, f, sizeof f) ||
            !hook_one(exe() + 0xbd7cbc, (uint64_t)&found_detour, &g_ftramp, g_fdet) ||
            !hook_one(exe() + 0x25f9074, (uint64_t)&skip_detour, &g_stramp, g_sdet) || !hook_one(exe() + 0xbd61b0, (uint64_t)&pick_detour, &g_ptramp, g_pdet))
        {
            x0::log("NOLA alifelife: target choice of the A-Life squads not found in this game version: stock choice kept");
            return false;
        }
        x0::log("NOLA alifelife: hooks in (target choice exe+0xbd61b0, lair filter exe+0x25f9074): camp squads send people out, some squads take longer trips");
        return true;
    }

    bool host_pos_seh(float* out)
    {
        __try
        {
            uint32_t i = *reinterpret_cast<volatile uint32_t*>(exe() + 0x9ee1140) & 0x7ffffff;
            uint8_t* c = exe() + 0xa2ff130;
            for (; c && i >= 0x400; i -= 0x400) c = *reinterpret_cast<uint8_t**>(c);
            if (!c) return false;
            const uint8_t* e = c + 0x10 + size_t(i) * 0x700;
            if (!(e[0x14] & 0x10)) return false;
            std::memcpy(out, e + 0x28, 8);
            return std::isfinite(out[0]) && std::isfinite(out[1]);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    void players()
    {
        float h[2]{};
        bool host = host_pos_seh(h);
        std::lock_guard<std::mutex> l(g_m);
        double now = x0::now();
        auto put = [&](Player& p, bool on, float x, float y) {
            if (on && !p.on) p.next = now + 30;
            p.on = on;
            p.x = x;
            p.y = y;
        };
        put(g_pl[0], host, h[0], h[1]);
        bool live[x0::kMaxClients]{};
        x0::each_view([&](int v, const x0::Snap& r, const x0::Peer& p) {
            if (v < 0 || v >= x0::kMaxClients || !r.has_pos || p.state != x0::Peer::up || p.left) return;
            live[v] = true;
            put(g_pl[1 + v], true, (float)r.x, (float)r.y);
        });
        for (int v = 0; v < x0::kMaxClients; ++v)
            if (!live[v]) g_pl[1 + v].on = false;
    }

    void feed()
    {
        bool on = x0::is_host() && F_life.on();
        int share = x0::fi("alifetrip", 0);
        InterlockedExchange(&g_share, share < 0 ? 0 : share > 100 ? 100 : share);
        InterlockedExchange(&g_period, x0::fi("alifeleave", 600));
        InterlockedExchange(&g_visit, x0::fi("alifevisit", 180));
        if (on) players();
        if (on && !install()) on = false;
        if (InterlockedExchange(&g_on, on ? 1 : 0) != (on ? 1 : 0)) x0::log(on ? "NOLA alifelife: on" : "NOLA alifelife: off, stock choice");
    }

    void report()
    {
        if (!g_pdet) return;
        char b[400];
        std::snprintf(b, sizeof b, "NOLA alifelife 60 s: on=%d share=%d choices=%lld rolled=%lld long_trips=%lld no_lair_stock=%lld leave_tries=%lld left_camp=%lld visit_tries=%lld visits=%lld other_thread=%lld overlap=%lld quest_stock=%lld radius=%.0f", (int)g_on, (int)g_share, (long long)g_picks, (long long)g_rolled, (long long)g_trips, (long long)g_back, (long long)g_leaveTry, (long long)g_left, (long long)g_visitTries, (long long)g_visits, (long long)g_otherThread, (long long)g_overlap, (long long)g_quest, *radius());
        x0::log(b);
    }

    double g_at = 0;
    void init()
    {
        x0::every(x0::Mod::bodies, "alifelife", x0::Rate::t1000, [] { feed(); if (x0::now() - g_at >= 60) { g_at = x0::now(); report(); } });
    }
    ::x0::ModReg g_reg(::x0::Mod::bodies, "alifelife", &init);
}
