"""Exercise the embedded German catalog with isolated offscreen widgets."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root / ".sync-test").touch()
    env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root), SYNC_ROOT=str(root),
               FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", FREESCP_LANGUAGE="de_DE",
               WINSCP_UITEST="german-test")
    subprocess.run([sys.argv[1]], env=env, check=True, timeout=35)
    for name in ("main", "login", "sync", "editor", "overwrite", "preferences"):
        shot = root / (name + ".png")
        assert shot.stat().st_size > 1000
        if len(sys.argv)>2:
            shutil.copy(shot, sys.argv[2])
