/*
    This file is part of the KDE Baloo project.
    SPDX-FileCopyrightText: 2015 Vishesh Handa <vhanda@kde.org>

    SPDX-License-Identifier: LGPL-2.1-or-later
*/

#include "writetransaction.h"
#include "dbstate.h"
#include "database.h"
#include "idutils.h"

#include <QTest>
#include <QTemporaryDir>

using namespace Baloo;
using namespace Qt::StringLiterals;

class WriteTransactionTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void init() {
        dir = std::make_unique<QTemporaryDir>();
        db = std::make_unique<Database>(dir->path());
        QCOMPARE(db->open(Database::CreateDatabase), Database::OpenResult::Success);
    }

    void cleanup() {
        db.reset();
        dir.reset();
    }

    void testAddDocument();
    void testAddDocumentTwoDocuments();
    void testAddAndRemoveOneDocument();
    void testAddAndReplaceOneDocument();
    void testIdempotentDocumentChange();

    void testRemoveRecursively();
    void testDocumentId();
    void testTermPositions();
    void testTermPositionsUpdate();
    void testTermPositionsUpdate_data();
    void testTransactionAddDelete();
    void testTransactionAddDelete_data();
    void testTransactionReset();
private:
    std::unique_ptr<QTemporaryDir> dir;
    std::unique_ptr<Database> db;
};

void WriteTransactionTest::testAddDocument()
{
    Transaction tr(db.get(), Transaction::ReadWrite);

    const QString filePath(u"/file");
    QByteArray url = QFile::encodeName(filePath);
    quint64 id = 99;

    QCOMPARE(tr.hasDocument(id), false);

    Document doc;
    doc.setId(id);
    doc.setParentId(9999);
    doc.setUrl(url);
    doc.addTerm("a");
    doc.addTerm("ab");
    doc.addTerm("abc");
    doc.addTerm("power");
    doc.addFileNameTerm("link");
    doc.addXattrTerm("system");
    doc.setMTime(1);
    doc.setCTime(2);
    doc.setMimetype(u"t/p"_s);

    tr.addDocument(doc);
    tr.commit();

    Transaction tr2(db.get(), Transaction::ReadOnly);

    DBState state;
    state.postingDb = {{"a", {id}}, {"ab", {id}}, {"abc", {id}}, {"power", {id}}, {"system", {id}}, {"link", {id}}};
    state.positionDb = {};
    state.docTermsDb = {{id, {"a", "ab", "abc", "power"} }};
    state.docFileNameTermsDb = {{id, {"link"} }};
    state.docXAttrTermsDb = {{id, {"system"} }};
    state.docTimeDb = {{id, DocumentTimeDB::TimeInfo(1, 2)}};
    state.mtimeDb = {{1, id}};
    state.docDataDb = {{id, "{\"M\":\"t/p\"}"}};

    DBState actualState = DBState::fromTransaction(&tr2);
    QCOMPARE(actualState.postingDb, state.postingDb);
    QCOMPARE(actualState.positionDb, state.positionDb);
    QCOMPARE(actualState, state);
}

static Document createDocument(const QString &filePath,
                               quint32 mtime,
                               quint32 ctime,
                               const QVector<QByteArray> &terms,
                               const QVector<QByteArray> &fileNameTerms,
                               const QVector<QByteArray> &xattrTerms)
{
    Document doc;

    // Generate a unique file id. A monotonic counter is sufficient here.
    static quint64 fileid = 1;
    ++fileid;

    const QByteArray url = QFile::encodeName(filePath);
    doc.setId(fileid);
    doc.setParentId(9999);
    doc.setUrl(url);

    for (const QByteArray& term: terms) {
        doc.addTerm(term);
    }
    for (const QByteArray& term: fileNameTerms) {
        doc.addFileNameTerm(term);
    }
    for (const QByteArray& term: xattrTerms) {
        doc.addXattrTerm(term);
    }
    doc.setMTime(mtime);
    doc.setCTime(ctime);

    return doc;
}

void WriteTransactionTest::testAddDocumentTwoDocuments()
{
    const QString url1(u"/file1");
    const QString url2(u"/file2");

    Document doc1 = createDocument(url1, 5, 1, {"a", "abc", "dab"}, {"file1"}, {"X1"});
    Document doc2 = createDocument(url2, 6, 2, {"a", "abcd", "dab"}, {"file2"}, {"X2"});

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.addDocument(doc2);
        tr.commit();
    }

    Transaction tr(db.get(), Transaction::ReadOnly);

    quint64 id1 = doc1.id();
    quint64 id2 = doc2.id();

    DBState state;
    state.postingDb = {
        {"X1", {id1}},
        {"X2", {id2}},
        {"a", {id1, id2}},
        {"abc", {id1}},
        {"abcd", {id2}},
        {"dab", {id1, id2}},
        {"file1", {id1}},
        {"file2", {id2}},
    };
    state.positionDb = {};
    state.docTermsDb = {{id1, {"a", "abc", "dab"}}, {id2, {"a", "abcd", "dab"}}};
    state.docFileNameTermsDb = {{id1, {"file1"}}, {id2, {"file2"}}};
    state.docXAttrTermsDb = {{id1, {"X1"}}, {id2, {"X2"}}};
    state.docTimeDb = {{id1, DocumentTimeDB::TimeInfo(5, 1)}, {id2, DocumentTimeDB::TimeInfo(6, 2)}};
    state.mtimeDb = {{5, id1}, {6, id2}};

    DBState actualState = DBState::fromTransaction(&tr);
    QCOMPARE(actualState, state);
}

void WriteTransactionTest::testAddAndRemoveOneDocument()
{
    const QString url1(u"/file1");

    Document doc1 = createDocument(url1, 5, 1, {"a", "abc", "dab"}, {"file1"}, {});

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.commit();
    }
    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.removeDocument(doc1.id());
        tr.commit();
    }

    Transaction tr(db.get(), Transaction::ReadOnly);
    DBState actualState = DBState::fromTransaction(&tr);
    QCOMPARE(actualState, DBState{});
}

void WriteTransactionTest::testAddAndReplaceOneDocument()
{
    const QString url1(u"/file1");

    Document doc1 = createDocument(url1, 5, 1, {"a", "abc", "dab"}, {"file1"}, {});
    Document doc2 = createDocument(url1, 6, 2, {"a", "abc", "xxx"}, {"file1", "yyy"}, {});
    quint64 id = doc1.id();
    doc2.setId(id);

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.commit();
    }

    DBState state;
    state.postingDb = {{"a", {id}}, {"abc", {id}}, {"dab", {id}}, {"file1", {id}} };
    state.positionDb = {};
    state.docTermsDb = {{id, {"a", "abc", "dab"} }};
    state.docFileNameTermsDb = {{id, {"file1"} }};
    state.docXAttrTermsDb = {};
    state.docTimeDb = {{id, DocumentTimeDB::TimeInfo(5, 1)}};
    state.mtimeDb = {{5, id}};

    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState, state);
    }

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.replaceDocument(doc2, DocumentOperation::Everything);
        tr.commit();
    }

    state.postingDb = {{"a", {id}}, {"abc", {id}}, {"xxx", {id}}, {"file1", {id}}, {"yyy", {id}} };
    state.docTermsDb = {{id, {"a", "abc", "xxx"} }};
    state.docFileNameTermsDb = {{id, {"file1", "yyy"} }};
    state.docTimeDb = {{id, DocumentTimeDB::TimeInfo(6, 2)}};
    state.mtimeDb = {{6, id}};

    Transaction tr(db.get(), Transaction::ReadOnly);
    DBState actualState = DBState::fromTransaction(&tr);
    QCOMPARE(actualState, state);
}

void WriteTransactionTest::testRemoveRecursively()
{
    const QString url1(u"/file1");
    const QString dirPath(u"/dir");
    const QString url2(dirPath + u"/file1");

    Document doc1 = createDocument(url1, 5, 1, {"a", "abc", "dab"}, {"file1"}, {});
    Document doc2 = createDocument(dirPath, 5, 1, {"a"}, {"dir"}, {});
    Document doc3 = createDocument(url2, 5, 1, {"a", "abc", "dab"}, {"file1"}, {});
    doc3.setParentId(doc2.id());

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.addDocument(doc2);
        tr.addDocument(doc3);
        tr.commit();
    }
    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.removeRecursively(0);
        tr.commit();
    }

    Transaction tr(db.get(), Transaction::ReadOnly);
    DBState actualState = DBState::fromTransaction(&tr);
    QCOMPARE(actualState, DBState{});
}

void WriteTransactionTest::testDocumentId()
{
    const QString url1(u"/file1");

    Document doc1 = createDocument(url1, 5, 1, {"a", "abc", "dab"}, {"file1"}, {});

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.commit();
    }

    Transaction tr(db.get(), Transaction::ReadOnly);
    QCOMPARE(tr.documentId(doc1.url()), doc1.id());
}

void WriteTransactionTest::testTermPositions()
{
    const QString url1(u"/file1");
    const QString url2(u"/file2");
    const QString url3(u"/file3");

    Document doc1 = createDocument(url1, 5, 1, {"a", "abc", "dab"}, {"file1"}, {"X1", "C1"});
    quint64 id1 = doc1.id();
    Document doc2 = createDocument(url2, 5, 2, {"a", "abcd"}, {"file2"}, {"X2", "C1"});
    quint64 id2 = doc2.id();
    Document doc3 = createDocument(url3, 6, 3, {"dab"}, {"file3"}, {"X3", "C1", "C2"});
    quint64 id3 = doc3.id();

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.addDocument(doc2);
        tr.addDocument(doc3);
        tr.commit();
    }

    DBState state;
    state.postingDb = {
        {"C1", {id1, id2, id3}},
        {"C2", {id3}},
        {"X1", {id1}},
        {"X2", {id2}},
        {"X3", {id3}},
        {"a", {id1, id2}},
        {"abc", {id1}},
        {"abcd", {id2}},
        {"dab", {id1, id3}},
        {"file1", {id1}},
        {"file2", {id2}},
        {"file3", {id3}},
    };
    state.positionDb = {};
    state.docTermsDb = {{id1, {"a", "abc", "dab"}}, {id2, {"a", "abcd"}}, {id3, {"dab"}} };
    state.docFileNameTermsDb = {{id1, {"file1"}}, {id2, {"file2"}}, {id3, {"file3"}} };
    state.docXAttrTermsDb = {{id1, {"C1", "X1"}}, {id2, {"C1", "X2"}}, {id3, {"C1", "C2", "X3"}}};
    state.docTimeDb = {{id1, DocumentTimeDB::TimeInfo(5, 1)}, {id2, DocumentTimeDB::TimeInfo(5, 2)}, {id3, DocumentTimeDB::TimeInfo(6, 3)} };
    state.mtimeDb = {{5, id1}, {5, id2}, {6, id3} };

    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState, state);
    }

    Document doc1_clone = doc1; // save state for later reset

    for (auto pos : {1, 3, 6}) {
        doc1.addPositionTerm("a", pos);
    }
    for (auto pos : {2, 4, 5}) {
        doc1.addPositionTerm("abc", pos);
    }
    for (auto pos : {12, 14, 15}) {
        doc1.addPositionTerm("dab", pos);
    }
    for (auto pos : {11, 12}) {
        doc3.addPositionTerm("dab", pos);
    }
    for (auto pos : {1, 3}) {
        doc3.addXattrPositionTerm("C1", pos);
    }
    for (auto pos : {2, 5}) {
        doc3.addXattrPositionTerm("C2", pos);
    }
    state.positionDb[id1] = {
        TermPositionInfo("a", {1, 3, 6}),
        TermPositionInfo("abc", {2, 4, 5}),
        TermPositionInfo("dab", {12, 14, 15}),
    };
    state.positionDb[id3] = {
        TermPositionInfo("dab", {11, 12}),
        TermPositionInfo("C1", {1, 3}),
        TermPositionInfo("C2", {2, 5}),
    };

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.replaceDocument(doc1, DocumentOperation::Everything);
        tr.replaceDocument(doc3, DocumentOperation::Everything);
        tr.commit();
    }
    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState.postingDb, state.postingDb);
        QCOMPARE(actualState.positionDb, state.positionDb);
        QCOMPARE(actualState, state);
    }

    for (auto pos : {11, 12}) { // extend
        doc1.addPositionTerm("abc", pos);
    }
    for (auto pos : {16, 17}) { // extend, make sure positions for doc3 are kept
        doc1.addPositionTerm("dab", pos);
    }
    for (auto pos : {7, 8, 9}) { // add positions
        doc2.addPositionTerm("a", pos);
    }
    for (auto pos : {7, 8, 9}) { // add new term with positions
        doc2.addPositionTerm("abc", pos);
    }

    Document doc2_clone = doc2; // save state for later reset
    doc2.addPositionTerm("abcd", 500); // add position for existing term

    state.postingDb["abc"] = {id1, id2};
    state.docTermsDb[id2] = {{"a", "abc", "abcd"}};
    state.positionDb[id1] = {
        TermPositionInfo("a", {1, 3, 6}),
        TermPositionInfo("abc", {2, 4, 5, 11, 12}),
        TermPositionInfo("dab", {12, 14, 15, 16, 17}),
    };
    state.positionDb[id2] = {
        TermPositionInfo("a", {7, 8, 9}),
        TermPositionInfo("abc", {7, 8, 9}),
        TermPositionInfo("abcd", {500}),
    };

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.replaceDocument(doc1, DocumentOperation::Everything);
        tr.replaceDocument(doc2, DocumentOperation::Everything);
        tr.commit();
    }
    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState, state);
    }

    // Reset some positions of doc1
    for (auto pos : {2, 4, 5, 11, 12}) { // keep "abc"
        doc1_clone.addPositionTerm("abc", pos);
    }
    for (auto pos : {12, 14, 17}) { // remove 15, 16 from dab
        doc1_clone.addPositionTerm("dab", pos);
    }
    state.positionDb[id1] = {
        TermPositionInfo("abc", {2, 4, 5, 11, 12}),
        TermPositionInfo("dab", {12, 14, 17}),
    };
    state.positionDb[id2] = {
        TermPositionInfo("a", {7, 8, 9}),
        TermPositionInfo("abc", {7, 8, 9}),
    };

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.replaceDocument(doc1_clone, DocumentOperation::Everything);
        tr.replaceDocument(doc2_clone, DocumentOperation::Everything);
        tr.commit();
    }
    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState.postingDb, state.postingDb);
        QCOMPARE(actualState.positionDb, state.positionDb);
        QCOMPARE(actualState, state);
    }
}

void WriteTransactionTest::testTermPositionsUpdate()
{
    // Base fixture
    Document doc1 = createDocument(u"/file1"_s, 5, 1, {"abc"}, {}, {});
    Document doc2 = createDocument(u"/file2"_s, 5, 2, {"abcd"}, {}, {});

    const quint64 id1 = 33;
    doc1.setId(id1);
    const quint64 id2 = 44;
    doc2.setId(id2);

    Document doc1_base = doc1;

    doc1.addPositionTerm("a", 1);
    doc1.addXattrPositionTerm("X1", 1);
    doc1.addXattrPositionTerm("C1", 3);
    doc1.addXattrPositionTerm("C2", 4);

    doc2.addPositionTerm("a", 2);
    doc2.addXattrPositionTerm("X2", 3);
    doc2.addXattrPositionTerm("C1", 5);
    doc2.addXattrPositionTerm("C2", 6);

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.addDocument(doc2);
        tr.commit();
    }

    DBState state;
    state.postingDb = {
        {"C1", {id1, id2}},
        {"C2", {id1, id2}},
        {"X1", {id1}},
        {"X2", {id2}},
        {"a", {id1, id2}},
        {"abc", {id1}},
        {"abcd", {id2}},
    };
    state.docTermsDb = {{id1, {"a", "abc"}}, {id2, {"a", "abcd"}}};
    state.positionDb[id1] = {
        TermPositionInfo("a", {1}),
        TermPositionInfo("C1", {3}),
        TermPositionInfo("C2", {4}),
        TermPositionInfo("X1", {1}),
    };
    state.positionDb[id2] = {
        TermPositionInfo("a", {2}),
        TermPositionInfo("C1", {5}),
        TermPositionInfo("C2", {6}),
        TermPositionInfo("X2", {3}),
    };
    state.docXAttrTermsDb = {{id1, {"C1", "C2", "X1"}}, {id2, {"C1", "C2", "X2"}}};
    state.docTimeDb = {{id1, DocumentTimeDB::TimeInfo(5, 1)}, {id2, DocumentTimeDB::TimeInfo(5, 2)}};
    state.mtimeDb = {{5, id1}, {5, id2}};

    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState, state);
    }
    // qDebug() << "Base done";
    // End of base fixture

    using Update = QMap<QByteArray, TermPositionInfo::PositionList>;
    using TermPositionInfoList = QList<TermPositionInfo>;
    using TermPostingList = QMap<QByteArray, PostingList>;
    using PostingTerms = QMap<quint64, QList<QByteArray>>;
    QFETCH(Update, update);
    QFETCH(DocumentOperations, operations);
    QFETCH(TermPositionInfoList, expectedPositions);
    QFETCH(TermPostingList, expectedPostings);
    QFETCH(PostingTerms, expectedTerms);
    QFETCH(PostingTerms, expectedXattrTerms);

    doc1 = doc1_base;
    for (const auto [term, positions] : update.asKeyValueRange()) {
        if (term.isLower()) {
            for (auto pos : positions) {
                doc1.addPositionTerm(term, pos);
            }
        } else {
            for (auto pos : positions) {
                doc1.addXattrPositionTerm(term, pos);
            }
        }
    }

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.replaceDocument(doc1, operations);
        tr.commit();
    }

    state.positionDb[id1] = expectedPositions;
    state.postingDb = expectedPostings;
    state.docTermsDb = expectedTerms;
    state.docXAttrTermsDb = expectedXattrTerms;
    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState.positionDb, state.positionDb);
        QCOMPARE(actualState.postingDb, state.postingDb);
        QCOMPARE(actualState, state);
    }
}

void WriteTransactionTest::testTermPositionsUpdate_data()
{
    using Update = QMap<QByteArray, TermPositionInfo::PositionList>;
    using TermPositionInfoList = QList<TermPositionInfo>;
    using TermPostingList = QMap<QByteArray, PostingList>;
    using PostingTerms = QMap<quint64, QList<QByteArray>>;
    QTest::addColumn<Update>("update");
    QTest::addColumn<DocumentOperations>("operations");
    QTest::addColumn<TermPositionInfoList>("expectedPositions");
    QTest::addColumn<TermPostingList>("expectedPostings");
    QTest::addColumn<PostingTerms>("expectedTerms");
    QTest::addColumn<PostingTerms>("expectedXattrTerms");

    QTest::addRow("nothing") << Update{} //
        << DocumentOperations{} //
        << TermPositionInfoList{{"a", {1}}, {"C1", {3}}, {"C2", {4}}, {"X1", {1}}}
        << TermPostingList{
            {"C1", {33, 44}},
            {"C2", {33, 44}},
            {"X1", {33}},
            {"X2", {44}},
            {"a", {33, 44}},
            {"abc", {33}},
            {"abcd", {44}},
        }
        << PostingTerms{{33, {"a", "abc"}}, {44, {"a", "abcd"}}}
        << PostingTerms{{33, {"C1", "C2", "X1"}}, {44, {"C1", "C2", "X2"}}};

    QTest::addRow("remove docterm positions") << Update{} //
        << DocumentOperations{DocumentOperation::DocumentTerms} //
        << TermPositionInfoList{{"C1", {3}}, {"C2", {4}}, {"X1", {1}}}
        << TermPostingList{
            {"C1", {33, 44}},
            {"C2", {33, 44}},
            {"X1", {33}},
            {"X2", {44}},
            {"a", {44}},
            {"abc", {33}},
            {"abcd", {44}},
        }
        << PostingTerms{{33, {"abc"}}, {44, {"a", "abcd"}}}
        << PostingTerms{{33, {"C1", "C2", "X1"}}, {44, {"C1", "C2", "X2"}}};

    QTest::addRow("remove xattr positions") << Update{} //
        << DocumentOperations{DocumentOperation::XAttrTerms} //
        << TermPositionInfoList{{"a", {1}}}
        << TermPostingList{
            {"C1", {44}},
            {"C2", {44}},
            {"X2", {44}},
            {"a", {33, 44}},
            {"abc", {33}},
            {"abcd", {44}},
        }
        << PostingTerms{{33, {"a", "abc"}}, {44, {"a", "abcd"}}}
        << PostingTerms{{44, {"C1", "C2", "X2"}}};

    QTest::addRow("update xattr positions") //
        << Update{{"C1", {7, 9}}, {"C2", {8}}} //
        << DocumentOperations{DocumentOperation::XAttrTerms} //
        << TermPositionInfoList{{"a", {1}}, {"C1", {7, 9}}, {"C2", {8}}}
        << TermPostingList{
            {"C1", {33, 44}},
            {"C2", {33, 44}},
            {"X2", {44}},
            {"a", {33, 44}},
            {"abc", {33}},
            {"abcd", {44}},
        }
        << PostingTerms{{33, {"a", "abc"}}, {44, {"a", "abcd"}}}
        << PostingTerms{{33, {"C1", "C2"}}, {44, {"C1", "C2", "X2"}}};
}

void WriteTransactionTest::testIdempotentDocumentChange()
{
    const QString url1(u"/file1");

    Document doc1 = createDocument(url1, 5, 1, {"a", "abc", "dab"}, {"file1"}, {});
    Document doc2 = createDocument(url1, 5, 1, {"a", "abcd", "dab"}, {"file1"}, {});
    quint64 id = doc1.id();
    doc2.setId(doc1.id());

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.commit();
    }

    DBState state;
    state.postingDb = {{"a", {id}}, {"abc", {id}}, {"dab", {id}}, {"file1", {id}} };
    state.positionDb = {};
    state.docTermsDb = {{id, {"a", "abc", "dab"} }};
    state.docFileNameTermsDb = {{id, {"file1"} }};
    state.docXAttrTermsDb = {};
    state.docTimeDb = {{id, DocumentTimeDB::TimeInfo(5, 1)}};
    state.mtimeDb = {{5, id}};

    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState, state);
    }

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.replaceDocument(doc2, DocumentOperation::Everything);
        tr.replaceDocument(doc2, DocumentOperation::Everything);
        tr.commit();
    }

    state.postingDb = {{"a", {id}}, {"abcd", {id}}, {"dab", {id}}, {"file1", {id}} };
    state.docTermsDb = {{id, {"a", "abcd", "dab"} }};

    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState, state);
    }
}

void WriteTransactionTest::testTransactionAddDelete()
{
    // Base fixture
    Document doc1 = createDocument(u"/file1"_s, 5, 1, {"abc"}, {}, {"X1"});
    Document doc2 = createDocument(u"/file2"_s, 5, 2, {"abcd"}, {}, {"X2"});

    const quint64 id1 = 33;
    doc1.setId(id1);
    const quint64 id2 = 44;
    doc2.setId(id2);

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.addDocument(doc2);
        tr.commit();
    }

    DBState state;
    state.postingDb = {
        {"X1", {id1}},
        {"X2", {id2}},
        {"abc", {id1}},
        {"abcd", {id2}},
    };
    state.docTermsDb = {{id1, {"abc"}}, {id2, {"abcd"}}};
    state.docXAttrTermsDb = {{id1, {"X1"}}, {id2, {"X2"}}};
    state.docTimeDb = {{id1, DocumentTimeDB::TimeInfo(5, 1)}, {id2, DocumentTimeDB::TimeInfo(5, 2)}};
    state.mtimeDb = {{5, id1}, {5, id2}};

    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState, state);
    }
    // qDebug() << "Base done";
    // End of base fixture

    using Update = QMap<QByteArray, TermPositionInfo::PositionList>;
    QFETCH(Update, update);
    QFETCH(DocumentOperations, operations);

    for (const auto [term, positions] : update.asKeyValueRange()) {
        if (term.isLower()) {
            for (auto pos : positions) {
                doc1.addPositionTerm(term, pos);
            }
        } else {
            for (auto pos : positions) {
                doc1.addXattrPositionTerm(term, pos);
            }
        }
    }
    doc2.addPositionTerm("a", 1);
    doc2.addPositionTerm("abcd", 2);

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.replaceDocument(doc1, operations);
        tr.replaceDocument(doc2, DocumentOperation::DocumentTerms);
        tr.removeDocument(doc1.id());
        tr.commit();
    }

    state.postingDb = {{"X2", {id2}}, {"a", {id2}}, {"abcd", {id2}}};
    state.docTermsDb = {{id2, {"a", "abcd"}}};
    state.docXAttrTermsDb = {{id2, {"X2"}}};
    state.docTimeDb = {{id2, DocumentTimeDB::TimeInfo(5, 2)}};
    state.mtimeDb = {{5, id2}};
    state.positionDb[id2] = {
        TermPositionInfo("a", {1}),
        TermPositionInfo("abcd", {2}),
    };
    {
        Transaction tr(db.get(), Transaction::ReadOnly);
        DBState actualState = DBState::fromTransaction(&tr);
        QCOMPARE(actualState.postingDb, state.postingDb);
        QCOMPARE(actualState.positionDb, state.positionDb);
        QCOMPARE(actualState, state);
    }
}

void WriteTransactionTest::testTransactionAddDelete_data()
{
    using Update = QMap<QByteArray, TermPositionInfo::PositionList>;
    QTest::addColumn<Update>("update");
    QTest::addColumn<DocumentOperations>("operations");

    QTest::addRow("nothing") << Update{} << DocumentOperations{};

    QTest::addRow("add docterm positions") //
        << Update{{"a", {7, 9}}, {"abc", {8}}} //
        << DocumentOperations{DocumentOperation::DocumentTerms};

    QTest::addRow("add xattr positions") //
        << Update{{"C1", {7, 9}}, {"C2", {8}}} //
        << DocumentOperations{DocumentOperation::XAttrTerms};

    QTest::addRow("add positions") //
        << Update{{"a", {4}}, {"abc", {5}}, {"C1", {7, 9}}, {"C2", {8}}} //
        << (DocumentOperation::DocumentTerms | DocumentOperation::XAttrTerms);
}

void WriteTransactionTest::testTransactionReset()
{
    const QString url1(u"/file1");

    Document doc1 = createDocument(url1, 0, 1, {"a", "abc", "dab"}, {"file1"}, {});

    {
        Transaction tr(db.get(), Transaction::ReadWrite);
        tr.addDocument(doc1);
        tr.commit();
    }

    Transaction tr(db.get(), Transaction::ReadWrite);
    for (int i = 0; i < 3; i++) {
        doc1.setMTime(i);
        tr.replaceDocument(doc1, DocumentOperation::DocumentTime);
        if (i % 2) {
            tr.commit();
            tr.reset(Transaction::ReadWrite);
        }
    }
    tr.commit();
}

QTEST_MAIN(WriteTransactionTest)

#include "writetransactiontest.moc"
