"""Drag files and directories to the parent on isolated local and SFTP trees."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile

from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    for base in (root / "local", root / "right"):
        child = base / "child"
        for name in ("folder", "moved", "bundle", "sent"):
            (child / name).mkdir(parents=True)
            (child / name / "nested").write_bytes(name.encode())
        for name in ("copy", "move", "cancel", "conflict", "cross", "single", "mixed", "file", "excluded"):
            (child / name).write_bytes(name.encode())
        (child / "Gone").mkdir()
        (child / "Inbox").mkdir()
        (child / "Inbox/conflict").write_bytes(b"keep")
        (base / "conflict").write_bytes(b"keep")
    (root / "local/child/alias").write_bytes(b"same")
    os.link(root / "local/child/alias", root / "local/alias")
    pairs = [(root / "local/A", root / "local/B"), (root / "local/C", root / "right/D")]
    for pair in pairs:
        for folder in pair:
            for sub in ("Inbox", "bundle", "sent", "Other"):
                (folder / sub).mkdir(parents=True)
            (folder/"Inbox/Deep").mkdir()
            (folder/"Inbox/Deep/marker").touch()
            if folder==pair[0]:
                for name in ("hover1","hover2"):
                    (folder/name).write_text(name)
            for name in ("single", "bundle/nested", "mixed", "file", "sent/nested", "excluded",
                         "conflict", "cancel", "Inbox/conflict"):
                (folder / name).write_text(folder.name + name)
            (folder / ("folder" + folder.name)).mkdir()
            for name in ("shift", "folder", "extra"):
                path = folder / (name + folder.name)
                (path / "nested" if name == "folder" else path).write_text(folder.name + name)
            (folder / ("tree" + folder.name)).mkdir()
            for name in ("one", "tree", "many"):
                path = folder / (name + folder.name)
                (path / "nested" if name == "tree" else path).write_text(folder.name + name)
        (pair[0] / "blank").write_text("blank")
    async with backend("sftp", root) as server:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="parent-drop",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        proc = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(proc.wait(), 95) == 0
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
    for base in (root / "local", root / "right"):
        child = base / "child"
        for name in ("copy", "folder/nested", "move", "moved/nested"):
            assert (base / name).read_bytes() == name.split("/")[0].encode(), name
            assert (child / name).exists() == (not name.startswith("move"))
        inbox = child / "Inbox"
        for name in ("single", "mixed", "bundle/nested", "sent/nested", "file"):
            assert (inbox / name).read_bytes() == name.split("/")[0].encode(), name
            assert (child / name).exists() == (name not in ("sent/nested", "file"))
        assert not (child / "sent").exists() and not (inbox / "cancel").exists()
        assert (inbox / "conflict").read_bytes() == b"keep"
        assert not (child / "moved").exists()
        assert (child / "cancel").exists() and not (base / "cancel").exists()
        assert (base / "conflict").read_bytes() == b"keep"
        assert (child / "conflict").read_bytes() == b"conflict"
    for pair in pairs:
        for src, dst in (pair, pair[::-1]):
            for name in ("single", "bundle/nested", "mixed", "file", "sent/nested"):
                assert (dst / "Inbox" / name).read_text() == src.name + name, (src, name)
                if name in ("file", "sent/nested"):
                    assert not (src / name).exists()
                else:
                    assert (src / name).read_text() == src.name + name
            for name in ("shift", "folder", "extra"):
                assert not (src / (name + src.name)).exists()
                path = dst / (name + src.name)
                assert (path / "nested" if name == "folder" else path).read_text() == src.name + name
            for name in ("one", "tree", "many"):
                for folder in (src, dst):
                    path = folder / (name + src.name)
                    assert (path / "nested" if name == "tree" else path).read_text() == src.name + name
            assert not (src / "sent").exists()
            assert (src / "conflict").read_text() == src.name + "conflict"
            assert (dst / "Inbox/conflict").read_text() == dst.name + "Inbox/conflict"
            assert (src / "cancel").exists() and not (dst / "Inbox/cancel").exists()
            assert not any((dst / "Other").iterdir())
        for item in ("hover1","hover2"):
            assert not (pair[0]/item).exists()
            for folder in pair:
                assert (folder/"Inbox/Deep"/item).read_text()==item
        assert (pair[1] / "blank").read_text() == "blank"
    print("PASS local both ways, upload and download, blank space, conflicts and stale rows")
    assert (root / "local/child/alias").samefile(root / "local/alias")
    assert (root / "right/cross").read_bytes() == b"cross"
    print("PASS local and remote parent trees, conflict, cancellation, mixed selection and upload")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
