#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../../src/s2n_puplook.h"

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Game
{
    int rolls = 0;
    std::string roll(const std::string& sid) { ++rolls; return "Ful_" + sid + "/Fac_" + std::to_string(rolls * 7 % 17) + "/Mas_" + std::to_string(rolls * 13 % 52) + "/Bpa_" + std::to_string(rolls % 5); }
};
struct Body
{
    std::string sid, picks;
    std::string gen() const { return sid + "/" + picks; }
};
struct Player
{
    std::map<std::string, std::string> saved;
    std::string sid;
    int rolled = 0, applied = 0, captured = 0;
};

static void dress(bool on, Game& G, Player& P, Body& B, const std::string& armor)
{
    for (int i = 0; i < 4; ++i)
    {
        std::string want = s2npl::armor_gen(armor);
        std::string key = !want.empty() ? want : (!P.sid.empty() ? P.sid : B.sid);
        auto it = P.saved.find(key);
        s2npl::Step st = s2npl::plan(on, B.sid, B.picks, key, it == P.saved.end() ? std::string() : it->second);
        if (on) P.sid = key;
        if (st.act == s2npl::Act::roll) { B.sid = st.sid; B.picks = G.roll(st.sid); ++P.rolled; continue; }
        if (st.act == s2npl::Act::apply) { B.sid = s2npl::gen_sid(it->second); B.picks = it->second.substr(B.sid.size() + 1); ++P.applied; continue; }
        if (st.act == s2npl::Act::capture) { P.saved[key] = B.gen(); ++P.captured; continue; }
        return;
    }
}

static Body spawn(Game& G)
{
    Body b;
    b.sid = "STA_03_a_MeshGenerator";
    b.picks = G.roll(b.sid);
    return b;
}

static void t_table()
{
    CHECK(s2npl::armor_gen("Nasos_Neutral_Armor") == "STA_01_a_MeshGenerator", "Nasos -> %s", s2npl::armor_gen("Nasos_Neutral_Armor").c_str());
    CHECK(s2npl::armor_gen("Newbee_Neutral_Armor") == "STA_22_a_MeshGenerator", "Newbee -> %s", s2npl::armor_gen("Newbee_Neutral_Armor").c_str());
    CHECK(s2npl::armor_gen("Zorya_Neutral_Armor") == "STA_03_a_MeshGenerator", "Zorya takes the generator of its own suit folder, not the first row");
    CHECK(s2npl::armor_gen("Jemmy_Neutral_Armor") == "STA_09_a_MeshGenerator", "Jemmy");
    CHECK(s2npl::armor_gen("Light_Neutral_Helmet").empty(), "a helmet has no body generator");
    CHECK(s2npl::armor_gen("-").empty() && s2npl::armor_gen("").empty(), "no armor");
    CHECK(s2npl::armor_gen("Nasos_Neutral_Armor/../x").empty() && s2npl::armor_gen("Not_An_Armor").empty(), "unknown or unsafe SIDs never reach the game");
    std::set<std::string> seen;
    int n = 0;
    for (const auto& r : s2npl::kArmorGen)
    {
        ++n;
        CHECK(s2npl::sid_ok(r.armor) && s2npl::sid_ok(r.gen), "row %s", r.armor);
        CHECK(seen.insert(r.armor).second, "armor listed once: %s", r.armor);
        CHECK(std::string(r.gen).find("MeshGenerator") != std::string::npos && std::string(r.gen).rfind("Player_", 0) != 0, "NPC generator, not the first-person one: %s", r.gen);
    }
    CHECK(n >= 40, "whole-game table has %d rows", n);
}

static void t_worn()
{
    CHECK(s2npl::body_sid("1=Gun_Lummox_AR,2=GunThreeLine_SP,3=Gun_SkifGun_HG,4=Echo,5=Light_Neutral_Helmet,6=Nasos_Neutral_Armor,16=Binoculars_01") == "Nasos_Neutral_Armor", "slot 6 of the eena007 log line");
    CHECK(s2npl::body_sid("1=GunAKU_PP,5=Light_Neutral_Helmet,6=Newbee_Neutral_Armor,7=GArtifactGravy") == "Newbee_Neutral_Armor", "slot 6 of the zbiglebowski log line");
    CHECK(s2npl::body_sid("1=Gun_Lummox_AR,16=Binoculars_01").empty(), "no body armor worn");
    CHECK(s2npl::body_sid("16=Binoculars_01,6=Zorya_Neutral_Armor") == "Zorya_Neutral_Armor", "order does not matter");
    CHECK(s2npl::body_sid("6=bad sid!").empty() && s2npl::body_sid("").empty() && s2npl::body_sid("66=Nasos_Neutral_Armor").empty(), "bad input");
}

static void t_respawn_keeps_look()
{
    const int kBodies = 9;
    {
        Game G;
        Player P;
        std::set<std::string> looks;
        for (int i = 0; i < kBodies; ++i)
        {
            Body b = spawn(G);
            dress(false, G, P, b, "Nasos_Neutral_Armor");
            looks.insert(b.gen());
        }
        CHECK(looks.size() > 1, "puplook=0 keeps the shipped behaviour: every new body keeps its own random roll (%d looks)", (int)looks.size());
    }
    {
        Game G;
        Player P;
        std::set<std::string> looks;
        for (int i = 0; i < kBodies; ++i)
        {
            Body b = spawn(G);
            dress(true, G, P, b, "Nasos_Neutral_Armor");
            looks.insert(b.gen());
            CHECK(b.sid == "STA_01_a_MeshGenerator", "body %d wears the NPC version of the real armor: %s", i, b.sid.c_str());
        }
        CHECK(looks.size() == 1, "9 bodies of one session (eena007 00:04-00:33 had 9 XSpawnObjBySID) end with one look, got %d", (int)looks.size());
        CHECK(P.rolled == 1 && P.captured == 1 && P.applied == kBodies - 1, "one roll, one capture, the rest put back: rolled=%d captured=%d applied=%d", P.rolled, P.captured, P.applied);
    }
}

static void t_unknown_armor_pins_default()
{
    Game G;
    Player P;
    std::set<std::string> looks;
    for (int i = 0; i < 5; ++i)
    {
        Body b = spawn(G);
        dress(true, G, P, b, i % 2 ? "-" : "");
        looks.insert(b.gen());
        CHECK(b.sid == "STA_03_a_MeshGenerator", "prototype generator kept without armor data");
    }
    CHECK(looks.size() == 1 && P.rolled == 0 && P.captured == 1 && P.applied == 4, "an old-version partner (no PG tag) still keeps one look: looks=%d rolled=%d", (int)looks.size(), P.rolled);
}

static void t_armor_change()
{
    Game G;
    Player P;
    Body b = spawn(G);
    dress(true, G, P, b, "Nasos_Neutral_Armor");
    std::string nasos = b.gen();
    dress(true, G, P, b, "SEVA_Neutral_Armor");
    CHECK(b.sid == "STA_04_a_MeshGenerator" && b.gen() != nasos, "a real armor change changes the suit: %s", b.gen().c_str());
    std::string seva = b.gen();
    dress(true, G, P, b, "Nasos_Neutral_Armor");
    CHECK(b.gen() == nasos, "back to the first armor = the first look again, no new roll");
    Body c = spawn(G);
    dress(true, G, P, c, "");
    CHECK(c.gen() == nasos, "a new body without armor data keeps the last known suit of that player");
    dress(true, G, P, c, "SEVA_Neutral_Armor");
    CHECK(c.gen() == seva && P.rolled == 2, "second suit is remembered too (rolled=%d)", P.rolled);
    Player Q;
    Body d = spawn(G);
    dress(true, G, Q, d, "Nasos_Neutral_Armor");
    CHECK(d.sid == b.sid || d.sid == "STA_01_a_MeshGenerator", "another player with the same armor gets the same suit");
    CHECK(d.gen() != nasos, "but keeps his own face and pack picks, so two players stay apart");
}

static void t_plan_edges()
{
    CHECK(s2npl::plan(true, "", "a/b", "X", "").act == s2npl::Act::keep, "no generator on the body: nothing is done");
    CHECK(s2npl::plan(true, "X", "", "X", "").act == s2npl::Act::keep, "no picks read: nothing is done");
    CHECK(s2npl::plan(false, "X", "a", "Y", "Y/b").act == s2npl::Act::keep, "flag off: nothing is done");
    CHECK(s2npl::plan(true, "X", "a", "", "").act == s2npl::Act::capture, "first body, no armor: its own roll is saved");
    CHECK(s2npl::plan(true, "X", "a", "Y", "").act == s2npl::Act::roll, "first body, armor known: game rolls the armor generator");
    CHECK(s2npl::plan(true, "X", "b", "X", "X/a").act == s2npl::Act::apply, "same generator, other picks: saved picks go back");
    CHECK(s2npl::plan(true, "X", "a", "X", "X/a").act == s2npl::Act::keep, "equal: nothing to do");
    CHECK(s2npl::gen_sid("X/a/b") == "X" && s2npl::gen_sid("X").empty(), "gen_sid");
}

static void t_settle()
{
    s2npl::Settle s;
    CHECK(!s2npl::settle(s, ""), "empty read is never a look");
    CHECK(!s2npl::settle(s, "a"), "first read waits");
    CHECK(!s2npl::settle(s, "a|b"), "a part streamed in: wait again");
    CHECK(s2npl::settle(s, "a|b") && s.cand == "a|b", "two equal reads in a row = settled");
    s2npl::Settle t;
    bool done = false;
    int n = 0;
    for (; n < 50 && !done; ++n) done = s2npl::settle(t, "v" + std::to_string(n));
    CHECK(done && n == s2npl::kSettleTries, "a look that never stops changing is taken after %d reads (got %d)", s2npl::kSettleTries, n);
    CHECK(s2npl::retry(1, 1) && !s2npl::retry(0, 1) && !s2npl::retry(3, s2npl::kSettleTries), "retry while parts are missing, with a cap");
    int redo = 0, made = 0;
    for (int tick = 0; tick < 60; ++tick)
        if (s2npl::redo_ok(redo)) { ++redo; ++made; }
    CHECK(made == s2npl::kRedoMax, "a body the game dresses back is redressed %d times at most, never once per second (got %d in 60 ticks)", s2npl::kRedoMax, made);
}

static void t_wait()
{
    CHECK(!s2npl::look_wait(false, false, 1), "flag off: the body is never hidden for its look");
    CHECK(s2npl::look_wait(true, false, 0), "a new body is not shown before its first look pass");
    CHECK(s2npl::look_wait(true, true, 1) && s2npl::look_wait(true, true, 2) && s2npl::look_wait(true, true, 6), "hidden while the redress or the saved colours are on their way");
    CHECK(!s2npl::look_wait(true, true, 0) && !s2npl::look_wait(true, true, 3) && !s2npl::look_wait(true, true, 4) && !s2npl::look_wait(true, true, 5), "shown once the look is the saved one");
    CHECK(!s2npl::look_wait(true, true, -1) && !s2npl::look_wait(true, true, -2) && !s2npl::look_wait(true, true, -3), "a failed redress never hides the partner");
}

static void t_far()
{
    CHECK(s2npl::far_fresh(false, false, false) && !s2npl::far_fresh(false, true, true), "flag off: far look captured once, never again (shipped behaviour)");
    CHECK(s2npl::far_fresh(true, false, false), "flag on: first capture");
    CHECK(s2npl::far_fresh(true, true, true), "flag on: a new body or a new look is captured again, the far body shows the same partner");
    CHECK(!s2npl::far_fresh(true, true, false), "flag on: nothing new, nothing captured");
}

static void t_far_mesh_cache()
{
    const std::string base = s2npl::far_mesh_row("/Game/PoseBase", false) + "BaseMaterial";
    const std::string body = s2npl::far_mesh_row("/Game/Outfit", true);
    auto hidden = s2npl::far_mesh_row(base);
    auto visible = s2npl::far_mesh_row(body);
    CHECK(hidden && !hidden->visible && hidden->path == "/Game/PoseBase" && hidden->materials == "BaseMaterial",
          "the hidden pose leader stays hidden after saving and loading the look");
    CHECK(visible && visible->visible && visible->path == "/Game/Outfit" && visible->materials.empty(),
          "a visible outfit with no material overrides remains visible");
    CHECK(!s2npl::far_mesh_row("/Game/OldDummy|Material"), "legacy rows without visibility are discarded");
    CHECK(!s2npl::far_mesh_row("1||Material") && !s2npl::far_mesh_row("9|/Game/Outfit|"),
          "cache rows require a mesh path and a valid visibility flag");
}

int main()
{
    t_table();
    t_worn();
    t_respawn_keeps_look();
    t_unknown_armor_pins_default();
    t_armor_change();
    t_plan_edges();
    t_settle();
    t_wait();
    t_far();
    t_far_mesh_cache();
    std::printf("test_nat_puplook: %d ok, %d failed\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
