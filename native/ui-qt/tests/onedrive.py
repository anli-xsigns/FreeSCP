"""Microsoft identity, Graph and pre-authorized URLs on one loopback fixture."""
import os, subprocess, sys, tempfile, threading, json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit, parse_qs, unquote

folder=None
short=True
uploads={}
samples={"tiny":b"a\0b","multi":bytes(range(256))*14000}

class Graph(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass

    def reply(self,status,obj=b"",url=None,extra=0):
        body=obj if isinstance(obj,bytes) else json.dumps(obj).encode()
        self.send_response(status)
        if url:
            self.send_header("Location",url)
        self.send_header("Content-Length",str(len(body)+extra))
        self.end_headers()
        self.wfile.write(body)

    def serve(self):
        global folder,short
        path=unquote(urlsplit(self.path).path)
        auth=self.headers.get("Authorization")
        data=self.rfile.read(int(self.headers.get("Content-Length",0)))
        if path.endswith("/token"):
            args=parse_qs(data.decode())
            assert not auth and len(args["code_verifier"][0])==43
            return self.reply(200,{"access_token":"SECRET-"+args["code"][0]})
        def item(name,id,size=None):
            obj={"name":name,"id":id,"eTag":'"v1"'}
            if size is None:
                obj["folder"]={}
            else:
                obj.update(file={},size=size)
            return obj
        if path.startswith("/files/"):
            assert not auth
            key=path.split("/")[-1]
            if self.command=="GET":
                if short:
                    short=False
                    return self.reply(200,b"x",extra=6)
                return self.reply(200,key.encode())
            previous=uploads.get(key,b"")
            total=len(samples[key])
            end=len(previous)+len(data)
            assert self.headers["Content-Range"]==f"bytes {len(previous)}-{end-1}/{total}"
            uploads[key]=previous+data
            if end<total:
                return self.reply(202,{"nextExpectedRanges":[str(end)+"-"]})
            return self.reply(201,item(key,key,end))
        assert auth in ("Bearer SECRET-business","Bearer SECRET-private")
        drive=auth.split("-")[1]
        if path=="/v1.0/me":
            return self.reply(200,{"id":drive,"userPrincipalName":drive+"@example.invalid"})
        if path=="/v1.0/me/drive":
            return self.reply(200,{"id":drive,"name":"Files","driveType":drive})
        prefix="/v1.0/drives/"+drive+"/"
        assert path.startswith(prefix)
        route=path[len(prefix):]
        report=item("report","r",len(drive))
        if self.command=="GET":
            if route=="items/r/content":
                return self.reply(302,url="https://fixture.invalid/files/"+drive)
            if route=="items/r":
                return self.reply(200,report)
            if route=="items/sub/children" or "skip=" in self.path:
                return self.reply(200,{"value":[item("nested","n",0)]})
            assert route=="root/children"
            rows=[report,item("dir","sub")]
            if folder:
                rows.append(folder)
            return self.reply(200,{"value":rows,"@odata.nextLink":"https://graph.microsoft.com"+path+"?skip=2"})
        if self.command=="DELETE":
            assert route=="items/test" and self.headers["If-Match"]=='"v1"' and drive=="private"
            folder=None
            return self.reply(204)
        body=json.loads(data)
        if route.endswith("/createUploadSession"):
            name=body["item"]["name"]
            assert drive=="private" and body["item"]["@microsoft.graph.conflictBehavior"]=="fail"
            if name in uploads:
                return self.reply(409)
            return self.reply(200,{"uploadUrl":"https://fixture.invalid/files/"+name})
        if body["name"] in ("forbidden","expired"):
            return self.reply(403 if body["name"]=="forbidden" else 401)
        assert drive=="private"
        if self.command=="PATCH":
            assert self.headers["If-Match"]=='"v1"' and route=="items/test"
        folder=item(body["name"],"test")
        self.reply(200 if self.command=="PATCH" else 201,folder)
    do_GET=do_PUT=do_DELETE=do_POST=do_PATCH=serve

with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(("127.0.0.1",0),Graph) as server:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    for key,value in samples.items():
        (root/key).write_bytes(value)
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",DRIVE_TEST_PORT=str(server.server_port),
             WINSCP_UITEST="onedrive-test",DASH_SHOT=os.getenv("DASH_SHOT",""))
    result=subprocess.run([sys.argv[1]],env=env,timeout=40,stdout=-1,stderr=-2)
    assert b"SECRET-" not in result.stdout
    print(result.stdout.decode()[-500:],flush=True)
    assert result.returncode==0 and b"PASS" in result.stdout
    assert all(b"SECRET-" not in p.read_bytes() for p in root.rglob("*") if p.is_file())
    assert uploads==samples and folder is None
    server.shutdown()
