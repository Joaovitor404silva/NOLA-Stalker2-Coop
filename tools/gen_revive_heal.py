import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAMEDATA = r"D:\modding\zk_keep\Stalker2\Content\GameLite\GameData"
TAG = "Item.WoundedHeal"


def parse_nodes(path):
    nodes = {}
    stack = []
    cur = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith("//"):
                continue
            m = re.match(r"^(\S+)\s*:\s*struct\.begin\s*(\{[^}]*\})?", line)
            if m:
                if not stack:
                    ref = re.search(r"refkey=([^;}\s]+)", m.group(2) or "")
                    cur = {"ref": ref.group(1) if ref else None, "kv": {}, "lists": {}}
                    nodes[m.group(1)] = cur
                    stack.append(m.group(1))
                else:
                    stack.append(m.group(1))
                    if len(stack) == 2:
                        cur["lists"][m.group(1)] = []
                continue
            if line == "struct.end":
                if stack:
                    stack.pop()
                continue
            if cur is None or not stack:
                continue
            if len(stack) == 1:
                kv = re.match(r"^(\w+)\s*=\s*(.*)$", line)
                if kv:
                    cur["kv"][kv.group(1)] = kv.group(2).strip()
            elif len(stack) == 2:
                it = re.match(r"^\[\d+\]\s*=\s*(.*)$", line)
                if it:
                    cur["lists"][stack[1]].append(it.group(1).strip())
    return nodes


def resolve(nodes, name, key, kind):
    seen = set()
    while name and name not in seen and name in nodes:
        seen.add(name)
        n = nodes[name]
        src = n["kv"] if kind == "kv" else n["lists"]
        if key in src:
            return src[key]
        name = n["ref"]
    return None


def num(s):
    s = s.strip().rstrip("fF")
    return float(s.rstrip("%"))


def build(gd):
    items = parse_nodes(os.path.join(gd, "ItemPrototypes", "ConsumablePrototypes.cfg"))
    effects = parse_nodes(os.path.join(gd, "EffectPrototypes.cfg"))
    sids = []
    for name in items:
        tags = resolve(items, name, "ItemTags", "lists")
        if tags and TAG in tags:
            sids.append(name)
    heal = []
    for sid in sids:
        fx = resolve(items, sid, "EffectPrototypeSIDs", "lists") or []
        if not fx:
            raise SystemExit("%s has no EffectPrototypeSIDs" % sid)
        total = 0.0
        for i, e in enumerate(fx, 1):
            if e not in effects:
                raise SystemExit("%s: effect %s not found in EffectPrototypes.cfg" % (sid, e))
            heal.append(("s" + sid, "i%d" % i, "s", e))
            if resolve(effects, e, "Type", "kv") == "EEffectType::Health":
                total += num(resolve(effects, e, "ValueMin", "kv"))
        heal.append(("s" + sid, "shp", "f", "%.1f" % total))
    return sids, heal


def parse_tree(path):
    root = {"name": "", "ref": None, "kv": {}, "kids": {}, "items": []}
    stack = [root]
    with open(path, encoding="utf-8", errors="replace") as f:
        for raw in f:
            line = raw.split("//", 1)[0].strip()
            if not line:
                continue
            m = re.match(r"^(\S+)\s*:\s*struct\.begin\s*(\{[^}]*\})?", line)
            if m:
                ref = re.search(r"refkey=([^;}\s]+)", m.group(2) or "")
                node = {"name": m.group(1), "ref": ref.group(1) if ref else None, "kv": {}, "kids": {}, "items": []}
                stack[-1]["kids"][m.group(1)] = node
                stack.append(node)
                continue
            if line.startswith("struct.end"):
                if len(stack) > 1:
                    stack.pop()
                continue
            it = re.match(r"^\[[^\]]*\]\s*=\s*(.*)$", line)
            if it:
                stack[-1]["items"].append(it.group(1).strip())
                continue
            kv = re.match(r"^(\w+)\s*=\s*(.*)$", line)
            if kv:
                stack[-1]["kv"][kv.group(1)] = kv.group(2).strip()
    return root["kids"]


def tree_get(nodes, name, key, kind):
    seen = set()
    while name and name not in seen and name in nodes:
        seen.add(name)
        n = nodes[name]
        if key in n[kind]:
            return n[kind][key]
        name = n["ref"]
    return None


VITAL_CALLS = {
    "Radiation": ("GetRadiation", "ForceSetRadiation", "Radiation"),
    "Bleeding": ("GetBleeding", "ForceSetBleeding", "Bleeding"),
    "PsyPoints": ("GetCurrentPsyPoints", "SetCurrentPsyPoints", "PsyPoints"),
    "HungerPoints": ("GetCurrentHungerPoints", "ForceSetCurrentHungerPoints", "HungerPoints"),
}
PLAYER = "Player"


def build_dot(gd):
    objs = parse_tree(os.path.join(gd, "ObjPrototypes.cfg"))
    effects = parse_tree(os.path.join(gd, "EffectPrototypes.cfg"))
    mech_list = tree_get(objs, PLAYER, "ApplicableMechanicsEffects", "kids")
    if not mech_list or not mech_list["items"]:
        raise SystemExit("%s has no ApplicableMechanicsEffects in ObjPrototypes.cfg" % PLAYER)
    rows = []
    for sid in mech_list["items"]:
        if sid not in effects:
            raise SystemExit("mechanics effect %s not found in EffectPrototypes.cfg" % sid)
        mech = tree_get(effects, sid, "MechanicsEffect", "kids")
        if not mech:
            continue
        tiers = []
        for tier in mech["kids"].get("ConditionEffects", {"kids": {}})["kids"].values():
            if "ConditionValue" not in tier["kv"]:
                continue
            dps = 0.0
            src = ""
            for ap in tier["kids"].get("ApplicableEffects", {"kids": {}})["kids"].values():
                e = ap["kv"].get("EffectSID")
                if not e or tree_get(effects, e, "Type", "kv") != "EEffectType::Damage":
                    continue
                v = num(tree_get(effects, e, "ValueMax", "kv") or tree_get(effects, e, "ValueMin", "kv") or "0")
                if v > dps:
                    dps = v
                    src = e
            tiers.append((num(tier["kv"]["ConditionValue"]), dps, src))
        hot = [t for t in tiers if t[1] > 0]
        if not hot:
            continue
        vital = mech["kv"].get("VitalBarType", "").split("::")[-1]
        if mech["kv"].get("ConditionComparance") != "EConditionComparance::GreaterOrEqual":
            raise SystemExit("%s: damage tiers with %s are not handled" % (sid, mech["kv"].get("ConditionComparance")))
        if vital not in VITAL_CALLS:
            raise SystemExit("%s: vital %s deals damage but has no Obj get/set call in VITAL_CALLS" % (sid, vital))
        lo = min(t[0] for t in hot)
        cold = [t[0] for t in tiers if t[0] < lo]
        if not cold:
            raise SystemExit("%s: no tier without damage below %s" % (sid, lo))
        top = max(hot, key=lambda t: t[1])
        get, setf, arg = VITAL_CALLS[vital]
        k = "s" + vital
        rows += [(k, "sfrom", "f", "%g" % lo), (k, "sto", "f", "%g" % max(cold)), (k, "sget", "s", get), (k, "sset", "s", setf), (k, "sarg", "s", arg),
                 (k, "smech", "s", sid), (k, "stop", "s", top[2]), (k, "stopdmg", "f", "%g" % top[1])]
    if not rows:
        raise SystemExit("no damage mechanics found for %s" % PLAYER)
    return rows


DUMP = r"D:\SteamLibrary\steamapps\common\S.T.A.L.K.E.R. 2 Heart of Chornobyl\Stalker2\Binaries\Win64\ue4ss\UE4SS_ObjectDump.txt"
STANDUP_LOG_S = 2.007
DAMAGE_EFFECT_TYPES = ("EEffectType::Damage", "EEffectType::VelocityDamage")
IMMUNE_FLAG = "srevimm"
FLAG_TABLES = ("flags_s2core.tsv", "flags_role_host.tsv", "flags_role_client.tsv", "flags_x0.tsv")


def enum_values(dump, name):
    vals = {}
    pat = re.compile(r"\] %s::(\w+) .*\[v: (\d+)\]" % re.escape(name))
    with open(dump, encoding="utf-8", errors="replace") as f:
        for line in f:
            if name not in line:
                continue
            m = pat.search(line)
            if m:
                vals[m.group(1)] = int(m.group(2))
    if not vals:
        raise SystemExit("enum %s not found in %s" % (name, dump))
    return vals


def enum_name(raw, default):
    if not raw or "::" not in raw:
        return default
    return raw.split("::")[-1].split("{")[0].strip()


def walk_nodes(node):
    yield node
    for k in node["kids"].values():
        for n in walk_nodes(k):
            yield n


def attack_pairs(gd):
    pairs = {}
    skip = (os.path.join(gd, "SpawnActorPrototypes"), os.path.join(gd, "AnomalyPrototypes"))
    for d, dirs, fs in os.walk(gd):
        if d.startswith(skip):
            dirs[:] = []
            continue
        for n in sorted(fs):
            if not n.endswith(".cfg") or (d == gd and n in ("EffectPrototypes.cfg", "AnomalyPrototypes.cfg")):
                continue
            p = os.path.join(d, n)
            with open(p, "rb") as f:
                if b"DamageSource" not in f.read():
                    continue
            for top in parse_tree(p).values():
                for node in walk_nodes(top):
                    if "DamageSource" not in node["kv"]:
                        continue
                    pair = (enum_name(node["kv"].get("DamageType"), "Strike"), enum_name(node["kv"]["DamageSource"], "None"))
                    pairs.setdefault(pair, os.path.relpath(p, gd).replace("\\", "/") + ":" + top["name"])
    return pairs


def merged(nodes, name):
    chain = []
    seen = set()
    while name and name not in seen and name in nodes:
        seen.add(name)
        chain.append(nodes[name])
        name = nodes[name]["ref"]
    out = {"name": chain[0]["name"] if chain else "", "kv": {}, "kids": {}, "items": []}
    for n in reversed(chain):
        out["kv"].update(n["kv"])
        out["kids"].update(n["kids"])
    return out


def effect_sids(node):
    sids = []
    for n in walk_nodes(node):
        if n is not node and n["name"].endswith("EffectPrototypeSIDs"):
            sids += [s.split("{")[0].strip() for s in n["items"]]
    return sids


def expand_effects(effects, sids):
    out = []
    todo = list(sids)
    seen = set()
    while todo:
        s = todo.pop(0)
        if s in seen or s not in effects:
            continue
        seen.add(s)
        out.append(s)
        for n in walk_nodes(effects[s]):
            if n is not effects[s] and n["name"].endswith("EffectPrototypeSIDs"):
                todo += [x.split("{")[0].strip() for x in n["items"]]
    return out


def hazard_radius(an):
    rad = [num(v) for n in walk_nodes(an) for k, v in n["kv"].items() if k.endswith("DamageRadius")]
    if rad:
        return max(rad)
    if an["kv"].get("CollisionFormType", "").endswith("::Box"):
        for k in an["kids"].values():
            if k["name"].endswith("BoxCollision") and "X" in k["kv"] and "Y" in k["kv"]:
                return min(num(k["kv"]["X"]), num(k["kv"]["Y"]))
    return num(an["kv"].get("Radius", "0"))


def build_immune(gd, dump):
    effects = parse_tree(os.path.join(gd, "EffectPrototypes.cfg"))
    types = enum_values(dump, "EDamageType")
    sources = enum_values(dump, "EDamageSource")
    attacks = attack_pairs(gd)
    pairs = {}
    of_effect = {}
    for sid in effects:
        if tree_get(effects, sid, "Type", "kv") not in DAMAGE_EFFECT_TYPES:
            continue
        hi = max(abs(num(tree_get(effects, sid, k, "kv") or "0")) for k in ("ValueMin", "ValueMax"))
        if hi <= 0:
            continue
        pair = (enum_name(tree_get(effects, sid, "DamageType", "kv"), "None"), enum_name(tree_get(effects, sid, "DamageSource", "kv"), "None"))
        of_effect[sid] = pair
        if pair in attacks:
            continue
        if pair[0] not in types or pair[1] not in sources:
            raise SystemExit("effect %s: %s/%s is not in the EDamageType/EDamageSource enums of %s" % (sid, pair[0], pair[1], dump))
        p = pairs.setdefault(pair, {"n": 0, "top": sid, "dmg": -1.0})
        p["n"] += 1
        if hi > p["dmg"]:
            p["dmg"] = hi
            p["top"] = sid
    if not pairs:
        raise SystemExit("no hazard damage effect found in EffectPrototypes.cfg")
    objs = parse_tree(os.path.join(gd, "ObjPrototypes.cfg"))
    move = tree_get(objs, PLAYER, "MovementParams", "kids")
    if not move or "WalkSpeed" not in move["kv"]:
        raise SystemExit("%s has no MovementParams.WalkSpeed in ObjPrototypes.cfg" % PLAYER)
    walk = num(move["kv"]["WalkSpeed"])
    anomalies = parse_tree(os.path.join(gd, "AnomalyPrototypes.cfg"))
    sub = os.path.join(gd, "AnomalyPrototypes")
    for n in sorted(os.listdir(sub)) if os.path.isdir(sub) else []:
        if n.endswith(".cfg"):
            for k, v in parse_tree(os.path.join(sub, n)).items():
                anomalies.setdefault(k, v)
    worst = None
    report = []
    for name in anomalies:
        an = merged(anomalies, name)
        fx = expand_effects(effects, effect_sids(an))
        if not any(of_effect.get(e) in pairs for e in fx):
            continue
        slow = 1.0
        for e in fx:
            if tree_get(effects, e, "Type", "kv") == "EEffectType::VelocityChange":
                v = (tree_get(effects, e, "ValueMin", "kv") or "0").strip()
                if v.endswith("%"):
                    slow = min(slow, 1.0 + num(v) / 100.0)
        r = hazard_radius(an)
        if r <= 0 or slow <= 0:
            raise SystemExit("anomaly %s: radius %s, walk factor %s" % (name, r, slow))
        t = r / (walk * slow)
        report.append((t, an["kv"].get("SID", name), r, slow))
        if worst is None or t > worst[0]:
            worst = report[-1]
    if worst is None:
        raise SystemExit("no anomaly prototype applies a hazard damage effect")
    secs = int((STANDUP_LOG_S + worst[0]) * 10 + 0.999999) / 10.0
    rows = []
    for pair in sorted(pairs, key=lambda p: (types[p[0]], sources[p[1]])):
        k = "s%s.%s" % pair
        rows += [(k, "sty", "i", "%d" % types[pair[0]]), (k, "ssrc", "i", "%d" % sources[pair[1]]), (k, "sfx", "s", pairs[pair]["top"]),
                 (k, "sdmg", "f", "%g" % pairs[pair]["dmg"]), (k, "sn", "i", "%d" % pairs[pair]["n"])]
    w = "s_window"
    rows += [(w, "sstandup", "f", "%g" % STANDUP_LOG_S), (w, "swalk", "f", "%g" % walk), (w, "shazard", "s", worst[1]), (w, "sradius", "f", "%g" % worst[2]),
             (w, "sslow", "f", "%g" % worst[3]), (w, "swalkout", "f", "%.3f" % worst[0]), (w, "ssecs", "f", "%g" % secs)]
    info = {"secs": secs, "attacks": attacks, "pairs": pairs, "skipped": sorted(set(p for p in of_effect.values() if p in attacks)), "anomalies": sorted(report, reverse=True)}
    return rows, info


def flag_defaults(out, name):
    vals = {}
    for t in FLAG_TABLES:
        p = os.path.join(out, t)
        if not os.path.exists(p):
            continue
        with open(p, encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\r\n").split("\t")
                if len(c) >= 3 and c[0] == name:
                    vals[t] = c[2]
    return vals


def main(argv=None):
    ap = argparse.ArgumentParser(description="revive_items.tsv + revive_heal.tsv (items tagged Item.WoundedHeal), revive_dot.tsv (player vital bars whose mechanics deal damage) and revive_immune.tsv (damage type/source pairs of the hazard effects + the data behind the revimm default) from the GameData configs")
    ap.add_argument("--gamedata", default=GAMEDATA)
    ap.add_argument("--out", default=os.path.join(ROOT, "data"))
    ap.add_argument("--dump", default=DUMP)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--explain", action="store_true")
    a = ap.parse_args(argv)
    sids, heal = build(a.gamedata)
    items_txt = "k1\tt\tv\n" + "".join("i%d\ts\t%s\n" % (i, s) for i, s in enumerate(sids, 1))
    heal_txt = "k1\tk2\tt\tv\n" + "".join("%s\t%s\t%s\t%s\n" % r for r in heal)
    dot_txt = "k1\tk2\tt\tv\n" + "".join("%s\t%s\t%s\t%s\n" % r for r in build_dot(a.gamedata))
    imm_rows, info = build_immune(a.gamedata, a.dump)
    imm_txt = "k1\tk2\tt\tv\n" + "".join("%s\t%s\t%s\t%s\n" % r for r in imm_rows)
    if a.explain:
        print("revimm default %g s = stand-up %g s + walk-out of the slowest hazard" % (info["secs"], STANDUP_LOG_S))
        for t, sid, r, slow in info["anomalies"]:
            print("  %-30s radius %6g cm  walk factor %4g  walk-out %.3f s" % (sid, r, slow, t))
        print("hazard pairs kept: %d" % len(info["pairs"]))
        for p, v in sorted(info["pairs"].items()):
            print("  %-34s %2d effects, top %s %g" % ("%s/%s" % p, v["n"], v["top"], v["dmg"]))
        print("effect pairs left out (an attack uses the same pair): %s" % ", ".join("%s/%s (%s)" % (p[0], p[1], info["attacks"][p]) for p in info["skipped"]))
    files = {"revive_items.tsv": items_txt, "revive_heal.tsv": heal_txt, "revive_dot.tsv": dot_txt, "revive_immune.tsv": imm_txt}
    bad = 0
    for t, v in sorted(flag_defaults(a.out, IMMUNE_FLAG).items()):
        if abs(float(v) - info["secs"]) > 1e-9:
            bad += 1
            print("DIFF %s: %s = %s, the game data gives %g" % (t, IMMUNE_FLAG, v, info["secs"]))
    for name, txt in files.items():
        p = os.path.join(a.out, name)
        if a.check:
            cur = open(p, encoding="utf-8", newline="").read() if os.path.exists(p) else ""
            if cur != txt:
                bad += 1
                print("DIFF %s" % name)
            else:
                print("OK %s" % name)
        else:
            with open(p, "w", encoding="utf-8", newline="\n") as f:
                f.write(txt)
            print("wrote %s (%d rows)" % (p, txt.count("\n") - 1))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
