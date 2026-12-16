#include "s2x.h"
#include "s2m_travel.h"
#include "s2m_damage.h"
#include "s2m_lock.h"
#include "s2m_dlgview.h"
#include "s2m_bodies.h"
#include "s2m_items.h"
#include "s2m_bubble2_logic.h"
#include "s2m_cgcmc_logic.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

extern "C" {
unsigned long long s2m_travel_spawn_source(double x, double y, double z);
bool s2m_damage_life_frozen();
bool s2m_session_em_god();
unsigned long long s2m_travel_false_spawn(double, double, double) { return 0; }
bool s2m_travel_false_bool() { return false; }

// remote players in the session now (host: joiners up; joiner: host + other joiners seen through the relay)
static int b2_remotes_up()
{
    int n = 0;
    x0::each_view([&](int, const x0::Snap&, const x0::Peer& p) { if (p.state != x0::Peer::none && !p.left) ++n; });
    return n;
}
}
#pragma comment(linker, "/alternatename:s2m_travel_spawn_source=s2m_travel_false_spawn")
#pragma comment(linker, "/alternatename:s2m_damage_life_frozen=s2m_travel_false_bool")

namespace
{
using x0::Ref;

class XEnv : public s2t::Env
{
  public:
    bool isHost() override { return x0::is_host(); }
    double now() override { return x0::now(); }
    long long unixTime() override { return x0::wall_ms() / 1000; }
    void log(const std::string& line) override { x0::log(line); }
    bool flag(const char* name, double& out) override
    {
        x0::Val v = x0::flag(name);
        if (v.k == x0::Val::nil || v.k == x0::Val::s) return false;
        out = v.num();
        return true;
    }
    bool peerUp() override { return x0::peer().state == x0::Peer::up; }
    bool x1part(const char* tag, std::string& out) override { return x0::rpart(tag, out); }
    int views() override { return x0::views(); }
    int remotesUp() override { return b2_remotes_up(); }
    bool hub() override { return x0::hub(); }
    bool x1partV(int v, const char* tag, std::string& out) override { return x0::rpart(tag, out, v); }
    bool remoteInV(int v, const char* what, s2t::Remote& out) override
    {
        if (v == 0) return remoteIn(what, out);
        const x0::Snap& s = x0::remote(v);
        if (!s.ok || !s.has_pos) return false;
        if (x0::fi("kzsafe", 0) == 1 && !x0::in_world(s.x, s.y, s.z)) return false;
        fill(s, out);
        return true;
    }
    int viewPid(int v) override { return x0::view_pid(v); }
    int myPid() override { return x0::my_pid(); }

    bool remoteIn(const char* what, s2t::Remote& out) override
    {
        const x0::Snap& s = x0::remote();
        if (!s.ok || !s.has_pos) return false;
        bool safe = x0::fi("kzsafe", 0) == 1;
        if (!safe || x0::in_world(s.x, s.y, s.z)) {
            if (kzOut_) {
                kzOut_ = false;
                x0::logf("NOLA kzsafe: remoto de volta ao mundo (z=%.0f) depois de %d recusas", s.z, kzN_);
                kzN_ = 0;
            }
            fill(s, out);
            return true;
        }
        ++kzN_;
        if (!kzOut_) {
            kzOut_ = true;
            x0::logf("NOLA kzsafe: remoto FORA DO MUNDO (%.0f,%.0f,%.0f; killz=%s) -> nada nosso vai para la (%s); boneco/alvo parados e escondidos",
                     s.x, s.y, s.z, x0::fs("killz", "nil").c_str(), what);
        }
        return false;
    }
    bool inWorld(double x, double y, double z) override { return x0::in_world(x, y, z); }

    Ref pawn() { return x0::first_of(L"BP_Stalker2Character_C"); }
    Ref pcRef()
    {
        Ref pc = x0::first_of(L"PC");
        return pc ? pc : x0::first_of(L"PlayerController");
    }
    Ref moveComp()
    {
        Ref p = pawn(), cm;
        if (!p || !x0::prop<Ref>(p, "CharacterMovement", cm)) return {};
        return cm;
    }

    bool pawnValid() override { return pawn().valid(); }
    bool pawnPos(s2t::Vec3& o) override
    {
        Ref p = pawn();
        x0::Vec3 v;
        if (!p || !x0::call_v(p, L"K2_GetActorLocation", v)) return false;
        o = {v.x, v.y, v.z};
        return true;
    }
    bool pawnYaw(double& o) override
    {
        Ref p = pawn();
        if (!p) return false;
        x0::Call c(p, L"K2_GetActorRotation");
        x0::Rot r;
        if (!c.run() || !c.rr(r)) return false;
        o = r.yaw;
        return true;
    }
    std::uint64_t pawnAddr() override { return pawn().address(); }
    bool pawnSetLocation(double x, double y, double z) override
    {
        Ref p = pawn();
        if (!p) return false;
        x0::Call c(p, L"K2_SetActorLocation");
        c.v(L"NewLocation", {x, y, z}).b(L"bSweep", false).b(L"bTeleport", true);
        return c.run();
    }
    bool pawnTeleportTo(double x, double y, double z, double yaw) override
    {
        Ref p = pawn();
        if (!p) return false;
        x0::Call c(p, L"K2_TeleportTo");
        c.v(L"DestLocation", {x, y, z}).r(L"DestRotation", {0, yaw, 0});
        return c.run() && c.rb();
    }
    bool setMovementMode(int mode) override
    {
        Ref cm = moveComp();
        if (!cm) return false;
        x0::Call c(cm, L"SetMovementMode");
        c.i(L"NewMovementMode", mode).i(L"NewCustomMode", 0);
        return c.run();
    }
    int movementMode() override
    {
        Ref cm = moveComp();
        uint8_t m = 0;
        if (!cm || !x0::prop<uint8_t>(cm, "MovementMode", m)) return -1;
        return m;
    }
    bool disableMovement() override
    {
        Ref cm = moveComp();
        return cm && x0::call0(cm, L"DisableMovement");
    }
    bool stopMovement() override
    {
        Ref cm = moveComp();
        return cm && x0::call0(cm, L"StopMovementImmediately");
    }
    bool isFalling(bool& o) override
    {
        Ref cm = moveComp();
        if (!cm) return false;
        x0::Call c(cm, L"IsFalling");
        if (!c.run()) return false;
        o = c.rb();
        return true;
    }
    bool getHP(double& o) override
    {
        Ref p = pawn();
        if (!p) return false;
        x0::Call c(p, L"GetHP");
        if (!c.run()) return false;
        o = c.rf();
        return true;
    }
    bool forceSetHP(double hp) override
    {
        Ref p = pawn();
        if (!p) return false;
        x0::Call c(p, L"ForceSetHP");
        c.i(L"HP", (int64_t)hp);
        return c.run();
    }
    bool getBleeding(double& o) override
    {
        Ref p = pawn();
        if (!p) return false;
        x0::Call c(p, L"GetBleeding");
        if (!c.run()) return false;
        o = c.rf();
        return true;
    }
    bool forceSetBleeding(double v) override
    {
        Ref p = pawn();
        if (!p) return false;
        x0::Call c(p, L"ForceSetBleeding");
        c.f(L"Bleeding", (float)v);
        return c.run();
    }
    bool enableInput() override { return input(L"EnableInput"); }
    bool disableInput() override { return input(L"DisableInput"); }
    bool input(const wchar_t* fn)
    {
        Ref p = pawn(), pc = x0::first_of(L"PlayerController");
        if (!p || !pc) return false;
        x0::Call c(p, fn);
        c.o(L"PlayerController", pc);
        return c.run();
    }
    std::string unkillableOn() override
    {
        Ref p = pawn();
        Ref med = x0::find_path(L"/Script/Stalker2.Default__CppMediator");
        Ref mgr = x0::first_of(L"CustomConsoleManagerBuild");
        if (!p || !med || !mgr) return {};
        x0::Call g(med, L"GetGUID");
        g.o(L"Actor", p);
        if (!g.run()) return {};
        int64_t uid = g.ri();
        x0::Call c(mgr, L"XSetEntityUnkillableByUID");
        c.i(L"EntityUID", uid).b(L"bGodModeState", true);
        return c.run() ? std::to_string(uid) : std::string();
    }
    bool unkillableOff(const std::string& uid) override
    {
        Ref mgr = x0::first_of(L"CustomConsoleManagerBuild");
        if (!mgr || uid.empty()) return false;
        x0::Call c(mgr, L"XSetEntityUnkillableByUID");
        c.i(L"EntityUID", atoll(uid.c_str())).b(L"bGodModeState", false);
        return c.run();
    }

    bool pcCinematicLocked() override
    {
        Ref pc = pcRef();
        bool cin = false;
        return pc && x0::prop(pc, "bInCinematicSequence", cin) && cin && x0::call_b(pc, L"IsMoveInputIgnored", false);
    }
    bool pawnSleeping() override
    {
        Ref p = pawn();
        return p && x0::call_b(p, L"IsSleeping", false);
    }
    void dialogRescan() override
    {
        dlg_ = s2m_lock::dialog_on_screen();
    }
    bool dialogValid() override { return dlg_.valid(); }
    bool dialogVisible() override { return dlg_ && s2m_dlgview::shown(x0::call_b(dlg_, L"IsInViewport", false), x0::call_b(dlg_, L"IsVisible", false)); }

    s2t::TraceHit trace(double ax, double ay, double az, double bx, double by, double bz) override
    {
        s2t::TraceHit r;
        Ref ksl = x0::find_path(L"/Script/Engine.Default__KismetSystemLibrary");
        Ref p = pawn();
        Ref w = x0::world();
        if (!ksl || !w) return r;
        std::vector<void*> skip;
        if (p) skip.push_back(p.get());
        std::vector<Ref> bs;
        m01::bodies(bs);
        for (const Ref& b : bs)
            if (b) skip.push_back(b.get());
        struct Arr
        {
            void* d;
            int32_t n, m;
        } ign{skip.empty() ? nullptr : skip.data(), static_cast<int32_t>(skip.size()), static_cast<int32_t>(skip.size())};
        x0::Call c(ksl, L"LineTraceSingle");
        c.o(L"WorldContextObject", w)
            .v(L"Start", {ax, ay, az})
            .v(L"End", {bx, by, bz})
            .i(L"TraceChannel", 0)
            .b(L"bTraceComplex", false)
            .raw(L"ActorsToIgnore", &ign, static_cast<int>(sizeof ign))
            .i(L"DrawDebugType", 0)
            .b(L"bIgnoreSelf", true)
            .f(L"DrawTime", 0.0f);
        if (!c.run()) return r;
        r.ok = true;
        r.hit = c.rb();
        x0::Vec3 ip;
        if (r.hit && c.rv(ip, L"OutHit.ImpactPoint")) {
            r.hasZ = true;
            r.z = ip.z;
        }
        return r;
    }
    s2t::ActorRef spawnStreamingSource(double x, double y, double z) override { return s2m_travel_spawn_source(x, y, z); }
    int streamReady(double x, double y, double z, double radius) override
    {
        Ref w = x0::world();
        Ref sbl = x0::find_path(L"/Script/Engine.Default__SubsystemBlueprintLibrary");
        Ref wpc = x0::find_path(L"/Script/Engine.WorldPartitionSubsystem");
        Ref qs = x0::find_path(L"/Script/Engine.WorldPartitionStreamingQuerySource");
        if (!w || !sbl || !wpc || !qs) return -1;
        int qsz = x0::struct_size(qs);
        if (qsz < 0x38 || qsz > 0x400) return -1;
        x0::Call g(sbl, L"GetWorldSubsystem");
        g.o(L"ContextObject", w).o(L"Class", wpc);
        if (!g.run()) return -1;
        Ref sub = g.ro();
        if (!sub) return -1;
        std::vector<uint8_t> q(static_cast<size_t>(qsz), uint8_t{0});
        const double loc[3] = {x, y, z};
        const float rad = static_cast<float>(radius);
        std::memcpy(q.data(), loc, sizeof loc);
        std::memcpy(q.data() + 0x18, &rad, sizeof rad);
        q[0x31] = 1;
        struct Arr
        {
            void* d;
            int32_t n, m;
        } a{q.data(), 1, 1};
        x0::Call c(sub, L"IsStreamingCompleted");
        c.i(L"QueryState", 2).raw(L"QuerySources", &a, static_cast<int>(sizeof a)).b(L"bExactState", false);
        if (!c.run()) return -1;
        return c.rb() ? 1 : 0;
    }
    void destroyActor(s2t::ActorRef ref) override
    {
        Ref a = Ref::addr(ref);
        if (a) x0::call0(a, L"K2_DestroyActor");
    }
    bool legacySafeTeleport(double x, double y, double z) override { return pawnSetLocation(x, y, z); }

    bool lifeDown() override { return s2m::damage::local_downed(); }
    bool lifeDownFrozen() override { return s2m_damage_life_frozen(); }
    bool emGodHeld() override { return x0::fi("godown", 1) == 1 && (s2m_session_em_god() || s2m_damage_god_held()); }
    bool ndDead() override { return false; }
    bool leadLockMine() override { return s2m_lock::lead_mine(); }
    bool containerOpen() override { return s2m_items::lockMine().has_value() || s2m_items::stashOpen(); }
    void dmgProtectUntil(double t) override { s2m::damage::protect_until(t); }

  private:
    static void fill(const x0::Snap& s, s2t::Remote& o)
    {
        o.x = s.x;
        o.y = s.y;
        o.z = s.z;
        o.yaw = s.yaw;
        o.hasYaw = true;
        o.recv = s.recv;
    }
    Ref dlg_;
    bool kzOut_ = false;
    int kzN_ = 0;
};

XEnv g_env;

struct B2Src
{
    int pid = -1;
    Ref actor;
    bool movable = false;
};

struct B2State
{
    std::vector<b2::Src> logic;
    std::vector<B2Src> rt;
    Ref world;
    double logAt = -1e9;
    bool warnedMc = false;
    bool lastOn = true;
    bool warnedSpawn = false;
    long long spawns = 0, moves = 0, respawns = 0, drops = 0;
};

B2State g_b2;

B2Src* b2_rt(int pid)
{
    for (B2Src& r : g_b2.rt)
        if (r.pid == pid) return &r;
    return nullptr;
}

float b2_radius()
{
    float r = 0, k = 0;
    if (cgcmc::online_radius(r, k)) return cgcmc::radius(r, k);
    return cgcmc::radius(0.f, 0.f);
}

bool b2_spawn(B2Src& s, const b2::P& at)
{
    uint64_t a = g_env.spawnStreamingSource(at.x, at.y, at.z + 500);
    if (!a) return false;
    s.actor = Ref::addr(a);
    Ref root = x0::call_o(s.actor, L"K2_GetRootComponent");
    s.movable = root && x0::Call(root, L"SetMobility").i(L"NewMobility", 2).run();
    return s.actor.valid();
}

bool b2_move(B2Src& s, const b2::P& at)
{
    if (!s.movable || !s.actor) return false;
    x0::Call c(s.actor, L"K2_SetActorLocation");
    c.v(L"NewLocation", x0::Vec3{at.x, at.y, at.z + 500}).b(L"bSweep", false).b(L"bTeleport", true);
    return c.run() && c.rb();
}

void b2_forget_all(const char* why, bool destroy)
{
    for (B2Src& r : g_b2.rt)
    {
        if (destroy && r.actor) g_env.destroyActor(r.actor.address());
        x0::log(std::string("NOLA bubble2 (host): fonte de streaming do jogador pid=") + std::to_string(r.pid) + " removida (" + why + ")");
    }
    g_b2.rt.clear();
    g_b2.logic.clear();
}

void b2_tick()
{
    bool flagOn = x0::fi("bubble2", 0) == 1;
    int remotes = b2_remotes_up();
    int maxPl = x0::fi("b2maxpl", 2);
    bool on = b2::active(flagOn, remotes, maxPl);
    if (flagOn && x0::is_host() && on != g_b2.lastOn)
    {
        g_b2.lastOn = on;
        x0::logf(on ? "NOLA bubble2 (host): ligado: %d jogador(es) na sessao (max %d), uma bolha de A-Life por jogador"
                    : "NOLA bubble2 (host): DESLIGADO: %d jogadores na sessao, mais que %d (b2maxpl): uma bolha so, coleira de volta", remotes + 1, maxPl);
    }
    bool host = x0::is_host() && x0::coop();
    Ref w = x0::world();
    if (!w.same(g_b2.world))
    {
        if (!g_b2.rt.empty()) b2_forget_all("mundo trocado: o jogo destruiu as fontes", false);
        g_b2.world = w;
    }
    if (on && host && !g_b2.warnedMc && x0::fi("alifemc", 0) != 1)
    {
        g_b2.warnedMc = true;
        x0::log("NOLA bubble2 (host): AVISO alifemc=0: so o streaming segue cada jogador, o A-Life nao fica online em volta dele");
    }
    if (!w && g_b2.rt.empty()) return;
    double now = x0::now();
    std::vector<b2::PeerIn> peers;
    x0::each_view([&](int view, const x0::Snap& s, const x0::Peer& p) {
        b2::PeerIn in;
        in.pid = p.pid >= 0 ? p.pid : (s.pid >= 0 ? s.pid : x0::view_pid(view));
        in.up = p.state != x0::Peer::none;
        in.left = p.left;
        in.fresh = s.ok && s.has_pos && s.recv >= 0 && now - s.recv <= 5.0;
        in.pos = {s.x, s.y, s.z};
        peers.push_back(in);
    });
    for (b2::Src& l : g_b2.logic)
    {
        B2Src* r = b2_rt(l.pid);
        l.live = r && r->actor.valid();
    }
    double step = 0;
    bool anyFixed = false;
    for (const B2Src& r : g_b2.rt) anyFixed = anyFixed || !r.movable;
    if (anyFixed) step = b2_radius();
    auto acts = b2::plan(on, host && (bool)w, peers, g_b2.logic, step, cgcmc::kMaxCentres);
    std::vector<b2::Act> done;
    for (const b2::Act& a : acts)
    {
        if (a.op == b2::Op::drop)
        {
            B2Src* r = b2_rt(a.pid);
            if (r && r->actor) g_env.destroyActor(r->actor.address());
            for (size_t i = 0; i < g_b2.rt.size(); i++)
                if (g_b2.rt[i].pid == a.pid) { g_b2.rt.erase(g_b2.rt.begin() + (long long)i); break; }
            ++g_b2.drops;
            x0::logf("NOLA bubble2 (host): fonte de streaming do jogador pid=%d removida (%s)", a.pid, a.why.c_str());
            done.push_back(a);
            continue;
        }
        if (a.op == b2::Op::move)
        {
            B2Src* r = b2_rt(a.pid);
            if (!r) continue;
            if (b2_move(*r, a.at)) { ++g_b2.moves; done.push_back(a); continue; }
            B2Src n;
            n.pid = a.pid;
            if (!b2_spawn(n, a.at)) continue;
            if (r->movable) x0::logf("NOLA bubble2 (host): mover a fonte do jogador pid=%d falhou: passo a recria-la a cada raio do A-Life", a.pid);
            n.movable = false;
            if (r->actor) g_env.destroyActor(r->actor.address());
            *r = n;
            ++g_b2.respawns;
            done.push_back(a);
            continue;
        }
        B2Src n;
        n.pid = a.pid;
        if (!b2_spawn(n, a.at))
        {
            if (!g_b2.warnedSpawn) x0::logf("NOLA bubble2 (host): AVISO nao consegui criar a fonte de streaming do jogador pid=%d em %.0f,%.0f,%.0f", a.pid, a.at.x, a.at.y, a.at.z);
            g_b2.warnedSpawn = true;
            continue;
        }
        g_b2.rt.push_back(n);
        ++g_b2.spawns;
        x0::logf("NOLA bubble2 (host): bolha #%d do jogador pid=%d: fonte de streaming em %.0f,%.0f,%.0f (%s)", (int)g_b2.rt.size() + 1, a.pid, a.at.x, a.at.y, a.at.z,
                 n.movable ? "segue o jogador" : "fixa: recriada a cada raio do A-Life");
        done.push_back(a);
    }
    b2::apply(g_b2.logic, done);
    if (g_b2.rt.empty() || now - g_b2.logAt < 10) return;
    g_b2.logAt = now;
    s2t::Vec3 me;
    bool haveMe = g_env.pawnPos(me);
    float rad = b2_radius();
    for (const b2::Src& l : g_b2.logic)
    {
        const B2Src* r = b2_rt(l.pid);
        double dh = haveMe ? std::sqrt((l.at.x - me.x) * (l.at.x - me.x) + (l.at.y - me.y) * (l.at.y - me.y)) / 100 : -1;
        int ready = g_env.streamReady(l.at.x, l.at.y, l.at.z, rad);
        x0::logf("NOLA bubble2 (host) 10 s: pid=%d centro %.0f,%.0f,%.0f a %.0f m do host fonte=%s mundo_carregado=%d (raio %.0f cm) | criadas=%lld movidas=%lld recriadas=%lld removidas=%lld",
                 l.pid, l.at.x, l.at.y, l.at.z, dh, r && r->actor.valid() ? (r->movable ? "movel" : "fixa") : "perdida", ready, rad, g_b2.spawns, g_b2.moves, g_b2.respawns, g_b2.drops);
    }
}
}

X0_MODULE(travel)
{
    std::string tsv;
    x0::data("s2u_cine.tsv", tsv);
    s2m_travel_init(&g_env, tsv);
    x0::every(x0::Mod::travel, "travelA", x0::Rate::t100, [] { if (x0::port(x0::Mod::travel)) s2m_travel_tick_a(); });
    x0::every(x0::Mod::travel, "travelB", x0::Rate::t100, [] { if (x0::port(x0::Mod::travel)) s2m_travel_tick_b(); });
    x0::every(x0::Mod::travel, "bubble2", x0::Rate::t1000, [] { if (x0::port(x0::Mod::travel)) b2_tick(); });
    x0::own_tag(x0::Mod::travel, "V", [] {
        std::string o = s2m_travel_out_v();
        return o.size() > 3 ? o.substr(3) : std::string();
    });
    x0::own_tag(x0::Mod::travel, "FT", [] {
        std::string o = s2m_travel_out_ft();
        return o.size() > 4 ? o.substr(4) : std::string();
    });
    x0::on_snap(x0::Mod::travel, [](const x0::Snap& s) {
        if (!x0::port(x0::Mod::travel) || !x0::is_client() || !s.ok || !s.has_pos) return;
        s2t::Vec3 p;
        if (!g_env.pawnPos(p)) return;
        s2t::Remote r;
        r.x = s.x;
        r.y = s.y;
        r.z = s.z;
        r.yaw = s.yaw;
        r.hasYaw = true;
        r.recv = s.recv;
        s2m_travel_leash_check(r, p);
    });
    m01::ext().remote_cine = [] { return x0::port(x0::Mod::travel) && s2m_travel_remote_cine(); };
    m01::ext().local_cine = [] { return g_env.pcCinematicLocked(); };
    s2m::damage::links().host_cine = [] { return x0::port(x0::Mod::travel) && s2m_travel_cine_on(); };
    s2m::damage::links().cine_frozen = [] { return x0::fi("godown", 1) == 1 && x0::port(x0::Mod::travel) && s2m_travel_frozen(); };
    s2m::damage::links().god_other = [] { return x0::fi("godown", 1) == 1 && ((x0::port(x0::Mod::travel) && s2m_travel_god_held()) || s2m_session_em_god()); };
}
