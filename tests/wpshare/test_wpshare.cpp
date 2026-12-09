#include "s2m_wpshare_logic.h"

#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void check(bool ok, const char* what)
{
    if (!ok)
    {
        ++fails;
        std::printf("FAIL %s\n", what);
    }
}

static int count(const std::vector<wpsh::Op>& ops, wpsh::Act act)
{
    int n = 0;
    for (const auto& o : ops)
        if (o.act == act) ++n;
    return n;
}

static const wpsh::Op* first(const std::vector<wpsh::Op>& ops, wpsh::Act act, int slot)
{
    for (const auto& o : ops)
        if (o.act == act && o.slot == slot) return &o;
    return nullptr;
}

int main()
{
    using namespace wpsh;
    check(kUidBase == 0x0BB10000u, "uid base sits in the gap above the compass markers");
    for (int i = 0; i < kSlots; ++i)
    {
        uint32_t u = static_cast<uint32_t>(uid_for(i));
        check(u >= kUidNoObject && u < kUidReserved, "synthetic uid: no object-table link, below the reserved range");
        check(ours(uid_for(i)) && slot_of(uid_for(i)) == i, "synthetic uid recognised and mapped back to its slot");
        check(!compass_uid(uid_for(i)), "shared pin uid is not a compass uid");
    }
    check(uid_for(1) == uid_for(0) + 1, "slots are contiguous");
    check(!ours(0) && !ours(0x65d) && !ours(static_cast<int32_t>(kCompassBase)) && slot_of(77) == -1, "stock uids and the compass uid are never ours");
    check(compass_uid(static_cast<int32_t>(kCompassBase)) && compass_uid(static_cast<int32_t>(kCompassBase + 3)) && !compass_uid(static_cast<int32_t>(kCompassBase + 4)), "compass range is the four partner dots");
    check(player_type(5) && player_type(9) && !player_type(4) && !player_type(10) && !player_type(29), "player landmarks are types 5 through 9");
    check(visible_state(1) == 3 && visible_state(3) == 3 && visible_state(4) == 4, "a hidden marker is marked explored, a later state is left alone");

    check(encode({}) == "0", "no pins still publishes a payload so a delete is visible");
    Pin a{9, 6, 4.2, 5.6, 6.1};
    Pin b{3, 5, 10.4, -20.6, 30.0};
    Pin echo{uid_for(0), 5, 1, 2, 3};
    Pin compass{static_cast<int32_t>(kCompassBase), 5, 1, 2, 3};
    Pin other{4, 4, 1, 2, 3};
    std::string enc = encode({a, echo, b, compass, other});
    check(enc == "3,5,10,-21,30;9,6,4,6,6", "encode sorts by uid, rounds to 1 cm, and drops synthetics and non-player types");
    Pin again{3, 7, 8, 8, 8};
    check(encode({b, again}) == "3,7,8,8,8", "duplicate uid keeps the later record");

    std::vector<Pin> got;
    check(decode("0", got) && got.empty(), "payload 0 is an empty pin list");
    check(decode("", got) && got.empty(), "empty payload is an empty pin list");
    check(decode(enc, got) && got.size() == 2 && got[0].uid == 3 && got[0].type == 5 && got[0].x == 10 && got[0].y == -21 && got[1].uid == 9 && got[1].type == 6, "round trip");
    check(!decode("3,4,1,2,3", got), "type 4 is rejected");
    check(!decode("3,5,1,2", got), "a short record is rejected");
    check(!decode("3,5,1,2,3;x", got), "a bad second record rejects the payload");
    check(!decode(std::to_string(kCompassBase) + ",5,1,2,3", got), "a compass uid in the payload is rejected");
    check(!decode(std::to_string(uid_for(1)) + ",5,1,2,3", got), "our own synthetic uid in the payload is rejected");
    check(decode("3,5,1,2,3;3,6,9,9,9", got) && got.size() == 1 && got[0].type == 6 && got[0].x == 9, "the same uid twice keeps the later one");

    std::string pay;
    check(tag_pay("#H:1#WP:0#QN:2", pay) && pay == "0", "WP payload is the span up to the next tag");
    check(tag_pay("#WP:12,5,1,2,3", pay) && pay == "12,5,1,2,3", "WP at the end of the snapshot");
    check(!tag_pay("#H:1#QN:2", pay), "a snapshot with no WP tag is reported missing");

    std::array<Slot, kSlots> slots{};
    std::array<bool, kSlots> live{};
    int dropped = 0;
    check(plan(slots, live, {}, &dropped).empty() && dropped == 0, "nothing wanted and nothing placed: no calls");

    live[0] = true;
    auto ops = plan(slots, live, {}, &dropped);
    check(ops.size() == 1 && count(ops, Act::Del) == 1 && first(ops, Act::Del, 0)->have, "a leftover shared record with no owner is removed");
    Want w{0, Pin{0x65d, 5, 1000, 2000, 300}};
    ops = plan(slots, live, {w}, &dropped);
    check(ops.size() == 2 && ops[0].act == Act::Del && ops[0].slot == 0 && ops[1].act == Act::Add && ops[1].slot == 0, "a leftover record is removed before its slot is reused");
    live[0] = false;

    ops = plan(slots, live, {w}, &dropped);
    check(ops.size() == 1 && count(ops, Act::Add) == 1 && first(ops, Act::Add, 0) && first(ops, Act::Add, 0)->remote == 0x65d, "first pin takes slot 0");

    slots[0] = {true, 0, 0x65d, 5, 1000, 2000, 300};
    live[0] = true;
    ops = plan(slots, live, {w}, &dropped);
    check(ops.empty(), "same pin within 100 cm: no call");

    w.pin.x = 1200;
    ops = plan(slots, live, {w}, &dropped);
    check(ops.size() == 1 && count(ops, Act::Move) == 1 && first(ops, Act::Move, 0)->x == 1200, "a move past 100 cm is a place, not a new record");

    w.pin.x = 1000;
    w.pin.type = 6;
    ops = plan(slots, live, {w}, &dropped);
    check(count(ops, Act::Del) == 1 && count(ops, Act::Add) == 1 && first(ops, Act::Del, 0)->have && first(ops, Act::Add, 0)->type == 6, "a type change deletes the old record and adds the new type");

    w.pin.type = 5;
    live[0] = false;
    ops = plan(slots, live, {w}, &dropped);
    check(count(ops, Act::Add) == 1 && count(ops, Act::Del) == 0 && first(ops, Act::Add, 0)->slot == 0, "a stripped record is created again on the same slot");

    live[0] = true;
    ops = plan(slots, live, {}, &dropped);
    check(ops.size() == 1 && count(ops, Act::Del) == 1 && first(ops, Act::Del, 0)->have, "a pin the sender dropped is removed");

    live[0] = false;
    ops = plan(slots, live, {}, &dropped);
    check(ops.size() == 1 && count(ops, Act::Del) == 1 && !first(ops, Act::Del, 0)->have, "a slot whose record is already gone is only forgotten");

    slots = {};
    live = {};
    Want host{0, Pin{11, 5, 1, 2, 3}};
    Want guest{1, Pin{11, 8, 4, 5, 6}};
    ops = plan(slots, live, {host, guest}, &dropped);
    check(ops.size() == 2 && first(ops, Act::Add, 0)->view == 0 && first(ops, Act::Add, 1)->view == 1 && first(ops, Act::Add, 1)->remote == 11, "the same remote uid from two players uses two slots");

    slots = {};
    live = {};
    std::vector<Want> many;
    for (int i = 0; i < kSlots + 3; ++i) many.push_back({0, Pin{1000 + i, 5, static_cast<double>(i), 1, 1}});
    ops = plan(slots, live, many, &dropped);
    check(count(ops, Act::Add) == kSlots && dropped == 3, "pins past the slot cap are dropped");

    check(near_pin(0, 0, 0, 100, 0, 0), "100 cm stays on the same place");
    check(!near_pin(0, 0, 0, 101, 0, 0), "101 cm is a move");

    if (fails) std::printf("%d failed\n", fails);
    else std::printf("ok\n");
    return fails ? 1 : 0;
}
