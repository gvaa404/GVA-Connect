#pragma once
#include "Storage.h"
#include <QFutureWatcher>
#include <QtConcurrentRun>

namespace Files {
// At most one disk operation per direction. The job owns its file handles
// independently of the window, so disconnecting can drop its completion safely.
template<typename Work, typename Done>
void runIo(QObject *owner, Work work, Done done) {
    auto *watcher = new QFutureWatcher<Result>(owner);
    QObject::connect(watcher, &QFutureWatcher<Result>::finished, owner, [watcher, done] {
        watcher->deleteLater();
        done(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(std::move(work)));
}
}
