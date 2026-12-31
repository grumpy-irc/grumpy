//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU Lesser General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU Lesser General Public License for more details.

// Copyright (c) Petr Bena 2020 - 2026

#include <QObject>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QRegularExpression>
#else
#include <QRegExp>
#endif
#include "grep.h"

using namespace GrumpyIRC;

//! Returns the text with every match in it being bold and red
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
static QString highlightMatches(const QRegularExpression &regexp, const QString &text)
#else
static QString highlightMatches(const QRegExp &regexp, const QString &text)
#endif
{
    // Bold is between the color and text, so that a text which starts with a number can't become a part of the color. Color must have
    // 2 digits for the same reason.
    const QString begin = QString(QChar(3)) + "04" + QChar(2);
    const QString end = QString(QChar(3)) + QChar(2);
    QString result;
    int position = 0;
    int last = 0;
    while (position <= text.size())
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        const QRegularExpressionMatch match = regexp.match(text, position);
        const int start = static_cast<int>(match.capturedStart());
        const int length = static_cast<int>(match.capturedLength());
#else
        const int start = regexp.indexIn(text, position);
        const int length = regexp.matchedLength();
#endif
        if (start < 0)
            break;
        // Expression can also match an empty text
        if (length > 0)
        {
            result += text.mid(last, start - last) + begin + text.mid(start, length) + end;
            last = start + length;
        }
        position = start + qMax(1, length);
    }
    return result + text.mid(last);
}

GREP::GREP(QString regex, bool case_sensitive)
{
    this->regex = regex;
    /*if (!this->regex.startsWith("^") && !this->regex.startsWith(".*"))
        this->regex = ".*" + this->regex;
    if (!this->regex.endsWith(".*") && !this->regex.endsWith("$"))
        this->regex += ".*";*/
    this->caseSensitive = case_sensitive;
}

GREP::~GREP()
{

}

bool GREP::IsValid()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QRegularExpression regexp(this->regex);
#else
    QRegExp regexp(this->regex, Qt::CaseSensitive);
#endif
    return regexp.isValid();
}

QList<ScrollbackItem> GREP::Exec(QList<ScrollbackItem> buff)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    QRegularExpression regexp(this->regex);
#else
    QRegExp regexp(this->regex, Qt::CaseSensitive);
#endif
    if (!this->caseSensitive)
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        regexp.setPatternOptions(QRegularExpression::CaseInsensitiveOption);
#else
        regexp.setCaseSensitivity(Qt::CaseInsensitive);
#endif
    QList<ScrollbackItem> results;
    QList<ScrollbackItem> context_buffer;
    int remaining_buffer = 0;
    foreach (ScrollbackItem item, buff)
    {
        // dummy call to fill in all the stuff
        QString original_text = item.GetText();
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        if (regexp.match(original_text).hasMatch())
#else
        if (regexp.indexIn(original_text) != -1)
#endif
        {
            if (this->Highlight)
            {
                item.SetText(highlightMatches(regexp, original_text));
            }
            // we got results, append the context buffer here
            results.append(context_buffer);
            context_buffer.clear();
            results.append(item);
            remaining_buffer = this->Context;
        } 
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        else if (this->MatchNick && regexp.match(item.GetUser().GetNick()).hasMatch())
#else
        else if (this->MatchNick && regexp.indexIn(item.GetUser().GetNick()) != -1)
#endif
        {
            // Nickname matches the regex
            results.append(context_buffer);
            context_buffer.clear();
            results.append(item);
            remaining_buffer = this->Context;
        } else
        {
            if (remaining_buffer > 0)
            {
                remaining_buffer--;
                results.append(item);
            } else
            {
                if (context_buffer.size() >= this->Context)
                    context_buffer.removeFirst();
                context_buffer.append(item);
            }
        }
    }
    return results;
}
