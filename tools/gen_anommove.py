import argparse
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "data", "s2u_anommove.tsv")
TYPE = "EAnomalyType::LightningBallAnomaly"
SPAWN = "ESpawnType::LightningBallAnomaly"


def read(path):
    with open(path, encoding="utf-8-sig", errors="replace") as f:
        return f.read()


def prototypes(gamedata):
    text = read(os.path.join(gamedata, "AnomalyPrototypes.cfg"))
    blocks = {}
    cur = None
    depth = 0
    for ln in text.split("\n"):
        s = ln.strip()
        m = re.match(r"^(\w+) : struct\.begin(?: \{refkey=(\w+)\})?", ln)
        if depth == 0 and m:
            cur = {"ref": m.group(2), "f": {}}
            blocks[m.group(1)] = cur
            depth = 1
            continue
        if s.endswith("struct.begin") or re.search(r"struct\.begin( \{.*\})?$", s):
            depth += 1
            continue
        if s == "struct.end":
            depth -= 1
            continue
        if depth == 1 and cur is not None:
            kv = re.match(r"^(\w+)\s*=\s*(.*)$", s)
            if kv:
                cur["f"][kv.group(1)] = kv.group(2).strip()

    def field(sid, name, seen=()):
        b = blocks.get(sid)
        if not b or sid in seen:
            return None
        if b["f"].get(name):
            return b["f"][name]
        return field(b["ref"], name, seen + (sid,)) if b["ref"] else None

    out = {}
    for sid in blocks:
        if field(sid, "Type") != TYPE:
            continue
        bp = field(sid, "Blueprint") or ""
        m = re.search(r"\.(\w+)'?$", bp)
        if not m:
            sys.exit("prototype %s has no Blueprint" % sid)
        out[sid] = {"cls": m.group(1) + "_C", "radius": float(field(sid, "Radius") or 0)}
    return out


def placeholder_files(gamedata, hits):
    base = os.path.join(gamedata, "SpawnActorPrototypes")
    if hits:
        for ln in open(hits, encoding="utf-8", errors="replace"):
            ln = ln.strip()
            if ln:
                yield os.path.join(base, ln.rsplit(":", 1)[0] if re.search(r":\d+$", ln) else ln)
        return
    for d, _, names in os.walk(base):
        for n in names:
            if n.endswith(".cfg"):
                yield os.path.join(d, n)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("gamedata", help="extracted Stalker2/Content/GameLite/GameData folder")
    ap.add_argument("--hits", help="file with one SpawnActorPrototypes-relative path per line (rg -c output is accepted); skips the full folder walk")
    ap.add_argument("--out", default=OUT)
    a = ap.parse_args()
    protos = prototypes(a.gamedata)
    rows = []
    for path in placeholder_files(a.gamedata, a.hits):
        t = read(path)
        if SPAWN not in t:
            continue

        def g(k):
            m = re.search(r"^\s*" + k + r"\s*=\s*(.*)$", t, re.M)
            return m.group(1).strip() if m else None

        sid, proto = g("SID"), g("SpawnedPrototypeSID")
        if proto not in protos:
            sys.exit("%s: prototype %s is not a %s prototype" % (path, proto, TYPE))
        m = re.search(r"LightningBallLiveBoxExtent : struct\.begin\s*X = ([-0-9.]+)\s*Y = ([-0-9.]+)\s*Z = ([-0-9.]+)", t)
        if not m:
            sys.exit("%s: no LightningBallLiveBoxExtent" % path)
        half = math.sqrt(sum(float(v) ** 2 for v in m.groups()))
        pts = re.findall(r"LightningBallLocation : struct\.begin\s*\[0\] : struct\.begin\s*X = ([-0-9.]+)\s*Y = ([-0-9.]+)\s*Z = ([-0-9.]+)", t)
        far = max([math.sqrt(float(x) ** 2 + float(y) ** 2 + float(z) ** 2) for x, y, z in pts], default=0.0)
        r = math.ceil(max(half, far) + protos[proto]["radius"])
        rows.append((sid, protos[proto]["cls"], round(float(g("PositionX"))), round(float(g("PositionY"))), round(float(g("PositionZ"))), r, proto, far <= half))
    rows.sort()
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        f.write("k1\tk2\tt\tv\n")
        for i, (sid, cls, x, y, z, r, proto, _) in enumerate(rows):
            for k, tp, v in (("c", "s", cls), ("g", "s", sid), ("p", "s", proto), ("r", "i", r), ("x", "i", x), ("y", "i", y), ("z", "i", z)):
                f.write("i%d\ts%s\t%s\t%s\n" % (i, k, tp, v))
    by = {}
    for r in rows:
        by[r[1]] = by.get(r[1], 0) + 1
    print("%d moving anomaly placeholders -> %s" % (len(rows), a.out))
    for k in sorted(by):
        print("  %s %d" % (k, by[k]))
    print("  prototypes: %s" % ", ".join("%s=%s" % (k, v["cls"]) for k, v in sorted(protos.items())))
    print("  nav points all inside the live box sphere: %d of %d" % (sum(1 for r in rows if r[7]), len(rows)))
    print("  radius min %d max %d" % (min(r[5] for r in rows), max(r[5] for r in rows)))


main()
