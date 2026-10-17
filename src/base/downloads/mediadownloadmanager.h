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
    // User options for the yt-dlp engine (Options dialog, "yt-dlp" page).
    struct MediaDownloadOptions
    {
        // Saving
        QString filenameTemplate;      // yt-dlp template without extension; empty = default
        // Quality / post-processing
        QString mergeFormat;           // mp4, mkv, webm... empty = yt-dlp default
        bool extractAudio = false;
        QString audioFormat = QStringLiteral("mp3");
        // Subtitles, metadata
        bool writeSubs = false;
        bool writeAutoSubs = false;
        QString subLangs = QStringLiteral("en.*,es.*");
        bool embedSubs = false;
        bool embedThumbnail = false;
        bool embedMetadata = true;
        bool embedChapters = true;
        bool writeThumbnail = true;
        bool sponsorBlock = false;
        // Network / queue
        int maxActiveDownloads = 3;    // 0 = unlimited
        int rateLimitKiB = 0;          // 0 = unlimited
        int concurrentFragments = 1;
        QString cookiesFromBrowser;    // empty = none
        bool useCookiesFile = true;    // use the captured/imported cookies.txt when present
        Path ffmpegPath;               // empty = PATH
        QString extraArguments;
        bool showAddDialog = true;     // pick formats before downloading
    };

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
        // Same, with what the add dialog already knows: a save folder (empty =
        // default) and the info/formats fetched beforehand, shown right away.
        MediaDownload *addDownload(const QString &url, const QString &format, const Path &savePath
            , const QJsonObject &info, const QJsonArray &formats);
        void removeDownload(MediaDownload *download, bool deleteFiles = false);

        // Download queue (list order), like the torrent queue: unfinished
        // downloads start in this order when a simultaneous limit is set.
        enum class QueueMove { Top, Up, Down, Bottom };
        void moveInQueue(const QList<MediaDownload *> &downloads, QueueMove move);
        // 1-based position among unfinished downloads; 0 when completed.
        int queuePosition(const MediaDownload *download) const;
        bool isQueueingEnabled() const;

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

        MediaDownloadOptions options() const;
        void setOptions(const MediaDownloadOptions &options);

        // Engine settings shared by every download: executable, arguments built
        // from the options and the output template.
        Path resolvedEnginePath() const;
        QStringList engineArguments() const;
        // Where captured/imported cookies are kept (Netscape cookies.txt).
        Path cookiesFile() const;
        // Arguments needed just to query a link (cookies...).
        QStringList probeArguments() const;
        QString outputTemplate() const;

    signals:
        void downloadAdded(MediaDownload *download);
        void downloadAboutToBeRemoved(MediaDownload *download);
        void downloadUpdated(MediaDownload *download);
        void queueChanged();
        void optionsChanged();

    private:
        MediaDownloadManager();
        ~MediaDownloadManager() override;

        void load();
        void loadOptions();
        void saveOptions() const;
        int activeCount() const;
        void startNextQueued();
        void watch(MediaDownload *download);
        void store() const;

        static MediaDownloadManager *m_instance;

        QList<MediaDownload *> m_downloads;

        SettingValue<Path> m_enginePath;
        SettingValue<Path> m_downloadFolderOverride;
        SettingValue<Path> m_tempFolderOverride;
        SettingValue<QString> m_defaultFormat;
        MediaDownloadOptions m_options;
    };
}
