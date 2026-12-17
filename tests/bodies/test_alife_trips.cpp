#include <cmath>
#include <cstdio>
#include "s2m_alife_trips_logic.h"

static int fails = 0;
static void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++fails;
}

int main()
{
    uint32_t s = 7;
    bool none = true;
    for (int i = 0; i < 1000; i++) none = none && !alife_trips::roll(false, 100, 70000.f, s).on && !alife_trips::roll(true, 0, 70000.f, s).on;
    check(none, "flag off or share 0: never a long trip");
    int n = 0, near = 0;
    bool range = true;
    for (int i = 0; i < 100000; i++)
    {
        alife_trips::Trip t = alife_trips::roll(true, 35, 70000.f, s);
        if (!t.on) continue;
        ++n;
        near += t.nearest < 100000.f;
        range = range && t.nearest >= alife_trips::kTripMin && t.nearest <= alife_trips::kTripMax && t.radius >= 70000.f && t.radius >= t.nearest + alife_trips::kTripReach - 1.f;
    }
    check(std::abs(n - 35000) < 1000, "share 35: about 35% of the choices");
    check(range, "distance inside 400-1600 m, search always reaches past it and is never under the stock radius");
    check(near > n / 2 && near < n, "short trips are more common than long ones");
    check(!alife_trips::roll(true, 100, 0.f, s).on && !alife_trips::roll(true, 100, NAN, s).on, "unreadable stock radius: stock choice");
    alife_trips::Trip t{true, 50000.f, 110000.f};
    check(alife_trips::skip(t, 0, 0, 30000, 30000) && !alife_trips::skip(t, 0, 0, 40000, 40000), "lairs closer than the distance are skipped");
    check(!alife_trips::skip(alife_trips::Trip{}, 0, 0, 1, 1), "no trip: nothing is skipped");
    check(!alife_trips::leave_max(3, 1, 8) && alife_trips::leave_max(4, 1, 8) == 2 && alife_trips::leave_max(12, 1, 4) == 4 && !alife_trips::leave_max(4, 3, 8), "at least half of a camp stays, small camps never send anyone");
    double at = 0;
    int left = 0;
    for (double t = 1; t < 60001; t += 15) left += alife_trips::leave_due(at, t, 600, s);
    check(left > 80 && left < 120, "one departure per period on average (100 in 100 periods)");
    check(alife_trips::passes(0, 0, 100000, 0, 50000, 8000) && !alife_trips::passes(0, 0, 100000, 0, 50000, 10000), "route within 90 m of the player");
    check(!alife_trips::passes(0, 0, 100000, 0, 130000, 0) && !alife_trips::passes(0, 0, 100000, 0, -20000, 0) && !alife_trips::passes(5, 5, 5, 5, 5, 5), "player beyond either end of the route does not count");
    check(alife_trips::visitor(0, 0, 60000, 0) && !alife_trips::visitor(0, 0, 10000, 0) && !alife_trips::visitor(0, 0, 200000, 0), "visitors start 250-1500 m away");
    check(alife_trips::visit_pass(0) == 9000.f && alife_trips::visit_pass(10) == 11000.f && alife_trips::visit_pass(80) == 25000.f && alife_trips::visit_pass(99999) == 25000.f, "route distance grows from 90 m to 250 m");
    std::printf(fails ? "alife_trips: %d FAIL\n" : "alife_trips: all ok\n", fails);
    return fails ? 1 : 0;
}
