"""Qt input through both file views with an isolated SFTP server."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    sample=b"\xef\xbb\xbfHello\r\n$HOME\r\n"
    (root/"sample.txt").write_bytes(sample)
    (root/"empty").touch()
    for pane in ("left", "right"):
        folder = root / pane
        folder.mkdir()
        (folder / "Fotos.2026").mkdir()
        (folder / "sequence" / "dir").mkdir(parents=True)
        numbers = folder / "numbers"
        numbers.mkdir()
        for value in (100, 11, 10, 9, 2, 1):
            (numbers / f"Folder {value}").mkdir()
            (numbers / f"Fast and Furious {value}.mkv").touch()
        for name in ("S2E10.mkv", "S10E1.mkv", "S2E9.mkv", "Teil 02", "Teil 2",
                     "Long " + "9" * 80, "Long 1" + "0" * 80):
            (numbers / name).touch()
        (numbers / "AAA").write_text("larger")
        for stem in "ABC":
            (folder / "sequence" / (stem + ".txt")).write_text(stem)
        for name in ("focus-a.txt", "focus-c.txt", "focus-z.txt", "vector-transporter-h1080p.mkv", "archiv.tar.gz", ".env.local", "README", ".gitignore", "Name."):
            (folder / name).write_text("source")
    editor = root / "mockeditor"
    editor.write_text('#!/bin/sh\necho "$1" >> "$HOME/opened"\n')
    editor.chmod(0o700)
    async with backend("sftp", root) as server:
        server.folder_modes=[]
        server.template_fixture=True
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="list-names|qt",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        seed = await asyncio.create_subprocess_exec(sys.argv[1], env=dict(env,WINSCP_UITEST="folder-preference"))
        try:
            assert await asyncio.wait_for(seed.wait(), 25)==0
        finally:
            if seed.returncode is None:
                seed.kill()
                await seed.wait()
        assert (root/"sample.txt").read_bytes()==sample
        (root/"sample.txt").write_bytes(b"separate")
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env,stdout=-1,stderr=-2)
        try:
            out=(await asyncio.wait_for(app.communicate(),90))[0]
            print(out.decode(errors="replace"),flush=True)
            assert app.returncode==0
            assert b"mode-denied" in out and b"was created. Requested permissions: 0750" in out
            remote=root/"right"
            assert (remote/"mode-ok").stat().st_mode & 0o777 == 0o750
            assert (remote/"mode-denied").stat().st_mode & 0o777 == (remote/"Reise").stat().st_mode & 0o777
            assert not (remote/"invalid-mode").exists()
            assert [x for x in server.folder_modes if x[0] in (b"mode-ok",b"mode-denied",b"Reise")]==[(b"mode-ok",0o750),(b"mode-denied",0o750)]
            print("PASS server modes, conflict, denial and default")
            for directory in (root/"left",remote):
                assert (directory/"copy.txt").read_bytes()==sample
                assert not list(directory.glob(".freescp-*"))
            assert not (remote/"refused.txt").exists()
            assert (root/"sample.txt").read_bytes()==b"separate"
            print("PASS templates, byte preservation and failed publication")
            assert (root / "left/hard").samefile(root / "left/notizen.txt")
            assert [Path(x).name for x in (root / "opened").read_text().splitlines()] == ["left.test", "right.test"]
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
