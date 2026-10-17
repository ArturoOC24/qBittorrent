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

#include <QAbstractListModel>
#include <QList>

namespace BitTorrent
{
    class Torrent;
}

namespace Download
{
    class MediaDownload;
}

// Unified view of every download, whatever its engine: BitTorrent torrents and
// media (yt-dlp, gallery-dl) downloads side by side.
class AllDownloadsModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AllDownloadsModel)

public:
    enum Column
    {
        ADL_NAME,
        ADL_TYPE,
        ADL_SIZE,
        ADL_PROGRESS,
        ADL_STATUS,
        ADL_SPEED,
        ADL_ETA,
        ADL_SAVE_PATH,

        NB_COLUMNS
    };

    explicit AllDownloadsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    BitTorrent::Torrent *torrentForRow(int row) const;
    Download::MediaDownload *mediaForRow(int row) const;

private:
    enum class Kind { Torrent, Media };
    struct Entry
    {
        Kind kind = Kind::Torrent;
        BitTorrent::Torrent *torrent = nullptr;
        Download::MediaDownload *media = nullptr;
    };

    void addTorrent(BitTorrent::Torrent *torrent);
    void removeTorrent(BitTorrent::Torrent *torrent);
    void updateTorrents(const QList<BitTorrent::Torrent *> &torrents);
    void addMedia(Download::MediaDownload *media);
    void removeMedia(Download::MediaDownload *media);
    void updateMedia(Download::MediaDownload *media);

    int rowOfTorrent(const BitTorrent::Torrent *torrent) const;
    int rowOfMedia(const Download::MediaDownload *media) const;

    QVariant torrentData(const BitTorrent::Torrent *torrent, int column) const;
    QVariant mediaData(const Download::MediaDownload *media, int column) const;

    QList<Entry> m_rows;
};
