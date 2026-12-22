#pragma once

#include <cmath>
#include <vector>

namespace cgcmc
{
    struct P
    {
        float x = 0, y = 0, z = 0;
    };

    struct View
    {
        bool ok = false;
        bool has_pos = false;
        bool up = false;
        bool left = false;
        double age = 1e9;
        P p;
        bool indoors = false;
    };

    inline bool fresh(const View& v, double max_age) { return v.ok && v.has_pos && v.up && !v.left && v.age >= 0 && v.age <= max_age; }

    inline float radius(float r, float k)
    {
        if (!(r >= 1000.f && r <= 100000.f)) r = 9500.f;
        if (!(k >= 1.f && k <= 2.f)) k = 1.06f;
        return r * k;
    }

    inline bool inside(const P& u, const P& c, float rad)
    {
        float dx = u.x - c.x, dy = u.y - c.y, dz = u.z - c.z;
        if (!(std::fabs(dz) <= rad)) return false;
        return dx * dx + dy * dy <= rad * rad;
    }

    template <class Ring>
    int keeper(const P& u, const std::vector<P>& cs, float rad, Ring&& ring)
    {
        for (size_t i = 0; i < cs.size(); i++)
            if (inside(u, cs[i], rad) && ring(cs[i])) return (int)i;
        return -1;
    }

    inline bool wants(bool on, bool host, bool corpse, size_t centres) { return on && host && corpse && centres > 0; }

    inline bool wants_unit(bool on, bool host, size_t centres) { return on && host && centres > 0; }

    // Client: the camp/lair per-unit online radius (unit+0x1c0, 20-30 m) sends copies near the client offline;
    // hold every unit inside the global radius of the local player, the same rule the host applies around players.
    inline bool client_hold(bool on, bool host, bool have_pos) { return on && !host && have_pos; }

    constexpr size_t kMaxCentres = 8;

    inline std::vector<P> extra_centres(const std::vector<View>& views, double max_age, std::vector<char>* in = nullptr)
    {
        std::vector<P> cs;
        for (const View& v : views)
            if (cs.size() < kMaxCentres && fresh(v, max_age))
            {
                cs.push_back(v.p);
                if (in) in->push_back(v.indoors ? 1 : 0);
            }
        return cs;
    }

    inline int online_passes(bool on, size_t centres) { return on ? 1 + (int)centres : 1; }

    inline bool far_all(bool far_host, const P& u, const P* cs, size_t n, float rad)
    {
        if (!far_host) return false;
        for (size_t i = 0; i < n; i++)
            if (inside(u, cs[i], rad)) return false;
        return true;
    }

    // Where a unit must stand for the host player to see it at the offset a remote player (centre c) sees it.
    inline P seen_from(const P& u, const P& c, const P& host)
    {
        P p = u;
        p.x = host.x + (u.x - c.x);
        p.y = host.y + (u.y - c.y);
        p.z = host.z + (u.z - c.z);
        return p;
    }

    template <class T>
    int dedup_tail(T* d, int n0, int n)
    {
        int w = n0;
        for (int i = n0; i < n; i++)
        {
            bool dup = false;
            for (int j = 0; j < w && !dup; j++) dup = d[j] == d[i];
            if (!dup) d[w++] = d[i];
        }
        return w;
    }

    inline bool cap_hit(int online, int cap) { return cap > 0 && online > cap; }

    // The game's agent limit (52) counts every player's surroundings together. Above it the game drops any idle unit more
    // than 30 m from the HOST and out of the HOST's view, so units in front of a remote player are dropped and brought
    // back over and over. limit: how many bodies the host carries before the game may drop any. Units near a remote are
    // dropped only above 1.5 x limit, and never within kEvictNear of it. The game's own number stays as it is: camp
    // and ambush spawns size themselves with it.
    constexpr float kEvictNear = 6000.f;
    inline bool evict(bool game, int online, int limit, bool remote_area, bool remote_close)
    {
        if (!game) return false;
        if (limit <= 0) return true;
        if (online <= limit || remote_close) return false;
        return !remote_area || online > limit + limit / 2;
    }

    // Online radius before the k factor, with the distance setting of the game (100-200 m) when it is larger.
    inline float setting_radius(float r, float setting, float div)
    {
        if (!(setting >= 5000.f && setting <= 25000.f) || !(div >= 1.f && div <= 2.f)) return r;
        float s = setting / div;
        return s > r ? s : r;
    }

    // The game has ONE online radius (exe+0xb0fbac8) and shrinks it from 95 m to 15 m while the local player is inside a building.
    // On the host that is the host's building: a player still outside must keep the outdoor radius, or the whole camp around him goes.
    constexpr float kOutdoorR = 9500.f;
    inline bool indoor_r(float r) { return r >= 1000.f && r < 9000.f; }
    inline float centre_r(bool remote_indoors, float host_r) { return indoor_r(host_r) && !remote_indoors ? kOutdoorR : host_r; }

    inline bool live_ok(float r, float k) { return r >= 1000.f && r <= 100000.f && k >= 1.f && k <= 2.f; }

    bool online_radius(float& r, float& k);

    // 0 = not readable
    float local_reach_now();

    bool holds_remote();

    inline bool far_target(bool on, bool host, bool away, bool held) { return on && host && away && held; }
}
