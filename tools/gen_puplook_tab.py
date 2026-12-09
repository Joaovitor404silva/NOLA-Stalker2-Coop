import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GD = os.environ.get("S2_ZONEKIT", r"D:\modding\zk_keep") + r"\Stalker2\Content\GameLite\GameData"
OUT = os.path.join(ROOT, "src", "s2n_puplook_tab.inc")

OPEN = re.compile(r"^(\S+)\s*:\s*struct\.begin\s*(\{.*\})?$")
KV = re.compile(r"^(\S+)\s*=\s*(.*)$")
REF = re.compile(r"refkey=([^;}]+)")
SID = re.compile(r"^[A-Za-z0-9_]+$")
MESH = re.compile(r"'([^']+)'")


def parse(path, out):
    stack = []
    with open(path, encoding="utf-8-sig", errors="replace") as f:
        for ln in f:
            s = ln.strip()
            if not s or s.startswith("//"):
                continue
            m = OPEN.match(s)
            if m:
                node = {"name": m.group(1), "ref": None, "kids": [], "vals": {}}
                r = REF.search(m.group(2) or "")
                if r:
                    node["ref"] = r.group(1).strip("[]")
                if stack:
                    stack[-1]["kids"].append(node)
                else:
                    out[node["name"]] = node
                stack.append(node)
                continue
            if s.startswith("struct.end"):
                if stack:
                    stack.pop()
                continue
            m = KV.match(s)
            if m and stack:
                stack[-1]["vals"][m.group(1)] = re.sub(r"\s*\{.*\}$", "", m.group(2)).strip()


def load(*paths):
    out = {}
    for p in paths:
        for f in sorted(glob.glob(p)):
            parse(f, out)
    return out


def chain(tab, n):
    seen = set()
    while n and n["name"] not in seen:
        seen.add(n["name"])
        yield n
        n = tab.get(n["ref"]) if n["ref"] else None


def val(tab, n, key):
    for x in chain(tab, n):
        if key in x["vals"]:
            return x["vals"][key]
    return ""


def sub(tab, n, key):
    for x in chain(tab, n):
        for k in x["kids"]:
            if k["name"] == key:
                return k
    return None


def gen_list(tab, n, key):
    s = sub(tab, n, key)
    return [k["vals"].get("MeshGeneratorPrototypeSID", "") for k in (s["kids"] if s else []) if k["vals"].get("MeshGeneratorPrototypeSID", "")]


def body_dir(gens, meshes, gsid):
    g = gens.get(gsid)
    if not g:
        return None
    att = sub(gens, g, "Attachments")
    body = None
    for k in (att["kids"] if att else []):
        if k["name"] == "BodyArmor":
            body = k
    if not body:
        return ""
    for a in body["kids"]:
        if a["name"] != "Attaches":
            continue
        for e in a["kids"]:
            bm = meshes.get(e["vals"].get("BodyMeshSID", ""))
            m = MESH.search(val(meshes, bm, "MeshPath")) if bm else None
            if m:
                return os.path.basename(os.path.dirname(m.group(1))).lower()
    return ""


def main():
    armors = load(os.path.join(GD, "ItemPrototypes", "*.cfg"))
    gens = load(os.path.join(GD, "MeshGeneratorPrototypes.cfg"), os.path.join(GD, "MeshGeneratorPrototypes", "*.cfg"))
    meshes = load(os.path.join(GD, "BodyMeshPrototypes.cfg"), os.path.join(GD, "BodyMeshPrototypes", "*.cfg"))
    if not armors or not gens or not meshes:
        raise SystemExit("game data not found under " + GD)
    rows = []
    same = first = 0
    for sid in sorted(armors):
        n = armors[sid]
        if val(armors, n, "ItemSlotType") != "EInventoryEquipmentSlot::Body" or not SID.match(sid):
            continue
        npc = [g for g in gen_list(armors, n, "NpcMeshGenerator") if SID.match(g) and body_dir(gens, meshes, g) is not None]
        if not npc:
            continue
        want = ""
        for p in gen_list(armors, n, "MeshGenerator"):
            want = body_dir(gens, meshes, p) or want
        pick = next((g for g in npc if want and body_dir(gens, meshes, g) == want), None)
        if pick:
            same += 1
        else:
            pick = npc[0]
            first += 1
        rows.append((sid, pick))
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("static const struct { const char* armor; const char* gen; } kArmorGen[] = {\n")
        for a, g in rows:
            f.write('    {"%s", "%s"},\n' % (a, g))
        f.write("};\n")
    print("%d body armors -> NPC mesh generator (%d by the same suit folder as the player mesh, %d by the first NpcMeshGenerator row) -> %s" % (len(rows), same, first, OUT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
