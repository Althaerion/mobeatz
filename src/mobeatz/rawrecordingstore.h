#ifndef MOBEATZ_RAWRECORDINGSTORE_H
#define MOBEATZ_RAWRECORDINGSTORE_H

#include <QObject>
#include <QVariantList>

/**
 * The raw recordings on the phone, for the page RawRecordings.qml (context property "rawRecordings"). Creating it turns
 * the recording on. Nothing is deleted or shared on its own.
 */
class RawRecordingStore : public QObject {
    Q_OBJECT
    /** Newest first. Each: file (name), trainer, start (date), size (bytes), writing (the current training) */
    Q_PROPERTY(QVariantList files READ files NOTIFY changed)
    Q_PROPERTY(qint64 totalSize READ totalSize NOTIFY changed)

  public:
    explicit RawRecordingStore(const QString &folder = defaultFolder(), QObject *parent = nullptr);

    /** Documents/Mobeatz/Rohdaten, where it stays when the app is removed. */
    static QString defaultFolder();

    QVariantList files() const { return m_files; }
    qint64 totalSize() const { return m_totalSize; }

    Q_INVOKABLE void refresh();
    /** False for the recording of the current training and when the file cannot be deleted. */
    Q_INVOKABLE bool remove(const QString &file);
    /** Opens the share sheet of Android, on a computer the folder. */
    Q_INVOKABLE void share(const QString &file);
    /** As share(), with a copy without address, date and weight (RawRecording::testData). */
    Q_INVOKABLE bool shareTestData(const QString &file);

    static bool exportTestData(const QString &recording, const QString &target);

  signals:
    void changed();

  private:
    QString m_folder;
    QVariantList m_files;
    qint64 m_totalSize = 0;

    /** Empty when it is not in the list. */
    QString path(const QString &file) const;
};

#endif // MOBEATZ_RAWRECORDINGSTORE_H
