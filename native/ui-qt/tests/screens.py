"""Isolated offscreen display scaling and logical screen topology regression."""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

for width,height,scale in [(1440,900,1),(1920,1080,1.5),(2560,1600,2)]:
    with tempfile.TemporaryDirectory() as home:
        root=Path(home).resolve()
        (root/".sync-test").touch()
        (root/"sample.txt").touch()
        config=root/"screen.json"
        config.write_text(json.dumps({"screens":[dict(name="Virtual",x=0,y=0,width=width,height=height)]}))
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                 FREESCP_KEYCHAIN="off",WINSCP_UITEST="screens-test",QT_SCALE_FACTOR=str(scale),
                 QT_QPA_PLATFORM="offscreen:configfile="+str(config))
        subprocess.run([sys.argv[1]],env=env,check=True,timeout=30)
