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
