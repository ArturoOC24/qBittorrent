#include "alldownloadsmodel.h"

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "base/types.h"
#include "base/utils/misc.h"
#include "downloadvisuals.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    QString torrentStatus(const BitTorrent::Torrent *t)
    {
        if (t->isErrored()) return QObject::tr("Errored");
        if (t->isStopped()) return QObject::tr("Stopped");
        if (t->isFinished()) return QObject::tr("Completed");
        if (t->isDownloading()) return QObject::tr("Downloading");
        return QObject::tr("Queued");
    }

    QString mediaStatus(const Download::MediaDownload *d)
    {
        switch (d->state())
        {
        case Download::DownloadState::Queued: return QObject::tr("Queued");
        case Download::DownloadState::Downloading: return QObject::tr("Downloading");
        case Download::DownloadState::Moving: return QObject::tr("Moving");
        case Download::DownloadState::Completed: return QObject::tr("Completed");
        case Download::DownloadState::Stopped: return QObject::tr("Stopped");
        case Download::DownloadState::Errored: return QObject::tr("Errored");
        }
        return {};
    }
}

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
    return parent.isValid() ? 0 : m_rows.size();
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
    if ((role == Qt::UserRole) && (index.column() == TR_PROGRESS))
    {
        return (entry.kind == Kind::Torrent)
                ? static_cast<int>(entry.torrent->progress() * 100)
                : entry.media->progress();
    }
    if ((role == Qt::ForegroundRole) || ((role == Qt::DecorationRole) && (index.column() == TR_NAME)))
    {
        DownloadVisuals::State state = DownloadVisuals::State::Queued;
        if (entry.kind == Kind::Media)
        {
            state = static_cast<DownloadVisuals::State>(entry.media->state());
        }
        else
        {
            const BitTorrent::Torrent *t = entry.torrent;
            if (t->isErrored()) state = DownloadVisuals::State::Errored;
            else if (t->isStopped()) state = DownloadVisuals::State::Stopped;
            else if (t->isFinished()) state = DownloadVisuals::State::Completed;
            else if (t->isDownloading()) state = DownloadVisuals::State::Downloading;
        }
        return (role == Qt::ForegroundRole) ? QVariant(DownloadVisuals::color(state))
                                            : QVariant(DownloadVisuals::icon(state));
    }
    if ((role != Qt::DisplayRole) && (role != Qt::ToolTipRole))
        return {};

    return (entry.kind == Kind::Torrent)
            ? torrentData(entry.torrent, index.column())
            : mediaData(entry.media, index.column());
}

QVariant AllDownloadsModel::torrentData(const BitTorrent::Torrent *t, const int column) const
{
    switch (column)
    {
    case TR_NAME: return t->name();
    case TR_TYPE: return tr("Torrent");
    case TR_SIZE: return Utils::Misc::friendlyUnit(t->totalSize());
    case TR_PROGRESS: return u"%1%"_s.arg(static_cast<int>(t->progress() * 100));
    case TR_STATUS: return torrentStatus(t);
    case TR_SPEED: return (t->downloadPayloadRate() > 0) ? Utils::Misc::friendlyUnit(t->downloadPayloadRate(), true) : u""_s;
    case TR_ETA: return ((t->eta() > 0) && (t->eta() < MAX_ETA)) ? Utils::Misc::userFriendlyDuration(t->eta()) : u""_s;
    case TR_SAVE_PATH: return t->savePath().toString();
    default: return {};
    }
}

QVariant AllDownloadsModel::mediaData(const Download::MediaDownload *d, const int column) const
{
    switch (column)
    {
    case TR_NAME: return d->name();
    case TR_TYPE: return u"yt-dlp"_s;
    case TR_SIZE: return (d->totalSize() >= 0) ? Utils::Misc::friendlyUnit(d->totalSize()) : u"-"_s;
    case TR_PROGRESS: return u"%1%"_s.arg(d->progress());
    case TR_STATUS: return mediaStatus(d);
    case TR_SPEED: return (d->downloadSpeed() > 0) ? Utils::Misc::friendlyUnit(d->downloadSpeed(), true) : u""_s;
    case TR_ETA: return (d->eta() > 0) ? Utils::Misc::userFriendlyDuration(d->eta()) : u""_s;
    case TR_SAVE_PATH: return d->savePath().toString();
    default: return {};
    }
}

QVariant AllDownloadsModel::headerData(const int section, const Qt::Orientation orientation, const int role) const
{
    if ((orientation != Qt::Horizontal) || (role != Qt::DisplayRole))
        return {};

    switch (section)
    {
    case TR_NAME: return tr("Name");
    case TR_TYPE: return tr("Type");
    case TR_SIZE: return tr("Size");
    case TR_PROGRESS: return tr("Progress");
    case TR_STATUS: return tr("Status");
    case TR_SPEED: return tr("Speed");
    case TR_ETA: return tr("ETA");
    case TR_SAVE_PATH: return tr("Save path");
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
