"""Measure overlapping payloads on disposable loopback FTP and explicit FTPS servers."""
import logging
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import time
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler, TLS_FTPHandler
from pyftpdlib.ioloop import IOLoop
from pyftpdlib.servers import FTPServer


def run(root, protocol, mode):
    (root/".sync-test").touch()
    down=mode in ("down","cancel")
    local,remote=root/"local",root/"right"
    source,dest=(remote,local) if down else (local,remote)
    for name in ("a","b"):
        for directory in (source,dest):
            (directory/name).mkdir(parents=True)
        (source/name/"same").write_bytes(name.encode()*(2097152 if mode in ("up","down","cancel") else 262144))
    base=TLS_FTPHandler if protocol=="ftps" else FTPHandler
    streams={}
    clients=[]
    logins=[]

    class Data(base.dtp_handler):
        def meter(self):
            if self.file_obj and (self.tot_bytes_received or self.tot_bytes_sent):
                name=Path(self.file_obj.name).parent.name
                interval=streams.setdefault(name,[time.monotonic(),0])
                interval[1]=time.monotonic()

        def handle_read_event(self):
            super().handle_read_event()
            self.meter()

        def handle_write_event(self):
            super().handle_write_event()
            self.meter()

    class Handler(base):
        authorizer=DummyAuthorizer()
        dtp_handler=Data

        def on_connect(self):
            clients.append(self)
            if mode=="reject" and len(clients)>1:
                self.respond("421 Too many connections")
                self.close_when_done()
            if mode=="cert" and len(clients)>1:
                self.ssl_context=Other.get_ssl_context()

        def on_login(self,user):
            logins.append((user,getattr(self,"_ssl_established",False)))

    if protocol=="ftps":
        class Other(TLS_FTPHandler):
            ssl_context=None
        for cls in (Handler,Other):
            pem=str(root/(cls.__name__+".pem"))
            subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1",
                            "-subj","/CN=127.0.0.1","-keyout",pem,"-out",pem],check=True,stderr=subprocess.DEVNULL)
            cls.certfile=pem
        Handler.tls_control_required=Handler.tls_data_required=True
    Handler.authorizer.add_user("test","test",str(remote),perm="elrw")
    server=FTPServer(("127.0.0.1",0),Handler,ioloop=IOLoop())
    stop=threading.Event()

    def serve():
        while not stop.is_set():
            server.serve_forever(timeout=.02,blocking=False,handle_exit=False)
    thread=threading.Thread(target=serve,daemon=True)
    thread.start()
    try:
        env=dict(PATH="/usr/bin:/bin",TMPDIR=str(root),HOME=str(root),CFFIXED_USER_HOME=str(root),
                 SYNC_PORT=str(server.socket.getsockname()[1]),SYNC_ROOT=str(root),FREESCP_KEYCHAIN="off",
                 QT_QPA_PLATFORM="offscreen",WINSCP_QUERY_ANSWER="Yes",WINSCP_UITEST="ftp-restart-test|"+protocol+"|"+mode)
        subprocess.run([sys.argv[1]],env=env,check=True,timeout=55)
    finally:
        stop.set()
        thread.join()
        server.close_all()
        print(protocol, mode, "connections", len(clients), "logins",logins,"payload intervals",streams,flush=True)
    assert all(user=="test" and tls==(protocol=="ftps") for user,tls in logins)
    if mode in ("cert","reject"):
        assert len(clients)==2 and len(logins)==1
    for name in ("a","b"):
        target=dest/name/"same"
        if mode=="cancel" and name=="a":
            assert not target.exists() or target.stat().st_size < (source/name/"same").stat().st_size
        else:
            assert target.read_bytes()==(source/name/"same").read_bytes()
    overlap=min(t[1] for t in streams.values())-max(t[0] for t in streams.values())
    assert len(streams)==2 and (overlap>0)==(mode in ("up","down","cancel")),overlap
    print("PASS",protocol,mode,"overlap seconds",round(overlap,3),flush=True)


logging.basicConfig(level=logging.WARNING)
for case in sys.argv[2:] or ["ftp:up","ftp:down","ftp:cancel","ftp:reject","ftp:server","ftp:global",
                             "ftps:up","ftps:down","ftps:cancel","ftps:cert","ftps:reject"]:
    with tempfile.TemporaryDirectory() as directory:
        run(Path(directory),*case.split(":"))
