"""Exercise Bash integration only on the disposable SCP fixture."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend, docker

async def run(root):
    (root/".sync-test").touch()
    special="Å '\" $(touch UNEXPECTED) & ; $HOME"
    (root/"right"/special).mkdir(parents=True)
    (root/"right"/"safe").mkdir()
    async with backend("scp",root) as server:
        docker("exec",server.container,"apk","add","--no-cache","bash")
        server.before()
        public=docker("exec",server.container,"cat","/etc/ssh/ssh_host_ed25519_key.pub")
        (root/"known_hosts").write_text(f"[127.0.0.1]:{server.port} {public}\n")
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
          QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
          WINSCP_UITEST="terminal-test|here",SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port),
          SPECIAL="/home/test/"+special)
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        try:
            output,_=await asyncio.wait_for(app.communicate(),40)
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        assert server.password.encode() not in output
        print(output.decode()[-650:])
        assert app.returncode==0
        assert not docker("exec",server.container,"find","/home/test","-name","UNEXPECTED")
        print("PASS no shell side effects")

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
