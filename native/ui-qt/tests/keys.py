"""Exercise native platform bindings with two successive application languages."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root / ".sync-test").touch()
    for stage, language in (("initial", "en"), ("restart", "test")):
        env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root),
                   SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
                   WINSCP_UITEST="keys-test|" + stage, FREESCP_LANGUAGE=language)
        subprocess.run([sys.argv[1]], env=env, check=True, timeout=35)
