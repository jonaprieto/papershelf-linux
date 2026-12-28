#include "keyring.h"

#include <QJsonArray>
#include <QJsonDocument>

#include "images.h"

namespace {

const QStringList secretKey{"application", "papershelf", "kind", "pdf-passwords"};
constexpr int writeWait = 3000;
constexpr int stopWait = 1000;

} // namespace

Keyring::~Keyring() {
    if (m_write.state() != QProcess::NotRunning)
        m_write.waitForFinished(writeWait);
    if (m_read.state() != QProcess::NotRunning) {
        m_read.kill();
        m_read.waitForFinished(stopWait);
    }
}

void Keyring::share() {
    Passwords::set(m_passwords);
    emit grown(m_passwords);
    emit changed();
}

void Keyring::load() {
    if (m_secretTool.isEmpty())
        return;
    connect(&m_read, &QProcess::finished, this, [this](int code) {
        if (code != 0)
            return;
        const QJsonArray saved = QJsonDocument::fromJson(m_read.readAllStandardOutput()).array();
        for (const QJsonValue &password : saved)
            m_kept.append(password.toString());
        if (!m_kept.isEmpty()) {
            m_passwords = m_kept + m_passwords;
            share();
        }
    });
    m_read.start(m_secretTool, QStringList{"lookup"} + secretKey);
}

void Keyring::keep() {
    if (m_secretTool.isEmpty())
        return;
    if (m_write.state() != QProcess::NotRunning)
        m_write.waitForFinished(writeWait);
    disconnect(&m_write, nullptr, this, nullptr);
    const auto complain = [this] { emit message(tr("The keyring did not save the password, so it lasts until you quit.")); };
    connect(&m_write, &QProcess::errorOccurred, this, complain);
    connect(&m_write, &QProcess::finished, this, [complain](int code) {
        if (code != 0)
            complain();
    });
    if (m_kept.isEmpty()) {
        m_write.start(m_secretTool, QStringList{"clear"} + secretKey);
        return;
    }
    m_write.start(m_secretTool, QStringList{"store", "--label=PaperShelf PDF passwords"} + secretKey);
    m_write.write(QJsonDocument(QJsonArray::fromStringList(m_kept)).toJson(QJsonDocument::Compact));
    m_write.closeWriteChannel();
}

void Keyring::add(const QString &password, bool keepIt) {
    if (password.isEmpty())
        return;
    if (keepIt && !m_kept.contains(password)) {
        m_kept.append(password);
        keep();
    }
    if (!m_passwords.contains(password))
        m_passwords.append(password);
    share();
}

void Keyring::remove(int index) {
    if (index < 0 || index >= m_passwords.size())
        return;
    const QString password = m_passwords.takeAt(index);
    if (m_kept.removeAll(password))
        keep();
    Passwords::set(m_passwords);
    emit changed();
}
