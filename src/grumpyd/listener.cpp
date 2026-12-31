//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#include "listener.h"
#include "session.h"

using namespace GrumpyIRC;

Listener::Listener(bool ssl)
{
    this->usingSSL = ssl;
}

void Listener::incomingConnection(qintptr socketDescriptor)
{
    // This is deleted by Session::DeleteOffline() when the connection is closed
    new Session(socketDescriptor, this->usingSSL);
}

