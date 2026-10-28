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

#include "mediadownloadswidget.h"

#include <functional>

#include <QClipboard>
#include <QFileDialog>
#include <QGuiApplication>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QShortcut>
#include <QVBoxLayout>

#include "base/downloads/mediadownload.h"
#include "base/downloads/mediadownloadmanager.h"
#include "downloadactions.h"
#include "downloaddetailspanel.h"
#include "downloadprogressdelegate.h"
#include "downloadsview.h"
#include "gui/uithememanager.h"
#include "mediaadddialog.h"
#include "mediadownloadsmodel.h"

using namespace Qt::Literals::StringLiterals;

MediaDownloadsWidget::MediaDownloadsWidget(const Download::EngineType engine, QWidget *parent)
    : QWidget(parent)
    , m_engine {engine}
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_view = new DownloadsView(this);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_model = new MediaDownloadsModel(engine, this);
    m_view->setModel(m_model);
    m_view->setItemDelegate(new DownloadProgressDelegate(MediaDownloadsModel::MDL_PROGRESS, m_view));
    m_view->header()->resizeSection(MediaDownloadsModel::MDL_NAME, 360);

    // Columns hidden until the user enables them; each engine keeps its own layout.
    QList<int> hidden {MediaDownloadsModel::MDL_DOWNLOADED, MediaDownloadsModel::MDL_REMAINING
        , MediaDownloadsModel::MDL_COMPLETION_DATE, MediaDownloadsModel::MDL_DOWNLOAD_PATH
        , MediaDownloadsModel::MDL_UPLOADER, MediaDownloadsModel::MDL_URL};
    if (engine == Download::EngineType::GalleryDl)
    {
        hidden << MediaDownloadsModel::MDL_DURATION << MediaDownloadsModel::MDL_RESOLUTION
               << MediaDownloadsModel::MDL_FORMAT << MediaDownloadsModel::MDL_CONTAINER;
    }
    else
    {
        hidden << MediaDownloadsModel::MDL_FILES << MediaDownloadsModel::MDL_DURATION
               << MediaDownloadsModel::MDL_FORMAT << MediaDownloadsModel::MDL_CONTAINER;
    }
    m_view->setupColumns(u"GUI/MediaDownloads/%1/HeaderState"_s.arg(Download::engineId(engine)), hidden);

    updateQueueColumn();
    if (const auto *manager = Download::MediaDownloadManager::instance())
        connect(manager, &Download::MediaDownloadManager::optionsChanged, this, &MediaDownloadsWidget::updateQueueColumn);

    connect(m_view, &QWidget::customContextMenuRequested, this, &MediaDownloadsWidget::showContextMenu);
    connect(m_view, &QAbstractItemView::doubleClicked, this, [this] { openSelectedFolder(); });

    // Same keys as the transfer list: Delete removes, Shift+Delete removes with files.
    const auto *deleteHotkey = new QShortcut(QKeySequence(QKeySequence::Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(deleteHotkey, &QShortcut::activated, this, [this] { removeSelected(false); });
    const auto *permDeleteHotkey = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), m_view, nullptr, nullptr, Qt::WidgetShortcut);
    connect(permDeleteHotkey, &QShortcut::activated, this, [this] { removeSelected(true); });

    layout->addWidget(m_view, 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MediaDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &topLeft, const QModelIndex &bottomRight)
    {
        // Only the current row matters to the panel.
        const int current = m_view->currentIndex().row();
        // Queue-number-only updates (sent for every row) do not concern it.
        const bool queueOnly = (topLeft.column() == MediaDownloadsModel::MDL_QUEUE_POSITION)
            && (bottomRight.column() == MediaDownloadsModel::MDL_QUEUE_POSITION);
        if ((current >= topLeft.row()) && (current <= bottomRight.row()) && !queueOnly)
            refreshDetails();
    });
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &MediaDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::modelReset, this, &MediaDownloadsWidget::refreshDetails);
}

Download::EngineType MediaDownloadsWidget::engine() const
{
    return m_engine;
}

// The "#" queue column exists only while a simultaneous limit is set, like the
// transfer list with the torrent queue disabled.
void MediaDownloadsWidget::updateQueueColumn()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    const bool queueing = manager && manager->isQueueingEnabled();
    m_view->setColumnHidden(MediaDownloadsModel::MDL_QUEUE_POSITION, !queueing);
    if (queueing && (m_view->columnWidth(MediaDownloadsModel::MDL_QUEUE_POSITION) <= 5))
        m_view->setColumnWidth(MediaDownloadsModel::MDL_QUEUE_POSITION, 36);
}

void MediaDownloadsWidget::setDetailsPanel(DownloadDetailsPanel *panel)
{
    m_details = panel;
    refreshDetails();
}

void MediaDownloadsWidget::refreshDetails()
{
    // The panel is shared between tabs: only the visible tab drives it.
    if (!m_details || !isVisible())
        return;

    const QModelIndex current = m_view->currentIndex();
    if (Download::MediaDownload *download = current.isValid() ? m_model->downloadForRow(current.row()) : nullptr)
        m_details->showMedia(download);
    else
        m_details->clear();
}

QList<Download::MediaDownload *> MediaDownloadsWidget::selectedDownloads() const
{
    QList<Download::MediaDownload *> result;
    for (const QModelIndex &index : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *download = m_model->downloadForRow(index.row()))
            result.append(download);
    }
    return result;
}

void MediaDownloadsWidget::removeSelected(const bool deleteFiles)
{
    DownloadActions::remove(this, selectedDownloads(), {}, deleteFiles);
}

void MediaDownloadsWidget::startSelected(const bool force)
{
    DownloadActions::start(selectedDownloads(), force);
}

void MediaDownloadsWidget::stopSelected()
{
    DownloadActions::stop(selectedDownloads());
}

void MediaDownloadsWidget::openSelectedFolder()
{
    DownloadActions::openFolders(selectedDownloads());
}

void MediaDownloadsWidget::moveSelected(const Download::MediaDownloadManager::QueueMove move)
{
    auto *manager = Download::MediaDownloadManager::instance();
    const QList<Download::MediaDownload *> selected = selectedDownloads();
    if (!manager || selected.isEmpty())
        return;

    manager->moveInQueue(selected, move);

    // The model was reset: select the moved downloads again.
    QItemSelection selection;
    for (const Download::MediaDownload *download : selected)
    {
        if (const int row = m_model->rowForDownload(download); row >= 0)
            selection.select(m_model->index(row, 0), m_model->index(row, MediaDownloadsModel::NB_COLUMNS - 1));
    }
    m_view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
    if (!selection.isEmpty())
        m_view->setCurrentIndex(selection.first().topLeft());
}

void MediaDownloadsWidget::promptAddLink()
{
    // Pre-fill with a link from the clipboard, if any.
    QString suggestion = QGuiApplication::clipboard()->text().trimmed();
    if (!suggestion.startsWith(u"http", Qt::CaseInsensitive) || suggestion.contains(u'\n'))
        suggestion.clear();

    const QString engineName = (m_engine == Download::EngineType::GalleryDl) ? u"gallery-dl"_s : u"yt-dlp"_s;
    bool ok = false;
    const QString url = QInputDialog::getText(this, tr("Add link to %1").arg(engineName)
        , tr("Link (it is downloaded with %1, whatever the site):").arg(engineName), QLineEdit::Normal, suggestion, &ok).trimmed();
    if (!ok || url.isEmpty())
        return;

    if (!DownloadActions::confirmDuplicate(this, url))
        return;

    const auto *manager = Download::MediaDownloadManager::instance();
    if (manager && !manager->isEngineAvailable(m_engine))
    {
        QMessageBox::warning(this, tr("Add link"), tr("%1 was not found. Install it or set its location in Options.").arg(engineName));
        return;
    }
    if (manager && manager->options().showAddDialog)
    {
        auto *dialog = new MediaAddDialog(url, m_engine, this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
        return;
    }

    Download::AddDownloadParams params;
    params.url = url;
    params.engine = m_engine;
    Download::MediaDownloadManager::instance()->addDownload(params);
}

void MediaDownloadsWidget::showContextMenu(const QPoint &pos)
{
    auto *theme = UIThemeManager::instance();
    const QList<Download::MediaDownload *> selection = selectedDownloads();
    if (selection.isEmpty())
    {
        // Empty area: adding is all there is to do.
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addAction(theme->getIcon(u"insert-link"_s), tr("&Add link..."), this, &MediaDownloadsWidget::promptAddLink);
        menu->popup(m_view->viewport()->mapToGlobal(pos));
        return;
    }

    // The menu does not block: the downloads may be removed while it is open.
    QList<QPointer<Download::MediaDownload>> selected;
    for (Download::MediaDownload *download : selection)
        selected.append(download);
    const auto alive = [selected]
    {
        QList<Download::MediaDownload *> result;
        for (const QPointer<Download::MediaDownload> &download : selected)
        {
            if (download)
                result.append(download);
        }
        return result;
    };

    const bool anyActive = std::ranges::any_of(selection, [](const Download::MediaDownload *d) { return d->isActive(); });
    const bool anyStartable = std::ranges::any_of(selection, [](const Download::MediaDownload *d) { return d->canStart(); });

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    menu->addAction(theme->getIcon(u"insert-link"_s), tr("&Add link..."), this, &MediaDownloadsWidget::promptAddLink);
    menu->addSeparator();

    if (anyStartable)
    {
        menu->addAction(theme->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("&Start"), this, [this] { startSelected(false); });
        menu->addAction(theme->getIcon(u"torrent-start-forced"_s, u"media-playback-start"_s), tr("Force Star&t"), this, [this] { startSelected(true); });
    }
    if (anyActive)
        menu->addAction(theme->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Sto&p"), this, &MediaDownloadsWidget::stopSelected);
    // Resumes interrupted or failed files: partial files continue, finished
    // files are skipped (unlike "Restart download").
    const bool anyIncomplete = std::ranges::any_of(selection, [](const Download::MediaDownload *d)
    {
        return (d->state() == Download::DownloadState::Errored) || (d->failedFiles() > 0)
            || ((d->state() == Download::DownloadState::Stopped) && (d->progress() > 0));
    });
    if (anyIncomplete)
    {
        menu->addAction(theme->getIcon(u"view-refresh"_s), tr("Retry &incomplete files"), this, [alive]
        {
            DownloadActions::start(alive(), true);
        });
    }
    menu->addAction(theme->getIcon(u"reannounce"_s, u"view-refresh"_s), tr("Reload &formats and info"), this, [alive]
    {
        for (Download::MediaDownload *download : alive())
            download->refreshInfo();
    });
    QAction *restartAction = menu->addAction(theme->getIcon(u"force-recheck"_s, u"view-refresh"_s), tr("Re&start download"), this, [alive]
    {
        for (Download::MediaDownload *download : alive())
            download->restart();
    });
    restartAction->setToolTip(tr("Discard what was downloaded and start from scratch"));
    menu->setToolTipsVisible(true);

    // Hand the downloads to the other engine, e.g. when a site was routed wrongly.
    const Download::EngineType other = (m_engine == Download::EngineType::YtDlp) ? Download::EngineType::GalleryDl : Download::EngineType::YtDlp;
    const QString otherName = (other == Download::EngineType::GalleryDl) ? u"gallery-dl"_s : u"yt-dlp"_s;
    menu->addAction(theme->getIcon(u"edit-rename"_s), tr("S&witch to %1").arg(otherName), this, [this, alive, other, otherName]
    {
        auto *manager = Download::MediaDownloadManager::instance();
        if (!manager)
            return;
        if (!manager->isEngineAvailable(other))
        {
            QMessageBox::warning(this, tr("Switch engine"), tr("%1 was not found. Install it or set its location in Options.").arg(otherName));
            return;
        }
        for (Download::MediaDownload *download : alive())
            manager->switchEngine(download, other);
    });

    menu->addSeparator();
    menu->addAction(theme->getIcon(u"list-remove"_s), tr("&Remove"), this, [this] { removeSelected(false); });

    menu->addSeparator();
    menu->addAction(theme->getIcon(u"set-location"_s, u"inode-directory"_s), tr("Set loc&ation..."), this, [this, alive]
    {
        const QList<Download::MediaDownload *> downloads = alive();
        if (downloads.isEmpty())
            return;
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose save path"), downloads.first()->savePath().data());
        if (dir.isEmpty())
            return;
        for (Download::MediaDownload *download : downloads)
        {
            if (!download->setLocation(Path(dir)))
                QMessageBox::warning(this, tr("Set location"), tr("Could not move '%1'. Stop it first or check the destination.").arg(download->name()));
        }
    });
    if (selection.size() == 1)
    {
        menu->addAction(theme->getIcon(u"edit-rename"_s), tr("Re&name..."), this, [this, alive]
        {
            const QList<Download::MediaDownload *> downloads = alive();
            if (downloads.isEmpty())
                return;
            bool ok = false;
            const QString name = QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, downloads.first()->name(), &ok);
            if (ok)
                downloads.first()->setName(name.trimmed());
        });
    }

    auto *copyMenu = menu->addMenu(theme->getIcon(u"edit-copy"_s), tr("Cop&y"));
    const auto addCopy = [this, copyMenu, alive](const QIcon &icon, const QString &text, const std::function<QString (const Download::MediaDownload *)> &field)
    {
        copyMenu->addAction(icon, text, this, [alive, field]
        {
            QStringList values;
            for (const Download::MediaDownload *download : alive())
                values.append(field(download));
            QGuiApplication::clipboard()->setText(values.join(u'\n'));
        });
    };
    addCopy(theme->getIcon(u"name"_s, u"edit-copy"_s), tr("&Name"), [](const Download::MediaDownload *d) { return d->name(); });
    addCopy(theme->getIcon(u"insert-link"_s, u"edit-copy"_s), tr("&Link"), [](const Download::MediaDownload *d) { return d->url(); });
    addCopy(theme->getIcon(u"directory"_s, u"edit-copy"_s), tr("Content &Path"), [](const Download::MediaDownload *d) { return d->effectiveFolder().toString(); });
    addCopy(theme->getIcon(u"help-about"_s, u"edit-copy"_s), tr("Download &ID"), [](const Download::MediaDownload *d) { return d->id(); });

    menu->addSeparator();
    QAction *preview = menu->addAction(theme->getIcon(u"view-preview"_s), tr("Pre&view file..."), this, [alive]
    {
        DownloadActions::openMainFiles(alive());
    });
    preview->setEnabled(std::ranges::any_of(selection, [](const Download::MediaDownload *d) { return !d->contentPath().isEmpty(); }));
    menu->addAction(theme->getIcon(u"directory"_s), tr("Open destination &folder"), this, &MediaDownloadsWidget::openSelectedFolder);

    menu->popup(m_view->viewport()->mapToGlobal(pos));
}
