"""Interleave two loopback FTP destinations inside the same process."""
import logging
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.ioloop import IOLoop
from pyftpdlib.servers import FTPServer


def listen(path, loop):
    class Handler(FTPHandler):
        authorizer = DummyAuthorizer()

    path.mkdir()
    Handler.authorizer.add_user("test", "test", str(path), perm="elrw")
    return FTPServer(("127.0.0.1", 0), Handler, ioloop=loop)


def check(root):
    loop = IOLoop()
    folders = [root/"first", root/"second"]
    servers = [listen(folder, loop) for folder in folders]
    ports = [str(s.socket.getsockname()[1]) for s in servers]
    stop = threading.Event()

    def serve():
        while not stop.is_set():
            servers[0].serve_forever(timeout=0.05, blocking=False)

    thread = threading.Thread(target=serve, daemon=True)
    thread.start()
    try:
        env = dict(HOME=str(root), CFFIXED_USER_HOME=str(root), FREESCP_KEYCHAIN="off",
                   WINSCP_INI=str(root/"test.ini"), FREESCP_LOG_DIR=str(root/"logs"))
        for i in range(5):
            paths = [root/f"item{i}-{j}" for j in range(2)]
            for j, path in enumerate(paths):
                path.write_bytes(bytes([65+i*2+j])*524288)
            subprocess.run([sys.argv[1], "proto=ftp", "user=test", "pass=test", "port="+ports[0],
                            "--", "pair|"+"|".join(map(str, paths))+"|"+ports[1]],
                           env=env, timeout=25, check=True)
            for j, folder in enumerate(folders):
                assert (folder/paths[j].name).read_bytes()==paths[j].read_bytes()
                assert not (folder/paths[1-j].name).exists()
    finally:
        stop.set()
        thread.join()
        loop.close()
    print("PASS five parallel FTP pairs, distinct destinations and bytes")


logging.disable(logging.INFO)
with tempfile.TemporaryDirectory() as tmp:
    check(Path(tmp))
