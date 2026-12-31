//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#include <QFile>
#include <QSslSocket>
#include <QDir>
#include <QCoreApplication>
#include <QElapsedTimer>
#include "grumpyd.h"
#include "corewrapper.h"
#include "grumpyconf.h"
#include "databasedummy.h"
#include "databaseqtsqlite.h"
#include "user.h"
#include "syncableircsession.h"
#include "virtualscrollback.h"
#include "sleeper.h"
#include "session.h"
#include "listener.h"
#include "databaseqtsql.h"
#include "databaseqtpsql.h"
#include "databasebin.h"
#include "databasemigration.h"
#include "script_engine/grumpydscript.h"
#include "../libcore/core.h"
#include "../libcore/configuration.h"
#include "../libcore/eventhandler.h"
#include "../libgp/gp.h"

// How often we try to store what couldn't be stored before, in milliseconds
#define SAVE_INTERVAL 10000
// New messages are stored within this time, in milliseconds. These are lost if grumpyd crashes.
#define SAVE_DELAY 1000
// Maximum number of messages stored in one transaction and number of messages that are taken from one window at once
#define SAVE_TRANSACTION_SIZE 1000
#define SAVE_WINDOW_SIZE 200

using namespace GrumpyIRC;

Grumpyd *Grumpyd::grumpyd = nullptr;

QString Grumpyd::GetCFPath()
{
    return CONF->GetCertFilePath();
}

QString Grumpyd::GetDFPath()
{
    return CONF->GetDatafilePath();
}

QString Grumpyd::GetPathSSLCert()
{
    //! TODO load this from config
    return GetCFPath() + "server.crt";
}

QString Grumpyd::GetPathSSLKey()
{
    return GetCFPath() + "server.key";
}

bool Grumpyd::SSLIsAvailable()
{
    if (!QFile().exists(GetPathSSLKey()) || !QFile().exists(GetPathSSLCert()))
    {
        GRUMPY_ERROR("SSL not available because either SSL key or certificate couldn't be found");
        GRUMPY_ERROR("Certificate path: " + GetPathSSLCert());
        GRUMPY_ERROR("Key path: " + GetPathSSLKey());
        return false;
    }

    if (!QSslSocket::supportsSsl())
    {
        GRUMPY_ERROR("This system doesn't support SSL (missing OpenSSL libs)");
        return false;
    }

    return true;
}

Grumpyd::Grumpyd()
{
    running = true;
    grumpyd = this;
    this->listener = new Listener();
    this->listenerSSL = new Listener(true);
    this->tClean = new QTimer(this);
    connect(this->tClean, SIGNAL(timeout()), this, SLOT(MemoryCleanup()));
    this->tClean->start(10000);
    this->tSave = new QTimer(this);
    connect(this->tSave, SIGNAL(timeout()), this, SLOT(SaveUnsaved()));
}

Grumpyd::~Grumpyd()
{
    delete this->listenerSSL;
    delete this->listener;
}

void Grumpyd::Kill()
{
    foreach (User *user, User::UserInfo)
        user->Shutdown();

    // This is the last chance to store what is only in memory
    this->saveUnsaved(10000);
    int lost = 0;
    foreach (User *user, User::UserInfo)
    {
        foreach (VirtualScrollback *window, user->GetScrollbacks())
            lost += window->GetUnsavedCount();
    }
    if (lost)
        GRUMPY_ERROR("Unable to store " + QString::number(lost) + " messages, they will be missing in history");
}

DatabaseBackend *Grumpyd::GetBackend()
{
    return grumpyd->databaseBackend;
}

static DatabaseBackend *InstantiateStorage(QString type)
{
    if (type == "DatabaseDummy")
    {
        return new DatabaseDummy();
    }
    else if (type == "DatabaseLite")
    {
        if (!CONF->SQLite_Enabled)
            throw new Exception("Requested database type SQLite, which is not enabled - you need to install missing Qt libraries for support of SQLite", BOOST_CURRENT_FUNCTION);
        return new DatabaseQtSqlite();
    }
    else if (type == "DatabaseBin")
    {
        return new DatabaseBin();
    }
    else if (type == "DatabasePostgre")
    {
        if (!CONF->PSQL_Enabled)
            throw new Exception("Requested database type Postgre, which is not enabled - you need to install missing Qt libraries for support of Postgre", BOOST_CURRENT_FUNCTION);
        return new DatabaseQtPsql();
    }
    else
    {
        throw new Exception("Unknown database: " + type, BOOST_CURRENT_FUNCTION);
    }
}

void Grumpyd::Main()
{
    this->initScripts();
    DatabaseQtSQL::CheckDriver();
    GRUMPY_LOG("Loading storage: " + CONF->GetStorage());
    this->databaseBackend = InstantiateStorage(CONF->GetStorage());
    if (this->databaseBackend->IsFailed())
    {
        throw new Exception("Database backend failed to initialize: " + this->databaseBackend->GetLastErrorText(), BOOST_CURRENT_FUNCTION);
        return;
    }
    if (CONF->DBMaint)
    {
        GRUMPY_LOG("Performing database maintenance");
        this->databaseBackend->Maintenance();
        QCoreApplication::exit(0);
        return;
    }
    if (CONF->DBMove)
    {
        bool result;
        if (CONF->DBTarget == "psql")
            result = DatabaseMigration::SQLite2PSQL();
        else
            result = DatabaseMigration::PSQL2SQLite();
        QCoreApplication::exit(result ? 0 : 1);
        return;
    }
    this->databaseBackend->LoadRoles();
    this->databaseBackend->LoadUsers();
    this->databaseBackend->LoadWindows();
    this->databaseBackend->LoadSessions();
    this->databaseBackend->LoadText();
    this->tSave->start(SAVE_INTERVAL);
    GRUMPY_LOG("Starting listeners");
    if (!this->listener->listen(QHostAddress::Any, CONF->DefaultPort))
    {
        GRUMPY_ERROR("Unable to open listener on port " + QString::number(CONF->DefaultPort));
    }
    else
    {
        GRUMPY_LOG("Listener open on port " + QString::number(CONF->DefaultPort));
    }
    if (SSLIsAvailable())
    {
        if (!this->listenerSSL->listen(QHostAddress::Any, CONF->SecuredPort))
        {
            GRUMPY_ERROR("Unable to open listener (SSL) on port " + QString::number(CONF->SecuredPort));
        }
        else
        {
            GRUMPY_LOG("Listener (SSL) open on port " + QString::number(CONF->SecuredPort));
        }
    }
}

void Grumpyd::MemoryCleanup()
{
    Session::DeleteOffline();
}

void Grumpyd::SaveUnsaved()
{
    // Clients and servers can't wait until everything is stored, let them continue for a moment
    bool done = this->saveUnsaved(500);
    this->tSave->start(done ? SAVE_INTERVAL : 100);
}

void Grumpyd::ScheduleSave(bool now)
{
    // Don't try it with every message when database doesn't work, it can take a long time to fail
    if (!this->databaseBackend || this->saveFailed || !this->databaseBackend->IsConnected())
        return;
    if (now)
        this->SaveUnsaved();
    else if (this->tSave->interval() == SAVE_INTERVAL)
        this->tSave->start(SAVE_DELAY);
}

bool Grumpyd::saveBatch(const QElapsedTimer &time, int max_time, bool *more)
{
    *more = false;
    QList<VirtualScrollback*> windows;
    foreach (User *user, User::UserInfo)
    {
        foreach (VirtualScrollback *window, user->GetScrollbacks())
        {
            if (window->GetBatchSize())
                windows.append(window);
        }
    }
    if (windows.isEmpty())
        return true;

    QList<int> sizes;
    try
    {
        this->databaseBackend->BeginTransaction();
        int total = 0;
        foreach (VirtualScrollback *window, windows)
        {
            if (total >= SAVE_TRANSACTION_SIZE || time.hasExpired(max_time))
            {
                *more = true;
                break;
            }
            int size = window->StoreBatch(SAVE_WINDOW_SIZE);
            if (size < window->GetBatchSize())
                *more = true;
            sizes.append(size);
            total += size;
        }
        this->databaseBackend->CommitTransaction();
    } catch (Exception *ex)
    {
        GRUMPY_ERROR("Unable to store messages, will try again: " + ex->GetMessage());
        delete ex;
        this->databaseBackend->RollbackTransaction();
        return false;
    }
    for (int i = 0; i < sizes.size(); i++)
        windows.at(i)->BatchStored(sizes.at(i));
    return true;
}

bool Grumpyd::saveUnsaved(int max_time)
{
    this->saveFailed = true;
    if (!this->databaseBackend || !this->databaseBackend->Reconnect())
        return true;

    QElapsedTimer time;
    time.start();
    bool more = !this->saveSeparately;
    while (more)
    {
        if (!this->saveBatch(time, max_time, &more))
        {
            if (!this->databaseBackend->IsConnected())
                return true;
            this->saveSeparately = true;
            break;
        }
        if (more && time.hasExpired(max_time))
        {
            this->saveFailed = false;
            return false;
        }
    }

    // Everything else: new windows, networks and messages that can't be stored together with others
    bool failed = false;
    foreach (User *user, User::UserInfo)
    {
        foreach (VirtualScrollback *window, user->GetScrollbacks())
        {
            while (window->HasUnsaved())
            {
                // If database doesn't work there is no reason to hurry
                if (time.hasExpired(max_time))
                    return failed;
                if (!window->Save())
                {
                    failed = true;
                    break;
                }
            }
        }
        // Must be done after windows, these are referred to by a network
        foreach (SyncableIRCSession *session, user->GetSIRCSessions())
        {
            if (!session->HasUnsaved())
                continue;
            if (time.hasExpired(max_time))
                return failed;
            if (!session->Save())
                failed = true;
        }
    }
    this->saveSeparately = false;
    this->saveFailed = failed;
    return true;
}

void Grumpyd::initScripts()
{
    QString script_path = CONF->GetScriptPath();
    QDir script_dir(script_path);
    QList<QString> scripts = script_dir.entryList();
    foreach (QString name, scripts)
    {
        if (!name.toLower().endsWith(".js"))
            continue;
        QString source;
        QString file_path = script_path + QDir::separator() + name;
        QString error;
        QFile file(file_path);
        if (!file.open(QIODevice::ReadOnly))
        {
            GRUMPY_ERROR("Unable to read source code of " + file_path);
            continue;
        }
        source = QString(file.readAll());
        file.close();
        GrumpydScript *ex = new GrumpydScript();
        if (!ex->LoadSrc(name, source, &error))
        {
            // Problem of one script must not affect the others
            GRUMPY_ERROR("Unable to load script " + file_path + ": " + error);
            delete ex;
            continue;
        }
    }
}

