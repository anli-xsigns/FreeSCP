"""Test proxy routing with temporary SSH and proxy listeners on loopback."""
import asyncio
import json
import os
from pathlib import Path
import sys
import tempfile
import socketserver
import threading
import runpy

import asyncssh


async def test(root):
    ui = Path(sys.argv[1]).resolve()
    routes = []
    clients = []
    proxy_log = root / "args.json"
    helper = root / "local proxy"
    helper.write_text(f"""#!/usr/bin/env python3
import json, socket, sys, select, os
with open({str(proxy_log)!r}, "w") as log:
    json.dump(sys.argv[1:],log)
with socket.create_connection(("127.0.0.1", int(sys.argv[2]))) as sock:
    while True:
        for fd in select.select([0,sock.fileno()],[],[])[0]:
            data=os.read(fd,65536)
            if not data:
                sys.exit(0)
            if fd:
                os.write(1,data)
            else:
                sock.sendall(data)
""")
    helper.chmod(0o700)

    class Server(asyncssh.SSHServer):
        def connection_made(self,conn):
            clients.append(conn)

        def begin_auth(self,user):
            return False

    async def pipe(source,dest):
        try:
            while data := await source.read(65536):
                dest.write(data)
                await dest.drain()
        finally:
            dest.close()

    async def proxy(reader,writer):
        line=await reader.readline()
        routes.append(line.strip())
        if line.startswith(b"CONNECT "):
            while await reader.readline() not in (b"",b"\r\n"):
                pass
            writer.write(b"HTTP/1.1 200 OK\r\n\r\n")
        inp,out=await asyncio.open_connection("127.0.0.1",server.get_port())
        await asyncio.gather(pipe(reader,out),pipe(inp,writer),return_exceptions=True)

    async def run(*opts, success=True, host="127.0.0.1", cmd=None, stage=None):
        routes.clear()
        clients.clear()
        if proxy_log.exists():
            proxy_log.unlink()
        env=dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root), SYNC_ROOT=str(root),
                 FREESCP_TEST_PROXY_PASSWORD="proxy-secret", SSH_AUTH_SOCK=str(root / "none"), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen")
        if stage:
            args=[ui/"test_sync_ui"]
            env.update(WINSCP_UITEST="proxy-test|"+stage, TEST_HELPER=str(helper))
        else:
            args=[ui/"freescp-bridge-cli", "host="+host, f"port={server.get_port()}", "user=test",
                  "agent=0", *opts, "--", *(cmd or [])]
        run=await asyncio.create_subprocess_exec(*args,env=env, stdout=asyncio.subprocess.PIPE,
                                                 stderr=asyncio.subprocess.STDOUT)
        try:
            out=(await asyncio.wait_for(run.communicate(),22))[0].decode(errors="replace")
        finally:
            if run.returncode is None:
                run.kill()
                await run.wait()
        assert (run.returncode==0)==success and "proxy-secret" not in out, out[-700:]
        if stage:
            assert "PASS proxy" in out
        if not success:
            assert not clients
        print("PASS",stage or host, routes, len(clients), flush=True)

    async with await asyncssh.listen("127.0.0.1",0,server_factory=Server,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch: asyncssh.SFTPServer(ch,chroot=str(root/"remote"))) as server:
        async with await asyncio.start_server(proxy,"127.0.0.1",0) as listener:
            port=listener.sockets[0].getsockname()[1]
            telnet=f"proxy=telnet:127.0.0.1:{port}:test"
            local="proxylocal=1"
            await run(telnet,local,cmd=["reconnect"])
            assert len(routes)==2 and all(r.startswith(b"connect 127.0.0.1 ") for r in routes)
            await run(telnet)
            assert not routes and clients
            await run(telnet,local,"except=example.org,127.0.0.1")
            assert not routes and clients
            await run(f"proxy=http:127.0.0.1:{port}",local)
            assert routes[0].startswith(b"CONNECT")
        await run(telnet,local,success=False)
        socks=runpy.run_path(str(Path(__file__).resolve().parents[2]/"scripts/e2e/proxy.py"))["socks"]
        log=root/"socks.log"
        for method in ("socks4","socks5"):
            class Listener(socketserver.BaseRequestHandler):
                def handle(self):
                    socks(self.request,log,("test","proxy-secret") if method=="socks5" else None)
            with socketserver.ThreadingTCPServer(("127.0.0.1",0),Listener) as listener:
                threading.Thread(target=listener.serve_forever,daemon=True).start()
                try:
                    await run(f"proxy={method}:127.0.0.1:{listener.server_address[1]}:test",local)
                    assert method+" 127.0.0.1:" in log.read_text()
                    print("PASS",method,flush=True)
                finally:
                    listener.shutdown()
        program="helper="+str(helper)
        await run(program,local,success=False)
        assert not proxy_log.exists()
        await run(program+"-missing",local,"approved=1",success=False)
        host="target space; $name & text"
        await run(program,local,"approved=1",host=host)
        assert json.loads(proxy_log.read_text())==[host,str(server.get_port())]
        print("PASS program arguments", flush=True)
        await run(stage="setup")
        await run(stage="restart")
        for log in root.rglob("*.log"):
            assert b"proxy-secret" not in log.read_bytes()


with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    (root/"remote").mkdir()
    asyncio.run(test(root))
