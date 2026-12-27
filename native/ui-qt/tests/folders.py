"""Two launches, real login list, isolated FTP server and settings."""
import os,sys,tempfile,threading,subprocess
from pathlib import Path
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer

with tempfile.TemporaryDirectory() as tmp:
    home=Path(tmp).resolve()
    (home/".sync-test").touch()
    for folder in ("local","start","server","server/remote","server/base"):
        path=home/folder
        path.mkdir()
        (path/"marker").touch()
    FTPHandler.authorizer=DummyAuthorizer()
    FTPHandler.authorizer.add_user("user","fixture",str(home/"server"),perm="elr")
    server=FTPServer(("127.0.0.1",0),FTPHandler)
    stop=threading.Event()
    def serve():
        while not stop.is_set():
            server.serve_forever(timeout=0.05,blocking=False,handle_exit=False)
    thread=threading.Thread(target=serve)
    thread.start()
    try:
        for mode in ("seed","restart"):
            env=dict(HOME=str(home),CFFIXED_USER_HOME=str(home),PATH="/usr/bin:/bin",
                     FREESCP_KEYCHAIN="off",SYNC_ROOT=str(home),QT_QPA_PLATFORM="offscreen",
                     WINSCP_SETTINGS_ORG="folder-test",WINSCP_UITEST="folders|"+mode,
                     TEST_PORT=str(server.socket.getsockname()[1]))
            subprocess.run([sys.argv[1]],env=env,check=True,timeout=50)
    finally:
        stop.set()
        thread.join()
        server.close_all()
