"""Exercise the serial native FileZilla transfer path over loopback."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler, TLS_FTPHandler
from pyftpdlib.ioloop import IOLoop
from pyftpdlib.servers import FTPServer


def run(root, mode):
    (root/".sync-test").touch()
    src,dst=root/"local",root/"right"
    src.mkdir()
    dst.mkdir()
    data=bytes(range(256))*2048
    for name in ("up","down","bad","denied","again"):
        (src/name).write_bytes(data[:65536] if name=="down" else data)
        (dst/name).write_bytes(data if name=="down" else bytes(65536) if name=="bad" else data[:65536])
    base=TLS_FTPHandler if mode=="ftps" else FTPHandler
    audit=[]
    drops=[]
    clients=set()

    class Data(base.dtp_handler):
        def handle_read(self):
            super().handle_read()
            if (self.file_obj and self.file_obj.name==str(dst/"again") and
                    self.tot_bytes_received>=32768 and not drops):
                drops.append(True)
                self._resp=("426 test interruption",lambda *a,**k: None)
                self.transfer_finished=False
                self.close()
        handle_read_event=handle_read

    class Handler(base):
        authorizer=DummyAuthorizer()
        dtp_handler=Data
        def on_connect(self):
            clients.add(self)
            audit.append("connect")
            if len(clients)>1:
                audit.append("overlap")

        def on_disconnect(self):
            clients.discard(self)

        def pre_process_command(self,line,cmd,arg):
            if cmd in ("REST","RETR","STOR","APPE"):
                audit.append(line)
                print(line,flush=True)
            return super().pre_process_command(line,cmd,arg)

        def ftp_STOR(self,file,mode="w"):
            if file.endswith("copy-denied"):
                self.respond("552 quota limit")
                return
            return super().ftp_STOR(file,mode)

        def ftp_REST(self,line):
            if audit[-2].endswith("denied"):
                self.respond("502 REST refused")
                return
            return super().ftp_REST(line)

    if mode=="ftps":
        pem=str(root/"test.pem")
        subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1",
                        "-subj","/CN=127.0.0.1","-keyout",pem,"-out",pem],check=True,stderr=subprocess.DEVNULL)
        Handler.certfile=pem
        Handler.tls_control_required=Handler.tls_data_required=True
    Handler.authorizer.add_user("test","test",str(dst),perm="elrw")
    server=FTPServer(("127.0.0.1",0),Handler,ioloop=IOLoop())
    stop=threading.Event()
    def serve():
        while not stop.is_set():
            server.serve_forever(timeout=.05,blocking=False,handle_exit=False)
    thread=threading.Thread(target=serve,daemon=True)
    thread.start()
    try:
        env=dict(PATH="/usr/bin:/bin",TMPDIR=str(root),HOME=str(root),CFFIXED_USER_HOME=str(root),
                 SYNC_PORT=str(server.socket.getsockname()[1]),SYNC_ROOT=str(root),FREESCP_KEYCHAIN="off",
                 QT_QPA_PLATFORM="offscreen",WINSCP_QUERY_ANSWER="Yes",WINSCP_UITEST="ftp-restart-test|"+mode)
        subprocess.run([sys.argv[1]],env=env,check=True,timeout=55)
    finally:
        stop.set()
        thread.join(2)
        server.close_all()
    assert "overlap" not in audit and drops and audit.count("REST 65536")==4, audit
    assert not any("APPE " in cmd or ("STOR " in cmd and cmd.endswith((" denied"," bad"))) for cmd in audit)
    for name in ("up","down","again"):
        assert (src/name).read_bytes()==(dst/name).read_bytes()==data
    assert (dst/"bad").read_bytes()==bytes(65536)
    assert (dst/"denied").read_bytes()==data[:65536]
    assert (dst/"copy").read_bytes()==data and not (dst/"copy-denied").exists()
    assert not list(root.glob("freescp-duplicate-*"))
    assert audit.count("STOR copy")==1
    print("PASS",mode,"verified duplicate, declined, skipped, quota, space and cleanup")
    print("PASS",mode,"REST, full bytes, mismatch, refusal, interruption, retry, one session at a time")


for mode in ("ftp","ftps"):
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp).resolve(),mode)
