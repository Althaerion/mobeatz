#ifndef MOBEATZ_TRAININGFILES_H
#define MOBEATZ_TRAININGFILES_H

#include "devices/fakeelliptical/fakeelliptical.h"
#include "livestate.h"
#include "qfit.h"
#include "trainingstore.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTemporaryDir>
#include <gtest/gtest.h>

#include <functional>

/** What the trainer shows in one second of a training. */
struct TrainingSecond {
    double power = 100;
    double heart = 120;
    double cadence = 60;
    double resistance = 6;
};

/** The lines homeform collects for a training, one per second. second: what the trainer shows, all the same without. */
inline QList<SessionLine> trainingLines(const QDateTime &start, int seconds,
                                        const std::function<TrainingSecond(int)> &second = {}) {
    QList<SessionLine> lines;
    for (int i = 0; i < seconds; i++) {
        const TrainingSecond now = second ? second(i) : TrainingSecond();
        lines.append(SessionLine(now.cadence > 0 ? 8 : 0, 0, i * 8 / 3600.0, uint16_t(now.power),
                                 resistance_t(now.resistance), 0, uint8_t(now.heart), 0, uint8_t(now.cadence), i * 0.15,
                                 0, 0, uint32_t(i), false, 0, 0, 0, 0, QGeoCoordinate(), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                 0, 0, QList<double>(), start.addSecs(i)));
    }
    return lines;
}

/** Exports it as homeform does. */
inline QString writeTraining(const QString &file, const QList<SessionLine> &lines) {
    qfit::save(file, lines, ELLIPTICAL);
    return file;
}

/** Puts a finished training into the store, returns its id. */
inline QString storeTraining(TrainingStore &store, const QDateTime &start, int seconds = 600,
                             const std::function<TrainingSecond(int)> &second = {}) {
    QTemporaryDir folder;
    return store.finish(writeTraining(folder.filePath(QStringLiteral("export.fit")), trainingLines(start, seconds, second)));
}

/** The same with the simulated trainer. */
inline void fakeSimulatedTraining(TrainingStore &store, const QDateTime &start) {
    fakeelliptical trainer(false, false, true);
    trainer.setProperty(LiveState::simulatedProperty, true);
    trainer.advance(1);
    LiveState live;
    live.update(&trainer);
    store.track(live, QString());
    storeTraining(store, start);
}

/** Turns the database of a closed store into the one build 41 has: its five steps, without all later columns. */
inline void leaveAsBuild41(const QString &folder) {
    const QString path = QDir(folder).filePath(QStringLiteral("mobeatz.sqlite")), newer = path + QStringLiteral("-new");
    ASSERT_TRUE(QFile::rename(path, newer));
    {
        QSqlDatabase old = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("build41"));
        old.setDatabaseName(path);
        ASSERT_TRUE(old.open() && TrainingStore::migrate(old, TrainingStore::schema().mid(0, 5)));
        QSqlQuery query(old);
        ASSERT_TRUE(query.exec(QStringLiteral("ATTACH '%1' AS newer").arg(newer)));
        for (const char *table : {"trainings", "deleted", "running", "figures"}) {
            QStringList columns;
            const QSqlRecord record = old.record(QLatin1String(table));
            for (int i = 0; i < record.count(); i++)
                columns.append(record.fieldName(i));
            ASSERT_TRUE(query.exec(QStringLiteral("INSERT INTO main.%1 SELECT %2 FROM newer.%1")
                                       .arg(QLatin1String(table), columns.join(QStringLiteral(", ")))));
        }
    }
    QSqlDatabase::removeDatabase(QStringLiteral("build41"));
    ASSERT_TRUE(QFile::remove(newer));
}

#endif // MOBEATZ_TRAININGFILES_H
