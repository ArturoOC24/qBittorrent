#pragma once

#include <QWidget>

class DownloadDetailsPanel;
class DownloadsView;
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

    // Toolbar / keyboard actions on the current selection.
    void removeSelected(bool deleteFiles);
    void startSelected();
    void stopSelected();
    void openSelectedFolder();
    // Moves the selection in the download queue (MediaDownloadManager::QueueMove).
    void moveSelected(int move);

    // The details panel is owned by the main window and shared between tabs.
    void setDetailsPanel(DownloadDetailsPanel *panel);
    void refreshDetails();

private:
    void showContextMenu(const QPoint &pos);
    Download::MediaDownload *selectedDownload() const;


    DownloadsView *m_view = nullptr;
    DownloadDetailsPanel *m_details = nullptr;
    MediaDownloadsModel *m_model = nullptr;
};
