import os, runpy, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
TOOL = os.path.join(REPO, "modwork", "s2coop", "tools", "check_pak_nodes.py")

src = [] if "--pak" in sys.argv or "--paksrc" in sys.argv else ["--paksrc", os.path.join(REPO, "modwork", "s2coop", "paksrc")]
sys.argv = [TOOL, "--data", os.path.join(REPO, "data")] + src + sys.argv[1:]
runpy.run_path(TOOL, run_name="__main__")
