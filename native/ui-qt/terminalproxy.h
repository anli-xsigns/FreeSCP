#pragma once
#include "enginebridge.h"
#include <QLocalServer>
#include <QLocalSocket>
#include <QTcpSocket>
#include <QNetworkProxy>
#include <QTemporaryDir>
#include <QTimer>
#include <QFileInfo>

namespace sshTerminal {
// OpenSSH and nc see only a short private socket path. This object owns the
// authenticated upstream socket for exactly one session, including ProxyJump.
class Route final:public QObject {
  QTemporaryDir directory{"/tmp/freescp-XXXXXX"};
  QLocalServer listener;
  QLocalSocket *client=nullptr;
  QTcpSocket upstream;
  QTimer timeout;
  QByteArray host,user,password,input;
  int port=0,method=0;
  enum Phase { Method,Password,Connect,Ready,Closed } phase=Connect;
  static constexpr int limit=128*1024;
  void close() {
    if (phase==Closed) return;
    phase=Closed;
    listener.close();
    timeout.stop();
    password.fill(0);
    upstream.abort();
    if (client) client->disconnectFromServer();
  }
  void pump(QIODevice *from,QIODevice *to) {
    if (phase!=Ready) return;
    while (from->bytesAvailable() && to->bytesToWrite()<limit) {
      auto bytes=from->read(16384);
      if (bytes.isEmpty() || to->write(bytes)!=bytes.size()) {close();return;}
    }
  }
  QByteArray address() const {
    const auto ip=QHostAddress(QString::fromUtf8(host));
    if (ip.protocol()==QAbstractSocket::IPv4Protocol) {
      const auto n=ip.toIPv4Address();
      return QByteArray(1,char(1))+char(n>>24)+char(n>>16)+char(n>>8)+char(n);
    }
    if (ip.protocol()==QAbstractSocket::IPv6Protocol) {
      auto v=ip.toIPv6Address();
      return QByteArray(1,char(4))+QByteArray(reinterpret_cast<const char*>(v.c),16);
    }
    return QByteArray(1,char(3))+char(host.size())+host;
  }
  QByteArray number() const {return QByteArray(1,char(port>>8))+char(port);}
  void begin() {
    if (method==1) {
      const auto a=address();
      QByteArray msg("\4\1",2);
      msg+=number();
      msg+=a[0]==1?a.mid(1):QByteArray("\0\0\0\1",4);
      msg+=user+char(0);
      if (a[0]!=1) msg+=host+char(0);
      upstream.write(msg);
    } else if (method==2) {
      phase=Method;
      upstream.write(user.isEmpty()?QByteArray("\5\1\0",3):QByteArray("\5\2\0\2",4));
    } else {
      auto target=(host.contains(':')?"["+host+"]":host)+":"+QByteArray::number(port);
      auto request="CONNECT "+target+" HTTP/1.1\r\nHost: "+target+"\r\n";
      if (!user.isEmpty()) request+="Proxy-Authorization: Basic "+(user+":"+password).toBase64()+"\r\n";
      upstream.write(request+"\r\n");
    }
    if (method!=2) password.fill(0);
  }
  void receive() {
    if (phase==Closed) return;
    if (phase==Ready) {pump(&upstream,client);return;}
    input+=upstream.readAll();
    if (input.size()<2) return;
    if (phase==Method || phase==Password) {
      if (input.size()!=2) return close();
      const auto v=input[0],response=input[1];
      input.clear();
      if (phase==Method && v==5 && response==2 && !user.isEmpty()) {
        phase=Password;
        upstream.write(QByteArray(1,char(1))+char(user.size())+user+char(password.size())+password);
        password.fill(0);
        return;
      }
      if (v!=(phase==Method?5:1) || response!=0) return close();
      phase=Connect;
      password.fill(0);
      upstream.write(QByteArray("\5\1\0",3)+address()+number());
      return;
    }
    int n=0;
    if (method==1) {
      if (input[0]!=0 || input[1]!=90) return close();
      n=8;
    } else if (method==2) {
      if (input.size()<5) return;
      if (input[0]!=5 || input[1]!=0 || input[2]!=0) return close();
      n=input[3]==1?10:input[3]==4?22:input[3]==3?7+quint8(input[4]):0;
      if (!n) return close();
    } else {
      int end=input.indexOf("\r\n\r\n");
      if (end<0) {if (input.size()>16384) close();return;}
      const auto status=input.left(input.indexOf("\r\n")).split(' ');
      if (end>16384 || (status.value(0)!="HTTP/1.1" && status.value(0)!="HTTP/1.0") ||
          status.value(1)!="200") return close();
      n=end+4;
    }
    if (input.size()<n) return;
    timeout.stop();
    phase=Ready;
    if (input.size()>n) client->write(input.mid(n));
    input.clear();
    pump(client,&upstream);
  }
public:
  static bool needed(const engine::ConnectOptions &o) {return o.proxyMethod!=0 && !engine::proxyBypassed(o);}
  static bool supported(const engine::ConnectOptions &o) {
    return !needed(o) || (o.proxyMethod>=1 && o.proxyMethod<=3 && QFileInfo("/usr/bin/nc").isExecutable() &&
      !o.proxyHost.empty() && o.proxyPort>0 && o.proxyPort<=65535 &&
      o.proxyUser.size()<=255 && o.proxyPassword.size()<=255 &&
      o.proxyUser.find(char(0))==std::string::npos && (o.proxyMethod!=3 || o.proxyUser.find(':')==std::string::npos));
  }
  ~Route() override {close();}
  QString start(const engine::ConnectOptions &o) {
    if (!directory.isValid() || !needed(o) || !supported(o)) return {};
    host=QByteArray::fromStdString(o.tunnel?o.tunnelHost:o.host);
    port=o.tunnel?o.tunnelPort:o.port;
    if (host.isEmpty() || host.size()>255 || host.contains('\r') || host.contains('\n') || host.contains(char(0))) return {};
    user=QByteArray::fromStdString(o.proxyUser);
    password=QByteArray::fromStdString(o.proxyPassword);
    method=o.proxyMethod;
    const auto path=directory.filePath("socket");
    listener.setSocketOptions(QLocalServer::UserAccessOption);
    if (!listener.listen(path)) return {};
    upstream.setProxy(QNetworkProxy::NoProxy);
    upstream.setReadBufferSize(limit);
    connect(&timeout,&QTimer::timeout,this,[this]{close();});
    timeout.start(15000);
    connect(&listener,&QLocalServer::newConnection,this,[this,proxy=QString::fromStdString(o.proxyHost),p=o.proxyPort] {
      if (client || phase==Closed) return;
      client=listener.nextPendingConnection();
      listener.close();
      if (!client) return close();
      client->setReadBufferSize(limit);
      connect(client,&QLocalSocket::disconnected,this,[this]{close();});
      connect(client,&QLocalSocket::readyRead,this,[this]{pump(client,&upstream);});
      connect(client,&QLocalSocket::bytesWritten,this,[this]{pump(&upstream,client);});
      upstream.connectToHost(proxy,p);
    });
    connect(&upstream,&QTcpSocket::connected,this,[this]{begin();});
    connect(&upstream,&QTcpSocket::errorOccurred,this,[this]{close();});
    connect(&upstream,&QTcpSocket::disconnected,this,[this]{close();});
    connect(&upstream,&QTcpSocket::readyRead,this,[this]{receive();});
    connect(&upstream,&QTcpSocket::bytesWritten,this,[this]{pump(client,&upstream);});
    return " ProxyCommand /usr/bin/nc -U "+path+"\n";
  }
};
}
