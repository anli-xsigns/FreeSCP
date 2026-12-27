"""Exercise Docker logs in one disposable guest, interrupting only the log SSH stream."""
import asyncio,asyncssh,os,sys,tempfile
from pathlib import Path
from systemguest.boot import boot

async def test(root,port,token):
    peers=[]
    async def proxy(reader,writer):
        remote,sink=await asyncio.open_connection("127.0.0.1",port)
        peers.append(writer)
        async def pump(src,dst):
            try:
                while data:=await src.read(65536):
                    dst.write(data)
                    await dst.drain()
            except OSError:
                pass
            finally:
                dst.close()
        await asyncio.gather(pump(reader,sink),pump(remote,writer))

    async with asyncssh.connect("127.0.0.1",port,username="root",password=token,
            known_hosts=None,agent_path=None,client_keys=[],login_timeout=15) as control:
        async def run(cmd):
            return (await control.run(cmd,timeout=110,check=True)).stdout
        await run("for i in $(seq 1 95); do test -f /tmp/docker-ready && exit 0; sleep 1; done; exit 1")
        server=await asyncio.start_server(proxy,"127.0.0.1",0)
        async with server:
            (root/".sync-test").touch()
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
                     QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
                     WINSCP_UITEST="server-view-test|logs",TEST_PASS=token,
                     TEST_PORTS=str(server.sockets[0].getsockname()[1]),DASH_SHOT=os.getenv("DASH_SHOT",""))
            proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
            reply=asyncio.create_task(proc.communicate())
            try:
                for step in ("emit","restart","drop"):
                    while not reply.done() and not (root/step).exists():
                        await asyncio.sleep(.1)
                    if reply.done(): break
                    if step=="emit":
                        await run(r"""docker exec twin /bin/busybox sh -c 'exec >/proc/1/fd/1; printf "alpha\nGrüße \360\237"; /bin/busybox sleep 1; printf "\214\215\nomega\n"'""")
                        (root/"emitted").touch()
                    elif step=="restart":
                        await run("docker restart twin")
                    else:
                        peers[-1].close()
                out,_=await asyncio.wait_for(reply,60)
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
            assert token.encode() not in out
            print(out.decode()[-1100:])
            assert proc.returncode==0 and b"PASS" in out
            assert (await run("docker inspect --format '{{.State.Running}}' twin")).strip()=="true"

with tempfile.TemporaryDirectory() as tmp,boot(True) as guest:
    asyncio.run(asyncio.wait_for(test(Path(tmp).resolve(),*guest),420))
