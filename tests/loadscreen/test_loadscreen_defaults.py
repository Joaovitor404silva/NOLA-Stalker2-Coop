"""Check the stock prompt stays enabled in shipped host defaults."""
from pathlib import Path

data = Path(__file__).resolve().parents[2] / "data"
for name in ("flags_s2core.tsv", "flags_x0.tsv", "flags_role_host.tsv", "flags_role_client.tsv"):
    rows = [line.split("\t") for line in (data / name).read_text(encoding="utf-8").splitlines()]
    assert [row[1:] for row in rows if row[0] == "slshostskip"] == [["i", "0"]], name
print("PASS host load prompt is enabled in all default tables")
