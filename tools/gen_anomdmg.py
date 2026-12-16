import argparse
import glob
import os
import re
import sys

ZK = os.environ.get("S2_ZONEKIT", "D:/modding/zk_keep")
GD = ZK + "/Stalker2/Content/GameLite/GameData"
DUMP = os.environ.get("S2_OBJDUMP", "D:/SteamLibrary/steamapps/common/S.T.A.L.K.E.R. 2 Heart of Chornobyl/ModWork/s2coop/dumps/ingame/UE4SS_ObjectDump.txt")
LISTS = ("PassiveEffectPrototypeSIDs", "PreInteractionEffectPrototypeSIDs", "InteractionEffectPrototypeSIDs", "PostInteractionEffectPrototypeSIDs")
BEGIN = re.compile(r"^(.*?)\s*:\s*struct\.begin\s*(\{.*\})?")
REF = re.compile(r"refkey=([^};]+)")
BP = re.compile(r"/([A-Za-z0-9_]+)\.([A-Za-z0-9_]+)'")
SRC = re.compile(r"EDamageSource::(\w+) \[n: [0-9A-Fa-f]+\] \[v: (\d+)\]")


def parse(path):
    root, order = {}, []
    stack = [root]
    with open(path, encoding="utf-8-sig") as f:
        for raw in f:
            s = raw.strip()
            if not s or s.startswith("//"):
                continue
            m = BEGIN.match(s)
            if m:
                d = {}
                if m.group(2):
                    rk = REF.search(m.group(2))
                    if rk:
                        d["__ref"] = rk.group(1).strip()
                stack[-1][m.group(1)] = d
                if len(stack) == 1:
                    order.append(m.group(1))
                stack.append(d)
            elif s.startswith("struct.end"):
                if len(stack) > 1:
                    stack.pop()
            elif "=" in s:
                k, v = s.split("=", 1)
                stack[-1][k.strip()] = v.strip()
    return root, order


def resolve(root, name, depth=0):
    d = root[name]
    out = {}
    ref = d.get("__ref")
    if ref and ref in root and ref != name and depth < 16:
        out.update(resolve(root, ref, depth + 1))
    out.update(d)
    return out


def items(v):
    if not isinstance(v, dict):
        return []
    return [x for k, x in v.items() if not k.startswith("__") and isinstance(x, str) and x and not x.startswith("empty")]


def num(v):
    m = re.match(r"-?\d+(\.\d*)?", v or "")
    return float(m.group(0)) if m else 0.0


def sources():
    out = {}
    with open(DUMP, encoding="utf-8", errors="replace") as f:
        for line in f:
            if "EDamageSource::" in line:
                m = SRC.search(line)
                if m:
                    out[m.group(1)] = int(m.group(2))
    return out


def walk(eff, sid, acc, depth=0):
    e = eff.get(sid)
    if e is None or depth > 8:
        return
    t = e.get("Type", "").replace("EEffectType::", "")
    if t in ("Damage", "VelocityDamage"):
        acc.append((t, e.get("DamageSource", "").replace("EDamageSource::", ""), e.get("DamageType", "").replace("EDamageType::", ""), e.get("ValueMin", ""), e.get("ValueMax", "")))
    for s in items(e.get("ApplyExtraEffectPrototypeSIDs")):
        walk(eff, s, acc, depth + 1)


def build():
    eroot, eorder = parse(GD + "/EffectPrototypes.cfg")
    eff = {}
    for n in eorder:
        r = resolve(eroot, n)
        eff[r.get("SID", n)] = r
    src = sources()
    rows = {}
    nproto = 0
    files = [GD + "/AnomalyPrototypes.cfg"] + sorted(glob.glob(GD + "/AnomalyPrototypes/*.cfg"))
    for path in files:
        root, order = parse(path)
        for n in order:
            r = resolve(root, n)
            m = BP.search(r.get("Blueprint", ""))
            if not m:
                continue
            nproto += 1
            cls = m.group(2) + "_C"
            acc = []
            for key in LISTS:
                for s in items(r.get(key)):
                    walk(eff, s, acc)
            ids = set()
            for t, s, dt, lo, hi in acc:
                if s not in src:
                    sys.exit("EDamageSource::%s not in %s" % (s, DUMP))
                ids.add(src[s])
            dmg = 0
            if acc:
                dmg = 2 if all(a[0] == "VelocityDamage" for a in acc) else 1
            win = max(1.0, num(r.get("ActivationDelay")) + num(r.get("Duration")) + num(r.get("Cooldown")))
            row = rows.setdefault(cls, {"proto": [], "type": r.get("Type", "").replace("EAnomalyType::", ""), "dmg": 0, "ids": set(), "win": 0.0, "speed": 0.0, "eff": [], "hold": 0.0})
            row["proto"].append(r.get("SID", n))
            row["dmg"] = max(row["dmg"], dmg)
            row["ids"] |= ids
            row["win"] = max(row["win"], win)
            row["speed"] = max(row["speed"], num(r.get("ActivationSpeedThreshold")))
            row["hold"] = max(row["hold"], num(r.get("ExplosionActiveTime")))
            for t, s, dt, lo, hi in acc:
                d = "%s:%s:%s:%s-%s" % (t, s, dt, lo.rstrip("f"), hi.rstrip("f"))
                if d not in row["eff"]:
                    row["eff"].append(d)
    lines = ["class\tproto\ttype\tdmg\tsrcs\twin\tspeed\teffects\thold"]
    for cls in sorted(rows):
        r = rows[cls]
        lines.append("\t".join([cls, ",".join(r["proto"]), r["type"], str(r["dmg"]), ",".join(str(i) for i in sorted(r["ids"])) or "-",
                                ("%.2f" % r["win"]).rstrip("0").rstrip("."), ("%.0f" % r["speed"]), ";".join(r["eff"]) or "-", ("%.2f" % r["hold"]).rstrip("0").rstrip(".")]))
    return "\n".join(lines) + "\n", nproto, len(rows)


def main():
    ap = argparse.ArgumentParser(description="anom_dmg.tsv: per anomaly blueprint class, the damage its effect lists deal (AnomalyPrototypes + EffectPrototypes)")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "anom_dmg.tsv"))
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    text, nproto, ncls = build()
    if a.check:
        with open(a.out, encoding="utf-8", newline="") as f:
            cur = f.read()
        if cur != text:
            sys.exit("anom_dmg.tsv differs from the game data: run tools/gen_anomdmg.py")
        print("anom_dmg.tsv up to date (%d prototypes, %d classes)" % (nproto, ncls))
        return
    with open(a.out, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("%d prototypes -> %d classes -> %s" % (nproto, ncls, os.path.normpath(a.out)))


if __name__ == "__main__":
    main()
