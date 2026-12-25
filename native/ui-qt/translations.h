#pragma once
#include <QCoreApplication>
#include <QTranslator>
#include <QLocale>

// Keep source strings separate from paths, protocol data, and persisted identifiers.
class FscText {
  Q_DECLARE_TR_FUNCTIONS(FscText)
public:
  static bool install(QTranslator & catalog) {
    const QString requested = qEnvironmentVariable("FREESCP_LANGUAGE");
    const auto locale = requested.isEmpty() ? QLocale::system() : QLocale(requested);
    const QString resource = requested == "test" ? ":/i18n/freescp_test.qm"
                                                : ":/i18n/freescp_" + locale.name() + ".qm";
    if (!catalog.load(resource) && !catalog.load(":/i18n/freescp_" + locale.name().section('_', 0, 0) + ".qm"))
      return false;
    return QCoreApplication::installTranslator(&catalog);
  }
};

// Use the embedded catalog for standard buttons as well, including on
// installations without a separate Qt translations package.
class AppCatalog final : public QTranslator {
public:
  QString translate(const char *context,const char *text,const char *comment=nullptr,int n=-1) const override {
    auto result=QTranslator::translate(context,text,comment,n);
    if (!result.isNull() || (qstrcmp(context,"QPlatformTheme") && qstrcmp(context,"QDialogButtonBox")
                             && qstrcmp(context,"QMessageBox"))) return result;
    auto source=QByteArray(text);
    source.replace("&","");
    return QTranslator::translate("FscText",source.constData(),nullptr,n);
  }
};
inline constexpr const char *standardButtonLabels[]={
  QT_TRANSLATE_NOOP("FscText","Yes"),QT_TRANSLATE_NOOP("FscText","No"),
  QT_TRANSLATE_NOOP("FscText","Discard"),QT_TRANSLATE_NOOP("FscText","Apply"),
  QT_TRANSLATE_NOOP("FscText","Abort"),QT_TRANSLATE_NOOP("FscText","Ignore"),
  QT_TRANSLATE_NOOP("FscText","Yes to All"),QT_TRANSLATE_NOOP("FscText","No to All"),
  QT_TRANSLATE_NOOP("FscText","Restore Defaults"),QT_TRANSLATE_NOOP("FscText","Help")
};
