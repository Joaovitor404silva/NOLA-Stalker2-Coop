#include "s2m_pobj_logic.h"

#include <algorithm>
#include <cstdio>
#include <set>

namespace lg = s2m_pobj::lg;

static int g_fail = 0;
static void check(bool ok, const char* what)
{
    if (ok) return;
    ++g_fail;
    std::printf("FAIL %s\n", what);
}

int main()
{
    lg::Smp s;
    s.seq = 9, s.st = 'f', s.x = 419252, s.y = -569847, s.z = 185, s.rp = -12.5, s.ry = 170.5, s.rr = 33, s.vx = 100, s.vy = -7, s.vz = 50, s.ax = 200, s.ay = -40, s.az = 7;
    s.hx = 419000, s.hy = -569800, s.hz = 100, s.px = 419100, s.py = -569810, s.pz = 101, s.ver = 3, s.own = 2;
    s.mesh = "/Game/Props/SM_Pot.SM_Pot";
    s.cls = "DestructibleObject";
    {
        auto p = lg::parse(lg::live_str(s, true));
        check(p.live.size() == 1 && p.recs.empty() && p.live[0].full && p.live[0].seq == 9 && p.live[0].st == 'f' && lg::same_sample(p.live[0], s), "PO1 long live record round trip: sample");
        check(p.live.size() == 1 && p.live[0].hx == 419000 && p.live[0].pz == 101 && p.live[0].ver == 3 && p.live[0].own == 2 && p.live[0].mesh == s.mesh && p.live[0].cls == s.cls, "PO1 long live record round trip: identity");
        auto q = lg::parse(lg::live_str(s, false));
        check(q.live.size() == 1 && !q.live[0].full && lg::same_sample(q.live[0], s) && q.live[0].mesh.empty(), "PO1 short live record carries the sample only");
        check(lg::live_str(s, false).size() < 90 && lg::live_str(s, true).size() < 220, "PO1 record sizes: short under 90 chars, long under 220");
    }
    {
        lg::Rec r;
        r.hx = 1, r.hy = -2, r.hz = 3, r.x = 400, r.y = 500, r.z = 600, r.rp = 1.5, r.ry = -90, r.rr = 0, r.ver = 7, r.own = 0, r.mesh = s.mesh, r.cls = s.cls;
        auto p = lg::parse(lg::rec_str(r) + ";" + lg::live_str(s, true));
        check(p.recs.size() == 1 && p.live.size() == 1 && p.recs[0].hx == 1 && p.recs[0].z == 600 && p.recs[0].ry == -90 && p.recs[0].ver == 7 && p.recs[0].own == 0 && p.recs[0].mesh == s.mesh, "PO1 rest record round trip next to a live record");
        check(lg::parse("L,0,f,1,2,3,0,0,0,0,0,0,0,0,0").live.empty() && lg::parse("L,5,q,1,2,3,0,0,0,0,0,0,0,0,0").live.empty() && lg::parse("L,5,f,1,2,3,0,0,0,0,0,0,0,0").live.empty(), "PO1 bad live records dropped");
        check(lg::parse("S,1,2,3,4,5,6,0,0,0,-1,0,/Game/A.A,C").recs.empty() && lg::parse("S,1,2,3,4,5,6,0,0,0,1,0,bad path,C").recs.empty() && lg::parse("X,1").live.empty(), "PO1 bad rest records dropped");
        check(lg::parse(std::string(lg::kBudget + 1, 'L')).live.empty(), "PO1 an oversized tag is dropped whole");
    }
    check(!lg::left_rest(2.9 * 2.9) && lg::left_rest(3.1 * 3.1), "PO2 an object left its rest place once it is more than 3 cm away");
    check(lg::mesh_retry(false, false) && lg::mesh_retry(false, true) && lg::mesh_retry(true, false) && !lg::mesh_retry(true, true),
          "PO2 an object first seen before its mesh streamed in is looked up again until its mesh is found; one with its mesh is kept");
    check(lg::polt_src(true, false, false) == lg::PoltSrc::nomesh && lg::polt_src(true, false, true) == lg::PoltSrc::mirror, "PO2 a held object is sent once its mesh is known");
    check(lg::newer(2, 1, 1, 0) && !lg::newer(1, 0, 2, 3) && lg::newer(2, 0, 2, 1) && !lg::newer(2, 1, 2, 0) && !lg::newer(2, 1, 2, 1), "PO2 newest move wins, the lower player id wins a tie (host = 0)");
    check(lg::arb(true, false) == lg::Arb::drive && lg::arb(false, false) == lg::Arb::drive && lg::arb(true, true) == lg::Arb::ignore && lg::arb(false, true) == lg::Arb::yield, "PO2 one object moved on two PCs at once: the host decides");
    check(lg::rx_keep(false, true, false) && lg::rx_keep(false, false, true) && !lg::rx_keep(false, false, false) && lg::rx_keep(true, false, true) && !lg::rx_keep(true, true, false), "PO2 who takes object records");
    check(!lg::move_done(true, true, 30, 0, 1, 8) && !lg::move_done(true, false, 0.5, 2, 1, 8) && lg::move_done(true, false, 1.1, 2, 1, 8) && lg::move_done(true, false, 0, 8.5, 1, 8) && lg::move_done(false, true, 0, 0, 1, 8),
          "PO2 a move ends when the object rests, runs past thrlife or leaves the world, never while a mutant holds it");
    check(lg::bounced(2, 6, 50 * 50, 120) && !lg::bounced(7, 6, 50 * 50, 120) && !lg::bounced(2, 6, 130 * 130, 120), "PO2 a move right after a partner's rest that ends near that rest is a bounce");
    check(!lg::hold_at_host_place(false, 1) && lg::hold_at_host_place(false, 2) && !lg::hold_at_host_place(true, 5), "PO2 after two bounces the client holds the object at the host's place");
    {
        using TI = lg::TxIn;
        std::vector<TI> in = {TI{false, 5.0, 80}, TI{true, 2.0, 200}, TI{false, 1.0, 80}, TI{true, 1.5, 200}};
        check(lg::tx_pick(in, 4000) == std::vector<int>({3, 1, 2, 0}), "PO3 send order: ended objects (oldest first), then moving objects (oldest first)");
        check(lg::tx_pick(in, 200 + 1 + 200 + 1 + 80) == std::vector<int>({3, 1, 2}), "PO3 records are added until the byte budget is full");
        std::vector<TI> many(60, TI{false, 0, 85});
        check(lg::tx_pick(many, lg::kBudget).size() == 46, "PO3 46 short records of 85 chars fit one tag");
    }
    {
        using C = lg::Cand;
        check(lg::twin_pick({C{90 * 90, 1e9, 1e9, true, false}, C{40 * 40, 1e9, 1e9, true, false}, C{10 * 10, 0, 0, false, false}}, 120) == 1, "PO4 twin: nearest object of the same mesh at the previous rest place");
        check(lg::twin_pick({C{1e9, 30 * 30, 1e9, true, false}, C{1e9, 1e9, 5 * 5, true, false}}, 120) == 0, "PO4 twin: else the object whose first place is the sender's first place");
        check(lg::twin_pick({C{1e9, 1e9, 5 * 5, true, false}}, 120) == 0 && lg::twin_pick({C{1e9, 1e9, 130 * 130, true, false}}, 120) == lg::kNone && lg::twin_pick({}, 120) == lg::kNone, "PO4 twin: else the object resting at the sender's first place; nothing outside the radius");
        check(lg::twin_pick({C{5 * 5, 1e9, 1e9, true, true}, C{60 * 60, 1e9, 1e9, true, false}}, 120) == lg::kBusy, "PO4 twin: the right object is busy, no other object is taken in its place");
    }
    {
        lg::RxV V;
        lg::Smp sh = s;
        sh.full = false;
        auto o = lg::rx_step(V, {sh}, 0, 6, 3);
        check(o.start.empty() && V.cm.empty() && V.done.empty(), "PO5 a short record of an unknown object waits for its long record");
        lg::Smp lf = s;
        lf.full = true;
        o = lg::rx_step(V, {lf}, 0.1, 6, 3);
        check(o.start.size() == 1 && o.start[0] == 9, "PO5 the long record starts the object once");
        o = lg::rx_step(V, {lf}, 0.13, 6, 3);
        check(o.start.empty() && o.upd.empty(), "PO5 the same sample read again is not applied twice");
        lg::Smp s2 = sh;
        s2.ry = 190.5;
        o = lg::rx_step(V, {s2}, 0.2, 6, 3);
        check(o.upd.size() == 1 && V.cm[9].s.ry == 190.5 && V.cm[9].s.mesh == s.mesh && V.cm[9].s.hx == s.hx && V.cm[9].s.full, "PO5 a short update keeps the identity of the long record");
        lg::Smp s3 = lf;
        s3.st = 'r', s3.x = 419900, s3.vx = s3.vy = s3.vz = s3.ax = s3.ay = s3.az = 0, s3.ver = 4, s3.own = 1;
        o = lg::rx_step(V, {s3}, 3, 6, 3);
        check(o.rest.size() == 1 && o.gone.empty() && V.cm[9].s.x == 419900 && V.cm[9].s.ver == 4 && V.cm[9].s.own == 1 && V.cm[9].endAt >= 0, "PO5 the rest record ends the move and carries the new version");
        o = lg::rx_step(V, {s3}, 3.1, 6, 3);
        check(o.rest.empty() && o.upd.empty(), "PO5 the rest is applied once");
        o = lg::rx_step(V, {}, 9.5, 6, 3);
        check(o.drop.size() == 1 && V.cm.empty() && V.done.count(9), "PO5 the entry is dropped thrkeep after the rest");
        o = lg::rx_step(V, {lf}, 9.6, 6, 3);
        check(o.start.empty(), "PO5 a done entry never starts again");
        lg::Smp g = lf;
        g.seq = 12, g.st = 'l';
        o = lg::rx_step(V, {g}, 10, 6, 3);
        lg::Smp gx = g;
        gx.st = 'x';
        auto o2 = lg::rx_step(V, {gx}, 10.1, 6, 3);
        check(o.start.size() == 1 && o2.gone.size() == 1 && o2.rest.empty(), "PO5 an object that left the sender's world is let go");
        lg::Smp r1 = lf;
        r1.seq = 20, r1.st = 'r';
        o = lg::rx_step(V, {r1}, 11, 6, 3);
        check(o.rest1.size() == 1 && o.rest1[0].seq == 20 && o.start.empty() && V.done.count(20), "PO5 an object first seen at rest is still put at its rest place, once");
        lg::Smp r2 = r1;
        r2.seq = 21, r2.full = false;
        o = lg::rx_step(V, {r2}, 11.1, 6, 3);
        check(o.rest1.empty() && !V.done.count(21), "PO5 a short rest record of an unknown object is not applied");
        lg::RxV W;
        lg::rx_step(W, {lf}, 0, 6, 3);
        o = lg::rx_step(W, {}, 13, 6, 3);
        check(o.drop.size() == 1, "PO5 a moving object without news for 12 s is let go");
        o = lg::rx_step(W, {}, 17, 6, 3);
        check(W.done.empty() && W.maxSeq == 0, "PO5 an empty tag for threset clears the done list (rejoin)");
    }
    {
        check(lg::fell(-4942, 750, 1500) && lg::fell(-5016, 750, 1500), "PO6 live 2026-11-14: the healthbox at 750 fell to -4942 / -5016 (no floor loaded): a fall through the world");
        check(!lg::fell(727, 750, 1500) && !lg::fell(650, 750, 1500) && !lg::fell(95, 681, 1500), "PO6 a first drop, a fall off a table and a 586 cm throw drop are normal moves");
        check(!lg::fell(2000, 750, 1500) && !lg::fell(-4942, 750, 0), "PO6 a move up is never a fall; thrfall=0 turns the check off");
        lg::Smp f = s;
        f.st = 'r', f.z = -4942, f.pz = 750, f.full = true;
        check(lg::smp_fell(f, 1500), "PO6 a sample far under its sender's rest place fell through the world");
        lg::Smp t = f;
        t.z = 640;
        check(!lg::smp_fell(t, 1500), "PO6 a sample 110 cm under its rest place is a normal fall");
        lg::Smp sh = f;
        sh.full = false;
        check(!lg::smp_fell(sh, 1500), "PO6 a short sample without its rest place is not judged");
        lg::RxV V;
        lg::Smp st = s;
        st.full = true, st.z = 727, st.pz = 750, st.seq = 30;
        lg::rx_step(V, {st}, 0, 6, 3);
        lg::Smp dn = st;
        dn.full = false, dn.z = -4942, dn.pz = 0, dn.st = 'l';
        lg::rx_step(V, {dn}, 0.1, 6, 3);
        check(V.cm.count(30) && lg::smp_fell(V.cm[30].s, 1500), "PO6 a short falling update takes the rest place of its long record, so the receiver sees the fall");
    }
    {
        // live 2026-11-14: 70 objects found late on the client in one 10 s window, pobj scan max 157 ms
        std::vector<double> last(70, -1e9);
        int scans = 0, maxPer = 0;
        std::set<int> tried;
        while ((int)tried.size() < 70 && scans < 100)
        {
            ++scans;
            int done = 0;
            for (int i : lg::retry_order(last))
            {
                if (!lg::retry_more(done, 0.1 * done, lg::kRetryCap, lg::kRetryBudgetMs)) break;
                last[(size_t)i] = scans;
                tried.insert(i);
                ++done;
            }
            maxPer = std::max(maxPer, done);
        }
        check(maxPer <= lg::kRetryCap && maxPer >= 1, "PO7 mesh re-lookups per scan are capped");
        check((int)tried.size() == 70 && scans <= 10, "PO7 70 mesh-less objects are all looked up again within 10 scans (round robin)");
        check(lg::retry_order({5, 1, 3, 1}) == std::vector<int>({1, 3, 2, 0}), "PO7 least recently tried first, ties in scan order");
        check(lg::retry_more(0, 50, 8, 1.5) && !lg::retry_more(1, 1.6, 8, 1.5) && !lg::retry_more(8, 0, 8, 1.5) && lg::retry_more(3, 1.0, 8, 1.5), "PO7 one re-lookup per scan always; none after the cap or the time budget");
    }
    check(lg::held_count(true, false, false) && lg::held_count(false, true, false) && !lg::held_count(false, true, true) && !lg::held_count(false, false, false),
          "PO8 live 01:50:10: a mutant lift of an object already sent as moved is logged and counted as held; the same component twice is not");
    {
        // live 2026-11-14 12:25:33-12:26:57: a thrown sausage crept down a slope (1.2 cm per 100 ms scan) -> host seq 14..47, one client body per seq
        auto records = [](double cmPerTick, double stopAfter) {
            lg::Still st;
            double ax = 0, freeAt = 0, px = 0;
            bool moving = false;
            int recs = 0;
            for (int i = 0; i <= 900; ++i)
            {
                double now = i * 0.1;
                if (now < stopAfter) px = cmPerTick * i;
                if (!moving)
                {
                    if (!lg::start_move((px - ax) * (px - ax), 10)) continue;
                    moving = true, ++recs, st = lg::Still{}, freeAt = now;
                }
                st.see(px, 0, 0, now);
                if (lg::move_done(true, false, now - st.at, now - freeAt, 1.0, 8)) moving = false, ax = px;
            }
            return recs;
        };
        int fast = records(1.2, 1e9), slow = records(0.1, 1e9), thrown = records(30, 2);
        check(fast <= 12, "PO9 creep at 12 cm/s for 90 s: one record lives until thrlife (8 s), not one per second");
        check(slow <= 10, "PO9 creep at 1 cm/s: a new move starts only past thrmove (10 cm) from the rest place");
        check(thrown == 1, "PO9 a throw that stops is one record");
        lg::Still j;
        for (int i = 0; i <= 12; ++i) j.see(i % 2 ? 2 : 0, 0, 0, i * 0.1);
        check(j.at == 0, "PO9 jitter of 2 cm in place is still");
        using B = lg::BodyC;
        check(lg::body_pick({B{14 * 14, 3 * 3, true}}, 120) == 0, "PO9 the next record of a host-only object uses the body resting at its last rest place again");
        check(lg::body_pick({B{100 * 100, 1e9, true}, B{1e9, 10 * 10, true}}, 120) == 1, "PO9 nearest body of the same mesh, by rest place or position");
        check(lg::body_pick({B{5 * 5, 5 * 5, false}, B{130 * 130, 130 * 130, true}}, 120) == lg::kNone && lg::body_pick({}, 120) == lg::kNone, "PO9 no body of another mesh or outside dobjnear");
        lg::RxV V;
        lg::Smp x = s;
        x.st = 'x', x.full = true, x.seq = 40;
        lg::RxOut o = lg::rx_step(V, {x}, 0, 6, 3);
        check(o.gone1.size() == 1 && o.gone1[0].seq == 40 && o.start.empty() && V.done.count(40), "PO9 an object first seen as gone (picked up on the sender) is reported once, so its body goes");
        o = lg::rx_step(V, {x}, 0.1, 6, 3);
        check(o.gone1.empty(), "PO9 the gone record is applied once");
    }
    check(lg::src_hidden(true, true) && !lg::src_hidden(true, false) && !lg::src_hidden(false, true) && !lg::src_hidden(false, false),
          "PO10 eena007 2026-11-14 23:59:56: an object hidden in this game (a ground item a partner took) is never sent as moved; gndstill=0 sends it as before");
    {
        const char* drop = "/Game/_Stalker_2/maps/_Stalker2_WorldMap/WorldMap_WP.WorldMap_WP:PersistentLevel.BP_StaticItemContainer_C_2147072804";
        const char* placed = "/Game/_Stalker_2/maps/_Stalker2_WorldMap/WorldMap_WP.WorldMap_WP:PersistentLevel.BP_StaticItemContainer_C_UAID_D8BBC11C280DF4DD01_1510016301";
        check(lg::rt_item(true, "BP_StaticItemContainer_C", drop) && !lg::rt_item(false, "BP_StaticItemContainer_C", drop),
              "PO11 pair 2 2026-11-17 14:51: a dropped item (runtime container, idrop's) is not a pobj object; pobjrt=0 tracks it as before");
        check(!lg::rt_item(true, "BP_StaticItemContainer_C", placed) && !lg::rt_item(true, "DestructibleObject", "PersistentLevel.DestructibleObject_2147000001"),
              "PO12 placed level items and destructibles stay pobj objects");
    }
    if (g_fail) std::printf("pobj: %d FAIL\n", g_fail);
    else std::printf("pobj: all ok\n");
    return g_fail ? 1 : 0;
}
