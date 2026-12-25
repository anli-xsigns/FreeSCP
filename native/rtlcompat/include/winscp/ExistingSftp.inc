// Included beside TSFTPPacket, which is private to SftpFileSystem.cpp.
// The watcher must never create, rename, unlink or truncate by pathname.
#include <unistd.h>
bool TSFTPFileSystem::NativeUpdateExisting(const UnicodeString &path, int fd, __int64 length)
{
  if (path.IsEmpty() || path[1]!=L'/' || length<0) throw Exception(L"Invalid update target");
  auto check = [&](TSFTPPacket &packet,bool folder) {
    if (FVersion>=4) packet.AddCardinal(SSH_FILEXFER_ATTR_SIZE | SSH_FILEXFER_ATTR_PERMISSIONS);
    SendPacketAndReceiveResponse(&packet,&packet,SSH_FXP_ATTRS);
    const auto flags=packet.GetCardinal();
    unsigned type=FVersion>=4 ? packet.GetByte() : 0;
    const __int64 size=(flags & SSH_FILEXFER_ATTR_SIZE) ? packet.GetInt64() : -1;
    if (FVersion<4) {
      if (flags & SSH_FILEXFER_ATTR_UIDGID) { packet.GetCardinal(); packet.GetCardinal(); }
      if (flags & SSH_FILEXFER_ATTR_PERMISSIONS) {
        const auto mode=packet.GetCardinal() & 0170000;
        type=mode==0100000 ? SSH_FILEXFER_TYPE_REGULAR : mode==0040000 ? SSH_FILEXFER_TYPE_DIRECTORY : 0;
      }
    }
    if (folder ? type!=SSH_FILEXFER_TYPE_DIRECTORY : (type!=SSH_FILEXFER_TYPE_REGULAR || size<0))
      throw Exception(L"Missing or unsafe file attributes");
    return size;
  };
  auto inspect = [&] {
    for (int i=2;i<=path.Length();++i) if (path[i]==L'/') {
      TSFTPPacket parent(SSH_FXP_LSTAT);
      AddPathString(parent,path.SubString(1,i-1));
      check(parent,true);
    }
    TSFTPPacket target(SSH_FXP_LSTAT);
    AddPathString(target,path);
    return check(target,false);
  };
  const auto original=inspect();
  const auto handle=SFTPOpenRemoteFile(path,SSH_FXF_READ|SSH_FXF_WRITE);
  auto closeHandle=[&] {
    TSFTPPacket request(SSH_FXP_CLOSE);
    request.AddString(handle);
    SendPacketAndReceiveResponse(&request,&request,SSH_FXP_STATUS);
  };
  bool changed=original!=length;
  try {
    TSFTPPacket attrs(SSH_FXP_FSTAT);
    attrs.AddString(handle);
    if (check(attrs,false)!=original || inspect()!=original)
      throw Exception(L"Target changed during open");
    char block[16384];
    for (__int64 offset=0;offset<length;) {
      const int n=length-offset>__int64(sizeof(block)) ? int(sizeof(block)) : int(length-offset);
      if (::pread(fd,block,n,offset)!=n) throw Exception(L"Local file changed during read");
      if (!changed) {
        TSFTPPacket read(SSH_FXP_READ);
        read.AddString(handle);
        read.AddInt64(offset);
        read.AddCardinal(n);
        SendPacketAndReceiveResponse(&read,&read,SSH_FXP_DATA);
        auto bytes=read.GetRawByteString();
        if (bytes.Length()!=n) throw Exception(L"Incomplete server read");
        changed=memcmp(bytes.c_str(),block,n)!=0;
      }
      if (changed) {
        TSFTPPacket write(SSH_FXP_WRITE);
        write.AddString(handle);
        write.AddInt64(offset);
        write.AddData(block,n);
        SendPacketAndReceiveResponse(&write,&write,SSH_FXP_STATUS);
      }
      offset+=n;
    }
    if (original>length) {
      TSFTPPacket resize(SSH_FXP_FSETSTAT);
      resize.AddString(handle);
      resize.AddCardinal(SSH_FILEXFER_ATTR_SIZE);
      if (FVersion>=4) resize.AddByte(SSH_FILEXFER_TYPE_REGULAR);
      resize.AddInt64(length);
      SendPacketAndReceiveResponse(&resize,&resize,SSH_FXP_STATUS);
    }
  } catch (...) {
    try { closeHandle(); } catch (...) {}
    throw;
  }
  closeHandle();
  return changed;
}
