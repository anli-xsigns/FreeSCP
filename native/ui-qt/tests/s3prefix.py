"""Private S3 proxy with paged listings, HEAD, conditional CopyObject and DeleteObject."""
from s3 import Fixture,ThreadingHTTPServer
import hashlib,os,subprocess,sys,tempfile,threading
from pathlib import Path
from urllib.parse import urlsplit,parse_qs,unquote
from xml.sax.saxutils import escape

def tag(data):
    return '"'+hashlib.md5(data).hexdigest()+'"'

class Objects(Fixture):
    def serve(self):
        req=urlsplit(self.path)
        path=unquote(req.path)
        method=self.command
        events.append((method,path))
        if path=="/":
            return self.send("<ListAllMyBucketsResult><Owner><ID>fixture</ID></Owner><Buckets><Bucket><Name>sample</Name><CreationDate>2026-12-25T12:00:00.000Z</CreationDate></Bucket></Buckets></ListAllMyBucketsResult>")
        assert path.startswith("/sample")
        key=path[len("/sample/"):]
        if not key:
            query=parse_qs(req.query)
            prefix=query.get("prefix",[""])[0]
            marker=query.get("marker",[""])[0]
            keys=sorted(k for k in data if k.startswith(prefix) and k>marker)
            if "delimiter" in query:
                items="<CommonPrefixes><Prefix>img/</Prefix></CommonPrefixes>"
                more="false"
            else:
                items="".join(f"<Contents><Key>{escape(k)}</Key><ETag>{tag(data[k])}</ETag><Size>{len(data[k])}</Size></Contents>" for k in keys[:2])
                more="true" if len(keys)>2 else "false"
            return self.send(f"<ListBucketResult><Name>sample</Name><IsTruncated>{more}</IsTruncated>{items}</ListBucketResult>")
        if method=="HEAD":
            if key not in data:
                return self.send(b"",404)
            self.send_response(200)
            self.send_header("Content-Length",str(len(data[key])))
            self.send_header("Content-Type","application/octet-stream")
            self.send_header("x-amz-meta-test","blue")
            self.send_header("ETag",tag(data[key]))
            self.send_header("Last-Modified","Fri, 25 Dec 2026 12:00:00 GMT")
            self.end_headers()
            return
        if method=="PUT":
            source=unquote(self.headers["x-amz-copy-source"]).split("/sample/")[1]
            assert self.headers.get("If-None-Match")=="*" and key not in data
            assert not self.headers.get("x-amz-metadata-directive")
            if case in ("copy","changed-target") and len(copied)==2 and not faults:
                faults.append(key)
                if case=="changed-target":
                    data["new/a"]=b"changed"
                return self.send("<Error><Code>AccessDenied</Code></Error>",403)
            data[key]=data[source]
            copied.append(key)
            if case=="changed-source" and len(copied)==4:
                data["img/a"]=b"changed"
            if case=="integrity" and len(copied)==4:
                data[key]=b"bad"
            return self.send(f"<CopyObjectResult><ETag>{tag(data[key])}</ETag></CopyObjectResult>")
        if method=="DELETE":
            assert len(copied)==4 and self.headers.get("If-Match")==tag(data[key])
            if case=="delete" and len(deleted)==1 and not faults:
                faults.append(key)
                return self.send("<Error><Code>AccessDenied</Code></Error>",403)
            deleted.append(key)
            del data[key]
            return self.send(b"",204)
        raise AssertionError(events[-1])

    do_GET=do_HEAD=do_PUT=do_DELETE=serve

with ThreadingHTTPServer(("127.0.0.1",0),Objects) as server:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    for case in ("preview","duplicate","move","copy","delete","cancel","conflict","changed-target","changed-source","integrity"):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp).resolve()
            (root/".sync-test").touch()
            data={"img/":b"","img/a":b"abc","img/sub/":b"","img/sub/x y":b"xyz","img-old/x":b"stay"}
            if case=="conflict":
                data["new/a"]=b"existing"
            copied,deleted,events,faults=[],[],[],[]
            env=dict(PATH=os.environ["PATH"],HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",TEST_PORT=str(server.server_port),
                     WINSCP_INI=str(root/"engine.ini"),WINSCP_UITEST="s3-test|prefix|"+case)
            proc=subprocess.run([sys.argv[1]],env=env,capture_output=True,timeout=35)
            assert proc.returncode==0 and b"PASS S3 prefix" in proc.stderr,(case,proc.stderr[-550:],events[-6:])
            assert data["img-old/x"]==b"stay"
            if case in ("move","copy","delete","duplicate"):
                assert len(set(copied))==len(copied)==4 and data["new/sub/x y"]==b"xyz"
            if case in ("move","copy","delete"):
                assert len(deleted)==4
            else:
                assert not deleted
            if case=="changed-target":
                assert data["new/a"]==b"changed"
            if case in ("conflict","preview"):
                assert not copied
            print("PASS",case,flush=True)
