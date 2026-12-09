#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>

// #76 (port of public PR #80 by dreadnaughtgaming): native damage shield for the local player.
// The life tick (game thread) renews a short lease; the native damage hooks (any thread) read it.
// One atomic word holds the entity id and the lease end, so both always match; a stopped life
// tick cannot leave the player invulnerable for more than the lease.
namespace s2m::hitshield
{
    inline std::atomic<uint64_t> state{0};
    inline std::atomic<uint32_t> blocked{0};
    constexpr uint32_t kLeaseMs = 500;
    inline uint32_t clock_ms()
    {
        return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
    }
    inline void clear() { state.store(0, std::memory_order_release); }
    inline void renew(uint32_t uid, uint32_t now)
    {
        state.store((uint64_t(now + kLeaseMs) << 32) | (uid + 1u), std::memory_order_release);
    }
    inline bool blocks(uint32_t uid, uint32_t now)
    {
        uint64_t s = state.load(std::memory_order_acquire);
        uint32_t remaining = uint32_t(s >> 32) - now;
        bool hit = s != 0 && uint32_t(s) == uid + 1u && remaining > 0 && remaining <= kLeaseMs;
        if (hit) blocked.fetch_add(1, std::memory_order_relaxed);
        return hit;
    }
}
