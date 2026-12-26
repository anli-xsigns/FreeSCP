"""Keyboard-only conflict flow, isolated profile and local directories."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

for language in ("de", "en"):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp).resolve()
        (root/".sync-test").touch()
        (root/"left/sub").mkdir(parents=True)
        (root/"right").mkdir()
        (root/"left/sub/sample.txt").write_text("source")
        target=root/"right/sample.txt"
        target.write_text("keep")
        env=dict(PATH=os.environ["PATH"],HOME=str(root),CFFIXED_USER_HOME=str(root),
                 XDG_CONFIG_HOME=str(root),SYNC_ROOT=str(root),QT_QPA_PLATFORM="offscreen",
                 FREESCP_KEYCHAIN="off",FREESCP_LOG_DIR=str(root),
                 FREESCP_LANGUAGE="de_DE" if language=="de" else "en_US",
                 WINSCP_UITEST="access-test|"+language)
        result=subprocess.run([sys.argv[1]],env=env,timeout=15)
        assert result.returncode==0 and target.read_text()=="keep",language
