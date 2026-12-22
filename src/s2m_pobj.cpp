#include "s2m_pobj_logic.h"
#include "s2x.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <map>
#include <set>
#include <string>
#include <vector>

extern "C" uint64_t s2x_load_asset(const wchar_t* path);
extern "C" uint64_t s2x_spawn_actor(const wchar_t* cls, double x, double y, double z, double pitch, double yaw, double roll);

namespace s2m_pobj
{
    namespace
    {
        using x0::Call;
        using x0::Ref;
        using x0::Vec3;
        constexpr x0::Mod MOD = x0::Mod::world;
        const char* const kClasses = "DestructibleObject,BP_StaticItemContainer_C";

        bool valid(const Ref& r) { return r.valid(); }
        std::wstring wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }
        uint64_t rkey(const Ref& r) { return (static_cast<uint64_t>(static_cast<uint32_t>(r.idx)) << 32) | static_cast<uint32_t>(r.serial); }
        double dist2(const Vec3& a, const Vec3& b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z); }
        bool loc(const Ref& a, Vec3& v) { return valid(a) && x0::call_v(a, L"K2_GetActorLocation", v); }
        bool cloc(const Ref& c, Vec3& v) { return valid(c) && x0::call_v(c, L"K2_GetComponentLocation", v); }
        Ref local_pawn() { return x0::first_of(L"BP_Stalker2Character_C"); }
        Ref pref(const Ref& r, const char* p)
        {
            Ref o;
            if (valid(r) && x0::prop<Ref>(r, p, o) && valid(o)) return o;
            return Ref{};
        }
        Ref asset(const std::string& path)
        {
            if (path.empty()) return Ref{};
            std::wstring w = wide(path);
            Ref a = x0::find_path(w.c_str());
            if (valid(a)) return a;
            uint64_t p = s2x_load_asset(w.c_str());
            if (p) a = Ref::addr(p);
            return valid(a) ? a : Ref{};
        }
        void kill(Ref& a)
        {
            if (valid(a)) x0::call0(a, L"K2_DestroyActor");
            a.reset();
        }
        Ref mesh_comp(const Ref& a, std::string& mesh)
        {
            for (int pass = 0; pass < 3; ++pass)
            {
                Ref c;
                if (pass == 0) c = pref(a, "StaticMeshComponent");
                else if (pass == 1) c = x0::call_o(a, L"K2_GetRootComponent");
                else
                {
                    Ref cls = x0::find_path(L"/Script/Engine.StaticMeshComponent");
                    if (!valid(cls)) break;
                    Call k(a, L"GetComponentByClass");
                    k.o(L"ComponentClass", cls);
                    if (k.run()) c = k.ro();
                }
                Ref sm = pref(c, "StaticMesh");
                if (!valid(sm)) continue;
                mesh = lg::asset_path(x0::full_name(sm));
                if (!mesh.empty()) return c;
            }
            mesh.clear();
            return Ref{};
        }

        struct Obj
        {
            Ref a;
            Ref pc;
            std::string mesh, cls;
            Vec3 home, anchor, remotePos;
            double rp = 0, ry = 0, rr = 0, remoteAt = -1e9, startSince = 1e9, tryAt = -1e9;
            int ver = 0, own = 0, rec = -1, bounces = 0;
            bool pinned = false;
        };

        struct Src
        {
            Ref a;
            Ref c;
            Ref pc;
            lg::Smp s;
            lg::Still still;
            Vec3 prev;
            double prevAt = 0, t0 = 0, endAt = -1, freeAt = -1, sentEnd = -1;
            int skipView = -1;
        };

        struct Body
        {
            Ref a;
            Ref pc;
            std::string mesh;
            Vec3 at;
        };

        struct Drv
        {
            Ref a;
            Ref pc;
            bool ok = false, spawned = false, wasSim = false, wasGrav = true, grav = true, rested = false, fellSaid = false;
            int rseq = 0;
            lg::Smp last;
            double t0 = 0, endAt = -1;
        };

        struct St
        {
            std::map<uint64_t, Obj> objs;
            std::vector<lg::Rec> tab;
            std::vector<Src> src;
            std::map<int, lg::RxV> rx;
            std::map<int, std::map<int, Drv>> drv;
            std::vector<Body> bodies;
            std::set<uint64_t> possSeen;
            std::set<uint64_t> hidSaid;
            std::map<uint64_t, bool> rtSeen;
            int nRt = 0;
            int seq = 0;
            uint64_t pawnKey = 0;
            int gos[x0::kMaxClients] = {};
            double logAt = 0, scanMs = 0, scanMax = 0, bodyAt = 0;
            int scans = 0, logN = 0, err = 0;
            int nReuse = 0, nBodyGone = 0, nGoneTx = 0;
            int nSrc = 0, nHeld = 0, nHeldSkip = 0, nLocalHeld = 0, nTwin = 0, nBody = 0, nFail = 0, nFar = 0, nBusy = 0, nIgn = 0, nYield = 0, nRest1 = 0, nRec = 0, nRecKept = 0, nLoad = 0, nHold = 0, nRelay = 0, nGossip = 0, nFall = 0, nFallRx = 0, nLate = 0, nHid = 0;
        };
        St g;

        void plog(const std::string& s)
        {
            if (++g.logN <= 20) x0::log(s);
        }
        void err(const char* where, const char* what)
        {
            if (++g.err <= 10) x0::log(std::string("NOLA pobj: error in ") + where + ": " + what);
        }
        bool on() { return x0::fi("thrphys", 1) == 1; }
        double near() { return x0::fd("dobjnear", 120); }
        double fall_cm() { return x0::fd("thrfall", 1500); }
        Obj* obj_of(const Ref& a)
        {
            auto it = g.objs.find(rkey(a));
            return it == g.objs.end() ? nullptr : &it->second;
        }
        Vec3 rpos(const lg::Rec& r) { return Vec3{r.x, r.y, r.z}; }
        Vec3 rhome(const lg::Rec& r) { return Vec3{r.hx, r.hy, r.hz}; }

        void rec_put(Obj& ob)
        {
            if (ob.rec < 0 || ob.rec >= (int)g.tab.size())
            {
                g.tab.push_back(lg::Rec{});
                ob.rec = (int)g.tab.size() - 1;
            }
            lg::Rec& r = g.tab[(size_t)ob.rec];
            r.hx = ob.home.x, r.hy = ob.home.y, r.hz = ob.home.z;
            r.x = ob.anchor.x, r.y = ob.anchor.y, r.z = ob.anchor.z;
            r.rp = ob.rp, r.ry = ob.ry, r.rr = ob.rr;
            r.ver = ob.ver, r.own = ob.own, r.mesh = ob.mesh, r.cls = ob.cls, r.dead = false;
        }

        void put_at(const Ref& pc, double x, double y, double z, double rp, double ry, double rr)
        {
            Call(pc, L"K2_SetWorldLocationAndRotation").v(L"NewLocation", Vec3{x, y, z}).r(L"NewRotation", x0::Rot{rp, ry, rr}).b(L"bSweep", false).b(L"bTeleport", true).run();
        }
        void set_vel(const Ref& pc, const Vec3& lin, const Vec3& ang)
        {
            Call(pc, L"SetPhysicsLinearVelocity").v(L"NewVel", lin).b(L"bAddToCurrent", false).run();
            Call(pc, L"SetPhysicsAngularVelocityInDegrees").v(L"NewAngVel", ang).b(L"bAddToCurrent", false).run();
        }
        void rest_at(const Ref& pc, double x, double y, double z, double rp, double ry, double rr)
        {
            put_at(pc, x, y, z, rp, ry, rr);
            set_vel(pc, Vec3{}, Vec3{});
            Call(pc, L"PutRigidBodyToSleep").run();
        }

        void partner_rest(Obj& ob, const Ref& pc, double x, double y, double z, double rp, double ry, double rr, int ver, int own, double now)
        {
            ob.anchor = Vec3{x, y, z};
            ob.rp = rp, ob.ry = ry, ob.rr = rr;
            ob.ver = ver, ob.own = own;
            ob.remoteAt = now;
            ob.remotePos = ob.anchor;
            rec_put(ob);
            if (!lg::hold_at_host_place(x0::is_host(), ob.bounces) || ob.pinned) return;
            Call(pc, L"SetSimulatePhysics").b(L"bSimulate", false).run();
            ob.pinned = true;
            g.nHold++;
            plog(lg::fmt_line("NOLA pobj: object class %s moved by itself twice right after the host put it at rest: it is now held at the host's place %.0f,%.0f,%.0f", ob.cls.c_str(), x, y, z));
        }

        bool read(Src& o, double now)
        {
            Vec3 v;
            if (!cloc(o.pc, v)) return false;
            x0::Rot r{};
            {
                Call k(o.pc, L"K2_GetComponentRotation");
                if (k.run()) k.rr(r);
            }
            Vec3 lv, av;
            x0::call_v(o.pc, L"GetPhysicsLinearVelocity", lv);
            x0::call_v(o.pc, L"GetPhysicsAngularVelocityInDegrees", av);
            double dt = now - o.prevAt;
            double mv = o.prevAt > 0 ? std::sqrt(dist2(v, o.prev)) : 0;
            if (std::fabs(lv.x) + std::fabs(lv.y) + std::fabs(lv.z) < 1 && dt > 0.01 && mv > 2) lv = Vec3{(v.x - o.prev.x) / dt, (v.y - o.prev.y) / dt, (v.z - o.prev.z) / dt};
            o.s.x = v.x, o.s.y = v.y, o.s.z = v.z;
            o.s.vx = lv.x, o.s.vy = lv.y, o.s.vz = lv.z;
            o.s.rp = r.pitch, o.s.ry = r.yaw, o.s.rr = r.roll;
            o.s.ax = av.x, o.s.ay = av.y, o.s.az = av.z;
            o.still.see(v.x, v.y, v.z, now);
            o.prev = v;
            o.prevAt = now;
            return true;
        }

        Src* src_of(const Ref& a)
        {
            for (auto& o : g.src)
                if (o.endAt < 0 && o.a.same(a)) return &o;
            return nullptr;
        }

        bool start_src(Obj& ob, const Ref& comp, double now)
        {
            Src o;
            o.a = ob.a;
            o.c = comp;
            o.pc = ob.pc;
            o.s.st = valid(comp) ? 'f' : 'l';
            o.s.full = true;
            o.s.hx = ob.home.x, o.s.hy = ob.home.y, o.s.hz = ob.home.z;
            o.s.px = ob.anchor.x, o.s.py = ob.anchor.y, o.s.pz = ob.anchor.z;
            o.s.ver = ob.ver, o.s.own = ob.own;
            o.s.mesh = ob.mesh, o.s.cls = ob.cls;
            o.t0 = now;
            if (!valid(comp)) o.freeAt = now;
            if (!read(o, now)) return false;
            g.seq = g.seq % 9999 + 1;
            o.s.seq = g.seq;
            ob.startSince = now - ob.remoteAt;
            g.src.push_back(o);
            plog(lg::fmt_line("NOLA pobj: my object seq=%d class %s %s: rest place %.0f,%.0f,%.0f now %.0f,%.0f,%.0f vel=%.0f,%.0f,%.0f mesh=%s", o.s.seq, ob.cls.c_str(), valid(comp) ? "is held by a mutant" : "moved", o.s.px, o.s.py, o.s.pz,
                              o.s.x, o.s.y, o.s.z, o.s.vx, o.s.vy, o.s.vz, ob.mesh.c_str()));
            return true;
        }

        bool hidden_src(const Obj& ob, uint64_t key)
        {
            bool hid = false;
            if (!lg::src_hidden(x0::fi("gndstill", 1) == 1, x0::prop<bool>(ob.a, "bHidden", hid) && hid)) return false;
            if (!g.hidSaid.insert(key).second) return true;
            g.nHid++;
            Vec3 q;
            cloc(ob.pc, q);
            plog(lg::fmt_line("NOLA pobj: my object class %s at %.0f,%.0f,%.0f (rest place %.0f,%.0f,%.0f) is hidden in this game (taken by a player): its movement is not sent mesh=%s", ob.cls.c_str(), q.x, q.y, q.z, ob.anchor.x, ob.anchor.y,
                              ob.anchor.z, ob.mesh.c_str()));
            return true;
        }

        void set_grav(Drv& d, bool grav)
        {
            if (!valid(d.pc) || d.grav == grav) return;
            Call(d.pc, L"SetEnableGravity").b(L"bGravityEnabled", grav).run();
            d.grav = grav;
        }
        void fell_rx(Drv& d, const lg::Smp& e)
        {
            g.nFallRx++;
            if (d.fellSaid) return;
            d.fellSaid = true;
            plog(lg::fmt_line("NOLA pobj: partner object seq=%d is at %.0f,%.0f,%.0f, %.0f cm under its rest place %.0f,%.0f,%.0f (fell through the partner's world, limit thrfall=%.0f): not applied here", e.seq, e.x, e.y, e.z, e.pz - e.z, e.px, e.py,
                              e.pz, fall_cm()));
        }
        void drive(Drv& d, const lg::Smp& e)
        {
            if (lg::smp_fell(e, fall_cm()))
            {
                fell_rx(d, e);
                return;
            }
            d.last = e;
            if (!d.ok || !valid(d.pc)) return;
            set_grav(d, e.st == 'f' ? false : d.wasGrav);
            put_at(d.pc, e.x, e.y, e.z, e.rp, e.ry, e.rr);
            set_vel(d.pc, Vec3{e.vx, e.vy, e.vz}, Vec3{e.ax, e.ay, e.az});
        }
        void take(Drv& d)
        {
            d.ok = valid(d.pc);
            if (!d.ok) return;
            d.wasSim = x0::call_b(d.pc, L"IsSimulatingPhysics", false);
            d.wasGrav = d.grav = x0::call_b(d.pc, L"IsGravityEnabled", true);
            if (!d.wasSim) Call(d.pc, L"SetSimulatePhysics").b(L"bSimulate", true).run();
        }
        void release(Drv& d)
        {
            if (!d.ok || !valid(d.pc)) return;
            set_grav(d, d.wasGrav);
            if (!d.wasSim) Call(d.pc, L"SetSimulatePhysics").b(L"bSimulate", false).run();
        }
        void drop(Drv& d)
        {
            if (!d.rested)
            {
                release(d);
                if (d.ok && !d.spawned)
                {
                    Vec3 q;
                    Obj* ob = obj_of(d.a);
                    if (ob && cloc(d.pc, q) && !lg::fell(q.z, ob->anchor.z, fall_cm())) ob->anchor = q;
                }
            }
            if (d.spawned) kill(d.a);
        }

        std::set<uint64_t> driven()
        {
            std::set<uint64_t> u;
            for (auto& [v, m] : g.drv)
                for (auto& [s, d] : m)
                    if (d.ok && valid(d.a) && !d.spawned && !d.rested) u.insert(rkey(d.a));
            return u;
        }

        Obj* add_obj(const Ref& r, const std::set<int>& linked, double now)
        {
            Obj ob;
            ob.a = r;
            ob.cls = x0::class_name(r);
            ob.pc = mesh_comp(r, ob.mesh);
            Vec3 q;
            if (!cloc(ob.pc, q)) ob.pc.reset();
            ob.home = ob.anchor = q;
            if (valid(ob.pc))
            {
                Call k(ob.pc, L"K2_GetComponentRotation");
                x0::Rot rot{};
                if (k.run() && k.rr(rot)) ob.rp = rot.pitch, ob.ry = rot.yaw, ob.rr = rot.roll;
                double n2 = near() * near();
                int at = -1, hm = -1;
                for (int i = 0; i < (int)g.tab.size(); ++i)
                {
                    const lg::Rec& rc = g.tab[(size_t)i];
                    if (rc.dead || rc.mesh != ob.mesh || linked.count(i)) continue;
                    if (dist2(q, rpos(rc)) <= n2) { at = i; break; }
                    if (hm < 0 && dist2(q, rhome(rc)) <= n2) hm = i;
                }
                int i = at >= 0 ? at : hm;
                if (i >= 0 && lg::fell(g.tab[(size_t)i].z, q.z, fall_cm()))
                {
                    const lg::Rec& rc = g.tab[(size_t)i];
                    g.nFallRx++;
                    plog(lg::fmt_line("NOLA pobj: known rest place %.0f,%.0f,%.0f of object class %s is %.0f cm under its place here %.0f,%.0f,%.0f (fell through a world, limit thrfall=%.0f): not used", rc.x, rc.y, rc.z, ob.cls.c_str(),
                                      q.z - rc.z, q.x, q.y, q.z, fall_cm()));
                    g.tab[(size_t)i].dead = true;
                    i = -1;
                }
                if (i >= 0)
                {
                    const lg::Rec rc = g.tab[(size_t)i];
                    ob.rec = i;
                    ob.home = rhome(rc);
                    ob.ver = rc.ver, ob.own = rc.own;
                    ob.rp = rc.rp, ob.ry = rc.ry, ob.rr = rc.rr;
                    if (at < 0)
                    {
                        rest_at(ob.pc, rc.x, rc.y, rc.z, rc.rp, rc.ry, rc.rr);
                        ob.anchor = rpos(rc);
                        ob.remoteAt = now;
                        ob.remotePos = ob.anchor;
                        g.nLoad++;
                        plog(lg::fmt_line("NOLA pobj: object class %s came into this world at its first place %.0f,%.0f,%.0f: put at its known rest place %.0f,%.0f,%.0f (version %d by player %d)", ob.cls.c_str(), q.x, q.y, q.z, rc.x,
                                          rc.y, rc.z, rc.ver, rc.own));
                    }
                }
            }
            return &g.objs.emplace(rkey(r), ob).first->second;
        }

        Obj* known(const Ref& r, const std::set<int>& linked, double now)
        {
            auto it = g.objs.find(rkey(r));
            bool seen = it != g.objs.end();
            if (!lg::mesh_retry(seen, seen && (valid(it->second.pc) || !it->second.mesh.empty()))) return &it->second;
            if (seen) g.objs.erase(it);
            Obj* ob = add_obj(r, linked, now);
            if (seen && valid(ob->pc))
            {
                g.nLate++;
                plog(lg::fmt_line("NOLA pobj: object class %s had no mesh when first seen, now found: mesh=%s", ob->cls.c_str(), ob->mesh.c_str()));
            }
            return ob;
        }

        std::vector<std::string> classes()
        {
            std::vector<std::string> out;
            for (auto& c : lg::cut(x0::fs("thrphyscls", kClasses), ','))
                if (!c.empty() && lg::path_ok(c)) out.push_back(c);
            return out;
        }

        void wipe(const char* why)
        {
            for (auto& [v, m] : g.drv)
                for (auto& [s, d] : m) drop(d);
            for (auto& b : g.bodies) kill(b.a);
            bool had = !g.objs.empty() || !g.tab.empty();
            double la = g.logAt;
            g = St{};
            g.logAt = la;
            if (had) x0::log(std::string("NOLA pobj: ") + why + ": object places forgotten");
        }

        // A moved object of mine that is gone while I am near (picked up, destroyed): a partner may keep a body made for
        // it at its rest place, so one 'x' record at that place is sent.
        // One ended 'x' record (gone); skipView = the view it came from when the host relays a client's gone.
        int queue_gone(const lg::Smp& s, const Ref& a, int skipView, double now)
        {
            Src o;
            o.a = a;
            o.s = s;
            o.s.st = 'x';
            o.s.full = true;
            o.skipView = skipView;
            o.t0 = o.endAt = o.prevAt = now;
            g.seq = g.seq % 9999 + 1;
            o.s.seq = g.seq;
            g.src.push_back(o);
            g.nGoneTx++;
            return o.s.seq;
        }
        void send_gone(const Obj& ob, uint64_t key, double now)
        {
            for (auto& o : g.src)
                if (rkey(o.a) == key && (o.endAt < 0 || o.s.st == 'x')) return;
            lg::Smp s;
            s.x = s.px = ob.anchor.x, s.y = s.py = ob.anchor.y, s.z = s.pz = ob.anchor.z;
            s.rp = ob.rp, s.ry = ob.ry, s.rr = ob.rr;
            s.hx = ob.home.x, s.hy = ob.home.y, s.hz = ob.home.z;
            s.ver = ob.ver, s.own = ob.own;
            s.mesh = ob.mesh, s.cls = ob.cls;
            Src o;
            o.s.seq = queue_gone(s, ob.a, -1, now);
            plog(lg::fmt_line("NOLA pobj: my object seq=%d class %s is gone from its rest place %.0f,%.0f,%.0f (picked up or destroyed): sent as gone", o.s.seq, ob.cls.c_str(), ob.anchor.x, ob.anchor.y, ob.anchor.z));
        }

        void scan_objs(double now)
        {
            std::set<uint64_t> busy = driven();
            for (auto& o : g.src)
                if (o.endAt < 0 && valid(o.a)) busy.insert(rkey(o.a));
            std::set<int> linked;
            for (auto& [k, ob] : g.objs)
                if (ob.rec >= 0) linked.insert(ob.rec);
            std::vector<Ref> retry;
            std::vector<double> lastTry;
            std::set<uint64_t> retried;
            const bool rtOn = x0::fi("pobjrt", 1) == 1;
            for (const std::string& cls : classes())
                for (auto& r : x0::all_of(wide(cls).c_str(), 0.1))
                {
                    uint64_t key = rkey(r);
                    if (rtOn)
                    {
                        auto rt = g.rtSeen.find(key);
                        if (rt == g.rtSeen.end())
                        {
                            bool skip = lg::rt_item(true, cls, x0::full_name(r));
                            rt = g.rtSeen.emplace(key, skip).first;
                            if (skip) g.nRt++;
                        }
                        if (rt->second)
                        {
                            g.objs.erase(key);
                            continue;
                        }
                    }
                    auto it = g.objs.find(key);
                    if (it != g.objs.end() && !valid(it->second.pc) && it->second.mesh.empty())
                    {
                        if (!retried.insert(key).second) continue;
                        retry.push_back(r);
                        lastTry.push_back(it->second.tryAt);
                        continue;
                    }
                    if (it == g.objs.end() || !valid(it->second.pc))
                    {
                        Obj* nb = known(r, linked, now);
                        if (nb->rec >= 0) linked.insert(nb->rec);
                        continue;
                    }
                    Obj& ob = it->second;
                    if (ob.pinned || busy.count(key)) continue;
                    Vec3 q;
                    if (!cloc(ob.pc, q) || !lg::start_move(dist2(q, ob.anchor), x0::fd("thrmove", 10))) continue;
                    if (hidden_src(ob, key)) continue;
                    if (start_src(ob, Ref{}, now)) g.nSrc++;
                }
            auto r0 = std::chrono::steady_clock::now();
            int done = 0;
            for (int i : lg::retry_order(lastTry))
            {
                double spent = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count();
                if (!lg::retry_more(done, spent, lg::kRetryCap, lg::kRetryBudgetMs)) break;
                ++done;
                Obj* nb = known(retry[(size_t)i], linked, now);
                nb->tryAt = now;
                if (nb->rec >= 0) linked.insert(nb->rec);
            }
            Vec3 pp;
            bool hasP = loc(local_pawn(), pp);
            double r2 = x0::fd("dobjr", 2500) * x0::fd("dobjr", 2500);
            for (auto it = g.objs.begin(); it != g.objs.end();)
            {
                if (valid(it->second.a)) { ++it; continue; }
                Obj& ob = it->second;
                if (ob.rec >= 0 && ob.rec < (int)g.tab.size() && hasP && dist2(pp, ob.anchor) <= r2)
                {
                    g.tab[(size_t)ob.rec].dead = true;
                    if (ob.ver >= 1) send_gone(ob, it->first, now);
                }
                it = g.objs.erase(it);
            }
        }

        void scan_held(double now)
        {
            if (x0::fi("thrpolt", 1) != 1)
            {
                g.possSeen.clear();
                return;
            }
            bool host = x0::is_host();
            std::set<uint64_t> live;
            for (auto& c : x0::all_of(L"PossessedObjectComponent", 0))
            {
                uint64_t key = rkey(c);
                live.insert(key);
                if (g.possSeen.count(key)) continue;
                Ref ow = x0::call_o(c, L"GetOwner");
                std::string cls = valid(ow) ? x0::class_name(ow) : std::string("-");
                if (!host)
                {
                    g.nLocalHeld++;
                    plog("NOLA pobj: a mutant in this client's own game holds an object (owner class " + cls + "): this game did it, the host did not order it");
                }
                if (Src* x = valid(ow) ? src_of(ow) : nullptr)
                {
                    if (lg::held_count(false, true, valid(x->c) && rkey(x->c) == key))
                    {
                        g.nHeld++;
                        plog(lg::fmt_line("NOLA pobj: my object seq=%d class %s is held by a mutant (it was already sent as moved): now %.0f,%.0f,%.0f vel=%.0f,%.0f,%.0f mesh=%s", x->s.seq, cls.c_str(), x->s.x, x->s.y, x->s.z,
                                          x->s.vx, x->s.vy, x->s.vz, x->s.mesh.c_str()));
                    }
                    x->c = c;
                    x->freeAt = -1;
                    continue;
                }
                if (valid(ow) && lg::rt_item(x0::fi("pobjrt", 1) == 1, cls, x0::full_name(ow)))
                {
                    // a mutant lifting a dropped item: idrop owns it, a pobj body would be bound as its mirror
                    g.nRt++;
                    plog("NOLA pobj: dropped item held by a mutant is left to idrop, not sent");
                    continue;
                }
                bool pawn = valid(ow) && x0::is_a(ow, L"Pawn");
                Obj* ob = valid(ow) && !pawn ? known(ow, std::set<int>{}, now) : nullptr;
                if (ob && valid(ob->pc) && hidden_src(*ob, rkey(ow))) continue;
                lg::PoltSrc src = lg::polt_src(valid(ow), pawn, ob && valid(ob->pc));
                if (src != lg::PoltSrc::mirror || !start_src(*ob, c, now))
                {
                    g.nHeldSkip++;
                    plog(lg::fmt_line("NOLA pobj: object held by a mutant is not sent (%s), owner class %s", src == lg::PoltSrc::noowner ? "the component has no owner actor" : src == lg::PoltSrc::pawn ? "the owner is a pawn or a corpse"
                                                                                                             : src == lg::PoltSrc::nomesh ? "the owner has no static mesh component" : "the mesh component has no location",
                                      cls.c_str()));
                    continue;
                }
                g.nHeld++;
            }
            g.possSeen.swap(live);
        }

        void track(double now)
        {
            for (auto& o : g.src)
            {
                if (o.endAt >= 0) continue;
                Obj* ob = obj_of(o.a);
                if (!read(o, now))
                {
                    o.s.st = 'x';
                    o.s.full = true;
                    o.endAt = now;
                    plog(lg::fmt_line("NOLA pobj: my object seq=%d left the world at %.0f,%.0f,%.0f after %.1f s", o.s.seq, o.s.x, o.s.y, o.s.z, now - o.t0));
                    continue;
                }
                if (ob && lg::fell(o.s.z, ob->anchor.z, fall_cm()))
                {
                    Vec3 bad{o.s.x, o.s.y, o.s.z};
                    rest_at(o.pc, ob->anchor.x, ob->anchor.y, ob->anchor.z, ob->rp, ob->ry, ob->rr);
                    Call(o.pc, L"SetSimulatePhysics").b(L"bSimulate", false).run();
                    ob->pinned = true;
                    o.s.st = 'r';
                    o.s.full = true;
                    o.s.x = ob->anchor.x, o.s.y = ob->anchor.y, o.s.z = ob->anchor.z;
                    o.s.rp = ob->rp, o.s.ry = ob->ry, o.s.rr = ob->rr;
                    o.s.vx = o.s.vy = o.s.vz = o.s.ax = o.s.ay = o.s.az = 0;
                    o.endAt = now;
                    ob->ver += 1;
                    ob->own = x0::my_pid();
                    rec_put(*ob);
                    o.s.ver = ob->ver, o.s.own = ob->own;
                    g.nFall++;
                    plog(lg::fmt_line("NOLA pobj: my object seq=%d class %s fell through the world to %.0f,%.0f,%.0f (%.0f cm under its rest place, limit thrfall=%.0f, no ground here): fall not sent, put back at its rest place %.0f,%.0f,%.0f and held there (version %d)",
                                      o.s.seq, ob->cls.c_str(), bad.x, bad.y, bad.z, ob->anchor.z - bad.z, fall_cm(), ob->anchor.x, ob->anchor.y, ob->anchor.z, ob->ver));
                    continue;
                }
                bool held = valid(o.c);
                if (!held && o.freeAt < 0) o.freeAt = now;
                o.s.st = held ? 'f' : 'l';
                if (!lg::move_done(true, held, now - o.still.at, held ? 0.0 : now - o.freeAt, 1.0, x0::fd("thrlife", 8))) continue;
                o.s.st = 'r';
                o.s.vx = o.s.vy = o.s.vz = o.s.ax = o.s.ay = o.s.az = 0;
                o.endAt = now;
                if (ob)
                {
                    Vec3 at{o.s.x, o.s.y, o.s.z};
                    ob->bounces = lg::bounced(ob->startSince, x0::fd("thrkeep", 6), dist2(at, ob->remotePos), near()) ? ob->bounces + 1 : 0;
                    ob->anchor = at;
                    ob->rp = o.s.rp, ob->ry = o.s.ry, ob->rr = o.s.rr;
                    ob->ver += 1;
                    ob->own = x0::my_pid();
                    rec_put(*ob);
                    o.s.ver = ob->ver, o.s.own = ob->own;
                }
                plog(lg::fmt_line("NOLA pobj: my object seq=%d rests at %.0f,%.0f,%.0f rot=%.1f,%.1f,%.1f after %.1f s (version %d)", o.s.seq, o.s.x, o.s.y, o.s.z, o.s.rp, o.s.ry, o.s.rr, now - o.t0, o.s.ver));
            }
            std::vector<Src> keep;
            for (auto& o : g.src)
                if (o.endAt < 0 || ((o.sentEnd < 0 || now - o.sentEnd < 2.5) && now - o.endAt < x0::fd("thrlife", 8))) keep.push_back(o);
            g.src.swap(keep);
        }

        void tick_tx()
        {
            double now = x0::now();
            Ref p = local_pawn();
            uint64_t k = valid(p) ? rkey(p) : 0;
            if (k && g.pawnKey && k != g.pawnKey) wipe("the local player changed (world load)");
            if (k) g.pawnKey = k;
            if (!on())
            {
                if (!g.objs.empty() || !g.src.empty() || !g.drv.empty() || !g.bodies.empty()) wipe("thrphys is off");
                return;
            }
            if (!k) return;
            auto t0 = std::chrono::steady_clock::now();
            try
            {
                track(now);
                scan_objs(now);
                scan_held(now);
            }
            catch (const std::exception& ex) { err("scan", ex.what()); }
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            g.scans++;
            g.scanMs += ms;
            if (ms > g.scanMax) g.scanMax = ms;
        }

        std::string out_po(int view)
        {
            if (!on() || view < 0 || view >= x0::kMaxClients) return "";
            double now = x0::now();
            struct It
            {
                std::string str;
                Src* src = nullptr;
            };
            std::vector<It> its;
            std::vector<lg::TxIn> in;
            for (auto& o : g.src)
            {
                if (o.skipView == view) continue;
                bool ended = o.endAt >= 0;
                It i;
                i.str = lg::live_str(o.s, ended || now - o.t0 < 2.5);
                i.src = &o;
                in.push_back(lg::TxIn{ended, ended ? o.endAt : o.t0, i.str.size()});
                its.push_back(i);
            }
            if (x0::is_host())
                for (auto& [w, m] : g.drv)
                {
                    if (w == view) continue;
                    for (auto& [sq, d] : m)
                    {
                        if (!d.rseq) continue;
                        bool ended = d.endAt >= 0;
                        lg::Smp s = d.last;
                        s.seq = d.rseq;
                        It i;
                        i.str = lg::live_str(s, ended || now - d.t0 < 2.5);
                        in.push_back(lg::TxIn{ended, ended ? d.endAt : d.t0, i.str.size()});
                        its.push_back(i);
                        g.nRelay++;
                    }
                }
            std::string gossip;
            int n = (int)g.tab.size();
            for (int step = 0; step < n; ++step)
            {
                int i = (g.gos[view] + step) % n;
                const lg::Rec& r = g.tab[(size_t)i];
                if (r.dead || r.ver < 1) continue;
                gossip = lg::rec_str(r);
                g.gos[view] = (i + 1) % n;
                g.nGossip++;
                break;
            }
            std::string out;
            for (int i : lg::tx_pick(in, lg::kBudget - (gossip.empty() ? 0 : gossip.size() + 1)))
            {
                It& t = its[(size_t)i];
                if (t.src && t.src->endAt >= 0 && t.src->sentEnd < 0) t.src->sentEnd = now;
                out += (out.empty() ? "" : ";") + t.str;
            }
            if (!gossip.empty()) out += (out.empty() ? "" : ";") + gossip;
            return out;
        }

        struct Hit
        {
            int code = lg::kNone;
            Obj* ob = nullptr;
        };
        Hit find_twin(const Vec3& h, const Vec3& p, const std::string& mesh, const std::string& cls, double now)
        {
            std::set<uint64_t> u = driven();
            std::vector<lg::Cand> c;
            std::vector<Obj*> refs;
            double n2 = near() * near();
            for (auto& [key, ob] : g.objs)
            {
                if (!valid(ob.a) || !valid(ob.pc)) continue;
                lg::Cand k{dist2(ob.anchor, p), dist2(ob.home, h), dist2(ob.anchor, h), ob.mesh == mesh, u.count(key) > 0};
                if (k.dAnchorP > n2 && k.dHomeH > n2 && k.dAnchorH > n2) continue;
                c.push_back(k);
                refs.push_back(&ob);
            }
            Hit out;
            out.code = lg::twin_pick(c, near());
            if (out.code >= 0) out.ob = refs[(size_t)out.code];
            if (out.code != lg::kNone || cls.empty()) return out;
            for (auto& r : x0::all_of(wide(cls).c_str(), 0))
            {
                if (Obj* o = obj_of(r); o && valid(o->pc)) continue;
                Vec3 q;
                if (!loc(r, q) || (dist2(q, p) > n2 && dist2(q, h) > n2)) continue;
                Obj* ob = known(r, std::set<int>{}, now);
                if (!valid(ob->pc) || ob->mesh != mesh) continue;
                out.code = 0;
                out.ob = ob;
                return out;
            }
            return out;
        }

        Drv make_body(const lg::Smp& e)
        {
            Drv d;
            Vec3 pp;
            double r = x0::fd("dobjr", 2500);
            if (!loc(local_pawn(), pp) || dist2(pp, Vec3{e.x, e.y, e.z}) > r * r)
            {
                g.nFar++;
                return d;
            }
            Ref mesh = asset(e.mesh);
            uint64_t p = valid(mesh) ? s2x_spawn_actor(L"/Script/Engine.StaticMeshActor", e.x, e.y, e.z, e.rp, e.ry, e.rr) : 0;
            Ref a = p ? Ref::addr(p) : Ref{};
            Ref c = pref(a, "StaticMeshComponent");
            if (!valid(c))
            {
                kill(a);
                g.nFail++;
                return d;
            }
            Call(c, L"SetMobility").i(L"NewMobility", 2).run();
            Call(c, L"SetStaticMesh").o(L"NewMesh", mesh).run();
            Call(c, L"SetCollisionEnabled").i(L"NewType", 3).run();
            Call(c, L"SetSimulatePhysics").b(L"bSimulate", true).run();
            d.a = a;
            d.pc = c;
            d.spawned = true;
            return d;
        }

        // Bodies made for partner objects that do not exist here stay at their rest place (live 2026-11-14 creep: one
        // body per record was made and killed). The object's next record uses the body again; it goes when the
        // partner sends the object as gone, this player is more than dobjr away, it falls thrfall, or on a world load.
        int body_find(const std::string& mesh, const Vec3& p, const Vec3& x)
        {
            std::vector<lg::BodyC> c;
            for (auto& b : g.bodies)
            {
                Vec3 q = b.at;
                cloc(b.pc, q);
                c.push_back(lg::BodyC{dist2(q, p), dist2(q, x), valid(b.a) && b.mesh == mesh});
            }
            return lg::body_pick(c, near());
        }
        void park(Drv& d, const lg::Smp& e)
        {
            if (g.bodies.size() >= (size_t)lg::kBodyCap)
            {
                kill(g.bodies.front().a);
                g.bodies.erase(g.bodies.begin());
            }
            Call(d.pc, L"SetSimulatePhysics").b(L"bSimulate", false).run();
            g.bodies.push_back(Body{d.a, d.pc, e.mesh, Vec3{e.x, e.y, e.z}});
            d.a.reset();
            d.pc.reset();
        }
        void bodies_tick(double now)
        {
            if (g.bodies.empty() || now - g.bodyAt < 1) return;
            g.bodyAt = now;
            Vec3 pp;
            bool hasP = loc(local_pawn(), pp);
            double r = x0::fd("dobjr", 2500);
            for (auto it = g.bodies.begin(); it != g.bodies.end();)
            {
                Vec3 q;
                bool ok = cloc(it->pc, q);
                if (ok && !(hasP && dist2(pp, q) > r * r) && !lg::fell(q.z, it->at.z, fall_cm()))
                {
                    ++it;
                    continue;
                }
                kill(it->a);
                it = g.bodies.erase(it);
            }
        }
        void body_gone(const lg::Smp& e)
        {
            int i = body_find(e.mesh, Vec3{e.px, e.py, e.pz}, Vec3{e.x, e.y, e.z});
            if (i < 0) return;
            kill(g.bodies[(size_t)i].a);
            g.bodies.erase(g.bodies.begin() + i);
            g.nBodyGone++;
            plog(lg::fmt_line("NOLA pobj: partner object seq=%d class %s is gone from its rest place %.0f,%.0f,%.0f on the partner: the body made for it here is removed", e.seq, e.cls.c_str(), e.x, e.y, e.z));
        }

        lg::Arb arbitrate(Obj* ob, bool host)
        {
            if (!ob) return lg::Arb::drive;
            for (size_t i = 0; i < g.src.size(); ++i)
            {
                if (g.src[i].endAt >= 0 || !g.src[i].a.same(ob->a)) continue;
                lg::Arb ab = lg::arb(host, true);
                if (ab == lg::Arb::yield)
                {
                    g.src.erase(g.src.begin() + (std::ptrdiff_t)i);
                    g.nYield++;
                }
                else
                    g.nIgn++;
                return ab;
            }
            return lg::Arb::drive;
        }

        void rest1(const lg::Smp& e, bool host, double now)
        {
            if (lg::smp_fell(e, fall_cm()))
            {
                Drv tmp;
                fell_rx(tmp, e);
                return;
            }
            Hit t = find_twin(Vec3{e.hx, e.hy, e.hz}, Vec3{e.px, e.py, e.pz}, e.mesh, e.cls, now);
            if (!t.ob || arbitrate(t.ob, host) == lg::Arb::ignore) return;
            rest_at(t.ob->pc, e.x, e.y, e.z, e.rp, e.ry, e.rr);
            partner_rest(*t.ob, t.ob->pc, e.x, e.y, e.z, e.rp, e.ry, e.rr, std::max(e.ver, t.ob->ver + 1), e.own, now);
            g.nRest1++;
            plog(lg::fmt_line("NOLA pobj: partner object seq=%d class %s seen only at rest: this game's own object put at %.0f,%.0f,%.0f (version %d by player %d)", e.seq, e.cls.c_str(), e.x, e.y, e.z, e.ver, e.own));
        }

        void apply_rec(const lg::Rec& r, bool host, double now)
        {
            if (lg::fell(r.z, r.hz, fall_cm()))
            {
                g.nFallRx++;
                return;
            }
            Hit t = find_twin(rhome(r), rpos(r), r.mesh, r.cls, now);
            if (t.code == lg::kBusy) return;
            if (t.ob)
            {
                Obj& ob = *t.ob;
                if (src_of(ob.a) || !lg::newer(r.ver, r.own, ob.ver, ob.own)) return;
                if (lg::fell(r.z, ob.anchor.z, fall_cm()))
                {
                    g.nFallRx++;
                    return;
                }
                Vec3 q;
                bool moved = cloc(ob.pc, q) && lg::left_rest(dist2(q, rpos(r)));
                if (moved) rest_at(ob.pc, r.x, r.y, r.z, r.rp, r.ry, r.rr);
                ob.home = rhome(r);
                partner_rest(ob, ob.pc, r.x, r.y, r.z, r.rp, r.ry, r.rr, r.ver, r.own, now);
                g.nRec++;
                if (moved)
                    plog(lg::fmt_line("NOLA pobj: catch-up: object class %s was at %.0f,%.0f,%.0f, put at its known rest place %.0f,%.0f,%.0f (version %d by player %d)", ob.cls.c_str(), q.x, q.y, q.z, r.x, r.y, r.z, r.ver, r.own));
                return;
            }
            (void)host;
            double n2 = near() * near();
            for (auto& x : g.tab)
            {
                if (x.dead || x.mesh != r.mesh || dist2(rhome(x), rhome(r)) > n2) continue;
                if (lg::newer(r.ver, r.own, x.ver, x.own)) x = r;
                return;
            }
            g.tab.push_back(r);
            g.nRecKept++;
        }

        void rx_ends(lg::RxV& V, std::map<int, Drv>& drv, const lg::RxOut& o, double now);

        void rx_view(int view, double now)
        {
            bool host = x0::is_host();
            std::string part;
            if (!x0::rpart("PO", part, view)) part.clear();
            lg::Parsed P = lg::rx_keep(host, false, on()) ? lg::parse(part) : lg::Parsed{};
            auto& V = g.rx[view];
            auto& drv = g.drv[view];
            lg::RxOut o = lg::rx_step(V, P.live, now, x0::fd("thrkeep", 6), x0::fd("threset", 3));
            for (const lg::Smp& e : o.rest1) rest1(e, host, now);
            for (const lg::Smp& e : o.gone1)
            {
                body_gone(e);
                if (host) queue_gone(e, Ref{}, view, now);
            }
            rx_ends(V, drv, o, now);
            for (int s : o.start)
            {
                const lg::Smp e = V.cm[s].s;
                Hit t = find_twin(Vec3{e.hx, e.hy, e.hz}, Vec3{e.px, e.py, e.pz}, e.mesh, e.cls, now);
                bool fallen = lg::smp_fell(e, fall_cm());
                lg::Arb ab = t.code == lg::kBusy || fallen ? lg::Arb::ignore : arbitrate(t.ob, host);
                Drv d;
                bool reused = false;
                if (ab != lg::Arb::ignore)
                {
                    int bi = t.ob ? -1 : body_find(e.mesh, Vec3{e.px, e.py, e.pz}, Vec3{e.x, e.y, e.z});
                    if (t.ob)
                    {
                        d.a = t.ob->a;
                        d.pc = t.ob->pc;
                    }
                    else if (bi >= 0)
                    {
                        d.a = g.bodies[(size_t)bi].a;
                        d.pc = g.bodies[(size_t)bi].pc;
                        d.spawned = reused = true;
                        g.bodies.erase(g.bodies.begin() + bi);
                    }
                    else
                        d = make_body(e);
                    take(d);
                }
                if (t.code == lg::kBusy) g.nBusy++;
                if (d.ok) (reused ? g.nReuse : d.spawned ? g.nBody : g.nTwin)++;
                // also when the object is not here (the host is far away): the other clients still need the movement
                if (host && t.code != lg::kBusy && ab != lg::Arb::ignore)
                {
                    g.seq = g.seq % 9999 + 1;
                    d.rseq = g.seq;
                }
                d.t0 = now;
                drive(d, e);
                plog(lg::fmt_line("NOLA pobj: partner object seq=%d class %s at %.0f,%.0f,%.0f rest place %.0f,%.0f,%.0f: %s (objects known here=%d, physics was %s, gravity was %s) mesh=%s", e.seq, e.cls.c_str(), e.x, e.y, e.z, e.px,
                                  e.py, e.pz,
                                  fallen                  ? "it fell through the partner's world, not applied here"
                                  : t.code == lg::kBusy   ? "another player already moves this object, this movement is not taken"
                                  : ab == lg::Arb::ignore ? "this host moves the same object itself, the client's movement is not taken"
                                  : !d.ok                 ? "no such object here and no body made (too far from this player, or the mesh is missing)"
                                  : reused                ? "no such object here, the body made for its last move is used again"
                                  : d.spawned             ? "no such object here, a physics body was made"
                                  : ab == lg::Arb::yield  ? "this game's own object is driven, its own movement of it stops (the host decides)"
                                                          : "this game's own object is driven",
                                  (int)g.objs.size(), d.wasSim ? "on" : "off", d.wasGrav ? "on" : "off", e.mesh.c_str()));
                drv[s] = d;
            }
            for (int s : o.upd)
            {
                auto it = drv.find(s);
                if (it != drv.end()) drive(it->second, V.cm[s].s);
            }
            for (int s : o.drop)
            {
                auto it = drv.find(s);
                if (it == drv.end()) continue;
                drop(it->second);
                drv.erase(it);
            }
            for (const lg::Rec& r : P.recs) apply_rec(r, host, now);
        }

        // the rest place of an object this host does not have loaded, for the clients that were not near either
        void rec_far(const lg::Smp& e)
        {
            Vec3 h{e.hx, e.hy, e.hz};
            lg::Rec* r = nullptr;
            for (auto& x : g.tab)
                if (x.mesh == e.mesh && x.cls == e.cls && dist2(rhome(x), h) < near() * near()) r = &x;
            if (!r)
            {
                g.tab.push_back(lg::Rec{});
                r = &g.tab.back();
            }
            if (!lg::newer(e.ver, e.own, r->ver, r->own)) return;
            r->hx = e.hx, r->hy = e.hy, r->hz = e.hz;
            r->x = e.x, r->y = e.y, r->z = e.z;
            r->rp = e.rp, r->ry = e.ry, r->rr = e.rr;
            r->ver = e.ver, r->own = e.own, r->mesh = e.mesh, r->cls = e.cls, r->dead = false;
        }

        void rx_ends(lg::RxV& V, std::map<int, Drv>& drv, const lg::RxOut& o, double now)
        {
            for (int s : o.rest)
            {
                auto it = drv.find(s);
                if (it == drv.end()) continue;
                Drv& d = it->second;
                const lg::Smp e = V.cm[s].s;
                d.last = e;
                if (lg::smp_fell(e, fall_cm())) d.last.x = e.px, d.last.y = e.py, d.last.z = e.pz;
                d.endAt = now;
                if (!d.ok)
                {
                    if (d.rseq && !lg::smp_fell(e, fall_cm())) rec_far(e);
                    continue;
                }
                release(d);
                if (lg::smp_fell(e, fall_cm()))
                {
                    fell_rx(d, e);
                    d.rested = true;
                    Obj* ob = d.spawned ? nullptr : obj_of(d.a);
                    if (ob) rest_at(d.pc, ob->anchor.x, ob->anchor.y, ob->anchor.z, ob->rp, ob->ry, ob->rr);
                    if (d.spawned) kill(d.a);
                    continue;
                }
                rest_at(d.pc, e.x, e.y, e.z, e.rp, e.ry, e.rr);
                d.rested = true;
                if (d.spawned) park(d, e);
                if (!d.spawned)
                    if (Obj* ob = obj_of(d.a)) partner_rest(*ob, d.pc, e.x, e.y, e.z, e.rp, e.ry, e.rr, std::max(e.ver, ob->ver + 1), e.own, now);
                plog(lg::fmt_line("NOLA pobj: partner object seq=%d rests at %.0f,%.0f,%.0f rot=%.1f,%.1f,%.1f (version %d by player %d)", s, e.x, e.y, e.z, e.rp, e.ry, e.rr, e.ver, e.own));
            }
            for (int s : o.gone)
            {
                auto it = drv.find(s);
                if (it == drv.end()) continue;
                Drv& d = it->second;
                d.last = V.cm[s].s;
                d.endAt = now;
                release(d);
                d.rested = true;
                if (d.spawned) kill(d.a);
                plog(lg::fmt_line("NOLA pobj: partner object seq=%d left the partner's world: let go here", s));
            }
        }

        void tick_rx()
        {
            if (!on() && g.drv.empty() && g.rx.empty()) return;
            double now = x0::now();
            int nv = x0::is_host() ? std::min(x0::views(), (int)x0::kMaxClients) : 1;
            for (int v = 0; v < nv; ++v)
            {
                try { rx_view(v, now); }
                catch (const std::exception& ex) { err("rx", ex.what()); }
            }
            try { bodies_tick(now); }
            catch (const std::exception& ex) { err("bodies", ex.what()); }
            if (now - g.logAt < 10) return;
            if (g.nReuse + g.nBodyGone + g.nGoneTx + g.nSrc +g.nHeld + g.nHeldSkip + g.nLocalHeld + g.nTwin + g.nBody + g.nFail + g.nFar + g.nBusy + g.nIgn + g.nYield + g.nRest1 + g.nRec + g.nLoad + g.nHold + g.nFall + g.nFallRx + g.nLate + g.nHid + g.nRt + g.err > 0)
            {
                int moved = 0;
                for (auto& r : g.tab)
                    if (!r.dead && r.ver > 0) moved++;
                x0::log(lg::fmt_line("NOLA pobj 10 s: thrphys=%d thrpolt=%d objects known=%d moved places kept=%d scan n=%d avg=%.2f ms max=%.2f ms | mine: moved=%d held_by_mutant=%d held_not_sent=%d client_local_held=%d mesh_found_late=%d | "
                                     "partner's: own_object_driven=%d body_made=%d failed=%d too_far=%d busy=%d host_kept_own=%d yielded=%d rest_only=%d catch_up=%d kept_for_later=%d put_on_load=%d held_at_host_place=%d relayed=%d "
                                     "gossip=%d fell_put_back=%d fall_not_applied=%d gone_sent=%d body_reused=%d body_gone=%d bodies_kept=%d errors=%d hidden_not_sent=%d dropped_items_left_to_idrop=%d",
                                     (int)x0::fi("thrphys", 1), (int)x0::fi("thrpolt", 1), (int)g.objs.size(), moved, g.scans, g.scans ? g.scanMs / g.scans : 0.0, g.scanMax, g.nSrc, g.nHeld, g.nHeldSkip, g.nLocalHeld, g.nLate, g.nTwin, g.nBody,
                                     g.nFail, g.nFar, g.nBusy, g.nIgn, g.nYield, g.nRest1, g.nRec, g.nRecKept, g.nLoad, g.nHold, g.nRelay, g.nGossip, g.nFall, g.nFallRx, g.nGoneTx, g.nReuse, g.nBodyGone, (int)g.bodies.size(), g.err, g.nHid, g.nRt));
            }
            g.nReuse = g.nBodyGone = g.nGoneTx = 0;
            g.nSrc =g.nHeld = g.nHeldSkip = g.nLocalHeld = g.nTwin = g.nBody = g.nFail = g.nFar = g.nBusy = g.nIgn = g.nYield = g.nRest1 = g.nRec = g.nRecKept = g.nLoad = g.nHold = g.nRelay = g.nGossip = g.nFall = g.nFallRx = g.nLate = g.nHid = g.nRt = 0;
            g.scans = g.logN = g.err = 0;
            g.scanMs = g.scanMax = 0;
            g.logAt = now;
        }
    }
}

namespace
{
    void pobj_init()
    {
        constexpr x0::Mod M = x0::Mod::world;
        x0::own_tag_view(M, "PO", [](int v) { return s2m_pobj::out_po(v); });
        x0::every(M, "pobjTx", x0::Rate::t100, [] { s2m_pobj::tick_tx(); });
        x0::every(M, "pobjRx", x0::Rate::frame, [] { s2m_pobj::tick_rx(); });
    }
    ::x0::ModReg g_pobj_reg(::x0::Mod::world, "pobj", &pobj_init);
}
