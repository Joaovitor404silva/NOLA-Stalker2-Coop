#include "../../src/s2m_savefile.h"
#include "../../src/s2m_strip.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace s2m_savefile;

namespace
{
int g_n = 0, g_ok = 0;
auto rd(const fs::path& p) -> std::string
{
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}
auto check(bool c, const std::string& what) -> void
{
    ++g_n;
    if (c) ++g_ok;
    std::printf("%s %s\n", c ? "ok  " : "FAIL", what.c_str());
}
auto needs_at(const std::string& b, const Parsed& P) -> size_t
{
    size_t p = P.unit.atU148 + 32;
    uint16_t n = 0;
    std::memcpy(&n, &b[p], 2);
    return p + 2 + 4 * (size_t)n + 4;
}
auto getf(const std::string& b, size_t p) -> float
{
    float v = 0;
    std::memcpy(&v, &b[p], 4);
    return v;
}
auto putf(std::string& b, size_t p, float v) -> void
{
    std::memcpy(&b[p], &v, 4);
}
auto fs3(float a, float b, float c) -> std::string
{
    char t[96];
    std::snprintf(t, sizeof t, "radiation %.2f, field %.2f, hunger %.2f", a, b, c);
    return t;
}
}

auto main(int argc, char** argv) -> int
{
    if (argc < 3)
    {
        std::printf("usage: test_savefile_be <raw dir> <expect.tsv>\n");
        return 2;
    }
    std::map<std::string, std::pair<uint32_t, size_t>> want;
    {
        std::ifstream ef(argv[2]);
        std::string name;
        uint32_t money;
        size_t items;
        while (ef >> name >> money >> items) want[name] = {money, items};
    }
    std::vector<fs::path> raws;
    for (auto& e : fs::directory_iterator(argv[1]))
        if (e.path().extension() == ".raw") raws.push_back(e.path());
    std::sort(raws.begin(), raws.end());
    int be = 0, bb = 0;
    for (auto& p : raws)
    {
        std::string b = rd(p), nm = p.stem().string();
        uint32_t ver = b.size() >= 4 ? u32at(b, 0) : 0;
        if (ver == kVersionU21) ++be;
        if (ver == kVersion) ++bb;
        try
        {
            g_acceptU21 = true;
            Parsed P = parse(b);
            Char c = character(b, P);
            std::string next = P.names.name(1, (uint8_t)P.nextUnitSidT, (uint16_t)P.nextUnitSidI);
            Report rep;
            bool same = splice(b, b, Opt{}, rep) == b;
            size_t upg = 0;
            for (auto& it : c.items) upg += it.upgA.size() + it.upgB.size() + it.set48.size() + it.set98.size();
            check(same && !next.empty(), nm + " ver " + std::to_string(ver) + " unit0 end " + std::to_string(P.unit.end) + " next unit " + next + " money " +
                                            std::to_string(c.money) + " items " + std::to_string(c.items.size()) + " upgrades " + std::to_string(upg) +
                                            " self-splice " + (same ? "byte-identical" : "DIFF"));
            auto w = want.find(nm);
            if (w != want.end())
                check(c.money == w->second.first && c.items.size() == w->second.second,
                      nm + " expected money " + std::to_string(w->second.first) + " items " + std::to_string(w->second.second));
        }
        catch (const std::exception& e)
        {
            check(false, nm + " " + e.what());
        }
        if (ver == kVersionU21)
        {
            g_acceptU21 = false;
            bool refused = false;
            try
            {
                parse(b);
            }
            catch (const std::exception&)
            {
                refused = true;
            }
            g_acceptU21 = true;
            check(refused, nm + " savebe=0 refuses the be save");
        }
        if (ver == kVersion)
        {
            s2m_strip::Report sr;
            std::string err;
            int sc = s2m_strip::strip(b, sr, err);
            check(sc == s2m_strip::kOk, nm + " strip on bb save " + std::to_string(sc) + " " + err);
        }
    }
    fs::path hp = fs::path(argv[1]) / "h_bk0202_12B96995.raw", dp = fs::path(argv[1]) / "c_231525_3DD47EF2.raw";
    try
    {
        std::string hb = rd(hp), db = rd(dp);
        Report rep;
        std::string out = splice(hb, db, Opt{}, rep);
        Parsed oP = parse(out), dP = parse(db);
        Char oc = character(out, oP), dc = character(db, dP);
        std::string why;
        check(same_char(oc, dc, why), "be cross splice host world + client character: re-parses, character equals the donor (money " + std::to_string(oc.money) +
                                          ", items " + std::to_string(oc.items.size()) + ") " + why);
    }
    catch (const std::exception& e)
    {
        check(false, std::string("be cross splice ") + e.what());
    }
    try
    {
        std::string hb = rd(hp), db = rd(dp);
        size_t hn = needs_at(hb, parse(hb)), dn = needs_at(db, parse(db));
        putf(hb, hn + 4, 77.f);
        putf(hb, hn + 8, 0.5f);
        putf(db, dn + 4, 3.f);
        putf(db, dn + 8, 0.25f);
        float hh = getf(hb, hn + 20), dh = getf(db, dn + 20);
        check(hh != dh, "data: host and client hunger differ (" + std::to_string(hh) + " / " + std::to_string(dh) + ")");
        Report r1, r2;
        Opt own;
        own.keepPos = false;
        std::string o1 = splice(hb, db, own, r1);
        size_t n1 = needs_at(o1, parse(o1));
        check(o1.compare(n1, 56, db, dn, 56) == 0, "own position splice: the 14 need values (radiation, field, hunger, thirst, sleep...) are the client's: " +
                                                       fs3(getf(o1, n1 + 4), getf(o1, n1 + 8), getf(o1, n1 + 20)));
        std::string o2 = splice(hb, db, Opt{}, r2);
        size_t n2 = needs_at(o2, parse(o2));
        check(getf(o2, n2 + 4) == 3.f && getf(o2, n2 + 20) == dh, "host position splice: radiation and hunger are the client's: " + fs3(getf(o2, n2 + 4), getf(o2, n2 + 8), getf(o2, n2 + 20)));
        check(getf(o2, n2 + 8) == 0.5f, "host position splice: the radiation field value stays with the host's place");
#ifndef HL_BASE_API
        Report r3;
        Opt off;
        off.needs = false;
        std::string o3 = splice(hb, db, off, r3);
        size_t n3 = needs_at(o3, parse(o3));
        check(o3.compare(n3, 56, hb, hn, 56) == 0, "wsneeds=0: the 14 need values stay the host's (old behaviour): " + fs3(getf(o3, n3 + 4), getf(o3, n3 + 8), getf(o3, n3 + 20)));
        Parsed dP = parse(db), oP = parse(o1);
        check(oP.unit.atNeeds == n1 && dP.unit.atNeeds == dn && getf(db, dP.unit.atNeeds + 4 * kNeedDose) == 3.f, "parser: atNeeds is the need block, kNeedDose is the radiation");
        std::string clone = hb;
        std::string how = carry_dose(clone, db);
        size_t nc = needs_at(clone, parse(clone));
        check(getf(clone, nc + 4) == 3.f && getf(clone, nc + 20) == hh && clone.size() == hb.size(), "host-player clone: radiation is the client's, the rest stays the host's (" + how + ")");
        std::string clone0 = hb;
        how = carry_dose(clone0, std::string("junk"));
        check(getf(clone0, needs_at(clone0, parse(clone0)) + 4) == 0.f, "host-player clone, own save unreadable: radiation 0, never the host's (" + how + ")");
#endif
    }
    catch (const std::exception& e)
    {
        check(false, std::string("be need splice ") + e.what());
    }
    check(be >= 5 && bb >= 1, "data: " + std::to_string(be) + " be saves, " + std::to_string(bb) + " bb saves");
    std::printf("%s %d/%d\n", g_ok == g_n ? "PASS" : "FAIL", g_ok, g_n);
    return g_ok == g_n ? 0 : 1;
}
