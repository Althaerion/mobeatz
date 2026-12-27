#include "bodydata.h"
#include "qzsettings.h"

#include <QSettings>
#include <cmath>

namespace {
const QString sexEntered = QStringLiteral("mobeatz/sex_entered");
const QString interval = QStringLiteral("mobeatz/weight_reminder_days");
const QString asked = QStringLiteral("mobeatz/weight_asked");
constexpr int standardInterval = 30;

struct Value {
    double standard; // of QZ
    double from, to;
    int decimals;
};
Value valueOf(const QString &key) {
    return key == QZSettings::weight   ? Value{QZSettings::default_weight, 30, 250, 1}
           : key == QZSettings::height ? Value{QZSettings::default_height, 100, 250, 0}
                                       : Value{QZSettings::default_ftp, 50, 600, 0};
}

QString seen(const QString &key) { return QStringLiteral("mobeatz/") + key + QStringLiteral("_seen"); }
QString changedAt(const QString &key) { return QStringLiteral("mobeatz/") + key + QStringLiteral("_changed"); }
QString confirmedAt(const QString &key) { return QStringLiteral("mobeatz/") + key + QStringLiteral("_confirmed"); }

bool differ(double a, double b) { return std::abs(a - b) > 0.001; }
qint64 time(const QString &key) { return qint64(QSettings().value(key).toDouble()); }

// What is stored, as shown. Empty if it is missing, nonsense or only the default that QZ writes by itself
QString shown(const QString &key) {
    const QSettings settings;
    const Value value = valueOf(key);
    const double number = settings.value(key).toDouble();
    if (!settings.contains(key) || !BodyData::isPlausible(key, number) ||
        (!differ(number, value.standard) && !settings.contains(changedAt(key)) && !settings.contains(confirmedAt(key))))
        return QString();
    QString text = QString::number(number, 'f', value.decimals);
    if (text.endsWith(QStringLiteral(".0")))
        text.chop(2);
    return text.replace('.', ',');
}

// The number that was typed, NaN for anything else or out of range
double read(const QString &key, const QString &text) {
    const QString plain = text.trimmed().replace(',', '.');
    for (const QChar c : plain)
        if (c != '.' && (c < '0' || c > '9'))
            return NAN;
    const Value value = valueOf(key);
    bool ok = false;
    const double number = plain.toDouble(&ok);
    if (!ok || number < value.from || number > value.to)
        return NAN;
    return QString::number(number, 'f', value.decimals).toDouble();
}
} // namespace

QString BodyData::weight() const { return shown(QZSettings::weight); }

QString BodyData::height() const { return shown(QZSettings::height); }

QString BodyData::ftp() const { return shown(QZSettings::ftp); }

QString BodyData::sex() const {
    const QSettings settings;
    const QString sex = settings.value(QZSettings::sex, QZSettings::default_sex).toString();
    return sex != QZSettings::default_sex || settings.value(sexEntered).toBool() ? sex : QString();
}

qint64 BodyData::weightChanged() const { return time(changedAt(QZSettings::weight)); }

qint64 BodyData::heightChanged() const { return time(changedAt(QZSettings::height)); }

qint64 BodyData::weightConfirmed() const { return time(confirmedAt(QZSettings::weight)); }

int BodyData::reminderDays() const { return QSettings().value(interval, standardInterval).toInt(); }

void BodyData::setReminderDays(int days) {
    QSettings().setValue(interval, days);
    emit reminderDaysChanged();
}

QString BodyData::check(const QString &weight, const QString &height) const {
    if (!weight.trimmed().isEmpty() && std::isnan(read(QZSettings::weight, weight)))
        return QStringLiteral("Bitte gib dein Gewicht zwischen 30 und 250 kg ein.");
    if (!height.trimmed().isEmpty() && std::isnan(read(QZSettings::height, height)))
        return QStringLiteral("Bitte gib deine Größe zwischen 100 und 250 cm ein.");
    return QString();
}

QString BodyData::save(const QString &weight, const QString &height, const QString &sex) {
    const QString error = check(weight, height);
    if (!error.isEmpty())
        return error;
    write(QZSettings::weight, weight);
    write(QZSettings::height, height);
    if (sex != this->sex()) {
        QSettings settings;
        if (sex.isEmpty())
            settings.remove(QZSettings::sex);
        else
            settings.setValue(QZSettings::sex, sex);
        settings.setValue(sexEntered, !sex.isEmpty());
    }
    emit changed();
    return QString();
}

// changed() resets the fields, so it comes once and after the last one
QString BodyData::save(const QString &weight, const QString &height, const QString &sex, const QString &ftp) {
    const QString error = check(weight, height), ftpError = checkFtp(ftp);
    if (!error.isEmpty() || !ftpError.isEmpty())
        return error.isEmpty() ? ftpError : error;
    write(QZSettings::ftp, ftp);
    return save(weight, height, sex);
}

QString BodyData::checkFtp(const QString &ftp) const {
    return ftp.trimmed().isEmpty() || !std::isnan(read(QZSettings::ftp, ftp))
               ? QString()
               : QStringLiteral("Bitte gib deinen FTP zwischen 50 und 600 Watt ein.");
}

QString BodyData::saveFtp(const QString &ftp) {
    const QString error = checkFtp(ftp);
    if (!error.isEmpty())
        return error;
    write(QZSettings::ftp, ftp);
    emit changed();
    return QString();
}

// Only a real change: QZ may store more decimals than are shown, and an unchanged value keeps its time
void BodyData::write(const QString &key, const QString &text) {
    const QString before = shown(key);
    QSettings settings;
    if (text.trimmed().isEmpty()) {
        if (!before.isEmpty()) {
            settings.remove(key);
            forgetTimes(key);
        }
        return;
    }
    const double number = read(key, text);
    if (!before.isEmpty() && !differ(number, read(key, before)))
        return;
    settings.setValue(key, number);
    settings.setValue(seen(key), number);
    settings.setValue(changedAt(key), m_clock());
}

// A time in the future comes from a wrong clock and says nothing. It is kept: maybe the clock is wrong now
bool BodyData::isWithin(qint64 time, int days) const {
    const qint64 now = m_clock();
    return time > 0 && time <= now && now - time < days * qint64(24 * 60 * 60 * 1000);
}

bool BodyData::reminderDue() const {
    const int days = reminderDays();
    if (days <= 0)
        return false;
    if (weight().isEmpty())
        return !isWithin(time(asked), days);
    return !isWithin(weightChanged(), days) && !isWithin(weightConfirmed(), days) && !isWithin(time(asked), 1);
}

QString BodyData::answerReminder(const QString &weight) {
    const QString error = check(weight.trimmed().isEmpty() ? QStringLiteral("0") : weight, QString());
    if (!error.isEmpty())
        return error;
    const QString before = this->weight();
    write(QZSettings::weight, weight);
    if (this->weight() == before)
        confirmWeight();
    else
        emit changed();
    return QString();
}

qint64 BodyData::confirmedTime(const QString &key) { return time(confirmedAt(key)); }

void BodyData::confirmWeight() {
    QSettings().setValue(confirmedAt(QZSettings::weight), m_clock());
    emit changed();
}

void BodyData::postponeReminder() { QSettings().setValue(asked, m_clock()); }

void BodyData::update() {
    QSettings settings;
    bool any = false;
    for (const QString &key : {QZSettings::weight, QZSettings::height, QZSettings::ftp}) {
        const double standard = valueOf(key).standard, number = settings.value(key, standard).toDouble();
        if (!settings.contains(key) && (settings.contains(changedAt(key)) || settings.contains(confirmedAt(key)) ||
                                        differ(settings.value(seen(key), standard).toDouble(), standard)))
            forgetTimes(key); // removed, not changed to the default
        const bool known = settings.contains(seen(key));
        if (known && !differ(number, settings.value(seen(key)).toDouble()))
            continue;
        settings.setValue(seen(key), number);
        if (known)
            settings.setValue(changedAt(key), m_clock());
        any = true;
    }
    if (any)
        emit changed();
}

void BodyData::forgetTimes(const QString &key) {
    QSettings settings;
    for (const QString &name : {seen(key), changedAt(key), confirmedAt(key)})
        settings.remove(name);
}

double BodyData::number(const QString &key) { return shown(key).isEmpty() ? NAN : QSettings().value(key).toDouble(); }

qint64 BodyData::changedTime(const QString &key) { return time(changedAt(key)); }

bool BodyData::isPlausible(const QString &key, double number) {
    const Value value = valueOf(key);
    return number >= value.from && number <= value.to;
}

bool BodyData::isSame(const QString &key, double a, double b) {
    return std::abs(a - b) <= 0.5 * std::pow(10, -valueOf(key).decimals) + 0.001;
}

// All at once: a new value alone would be a change of now for update()
void BodyData::adopt(const QString &key, double number, qint64 time) {
    QSettings settings;
    if (!isSame(key, this->number(key), number))
        settings.setValue(key, QString::number(number, 'f', valueOf(key).decimals).toDouble());
    settings.setValue(seen(key), settings.value(key));
    settings.setValue(changedAt(key), double(time));
    emit changed();
}
