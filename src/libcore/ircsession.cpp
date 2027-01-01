//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#include "core.h"
#include "certificatetrust.h"
#include "configuration.h"
#include "ircsession.h"
#include "eventhandler.h"
#include "hooks.h"
#include "profiler.h"
#include "../libirc/libircclient/generic.h"
#include "../libirc/libircclient/parser.h"
#include "../libirc/libirc/serveraddress.h"
#include "../libirc/libircclient/network.h"
#include "../libirc/libircclient/user.h"
#include "../libirc/libircclient/channel.h"
#include "generic.h"
#include "scrollback.h"
#include "exception.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#define fromTime_t fromSecsSinceEpoch
#endif

using namespace GrumpyIRC;

// ID of network, we start with 2 for debugging purposes as missing id would result in 0 so that we know if it was missing or is proper id
unsigned int IRCSession::lastID = 2;
QMutex IRCSession::Sessions_Lock;
QList<IRCSession*> IRCSession::Sessions;

void IRCSession::Exit(const QString& message)
{
    foreach (IRCSession *session, Sessions)
    {
        session->RequestDisconnect(nullptr, message, true);
    }
}

IRCSession *IRCSession::Open(Scrollback *system_window, libirc::ServerAddress &server, QString network, QString nick, QString ident, QString username, libircclient::Encoding network_enc)
{
    if (!server.IsValid())
        throw new GrumpyIRC::Exception("Server object is not valid", BOOST_CURRENT_FUNCTION);
    IRCSession *sx = new IRCSession(system_window);
    QString network_name = network;
    if (network.isEmpty())
        network_name = server.GetHost();
    libircclient::Network *nx = new libircclient::Network(server, network_name, network_enc);
    if (!nick.isEmpty())
        nx->SetDefaultNick(nick);
    if (!ident.isEmpty())
        nx->SetDefaultIdent(ident);
    if (!username.isEmpty())
        nx->SetDefaultUsername(username);
    sx->_password = server.GetPassword();
    sx->Connect(nx);
    return sx;
}

IRCSession::IRCSession(QHash<QString, QVariant> sx, Scrollback *root)
{
    this->systemWindow = nullptr;
    this->init(false);
    this->Root = root;
    this->LoadHash(sx);
}

IRCSession::IRCSession(Scrollback *system, Scrollback *root)
{
    this->systemWindow = system;
    this->init(false);
    this->Root = root;
}

IRCSession::IRCSession(unsigned int id, Scrollback *system, Scrollback *root)
{
    this->systemWindow = system;
    this->init(true);
    this->SID = id;
    this->Root = root;
}

IRCSession::~IRCSession()
{
    IRCSession::Sessions_Lock.lock();
    IRCSession::Sessions.removeOne(this);
    IRCSession::Sessions_Lock.unlock();
    this->snifferData.clear();
    delete this->network;
}

bool IRCSession::IsAway(Scrollback *scrollback)
{
    Q_UNUSED(scrollback);
    if (!this->network)
        return false;

    return this->network->IsAway();
}

Scrollback *IRCSession::GetSystemWindow()
{
    return this->systemWindow;
}

Scrollback *IRCSession::GetScrollback(QString name)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    if (this->systemWindow && this->systemWindow->GetTarget() == name)
        return this->systemWindow;

    name = name.toLower();

    if (this->users.contains(name))
        return this->users[name];

    if (this->channels.contains(name))
        return this->channels[name];

    return nullptr;
}


//! \todo optimize this crap
Scrollback *IRCSession::GetScrollback(scrollback_id_t sid)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    if (this->systemWindow && this->systemWindow->GetOriginalID() == sid)
        return this->systemWindow;

    foreach (Scrollback *scrollback, this->users.values())
    {
        if (scrollback->GetOriginalID() == sid)
            return scrollback;
    }

    foreach (Scrollback *scrollback, this->channels.values())
    {
        if (scrollback->GetOriginalID() == sid)
            return scrollback;
    }

    return nullptr;
}

Scrollback *IRCSession::GetScrollbackByOriginal(scrollback_id_t original_sid)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    if (this->systemWindow && this->systemWindow->GetOriginalID() == original_sid)
        return this->systemWindow;

    foreach (Scrollback *scrollback, this->users.values())
    {
        if (scrollback->GetOriginalID() == original_sid)
            return scrollback;
    }

    foreach (Scrollback *scrollback, this->channels.values())
    {
        if (scrollback->GetOriginalID() == original_sid)
            return scrollback;
    }

    return nullptr;
}

libircclient::Network *IRCSession::GetNetwork(Scrollback *scrollback)
{
    Q_UNUSED(scrollback);
    return this->network;
}

QList<Scrollback *> IRCSession::GetScrollbacks()
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    QList<Scrollback*> sx;
    // Fetch all scrollbacks we manage
    sx.append(this->users.values());
    if (this->systemWindow != nullptr)
        sx.append(this->systemWindow);
    sx.append(this->channels.values());
    return sx;
}

QList<Scrollback *> IRCSession::GetUserScrollbacks()
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    QList<Scrollback*> sx;

    // Fetch all scrollbacks we manage
    sx.append(this->users.values());
    return sx;
}

QList<Scrollback *> IRCSession::GetChannelScrollbacks()
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    QList<Scrollback*> sx;

    // Fetch all scrollbacks we manage
    sx.append(this->channels.values());
    return sx;
}

unsigned int IRCSession::GetSID()
{
    return this->SID;
}

void IRCSession::Connect(libircclient::Network *Network)
{
    if (this->IsConnected())
        throw new Exception("You can't connect to ircsession that is active, disconnect first", BOOST_CURRENT_FUNCTION);

    this->prepareConnection();
    this->systemWindow->InsertText("Connecting to " + Network->GetServerAddress() + ":" + QString::number(Network->GetPort()));
    this->_hostname = Network->GetServerAddress();
    this->_name = Network->GetNetworkName();
    if (this->_name.isEmpty())
        this->_name = this->_hostname;
    this->_ssl = Network->IsSSL();
    this->_port = Network->GetPort();
    this->_nick = Network->GetNick();
    this->_ident = Network->GetIdent();
    delete this->network;
    this->network = Network;
    this->connInternalSocketSignals();
    this->network->Connect();
}

void GrumpyIRC::IRCSession::SendMessage(Scrollback *scrollback, QString target, QString text)
{
    if (!this->IsConnected())
    {
        this->GetSystemWindow()->InsertText("Can't send messages to a disconnected network");
        return;
    }
    this->GetNetwork()->SendMessage(text, target);
    // Write the message to active scrollback
    scrollback->InsertText(ScrollbackItem("[ >> " + target + " ]: " + text, ScrollbackItemType_Message, this->GetNetwork()->GetLocalUserInfo(), 0, true));
}

void GrumpyIRC::IRCSession::SendNotice(Scrollback *scrollback, QString target, QString text)
{
    if (!this->IsConnected())
    {
        this->GetSystemWindow()->InsertText("Can't send notices to a disconnected network");
        return;
    }
    this->GetNetwork()->SendNotice(text, target);
    // Write the message to active scrollback
    scrollback->InsertText(ScrollbackItem("[ >> " + target + " ]: " + text, ScrollbackItemType_Notice, this->GetNetwork()->GetLocalUserInfo(), 0, true));
}

bool IRCSession::IsConnected() const
{
    if (this->network && this->network->IsConnected())
        return true;

    return false;
}

void IRCSession::SetNetwork(libircclient::Network *nt)
{
    delete this->network;
    this->network = nt;

    foreach(Scrollback *scrollback, this->GetScrollbacks())
        scrollback->SetNetwork(nt);
}

void IRCSession::SendNotice(Scrollback *scrollback, QString text)
{
    if (!this->IsConnected())
    {
        this->GetSystemWindow()->InsertText("Can't send notices to a disconnected network");
        return;
    }
    if (scrollback->GetTarget().isEmpty())
        throw new GrumpyIRC::Exception("scrollback->GetTarget() contains empty string", BOOST_CURRENT_FUNCTION);
    this->GetNetwork()->SendNotice(text, scrollback->GetTarget());
    // Write the message to active scrollback
    scrollback->InsertText(ScrollbackItem(text, ScrollbackItemType_Notice, this->GetNetwork()->GetLocalUserInfo(), 0, true));
}

Scrollback *IRCSession::GetScrollbackForChannel(QString channel)
{
    channel = channel.toLower();
    if (!this->channels.contains(channel))
        return nullptr;

    return this->channels[channel];
}

SessionType IRCSession::GetType()
{
    return SessionType_IRC;
}

QList<QString> IRCSession::GetChannels(Scrollback *scrollback)
{
    Q_UNUSED(scrollback);
    QList<QString> channel_names;
    if (!this->network)
        return channel_names;
    foreach (libircclient::Channel *cx, this->network->GetChannels())
        channel_names.append(cx->GetName());
    return channel_names;
}

void IRCSession::SyncWindows(QHash<QString, QVariant> scrollbacks, QHash<QString, Scrollback*> *hash)
{
    // this is most likely a remote IRC session managed by grumpyd because nothing else would
    // deserialize it, but just to be sure we check once more and grab the pointer to grumpyd
    // in case it really is that
    NetworkSession *scrollback_session = this;
    if (this->Root && GrumpyIRC::Generic::IsGrumpyd(this->Root))
        scrollback_session = this->Root->GetSession();
    foreach (QVariant xx, scrollbacks.values())
    {
        QString name = "unknown_scrollback";
        QHash<QString, QVariant> scrollback_h = xx.toHash();
        if (scrollback_h.contains("_target"))
            name = scrollback_h["_target"].toString();
        Scrollback *scrollback = Core::GrumpyCore->NewScrollback(this->systemWindow, name, ScrollbackType_System);
        scrollback->LoadHash(scrollback_h);
        // Set a pointer to this network so that wrappers that render the user lists can have some direct access to it
        scrollback->SetNetwork(this->GetNetwork());
        if (scrollback->GetType() == ScrollbackType_Channel && !scrollback->IsDead() && this->GetNetwork())
        {
            // This is a channel so we need to insert all users to list
            // first get a respective channel from network structure
            libircclient::Channel *channel = this->GetNetwork()->GetChannel(scrollback->GetTarget());
            if (channel)
            {
                foreach (libircclient::User *user, channel->GetUsers())
                    scrollback->UserListChange(user->GetNick(), user, UserListChange_Insert, true);
            }
            scrollback->FinishBulk();
        }
        scrollback->SetSession(scrollback_session);
        hash->insert(name.toLower(), scrollback);
    }
}

QDateTime IRCSession::getTrueTime(libircclient::Parser *px)
{
    if (this->IgnoreServerTime)
        return QDateTime::currentDateTime();
    // Messages without server time have a local time already
    if (!px->HasServerTime())
        return px->GetTimestamp();
    return px->GetTimestamp().addMSecs(this->timeOffset).toLocalTime();
}

bool IRCSession::isRetrievingWhoInfo(const QString& channel)
{
    return this->retrievingWho.contains(channel.toLower());
}

void IRCSession::init(bool preindexed)
{
    this->_autoReconnect = false;
    this->network = nullptr;
    this->AutomaticallyRetrieveBanList = true;
    if (this->systemWindow)
    {
        // We don't want to let users hide this scrollback
        // it's not safe
        this->systemWindow->SetHidable(false);
        this->systemWindow->SetSession(this);
    }
    this->_ssl = false;
    this->snifferEnabled = true;
    this->highlightCollector = nullptr;
    this->lastWHO = QDateTime::currentDateTime();
    this->ulistUpdateTime = 20 * 60000;
    connect(&this->timerULQueue, SIGNAL(timeout()), this, SLOT(OnProcessULQueue()));
    connect(&this->timerUL, SIGNAL(timeout()), this, SLOT(OnUpdateUserList()));
    this->maxSnifferBufferSize = 2000;
    IRCSession::Sessions_Lock.lock();
    IRCSession::Sessions.append(this);
    if (!preindexed)
        this->SID = lastID++;
    IRCSession::Sessions_Lock.unlock();
    this->_port = 0;
}

void IRCSession::whoisIs(libircclient::Parser *parser)
{
    if (parser->GetParameters().count() < 2)
        return;

    this->systemWindow->InsertText("WHOIS: " + parser->GetParameters()[1] + " " + parser->GetText(), this->getTrueTime(parser));
}

Scrollback *IRCSession::GetScrollbackForUser(QString user)
{
    QString user_l = user.toLower();
    if (!this->users.contains(user_l))
    {
        Scrollback *sx = Core::GrumpyCore->NewScrollback(this->systemWindow, user, ScrollbackType_User);
        sx->SetSession(this);
        emit this->Event_ScrollbackIsOpen(sx);
        this->users.insert(user_l, sx);
        return sx;
    }

    return this->users[user_l];
}

QHash<QString, QVariant> IRCSession::ToHash(int max_items)
{
    QHash<QString, QVariant> hash;
    SERIALIZE(SID);
    SERIALIZE(_nick);
    SERIALIZE(_name);
    SERIALIZE(_hostname);
    SERIALIZE(_password);
    SERIALIZE(_autoReconnect);
    SERIALIZE(_port);
    SERIALIZE(_ssl);
    SERIALIZE(hideWHOExtras);
    SERIALIZE(createdOn);
    SERIALIZE(autoSyncUserList);
    SERIALIZE(connectedOn);
    if (this->network)
        hash.insert("network", QVariant(this->network->ToHash()));
    QHash<QString, QVariant> channels_hash;
    QList<QString> channel_keys = this->channels.keys();
    foreach (QString channel, channel_keys)
        channels_hash.insert(channel, QVariant(this->channels[channel]->ToHash(max_items)));
    QList<QString> user_keys = this->users.keys();
    QHash<QString, QVariant> users_hash;
    foreach (QString user, user_keys)
        users_hash.insert(user, QVariant(this->users[user]->ToHash(max_items)));
    hash.insert("channels", QVariant(channels_hash));
    hash.insert("users", QVariant(users_hash));
    hash.insert("systemWindow", QVariant(this->systemWindow->ToHash(max_items)));
    return hash;
}

void IRCSession::LoadHash(const QHash<QString, QVariant> &hash)
{
    UNSERIALIZE_UINT(SID);
    UNSERIALIZE_BOOL(hideWHOExtras);
    UNSERIALIZE_BOOL(_autoReconnect);
    UNSERIALIZE_STRING(_nick);
    UNSERIALIZE_BOOL(_ssl);
    UNSERIALIZE_STRING(_name);
    UNSERIALIZE_UINT(_port);
    UNSERIALIZE_STRING(_password);
    UNSERIALIZE_STRING(_hostname);
    UNSERIALIZE_DATETIME(createdOn);
    UNSERIALIZE_DATETIME(connectedOn);
    UNSERIALIZE_BOOL(autoSyncUserList);
    if (hash.contains("network"))
        this->network = new libircclient::Network(hash["network"].toHash());

    if (!hash.contains("systemWindow"))
        throw new Exception("Network is missing a root window", BOOST_CURRENT_FUNCTION);

    // we register a new system window and then we load it
    QString name = "Unknown host";
    if (!_name.isEmpty())
        name = _name;
    this->systemWindow = Core::GrumpyCore->NewScrollback(this->Root, name, ScrollbackType_System);
    this->systemWindow->LoadHash(hash["systemWindow"].toHash());

    if (hash.contains("users"))
        this->SyncWindows(hash["users"].toHash(), &this->users);
    if (hash.contains("channels"))
        this->SyncWindows(hash["channels"].toHash(), &this->channels);
}

void IRCSession::SendAction(Scrollback *scrollback, QString text)
{
    if (!this->IsConnected())
    {
        this->GetSystemWindow()->InsertText("Can't send messages to a disconnected network");
        return;
    }
    if (scrollback->GetTarget().isEmpty())
        throw new GrumpyIRC::Exception("scrollback->GetTarget() contains empty string", BOOST_CURRENT_FUNCTION);
    this->GetNetwork()->SendAction(text, scrollback->GetTarget());
    // Write the message to active scrollback
    scrollback->InsertText(ScrollbackItem(text, ScrollbackItemType_Act, this->GetNetwork()->GetLocalUserInfo(), 0, true));
}

void IRCSession::SendRaw(Scrollback *scrollback, QString raw, libircclient::Priority pr)
{
    Q_UNUSED(scrollback);
    if (!this->IsConnected())
    {
        this->GetSystemWindow()->InsertText("Can't send raw data to a disconnected network");
        return;
    }
    this->GetNetwork()->TransferRaw(raw, pr);
}

void IRCSession::RequestRemove(Scrollback *scrollback)
{
    if (!scrollback->IsDead() && scrollback->GetType() != ScrollbackType_User)
        return;
    if (scrollback == this->systemWindow)
    {
        // We need to delete everything
        foreach (Scrollback *scrollback, this->users.values())
            this->rmScrollback(scrollback);
        foreach (Scrollback *scrollback, this->channels.values())
            this->rmScrollback(scrollback);
        this->rmScrollback(scrollback);
        return;
    }
    this->rmScrollback(scrollback);
}

void IRCSession::RequestReconnect(Scrollback *scrollback)
{
    Q_UNUSED(scrollback);
    if (this->IsConnected())
        return;

    if (!this->network)
        throw new Exception("You can't use this reconnect method for a network that never was connected", BOOST_CURRENT_FUNCTION);

    this->prepareConnection();
    this->systemWindow->SetDead(false);
    foreach (Scrollback *s, this->GetUserScrollbacks())
        s->SetDead(false);
    this->network->Reconnect();
}

void IRCSession::TrustCertificate(Scrollback *scrollback, const QString &fingerprint)
{
    Configuration *configuration = this->GetConfiguration();
    configuration->SetValue(CertificateTrust::GetConfigurationKey(this->_hostname, this->_port), fingerprint);
    configuration->Save();
    this->systemWindow->InsertText("Certificate " + fingerprint + " is now trusted for " + this->_hostname + ":" + QString::number(this->_port));
    this->RequestReconnect(scrollback);
}

void IRCSession::Query(Scrollback *scrollback, QString target, QString message)
{
    if (!this->IsConnected())
    {
        scrollback->InsertText("You are not connected to any irc server", ScrollbackItemType_SystemError);
        return;
    }
    Scrollback *sx = this->GetScrollbackForUser(target);
    if (sx == nullptr)
    {
        this->systemWindow->InsertText("No target for " + target + ": " + message);
        return;
    }
    if (!message.isEmpty())
    {
        sx->InsertText(ScrollbackItem(message, ScrollbackItemType_Message, this->network->GetLocalUserInfo(), 0, true));
        this->network->SendMessage(message, target);
    }
}

libircclient::Channel *IRCSession::GetChannel(Scrollback *scrollback)
{
    if (!this->network)
        return nullptr;
    return this->GetNetwork()->GetChannel(scrollback->GetTarget());
}

void IRCSession::RequestDisconnect(Scrollback *scrollback, QString reason, bool auto_delete)
{
    this->_autoReconnect = false;
    Q_UNUSED(scrollback);
    if (!this->IsConnected())
        return;
    // Disconnect the network
    this->SetDead();
    if (this->GetNetwork())
        this->GetNetwork()->Disconnect(reason);
    if (auto_delete)
        delete this;
}

void IRCSession::RequestPart(Scrollback *scrollback)
{
    if (scrollback->GetType() != ScrollbackType_Channel)
        throw new Exception("You can't request part of a scrollback that isn't a channel", BOOST_CURRENT_FUNCTION);
    this->GetNetwork()->RequestPart(scrollback->GetTarget());
}

libircclient::User *IRCSession::GetSelfNetworkID(Scrollback *scrollback)
{
    if (!this->network)
        return nullptr;

    // return data from network info
    return this->network->GetLocalUserInfo();
}

void IRCSession::RegisterChannel(libircclient::Channel *channel, Scrollback *scrollback)
{
    this->channels.insert(channel->GetName().toLower(), scrollback);
    if (!this->GetNetwork()->GetChannel(channel->GetName()))
        this->GetNetwork()->_st_InsertChannel(channel);
}

void IRCSession::RegisterUserWindow(Scrollback *scrollback)
{
    if (this->users.values().contains(scrollback))
        return;
    this->users.insert(scrollback->GetTarget().toLower(), scrollback);
    scrollback->SetNetwork(this->GetNetwork());
}

void IRCSession::RetrieveChannelExceptionList(Scrollback *scrollback, const QString& channel_name)
{
    Q_UNUSED(scrollback);
    if (!this->network)
        return;

    QString ln = channel_name.toLower();
    this->ignoringExceptions.append(ln);
    this->GetNetwork()->TransferRaw("MODE " + channel_name + " +e", libircclient::Priority_Low);
}

void IRCSession::RetrieveChannelInviteList(Scrollback *scrollback, const QString& channel_name)
{
    Q_UNUSED(scrollback);
    if (!this->network)
        return;

    QString ln = channel_name.toLower();
    this->ignoringInvites.append(ln);
    this->GetNetwork()->TransferRaw("MODE " + channel_name + " +I", libircclient::Priority_Low);
}

void IRCSession::RetrieveChannelBanList(Scrollback *scrollback, QString channel_name)
{
    if (!this->network)
        return;

    QString ln = channel_name.toLower();
    this->ignoringBans.append(ln);
    this->GetNetwork()->TransferRaw("MODE " + channel_name + " +b", libircclient::Priority_Low);
}

void IRCSession::SetAway(QString reason)
{
    if (!this->network)
        return;
    this->network->SetAway(true, reason);
    NetworkSession::SetAway(reason);
}

void IRCSession::UnsetAway()
{
    if (!this->network)
        return;
    this->network->SetAway(false);
    NetworkSession::UnsetAway();
}

QString IRCSession::GetLocalUserModeAsString(Scrollback *scrollback)
{
    Q_UNUSED(scrollback);
    if (!this->network)
        return "";

    // Fetch a current user mode
    return this->GetNetwork()->GetLocalUserMode().ToString();
}

QString IRCSession::GetName() const
{
    return this->_name;
}

QString IRCSession::GetHostname() const
{
    return this->_hostname;
}

QString IRCSession::GetNick() const
{
    return this->_nick;
}

QString IRCSession::GetPassword() const
{
    return this->_password;
}

QString IRCSession::GetIdent() const
{
    return this->_ident;
}

bool IRCSession::UsingSSL() const
{
    return this->_ssl;
}

unsigned int IRCSession::GetPort() const
{
    return this->_port;
}

QList<long long> IRCSession::GetPingHistory()
{
    return this->pingHistory;
}

bool IRCSession::IsAutoreconnect(Scrollback *scrollback)
{
    Q_UNUSED(scrollback);
    return this->_autoReconnect;
}

void IRCSession::SetAutoreconnect(Scrollback *scrollback, bool reconnect)
{
    Q_UNUSED(scrollback);
    this->_autoReconnect = reconnect;
}

void IRCSession::SetSniffer(bool enabled, int size)
{
    this->snifferEnabled = enabled;
    this->maxSnifferBufferSize = size;
}

void IRCSession::ShowWhoExtras()
{
    this->hideWHOExtras = false;
}

void IRCSession::HideWhoExtras()
{
    this->hideWHOExtras = true;
}

void IRCSession::DisableAutoULSync()
{
    if (this->timerUL.isActive())
        this->timerUL.stop();
    this->autoSyncUserList = false;
}

bool IRCSession::InChannel(QString name)
{
    if (!this->IsConnected())
        return false;
    return this->network->GetChannel(name) != nullptr;
}

void IRCSession::OnOutgoingRawMessage(QByteArray message)
{
    if (!this->snifferEnabled)
        return;
    this->snifferData.append(NetworkSniffer_Item(this->network->DecodeText(message), true));
    while (this->snifferData.size() > this->maxSnifferBufferSize)
        this->snifferData.removeFirst();
}

void IRCSession::SendMessage(Scrollback *scrollback, QString text)
{
    if (!this->IsConnected())
    {
        this->GetSystemWindow()->InsertText("Can't send messages to a disconnected network");
        return;
    }
    if (scrollback->GetTarget().isEmpty())
        throw new GrumpyIRC::Exception("scrollback->GetTarget() contains empty string", BOOST_CURRENT_FUNCTION);
    this->GetNetwork()->SendMessage(text, scrollback->GetTarget());
    // Write the message to active scrollback
    scrollback->InsertText(ScrollbackItem(text, ScrollbackItemType_Message, this->GetNetwork()->GetLocalUserInfo(), 0, true));
}

void IRCSession::SendCTCP(Scrollback *scrollback, QString target, QString ctcp, QString param)
{
    Q_UNUSED(scrollback);
    if (!this->network)
        return;

    this->network->SendCtcp(ctcp, param, target);
}

void IRCSession::OnIRCSelfJoin(libircclient::Channel *channel)
{
    if (channel->GetName().isEmpty())
        throw new GrumpyIRC::Exception("Invalid channel name", BOOST_CURRENT_FUNCTION);
    QString ln = channel->GetName().toLower();
    // Find a scrollback for this channel somewhere ;)
    Scrollback *scrollback;
    if (this->channels.contains(ln))
    {
        scrollback = this->channels[ln];
        // Some users could leave while we were not in the channel, list of users is going to be sent by server
        scrollback->ClearUserList();
        scrollback->SetDead(false);
    }
    else
    {
        scrollback = Core::GrumpyCore->NewScrollback(this->systemWindow, channel->GetName(), ScrollbackType_Channel);
        emit this->Event_ScrollbackIsOpen(scrollback);
        this->channels.insert(ln, scrollback);
        scrollback->SetSession(this);
    }
    // Request some information about users in the channel
    this->GetNetwork()->TransferRaw("MODE " + channel->GetName(), libircclient::Priority_Low);
    this->ResyncUL(channel->GetName());
    if (this->AutomaticallyRetrieveBanList)
        this->RetrieveChannelBanList(nullptr, ln);
    Hooks::OnNetwork_ChannelJoined(this, channel->GetName());
}

void IRCSession::OnIRCSelfNICK(libircclient::Parser *px, QString previous, QString nick)
{
    this->_nick = nick;
    this->systemWindow->InsertText("Your nick was changed from " + previous + " to " + nick, this->getTrueTime(px));
}

void IRCSession::OnKICK(libircclient::Parser *px, libircclient::Channel *channel)
{
    if (!channel || px->GetParameters().count() < 2)
        return;
    QString l = channel->GetName().toLower();
    if (!this->channels.contains(l))
        return;
    this->channels[l]->UserListChange(px->GetParameters()[1], nullptr, UserListChange_Remove);
    this->channels[l]->InsertText(ScrollbackItem("kicked " + px->GetParameters()[1] + " from channel: " + px->GetText(), ScrollbackItemType_Kick, px->GetSourceUserInfo(), this->getTrueTime(px)));
}

#define CTCP_SEPARATOR QString((char)1)
// https://tools.ietf.org/id/draft-oakley-irc-ctcp-01.html#rfc.appendix.A.1
void IRCSession::OnCTCP(libircclient::Parser *px, QString ctcp, QString pars)
{
    QString target = px->GetParameters()[0];
    ctcp = ctcp.toUpper();
    if (ctcp == "ACTION")
    {
        this->processME(px, pars);
        return;
    }
    QString final_text = ctcp;
    if (!pars.isEmpty())
        final_text += " " + pars;
    if (target != this->GetNetwork()->GetNick())
    {
        // this is most likely a channel CTCP
        Scrollback *sc = this->GetScrollbackForChannel(target);
        if (!sc)
        {
            this->systemWindow->InsertText("Incoming CTCP for unknown target (" + target +  ") from " + px->GetSourceInfo() + ": " + final_text, this->getTrueTime(px));
            return;
        }
    }
    if (!px->GetSourceUserInfo())
    {
        this->systemWindow->InsertText("Ignoring CTCP from unknown source for " + target + " from " + px->GetSourceInfo() + ": " + final_text, this->getTrueTime(px));
        return;
    }
    if (ctcp == "CLIENTINFO")
    {
        this->GetNetwork()->SendNotice(CTCP_SEPARATOR + "CLIENTINFO ACTION CLIENTINFO VERSION TIME PING SOURCE USERINFO" + CTCP_SEPARATOR, px->GetSourceUserInfo()->GetNick());
    } else if (ctcp == "PING")
    {
        this->GetNetwork()->SendNotice(CTCP_SEPARATOR + "PING " + pars + CTCP_SEPARATOR, px->GetSourceUserInfo()->GetNick());
    } else if (ctcp == "VERSION")
    {
        this->GetNetwork()->SendNotice(CTCP_SEPARATOR + "VERSION GrumpyChat " + QString(GRUMPY_VERSION_STRING) + " https://github.com/grumpy-irc" + CTCP_SEPARATOR, px->GetSourceUserInfo()->GetNick());
    } else if (ctcp == "TIME")
    {
        this->GetNetwork()->SendNotice(CTCP_SEPARATOR + "TIME " + QDateTime::currentDateTime().toString() + CTCP_SEPARATOR, px->GetSourceUserInfo()->GetNick());
    } else if (ctcp == "SOURCE")
    {
        this->GetNetwork()->SendNotice(CTCP_SEPARATOR + "SOURCE https://github.com/grumpy-irc" + CTCP_SEPARATOR, px->GetSourceUserInfo()->GetNick());
    } else if (ctcp == "USERINFO")
    {
        this->GetNetwork()->SendNotice(CTCP_SEPARATOR + "USERINFO " + this->network->GetLocalUserInfo()->GetRealname() + CTCP_SEPARATOR, px->GetSourceUserInfo()->GetNick());
    }
    this->systemWindow->InsertText("Incoming CTCP for " + target + " from " + px->GetSourceInfo() + ": " + final_text, this->getTrueTime(px));
}

void IRCSession::OnMOTD(libircclient::Parser *px)
{
    this->systemWindow->InsertText(ScrollbackItem(px->GetText(),ScrollbackItemType_Notice, libircclient::User("MOTD!@"), this->getTrueTime(px)));
}

void IRCSession::OnPart(libircclient::Parser *px, libircclient::Channel *channel)
{
    if (!channel)
        return;
    if (!this->channels.contains(channel->GetName().toLower()))
        return;
    Scrollback *sc = this->channels[channel->GetName().toLower()];
    // Remove the user from scrollback's user list widget
    // we can't pass a pointer to user in a channel object here, because it was already deleted from channel
    sc->UserListChange(px->GetSourceUserInfo()->GetNick(), nullptr, UserListChange_Remove);
    sc->InsertText(ScrollbackItem(px->GetText(), ScrollbackItemType_Part, px->GetSourceUserInfo(), this->getTrueTime(px)));
}

void IRCSession::OnSelf_KICK(libircclient::Parser *px, libircclient::Channel *channel)
{
    if (!this->channels.contains(channel->GetName().toLower()))
        return;

    // Write information to channel scrollback
    Scrollback *sc = this->channels[channel->GetName().toLower()];
    sc->InsertText("You were kicked from the channel by " + px->GetSourceUserInfo()->ToString() + ": " + px->GetText(), this->getTrueTime(px));
    // The channel is about to be deleted now, let's do something about it
    sc->SetDead(true);
    Hooks::OnNetwork_ChannelLeft(this, px, channel->GetName(), px->GetText());
    Hooks::OnNetwork_ChannelKicked(this, px, channel->GetName(), px->GetText());
}

void IRCSession::OnTimeout()
{
    this->systemWindow->InsertText("Connection timed out");
}

void IRCSession::OnTOPIC(libircclient::Parser *px, libircclient::Channel *channel, QString previous_one)
{
    if (!this->channels.contains(channel->GetName().toLower()))
        return;

    Scrollback *sc = this->channels[channel->GetName().toLower()];
    if (!Hooks::OnNetwork_ChannelTopic(this, sc, px, channel, px->GetText(), previous_one))
        return;
    sc->InsertText(ScrollbackItem(px->GetText(), ScrollbackItemType_Topic, px->GetSourceUserInfo(), this->getTrueTime(px)));
}

void IRCSession::OnTOPICWhoTime(libircclient::Parser *px, libircclient::Channel *channel)
{
    if (channel->GetTopicUser().isEmpty() || !this->channels.contains(channel->GetName().toLower()))
        return;

    Scrollback *sc = this->channels[channel->GetName().toLower()];
    sc->InsertText("Topic set at " + channel->GetTopicTime().toString() + " by " + channel->GetTopicUser(), this->getTrueTime(px));
}

void IRCSession::OnNickConflict(libircclient::Parser *px)
{
    if (px->GetParameters().size() < 2)
        return;
    this->systemWindow->InsertText("Nick already in use: " + px->GetParameters()[1], this->getTrueTime(px));
}

void IRCSession::OnQuit(libircclient::Parser *px, libircclient::Channel *channel)
{
    if (!this->channels.contains(channel->GetName().toLower()))
        return;
    Scrollback *sc = this->channels[channel->GetName().toLower()];
    sc->UserListChange(px->GetSourceUserInfo()->GetNick(), nullptr, UserListChange_Remove);
    sc->InsertText(ScrollbackItem(px->GetText(), ScrollbackItemType_Quit, px->GetSourceUserInfo(), this->getTrueTime(px)));
}

void IRCSession::OnSelfPart(libircclient::Parser *px, libircclient::Channel *channel)
{
    Q_UNUSED(px);
    if (!this->channels.contains(channel->GetName().toLower()))
        return;

    Scrollback *sc = this->channels[channel->GetName().toLower()];
    sc->InsertText("You left this channel", this->getTrueTime(px));
    sc->SetDead(true);
    Hooks::OnNetwork_ChannelLeft(this, px, channel->GetName(), px->GetText());
    Hooks::OnNetwork_ChannelParted(this, px, channel->GetName(), px->GetText());
}

void IRCSession::OnTopicInfo(libircclient::Parser *px, libircclient::Channel *channel)
{
    if (!this->channels.contains(channel->GetName().toLower()))
        return;

    Scrollback *sc = this->channels[channel->GetName().toLower()];
    sc->InsertText("TOPIC for " + px->GetParameters()[1] + " is: " + px->GetText(), this->getTrueTime(px));
}

void IRCSession::OnEndOfNames(libircclient::Parser *px)
{
    if (px->GetParameters().count() < 2)
    {
        // Invalid
        return;
    }
    QString channel = px->GetParameters()[1].toLower();
    if (!this->channels.contains(channel))
        return;
    Scrollback *scrollback = this->channels[channel];
    // Get a channel from network
    libircclient::Channel *ch = this->network->GetChannel(channel);
    if (ch == nullptr)
        return;
    foreach (libircclient::User *user, ch->GetUsers())
    {
        scrollback->UserListChange(user->GetNick(), user, UserListChange_Insert);
    }
}

void IRCSession::OnWHO(libircclient::Parser *px, libircclient::Channel *channel, libircclient::User *user)
{
    if (!channel || !user)
        return;
    if (this->ignoringWho.contains(channel->GetName().toLower()))
        return;
    if (!this->retrievingWho.contains(channel->GetName().toLower()))
        this->systemWindow->InsertText("WHO: " + px->GetParameterLine() + ": " + px->GetText(), this->getTrueTime(px));
    // The user in respective channel was likely updated by libirc now
    Scrollback *scrollback = this->GetScrollbackForChannel(channel->GetName());
    if (!scrollback)
        return;
    scrollback->UserListChange(user->GetNick(), user, UserListChange_Refresh);
}

void IRCSession::OnMessage(libircclient::Parser *px)
{
    Scrollback *sx = nullptr;
    // Get the target scrollback
    QString target = px->GetParameters()[0];
    char target_group = 0;
    // if target is current user we need to find target scrollback based on a user's nick
    if (target.toLower() == this->network->GetLocalUserInfo()->GetNick().toLower())
    {
        sx = this->GetScrollbackForUser(px->GetSourceUserInfo()->GetNick());
    } else
    {
        // target is a most likely a channel, but due to https://tools.ietf.org/html/draft-hardy-irc-isupport-00#section-4.18 we have to check if channel name
        // is not prefixed with status mode (+ or @ etc.)
        char first_char_channel_name = target[0].toLatin1();
        // the rest must be a name of channel, because some networks have channels that start with +
        if (this->GetNetwork()->GetSTATUSMSGModes().contains(first_char_channel_name) && this->GetNetwork()->IsChannel(target.mid(1)))
        {
            // Yes, this is a special message directed only to certain user group that current user is a member of
            target_group = first_char_channel_name;
            sx = this->GetScrollbackForChannel(target.mid(1));
        } else
        {
            sx = this->GetScrollbackForChannel(target);
        }
    }
    if (sx == nullptr)
    {
        this->systemWindow->InsertText("No target for " + target + ": " + px->GetRaw());
        return;
    }
    sx->InsertText(ScrollbackItem(px->GetText(), ScrollbackItemType_Message, px->GetSourceUserInfo(), this->getTrueTime(px), target_group));
}

void IRCSession::OnNotice(libircclient::Parser *px)
{
    if (px->GetParameters().count() < 1)
    {
        this->systemWindow->InsertText("Ignoring malformed NOTICE: " + px->GetRaw());
        return;
    }
    Scrollback *sx = nullptr;
    // Get the target scrollback
    QString target = px->GetParameters()[0];
    char target_group = 0;
    // if target is current user we need to find target scrollback based on a user's nick
    if (target.toLower() == this->network->GetLocalUserInfo()->GetNick().toLower())
    {
        if (this->GetConfiguration()->GetValueAsBool("write_notices_to_system", true))
            sx = this->GetSystemWindow();
        else
            sx = this->GetScrollbackForUser(px->GetSourceUserInfo()->GetNick());
    } else
    {
        // target is a most likely a channel, but due to https://tools.ietf.org/html/draft-hardy-irc-isupport-00#section-4.18 we have to check if channel name
        // is not prefixed with status mode (+ or @ etc.)
        char first_char_channel_name = target[0].toLatin1();
        // the rest must be a name of channel, because some networks have channels that start with +
        if (this->GetNetwork()->GetSTATUSMSGModes().contains(first_char_channel_name) && this->GetNetwork()->IsChannel(target.mid(1)))
        {
            // Yes, this is a special message directed only to certain user group that current user is a member of
            target_group = first_char_channel_name;
            sx = this->GetScrollbackForChannel(target.mid(1));
        } else
        {
            sx = this->GetScrollbackForChannel(target);
        }
    }
    if (sx == nullptr)
    {
        this->systemWindow->InsertText("No target for " + target + ": " + px->GetRaw());
        return;
    }
    sx->InsertText(ScrollbackItem(px->GetText(), ScrollbackItemType_Notice, px->GetSourceUserInfo(), this->getTrueTime(px), target_group));
}

void IRCSession::OnWhoEnd(libircclient::Parser *px)
{
    if (px->GetParameters().size() <= 1)
        return;
    QString name = px->GetParameters()[1].toLower();

    // Remove ignored name
    if (this->ignoringWho.contains(name))
    {
        this->ignoringWho.removeAll(name);
        return;
    }

    if (this->retrievingWho.contains(name))
        this->retrievingWho.removeOne(name);
    else if (!this->hideWHOExtras)
        this->systemWindow->InsertText("End of WHO for " + name, this->getTrueTime(px));
}

void IRCSession::OnMODEInfo(libircclient::Parser *px, libircclient::Channel *channel)
{
    QStringList lx = px->GetParameters();
    if (lx.size() < 3)
        return;
    if (!this->channels.contains(lx[1].toLower()))
        return;

    Scrollback *sc = this->channels[lx[1].toLower()];
    sc->InsertText("MODE for " + channel->GetName() + " is: " + lx[2], this->getTrueTime(px));
}

void IRCSession::OnMODETIME(libircclient::Parser *px)
{
    QStringList lx = px->GetParameters();
    if (lx.size() < 3)
        return;
    if (!this->channels.contains(lx[1].toLower()))
        return;

    Scrollback *sc = this->channels[lx[1].toLower()];
    sc->InsertText("Channel was created at " + QDateTime::fromTime_t(lx[2].toUInt()).toString(), this->getTrueTime(px));
}

void IRCSession::ResyncUL(QString channel_name)
{
    if (!this->IsConnected())
        return;
    if (this->lastWHO.msecsTo(QDateTime::currentDateTime()) > this->autoSyncULRateLimit)
    {
        this->GetNetwork()->TransferRaw("WHO " + channel_name, libircclient::Priority_Low);
        this->retrievingWho.append(channel_name.toLower());
        this->lastWHO = QDateTime::currentDateTime();
    } else
    {
        if (!this->syncULQueue.contains(channel_name))
            this->syncULQueue.append(channel_name);
    }
}

void IRCSession::OnUpdateUserList()
{
    if (!this->network)
        return;
    foreach (libircclient::Channel *channel, this->network->GetChannels())
    {
        this->ResyncUL(channel->GetName());
    }
}

void IRCSession::OnProcessULQueue()
{
    if (this->syncULQueue.isEmpty())
        return;
    QString channel = this->syncULQueue.first();
    this->syncULQueue.removeAll(channel);
    if (!this->InChannel(channel))
        return;
    this->retrievingWho.append(channel.toLower());
    this->GetNetwork()->TransferRaw("WHO " + channel, libircclient::Priority_Low);
    this->lastWHO = QDateTime::currentDateTime();
}

void IRCSession::OnMODE(libircclient::Parser *px)
{
    if (!px->GetSourceUserInfo())
        return;
    if (px->GetParameters()[0] == this->GetNetwork()->GetNick())
    {
        QString mode = px->GetText();
        if (mode.isEmpty() && px->GetParameters().count() >= 2)
            mode = px->GetParameters()[1];
        this->systemWindow->InsertText(px->GetSourceInfo() + " set your mode " + mode, this->getTrueTime(px));
    }
}

void IRCSession::OnUserAwayStatusChange(libircclient::Parser *px, libircclient::Channel *ch, libircclient::User *ux)
{
    Scrollback *scrollback = this->GetScrollbackForChannel(ch->GetName());
    if (!scrollback)
        return;

    scrollback->UserListChange(ux->GetNick(), ux, UserListChange_Refresh);
}

void IRCSession::OnChannelMODE(libircclient::Parser *px, libircclient::Channel *channel)
{
    Scrollback *sx = this->GetScrollback(channel->GetName());
    if (!sx)
        return;

    if (!px->GetSourceUserInfo())
        return;

    // Get the mode string
    QStringList mode = px->GetParameters();
    if (mode.isEmpty())
        return;
    mode.removeFirst();
    QString mode_string;
    foreach (QString mp, mode)
        mode_string += mp + " ";
    mode_string = mode_string.trimmed();

    sx->InsertText(ScrollbackItem(mode_string, ScrollbackItemType_Mode, px->GetSourceUserInfo(), this->getTrueTime(px)));
}

void IRCSession::OnUMODE(libircclient::Parser *px, libircclient::Channel *channel, libircclient::User *user)
{
    Q_UNUSED(px);
    if (!channel || !user)
        return;
    // The user in respective channel was likely updated by libirc now
    Scrollback *scrollback = this->GetScrollbackForChannel(channel->GetName());
    if (!scrollback)
        return;
    scrollback->UserListChange(user->GetNick(), user, UserListChange_Refresh);
}

void IRCSession::OnPMODE(libircclient::Parser *px, char mode)
{
    if (px->GetParameters().size() < 2)
        return;
    QString channel = px->GetParameters()[1].toLower();
    // Don't show lists that were requested automatically
    if ((mode == 'b' && this->ignoringBans.contains(channel)) ||
        (mode == 'e' && this->ignoringExceptions.contains(channel)) ||
        (mode == 'I' && this->ignoringInvites.contains(channel)))
        return;
    this->OnUnknown(px);
}

void IRCSession::OnError(libircclient::Parser *px, QString error)
{
    this->systemWindow->InsertText("Parser error (" + error + "): " + px->GetRaw(), ScrollbackItemType_SystemWarning);
}

void IRCSession::OnEndOfBans(libircclient::Parser *px)
{
    if (px->GetParameters().size() < 2)
        return;
    QString channel = px->GetParameters()[1].toLower();
    if (this->ignoringBans.contains(channel))
        this->ignoringBans.removeOne(channel);
    else
        this->OnUnknown(px);
}

void IRCSession::OnEndOfInvites(libircclient::Parser *px)
{
    if (px->GetParameters().size() < 2)
        return;
    QString channel = px->GetParameters()[1].toLower();
    if (this->ignoringInvites.contains(channel))
        this->ignoringInvites.removeOne(channel);
    else
        this->OnUnknown(px);
}

void IRCSession::OnEndOfExcepts(libircclient::Parser *px)
{
    if (px->GetParameters().size() < 2)
        return;
    QString channel = px->GetParameters()[1].toLower();
    if (this->ignoringExceptions.contains(channel))
        this->ignoringExceptions.removeOne(channel);
    else
        this->OnUnknown(px);
}

void IRCSession::OnGeneric(libircclient::Parser *px)
{
    if (!this->IgnoredNums.contains(px->GetNumeric()))
        this->systemWindow->InsertText(px->GetRaw(), this->getTrueTime(px));
    Hooks::OnNetwork_Generic(this, px);
}

void IRCSession::OnServerSideUnknown(libircclient::Parser *px)
{
    this->systemWindow->InsertText(px->GetRaw(), ScrollbackItemType_SystemWarning);
}

void IRCSession::OnCapabilitiesNotSupported()
{
    this->systemWindow->InsertText("This ircd doesn't support IRCv3 protocol, disabling CAP support", ScrollbackItemType_SystemWarning);
}

void IRCSession::OnINVITE(libircclient::Parser *px)
{
    this->systemWindow->InsertText(this->GetNick() + ": " + px->GetSourceUserInfo()->GetNick() + " invites you to join " + px->GetText());
}

void IRCSession::OnWhoisUser(libircclient::Parser *px, libircclient::User *user)
{
    QDateTime true_time = this->getTrueTime(px);
    this->systemWindow->InsertText("WHOIS  === BEGINNING ===", true_time);
    this->systemWindow->InsertText("WHOIS: " + user->ToString() + " has realname: " + user->GetRealname(), true_time);
}

void IRCSession::OnWhoisIdle(libircclient::Parser *px, unsigned int seconds_idle, QDateTime signon_time)
{
    if (px->GetParameters().count() < 2)
        return;
    int days, hours, minutes, seconds;
    Generic::SecondsToTimeSpan((int)seconds_idle, &days, &hours, &minutes, &seconds);
    QString idle_string, connected_string;
    if (days > 0)
        idle_string = QString::number(days) + " days ";
    idle_string += Generic::DoubleDigit(hours) + ":" + Generic::DoubleDigit(minutes) + ":" + Generic::DoubleDigit(seconds);
    Generic::SecondsToTimeSpan(signon_time.secsTo(QDateTime::currentDateTime()), &days, &hours, &minutes, &seconds);
    if (days > 0)
        connected_string = QString::number(days) + " days ";
    connected_string += Generic::DoubleDigit(hours) + ":" + Generic::DoubleDigit(minutes) + ":" + Generic::DoubleDigit(seconds);
    this->systemWindow->InsertText("WHOIS: " + px->GetParameters()[1] + " is idle " + idle_string + ". "\
                                   "Online since " + signon_time.toString() + " " + connected_string, this->getTrueTime(px));
}

void IRCSession::OnWhoisOperator(libircclient::Parser *px)
{
    this->whoisIs(px);
}

void IRCSession::OnWhoisRegNick(libircclient::Parser *px)
{
    this->whoisIs(px);
}

void IRCSession::OnWhoisChannels(libircclient::Parser *px)
{
    if (px->GetParameters().count() < 2)
        return;
    this->systemWindow->InsertText("WHOIS: " + px->GetParameters()[1] + " is on channels: " + px->GetText(), this->getTrueTime(px));
}

void IRCSession::OnWhoisHost(libircclient::Parser *px)
{
    if (px->GetParameters().count() < 3)
        return;
    this->systemWindow->InsertText("WHOIS: " + px->GetParameters()[1] + " is connected using " + px->GetParameters()[2] + ": " + px->GetText(), this->getTrueTime(px));
}

void IRCSession::OnWhoisEnd(libircclient::Parser *px)
{
    Q_UNUSED(px);
    this->systemWindow->InsertText("WHOIS  === END ===", this->getTrueTime(px));
}

void IRCSession::OnAway(libircclient::Parser *px)
{
    if (px->GetParameters().count() < 2)
        return;
    this->systemWindow->InsertText(px->GetParameters()[1] + " is away: " + px->GetText(), this->getTrueTime(px));
}

void IRCSession::OnCAP_ACK(libircclient::Parser *px)
{
    OnGeneric(px);
    if (this->network->CapabilityEnabled("away-notify"))
    {
        // Since this network supports away-notify we don't need to periodically sync the user list in channels using WHO hacks
        GRUMPY_DEBUG("Disabling auto usersync for network " + this->GetName() + " because it supports away-notify / IRCv3", 1);
        this->DisableAutoULSync();
    }
}

void IRCSession::OnWhoisGen(libircclient::Parser *px)
{
    this->whoisIs(px);
}

void IRCSession::OnWhoisAcc(libircclient::Parser *px)
{
    if (px->GetParameters().count() < 3)
        return;
    this->systemWindow->InsertText("WHOIS: " + px->GetParameters()[1] + " is logged in as " + px->GetParameters()[2], this->getTrueTime(px));
}

void IRCSession::OnPong(libircclient::Parser *px)
{
    Q_UNUSED(px);
    if (this->pingHistory.count() > GRUMPY_PING_HIST)
        this->pingHistory.removeFirst();

    this->pingHistory.append(this->network->GetLag());
}

void IRCSession::OnSelfCHGH(libircclient::Parser *px, QString old_host, QString old_ident, QString new_host, QString new_ident)
{
    if (old_host != new_host)
        this->systemWindow->InsertText("Your hostname was changed from " + old_host + " to " + new_host, this->getTrueTime(px));
    if (old_ident != new_ident)
        this->systemWindow->InsertText("Your ident was changed from " + old_ident + " to " + new_ident, this->getTrueTime(px));
}

void IRCSession::OnCHGH(libircclient::Parser *px, QString old_host, QString old_ident, QString new_host, QString new_ident)
{
    QString nick = px->GetSourceUserInfo()->GetNick();
    // This event is called after the nick is changed in all channels
    foreach (libircclient::Channel *channel, this->GetNetwork()->GetChannels())
    {
        if (!channel->ContainsUser(nick))
            continue;
        if (!this->channels.contains(channel->GetName().toLower()))
            continue;
        // Get a scrollback window and write a host change message to it
        Scrollback *scrollback = this->channels[channel->GetName().toLower()];
        // We don't have a custom message type for this change yet
        // scrollback->InsertText("Something here");
        scrollback->UserListChange(nick, channel->GetUser(nick), UserListChange_Alter);
        emit this->Event_UserListWasModified(scrollback, channel);
    }
}

void IRCSession::processME(libircclient::Parser *px, QString message)
{
    Scrollback *sx = nullptr;
    // Get the target scrollback
    QString target = px->GetParameters()[0];
    // if target is current user we need to find target scrollback based on a user's nick
    if (target.toLower() == this->network->GetLocalUserInfo()->GetNick().toLower())
    {
        sx = this->GetScrollbackForUser(px->GetSourceUserInfo()->GetNick());
    } else
    {
        sx = this->GetScrollbackForChannel(target);
    }
    if (sx == nullptr)
    {
        this->systemWindow->InsertText("No target for " + target + ": " + px->GetRaw());
        return;
    }
    sx->InsertText(ScrollbackItem(message, ScrollbackItemType_Act, px->GetSourceUserInfo(), this->getTrueTime(px)));
}

void IRCSession::free()
{
    this->ignoringBans.clear();
    this->ignoringExceptions.clear();
    this->ignoringWho.clear();
    this->ignoringInvites.clear();
    this->retrievingWho.clear();
    this->syncULQueue.clear();
}

void IRCSession::prepareConnection()
{
    this->free();
    this->connectedOn = QDateTime::currentDateTime();
    // These are stopped when we get disconnected
    this->timerULQueue.start(this->autoSyncULRateLimit);
    if (this->autoSyncUserList)
        this->timerUL.start(this->ulistUpdateTime);
}

void IRCSession::SetDisconnected()
{
    this->SetDead();
    Hooks::OnNetwork_Disconnect(this);
}

void IRCSession::SetDead()
{
    this->timerUL.stop();
    this->timerULQueue.stop();
    foreach (Scrollback *sx, this->users)
        sx->SetDead(true);
    foreach (Scrollback *sx, this->channels)
        sx->SetDead(true);
    this->systemWindow->SetDead(true);
    this->timeOffset = 0;
}

Configuration *IRCSession::GetConfiguration()
{
    return Core::GrumpyCore->GetConfiguration();
}

void IRCSession::connInternalSocketSignals()
{
    connect(this->network, SIGNAL(Event_RawOutgoing(QByteArray)), this, SLOT(OnOutgoingRawMessage(QByteArray)));
    connect(this->network, SIGNAL(Event_ConnectionFailure(QAbstractSocket::SocketError)), this, SLOT(OnConnectionFail(QAbstractSocket::SocketError)));
    connect(this->network, SIGNAL(Event_SSLFailure(QList<QSslError>,bool*)), this, SLOT(OnSSLFailure(QList<QSslError>,bool*)));
    connect(this->network, SIGNAL(Event_MOTD(libircclient::Parser*)), this, SLOT(OnMOTD(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_RawIncoming(QByteArray)), this, SLOT(OnIncomingRawMessage(QByteArray)));
    connect(this->network, SIGNAL(Event_Unknown(libircclient::Parser*)), this, SLOT(OnUnknown(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_SelfJoin(libircclient::Channel*)), this, SLOT(OnIRCSelfJoin(libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_Join(libircclient::Parser*, libircclient::User*, libircclient::Channel*)), this, SLOT(OnIRCJoin(libircclient::Parser*, libircclient::User*, libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_Kick(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnKICK(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_PRIVMSG(libircclient::Parser*)), this, SLOT(OnMessage(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_NICK(libircclient::Parser*,QString,QString)), this, SLOT(OnNICK(libircclient::Parser*,QString,QString)));
    connect(this->network, SIGNAL(Event_PerChannelQuit(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnQuit(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_Part(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnPart(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_NOTICE(libircclient::Parser*)), this, SLOT(OnNotice(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_EndOfNames(libircclient::Parser*)), this, SLOT(OnEndOfNames(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_SelfNICK(libircclient::Parser*,QString,QString)), this, SLOT(OnIRCSelfNICK(libircclient::Parser*,QString,QString)));
    connect(this->network, SIGNAL(Event_SelfKick(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnSelf_KICK(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_SelfPart(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnSelfPart(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_TOPIC(libircclient::Parser*,libircclient::Channel*,QString)), this, SLOT(OnTOPIC(libircclient::Parser*,libircclient::Channel*,QString)));
    connect(this->network, SIGNAL(Event_TOPICInfo(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnTopicInfo(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_CTCP(libircclient::Parser*,QString,QString)), this, SLOT(OnCTCP(libircclient::Parser*,QString,QString)));
    connect(this->network, SIGNAL(Event_EndOfWHO(libircclient::Parser*)), this, SLOT(OnWhoEnd(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WHO(libircclient::Parser*,libircclient::Channel*,libircclient::User*)), this, SLOT(OnWHO(libircclient::Parser*,libircclient::Channel*,libircclient::User*)));
    connect(this->network, SIGNAL(Event_TOPICWhoTime(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnTOPICWhoTime(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_ModeInfo(libircclient::Parser*,libircclient::Channel*)), this, SLOT(OnMODEInfo(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_CreationTime(libircclient::Parser*)), this, SLOT(OnMODETIME(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_Mode(libircclient::Parser*)), this, SLOT(OnMODE(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_UserAwayStatusChange(libircclient::Parser*,libircclient::Channel*,libircclient::User*)), this, SLOT(OnUserAwayStatusChange(libircclient::Parser*,libircclient::Channel*,libircclient::User*)));
    connect(this->network, SIGNAL(Event_NickCollision(libircclient::Parser*)), this, SLOT(OnNickConflict(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_Welcome(libircclient::Parser*)), this, SLOT(OnWelcome(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_ChannelModeChanged(libircclient::Parser*, libircclient::Channel*)), this, SLOT(OnChannelMODE(libircclient::Parser*,libircclient::Channel*)));
    connect(this->network, SIGNAL(Event_ChannelUserModeChanged(libircclient::Parser*, libircclient::Channel*, libircclient::User*)), this, SLOT(OnUMODE(libircclient::Parser*,libircclient::Channel*,libircclient::User*)));
    connect(this->network, SIGNAL(Event_MyInfo(libircclient::Parser*)), this, SLOT(OnUnknown(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_ISUPPORT(libircclient::Parser*)), this, SLOT(OnUnknown(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_EndOfInvites(libircclient::Parser*)), this, SLOT(OnEndOfInvites(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_EndOfBans(libircclient::Parser*)), this, SLOT(OnEndOfBans(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_EndOfExcepts(libircclient::Parser*)), this, SLOT(OnEndOfExcepts(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_Broken(libircclient::Parser*,QString)), this, SLOT(OnError(libircclient::Parser*,QString)));
    connect(this->network, SIGNAL(Event_PMode(libircclient::Parser*,char)), this, SLOT(OnPMODE(libircclient::Parser*,char)));
    connect(this->network, SIGNAL(Event_Disconnected()), this, SLOT(OnDisconnect()));
    connect(this->network, SIGNAL(Event_ConnectionError(QString,int)), this, SLOT(OnFailure(QString,int)));
    connect(this->network, SIGNAL(Event_NowAway(libircclient::Parser*)), this, SLOT(OnGeneric(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_UnAway(libircclient::Parser*)), this, SLOT(OnGeneric(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_CAP(libircclient::Parser*)), this, SLOT(OnGeneric(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_CAP_Timeout()), this, SLOT(OnCapabilitiesNotSupported()));
    connect(this->network, SIGNAL(Event_NUMERIC_UNKNOWN(libircclient::Parser*)), this, SLOT(OnServerSideUnknown(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_INVITE(libircclient::Parser*)), this, SLOT(OnINVITE(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisUser(libircclient::Parser*,libircclient::User*)), this, SLOT(OnWhoisUser(libircclient::Parser*,libircclient::User*)));
    connect(this->network, SIGNAL(Event_WhoisIdle(libircclient::Parser*,uint,QDateTime)), this, SLOT(OnWhoisIdle(libircclient::Parser*,uint,QDateTime)));
    connect(this->network, SIGNAL(Event_WhoisOperator(libircclient::Parser*)), this, SLOT(OnWhoisOperator(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisRegNick(libircclient::Parser*)), this, SLOT(OnWhoisRegNick(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisChannels(libircclient::Parser*)), this, SLOT(OnWhoisChannels(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisServer(libircclient::Parser*)), this, SLOT(OnWhoisHost(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_PONG(libircclient::Parser*)), this, SLOT(OnPong(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisEnd(libircclient::Parser*)), this, SLOT(OnWhoisEnd(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_RplAway(libircclient::Parser*)), this, SLOT(OnAway(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_SelfCHGHOST(libircclient::Parser*,QString,QString,QString,QString)), this, SLOT(OnSelfCHGH(libircclient::Parser*,QString,QString,QString,QString)));
    connect(this->network, SIGNAL(Event_CHGHOST(libircclient::Parser*,QString,QString,QString,QString)), this, SLOT(OnCHGH(libircclient::Parser*,QString,QString,QString,QString)));
    connect(this->network, SIGNAL(Event_WhoisAccount(libircclient::Parser*)), this, SLOT(OnWhoisAcc(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisSpecial(libircclient::Parser*)), this, SLOT(OnWhoisGen(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisSecure(libircclient::Parser*)), this, SLOT(OnWhoisGen(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisHost(libircclient::Parser*)), this, SLOT(OnWhoisGen(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_WhoisModes(libircclient::Parser*)), this, SLOT(OnWhoisGen(libircclient::Parser*)));
    connect(this->network, SIGNAL(Event_CAP_ACK(libircclient::Parser*)), this, SLOT(OnCAP_ACK(libircclient::Parser*)));
}

void IRCSession::_gs_ResyncNickChange(QString new_, QString old_)
{
    // now check all scrollbacks for this user, we don't need to write any message to scrollback itself, that was already handled
    // by sync subsystem of internal text cache
    // what we need to do is an update of userlist that is associated with the scrollback (in case of GUI irc client)
    // this would be much more easier to implement if we just resynced the whole channel list structure on its every change:
    // one function to rule them all? :) but that would be incredible overhead as we would need to resync on every change
    // while this tiny packet is enough (let's try to be more efficient than others)
    if (!this->GetNetwork())
        return;
    foreach (libircclient::Channel *channel, this->GetNetwork()->GetChannels())
    {
        if (!channel->ContainsUser(old_))
            continue;
        // This must be updated even if there is no window, users are stored by nick so it can't be changed directly in user
        channel->ChangeNick(old_, new_);
        if (!this->channels.contains(channel->GetName().toLower()))
            continue;
        // Update the user list of window that belongs to this channel
        Scrollback *scrollback = this->channels[channel->GetName().toLower()];
        scrollback->UserListChange(old_, channel->GetUser(new_), UserListChange_Alter);
    }
}

void IRCSession::renameUserWindow(Scrollback *window, const QString &nick)
{
    window->SetTarget(nick);
    this->_gs_UpdateUserWindow(window);
}

void IRCSession::_gs_UpdateUserWindow(Scrollback *window)
{
    if (!this->users.values().contains(window))
        return;
    this->users.remove(this->users.key(window));
    this->users.insert(window->GetTarget().toLower(), window);
}

void IRCSession::rmScrollback(Scrollback *window)
{
    if (window->GetType() != ScrollbackType_User && !window->IsDead())
        throw new Exception("You can't delete window which is alive", BOOST_CURRENT_FUNCTION);
    // Look for the window itself, other network can have a window with same name
    if (this->channels.values().contains(window))
        this->channels.remove(this->channels.key(window));
    else if (this->users.values().contains(window))
        this->users.remove(this->users.key(window));
    else if (window == this->systemWindow)
        this->systemWindow = nullptr;
    else
        return;
    // We removed the window from all lists
    window->Close();
}

void IRCSession::OnIncomingRawMessage(QByteArray message)
{
    if (!this->snifferEnabled)
        return;
    this->snifferData.append(NetworkSniffer_Item(this->network->DecodeText(message), false));
    while (((unsigned int)this->snifferData.size()) > this->maxSnifferBufferSize)
        this->snifferData.removeFirst();
}

void IRCSession::OnConnectionFail(QAbstractSocket::SocketError er)
{
    this->systemWindow->InsertText("Connection failed: " + libircclient::Generic::ErrorCode2String(er), ScrollbackItemType_SystemError);
    this->SetDead();
}

void IRCSession::OnSSLFailure(QList<QSslError> errors, bool *fail)
{
    const QSslCertificate certificate = this->network->GetPeerCertificate();
    *fail = !CertificateTrust::IsTrusted(this->GetConfiguration(), this->_hostname, this->_port, certificate);
    if (!*fail)
        return;
    foreach (const QString &line, CertificateTrust::GetErrorMessage(this->GetConfiguration(), this->_hostname, this->_port, certificate, errors))
        this->systemWindow->InsertText(line, ScrollbackItemType_SystemError);
}

void IRCSession::OnDisconnect()
{
    this->systemWindow->InsertText("Disconnected: socket closed", ScrollbackItemType_System);
    this->SetDisconnected();
}

void IRCSession::OnFailure(QString reason, int code)
{
    this->systemWindow->InsertText("Connection failed: " + reason + " (ec: " + QString::number(code) + ") ");
}

void IRCSession::OnIRCJoin(libircclient::Parser *px, libircclient::User *user, libircclient::Channel *channel)
{
    if (user == nullptr || channel == nullptr)
    {
        this->systemWindow->InsertText("Ignoring malformed IRC command (unknown user or channel): " + px->GetRaw());
        return;
    }
    if (!this->channels.contains(channel->GetName().toLower()))
    {
        this->systemWindow->InsertText("Ignoring join to unknown channel: " + channel->GetName());
        GRUMPY_DEBUG(px->GetRaw(), 2);
        return;
    }
    // Write a join message to scrollback for this channel
    Scrollback *scrollback = this->channels[channel->GetName().toLower()];
    scrollback->InsertText(ScrollbackItem(user->ToString(), ScrollbackItemType_Join, user, this->getTrueTime(px)));
    scrollback->UserListChange(user->GetNick(), user, UserListChange_Insert);
}

void IRCSession::OnWelcome(libircclient::Parser *px)
{
    // Welcome message is always live, unlike other messages, which may be replayed from a history (by a bouncer for example),
    // that means it can be used to figure out a difference between our clock and clock of the server
    this->timeOffset = px->HasServerTime() ? px->GetTimestamp().msecsTo(QDateTime::currentDateTime()) : 0;
    GRUMPY_DEBUG("Network " + this->network->GetNetworkName() + " (" + QString::number(this->SID) + ") time offset set to " +
                 QString::number(this->timeOffset) + "ms", 1);
    this->OnUnknown(px);
}

void IRCSession::OnUnknown(libircclient::Parser *px)
{
    this->systemWindow->InsertText(px->GetRaw());
    Hooks::OnNetwork_UnknownMessage(this, px);
}

void IRCSession::OnNICK(libircclient::Parser *px, QString old_, QString new_)
{
    // This event is called after the nick is changed in all channels
    foreach (libircclient::Channel *channel, this->GetNetwork()->GetChannels())
    {
        if (!channel->ContainsUser(new_))
            continue;
        if (!this->channels.contains(channel->GetName().toLower()))
            continue;
        // Get a scrollback window and write a nick change message to it
        Scrollback *scrollback = this->channels[channel->GetName().toLower()];
        scrollback->InsertText(ScrollbackItem(new_, ScrollbackItemType_Nick, px->GetSourceUserInfo(), this->getTrueTime(px)));
        scrollback->UserListChange(old_, channel->GetUser(new_), UserListChange_Alter);
    }

    // Window with private messages must follow the user, otherwise we would keep sending messages to the old nick
    Scrollback *window = this->users.value(old_.toLower(), nullptr);
    if (!window)
        return;
    window->InsertText(ScrollbackItem(new_, ScrollbackItemType_Nick, px->GetSourceUserInfo(), this->getTrueTime(px)));
    // We may already have a window for the new nick, it's not possible to join them
    if (this->users.value(new_.toLower(), window) == window)
        this->renameUserWindow(window, new_);
}

QList<GrumpyIRC::NetworkSniffer_Item> GrumpyIRC::IRCSession::GetSniffer()
{
    return this->snifferData;
}
