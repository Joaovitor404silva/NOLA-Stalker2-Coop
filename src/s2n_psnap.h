#pragma once
#include <algorithm>
#include <cmath>
// Held props (guitar, vodka, PDA...) on NPC copies.
// On the copy the game attaches the prop component to the body's jnt_item socket, but its world transform is only
// computed once, at attach time: afterwards it is never refreshed from the moving socket, so the item floats beside
// the NPC or stands at the wrong angle (proved live 2026-11-27: frozen values on repeated reads while the socket moved;
// one real relative-transform change snapped it to the hand, but it drifted off again within 0.5 s).
// The host's copy of the same item follows its socket. Fix: props_frame() in s2n_nat.cpp re-applies the relative offset
// every frame; props_snap() only measures item-to-socket error at 4 Hz for the log.
namespace s2n_ps
{
    struct V3 { double x, y, z; };
    struct Rot { double p, y, r; };   // UE FRotator order, degrees
    struct Xf { V3 l; Rot r; };

    constexpr double kPosCm = 10.0;     // a following item lags its socket by ~3 cm / ~1 deg at most
    constexpr double kRotDeg = 20.0;
    constexpr double kNudge = 0.001;  // cm, 0.01 mm: invisible

    struct Q { double w, x, y, z; };
    // Same as FRotator::Quaternion().
    inline Q quat(const Rot& r)
    {
        const double d = 3.14159265358979323846 / 360.0;
        double sp = std::sin(r.p * d), cp = std::cos(r.p * d);
        double sy = std::sin(r.y * d), cy = std::cos(r.y * d);
        double sr = std::sin(r.r * d), cr = std::cos(r.r * d);
        return {cr * cp * cy + sr * sp * sy,
                cr * sp * sy - sr * cp * cy,
                -cr * sp * cy - sr * cp * sy,
                cr * cp * sy - sr * sp * cy};
    }
    // Angle between two rotations in degrees, 0..180 (rotator wrap and gimbal equivalents give 0).
    inline double rot_deg(const Rot& a, const Rot& b)
    {
        Q p = quat(a), q = quat(b);
        double dot = std::fabs(p.w * q.w + p.x * q.x + p.y * q.y + p.z * q.z);
        return 2.0 * std::acos(std::min(1.0, dot)) * 180.0 / 3.14159265358979323846;
    }
    // item = prop world transform, sock = its attach socket world transform (relative transform is identity).
    inline bool stale(const Xf& item, const Xf& sock)
    {
        double d = std::hypot(std::hypot(item.l.x - sock.l.x, item.l.y - sock.l.y), item.l.z - sock.l.z);
        return d > kPosCm || rot_deg(item.r, sock.r) > kRotDeg;
    }
    // Relative Z for frame n. A one-off refresh is NOT enough (live 2026-11-27: the item drifted 14-60 cm off again within
    // 0.5 s), so every frame gets a real relative change (UE skips equal values) and UE recomputes the item from the socket.
    inline double follow_z(long long n)
    {
        return (n & 1) ? kNudge : 0.0;
    }
}
