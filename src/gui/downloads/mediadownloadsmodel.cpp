#include "mediadownloadsmodel.h"

#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include <QJsonObject>
#include <QLocale>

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
    connect(m_manager, &Download::MediaDownloadManager::queueChanged, this, &MediaDownloadsModel::onQueueChanged);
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
    if ((role == Qt::TextAlignmentRole) && (index.column() == TR_QUEUE_POSITION))
        return QVariant(Qt::AlignRight | Qt::AlignVCenter);
    if ((role != Qt::DisplayRole) && (role != Qt::ToolTipRole))
        return {};

    const QJsonObject info = d->info();
    const QLocale locale;
    switch (index.column())
    {
    case TR_QUEUE_POSITION:
        {
            // Like the transfer list: position in the queue, "*" once done.
            const int position = m_manager ? m_manager->queuePosition(d) : 0;
            return (position > 0) ? QString::number(position) : u"*"_s;
        }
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
    case TR_DOWNLOADED:
        return (d->downloadedSize() > 0) ? Utils::Misc::friendlyUnit(d->downloadedSize()) : u""_s;
    case TR_REMAINING:
        return (d->totalSize() > 0) ? Utils::Misc::friendlyUnit(std::max<qint64>(0, d->totalSize() - d->downloadedSize())) : u""_s;
    case TR_ADD_DATE:
        return d->addedTime().isValid() ? locale.toString(d->addedTime(), QLocale::ShortFormat) : QString();
    case TR_COMPLETION_DATE:
        return d->completedTime().isValid() ? locale.toString(d->completedTime(), QLocale::ShortFormat) : QString();
    case TR_SAVE_PATH:
        return d->savePath().toString();
    case TR_DOWNLOAD_PATH:
        return d->params().tempPath.toString();
    case TR_SITE:
        return info.value(u"extractor_key"_s).toString();
    case TR_UPLOADER:
        return info.value(u"uploader"_s).toString(info.value(u"channel"_s).toString());
    case TR_DURATION:
        {
            const qint64 duration = info.value(u"duration"_s).toVariant().toLongLong();
            return (duration > 0) ? Utils::Misc::userFriendlyDuration(duration) : QString();
        }
    case TR_RESOLUTION:
        return info.value(u"resolution"_s).toString();
    case TR_FORMAT:
        return info.value(u"format"_s).toString();
    case TR_CONTAINER:
        return info.value(u"ext"_s).toString();
    case TR_URL:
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
    case TR_QUEUE_POSITION: return u"#"_s;
    case TR_NAME: return tr("Name");
    case TR_SIZE: return tr("Size");
    case TR_PROGRESS: return tr("Progress");
    case TR_STATUS: return tr("Status");
    case TR_SPEED: return tr("Down Speed");
    case TR_ETA: return tr("ETA");
    case TR_DOWNLOADED: return tr("Downloaded");
    case TR_REMAINING: return tr("Remaining");
    case TR_ADD_DATE: return tr("Added On");
    case TR_COMPLETION_DATE: return tr("Completed On");
    case TR_SAVE_PATH: return tr("Save Path");
    case TR_DOWNLOAD_PATH: return tr("Incomplete Save Path");
    case TR_SITE: return tr("Site");
    case TR_UPLOADER: return tr("Uploader");
    case TR_DURATION: return tr("Duration");
    case TR_RESOLUTION: return tr("Resolution");
    case TR_FORMAT: return tr("Format");
    case TR_CONTAINER: return tr("Container");
    case TR_URL: return tr("Link");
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
    // A download finishing shifts the queue numbers of the others.
    if (m_rows.size() > 1)
        emit dataChanged(index(0, TR_QUEUE_POSITION), index(m_rows.size() - 1, TR_QUEUE_POSITION));
}

void MediaDownloadsModel::onQueueChanged()
{
    beginResetModel();
    m_rows = m_manager->downloads();
    endResetModel();
}
