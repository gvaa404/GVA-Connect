#pragma once

#include <QSslCertificate>
#include <QSslKey>

struct Identity {
    QSslCertificate certificate = QSslCertificate();
    QSslKey key;
    QString fingerprint() const;
    static QString fingerprint(const QSslCertificate &certificate);
    static bool selfSigned(const QSslCertificate &certificate);
    static Identity load(const QString &dir);
    bool valid() const;
};

class Trust {
public:
    explicit Trust(QString directory);
    bool remember(const QString &id, const QString &name);
    bool forget(const QString &id);
    QStringList ids() const;
    QString name(const QString &id) const;
    bool setGrants(const QString &id, const QStringList &grants);
    QStringList grants(const QString &id) const;
    static QStringList permissions();
private:
    QString file;
};
