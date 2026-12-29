//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2018 - 2020

#ifndef DATABASEQTPSQL_H
#define DATABASEQTPSQL_H

#include "databaseqtsql.h"
#include <QElapsedTimer>

namespace GrumpyIRC
{
    class DatabaseQtPsql : public DatabaseQtSQL
    {
        public:
            DatabaseQtPsql();
            ~DatabaseQtPsql();
            QString GetType() override;
            void Maintenance_Specific() override;
            bool SupportsMultithreading() override { return true; };
            bool IsConnected() override;
            bool Reconnect() override;
        protected:
            void updateDB(unsigned int patch);
            void init() override;
            bool install() override;
        private:
            //! Last attempt to connect again failed
            bool connectionLost = false;
            //! Running if we should wait before next attempt to connect
            QElapsedTimer reconnectDelay;
    };
}

#endif // DATABASEQTPSQL_H
