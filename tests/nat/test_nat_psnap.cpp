#include <cstdio>
#include "../../src/s2n_psnap.h"

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

using namespace s2n_ps;

int main()
{
    // Values read live on the copy (client) on 2026-11-27.
    // Lyonya's guitar: frozen at its attach-time transform while jnt_item keeps moving.
    Xf guitar{{403063, 550813, 548.799}, {69.6679, 14.3008, 32.2685}};
    Xf sockG{{403082, 550843, 553.465}, {5.16698, -18.4667, 80.2901}};
    CHECK(stale(guitar, sockG), "guitar 36 cm and ~70 deg off its socket must be refreshed");

    // Kyr's vodka bottle: 30 cm below and 60 cm beside the hand.
    Xf vodka{{403294, 550744, 536.329}, {0, 0, 0}};
    Xf sockV{{403275, 550805, 566.766}, {0, 0, 0}};
    CHECK(stale(vodka, sockV), "vodka 70 cm off its socket must be refreshed");

    // Host side (follows the socket, one frame behind): never touched.
    Xf hostV{{403274, 550805, 563.693}, {5.21166, -16.4204, 81.4866}};
    Xf hostS{{403275, 550806, 566.471}, {5.35368, -16.6186, 80.5773}};
    CHECK(!stale(hostV, hostS), "an item ~3 cm / 1 deg behind its socket is fine");

    // After the refresh the copy's guitar followed: 0.4 deg off.
    Xf after{{403082, 550843, 553.4}, {4.14939, -17.6185, 80.6598}};
    Xf sockA{{403082, 550843, 553.5}, {4.50318, -17.5019, 80.5882}};
    CHECK(!stale(after, sockA), "a following item is left alone");

    // Same position, rotation alone wrong (the original report: guitar upright instead of flat).
    Xf rotOnly{{1, 2, 3}, {80, 0, 0}};
    Xf rotSock{{1, 2, 3}, {0, 0, 0}};
    CHECK(stale(rotOnly, rotSock), "80 deg rotation error alone is stale");

    // Equivalent rotators (yaw 179 vs -181, pitch 90 gimbal) are not errors.
    CHECK(rot_deg({0, 179, 0}, {0, -181, 0}) < 0.01, "yaw wrap: %f", rot_deg({0, 179, 0}, {0, -181, 0}));
    CHECK(rot_deg({90, 30, 0}, {90, 0, -30}) < 0.01, "gimbal lock equivalents: %f", rot_deg({90, 30, 0}, {90, 0, -30}));
    CHECK(rot_deg({0, 0, 0}, {0, 0, 180}) > 179.9, "half turn = 180 deg");

    // Per-frame follow: the offset alternates 0 / kNudge so every frame is a real change (UE skips equal values),
    // the item is recomputed from the live socket each frame and never written to a world position.
    CHECK(follow_z(0) == 0.0 && follow_z(1) == kNudge && follow_z(2) == 0.0 && follow_z(3) == kNudge, "alternates 0 / nudge");
    CHECK(follow_z(1) != follow_z(2), "consecutive frames always differ");
    CHECK(kNudge > 0 && kNudge <= 0.001, "nudge is invisible (<= 0.01 mm), got %f", kNudge);
    CHECK(follow_z(-1) == kNudge, "negative counter still alternates");

    std::printf("test_nat_psnap: ok=%d fail=%d\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
