#include "mediadownloadmanager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/profile.h"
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
    if (url.trimmed().isEmpty())
        return nullptr;

    MediaDownloadParams params;
    params.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    params.url = url.trimmed();
    params.engine = EngineType::YtDlp;
    params.savePath = resolvedDownloadFolder();
    params.tempPath = resolvedTempFolder();
    params.format = format.isEmpty() ? m_defaultFormat.get() : format;

    auto *download = new MediaDownload(params, resolvedEnginePath(), this);
    connect(download, &MediaDownload::updated, this, [this](MediaDownload *d)
    {
        emit downloadUpdated(d);
        if (d->isFinished())
            store();
    });
    connect(download, &MediaDownload::finished, this, [this](MediaDownload *) { store(); });

    m_downloads.append(download);
    emit downloadAdded(download);
    store();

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
        connect(download, &MediaDownload::updated, this, [this](MediaDownload *d)
        {
            emit downloadUpdated(d);
            if (d->isFinished())
                store();
        });
        connect(download, &MediaDownload::finished, this, [this](MediaDownload *) { store(); });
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
