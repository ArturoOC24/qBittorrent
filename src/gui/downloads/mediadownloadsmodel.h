#pragma once

#include <QAbstractListModel>
#include <QList>

namespace Download
{
    class MediaDownload;
    class MediaDownloadManager;
}

class MediaDownloadsModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaDownloadsModel)

public:
    enum Column
    {
        // Same order and names as the transfer list where they apply.
        TR_QUEUE_POSITION,
        TR_NAME,
        TR_SIZE,
        TR_PROGRESS,
        TR_STATUS,
        TR_SPEED,
        TR_ETA,
        TR_DOWNLOADED,
        TR_REMAINING,
        TR_ADD_DATE,
        TR_COMPLETION_DATE,
        TR_SAVE_PATH,
        TR_DOWNLOAD_PATH,
        // yt-dlp specific
        TR_SITE,
        TR_UPLOADER,
        TR_DURATION,
        TR_RESOLUTION,
        TR_FORMAT,
        TR_CONTAINER,
        TR_URL,

        NB_COLUMNS
    };

    explicit MediaDownloadsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    Download::MediaDownload *downloadForRow(int row) const;
    int rowForDownload(const Download::MediaDownload *download) const;

private:
    void onDownloadAdded(Download::MediaDownload *download);
    void onDownloadAboutToBeRemoved(Download::MediaDownload *download);
    void onDownloadUpdated(Download::MediaDownload *download);
    void onQueueChanged();

    Download::MediaDownloadManager *m_manager = nullptr;
    QList<Download::MediaDownload *> m_rows;
};
