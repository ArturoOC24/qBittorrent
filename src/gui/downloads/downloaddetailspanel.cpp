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

#include "downloaddetailspanel.h"

#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStackedLayout>
#include <QTabWidget>
#include <QTreeView>
#include <QVBoxLayout>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/torrent.h"
#include "base/downloads/mediadownload.h"
#include "downloadtext.h"
#include "formatstree.h"
#include "gui/utils.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    const QString UNKNOWN = u"-"_s;

    bool isImageFile(const QString &path)
    {
        static const QStringList suffixes {u"jpg"_s, u"jpeg"_s, u"png"_s, u"webp"_s, u"gif"_s, u"bmp"_s};
        return suffixes.contains(QFileInfo(path).suffix().toLower());
    }

    void appendIfSet(DownloadDetailsPanel::Fields &fields, const QString &label, const QString &value)
    {
        if (!value.isEmpty() && (value != u"NA"))
            fields.append({label, value});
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

    // General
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

    // Formats: every format the site offers (or the files of a gallery).
    auto *formatsPage = new QWidget(tabs);
    m_formatsStack = new QStackedLayout(formatsPage);
    m_formatsTree = new FormatsTree(formatsPage);
    auto *noFormats = new QLabel(tr("Format information appears once the download starts."), formatsPage);
    noFormats->setAlignment(Qt::AlignCenter);
    noFormats->setEnabled(false);
    m_formatsStack->addWidget(m_formatsTree);
    m_formatsStack->addWidget(noFormats);
    tabs->addTab(formatsPage, tr("Formats"));

    // Files: the download's folder, like the torrent Content tab.
    auto *filesPage = new QWidget(tabs);
    m_filesStack = new QStackedLayout(filesPage);
    m_filesModel = new QFileSystemModel(this);
    m_filesModel->setNameFilterDisables(false);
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
        const QFileInfo info {m_filesModel->filePath(index)};
        m_previewFile = info.isFile() ? info.absoluteFilePath() : QString();
        updatePreview();
    });

    // Preview: thumbnail (or the file itself) with shortcuts to open it.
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
    connect(m_openButton, &QPushButton::clicked, this, [this]
    {
        if (!m_previewFile.isEmpty())
            Utils::Gui::openPath(Path(m_previewFile));
    });
    connect(m_openFolderButton, &QPushButton::clicked, this, [this]
    {
        if (!m_folder.isEmpty())
            Utils::Gui::openPath(m_folder);
    });

    // Log: the engine's recent output, useful to understand failures.
    m_log = new QPlainTextEdit(tabs);
    m_log->setReadOnly(true);
    m_log->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_log->setFrameShape(QFrame::NoFrame);
    tabs->addTab(m_log, tr("Log"));

    clear();
}

void DownloadDetailsPanel::clear()
{
    m_stack->setCurrentWidget(m_placeholder);
    m_formatsTree->clearContents();
    m_formatsStack->setCurrentIndex(1);
    setContent({});
    setLog({});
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
            auto *caption = new QLabel(fields.at(i).first + u':', section.box);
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

void DownloadDetailsPanel::setContent(const Path &folder, const QString &onlyFile, const Path &finalFile)
{
    const QString key = folder.data() + u'|' + onlyFile + u'|' + finalFile.data();
    const bool exists = !folder.isEmpty() && QDir(folder.data()).exists();
    if (key != m_contentKey)
    {
        // Only rescan (and re-root the file model) when the content changed,
        // not on every progress update.
        m_contentKey = key;
        m_folder = folder;
        m_onlyFile = onlyFile;
        m_previewFile.clear();
        if (exists)
        {
            m_filesModel->setNameFilters(onlyFile.isEmpty() ? QStringList() : QStringList {onlyFile});
            m_filesModel->setRootPath(folder.data());
            m_filesView->setRootIndex(m_filesModel->index(folder.data()));
        }
        updatePreview();
    }
    m_filesStack->setCurrentIndex(exists ? 0 : 1);
}

void DownloadDetailsPanel::updatePreview()
{
    QString file = m_previewFile;
    QString image;
    if (!m_folder.isEmpty() && QDir(m_folder.data()).exists())
    {
        if (!m_onlyFile.isEmpty())
        {
            if (file.isEmpty())
                file = (m_folder / Path(m_onlyFile)).data();
        }
        else if (file.isEmpty())
        {
            // Largest non-image file; the first image (thumbnail) for the picture.
            QString largest;
            qint64 largestSize = -1;
            QDirIterator it {m_folder.data(), QDir::Files, QDirIterator::Subdirectories};
            while (it.hasNext())
            {
                const QFileInfo info {it.next()};
                if (isImageFile(info.filePath()))
                {
                    if (image.isEmpty())
                        image = info.filePath();
                }
                else if (info.size() > largestSize)
                {
                    largest = info.filePath();
                    largestSize = info.size();
                }
            }
            file = largest.isEmpty() ? image : largest;
        }
        if (isImageFile(file))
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

void DownloadDetailsPanel::setLog(const QStringList &lines)
{
    if (lines.size() == m_logLines)
        return;
    m_logLines = static_cast<int>(lines.size());
    const bool atBottom = m_log->verticalScrollBar()->value() >= (m_log->verticalScrollBar()->maximum() - 4);
    m_log->setPlainText(lines.join(u'\n'));
    if (atBottom)
        m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}

void DownloadDetailsPanel::showMedia(const Download::MediaDownload *d)
{
    const QJsonObject info = d->info();
    const QLocale locale;

    QString status = DownloadText::state(d->state());
    if ((d->state() == Download::DownloadState::Errored) && !d->errorMessage().isEmpty())
        status += u": "_s + d->errorMessage();

    Fields transfer {
        {tr("Status"), status},
        {tr("Progress"), u"%1%"_s.arg(d->progress())},
        {tr("Downloaded"), DownloadText::size(d->downloadedSize(), UNKNOWN)},
        {tr("Size"), DownloadText::size(d->totalSize(), UNKNOWN)},
        {tr("Speed"), DownloadText::speed(d->downloadSpeed(), UNKNOWN)},
        {tr("ETA"), DownloadText::eta(d->eta(), UNKNOWN)}
    };
    if (d->fileCount() > 0)
        transfer.append({tr("Files"), u"%1/%2"_s.arg(d->filesDone()).arg(d->fileCount())});
    if (d->failedFiles() > 0)
        transfer.append({tr("Failed files"), QString::number(d->failedFiles())});

    // What was (or is being) downloaded.
    Fields format;
    appendIfSet(format, tr("Format"), info.value(u"format"_s).toString());
    appendIfSet(format, tr("Container"), info.value(u"ext"_s).toString());
    appendIfSet(format, tr("Resolution"), info.value(u"resolution"_s).toString());
    if (const QString fps = DownloadText::frameRate(info.value(u"fps"_s).toDouble()); !fps.isEmpty())
        format.append({tr("Frame rate"), tr("%1 fps").arg(fps)});
    appendIfSet(format, tr("Video codec"), DownloadText::codec(info.value(u"vcodec"_s).toString()));
    appendIfSet(format, tr("Audio codec"), DownloadText::codec(info.value(u"acodec"_s).toString()));
    appendIfSet(format, tr("Bitrate"), DownloadText::bitrate(info.value(u"tbr"_s).toDouble()));
    if (const double asr = info.value(u"asr"_s).toDouble(); asr > 0)
    {
        QString audio = tr("%1 Hz").arg(QString::number(asr, 'f', 0));
        if (const int channels = info.value(u"audio_channels"_s).toInt(); channels > 0)
            audio += u", "_s + tr("%n channel(s)", nullptr, channels);
        format.append({tr("Audio"), audio});
    }
    appendIfSet(format, tr("Dynamic range"), info.value(u"dynamic_range"_s).toString());

    Fields details {
        {tr("Name"), d->name()},
        {tr("Site"), info.value(u"extractor_key"_s).toString(d->engineName())},
        {tr("Engine"), d->engineName()}
    };
    appendIfSet(details, tr("Uploader"), d->uploader());
    if (const QDate date = QDate::fromString(info.value(u"upload_date"_s).toString(), u"yyyyMMdd"_s); date.isValid())
        details.append({tr("Upload date"), locale.toString(date, QLocale::ShortFormat)});
    appendIfSet(details, tr("Duration"), DownloadText::duration(info.value(u"duration"_s).toVariant().toLongLong()));
    if (const qint64 views = info.value(u"view_count"_s).toVariant().toLongLong(); views > 0)
        details.append({tr("Views"), locale.toString(views)});
    if (const qint64 likes = info.value(u"like_count"_s).toVariant().toLongLong(); likes > 0)
        details.append({tr("Likes"), locale.toString(likes)});
    details.append({tr("Link"), d->url()});
    details.append({tr("Save path"), d->savePath().toString()});
    appendIfSet(details, tr("File"), d->finalFile().toString());

    showFields(transfer, details, format);

    QStringList markedIds;
    for (const QJsonValue &value : d->requestedFormats())
        markedIds.append(value.toObject().value(u"format_id"_s).toString());
    if (!d->availableFormats().isEmpty())
    {
        m_formatsTree->setFormats(d->availableFormats(), markedIds);
        m_formatsStack->setCurrentIndex(0);
    }
    else
    {
        m_formatsTree->clearContents();
        m_formatsStack->setCurrentIndex(1);
    }

    setContent(d->contentPath(), {}, d->finalFile());
    setLog(d->log());
}

void DownloadDetailsPanel::showTorrent(const BitTorrent::Torrent *t)
{
    const Fields transfer {
        {tr("Status"), DownloadText::state(DownloadText::torrentState(t))},
        {tr("Progress"), u"%1%"_s.arg(static_cast<int>(t->progress() * 100))},
        {tr("Downloaded"), DownloadText::size(t->totalDownload(), UNKNOWN)},
        {tr("Size"), DownloadText::size(t->totalSize(), UNKNOWN)},
        {tr("Speed"), DownloadText::speed(t->downloadPayloadRate(), UNKNOWN)},
        {tr("ETA"), DownloadText::eta(t->eta(), UNKNOWN)}
    };
    const Fields info {
        {tr("Name"), t->name()},
        {tr("Type"), tr("Torrent")},
        {tr("Hash"), t->id().toString()},
        {tr("Save path"), t->savePath().toString()}
    };
    showFields(transfer, info);
    m_formatsTree->clearContents();
    m_formatsStack->setCurrentIndex(1);
    setLog({});

    // A single-file torrent's content is a file: show just that file, not the
    // whole save folder.
    const Path content = t->contentPath();
    if (!content.isEmpty() && QFileInfo(content.data()).isFile())
        setContent(content.parentPath(), content.filename());
    else
        setContent(content);
}
