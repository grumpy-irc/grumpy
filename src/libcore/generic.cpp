//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#include "definitions.h"

#include <QDataStream>
#include <QFile>
#include "generic.h"
#include "exception.h"
#include "profiler.h"
#include "networksession.h"
#include "scrollback.h"

using namespace GrumpyIRC;

bool Generic::String2Bool(const QString &string, bool invalid)
{
    if (string.toLower() == "true")
        return true;
    else if (string.toLower() == "false")
        return false;
    return invalid;
}

QString Generic::Bool2String(bool boolean)
{
    if (boolean)
        return "true";
    return "false";
}

bool GrumpyIRC::Generic::Int2Bool(int integer)
{
    return integer != 0;
}

bool Generic::IsGrumpyd(Scrollback *window)
{
    if (window && window->GetSession())
        return window->GetSession()->GetType() == SessionType_Grumpyd;

    return false;
}

QStringList Generic::Trim(QStringList list)
{
    QStringList result;
    foreach (QString item, list)
        if (!item.isEmpty())
            result << item;
    return result;
}

int GrumpyIRC::Generic::Bool2Int(bool value)
{
    if (value)
        return 1;
    else
        return 0;
}

QByteArray Generic::VariantToByteArray(const QVariant &data)
{
    QByteArray result;
    QDataStream stream(&result, QIODevice::ReadWrite);
    stream << data;
    return result;
}

QVariant Generic::VariantFromByteArray(QByteArray &data)
{
    QDataStream stream(&data, QIODevice::ReadWrite);
    QVariant result;
    stream >> result;
    return result;
}

QHash<QString, QVariant> Generic::MergeHash(QHash<QString, QVariant> &x, const QHash<QString, QVariant> &y)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    foreach (QString key, y.keys())
    {
        if (x.contains(key))
            x[key] = y[key];
        else
            x.insert(key, y[key]);
    }
    return x;
}

QList<QVariant> Generic::QStringListToQVariantList(const QList<QString> &list)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    QList<QVariant> results;

    foreach (QString item, list)
        results.append(QVariant(item));

    return results;
}

QList<int> Generic::QVariantListToIntList(const QList<QVariant> &list)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    QList<int> results;

    foreach (QVariant item, list)
        results.append(item.toInt());

    return results;
}

QList<QVariant> Generic::QIntListToVariantList(const QList<int> &list)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    QList<QVariant> results;

    foreach (int item, list)
        results.append(QVariant(item));

    return results;
}

QString Generic::ExpandedString(QString string, unsigned int minimum_size, unsigned int maximum_size)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    if (maximum_size != 0 && minimum_size > maximum_size)
        throw new Exception("Maximum size smaller than minimum size", BOOST_CURRENT_FUNCTION);

    if (maximum_size > 0 && static_cast<unsigned int>(string.size()) > maximum_size)
    {
        if (maximum_size < 4)
        {
            string = string.mid(0, maximum_size);
        } else
        {
            string = string.mid(0, maximum_size - 3);
            string += "...";
        }
        return string;
    }

    while (static_cast<unsigned int>(string.size()) < minimum_size)
        string += " ";

    return string;
}

int Generic::LongestString(const QList<QString> &list)
{
    int longest = 0;
    foreach (QString item, list)
    {
        if (item.size() > longest)
            longest = item.size();
    }
    return longest;
}

QString Generic::GetResource(const QString &name)
{
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly))
        throw new Exception("Unable to open internal resource: " + name, BOOST_CURRENT_FUNCTION);

    return QString(file.readAll());
}


//! Returns position after a number of color that starts here, or the same position if there is none
static int skipColor(const QString &text, int position, int min_digits, int max_digits, bool hex)
{
    int digits = 0;
    while (digits < max_digits && position + digits < text.size())
    {
        const char c = text.at(position + digits).toLatin1();
        if (!((c >= '0' && c <= '9') || (hex && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))))
            break;
        digits++;
    }
    return digits < min_digits ? position : position + digits;
}

QString Generic::StripSpecial(QString text)
{
    GRUMPY_PROFILER_INCRCALL(BOOST_CURRENT_FUNCTION);
    // See https://modern.ircdocs.horse/formatting.html
    QString result;
    result.reserve(text.size());
    int position = 0;
    while (position < text.size())
    {
        const QChar symbol = text.at(position++);
        switch (symbol.unicode())
        {
            case 0x01: // CTCP, underline in older versions of grumpy
            case 0x02: // bold
            case 0x0f: // reset
            case 0x10: // italic in older versions of grumpy
            case 0x11: // monospace
            case 0x16: // reverse
            case 0x1d: // italic
            case 0x1e: // strikethrough
            case 0x1f: // underline
                break;
            case 0x03: // color
            case 0x04: // color in RRGGBB format
            {
                const bool hex = symbol.unicode() == 0x04;
                const int min_digits = hex ? 6 : 1;
                const int max_digits = hex ? 6 : 2;
                const int foreground = skipColor(text, position, min_digits, max_digits, hex);
                if (foreground == position)
                    break;
                position = foreground;
                // Comma is a part of the code only if there is a background color
                if (position < text.size() && text.at(position) == ',')
                {
                    const int background = skipColor(text, position + 1, min_digits, max_digits, hex);
                    if (background != position + 1)
                        position = background;
                }
                break;
            }
            default:
                result.append(symbol);
                break;
        }
    }
    return result;
}


Generic::HostInfo Generic::GetHostPortInfo(QString target, int default_port)
{
    target = target.trimmed();
    Generic::HostInfo info;
    info.Port = default_port;
    info.Host = target;

    if (!target.contains(":"))
    {
        return info;
    }

    int p;
    bool success = true;

    // Detect IPv6: [::1]:50
    if (target.startsWith("["))
    {
        // This could be IPv6
        QString ip = target.mid(1);
        if (!ip.contains("]"))
        {
            info.Invalid = true;
            return info;
        }

        // Let's extract IPv6
        ip = ip.mid(0, ip.indexOf("]"));
        info.Host = ip;

        // Now get port if there is any
        QString port = target.mid(target.indexOf("]") + 1);
        if (port.isEmpty())
        {
            // there is no port
            return info;
        }

        p = port.toInt(&success);
        if (!success)
        {
            info.Invalid = true;
            return info;
        }
        info.Port = p;
        return info;
    }

    // This is either IPv4 or string
    info.Host = target.mid(0, target.indexOf(":"));
#ifdef QT_VERSION
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    p = target.mid(target.indexOf(":") + 1).toInt(&success);
#else
    p = target.midRef(target.indexOf(":") + 1).toInt(&success);
#endif
#endif
    if (!success)
    {
        info.Invalid = true;
        return info;
    }
    info.Port = p;
    return info;
}

bool Generic::SecondsToTimeSpan(int time, int *days, int *hours, int *minutes, int *seconds)
{
    if (time < 0)
        return false;

    int remaining_time = time;
    *days = remaining_time / (60 * 60 * 24);
    remaining_time -= *days * (60 * 60 * 24);
    *hours = remaining_time / (60 * 60);
    remaining_time -= *hours * (60 * 60);
    *minutes = remaining_time / 60;
    remaining_time -= *minutes * 60;
    *seconds = remaining_time;
    return true;
}

QString Generic::DoubleDigit(int digit)
{
    if (digit < 0)
        return QString::number(digit);
    if (digit >= 10)
        return QString::number(digit);
    return "0" + QString::number(digit);
}

bool Generic::IsValidFileName(QString file)
{
    if (file.length() > 512)
        return false;
    if (file.contains("/") || file.contains(("\\")) || file.contains("\n") ||
        file == "." || file == "..")
        return false;
    return true;
}


QString Generic::String2ValidPath(QString path)
{
    return path.replace("/", "_slash_").replace("\\", "_bslash_").replace(":", "_colon_").replace(" ", "_");
}
