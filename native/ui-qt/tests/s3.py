"""Loopback HTTP proxy doubles as an S3 fixture so bucket DNS stays private."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import secrets
import ssl
import subprocess
import sys
import tempfile
import threading
from urllib.parse import urlsplit


class Fixture(BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"

    def log_message(self,*args):
        pass

    def send(self,body=b"",code=200):
        if isinstance(body,str):
            body=body.encode()
        self.send_response(code)
        self.send_header("Content-Length",str(len(body)))
        self.send_header("Content-Type","application/xml")
        self.send_header("Last-Modified","Fri, 25 Dec 2026 12:00:00 GMT")
        self.send_header("ETag",'"fixture"')
        self.end_headers()
        if self.command!="HEAD":
            self.wfile.write(body)

    def handle_request(self):
        endpoint=self.headers.get("Host","")
        path=urlsplit(self.path).path
        self.server.events.append((self.command,endpoint,path))
        if (self.headers.get("x-amz-security-token","")!=self.server.token or
            "/eu-central-1/s3/" not in self.headers.get("Authorization","")):
            self.server.bad=True
            return self.send("<Error><Code>AccessDenied</Code></Error>",403)
        if self.server.expired:
            return self.send("<Error><Code>ExpiredToken</Code><Message>Token expired</Message></Error>",403)
        if path=="/" and endpoint=="store.invalid:9000":
            return self.send("<ListAllMyBucketsResult><Owner><ID>owner</ID><DisplayName>Owner</DisplayName></Owner>"
                "<Buckets><Bucket><Name>sample</Name><CreationDate>2026-12-25T12:00:00.000Z</CreationDate>"
                "</Bucket></Buckets></ListAllMyBucketsResult>")
        if endpoint=="store.invalid:9000" and path.startswith("/sample"):
            path=path[7:]
        elif endpoint!="sample.store.invalid:9000":
            return self.send("<Error><Code>NoSuchBucket</Code></Error>",404)
        if not path.strip("/"):
            item=("" if not self.server.payload else "<Contents><Key>probe.bin</Key>"
                "<LastModified>2026-12-25T12:00:00.000Z</LastModified><ETag>fixture</ETag>"
                f"<Size>{len(self.server.payload)}</Size><StorageClass>STANDARD</StorageClass></Contents>")
            return self.send("<ListBucketResult><Name>sample</Name><IsTruncated>false</IsTruncated>"+item+"</ListBucketResult>")
        if self.command=="PUT":
            self.server.payload=self.rfile.read(int(self.headers["Content-Length"]))
            return self.send()
        return self.send(self.server.payload)

    do_GET=do_HEAD=do_PUT=handle_request


def run(root,ui,server):
    token=secrets.token_hex(25)
    env=dict(os.environ,HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
             FREESCP_LOG_DIR=str(root/"logs"),WINSCP_SESSIONLOG="1",FREESCP_KEYCHAIN="off",
             QT_QPA_PLATFORM="offscreen",WINSCP_INI=str(root/"engine.ini"))
    (root/".sync-test").touch()
    for stage in ("save","restart"):
        result=subprocess.run([ui/"test_sync_ui"],env=dict(env,TEST_S3_TOKEN=token,
            WINSCP_UITEST="s3-test|"+stage),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=20)
        assert token.encode() not in result.stdout
        assert result.returncode==0 and b"PASS S3 profile" in result.stdout,result.stdout[-400:]
        print("PASS profile",stage,flush=True)
    data=secrets.token_bytes(701)
    (root/"probe.bin").write_bytes(data)
    cli=[ui/"freescp-bridge-cli","proto=s3","host=store.invalid","port=9000",
         "user=fixture","pass="+secrets.token_hex(20),"region=eu-central-1",
         f"proxy=http:127.0.0.1:{server.server_port}"]

    def invoke(*args,success=True):
        server.events=[]
        server.bad=False
        result=subprocess.run(cli+list(args),env=dict(env,TEST_S3_TOKEN=server.token),
            stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=25)
        assert token.encode() not in result.stdout
        for f in root.rglob("*"):
            if f.is_file():
                assert token.encode() not in f.read_bytes(),f.name
        print(server.events[:3],flush=True)
        if server.expired: assert b"expired" in result.stdout.lower()
        assert not server.bad
        assert (result.returncode==0)==success,result.stdout[-500:]

    server.expired=False
    for style in ("path","virtual"):
        server.token=token
        server.payload=b""
        folder=root/style
        folder.mkdir()
        invoke("style="+style,"--","ls|/sample",f"putplain|{root}/probe.bin|/sample",
               "ls|/sample",f"getplain|/sample/probe.bin|{folder}")
        assert (folder/"probe.bin").read_bytes()==data
        address=("store.invalid:9000","/sample/probe.bin") if style=="path" else ("sample.store.invalid:9000","/probe.bin")
        for method in ("PUT","GET"):
            assert (method,*address) in server.events
        print("PASS",style,flush=True)
    server.expired=True
    invoke("--","ls|/",success=False)
    assert server.events
    server.expired=False
    server.token=""
    invoke("--","ls|/")
    invoke("region=bad region","--",success=False)
    assert not server.events
    invoke("style=virtual","host=127.0.0.1","--",success=False)
    assert not server.events
    print("PASS expired, no token, invalid combinations",flush=True)
    cert,key=root/"cert.pem",root/"key.pem"
    subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1",
        "-subj","/CN=localhost","-keyout",key,"-out",cert],check=True,stderr=subprocess.DEVNULL)
    context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert,key)
    with ThreadingHTTPServer(("127.0.0.1",0),Fixture) as secure:
        secure.events=[]
        secure.token=token
        secure.expired=False
        secure.socket=context.wrap_socket(secure.socket,server_side=True)
        threading.Thread(target=secure.serve_forever,daemon=True).start()
        result=subprocess.run(cli[:-1]+["host=127.0.0.1",f"port={secure.server_port}","tls=1","noquery=1","--"],
            env=dict(env,TEST_S3_TOKEN=token),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=15)
        assert result.returncode and not secure.events and token.encode() not in result.stdout
        assert b"certificat" in result.stdout.lower() or b"tls" in result.stdout.lower(),result.stdout[-260:]
        print("PASS untrusted certificate refused before HTTP",flush=True)


if __name__=="__main__":
    with tempfile.TemporaryDirectory() as tmp, ThreadingHTTPServer(("127.0.0.1",0),Fixture) as srv:
        threading.Thread(target=srv.serve_forever,daemon=True).start()
        run(Path(tmp).resolve(),Path(sys.argv[1]).resolve(),srv)
