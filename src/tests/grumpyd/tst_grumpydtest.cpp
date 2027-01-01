//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2027

#include <QtTest>
#include <QtSql>
#include <QTemporaryDir>
#include "../../grumpyd/corewrapper.h"
#include "../../grumpyd/databaseqtsqlite.h"
#include "../../grumpyd/gdeventhandler.h"
#include "../../grumpyd/grumpyconf.h"
#include "../../grumpyd/grumpyd.h"
#include "../../grumpyd/scrollbackfactory.h"
#include "../../grumpyd/security.h"
#include "../../grumpyd/user.h"
#include "../../grumpyd/virtualscrollback.h"
#include "../../libcore/configuration.h"
#include "../../libcore/core.h"

using namespace GrumpyIRC;

// Number of messages that are loaded from database to memory when grumpyd starts
#define LOADED_ITEMS 50

//! These tests run the real grumpyd with SQLite database in a temporary folder
class GrumpydTest : public QObject
{
        Q_OBJECT

    private Q_SLOTS:
        void initTestCase();
        void init();
        void cleanup();
        void testInstall();
        void testHistory();
        void testEmptyWindow();

    private:
        bool start();
        void stop();
        //! Returns first column of results, this uses a separate connection to database
        QStringList query(const QString &sql);
        VirtualScrollback *createWindow(const QString &name);
        VirtualScrollback *getWindow(const QString &name);
        void write(VirtualScrollback *window, int first, int last);
        //! Checks that window contains exactly these messages in this order
        bool contains(VirtualScrollback *window, int first, int last);

        QTemporaryDir dir;
        Grumpyd *daemon = nullptr;
};

bool GrumpydTest::start()
{
    try
    {
        this->daemon = new Grumpyd();
        this->daemon->Main();
        return true;
    } catch (Exception *ex)
    {
        qWarning() << "Unable to start grumpyd:" << ex->GetMessage();
        delete ex;
        return false;
    }
}

void GrumpydTest::stop()
{
    if (!this->daemon)
        return;
    // This stores everything what is only in memory
    this->daemon->Kill();
    // Forget everything that would be gone with the process
    foreach (User *user, User::UserInfo)
    {
        foreach (VirtualScrollback *window, user->GetScrollbacks())
            delete window;
        delete user;
    }
    User::UserInfo.clear();
    Role::Roles.clear();
    VirtualScrollback::SetLastID(1);
    delete Grumpyd::GetBackend();
    QSqlDatabase::removeDatabase("grumpyd_sqlite");
    delete this->daemon;
    this->daemon = nullptr;
}

QStringList GrumpydTest::query(const QString &sql)
{
    QStringList result;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "test");
        db.setDatabaseName(this->dir.path() + "/sqlite.dat");
        if (!db.open())
            qWarning() << "Unable to open database:" << db.lastError().text();
        QSqlQuery q(db);
        if (!q.exec(sql))
            qWarning() << "Query failed:" << q.lastError().text();
        while (q.next())
            result << q.value(0).toString();
    }
    QSqlDatabase::removeDatabase("test");
    return result;
}

VirtualScrollback *GrumpydTest::createWindow(const QString &name)
{
    VirtualScrollback *window = static_cast<VirtualScrollback*>(Core::GrumpyCore->NewScrollback(nullptr, name, ScrollbackType_Channel));
    window->SetOwner(User::UserInfo.first());
    window->Store();
    return window;
}

VirtualScrollback *GrumpydTest::getWindow(const QString &name)
{
    foreach (User *user, User::UserInfo)
    {
        foreach (VirtualScrollback *window, user->GetScrollbacks())
        {
            if (window->GetTarget() == name)
                return window;
        }
    }
    return nullptr;
}

void GrumpydTest::write(VirtualScrollback *window, int first, int last)
{
    libircclient::User user;
    user.SetNick("nick");
    user.SetIdent("ident");
    user.SetHost("host");
    for (int i = first; i <= last; i++)
        window->InsertText(ScrollbackItem("message " + QString::number(i), ScrollbackItemType_Message, user));
}

bool GrumpydTest::contains(VirtualScrollback *window, int first, int last)
{
    QList<ScrollbackItem> items = window->GetItems();
    if (items.size() != last - first + 1)
    {
        qWarning() << "There are" << items.size() << "messages instead of" << last - first + 1;
        return false;
    }
    for (int i = 0; i < items.size(); i++)
    {
        ScrollbackItem item = items.at(i);
        // Messages are numbered from 0 and so are their IDs
        if (item.GetText() != "message " + QString::number(first + i) || item.GetID() != static_cast<scrollback_id_t>(first + i))
        {
            qWarning() << "Wrong message" << item.GetText() << "ID" << item.GetID() << "instead of" << first + i;
            return false;
        }
        if (item.GetType() != ScrollbackItemType_Message || item.GetUser().GetNick() != "nick" || item.GetUser().GetIdent() != "ident" || item.GetUser().GetHost() != "host")
        {
            qWarning() << "Wrong type or user of message" << first + i;
            return false;
        }
    }
    return true;
}

void GrumpydTest::initTestCase()
{
    QVERIFY2(QSqlDatabase::isDriverAvailable("QSQLITE"), "SQLite driver of Qt is not installed");
    QVERIFY(this->dir.isValid());
    CONF = new GrumpyConf();
    CONF->Stdout = true;
    // Any free port
    CONF->DefaultPort = 0;
    CoreWrapper::GrumpyCore = new Core();
    CoreWrapper::GrumpyCore->SetSystemEventHandler(new GDEventHandler());
    CoreWrapper::GrumpyCore->InstallFactory(new ScrollbackFactory());
    CoreWrapper::GrumpyCore->InitCfg(this->dir.path());
    CONF->SetStorage("DatabaseLite");
    CONF->SetDatafilePath(this->dir.path() + "/");
    CONF->SetCertFilePath(this->dir.path() + "/");
    CONF->SetScriptPath(this->dir.path() + "/");
    CoreWrapper::GrumpyCore->GetConfiguration()->SetValue("max_scrollback_size", LOADED_ITEMS);
}

void GrumpydTest::init()
{
    // Every test starts with a new database
    QFile::remove(this->dir.path() + "/sqlite.dat");
    CONF->Init = false;
    QVERIFY(this->start());
}

void GrumpydTest::cleanup()
{
    this->stop();
}

void GrumpydTest::testInstall()
{
    QVERIFY(CONF->Init);
    QCOMPARE(this->query("SELECT value FROM meta WHERE key = 'version';"), QStringList() << QString::number(GRUMPYD_SCHEMA_VERSION));
    QVERIFY(User::UserInfo.isEmpty());

    // Everything must be still there after a restart
    User::CreateUser("user", "password", Role::Roles["admin"]);
    user_id_t id = User::UserInfo.first()->GetID();
    QVERIFY(User::UserInfo.first()->StorageSet("key", QByteArray("\x00\xff", 2)));
    this->stop();
    CONF->Init = false;
    QVERIFY(this->start());
    QVERIFY(!CONF->Init);
    QCOMPARE(User::UserInfo.size(), 1);
    User *user = User::UserInfo.first();
    QCOMPARE(user->GetID(), id);
    QCOMPARE(user->GetName(), QString("user"));
    QCOMPARE(user->GetPassword(), QString("password"));
    QCOMPARE(user->GetRole(), Role::Roles["admin"]);
    QCOMPARE(user->StorageGet("key"), QByteArray("\x00\xff", 2));
}

void GrumpydTest::testHistory()
{
    User::CreateUser("user", "password", Role::Roles["user"]);
    VirtualScrollback *window = this->createWindow("#channel");
    this->write(window, 0, 119);
    QVERIFY(this->contains(window, 0, 119));

    // Messages used to be lost after a restart and their IDs were used again
    for (int next = 120; next < 123; next++)
    {
        this->stop();
        QVERIFY(this->start());
        window = this->getWindow("#channel");
        QVERIFY(window);
        QVERIFY(this->contains(window, next - LOADED_ITEMS, next - 1));
        QCOMPARE(window->GetLastID(), static_cast<scrollback_id_t>(next));

        // Older messages are only in database
        QList<QVariant> backlog = window->FetchBacklog(static_cast<scrollback_id_t>(next - LOADED_ITEMS), 1000);
        QCOMPARE(backlog.size(), next - LOADED_ITEMS);
        for (int i = 0; i < backlog.size(); i++)
        {
            ScrollbackItem item(backlog.at(i).toHash());
            QCOMPARE(item.GetID(), static_cast<scrollback_id_t>(i));
            QCOMPARE(item.GetText(), QString("message " + QString::number(i)));
        }

        this->write(window, next, next);
        QVERIFY(this->contains(window, next - LOADED_ITEMS, next));
    }
    this->stop();
    QCOMPARE(this->query("SELECT count(1) FROM scrollback_items;"), QStringList() << "123");
    QCOMPARE(this->query("SELECT count(DISTINCT item_id) FROM scrollback_items;"), QStringList() << "123");
}

void GrumpydTest::testEmptyWindow()
{
    User::CreateUser("user", "password", Role::Roles["user"]);
    this->createWindow("#empty");
    this->stop();
    QVERIFY(this->start());
    VirtualScrollback *window = this->getWindow("#empty");
    QVERIFY(window);
    QVERIFY(window->GetItems().isEmpty());
    QCOMPARE(window->GetLastID(), static_cast<scrollback_id_t>(0));
    this->write(window, 0, 0);
    this->stop();
    QVERIFY(this->start());
    window = this->getWindow("#empty");
    QVERIFY(window);
    QVERIFY(this->contains(window, 0, 0));
}

QTEST_GUILESS_MAIN(GrumpydTest)

#include "tst_grumpydtest.moc"
