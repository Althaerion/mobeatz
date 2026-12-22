#include "trainingimport.h"

#include "trainingstore.h"

#include <QDir>
#include <QFileInfo>
#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QStandardPaths>
#include <QThread>
#include <QtAndroid>
#endif

TrainingImport::TrainingImport(TrainingStore *store) : QObject(store), m_store(store) {
    m_timer.setInterval(10); // a page can draw between two files
    connect(&m_timer, &QTimer::timeout, this, &TrainingImport::next);
}

QVariantMap TrainingImport::result() const {
    if (!m_started)
        return {};
    return {{QStringLiteral("added"), m_added},     {QStringLiteral("duplicates"), m_duplicates},
            {QStringLiteral("damaged"), m_damaged}, {QStringLiteral("empty"), m_empty},
            {QStringLiteral("failed"), m_failed},   {QStringLiteral("deleted"), m_deletedIds.size()}};
}

void TrainingImport::start(const QStringList &files, const QString &device, const QString &copies) {
    if (running())
        return;
    close();
    m_device = device;
    m_copies = copies;
    m_started = true;
    run(files);
}

void TrainingImport::restoreDeleted() {
    if (running() || m_deletedFiles.isEmpty())
        return;
    for (const QString &id : qAsConst(m_deletedIds))
        m_store->allowAgain(id);
    const QStringList files = m_deletedFiles;
    m_deletedFiles.clear();
    m_deletedIds.clear();
    run(files);
}

void TrainingImport::close() {
    m_timer.stop();
    if (!m_copies.isEmpty())
        QDir(m_copies).removeRecursively();
    m_copies.clear();
    m_files.clear();
    m_deletedFiles.clear();
    m_deletedIds.clear();
    m_damaged.clear();
    m_done = m_added = m_duplicates = m_empty = m_failed = 0;
    m_started = false;
    emit changed();
}

void TrainingImport::run(const QStringList &files) {
    m_files = files;
    m_done = 0;
    if (!m_files.isEmpty())
        m_timer.start();
    emit changed();
}

void TrainingImport::next() {
    const QString file = m_files.at(m_done);
    const Training training = Training::read(file);
    const QString id = training.info.id;
    if (!training.isValid()) {
        m_damaged.append(QFileInfo(file).fileName());
    } else if (!TrainingStore::pedaled(training)) {
        m_empty++;
    } else if (m_store->isDeleted(id)) {
        m_deletedFiles.append(file);
        if (!m_deletedIds.contains(id))
            m_deletedIds.append(id);
    } else {
        const bool known = !m_store->info(id).id.isEmpty();
        if (m_store->add(training, file, {}, TrainingStore::Context(), m_device).isEmpty())
            m_failed++;
        else
            known ? m_duplicates++ : m_added++;
    }
    if (++m_done == m_files.size())
        m_timer.stop();
    emit changed();
}

#ifdef Q_OS_ANDROID
namespace {
constexpr int pickRequest = 4201; // apart from those of CustomQtActivity
const char *picker = "org/cagnulen/qdomyoszwift/TrainingPicker";

void clearException() {
    QAndroidJniEnvironment environment;
    if (environment->ExceptionCheck()) {
        environment->ExceptionDescribe();
        environment->ExceptionClear();
    }
}
} // namespace

void TrainingImport::pick(bool folder, const QString &device) {
    if (running() || m_copying)
        return;
    close();
    m_pickedDevice = device;
    const QAndroidJniObject intent =
        QAndroidJniObject::callStaticObjectMethod(picker, "intent", "(Z)Landroid/content/Intent;", jboolean(folder));
    clearException();
    if (intent.isValid())
        QtAndroid::startActivity(intent, pickRequest, this);
    clearException();
}

// Called on the thread of Android, the copying gets its own: a folder can hold hundreds of files
void TrainingImport::handleActivityResult(int request, int result, const QAndroidJniObject &data) {
    constexpr int ok = -1;
    if (request != pickRequest || result != ok || !data.isValid())
        return;
    // Everything else on the thread of Qt
    QMetaObject::invokeMethod(this, [this, data] { copy(data); });
}

void TrainingImport::copy(const QAndroidJniObject &data) {
    const QString copies =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/mobeatz-import");
    m_copying = true;
    emit changed();
    QThread *thread = QThread::create([this, data, copies] {
        const QAndroidJniObject paths = QAndroidJniObject::callStaticObjectMethod(
            picker, "copy", "(Landroid/content/Context;Landroid/content/Intent;Ljava/lang/String;)Ljava/lang/String;",
            QtAndroid::androidContext().object(), data.object(),
            QAndroidJniObject::fromString(copies).object<jstring>());
        clearException();
        const QStringList files = paths.toString().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QMetaObject::invokeMethod(this, [this, files, copies] {
            m_copying = false;
            start(files, m_pickedDevice, copies);
        });
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}
#else
void TrainingImport::pick(bool, const QString &) {}
#endif
