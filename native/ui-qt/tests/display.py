"""Isolated UI profiles, offscreen input and rendering at both device scales."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

for scale in ("1", "2"):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        (root / ".sync-test").touch()
        env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root),
                   SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
                   QT_SCALE_FACTOR=scale)
        for command in ("styles-test|initial", "styles-test|restart", "toolbar-test|initial",
                        "icons-test|initial", "icons-test|restart", "toolbar-test|restart"):
            env["WINSCP_UITEST"] = command
            subprocess.run([sys.argv[1]], env=env, check=True, timeout=35)
        if len(sys.argv)==3:
            for image in root.glob("*.png"):
                shutil.copy(image, sys.argv[2])
