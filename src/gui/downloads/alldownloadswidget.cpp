#include "alldownloadswidget.h"

#include <QHeaderView>
#include <QItemSelectionModel>
#include <QSplitter>
#include <QVBoxLayout>

#include <QPointer>
#include <QShortcut>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "alldownloadsmodel.h"
#include "base/path.h"
#include "downloaddeletion.h"
#include "gui/utils.h"
#include "downloaddetailspanel.h"
#include "downloadprogressdelegate.h"
#include "downloadsview.h"

AllDownloadsWidget::AllDownloadsWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_view = new DownloadsView(this);
    m_model = new AllDownloadsModel(this);
    m_view->setModel(m_model);
    m_view->setItemDelegate(new DownloadProgressDelegate(AllDownloadsModel::TR_PROGRESS, m_view));
    m_view->header()->resizeSection(AllDownloadsModel::TR_NAME, 360);

    const auto *deleteHotkey = new QShortcut(QKeySequence(Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, [this] { removeSelected(false); });
    const auto *permDeleteHotkey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(permDeleteHotkey, &QShortcut::activated, this, [this] { removeSelected(true); });

    m_details = new DownloadDetailsPanel(this);
    layout->addWidget(DownloadDetailsPanel::createSplitter(m_view, m_details, this), 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &AllDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &AllDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &AllDownloadsWidget::refreshDetails);
}

void AllDownloadsWidget::refreshDetails()
{
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid())
    {
        m_details->clear();
        return;
    }

    const QString status = m_model->index(current.row(), AllDownloadsModel::TR_STATUS).data().toString();
    if (const auto *torrent = m_model->torrentForRow(current.row()))
        m_details->showTorrent(torrent, status);
    else if (const auto *media = m_model->mediaForRow(current.row()))
        m_details->showMedia(media, status);
    else
        m_details->clear();
}

void AllDownloadsWidget::removeSelected(const bool deleteFiles)
{
    QList<BitTorrent::TorrentID> torrentIds;
    QList<QPointer<Download::MediaDownload>> media;
    QString firstName;
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (const BitTorrent::Torrent *t = m_model->torrentForRow(idx.row()))
        {
            torrentIds.append(t->id());
            if (firstName.isEmpty())
                firstName = t->name();
        }
        else if (Download::MediaDownload *d = m_model->mediaForRow(idx.row()))
        {
            media.append(d);
            if (firstName.isEmpty())
                firstName = d->name();
        }
    }

    confirmDownloadRemoval(this, static_cast<int>(torrentIds.size() + media.size()), firstName, deleteFiles
        , [torrentIds, media](const bool withFiles)
    {
        auto *session = BitTorrent::Session::instance();
        const auto option = withFiles ? BitTorrent::TorrentRemoveOption::RemoveContent : BitTorrent::TorrentRemoveOption::KeepContent;
        for (const BitTorrent::TorrentID &id : torrentIds)
            session->removeTorrent(id, option);

        if (auto *manager = Download::MediaDownloadManager::instance())
        {
            for (const QPointer<Download::MediaDownload> &d : media)
            {
                if (d)
                    manager->removeDownload(d, withFiles);
            }
        }
    });
}

void AllDownloadsWidget::startSelected()
{
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (BitTorrent::Torrent *t = m_model->torrentForRow(idx.row()))
            t->start();
        else if (Download::MediaDownload *d = m_model->mediaForRow(idx.row()))
        {
            if (d->state() == Download::DownloadState::Stopped || d->state() == Download::DownloadState::Errored)
                d->start();
        }
    }
}

void AllDownloadsWidget::stopSelected()
{
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (BitTorrent::Torrent *t = m_model->torrentForRow(idx.row()))
            t->stop();
        else if (Download::MediaDownload *d = m_model->mediaForRow(idx.row()))
        {
            if (!d->isFinished())
                d->stop();
        }
    }
}

void AllDownloadsWidget::openSelectedFolder()
{
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (const BitTorrent::Torrent *t = m_model->torrentForRow(idx.row()))
            Utils::Gui::openPath(t->savePath());
        else if (const Download::MediaDownload *d = m_model->mediaForRow(idx.row()))
            Utils::Gui::openPath(d->contentPath().isEmpty() ? d->savePath() : d->contentPath());
    }
}
