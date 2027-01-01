//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#ifndef SCROLLBACKFRAME_H
#define SCROLLBACKFRAME_H

#include "grumpy_global.h"
#include <QFrame>
#include <QStandardItemModel>
#include <QGraphicsOpacityEffect>
#include <QThread>
#include <QMutex>
#include <QTimer>
#include <libirc/libircclient/priority.h>
#include "stextbox.h"
#include <libirc2htmlcode/parser.h>
#include <libcore/scrollback.h>
#include <libcore/grumpyobject.h>

#define GRUMPY_H_UNKNOWN 0
#define GRUMPY_H_YES     1
#define GRUMPY_H_NOT     2

#define GRUMPY_SCROLLER_TIME_WAIT 200

namespace Ui
{
    class ScrollbackFrame;
}

namespace libircclient
{
    class Network;
    class User;
}

namespace GrumpyIRC
{
    class InputBox;
    class Scrollback;
    class ScrollbackList_Node;
    class ScrollbackList_Window;
    class UserFrame;
    class ScrollbackFrame;
    class NetworkSession;

    /*!
     * \brief The ScrollbackFrame_WorkerThread class processes CPU intensive items on background in order to speed up grumpy
     */
    class ScrollbackFrame_WorkerThread : public QThread, public GrumpyObject
    {
            Q_OBJECT
        public:
            ScrollbackFrame_WorkerThread();
            void Sleep(int msec);
            bool IsRunning;
            bool IsFinished;
        protected:
            void run() override;
    };

    class LIBGRUMPYSHARED_EXPORT ScrollbackFrame : public QFrame, public GrumpyObject
    {
            Q_OBJECT

        public:
            static void UpdateSkins();
            static void ExitThread();
            static void InitializeThread();
            static QList<ScrollbackFrame*> ScrollbackFrames;
            static QMutex ScrollbackFrames_m;
            static irc2htmlcode::Parser parser;

            explicit ScrollbackFrame(ScrollbackFrame *parentWindow = nullptr, QWidget *parent = nullptr, Scrollback *_scrollback = nullptr, bool is_system = false);
            ~ScrollbackFrame() override;
            QString GetWindowName() const;
            void InsertText(const QString &text, ScrollbackItemType item = ScrollbackItemType_System);
            void InsertText(const ScrollbackItem &item);
            void SetWindowName(const QString &title);
            //! Never write text of this window to log files
            void DisableLogging();
            bool IsConnectedToIRC();
            bool IsChannel();
            bool IsNetwork();
            bool IsGrumpy();
            bool IsHidden();
            void ToggleHide();
            void SetHidden();
            void UnsetHidden();
            bool IsVisible();
            bool IsDead();
            bool HasUserFrame() { return this->userFrame != nullptr; }
            void HideInput();
            STextBox *GetSTextBox();
            ScrollbackFrame *GetParent();
            scrollback_id_t GetID();
            NetworkSession *GetSession();
            InputBox *GetInputBox();
            Scrollback *GetScrollback();
            UserFrame *GetUserFrame();
            QString GetTitle();
            //! Export whole scrollback buffer as text
            QString ToString();
            //! Export whole scrollback buffer as HTML
            QString ToHtml();
            void UpdateColor();
            void Focus();
            void RequestClose();
            void UpdateIcon();
            void EnableState(bool enable);
            void RequestPart();
            void ToggleSecure();
            void ExecuteScript(const QString &text);
            void RequestJoin();
            void Reconnect();
            void RequestDisconnect();
            void RequestMore(unsigned int count);
            void RefreshHtml();
            void SendCtcp(const QString &target, const QString &ctcp, const QString &text);
            void RefreshHtmlIfNeeded();
            void SetProperty(const QString &name, const QVariant &value);
            libircclient::Network *GetNetwork();
            void TransferRaw(const QString &data, libircclient::Priority priority = libircclient::Priority_Normal);
            libircclient::User *GetIdentity();
            scrollback_id_t GetItems();
            QList<QString> GetUsers();
            QList<QString> GetChannels();
            QString GetLocalUserMode();
            void UpdateSkin();
            int GetSynced();
            //void SetParent(ScrollbackFrame* parentWindow);
            bool IsDeletable;
            bool ShowJQP;
            bool Muted;
            void SetVisible(bool is_visible);
            ScrollbackList_Node *TreeNode;
            bool Refreshing = false;
            QDateTime LastMenuTooltipUpdate;
            bool IsSystem;
            //! Change to true if this scrollback is in standalone window, not managed by tree view
            bool IsStandalone = false;
        protected:
            static ScrollbackFrame_WorkerThread *WorkerThread;
        private slots:
            void _insertText_(ScrollbackItem &item);
            void UserList_Insert(libircclient::User *ux, bool bulk);
            void UserList_Refresh(libircclient::User *ux);
            void OnState();
            void OnTargetModified();
            void UserList_Remove(const QString &user, bool bulk);
            void UserList_Alter(const QString &old, libircclient::User *us);
            void OnFinishSortBulk();
            void OnUserListCleared();
            void OnDead();
            void OnLink(const QString &url);
            void OnScroll();
            void Refresh();
            void Menu(QPoint pn);
            void OnHidden();
            void OnShow();
            void OnClosed();
            void NetworkChanged(libircclient::Network *network);
        private:
            friend class ScrollbackFrame_WorkerThread;
            void clearItems();
            void writeText(ScrollbackItem &item, int highlighted = 0);
            QString itemsToString(QList<ScrollbackItem> items);
            void logItem(const ScrollbackItem &item);
            //! Tell grumpyd that this window was read
            void syncReadState();
            //! Return path to a log file for current day
            QString getLogPath();
            //! File which we failed to write to, there is no point in trying it again with every message
            QString failedLogPath;
            //! Overrides global settings for logging - if this is set, then text of window is not logged even if logging is enabled
            bool loggingDisabled = false;
            bool isVisible;
            // Doesn't work :(
            //QGraphicsOpacityEffect *opacityEffect;
            QTimer scroller;
            bool isClean;
            int maxItems;
            int currentScrollbar;
            QString unwrittenBlock;
            QList<ScrollbackItem> unwritten;
            QMutex unwritten_m;
            libircclient::Network *precachedNetwork;
            STextBox *textEdit;
            bool needsRefresh;
            //! Something was written to this window while user was looking at it, grumpyd thinks that it's unread
            bool unreadInGrumpyd = false;
            Scrollback *scrollback;
            QString buffer;
            UserFrame *userFrame;
            QString _name;
            InputBox *inputBox;
            Ui::ScrollbackFrame *ui;
            ScrollbackFrame *_parent;
    };
}

#endif // SCROLLBACKFRAME_H
