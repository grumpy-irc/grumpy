//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2026 - 2027

#include <QtTest>
#include <QDataStream>
#include <QTcpSocket>
#include <QTimer>
#include "../../libgp/gp.h"

typedef QHash<QString, QVariant> Hash;

//! Makes the internal functions available for tests
class TestGP : public libgp::GP
{
    public:
        TestGP() : libgp::GP(new QTcpSocket()) {}
        Hash Decode(const QByteArray &data) { return this->packetFromRawBytes(data, 0); }
        //! Process data as if they were received from network
        void Receive(const QByteArray &data) { this->processIncoming(data); }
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

//! Complete packet with a header
static QByteArray packet(const QByteArray &data, char compression = 0)
{
    return number(static_cast<quint32>(data.size())) + QByteArray(1, compression) + data;
}

static QByteArray command(int id, const QString &text = "")
{
    Hash parameters;
    parameters.insert("text", text);
    Hash hash;
    hash.insert("type", GP_TYPE_SYSTEM);
    hash.insert("cid", id);
    hash.insert("parameters", parameters);
    return packet(encode(hash));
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
        void testReceive();
        void testReceiveManyPackets();
        void testReceiveAfterClose();
        void testCompression();
        void testCompressionLimit();
        void testKeepAlive();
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
    // Much deeper, but still not enough to overflow the stack if there was no limit
    QByteArray list = number(9) + number(1);
    QByteArray hash = number(28) + itemHeader();
    QByteArray map = number(8) + itemHeader();
    QVERIFY(gp.Decode(itemHeader() + list.repeated(1000)).isEmpty());
    QVERIFY(gp.Decode(itemHeader() + hash.repeated(1000)).isEmpty());
    QVERIFY(gp.Decode(itemHeader() + map.repeated(1000)).isEmpty());
    QVERIFY(gp.Decode(itemHeader() + QByteArray(list + map + hash).repeated(300)).isEmpty());
}

void GPTest::testReceive()
{
    QByteArray data;
    QStringList expected;
    for (int i = 0; i < 20; i++)
    {
        QString text = QString("x").repeated(i * 7);
        data += command(i, text);
        expected << QString::number(i) + text;
    }
    // Result must be same no matter how were the data split
    foreach (int block, QList<int>() << 1 << 2 << 3 << 4 << 5 << 6 << 7 << 64 << 100 << 1000 << data.size())
    {
        TestGP gp;
        QStringList result;
        connect(&gp, &libgp::GP::Event_IncomingCommand, [&](gp_command_t id, Hash parameters) { result << QString::number(id) + parameters["text"].toString(); });
        for (int i = 0; i < data.size(); i += block)
            gp.Receive(data.mid(i, block));
        QCOMPARE(result, expected);
        QCOMPARE(gp.IsReceiving(), false);
        QCOMPARE(gp.GetPacketsRecv(), 20ull);
    }
}

void GPTest::testReceiveManyPackets()
{
    // Packets must not be processed recursively, otherwise remote peer could overflow the stack and use all memory.
    // This is checked using a position in the stack, which has to be same for every packet. Don't increase the number
    // of packets, it's low so that this test is harmless even if it fails.
    TestGP gp;
    QList<quintptr> positions;
    connect(&gp, &libgp::GP::Event_IncomingCommand, [&](gp_command_t, Hash) {
        volatile char here = 0;
        positions << reinterpret_cast<quintptr>(&here);
    });
    gp.Receive(command(1).repeated(1000));
    QCOMPARE(positions.size(), 1000);
    QCOMPARE(positions.last(), positions.first());
}

void GPTest::testReceiveAfterClose()
{
    foreach (QByteArray data, QList<QByteArray>() << packet("") << packet("broken") << packet(QByteArray(100, 0), 10) << number(0xffffffff) + QByteArray(1, 0))
    {
        TestGP gp;
        int count = 0, errors = 0;
        connect(&gp, &libgp::GP::Event_IncomingCommand, [&](gp_command_t, Hash) { count++; });
        connect(&gp, &libgp::GP::Event_ConnectionFailed, [&](QString, int) { errors++; });
        gp.Receive(command(1) + data + command(2) + data);
        QCOMPARE(count, 1);
        QCOMPARE(errors, 1);
    }

    // Closed by a handler
    TestGP gp;
    int count = 0;
    connect(&gp, &libgp::GP::Event_IncomingCommand, [&](gp_command_t, Hash) { count++; gp.Disconnect(); });
    gp.Receive(command(1).repeated(3));
    QCOMPARE(count, 1);
}

void GPTest::testCompression()
{
    Hash hash;
    hash.insert("type", GP_TYPE_SYSTEM);
    hash.insert("cid", 1);
    // Larger than a buffer that is used to uncompress the data and not easy to compress
    QByteArray bytes;
    // This must be unsigned, overflow of int is undefined and GCC makes an endless loop of it
    for (quint32 i = 0; i < 300000; i++)
        bytes.append(static_cast<char>((i * 7919) >> (i % 11)));
    Hash parameters;
    parameters.insert("bytes", bytes);
    hash.insert("parameters", parameters);
    QByteArray data = encode(hash);
    QByteArray wrong_size = qCompress(data);
    wrong_size.replace(0, 4, number(1));

    foreach (QByteArray compressed, QList<QByteArray>() << qCompress(data) << qCompress(data, 1) << qCompress(data, 9) << wrong_size)
    {
        TestGP gp;
        QList<QByteArray> result;
        connect(&gp, &libgp::GP::Event_IncomingCommand, [&](gp_command_t, Hash p) { result << p["bytes"].toByteArray(); });
        gp.Receive(packet(compressed, 6) + command(1));
        QCOMPARE(result.size(), 2);
        QVERIFY(result[0] == bytes);
        QCOMPARE(gp.GetBytesRcvd(), static_cast<unsigned long long>(data.size() + command(1).size() + GP_HEADER_SIZE));
    }

    QByteArray compressed = qCompress(data);
    QByteArray damaged = compressed;
    damaged[damaged.size() / 2] = static_cast<char>(damaged[damaged.size() / 2] ^ 0xff);
    foreach (QByteArray broken, QList<QByteArray>() << "abcd" << "abcdefghijk" << compressed.left(5) << compressed.left(compressed.size() / 2)
                                                    << compressed.left(compressed.size() - 1) << damaged << QByteArray(1000, 0))
    {
        TestGP gp;
        int count = 0, errors = 0;
        connect(&gp, &libgp::GP::Event_IncomingCommand, [&](gp_command_t, Hash) { count++; });
        connect(&gp, &libgp::GP::Event_ConnectionFailed, [&](QString, int) { errors++; });
        gp.Receive(packet(broken, 6) + command(1));
        QCOMPARE(count, 0);
        QCOMPARE(errors, 1);
    }
}

void GPTest::testCompressionLimit()
{
    Hash hash;
    hash.insert("type", GP_TYPE_SYSTEM);
    hash.insert("cid", 1);
    // These bytes are never used, they only make the packet larger. Don't make it much larger than the limit, so that
    // this test is harmless even if it fails.
    hash.insert("x", QByteArray(11 * 1024 * 1024, 0));
    QByteArray data = encode(hash);
    QByteArray compressed = qCompress(data);
    QVERIFY(compressed.size() < 100000);
    QByteArray wrong_size = compressed;
    wrong_size.replace(0, 4, number(100));
    quint32 size = static_cast<quint32>(data.size());

    TestGP default_limit;
    foreach (quint32 limit, QList<quint32>() << default_limit.MaxUncompressedSize << size - 1 << size)
    {
        foreach (QByteArray content, QList<QByteArray>() << compressed << wrong_size)
        {
            TestGP gp;
            int count = 0, errors = 0;
            connect(&gp, &libgp::GP::Event_IncomingCommand, [&](gp_command_t, Hash) { count++; });
            connect(&gp, &libgp::GP::Event_ConnectionFailed, [&](QString, int) { errors++; });
            gp.MaxUncompressedSize = limit;
            gp.Receive(packet(content, 6));
            QCOMPARE(count, limit < size ? 0 : 1);
            QCOMPARE(errors, limit < size ? 1 : 0);
        }
    }
}

//! Number of timers that are used by GP to find out if the other side is alive
static int activeTimers(const libgp::GP &gp)
{
    int result = 0;
    foreach (QTimer *timer, gp.findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly))
    {
        if (timer->isActive())
            result++;
    }
    return result;
}

void GPTest::testKeepAlive()
{
    // Server never calls Connect, but it needs to check the client as well
    TestGP server;
    QCOMPARE(activeTimers(server), 0);
    server.ResolveSignals();
    QCOMPARE(activeTimers(server), 1);
    server.Disconnect();
    QCOMPARE(activeTimers(server), 0);

    TestGP broken;
    broken.ResolveSignals();
    broken.Receive(packet("broken"));
    QCOMPARE(activeTimers(broken), 0);
}

QTEST_GUILESS_MAIN(GPTest)

#include "tst_gptest.moc"
