  uiCmd["folder-service-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto signal=[&](QString name) {
      QFile f(root+"/"+name);
      require(f.open(QIODevice::WriteOnly),"marker");
    };
    auto wait=[&](auto ready) {
      QElapsedTimer timer;
      timer.start();
      while (!ready()) {
        require(timer.elapsed()<25000,"service timeout");
        QApplication::processEvents(QEventLoop::AllEvents,40);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    };
    signal("started");
    wait([&]{return left->path()==root+"/First Folder";});
    require(!nextJob && tabSessions.empty(),"only local folder");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    QFile credentials(root+"/server");
    require(credentials.open(QIODevice::ReadOnly),"fixture");
    o.port=credentials.readLine().trimmed().toInt();
    o.password=credentials.readLine().trimmed().toStdString();
    require(connectWith(o),"private SFTP");
    const int id=visibleSession();
    const auto remote=right->path();
    signal("connected");
    const auto target=root+"/Grüner Ordner";
    wait([&]{return left->path().normalized(QString::NormalizationForm_C)==target;});
    signal("opened");
    wait([&]{return window.statusBar()->currentMessage().contains("exactly one");});
    signal("multiple");
    wait([&]{return window.statusBar()->currentMessage().contains("permissions");});
    require(!nextJob && visibleSession()==id && remote==right->path() &&
      left->path().normalized(QString::NormalizationForm_C)==target,"no side effects");
#include "artworkdriver.h"
    signal("complete");
  };
