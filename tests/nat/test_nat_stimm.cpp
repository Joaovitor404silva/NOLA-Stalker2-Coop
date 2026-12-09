#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "../../src/s2n_stimm.h"

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

using namespace s2n_si;

static bool load(const char* path, Gate& g, double& secs)
{
    std::ifstream f(path);
    if (!f) return false;
    std::map<std::string, std::pair<int, int>> by;
    std::string line;
    std::getline(f, line);
    while (std::getline(f, line))
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> c;
        std::stringstream ss(line);
        std::string w;
        while (std::getline(ss, w, '\t')) c.push_back(w);
        if (c.size() != 4) continue;
        if (c[0] == "s_window") { if (c[1] == "ssecs") secs = std::atof(c[3].c_str()); continue; }
        auto it = by.try_emplace(c[0], -1, -1).first;
        if (c[1] == "sty") it->second.first = std::atoi(c[3].c_str());
        else if (c[1] == "ssrc") it->second.second = std::atoi(c[3].c_str());
    }
    for (auto& kv : by)
        if (kv.second.first < 0 || kv.second.second < 0 || !g.add(kv.second.first, kv.second.second)) return false;
    return g.pairs > 0;
}

int main()
{
    const uint32_t pl = 7, npc = 100, anomaly = 0x8001688u;
    Gate g;
    double secs = 0;
    CHECK(load("../../data/revive_immune.tsv", g, secs), "revive_immune.tsv loads, every row usable");
    CHECK(secs > 2.0 && secs < 30.0, "window seconds from the table: %g", secs);

    const int hazard[][2] = {{4, 0}, {4, 17}, {3, 25}, {3, 34}, {3, 28}, {3, 16}, {1, 13}, {1, 35}, {1, 33}, {12, 55}, {5, 18}, {10, 19}, {2, 14}, {6, 1}, {6, 31}, {6, 26}, {6, 30}};
    for (auto& h : hazard) CHECK(g.has((uint8_t)h[0], (uint8_t)h[1]), "hazard pair %d/%d is in the table", h[0], h[1]);
    const int attack[][2] = {{6, 2}, {6, 23}, {6, 24}, {6, 4}, {6, 0}, {6, 5}, {6, 6}, {6, 7}, {6, 8}, {6, 9}, {6, 10}, {6, 11}, {6, 12}, {6, 3}, {6, 48},
                             {7, 45}, {7, 0}, {8, 21}, {9, 20}, {0, 0}, {6, 40}, {1, 41}, {2, 42}, {3, 43}};
    for (auto& a : attack) CHECK(!g.has((uint8_t)a[0], (uint8_t)a[1]), "attack pair %d/%d is not in the table", a[0], a[1]);

    const int64_t until = 5200;
    CHECK(g.hold(pl, pl, 4, 0, 0, until), "radiation tier tick, self attacker, window start");
    CHECK(g.hold(anomaly, pl, 3, 25, 5199, until), "chemical anomaly tick, last ms of the window");
    CHECK(!g.hold(anomaly, pl, 3, 25, 5200, until), "window end is exclusive");
    CHECK(!g.hold(anomaly, pl, 3, 25, 9000, until), "after the window");
    CHECK(!g.hold(anomaly, pl, 3, 25, 100, 0), "gate not armed");
    CHECK(!g.hold(npc, pl, 5, 18, 100, until), "hazard pair from a real attacker stays real");
    CHECK(!g.hold(npc, pl, 1, 13, 100, until), "burn from a real attacker stays real");
    CHECK(!g.hold(pl, pl, 6, 2, 100, until), "routed bullet (self attacker) stays real");
    CHECK(!g.hold(pl, pl, 6, 4, 100, until), "own grenade stays real");
    CHECK(!g.hold(pl, pl, 7, 45, 100, until), "fall stays real");
    CHECK(!g.hold(0xFFFFFFFEu, pl, 6, 2, 100, until), "bullet without attacker stays real");
    CHECK(g.hold(0xFFFFFFFEu, pl, 1, 13, 100, until), "burn without attacker is held");

    Gate e;
    CHECK(!e.add(32, 0) && !e.add(-1, 0) && !e.add(0, 256) && e.pairs == 0, "out of range pairs refused");
    CHECK(e.add(4, 0) && e.add(4, 0) && e.pairs == 1, "duplicate pair counted once");
    CHECK(!e.has(40, 0), "type over 31 never matches");
    e.clear();
    CHECK(e.pairs == 0 && !e.has(4, 0), "clear");

    Stats s;
    CHECK(s.text() == "none", "empty stats");
    s.add(4, 0, 38.67);
    s.add(1, 13, 0.16);
    s.add(1, 13, 0.16);
    CHECK(s.n == 3 && s.by.size() == 2 && s.by[1].n == 2, "stats grouped by pair");
    CHECK(s.text() == "4/0 x1 (38.7), 1/13 x2 (0.3)", "stats text: %s", s.text().c_str());

    std::printf("nat_stimm ok=%d fail=%d\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
