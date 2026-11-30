/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2016 Christian Ehrlicher <ch.ehrlicher@gmx.de>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "positioncodec.h"
#include "positioninfo.h"
#include "termpositioninfo.h"

#include <QTest>

using namespace Baloo;
using namespace Qt::StringLiterals;

class PositionCodecTest : public QObject
{
Q_OBJECT
public:
    PositionCodecTest() = default;
    ~PositionCodecTest() = default;

private Q_SLOTS:
    void checkEncode();
    void checkEncode_data();
    void checkEncodeDecode();
    void checkEncodeDecode_data();
    void benchmarkEncode();
    void benchmarkEncode_data();
    void benchmarkDecode();
    void benchmarkDecode_data();
};

QTEST_MAIN ( PositionCodecTest )

namespace
{
PositionDB::DocumentPositionInfo createData(qsizetype elementCount, qsizetype positionsCount, qsizetype positionStep)
{
    PositionDB::DocumentPositionInfo positions;
    positions.reserve(elementCount);
    for (int i = 0; i < elementCount; ++i) {
        auto term = QByteArray::number((i + 1) * 4711);
        TermPositionInfo info(term, {});
        info.positions.reserve(positionsCount);
        for (int j = 0; j < positionsCount; j++) {
            info.positions.append((j + 1) * positionStep);
        }
        positions.append(info);
    }
    return positions;
}
} // namespace <anonymous>

void PositionCodecTest::checkEncode_data()
{
    using DocumentPositionInfo = PositionDB::DocumentPositionInfo;
    QTest::addColumn<DocumentPositionInfo>("positions");
    QTest::addColumn<QByteArray>("data");

    auto addRow = [](const char name[], const DocumentPositionInfo &positions, const QByteArray &data) {
        QTest::newRow(name) << positions << data;
    };
    addRow("empty", {}, "");
    addRow("1x1",
           {{"t1", {7}}},
           "\x02\x00\x00\x00\x00\x00\x00\x00"
           "t1\x01\x07"_ba);
    addRow("2x1",
           {{"t1", {3}}, TermPositionInfo{"t2", {4}}},
           "\x02\x00\x00\x00\x00\x00\x00\x00"
           "t1\x01\x03"
           "\x02\x00\x00\x00\x00\x00\x00\x00"
           "t2\x01\x04"_ba);
    addRow("1x2",
           {{"t2345", {3, 8}}},
           "\x05\x00\x00\x00\x00\x00\x00\x00"
           "t2345\x02\x03\x05"_ba);
    addRow("1x3",
           {{"t12345", {3, 0x105, 0x8409}}},
           "\x06\x00\x00\x00\x00\x00\x00\x00"
           "t12345"
           "\x03\x03\x82\x02\x84\x86\x02"_ba);
}

void PositionCodecTest::checkEncode()
{
    QFETCH(PositionDB::DocumentPositionInfo, positions);
    QFETCH(QByteArray, data);

    const QByteArray ba = PositionCodec::encode(positions);

    QCOMPARE(ba, data);
}

void PositionCodecTest::checkEncodeDecode_data()
{
    QTest::addColumn<qsizetype>("elementCount");
    QTest::addColumn<qsizetype>("positionsCount");
    QTest::addColumn<qsizetype>("positionStep");

    QTest::newRow("100x3000_2") << qsizetype(100) << qsizetype(3000) << qsizetype(2);
    QTest::newRow("5000x10_1") << qsizetype(5000) << qsizetype(10) << qsizetype(1);
    QTest::newRow("200x30000_200") << qsizetype(5000) << qsizetype(10) << qsizetype(200);
}

void PositionCodecTest::checkEncodeDecode()
{
    QFETCH(qsizetype, elementCount);
    QFETCH(qsizetype, positionsCount);
    QFETCH(qsizetype, positionStep);

    const auto positions = createData(elementCount, positionsCount, positionStep);

    const QByteArray ba = PositionCodec::encode(positions);

    const auto decodedData = PositionCodec::decode(QByteArrayView(ba));
    QCOMPARE(decodedData, positions);
}

void PositionCodecTest::benchmarkEncode()
{
    QFETCH(qsizetype, elementCount);
    QFETCH(qsizetype, positionsCount);
    QFETCH(qsizetype, positionStep);

    const auto positions = createData(elementCount, positionsCount, positionStep);

    QBENCHMARK {
        PositionCodec::encode(positions);
    }
}

void PositionCodecTest::benchmarkEncode_data()
{
    checkEncodeDecode_data();
}

void PositionCodecTest::benchmarkDecode()
{
    QFETCH(qsizetype, elementCount);
    QFETCH(qsizetype, positionsCount);
    QFETCH(qsizetype, positionStep);

    const auto positions = createData(elementCount, positionsCount, positionStep);
    const auto data = PositionCodec::encode(positions);

    QBENCHMARK {
        PositionCodec::decode(data);
    }
}

void PositionCodecTest::benchmarkDecode_data()
{
    checkEncodeDecode_data();
}

#include "positioncodectest.moc"
