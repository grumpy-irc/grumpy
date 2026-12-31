//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#ifndef GRUMPYD_H
#define GRUMPYD_H

#include <QString>
#include "../libcore/exception.h"
#include "listener.h"
#include <QObject>
#include <QTimer>
#include <QElapsedTimer>

namespace GrumpyIRC
{
    class DatabaseBackend;

    class Grumpyd : public QObject
    {
            Q_OBJECT
        public:
            static QString GetCFPath();
            static QString GetDFPath();
            static QString GetPathSSLCert();
            static QString GetPathSSLKey();
            static DatabaseBackend *GetBackend();
            static bool SSLIsAvailable();
            static Grumpyd *grumpyd;

            Grumpyd();
            ~Grumpyd();
            void Kill();
            //! Called when there are new messages for database, they are stored within a moment together with all others
            //! \param now store them immediately, because there is too many of them
            void ScheduleSave(bool now);

        public slots:
            void Main();
            //! Executed by timer - deletes sessions of clients that are disconnected
            void MemoryCleanup();
            //! Executed by timer - reconnect to database if needed and store everything what couldn't be stored before
            void SaveUnsaved();

        private:
            void initScripts();
            //! Returns false if there is something left because the time is up
            bool saveUnsaved(int max_time);
            //! Store messages of all windows in one transaction, returns false if it failed, nothing is stored in that case
            //! \param more set to true if there is something left, because there is a limit for one transaction
            bool saveBatch(const QElapsedTimer &time, int max_time, bool *more);
            //! Last attempt to store something failed, it's repeated only from time to time
            bool saveFailed = false;
            //! Transaction with many messages failed, so we need to store them separately in order to find which one is wrong
            bool saveSeparately = false;
            DatabaseBackend *databaseBackend = nullptr;
            QTimer *tClean;
            QTimer *tSave;
            Listener *listener;
            Listener *listenerSSL;
            bool running;

    };
}

#endif // GRUMPYD_H
