#include "mediadownloadswidget.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeView>
#include <QVBoxLayout>

#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "base/utils/fs.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "mediadownloadoptionsdialog.h"
#include "mediadownloadsmodel.h"

using namespace Qt::Literals::StringLiterals;

MediaDownloadsWidget::MediaDownloadsWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *topBar = new QWidget(this);
    auto *topBarLayout = new QHBoxLayout(topBar);
    topBarLayout->setContentsMargins(6, 4, 6, 4);
    auto *addButton = new QPushButton(tr("Add link..."), topBar);
    addButton->setIcon(UIThemeManager::instance()->getIcon(u"list-add"_s));
    connect(addButton, &QPushButton::clicked, this, &MediaDownloadsWidget::promptAddDownload);
    topBarLayout->addWidget(addButton);
    topBarLayout->addStretch();

    auto *settingsButton = new QPushButton(tr("Options..."), topBar);
    settingsButton->setIcon(UIThemeManager::instance()->getIcon(u"configure"_s));
    connect(settingsButton, &QPushButton::clicked, this, [this]
    {
        auto *dialog = new MediaDownloadOptionsDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->open();
    });
    topBarLayout->addWidget(settingsButton);

    layout->addWidget(topBar);

    m_view = new QTreeView(this);
    m_view->setRootIsDecorated(false);
    m_view->setAlternatingRowColors(true);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setUniformRowHeights(true);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_view->setSortingEnabled(false);

    m_model = new MediaDownloadsModel(this);
    m_view->setModel(m_model);
    m_view->header()->setStretchLastSection(false);
    m_view->header()->resizeSection(MediaDownloadsModel::TR_NAME, 360);
    m_view->header()->setSectionResizeMode(MediaDownloadsModel::TR_NAME, QHeaderView::Interactive);

    connect(m_view, &QWidget::customContextMenuRequested, this, &MediaDownloadsWidget::showContextMenu);
    layout->addWidget(m_view);
}

void MediaDownloadsWidget::promptAddDownload()
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    if (!manager->isEngineAvailable())
    {
        QMessageBox::warning(this, tr("yt-dlp not found")
            , tr("The yt-dlp executable could not be found. Install it and make sure it is on your PATH, "
                 "or set its location in Options."));
        return;
    }

    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Add media download")
        , tr("Paste a link (video page, playlist item, direct media URL):")
        , QLineEdit::Normal, {}, &ok).trimmed();
    if (ok && !url.isEmpty())
        manager->addDownload(url);
}

Download::MediaDownload *MediaDownloadsWidget::selectedDownload() const
{
    const QModelIndexList selected = m_view->selectionModel()->selectedRows();
    if (selected.isEmpty())
        return nullptr;
    return m_model->downloadForRow(selected.first().row());
}

void MediaDownloadsWidget::showContextMenu(const QPoint &pos)
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(UIThemeManager::instance()->getIcon(u"list-add"_s), tr("Add link...")
        , this, &MediaDownloadsWidget::promptAddDownload);

    Download::MediaDownload *download = selectedDownload();
    if (download)
    {
        menu->addSeparator();

        if (download->isFinished())
        {
            menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-start"_s), tr("Restart")
                , this, [download] { download->start(); });
        }
        else
        {
            menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-stop"_s), tr("Stop")
                , this, [download] { download->stop(); });
        }

        menu->addAction(UIThemeManager::instance()->getIcon(u"directory"_s), tr("Open destination folder")
            , this, [download]
        {
            if (!download->savePath().isEmpty())
                Utils::Gui::openPath(download->savePath());
        });

        menu->addSeparator();
        menu->addAction(UIThemeManager::instance()->getIcon(u"list-remove"_s), tr("Remove")
            , this, [this, manager]
        {
            const QModelIndexList selected = m_view->selectionModel()->selectedRows();
            QList<Download::MediaDownload *> toRemove;
            for (const QModelIndex &idx : selected)
            {
                if (Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
                    toRemove.append(d);
            }
            for (Download::MediaDownload *d : toRemove)
                manager->removeDownload(d);
        });
    }

    menu->popup(m_view->viewport()->mapToGlobal(pos));
}
