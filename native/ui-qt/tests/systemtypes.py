import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    (root/"a/folder").mkdir(parents=True)
    (root/"b").mkdir()
    for name in ("a/doc.pdf","a/.hidden.txt","a/plain","a/x.unknownext9876","b/sample.png","b/doc.txt"):
        (root/name).touch()
    (root/"a/link").symlink_to("doc.pdf")
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
             QT_QPA_PLATFORM="offscreen",FREESCP_KEYCHAIN="off",SYNC_ROOT=str(root),
             WINSCP_UITEST="system-type-test")
    subprocess.run([sys.argv[1]],env=env,check=True,timeout=30)
