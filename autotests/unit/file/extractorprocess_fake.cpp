/*
    This file is part of the KDE Baloo Project
    SPDX-FileCopyrightText: 2023 Stefan Brüns <stefan.bruens@rwth-aachen.de>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <KCrash>
#include <QCoreApplication>
#include <QFile>
#include <QSocketNotifier>
#include <QTimer>

#include "baloodebug.h"
#include "extractor/commandpipe.h"

#include <signal.h>
#include <sys/resource.h>
#include <unistd.h> //for STDIN_FILENO

struct Context {
    using WorkerPipe = Baloo::Private::WorkerPipe;
    Context();

    void processOne();

    QSocketNotifier notifier;
    QFile input;
    QFile output;
    WorkerPipe worker;
    QVector<quint64> pendingIds;
};

Context::Context()
    : notifier(STDIN_FILENO, QSocketNotifier::Read)
    , worker(&input, &output)
{
    std::ignore = input.open(STDIN_FILENO, QIODevice::ReadOnly | QIODevice::Unbuffered);
    std::ignore = output.open(STDOUT_FILENO, QIODevice::WriteOnly | QIODevice::Unbuffered);

    QObject::connect(&notifier, //
                     &QSocketNotifier::activated,
                     &worker,
                     &WorkerPipe::processIdData);

    QObject::connect(&worker, //
                     &WorkerPipe::newDocumentIds,
                     &worker,
                     [this](const QVector<quint64> &ids) {
                         qCInfo(BALOO) << "[TEST] Processing" << ids << "...";
                         pendingIds = ids;
                         QTimer::singleShot(0, [this]() {
                             processOne();
                         });
                     });

    QObject::connect(&worker, &WorkerPipe::inputEnd, qApp, &QCoreApplication::quit);
}

void Context::processOne()
{
    using FileIndexStatus = Baloo::IndexResult::FileStatus;

    if (pendingIds.empty()) {
        worker.batchFinished();
        qCInfo(BALOO) << "[TEST] Processing done";
        return;
    }

    auto id = pendingIds.takeFirst();
    worker.urlStarted(QString::number(id));

    // The parent process will receive a siginfo_t structure with either
    // a si_code == CLD_EXITED, which is translated to QProcess::NormalExit,
    // or CLD_KILLED/CLD_DUMPED, which is translated to QProcess::CrashExit.
    if (id == 0) {
        // Use SIGTERM in place of SIGSEGV, to avoid crash notifications
        raise(SIGTERM);
    } else if (id == 1) {
        exit(1);
    } else if (id == 2) {
        exit(2);
    } else if (id < 100) {
        worker.urlProcessed(QString::number(id), false, FileIndexStatus::ErrorExtractionFailed);
    } else if (id < 200) {
        worker.urlProcessed(QString::number(id), true, FileIndexStatus::Successful);
    } else {
        worker.urlProcessed(QString::number(id), true, FileIndexStatus::Successful);
        qCInfo(BALOO) << "[TEST] ... waiting for event ...";
        return;
    }

    QTimer::singleShot(0, [this]() {
        processOne();
    });
}

int main(int argc, char* argv[])
{
    using Baloo::Private::WorkerPipe;

    // Disable writing core dumps, we may crash on purpose
    struct rlimit corelimit{0, 0};
    setrlimit(RLIMIT_CORE, &corelimit);
    // DrKonqi blocks the signal and causes timeout of the QSignalSpy
    KCrash::setDrKonqiEnabled(false);
    QCoreApplication app(argc, argv);

    Context context;

    return app.exec();
}
