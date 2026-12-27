"""Enable verified local backups during SFTP preview tests."""
import os
os.environ["PREVIEW_MODE"]="backup"
import deploypreview
