#ifndef MOBEATZ_TESTHEALTHCONNECT_H
#define MOBEATZ_TESTHEALTHCONNECT_H

#include "healthconnect.h"

#include <QJsonDocument>
#include <QJsonObject>

/** Notes what would go to Android. The answers are given with onStatus(), onResult(), bodyRead() and bodyWritten(). */
class TestHealthConnect : public HealthConnect {
  public:
    using HealthConnect::HealthConnect;
    QList<QJsonObject> sent;
    QStringList asked;
    int bodyReads = 0;
    QList<QJsonObject> bodyEntries;

    void readBody() override { bodyReads++; }
    void writeBody(const QJsonObject &entry) override { bodyEntries.append(entry); }

  protected:
    void transfer(const QString &, const QByteArray &training) override {
        sent.append(QJsonDocument::fromJson(training).object());
    }
    void askAndroid(const char *method) override { asked.append(QLatin1String(method)); }
};

#endif // MOBEATZ_TESTHEALTHCONNECT_H
