//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2026

#ifndef CERTIFICATETRUST_H
#define CERTIFICATETRUST_H

#include "libcore_global.h"
#include <QList>
#include <QSslCertificate>
#include <QSslError>
#include <QString>
#include <QStringList>

//! When true, SSL certificates are not verified at all
#define GRUMPY_CFG_SSL_IGNORE_ERRORS "ssl_ignore_errors"

namespace GrumpyIRC
{
    class Configuration;

    //! Keeps track of server certificates that failed the standard verification (for example self-signed ones),
    //! but were explicitly trusted by user. Each server (host and port) can have one trusted certificate, which
    //! is identified by its SHA-256 fingerprint.
    namespace CertificateTrust
    {
        //! SHA-256 fingerprint in format AA:BB:CC..., empty for null certificate
        LIBCORESHARED_EXPORT QString GetFingerprint(const QSslCertificate &certificate);
        //! Converts fingerprint to format AA:BB:CC..., returns empty string if it's not a valid SHA-256 fingerprint
        LIBCORESHARED_EXPORT QString NormalizeFingerprint(const QString &fingerprint);
        //! Name of configuration key that holds the fingerprint trusted for this server
        LIBCORESHARED_EXPORT QString GetConfigurationKey(const QString &host, unsigned int port);
        //! Returns true if connection to server can continue even though its certificate didn't pass the verification
        LIBCORESHARED_EXPORT bool IsTrusted(Configuration *configuration, const QString &host, unsigned int port, const QSslCertificate &certificate);
        //! Text for user that explains why connection was refused and how to trust the certificate
        LIBCORESHARED_EXPORT QList<QString> GetErrorMessage(Configuration *configuration, const QString &host, unsigned int port,
                                                            const QSslCertificate &certificate, const QList<QSslError> &errors);
    }
}

#endif // CERTIFICATETRUST_H
