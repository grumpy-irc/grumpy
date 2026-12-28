//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2026

#include <QtTest>
#include <QDataStream>
#include <QTcpSocket>
#include "../../libgp/gp.h"

typedef QHash<QString, QVariant> Hash;

//! Makes the internal functions available for tests
class TestGP : public libgp::GP
{
    public:
        TestGP() : libgp::GP(new QTcpSocket()) {}
        Hash Decode(const QByteArray &data) { return this->packetFromRawBytes(data, 0); }
};

static QByteArray encode(const Hash &data)
{
    QByteArray result;
    QDataStream stream(&result, QIODevice::WriteOnly);
    GP_INIT_DS(stream);
    stream << data;
    return result;
}

//! Beginning of a packet with 1 item, type and data of item must follow
static QByteArray itemHeader()
{
    QByteArray result;
    QDataStream stream(&result, QIODevice::WriteOnly);
    GP_INIT_DS(stream);
    stream << quint32(1) << QString("x");
    return result;
}

static QByteArray number(quint32 value)
{
    QByteArray result;
    QDataStream stream(&result, QIODevice::WriteOnly);
    stream << value;
    return result;
}

static QVariant nestedList(int depth)
{
    QVariant result(1);
    for (int i = 0; i < depth; i++)
        result = QVariant(QList<QVariant>() << result);
    return result;
}

static QVariant nestedHash(int depth)
{
    QVariant result(1);
    for (int i = 0; i < depth; i++)
    {
        Hash hash;
        hash.insert("x", result);
        result = QVariant(hash);
    }
    return result;
}

class GPTest : public QObject
{
        Q_OBJECT

    private Q_SLOTS:
        void testDecodeTypes();
        void testDecodeInvalid();
        void testDecodeDepth();
};

void GPTest::testDecodeTypes()
{
    Hash hash;
    hash.insert("invalid", QVariant());
    hash.insert("bool", QVariant(true));
    hash.insert("int", QVariant(-5));
    hash.insert("uint", QVariant(4000000000u));
    hash.insert("longlong", QVariant(static_cast<qlonglong>(-5000000000LL)));
    hash.insert("ulonglong", QVariant(static_cast<qulonglong>(18446744073709551615ULL)));
    hash.insert("double", QVariant(1.25));
    hash.insert("char", QVariant(QChar('@')));
    hash.insert("string", QVariant(QString::fromUtf8("P\xc5\x99\xc3\xadli\xc5\xa1")));
    hash.insert("empty string", QVariant(QString("")));
    hash.insert("string list", QVariant(QStringList() << "a" << "" << "b"));
    hash.insert("bytes", QVariant(QByteArray("\x00\xff\x01", 3)));
    hash.insert("date", QVariant(QDate(2026, 12, 28)));
    hash.insert("time", QVariant(QTime(12, 30, 15, 123)));
    hash.insert("local time", QVariant(QDateTime(QDate(2026, 12, 28), QTime(12, 30, 15, 123))));
    hash.insert("utc time", QVariant(QDateTime(QDate(2026, 12, 28), QTime(12, 30, 15), Qt::UTC)));
    hash.insert("invalid time", QVariant(QDateTime()));
    hash.insert("list", QVariant(QList<QVariant>() << 1 << "a" << QVariant() << QVariant(QList<QVariant>())));
    QMap<QString, QVariant> map;
    map.insert("a", 1);
    map.insert("b", QVariant(QStringList() << "c"));
    hash.insert("map", QVariant(map));
    Hash nested;
    nested.insert("", QVariant(Hash()));
    nested.insert("map", QVariant(map));
    hash.insert("hash", QVariant(nested));

    TestGP gp;
    Hash result = gp.Decode(encode(hash));
    QCOMPARE(result.size(), hash.size());
    foreach (QString key, hash.keys())
    {
        QVERIFY2(result.contains(key), qPrintable(key));
        QVERIFY2(result[key].userType() == hash[key].userType(), qPrintable(key));
        QVERIFY2(result[key] == hash[key], qPrintable(key));
    }
    QCOMPARE(result["local time"].toDateTime().timeSpec(), Qt::LocalTime);
    QCOMPARE(result["utc time"].toDateTime().timeSpec(), Qt::UTC);
    QVERIFY(gp.Decode(encode(Hash())).isEmpty());
}

void GPTest::testDecodeInvalid()
{
    TestGP gp;
    Hash hash;
    hash.insert("a", QVariant(QList<QVariant>() << 1 << "text" << QVariant(QStringList() << "b") << QDateTime::currentDateTime()));
    QByteArray valid = encode(hash);
    QCOMPARE(gp.Decode(valid), hash);
    // Incomplete data
    for (int size = 0; size < valid.size(); size++)
        QVERIFY2(gp.Decode(valid.left(size)).isEmpty(), qPrintable(QString::number(size)));
    // Containers that claim to be larger than remaining data: map, list, list of strings and hash
    foreach (quint32 type, QList<quint32>() << 8 << 9 << 11 << 28)
    {
        foreach (quint32 count, QList<quint32>() << 1 << 1000000 << 0x7fffffff << 0xfffffffd << 0xffffffff)
            QVERIFY(gp.Decode(itemHeader() + number(type) + number(count)).isEmpty());
        QCOMPARE(gp.Decode(itemHeader() + number(type) + number(0)).size(), 1);
    }
    QVERIFY(gp.Decode(number(0xfffffffd)).isEmpty());
    // Types that aren't used by protocol: bit array, url, color, image, user type
    foreach (quint32 type, QList<quint32>() << 13 << 17 << 67 << 70 << 127 << 1024 << 0xffffffff)
        QVERIFY(gp.Decode(itemHeader() + number(type) + QByteArray(100, 0)).isEmpty());
}

void GPTest::testDecodeDepth()
{
    TestGP gp;
    // Packet itself is the first level
    foreach (QVariant value, QList<QVariant>() << nestedList(31) << nestedHash(31))
    {
        Hash hash;
        hash.insert("x", value);
        QCOMPARE(gp.Decode(encode(hash)), hash);
    }
    foreach (QVariant value, QList<QVariant>() << nestedList(32) << nestedHash(32))
    {
        Hash hash;
        hash.insert("x", value);
        QVERIFY(gp.Decode(encode(hash)).isEmpty());
    }
    // This would overflow the stack
    QByteArray list = number(9) + number(1);
    QByteArray hash = number(28) + itemHeader();
    QByteArray map = number(8) + itemHeader();
    QVERIFY(gp.Decode(itemHeader() + list.repeated(500000)).isEmpty());
    QVERIFY(gp.Decode(itemHeader() + hash.repeated(500000)).isEmpty());
    QVERIFY(gp.Decode(itemHeader() + map.repeated(500000)).isEmpty());
    QVERIFY(gp.Decode(itemHeader() + QByteArray(list + map + hash).repeated(200000)).isEmpty());
}

QTEST_GUILESS_MAIN(GPTest)

#include "tst_gptest.moc"
