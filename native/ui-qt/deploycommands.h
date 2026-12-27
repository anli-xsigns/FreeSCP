#pragma once
#include "customcommands.h"
#include <atomic>

namespace deployment::hooks {
struct Step {
  commands::Command command;
  bool after=false;
  commands::Target target;
  commands::Calls calls;
};
using Steps=QList<Step>;
inline bool prepare(Steps &steps,const Plan &plan,const QList<File> &files,QString &preview) {
  preview=plan.profile.summary()+"\n";
  int count=0;
  for (bool after:{false,true}) {
    if (after) preview+="\n"+FscText::tr("Deploy selected")+"\n";
    for (auto &step:steps) if (step.after==after) {
      auto &c=step.command;
      if (!commands::valid(c) || files.empty()) return false;
      auto root=c.remote?plan.profile.path:plan.profile.root;
      step.target={root,plan.profile.name,{},c.remote?plan.session:0,c.remote};
      QStringList paths;
      for (const auto &file:files) {
        if (!localGit::safePath(file.path) || !file.selectable()) return false;
        paths<<QDir(root).filePath(file.path);
      }
      step.calls.clear();
      for (int i=0;i<files.size();++i) {
        QStringList args{c.program};
        for (auto &arg:c.args) {
          if (arg=="{selection}") args+=paths;
          else if (arg=="{path}") args<<paths[i];
          else if (arg=="{name}") args<<QFileInfo(files[i].path).fileName();
          else args<<arg;
        }
        if (++count>128) return false;
        auto text=commands::render(args);
        if (text.size()>20000 || preview.size()+text.size()>128000) return false;
        preview+="\n"+QString::number(count)+" · "+c.name+" · "+(c.remote?"SSH":FscText::tr("Local"))+
            " · "+root+"\n"+text+"\n";
        step.calls<<args;
        if (!c.args.contains("{name}") && !c.args.contains("{path}")) break;
      }
    }
  }
  return true;
}
inline bool run(const Steps &steps,bool after,const Plan &plan,QWidget *parent) {
  for (const auto &step:steps) if (step.after==after) {
    QProgressDialog progress(step.command.name,FscText::tr("Cancel"),0,0,parent);
    progress.setLabelText(FscText::tr("Running command…"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.show();
    auto stop=[&] {
      QCoreApplication::processEvents();
      return progress.wasCanceled() || !plan.allowed() ||
        !protectedPaths::check(true,plan.profile.path.toStdString()) ||
        !protectedPaths::check(false,plan.profile.root.toStdString());
    };
    if (stop() || step.calls.isEmpty()) return false;
    if (!step.command.remote) {
      if (!commands::execute(step.target,step.calls,stop).success || stop()) return false;
      continue;
    }
    for (const auto &call:step.calls) {
      if (stop()) return false;
      std::vector<std::string> args;
      for (const auto &arg:call) args.push_back(arg.toStdString());
      std::atomic_bool cancel{false};
      auto job=engine::deploymentCommand(plan.session,step.target.folder.toStdString(),args,[&]{return cancel.load();});
      if (!job) return false;
      auto work=std::async(std::launch::async,std::move(job));
      while (work.wait_for(std::chrono::milliseconds(50))!=std::future_status::ready)
        if (stop()) cancel=true;
      if (work.get()!=std::vector<std::string>{"ok"} || stop()) return false;
    }
  }
  return true;
}
class Picker final:public QWidget {
  QList<commands::Command> available=commands::list();
  QComboBox *before=new QComboBox,*after=new QComboBox;
public:
  Picker() {
    auto *layout=new QFormLayout(this);
    layout->setContentsMargins(0,0,0,0);
    for (auto *box:{before,after}) {
      box->addItem(FscText::tr("None"));
      for (const auto &c:available) box->addItem((c.remote?"SSH":FscText::tr("Local"))+" · "+c.name);
      box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
      layout->addRow(box==before?FscText::tr("Before deployment"):FscText::tr("After deployment"),box);
    }
    setVisible(!available.empty());
  }
  Steps take() {
    Steps result;
    for (auto *box:{before,after}) {
      if (box->currentIndex()>0) result.append(Step{available.at(box->currentIndex()-1),box==after});
      box->setCurrentIndex(0);
    }
    return result;
  }
};
}
