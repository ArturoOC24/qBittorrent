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

#include "mediadownloadmanager.h"

#include <QJsonDocument>
#include <QTimer>
#include <QUrl>
#include <QUuid>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/logger.h"
#include "base/profile.h"
#include "base/utils/io.h"
#include "gallerydlengine.h"
#include "ytdlpengine.h"

using namespace Qt::Literals::StringLiterals;

#define SETTINGS_KEY(name) (u"MediaDownload/" name)

namespace
{
    const qint64 MAX_STATE_FILE_SIZE = 64 * 1024 * 1024;
    const int STORE_DELAY_MS = 1500;

    // The site a link belongs to, ignoring sub-domains and the domain ending:
    // "www.youtube.com" -> "youtube", "bunkr.cr" and "bunkr.si" -> "bunkr",
    // "news.bbc.co.uk" -> "bbc".
    QString siteOf(const QString &url)
    {
        QStringList labels = QUrl(url).host().toLower().split(u'.', Qt::SkipEmptyParts);
        if (labels.size() < 2)
            return labels.value(0);
        labels.removeLast(); // domain ending
        static const QStringList secondLevel {u"co"_s, u"com"_s, u"net"_s, u"org"_s, u"ac"_s, u"gov"_s, u"edu"_s};
        if ((labels.size() >= 2) && secondLevel.contains(labels.last()))
            labels.removeLast();
        return labels.last();
    }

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
    : m_storeTimer {new QTimer(this)}
    , m_downloadFolderOverride {SETTINGS_KEY(u"DownloadFolder"_s)}
    , m_tempFolderOverride {SETTINGS_KEY(u"TempFolder"_s)}
    , m_maxActiveDownloads {SETTINGS_KEY(u"MaxActiveDownloads"_s)}
    , m_rateLimitKiB {SETTINGS_KEY(u"RateLimitKiB"_s)}
    , m_cookiesFromBrowser {SETTINGS_KEY(u"CookiesFromBrowser"_s)}
    , m_useCookiesFile {SETTINGS_KEY(u"UseCookiesFile"_s)}
    , m_showAddDialog {SETTINGS_KEY(u"ShowAddDialog"_s)}
    , m_watchClipboard {SETTINGS_KEY(u"WatchClipboard"_s)}
    , m_notifyOnCompletion {SETTINGS_KEY(u"NotifyOnCompletion"_s)}
{
    updateSharedSettings();
    m_ytDlp = std::make_unique<YtDlpEngine>(&m_shared);
    m_galleryDl = std::make_unique<GalleryDlEngine>(&m_shared
        , specialFolderLocation(SpecialFolder::Data) / Path(u"gallery-dl-archive.sqlite3"_s));

    // Writes are batched: progress updates would otherwise rewrite the file constantly.
    m_storeTimer->setSingleShot(true);
    m_storeTimer->setInterval(STORE_DELAY_MS);
    connect(m_storeTimer, &QTimer::timeout, this, &MediaDownloadManager::storeNow);

    load();
}

Download::MediaDownloadManager::~MediaDownloadManager()
{
    // Stop reacting to the downloads before they go away: killing their
    // processes must not touch the queue or the state file.
    m_shuttingDown = true;
    m_storeTimer->stop();
    for (MediaDownload *download : asConst(m_downloads))
        download->disconnect(this);
    storeNow();
    qDeleteAll(m_downloads);
    m_downloads.clear();
}

QList<Download::MediaDownload *> Download::MediaDownloadManager::downloads() const
{
    return m_downloads;
}

Download::MediaDownload *Download::MediaDownloadManager::findDownload(const QString &url) const
{
    const QString key = normalizedUrl(url);
    for (MediaDownload *download : m_downloads)
    {
        if (normalizedUrl(download->url()) == key)
            return download;
    }
    return nullptr;
}

Download::Engine *Download::MediaDownloadManager::engine(const EngineType type) const
{
    switch (type)
    {
    case EngineType::GalleryDl:
        return m_galleryDl.get();
    case EngineType::YtDlp:
    default:
        return m_ytDlp.get();
    }
}

Download::YtDlpEngine *Download::MediaDownloadManager::ytDlp() const
{
    return m_ytDlp.get();
}

Download::GalleryDlEngine *Download::MediaDownloadManager::galleryDl() const
{
    return m_galleryDl.get();
}

bool Download::MediaDownloadManager::isEngineAvailable(const EngineType type) const
{
    return engine(type)->isAvailable();
}

Download::EngineType Download::MediaDownloadManager::engineForUrl(const QString &url) const
{
    if (m_galleryDl->prefersUrl(QUrl(url)) && m_galleryDl->isAvailable())
        return EngineType::GalleryDl;
    return EngineType::YtDlp;
}

Path Download::MediaDownloadManager::enginesFolder() const
{
    return specialFolderLocation(SpecialFolder::Data) / Path(u"engines"_s);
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

Download::MediaDownload *Download::MediaDownloadManager::addDownload(const QString &url)
{
    AddDownloadParams params;
    params.url = url;
    params.engine = engineForUrl(url);
    return addDownload(params);
}

Download::MediaDownload *Download::MediaDownloadManager::addDownload(const AddDownloadParams &add)
{
    const QString url = add.url.trimmed();
    if (url.isEmpty())
        return nullptr;

    MediaDownloadParams params;
    params.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    params.url = url;
    params.engine = add.engine;
    params.savePath = add.savePath.isEmpty() ? resolvedDownloadFolder() : add.savePath;
    params.tempPath = resolvedTempFolder();
    params.selection = add.selection;
    params.info = add.info;
    params.availableFormats = add.formats;
    if (const QString title = add.info.value(u"title"_s).toString(); !title.isEmpty())
        params.name = title;

    auto *download = new MediaDownload(params, engine(add.engine), this);
    watch(download);
    m_downloads.append(download);
    invalidateQueuePositions();
    emit downloadAdded(download);
    startDownload(download);
    scheduleStore();
    return download;
}

void Download::MediaDownloadManager::removeDownload(MediaDownload *download, const bool deleteFiles)
{
    if (!m_downloads.contains(download))
        return;

    emit downloadAboutToBeRemoved(download);
    m_downloads.removeAll(download);
    invalidateQueuePositions();
    download->disconnect(this);
    download->stop();          // waits for the process to exit, releasing its files
    if (deleteFiles)
        download->deleteFiles();
    download->deleteLater();
    scheduleStore();
    startNextQueued();
}

bool Download::MediaDownloadManager::switchEngine(MediaDownload *download, const EngineType type)
{
    if (!m_downloads.contains(download) || (download->engine() == type))
        return false;

    download->stop();
    if (!download->setEngine(engine(type)))
        return false;

    // The download changes tab: the per-engine lists are rebuilt.
    emit queueChanged();
    scheduleStore();
    startDownload(download);
    return true;
}

void Download::MediaDownloadManager::startDownload(MediaDownload *download, const bool force)
{
    if (!download->canStart())
        return;

    if (!force && !hasFreeSlot(download))
        download->enqueue();
    else
        download->start();
}

void Download::MediaDownloadManager::load()
{
    const auto readResult = Utils::IO::readFile(stateFilePath(), MAX_STATE_FILE_SIZE, QIODevice::Text);
    if (!readResult)
    {
        if (stateFilePath().exists())
            LogMsg(tr("Could not load the media downloads list: %1").arg(readResult.error().message), Log::WARNING);
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(readResult.value());
    if (!doc.isArray())
        return;

    for (const QJsonValue &value : doc.array())
    {
        if (!value.isObject())
            continue;
        const QJsonObject obj = value.toObject();
        const MediaDownloadParams params = MediaDownloadParams::fromJson(obj);
        auto *download = new MediaDownload(params, engine(params.engine), this);

        int state = obj.value(u"state"_s).toInt(static_cast<int>(DownloadState::Stopped));
        if ((state < static_cast<int>(DownloadState::Queued)) || (state > static_cast<int>(DownloadState::Errored)))
            state = static_cast<int>(DownloadState::Stopped);
        // Interrupted downloads come back stopped; the user resumes them.
        download->restoreState(static_cast<DownloadState>(state), obj.value(u"progress"_s).toInt()
            , static_cast<qint64>(obj.value(u"totalSize"_s).toDouble(-1)), obj.value(u"error"_s).toString());
        watch(download);
        m_downloads.append(download);
    }
}

void Download::MediaDownloadManager::scheduleStore()
{
    if (!m_shuttingDown)
        m_storeTimer->start();
}

void Download::MediaDownloadManager::storeNow() const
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
    if (const auto result = Utils::IO::saveToFile(stateFilePath(), data); !result)
        LogMsg(tr("Could not save the media downloads list: %1").arg(result.error()), Log::WARNING);
}

void Download::MediaDownloadManager::watch(MediaDownload *download)
{
    connect(download, &MediaDownload::updated, this, [this](MediaDownload *d)
    {
        invalidateQueuePositions();
        emit downloadUpdated(d);
        // Progress ticks are not worth saving; state changes are.
        if (!d->isActive())
            scheduleStore();
    });
    connect(download, &MediaDownload::finished, this, &MediaDownloadManager::onDownloadFinished);
}

void Download::MediaDownloadManager::onDownloadFinished(MediaDownload *download)
{
    if (m_shuttingDown)
        return;
    scheduleStore();
    if (download->state() == DownloadState::Completed)
        emit downloadCompleted(download);
    else if (download->state() == DownloadState::Errored)
        emit downloadFailed(download);
    startNextQueued();
}

int Download::MediaDownloadManager::activeCount() const
{
    int count = 0;
    for (const MediaDownload *download : m_downloads)
    {
        if (download->isActive())
            ++count;
    }
    return count;
}

bool Download::MediaDownloadManager::hasFreeSlot(const MediaDownload *download) const
{
    const int globalLimit = m_maxActiveDownloads.get(3);
    if ((globalLimit > 0) && (activeCount() >= globalLimit))
        return false;

    // Limits of the download's engine: in total and per site.
    const Engine *downloadEngine = engine(download->engine());
    const int engineLimit = downloadEngine->maxActiveDownloads();
    const int siteLimit = downloadEngine->maxActivePerSite();
    if ((engineLimit <= 0) && (siteLimit <= 0))
        return true;

    const QString site = siteOf(download->url());
    int sameEngine = 0;
    int sameSite = 0;
    for (const MediaDownload *other : m_downloads)
    {
        if ((other == download) || !other->isActive() || (other->engine() != download->engine()))
            continue;
        ++sameEngine;
        if (siteOf(other->url()) == site)
            ++sameSite;
    }
    return ((engineLimit <= 0) || (sameEngine < engineLimit)) && ((siteLimit <= 0) || (sameSite < siteLimit));
}

void Download::MediaDownloadManager::startNextQueued()
{
    if (m_shuttingDown)
        return;

    // In queue order; a download whose site is busy waits without blocking
    // the ones from other sites behind it.
    for (MediaDownload *download : asConst(m_downloads))
    {
        const int globalLimit = m_maxActiveDownloads.get(3);
        if ((globalLimit > 0) && (activeCount() >= globalLimit))
            return;
        if ((download->state() == DownloadState::Queued) && hasFreeSlot(download))
            download->start();
    }
}

bool Download::MediaDownloadManager::isQueueingEnabled() const
{
    return (m_maxActiveDownloads.get(3) > 0)
        || (m_ytDlp->maxActiveDownloads() > 0) || (m_ytDlp->maxActivePerSite() > 0)
        || (m_galleryDl->maxActiveDownloads() > 0) || (m_galleryDl->maxActivePerSite() > 0);
}

void Download::MediaDownloadManager::invalidateQueuePositions()
{
    m_queuePositionsValid = false;
}

int Download::MediaDownloadManager::queuePosition(const MediaDownload *download) const
{
    // Cached: the queue column asks for every row on every repaint.
    if (!m_queuePositionsValid)
    {
        m_queuePositions.clear();
        int position = 0;
        for (const MediaDownload *d : m_downloads)
        {
            if (d->state() != DownloadState::Completed)
                m_queuePositions.insert(d, ++position);
        }
        m_queuePositionsValid = true;
    }
    return m_queuePositions.value(download, 0);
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

    invalidateQueuePositions();
    scheduleStore();
    emit queueChanged();
}

Download::MediaDownloadOptions Download::MediaDownloadManager::options() const
{
    MediaDownloadOptions o;
    o.maxActiveDownloads = m_maxActiveDownloads.get(3);
    o.rateLimitKiB = m_rateLimitKiB.get(0);
    o.cookiesFromBrowser = m_cookiesFromBrowser.get();
    o.useCookiesFile = m_useCookiesFile.get(true);
    o.showAddDialog = m_showAddDialog.get(true);
    o.watchClipboard = m_watchClipboard.get(false);
    o.notifyOnCompletion = m_notifyOnCompletion.get(true);
    return o;
}

void Download::MediaDownloadManager::setOptions(const MediaDownloadOptions &o)
{
    m_maxActiveDownloads = o.maxActiveDownloads;
    m_rateLimitKiB = o.rateLimitKiB;
    m_cookiesFromBrowser = o.cookiesFromBrowser;
    m_useCookiesFile = o.useCookiesFile;
    m_showAddDialog = o.showAddDialog;
    m_watchClipboard = o.watchClipboard;
    m_notifyOnCompletion = o.notifyOnCompletion;
    notifyOptionsChanged();
}

void Download::MediaDownloadManager::notifyOptionsChanged()
{
    updateSharedSettings();
    emit optionsChanged();
    startNextQueued(); // the limit may have been raised
}

void Download::MediaDownloadManager::updateSharedSettings()
{
    m_shared.cookiesFile = cookiesFile();
    m_shared.useCookiesFile = m_useCookiesFile.get(true);
    m_shared.cookiesFromBrowser = m_cookiesFromBrowser.get();
    m_shared.rateLimitKiB = m_rateLimitKiB.get(0);
}

Path Download::MediaDownloadManager::cookiesFile() const
{
    return specialFolderLocation(SpecialFolder::Data) / Path(u"yt-dlp-cookies.txt"_s);
}
