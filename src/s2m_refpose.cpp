// Ref-pose guard + spawn-wait for the client A-Life spawn crash (findings\crashes.md "Spawn of a skeletal-mesh actor
// into a null bone buffer"). Five pair-2 client dumps: GameplayStatics::FinishSpawningActor (A-Life spawner
// FUN_1408ffd0a) -> AActor::InitializeComponents -> USkeletalMeshComponent::InitAnim -> ResetToRefPose (FUN_14065a786)
// writes the ref pose into an empty ComponentSpaceTransforms buffer. In all five the component is the face
// (121-bone SK_fac skeleton, outer = the BP_AI_Human being spawned, 1-2 children, no attach parent yet) and its
// LeaderPoseComponent weak ptr is set but dead: followers get no buffer, the leader died before FinishSpawning.
// refposesafe=1: clear the dead leader (stock SetLeaderPoseComponent(nullptr, force) reallocates) and run the stock
// copy; a live leader means there is nothing to fill, so the copy is skipped. Each hit logs owner, face, mesh and
// what the dead leader was (name/class/outer read from its garbage slot) so the live run names who killed it.
// natspawnwait=1: natnpc does not index pawns still in deferred spawn (bHasFinishedSpawning, +0x5c bit 0, clear).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <string>

#include <polyhook2/Detour/x64Detour.hpp>
#include "s2x_hot.h"

#include "s2x.h"
#include "s2m_refpose_logic.h"
#include "s2n_nat_api.h"

#include <Unreal/UObject.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObjectArray.hpp>

using namespace RC;
using namespace RC::Unreal;

namespace
{
    uint8_t* exe() { return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); }

    bool rd_seh(const void* p, void* out, size_t n)
    {
        __try { std::memcpy(out, p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    const uintptr_t kReset = 0x65a786;   // USkeletalMeshComponent::ResetToRefPose
    const uintptr_t kLeader = 0x7cde5c;  // USkinnedMeshComponent::SetLeaderPoseComponent(this, leader, bForce, bTick)
    // USkinnedMeshComponent: SkeletalMesh +0x520, SkinnedAsset +0x528, LeaderPoseComponent (weak) +0x530,
    // ComponentSpaceTransformsArray[2] +0x598 (16 bytes each), CurrentEditableComponentTransforms +0x5dc (build 26123434)
    const size_t oMesh = 0x520, oAsset = 0x528, oLeader = 0x530, oBuf = 0x598, oEdit = 0x5dc;

    using ResetFn = void (*)(void*);
    using LeaderFn = void (*)(void*, void*, uint8_t, uint8_t);

    x0::Flag F_safe("refposesafe");
    x0::Flag F_wait("natspawnwait");

    uint64_t g_tramp = 0;
    PLH::x64Detour* g_det = nullptr;
    bool g_tried = false;
    DWORD g_gtid = 0;
    int g_hit = 0, g_fixed = 0, g_skip = 0, g_fail = 0, g_logged = 0;
    int g_wait = -1, g_waitLogged = 0;

    struct Snap
    {
        uintptr_t mesh = 0;
        uintptr_t data = 0;
        int32_t num = 0;
        int32_t lidx = 0, lser = 0;
    };

    bool snap_seh(const uint8_t* c, Snap& s)
    {
        __try
        {
            uintptr_t m = *reinterpret_cast<const uintptr_t*>(c + oMesh);
            if (!m) m = *reinterpret_cast<const uintptr_t*>(c + oAsset);
            s.mesh = m;
            int32_t ed = *reinterpret_cast<const int32_t*>(c + oEdit);
            if (ed < 0 || ed > 1) return false;
            const uint8_t* a = c + oBuf + (size_t)ed * 0x10;
            s.data = *reinterpret_cast<const uintptr_t*>(a);
            s.num = *reinterpret_cast<const int32_t*>(a + 8);
            s.lidx = *reinterpret_cast<const int32_t*>(c + oLeader);
            s.lser = *reinterpret_cast<const int32_t*>(c + oLeader + 4);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    struct Slot
    {
        bool ok = false;
        int32_t ser = 0;
        bool dead = false;
        UObject* obj = nullptr;
    };

    Slot slot_of(int32_t idx)
    {
        Slot s;
        if (idx < 0 || idx >= FUObjectArray::GetNumElements()) return s;
        FUObjectItem* it = FUObjectArray::IndexToObject(idx);
        if (!it) return s;
        s.obj = it->GetUObject();
        if (!s.obj) return s;
        s.ok = true;
        s.ser = it->GetSerialNumber();
        s.dead = it->HasAnyFlags(static_cast<EInternalObjectFlags>((1 << 28) | (1 << 21)));
        return s;
    }

    bool slot_seh(int32_t idx, Slot& s)
    {
        __try { s = slot_of(idx); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    bool leader_null_seh(void* c)
    {
        __try { reinterpret_cast<LeaderFn>(exe() + kLeader)(c, nullptr, 1, 0); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    std::string nm(UObject* o)
    {
        if (!o) return "-";
        try
        {
            std::wstring w = o->GetName();
            std::string s;
            for (wchar_t ch : w) s += (ch > 0 && ch < 128) ? (char)ch : '?';
            return s;
        }
        catch (...) { return "?"; }
    }
    std::string cls(UObject* o)
    {
        if (!o) return "-";
        try { return nm(o->GetClassPrivate()); } catch (...) { return "?"; }
    }

    void note(UObject* comp, const Snap& s, const Slot& ls, const char* act)
    {
        ++g_logged;
        if (g_logged > 20 && g_logged % 50 != 0) return;
        UObject* owner = nullptr;
        uint8_t b5c = 0;
        try { owner = comp->GetOuterPrivate(); } catch (...) {}
        bool rdOk = owner && rd_seh(reinterpret_cast<uint8_t*>(owner) + 0x5c, &b5c, 1);
        UObject* lo = ls.ok ? ls.obj : nullptr;
        UObject* lout = nullptr;
        if (lo) { try { lout = lo->GetOuterPrivate(); } catch (...) {} }
        bool same = ls.ok && ls.ser == s.lser;
        x0::logf("NOLA refpose: bone buffer empty at ResetToRefPose (#%d %s): owner %s (%s) initialized=%s (+0x5c=0x%02x) nola_copy=%d | comp %s (%s) mesh %s | leader idx=%d serial=%d -> %s: %s (%s) outer %s",
                 g_hit, act, nm(owner).c_str(), cls(owner).c_str(), rdOk ? (rp::actor_ready(b5c) ? "yes" : "no (still spawning)") : "?", (unsigned)b5c,
                 owner && s2nat::own((uint64_t)owner) ? 1 : 0, nm(comp).c_str(), cls(comp).c_str(), nm(reinterpret_cast<UObject*>(s.mesh)).c_str(),
                 s.lidx, s.lser, !ls.ok ? "empty slot" : (same ? (ls.dead ? "DEAD (garbage, not collected yet)" : "alive") : "slot reused"),
                 same ? nm(lo).c_str() : "-", same ? cls(lo).c_str() : "-", same ? nm(lout).c_str() : "-");
    }

    void reset_detour(void* c)
    {
        Snap s;
        if (!F_safe.on() || !c || !snap_seh(reinterpret_cast<uint8_t*>(c), s))
        {
            reinterpret_cast<ResetFn>(g_tramp)(c);
            return;
        }
        rp::In in;
        in.mesh = s.mesh != 0;
        in.empty = s.data == 0 || s.num <= 0;
        in.lser = s.lser;
        Slot ls;
        if (in.mesh && in.empty && s.lser != 0 && slot_seh(s.lidx, ls)) { in.slotOk = ls.ok; in.slotSer = ls.ser; in.slotDead = ls.dead; }
        rp::Act a = rp::decide(in);
        if (a == rp::Act::run)
        {
            reinterpret_cast<ResetFn>(g_tramp)(c);
            return;
        }
        ++g_hit;
        UObject* comp = reinterpret_cast<UObject*>(c);
        bool gt = g_gtid != 0 && GetCurrentThreadId() == g_gtid;
        if (a == rp::Act::realloc && gt)
        {
            note(comp, s, ls, "clearing dead leader");
            Snap s2;
            if (leader_null_seh(c) && snap_seh(reinterpret_cast<uint8_t*>(c), s2) && s2.data && s2.num > 0)
            {
                ++g_fixed;
                reinterpret_cast<ResetFn>(g_tramp)(c);
                return;
            }
            ++g_fail;
            x0::logf("NOLA refpose: ERROR clearing the dead leader did not give a bone buffer (#%d): stock ref-pose copy skipped", g_hit);
        }
        else if (!gt)
        {
            // off the game thread: no natnpc state, no names (data race); raw numbers only
            if (g_hit <= 20) x0::logf("NOLA refpose: bone buffer empty at ResetToRefPose off the game thread (#%d): comp %p leader idx=%d serial=%d, copy skipped", g_hit, c, s.lidx, s.lser);
        }
        else note(comp, s, ls, "skipped, live leader");
        ++g_skip;
    }

    void install()
    {
        if (g_det || g_tried) return;
        g_tried = true;
        uint8_t* b = exe();
        static const uint8_t kR[] = {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x05};
        static const uint8_t kR2[] = {0x48, 0x31, 0xE0, 0x48, 0x89, 0x44, 0x24, 0x78, 0x48, 0x8B, 0xB9, 0x20, 0x05, 0x00, 0x00};
        static const uint8_t kL[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x44, 0x89, 0xCB, 0x49, 0x89, 0xD6, 0x48, 0x89, 0xCE};
        uint8_t r[16], r2[15], l[23];
        if (!rd_seh(b + kReset, r, sizeof r) || !rd_seh(b + kReset + 20, r2, sizeof r2) || !rd_seh(b + kLeader, l, sizeof l) ||
            std::memcmp(r, kR, sizeof kR) || std::memcmp(r2, kR2, sizeof kR2) || std::memcmp(l, kL, sizeof kL))
        {
            x0::log("NOLA refpose: ResetToRefPose exe+0x65a786 / SetLeaderPoseComponent exe+0x7cde5c with unexpected bytes: guard NOT installed");
            return;
        }
        g_det = new x0::hot::Detour((uint64_t)(b + kReset), (uint64_t)&reset_detour, &g_tramp);
        if (!g_det->hook())
        {
            delete g_det;
            g_det = nullptr;
            g_tramp = 0;
            x0::log("NOLA refpose: detour of ResetToRefPose exe+0x65a786 failed: guard NOT installed");
            return;
        }
        x0::logf("NOLA refpose: ResetToRefPose exe+0x65a786 hooked (refposesafe=%d)", (int)F_safe.i());
    }

    void tick()
    {
        g_gtid = GetCurrentThreadId();
        install();
        int w = F_wait.on() ? 1 : 0;
        if (w != g_wait)
        {
            g_wait = w;
            s2nat::cfg_spawnwait(w);
            x0::logf("NOLA natspawnwait: natspawnwait=%d (1 = natnpc skips pawns still between BeginDeferredActorSpawn and FinishSpawning)", w);
        }
        int n = s2nat::spawnwait_skips();
        if (n > g_waitLogged && (g_waitLogged < 20 || n - g_waitLogged >= 50))
        {
            g_waitLogged = n;
            x0::logf("NOLA natspawnwait: %d pawn sightings skipped while still spawning (last %s)", n, s2nat::spawnwait_last().c_str());
        }
    }

    void init()
    {
        x0::every(x0::Mod::npc, "refposeTick", x0::Rate::t1000, [] { tick(); });
        x0::status(x0::Mod::npc, [] {
            return std::string("refpose: ") + (g_det ? "hooked" : "off") + " flag=" + std::to_string(F_safe.i()) + " hits=" + std::to_string(g_hit) +
                   " fixed=" + std::to_string(g_fixed) + " skipped=" + std::to_string(g_skip) + " fail=" + std::to_string(g_fail) +
                   " | natspawnwait=" + std::to_string(g_wait) + " skips=" + std::to_string(s2nat::spawnwait_skips());
        });
    }

    ::x0::ModReg g_reg(::x0::Mod::npc, "refpose", &init);
}
