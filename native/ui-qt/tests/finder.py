"""macOS graphical integration with two uniquely identified Finder folders."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import unicodedata
from sync_servers import backend


def manifest(folder):
    return {unicodedata.normalize("NFC", str(p.relative_to(folder))): p.read_bytes() if p.is_file() else None
            for p in folder.rglob("*") if p.name != ".DS_Store"}


async def run(root):
    (root / ".sync-test").touch()
    headless = len(sys.argv) == 2
    src = root / ("source" if headless else "FreeSCP-Input-" + root.name)
    dst = root / ("FreeSCP-Output-" + root.name)
    for folder in (src, dst, root / "internal", root / "right"):
        folder.mkdir()
    tree = src / "Grüner Ordner" / "Mit Leerzeichen"
    (tree / "leer").mkdir(parents=True)
    (tree / "blocked").write_bytes(b"present")
    (tree / "Übertragung").write_bytes(os.urandom(12345))
    (src / "Probe Datei.bin").write_bytes(os.urandom(2097152))
    expected = manifest(src)
    async with backend("sftp", root) as server:
        server.deny_fixture = True
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", SYNC_ROOT=str(root), WINSCP_QUERY_ANSWER="Connect Once",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port), WINSCP_UITEST="finder-test")
        if headless:
            env["QT_QPA_PLATFORM"] = "offscreen"
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        driver = None if headless else await asyncio.create_subprocess_exec(sys.argv[2], str(root), str(app.pid))
        try:
            if driver:
                assert await asyncio.wait_for(driver.wait(), 100) == 0
                assert manifest(dst) == expected, list(manifest(dst))
                print("PASS Finder byte and directory comparison", flush=True)
            assert await asyncio.wait_for(app.wait(), 24) == 0
        finally:
            for child in (driver, app):
                if child and child.returncode is None:
                    child.kill()
                    await child.wait()
    for folder in ([src, root / "right"] if headless else [src, root / "right", dst, root / "internal"]):
        actual = manifest(folder)
        assert actual == expected, list(actual)
    if headless:
        print("PASS source trees retained")
        return
    print("PASS Finder mixed roundtrip, original retained, nested and empty folders and internal drag")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
