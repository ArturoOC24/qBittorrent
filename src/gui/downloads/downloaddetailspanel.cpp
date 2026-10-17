#include "downloaddetailspanel.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QDate>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QTreeWidget>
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
#include "base/types.h"
#include "base/utils/misc.h"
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

    // Same outer margins as the torrent properties panel (propertieswidget.ui).
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(10, 0, 10, 0);
    outer->setSpacing(0);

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
    makeSection(m_format, tr("Format"));
    makeSection(m_info, tr("Information"));

    m_stack->addWidget(m_content);
    tabs->addTab(page, tr("General"));

    // Formats tab: every format the site offers; the downloaded ones are marked.
    auto *formatsPage = new QWidget(tabs);
    m_formatsStack = new QStackedLayout(formatsPage);
    m_formatsTree = new QTreeWidget(formatsPage);
    m_formatsTree->setRootIsDecorated(false);
    m_formatsTree->setUniformRowHeights(true);
    m_formatsTree->setFrameShape(QFrame::NoFrame);
    m_formatsTree->setHeaderLabels({tr("ID"), tr("Container"), tr("Resolution"), tr("FPS"), tr("Video codec")
        , tr("Audio codec"), tr("Bitrate"), tr("Size"), tr("Dynamic range"), tr("Protocol"), tr("Note")});
    m_noFormats = new QLabel(tr("Format information appears once the download starts."), formatsPage);
    m_noFormats->setAlignment(Qt::AlignCenter);
    m_noFormats->setEnabled(false);
    m_formatsStack->addWidget(m_formatsTree);
    m_formatsStack->addWidget(m_noFormats);
    tabs->addTab(formatsPage, tr("Formats"));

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

void DownloadDetailsPanel::clear()
{
    m_stack->setCurrentWidget(m_placeholder);
    setFormats({}, {});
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

void DownloadDetailsPanel::showFields(const Fields &transfer, const Fields &info, const Fields &format)
{
    setFields(m_transfer, transfer);
    setFields(m_info, info);
    setFields(m_format, format);
    m_format.box->setVisible(!format.isEmpty());
    m_stack->setCurrentWidget(m_content);
}

namespace
{
    QString codecText(const QString &codec)
    {
        return (codec.isEmpty() || (codec == u"none")) ? QString() : codec;
    }

    QString bitrateText(const double kbps)
    {
        return (kbps > 0) ? QObject::tr("%1 kbit/s").arg(QString::number(kbps, 'f', 0)) : QString();
    }

    // yt-dlp sizes: exact when known, otherwise the approximation.
    qint64 formatSize(const QJsonObject &format)
    {
        const double exact = format.value(u"filesize"_s).toDouble(-1);
        return static_cast<qint64>((exact > 0) ? exact : format.value(u"filesize_approx"_s).toDouble(-1));
    }

    void appendIfSet(DownloadDetailsPanel::Fields &fields, const QString &label, const QString &value)
    {
        if (!value.isEmpty() && (value != u"NA"))
            fields.append({label, value});
    }
}

void DownloadDetailsPanel::showMedia(const Download::MediaDownload *d, const QString &status)
{
    const QJsonObject info = d->info();
    const QLocale locale;

    const Fields transfer {
        {tr("Status"), status},
        {tr("Progress"), u"%1%"_s.arg(d->progress())},
        {tr("Downloaded"), sizeText(d->downloadedSize())},
        {tr("Size"), sizeText(d->totalSize())},
        {tr("Speed"), speedText(d->downloadSpeed())},
        {tr("ETA"), etaText(d->eta())}
    };

    // What was (or is being) downloaded.
    Fields format;
    appendIfSet(format, tr("Format"), info.value(u"format"_s).toString());
    appendIfSet(format, tr("Container"), info.value(u"ext"_s).toString());
    appendIfSet(format, tr("Resolution"), info.value(u"resolution"_s).toString());
    if (const double fps = info.value(u"fps"_s).toDouble(); fps > 0)
        appendIfSet(format, tr("Frame rate"), tr("%1 fps").arg(QString::number(fps, 'g', 4)));
    appendIfSet(format, tr("Video codec"), codecText(info.value(u"vcodec"_s).toString()));
    appendIfSet(format, tr("Audio codec"), codecText(info.value(u"acodec"_s).toString()));
    appendIfSet(format, tr("Bitrate"), bitrateText(info.value(u"tbr"_s).toDouble()));
    if (const double asr = info.value(u"asr"_s).toDouble(); asr > 0)
    {
        QString audio = tr("%1 Hz").arg(QString::number(asr, 'f', 0));
        if (const int channels = info.value(u"audio_channels"_s).toInt(); channels > 0)
            audio += u", "_s + tr("%n channel(s)", nullptr, channels);
        appendIfSet(format, tr("Audio"), audio);
    }
    appendIfSet(format, tr("Dynamic range"), info.value(u"dynamic_range"_s).toString());

    Fields details {
        {tr("Name"), d->name()},
        {tr("Site"), info.value(u"extractor_key"_s).toString(u"yt-dlp"_s)}
    };
    QString uploader = info.value(u"uploader"_s).toString();
    if (uploader.isEmpty())
        uploader = info.value(u"channel"_s).toString();
    appendIfSet(details, tr("Uploader"), uploader);
    if (const QDate date = QDate::fromString(info.value(u"upload_date"_s).toString(), u"yyyyMMdd"_s); date.isValid())
        appendIfSet(details, tr("Upload date"), locale.toString(date, QLocale::ShortFormat));
    if (const qint64 duration = info.value(u"duration"_s).toVariant().toLongLong(); duration > 0)
        appendIfSet(details, tr("Duration"), Utils::Misc::userFriendlyDuration(duration));
    if (const qint64 views = info.value(u"view_count"_s).toVariant().toLongLong(); views > 0)
        appendIfSet(details, tr("Views"), locale.toString(views));
    if (const qint64 likes = info.value(u"like_count"_s).toVariant().toLongLong(); likes > 0)
        appendIfSet(details, tr("Likes"), locale.toString(likes));
    details.append({tr("Link"), d->url()});
    details.append({tr("Save path"), d->savePath().toString()});
    appendIfSet(details, tr("File"), d->finalFile().toString());
    if ((d->state() == Download::DownloadState::Errored) && !d->errorMessage().isEmpty())
        details.append({tr("Error"), d->errorMessage()});

    showFields(transfer, details, format);
    setFormats(d->availableFormats(), d->requestedFormats());
    setContentFolder(d->contentPath());
}

void DownloadDetailsPanel::setFormats(const QJsonArray &available, const QJsonArray &requested)
{
    QStringList requestedIds;
    for (const QJsonValue &value : requested)
        requestedIds.append(value.toObject().value(u"format_id"_s).toString());

    // Rebuild only when the list changed (the panel refreshes on every progress tick).
    QStringList key;
    for (const QJsonValue &value : available)
        key.append(value.toObject().value(u"format_id"_s).toString());
    key.append(u"|"_s + requestedIds.join(u','));
    if (m_formatsTree->property("formatsKey").toStringList() == key)
        return;
    m_formatsTree->setProperty("formatsKey", key);

    m_formatsTree->clear();
    // Best formats last in yt-dlp's list: show them first.
    for (qsizetype i = available.size() - 1; i >= 0; --i)
    {
        const QJsonObject f = available.at(i).toObject();
        const QString id = f.value(u"format_id"_s).toString();
        const double fps = f.value(u"fps"_s).toDouble();
        const qint64 size = formatSize(f);
        auto *item = new QTreeWidgetItem(m_formatsTree, {
            id,
            f.value(u"ext"_s).toString(),
            f.value(u"resolution"_s).toString(),
            (fps > 0) ? QString::number(fps, 'g', 4) : QString(),
            codecText(f.value(u"vcodec"_s).toString()),
            codecText(f.value(u"acodec"_s).toString()),
            bitrateText(f.value(u"tbr"_s).toDouble()),
            (size > 0) ? Utils::Misc::friendlyUnit(size) : QString(),
            f.value(u"dynamic_range"_s).toString(),
            f.value(u"protocol"_s).toString(),
            f.value(u"format_note"_s).toString()});
        if (requestedIds.contains(id))
        {
            QFont font = item->font(0);
            font.setBold(true);
            for (int col = 0; col < m_formatsTree->columnCount(); ++col)
                item->setFont(col, font);
            item->setIcon(0, UIThemeManager::instance()->getIcon(u"checked-completed"_s, u"completed"_s));
            item->setToolTip(0, tr("Downloaded format"));
        }
    }
    for (int col = 0; col < m_formatsTree->columnCount(); ++col)
        m_formatsTree->resizeColumnToContents(col);
    m_formatsStack->setCurrentIndex(available.isEmpty() ? 1 : 0);
}

void DownloadDetailsPanel::showTorrent(const BitTorrent::Torrent *t, const QString &status)
{
    const Fields transfer {
        {tr("Status"), status},
        {tr("Progress"), u"%1%"_s.arg(static_cast<int>(t->progress() * 100))},
        {tr("Downloaded"), sizeText(t->totalDownload())},
        {tr("Size"), sizeText(t->totalSize())},
        {tr("Speed"), speedText(t->downloadPayloadRate())},
        {tr("ETA"), etaText((t->eta() < MAX_ETA) ? t->eta() : -1)}
    };
    const Fields info {
        {tr("Name"), t->name()},
        {tr("Type"), tr("Torrent")},
        {tr("Hash"), t->id().toString()},
        {tr("Save path"), t->savePath().toString()}
    };
    showFields(transfer, info);

    setFormats({}, {});

    Path folder = t->contentPath();
    if (!folder.isEmpty() && QFileInfo(folder.data()).isFile())
        folder = folder.parentPath();
    setContentFolder(folder);
}
