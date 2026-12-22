#define NOMINMAX
#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <initializer_list>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "../../src/s2n_mc.h"
#include "../../src/s2n_mab.h"
#include "../../src/s2m_cgcmc_logic.h"

namespace ag
{
#include "../../src/s2n_ag.inc"
}

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace legacy
{
    struct VRow { double x, y, z; const char* kind; const char* sid; };
    struct VPos { uintptr_t o; double x, y; };
    int vend_pick(const VRow* kVend, size_t n, double natvendr, const std::vector<VPos>& live, double cx, double cy, double R, std::unordered_set<uintptr_t>& out)
    {
        out.clear();
        int rows = 0;
        const double vr2 = natvendr * natvendr, R2 = (R + natvendr) * (R + natvendr);
        for (size_t i = 0; i < n; ++i)
        {
            const VRow& v = kVend[i];
            if ((v.x - cx) * (v.x - cx) + (v.y - cy) * (v.y - cy) > R2) continue;
            ++rows;
            uintptr_t best = 0;
            double bd = vr2;
            for (const VPos& p : live)
            {
                double d = (p.x - v.x) * (p.x - v.x) + (p.y - v.y) * (p.y - v.y);
                if (d < bd) { bd = d; best = p.o; }
            }
            if (best) out.insert(best);
        }
        return rows;
    }

    std::vector<uintptr_t> select(double rx, double ry, const std::vector<s2nmc::Item>& items, double R, double hys, int max, const std::unordered_set<uintptr_t>& sel,
                                  const std::unordered_set<uintptr_t>& dropped)
    {
        struct Cand { uintptr_t o; double d2; bool alive; double rk; int ci; };
        std::vector<Cand> cs;
        const double R2 = R * R;
        const double hy = std::max(1.0, hys), Rh = R * hy, Rh2 = Rh * Rh;
        for (const auto& it : items)
        {
            double d2 = (it.x - rx) * (it.x - rx) + (it.y - ry) * (it.y - ry);
            if (d2 <= (sel.count(it.key) ? Rh2 : R2)) cs.push_back({it.key, d2, true, sel.count(it.key) ? d2 / (hy * hy) : d2, 0});
        }
        std::sort(cs.begin(), cs.end(), [](const Cand& a, const Cand& b) { return a.rk < b.rk; });
        std::vector<uintptr_t> ord;
        for (const auto& c : cs)
        {
            if ((int)ord.size() >= max) break;
            if (dropped.count(c.o)) continue;
            ord.push_back(c.o);
        }
        return ord;
    }

    struct Sel { std::string rec, mm, bb, look; bool ok = true, fixed = false; int uid = 0; int lookSent = 0; };
    struct St { double lookRR = 0; size_t rr = 0; int looks = 0, sent = 0; size_t mBytes = 0; };
    std::string snapshot(std::vector<Sel>& order, St& H, double now, int natlookn, int natlookmax, double natlookp, const std::string& t, const std::string& nu, const std::string& nd)
    {
        std::string nn, nl, mm, bb;
        int n = 0;
        for (Sel& s : order)
        {
            if (!s.ok) continue;
            if (!s.mm.empty()) { if (!mm.empty()) mm += ";"; mm += s.mm; }
            if (!s.bb.empty()) { if (!bb.empty()) bb += ";"; bb += s.bb; }
            if (!nn.empty()) nn += ";";
            nn += s.rec;
            ++n;
            if (!s.fixed && s.lookSent < natlookn && !s.look.empty() && (nl.empty() || (int)(nl.size() + s.look.size()) < natlookmax))
            {
                if (!nl.empty()) nl += ";";
                nl += std::to_string(s.uid) + "=" + s.look;
                ++s.lookSent; ++H.looks;
            }
        }
        if (!order.empty() && now - H.lookRR >= natlookp)
        {
            H.lookRR = now;
            H.rr = (H.rr + 1) % order.size();
            Sel& it = order[H.rr];
            if (!it.fixed && !it.look.empty() && it.lookSent >= natlookn && (nl.empty() || (int)(nl.size() + it.look.size()) < natlookmax))
            {
                if (!nl.empty()) nl += ";";
                nl += std::to_string(it.uid) + "=" + it.look;
                ++H.looks;
            }
        }
        H.sent += n;
        if (n == 0) return nu.empty() ? nd : "#NN:t" + t + ";" + nu + nd;
        if (!nu.empty()) nn += ";" + nu;
        if (!mm.empty()) { nn += ";" + mm; H.mBytes += mm.size(); }
        if (!bb.empty()) nn += ";" + bb;
        std::string out = "#NN:t" + t + ";" + nn;
        if (!nl.empty()) out += "#NL:" + nl;
        out += nd;
        return out;
    }

    struct AgOld { volatile uint32_t tid; volatile uint8_t on; uint8_t pad[3]; volatile LONG hits; };
    ag::AgStubs emit(uint8_t* st, uint8_t* base, AgOld* d)
    {
        uint8_t* Pid = base + 0x9eec140;
        uint8_t* tid = reinterpret_cast<uint8_t*>(const_cast<uint32_t*>(&d->tid));
        uint8_t* on = reinterpret_cast<uint8_t*>(const_cast<uint8_t*>(&d->on));
        uint8_t* hits = reinterpret_cast<uint8_t*>(const_cast<LONG*>(&d->hits));
        ag::AgEmit e{st};
        ag::AgStubs s{};
        s.a = e.p;
        e.b({0x3B, 0x05}); e.rel(Pid);
        e.b({0x0F, 0x84}); e.rel(base + 0xb852e8);
        e.b({0x80, 0x3D}); e.rel(on, 1); e.b({0x00});
        e.b({0x74}); uint8_t* aNo = e.j8();
        e.b({0x3B, 0x05}); e.rel(tid);
        e.b({0x0F, 0x84}); e.rel(base + 0xb852e8);
        e.at(aNo);
        e.b({0xE9}); e.rel(base + 0xb84f05);
        s.b = e.p;
        e.b({0x8B, 0x2D}); e.rel(Pid);
        e.b({0x66, 0x45, 0x0F, 0x57, 0xFF});
        e.b({0x39, 0xEF});
        e.b({0x0F, 0x84}); e.rel(base + 0xb850e0);
        e.b({0x80, 0x3D}); e.rel(on, 1); e.b({0x00});
        e.b({0x74}); uint8_t* bNp = e.j8();
        e.b({0x3B, 0x3D}); e.rel(tid);
        e.b({0x75}); uint8_t* bNp2 = e.j8();
        e.b({0xF0, 0xFF, 0x05}); e.rel(hits);
        e.b({0xE9}); e.rel(base + 0xb850e0);
        e.at(bNp); e.at(bNp2);
        e.b({0x66, 0x45, 0x0F, 0x28, 0xF8});
        e.b({0xE9}); e.rel(base + 0xb850e0);
        s.c = e.p;
        e.b({0x31, 0xC0, 0x39, 0xEF});
        e.b({0x74}); uint8_t* c1 = e.j8();
        e.b({0x80, 0x3D}); e.rel(on, 1); e.b({0x00});
        e.b({0x74}); uint8_t* c0a = e.j8();
        e.b({0x3B, 0x3D}); e.rel(tid);
        e.b({0x75}); uint8_t* c0b = e.j8();
        e.at(c1); e.b({0xB0, 0x01});
        e.at(c0a); e.at(c0b);
        e.b({0x31, 0xD2, 0x3B, 0x0D}); e.rel(Pid);
        e.b({0x74}); uint8_t* d1 = e.j8();
        e.b({0x80, 0x3D}); e.rel(on, 1); e.b({0x00});
        e.b({0x74}); uint8_t* d0a = e.j8();
        e.b({0x3B, 0x0D}); e.rel(tid);
        e.b({0x75}); uint8_t* d0b = e.j8();
        e.at(d1); e.b({0xB2, 0x01});
        e.at(d0a); e.at(d0b);
        e.b({0xE9}); e.rel(base + 0xb851c9);
        return s;
    }
}

static void t_pick()
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> U(-20000, 20000);
    int same = 0;
    for (int it = 0; it < 2000; ++it)
    {
        std::vector<s2nmc::Item> items;
        int n = 5 + (int)(rng() % 40);
        for (int i = 0; i < n; ++i) items.push_back({(uintptr_t)(1000 + i), U(rng) * 0.6, U(rng) * 0.6});
        if (it % 3 == 0) for (int i = 0; i < 5; ++i) items.push_back({(uintptr_t)(5000 + i), 100.0 * (i % 2), 0.0});
        std::unordered_set<uintptr_t> sel, dropped;
        for (auto& x : items) { if (rng() % 3 == 0) sel.insert(x.key); if (rng() % 11 == 0) dropped.insert(x.key); }
        double rx = U(rng) * 0.3, ry = U(rng) * 0.3, hys = 1.0 + (rng() % 3) * 0.1;
        auto want = legacy::select(rx, ry, items, 7000, hys, 8, sel, dropped);
        auto got = s2nmc::pick({{rx, ry}}, items, 7000, hys, 8, {sel}, [&](uintptr_t k) { return dropped.count(k) > 0; });
        same += got.per[0] == want && got.all == want;
    }
    CHECK(same == 2000, "one player pick = legacy select: %d/2000", same);

    std::vector<s2nmc::Pt> cs = {{0, 0}, {100000, 0}, {0, 100000}, {100000, 100000}};
    std::vector<s2nmc::Item> items;
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 12; ++i) items.push_back({(uintptr_t)(c * 100 + i + 1), cs[c].x + 300.0 * i, cs[c].y});
    for (size_t np = 1; np <= 4; ++np)
    {
        std::vector<s2nmc::Pt> c2(cs.begin(), cs.begin() + (long)np);
        auto pk = s2nmc::pick(c2, items, 7000, 1.0, 8, {}, nullptr);
        CHECK(pk.all.size() == 8 * np, "%zu spread players: union %zu want %zu", np, pk.all.size(), 8 * np);
        bool okOwn = true;
        for (size_t i = 0; i < pk.all.size(); ++i) okOwn = okOwn && pk.own[i] == (int)((pk.all[i] - 1) / 100);
        CHECK(okOwn, "%zu spread players: owner = nearest player", np);
        for (size_t c = 0; c < np; ++c) CHECK(pk.per[c].size() == 8, "player %zu got %zu", c, pk.per[c].size());
    }
    std::vector<s2nmc::Pt> together = {{0, 0}, {50, 0}, {0, 50}, {-50, 0}};
    auto pk = s2nmc::pick(together, items, 7000, 1.0, 8, {}, nullptr);
    CHECK(pk.all.size() == 8, "4 players together: union %zu want 8 (no duplicates)", pk.all.size());
    std::vector<s2nmc::Pt> pair = {{0, 0}, {3300, 0}};
    pk = s2nmc::pick(pair, items, 7000, 1.0, 8, {}, nullptr);
    CHECK(pk.all.size() == 12, "2 players 33 m apart cover 12 NPCs: %zu", pk.all.size());
    std::vector<s2nmc::Item> edge = {{1, 7500, 0}};
    pk = s2nmc::pick({{0, 0}}, edge, 7000, 1.1, 8, {std::unordered_set<uintptr_t>{1}}, nullptr);
    CHECK(pk.all.size() == 1, "hysteresis keeps a listed NPC at 75 m");
    pk = s2nmc::pick({{0, 0}}, edge, 7000, 1.1, 8, {std::unordered_set<uintptr_t>{}}, nullptr);
    CHECK(pk.all.empty(), "unlisted NPC at 75 m stays out");
    pk = s2nmc::pick({{0, 0}, {7400, 0}}, edge, 7000, 1.0, 8, {}, nullptr);
    CHECK(pk.all.size() == 1 && pk.own[0] == 1, "second player brings the NPC in and owns it");
    std::vector<s2nmc::Item> spread = {{1, 30000, 0}, {2, 9000, 0}, {3, 200000, 0}};
    s2nmc::Pt host{30500, 0};
    pk = s2nmc::pick({{0, 0}}, spread, 10070, 1.0, 1 << 30, {}, nullptr, nullptr, &host);
    CHECK(pk.all.size() == 2 && pk.per[0].size() == 2, "host centre: NPCs near the host and the client both go to the client view (%zu)", pk.all.size());
    pk = s2nmc::pick({{0, 0}}, spread, 10070, 1.0, 1 << 30, {}, nullptr);
    CHECK(pk.all.size() == 1 && pk.all[0] == 2, "no host centre: only the NPC within R of the client (%zu)", pk.all.size());
    pk = s2nmc::pick({{0, 0}}, spread, 7000, 1.0, 1 << 30, {}, nullptr);
    CHECK(pk.all.empty(), "old 70 m radius drops the NPC at 90 m");
}

static void t_hdr()
{
    std::vector<const s2nmc::Chunk*> ord;
    std::vector<int*> lp;
    s2nmc::ViewSt vs{0, 0};
    s2nmc::Out st;
    CHECK(s2nmc::assemble("5", ord, lp, vs, {1, 100, 2.0}, 1, "", "", st).empty(), "empty list without header sends nothing (old)");
    CHECK(s2nmc::assemble("5", ord, lp, vs, {1, 100, 2.0}, 1, "", "", st, "r10070") == "#NN:t5;r10070;", "empty list with header still sends a snapshot");
    s2nmc::Chunk c;
    c.ok = true; c.uid = 7; c.rec = "7,1";
    int ls = 9;
    ord.push_back(&c); lp.push_back(&ls);
    CHECK(s2nmc::assemble("5", ord, lp, vs, {1, 100, 2.0}, 1, "", "", st, "r10070") == "#NN:t5;r10070;7,1", "header sits before the rows");
}

static void t_vend()
{
    std::vector<legacy::VRow> rows = {{0, 0, 0, "v", "a"}, {9000, 0, 0, "v", "b"}, {50000, 0, 0, "v", "c"}, {0, 60000, 0, "v", "d"}};
    struct VPos { uintptr_t o; double x, y; };
    std::vector<VPos> live = {{11, 100, 0}, {12, 9100, 0}, {13, 50200, 0}, {14, 0, 60300}, {15, 40000, 40000}};
    std::vector<legacy::VPos> lv;
    for (auto& p : live) lv.push_back({p.o, p.x, p.y});
    std::mt19937 rng(3);
    int same = 0;
    for (int it = 0; it < 500; ++it)
    {
        double cx = (double)(rng() % 70000) - 5000, cy = (double)(rng() % 70000) - 5000;
        std::unordered_set<uintptr_t> a, b;
        int ra = legacy::vend_pick(rows.data(), rows.size(), 1500, lv, cx, cy, 7000, a);
        int rb = s2nmc::vend_rows(rows.data(), rows.size(), live, {{cx, cy}}, 7000, 1500, b);
        same += ra == rb && a == b;
    }
    CHECK(same == 500, "vend one player = legacy: %d/500", same);
    std::unordered_set<uintptr_t> out;
    int r = s2nmc::vend_rows(rows.data(), rows.size(), live, {{0, 0}, {50000, 0}, {0, 60000}}, 7000, 1500, out);
    CHECK(r == 3 && out.size() == 3 && out.count(11) && !out.count(12) && out.count(13) && out.count(14), "3 players: vendors near each player kept (rows=%d n=%zu)", r, out.size());
}

static void t_assemble()
{
    std::mt19937 rng(11);
    int same = 0, frames = 0;
    for (int run = 0; run < 200; ++run)
    {
        int n = (int)(rng() % 10);
        std::vector<legacy::Sel> old(n);
        std::vector<s2nmc::Chunk> ch(n);
        std::vector<int> ls(n, 0);
        legacy::St H;
        H.lookRR = 0;
        s2nmc::ViewSt vs{0, 0};
        double now = 100;
        int lookn = 1 + (int)(rng() % 4), lookmax = 200 + (int)(rng() % 1400);
        for (int f = 0; f < 60; ++f)
        {
            for (int i = 0; i < n; ++i)
            {
                auto& o = old[(size_t)i];
                if (f == 0 || rng() % 10 == 0)
                {
                    o.uid = 100 + i;
                    o.look = rng() % 5 ? std::string(30 + rng() % 400, (char)('a' + i)) : std::string();
                    o.lookSent = 0;
                    ls[(size_t)i] = 0;
                }
                o.ok = rng() % 7 != 0;
                o.fixed = rng() % 6 == 0;
                o.rec = o.ok ? std::to_string(o.uid) + ",1,2,3," + std::to_string(rng() % 1000) : std::string();
                o.mm = o.ok && rng() % 3 == 0 ? "m" + std::to_string(o.uid) + ",b,1,2,/x" : std::string();
                o.bb = o.ok && rng() % 4 == 0 ? "b" + std::to_string(o.uid) + ",1,2" : std::string();
                auto& c = ch[(size_t)i];
                c.ok = o.ok; c.uid = o.uid; c.fixed = o.fixed; c.look = &o.look; c.rec = o.rec; c.mm = o.mm; c.bb = o.bb;
                if (o.lookSent != ls[(size_t)i]) ls[(size_t)i] = o.lookSent;
            }
            std::vector<const s2nmc::Chunk*> ord;
            std::vector<int*> lp;
            std::vector<int> mine = ls;
            for (int i = 0; i < n; ++i) { ord.push_back(&ch[(size_t)i]); lp.push_back(&mine[(size_t)i]); }
            std::string nu = rng() % 5 == 0 ? "u1,2,3" : std::string();
            std::string nd = rng() % 6 == 0 ? "#ND:x" : std::string();
            std::string t = std::to_string(1000 + f);
            s2nmc::Out st;
            std::string b = s2nmc::assemble(t, ord, lp, vs, {lookn, lookmax, 2.0}, now, nu, nd, st);
            std::string a = legacy::snapshot(old, H, now, lookn, lookmax, 2.0, t, nu, nd);
            for (int i = 0; i < n; ++i) ls[(size_t)i] = mine[(size_t)i];
            bool eq = a == b && vs.rr == H.rr && vs.lookRR == H.lookRR;
            for (int i = 0; i < n; ++i) eq = eq && old[(size_t)i].lookSent == ls[(size_t)i];
            same += eq;
            ++frames;
            now += 0.1 * (1 + rng() % 30);
        }
    }
    CHECK(same == frames, "assemble one view = old host_snapshot bytes: %d/%d frames", same, frames);
}

struct Io { uint32_t eax, ecx, edi, edx, ebp, oeax, oedx, pad; uint64_t x8, x15, ox15; };

static uint8_t* g_base = nullptr;
static void commit(uint8_t* p, size_t n) { VirtualAlloc(p, n, MEM_COMMIT, PAGE_EXECUTE_READWRITE); }

static uint8_t* thunk(uint8_t* at, uint8_t* stub)
{
    uint8_t* p = at;
    auto b = [&](std::initializer_list<uint8_t> v) { for (uint8_t x : v) *p++ = x; };
    b({0x53, 0x55, 0x57, 0x56, 0x41, 0x54, 0x48, 0x83, 0xEC, 0x20});
    b({0xF3, 0x44, 0x0F, 0x7F, 0x3C, 0x24, 0xF3, 0x44, 0x0F, 0x7F, 0x44, 0x24, 0x10});
    b({0x48, 0x89, 0xCB, 0x8B, 0x03, 0x8B, 0x4B, 0x04, 0x8B, 0x7B, 0x08, 0x8B, 0x53, 0x0C, 0x8B, 0x6B, 0x10, 0x44, 0x8B, 0x63, 0x10});
    b({0xF3, 0x44, 0x0F, 0x7E, 0x43, 0x20, 0xF3, 0x44, 0x0F, 0x7E, 0x7B, 0x28});
    b({0xE8});
    int32_t r = (int32_t)(stub - (p + 4));
    std::memcpy(p, &r, 4);
    p += 4;
    b({0x89, 0x43, 0x14, 0x89, 0x53, 0x18, 0x66, 0x44, 0x0F, 0xD6, 0x7B, 0x30});
    b({0xF3, 0x44, 0x0F, 0x6F, 0x3C, 0x24, 0xF3, 0x44, 0x0F, 0x6F, 0x44, 0x24, 0x10});
    b({0x48, 0x83, 0xC4, 0x20, 0x41, 0x5C, 0x5E, 0x5F, 0x5D, 0x5B, 0xC3});
    return p;
}

static void pad(uint32_t off, uint32_t id)
{
    uint8_t* p = g_base + off;
    p[0] = 0xC7; p[1] = 0x43; p[2] = 0x1C;
    std::memcpy(p + 3, &id, 4);
    p[7] = 0xC3;
}

struct Res { uint32_t padA, padB, padC; uint32_t oeax, oedx; uint64_t x15; LONG hits; };

static void t_aggro()
{
    const size_t span = 0xA000000;
    g_base = static_cast<uint8_t*>(VirtualAlloc(nullptr, span, MEM_RESERVE, PAGE_NOACCESS));
    CHECK(g_base != nullptr, "reserve fake exe region");
    if (!g_base) return;
    commit(g_base + 0x9eec000, 0x1000);
    commit(g_base + 0xb84000, 0x2000);
    commit(g_base + 0x9ec7000, 0x1000);
    commit(g_base + 0xadd000, 0x2000);
    commit(g_base + 0x1000000, 0x4000);
    pad(0xb852e8, 1); pad(0xb84f05, 2); pad(0xb850e0, 3); pad(0xb851c9, 4);
    pad(0xade0b9, 1); pad(0xadd917, 2); pad(0xaddae6, 3); pad(0xaddbd8, 4);
    const uint32_t PL = 0x1111;
    *reinterpret_cast<uint32_t*>(g_base + 0x9eec140) = PL;
    *reinterpret_cast<uint32_t*>(g_base + 0x9ec7140) = PL;
    uint8_t* stN = g_base + 0x1000000;
    uint8_t* stO = g_base + 0x1001000;
    auto* dN = reinterpret_cast<ag::AgData*>(stN + 0x800);
    auto* dO = reinterpret_cast<legacy::AgOld*>(stO + 0x800);
    dN->hits = 0; ag::ag_set(dN, nullptr, 0);
    dO->tid = 0xFFFFFFFFu; dO->on = 0; dO->hits = 0;
    ag::AgStubs sn = ag::ag_emit(stN, g_base, dN);
    ag::AgStubs so = legacy::emit(stO, g_base, dO);
    CHECK(sn.c + 0x100 < stN + 0x800 && so.c + 0x100 < stO + 0x800, "stubs fit below their data");
    uint8_t* th = g_base + 0x1002000;
    using Fn = void (*)(Io*);
    uint8_t* q = th;
    Fn nA = (Fn)q; q = thunk(q, sn.a); Fn nB = (Fn)q; q = thunk(q, sn.b); Fn nC = (Fn)q; q = thunk(q, sn.c);
    Fn oA = (Fn)q; q = thunk(q, so.a); Fn oB = (Fn)q; q = thunk(q, so.b); Fn oC = (Fn)q; q = thunk(q, so.c);
    FlushInstructionCache(GetCurrentProcess(), g_base + 0x1000000, 0x4000);
    auto run = [&](Fn A, Fn B, Fn Cc, volatile LONG* hits, uint32_t x, uint32_t y) {
        Res r{};
        Io io{};
        io.eax = x; A(&io); r.padA = io.pad;
        LONG h0 = *hits;
        io = Io{}; io.edi = x; io.x8 = 0x4142434445464748ull; io.x15 = 0x9999; B(&io); r.padB = io.pad; r.x15 = io.ox15;
        r.hits = *hits - h0;
        io = Io{}; io.edi = x; io.ecx = y; io.ebp = PL; io.eax = 0xDEAD; io.edx = 0xBEEF; Cc(&io); r.padC = io.pad; r.oeax = io.oeax & 0xFF; r.oedx = io.oedx & 0xFF;
        return r;
    };
    uint32_t vals[] = {PL, 0x2001, 0x2002, 0x2003, 0x2004, 0x3333, 0xFFFFFFFFu};
    int cmpOld = 0, cmpN = 0, cmpModel = 0, nModel = 0;
    for (int n = 0; n <= 4; ++n)
    {
        uint32_t ids[4] = {0x2001, 0x2002, 0x2003, 0x2004};
        ag::ag_set(dN, ids, n);
        dO->on = 0; dO->tid = n ? ids[0] : 0xFFFFFFFFu; dO->on = n ? 1 : 0;
        for (uint32_t x : vals)
            for (uint32_t y : vals)
            {
                Res a = run(nA, nB, nC, &dN->hits, x, y);
                auto tgt = [&](uint32_t v) { for (int i = 0; i < n; ++i) if (ids[i] == v) return true; return false; };
                bool hx = x == PL || tgt(x), hy = y == PL || tgt(y);
                bool m = a.padA == (hx ? 1u : 2u) && a.padB == 3 && a.padC == 4 && a.oeax == (hx ? 1u : 0u) && a.oedx == (hy ? 1u : 0u) &&
                         a.x15 == (hx ? 0ull : 0x4142434445464748ull) && a.hits == ((x != PL && tgt(x)) ? 1 : 0);
                cmpModel += m; ++nModel;
                if (!m) std::printf("  model miss n=%d x=%x y=%x: A=%u B=%u C=%u eax=%u edx=%u x15=%llx hits=%ld\n", n, x, y, a.padA, a.padB, a.padC, a.oeax, a.oedx, (unsigned long long)a.x15, a.hits);
                if (n <= 1)
                {
                    Res b = run(oA, oB, oC, &dO->hits, x, y);
                    ++cmpN;
                    cmpOld += std::memcmp(&a, &b, sizeof a) == 0;
                }
            }
    }
    CHECK(cmpOld == cmpN, "new stub with 0-1 target = old single-tid stub: %d/%d", cmpOld, cmpN);
    CHECK(cmpModel == nModel, "new stub with 0-4 targets = model: %d/%d", cmpModel, nModel);
    VirtualFree(g_base, 0, MEM_RELEASE);
}

static void t_secat()
{
    const float st[3] = {0.f, 1.f, 3.f};
    int how = 0;
    double r = s2nmc::sec_at(st, 3, 4.0, 1.5, 1.8, {1, 1, -1}, how);
    CHECK(std::fabs(r - 1.8) < 1e-6 && how == 0, "secat: inside the section stays: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 1.5, 3.5, {1, 1, -1}, how);
    CHECK(std::fabs(r - 1.5) < 1e-6 && how == 1, "secat: a self loop wraps inside the section, never into the exit: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 1.5, 7.5, {1, 1, -1}, how);
    CHECK(std::fabs(r - 1.5) < 1e-6 && how == 1, "secat: several loops wrap: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 0.5, 1.5, {1, 1, -1}, how);
    CHECK(std::fabs(r - 1.5) < 1e-6 && how == 0, "secat: chain into the next section: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 0.5, 3.5, {1, 1, -1}, how);
    CHECK(std::fabs(r - 1.5) < 1e-6 && how == 1, "secat: chain then loop: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 1.5, 3.4, {1, 2, -1}, how);
    CHECK(std::fabs(r - 3.4) < 1e-6 && how == 0, "secat: host chain to the exit follows it: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 3.5, 4.5, {1, 2, -1}, how);
    CHECK(r < 4.0 && r >= 3.0 && how == 2, "secat: never past the montage end: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 0.5, 1.2, {-1, 1, -1}, how);
    CHECK(r < 1.0 && how == 2, "secat: a section that ends the montage keeps the copy at its end: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 1.5, 9.0, {}, how);
    CHECK(r < 4.0 && how == 2, "secat: no host chain clamps only to the montage end: %f %d", r, how);
    r = s2nmc::sec_at(st, 3, 4.0, 1.5, 2.5, {}, how);
    CHECK(std::fabs(r - 2.5) < 1e-6 && how == 0, "secat: no host chain inside the montage is unchanged: %f %d", r, how);
    const float us[3] = {3.f, 0.f, 1.f};
    r = s2nmc::sec_at(us, 3, 4.0, 1.5, 3.5, {0, 2, 2}, how);
    CHECK(std::fabs(r - 1.5) < 1e-6 && how == 1, "secat: unsorted sections: %f %d", r, how);
    const float cov[15] = {0.f, 2.33333f, 4.23333f, 5.33333f, 6.33333f, 7.33333f, 8.33333f, 10.0667f, 11.6667f, 12.4667f, 13.5667f, 14.7667f, 15.5667f, 16.5667f, 17.5667f};
    const std::vector<int> hostRight = {4, 5, 4, 5, 9, -1, 7, 9, 14, 14, 14, 14, 14, 14, -1};
    r = s2nmc::sec_at(cov, 15, 17.5667, 7.333, 7.333 + 0.2 * 1.2, hostRight, how, 1e-4);
    CHECK(r > 12.4 && how == 0, "secat: 0.1 ms tolerance puts the ms-rounded IdleRight start into IdleLeft and follows the stand-up link: %f %d", r, how);
    r = s2nmc::sec_at(cov, 15, 17.5667, 7.333, 7.333 + 0.2 * 1.2, hostRight, how, 1e-3);
    CHECK(std::fabs(r - 7.573) < 1e-6 && how == 0, "secat: 1 ms tolerance keeps the ms-rounded IdleRight start in IdleRight: %f %d", r, how);
    const std::vector<int> hostLeft = {4, 5, 4, 5, -1, 12, 7, 9, 14, 14, 14, 14, 14, 14, -1};
    r = s2nmc::sec_at(cov, 15, 17.5667, 6.333, 6.333 + 0.2 * 1.2, hostLeft, how, 1e-3);
    CHECK(std::fabs(r - 6.573) < 1e-6 && how == 0, "secat: IdleLeft start stays in IdleLeft, not one section ahead: %f %d", r, how);
    r = s2nmc::sec_at(cov, 15, 17.5667, 6.333, 6.333 + 1.5 * 1.2, hostLeft, how, 1e-3);
    CHECK(r < 7.34 && r >= 6.33 && how == 2, "secat: a late copy of a host section that ends stays inside it: %f %d", r, how);
}

static void t_bandwidth()
{
    const int perNpc[] = {109, 360, 520};
    const char* lbl[] = {"109 B/NPC (idle, log)", "360 B/NPC (mid, log)", "520 B/NPC (combat, log)"};
    std::printf("BANDWIDTH model: per-view NN bytes = sum of chunk bytes of that view's list (natmax=8 per player)\n");
    for (int k = 0; k < 3; ++k)
        for (int np = 1; np <= 4; ++np)
        {
            std::vector<s2nmc::Chunk> ch(8 * (size_t)np);
            for (size_t i = 0; i < ch.size(); ++i) { ch[i].ok = true; ch[i].uid = (int)i + 1; ch[i].fixed = true; ch[i].rec = std::string((size_t)perNpc[k], 'x'); }
            auto size_for = [&](size_t first, size_t cnt) {
                std::vector<const s2nmc::Chunk*> ord;
                std::vector<int> l(cnt, 9);
                std::vector<int*> lp;
                for (size_t i = 0; i < cnt; ++i) { ord.push_back(&ch[first + i]); lp.push_back(&l[i]); }
                s2nmc::ViewSt vs;
                s2nmc::Out st;
                return s2nmc::assemble("1760000000000", ord, lp, vs, {4, 1400, 2.0}, 0, "", "", st).size();
            };
            size_t personal = 0, together = 0;
            for (int v = 0; v < np; ++v) { personal += size_for((size_t)v * 8, 8); together += size_for(0, 8); }
            size_t unionCommon = size_for(0, 8 * (size_t)np) * (size_t)np;
            std::printf("  %-26s players=%d spread: host_up=%6zu B/snap (personal) vs %6zu (one shared union NN) | together: %6zu B/snap, per view %zu B\n", lbl[k], np, personal,
                        unionCommon, together, together / (size_t)np);
        }
}

static void t_qg()
{
    const std::string Z = "BE942D4E0123456789ABCDEF00000001";
    CHECK(s2nmc::qg_ok(Z), "qg_ok valid");
    CHECK(!s2nmc::qg_ok("00000000000000000000000000000000"), "qg_ok zero guid");
    CHECK(!s2nmc::qg_ok("BE942D4E"), "qg_ok short");
    CHECK(!s2nmc::qg_ok("BE942D4E0123456789ABCDEF0000000G"), "qg_ok non hex");
    int32_t g[4] = {0, 0, 0, 0};
    CHECK(s2nmc::qg_hex(g).empty(), "qg_hex zero is empty");
    CHECK(s2nmc::qg_parse(Z, g), "qg_parse ok");
    CHECK((uint32_t)g[0] == 0xBE942D4Eu && g[3] == 1, "qg_parse words %08X %08X", (uint32_t)g[0], (uint32_t)g[3]);
    CHECK(s2nmc::qg_hex(g) == Z, "qg_hex round trip %s", s2nmc::qg_hex(g).c_str());
    CHECK(s2nmc::qg_up("be942d4e0123456789abcdef00000001") == Z, "qg_up");

    std::string rec = "1488";
    for (int i = 1; i < 21; ++i) rec += "," + std::to_string(i);
    CHECK(s2nmc::qg_field(rec).empty(), "21-field row has no guid");
    std::string r22 = s2nmc::with_qg(rec, Z);
    CHECK(r22 == rec + "," + Z, "with_qg appends field 22");
    CHECK(s2nmc::qg_field(r22) == Z, "qg_field reads field 22");
    CHECK(s2nmc::with_qg(rec, "") == rec, "with_qg empty keeps row");
    CHECK(s2nmc::with_qg(rec, "00000000000000000000000000000000") == rec, "with_qg zero keeps row");
    CHECK(s2nmc::qg_field(rec + ",be942d4e0123456789abcdef00000001") == Z, "qg_field uppercases");
    CHECK(s2nmc::qg_field(rec + ",junk").empty(), "qg_field rejects junk");

    std::string nu;
    s2nmc::nu_add(nu, 1488, Z);
    s2nmc::nu_add(nu, 1681, "");
    s2nmc::nu_add(nu, 1426, "be942d4e0123456789abcdef00000002");
    CHECK(nu == "1488/" + Z + ",1681,1426/be942d4e0123456789abcdef00000002", "nu_add format: %s", nu.c_str());
    std::string nu2;
    s2nmc::nu_add(nu2, 7, "BE942D4E0123456789ABCDEF00000002");
    std::vector<std::pair<int32_t, std::string>> got;
    s2nmc::nu_each("u" + nu + "," + nu2, 1, [&](int32_t u, const std::string& q) { got.emplace_back(u, q); });
    CHECK(got.size() == 4, "nu_each count %zu", got.size());
    CHECK(got.size() == 4 && got[0].first == 1488 && got[0].second == Z && got[1].first == 1681 && got[1].second.empty() && got[2].second == "BE942D4E0123456789ABCDEF00000002" && got[3].first == 7 && got[3].second == "BE942D4E0123456789ABCDEF00000002", "nu_each values");
    got.clear();
    s2nmc::nu_each("u1488,1681", 1, [&](int32_t u, const std::string& q) { got.emplace_back(u, q); });
    CHECK(got.size() == 2 && got[0].first == 1488 && got[0].second.empty() && got[1].first == 1681, "nu_each old format");

    std::unordered_map<int32_t, int*> byUid;
    std::unordered_map<std::string, int*> byQg;
    int zLocal = 2089, other = 1681, same = 1488;
    std::unordered_map<int*, int32_t> uidOf = {{&zLocal, 2089}, {&other, 1681}, {&same, 1488}};
    std::unordered_set<int32_t> rows = {1488, 1681};
    auto uo = [&](int* p) { auto it = uidOf.find(p); return it == uidOf.end() ? 0 : it->second; };
    auto orow = [&](int32_t u) { return rows.count(u) > 0; };
    bool vq = true;
    byQg[Z] = &zLocal;
    CHECK(s2nmc::local_pick(1488, Z, true, byUid, byQg, uo, orow, vq) == &zLocal && vq, "local_pick: other uid, same quest guid adopts the local quest actor");
    CHECK(s2nmc::local_pick(1488, Z, false, byUid, byQg, uo, orow, vq) == nullptr && !vq, "local_pick: natqg=0 old behaviour");
    CHECK(s2nmc::local_pick(1488, "", true, byUid, byQg, uo, orow, vq) == nullptr && !vq, "local_pick: no guid, no match");
    byUid[1488] = &same;
    CHECK(s2nmc::local_pick(1488, Z, true, byUid, byQg, uo, orow, vq) == &same && !vq, "local_pick: same uid wins");
    byUid.clear();
    byQg[Z] = &other;
    CHECK(s2nmc::local_pick(1488, Z, true, byUid, byQg, uo, orow, vq) == nullptr && !vq, "local_pick: guid actor holds the uid of another host row");
    rows.erase(1681);
    CHECK(s2nmc::local_pick(1488, Z, true, byUid, byQg, uo, orow, vq) == &other && vq, "local_pick: guid actor uid not a host row");
    CHECK(s2nmc::local_pick(0, Z, true, byUid, byQg, uo, orow, vq) == &other && vq, "local_pick: uid 0 row with guid");
}

struct FdPawn { uintptr_t k; double born, died, x, y; bool quest; };

static bool fd_listed(bool on, const std::vector<FdPawn>& ps, uintptr_t want, double tEnd, std::vector<std::pair<double, double>> host = {}, bool all = false, bool questOk = false)
{
    s2nmc::FreshDead fd;
    fd.all = all;
    fd.questOk = questOk;
    std::unordered_set<uintptr_t> sel;
    const double R2 = 7000.0 * 7000.0;
    double hx = 0, px = 0;
    bool listed = false;
    size_t hi = 0;
    for (double t = 0; t <= tEnd + 1e-9; t += 1.0)
    {
        while (hi < host.size() && host[hi].first <= t) { hx = host[hi].second; ++hi; }
        fd.begin(t, (hx - px) * (hx - px));
        px = hx;
        std::vector<std::pair<uintptr_t, bool>> nb;
        for (const auto& p : ps)
        {
            if (t < p.born) continue;
            bool al = t < p.died;
            double d2 = (p.x - hx) * (p.x - hx) + p.y * p.y;
            fd.seen(p.k, al && d2 <= R2, t);
            if (d2 <= R2) nb.push_back({p.k, al});
        }
        for (auto& [k, al] : nb)
        {
            bool quest = false;
            for (const auto& p : ps) if (p.k == k) quest = p.quest;
            if (!al && !sel.count(k) && !(on && fd.dead_ok(k, t, quest))) continue;
            sel.insert(k);
            if (k == want) listed = true;
        }
        fd.end(t);
    }
    return listed;
}

static void t_fd()
{
    std::vector<FdPawn> run3 = {{1754, 0.30, 0.55, 400, 0, false}};
    CHECK(!fd_listed(false, run3, 1754, 5), "fd: run 3 repro, old rule never lists a bandit alive 0.25 s between two rebuilds");
    CHECK(fd_listed(true, run3, 1754, 5), "fd: natfd lists the bandit that died between two rebuilds");
    std::vector<FdPawn> run1 = {{2367, 0.30, 2.10, 400, 0, false}};
    CHECK(fd_listed(false, run1, 2367, 5) && fd_listed(true, run1, 2367, 5), "fd: a bandit alive over a rebuild is listed with both rules");
    std::vector<FdPawn> old = {{9, -100, -50, 400, 0, false}};
    CHECK(!fd_listed(true, old, 9, 5), "fd: a corpse present at the first scan is not listed");
    std::vector<FdPawn> quest = {{11, 0.3, 0.3, 400, 0, true}};
    CHECK(!fd_listed(true, quest, 11, 5), "fd: a body that appears dead with a quest guid is not listed");
    std::vector<FdPawn> walk = {{13, -100, -50, 9000, 0, false}};
    CHECK(!fd_listed(true, walk, 13, 6, {{0, 0}, {2.0, 2500}}), "fd: an old corpse seen far and walked up to is not listed");
    std::vector<FdPawn> tele = {{14, 2.6, -50, 50400, 0, false}};
    CHECK(!fd_listed(true, tele, 14, 6, {{0, 0}, {3.0, 50000}}), "fd: corpses around a teleport target are not listed");
    std::vector<FdPawn> bulk = {{21, 2.4, 2.4, 400, 0, false}, {22, 2.4, 2.4, 410, 0, false}, {23, 2.4, 2.4, 420, 0, false}};
    int n = 0;
    for (uintptr_t k : {21, 22, 23}) n += fd_listed(true, bulk, k, 5);
    CHECK(n == 2, "fd: at most 2 new dead bodies per scan, got %d", n);
    s2nmc::FreshDead fd;
    fd.begin(0, 0); fd.seen(5, true, 0); fd.end(0);
    fd.begin(1, 0); fd.seen(5, false, 1);
    CHECK(fd.dead_ok(5, 1, false), "fd: seen alive near, died off the list (natmax overflow) is listed");
    fd.end(1);
    fd.begin(20, 0); fd.seen(5, false, 20);
    CHECK(!fd.dead_ok(5, 20, false), "fd: seen alive more than 10 s ago is not listed");
    fd.end(20);
    fd.begin(40, 0);
    CHECK(!fd.scanOk, "fd: a scan gap over 2.5 s (load) only seeds");
    CHECK(s2nmc::dead_row_copy(true, false, false), "fd: client copies a row that arrives dead");
    CHECK(!s2nmc::dead_row_copy(true, false, true), "fd: client does not respawn a dead row whose copy it already had");
    CHECK(!s2nmc::dead_row_copy(false, false, false), "fd: natfd=0 old client rule");
    CHECK(s2nmc::dead_row_copy(false, true, true) && s2nmc::dead_row_copy(true, true, false), "fd: live rows unchanged");
}

static void t_fd_review()
{
    {
        const double R = 7000, R2 = R * R;
        std::vector<s2nmc::Pt> cs = {{0, 0}};
        struct P { uintptr_t k; double x; };
        std::vector<P> ps = {{1, 8000}, {2, 8100}, {3, 500}};
        auto run = [&](bool gate, std::unordered_set<uintptr_t>& got, std::unordered_set<uintptr_t>& picked) {
            s2nmc::FreshDead fd;
            fd.begin(0, 0); fd.end(0);
            fd.begin(1, 0);
            for (auto& p : ps) fd.seen(p.k, false, 1);
            std::vector<s2nmc::Item> items;
            std::unordered_set<uintptr_t> fdk;
            for (auto& p : ps)
            {
                bool inR = s2nmc::near2(cs, p.x, 0) <= R2;
                if (!(gate ? fd.dead_ok(p.k, 1, false, inR) : fd.dead_ok(p.k, 1, false))) continue;
                got.insert(p.k);
                fdk.insert(p.k);
                items.push_back({p.k, p.x, 0});
            }
            fd.end(1);
            auto pk = s2nmc::pick(cs, items, R, 1.5, 8, {}, nullptr, &fdk);
            for (uintptr_t k : pk.all) picked.insert(k);
        };
        std::unordered_set<uintptr_t> g0, p0, g1, p1;
        run(false, g0, p0);
        run(true, g1, p1);
        CHECK(!g0.count(3) && !p0.count(1) && !p0.count(2), "fd review 1: ungated, never-alive corpses in R<d<=Rh take both slots and are never picked");
        CHECK(g1.count(3) && !g1.count(1) && !g1.count(2) && p1.count(3), "fd review 1: out-of-R corpses use no slot, the real fresh death is listed and picked");
    }
    {
        s2nmc::FreshDead fd;
        fd.begin(0, 0); fd.end(0);
        fd.begin(1, 0);
        for (uintptr_t k = 1; k <= 6; ++k) fd.seen(k, false, 1);
        int n = 0;
        for (uintptr_t k = 1; k <= 6; ++k) n += fd.dead_ok(k, 1, false);
        fd.end(1);
        CHECK(n == 0, "fd review 2: six corpses appearing in one scan (streaming) are not listed, got %d", n);
        fd.begin(2, 0);
        fd.seen(7, false, 2);
        CHECK(fd.dead_ok(7, 2, false), "fd review 2: one lone new corpse is still listed");
    }
    {
        s2nmc::FreshDead fd;
        fd.begin(0, 0);
        for (uintptr_t k = 1; k <= 3; ++k) fd.seen(k, true, 0);
        fd.end(0);
        fd.begin(1, 0);
        for (uintptr_t k = 1; k <= 3; ++k) fd.seen(k, false, 1);
        int n = 0;
        for (uintptr_t k = 1; k <= 3; ++k) n += fd.dead_ok(k, 1, false);
        CHECK(n == 2, "fd review 3: recently-alive path obeys the 2 per scan cap, got %d", n);
        fd.end(1);
        fd.begin(2, 0);
        for (uintptr_t k = 1; k <= 3; ++k) fd.seen(k, false, 2);
        CHECK(!fd.dead_ok(1, 2, false) && !fd.dead_ok(2, 2, false), "fd review 3: a dropped dead row does not come back under the same uid");
        CHECK(fd.dead_ok(3, 2, false), "fd review 3: the capped corpse is listed on the next scan");
    }
}

struct FdFull { int sent[2] = {}; int accepts = 0; size_t maxList = 0; bool aliveAll = true; bool late = false; };

static FdFull fd_full(bool on, bool outCap = true)
{
    s2nmc::FreshDead fd;
    struct S { bool dead = false, fd = false; double deadAt = 0; };
    std::unordered_map<uintptr_t, S> sel;
    std::unordered_set<uintptr_t> prevSel;
    FdFull r;
    const double natdead = 30;
    for (double t = 0; t <= 40 + 1e-9; t += 1.0)
    {
        fd.begin(t, 0);
        std::vector<s2nmc::Item> items;
        std::unordered_set<uintptr_t> fdk;
        std::unordered_map<uintptr_t, bool> alive;
        for (int i = 0; i < 10; ++i)
        {
            uintptr_t k = 100 + i;
            bool al = !(i >= 8 && t >= 5.5);
            alive[k] = al;
            fd.seen(k, al, t);
            auto it = sel.find(k);
            bool listed = it != sel.end();
            bool fdr = on && listed && it->second.fd;
            if (!al && !listed) { if (!(on && fd.dead_ok(k, t, false))) continue; fdr = true; ++r.accepts; }
            if (fdr) fdk.insert(k);
            items.push_back({k, 300.0 + 100.0 * i, 0});
        }
        fd.end(t);
        auto drop = [&](uintptr_t k) { auto it = sel.find(k); return it != sel.end() && it->second.dead && t - it->second.deadAt > natdead; };
        auto pk = s2nmc::pick({{0, 0}}, items, 7000, 1.0, 8, {prevSel}, drop, outCap ? &fdk : nullptr);
        std::unordered_map<uintptr_t, S> next;
        for (uintptr_t k : pk.all)
        {
            S s = sel.count(k) ? sel[k] : S{};
            if (!alive[k] && !s.dead) { s.dead = true; s.deadAt = t; }
            if (s.dead && t - s.deadAt > natdead) continue;
            if (fdk.count(k)) s.fd = true;
            next[k] = s;
        }
        sel = std::move(next);
        prevSel.clear();
        for (uintptr_t k : pk.per[0]) if (sel.count(k)) prevSel.insert(k);
        r.maxList = std::max(r.maxList, prevSel.size());
        for (uintptr_t k = 100; k < 108; ++k) r.aliveAll = r.aliveAll && prevSel.count(k) > 0;
        for (int d = 0; d < 2; ++d) if (prevSel.count(108 + d)) { ++r.sent[d]; if (t >= 38) r.late = true; }
    }
    return r;
}

static void t_fdfull()
{
    FdFull o = fd_full(false);
    CHECK(o.sent[0] == 0 && o.sent[1] == 0, "fdfull: s378 repro, old rule never sends the 2 far bandits that died off a full 8-row list (%d %d)", o.sent[0], o.sent[1]);
    FdFull c2 = fd_full(true, false);
    CHECK(c2.sent[0] == 0 && c2.sent[1] == 0 && c2.accepts == 2, "fdfull: s378 cb2 repro, natfd accepted inside the cap: never sent, accepted once and not re-accepted every second (%d %d acc=%d)", c2.sent[0], c2.sent[1], c2.accepts);
    FdFull n = fd_full(true);
    CHECK(n.sent[0] == 31 && n.sent[1] == 31, "fdfull: natfd sends both fresh corpses outside the cap from the first dead scan until natdead (%d %d)", n.sent[0], n.sent[1]);
    CHECK(n.accepts == 2, "fdfull: each fresh corpse is accepted once, not every second (%d)", n.accepts);
    CHECK(n.aliveAll && o.aliveAll, "fdfull: the 8 nearest alive bandits stay listed");
    CHECK(n.maxList == 10 && o.maxList == 8, "fdfull: list = 8 capped + 2 fresh dead (%zu, old %zu)", n.maxList, o.maxList);
    CHECK(!n.late, "fdfull: a corpse past natdead is not listed again");
    std::vector<s2nmc::Item> items;
    for (int i = 0; i < 12; ++i) items.push_back({(uintptr_t)(1 + i), 300.0 * i, 0});
    std::unordered_set<uintptr_t> none;
    auto a = s2nmc::pick({{0, 0}}, items, 7000, 1.0, 8, {}, nullptr);
    auto b = s2nmc::pick({{0, 0}}, items, 7000, 1.0, 8, {}, nullptr, &none);
    CHECK(a.all == b.all && a.all.size() == 8, "fdfull: an empty fresh set picks as before");
}

static void t_cpscale()
{
    CHECK(s2nmc::cli_gone(true, true, 1, 2, false), "cpscale: a record from an older snapshot not listed by the host is dropped");
    CHECK(!s2nmc::cli_gone(true, true, 1, 2, true), "cpscale: a uid the host lists by u token is kept");
    CHECK(!s2nmc::cli_gone(true, true, 2, 2, false), "cpscale: a record from the current snapshot is kept");
    CHECK(!s2nmc::cli_gone(true, false, 1, 2, false), "cpscale: no full snapshot yet, nothing dropped");
    CHECK(!s2nmc::cli_gone(false, true, 1, 2, false), "cpscale: natrhost off, nothing dropped");

    CHECK(s2nmc::hp_scale_tok("h4") == 10000 && s2nmc::hp_scale_tok("h2") == 100, "cpscale: h<n> token gives 10^n");
    CHECK(s2nmc::hp_scale_tok("r70") == 0 && s2nmc::hp_scale_tok("h7") == 0 && s2nmc::hp_scale_tok("h") == 0, "cpscale: non-scale tokens give 0");
    CHECK(s2nmc::hp_scale_of("r70;h4") == 10000 && s2nmc::hp_scale_of("h4") == 10000, "cpscale: header with h4 scales 10000");
    CHECK(s2nmc::hp_scale_of("r70") == 100 && s2nmc::hp_scale_of("") == 100, "cpscale: header without h token keeps percent scale 100");
    CHECK(std::fabs(s2nmc::r_tok("r70.5") - 70.5) < 1e-9 && s2nmc::r_tok("h4") == 0.0, "cpscale: r token parses the radius, others give 0");

    CHECK(s2nmc::hp_want(53, 10000, 10000) == 53 && s2nmc::hp_want(1, 10000, 10000) == 1, "cpscale: scale 10000 hp 53 -> 53, hp 1 -> 1");
    CHECK(s2nmc::hp_want(53, 100, 100) == 53, "cpscale: scale 100 percent 53 -> 53");
    CHECK(s2nmc::hp_pct(5300, 10000) == 53 && s2nmc::hp_pct(53, 100) == 53, "cpscale: hp_pct maps both scales back to percent");
    CHECK(s2nmc::hp_wire(50.f, 100.f, true) == 5000 && s2nmc::hp_wire(50.f, 100.f, false) == 50, "cpscale: hp_wire scaled and percent");
    CHECK(s2nmc::hp_wire(5.f, 0.f, true) == 0, "cpscale: hp_wire with no max health is 0");

    double g = 0;
    CHECK(std::fabs(s2nmc::radius_pick(true, 50, 1.2, 70, g) - 60) < 1e-9, "cpscale: online radius is r*k");
    CHECK(std::fabs(s2nmc::radius_pick(false, 0, 0, 70, g) - 60) < 1e-9, "cpscale: failed read keeps the last good radius");
    double never = 0;
    CHECK(std::fabs(s2nmc::radius_pick(false, 0, 0, 70, never) - 70) < 1e-9, "cpscale: failed read with no good radius falls back to natr 70");

    CHECK(!cgcmc::live_ok(50.f, 1.f) && !cgcmc::live_ok(500000.f, 1.f), "cpscale: live radius below 1000 or above 100000 is rejected");
    CHECK(!cgcmc::live_ok(5000.f, 3.f) && cgcmc::live_ok(5000.f, 1.5f), "cpscale: live factor outside 1..2 is rejected");

    s2nmc::Chunk c;
    c.ok = false;
    c.noData = true;
    c.uid = 42;
    std::vector<const s2nmc::Chunk*> ord{&c};
    int ls = 0;
    std::vector<int*> lookSent{&ls};
    s2nmc::ViewSt vs;
    s2nmc::LookCfg lc;
    s2nmc::Out st;
    std::string out = s2nmc::assemble("1", ord, lookSent, vs, lc, 0, std::string(), std::string(), st);
    CHECK(out == "#NN:t1;l42", "cpscale: a listed NPC with no readable location goes into its own l token, not u (%s)", out.c_str());
    out = s2nmc::assemble("1", ord, lookSent, vs, lc, 0, "u5,6", std::string(), st);
    CHECK(out == "#NN:t1;u5,6;l42", "cpscale: u keeps its own meaning next to the l token (%s)", out.c_str());
    out = s2nmc::assemble("1", ord, lookSent, vs, lc, 0, std::string(), std::string(), st, "h4");
    CHECK(out == "#NN:t1;h4;l42", "cpscale: h4 header rides along with a real token (%s)", out.c_str());
    s2nmc::Chunk d;
    d.ok = false;
    d.uid = 43;
    ord[0] = &d;
    out = s2nmc::assemble("1", ord, lookSent, vs, lc, 0, std::string(), std::string(), st);
    CHECK(out.empty(), "cpscale: a dropped chunk without noData is not sent (%s)", out.c_str());

    std::vector<const s2nmc::Chunk*> none0;
    std::vector<int*> noneL;
    CHECK(s2nmc::assemble("1", none0, noneL, vs, lc, 0, std::string(), std::string(), st, "h4").empty(), "cpscale: natrhost=0 with natcphp=1 and no rows sends no header-only packet");
    CHECK(s2nmc::assemble("1", none0, noneL, vs, lc, 0, std::string(), std::string(), st, "r70;h4") == "#NN:t1;r70;h4;", "cpscale: the r header alone still sends (old rule)");
    CHECK(s2nmc::assemble("1", none0, noneL, vs, lc, 0, std::string(), std::string(), st, "r70") == "#NN:t1;r70;", "cpscale: r only header sends as before");
    CHECK(s2nmc::assemble("1", none0, noneL, vs, lc, 0, std::string(), std::string(), st).empty(), "cpscale: no header no rows sends nothing");

    s2nmc::LostSeen seen;
    seen.add(5, 42);
    CHECK(seen.has(5, 42) && !seen.has(5, 43), "cpscale: lost uid of the current snapshot is listed");
    CHECK(!seen.has(6, 42), "cpscale: lost uid of an older snapshot is not listed in the current one");
    seen.add(6, 43);
    CHECK(seen.has(6, 43) && !seen.has(6, 42) && !seen.has(5, 42), "cpscale: a new snapshot drops the old lost uids");
    CHECK(s2nmc::cli_gone(true, true, 5, 6, seen.has(6, 42)), "cpscale: uid in an older no-location token, not the current one, is released at once");
    CHECK(!s2nmc::cli_gone(true, true, 5, 6, seen.has(6, 43)), "cpscale: uid in the current no-location token is kept");
    CHECK(s2nmc::lost_tok("").empty() && s2nmc::lost_tok("4,5") == "l4,5", "cpscale: l token letter");
}

static void t_far()
{
    const double live = 10070, dead = 4500;
    CHECK(s2nmc::far_keep_r(false, live, dead) == live * 0.9, "far: a live copy is made inside 0.9 x the A-Life radius");
    CHECK(s2nmc::far_keep_r(true, live, dead) == dead, "far: a corpse copy is made inside natfardead");
    CHECK(s2nmc::far_out(true, 8006, s2nmc::far_keep_r(true, live, dead)), "far: a corpse 80 m from the client player is out of range (pair 2 uid 3203)");
    CHECK(s2nmc::far_out(true, 11093, s2nmc::far_keep_r(false, live, dead)), "far: a live copy 110 m away is out of range (uid 3215)");
    CHECK(!s2nmc::far_out(true, 500, s2nmc::far_keep_r(true, live, dead)), "far: a corpse 5 m away is in range");
    CHECK(!s2nmc::far_out(true, 4500, dead), "far: on the radius still counts as in range");
    CHECK(!s2nmc::far_out(true, -1, dead), "far: unknown player position never blocks");
    CHECK(!s2nmc::far_out(false, 11093, dead), "far: natfar=0 old rule, nothing is out of range");
    CHECK(s2nmc::spawn_far(true, true, 19000, live, dead), "far spawn: a live row 190 m from the client is not spawned (npcp4 split, uid 1438 'spawn sem corpo')");
    CHECK(!s2nmc::spawn_far(true, true, 3000, live, dead), "far spawn: a live row 30 m away is spawned");
    CHECK(s2nmc::spawn_far(true, false, 8006, live, dead), "far spawn: a corpse row 80 m away is not spawned (old rule kept)");
    CHECK(!s2nmc::spawn_far(true, true, -1, live, dead), "far spawn: unknown player position never blocks");
    CHECK(!s2nmc::spawn_far(false, true, 19000, live, dead), "far spawn: natfar=0 spawns everything");
    CHECK(s2nmc::dead_row_copy(true, false, s2nmc::far_had_body(true, true, true)), "far: a dead row whose copy was lost far away is copied again");
    CHECK(!s2nmc::dead_row_copy(true, false, s2nmc::far_had_body(true, true, false)), "far: a dead row whose copy was lost near is not copied again (natlostfix rule kept)");
    CHECK(!s2nmc::dead_row_copy(true, false, s2nmc::far_had_body(false, true, true)), "far: natfar=0 keeps the old dead row rule");
    CHECK(s2nmc::dead_row_copy(true, false, s2nmc::far_had_body(true, false, false)), "far: a dead row that never had a copy is copied (natfd)");
    CHECK(s2nmc::host_dead_row(true, true, 300, 30), "far: the host keeps listing a corpse past natdead while its actor exists");
    CHECK(!s2nmc::host_dead_row(false, true, 31, 30), "far: natfar=0 host drops a corpse after natdead");
    CHECK(s2nmc::host_dead_row(false, true, 30, 30) && s2nmc::host_dead_row(false, false, 1e9, 30), "far: inside natdead or alive, listed as before");
    struct Row { bool dead; double deadAt; };
    std::unordered_map<uintptr_t, Row> rows = {{1, {true, 100}}, {2, {false, 0}}, {3, {true, 125}}};
    std::vector<s2nmc::Item> items = {{1, 600, 0}, {2, 300, 0}, {3, 900, 0}};
    double now = 131;
    for (int on = 0; on <= 1; ++on)
    {
        auto drop = [&](uintptr_t k) { auto it = rows.find(k); return it != rows.end() && s2nmc::host_row_drop(on != 0, it->second.dead, now - it->second.deadAt, 30); };
        auto pk = s2nmc::pick({{0, 0}}, items, 7000, 1.0, 8, {}, drop);
        std::unordered_set<uintptr_t> got(pk.all.begin(), pk.all.end());
        if (on) CHECK(got.size() == 3 && got.count(1), "far: natfar=1 the mc pick keeps a corpse listed 31 s after death (pair 2 uid 3154 was dropped at 30 s by the mc drop rule)");
        else CHECK(got.size() == 2 && !got.count(1) && got.count(3), "far: natfar=0 the mc pick drops a corpse after natdead and keeps one inside it");
    }
}

static void t_deadall()
{
    std::vector<FdPawn> old = {{9, -100, -50, 400, 0, false}};
    CHECK(fd_listed(true, old, 9, 5, {}, true), "deadall: a corpse present at the first scan (hot reload, save load) is listed");
    CHECK(!fd_listed(true, old, 9, 5, {}, false), "deadall: natdeadall=0 keeps the old rule");
    std::vector<FdPawn> walk = {{13, -100, -50, 9000, 0, false}};
    CHECK(fd_listed(true, walk, 13, 6, {{0, 0}, {2.0, 2500}}, true), "deadall: an old corpse walked up to is listed");
    std::vector<FdPawn> tele = {{14, 2.6, -50, 50400, 0, false}};
    CHECK(fd_listed(true, tele, 14, 6, {{0, 0}, {3.0, 50000}}, true), "deadall: corpses around a teleport target are listed");
    std::vector<FdPawn> quest = {{11, -100, -50, 400, 0, true}};
    CHECK(!fd_listed(true, quest, 11, 5, {}, true), "deadall: a quest body is still excluded");
    CHECK(fd_listed(true, quest, 11, 5, {}, true, true), "natfdq: a quest body that spawned dead is listed (host owns A-Life)");    std::vector<FdPawn> outR = {{15, -100, -50, 9000, 0, false}};
    CHECK(!fd_listed(true, outR, 15, 5, {}, true), "deadall: a corpse outside R is not listed");
    {
        s2nmc::FreshDead fd;
        fd.all = true;
        std::unordered_set<uintptr_t> listed;
        int perScan[12] = {};
        for (int t = 0; t < 12; ++t)
        {
            fd.begin(t, 0);
            for (uintptr_t k = 1; k <= 20; ++k) fd.seen(k, false, t);
            for (uintptr_t k = 1; k <= 20; ++k)
                if (!listed.count(k) && fd.dead_ok(k, t, false)) { listed.insert(k); ++perScan[t]; }
            fd.end(t);
        }
        bool two = true;
        for (int t = 0; t < 10; ++t) two = two && perScan[t] == 2;
        CHECK(two && perScan[10] == 0 && listed.size() == 20 && fd.nAll == 20, "deadall: 20 old corpses are listed 2 per scan, all 20 after 10 scans (scan0=%d scan9=%d total=%zu nAll=%d)", perScan[0], perScan[9], listed.size(), fd.nAll);
    }
    {
        s2nmc::FreshDead fd;
        fd.all = true;
        fd.begin(0, 0); fd.seen(1, false, 0);
        CHECK(fd.dead_ok(1, 0, false), "deadall: accepted on the first scan");
        fd.end(0);
        fd.begin(1, 0); fd.seen(1, false, 1);
        CHECK(!fd.dead_ok(1, 1, false), "deadall: a dropped dead row does not come back (held rule kept)");
        fd.end(1);
        fd.left(1, false);
        fd.begin(2, 0); fd.seen(1, false, 2);
        CHECK(fd.dead_ok(1, 2, false), "deadall: a corpse whose row left the list (every player walked away) is listed again on return");
        fd.end(2);
        fd.left(1, true);
        fd.begin(3, 0); fd.seen(1, false, 3);
        CHECK(!fd.dead_ok(1, 3, false), "deadall: a corpse row aged out by natdead (natfar=0) stays out, no 30 s flapping");
        fd.end(3);
    }
    {
        s2nmc::FreshDead fd;
        fd.all = true;
        fd.begin(0, 0); fd.seen(5, true, 0); fd.end(0);
        fd.left(5, true);
        fd.begin(40, 0); fd.seen(5, false, 40);
        CHECK(!fd.dead_ok(5, 40, false), "deadall: a row listed alive that died and aged out (natfar=0) is not listed again (no flapping)");
        fd.end(40);
    }
    {
        s2nmc::FreshDead fd;
        fd.begin(0, 0); fd.seen(1, true, 0);
        CHECK(fd.dead_ok(1, 0.5, false), "deadall off: a fresh death is listed");
        fd.end(0);
        fd.left(1, false);
        CHECK(fd.held.count(1) == 1, "deadall off: leaving the list keeps the old held rule");
    }
    {
        std::vector<s2nmc::Pt> cs = {{0, 0}, {3000, 0}};
        std::vector<s2nmc::Item> items = {{1, 1500, 0}};
        std::unordered_set<uintptr_t> fdk = {1};
        auto pk = s2nmc::pick(cs, items, 7000, 1.0, 8, {}, nullptr, &fdk);
        CHECK(pk.per.size() == 2 && pk.per[0].size() == 1 && pk.per[1].size() == 1 && pk.all.size() == 1, "deadall: an fd row reaches both player views (late join, 5 players)");
    }
    {
        s2nmc::Pt host{400000, 0}, close{20000, 0};
        std::vector<s2nmc::Pt> cs = {{0, 0}};
        std::vector<s2nmc::Item> items = {{1, 1500, 0}, {2, 400500, 0}, {3, 20500, 0}};
        auto away = s2nmc::pick(cs, items, 9524, 1.0, 99, {}, nullptr, nullptr, &host);
        CHECK(away.per[0].size() == 1 && away.per[0][0] == 1, "natrhost: a player 4 km from the host does not get the rows around the host");
        auto nearH = s2nmc::pick(cs, items, 9524, 1.0, 99, {}, nullptr, nullptr, &close);
        CHECK(nearH.per[0].size() == 2, "natrhost: a player 200 m from the host still gets the rows around the host");
    }
}

static void t_hotdead()
{
    CHECK(s2nmc::hot_dead_hand(true, true, 2, true), "hotdead: a dead spawned copy with a body is handed to the next generation");
    CHECK(!s2nmc::hot_dead_hand(false, true, 2, true), "hotdead: nathotkeep=0 hands nothing over");
    CHECK(!s2nmc::hot_dead_hand(true, false, 2, true), "hotdead: a live copy is never handed over");
    CHECK(!s2nmc::hot_dead_hand(true, true, 1, true), "hotdead: an adopted local body is never handed over");
    CHECK(!s2nmc::hot_dead_hand(true, true, 2, false), "hotdead: a copy whose body is gone is not handed over");
    std::vector<s2nmc::HotDead> v = {{10, 2011, 47297, 5, 0x22703087220ull}, {11, 2012, 1, 2, 16}};
    std::string s = s2nmc::hot_dead_pack(v);
    auto u = s2nmc::hot_dead_unpack(s);
    bool same = u.size() == 2;
    for (size_t i = 0; same && i < u.size(); ++i)
        same = u[i].uid == v[i].uid && u[i].luid == v[i].luid && u[i].idx == v[i].idx && u[i].serial == v[i].serial && u[i].raw == v[i].raw;
    CHECK(same, "hotdead: pack then unpack keeps uid, uid_local, index, serial and address (n=%zu)", u.size());
    auto bad = s2nmc::hot_dead_unpack("v1\nbad line\n10\t2011\t1\t2\t16\n\n7\t8\tx\t1\t2");
    CHECK(bad.size() == 1 && bad[0].uid == 10 && bad[0].raw == 16, "hotdead: a malformed line is dropped, a good one kept (n=%zu)", bad.size());
    CHECK(s2nmc::hot_dead_unpack("").empty() && s2nmc::hot_dead_unpack("v2\n1\t2\t3\t4\t5").empty(), "hotdead: empty or unknown version gives nothing");
    std::unordered_map<int32_t, s2nmc::HotDead> m;
    for (auto& h : u) m[h.uid] = h;
    CHECK(s2nmc::hot_dead_due(true, 100.0, 100.0 + 29.0) == false && s2nmc::hot_dead_due(true, 100.0, 100.0 + 31.0), "hotdead: a kept body whose row never came is discarded after 30 s");
    CHECK(!s2nmc::hot_dead_due(false, 100.0, 200.0), "hotdead: nothing to discard when nothing was taken");
}

static void t_deadkeep()
{
    std::vector<std::pair<bool, uint64_t>> v = {{true, 5}, {false, 6}, {true, 7}, {true, 0}};
    std::vector<uint64_t> out;
    int n = s2nmc::dead_keep(true, v, out);
    CHECK(n == 2 && out.size() == 2 && out[0] == 5 && out[1] == 7, "deadkeep: only dead copies with a body join the stock-cleanup keep list (n=%d)", n);
    out.clear();
    CHECK(s2nmc::dead_keep(false, v, out) == 0 && out.empty(), "deadkeep: natdeadkeep=0 adds nothing");
}

static void t_deadpos()
{
    CHECK(s2nmc::pick_garbage(true, false) && s2nmc::pick_garbage(false, true) && !s2nmc::pick_garbage(false, false), "deadpos: a Garbage or Unreachable local actor is no local body (B1 re-copy refused at client.log:3384)");
    CHECK(s2nmc::dead_corpse_ok(true, 100, 88) && s2nmc::dead_corpse_ok(true, 351, 88), "deadpos: a corpse within its body length (4 x 88 cm) stays");
    CHECK(!s2nmc::dead_corpse_ok(true, 353, 88) && !s2nmc::dead_corpse_ok(true, 3500, 88), "deadpos: a corpse farther than its body length is re-made at the host corpse (B5)");
    CHECK(s2nmc::dead_corpse_ok(false, 3500, 88), "deadpos: natdeadpos=0 keeps the old rule");
    CHECK(!s2nmc::released_dead_visible(3, true) && !s2nmc::released_dead_visible(4, true) && s2nmc::released_dead_visible(4, false), "deadpos: a released dead b162/b169 copy is hidden, a live one stays visible");
    s2nmc::Pt a{10, 20}, p{15, 25};
    CHECK(s2nmc::dead_row_pos(true, a, p, true).x == 15 && s2nmc::dead_row_pos(true, a, p, false).x == 10 && s2nmc::dead_row_pos(false, a, p, true).x == 10, "deadpos: a dead row carries the pelvis, a live row the actor");
}

static void t_deadnat()
{
    CHECK(!s2nmc::dead_local_here(true, true, true, false, true, 10.f, 88.f) && !s2nmc::dead_local_here(true, true, true, true, true, 10.f, 88.f), "deadnat: a hidden dead local body is not the corpse of a dead host NPC, quest row or not (22.11 joiner 22:04:33 Bloodsucker local uid 2928 killed hidden by hidnpc, host uid 1888 got no copy)");
    CHECK(!s2nmc::dead_local_here(true, true, false, false, true, 400.f, 88.f), "deadnat: a dead local body farther than its body length from the host corpse is another death in this world");
    CHECK(s2nmc::dead_local_here(true, true, false, true, true, 400.f, 88.f), "deadnat: a shown quest corpse (same quest guid) stays native wherever it lies, its quest loot is on it");
    CHECK(s2nmc::dead_local_here(true, true, false, false, true, 352.f, 88.f) && s2nmc::dead_local_here(true, true, false, false, true, 100.f, 40.f), "deadnat: a shown dead local body on the host corpse keeps the row with its loot");
    CHECK(s2nmc::dead_local_here(true, true, false, false, false, -1.f, 88.f), "deadnat: no readable pelvis keeps the old rule");
    CHECK(s2nmc::dead_local_here(true, false, true, false, true, 900.f, 88.f), "deadnat: a live host row is natdeadlive's case, not this one");
    CHECK(s2nmc::dead_local_here(false, true, true, false, true, 900.f, 88.f), "deadnat: natdeadnat=0 keeps the old rule");
    CHECK(s2nmc::dead_far_rehide(true, false) && !s2nmc::dead_far_rehide(true, true) && !s2nmc::dead_far_rehide(false, false), "deadnat: a kept-hidden local body shown again is hidden again");
}

static void t_deadlive()
{
    CHECK(!s2nmc::dead_local_is_body(true, true, false), "deadlive: a dead local body is not the body of a host NPC alive on the host (#98 Burer uid 2349 / local 1630 killed by hidnpc, #121 Bayun uid 2883)");
    CHECK(!s2nmc::dead_local_is_body(true, false, true), "deadlive: a dead local body hidden for a live host NPC stays no body after the host NPC dies, the copy dies at the host corpse");
    CHECK(s2nmc::dead_local_is_body(true, false, false), "deadlive: a dead host row still takes the dead local body with its loot (natfd rule kept)");
    CHECK(s2nmc::dead_local_is_body(false, true, false) && s2nmc::dead_local_is_body(false, false, true), "deadlive: natdeadlive=0 keeps the old rule, every dead local body is the body");
    CHECK(s2nmc::dead_live_rehide(true, false), "deadlive: a hidden-for-live dead body found visible again (game death sequence unhid it, live Spark uid 2227 2026-12-13) is hidden again");
    CHECK(!s2nmc::dead_live_rehide(true, true) && !s2nmc::dead_live_rehide(false, false), "deadlive: no re-hide when still hidden or not hidden for a live host NPC");
    CHECK(s2nmc::vis_lost(true, true, false, false, true), "natvis: a live copy NOLA shows whose actor is bHidden while the host NPC is visible is listed (#94 joiner sees only muzzle flashes)");
    CHECK(!s2nmc::vis_lost(true, true, true, false, true), "natvis: a copy hidden because the host NPC is hidden (npcvis) is not listed");
    CHECK(!s2nmc::vis_lost(true, true, false, true, true), "natvis: a copy hidden while its corpse is restored is not listed");
    CHECK(!s2nmc::vis_lost(true, false, false, false, true) && !s2nmc::vis_lost(false, true, false, false, true) && !s2nmc::vis_lost(true, true, false, false, false), "natvis: not shown yet, not live, or visible: not listed");
    CHECK(s2nmc::vis_nocopy(true, false, 1500, 7000), "natvis: a live host row 15 m from the joiner with no live copy is listed (#94 invisible shooter)");
    CHECK(!s2nmc::vis_nocopy(true, true, 1500, 7000) && !s2nmc::vis_nocopy(false, false, 1500, 7000) && !s2nmc::vis_nocopy(true, false, 8000, 7000) && !s2nmc::vis_nocopy(true, false, -1, 7000), "natvis: a row with a live copy, a dead row, a row outside the host radius or no local pawn is not listed");
}

static void t_zfinal()
{
    using namespace s2nmc;
    // host: a knocked-down zombie (IsAlive false, IsZombie still set) is a live row with the knockdown bit, never a death
    CHECK(zkd_host(true, false, true) && host_live(true, false, true), "zfinal: #103 a body-shot zombie the game only knocked down is sent as knocked down, not as dead");
    CHECK(!zkd_host(true, false, false) && !host_live(true, false, false), "zfinal: a final death (zombie flag cleared by the head shot / finishing blow) is sent as death");
    CHECK(!zkd_host(true, true, true) && host_live(true, true, true), "zfinal: a zombie on its feet is a plain live row");
    CHECK(!zkd_host(false, false, true) && !host_live(false, false, true), "zfinal: natzfinal=0 sends a knockdown as a death (old behaviour)");
    CHECK((kZKd & 0x1FFFFFFFu) == 0, "zfinal: the knockdown row bit does not collide with bits 0-28 (gait, mab, hid, cur)");
    // client copy of a knocked-down host zombie
    CHECK(zkd_client(true, true, false, true, 0) == ZK_DOWN, "zfinal: the host zombie is down -> the copy is knocked down (body shot)");
    CHECK(zkd_client(true, true, true, false, 0) == ZK_HOLD, "zfinal: the copy stays down while the host zombie lies");
    CHECK(zkd_client(true, false, true, true, 0.3) == ZK_UP, "zfinal: the host zombie got up (~6 s) and the copy got up by itself -> driven again");
    CHECK(zkd_client(true, false, true, false, 3.0) == ZK_WAIT, "zfinal: the copy gets time to get up by itself");
    CHECK(zkd_client(true, false, true, false, kZkUpWait) == ZK_RESYNC, "zfinal: a copy that never gets up (it really died) is remade");
    CHECK(zkd_client(true, false, true, false, 0.1, false) == ZK_RESYNC, "zfinal: a copy that is no game zombie cannot get up: remade as the host one stands");
    CHECK(zkd_client(true, false, true, false, 0.1, true) == ZK_WAIT, "zfinal: a game-zombie copy still gets its time");
    CHECK(zkd_client(true, true, true, false, 0, false) == ZK_HOLD, "zfinal: while the host one lies a non-zombie copy just stays down");
    CHECK(zomb_spawn_sid(true, "GeneralZombie_Military", 0) == "GeneralZombie_Military_Stormtrooper", "zfinal: a zombie row copy is spawned from the zombie spawn SID");
    CHECK(zomb_spawn_sid(true, "GeneralZombie_Duty_Stormtrooper", 1) == "GeneralZombie_Duty_Stormtrooper", "zfinal: a spawn SID already given stays");
    CHECK(zomb_spawn_sid(true, "GeneralZombie_Military", kZombSpawnTries).empty() && zomb_spawn_sid(false, "GeneralZombie_Military", 0).empty(), "zfinal: 2 tries, off with natzfinal=0");
    CHECK(zomb_spawn_sid(true, "GeneralNPC_Bandit", 0).empty() && zomb_spawn_sid(true, "", 0).empty() && zomb_spawn_sid(true, "GeneralZombie_", 0).empty(), "zfinal: no zombie spawn SID for other NPCs");
    CHECK(zkd_client(true, false, false, true, 0) == ZK_NONE && zkd_client(false, true, false, true, 0) == ZK_NONE, "zfinal: live rows and natzfinal=0 do nothing");
    CHECK(zk_reknock(true, 1.5, 1) && !zk_reknock(true, 0.5, 1) && !zk_reknock(false, 5, 1) && !zk_reknock(true, 5, kZkTries), "zfinal: a copy that got up before the host one is knocked down again, at most 3 times");
    // host: a dead row whose NPC is alive again is logged (checks 0.5 s apart, 120 s, humans only)
    CHECK(zf_check(true, false, 0.1, 1e9) && !zf_check(true, false, 1.0, 0.2), "zfinal: revival checks are 0.5 s apart");
    CHECK(!zf_check(true, true, 0.1, 1e9) && !zf_check(true, false, 121.0, 1e9) && !zf_check(false, false, 0.1, 1e9), "zfinal: no revival check for mutants, after 120 s or with natzfinal=0");
    // dead or knocked-down rows carry no shots; a dead or knocked copy drops shots stamped after its death/knockdown (#68)
    CHECK(!dead_row_shot(true, true) && dead_row_shot(true, false) && dead_row_shot(false, true), "zfinal: the host keeps no new shot of a dead or knocked-down row");
    CHECK(!dead_copy_shot(true, true, 10.5, 10.0), "zfinal: a shot after the copy's death/knockdown is not fired by the copy");
    CHECK(dead_copy_shot(true, true, 9.9, 10.0), "zfinal: a shot fired just before the death still plays");
    CHECK(dead_copy_shot(true, false, 10.5, 10.0) && dead_copy_shot(false, true, 10.5, 10.0), "zfinal: live copies and natzfinal=0 play every shot");
}

static void t_dead_mutant_audio()
{
    s2nmc::DeadMutantAudio audio;
    CHECK(!audio.due(false, 10), "dead mutant audio: a live local copy can still play audio");
    CHECK(!audio.due(true, 11) && !audio.due(true, 13), "dead mutant audio: give the local death sound time to play");
    CHECK(audio.due(true, 14), "dead mutant audio: stop lingering attached sounds three seconds after local death");
    audio.stopped = true;
    CHECK(!audio.due(true, 40), "dead mutant audio: stop once per body");

    audio = {};
    CHECK(!audio.due(true, 50) && !audio.due(false, 51), "dead mutant audio: a return to life clears the death timer");
    CHECK(!audio.due(true, 54) && audio.due(true, 57), "dead mutant audio: a replacement body gets its own grace period");
}

static void t_corpse_restore()
{
    s2nmc::CorpseRestore seenAlive;
    CHECK(seenAlive.settled(false, 10), "corpse restore: a live copy that is already bound can show its normal death");

    s2nmc::CorpseRestore restored{true};
    CHECK(!restored.settled(false, 1) && !restored.settled(false, 10),
          "corpse restore: a late copy stays hidden even if its local kill is delayed");
    CHECK(!restored.settled(true, 11) && !restored.settled(true, 13.9) && restored.settled(true, 14),
          "corpse restore: the settle window starts at confirmed local death");

    s2nmc::CorpseRestore retried{true};
    CHECK(!retried.settled(true, 20) && !retried.settled(false, 21),
          "corpse restore: a false local death reading clears the timer");
    CHECK(!retried.settled(true, 23) && retried.settled(true, 26),
          "corpse restore: a new death confirmation starts a fresh settle window");
}

static void t_playout()
{
    const double lo = 0.1, hi = 0.4;
    // steady 10 Hz, 60 ms transit: the newest sample is 160 ms old when the next one lands -> delay settles just above it
    {
        s2nmc::Playout p; double d = 0, now = 0;
        for (int i = 0; i < 400; ++i) { now += 0.1; d = s2nmc::playout_step(p, 0.16, now, lo, hi); }
        CHECK(d > 0.165 && d < 0.2, "playout: steady 160 ms staleness gives a delay of about 180 ms (got %.0f)", d * 1000);
    }
    // a clean LAN never goes under the floor
    {
        s2nmc::Playout p; double d = 0, now = 0;
        for (int i = 0; i < 200; ++i) { now += 0.1; d = s2nmc::playout_step(p, 0.05, now, lo, hi); }
        CHECK(d == lo, "playout: staleness under the floor keeps natkind (got %.0f)", d * 1000);
    }
    // one lost snapshot in 50 is an outlier: the delay does not chase it (extrapolation covers it)
    {
        s2nmc::Playout p; double d = 0, now = 0;
        for (int i = 0; i < 600; ++i) { now += 0.1; d = s2nmc::playout_step(p, i % 50 == 49 ? 0.26 : 0.16, now, lo, hi); }
        CHECK(d < 0.2, "playout: rare lost snapshots do not raise the delay (got %.0f)", d * 1000);
    }
    // heavy jitter: the delay rises to cover it, never above the cap, and comes back down when the link calms
    {
        s2nmc::Playout p; double d = 0, now = 0;
        for (int i = 0; i < 300; ++i) { now += 0.1; d = s2nmc::playout_step(p, i % 3 == 0 ? 0.3 : 0.18, now, lo, hi); }
        CHECK(d > 0.3 && d <= hi, "playout: frequent 300 ms gaps raise the delay above 300 ms (got %.0f)", d * 1000);
        for (int i = 0; i < 300; ++i) { now += 0.1; d = s2nmc::playout_step(p, 5.0, now, lo, hi); }
        CHECK(d <= hi, "playout: a stall never pushes the delay over the cap (got %.0f)", d * 1000);
        for (int i = 0; i < 600; ++i) { now += 0.1; d = s2nmc::playout_step(p, 0.12, now, lo, hi); }
        CHECK(d < 0.16, "playout: the delay falls back when the link is calm again (got %.0f)", d * 1000);
    }
    // the applied delay glides: while the target jumps 100 -> 400 -> 100 ms the render time never goes back and never
    // advances faster than 1.1x or slower than 0.9x real time (review 5bb0e995 #1)
    {
        double a = 0, now = 0, rt0 = -1, lo_rate = 9, hi_rate = 0; const double dt = 1.0 / 60;
        for (int i = 0; i < 1200; ++i)
        {
            now += dt;
            double tgt = (i < 100 || i >= 700) ? 0.1 : 0.4;
            a = s2nmc::playout_slew(a, tgt, dt);
            double rt = now - a;
            if (rt0 >= 0) { lo_rate = std::min(lo_rate, (rt - rt0) / dt); hi_rate = std::max(hi_rate, (rt - rt0) / dt); }
            rt0 = rt;
        }
        CHECK(lo_rate > 0.89 && hi_rate < 1.11, "playout: render time rate stays in 0.9..1.1 (got %.3f..%.3f)", lo_rate, hi_rate);
        CHECK(std::fabs(a - 0.1) < 0.001, "playout: the applied delay reaches the target (got %.0f)", a * 1000);
        CHECK(s2nmc::playout_slew(0, 0.25, dt) == 0.25, "playout: the first use takes the target at once");
    }
    // feed (sample time = arrival - age, one clock): a silence over 5 s or a sample time far in the past starts over;
    // a small step back only re-anchors (review 5bb0e995 #5)
    {
        s2nmc::Playout p; double now = 10, d = 0;
        for (int i = 0; i < 300; ++i) { now += 0.1; double late = i % 3 == 0 ? 0.09 : 0.0; d = s2nmc::playout_feed(p, now - 0.03, now + late, lo, hi); }
        CHECK(d > 0.19 && d < 0.26, "playout feed: every third snapshot 90 ms late raises the delay to about 240 ms (got %.0f)", d * 1000);
        now += 30;
        d = s2nmc::playout_feed(p, now - 0.03, now, lo, hi);
        CHECK(d == lo && p.n == 0, "playout feed: a 30 s silence starts over (got %.0f)", d * 1000);
        for (int i = 0; i < 100; ++i) { now += 0.1; d = s2nmc::playout_feed(p, now - 0.03, now, lo, hi); }
        CHECK(d > 0.14 && d < 0.16, "playout feed: steady 100 ms steps, 30 ms old, settle at 150 ms (got %.0f)", d * 1000);
        d = s2nmc::playout_feed(p, now - 3600, now + 0.1, lo, hi);
        CHECK(p.t == now - 3600 && d == lo && p.n == 0, "playout feed: a sample time one hour back starts over (got %.0f)", d * 1000);
        s2nmc::Playout q; s2nmc::playout_feed(q, 50.0, 50.03, lo, hi); s2nmc::playout_feed(q, 49.99, 50.13, lo, hi);
        CHECK(q.t == 49.99 && q.n == 0, "playout feed: a 10 ms step back re-anchors without a sample");
    }
}

static void t_telewait()
{
    CHECK(s2nmc::tele_wait(0) == 0 && s2nmc::tele_wait(1) == 0, "tele: the first teleport and one retry are immediate");
    CHECK(s2nmc::tele_wait(2) == 2 && s2nmc::tele_wait(3) == 4 && s2nmc::tele_wait(4) == 8, "tele: then 2, 4, 8 s");
    CHECK(s2nmc::tele_wait(7) == 60 && s2nmc::tele_wait(1000) == 60, "tele: never more than a minute apart");
    // a copy that no teleport can move: how many teleports in 10 minutes at 10 ticks per second (was 6000)
    int n = 0, fails = 0; double last = -100;
    for (int tick = 0; tick < 6000; ++tick) { double now = tick * 0.1; if (now - last >= s2nmc::tele_wait(fails)) { ++n; ++fails; last = now; } }
    CHECK(n >= 10 && n <= 20, "tele: a stuck copy is teleported about 15 times in 10 minutes, not 6000 (got %d)", n);
}

static void t_covernear()
{
    CHECK(!s2nmc::cover_near(60, 100, false), "#68: a copy 1 m short of the host cover spot is not held in cover (it walks the rest)");
    CHECK(!s2nmc::cover_near(60, 400, false), "#68: 4 m short is not held either (the stuck copies of the report)");
    CHECK(s2nmc::cover_near(60, 40, false), "#68: inside 60 cm the copy takes cover");
    CHECK(s2nmc::cover_near(60, 140, true), "#68: once in cover a small drift (< 150 cm) keeps the hold");
    CHECK(!s2nmc::cover_near(60, 200, true), "#68: a held copy 2 m off is let go to walk back");
    CHECK(s2nmc::cover_near(0, 800, false), "#68: natcovr=0 = old behaviour, any distance");
    double err = 300;
    int held = 0;
    bool in = false;
    for (int tick = 0; tick < 100; ++tick)
    {
        in = s2nmc::cover_near(60, err, in);
        if (in) ++held;
        else err = std::max(0.0, err - 30);
    }
    CHECK(in && err <= 60 && held > 0, "#68: a copy that arrives short walks in and then holds cover at the host spot (err %.0f)", err);
}

static void t_vendsync()
{
    // live 2026-12-09: the host's Sidorovich sat at his desk, the guest's copy stood with its own idle (vendor copies were soft)
    CHECK(!s2nmc::soft_copy(3, true, true), "vendsync: a visible adopted vendor follows the host with the flag on");
    CHECK(!s2nmc::soft_copy(2, true, true), "vendsync: a created vendor copy follows the host with the flag on");
    CHECK(s2nmc::soft_copy(3, true, false), "vendsync: natvendsync=0 = old soft vendor (how 3)");
    CHECK(s2nmc::soft_copy(2, true, false), "vendsync: natvendsync=0 = old soft vendor (created copy too)");
    CHECK(s2nmc::soft_copy(3, false, true), "vendsync: a kept soft NPC stays soft, the flag is for vendors only");
    CHECK(!s2nmc::soft_copy(4, false, true) && !s2nmc::soft_copy(2, false, false), "vendsync: other copies are never soft");
    // a dialog with the vendor: let go once when it opens, taken back once when it closes, nothing in between
    bool held = false;
    int in = 0, out = 0, bad = 0;
    const bool talk[] = {false, false, true, true, true, false, false, true, false};
    for (bool t : talk)
    {
        int s = s2nmc::vend_hand(true, t, held);
        if (s > 0) ++in; else if (s < 0) ++out;
        if (s) held = s > 0;
        if (held != t) ++bad;
    }
    CHECK(in == 2 && out == 2 && bad == 0 && !held, "vendsync: two dialogs -> let go 2 and taken back 2 (in=%d out=%d bad=%d)", in, out, bad);
    CHECK(s2nmc::vend_hand(false, true, true) == -1, "vendsync: flag turned off mid-dialog -> the held state is cleared");
    CHECK(s2nmc::vend_hand(false, true, false) == 0, "vendsync: a soft vendor is never let go / taken (it is never held)");
    CHECK(s2nmc::seat_hold_from(1) && s2nmc::seat_hold_from(2), "vendsync: the seat hold replaces walking and nav walking");
    // live 2026-12-09 13:15: host uid 863 = Sidorovich (Sidorovic), guest uid 863 = Baleia (kit_0)
    CHECK(s2nmc::pid_other(5, 7) && !s2nmc::pid_other(5, 5), "pidchk: two known different prototypes are two NPCs, equal ones are not");
    CHECK(!s2nmc::pid_other(0, 7) && !s2nmc::pid_other(5, 0), "pidchk: an unknown prototype never blocks the uid adoption");
    CHECK(s2nmc::pid_same(5, 5) && !s2nmc::pid_same(0, 0) && !s2nmc::pid_same(5, 0), "pidchk: a vendor pair is checked only with both prototypes known and equal");
    // live 2026-12-09 13:31: no prototype id on either side; the SID decides
    CHECK(s2nmc::id_other("Sidorovic", "kit_0", 0, 0) && !s2nmc::id_other("Sidorovic", "Sidorovic", 0, 0), "pidchk: the SID tells Sidorovich from Baleia");
    CHECK(s2nmc::id_same("Sidorovic", "Sidorovic", 0, 0) && !s2nmc::id_same("Sidorovic", "kit_0", 7, 7), "pidchk: a SID match decides over the prototype id");
    CHECK(!s2nmc::id_known("", "kit_0", 0, 0) && s2nmc::id_known("", "", 4, 4) && !s2nmc::id_other("", "kit_0", 0, 0), "pidchk: nothing to compare never blocks");
    {
        CHECK(s2nmc::out_of_reach(2400, 1590) && !s2nmc::out_of_reach(1400, 1590) && !s2nmc::out_of_reach(6000, 10094), "reach: inside a building only rows within 15 m are asked, outside all");
        CHECK(!s2nmc::out_of_reach(9000, 0), "reach: an unreadable radius blocks nothing");
        CHECK(s2nmc::late_match(300, true, "Nola_NpcCopy", true, "", false), "late: the plain copy (no SID) near its spot is ours");
        CHECK(!s2nmc::late_match(300, true, "Nola_NpcCopy", true, "vita_busel", false) && !s2nmc::late_match(300, true, "Homak", false, "Homak", true), "late: a named NPC or one the host knows is not");
        CHECK(s2nmc::late_match(300, true, "Nola_NpcCopy", true, "", true), "late: a plain copy whose local uid equals some host uid is still ours");
        CHECK(s2nmc::late_match(300, true, "Homak", false, "Homak", false) && !s2nmc::late_match(900, true, "Homak", false, "Homak", false), "late: a trader copy by its SID, near the spot only");
    }
    CHECK(!s2nmc::id_search("GeneralNPC_Neutral", "GeneralNPC_Neutral", 0, 0) && !s2nmc::id_search("GeneralNPC_Neutral", "GeneralNPC_Neutral", 4, 5), "pidchk: a shared template SID does not find 'the same NPC' (uid 2591's body given to vendor 3054)");
    CHECK(s2nmc::id_search("GeneralNPC_Neutral", "GeneralNPC_Neutral", 5, 5) && s2nmc::id_search("Sidorovic", "Sidorovic", 0, 0) && s2nmc::id_search("", "x", 4, 4), "pidchk: a checked prototype or a personal SID still finds him");
    CHECK(s2nmc::id_same("GeneralNPC_Neutral", "GeneralNPC_Neutral", 0, 0), "pidchk: a pair already made by uid keeps its generic SID check");
    CHECK(s2nmc::id_other("", "kit_0", 4, 5) && s2nmc::id_same("", "x", 4, 4), "pidchk: without a SID on one side the prototype id decides");
    const std::string row = "863,0,2147450871,443581,654400,-3109,90,0,0,512,100,0000abcd,0,0,0,0,0,0,0,0,GeneralNPC";
    CHECK(s2nmc::nsid_field(row + ",NSidorovic") == "Sidorovic", "pidchk: the N field after the 21 fixed fields");
    CHECK(s2nmc::nsid_field(row + ",1A9159704726B34CDB0BA4B757997F4E,Nkit_0") == "kit_0", "pidchk: the N field after the quest guid");
    CHECK(s2nmc::nsid_field(row).empty() && s2nmc::qg_field(row + ",NSidorovic").empty(), "pidchk: no N field = unknown, and the N field is never read as a quest guid");
    CHECK(!s2nmc::qg_other_row(true, 863, 863) && s2nmc::qg_other_row(true, 1088, 863) && !s2nmc::qg_other_row(false, 0, 863), "pidchk: the row's own quest guid does not hide its NPC from the search");
    CHECK(!s2nmc::seat_hold_from(0) && !s2nmc::seat_hold_from(3) && !s2nmc::seat_hold_from(6) && !s2nmc::seat_hold_from(-1),
          "vendsync: none / falling / custom (cover, scenes) / unreadable are never replaced");
    // natvendsync 8: the host's Sidorovich sits in a contextual action (AnimBP bSitting + bIsInContextualAction, live 2026-12-09); the
    // row carries kSeat and the guest writes the sit flags on its copy (without them its leg IK lifted the hips 73 cm).
    CHECK(s2nmc::host_seated(true, true), "vendseat: sitting in a contextual action (Sidorovich at his desk) is seated");
    CHECK(!s2nmc::host_seated(true, false) && !s2nmc::host_seated(false, true) && !s2nmc::host_seated(false, false),
          "vendseat: a sit without the contextual action, a standing contextual action and an idle body are not seated");
    CHECK(s2nmc::kSdCtx == 0x08 && s2nmc::kSdNoLegIk == 0x0a && s2nmc::kSdSit == 0x15, "vendseat: StateData offsets read live from the struct");
    CHECK(s2nmc::seat_write(true, true, true, false, false, false) == 1, "vendseat: a kSeat row on a following copy writes the sit flags");
    CHECK(s2nmc::seat_write(true, true, true, false, true, true) == 0, "vendseat: already set: nothing to do");
    CHECK(s2nmc::seat_write(true, true, true, false, false, true) == 1, "vendseat: the game cleared them (after a dialog): written again");
    CHECK(s2nmc::seat_write(true, true, true, true, false, false) == 0 && s2nmc::seat_write(false, true, true, true, true, true) == 0,
          "vendseat: while the local player talks / trades the game owns the body: neither set nor cleared");
    CHECK(s2nmc::seat_write(false, true, true, false, true, true) == -1, "vendseat: the host's vendor stood up: the flags we set are cleared");
    CHECK(s2nmc::seat_write(false, true, true, false, true, false) == 0, "vendseat: a sit the game set itself on the copy is left alone");
    CHECK(s2nmc::seat_write(true, false, true, false, false, false) == 0 && s2nmc::seat_write(true, false, true, false, true, true) == -1,
          "vendseat: natvendsync without bit 8 writes nothing, and turning it off live clears what was written");
    CHECK(s2nmc::seat_write(true, true, false, false, false, false) == 0 && s2nmc::seat_write(true, true, false, false, true, true) == -1,
          "vendseat: a soft (not following) vendor gets nothing, and a copy that stops following is cleared");
    {
        // kSeat must not collide with any other bit of the host NPC row flags
        const uint32_t used = 1u | 2u | 4u | 8u | 16u | 32u | 64u | 128u | 256u | 512u | 1024u | (7u << 11) | (0xFu << 16) | (1u << 20) | (1u << 21) |
                              (1u << 22) | (1u << 23) | (0xFu << 24) | (1u << 28);
        CHECK((s2nmc::kSeat & used) == 0 && s2nmc::kSeat == (1u << 14), "vendseat: kSeat is the free row-flag bit 14");
    }
    // natvendsync 8 clear grace: the host's bSitting dips ~2.3 s a few times a minute (live 17:29)
    CHECK(s2nmc::seat_write(false, true, true, false, true, true, 2.3) == 0, "vendseat: a 2.3 s dip of the host's sit does not clear the copy");
    CHECK(s2nmc::seat_write(false, true, true, false, true, true, 5.0) == -1, "vendseat: 5 s without kSeat (a real stand-up) clears it");
    CHECK(s2nmc::seat_write(false, true, false, false, true, true, 0.1) == -1 && s2nmc::seat_write(false, false, true, false, true, true, 0.1) == -1,
          "vendseat: a copy that stops following, or bit 8 turned off, is cleared at once");
    CHECK(s2nmc::vend_spawn_npc(true, true, true, 0) && s2nmc::vend_spawn_npc(true, true, true, 1), "vendnpc: a vendor copy with no local body spawns from the host NPC SID (#124), two tries");
    CHECK(!s2nmc::vend_spawn_npc(true, true, true, 2), "vendnpc: after two tries the old Nola_NpcCopy, so a SID that never spawns still gets a copy");
    CHECK(!s2nmc::vend_spawn_npc(true, false, true, 0) && !s2nmc::vend_spawn_npc(true, true, false, 0) && !s2nmc::vend_spawn_npc(false, true, true, 0), "vendnpc: not a vendor row, no NPC SID, or natvendnpc=0: Nola_NpcCopy as before");
    CHECK(s2nmc::vend_seated(true, true, 99) && s2nmc::vend_seated(true, false, 2.3), "vendseat: seated now, or through a 2.3 s dip, is never let go");
    CHECK(!s2nmc::vend_seated(true, false, 5.0) && !s2nmc::vend_seated(false, true, 0), "vendseat: stood up 5 s, or bit 8 off: let go as before");
    // natvendsync take-back grace: GetInteractedActor blinks to null for one tick every ~4 s while the player looks at the vendor
    CHECK(s2nmc::vend_hand_db(true, false, true, 0.1) == 0, "vendgrace: a one-tick aim drop does not take the body back");
    CHECK(s2nmc::vend_hand_db(true, false, true, 0.49) == 0 && s2nmc::vend_hand_db(true, false, true, 0.5) == -1,
          "vendgrace: looked away 0.5 s in a row: taken back");
    CHECK(s2nmc::vend_hand_db(true, true, false, 99) == 1, "vendgrace: aiming / talking still lets the body go at once");
    CHECK(s2nmc::vend_hand_db(false, false, true, 0.0) == -1, "vendgrace: a vendor that turns soft is taken back at once");
    CHECK(s2nmc::vend_hand_db(true, true, true, 0.0) == 0 && s2nmc::vend_hand_db(true, false, false, 0.0) == 0, "vendgrace: no change when the state matches");
    // #62 natvendanc: Khors' local emission AI walked him off the still host spot during the upgrade dialog
    CHECK(s2nmc::vend_anchor(true, true, true, false, 450, false) == 1, "vendanc: local-AI vendor 4.5 m off a still host spot is anchored");
    CHECK(s2nmc::vend_anchor(true, true, true, false, 200, false) == 0, "vendanc: 2 m of local idle drift is left alone");
    CHECK(s2nmc::vend_anchor(true, true, true, true, 900, false) == 0, "vendanc: the host's vendor walks: no anchor");
    CHECK(s2nmc::vend_anchor(true, true, false, false, 900, false) == 0, "vendanc: a following vendor not in a dialog is kin-driven: no anchor");
    CHECK(s2nmc::vend_anchor(true, false, true, false, 900, false) == 0, "vendanc: not a vendor row: no anchor");
    CHECK(s2nmc::vend_anchor(false, true, true, false, 900, false) == 0 && s2nmc::vend_anchor(false, true, true, false, 0, true) == -1,
          "vendanc: flag off: never anchors, a held body is released");
    CHECK(s2nmc::vend_anchor(true, true, true, false, 50, true) == 0, "vendanc: held at the spot: keep");
    CHECK(s2nmc::vend_anchor(true, true, true, false, 400, true) == 2, "vendanc: held but walked off again: snap back");
    CHECK(s2nmc::vend_anchor(true, true, true, true, 0, true) == -1, "vendanc: the host's vendor moves: released");
    CHECK(s2nmc::vend_anchor(true, true, false, false, 0, true) == -1, "vendanc: the dialog closed (body is the copy's again): released");
    // #74 natfoe: host marks hostile engaged NPCs; the guest registers them in its player's observer list and turns the relation
    CHECK(s2nmc::foe_host(true, true, true) && !s2nmc::foe_host(true, false, true) && !s2nmc::foe_host(true, true, false) && !s2nmc::foe_host(false, true, true),
          "natfoe host: only an alive NPC in threat that focuses a player is kFoe");
    CHECK((s2nmc::kFoe & (s2nmc::kSeat | s2nmab::kMut | s2nmab::kMon | s2nmab::kInvOk | s2nmab::kInv | s2nmab::kCurOk | s2nmab::kCurQ | (1u << 23) | (7u << 11) | 0xFFFu | s2nmc::kZKd)) == 0,
          "natfoe: kFoe bit is free in the row flags");
    CHECK(s2nmc::foe_rel(3, true) == -1000 && s2nmc::foe_rel(3, false) == 0 && s2nmc::foe_rel(1, true) == 0, "natfoe: enemy relation only with bit 2 while kFoe");
    CHECK(s2nmc::foe_obs(3, true, false, 99, 0) == 1, "natfoe: first kFoe row adds the copy to the observer list");
    CHECK(s2nmc::foe_obs(3, true, true, 0.2, 0) == 0 && s2nmc::foe_obs(3, true, true, 0.5, 0) == 1, "natfoe: refreshed every 0.5 s while kFoe holds");
    CHECK(s2nmc::foe_obs(3, false, true, 9, 1.0) == 0 && s2nmc::foe_obs(3, false, true, 9, 3.0) == -1, "natfoe: removed 3 s after the host drops kFoe");
    CHECK(s2nmc::foe_obs(2, true, true, 9, 0) == -1 && s2nmc::foe_obs(2, true, false, 9, 0) == 0, "natfoe: bit 1 off: never listed, a listed copy is removed");
    CHECK(s2nmc::foe_pid_ok(0) && s2nmc::foe_pid_ok(1810) && !s2nmc::foe_pid_ok(s2nmc::kNoPid), "natfoe: the local player uid 0 is a valid relation target (only 0xFFFFFFFF = no player)");
    CHECK(s2nmc::foe_rel_value(s2nmc::foe_rel(7, true), 1000) == -1000 && s2nmc::foe_rel_value(s2nmc::foe_rel(7, false), 1000) == 1000 &&
              s2nmc::foe_rel_value(0, -1000) == -1000,
          "natfoe: enemy while kFoe, then the relation read before the first write comes back");
    CHECK(s2nmc::foe_probe_now(7, false, false) && !s2nmc::foe_probe_now(7, true, false) && !s2nmc::foe_probe_now(7, false, true) && !s2nmc::foe_probe_now(3, false, false),
          "natfoe bit 4: one HUD probe per listing, on the first refresh");
    CHECK(s2nmc::foe_hud_force(15, false, true, true, true) && !s2nmc::foe_hud_force(7, false, true, true, true),
          "natfoe bit 8: the HUD collector's 'not hostile' becomes hostile for a listed copy vs the local player");
    CHECK(!s2nmc::foe_hud_force(15, false, false, true, true) && !s2nmc::foe_hud_force(15, false, true, false, true) &&
              !s2nmc::foe_hud_force(15, false, true, true, false) && !s2nmc::foe_hud_force(15, true, true, true, true),
          "natfoe bit 8: other call sites (AI targeting), other targets, unlisted observers and a game 'yes' keep the game's answer");
    {
        // bit 16: a listing held 120 s with a refresh every kFoeEvery stays inside the collector's first-seen and last-seen windows
        bool ok = true;
        double lastWrite = 0;
        for (double t = 0; t <= 120; t += 0.05)
        {
            if (s2nmc::foe_obs(31, true, true, t - lastWrite, 0) == 1) lastWrite = t;
            ok = ok && t - lastWrite <= s2nmc::kObsFirstWin && t - lastWrite <= s2nmc::kObsLastWin;
        }
        CHECK(ok && s2nmc::kFoeEvery < s2nmc::kObsLastWin, "natfoe bit 16: the 0.5 s refresh keeps a listed copy fresh for the whole kFoe");
        CHECK(s2nmc::foe_obs(31, false, true, 0.1, 2.9) == 0 && s2nmc::foe_obs(31, false, true, 0.1, 3.0) == -1, "natfoe bit 16: still leaves 3 s after kFoe ends");
    }
    // #129 natshield: host shield actor -> kShield; guest spawns / destroys the shield on the copy
    CHECK((s2nmc::kShield & (s2nmc::kFoe | s2nmc::kZKd | s2nmab::kCurOk | s2nmab::kCurQ | s2nmab::kInv | (1u << 23))) == 0, "natshield: kShield bit is free");
    {
        // the row prints fl with %u and the guest reads it with %u: bit 31 survives the round trip
        char rb[32]; unsigned back = 0;
        snprintf(rb, sizeof rb, "%u", (unsigned)(s2nmc::kShield | s2nmc::kFoe | s2nmc::kZKd | 1u));
        CHECK(sscanf_s(rb, "%u", &back) == 1 && back == (s2nmc::kShield | s2nmc::kFoe | s2nmc::kZKd | 1u), "natshield: bits 29-31 survive the %u row round trip");
    }
    CHECK(s2nmc::shield_edge(true, true, false, 0) == 1 && s2nmc::shield_edge(true, true, true, 0) == 0, "natshield: rising edge spawns once");
    CHECK(s2nmc::shield_edge(true, false, true, 0.5) == 0 && s2nmc::shield_edge(true, false, true, 1.0) == -1, "natshield: falling edge after 1 s removes");
    CHECK(s2nmc::shield_edge(false, true, true, 0) == -1 && s2nmc::shield_edge(false, true, false, 0) == 0, "natshield: flag off removes and never spawns");
    {
        // #74 crash guard: replay tear_first's walk over kTearOrder against a model of the observer list and the copy's slot; the
        // HUD reads every listed slot's AI chain, so at the moment the body is freed the copy must already be out of the list.
        using s2nmc::Tear;
        CHECK(s2nmc::tear_pos(Tear::ListOut) == 0 && s2nmc::tear_pos(Tear::ListOut) < s2nmc::tear_pos(Tear::ShieldOff) &&
              s2nmc::tear_pos(Tear::ShieldOff) < s2nmc::tear_pos(Tear::BodyFree), "natfoe: list entry leaves before the shield and the body");
        std::vector<int> listed = {7, 42}, freed;
        bool unsafe = false, shield = true;
        auto hud = [&] { for (int u : listed) for (int f : freed) if (u == f) unsafe = true; };
        for (auto t : s2nmc::kTearOrder)
        {
            if (t == Tear::ListOut) listed.erase(std::remove(listed.begin(), listed.end(), 42), listed.end());
            else if (t == Tear::ShieldOff) shield = false;
            else if (t == Tear::BodyFree) freed.push_back(42);
            hud();
        }
        CHECK(!unsafe && !shield && listed == std::vector<int>{7}, "natfoe: a HUD read after every teardown step never meets a freed listed slot");
        CHECK(!s2nmc::foe_add_ok(8) && !s2nmc::foe_add_ok(2) && !s2nmc::foe_add_ok(9) && s2nmc::foe_add_ok(0), "natfoe: add only when the slot AI chain answers");
        CHECK(s2nmc::foe_keep(true, true, 0) && !s2nmc::foe_keep(true, true, 8) && !s2nmc::foe_keep(true, false, 0) && !s2nmc::foe_keep(false, true, 0),
              "natfoe: sweep drops a listed copy that is not LIVE, has no body or lost its AI chain");
    }
    {
        // #129 natbrfx: Burer disarm / push / thrown object on a joiner
        using namespace s2nmc;
        CHECK(bx_kind(0x36) == kBxDisarm && bx_kind(0x33) == kBxKnock && bx_kind(0x34) == kBxKnock && bx_kind(0x35) == kBxKnock &&
              bx_kind(0x1F) == 0 && bx_kind(0x1B) == 0 && bx_kind(0x37) == 0, "natbrfx: DragWeapon = disarm, KnockDown* = push, damage / speed effects are not events");
        CHECK(bx_send(7, kBxDisarm, 1234, 77, 9) && bx_send(7, kBxKnock, 1234, 77, 9), "natbrfx host: an NPC's disarm / knockdown on a joiner is sent");
        CHECK(!bx_send(7, kBxDisarm, 0xFFFFFFFEu, 77, 9) && !bx_send(7, kBxKnock, 77, 77, 9), "natbrfx host: no source, or the host player itself, is not sent");
        CHECK(!bx_send(6, kBxDisarm, 1234, 77, 9) && !bx_send(5, kBxKnock, 1234, 77, 9) && !bx_send(0, kBxKnock, 1234, 77, 9), "natbrfx host: each kind has its own flag bit");
        CHECK(!bx_send(7, kBxKnock, 1234, 77, 0.2) && bx_send(7, kBxKnock, 1234, 77, 0.5), "natbrfx host: one event per kind per 0.5 s");
        CHECK(!bx_send(7, 0, 1234, 77, 9), "natbrfx host: other effect types are never sent");
        CHECK(bx_apply(7, kBxDisarm, true, true, false, true) == kBxDisarm && bx_apply(7, kBxKnock, true, true, false, false) == kBxKnock,
              "natbrfx joiner: disarm with a weapon in hand, knockdown always");
        CHECK(bx_apply(7, kBxDisarm, true, true, false, false) == 0, "natbrfx joiner: no weapon in hand, no disarm (like the game's case 0x36)");
        CHECK(bx_apply(7, kBxKnock, false, true, false, true) == 0 && bx_apply(7, kBxKnock, true, false, false, true) == 0 &&
              bx_apply(7, kBxKnock, true, true, true, true) == 0, "natbrfx joiner: never when dead, gated (cutscene / downed) or spawn-protected");
        CHECK(bx_apply(5, kBxKnock, true, true, false, true) == 0 && bx_apply(6, kBxDisarm, true, true, false, true) == 0, "natbrfx joiner: flag bits honoured");
        CHECK(bx_pup_fwd(7, true, true) && !bx_pup_fwd(7, true, false) && !bx_pup_fwd(7, false, true) && !bx_pup_fwd(3, true, true),
              "natbrfx: only a Burer's hit on the puppet is forwarded, with bit 4");
        // the joiner applies a host event once although every snapshot repeats it for kBxKeepMs
        std::unordered_set<int> seen; int applied = 0;
        for (int snap = 0; snap < 30; ++snap) { int seq = 41; if (snap * 50 <= kBxKeepMs && seen.insert(seq).second) ++applied; }
        CHECK(applied == 1 && kBxKeepMs >= 1000, "natbrfx: a repeated seq is applied once");
    }
    // natdmg host capture: friendly fire. A hit on a joiner's puppet by a friendly NPC carries that NPC's id like any attacker and is
    // forwarded (no friend/foe check); only no-attacker, the host player itself, bleeding and an idle view are dropped.
    const uint32_t hostPl = 0x101, friendly = 0x92f, hostile = 0x92e;
    CHECK(s2nmc::dd_keep(friendly, hostPl, 0, 0, 10) == s2nmc::kDdKeep, "natdmg: a friendly NPC's bullet on the joiner is forwarded");
    CHECK(s2nmc::dd_keep(hostile, hostPl, 0, 0, 10) == s2nmc::kDdKeep, "natdmg: a hostile's bullet is forwarded the same way");
    CHECK(s2nmc::dd_keep(0x8000000u, hostPl, 0, 0, 10) == s2nmc::kDdNoAtk && s2nmc::dd_keep(0xFFFFFFFFu, hostPl, 0, 0, 10) == s2nmc::kDdNoAtk,
          "natdmg: no attacker (fall, anomaly without an owner) is dropped");
    CHECK(s2nmc::dd_keep(hostPl, hostPl, 0, 0, 10) == s2nmc::kDdHost, "natdmg: the host player's own hit is dropped (its own route)");
    CHECK(s2nmc::dd_keep(friendly, hostPl, 10, 0, 10) == s2nmc::kDdBleed && s2nmc::dd_keep(friendly, hostPl, 0, 19, 10) == s2nmc::kDdBleed,
          "natdmg: bleeding (type 10 / source 19) is dropped");
    CHECK(s2nmc::dd_keep(friendly, hostPl, 0, 0, 501) == s2nmc::kDdIdle && s2nmc::dd_keep(friendly, hostPl, 0, 0, 500) == s2nmc::kDdKeep,
          "natdmg: a view not sent to for more than 500 ms is dropped, 500 ms is still kept");
}

static void t_talkkeep()
{
    // #32: a copy under a NOLA move order answered the guest's press with its Busy line, never the dialog (Hamster).
    CHECK(s2nmc::talk_keep(true, false, 0), "talk: a calm human copy with the byte at 0 gets it back to 1");
    CHECK(!s2nmc::talk_keep(true, false, 1), "talk: a byte already at 1 is not written again");
    CHECK(!s2nmc::talk_keep(true, true, 0), "talk: a copy that fights on the host stays busy");
    CHECK(!s2nmc::talk_keep(false, false, 0), "talk: a mutant copy is left alone");
    CHECK(!s2nmc::talk_keep(true, false, -1), "talk: an unreadable AI state is not written");
}

namespace clsbind
{
    using s2nmc::RowNpc;
    struct Row { bool mut; std::string sid; std::string nm; };
    struct Ent { bool had = false; bool mut = false; std::string sid, nm; int body = -1; int fresh = 0; int gen = 0; };
    const int kHuman = 0, kTushkan = 1, kDog = 2;
    int cls_by_sid(bool mut, const std::string& sid)
    {
        if (sid.empty()) return mut ? -1 : kHuman;
        if (sid == "GeneralNPC_Bandit_Stormtrooper") return kHuman;
        if (sid == "Tushkan") return kTushkan;
        if (sid == "Blinddog") return kDog;
        return -1;
    }
    bool feed(Ent& e, const Row& r, bool on, int snap)
    {
        RowNpc rn = s2nmc::row_npc(on, e.had, e.gen == snap, e.mut, e.sid, r.mut, r.sid);
        if (rn == RowNpc::twice) return false;
        if (rn == RowNpc::other) { e = Ent{}; e.fresh = 1; }
        e.had = true; e.mut = r.mut; e.sid = r.sid; e.nm = r.nm; e.gen = snap;
        return true;
    }
    bool adopt(Ent& e, int localCls, bool on)
    {
        if (s2nmc::cls_other(on, cls_by_sid(e.mut, e.sid), localCls)) return false;
        e.body = localCls;
        return true;
    }
}

namespace uidnm
{
    // Model of the client entry map of i94: key = uid, or nm_key(nm) for a row without uid / an actor split off its uid.
    struct HRow { int32_t uid; std::string nm; bool alive; };
    struct Ent { std::string nm; bool alive = false; int gen = 0; int copies = 1; };
    struct Cli
    {
        std::unordered_map<int32_t, Ent> E;
        int gen = 0, splits = 0, routes = 0;
        void feed(const std::vector<HRow>& host, bool on)
        {
            ++gen;
            std::vector<s2nmc::UidRowIn> in;
            for (const HRow& r : host) in.push_back({r.uid, std::stoll(r.nm), r.alive, true});
            std::vector<HRow> rows = host;
            if (on) for (size_t i : s2nmc::uid_dups(in)) rows[i].uid = 0;
            for (const HRow& r : rows)
            {
                int32_t key = r.uid ? r.uid : s2nmc::nm_key(r.nm);
                if (r.uid)
                {
                    auto cur = E.find(key);
                    bool has = cur != E.end();
                    s2nmc::UidRow ur = s2nmc::uid_row(on, has ? cur->second.nm : std::string(), r.nm, has && cur->second.gen == gen, has && !cur->second.alive, !r.alive, E.count(s2nmc::nm_key(r.nm)) > 0);
                    if (ur == s2nmc::UidRow::split) { Ent o = cur->second; E.erase(cur); E.emplace(s2nmc::nm_key(o.nm), o); ++splits; }
                    else if (ur == s2nmc::UidRow::route) { key = s2nmc::nm_key(r.nm); ++routes; }
                }
                Ent& e = E[key];
                e.nm = r.nm; e.alive = r.alive; e.gen = gen;
            }
        }
        const Ent* by_nm(const std::string& nm) const
        {
            const Ent* f = nullptr;
            int n = 0;
            for (auto& [k, e] : E) if (e.nm == nm) { f = &e; ++n; }
            return n == 1 ? f : nullptr;
        }
    };
}

static void t_uidnm()
{
    using namespace uidnm;
    using s2nmc::UidRow;
    CHECK(s2nmc::uid_row(true, "", "2147360116", false, false, false, false) == UidRow::keep, "uidnm: first row of a uid keeps the uid key");
    CHECK(s2nmc::uid_row(true, "2147360116", "2147360116", true, false, false, false) == UidRow::keep, "uidnm: same actor keeps the uid key");
    CHECK(s2nmc::uid_row(true, "2147360116", "2147353507", false, true, false, false) == UidRow::split, "uidnm: a dead entry whose uid comes back on another actor splits");
    CHECK(s2nmc::uid_row(true, "2147360116", "2147353507", false, false, true, false) == UidRow::split, "uidnm: a dead row on another actor splits");
    CHECK(s2nmc::uid_row(true, "2147360116", "2147353507", false, false, false, false) == UidRow::keep, "uidnm: alive to alive on another actor stays one entry (old rename)");
    CHECK(s2nmc::uid_row(true, "2147360116", "2147353507", true, false, false, false) == UidRow::route, "uidnm: two actors in one snapshot: the second gets its own entry");
    CHECK(s2nmc::uid_row(true, "2147360116", "2147353507", false, false, false, true) == UidRow::route, "uidnm: an actor that already has a name entry goes there");
    CHECK(s2nmc::uid_row(false, "2147360116", "2147353507", false, true, false, false) == UidRow::keep, "uidnm: natclsbind 0 keeps the old uid-only key");
    CHECK(s2nmc::uid_row(true, "2147360116", "0", false, true, false, false) == UidRow::keep, "uidnm: a row without a name number cannot be split");
    CHECK(s2nmc::nm_key("2147360116") == -2147360116, "uidnm: nm_key = minus the name number");
    CHECK(s2nmc::rec_uid0("3261,0,2147360116,1,2,3") == "0,0,2147360116,1,2,3", "uidnm: rec_uid0 zeroes only the uid field");
    {
        std::vector<s2nmc::UidRowIn> v = {{3261, 2147464177, false, true}, {3261, 2147416072, true, true}, {7, 1, true, true}, {3261, 2147415971, true, true}, {0, 5, true, true}};
        std::vector<size_t> d = s2nmc::uid_dups(v);
        CHECK(d.size() == 2 && d[0] == 0 && d[1] == 1, "uidnm: host keeps the uid on the alive actor with the smallest name number, the rest go out with uid 0");
        std::swap(v[1], v[3]);
        d = s2nmc::uid_dups(v);
        CHECK(d.size() == 2 && d[0] == 0 && d[1] == 3, "uidnm: host pick does not depend on the row order");
    }
    for (int on = 0; on < 2; ++on)
    {
        // Duga / Faust wave: A is shot dead, B spawns on the same uid while A is still listed as a corpse, then A leaves the list.
        Cli c;
        c.feed({{3261, "2147464177", true}}, on);
        c.feed({{3261, "2147464177", false}}, on);
        c.feed({{3261, "2147464177", false}, {3261, "2147416072", true}}, on);
        c.feed({{3261, "2147464177", false}, {3261, "2147416072", true}}, on);
        const Ent* a = c.by_nm("2147464177");
        const Ent* b = c.by_nm("2147416072");
        if (on)
        {
            CHECK(a && !a->alive && b && b->alive, "uidnm on: the corpse of A and the living B each have their own entry");
            CHECK(c.E.count(3261) && c.E[3261].nm == "2147416072", "uidnm on: the living B holds the uid (damage and kills by uid reach it)");
        }
        else CHECK(!(a && b), "uidnm off (red): A and B fight over one entry, one of them has no copy");
        c.feed({{3261, "2147416072", true}}, on);
        a = c.by_nm("2147464177");
        b = c.by_nm("2147416072");
        if (on) CHECK(a && !a->alive && b && b->alive, "uidnm on: A stays a corpse after it leaves the host list, B stays alive");
        // Sequential reuse (Eena07 log, uid 984): every new actor arrives dead on the reused uid, each one must keep a corpse.
        Cli s;
        s.feed({{984, "2147318671", false}}, on);
        s.feed({{984, "2147318599", false}}, on);
        s.feed({{984, "2147317366", false}}, on);
        int corpses = 0;
        for (auto& [k, e] : s.E) corpses += !e.alive;
        if (on) CHECK(corpses == 3, "uidnm on: three dead actors on one reused uid leave three corpses");
        else CHECK(corpses == 1, "uidnm off (red): three dead actors on one reused uid leave one corpse");
        // Old actor dead and out of the list, new one alive later (Eena07, uid 2911 / 1211): the new one must not drive the old corpse.
        Cli q;
        q.feed({{2911, "2147360116", true}}, on);
        q.feed({{2911, "2147360116", false}}, on);
        q.feed({{2911, "2147353507", true}}, on);
        a = q.by_nm("2147360116");
        b = q.by_nm("2147353507");
        if (on) CHECK(a && !a->alive && b && b->alive && q.E[2911].nm == "2147353507", "uidnm on: the old corpse stays, the new NPC gets the uid entry");
        else CHECK(!a, "uidnm off (red): the old corpse entry is taken over by the new NPC");
    }
}

static void t_clsbind()
{
    using namespace clsbind;
    const std::string hs = "GeneralNPC_Bandit_Stormtrooper";
    const Row tushkan{true, "Tushkan", "2147419757"}, human{false, hs, "2147231264"}, human2{false, hs, "2147200001"};
    const Row dog{true, "Blinddog", "2147254470"}, oldHuman{false, "", "2147231264"}, phantom{true, "", "2147300000"};

    CHECK(s2nmc::row_npc(true, false, false, false, "", true, "Tushkan") == RowNpc::same, "clsbind: the first row of a uid is never another NPC");
    CHECK(s2nmc::row_npc(true, true, false, true, "Tushkan", true, "Tushkan") == RowNpc::same, "clsbind: same class, same NPC");
    CHECK(s2nmc::row_npc(true, true, true, true, "Tushkan", true, "Tushkan") == RowNpc::same, "clsbind: same class twice in one snapshot is the old overwrite");
    CHECK(s2nmc::row_npc(true, true, false, true, "Tushkan", false, hs) == RowNpc::other, "clsbind: a mutant uid that comes back as a human is another NPC");
    CHECK(s2nmc::row_npc(true, true, false, false, hs, true, "Tushkan") == RowNpc::other, "clsbind: a human uid that comes back as a mutant is another NPC");
    CHECK(s2nmc::row_npc(true, true, false, true, "Tushkan", true, "Blinddog") == RowNpc::other, "clsbind: a mutant uid that comes back as another mutant class is another NPC");
    CHECK(s2nmc::row_npc(true, true, false, false, hs, false, "Korshunov") == RowNpc::other, "clsbind: a human uid that comes back as another human class is another NPC");
    CHECK(s2nmc::row_npc(true, true, true, true, "Tushkan", false, hs) == RowNpc::twice, "clsbind: two classes for one uid in the same snapshot: the second row is not applied");
    CHECK(s2nmc::row_npc(false, true, false, true, "Tushkan", false, hs) == RowNpc::same, "clsbind 0: old behaviour, the uid alone names the NPC");
    CHECK(s2nmc::row_npc(false, true, true, true, "Tushkan", false, hs) == RowNpc::same, "clsbind 0: old behaviour also inside one snapshot");

    CHECK(s2nmc::cls_other(true, kHuman, kTushkan), "clsbind: a human row does not take a rodent body");
    CHECK(s2nmc::cls_other(true, kTushkan, kHuman), "clsbind: a rodent row does not take a human body");
    CHECK(s2nmc::cls_other(true, kTushkan, kDog), "clsbind: a rodent row does not take a dog body");
    CHECK(s2nmc::cls_other(true, kHuman, -1), "clsbind: a body of no known class is not the row's class");
    CHECK(!s2nmc::cls_other(true, kTushkan, kTushkan), "clsbind: same class binds");
    CHECK(!s2nmc::cls_other(true, -1, kTushkan), "clsbind: a row with no known class is not checked (phantoms, old hosts)");
    CHECK(!s2nmc::cls_other(false, kHuman, kTushkan), "clsbind 0: old behaviour, any class binds");

    {
        Ent e;
        feed(e, tushkan, true, 1);
        CHECK(adopt(e, kTushkan, true) && e.body == kTushkan && e.fresh == 0, "clsbind: the rodent row takes the local rodent of the same uid");
        feed(e, tushkan, true, 2);
        CHECK(e.body == kTushkan && e.fresh == 0, "clsbind: later rows of the same NPC keep the body");
        CHECK(feed(e, human, true, 3) && e.fresh == 1 && e.body == -1 && e.nm == "2147231264" && !e.mut, "clsbind: uid 1316 reused by a human on the host: the rodent body is not kept for the human row");
        CHECK(!adopt(e, kTushkan, true) && e.body == -1, "clsbind: the local rodent that still has the uid is not adopted for the human row");
        CHECK(adopt(e, kHuman, true) && e.body == kHuman, "clsbind: a human body is taken for the human row");
        e.fresh = 0;
        feed(e, human2, true, 4);
        CHECK(e.body == kHuman && e.fresh == 0, "clsbind: the host rebuilt the actor of the same class (new name): the body stays");
    }
    {
        Ent e;
        feed(e, human, true, 1);
        CHECK(adopt(e, kHuman, true), "clsbind: human row, human body");
        CHECK(feed(e, dog, true, 2) && e.fresh == 1 && e.body == -1, "clsbind: a human uid reused by a dog starts fresh");
        CHECK(!adopt(e, kHuman, true), "clsbind: the stale local human is not adopted for the dog row");
    }
    {
        Ent e;
        feed(e, tushkan, true, 1);
        adopt(e, kTushkan, true);
        int resets = 0;
        for (int snap = 2; snap <= 21; ++snap)
        {
            feed(e, tushkan, true, snap);
            bool second = feed(e, human, true, snap);
            resets += e.fresh;
            CHECK(!second, "clsbind: snapshot %d: the second class of the uid in the same snapshot is not applied", snap);
        }
        CHECK(resets == 0 && e.body == kTushkan && e.mut, "clsbind: a host that lists one uid with two classes in every snapshot does not make the entry start over each time (%d)", resets);
        Ent f;
        feed(f, tushkan, false, 1);
        adopt(f, kTushkan, false);
        feed(f, tushkan, false, 2);
        CHECK(feed(f, human, false, 2) && f.fresh == 0 && f.body == kTushkan && !f.mut, "clsbind 0: old behaviour, the last row of the snapshot wins and the body stays");
    }
    {
        Ent e;
        feed(e, tushkan, false, 1);
        adopt(e, kTushkan, false);
        feed(e, human, false, 2);
        CHECK(e.fresh == 0 && e.body == kTushkan && !e.mut, "clsbind 0: old behaviour, the human row keeps the rodent body (the reported bug)");
        Ent f;
        feed(f, human, false, 1);
        CHECK(adopt(f, kTushkan, false) && f.body == kTushkan, "clsbind 0: old behaviour, a rodent with the same uid is adopted for a human row");
    }
    {
        Ent e;
        feed(e, oldHuman, true, 1);
        CHECK(adopt(e, kHuman, true), "clsbind: a human row with no sid is the base human class");
        feed(e, oldHuman, true, 2);
        CHECK(e.fresh == 0 && e.body == kHuman, "clsbind: rows with no sid stay the same NPC");
        Ent p;
        feed(p, phantom, true, 1);
        CHECK(adopt(p, kTushkan, true), "clsbind: a mutant row with no sid has no class to check");
    }
    {
        CHECK(s2nmc::pick_uid(true, 1316, true, kHuman, kTushkan) == 0, "clsbind: a local body with the same uid but another class is no uid match");
        CHECK(s2nmc::pick_uid(true, 1316, true, kHuman, kHuman) == 1316, "clsbind: same uid, same class is the uid match");
        CHECK(s2nmc::pick_uid(true, 1316, false, kHuman, -1) == 1316, "clsbind: no local body with the uid leaves the uid as it is");
        CHECK(s2nmc::pick_uid(true, 1316, true, -1, kTushkan) == 1316, "clsbind: a row with no known class keeps the uid match");
        CHECK(s2nmc::pick_uid(false, 1316, true, kHuman, kTushkan) == 1316, "clsbind 0: old behaviour, the uid match stands");

        const std::string Q = "BE942D4E0123456789ABCDEF00000002";
        int rodent = 1, questMan = 2;
        std::unordered_map<int32_t, int*> byUid = {{1316, &rodent}};
        std::unordered_map<std::string, int*> byQg = {{Q, &questMan}};
        std::unordered_map<int*, int32_t> uidOf = {{&rodent, 1316}, {&questMan, 2089}};
        std::unordered_map<int*, int> clsOf = {{&rodent, kTushkan}, {&questMan, kHuman}};
        std::unordered_set<int32_t> rows = {1316};
        auto uo = [&](int* p) { auto it = uidOf.find(p); return it == uidOf.end() ? 0 : it->second; };
        auto orow = [&](int32_t u) { return rows.count(u) > 0; };
        auto pick = [&](bool on, bool& vq) {
            auto it = byUid.find(1316);
            int* lb = it != byUid.end() ? it->second : nullptr;
            int32_t u = s2nmc::pick_uid(on, 1316, lb != nullptr, kHuman, lb ? clsOf[lb] : -1);
            return s2nmc::local_pick(u, Q, true, byUid, byQg, uo, orow, vq);
        };
        bool vq = false;
        CHECK(pick(true, vq) == &questMan && vq, "clsbind: human quest row, local rodent has the uid: the rodent is skipped and the local quest body is found by its quest guid");
        CHECK(pick(false, vq) == &rodent && !vq, "clsbind 0: old behaviour, the rodent with the same uid is the match");
        byQg[Q] = &rodent;
        CHECK(pick(true, vq) == nullptr && !vq, "clsbind: the skipped rodent is not found again by a quest guid, it holds the uid of this host row");
        byQg.clear();
        CHECK(pick(true, vq) == nullptr && !vq, "clsbind: no quest guid, the rodent is skipped and nothing is found");
    }
}

static void t_idxlive()
{
    const int kHuman = 0;
    const std::string Q = "BE942D4E0123456789ABCDEF00000003";
    int freed = 1, quest = 2, fresh = 3;
    std::unordered_set<int*> dead = {&freed};
    std::unordered_map<int32_t, int*> byUid = {{1125, &freed}};
    std::unordered_map<std::string, int*> byQg;
    std::unordered_map<int*, int32_t> uidOf = {{&freed, 1125}, {&quest, 4001}, {&fresh, 1125}};
    std::unordered_set<int32_t> rows = {1125};
    int deadReads = 0;
    auto uo = [&](int* p) { if (dead.count(p)) ++deadReads; auto it = uidOf.find(p); return it == uidOf.end() ? 0 : it->second; };
    auto orow = [&](int32_t u) { return rows.count(u) > 0; };
    auto cls = [&](int* p) { if (dead.count(p)) ++deadReads; return kHuman; };
    auto liveOn = [&](int* p) { return p && !dead.count(p); };
    auto liveOff = [](int*) { return true; };
    bool vq = true;
    int* lb = nullptr;

    int* r = s2nmc::local_find(true, 1125, kHuman, std::string(), true, byUid, byQg, uo, orow, cls, liveOn, vq, lb);
    CHECK(r == nullptr && lb == nullptr && !vq, "idxlive: the uid index still names a body destroyed since the last index pass (crash 20261114_133138, host uid 1125): no local body");
    CHECK(deadReads == 0, "idxlive: the destroyed body is never read (class, uid) - the crash read its ClassPrivate (%d reads)", deadReads);

    deadReads = 0;
    byQg[Q] = &quest;
    r = s2nmc::local_find(true, 1125, kHuman, Q, true, byUid, byQg, uo, orow, cls, liveOn, vq, lb);
    CHECK(r == &quest && vq && lb == nullptr && deadReads == 0, "idxlive: a destroyed uid entry falls through to the live quest guid body");

    dead.insert(&quest);
    deadReads = 0;
    r = s2nmc::local_find(true, 1125, kHuman, Q, true, byUid, byQg, uo, orow, cls, liveOn, vq, lb);
    CHECK(r == nullptr && !vq && deadReads == 0, "idxlive: a destroyed quest guid entry is no local body either and is not read");
    dead.erase(&quest);

    byUid[1125] = &fresh;
    deadReads = 0;
    r = s2nmc::local_find(true, 1125, kHuman, Q, true, byUid, byQg, uo, orow, cls, liveOn, vq, lb);
    CHECK(r == &fresh && lb == &fresh && !vq && deadReads == 0, "idxlive: a live body with the uid is still the match");

    byUid[1125] = &freed;
    deadReads = 0;
    r = s2nmc::local_find(true, 1125, kHuman, std::string(), true, byUid, byQg, uo, orow, cls, liveOff, vq, lb);
    CHECK(r == &freed && lb == &freed && deadReads > 0, "idxlive=0: old behaviour, the stale pointer is returned and read");
}

namespace clk
{
    struct Run { int frames = 0, held = 0, lateFrames = 0, lateHeld = 0, lost = 0; double ageGood = 0, ageLate = 0, delayGood = 0, ageMaxSettled = 0, ageAfterSilence = -1; };
    static double raw_at(double host)
    {
        if (host < 30.0) return 0.51;
        if (host < 90.0) return 2.55;
        return 0.51;
    }
    static Run run(bool rel, double (*raw)(double), double natlost, bool silence)
    {
        Run r;
        s2nmc::StampClock c;
        s2nmc::Playout p;
        double recv = -100, arr = -100, lastArr = -100;
        std::vector<std::pair<double, double>> ev;
        for (int i = 0; i < 1200; ++i)
        {
            double host = i * 0.1;
            if (silence && host >= 30.0 && host < 30.0 + 2.04) continue;
            ev.push_back({host + raw(host), raw(host)});
        }
        size_t k = 0;
        for (double now = 0.6; now < 121.0; now += 0.02)
        {
            while (k < ev.size() && ev[k].first <= now)
            {
                bool same = false;
                double age = s2nmc::stamp_age(c, rel, ev[k].second, ev[k].first, same);
                recv = ev[k].first - age;
                arr = ev[k].first;
                double d = s2nmc::playout_feed(p, recv, ev[k].first, 0.1, 0.4);
                double host = ev[k].first - ev[k].second;
                if (host > 20.0 && host < 29.0) { r.ageGood = age; r.delayGood = d; }
                if (host > 40.0 && host < 89.0) { r.ageLate = age; r.ageMaxSettled = std::max(r.ageMaxSettled, age); }
                if (host >= 30.0 + 2.04 && r.ageAfterSilence < 0) r.ageAfterSilence = age;
                lastArr = arr;
                ++k;
            }
            if (recv < -50) continue;
            double idle = s2nmc::row_idle(rel, now, recv, arr);
            bool gap = now - lastArr > 1.5;
            bool late = now > 30.0 + 2.04 + 2.55 + 0.2 && now < 90.0;
            ++r.frames;
            if (idle <= 1.5) ++r.held;
            if (late && !gap) { ++r.lateFrames; if (idle <= 1.5) ++r.lateHeld; }
            if (idle > natlost && !(now - lastArr > natlost)) ++r.lost;
        }
        return r;
    }
    static double raw_same(double host) { return 0.05 + 0.02 * (((int)(host * 10)) % 3); }
}

static void t_clock()
{
    clk::Run o = clk::run(false, clk::raw_at, 3.0, true);
    CHECK(o.ageGood > 0.5 && o.ageLate > 2.5, "natclock=0 (old): the stamp-to-arrival time of two PCs is taken as the age: %.2f s then %.2f s (guest log 2026-11-14: idade_real med=513 ms, then 2548 ms)", o.ageGood, o.ageLate);
    CHECK(o.lateFrames > 2000 && o.lateHeld == 0, "natclock=0 (old): while the stream is 2.55 s late no frame holds a copy (held %d of %d; guest log: natkin quadros=0 escritas=0)", o.lateHeld, o.lateFrames);
    CHECK(o.delayGood > 0.39, "natclock=0 (old): 0.51 s of stamp-to-arrival pins the render delay at the cap (%.0f ms; guest log: atraso=400 ms)", o.delayGood * 1000);

    clk::Run n = clk::run(true, clk::raw_at, 3.0, true);
    CHECK(n.ageGood < 0.05 && n.ageLate < 0.05, "natclock=1: the age is the time after the earliest recent arrival: %.3f s and %.3f s", n.ageGood, n.ageLate);
    CHECK(n.ageMaxSettled < 0.05, "natclock=1: 10 s after the stream became late the age is back under 50 ms (max %.3f s)", n.ageMaxSettled);
    CHECK(n.lateFrames > 2000 && n.lateHeld == n.lateFrames, "natclock=1: every frame of the late period holds the copies (held %d of %d)", n.lateHeld, n.lateFrames);
    CHECK(n.ageAfterSilence >= 0 && n.ageAfterSilence < 0.05 && o.ageAfterSilence > 2.5, "natclock=1: a silence as long as the 2 s window empties it, so the first snapshot after it already has a fresh age (%.3f s; old rule %.2f s)", n.ageAfterSilence, o.ageAfterSilence);
    CHECK(n.lost == 0, "natclock=1: no copy is let go as 'host stopped sending' while rows keep arriving (%d frames)", n.lost);
    CHECK(n.delayGood < 0.2, "natclock=1: with rows 100 ms apart the render delay follows the gap, not the clock difference (%.0f ms)", n.delayGood * 1000);
    CHECK(n.held < n.frames, "natclock=1: the real 2 s silence between the two periods still lets the copies go after 1.5 s (held %d of %d)", n.held, n.frames);

    clk::Run s = clk::run(true, clk::raw_same, 3.0, false);
    CHECK(s.ageGood >= 0.03 && s.ageGood <= 0.08 && s.held == s.frames, "natclock=1 on one PC: ages stay 30-80 ms and every frame holds (age %.3f s, held %d of %d)", s.ageGood, s.held, s.frames);

    s2nmc::StampClock c;
    bool same = false;
    double a0 = s2nmc::stamp_age(c, false, 1.2, 100.0, same);
    CHECK(same && a0 == 1.2, "natclock=0: a stamp 1.2 s behind this PC's clock is still read as a 1.2 s age (old rule kept)");
    s2nmc::StampClock c2;
    double a1 = s2nmc::stamp_age(c2, false, 7200.4, 100.0, same);
    CHECK(!same && a1 > 0.029 && a1 < 0.031, "natclock=0: clocks more than 3 s apart use the relative age as before (%.3f)", a1);
    CHECK(s2nmc::row_idle(false, 10.0, 7.4, 9.95) > 1.5 && s2nmc::row_idle(true, 10.0, 7.4, 9.95) < 0.1, "row_idle: old = since the stamped time, new = since the row arrived");
    CHECK(s2nmc::stamp_step(true, 2.55, 0.51) && !s2nmc::stamp_step(true, 0.55, 0.51) && !s2nmc::stamp_step(false, 2.55, 0.51) && s2nmc::stamp_step(true, 0.51, 1e9), "stamp_step: a change over 0.5 s is logged once, small drift is not");
}

static void t_lookmem()
{
    s2nmc::LookMem L;
    L.cap = 3;
    L.put(0, "x");
    L.put(5, "");
    CHECK(L.m.empty(), "LookMem: no hash or no look is not kept");
    for (uint32_t h = 1; h <= 3; ++h) L.put(h, "look" + std::to_string(h));
    L.put(2, "other");
    CHECK(L.get(2) && *L.get(2) == "look2" && !L.get(9), "LookMem: found by hash, the first one stays");
    L.put(4, "look4");
    CHECK(!L.get(1) && L.get(2) && L.get(3) && L.get(4) && L.m.size() == 3, "LookMem: the oldest leaves when full");
    for (uint32_t h = 5; h < 100; ++h) L.put(h, "l");
    CHECK(L.m.size() == 3 && L.ring.size() == 3, "LookMem: size stays at the cap");
    CHECK(s2nmc::look_resend(true, false) && s2nmc::look_resend(false, true) && !s2nmc::look_resend(true, true), "look_resend: entering the list or a new player sends it again");
}

int main()
{
    t_lookmem();
    t_clock();
    t_idxlive();
    t_playout();
    t_telewait();
    t_talkkeep();
    t_vendsync();
    t_clsbind();
    t_uidnm();
    t_deadpos();
    t_deadlive();
    t_deadnat();
    t_zfinal();
    t_dead_mutant_audio();
    t_corpse_restore();
    t_hotdead();
    t_deadkeep();
    t_deadall();
    t_far();
    t_cpscale();
    t_fd();
    t_fd_review();
    t_fdfull();
    t_qg();
    t_pick();
    t_hdr();
    t_vend();
    t_assemble();
    t_aggro();
    t_bandwidth();
    t_secat();
    t_covernear();
    std::printf("END ok=%d fail=%d\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
