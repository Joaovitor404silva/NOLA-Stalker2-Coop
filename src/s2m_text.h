#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

namespace nola_text
{
    enum class Lang : uint8_t {
#define L(code, name) code,
#include "s2m_text_lang.inc"
#undef L
        count_
    };
    inline constexpr size_t kLangCount = static_cast<size_t>(Lang::count_);
    struct Language { const char* code; const char* name; };
    inline constexpr Language kLanguages[] = {
#define L(code, name) {#code, name},
#include "s2m_text_lang.inc"
#undef L
    };
    static_assert(kLangCount == sizeof(kLanguages) / sizeof(kLanguages[0]));
    static_assert(static_cast<size_t>(Lang::en) == 0, "English must be first");

    enum class T : uint16_t {
#define X(id, ...) id,
#include "s2m_text_tab.inc"
#undef X
        count_
    };

    struct Row
    {
        const char* id;
        const char* t[kLangCount];
    };

    inline constexpr Row kRows[] = {
#define X(id, ...) {#id, {__VA_ARGS__}},
#include "s2m_text_tab.inc"
#undef X
    };

    inline constexpr size_t kCount = sizeof(kRows) / sizeof(kRows[0]);
    static_assert(kCount == static_cast<size_t>(T::count_), "text table and enum out of step");

    template <class S>
    inline Lang lang_of(const S& l)
    {
        if (l.size() < 2 || (l.size() > 2 && l[2] != '-' && l[2] != '_')) return Lang::en;
        auto fold = [](auto c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
        for (size_t i = 0; i < kLangCount; ++i)
            if (fold(l[0]) == kLanguages[i].code[0] && fold(l[1]) == kLanguages[i].code[1])
                return static_cast<Lang>(i);
        return Lang::en;
    }

    inline size_t lang_index(Lang l)
    {
        const auto i = static_cast<size_t>(l);
        return i < kLangCount ? i : static_cast<size_t>(Lang::en);
    }
    inline const char* lang_name(Lang l) { return kLanguages[lang_index(l)].name; }
    inline const char* get(T id, Lang l) { return kRows[static_cast<size_t>(id)].t[lang_index(l)]; }

    using Probe = std::wstring (*)();

    inline std::atomic<uint8_t> g_lang{0};
    inline std::atomic<bool> g_known{false};
    inline std::atomic<Probe> g_probe{nullptr};
    inline std::atomic<int64_t> g_last_ms{0};

    inline void set_probe(Probe p) { g_probe.store(p); }

    inline void force(Lang l)
    {
        g_probe.store(nullptr);
        g_lang.store(static_cast<uint8_t>(l));
        g_known.store(true);
    }

    inline int64_t steady_ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    inline void refresh()
    {
        Probe p = g_probe.load();
        if (!p) return;
        int64_t now = steady_ms();
        if (g_known.load() && now - g_last_ms.load() < 2000) return;
        g_last_ms.store(now);
        std::wstring l = p();
        if (l.empty()) return;
        g_lang.store(static_cast<uint8_t>(lang_of(l)));
        g_known.store(true);
    }

    inline Lang cur()
    {
        refresh();
        return static_cast<Lang>(g_lang.load());
    }

    inline std::string tx(T id) { return get(id, cur()); }
    inline std::string tx(T id, Lang l) { return get(id, l); }
}
