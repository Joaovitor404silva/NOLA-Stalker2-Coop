// Rules of the ref-pose guard and of natspawnwait (src/s2m_refpose_logic.h). Inputs mirror the five client dumps.
#include "s2m_refpose_logic.h"
#include <cstdio>

static int g_fail = 0;
static void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}

int main()
{
    using rp::Act;
    rp::In dump; // face SMC from the dumps: mesh set, buffer null, leader weak set, slot object garbage
    dump.mesh = true; dump.empty = true; dump.lser = 0x1234; dump.slotOk = true; dump.slotSer = 0x1234; dump.slotDead = true;
    check(rp::decide(dump) == Act::realloc, "dump state (dead leader, empty buffer) reallocates instead of writing through null");

    rp::In gone = dump; gone.slotOk = false;
    check(rp::decide(gone) == Act::realloc, "leader slot empty (collected) reallocates");
    rp::In reused = dump; reused.slotDead = false; reused.slotSer = 0x9999;
    check(rp::decide(reused) == Act::realloc, "leader slot reused by another object reallocates");
    rp::In never = dump; never.lser = 0; never.slotOk = false;
    check(rp::decide(never) == Act::realloc, "no leader ever set but empty buffer reallocates");

    rp::In live = dump; live.slotDead = false;
    check(rp::decide(live) == Act::skip, "live leader with empty buffer skips the copy");

    rp::In ok = dump; ok.empty = false;
    check(rp::decide(ok) == Act::run, "allocated buffer runs stock");
    rp::In nomesh = dump; nomesh.mesh = false;
    check(rp::decide(nomesh) == Act::run, "no mesh runs stock (stock returns early)");

    check(!rp::actor_ready(0xc1), "dump actor byte 0xc1 has components not initialized");
    check(!rp::spawn_pending(0xc1), "dump actor byte 0xc1 is inside FinishSpawning (not pending)");
    check(rp::spawn_pending(0xc0) && rp::spawn_pending(0x00), "deferred actor (bit 0 clear) is pending: natnpc waits");
    check(!rp::spawn_pending(0xc9), "streamed-out live pawn (bit 1 cleared by EndPlay, bit 0 set) is not pending");
    check(rp::actor_ready(0xcb) && rp::actor_ready(0x4b), "live initialized humans 0xcb/0x4b are ready");

    std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "ALL PASS", g_fail);
    return g_fail ? 1 : 0;
}
