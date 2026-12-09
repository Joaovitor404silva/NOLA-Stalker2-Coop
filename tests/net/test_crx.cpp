#include "../../src/s2r_net.cpp"

using namespace s2r;

static int fails = 0, checks = 0;
static void check(bool ok, const char* what)
{
    ++checks;
    if (!ok) { ++fails; std::printf("FAIL %s\n", what); }
}

struct RxTest
{
    CRx rx;
    Roster published;
    Stats stats;
    int received = 0, dropped = 0, lastView = -1;
    js::V last;

    RxTest()
    {
        rx.say = [](const std::string&) {};
        rx.warn = [](const char*, const std::string&) {};
        rx.view_bye = [&](int, const std::string&) { ++dropped; };
        rx.publish = [&](const Roster& r) { published = r; };
        rx.roster = [&] { return published; };
        rx.put_view = [&](int v, std::string text, double) {
            ++received;
            lastView = v;
            check(js::parse(text, last), "forwarded snapshot is valid JSON");
        };
    }

    void roster(int self, int count, int omit = -1)
    {
        js::V r = js::V::Object(), peers = js::V::Arr();
        r.set("you", js::V::Int(self));
        r.set("max", js::V::Int(count));
        for (int pid = 1; pid <= count; ++pid) {
            if (pid == omit) continue;
            js::V p = js::V::Object();
            p.set("pid", js::V::Int(pid));
            p.set("sid", js::V::Str("session-" + std::to_string(pid)));
            p.set("st", js::V::Str("up"));
            peers.a.push_back(p);
        }
        r.set("peers", peers);
        rx.rx(proto::pack(proto::T_ROSTER, r), proto::T_ROSTER, 1.0, stats);
    }

    void peer(int pid, int frame = 1)
    {
        js::V p = js::V::Object();
        p.set("pid", js::V::Int(pid));
        p.set("sid", js::V::Str("session-" + std::to_string(pid)));
        p.set("f", js::V::Int(frame));
        p.set("x", js::V::Int(123));
        p.set("x1", js::V::Str("#L:a"));
        rx.rx(proto::pack(proto::T_PEER, p), proto::T_PEER, 2.0, stats);
    }
};

static std::string hdr_dg(const char* nv)
{
    js::V o = js::V::Object();
    o.set("sid", js::V::Str("s1"));
    o.set("f", js::V::Int(1));
    if (nv) o.set("nv", js::V::Str(nv));
    return proto::pack(proto::T_HDR, o);
}

static void t_netver()
{
    {
        proto::Assembler a;
        a.ver = "aaaa";
        std::string msg;
        check(a.feed(hdr_dg("bbbb"), 1.0, msg) == proto::Assembler::Err::ver && a.ver_peer == "bbbb", "#68 netver: a header of another build is refused");
        check(a.feed(hdr_dg(nullptr), 1.0, msg) == proto::Assembler::Err::ver && a.ver_peer == "old", "#68 netver: a header with no build id (older NOLA) is refused");
        check(a.feed(hdr_dg("aaaa"), 1.0, msg) != proto::Assembler::Err::ver, "#68 netver: the same build passes");
        proto::Assembler off;
        check(off.feed(hdr_dg("bbbb"), 1.0, msg) != proto::Assembler::Err::ver, "#68 netver=0: no check (old behaviour)");
    }
    {
        Config c;
        c.maxclients = 2;
        c.ver = "aaaa";
        Hub h(c);
        std::vector<std::string> sent;
        std::string bad;
        h.send = [&](const std::string& dg, const sockaddr_in&) { sent.push_back(dg); return true; };
        h.sendf = h.send;
        h.say = [](const std::string&) {};
        h.warn = [](const char*, const std::string&) {};
        h.view_bye = [](int, const std::string&) {};
        h.publish = [](const Roster&) {};
        h.on_ver = [&](const std::string& v) { bad = v; };
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(5001);
        a.sin_addr.s_addr = htonl(0x7f000001);
        Stats st;
        uint64_t tot = 0;
        h.rx(hdr_dg(nullptr), a, 1.0, st, tot);
        check(h.count() == 0 && bad == "old", "#68 netver hub: an older client is not admitted");
        bool fullv = false;
        for (auto& d : sent)
        {
            uint8_t t = 0;
            js::V o;
            std::string e;
            if (proto::unpack(d, t, o, e) == proto::Unpack::ok && t == proto::T_FULL && o.get("ver") && o.get("ver")->s == "aaaa") fullv = true;
        }
        check(fullv, "#68 netver hub: the refusal names the host build");
        a.sin_port = htons(5002);
        h.rx(hdr_dg("bbbb"), a, 2.0, st, tot);
        check(h.count() == 0 && bad == "bbbb", "#68 netver hub: a client of another build is not admitted");
        a.sin_port = htons(5003);
        h.rx(hdr_dg("aaaa"), a, 3.0, st, tot);
        check(h.count() == 1, "#68 netver hub: a client of the same build is admitted");
    }
    {
        RxTest t;
        std::string hv;
        t.rx.on_ver = [&](const std::string& v) { hv = v; };
        js::V o = js::V::Object();
        o.set("max", js::V::Int(4));
        o.set("ver", js::V::Str("cccc"));
        std::string dg = proto::pack(proto::T_FULL, o);
        t.rx.rx(dg, proto::T_FULL, 1.0, t.stats);
        check(hv == "cccc" && !t.published.full, "#68 netver client: a version refusal is reported as a version mismatch, not as a full host");
    }
}

int main()
{
    t_netver();
    for (int self = 1; self <= 2; ++self) {
        RxTest t;
        int other = 3 - self;
        t.peer(other);
        check(t.received == 0, "peer packets wait for admission");
        t.roster(self, 2);
        check(t.rx.you == self, "roster remembers the assigned player ID");
        check(t.published.you == self, "published roster has the same player ID");
        t.peer(other, 2);
        check(t.received == 1 && t.lastView == 1, "each guest receives the other guest in view 1");
        check(t.last.get("pid") && t.last.get("pid")->num() == other, "snapshot keeps the other guest's ID");
        check(t.last.get("x") && t.last.get("x")->num() == 123, "snapshot keeps the other guest's position");
        check(t.last.get("x1") && t.last.get("x1")->s == "#L:a", "snapshot keeps the other guest's extras");
        t.peer(self);
        check(t.received == 1, "guest does not receive its own snapshot");
        t.peer(other, 1);
        check(t.received == 1 && t.stats.stale == 1, "older peer snapshots are rejected");
        t.roster(self, 2);
        check(t.dropped == 0, "unchanged roster keeps the peer view");
        t.roster(other, 2);
        check(t.rx.you == other, "slot reassignment updates the remembered player ID");
        check(t.dropped == 1 && t.rx.cv[1].pid == -1, "slot reassignment clears the previous peer view");
        t.peer(other);
        check(t.received == 1, "new local player ID is excluded after reassignment");
        t.peer(self);
        check(t.received == 2 && t.lastView == 1, "peer snapshots resume after reassignment");
    }
    for (int self = 1; self <= proto::MAXV; ++self) {
        RxTest t;
        t.roster(self, proto::MAXV);
        for (int pid = 1; pid <= proto::MAXV; ++pid) {
            if (pid == self) continue;
            t.peer(pid);
            int view = pid < self ? pid : pid - 1;
            check(t.lastView == view && t.rx.cv[view].pid == pid, "peer maps to a distinct view for every local slot");
        }
        check(t.received == proto::MAXV - 1, "all other guests are forwarded at maximum capacity");
        int gone = self == 1 ? 2 : 1;
        int view = gone < self ? gone : gone - 1;
        t.roster(self, proto::MAXV, gone);
        check(t.dropped == 1 && t.rx.cv[view].pid == -1, "departed peer is cleared from the view");
    }
    std::printf("%s (%d checks, %d failures)\n", fails ? "FAILED" : "ALL PASS", checks, fails);
    return fails ? 1 : 0;
}
