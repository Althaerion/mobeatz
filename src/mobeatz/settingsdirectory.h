#ifndef MOBEATZ_SETTINGSDIRECTORY_H
#define MOBEATZ_SETTINGSDIRECTORY_H

#include <QHash>
#include <QObject>
#include <QVariant>
#include <QVector>

/** The settings of QZ by section, without those of functions that are off, and the search in all of them. Built from
 * settings-catalog.json, in QML mobeatz.settings. */
class SettingsDirectory : public QObject {
    Q_OBJECT
  public:
    explicit SettingsDirectory(QObject *parent = nullptr) : QObject(parent) {}

    /** Sections with at least one setting to show: name, title, count. */
    Q_INVOKABLE QVariantList sections();
    /** The shown settings of a section (name): key, name, text, section, functionId, functionName, on. */
    Q_INVOKABLE QVariantList settingsIn(const QString &section);
    /** All settings with these words, those of functions that are off last (on is false). */
    Q_INVOKABLE QVariantList search(const QString &words);

    /** For the settings pages of QZ. True for everything that belongs to no function. */
    Q_INVOKABLE bool showsSetting(const QString &key);
    /** The title as the page shows it, translated and perhaps with an emoji at the end. */
    Q_INVOKABLE bool showsSection(const QString &title);

  private:
    struct Entry {
        QString key;
        QString name;
        QString text;
        QString section;      // the outermost one
        QString functionId;   // empty: always shown
        QString words;        // for the search, lower case
    };
    void load();
    bool isShown(const QString &functionId) const;
    QVariantMap toMap(const Entry &entry) const;

    QString m_loaded; // a text in the language of the entries, empty before the first use
    QVector<Entry> m_entries;
    QHash<QString, QString> m_titles; // of every section by its name in the catalog
    QHash<QString, QString> m_functions; // of every key, also of settings without a row of their own
    QHash<QString, QStringList> m_sections; // title: functions of all settings inside, "" for none
};

#endif // MOBEATZ_SETTINGSDIRECTORY_H
