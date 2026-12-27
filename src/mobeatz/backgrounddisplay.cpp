#include "backgrounddisplay.h"

#include "androidbackground.h"
#include "livestate.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

namespace {

const QString windowKey = QStringLiteral("mobeatz/floating_window");
constexpr qint64 minute = 60000;
const QString separator = QStringLiteral(" · ");

BackgroundPlatform *systemPlatform() {
#ifdef Q_OS_ANDROID
    return new AndroidBackground;
#else
    return new BackgroundPlatform;
#endif
}

QString textOf(const LiveState &live, const char *metric) { return live.metric(QLatin1String(metric))->text(); }

/** Why the values stand still, empty while they run. */
QString stateOf(const LiveState &live) {
    if (!live.connected())
        return QStringLiteral("Verbindung unterbrochen");
    return live.running() ? QString() : QStringLiteral("Angehalten");
}

} // namespace

BackgroundDisplay::BackgroundDisplay(BackgroundPlatform *platform, QObject *parent)
    : QObject(parent), m_platform(platform ? platform : systemPlatform()),
      m_windowWanted(QSettings().value(windowKey, false).toBool()), m_windowAllowed(m_platform->mayShowWindow()) {}

void BackgroundDisplay::update(const LiveState &live, qint64 now) {
    if (live.connected()) {
        m_lastConnected = now;
    }
    if (live.connected() || (live.seconds() > 0 && !live.paused())) { // the search for a lost trainer needs it too
        if (m_awakeSince == 0 || now - m_awakeSince >= minute) {
            m_awakeSince = now;
            m_platform->keepAwake();
        }
    } else {
        m_awakeSince = 0;
    }
    m_trainerThere = m_lastConnected > 0 && now - m_lastConnected < 10 * minute;

    updateNotification(live, now);
    updateWindow();
    if (m_windowShown) {
        const QJsonObject values{{QStringLiteral("heart"), textOf(live, "heart")},
                                 {QStringLiteral("zone"), live.zone()},
                                 {QStringLiteral("zoneName"), live.zoneName()},
                                 {QStringLiteral("power"), textOf(live, "power")},
                                 {QStringLiteral("time"), textOf(live, "elapsed")},
                                 {QStringLiteral("state"), stateOf(live)}};
        m_platform->setWindowValues(QString::fromUtf8(QJsonDocument(values).toJson(QJsonDocument::Compact)));
    }
}

void BackgroundDisplay::updateNotification(const LiveState &live, qint64 now) {
    QStringList notification{QStringLiteral("Mobeatz"), QStringLiteral("Kein Trainer verbunden"), QString()};
    if (live.connected() || live.seconds() > 0) {
        const QString heart = textOf(live, "heart");
        const QString time = textOf(live, "elapsed");
        QString title = QStringLiteral("Puls ") + heart + separator + QStringLiteral("Zone ");
        title += live.zone() > 0 ? QString::number(live.zone()) + QLatin1Char(' ') + live.zoneName()
                                 : textOf(live, "heartZone");
        QStringList text;
        if (!stateOf(live).isEmpty())
            text << stateOf(live);
        text << textOf(live, "power") + QStringLiteral(" W") << time;
        // Room for seven characters
        QString chip;
        if (live.running())
            chip = live.zone() > 0 ? heart + QStringLiteral(" bpm") : time;
        notification = QStringList{title, text.join(separator), chip};
    }
    if (notification == m_notification || (!m_notification.isEmpty() && now - m_notificationSent < 1000))
        return;
    m_notification = notification;
    m_notificationSent = now;
    m_platform->showNotification(notification[0], notification[1], notification[2]);
}

void BackgroundDisplay::switchWindow(bool on) {
    m_windowWanted = on;
    m_windowAllowed = m_platform->mayShowWindow();
    QSettings().setValue(windowKey, on);
    updateWindow();
    emit windowChanged();
}

void BackgroundDisplay::setAppActive(bool active) {
    m_appActive = active;
    if (m_windowAllowed != m_platform->mayShowWindow()) { // changed in the settings of the system
        m_windowAllowed = !m_windowAllowed;
        emit windowChanged();
    }
    updateWindow();
}

void BackgroundDisplay::updateWindow() {
    const bool shown = windowOn() && !m_appActive && m_trainerThere;
    if (shown == m_windowShown)
        return;
    m_windowShown = shown;
    m_platform->showWindow(shown);
}
