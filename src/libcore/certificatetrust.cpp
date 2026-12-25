//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2026

#include "certificatetrust.h"
#include "configuration.h"
#include <QCryptographicHash>

using namespace GrumpyIRC;

QString CertificateTrust::GetFingerprint(const QSslCertificate &certificate)
{
    if (certificate.isNull())
        return QString();
    return NormalizeFingerprint(QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex()));
}

QString CertificateTrust::NormalizeFingerprint(const QString &fingerprint)
{
    QString hex = fingerprint.trimmed().toUpper();
    hex.remove(':');
    // SHA-256 has 32 bytes
    if (hex.size() != 64)
        return QString();
    QString result;
    for (int i = 0; i < hex.size(); i++)
    {
        const char digit = hex.at(i).toLatin1();
        if (!((digit >= '0' && digit <= '9') || (digit >= 'A' && digit <= 'F')))
            return QString();
        if (i > 0 && i % 2 == 0)
            result.append(':');
        result.append(hex.at(i));
    }
    return result;
}

QString CertificateTrust::GetConfigurationKey(const QString &host, unsigned int port)
{
    return "ssl_trusted_" + host.toLower() + ":" + QString::number(port);
}

bool CertificateTrust::IsTrusted(Configuration *configuration, const QString &host, unsigned int port, const QSslCertificate &certificate)
{
    if (configuration->GetValueAsBool(GRUMPY_CFG_SSL_IGNORE_ERRORS, false))
        return true;
    const QString fingerprint = GetFingerprint(certificate);
    if (fingerprint.isEmpty())
        return false;
    return NormalizeFingerprint(configuration->GetValueAsString(GetConfigurationKey(host, port))) == fingerprint;
}

QList<QString> CertificateTrust::GetErrorMessage(Configuration *configuration, const QString &host, unsigned int port,
                                                 const QSslCertificate &certificate, const QList<QSslError> &errors)
{
    QList<QString> result;
    QList<QString> reasons;
    foreach (const QSslError &error, errors)
    {
        if (!reasons.contains(error.errorString()))
            reasons.append(error.errorString());
    }
    result.append("Connection refused, SSL certificate of " + host + ":" + QString::number(port) + " can't be verified: " +
                  QStringList(reasons).join(", "));
    if (!configuration->GetValueAsString(GetConfigurationKey(host, port)).isEmpty())
        result.append("WARNING: This is not the certificate you previously trusted for this server. It may have been replaced by its "
                      "administrator, but it's also possible that somebody is intercepting your connection!");
    const QString fingerprint = GetFingerprint(certificate);
    if (fingerprint.isEmpty())
        return result;
    result.append("SHA-256 fingerprint of the certificate: " + fingerprint);
    result.append("If you are sure that this fingerprint belongs to the server, you can trust it and reconnect by typing this command "
                  "in this window: /grumpy.trust_certificate " + fingerprint);
    return result;
}
