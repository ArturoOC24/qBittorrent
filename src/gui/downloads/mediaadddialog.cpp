#include "mediaadddialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "base/downloads/mediadownloadmanager.h"
#include "base/net/downloadmanager.h"
#include "base/path.h"
#include "base/preferences.h"
#include "base/utils/misc.h"
#include "cookiecapturedialog.h"
#include "mediaformatpresets.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    enum FormatColumn
    {
        COL_ID,
        COL_EXT,
        COL_RESOLUTION,
        COL_FPS,
        COL_VCODEC,
        COL_ACODEC,
        COL_BITRATE,
        COL_SIZE,
        COL_NOTE,

        COL_COUNT
    };

    // Same subsets the download keeps (see MediaDownload), to keep the state file small.
    const QStringList INFO_KEYS {u"title"_s, u"uploader"_s, u"channel"_s, u"upload_date"_s, u"duration"_s
        , u"view_count"_s, u"like_count"_s, u"extractor_key"_s, u"webpage_url"_s, u"format"_s, u"format_id"_s
        , u"format_note"_s, u"resolution"_s, u"width"_s, u"height"_s, u"fps"_s, u"vcodec"_s, u"acodec"_s, u"ext"_s
        , u"dynamic_range"_s, u"tbr"_s, u"vbr"_s, u"abr"_s, u"asr"_s, u"audio_channels"_s};
    const QStringList FORMAT_KEYS {u"format_id"_s, u"format_note"_s, u"ext"_s, u"vcodec"_s, u"acodec"_s
        , u"resolution"_s, u"fps"_s, u"tbr"_s, u"filesize"_s, u"filesize_approx"_s, u"dynamic_range"_s, u"protocol"_s};

    QJsonObject pick(const QJsonObject &source, const QStringList &keys)
    {
        QJsonObject result;
        for (const QString &key : keys)
        {
            if (const QJsonValue value = source.value(key); !value.isUndefined() && !value.isNull())
                result.insert(key, value);
        }
        return result;
    }

    bool hasVideo(const QJsonObject &f)
    {
        const QString vcodec = f.value(u"vcodec"_s).toString();
        return !vcodec.isEmpty() && (vcodec != u"none");
    }

    bool hasAudio(const QJsonObject &f)
    {
        const QString acodec = f.value(u"acodec"_s).toString();
        return !acodec.isEmpty() && (acodec != u"none");
    }

    qint64 formatSize(const QJsonObject &f)
    {
        const double exact = f.value(u"filesize"_s).toDouble(-1);
        return static_cast<qint64>((exact > 0) ? exact : f.value(u"filesize_approx"_s).toDouble(-1));
    }

    QString codecText(const QString &codec)
    {
        return (codec.isEmpty() || (codec == u"none")) ? QString() : codec;
    }

    // Index of the "pick formats below" entry: the presets list ends with "Custom".
    int manualIndex()
    {
        return static_cast<int>(mediaFormatPresets().size() - 1);
    }
}

MediaAddDialog::MediaAddDialog(const QString &url, QWidget *parent)
    : QDialog(parent)
    , m_url {url}
{
    setWindowTitle(tr("Add media download"));
    resize(900, 620);

    auto *mainLayout = new QVBoxLayout(this);

    // Header: thumbnail + title + metadata
    auto *header = new QHBoxLayout;
    m_thumbnail = new QLabel(this);
    m_thumbnail->setFixedSize(192, 108);
    m_thumbnail->setAlignment(Qt::AlignCenter);
    m_thumbnail->setStyleSheet(u"background: #1A2030; border-radius: 6px;"_s);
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
    m_statusLabel = new QLabel(tr("Fetching information from the link..."), this);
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

    // Quality and formats
    auto *form = new QFormLayout;
    m_qualityCombo = new QComboBox(this);
    for (const MediaFormatPreset &preset : mediaFormatPresets())
        m_qualityCombo->addItem(MediaFormatPreset::tr(preset.label));
    m_qualityCombo->setItemText(manualIndex(), tr("Formats selected below"));
    // Quality selector plus actions to re-read the link (e.g. after adding cookies).
    auto *qualityRow = new QWidget(this);
    auto *qualityLayout = new QHBoxLayout(qualityRow);
    qualityLayout->setContentsMargins(0, 0, 0, 0);
    qualityLayout->addWidget(m_qualityCombo, 1);
    m_reloadButton = new QPushButton(tr("Reload formats"), this);
    m_reloadButton->setToolTip(tr("Ask the site again, e.g. after capturing cookies"));
    auto *cookiesButton = new QPushButton(tr("Cookies..."), this);
    cookiesButton->setToolTip(tr("Capture or import cookies, then reload the formats"));
    qualityLayout->addWidget(m_reloadButton);
    qualityLayout->addWidget(cookiesButton);
    form->addRow(tr("Quality:"), qualityRow);
    connect(m_reloadButton, &QPushButton::clicked, this, &MediaAddDialog::startProbe);
    connect(cookiesButton, &QPushButton::clicked, this, [this]
    {
        auto *dialog = new CookieCaptureDialog(this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        // New cookies may unlock more formats (or the video itself).
        connect(dialog, &QDialog::finished, this, &MediaAddDialog::startProbe);
        dialog->open();
    });
    mainLayout->addLayout(form);

    m_formatsTree = new QTreeWidget(this);
    m_formatsTree->setRootIsDecorated(false);
    m_formatsTree->setUniformRowHeights(true);
    m_formatsTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_formatsTree->setHeaderLabels({tr("ID"), tr("Container"), tr("Resolution"), tr("FPS"), tr("Video codec")
        , tr("Audio codec"), tr("Bitrate"), tr("Size"), tr("Note")});
    m_formatsTree->setToolTip(tr("Select one video and/or one audio format to download exactly those."));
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
    connect(browse, &QPushButton::clicked, this, [this]
    {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose save path"), m_savePathEdit->text());
        if (!dir.isEmpty())
            m_savePathEdit->setText(dir);
    });

    auto *bottom = new QHBoxLayout;
    m_dontShowAgain = new QCheckBox(tr("Don't show this again (can be changed in Options > yt-dlp)"), this);
    bottom->addWidget(m_dontShowAgain);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Download"));
    bottom->addWidget(buttons);
    mainLayout->addLayout(bottom);
    connect(buttons, &QDialogButtonBox::accepted, this, &MediaAddDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // Defaults from the options
    if (const auto *manager = Download::MediaDownloadManager::instance())
    {
        m_savePathEdit->setText(manager->resolvedDownloadFolder().toString());
        const QString defaultFormat = manager->defaultFormat();
        int index = 0;
        for (int i = 0; i < manualIndex(); ++i)
        {
            if (mediaFormatPresets().at(i).format == defaultFormat)
                index = i;
        }
        m_qualityCombo->setCurrentIndex(index);
    }

    connect(m_qualityCombo, &QComboBox::currentIndexChanged, this, [this](const int index)
    {
        if ((index != manualIndex()) && !m_updatingSelection)
        {
            m_updatingSelection = true;
            m_formatsTree->clearSelection();
            m_updatingSelection = false;
        }
        updateSummary();
    });
    connect(m_formatsTree, &QTreeWidget::itemSelectionChanged, this, &MediaAddDialog::onSelectionChanged);

    updateSummary();
    startProbe();
}

MediaAddDialog::~MediaAddDialog()
{
    if (m_probe && (m_probe->state() != QProcess::NotRunning))
    {
        m_probe->kill();
        m_probe->waitForFinished(1000);
    }
}

void MediaAddDialog::startProbe()
{
    const auto *manager = Download::MediaDownloadManager::instance();
    if (!manager)
        return;

    // Restarting: drop the previous attempt and its results.
    if (m_probe)
    {
        m_probe->disconnect(this);
        if (m_probe->state() != QProcess::NotRunning)
        {
            m_probe->kill();
            m_probe->waitForFinished(1000);
        }
        m_probe->deleteLater();
    }
    m_info = {};
    m_formats = {};
    m_formatsTree->clear();
    m_statusLabel->setText(tr("Fetching information from the link..."));
    m_busy->show();
    m_reloadButton->setEnabled(false);
    updateSummary();

    m_probe = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"PYTHONUTF8"_s, u"1"_s);
    env.insert(u"PYTHONIOENCODING"_s, u"utf-8"_s);
    m_probe->setProcessEnvironment(env);
    m_probe->setProgram(manager->resolvedEnginePath().toString());
    m_probe->setArguments(QStringList {u"-J"_s, u"--no-playlist"_s, u"--no-warnings"_s, u"--encoding"_s, u"utf-8"_s}
        + manager->probeArguments() + QStringList {m_url});
    connect(m_probe, &QProcess::finished, this, [this](const int exitCode) { onProbeFinished(exitCode); });
    connect(m_probe, &QProcess::errorOccurred, this, [this](const QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
        {
            m_busy->hide();
            m_reloadButton->setEnabled(true);
            m_statusLabel->setText(tr("Could not start yt-dlp."));
        }
    });
    m_probe->start(QIODevice::ReadOnly);
}

void MediaAddDialog::onProbeFinished(const int exitCode)
{
    m_busy->hide();
    m_reloadButton->setEnabled(true);
    const QJsonObject dump = QJsonDocument::fromJson(m_probe->readAllStandardOutput()).object();
    if ((exitCode != 0) || dump.isEmpty())
    {
        QString error = QString::fromUtf8(m_probe->readAllStandardError()).trimmed();
        const qsizetype errorPos = error.lastIndexOf(u"ERROR:");
        if (errorPos >= 0)
            error = error.mid(errorPos + 6).trimmed();
        m_statusLabel->setText(tr("Could not read the link: %1\nYou can still try to download it.").arg(error));
        return;
    }

    m_info = pick(dump, INFO_KEYS);
    for (const QJsonValue &value : dump.value(u"formats"_s).toArray())
        m_formats.append(pick(value.toObject(), FORMAT_KEYS));

    m_titleLabel->setText(m_info.value(u"title"_s).toString(m_url));
    QStringList meta;
    QString uploader = m_info.value(u"uploader"_s).toString();
    if (uploader.isEmpty())
        uploader = m_info.value(u"channel"_s).toString();
    if (!uploader.isEmpty())
        meta << uploader;
    if (const qint64 duration = m_info.value(u"duration"_s).toVariant().toLongLong(); duration > 0)
        meta << Utils::Misc::userFriendlyDuration(duration);
    if (const QString site = m_info.value(u"extractor_key"_s).toString(); !site.isEmpty())
        meta << site;
    m_metaLabel->setText(meta.join(u"  ·  "_s));
    m_statusLabel->setText(tr("%n format(s) available.", nullptr, static_cast<int>(m_formats.size())));

    populateFormats();
    updateSummary();
    loadThumbnail(dump.value(u"thumbnail"_s).toString());
}

void MediaAddDialog::loadThumbnail(const QString &url)
{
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

void MediaAddDialog::populateFormats()
{
    m_formatsTree->clear();
    // yt-dlp lists formats worst to best: show the best first.
    for (qsizetype i = m_formats.size() - 1; i >= 0; --i)
    {
        const QJsonObject f = m_formats.at(i).toObject();
        const double fps = f.value(u"fps"_s).toDouble();
        const double tbr = f.value(u"tbr"_s).toDouble();
        const qint64 size = formatSize(f);
        auto *item = new QTreeWidgetItem(m_formatsTree, {
            f.value(u"format_id"_s).toString(),
            f.value(u"ext"_s).toString(),
            f.value(u"resolution"_s).toString(),
            (fps > 0) ? QString::number(fps, 'g', 4) : QString(),
            codecText(f.value(u"vcodec"_s).toString()),
            codecText(f.value(u"acodec"_s).toString()),
            (tbr > 0) ? tr("%1 kbit/s").arg(QString::number(tbr, 'f', 0)) : QString(),
            (size > 0) ? Utils::Misc::friendlyUnit(size) : QString(),
            f.value(u"format_note"_s).toString()});
        item->setData(COL_ID, Qt::UserRole, static_cast<int>(i));
    }
    for (int col = 0; col < COL_COUNT; ++col)
        m_formatsTree->resizeColumnToContents(col);
}

void MediaAddDialog::onSelectionChanged()
{
    if (m_updatingSelection)
        return;

    m_updatingSelection = true;
    m_qualityCombo->setCurrentIndex(m_formatsTree->selectedItems().isEmpty() ? 0 : manualIndex());
    m_updatingSelection = false;
    updateSummary();
}

// Builds a yt-dlp format string from the selection: the first video format
// plus the first audio-only one ("137+140"), or a single combined format.
QString MediaAddDialog::selectedFormat() const
{
    if (m_qualityCombo->currentIndex() != manualIndex())
        return mediaFormatPresets().value(m_qualityCombo->currentIndex()).format;

    QString video;
    QString audio;
    for (const QTreeWidgetItem *item : m_formatsTree->selectedItems())
    {
        const QJsonObject f = m_formats.at(item->data(COL_ID, Qt::UserRole).toInt()).toObject();
        const QString id = f.value(u"format_id"_s).toString();
        if (hasVideo(f))
        {
            if (video.isEmpty())
                video = id;
        }
        else if (hasAudio(f) && audio.isEmpty())
        {
            audio = id;
        }
    }
    if (!video.isEmpty() && !audio.isEmpty())
        return video + u'+' + audio;
    return video.isEmpty() ? audio : video;
}

void MediaAddDialog::updateSummary()
{
    if (m_qualityCombo->currentIndex() != manualIndex())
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
        for (const QJsonValue &value : std::as_const(m_formats))
        {
            const QJsonObject f = value.toObject();
            if (f.value(u"format_id"_s).toString() == id)
            {
                const qint64 size = formatSize(f);
                if (size > 0)
                    total += size;
                else
                    known = false;
            }
        }
    }
    m_summaryLabel->setText(known && (total > 0)
        ? tr("Download format %1 (about %2).").arg(format, Utils::Misc::friendlyUnit(total))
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

    QString format = selectedFormat();
    if (format.isEmpty() && (m_qualityCombo->currentIndex() == manualIndex()))
        format = manager->defaultFormat();
    // An empty preset ("Best available") means yt-dlp's own default, not the saved default.
    const QString effective = format.isEmpty() ? u"bv*+ba/b"_s : format;

    manager->addDownload(m_url, effective, Path(m_savePathEdit->text().trimmed()), m_info, m_formats);
    QDialog::accept();
}
