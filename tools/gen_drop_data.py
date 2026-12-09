import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = r"D:\modding\offline\b73items\out\s2u_items.tsv"
OUT = os.path.join(ROOT, "data", "s2u_drop.tsv")
GD = os.environ.get("S2_ZONEKIT", r"D:\modding\zk_keep") + r"\Stalker2\Content\GameLite\GameData"
ART_CFG = (os.path.join("ItemPrototypes", "ArtifactPrototypes.cfg"), os.path.join("ArtifactPrototypes", "QuestArtifactPrototypes.cfg"))
SKIP_KINDS = {"Money"}
RULES = {"sync", "artifact"}
HEAD = ("sid", "mesh", "max_stack", "kind", "cls")
OPEN = re.compile(r"^(\S+)\s*:\s*struct\.begin\s*(\{.*\})?")
REF = re.compile(r"refkey=([^;}]+)")
BP = re.compile(r"\.(\w+)'\s*$")
CLS = re.compile(r"^BP_\w+_C$")


def art_protos(gd):
    protos = {}
    for rel in ART_CFG:
        cur = None
        depth = 0
        with open(os.path.join(gd, rel), encoding="utf-8-sig", errors="replace") as f:
            for ln in f:
                s = ln.strip()
                m = OPEN.match(s)
                if m:
                    depth += 1
                    if depth == 1:
                        r = REF.search(m.group(2) or "")
                        cur = {"key": m.group(1), "ref": r.group(1) if r else None}
                    continue
                if s == "struct.end":
                    depth -= 1
                    if depth == 0 and cur:
                        protos[cur.get("SID", cur["key"])] = cur
                        cur = None
                    continue
                if depth == 1 and cur is not None and " = " in s:
                    k, v = s.split(" = ", 1)
                    cur[k] = v
    return protos


def art_class(protos, sid):
    seen = set()
    while sid in protos and sid not in seen:
        seen.add(sid)
        p = protos[sid]
        if "Blueprint" in p:
            m = BP.search(p["Blueprint"])
            return m.group(1) + "_C" if m else None
        sid = p["ref"]
    return None


def base_rows(src):
    rows = []
    if os.path.isfile(src):
        with open(src, encoding="utf-8") as f:
            head = f.readline().rstrip("\n").split("\t")
            col = {n: i for i, n in enumerate(head)}
            for ln in f:
                p = ln.rstrip("\n").split("\t")
                if len(p) < len(head) or p[col["drop_rule"]] not in RULES or p[col["in_loot_sids"]] != "1":
                    continue
                if p[col["kind"]] in SKIP_KINDS or not p[col["world_mesh"]]:
                    continue
                rows.append((p[col["sid"]], p[col["world_mesh"]], p[col["max_stack"]], p[col["kind"]]))
        return rows, src
    with open(OUT, encoding="utf-8") as f:
        f.readline()
        for ln in f:
            p = ln.rstrip("\n").split("\t")
            if len(p) >= 4 and p[0]:
                rows.append(tuple(p[:4]))
    return rows, OUT + " (items table not on this PC: rows kept, cls column rebuilt)"


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    src = args[0] if args else SRC
    gd = args[1] if len(args) > 1 else GD
    rows, origin = base_rows(src)
    rows.sort()
    protos = art_protos(gd)
    out = []
    bad = []
    seen = set()
    for sid, mesh, stack, kind in rows:
        if sid in seen:
            bad.append("duplicate sid " + sid)
        seen.add(sid)
        cls = "-"
        if kind == "Artifact":
            cls = art_class(protos, sid) or ""
            if not CLS.match(cls):
                bad.append("artifact %s has no Blueprint class in %s" % (sid, gd))
        out.append((sid, mesh, stack, kind, cls))
    if bad:
        raise SystemExit("; ".join(bad))
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\t".join(HEAD) + "\n")
        for r in out:
            f.write("\t".join(r) + "\n")
    arts = [r for r in out if r[3] == "Artifact"]
    print("%s: %d rows from %s; %d artifacts in %d classes from %s" % (OUT, len(out), origin, len(arts), len({r[4] for r in arts}), gd))


if __name__ == "__main__":
    main()
