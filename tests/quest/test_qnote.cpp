#include "s2m_qnote_logic.h"
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

static int g_fail = 0;
static void check(bool ok, const char* what)
{
    if (!ok)
    {
        ++g_fail;
        std::printf("FAIL %s\n", what);
    }
}

static std::string slurp(const char* p)
{
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

int main(int argc, char** argv)
{
    using namespace s2m_qnote;
    Table t;
    check(t.load("sid\tquest\tnote\r\nEQ52_P_AddNote_PuzirPDANote\tEQ52_P\tEQ52_PuzirPDANote\r\n\r\nbroken line\nNoQuest\t\tx\n") == 1, "header, blank, one-column and empty-quest lines are not rows");
    const Row* r = t.find("eq52_p_addnote_puzirpdanote");
    check(r && r->sid == "EQ52_P_AddNote_PuzirPDANote" && r->quest == "EQ52_P", "lower-case sid from the game finds the row with the exact-case sid and quest");
    check(t.find("EQ52_P_AddNote_PuzirPDANote") == r, "exact-case sid finds the same row");
    check(!t.find("EQ52_P_AddNote_PuzirPDANote_S2C") && !t.find("") && !t.find("Zalesie_Hub_AddNote_Zalesie_NikolaichNote"), "copy sid, empty sid and a node that is not in the table are not rows");
    check(gate(nullptr, true) == Gate::other && gate(r, true) == Gate::copy && gate(r, false) == Gate::local, "gate: not a note node, host-only quest here, quest that runs here");
    std::vector<std::string> q;
    check(push(q, "a", 2) && push(q, "b", 2) && !push(q, "c", 2) && q.size() == 2, "queue keeps at most cap entries between two drains");
    if (argc >= 3)
    {
        Table real;
        int n = real.load(slurp(argv[1]));
        check(n == 345, "data/s2u_qnote.tsv holds 345 rows");
        std::set<std::string> muted;
        std::istringstream in(slurp(argv[2]));
        std::string ln;
        while (std::getline(in, ln))
        {
            while (!ln.empty() && (ln.back() == '\r' || ln.back() == '\n')) ln.pop_back();
            if (ln.rfind("Q\t", 0) != 0) continue;
            size_t e = ln.find('\t', 2);
            muted.insert(lower(ln.substr(2, e == std::string::npos ? std::string::npos : e - 2)));
        }
        int bad = 0;
        for (auto& kv : real.rows)
            if (!muted.count(lower(kv.second.quest)) || kv.second.sid.find("Dialog") != std::string::npos) ++bad;
        check(bad == 0, "every s2u_qnote.tsv row is in a quest that qmute_client.txt mutes on the client, none holds the word Dialog");
        for (const char* s : {"EQ52_P_AddNote_PuzirPDANote", "ANCQ01_AddNote_HvorostPDANote", "E02_MQ02_C02_AddNote_E02_MQ02_Audiolog_BS_Note", "E02_MQ03_C05_AddNote_E02_MQ03_Note_for_Sidor"})
            check(real.find(s) != nullptr, s);
        for (const char* s : {"SmallZone_GD_AddNote_RadSigns", "Zalesie_Hub_AddNote_Zalesie_NikolaichNote", "E02_MQ02_C02_AddNote"})
            check(real.find(s) == nullptr, s);
    }
    std::printf(g_fail ? "qnote: %d failed\n" : "qnote: ok\n", g_fail);
    return g_fail ? 1 : 0;
}
