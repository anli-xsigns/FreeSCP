"""Server views with private SSH/SFTP fixtures, no saved credentials."""
import asyncio,os,sys,tempfile
from pathlib import Path
from contextlib import AsyncExitStack
from sync_servers import backend,docker,scp_server

async def run(root,phase):
    (root/".sync-test").touch()
    async with AsyncExitStack() as stack:
        servers=[]
        for index,protocol in enumerate(("scp","scp","sftp")):
            folder=root/str(index)
            (folder/"right").mkdir(parents=True)
            if phase=="storagecompare": (folder/"right"/"right").mkdir()
            if phase=="actions" and index==1:
                servers.append(servers[0])
                continue
            if (index==0 and phase in ("services","actions")) or (index<2 and phase=="containers"):
                from systemguest.boot import boot
                from types import SimpleNamespace
                port,token=stack.enter_context(boot(phase=="containers"))
                if phase=="containers":
                    import asyncssh
                    async with asyncssh.connect("127.0.0.1",port,username="root",password=token,
                            known_hosts=None,agent_path=None,client_keys=[],login_timeout=15) as control:
                        result=await control.run("for i in $(seq 1 100); do test -f /tmp/docker-ready && exit 0; sleep 1; done; "
                                                 "grep -vE 'level=(info|warning)' /tmp/docker.log | head -15; exit 1",timeout=120)
                        if result.exit_status:
                            raise RuntimeError(result.stdout[-2400:])
                        for container in ("svc-a","svc-b"):
                            print("Preparing Compose fixture",index,container,flush=True)
                            await control.run("docker run --stop-timeout 1 --network none --name "+container+
                                " --label com.docker.compose.project=sample --label com.docker.compose.service=web "
                                "-d fixture:local /bin/busybox sh -c 'echo compose-ready; exec /bin/busybox sleep 2400'",
                                check=True,timeout=180)
                        print("Compose fixtures ready",index,flush=True)
                servers.append(SimpleNamespace(port=port,password=token))
                continue
            if phase=="config":
                server=await stack.enter_async_context(scp_server(folder,sftp=True))
                right=folder/"right"
                (right/"equal").write_text("same\n")
                (right/"changed").write_text(f"port=1{index}\npassword=markerZ{index}\nAPI_TOKEN: markerZ{index}\n")
                (right/"hidden").write_text("-----BEGIN RSA PRIVATE KEY-----\nmarkerZ\n")
                (right/"binary").write_bytes(b"a\0b")
                (right/"link").symlink_to("equal")
                (right/"locked").write_text("content")
                (right/"blocked").mkdir()
                (right/"blocked"/"file").write_text("content")
                if not index: (right/"absent").write_text("exists")
                server.before()
                state="inactive dead" if index else "active running"
                docker("exec","-i",server.container,"sh","-c","cat >/usr/local/bin/systemctl; chmod 755 /usr/local/bin/systemctl",
                       data=f'#!/bin/sh\ncase "$*" in *list-units*) echo "sample.service loaded {state} Sample";; *) echo "sample.service enabled";; esac\n'.encode())
                docker("exec",server.container,"sh","-c",f"echo PRETTY_NAME=Fixture{index} >/etc/os-release")
                if index==1: docker("exec",server.container,"chmod","000","/home/test/locked","/home/test/blocked")
                server.snapshot=lambda cid=server.container: docker("exec",cid,"sh","-c",
                    "cd /home/test && find . -type f -exec sha256sum {} + | sort; find . -exec stat -c '%n %a %Y' {} + | sort")
                server.initial=server.snapshot()
                servers.append(server)
                continue
            server=await stack.enter_async_context(backend(protocol,folder))
            if protocol=="scp":
                server.before()
                docker("exec",server.container,"sh","-c",
                       'printf \'#!/bin/sh\\necho "Filesystem 1024-blocks Used Available Capacity Mounted on"\\necho "disk 2048 50 %d 10%%%% /"\\n\' > /usr/local/bin/df && chmod 755 /usr/local/bin/df' % (100+index*900))
                if phase in ("processes","layout") and index==0:
                    script=b"""#!/bin/sh
[ "$*" = "-eo pid=,user:32=,state=,pcpu=,rss=,comm=" ] || exit 42
if [ -f /tmp/first ]; then
  echo '  54   api S 12.0 50000 queue worker'
else
  echo '  27   api R 9.5 100000 server'
  touch /tmp/first
fi
echo '  42   web S 80.1 200 httpd'
"""
                    docker("exec","-i",server.container,"sh","-c",
                           "cat > /usr/local/bin/ps && chmod 755 /usr/local/bin/ps",data=script)
            servers.append(server)
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
                 QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
                 WINSCP_UITEST="server-view-test|"+phase,TEST_PASS=",".join(s.password for s in servers),
                 TEST_PORTS=",".join(str(s.port) for s in servers),DASH_SHOT=os.getenv("DASH_SHOT",""))
        for attempt in range(2 if phase=="layout" else 1):
            proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
            try:
                response=asyncio.create_task(proc.communicate())
                if phase=="config":
                    for _ in range(400):
                        if response.done() or (root/"ready").is_file(): break
                        await asyncio.sleep(.05)
                    if not response.done():
                        docker("exec",servers[2].container,"sh","-c",'kill "$(cat /var/run/sshd.pid)"')
                        (root/"down").touch()
                if phase in ("services","containers"):
                    port,token=servers[0].port,servers[0].password
                    for _ in range(6500 if phase=="containers" else 500):
                        if response.done(): break
                        if (root/"change").exists():
                            import asyncssh
                            async with asyncssh.connect("127.0.0.1",port,username="root",password=token,
                                    known_hosts=None,agent_path=None,client_keys=[],login_timeout=10) as control:
                                cmd="docker rename svc-a changed-a" if phase=="containers" else "systemctl stop fixture-worker.service"
                                await control.run(cmd,check=True,timeout=15)
                            (root/"changed").touch()
                            if phase=="containers":
                                for _ in range(1800):
                                    if response.done(): break
                                    if (root/"swap").exists():
                                        async with asyncssh.connect("127.0.0.1",port,username="root",password=token,
                                                known_hosts=None,agent_path=None,client_keys=[],login_timeout=15) as ctl:
                                            await ctl.run("docker rename twin original && docker rename parked twin",check=True,timeout=40)
                                        (root/"swapped").touch()
                                        break
                                    await asyncio.sleep(.1)
                            break
                        await asyncio.sleep(.1)
                out,_=await asyncio.wait_for(response,650 if phase=="containers" else 165)
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
            if phase=="containers" and proc.returncode:
                async with asyncssh.connect("127.0.0.1",servers[0].port,username="root",password=servers[0].password,
                        known_hosts=None,agent_path=None,client_keys=[],login_timeout=15) as control:
                    result=await control.run("docker ps -a; grep -E 'level=error|level=warning' /tmp/docker.log | tail -6",timeout=25)
                    print(result.stdout[-1900:])
            if phase=="config":
                assert b"markerZ" not in out
                assert all(s.initial==s.snapshot() for s in servers)
                assert not any(b"markerZ" in f.read_bytes() for f in root.rglob("*")
                               if f.is_file() and "right" not in f.parts)
            assert not any(s.password.encode() in out for s in servers)
            print(out.decode()[-2400:])
            assert proc.returncode==0 and b"PASS" in out

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve(),sys.argv[2] if len(sys.argv)>2 else "compare"))
