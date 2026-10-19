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

#include <QObject>
#include <QStringList>

#include "downloadtypes.h"

class QTimer;

namespace Download
{
    class Engine;
    class EngineProcess;
    class EngineSession;
    class MediaProbe;
    struct ProbeResult;

    // One non-torrent download (yt-dlp video, gallery-dl gallery...). Keeps
    // the state; everything specific to the program is done by its Engine.
    class MediaDownload final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(MediaDownload)

    public:
        MediaDownload(MediaDownloadParams params, const Engine *engine, QObject *parent = nullptr);
        ~MediaDownload() override;

        QString id() const;
        QString url() const;
        QString name() const;
        EngineType engine() const;
        QString engineName() const;
        DownloadState state() const;
        int progress() const;            // 0..100
        qint64 totalSize() const;        // bytes, -1 if unknown
        qint64 downloadedSize() const;   // bytes
        qint64 downloadSpeed() const;    // bytes/s
        int eta() const;                 // seconds, -1 if unknown
        int filesDone() const;
        int fileCount() const;           // -1 if unknown or single file
        int failedFiles() const;         // files the last run could not download
        QString errorMessage() const;
        Path savePath() const;
        Path contentPath() const;        // folder with this download's files, may be empty
        Path effectiveFolder() const;    // contentPath, or savePath before it is known
        Path finalFile() const;
        Path mainFile() const;           // the most relevant produced file (largest non-image)
        QString uploader() const;
        QJsonObject info() const;
        QJsonArray requestedFormats() const;
        QJsonArray availableFormats() const;
        QDateTime addedTime() const;
        QDateTime completedTime() const;
        MediaDownloadParams params() const;
        QStringList log() const;         // recent engine output

        bool isFinished() const;         // completed, stopped or errored
        bool isActive() const;           // downloading or moving
        bool canStart() const;           // queued, stopped or errored

        void setName(const QString &name);
        // Hands a stopped download over to another engine (format/range
        // choices do not carry over). Fails while it is running.
        bool setEngine(const Engine *engine);
        // Moves the finished download's folder under `newSavePath`. Fails while it is running.
        bool setLocation(const Path &newSavePath);

        // Starts or resumes: engines continue partial files and skip finished
        // ones, so this also retries the files a previous run left incomplete.
        void start();
        void restart();   // discards previous files and downloads again
        void stop();
        void enqueue();   // waits for a free slot (simultaneous downloads limit)
        // Deletes the files of a stopped download: its folder (only if it is a
        // sub-folder of the save/incomplete folder) and partial files.
        void deleteFiles();

        // Asks the engine again for the metadata and formats (e.g. after new cookies).
        void refreshInfo();
        bool isRefreshingInfo() const;

        // Applies persisted state to a freshly created object (see MediaDownloadManager::load).
        void restoreState(DownloadState state, int progress, qint64 totalSize, const QString &errorMessage);

    signals:
        void updated(Download::MediaDownload *download);
        // Emitted once when a run ends by itself (completed or errored).
        void finished(Download::MediaDownload *download);

    private:
        void setState(DownloadState state);
        void startRun();
        void appendLog(const QString &line);
        void onOutputLine(const QString &line);
        void onErrorLine(const QString &line);
        void onProcessFinished(int exitCode);
        void moveToSaveFolder();
        void applyProbe(const ProbeResult &result);

        MediaDownloadParams m_params;
        const Engine *m_engine = nullptr;
        EngineProcess *m_process = nullptr;
        std::unique_ptr<EngineSession> m_session;
        MediaProbe *m_probe = nullptr;
        bool m_restart = false;
        int m_failedFiles = 0;
        int m_autoRetryRound = 0;
        QTimer *m_retryTimer = nullptr;

        DownloadState m_state = DownloadState::Queued;
        TransferStats m_stats;
        QString m_errorMessage;
        QStringList m_log;
    };
}
