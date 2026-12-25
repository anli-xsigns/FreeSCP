"""Use a private settings store and the project's loopback transfer fixtures."""
import asyncio
from pathlib import Path
import os
import sys
import tempfile
import threading
from datetime import datetime, timezone
from sync_servers import backend, metadata, docker

app = str(Path(sys.argv[1]).resolve())
stamps = [int(datetime(2026, m, d, 12, 15, tzinfo=timezone.utc).timestamp())
          for m, d in [(1, 15), (3, 28), (3, 30), (7, 15)]]


async def exercise(root, protocol, port, password):
    for step in ["set", "read", "standard", "reset"]:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", TZ="Europe/Berlin",
                   SYNC_ROOT=str(root), WINSCP_QUERY_ANSWER="Connect Once", SYNC_PASSWORD=password,
                   SYNC_PORT=str(port), SYNC_PROTOCOL=protocol, WINSCP_UITEST="time-test|" + step)
        child = await asyncio.create_subprocess_exec(app, env=env)
        try:
            assert await asyncio.wait_for(child.wait(), 30) == 0, (protocol, step)
        finally:
            if child.returncode is None:
                child.kill()
                await child.wait()


async def run(root, protocol):
    (root / ".sync-test").touch()
    remote = root / "right"
    remote.mkdir()
    for i, stamp in enumerate(stamps):
        file = remote / str(i)
        file.write_bytes(b"fixture")
        os.utime(file, (stamp, stamp))
    original = metadata(remote)
    if protocol == "ftp":
        from pyftpdlib.authorizers import DummyAuthorizer
        from pyftpdlib.handlers import FTPHandler
        from pyftpdlib.servers import FTPServer
        auth = DummyAuthorizer()
        auth.add_user("test", "fixture", str(remote), perm="elr")
        FTPHandler.authorizer = auth
        server = FTPServer(("127.0.0.1", 0), FTPHandler)
        stop = threading.Event()

        def serve():
            while not stop.is_set():
                server.serve_forever(timeout=.05, blocking=False, handle_exit=False)

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        try:
            await exercise(root, protocol, server.socket.getsockname()[1], "fixture")
        finally:
            stop.set()
            thread.join()
            server.close_all()
    else:
        async with backend(protocol, root) as server:
            server.before()
            attrs = server.remote_attributes()
            await exercise(root, protocol, server.port, server.password)
            if protocol == "scp":
                # POSIX listing with no numeric offset, in this disposable container only.
                docker("exec", "-i", server.container, "sh", "-c",
                       "cat >/usr/local/bin/ls && chmod 755 /usr/local/bin/ls",
                       data=b"""#!/bin/sh
/bin/ls "$@" | sed 's/ +0000 / LOCAL /g'
""")
                await exercise(root, "wall", server.port, server.password)
            assert server.remote_attributes() == attrs
    assert metadata(remote) == original
    print("PASS timestamps and untouched server", protocol)


for protocol in sys.argv[2:]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(), protocol))
