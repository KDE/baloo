/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2016 Christian Ehrlicher <ch.ehrlicher@gmx.de>

    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include <QTest>
#include "positioncodec.h"
#include "positioninfo.h"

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
QVector<PositionInfo> createData(qsizetype elementCount, qsizetype positionsCount, qsizetype positionStep)
{
    QVector<PositionInfo> positions;
    positions.reserve(elementCount);
    for (int i = 0; i < elementCount; ++i) {
        quint64 docId = (i + 1) * 4711;
        PositionInfo info(docId);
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
    QTest::addColumn<QVector<PositionInfo>>("positions");
    QTest::addColumn<QByteArray>("data");

    auto addRow = [](const char name[], const QVector<PositionInfo> &positions, const QByteArray &data) {
        QTest::newRow(name) << positions << data;
    };
    addRow("empty", {}, "");
    addRow("1x1", {{0x1, {7}}}, "\x01\x00\x00\x00\x00\x00\x00\x00\x01\x07"_ba);
    addRow("2x1",
           {{0x1, {3}}, {0x2, {4}}},
           "\x01\x00\x00\x00\x00\x00\x00\x00\x01\x03"
           "\x02\x00\x00\x00\x00\x00\x00\x00\x01\x04"_ba);
    addRow("1x2", {{0x2345, {3, 8}}}, "\x45\x23\x00\x00\x00\x00\x00\x00\x02\x03\x05"_ba);
    addRow("1x3",
           {{0x12345, {3, 0x105, 0x8409}}},
           "\x45\x23\x01\x00\x00\x00\x00\x00"
           "\x03\x03\x82\x02\x84\x86\x02"_ba);
}

void PositionCodecTest::checkEncode()
{
    QFETCH(QVector<PositionInfo>, positions);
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

    QVector<PositionInfo> decodedData = PositionCodec::decode(ba);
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
