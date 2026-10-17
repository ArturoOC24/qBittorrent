#pragma once

#include <QWidget>

class QTreeView;
class AllDownloadsModel;

// The "All Downloads" tab: a unified, read-only overview of torrents and media
// (yt-dlp) downloads together.
class AllDownloadsWidget final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AllDownloadsWidget)

public:
    explicit AllDownloadsWidget(QWidget *parent = nullptr);

private:
    QTreeView *m_view = nullptr;
    AllDownloadsModel *m_model = nullptr;
};
