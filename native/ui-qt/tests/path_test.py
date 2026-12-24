"""Run with pyftpdlib and the executable built with -DFREESCP_PANEL_TESTS=ON."""
from pathlib import Path
import os
import subprocess
import sys
import logging
import tempfile
import threading
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer

logging.basicConfig(level=logging.WARNING)
with tempfile.TemporaryDirectory() as temp:
    root = Path(temp).resolve()
    for folder in [root, root / "server"]:
        (folder / "Ü Test/Ü Test/Bilder").mkdir(parents=True)
        (folder / "file").touch()
    FTPHandler.authorizer = DummyAuthorizer()
    FTPHandler.authorizer.add_anonymous(str(root / "server"), perm="el")
    with FTPServer(("127.0.0.1", 0), FTPHandler) as server:
        stop = threading.Event()

        def serve():
            while not stop.is_set():
                server.serve_forever(timeout=0.05, blocking=False, handle_exit=False)

        thread = threading.Thread(target=serve)
        thread.start()
        try:
            subprocess.run([sys.argv[1], root, str(server.socket.getsockname()[1])],
                           env=dict(os.environ, HOME=str(root), QT_QPA_PLATFORM="offscreen"),
                           check=True, timeout=60)
        finally:
            stop.set()
            thread.join()
