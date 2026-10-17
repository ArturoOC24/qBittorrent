#include "mediadownloadmanager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QUuid>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/profile.h"
#include "base/settingsstorage.h"
#include "base/utils/fs.h"
#include "base/utils/io.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    const qint64 MAX_STATE_FILE_SIZE = 10 * 1024 * 1024;

    Path stateFilePath()
    {
        return specialFolderLocation(SpecialFolder::Data) / Path(u"media_downloads.json"_s);
    }
}

Download::MediaDownloadManager *Download::MediaDownloadManager::m_instance = nullptr;

void Download::MediaDownloadManager::initInstance()
{
    if (!m_instance)
        m_instance = new MediaDownloadManager;
}

void Download::MediaDownloadManager::freeInstance()
{
    delete m_instance;
    m_instance = nullptr;
}

Download::MediaDownloadManager *Download::MediaDownloadManager::instance()
{
    return m_instance;
}

Download::MediaDownloadManager::MediaDownloadManager()
    : m_enginePath {u"MediaDownload/EnginePath"_s}
    , m_downloadFolderOverride {u"MediaDownload/DownloadFolder"_s}
    , m_tempFolderOverride {u"MediaDownload/TempFolder"_s}
    , m_defaultFormat {u"MediaDownload/DefaultFormat"_s}
{
    loadOptions();
    load();
}

Download::MediaDownloadManager::~MediaDownloadManager()
{
    store();
    qDeleteAll(m_downloads);
}

QList<Download::MediaDownload *> Download::MediaDownloadManager::downloads() const
{
    return m_downloads;
}

Path Download::MediaDownloadManager::resolvedEnginePath() const
{
    const Path configured = m_enginePath.get();
    if (!configured.isEmpty())
        return configured;

    // Look the engine up on PATH (yt-dlp[.exe]).
#ifdef Q_OS_WIN
    const QString exeName = u"yt-dlp.exe"_s;
#else
    const QString exeName = u"yt-dlp"_s;
#endif
    const QString found = QStandardPaths::findExecutable(exeName);
    if (!found.isEmpty())
        return Path(found);
    return Path(u"yt-dlp"_s); // last resort: let QProcess try PATH itself
}

Path Download::MediaDownloadManager::enginePath() const
{
    return m_enginePath.get();
}

void Download::MediaDownloadManager::setEnginePath(const Path &path)
{
    m_enginePath = path;
}

bool Download::MediaDownloadManager::isEngineAvailable() const
{
    const Path configured = m_enginePath.get();
    if (!configured.isEmpty())
        return configured.exists();
#ifdef Q_OS_WIN
    const QString exeName = u"yt-dlp.exe"_s;
#else
    const QString exeName = u"yt-dlp"_s;
#endif
    return !QStandardPaths::findExecutable(exeName).isEmpty();
}

Path Download::MediaDownloadManager::downloadFolderOverride() const { return m_downloadFolderOverride.get(); }
void Download::MediaDownloadManager::setDownloadFolderOverride(const Path &path) { m_downloadFolderOverride = path; }
Path Download::MediaDownloadManager::tempFolderOverride() const { return m_tempFolderOverride.get(); }
void Download::MediaDownloadManager::setTempFolderOverride(const Path &path) { m_tempFolderOverride = path; }

Path Download::MediaDownloadManager::resolvedDownloadFolder() const
{
    const Path overridePath = m_downloadFolderOverride.get();
    if (!overridePath.isEmpty())
        return overridePath;
    return BitTorrent::Session::instance()->savePath();
}

Path Download::MediaDownloadManager::resolvedTempFolder() const
{
    const Path overridePath = m_tempFolderOverride.get();
    if (!overridePath.isEmpty())
        return overridePath;

    const auto *session = BitTorrent::Session::instance();
    if (session->isDownloadPathEnabled())
        return session->downloadPath();
    return {}; // no separate temp folder: download straight into the final folder
}

QString Download::MediaDownloadManager::defaultFormat() const { return m_defaultFormat.get(); }
void Download::MediaDownloadManager::setDefaultFormat(const QString &format) { m_defaultFormat = format; }

Download::MediaDownload *Download::MediaDownloadManager::addDownload(const QString &url, const QString &format)
{
    return addDownload(url, format, {}, {}, {});
}

Download::MediaDownload *Download::MediaDownloadManager::addDownload(const QString &url, const QString &format
    , const Path &savePath, const QJsonObject &info, const QJsonArray &formats)
{
    if (url.trimmed().isEmpty())
        return nullptr;

    MediaDownloadParams params;
    params.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    params.url = url.trimmed();
    params.engine = EngineType::YtDlp;
    params.savePath = savePath.isEmpty() ? resolvedDownloadFolder() : savePath;
    params.tempPath = resolvedTempFolder();
    params.format = format.isEmpty() ? m_defaultFormat.get() : format;
    params.info = info;
    params.availableFormats = formats;
    if (const QString title = info.value(u"title"_s).toString(); !title.isEmpty())
        params.name = title;

    auto *download = new MediaDownload(params, resolvedEnginePath(), this);
    watch(download);

    m_downloads.append(download);
    emit downloadAdded(download);
    store();

    // Respect the simultaneous downloads limit: extra ones wait in the queue.
    const int limit = m_options.maxActiveDownloads;
    if ((limit > 0) && (activeCount() >= limit))
        download->enqueue();
    else
        download->start();
    return download;
}

void Download::MediaDownloadManager::removeDownload(MediaDownload *download, const bool deleteFiles)
{
    if (!m_downloads.contains(download))
        return;

    const Path content = download->contentPath();

    emit downloadAboutToBeRemoved(download);
    download->stop();
    if (deleteFiles && !content.isEmpty())
        Utils::Fs::removeDirRecursively(content);
    m_downloads.removeAll(download);
    download->deleteLater();
    store();
}

void Download::MediaDownloadManager::load()
{
    const auto readResult = Utils::IO::readFile(stateFilePath(), MAX_STATE_FILE_SIZE, QIODevice::Text);
    if (!readResult)
        return;

    const QJsonDocument doc = QJsonDocument::fromJson(readResult.value());
    if (!doc.isArray())
        return;

    for (const QJsonValue &value : doc.array())
    {
        if (!value.isObject())
            continue;
        const MediaDownloadParams params = MediaDownloadParams::fromJson(value.toObject());
        auto *download = new MediaDownload(params, resolvedEnginePath(), this);
        const QJsonObject obj = value.toObject();
        download->restoreState(static_cast<DownloadState>(obj.value(u"state"_s).toInt(static_cast<int>(DownloadState::Stopped)))
            , obj.value(u"progress"_s).toInt(), static_cast<qint64>(obj.value(u"totalSize"_s).toDouble(-1))
            , obj.value(u"error"_s).toString());
        watch(download);
        m_downloads.append(download);
        // Interrupted downloads come back stopped; the user resumes them.
    }
}

void Download::MediaDownloadManager::store() const
{
    QJsonArray array;
    for (const MediaDownload *download : m_downloads)
    {
        QJsonObject obj = download->params().toJson();
        obj.insert(u"state"_s, static_cast<int>(download->state()));
        obj.insert(u"progress"_s, download->progress());
        obj.insert(u"totalSize"_s, static_cast<double>(download->totalSize()));
        obj.insert(u"error"_s, download->errorMessage());
        array.append(obj);
    }

    const QByteArray data = QJsonDocument(array).toJson(QJsonDocument::Compact);
    const auto result = Utils::IO::saveToFile(stateFilePath(), data);
    Q_UNUSED(result);
}

void Download::MediaDownloadManager::watch(MediaDownload *download)
{
    connect(download, &MediaDownload::updated, this, [this](MediaDownload *d)
    {
        emit downloadUpdated(d);
        if (d->isFinished())
        {
            store();
            startNextQueued();
        }
    });
    connect(download, &MediaDownload::finished, this, [this](MediaDownload *)
    {
        store();
        startNextQueued();
    });
}

int Download::MediaDownloadManager::activeCount() const
{
    int count = 0;
    for (const MediaDownload *download : m_downloads)
    {
        if ((download->state() == DownloadState::Downloading) || (download->state() == DownloadState::Moving))
            ++count;
    }
    return count;
}

void Download::MediaDownloadManager::startNextQueued()
{
    const int limit = m_options.maxActiveDownloads;
    for (MediaDownload *download : asConst(m_downloads))
    {
        if ((limit > 0) && (activeCount() >= limit))
            return;
        if (download->state() == DownloadState::Queued)
            download->start();
    }
}

namespace
{
    QString optionKey(const QString &name)
    {
        return u"MediaDownload/"_s + name;
    }
}

void Download::MediaDownloadManager::loadOptions()
{
    const auto *s = SettingsStorage::instance();
    const MediaDownloadOptions d;
    m_options.filenameTemplate = s->loadValue(optionKey(u"FilenameTemplate"_s), d.filenameTemplate);
    m_options.mergeFormat = s->loadValue(optionKey(u"MergeFormat"_s), d.mergeFormat);
    m_options.extractAudio = s->loadValue(optionKey(u"ExtractAudio"_s), d.extractAudio);
    m_options.audioFormat = s->loadValue(optionKey(u"AudioFormat"_s), d.audioFormat);
    m_options.writeSubs = s->loadValue(optionKey(u"WriteSubs"_s), d.writeSubs);
    m_options.writeAutoSubs = s->loadValue(optionKey(u"WriteAutoSubs"_s), d.writeAutoSubs);
    m_options.subLangs = s->loadValue(optionKey(u"SubLangs"_s), d.subLangs);
    m_options.embedSubs = s->loadValue(optionKey(u"EmbedSubs"_s), d.embedSubs);
    m_options.embedThumbnail = s->loadValue(optionKey(u"EmbedThumbnail"_s), d.embedThumbnail);
    m_options.embedMetadata = s->loadValue(optionKey(u"EmbedMetadata"_s), d.embedMetadata);
    m_options.embedChapters = s->loadValue(optionKey(u"EmbedChapters"_s), d.embedChapters);
    m_options.writeThumbnail = s->loadValue(optionKey(u"WriteThumbnail"_s), d.writeThumbnail);
    m_options.sponsorBlock = s->loadValue(optionKey(u"SponsorBlock"_s), d.sponsorBlock);
    m_options.maxActiveDownloads = s->loadValue(optionKey(u"MaxActiveDownloads"_s), d.maxActiveDownloads);
    m_options.rateLimitKiB = s->loadValue(optionKey(u"RateLimitKiB"_s), d.rateLimitKiB);
    m_options.concurrentFragments = s->loadValue(optionKey(u"ConcurrentFragments"_s), d.concurrentFragments);
    m_options.cookiesFromBrowser = s->loadValue(optionKey(u"CookiesFromBrowser"_s), d.cookiesFromBrowser);
    m_options.ffmpegPath = s->loadValue(optionKey(u"FfmpegPath"_s), d.ffmpegPath);
    m_options.extraArguments = s->loadValue(optionKey(u"ExtraArguments"_s), d.extraArguments);
    m_options.showAddDialog = s->loadValue(optionKey(u"ShowAddDialog"_s), d.showAddDialog);
    m_options.useCookiesFile = s->loadValue(optionKey(u"UseCookiesFile"_s), d.useCookiesFile);
}

void Download::MediaDownloadManager::saveOptions() const
{
    auto *s = SettingsStorage::instance();
    s->storeValue(optionKey(u"FilenameTemplate"_s), m_options.filenameTemplate);
    s->storeValue(optionKey(u"MergeFormat"_s), m_options.mergeFormat);
    s->storeValue(optionKey(u"ExtractAudio"_s), m_options.extractAudio);
    s->storeValue(optionKey(u"AudioFormat"_s), m_options.audioFormat);
    s->storeValue(optionKey(u"WriteSubs"_s), m_options.writeSubs);
    s->storeValue(optionKey(u"WriteAutoSubs"_s), m_options.writeAutoSubs);
    s->storeValue(optionKey(u"SubLangs"_s), m_options.subLangs);
    s->storeValue(optionKey(u"EmbedSubs"_s), m_options.embedSubs);
    s->storeValue(optionKey(u"EmbedThumbnail"_s), m_options.embedThumbnail);
    s->storeValue(optionKey(u"EmbedMetadata"_s), m_options.embedMetadata);
    s->storeValue(optionKey(u"EmbedChapters"_s), m_options.embedChapters);
    s->storeValue(optionKey(u"WriteThumbnail"_s), m_options.writeThumbnail);
    s->storeValue(optionKey(u"SponsorBlock"_s), m_options.sponsorBlock);
    s->storeValue(optionKey(u"MaxActiveDownloads"_s), m_options.maxActiveDownloads);
    s->storeValue(optionKey(u"RateLimitKiB"_s), m_options.rateLimitKiB);
    s->storeValue(optionKey(u"ConcurrentFragments"_s), m_options.concurrentFragments);
    s->storeValue(optionKey(u"CookiesFromBrowser"_s), m_options.cookiesFromBrowser);
    s->storeValue(optionKey(u"FfmpegPath"_s), m_options.ffmpegPath);
    s->storeValue(optionKey(u"ExtraArguments"_s), m_options.extraArguments);
    s->storeValue(optionKey(u"ShowAddDialog"_s), m_options.showAddDialog);
    s->storeValue(optionKey(u"UseCookiesFile"_s), m_options.useCookiesFile);
}

Download::MediaDownloadOptions Download::MediaDownloadManager::options() const
{
    return m_options;
}

void Download::MediaDownloadManager::setOptions(const MediaDownloadOptions &options)
{
    m_options = options;
    saveOptions();
    emit optionsChanged();
    startNextQueued(); // the limit may have been raised
}

bool Download::MediaDownloadManager::isQueueingEnabled() const
{
    return m_options.maxActiveDownloads > 0;
}

int Download::MediaDownloadManager::queuePosition(const MediaDownload *download) const
{
    if (download->state() == DownloadState::Completed)
        return 0;

    int position = 0;
    for (const MediaDownload *d : m_downloads)
    {
        if (d->state() == DownloadState::Completed)
            continue;
        ++position;
        if (d == download)
            return position;
    }
    return 0;
}

void Download::MediaDownloadManager::moveInQueue(const QList<MediaDownload *> &downloads, const QueueMove move)
{
    if (downloads.isEmpty())
        return;

    // Keep the moved downloads in their current relative order.
    QList<MediaDownload *> moved;
    for (MediaDownload *d : asConst(m_downloads))
    {
        if (downloads.contains(d))
            moved.append(d);
    }

    switch (move)
    {
    case QueueMove::Top:
    case QueueMove::Bottom:
        for (MediaDownload *d : asConst(moved))
            m_downloads.removeOne(d);
        if (move == QueueMove::Top)
            m_downloads = moved + m_downloads;
        else
            m_downloads += moved;
        break;
    case QueueMove::Up:
        for (MediaDownload *d : asConst(moved))
        {
            const qsizetype i = m_downloads.indexOf(d);
            if ((i > 0) && !moved.contains(m_downloads.at(i - 1)))
                m_downloads.swapItemsAt(i, i - 1);
        }
        break;
    case QueueMove::Down:
        for (qsizetype k = moved.size() - 1; k >= 0; --k)
        {
            const qsizetype i = m_downloads.indexOf(moved.at(k));
            if ((i < (m_downloads.size() - 1)) && !moved.contains(m_downloads.at(i + 1)))
                m_downloads.swapItemsAt(i, i + 1);
        }
        break;
    }

    store();
    emit queueChanged();
}

QString Download::MediaDownloadManager::outputTemplate() const
{
    QString name = m_options.filenameTemplate.trimmed();
    if (name.isEmpty())
        name = u"%(title)s [%(id)s]"_s;
    // Every download gets its own folder named like its file.
    return name + u'/' + name + u".%(ext)s"_s;
}

QStringList Download::MediaDownloadManager::engineArguments() const
{
    const MediaDownloadOptions &o = m_options;
    QStringList args;

    if (o.extractAudio)
        args << u"-x"_s << u"--audio-format"_s << (o.audioFormat.isEmpty() ? u"best"_s : o.audioFormat);
    else if (!o.mergeFormat.isEmpty())
        args << u"--merge-output-format"_s << o.mergeFormat;

    if (o.writeSubs)
        args << u"--write-subs"_s;
    if (o.writeAutoSubs)
        args << u"--write-auto-subs"_s;
    if ((o.writeSubs || o.writeAutoSubs || o.embedSubs) && !o.subLangs.trimmed().isEmpty())
        args << u"--sub-langs"_s << o.subLangs.trimmed();
    if (o.embedSubs)
        args << u"--embed-subs"_s;

    if (o.writeThumbnail)
        args << u"--write-thumbnail"_s;
    if (o.embedThumbnail)
        args << u"--embed-thumbnail"_s;
    if (o.embedMetadata)
        args << u"--embed-metadata"_s;
    if (o.embedChapters)
        args << u"--embed-chapters"_s;
    if (o.sponsorBlock)
        args << u"--sponsorblock-remove"_s << u"default"_s;

    if (o.rateLimitKiB > 0)
        args << u"-r"_s << (QString::number(o.rateLimitKiB) + u'K');
    if (o.concurrentFragments > 1)
        args << u"-N"_s << QString::number(o.concurrentFragments);
    args << probeArguments();
    if (!o.ffmpegPath.isEmpty())
        args << u"--ffmpeg-location"_s << o.ffmpegPath.toString();

    if (!o.extraArguments.trimmed().isEmpty())
        args << QProcess::splitCommand(o.extraArguments);

    return args;
}

Path Download::MediaDownloadManager::cookiesFile() const
{
    return specialFolderLocation(SpecialFolder::Data) / Path(u"yt-dlp-cookies.txt"_s);
}

QStringList Download::MediaDownloadManager::probeArguments() const
{
    // Saved cookies (captured or imported) take precedence over reading a
    // browser on every run.
    QStringList args;
    if (const Path cookies = cookiesFile(); m_options.useCookiesFile && cookies.exists())
        args << u"--cookies"_s << cookies.toString();
    else if (!m_options.cookiesFromBrowser.isEmpty())
        args << u"--cookies-from-browser"_s << m_options.cookiesFromBrowser;
    return args;
}
