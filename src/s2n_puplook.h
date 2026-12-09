#pragma once
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

namespace s2npl
{
#include "s2n_puplook_tab.inc"

    constexpr int kBodySlot = 6;
    constexpr int kStableReads = 2;
    constexpr int kSettleTries = 8;
    constexpr int kRedoMax = 3;

    inline bool sid_ok(const std::string& s)
    {
        if (s.empty() || s.size() > 95) return false;
        for (char c : s)
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
        return true;
    }

    inline std::string body_sid(const std::string& worn, int slot = kBodySlot)
    {
        size_t p = 0;
        while (p < worn.size())
        {
            size_t e = worn.find(',', p);
            std::string t = worn.substr(p, e == std::string::npos ? std::string::npos : e - p);
            p = e == std::string::npos ? worn.size() : e + 1;
            size_t q = t.find('=');
            if (q == std::string::npos || q == 0) continue;
            char* end = nullptr;
            long s = std::strtol(t.c_str(), &end, 10);
            if (end != t.c_str() + q || s != slot) continue;
            std::string sid = t.substr(q + 1);
            return sid_ok(sid) ? sid : std::string();
        }
        return "";
    }

    inline std::string armor_gen(const std::string& armor)
    {
        if (!sid_ok(armor)) return "";
        for (const auto& r : kArmorGen)
            if (armor == r.armor) return r.gen;
        return "";
    }

    inline std::string gen_sid(const std::string& gen)
    {
        size_t sl = gen.find('/');
        return sl == std::string::npos ? std::string() : gen.substr(0, sl);
    }

    enum class Act { keep, capture, roll, apply };
    struct Step
    {
        Act act = Act::keep;
        std::string sid;
    };

    inline Step plan(bool on, const std::string& curSid, const std::string& curPicks, const std::string& wantSid, const std::string& savedGen)
    {
        Step s;
        if (!on || curSid.empty() || curPicks.empty()) return s;
        std::string have = gen_sid(savedGen);
        s.sid = !wantSid.empty() ? wantSid : (!have.empty() ? have : curSid);
        if (have == s.sid)
        {
            s.act = curSid + "/" + curPicks == savedGen ? Act::keep : Act::apply;
            return s;
        }
        s.act = curSid == s.sid ? Act::capture : Act::roll;
        return s;
    }

    struct Settle
    {
        std::string cand;
        int stable = 0, tries = 0;
    };

    inline bool settle(Settle& S, const std::string& now)
    {
        ++S.tries;
        if (!now.empty() && now == S.cand) ++S.stable;
        else { S.cand = now; S.stable = 1; }
        return !S.cand.empty() && (S.stable >= kStableReads || S.tries >= kSettleTries);
    }

    inline bool retry(int miss, int tries) { return miss > 0 && tries < kSettleTries; }

    inline bool redo_ok(int redo) { return redo < kRedoMax; }

    inline bool look_wait(bool on, bool sameBody, int code) { return on && (!sameBody || code == 1 || code == 2 || code == 6); }

    inline bool far_fresh(bool on, bool hasLook, bool bodyChanged) { return !hasLook || (on && bodyChanged); }

    struct FarMeshRow
    {
        std::string_view path;
        std::string_view materials;
        bool visible;
    };

    inline std::optional<FarMeshRow> far_mesh_row(std::string_view line)
    {
        if (line.size() < 4 || line[1] != '|' || (line[0] != '0' && line[0] != '1')) return std::nullopt;
        size_t end = line.find('|', 2);
        if (end == std::string_view::npos || end == 2) return std::nullopt;
        return FarMeshRow{line.substr(2, end - 2), line.substr(end + 1), line[0] == '1'};
    }

    inline std::string far_mesh_row(const std::string& path, bool visible)
    {
        return (visible ? "1|" : "0|") + path + "|";
    }
}
