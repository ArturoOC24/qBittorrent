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

#include <optional>

#include <QAbstractListModel>
#include <QList>

#include "base/downloads/downloadtypes.h"

namespace Download
{
    class MediaDownload;
    class MediaDownloadManager;
}

// Media downloads of one engine (or all), in queue order.
class MediaDownloadsModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaDownloadsModel)

public:
    enum Column
    {
        // Same order and names as the transfer list where they apply.
        MDL_QUEUE_POSITION,
        MDL_NAME,
        MDL_SIZE,
        MDL_PROGRESS,
        MDL_STATUS,
        MDL_SPEED,
        MDL_ETA,
        MDL_DOWNLOADED,
        MDL_REMAINING,
        MDL_FILES,
        MDL_ADD_DATE,
        MDL_COMPLETION_DATE,
        MDL_SAVE_PATH,
        MDL_DOWNLOAD_PATH,
        // Engine metadata
        MDL_SITE,
        MDL_UPLOADER,
        MDL_DURATION,
        MDL_RESOLUTION,
        MDL_FORMAT,
        MDL_CONTAINER,
        MDL_URL,

        NB_COLUMNS
    };

    // With no engine, every media download is listed.
    explicit MediaDownloadsModel(std::optional<Download::EngineType> engine, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    Download::MediaDownload *downloadForRow(int row) const;
    int rowForDownload(const Download::MediaDownload *download) const;

private:
    bool accepts(const Download::MediaDownload *download) const;
    void reload();
    void onDownloadAdded(Download::MediaDownload *download);
    void onDownloadAboutToBeRemoved(Download::MediaDownload *download);
    void onDownloadUpdated(Download::MediaDownload *download);

    Download::MediaDownloadManager *m_manager = nullptr;
    std::optional<Download::EngineType> m_engine;
    QList<Download::MediaDownload *> m_rows;
};
