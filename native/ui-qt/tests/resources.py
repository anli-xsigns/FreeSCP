"""Read resource fields inside disposable fixtures."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend

async def run(root,protocol):
    (root/".sync-test").touch()
    (root/"right").mkdir()
    async with backend(protocol,root) as server:
        if protocol=="scp":
            server.before()
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
          QT_QPA_PLATFORM="offscreen",DASH_SHOT=os.environ.get("DASH_SHOT",""),SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
          WINSCP_UITEST="resources-test|"+protocol,SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        try:
            output,_=await asyncio.wait_for(app.communicate(),40)
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        assert server.password.encode() not in output
        print(output.decode()[-750:])
        assert app.returncode==0

for protocol in sys.argv[2:] or ["scp","sftp"]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(),protocol))
