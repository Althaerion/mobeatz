#include "bodysync.h"
#include "appfunctions.h"
#include "healthconnect.h"
#include "qzsettings.h"

#include <QJsonArray>
#include <QSettings>
#include <cmath>

namespace {
constexpr int longestWait = 2000; // ms, then the reminder of the weight comes without an answer

// Not in the Datensicherung: Backup::isAllowed() leaves out mobeatz/health_connect_
/** BodyData::changedTime() of what is already in Health Connect, or came from there. */
QString sentKey(const QString &key) { return QStringLiteral("mobeatz/health_connect_") + key + QStringLiteral("_sent"); }
/** Time of the newest entry of another app that was compared. */
QString readKey(const QString &key) { return QStringLiteral("mobeatz/health_connect_") + key + QStringLiteral("_read"); }

qint64 stored(const QString &key) { return qint64(QSettings().value(key).toDouble()); }

// Changed here, and Health Connect does not know yet. 0 is unknown and stays here
bool isPending(const QString &key) {
    const qint64 changed = BodyData::changedTime(key);
    return changed > 0 && changed != stored(sentKey(key)) && !std::isnan(BodyData::number(key));
}
} // namespace

BodySync::BodySync(BodyData *body, BodyData::Clock clock, QObject *parent)
    : QObject(parent), m_body(body), m_clock(std::move(clock)) {
    m_deadline.setSingleShot(true);
    m_deadline.setInterval(longestWait);
    connect(&m_deadline, &QTimer::timeout, this, &BodySync::checked);
    connect(body, &BodyData::changed, this, [this] {
        if (isPending(QZSettings::weight) || isPending(QZSettings::height))
            sync();
    });
}

void BodySync::setHealth(HealthConnect *health) {
    if (m_health)
        m_health->disconnect(this);
    m_health = health;
    if (!health)
        return;
    connect(health, &HealthConnect::bodyGranted, this, &BodySync::sync);
    connect(health, &HealthConnect::bodyRead, this, &BodySync::onRead);
    connect(health, &HealthConnect::bodyWritten, this,
            [](const QString &key, qint64 changed) { QSettings().setValue(sentKey(key), double(changed)); });
}

void BodySync::setHeld(bool held) {
    if (held == m_held)
        return;
    m_held = held;
    emit heldChanged();
    if (!held && m_again)
        sync();
}

void BodySync::sync() {
    m_again = m_held;
    if (!m_health || m_held || !AppFunctions::isOn(QStringLiteral("healthConnect"))) {
        m_deadline.stop();
        emit checked();
        return;
    }
    if (m_deadline.isActive())
        return; // asked already
    m_deadline.start();
    m_health->readBody();
}

void BodySync::onRead(const QJsonObject &body) {
    if (m_held)
        m_again = true;
    else if (AppFunctions::isOn(QStringLiteral("healthConnect"))) {
        m_body->update(); // what a page of QZ has changed just now
        for (const QString &key : {QZSettings::weight, QZSettings::height})
            if (body.contains(key))
                compare(key, body[key].toObject());
    }
    if (m_deadline.isActive()) { // else the answer comes late
        m_deadline.stop();
        emit checked();
    }
}

void BodySync::compare(const QString &key, const QJsonObject &known) {
    struct Entry {
        double value = NAN;
        qint64 time = 0;
    };
    QSettings settings;
    const qint64 now = m_clock();
    // The own entries say nothing new, except in a new installation
    const bool isNew = !settings.contains(sentKey(key)) && !settings.contains(readKey(key));
    Entry newest, incoming;
    for (const QJsonValue &item : known[QStringLiteral("entries")].toArray()) {
        const Entry entry{item[QStringLiteral("value")].toDouble(NAN), qint64(item[QStringLiteral("time")].toDouble())};
        if (entry.time > now || !BodyData::isPlausible(key, entry.value))
            continue;
        if (entry.time > newest.time)
            newest = entry;
        if (entry.time > incoming.time && (isNew || !item[QStringLiteral("own")].toBool()))
            incoming = entry;
    }

    const double number = BodyData::number(key);
    const qint64 changed = BodyData::changedTime(key);
    const bool pending = isPending(key);
    // Changed in the future, with a wrong clock: just now if it is news, else nobody knows when
    const qint64 since = changed <= now ? changed : pending ? now : 0;
    const qint64 confirmed = BodyData::confirmedTime(key); // still right then, whatever another app had before
    const qint64 before = stored(readKey(key)) <= now ? stored(readKey(key)) : 0;
    if (incoming.time > before)
        settings.setValue(readKey(key), double(incoming.time));

    if (incoming.time > qMax(qMax(since, confirmed <= now ? confirmed : 0), before)) {
        const bool same = BodyData::isSame(key, number, incoming.value);
        settings.setValue(sentKey(key), double(same && changed > 0 ? changed : incoming.time));
        if (!same || changed == 0) { // repeated by another app it is no change
            m_body->adopt(key, incoming.value, incoming.time);
            emit adopted();
        }
    } else if (pending && BodyData::isSame(key, number, newest.value)) {
        settings.setValue(sentKey(key), double(changed));
    } else if (pending && known[QStringLiteral("canWrite")].toBool()) {
        m_health->writeBody({{QStringLiteral("kind"), key},
                             {QStringLiteral("value"), number},
                             {QStringLiteral("time"), double(since)},
                             {QStringLiteral("changed"), double(changed)}});
    }
}

void BodySync::forget(const QString &key) {
    QSettings settings;
    settings.remove(sentKey(key));
    settings.remove(readKey(key));
}
