"""Only synthetic S3 object grants on a loopback server."""
from s3 import Fixture,ThreadingHTTPServer,Path,os,subprocess,sys,tempfile,threading,urlsplit
import xml.etree.ElementTree as ET


def policy(stage):
    grants=""
    for name,right in [("owner","FULL_CONTROL"),("reader","READ")]:
        grants+=f'<Grant><Grantee xsi:type="CanonicalUser"><ID>{name}</ID></Grantee><Permission>{right}</Permission></Grant>'
    if stage=="unknown":
        grants+="<Extension/>"
    return ('<AccessControlPolicy xmlns="http://s3.amazonaws.com/doc/2006-03-01/" '
            'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance"><Owner><ID>owner</ID></Owner>'
            f'<AccessControlList>{grants}</AccessControlList></AccessControlPolicy>').encode()


class ObjectServer(Fixture):
    def handle_acl(self):
        url=urlsplit(self.path)
        srv=self.server
        if url.query!="acl":
            if self.command!="GET":
                srv.bad=True
                return self.send("",403)
            return super().handle_request()
        if url.path!="/sample/probe.bin":
            srv.bad=True
            return self.send("",403)
        srv.access.append(self.command)
        if srv.stage=="disabled":
            return self.send("<Error><Code>AccessControlListNotSupported</Code></Error>",400)
        if self.command=="PUT":
            body=self.rfile.read(int(self.headers["Content-Length"]))
            if srv.stage=="denied":
                return self.send("<Error><Code>AccessDenied</Code></Error>",403)
            if srv.stage in ("update","private"):
                srv.acl=body
            return self.send()
        if srv.stage=="changed" and len(srv.access)==2:
            srv.acl=srv.acl.replace(b"reader",b"someone")
        self.send(srv.acl)

    do_PUT=do_GET=handle_acl


with tempfile.TemporaryDirectory() as tmp,ThreadingHTTPServer(("127.0.0.1",0),ObjectServer) as srv:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    srv.payload=b"sample"
    srv.bad=srv.expired=False
    srv.token=""
    srv.events=[]
    threading.Thread(target=srv.serve_forever,daemon=True).start()
    for stage in ("cancel","disabled","unknown","changed","denied","ignored","private","update"):
        srv.stage=stage
        srv.acl=policy(stage)
        srv.access=[]
        env=dict(os.environ,HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_INI=str(root/"test.ini"),
                 TEST_PROXY=str(srv.server_port),WINSCP_UITEST="acl-test|"+stage)
        proc=subprocess.run([Path(sys.argv[1]).resolve()/"test_sync_ui"],env=env,timeout=25,
                            stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        print(stage,srv.access,flush=True)
        assert proc.returncode==0 and b"PASS ACL" in proc.stdout,proc.stdout[-460:]
        assert not srv.bad
        assert srv.access.count("PUT")==int(stage in ("denied","ignored","private","update"))
        if stage=="private":
            assert b"READ_ACP" in srv.acl and b">READ<" not in srv.acl and b"AllUsers" not in srv.acl
        if stage=="update":
            assert srv.access==["GET","GET","PUT","GET"]
            tree=ET.fromstring(srv.acl)
            assert tree.findtext("{*}Owner/{*}ID")=="owner"
            assert {(g.findtext("{*}Grantee/{*}ID") or g.findtext("{*}Grantee/{*}URI"),
                     g.findtext("{*}Permission")) for g in tree.findall(".//{*}Grant")}=={
                     ("owner","FULL_CONTROL"),("reader","READ"),("http://acs.amazonaws.com/groups/global/AllUsers","READ")}
        print("PASS",stage,flush=True)
