#include "alldownloadswidget.h"

#include <QHeaderView>
#include <QItemSelectionModel>
#include <QSplitter>
#include <QVBoxLayout>

#include <QClipboard>
#include <QGuiApplication>
#include <QMenu>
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
#include "gui/uithememanager.h"
#include "gui/utils.h"
#include "downloaddetailspanel.h"
#include "downloadprogressdelegate.h"
#include "downloadsview.h"

using namespace Qt::Literals::StringLiterals;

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
    m_view->setupColumns(u"GUI/AllDownloads/HeaderState"_s, {});

    const auto *deleteHotkey = new QShortcut(QKeySequence(Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, [this] { removeSelected(false); });
    const auto *permDeleteHotkey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(permDeleteHotkey, &QShortcut::activated, this, [this] { removeSelected(true); });

    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_view, &QWidget::customContextMenuRequested, this, &AllDownloadsWidget::showContextMenu);

    layout->addWidget(m_view, 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &AllDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &AllDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &AllDownloadsWidget::refreshDetails);
}

void AllDownloadsWidget::setDetailsPanel(DownloadDetailsPanel *panel)
{
    m_details = panel;
    refreshDetails();
}

void AllDownloadsWidget::refreshDetails()
{
    // The panel is shared between tabs: only the visible tab drives it.
    if (!m_details || !isVisible())
        return;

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
            if ((d->state() == Download::DownloadState::Stopped) || (d->state() == Download::DownloadState::Errored)
                    || (d->state() == Download::DownloadState::Queued))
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

void AllDownloadsWidget::showContextMenu(const QPoint &pos)
{
    bool anyActive = false;
    bool anyResumable = false;
    QStringList names;
    QStringList paths;
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (const BitTorrent::Torrent *t = m_model->torrentForRow(idx.row()))
        {
            anyResumable = anyResumable || t->isStopped();
            anyActive = anyActive || !t->isStopped();
            names.append(t->name());
            paths.append(t->contentPath().toString());
        }
        else if (const Download::MediaDownload *d = m_model->mediaForRow(idx.row()))
        {
            anyActive = anyActive || !d->isFinished();
            anyResumable = anyResumable || (d->state() == Download::DownloadState::Stopped)
                    || (d->state() == Download::DownloadState::Errored);
            names.append(d->name());
            paths.append((d->contentPath().isEmpty() ? d->savePath() : d->contentPath()).toString());
        }
    }
    if (names.isEmpty())
        return;

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto *theme = UIThemeManager::instance();

    if (anyResumable)
        menu->addAction(theme->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("&Start"), this, &AllDownloadsWidget::startSelected);
    if (anyActive)
        menu->addAction(theme->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Sto&p"), this, &AllDownloadsWidget::stopSelected);
    menu->addSeparator();
    menu->addAction(theme->getIcon(u"list-remove"_s), tr("&Remove"), this, [this] { removeSelected(false); });
    menu->addSeparator();

    auto *copyMenu = menu->addMenu(theme->getIcon(u"edit-copy"_s), tr("Cop&y"));
    copyMenu->addAction(theme->getIcon(u"name"_s, u"edit-copy"_s), tr("&Name"), this
        , [names] { QGuiApplication::clipboard()->setText(names.join(u'\n')); });
    copyMenu->addAction(theme->getIcon(u"directory"_s, u"edit-copy"_s), tr("Content &Path"), this
        , [paths] { QGuiApplication::clipboard()->setText(paths.join(u'\n')); });

    menu->addAction(theme->getIcon(u"directory"_s), tr("Open destination &folder"), this, &AllDownloadsWidget::openSelectedFolder);
    menu->popup(m_view->viewport()->mapToGlobal(pos));
}
