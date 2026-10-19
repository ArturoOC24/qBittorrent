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

#include <memory>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "base/path.h"
#include "downloadtypes.h"

class QUrl;

namespace Download
{
    // How to launch an engine: a program plus fixed leading arguments
    // (e.g. "python" + "-m gallery_dl").
    struct EngineCommand
    {
        QString program;
        QStringList prefixArguments;

        bool isEmpty() const { return program.isEmpty(); }
    };

    // Settings every engine honours (owned by MediaDownloadManager).
    struct SharedEngineSettings
    {
        Path cookiesFile;           // captured/imported cookies.txt
        bool useCookiesFile = true;
        QString cookiesFromBrowser; // read live when no cookies file is used
        int rateLimitKiB = 0;       // per download, 0 = unlimited
    };

    // What querying a link (without downloading) returned.
    struct ProbeResult
    {
        bool ok = false;
        QString error;
        QString title;
        QString thumbnailUrl;
        QJsonObject info;           // metadata, same keys as MediaDownloadParams::info
        QJsonArray formats;         // yt-dlp: offered formats
        QJsonArray entries;         // yt-dlp playlist entries / gallery-dl files
        bool isPlaylist = false;
        int fileCount = -1;
    };

    // Parses the output of one running download. Created per run, so it may
    // keep state (e.g. yt-dlp's per-stream progress).
    class EngineSession
    {
    public:
        virtual ~EngineSession() = default;

        enum class LineResult
        {
            Ignored,    // not a line of ours (kept in the log)
            Consumed,   // ours, nothing to show yet
            Changed     // ours and the download changed
        };

        // Handles one line of standard output; returns true if anything changed.
        virtual bool parseOutput(const QString &line, MediaDownloadParams &params, TransferStats &stats) = 0;
        // Handles one line of standard error (progress some engines print there).
        virtual LineResult parseErrorOutput(const QString &line, MediaDownloadParams &params, TransferStats &stats);
    };

    // An external download program (yt-dlp, gallery-dl). Stateless with regard
    // to individual downloads: everything specific to the program lives here,
    // MediaDownload only keeps state.
    class Engine
    {
    public:
        explicit Engine(const SharedEngineSettings *shared);
        virtual ~Engine() = default;

        virtual EngineType type() const = 0;
        virtual QString displayName() const = 0;

        // Resolved command; empty when the program cannot be found.
        virtual EngineCommand command() const = 0;
        bool isAvailable() const;

        virtual QStringList downloadArguments(const MediaDownloadParams &params, bool restart) const = 0;
        virtual std::unique_ptr<EngineSession> createSession() const = 0;

        virtual QStringList probeArguments(const QString &url) const = 0;
        virtual ProbeResult parseProbe(const QByteArray &output, int exitCode) const = 0;

        // Extracts an error message from a line of standard error, or empty.
        virtual QString errorFromLine(const QString &line) const = 0;
        // Whether this engine is the natural choice for a link.
        virtual bool prefersUrl(const QUrl &url) const = 0;
        // yt-dlp moves finished files from the incomplete to the save folder
        // itself; for other engines MediaDownload does it.
        virtual bool movesCompletedFiles() const = 0;
        // Whether a line of standard error reports a file that could not be
        // downloaded (the run goes on with the next file).
        virtual bool isFailedFileLine(const QString &line) const;
        // How many times a run that left files incomplete is repeated
        // automatically; repeated runs resume partial files and skip done ones.
        virtual int autoRetryAttempts() const;
        // Simultaneous downloads of this engine, and from one site with this
        // engine (0 = no limit besides the global one).
        virtual int maxActiveDownloads() const = 0;
        virtual int maxActivePerSite() const = 0;

        virtual QStringList versionArguments() const;
        // Empty when the program cannot update itself.
        virtual QStringList updateArguments() const = 0;

    protected:
        // Cookie and rate options common to both programs.
        QStringList sharedArguments(bool withRateLimit) const;
        // Finds `exeName` in the configured path or PATH.
        static QString findExecutable(const Path &configured, const QString &exeName);

        const SharedEngineSettings *m_shared = nullptr;
    };

    // Fields kept from an info dict / format entry (keeps the state file small).
    QJsonObject pickFields(const QJsonObject &source, const QStringList &keys);
}
