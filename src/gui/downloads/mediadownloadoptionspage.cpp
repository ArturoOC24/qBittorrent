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
#include "base/path.h"
#include "cookiecapturedialog.h"
#include "mediaformatpresets.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    // A line edit with a "Browse..." button that picks a file or a directory.
    QWidget *makePathPicker(QLineEdit *&edit, QWidget *parent, const bool pickDirectory, const QString &caption)
    {
        auto *container = new QWidget(parent);
        auto *layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        edit = new QLineEdit(container);
        auto *browse = new QPushButton(QObject::tr("Browse..."), container);
        layout->addWidget(edit);
        layout->addWidget(browse);
        QObject::connect(browse, &QPushButton::clicked, container, [edit, parent, pickDirectory, caption]
        {
            const QString picked = pickDirectory
                ? QFileDialog::getExistingDirectory(parent, caption, edit->text())
                : QFileDialog::getOpenFileName(parent, caption, edit->text());
            if (!picked.isEmpty())
                edit->setText(picked);
        });
        return container;
    }
}

MediaDownloadOptionsPage::MediaDownloadOptionsPage(QWidget *parent)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);

    const auto addGroup = [this, mainLayout](const QString &title) -> QFormLayout *
    {
        auto *box = new QGroupBox(title, this);
        auto *form = new QFormLayout(box);
        mainLayout->addWidget(box);
        return form;
    };

    // --- Engine
    QFormLayout *engine = addGroup(tr("Engine"));
    engine->addRow(tr("yt-dlp executable:"), makePathPicker(m_enginePathEdit, this, false, tr("Select the yt-dlp executable")));
    m_enginePathEdit->setPlaceholderText(tr("Leave empty to use yt-dlp from PATH"));
    engine->addRow(tr("FFmpeg location:"), makePathPicker(m_ffmpegPathEdit, this, false, tr("Select the FFmpeg executable")));
    m_ffmpegPathEdit->setPlaceholderText(tr("Leave empty to use FFmpeg from PATH (needed to merge and convert)"));

    // --- Saving
    QFormLayout *saving = addGroup(tr("Saving"));
    m_useTorrentFolders = new QCheckBox(tr("Use the same folders as torrents"), this);
    saving->addRow(m_useTorrentFolders);
    saving->addRow(tr("Completed folder:"), makePathPicker(m_downloadFolderEdit, this, true, tr("Select the completed-downloads folder")));
    saving->addRow(tr("Incomplete folder:"), makePathPicker(m_tempFolderEdit, this, true, tr("Select the temporary (incomplete) folder")));
    m_filenameTemplateEdit = new QLineEdit(this);
    m_filenameTemplateEdit->setPlaceholderText(u"%(title)s [%(id)s]"_s);
    m_filenameTemplateEdit->setToolTip(tr("yt-dlp output template without extension. Each download gets its own folder with this name."));
    saving->addRow(tr("File name:"), m_filenameTemplateEdit);

    // --- Quality
    QFormLayout *quality = addGroup(tr("Quality"));
    m_qualityCombo = new QComboBox(this);
    for (const MediaFormatPreset &preset : mediaFormatPresets())
        m_qualityCombo->addItem(MediaFormatPreset::tr(preset.label));
    quality->addRow(tr("Video quality:"), m_qualityCombo);
    m_showAddDialog = new QCheckBox(tr("Show the formats and let me choose when adding a link"), this);
    quality->addRow(m_showAddDialog);
    m_customFormatEdit = new QLineEdit(this);
    m_customFormatEdit->setPlaceholderText(u"bestvideo+bestaudio/best"_s);
    m_customFormatEdit->setToolTip(tr("Passed to yt-dlp's -f option."));
    quality->addRow(tr("Custom format:"), m_customFormatEdit);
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
    QFormLayout *meta = addGroup(tr("Subtitles and metadata"));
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

    // --- Network and queue
    QFormLayout *network = addGroup(tr("Network and queue"));
    m_maxActiveSpin = new QSpinBox(this);
    m_maxActiveSpin->setRange(0, 50);
    m_maxActiveSpin->setSpecialValueText(tr("Unlimited"));
    network->addRow(tr("Maximum simultaneous downloads:"), m_maxActiveSpin);
    m_rateLimitSpin = new QSpinBox(this);
    m_rateLimitSpin->setRange(0, 10'000'000);
    m_rateLimitSpin->setSingleStep(100);
    m_rateLimitSpin->setSuffix(tr(" KiB/s"));
    m_rateLimitSpin->setSpecialValueText(tr("Unlimited"));
    network->addRow(tr("Download rate limit (per download):"), m_rateLimitSpin);
    m_fragmentsSpin = new QSpinBox(this);
    m_fragmentsSpin->setRange(1, 32);
    m_fragmentsSpin->setToolTip(tr("Number of fragments of a stream downloaded in parallel (DASH/HLS)."));
    network->addRow(tr("Concurrent fragments:"), m_fragmentsSpin);
    m_cookiesCombo = new QComboBox(this);
    m_cookiesCombo->addItem(tr("None"), QString());
    for (const QString &browser : {u"chrome"_s, u"edge"_s, u"firefox"_s, u"brave"_s, u"opera"_s, u"vivaldi"_s, u"chromium"_s, u"whale"_s})
        m_cookiesCombo->addItem(browser, browser);
    m_cookiesCombo->setToolTip(tr("Read the browser's cookies on every download (used when no saved cookies are in use)."));

    // --- Cookies
    QFormLayout *cookies = addGroup(tr("Cookies"));
    m_useCookiesFile = new QCheckBox(tr("Use saved cookies"), this);
    m_useCookiesFile->setToolTip(tr("Needed for age-restricted, members-only or private videos."));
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
    QFormLayout *advanced = addGroup(tr("Advanced"));
    m_extraArgsEdit = new QLineEdit(this);
    m_extraArgsEdit->setPlaceholderText(u"--no-mtime --limit-rate 2M"_s);
    advanced->addRow(tr("Extra yt-dlp arguments:"), m_extraArgsEdit);

    mainLayout->addStretch();

    load();

    for (QWidget *w : {static_cast<QWidget *>(m_enginePathEdit), static_cast<QWidget *>(m_ffmpegPathEdit)
            , static_cast<QWidget *>(m_useTorrentFolders), static_cast<QWidget *>(m_downloadFolderEdit)
            , static_cast<QWidget *>(m_tempFolderEdit), static_cast<QWidget *>(m_filenameTemplateEdit)
            , static_cast<QWidget *>(m_qualityCombo), static_cast<QWidget *>(m_showAddDialog), static_cast<QWidget *>(m_customFormatEdit)
            , static_cast<QWidget *>(m_mergeFormatCombo), static_cast<QWidget *>(m_extractAudio)
            , static_cast<QWidget *>(m_audioFormatCombo), static_cast<QWidget *>(m_writeSubs)
            , static_cast<QWidget *>(m_writeAutoSubs), static_cast<QWidget *>(m_subLangsEdit)
            , static_cast<QWidget *>(m_embedSubs), static_cast<QWidget *>(m_writeThumbnail)
            , static_cast<QWidget *>(m_embedThumbnail), static_cast<QWidget *>(m_embedMetadata)
            , static_cast<QWidget *>(m_embedChapters), static_cast<QWidget *>(m_sponsorBlock)
            , static_cast<QWidget *>(m_maxActiveSpin), static_cast<QWidget *>(m_rateLimitSpin)
            , static_cast<QWidget *>(m_fragmentsSpin), static_cast<QWidget *>(m_cookiesCombo), static_cast<QWidget *>(m_useCookiesFile)
            , static_cast<QWidget *>(m_extraArgsEdit)})
    {
        watch(w);
    }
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

    const bool custom = (m_qualityCombo->currentIndex() == (mediaFormatPresets().size() - 1));
    m_customFormatEdit->setEnabled(custom);

    const bool audioOnly = m_extractAudio->isChecked();
    m_audioFormatCombo->setEnabled(audioOnly);
    m_mergeFormatCombo->setEnabled(!audioOnly);

    const bool subs = m_writeSubs->isChecked() || m_writeAutoSubs->isChecked() || m_embedSubs->isChecked();
    m_subLangsEdit->setEnabled(subs);
}

void MediaDownloadOptionsPage::load()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    m_enginePathEdit->setText(manager->enginePath().toString());

    const Path downloadOverride = manager->downloadFolderOverride();
    const Path tempOverride = manager->tempFolderOverride();
    m_useTorrentFolders->setChecked(downloadOverride.isEmpty() && tempOverride.isEmpty());
    m_downloadFolderEdit->setText(downloadOverride.toString());
    m_tempFolderEdit->setText(tempOverride.toString());

    // Map the stored format onto a preset, falling back to "Custom".
    const QString format = manager->defaultFormat();
    const QList<MediaFormatPreset> &presets = mediaFormatPresets();
    int presetIndex = static_cast<int>(presets.size() - 1);
    for (int i = 0; i < (presets.size() - 1); ++i)
    {
        if (presets.at(i).format == format)
        {
            presetIndex = i;
            break;
        }
    }
    m_qualityCombo->setCurrentIndex(presetIndex);
    m_customFormatEdit->setText((presetIndex == (presets.size() - 1)) ? format : QString());

    const Download::MediaDownloadOptions o = manager->options();
    m_ffmpegPathEdit->setText(o.ffmpegPath.toString());
    m_filenameTemplateEdit->setText(o.filenameTemplate);
    m_mergeFormatCombo->setCurrentIndex(std::max(0, m_mergeFormatCombo->findData(o.mergeFormat)));
    m_extractAudio->setChecked(o.extractAudio);
    m_audioFormatCombo->setCurrentIndex(std::max(0, m_audioFormatCombo->findData(o.audioFormat)));
    m_writeSubs->setChecked(o.writeSubs);
    m_writeAutoSubs->setChecked(o.writeAutoSubs);
    m_subLangsEdit->setText(o.subLangs);
    m_embedSubs->setChecked(o.embedSubs);
    m_writeThumbnail->setChecked(o.writeThumbnail);
    m_embedThumbnail->setChecked(o.embedThumbnail);
    m_embedMetadata->setChecked(o.embedMetadata);
    m_embedChapters->setChecked(o.embedChapters);
    m_sponsorBlock->setChecked(o.sponsorBlock);
    m_maxActiveSpin->setValue(o.maxActiveDownloads);
    m_rateLimitSpin->setValue(o.rateLimitKiB);
    m_fragmentsSpin->setValue(o.concurrentFragments);
    m_cookiesCombo->setCurrentIndex(std::max(0, m_cookiesCombo->findData(o.cookiesFromBrowser)));
    m_extraArgsEdit->setText(o.extraArguments);
    m_showAddDialog->setChecked(o.showAddDialog);
    m_useCookiesFile->setChecked(o.useCookiesFile);
    m_cookiesStatus->setText(CookieCaptureDialog::savedCookiesSummary());

    updateEnabledState();
}

void MediaDownloadOptionsPage::save() const
{
    auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    manager->setEnginePath(Path(m_enginePathEdit->text().trimmed()));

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

    const int presetIndex = m_qualityCombo->currentIndex();
    const bool custom = (presetIndex == (mediaFormatPresets().size() - 1));
    manager->setDefaultFormat(custom ? m_customFormatEdit->text().trimmed() : mediaFormatPresets().value(presetIndex).format);

    Download::MediaDownloadOptions o;
    o.ffmpegPath = Path(m_ffmpegPathEdit->text().trimmed());
    o.filenameTemplate = m_filenameTemplateEdit->text().trimmed();
    o.mergeFormat = m_mergeFormatCombo->currentData().toString();
    o.extractAudio = m_extractAudio->isChecked();
    o.audioFormat = m_audioFormatCombo->currentData().toString();
    o.writeSubs = m_writeSubs->isChecked();
    o.writeAutoSubs = m_writeAutoSubs->isChecked();
    o.subLangs = m_subLangsEdit->text().trimmed();
    o.embedSubs = m_embedSubs->isChecked();
    o.writeThumbnail = m_writeThumbnail->isChecked();
    o.embedThumbnail = m_embedThumbnail->isChecked();
    o.embedMetadata = m_embedMetadata->isChecked();
    o.embedChapters = m_embedChapters->isChecked();
    o.sponsorBlock = m_sponsorBlock->isChecked();
    o.maxActiveDownloads = m_maxActiveSpin->value();
    o.rateLimitKiB = m_rateLimitSpin->value();
    o.concurrentFragments = m_fragmentsSpin->value();
    o.cookiesFromBrowser = m_cookiesCombo->currentData().toString();
    o.extraArguments = m_extraArgsEdit->text().trimmed();
    o.showAddDialog = m_showAddDialog->isChecked();
    o.useCookiesFile = m_useCookiesFile->isChecked();
    manager->setOptions(o);
}
