#include "resistancebar.h"

#include "devices/elliptical.h"

ResistanceBar::ResistanceBar(ResistanceControl *control, const QVector<ResistanceMode *> &regulations, QObject *parent)
    : QObject(parent), m_control(control), m_regulations(regulations) {
    connect(control, &ResistanceControl::changed, this, [this] {
        if (m_control->owner() == ResistanceControl::Plan)
            m_chosen = nullptr;
        refresh();
    });
    for (ResistanceMode *regulation : m_regulations) {
        connect(regulation, &ResistanceMode::changed, this, [this, regulation] {
            if (regulation->state() == ResistanceMode::Active) // also from its page
                m_chosen = regulation;
            refresh();
        });
    }
}

ResistanceMode *ResistanceBar::current() const { return m_chosen && m_chosen->offered() ? m_chosen : nullptr; }

QVariantList ResistanceBar::modes() const {
    const auto entry = [](const QString &id, const QString &name) {
        return QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("name"), name}};
    };
    QVariantList all{entry(QStringLiteral("hand"), QStringLiteral("Hand"))};
    for (const ResistanceMode *regulation : m_regulations)
        if (regulation->offered())
            all.append(entry(regulation->id(), regulation->name()));
    return all;
}

QString ResistanceBar::mode() const {
    if (current())
        return current()->id();
    return planWaits() || m_control->owner() == ResistanceControl::Plan ? QStringLiteral("plan") : QStringLiteral("hand");
}

QString ResistanceBar::missing() const {
    const int levels = guiding() ? wanted() - level() : 0;
    if (levels == 0)
        return QStringLiteral("passt");
    return (levels > 0 ? QStringLiteral("noch +%1") : QStringLiteral("noch −%1")).arg(qAbs(levels));
}

int ResistanceBar::target() const { return current() ? current()->target() : 0; }

QString ResistanceBar::unit() const { return current() ? current()->unit() : QString(); }

QString ResistanceBar::status() const {
    if (!usable())
        return m_connected ? m_control->refusal() : QStringLiteral("Keine Verbindung zum Trainer");
    const ResistanceMode *regulation = current();
    const bool active = regulation && regulation->state() == ResistanceMode::Active; // tells about the trainer itself
    if (!active && m_control->state() == ResistanceControl::NoAnswer)
        return m_control->reported() > 0 ? QStringLiteral("Der Trainer nimmt Stufe %1 nicht an").arg(m_control->level())
                                         : QStringLiteral("Der Trainer bestätigt die Stufe nicht");
    if (regulation) {
        const QString refusal = active ? QString() : regulation->refusal();
        if (!refusal.isEmpty())
            return refusal;
        if (regulation->state() != ResistanceMode::Off)
            return regulation->status();
        return m_control->guides() ? QStringLiteral("Aus. Sie sagt die Stufe an, du stellst sie") : QStringLiteral("Aus");
    }
    if (m_control->returns())
        return QStringLiteral("Vorgabe pausiert bis zum nächsten Abschnitt");
    if (planWaits())
        return QStringLiteral("Vorgabe stellt seit der Unterbrechung nicht mehr");
    if (m_control->state() == ResistanceControl::Waiting)
        return QStringLiteral("Stufe %1 wird eingestellt").arg(m_control->level());
    if (level() == 0)
        return QStringLiteral("Der Trainer meldet noch keine Stufe");
    if (m_control->owner() == ResistanceControl::Plan)
        return m_control->state() == ResistanceControl::Intervened
                   ? QStringLiteral("Am Trainer geändert, gilt bis zum nächsten Abschnitt")
                   : QStringLiteral("Die Vorgabe stellt die Stufe");
    if (level() >= m_control->highest())
        return QStringLiteral("Höchststufe erreicht");
    return QStringLiteral("Du stellst die Stufe");
}

bool ResistanceBar::warning() const {
    return !usable() || m_control->state() == ResistanceControl::NoAnswer || planWaits() ||
           (current() && current()->state() == ResistanceMode::Paused);
}

QString ResistanceBar::action() const {
    if (planWaits())
        return QStringLiteral("Weiter");
    if (!current())
        return QStringLiteral("max. ") + (m_control->controllable() ? QString::number(m_control->highest()) : QStringLiteral("–"));
    switch (current()->state()) {
    case ResistanceMode::Active:
        return QStringLiteral("Stopp");
    case ResistanceMode::Paused:
        return QStringLiteral("Weiter");
    case ResistanceMode::Off:
        break;
    }
    return QStringLiteral("Start");
}

bool ResistanceBar::canAct() const {
    if (planWaits())
        return m_control->controllable();
    return !current() || current()->state() != ResistanceMode::Paused || current()->refusal().isEmpty();
}

void ResistanceBar::choose(const QString &mode) {
    ResistanceMode *chosen = nullptr;
    for (ResistanceMode *regulation : m_regulations)
        if (regulation->id() == mode && regulation->offered())
            chosen = regulation;
    if (ResistanceMode *before = current(); before && before != chosen)
        before->stop();
    m_chosen = chosen;
    if (!chosen)
        m_control->release(ResistanceControl::Plan);
    refresh();
}

void ResistanceBar::step(int direction) {
    if (direction < 0 ? canLower() : canRaise())
        m_control->setByHand(level() + (direction < 0 ? -1 : 1));
}

void ResistanceBar::changeTarget(int direction) {
    if (ResistanceMode *regulation = current())
        regulation->setTarget(regulation->target() + direction * regulation->targetStep());
}

bool ResistanceBar::act() {
    if (planWaits()) {
        m_control->allow(ResistanceControl::Plan);
        return true;
    }
    if (!current() || current()->state() == ResistanceMode::Off)
        return false;
    if (current()->state() == ResistanceMode::Active)
        current()->stop();
    else
        current()->start();
    return true;
}

void ResistanceBar::update(bluetoothdevice *device) {
    m_connected = device && device->connected();
    if (m_connected) // also when it takes no levels, then the bar tells so
        m_offered = dynamic_cast<elliptical *>(device);
    refresh();
}

void ResistanceBar::refresh() {
    if (modes() != m_shownModes) { // by itself: the page builds its buttons again
        m_shownModes = modes();
        emit modesChanged();
    }
    const QVariantList shown{m_offered, mode(), level(),  canLower(), canRaise(), target(),
                             unit(),    status(), warning(), action(), canAct(), guiding(), wanted()};
    if (shown == m_shown)
        return;
    m_shown = shown;
    emit changed();
}
