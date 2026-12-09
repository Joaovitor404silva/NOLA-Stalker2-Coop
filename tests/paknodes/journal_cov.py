import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
GD = os.environ.get("S2_ZONEKIT", r"D:\modding\zk_keep") + r"\Stalker2\Content\GameLite\GameData\QuestNodePrototypes"
PAK = os.path.join(REPO, "modwork", "s2coop", "paksrc")
MUTE = os.path.join(REPO, "data", "qmute_client.txt")
TOP = re.compile(r"^(\S+)\s*:\s*struct\.begin")
KV = re.compile(r"^\s+(\w+)\s*=\s*(.*?)\s*$")


def nodes_of(root, keys):
    out = {}
    for d, _, fs in os.walk(root):
        for fn in fs:
            if not fn.lower().endswith(".cfg"):
                continue
            cur = None
            with open(os.path.join(d, fn), encoding="utf-8-sig", errors="replace") as f:
                for ln in f:
                    m = TOP.match(ln)
                    if m:
                        cur = {}
                        out[m.group(1)] = cur
                        continue
                    if cur is None:
                        continue
                    k = KV.match(ln)
                    if k and k.group(1) in keys and k.group(1) not in cur:
                        cur[k.group(1)] = k.group(2)
    return out


def main():
    if not os.path.isdir(GD):
        print("SKIP no GameData quest nodes under " + GD + " (set S2_ZONEKIT; CI has no game data)")
        return 0
    game = nodes_of(GD, ("NodeType", "QuestSID"))
    pak = nodes_of(PAK, ("ConsoleCommand",))
    muted = set()
    with open(MUTE, encoding="utf-8") as f:
        for ln in f:
            w = ln.rstrip("\n").split("\t")
            if len(w) >= 2 and w[0] == "Q":
                muted.add(w[1].lower())
    seen = set()
    for n in pak.values():
        w = (n.get("ConsoleCommand") or "").split()
        if len(w) >= 6 and w[0] == "s2q" and w[1] == "J":
            seen.add(w[5])
    jr = sorted(s for s, n in game.items() if n.get("NodeType") == "EQuestNodeType::SetJournal")
    host = [s for s in jr if (game[s].get("QuestSID") or "").lower() in muted]
    no_obs = [s for s in host if s not in seen]
    no_rep = [s for s in host if s + "_S2C" not in pak]
    free = [s for s in jr if (game[s].get("QuestSID") or "").lower() not in muted]
    print("SetJournal nodes in GameData: %d (host-only quests: %d, other quests: %d); host-only quests in qmute_client.txt: %d" % (len(jr), len(host), len(free), len(muted)))
    bad = 0
    for what, miss in (("host observer s2q J", no_obs), ("client replay <sid>_S2C", no_rep)):
        if miss:
            bad += 1
            print("FAIL every SetJournal node of a host-only quest has its %s: %d missing, e.g. %s" % (what, len(miss), miss[:5]))
        else:
            print("PASS every SetJournal node of a host-only quest has its %s (%d nodes)" % (what, len(host)))
    if len(host) < 3000:
        bad += 1
        print("FAIL fewer than 3000 host-only SetJournal nodes parsed (%d): parser or data path broken" % len(host))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
