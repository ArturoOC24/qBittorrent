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

#pragma once

#include <QObject>
#include <QStringList>

class QProcess;

namespace Download
{
    struct EngineCommand;

    // A yt-dlp / gallery-dl process: UTF-8, unbuffered output split into lines.
    // Destroying it (or calling terminate()) kills the process without
    // emitting finished(), so owners never react to their own teardown.
    class EngineProcess final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(EngineProcess)

    public:
        explicit EngineProcess(QObject *parent = nullptr);
        ~EngineProcess() override;

        // In line mode standard output is emitted line by line; otherwise it is
        // collected for readAllOutput() (one-shot JSON commands).
        void start(const EngineCommand &command, const QStringList &arguments, bool lineMode = true);
        // Kills the process and waits for it to exit (its files are released).
        void terminate();
        bool isRunning() const;

        // Collected standard output (when started without line mode).
        QByteArray readAllOutput();

    signals:
        void outputLine(const QString &line);
        void errorLine(const QString &line);
        void finished(int exitCode);
        void failedToStart();

    private:
        void readLines(QByteArray &buffer, const QByteArray &data, bool isError);

        QProcess *m_process = nullptr;
        QByteArray m_outBuffer;
        QByteArray m_errBuffer;
        bool m_lineMode = true;
    };
}
