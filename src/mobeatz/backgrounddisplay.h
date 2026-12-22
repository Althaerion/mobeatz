#ifndef MOBEATZ_BACKGROUNDDISPLAY_H
#define MOBEATZ_BACKGROUNDDISPLAY_H

#include <QObject>
#include <QScopedPointer>
#include <QString>
#include <QStringList>

class LiveState;

/** What the phone does for the training while another app is in front. This base does nothing (no Android). */
class BackgroundPlatform {
  public:
    virtual ~BackgroundPlatform() = default;
    /** Replaces the notification. chip: up to seven characters for the status bar, empty for none. */
    virtual void showNotification(const QString &title, const QString &text, const QString &chip) {
        Q_UNUSED(title)
        Q_UNUSED(text)
        Q_UNUSED(chip)
    }
    /** The processor goes on with the screen off, for the next ten minutes. */
    virtual void keepAwake() {}
    /** The person allowed windows over other apps. */
    virtual bool mayShowWindow() { return true; }
    /** Opens the page of the system where that is allowed. */
    virtual void askForWindow() {}
    virtual void showWindow(bool shown) { Q_UNUSED(shown) }
    virtual void setWindowValues(const QString &json) { Q_UNUSED(json) }
};

/**
 * The training while another app is in front: notification and floating window with values of the live state.
 */
class BackgroundDisplay : public QObject {
    Q_OBJECT
    /** The floating window is switched on and allowed. Off by default. */
    Q_PROPERTY(bool windowOn READ windowOn NOTIFY windowChanged)
    /** It is wanted, but the system does not allow it yet: to be explained before askForPermission(). */
    Q_PROPERTY(bool permissionMissing READ permissionMissing NOTIFY windowChanged)

  public:
    /** Takes the platform, without one the one of this system. */
    explicit BackgroundDisplay(BackgroundPlatform *platform = nullptr, QObject *parent = nullptr);

    /** Called some times a second by MobeatzApp, after the live state. now: any clock in ms. */
    void update(const LiveState &live, qint64 now);

    bool windowOn() const { return m_windowWanted && m_windowAllowed; }
    bool permissionMissing() const { return m_windowWanted && !m_windowAllowed; }
    Q_INVOKABLE void switchWindow(bool on);
    Q_INVOKABLE void askForPermission() { m_platform->askForWindow(); }

    /** The app is in front. */
    void setAppActive(bool active);

  signals:
    void windowChanged();

  private:
    void updateNotification(const LiveState &live, qint64 now);
    void updateWindow();

    QScopedPointer<BackgroundPlatform> m_platform;
    QStringList m_notification; // title, text and chip as sent last
    qint64 m_notificationSent = 0;
    qint64 m_awakeSince = 0; // 0: not since the last break
    qint64 m_lastConnected = 0;
    bool m_trainerThere = false; // connected or lost only some minutes ago
    bool m_appActive = true;
    bool m_windowWanted;
    bool m_windowAllowed;
    bool m_windowShown = false;
};

#endif // MOBEATZ_BACKGROUNDDISPLAY_H
