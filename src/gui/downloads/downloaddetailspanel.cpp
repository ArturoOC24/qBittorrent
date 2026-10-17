#include "downloaddetailspanel.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QStackedLayout>
#include <QTreeView>
#include <QVBoxLayout>
#include <QSplitter>
#include <QTabWidget>
#include <QToolButton>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "base/utils/misc.h"
#include "gui/collapsiblesplitter.h"
#include "gui/uithememanager.h"
#include "gui/utils.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    QString sizeText(const qint64 size)
    {
        return (size >= 0) ? Utils::Misc::friendlyUnit(size) : u"-"_s;
    }

    QString speedText(const qint64 speed)
    {
        return (speed > 0) ? Utils::Misc::friendlyUnit(speed, true) : u"-"_s;
    }

    QString etaText(const qint64 eta)
    {
        return (eta > 0) ? Utils::Misc::userFriendlyDuration(eta) : u"-"_s;
    }
}

DownloadDetailsPanel::DownloadDetailsPanel(QWidget *parent)
    : QWidget(parent)
{
    // Same object name as the torrent properties panel so it inherits its card styling.
    setObjectName(u"propertiesPanel"_s);

    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto *tabs = new QTabWidget(this);
    tabs->setTabPosition(QTabWidget::South);
    outer->addWidget(tabs);

    auto *page = new QWidget(tabs);
    m_stack = new QStackedLayout(page);

    m_placeholder = new QLabel(tr("Select a download to see its details."), page);
    m_placeholder->setAlignment(Qt::AlignCenter);
    m_placeholder->setEnabled(false);
    m_stack->addWidget(m_placeholder);

    m_content = new QWidget(page);
    auto *columns = new QHBoxLayout(m_content);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(10);

    const auto makeSection = [this, columns](Section &section, const QString &title)
    {
        section.box = new QGroupBox(title, m_content);
        section.grid = new QGridLayout(section.box);
        section.grid->setColumnStretch(1, 1);
        section.grid->setRowStretch(100, 1);
        columns->addWidget(section.box, 1);
    };
    makeSection(m_transfer, tr("Transfer"));
    makeSection(m_info, tr("Information"));

    m_stack->addWidget(m_content);
    tabs->addTab(page, tr("General"));

    // Files tab: the download's folder, like the torrent Content tab.
    auto *filesPage = new QWidget(tabs);
    m_filesStack = new QStackedLayout(filesPage);
    m_filesModel = new QFileSystemModel(this);
    m_filesView = new QTreeView(filesPage);
    m_filesView->setModel(m_filesModel);
    m_filesView->setFrameShape(QFrame::NoFrame);
    m_filesView->setUniformRowHeights(true);
    m_filesView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_filesView->setColumnHidden(2, true);
    m_filesView->setColumnHidden(3, true);
    m_filesView->header()->resizeSection(0, 420);
    auto *noFiles = new QLabel(tr("No files yet."), filesPage);
    noFiles->setAlignment(Qt::AlignCenter);
    noFiles->setEnabled(false);
    m_filesStack->addWidget(m_filesView);
    m_filesStack->addWidget(noFiles);
    tabs->addTab(filesPage, tr("Files"));

    connect(m_filesView, &QTreeView::doubleClicked, this, [this](const QModelIndex &index)
    {
        Utils::Gui::openPath(Path(m_filesModel->filePath(index)));
    });
    connect(m_filesView->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &index)
    {
        const QFileInfo info(m_filesModel->filePath(index));
        m_previewFile = info.isFile() ? info.absoluteFilePath() : QString();
        updatePreview();
    });

    // Preview tab: thumbnail (or the file) with a shortcut to open it.
    auto *previewPage = new QWidget(tabs);
    auto *previewLayout = new QVBoxLayout(previewPage);
    m_previewImage = new QLabel(previewPage);
    m_previewImage->setAlignment(Qt::AlignCenter);
    m_previewImage->setMinimumHeight(40);
    m_previewImage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_previewInfo = new QLabel(previewPage);
    m_previewInfo->setAlignment(Qt::AlignCenter);
    m_previewInfo->setWordWrap(true);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    m_openButton = new QPushButton(tr("Open"), previewPage);
    m_openFolderButton = new QPushButton(tr("Open folder"), previewPage);
    buttons->addWidget(m_openButton);
    buttons->addWidget(m_openFolderButton);
    buttons->addStretch();
    previewLayout->addWidget(m_previewImage, 1);
    previewLayout->addWidget(m_previewInfo);
    previewLayout->addLayout(buttons);
    tabs->addTab(previewPage, tr("Preview"));
    connect(m_openButton, &QPushButton::clicked, this, [this] { openPreviewFile(); });
    connect(m_openFolderButton, &QPushButton::clicked, this, [this]
    {
        if (!m_folder.isEmpty())
            Utils::Gui::openPath(m_folder);
    });

    clear();
}

QSplitter *DownloadDetailsPanel::createSplitter(QWidget *view, DownloadDetailsPanel *panel, QWidget *parent)
{
    auto *splitter = new CollapsibleSplitter(Qt::Vertical, parent);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(15);
    splitter->setFrameShape(QFrame::NoFrame);
    splitter->addWidget(view);
    splitter->addWidget(panel);
    splitter->setCollapsible(1, true);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);

    if (auto *handle = qobject_cast<CollapsibleSplitterHandle *>(splitter->handle(1)))
    {
        QToolButton *pill = handle->toggleButton();
        const auto refresh = [splitter, pill]
        {
            const bool hidden = (splitter->sizes().value(1) == 0);
            pill->setIcon(UIThemeManager::instance()->getIcon(hidden ? u"sort-asc"_s : u"sort-desc"_s));
            pill->setToolTip(hidden ? tr("Show details panel") : tr("Hide details panel"));
        };
        refresh();
        QObject::connect(splitter, &QSplitter::splitterMoved, pill, refresh);
        QObject::connect(pill, &QToolButton::clicked, splitter, [splitter, refresh]
        {
            const int total = splitter->height();
            if (splitter->sizes().value(1) == 0)
                splitter->setSizes({(total * 3) / 5, (total * 2) / 5});
            else
                splitter->setSizes({total, 0});
            refresh();
        });
    }
    return splitter;
}

void DownloadDetailsPanel::clear()
{
    m_stack->setCurrentWidget(m_placeholder);
    setContentFolder({});
}

namespace
{
    bool isImage(const QString &file)
    {
        static const QStringList suffixes {u"jpg"_s, u"jpeg"_s, u"png"_s, u"webp"_s, u"gif"_s, u"bmp"_s};
        return suffixes.contains(QFileInfo(file).suffix().toLower());
    }
}

void DownloadDetailsPanel::setContentFolder(const Path &folder)
{
    const bool changed = (folder != m_folder);
    const bool exists = !folder.isEmpty() && QDir(folder.data()).exists();
    if (changed)
    {
        m_folder = folder;
        m_previewFile.clear();
        if (exists)
        {
            m_filesModel->setRootPath(folder.data());
            m_filesView->setRootIndex(m_filesModel->index(folder.data()));
        }
    }

    m_filesStack->setCurrentIndex(exists ? 0 : 1);
    if (changed || m_previewFile.isEmpty())
        updatePreview();
}

void DownloadDetailsPanel::updatePreview()
{
    QString file = m_previewFile;
    QString image;
    if (!m_folder.isEmpty() && QDir(m_folder.data()).exists())
    {
        QString largest;
        qint64 largestSize = -1;
        QDirIterator it(m_folder.data(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            const QFileInfo info(it.next());
            if (image.isEmpty() && isImage(info.filePath()))
                image = info.filePath();
            if (!isImage(info.filePath()) && (info.size() > largestSize))
            {
                largest = info.filePath();
                largestSize = info.size();
            }
        }
        if (file.isEmpty())
            file = largest.isEmpty() ? image : largest;
        if (isImage(file))
            image = file;
    }

    m_previewFile = file;
    QPixmap pixmap;
    if (!image.isEmpty())
        pixmap.load(image);
    if (!pixmap.isNull())
        m_previewImage->setPixmap(pixmap.scaled(m_previewImage->size().expandedTo({64, 64}), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    else
        m_previewImage->clear();
    m_previewInfo->setText(file.isEmpty() ? tr("Nothing to preview yet.") : QFileInfo(file).fileName());
    m_openButton->setEnabled(!file.isEmpty());
    m_openFolderButton->setEnabled(!m_folder.isEmpty());
}

void DownloadDetailsPanel::openPreviewFile() const
{
    if (!m_previewFile.isEmpty())
        Utils::Gui::openPath(Path(m_previewFile));
}

void DownloadDetailsPanel::setFields(Section &section, const Fields &fields)
{
    QStringList captions;
    for (const auto &field : fields)
        captions.append(field.first);

    if (captions != section.captions)
    {
        qDeleteAll(section.box->findChildren<QLabel *>(QString(), Qt::FindDirectChildrenOnly));
        section.values.clear();
        section.captions = captions;

        for (int i = 0; i < fields.size(); ++i)
        {
            auto *caption = new QLabel(fields.at(i).first + u":"_s, section.box);
            caption->setEnabled(false);
            auto *value = new QLabel(section.box);
            value->setTextInteractionFlags(Qt::TextSelectableByMouse);
            value->setWordWrap(true);
            section.grid->addWidget(caption, i, 0, Qt::AlignTop);
            section.grid->addWidget(value, i, 1, Qt::AlignTop);
            section.values.append(value);
        }
    }

    for (int i = 0; i < fields.size(); ++i)
        section.values.at(i)->setText(fields.at(i).second);
}

void DownloadDetailsPanel::showFields(const Fields &transfer, const Fields &info)
{
    setFields(m_transfer, transfer);
    setFields(m_info, info);
    m_stack->setCurrentWidget(m_content);
}

void DownloadDetailsPanel::showMedia(const Download::MediaDownload *d, const QString &status)
{
    const Fields transfer {
        {tr("Status"), status},
        {tr("Progress"), u"%1%"_s.arg(d->progress())},
        {tr("Downloaded"), sizeText(d->downloadedSize())},
        {tr("Size"), sizeText(d->totalSize())},
        {tr("Speed"), speedText(d->downloadSpeed())},
        {tr("ETA"), etaText(d->eta())}
    };
    Fields info {
        {tr("Name"), d->name()},
        {tr("Type"), u"yt-dlp"_s},
        {tr("Link"), d->url()},
        {tr("Save path"), d->savePath().toString()}
    };
    if (!d->errorMessage().isEmpty())
        info.append({tr("Error"), d->errorMessage()});
    showFields(transfer, info);
    setContentFolder(d->contentPath());
}

void DownloadDetailsPanel::showTorrent(const BitTorrent::Torrent *t, const QString &status)
{
    const Fields transfer {
        {tr("Status"), status},
        {tr("Progress"), u"%1%"_s.arg(static_cast<int>(t->progress() * 100))},
        {tr("Downloaded"), sizeText(t->totalDownload())},
        {tr("Size"), sizeText(t->totalSize())},
        {tr("Speed"), speedText(t->downloadPayloadRate())},
        {tr("ETA"), etaText(t->eta())}
    };
    const Fields info {
        {tr("Name"), t->name()},
        {tr("Type"), tr("Torrent")},
        {tr("Hash"), t->id().toString()},
        {tr("Save path"), t->savePath().toString()}
    };
    showFields(transfer, info);

    Path folder = t->contentPath();
    if (!folder.isEmpty() && QFileInfo(folder.data()).isFile())
        folder = folder.parentPath();
    setContentFolder(folder);
}
