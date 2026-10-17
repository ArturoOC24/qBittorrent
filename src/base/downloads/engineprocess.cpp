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

#include "engineprocess.h"

#include <QProcess>
#include <QProcessEnvironment>

#include "downloadengine.h"

using namespace Qt::Literals::StringLiterals;

Download::EngineProcess::EngineProcess(QObject *parent)
    : QObject(parent)
{
}

Download::EngineProcess::~EngineProcess()
{
    terminate();
}

void Download::EngineProcess::start(const EngineCommand &command, const QStringList &arguments, const bool lineMode)
{
    terminate();
    m_lineMode = lineMode;

    m_process = new QProcess(this);
    // Both engines are Python programs: force UTF-8 so non-ASCII titles and
    // paths survive the pipe, and unbuffered output for live progress.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"PYTHONUTF8"_s, u"1"_s);
    env.insert(u"PYTHONUNBUFFERED"_s, u"1"_s);
    env.insert(u"PYTHONIOENCODING"_s, u"utf-8"_s);
    m_process->setProcessEnvironment(env);
    m_process->setProgram(command.program);
    m_process->setArguments(command.prefixArguments + arguments);

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]
    {
        if (m_lineMode)
            readLines(m_outBuffer, m_process->readAllStandardOutput(), false);
        else
            m_outBuffer += m_process->readAllStandardOutput();
    });
    connect(m_process, &QProcess::readyReadStandardError, this, [this]
    {
        readLines(m_errBuffer, m_process->readAllStandardError(), true);
    });
    connect(m_process, &QProcess::finished, this, [this](const int exitCode)
    {
        // Flush a last line without a trailing newline.
        if (m_lineMode && !m_outBuffer.isEmpty())
            readLines(m_outBuffer, "\n", false);
        if (!m_errBuffer.isEmpty())
            readLines(m_errBuffer, "\n", true);
        emit finished(exitCode);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](const QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
            emit failedToStart();
    });

    m_outBuffer.clear();
    m_errBuffer.clear();
    m_process->start(QIODevice::ReadOnly);
}

void Download::EngineProcess::terminate()
{
    if (!m_process)
        return;

    m_process->disconnect(this);
    if (m_process->state() != QProcess::NotRunning)
    {
        m_process->kill();
        m_process->waitForFinished(3000);
    }
    m_process->deleteLater();
    m_process = nullptr;
}

bool Download::EngineProcess::isRunning() const
{
    return m_process && (m_process->state() != QProcess::NotRunning);
}

QByteArray Download::EngineProcess::readAllOutput()
{
    if (m_process && !m_lineMode)
        m_outBuffer += m_process->readAllStandardOutput();
    return m_outBuffer;
}

void Download::EngineProcess::readLines(QByteArray &buffer, const QByteArray &data, const bool isError)
{
    buffer += data;
    qsizetype newlinePos = 0;
    while ((newlinePos = buffer.indexOf('\n')) >= 0)
    {
        const QString line = QString::fromUtf8(buffer.left(newlinePos)).trimmed();
        buffer.remove(0, newlinePos + 1);
        if (line.isEmpty())
            continue;
        if (isError)
            emit errorLine(line);
        else
            emit outputLine(line);
    }
}
