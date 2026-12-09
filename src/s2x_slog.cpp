#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "s2x_slog.h"

namespace x0::slog
{
    namespace
    {
        constexpr size_t kKeep = 5;                    // session log files kept, the running one included
        constexpr size_t kKeepRep = 20;                // report files kept
        constexpr uint64_t kCap = 64ull << 20;         // one session file; the session goes on in a new part
        constexpr size_t kHead = 64 << 10, kTail = 4 << 20;  // what a report carries of the session
        constexpr size_t kNames = 4096, kPending = 200;

        bool digit(char c) { return c >= '0' && c <= '9'; }
        bool word(char c) { return ((unsigned char)c < 0x80 && std::isalnum((unsigned char)c) != 0) || c == '_'; }  // ASCII only: a name next to UTF-8 punctuation is still masked
        bool hexd(char c) { return digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
        char low(char c) { return (char)std::tolower((unsigned char)c); }
        bool sep(char c) { return c == '\\' || c == '/'; }

        // length of an IPv4 dotted quad starting at i (4 groups of 1-3 digits, each <= 255), 0 when it is not one
        size_t ipv4_at(std::string_view s, size_t i)
        {
            size_t p = i;
            for (int g = 0; g < 4; ++g)
            {
                size_t d = 0;
                int v = 0;
                while (p < s.size() && digit(s[p]) && d < 3) { v = v * 10 + (s[p] - '0'); ++p; ++d; }
                if (d == 0 || v > 255) return 0;
                if (g < 3)
                {
                    if (p >= s.size() || s[p] != '.') return 0;
                    ++p;
                }
            }
            if (p < s.size() && (digit(s[p]) || (s[p] == '.' && p + 1 < s.size() && digit(s[p + 1])))) return 0;  // 5 groups or a longer number: a version, not an address
            return p - i;
        }
        // length of an IPv6 address starting at i: groups of 1-4 hex digits and ':' only, with a "::" or exactly 8 groups.
        // A clock time (02:23:16) or a MAC has neither; a C++ name (x0::log) has letters that are not hex.
        size_t ipv6_at(std::string_view s, size_t i)
        {
            size_t p = i, groups = 0, colons = 0;
            bool dbl = false;
            while (p < s.size())
            {
                size_t d = 0;
                while (p < s.size() && hexd(s[p]) && d < 5) { ++p; ++d; }
                if (d > 4) return 0;
                if (d) ++groups;
                if (p < s.size() && s[p] == ':')
                {
                    if (p + 1 < s.size() && s[p + 1] == ':') { if (dbl) return 0; dbl = true; colons += 2; p += 2; continue; }
                    if (d == 0 || p + 1 >= s.size() || !hexd(s[p + 1])) break;
                    ++colons; ++p;
                    continue;
                }
                break;
            }
            if (colons < 2 || groups > 8 || !(dbl || groups == 8) || (dbl && groups == 0 && p - i < 3)) return 0;
            if (p < s.size() && s[p] == '.')
            {
                // ::ffff:203.0.113.5 : the last group is the first number of an IPv4 tail
                size_t g = p;
                while (g > i && digit(s[g - 1])) --g;
                if (g > i && s[g - 1] == ':')
                    if (size_t n4 = ipv4_at(s, g)) return g + n4 - i;
            }
            if (p < s.size() && word(s[p])) return 0;
            return p - i;
        }
        size_t digits_at(std::string_view s, size_t i)
        {
            size_t p = i;
            while (p < s.size() && digit(s[p])) ++p;
            return p - i;
        }
        // words of the log itself: a player called "host" or "on" must not wipe them out of every line
        bool stop_word(std::string_view n)
        {
            static const char* const k[] = {"host", "client", "nola", "relay", "steam", "lobby", "peer", "peers", "player", "players", "user", "users", "friend", "friends",
                                            "npc", "npcs", "the", "and", "not", "true", "false", "null", "none", "unknown", "name", "names", "copy", "copies", "save", "game",
                                            "on", "off", "up", "down", "ok", "of", "to", "in", "is", "at", "it", "no", "id", "hp", "ms", "x0", "ai", "ui", "fx", "vs", "me", "my",
                                            "or", "by", "an", "as", "be", "do", "go", "if", "so", "we", "you", "he", "s2", "cm", "hz", "kb", "mb"};
            for (auto* w : k)
            {
                size_t l = std::char_traits<char>::length(w);
                if (l == n.size() && std::equal(n.begin(), n.end(), w, [](char a, char b) { return low(a) == b; })) return true;
            }
            return false;
        }

        struct St
        {
            std::mutex mu;
            std::vector<std::string> names;
            std::vector<std::string> pending;  // lines that came before set_dir
            std::wstring dir, base, path, rep_path, rep_stamp;
            std::string role = "x", rep_head;
            HANDLE f = INVALID_HANDLE_VALUE;
            uint64_t size = 0;
            bool tried = false, dir_set = false, def_names = false;
            double rep_at = -1;
            int rep_n = 0, part = 1, rep_same = 0;
        };
        St& S()
        {
            static St* s = new St;  // never destroyed: threads may still log while the DLL goes away
            return *s;
        }

        std::wstring widen(std::string_view s)
        {
            if (s.empty()) return {};
            int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
            std::wstring w((size_t)std::max(n, 0), L'\0');
            if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
            return w;
        }
        std::string narrow(std::wstring_view w)
        {
            if (w.empty()) return {};
            int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
            std::string s((size_t)std::max(n, 0), '\0');
            if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
            return s;
        }
        std::wstring stamp()
        {
            SYSTEMTIME t;
            GetLocalTime(&t);
            wchar_t b[40];
            swprintf_s(b, L"%04d%02d%02d_%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
            return b;
        }
        std::wstring default_dir()
        {
            wchar_t e[1024];
            DWORD n = GetEnvironmentVariableW(L"S2_BRIDGE", e, 1024);
            std::wstring d = (n > 0 && n < 1024) ? std::wstring(e) : std::wstring(L"C:\\nola_bridge\\");
            if (d.back() != L'\\' && d.back() != L'/') d += L'\\';
            return d;
        }
        // caller holds mu
        void learn(St& s, std::string_view name)
        {
            while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.remove_prefix(1);
            while (!name.empty() && (name.back() == ' ' || name.back() == '\t' || name.back() == '\r' || name.back() == '\n')) name.remove_suffix(1);
            if (name.size() < 2 || name.size() > 128 || name == "?" || stop_word(name)) return;
            for (auto& n : s.names)
                if (n.size() == name.size() && std::equal(n.begin(), n.end(), name.begin(), [](char a, char b) { return low(a) == low(b); })) return;
            if (s.names.size() < kNames) s.names.emplace_back(name);
        }
        // caller holds mu: this PC's names, in every spelling the mod prints them
        void default_names(St& s)
        {
            if (s.def_names) return;
            s.def_names = true;
            wchar_t b[300];
            DWORD n = 300;
            if (GetComputerNameW(b, &n) && n >= 2) learn(s, narrow(std::wstring_view(b, n)));
            for (COMPUTER_NAME_FORMAT f : {ComputerNameDnsHostname, ComputerNameDnsFullyQualified, ComputerNamePhysicalDnsHostname})
            {
                n = 300;
                if (!GetComputerNameExW(f, b, &n) || n < 2) continue;
                learn(s, narrow(std::wstring_view(b, n)));
                std::string a;  // LAN discovery sends the name with every non-ASCII character as '?'
                for (DWORD i = 0; i < n; ++i) a += (b[i] > 0 && b[i] < 0x80) ? (char)b[i] : '?';
                learn(s, a);
            }
            n = GetEnvironmentVariableW(L"USERNAME", b, 300);
            if (n >= 2 && n < 300) learn(s, narrow(std::wstring_view(b, n)));
        }
        // keep the newest `keep` files that match, by name (the time stamp is in the name)
        void prune(const std::wstring& dir, const wchar_t* pat, size_t keep)
        {
            std::vector<std::wstring> v;
            WIN32_FIND_DATAW fd;
            HANDLE h = FindFirstFileW((dir + pat).c_str(), &fd);
            if (h == INVALID_HANDLE_VALUE) return;
            do v.emplace_back(fd.cFileName); while (FindNextFileW(h, &fd));
            FindClose(h);
            std::sort(v.begin(), v.end());
            for (size_t i = 0; i + keep < v.size(); ++i) DeleteFileW((dir + v[i]).c_str());
        }
        // caller holds mu
        bool open_file(St& s, const std::wstring& path, bool fresh)
        {
            if (s.f != INVALID_HANDLE_VALUE) CloseHandle(s.f);
            s.path = path;
            s.size = 0;
            s.f = CreateFileW(s.path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (s.f == INVALID_HANDLE_VALUE) return false;
            LARGE_INTEGER z{};
            if (GetFileSizeEx(s.f, &z)) s.size = (uint64_t)z.QuadPart;
            SetEnvironmentVariableW(L"NOLA_SLOG_FILE", s.path.c_str());
            if (fresh && s.size == 0)
            {
                static const char kHdr[] = "NOLA session log. Masked before writing: IP addresses, Steam and lobby ids, the Windows user folder, PC and player names. The last 5 session files are kept in this folder.\r\n";
                DWORD w = 0;
                if (WriteFile(s.f, kHdr, (DWORD)(sizeof kHdr - 1), &w, nullptr)) s.size += w;
            }
            return true;
        }
        // caller holds mu
        void open(St& s)
        {
            if (s.tried) return;
            s.tried = true;
            if (s.dir.empty()) s.dir = default_dir();
            default_names(s);
            std::wstring logs = s.dir + L"logs\\";
            CreateDirectoryW(s.dir.c_str(), nullptr);
            CreateDirectoryW(logs.c_str(), nullptr);
            // a hot reload of the DLL keeps writing the file its process already opened
            wchar_t e[1024];
            DWORD n = GetEnvironmentVariableW(L"NOLA_SLOG_FILE", e, 1024);
            bool again = n > 0 && n < 1024 && GetFileAttributesW(e) != INVALID_FILE_ATTRIBUTES;
            if (again)
            {
                s.base = e;
                size_t dot = s.base.rfind(L".log");
                if (dot != std::wstring::npos) s.base.resize(dot);
                // the file may be a later part of the session: go on counting from it
                size_t pp = s.base.rfind(L"_p");
                if (pp != std::wstring::npos && pp + 4 == s.base.size() && iswdigit(s.base[pp + 2]) && iswdigit(s.base[pp + 3]))
                {
                    s.part = (s.base[pp + 2] - L'0') * 10 + (s.base[pp + 3] - L'0');
                    s.base.resize(pp);
                }
                open_file(s, e, false);
                return;
            }
            prune(logs, L"session_*.log", kKeep - 1);
            s.base = logs + L"session_" + stamp() + L"_" + widen(s.role);
            open_file(s, s.base + L".log", true);
        }
        // caller holds mu
        void write_line(St& s, const std::string& l)
        {
            if (s.f == INVALID_HANDLE_VALUE) return;
            if (s.size + l.size() > kCap)
            {
                // the session goes on in a new part; the oldest files go
                static const char kEnd[] = "NOLA session log: this file is full, the session continues in the next part\r\n";
                DWORD w = 0;
                WriteFile(s.f, kEnd, (DWORD)(sizeof kEnd - 1), &w, nullptr);
                prune(s.dir + L"logs\\", L"session_*.log", kKeep - 1);
                ++s.part;
                wchar_t pn[16];
                swprintf_s(pn, L"_p%02d", s.part);  // two digits: the files sort by name, and prune goes by name
                if (!open_file(s, s.base + pn + L".log", true)) return;
            }
            DWORD w = 0;
            if (WriteFile(s.f, l.data(), (DWORD)l.size(), &w, nullptr)) s.size += w;
        }
        // caller holds mu
        void put(St& s, std::string_view text)
        {
            default_names(s);
            for (auto& n : steam_names(text)) learn(s, n);
            SYSTEMTIME t;
            GetLocalTime(&t);
            char h[40];
            int hn = std::snprintf(h, sizeof h, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
            std::string l(h, (size_t)hn);
            l += scrub(text, s.names);
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            l += "\r\n";
            // lines that come before the DLL told us the folder and the role wait in memory (a few start-up lines)
            if (!s.tried && !s.dir_set && s.pending.size() < kPending)
            {
                s.pending.push_back(std::move(l));
                return;
            }
            open(s);
            if (!s.pending.empty())
            {
                std::vector<std::string> p;
                p.swap(s.pending);
                for (auto& x : p) write_line(s, x);
            }
            write_line(s, l);
        }
        // head cut back to its last full line, tail cut forward to its first full line, a note between them
        std::string join_cut(std::string_view head, std::string_view tail, uint64_t omitted)
        {
            size_t he = head.rfind('\n');
            he = he == std::string_view::npos ? head.size() : he + 1;
            size_t ts = tail.find('\n');
            ts = ts == std::string_view::npos ? 0 : ts + 1;
            std::string o(head.substr(0, he));
            o += "---- ... " + std::to_string(omitted + (head.size() - he) + ts) + " bytes of the middle of the session left out ... ----\r\n";
            o.append(tail.substr(ts));
            return o;
        }
        bool read_all(const std::wstring& p, std::string& out)
        {
            HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h == INVALID_HANDLE_VALUE) return false;
            LARGE_INTEGER z{};
            bool ok = GetFileSizeEx(h, &z) != 0;
            uint64_t n = ok ? (uint64_t)z.QuadPart : 0;
            out.clear();
            if (ok && n > 0)
            {
                // head and tail only: a long session is tens of MB
                auto rd = [&](uint64_t off, size_t len)
                {
                    LARGE_INTEGER o;
                    o.QuadPart = (LONGLONG)off;
                    std::string b(len, '\0');
                    DWORD got = 0;
                    if (SetFilePointerEx(h, o, nullptr, FILE_BEGIN) && ReadFile(h, b.data(), (DWORD)len, &got, nullptr)) b.resize(got);
                    else b.clear();
                    return b;
                };
                if (n <= kHead + kTail) out = rd(0, (size_t)n);
                else out = join_cut(rd(0, kHead), rd(n - kTail, kTail), n - kHead - kTail);
            }
            CloseHandle(h);
            return ok;
        }
        struct Job
        {
            std::wstring session, report;
            std::string head;
            std::vector<std::string> names;
        };
        // no lock held: reads the session, masks it again with every name known by now, writes the report
        bool write_report(const Job& j)
        {
            if (j.report.empty()) return false;
            std::string body;
            if (!read_all(j.session, body)) body = "(session log not readable)\r\n";
            std::string txt = scrub(j.head, j.names);
            txt += "\r\nMasked in this file: IP addresses, Steam and lobby ids, the Windows user folder, PC and player names.\r\n";
            txt += "---- session log (start of this session file, then its last 4 MB) ----\r\n";
            txt += scrub(body, j.names);
            std::wstring tmp = j.report + L".tmp";
            HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE) return false;
            DWORD w = 0;
            bool ok = WriteFile(h, txt.data(), (DWORD)txt.size(), &w, nullptr) && w == txt.size();
            CloseHandle(h);
            if (ok) ok = MoveFileExW(tmp.c_str(), j.report.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
            if (!ok) DeleteFileW(tmp.c_str());
            return ok;
        }
        // caller holds mu
        Job job_of(St& s) { return Job{s.path, s.rep_path, s.rep_head, s.names}; }
    }

    std::string scrub(std::string_view in, const std::vector<std::string>& names)
    {
        // names bucketed by their first character: a position only looks at the names that can start there
        std::vector<const std::string*> by[256];
        bool any = false;
        for (auto& n : names)
            if (n.size() >= 2) { by[(unsigned char)low(n[0])].push_back(&n); any = true; }
        std::string o;
        o.reserve(in.size());
        for (size_t i = 0; i < in.size();)
        {
            char c = in[i];
            char prev = i ? in[i - 1] : ' ';
            bool start = !word(prev);
            if ((hexd(c) || c == ':') && prev != '.' && (prev == ':' ? (i >= 2 && !hexd(in[i - 2]) && in[i - 2] != ':') : !word(prev)))
                if (size_t n6 = ipv6_at(in, i))
                {
                    o += "<ip>";
                    i += n6;
                    continue;
                }
            if (digit(c) && !digit(prev))
            {
                // an address, unless it continues a dotted number (1.2.3.4.5) or follows a version "v"
                bool cont = prev == '.' && i >= 2 && digit(in[i - 2]);
                bool ver = (prev == 'v' || prev == 'V') && (i < 2 || !word(in[i - 2]));
                if (!cont && !ver)
                    if (size_t n = ipv4_at(in, i))
                    {
                        o += "<ip>";
                        i += n;
                        continue;
                    }
                if (prev != '.')
                {
                    size_t d = digits_at(in, i);
                    if (d == 17 && in.substr(i, 5) == "76561") { o += "<steamid>"; i += d; continue; }
                    if (d == 18 && in.substr(i, 7) == "1097752") { o += "<lobby>"; i += d; continue; }
                }
            }
            // ...\Users\<name>\..., with single, doubled or forward slashes
            if (sep(c))
            {
                size_t a = i;
                while (a < in.size() && sep(in[a])) ++a;
                bool users = a + 5 <= in.size() && low(in[a]) == 'u' && low(in[a + 1]) == 's' && low(in[a + 2]) == 'e' && low(in[a + 3]) == 'r' && low(in[a + 4]) == 's';
                size_t b = a + 5;
                if (users && b < in.size() && sep(in[b]))
                {
                    while (b < in.size() && sep(in[b])) ++b;
                    size_t e = b;
                    while (e < in.size() && !sep(in[e]) && in[e] != '"' && in[e] != '\'' && in[e] != '\n' && in[e] != '\r') ++e;
                    if (e > b)
                    {
                        o.append(in.substr(i, b - i));
                        o += "<user>";
                        i = e;
                        continue;
                    }
                }
            }
            // "OneDrive - <organisation>" folder
            if (start && c == 'O' && in.substr(i, 11) == "OneDrive - ")
            {
                size_t e = i + 11;
                while (e < in.size() && !sep(in[e]) && in[e] != '"' && in[e] != '\n' && in[e] != '\r') ++e;
                o += "OneDrive - <org>";
                i = e;
                continue;
            }
            if (start && any && !by[(unsigned char)low(c)].empty())
            {
                size_t hit = 0;
                for (auto* np : by[(unsigned char)low(c)])
                {
                    const std::string& n = *np;
                    if (n.size() <= hit || i + n.size() > in.size()) continue;
                    bool eq = true;
                    for (size_t k = 1; k < n.size() && eq; ++k) eq = low(in[i + k]) == low(n[k]);
                    if (eq && (i + n.size() == in.size() || !word(in[i + n.size()]))) hit = n.size();
                }
                if (hit)
                {
                    o += "<name>";
                    i += hit;
                    continue;
                }
            }
            o.push_back(c);
            ++i;
        }
        return o;
    }

    std::vector<std::string> steam_names(std::string_view l)
    {
        std::vector<std::string> out;
        auto steamid_at = [&](size_t p) { return digits_at(l, p) == 17 && l.substr(p, 5) == "76561"; };
        auto add = [&](size_t a, size_t b)
        {
            while (a < b && l[a] == ' ') ++a;
            while (b > a && l[b - 1] == ' ') --b;
            if (b - a >= 2 && b - a <= 128) out.emplace_back(l.substr(a, b - a));
        };
        // peer=steamid(NAME) members=   (the 60 s status line; no "S2NET steam:" prefix there)
        for (size_t p = l.find("peer="); p != std::string_view::npos; p = l.find("peer=", p + 5))
        {
            if (!steamid_at(p + 5)) continue;
            size_t o = p + 5 + 17;
            size_t e = l.find(") members=", o);
            if (o < l.size() && l[o] == '(' && e != std::string_view::npos) add(o + 1, e);
        }
        size_t st = l.find("S2NET steam: ");
        if (st == std::string_view::npos) return out;
        size_t body = st + 13;
        // NAME (steamid)
        for (size_t p = l.find(" (", body); p != std::string_view::npos; p = l.find(" (", p + 2))
        {
            if (!steamid_at(p + 2)) continue;
            // "NAME (id) left the lobby" / "joined the lobby": the name is the start of the message. Otherwise it follows the FIRST
            // "user ", " of " or "friend " of the message (a name may hold " of " itself: "Ward of the Zone").
            size_t a = body, close = l.find(')', p);
            std::string_view after = close == std::string_view::npos ? std::string_view() : l.substr(close + 1);
            if (after.rfind(" left the lobby", 0) != 0 && after.rfind(" joined the lobby", 0) != 0)
            {
                size_t best = std::string_view::npos;
                for (std::string_view k : {std::string_view("user "), std::string_view(" of "), std::string_view("friend ")})
                {
                    size_t f = l.find(k, body);
                    if (f != std::string_view::npos && f + k.size() <= p && (best == std::string_view::npos || f + k.size() < best)) best = f + k.size();
                }
                if (best != std::string_view::npos) a = best;
            }
            add(a, p);
        }
        // find: lobby N of NAME is full (..) / find: lobby N of NAME (d/d players)
        size_t f = l.find("find: lobby ", body);
        if (f != std::string_view::npos)
        {
            size_t o = l.find(" of ", f);
            size_t e = o == std::string_view::npos ? o : l.find(" is full (", o);
            if (o != std::string_view::npos && e == std::string_view::npos)
            {
                e = l.rfind(" (");
                if (e != std::string_view::npos && (e <= o + 4 || l.find(" players)", e) == std::string_view::npos)) e = std::string_view::npos;
            }
            if (o != std::string_view::npos && e != std::string_view::npos && e > o + 4) add(o + 4, e);
        }
        return out;
    }

    std::string excerpt(std::string_view all, size_t head, size_t tail)
    {
        if (all.size() <= head + tail) return std::string(all);
        return join_cut(all.substr(0, head), all.substr(all.size() - tail), all.size() - head - tail);
    }

    void add_name(std::string_view name)
    {
        St& s = S();
        std::lock_guard<std::mutex> g(s.mu);
        default_names(s);
        learn(s, name);
    }

    void set_dir(const std::wstring& bridge_dir, std::string_view role)
    {
        St& s = S();
        std::lock_guard<std::mutex> g(s.mu);
        if (s.tried) return;
        s.dir = bridge_dir;
        if (!s.dir.empty() && s.dir.back() != L'\\' && s.dir.back() != L'/') s.dir += L'\\';
        if (!role.empty()) s.role = std::string(role);
        s.dir_set = true;
    }

    void line(std::string_view text)
    {
        St& s = S();
        std::lock_guard<std::mutex> g(s.mu);
        put(s, text);
    }

    std::wstring session_path()
    {
        St& s = S();
        std::lock_guard<std::mutex> g(s.mu);
        s.dir_set = true;
        open(s);
        return s.path;
    }

    std::wstring report(std::string_view header, double now, double after, bool sync)
    {
        St& s = S();
        Job done, j;
        {
            std::lock_guard<std::mutex> g(s.mu);
            s.dir_set = true;
            // an earlier report that still waits for its second pass gets it now
            if (s.rep_at >= 0) done = job_of(s);
            ++s.rep_n;
            put(s, "NOLA REPORT #" + std::to_string(s.rep_n) + ": the player pressed the report key here");
            std::wstring reps = s.dir + L"reports\\";
            CreateDirectoryW(reps.c_str(), nullptr);
            prune(reps, L"NOLA_report_*.txt", kKeepRep - 1);
            std::wstring st = stamp();
            s.rep_same = st == s.rep_stamp ? s.rep_same + 1 : 1;  // the file itself is written later by a worker
            s.rep_stamp = st;
            s.rep_path = reps + L"NOLA_report_" + st + (s.rep_same > 1 ? L"_" + std::to_wstring(s.rep_same) : std::wstring()) + L".txt";
            for (int k = s.rep_same + 1; k < 100 && GetFileAttributesW(s.rep_path.c_str()) != INVALID_FILE_ATTRIBUTES; ++k)
            {
                s.rep_path = reps + L"NOLA_report_" + st + L"_" + std::to_wstring(k) + L".txt";
                s.rep_same = k;  // the next press in this second goes on from here
            }
            s.rep_head = std::string(header);
            s.rep_at = after > 0 ? now + after : -1;
            j = job_of(s);
        }
        if (sync)
        {
            if (!done.report.empty()) write_report(done);
            if (!write_report(j))
            {
                std::lock_guard<std::mutex> g(s.mu);
                s.rep_at = -1;
                return {};
            }
            return j.report;
        }
        // reading and masking up to 4 MB takes tens of ms: not on the game thread
        std::wstring path = j.report;
        std::thread([done = std::move(done), j = std::move(j)] {
            if (!done.report.empty()) write_report(done);
            if (!write_report(j)) line("NOLA report: the report file could not be written");
        }).detach();
        return path;
    }

    void tick(double now, bool sync)
    {
        St& s = S();
        Job j;
        {
            std::lock_guard<std::mutex> g(s.mu);
            if (s.rep_at < 0 || now < s.rep_at) return;
            s.rep_at = -1;
            put(s, "NOLA REPORT #" + std::to_string(s.rep_n) + ": report file completed with what followed the key");
            j = job_of(s);
        }
        if (sync) write_report(j);
        else std::thread([j = std::move(j)] { write_report(j); }).detach();
    }

    void close()
    {
        St& s = S();
        std::lock_guard<std::mutex> g(s.mu);
        if (s.f != INVALID_HANDLE_VALUE) CloseHandle(s.f);
        s.f = INVALID_HANDLE_VALUE;
        s.tried = false; s.dir_set = false; s.def_names = false; s.size = 0; s.rep_at = -1; s.rep_n = 0; s.part = 1;
        s.path.clear(); s.base.clear(); s.rep_path.clear(); s.rep_stamp.clear(); s.rep_same = 0; s.dir.clear(); s.names.clear(); s.pending.clear();
        SetEnvironmentVariableW(L"NOLA_SLOG_FILE", nullptr);
    }
}
