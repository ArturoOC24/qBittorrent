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

#include "mediadownload.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QTimer>

#include "base/utils/fs.h"
#include "downloadengine.h"
#include "engineprocess.h"
#include "mediaprobe.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    const int MAX_LOG_LINES = 300;

    bool isImageFile(const QString &path)
    {
        static const QStringList suffixes {u"jpg"_s, u"jpeg"_s, u"png"_s, u"webp"_s, u"gif"_s, u"bmp"_s};
        return suffixes.contains(QFileInfo(path).suffix().toLower());
    }

    // Moves a folder, falling back to copy + delete across drives.
    bool moveFolder(const Path &from, const Path &to)
    {
        if (Utils::Fs::mkpath(to.parentPath()) && QDir().rename(from.data(), to.data()))
            return true;

        QDirIterator it {from.data(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories};
        while (it.hasNext())
        {
            const Path source {it.next()};
            const Path target = to / from.relativePathOf(source);
            if (!Utils::Fs::mkpath(target.parentPath()) || !Utils::Fs::copyFile(source, target))
                return false;
        }
        Utils::Fs::removeDirRecursively(from);
        return true;
    }

    // A folder that is safe to delete for a download: strictly inside one of
    // the download's base folders.
    bool isOwnFolder(const Path &folder, const Path &base)
    {
        return !folder.isEmpty() && !base.isEmpty() && (folder != base) && folder.hasAncestor(base);
    }
}

Download::MediaDownload::MediaDownload(MediaDownloadParams params, const Engine *engine, QObject *parent)
    : QObject(parent)
    , m_params {std::move(params)}
    , m_engine {engine}
    , m_process {new EngineProcess(this)}
{
    if (m_params.name.isEmpty())
        m_params.name = m_params.url;
    if (!m_params.addedOn.isValid())
        m_params.addedOn = QDateTime::currentDateTime();
    m_stats.fileCount = m_params.info.value(u"fileCount"_s).toInt(-1);

    // Automatic retries of runs that left files incomplete wait a little first.
    m_retryTimer = new QTimer(this);
    m_retryTimer->setSingleShot(true);
    m_retryTimer->setInterval(5000);
    connect(m_retryTimer, &QTimer::timeout, this, &MediaDownload::startRun);

    connect(m_process, &EngineProcess::outputLine, this, &MediaDownload::onOutputLine);
    connect(m_process, &EngineProcess::errorLine, this, &MediaDownload::onErrorLine);
    connect(m_process, &EngineProcess::finished, this, &MediaDownload::onProcessFinished);
    connect(m_process, &EngineProcess::failedToStart, this, [this]
    {
        m_errorMessage = tr("Failed to start %1.").arg(engineName());
        setState(DownloadState::Errored);
        emit finished(this);
    });
}

// The engine process is a child: it is killed silently on destruction.
Download::MediaDownload::~MediaDownload() = default;

QString Download::MediaDownload::id() const { return m_params.id; }
QString Download::MediaDownload::url() const { return m_params.url; }
QString Download::MediaDownload::name() const { return m_params.name; }
Download::EngineType Download::MediaDownload::engine() const { return m_params.engine; }
QString Download::MediaDownload::engineName() const { return m_engine ? m_engine->displayName() : engineId(m_params.engine); }
Download::DownloadState Download::MediaDownload::state() const { return m_state; }
int Download::MediaDownload::progress() const { return m_stats.progress; }
qint64 Download::MediaDownload::totalSize() const { return m_stats.totalSize; }
qint64 Download::MediaDownload::downloadedSize() const { return m_stats.downloadedSize; }
qint64 Download::MediaDownload::downloadSpeed() const { return m_stats.downloadSpeed; }
int Download::MediaDownload::eta() const { return m_stats.eta; }
int Download::MediaDownload::filesDone() const { return m_stats.filesDone; }
int Download::MediaDownload::fileCount() const { return m_stats.fileCount; }
int Download::MediaDownload::failedFiles() const { return m_failedFiles; }
QString Download::MediaDownload::errorMessage() const { return m_errorMessage; }
Path Download::MediaDownload::savePath() const { return m_params.savePath; }
Path Download::MediaDownload::contentPath() const { return m_params.contentPath; }
Path Download::MediaDownload::effectiveFolder() const { return m_params.contentPath.isEmpty() ? m_params.savePath : m_params.contentPath; }
Path Download::MediaDownload::finalFile() const { return m_params.finalFile; }
QJsonObject Download::MediaDownload::info() const { return m_params.info; }
QJsonArray Download::MediaDownload::requestedFormats() const { return m_params.requestedFormats; }
QJsonArray Download::MediaDownload::availableFormats() const { return m_params.availableFormats; }
QDateTime Download::MediaDownload::addedTime() const { return m_params.addedOn; }
QDateTime Download::MediaDownload::completedTime() const { return m_params.completedOn; }
Download::MediaDownloadParams Download::MediaDownload::params() const { return m_params; }
QStringList Download::MediaDownload::log() const { return m_log; }

QString Download::MediaDownload::uploader() const
{
    const QString uploader = m_params.info.value(u"uploader"_s).toString();
    return uploader.isEmpty() ? m_params.info.value(u"channel"_s).toString() : uploader;
}

Path Download::MediaDownload::mainFile() const
{
    if (m_params.finalFile.exists() && !isImageFile(m_params.finalFile.data()) && (fileCount() <= 1))
        return m_params.finalFile;

    const Path folder = m_params.contentPath;
    if (folder.isEmpty() || !QDir(folder.data()).exists())
        return {};

    QString best;
    QString firstImage;
    qint64 bestSize = -1;
    QDirIterator it {folder.data(), QDir::Files, QDirIterator::Subdirectories};
    while (it.hasNext())
    {
        const QFileInfo info {it.next()};
        if (isImageFile(info.filePath()))
        {
            if (firstImage.isEmpty())
                firstImage = info.filePath();
            continue;
        }
        if (info.size() > bestSize)
        {
            best = info.filePath();
            bestSize = info.size();
        }
    }
    return Path(best.isEmpty() ? firstImage : best);
}

bool Download::MediaDownload::isFinished() const
{
    return (m_state == DownloadState::Completed)
            || (m_state == DownloadState::Stopped)
            || (m_state == DownloadState::Errored);
}

bool Download::MediaDownload::isActive() const
{
    return (m_state == DownloadState::Downloading) || (m_state == DownloadState::Moving);
}

bool Download::MediaDownload::canStart() const
{
    return (m_state == DownloadState::Queued) || (m_state == DownloadState::Stopped) || (m_state == DownloadState::Errored);
}

void Download::MediaDownload::setState(const DownloadState state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit updated(this);
}

void Download::MediaDownload::appendLog(const QString &line)
{
    m_log.append(line);
    if (m_log.size() > MAX_LOG_LINES)
        m_log.remove(0, m_log.size() - MAX_LOG_LINES);
}

void Download::MediaDownload::start()
{
    // A start by the user gets a fresh set of automatic retries.
    m_autoRetryRound = 0;
    m_retryTimer->stop();
    startRun();
}

void Download::MediaDownload::startRun()
{
    if (m_process->isRunning() || !m_engine)
        return;

    const EngineCommand command = m_engine->command();
    if (command.isEmpty())
    {
        m_errorMessage = tr("%1 was not found. Install it or set its location in Options.").arg(engineName());
        setState(DownloadState::Errored);
        emit finished(this);
        return;
    }

    const int fileCount = m_stats.fileCount;
    m_stats = {};
    m_stats.fileCount = fileCount;
    m_session = m_engine->createSession();
    m_errorMessage.clear();
    m_failedFiles = 0;
    // Added without the add dialog (or before it finished reading the link):
    // ask for the gallery's name and size alongside the download.
    if ((m_params.engine == EngineType::GalleryDl) && (!m_params.info.contains(u"title"_s) || (m_stats.fileCount < 0)))
        refreshInfo();
    appendLog(u"--- "_s + QDateTime::currentDateTime().toString(Qt::ISODate) + u' ' + engineName());
    m_process->start(command, m_engine->downloadArguments(m_params, m_restart));
    m_restart = false;
    setState(DownloadState::Downloading);
}

void Download::MediaDownload::restart()
{
    // Terminating does not emit finished(), so the queue keeps its slot.
    m_process->terminate();
    m_restart = true;
    m_stats = {};
    start();
}

void Download::MediaDownload::stop()
{
    m_retryTimer->stop();
    m_process->terminate();
    m_stats.downloadSpeed = 0;
    m_stats.eta = -1;
    if (m_state != DownloadState::Completed)
        setState(DownloadState::Stopped);
}

void Download::MediaDownload::enqueue()
{
    if (m_process->isRunning())
        return;
    setState(DownloadState::Queued);
}

void Download::MediaDownload::deleteFiles()
{
    m_process->terminate();

    // The download folder, if it is really this download's own folder.
    const Path content = m_params.contentPath;
    if (isOwnFolder(content, m_params.savePath) || isOwnFolder(content, m_params.tempPath))
        Utils::Fs::removeDirRecursively(content);

    // Partial files in the incomplete folder (same folder name there).
    if (!m_params.tempPath.isEmpty() && !content.isEmpty())
    {
        const Path partial = m_params.tempPath / Path(content.filename());
        if (isOwnFolder(partial, m_params.tempPath))
            Utils::Fs::removeDirRecursively(partial);
    }
}

void Download::MediaDownload::setName(const QString &name)
{
    if (name.isEmpty() || (name == m_params.name))
        return;
    m_params.name = name;
    emit updated(this);
}

bool Download::MediaDownload::setEngine(const Engine *engine)
{
    if (!engine || (engine == m_engine) || m_process->isRunning() || isActive())
        return false;

    m_engine = engine;
    m_params.engine = engine->type();
    m_params.selection.clear();
    m_params.requestedFormats = {};
    m_params.availableFormats = {};
    m_params.info.remove(u"fileCount"_s);
    m_stats = {};
    m_errorMessage.clear();
    m_state = DownloadState::Stopped;
    appendLog(tr("Switched to %1").arg(engine->displayName()));
    emit updated(this);
    return true;
}

bool Download::MediaDownload::setLocation(const Path &newSavePath)
{
    if (!isFinished() || newSavePath.isEmpty())
        return false;

    const Path content = m_params.contentPath;
    if (isOwnFolder(content, m_params.savePath) && QDir(content.data()).exists())
    {
        const Path target = newSavePath / Path(content.filename());
        if (target != content)
        {
            if (!moveFolder(content, target))
                return false;
            if (m_params.finalFile.hasAncestor(content))
                m_params.finalFile = target / content.relativePathOf(m_params.finalFile);
            m_params.contentPath = target;
        }
    }

    m_params.savePath = newSavePath;
    emit updated(this);
    return true;
}

void Download::MediaDownload::restoreState(const DownloadState state, const int progress
    , const qint64 totalSize, const QString &errorMessage)
{
    m_stats.totalSize = totalSize;
    m_errorMessage = errorMessage;
    switch (state)
    {
    case DownloadState::Completed:
        m_state = DownloadState::Completed;
        m_stats.progress = 100;
        m_stats.downloadedSize = std::max<qint64>(0, totalSize);
        break;
    case DownloadState::Errored:
        m_state = DownloadState::Errored;
        m_stats.progress = progress;
        break;
    default: // interrupted by closing the program: left stopped, resumable
        m_state = DownloadState::Stopped;
        m_stats.progress = progress;
        if (totalSize > 0)
            m_stats.downloadedSize = (totalSize * progress) / 100;
        break;
    }
}

bool Download::MediaDownload::isRefreshingInfo() const
{
    return m_probe && m_probe->isRunning();
}

void Download::MediaDownload::refreshInfo()
{
    if (!m_engine || isRefreshingInfo())
        return;

    if (!m_probe)
    {
        m_probe = new MediaProbe(this);
        connect(m_probe, &MediaProbe::finished, this, &MediaDownload::applyProbe);
    }
    m_probe->start(m_engine, m_params.url);
}

void Download::MediaDownload::applyProbe(const ProbeResult &result)
{
    if (!result.ok)
    {
        if (!result.error.isEmpty())
            appendLog(result.error);
        if (m_state == DownloadState::Errored)
            m_errorMessage = result.error;
        emit updated(this);
        return;
    }

    const bool hadTitle = m_params.info.contains(u"title"_s);
    // Keep what was actually downloaded; refresh what the site offers.
    if ((m_state != DownloadState::Completed) || m_params.info.isEmpty())
        m_params.info = result.info;
    if (!result.formats.isEmpty())
        m_params.availableFormats = result.formats;
    if ((result.fileCount > 0) && (m_params.engine == EngineType::GalleryDl))
    {
        m_params.info.insert(u"fileCount"_s, result.fileCount);
        m_stats.fileCount = result.fileCount;
        // Total size of the gallery when the site reports file sizes.
        qint64 total = 0;
        for (const QJsonValue &entry : result.entries)
            total += entry.toObject().value(u"size"_s).toVariant().toLongLong();
        if (total > 0)
        {
            m_params.info.insert(u"totalSize"_s, static_cast<double>(total));
            m_stats.totalSize = total;
        }
    }
    // The probe's title replaces placeholders (the link, or the folder name a
    // download picked up before the probe finished), not names set by the user.
    if (!result.title.isEmpty() && (!hadTitle || (m_params.name == m_params.url)))
        m_params.name = result.title;
    if (m_state == DownloadState::Errored)
        m_errorMessage.clear();
    emit updated(this);
}

void Download::MediaDownload::onOutputLine(const QString &line)
{
    if (!m_session)
        return;

    if (!m_session->parseOutput(line, m_params, m_stats))
    {
        appendLog(line);
        return;
    }
    if (isActive())
        setState(m_stats.finishing ? DownloadState::Moving : DownloadState::Downloading);
    emit updated(this);
}

void Download::MediaDownload::onErrorLine(const QString &line)
{
    if (m_session)
    {
        switch (m_session->parseErrorOutput(line, m_params, m_stats))
        {
        case EngineSession::LineResult::Changed:
            emit updated(this);
            return;
        case EngineSession::LineResult::Consumed:
            return;
        case EngineSession::LineResult::Ignored:
            break;
        }
    }

    appendLog(line);
    if (m_engine->isFailedFileLine(line))
        ++m_failedFiles;
    if (const QString error = m_engine->errorFromLine(line); !error.isEmpty())
        m_errorMessage = error;
}

void Download::MediaDownload::moveToSaveFolder()
{
    // Engines that do not move finished files themselves downloaded into the
    // incomplete folder: move the download's folder to the save folder.
    const Path content = m_params.contentPath;
    if (m_engine->movesCompletedFiles() || !isOwnFolder(content, m_params.tempPath))
        return;

    const Path target = m_params.savePath / m_params.tempPath.relativePathOf(content);
    if (!moveFolder(content, target))
    {
        appendLog(tr("Could not move the files to %1").arg(target.toString()));
        return;
    }
    if (m_params.finalFile.hasAncestor(content))
        m_params.finalFile = target / content.relativePathOf(m_params.finalFile);
    m_params.contentPath = target;
}

void Download::MediaDownload::onProcessFinished(const int exitCode)
{
    m_session.reset();
    m_stats.downloadSpeed = 0;

    // gallery-dl uses exit-code bits for partial failures; a run that produced
    // files without reporting an error counts as done.
    const bool producedFiles = (m_params.engine == EngineType::GalleryDl) && (m_stats.filesDone > 0) && m_errorMessage.isEmpty();
    if (((exitCode == 0) || producedFiles) && (m_failedFiles == 0))
    {
        setState(DownloadState::Moving);
        moveToSaveFolder();
        m_stats.progress = 100;
        if (m_stats.totalSize > 0)
            m_stats.downloadedSize = m_stats.totalSize;
        else
            m_stats.totalSize = m_stats.downloadedSize;
        m_stats.eta = 0;
        m_params.completedOn = QDateTime::currentDateTime();
        m_errorMessage.clear();
        m_state = DownloadState::Completed;
        emit updated(this);
        emit finished(this);
        return;
    }

    // Some files could not be downloaded: run again, which resumes partial
    // files and skips the finished ones, a few times before giving up.
    if ((m_failedFiles > 0) && (m_autoRetryRound < m_engine->autoRetryAttempts()))
    {
        ++m_autoRetryRound;
        appendLog(tr("%n file(s) could not be downloaded. Retrying the incomplete files (attempt %1 of %2)...", nullptr, m_failedFiles)
            .arg(m_autoRetryRound).arg(m_engine->autoRetryAttempts()));
        m_stats.eta = -1;
        m_retryTimer->start();
        emit updated(this);
        return;
    }

    if (m_failedFiles > 0)
        m_errorMessage = tr("%n file(s) could not be downloaded. Start the download again to retry them; finished files are kept.", nullptr, m_failedFiles);
    else if (m_errorMessage.isEmpty())
        m_errorMessage = tr("%1 exited with code %2").arg(engineName()).arg(exitCode);
    m_state = DownloadState::Errored;
    emit updated(this);
    emit finished(this);
}
