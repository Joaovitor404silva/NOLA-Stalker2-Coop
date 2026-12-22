#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace s2nmc
{
    constexpr int kViews = 4;

    struct Pt
    {
        double x = 0, y = 0;
    };

    inline double d2(const Pt& c, double x, double y) { return (x - c.x) * (x - c.x) + (y - c.y) * (y - c.y); }

    inline double near2(const std::vector<Pt>& cs, double x, double y, int* at = nullptr)
    {
        double b = 1e300;
        int bi = -1;
        for (int i = 0; i < (int)cs.size(); ++i)
        {
            double d = d2(cs[(size_t)i], x, y);
            if (d < b) { b = d; bi = i; }
        }
        if (at) *at = bi;
        return b;
    }

    struct Item
    {
        uintptr_t key = 0;
        double x = 0, y = 0;
    };

    struct Pick
    {
        std::vector<std::vector<uintptr_t>> per;
        std::vector<uintptr_t> all;
        std::vector<double> d2;
        std::vector<int> own;
    };

    // The host's own surroundings go to a player only while that player is within kAlsoReach radii of the host: a copy is
    // never made beyond the player's own radius, so rows from farther away are traffic without use.
    constexpr double kAlsoReach = 4.0;

    inline Pick pick(const std::vector<Pt>& cs, const std::vector<Item>& items, double R, double hys, int max,
                     const std::vector<std::unordered_set<uintptr_t>>& prev, const std::function<bool(uintptr_t)>& drop,
                     const std::unordered_set<uintptr_t>* free = nullptr, const Pt* also = nullptr)
    {
        Pick out;
        out.per.resize(cs.size());
        const double hy = (std::max)(1.0, hys), R2 = R * R, Rh = R * hy, Rh2 = Rh * Rh;
        std::unordered_set<uintptr_t> inAll;
        for (size_t c = 0; c < cs.size(); ++c)
        {
            struct Cand { uintptr_t k; double rk; };
            std::vector<Cand> v;
            const std::unordered_set<uintptr_t>* pv = c < prev.size() ? &prev[c] : nullptr;
            const bool reach = also && d2(cs[c], also->x, also->y) <= kAlsoReach * kAlsoReach * R2;
            for (const Item& it : items)
            {
                double d = d2(cs[c], it.x, it.y);
                if (reach) d = (std::min)(d, d2(*also, it.x, it.y));
                bool was = pv && pv->count(it.key) > 0;
                if (d > (was ? Rh2 : R2)) continue;
                v.push_back({it.key, was ? d / (hy * hy) : d});
            }
            std::sort(v.begin(), v.end(), [](const Cand& a, const Cand& b) { return a.rk < b.rk; });
            int capped = 0;
            for (const Cand& k : v)
            {
                bool fr = free && free->count(k.k) > 0;
                if (!fr && capped >= max) continue;
                if (drop && drop(k.k)) continue;
                if (!fr) ++capped;
                out.per[c].push_back(k.k);
                if (inAll.insert(k.k).second) out.all.push_back(k.k);
            }
        }
        for (uintptr_t k : out.all)
        {
            double b = 1e300;
            int at = -1;
            for (const Item& it : items)
                if (it.key == k) { b = near2(cs, it.x, it.y, &at); break; }
            out.d2.push_back(b);
            out.own.push_back(at);
        }
        return out;
    }

    template <class Row, class Live>
    int vend_rows(const Row* rows, size_t n, const std::vector<Live>& live, const std::vector<Pt>& cs, double R, double vendR, std::unordered_set<decltype(Live::o)>& out)
    {
        out.clear();
        int cnt = 0;
        const double vr2 = vendR * vendR, R2 = (R + vendR) * (R + vendR);
        for (size_t i = 0; i < n; ++i)
        {
            const Row& v = rows[i];
            if (near2(cs, v.x, v.y) > R2) continue;
            ++cnt;
            decltype(Live::o) best{};
            double bd = vr2;
            for (const Live& p : live)
            {
                double d = (p.x - v.x) * (p.x - v.x) + (p.y - v.y) * (p.y - v.y);
                if (d < bd) { bd = d; best = p.o; }
            }
            if (best) out.insert(best);
        }
        return cnt;
    }

    inline bool qg_ok(const std::string& h)
    {
        if (h.size() != 32) return false;
        bool any = false;
        for (char c : h)
        {
            bool hx = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
            if (!hx) return false;
            if (c != '0') any = true;
        }
        return any;
    }

    inline std::string qg_hex(const int32_t g[4])
    {
        if (!g[0] && !g[1] && !g[2] && !g[3]) return std::string();
        char b[40];
        std::snprintf(b, sizeof b, "%08X%08X%08X%08X", (uint32_t)g[0], (uint32_t)g[1], (uint32_t)g[2], (uint32_t)g[3]);
        return b;
    }

    inline bool qg_parse(const std::string& h, int32_t g[4])
    {
        if (!qg_ok(h)) return false;
        for (int i = 0; i < 4; ++i) g[i] = (int32_t)(uint32_t)std::strtoul(h.substr((size_t)i * 8, 8).c_str(), nullptr, 16);
        return true;
    }

    inline std::string qg_up(std::string g)
    {
        for (char& c : g) if (c >= 'a' && c <= 'f') c = (char)(c - 'a' + 'A');
        return g;
    }

    inline std::string with_qg(const std::string& rec, const std::string& qg) { return qg_ok(qg) ? rec + "," + qg : rec; }

    inline std::string qg_field(const std::string& rec, int idx = 21)
    {
        size_t p = 0;
        for (int i = 0; i < idx; ++i)
        {
            p = rec.find(',', p);
            if (p == std::string::npos) return std::string();
            ++p;
        }
        size_t e = rec.find(',', p);
        std::string f = rec.substr(p, e == std::string::npos ? std::string::npos : e - p);
        return qg_ok(f) ? qg_up(f) : std::string();
    }

    inline void nu_add(std::string& nu, int32_t uid, const std::string& qg)
    {
        if (!nu.empty()) nu += ",";
        nu += std::to_string(uid);
        if (qg_ok(qg)) { nu += "/"; nu += qg; }
    }

    template <class F>
    inline void nu_each(const std::string& e, size_t from, F f)
    {
        for (size_t q = from; q < e.size();)
        {
            size_t c = e.find(',', q);
            if (c == std::string::npos) c = e.size();
            std::string it = e.substr(q, c - q);
            size_t k = it.find('/');
            int32_t u = (int32_t)std::strtol(it.c_str(), nullptr, 10);
            std::string g = k == std::string::npos ? std::string() : it.substr(k + 1);
            f(u, qg_ok(g) ? qg_up(g) : std::string());
            q = c + 1;
        }
    }

    template <class MU, class MQ, class UidOf, class OtherRow, class Live>
    inline typename MU::mapped_type local_pick(int32_t uid, const std::string& qg, bool on, const MU& byUid, const MQ& byQg, UidOf uidOf, OtherRow otherRow, bool& viaQg, Live live)
    {
        viaQg = false;
        if (uid)
        {
            auto it = byUid.find(uid);
            if (it != byUid.end() && it->second && live(it->second)) return it->second;
        }
        if (!on || !qg_ok(qg)) return typename MU::mapped_type{};
        auto q = byQg.find(qg);
        if (q == byQg.end() || !q->second || !live(q->second)) return typename MU::mapped_type{};
        int32_t lu = uidOf(q->second);
        if (lu && lu != uid && otherRow(lu)) return typename MU::mapped_type{};
        viaQg = true;
        return q->second;
    }

    template <class MU, class MQ, class UidOf, class OtherRow>
    inline typename MU::mapped_type local_pick(int32_t uid, const std::string& qg, bool on, const MU& byUid, const MQ& byQg, UidOf uidOf, OtherRow otherRow, bool& viaQg)
    {
        return local_pick(uid, qg, on, byUid, byQg, uidOf, otherRow, viaQg, [](const typename MU::mapped_type&) { return true; });
    }

    struct Chunk
    {
        bool ok = false;
        int32_t uid = 0;
        bool fixed = false;
        bool noData = false;
        const std::string* look = nullptr;
        std::string rec, mm, bb, mre;
    };

    struct ViewSt
    {
        size_t rr = 0;
        double lookRR = -1e300;
        size_t mrr = 0;
    };

    struct LookCfg
    {
        int n = 0;
        int max = 0;
        double period = 0;
    };

    struct Out
    {
        int n = 0;
        int looks = 0;
        size_t mBytes = 0;
        int mRe = 0;
    };

    inline double sec_at(const float* st, int n, double len, double pos, double at, const std::vector<int>& nx, int& how, double tol = 1e-4)
    {
        how = 0;
        if (n <= 0 || len <= 0) return at;
        auto end_of = [&](int i) { double e = len; for (int j = 0; j < n; ++j) if (st[j] > st[i] + 1e-4f && st[j] < e) e = st[j]; return e; };
        int cur = -1;
        for (int i = 0; i < n; ++i) if (st[i] <= pos + tol && (cur < 0 || st[i] > st[cur])) cur = i;
        if (cur < 0 || (int)nx.size() != n) { if (at >= len) how = 2; return std::min(at, len - 0.01); }
        for (int s = 0; s < 16; ++s)
        {
            double e = end_of(cur);
            if (at < e) return at;
            int nxt = nx[cur];
            if (nxt < 0 || nxt >= n) { how = 2; return std::max((double)st[cur], e - 0.01); }
            double over = at - e;
            if (nxt == cur)
            {
                double sl = e - st[cur];
                how = 1;
                return sl > 0.01 ? st[cur] + std::fmod(over, sl) : st[cur];
            }
            at = st[nxt] + over;
            cur = nxt;
        }
        how = 2;
        return std::min(at, len - 0.01);
    }

    inline double r_tok_of(const std::string& e) { return !e.empty() && e[0] == 'r' ? std::atof(e.c_str() + 1) : 0.0; }

    inline bool hdr_has_r(const std::string& hdr)
    {
        for (size_t i = 0; i <= hdr.size();)
        {
            size_t j = hdr.find(';', i);
            if (j == std::string::npos) j = hdr.size();
            if (r_tok_of(hdr.substr(i, j - i)) > 0) return true;
            i = j + 1;
        }
        return false;
    }

    struct LostSeen
    {
        int gen = -1;
        std::unordered_set<int32_t> u;
        void add(int g, int32_t id)
        {
            if (gen != g) { u.clear(); gen = g; }
            u.insert(id);
        }
        bool has(int g, int32_t id) const { return gen == g && u.count(id) > 0; }
    };

    // Looks a client already received, by the hash the NPC rows carry: a new pawn (death, save load) drops every entry, and the
    // host only repeats one look every natlookp seconds, so without this the copies wore a generic outfit for up to a minute.
    struct LookMem
    {
        std::unordered_map<uint32_t, std::string> m;
        std::vector<uint32_t> ring;
        size_t at = 0, cap = 512;
        void put(uint32_t h, const std::string& l)
        {
            if (!h || l.empty() || !m.emplace(h, l).second) return;
            if (ring.size() < cap) { ring.push_back(h); return; }
            m.erase(ring[at]);
            ring[at] = h;
            at = (at + 1) % cap;
        }
        const std::string* get(uint32_t h) const { auto it = m.find(h); return it == m.end() ? nullptr : &it->second; }
    };

    // The host sends the look of an NPC again when it enters a player's list, or when the slot has a new player.
    inline bool look_resend(bool samePlayer, bool wasListed) { return !samePlayer || !wasListed; }

    inline std::string lost_tok(const std::string& lost) { return lost.empty() ? std::string() : "l" + lost; }

    inline std::string join_tok(const std::string& a, const std::string& b)
    {
        if (a.empty()) return b;
        return b.empty() ? a : a + ";" + b;
    }

    inline std::string assemble(const std::string& tms, const std::vector<const Chunk*>& ord, const std::vector<int*>& lookSent, ViewSt& vs, const LookCfg& lc, double now,
                                const std::string& nu, const std::string& nd, Out& st, const std::string& hdr = std::string())
    {
        const std::string head = "#NN:t" + tms + ";" + (hdr.empty() ? std::string() : hdr + ";");
        std::string nn, nl, mm, bb;
        int n = 0;
        auto lookAdd = [&](const Chunk& c) {
            if (!nl.empty()) nl += ";";
            nl += std::to_string(c.uid) + "=" + *c.look;
            ++st.looks;
        };
        std::string lost;
        for (size_t i = 0; i < ord.size(); ++i)
        {
            const Chunk& c = *ord[i];
            if (!c.ok)
            {
                if (c.noData) nu_add(lost, c.uid, std::string());
                continue;
            }
            if (!c.mm.empty()) { if (!mm.empty()) mm += ";"; mm += c.mm; }
            if (!c.bb.empty()) { if (!bb.empty()) bb += ";"; bb += c.bb; }
            if (!nn.empty()) nn += ";";
            nn += c.rec;
            ++n;
            int& ls = *lookSent[i];
            if (!c.fixed && ls < lc.n && c.look && !c.look->empty() && (nl.empty() || (int)(nl.size() + c.look->size()) < lc.max))
            {
                lookAdd(c);
                ++ls;
            }
        }
        if (!ord.empty() && now - vs.lookRR >= lc.period)
        {
            vs.lookRR = now;
            vs.rr = (vs.rr + 1) % ord.size();
            const Chunk& c = *ord[vs.rr];
            if (!c.fixed && c.look && !c.look->empty() && *lookSent[vs.rr] >= lc.n && (nl.empty() || (int)(nl.size() + c.look->size()) < lc.max)) lookAdd(c);
        }
        for (size_t j = 0; j < ord.size(); ++j)
        {
            vs.mrr = (vs.mrr + 1) % ord.size();
            const Chunk& c = *ord[vs.mrr];
            if (!c.ok || c.mre.empty()) continue;
            if (!mm.empty()) mm += ";";
            mm += c.mre;
            ++st.mRe;
            break;
        }
        const std::string nuAll = join_tok(nu, lost_tok(lost));
        st.n += n;
        if (n == 0) return nuAll.empty() && !hdr_has_r(hdr) ? nd : head + nuAll + nd;
        if (!nuAll.empty()) nn += ";" + nuAll;
        if (!mm.empty()) { nn += ";" + mm; st.mBytes += mm.size(); }
        if (!bb.empty()) nn += ";" + bb;
        std::string out = head + nn;
        if (!nl.empty()) out += "#NL:" + nl;
        out += nd;
        return out;
    }

    struct FreshDead
    {
        std::unordered_map<uintptr_t, double> alive;
        std::unordered_set<uintptr_t> prev, cur, held;
        double prevAt = -1, aliveT = 10, gap = 2.5, jump2 = 3000.0 * 3000.0;
        int cap = 2, newN = 0, nAlive = 0, nNew = 0, fresh = 0, burst = 4, nAll = 0;
        bool scanOk = false, all = false, questOk = false;
        void begin(double now, double moved2)
        {
            scanOk = prevAt >= 0 && now - prevAt <= gap && moved2 <= jump2;
            newN = 0;
            fresh = 0;
            cur.clear();
        }
        void seen(uintptr_t k, bool al, double now)
        {
            if (cur.insert(k).second && !prev.count(k)) ++fresh;
            if (al) alive[k] = now;
        }
        bool dead_ok(uintptr_t k, double now, bool quest, bool inR = true)
        {
            if (!inR || held.count(k) || newN >= cap) return false;
            auto it = alive.find(k);
            if (it != alive.end() && now - it->second <= aliveT) { ++nAlive; ++newN; held.insert(k); return true; }
            if (quest && !questOk) return false;
            if (all) { ++newN; ++nAll; held.insert(k); return true; }
            if (!scanOk || prev.count(k) || fresh > burst) return false;
            ++newN; ++nNew;
            held.insert(k);
            return true;
        }
        void left(uintptr_t k, bool aged)
        {
            if (!all) return;
            if (aged) held.insert(k); else held.erase(k);
        }
        void end(double now)
        {
            for (auto it = held.begin(); it != held.end();)
                if (!cur.count(*it)) it = held.erase(it); else ++it;
            prev.swap(cur);
            cur.clear();
            prevAt = now;
            for (auto it = alive.begin(); it != alive.end();)
                if (now - it->second > aliveT) it = alive.erase(it); else ++it;
        }
        void reset() { alive.clear(); prev.clear(); cur.clear(); held.clear(); fresh = 0; prevAt = -1; scanOk = false; newN = 0; }
    };

    inline bool dead_row_copy(bool on, bool rowAlive, bool hadBody) { return rowAlive || (on && !hadBody); }

    struct HotDead { int32_t uid = 0, luid = 0, idx = -1, serial = 0; uint64_t raw = 0; };

    inline bool hot_dead_hand(bool on, bool dead, int how, bool bodyValid) { return on && dead && how == 2 && bodyValid; }

    inline std::string hot_dead_pack(const std::vector<HotDead>& v)
    {
        std::string s = "v1";
        for (const HotDead& h : v)
            s += "\n" + std::to_string(h.uid) + "\t" + std::to_string(h.luid) + "\t" + std::to_string(h.idx) + "\t" + std::to_string(h.serial) + "\t" + std::to_string(h.raw);
        return s;
    }

    inline std::vector<HotDead> hot_dead_unpack(const std::string& s)
    {
        std::vector<HotDead> out;
        if (s.compare(0, 2, "v1") != 0 || (s.size() > 2 && s[2] != '\n')) return out;
        size_t a = s.find('\n');
        while (a != std::string::npos)
        {
            size_t e = s.find('\n', a + 1);
            std::string l = s.substr(a + 1, e == std::string::npos ? std::string::npos : e - a - 1);
            a = e;
            long long f[5];
            size_t p = 0;
            bool ok = true;
            for (int i = 0; i < 5 && ok; ++i)
            {
                size_t t = l.find('\t', p);
                std::string w = l.substr(p, t == std::string::npos ? std::string::npos : t - p);
                ok = !w.empty() && w.find_first_not_of("-0123456789") == std::string::npos && (i == 4 ? t == std::string::npos : t != std::string::npos);
                if (ok) f[i] = std::stoll(w);
                p = t == std::string::npos ? l.size() : t + 1;
            }
            if (!ok) continue;
            HotDead h;
            h.uid = (int32_t)f[0]; h.luid = (int32_t)f[1]; h.idx = (int32_t)f[2]; h.serial = (int32_t)f[3]; h.raw = (uint64_t)f[4];
            out.push_back(h);
        }
        return out;
    }

    inline bool hot_dead_due(bool taken, double takenAt, double now) { return taken && now - takenAt > 30.0; }

    inline int dead_keep(bool on, const std::vector<std::pair<bool, uint64_t>>& v, std::vector<uint64_t>& out)
    {
        if (!on) return 0;
        int n = 0;
        for (auto& [dead, a] : v)
            if (dead && a) { out.push_back(a); ++n; }
        return n;
    }

    inline double r_tok(const std::string& e) { return !e.empty() && e[0] == 'r' ? std::atof(e.c_str() + 1) : 0.0; }

    inline int hp_scale_tok(const std::string& e)
    {
        if (e.size() != 2 || e[0] != 'h' || e[1] < '1' || e[1] > '6') return 0;
        int s = 1;
        for (int i = 0; i < e[1] - '0'; ++i) s *= 10;
        return s;
    }

    inline int hp_scale_of(const std::string& hdr)
    {
        int s = 100;
        for (size_t i = 0; i <= hdr.size();)
        {
            size_t j = hdr.find(';', i);
            if (j == std::string::npos) j = hdr.size();
            if (int t = hp_scale_tok(hdr.substr(i, j - i))) s = t;
            i = j + 1;
        }
        return s;
    }

    inline int hp_wire(float hp, float mh, bool scaled)
    {
        if (mh <= 0) return 0;
        const float f = std::clamp(hp / mh, 0.f, 1.f);
        return scaled ? (int)std::ceil(f * 10000.0) : (int)std::lround(f * 100);
    }

    inline double hp_want(int hp, int scale, double mh)
    {
        const double s = scale > 0 ? scale : 100;
        const double v = (std::min)(s, (double)hp) / s * mh - mh / (2 * s);
        return (std::max)(1.0, std::ceil(v));
    }

    inline int hp_pct(int hp, int scale) { return scale > 0 ? (int)((int64_t)hp * 100 / scale) : hp; }

    inline double radius_pick(bool ok, double r, double k, double fallback, double& lastGood)
    {
        if (ok) { lastGood = r * k; return lastGood; }
        return lastGood > 0 ? lastGood : fallback;
    }

    inline bool cli_gone(bool rhost, bool full, int gen, int nnGen, bool listed) { return rhost && full && gen < nnGen && !listed; }

    inline double far_keep_r(bool dead, double liveR, double deadR) { return dead ? deadR : liveR * 0.9; }

    inline bool far_out(bool on, double dist, double r) { return on && dist >= 0 && dist > r; }

    // Spawn gate for a host row: a copy beyond the keep radius is lost by the client engine at once, so it is not
    // spawned (a far live spawn held the single spawn slot 6 s and failed, npcp4 split 2026-11-10).
    inline bool spawn_far(bool on, bool alive, double dist, double liveR, double deadR) { return far_out(on, dist, far_keep_r(!alive, liveR, deadR)); }

    // A teleport that does not bring the copy inside the snap distance is not repeated every tick: the 2nd try is immediate,
    // then 2 s, 4 s, 8 s ... up to once a minute, until the copy is inside the distance again (fails back to 0).
    inline bool cover_near(double r, double err, bool held) { return r <= 0 || err <= (held ? 2.5 * r : r); }

    inline double tele_wait(int fails) { return fails < 2 ? 0.0 : std::min(60.0, std::pow(2.0, (double)std::min(fails, 12) - 1.0)); }

    // #32: should the "may be talked to" byte of a copy's AI state be written back to 1? cur = the byte now (-1 = unreadable).
    // Only a calm human copy: a mutant has no dialog, and a copy that fights on the host must keep answering as busy.
    inline bool talk_keep(bool human, bool combat, int cur) { return human && !combat && cur == 0; }

    // natvendsync (1.6.1): is a copy left to its own AI (no kin, no root lock, no host montage on a vendor)? A vendor follows the
    // host like any copy when the flag is on (live 2026-12-09: the guest's Sidorovich stood coughing while the host's sat at his
    // desk); other soft copies (how 3, kept NPCs) keep their own AI as before.
    inline bool soft_copy(int how, bool vend, bool vendSync) { return vend ? !vendSync : how == 3; }
    // While the local player talks or trades with a following vendor the game owns its body. +1 = let it go now, -1 = take it
    // back (dialog closed, or the vendor is soft again), 0 = no change.
    inline int vend_hand(bool follow, bool talking, bool held) { bool want = follow && talking; return want == held ? 0 : (want ? 1 : -1); }
    // Live 2026-12-09: the guest's GetInteractedActor drops to null for one tick about every 4 s while the player keeps looking at the
    // vendor; each drop took the body back (host montage restarted, snap to the host pose) and let it go again 70-130 ms later. The
    // body is only taken back once the player has looked away for kVendGrace s in a row; a following vendor that turns soft or a
    // dialog that starts is still handled at once.
    constexpr double kVendGrace = 0.5;
    // #124: a vendor the guest's own world does not have gets a created copy. Spawned as Nola_NpcCopy it has no NPC prototype,
    // so the game gives it no NPCComponent: no talk prompt, no dialog, no trade (live 2026-12-09, Icarus TraderNPC). Spawned from
    // the host row's NPC SID it is a full trader. Two tries, then the old copy, so a SID that never spawns does not leave no copy.
    constexpr int kVendNpcTries = 2;
    inline bool vend_spawn_npc(bool on, bool vendRow, bool haveNsid, int tries) { return on && vendRow && haveNsid && tries < kVendNpcTries; }
    // natzfinal: a copy of a host zombie spawned as Nola_NpcCopy (or its NPC SID) is no game zombie (IsZombie false): a body
    // shot kills it for good and it never gets up with the host one (live 2026-12-14, "zumbi=0"). The zombie spawn SIDs are
    // GeneralZombie_<faction>_Stormtrooper; spawned from that the copy is a real zombie (IsZombie/IsSpawnedAsZombie true).
    constexpr int kZombSpawnTries = 2;
    inline std::string zomb_spawn_sid(bool on, const std::string& nsid, int tries)
    {
        static const std::string pre = "GeneralZombie_", suf = "_Stormtrooper";
        if (!on || tries >= kZombSpawnTries || nsid.size() <= pre.size() || nsid.compare(0, pre.size(), pre) != 0) return {};
        if (nsid.size() > suf.size() && nsid.compare(nsid.size() - suf.size(), suf.size(), suf) == 0) return nsid;
        return nsid + suf;
    }
    inline int vend_hand_db(bool follow, bool talking, bool held, double lostFor)
    {
        if (held && follow && !talking && lostFor < kVendGrace) return 0;
        return vend_hand(follow, talking, held);
    }
    // #62 natvendanc: during an emission the guest's own AI ran Khors (Wild Island technician) off his spot while the host's Khors
    // stood still: a soft vendor (pair not confirmed) or a following vendor let go for a dialog is the local game's body, the local
    // emission reaction walked it away (the upgrade window closed on distance), the natsnap teleport put it back and the AI walked
    // it away again. A vendor body the local game owns is anchored once it is kVendAncCm from the spot of a host vendor that stands
    // still: back to the host spot and held without movement until the host's vendor moves or the body is the copy's again.
    // localAi = soft vendor, or a following vendor let go for a dialog. +1 = anchor now, +2 = held but walked off again (snap back),
    // -1 = release, 0 = no change.
    constexpr double kVendAncCm = 300.0;
    inline int vend_anchor(bool on, bool vendRow, bool localAi, bool hostMoving, double driftCm, bool held)
    {
        if (!on || !vendRow || !localAi) return held ? -1 : 0;
        if (held) return hostMoving ? -1 : (driftCm > kVendAncCm ? 2 : 0);
        return !hostMoving && driftCm > kVendAncCm ? 1 : 0;
    }

    // #74 natfoe: on the guest every copy is neutral to the local player (rel_zero) and natcopy copies have no vision and a
    // zero-stimulus threat, so no copy ever enters the local player's observer list (ECS slot +0x6c0, TArray of 0x24-byte
    // entries at +0x18). The threat indicator (white "noticed" semicircle, ThreatIndicator tick exe+0x6b48c8) and the red compass
    // markers both read that list, so neither showed for the joiner. The host marks a row kFoe when its NPC is alive, in threat
    // and focused on a player (its own player, a puppet or a remote target); the guest then registers the copy in its player's
    // observer list (the game's own add exe+0x7f6358, then the noticed flag set by obs_notice) and gives the pair an enemy relation while the
    // bit holds.
    constexpr uint32_t kFoe = 1u << 30;  // bit 29 is kZKd (zombie knockdown)
    inline bool foe_host(bool alive, bool inThreat, bool focusPlayer) { return alive && inThreat && focusPlayer; }
    // The relation the guest writes between a copy and the local player: kFoeRel while the host row is kFoe (bit 2 of natfoe),
    // else 0 (the old neutral rel_zero).
    constexpr int kFoeRel = -1000;
    inline int foe_rel(int natfoe, bool foe) { return (natfoe & 2) && foe ? kFoeRel : 0; }
    // The local player is uid 0 on host and joiner (DAT_149eda140); only 0xFFFFFFFF means "no player id". The relation write must
    // accept uid 0 (the old XSetRelation wrapper refused it, so bit 2 never wrote anything). While kFoe holds the pair gets kFoeRel;
    // when it ends the pair gets back the value read before the first write (not a forced 0).
    constexpr uint32_t kNoPid = 0xFFFFFFFFu;
    inline bool foe_pid_ok(uint32_t pid) { return pid != kNoPid; }
    inline int foe_rel_value(int want, int before) { return want ? want : before; }
    // natfoe bit 4: one diagnostic line per listed copy (the game's own hostility check + the gates it reads), on the first refresh.
    inline bool foe_probe_now(int natfoe, bool first, bool probed) { return (natfoe & 4) && !first && !probed; }
    // natfoe bit 8: the HUD hostility detour turns the game's "no" into "yes" only for the collector's call site, with the local player
    // as target and a copy natfoe listed as observer; every other call keeps the game's answer.
    inline bool foe_hud_force(int natfoe, bool orig, bool fromCollector, bool targetIsPlayer, bool listedCopy)
    {
        return (natfoe & 8) && !orig && fromCollector && targetIsPlayer && listedCopy;
    }
    // Observer refresh: +1 = add / refresh the copy in the local player's list now, -1 = take it out (the host row lost kFoe for
    // kFoeOff s, or bit 1 is off), 0 = nothing. kFoeEvery = refresh period while the bit holds.
    constexpr double kFoeEvery = 0.5, kFoeOff = 3.0;
    // HUD freshness (bit 16): the collector FUN_140693e2e drops an entry 40 s (DAT_149ede60c) after its first seen (+0x20), the compass
    // band 15 s (DAT_149ede6e0) after its last seen (+0x18); every refresh rewrites both, so a listed copy stays while kFoe holds.
    constexpr double kObsFirstWin = 40.0, kObsLastWin = 15.0;
    inline int foe_obs(int natfoe, bool foe, bool listed, double sinceRefresh, double sinceFoe)
    {
        if (!(natfoe & 1)) return listed ? -1 : 0;
        if (foe) return !listed || sinceRefresh >= kFoeEvery ? 1 : 0;
        return listed && sinceFoe >= kFoeOff ? -1 : 0;
    }

    // #129 natshield: the host's Burer (any mutant) raises a TelekineticShield actor whose GetOwnerActor is the NPC; the guest's
    // copy never raised one. The host marks the row kShield while that shield actor lives; the guest spawns the shield's class on
    // the copy on the rising edge and destroys it on the falling edge (kShieldOff s without the bit, so a dropped row does not
    // flicker it).
    constexpr uint32_t kShield = 1u << 31;  // last free row bit (the row prints fl with %u)
    constexpr double kShieldOff = 1.0;
    inline int shield_edge(bool on, bool hostBit, bool have, double sinceBit)
    {
        if (!on) return have ? -1 : 0;
        if (hostBit) return have ? 0 : 1;
        return have && sinceBit >= kShieldOff ? -1 : 0;
    }
    // natfoe crash guard (#74). The HUD collector FUN_140693e2e reads, for every entry of the local player's observer list, the
    // observer's slot +0x670 -> +0x38 -> +0x50 with no null check. A copy is added only while that chain answers (obs op 0 == 0), a
    // listed copy is kept only while it is LIVE with a body and the chain still answers (checked every client tick), and every path
    // that lets a copy go (release, park, dead hide, hot reload, entry erase) runs the steps of kTearOrder in order: the list entry
    // (and the enemy relation) leaves first, then the shield, and only then is the body freed, all in the same call.
    enum class Tear : int { ListOut = 0, ShieldOff = 1, BodyFree = 2 };
    constexpr Tear kTearOrder[3] = {Tear::ListOut, Tear::ShieldOff, Tear::BodyFree};
    inline int tear_pos(Tear t)
    {
        for (int i = 0; i < 3; ++i) if (kTearOrder[i] == t) return i;
        return -1;
    }
    inline bool foe_add_ok(int aiChk) { return aiChk == 0; }
    inline bool foe_keep(bool live, bool body, int aiChk) { return live && body && aiChk == 0; }
    // natbrfx (#129): Burer telekinesis on a joiner. The game applies the Burer's attacks to its target through the effect-type
    // dispatcher FUN_1425b7a3e (ObjEffects vtable +0x30): EEffectType DragWeapon (0x36) = disarm, KnockDown (0x33) / KnockDownPlayer
    // (0x34) / KnockDownAI (0x35) = push; the thrown object's damage goes through the damage core FUN_140c4c814 (natdmg). On the host
    // the joiner's target / puppet is not the local player, so DragWeapon only plays Obj::OnDragWeapon on the puppet and
    // KnockDownPlayer does nothing. The host relays the kind to that joiner (#NB:), the joiner replays it on its own player the way
    // the game does for the local player: FUN_1467cfdb0 (drag-weapon hands state, the weapon leaves the hands) and Obj.OnKnockDown.
    // Flag bits: 1 = disarm, 2 = knockdown, 4 = a Burer's hit on the puppet (thrown object) is forwarded like a hit on the target.
    constexpr int kBxDisarm = 1, kBxKnock = 2;
    inline int bx_kind(int effType)
    {
        if (effType == 0x36) return kBxDisarm;
        if (effType >= 0x33 && effType <= 0x35) return kBxKnock;
        return 0;
    }
    constexpr double kBxGap = 0.5;     // one event per view and kind per 0.5 s (a knockdown applies several effects at once)
    constexpr int64_t kBxKeepMs = 1500; // the host repeats an event in every snapshot this long; the joiner applies a seq once
    // Host: relay an effect that landed on a joiner's target / puppet? src = the effect's source entity (the attacker).
    inline bool bx_send(int natbrfx, int kind, uint32_t src, uint32_t hostPl, double sinceSame)
    {
        if (!kind || !(natbrfx & kind)) return false;
        if (src >= 0x8000000u || src == hostPl) return false;
        return sinceSame >= kBxGap;
    }
    // Joiner: 0 = skip, kBxDisarm / kBxKnock = apply. Never on a dead player, in the spawn protection, or with natdmg's apply gate
    // closed (cutscene, downed); disarm only with a weapon in the hands (the game's own case 0x36 checks the same).
    inline int bx_apply(int natbrfx, int kind, bool alive, bool gateOk, bool prot, bool weapon)
    {
        if (!kind || !(natbrfx & kind) || !alive || !gateOk || prot) return 0;
        if (kind == kBxDisarm && !weapon) return 0;
        return kind;
    }
    // natbrfx 4: a hit on a joiner's puppet is forwarded only when its attacker is a Burer the host lists (the thrown object hits the
    // visible puppet, not the target); other hits on the puppet keep their old handling.
    inline bool bx_pup_fwd(int natbrfx, bool onPuppet, bool atkBurer) { return (natbrfx & 4) && onPuppet && atkBurer; }
    // natvendsync 4: the seat hold only replaces walking (1) and nav walking (2, the guest's Sidorovich copy live 2026-12-09); none,
    // falling, swimming, flying and the game's custom modes (cover, scripted scenes) are left alone.
    inline bool seat_hold_from(int mode) { return mode == 1 || mode == 2; }
    // natvendsync 8: live 2026-12-09 the guest's Sidorovich floated over his chair, hips 73 cm above the host's with the same actor
    // spot, montage and movement mode. The host's AnimBP StateData had bSitting, bIsInContextualAction and bShouldDisableLegIK set
    // (the AI's sit action); the copy had all three clear, so its leg IK planted the feet and lifted the hips. Writing the three on the
    // copy put the hips at the host's height (-3051.5 on both) and they stayed. The host marks a vendor row whose AnimBP sits in a
    // contextual action (kSeat); the guest writes the three flags on its copy while it follows the host, and clears them when the
    // row loses kSeat (the host's vendor stood up).
    constexpr uint32_t kSeat = 1u << 14;
    // AnimHumanStateData (AnimInstanceHuman +StateData): offsets read live 2026-12-09 from the reflected struct
    constexpr int kSdCtx = 0x08, kSdNoLegIk = 0x0a, kSdSit = 0x15;
    inline bool host_seated(bool sitting, bool contextual) { return sitting && contextual; }
    // What the guest does with a vendor copy's three sit flags: 1 = write them set, -1 = clear them, 0 = leave alone.
    // isSet = the copy's flags are set now; ours = the mod set them (only those are cleared: a sit the game itself set is the game's).
    // Left alone while the local player talks / trades (the game owns the body then). Set again if the game cleared them.
    // Live 17:29 the host's own Sidorovich drops bSitting for ~2.3 s a few times a minute (contextual action and leg IK stay set);
    // clearing the copy then let its leg IK lift him and snap back. offFor = seconds since the row last carried kSeat: a following
    // copy is only cleared after kSeatOff s without it (a real stand-up), a soft copy or bit 8 off at once.
    constexpr double kSeatOff = 5.0;
    // A seated vendor (kSeat now, or within kSeatOff through a bSitting dip) is never let go to the guest's AI: live 17:39:55 the
    // released Sidorovich was moved from his chair onto the desk during the dialog.
    inline bool vend_seated(bool seatBit, bool rowSeat, double sinceSeat) { return seatBit && (rowSeat || sinceSeat < kSeatOff); }
    inline int seat_write(bool rowSeat, bool seatBit, bool follow, bool talking, bool isSet, bool ours, double offFor = 1e9)
    {
        if (talking) return 0;
        if (rowSeat && seatBit && follow) return isSet ? 0 : 1;
        if (seatBit && follow && offFor < kSeatOff) return 0;
        return ours && isSet ? -1 : 0;
    }
    // natdmg host capture: which hits on a joiner's puppet are forwarded. Dropped: no attacker (id >= 0x8000000), the host player
    // itself, bleeding (type 10 / source 19), or no recent send to that view (idle > 500 ms). There is no friend/foe check: a hit by
    // a friendly NPC is forwarded like any other, as the game applied it to the puppet (the same hit would land on the host's own player).
    enum DdDrop { kDdKeep = 0, kDdNoAtk, kDdHost, kDdBleed, kDdIdle };
    inline DdDrop dd_keep(uint32_t atk, uint32_t hostPl, int ty, int src, uint64_t idleMs)
    {
        if (atk >= 0x8000000u) return kDdNoAtk;
        if (atk == hostPl) return kDdHost;
        if (ty == 10 || src == 19) return kDdBleed;
        if (idleMs > 500) return kDdIdle;
        return kDdKeep;
    }
    // natpidchk: prototype ids of a host row and a local body (0 = unknown). Other = both known and different (not the same NPC);
    // same = both known and equal (a checked pair).
    inline bool pid_other(int host, int local) { return host > 0 && local > 0 && host != local; }
    inline bool pid_same(int host, int local) { return host > 0 && host == local; }
    // natpidchk: NPC identity. The SID string (Sidorovic, kit_0) decides when both sides read it; the prototype id only when a SID is
    // missing. Known = something to compare; other = two different NPCs; same = the same NPC.
    inline bool id_known(const std::string& hs, const std::string& ls, int hp, int lp) { return (!hs.empty() && !ls.empty()) || (hp > 0 && lp > 0); }
    inline bool id_other(const std::string& hs, const std::string& ls, int hp, int lp)
    {
        if (!hs.empty() && !ls.empty()) return hs != ls;
        return pid_other(hp, lp);
    }
    inline bool id_same(const std::string& hs, const std::string& ls, int hp, int lp)
    {
        if (!hs.empty() && !ls.empty()) return hs == ls;
        return pid_same(hp, lp) && lp > 0;
    }
    // Inside a building the local game keeps NPCs only up to 15 m (95 m outside). A body asked beyond that never comes: the request waits
    // in the offline world and turns into an extra NPC when the player walks there (live: 131 lost requests, 139 bodies for 34 on the host).
    inline bool out_of_reach(double d, double reach) { return reach > 0 && d > reach - 100; }
    // Is this body the late answer to a lost request? It has the class and SID that were asked (the plain copy has no SID), stands near
    // the spot, and is not an NPC the host knows (a plain copy gets any free local uid, so the same number on the host means nothing).
    inline bool late_match(double dist, bool sameClass, const std::string& askedSid, bool askedPlain, const std::string& bodySid, bool hostKnows)
    {
        return dist < 800 && sameClass && (askedPlain ? bodySid.empty() : !hostKnows && bodySid == askedSid);
    }
    // GeneralNPC_* is a template name many different NPCs share: it can deny a pair (id_other) but does not name one person, so a
    // search for "the same NPC under another uid" may not use it (live: the body of uid 2591 was given to the vendor row 3054, 13 m away)
    inline bool sid_generic(const std::string& s) { return s.rfind("GeneralNPC_", 0) == 0; }
    inline bool id_search(const std::string& hs, const std::string& ls, int hp, int lp)
    {
        return id_same(hs, ls, hp, lp) && (!sid_generic(hs) || pid_same(hp, lp));
    }
    // a local body's quest guid keeps it off the same-NPC search only when another host row sends that guid (live 13:49: Sidorovich 861
    // carried the guid of host row 863 itself and was skipped)
    inline bool qg_other_row(bool sent, int32_t owner, int32_t uid) { return sent && owner != uid; }
    // the row's N field: the host NPC SID, after the 21 fixed fields and the optional quest guid
    inline std::string nsid_field(const std::string& rec)
    {
        size_t p = 0;
        for (int i = 0; i < 21; ++i)
        {
            p = rec.find(',', p);
            if (p == std::string::npos) return std::string();
            ++p;
        }
        while (p < rec.size())
        {
            size_t e = rec.find(',', p);
            std::string f = rec.substr(p, e == std::string::npos ? std::string::npos : e - p);
            if (f.size() > 1 && f[0] == 'N')
            {
                bool ok = true;
                for (size_t k = 1; k < f.size() && ok; ++k) ok = std::isalnum(static_cast<unsigned char>(f[k])) || f[k] == '_';
                if (ok) return f.substr(1);
            }
            if (e == std::string::npos) break;
            p = e + 1;
        }
        return std::string();
    }

    enum class RowNpc { same, other, twice };
    inline RowNpc row_npc(bool on, bool hadRow, bool sameSnap, bool oldMut, const std::string& oldSid, bool newMut, const std::string& newSid)
    {
        if (!on || !hadRow || (oldMut == newMut && oldSid == newSid)) return RowNpc::same;
        return sameSnap ? RowNpc::twice : RowNpc::other;
    }
    // i94: one host uid can name several host actors over time (quest spawners and respawning waves give the uid of a dead NPC
    // to the next one, same class). The actor name number tells them apart. keep = this row belongs to the uid entry; route = this
    // row goes to the entry of its actor name (key nm_key); split = the uid entry holds another actor that is dead or this row is
    // dead: that entry moves to its own actor-name key (its corpse stays) and the uid starts a new entry for this row.
    enum class UidRow { keep, route, split };
    inline bool nm_real(const std::string& nm) { return !nm.empty() && nm != "0"; }
    inline UidRow uid_row(bool on, const std::string& oldNm, const std::string& newNm, bool sameSnap, bool oldDead, bool newDead, bool nmHasEntry)
    {
        if (!on || !nm_real(newNm)) return UidRow::keep;
        if (nmHasEntry) return UidRow::route;
        if (!nm_real(oldNm) || oldNm == newNm) return UidRow::keep;
        if (sameSnap) return UidRow::route;
        return (oldDead || newDead) ? UidRow::split : UidRow::keep;
    }
    // Host side of i94: rows that share one uid in a snapshot. The alive one keeps the uid (then the smallest actor name number,
    // so the pick is stable from snapshot to snapshot); every other row is sent with uid 0 and the client keys it by its actor name.
    struct UidRowIn { int32_t uid = 0; int64_t nm = 0; bool alive = false; bool ok = false; };
    inline std::vector<size_t> uid_dups(const std::vector<UidRowIn>& v)
    {
        std::vector<size_t> out;
        std::unordered_map<int32_t, size_t> best;
        for (size_t i = 0; i < v.size(); ++i)
        {
            if (!v[i].ok || !v[i].uid) continue;
            auto b = best.find(v[i].uid);
            if (b == best.end()) { best.emplace(v[i].uid, i); continue; }
            const UidRowIn& o = v[b->second];
            bool win = (v[i].alive != o.alive) ? v[i].alive : v[i].nm < o.nm;
            if (win) { out.push_back(b->second); b->second = i; }
            else out.push_back(i);
        }
        std::sort(out.begin(), out.end());
        return out;
    }
    inline std::string rec_uid0(const std::string& rec)
    {
        size_t c = rec.find(',');
        return c == std::string::npos ? rec : "0" + rec.substr(c);
    }
    // Same key as the client's ent_key(0, nm): a row without a uid is keyed by minus its actor name number.
    inline int32_t nm_key(const std::string& nm)
    {
        int32_t v = 0;
        for (char ch : nm) v = v * 10 + (ch - '0');
        return -std::max(1, v);
    }
    inline bool cls_other(bool on, int rowCls, int bodyCls) { return on && rowCls >= 0 && bodyCls != rowCls; }
    inline int32_t pick_uid(bool on, int32_t uid, bool hasLocal, int rowCls, int localCls) { return hasLocal && cls_other(on, rowCls, localCls) ? 0 : uid; }

    template <class MU, class MQ, class UidOf, class OtherRow, class ClsOf, class Live>
    inline typename MU::mapped_type local_find(bool clsBind, int32_t uid, int rowCls, const std::string& qg, bool qgOn, const MU& byUid, const MQ& byQg, UidOf uidOf, OtherRow otherRow, ClsOf clsOf, Live live, bool& viaQg, typename MU::mapped_type& lb)
    {
        auto bu = uid ? byUid.find(uid) : byUid.end();
        lb = bu != byUid.end() && bu->second && live(bu->second) ? bu->second : typename MU::mapped_type{};
        int32_t u = pick_uid(clsBind, uid, lb != typename MU::mapped_type{}, rowCls, lb ? clsOf(lb) : -1);
        return local_pick(u, qg, qgOn, byUid, byQg, uidOf, otherRow, viaQg, live);
    }

    // Playout delay of the kinematic copies. stale = age of the newest sample at the moment the next snapshot lands (s):
    // a render time older than that never runs out of samples. Each 2 s window takes its 3rd largest value (about p90 at 10 Hz,
    // so a rare lost snapshot is left to extrapolation) + 20 ms, and the delay moves half way up or a quarter way down.
    // q > 0 (natplq): the window takes the q quantile of all its values instead of the 3rd largest. At 60 Hz a 2 s window
    // holds ~120 values, so the 3rd largest is ~p97.5, close to a peak hold: one hitch set the delay for the next 2 s.
    struct Playout { double d = 0, top[3] = {0, 0, 0}, winAt = -1; int n = 0; double t = -1, at = -1; std::vector<double> win; };
    inline double playout_step(Playout& p, double stale, double now, double lo, double hi, double q = 0)
    {
        p.d = std::clamp(p.d, lo, hi);
        if (p.winAt < 0) p.winAt = now;
        double s = std::clamp(stale, 0.0, 2 * hi);
        for (int i = 0; i < 3; ++i)
            if (s > p.top[i]) { for (int j = 2; j > i; --j) p.top[j] = p.top[j - 1]; p.top[i] = s; break; }
        if (q > 0) p.win.push_back(s);
        if (++p.n >= 8 && now - p.winAt >= 2.0)
        {
            double base = p.top[2];
            if (q > 0 && !p.win.empty())
            {
                size_t k = (size_t)std::min<double>((double)p.win.size() - 1, std::floor(std::clamp(q, 0.0, 1.0) * (double)(p.win.size() - 1) + 0.5));
                std::nth_element(p.win.begin(), p.win.begin() + (std::ptrdiff_t)k, p.win.end());
                base = p.win[k];
            }
            p.win.clear();
            double tgt = std::clamp(base + 0.02, lo, hi);
            p.d += (tgt - p.d) * (tgt > p.d ? 0.5 : 0.25);
            if (p.d - lo < 0.001) p.d = lo;
            p.top[0] = p.top[1] = p.top[2] = 0; p.n = 0; p.winAt = now;
        }
        return p.d;
    }
    // One snapshot whose samples carry the time `recv` landed at `now`. A silence over 5 s or a sample time that jumps back
    // more than 0.5 s is a new session, a load or a clock rebase: start over. A small step back only re-anchors.
    inline double playout_feed(Playout& p, double recv, double now, double lo, double hi, double q = 0)
    {
        if (p.at >= 0 && (now - p.at > 5.0 || recv < p.t - 0.5)) p = Playout{};
        if (p.t >= 0 && recv > p.t + 0.001) playout_step(p, now - p.t, now, lo, hi, q);
        if (p.t < 0 || recv > p.t + 0.001 || recv < p.t - 0.001) { p.t = recv; p.at = now; }
        return std::clamp(p.d, lo, hi);
    }
    // The delay the copies really use glides to the target at `rate` seconds per second, so the render time
    // (now - delay) only runs a little slower or faster and never steps back.
    inline double playout_slew(double cur, double target, double dt, double rate = 0.1)
    {
        if (cur <= 0) return target;
        return cur + std::clamp(target - cur, -rate * dt, rate * dt);
    }

    struct StampClock { double win = 1e9, min = 1e9, at = 0, last = -1e9; };
    inline double stamp_base(const StampClock& c) { return std::min(c.min, c.win); }
    inline double stamp_age(StampClock& c, bool rel, double raw, double now, bool& same)
    {
        if (rel && now - c.last >= 2.0) { c.win = 1e9; c.min = 1e9; c.at = now; }
        c.last = now;
        c.win = std::min(c.win, raw);
        if (now - c.at >= (rel ? 2.0 : 10.0)) { c.min = c.win; c.win = 1e9; c.at = now; }
        same = !rel && raw > -0.05 && raw < 3.0;
        if (same) return std::max(0.0, raw);
        return std::clamp(raw - stamp_base(c) + 0.03, 0.0, 3.0);
    }
    inline double row_idle(bool rel, double now, double recv, double arrived) { return now - (rel ? arrived : recv); }
    inline bool stamp_step(bool rel, double base, double logged) { return rel && base < 1e8 && (logged > 1e8 || std::fabs(base - logged) > 0.5); }

    inline bool pick_garbage(bool garbage, bool unreachable) { return garbage || unreachable; }

    inline bool dead_local_is_body(bool on, bool hostAlive, bool hidForLive) { return !on || (!hostAlive && !hidForLive); }
    // a dead local body already hidden for a live host NPC is hidden again whenever it is found visible (the game's death sequence can unhide it after our hide)
    inline bool dead_live_rehide(bool hidForLive, bool hidden) { return hidForLive && !hidden; }
    inline bool vis_lost(bool live, bool shown, bool hostHid, bool corpsePending, bool actorHidden) { return live && shown && !hostHid && !corpsePending && actorHidden; }
    inline bool vis_nocopy(bool hostAlive, bool hasLiveCopy, double dist, double r) { return hostAlive && !hasLiveCopy && dist >= 0 && dist <= r; }

    // natzfinal (#68 #103 #104): vanilla zombie rules on both PCs. The game only knocks a zombie down (fake death: IsAlive false,
    // IsZombie still set) unless the kill reason is final (head shot); it gets up after ZombieLayingIdleTime (6 s). The host
    // keeps a knocked-down zombie as a live row with the kZKd bit (not a death); only a final death (zombie flag cleared) latches
    // the row dead. The client knocks its copy down the same way and lets it get up when the row stands again.
    inline constexpr uint32_t kZKd = 1u << 29;
    inline bool zkd_host(bool on, bool alive, bool zombie) { return on && !alive && zombie; }
    inline bool host_live(bool on, bool alive, bool zombie) { return alive || zkd_host(on, alive, zombie); }
    // client copy of a host zombie: what to do this tick
    enum ZkAct { ZK_NONE = 0, ZK_DOWN, ZK_HOLD, ZK_UP, ZK_WAIT, ZK_RESYNC };
    inline constexpr double kZkUpWait = 7.0;  // a knocked copy gets this long to get up by itself after the host zombie stood up
    // copyZomb: the copy is a game zombie (IsZombie) and so gets up by itself; a copy that is not (live 2026-12-14: a natcopy
    // of GeneralZombie_Military, "zumbi=0") stays down forever, so it is remade as soon as the host zombie stands, not 7 s later
    inline ZkAct zkd_client(bool on, bool rowKd, bool copyKd, bool copyAlive, double sinceRowUp, bool copyZomb = true)
    {
        if (!on) return ZK_NONE;
        if (rowKd) return copyKd ? ZK_HOLD : ZK_DOWN;
        if (!copyKd) return ZK_NONE;
        if (copyAlive) return ZK_UP;
        return (!copyZomb || sinceRowUp >= kZkUpWait) ? ZK_RESYNC : ZK_WAIT;
    }
    // the copy got up on its own (its local 6 s ran out first) while the host zombie still lies: knock it down again, at most
    // kZkTries times per knockdown
    inline constexpr double kZkReknock = 1.0;
    inline constexpr int kZkTries = 3;
    inline bool zk_reknock(bool copyAlive, double sinceDown, int tries) { return copyAlive && sinceDown >= kZkReknock && tries < kZkTries; }
    // the host logs a dead row whose NPC is alive again (Controller raise, a missed knockdown): checked every kZfGap s for kZfWatch s
    inline constexpr double kZfGap = 0.5, kZfWatch = 120.0;
    inline bool zf_check(bool on, bool mut, double sinceDead, double sinceCheck) { return on && !mut && sinceCheck >= kZfGap && sinceDead <= kZfWatch; }
    // a dead or knocked-down host row carries no new shots (#68: the corpse copy fired the host zombie's shots); on the client
    // a shot stamped after the copy's death or knockdown is dropped
    inline bool dead_row_shot(bool on, bool rowDown) { return !(on && rowDown); }
    inline bool dead_copy_shot(bool on, bool copyDown, double shotT, double downAt) { return !(on && copyDown && shotT > downAt); }

    inline constexpr double kCorpseSettle = 3.0;

    struct CorpseRestore
    {
        bool pending = false;
        double deadAt = -1;

        bool settled(bool locallyDead, double now)
        {
            if (!pending) return true;
            if (!locallyDead) { deadAt = -1; return false; }
            if (deadAt < 0) deadAt = now;
            return now - deadAt >= kCorpseSettle;
        }
    };

    inline bool dead_corpse_ok(bool on, float distCm, float halfHeightCm) { return !on || distCm <= 4.f * halfHeightCm; }

    inline bool dead_local_here(bool on, bool rowDead, bool hidden, bool quest, bool posOk, float distCm, float halfHeightCm)
    {
        if (!on || !rowDead) return true;
        if (hidden) return false;
        return quest || !posOk || dead_corpse_ok(true, distCm, halfHeightCm);
    }

    inline bool dead_far_rehide(bool hidForFar, bool hidden) { return hidForFar && !hidden; }

    inline bool released_dead_visible(int how, bool dead) { return !dead; }

    struct DeadMutantAudio
    {
        double deadSince = -1;
        bool stopped = false;

        bool due(bool localDead, double now)
        {
            if (stopped) return false;
            if (!localDead) { deadSince = -1; return false; }
            if (deadSince < 0) deadSince = now;
            return now - deadSince >= 3.0;
        }
    };

    inline Pt dead_row_pos(bool dead, const Pt& actor, const Pt& pelvis, bool pelvisOk) { return (dead && pelvisOk) ? pelvis : actor; }

    inline bool far_had_body(bool on, bool hadBody, bool farLost) { return hadBody && !(on && farLost); }

    inline bool host_dead_row(bool on, bool dead, double sinceDead, double natdead) { return !dead || on || sinceDead <= natdead; }

    inline bool host_row_drop(bool on, bool dead, double sinceDead, double natdead) { return !host_dead_row(on, dead, sinceDead, natdead); }
}
