#pragma once
#include <QCoreApplication>
#include <QTranslator>
#include <QLocale>
#include <QSettings>

// Keep source strings separate from paths, protocol data, and persisted identifiers.
class FscText {
  Q_DECLARE_TR_FUNCTIONS(FscText)
public:
  inline static bool german=false;
  static constexpr auto languageKey = "prefs/language";
  static QString preference() {
    const auto code=QSettings().value(languageKey).toString();
    return code=="de" || code=="en" ? code : QString();
  }
  static bool install(QTranslator & catalog) {
    german=false;
    QString code=qEnvironmentVariable("FREESCP_LANGUAGE");
    if (code.isEmpty()) code=preference();
    if (code.isEmpty()) {
      code=QLocale::system().uiLanguages().value(0);
#ifdef FREESCP_SYNC_TEST
      code=qEnvironmentVariable("TEST_SYSTEM_LANGUAGE",code);
#endif
    }
    QString resource;
    if (code=="test") resource=":/i18n/freescp_test.qm";
    else if (QLocale(code).language()==QLocale::German) resource=":/i18n/freescp_de.qm";
    else return false;
#ifdef FREESCP_SYNC_TEST
    if (qEnvironmentVariableIsSet("TEST_CATALOG_MISSING")) resource=":/missing/de.qm";
#endif
    const bool loaded=catalog.load(resource) && QCoreApplication::installTranslator(&catalog);
    german=loaded && QLocale(code).language()==QLocale::German;
    return loaded;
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
