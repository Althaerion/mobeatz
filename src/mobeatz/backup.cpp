#include "backup.h"

#include "backupfile.h"
#include "bodydata.h"
#include "bodysync.h"
#include "jniexception.h"
#include "qzsettings.h"
#include "rawrecorder.h"
#include "rawrecording.h"
#include "simulatedbike.h"
#include "workthread.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#ifdef Q_OS_ANDROID
#include <QtAndroid>
#endif

namespace {

#ifdef Q_OS_ANDROID
const char *dialogs = "org/cagnulen/qdomyoszwift/BackupDialog";
#endif

const QString own = QStringLiteral("mobeatz/");
const QString kept = QStringLiteral("mobeatz/kept/"); // values of QZ, see AppFunctions
const QString neverSet = QStringLiteral("@never-set");
const QString simulating = QStringLiteral("mobeatz/simulating");
const QString unfinished = QStringLiteral(".neu"); // behind the name of a file that is being restored
const QString savedKey = QStringLiteral("mobeatz/backup_saved");     // ids of the trainings, with commas
const QString pendingKey = QStringLiteral("mobeatz/backup_pending"); // settings for the next start, JSON

const QString notReadable = QStringLiteral("Mobeatz kann die Datei nicht lesen. Versuche es noch einmal.");
const QString foreign = QStringLiteral("Das ist keine Datensicherung von Mobeatz. Wähle eine Datei mit der Endung „.mobeatz“.");
const QString newer = QStringLiteral("Diese Datensicherung stammt aus einer neueren Version von Mobeatz. Aktualisiere zuerst die App.");
const QString damaged = QStringLiteral("Die Datei ist unvollständig oder beschädigt. Hier wurde nichts verändert.");
const QString notRestored = QStringLiteral("Es wurde nichts wiederhergestellt: Mobeatz konnte nicht alles schreiben. "
                                           "Ist noch genug Speicher frei?");
const QString notSaved = QStringLiteral("Es wurde nicht gesichert: ");

QString reason(BackupReader::Result result) {
    return result == BackupReader::Foreign ? foreign : result == BackupReader::Newer ? newer : damaged;
}

/** Stops copying from or to a cloud, which may take long. */
void cancelTransfer(bool canceled) {
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>(dialogs, "setCanceled", "(Z)V", jboolean(canceled));
    clearException();
#else
    Q_UNUSED(canceled)
#endif
}

/** A database for one job, closed at its end. */
class Connection {
  public:
    Connection(const QString &file, const QString &options = QString())
        : m_name(QUuid::createUuid().toString()), database(QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_name)) {
        database.setDatabaseName(file);
        database.setConnectOptions(options);
        database.open();
    }
    ~Connection() {
        database = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_name);
    }

  private:
    const QString m_name;

  public:
    QSqlDatabase database;
};

QString cacheFolder() {
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(folder);
    return folder;
}

QStringList names(const QVariant &text) { return text.toString().split(QLatin1Char(','), Qt::SkipEmptyParts); }

// ---- settings

const QVariantMap &defaults() {
    static const QVariantMap all = QZSettings::defaults();
    return all;
}

bool looksLikeAccount(const QString &key) {
    if (QZSettings::isSensitiveSettingKey(key))
        return true;
    for (const char *word : {"passw", "secret", "oauth", "mail", "nickname", "expires", "athlete", "user_id", "api_key", "login"})
        if (key.contains(QLatin1String(word), Qt::CaseInsensitive))
            return true;
    return false;
}

/** Settings of QZ with a text that say something about the devices or the display and nothing about an account. */
bool isKnownText(const QString &key) {
    for (const char *prefix : {"tile_preset_", "shortcut_", "ui_", "android_live_update_", "gear_"})
        if (key.startsWith(QLatin1String(prefix)))
            return true;
    for (const char *suffix : {"_lastdevice_name", "_lastdevice_address", "_sensor_name", "_sensor_address", "_serialport"})
        if (key.endsWith(QLatin1String(suffix)))
            return true;
    static const QStringList others{
        QZSettings::bluetooth_lastdevice_name, QZSettings::bluetooth_lastdevice_address,
        QZSettings::ftms_accessory_address, QZSettings::ftms_accessory_name, QZSettings::elite_rizer_address,
        QZSettings::elite_rizer_name, QZSettings::elite_sterzo_smart_address, QZSettings::elite_sterzo_smart_name,
        QZSettings::app_language, QZSettings::heart_rate_belt_name, QZSettings::filter_device, QZSettings::sex,
        QZSettings::peloton_difficulty, QZSettings::peloton_cadence_metric, QZSettings::peloton_heartrate_metric,
        QZSettings::peloton_date, QZSettings::peloton_date_format, QZSettings::treadmill_pid_heart_zone,
        QZSettings::treadmill_pid_heart_control, QZSettings::pace_default, QZSettings::echelon_watttable,
        QZSettings::strava_suffix, QZSettings::strava_upload_mode, QZSettings::intervalsicu_suffix,
        QZSettings::fitmetria_fanfit_mode, QZSettings::maps_type, QZSettings::domyos_bike_500_profile_v1,
        QZSettings::ftms_rower, QZSettings::ftms_elliptical, QZSettings::ftms_bike, QZSettings::ftms_treadmill,
        QZSettings::csafe_rower, QZSettings::csafe_elliptical_port, QZSettings::proformtdf4ip,
        QZSettings::nordictrack_2950_ip, QZSettings::proformtreadmillip, QZSettings::tdf_10_ip, QZSettings::proformtdf1ip,
        QZSettings::proform_elliptical_ip, QZSettings::proform_rower_ip, QZSettings::ergDataPoints,
        QZSettings::treadmillDataPoints, QZSettings::inclinationResistancePoints, QZSettings::console_type_hint_dismissed};
    return others.contains(key);
}

QString qzKey(const QString &key) { return key.startsWith(kept) ? key.mid(kept.size()) : key; }

/** The value in the type of the setting, the file of the settings holds only texts. Null if it does not fit. */
QJsonValue checked(const QString &key, const QVariant &value) {
    if (!Backup::isAllowed(key))
        return QJsonValue();
    const QVariant standard = defaults().value(qzKey(key));
    if (!standard.isValid() || (key.startsWith(kept) && value.toString() == neverSet))
        return QJsonValue::fromVariant(value);
    if (standard.userType() == QMetaType::QString)
        return value.canConvert<QString>() ? QJsonValue(value.toString()) : QJsonValue();
    if (standard.userType() == QMetaType::Bool) {
        const QString text = value.toString().toLower();
        const bool on = text == QStringLiteral("true") || text == QStringLiteral("1");
        return on || text == QStringLiteral("false") || text == QStringLiteral("0") ? QJsonValue(on) : QJsonValue();
    }
    bool isNumber = false;
    const double number = value.toDouble(&isNumber);
    return isNumber ? QJsonValue(number) : QJsonValue();
}

QByteArray settingsToSave() {
    const QSettings settings;
    QJsonObject object;
    for (const QString &key : settings.allKeys()) {
        const QJsonValue value = checked(key, settings.value(key));
        if (!value.isNull() && !value.isUndefined())
            object.insert(key, value);
    }
    if (settings.value(simulating).toBool()) // only for now, and the note to undo it is not in the file
        object.insert(QZSettings::fakedevice_elliptical, false);
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

// ---- writing

/** Where everything is, noted before the thread starts. */
struct Sources {
    QString database;
    QString trainings;
    QString plans;
    QString recordings;
    QByteArray settings;
};

struct Saved {
    QString error;
    QStringList ids; // of the trainings that count
    int trainings = 0;
    int missing = 0;
    int missingPlans = 0; // cannot be read
    int missingRecordings = 0;
};

enum Copied { Whole, Unreadable, Failed };

Copied addFile(BackupWriter &writer, const QString &name, const QString &path, const std::atomic_bool &canceled) {
    QFile file(path);
    if (!BackupFile::isSafe(name) || !file.open(QIODevice::ReadOnly))
        return Unreadable;
    if (!writer.entry(name))
        return Failed;
    for (QByteArray part = file.read(BackupFile::blockSize); !part.isEmpty(); part = file.read(BackupFile::blockSize))
        if (canceled || !writer.block(part))
            return Failed;
    return file.error() == QFile::NoError ? Whole : Failed;
}

Saved writeBackup(const QString &target, const Sources &sources, const std::atomic_bool &canceled) {
    Saved saved;
    const QString failed = notSaved + QStringLiteral("Mobeatz konnte nicht alles lesen und schreiben. Ist noch genug Speicher frei?");
    const QTemporaryDir folder(cacheFolder() + QStringLiteral("/sicherung-XXXXXX"));
    const QString copy = folder.filePath(BackupFile::database);
    QList<QPair<QString, QString>> files; // id and path as in the copy, the app may go on writing
    {
        const Connection original(sources.database, QStringLiteral("QSQLITE_OPEN_READONLY"));
        QSqlQuery query(original.database);
        if (!query.exec(QStringLiteral("VACUUM INTO '%1'").arg(QString(copy).replace(QLatin1Char('\''), QStringLiteral("''"))))) {
            qWarning() << "training database not copied" << query.lastError().text();
            saved.error = notSaved + QStringLiteral("Die Trainings lassen sich gerade nicht lesen. Versuche es noch einmal.");
            return saved;
        }
    }
    {
        const Connection snapshot(copy, QStringLiteral("QSQLITE_OPEN_READONLY"));
        QSqlQuery query(QStringLiteral("SELECT id, file, simulated FROM trainings ORDER BY start"), snapshot.database);
        while (query.next()) {
            files.append({query.value(0).toString(), QDir(sources.trainings).absoluteFilePath(query.value(1).toString())});
            if (!query.value(2).toBool())
                saved.ids.append(files.constLast().first);
        }
    }
    saved.trainings = files.size();

    QFile file(target);
    BackupWriter writer(&file);
    const QJsonObject about{{QStringLiteral("created"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    bool fine = file.open(QIODevice::WriteOnly) && writer.begin() && writer.entry(BackupFile::about) &&
                writer.block(QJsonDocument(about).toJson(QJsonDocument::Compact)) &&
                addFile(writer, BackupFile::database, copy, canceled) == Whole && writer.entry(BackupFile::settings);
    for (int i = 0; fine && i < sources.settings.size(); i += BackupFile::blockSize)
        fine = writer.block(sources.settings.mid(i, BackupFile::blockSize));
    for (int i = 0; fine && i < files.size(); i++) {
        const Copied copied = addFile(writer, BackupFile::trainings + files.at(i).first + QStringLiteral(".fit"), files.at(i).second, canceled);
        saved.missing += copied == Unreadable;
        fine = copied != Failed;
    }
    const auto addFolder = [&](const QString &folder, const QString &path, const QString &suffix, int &missing) {
        if (path.isEmpty())
            return;
        for (const QString &name : QDir(path).entryList({QLatin1Char('*') + suffix}, QDir::Files))
            if (fine) {
                const Copied copied = addFile(writer, folder + name, QDir(path).filePath(name), canceled);
                missing += copied == Unreadable;
                fine = copied != Failed;
            }
    };
    addFolder(BackupFile::plans, sources.plans, QStringLiteral(".xml"), saved.missingPlans);
    addFolder(BackupFile::recordings, sources.recordings, RawRecording::fileSuffix, saved.missingRecordings);
    fine = fine && writer.finish() && file.flush();
    file.close();
    if (!fine || file.error() != QFile::NoError)
        saved.error = failed;
    return saved;
}

/**
 * Opens a new file for the name, another name if that is taken by a file that cannot be opened: after a reinstallation
 * the files of the installation before stay in the folder, but do not belong to the app. reuse: a file that is there and
 * can be read is the one, then out stays closed. Returns the name, empty if nothing can be written. out itself is called
 * unfinished until all of it is there: when the app dies before, nothing looks like a whole file.
 */
QString place(const QString &folder, const QString &name, bool reuse, QFile &out) {
    const int dot = name.lastIndexOf(QLatin1Char('.')); // every name has one, BackupFile::isSafe()
    for (int i = 0; i < 20; i++) {
        const QString candidate = i == 0 ? name : name.left(dot) + QLatin1Char('-') + QString::number(i) + name.mid(dot);
        const QString path = QDir(folder).filePath(candidate);
        if (reuse && QFile(path).open(QIODevice::ReadOnly))
            return candidate;
        out.setFileName(path);
        if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            continue;
        out.remove(); // the name is free
        out.setFileName(path + unfinished);
        if (out.open(QIODevice::WriteOnly))
            return candidate;
    }
    return QString();
}

} // namespace

struct Backup::Found {
    QString error;
    QDateTime created;
    QList<QVariantMap> trainings; // the rows
    QStringList deleted;          // ids
    QJsonObject settings;

    void read(const QString &path, const std::atomic_bool &canceled);

  private:
    QString readDatabase(const QString &path);
};

struct Backup::Restored {
    QString error;
    QStringList files;                        // written, with their paths
    QHash<QString, qint64> completed;         // paths and sizes before
    QHash<QString, QString> trainings;        // names of the files by id
    QHash<QString, QString> recordings, plans; // the names here by those in the file
    int newRecordings = 0;
    int newPlans = 0;

    void read(const QString &path, const Sources &targets, const QSet<QString> &ids, const QSet<QString> &unwanted,
              const std::atomic_bool &canceled);
    void takeBack() const {
        for (const QString &file : files)
            QFile::remove(file);
        for (auto file = completed.begin(); file != completed.end(); ++file)
            QFile::resize(file.key(), file.value());
    }

  private:
    bool complete(const QString &path, BackupReader &reader, const std::atomic_bool &canceled);
};

// Everything is checked before anything is used
void Backup::Found::read(const QString &path, const std::atomic_bool &canceled) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = notReadable;
        return;
    }
    const QTemporaryDir folder(cacheFolder() + QStringLiteral("/sicherung-XXXXXX"));
    QFile database(folder.filePath(BackupFile::database));
    BackupReader reader(&file);
    QSet<QString> entries;
    QByteArray about, stored;
    if (reader.begin()) {
        while (!canceled && reader.next()) {
            const QString name = reader.name();
            if (!BackupFile::isSafe(name) || entries.contains(name)) {
                error = damaged;
                return;
            }
            entries.insert(name);
            if (name == BackupFile::about) {
                about = reader.all();
            } else if (name == BackupFile::settings) {
                stored = reader.all();
            } else if (name == BackupFile::database) {
                bool written = database.open(QIODevice::WriteOnly);
                for (QByteArray part = reader.block(); !part.isEmpty(); part = reader.block())
                    written = written && database.write(part) == part.size();
                written = written && database.flush();
                database.close();
                if (!written) {
                    error = notRestored;
                    return;
                }
            } else {
                while (!canceled && !reader.block().isEmpty()) {
                }
            }
        }
    }
    if (canceled) {
        error = notReadable;
        return;
    }
    if (reader.result() != BackupReader::Complete)
        error = reason(reader.result());
    else if (!entries.contains(BackupFile::database))
        error = damaged;
    else
        error = readDatabase(database.fileName());
    created = QDateTime::fromString(QJsonDocument::fromJson(about).object()[QStringLiteral("created")].toString(), Qt::ISODate).toLocalTime();
    settings = QJsonDocument::fromJson(stored).object();
}

QString Backup::Found::readDatabase(const QString &path) {
    Connection copy(path);
    QSqlQuery query(copy.database);
    if (!query.exec(QStringLiteral("PRAGMA quick_check")) || !query.next() || query.value(0).toString() != QStringLiteral("ok") ||
        !query.exec(QStringLiteral("PRAGMA user_version")) || !query.next())
        return damaged;
    const int version = query.value(0).toInt();
    query.finish();
    if (version > TrainingStore::schema().size())
        return newer;
    if (version < 1 || !TrainingStore::migrate(copy.database) || !query.exec(QStringLiteral("SELECT * FROM trainings")))
        return damaged;
    while (query.next()) {
        const QSqlRecord record = query.record();
        QVariantMap row;
        for (int i = 0; i < record.count(); i++)
            row.insert(record.fieldName(i), record.value(i));
        // It becomes the name of a file
        if (!QDateTime::fromString(row[QStringLiteral("id")].toString(), QStringLiteral("yyyyMMdd'T'HHmmss'Z'")).isValid())
            return damaged;
        trainings.append(row);
    }
    if (!query.exec(QStringLiteral("SELECT id FROM deleted")))
        return damaged;
    while (query.next())
        deleted.append(query.value(0).toString());
    return QString();
}

/**
 * A recording that is here may be the beginning of the one in the file: it was saved while the training was running. Then
 * the rest is added, half of that is no worse than before. Never the other way round, and no other content is touched.
 * False if writing fails.
 */
bool Backup::Restored::complete(const QString &path, BackupReader &reader, const std::atomic_bool &canceled) {
    QFile here(path), end(path);
    if (!here.open(QIODevice::ReadOnly))
        return true;
    const qint64 size = here.size();
    for (QByteArray part = reader.block(); !canceled && !part.isEmpty(); part = reader.block()) {
        if (!end.isOpen()) {
            const QByteArray known = here.read(part.size());
            if (!part.startsWith(known))
                return true;
            if (known.size() == part.size())
                continue;
            part.remove(0, known.size());
            if (!end.open(QIODevice::Append)) // not a file of this installation
                return true;
            completed.insert(path, size);
        }
        if (end.write(part) != part.size())
            return false;
    }
    return !end.isOpen() || end.flush();
}

void Backup::Restored::read(const QString &path, const Sources &targets, const QSet<QString> &ids, const QSet<QString> &unwanted,
                            const std::atomic_bool &canceled) {
    QFile file(path);
    BackupReader reader(&file);
    bool written = true;
    if (!file.open(QIODevice::ReadOnly) || !reader.begin()) {
        error = notReadable;
        return;
    }
    while (written && !canceled && reader.next()) {
        const QString entry = reader.name(), name = entry.mid(entry.indexOf(QLatin1Char('/')) + 1);
        const bool isTraining = entry.startsWith(BackupFile::trainings), isPlan = entry.startsWith(BackupFile::plans);
        if (!BackupFile::isSafe(entry) || name == entry)
            continue;
        const QString id = name.left(name.lastIndexOf(QLatin1Char('.')));
        if (isTraining ? !ids.contains(id) : !isPlan && unwanted.contains(name))
            continue;
        const QString folder = isTraining ? targets.trainings : isPlan ? targets.plans : targets.recordings;
        if (folder.isEmpty())
            continue; // tests without raw recordings
        QDir().mkpath(folder);
        QFile out;
        const QString placed = place(folder, name, !isTraining, out);
        if (isTraining)
            trainings.insert(id, placed);
        else
            (isPlan ? plans : recordings).insert(name, placed);
        const QString target = QDir(folder).filePath(placed);
        if (!placed.isEmpty() && !out.isOpen()) { // it is here
            if (!isPlan)
                written = complete(target, reader, canceled);
            newRecordings += completed.contains(target);
            continue;
        }
        written = out.isOpen();
        if (written)
            files.append(out.fileName());
        for (QByteArray part = reader.block(); written && !canceled && !part.isEmpty(); part = reader.block())
            written = out.write(part) == part.size();
        written = written && !canceled && out.flush();
        out.close();
        if (written) {
            written = out.rename(target);
            files.last() = out.fileName();
        }
        newPlans += isPlan;
        newRecordings += !isPlan && !isTraining;
    }
    if (!written)
        error = notRestored;
    else if (canceled || reader.result() != BackupReader::Complete)
        error = damaged;
    if (!error.isEmpty())
        takeBack();
}

Backup::Backup(TrainingStore *trainings, PlanStore *plans, QObject *parent)
    : QObject(parent), m_trainings(trainings), m_plans(plans) {
    connect(trainings, &TrainingStore::changed, this, &Backup::unsavedChanged);
    // A saved training that became longer (Fortsetzen) is not saved as it is now
    for (const auto stored : {&TrainingStore::finished, &TrainingStore::extended, &TrainingStore::recovered})
        connect(trainings, stored, this, [this](const QString &id) {
            QStringList saved = savedIds();
            if (saved.removeAll(id) > 0)
                markSaved(saved);
        });
}

Backup::~Backup() {
    m_canceled = true;
    if (m_thread) {
        cancelTransfer(true);
        m_thread->wait();
        cancelTransfer(false);
        delete m_thread;
    }
    if (m_fetched)
        QFile::remove(m_file);
}

// done runs on the thread of this object
void Backup::work(const QString &state, const std::function<void()> &job, const std::function<void()> &done) {
    m_state = state;
    m_saving = state == QStringLiteral("saving");
    m_error.clear();
    m_content.clear();
    m_thread = new WorkThread(job);
    connect(m_thread, &QThread::finished, this, [this, done] {
        m_thread->wait();
        delete m_thread;
        m_thread = nullptr;
        done();
    }, Qt::QueuedConnection);
    emit changed();
    m_thread->start();
}

void Backup::finish(const QString &state, const QVariantMap &content) {
    m_state = state;
    m_content = content;
    emit changed();
}

void Backup::fail(const QString &error) {
    close();
    m_error = error;
    finish(QStringLiteral("failed"));
}

void Backup::close() {
    if (busy())
        return;
    if (m_fetched)
        QFile::remove(m_file);
    m_fetched = false;
    m_file.clear();
    m_found.reset();
    m_error.clear();
    finish(QString());
}

QStringList Backup::savedIds() { return names(QSettings().value(savedKey)); }

void Backup::markSaved(const QStringList &ids) {
    QSettings settings;
    settings.setValue(savedKey, ids.join(QLatin1Char(',')));
    settings.sync();
    emit unsavedChanged();
}

int Backup::unsaved() const {
    if (!m_trainings)
        return 0;
    const QStringList saved = savedIds();
    const QSet<QString> known(saved.begin(), saved.end());
    QSqlQuery query(QStringLiteral("SELECT id FROM trainings WHERE simulated = 0"), m_trainings->m_database);
    int count = 0;
    while (query.next())
        count += !known.contains(query.value(0).toString());
    return count;
}

void Backup::save(const QString &file, const Delivery &deliver, const std::function<void()> &discard) {
    if (busy() || !m_trainings || !m_plans)
        return;
    close();
    const Sources sources{m_trainings->m_database.databaseName(), m_trainings->m_folder, m_plans->folder(),
                          RawRecorder::folder(), settingsToSave()};
    const auto saved = QSharedPointer<Saved>::create();
    work(QStringLiteral("saving"), [this, file, deliver, discard, sources, saved] {
        *saved = writeBackup(file, sources, m_canceled);
        const bool delivers = saved->error.isEmpty() && !m_canceled;
        if (!delivers && discard)
            discard();
        if (saved->error.isEmpty() && deliver && (!delivers || !deliver(file)))
            saved->error = notSaved + QStringLiteral("An diesem Ort ließ sich die Datei nicht vollständig schreiben. "
                                                     "Versuche es noch einmal oder wähle einen anderen Ort.");
        if (deliver || !saved->error.isEmpty())
            QFile::remove(file);
    }, [this, saved] {
        if (!saved->error.isEmpty()) {
            fail(saved->error);
            return;
        }
        markSaved(saved->ids);
        finish(QStringLiteral("saved"), {{QStringLiteral("trainings"), saved->trainings}, {QStringLiteral("missing"), saved->missing},
                                         {QStringLiteral("missingPlans"), saved->missingPlans},
                                         {QStringLiteral("missingRecordings"), saved->missingRecordings}});
    });
}

void Backup::open(const QString &file, const Delivery &fetch) {
    if (busy() || !m_trainings || !m_plans)
        return;
    close();
    m_file = file;
    m_fetched = bool(fetch);
    const auto found = QSharedPointer<Found>::create();
    work(QStringLiteral("checking"), [this, file, fetch, found] {
        if (fetch && !fetch(file))
            found->error = notReadable;
        else
            found->read(file, m_canceled);
    }, [this, found] {
        if (!found->error.isEmpty()) {
            fail(found->error);
            return;
        }
        m_found = found;
        describe();
    });
}

void Backup::describe() {
    int added = 0, deleted = 0;
    for (const QVariantMap &row : qAsConst(m_found->trainings)) {
        const QString id = row[QStringLiteral("id")].toString();
        if (m_trainings->info(id).id.isEmpty())
            (m_trainings->isDeleted(id) ? deleted : added)++;
    }
    finish(QStringLiteral("ready"), {{QStringLiteral("created"), m_found->created},
                                     {QStringLiteral("trainings"), m_found->trainings.size()},
                                     {QStringLiteral("added"), added},
                                     {QStringLiteral("deleted"), deleted},
                                     {QStringLiteral("hasSettings"), !m_found->settings.isEmpty()}});
}

void Backup::restore(bool settings, bool deleted) {
    if (busy() || !m_found || !m_trainings || !m_plans)
        return;
    QSet<QString> ids, unwanted; // unwanted: recordings that only deleted trainings have
    QStringList needed;
    for (const QVariantMap &row : qAsConst(m_found->trainings)) {
        const QString id = row[QStringLiteral("id")].toString();
        const QStringList recordings = names(row[QStringLiteral("recordings")]);
        if (!deleted && m_trainings->isDeleted(id)) {
            unwanted += QSet<QString>(recordings.begin(), recordings.end());
            continue;
        }
        needed += recordings;
        if (m_trainings->info(id).id.isEmpty())
            ids.insert(id);
    }
    unwanted -= QSet<QString>(needed.begin(), needed.end());
    const Sources targets{QString(), m_trainings->m_folder + QStringLiteral("/Trainings"), m_plans->folder(), RawRecorder::folder(), {}};
    const auto restored = QSharedPointer<Restored>::create();
    const QString file = m_file;
    work(QStringLiteral("restoring"), [this, file, targets, ids, unwanted, restored] {
        restored->read(file, targets, ids, unwanted, m_canceled);
    }, [this, settings, deleted, restored] {
        if (!restored->error.isEmpty()) {
            fail(restored->error);
            return;
        }
        int added = 0;
        if (!insert(*restored, deleted, &added)) {
            restored->takeBack();
            fail(notRestored);
            return;
        }
        const bool withSettings = settings && !m_found->settings.isEmpty();
        if (withSettings) {
            QSettings now;
            now.setValue(pendingKey, QString::fromUtf8(QJsonDocument(m_found->settings).toJson(QJsonDocument::Compact)));
            now.sync();
        }
        QStringList saved = savedIds(); // what is in this file is saved too
        for (const QVariantMap &row : qAsConst(m_found->trainings)) {
            const QString id = row[QStringLiteral("id")].toString();
            if (!row[QStringLiteral("simulated")].toBool() && !saved.contains(id))
                saved.append(id);
        }
        markSaved(saved);
        close();
        if (restored->newPlans > 0)
            m_plans->refresh();
        if (added > 0)
            emit m_trainings->changed();
        finish(QStringLiteral("restored"), {{QStringLiteral("added"), added},
                                            {QStringLiteral("plans"), restored->newPlans},
                                            {QStringLiteral("recordings"), restored->newRecordings},
                                            {QStringLiteral("settings"), withSettings}});
    });
}

// All rows or none. Only values are taken over, never a path
bool Backup::insert(const Restored &restored, bool deleted, int *added) {
    QSqlDatabase &database = m_trainings->m_database;
    const QSqlRecord columns = database.record(QStringLiteral("trainings"));
    if (columns.isEmpty() || !database.transaction())
        return false;
    QStringList fields, marks;
    for (int i = 0; i < columns.count(); i++) {
        fields.append(columns.fieldName(i));
        marks.append(QStringLiteral("?"));
    }
    const auto run = [](QSqlQuery &query) {
        if (query.exec())
            return true;
        qWarning() << "training not restored" << query.lastError().text();
        return false;
    };
    bool fine = true;
    for (const QVariantMap &found : qAsConst(m_found->trainings)) {
        QVariantMap row = found;
        const QString id = row[QStringLiteral("id")].toString();
        if (!fine || !m_trainings->info(id).id.isEmpty() || (!deleted && m_trainings->isDeleted(id)))
            continue;
        QStringList recordings;
        for (const QString &name : names(row[QStringLiteral("recordings")]))
            if (BackupFile::isSafe(BackupFile::recordings + name))
                recordings.append(restored.recordings.value(name, name));
        const QString plan = row[QStringLiteral("plan")].toString(), suffix = QStringLiteral(".xml");
        const QString placedPlan = restored.plans.value(plan + suffix);
        row[QStringLiteral("file")] = QString(BackupFile::trainings + restored.trainings.value(id, id + QStringLiteral(".fit")));
        row[QStringLiteral("exports")] = QStringLiteral("");
        row[QStringLiteral("recordings")] = QString(QStringLiteral("") + recordings.join(QLatin1Char(',')));
        if (!placedPlan.isEmpty())
            row[QStringLiteral("plan")] = placedPlan.left(placedPlan.size() - suffix.size());

        QSqlQuery query(database);
        query.prepare(QStringLiteral("INSERT INTO trainings (%1) VALUES (%2)").arg(fields.join(QLatin1Char(',')), marks.join(QLatin1Char(','))));
        for (const QString &field : qAsConst(fields))
            query.addBindValue(row.value(field));
        fine = run(query);
        m_trainings->allowAgain(id);
        (*added)++;
    }
    for (const QString &id : qAsConst(m_found->deleted)) {
        if (!fine || !m_trainings->info(id).id.isEmpty())
            continue;
        QSqlQuery query(database);
        query.prepare(QStringLiteral("INSERT OR IGNORE INTO deleted VALUES (?)"));
        query.addBindValue(id);
        fine = run(query);
    }
    if (fine && database.commit())
        return true;
    database.rollback();
    return false;
}

bool Backup::isAllowed(const QString &key) {
    if (looksLikeAccount(key))
        return false;
    if (key.startsWith(own) && !key.startsWith(kept)) // not what only this phone knows
        return key != simulating && key != SimulatedBike::key && key != QStringLiteral("mobeatz/weight_asked") &&
               !key.startsWith(QStringLiteral("mobeatz/backup_")) &&
               !key.startsWith(QStringLiteral("mobeatz/health_connect_"));
    const QVariant standard = defaults().value(qzKey(key));
    return standard.isValid() && (standard.userType() != QMetaType::QString || isKnownText(qzKey(key)));
}

void Backup::applySettings() {
    QSettings settings;
    if (!settings.contains(pendingKey))
        return;
    const QJsonObject pending = QJsonDocument::fromJson(settings.value(pendingKey).toString().toUtf8()).object();
    settings.remove(pendingKey); // first: whatever happens, only once
    settings.remove(QStringLiteral("mobeatz/kept")); // both belong together
    settings.remove(QStringLiteral("mobeatz/functions"));
    if (pending.contains(QStringLiteral("mobeatz/view_order"))) { // there since the page or a view was opened once
        // "poster-2" of today and of the backup are two different views, see ViewOrder.qml
        settings.remove(QStringLiteral("mobeatz/hidden_views"));
        settings.remove(QStringLiteral("mobeatz/fields"));
    }
    for (const QString &key : {QZSettings::weight, QZSettings::height, QZSettings::ftp})
        if (pending.contains(key)) {
            BodyData::forgetTimes(key); // it comes with its own, or without any
            BodySync::forget(key);
        }
    for (auto entry = pending.begin(); entry != pending.end(); ++entry) {
        const QJsonValue value = checked(entry.key(), entry.value().toVariant());
        if (!value.isNull() && !value.isUndefined())
            settings.setValue(entry.key(), value.toVariant());
    }
    settings.sync();
}

#ifdef Q_OS_ANDROID
namespace {
constexpr int targetRequest = 4202, sourceRequest = 4203; // apart from TrainingImport and CustomQtActivity

bool transfer(const char *method, const QAndroidJniObject &data, const QString &file) {
    const jboolean done = QAndroidJniObject::callStaticMethod<jboolean>(
        dialogs, method, "(Landroid/content/Context;Landroid/content/Intent;Ljava/lang/String;)Z",
        QtAndroid::androidContext().object(), data.object(), QAndroidJniObject::fromString(file).object<jstring>());
    clearException();
    return done;
}

void discard(const QAndroidJniObject &data) {
    QAndroidJniObject::callStaticMethod<void>(dialogs, "discard", "(Landroid/content/Context;Landroid/content/Intent;)V",
                                              QtAndroid::androidContext().object(), data.object());
    clearException();
}
} // namespace

void Backup::pickTarget() {
    if (busy())
        return;
    const QString name = QStringLiteral("Mobeatz-") + QDate::currentDate().toString(Qt::ISODate) + QStringLiteral(".mobeatz");
    const QAndroidJniObject intent = QAndroidJniObject::callStaticObjectMethod(
        dialogs, "target", "(Ljava/lang/String;)Landroid/content/Intent;", QAndroidJniObject::fromString(name).object<jstring>());
    clearException();
    if (intent.isValid())
        QtAndroid::startActivity(intent, targetRequest, this);
    clearException();
}

void Backup::pickSource() {
    if (busy())
        return;
    const QAndroidJniObject intent = QAndroidJniObject::callStaticObjectMethod(dialogs, "source", "()Landroid/content/Intent;");
    clearException();
    if (intent.isValid())
        QtAndroid::startActivity(intent, sourceRequest, this);
    clearException();
}

// Called on the thread of Android
void Backup::handleActivityResult(int request, int result, const QAndroidJniObject &data) {
    constexpr int ok = -1;
    if ((request != targetRequest && request != sourceRequest) || result != ok || !data.isValid())
        return;
    QMetaObject::invokeMethod(this, [this, request, data] {
        if (request == targetRequest)
            save(cacheFolder() + QStringLiteral("/sichern.mobeatz"), [data](const QString &file) { return transfer("write", data, file); },
                 [data] { discard(data); });
        else
            open(cacheFolder() + QStringLiteral("/wiederherstellen.mobeatz"), [data](const QString &file) { return transfer("read", data, file); });
    });
}
#else
void Backup::pickTarget() {}
void Backup::pickSource() {}
#endif
