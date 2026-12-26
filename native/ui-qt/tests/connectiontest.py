"""Single-connection dialog checks against disposable loopback fixtures."""
import asyncio
from pathlib import Path
import sys
import tempfile
import threading
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    (root/"right").mkdir()
    disconnected=threading.Event()

    class Handler(FTPHandler):
        authorizer=DummyAuthorizer()
        auth_failed_timeout=.1

        def on_login(self, username):
            self.success=True

        def on_disconnect(self):
            if getattr(self,"success",False):
                disconnected.set()

    Handler.authorizer.add_user("test","fixture-only",str(root/"right"),perm="elr")
    ftp=FTPServer(("127.0.0.1",0),Handler)
    stop=threading.Event()

    def serve():
        while not stop.is_set():
            ftp.serve_forever(timeout=.05,blocking=False,handle_exit=False)

    thread=threading.Thread(target=serve,daemon=True)
    thread.start()

    async def silent(reader,writer):
        try:
            await reader.read()
        finally:
            writer.close()

    try:
        async with await asyncio.start_server(silent,"127.0.0.1",0) as stall, backend("sftp",root) as ssh:
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                     SYNC_ROOT=str(root),QT_QPA_PLATFORM="offscreen",FREESCP_KEYCHAIN="off",
                     WINSCP_UITEST="connection-test",TEST_STALL=str(stall.sockets[0].getsockname()[1]),
                     TEST_FTP=str(ftp.socket.getsockname()[1]),TEST_SFTP=str(ssh.port))
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stderr=asyncio.subprocess.PIPE)
            try:
                _,log=await asyncio.wait_for(app.communicate(),45)
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            assert b"fixture-only" not in log and b"invalid-fixture" not in log
            print(log.decode())
            assert app.returncode==0 and disconnected.is_set()
            print("PASS private terminal closed")
    finally:
        stop.set()
        thread.join()
        ftp.close_all()


with tempfile.TemporaryDirectory() as directory:
    asyncio.run(run(Path(directory).resolve()))
