"""Requires disposable loopback Nextcloud with alpha and beta, NC_PORT + NC_SECRET."""
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
import os,sys,tempfile,subprocess,threading,secrets,base64,urllib.request as http

class Dav(BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def log_message(self,*a):
        pass
    def reply(self,code,body=b"",mime="application/xml"):
        self.send_response(code)
        self.send_header("DAV","1,2")
        self.send_header("Allow","GET, PROPFIND, OPTIONS")
        self.send_header("Content-Type",mime)
        self.send_header("Content-Length",str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def do_OPTIONS(self):
        self.reply(200)
    def do_GET(self):
        if self.path!="/plain":
            return self.reply(404)
        self.reply(200,b"plain","application/octet-stream")
    def do_PROPFIND(self):
        self.rfile.read(int(self.headers.get("Content-Length","0")))
        def row(path,kind):
            return f"""<d:response><d:href>{path}</d:href><d:propstat><d:prop>
             <d:resourcetype>{kind}</d:resourcetype><d:getcontentlength>5</d:getcontentlength>
             <d:getlastmodified>Tue, 12 May 2020 10:00:00 GMT</d:getlastmodified></d:prop>
             <d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>"""
        body=row("/","<d:collection/>") if self.path=="/" else ""
        body+=row("/plain","")
        self.reply(207,('<d:multistatus xmlns:d="DAV:">'+body+'</d:multistatus>').encode())

port=int(os.environ["NC_PORT"])
secret=os.environ["NC_SECRET"]
password="Fsc!"+secrets.token_hex(14)+"Z7"
name="item-"+secrets.token_hex(6)+".txt"
for user in ("alpha","beta"):
    auth=base64.b64encode((user+":"+secret).encode()).decode()
    req=http.Request(f"http://127.0.0.1:{port}/remote.php/dav/files/{user}/{name}",method="PUT",
                     data=b"original",headers={"Authorization":"Basic "+auth,"If-None-Match":"*"})
    assert http.urlopen(req,timeout=15).status==201
with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(("127.0.0.1",0),Dav) as server:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",NC_PORT=str(port),NC_SECRET=secret,
             NC_PATH=name,NC_PWD=password,PLAIN_PORT=str(server.server_port),
             WINSCP_UITEST="nextcloud-test",DASH_SHOT=os.getenv("DASH_SHOT",""))
    result=subprocess.run([sys.argv[1]],env=env,timeout=100,stdout=-1,stderr=-2)
    for value in (password,secret,"/s/"):
        assert value.encode() not in result.stdout
    print(result.stdout.decode()[-380:],flush=True)
    assert result.returncode==0 and b"PASS" in result.stdout
    cli=Path(sys.argv[1]).with_name("freescp-bridge-cli")
    result=subprocess.run([cli,"host=127.0.0.1","proto=dav","port="+env["PLAIN_PORT"],"user=test","pass=test",
                           "--","get|/plain|"+str(root)],env=env,timeout=25,stdout=-1,stderr=-2)
    assert result.returncode==0 and (root/"plain").read_bytes()==b"plain",result.stdout[-350:]
    print("PASS plain WebDAV engine download")
    server.shutdown()
