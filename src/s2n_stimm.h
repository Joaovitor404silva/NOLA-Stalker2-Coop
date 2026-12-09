#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace s2n_si
{
    constexpr uint32_t kNoEntity = 0x8000000u;
    constexpr int kTypes = 32;
    constexpr int kSources = 256;

    struct Gate
    {
        uint32_t mask[kSources] = {};
        int pairs = 0;

        void clear()
        {
            for (uint32_t& m : mask) m = 0;
            pairs = 0;
        }
        bool add(int ty, int src)
        {
            if (ty < 0 || ty >= kTypes || src < 0 || src >= kSources) return false;
            uint32_t bit = 1u << ty;
            if (!(mask[src] & bit)) { mask[src] |= bit; ++pairs; }
            return true;
        }
        bool has(uint8_t ty, uint8_t src) const { return ty < kTypes && (mask[src] & (1u << ty)) != 0; }
        bool hold(uint32_t atk, uint32_t plId, uint8_t ty, uint8_t src, int64_t now, int64_t until) const
        {
            return until > 0 && now < until && (atk >= kNoEntity || atk == plId) && has(ty, src);
        }
    };

    struct Stats
    {
        struct By { uint8_t ty = 0, src = 0; long n = 0; double dmg = 0; };
        long n = 0;
        double dmg = 0;
        std::vector<By> by;

        void add(uint8_t ty, uint8_t src, double d)
        {
            ++n;
            dmg += d;
            for (By& b : by)
                if (b.ty == ty && b.src == src) { ++b.n; b.dmg += d; return; }
            by.push_back({ty, src, 1, d});
        }
        std::string text() const
        {
            std::string o;
            for (const By& b : by)
            {
                char t[80];
                snprintf(t, sizeof t, "%s%u/%u x%ld (%.1f)", o.empty() ? "" : ", ", (unsigned)b.ty, (unsigned)b.src, b.n, b.dmg);
                o += t;
            }
            return o.empty() ? std::string("none") : o;
        }
    };
}
