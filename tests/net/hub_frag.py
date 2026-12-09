# Hub path with split datagrams (T_FRAG), through real sockets: tests\net\out\net_tool.exe run --role host --max 4.
# 1. A client with a 3 KB header is admitted (first header whole), learns "fr" from the hub's header and splits from then on.
# 2. The hub process is replaced on the same port while the client keeps running: the new hub does not know the client's
#    address, the client is still splitting, so the new hub must rebuild a split T_HDR from an unknown address and admit on it.
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "out", "net_tool.exe")
BASE = os.path.join(HERE, "fixtures", "A_out.json")
BASE_B = os.path.join(HERE, "fixtures", "B_out.json")
WORK = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="s2hubf_")
PORT = 28210
fails = []


def check(name, ok, detail=""):
    print("%s %s %s" % ("PASS" if ok else "FAIL", name, detail), flush=True)
    if not ok:
        fails.append(name)


def fresh(d):
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    return d


def run(role, listen, peer, d, seconds, log, extra=()):
    args = [TOOL, "run", "--role", role, "--listen", str(listen), "--peer", "127.0.0.1:%d" % peer, "--dir", d, "--seconds", str(seconds)] + list(extra)
    return subprocess.Popen(args, stdout=open(os.path.join(d, log), "w"), stderr=subprocess.STDOUT)


def write_atomic(path, text):
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        f.write(text)
    for _ in range(20):
        try:
            os.replace(tmp, path)
            return
        except PermissionError:
            time.sleep(0.002)


class Feeder(threading.Thread):
    # a new snapshot every 100 ms; big = about 3 KB on the wire (6000 random hex chars in x1)
    def __init__(self, d, base, seed, seconds, big):
        super().__init__(daemon=True)
        self.d, self.seconds, self.big = d, seconds, big
        self.rnd = random.Random(seed)
        self.base = json.load(open(base, encoding="utf-8"))
        self.base["need"] = ""
        self.stop = False

    def run(self):
        t0 = time.time(); i = 0
        while not self.stop and time.time() - t0 < self.seconds:
            m = dict(self.base)
            m["f"] = 1000 + i
            m["t"] = round(10 + i * 0.1, 3)
            m["npcs"] = []
            m["apps"] = []
            if self.big:
                m["x1"] = str(m.get("x1", "")) + "#ZZ:" + "".join(self.rnd.choice("0123456789abcdef") for _ in range(6000))
            write_atomic(os.path.join(self.d, "out.json"), json.dumps(m, separators=(",", ":")))
            i += 1
            time.sleep(0.1)


def roster(d):
    try:
        return json.load(open(os.path.join(d, "roster.json"), encoding="utf-8"))
    except (OSError, ValueError):
        return None


def stats(path):
    out = dict(tx=0, rx=0, whole=0, lost=0, big=0, lines=0, big_by_line=[])
    try:
        log = open(path, encoding="utf-8", errors="replace").read()
    except OSError:
        return out
    for l in re.findall(r"^relay stats 10s: .*$", log, re.M):
        out["lines"] += 1
        mb = re.search(r"over 1200 B: (\d+)", l)
        out["big_by_line"].append(int(mb.group(1)) if mb else -1)
        for k, pat in (("tx", r"frag tx=(\d+)"), ("rx", r" rx=(\d+) whole"), ("whole", r"whole=(\d+)"), ("lost", r" lost=(\d+) bad"), ("big", r"over 1200 B: (\d+)")):
            m = re.search(pat, l)
            if m:
                out[k] += int(m.group(1))
    return out


def wait_admitted(d, seconds):
    t0 = time.time()
    while time.time() - t0 < seconds:
        r = roster(d)
        if r and any(p.get("st") == "up" for p in r.get("peers", [])):
            return time.time() - t0, r
        time.sleep(0.05)
    return None, roster(d)


def main():
    if not os.path.exists(TOOL):
        print("net_tool.exe missing: run build_test.bat")
        return 2
    h1 = fresh(os.path.join(WORK, "hub1"))
    h2 = fresh(os.path.join(WORK, "hub2"))
    c = fresh(os.path.join(WORK, "client"))
    fc = Feeder(c, BASE_B, 2, 30, True)
    fh = Feeder(h1, BASE, 1, 30, True)
    fc.start()
    fh.start()
    time.sleep(0.3)
    pc = run("client", PORT + 1, PORT, c, 27, "log.txt")
    p1 = run("host", PORT, PORT + 1, h1, 12.5, "log.txt", ["--max", "4"])
    t1, r1 = wait_admitted(h1, 6)
    check("hub 1 admits the client with a 3 KB header (first header whole)", t1 is not None, "after %s s, roster %s" % (None if t1 is None else round(t1, 2), json.dumps(r1)[:160]))
    p1.wait()
    s1 = stats(os.path.join(h1, "log.txt"))
    check("hub 1 rebuilt the client's split headers (known address)", s1["lines"] >= 1 and s1["whole"] >= 60 and s1["lost"] <= 2 and s1["tx"] > 200,
          "stats lines %d, pieces rx %d, whole %d, lost %d, own frag tx %d" % (s1["lines"], s1["rx"], s1["whole"], s1["lost"], s1["tx"]))
    # the hub comes back on the same port within the 3 s the client still counts it as heard: the client keeps splitting
    fh.d = h2
    t_gap = time.time()
    p2 = run("host", PORT, PORT + 1, h2, 12.5, "log.txt", ["--max", "4"])
    t2, r2 = wait_admitted(h2, 2.5)
    gap = time.time() - t_gap
    check("hub 2 (fresh, the client's address unknown) admits the client inside 2.5 s", t2 is not None, "after %s s, roster %s" % (None if t2 is None else round(t2, 2), json.dumps(r2)[:160]))
    p2.wait()
    pc.wait()
    fc.stop = fh.stop = True
    s2 = stats(os.path.join(h2, "log.txt"))
    sc = stats(os.path.join(c, "log.txt"))
    check("hub 2 rebuilt split headers from the start", s2["lines"] >= 1 and s2["whole"] >= 60 and s2["lost"] <= 2,
          "stats lines %d, pieces rx %d, whole %d, lost %d (admission wait %.2f s)" % (s2["lines"], s2["rx"], s2["whole"], s2["lost"], gap))
    check("the client split its big headers and sent almost none whole", sc["lines"] >= 2 and sc["tx"] > 400 and sc["big"] <= 6,
          "stats lines %d, frag tx %d, over 1200 B %d, pieces rx %d whole %d" % (sc["lines"], sc["tx"], sc["big"], sc["rx"], sc["whole"]))
    # The client's second 10 s window (10-20 s of its run) holds the whole hub switch (hub 1 ends at 12.5 s). No whole big datagram
    # in that window means hub 2 can only have admitted the client from a rebuilt split header.
    check("no whole big header left the client around the hub switch: hub 2 admitted from split pieces", len(sc["big_by_line"]) >= 2 and sc["big_by_line"][1] == 0 and t2 is not None,
          "client 'over 1200 B' per 10 s window: %s" % sc["big_by_line"])
    check("the client rebuilt the hubs' split snapshots", sc["whole"] >= 120 and sc["lost"] <= 3, "whole %d lost %d" % (sc["whole"], sc["lost"]))
    print("%d failed" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
