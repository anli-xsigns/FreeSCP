"""Private local, SFTP and FTP panel creation test."""
import asyncio
import os
import sys
import tempfile
import threading
from pathlib import Path
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer
from pyftpdlib.ioloop import IOLoop
from sync_servers import backend


async def run(root, language):
    (root / ".sync-test").touch()
    for name in ("local", "right", "tmp"):
        (root/name).mkdir()
        (root/name/"note.txt").write_text("fixture")
    async with backend("sftp", root) as sftp:
        auth = DummyAuthorizer()
        auth.add_user("test", sftp.password, str(root/"right"), perm="elradfmw")
        FTPHandler.authorizer = auth
        ftp = FTPServer(("127.0.0.1", 0), FTPHandler, ioloop=IOLoop())
        stop = threading.Event()

        def serve():
            while not stop.is_set():
                ftp.serve_forever(timeout=.05, blocking=False, handle_exit=False)

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   TMPDIR=str(root/"tmp"), FREESCP_LANGUAGE=language, SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="create-test",
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
                   SYNC_PASSWORD=sftp.password, SYNC_PORT=str(sftp.port), FTP_PORT=str(ftp.socket.getsockname()[1]),
                   DASH_SHOT=os.getenv("DASH_SHOT",""))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 40) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
            stop.set()
            thread.join(timeout=1)
            ftp.close_all()


for language in ("en", "de_DE"):
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(), language))
