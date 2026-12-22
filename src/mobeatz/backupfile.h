#ifndef MOBEATZ_BACKUPFILE_H
#define MOBEATZ_BACKUPFILE_H

#include <QCryptographicHash>
#include <QIODevice>

/**
 * The file of a Datensicherung: a first line with the version of the format, then the entries one after the other, at
 * the end a checksum of everything. An entry is its name and its bytes in blocks with their length, an entry without a
 * name is the end. So it is written and read as a stream, without knowing the size of an entry before.
 */
namespace BackupFile {
constexpr int version = 1;
constexpr int blockSize = 1 << 20; // the largest one
const QString about = QStringLiteral("Angaben.json");
const QString database = QStringLiteral("Datenbank.sqlite");
const QString settings = QStringLiteral("Einstellungen.json");
const QString trainings = QStringLiteral("Trainings/"); // the folders end with the slash
const QString plans = QStringLiteral("Vorgaben/");
const QString recordings = QStringLiteral("Rohdaten/");

/** Only such names are written and accepted: one of the above, in a folder the plain name of a file
 * of its kind. */
bool isSafe(const QString &name);
} // namespace BackupFile

class BackupWriter {
  public:
    explicit BackupWriter(QIODevice *target) : m_target(target) {}
    /** The entries follow with entry() and block(). All return false if the target does not take it. */
    bool begin();
    bool entry(const QString &name);
    bool block(const QByteArray &data); // at most blockSize
    bool finish();

  private:
    bool put(const QByteArray &data);
    bool length(quint32 value);

    QIODevice *m_target;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    bool m_open = false; // an entry without its end
};

class BackupReader {
  public:
    enum Result { Complete, Foreign, Newer, Damaged };

    explicit BackupReader(QIODevice *source) : m_source(source) {}
    bool begin();
    /** Goes to the next entry, false at the end and with an error: ask result(). */
    bool next();
    QString name() const { return m_name; }
    /** The next bytes of the entry, empty at its end and with an error. */
    QByteArray block();
    /** The whole entry, for the small ones. */
    QByteArray all();
    /** Only after next() was false it says that the file is complete. */
    Result result() const { return m_result; }

  private:
    QByteArray take(int size);
    quint32 length();

    QIODevice *m_source;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    QString m_name;
    bool m_open = false;
    Result m_result = Damaged;
};

#endif // MOBEATZ_BACKUPFILE_H
