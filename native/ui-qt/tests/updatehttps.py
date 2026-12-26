"""Check the packaged Qt TLS backend with a local disposable trust anchor."""
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler,HTTPServer

class Catalog(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.end_headers()
        self.wfile.write(b'{"tag_name":"v0.0.1"}')

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    key=root/"key.pem"
    cert=root/"ca.pem"
    config=root/"test.cnf"
    config.write_text("[req]\nprompt=no\ndistinguished_name=dn\nx509_extensions=extensions\n"
                      "[dn]\nCN=127.0.0.1\n[extensions]\nsubjectAltName=IP:127.0.0.1\n"
                      "basicConstraints=critical,CA:TRUE\nextendedKeyUsage=serverAuth\n")
    subprocess.run(["openssl","req","-newkey","rsa:2048","-nodes","-x509","-days","1","-config",config,
                    "-keyout",key,"-out",cert],check=True,stdout=-3,stderr=-3)
    with HTTPServer(("127.0.0.1",0),Catalog) as server:
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(cert,key)
        server.socket=ctx.wrap_socket(server.socket,server_side=True)
        threading.Thread(target=server.serve_forever,daemon=True).start()
        env=dict(PATH=os.environ["PATH"],HOME=tmp,CFFIXED_USER_HOME=tmp,XDG_CONFIG_HOME=tmp,
                 QT_QPA_PLATFORM="offscreen",FREESCP_KEYCHAIN="off",WINSCP_NO_AUTOLOGIN="1",
                 WINSCP_UITEST="wait|4500",FREESCP_TEST_CA=str(cert),
                 WINSCP_UPDATE_URL=f"https://127.0.0.1:{server.server_port}/latest")
        result=subprocess.run(sys.argv[1:],env=env,capture_output=True,timeout=60)
        assert not result.returncode and b"[update] latest=0.0.1 current=" in result.stderr,result.stderr[-450:]
        server.shutdown()
        print("PASS local HTTPS catalog")
