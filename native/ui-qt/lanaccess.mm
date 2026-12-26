#import <Network/Network.h>
#include "lanaccess.h"
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTimer>
#include <atomic>
#include <memory>

namespace lanAccess {
// Query the policy for this exact endpoint without sending credentials, an
// application datagram or opening a second TCP connection.
Result wait(QString host,int port,std::function<bool()> cancelled,std::function<void()> explain) {
  if (@available(macOS 15.0,*)) {
    auto endpoint=nw_endpoint_create_host(host.toUtf8().constData(),QByteArray::number(port).constData());
    if (!endpoint) return Result::Original;
    auto parameters=nw_parameters_create_secure_udp(NW_PARAMETERS_DISABLE_PROTOCOL,NW_PARAMETERS_DEFAULT_CONFIGURATION);
    auto connection=nw_connection_create(endpoint,parameters);
    if (!connection) return Result::Original;
    auto state=std::make_shared<std::atomic<State>>(State::Unknown);
    __weak nw_connection_t weak=connection;
    nw_connection_set_queue(connection,dispatch_get_main_queue());
    nw_connection_set_state_changed_handler(connection,^(nw_connection_state_t s,nw_error_t) {
      if (s==nw_connection_state_ready) *state=State::Ready;
      if (s==nw_connection_state_failed) *state=State::Failed;
      if (s==nw_connection_state_waiting) {
        auto live=weak;
        if (!live) return;
        auto path=nw_connection_copy_current_path(live);
        if (path && nw_path_get_unsatisfied_reason(path)==nw_path_unsatisfied_reason_local_network_denied)
          *state=State::Restricted;
      }
    });
    nw_connection_start(connection);
    QElapsedTimer elapsed;
    elapsed.start();
    bool restricted=false;
    Result result=Result::Wait;
    while (result==Result::Wait) {
      const auto current=state->load();
      if (current==State::Restricted && !restricted) { restricted=true; explain(); }
      result=decision(current,restricted,cancelled(),elapsed.elapsed());
      if (result!=Result::Wait) break;
      QEventLoop loop;
      QTimer::singleShot(80,&loop,&QEventLoop::quit);
      loop.exec();
    }
    nw_connection_cancel(connection);
    return result;
  }
  return Result::Original;
}
}
