/*
    This file is part of the KDE Baloo Project
    SPDX-FileCopyrightText: 2021 Stefan Brüns <stefan.bruens@rwth-aachen.de>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <QCoreApplication>
#include <QFile>
#include <QSocketNotifier>
#include <QTimer>

#include "baloodebug.h"
#include "extractor/commandpipe.h"

#include <unistd.h> //for STDIN_FILENO

using namespace Qt::StringLiterals;

struct Context {
    using WorkerPipe = Baloo::Private::WorkerPipe;
    Context();

    void processOne();

    QSocketNotifier inputNotifier;
    QFile input;
    QFile output;
    WorkerPipe worker;
    QVector<quint64> pendingIds;
    bool indexFast = false;
    bool waiting = false;
};

Context::Context()
    : inputNotifier(STDIN_FILENO, QSocketNotifier::Read)
    , worker(&input, &output)
{
    std::ignore = input.open(STDIN_FILENO, QIODevice::ReadOnly | QIODevice::Unbuffered);
    std::ignore = output.open(STDOUT_FILENO, QIODevice::WriteOnly | QIODevice::Unbuffered);

    QObject::connect(&inputNotifier, &QSocketNotifier::activated,
                     &worker, &WorkerPipe::processIdData);

    QObject::connect(&worker, &WorkerPipe::inputEnd, qApp, []() {
        qCInfo(BALOO) << "[TEST] Pipe closed, exiting";
        QCoreApplication::quit();
    });

    QObject::connect( //
        &worker,
        &WorkerPipe::newDocumentIds,
        &worker,
        [this](const QVector<quint64> &ids) {
            qCInfo(BALOO) << "[TEST] Processing" << ids << "...";
            pendingIds = ids;
            QTimer::singleShot(0, [this]() {
                processOne();
            });
        });

    QObject::connect( //
        &worker,
        &WorkerPipe::indexSpeed,
        &worker,
        [this](Baloo::Private::IndexSpeed speed) {
            qCInfo(BALOO) << "[TEST] Speed changed:" << static_cast<int>(speed);
            indexFast = speed == Baloo::Private::IndexSpeed::Fast ? true : false;
            if (waiting) {
                QTimer::singleShot(0, [this]() {
                    processOne();
                });
                waiting = false;
            }
        });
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
    qCInfo(BALOO) << "[TEST] Processing" << id;

    const auto url = (indexFast ? u"F_"_s : u"S_"_s) + QString::number(id);
    worker.urlStarted(url);
    worker.urlProcessed(url, true, FileIndexStatus::Successful);

    if (id >= 2000) {
        waiting = true;
        qCInfo(BALOO) << "[TEST] ... waiting for event ...";
        return;
    }

    QTimer::singleShot(0, [this]() {
        processOne();
    });
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    Context context;

    return app.exec();
}
