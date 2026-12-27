"""Reopen a saved SCP site via Recent connections with no configured remote path."""
import asyncio
import subprocess
import sys
import tempfile
from pathlib import Path

from sync_servers import docker, scp_server


async def run(home):
    (home / ".sync-test").touch()
    for folder in ("local", "start"):
        (home / folder).mkdir()
        (home / folder / "marker").touch()
    async with scp_server(home) as server:
        docker("exec", server.container, "mkdir", "-p", "/daten/Filme")
        docker("exec", server.container, "touch", "/daten/Filme/marker", "/home/test/marker")
        for mode in ("scp", "scp-restart"):
            env = dict(HOME=str(home), CFFIXED_USER_HOME=str(home), PATH="/usr/bin:/bin",
                       FREESCP_KEYCHAIN="off", SYNC_ROOT=str(home), QT_QPA_PLATFORM="offscreen",
                       WINSCP_SETTINGS_ORG="folder-test", WINSCP_UITEST="folders|" + mode,
                       WINSCP_QUERY_ANSWER="Connect Once", SYNC_PASSWORD=server.password,
                       TEST_PORT=str(server.port))
            subprocess.run([sys.argv[1]], env=env, check=True, timeout=60)


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
