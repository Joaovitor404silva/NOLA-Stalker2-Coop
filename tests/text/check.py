import os
import re
from pathlib import Path
import shutil
import tempfile
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(REPO, "src")
fails = 0


def check(ok, what):
    global fails
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails += 1


r = subprocess.run([sys.executable, "-I", os.path.join(REPO, "tools", "gen_texts.py"), "--check"], capture_output=True, text=True)
check(r.returncode == 0, (r.stdout + r.stderr).strip().splitlines()[-1] if (r.stdout + r.stderr).strip() else "gen_texts --check")

# A fifth column must generate both a language entry and the extra text slot.
# Use synthetic text here; no test translation is shipped.
with tempfile.TemporaryDirectory(prefix="nola-languages-") as tmp:
    root = Path(tmp)
    for name in ("tools", "src", "data"):
        (root / name).mkdir()
    gen = root / "tools" / "gen_texts.py"
    shutil.copyfile(os.path.join(REPO, "tools", "gen_texts.py"), gen)
    tsv = root / "data" / "nola_texts.tsv"
    header = "id\ten\tpt\tes\tuk\tpl\n"
    row = "test_key\tHi {name}\tOi {name}\tHola {name}\tHi UK {name}\tHi PL {name}\n"

    def generate(text):
        tsv.write_bytes(text.encode("utf-8"))
        return subprocess.run([sys.executable, "-I", str(gen)], capture_output=True, text=True)

    result = generate(header + row)
    langs = root / "src" / "s2m_text_lang.inc"
    table = root / "src" / "s2m_text_tab.inc"
    check(result.returncode == 0 and langs.exists() and 'L(pl, "Polish")' in langs.read_text()
          and '"Hi PL {name}"' in table.read_text(), "new language column generates locale and text")
    result = generate(header + row.replace("Hi PL {name}", "Hi PL"))
    check(result.returncode != 0 and "placeholders differ" in result.stderr, "new language rejects mismatched placeholders")
    result = generate(header.replace("\tpl\n", "\tuk\n") + row)
    check(result.returncode != 0 and "unique two-letter" in result.stderr, "duplicate language column rejected")

    result = generate("\ufeff" + header + row)
    check(result.returncode != 0 and "no BOM and LF line endings only" in result.stderr, "UTF-8 BOM rejected with correct diagnostic")
    result = generate(header.replace("\tpl\n", "\tru\n") + row.replace("Hi PL", "Hi RU"))
    check(result.returncode == 0 and 'L(ru, "Russian")' in langs.read_text()
          and '"Hi RU {name}"' in table.read_text(), "Russian column generates locale name and text")

LIT = re.compile(r'"(?:[^"\\n]|\.)*"')
SINKS = [
    (re.compile(r"\bscreen\(\s*(?:[^,()]|\(\))+,\s*(?:\w+\()?\""), "screen(id, \"literal\")"),
    (re.compile(r"\bscreen\([^;]*\?\s*\""), "screen(id, cond ? \"literal\")"),
    (re.compile(r"\bui_msg\(\s*[^,()]+,\s*\""), "ui_msg(id, \"literal\")"),
    (re.compile(r"\bpopup\(\s*\"|\bpopup\([^,()]+,\s*\""), "popup(\"literal\")"),
]
SKIP = {"s2m_text_tab.inc", "s2m_text.h", "s2m_text.cpp"}
sinkfiles = ["s2m_session.cpp", "s2m_save.cpp", "s2m_quest.cpp", "s2m_menu.cpp", "s2m_session_x0.cpp", "s2m_save_x0.cpp", "s2r_x0.cpp", "s2m_steam_logic.h", "s2m_menu_logic.h", "s2x_ui.cpp"]
for fn in sinkfiles:
    p = os.path.join(SRC, fn)
    txt = open(p, encoding="utf-8", errors="replace").read()
    hits = []
    for n, line in enumerate(txt.splitlines(), 1):
        for rx, name in SINKS:
            if rx.search(line):
                hits.append("%s:%d %s" % (fn, n, name))
    check(not hits, "no hard-coded player text in " + fn + (": " + ", ".join(hits) if hits else ""))

legacy = []
for fn in os.listdir(SRC):
    if not fn.endswith((".cpp", ".h", ".inc")) or fn in SKIP:
        continue
    txt = open(os.path.join(SRC, fn), encoding="utf-8", errors="replace").read()
    for pat in ("nola::Texts", "nola::texts(", "nola_steam::Texts", "nola_steam::texts(", "lang_pt(", "virtual bool pt()"):
        if pat in txt:
            legacy.append(fn + " " + pat)
check(not legacy, "no duplicate text table or language probe left" + (": " + ", ".join(legacy) if legacy else ""))

print("%d failed" % fails)
sys.exit(1 if fails else 0)
