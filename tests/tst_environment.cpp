#include <QtTest>
#include <QSslSocket>
#include <QImageReader>

class EnvironmentTest : public QObject {
    Q_OBJECT
private slots:
    void tlsBackend() {
        QVERIFY(QSslSocket::supportsSsl());
        QVERIFY(QSslSocket::isProtocolSupported(QSsl::TlsV1_3));
    }
    void localImages() {
        const auto formats = QImageReader::supportedImageFormats();
        QVERIFY(formats.contains("jpeg"));
        QVERIFY(formats.contains("png"));
        QVERIFY(formats.contains("gif"));
    }
};
QTEST_MAIN(EnvironmentTest)
#include "tst_environment.moc"
