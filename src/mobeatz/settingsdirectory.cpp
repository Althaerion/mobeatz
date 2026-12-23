#include "settingsdirectory.h"

#include "appfunctions.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtDebug>
#include <algorithm>

namespace {

/** The text as the settings pages of QZ show it, or an empty one. They are in these contexts of the translation. */
QString translated(const QString &text) {
    static const char *const contexts[] = {"settings",           "settings-tiles",
                                           "settings-tts",       "settings-shortcuts",
                                           "settings-treadmill-inclination-override", "custominclinationresistance",
                                           "homeform",           "gears"};
    for (const char *context : contexts) {
        // Labels with a colon at the end or a unit in brackets
        for (const char *end : {":", "", " (%1)"}) {
            const QString source = text + QLatin1String(end);
            QString result = QCoreApplication::translate(context, source.toUtf8().constData());
            if (result == source)
                continue;
            if (*end == ' ')
                result.truncate(result.lastIndexOf('(', result.indexOf("%1")));
            else if (*end == ':' && result.endsWith(':'))
                result.chop(1);
            return result.trimmed();
        }
    }
    return QString();
}

QString shownName(const QString &name) {
    const QString result = translated(name);
    return result.isEmpty() ? name : result;
}

/** Without the emoji that some sections have at the end. */
QString plain(QString title) {
    while (!title.isEmpty() && !title.at(title.size() - 1).isLetterOrNumber() && !title.endsWith(')'))
        title.chop(1);
    return title;
}

/** Nobody can switch it on again. */
bool isRetired(const QString &functionId) {
    for (const AppFunction &function : AppFunctions::table())
        if (function.id == functionId)
            return function.retired();
    return false;
}

/** The function with the exact name or the longest beginning, see AppFunctions::table(). */
QString functionOfKey(const QString &key) {
    QString found;
    int length = 0;
    for (const AppFunction &function : AppFunctions::table()) {
        for (const QString &entry : function.settings) {
            if (entry == key)
                return function.id;
            if (entry.endsWith('*') && entry.size() > length && key.startsWith(entry.leftRef(entry.size() - 1))) {
                found = function.id;
                length = entry.size();
            }
        }
    }
    return found;
}

} // namespace

void SettingsDirectory::load() {
    const QString language = shownName(QStringLiteral("General Options"));
    if (m_loaded == language)
        return;
    m_loaded = language;
    m_entries.clear();
    m_titles.clear();
    m_functions.clear();
    m_sections.clear();

    QFile file(QStringLiteral(":/settings-catalog.json"));
    if (!file.open(QFile::ReadOnly)) {
        qWarning() << "Mobeatz: no catalog of the settings";
        return;
    }
    const QJsonObject catalog = QJsonDocument::fromJson(file.readAll()).object();

    // The section around a section
    QHash<QString, QString> outer, nodeNames, functionOfSection, names;
    const QJsonArray nodes = catalog["legacyHierarchy"].toObject()["nodes"].toArray();
    for (const QJsonValue &node : nodes)
        nodeNames[node["key"].toString()] = node["name"].toString();
    for (const QJsonValue &node : nodes)
        if (!outer.contains(node["name"].toString()))
            outer[node["name"].toString()] = nodeNames.value(node["parent"].toString());
    for (const AppFunction &function : AppFunctions::table()) {
        for (const QString &section : function.sections) {
            functionOfSection[section] = function.id;
            if (!outer.contains(section) && section != function.sections.first())
                outer[section] = function.sections.first(); // not in the hierarchy of the catalog
            m_sections[plain(shownName(section))] << function.id;
        }
    }

    // A setting may be inside another one, a switch with more settings
    QHash<QString, QString> parents;
    const QJsonArray settings = catalog["settings"].toArray();
    for (const QJsonValue &setting : settings) {
        parents[setting["key"].toString()] = setting["parent"].toString();
        names[setting["key"].toString()] = setting["name"].toString();
    }

    QHash<QString, QString> firstOption; // of a setting made of several switches
    const auto add = [&](const QJsonObject &setting, const QString &key, bool listed) {
        QString function = functionOfKey(key);
        QStringList around;
        QString place = setting["parent"].toString();
        for (int depth = 0; !place.isEmpty() && depth < 10; depth++) {
            const bool isSetting = parents.contains(place);
            if (function.isEmpty())
                function = isSetting ? functionOfKey(place) : functionOfSection.value(place);
            if (!isSetting)
                around << place;
            place = isSetting ? parents[place] : outer.value(place);
        }
        m_functions[key] = function;
        if (!listed || around.isEmpty() || isRetired(function))
            return;
        for (const QString &section : qAsConst(around)) {
            if (!m_titles.contains(section))
                m_titles[section] = plain(shownName(section));
            QStringList &functions = m_sections[m_titles[section]];
            if (!functions.contains(function))
                functions << function;
        }

        Entry entry;
        entry.key = key;
        entry.name = shownName(setting["name"].toString());
        entry.text = translated(setting["description"].toString());
        // A setting inside another one mostly has a name that says nothing alone ("order index")
        if (parents.contains(setting["parent"].toString()))
            entry.name = shownName(names[setting["parent"].toString()]) + ": " + entry.name;
        entry.section = around.last();
        entry.functionId = function;
        QStringList words{key, setting["name"].toString(), entry.name, entry.text};
        for (const QString &section : qAsConst(around))
            words << section << m_titles[section];
        for (const AppFunction &candidate : AppFunctions::table())
            if (candidate.id == function)
                words << candidate.name;
        entry.words = words.join(' ').toLower();
        m_entries << entry;
    };
    for (const QJsonValue &setting : settings) {
        const QString key = setting["key"].toString();
        const bool option = setting["control"].toString() == "virtualOption";
        const QString whole = setting["virtualParent"].toString();
        if (option && !firstOption.contains(whole))
            firstOption[whole] = key;
        // The order of the tiles is changed by dragging them. There is no Mobeatz for iOS
        add(setting.toObject(), key,
            setting["visible"].toBool() && !option && !key.startsWith("ios_") &&
                !(key.startsWith("tile_") && key.endsWith("_order")));
    }
    // Opened by the first of its switches, the pages know only those
    for (const QJsonValue &setting : catalog["virtualSettings"].toArray())
        if (firstOption.contains(setting["key"].toString()))
            add(setting.toObject(), firstOption[setting["key"].toString()], true);
}

bool SettingsDirectory::isShown(const QString &functionId) const {
    return functionId.isEmpty() || AppFunctions::isOn(functionId);
}

QVariantMap SettingsDirectory::toMap(const Entry &entry) const {
    QString functionName;
    for (const AppFunction &function : AppFunctions::table())
        if (function.id == entry.functionId)
            functionName = function.name;
    return {{"key", entry.key},
            {"name", entry.name},
            {"text", entry.text},
            {"section", m_titles[entry.section]},
            {"functionId", entry.functionId},
            {"functionName", functionName},
            {"on", entry.functionId.isEmpty() || AppFunctions::isOn(entry.functionId)}};
}

QVariantList SettingsDirectory::sections() {
    load();
    QStringList order;
    QHash<QString, int> counts;
    for (const Entry &entry : qAsConst(m_entries)) {
        if (!isShown(entry.functionId))
            continue;
        if (!counts[entry.section]++)
            order << entry.section;
    }
    std::sort(order.begin(), order.end(), [this](const QString &a, const QString &b) {
        return QString::localeAwareCompare(m_titles[a], m_titles[b]) < 0;
    });
    QVariantList list;
    for (const QString &section : qAsConst(order))
        list << QVariantMap{{"name", section}, {"title", m_titles[section]}, {"count", counts[section]}};
    return list;
}

QVariantList SettingsDirectory::settingsIn(const QString &section) {
    load();
    QVariantList list;
    for (const Entry &entry : qAsConst(m_entries))
        if (entry.section == section && isShown(entry.functionId))
            list << toMap(entry);
    return list;
}

QVariantList SettingsDirectory::search(const QString &words) {
    load();
    const QStringList wanted = words.toLower().split(' ', Qt::SkipEmptyParts);
    QVariantList on, off;
    if (wanted.isEmpty())
        return on;
    for (const Entry &entry : qAsConst(m_entries)) {
        if (std::all_of(wanted.begin(), wanted.end(), [&](const QString &word) { return entry.words.contains(word); }))
            (isShown(entry.functionId) ? on : off) << toMap(entry);
    }
    return on + off;
}

bool SettingsDirectory::showsSetting(const QString &key) {
    load();
    return isShown(m_functions.value(key));
}

bool SettingsDirectory::showsSection(const QString &title) {
    load();
    const auto functions = m_sections.constFind(plain(title));
    if (functions == m_sections.constEnd())
        return true;
    return std::any_of(functions->begin(), functions->end(), [this](const QString &id) { return isShown(id); });
}
