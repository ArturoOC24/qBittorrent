#include "mediadownloadswidget.h"

#include <functional>

#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLineEdit>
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
#include "mediadownloadsmodel.h"

using namespace Qt::Literals::StringLiterals;

MediaDownloadsWidget::MediaDownloadsWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_view = new DownloadsView(this);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);

    m_model = new MediaDownloadsModel(this);
    m_view->setModel(m_model);
    m_view->setItemDelegate(new DownloadProgressDelegate(MediaDownloadsModel::TR_PROGRESS, m_view));
    m_view->header()->resizeSection(MediaDownloadsModel::TR_NAME, 360);
    m_view->setupColumns(u"GUI/MediaDownloads/HeaderStateV2"_s
        , {MediaDownloadsModel::TR_DOWNLOADED, MediaDownloadsModel::TR_REMAINING, MediaDownloadsModel::TR_COMPLETION_DATE
            , MediaDownloadsModel::TR_DOWNLOAD_PATH, MediaDownloadsModel::TR_UPLOADER, MediaDownloadsModel::TR_DURATION
            , MediaDownloadsModel::TR_FORMAT, MediaDownloadsModel::TR_CONTAINER, MediaDownloadsModel::TR_URL});
    m_view->header()->setSectionResizeMode(MediaDownloadsModel::TR_NAME, QHeaderView::Interactive);

    // The "#" queue column exists only while a simultaneous limit is set,
    // like the transfer list with the torrent queue disabled.
    const auto updateQueueColumn = [this]
    {
        const auto *manager = Download::MediaDownloadManager::instance();
        const bool queueing = manager && manager->isQueueingEnabled();
        m_view->setColumnHidden(MediaDownloadsModel::TR_QUEUE_POSITION, !queueing);
        if (queueing && (m_view->columnWidth(MediaDownloadsModel::TR_QUEUE_POSITION) <= 5))
            m_view->setColumnWidth(MediaDownloadsModel::TR_QUEUE_POSITION, 36);
    };
    updateQueueColumn();
    if (const auto *manager = Download::MediaDownloadManager::instance())
        connect(manager, &Download::MediaDownloadManager::optionsChanged, this, updateQueueColumn);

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

    layout->addWidget(m_view, 1);

    connect(m_view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &MediaDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &MediaDownloadsWidget::refreshDetails);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &MediaDownloadsWidget::refreshDetails);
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
    Download::MediaDownload *download = current.isValid() ? m_model->downloadForRow(current.row()) : nullptr;
    if (!download)
    {
        m_details->clear();
        return;
    }
    const QString status = m_model->index(current.row(), MediaDownloadsModel::TR_STATUS).data().toString();
    m_details->showMedia(download, status);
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

namespace
{
    // The most relevant playable/openable file of a download (largest non-image).
    QString mainFileOf(const Download::MediaDownload *download)
    {
        const Path folder = download->contentPath();
        if (folder.isEmpty() || !QDir(folder.data()).exists())
            return {};

        static const QStringList images {u"jpg"_s, u"jpeg"_s, u"png"_s, u"webp"_s, u"gif"_s, u"bmp"_s};
        QString best;
        qint64 bestSize = -1;
        QDirIterator it(folder.data(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            const QFileInfo info(it.next());
            if (images.contains(info.suffix().toLower()))
                continue;
            if (info.size() > bestSize)
            {
                best = info.filePath();
                bestSize = info.size();
            }
        }
        return best;
    }
}

void MediaDownloadsWidget::showContextMenu(const QPoint &pos)
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    QList<Download::MediaDownload *> selected;
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
            selected.append(d);
    }

    if (selected.isEmpty())
        return;

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto *theme = UIThemeManager::instance();

    if (!selected.isEmpty())
    {
        bool anyActive = false;
        bool anyResumable = false;
        for (const Download::MediaDownload *d : std::as_const(selected))
        {
            anyActive = anyActive || !d->isFinished();
            anyResumable = anyResumable || (d->state() == Download::DownloadState::Stopped)
                    || (d->state() == Download::DownloadState::Errored) || (d->state() == Download::DownloadState::Queued);
        }
        const bool single = (selected.size() == 1);
        Download::MediaDownload *first = selected.first();

        if (anyResumable)
            menu->addAction(theme->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("&Start"), this, &MediaDownloadsWidget::startSelected);
        if (anyActive)
            menu->addAction(theme->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Sto&p"), this, &MediaDownloadsWidget::stopSelected);
        menu->addAction(theme->getIcon(u"reannounce"_s, u"view-refresh"_s), tr("Reload &formats and info"), this, [selected]
        {
            for (Download::MediaDownload *d : selected)
                d->refreshInfo();
        });
        menu->addAction(theme->getIcon(u"force-recheck"_s, u"view-refresh"_s), tr("Re&start download"), this, [selected]
        {
            for (Download::MediaDownload *d : selected)
                d->restart();
        });

        menu->addSeparator();
        menu->addAction(theme->getIcon(u"list-remove"_s), tr("&Remove"), this, [this] { removeSelected(false); });

        menu->addSeparator();
        menu->addAction(theme->getIcon(u"set-location"_s, u"inode-directory"_s), tr("Set loc&ation..."), this, [this, selected]
        {
            const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose save path"), selected.first()->savePath().data());
            if (dir.isEmpty())
                return;
            for (Download::MediaDownload *d : selected)
            {
                if (!d->setLocation(Path(dir)))
                    QMessageBox::warning(this, tr("Set location"), tr("Could not move '%1'. Stop it first or check the destination.").arg(d->name()));
            }
        });
        if (single)
        {
            menu->addAction(theme->getIcon(u"edit-rename"_s), tr("Re&name..."), this, [this, first]
            {
                bool ok = false;
                const QString name = QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, first->name(), &ok);
                if (ok)
                    first->setName(name.trimmed());
            });
        }

        auto *copyMenu = menu->addMenu(theme->getIcon(u"edit-copy"_s), tr("Cop&y"));
        const auto copyAction = [this, copyMenu, selected](const QIcon &icon, const QString &text, const std::function<QString(const Download::MediaDownload *)> &field)
        {
            copyMenu->addAction(icon, text, this, [selected, field]
            {
                QStringList values;
                for (const Download::MediaDownload *d : selected)
                    values.append(field(d));
                QGuiApplication::clipboard()->setText(values.join(u'\n'));
            });
        };
        copyAction(theme->getIcon(u"name"_s, u"edit-copy"_s), tr("&Name"), [](const Download::MediaDownload *d) { return d->name(); });
        copyAction(theme->getIcon(u"insert-link"_s, u"edit-copy"_s), tr("&Link"), [](const Download::MediaDownload *d) { return d->url(); });
        copyAction(theme->getIcon(u"directory"_s, u"edit-copy"_s), tr("Content &Path"), [](const Download::MediaDownload *d)
        {
            return (d->contentPath().isEmpty() ? d->savePath() : d->contentPath()).toString();
        });
        copyAction(theme->getIcon(u"help-about"_s, u"edit-copy"_s), tr("Download &ID"), [](const Download::MediaDownload *d) { return d->id(); });

        menu->addSeparator();
        auto *preview = menu->addAction(theme->getIcon(u"view-preview"_s), tr("Pre&view file..."), this, [selected]
        {
            for (const Download::MediaDownload *d : selected)
            {
                const QString file = mainFileOf(d);
                if (!file.isEmpty())
                    Utils::Gui::openPath(Path(file));
            }
        });
        preview->setEnabled(std::ranges::any_of(selected, [](const Download::MediaDownload *d) { return !mainFileOf(d).isEmpty(); }));
        menu->addAction(theme->getIcon(u"directory"_s), tr("Open destination &folder"), this, &MediaDownloadsWidget::openSelectedFolder);
    }

    menu->popup(m_view->viewport()->mapToGlobal(pos));
}

void MediaDownloadsWidget::startSelected()
{
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
        {
            if ((d->state() == Download::DownloadState::Stopped) || (d->state() == Download::DownloadState::Errored)
                    || (d->state() == Download::DownloadState::Queued))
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

void MediaDownloadsWidget::moveSelected(const int move)
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    QList<Download::MediaDownload *> selected;
    for (const QModelIndex &idx : m_view->selectionModel()->selectedRows())
    {
        if (Download::MediaDownload *d = m_model->downloadForRow(idx.row()))
            selected.append(d);
    }
    if (selected.isEmpty())
        return;

    manager->moveInQueue(selected, static_cast<Download::MediaDownloadManager::QueueMove>(move));

    // The model was reset: select the moved downloads again.
    QItemSelection selection;
    for (const Download::MediaDownload *d : std::as_const(selected))
    {
        const int row = m_model->rowForDownload(d);
        if (row >= 0)
            selection.select(m_model->index(row, 0), m_model->index(row, MediaDownloadsModel::NB_COLUMNS - 1));
    }
    m_view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
    if (!selection.isEmpty())
        m_view->setCurrentIndex(selection.first().topLeft());
}
