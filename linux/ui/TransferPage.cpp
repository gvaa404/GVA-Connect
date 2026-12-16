#include "TransferPage.h"
#include "Style.h"
#include <QDesktopServices>
#include <QFileInfo>
#include <QHeaderView>
#include <QProgressBar>
#include <QTextDocument>
#include <QTreeWidget>
#include <QUrl>

using namespace Ui;
using namespace Files;

namespace {
QString bytes(qint64 value) { return QLocale().formattedDataSize(value, 1); }

QString status(const Job &job) {
    switch (job.state) {
    case Job::Queued: return "Queued";
    case Job::Active: return "Transferring";
    case Job::Paused: return "Paused";
    case Job::Verifying: return "Verifying";
    case Job::Complete: return "Verified";
    case Job::Failed: return "Failed";
    case Job::Cancelled: return "Cancelled";
    }
    return {};
}
}

TransferPage::TransferPage(QWidget *parent) : QWidget(parent) {
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(12);
    auto *header = new QHBoxLayout;
    header->addWidget(label("Session queue", "section"));
    header->addStretch();
    header->addWidget(clear = button("Clear finished"));
    box->addLayout(header);
    rows = new QTreeWidget;
    rows->setAccessibleName("Transfers in this session");
    rows->setRootIsDecorated(false);
    rows->setHeaderLabels({"File", "Direction", "Progress", "Speed", "Status"});
    rows->header()->setStretchLastSection(false);
    rows->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 5; ++i) rows->setColumnWidth(i, i == 4 ? 123 : 108);
    box->addWidget(rows, 1);
    detail = label("Use Files to upload or download from a connected device.", "muted");
    detail->setWordWrap(true);
    box->addWidget(detail);
    bar = new QProgressBar;
    bar->setFixedHeight(7);
    bar->setTextVisible(false);
    bar->setAccessibleName("Active transfer progress");
    bar->setValue(0);
    box->addWidget(bar);
    auto *actions = new QHBoxLayout;
    actions->addWidget(pause = button("Pause"));
    actions->addWidget(cancel = button("Cancel"));
    actions->addWidget(retry = button("Retry"));
    actions->addStretch();
    actions->addWidget(reveal = button("Open folder", "Files"));
    box->addLayout(actions);
    auto *bottom = new QHBoxLayout;
    bottom->addWidget(incoming = label("No peer activity", "muted"), 1);
    incoming->setWordWrap(true);
    bottom->addWidget(stopSharing = button("Stop sharing"));
    box->addLayout(bottom);
    connect(rows, &QTreeWidget::itemSelectionChanged, this, &TransferPage::controls);
    connect(pause, &QPushButton::clicked, this, [this] {
        if (queue && queue->current() >= 0)
            queue->pause(queue->jobs()[queue->current()].state != Job::Paused);
    });
    connect(cancel, &QPushButton::clicked, this, [this] { if (queue) queue->cancel(selected()); });
    connect(retry, &QPushButton::clicked, this, [this] {
        if (queue && !queue->retry(selected())) detail->setText("Cannot retry. Clear the finished queue and try again.");
    });
    connect(clear, &QPushButton::clicked, this, [this] {
        if (queue && queue->busy()) return;
        if (queue) queue->clear();
        rows->clear();
        latest.clear();
        controls();
        updateSummary();
    });
    connect(reveal, &QPushButton::clicked, this, [this] {
        if (!queue || selected() < 0) return;
        const auto file = queue->jobs().at(selected()).local;
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(file).absolutePath())))
            detail->setText("Cannot open this folder.");
    });
    connect(stopSharing, &QPushButton::clicked, this, [this] { if (session) session->unshare(); });
    controls();
}

void TransferPage::attach(Transfers *jobs, Channel *channel) {
    queue = jobs;
    session = channel;
    rows->clear();
    latest.clear();
    incoming->setText("No peer activity");
    connect(queue, &Transfers::changed, this, &TransferPage::updateJob);
    connect(queue, &Transfers::idle, this, &TransferPage::controls);
    connect(session, &Channel::incoming, this, [this](QString path, QString mode, qint64 offset,
                                                       qint64 size, QString state) {
        QString verb = mode == "read" ? "Peer download" : mode == "write" ? "Peer upload" : "Peer stream";
        incoming->setText(QString("%1   ·   %2   ·   %3 / %4   ·   %5")
                          .arg(verb, path.section('/', -1), bytes(offset), bytes(size), state));
    });
    connect(session, &Channel::shareChanged, this, [this] {
        incoming->setText("No peer activity");
        controls();
    });
    connect(session, &Channel::closed, this, [this] {
        queue.clear();
        session.clear();
        incoming->setText("Device disconnected");
        controls();
        updateSummary();
    });
    controls();
    updateSummary();
}

void TransferPage::updateJob(int index) {
    if (!queue) return;
    auto *row = rows->topLevelItem(index);
    if (!row) row = new QTreeWidgetItem(rows);
    const auto &job = queue->jobs()[index];
    const auto name = job.remote.section('/', -1);
    row->setText(0, name);
    row->setToolTip(0, Qt::convertFromPlainText(job.remote));
    row->setText(1, job.direction == Job::Upload ? "Upload" : job.direction == Job::Download ? "Download" : "Preview");
    const int pct = job.state == Job::Complete ? 100 : job.size ? int(100.0 * job.done / job.size) : 0;
    row->setText(2, QString::number(pct) + "%");
    row->setText(3, job.rate ? bytes(job.rate) + "/s" : "—");
    row->setText(4, status(job));
    row->setToolTip(4, job.error.isEmpty() ? job.checksum : description(job.error));
    if (job.state == Job::Complete || job.state == Job::Failed || job.state == Job::Cancelled)
        latest = status(job) + "   ·   " + name;
    if (queue->current() == index) bar->setValue(pct);
    if (!rows->currentItem() || (job.state == Job::Active && !job.done)) rows->setCurrentItem(row);
    controls();
    updateSummary();
}

int TransferPage::selected() const { return rows->indexOfTopLevelItem(rows->currentItem()); }

void TransferPage::controls() {
    const auto index = selected();
    const bool selectedJob = queue && index >= 0 && index < queue->jobs().size();
    const auto *job = selectedJob ? &queue->jobs()[index] : nullptr;
    const bool active = job && queue->current() == index;
    pause->setEnabled(active && (job->state == Job::Active || job->state == Job::Paused));
    pause->setText(active && job->state == Job::Paused ? "Resume" : "Pause");
    pause->setAccessibleName(pause->text());
    cancel->setEnabled(job && (job->state == Job::Queued || pause->isEnabled()));
    retry->setEnabled(job && job->direction != Job::Preview &&
                      (job->state == Job::Failed || job->state == Job::Cancelled));
    reveal->setEnabled(job && job->direction == Job::Download && job->state == Job::Complete);
    clear->setEnabled(rows->topLevelItemCount() && (!queue || !queue->busy()));
    bar->setVisible(queue && queue->busy());
    stopSharing->setVisible(session && session->sharing());
    if (!job) {
        detail->setText(queue ? "Select files on the peer to start a transfer." : "Connect a device to transfer files.");
    } else if (!job->error.isEmpty()) {
        detail->setText(description(job->error));
    } else {
        QString info = bytes(job->done) + " of " + bytes(job->size);
        if (job->state == Job::Active && job->rate > 0)
            info += "   ·   About " + QString::number((job->size - job->done) / job->rate) + " s left";
        if (job->state == Job::Complete) info += "   ·   SHA-256 verified";
        detail->setText(info);
    }
}

void TransferPage::updateSummary() {
    QString text = "No active transfers";
    if (queue && queue->current() >= 0) {
        const auto &job = queue->jobs()[queue->current()];
        text = status(job) + "   ·   " + bytes(job.done) + " / " + bytes(job.size);
    }
    emit summary(text, latest);
}
