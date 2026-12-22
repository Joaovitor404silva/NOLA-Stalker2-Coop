"""Exercise journal rollback using fake game folders and harmless files."""
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]
INSTALLER = ROOT / "modwork/s2coop/tools/installer"


def write(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(value)


def journal(win64, name, entries):
    root = win64 / name
    rows = ["NOLA-JOURNAL 1"]
    for i, (path, original) in enumerate(entries):
        backup = "-" if original is None else str(i)
        if original is not None:
            write(root / "files" / backup, original)
        rows.append(f"F\t{path}\t{backup}")
    write(root / "state.txt", ("\n".join(rows) + "\n").encode("utf-8"))


def check_case(case):
    with TemporaryDirectory(prefix="nola-uninstall-") as tmp:
        base = Path(tmp)
        game = base / "game"
        win64 = game / "Stalker2/Binaries/Win64"
        dll = win64 / "ue4ss/Mods/NolaNative/dlls/main.dll"
        mods = win64 / "ue4ss/Mods/mods.txt"
        write(win64 / "Stalker2-Win64-Shipping.exe", b"fixture")
        write(dll, b"current mod")
        write(mods, b"current settings")
        write(win64 / "untouched.txt", b"other mod")
        write(base / "files/CHECKSUMS.txt", b"")
        shutil.copyfile(INSTALLER / "nola_install.ps1", base / "nola_install.ps1")

        if case == "stacked":
            journal(win64, "s2coop_backup", [(dll, None), (mods, b"original settings")])
            journal(win64, "nola_backup", [(dll, b"older mod"), (mods, b"older settings")])
        else:
            original = b"manual install" if case == "manual" else None
            journal(win64, "nola_backup", [(dll, original), (mods, b"original settings")])

        shutil.copyfile(INSTALLER / "uninstall.bat", base / "uninstall.bat")
        result = subprocess.run(
            ["cmd.exe", "/d", "/c", ".\\uninstall.bat", "-Game", str(game), "-NoFw", "-Yes"],
            cwd=base, stdin=subprocess.DEVNULL, text=True, capture_output=True, timeout=30,
        )
        output = result.stdout + result.stderr
        if case == "manual":
            assert result.returncode != 0 and "NOLA files remain" in output, output
            assert dll.read_bytes() == b"manual install", "Keep a backed-up manual installation"
            assert "[ok] uninstall done" not in output, output
        else:
            assert result.returncode == 0 and "[ok] uninstall done" in output, output
            assert not dll.exists(), f"{case}: rollback restored a NOLA DLL"
        assert mods.read_bytes() == b"original settings", case
        assert (win64 / "untouched.txt").read_bytes() == b"other mod", case
        assert not any((win64 / name).exists() for name in ("nola_backup", "s2coop_backup")), case
        print(f"PASS uninstall {case}")


for case in ("single", "stacked", "manual"):
    check_case(case)
