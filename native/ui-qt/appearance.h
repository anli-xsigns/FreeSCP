#pragma once
#include <QApplication>
#include <QSettings>
#include <QStyleHints>
#include <QEvent>

class Appearance final : public QObject {
public:
  enum Mode { System, Light, Dark };
  Appearance() {
    qApp->installEventFilter(this);
    const int saved = QSettings().value("prefs/appearance", System).toInt();
    if (saved == Light || saved == Dark) apply(Mode(saved));
  }
  Mode mode() const { return current; }
  void save(Mode choice) {
    QSettings().setValue("prefs/appearance", int(choice));
    apply(choice);
  }

private:
  Mode current = System;
  QPalette system = QApplication::palette();
  QPalette fixed;
  bool changing = false;

  bool eventFilter(QObject *target, QEvent *event) override {
    if (target == qApp && event->type() == QEvent::ApplicationPaletteChange && !changing) {
      const QPalette incoming = QApplication::palette();
      if (current == System) system = incoming;
      else if (incoming != fixed) {
        system = incoming;
        changing = true;
        QApplication::setPalette(fixed);
        changing = false;
      }
    }
    return false;
  }

  void apply(Mode choice) {
    if (choice == current) return;
    changing = true;
    current = choice;
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Native controls on platforms that support a per-application override.
    QGuiApplication::styleHints()->setColorScheme(choice == System ? Qt::ColorScheme::Unknown :
        choice == Dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
#endif
    if (choice == System) {
      QPalette original = system;
      original.setResolveMask(0);
      QApplication::setPalette(original);
    } else {
      using P = QPalette;
      const bool dark = choice == Dark;
      const QColor background(dark ? "#272a30" : "#f3f4f6");
      const QColor foreground(dark ? "#f4f5f7" : "#171b22");
      fixed = P(background);
      for (auto role : {P::Window, P::Button, P::ToolTipBase}) fixed.setColor(role, background);
      for (auto role : {P::WindowText, P::Text, P::ButtonText, P::ToolTipText}) {
        fixed.setColor(role, foreground);
        fixed.setColor(P::Disabled, role, QColor(dark ? "#a4aab4" : "#656a72"));
      }
      fixed.setColor(P::Base, QColor(dark ? "#181b20" : "#ffffff"));
      fixed.setColor(P::AlternateBase, QColor(dark ? "#22262d" : "#e9edf3"));
      fixed.setColor(P::PlaceholderText, QColor(dark ? "#afb4be" : "#646970"));
      fixed.setColor(P::Highlight, QColor(dark ? "#78bcff" : "#0057b0"));
      fixed.setColor(P::HighlightedText, dark ? Qt::black : Qt::white);
      fixed.setColor(P::Link, QColor(dark ? "#94ceff" : "#004f9f"));
      fixed.setColor(P::LinkVisited, QColor(dark ? "#dfacff" : "#653693"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
      fixed.setColor(P::Accent, fixed.color(P::Highlight));
#endif
      QApplication::setPalette(fixed);
    }
    changing = false;
  }
};
