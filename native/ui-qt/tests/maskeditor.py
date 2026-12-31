"""Verify both mask editor entry points with private Qt settings."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    (root/".sync-test").touch()
    env=dict(PATH="/usr/bin:/bin",HOME=tmp,CFFIXED_USER_HOME=tmp,FREESCP_KEYCHAIN="off",
             QT_QPA_PLATFORM="offscreen",SYNC_ROOT=tmp,WINSCP_UITEST="mask-editor-test")
    subprocess.run([sys.argv[1]],cwd=root,env=env,check=True,timeout=20)
