"""Disposable SSH server. Compare application payload and elapsed time, including private login."""
import asyncio
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from sync_servers import docker, scp_server


async def run(root):
    (root / ".sync-test").touch()
    (root / "change").write_bytes(b"parallel")
    async with scp_server(root) as server:
        def shell(script):
            return docker("exec", server.container, "sh", "-ec", script)
        shell(r"""
          cd /home/test
          mkdir -p silent/early data bench
          cd bench
          mkdir -p 'space $() '"'"' ' "$(printf 'line\nbreak')"
          ln -s /home/test/data link
          echo hidden > .hidden
          ln .hidden second
          i=0; while [ "$i" -lt 100 ]; do
            mkdir -p "$i/a/b/c/d/e/f/g/h/i"
            for n in $(seq 100); do echo data > "$i/a/b/c/d/e/f/g/h/i/$n"; done
            i=$((i+1))
          done
          chown -R test:test /home/test
        """)
        async def invoke(mode):
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="storage-test|" + mode,
                       SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
            subprocess.run([sys.argv[1]], env=env, check=True, timeout=150)
        if "silent" not in sys.argv[2:]:
            await invoke("bench")
        shell(r"""
          mv /usr/bin/du /usr/bin/du.orig
          cat >/usr/bin/du <<'SH'
#!/bin/sh
if [ "$1" = "--version" ]; then exec /usr/bin/du.orig "$@"; fi
echo "$$" >>/tmp/analysis-pids
printf '4096\t/home/test/silent/early\0004096\t/home/test/silent/another\000'
exec sleep 90
SH
          chmod 755 /usr/bin/du
        """)
        await invoke("silent")
        shell(r"""
          test "$(wc -l </tmp/analysis-pids)" -ge 2
          for i in $(seq 15); do
            running=0
            for pid in $(cat /tmp/analysis-pids); do
              if kill -0 "$pid" 2>/dev/null; then running=1; fi
            done
            [ "$running" = 0 ] && exit 0
            sleep 0.2
          done
          cat /tmp/analysis-pids >&2; ps -ef >&2; exit 1
        """)
        print("PASS server confirmed termination of silent analysis processes")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
