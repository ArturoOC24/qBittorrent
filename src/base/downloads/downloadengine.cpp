/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent Modern UI fork contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "downloadengine.h"

#include <QFileInfo>
#include <QStandardPaths>

using namespace Qt::Literals::StringLiterals;

Download::Engine::Engine(const SharedEngineSettings *shared)
    : m_shared {shared}
{
}

bool Download::Engine::isAvailable() const
{
    return !command().isEmpty();
}

Download::EngineSession::LineResult Download::EngineSession::parseErrorOutput(const QString &line
    , MediaDownloadParams &params, TransferStats &stats)
{
    Q_UNUSED(line);
    Q_UNUSED(params);
    Q_UNUSED(stats);
    return LineResult::Ignored;
}

bool Download::Engine::isFailedFileLine(const QString &line) const
{
    Q_UNUSED(line);
    return false;
}

int Download::Engine::autoRetryAttempts() const
{
    return 0;
}

QStringList Download::Engine::versionArguments() const
{
    return {u"--version"_s};
}

QStringList Download::Engine::sharedArguments(const bool withRateLimit) const
{
    QStringList args;
    if (!m_shared)
        return args;

    // Saved cookies (captured or imported) take precedence over reading a
    // browser on every run.
    if (m_shared->useCookiesFile && m_shared->cookiesFile.exists())
        args << u"--cookies"_s << m_shared->cookiesFile.toString();
    else if (!m_shared->cookiesFromBrowser.isEmpty())
        args << u"--cookies-from-browser"_s << m_shared->cookiesFromBrowser;

    if (withRateLimit && (m_shared->rateLimitKiB > 0))
        args << u"--limit-rate"_s << (QString::number(m_shared->rateLimitKiB) + u'K');
    return args;
}

QString Download::Engine::findExecutable(const Path &configured, const QString &exeName)
{
    if (!configured.isEmpty())
        return QFileInfo::exists(configured.data()) ? configured.data() : QString();

#ifdef Q_OS_WIN
    return QStandardPaths::findExecutable(exeName + u".exe"_s);
#else
    return QStandardPaths::findExecutable(exeName);
#endif
}

QJsonObject Download::pickFields(const QJsonObject &source, const QStringList &keys)
{
    QJsonObject result;
    for (const QString &key : keys)
    {
        if (const QJsonValue value = source.value(key); !value.isUndefined() && !value.isNull())
            result.insert(key, value);
    }
    return result;
}
