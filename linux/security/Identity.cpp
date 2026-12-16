#include "Identity.h"
#include <QDateTime>
#include <QDir>
#include <QSettings>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509v3.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <memory>

namespace {
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
using Certificate = std::unique_ptr<X509, decltype(&X509_free)>;
using Buffer = std::unique_ptr<BIO, decltype(&BIO_free)>;

QByteArray createPem() {
    Key key(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"), EVP_PKEY_free);
    Certificate cert(X509_new(), X509_free);
    Buffer pem(BIO_new(BIO_s_mem()), BIO_free);
    if (!key || !cert || !pem) return {};
    auto *name = X509_get_subject_name(cert.get());
    quint64 serial = 0;
    if (!name || RAND_bytes(reinterpret_cast<unsigned char *>(&serial), sizeof(serial)) != 1 ||
        !X509_set_version(cert.get(), 2) ||
        !ASN1_INTEGER_set_uint64(X509_get_serialNumber(cert.get()), serial | 1) ||
        !X509_gmtime_adj(X509_getm_notBefore(cert.get()), -300) ||
        !X509_gmtime_adj(X509_getm_notAfter(cert.get()), 5L * 365 * 86400) ||
        !X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
            reinterpret_cast<const unsigned char *>("gva-connect.local"), -1, -1, 0) ||
        !X509_set_issuer_name(cert.get(), name) || !X509_set_pubkey(cert.get(), key.get())) return {};
    auto extension = [&](int nid, const char *value) {
        auto *ext = X509V3_EXT_conf_nid(nullptr, nullptr, nid, value);
        if (!ext) return false;
        const bool ok = X509_add_ext(cert.get(), ext, -1);
        X509_EXTENSION_free(ext);
        return ok;
    };
    if (!extension(NID_basic_constraints, "critical,CA:FALSE") ||
        !extension(NID_key_usage, "critical,digitalSignature") ||
        !extension(NID_ext_key_usage, "serverAuth,clientAuth") ||
        !extension(NID_subject_alt_name, "DNS:gva-connect.local") ||
        !X509_sign(cert.get(), key.get(), EVP_sha256()) ||
        !PEM_write_bio_X509(pem.get(), cert.get()) ||
        !PEM_write_bio_PrivateKey(pem.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr)) return {};
    char *data = nullptr;
    const auto size = BIO_get_mem_data(pem.get(), &data);
    return QByteArray(data, size);
}
}

Identity Identity::load(const QString &dir) {
    if (!QDir().mkpath(dir)) return {};
    auto directory = QFile::encodeName(dir);
    struct stat metadata{};
    if (lstat(directory, &metadata) || !S_ISDIR(metadata.st_mode) || metadata.st_uid != geteuid() ||
        chmod(directory, 0700)) return {};
    const auto path = QFile::encodeName(dir + "/identity.pem");
    if (!QFile::exists(dir + "/identity.pem")) {
        const auto pem = createPem();
        if (pem.isEmpty()) return {};
        QFile output(QString::fromLocal8Bit(path));
        if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly,
                         QFile::ReadOwner | QFile::WriteOwner)) return {};
        if (output.write(pem) != pem.size() || !output.flush()) return {};
    }
    const int fd = ::open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return {};
    QFile input;
    if (!input.open(fd, QIODevice::ReadOnly, QFile::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    if (fstat(fd, &metadata) || !S_ISREG(metadata.st_mode) || metadata.st_uid != geteuid() ||
        (metadata.st_mode & 0077) || metadata.st_size > 16384) return {};
    const auto bytes = input.read(16384);
    Buffer buffer(BIO_new_mem_buf(bytes.constData(), int(bytes.size())), BIO_free);
    if (!buffer) return {};
    Certificate cert(PEM_read_bio_X509(buffer.get(), nullptr, nullptr, nullptr), X509_free);
    Key key(PEM_read_bio_PrivateKey(buffer.get(), nullptr, nullptr, const_cast<char *>("")), EVP_PKEY_free);
    if (!cert || !key || !X509_check_private_key(cert.get(), key.get())) return {};
    return {QSslCertificate(bytes), QSslKey(bytes.mid(bytes.indexOf("-----BEGIN PRIVATE KEY")), QSsl::Ec)};
}

bool Identity::valid() const {
    auto now = QDateTime::currentDateTimeUtc();
    return !key.isNull() && !certificate.isNull() &&
           certificate.effectiveDate() <= now && now < certificate.expiryDate();
}

QString Identity::fingerprint(const QSslCertificate &certificate) {
    return QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex());
}

QString Identity::fingerprint() const { return fingerprint(certificate); }

Trust::Trust(QString directory) : file(directory + "/trust.ini") {}

QStringList Trust::permissions() {
    return {"Browse files", "Read files", "Write files", "Delete files", "Stream media",
            "Clipboard", "Notifications", "Remote input", "Screen sharing", "System power"};
}

QStringList Trust::ids() const {
    return QSettings(file, QSettings::IniFormat).childGroups();
}

QString Trust::name(const QString &id) const {
    return QSettings(file, QSettings::IniFormat).value(id + "/name").toString();
}

bool Trust::remember(const QString &id, const QString &name) {
    QSettings db(file, QSettings::IniFormat);
    db.setValue(id + "/name", name);
    db.sync();
    return db.status() == QSettings::NoError;
}

bool Trust::forget(const QString &id) {
    if (id.isEmpty() || !ids().contains(id)) return false;
    QSettings db(file, QSettings::IniFormat);
    db.remove(id);
    db.sync();
    return db.status() == QSettings::NoError;
}

bool Trust::setGrants(const QString &id, const QStringList &grants) {
    if (!ids().contains(id)) return false;
    for (const auto &grant : grants)
        if (!permissions().contains(grant)) return false;
    QSettings db(file, QSettings::IniFormat);
    db.setValue(id + "/grants", grants);
    db.sync();
    return db.status() == QSettings::NoError;
}

QStringList Trust::grants(const QString &id) const {
    return QSettings(file, QSettings::IniFormat).value(id + "/grants").toStringList();
}

bool Identity::selfSigned(const QSslCertificate &certificate) {
    // Verify the leaf's own signature without requiring CA key-signing privileges.
    const auto der = certificate.toDer();
    const auto *data = reinterpret_cast<const unsigned char *>(der.constData());
    Certificate cert(d2i_X509(nullptr, &data, der.size()), X509_free);
    return cert && X509_NAME_cmp(X509_get_issuer_name(cert.get()), X509_get_subject_name(cert.get())) == 0 &&
           X509_verify(cert.get(), X509_get0_pubkey(cert.get())) == 1;
}
