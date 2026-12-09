// Team mark (PR 113 review): armstyle.txt, the AS tag both ways, the 1 s check / rebuild gate, the redress signature.
#include "s2m_armband_logic.h"

#include <cstdio>

namespace arm = m01::arm;

static int fails = 0, passes = 0;
static void check(bool ok, const char* what)
{
    if (ok) ++passes;
    else
    {
        ++fails;
        std::printf("FAIL %s\n", what);
    }
}

static void t_saved()
{
    arm::Saved s = arm::parse_saved("", false);
    check(s.style == 0 && !s.seen, "saved: no file = yellow arm band, reminder not seen");
    s = arm::parse_saved("3\n", true);
    check(s.style == 3 && s.seen, "saved: old file (style only, written by Ctrl+F9) counts as seen");
    s = arm::parse_saved("5 0\n", true);
    check(s.style == 5 && !s.seen, "saved: style 5 not seen");
    s = arm::parse_saved("8 1\n", true);
    check(s.style == 8 && s.seen, "saved: no mark, seen");
    s = arm::parse_saved("42 1\n", true);
    check(s.style == 0 && s.seen, "saved: a style out of range falls back to 0");
    s = arm::parse_saved("junk", true);
    check(s.style == 0 && !s.seen, "saved: junk file = defaults");
    for (int st = 0; st < arm::kStyles; st++)
        for (int sn = 0; sn < 2; sn++)
        {
            arm::Saved a{st, sn != 0};
            arm::Saved b = arm::parse_saved(arm::format_saved(a), true);
            check(a.style == b.style && a.seen == b.seen, "saved: format/parse round trip");
        }
}

static void t_tag()
{
    check(arm::tag_out(true, 0) == "0" && arm::tag_out(true, 7) == "7", "tag out: own style sent");
    check(arm::tag_out(false, 0) == "8" && arm::tag_out(false, 5) == "8", "tag out: armband=0 sends an explicit no mark (8), never empty");
    check(arm::tag_out(true, 8) == "8", "tag out: style 8 is no mark");
    check(arm::tag_out(true, 99) == "8", "tag out: a bad style is no mark");
    // receiver
    check(arm::tag_in(arm::tag_out(false, 0), -1) == arm::kOff, "tag in: an opted-out player gets no band (was yellow)");
    check(arm::tag_in(std::string("3"), -1) == 3, "tag in: style 3");
    check(arm::tag_in(std::nullopt, -1) == arm::kOff, "tag in: nothing received yet (old build or first-revision opt-out) = no band");
    check(arm::tag_in(std::string(""), -1) == arm::kOff, "tag in: empty = no band");
    check(arm::tag_in(std::nullopt, 2) == 2, "tag in: a silent moment keeps the last style (no rebuild)");
    check(arm::tag_in(std::string("off"), 2) == arm::kOff, "tag in: a word is no mark");
    check(arm::tag_in(std::string("9"), 2) == arm::kOff && arm::tag_in(std::string("-1"), 2) == arm::kOff, "tag in: out of range is no mark");
    check(arm::tag_in(std::string("3x"), 2) == arm::kOff, "tag in: trailing junk is no mark");
}

// pup_arm at 10 Hz for 60 s on one body whose key changes every tick (worst case, e.g. a flag flapping): the checks
// run once a second and the full rebuilds at most once per kRebuildGap.
static void t_gate()
{
    arm::Gate g;
    int checks = 0, builds = 0;
    bool newBody = true;
    for (int i = 0; i < 600; i++)
    {
        const double t = i * 0.1;
        if (!arm::check_due(g, t, newBody)) continue;
        g.next = t + arm::kCheckGap;
        checks++;
        if (!arm::rebuild_ok(g, t, newBody))
        {
            g.next = g.buildOk;
            continue;
        }
        builds++;
        newBody = false;
        g.buildOk = t + arm::kRebuildGap;
    }
    check(checks <= 61 && checks >= 12, "gate: at most one check a second (was 10)");
    check(builds <= 13 && builds >= 11, "gate: a rebuild at most every 5 s (was up to 10 a second)");
    arm::Gate h;
    h.next = 100, h.buildOk = 100;
    check(arm::check_due(h, 0, true) && arm::rebuild_ok(h, 0, true), "gate: a new body is built at once");
    check(!arm::check_due(h, 99.9, false) && arm::check_due(h, 100, false), "gate: steady state waits for its second");
}

static void t_sig()
{
    check(arm::mesh_sig({}) == 0, "sig: no meshes = 0");
    check(arm::mesh_sig({0x1000, 0x2000, 0x3000}) == arm::mesh_sig({0x3000, 0x1000, 0x2000}), "sig: order does not matter");
    check(arm::mesh_sig({0x1000, 0x2000, 0x3000}) != arm::mesh_sig({0x1000, 0x2000, 0x4000}), "sig: a swapped mesh (redress) changes it");
    check(arm::mesh_sig({0x1000, 0x2000}) != arm::mesh_sig({0x1000, 0x2000, 0x3000}), "sig: an added mesh changes it");
    check(arm::mesh_sig({0}) != 0, "sig: never 0 for a set");
}

int main()
{
    t_saved();
    t_tag();
    t_gate();
    t_sig();
    std::printf("armband test: %d pass, %d fail\n", passes, fails);
    return fails ? 1 : 0;
}
