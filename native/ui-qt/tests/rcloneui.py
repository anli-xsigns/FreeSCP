"""Disposable OAuth simulation and real loopback WebDAV. Never open a browser."""
import json
import http.server
import os
from pathlib import Path
import socketserver
import subprocess
import sys


if sys.argv[1]=="rcd":
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self,*args):
            pass

        def do_POST(self):
            request=json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert "test-only-value" not in str(request)
            with open("trace","a") as file:
                print(self.path,file=file)
            reply={}
            if self.path=="/config/providers":
                options=[dict(Name="client_secret",IsPassword=True),dict(Name="token",Hide=1)]
                reply=dict(providers=[dict(Name=n,Description=n,Options=options) for n in ("alpha","beta")])
            elif self.path=="/config/create":
                assert request["type"]=="beta"
                reply=dict(jobid=1)
            elif self.path=="/job/stop":
                Path("stop").touch()
            elif self.path=="/job/status":
                reply=dict(success=True,finished=os.environ["MODE"]=="oauth" or Path("stop").exists(),
                           output=dict(State=""))
            elif self.path=="/config/oauthstatus":
                reply=dict(authUrl="http://127.0.0.1:1/fixture")
            elif self.path=="/config/listremotes":
                reply=dict(remotes=[])
            self.send_response(200)
            self.end_headers()
            self.wfile.write(json.dumps(reply).encode())
    address=sys.argv[sys.argv.index("--rc-addr")+1][7:]
    with socketserver.UnixStreamServer(address,Handler) as server:
        server.serve_forever()


def run(build,root,env):
    binary=Path(build)/"ui-qt/test_sync_ui"
    wrapper=Path(root)/"mock"
    wrapper.write_text('#!/bin/sh\ncd "$SYNC_ROOT"\nexec "$MOCK_PYTHON" "$MOCK_SERVER" "$@"\n')
    wrapper.chmod(0o700)
    (Path(root)/".sync-test").touch()
    for phase in ("missing","save","restart","oauth","cancel"):
        helper=env["FREESCP_RCLONE"]
        if phase in ("oauth","cancel"):
            helper=str(wrapper)
        if phase=="missing":
            helper=str(wrapper)+".missing"
        cfg=dict(env,MODE=phase,HOME=root,CFFIXED_USER_HOME=root,SYNC_ROOT=root,
                 QT_QPA_PLATFORM="offscreen",FREESCP_KEYCHAIN="off",WINSCP_UITEST="rclone-test|"+phase,
                 FREESCP_RCLONE=helper,MOCK_PYTHON=sys.executable,MOCK_SERVER=str(Path(__file__).resolve()))
        proc=subprocess.run([binary],env=cfg,timeout=30,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        assert b"test-only-value" not in proc.stdout
        if proc.returncode:
            print(proc.stdout.decode(errors="replace")[-550:])
            raise RuntimeError(phase)
        if phase=="cancel":
            trace=(Path(root)/"trace").read_text()
            assert all(path in trace for path in ("/config/create","/config/oauthstop","/job/stop","/config/delete")),trace
        print("PASS rclone UI",phase,flush=True)
