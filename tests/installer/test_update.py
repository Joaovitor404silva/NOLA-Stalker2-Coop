"""An update keeps the player's settings and other mods, and a damaged package changes nothing."""
from pathlib import Path
import hashlib
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]
INSTALLER = ROOT / "modwork/s2coop/tools/installer"
WIN64 = "game/Stalker2/Binaries/Win64/"
PAYLOAD = {
    WIN64 + "dwmapi.dll": b"loader",
    WIN64 + "ue4ss/UE4SS.dll": b"ue4ss",
    WIN64 + "ue4ss/LICENSE": b"license",
    WIN64 + "ue4ss/VTableLayout.ini": b"layout",
    WIN64 + "ue4ss/UE4SS_Signatures/GMalloc.lua": b"sig",
    WIN64 + "ue4ss/Mods/NolaNative/dlls/main.dll": b"nola",
    WIN64 + "ue4ss/Mods/NolaNative/assets/nola_title.png": b"png",
    "if-missing/" + WIN64 + "ue4ss/UE4SS-settings.ini": b"[Hooks]\r\nHookEngineTick = 1\r\n",
    "if-missing/" + WIN64 + "ue4ss/Mods/mods.txt": b"NolaNative : 1\r\n",
    "game/Stalker2/Content/Paks/~mods/zzzzzz_Nola_P.pak": b"pak",
    "C/nola_bridge/flags.txt": b"bubble2=1\r\nmaxclients=4\r\nresend=12\r\nnet=steam\r\n",
}


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def package(base, payload):
    for rel, data in payload.items():
        put(base / "files" / rel, data)
    sums = "".join(f"{hashlib.md5(d).hexdigest()}  {r}\n" for r, d in payload.items())
    put(base / "files/CHECKSUMS.txt", sums.encode())
    put(base / "nola_install.ps1", (INSTALLER / "nola_install.ps1").read_bytes())


with TemporaryDirectory(prefix="nola-update-") as tmp:
    base = Path(tmp)
    game, bridge = base / "Jogos é [x]" / "game", base / "bridge"
    win64 = game / "Stalker2/Binaries/Win64"
    put(win64 / "Stalker2-Win64-Shipping.exe", b"fixture")
    package(base, PAYLOAD)
    flags, mods, dll = bridge / "flags.txt", win64 / "ue4ss/Mods/mods.txt", win64 / "ue4ss/Mods/NolaNative/dlls/main.dll"
    ini = win64 / "ue4ss/UE4SS-settings.ini"

    def run(action, *extra):
        r = subprocess.run(
            ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(base / "nola_install.ps1"), "-Action", action,
             "-Game", str(game), "-Bridge", str(bridge), "-NoFw", "-Yes", *extra],
            stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
        return r.returncode, (r.stdout + r.stderr).decode("utf-8", "replace")

    rc, out = run("install", "-Net", "steam")
    assert rc == 0, out
    flags.write_bytes(flags.read_bytes().replace(b"bubble2=1", b"bubble2=0").replace(b"resend=12", b"resend=99"))
    edited = flags.read_bytes()
    mods.write_bytes(mods.read_bytes() + "Móds : 1\r\n".encode())

    new = dict(PAYLOAD)
    new["C/nola_bridge/flags.txt"] = b"bubble2=1\r\nmaxclients=3\r\nresend=20\r\nnet=steam\r\n"
    package(base, new)
    rc, out = run("install", "-Net", "steam")
    assert rc == 0, out
    lines = flags.read_text().split()
    assert "bubble2=0" in lines, "the player's own setting was lost"
    assert "maxclients=3" in lines and "resend=20" in lines, "an untouched or tuning value did not follow the new package"
    assert (bridge / "flags_previous.txt").read_bytes() == edited
    assert "Móds : 1" in mods.read_text("utf-8") and "NolaNative : 1" in mods.read_text("utf-8")
    print("PASS update keeps settings and other mods")

    run("install", "-Net", "steam")
    assert "bubble2=0" in flags.read_text().split(), "lost on the second update"
    print("PASS second update")

    (base / "files" / (WIN64 + "ue4ss/Mods/NolaNative/dlls/main.dll")).unlink()
    before = flags.read_bytes(), mods.read_bytes(), dll.read_bytes()
    rc, out = run("install", "-Net", "steam")
    assert rc != 0 and "payload file missing" in out, out
    assert (flags.read_bytes(), mods.read_bytes(), dll.read_bytes()) == before, "a damaged package changed the install"
    print("PASS damaged package changes nothing")

    put(base / "files" / (WIN64 + "ue4ss/Mods/NolaNative/dlls/main.dll"), b"nola")
    dll.unlink()
    dll.mkdir()  # the copy fails half way
    rc, out = run("install", "-Net", "steam")
    assert rc != 0 and "taking back" in out, out
    assert not (win64 / "dwmapi.dll").exists() and not (win64 / "nola_backup").exists(), out
    assert b"bubble2=0" in (bridge / "flags_previous.txt").read_bytes()
    dll.rmdir()
    print("PASS failed install is taken back")

    rc, out = run("install", "-Net", "steam")
    assert rc == 0, out
    rc, out = run("uninstall")
    assert rc == 0, out
    assert mods.read_text("utf-8").split("\n")[0].startswith("Móds"), "uninstall dropped another mod's line"
    assert "NolaNative" not in mods.read_text("utf-8") and not flags.exists() and not dll.exists()
    print("PASS uninstall keeps other mods")
