#include "Tools/testsettings.h"
#include "backup.h"
#include "backupfile.h"
#include "healthconnect.h"
#include "qzsettings.h"
#include "rawrecorder.h"
#include "testhealthconnect.h"
#include "trainingfiles.h"

#include <QBuffer>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTest>
#include <atomic>
#include <cmath>
#include <csignal>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace {

const QDateTime evening(QDate(2026, 11, 10), QTime(18, 30));

QByteArray bytes(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void write(const QString &path, const QByteArray &data) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
}

/** A file that comes only as fast as it is read, so that a test can look in between. */
class Pipe {
  public:
    explicit Pipe(const QString &path) {
        std::signal(SIGPIPE, SIG_IGN);
        QFile::remove(path);
        EXPECT_EQ(0, mkfifo(QFile::encodeName(path).constData(), 0600));
        m_path = QFile::encodeName(path);
    }
    /** Waits until somebody opens it to read. Returns how much was taken. */
    qint64 feed(const QByteArray &data) {
        if (m_file < 0)
            m_file = ::open(m_path.constData(), O_WRONLY);
        qint64 done = 0;
        while (done < data.size()) {
            const ssize_t now = ::write(m_file, data.constData() + done, size_t(data.size() - done));
            if (now <= 0)
                break;
            done += now;
        }
        return done;
    }
    void end() {
        if (m_file >= 0)
            ::close(m_file);
        m_file = -1;
    }
    ~Pipe() { end(); }

  private:
    QByteArray m_path;
    int m_file = -1;
};

/** One phone with its folders. */
struct Phone {
    QTemporaryDir folder;
    std::unique_ptr<TrainingStore> store;
    std::unique_ptr<PlanStore> plans;
    std::unique_ptr<Backup> backup;

    Phone() {
        QDir(folder.path()).mkpath("Rohdaten");
        store = std::make_unique<TrainingStore>(folder.path());
        plans = std::make_unique<PlanStore>(folder.filePath("Vorgaben"));
        backup = std::make_unique<Backup>(store.get(), plans.get());
        use();
    }
    /** The folder of the raw recordings is the same for the whole app. */
    void use() { RawRecorder::setFolder(folder.filePath("Rohdaten")); }

    QString wait() {
        EXPECT_TRUE(QTest::qWaitFor([this] { return !backup->busy(); }, 20000));
        return backup->state();
    }
    void save(const QString &file) {
        use();
        backup->save(file);
        ASSERT_EQ("saved", wait().toStdString()) << backup->error().toStdString();
    }
    QString open(const QString &file) {
        use();
        backup->open(file);
        return wait();
    }
    void restore(const QString &file, bool settings = false, bool deleted = false) {
        ASSERT_EQ("ready", open(file).toStdString()) << backup->error().toStdString();
        backup->restore(settings, deleted);
        ASSERT_EQ("restored", wait().toStdString()) << backup->error().toStdString();
    }
    int number(const char *key) const { return backup->content().value(QLatin1String(key), -1).toInt(); }

    /** Every file and every row, to see that nothing has changed. */
    QMap<QString, QByteArray> everything() const {
        QMap<QString, QByteArray> all;
        for (const char *name : {"Trainings", "Vorgaben", "Rohdaten"})
            for (const QFileInfo &file : QDir(folder.filePath(name)).entryInfoList(QDir::Files))
                all[QLatin1String(name) + '/' + file.fileName()] = bytes(file.filePath());
        for (const TrainingInfo &info : store->all())
            all[info.id] = QString("%1|%2|%3|%4|%5|%6|%7|%8|%9")
                               .arg(info.name, info.kind, info.tags.join(','), info.note, info.transferState,
                                    info.recordings.join(','), info.plan)
                               .arg(info.powerFactor)
                               .arg(info.excluded)
                               .toUtf8();
        return all;
    }
    QVariantList group() const {
        return {QVariantMap{{"times", 1},
                            {"sections", QVariantList{QVariantMap{{"seconds", 300}, {"kind", "zone"}, {"value", 2}}}}}};
    }
};

class MobeatzBackupTest : public testing::Test {
  protected:
    TestSettings settings{QStringLiteral("QZTests"), QStringLiteral("MobeatzBackup")};
    QTemporaryDir files;
    QString file;

    void SetUp() override {
        settings.qsettings.clear();
        settings.activate();
        file = files.filePath("sicherung.mobeatz");
    }
    void TearDown() override { RawRecorder::setFolder(QString()); }

    /** A training with everything a person can enter, a plan and a raw recording. */
    static QString fill(Phone &phone, const QDateTime &start = evening) {
        const QString id = storeTraining(*phone.store, start, 600, [](int s) { return TrainingSecond{100.0 + s % 50, 130, 60, 8}; });
        write(phone.folder.filePath("Rohdaten/" + id + ".mobraw"), "MOBRAW1\n" + QByteArray(3000000, 'r') + id.toUtf8());
        EXPECT_EQ("", phone.plans->save("", "Meine Runde", phone.group()).toStdString());
        QString plan;
        for (const QVariant &one : phone.plans->plans())
            if (!one.toMap()["builtin"].toBool())
                plan = one.toMap()["id"].toString();
        EXPECT_TRUE(phone.store->edit(id, {{"name", "Abendrunde"}, {"kind", "locker"}, {"tags", "draußen, Müde"}, {"note", "Zeile 1\nZeile 2"}, {"effort", 7}}));
        EXPECT_TRUE(phone.store->correct(id, 0.5, 0.9));
        EXPECT_TRUE(phone.store->exclude(id, true));
        EXPECT_TRUE(phone.store->set(id, {{"transfer_state", "sent"}, {"recordings", id + ".mobraw"}, {"plan", plan}, {"pauses", "20 15"}}));
        return id;
    }
    /** The entries of the file, changed and written again with a right checksum. */
    static void rewrite(const QString &file, const std::function<void(QList<QPair<QString, QByteArray>> &)> &change) {
        QList<QPair<QString, QByteArray>> entries;
        QFile source(file);
        ASSERT_TRUE(source.open(QIODevice::ReadOnly));
        BackupReader reader(&source);
        ASSERT_TRUE(reader.begin());
        while (reader.next()) {
            const QString name = reader.name();
            entries.append({name, reader.all()});
        }
        ASSERT_EQ(BackupReader::Complete, reader.result());
        source.close();
        change(entries);
        QFile target(file);
        ASSERT_TRUE(target.open(QIODevice::WriteOnly));
        BackupWriter writer(&target);
        writer.begin();
        for (const auto &entry : entries) {
            writer.entry(entry.first);
            for (int i = 0; i < entry.second.size(); i += BackupFile::blockSize)
                writer.block(entry.second.mid(i, BackupFile::blockSize));
        }
        ASSERT_TRUE(writer.finish());
    }
    /** Changes the database in the file. */
    void sql(const QStringList &statements) {
        rewrite(file, [&](QList<QPair<QString, QByteArray>> &entries) {
            for (auto &entry : entries) {
                if (entry.first != BackupFile::database)
                    continue;
                const QString path = files.filePath("changed.sqlite");
                write(path, entry.second);
                {
                    QSqlDatabase database = QSqlDatabase::addDatabase("QSQLITE", "change");
                    database.setDatabaseName(path);
                    ASSERT_TRUE(database.open());
                    QSqlQuery query(database);
                    for (const QString &statement : statements)
                        ASSERT_TRUE(query.exec(statement)) << statement.toStdString();
                }
                QSqlDatabase::removeDatabase("change");
                entry.second = bytes(path);
            }
        });
    }
    void refused(Phone &phone, const char *reason) {
        const auto before = phone.everything();
        EXPECT_EQ("failed", phone.open(file).toStdString());
        EXPECT_TRUE(phone.backup->error().contains(reason)) << phone.backup->error().toStdString();
        phone.backup->restore(true, true); // there is nothing to restore from
        EXPECT_EQ("failed", phone.wait().toStdString());
        EXPECT_EQ(before, phone.everything());
    }
};

} // namespace

// ---- there and back

TEST_F(MobeatzBackupTest, BringsEverythingToAnEmptyPhone) {
    Phone old, fresh;
    const QString id = fill(old);
    const QString other = storeTraining(*old.store, evening.addDays(1), 700);
    old.store->set(id, {{"heart_recovery", 28}});
    old.save(file);
    EXPECT_EQ(2, old.number("trainings"));
    EXPECT_EQ(0, old.number("missing"));

    ASSERT_EQ("ready", fresh.open(file).toStdString()) << fresh.backup->error().toStdString();
    EXPECT_EQ(2, fresh.number("trainings"));
    EXPECT_EQ(2, fresh.number("added"));
    EXPECT_EQ(QDate::currentDate(), fresh.backup->content()["created"].toDateTime().date());
    QSignalSpy finished(fresh.store.get(), &TrainingStore::finished), changed(fresh.store.get(), &TrainingStore::changed);
    fresh.backup->restore(false, false);
    ASSERT_EQ("restored", fresh.wait().toStdString()) << fresh.backup->error().toStdString();

    EXPECT_EQ(2, fresh.number("added"));
    EXPECT_EQ(1, fresh.number("plans"));
    EXPECT_EQ(1, fresh.number("recordings"));
    EXPECT_EQ(old.everything(), fresh.everything());
    const Training there = old.store->load(id), here = fresh.store->load(id);
    ASSERT_TRUE(here.isValid());
    EXPECT_EQ(there.power, here.power);
    EXPECT_EQ(there.info.zoneLimits, here.info.zoneLimits);
    EXPECT_EQ(7, here.info.effort);
    EXPECT_EQ(1, here.info.pauses.size());
    EXPECT_EQ(28, here.info.heartRecovery);
    EXPECT_TRUE(std::isnan(fresh.store->info(other).heartRecovery));
    EXPECT_EQ(0, finished.size()); // nobody has just trained
    EXPECT_EQ(1, changed.size());
}

TEST_F(MobeatzBackupTest, AddsOnlyWhatIsMissingAndNothingTheSecondTime) {
    Phone old, other;
    const QString both = fill(old);
    const QString only = storeTraining(*old.store, evening.addDays(1));
    old.save(file);
    storeTraining(*other.store, evening, 600);
    other.store->edit(both, {{"name", "Hier umbenannt"}});
    write(other.folder.filePath("Rohdaten/" + both + ".mobraw"), "here");
    const QString own = storeTraining(*other.store, evening.addDays(5));

    other.restore(file);
    EXPECT_EQ(1, other.number("added"));
    EXPECT_EQ(3, other.store->all().size());
    EXPECT_EQ("Hier umbenannt", other.store->info(both).name.toStdString());
    EXPECT_EQ("", other.store->info(both).transferState.toStdString());
    EXPECT_EQ("here", bytes(other.folder.filePath("Rohdaten/" + both + ".mobraw")).toStdString());
    EXPECT_TRUE(other.store->load(only).isValid());
    EXPECT_TRUE(other.store->load(own).isValid());

    const auto before = other.everything();
    other.restore(file);
    EXPECT_EQ(0, other.number("added"));
    EXPECT_EQ(0, other.number("plans"));
    EXPECT_EQ(0, other.number("recordings"));
    EXPECT_EQ(before, other.everything());
}

TEST_F(MobeatzBackupTest, BringsDeletedTrainingsBackOnlyWhenAllowed) {
    Phone phone;
    const QString id = fill(phone);
    phone.save(file);
    ASSERT_TRUE(phone.store->remove(id, true));

    phone.restore(file, false, false);
    EXPECT_EQ(0, phone.number("added"));
    EXPECT_TRUE(phone.store->all().isEmpty());
    EXPECT_FALSE(QFile::exists(phone.folder.filePath("Rohdaten/" + id + ".mobraw"))); // deleted with it

    ASSERT_EQ("ready", phone.open(file).toStdString());
    EXPECT_EQ(1, phone.number("deleted"));
    EXPECT_EQ(0, phone.number("added"));
    phone.backup->restore(false, true);
    ASSERT_EQ("restored", phone.wait().toStdString());
    EXPECT_TRUE(phone.store->load(id).isValid());
    EXPECT_TRUE(QFile::exists(phone.folder.filePath("Rohdaten/" + id + ".mobraw")));
    phone.open(file);
    EXPECT_EQ(0, phone.number("deleted")); // no longer deleted
}

TEST_F(MobeatzBackupTest, RemembersOnANewPhoneWhatWasDeletedOnTheOldOne) {
    Phone old, fresh;
    const QString id = storeTraining(*old.store, evening);
    old.save(files.filePath("before.mobeatz"));
    old.store->remove(id, false);
    old.save(file);
    fresh.restore(file);
    ASSERT_EQ("ready", fresh.open(files.filePath("before.mobeatz")).toStdString());
    EXPECT_EQ(1, fresh.number("deleted"));
}

TEST_F(MobeatzBackupTest, SendsNothingAgainToHealthConnect) {
    AppFunctions().select({"healthConnect"});
    Phone old, fresh;
    const QString id = fill(old);
    old.save(file);
    TestHealthConnect health(fresh.store.get());
    fresh.restore(file);
    health.start();
    QTest::qWait(50);
    EXPECT_EQ("sent", fresh.store->info(id).transferState.toStdString());
    EXPECT_TRUE(health.sent.isEmpty());
    EXPECT_EQ(0, health.openCount());
}

// After a reinstallation the files of the installation before are there, but cannot be opened
TEST_F(MobeatzBackupTest, FindsAnotherNameForAFileItCannotReplace) {
    Phone old, fresh;
    const QString id = fill(old);
    old.save(file);
    const QString plan = old.store->info(id).plan;
    QDir(fresh.folder.path()).mkpath("Trainings/" + id + ".fit");
    QDir(fresh.folder.path()).mkpath("Rohdaten/" + id + ".mobraw");
    QDir(fresh.folder.path()).mkpath("Vorgaben/" + plan + ".xml");

    fresh.restore(file);
    EXPECT_TRUE(fresh.store->load(id).isValid());
    EXPECT_EQ(id + "-1.mobraw", fresh.store->info(id).recordings.value(0));
    EXPECT_TRUE(QFile::exists(fresh.folder.filePath("Rohdaten/" + id + "-1.mobraw")));
    EXPECT_EQ(plan + "-1", fresh.store->info(id).plan);
    EXPECT_EQ("Meine Runde", fresh.plans->plan(plan + "-1").name.toStdString());
    fresh.restore(file);
    EXPECT_EQ(0, fresh.number("recordings"));
    EXPECT_EQ(0, fresh.number("plans"));
}

TEST_F(MobeatzBackupTest, SavesATrainingWithoutItsFileAndSaysSo) {
    Phone old, fresh;
    const QString id = fill(old);
    ASSERT_TRUE(QFile::remove(old.folder.filePath("Trainings/" + id + ".fit")));
    old.save(file);
    EXPECT_EQ(1, old.number("missing"));
    fresh.restore(file);
    EXPECT_EQ("Abendrunde", fresh.store->info(id).name.toStdString());
}

TEST_F(MobeatzBackupTest, ReadsAFileOfAnOlderDatabase) {
    Phone old, fresh;
    const QString id = storeTraining(*old.store, evening);
    old.save(file);
    sql({"DROP TABLE figures", "ALTER TABLE running RENAME TO later",
         "CREATE TABLE running (begin INTEGER PRIMARY KEY, simulated INTEGER NOT NULL, zone_limits TEXT NOT NULL,"
         "recordings TEXT NOT NULL, modes TEXT NOT NULL)", "DROP TABLE later",
         "CREATE TABLE first AS SELECT id, file, exports, start, seconds, average_power, average_heart, name, kind, tags, note,"
         "effort, zone_limits, power_factor, cadence_factor, excluded, simulated, transfer_state, transfer_error, plan,"
         "template, recordings, modes FROM trainings",
         "DROP TABLE trainings", "ALTER TABLE first RENAME TO trainings", "PRAGMA user_version = 1"});
    fresh.restore(file);
    EXPECT_TRUE(fresh.store->load(id).isValid());
    EXPECT_EQ("crosstrainer", fresh.store->info(id).device.toStdString());
    EXPECT_TRUE(std::isnan(fresh.store->info(id).heartRecovery));
}

// When the app dies in between, half a file must not look like a whole one: it would count as "is here" from then on
TEST_F(MobeatzBackupTest, GivesAFileItsNameOnlyWhenItIsWhole) {
    Phone old, fresh;
    const QString id = fill(old);
    old.save(file);
    const QByteArray whole = bytes(file);
    ASSERT_EQ("ready", fresh.open(file).toStdString());
    Pipe pipe(file);
    const QDir recordings(fresh.folder.filePath("Rohdaten"));
    bool begun = false;
    QStringList halfWay;
    std::thread feeder([&] {
        pipe.feed(whole.left(whole.size() - 200000)); // the recording is the last entry
        begun = !recordings.entryList(QDir::Files).isEmpty();
        halfWay = recordings.entryList({"*.mobraw"}, QDir::Files);
        pipe.feed(whole.right(200000));
        pipe.end();
    });
    fresh.backup->restore(false, false);
    EXPECT_EQ("restored", fresh.wait().toStdString()) << fresh.backup->error().toStdString();
    feeder.join();
    EXPECT_TRUE(begun);
    EXPECT_EQ(QStringList(), halfWay);
    EXPECT_EQ(QStringList{id + ".mobraw"}, recordings.entryList(QDir::Files));
    EXPECT_EQ(old.everything(), fresh.everything());
}

TEST_F(MobeatzBackupTest, CompletesARecordingThatWasSavedDuringTheTraining) {
    Phone old, fresh;
    const QString id = fill(old);
    const QString recording = "Rohdaten/" + id + ".mobraw", early = files.filePath("early.mobeatz");
    const QByteArray whole = bytes(old.folder.filePath(recording));
    ASSERT_TRUE(QFile::resize(old.folder.filePath(recording), 1500000));
    old.save(early);
    write(old.folder.filePath(recording), whole);
    old.save(file);

    fresh.restore(early);
    fresh.restore(file);
    EXPECT_EQ(1, fresh.number("recordings"));
    EXPECT_TRUE(whole == bytes(fresh.folder.filePath(recording)));
    fresh.restore(early); // never the other way round
    EXPECT_EQ(0, fresh.number("recordings"));
    EXPECT_TRUE(whole == bytes(fresh.folder.filePath(recording)));
    EXPECT_EQ(1, QDir(fresh.folder.filePath("Rohdaten")).entryList(QDir::Files).size());
}

TEST_F(MobeatzBackupTest, SaysWhichPlansAndRecordingsAreNotInIt) {
    Phone phone;
    fill(phone);
    phone.save(file);
    EXPECT_EQ(0, phone.number("missingPlans"));
    EXPECT_EQ(0, phone.number("missingRecordings"));
    write(phone.folder.filePath("Vorgaben/a:b.xml"), "x"); // a name that no Datensicherung takes
    write(phone.folder.filePath("Rohdaten/a:b.mobraw"), "x");
    write(phone.folder.filePath("Rohdaten/c:d.mobraw"), "x");
    phone.save(file);
    EXPECT_EQ(1, phone.number("missingPlans"));
    EXPECT_EQ(2, phone.number("missingRecordings"));
}

TEST_F(MobeatzBackupTest, DoesNotReadToTheEndWhenTheAppCloses) {
    Phone phone;
    phone.use();
    QBuffer start;
    start.open(QIODevice::WriteOnly);
    BackupWriter writer(&start);
    writer.begin();
    writer.entry("Rohdaten/x.mobraw");
    const int header = start.data().size();
    writer.block(QByteArray(BackupFile::blockSize, 'x'));
    const QByteArray block = start.data().mid(header);
    constexpr int all = 200;
    std::atomic_int taken{0};
    Pipe pipe(file);
    std::thread feeder([&] {
        pipe.feed(start.data().left(header));
        while (taken < all && pipe.feed(block) == block.size())
            taken++;
        pipe.end();
    });
    phone.backup->open(file);
    ASSERT_TRUE(QTest::qWaitFor([&] { return taken > 2; }, 20000));
    phone.backup.reset();
    feeder.join();
    EXPECT_LT(taken, all);
}

// ---- files that are refused

TEST_F(MobeatzBackupTest, RefusesAForeignFile) {
    Phone phone;
    fill(phone);
    write(file, "PK\x03\x04 something else");
    refused(phone, "keine Datensicherung");
    write(file, QByteArray());
    refused(phone, "keine Datensicherung");
    QFile::remove(file);
    refused(phone, "nicht lesen");
}

TEST_F(MobeatzBackupTest, RefusesAFileThatWasCutOffOrDamaged) {
    Phone old, phone;
    fill(old);
    fill(phone, evening.addDays(3));
    old.save(file);
    const QByteArray whole = bytes(file);
    for (const int size : {30, 5000, whole.size() / 2, whole.size() - 40, whole.size() - 1}) {
        write(file, whole.left(size));
        refused(phone, "unvollständig oder beschädigt");
    }
    for (const int place : {25, 60000, whole.size() / 2, whole.size() - 10}) {
        QByteArray changed = whole;
        changed[place] = char(changed.at(place) ^ 0x55);
        write(file, changed);
        refused(phone, "unvollständig oder beschädigt");
    }
}

TEST_F(MobeatzBackupTest, RefusesAFileOfANewerApp) {
    Phone phone;
    storeTraining(*phone.store, evening);
    phone.save(file);
    sql({QString("PRAGMA user_version = %1").arg(TrainingStore::schema().size() + 1)});
    refused(phone, "neueren Version");

    write(file, "MOBEATZ-SICHERUNG 2\nwhatever");
    refused(phone, "neueren Version");
}

TEST_F(MobeatzBackupTest, RefusesNamesThatLeadOutOfTheFolders) {
    Phone old, phone;
    fill(old);
    for (const char *name : {"../böse.fit", "Trainings/../../böse.fit", "/tmp/böse.fit", "Rohdaten/a/b.mobraw", "Vorgaben/..",
                             "Vorgaben/a\\b.xml", "C:/böse.fit", "Anderes/x.fit"}) {
        old.save(file);
        rewrite(file, [&](QList<QPair<QString, QByteArray>> &entries) { entries.append({QString::fromUtf8(name), "x"}); });
        refused(phone, "beschädigt");
    }
    EXPECT_FALSE(QFile::exists("/tmp/böse.fit"));
}

TEST_F(MobeatzBackupTest, TakesNoPathOutOfTheDatabase) {
    Phone old, phone;
    const QString id = fill(old);
    old.save(file);
    sql({"UPDATE trainings SET file = '/etc/hostname', exports = '/tmp/x.fit', recordings = '../mobeatz.sqlite," + id + ".mobraw'"});
    phone.restore(file);
    EXPECT_TRUE(phone.store->load(id).isValid());
    EXPECT_EQ(QStringList{id + ".mobraw"}, phone.store->info(id).recordings);

    sql({"UPDATE trainings SET id = '../../x'"});
    Phone third;
    refused(third, "beschädigt");
}

TEST_F(MobeatzBackupTest, LeavesNothingBehindWhenWritingFails) {
    Phone old, phone;
    fill(old);
    old.save(file);
    ASSERT_EQ("ready", phone.open(file).toStdString());
    ASSERT_TRUE(QDir(phone.folder.filePath("Rohdaten")).removeRecursively());
    write(phone.folder.filePath("Rohdaten"), "a file, no folder");
    phone.backup->restore(true, true);
    EXPECT_EQ("failed", phone.wait().toStdString());
    EXPECT_TRUE(phone.backup->error().contains("Speicher")) << phone.backup->error().toStdString();
    EXPECT_TRUE(phone.everything().isEmpty());
    EXPECT_EQ(0, phone.backup->unsaved());
}

// ---- settings

TEST_F(MobeatzBackupTest, BringsTheSettingsOnlyWhenAsked) {
    Phone old, fresh;
    {
        QSettings now;
        now.setValue(QZSettings::weight, 82.5);
        now.setValue(QZSettings::ftms_elliptical, "Trainer");
        now.setValue(QZSettings::tile_heart_enabled, false);
        now.setValue("mobeatz/age", 41);
        now.setValue("mobeatz/fields/Orbit", QStringList{"power", "heart"});
        now.setValue("mobeatz/kept/strava_upload_mode", "@never-set");
    }
    old.save(file);
    QSettings().clear();
    QSettings().setValue(QZSettings::weight, 60);

    fresh.restore(file);
    Backup::applySettings();
    EXPECT_EQ(60, QSettings().value(QZSettings::weight).toInt());

    ASSERT_EQ("ready", fresh.open(file).toStdString());
    EXPECT_TRUE(fresh.backup->content()["hasSettings"].toBool());
    fresh.backup->restore(true, false);
    ASSERT_EQ("restored", fresh.wait().toStdString());
    EXPECT_TRUE(fresh.backup->content()["settings"].toBool());
    EXPECT_EQ(60, QSettings().value(QZSettings::weight).toInt()); // the app still runs with the old ones
    Backup::applySettings();                                      // the next start
    const QSettings now;
    EXPECT_DOUBLE_EQ(82.5, now.value(QZSettings::weight).toDouble());
    EXPECT_EQ("Trainer", now.value(QZSettings::ftms_elliptical).toString());
    EXPECT_FALSE(now.value(QZSettings::tile_heart_enabled).toBool());
    EXPECT_EQ(41, now.value("mobeatz/age").toInt());
    EXPECT_EQ((QStringList{"power", "heart"}), now.value("mobeatz/fields/Orbit").toStringList());
    EXPECT_EQ("@never-set", now.value("mobeatz/kept/strava_upload_mode").toString());

    QSettings().setValue(QZSettings::weight, 70);
    Backup::applySettings(); // only once
    EXPECT_EQ(70, QSettings().value(QZSettings::weight).toInt());
}

TEST_F(MobeatzBackupTest, HoldsNoAccounts) {
    // By what the name says, not by the list in the code
    const QStringList words{"password", "passwort", "token",   "secret", "username", "nickname", "email",  "mail",
                            "api_key",  "crypto",   "oauth",   "expires", "refresh_", "_code",    "athlete", "first_name",
                            "last_name", "user_id", "host",    "cert",    "deviceid", "login",    "serial_number"};
    const QByteArray secret = "GEHEIM-7f3a";
    QSettings now;
    QStringList accounts;
    const QVariantMap defaults = QZSettings::defaults();
    ASSERT_GT(defaults.size(), 1000);
    for (const QString &key : defaults.keys() + QStringList{"code", "unknown_new_key"}) {
        for (const QString &prefix : {QString(), QStringLiteral("mobeatz/kept/")}) {
            now.setValue(prefix + key, QString::fromLatin1(secret + key.toLatin1()));
            for (const QString &word : words)
                if (key.contains(word, Qt::CaseInsensitive) || key == "code" || key == "unknown_new_key")
                    accounts.append(prefix + key);
        }
    }
    now.setValue("mobeatz/voice_token", "GEHEIM-7f3a");
    accounts.append("mobeatz/voice_token");
    accounts.removeDuplicates();
    EXPECT_GT(accounts.size(), 60);
    for (const QString &key : qAsConst(accounts))
        EXPECT_FALSE(Backup::isAllowed(key)) << key.toStdString();
    EXPECT_TRUE(Backup::isAllowed(QZSettings::weight));
    EXPECT_TRUE(Backup::isAllowed(QZSettings::hrm_lastdevice_address)); // the trainer and the belt are allowed

    Phone phone;
    phone.save(file);
    const QByteArray whole = bytes(file);
    for (const QString &key : qAsConst(accounts)) {
        const QByteArray plain = key.section('/', -1).toLatin1();
        EXPECT_FALSE(whole.contains(secret + plain)) << plain.toStdString();
        EXPECT_FALSE(whole.contains('"' + key.toLatin1() + '"')) << key.toStdString();
    }
}

TEST_F(MobeatzBackupTest, TakesNoAccountOutOfAFile) {
    Phone old, fresh;
    old.save(file);
    rewrite(file, [](QList<QPair<QString, QByteArray>> &entries) {
        for (auto &entry : entries)
            if (entry.first == BackupFile::settings)
                entry.second = R"({"peloton_password":"x","mobeatz/simulating":true,"weight":81,"height":"abc"})";
    });
    fresh.restore(file, true);
    Backup::applySettings();
    EXPECT_FALSE(QSettings().contains(QZSettings::peloton_password));
    EXPECT_FALSE(QSettings().contains("mobeatz/simulating"));
    EXPECT_FALSE(QSettings().contains(QZSettings::height));
    EXPECT_EQ(81, QSettings().value(QZSettings::weight).toInt());
}

TEST_F(MobeatzBackupTest, DoesNotBringASimulationToTheNextPhone) {
    QSettings().setValue("mobeatz/simulating", true);
    QSettings().setValue(QZSettings::fakedevice_elliptical, true);
    Phone old, fresh;
    old.save(file);
    QSettings().clear();
    fresh.restore(file, true);
    Backup::applySettings();
    EXPECT_FALSE(QSettings().contains("mobeatz/simulating"));
    EXPECT_FALSE(QSettings().value(QZSettings::fakedevice_elliptical, false).toBool());
}

// ---- what is not saved yet

TEST_F(MobeatzBackupTest, CountsWhatIsInNoFileYet) {
    Phone phone;
    QSignalSpy counted(phone.backup.get(), &Backup::unsavedChanged);
    EXPECT_EQ(0, phone.backup->unsaved());
    storeTraining(*phone.store, evening);
    storeTraining(*phone.store, evening.addDays(1));
    EXPECT_EQ(2, phone.backup->unsaved());
    EXPECT_FALSE(counted.isEmpty());

    counted.clear();
    phone.save(file);
    EXPECT_EQ(0, phone.backup->unsaved());
    EXPECT_FALSE(counted.isEmpty());
    storeTraining(*phone.store, evening.addDays(-9)); // imported later, but older
    EXPECT_EQ(1, phone.backup->unsaved());
    fakeSimulatedTraining(*phone.store, evening.addDays(2));
    EXPECT_EQ(1, phone.backup->unsaved());

    Phone fresh;
    settings.qsettings.clear();
    QSettings().clear();
    fresh.restore(file);
    EXPECT_EQ(0, fresh.backup->unsaved()); // they are in the file they came from
}

TEST_F(MobeatzBackupTest, CountsASavedTrainingAgainThatBecameLonger) {
    Phone phone;
    const QString id = storeTraining(*phone.store, evening);
    storeTraining(*phone.store, evening.addDays(1));
    phone.save(file);
    ASSERT_EQ(0, phone.backup->unsaved());
    QSignalSpy counted(phone.backup.get(), &Backup::unsavedChanged);
    ASSERT_EQ(id, storeTraining(*phone.store, evening, 900));
    EXPECT_EQ(1, phone.backup->unsaved());
    EXPECT_FALSE(counted.isEmpty());
    phone.save(file);
    EXPECT_EQ(0, phone.backup->unsaved());
}

TEST_F(MobeatzBackupTest, CountsAsSavedOnlyWhatHasArrived) {
    Phone phone;
    storeTraining(*phone.store, evening);
    QByteArray delivered;
    phone.backup->save(file, [&](const QString &path) {
        delivered = bytes(path);
        return false;
    });
    EXPECT_EQ("failed", phone.wait().toStdString());
    EXPECT_TRUE(phone.backup->error().contains("nicht gesichert")) << phone.backup->error().toStdString();
    EXPECT_FALSE(delivered.isEmpty());
    EXPECT_EQ(1, phone.backup->unsaved());
    EXPECT_FALSE(QFile::exists(file));

    phone.backup->save(file, [&](const QString &path) { return bytes(path).size() > 100; });
    EXPECT_EQ("saved", phone.wait().toStdString());
    EXPECT_EQ(0, phone.backup->unsaved());
    EXPECT_FALSE(QFile::exists(file)); // the copy of the app

    phone.backup->save(files.filePath("no folder/x.mobeatz"));
    EXPECT_EQ("failed", phone.wait().toStdString());
}

// The dialog of Android has created the file already, before anything is written
TEST_F(MobeatzBackupTest, DiscardsTheChosenPlaceWhenNothingWasWrittenToIt) {
    Phone phone;
    storeTraining(*phone.store, evening);
    std::atomic_int delivered{0}, discarded{0};
    const auto deliver = [&](const QString &) { return ++delivered > 1; };
    const auto discard = [&] { discarded++; };
    phone.backup->save(files.filePath("no folder/x.mobeatz"), deliver, discard);
    EXPECT_EQ("failed", phone.wait().toStdString());
    EXPECT_EQ(0, delivered);
    EXPECT_EQ(1, discarded);
    phone.backup->save(file, deliver, discard); // half a file: the delivery takes care of that itself
    EXPECT_EQ("failed", phone.wait().toStdString());
    phone.backup->save(file, deliver, discard);
    EXPECT_EQ("saved", phone.wait().toStdString());
    EXPECT_EQ(2, delivered);
    EXPECT_EQ(1, discarded);
}

TEST_F(MobeatzBackupTest, FetchesTheChosenFileAndRemovesTheCopy) {
    Phone old, fresh;
    fill(old);
    old.save(file);
    const QString copy = files.filePath("copy.mobeatz");
    fresh.use();
    fresh.backup->open(copy, [&](const QString &path) { return QFile::copy(file, path); });
    EXPECT_EQ("ready", fresh.wait().toStdString());
    fresh.backup->close();
    EXPECT_EQ("", fresh.backup->state().toStdString());
    EXPECT_FALSE(QFile::exists(copy));
    fresh.backup->open(copy, [](const QString &) { return false; });
    EXPECT_EQ("failed", fresh.wait().toStdString());
    EXPECT_TRUE(fresh.backup->error().contains("nicht lesen"));
}
