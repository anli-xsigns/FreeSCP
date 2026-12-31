"""Check native names and overwrite policy with isolated loopback servers."""
import asyncio
import logging
import os
from pathlib import Path
import sys
import tempfile
import threading
import time

from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.ioloop import IOLoop
from pyftpdlib.servers import FTPServer
from sync_servers import backend


async def run(root, proto, port, password, *commands):
    env = dict(HOME=str(root), CFFIXED_USER_HOME=str(root), WINSCP_INI=str(root/"test.ini"),
               FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", WINSCP_QUERY_ANSWER="Connect Once")
    p = await asyncio.create_subprocess_exec(
        sys.argv[1], "proto="+proto, "port="+str(port), "user=test", "pass="+password,
        "utf8=on", "--", *commands, env=env, stdout=-1, stderr=-2)
    out = (await asyncio.wait_for(p.communicate(), 40))[0]
    assert p.returncode == 0, out[-520:]


async def main(root):
    remote, local = root/"right", root/"left"
    remote.mkdir()
    local.mkdir()
    (root/".sync-test").touch()
    names = ("a:x.txt", "b:x.txt", "a\\x.txt")
    async with backend("sftp", root) as server:
        for name in names:
            (local/name).write_text(name)
        await run(root, "sftp", server.port, server.password, *("put|"+str(local/n)+"|/" for n in names))
        for n in names:
            assert (remote/n).read_text() == n, n
            (local/n).unlink()
        await run(root, "sftp", server.port, server.password, *("get|/"+n+"|"+str(local) for n in names))
        for n in names:
            assert (local/n).read_text() == n, n
        print("PASS SFTP colon and backslash round trip", flush=True)

    class Handler(FTPHandler):
        authorizer = DummyAuthorizer()

    Handler.authorizer.add_user("test", "test", str(remote), perm="elr")
    ftp = FTPServer(("127.0.0.1", 0), Handler, ioloop=IOLoop())
    port = ftp.socket.getsockname()[1]
    stop = threading.Event()

    def serve():
        while not stop.is_set():
            ftp.serve_forever(timeout=0.05, blocking=False)

    thread = threading.Thread(target=serve, daemon=True)
    thread.start()
    try:
        now = int(time.time()) - 3600
        for delta in (-86400, 86400):
            names = ("plain.txt", "Grüße.txt")
            for n in names:
                for folder, body, stamp in ((remote, "remote", now), (local, "mine", now+delta)):
                    (folder/n).write_text(body+n)
                    os.utime(folder/n, (stamp, stamp))
            await run(root, "ftp", port, "test", "set|newer=1|time=1",
                      *("get|/"+n+"|"+str(local) for n in names))
            for n in names:
                path = local/n
                assert path.read_text() == ("mine" if delta>0 else "remote")+n, (n, delta, path.read_text())
                assert abs(path.stat().st_mtime - max(now, now+delta)) <= 1, (n, path.stat().st_mtime, now)
            print("PASS FTP ASCII and UTF-8, time delta", delta)
    finally:
        stop.set()
        thread.join()
        ftp.close_all()


logging.disable(logging.INFO)
with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(main(Path(tmp)))
