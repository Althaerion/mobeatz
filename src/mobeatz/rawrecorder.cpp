#include "rawrecorder.h"
#include "devicereport.h"
#include "devices/bluetoothdevice.h"
#include "driverdatetime.h"
#include "rawrecording.h"
#include "trainerdriver.h"

#include <QBluetoothAddress>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QMap>
#include <QRunnable>
#include <QSettings>
#include <QSharedPointer>
#include <QThreadPool>
#include <QtDebug>
#include <algorithm>
#include <atomic>
#include <cerrno>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace {

// What a crash can cost
const qint64 flushIntervalMs = 5000;
// The recording of a second training begins this long before it. A replay then knows what the driver had from before:
// last values, step counter, times.
const qint64 leadInMs = 30000;

QString recordingFolder;
QStringList filesInUse;
std::atomic_bool writeFailed{false};

/** What is not in the file yet. Only for the thread that writes. */
struct Unwritten {
    bool created = false; // the file, by us
    QByteArray content;
};

// All or nothing: half a block would make everything behind it unreadable
bool append(QFile &file, const QByteArray &content) {
    const qint64 before = file.size();
    bool written = file.write(content) == content.size() && file.flush();
#ifdef Q_OS_UNIX
    // to the storage, so that it also survives an empty battery
    // Not every file system can do that, then there is nothing to try again
    written = written && (fsync(file.handle()) == 0 || errno == EINVAL || errno == ENOSYS);
#endif
    if (written)
        return true;
    qWarning() << "raw recording not written" << file.fileName() << file.errorString();
    file.close(); // gives up what is still in its buffer
    QFile::resize(file.fileName(), before);
    return false;
}

void write(const QString &path, Unwritten &unwritten) {
    QFile file(path);
    // A deleted file does not come back
    if (unwritten.created && !file.exists()) {
        unwritten.content.clear();
        return;
    }
    const auto mode = QIODevice::Append | (unwritten.created ? QIODevice::ExistingOnly : QIODevice::NewOnly);
    const bool open = file.open(mode);
    unwritten.created = unwritten.created || open;
    const bool written = open && append(file, unwritten.content);
    if (written)
        unwritten.content.clear();
    writeFailed = !written;
}

// One thread: the blocks arrive in the file in their order
QThreadPool &writer() {
    static QThreadPool pool;
    pool.setMaxThreadCount(1);
    return pool;
}

QString freeFileName(const QDir &folder, qint64 start) {
    const QString name = QDateTime::fromMSecsSinceEpoch(start).toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    QString candidate = name;
    for (int i = 2; folder.exists(candidate + RawRecording::fileSuffix); ++i)
        candidate = name + QLatin1Char('_') + QString::number(i);
    return folder.filePath(candidate + RawRecording::fileSuffix);
}

// Some trainers have the end of their address in their name. Zeros instead of every part of 4 digits or more.
QString withoutAddress(QString name, const QBluetoothAddress &address) {
    const QString digits = address.toString().remove(QLatin1Char(':'));
    for (int length = digits.size(); length >= 4 && !address.isNull(); --length)
        for (int from = 0; from + length <= digits.size(); ++from)
            name.replace(digits.mid(from, length), QString(length, QLatin1Char('0')), Qt::CaseInsensitive);
    return name;
}

} // namespace

struct RawRecorder::Private {
    bluetoothdevice *device;
    qint64 start;           // ms since epoch, the time 0 of the events
    qint64 lastFlush;       // ms since epoch
    qint64 lastWritten = 0; // time of the last event in the file
    QString file;
    QSharedPointer<Unwritten> unwritten; // of this file
    QString mode = QStringLiteral("automatik");
    QJsonObject header; // empty until the first packet
    QJsonObject settings;
    QList<RawEvent> events; // not written yet
    QList<RawEvent> recent; // written, the last seconds
    QMap<QBluetoothUuid, RawEvent> kept; // see keep()
    bool pausedBeforeRecent = false;
    QString modeBeforeRecent; // the mode at the start of the file or of recent
    bool replaying = false;
    DeviceReport report;
    bool reportWritten = false; // the latest one, to this file

    void add(RawEvent::Type type, const QBluetoothUuid &characteristic = QBluetoothUuid(),
             const QByteArray &data = QByteArray());
    QJsonObject createHeader();
    void begin();
    void beginNewFile();
    void noteChangedSettings(qint64 now);
    void flush();
};

RawRecorder::RawRecorder(bluetoothdevice *device) : d(new Private) {
    d->device = device;
    d->start = d->lastFlush = DriverDateTime::currentMSecsSinceEpoch();
    QObject::connect(&d->report, &DeviceReport::made, [this] {
        d->reportWritten = false;
        d->begin();
        d->flush();
    });
}

RawRecorder::~RawRecorder() {
    d->device = nullptr; // half gone, it cannot begin a recording any more
    d->report.finish();
    d->flush();
    filesInUse.removeOne(d->file);
}

void RawRecorder::setFolder(const QString &folder) { recordingFolder = folder; }

QString RawRecorder::folder() { return recordingFolder; }

QString RawRecorder::file() const { return d->file; }

bool RawRecorder::isWriting(const QString &file) { return filesInUse.contains(file); }

bool RawRecorder::failing() { return writeFailed; }

void RawRecorder::waitForWrites() { writer().waitForDone(); }

void RawRecorder::setReplaying() { d->replaying = true; }

bool RawRecorder::replaying() const { return d->replaying; }

void RawRecorder::services(const QList<QBluetoothUuid> &found, const QList<QLowEnergyService *> &read) {
    d->begin(); // also a trainer that sends nothing leaves its report
    d->report.watch(found, read);
}

const DeviceReport &RawRecorder::deviceReport() const { return d->report; }

bool RawRecorder::deviceReportWritten() const { return d->reportWritten; }

void RawRecorder::packet(const QBluetoothUuid &characteristic, const QByteArray &data) {
    d->begin();
    d->add(RawEvent::Packet, characteristic, data);
}

void RawRecorder::command(const QBluetoothUuid &characteristic, const QByteArray &data) {
    d->add(RawEvent::Command, characteristic, data);
}

void RawRecorder::keep(const QBluetoothUuid &characteristic, const QByteArray &data) {
    d->kept[characteristic] = {RawEvent::Earlier, DriverDateTime::currentMSecsSinceEpoch() - d->start, characteristic, data};
}

void RawRecorder::tick() { d->add(RawEvent::Tick); }

void RawRecorder::paused(bool paused) {
    d->add(paused ? RawEvent::Paused : RawEvent::Resumed);
    // Stop pauses too: the training is over, nothing of it should wait
    if (paused)
        d->flush();
}

void RawRecorder::trainingStarted() {
    // The driver still has the time of the training before. Without one the file holds only the wait since the
    // connection and goes on: a new one would repeat it as its lead-in
    if (QTime(0, 0).secsTo(d->device->elapsedTime()) > 0)
        d->beginNewFile();
    else
        d->noteChangedSettings(DriverDateTime::currentMSecsSinceEpoch());
    d->add(RawEvent::TrainingStarted);
}

void RawRecorder::setMode(const QString &mode) {
    if (mode == d->mode)
        return;
    d->mode = mode;
    if (!d->header.isEmpty())
        d->add(RawEvent::Mode, QBluetoothUuid(), mode.toUtf8());
}

void RawRecorder::pulseControl(const QByteArray &event) { d->add(RawEvent::PulseControl, QBluetoothUuid(), event); }

QJsonObject RawRecorder::Private::createHeader() {
    const QString trainer = device->bluetoothDevice.name();
    settings = RawRecording::decodingSettings(trainer);
    return {
        {QStringLiteral("driver"), QString::fromLatin1(device->metaObject()->className())},
        {QStringLiteral("driverChosen"), device->property(TrainerDriver::chosenProperty).toBool()},
        {QStringLiteral("driverOrigin"), device->property(TrainerDriver::originProperty).toString()},
        {QStringLiteral("trainer"), trainer},
        {QStringLiteral("trainerWithoutAddress"), withoutAddress(trainer, device->bluetoothDevice.address())},
        {QStringLiteral("app"), QCoreApplication::applicationVersion()},
        {QStringLiteral("mode"), modeBeforeRecent},
        {QStringLiteral("settings"), settings},
        {QStringLiteral("start"), QDateTime::fromMSecsSinceEpoch(start).toString(Qt::ISODateWithMs)},
    };
}

void RawRecorder::Private::begin() {
    if (!device || !header.isEmpty() || recordingFolder.isEmpty() || replaying)
        return;
    modeBeforeRecent = mode;
    header = createHeader();
}

void RawRecorder::Private::add(RawEvent::Type type, const QBluetoothUuid &characteristic, const QByteArray &data) {
    if (recordingFolder.isEmpty() || replaying)
        return;
    const qint64 now = DriverDateTime::currentMSecsSinceEpoch();
    events.append({type, now - start, characteristic, data});
    if (now - lastFlush >= flushIntervalMs) {
        noteChangedSettings(now);
        flush();
    }
}

void RawRecorder::Private::beginNewFile() {
    flush();
    if (file.isEmpty()) // nothing recorded so far
        return;
    filesInUse.removeOne(file);
    file.clear();
    reportWritten = false;
    const qint64 newStart = recent.isEmpty() ? DriverDateTime::currentMSecsSinceEpoch() : start + recent.constFirst().ms;
    for (RawEvent &event : kept) {
        event.ms -= newStart - start;
        if (event.ms < 0) // else it is one of the recent ones
            events.append(event);
    }
    std::sort(events.begin(), events.end(), [](const RawEvent &a, const RawEvent &b) { return a.ms < b.ms; });
    if (pausedBeforeRecent)
        events.append({RawEvent::Paused, 0, QBluetoothUuid(), QByteArray()});
    for (RawEvent event : qAsConst(recent)) {
        event.ms -= newStart - start;
        events.append(event);
    }
    recent.clear();
    pausedBeforeRecent = false;
    start = newStart;
    lastWritten = 0;
    header = createHeader();
}

void RawRecorder::Private::noteChangedSettings(qint64 now) {
    if (header.isEmpty())
        return;
    const QJsonObject current = RawRecording::decodingSettings(device->bluetoothDevice.name());
    if (current == settings)
        return;
    settings = current;
    events.append({RawEvent::Settings, now - start, QBluetoothUuid(),
                   QJsonDocument(settings).toJson(QJsonDocument::Compact)});
}

void RawRecorder::Private::flush() {
    const bool withReport = !reportWritten && !report.json().isEmpty();
    if ((events.isEmpty() && !withReport) || header.isEmpty() || recordingFolder.isEmpty())
        return;
    if (withReport) {
        // At the beginning of a file, then it does not matter how long the file gets
        const qint64 ms = events.isEmpty()  ? DriverDateTime::currentMSecsSinceEpoch() - start
                          : file.isEmpty() ? events.constFirst().ms
                                           : events.constLast().ms;
        events.insert(file.isEmpty() ? 0 : events.size(), {RawEvent::Services, ms, QBluetoothUuid(), report.json()});
        reportWritten = true;
    }
    lastFlush = start + events.constLast().ms;
    QByteArray fileStart;
    if (file.isEmpty()) {
        file = freeFileName(QDir(recordingFolder), start);
        filesInUse.append(file);
        fileStart = RawRecording::encodeHeader(header);
        unwritten.reset(new Unwritten);
    }
    qint64 last = lastWritten;
    lastWritten = events.constLast().ms;
    writer().start(QRunnable::create([path = file, fileStart, blockEvents = events, last, rest = unwritten]() mutable {
        rest->content += fileStart + RawRecording::encodeEvents(blockEvents, last);
        write(path, *rest);
    }));
    for (const RawEvent &event : qAsConst(events))
        if (event.type != RawEvent::Earlier && event.type != RawEvent::Services)
            recent.append(event);
    events.clear();
    int old = 0;
    while (old < recent.size() && recent.at(old).ms < lastWritten - leadInMs) {
        if (recent.at(old).type == RawEvent::Paused || recent.at(old).type == RawEvent::Resumed)
            pausedBeforeRecent = recent.at(old).type == RawEvent::Paused;
        if (recent.at(old).type == RawEvent::Mode)
            modeBeforeRecent = QString::fromUtf8(recent.at(old).data);
        ++old;
    }
    recent.erase(recent.begin(), recent.begin() + old);
}
