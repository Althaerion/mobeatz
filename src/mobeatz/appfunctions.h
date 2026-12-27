#ifndef MOBEATZ_APPFUNCTIONS_H
#define MOBEATZ_APPFUNCTIONS_H

#include <QObject>
#include <QStringList>
#include <QVariant>
#include <QVector>

/** A function the person switches on or off in the wizard, with everything that belongs to it. Entry of the table in
 * appfunctions.cpp. */
struct AppFunction {
    /** Writes the value into a setting of QZ that keeps the service quiet. The value of the person is kept aside. */
    struct Off {
        QString key;
        QVariant value;
        bool isDefault = true; ///< QZ has this value as long as nobody sets another
    };

    QString id;    ///< Fixed name, stored: never change it
    QString group; ///< Step of the wizard: devices, sensors, services, extras, beta. Empty: retired
    QString name;
    QString text; ///< What it is for, one line
    bool onAtFirst;
    /** QZ reads the settings of it only when the app starts. */
    bool restart;
    QStringList menu;     ///< Entries of MainMenu.qml and services in the menu of QZ
    QStringList metrics;  ///< Ids of livemetric.cpp
    QStringList sections; ///< Sections of the settings of QZ (names of settings-catalog.json), with all inside
    QStringList settings; ///< Single settings of QZ, "name*" for all that begin so
    QVector<Off> off;

    /** No longer offered and always off. */
    bool retired() const { return group.isEmpty(); }
};

/** The functions of the app, in QML mobeatz.functions. */
class AppFunctions : public QObject {
    Q_OBJECT
    /** Of each function: id, group, name, text, on. */
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    /** The wizard was neither finished nor skipped yet. */
    Q_PROPERTY(bool firstStart READ firstStart NOTIFY changed)
    /** The person had QZ read out values, which is gone. To be told until voiceReplacementSeen(). */
    Q_PROPERTY(bool voiceReplaced READ voiceReplaced NOTIFY changed)

  public:
    explicit AppFunctions(QObject *parent = nullptr) : QObject(parent) {}

    static const QVector<AppFunction> &table();
    /** For code without the object. True for an unknown id. */
    static bool isOn(const QString &id);

    QVariantList list() const;
    bool firstStart() const;
    bool voiceReplaced() const;
    Q_INVOKABLE void voiceReplacementSeen();

    /** Switches exactly these functions on and all others off, and ends the first start.
     * Returns the names of those that only change with the next start of the app. */
    Q_INVOKABLE QStringList select(const QStringList &ids);
    Q_INVOKABLE QStringList switchOn(const QString &id);
    Q_INVOKABLE void switchOff(const QString &id);
    /** First start without the wizard: everything stays as preset. */
    Q_INVOKABLE void skip();

    /** False if the metric (id of livemetric.cpp) belongs to a function that is off. */
    Q_INVOKABLE static bool isMetricVisible(const QString &id);
    /** The same for an entry of the menu. */
    Q_INVOKABLE bool isMenuVisible(const QString &id) const;

    /** Keeps the services of the functions that are off quiet. Repeat it: pages and profiles of QZ write its settings
     * too. A value found then becomes the kept one. */
    void enforce();

  signals:
    void changed();
    /** A setting of QZ was written, for copies of it in QML. */
    void settingWritten(const QString &key, const QVariant &value);

  private:
    // Both say whether a setting was written
    bool quiet(const AppFunction &function);
    bool restore(const AppFunction &function);
};

#endif // MOBEATZ_APPFUNCTIONS_H
