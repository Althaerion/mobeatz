#include "rawrecordingstore.h"
#include "rawrecorder.h"
#include "rawrecording.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QStandardPaths>
#include <QUrl>
#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QtAndroid>
#endif

namespace {

void openShareSheet(const QString &path) {
#ifdef Q_OS_ANDROID
    // FitShare copies any file and says a failure itself
    QAndroidJniObject::callStaticMethod<void>(
        "org/cagnulen/qdomyoszwift/FitShare", "share",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
        QtAndroid::androidContext().object(), QAndroidJniObject::fromString(path).object<jstring>(),
        QAndroidJniObject::fromString(QStringLiteral("Aufzeichnung teilen")).object<jstring>(),
        QAndroidJniObject::fromString(QStringLiteral("Die Aufzeichnung konnte nicht geteilt werden")).object<jstring>());
    QAndroidJniEnvironment environment;
    if (environment->ExceptionCheck())
        environment->ExceptionClear();
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

} // namespace

RawRecordingStore::RawRecordingStore(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder) {
    if (!QDir().mkpath(m_folder)) {
        m_folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Rohdaten");
        QDir().mkpath(m_folder);
    }
    RawRecorder::setFolder(m_folder);
}

QString RawRecordingStore::defaultFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/Mobeatz/Rohdaten");
}

void RawRecordingStore::refresh() {
    m_files.clear();
    m_totalSize = 0;
    // The names begin with the date
    const QFileInfoList found = QDir(m_folder).entryInfoList({QLatin1Char('*') + RawRecording::fileSuffix}, QDir::Files,
                                                             QDir::Name | QDir::Reversed);
    for (const QFileInfo &info : found) {
        const QJsonObject header = RawRecording::readHeader(info.filePath());
        const QDateTime start =
            QDateTime::fromString(header[QStringLiteral("start")].toString(), Qt::ISODateWithMs);
        m_files.append(QVariantMap{
            {QStringLiteral("file"), info.fileName()},
            {QStringLiteral("trainer"), header[QStringLiteral("trainer")].toString()},
            {QStringLiteral("start"), start.isValid() ? start : info.lastModified()},
            {QStringLiteral("size"), info.size()},
            {QStringLiteral("writing"), RawRecorder::isWriting(info.filePath())},
        });
        m_totalSize += info.size();
    }
    emit changed();
}

QString RawRecordingStore::path(const QString &file) const {
    for (const QVariant &entry : m_files)
        if (entry.toMap()[QStringLiteral("file")].toString() == file)
            return QDir(m_folder).filePath(file);
    return QString();
}

bool RawRecordingStore::remove(const QString &file) {
    const QString target = path(file);
    if (target.isEmpty() || RawRecorder::isWriting(target) || !QFile::remove(target))
        return false;
    refresh();
    return true;
}

void RawRecordingStore::share(const QString &file) {
    const QString source = path(file);
    if (!source.isEmpty())
        openShareSheet(source);
}

bool RawRecordingStore::shareTestData(const QString &file) {
    // A name without the date. The next export replaces it
    const QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    cache.mkpath(QStringLiteral("."));
    const QString target = cache.filePath(QStringLiteral("mobeatz-testdaten") + RawRecording::fileSuffix);
    if (!exportTestData(path(file), target))
        return false;
    openShareSheet(target);
    return true;
}

bool RawRecordingStore::exportTestData(const QString &recording, const QString &target) {
    const RawRecording original = RawRecording::read(recording);
    return original.isValid() && original.testData().write(target);
}
