"""Fresh settings for each translation and scale. Verify persistence in a second process."""
import subprocess,sys,tempfile
from pathlib import Path

for scale in ("1","2"):
    for locale in ("de_DE","en_US"):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp).resolve()
            (root/".sync-test").touch()
            for phase in ("initial","restart"):
                env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                         QT_QPA_PLATFORM="offscreen",QT_SCALE_FACTOR=scale,FREESCP_LANGUAGE=locale,
                         SYNC_ROOT=str(root),FREESCP_KEYCHAIN="off",WINSCP_UITEST="bar-layout|"+phase)
                subprocess.run([sys.argv[1]],env=env,timeout=65,check=True)
