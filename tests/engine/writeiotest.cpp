/*
    This file is part of the KDE Baloo Project
    SPDX-FileCopyrightText: 2014-2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <QDebug>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QDir>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QCommandLineOption>

#include "database.h"
#include "document.h"
#include "transaction.h"
#include "tests/file/util.h"

using namespace Qt::StringLiterals;

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    QCommandLineParser parser;
    parser.addPositionalArgument(u"num"_s, u"The number of terms."_s);
    parser.addOption({{u"p"_s, u"position"_s}, u"Add positional information"_s});
    parser.addOption({{u"d"_s}, u"Number of documents"_s, u"documents"_s, u"1"_s});
    parser.addOption({{u"s"_s}, u"Maximum transaction size (number of documents)"_s, u"size"_s, u"50000"_s});
    parser.addOption({{u"r"_s}, u"Transaction size for removal (0 == skip)"_s, u"size"_s, u"0"_s});
    parser.addHelpOption();
    parser.process(app);

    QStringList args = parser.positionalArguments();
    if (args.size() != 1) {
        parser.showHelp(1);
    }

    const bool addPositions = parser.isSet(u"p"_s);
    const uint documentCount = parser.value(u"d"_s).toUInt();
    const uint transactionSize = parser.value(u"s"_s).toUInt();
    const uint removalSize = parser.value(u"r"_s).toUInt();

    QTemporaryDir tempDir;
    tempDir.setAutoRemove(false);

    Baloo::Database db(tempDir.path());
    db.open(Baloo::Database::CreateDatabase);

    qDebug() << "DB created, path:" << tempDir.path();
    printIOUsage();
    qDebug() << "Now creating the documents";

    int size = args.first().toInt();

    Baloo::Transaction tr(db, Baloo::Transaction::ReadWrite);

    uint transactionCounter{0};
    for (uint d = 0; d < documentCount; d++) {
        Baloo::Document doc;
        for (int i = 0; i < size; i++) {
            QByteArray term = "t" + QByteArray::number(i);
            term.truncate(3 + (i % 8));

            if (addPositions) {
                doc.addPositionTerm(term, i);
            } else {
                doc.addTerm(term);
            }
        }
        doc.setParentId(1);
        doc.setId(d + 1);
        doc.setUrl("/dummy" + QByteArray::number(d + 1));
        tr.addDocument(doc);
        if (++transactionCounter >= transactionSize) {
            if (auto ok = tr.commit(); !ok) {
                qDebug() << "Commit failed";
                exit(1);
            } else {
                qDebug() << "Commit OK";
            }
            tr.reset(Baloo::Transaction::ReadWrite);
            transactionCounter = 0;
        }
    }

    auto ok = tr.commit();
    qDebug() << (ok ? "Commit OK" : "Commit failed");

    printIOUsage();

    int dbSize = 0;
    QDir dbDir(tempDir.path());
    for (const QFileInfo& file : dbDir.entryInfoList(QDir::Files)) {
        qDebug() << file.fileName() << file.size() / 1024 << "kb";
        dbSize += file.size();

    }
    qDebug() << "Database Size:" << dbSize / 1024 << "kb";

    if (removalSize > 0) {
        transactionCounter = 0;
        qDebug() << "Removing the documents again";
        tr.reset(Baloo::Transaction::ReadWrite);

        for (uint d = 0; d < documentCount; d++) {
            tr.removeDocument(d + 1);
            if (++transactionCounter >= removalSize) {
                if (auto ok = tr.commit(); !ok) {
                    qDebug() << "Commit failed";
                    exit(1);
                } else {
                    qDebug() << "Commit OK";
                }
                tr.reset(Baloo::Transaction::ReadWrite);
                transactionCounter = 0;
            }
        }

        if (auto ok = tr.commit(); !ok) {
            qDebug() << "Commit failed";
        } else {
            qDebug() << "Commit OK";
        }

        printIOUsage();
    }
}
