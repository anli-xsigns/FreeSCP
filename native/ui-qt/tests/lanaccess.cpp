#include "lanaccess.h"
using namespace lanAccess;
static void require(bool ok) {if (!ok) qFatal("LAN policy test failed");}
int main() {
  require(candidate("Network error: No route to host",false,0));
  require(!candidate("No route to host",true,0) && !candidate("No route to host",false,2));
  for (auto reason:{"Authentication failed","Host key changed","Certificate expired","Password rejected"})
    require(!candidate(QString(reason)+": No route to host",false,0));
  require(!candidate("Connection refused",false,0));
  require(decision(State::Unknown,false,false,1200)==Result::Original);
  require(decision(State::Failed,false,false,100)==Result::Original);
  require(decision(State::Ready,false,false,0)==Result::Original);
  for (int delay:{5000,15000}) {
    for (int i=0;i<delay;i+=100)
      require(decision(State::Restricted,true,false,i)==Result::Wait);
    require(decision(State::Ready,true,false,delay)==Result::Retry);
    require(decision(State::Ready,true,true,delay)==Result::Cancelled);
  }
  require(decision(State::Restricted,true,false,30000)==Result::Timeout);
  require(decision(State::Ready,true,false,30001)==Result::Timeout);
  qInfo("PASS permission delay, cancel, timeout, auth and real routing errors");
}
