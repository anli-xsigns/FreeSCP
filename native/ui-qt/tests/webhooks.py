"""HTTPS requests to one local ephemeral receiver. No user profile or external endpoints."""
import hashlib
import json
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

requests=[]

class Receiver(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass

    def do_POST(self):
        body=self.rfile.read(int(self.headers["Content-Length"]))
        requests.append((self.path,json.loads(body)))
        if self.path=="/slow":
            time.sleep(2.6)
        self.send_response(302 if self.path=="/redirect" else 503 if self.path=="/fail" else 204)
        if self.path=="/redirect":
            self.send_header("Location",base+"/other")
        self.end_headers()

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    (root/"left").mkdir()
    (root/"right").mkdir()
    (root/"left/private-file").write_text("secret-marker")
    (root/"Receiver").mkdir()
    store=root/"Receiver/WinSCP.ini"
    key=root/"key.pem"
    cert=root/"ca.pem"
    config=root/"test.cnf"
    config.write_text("[req]\nprompt=no\ndistinguished_name=dn\nx509_extensions=extensions\n"
                      "[dn]\nCN=127.0.0.1\n[extensions]\nsubjectAltName=IP:127.0.0.1\n"
                      "basicConstraints=critical,CA:TRUE\nextendedKeyUsage=serverAuth\n")
    subprocess.run(["openssl","req","-newkey","rsa:2048","-nodes","-x509","-days","1","-config",config,
                    "-keyout",key,"-out",cert],check=True,stdout=-3,stderr=-3)
    server=ThreadingHTTPServer(("127.0.0.1",0),Receiver)
    base=f"https://127.0.0.1:{server.server_port}"
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert,key)
    server.socket=ctx.wrap_socket(server.socket,server_side=True)
    threading.Thread(target=server.serve_forever,daemon=True).start()
    env=dict(PATH=os.environ["PATH"],HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             XDG_CONFIG_HOME=str(root),QT_QPA_PLATFORM="offscreen",FREESCP_KEYCHAIN="off",
             WINSCP_SETTINGS_ORG="Receiver")
    uid="cb077b33-5783-4c42-a99a-88b784ec514c"

    def call(*args):
        result=subprocess.run([sys.argv[1],"--sync","Pair",*args],env=env,capture_output=True,timeout=14)
        assert not result.returncode and b"secret-marker" not in result.stderr+result.stdout, result.stderr[:180]
        return json.loads(result.stdout)

    def exercise(path,count,enabled=True,auth=False,events="success",rules=False):
        requests.clear()
        store.write_text(f"[webhook]\nurl={base}{path}\nenabled={str(enabled).lower()}\n"
                         f"auth={str(auth).lower()}\nevents={events}\n[syncProfiles]\n"
                         f"{uid}\\name=Pair\n{uid}\\refs=local, local\n"
                         f"{uid}\\left={root}/left\n{uid}\\right={root}/right\n")
        if rules:
            target=hashlib.sha256((base+path).encode()).hexdigest()
            entries=[dict(profile=profile,event="success",enabled=True,notice=True,tone=1,target=target)
                     for profile in ("*", "syncProfiles/"+uid)]
            with store.open("a") as out:
                out.write("[automation]\nnotificationRules="+json.dumps(json.dumps(entries))+"\n")
        plan=call()
        assert not requests
        result=call("--execute",plan["plan"])
        assert result["status"] in ("changed","unchanged")
        assert len(requests)==count,(path,len(requests),count)
        assert (root/"right/private-file").read_text()=="secret-marker"
        if count:
            assert len({r["eventId"] for _,r in requests})==1
            for target,event in requests:
                assert path==target and set(event)=={"eventId","runId","time","status"}
                assert event["status"]==result["status"]
                assert "private-file" not in str(event) and "secret-marker" not in str(event)
        if rules:
            assert b"notice=1" in store.read_bytes() and b"tone=1" in store.read_bytes()
        if enabled and events=="success":
            outcome={"/ok":"sent","/redirect":"redirect","/locked":"locked","/untrusted":"certificate"}.get(path,"failed")
            assert ("last="+outcome).encode() in store.read_bytes(),path

    exercise("/disabled",0,False)
    exercise("/filtered",0,events="failure")
    exercise("/locked",0,auth=True)
    exercise("/ok",1)
    exercise("/redirect",1)
    exercise("/ok",1,rules=True)
    exercise("/fail",3,rules=True)
    exercise("/slow",3)
    cert.rename(root/"untrusted.pem")
    exercise("/untrusted",0)
    server.shutdown()
    print("PASS opt-in, filters, privacy, protected credentials, TLS rejection, redirects, HTTP 503 and timeout")
