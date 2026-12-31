"""Exercise the engine trust store on two loopback ports and a private Qt clipboard."""
import asyncio
import os
import resource
import signal
from pathlib import Path
import sys
import tempfile
import asyncssh


async def main(root):
    ui=Path(sys.argv[1]).resolve()
    ini=root/"engine.ini"
    env=dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root), SYNC_ROOT=str(root),
             WINSCP_INI=str(ini), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
             SSH_AUTH_SOCK=str(root/"none"), FREESCP_LANGUAGE="en_US")

    allowed=set()

    class Server(asyncssh.SSHServer):
        def connection_requested(self, dest_host, dest_port, orig_host, orig_port):
            return dest_host=="127.0.0.1" and dest_port in allowed

        def begin_auth(self,user):
            return False

    async def listen(key,port=0):
        return await asyncssh.listen("127.0.0.1",port,server_factory=Server,server_host_keys=[key],
            sftp_factory=lambda ch: asyncssh.SFTPServer(ch,chroot=str(root/"remote")))

    def partial_write():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE,(32,32))

    async def run(*cmd,success=True,limit=False,**kwargs):
        p=await asyncio.create_subprocess_exec(*cmd,env=dict(env,**kwargs),preexec_fn=partial_write if limit else None,
            stdout=asyncio.subprocess.PIPE,stderr=asyncio.subprocess.STDOUT)
        try:
            output=(await asyncio.wait_for(p.communicate(),20))[0].decode(errors="replace")
        finally:
            if p.returncode is None:
                p.kill()
                await p.wait()
        assert (p.returncode==0)==success, output[-500:]
        return output

    async def tunneled(port,jump):
        allowed.add(port)
        try:
            await run(ui/"freescp-bridge-cli","user=fixture","agent=0",f"port={port}",
                      f"tunnel=127.0.0.1:{jump}:fixture:", "noquery=1","--")
            print("PASS verified tunnel and target",flush=True)
        finally:
            allowed.remove(port)

    async def connect(port,accept=False,success=True):
        text=await run(ui/"freescp-bridge-cli","user=fixture","agent=0",f"port={port}",
                       f"noquery={int(not accept)}","--",success=success)
        assert ("CONFIRM " in text)==accept, text[-500:]

    async def dialog(phase,port,key,new):
        text=await run(ui/"test_sync_ui",WINSCP_UITEST="host-test|"+phase,TEST_PORT=str(port),
                       TEST_FP=key.get_fingerprint(),TEST_KEY=key.export_public_key().decode().strip(),
                       NEW_FP=new.get_fingerprint(),NEW_KEY=new.export_public_key().decode().strip())
        assert "PASS host key" in text, text[-500:]
        print("PASS",phase,key.get_algorithm(),flush=True)

    gen=asyncssh.generate_private_key
    async with await listen(gen("ssh-ed25519")) as other:
        await connect(other.get_port(),True)
        async with await listen(gen("ssh-ed25519")) as fresh:
            before=ini.read_bytes()
            output=await run(ui/"freescp-bridge-cli","user=fixture","agent=0",f"port={fresh.get_port()}",
                             "--",limit=True,success=False)
            assert "CONFIRM " in output and ini.read_bytes()==before, output[-250:]
            await connect(other.get_port())
            await connect(fresh.get_port(),success=False)
            await connect(fresh.get_port(),True)
            await connect(fresh.get_port())
            print("PASS partial write, original keys, refusal and restart",flush=True)
        for kind in ["ssh-ed25519","ecdsa-sha2-nistp256","ssh-rsa"]:
            key,new=gen(kind),gen(kind)
            async with await listen(key) as first:
                port=first.get_port()
                await connect(port,success=False)
                await connect(port,True)
                await connect(port)
                before=ini.read_bytes()
                await dialog("cancel",port,key,new)
                assert before==ini.read_bytes()
                await connect(port)
            async with await listen(new,port):
                await connect(port,success=False)
                await dialog("replace",port,key,new)
                await connect(port)
                await tunneled(port,other.get_port())
                await dialog("remove",port,new,key)
                await connect(port,success=False)
                await connect(other.get_port())
                print("PASS unknown, changed, replacement and removal",flush=True)


with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    (root/"remote").mkdir()
    asyncio.run(main(root))
