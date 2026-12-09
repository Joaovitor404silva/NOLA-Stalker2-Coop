#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace wvoice
{
    constexpr double kPoll = 0.2;
    constexpr double kFlush = 0.2;
    constexpr double kSnap = 0.1;
    constexpr double kTick = 0.1;
    constexpr double kGap = 1.5;
    constexpr double kHoldDef = kPoll + kFlush + kSnap + kTick;

    inline bool cut(double pos, double len, double blend, double poll = kPoll)
    {
        if (!(len > 0) || pos < 0) return false;
        return pos < len - (blend > 0 ? blend : 0) - 2 * poll;
    }

    inline std::string leaf(std::string_view p)
    {
        size_t sl = p.rfind('/');
        std::string_view t = sl == std::string_view::npos ? p : p.substr(sl + 1);
        size_t d = t.find('.');
        return std::string(d == std::string_view::npos ? t : t.substr(0, d));
    }

    inline bool gap_cap(bool hasLast, double sinceLast, bool stopOn, bool sameLeaf)
    {
        return hasLast && sinceLast < kGap && !(stopOn && !sameLeaf);
    }

    enum class Own { play, mute, hold };

    inline Own own_gate(bool ownOn, bool ownSpeaks, bool copyCtx, bool held)
    {
        if (!ownOn) return Own::play;
        if (ownSpeaks) return Own::mute;
        if (copyCtx && !held) return Own::hold;
        return Own::play;
    }

    struct Held
    {
        std::string nm, pl, lf;
        double n = 0;
        double due = 0;
    };

    inline void hold_put(std::vector<Held>& q, Held h)
    {
        for (auto it = q.begin(); it != q.end();)
            it = it->nm == h.nm ? q.erase(it) : it + 1;
        if (q.size() >= 16) q.erase(q.begin());
        q.push_back(std::move(h));
    }

    inline bool hold_cancel(std::vector<Held>& q, const std::string& nm, const std::string& lf)
    {
        bool hit = false;
        for (auto it = q.begin(); it != q.end();)
        {
            if (it->nm == nm && it->lf == lf)
            {
                it = q.erase(it);
                hit = true;
            }
            else ++it;
        }
        return hit;
    }

    inline std::vector<Held> hold_due(std::vector<Held>& q, double now)
    {
        std::vector<Held> out;
        for (auto it = q.begin(); it != q.end();)
        {
            if (now >= it->due - 1e-9)
            {
                out.push_back(*it);
                it = q.erase(it);
            }
            else ++it;
        }
        return out;
    }
}
