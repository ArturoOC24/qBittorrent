#include "mediadownloadswidget.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QVBoxLayout>

#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "base/utils/fs.h"
#include "downloaddeletion.h"
#include "downloaddetailspanel.h"
#include "downloadprogressdelegate.h"
#include "downloadsview.h"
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

    m_view = new DownloadsView(this);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);

    m_model = new MediaDownloadsModel(this);
    m_view->setModel(m_model);
    m_view->setItemDelegate(new DownloadProgressDelegate(MediaDownloadsModel::TR_PROGRESS, m_view));
    m_view->header()->resizeSection(MediaDownloadsModel::TR_NAME, 360);
    m_view->header()->setSectionResizeMode(MediaDownloadsModel::TR_NAME, QHeaderView::Interactive);

    connect(m_view, &QWidget::customContextMenuRequested, this, &MediaDownloadsWidget::showContextMenu);
    connect(m_view, &QAbstractItemView::doubleClicked, this, [this](const QModelIndex &index)
    {
        const Download::MediaDownload *d = m_model->downloadForRow(index.row());
        if (d && !d->contentPath().isEmpty())
            Utils::Gui::openPath(d->contentPath());
    });

    // Same keys as the torrent list: Delete removes, Shift+Delete removes with files.
    const auto *deleteHotkey = new QShortcut(QKeySequence(Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, [this] { removeSelected(false); });
    const auto *permDeleteHotkey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(permDeleteHotkey, &QShortcut::activated, this, [this] { removeSelected(true); });

    m_details = new DownloadDetailsPanel(this);
    layout->addWidget(DownloadDetailsPanel::createSplitter(m_view, m_details, this), 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MediaDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &MediaDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &MediaDownloadsWidget::refreshDetails);
}

void MediaDownloadsWidget::refreshDetails()
{
    const QModelIndex current = m_view->currentIndex();
    Download::MediaDownload *download = current.isValid() ? m_model->downloadForRow(current.row()) : nullptr;
    if (!download)
    {
        m_details->clear();
        return;
    }
    const QString status = m_model->index(current.row(), MediaDownloadsModel::TR_STATUS).data().toString();
    m_details->showMedia(download, status);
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

void MediaDownloadsWidget::removeSelected(const bool deleteFiles)
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    QList<QPointer<Download::MediaDownload>> selected;
    QString firstName;
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
        {
            selected.append(d);
            if (firstName.isEmpty())
                firstName = d->name();
        }
    }

    confirmDownloadRemoval(this, static_cast<int>(selected.size()), firstName, deleteFiles
        , [manager, selected](const bool withFiles)
    {
        for (const QPointer<Download::MediaDownload> &d : selected)
        {
            if (d)
                manager->removeDownload(d, withFiles);
        }
    });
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

        const bool active = !download->isFinished();
        const bool resumable = (download->state() == Download::DownloadState::Stopped)
                || (download->state() == Download::DownloadState::Errored);

        if (active)
        {
            menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-stop"_s), tr("Stop")
                , this, [download] { download->stop(); });
        }
        if (resumable)
        {
            menu->addAction(UIThemeManager::instance()->getIcon(u"torrent-start"_s), tr("Resume")
                , this, [download] { download->start(); });
        }
        menu->addAction(UIThemeManager::instance()->getIcon(u"view-refresh"_s), tr("Restart")
            , this, [download] { download->restart(); });

        menu->addAction(UIThemeManager::instance()->getIcon(u"directory"_s), tr("Open destination folder")
            , this, [download]
        {
            if (!download->savePath().isEmpty())
                Utils::Gui::openPath(download->contentPath().isEmpty() ? download->savePath() : download->contentPath());
        });

        menu->addSeparator();
        menu->addAction(UIThemeManager::instance()->getIcon(u"list-remove"_s), tr("&Remove")
            , this, [this] { removeSelected(false); });
    }

    menu->popup(m_view->viewport()->mapToGlobal(pos));
}

void MediaDownloadsWidget::startSelected()
{
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
        {
            if (d->state() == Download::DownloadState::Stopped || d->state() == Download::DownloadState::Errored)
                d->start();
        }
    }
}

void MediaDownloadsWidget::stopSelected()
{
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
        {
            if (!d->isFinished())
                d->stop();
        }
    }
}

void MediaDownloadsWidget::openSelectedFolder()
{
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (const Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
            Utils::Gui::openPath(d->contentPath().isEmpty() ? d->savePath() : d->contentPath());
    }
}
