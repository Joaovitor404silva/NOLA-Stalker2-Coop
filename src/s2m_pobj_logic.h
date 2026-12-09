#pragma once
#include "s2m_throw_logic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace s2m_pobj::lg
{
    using s2m_throw::lg::asset_path;
    using s2m_throw::lg::cut;
    using s2m_throw::lg::fmt_line;
    using s2m_throw::lg::num_ok;
    using s2m_throw::lg::path_ok;

    constexpr size_t kBudget = 4000;

    struct Smp
    {
        int seq = 0;
        char st = 0;
        bool full = false;
        double x = 0, y = 0, z = 0, rp = 0, ry = 0, rr = 0, vx = 0, vy = 0, vz = 0, ax = 0, ay = 0, az = 0;
        double hx = 0, hy = 0, hz = 0, px = 0, py = 0, pz = 0;
        int ver = 0, own = 0;
        std::string mesh, cls;
    };

    struct Rec
    {
        double hx = 0, hy = 0, hz = 0, x = 0, y = 0, z = 0, rp = 0, ry = 0, rr = 0;
        int ver = 0, own = 0;
        std::string mesh, cls;
        bool dead = false;
    };

    inline bool flying(char st) { return st == 'f' || st == 'l'; }
    inline bool left_rest(double d2) { return d2 > 3.0 * 3.0; }
    inline bool fell(double z, double restZ, double maxDrop) { return maxDrop > 0 && restZ - z > maxDrop; }
    inline bool smp_fell(const Smp& s, double maxDrop) { return s.full && fell(s.z, s.pz, maxDrop); }
    inline bool newer(int av, int ao, int bv, int bo) { return av > bv || (av == bv && ao < bo); }

    inline bool same_sample(const Smp& a, const Smp& b)
    {
        return a.st == b.st && a.x == b.x && a.y == b.y && a.z == b.z && a.rp == b.rp && a.ry == b.ry && a.rr == b.rr && a.vx == b.vx && a.vy == b.vy && a.vz == b.vz && a.ax == b.ax && a.ay == b.ay && a.az == b.az;
    }

    inline std::string live_str(const Smp& s, bool full)
    {
        char b[320];
        std::snprintf(b, sizeof b, "L,%d,%c,%.0f,%.0f,%.0f,%.1f,%.1f,%.1f,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f", s.seq, s.st, s.x, s.y, s.z, s.rp, s.ry, s.rr, s.vx, s.vy, s.vz, s.ax, s.ay, s.az);
        std::string o = b;
        if (!full) return o;
        std::snprintf(b, sizeof b, ",%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%d,%d,", s.hx, s.hy, s.hz, s.px, s.py, s.pz, s.ver, s.own);
        return o + b + (path_ok(s.mesh) ? s.mesh : std::string()) + "," + (path_ok(s.cls) ? s.cls : std::string());
    }

    inline std::string rec_str(const Rec& r)
    {
        char b[320];
        std::snprintf(b, sizeof b, "S,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%.1f,%.1f,%.1f,%d,%d,", r.hx, r.hy, r.hz, r.x, r.y, r.z, r.rp, r.ry, r.rr, r.ver, r.own);
        return std::string(b) + (path_ok(r.mesh) ? r.mesh : std::string()) + "," + (path_ok(r.cls) ? r.cls : std::string());
    }

    struct Parsed
    {
        std::vector<Smp> live;
        std::vector<Rec> recs;
    };

    inline bool nums(const std::vector<std::string>& f, size_t at, double** d, int n)
    {
        for (int i = 0; i < n; ++i)
            if (!num_ok(f[at + (size_t)i], *d[i])) return false;
        return true;
    }

    inline bool ver_own(const std::string& a, const std::string& b, int& ver, int& own)
    {
        double v = 0, o = 0;
        if (!num_ok(a, v) || !num_ok(b, o) || v < 0 || v > 1000000 || o < 0 || o > 64 || v != std::floor(v) || o != std::floor(o)) return false;
        ver = (int)v;
        own = (int)o;
        return true;
    }

    inline Parsed parse(const std::string& s)
    {
        Parsed out;
        if (s.empty() || s.size() > kBudget) return out;
        for (const std::string& part : cut(s, ';'))
        {
            auto f = cut(part, ',');
            if (f.empty() || f[0].size() != 1) continue;
            if (f[0][0] == 'L' && (f.size() == 15 || f.size() == 25))
            {
                Smp e;
                double sq = 0;
                if (!num_ok(f[1], sq) || sq < 1 || sq > 9999 || sq != std::floor(sq) || f[2].size() != 1) continue;
                e.seq = (int)sq;
                e.st = f[2][0];
                if (!flying(e.st) && e.st != 'r' && e.st != 'x') continue;
                double* d[12] = {&e.x, &e.y, &e.z, &e.rp, &e.ry, &e.rr, &e.vx, &e.vy, &e.vz, &e.ax, &e.ay, &e.az};
                if (!nums(f, 3, d, 12)) continue;
                if (f.size() == 25)
                {
                    double* h[6] = {&e.hx, &e.hy, &e.hz, &e.px, &e.py, &e.pz};
                    if (!nums(f, 15, h, 6) || !ver_own(f[21], f[22], e.ver, e.own) || !path_ok(f[23]) || !path_ok(f[24])) continue;
                    e.mesh = f[23];
                    e.cls = f[24];
                    e.full = true;
                }
                out.live.push_back(e);
            }
            else if (f[0][0] == 'S' && f.size() == 14)
            {
                Rec r;
                double* d[9] = {&r.hx, &r.hy, &r.hz, &r.x, &r.y, &r.z, &r.rp, &r.ry, &r.rr};
                if (!nums(f, 1, d, 9) || !ver_own(f[10], f[11], r.ver, r.own) || !path_ok(f[12]) || !path_ok(f[13])) continue;
                r.mesh = f[12];
                r.cls = f[13];
                out.recs.push_back(r);
            }
        }
        return out;
    }

    struct TxIn
    {
        bool ended = false;
        double key = 0;
        size_t len = 0;
    };
    inline std::vector<int> tx_pick(const std::vector<TxIn>& in, size_t budget)
    {
        std::vector<int> end, fly, out;
        for (int i = 0; i < (int)in.size(); ++i) (in[i].ended ? end : fly).push_back(i);
        auto byKey = [&](int a, int b) { return in[a].key < in[b].key; };
        std::stable_sort(end.begin(), end.end(), byKey);
        std::stable_sort(fly.begin(), fly.end(), byKey);
        end.insert(end.end(), fly.begin(), fly.end());
        size_t used = 0;
        for (int i : end)
        {
            size_t need = in[i].len + (out.empty() ? 0 : 1);
            if (used + need > budget) break;
            used += need;
            out.push_back(i);
        }
        return out;
    }

    struct Cand
    {
        double dAnchorP = 0, dHomeH = 0, dAnchorH = 0;
        bool sameMesh = false, busy = false;
    };
    constexpr int kNone = -1, kBusy = -2;
    inline int twin_pick(const std::vector<Cand>& c, double near)
    {
        for (int pass = 0; pass < 3; ++pass)
        {
            int best = -1;
            double bd = near * near;
            for (int i = 0; i < (int)c.size(); ++i)
            {
                if (!c[i].sameMesh) continue;
                double d = pass == 0 ? c[i].dAnchorP : pass == 1 ? c[i].dHomeH : c[i].dAnchorH;
                if (d > bd) continue;
                best = i;
                bd = d;
            }
            if (best >= 0) return c[best].busy ? kBusy : best;
        }
        return kNone;
    }

    enum class Arb { drive, ignore, yield };
    inline Arb arb(bool host, bool iSource) { return !iSource ? Arb::drive : host ? Arb::ignore : Arb::yield; }

    inline bool rx_keep(bool host, bool poltOn, bool physOn) { return physOn || (!host && poltOn); }

    enum class PoltSrc { mirror, noowner, pawn, nomesh };
    inline PoltSrc polt_src(bool hasOwner, bool ownerIsPawn, bool hasMesh)
    {
        if (!hasOwner) return PoltSrc::noowner;
        if (ownerIsPawn) return PoltSrc::pawn;
        return hasMesh ? PoltSrc::mirror : PoltSrc::nomesh;
    }

    inline bool mesh_retry(bool known, bool hasMesh) { return !known || !hasMesh; }

    // A mutant lift counts (log "is held by a mutant" + held_by_mutant) when it starts a move, and also when it takes
    // over an object this PC already sends as "moved" (live 2026-11-14 01:50:10: a beer logged only as moved, vz=143).
    inline bool held_count(bool started, bool ownMove, bool sameComp) { return started || (ownMove && !sameComp); }

    // Mesh re-lookups of objects first seen without a mesh are capped per scan (live 2026-11-14: 70 found late in one
    // window, scan max 157 ms). Least recently tried first; at most cap per scan, none after budgetMs, always one.
    constexpr int kRetryCap = 8;
    constexpr double kRetryBudgetMs = 1.5;
    inline std::vector<int> retry_order(const std::vector<double>& lastTry)
    {
        std::vector<int> ix(lastTry.size());
        for (int i = 0; i < (int)ix.size(); ++i) ix[(size_t)i] = i;
        std::stable_sort(ix.begin(), ix.end(), [&](int a, int b) { return lastTry[(size_t)a] < lastTry[(size_t)b]; });
        return ix;
    }
    inline bool retry_more(int done, double spentMs, int cap, double budgetMs) { return done == 0 || (done < cap && spentMs < budgetMs); }

    inline bool move_done(bool actorOk, bool held, double stillFor, double freeFor, double rest, double life)
    {
        if (!actorOk) return true;
        if (held) return false;
        return stillFor > rest || freeFor > life;
    }

    // Creep (live 2026-11-14 12:25:33-12:26:57): a thrown sausage slid down a slope at ~12 cm/s for 90 s. "Still" was
    // judged per 100 ms scan (< 3 cm per scan = under 30 cm/s), so each second of creep ended the record and the 3 cm
    // drift from the new rest place started the next one (35 records, one client body each). Still = stayed within 3 cm
    // of one point; a new move needs thrmove cm (min 3) from the rest place.
    struct Still
    {
        double x = 0, y = 0, z = 0, at = 0;
        bool set = false;
        void see(double px, double py, double pz, double now)
        {
            double d2 = (px - x) * (px - x) + (py - y) * (py - y) + (pz - z) * (pz - z);
            if (set && !left_rest(d2)) return;
            x = px, y = py, z = pz, at = now, set = true;
        }
    };
    inline bool start_move(double d2, double minCm)
    {
        double m = std::max(3.0, minCm);
        return d2 > m * m;
    }
    inline bool src_hidden(bool on, bool hidden) { return on && hidden; }
    // A runtime item container (a dropped item: no _UAID_ in its name) belongs to idrop; pobj neither sends it nor
    // drives it as a twin, so a partner never gets a physics body that idrop could bind as the mirror.
    inline bool rt_item(bool on, const std::string& cls, const std::string& name)
    {
        return on && cls == "BP_StaticItemContainer_C" && name.find("_UAID_") == std::string::npos;
    }
    // A body made for a partner's object that does not exist here is kept at its rest place and used again by the
    // object's next record (same mesh, nearest within dobjnear of the record's rest place or position).
    struct BodyC
    {
        double dP = 0, dX = 0;
        bool sameMesh = false;
    };
    constexpr int kBodyCap = 32;
    inline int body_pick(const std::vector<BodyC>& c, double near)
    {
        int best = kNone;
        double bd = near * near;
        for (int i = 0; i < (int)c.size(); ++i)
        {
            double d = std::min(c[i].dP, c[i].dX);
            if (!c[i].sameMesh || d > bd) continue;
            best = i;
            bd = d;
        }
        return best;
    }

    inline bool bounced(double sinceRemote, double window, double d2, double near) { return sinceRemote <= window && d2 <= near * near; }
    inline bool hold_at_host_place(bool host, int bounces) { return !host && bounces >= 2; }

    struct RxE
    {
        Smp s;
        double rxAt = 0, endAt = -1;
    };
    struct RxV
    {
        std::map<int, RxE> cm;
        std::set<int> done;
        int maxSeq = 0;
        double emptySince = -1;
    };
    struct RxOut
    {
        std::vector<int> start, upd, rest, gone, drop;
        std::vector<Smp> rest1, gone1;
    };

    inline RxOut rx_step(RxV& V, const std::vector<Smp>& in, double now, double keep, double resetEmpty)
    {
        RxOut o;
        if (in.empty())
        {
            if (V.emptySince < 0) V.emptySince = now;
            if (now - V.emptySince >= resetEmpty && V.cm.empty() && (!V.done.empty() || V.maxSeq))
            {
                V.done.clear();
                V.maxSeq = 0;
            }
        }
        else
            V.emptySince = -1;
        for (const Smp& e : in)
        {
            auto it = V.cm.find(e.seq);
            if (it == V.cm.end())
            {
                if (!e.full || V.done.count(e.seq)) continue;
                if (e.seq < V.maxSeq)
                {
                    V.done.clear();
                    V.maxSeq = 0;
                }
                if (e.seq > V.maxSeq) V.maxSeq = e.seq;
                if (!flying(e.st))
                {
                    V.done.insert(e.seq);
                    (e.st == 'r' ? o.rest1 : o.gone1).push_back(e);
                    continue;
                }
                RxE c;
                c.s = e;
                c.rxAt = now;
                V.cm.emplace(e.seq, c);
                o.start.push_back(e.seq);
                continue;
            }
            RxE& c = it->second;
            if (c.endAt >= 0) continue;
            Smp m = e;
            if (!e.full)
            {
                m.full = true;
                m.hx = c.s.hx, m.hy = c.s.hy, m.hz = c.s.hz, m.px = c.s.px, m.py = c.s.py, m.pz = c.s.pz;
                m.ver = c.s.ver, m.own = c.s.own, m.mesh = c.s.mesh, m.cls = c.s.cls;
            }
            if (same_sample(m, c.s))
            {
                c.s.ver = m.ver, c.s.own = m.own;
                continue;
            }
            c.s = m;
            c.rxAt = now;
            if (flying(m.st)) o.upd.push_back(m.seq);
            else
            {
                c.endAt = now;
                (m.st == 'r' ? o.rest : o.gone).push_back(m.seq);
            }
        }
        for (auto it = V.cm.begin(); it != V.cm.end();)
        {
            const RxE& c = it->second;
            if ((c.endAt >= 0 && now - c.endAt > keep) || now - c.rxAt > 12)
            {
                o.drop.push_back(it->first);
                V.done.insert(it->first);
                it = V.cm.erase(it);
            }
            else
                ++it;
        }
        if (V.done.size() > 200) V.done.clear();
        return o;
    }
}
