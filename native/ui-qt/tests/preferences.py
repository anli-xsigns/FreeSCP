"""Export and restore preferences in distinct isolated Qt processes."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp).resolve()
    for stage in ("export", "import", "restart", "initial", "restart-search"):
        root = base / ("export" if stage == "export" else "search" if stage in ("initial", "restart-search") else "import")
        root.mkdir(exist_ok=True)
        (root / ".sync-test").touch()
        command = "preferences-test|" if root.name=="search" else "settings-file|"
        env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root),
                   SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
                   SETTINGS_FIXTURE=str(base / "prefs.json"), WINSCP_UITEST=command + stage)
        if root.name=="search":
            env["FREESCP_LANGUAGE"]="de_DE" if stage=="initial" else "en_US"
        subprocess.run([sys.argv[1]], env=env, check=True, timeout=35)
