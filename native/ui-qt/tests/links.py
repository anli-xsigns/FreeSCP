"""Exercise LaunchServices on the disposable macOS guest."""
import asyncio
from pathlib import Path
import subprocess
import sys
import threading
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer
from sync_servers import backend


async def wait(name):
    for _ in range(400):
        if (root/name).exists():
            return
        await asyncio.sleep(.05)
    raise AssertionError(name)


async def run():
    app=Path(sys.argv[1]).parents[2]
    def launch(url):
        subprocess.run(["open","-a",app,url],check=True)
    (root/"right/a b").mkdir(parents=True)
    (root/"right/ftp folder").mkdir()
    async with backend("sftp",root) as server:
        (root/"server").write_text(server.password)
        auth=DummyAuthorizer()
        auth.add_user("test",server.password,str(root/"right"),perm="elr")
        FTPHandler.authorizer=auth
        ftp=FTPServer(("127.0.0.1",0),FTPHandler)
        stop=threading.Event()
        def serve():
            while not stop.is_set():
                ftp.serve_forever(timeout=.05,blocking=False,handle_exit=False)
        worker=threading.Thread(target=serve,daemon=True)
        worker.start()
        launch(f"sftp://test@127.0.0.1:{server.port}/a%20b")
        await wait("started")
        await wait("first")
        launch(f"sftp://test:rejected@127.0.0.1:{server.port}/")
        await asyncio.sleep(1)
        assert not (root/"cancel").exists()
        launch(f"sftp://test@127.0.0.1:{server.port}/cancel")
        await wait("cancel")
        launch(f"ftp://127.0.0.1:{ftp.socket.getsockname()[1]}/ftp%20folder")
        await wait("complete")
        stop.set()
        worker.join(2)
        assert not worker.is_alive()
        ftp.close_all()
        print("PASS native URL events, cold SFTP, password rejection, cancellation, FTP and decoded folders")


root=Path.cwd().resolve()/"profile"
assert root==Path("/private/tmp/fixture/profile")
root.mkdir()
(root/".sync-test").touch()
asyncio.run(run())
