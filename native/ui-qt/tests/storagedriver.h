  uiCmd["storage-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const storage::History history{qEnvironmentVariable("SYNC_ROOT")+"/history"};
    if (args.first().startsWith("forecast")) {
      constexpr qint64 g=1ll<<30;
      const auto base=QDateTime::fromString("2026-01-01T00:00:00.000Z",Qt::ISODateWithMs);
      const auto now=base.addDays(2);
      if (args.first()=="forecast-seed") {
        require(history.saveSpace("a","/data","quota",200*g,95*g,base) && history.series().isEmpty(),"off");
        QSettings().setValue("storage/history",true);
        for (int i=0;i<3;++i) {
          require(history.saveSpace("same@a","/data","quota",200*g,(100-10*i)*g,base.addDays(i)),"sample");
          require(history.saveSpace("same@b","/data","quota",200*g,100*g,base.addDays(i)),"stable");
        }
        storage::configure("same@a","/data",storage::Metric::Free,50*g,true);
        return;
      }
      auto data=history.read(storage::spaceId("same@a","/data"));
      auto other=history.read(storage::spaceId("same@b","/data"));
      auto predict=[&](QJsonArray rows){return storage::trend(rows,50*g,now);};
      require(predict(data).estimate==now.addDays(3) && predict(data).daily==-10*g &&
          !predict(other).estimate.isValid(),"three days after restart");
      require(storage::trend(data,80*g,now).reached && storage::trend(data,50*g,now.addDays(2)).stale,"threshold and age");
      auto mutate=[&](int index,QString key,QJsonValue value) {
        auto rows=data;
        auto item=rows.at(index).toObject();
        item[key]=value;
        rows[index]=item;
        return predict(rows);
      };
      require(!mutate(2,"capacity",300*g).estimate.isValid() && !mutate(1,"basis","device").estimate.isValid(),"capacity basis");
      require(!mutate(1,"complete",false).estimate.isValid() && !mutate(0,"target","other").estimate.isValid(),"incomplete and foreign");
      require(mutate(1,"time",base.addSecs(300).toString(Qt::ISODateWithMs)).estimate==now.addDays(3),"uneven intervals");
      require(!predict({data.first(),data.first(),data.first()}).estimate.isValid(),"zero span");
      auto gap=data.at(1).toObject();
      gap["complete"]=false;
      data.insert(1,gap);
      require(predict(data).estimate==now.addDays(3),"skip missing");
      QTimer::singleShot(0,&window,[&]{
        auto *d=QApplication::activeModalWidget();
        auto *series=d->findChild<QComboBox*>();
        series->setCurrentIndex(series->findData(storage::spaceId("same@a","/data")));
        auto *stats=d->findChild<QLabel*>("spaceTrend");
        require(stats && stats->text().contains(now.addDays(3).toLocalTime().toString(Qt::ISODate)),"estimate shown");
        d->close();
      });
      storage::timeline(&window,{},storage::Scan{},history);
      qInfo("PASS storage forecast");
      return;
    }
    if (args.first()=="history") {
      const auto now=QDateTime::currentDateTime();
      require(!storage::evaluate("first","/data",storage::Metric::Free,99,now,true).isEmpty(),"rule after restart");
      require(history.series().size()==4,"separate persisted keys");
      auto id=storage::seriesId("first","/data",false);
      auto list=history.read(id);
      require(list.size()==2 && list.first().toObject()["complete"].toBool(),"retained newest");
      require(list.first().toObject()["entries"].toArray().first().toObject()["total"].toInteger()==102 &&
        list.last().toObject()["entries"].toArray().first().toObject()["total"].toInteger()==101,"immutable values");
      storage::Scan a;
      a.root="/";
      a.entries["/"].folder=true;
      a.entries["/"].total=100;
      a.entries["/a"].total=80;
      a.entries["/gone"].total=20;
      a.entries["/zero"].total=0;
      auto b=a;
      b.entries["/"].total=125;
      b.entries["/a"].total=60;
      b.entries.remove("/gone");
      b.entries["/new"].total=55;
      b.entries["/zero"].total=10;
      const auto before=storage::snapshot("first",a);
      auto after=storage::snapshot("first",b);
      require(storage::changes(before,storage::snapshot("other",b),true).isEmpty(),"target guard");
      const auto rows=storage::changes(before,after,true);
      require(rows.size()==5 && rows[0].state=="New" && rows[1].delta==25 && rows[1].percent=="+25 %" &&
        rows[2].percent=="—" && rows[3].percent=="-25 %" && rows[4].state=="Removed","growth sorting and percentages");
      require(storage::changes(before,after,false).first().delta==-20,"decrease sorting");
      after["complete"]=false;
      require(!storage::changes(before,after,true).last().known,"missing in partial scan");
      QTimer::singleShot(0,&window,[]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto combos=d->findChildren<QComboBox*>();
        require(combos.size()==2 && combos[0]->currentText()!=combos[1]->currentText(),"two times");
        d->findChild<QCheckBox*>()->click();
        require(d->findChild<QTableWidget*>()->rowCount()>0,"offline comparison");
        d->reject();
      });
      storage::compareHistory(&window,list,0);
      const auto out=qEnvironmentVariable("SYNC_ROOT")+"/report";
      a.entries["=SUM(2,3)"].total=123;
      a.entries["/Ä,\"<script>\n"].complete=false;
      a.entries["/"].complete=false;
      const auto input=storage::snapshot("private-marker",a);
      auto data=storage::report(input,{},{});
      require(storage::report(before,after,"gone").rows.first().last().isEmpty(),"unknown not zero");
      require(storage::saveReport(data,false,out+".csv") && storage::saveReport(data,true,out+".html"),"report writes");
      require(!storage::saveReport(data,true,qEnvironmentVariable("SYNC_ROOT")),"report write failure");
      QTimer::singleShot(0,&window,[] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *scope=d->findChildren<QComboBox*>().first();
        require(scope->count()==2,"select comparison");
        scope->setCurrentIndex(1);
        d->findChild<QLineEdit*>()->setText("/large");
        require(d->findChild<QTableWidget*>()->rowCount()==1,"filtered export");
        d->reject();
      });
      storage::exportDialog(&window,"first",a,history);
      qInfo()<<"PASS export preview, partial data, comparison, cancel and write failure";
      qInfo()<<"PASS offline growth, shrinkage, unknown, zero and root difference";
      QTimer::singleShot(0,&window,[] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->findChildren<QComboBox*>().first()->count()==4 &&
          d->findChild<QTableWidget*>()->rowCount()>0,"offline timeline populated");
        d->reject();
      });
      storage::timeline(&window,{},storage::Scan{},history);
      list.removeAt(0);
      require(history.write(id,list) && history.read(id).size()==1,"single delete");
      require(history.write(id,{}) && history.series().size()==3,"clear one series");
      qInfo()<<"PASS offline history after restart, identity, root, units, retention, deletion";
      return;
    }
    const bool shell=args.first()=="scp" || args.first()=="bench" || args.first()=="silent";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=shell ? engine::Protocol::Scp : engine::Protocol::Sftp;
    const bool resume=args.first().startsWith("restore");
    if (resume) {
      o.siteId="stable-profile";
      o.remoteDir="/data";
      QSettings().setValue("storage/history",args.first()!="restore-off");
    }

    auto pumpUntil=[&](auto ready,int ms=20000) {
      QElapsedTimer limit;
      limit.start();
      while (!ready()) {
        require(limit.elapsed()<ms,"storage timeout");
        QApplication::processEvents(QEventLoop::AllEvents,20);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
    };
    auto acceptScan=[&](QString path) {
      QTimer::singleShot(0,&window,[]{
        auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        require(box,"scan confirmation");
        box->button(QMessageBox::Yes)->click();
      });
      analyzeStorage(right,path);
      require(right->history->measurement && !gTransferRunning,"background start");
    };
    if (args.first()=="picker") {
#include "storagepicker.h"
      return;
    }
    if (args.first().startsWith("refresh-")) {
#include "storagerefresh.h"
      return;
    }
    require(connectWith(o),"test connection");
    auto sizeCell=[](FilePanel *pane,const QString &name) {
      auto *model=pane->view()->model();
      for (int i=0;i<model->rowCount();++i)
        if (model->index(i,0).data().toString()==name) return model->index(i,1);
      return QModelIndex();
    };
    if (args.first()=="browse") {
      auto wait=[&]{pumpUntil([&]{return analyses.isEmpty();});};
      auto settle=[] {
        QEventLoop loop;
        QTimer::singleShot(750,&loop,&QEventLoop::quit);
        loop.exec();
      };
      for (auto *pane:{left,right}) {
        const auto base=(pane==left?qEnvironmentVariable("SYNC_ROOT")+"/local":QString())+"/sizes";
        require(pane->navigate(base) && !browseEnabled(pane),"browse default");
        auto owner=pane->history;
        setBrowse(pane,true);
        require(browseEnabled(pane) && !browseEnabled(pane==left?right:left),"separate preference");
        pumpUntil([&]{return pane->sizeOf("one")==31 && pane->sizeOf("three")==9;});
        wait();
        require(owner->browse.listings==5 && !owner->measurement,"browse subtrees");
        require(pane->navigate(base+"/one") && pane->sizeOf("deep")==30,"child cached");
        require(pane->navigate(base),"browse return");
        settle();
        require(analyses.isEmpty() && pane->sizeOf("two")==7,"reuse on return");
        owner->browse.invalidate(base+"/two");
        require(pane->navigate(base),"stale refresh");
        pumpUntil([&]{return owner->browse.reusable(base+"/two",false);});
        require(owner->browse.listings==1,"refresh stale only");
        setBrowse(pane,false);
      }
      auto owner=right->history;
      owner->fixedStorageRoot="/stop";
      require(right->navigate("/partial"),"partial");
      setBrowse(right,true);
      pumpUntil([&]{return owner->browse.entries.contains("/partial/denied") && !owner->browsing;});
      require(!right->hasDirSize("denied"),"permission denied is not zero");
      require(right->navigate("/stop"),"slow fixture");
      pumpUntil([&]{return owner->browsing && owner->browsing->path()=="/stop/slow";});
      auto job=owner->browsing;
      setBrowse(right,false);
      require(job->stop,"disable cancels");
      wait();
      setBrowse(right,true);
      pumpUntil([&]{return owner->browsing && owner->browsing->path()=="/stop/slow";});
      job=owner->browsing;
      for (auto *button:window.findChildren<QPushButton*>("cancelStorage"))
        if (button->isVisible()) button->click();
      require(job->stop,"cancel button");
      wait();
      settle();
      require(!owner->browsing && analyses.isEmpty(),"no restart after cancellation");
      require(right->navigate("/stop"),"new request");
      pumpUntil([&]{return owner->browsing && owner->browsing->path()=="/stop/slow";});
      job=owner->browsing;
      require(right->navigate("/sizes"),"navigate during measurement");
      require(job->stop,"old path cancelled");
      wait();
      setBrowse(right,false);
      require(!owner->browsing && !owner->measurement,"disable");
      analyzeStorage(right,"/stop",ScanMode::Automatic);
      auto full=owner->measurement;
      require(full && right->navigate("/sizes"),"independent scan");
      setBrowse(right,true);
      pumpUntil([&]{return !owner->measurement && !owner->browsing && right->sizeOf("one")==31;});
      require(!full->stop && owner->analysis.root=="/stop" && owner->fixedStorageRoot=="/stop","independent result retained");
      require(right->navigate("/stop"),"covered");
      settle();
      require(analyses.isEmpty() && !owner->browsing,"full result reused");
      setBrowse(right,false);
      qInfo("PASS browsing");
      return;
    }
    if (args.first()=="sizes") {
      for (auto *pane:{left,right}) {
        const QString base=(pane==left?qEnvironmentVariable("SYNC_ROOT")+"/local":QString())+"/sizes";
        require(pane->navigate(base),"sizes fixture");
        pane->onActivated();
        auto &scan=pane->history->analysis;
        auto wait=[&]{pumpUntil([&]{return analyses.isEmpty();});};
        pane->selectNames({"one","two"});
        doCalcSizes();
        require(pane->history->measurement && !gTransferRunning && !btnCancel->isEnabled(),"own job");
        wait();
        require(scan.selection && !storage::complete(scan) && pane->sizeOf("one")==31 && pane->sizeOf("two")==7 &&
                !pane->hasDirSize("three") && scan.listings==4,"only selected subtrees");
        require(sizeCell(pane,"one").data().toString()==u8(engine::formatSize(31)),"recursive size column");
        doCalcSizes();
        require(analyses.isEmpty(),"same selection reused");
        pane->view()->clearSelection();
        pane->selectNames({"plain"});
        doCalcSizes();
        wait();
        require(scan.listings==1 && pane->sizeOf("three")==9,"all folders, cached siblings");
        analyzeStorage(pane,base+"/one",ScanMode::Analyze);
        require(analyses.isEmpty() && pane->path()==base+"/one" && pane->sizeOf("deep")==30,
                "sizes to analysis and nested size");
        pane->navigate(base);
        require(pane->sizeOf("one")==31,"back to parent");
        QTimer::singleShot(0,&window,[]{
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box,"full scan confirmation");
          box->button(QMessageBox::Yes)->click();
        });
        analyzeStorage(pane,base,ScanMode::Analyze);
        wait();
        require(storage::complete(scan) && scan.entries.value(base).total==52 && scan.listings==1,"reuse beneath parent");
        pane->selectNames({"one"});
        doCalcSizes();
        require(analyses.isEmpty(),"analysis to sizes");
        scan.invalidate(base+"/one/deep");
        doCalcSizes();
        require(!analyses.isEmpty(),"stale is not reusable");
        wait();
        require(pane->sizeOf("one")==31,"repair");
      }
      require(right->navigate("/stop"),"cancel fixture");
      right->selectNames({"slow","zzz"});
      doCalcSizes();
      pumpUntil([&]{
        auto *stats=window.findChild<QLabel*>("storageProgress");
        return stats && stats->isVisible() && stats->text().contains("00:") && stats->text().contains("Files:");
      },3000);
      window.findChild<QPushButton*>("cancelStorage")->click();
      pumpUntil([&]{return analyses.isEmpty();});
      require(right->history->analysis.cancelled && !right->hasDirSize("zzz") && !gTransferRunning,"independent stop");
      qInfo()<<"PASS recursive sizes, selected and all, reuse both ways, incremental parent, stale repair, dedicated stop";
      return;
    }
    if (resume) {
      auto &scan=right->history->analysis;
      const auto target=storageTarget(right);
      const QString root="/data";
      storage::History store;
      const auto id=storage::seriesId(target,root,false);
      if (args.first()=="restore-seed") {
        require(scan.entries.isEmpty(),"clean profile");
        acceptScan(root);
        pumpUntil([&]{return analyses.isEmpty();});
        require(storage::complete(scan) && store.read(id).size()==1,"saved actual measurement");
        return;
      }
      if (args.first()=="restore-off" || args.first()=="restore-empty") {
        require(scan.entries.isEmpty(),"disabled or deleted");
        require(right->navigate("/data/nested") && right->navigate(root) && scan.entries.isEmpty(),"empty descent");
        return;
      }
      require(scan.listings==0 && scan.entries.value("/data/nested").historical,"load after restart");
      const auto prior=scan.entries;
      const auto stamp=prior.value("/data/nested").measured;
      require(stamp.isValid() && !scan.blocks && scan.entries.value(root).total==100,"restore total");
      require(store.restore(target,"other",root,false).root.isEmpty() &&
              store.restore(target+"x",target,root,false).root.isEmpty() &&
              store.restore("local",target,root,false).root.isEmpty() &&
              store.restore(target,target,root,true).root.isEmpty(),"identity and unit");
      auto view=right->view();
      auto model=view->model();
      int col=model->columnCount()-1;
      auto cell=[&](QString name) {
        for (int row=0;row<model->rowCount();++row)
          if (model->index(row,0).data()==name) return model->index(row,col);
        return QModelIndex();
      };
      auto pixels=[&](QColor color) {
        auto idx=cell("nested");
        for (auto bg:{Qt::white,Qt::black}) {
          QImage image(460,30,QImage::Format_ARGB32);
          image.fill(bg);
          QPainter painter(&image);
          QStyleOptionViewItem opt;
          opt.palette.setColor(QPalette::Base,bg);
          opt.palette.setColor(QPalette::Text,bg==Qt::white?Qt::black:Qt::white);
          opt.rect=image.rect();
          view->itemDelegateForColumn(col)->paint(&painter,opt,idx);
          painter.end();
          require(image.pixelColor(10,27)==color && image.pixelColor(400,27)!=color,"light/dark bar");
        }
      };
      require(!view->isColumnHidden(col) && cell("nested").data().toString().contains(stamp.toString("yyyy-MM-dd HH:mm")) &&
              cell("nested").data(Qt::ToolTipRole).toString().contains(FscText::tr("File size")),"dated visible source");
      pixels(QColor("#358bea"));
      require(right->navigate("/data/nested") && cell("large").data().toString().contains(FscText::tr("Earlier session")) &&
              right->navigate(root),"cached descent");
      scan.entries.remove("/data/middle");
      scan.entries["/data/nested"].historical=false;
      scan.retainPrevious(prior);
      right->updateUsage();
      pixels(QColor("#32ad65"));
      require(scan.entries.value("/data/middle").historical && scan.entries.value("/data/middle").measured==
              prior.value("/data/middle").measured,"mixed provenance");
      scan.invalidate("/data/nested");
      right->updateUsage();
      require(cell("nested").data().toString().contains(FscText::tr("Stale")) &&
              cell("nested").data(storage::Bar::Tint).value<QColor>()==QColor("#ea8928"),"stale marker");
      pixels(QColor("#ea8928"));
      right->displayUsage(false);
      require(view->isColumnHidden(col),"manual hide");
      auto item=store.read(id).first().toObject();
      auto rows=item["entries"].toArray();
      rows.append(rows.first());
      item["entries"]=rows;
      require(store.write(id,{item}) && store.restore(target,target,root,false).root.isEmpty(),"duplicate rejected");
      require(store.write(id,{}),"delete");
      qInfo()<<"PASS restart, cached descent, endpoint, side, unit, mixed provenance, light/dark, stale, hide, corrupt, delete";
      return;
    }
    if (args.first()=="bench") {
      const QString base="/home/test/bench";
      auto probe=engine::storageProbe(visibleSession());
      require(bool(probe),"pinned worker");
      QList<qint64> before,after;
      for (int i=0;i<5;++i) {
        storage::Progress old,now;
        QElapsedTimer clock;
        clock.start();
        const auto detail=storage::measure(base,true,true,old);
        const auto duration=clock.elapsed();
        require(detail.entries.size()>10000 && storage::complete(detail),"benchmark fixture");
        clock.restart();
        auto worker=std::async(std::launch::async,[&]{return storage::directoryTotals(base,probe,now);});
        pumpUntil([&]{return now.count.load()>0 || worker.wait_for(std::chrono::seconds(0))==std::future_status::ready;});
        const auto first=clock.elapsed();
        auto result=worker.get();
        qInfo()<<"comparison detail(ms, bytes, calls)"<<duration<<old.wire<<detail.listings
               <<"du(first ms, total ms, bytes, calls, folders)"<<first<<clock.elapsed()<<now.wire<<result.listings<<result.entries.size();
        require(storage::complete(result) && result.entries.size()>10 && now.wire<old.wire,"complete du");
        for (auto it=result.entries.cbegin();it!=result.entries.cend();++it)
          require(it->folder && it->total==detail.entries.value(it.key()).total,"exact blocks");
        before<<duration;
        after<<first;
      }
      std::sort(before.begin(),before.end());
      std::sort(after.begin(),after.end());
      require(after[2]<before[2],"faster median");
      qInfo()<<"PASS median first usable ms"<<before[2]<<after[2];
      return;
    }
    if (args.first()=="silent") {
      const auto path=QString("/home/test/silent");
      acceptScan(path);
      auto owner=right->history;
      pumpUntil([&]{return owner->analysis.entries.contains(path+"/early");});
      require(owner->measurement && right->navigate("/home/test/data"),"navigate during scan");
      const int tab=curTab;
      addLocalTab();
      require(curTab!=tab && owner->measurement,"tab switch");
      tabBar->setCurrentIndex(tab);
      require(right->history==owner,"same analysis");
      submit({qEnvironmentVariable("SYNC_ROOT")+"/change"},"/home/test/data",false,true,false,false);
      uiCmd.at("waitidle")({});
      require(owner->measurement && right->contains("change"),"parallel upload");
      window.findChild<QPushButton*>("cancelStorage")->click();
      pumpUntil([&]{return analyses.isEmpty();},4000);
      require(owner->analysis.cancelled && owner->analysis.entries.value(path+"/early").partialValue &&
              right->navigate("/home/test"),"partial and connected");
      acceptScan(path);
      owner->measurement->cancel();
      pumpUntil([&]{return analyses.isEmpty();},4000);
      require(owner->analysis.cancelled,"early stop");
      acceptScan(path);
      pumpUntil([&]{return owner->analysis.entries.contains(path+"/early");});
      closeTab(curTab);
      pumpUntil([&]{return analyses.isEmpty();},4000);
      require(right->history!=owner,"closed tab");
      qInfo()<<"PASS progressive results, navigation, switch, concurrent upload, silent stop, restart, tab close";
      return;
    }
    if (args.first()=="update") {
      const QString root="/updates";
      const auto local=qEnvironmentVariable("SYNC_ROOT")+"/change";
      right->navigate(root);
      auto &scan=right->history->analysis;
      storage::Progress state;
      scan=storage::measure(root,true,false,state);
      require(scan.entries.value(root).total==30,"initial data");
      const auto saved=storage::snapshot("server",scan);
      const auto before=scan.listings;
      gConfirmOverwrite=false;
      submit({local},root+"/a",false,true,false);
      uiCmd.at("waitidle")({});
      require(scan.entries.value(root).total==50 && scan.entries.value(root+"/a").total==50 &&
        !scan.entries.value(root).stale && scan.listings==before+1,"queued overwrite and targeted listing");
      const auto path=root+"/a/change";
      scan.change(path,false,true,50);
      scan.change(path,false,true,50);
      require(scan.entries.value(root).total==50,"idempotent");
      storage::reconcile(scan,true);
      require(storage::rank(scan).rows.first().value==50 && saved["entries"].toArray().first().toObject()["total"].toInteger()==30,
        "live ranking and immutable history");
      transfer::Job job;
      job.relay.from=engine::activeSessionId();
      job.relay.to=job.relay.from+100;
      job.relay.move=true;
      job.relay.source=path;
      storageJob(job,"partial: Copied, source not removed");
      require(scan.entries.contains(path),"partial source retained");
      storageJob(job,"done");
      require(!scan.entries.contains(path) && scan.entries[root].total==0,"confirmed source removal");
      const auto base=qEnvironmentVariable("SYNC_ROOT")+"/move-fixture";
      left->navigate(base);
      auto &disk=left->history->analysis;
      disk=storage::measure(base,false,false,state);
      require(copyOrMoveWithin(left,true,{"middle"},base+"/nested","middle") && disk.entries[base].total==100 &&
        disk.entries[base+"/nested"].total==90 && !disk.entries[base].stale,"within-tree move");
      require(copyOrMoveWithin(left,false,{".small"},base+"/nested","copy") && disk.entries[base].total==110,"copy");
      disk.change(base+"/nested/copy",false,false);
      require(disk.entries[base].stale,"uncertain event");
      storage::reconcile(disk,false);
      require(!disk.entries[base].stale && disk.entries[base].total==110,"recheck one branch");
      storage::Scan empty;
      empty.change(path,false,true,1);
      storage::reconcile(empty,true);
      require(empty.listings==0 && empty.pending.isEmpty(),"no implicit scan");
      qInfo()<<"PASS queued upload, overwrite, repeated completion, confirmed move, copy, stale repair, inactive";
      return;
    }
    if (shell) {
      storage::Progress state;
      auto test=storage::measure("/home/test",true,true,state);
      qInfo() << "block records" << state.count.load() << test.entries.keys() << test.entries.value(test.root).complete;
      require(test.entries.value(test.root).complete && test.entries.value(test.root).total>0,"shell blocks");
      require(!test.entries.value("/home/test/data/middle").inode.isEmpty(),"hardlink detected");
      auto ranked=storage::rank(test);
      require(!ranked.rows.isEmpty() && ranked.missing.isEmpty(),"SSH ranking");
      for (const auto &entry:ranked.rows)
        require(entry.value==test.entries.value(entry.path).own && !entry.path.endsWith("/link"),"SSH disk units and link");
      const auto prior=test.entries.value(test.root).total;
      test.change("/home/test/data/middle",false,true,30);
      require(test.entries[test.root].stale,"hardlink pending block recheck");
      storage::reconcile(test,true);
      require(!test.entries[test.root].stale && test.entries[test.root].total==prior,"rechecked single hardlink");
      test.erase("/home/test/data/middle");
      test.aggregate();
      require(test.entries.value(test.root).total==prior,"hardlink remains");
      auto special=storage::measure("/home/test/- test ' $() &",true,true,state);
      require(special.entries.size()==3 && special.entries.value(special.root).complete,"literal shell path");
      acceptScan("/home/test");
      pumpUntil([&]{return analyses.isEmpty();});
      const auto &summary=right->history->analysis;
      qInfo()<<"du summary"<<summary.entries.size()<<summary.entries.value(summary.root).total;
      require(summary.summaries && storage::complete(summary) && summary.entries.contains("/home/test/data/nested") &&
              !summary.entries.contains("/home/test/data/middle"),"directory summaries");
      require(sizeCell(right,"data").data(Qt::ToolTipRole).toString().contains(FscText::tr("Disk usage")) &&
              !right->hasDirSize("data") && !summary.reusable("/home/test/data",false),"disk display separate from logical");
      qInfo() << "PASS SSH block tree, hardlink deduplication, quoted root and symlink";
      return;
    }
    gShowHidden=true;
    for (auto * pane : {left,right}) {
      const auto base=pane==left ? qEnvironmentVariable("SYNC_ROOT")+"/local" : QString();
      const auto root=base+"/data";
      pane->navigate(root);
      pane->onActivated();
      auto & scan=pane->history->analysis;
      require(scan.entries.isEmpty(),"no implicit scan");
      auto start = [&](QString path,bool yes=true) {
        QTimer::singleShot(0,&window,[yes] {
          auto * box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          require(box && box->text().contains("recursively"),"confirm scope");
          box->button(yes?QMessageBox::Yes:QMessageBox::Cancel)->click();
        });
        analyzeStorage(pane,path);
        pumpUntil([&]{return analyses.isEmpty();});
      };
      start(root,false);
      require(scan.entries.isEmpty(),"cancel before scan");
      start(root);
      auto * view=pane->view();
      auto * model=view->model();
      const int col=model->columnCount()-1;
      auto usage = [&](QString name) {
        for (int row=0;row<model->rowCount();++row)
          if (model->index(row,0).data()==name) return model->index(row,col);
        return QModelIndex();
      };
      auto ratio = [&](QString name,int percent) {
        auto idx=usage(name);
        require(idx.isValid() && idx.data(storage::Bar::Ratio).isValid() &&
                qRound(idx.data(storage::Bar::Ratio).toDouble()*100)==percent,"ratio");
        QImage image(206,24,QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        QStyleOptionViewItem opt;
        opt.rect=image.rect();
        view->itemDelegateForColumn(col)->paint(&painter,opt,idx);
        painter.end();
        int green=0;
        for (int x=0; x<206; ++x) if (image.pixelColor(x,21)==QColor("#32ad65")) ++green;
        require(green==2*percent,"green width");
      };
      qInfo() << "measured" << root << scan.entries.value(root).total << scan.listings;
      ratio("nested",60); ratio("middle",30); ratio(".small",10); ratio("empty",0);
      require(usage("middle").row()<usage("empty").row() && pane->sizeOf("nested")==60,"mixed order and logical folder size");
      if (pane==left) {
        auto typed=scan;
        typed.entries[root+"/one.JPG"]=typed.entries.take(root+"/middle");
        typed.entries[root+"/two.jpg"]=typed.entries.take(root+"/.small");
        typed.entries[root+"/two.jpg"].own=20;
        typed.entries[root+"/nested/.env"]=typed.entries.take(root+"/nested/large");
        typed.entries[root+"/nested/.env"].own=50;
        typed.aggregate();
        const auto groups=storage::types(typed);
        require(groups.total==100 && groups.groups.size()==2 && groups.groups.value("jpg").total==50 &&
          groups.groups.value("").paths==QStringList{root+"/nested/.env"},"type totals");
        QTimer::singleShot(0,&window,[] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *table=d->findChild<QTableWidget*>();
          table->selectRow(1);
          require(d->findChild<QListWidget*>()->count()==2 && table->item(1,3)->text()=="50.00","group paths");
          d->accept();
        });
        require(storage::typeReport(&window,typed).path==root+"/one.JPG","typed navigation");
        typed.entries[root+"/one.JPG"].complete=false;
        require(storage::types(typed).missing==1 && storage::types(typed).total==70,"missing metadata");
        qInfo()<<"PASS file types, casing, hidden files, percentages, paths and incomplete metadata";
        auto sample=scan;
        sample.entries[root+"/middle"].own=20;
        sample.entries[root+"/.small"].own=0;
        sample.entries[root+"/nested/large"].own=80;
        sample.entries[root+"/nested/sub"].folder=true;
        sample.aggregate();
        auto all=storage::folders(sample,root,false);
        require(all.size()==3 && all.first().value==80 && sample.entries[root].total==100,"nested totals");
        require(storage::folders(sample,root,true).size()==2,"direct only");
        sample.entries[root+"/empty"].complete=false;
        require(storage::folders(sample,root,true).last().value==-1,"incomplete not zero");
        QTimer::singleShot(0,&window,[] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *table=d->findChild<QTableWidget*>();
          auto *direct=d->findChild<QCheckBox*>();
          direct->click();
          table->selectRow(1);
          auto click=[&](QString label) {
            for (auto *b:d->findChildren<QPushButton*>()) if (b->text()==label) {b->click(); return;}
            require(false,"folder action");
          };
          click("Open folder");
          require(table->rowCount()==0,"empty folder drill down");
          direct->click();
          click("Back");
          require(table->currentRow()==1 && direct->isChecked() && table->rowCount()==2,"folder back");
          d->reject();
        });
        storage::folderReport(&window,sample);
        qInfo()<<"PASS folder ranking, recursive totals, incomplete branches, back selection";
      }
      const auto cutoff=QDateTime::fromSecsSinceEpoch(1700000000);
      const auto older=storage::older(scan,cutoff,0,false);
      for (auto it=scan.entries.begin();it!=scan.entries.end();++it)
        if (it->file) qInfo()<<"fixture timestamp"<<it.key()<<it->modified.toSecsSinceEpoch();
      require(older.paths==QStringList{root+"/nested/large"} && older.total==60 && older.unknown.isEmpty(),"strict age boundary");
      require(storage::older(scan,cutoff,61,true).total==0,"minimum");
      auto uncertain=scan;
      uncertain.entries[root+"/middle"].modified=QDateTime();
      require(storage::older(uncertain,cutoff,0,true).unknown==QStringList{root+"/middle"},"unknown date");
      qInfo()<<"PASS age boundary, minimum and imprecise timestamps"<<root;
      QTimer::singleShot(0,&window,[] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *view=static_cast<storage::MapView*>(d->findChild<QWidget*>("storageMap"));
        auto *list=d->findChild<QListWidget*>();
        auto *trail=d->findChild<QComboBox*>();
        auto key=[&](int k) {
          QKeyEvent event(QEvent::KeyPress,k,Qt::NoModifier);
          QApplication::sendEvent(view,&event);
        };
        require(view && view->tiles.size()==4 && list->count()==4,"map items");
        for (int width:{850,1040}) {
          d->resize(width,540);
          QApplication::processEvents();
          const auto image=view->grab().toImage();
          const int expected[]={60,30,10,0};
          for (int i=0;i<4;++i) {
            const auto &area=view->tiles[i].area;
            require(qAbs(100.*area.width()*area.height()/(view->width()*view->height())-expected[i])<=2,"map geometry");
            if (i<3) {
              const auto point=QPointF(area.right()-9,area.top()+9)*image.devicePixelRatio();
              require(image.pixelColor(point.toPoint())!=view->palette().base().color(),"painted area");
            }
          }
        }
        const auto before=view->grab().toImage();
        key(Qt::Key_Right);
        require(list->currentRow()==1 && view->grab().toImage()!=before,"map keyboard and highlight");
        key(Qt::Key_Left);
        key(Qt::Key_Return);
        require(trail->count()==2 && list->count()==1 && view->tiles.first().path.endsWith("/large"),"map folder");
        key(Qt::Key_Backspace);
        require(trail->count()==1 && list->count()==4 && list->currentRow()==0,"map back");
        d->reject();
      });
      storage::treeMap(&window,scan);
      qInfo()<<"PASS treemap geometry, pixels, keyboard and navigation";
      const int visits=scan.listings;
      if (pane==right) {
        require(!storageTarget(pane).isEmpty() && storageTarget(pane)!="local","remote target");
        for (auto m:{storage::Metric::Free,storage::Metric::Logical,storage::Metric::Blocks}) {
          const bool free=m==storage::Metric::Free;
          auto check=[&](int n,bool ok=true) {
            return storage::evaluate("first",root,m,n,scan.measured,ok);
          };
          storage::configure("first",root,m,100,true);
          require(check(free?110:90).isEmpty(),"below threshold");
          const auto warning=check(100);
          require(warning.contains(root) && warning.contains("100") && warning.contains(scan.measured.toString(Qt::ISODate)),"boundary warning");
          require(!check(90,false).isEmpty() && check(free?90:110).isEmpty(),"unknown does not reset");
          require(check(free?105:95).isEmpty() && !check(free?99:101).isEmpty(),"re-arm");
          require(storage::evaluate("second",root,m,100,scan.measured,true).isEmpty(),"isolated target");
          storage::configure("first",root,m,100,false);
          require(check(100).isEmpty(),"disabled");
        }
        storage::configure("first",root,storage::Metric::Free,100,true);
        qInfo()<<"PASS threshold equality, rearm, incomplete data, isolation and disable";
        require(history.save("first",scan) && history.series().isEmpty(),"history disabled");
        QSettings settings;
        settings.setValue("storage/history",true);
        settings.setValue("storage/limit",2);
        for (int n=0;n<3;++n) {
          auto sample=scan;
          sample.measured=scan.measured.addSecs(n);
          sample.entries[root].total+=n;
          require(history.save("first",sample),"history save");
        }
        require(history.save("second",scan),"connection separation");
        auto other=scan;
        other.blocks=true;
        require(history.save("first",other),"unit separation");
        other.root="/data/nested";
        require(history.save("first",other) && history.series().size()==4,"root separation");
        settings.setValue("storage/history",false);
        require(scan.listings==visits && scan.entries.value(root).total==100,"no rescan or mutation");
      }
      QTimer::singleShot(0,&window,[] {
        auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *table=dialog->findChild<QTableWidget*>();
        dialog->findChild<QSpinBox*>()->setValue(2);
        require(table->rowCount()==2 && table->item(0,0)->text()=="nested/large" &&
          table->item(0,1)->text()=="60" && table->item(1,1)->text()=="30","top two");
        dialog->accept();
      });
      fileReport(pane,storage::ranking);
      require(pane->path()==root+"/nested" && pane->selectedItems()==QStringList{"large"},"reveal ranked file");
      pane->goBack();
      auto copy=scan;
      copy.entries[root+"/large"]=copy.entries.value(root+"/nested/large");
      copy.entries[root+"-outside/file"]=copy.entries.value(root+"/large");
      copy.entries[root+"/middle"].complete=false;
      auto ranked=storage::rank(copy);
      require(ranked.rows.size()==3 && ranked.rows.first().path==root+"/large" &&
              ranked.missing.contains(root+"/middle") && scan.listings==visits,"ties, names, scope and missing");
      qInfo()<<"PASS ranked files, missing values, cached navigation"<<root;
      pane->setFilter("middle");
      ratio("middle",30);
      pane->setFilter({});
      pane->navigate(root+"/nested");
      ratio("large",100);
      pane->goBack();
      require(scan.listings==visits,"cached child");
      if (pane==left) {
        QFile file(root+"/nested/large");
        require(file.open(QIODevice::Append) && file.write("12345")==5,"external change");
        file.close();
        pane->navigate(root+"/nested");
        require(scan.entries.value(root).stale && !usage("large").data(storage::Bar::Ratio).isValid(),"mark stale");
        pane->goBack();
      }
      start(root+"/nested");
      require(scan.listings==visits+1 && scan.entries.value(root).total==(pane==left ? 105 : 100),"subtree only");
      pane->goBack();
      pane->selectNames({"middle",".small"});
      auto confirm=gConfirmDelete;
      gConfirmDelete=true;
      const auto before=scan.entries.value(root).total;
      doDelete();
      require(scan.entries.value(root).total==before && pane->entryNamed("middle"),"cancel delete");
      gConfirmDelete=false;
      doDelete();
      gConfirmDelete=confirm;
      require(scan.entries.value(root).total==(pane==left ? 65 : 60) && scan.listings==visits+1,"multi delete without scan");
      ratio("nested",100);
      pane->selectNames({"nested"});
      gConfirmDelete=false;
      doDelete();
      gConfirmDelete=confirm;
      require(scan.entries.value(root).total==0 && !scan.entries.contains(root+"/nested/large"),"delete subtree");
      ratio("empty",0);
      if (pane==right) {
        start("/deletion");
        pane->selectNames({"mixed"});
        gConfirmDelete=false;
        doDelete();
        gConfirmDelete=confirm;
        pumpUntil([&]{return analyses.isEmpty();});
        require(scan.entries.value("/deletion").total==0 && scan.entries.contains("/deletion/mixed") &&
                scan.listings==4,"automatic partial deletion recheck");
        qInfo() << "PASS partial removal rechecks only affected branch";
        start("/partial");
        require(scan.entries.value("/partial").stale && !usage("denied").data(storage::Bar::Ratio).isValid(),"partial permission");
        QTimer::singleShot(180,&window,[&] {
          require(right->history->measurement!=nullptr,"cancel button active");
          right->history->measurement->cancel();
        });
        start("/slow");
        require(scan.cancelled,"in-flight cancel");
        qInfo() << "PASS denied branch and cancellation in flight";
      }
      pane->displayUsage(false);
      require(view->isColumnHidden(col),"hide analysis");
      storage::Progress stop;
      stop.stop=true;
      require(!storage::measure(root,pane->isRemote(),false,stop).entries.value(root).complete,"cancelled tree");
      storage::Progress denied;
      require(!storage::measure(root+"/missing",pane->isRemote(),false,denied).entries.value(root+"/missing").complete,"unavailable");
      qInfo() << "PASS ratios, green pixels, filtering, cached navigation, subtree, multi delete, cancellation" << root;
    }
  };
