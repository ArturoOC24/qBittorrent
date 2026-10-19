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

#include <QString>

#include "base/settingvalue.h"
#include "downloadengine.h"

namespace Download
{
    // User options for gallery-dl (Options dialog, "gallery-dl" page).
    struct GalleryDlOptions
    {
        int maxActiveDownloads = 0;   // downloads of this engine at once, 0 = only the global limit
        int maxActivePerSite = 1;     // from one site at once, 0 = unlimited
        Path executable;          // empty = PATH (gallery-dl, or "python -m gallery_dl")
        QString filenameFormat;   // -f; empty = gallery-dl default
        bool useArchive = true;   // --download-archive: skip files downloaded before
        int retries = 4;          // HTTP retries per file (-R)
        int autoRetries = 3;      // repeat the run this many times when files failed
        double sleepSeconds = 0;  // --sleep between files
        QString ugoiraFormat;     // --ugoira (Pixiv animations); empty = keep original
        QString preferredSites;   // extra comma-separated sites routed to gallery-dl (besides the built-in ones)
        QString extraArguments;
    };

    class GalleryDlEngine final : public Engine
    {
    public:
        GalleryDlEngine(const SharedEngineSettings *shared, Path archiveFile);

        GalleryDlOptions options() const;
        void setOptions(const GalleryDlOptions &options);

        EngineType type() const override;
        QString displayName() const override;
        EngineCommand command() const override;

        QStringList downloadArguments(const MediaDownloadParams &params, bool restart) const override;
        std::unique_ptr<EngineSession> createSession() const override;
        QStringList probeArguments(const QString &url) const override;
        ProbeResult parseProbe(const QByteArray &output, int exitCode) const override;
        QString errorFromLine(const QString &line) const override;
        bool prefersUrl(const QUrl &url) const override;
        bool movesCompletedFiles() const override;
        bool isFailedFileLine(const QString &line) const override;
        int autoRetryAttempts() const override;
        QStringList updateArguments() const override;
        int maxActiveDownloads() const override;
        int maxActivePerSite() const override;

        static QString defaultPreferredSites();

    private:
        Path m_archiveFile;
        mutable EngineCommand m_cachedCommand;
        mutable Path m_cachedFor;
        mutable bool m_commandResolved = false;

        SettingValue<Path> m_executable;
        SettingValue<QString> m_filenameFormat;
        SettingValue<bool> m_useArchive;
        SettingValue<int> m_retries;
        SettingValue<int> m_autoRetries;
        SettingValue<double> m_sleepSeconds;
        SettingValue<QString> m_ugoiraFormat;
        SettingValue<QString> m_preferredSites;
        SettingValue<QString> m_extraArguments;
        SettingValue<int> m_maxActiveDownloads;
        SettingValue<int> m_maxActivePerSite;
    };
}
