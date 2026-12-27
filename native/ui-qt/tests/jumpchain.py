"""Two isolated forwarding fixtures. Only the preceding hop resolves each alias."""
import asyncio,asyncssh,os,secrets,sys,tempfile,subprocess
from contextlib import AsyncExitStack
from pathlib import Path

async def exercise(root):
    (root/".sync-test").touch()
    (root/"target").mkdir()
    (root/"target"/"payload").write_bytes(b"identical\0bytes")
    keys=[asyncssh.generate_private_key("ssh-ed25519") for _ in range(3)]
    ids=[asyncssh.generate_private_key("ssh-ed25519") for _ in range(2)]
    for i,key in enumerate(ids):
        key.write_private_key(root/f"id{i}")
        (root/f"id{i}").chmod(0o600)
    sock=str(root/"agent")
    env={"PATH":"/usr/bin:/bin","HOME":str(root),"SSH_AUTH_SOCK":sock}
    agent=subprocess.Popen(["/usr/bin/ssh-agent","-D","-a",sock],env=env,stdout=-3,stderr=-3)
    try:
        for _ in range(100):
            if Path(sock).exists():break
            await asyncio.sleep(.02)
        subprocess.run(["/usr/bin/ssh-add",str(root/"id1")],env=env,check=True,stdout=-3,stderr=-3)
        await check(root,keys,ids,sock)
    finally:
        agent.terminate()
        agent.wait(timeout=8)

async def check(root,keys,ids,sock):
    password=secrets.token_hex(18)
    events=[]
    class Destination(asyncssh.SSHServer):
        def password_auth_supported(self):return True
        def validate_password(self,user,pw):
            events.append("target")
            return user=="test" and pw==password
    async def shell(proc):
        events.append("terminal")
        proc.stdout.write("READY> ")
        await proc.stdin.read()
    class Hop(asyncssh.SSHServer):
        def __init__(self,index):self.i=index
        def connection_made(self,conn):self.conn=conn
        def public_key_auth_supported(self):return True
        def validate_public_key(self,user,key):
            return user=="user"+str(self.i) and key==ids[self.i].convert_to_public()
        def connection_requested(self,host,port,*_):
            if (host,port)!=[("second.invalid",2222),("destination.invalid",22)][self.i]:return False
            events.append("hop"+str(self.i))
            return self.conn.forward_connection("127.0.0.1",[second,target][self.i].get_port())
    async with AsyncExitStack() as stack:
        async def server(factory,key,**kw):
            return await stack.enter_async_context(await asyncssh.create_server(factory,"127.0.0.1",0,server_host_keys=[key],**kw))
        target=await server(Destination,keys[2],process_factory=shell,sftp_factory=lambda ch:asyncssh.SFTPServer(ch,chroot=str(root/"target")))
        second=await server(lambda:Hop(1),keys[1])
        first=await server(lambda:Hop(0),keys[0])
        (root/"known_hosts").write_bytes(b"destination.invalid "+keys[2].export_public_key())
        for phase in ("save","run"):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),FREESCP_KEYCHAIN="off",
                DASH_SHOT=os.getenv("DASH_SHOT",""),WINSCP_QUERY_ANSWER="Connect Once",QT_QPA_PLATFORM="offscreen",
                WINSCP_UITEST="jump-chain-test|"+phase,SSH_AUTH_SOCK=sock,TEST_PASS=password,JUMP_PORT=str(first.get_port()),
                PIN0=keys[0].export_public_key().decode().strip(),PIN1=keys[1].export_public_key().decode().strip())
            proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
            try:
                output,_=await asyncio.wait_for(proc.communicate(),100)
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
            assert password.encode() not in output
            print(output.decode()[-720:],events,flush=True)
            assert proc.returncode==0 and b"PASS" in output
        assert (root/"payload").read_bytes()==b"identical\0bytes"
        assert events.count("hop0")>=5 and events.count("hop1")>=4 and events.count("terminal")==1
        assert all(password.encode() not in p.read_bytes() for p in root.rglob("*.log"))
        print("PASS two hops, restart, file transfer, terminal, reconnect and isolated failures")

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(exercise(Path(tmp).resolve()))
