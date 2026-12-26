#pragma once
#include <QString>
class QWidget;
namespace webhooks {
void initialize(bool headless);
void configure(QWidget *parent);
void configureRules(QWidget *parent);
bool routed(const QString &id);
}
