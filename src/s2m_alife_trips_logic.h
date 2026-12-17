#pragma once
#include <cstdint>

// Livelier A-Life, host only (flag alifelife; 0 = the game's own choice, nothing of ours runs).
// The game sends an idle squad to the NEAREST lair that passes its own checks (faction, room, rank, path) within 700 m,
// so squads stay around the same two or three camps. For a share of those choices (flag alifetrip, percent) the search is
// widened and lairs closer than a random distance are skipped: the game then takes the nearest of the rest. Every check
// stays the game's. A trip that finds no lair falls back to the stock choice at once.
namespace alife_trips
{
    constexpr float kTripMin = 40000.f;
    constexpr float kTripMax = 160000.f;
    constexpr float kTripReach = 60000.f;

    struct Trip
    {
        bool on = false;
        float nearest = 0;
        float radius = 0;
    };

    inline uint32_t next(uint32_t& s)
    {
        if (!s) s = 0x9e3779b9u;
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }

    // Squared, so short trips are more common than long ones.
    inline Trip roll(bool on, int percent, float stock, uint32_t& seed)
    {
        Trip t;
        if (!on || percent <= 0 || !(stock >= 10000.f && stock <= 1000000.f)) return t;
        if ((int)(next(seed) % 100u) >= percent) return t;
        float u = (float)(next(seed) >> 8) / 16777216.f;
        t.on = true;
        t.nearest = kTripMin + (kTripMax - kTripMin) * u * u;
        t.radius = t.nearest + kTripReach > stock ? t.nearest + kTripReach : stock;
        return t;
    }

    inline bool skip(const Trip& t, float ux, float uy, float lx, float ly)
    {
        if (!t.on) return false;
        float dx = lx - ux, dy = ly - uy;
        return dx * dx + dy * dy < t.nearest * t.nearest;
    }

    // Camp squads. The game lets a squad without bodies leave only when its camp is full, and then only for a full enemy
    // camp ("Should defend own lair"): after a few losses nobody leaves any more. Once per period (flag alifeleave,
    // seconds) a camp squad may look for a target as if it had no camp. At least half of it stays.
    constexpr int kLeaveMin = 4;

    inline int leave_max(int members, int lo, int hi)
    {
        if (members < kLeaveMin || members > 64) return 0;
        int most = members / 2 < hi ? members / 2 : hi;
        return most >= lo && most > 0 ? most : 0;
    }

    // Spread over the period at first sight, so the camps do not all send people at the same moment.
    inline bool leave_due(double& at, double now, double period, uint32_t& seed)
    {
        double u = (double)(next(seed) >> 8) / 16777216.0;
        if (at <= 0 || at > now + period * 1.5)
        {
            at = now + 1 + period * u;
            return false;
        }
        if (now < at) return false;
        at = now + period * (0.5 + u);
        return true;
    }

    // Visitors (flag alifevisit, seconds per player; 0 = none). One squad from 250-1500 m away gets a target whose straight
    // route passes near the player. One small group at a time: the next one only after the period.
    constexpr float kVisitNear = 25000.f;
    constexpr float kVisitFar = 150000.f;
    constexpr float kVisitPass = 9000.f;
    constexpr float kVisitPassMax = 25000.f;   // reached after 80 searches without a route (the map is split in walkable regions)
    constexpr float kVisitRadius = 220000.f;

    inline float dist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

    inline bool visitor(float ux, float uy, float px, float py)
    {
        float d = dist2(ux, uy, px, py);
        return d >= kVisitNear * kVisitNear && d <= kVisitFar * kVisitFar;
    }

    inline float visit_pass(int fails)
    {
        float r = kVisitPass + 200.f * (float)(fails < 0 ? 0 : fails > 1000 ? 1000 : fails);
        return r < kVisitPassMax ? r : kVisitPassMax;
    }

    inline bool passes(float ux, float uy, float lx, float ly, float px, float py, float within = kVisitPass)
    {
        float dx = lx - ux, dy = ly - uy, n = dx * dx + dy * dy;
        if (!(n > 1.f)) return false;
        float t = ((px - ux) * dx + (py - uy) * dy) / n;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        return dist2(ux + t * dx, uy + t * dy, px, py) <= within * within;
    }
}
