import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
             QT_QPA_PLATFORM="offscreen",FREESCP_KEYCHAIN="off",SYNC_ROOT=str(root),
             WINSCP_INI=str(root/"test.ini"),WINSCP_UITEST="credential-test")
    subprocess.run([sys.argv[1]],env=env,check=True,timeout=30)
