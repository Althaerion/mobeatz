#include "backupfile.h"

#include "rawrecording.h"

#include <QPair>
#include <QtEndian>

namespace {
const QByteArray magic = QByteArrayLiteral("MOBEATZ-SICHERUNG ");
constexpr int longestName = 1024; // bytes
constexpr int largestSmallEntry = 16 << 20;

/** The name of a file without any folder. */
bool isPlain(const QString &name) {
    if (name.isEmpty() || name.startsWith(QLatin1Char('.')) || name.toUtf8().size() > 255)
        return false;
    for (const QChar c : name)
        if (c == QLatin1Char('/') || c == QLatin1Char('\\') || c == QLatin1Char(':') || c.unicode() < 32)
            return false;
    return true;
}
} // namespace

bool BackupFile::isSafe(const QString &name) {
    const QPair<QString, QString> folders[] = {{trainings, QStringLiteral(".fit")},
                                               {plans, QStringLiteral(".xml")},
                                               {recordings, RawRecording::fileSuffix}};
    for (const auto &folder : folders)
        if (name.startsWith(folder.first))
            return name.endsWith(folder.second) && isPlain(name.mid(folder.first.size()));
    return name == about || name == database || name == settings;
}

bool BackupWriter::put(const QByteArray &data) {
    m_hash.addData(data);
    return m_target->write(data) == data.size();
}

bool BackupWriter::length(quint32 value) {
    QByteArray bytes(4, 0);
    qToBigEndian(value, bytes.data());
    return put(bytes);
}

bool BackupWriter::begin() { return put(magic + QByteArray::number(BackupFile::version) + '\n'); }

bool BackupWriter::entry(const QString &name) {
    if (m_open && !length(0))
        return false;
    m_open = true;
    const QByteArray bytes = name.toUtf8();
    return length(quint32(bytes.size())) && put(bytes);
}

bool BackupWriter::block(const QByteArray &data) {
    return data.isEmpty() || (length(quint32(data.size())) && put(data)); // the length 0 is the end of the entry
}

bool BackupWriter::finish() {
    if ((m_open && !length(0)) || !length(0))
        return false;
    const QByteArray sum = m_hash.result();
    return m_target->write(sum) == sum.size();
}

QByteArray BackupReader::take(int size) {
    QByteArray data = m_source->read(size);
    while (data.size() < size) {
        const QByteArray more = m_source->read(size - data.size());
        if (more.isEmpty())
            return QByteArray();
        data += more;
    }
    m_hash.addData(data);
    return data;
}

// The largest number if there is none, that is always too long
quint32 BackupReader::length() {
    const QByteArray bytes = take(4);
    return bytes.isEmpty() ? 0xffffffff : qFromBigEndian<quint32>(bytes.constData());
}

bool BackupReader::begin() {
    m_result = Foreign;
    const QByteArray line = m_source->readLine(64);
    if (!line.startsWith(magic) || !line.endsWith('\n'))
        return false;
    m_hash.addData(line);
    const int version = line.mid(magic.size()).trimmed().toInt();
    m_result = version > BackupFile::version ? Newer : Damaged;
    return version == BackupFile::version;
}

bool BackupReader::next() {
    while (m_open)
        if (block().isEmpty() && m_open)
            return false;
    const quint32 size = length();
    if (size == 0) {
        const QByteArray sum = m_hash.result();
        if (m_source->read(sum.size()) == sum)
            m_result = Complete;
        return false;
    }
    if (size > quint32(longestName))
        return false;
    m_name = QString::fromUtf8(take(int(size)));
    m_open = !m_name.isEmpty();
    return m_open;
}

QByteArray BackupReader::block() {
    if (!m_open)
        return QByteArray();
    const quint32 size = length();
    if (size == 0)
        m_open = false;
    return size == 0 || size > quint32(BackupFile::blockSize) ? QByteArray() : take(int(size));
}

QByteArray BackupReader::all() {
    QByteArray data;
    for (QByteArray part = block(); !part.isEmpty() && data.size() < largestSmallEntry; part = block())
        data += part;
    return data;
}
