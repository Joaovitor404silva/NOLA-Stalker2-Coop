import os
import runpy
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
TOOL_CANDIDATES = [
    "D:/SteamLibrary/steamapps/common/S.T.A.L.K.E.R. 2 Heart of Chornobyl/ModWork/tools/worlddiff/test_worlddiff.py",
    os.path.join(REPO, "modwork", "tools", "worlddiff", "test_worlddiff.py"),
]
TOOL = next((p for p in TOOL_CANDIDATES if os.path.exists(p)), TOOL_CANDIDATES[-1])
os.environ["NOLA_INV"] = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data", "invariants.tsv")

sys.argv = [TOOL] + sys.argv[1:]
runpy.run_path(TOOL, run_name="__main__")
