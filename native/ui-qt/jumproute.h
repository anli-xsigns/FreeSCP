#pragma once
#include "enginebridge.h"
#include <algorithm>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>

namespace jumpRoute {
inline bool atom(const std::string &s) {
  return !s.empty() && s.size()<=253 && s.front()!='-' &&
    s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==std::string::npos;
}
inline bool path(const std::string &s) {
  return !s.empty() && s.front()=='/' && s.size()<2048 &&
    s.find_first_of("\n\r\"\\%$")==std::string::npos && s.find('\0')==std::string::npos;
}
inline bool valid(const engine::Jump &hop) {
  auto space=hop.pin.find(' ');
  if (space==std::string::npos || hop.pin.size()>2048 || hop.pin.size()<space+24 ||
      hop.pin.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=",space+1)!=std::string::npos)
    return false;
  auto type=hop.pin.substr(0,space);
  return (type=="ssh-ed25519" || type=="ssh-rsa" || type=="ecdsa-sha2-nistp256") &&
    atom(hop.host) && atom(hop.user) && hop.port>=1 && hop.port<=65535 &&
    (hop.agent?hop.identity.empty():path(hop.identity));
}
struct Files {
  std::string dir;
  int count=0;
  Files()=default;
  Files(const Files &)=delete;
  ~Files() {
    if (dir.empty()) return;
    for (int i=0;i<count;++i) ::unlink(log(i).c_str());
    for (auto name:{"/connect","/config","/known"}) ::unlink((dir+name).c_str());
    ::rmdir(dir.c_str());
  }
  std::string program() const {return dir+"/connect";}
  std::string log(int i) const {return dir+"/error"+std::to_string(i);}
  bool write(const std::string &name,const std::string &data,int mode=0600) const {
    int fd=::open((dir+name).c_str(),O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC,mode);
    if (fd<0) return false;
    auto n=::write(fd,data.data(),data.size());
    return !::close(fd) && n==ssize_t(data.size());
  }
  std::string prepare(const engine::ConnectOptions &o) {
#if !defined(__APPLE__) && !defined(__GLIBC__)
    return "SSH jump chains require macOS or glibc 2.34 or later.";
#elif defined(__GLIBC__)
#if !__GLIBC_PREREQ(2,34)
    return "SSH jump chains require glibc 2.34 or later.";
#endif
#endif
    if (!dir.empty() || o.jumps.empty() || o.jumps.size()>6 || !atom(o.host) ||
        o.port<=0 || o.port>65535 || o.tunnel || o.proxyMethod || o.protocol!=engine::Protocol::Sftp ||
        ::access("/usr/bin/ssh",X_OK)) return "Unsupported SSH jump chain. Use SFTP without a proxy or legacy tunnel.";
    const char *socket=std::getenv("SSH_AUTH_SOCK");
    const std::string agent=socket?socket:"";
    std::string error="Cannot create private SSH jump configuration.";
    char pattern[]="/tmp/freescp-jumps-XXXXXXXX";
    if (!::mkdtemp(pattern)) return error;
    dir=pattern;
    count=int(o.jumps.size());
    std::string config,known;
    auto command=[&](int i,std::string target,int port) {
      return "/usr/bin/ssh -F "+dir+"/config -E "+log(i)+" -W "+target+":"+std::to_string(port)+" jump"+std::to_string(i);
    };
    for (int i=0;i<count;++i) {
      const auto &hop=o.jumps[i];
      auto alias="jump"+std::to_string(i);
      if (!valid(hop) || (hop.agent?!path(agent) : ::access(hop.identity.c_str(),R_OK)))
        return "SSH jump "+std::to_string(i+1)+": check address, identity and pinned public host key.";
      known+=alias+" "+hop.pin+"\n";
      config+="Host "+alias+"\n HostName "+hop.host+"\n User "+hop.user+"\n Port "+std::to_string(hop.port)+
        "\n HostKeyAlias "+alias+"\n";
      if (hop.agent) config+=" IdentityAgent \""+agent+"\"\n IdentityFile none\n";
      else config+=" IdentityAgent none\n IdentitiesOnly yes\n IdentityFile \""+hop.identity+"\"\n";
      if (i) config+=" ProxyCommand "+command(i-1,hop.host,hop.port)+"\n";
    }
    config+="Host *\n UserKnownHostsFile "+dir+"/known\n GlobalKnownHostsFile /dev/null\n"
            " StrictHostKeyChecking yes\n UpdateHostKeys no\n ForwardAgent no\n BatchMode yes\n"
            " PreferredAuthentications publickey\n ConnectTimeout 12\n ConnectionAttempts 1\n LogLevel ERROR\n";
    if (!write("/known",known) || !write("/config",config) ||
        !write("/connect","#!/bin/sh\nexec "+command(count-1,o.host,o.port)+"\n",0700)) return error;
    return {};
  }
  std::string failure(const engine::ConnectOptions &o) const {
    for (int i=0;i<count && i<int(o.jumps.size());++i) {
      struct stat st{};
      if (!::stat(log(i).c_str(),&st) && st.st_size>0)
        return "SSH jump "+std::to_string(i+1)+" ("+o.jumps[i].host+"): check host key, authentication and forwarding.";
    }
    return {};
  }
};
}
