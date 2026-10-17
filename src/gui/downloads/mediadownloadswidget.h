#pragma once

#include <QWidget>

class QTreeView;
class MediaDownloadsModel;

namespace Download
{
    class MediaDownload;
}

// The "yt-dlp" tab: lists media (non-torrent) downloads and lets the user add,
// stop, restart, remove and reveal them.
class MediaDownloadsWidget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(MediaDownloadsWidget)

public:
    explicit MediaDownloadsWidget(QWidget *parent = nullptr);

    void promptAddDownload();

private:
    void showContextMenu(const QPoint &pos);
    Download::MediaDownload *selectedDownload() const;

    QTreeView *m_view = nullptr;
    MediaDownloadsModel *m_model = nullptr;
};
