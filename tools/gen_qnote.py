import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GD = os.environ.get("S2_ZONEKIT", r"D:\modding\zk_keep") + r"\Stalker2\Content\GameLite\GameData\QuestNodePrototypes"
PAKSRC = os.environ.get("S2_PAKSRC", os.path.join(ROOT, "modwork", "s2coop", "paksrc"))
MUTE = os.path.join(ROOT, "data", "qmute_client.txt")
OUT = os.path.join(ROOT, "data", "s2u_qnote.tsv")
OPEN = re.compile(r"^\s*(\S+)\s*:\s*struct\.begin")
CLOSE = re.compile(r"^\s*struct\.end")
KV = re.compile(r"^\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.*?)\s*$")
SID = re.compile(r"^[A-Za-z0-9_]+$")


def nodes(path, out):
    depth = 0
    cur = None
    with open(path, encoding="utf-8-sig", errors="replace") as f:
        for ln in f:
            m = OPEN.match(ln)
            if m:
                depth += 1
                if depth == 1:
                    cur = {"sid": m.group(1), "t": "", "q": "", "note": ""}
                continue
            if CLOSE.match(ln):
                depth -= 1
                if depth == 0 and cur:
                    out[cur["sid"]] = cur
                    cur = None
                continue
            m = KV.match(ln)
            if not m or cur is None or depth != 1:
                continue
            k, v = m.groups()
            if k == "NodeType":
                cur["t"] = v.split("::")[-1]
            elif k == "QuestSID":
                cur["q"] = v
            elif k == "NotePrototypeSID":
                cur["note"] = v


def main():
    stock = {}
    for fn in sorted(os.listdir(GD)):
        if fn.endswith(".cfg"):
            nodes(os.path.join(GD, fn), stock)
    copies = {}
    for dp, _, fns in os.walk(PAKSRC):
        for fn in sorted(fns):
            if fn.endswith(".cfg"):
                nodes(os.path.join(dp, fn), copies)
    muted = set()
    with open(MUTE, encoding="utf-8", errors="replace") as f:
        for ln in f:
            p = ln.rstrip("\r\n").split("\t")
            if len(p) >= 2 and p[0] == "Q":
                muted.add(p[1].lower())
    notes = {s: n for s, n in stock.items() if n["t"] == "AddNote"}
    rows = []
    bad = []
    local = 0
    empty = 0
    seen = set()
    for sid in sorted(notes):
        n = notes[sid]
        c = copies.get(sid + "_S2C")
        m = n["q"].lower() in muted
        if not n["note"]:
            empty += 1
            continue
        if not m:
            local += 1
            if c:
                bad.append("%s has a copy but quest %s runs on the client: the note would come twice" % (sid, n["q"]))
            continue
        if not c or c["t"] != "AddNote" or c["note"] != n["note"]:
            bad.append("%s (quest %s, host-only) has no AddNote copy %s_S2C with note %s in %s" % (sid, n["q"], sid, n["note"], PAKSRC))
            continue
        if not SID.match(sid) or not SID.match(n["q"]) or not SID.match(n["note"]) or sid.lower() in seen:
            bad.append("%s: bad or duplicate token" % sid)
            continue
        if "Dialog" in sid:
            bad.append("%s holds the word Dialog: the client drops such events (qnodlg)" % sid)
            continue
        seen.add(sid.lower())
        rows.append((sid, n["q"], n["note"]))
    if bad:
        raise SystemExit("\n".join(bad))
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("sid\tquest\tnote\n")
        for r in rows:
            f.write("\t".join(r) + "\n")
    print("%s: %d AddNote nodes of host-only quests with a copy (of %d AddNote nodes; %d are in quests that run on every PC, %d name no note), %d sids hold the word Dialog" % (
        OUT, len(rows), len(notes), local, empty, sum(1 for r in rows if "Dialog" in r[0])))


if __name__ == "__main__":
    main()
