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

#include "mediadownloadsmodel.h"

#include <QJsonObject>
#include <QLocale>

#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "downloadtext.h"
#include "downloadvisuals.h"

using namespace Qt::Literals::StringLiterals;

MediaDownloadsModel::MediaDownloadsModel(const std::optional<Download::EngineType> engine, QObject *parent)
    : QAbstractListModel(parent)
    , m_manager {Download::MediaDownloadManager::instance()}
    , m_engine {engine}
{
    if (!m_manager)
        return;

    reload();
    connect(m_manager, &Download::MediaDownloadManager::downloadAdded, this, &MediaDownloadsModel::onDownloadAdded);
    connect(m_manager, &Download::MediaDownloadManager::downloadAboutToBeRemoved, this, &MediaDownloadsModel::onDownloadAboutToBeRemoved);
    connect(m_manager, &Download::MediaDownloadManager::downloadUpdated, this, &MediaDownloadsModel::onDownloadUpdated);
    connect(m_manager, &Download::MediaDownloadManager::queueChanged, this, [this]
    {
        beginResetModel();
        reload();
        endResetModel();
    });
}

bool MediaDownloadsModel::accepts(const Download::MediaDownload *download) const
{
    return !m_engine || (download->engine() == *m_engine);
}

void MediaDownloadsModel::reload()
{
    m_rows.clear();
    for (Download::MediaDownload *download : m_manager->downloads())
    {
        if (accepts(download))
            m_rows.append(download);
    }
}

int MediaDownloadsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

int MediaDownloadsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : NB_COLUMNS;
}

Download::MediaDownload *MediaDownloadsModel::downloadForRow(const int row) const
{
    return ((row >= 0) && (row < m_rows.size())) ? m_rows.at(row) : nullptr;
}

int MediaDownloadsModel::rowForDownload(const Download::MediaDownload *download) const
{
    return static_cast<int>(m_rows.indexOf(const_cast<Download::MediaDownload *>(download)));
}

QVariant MediaDownloadsModel::data(const QModelIndex &index, const int role) const
{
    if (!index.isValid() || (index.row() >= m_rows.size()))
        return {};

    const Download::MediaDownload *d = m_rows.at(index.row());
    switch (role)
    {
    case Qt::UserRole:
        return (index.column() == MDL_PROGRESS) ? QVariant(d->progress()) : QVariant();
    case Qt::ForegroundRole:
        return DownloadVisuals::color(d->state());
    case Qt::DecorationRole:
        return (index.column() == MDL_NAME) ? QVariant(DownloadVisuals::icon(d->state())) : QVariant();
    case Qt::TextAlignmentRole:
        return (index.column() == MDL_QUEUE_POSITION) ? QVariant(Qt::AlignRight | Qt::AlignVCenter) : QVariant();
    case Qt::DisplayRole:
    case Qt::ToolTipRole:
        break;
    default:
        return {};
    }

    const QJsonObject info = d->info();
    const QLocale locale;
    switch (index.column())
    {
    case MDL_QUEUE_POSITION:
        {
            // Like the transfer list: position in the queue, "*" once done.
            const int position = m_manager->queuePosition(d);
            return (position > 0) ? QString::number(position) : u"*"_s;
        }
    case MDL_NAME:
        return d->name();
    case MDL_STATUS:
        return (d->state() == Download::DownloadState::Errored)
            ? (DownloadText::state(d->state()) + u": "_s + d->errorMessage())
            : DownloadText::state(d->state());
    case MDL_SIZE:
        return DownloadText::size(d->totalSize());
    case MDL_PROGRESS:
        return u"%1%"_s.arg(d->progress());
    case MDL_SPEED:
        return DownloadText::speed(d->downloadSpeed());
    case MDL_ETA:
        return DownloadText::eta(d->eta());
    case MDL_DOWNLOADED:
        return (d->downloadedSize() > 0) ? DownloadText::size(d->downloadedSize()) : QString();
    case MDL_REMAINING:
        return (d->totalSize() > 0) ? DownloadText::size(std::max<qint64>(0, d->totalSize() - d->downloadedSize())) : QString();
    case MDL_FILES:
        if (d->fileCount() > 0)
            return u"%1/%2"_s.arg(d->filesDone()).arg(d->fileCount());
        return (d->filesDone() > 0) ? QString::number(d->filesDone()) : QString();
    case MDL_ADD_DATE:
        return d->addedTime().isValid() ? locale.toString(d->addedTime(), QLocale::ShortFormat) : QString();
    case MDL_COMPLETION_DATE:
        return d->completedTime().isValid() ? locale.toString(d->completedTime(), QLocale::ShortFormat) : QString();
    case MDL_SAVE_PATH:
        return d->savePath().toString();
    case MDL_DOWNLOAD_PATH:
        return d->params().tempPath.toString();
    case MDL_SITE:
        return info.value(u"extractor_key"_s).toString();
    case MDL_UPLOADER:
        return d->uploader();
    case MDL_DURATION:
        return DownloadText::duration(info.value(u"duration"_s).toVariant().toLongLong());
    case MDL_RESOLUTION:
        return info.value(u"resolution"_s).toString();
    case MDL_FORMAT:
        return info.value(u"format"_s).toString();
    case MDL_CONTAINER:
        return info.value(u"ext"_s).toString();
    case MDL_URL:
        return d->url();
    default:
        return {};
    }
}

QVariant MediaDownloadsModel::headerData(const int section, const Qt::Orientation orientation, const int role) const
{
    if ((orientation != Qt::Horizontal) || (role != Qt::DisplayRole))
        return {};

    switch (section)
    {
    case MDL_QUEUE_POSITION: return u"#"_s;
    case MDL_NAME: return tr("Name");
    case MDL_SIZE: return tr("Size");
    case MDL_PROGRESS: return tr("Progress");
    case MDL_STATUS: return tr("Status");
    case MDL_SPEED: return tr("Down Speed");
    case MDL_ETA: return tr("ETA");
    case MDL_DOWNLOADED: return tr("Downloaded");
    case MDL_REMAINING: return tr("Remaining");
    case MDL_FILES: return tr("Files");
    case MDL_ADD_DATE: return tr("Added On");
    case MDL_COMPLETION_DATE: return tr("Completed On");
    case MDL_SAVE_PATH: return tr("Save Path");
    case MDL_DOWNLOAD_PATH: return tr("Incomplete Save Path");
    case MDL_SITE: return tr("Site");
    case MDL_UPLOADER: return tr("Uploader");
    case MDL_DURATION: return tr("Duration");
    case MDL_RESOLUTION: return tr("Resolution");
    case MDL_FORMAT: return tr("Format");
    case MDL_CONTAINER: return tr("Container");
    case MDL_URL: return tr("Link");
    default: return {};
    }
}

void MediaDownloadsModel::onDownloadAdded(Download::MediaDownload *download)
{
    if (!accepts(download))
        return;
    const int row = static_cast<int>(m_rows.size());
    beginInsertRows({}, row, row);
    m_rows.append(download);
    endInsertRows();
}

void MediaDownloadsModel::onDownloadAboutToBeRemoved(Download::MediaDownload *download)
{
    const int row = rowForDownload(download);
    if (row < 0)
        return;
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
}

void MediaDownloadsModel::onDownloadUpdated(Download::MediaDownload *download)
{
    const int row = rowForDownload(download);
    if (row < 0)
        return;
    emit dataChanged(index(row, 0), index(row, NB_COLUMNS - 1));
    // A download finishing shifts the queue numbers of the others.
    if (m_rows.size() > 1)
        emit dataChanged(index(0, MDL_QUEUE_POSITION), index(static_cast<int>(m_rows.size()) - 1, MDL_QUEUE_POSITION));
}
