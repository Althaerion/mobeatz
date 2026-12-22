#ifndef MOBEATZ_TESTHEALTHCONNECT_H
#define MOBEATZ_TESTHEALTHCONNECT_H

#include "healthconnect.h"

#include <QJsonDocument>
#include <QJsonObject>

/** Notes what would go to Android. The answers are given with onStatus() and onResult(). */
class TestHealthConnect : public HealthConnect {
  public:
    using HealthConnect::HealthConnect;
    QList<QJsonObject> sent;
    QStringList asked;

  protected:
    void transfer(const QString &, const QByteArray &training) override {
        sent.append(QJsonDocument::fromJson(training).object());
    }
    void askAndroid(const char *method) override { asked.append(QLatin1String(method)); }
};

#endif // MOBEATZ_TESTHEALTHCONNECT_H
