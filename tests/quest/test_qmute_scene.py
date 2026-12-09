"""Check that the Bravo Commander conversation stays on the host."""
import importlib.util
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[2]
BRAVO = "E05_MQ01_SetDialog_E05_MQ01_Dialog_BravoCommander"
OTHER = "E05_MQ01_SetDialog_BravoEncounter"


def check_table(path):
    rows = {tuple(line.split("\t")[:2]) for line in path.read_text(encoding="utf-8").splitlines()}
    assert ("Q", "E05_MQ01") in rows, "The host still owns this quest"
    assert ("D", BRAVO) in rows, "Keep the existing guest dialogue cleanup"
    assert not any((kind, BRAVO) in rows for kind in ("S", "T", "V")), "Do not replay the Bravo Commander dialogue on guests"
    assert ("T", OTHER) in rows, "Other forced dialogue in the same quest should still be mirrored"


spec = importlib.util.spec_from_file_location("gen_qmute", ROOT / "tools" / "gen_qmute.py")
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)

stock = {
    sid: {"t": "SetDialog", "q": "E05_MQ01", "cq": "", "StartForcedDialog": "true",
          "IsComment": "false", "dm": 1}
    for sid in (BRAVO, OTHER)
}
with TemporaryDirectory() as tmp:
    out = Path(tmp) / "qmute_client.txt"
    with patch.multiple(generator, OUT=str(out), PAKSRC=str(Path(tmp) / "paksrc"),
                        SEED=str(Path(tmp) / "seed.txt")), patch.object(generator, "load", return_value=stock):
        generator.main()
    check_table(out)
check_table(ROOT / "data" / "qmute_client.txt")
print("PASS: Bravo Commander stays on the host and nearby forced dialogue still mirrors")
