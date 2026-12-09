// Session log + report: tests\slog\build_test.bat
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../../src/s2x_slog.h"

using namespace x0::slog;
static int g_ok = 0, g_bad = 0;
#define CHECK(c) do { if (c) ++g_ok; else { ++g_bad; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
#define EQ(a, b) do { std::string _a = (a), _b = (b); if (_a == _b) ++g_ok; else { ++g_bad; std::printf("FAIL line %d:\n  got  %s\n  want %s\n", __LINE__, _a.c_str(), _b.c_str()); } } while (0)

static std::string slurp(const std::wstring& p)
{
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
static int count_files(const std::wstring& pat)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int n = 0;
    do ++n; while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}
static void wipe(const std::wstring& dir, const wchar_t* pat)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + pat).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do DeleteFileW((dir + fd.cFileName).c_str()); while (FindNextFileW(h, &fd));
    FindClose(h);
}

int main()
{
    const std::vector<std::string> names = {"DESKTOP-ABC123", "Marcelo", "xX_Strelok_Xx"};
    // IP addresses, with or without a port, real lines of the relay
    EQ(scrub("relay hub 10s: clients 1 of 4 [1:up:187.45.12.9:7798:rx4163] peer_tx=0", names), "relay hub 10s: clients 1 of 4 [1:up:<ip>:7798:rx4163] peer_tx=0");
    EQ(scrub("relay v2 listen=27901 peer=127.0.0.1:27902 dir=C:\\nola_bridge\\", names), "relay v2 listen=27901 peer=<ip>:27902 dir=C:\\nola_bridge\\");
    EQ(scrub("sendto 192.168.50.121:7799 failed (3210 bytes): WSA 10065", names), "sendto <ip>:7799 failed (3210 bytes): WSA 10065");
    EQ(scrub("\"addr\": \"10.0.0.7:7798\"", names), "\"addr\": \"<ip>:7798\"");
    // numbers that are not addresses stay
    EQ(scrub("version v1.4.1 build 26123434 erro_med=12.5 max=722.25", names), "version v1.4.1 build 26123434 erro_med=12.5 max=722.25");
    EQ(scrub("game 1.5.2.1.0 size 1.2.3.4.5", names), "game 1.5.2.1.0 size 1.2.3.4.5");
    EQ(scrub("x=404034.5 y=546754.25 z=700.125", names), "x=404034.5 y=546754.25 z=700.125");
    EQ(scrub("ip 300.1.2.3 is not one", names), "ip 300.1.2.3 is not one");
    // Steam ids
    EQ(scrub("steam: lobby owner 76561198012345678 joined, me=76561199000000001", names), "steam: lobby owner <steamid> joined, me=<steamid>");
    EQ(scrub("uid=12345678901234567 nonce=f3e0ea2b8c0", names), "uid=12345678901234567 nonce=f3e0ea2b8c0");
    // the Windows user folder, both slashes
    EQ(scrub("saved in C:\\Users\\Joao Vitor\\AppData\\Local\\Stalker2\\Saved\\x.sav", names), "saved in C:\\Users\\<user>\\AppData\\Local\\Stalker2\\Saved\\x.sav");
    EQ(scrub("C:/Users/maria/Documents/a.txt", names), "C:/Users/<user>/Documents/a.txt");
    // names: whole words, any case; short or embedded text is left alone
    EQ(scrub("host name DESKTOP-ABC123 says hi to marcelo and xx_strelok_xx.", names), "host name <name> says hi to <name> and <name>.");
    EQ(scrub("Marcelos and unmarcelo stay", names), "Marcelos and unmarcelo stay");
    EQ(scrub("no secrets here: natnpc 10 s (cliente): host=52 copias=52", names), "no secrets here: natnpc 10 s (cliente): host=52 copias=52");
    EQ(scrub("", names), "");
    // two-letter names are masked too, as whole words only
    EQ(scrub("player Xy joined; Xylophone and oxy stay", {"Xy"}), "player <name> joined; Xylophone and oxy stay");
    // names are learned from the Steam lines themselves (every format s2r_steam.cpp prints a name in)
    {
        auto one = [](const char* l) { auto v = steam_names(l); return v.size() == 1 ? v[0] : "(" + std::to_string(v.size()) + " names)"; };
        EQ(one("[NOLA:host] S2NET steam: ready: user Joao Vitor (76561198012345678), app 1643320, role host, overlay on"), "Joao Vitor");
        EQ(one("[NOLA:host] S2NET steam: xX_Strelok_Xx (76561198012345678) joined the lobby (2/4 players): co-op link up"), "xX_Strelok_Xx");
        EQ(one("[NOLA:host] S2NET steam: Dr. Sakharov (76561198012345678) left the lobby (1/4 players)"), "Dr. Sakharov");
        EQ(one("[NOLA:host] S2NET steam: King of the Zone (76561198012345678) joined the lobby (2/4 players): co-op link up"), "King of the Zone");
        EQ(one("[NOLA:client] S2NET steam: joined the lobby of friend of user (76561198012345678): co-op link up (2/4 players, invite)"), "friend of user");
        EQ(one("[NOLA:client] S2NET steam: joining lobby 109775241234567890 of Ward of the Zone (76561198012345678) (invite)"), "Ward of the Zone");
        EQ(one("[NOLA:client] S2NET steam: friend Skif (76561198012345678) is in lobby 109775241234567890"), "Skif");
        EQ(one("[NOLA:client] S2NET steam: joined the lobby of Skif (76561198012345678): co-op link up (2/4 players, invite)"), "Skif");
        EQ(one("[NOLA:client] S2NET steam: find: lobby 109775241234567890 of Richter is full (4/4): skipped"), "Richter");
        EQ(one("[NOLA:client] S2NET steam: find: lobby 109775241234567890 of Richter (2/4 players)"), "Richter");
        EQ(one("[NOLA:host] S2NET steam: steam up self=76561198012345678 lobby=109775241234567890 peer=76561198087654321(Scar) members=2 max=4 multi=0"), "Scar");
        CHECK(steam_names("[NOLA:host] S2NET steam: hosting: creating a friends lobby for up to 4 players (menu)").empty());
        CHECK(steam_names("[NOLA:host] NOLA natnpc 10 s (host): npcs_classe=60 na_lista=52 (76561198012345678)").empty());
        CHECK(steam_names("[NOLA:host] S2NET steam: ready: user ? (76561198012345678), app 1").size() <= 1);
    }
    // excerpt: short text untouched; long text keeps whole lines of both ends and says what was left out
    {
        std::string t;
        for (int i = 0; i < 1000; ++i) t += "line " + std::to_string(i) + " abcdefghij\r\n";
        CHECK(excerpt(t, 1 << 20, 1 << 20) == t);
        std::string e = excerpt(t, 200, 300);
        CHECK(e.size() < 700 && e.rfind("line 0 ", 0) == 0 && e.find("left out") != std::string::npos);
        CHECK(e.find("line 999 abcdefghij\r\n") != std::string::npos && e.find("\nline 5") != std::string::npos);
        bool whole = true;
        std::stringstream ss(e);
        std::string l;
        while (std::getline(ss, l)) whole = whole && (l.rfind("line ", 0) == 0 || l.rfind("---- ...", 0) == 0);
        CHECK(whole);
    }
    // files: session log masked on disk, report with header + session, old sessions pruned to 5
    {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        std::wstring dir = std::wstring(tmp) + L"nola_slog_test\\";
        CreateDirectoryW(dir.c_str(), nullptr);
        CreateDirectoryW((dir + L"logs\\").c_str(), nullptr);
        wipe(dir + L"logs\\", L"*");
        wipe(dir + L"reports\\", L"*");
        for (int i = 0; i < 9; ++i)
        {
            wchar_t n[80];
            swprintf_s(n, L"session_2026010%d_120000_host.log", i);
            std::ofstream((dir + L"logs\\" + n).c_str()) << "old";
        }
        close();
        set_dir(dir, "client");
        add_name("Strelok42");
        line("NOLA start: peer 203.0.113.9:7798 player Strelok42 id 76561198012345678");
        line("NOLA natnpc 10 s (cliente): host=52 copias=52\n");
        // the first line that carries a new Steam name is masked itself, and so is every later mention
        line("[NOLA:client] S2NET steam: joined the lobby of Ward Leader (76561198099999999): co-op link up (2/4 players, invite)");
        line("NOLA rev: Ward Leader is down!");
        std::wstring sp = session_path();
        CHECK(!sp.empty() && sp.find(L"_client.log") != std::wstring::npos);
        CHECK(count_files(dir + L"logs\\session_*.log") == 5);
        CHECK(GetFileAttributesW((dir + L"logs\\session_20260108_120000_host.log").c_str()) != INVALID_FILE_ATTRIBUTES);
        CHECK(GetFileAttributesW((dir + L"logs\\session_20260104_120000_host.log").c_str()) == INVALID_FILE_ATTRIBUTES);
        std::string s1 = slurp(sp);
        CHECK(s1.find("203.0.113.9") == std::string::npos && s1.find("Strelok42") == std::string::npos && s1.find("76561198012345678") == std::string::npos);
        CHECK(s1.find("peer <ip>:7798 player <name> id <steamid>") != std::string::npos && s1.find("copias=52\r\n") != std::string::npos);
        CHECK(s1.find("Ward Leader") == std::string::npos && s1.find("lobby of <name> (<steamid>)") != std::string::npos && s1.find("NOLA rev: <name> is down!") != std::string::npos);
        CHECK(s1.rfind("NOLA session log. Masked before writing", 0) == 0);
        std::wstring rp = report("NOLA report\r\nversion: test\r\nplayer: Strelok42 at 203.0.113.9", 100.0, 20.0, true);
        CHECK(!rp.empty() && rp.find(L"reports\\NOLA_report_") != std::wstring::npos);
        std::string r1 = slurp(rp);
        CHECK(r1.rfind("NOLA report\r\nversion: test\r\nplayer: <name> at <ip>", 0) == 0);
        CHECK(r1.find("NOLA REPORT #1: the player pressed the report key here") != std::string::npos && r1.find("copias=52") != std::string::npos);
        CHECK(r1.find("Strelok42") == std::string::npos && r1.find("203.0.113.9") == std::string::npos);
        line("NOLA after the key: something else happened");
        tick(110.0, true);
        CHECK(slurp(rp).find("something else happened") == std::string::npos);
        tick(120.5, true);
        std::string r2 = slurp(rp);
        CHECK(r2.find("something else happened") != std::string::npos && r2.find("report file completed") != std::string::npos);
        tick(200.0, true);
        CHECK(slurp(rp) == r2);
        // a hot reload (same process, state lost) goes on in the same file
        std::wstring keep = sp;
        {
            wchar_t e[1024];
            DWORD n = GetEnvironmentVariableW(L"NOLA_SLOG_FILE", e, 1024);
            CHECK(n > 0 && std::wstring(e) == sp);
        }
        close();
        SetEnvironmentVariableW(L"NOLA_SLOG_FILE", keep.c_str());
        set_dir(dir, "client");
        line("NOLA after hot reload");
        CHECK(session_path() == keep && slurp(keep).find("NOLA after hot reload") != std::string::npos && count_files(dir + L"logs\\session_*.log") == 5);
        close();
        wipe(dir + L"logs\\", L"*");
        wipe(dir + L"reports\\", L"*");
        RemoveDirectoryW((dir + L"logs\\").c_str());
        RemoveDirectoryW((dir + L"reports\\").c_str());
        RemoveDirectoryW(dir.c_str());
    }
    // ---- review db183a7e: every leak path it listed ----
    // another PC's host name (LAN discovery) and a typed peer address, registered at the source with log_secret -> add_name
    {
        std::vector<std::string> n = {"JOAO-GAMINGPC", "joao-home.duckdns.org", "2001:db8::5", "Jo\xc3\xa3o"};
        EQ(scrub("[NOLA:client] NOLA menu: joining JOAO-GAMINGPC at 192.168.0.12:7779 (1/5 players)", n), "[NOLA:client] NOLA menu: joining <name> at <ip>:7779 (1/5 players)");
        EQ(scrub("NOLA menu: LAN search on UDP 7779: 1 host(s) JOAO-GAMINGPC@192.168.0.12:7779 1/5 hub", n), "NOLA menu: LAN search on UDP 7779: 1 host(s) <name>@<ip>:7779 1/5 hub");
        EQ(scrub("relay v2 listen=7778 peer=joao-home.duckdns.org:7779 dir=C:\\nola_bridge\\", n), "relay v2 listen=7778 peer=<name>:7779 dir=C:\\nola_bridge\\");
        EQ(scrub("peer address 2001:db8::5 does not resolve", n), "peer address <ip> does not resolve");  // the IPv6 rule gets it before the name does
        EQ(scrub("S2NET direct: no answer from joao-home.duckdns.org in 20 s, trying 10.0.0.9 (2/2)", n), "S2NET direct: no answer from <name> in 20 s, trying <ip> (2/2)");
        EQ(scrub("player Jo\xc3\xa3o joined, Jo\xc3\xa3ozinho did not", n), "player <name> joined, Jo\xc3\xa3ozinho did not");
    }
    // the real 60 s status line has no "S2NET steam:" prefix: the peer name is learned from it, ids and lobby masked
    {
        const char* l = "[NOLA:host] NOLA x0 60 s: out=2151 in=1898 peer=1 live=1 x0: steam up self=76561198012345678 lobby=109775241234567890 peer=76561198087654321(Scar Face) members=2 max=4 multi=0";
        auto v = steam_names(l);
        CHECK(v.size() == 1 && v[0] == "Scar Face");
        EQ(scrub(l, v), "[NOLA:host] NOLA x0 60 s: out=2151 in=1898 peer=1 live=1 x0: steam up self=<steamid> lobby=<lobby> peer=<steamid>(<name>) members=2 max=4 multi=0");
        CHECK(steam_names("NOLA x0 60 s: out=1 in=1 peer=1 live=1").empty());
    }
    // escaped and odd user-folder paths; the OneDrive organisation
    EQ(scrub("\"dir\": \"C:\\\\Users\\\\joao\\\\AppData\\\\Local\\\\Stalker2\"", {}), "\"dir\": \"C:\\\\Users\\\\<user>\\\\AppData\\\\Local\\\\Stalker2\"");
    EQ(scrub("C:\\Users\\maria\\OneDrive - Contoso Ltd\\Documents\\x.sav", {}), "C:\\Users\\<user>\\OneDrive - <org>\\Documents\\x.sav");
    EQ(scrub("D:\\Joao\\SteamLibrary\\steamapps", {"Joao"}), "D:\\<name>\\SteamLibrary\\steamapps");
    // an address right after dots; a version with a "v" stays, ids
    EQ(scrub("waiting...192.168.0.5 answered", {}), "waiting...<ip> answered");
    EQ(scrub("UE4SS v3.0.1.0 loaded, NOLA v1.4.1", {}), "UE4SS v3.0.1.0 loaded, NOLA v1.4.1");
    EQ(scrub("joining lobby 109775241234567890 (invite)", {}), "joining lobby <lobby> (invite)");
    // review ad789992: IPv6 anywhere, Steam ids of new accounts, names next to UTF-8 punctuation
    EQ(scrub("peer 2001:db8::5 and fe80::1ff:fe23:4567:890a port 7779, loopback ::1", {}), "peer <ip> and <ip> port 7779, loopback <ip>");
    EQ(scrub("full 2001:0db8:85a3:0000:0000:8a2e:0370:7334 ok", {}), "full <ip> ok");
    EQ(scrub("[02:23:16.730] at 12:34:56 x0::log std::string s2r::narrow mac aa:bb:cc:dd:ee:ff", {}), "[02:23:16.730] at 12:34:56 x0::log std::string s2r::narrow mac aa:bb:cc:dd:ee:ff");
    EQ(scrub("new account 76561201234567890 old 76561198012345678", {}), "new account <steamid> old <steamid>");
    {
        auto v = steam_names("[NOLA:host] S2NET steam: Newbie (76561201234567890) joined the lobby (2/4 players): co-op link up");
        CHECK(v.size() == 1 && v[0] == "Newbie");
    }
    EQ(scrub("\xe2\x80\x9c" "Bob" "\xe2\x80\x9d said \xc2\xab" "Bob" "\xc2\xbb", {"Bob"}), "\xe2\x80\x9c<name>\xe2\x80\x9d said \xc2\xab<name>\xc2\xbb");
    // review 4cff74fd: an IPv4 tail, a ':' right after the address, a "key:" right before it
    EQ(scrub("mapped ::ffff:203.0.113.5 and 64:ff9b::192.0.2.33 end", {}), "mapped <ip> and <ip> end");
    EQ(scrub("peer 2001:db8::5: timeout, peer:2001:db8::5 and addr:fe80::1 ok", {}), "peer <ip>: timeout, peer:<ip> and addr:<ip> ok");
    EQ(scrub("[fe80::1%12] and [2001:db8::5]:7779", {}), "[<ip>%12] and [<ip>]:7779");
    EQ(scrub("[NOLA:host] 02:23:16 took 1:30 ratio 1:2:3", {}), "[NOLA:host] 02:23:16 took 1:30 ratio 1:2:3");
    // many names: one 8 KB line with 4000 names known stays cheap (names are bucketed by first byte)
    {
        std::vector<std::string> many;
        for (int i = 0; i < 4000; ++i) many.push_back(std::string(1, (char)('A' + i % 26)) + "layer" + std::to_string(i) + "x");
        std::string big;
        while (big.size() < 8000) big += "NOLA natnpc 10 s (cliente): host=52 copias=52 Player15x erro_med=12 ";
        LARGE_INTEGER f, t0, t1;
        QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
        std::string r;
        for (int i = 0; i < 20; ++i) r = scrub(big, many);
        QueryPerformanceCounter(&t1);
        double ms = 1000.0 * (t1.QuadPart - t0.QuadPart) / f.QuadPart / 20;
        std::printf("scrub of an 8 KB line with 4000 names: %.2f ms\n", ms);
        CHECK(r.find("Player15x") == std::string::npos && r.find("<name> erro_med=12") != std::string::npos && ms < 20.0);
    }
    // files, second part
    {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        std::wstring dir = std::wstring(tmp) + L"nola_slog_test2\\";
        CreateDirectoryW(dir.c_str(), nullptr);
        CreateDirectoryW((dir + L"logs\\").c_str(), nullptr);
        CreateDirectoryW((dir + L"reports\\").c_str(), nullptr);
        wipe(dir + L"logs\\", L"*");
        wipe(dir + L"reports\\", L"*");
        for (int i = 0; i < 30; ++i)
        {
            wchar_t n[80];
            swprintf_s(n, L"NOLA_report_20260101_1200%02d.txt", i);
            std::ofstream((dir + L"reports\\" + n).c_str()) << "old";
        }
        close();
        // lines that come before the folder is known wait and are written once it is
        line("NOLA early line 1");
        line("NOLA early line 2 from 10.1.2.3");
        set_dir(dir, "host");
        // common log words are never taken as names; more than 64 names all work
        add_name("host"); add_name("on"); add_name("NOLA");
        for (int i = 0; i < 300; ++i) add_name("Stalker_" + std::to_string(i));
        line("[NOLA:host] NOLA relay on: Stalker_7 and Stalker_299 are in");
        // a name that shows up in a line BEFORE it is learned: masked in the report (the report is masked again with all names)
        line("NOLA something about Zed99 early");
        add_name("Zed99");
        line("NOLA something about Zed99 late");
        std::wstring sp = session_path();
        std::string s1 = slurp(sp);
        CHECK(s1.find("NOLA early line 1\r\n") != std::string::npos && s1.find("early line 2 from <ip>") != std::string::npos);
        CHECK(s1.find("[NOLA:host] NOLA relay on: <name> and <name> are in") != std::string::npos);
        CHECK(s1.find("about <name> late") != std::string::npos);
        std::wstring r1 = report("NOLA report\r\nx", 10.0, 20.0, true);
        std::string t1 = slurp(r1);
        CHECK(!r1.empty() && t1.find("Zed99") == std::string::npos && t1.find("about <name> early") != std::string::npos);
        CHECK(count_files(dir + L"reports\\NOLA_report_*.txt") == 20);
        // a second press in the same second gets its own file and completes the first one
        line("NOLA between the two presses");
        std::wstring r2 = report("NOLA report\r\ny", 10.5, 20.0, true);
        CHECK(!r2.empty() && r2 != r1 && slurp(r1).find("between the two presses") != std::string::npos);
        CHECK(slurp(r2).find("NOLA REPORT #2") != std::string::npos);
        // log lines from other threads while reports are written: nothing lost, nothing blocks for good
        {
            std::vector<HANDLE> th;
            static std::wstring g_dir;
            g_dir = dir;
            auto fn = [](LPVOID a) -> DWORD { int id = (int)(intptr_t)a; for (int i = 0; i < 500; ++i) line("NOLA thread " + std::to_string(id) + " line " + std::to_string(i)); return 0; };
            for (int i = 0; i < 4; ++i) th.push_back(CreateThread(nullptr, 0, fn, (LPVOID)(intptr_t)i, 0, nullptr));
            for (int i = 0; i < 5; ++i) report("NOLA report\r\nthreads", 20.0 + i, 0.0, true);
            WaitForMultipleObjects((DWORD)th.size(), th.data(), TRUE, 20000);
            for (auto h : th) CloseHandle(h);
            std::string all = slurp(sp);
            size_t n = 0;
            for (size_t p2 = all.find("NOLA thread "); p2 != std::string::npos; p2 = all.find("NOLA thread ", p2 + 1)) ++n;
            CHECK(n == 2000);
            CHECK(count_files(dir + L"reports\\NOLA_report_*.txt") == 20);
        }
        close();
        wipe(dir + L"logs\\", L"*");
        wipe(dir + L"reports\\", L"*");
        RemoveDirectoryW((dir + L"logs\\").c_str());
        RemoveDirectoryW((dir + L"reports\\").c_str());
        RemoveDirectoryW(dir.c_str());
    }
    // the path the game uses: the report is written by a worker thread. Two presses in the same second get two names at
    // once (before any file exists) and both files appear, masked.
    {
        wchar_t tmp[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        std::wstring dir = std::wstring(tmp) + L"nola_slog_test3\\";
        CreateDirectoryW(dir.c_str(), nullptr);
        CreateDirectoryW((dir + L"logs\\").c_str(), nullptr);
        CreateDirectoryW((dir + L"reports\\").c_str(), nullptr);
        wipe(dir + L"logs\\", L"*");
        wipe(dir + L"reports\\", L"*");
        close();
        set_dir(dir, "client");
        add_name("AsyncAnna");
        line("NOLA async line about AsyncAnna at 198.51.100.7");
        std::wstring a1 = report("NOLA report\r\nasync 1", 1.0, 20.0);
        std::wstring a2 = report("NOLA report\r\nasync 2", 1.1, 20.0);
        std::wstring a3 = report("NOLA report\r\nasync 3", 1.2, 0.0);
        CHECK(!a1.empty() && !a2.empty() && !a3.empty() && a1 != a2 && a2 != a3 && a1 != a3);
        bool all = false;
        for (int i = 0; i < 100 && !all; ++i)
        {
            Sleep(50);
            all = GetFileAttributesW(a1.c_str()) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW(a2.c_str()) != INVALID_FILE_ATTRIBUTES && GetFileAttributesW(a3.c_str()) != INVALID_FILE_ATTRIBUTES &&
                  count_files(dir + L"reports\\*.tmp") == 0;
        }
        CHECK(all);
        std::string t1 = slurp(a1), t3 = slurp(a3);
        CHECK(t1.rfind("NOLA report\r\nasync 1", 0) == 0 && t3.rfind("NOLA report\r\nasync 3", 0) == 0);
        CHECK(t3.find("AsyncAnna") == std::string::npos && t3.find("198.51.100.7") == std::string::npos && t3.find("about <name> at <ip>") != std::string::npos);
        CHECK(t3.find("NOLA REPORT #3") != std::string::npos);
        Sleep(300);
        close();
        wipe(dir + L"logs\\", L"*");
        wipe(dir + L"reports\\", L"*");
        RemoveDirectoryW((dir + L"logs\\").c_str());
        RemoveDirectoryW((dir + L"reports\\").c_str());
        RemoveDirectoryW(dir.c_str());
    }
    std::printf("test_slog: %d ok, %d failed\n", g_ok, g_bad);
    return g_bad ? 1 : 0;
}
