#pragma once

#include <QWidget>

class AllDownloadsModel;
class DownloadDetailsPanel;
class DownloadsView;

// The "All Downloads" tab: a unified, read-only overview of torrents and media
// (yt-dlp) downloads together, with a details panel for the selected one.
class AllDownloadsWidget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AllDownloadsWidget)

public:
    explicit AllDownloadsWidget(QWidget *parent = nullptr);

    // Toolbar / keyboard actions on the current selection.
    void removeSelected(bool deleteFiles);
    void startSelected();
    void stopSelected();
    void openSelectedFolder();

    // The details panel is owned by the main window and shared between tabs.
    void setDetailsPanel(DownloadDetailsPanel *panel);
    void refreshDetails();

private:
    void showContextMenu(const QPoint &pos);

    DownloadsView *m_view = nullptr;
    DownloadDetailsPanel *m_details = nullptr;
    AllDownloadsModel *m_model = nullptr;
};
