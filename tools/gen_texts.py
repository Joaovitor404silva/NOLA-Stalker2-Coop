import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
TSV = os.path.join(REPO, "data", "nola_texts.tsv")
OUT = os.path.join(REPO, "src", "s2m_text_tab.inc")
LANG_OUT = os.path.join(REPO, "src", "s2m_text_lang.inc")
NAMES = {"en": "English", "pt": "Portuguese", "es": "Spanish", "uk": "Ukrainian",
         "pl": "Polish", "de": "German", "fr": "French", "it": "Italian", "ru": "Russian"}
REQUIRED = ("en", "pt", "es", "uk")
# C++ keyword and standard alternative operator token that are two letters.
RESERVED = {"do", "if", "or"}
PH = re.compile(r"\{[a-z]+\}|%[-+ #0]*\d*(?:\.\d+)?[a-zA-Z]")


def load():
    rows = []
    with open(TSV, encoding="utf-8", newline="") as f:
        data = f.read()
    if data.startswith("\ufeff") or "\r" in data:
        raise SystemExit("nola_texts.tsv: no BOM and LF line endings only")
    lines = data.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    header = lines[0].split("\t") if lines else []
    langs = header[1:]
    if (header[:1] != ["id"] or tuple(langs[:len(REQUIRED)]) != REQUIRED
        or len(langs) > 254 or len(set(langs)) != len(langs)
        or any(not re.fullmatch(r"[a-z]{2}", l) or l in RESERVED for l in langs)):
        raise SystemExit("nola_texts.tsv: use id, en, pt, es, uk followed by unique two-letter language codes")
    seen = set()
    for n, line in enumerate(lines[1:], 2):
        c = line.split("\t")
        if len(c) != 1 + len(langs):
            raise SystemExit("nola_texts.tsv:%d: %d columns, need %d" % (n, len(c), 1 + len(langs)))
        if not re.fullmatch(r"[a-z][a-z0-9_]*", c[0]):
            raise SystemExit("nola_texts.tsv:%d: bad id %r" % (n, c[0]))
        if c[0] in seen:
            raise SystemExit("nola_texts.tsv:%d: duplicate id %s" % (n, c[0]))
        seen.add(c[0])
        for l, t in zip(langs, c[1:]):
            if not t.strip():
                raise SystemExit("nola_texts.tsv:%d: empty %s text for %s" % (n, l, c[0]))
        def signature(text):
            tokens = PH.findall(text)
            return sorted(t for t in tokens if t.startswith("{")), [t for t in tokens if t.startswith("%")]
        base = signature(c[1])
        for l, t in zip(langs[1:], c[2:]):
            if signature(t) != base:
                raise SystemExit("nola_texts.tsv:%d: %s placeholders differ from en for %s: %s vs %s" % (n, l, c[0], signature(t), base))
        rows.append(c)
    if not rows:
        raise SystemExit("nola_texts.tsv: no text rows")
    return langs, rows


def lit(s):
    o = ['"']
    for b in s.encode("utf-8"):
        if b == 0x22:
            o.append('\\"')
        elif b == 0x5C:
            o.append("\\\\")
        elif 0x20 <= b < 0x7F:
            o.append(chr(b))
        else:
            o.append("\\%03o" % b)
    o.append('"')
    return "".join(o)


def render(rows):
    return "".join("X(%s, %s)\n" % (c[0], ", ".join(lit(t) for t in c[1:])) for c in rows)


def main():
    langs, rows = load()
    lang_text = "".join("L(%s, %s)\n" % (l, lit(NAMES.get(l, l))) for l in langs)
    checking = "--check" in sys.argv
    for path, expected in ((OUT, render(rows)), (LANG_OUT, lang_text)):
        if checking:
            with open(path, encoding="ascii", newline="") if os.path.exists(path) else open(os.devnull) as f:
                if f.read() != expected:
                    print("FAIL %s is stale: run tools/gen_texts.py" % os.path.basename(path))
                    return 1
        else:
            with open(path, "w", encoding="ascii", newline="") as f:
                f.write(expected)
    print("%s: %d text keys, %d languages" % ("ok" if checking else "generated", len(rows), len(langs)))
    return 0


sys.exit(main())
