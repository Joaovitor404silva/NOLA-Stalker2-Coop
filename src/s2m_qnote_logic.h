#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace s2m_qnote
{
    struct Row
    {
        std::string sid, quest;
    };

    inline std::string lower(std::string s)
    {
        for (auto& c : s)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        return s;
    }

    struct Table
    {
        std::unordered_map<std::string, Row> rows;

        int load(const std::string& text)
        {
            rows.clear();
            size_t p = 0;
            while (p < text.size())
            {
                size_t e = text.find('\n', p);
                if (e == std::string::npos) e = text.size();
                std::string ln = text.substr(p, e - p);
                p = e + 1;
                while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ' || ln.back() == '\t')) ln.pop_back();
                size_t a = ln.find('\t');
                if (a == std::string::npos || a == 0) continue;
                size_t b = ln.find('\t', a + 1);
                std::string sid = ln.substr(0, a);
                std::string quest = ln.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
                if (sid == "sid" || quest.empty()) continue;
                rows[lower(sid)] = Row{sid, quest};
            }
            return static_cast<int>(rows.size());
        }

        const Row* find(const std::string& sid) const
        {
            auto it = rows.find(lower(sid));
            return it == rows.end() ? nullptr : &it->second;
        }
    };

    inline bool push(std::vector<std::string>& queue, const std::string& sid, size_t cap)
    {
        if (queue.size() >= cap) return false;
        queue.push_back(sid);
        return true;
    }

    enum class Gate { other, local, copy };

    inline Gate gate(const Row* row, bool questMuted)
    {
        if (!row) return Gate::other;
        return questMuted ? Gate::copy : Gate::local;
    }
}
