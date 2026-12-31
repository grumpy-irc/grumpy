//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#ifndef VIRTUALSCROLLBACK_H
#define VIRTUALSCROLLBACK_H

#include "../libcore/scrollback.h"

namespace GrumpyIRC
{
    class User;

    /*!
     * \brief The VirtualScrollback class is used to add extra networking layer to standard scrollbacks
     *        thanks to that we can send multiplexed information about new lines written to each
     *        scrollback directly to every logged session for each user this scrollback belongs to
     */
    class VirtualScrollback : public Scrollback
    {
            Q_OBJECT
        public:
            static void SetLastID(scrollback_id_t id);

            VirtualScrollback(ScrollbackType Type = ScrollbackType_System, Scrollback *parent = NULL);
            ~VirtualScrollback();
            User *GetOwner() const;
            QList<QVariant> OriginFetchBacklog(scrollback_id_t from, unsigned int size);
            QList<QVariant> FetchBacklog(scrollback_id_t from, unsigned int size);
            void Sync();
            void Close();
            void PartialSync();
            void SetLastItemID(scrollback_id_t id);
            //! \param restored window was loaded from database, any other window needs to be stored using Store() or Save()
            void SetOwner(User *user, bool restored = false);
            //! Store this window in database, throws an exception if that fails
            void Store();
            //! Store everything what isn't in database yet (only some of the messages if there is a lot of them). This is
            //! used where there is nobody to handle an exception, when it fails it returns false and it's repeated later.
            bool Save();
            //! Write messages that wait for database to a transaction that is currently open, returns how many of them. They keep waiting
            //! until BatchStored() is called, so nothing is lost if this transaction fails. Throws an exception if it's not possible.
            int StoreBatch(int max);
            //! Transaction with this number of messages was commited
            void BatchStored(int count);
            //! Number of messages that can be stored by StoreBatch()
            int GetBatchSize() const;
            bool IsStored() const { return this->stored; }
            bool HasUnsaved() const { return this->owner && (!this->stored || this->outdated || !this->unsavedItems.isEmpty()); }
            //! Record of this window in database needs to be updated, it's done by the next call of Save()
            void SetOutdated() { this->outdated = true; }
            int GetUnsavedCount() const { return this->unsavedItems.size(); }
            void ImportText(ScrollbackItem item);
            void InsertText(ScrollbackItem item);

        private:
            struct UnsavedItem
            {
                ScrollbackItem Item;
                //! How many times it was refused by a database that is connected
                int Refused;
            };

            void queueItem(const ScrollbackItem &item);
            User *owner;
            //! This window exists in database
            bool stored = false;
            //! Properties of this window were changed since it was stored
            bool outdated = false;
            //! Messages that couldn't be stored so far
            QList<UnsavedItem> unsavedItems;
            bool unsavedLost = false;
    };
}

#endif // VIRTUALSCROLLBACK_H
