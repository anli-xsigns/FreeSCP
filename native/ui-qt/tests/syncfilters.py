"""Shared filters with isolated Qt storage, including a second process."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as home:
    root=Path(home).resolve()
    (root/".sync-test").touch()
    for item in ("local/node_modules/item","local/file.log","second/sub/.keep","second/other/.keep"):
        path=root/item
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_text("sample")
    for phase in ("create","restart"):
        env=dict(HOME=home,CFFIXED_USER_HOME=home,SYNC_ROOT=str(root),PATH="/usr/bin:/bin",
                 QT_QPA_PLATFORM="offscreen",FREESCP_KEYCHAIN="off",WINSCP_UITEST="filters-test|"+phase)
        subprocess.run([sys.argv[1]],env=env,timeout=16,check=True)
    print("PASS examples, invalid line, copies, update, cancel, restart, frozen rules and unlink")
