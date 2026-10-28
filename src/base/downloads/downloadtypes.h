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

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include "base/path.h"

namespace Download
{
    // External program that performs a media download.
    enum class EngineType
    {
        YtDlp,
        GalleryDl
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
        QString selection;    // yt-dlp format selector / gallery-dl file range; empty = engine default
        Path contentPath;     // per-download folder holding the produced files (known once started)
        Path finalFile;       // the (last) file the engine produced
        QDateTime addedOn;
        QDateTime completedOn;
        // What the engine reported about the media: metadata (info), what was
        // actually downloaded and everything that was offered.
        QJsonObject info;
        QJsonArray requestedFormats;
        QJsonArray availableFormats;

        QJsonObject toJson() const;
        static MediaDownloadParams fromJson(const QJsonObject &obj);
    };

    // Live transfer figures, updated by the engine session while running.
    struct TransferStats
    {
        int progress = 0;            // 0..100
        qint64 totalSize = -1;       // bytes, -1 if unknown
        qint64 downloadedSize = 0;   // bytes
        qint64 downloadSpeed = 0;    // bytes/s
        int eta = -1;                // seconds, -1 if unknown
        int filesDone = 0;           // multi-file engines (gallery-dl)
        int fileCount = -1;          // -1 if unknown
        bool finishing = false;      // all data received, post-processing/moving
    };

    QString engineId(EngineType engine);
    // A link reduced to what identifies the media, to spot duplicates:
    // scheme, "www.", fragment, trailing slash and tracking parameters are
    // ignored, and YouTube links of the same video map to the same key.
    QString normalizedUrl(const QString &url);
    EngineType engineFromId(const QString &id);
}
