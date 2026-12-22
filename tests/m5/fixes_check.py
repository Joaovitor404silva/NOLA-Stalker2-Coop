"""Scenarios for fixed defects: only the C++ side, no Lua reference needed."""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
EXE = os.path.join(HERE, "build", "test_world.exe") if len(sys.argv) < 2 else sys.argv[1]
flags = os.path.join(HERE, "build", "no_flags.txt")
open(flags, "w").close()
bad = 0
for f in sorted(os.listdir(os.path.join(HERE, "fixes"))):
    r = subprocess.run([EXE, "run", os.path.join(HERE, "fixes", f), flags, os.path.join(HERE, "..", "..", "data")], capture_output=True, text=True, timeout=60)
    ok = r.returncode == 0 and "END fails=0" in r.stdout
    bad += not ok
    print(("PASS " if ok else "FAIL ") + f)
    if not ok or "-v" in sys.argv: print(r.stdout[-3000:])
sys.exit(1 if bad else 0)
