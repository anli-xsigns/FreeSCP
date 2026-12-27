"""Exercise encrypted editor version retention in a private offscreen profile."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory() as home:
    root = Path(home).resolve()
    (root / ".sync-test").touch()
    env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
               SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off", WINSCP_UITEST="editorversions-test",
               QT_QPA_PLATFORM="offscreen", DASH_SHOT=os.getenv("DASH_SHOT", ""))
    subprocess.run([sys.argv[1]], env=env, check=True, timeout=30)
