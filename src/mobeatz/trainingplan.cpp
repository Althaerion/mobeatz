#include "trainingplan.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace {

// One line per kind of target. attribute: of a row in the programs of QZ
struct KindEntry {
    PlanSection::Kind kind;
    const char *id;
    const char *attribute;
    const char *text;
    int maximum;
};
const KindEntry kinds[] = {{PlanSection::Zone, "zone", "zonehr", "Zone %1", 5},
                           {PlanSection::Power, "power", "power", "%1 W", 1000},
                           {PlanSection::Resistance, "resistance", "resistance", "Stufe %1", 100},
                           {PlanSection::Cadence, "cadence", "cadence", "%1 UPM", 200}};

const KindEntry &entry(PlanSection::Kind kind) { return kinds[kind]; }

constexpr int longest = 24 * 3600 - 1; // of a time in the file
const QString format = QStringLiteral("hh:mm:ss");
const QString versionAttribute = QStringLiteral("mobeatz"); // of the root element, tells own files

TrainingPlan readOwn(QXmlStreamReader &stream) {
    TrainingPlan plan;
    plan.name = stream.attributes().value(QStringLiteral("name")).toString();
    bool inGroup = false;
    while (!stream.atEnd()) {
        stream.readNext();
        const bool isGroup = stream.name() == QLatin1String("repeat");
        const QXmlStreamAttributes attributes = stream.attributes();
        if (stream.isEndElement() && isGroup) {
            inGroup = false;
        } else if (stream.isStartElement() && isGroup) {
            plan.groups.append(PlanGroup{attributes.value(QStringLiteral("times")).toInt(), {}});
            inGroup = true;
        } else if (stream.isStartElement() && stream.name() == QLatin1String("row")) {
            PlanSection section;
            section.seconds =
                QTime(0, 0).secsTo(QTime::fromString(attributes.value(QStringLiteral("duration")).toString(), format));
            section.value = 0;
            for (const KindEntry &kind : kinds) {
                if (attributes.hasAttribute(QLatin1String(kind.attribute))) {
                    section.kind = kind.kind;
                    section.value = attributes.value(QLatin1String(kind.attribute)).toInt();
                }
            }
            if (!inGroup)
                plan.groups.append(PlanGroup());
            plan.groups.last().sections.append(section);
        }
    }
    if (stream.hasError())
        plan.groups.clear();
    return plan;
}

TrainingPlan readForeign(const QString &file) {
    TrainingPlan plan;
    plan.foreign = true;
    plan.name = QFileInfo(file).completeBaseName();
    PlanGroup all;
    for (const trainrow &row : trainprogram::loadXML(file, trainprogram::xmlDeviceType(file, ELLIPTICAL))) {
        PlanSection section;
        // Rows that end by distance, pulse or button have no duration
        if (row.distance < 0 && !trainprogram::isBlockingTransitionRow(row))
            section.seconds = QTime(0, 0).secsTo(row.duration);
        if (row.resistance > 0) {
            section.kind = PlanSection::Resistance;
            section.value = row.resistance;
        } else if (row.power > 0) {
            section.kind = PlanSection::Power;
            section.value = row.power;
        } else if (row.zoneHR > 0) {
            section.kind = PlanSection::Zone;
            section.value = row.zoneHR;
        } else {
            section.kind = PlanSection::Cadence;
            section.value = row.cadence;
        }
        all.sections.append(section);
    }
    if (!all.sections.isEmpty())
        plan.groups.append(all);
    return plan;
}

} // namespace

QString PlanSection::text() const { return QString::fromUtf8(entry(kind).text).arg(value); }

QString PlanSection::id(Kind kind) { return QLatin1String(entry(kind).id); }

bool PlanSection::fromId(const QString &id, Kind *kind) {
    for (const KindEntry &candidate : kinds) {
        if (id == QLatin1String(candidate.id)) {
            *kind = candidate.kind;
            return true;
        }
    }
    return false;
}

int PlanSection::maximum(Kind kind) { return entry(kind).maximum; }

QVector<PlanSection> TrainingPlan::sections() const {
    QVector<PlanSection> all;
    for (const PlanGroup &group : groups) {
        for (int i = 0; i < group.times; i++)
            all += group.sections;
    }
    return all;
}

int TrainingPlan::seconds() const {
    qint64 all = 0;
    for (const PlanGroup &group : groups) {
        for (const PlanSection &section : group.sections)
            all += qint64(section.seconds) * group.times;
    }
    return int(qMin<qint64>(all, longest + 1));
}

QString TrainingPlan::error() const {
    if (groups.isEmpty())
        return foreign ? QStringLiteral("Die Datei enthält keine Abschnitte.")
                       : QStringLiteral("Die Vorgabe braucht mindestens einen Abschnitt.");
    for (const PlanGroup &group : groups) {
        if (group.sections.isEmpty())
            return QStringLiteral("Eine Gruppe hat keinen Abschnitt.");
        if (group.times < 1 || group.times > 99)
            return QStringLiteral("Eine Gruppe läuft 1 bis 99 Mal.");
        for (const PlanSection &section : group.sections) {
            if (section.seconds <= 0)
                return foreign ? QStringLiteral("Ein Abschnitt hat keine feste Dauer.")
                               : QStringLiteral("Jeder Abschnitt braucht eine Dauer.");
            if (section.value < 1 || section.value > PlanSection::maximum(section.kind))
                return foreign ? QStringLiteral("Ein Abschnitt hat kein Ziel, das Mobeatz kennt.")
                               : QStringLiteral("Ein Ziel liegt außerhalb des möglichen Bereichs.");
        }
    }
    if (seconds() > longest)
        return QStringLiteral("Die Vorgabe ist länger als ein Tag.");
    return QString();
}

bool TrainingPlan::save(const QString &file) const {
    QSaveFile output(file);
    if (!output.open(QIODevice::WriteOnly))
        return false;
    QXmlStreamWriter stream(&output);
    stream.setAutoFormatting(true);
    stream.writeStartDocument();
    stream.writeStartElement(QStringLiteral("rows"));
    stream.writeAttribute(QStringLiteral("device"), trainprogram::deviceTypeToXmlKey(ELLIPTICAL));
    stream.writeAttribute(versionAttribute, QStringLiteral("1"));
    stream.writeAttribute(QStringLiteral("name"), name);
    for (const PlanGroup &group : groups) {
        stream.writeStartElement(QStringLiteral("repeat"));
        stream.writeAttribute(QStringLiteral("times"), QString::number(group.times));
        for (const PlanSection &section : group.sections) {
            stream.writeStartElement(QStringLiteral("row"));
            stream.writeAttribute(QStringLiteral("duration"), QTime(0, 0).addSecs(section.seconds).toString(format));
            stream.writeAttribute(QLatin1String(entry(section.kind).attribute), QString::number(section.value));
            stream.writeEndElement();
        }
        stream.writeEndElement();
    }
    stream.writeEndElement();
    stream.writeEndDocument();
    return output.commit();
}

TrainingPlan TrainingPlan::load(const QString &file) {
    QFile input(file);
    if (input.open(QIODevice::ReadOnly)) {
        QXmlStreamReader stream(&input);
        if (stream.readNextStartElement() && stream.attributes().hasAttribute(versionAttribute))
            return readOwn(stream);
        input.close();
    }
    return readForeign(file);
}

QVariantMap TrainingPlan::toVariant(const PlanSection &section) {
    return {{QStringLiteral("seconds"), section.seconds},
            {QStringLiteral("kind"), PlanSection::id(section.kind)},
            {QStringLiteral("value"), section.value},
            {QStringLiteral("text"), section.text()}};
}

QVariantList TrainingPlan::toVariant() const {
    QVariantList list;
    for (const PlanGroup &group : groups) {
        QVariantList sections;
        for (const PlanSection &section : group.sections)
            sections.append(toVariant(section));
        list.append(QVariantMap{{QStringLiteral("times"), group.times}, {QStringLiteral("sections"), sections}});
    }
    return list;
}

QVector<PlanGroup> TrainingPlan::groupsFromVariant(const QVariantList &groups) {
    QVector<PlanGroup> list;
    for (const QVariant &entry : groups) {
        const QVariantMap map = entry.toMap();
        PlanGroup group;
        group.times = map[QStringLiteral("times")].toInt();
        for (const QVariant &item : map[QStringLiteral("sections")].toList()) {
            const QVariantMap values = item.toMap();
            PlanSection section;
            section.seconds = values[QStringLiteral("seconds")].toInt();
            const bool known = PlanSection::fromId(values[QStringLiteral("kind")].toString(), &section.kind);
            section.value = known ? values[QStringLiteral("value")].toInt() : 0;
            group.sections.append(section);
        }
        list.append(group);
    }
    return list;
}

QVector<TrainingPlan> TrainingPlan::builtins() {
    const auto once = [](int minutes, PlanSection::Kind kind, int value) {
        return PlanGroup{1, {PlanSection{minutes * 60, kind, value}}};
    };
    const PlanSection hard{120, PlanSection::Resistance, 14}, easy{120, PlanSection::Resistance, 7};
    TrainingPlan base, interval, light;
    base.id = QStringLiteral("grundlage");
    base.name = QStringLiteral("Grundlage");
    base.groups = {once(5, PlanSection::Zone, 1), once(30, PlanSection::Zone, 2), once(5, PlanSection::Zone, 1)};
    // The levels are those of the simulated training
    interval.id = QStringLiteral("intervall-5x2");
    interval.name = QStringLiteral("5 × 2 Minuten Intervall");
    interval.groups = {once(5, PlanSection::Resistance, 6), PlanGroup{5, {hard, easy}},
                       once(5, PlanSection::Resistance, 5)};
    light.id = QStringLiteral("locker");
    light.name = QStringLiteral("Locker");
    light.groups = {once(20, PlanSection::Zone, 1)};
    base.builtin = interval.builtin = light.builtin = true;
    return {base, interval, light};
}
