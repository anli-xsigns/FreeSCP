"""Offscreen version history in both languages."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp).resolve()
    (root/".sync-test").touch()
    for phase in ("de_DE","en_US"):
        env=dict(PATH=os.environ["PATH"], HOME=str(root), CFFIXED_USER_HOME=str(root),
                 XDG_CONFIG_HOME=str(root), SYNC_ROOT=str(root), QT_QPA_PLATFORM="offscreen",
                 FREESCP_KEYCHAIN="off", FREESCP_LANGUAGE=phase,WINSCP_UITEST="history-test")
        result=subprocess.run([sys.argv[1]],env=env,capture_output=True,timeout=20)
        assert result.returncode==0 and b"PASS" in result.stderr, result.stderr[-400:]
        print(result.stderr.split(b"PASS")[-1][:90])
