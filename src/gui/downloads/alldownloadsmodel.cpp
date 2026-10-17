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

#include "alldownloadsmodel.h"

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "downloadtext.h"
#include "downloadvisuals.h"

using namespace Qt::Literals::StringLiterals;

AllDownloadsModel::AllDownloadsModel(QObject *parent)
    : QAbstractListModel(parent)
{
    auto *session = BitTorrent::Session::instance();
    for (BitTorrent::Torrent *torrent : session->torrents())
        m_rows.append({Kind::Torrent, torrent, nullptr});

    connect(session, &BitTorrent::Session::torrentAdded, this, &AllDownloadsModel::addTorrent);
    connect(session, &BitTorrent::Session::torrentAboutToBeRemoved, this, &AllDownloadsModel::removeTorrent);
    connect(session, &BitTorrent::Session::torrentsUpdated, this, &AllDownloadsModel::updateTorrents);

    if (auto *manager = Download::MediaDownloadManager::instance())
    {
        for (Download::MediaDownload *media : manager->downloads())
            m_rows.append({Kind::Media, nullptr, media});

        connect(manager, &Download::MediaDownloadManager::downloadAdded, this, &AllDownloadsModel::addMedia);
        connect(manager, &Download::MediaDownloadManager::downloadAboutToBeRemoved, this, &AllDownloadsModel::removeMedia);
        connect(manager, &Download::MediaDownloadManager::downloadUpdated, this, &AllDownloadsModel::updateMedia);
    }
}

int AllDownloadsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int AllDownloadsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : NB_COLUMNS;
}

QVariant AllDownloadsModel::data(const QModelIndex &index, const int role) const
{
    if (!index.isValid() || (index.row() >= m_rows.size()))
        return {};

    const Entry &entry = m_rows.at(index.row());
    const Download::DownloadState state = (entry.kind == Kind::Torrent)
        ? DownloadText::torrentState(entry.torrent) : entry.media->state();
    switch (role)
    {
    case Qt::UserRole:
        if (index.column() != ADL_PROGRESS)
            return {};
        return (entry.kind == Kind::Torrent) ? static_cast<int>(entry.torrent->progress() * 100) : entry.media->progress();
    case Qt::ForegroundRole:
        return DownloadVisuals::color(state);
    case Qt::DecorationRole:
        return (index.column() == ADL_NAME) ? QVariant(DownloadVisuals::icon(state)) : QVariant();
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        return (entry.kind == Kind::Torrent) ? torrentData(entry.torrent, index.column()) : mediaData(entry.media, index.column());
    default:
        return {};
    }
}

QVariant AllDownloadsModel::torrentData(const BitTorrent::Torrent *t, const int column) const
{
    switch (column)
    {
    case ADL_NAME: return t->name();
    case ADL_TYPE: return tr("Torrent");
    case ADL_SIZE: return DownloadText::size(t->totalSize());
    case ADL_PROGRESS: return u"%1%"_s.arg(static_cast<int>(t->progress() * 100));
    case ADL_STATUS: return DownloadText::state(DownloadText::torrentState(t));
    case ADL_SPEED: return DownloadText::speed(t->downloadPayloadRate());
    case ADL_ETA: return DownloadText::eta(t->eta());
    case ADL_SAVE_PATH: return t->savePath().toString();
    default: return {};
    }
}

QVariant AllDownloadsModel::mediaData(const Download::MediaDownload *d, const int column) const
{
    switch (column)
    {
    case ADL_NAME: return d->name();
    case ADL_TYPE: return d->engineName();
    case ADL_SIZE: return DownloadText::size(d->totalSize());
    case ADL_PROGRESS: return u"%1%"_s.arg(d->progress());
    case ADL_STATUS: return DownloadText::state(d->state());
    case ADL_SPEED: return DownloadText::speed(d->downloadSpeed());
    case ADL_ETA: return DownloadText::eta(d->eta());
    case ADL_SAVE_PATH: return d->savePath().toString();
    default: return {};
    }
}

QVariant AllDownloadsModel::headerData(const int section, const Qt::Orientation orientation, const int role) const
{
    if ((orientation != Qt::Horizontal) || (role != Qt::DisplayRole))
        return {};

    switch (section)
    {
    case ADL_NAME: return tr("Name");
    case ADL_TYPE: return tr("Type");
    case ADL_SIZE: return tr("Size");
    case ADL_PROGRESS: return tr("Progress");
    case ADL_STATUS: return tr("Status");
    case ADL_SPEED: return tr("Down Speed");
    case ADL_ETA: return tr("ETA");
    case ADL_SAVE_PATH: return tr("Save Path");
    default: return {};
    }
}

BitTorrent::Torrent *AllDownloadsModel::torrentForRow(const int row) const
{
    return ((row >= 0) && (row < m_rows.size())) ? m_rows.at(row).torrent : nullptr;
}

Download::MediaDownload *AllDownloadsModel::mediaForRow(const int row) const
{
    return ((row >= 0) && (row < m_rows.size())) ? m_rows.at(row).media : nullptr;
}

int AllDownloadsModel::rowOfTorrent(const BitTorrent::Torrent *torrent) const
{
    for (int i = 0; i < m_rows.size(); ++i)
    {
        if ((m_rows.at(i).kind == Kind::Torrent) && (m_rows.at(i).torrent == torrent))
            return i;
    }
    return -1;
}

int AllDownloadsModel::rowOfMedia(const Download::MediaDownload *media) const
{
    for (int i = 0; i < m_rows.size(); ++i)
    {
        if ((m_rows.at(i).kind == Kind::Media) && (m_rows.at(i).media == media))
            return i;
    }
    return -1;
}

void AllDownloadsModel::addTorrent(BitTorrent::Torrent *torrent)
{
    beginInsertRows({}, m_rows.size(), m_rows.size());
    m_rows.append({Kind::Torrent, torrent, nullptr});
    endInsertRows();
}

void AllDownloadsModel::removeTorrent(BitTorrent::Torrent *torrent)
{
    const int row = rowOfTorrent(torrent);
    if (row < 0)
        return;
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
}

void AllDownloadsModel::updateTorrents(const QList<BitTorrent::Torrent *> &torrents)
{
    for (BitTorrent::Torrent *torrent : torrents)
    {
        const int row = rowOfTorrent(torrent);
        if (row >= 0)
            emit dataChanged(index(row, 0), index(row, NB_COLUMNS - 1));
    }
}

void AllDownloadsModel::addMedia(Download::MediaDownload *media)
{
    beginInsertRows({}, m_rows.size(), m_rows.size());
    m_rows.append({Kind::Media, nullptr, media});
    endInsertRows();
}

void AllDownloadsModel::removeMedia(Download::MediaDownload *media)
{
    const int row = rowOfMedia(media);
    if (row < 0)
        return;
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
}

void AllDownloadsModel::updateMedia(Download::MediaDownload *media)
{
    const int row = rowOfMedia(media);
    if (row >= 0)
        emit dataChanged(index(row, 0), index(row, NB_COLUMNS - 1));
}
