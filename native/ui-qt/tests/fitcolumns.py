import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    env=dict(PATH=os.environ["PATH"],HOME=str(root),CFFIXED_USER_HOME=str(root),
             XDG_CONFIG_HOME=str(root),SYNC_ROOT=str(root),QT_QPA_PLATFORM="offscreen",
             FREESCP_KEYCHAIN="off",FREESCP_LOG_DIR=str(root),
             WINSCP_UITEST="fit-test")
    subprocess.run([sys.argv[1]],env=env,timeout=45,check=True)
