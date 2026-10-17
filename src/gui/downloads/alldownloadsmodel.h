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

// Unified read-only view of every download, whatever its engine: BitTorrent
// torrents and media (yt-dlp) downloads shown side by side.
class AllDownloadsModel final : public QAbstractListModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AllDownloadsModel)

public:
    enum Column
    {
        TR_NAME,
        TR_TYPE,
        TR_SIZE,
        TR_PROGRESS,
        TR_STATUS,
        TR_SPEED,
        TR_ETA,
        TR_SAVE_PATH,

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
