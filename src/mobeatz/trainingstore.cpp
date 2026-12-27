#include "trainingstore.h"

#include "evaluationstate.h"
#include "livestate.h"
#include "rawrecorder.h"
#include "resumestate.h"
#include "trainingimport.h"

#include <QDir>
#include <QSaveFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QtDebug>
#include <algorithm>
#include <cmath>

namespace {

const QStringList kinds{QString(), QStringLiteral("grundlage"), QStringLiteral("intervall"), QStringLiteral("test"),
                        QStringLiteral("locker")};
const QString crossTrainer = QStringLiteral("crosstrainer"), cycling = QStringLiteral("cycling");
const QStringList devices{crossTrainer, QStringLiteral("laufband"), cycling};
const QString backupFiles = QStringLiteral("*QZ-backup-*.fit");
constexpr int coursePoints = 300; // of the page of a training
constexpr qint64 longestBreak = 60 * 60 * 1000; // ms, until then a training can be resumed

bool run(QSqlQuery &query) {
    if (query.exec())
        return true;
    qWarning() << "training database:" << query.lastError().text() << query.lastQuery();
    return false;
}

QSqlQuery prepared(const QSqlDatabase &database, const QString &sql, const QVariantList &values = {}) {
    QSqlQuery query(database);
    query.prepare(sql);
    for (const QVariant &value : values)
        query.addBindValue(value);
    return query;
}

// Lists are text with commas in the database. File names and tags have none.
QStringList list(const QVariant &text) { return text.toString().split(QLatin1Char(','), Qt::SkipEmptyParts); }

/** Each begins with its second: without those after the end. */
void cut(QStringList &noted, int seconds) {
    while (!noted.isEmpty() && noted.constLast().section(QLatin1Char(' '), 0, 0).toInt() >= seconds)
        noted.removeLast();
}

// Never null, the columns are NOT NULL
QString text(const QStringList &list) { return QStringLiteral("") + list.join(QLatin1Char(',')); }

QString lines(const QStringList &files) { return QStringLiteral("") + files.join(QLatin1Char('\n')); }

QString text(const QVector<int> &numbers) {
    QStringList parts;
    for (const int number : numbers)
        parts.append(QString::number(number));
    return text(parts);
}

QVector<int> numbers(const QVariant &text) {
    QVector<int> numbers;
    for (const QString &part : list(text))
        numbers.append(part.toInt());
    return numbers;
}

QVector<Evaluation::Change> modesOf(const QStringList &texts) {
    QVector<Evaluation::Change> modes;
    for (const QString &text : texts)
        modes.append({text.section(QLatin1Char(' '), 0, 0).toInt(), Evaluation::fromId(text.section(QLatin1Char(' '), 1))});
    return modes;
}

QVector<TrainingInfo::Pause> pausesOf(const QStringList &texts) {
    QVector<TrainingInfo::Pause> pauses;
    for (const QString &text : texts)
        pauses.append({text.section(QLatin1Char(' '), 0, 0).toInt(), text.section(QLatin1Char(' '), 1).toInt()});
    return pauses;
}

QVector<PulseEvent> pulseEventsOf(const QStringList &texts) {
    QVector<PulseEvent> events;
    for (const QString &text : texts)
        events.append(PulseEvent::fromString(text));
    return events;
}

QStringList tagsOf(const QString &input) {
    QStringList tags;
    for (const QString &part : input.split(QLatin1Char(','))) {
        const QString tag = part.simplified();
        if (!tag.isEmpty() && !tags.contains(tag, Qt::CaseInsensitive))
            tags.append(tag);
    }
    return tags;
}

QVariant orNull(double value) { return std::isnan(value) ? QVariant() : value; }
double orNaN(const QVariant &value) { return value.isNull() ? qQNaN() : value.toDouble(); }

QVariantMap entry(const TrainingInfo &info) {
    return {{QStringLiteral("id"), info.id},
            {QStringLiteral("title"), info.title()},
            {QStringLiteral("name"), info.name},
            {QStringLiteral("start"), info.start},
            {QStringLiteral("seconds"), info.seconds},
            {QStringLiteral("averagePower"), info.averagePower},
            {QStringLiteral("averageHeart"), info.averageHeart},
            {QStringLiteral("efficiency"), info.efficiency()},
            {QStringLiteral("heartRecovery"), info.heartRecovery},
            {QStringLiteral("kind"), info.kind},
            {QStringLiteral("tags"), info.tags},
            {QStringLiteral("note"), info.note},
            {QStringLiteral("effort"), info.effort},
            {QStringLiteral("simulated"), info.simulated},
            {QStringLiteral("transferState"), info.transferState},
            {QStringLiteral("transferError"), info.transferError},
            {QStringLiteral("device"), info.device},
            {QStringLiteral("excluded"), info.excluded},
            {QStringLiteral("corrected"), info.corrected()}};
}

void scale(QVector<double> &course, double factor) {
    for (double &value : course)
        value *= factor;
}

/** What the driver says counts only for a bike: a crosstrainer can run as treadmill. */
QString deviceOf(const QString &resume) {
    return ResumeState::fromString(resume).machine == BIKE ? cycling : crossTrainer;
}

} // namespace

bool TrainingStore::pedaled(const Training &training) {
    return training.isValid() &&
           (!std::isnan(Training::highest(training.power)) || !std::isnan(Training::highest(training.cadence)));
}

QVector<QStringList> TrainingStore::schema() {
    return {{
        QStringLiteral("CREATE TABLE trainings ("
                       "id TEXT PRIMARY KEY,"           // TrainingInfo::idOf()
                       "file TEXT NOT NULL,"            // in this folder, or absolute if it could not be copied
                       "exports TEXT NOT NULL,"         // the files QZ wrote of it, one per line, deleted with it
                       "start INTEGER NOT NULL,"        // seconds since 1970
                       "seconds INTEGER NOT NULL,"      // active time
                       "average_power REAL,"            // both as in the file, without corrections
                       "average_heart REAL,"            //
                       "name TEXT NOT NULL DEFAULT ''," // empty: the automatic one
                       "kind TEXT NOT NULL DEFAULT '',"
                       "tags TEXT NOT NULL DEFAULT '',"
                       "note TEXT NOT NULL DEFAULT '',"
                       "effort INTEGER NOT NULL DEFAULT 0,"
                       "zone_limits TEXT NOT NULL,"
                       "power_factor REAL NOT NULL DEFAULT 1,"
                       "cadence_factor REAL NOT NULL DEFAULT 1,"
                       "excluded INTEGER NOT NULL DEFAULT 0,"
                       "simulated INTEGER NOT NULL DEFAULT 0,"
                       "transfer_state TEXT NOT NULL DEFAULT '',"
                       "transfer_error TEXT NOT NULL DEFAULT '',"
                       "plan TEXT NOT NULL DEFAULT '',"
                       "template TEXT NOT NULL DEFAULT '',"
                       "recordings TEXT NOT NULL DEFAULT '',"
                       "modes TEXT NOT NULL DEFAULT '')"), // "0 automatik,312 watt-halbiert"
        QStringLiteral("CREATE INDEX trainings_start ON trainings (start)"),
        // A later export or import does not bring them back
        QStringLiteral("CREATE TABLE deleted (id TEXT PRIMARY KEY)"),
        // Trainings that have begun and are not finished. What is in it when the app starts was cut off
        QStringLiteral("CREATE TABLE running (begin INTEGER PRIMARY KEY, simulated INTEGER NOT NULL,"
                       "zone_limits TEXT NOT NULL, recordings TEXT NOT NULL, modes TEXT NOT NULL)"),
    }, {
        QStringLiteral("ALTER TABLE trainings ADD COLUMN device TEXT NOT NULL DEFAULT 'crosstrainer'"),
        QStringLiteral("ALTER TABLE trainings ADD COLUMN imported INTEGER NOT NULL DEFAULT 0"),
    }, {
        QStringLiteral("ALTER TABLE trainings ADD COLUMN pulse_control TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("ALTER TABLE running ADD COLUMN pulse_control TEXT NOT NULL DEFAULT ''"),
    }, {
        // TrainingFigures::toString(). Counts while version and seconds fit
        QStringLiteral("CREATE TABLE figures (id TEXT PRIMARY KEY, version INTEGER NOT NULL, seconds INTEGER NOT NULL,"
                       "data TEXT NOT NULL)"),
    }, {
        QStringLiteral("ALTER TABLE trainings ADD COLUMN pauses TEXT NOT NULL DEFAULT ''"), // "312 45,900 20"
        QStringLiteral("ALTER TABLE running ADD COLUMN pauses TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("ALTER TABLE running ADD COLUMN plan TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("ALTER TABLE running ADD COLUMN template TEXT NOT NULL DEFAULT ''"),
    }, {
        // Beats in the minute after the exertion, see PulseRecovery. -1 is not measured, 0 is a pulse that has not fallen
        QStringLiteral("ALTER TABLE trainings ADD COLUMN heart_recovery INTEGER NOT NULL DEFAULT -1"),
    }, {
        // 1: TrainingInfo::levelsAsShown
        QStringLiteral("ALTER TABLE trainings ADD COLUMN levels_as_shown INTEGER NOT NULL DEFAULT 0"),
    }, {
        QStringLiteral("ALTER TABLE trainings ADD COLUMN ftp INTEGER NOT NULL DEFAULT 0"), // in W, 0 is not known
        QStringLiteral("ALTER TABLE running ADD COLUMN ftp INTEGER NOT NULL DEFAULT 0"),
    }, {
        QStringLiteral("ALTER TABLE trainings ADD COLUMN resume TEXT NOT NULL DEFAULT ''"), // ResumeState
        QStringLiteral("ALTER TABLE running ADD COLUMN resume TEXT NOT NULL DEFAULT ''"),
        QStringLiteral("ALTER TABLE running ADD COLUMN resumed TEXT NOT NULL DEFAULT ''"), // id of the one that goes on
    }};
}

bool TrainingStore::migrate(QSqlDatabase &database, const QVector<QStringList> &steps) {
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("PRAGMA user_version")) || !query.next())
        return false;
    int version = query.value(0).toInt();
    query.finish();
    for (; version < steps.size(); version++) {
        database.transaction();
        QStringList step = steps.at(version);
        step.append(QStringLiteral("PRAGMA user_version = %1").arg(version + 1));
        for (const QString &sql : step) {
            if (!query.exec(sql)) {
                qWarning() << "training database not extended:" << query.lastError().text();
                query.finish();
                database.rollback();
                return false;
            }
        }
        query.finish();
        if (!database.commit())
            return false;
    }
    return true;
}

TrainingStore::TrainingStore(const QString &folder, const QString &exportFolder, QObject *parent)
    : QObject(parent), m_importer(new TrainingImport(this)), m_comparison(new TrainingComparison(this)),
      m_summary(new TrainingSummary(this)),
      m_folder(folder), m_exportFolder(exportFolder) {
    connect(this, &TrainingStore::changed, this, [this] { m_previewed = Training(); });
    open();
    m_opened = QDateTime::currentMSecsSinceEpoch();
    findInterrupted();
}

TrainingStore::~TrainingStore() {
    const QString connection = m_database.connectionName();
    m_database = QSqlDatabase();
    QSqlDatabase::removeDatabase(connection);
}

QString TrainingStore::defaultFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/Mobeatz");
}

// After a reinstallation on Android 14 and later the files of the installation before can neither be opened nor
// replaced. Then another name, as homeform::historyDatabasePath() does it.
void TrainingStore::open() {
    if (!QDir().mkpath(m_folder + QStringLiteral("/Trainings"))) {
        m_folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(m_folder + QStringLiteral("/Trainings"));
    }
    static int connections = 0;
    m_database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                           QStringLiteral("mobeatz-%1").arg(++connections));
    for (int i = 0; i < 20; i++) {
        const QString name = i == 0 ? QStringLiteral("mobeatz.sqlite") : QStringLiteral("mobeatz-%1.sqlite").arg(i);
        const QString path = QDir(m_folder).filePath(name);
        if (!QFile(path).open(QIODevice::ReadWrite))
            continue;
        m_database.setDatabaseName(path);
        if (m_database.open() && migrate(m_database))
            return;
        break; // never leave a readable database for an empty one
    }
    qWarning() << "training database not usable" << m_folder << m_database.lastError().text();
}

QList<TrainingInfo> TrainingStore::all() const {
    return read(prepared(m_database, QStringLiteral("SELECT * FROM trainings ORDER BY start DESC"), {}));
}

TrainingInfo TrainingStore::info(const QString &id) const {
    return read(prepared(m_database, QStringLiteral("SELECT * FROM trainings WHERE id = ?"), {id})).value(0);
}

QList<TrainingInfo> TrainingStore::read(QSqlQuery query) const {
    QList<TrainingInfo> all;
    if (!run(query))
        return all;
    while (query.next()) {
        const auto value = [&query](const char *column) { return query.value(QLatin1String(column)); };
        TrainingInfo info;
        info.id = value("id").toString();
        info.start = QDateTime::fromSecsSinceEpoch(value("start").toLongLong());
        info.seconds = value("seconds").toInt();
        info.powerFactor = value("power_factor").toDouble();
        info.cadenceFactor = value("cadence_factor").toDouble();
        info.averagePower = orNaN(value("average_power")) * info.powerFactor;
        info.averageHeart = orNaN(value("average_heart"));
        if (value("heart_recovery").toInt() >= 0)
            info.heartRecovery = value("heart_recovery").toInt();
        info.name = value("name").toString();
        info.kind = value("kind").toString();
        info.tags = list(value("tags"));
        info.note = value("note").toString();
        info.effort = value("effort").toInt();
        info.zoneLimits = numbers(value("zone_limits"));
        info.ftp = value("ftp").toInt();
        info.excluded = value("excluded").toBool();
        info.simulated = value("simulated").toBool();
        info.levelsAsShown = value("levels_as_shown").toBool();
        info.device = value("device").toString();
        info.transferState = value("transfer_state").toString();
        info.transferError = value("transfer_error").toString();
        info.plan = value("plan").toString();
        info.templateId = value("template").toString();
        info.recordings = list(value("recordings"));
        info.modes = modesOf(list(value("modes")));
        info.pauses = pausesOf(list(value("pauses")));
        info.pulseControl = pulseEventsOf(list(value("pulse_control")));
        info.resume = value("resume").toString();
        all.append(info);
    }
    return all;
}

QString TrainingStore::pathOf(const QString &id) const {
    QSqlQuery query = prepared(m_database, QStringLiteral("SELECT file FROM trainings WHERE id = ?"), {id});
    if (!run(query) || !query.next())
        return QString();
    return QDir(m_folder).absoluteFilePath(query.value(0).toString());
}

Training TrainingStore::load(const QString &id) const { return read(info(id), pathOf(id)); }

Training TrainingStore::read(const TrainingInfo &info, const QString &path) {
    Training training;
    if (!info.id.isEmpty())
        training = Training::read(path);
    training.info = info;
    scale(training.power, info.powerFactor);
    scale(training.cadence, info.cadenceFactor);
    if (!info.levelsAsShown && !info.simulated && training.hasTenfoldLevels())
        for (double &level : training.resistance)
            level /= 10; // exact, unlike a factor of 0.1
    return training;
}

QHash<QString, TrainingFigures> TrainingStore::figures() const {
    QHash<QString, TrainingFigures> all;
    const QHash<QString, StoredFigures> stored = storedFigures();
    for (auto one = stored.cbegin(); one != stored.cend(); ++one)
        all.insert(one.key(), one->read());
    return all;
}

TrainingFigures TrainingStore::StoredFigures::read() const {
    TrainingFigures figures = TrainingFigures::fromString(data);
    figures.scale(powerFactor);
    return figures;
}

QHash<QString, TrainingStore::StoredFigures> TrainingStore::storedFigures() const {
    QHash<QString, StoredFigures> all;
    QSqlQuery query = prepared(m_database,
                               QStringLiteral("SELECT id, data, power_factor FROM figures JOIN trainings USING (id) "
                                              "WHERE version = ? AND figures.seconds = trainings.seconds"),
                               {TrainingFigures::version});
    run(query);
    while (query.next())
        all.insert(query.value(0).toString(), {query.value(1).toString(), query.value(2).toDouble()});
    return all;
}

void TrainingStore::setFigures(const QString &id, int seconds, const TrainingFigures &figures) {
    QSqlQuery query = prepared(m_database, QStringLiteral("INSERT OR REPLACE INTO figures VALUES (?, ?, ?, ?)"),
                               {id, TrainingFigures::version, seconds, figures.toString()});
    run(query);
}

bool TrainingStore::set(const QString &id, const QVariantMap &columns) {
    if (columns.isEmpty())
        return false;
    QVariantList values = columns.values();
    values.append(id);
    QSqlQuery query = prepared(m_database,
                               QStringLiteral("UPDATE trainings SET ") + columns.keys().join(QStringLiteral(" = ?, ")) +
                                   QStringLiteral(" = ? WHERE id = ?"),
                               values);
    if (!run(query) || query.numRowsAffected() != 1)
        return false;
    emit changed();
    return true;
}

bool TrainingStore::edit(const QString &id, const QVariantMap &values) {
    QVariantMap columns;
    for (auto value = values.cbegin(); value != values.cend(); ++value) {
        if (value.key() == QStringLiteral("name")) {
            columns[value.key()] = QStringLiteral("") + value->toString().simplified();
        } else if (value.key() == QStringLiteral("note")) {
            columns[value.key()] = QStringLiteral("") + value->toString().trimmed();
        } else if (value.key() == QStringLiteral("tags")) {
            columns[value.key()] = text(tagsOf(value->toString()));
        } else if (value.key() == QStringLiteral("kind") && kinds.contains(value->toString())) {
            columns[value.key()] = QStringLiteral("") + value->toString();
        } else if (value.key() == QStringLiteral("effort") && value->toInt() >= 0 && value->toInt() <= 10) {
            columns[value.key()] = value->toInt();
        } else if (value.key() == QStringLiteral("device") && devices.contains(value->toString())) {
            columns[value.key()] = value->toString();
        } else {
            return false;
        }
    }
    return set(id, columns);
}

QVariantMap TrainingStore::preview(const QString &id, double powerFactor, double cadenceFactor) const {
    // As in the file, without what is applied now. The page asks with every tap on a factor
    if (m_previewed.info.id != id)
        m_previewed = info(id).id.isEmpty() ? Training() : Training::read(pathOf(id));
    Training training = m_previewed;
    if (!training.isValid())
        return {};
    const double heart = training.info.averageHeart;
    const double power = training.info.averagePower, highest = Training::highest(training.power);
    const double cadence = Training::average(training.cadence);
    scale(training.power, powerFactor);
    const int step = qMax(1, (training.power.size() + coursePoints - 1) / coursePoints);
    return {{QStringLiteral("averagePowerBefore"), power},
            {QStringLiteral("averagePower"), power * powerFactor},
            {QStringLiteral("highestPowerBefore"), highest},
            {QStringLiteral("highestPower"), highest * powerFactor},
            {QStringLiteral("averageCadenceBefore"), cadence},
            {QStringLiteral("averageCadence"), cadence * cadenceFactor},
            {QStringLiteral("efficiencyBefore"), power / heart},
            {QStringLiteral("efficiency"), power * powerFactor / heart},
            {QStringLiteral("power"), Training::condensed(training.power, step, true)}};
}

bool TrainingStore::correct(const QString &id, double powerFactor, double cadenceFactor) {
    const auto sensible = [](double factor) { return factor >= 0.1 && factor <= 10; };
    if (!sensible(powerFactor) || !sensible(cadenceFactor))
        return false;
    return set(id, {{QStringLiteral("power_factor"), powerFactor}, {QStringLiteral("cadence_factor"), cadenceFactor}});
}

bool TrainingStore::exclude(const QString &id, bool excluded) {
    return set(id, {{QStringLiteral("excluded"), int(excluded)}});
}

QStringList TrainingStore::tags() const {
    QStringList tags;
    for (const TrainingInfo &info : all())
        for (const QString &tag : info.tags)
            if (!tags.contains(tag, Qt::CaseInsensitive))
                tags.append(tag);
    std::sort(tags.begin(), tags.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
    return tags;
}

QVariantList TrainingStore::find(const QVariantMap &filter) const {
    const QDate from = filter[QStringLiteral("from")].toDate(), to = filter[QStringLiteral("to")].toDate();
    const QString kind = filter[QStringLiteral("kind")].toString(), tag = filter[QStringLiteral("tag")].toString();
    const bool simulated = filter[QStringLiteral("simulated")].toBool();
    QVariantList found;
    for (const TrainingInfo &info : all()) {
        const QDate day = info.start.date();
        if ((info.simulated && !simulated) || (from.isValid() && day < from) || (to.isValid() && day > to) ||
            (!kind.isEmpty() && info.kind != kind) || (!tag.isEmpty() && !info.tags.contains(tag, Qt::CaseInsensitive)))
            continue;
        found.append(entry(info));
    }
    return found;
}

QVariantMap TrainingStore::details(const QString &id) const {
    const Training training = load(id);
    QVariantMap details = entry(training.info);
    details[QStringLiteral("valid")] = training.isValid();
    details[QStringLiteral("highestPower")] = Training::highest(training.power);
    details[QStringLiteral("highestHeart")] = Training::highest(training.heart);
    details[QStringLiteral("averageCadence")] = Training::average(training.cadence);
    details[QStringLiteral("averageResistance")] = Training::average(training.resistance);
    details[QStringLiteral("calories")] = training.calories;
    details[QStringLiteral("powerFactor")] = training.info.powerFactor;
    details[QStringLiteral("cadenceFactor")] = training.info.cadenceFactor;
    QVariantList zones;
    for (int zone = 1; zone <= 5; zone++)
        zones.append(training.zoneSeconds(zone));
    details[QStringLiteral("zoneSeconds")] = zones;
    QVariantList limits;
    for (const int limit : training.info.zoneLimits)
        limits.append(limit);
    details[QStringLiteral("zoneLimits")] = limits;

    QVariantList modes;
    for (const Evaluation::Change &change : training.info.modes)
        modes.append(QVariantMap{{QStringLiteral("second"), change.second},
                                 {QStringLiteral("name"), EvaluationState::name(change.mode)}});
    details[QStringLiteral("modes")] = modes;
    QVariantList pulseControl;
    for (const PulseEvent &event : training.info.pulseControl)
        pulseControl.append(
            QVariantMap{{QStringLiteral("second"), event.second}, {QStringLiteral("text"), event.text()}});
    details[QStringLiteral("pulseControl")] = pulseControl;

    details[QStringLiteral("curve")] = PulsePower(training).toVariant();
    const int step = qMax(1, (training.power.size() + coursePoints - 1) / coursePoints);
    details[QStringLiteral("power")] = Training::condensed(training.power, step, true);
    details[QStringLiteral("heart")] = Training::condensed(training.heart, step, true);
    details[QStringLiteral("resistance")] = Training::condensed(training.resistance, step, false);

    // What a question before deleting has to say
    int recordings = 0;
    bool writing = false;
    for (const QString &file : training.info.recordings) {
        const QString path = QDir(RawRecorder::folder()).filePath(file);
        recordings += QFile::exists(path);
        writing = writing || RawRecorder::isWriting(path);
    }
    details[QStringLiteral("recordings")] = recordings;
    details[QStringLiteral("recordingWriting")] = writing;
    return details;
}

void TrainingStore::track(const LiveState &live, const QString &recording,
                          const QVector<Evaluation::Change> &modes, const QString &plan, qint64 now,
                          const QString &resume) {
    trackPause(live, now);
    m_context.plan = plan;
    m_context.resume = resume;
    m_context.templateId = live.templateTraining().used() ? live.templateTraining().id() : QString();
    if (!live.connected()) {
        if (m_begin != 0) {
            m_lastSeconds = qMax(m_lastSeconds, live.seconds()); // the time goes on
            trackPulseControl(live); // it was paused with the connection
        }
        return;
    }
    if (live.seconds() < m_lastSeconds) { // a new training, or the trainer is back after a lost connection
        m_over = false;
        if (m_begin != 0) {
            m_earlierModes = m_context.modes;
            m_earlierPulseControl = m_context.pulseControl;
            m_earlierSeconds += m_lastSeconds;
        }
    }
    m_lastSeconds = live.seconds();
    m_context.modes = m_earlierModes;
    for (const Evaluation::Change &change : modes) {
        const QString id = Evaluation::id(change.mode);
        const int second = m_earlierSeconds + live.secondOf(change.second);
        if (second == 0) // several before the first movement: the last one counts
            m_context.modes.clear();
        if (m_context.modes.isEmpty() || m_context.modes.constLast().section(QLatin1Char(' '), 1) != id)
            m_context.modes.append(QStringLiteral("%1 %2").arg(second).arg(id));
    }
    trackPulseControl(live);
    // Once simulated, always simulated: such values must not get into statistics or Health Connect
    m_context.simulated = live.simulated() || (m_begin != 0 && m_context.simulated);
    m_context.zoneLimits.clear();
    for (const QVariant &limit : live.zoneLimits().mid(0, 5))
        m_context.zoneLimits.append(limit.toInt());
    m_context.ftp = live.cycling().ftp();
    const QString file = QFileInfo(recording).fileName();
    if (!file.isEmpty() && file != m_oldRecording && !m_context.recordings.contains(file))
        m_context.recordings.append(file);

    if (m_begin == 0) {
        if (m_over || !live.running() || live.seconds() == 0)
            return;
        m_begin = now;
    } else {
        // The entry of a Standardtest has the second in it. Once a minute is enough for that, as for the backups of QZ
        Context sameSecond = m_context;
        if (now - m_written < 60000 && m_stored.plan.section(QLatin1Char(' '), 0, 0) == m_context.plan.section(QLatin1Char(' '), 0, 0))
            sameSecond.plan = m_stored.plan;
        if (sameSecond == m_stored)
            return;
    }
    m_written = now;
    writeContext();
}

TrainingInfo TrainingStore::resumable(BLUETOOTH_TYPE machine, bool simulated, qint64 now) const {
    const TrainingInfo last = read(prepared(m_database,
                                            QStringLiteral("SELECT * FROM trainings WHERE simulated = ? AND imported = 0 "
                                                           "ORDER BY start DESC LIMIT 1"),
                                            {int(simulated)})).value(0);
    return canGoOn(last, now) && ResumeState::fromString(last.resume).machine == machine ? last : TrainingInfo();
}

bool TrainingStore::canGoOn(const TrainingInfo &info, qint64 now) {
    if (info.id.isEmpty() || ResumeState::fromString(info.resume).machine == UNKNOWN)
        return false;
    const qint64 since = now - info.end().toMSecsSinceEpoch();
    // The clock of the phone may have been set, and the seconds are rounded
    return since > -60 * 1000 && since <= longestBreak;
}

bool TrainingStore::resume(const QString &id, qint64 now) {
    QSqlQuery query = prepared(m_database,
                               QStringLiteral("SELECT recordings, pulse_control, pauses, simulated FROM trainings WHERE id = ?"),
                               {id});
    if (!run(query) || !query.next())
        return false;
    endTracking(); // what has begun meanwhile was only the time until the answer
    m_context.recordings = list(query.value(0));
    m_context.pulseControl = m_earlierPulseControl = list(query.value(1));
    m_context.pauses = list(query.value(2));
    m_context.simulated = query.value(3).toBool();
    m_context.resumed = id;
    query.finish();
    const TrainingInfo info = this->info(id);
    m_oldRecording.clear(); // the trainer may still write the same one
    m_lastSeconds = info.seconds - 1;
    m_pausedAt = info.end().toMSecsSinceEpoch();
    m_over = false;
    m_begin = now;
    m_written = now;
    writeContext();
    return true;
}

void TrainingStore::goBackTo(int second, qint64 now) {
    if (m_begin == 0 || second >= m_lastSeconds)
        return;
    m_pausedAt = now - (m_lastSeconds - second) * 1000;
    m_lastSeconds = second;
}

// The file counts the seconds of the training only, the time of day needs the pauses too
void TrainingStore::trackPause(const LiveState &live, qint64 now) {
    if (!live.paused()) {
        const int duration = int((now - m_pausedAt + 500) / 1000);
        if (m_pausedAt != 0 && duration > 0)
            m_context.pauses.append(QStringLiteral("%1 %2").arg(m_earlierSeconds + m_lastSeconds).arg(duration));
        m_pausedAt = 0;
    } else if (m_pausedAt == 0 && m_begin != 0) {
        m_pausedAt = now;
    }
}

void TrainingStore::trackPulseControl(const LiveState &live) {
    m_context.pulseControl = m_earlierPulseControl;
    for (PulseEvent event : live.pulseControl().events()) {
        event.second += m_earlierSeconds;
        m_context.pulseControl.append(event.toString());
    }
}

void TrainingStore::writeContext() {
    m_stored = m_context;
    QSqlQuery query = prepared(m_database, QStringLiteral("INSERT OR REPLACE INTO running (begin, simulated, zone_limits, recordings, "
                                              "modes, pulse_control, pauses, plan, template, ftp, resume, resumed) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"),
                               {m_begin, m_context.simulated, text(m_context.zoneLimits), text(m_context.recordings),
                                text(m_context.modes), text(m_context.pulseControl), text(m_context.pauses),
                                QStringLiteral("") + m_context.plan, QStringLiteral("") + m_context.templateId, m_context.ftp,
                                QStringLiteral("") + m_context.resume, QStringLiteral("") + m_context.resumed});
    run(query);
}

void TrainingStore::endTracking() {
    QSqlQuery query = prepared(m_database, QStringLiteral("DELETE FROM running WHERE begin = ?"), {m_begin});
    run(query);
    m_begin = 0;
    if (!m_context.recordings.isEmpty())
        m_oldRecording = m_context.recordings.constLast();
    m_context.recordings.clear();
    m_context.modes.clear();
    m_context.pulseControl.clear();
    m_context.pauses.clear();
    m_context.resumed.clear();
    m_pausedAt = 0;
    m_earlierPulseControl.clear();
    m_earlierModes.clear();
    m_earlierSeconds = 0;
    m_over = m_lastSeconds > 0; // else the next training could not be told by its smaller seconds
}

QString TrainingStore::finish(const QString &fitFile) {
    const Context context = m_context;
    endTracking();
    return add(Training::read(fitFile), fitFile, {fitFile}, context);
}

bool TrainingStore::isDeleted(const QString &id) const {
    QSqlQuery query = prepared(m_database, QStringLiteral("SELECT 1 FROM deleted WHERE id = ?"), {id});
    return run(query) && query.next();
}

void TrainingStore::allowAgain(const QString &id) {
    QSqlQuery query = prepared(m_database, QStringLiteral("DELETE FROM deleted WHERE id = ?"), {id});
    run(query);
}

QString TrainingStore::add(const Training &training, const QString &source, const QStringList &exports,
                           const Context &context, const QString &importedDevice, bool interrupted) {
    const QString id = training.info.id;
    if (!m_database.isOpen() || !pedaled(training) || isDeleted(id))
        return QString();

    QSqlQuery known = prepared(m_database, QStringLiteral("SELECT seconds, exports, file FROM trainings WHERE id = ?"), {id});
    if (!run(known))
        return QString();
    const bool isNew = !known.next();
    const bool resumed = !isNew && context.resumed == id;
    const QStringList allExports = isNew ? exports : known.value(1).toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts) + exports;
    if (!isNew && known.value(0).toInt() >= training.info.seconds) {
        set(id, {{QStringLiteral("exports"), lines(allExports)}});
        if (resumed && !interrupted)
            emit finished(id); // nobody has moved since, but it is over
        return id;
    }
    known.finish();

    QString file = QStringLiteral("Trainings/") + id + QStringLiteral(".fit");
    QFile input(source);
    QSaveFile target(QDir(m_folder).filePath(file));
    if (!input.open(QIODevice::ReadOnly) || !target.open(QIODevice::WriteOnly) || target.write(input.readAll()) < 0 ||
        !target.commit()) {
        qWarning() << "training not copied" << target.errorString();
        if (!importedDevice.isEmpty())
            return QString(); // the source is only a copy for the time of the import
        file = QFileInfo(input).absoluteFilePath(); // better than losing it
    }

    if (isNew) {
        QSqlQuery query = prepared(
            m_database,
            QStringLiteral("INSERT INTO trainings (id, file, exports, start, seconds, average_power, average_heart, "
                           "zone_limits, simulated, recordings, modes, device, imported, pulse_control, pauses, plan, "
                           "template, levels_as_shown, ftp, resume) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"),
            {id, file, lines(allExports), training.info.start.toSecsSinceEpoch(), training.info.seconds,
             orNull(training.info.averagePower), orNull(training.info.averageHeart),
             text(context.zoneLimits.isEmpty() ? HeartZones::current().limits() : context.zoneLimits), context.simulated,
             text(context.recordings), text(context.modes),
             importedDevice.isEmpty() ? deviceOf(context.resume) : importedDevice, int(!importedDevice.isEmpty()),
             text(context.pulseControl), text(context.pauses), QStringLiteral("") + context.plan,
             QStringLiteral("") + context.templateId,
             int(importedDevice.isEmpty() && !interrupted), // the app before an update may have written an interrupted one
             context.ftp, QStringLiteral("") + context.resume});
        if (!run(query))
            return QString();
        emit changed();
        if (interrupted)
            emit recovered(id);
        else if (importedDevice.isEmpty())
            emit finished(id); // somebody has just trained
    } else {
        QVariantMap columns{{QStringLiteral("file"), file},
                            {QStringLiteral("exports"), lines(allExports)},
                            {QStringLiteral("seconds"), training.info.seconds},
                            {QStringLiteral("average_power"), orNull(training.info.averagePower)},
                            {QStringLiteral("average_heart"), orNull(training.info.averageHeart)}};
        if (resumed) {
            columns[QStringLiteral("recordings")] = text(context.recordings);
            columns[QStringLiteral("modes")] = text(context.modes);
            columns[QStringLiteral("pulse_control")] = text(context.pulseControl);
            columns[QStringLiteral("pauses")] = text(context.pauses);
            columns[QStringLiteral("simulated")] = int(context.simulated);
            columns[QStringLiteral("resume")] = QStringLiteral("") + context.resume;
            columns[QStringLiteral("heart_recovery")] = -1; // it was measured in the middle of the training
            if (!context.plan.isEmpty()) // else the first part may have had one
                columns[QStringLiteral("plan")] = context.plan;
            if (!context.templateId.isEmpty())
                columns[QStringLiteral("template")] = context.templateId;
        }
        set(id, columns);
        if (resumed)
            interrupted ? emit recovered(id) : emit finished(id); // over like any other one
        else if (importedDevice.isEmpty())
            emit extended(id);
    }
    return id;
}

bool TrainingStore::remove(const QString &id, bool withRecording) {
    const TrainingInfo info = this->info(id);
    if (info.id.isEmpty() || info.id == m_context.resumed) // it goes on right now
        return false;
    QStringList recordings;
    if (withRecording) {
        for (const QString &file : info.recordings)
            recordings.append(QDir(RawRecorder::folder()).filePath(file));
        for (const QString &file : qAsConst(recordings))
            if (RawRecorder::isWriting(file))
                return false;
    }

    const QString path = pathOf(id);
    QSqlQuery query = prepared(m_database, QStringLiteral("SELECT exports, imported FROM trainings WHERE id = ?"), {id});
    if (!run(query) || !query.next())
        return false;
    QStringList files = query.value(0).toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts) + recordings;
    const bool imported = query.value(1).toBool(); // the files it came from belong to QZ
    query.finish();
    // The backups QZ wrote in the hours before it was stored
    const QDateTime stored = QFileInfo(path).lastModified();
    for (const QFileInfo &backup : QDir(m_exportFolder).entryInfoList({backupFiles}, QDir::Files))
        if (!imported && !m_exportFolder.isEmpty() && qAbs(backup.lastModified().secsTo(stored)) < 24 * 3600 &&
            Training::read(backup.filePath()).info.id == id)
            files.append(backup.filePath());

    m_database.transaction();
    QSqlQuery note = prepared(m_database, QStringLiteral("INSERT OR IGNORE INTO deleted VALUES (?)"), {id});
    QSqlQuery drop = prepared(m_database, QStringLiteral("DELETE FROM trainings WHERE id = ?"), {id});
    QSqlQuery figures = prepared(m_database, QStringLiteral("DELETE FROM figures WHERE id = ?"), {id});
    if (!run(note) || !run(drop) || !run(figures) || !m_database.commit()) {
        m_database.rollback();
        return false;
    }
    files.append(path);
    for (const QString &file : qAsConst(files))
        if (QFile::exists(file) && !QFile::remove(file))
            qWarning() << "file of a deleted training is still there" << file;
    emit changed();
    return true;
}

// The training is in one of the files that QZ wrote after it began: the two backups it replaces in turn every minute,
// or an export nobody told the store about
void TrainingStore::findInterrupted() {
    m_interrupted = Interrupted();
    QSqlQuery query = prepared(m_database, QStringLiteral("SELECT * FROM running WHERE begin <> ? ORDER BY begin"), {m_begin});
    QList<Interrupted> all;
    run(query);
    while (query.next()) {
        Interrupted one;
        one.begin = query.value(0).toLongLong();
        one.context.simulated = query.value(1).toBool();
        one.context.zoneLimits = numbers(query.value(2));
        one.context.recordings = list(query.value(3));
        one.context.modes = list(query.value(4));
        one.context.pulseControl = list(query.value(5));
        one.context.pauses = list(query.value(6));
        one.context.plan = query.value(7).toString();
        one.context.templateId = query.value(8).toString();
        one.context.ftp = query.value(9).toInt();
        one.context.resume = query.value(QStringLiteral("resume")).toString();
        one.context.resumed = query.value(QStringLiteral("resumed")).toString();
        all.append(one);
    }
    query.finish();

    QFileInfoList written;
    if (!all.isEmpty() && !m_exportFolder.isEmpty()) {
        written = QDir(m_exportFolder).entryInfoList({backupFiles}, QDir::Files) +
                  QDir(m_exportFolder + QStringLiteral("/fit")).entryInfoList({QStringLiteral("*.fit")}, QDir::Files);
    }
    for (int i = 0; i < all.size(); i++) {
        Interrupted &one = all[i];
        const qint64 next = i + 1 < all.size() ? all.at(i + 1).begin : m_opened;
        for (const QFileInfo &file : qAsConst(written)) {
            const qint64 modified = file.lastModified().toMSecsSinceEpoch();
            if (modified < one.begin || modified >= next)
                continue;
            const Training training = Training::read(file.filePath());
            if (!pedaled(training) || isDeleted(training.info.id))
                continue;
            const TrainingInfo stored = info(training.info.id);
            if (!stored.id.isEmpty() && (stored.id != one.context.resumed || training.info.seconds <= stored.seconds))
                continue;
            if (training.info.id == one.info.id && training.info.seconds <= one.info.seconds) {
                one.files.append(file.filePath());
            } else if (training.info.seconds > one.info.seconds) {
                if (training.info.id != one.info.id)
                    one.files.clear();
                one.files.prepend(file.filePath());
                one.info = training.info;
            }
        }
        if (!one.files.isEmpty()) {
            for (QStringList *noted : {&one.context.pauses, &one.context.modes, &one.context.pulseControl})
                cut(*noted, one.info.seconds);
            one.info.simulated = one.context.simulated;
            one.info.pauses = pausesOf(one.context.pauses);
            one.info.resume = one.context.resume;
            m_interrupted = one;
            break;
        }
        QSqlQuery nothingLeft = prepared(m_database, QStringLiteral("DELETE FROM running WHERE begin = ?"), {one.begin});
        run(nothingLeft);
    }
    emit recoverableChanged();
}

QVariantMap TrainingStore::recoverable() const {
    if (m_interrupted.files.isEmpty())
        return {};
    return {{QStringLiteral("title"), m_interrupted.info.title()},
            {QStringLiteral("seconds"), m_interrupted.info.seconds},
            {QStringLiteral("simulated"), m_interrupted.context.simulated}};
}

QString TrainingStore::recover() {
    if (m_interrupted.files.isEmpty())
        return QString();
    const QString &longest = m_interrupted.files.constFirst();
    const QString id = add(Training::read(longest), longest, m_interrupted.files, m_interrupted.context, QString(), true);
    if (!id.isEmpty()) // else still offered
        discardRecoverable();
    return id;
}

void TrainingStore::discardRecoverable() {
    QSqlQuery query = prepared(m_database, QStringLiteral("DELETE FROM running WHERE begin = ?"), {m_interrupted.begin});
    run(query);
    findInterrupted();
}
