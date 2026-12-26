#pragma once
#include "sitetags.h"
#include <QRegularExpression>
#include <QTreeWidget>

namespace siteSearch {
constexpr int role=Qt::UserRole+10;
inline QStringList protocols() { return {"SFTP","SCP","FTP","WebDAV","S3"}; }
inline void index(QTreeWidgetItem *row,const QSettings &settings,const QString &name) {
  const auto key="sites/"+name+"/";
  const auto protocol=protocols().value(settings.value(key+"protocol",0).toInt());
  row->setData(0,role,QVariantMap{{"user",settings.value(key+"user")},{"note",settings.value(key+"note")},
    {"tag",settings.value(key+"tags")},{"port",settings.value(key+"port",22)},{"protocol",protocol}});
}

struct Filter {
  QString free;
  QList<QPair<QString,QString>> terms;
  bool valid=true;
  explicit Filter(const QString &input) {
    static const QRegularExpression pattern(R"filter((?:^|\s)(user|port|protocol|note|tag):(?:"([^"]*)"|([^\s"]*))(?=\s|$))filter",
                                             QRegularExpression::CaseInsensitiveOption);
    free=input;
    auto matches=pattern.globalMatch(input);
    while (matches.hasNext()) {
      const auto match=matches.next();
      const auto key=match.captured(1).toLower();
      auto value=match.captured(2).isNull()?match.captured(3):match.captured(2);
      value=value.trimmed();
      if (value.isEmpty()) valid=false;
      if (key=="port") {
        if (value.toInt()<1 || value.toInt()>65535) valid=false;
        value=QString::number(value.toInt());
      }
      if (key=="protocol" && !protocols().contains(value,Qt::CaseInsensitive)) valid=false;
      terms.append({key,value});
    }
    free.remove(pattern);
    free=free.simplified();
    if (free.contains('"')) valid=false;
  }
  bool accepts(const QTreeWidgetItem *row,const QString &host) const {
    if (!valid || (!row->text(0).contains(free,Qt::CaseInsensitive) && !host.contains(free,Qt::CaseInsensitive))) return false;
    const auto facts=row->data(0,role).toMap();
    for (const auto &term:terms) {
      const auto v=facts.value(term.first);
      if (term.first=="tag") {
        const auto tags=v.toStringList();
        if (!std::any_of(tags.cbegin(),tags.cend(),[&](const auto &tag) {
            return siteTags::normalized(tag)==siteTags::normalized(term.second);
        })) return false;
      } else if (term.first=="port" || term.first=="protocol") {
        if (v.toString().compare(term.second,Qt::CaseInsensitive)!=0) return false;
      } else if (!v.toString().contains(term.second,Qt::CaseInsensitive)) return false;
    }
    return true;
  }
};
}
