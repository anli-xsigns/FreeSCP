"""HTTPS requests to one local ephemeral receiver. No user profile or external endpoints."""
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

requests=[]

class Receiver(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass

    def do_POST(self):
        body=self.rfile.read(int(self.headers["Content-Length"]))
        requests.append((self.path,body))
        self.send_response(302 if self.path=="/redirect" else 503 if self.path=="/fail" else 204)
        if self.path=="/redirect":
            self.send_header("Location",base+"/other")
        self.end_headers()

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    base="https://127.0.0.1:1"
    def run(phase):
        env=dict(PATH=os.environ["PATH"], HOME=str(root), CFFIXED_USER_HOME=str(root),
                 XDG_CONFIG_HOME=str(root), SYNC_ROOT=str(root), QT_QPA_PLATFORM="offscreen",
                 FREESCP_KEYCHAIN="off", FREESCP_LANGUAGE="en_US", FREESCP_LOG_DIR=str(root),
                 WINSCP_UITEST="crash-test|"+phase, RECEIVER=base)
        result=subprocess.run([sys.argv[1]],env=env,capture_output=True,timeout=20)
        if phase in ("off","mark"):
            assert result.returncode==86,(phase,result.stderr[-400:])
        else:
            assert result.returncode==0 and b"PASS" in result.stderr,(phase,result.stderr[-400:])

    run("off")
    reports=root/"crash-reports"
    assert not reports.exists()
    run("enable")
    (reports/"1.2.3-888-abc123").write_bytes(b"Aprivate-marker")
    run("mark")
    run("save")
    saved=next(root.glob("*.txt")).read_bytes()
    if "--offline" in sys.argv:
        run("cancel")
        run("discard")
        sys.exit(0)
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
    run("cancel")
    run("discard")
    run("mark")
    assert not requests
    for i,phase in enumerate(("fail","redirect","send"),1):
        run(phase)
        assert len(requests)==i and requests[-1]==("/"+phase,saved),phase
    server.shutdown()
    print("PASS opt-in, preview, local save, cancel, discard, 503, redirect, confirmed HTTPS")
