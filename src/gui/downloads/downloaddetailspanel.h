#pragma once

#include <QList>
#include <QPair>
#include <QStringList>
#include <QWidget>

class QGridLayout;
class QGroupBox;
class QLabel;
class QSplitter;
class QStackedLayout;

namespace BitTorrent
{
    class Torrent;
}

namespace Download
{
    class MediaDownload;
}

// Bottom "details" card shown under the download tables, styled like the
// torrent properties panel.
class DownloadDetailsPanel final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DownloadDetailsPanel)

public:
    using Fields = QList<QPair<QString, QString>>;

    explicit DownloadDetailsPanel(QWidget *parent = nullptr);

    // Stacks `view` above a new panel in a collapsible splitter (with the same
    // toggle pill as the Transfers tab) and returns the splitter.
    static QSplitter *createSplitter(QWidget *view, DownloadDetailsPanel *panel, QWidget *parent);

    void clear();
    void showMedia(const Download::MediaDownload *download, const QString &status);
    void showTorrent(const BitTorrent::Torrent *torrent, const QString &status);

private:
    struct Section
    {
        QGroupBox *box = nullptr;
        QGridLayout *grid = nullptr;
        QStringList captions;
        QList<QLabel *> values;
    };

    void setFields(Section &section, const Fields &fields);
    void showFields(const Fields &transfer, const Fields &info);

    QStackedLayout *m_stack = nullptr;
    QLabel *m_placeholder = nullptr;
    QWidget *m_content = nullptr;
    Section m_transfer;
    Section m_info;
};
