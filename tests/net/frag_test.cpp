// Datagram splitter (T_FRAG) + XOR repair: tests\net\build_frag.bat
#include "../../src/s2r_net.h"
#include <cstdio>
#include <fstream>
#include <random>
#include <sstream>

using namespace s2r::proto;
static int g_ok = 0, g_bad = 0;
#define CHECK(c) do { if (c) ++g_ok; else { ++g_bad; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string blob(size_t n, unsigned seed)
{
    std::mt19937 r(seed);
    std::string s(n, '\0');
    for (auto& c : s) c = (char)(r() & 0xff);
    return s;
}

// share of datagrams of `size` bytes that do not arrive when each piece is lost with probability p
static double lost_pct(size_t size, double p, bool split)
{
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> u(0, 1);
    Reasm r; std::string out; std::vector<std::string> f; const int sent = 20000; int got = 0;
    std::string dg = blob(size, 77);
    for (int i = 0; i < sent; ++i)
    {
        if (split)
        {
            frag_split(dg, (uint32_t)i + 1, f);
            for (auto& x : f) if (u(rng) >= p && r.feed(x, 1, i * 0.1, out)) ++got;
        }
        else
        {
            // one UDP datagram over the MTU: IP cuts it into 1472-byte fragments and needs every one
            size_t n = (size + 1471) / 1472; bool all = true;
            for (size_t k = 0; k < n; ++k) all = (u(rng) >= p) && all;
            if (all) ++got;
        }
    }
    return 100.0 * (sent - got) / sent;
}

int main()
{
    std::vector<std::string> f;
    // small datagrams pass untouched
    frag_split(blob(1200, 1), 7, f);
    CHECK(f.size() == 1 && f[0] == blob(1200, 1) && !is_frag(f[0]));
    // every piece fits the safe size, for sizes around the piece borders, up to the largest UDP datagram
    for (size_t n : {1201u, 2199u, 2200u, 2201u, 3300u, 3301u, 3764u, 4400u, 4401u, 5500u, 9367u, 40000u, 65507u})
    {
        std::string dg = blob(n, (unsigned)n);
        frag_split(dg, 100 + (uint32_t)n, f);
        size_t k = (n + FRAG_CH - 1) / FRAG_CH, ng = (k + FRAG_G - 1) / FRAG_G, gs = (k + ng - 1) / ng;
        CHECK(f.size() == k + ng && gs <= FRAG_G);
        bool fit = true;
        for (auto& x : f) fit = fit && x.size() <= MTU_SAFE && is_frag(x);
        CHECK(fit);
        // no loss, in order
        {
            Reasm r; std::string out; int got = 0;
            for (auto& x : f) if (r.feed(x, 1, 0.0, out)) { ++got; CHECK(out == dg); }
            CHECK(got == 1 && r.done == 1 && r.fec == 0);
        }
        // any single lost piece is repaired, pieces in reverse order
        bool one = true;
        for (size_t drop = 0; drop < f.size(); ++drop)
        {
            Reasm r; std::string out; int got = 0;
            for (size_t i = f.size(); i-- > 0;) if (i != drop && r.feed(f[i], 1, 0.0, out)) { ++got; one = one && out == dg; }
            one = one && got == 1;
        }
        CHECK(one);
        // one lost piece in every group at once is repaired too
        {
            Reasm r; std::string out; int got = 0;
            for (size_t i = 0; i < f.size(); ++i) if (!(i < k && i % gs == 0) && r.feed(f[i], 1, 0.0, out)) { ++got; CHECK(out == dg); }
            CHECK(got == 1 && r.fec == 1);
        }
        // two pieces lost in the same group: not delivered, counted lost after the timeout
        if (k >= 2)
        {
            Reasm r; std::string out; int got = 0;
            for (size_t i = 2; i < f.size(); ++i) if (r.feed(f[i], 1, 0.0, out)) ++got;
            CHECK(got == 0);
            std::string o2; std::vector<std::string> f2; std::string dg2 = blob(1500, 9);
            frag_split(dg2, 5, f2);
            int got2 = 0;
            for (auto& x : f2) if (r.feed(x, 1, 3.0, o2)) ++got2;
            CHECK(got2 == 1 && o2 == dg2 && r.lost == 1);
        }
    }
    // over the largest UDP datagram: left alone (the socket refuses it, as before)
    frag_split(blob(70000, 5), 1, f);
    CHECK(f.size() == 1 && !is_frag(f[0]));
    // duplicates do not deliver twice; two senders with the same id do not mix
    {
        std::string a = blob(3000, 21), b = blob(3000, 22);
        std::vector<std::string> fa, fb;
        frag_split(a, 9, fa); frag_split(b, 9, fb);
        Reasm r; std::string out; int na = 0, nb = 0;
        for (size_t i = 0; i < fa.size(); ++i)
        {
            if (r.feed(fa[i], 1, 0.0, out)) { ++na; CHECK(out == a); }
            if (r.feed(fb[i], 2, 0.0, out)) { ++nb; CHECK(out == b); }
            if (r.feed(fa[i], 1, 0.0, out)) ++na;
        }
        CHECK(na == 1 && nb == 1);
    }
    // garbage is rejected, never delivered
    {
        Reasm r; std::string out;
        frag_split(blob(3000, 3), 1, f);
        std::string t = f[0]; t.pop_back();
        CHECK(!r.feed(t, 1, 0.0, out));
        std::string h = f[0].substr(0, 12);
        CHECK(!r.feed(h, 1, 0.0, out));
        std::string big = f[0]; big[12] = big[13] = big[14] = big[15] = (char)0xff;
        CHECK(!r.feed(big, 1, 0.0, out));
        std::string mb = f[0]; mb[12] = 0; mb[13] = 0; mb[14] = 0x10; mb[15] = 0;  // total = 1 MB: over the UDP limit
        CHECK(!r.feed(mb, 1, 0.0, out));
        std::string idx = f[0]; idx[8] = (char)200;
        CHECK(!r.feed(idx, 1, 0.0, out));
        CHECK(r.bad == 5 && r.done == 0 && r.pending() == 0);
    }
    // flood from one address (review 5bb0e995 #2): it only pushes out its own entries, a real datagram in progress survives
    {
        Reasm r; std::string out; std::string dg = blob(3300, 31); std::vector<std::string> real, junk;
        frag_split(dg, 77, real);
        CHECK(!r.feed(real[0], 1, 0.0, out));
        for (uint32_t i = 0; i < 2000; ++i) { frag_split(blob(1300, i), 1000 + i, junk); r.feed(junk[0], 9, 0.001, out); }
        CHECK(r.pending() <= FRAG_PER_SENDER + 1 && r.evict >= 1900);
        int got = 0;
        for (size_t i = 1; i < real.size(); ++i) if (r.feed(real[i], 1, 0.002, out)) ++got;
        CHECK(got == 1 && out == dg);
    }
    // flood from many (spoofed) addresses: the table stays bounded and a real datagram sent after it still arrives
    {
        Reasm r; std::string out; std::vector<std::string> junk, real; std::string dg = blob(4000, 32);
        for (uint32_t i = 0; i < 3000; ++i) { frag_split(blob(1300, i), 5, junk); r.feed(junk[0], 1000 + i, 0.0, out); }
        CHECK(r.pending() <= FRAG_TABLE);
        frag_split(dg, 78, real);
        int got = 0;
        for (auto& x : real) if (r.feed(x, 1, 0.001, out)) ++got;
        CHECK(got == 1 && out == dg && r.pending() <= FRAG_TABLE);
    }
    // a normal sender at 10 Hz never reaches its own cap: nothing is evicted in 60 s of 4 KB snapshots
    {
        Reasm r; std::string out; int got = 0;
        for (int i = 0; i < 600; ++i) { frag_split(blob(4000, (unsigned)i), (uint32_t)i + 1, f); for (auto& x : f) if (r.feed(x, 1, i * 0.1, out)) ++got; }
        CHECK(got == 600 && r.evict == 0 && r.lost == 0);
    }
    // loss model, 2% per packet, measured both ways
    {
        double a3 = lost_pct(3300, 0.02, true), b3 = lost_pct(3300, 0.02, false), a4 = lost_pct(3900, 0.02, true), b4 = lost_pct(3900, 0.02, false);
        std::printf("2%% packet loss, snapshots lost: 3.3 KB split %.2f%% vs one datagram %.2f%%; 3.9 KB split %.2f%% vs one datagram %.2f%%\n", a3, b3, a4, b4);
        CHECK(a3 < 0.6 && b3 > 5.0 && a4 < 0.8 && b4 > 5.0);
    }
    // the header says "fr":1 when this side rebuilds pieces; the receiver learns it and does not show it to the game
    {
        std::ifstream in("fixtures/A_out.json", std::ios::binary);
        std::stringstream ss; ss << in.rdbuf();
        std::string txt = ss.str();
        CHECK(!txt.empty());
        for (int on = 1; on >= 0; --on)
        {
            Sender snd; snd.frag = on == 1;
            AppCache have; std::vector<std::string> out; std::string msg;
            CHECK(snd.split(txt, 1.0, have, out, msg) == Sender::Err::none && !out.empty());
            Assembler as;
            CHECK(!as.frag_ok());
            for (auto& d : out) CHECK(as.feed(d, 1.0, msg) == Assembler::Err::none);
            CHECK(as.frag_ok() == (on == 1));
            std::string json;
            CHECK(as.render(snd.local_need(), 1.0, 0, json) && json.find("\"fr\"") == std::string::npos && json.find("\"x1\"") != std::string::npos);
        }
    }
    // untrusted senders (addresses the hub has not admitted) share a small budget and never push out a trusted sender (review 56d617bb)
    {
        Reasm r; std::string out; std::vector<std::string> real, junk, moved; std::string dg = blob(3300, 41), hdr = blob(2800, 42);
        frag_split(dg, 80, real);
        CHECK(!r.feed(real[0], 1, 0.0, out, true));
        for (uint32_t i = 0; i < 3000; ++i) { frag_split(blob(1300, i), 5, junk); r.feed(junk[0], 5000 + i, 0.001, out, false); }
        CHECK(r.pending() <= FRAG_UNTRUSTED + 1);
        int got = 0;
        for (size_t i = 1; i < real.size(); ++i) if (r.feed(real[i], 1, 0.002, out, true)) ++got;
        CHECK(got == 1 && out == dg);
        // a client on a new, not yet admitted address gets its big header rebuilt once the flood has passed (during a flood of
        // more than FRAG_UNTRUSTED new ids it competes with the junk for the untrusted entries; an admitted client does not)
        frag_split(hdr, 81, moved);
        got = 0;
        for (auto& x : moved) if (r.feed(x, 777, 0.003, out, false)) ++got;
        CHECK(got == 1 && out == hdr);
        // a full table of trusted entries is not touched by an untrusted newcomer beyond the untrusted budget
        Reasm t; uint64_t ev0;
        for (uint32_t s = 0; s < 6; ++s) for (uint32_t i = 0; i < 40; ++i) { frag_split(blob(1300, i), i + 1, junk); t.feed(junk[0], 10 + s, 0.0, out, true); }
        ev0 = t.evict;
        for (uint32_t i = 0; i < 200; ++i) { frag_split(blob(1300, i), 9, junk); t.feed(junk[0], 9000 + i, 0.001, out, false); }
        size_t trusted_left = 0;
        for (uint32_t s = 0; s < 6; ++s) for (uint32_t i = 0; i < 40; ++i) { frag_split(blob(1300, i), i + 1, junk); std::string o; if (t.feed(junk[1], 10 + s, 0.002, o, true)) ++trusted_left; }
        CHECK(ev0 == 0 && trusted_left == 6 * 40 && t.evict == 200 - 16);
        // a table full of trusted datagrams: an unknown sender gets no room and evicts nothing
        Reasm f2; uint64_t done0;
        for (uint32_t s = 0; s < 8; ++s) for (uint32_t i = 0; i < 32; ++i) { frag_split(blob(1300, i), i + 1, junk); f2.feed(junk[0], 10 + s, 0.0, out, true); }
        CHECK(f2.pending() == FRAG_TABLE && f2.evict == 0);
        frag_split(blob(1300, 7), 3, junk);
        CHECK(!f2.feed(junk[0], 9999, 0.001, out, false) && f2.pending() == FRAG_TABLE && f2.evict == 0 && f2.refused == 1 && f2.bad == 0);
        done0 = f2.done;
        for (uint32_t s = 0; s < 8; ++s) for (uint32_t i = 0; i < 32; ++i) { frag_split(blob(1300, i), i + 1, junk); std::string o; f2.feed(junk[1], 10 + s, 0.002, o, true); }
        CHECK(f2.done - done0 == 8 * 32);
        // a sender admitted while its datagram is in flight: the entry becomes trusted and an untrusted flood no longer evicts it
        Reasm u; std::vector<std::string> mid; std::string md = blob(3300, 51);
        frag_split(md, 90, mid);
        CHECK(!u.feed(mid[0], 500, 0.0, out, false));
        CHECK(!u.feed(mid[1], 500, 0.001, out, true));
        for (uint32_t i = 0; i < 500; ++i) { frag_split(blob(1300, i), 4, junk); u.feed(junk[0], 7000 + i, 0.002, out, false); }
        got = 0;
        for (size_t i = 2; i < mid.size(); ++i) if (u.feed(mid[i], 500, 0.003, out, true)) ++got;
        CHECK(got == 1 && out == md);
    }
    // who splits what: only for a peer that said "fr"; hdr_too = false keeps a header whole (client that lost its host for 3 s)
    {
        std::string hdr = "S2"; hdr.push_back((char)PROTO); hdr.push_back((char)T_HDR); hdr += blob(3000, 1);
        std::string app = "S2"; app.push_back((char)PROTO); app.push_back((char)T_APP); app += blob(3000, 2);
        std::string small = "S2"; small.push_back((char)PROTO); small.push_back((char)T_HDR); small += blob(800, 3);
        CHECK(frag_wanted(true, true, true, hdr) && frag_wanted(true, true, true, app));
        CHECK(!frag_wanted(true, true, false, hdr) && frag_wanted(true, true, false, app));
        CHECK(!frag_wanted(true, false, true, hdr) && !frag_wanted(true, false, false, app));
        CHECK(!frag_wanted(false, true, true, hdr) && !frag_wanted(true, true, true, small));
    }
    std::printf("frag_test: %d ok, %d failed\n", g_ok, g_bad);
    return g_bad ? 1 : 0;
}
