"""No external buckets. Fail on any read of the actual object bytes or ACL mutation."""
from s3 import Fixture,ThreadingHTTPServer,Path,os,subprocess,sys,tempfile,threading,urlsplit
from urllib.parse import parse_qs,unquote
import xml.etree.ElementTree as ET

class ObjectServer(Fixture):
    def handle_object(self):
        url=urlsplit(self.path)
        q=parse_qs(url.query,keep_blank_values=True)
        path=url.path
        if "versions" in q:
            if stage=="restricted":
                return self.send("<Error><Code>AccessDenied</Code></Error>",403)
            first=stage=="restore" and "key-marker" not in q
            xml="<ListVersionsResult><IsTruncated>"+("true" if first else "false")+"</IsTruncated>"
            if first:
                xml+="<NextKeyMarker>probe.bin</NextKeyMarker><NextVersionIdMarker>gone</NextVersionIdMarker>"
            if stage!="plain":
                for v in ("v2","gone","v+1"):
                    if stage=="restore" and first==(v=="v+1"):
                        continue
                    kind="DeleteMarker" if v=="gone" else "Version"
                    xml+=f"<{kind}><Key>probe.bin</Key><VersionId>{v}</VersionId><IsLatest>{str(v=='v2').lower()}</IsLatest></{kind}>"
            return self.send(xml+"</ListVersionsResult>")
        if "versioning" in q:
            return self.send("<VersioningConfiguration><Status>Enabled</Status></VersioningConfiguration>")
        if path!="/sample/probe.bin":
            return super().handle_request()
        events.append((self.command,url.query))
        if self.command=="HEAD":
            if stage=="stale" and len(events)>2:
                srv.latest="changed"
            v=q.get("versionId",[srv.latest])[0]
            self.send_response(200)
            self.send_header("Content-Length","6")
            self.send_header("Content-Type","text/plain")
            self.send_header("ETag",'"old"' if v in ("v+1","v3") else '"current"')
            if stage!="plain":
                self.send_header("x-amz-version-id",v)
            self.send_header("x-amz-storage-class","STANDARD_IA")
            self.send_header("x-amz-meta-color","blue")
            self.send_header("Last-Modified","Fri, 25 Dec 2026 12:00:00 GMT")
            self.end_headers()
            return
        if "tagging" in q and self.command=="GET":
            if stage=="restricted":
                return self.send("<Error><Code>AccessDenied</Code></Error>",403)
            return self.send(srv.tags)
        if self.command=="PUT":
            assert self.headers.get("If-Match")=='"current"' and "x-amz-acl" not in self.headers
            if "tagging" in q:
                body=self.rfile.read(int(self.headers["Content-Length"]))
                assert q["versionId"]==["v2"] and self.headers.get("Content-MD5")
                if stage=="denied":
                    return self.send("<Error><Code>AccessDenied</Code></Error>",403)
                srv.tags=body
                return self.send()
            assert unquote(self.headers["x-amz-copy-source"])=="/sample/probe.bin?versionId=v+1"
            srv.latest="v3"
            body=b'<CopyObjectResult><ETag>"old"</ETag></CopyObjectResult>'
            self.send_response(200)
            self.send_header("x-amz-version-id","v3")
            self.send_header("Content-Length",str(len(body)))
            self.end_headers()
            return self.wfile.write(body)
        srv.bad=True
        self.send(b"",403)
    do_GET=do_HEAD=do_PUT=handle_object

with ThreadingHTTPServer(("127.0.0.1",0),ObjectServer) as srv:
    srv.payload=b"sample"
    srv.bad=srv.expired=False
    srv.token=""
    srv.events=[]
    threading.Thread(target=srv.serve_forever,daemon=True).start()
    for stage in ("plain","restricted","cancel","save","denied","stale","restore"):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp).resolve()
            (root/".sync-test").touch()
            events=[]
            srv.latest="v2"
            pairs="" if stage=="plain" else "".join(f"<Tag><Key>{k}</Key><Value>old</Value></Tag>" for k in ("first","second"))
            srv.tags=f"<Tagging><TagSet>{pairs}</TagSet></Tagging>"
            env=dict(os.environ,HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_INI=str(root/"test.ini"),
                     TEST_PROXY=str(srv.server_port),WINSCP_UITEST="acl-test|object-"+stage)
            proc=subprocess.run([sys.argv[1]],env=env,timeout=18,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            assert proc.returncode==0 and b"PASS object" in proc.stdout,(stage,events,proc.stdout[-640:])
            assert not srv.bad and sum(m=="PUT" for m,_ in events)==int(stage in ("save","denied","restore"))
            if stage=="save":
                assert {t.findtext("{*}Key"):t.findtext("{*}Value") for t in ET.fromstring(srv.tags).findall(".//{*}Tag")}=={"first":"new","third":"3"}
            if stage=="restore":
                assert srv.latest=="v3"
            print("PASS",stage,flush=True)
