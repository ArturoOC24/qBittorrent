/*
 * Media download manager for qBittorrent (Modern UI fork).
 * Owns all non-torrent downloads (yt-dlp today) and their settings.
 */

#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include "base/path.h"
#include "base/settingvalue.h"
#include "mediadownload.h"

namespace Download
{
    class MediaDownloadManager final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(MediaDownloadManager)

    public:
        static void initInstance();
        static void freeInstance();
        static MediaDownloadManager *instance();

        QList<MediaDownload *> downloads() const;

        // Create, register, persist and start a new download. Returns nullptr on
        // failure (e.g. the engine binary cannot be found).
        MediaDownload *addDownload(const QString &url, const QString &format = {});
        void removeDownload(MediaDownload *download, bool deleteFiles = false);

        // yt-dlp executable. Empty / relative "yt-dlp" is resolved via PATH.
        Path enginePath() const;
        void setEnginePath(const Path &path);
        bool isEngineAvailable() const;

        // Folders. By default these reuse the BitTorrent session's completed /
        // incomplete folders; a non-empty override takes precedence.
        Path downloadFolderOverride() const;
        void setDownloadFolderOverride(const Path &path);
        Path tempFolderOverride() const;
        void setTempFolderOverride(const Path &path);

        // Resolved folders actually used for new downloads.
        Path resolvedDownloadFolder() const;
        Path resolvedTempFolder() const;

        QString defaultFormat() const;
        void setDefaultFormat(const QString &format);

    signals:
        void downloadAdded(MediaDownload *download);
        void downloadAboutToBeRemoved(MediaDownload *download);
        void downloadUpdated(MediaDownload *download);

    private:
        MediaDownloadManager();
        ~MediaDownloadManager() override;

        Path resolvedEnginePath() const;
        void load();
        void store() const;

        static MediaDownloadManager *m_instance;

        QList<MediaDownload *> m_downloads;

        SettingValue<Path> m_enginePath;
        SettingValue<Path> m_downloadFolderOverride;
        SettingValue<Path> m_tempFolderOverride;
        SettingValue<QString> m_defaultFormat;
    };
}
