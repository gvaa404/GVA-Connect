#include "Preview.h"
#include "ui/Style.h"
#include <QDesktopServices>
#include <QDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGraphicsView>
#include <QImageReader>
#include <QPlainTextEdit>
#include <QProcess>
#include <QShortcut>
#include <QTimer>
#include <QUrl>
#include <QtConcurrentRun>

using namespace Ui;

Preview Preview::load(const QString &path) {
    const QFileInfo file(path);
    if (!file.isFile() || !file.isReadable())
        return {{}, {}, "This file is unavailable or you do not have read access."};
    auto suffix = file.suffix().toLower();
    if (QStringList{"txt","md","log","json","cpp","h","ini","csv","xml","sh","kt","cmake","qss"}.contains(suffix)) {
        QFile input(path);
        if (!input.open(QIODevice::ReadOnly)) return {{}, {}, input.errorString()};
        const auto bytes = input.read(textLimit);
        QString text = QString::fromUtf8(bytes);
        if (!input.atEnd()) text += "\n\n[Preview limited to 256 KiB]";
        return {{}, text, {}};
    }
    if (suffix == "pdf" || suffix == "webp") {
        QProcess decoder;
        decoder.setStandardErrorFile(QProcess::nullDevice());
        if (suffix == "pdf")
            decoder.start("pdftoppm", {"-singlefile", "-scale-to", "1600", "-png", file.absoluteFilePath()});
        else
            decoder.start("ffmpeg", {"-nostdin", "-protocol_whitelist", "file", "-f", "webp_pipe",
                          "-i", file.absoluteFilePath(), "-frames:v", "1", "-vf",
                          "scale=1600:1600:force_original_aspect_ratio=decrease", "-f", "image2pipe", "-vcodec", "png", "-"});
        if (decoder.waitForFinished(8000) && decoder.exitCode() == 0) {
            auto image = QImage::fromData(decoder.readAllStandardOutput(), "PNG");
            if (!image.isNull()) return {image, {}, {}};
        }
        if (decoder.state() != QProcess::NotRunning) {
            decoder.kill();
            decoder.waitForFinished(1000);
        }
        return {{}, {}, "Cannot decode this file. Check pdftoppm for PDF or FFmpeg for WebP."};
    }
    if (!QStringList{"jpg","jpeg","png","gif","bmp"}.contains(suffix))
        return {{}, {}, "No built-in preview for this file type."};
    QImageReader reader(path, suffix.toLatin1());
    reader.setAutoDetectImageFormat(false);
    reader.setAutoTransform(true);
    const auto size = reader.size();
    if (!size.isValid() || qint64(size.width()) * size.height() > 50000000)
        return {{}, {}, "Invalid image or larger than the 50 megapixel preview limit."};
    if (size.width() > 2560 || size.height() > 2560)
        reader.setScaledSize(size.scaled(2560, 2560, Qt::KeepAspectRatio));
    auto image = reader.read();
    if (image.isNull()) return {{}, {}, reader.errorString()};
    return {image, {}, {}};
}

void Preview::show(const QString &path, QWidget *parent, bool remote) {
    QDialog dialog(parent);
    dialog.resize(850, 560);
    dialog.setWindowTitle(QFileInfo(path).fileName());
    auto *box = new QVBoxLayout(&dialog);
    auto *status = label("Loading preview…", "muted");
    box->addWidget(status);
    auto *actions = new QHBoxLayout;
    box->addLayout(actions);
    auto *external = button("Open in default app");
    auto *close = button("Close");
    actions->addStretch();
    actions->addWidget(external);
    actions->addWidget(close);
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(external, &QPushButton::clicked, &dialog, [path, status] {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            status->setText("No application could open this file.");
    });
    const QFileInfo info(path);
    if (remote || info.isExecutable() || info.suffix().toLower() == "desktop") external->hide();
    QFutureWatcher<Preview> watcher;
    QObject::connect(&watcher, &QFutureWatcher<Preview>::finished, &dialog, [&] {
        const auto result = watcher.result();
        if (!result.error.isEmpty()) {
            status->setText(result.error);
            return;
        }
        status->setText(info.fileName() + "   ·   " + QLocale().formattedDataSize(info.size()));
        if (result.image.isNull()) {
            auto *text = new QPlainTextEdit;
            text->setReadOnly(true);
            text->setPlainText(result.text);
            box->insertWidget(1, text, 1);
            return;
        }
        if (info.suffix().toLower() == "pdf") status->setText(status->text() + "   ·   Page 1");
        auto *view = new QGraphicsView;
        auto *scene = new QGraphicsScene(view);
        scene->addPixmap(QPixmap::fromImage(result.image));
        view->setScene(scene);
        view->setRenderHint(QPainter::SmoothPixmapTransform);
        view->setDragMode(QGraphicsView::ScrollHandDrag);
        box->insertWidget(1, view, 1);
        auto fit = [view] { view->fitInView(view->sceneRect(), Qt::KeepAspectRatio); };
        QTimer::singleShot(0, view, fit);
        auto add = [&](QString title, QKeySequence key, auto callback) {
            auto *action = button(title);
            action->setToolTip(key.toString());
            actions->insertWidget(0, action);
            QObject::connect(action, &QPushButton::clicked, &dialog, callback);
            new QShortcut(key, &dialog, callback);
        };
        add("Fullscreen", Qt::Key_F, [&dialog, fit] {
            if (dialog.isFullScreen()) dialog.showNormal(); else dialog.showFullScreen();
            QTimer::singleShot(0, &dialog, fit);
        });
        add("Rotate", Qt::Key_R, [view] { view->rotate(90); });
        add("Fit", Qt::Key_0, fit);
        add("Zoom in", Qt::Key_Plus, [view] { view->scale(1.2, 1.2); });
        add("Zoom out", Qt::Key_Minus, [view] { view->scale(1/1.2, 1/1.2); });
        new QShortcut(Qt::Key_Escape, &dialog, [&dialog, fit] {
            if (!dialog.isFullScreen()) return dialog.reject();
            dialog.showNormal();
            QTimer::singleShot(0, &dialog, fit);
        });
    });
    watcher.setFuture(QtConcurrent::run(&Preview::load, path));
    dialog.exec();
}
