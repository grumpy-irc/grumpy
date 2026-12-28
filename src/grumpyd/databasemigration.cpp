//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2020

#include "grumpyd.h"
#include "databasebackend.h"
#include "databasemigration.h"
#include "databaseqtsqlite.h"
#include "databaseqtpsql.h"
#include "grumpyconf.h"
#include "../libcore/eventhandler.h"
#include "../libcore/core.h"

using namespace GrumpyIRC;

bool DatabaseMigration::SQLite2PSQL()
{
    GRUMPY_LOG("Migrating database from SQLite backend to PostgreSQL...");
    if (!CONF->SQLite_Enabled)
    {
        GRUMPY_ERROR("Qt driver for SQLite is not available");
        return false;
    }
    // Check this before we open the source, both of them would be using the same file
    if (!checkTarget("DatabaseQtPsql", "DatabasePostgre"))
        return false;
    DatabaseQtSqlite source;
    return DatabaseMigration::migrate(&source);
}

bool DatabaseMigration::PSQL2SQLite()
{
    GRUMPY_LOG("Migrating database from PostgreSQL backend to SQLite...");
    if (!CONF->PSQL_Enabled)
    {
        GRUMPY_ERROR("Qt driver for PostgreSQL is not available");
        return false;
    }
    if (!checkTarget("DatabaseQtSqlite", "DatabaseLite"))
        return false;
    DatabaseQtPsql source;
    return DatabaseMigration::migrate(&source);
}

bool DatabaseMigration::checkTarget(const QString &type, const QString &storage)
{
    DatabaseBackend *target = Grumpyd::GetBackend();
    if (target->GetType() != type)
    {
        GRUMPY_ERROR("Grumpyd must be configured to use the target database, set storage to " + storage + " in configuration file, refer to "
                     "https://github.com/grumpy-irc/grumpy/wiki/Grumpyd for more help");
        return false;
    }
    if (target->GetUserCount() > 0)
    {
        GRUMPY_ERROR("Target database already contains some user accounts, make sure target database is empty");
        return false;
    }
    return true;
}

bool DatabaseMigration::migrate(DatabaseQtSQL *source)
{
    if (source->IsFailed())
    {
        GRUMPY_ERROR("Unable to open source database: " + source->GetLastErrorText());
        return false;
    }
    if (source->GetUserCount() == 0)
    {
        GRUMPY_ERROR("Source database contains no user accounts, there is nothing to migrate");
        return false;
    }

    QString error;
    // Type of target was already checked
    if (!static_cast<DatabaseQtSQL*>(Grumpyd::GetBackend())->CopyFrom(source, &error))
    {
        GRUMPY_ERROR("DB migration failed, target database was not changed: " + error);
        return false;
    }
    GRUMPY_LOG("DB migration finished successfully");
    return true;
}
