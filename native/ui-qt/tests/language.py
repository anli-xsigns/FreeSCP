"""Restart the actual UI with a single isolated preference store."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp).resolve()
    (root / ".sync-test").touch()
    for system, command in [
        ("de-CH", "de|0|2|cancel|seed"),
        ("fr-FR", "en|0|1|ok"),
        ("en-US", "de|1|2|cancel"),
        ("de-AT", "de|1|2|ok"),
        ("de-DE", "en|2|0|ok"),
        ("de-AT", "de|0|1|ok"),
        ("en-US", "en|1|0|ok|missing"),
        ("en-US", "en|0|1|cancel"),
    ]:
        env = dict(os.environ, HOME=str(root), CFFIXED_USER_HOME=str(root),
                   SYNC_ROOT=str(root), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
                   TEST_SYSTEM_LANGUAGE=system, WINSCP_UITEST="locale-test|" + command)
        env.pop("FREESCP_LANGUAGE", None)
        env.pop("TEST_CATALOG_MISSING", None)
        if command.endswith("missing"):
            env["TEST_CATALOG_MISSING"] = "1"
        subprocess.run([sys.argv[1]], env=env, check=True, timeout=30)
