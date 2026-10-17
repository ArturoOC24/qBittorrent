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

#include "mediaprobe.h"

#include "engineprocess.h"

Download::MediaProbe::MediaProbe(QObject *parent)
    : QObject(parent)
    , m_process {new EngineProcess(this)}
{
    connect(m_process, &EngineProcess::errorLine, this, [this](const QString &line)
    {
        if (!m_engine)
            return;
        if (const QString error = m_engine->errorFromLine(line); !error.isEmpty())
            m_lastError = error;
    });
    connect(m_process, &EngineProcess::finished, this, [this](const int exitCode)
    {
        ProbeResult result = m_engine->parseProbe(m_process->readAllOutput(), exitCode);
        if (!result.ok && result.error.isEmpty())
            result.error = m_lastError.isEmpty() ? tr("The link could not be read (exit code %1).").arg(exitCode) : m_lastError;
        emit finished(result);
    });
    connect(m_process, &EngineProcess::failedToStart, this, [this]
    {
        ProbeResult result;
        result.error = tr("Could not start %1.").arg(m_engine->displayName());
        emit finished(result);
    });
}

void Download::MediaProbe::start(const Engine *engine, const QString &url)
{
    m_engine = engine;
    m_lastError.clear();
    const EngineCommand command = engine->command();
    if (command.isEmpty())
    {
        ProbeResult result;
        result.error = tr("%1 was not found. Install it or set its location in Options.").arg(engine->displayName());
        emit finished(result);
        return;
    }
    m_process->start(command, engine->probeArguments(url), false);
}

void Download::MediaProbe::cancel()
{
    m_process->terminate();
}

bool Download::MediaProbe::isRunning() const
{
    return m_process->isRunning();
}
