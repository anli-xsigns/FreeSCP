#!/bin/sh
set -eu
test -e /.dockerenv
ssh-keygen -A >/dev/null
umask 077
head -c 32 /dev/urandom | base64 >/tmp/login
printf 'fixture:%s\n' "$(cat /tmp/login)" | chpasswd
chown fixture /tmp/login
echo 'test bytes' >/home/fixture/sample
chown fixture /home/fixture/sample
/usr/sbin/sshd -f /dev/null -o ListenAddress=127.0.0.1 -p 2222 -o AllowUsers=fixture -o DisableForwarding=yes -o 'Subsystem=sftp internal-sftp'
exec runuser -u fixture -- python3 -B /tmp/linux.py
