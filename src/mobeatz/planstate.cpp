#include "planstate.h"

#include "livestate.h"

#include <QJsonArray>

QVariantList PlanState::sections() const {
    QVariantList list;
    for (const PlanSection &section : m_sections)
        list.append(TrainingPlan::toVariant(section));
    return list;
}

double PlanState::progress() const {
    const PlanSection *now = section();
    return now ? 1 - double(m_remaining) / now->seconds : 0;
}

int PlanState::totalRemaining() const {
    if (!m_active)
        return 0;
    int seconds = m_remaining;
    for (int i = m_index + 1; i < m_sections.size(); i++)
        seconds += m_sections.at(i).seconds;
    return seconds;
}

QString PlanState::target() const { return m_active ? section()->text() : QString(); }

QString PlanState::nextTarget() const {
    if (!m_active)
        return QString();
    return m_index + 1 < m_sections.size() ? m_sections.at(m_index + 1).text() : QStringLiteral("Ende");
}

QString PlanState::resistanceText() const {
    const PlanSection *now = section();
    if (!now || now->kind != PlanSection::Resistance || !m_control)
        return QString();
    if (m_control->returns())
        return QStringLiteral("Von Hand geändert");
    if (m_control->interrupted() == ResistanceControl::Plan)
        return QStringLiteral("Aus seit der Unterbrechung");
    if (!m_control->controllable() || !m_allowed)
        return QStringLiteral("Bitte selbst einstellen");
    switch (m_control->state()) {
    case ResistanceControl::Intervened:
        return QStringLiteral("Am Trainer geändert");
    case ResistanceControl::NoAnswer:
        return QStringLiteral("Trainer reagiert nicht");
    case ResistanceControl::Waiting:
        return QStringLiteral("Wird eingestellt");
    case ResistanceControl::Following:
        return QStringLiteral("Automatisch eingestellt");
    case ResistanceControl::Idle:
        break; // before the training
    }
    return started() ? QStringLiteral("Bitte selbst einstellen") : QStringLiteral("Stellt die App");
}

double PlanState::deviation(const LiveState &live) const {
    static const char *const metrics[] = {"heart", "power", "resistance", "cadence"}; // PlanSection::Kind
    const PlanSection *now = section();
    if (!now)
        return qQNaN();
    const double value = live.metric(QLatin1String(metrics[now->kind]))->value();
    if (now->kind != PlanSection::Zone || !qIsFinite(value))
        return value - now->value;
    // What is below zone 1 counts as zone 1, zone 5 has no end
    const auto limits = HeartZones::current().limits();
    if (now->value > 1 && value < limits[now->value - 1])
        return value - limits[now->value - 1];
    if (now->value < 5 && value >= limits[now->value])
        return value - limits[now->value] + 1;
    return 0;
}

void PlanState::connectTo(ResistanceControl *control, const Loader &loader) {
    m_control = control;
    m_loader = loader;
    connect(control, &ResistanceControl::changed, this, [this] {
        const bool allowed = m_control->owner() == ResistanceControl::Plan;
        const bool isNew = allowed && !m_allowed;
        m_allowed = allowed;
        // A new section asks by itself, see update()
        if (isNew && started() && m_running && m_program && m_program->currentRowIndex() == m_index)
            ask();
        emit changed();
    });
}

bool PlanState::load(const TrainingPlan &plan) {
    if (!m_loader || !plan.error().isEmpty())
        return false;
    QList<trainrow> rows;
    const QVector<PlanSection> sections = plan.sections();
    for (const PlanSection &section : sections) {
        trainrow row;
        row.duration = QTime(0, 0).addSecs(section.seconds);
        rows.append(row);
    }
    trainprogram *program = m_loader(rows, plan.name);
    if (!program)
        return false;
    if (m_control)
        m_control->release(ResistanceControl::Plan);
    m_program = program;
    m_plan = plan;
    m_sections = sections;
    m_highest = 0;
    limitLevels();
    m_index = 0;
    m_remaining = sections.first().seconds;
    m_active = true;
    m_started = m_finished = false;
    emit loaded();
    emit changed();
    return true;
}

void PlanState::abort() {
    if (!m_active)
        return;
    m_loader({}, QString());
    m_trainingId.clear();
    m_trainingName.clear();
    over();
    emit aborted();
}

void PlanState::skip() {
    // In a pause the program would only move on afterwards
    if (started() && m_running && m_program)
        m_program->increaseElapsedTime(QTime(0, 0).secsTo(m_program->currentRowRemainingTime()));
}

void PlanState::over() {
    m_active = m_started = false;
    m_program = nullptr;
    if (m_control)
        m_control->release(ResistanceControl::Plan);
    emit changed();
}

// The target on the screen is the one the trainer gets. Its highest level is known once it is connected, and may change
bool PlanState::limitLevels() {
    const int highest = m_control ? m_control->highest() : 0;
    if (highest == 0 || highest == m_highest)
        return false;
    m_highest = highest;
    QVector<PlanSection> sections = m_plan.sections();
    for (PlanSection &section : sections) {
        if (section.kind == PlanSection::Resistance)
            section.value = qMin(section.value, highest);
    }
    const bool isNew = !(sections == m_sections);
    m_sections = sections;
    return isNew;
}

void PlanState::ask() {
    const PlanSection &now = m_sections.at(m_index);
    if (m_control && now.kind == PlanSection::Resistance)
        m_control->request(ResistanceControl::Plan, now.value);
}

void PlanState::update(const LiveState &live) {
    m_running = !live.paused(); // without a connection the plan goes on, as the time
    if (!m_active)
        return;
    const int before = m_sections.at(m_index).value;
    if (limitLevels()) {
        emit loaded();
        emit changed();
        if (started() && m_running && m_sections.at(m_index).value != before)
            ask();
    }
    if (!m_program || m_program->rows.isEmpty()) { // the training was stopped, or QZ got another program
        over();
        return;
    }
    // It begins with the first movement, as the training. QZ starts it with the button
    if (!live.begun()) {
        if (m_program->isStarted())
            m_program->restart();
        return;
    }
    // QZ hears of the first turn of the pedals only from bikes and treadmills, not from an elliptical
    if (m_running && !m_started && !m_program->isStarted())
        m_program->onTapeStarted();
    if (!m_program->isStarted()) {
        if (m_started) {
            m_finished = true;
            over();
        }
        return;
    }
    if (!m_running)
        return;
    const int index = qMin(m_program->currentRowIndex(), m_sections.size() - 1);
    const int remaining = QTime(0, 0).secsTo(m_program->currentRowRemainingTime());
    const bool entered = !m_started || index != m_index;
    if (!entered && remaining == m_remaining)
        return;
    if (entered && m_control)
        m_control->resume(ResistanceControl::Plan); // before the index: it asks below
    m_index = index;
    m_remaining = remaining;
    if (entered) {
        m_started = true;
        m_trainingId = m_plan.id;
        m_trainingName = m_plan.name;
        ask();
    }
    // Both count for themselves and are a second apart now and then
    if (const int ahead = elapsed() - live.seconds(); qAbs(ahead - m_ahead) > 1)
        m_ahead = ahead;
    emit changed();
}

int PlanState::elapsed() const {
    int seconds = -m_remaining;
    for (int i = 0; i <= m_index; i++)
        seconds += m_sections.at(i).seconds;
    return seconds;
}

void PlanState::goBack(int seconds, int second) {
    if (m_finished) { // maybe in what is a pause now
        if (goOn(m_plan, second, m_ahead))
            emit changed();
        return;
    }
    if (!started() || !m_program || !m_program->isStarted())
        return;
    m_program->goBack(seconds);
    readPlace();
    emit changed();
}

void PlanState::readPlace() {
    m_index = qMin(m_program->currentRowIndex(), m_sections.size() - 1);
    m_remaining = QTime(0, 0).secsTo(m_program->currentRowRemainingTime());
}

bool PlanState::goOn(const TrainingPlan &plan, int second, int ahead) {
    if (second + ahead >= plan.seconds() || !load(plan))
        return false;
    m_program->restart();
    m_program->goTo(second + ahead);
    readPlace();
    m_ahead = ahead;
    m_started = true;
    return true;
}

void PlanState::trainingStarted() {
    m_finished = false;
    m_trainingId.clear();
    m_trainingName.clear();
    emit changed();
}

QJsonObject PlanState::toJson() const {
    if (m_trainingId.isEmpty())
        return {};
    QJsonObject object{{QStringLiteral("id"), m_trainingId}, {QStringLiteral("name"), m_trainingName}};
    if (started()) {
        QJsonArray groups;
        for (const PlanGroup &group : m_plan.groups) {
            QJsonArray sections;
            for (const PlanSection &section : group.sections)
                sections.append(QJsonArray{section.seconds, PlanSection::id(section.kind), section.value});
            groups.append(QJsonObject{{QStringLiteral("times"), group.times}, {QStringLiteral("sections"), sections}});
        }
        object[QStringLiteral("groups")] = groups;
        object[QStringLiteral("ahead")] = m_ahead;
    }
    return object;
}

void PlanState::resume(const QJsonObject &noted, int second) {
    trainingStarted();
    TrainingPlan plan;
    plan.id = noted[QStringLiteral("id")].toString();
    plan.name = noted[QStringLiteral("name")].toString();
    for (const QJsonValue &group : noted[QStringLiteral("groups")].toArray()) {
        PlanGroup one;
        one.times = group[QStringLiteral("times")].toInt();
        for (const QJsonValue &value : group[QStringLiteral("sections")].toArray()) {
            PlanSection section;
            section.seconds = value[0].toInt();
            section.value = value[2].toInt();
            if (PlanSection::fromId(value[1].toString(), &section.kind))
                one.sections.append(section);
        }
        plan.groups.append(one);
    }
    if (!plan.groups.isEmpty())
        goOn(plan, second, noted[QStringLiteral("ahead")].toInt());
    m_trainingId = plan.id;
    m_trainingName = plan.name;
    emit changed();
}
