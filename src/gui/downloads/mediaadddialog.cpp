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

#include "mediaadddialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "base/downloads/gallerydlengine.h"
#include "base/downloads/mediadownloadmanager.h"
#include "base/downloads/mediaprobe.h"
#include "base/downloads/ytdlpengine.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/utils/fs.h"
#include "cookiecapturedialog.h"
#include "downloadtext.h"
#include "formatstree.h"
#include "mediaformatpresets.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    bool hasVideo(const QJsonObject &format)
    {
        return !DownloadText::codec(format.value(u"vcodec"_s).toString()).isEmpty();
    }

    bool hasAudio(const QJsonObject &format)
    {
        return !DownloadText::codec(format.value(u"acodec"_s).toString()).isEmpty();
    }
}

MediaAddDialog::MediaAddDialog(const QString &url, const Download::EngineType engine, QWidget *parent)
    : QDialog(parent)
    , m_url {url}
    , m_probe {new Download::MediaProbe(this)}
{
    setWindowTitle(tr("Add media download"));
    resize(900, 640);

    auto *mainLayout = new QVBoxLayout(this);

    // Header: thumbnail + title + metadata
    auto *header = new QHBoxLayout;
    m_thumbnail = new QLabel(this);
    m_thumbnail->setFixedSize(192, 108);
    m_thumbnail->setAlignment(Qt::AlignCenter);
    m_thumbnail->setObjectName(u"mediaThumbnail"_s);
    header->addWidget(m_thumbnail);
    auto *titles = new QVBoxLayout;
    m_titleLabel = new QLabel(url, this);
    m_titleLabel->setWordWrap(true);
    QFont titleFont = m_titleLabel->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.25);
    titleFont.setBold(true);
    m_titleLabel->setFont(titleFont);
    m_titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_metaLabel = new QLabel(this);
    m_metaLabel->setWordWrap(true);
    m_metaLabel->setEnabled(false);
    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    m_busy = new QProgressBar(this);
    m_busy->setRange(0, 0);
    titles->addWidget(m_titleLabel);
    titles->addWidget(m_metaLabel);
    titles->addStretch();
    titles->addWidget(m_statusLabel);
    titles->addWidget(m_busy);
    header->addLayout(titles, 1);
    mainLayout->addLayout(header);

    // Engine, quality and actions to re-read the link (e.g. after adding cookies).
    auto *form = new QFormLayout;
    m_engineCombo = new QComboBox(this);
    m_engineCombo->addItem(u"yt-dlp"_s, static_cast<int>(Download::EngineType::YtDlp));
    m_engineCombo->addItem(u"gallery-dl"_s, static_cast<int>(Download::EngineType::GalleryDl));
    m_engineCombo->setCurrentIndex(m_engineCombo->findData(static_cast<int>(engine)));
    m_engineCombo->setToolTip(tr("yt-dlp for videos and audio, gallery-dl for image galleries"));
    form->addRow(tr("Engine:"), m_engineCombo);

    auto *qualityRow = new QWidget(this);
    auto *qualityLayout = new QHBoxLayout(qualityRow);
    qualityLayout->setContentsMargins(0, 0, 0, 0);
    m_qualityCombo = new QComboBox(this);
    for (const MediaFormatPreset &preset : MediaFormatPreset::all())
        m_qualityCombo->addItem(preset.label());
    m_qualityCombo->setItemText(MediaFormatPreset::customIndex(), tr("Formats selected below"));
    qualityLayout->addWidget(m_qualityCombo, 1);
    m_checkAllButton = new QPushButton(tr("Check all"), this);
    m_reloadButton = new QPushButton(tr("Reload"), this);
    m_reloadButton->setToolTip(tr("Ask the site again, e.g. after capturing cookies"));
    auto *cookiesButton = new QPushButton(tr("Cookies..."), this);
    cookiesButton->setToolTip(tr("Capture or import cookies, then reload"));
    qualityLayout->addWidget(m_checkAllButton);
    qualityLayout->addWidget(m_reloadButton);
    qualityLayout->addWidget(cookiesButton);
    form->addRow(tr("Quality:"), qualityRow);
    mainLayout->addLayout(form);

    m_formatsTree = new FormatsTree(this);
    m_formatsTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    mainLayout->addWidget(m_formatsTree, 1);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setWordWrap(true);
    mainLayout->addWidget(m_summaryLabel);

    // Destination
    auto *saveRow = new QHBoxLayout;
    saveRow->addWidget(new QLabel(tr("Save to:"), this));
    m_savePathEdit = new QLineEdit(this);
    auto *browse = new QPushButton(tr("Browse..."), this);
    saveRow->addWidget(m_savePathEdit, 1);
    saveRow->addWidget(browse);
    mainLayout->addLayout(saveRow);
    m_subfolderCheck = new QCheckBox(tr("Put the playlist in its own folder"), this);
    m_subfolderCheck->setChecked(true);
    mainLayout->addWidget(m_subfolderCheck);

    auto *bottom = new QHBoxLayout;
    m_dontShowAgain = new QCheckBox(tr("Don't show this again (can be changed in Options > yt-dlp)"), this);
    bottom->addWidget(m_dontShowAgain);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Download"));
    bottom->addWidget(buttons);
    mainLayout->addLayout(bottom);

    if (const auto *manager = Download::MediaDownloadManager::instance())
    {
        m_savePathEdit->setText(manager->resolvedDownloadFolder().toString());
        const int preset = MediaFormatPreset::indexOf(manager->ytDlp()->options().defaultFormat);
        m_qualityCombo->setCurrentIndex(preset);
    }

    connect(buttons, &QDialogButtonBox::accepted, this, &MediaAddDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(browse, &QPushButton::clicked, this, [this]
    {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose save path"), m_savePathEdit->text());
        if (!dir.isEmpty())
            m_savePathEdit->setText(dir);
    });
    connect(m_engineCombo, &QComboBox::currentIndexChanged, this, &MediaAddDialog::startProbe);
    connect(m_reloadButton, &QPushButton::clicked, this, &MediaAddDialog::startProbe);
    connect(cookiesButton, &QPushButton::clicked, this, [this]
    {
        auto *dialog = new CookieCaptureDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        // New cookies may unlock more formats (or the media itself).
        connect(dialog, &QDialog::finished, this, &MediaAddDialog::startProbe);
        dialog->open();
    });
    connect(m_checkAllButton, &QPushButton::clicked, this, [this]
    {
        const bool allChecked = (m_formatsTree->checkedIndexes().size() == m_formatsTree->topLevelItemCount());
        m_formatsTree->setAllChecked(!allChecked);
        updateSummary();
    });
    connect(m_qualityCombo, &QComboBox::currentIndexChanged, this, [this](const int index)
    {
        if ((index != MediaFormatPreset::customIndex()) && !m_updatingSelection && (m_formatsTree->mode() == FormatsTree::Mode::Formats))
        {
            m_updatingSelection = true;
            m_formatsTree->clearSelection();
            m_updatingSelection = false;
        }
        updateSummary();
    });
    connect(m_formatsTree, &QTreeWidget::itemSelectionChanged, this, &MediaAddDialog::onFormatSelectionChanged);
    connect(m_formatsTree, &QTreeWidget::itemChanged, this, &MediaAddDialog::updateSummary);
    connect(m_probe, &Download::MediaProbe::finished, this, &MediaAddDialog::onProbeFinished);

    startProbe();
}

Download::EngineType MediaAddDialog::currentEngine() const
{
    return static_cast<Download::EngineType>(m_engineCombo->currentData().toInt());
}

void MediaAddDialog::startProbe()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    m_result = {};
    m_formatsTree->clearContents();
    m_statusLabel->setText(tr("Fetching information from the link..."));
    m_busy->show();
    m_reloadButton->setEnabled(false);
    updateControls();
    m_probe->start(manager->engine(currentEngine()), m_url);
}

void MediaAddDialog::onProbeFinished(const Download::ProbeResult &result)
{
    m_busy->hide();
    m_reloadButton->setEnabled(true);
    m_result = result;

    if (!result.ok)
    {
        m_statusLabel->setText(tr("Could not read the link: %1\nYou can still try to download it.").arg(result.error));
        updateControls();
        return;
    }

    m_titleLabel->setText(result.title.isEmpty() ? m_url : result.title);
    QStringList meta;
    QString uploader = result.info.value(u"uploader"_s).toString();
    if (uploader.isEmpty())
        uploader = result.info.value(u"channel"_s).toString();
    if (!uploader.isEmpty())
        meta << uploader;
    if (const QString duration = DownloadText::duration(result.info.value(u"duration"_s).toVariant().toLongLong()); !duration.isEmpty())
        meta << duration;
    if (const QString site = result.info.value(u"extractor_key"_s).toString(); !site.isEmpty())
        meta << site;
    m_metaLabel->setText(meta.join(u"  ·  "_s));

    if (result.isPlaylist)
    {
        m_statusLabel->setText(tr("Playlist with %n video(s). Uncheck the ones you don't want.", nullptr, result.fileCount));
        m_formatsTree->setEntries(FormatsTree::Mode::PlaylistEntries, result.entries);
    }
    else if (currentEngine() == Download::EngineType::GalleryDl)
    {
        m_statusLabel->setText(tr("%n file(s) found. Uncheck the ones you don't want.", nullptr, result.fileCount));
        m_formatsTree->setEntries(FormatsTree::Mode::GalleryFiles, result.entries);
    }
    else
    {
        m_statusLabel->setText(tr("%n format(s) available.", nullptr, static_cast<int>(result.formats.size())));
        m_formatsTree->setFormats(result.formats);
    }

    updateControls();
    loadThumbnail(result.thumbnailUrl);
}

void MediaAddDialog::loadThumbnail(const QString &url)
{
    m_thumbnail->clear();
    if (url.isEmpty())
        return;

    Net::DownloadManager::instance()->download(Net::DownloadRequest(url).limit(10 * 1024 * 1024)
        , Preferences::instance()->useProxyForGeneralPurposes(), this, [this](const Net::DownloadResult &result)
    {
        if (result.status != Net::DownloadStatus::Success)
            return;
        QPixmap pixmap;
        if (pixmap.loadFromData(result.data))
            m_thumbnail->setPixmap(pixmap.scaled(m_thumbnail->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    });
}

void MediaAddDialog::updateControls()
{
    const bool formatsMode = (m_formatsTree->mode() == FormatsTree::Mode::Formats);
    const bool gallery = (currentEngine() == Download::EngineType::GalleryDl);
    const bool hasEntries = m_result.ok && !formatsMode;

    m_qualityCombo->setEnabled(!gallery);
    m_checkAllButton->setVisible(hasEntries);
    m_subfolderCheck->setVisible(m_result.isPlaylist);
    m_formatsTree->setSelectionMode(formatsMode ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    updateSummary();
}

void MediaAddDialog::onFormatSelectionChanged()
{
    if (m_updatingSelection || (m_formatsTree->mode() != FormatsTree::Mode::Formats))
        return;

    m_updatingSelection = true;
    if (!m_formatsTree->selectedRows().isEmpty())
        m_qualityCombo->setCurrentIndex(MediaFormatPreset::customIndex());
    m_updatingSelection = false;
    updateSummary();
}

// The first selected video format plus the first audio-only one ("137+140"),
// a single format, or the preset's selector.
QString MediaAddDialog::selectedFormat() const
{
    const int preset = m_qualityCombo->currentIndex();
    if (preset != MediaFormatPreset::customIndex())
    {
        // "Best available" is explicit here, so a different default from the options does not apply.
        const QString format = MediaFormatPreset::all().value(preset).format;
        return format.isEmpty() ? u"bv*+ba/b"_s : format;
    }

    QString video;
    QString audio;
    for (const int index : m_formatsTree->selectedRows())
    {
        const QJsonObject format = m_result.formats.at(index).toObject();
        const QString id = format.value(u"format_id"_s).toString();
        if (hasVideo(format))
        {
            if (video.isEmpty())
                video = id;
        }
        else if (hasAudio(format) && audio.isEmpty())
        {
            audio = id;
        }
    }
    if (!video.isEmpty() && !audio.isEmpty())
        return video + u'+' + audio;
    if (!video.isEmpty() || !audio.isEmpty())
        return video.isEmpty() ? audio : video;

    // "Custom" with nothing picked: the custom default from the options.
    const auto *manager = Download::MediaDownloadManager::instance();
    return manager ? manager->ytDlp()->options().defaultFormat : QString();
}

QString MediaAddDialog::selectedRange() const
{
    const QList<int> checked = m_formatsTree->checkedIndexes();
    if (checked.size() == m_formatsTree->topLevelItemCount())
        return {};

    // Compress consecutive indexes into "a-b" ranges (gallery-dl is 1-based).
    QStringList parts;
    for (qsizetype i = 0; i < checked.size(); ++i)
    {
        const int start = checked.at(i);
        int end = start;
        while (((i + 1) < checked.size()) && (checked.at(i + 1) == (end + 1)))
            end = checked.at(++i);
        parts.append((start == end) ? QString::number(start + 1) : u"%1-%2"_s.arg(start + 1).arg(end + 1));
    }
    return parts.join(u',');
}

void MediaAddDialog::updateSummary()
{
    switch (m_formatsTree->mode())
    {
    case FormatsTree::Mode::PlaylistEntries:
    case FormatsTree::Mode::GalleryFiles:
        if (m_result.ok)
        {
            m_summaryLabel->setText(tr("%1 of %2 selected.").arg(m_formatsTree->checkedIndexes().size())
                .arg(m_formatsTree->topLevelItemCount()));
            return;
        }
        break;
    case FormatsTree::Mode::Formats:
        break;
    }

    if (currentEngine() == Download::EngineType::GalleryDl)
    {
        m_summaryLabel->setText(tr("gallery-dl will download every file of the link."));
        return;
    }
    if (m_qualityCombo->currentIndex() != MediaFormatPreset::customIndex())
    {
        m_summaryLabel->setText(tr("yt-dlp will pick the best formats for \"%1\".").arg(m_qualityCombo->currentText()));
        return;
    }

    const QString format = selectedFormat();
    if (format.isEmpty())
    {
        m_summaryLabel->setText(tr("Select a format in the list."));
        return;
    }

    qint64 total = 0;
    bool known = true;
    for (const QString &id : format.split(u'+'))
    {
        for (const QJsonValue &value : std::as_const(m_result.formats))
        {
            const QJsonObject f = value.toObject();
            if (f.value(u"format_id"_s).toString() != id)
                continue;
            if (const qint64 size = DownloadText::formatSize(f); size > 0)
                total += size;
            else
                known = false;
        }
    }
    m_summaryLabel->setText((known && (total > 0))
        ? tr("Download format %1 (about %2).").arg(format, DownloadText::size(total))
        : tr("Download format %1.").arg(format));
}

void MediaAddDialog::accept()
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
    {
        QDialog::accept();
        return;
    }

    if (m_dontShowAgain->isChecked())
    {
        Download::MediaDownloadOptions options = manager->options();
        options.showAddDialog = false;
        manager->setOptions(options);
    }

    Download::AddDownloadParams params;
    params.url = m_url;
    params.engine = currentEngine();
    params.savePath = Path(m_savePathEdit->text().trimmed());
    params.info = m_result.info;

    if (m_result.isPlaylist)
    {
        // One download per checked entry, optionally in a folder named after the playlist.
        if (m_subfolderCheck->isChecked() && !m_result.title.isEmpty())
            params.savePath = params.savePath / Path(Utils::Fs::toValidFileName(m_result.title));
        params.selection = selectedFormat();
        int skipped = 0;
        for (const int index : m_formatsTree->checkedIndexes())
        {
            const QJsonObject entry = m_result.entries.at(index).toObject();
            Download::AddDownloadParams entryParams = params;
            entryParams.url = entry.value(u"url"_s).toString();
            entryParams.info = {{u"title"_s, entry.value(u"title"_s).toString()}};
            if (entryParams.url.isEmpty())
                continue;
            if (manager->findDownload(entryParams.url))
            {
                ++skipped;
                continue;
            }
            manager->addDownload(entryParams);
        }
        if (skipped > 0)
        {
            QMessageBox::information(parentWidget(), tr("Add media download")
                , tr("%n video(s) of the playlist were already in the list and were not added again.", nullptr, skipped));
        }
        QDialog::accept();
        return;
    }

    if (params.engine == Download::EngineType::GalleryDl)
    {
        params.selection = selectedRange();
        if (m_result.ok)
        {
            const int count = params.selection.isEmpty() ? m_result.fileCount : static_cast<int>(m_formatsTree->checkedIndexes().size());
            params.info.insert(u"fileCount"_s, count);
        }
    }
    else
    {
        params.selection = selectedFormat();
        params.formats = m_result.formats;
    }
    manager->addDownload(params);
    QDialog::accept();
}
