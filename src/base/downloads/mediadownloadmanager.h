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

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include "base/path.h"
#include "base/settingvalue.h"
#include "downloadengine.h"
#include "mediadownload.h"

class QTimer;

namespace Download
{
    class GalleryDlEngine;
    class YtDlpEngine;

    // Options shared by every media engine (Options dialog, "yt-dlp" page).
    struct MediaDownloadOptions
    {
        int maxActiveDownloads = 3;    // all media downloads together, 0 = unlimited
        int rateLimitKiB = 0;          // per download, 0 = unlimited
        QString cookiesFromBrowser;    // empty = none
        bool useCookiesFile = true;    // use the captured/imported cookies.txt when present
        bool showAddDialog = true;     // pick formats before downloading
        bool watchClipboard = false;   // offer to download links copied to the clipboard
        bool notifyOnCompletion = true;
    };

    // What the add dialog already knows about a new download.
    struct AddDownloadParams
    {
        QString url;
        EngineType engine = EngineType::YtDlp;
        QString selection;             // format selector / file range; empty = default
        Path savePath;                 // empty = default folder
        QJsonObject info;
        QJsonArray formats;
    };

    // Owns all non-torrent downloads, the engines and the download queue.
    class MediaDownloadManager final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(MediaDownloadManager)

    public:
        enum class QueueMove { Top, Up, Down, Bottom };

        static void initInstance();
        static void freeInstance();
        static MediaDownloadManager *instance();

        QList<MediaDownload *> downloads() const;
        // The download of the same link (see normalizedUrl()), if any.
        MediaDownload *findDownload(const QString &url) const;

        // Creates, registers, persists and starts (or queues) a new download.
        MediaDownload *addDownload(const AddDownloadParams &params);
        MediaDownload *addDownload(const QString &url);
        void removeDownload(MediaDownload *download, bool deleteFiles = false);
        // Moves a download to another engine (and tab), restarting it there.
        bool switchEngine(MediaDownload *download, EngineType engine);

        // Starts a download, or queues it when the simultaneous limit is
        // reached; `force` ignores the limit (like "Force Start" for torrents).
        void startDownload(MediaDownload *download, bool force = false);

        // Download queue (list order): unfinished downloads start in this
        // order when a simultaneous limit is set.
        void moveInQueue(const QList<MediaDownload *> &downloads, QueueMove move);
        // 1-based position among unfinished downloads; 0 when completed.
        int queuePosition(const MediaDownload *download) const;
        bool isQueueingEnabled() const;

        // Engines
        Engine *engine(EngineType type) const;
        YtDlpEngine *ytDlp() const;
        GalleryDlEngine *galleryDl() const;
        // The engine a link should go to (gallery-dl for its preferred sites,
        // yt-dlp otherwise), considering which engines are installed.
        EngineType engineForUrl(const QString &url) const;
        bool isEngineAvailable(EngineType type) const;
        // Folder for engine binaries downloaded by the application.
        Path enginesFolder() const;

        // Folders. By default these reuse the BitTorrent session's completed /
        // incomplete folders; a non-empty override takes precedence.
        Path downloadFolderOverride() const;
        void setDownloadFolderOverride(const Path &path);
        Path tempFolderOverride() const;
        void setTempFolderOverride(const Path &path);
        Path resolvedDownloadFolder() const;
        Path resolvedTempFolder() const;

        MediaDownloadOptions options() const;
        void setOptions(const MediaDownloadOptions &options);
        // Where captured/imported cookies are kept (Netscape cookies.txt).
        Path cookiesFile() const;
        // Call after the engines' own options changed.
        void notifyOptionsChanged();

    signals:
        void downloadAdded(Download::MediaDownload *download);
        void downloadAboutToBeRemoved(Download::MediaDownload *download);
        void downloadUpdated(Download::MediaDownload *download);
        void downloadCompleted(Download::MediaDownload *download);
        void downloadFailed(Download::MediaDownload *download);
        void queueChanged();
        void optionsChanged();

    private:
        MediaDownloadManager();
        ~MediaDownloadManager() override;

        void load();
        void scheduleStore();
        void storeNow() const;
        void watch(MediaDownload *download);
        void onDownloadFinished(MediaDownload *download);
        int activeCount() const;
        // Whether the simultaneous limits (global and per site) leave room for it.
        bool hasFreeSlot(const MediaDownload *download) const;
        void startNextQueued();
        void invalidateQueuePositions();
        void updateSharedSettings();

        static MediaDownloadManager *m_instance;

        QList<MediaDownload *> m_downloads;
        SharedEngineSettings m_shared;
        std::unique_ptr<YtDlpEngine> m_ytDlp;
        std::unique_ptr<GalleryDlEngine> m_galleryDl;
        QTimer *m_storeTimer = nullptr;
        bool m_shuttingDown = false;
        mutable QHash<const MediaDownload *, int> m_queuePositions;
        mutable bool m_queuePositionsValid = false;

        SettingValue<Path> m_downloadFolderOverride;
        SettingValue<Path> m_tempFolderOverride;
        SettingValue<int> m_maxActiveDownloads;
        SettingValue<int> m_rateLimitKiB;
        SettingValue<QString> m_cookiesFromBrowser;
        SettingValue<bool> m_useCookiesFile;
        SettingValue<bool> m_showAddDialog;
        SettingValue<bool> m_watchClipboard;
        SettingValue<bool> m_notifyOnCompletion;
    };
}
