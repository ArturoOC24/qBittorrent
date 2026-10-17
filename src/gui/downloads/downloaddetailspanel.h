#pragma once

#include <QList>
#include <QPair>
#include <QStringList>
#include <QWidget>

#include "base/path.h"

class QFileSystemModel;
class QGridLayout;
class QGroupBox;
class QLabel;
class QPushButton;
class QStackedLayout;
class QJsonArray;
class QTreeView;
class QTreeWidget;

namespace BitTorrent
{
    class Torrent;
}

namespace Download
{
    class MediaDownload;
}

// Bottom "details" card shown under the download tables, styled like the
// torrent properties panel (General / Files / Preview tabs).
class DownloadDetailsPanel final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(DownloadDetailsPanel)

public:
    using Fields = QList<QPair<QString, QString>>;

    explicit DownloadDetailsPanel(QWidget *parent = nullptr);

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
    void showFields(const Fields &transfer, const Fields &info, const Fields &format = {});
    void setFormats(const QJsonArray &available, const QJsonArray &requested);
    void setContentFolder(const Path &folder);
    void updatePreview();
    void openPreviewFile() const;

    QStackedLayout *m_stack = nullptr;
    QLabel *m_placeholder = nullptr;
    QWidget *m_content = nullptr;
    Section m_transfer;
    Section m_info;
    Section m_format;
    QTreeWidget *m_formatsTree = nullptr;
    QLabel *m_noFormats = nullptr;
    QStackedLayout *m_formatsStack = nullptr;

    // Files + preview tabs
    Path m_folder;
    QString m_previewFile;
    QStackedLayout *m_filesStack = nullptr;
    QTreeView *m_filesView = nullptr;
    QFileSystemModel *m_filesModel = nullptr;
    QLabel *m_previewImage = nullptr;
    QLabel *m_previewInfo = nullptr;
    QPushButton *m_openButton = nullptr;
    QPushButton *m_openFolderButton = nullptr;
};
