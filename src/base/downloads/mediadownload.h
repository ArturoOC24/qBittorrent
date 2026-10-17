/*
 * Media download manager for qBittorrent (Modern UI fork).
 * Represents a single non-torrent download (currently handled by yt-dlp).
 */

#pragma once

#include <QtContainerFwd>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include "base/path.h"

class QProcess;

namespace Download
{
    enum class EngineType
    {
        YtDlp
    };

    enum class DownloadState
    {
        Queued,
        Downloading,
        Moving,
        Completed,
        Stopped,
        Errored
    };

    // Persisted description of a download job.
    struct MediaDownloadParams
    {
        QString id;
        QString url;
        EngineType engine = EngineType::YtDlp;
        QString name;
        Path savePath;        // final (completed) directory
        Path tempPath;        // intermediate (incomplete) directory; empty = same as savePath
        QString format;       // yt-dlp format selector; empty = engine default
        Path contentPath;     // per-download folder holding the produced files (known once started)
        Path finalFile;       // the file yt-dlp produced, once done
        QDateTime addedOn;
        QDateTime completedOn;
        // What yt-dlp reported about the media: metadata and the chosen format
        // (info), the formats actually downloaded and every format offered.
        QJsonObject info;
        QJsonArray requestedFormats;
        QJsonArray availableFormats;

        QJsonObject toJson() const;
        static MediaDownloadParams fromJson(const QJsonObject &obj);
    };

    class MediaDownload final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(MediaDownload)

    public:
        MediaDownload(MediaDownloadParams params, Path enginePath, QObject *parent = nullptr);
        ~MediaDownload() override;

        QString id() const;
        QString url() const;
        QString name() const;
        EngineType engine() const;
        DownloadState state() const;
        int progress() const;            // 0..100
        qint64 totalSize() const;        // bytes, -1 if unknown
        qint64 downloadedSize() const;   // bytes
        qint64 downloadSpeed() const;    // bytes/s
        int eta() const;                 // seconds, -1 if unknown
        QString errorMessage() const;
        Path savePath() const;
        Path contentPath() const;       // folder with this download's files, may be empty
        Path finalFile() const;
        QJsonObject info() const;
        QJsonArray requestedFormats() const;
        QJsonArray availableFormats() const;
        QDateTime addedTime() const;
        QDateTime completedTime() const;
        MediaDownloadParams params() const;

        bool isFinished() const;         // completed, stopped or errored

        void setName(const QString &name);
        // Moves the finished download's folder under `newSavePath`. Fails while it is running.
        bool setLocation(const Path &newSavePath);

        void start();     // starts or resumes (yt-dlp continues partial files)
        void restart();   // discards partial/previous files and downloads again
        void stop();
        void enqueue();
        // Asks yt-dlp again for the metadata and formats (e.g. after new cookies).
        void refreshInfo();
        bool isRefreshingInfo() const;   // waits for a free slot (simultaneous downloads limit)

        // Applies persisted state to a freshly created object (see MediaDownloadManager::load).
        void restoreState(DownloadState state, int progress, qint64 totalSize, const QString &errorMessage);

    signals:
        void updated(MediaDownload *download);
        void finished(MediaDownload *download);

    private:
        void setState(DownloadState state);
        void buildProcess();
        void onReadyReadStandardOutput();
        void onReadyReadStandardError();
        void onProcessFinished(int exitCode);
        void parseLine(const QString &line);

        MediaDownloadParams m_params;
        Path m_enginePath;
        QProcess *m_process = nullptr;
        QByteArray m_stdoutBuffer;
        QByteArray m_stderrBuffer;
        QProcess *m_infoProcess = nullptr;

        bool m_fresh = false;

        // yt-dlp fetches video and audio as separate streams, one after another,
        // and reports progress per stream. These fields stitch them together.
        QList<qint64> m_streamSizes;  // announced size of each stream, -1 if unknown
        int m_streamCount = 1;
        int m_streamIndex = 0;
        qint64 m_doneBytes = 0;       // bytes of the streams already finished
        QString m_currentFile;
        qint64 m_streamLastTotal = -1;
        DownloadState m_state = DownloadState::Queued;
        int m_progress = 0;
        qint64 m_totalSize = -1;
        qint64 m_downloadedSize = 0;
        qint64 m_downloadSpeed = 0;
        int m_eta = -1;
        QString m_errorMessage;
    };
}
