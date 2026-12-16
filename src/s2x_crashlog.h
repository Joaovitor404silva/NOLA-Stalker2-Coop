#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace s2cl
{
    struct Mod
    {
        const char* name = nullptr;
        uint64_t base = 0, lo = 0, hi = 0;
    };

    constexpr int kMaxHits = 24;
    constexpr int kScanWords = 4096;
    constexpr int kMaxLines = 8;

    inline int mod_of(uint64_t a, const Mod* m, int n)
    {
        for (int i = 0; i < n; ++i)
            if (m[i].hi > m[i].lo && a >= m[i].lo && a < m[i].hi) return i;
        return -1;
    }

    inline int where(char* o, size_t cap, uint64_t a, const Mod* m, int n)
    {
        int k = mod_of(a, m, n);
        if (k < 0) return std::snprintf(o, cap, "0x%llx", (unsigned long long)a);
        return std::snprintf(o, cap, "%s+0x%llx", m[k].name, (unsigned long long)(a - m[k].base));
    }

    inline const char* access(uint64_t rw)
    {
        return rw == 0 ? "read" : rw == 1 ? "write" : rw == 8 ? "execute" : "access";
    }

    inline int hits(const uint64_t* words, int nwords, const Mod* m, int n, uint64_t* out, int cap)
    {
        int k = 0;
        for (int i = 0; i < nwords && k < cap; ++i)
            if (mod_of(words[i], m, n) >= 0) out[k++] = words[i];
        return k;
    }

    struct Seen
    {
        uint64_t ip[kMaxLines] = {};
        int n = 0;
    };

    inline bool take(Seen& s, uint64_t ip)
    {
        for (int i = 0; i < s.n; ++i)
            if (s.ip[i] == ip) return false;
        if (s.n >= kMaxLines) return false;
        s.ip[s.n++] = ip;
        return true;
    }

    inline int line(char* o, size_t cap, uint64_t rw, uint64_t addr, uint64_t ip, unsigned tid, bool game, const uint64_t* stackHits, int nh,
                    const Mod* m, int n)
    {
        if (!o || cap == 0) return 0;
        size_t k = 0;
        auto put = [&](int r) {
            if (r > 0) k += (size_t)r;
            if (k >= cap) k = cap - 1;
        };
        char w[96];
        where(w, sizeof w, ip, m, n);
        put(std::snprintf(o, cap, "NOLA crashlog: access violation (%s 0x%llx) at %s, thread %u%s; first chance, the last line before a crash is the crash; return addresses on the stack:",
                          access(rw), (unsigned long long)addr, w, tid, game ? " (game thread)" : ""));
        for (int i = 0; i < nh && k + 1 < cap; ++i)
        {
            where(w, sizeof w, stackHits[i], m, n);
            put(std::snprintf(o + k, cap - k, " %s", w));
        }
        if (nh == 0 && k + 1 < cap) put(std::snprintf(o + k, cap - k, " none"));
        return (int)k;
    }
}
