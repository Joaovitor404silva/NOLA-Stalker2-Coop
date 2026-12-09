#pragma once
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

// Team mark (arm band) rules with no game calls, shared by s2m_bodies.cpp and the offline test (tests/bodies/test_armband.cpp).
namespace m01::arm
{
    constexpr int kStyles = 9;  // 0-3 arm band only, 4-7 arm and head band, 8 no mark at all
    constexpr int kOff = 8;

    // armstyle.txt in the bridge folder: "<style> <seen>". seen = the player has had the session-start reminder once
    // or pressed Ctrl+F9, so the reminder is not shown again. A file from before the seen field holds only the style;
    // only Ctrl+F9 wrote it then, so that player has seen the mark already.
    struct Saved
    {
        int style = 0;
        bool seen = false;
    };
    inline Saved parse_saved(const std::string& t, bool exists)
    {
        Saved s;
        if (!exists) return s;
        const char* p = t.c_str();
        char* e = nullptr;
        long v = std::strtol(p, &e, 10);
        if (e == p) return s;
        if (v >= 0 && v < kStyles) s.style = (int)v;
        p = e;
        long sn = std::strtol(p, &e, 10);
        s.seen = e == p ? true : sn != 0;
        return s;
    }
    inline std::string format_saved(const Saved& s) { return std::to_string(s.style) + (s.seen ? " 1\n" : " 0\n"); }

    // Tag AS, sent to the others. A player with armband=0 sends kOff ("8"), which every build that knows AS (also the
    // first PR 113 revision) draws as no mark. The first revision sent nothing with armband=0; that cannot be told
    // apart from a build without the team mark, so a missing tag is no mark too (the opt-out wins).
    inline std::string tag_out(bool enabled, int style) { return std::to_string(enabled && style >= 0 && style < kStyles ? style : kOff); }

    // Receiver: the style to draw for a peer. as = the tag (nullopt while the peer sends nothing or is silent),
    // last = the style drawn so far for this body (-1 none). A missing or empty tag keeps the last style (a silent
    // moment must not rebuild the marks) and is no mark when nothing came yet; anything that is not a style number
    // (a future "off" word, out of range) is no mark.
    inline int tag_in(const std::optional<std::string>& as, int last)
    {
        if (!as || as->empty()) return last >= 0 && last < kStyles ? last : kOff;
        const char* p = as->c_str();
        char* e = nullptr;
        long v = std::strtol(p, &e, 10);
        if (e == p || *e != 0 || v < 0 || v >= kStyles) return kOff;
        return (int)v;
    }

    // pup_arm runs at 10 Hz per peer. The steady-state check (the ~45 flag reads of the key, the style tag, the decal
    // flags of the body meshes) runs once per kCheckGap; a full rebuild of the same body (destroy and make again every
    // decal and material instance) at most once per kRebuildGap; a build that made nothing retries after kRetryGap.
    constexpr double kCheckGap = 1.0, kRebuildGap = 5.0, kRetryGap = 1.0;
    struct Gate
    {
        double next = 0;     // next steady-state check
        double buildOk = 0;  // earliest next full rebuild of the same body
    };
    // newBody: the body is not the one the marks were made for (first build, new pawn): no wait.
    inline bool check_due(const Gate& g, double now, bool newBody) { return newBody || now >= g.next; }
    inline bool rebuild_ok(const Gate& g, double now, bool newBody) { return newBody || now >= g.buildOk; }

    // The set of the body's mesh components (their addresses), independent of order: when it changes the body was
    // redressed and the marks are made again. 0 = none.
    inline uint64_t mesh_sig(const std::vector<uint64_t>& addrs)
    {
        uint64_t s = 0;
        for (uint64_t a : addrs)
        {
            uint64_t x = a + 0x9E3779B97F4A7C15ull;
            x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
            x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
            s += x ^ (x >> 31);
        }
        return addrs.empty() ? 0 : (s ? s : 1);
    }
}
