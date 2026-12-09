#pragma once
// Session log + player report (1.4.1).
// Every NOLA log line is also written, masked, to <bridge>\logs\session_<time>_<role>.log; the last 5 sessions are kept.
// The report key writes a marker and copies the session so far into <bridge>\reports\NOLA_report_<time>.txt.
// Masked before anything touches the disk: IPv4 addresses, Steam ids, the Windows user folder, and every name given to add_name
// (PC name, Windows user, player names). Nothing here sends anything anywhere.
#include <string>
#include <string_view>
#include <vector>

namespace x0::slog
{
    // pure: one line with the private parts replaced by <ip>, <steamid>, <user>, <name>
    std::string scrub(std::string_view line, const std::vector<std::string>& names);
    // pure: player names a "S2NET steam:" log line carries ("user NAME (id)", "of NAME (id)", "peer=id(NAME)", ...)
    std::vector<std::string> steam_names(std::string_view line);
    // pure: the part of a session text a report carries: the first `head` bytes and the last `tail` bytes, cut at line ends
    std::string excerpt(std::string_view all, size_t head, size_t tail);

    void add_name(std::string_view name);  // a name to mask from now on (2+ characters, whole words, any case)
    void line(std::string_view text);      // tee one log line; any thread; opens the session file on first use
    void set_dir(const std::wstring& bridge_dir, std::string_view role);  // tests and the first line use this; default = S2_BRIDGE or C:\nola_bridge
    std::wstring session_path();
    // marker line + report file with the session so far; returns its path (empty on failure). tick() rewrites the same file
    // once, `after` seconds later, so it also holds what happened after the key.
    // sync = false (the game): the file is written by a worker thread, the path comes back at once. sync = true (tests): written before returning.
    std::wstring report(std::string_view header, double now, double after = 20.0, bool sync = false);
    void tick(double now, bool sync = false);
    void close();  // tests
}
