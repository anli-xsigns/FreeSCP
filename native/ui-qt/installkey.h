#pragma once
#include "hostkeys.h"
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>

namespace installKey {
struct Key {
  QByteArray line;
  QString fingerprint;
};
inline Key read(const QString &path)
{
  QFile file(path);
  if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) return {};
  auto line=file.read(8193);
  if (line.size()>8192 || !file.atEnd() || line.contains('\0')) return {};
  if (line.endsWith('\n')) line.chop(1);
  if (line.endsWith('\r')) line.chop(1);
  if (line.contains('\n') || line.contains('\r')) return {};
  const auto parts=line.simplified().split(' ');
  if (parts.size()<2) return {};
  // Only the validated canonical pair ever leaves the client.
  const auto blob=QByteArray::fromBase64(parts[1],QByteArray::AbortOnBase64DecodingErrors);
  const auto pair=parts[0]+" "+blob.toBase64();
  if (blob.isEmpty() || hostkeys::decodeLine(QString::fromLatin1(parts[0]),QString::fromLatin1(pair)).isEmpty()) return {};
  return {pair,hostkeys::fingerprint(blob)};
}

// Run in the existing SCP shell only. No user-supplied path or shell fragment.
inline QJsonObject request(int session,const QByteArray &key={},const QString &expected={})
{
  static const QByteArray program=QByteArray(R"PY(
import os,stat,sys,json,pwd,hashlib,fcntl,base64,shlex
def check(ok):
    if not ok: sys.exit(1)
def info(fd):
    s=os.fstat(fd)
    check(s.st_uid==os.geteuid() and not s.st_mode & 0o022)
    return s
def stamp(fd):
    s=info(fd)
    return (s.st_dev,s.st_ino,s.st_size,s.st_mtime_ns,s.st_ctime_ns)
account=pwd.getpwuid(os.geteuid())
home=account.pw_dir
check(home.startswith('/') and os.path.realpath(home)==home)
flags=os.O_DIRECTORY|os.O_NOFOLLOW|os.O_RDONLY
h=os.open(home,flags)
info(h)
key=base64.b64decode(sys.argv[1])
name='authorized_keys'
d=f=None
data=b''
def snapshot():
    state=(account.pw_name,home,stamp(h),stamp(d) if d!=None else None,stamp(f) if f!=None else None)
    return hashlib.sha256(repr(state).encode()+data).hexdigest()
try:
    d=os.open('.ssh',flags,dir_fd=h)
    info(d)
    f=os.open(name,os.O_NOFOLLOW|os.O_NONBLOCK|(os.O_RDWR|os.O_APPEND if key else os.O_RDONLY),dir_fd=d)
except FileNotFoundError:
    pass
if f!=None:
    fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
    s=info(f)
    check(stat.S_ISREG(s.st_mode) and s.st_nlink==1 and s.st_size<=4194304)
    data=os.read(f,s.st_size+1)
    check(len(data)==s.st_size)
token=snapshot()
if not key:
    print(json.dumps(dict(user=account.pw_name,path=home+'/.ssh/'+name,token=token)))
    sys.exit()
check(token==sys.argv[2])
if d==None:
    os.mkdir('.ssh',0o700,dir_fd=h)
    d=os.open('.ssh',flags,dir_fd=h)
    info(d)
    os.fchmod(d,0o700)
info(d)
check(os.path.samestat(os.stat('.ssh',dir_fd=h,follow_symlinks=False),os.fstat(d)))
if f==None:
    f=os.open(name,os.O_CREAT|os.O_EXCL|os.O_WRONLY|os.O_NOFOLLOW|os.O_APPEND,0o600,dir_fd=d)
    os.fchmod(f,0o600)
else:
    check(os.path.samestat(os.stat(name,dir_fd=d,follow_symlinks=False),os.fstat(f)))
    for line in data.splitlines():
        if line.lstrip().startswith(b'#'): continue
        fields=shlex.shlex(line.decode('utf-8','surrogateescape'),posix=True)
        fields.whitespace_split=True
        fields.commenters=''
        first=fields.get_token()
        kind,blob=key.decode('ascii').split()
        if (first==kind or fields.get_token()==kind) and fields.get_token()==blob:
            print('{"result":"duplicate"}')
            sys.exit()
    check(snapshot()==token)
line=(b'\n' if data and not data.endswith(b'\n') else b'')+key+b'\n'
check(os.write(f,line)==len(line))
os.fsync(f)
print('{"result":"installed"}')
)PY").toBase64();
  auto r=engine::runCommand(session,"/",{"/usr/bin/python3","-I","-c",
    "import base64;exec(base64.b64decode('"+program.toStdString()+"'))",
    key.toBase64().toStdString(),expected.toStdString()});
  return r.code==0 ? QJsonDocument::fromJson(QByteArray::fromStdString(r.output)).object() : QJsonObject{};
}

inline QString install(QWidget *parent,int session,const QString &path)
{
  const auto key=read(path);
  if (key.line.isEmpty()) return FscText::tr("Select a single valid OpenSSH public key.");
  const auto host=engine::commandHost(session);
  const auto preview=request(session);
  const auto token=preview.value("token").toString();
  if (host.empty() || token.size()!=64) return FscText::tr("Cannot safely inspect the SSH account. Requires SCP and Python 3.");
  QMessageBox box(QMessageBox::Question,FscText::tr("Install public key"),
    FscText::tr("Allow SSH access with this key?\nHost: %1\nAccount: %2\nFile: %3\nFingerprint: %4")
      .arg(QString::fromStdString(host),preview.value("user").toString(),preview.value("path").toString(),key.fingerprint),
    QMessageBox::Yes|QMessageBox::Cancel,parent);
  box.setTextFormat(Qt::PlainText);
  box.setDefaultButton(QMessageBox::Cancel);
  if (box.exec()!=QMessageBox::Yes) return {};
  if (engine::commandHost(session)==host) {
    const auto result=request(session,key.line,token).value("result").toString();
    if (result=="installed") return FscText::tr("Public key installed.");
    if (result=="duplicate") return FscText::tr("Public key already present.");
  }
  return FscText::tr("Installation could not be confirmed. Check the session, file and permissions.");
}
}
