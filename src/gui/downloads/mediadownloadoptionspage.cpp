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

#include "mediadownloadoptionspage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "base/downloads/mediadownloadmanager.h"
#include "base/downloads/ytdlpengine.h"
#include "base/path.h"
#include "cookiecapturedialog.h"
#include "enginestatuswidget.h"
#include "mediaformatpresets.h"
#include "optionspagehelpers.h"

using namespace Qt::Literals::StringLiterals;

MediaDownloadOptionsPage::MediaDownloadOptionsPage(QWidget *parent)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);
    auto *manager = Download::MediaDownloadManager::instance();

    // --- Engine
    QFormLayout *engine = OptionsPageHelpers::addGroup(this, mainLayout, tr("Engine"));
    engine->addRow(tr("yt-dlp executable:"), OptionsPageHelpers::makePathPicker(m_enginePathEdit, this, false, tr("Select the yt-dlp executable")));
    m_enginePathEdit->setPlaceholderText(tr("Leave empty to use yt-dlp from PATH"));
    m_engineStatus = new EngineStatusWidget(manager->ytDlp()
        , u"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe"_s, u"yt-dlp.exe"_s
        , [this, manager](const Path &path)
    {
        // Applied right away so the status can check the new executable.
        Download::YtDlpOptions options = manager->ytDlp()->options();
        options.executable = path;
        manager->ytDlp()->setOptions(options);
        m_enginePathEdit->setText(path.toString());
    }, this);
    engine->addRow(tr("Status:"), m_engineStatus);
    engine->addRow(tr("FFmpeg location:"), OptionsPageHelpers::makePathPicker(m_ffmpegPathEdit, this, false, tr("Select the FFmpeg executable")));
    m_ffmpegPathEdit->setPlaceholderText(tr("Leave empty to use FFmpeg from PATH (needed to merge and convert)"));

    // --- Saving (shared)
    QFormLayout *saving = OptionsPageHelpers::addGroup(this, mainLayout, tr("Saving (yt-dlp and gallery-dl)"));
    m_useTorrentFolders = new QCheckBox(tr("Use the same folders as torrents"), this);
    saving->addRow(m_useTorrentFolders);
    saving->addRow(tr("Completed folder:"), OptionsPageHelpers::makePathPicker(m_downloadFolderEdit, this, true, tr("Select the completed-downloads folder")));
    saving->addRow(tr("Incomplete folder:"), OptionsPageHelpers::makePathPicker(m_tempFolderEdit, this, true, tr("Select the temporary (incomplete) folder")));
    m_filenameTemplateEdit = new QLineEdit(this);
    m_filenameTemplateEdit->setPlaceholderText(u"%(title)s [%(id)s]"_s);
    m_filenameTemplateEdit->setToolTip(tr("yt-dlp output template without extension. Each download gets its own folder with this name."));
    saving->addRow(tr("yt-dlp file name:"), m_filenameTemplateEdit);

    // --- Quality
    QFormLayout *quality = OptionsPageHelpers::addGroup(this, mainLayout, tr("Quality"));
    m_qualityCombo = new QComboBox(this);
    for (const MediaFormatPreset &preset : MediaFormatPreset::all())
        m_qualityCombo->addItem(preset.label());
    quality->addRow(tr("Video quality:"), m_qualityCombo);
    m_customFormatEdit = new QLineEdit(this);
    m_customFormatEdit->setPlaceholderText(u"bestvideo+bestaudio/best"_s);
    m_customFormatEdit->setToolTip(tr("Passed to yt-dlp's -f option."));
    quality->addRow(tr("Custom format:"), m_customFormatEdit);
    m_showAddDialog = new QCheckBox(tr("Show the formats and let me choose when adding a link"), this);
    quality->addRow(m_showAddDialog);
    m_mergeFormatCombo = new QComboBox(this);
    m_mergeFormatCombo->addItem(tr("Automatic"), QString());
    for (const QString &container : {u"mp4"_s, u"mkv"_s, u"webm"_s, u"mov"_s})
        m_mergeFormatCombo->addItem(container, container);
    quality->addRow(tr("Video container:"), m_mergeFormatCombo);
    m_extractAudio = new QCheckBox(tr("Extract audio only"), this);
    m_audioFormatCombo = new QComboBox(this);
    for (const QString &format : {u"mp3"_s, u"m4a"_s, u"opus"_s, u"flac"_s, u"wav"_s, u"best"_s})
        m_audioFormatCombo->addItem(format, format);
    auto *audioRow = new QWidget(this);
    auto *audioLayout = new QHBoxLayout(audioRow);
    audioLayout->setContentsMargins(0, 0, 0, 0);
    audioLayout->addWidget(m_extractAudio);
    audioLayout->addWidget(m_audioFormatCombo);
    audioLayout->addStretch();
    quality->addRow(tr("Audio:"), audioRow);

    // --- Subtitles and metadata
    QFormLayout *meta = OptionsPageHelpers::addGroup(this, mainLayout, tr("Subtitles and metadata"));
    m_writeSubs = new QCheckBox(tr("Download subtitles"), this);
    m_writeAutoSubs = new QCheckBox(tr("Include automatic subtitles"), this);
    m_embedSubs = new QCheckBox(tr("Embed subtitles in the video"), this);
    meta->addRow(m_writeSubs);
    meta->addRow(m_writeAutoSubs);
    meta->addRow(m_embedSubs);
    m_subLangsEdit = new QLineEdit(this);
    m_subLangsEdit->setPlaceholderText(u"en.*,es.*"_s);
    meta->addRow(tr("Subtitle languages:"), m_subLangsEdit);
    m_writeThumbnail = new QCheckBox(tr("Save thumbnail (used for the preview)"), this);
    m_embedThumbnail = new QCheckBox(tr("Embed thumbnail as cover art"), this);
    m_embedMetadata = new QCheckBox(tr("Embed metadata (title, uploader, date...)"), this);
    m_embedChapters = new QCheckBox(tr("Embed chapters"), this);
    m_sponsorBlock = new QCheckBox(tr("Remove sponsor segments (SponsorBlock)"), this);
    meta->addRow(m_writeThumbnail);
    meta->addRow(m_embedThumbnail);
    meta->addRow(m_embedMetadata);
    meta->addRow(m_embedChapters);
    meta->addRow(m_sponsorBlock);

    // --- Queue and network (shared)
    QFormLayout *network = OptionsPageHelpers::addGroup(this, mainLayout, tr("Queue and network (yt-dlp and gallery-dl)"));
    m_maxActiveSpin = new QSpinBox(this);
    m_maxActiveSpin->setRange(0, 50);
    m_maxActiveSpin->setSpecialValueText(tr("Unlimited"));
    m_maxActiveSpin->setToolTip(tr("yt-dlp and gallery-dl downloads together. Each engine also has its own limits."));
    network->addRow(tr("Maximum simultaneous downloads (all engines):"), m_maxActiveSpin);

    // --- yt-dlp queue
    QFormLayout *queue = OptionsPageHelpers::addGroup(this, mainLayout, tr("yt-dlp queue"));
    m_engineMaxSpin = new QSpinBox(this);
    m_engineMaxSpin->setRange(0, 50);
    m_engineMaxSpin->setSpecialValueText(tr("Only the global limit"));
    queue->addRow(tr("Maximum simultaneous yt-dlp downloads:"), m_engineMaxSpin);
    m_maxPerSiteSpin = new QSpinBox(this);
    m_maxPerSiteSpin->setRange(0, 50);
    m_maxPerSiteSpin->setSpecialValueText(tr("Unlimited"));
    m_maxPerSiteSpin->setToolTip(tr("Downloads from the same site (e.g. two albums of the same site) wait for each other beyond this number; other sites are not held up."));
    queue->addRow(tr("Maximum simultaneous yt-dlp downloads per site:"), m_maxPerSiteSpin);
    m_rateLimitSpin = new QSpinBox(this);
    m_rateLimitSpin->setRange(0, 10'000'000);
    m_rateLimitSpin->setSingleStep(100);
    m_rateLimitSpin->setSuffix(tr(" KiB/s"));
    m_rateLimitSpin->setSpecialValueText(tr("Unlimited"));
    network->addRow(tr("Download rate limit (per download):"), m_rateLimitSpin);
    m_fragmentsSpin = new QSpinBox(this);
    m_fragmentsSpin->setRange(1, 32);
    m_fragmentsSpin->setToolTip(tr("Number of fragments of a stream downloaded in parallel (DASH/HLS)."));
    network->addRow(tr("Concurrent fragments (yt-dlp):"), m_fragmentsSpin);
    m_watchClipboard = new QCheckBox(tr("Offer to download links copied to the clipboard"), this);
    network->addRow(m_watchClipboard);
    m_notifyOnCompletion = new QCheckBox(tr("Show a notification when a download completes or fails"), this);
    network->addRow(m_notifyOnCompletion);

    // --- Cookies (shared)
    QFormLayout *cookies = OptionsPageHelpers::addGroup(this, mainLayout, tr("Cookies (yt-dlp and gallery-dl)"));
    m_useCookiesFile = new QCheckBox(tr("Use saved cookies"), this);
    m_useCookiesFile->setToolTip(tr("Needed for age-restricted, members-only or private media."));
    cookies->addRow(m_useCookiesFile);
    m_cookiesStatus = new QLabel(this);
    m_cookiesStatus->setWordWrap(true);
    auto *cookiesButton = new QPushButton(tr("Capture or import..."), this);
    auto *cookiesRow = new QWidget(this);
    auto *cookiesRowLayout = new QHBoxLayout(cookiesRow);
    cookiesRowLayout->setContentsMargins(0, 0, 0, 0);
    cookiesRowLayout->addWidget(m_cookiesStatus, 1);
    cookiesRowLayout->addWidget(cookiesButton);
    cookies->addRow(tr("Saved cookies:"), cookiesRow);
    m_cookiesCombo = new QComboBox(this);
    m_cookiesCombo->addItem(tr("None"), QString());
    for (const QString &browser : {u"chrome"_s, u"edge"_s, u"firefox"_s, u"brave"_s, u"opera"_s, u"vivaldi"_s, u"chromium"_s, u"whale"_s})
        m_cookiesCombo->addItem(browser, browser);
    m_cookiesCombo->setToolTip(tr("Read the browser's cookies on every download (used when no saved cookies are in use)."));
    cookies->addRow(tr("Or read live from:"), m_cookiesCombo);
    connect(cookiesButton, &QPushButton::clicked, this, [this]
    {
        auto *dialog = new CookieCaptureDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &QDialog::finished, this, [this]
        {
            m_cookiesStatus->setText(CookieCaptureDialog::savedCookiesSummary());
            if (const auto *manager = Download::MediaDownloadManager::instance())
                m_useCookiesFile->setChecked(manager->options().useCookiesFile);
        });
        dialog->open();
    });

    // --- Advanced
    QFormLayout *advanced = OptionsPageHelpers::addGroup(this, mainLayout, tr("Advanced"));
    m_extraArgsEdit = new QLineEdit(this);
    m_extraArgsEdit->setPlaceholderText(u"--no-mtime --retries 20"_s);
    advanced->addRow(tr("Extra yt-dlp arguments:"), m_extraArgsEdit);

    mainLayout->addStretch();

    load();

    for (QWidget *widget : findChildren<QWidget *>())
        watch(widget);
}

void MediaDownloadOptionsPage::watch(QWidget *widget)
{
    if (auto *edit = qobject_cast<QLineEdit *>(widget))
        connect(edit, &QLineEdit::textChanged, this, &MediaDownloadOptionsPage::settingsChanged);
    else if (auto *check = qobject_cast<QCheckBox *>(widget))
        connect(check, &QCheckBox::toggled, this, [this] { updateEnabledState(); emit settingsChanged(); });
    else if (auto *combo = qobject_cast<QComboBox *>(widget))
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { updateEnabledState(); emit settingsChanged(); });
    else if (auto *spin = qobject_cast<QSpinBox *>(widget))
        connect(spin, &QSpinBox::valueChanged, this, &MediaDownloadOptionsPage::settingsChanged);
}

void MediaDownloadOptionsPage::updateEnabledState()
{
    const bool useTorrent = m_useTorrentFolders->isChecked();
    m_downloadFolderEdit->parentWidget()->setEnabled(!useTorrent);
    m_tempFolderEdit->parentWidget()->setEnabled(!useTorrent);

    m_customFormatEdit->setEnabled(m_qualityCombo->currentIndex() == MediaFormatPreset::customIndex());

    const bool audioOnly = m_extractAudio->isChecked();
    m_audioFormatCombo->setEnabled(audioOnly);
    m_mergeFormatCombo->setEnabled(!audioOnly);

    m_subLangsEdit->setEnabled(m_writeSubs->isChecked() || m_writeAutoSubs->isChecked() || m_embedSubs->isChecked());
}

void MediaDownloadOptionsPage::load()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    const Path downloadOverride = manager->downloadFolderOverride();
    const Path tempOverride = manager->tempFolderOverride();
    m_useTorrentFolders->setChecked(downloadOverride.isEmpty() && tempOverride.isEmpty());
    m_downloadFolderEdit->setText(downloadOverride.toString());
    m_tempFolderEdit->setText(tempOverride.toString());

    const Download::YtDlpOptions y = manager->ytDlp()->options();
    m_enginePathEdit->setText(y.executable.toString());
    m_ffmpegPathEdit->setText(y.ffmpegPath.toString());
    m_filenameTemplateEdit->setText(y.filenameTemplate);
    const int preset = MediaFormatPreset::indexOf(y.defaultFormat);
    m_qualityCombo->setCurrentIndex(preset);
    m_customFormatEdit->setText((preset == MediaFormatPreset::customIndex()) ? y.defaultFormat : QString());
    m_mergeFormatCombo->setCurrentIndex(std::max(0, m_mergeFormatCombo->findData(y.mergeFormat)));
    m_extractAudio->setChecked(y.extractAudio);
    m_audioFormatCombo->setCurrentIndex(std::max(0, m_audioFormatCombo->findData(y.audioFormat)));
    m_writeSubs->setChecked(y.writeSubs);
    m_writeAutoSubs->setChecked(y.writeAutoSubs);
    m_subLangsEdit->setText(y.subLangs);
    m_embedSubs->setChecked(y.embedSubs);
    m_writeThumbnail->setChecked(y.writeThumbnail);
    m_embedThumbnail->setChecked(y.embedThumbnail);
    m_embedMetadata->setChecked(y.embedMetadata);
    m_embedChapters->setChecked(y.embedChapters);
    m_sponsorBlock->setChecked(y.sponsorBlock);
    m_fragmentsSpin->setValue(y.concurrentFragments);
    m_engineMaxSpin->setValue(y.maxActiveDownloads);
    m_maxPerSiteSpin->setValue(y.maxActivePerSite);
    m_extraArgsEdit->setText(y.extraArguments);

    const Download::MediaDownloadOptions o = manager->options();
    m_showAddDialog->setChecked(o.showAddDialog);
    m_maxActiveSpin->setValue(o.maxActiveDownloads);

    m_rateLimitSpin->setValue(o.rateLimitKiB);
    m_watchClipboard->setChecked(o.watchClipboard);
    m_notifyOnCompletion->setChecked(o.notifyOnCompletion);
    m_useCookiesFile->setChecked(o.useCookiesFile);
    m_cookiesCombo->setCurrentIndex(std::max(0, m_cookiesCombo->findData(o.cookiesFromBrowser)));
    m_cookiesStatus->setText(CookieCaptureDialog::savedCookiesSummary());

    updateEnabledState();
}

void MediaDownloadOptionsPage::save() const
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    if (m_useTorrentFolders->isChecked())
    {
        manager->setDownloadFolderOverride({});
        manager->setTempFolderOverride({});
    }
    else
    {
        manager->setDownloadFolderOverride(Path(m_downloadFolderEdit->text().trimmed()));
        manager->setTempFolderOverride(Path(m_tempFolderEdit->text().trimmed()));
    }

    Download::YtDlpOptions y = manager->ytDlp()->options();
    y.executable = Path(m_enginePathEdit->text().trimmed());
    y.ffmpegPath = Path(m_ffmpegPathEdit->text().trimmed());
    y.filenameTemplate = m_filenameTemplateEdit->text().trimmed();
    const int preset = m_qualityCombo->currentIndex();
    y.defaultFormat = (preset == MediaFormatPreset::customIndex())
        ? m_customFormatEdit->text().trimmed() : MediaFormatPreset::all().value(preset).format;
    y.mergeFormat = m_mergeFormatCombo->currentData().toString();
    y.extractAudio = m_extractAudio->isChecked();
    y.audioFormat = m_audioFormatCombo->currentData().toString();
    y.writeSubs = m_writeSubs->isChecked();
    y.writeAutoSubs = m_writeAutoSubs->isChecked();
    y.subLangs = m_subLangsEdit->text().trimmed();
    y.embedSubs = m_embedSubs->isChecked();
    y.writeThumbnail = m_writeThumbnail->isChecked();
    y.embedThumbnail = m_embedThumbnail->isChecked();
    y.embedMetadata = m_embedMetadata->isChecked();
    y.embedChapters = m_embedChapters->isChecked();
    y.sponsorBlock = m_sponsorBlock->isChecked();
    y.concurrentFragments = m_fragmentsSpin->value();
    y.maxActiveDownloads = m_engineMaxSpin->value();
    y.maxActivePerSite = m_maxPerSiteSpin->value();
    y.extraArguments = m_extraArgsEdit->text().trimmed();
    manager->ytDlp()->setOptions(y);

    Download::MediaDownloadOptions o = manager->options();
    o.showAddDialog = m_showAddDialog->isChecked();
    o.maxActiveDownloads = m_maxActiveSpin->value();

    o.rateLimitKiB = m_rateLimitSpin->value();
    o.watchClipboard = m_watchClipboard->isChecked();
    o.notifyOnCompletion = m_notifyOnCompletion->isChecked();
    o.useCookiesFile = m_useCookiesFile->isChecked();
    o.cookiesFromBrowser = m_cookiesCombo->currentData().toString();
    manager->setOptions(o);

    m_engineStatus->refresh();
}
