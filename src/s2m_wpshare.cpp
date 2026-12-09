#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "s2m_bodies.h"
#include "s2m_pcompass_logic.h"
#include "s2m_wpshare_logic.h"
#include "s2x.h"

namespace
{
    uint8_t* exe() { return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); }

    // Same functions s2m_pcompass already calls on build 26123434. The page
    // UFunction takes a normalized map position and is absent while the map is closed.
    const uint32_t kMarkAdd = 0xd05340;
    const uint32_t kMarkDel = 0xd01d10;
    const uint32_t kMarkBucket = 0x9b51cc;
    const uint32_t kMarkMove = 0xd2296;
    const uint32_t kMapMgr = 0xa2c8650;

    using AddFn = void* (*)(uint64_t, int32_t, uint32_t, uint32_t*);
    using DelFn = void (*)(uint64_t, uint32_t);
    using BucketFn = void (*)(uint64_t, const double*);
    using MoveFn = void (*)(uint64_t, const float*);

    x0::Flag F_wpshare("wpshare");

    struct St
    {
        bool failed = false;
        double holdUntil = 0;
        int saves = 0;
        int addLog = 0;
        int delLog = 0;
        int moveLog = 0;
        int sendLog = 0;
        bool dropLog = false;
        bool extraLog = false;
        bool zeroLog = false;
        bool badLog = false;
        std::string published = "0";
        std::string lastSent;
        std::vector<wpsh::Pin> remote[wpsh::kViews];
        std::array<wpsh::Slot, wpsh::kSlots> slots{};
        std::mutex mu;
    };
    St g;
    const double kSaveHold = 0.5;

    uint64_t mgr()
    {
        uint64_t v = 0;
        __try { std::memcpy(&v, exe() + kMapMgr, 8); } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0; }
        return v;
    }

    struct Raw
    {
        int32_t uid;
        uint8_t type;
        float x, y, z;
    };

    struct Scan
    {
        Raw pin[wpsh::kSlots];
        int n;
        int extra;
        int zeros;
        uint8_t live[wpsh::kSlots];
    };

    int scan_seh(uint64_t m, Scan* o)
    {
        o->n = o->extra = o->zeros = 0;
        std::memset(o->live, 0, sizeof o->live);
        __try
        {
            int32_t cnt = *reinterpret_cast<int32_t*>(m + 0x188);
            uint64_t arr = *reinterpret_cast<uint64_t*>(m + 0x180);
            if (cnt < 0 || cnt > 100000) return -1;
            if (cnt == 0) return 0;
            if (!arr) return -1;
            for (int32_t i = 0; i < cnt; ++i)
            {
                uint64_t rec = *reinterpret_cast<uint64_t*>(arr + static_cast<uint64_t>(i) * 0x40 + 8);
                if (!rec) continue;
                int32_t uid = *reinterpret_cast<int32_t*>(rec + 0x38);
                int slot = wpsh::slot_of(uid);
                if (slot >= 0) { o->live[slot] = 1; continue; }
                if (pcomp::synthetic(uid)) continue;
                uint8_t type = *reinterpret_cast<uint8_t*>(rec + 0x81);
                if (!wpsh::player_type(type)) continue;
                float x = *reinterpret_cast<float*>(rec + 0x20);
                float y = *reinterpret_cast<float*>(rec + 0x24);
                float z = *reinterpret_cast<float*>(rec + 0x28);
                if (x == 0.f && y == 0.f) { ++o->zeros; continue; }
                if (o->n < wpsh::kSlots) o->pin[o->n++] = {uid, type, x, y, z};
                else ++o->extra;
            }
            return 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    }

    bool add_seh(uint64_t m, int32_t uid, uint32_t type)
    {
        __try
        {
            uint32_t name = 0;
            reinterpret_cast<AddFn>(exe() + kMarkAdd)(m, uid, type, &name);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    bool del_seh(uint64_t m, int32_t uid)
    {
        __try { reinterpret_cast<DelFn>(exe() + kMarkDel)(m, static_cast<uint32_t>(uid)); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    uint64_t find_seh(uint64_t m, int32_t uid, bool& bad)
    {
        bad = false;
        __try
        {
            int32_t cnt = *reinterpret_cast<int32_t*>(m + 0x188);
            uint64_t arr = *reinterpret_cast<uint64_t*>(m + 0x180);
            if (cnt <= 0 || cnt > 100000 || !arr) return 0;
            for (int32_t i = 0; i < cnt; ++i)
            {
                uint64_t rec = *reinterpret_cast<uint64_t*>(arr + static_cast<uint64_t>(i) * 0x40 + 8);
                if (rec && *reinterpret_cast<int32_t*>(rec + 0x38) == uid) return rec;
            }
            return 0;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { bad = true; return 0; }
    }

    bool state_seh(uint64_t rec, int& st0, int& st1)
    {
        st0 = st1 = -1;
        __try
        {
            uint8_t* p = reinterpret_cast<uint8_t*>(rec);
            st0 = p[0x80];
            p[0x80] = wpsh::visible_state(p[0x80]);
            st1 = p[0x80];
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    bool place_seh(uint64_t rec, const double* pos)
    {
        __try
        {
            uint32_t have = *reinterpret_cast<uint32_t*>(rec + 0x2c);
            if (!pcomp::cell_valid(have))
            {
                reinterpret_cast<BucketFn>(exe() + kMarkBucket)(rec + 0x10, pos);
                return true;
            }
            float f[3] = {static_cast<float>(pos[0]), static_cast<float>(pos[1]), static_cast<float>(pos[2])};
            reinterpret_cast<MoveFn>(exe() + kMarkMove)(rec + 0x10, f);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    int list_ours(uint64_t m, int32_t* uids, int cap)
    {
        int n = 0;
        __try
        {
            int32_t cnt = *reinterpret_cast<int32_t*>(m + 0x188);
            uint64_t arr = *reinterpret_cast<uint64_t*>(m + 0x180);
            if (cnt <= 0 || cnt > 100000 || !arr) return 0;
            for (int32_t i = 0; i < cnt && n < cap; ++i)
            {
                uint64_t rec = *reinterpret_cast<uint64_t*>(arr + static_cast<uint64_t>(i) * 0x40 + 8);
                if (!rec) continue;
                int32_t uid = *reinterpret_cast<int32_t*>(rec + 0x38);
                if (wpsh::ours(uid)) uids[n++] = uid;
            }
            return n;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    }

    bool world_ready() { return m01::body_gate() && x0::first_of(L"BP_Stalker2Character_C").valid(); }

    void fail(const char* what, int view, int32_t uid)
    {
        g.failed = true;
        x0::logf("NOLA wpshare: native %s failed (view=%d uid=0x%x): shared map pins off until reload", what, view, static_cast<uint32_t>(uid));
    }

    void remember(const wpsh::Op& op)
    {
        wpsh::Slot& s = g.slots[op.slot];
        s.used = true;
        s.view = op.view;
        s.remote = op.remote;
        s.type = op.type;
        s.x = op.x;
        s.y = op.y;
        s.z = op.z;
    }

    bool apply_add(uint64_t m, const wpsh::Op& op)
    {
        int32_t uid = wpsh::uid_for(op.slot);
        if (!add_seh(m, uid, op.type)) { fail("add", op.view, uid); return false; }
        bool bad = false;
        uint64_t rec = find_seh(m, uid, bad);
        if (bad || !rec) { fail("add (record missing)", op.view, uid); return false; }
        int st0 = -1, st1 = -1;
        if (!state_seh(rec, st0, st1)) { fail("state", op.view, uid); return false; }
        double pos[3] = {op.x, op.y, op.z};
        if (!place_seh(rec, pos)) { fail("pos", op.view, uid); return false; }
        remember(op);
        if (g.addLog < 20)
        {
            ++g.addLog;
            x0::logf("NOLA wpshare: pin on the map view=%d local=0x%x remote=0x%x type=%u pos=%.0f %.0f %.0f state=%d->%d",
                op.view, static_cast<uint32_t>(uid), static_cast<uint32_t>(op.remote), op.type, op.x, op.y, op.z, st0, st1);
        }
        return true;
    }

    void apply(uint64_t m, const std::vector<wpsh::Op>& ops)
    {
        for (const wpsh::Op& op : ops)
        {
            int32_t uid = wpsh::uid_for(op.slot);
            if (op.act == wpsh::Act::Del)
            {
                if (op.have && !del_seh(m, uid)) return fail("del", op.view, uid);
                g.slots[op.slot] = {};
                if (op.have && g.delLog < 20)
                {
                    ++g.delLog;
                    x0::logf("NOLA wpshare: pin removed view=%d local=0x%x remote=0x%x", op.view, static_cast<uint32_t>(uid), static_cast<uint32_t>(op.remote));
                }
                continue;
            }
            if (op.act == wpsh::Act::Move)
            {
                bool bad = false;
                uint64_t rec = find_seh(m, uid, bad);
                if (bad) return fail("read", op.view, uid);
                double pos[3] = {op.x, op.y, op.z};
                if (!rec) { if (!apply_add(m, op)) return; continue; }
                if (!place_seh(rec, pos)) return fail("pos", op.view, uid);
                remember(op);
                if (g.moveLog < 10)
                {
                    ++g.moveLog;
                    x0::logf("NOLA wpshare: pin moved view=%d remote=0x%x pos=%.0f %.0f %.0f", op.view, static_cast<uint32_t>(op.remote), op.x, op.y, op.z);
                }
                continue;
            }
            if (!apply_add(m, op)) return;
        }
    }

    std::string out()
    {
        if (!F_wpshare.on()) return {};
        std::lock_guard<std::mutex> lk(g.mu);
        return g.published.empty() ? std::string("0") : g.published;
    }

    void on_snap(const x0::Snap& s, int view)
    {
        if (view < 0 || view >= wpsh::kViews) return;
        int pid = x0::view_pid(view);
        if (pid >= 0 && pid == x0::my_pid()) return;
        std::string pay;
        bool has = wpsh::tag_pay(s.x1, pay);
        std::vector<wpsh::Pin> pins;
        if (has && !wpsh::decode(pay, pins))
        {
            if (!g.badLog)
            {
                g.badLog = true;
                x0::logf("NOLA wpshare: bad #WP payload from view=%d, previous pins kept", view);
            }
            return;
        }
        std::lock_guard<std::mutex> lk(g.mu);
        g.remote[view] = has ? std::move(pins) : std::vector<wpsh::Pin>{};
    }

    void tick()
    {
        if (g.failed || !world_ready()) return;
        uint64_t m = mgr();
        if (!m) return;
        Scan sc;
        int rd = scan_seh(m, &sc);
        if (rd < 0) return fail("read", -1, 0);
        if (sc.zeros && !sc.n && !g.zeroLog)
        {
            g.zeroLog = true;
            x0::logf("NOLA wpshare: %d player marker(s) have no world position, nothing sent", sc.zeros);
        }
        if (sc.extra && !g.extraLog)
        {
            g.extraLog = true;
            x0::logf("NOLA wpshare: more than %d local pins, the rest are not sent", wpsh::kSlots);
        }
        std::vector<wpsh::Pin> local;
        local.reserve(static_cast<size_t>(sc.n));
        for (int i = 0; i < sc.n; ++i)
            local.push_back({sc.pin[i].uid, sc.pin[i].type, sc.pin[i].x, sc.pin[i].y, sc.pin[i].z});
        std::string enc = wpsh::encode(local);
        bool on = F_wpshare.on();
        std::vector<wpsh::Pin> remote[wpsh::kViews];
        int sendN = -1;
        {
            std::lock_guard<std::mutex> lk(g.mu);
            int n = enc == "0" ? 0 : 1;
            for (char c : enc) if (c == ';') ++n;
            bool had = !g.lastSent.empty() && g.lastSent != "0";
            if (on && enc != g.lastSent && g.sendLog < 20 && (n > 0 || had))
            {
                ++g.sendLog;
                sendN = n;
            }
            if (on)
            {
                g.lastSent = enc;
                g.published = enc;
            }
            for (int v = 0; v < wpsh::kViews; ++v) remote[v] = g.remote[v];
        }
        if (sendN >= 0) x0::logf("NOLA wpshare: sending %d map pin(s)", sendN);
        if (x0::now() < g.holdUntil) return;
        std::vector<wpsh::Want> want;
        if (on)
            for (int v = 0; v < wpsh::kViews; ++v)
            {
                int pid = x0::view_pid(v);
                if (!m01::view_live(v) || (pid >= 0 && pid == x0::my_pid())) continue;
                for (const wpsh::Pin& p : remote[v]) want.push_back({v, p});
            }
        std::array<bool, wpsh::kSlots> live{};
        for (int i = 0; i < wpsh::kSlots; ++i) live[i] = sc.live[i] != 0;
        int dropped = 0;
        std::vector<wpsh::Op> ops = wpsh::plan(g.slots, live, want, &dropped);
        if (dropped && !g.dropLog)
        {
            g.dropLog = true;
            x0::logf("NOLA wpshare: pin list full (%d), extra pins dropped", wpsh::kSlots);
        }
        apply(m, ops);
    }

    void init()
    {
        x0::own_tag(x0::Mod::bodies, "WP", [] { return out(); });
        x0::on_snap_view(x0::Mod::bodies, [](const x0::Snap& s, int view) { on_snap(s, view); });
        x0::every(x0::Mod::bodies, "wpshare", x0::Rate::t100, [] { tick(); });
    }
    ::x0::ModReg g_reg(::x0::Mod::bodies, "wpshare", &init);
}

extern "C" void s2m_wpshare_before_save()
{
    g.holdUntil = x0::now() + kSaveHold;
    if (g.failed) return;
    uint64_t m = mgr();
    if (!m) return;
    int32_t uids[wpsh::kSlots];
    int n = list_ours(m, uids, wpsh::kSlots);
    if (n <= 0) return;
    int gone = 0;
    for (int i = 0; i < n; ++i)
        if (del_seh(m, uids[i])) ++gone;
    if (gone && g.saves++ < 10)
        x0::logf("NOLA wpshare: %d shared pin(s) removed before save (back in %.1f s)", gone, kSaveHold);
}
