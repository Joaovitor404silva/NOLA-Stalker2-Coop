#pragma once

#include <cmath>
#include <string>
#include <vector>

namespace b2
{
    // the per-player bubble runs only while the session has at most maxPlayers players (flag b2maxpl, default 2):
    // with more players the host keeps one bubble (the old behaviour: leash, ftfollow, no extra streaming sources)
    inline bool active(bool flag, int remotesUp, int maxPlayers) { return flag && remotesUp >= 0 && remotesUp + 1 <= maxPlayers; }
    inline bool distance_pull(bool bubble2, double eff, double base) { return !bubble2 || eff < base; }

    inline bool ft_follow(bool ftfollow, bool bubble2) { return ftfollow && !bubble2; }

    // cfall under bubble2: the fall is measured from the joiner's own last ground z (the host may stand 2 km away on
    // other terrain), and a joiner far from the host is put back on its own last ground spot, not beside the host.
    inline double cfall_ref_z(bool bubble2, double hostZ, bool hasGround, double groundZ) { return bubble2 && hasGround ? groundZ : hostZ; }
    inline bool cfall_to_host(bool bubble2, bool hasGround, double distM, double baseM) { return !bubble2 || !hasGround || distM <= baseM; }

    struct P
    {
        double x = 0, y = 0, z = 0;
    };

    struct PeerIn
    {
        int pid = -1;
        bool up = false;
        bool left = false;
        bool fresh = false;
        P pos;
    };

    struct Src
    {
        int pid = -1;
        P at;
        bool live = false;
    };

    enum class Op
    {
        spawn,
        move,
        drop
    };

    struct Act
    {
        Op op = Op::spawn;
        int pid = -1;
        P at;
        std::string why;
    };

    inline double d2(const P& a, const P& b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z); }

    inline bool finite(const P& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }

    inline std::vector<Act> plan(bool on, bool host, const std::vector<PeerIn>& peers, const std::vector<Src>& cur, double step, size_t cap)
    {
        std::vector<Act> out;
        auto peer_of = [&](int pid) -> const PeerIn* {
            for (const PeerIn& p : peers)
                if (p.pid == pid) return &p;
            return nullptr;
        };
        for (const Src& s : cur)
        {
            const PeerIn* p = peer_of(s.pid);
            const char* why = nullptr;
            if (!on) why = "bubble2 desligado";
            else if (!host) why = "nao sou host";
            else if (!p) why = "jogador sumiu da lista";
            else if (p->left) why = "jogador saiu";
            else if (!p->up) why = "jogador caiu";
            else if (!s.live) why = "fonte destruida pelo jogo";
            if (why) out.push_back({Op::drop, s.pid, s.at, why});
        }
        if (!on || !host) return out;
        size_t kept = 0;
        for (const Src& s : cur)
        {
            const PeerIn* p = peer_of(s.pid);
            if (p && p->up && !p->left && s.live) ++kept;
        }
        for (const PeerIn& p : peers)
        {
            if (p.pid < 0 || !p.up || p.left || !p.fresh || !finite(p.pos)) continue;
            const Src* have = nullptr;
            for (const Src& s : cur)
                if (s.pid == p.pid && s.live) have = &s;
            if (have)
            {
                if (d2(have->at, p.pos) > step * step) out.push_back({Op::move, p.pid, p.pos, "jogador andou"});
                continue;
            }
            if (kept >= cap) continue;
            ++kept;
            out.push_back({Op::spawn, p.pid, p.pos, "jogador novo"});
        }
        return out;
    }

    inline void apply(std::vector<Src>& cur, const std::vector<Act>& acts)
    {
        for (const Act& a : acts)
        {
            if (a.op == Op::drop)
            {
                for (size_t i = 0; i < cur.size(); i++)
                    if (cur[i].pid == a.pid)
                    {
                        cur.erase(cur.begin() + (long long)i);
                        break;
                    }
                continue;
            }
            bool found = false;
            for (Src& s : cur)
                if (s.pid == a.pid)
                {
                    s.at = a.at;
                    s.live = true;
                    found = true;
                }
            if (!found) cur.push_back({a.pid, a.at, true});
        }
    }
}
