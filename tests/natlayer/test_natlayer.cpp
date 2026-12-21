#include <Windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

static uint8_t* g_fake = nullptr;
static uint8_t g_fake_dd[16];

static HMODULE fake_module(const wchar_t* name)
{
    if (name) return ::GetModuleHandleW(name);
    return reinterpret_cast<HMODULE>(g_fake);
}

#define GetModuleHandleW fake_module
#include "../../src/s2n_nat.cpp"

// The nat layer tees its log lines into the session log (src/s2x_slog.cpp), which this test does not link.
namespace x0::slog
{
    void line(std::string_view) {}
}
#undef GetModuleHandleW

static int g_ndSent = 0;
static int g_ndApplied = 0;
static int g_moveCalls = 0;

extern "C" bool s2x_nd_send_ok() { return true; }
static bool g_ndSendOk[s2nmc::kViews] = {true, true, true, true};
extern "C" bool s2x_nd_send_ok_view(int v) { return v >= 0 && v < s2nmc::kViews ? g_ndSendOk[v] : false; }
extern "C" bool s2x_nd_apply_ok() { return true; }
extern "C" void s2x_nd_sent(double) { ++g_ndSent; }
extern "C" void s2x_nd_applied(double, double, double) { ++g_ndApplied; }
int s2n_moveto_native(uint32_t, double, double, double, int, float, int, int, int) { ++g_moveCalls; return 0; }
int s2n_moveto_native_rot(uint32_t, double, double, double, int, float, int, int, int, double) { ++g_moveCalls; return 0; }
int s2n_goal_snap(uint32_t, char* out, int n) { if (out && n > 0) out[0] = 0; return 0; }

static int g_fail = 0;
static int g_pass = 0;

static void expect(const char* name, bool ok, const char* extra = "")
{
    if (ok) ++g_pass;
    else ++g_fail;
    std::printf("%s %s %s\n", ok ? "PASS" : "FAIL", name, extra);
}

static const uint8_t kA[] = {0x3B, 0x05, 0x2F, 0x98, 0x3E, 0x09, 0x0F, 0x84, 0xA2, 0x07, 0x00, 0x00, 0x31, 0xC0};
static const uint8_t kB[] = {0x8B, 0x2D, 0x68, 0x96, 0x3E, 0x09, 0x66, 0x45, 0x0F, 0x57, 0xFF, 0x39, 0xEF, 0x74, 0x05, 0x66, 0x45, 0x0F, 0x28, 0xF8, 0xE8, 0x63,
                                     0x0D, 0x00, 0x00, 0x41, 0x8B};
static const uint8_t kC[] = {0x31, 0xC0, 0x39, 0xEF, 0x0F, 0x94, 0xC0, 0x31, 0xD2, 0x3B, 0x0D, 0x6B, 0x95, 0x3E, 0x09, 0x0F, 0x94, 0xC2, 0x0F,
                                     0x57, 0xC9, 0xF3, 0x41, 0x0F, 0x5A, 0x4C, 0x95, 0x58};

static bool make_fake_exe(bool good)
{
    g_fake = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0xA000000, MEM_RESERVE, PAGE_READWRITE));
    if (!g_fake) return false;
    if (!VirtualAlloc(g_fake + 0xadd000, 0x3000, MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return false;
    if (!VirtualAlloc(g_fake + 0x9ec7000, 0x1000, MEM_COMMIT, PAGE_READWRITE)) return false;
    if (good)
    {
        std::memcpy(g_fake + 0xadd90b, kA, sizeof kA);
        std::memcpy(g_fake + 0xaddad2, kB, sizeof kB);
        std::memcpy(g_fake + 0xaddbc6, kC, sizeof kC);
    }
    return true;
}

static void drop_fake_exe()
{
    if (g_fake) VirtualFree(g_fake, 0, MEM_RELEASE);
    g_fake = nullptr;
}

static void test_cfg_api()
{
    s2nat::cfg_mc(1);
    expect("cfg_mc 1 turns multi client on", s2nat::mc_on() == 1);
    s2nat::cfg_mc(7);
    expect("cfg_mc accepts only 1 as on", s2nat::mc_on() == 0);
    s2nat::natcb(0);
    expect("natcb writes the callback switch", C.natcb == 0);
    s2nat::natcb(1);
    expect("natcb back on", C.natcb == 1);
    uint8_t* had = g_ddBuild;
    g_ddBuild = nullptr;
    s2nat::cfg_dmg(1);
    expect("cfg_dmg stays off while the damage build is not detected", s2nat::nd_on() == 0);
    g_ddBuild = g_fake_dd;
    s2nat::cfg_dmg(1);
    expect("cfg_dmg on reads back through nd_on when the build is detected", s2nat::nd_on() == 1);
    s2nat::cfg_dmg(0);
    expect("cfg_dmg off reads back through nd_on", s2nat::nd_on() == 0);
    g_ddBuild = had;
}

static void test_feed()
{
    s2nat::feed_mode(false);
    s2nat::feed("dropped");
    expect("feed is ignored while feed mode is off", g_feedQ.empty());
    s2nat::feed_mode(true);
    s2nat::feed("frame");
    expect("feed stores text in feed mode", g_feedQ.size() == 1 && g_feedQ[0] == "frame");
    s2nat::feed_mode(true);
    expect("feed_mode on twice keeps the pending text", g_feedQ.size() == 1 && g_feedQ[0] == "frame");
    // every snapshot of a frame is kept, oldest first; more than 4 drops the oldest (w/npcspawn 534227b1)
    s2nat::feed("frame2");
    expect("a second snapshot in the same frame is queued behind the first", g_feedQ.size() == 2 && g_feedQ[0] == "frame" && g_feedQ[1] == "frame2");
    for (int i = 3; i <= 6; ++i) s2nat::feed("frame" + std::to_string(i));
    expect("the queue holds 4 snapshots at most and drops the oldest", g_feedQ.size() == 4 && g_feedQ[0] == "frame3" && g_feedQ[3] == "frame6");
    s2nat::feed_mode(false);
    expect("feed_mode off clears the pending text", g_feedQ.empty());
}

static void test_clown()
{
    s2nat::cl_own(0x1000, 1);
    expect("cl_own adds an address", g_clown.count(0x1000) == 1);
    s2nat::cl_own(0x1000, 0);
    expect("cl_own removes an address", g_clown.count(0x1000) == 0);
    s2nat::cl_own(0x2000, 1);
    s2nat::cl_own(0, 0);
    expect("cl_own address 0 off clears the set", g_clown.empty());
}

static void test_ag_bad_bytes()
{
    if (!make_fake_exe(false)) { expect("fake exe for bad bytes", false); return; }
    g_agTried = false;
    g_agD = nullptr;
    g_agState = "nao instalado";
    C.aggrop = 1;
    ag_install();
    expect("ag_install refuses an exe with other bytes", std::strcmp(g_agState, "bytes diferentes (exe novo?)") == 0, g_agState);
    expect("ag_install switches aggrop off on other bytes", C.aggrop == 0);
    expect("ag_install leaves the exe bytes untouched on other bytes", g_fake[0xadd90b] == 0);
    expect("ag_install marks that it tried", g_agTried);
    drop_fake_exe();
}

static void test_ag_good_bytes()
{
    if (!make_fake_exe(true)) { expect("fake exe for good bytes", false); return; }
    g_agTried = false;
    g_agD = nullptr;
    g_agState = "nao instalado";
    C.aggrop = 1;
    ag_install();
    expect("ag_install accepts the 3 known byte runs", std::strcmp(g_agState, "on") == 0, g_agState);
    expect("site A is a near jump", g_fake[0xadd90b] == 0xE9);
    expect("site B is a near jump", g_fake[0xaddad2] == 0xE9);
    expect("site C is a near jump", g_fake[0xaddbc6] == 0xE9);
    expect("site A padding is nop", g_fake[0xadd90b + 5] == 0x90 && g_fake[0xadd90b + 11] == 0x90);
    expect("site A keeps the bytes after the patch", g_fake[0xadd90b + 12] == kA[12] && g_fake[0xadd90b + 13] == kA[13]);
    int32_t ra = 0;
    std::memcpy(&ra, g_fake + 0xadd90b + 1, 4);
    uint8_t* toA = g_fake + 0xadd90b + 5 + ra;
    expect("site A jumps to the emitted stub a", g_agStub && toA == g_agStub);
    expect("stub a starts with cmp eax,[player id]", g_agStub && g_agStub[0] == 0x3B && g_agStub[1] == 0x05);
    expect("scorer data block sits at stub+0x800", g_agD == reinterpret_cast<AgData*>(g_agStub + 0x800));
    expect("scorer data starts off with no hits", g_agD && g_agD->hits == 0 && g_agD->on == 0);
    uint32_t ids[2] = {11, 22};
    ag_set(g_agD, ids, 2);
    expect("ag_set arms the scorer with the first id", g_agD->on == 1 && g_agD->tid == 11);
    expect("ag_set repeats ids when fewer than the slots", g_agD->tidx[0] == 22 && g_agD->tidx[1] == 11 && g_agD->tidx[2] == 11);
    ag_set(g_agD, nullptr, 0);
    expect("ag_set with no ids disarms the scorer", g_agD->on == 0 && g_agD->tid == 0xFFFFFFFFu);
    if (g_agStub) VirtualFree(g_agStub, 0, MEM_RELEASE);
    drop_fake_exe();
}

static void test_nd_multiview()
{
    if (!make_fake_exe(false)) { expect("fake exe for nd multiview", false); return; }
    auto* hadDet = g_ddDet;
    uint8_t* hadBuild = g_ddBuild;
    int hadNat = C.natdmg;
    int hadLog = g_ddLogN;
    dmg_clear_views(nullptr);
    for (int v = 0; v < s2nmc::kViews; ++v)
    {
        g_ndSendOk[v] = true;
        g_ddSeq[v] = 0;
    }
    g_ddDet = reinterpret_cast<PLH::x64Detour*>(1);
    g_ddBuild = g_fake_dd;
    C.natdmg = 1;
    for (int v = 0; v < s2nmc::kViews; ++v) dmg_host_str(wall_ms(), v);

    alignas(16) uint8_t raw0[0x80] = {};
    float dmg0 = 15.f;
    std::memcpy(raw0, &dmg0, sizeof dmg0);
    *reinterpret_cast<uint32_t*>(raw0 + 0x20) = 42u;
    raw0[0x78] = 6;
    raw0[0x79] = 2;

    alignas(16) uint8_t raw2[0x80] = {};
    float dmg2 = 27.f;
    std::memcpy(raw2, &dmg2, sizeof dmg2);
    *reinterpret_cast<uint32_t*>(raw2 + 0x20) = 43u;
    raw2[0x78] = 6;
    raw2[0x79] = 2;

    expect("nd dd_capture keeps an NPC hit on view 0", dd_capture(0, raw0));
    expect("nd dd_capture keeps an NPC hit on view 2", dd_capture(2, raw2));
    int64_t nowMs = wall_ms();
    std::string s0 = dmg_host_str(nowMs + 10, 0);
    std::string s1 = dmg_host_str(nowMs + 10, 1);
    std::string s2 = dmg_host_str(nowMs + 10, 2);
    std::string s3 = dmg_host_str(nowMs + 10, 3);
    expect("nd view 0 receives its own #ND payload", s0.rfind("#ND:", 0) == 0 && s0.find(",15,") != std::string::npos);
    expect("nd view 2 receives its own #ND payload", s2.rfind("#ND:", 0) == 0 && s2.find(",27,") != std::string::npos);
    expect("nd views 1 and 3 stay isolated and empty", s1.empty() && s3.empty());
    expect("nd out-of-range views return empty", dmg_host_str(nowMs + 10, -1).empty() && dmg_host_str(nowMs + 10, s2nmc::kViews).empty());

    dd_capture(1, raw0);
    g_ndSendOk[1] = false;
    expect("nd view 1 cleared when s2x_nd_send_ok_view(1) is false", dmg_host_str(nowMs + 10, 1).empty() && g_ddQ[1].empty());
    expect("nd view 0 and view 2 queues stay intact", !g_ddQ[0].empty() && !g_ddQ[2].empty());

    bool active[s2nmc::kViews] = {false, false, true, false};
    dmg_clear_views(active);
    expect("dmg_clear_views clears inactive view 0 and keeps active view 2", g_ddQ[0].empty() && !g_ddQ[2].empty());

    dmg_clear_views(nullptr);
    for (int v = 0; v < s2nmc::kViews; ++v)
    {
        g_ndSendOk[v] = true;
        g_ddSeq[v] = 0;
    }
    g_ddDet = hadDet;
    g_ddBuild = hadBuild;
    C.natdmg = hadNat;
    g_ddLogN = hadLog;
    drop_fake_exe();
}

static int g_trampN = 0;
static void fake_tramp(void*, void*, char) { ++g_trampN; }

static void nd_raw(uint8_t* raw, float dmg, uint32_t atk, uint8_t ty, uint8_t src)
{
    std::memset(raw, 0, 0x80);
    std::memcpy(raw, &dmg, sizeof dmg);
    *reinterpret_cast<uint32_t*>(raw + 0x20) = atk;
    raw[0x78] = ty;
    raw[0x79] = src;
}

static void test_nd_detour()
{
    if (!make_fake_exe(false)) { expect("fake exe for nd detour", false); return; }
    auto* hadDet = g_ddDet;
    uint8_t* hadBuild = g_ddBuild;
    uint64_t hadTramp = g_ddTramp;
    int hadNat = C.natdmg;
    int hadLog = g_ddLogN;
    *reinterpret_cast<uint32_t*>(g_fake + 0x9ec7140) = 7u;
    g_ddDet = reinterpret_cast<PLH::x64Detour*>(1);
    g_ddBuild = g_fake_dd;
    g_ddTramp = reinterpret_cast<uint64_t>(&fake_tramp);
    C.natdmg = 1;
    dmg_clear_views(nullptr);
    for (int v = 0; v < s2nmc::kViews; ++v)
    {
        g_ndSendOk[v] = true;
        g_ddSeq[v] = 0;
    }
    s2nat::nd_take();

    alignas(16) uint8_t ent1[0x40] = {};
    alignas(16) uint8_t ent3[0x40] = {};
    alignas(16) uint8_t other[0x40] = {};
    *reinterpret_cast<uint32_t*>(ent1 + 0x10) = 501u;
    *reinterpret_cast<uint32_t*>(ent3 + 0x10) = 503u;
    *reinterpret_cast<uint32_t*>(other + 0x10) = 600u;
    alignas(16) uint8_t act1[0x700] = {};
    alignas(16) uint8_t act3[0x700] = {};
    *reinterpret_cast<uintptr_t*>(act1 + 0x650) = reinterpret_cast<uintptr_t>(ent1);
    *reinterpret_cast<uintptr_t*>(act3 + 0x650) = reinterpret_cast<uintptr_t>(ent3);
    UObject* tg[s2nmc::kViews] = {nullptr, reinterpret_cast<UObject*>(act1), nullptr, reinterpret_cast<UObject*>(act3)};
    dmg_update_views(tg, nullptr, s2nmc::kViews);
    expect("nd target match: view 1 target entity maps to view 1", dd_tgt_view(reinterpret_cast<uintptr_t>(ent1)) == 1);
    expect("nd target match: view 3 target entity maps to view 3", dd_tgt_view(reinterpret_cast<uintptr_t>(ent3)) == 3);
    expect("nd target match: other entity maps to no view", dd_tgt_view(reinterpret_cast<uintptr_t>(other)) == -1);
    *reinterpret_cast<uint32_t*>(ent1 + 0x10) = 999u;
    expect("nd target match: a recycled entity (other id) maps to no view", dd_tgt_view(reinterpret_cast<uintptr_t>(ent1)) == -1);
    *reinterpret_cast<uint32_t*>(ent1 + 0x10) = 501u;

    alignas(16) uint8_t raw[0x80];
    auto hit = [&](uint8_t* e, float dmg, uint32_t atk, uint8_t ty, uint8_t src) {
        nd_raw(raw, dmg, atk, ty, src);
        int t0 = g_trampN;
        dd_detour(e, raw, 0);
        return g_trampN - t0;
    };

    expect("nd detour: NPC hit before the view sends #ND reaches the game", hit(ent1, 15.f, 42u, 6, 2) == 1 && g_ddQ[1].empty());
    dmg_host_str(wall_ms(), 1);
    dmg_host_str(wall_ms(), 3);
    expect("nd detour: NPC hit on view 1 is consumed and queued", hit(ent1, 15.f, 42u, 6, 2) == 0 && g_ddQ[1].size() == 1);
    expect("nd detour: hit with no attacker reaches the game", hit(ent1, 9.f, 0x8000001u, 6, 2) == 1 && g_ddQ[1].size() == 1);
    expect("nd detour: hit from the host player reaches the game", hit(ent1, 9.f, 7u, 6, 2) == 1 && g_ddQ[1].size() == 1);
    expect("nd detour: bleed tick (type 10) reaches the game", hit(ent1, 0.5f, 42u, 10, 2) == 1 && g_ddQ[1].size() == 1);
    expect("nd detour: bleed tick (source 19) reaches the game", hit(ent1, 0.5f, 42u, 6, 19) == 1 && g_ddQ[1].size() == 1);
    expect("nd detour: hit on a body that is no target reaches the game", hit(other, 20.f, 42u, 6, 2) == 1);
    expect("nd detour: NPC hit on view 3 goes to view 3 only", hit(ent3, 27.f, 43u, 6, 2) == 0 && g_ddQ[3].size() == 1 && g_ddQ[1].size() == 1);

    std::string s1 = dmg_host_str(wall_ms(), 1);
    expect("nd detour: view 1 #ND carries only the consumed hit", s1.rfind("#ND:", 0) == 0 && s1.find(",15,") != std::string::npos && s1.find(";") == std::string::npos, s1.c_str());
    std::vector<s2nat::NdHit> fl = s2nat::nd_take();
    expect("nd flinch: a sent hit is handed to the puppet reaction once", fl.size() == 1 && fl[0].view == 1 && fl[0].dmg == 15.f && fl[0].atk == 42u && fl[0].bone == "None");
    dmg_host_str(wall_ms(), 1);
    expect("nd flinch: resending the same hit does not react again", s2nat::nd_take().empty());

    g_ndSendOk[3] = false;
    expect("nd detour: view 3 queue cleared while it may not send", dmg_host_str(wall_ms(), 3).empty() && g_ddQ[3].empty());
    expect("nd detour: NPC hit while view 3 may not send reaches the game", hit(ent3, 27.f, 43u, 6, 2) == 1 && g_ddQ[3].empty());
    expect("nd flinch: a dropped hit does not react", s2nat::nd_take().empty());
    g_ndSendOk[3] = true;
    dmg_host_str(wall_ms(), 3);
    expect("nd detour: view 3 sends again once allowed", hit(ent3, 27.f, 43u, 6, 2) == 0 && g_ddQ[3].size() == 1);
    bool active[s2nmc::kViews] = {false, true, false, false};
    dmg_clear_views(active);
    expect("nd detour: NPC hit on an inactive view reaches the game", hit(ent3, 27.f, 43u, 6, 2) == 1 && g_ddQ[3].empty());
    C.natdmg = 0;
    expect("nd detour: natdmg 0 sends every target hit to the game", hit(ent1, 15.f, 42u, 6, 2) == 1);
    C.natdmg = 1;
    expect("nd dd_capture: out-of-range view keeps nothing", !dd_capture(-1, raw) && !dd_capture(s2nmc::kViews, raw));

    dmg_update_views(nullptr, nullptr, 0);
    dmg_clear_views(nullptr);
    s2nat::nd_take();
    for (int v = 0; v < s2nmc::kViews; ++v)
    {
        g_ndSendOk[v] = true;
        g_ddSeq[v] = 0;
    }
    g_ddDet = hadDet;
    g_ddBuild = hadBuild;
    g_ddTramp = hadTramp;
    C.natdmg = hadNat;
    g_ddLogN = hadLog;
    drop_fake_exe();
}

int main()
{
    test_cfg_api();
    test_feed();
    test_clown();
    test_ag_bad_bytes();
    test_ag_good_bytes();
    test_nd_multiview();
    test_nd_detour();
    std::printf("natlayer %d pass, %d fail\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
