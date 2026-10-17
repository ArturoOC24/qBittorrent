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

    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto *theme = UIThemeManager::instance();

    menu->addAction(theme->getIcon(u"list-add"_s), tr("Add &link..."), this, &MediaDownloadsWidget::promptAddDownload);

    if (!selected.isEmpty())
    {
        bool anyActive = false;
        bool anyResumable = false;
        for (const Download::MediaDownload *d : std::as_const(selected))
        {
            anyActive = anyActive || !d->isFinished();
            anyResumable = anyResumable || (d->state() == Download::DownloadState::Stopped)
                    || (d->state() == Download::DownloadState::Errored);
        }
        const bool single = (selected.size() == 1);
        Download::MediaDownload *first = selected.first();

        menu->addSeparator();
        if (anyResumable)
            menu->addAction(theme->getIcon(u"torrent-start"_s, u"media-playback-start"_s), tr("&Start"), this, &MediaDownloadsWidget::startSelected);
        if (anyActive)
            menu->addAction(theme->getIcon(u"torrent-stop"_s, u"media-playback-pause"_s), tr("Sto&p"), this, &MediaDownloadsWidget::stopSelected);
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
            if ((d->state() == Download::DownloadState::Stopped) || (d->state() == Download::DownloadState::Errored))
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
