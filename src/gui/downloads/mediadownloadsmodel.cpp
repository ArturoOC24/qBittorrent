#include "mediadownloadsmodel.h"

#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "base/utils/misc.h"
#include "downloadvisuals.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    QString stateString(const Download::DownloadState state)
    {
        switch (state)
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

MediaDownloadsModel::MediaDownloadsModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_manager {Download::MediaDownloadManager::instance()}
{
    if (!m_manager)
        return;

    m_rows = m_manager->downloads();
    connect(m_manager, &Download::MediaDownloadManager::downloadAdded, this, &MediaDownloadsModel::onDownloadAdded);
    connect(m_manager, &Download::MediaDownloadManager::downloadAboutToBeRemoved, this, &MediaDownloadsModel::onDownloadAboutToBeRemoved);
    connect(m_manager, &Download::MediaDownloadManager::downloadUpdated, this, &MediaDownloadsModel::onDownloadUpdated);
}

int MediaDownloadsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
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
    return m_rows.indexOf(const_cast<Download::MediaDownload *>(download));
}

QVariant MediaDownloadsModel::data(const QModelIndex &index, const int role) const
{
    if (!index.isValid() || (index.row() >= m_rows.size()))
        return {};
    const Download::MediaDownload *d = m_rows.at(index.row());
    if ((role == Qt::UserRole) && (index.column() == TR_PROGRESS))
        return d->progress();
    if (role == Qt::ForegroundRole)
        return DownloadVisuals::color(static_cast<DownloadVisuals::State>(d->state()));
    if ((role == Qt::DecorationRole) && (index.column() == TR_NAME))
        return DownloadVisuals::icon(static_cast<DownloadVisuals::State>(d->state()));
    if ((role != Qt::DisplayRole) && (role != Qt::ToolTipRole))
        return {};

    switch (index.column())
    {
    case TR_NAME:
        return d->name();
    case TR_STATUS:
        return (d->state() == Download::DownloadState::Errored)
                ? (stateString(d->state()) + u": "_s + d->errorMessage())
                : stateString(d->state());
    case TR_SIZE:
        return (d->totalSize() >= 0) ? Utils::Misc::friendlyUnit(d->totalSize()) : u"-"_s;
    case TR_PROGRESS:
        return u"%1%"_s.arg(d->progress());
    case TR_SPEED:
        return (d->downloadSpeed() > 0) ? Utils::Misc::friendlyUnit(d->downloadSpeed(), true) : u""_s;
    case TR_ETA:
        return (d->eta() > 0) ? Utils::Misc::userFriendlyDuration(d->eta()) : u""_s;
    case TR_SAVE_PATH:
        return d->savePath().toString();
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
    case TR_NAME: return tr("Name");
    case TR_STATUS: return tr("Status");
    case TR_SIZE: return tr("Size");
    case TR_PROGRESS: return tr("Progress");
    case TR_SPEED: return tr("Speed");
    case TR_ETA: return tr("ETA");
    case TR_SAVE_PATH: return tr("Save path");
    default: return {};
    }
}

void MediaDownloadsModel::onDownloadAdded(Download::MediaDownload *download)
{
    beginInsertRows({}, m_rows.size(), m_rows.size());
    m_rows.append(download);
    endInsertRows();
}

void MediaDownloadsModel::onDownloadAboutToBeRemoved(Download::MediaDownload *download)
{
    const int row = m_rows.indexOf(download);
    if (row < 0)
        return;
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
}

void MediaDownloadsModel::onDownloadUpdated(Download::MediaDownload *download)
{
    const int row = m_rows.indexOf(download);
    if (row < 0)
        return;
    emit dataChanged(index(row, 0), index(row, NB_COLUMNS - 1));
}
