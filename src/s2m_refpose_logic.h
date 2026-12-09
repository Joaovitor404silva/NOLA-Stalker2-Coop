#pragma once
// Pure rules of the ref-pose guard (s2m_refpose.cpp) and of the natnpc "actor still spawning" filter.
#include <cstdint>

namespace rp
{
    // USkeletalMeshComponent::ResetToRefPose (FUN_14065a786) copies the mesh ref pose into
    // ComponentSpaceTransforms[CurrentEditableIndex]. That array is empty while the component follows a leader
    // (AllocateTransformData skips followers); when the leader dies before the follower's InitAnim, InitAnim takes the
    // "no leader" branch and the copy writes through a null pointer (client crash at exe+0xa588c inside the copy FUN_1400a5864 called from ResetToRefPose exe+0x65a786).
    struct In
    {
        bool mesh = false;      // SkinnedAsset/SkeletalMesh set
        bool empty = false;     // editable bone buffer has no data (ptr null or Num 0)
        int32_t lser = 0;       // LeaderPoseComponent weak ptr serial (0 = never set)
        bool slotOk = false;    // object array slot of the weak index holds an object
        int32_t slotSer = 0;    // serial of that slot
        bool slotDead = false;  // slot object is garbage/unreachable
    };
    enum class Act { run, realloc, skip };

    inline bool leader_valid(const In& i) { return i.lser != 0 && i.slotOk && i.slotSer == i.lser && !i.slotDead; }

    // run: stock path. realloc: clear the dead/absent leader (SetLeaderPoseComponent(nullptr, force) reallocates the
    // buffer) then run. skip: a live leader owns the pose, the follower has nothing to fill.
    inline Act decide(const In& i)
    {
        if (!i.mesh || !i.empty) return Act::run;
        return leader_valid(i) ? Act::skip : Act::realloc;
    }

    // AActor byte +0x5c: bit 0 = bHasFinishedSpawning (set first thing in FinishSpawning, FUN_140a38558), bit 1 =
    // bActorInitialized (PostInitializeComponents, FUN_140a3b724; also cleared again by RouteEndPlay). Between
    // BeginDeferredActorSpawn and FinishSpawning bit 0 is clear: the A-Life spawner (FUN_1408ffd0a) keeps actors in
    // that state across ticks. The dumps show 0xc1 = inside FinishSpawning, components not initialized yet.
    inline bool spawn_pending(uint8_t b5c) { return (b5c & 1) == 0; }
    inline bool actor_ready(uint8_t b5c) { return (b5c & 2) != 0; }
}
