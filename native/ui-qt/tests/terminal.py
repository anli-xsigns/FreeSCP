"""Loopback SSH fixture. No local command interpreter or host credentials."""
import asyncio
import asyncssh
import os
from pathlib import Path
import secrets
import sys
import tempfile

async def run(root,routes=None):
    (root / ".sync-test").touch()
    (root / "files").mkdir()
    (root / "files" / "anchor").write_bytes(b"anchor")
    password=secrets.token_hex(14)
    events=[]
    key=asyncssh.generate_private_key("ssh-ed25519")
    jumpkey=asyncssh.generate_private_key("ssh-ed25519")
    class Auth(asyncssh.SSHServer):
        def password_auth_supported(self):
            return True
        def validate_password(self,user,secret):
            return user=="test" and secret==password
    class Jump(Auth):
        def connection_requested(self,host,port,*_):
            if host!="127.0.0.1" or port!=target.get_port():
                return False
            events.append("jump")
            return True

    async def session(proc):
        assert proc.get_extra_info("username")=="test"
        assert proc.term_type=="xterm"
        events.append("shell")
        location="home"
        proc.stdout.write("Grüße 界\r\n123\x1b[2DX\r\nREADY> ")
        try:
            while True:
                try:
                    raw=await proc.stdin.read(1)
                except asyncssh.TerminalSizeChanged:
                    events.append("resize")
                    proc.stdout.write("\r\nRESIZED\r\n")
                    continue
                except asyncssh.SignalReceived:
                    raw="\x03"
                if not raw:
                    return
                if raw=="a":
                    location="first"
                    proc.stdout.write("LOCATION: first\r\n")
                elif raw=="p":
                    proc.stdout.write("PWD: "+location+"\r\n")
                elif raw=="b":
                    await asyncio.sleep(.15)
                    proc.stdout.write("BACKGROUND\r\n")
                elif raw=="x":
                    proc.stdout.write("ACTIVE\r\n")
                elif raw=="\x03":
                    events.append("interrupt")
                    proc.stdout.write("INTERRUPTED\r\n")
                elif raw=="!":
                    proc.channel.get_connection().abort()
                    return
                elif raw=="q":
                    proc.exit(0)
                    return
        except (OSError,asyncssh.Error):
            pass
    def sftp(ch):
        return asyncssh.SFTPServer(ch,chroot=str(root/"files"))
    async with await asyncssh.listen("127.0.0.1",0,server_factory=Auth,server_host_keys=[key],
            line_editor=False,process_factory=session,sftp_factory=sftp) as target, \
        await asyncssh.listen("127.0.0.1",0,server_factory=Auth,server_host_keys=[key],
            line_editor=False,process_factory=session,sftp_factory=sftp) as second, \
        await asyncssh.listen("127.0.0.1",0,server_factory=Jump,server_host_keys=[jumpkey]) as jump, \
        await asyncssh.listen("127.0.0.1",0,server_factory=Auth,server_host_keys=[key],sftp_factory=sftp) as restricted:
        hosts=root/"known_hosts"
        hosts.write_bytes(b"".join(f"[127.0.0.1]:{srv.get_port()} ".encode()+k.export_public_key()
                          for srv,k in [(target,key),(second,key),(jump,jumpkey),(restricted,key)]))
        (root/"wrong").write_bytes(f"[127.0.0.1]:{target.get_port()} ".encode()+jumpkey.export_public_key())
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
          QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
          WINSCP_UITEST="terminal-test",SYNC_PASSWORD=password,SYNC_PORT=str(target.get_port()),
          SECOND_PORT=str(second.get_port()),JUMP_PORT=str(jump.get_port()),NO_SHELL=str(restricted.get_port()))
        if routes:
            return await routes(env,target.get_port(),jump.get_port(),events)
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        async def drain():
            async for line in app.stdout:
                assert password.encode() not in line
                print(line.decode().strip()[:230],flush=True)
            await app.wait()
        try:
            await asyncio.wait_for(drain(),35)
        finally:
            if app.returncode is None:
                print("Timed out",events,flush=True)
                app.kill()
                await app.wait()

        assert app.returncode==0
        env.update(WINSCP_UITEST="terminal-test|profiles", SYNC_PASSWORD="", SYNC_PORT="0")
        restart=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(restart.wait(),20)==0
        finally:
            if restart.returncode is None:
                restart.kill()
                await restart.wait()
        assert {"jump","resize","interrupt"}<=set(events),events
        print("PASS isolated SSH sessions, PTY, jump and secret-free log",events)

if __name__=="__main__":
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve()))
