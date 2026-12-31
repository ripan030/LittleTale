#pragma once

#include <QCoreApplication>
#include <QMetaObject>
#include <QObject>
#include <QThreadPool>

#include <utility>

#include "ui/task_runner.h"

namespace littletales {

// Runs work on one worker thread and its result on the thread that created
// this object, which is the UI thread.
class QtTaskRunner final : public QObject, public ITaskRunner {
public:
    QtTaskRunner() { pool_.setMaxThreadCount(1); }

    void run(std::function<Done()> work) override {
        pool_.start([this, work = std::move(work)] {
            // Queued: the UI thread's event loop picks it up
            QMetaObject::invokeMethod(this, work(), Qt::QueuedConnection);
        });
    }

    // Call before destroying anything the work uses.
    void waitForDone() { pool_.waitForDone(); }

    // Waits, then runs the results still queued. For use on the UI thread once
    // its event loop has stopped, so that they are not lost.
    void finish() {
        waitForDone();
        QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
    }

private:
    QThreadPool pool_;
};

}  // namespace littletales
