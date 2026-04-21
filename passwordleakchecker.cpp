#include "passwordleakchecker.h"
#include <QNetworkRequest>
#include <QUrl>
#include <QCryptographicHash>
#include <QTimer>

PasswordLeakChecker::PasswordLeakChecker(QObject *parent)
    : QObject(parent)
{
}

void PasswordLeakChecker::checkPassword(const QString &password)
{
    m_currentPassword = password;

    QByteArray sha1 = QCryptographicHash::hash(
                          password.toUtf8(),
                          QCryptographicHash::Sha1
                          ).toHex().toUpper();
    QByteArray prefix = sha1.left(5);
    QByteArray suffix = sha1.mid(5);

    QUrl url("https://api.pwnedpasswords.com/range/" + prefix);
    QNetworkRequest request(url);
    request.setTransferTimeout(10000);
    request.setRawHeader("User-Agent", "PasswordManager/1.0");
    request.setRawHeader("Add-Padding", "true");

    QNetworkReply *reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, &PasswordLeakChecker::onReplyFinished);
    connect(reply, &QNetworkReply::errorOccurred, this, &PasswordLeakChecker::onErrorOccurred);
}

void PasswordLeakChecker::onReplyFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) return;

    if (reply->error() != QNetworkReply::NoError) {
        reply->deleteLater();
        return;
    }

    QByteArray data = reply->readAll();
    reply->deleteLater();

    QByteArray sha1 = QCryptographicHash::hash(
                          m_currentPassword.toUtf8(),
                          QCryptographicHash::Sha1
                          ).toHex().toUpper();
    QByteArray suffix = sha1.mid(5);

    QList<QByteArray> lines = data.split('\n');
    bool found = false;
    int count = 0;
    for (const QByteArray &line : lines) {
        if (line.isEmpty()) continue;
        QList<QByteArray> parts = line.split(':');
        if (parts.size() >= 2 && parts[0] == suffix) {
            found = true;
            count = parts[1].toInt();
            break;
        }
    }

    emit checkCompleted(found, count);
}

void PasswordLeakChecker::onErrorOccurred(QNetworkReply::NetworkError code)
{
    Q_UNUSED(code);
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) return;
    QString errorString = reply->errorString();
    reply->deleteLater();
    emit checkFailed(errorString);
}
