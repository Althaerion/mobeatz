#include "planstore.h"

#include "standardtest.h"

#include <QDir>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace {
const QString suffix = QStringLiteral(".xml");
} // namespace

PlanStore::PlanStore(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder) { refresh(); }

QString PlanStore::defaultFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/Mobeatz/Vorgaben");
}

QVariantList PlanStore::plans() const {
    QVariantList list;
    for (const TrainingPlan &plan : m_plans) {
        const QString error = plan.error();
        QVariantList sections;
        if (error.isEmpty()) {
            for (const PlanSection &section : plan.sections())
                sections.append(TrainingPlan::toVariant(section));
        }
        list.append(QVariantMap{{QStringLiteral("id"), plan.id},
                                {QStringLiteral("name"), plan.name},
                                {QStringLiteral("seconds"), plan.seconds()},
                                {QStringLiteral("builtin"), plan.builtin},
                                {QStringLiteral("foreign"), plan.foreign},
                                {QStringLiteral("error"), error},
                                {QStringLiteral("groups"), plan.toVariant()},
                                {QStringLiteral("sections"), sections}});
    }
    return list;
}

TrainingPlan PlanStore::plan(const QString &id) const {
    for (const TrainingPlan &plan : m_plans) {
        if (plan.id == id)
            return plan;
    }
    const int level = StandardTest::levelOf(id);
    return level > 0 ? StandardTest::plan(level) : TrainingPlan();
}

void PlanStore::refresh() {
    m_plans = TrainingPlan::builtins();
    const int builtins = m_plans.size();
    const QStringList files = QDir(m_folder).entryList({QLatin1Char('*') + suffix}, QDir::Files);
    for (const QString &file : files) {
        const QString id = file.left(file.size() - suffix.size());
        if (!plan(id).id.isEmpty())
            continue;
        TrainingPlan own = TrainingPlan::load(path(id));
        own.id = id;
        m_plans.append(own);
    }
    std::sort(m_plans.begin() + builtins, m_plans.end(), [](const TrainingPlan &a, const TrainingPlan &b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    emit changed();
}

QString PlanStore::save(const QString &id, const QString &name, const QVariantList &groups) {
    TrainingPlan plan;
    if (!id.isEmpty()) {
        plan = this->plan(id);
        if (plan.id.isEmpty() || plan.builtin || plan.foreign)
            return QStringLiteral("Diese Vorgabe lässt sich nicht ändern, nur kopieren.");
    } else {
        plan.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    plan.name = name.trimmed();
    plan.groups = TrainingPlan::groupsFromVariant(groups);
    if (plan.name.isEmpty())
        return QStringLiteral("Die Vorgabe braucht einen Namen.");
    const QString error = plan.error();
    if (!error.isEmpty())
        return error;
    if (!QDir().mkpath(m_folder)) {
        m_folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Vorgaben");
        QDir().mkpath(m_folder);
    }
    if (!plan.save(path(plan.id)))
        return QStringLiteral("Die Vorgabe konnte nicht gespeichert werden.");
    refresh();
    return QString();
}

bool PlanStore::remove(const QString &id) {
    const TrainingPlan plan = this->plan(id);
    if (plan.id.isEmpty() || plan.builtin || !QFile::remove(path(id)))
        return false;
    refresh();
    return true;
}

QString PlanStore::targetText(const QString &kind, int value) const {
    PlanSection section;
    section.value = value;
    return PlanSection::fromId(kind, &section.kind) ? section.text() : QString();
}

int PlanStore::maximum(const QString &kind) const {
    PlanSection::Kind known = PlanSection::Zone;
    return PlanSection::fromId(kind, &known) ? PlanSection::maximum(known) : 0;
}

QString PlanStore::path(const QString &id) const { return m_folder + QLatin1Char('/') + id + suffix; }
