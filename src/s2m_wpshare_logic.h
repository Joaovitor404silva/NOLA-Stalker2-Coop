#pragma once
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

// Player map pins (EMarkerType 5..9). The snapshot carries them as #WP.
// Local copies use uids in [kUidBase, kUidBase + kSlots), clear of the compass range.
namespace wpsh
{
    constexpr uint8_t kTypeMin = 5;
    constexpr uint8_t kTypeMax = 9;
    constexpr uint8_t kVisible = 3;
    constexpr int kViews = 4;
    constexpr int kSlots = 64;
    constexpr uint32_t kCompassBase = 0x0BB00000u;
    constexpr int kCompassN = 4;
    constexpr uint32_t kUidBase = kCompassBase + 0x10000u;
    constexpr uint32_t kUidNoObject = 0x8000000u;
    constexpr uint32_t kUidReserved = 0xfffffff0u;
    constexpr double kMoveCm = 100.0;

    static_assert(kUidBase >= kUidNoObject, "shared pins must not alias a game object");
    static_assert(kUidBase >= kCompassBase + kCompassN, "shared pins must not alias the compass marker");
    static_assert(kUidBase + kSlots < kUidReserved, "shared pins must stay below the reserved uid range");

    struct Pin
    {
        int32_t uid = 0;
        uint8_t type = 0;
        double x = 0, y = 0, z = 0;
    };

    struct Want
    {
        int view = -1;
        Pin pin;
    };

    struct Slot
    {
        bool used = false;
        int view = -1;
        int32_t remote = 0;
        uint8_t type = 0;
        double x = 0, y = 0, z = 0;
    };

    enum class Act : uint8_t { Add, Move, Del };

    struct Op
    {
        Act act = Act::Add;
        int slot = -1;
        int view = -1;
        int32_t remote = 0;
        uint8_t type = 0;
        double x = 0, y = 0, z = 0;
        bool have = false;
    };

    inline bool player_type(uint8_t t) { return t >= kTypeMin && t <= kTypeMax; }
    inline uint8_t visible_state(uint8_t st) { return st < kVisible ? kVisible : st; }

    inline bool ours(int32_t uid)
    {
        uint32_t u = static_cast<uint32_t>(uid);
        return u >= kUidBase && u < kUidBase + static_cast<uint32_t>(kSlots);
    }

    inline bool compass_uid(int32_t uid)
    {
        uint32_t u = static_cast<uint32_t>(uid);
        return u >= kCompassBase && u < kCompassBase + static_cast<uint32_t>(kCompassN);
    }

    inline bool skip_uid(int32_t uid) { return ours(uid) || compass_uid(uid); }
    inline int32_t uid_for(int slot) { return static_cast<int32_t>(kUidBase + static_cast<uint32_t>(slot)); }
    inline int slot_of(int32_t uid) { return ours(uid) ? static_cast<int>(static_cast<uint32_t>(uid) - kUidBase) : -1; }

    inline bool near_pin(double ax, double ay, double az, double bx, double by, double bz)
    {
        double dx = ax - bx, dy = ay - by, dz = az - bz;
        return dx * dx + dy * dy + dz * dz <= kMoveCm * kMoveCm;
    }

    inline std::string encode(std::vector<Pin> pins)
    {
        std::vector<Pin> keep;
        keep.reserve(pins.size());
        for (const Pin& p : pins)
        {
            if (!player_type(p.type) || skip_uid(p.uid) || !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) continue;
            bool replaced = false;
            for (Pin& q : keep)
                if (q.uid == p.uid) { q = p; replaced = true; break; }
            if (!replaced) keep.push_back(p);
        }
        std::sort(keep.begin(), keep.end(), [](const Pin& a, const Pin& b) { return a.uid < b.uid; });
        std::string o;
        int32_t prev = 0;
        bool any = false;
        for (const Pin& p : keep)
        {
            if (any && p.uid == prev) continue;
            char buf[80];
            std::snprintf(buf, sizeof buf, "%s%d,%u,%lld,%lld,%lld", any ? ";" : "", p.uid, static_cast<unsigned>(p.type),
                static_cast<long long>(std::llround(p.x)), static_cast<long long>(std::llround(p.y)), static_cast<long long>(std::llround(p.z)));
            o += buf;
            prev = p.uid;
            any = true;
        }
        return any ? o : "0";
    }

    inline bool parse_i32(std::string_view s, int32_t& o)
    {
        if (s.empty() || s.size() > 16) return false;
        char b[24];
        std::memcpy(b, s.data(), s.size());
        b[s.size()] = 0;
        char* e = nullptr;
        long v = std::strtol(b, &e, 10);
        if (!e || e == b || *e) return false;
        if (v < INT32_MIN || v > INT32_MAX) return false;
        o = static_cast<int32_t>(v);
        return true;
    }

    inline bool parse_f64(std::string_view s, double& o)
    {
        if (s.empty() || s.size() > 32) return false;
        char b[40];
        std::memcpy(b, s.data(), s.size());
        b[s.size()] = 0;
        char* e = nullptr;
        double v = std::strtod(b, &e);
        if (!e || e == b || *e || !std::isfinite(v)) return false;
        o = v;
        return true;
    }

    inline bool split5(std::string_view part, std::string_view f[5])
    {
        size_t i = 0;
        for (int n = 0; n < 5; ++n)
        {
            size_t c = part.find(',', i);
            if (n < 4)
            {
                if (c == std::string_view::npos) return false;
                f[n] = part.substr(i, c - i);
                i = c + 1;
            }
            else
            {
                if (c != std::string_view::npos) return false;
                f[n] = part.substr(i);
            }
            if (f[n].empty()) return false;
        }
        return true;
    }

    inline bool decode(std::string_view s, std::vector<Pin>& out)
    {
        out.clear();
        if (s.empty() || s == "0") return true;
        size_t i = 0;
        while (i < s.size())
        {
            size_t e = s.find(';', i);
            if (e == std::string_view::npos) e = s.size();
            std::string_view part = s.substr(i, e - i);
            i = e < s.size() ? e + 1 : s.size();
            if (part.empty()) return false;
            std::string_view f[5];
            int32_t uid = 0;
            int32_t type = 0;
            double x = 0, y = 0, z = 0;
            if (!split5(part, f) || !parse_i32(f[0], uid) || !parse_i32(f[1], type) || !parse_f64(f[2], x) || !parse_f64(f[3], y) || !parse_f64(f[4], z))
                return false;
            if (type < 0 || type > 255 || !player_type(static_cast<uint8_t>(type)) || skip_uid(uid)) return false;
            Pin p{uid, static_cast<uint8_t>(type), x, y, z};
            bool replaced = false;
            for (Pin& q : out)
                if (q.uid == p.uid) { q = p; replaced = true; break; }
            if (!replaced) out.push_back(p);
        }
        return true;
    }

    inline bool tag_pay(std::string_view x1, std::string& out)
    {
        const std::string_view key = "#WP:";
        size_t p = x1.find(key);
        if (p == std::string_view::npos) return false;
        size_t b = p + key.size();
        size_t e = x1.find('#', b);
        out.assign(x1.substr(b, e == std::string_view::npos ? std::string_view::npos : e - b));
        return true;
    }

    inline std::vector<Op> plan(const std::array<Slot, kSlots>& slots, const std::array<bool, kSlots>& live, const std::vector<Want>& want, int* dropped)
    {
        if (dropped) *dropped = 0;
        std::array<bool, kSlots> keep{};
        std::vector<Op> ops;
        for (int i = 0; i < kSlots; ++i)
            if (live[i] && !slots[i].used)
                ops.push_back({Act::Del, i, -1, 0, 0, 0, 0, 0, true});
        for (const Want& w : want)
        {
            if (w.view < 0 || w.view >= kViews || !player_type(w.pin.type) || skip_uid(w.pin.uid)) continue;
            int found = -1;
            for (int i = 0; i < kSlots; ++i)
                if (slots[i].used && slots[i].view == w.view && slots[i].remote == w.pin.uid) { found = i; break; }
            if (found >= 0)
            {
                keep[found] = true;
                bool typeCh = slots[found].type != w.pin.type;
                bool moved = !near_pin(slots[found].x, slots[found].y, slots[found].z, w.pin.x, w.pin.y, w.pin.z);
                if (typeCh || !live[found])
                {
                    if (live[found]) ops.push_back({Act::Del, found, slots[found].view, slots[found].remote, slots[found].type, slots[found].x, slots[found].y, slots[found].z, true});
                    ops.push_back({Act::Add, found, w.view, w.pin.uid, w.pin.type, w.pin.x, w.pin.y, w.pin.z, false});
                }
                else if (moved)
                    ops.push_back({Act::Move, found, w.view, w.pin.uid, w.pin.type, w.pin.x, w.pin.y, w.pin.z, true});
                continue;
            }
            int free = -1;
            for (int i = 0; i < kSlots; ++i)
                if (!slots[i].used && !keep[i]) { free = i; break; }
            if (free < 0)
            {
                if (dropped) ++*dropped;
                continue;
            }
            keep[free] = true;
            ops.push_back({Act::Add, free, w.view, w.pin.uid, w.pin.type, w.pin.x, w.pin.y, w.pin.z, false});
        }
        for (int i = 0; i < kSlots; ++i)
            if (slots[i].used && !keep[i])
                ops.push_back({Act::Del, i, slots[i].view, slots[i].remote, slots[i].type, slots[i].x, slots[i].y, slots[i].z, live[i]});
        return ops;
    }
}
