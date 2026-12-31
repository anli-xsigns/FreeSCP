"""Two AsyncSSH servers and a separate local FTP endpoint, all with different credentials."""
import asyncio
import logging
import os
from pathlib import Path
import secrets
import sys
import tempfile
import threading
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    a, b, c = [root / name for name in "abc"]
    for endpoint in [a, b, c]:
        (endpoint / "right/received").mkdir(parents=True)
    (a / "right/tree/sub/leer").mkdir(parents=True)
    files = {"data": os.urandom(321012), "tree/sub/Grüße hier": os.urandom(5321), "empty": b""}
    for name, payload in files.items():
        (a / "right" / name).write_bytes(payload)
    (a / "right/same").mkdir(exist_ok=True)
    (a / "right/same/crumb").write_bytes(b"crumb")
    (a / "right/cancel").write_bytes(b"source")
    (c / "right/ftp.bin").write_bytes(b"ftp payload")
    (a / "right/drop").write_bytes(os.urandom(1048576))
    (a / "right/existing").write_bytes(b"new")
    (b / "right/received/existing").write_bytes(b"old")
    (b / "right/other").mkdir()
    (b / "right/received/deep").mkdir()
    (b / "right/received/deep/marker").touch()
    (root / "local.bin").write_bytes(b"local")
    (root / "local-dir").mkdir()
    (root / "local-dir/child").write_bytes(b"child")
    for server, item in [(a, "alpha"), (b, "beta")]:
        (server / "right/same/sub").mkdir(parents=True)
        (server / "right/same" / item).write_bytes(item.encode())
    password = secrets.token_hex(16)
    auth = DummyAuthorizer()
    auth.add_user("test", password, str(c / "right"), perm="elradfmwMT")
    FTPHandler.authorizer = auth
    ftp = FTPServer(("127.0.0.1", 0), FTPHandler)
    logging.getLogger("pyftpdlib").setLevel(logging.WARNING)
    stop = threading.Event()

    def serve():
        while not stop.is_set():
            ftp.serve_forever(timeout=.05, blocking=False, handle_exit=False)

    thread = threading.Thread(target=serve, daemon=True)
    thread.start()
    try:
        async with backend("sftp", a) as first, backend("sftp", b) as second:
            first.disconnect_fixture = True
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="server-copy-test",
                       TEST_PASS=",".join([first.password, second.password, password]),
                       TEST_PORTS=f"{first.port},{second.port},{ftp.socket.getsockname()[1]}")
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 75) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
    finally:
        stop.set()
        thread.join()
        ftp.close_all()
    for folder in [a / "right", b / "right/received", c / "right/received"]:
        for name, data in files.items():
            assert (folder / name).read_bytes() == data
        assert (folder / "tree/sub/leer").is_dir()
    assert (root/"child").read_bytes()==(root/"local-dir/child").read_bytes()==b"child"
    assert (a/"right/child").read_bytes()==b"child" and (a/"right/local.bin").read_bytes()==b"local"
    assert (b/"right/same/crumb").read_bytes()==b"crumb" and not (a/"right/same/crumb").exists()
    assert (a / "right/received/ftp.bin").read_bytes() == (c / "right/ftp.bin").read_bytes()
    assert not (b / "right/received/cancel").exists()
    assert (a / "right/cancel").read_bytes() == b"source"
    assert (a / "right/existing").read_bytes() == b"new" and (b / "right/received/existing").read_bytes() == b"old"
    assert (a / "right/drop").stat().st_size == 1048576 and not (b / "right/received/drop").exists()
    assert not (b / "right/received/ftp.bin").exists()
    assert (b/"right/received/deep/data").read_bytes()==files["data"]
    other = b / "right/other"
    assert (other / "local.bin").read_bytes() == b"local"
    assert (other / "local-dir/child").read_bytes() == b"child"
    assert (other / "data").read_bytes() == files["data"]
    assert (other / "tree/sub/Grüße hier").read_bytes() == files["tree/sub/Grüße hier"]
    assert not (b / "right/received/local.bin").exists()
    for server in [a, b]:
        for item in ["alpha", "beta"]:
            assert (server / "right/same" / item).read_bytes() == item.encode()
    print("PASS two remote panels, original and copied bytes")
    print("PASS SFTP to SFTP, SFTP to FTP, FTP to SFTP, exact trees and bytes")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
