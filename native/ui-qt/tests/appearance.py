"""Run each appearance in a new isolated application process."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root / ".sync-test").touch()
    for mode in ("system", "dark", "light"):
        env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root),
                   SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
                   WINSCP_UITEST="appearance-test|" + mode)
        subprocess.run([sys.argv[1]], env=env, check=True, timeout=35)
        assert (root / (mode + "-main.png")).is_file()
    if len(sys.argv) == 3:
        for image in root.glob("*.png"):
            shutil.copy(image, sys.argv[2])
