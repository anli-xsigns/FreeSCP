"""Loopback only. Test executable redirects requests at compile-time test hooks."""
import json, os, subprocess, sys, tempfile, threading
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlsplit

class Cloud(BaseHTTPRequestHandler):
    def log_message(self,*args): pass
    def answer(self,value,code=200,**headers):
        body=value if isinstance(value,bytes) else json.dumps(value).encode()
        self.send_response(code)
        self.send_header("Content-Length",str(len(body)))
        for key,val in headers.items(): self.send_header(key.replace("_","-"),val)
        self.end_headers()
        self.wfile.write(body)

    def handle_request(self):
        u=urlsplit(self.path)
        self.route=unquote(u.path)
        self.params={k:v[0] for k,v in parse_qs(u.query).items()}
        self.body=self.rfile.read(int(self.headers.get("Content-Length",0)))
        if self.route in ("/token","/oauth2/token"):
            form=parse_qs(self.body.decode())
            assert len(form["code_verifier"][0])==43
            assert form["redirect_uri"][0].startswith("http://127.0.0.1:")
            return self.answer(dict(access_token="PRIVATE-"+form["code"][0]))
        self.user=self.headers["Authorization"].split("PRIVATE-")[1]
        if self.route=="/v1/userinfo": return self.answer(dict(sub=self.user,email=self.user+"@example.invalid"))
        self.service()
    do_GET=do_DELETE=do_POST=do_PATCH=handle_request

def run(handler,name,verify):
    with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(("127.0.0.1",0),handler) as server:
        threading.Thread(target=server.serve_forever,daemon=True).start()
        root=Path(tmp).resolve();tmp=str(root);(root/".sync-test").touch()
        for file in ("new","Ä #+.txt"): (root/file).write_bytes(b"a\0b")
        (root/"large").write_bytes(b"z"*(5*1024*1024))
        env=dict(PATH="/usr/bin:/bin",HOME=tmp,CFFIXED_USER_HOME=tmp,SYNC_ROOT=tmp,
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",CLOUD_TEST_PORT=str(server.server_port),
                 WINSCP_UITEST=name+"-test",DASH_SHOT=os.getenv("DASH_SHOT",""))
        p=subprocess.run([sys.argv[1]],env=env,timeout=50,stdout=-1,stderr=-2)
        assert b"PRIVATE-" not in p.stdout
        print(p.stdout.decode()[-550:],flush=True)
        assert not p.returncode and b"PASS" in p.stdout
        assert all(b"PRIVATE-" not in p.read_bytes() for p in root.rglob("*") if p.is_file())
        verify(root)
        server.shutdown()
