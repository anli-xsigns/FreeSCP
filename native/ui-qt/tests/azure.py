"""Container-only Azure REST double, no credentials or cloud access."""
import os, subprocess, sys, tempfile, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit, parse_qs, unquote
from xml.sax.saxutils import escape

files = {"/one/docs/report": b"a\0b", "/two/docs/report": b"elsewhere"}
short = True
race = False

class Storage(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def respond(self, code, body=b"", length=None):
        self.send_response(code)
        self.send_header("Content-Length",str(len(body) if length is None else length))
        self.send_header("ETag",'"v2"' if race and self.key=="/one/docs/report" else '"v1"')
        self.end_headers()
        if self.command!="HEAD":
            self.wfile.write(body)

    def serve(self):
        global short, race
        url=urlsplit(self.path)
        self.key=k=unquote(url.path)
        q=parse_qs(url.query)
        if q.get("sig")!=["PRIVATE-SAS"] or k.endswith("denied"):
            return self.respond(403)
        if "comp" in q:
            assert q["restype"]==["container"] and q["delimiter"]==["/"]
            prefix=q["prefix"][0]
            marker=""
            folder=""
            if prefix=="docs/sub/":
                size=4
            elif k=="/two":
                size=9
            elif "marker" in q:
                assert q["marker"]==["+/="]
                size=0
            else:
                size=3
                folder="<BlobPrefix><Name>docs/sub/</Name></BlobPrefix>"
                marker="+/="
            name=escape(prefix+("report" if size else "empty"))
            return self.respond(200, f"""<EnumerationResults><Blobs>{folder}<Blob><Name>{name}</Name>
                <Properties><Etag>v1</Etag><Content-Length>{size}</Content-Length></Properties>
                </Blob></Blobs><NextMarker>{marker}</NextMarker></EnumerationResults>""".encode())
        if self.command=="HEAD":
            return self.respond(200 if k in files else 404)
        if k in files:
            assert self.headers.get("If-Match")=='"v1"'
        else:
            assert self.headers.get("If-None-Match")=="*"
        if self.command=="GET":
            if short:
                short=False
                return self.respond(200,b"a",3)
            return self.respond(200,files[k])
        if self.command=="DELETE":
            assert k=="/one/docs/empty"
            del files[k]
            return self.respond(202)
        if k=="/one/docs/report":
            assert not race
            race=True
            return self.respond(412)
        assert self.headers["x-ms-blob-type"]=="BlockBlob"
        files[k]=self.rfile.read(int(self.headers["Content-Length"]))
        return self.respond(201)
    do_GET=do_PUT=do_HEAD=do_DELETE=serve

with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(("127.0.0.1",0),Storage) as server:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    (root/"empty").touch()
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",AZURE_TEST_PORT=str(server.server_port),
             WINSCP_UITEST="azure-test",DASH_SHOT=os.getenv("DASH_SHOT",""))
    result=subprocess.run([sys.argv[1]],env=env,timeout=35,stdout=-1,stderr=-2)
    assert b"PRIVATE-SAS" not in result.stdout
    print(result.stdout.decode()[-450:],flush=True)
    assert result.returncode==0 and b"PASS" in result.stdout
    assert all(b"PRIVATE-SAS" not in p.read_bytes() for p in root.rglob("*") if p.is_file())
    assert race and files=={"/one/docs/report":b"a\0b","/two/docs/report":b"elsewhere","/one/docs/new #+.txt":b"a\0b"}
    server.shutdown()
