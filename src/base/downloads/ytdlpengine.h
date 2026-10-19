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
    // User options for yt-dlp (Options dialog, "yt-dlp" page).
    struct YtDlpOptions
    {
        int maxActiveDownloads = 0;   // downloads of this engine at once, 0 = only the global limit
        int maxActivePerSite = 0;     // from one site at once, 0 = unlimited
        Path executable;               // empty = PATH
        Path ffmpegPath;               // empty = PATH
        QString defaultFormat;         // -f selector; empty = yt-dlp default
        QString filenameTemplate;      // output template without extension; empty = default
        QString mergeFormat;           // mp4, mkv, webm... empty = automatic
        bool extractAudio = false;
        QString audioFormat;
        bool writeSubs = false;
        bool writeAutoSubs = false;
        QString subLangs;
        bool embedSubs = false;
        bool embedThumbnail = false;
        bool embedMetadata = true;
        bool embedChapters = true;
        bool writeThumbnail = true;
        bool sponsorBlock = false;
        int concurrentFragments = 1;
        QString extraArguments;
    };

    class YtDlpEngine final : public Engine
    {
    public:
        explicit YtDlpEngine(const SharedEngineSettings *shared);

        YtDlpOptions options() const;
        void setOptions(const YtDlpOptions &options);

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
        QStringList updateArguments() const override;
        int maxActiveDownloads() const override;
        int maxActivePerSite() const override;

        // Keys kept from yt-dlp's info dict / format entries.
        static const QStringList &infoKeys();
        static const QStringList &formatKeys();

    private:
        QString outputTemplate() const;

        SettingValue<Path> m_executable;
        SettingValue<Path> m_ffmpegPath;
        SettingValue<QString> m_defaultFormat;
        SettingValue<QString> m_filenameTemplate;
        SettingValue<QString> m_mergeFormat;
        SettingValue<bool> m_extractAudio;
        SettingValue<QString> m_audioFormat;
        SettingValue<bool> m_writeSubs;
        SettingValue<bool> m_writeAutoSubs;
        SettingValue<QString> m_subLangs;
        SettingValue<bool> m_embedSubs;
        SettingValue<bool> m_embedThumbnail;
        SettingValue<bool> m_embedMetadata;
        SettingValue<bool> m_embedChapters;
        SettingValue<bool> m_writeThumbnail;
        SettingValue<bool> m_sponsorBlock;
        SettingValue<int> m_concurrentFragments;
        SettingValue<QString> m_extraArguments;
        SettingValue<int> m_maxActiveDownloads;
        SettingValue<int> m_maxActivePerSite;
    };
}
