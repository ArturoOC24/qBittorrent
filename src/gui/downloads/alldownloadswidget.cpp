/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent Modern UI fork contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "alldownloadswidget.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QMenu>
#include <QShortcut>
#include <QVBoxLayout>

#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "alldownloadsmodel.h"
#include "downloadactions.h"
#include "downloaddetailspanel.h"
#include "downloadprogressdelegate.h"
#include "downloadsview.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"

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
    m_view->setItemDelegate(new DownloadProgressDelegate(AllDownloadsModel::ADL_PROGRESS, m_view));
    m_view->header()->resizeSection(AllDownloadsModel::ADL_NAME, 360);
    m_view->setupColumns(u"GUI/AllDownloads/HeaderState"_s, {});
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_view, &QWidget::customContextMenuRequested, this, &AllDownloadsWidget::showContextMenu);

    const auto *deleteHotkey = new QShortcut(QKeySequence(QKeySequence::Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, [this] { removeSelected(false); });
    const auto *permDeleteHotkey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(permDeleteHotkey, &QShortcut::activated, this, [this] { removeSelected(true); });

    layout->addWidget(m_view, 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &AllDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &topLeft, const QModelIndex &bottomRight)
    {
        // Only the current row matters to the panel.
        const int current = m_view->currentIndex().row();
        if ((current >= topLeft.row()) && (current <= bottomRight.row()))
            refreshDetails();
    });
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
        m_details->clear();
    else if (const BitTorrent::Torrent *torrent = m_model->torrentForRow(current.row()))
        m_details->showTorrent(torrent);
    else if (const Download::MediaDownload *media = m_model->mediaForRow(current.row()))
        m_details->showMedia(media);
    else
        m_details->clear();
}

QList<BitTorrent::Torrent *> AllDownloadsWidget::selectedTorrents() const
{
    QList<BitTorrent::Torrent *> result;
    for (const QModelIndex &index : m_view->selectionModel()->selectedRows())
    {
        if (BitTorrent::Torrent *torrent = m_model->torrentForRow(index.row()))
            result.append(torrent);
    }
    return result;
}

QList<Download::MediaDownload *> AllDownloadsWidget::selectedMedia() const
{
    QList<Download::MediaDownload *> result;
    for (const QModelIndex &index : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *media = m_model->mediaForRow(index.row()))
            result.append(media);
    }
    return result;
}

void AllDownloadsWidget::removeSelected(const bool deleteFiles)
{
    QList<BitTorrent::TorrentID> torrentIds;
    for (const BitTorrent::Torrent *torrent : selectedTorrents())
        torrentIds.append(torrent->id());
    DownloadActions::remove(this, selectedMedia(), torrentIds, deleteFiles);
}

void AllDownloadsWidget::startSelected()
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
        torrent->start();
    DownloadActions::start(selectedMedia());
}

void AllDownloadsWidget::stopSelected()
{
    for (BitTorrent::Torrent *torrent : selectedTorrents())
        torrent->stop();
    DownloadActions::stop(selectedMedia());
}

void AllDownloadsWidget::openSelectedFolder()
{
    for (const BitTorrent::Torrent *torrent : selectedTorrents())
        Utils::Gui::openPath(torrent->savePath());
    DownloadActions::openFolders(selectedMedia());
}

void AllDownloadsWidget::showContextMenu(const QPoint &pos)
{
    const QList<BitTorrent::Torrent *> torrents = selectedTorrents();
    const QList<Download::MediaDownload *> media = selectedMedia();
    if (torrents.isEmpty() && media.isEmpty())
        return;

    const bool anyStartable = std::ranges::any_of(torrents, [](const BitTorrent::Torrent *t) { return t->isStopped(); })
        || std::ranges::any_of(media, [](const Download::MediaDownload *d) { return d->canStart(); });
    const bool anyActive = std::ranges::any_of(torrents, [](const BitTorrent::Torrent *t) { return !t->isStopped(); })
        || std::ranges::any_of(media, [](const Download::MediaDownload *d) { return d->isActive(); });

    QStringList names;
    QStringList paths;
    for (const BitTorrent::Torrent *torrent : torrents)
    {
        names.append(torrent->name());
        paths.append(torrent->contentPath().toString());
    }
    for (const Download::MediaDownload *download : media)
    {
        names.append(download->name());
        paths.append(download->effectiveFolder().toString());
    }

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto *theme = UIThemeManager::instance();

    if (anyStartable)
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
