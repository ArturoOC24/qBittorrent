#include "mediadownload.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>

#include "base/global.h"
#include "mediadownloadmanager.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    // Machine-readable markers injected into yt-dlp's output so we can tell our
    // progress/name lines apart from everything else it prints.
    const QString PROGRESS_MARKER = u"QBTDL|"_s;
    const QString NAME_MARKER = u"QBTNAME|"_s;
    const QString FILE_MARKER = u"QBTFILE|"_s;
    const QString STREAMS_MARKER = u"QBTSTREAMS|"_s;
    const QString INFO_MARKER = u"QBTINFO|"_s;
    const QString FORMATS_MARKER = u"QBTFMTS|"_s;
    const QString ALL_FORMATS_MARKER = u"QBTALL|"_s;
    const QString DONE_MARKER = u"QBTDONE|"_s;

    // Fields kept from yt-dlp's info dict and from each format entry.
    const QString INFO_FIELDS = u"title,uploader,channel,upload_date,duration,view_count,like_count,extractor_key,"
        "webpage_url,format,format_id,format_note,resolution,width,height,fps,vcodec,acodec,ext,dynamic_range,"
        "tbr,vbr,abr,asr,audio_channels"_s;
    const QString FORMAT_FIELDS = u"format_id,format_note,ext,vcodec,acodec,resolution,fps,tbr,filesize,filesize_approx,"
        "dynamic_range,protocol"_s;

    QString engineToString(const Download::EngineType engine)
    {
        switch (engine)
        {
        case Download::EngineType::YtDlp:
        default:
            return u"ytdlp"_s;
        }
    }

    Download::EngineType engineFromString(const QString &str)
    {
        Q_UNUSED(str);
        return Download::EngineType::YtDlp;
    }
}

QJsonObject Download::MediaDownloadParams::toJson() const
{
    return {
        {u"id"_s, id},
        {u"url"_s, url},
        {u"engine"_s, engineToString(engine)},
        {u"name"_s, name},
        {u"savePath"_s, savePath.toString()},
        {u"tempPath"_s, tempPath.toString()},
        {u"format"_s, format},
        {u"contentPath"_s, contentPath.toString()},
        {u"finalFile"_s, finalFile.toString()},
        {u"addedOn"_s, addedOn.toString(Qt::ISODate)},
        {u"completedOn"_s, completedOn.toString(Qt::ISODate)},
        {u"info"_s, info},
        {u"requestedFormats"_s, requestedFormats},
        {u"availableFormats"_s, availableFormats}
    };
}

Download::MediaDownloadParams Download::MediaDownloadParams::fromJson(const QJsonObject &obj)
{
    MediaDownloadParams params;
    params.id = obj.value(u"id"_s).toString();
    params.url = obj.value(u"url"_s).toString();
    params.engine = engineFromString(obj.value(u"engine"_s).toString());
    params.name = obj.value(u"name"_s).toString();
    params.savePath = Path(obj.value(u"savePath"_s).toString());
    params.tempPath = Path(obj.value(u"tempPath"_s).toString());
    params.format = obj.value(u"format"_s).toString();
    params.contentPath = Path(obj.value(u"contentPath"_s).toString());
    params.finalFile = Path(obj.value(u"finalFile"_s).toString());
    params.addedOn = QDateTime::fromString(obj.value(u"addedOn"_s).toString(), Qt::ISODate);
    params.completedOn = QDateTime::fromString(obj.value(u"completedOn"_s).toString(), Qt::ISODate);
    params.info = obj.value(u"info"_s).toObject();
    params.requestedFormats = obj.value(u"requestedFormats"_s).toArray();
    params.availableFormats = obj.value(u"availableFormats"_s).toArray();
    return params;
}

Download::MediaDownload::MediaDownload(MediaDownloadParams params, Path enginePath, QObject *parent)
    : QObject(parent)
    , m_params {std::move(params)}
    , m_enginePath {std::move(enginePath)}
{
    if (m_params.name.isEmpty())
        m_params.name = m_params.url;
    if (!m_params.addedOn.isValid())
        m_params.addedOn = QDateTime::currentDateTime();
}

Download::MediaDownload::~MediaDownload()
{
    if (m_process && (m_process->state() != QProcess::NotRunning))
    {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
}

QString Download::MediaDownload::id() const { return m_params.id; }
QString Download::MediaDownload::url() const { return m_params.url; }
QString Download::MediaDownload::name() const { return m_params.name; }
Download::EngineType Download::MediaDownload::engine() const { return m_params.engine; }
Download::DownloadState Download::MediaDownload::state() const { return m_state; }
int Download::MediaDownload::progress() const { return m_progress; }
qint64 Download::MediaDownload::totalSize() const { return m_totalSize; }
qint64 Download::MediaDownload::downloadedSize() const { return m_downloadedSize; }
qint64 Download::MediaDownload::downloadSpeed() const { return m_downloadSpeed; }
int Download::MediaDownload::eta() const { return m_eta; }
QString Download::MediaDownload::errorMessage() const { return m_errorMessage; }
Path Download::MediaDownload::savePath() const { return m_params.savePath; }
Path Download::MediaDownload::contentPath() const { return m_params.contentPath; }
Path Download::MediaDownload::finalFile() const { return m_params.finalFile; }
QJsonObject Download::MediaDownload::info() const { return m_params.info; }
QJsonArray Download::MediaDownload::requestedFormats() const { return m_params.requestedFormats; }
QJsonArray Download::MediaDownload::availableFormats() const { return m_params.availableFormats; }
QDateTime Download::MediaDownload::addedTime() const { return m_params.addedOn; }
QDateTime Download::MediaDownload::completedTime() const { return m_params.completedOn; }
Download::MediaDownloadParams Download::MediaDownload::params() const { return m_params; }

bool Download::MediaDownload::isFinished() const
{
    return (m_state == DownloadState::Completed)
            || (m_state == DownloadState::Stopped)
            || (m_state == DownloadState::Errored);
}

void Download::MediaDownload::setState(const DownloadState state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit updated(this);
}

void Download::MediaDownload::start()
{
    if (m_process && (m_process->state() != QProcess::NotRunning))
        return;

    m_downloadSpeed = 0;
    m_streamSizes.clear();
    m_streamCount = 1;
    m_streamIndex = 0;
    m_doneBytes = 0;
    m_currentFile.clear();
    m_stderrBuffer.clear();
    buildProcess();
    m_errorMessage.clear();
    setState(DownloadState::Downloading);
    m_process->start(QIODevice::ReadOnly);
}

void Download::MediaDownload::setName(const QString &name)
{
    if (name.isEmpty() || (name == m_params.name))
        return;
    m_params.name = name;
    emit updated(this);
}

bool Download::MediaDownload::setLocation(const Path &newSavePath)
{
    if (!isFinished() || newSavePath.isEmpty())
        return false;

    if (!m_params.contentPath.isEmpty() && QDir(m_params.contentPath.data()).exists())
    {
        const Path target = newSavePath / Path(m_params.contentPath.filename());
        if (target != m_params.contentPath)
        {
            QDir().mkpath(newSavePath.data());
            if (!QDir().rename(m_params.contentPath.data(), target.data()))
                return false;
            m_params.contentPath = target;
        }
    }

    m_params.savePath = newSavePath;
    emit updated(this);
    return true;
}

void Download::MediaDownload::restart()
{
    if (m_process && (m_process->state() != QProcess::NotRunning))
    {
        m_process->kill();
        m_process->waitForFinished(2000);
    }

    m_fresh = true;
    m_progress = 0;
    m_downloadedSize = 0;
    m_downloadSpeed = 0;
    m_eta = -1;
    start();
}

void Download::MediaDownload::restoreState(const DownloadState state, const int progress
    , const qint64 totalSize, const QString &errorMessage)
{
    m_totalSize = totalSize;
    m_errorMessage = errorMessage;
    switch (state)
    {
    case DownloadState::Completed:
        m_state = DownloadState::Completed;
        m_progress = 100;
        m_downloadedSize = (totalSize > 0) ? totalSize : 0;
        break;
    case DownloadState::Errored:
        m_state = DownloadState::Errored;
        m_progress = progress;
        break;
    default: // interrupted by closing the program: left stopped, resumable
        m_state = DownloadState::Stopped;
        m_progress = progress;
        if (totalSize > 0)
            m_downloadedSize = (totalSize * progress) / 100;
        break;
    }
}

bool Download::MediaDownload::isRefreshingInfo() const
{
    return m_infoProcess && (m_infoProcess->state() != QProcess::NotRunning);
}

void Download::MediaDownload::refreshInfo()
{
    if (isRefreshingInfo())
        return;

    const auto *manager = MediaDownloadManager::instance();
    delete m_infoProcess;
    m_infoProcess = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"PYTHONUTF8"_s, u"1"_s);
    env.insert(u"PYTHONIOENCODING"_s, u"utf-8"_s);
    m_infoProcess->setProcessEnvironment(env);
    m_infoProcess->setProgram(manager ? manager->resolvedEnginePath().toString() : m_enginePath.toString());
    QStringList args {u"-J"_s, u"--no-playlist"_s, u"--no-warnings"_s, u"--encoding"_s, u"utf-8"_s};
    if (manager)
        args << manager->probeArguments();
    args << m_params.url;
    m_infoProcess->setArguments(args);

    connect(m_infoProcess, &QProcess::finished, this, [this](const int exitCode)
    {
        const QJsonObject dump = QJsonDocument::fromJson(m_infoProcess->readAllStandardOutput()).object();
        if ((exitCode != 0) || dump.isEmpty())
        {
            const QString output = QString::fromUtf8(m_infoProcess->readAllStandardError());
            const qsizetype pos = output.lastIndexOf(u"ERROR:");
            if (pos >= 0)
                m_errorMessage = output.mid(pos + 6).trimmed();
            emit updated(this);
            return;
        }

        QJsonObject info;
        for (const QString &key : INFO_FIELDS.split(u','))
        {
            if (const QJsonValue value = dump.value(key); !value.isUndefined() && !value.isNull())
                info.insert(key, value);
        }
        QJsonArray formats;
        for (const QJsonValue &value : dump.value(u"formats"_s).toArray())
        {
            const QJsonObject source = value.toObject();
            QJsonObject format;
            for (const QString &key : FORMAT_FIELDS.split(u','))
            {
                if (const QJsonValue v = source.value(key); !v.isUndefined() && !v.isNull())
                    format.insert(key, v);
            }
            formats.append(format);
        }

        // Keep what was actually downloaded, refresh what the site offers.
        if (m_params.info.isEmpty() || !isFinished() || (m_state != DownloadState::Completed))
            m_params.info = info;
        m_params.availableFormats = formats;
        if (const QString title = info.value(u"title"_s).toString(); !title.isEmpty() && (m_params.name == m_params.url))
            m_params.name = title;
        if (m_state == DownloadState::Errored)
            m_errorMessage.clear();
        emit updated(this);
    });
    m_infoProcess->start(QIODevice::ReadOnly);
}

void Download::MediaDownload::enqueue()
{
    if (m_process && (m_process->state() != QProcess::NotRunning))
        return;
    setState(DownloadState::Queued);
}

void Download::MediaDownload::stop()
{
    if (m_process && (m_process->state() != QProcess::NotRunning))
        m_process->kill();
    setState(DownloadState::Stopped);
}

void Download::MediaDownload::buildProcess()
{
    delete m_process;
    m_process = new QProcess(this);
    const auto *manager = MediaDownloadManager::instance();
    // Pick up engine path changes made in the options since this was created.
    if (manager)
        m_enginePath = manager->resolvedEnginePath();
    m_process->setProgram(m_enginePath.toString());

    // Make yt-dlp print UTF-8 so titles with non-ASCII characters survive the pipe.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"PYTHONUTF8"_s, u"1"_s);
    env.insert(u"PYTHONUNBUFFERED"_s, u"1"_s);
    env.insert(u"PYTHONIOENCODING"_s, u"utf-8"_s);
    m_process->setProcessEnvironment(env);

    QStringList args;
    if (m_fresh)
        args << u"--no-continue"_s << u"--force-overwrites"_s;
    m_fresh = false;
    args << u"--encoding"_s << u"utf-8"_s << u"--no-colors"_s << u"--newline"_s << u"--no-playlist"_s;
    // --print makes yt-dlp quiet, which would hide progress; force it back on.
    args << u"--progress"_s;
    // Machine-readable progress on every update.
    args << u"--progress-template"_s
         << (u"download:"_s + PROGRESS_MARKER
             + u"%(progress.status)s|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|%(progress.total_bytes_estimate)s|%(progress.speed)s|%(progress.eta)s|%(progress.fragment_index)s|%(progress.fragment_count)s|%(progress.filename)s"_s);
    // Print the resolved title once, before the download starts.
    args << u"--print"_s << (u"before_dl:"_s + NAME_MARKER + u"%(title)s"_s);
    // Metadata, chosen formats and every offered format (JSON), plus the final file.
    args << u"--print"_s << (u"before_dl:"_s + INFO_MARKER + u"%(.{"_s + INFO_FIELDS + u"})j"_s);
    args << u"--print"_s << (u"before_dl:"_s + FORMATS_MARKER + u"%(requested_formats.:.{"_s + FORMAT_FIELDS + u"})j"_s);
    args << u"--print"_s << (u"before_dl:"_s + ALL_FORMATS_MARKER + u"%(formats.:.{"_s + FORMAT_FIELDS + u"})j"_s);
    args << u"--print"_s << (u"after_move:"_s + DONE_MARKER + u"%(filepath)s"_s);
    // ... and the resolved output file, from which the per-download folder is derived.
    args << u"--print"_s << (u"before_dl:"_s + FILE_MARKER + u"%(filename)s"_s);
    // Size of every stream (video + audio are fetched separately), as JSON lists.
    args << u"--print"_s << (u"before_dl:"_s + STREAMS_MARKER
        + u"%(requested_formats.:.filesize)j|%(requested_formats.:.filesize_approx)j|%(filesize,filesize_approx)s"_s);
    if (manager)
        args << manager->engineArguments();
    // Output template + paths. yt-dlp downloads into "temp" then moves to "home"
    // on completion, which maps directly onto the incomplete/completed folders.
    args << u"-o"_s << (manager ? manager->outputTemplate() : u"%(title)s [%(id)s]/%(title)s [%(id)s].%(ext)s"_s);
    args << u"-P"_s << (u"home:"_s + m_params.savePath.toString());
    if (!m_params.tempPath.isEmpty())
        args << u"-P"_s << (u"temp:"_s + m_params.tempPath.toString());
    if (!m_params.format.isEmpty())
        args << u"-f"_s << m_params.format;
    args << m_params.url;

    m_process->setArguments(args);

    connect(m_process, &QProcess::readyReadStandardOutput, this, &MediaDownload::onReadyReadStandardOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &MediaDownload::onReadyReadStandardError);
    connect(m_process, &QProcess::finished, this, [this](const int exitCode) { onProcessFinished(exitCode); });
    connect(m_process, &QProcess::errorOccurred, this, [this](const QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
        {
            m_errorMessage = tr("Failed to start the download engine (yt-dlp not found?)");
            setState(DownloadState::Errored);
            emit finished(this);
        }
    });
}

// yt-dlp reports failures as "ERROR: ..." on stderr; keep the last one so the
// user sees the real reason instead of just an exit code.
void Download::MediaDownload::onReadyReadStandardError()
{
    m_stderrBuffer += m_process->readAllStandardError();
    int newlinePos = 0;
    while ((newlinePos = m_stderrBuffer.indexOf('\n')) >= 0)
    {
        const QString line = QString::fromUtf8(m_stderrBuffer.left(newlinePos)).trimmed();
        m_stderrBuffer.remove(0, newlinePos + 1);
        if (line.startsWith(u"ERROR:"))
            m_errorMessage = line.mid(6).trimmed();
    }
}

void Download::MediaDownload::onReadyReadStandardOutput()
{
    m_stdoutBuffer += m_process->readAllStandardOutput();
    int newlinePos = 0;
    while ((newlinePos = m_stdoutBuffer.indexOf('\n')) >= 0)
    {
        const QString line = QString::fromUtf8(m_stdoutBuffer.left(newlinePos)).trimmed();
        m_stdoutBuffer.remove(0, newlinePos + 1);
        if (!line.isEmpty())
            parseLine(line);
    }
}

void Download::MediaDownload::parseLine(const QString &line)
{
    if (line.startsWith(NAME_MARKER))
    {
        const QString title = line.mid(NAME_MARKER.size()).trimmed();
        if (!title.isEmpty() && (title != u"NA"))
        {
            m_params.name = title;
            emit updated(this);
        }
        return;
    }

    if (line.startsWith(INFO_MARKER))
    {
        const QJsonObject obj = QJsonDocument::fromJson(line.mid(INFO_MARKER.size()).toUtf8()).object();
        if (!obj.isEmpty())
        {
            m_params.info = obj;
            emit updated(this);
        }
        return;
    }

    if (line.startsWith(FORMATS_MARKER) || line.startsWith(ALL_FORMATS_MARKER))
    {
        const bool requested = line.startsWith(FORMATS_MARKER);
        const QString json = line.mid(requested ? FORMATS_MARKER.size() : ALL_FORMATS_MARKER.size());
        const QJsonArray array = QJsonDocument::fromJson(json.toUtf8()).array();
        if (requested)
        {
            // A single combined format has no "requested_formats": describe it from the info.
            if (array.isEmpty() && !m_params.info.isEmpty())
            {
                QJsonObject single;
                for (const QString &key : FORMAT_FIELDS.split(u','))
                {
                    if (m_params.info.contains(key))
                        single.insert(key, m_params.info.value(key));
                }
                m_params.requestedFormats = QJsonArray {single};
            }
            else
            {
                m_params.requestedFormats = array;
            }
        }
        else
        {
            m_params.availableFormats = array;
        }
        emit updated(this);
        return;
    }

    if (line.startsWith(DONE_MARKER))
    {
        const QString file = line.mid(DONE_MARKER.size()).trimmed();
        if (!file.isEmpty() && (file != u"NA"))
        {
            m_params.finalFile = Path(file);
            emit updated(this);
        }
        return;
    }

    if (line.startsWith(FILE_MARKER))
    {
        const QString file = line.mid(FILE_MARKER.size()).trimmed();
        if (!file.isEmpty() && (file != u"NA"))
        {
            m_params.contentPath = Path(file).parentPath();
            emit updated(this);
        }
        return;
    }

    if (line.startsWith(STREAMS_MARKER))
    {
        const QStringList parts = line.mid(STREAMS_MARKER.size()).split(u'|');
        if (parts.size() >= 3)
        {
            const auto parseList = [](const QString &text) -> QList<qint64>
            {
                QList<qint64> result;
                const QJsonArray array = QJsonDocument::fromJson(text.toUtf8()).array();
                for (const QJsonValue &v : array)
                    result.append(v.isDouble() ? static_cast<qint64>(v.toDouble()) : -1);
                return result;
            };

            const QList<qint64> exact = parseList(parts.at(0));
            const QList<qint64> approx = parseList(parts.at(1));
            m_streamSizes.clear();
            for (int i = 0; i < std::max(exact.size(), approx.size()); ++i)
            {
                qint64 size = (i < exact.size()) ? exact.at(i) : -1;
                if (size <= 0)
                    size = (i < approx.size()) ? approx.at(i) : -1;
                m_streamSizes.append(size);
            }

            if (m_streamSizes.isEmpty())
            {
                bool ok = false;
                const qint64 single = static_cast<qint64>(parts.at(2).toDouble(&ok));
                m_streamSizes.append(ok ? single : -1);
            }
            m_streamCount = static_cast<int>(m_streamSizes.size());
            m_streamIndex = 0;
            m_doneBytes = 0;
            m_currentFile.clear();

            qint64 sum = 0;
            bool allKnown = true;
            for (const qint64 size : std::as_const(m_streamSizes))
            {
                if (size > 0)
                    sum += size;
                else
                    allKnown = false;
            }
            if (allKnown && (sum > 0))
                m_totalSize = sum;
            emit updated(this);
        }
        return;
    }

    if (line.startsWith(PROGRESS_MARKER))
    {
        const QStringList parts = line.mid(PROGRESS_MARKER.size()).split(u'|');
        if (parts.size() < 9)
            return;

        const auto toNum = [](const QString &s) -> qint64
        {
            bool ok = false;
            const qint64 v = static_cast<qint64>(s.toDouble(&ok));
            return ok ? v : -1;
        };

        const QString status = parts.at(0);
        const qint64 downloaded = toNum(parts.at(1));
        qint64 streamTotal = toNum(parts.at(2));
        if (streamTotal < 0)
            streamTotal = toNum(parts.at(3)); // fall back to the estimate
        const qint64 speed = toNum(parts.at(4));
        const qint64 eta = toNum(parts.at(5));
        const qint64 fragIndex = toNum(parts.at(6));
        const qint64 fragCount = toNum(parts.at(7));
        const QString file = parts.mid(8).join(u'|');

        // A new file name means the previous stream is complete.
        if (!m_currentFile.isEmpty() && (file != m_currentFile))
        {
            const qint64 knownSize = (m_streamIndex < m_streamSizes.size()) ? m_streamSizes.at(m_streamIndex) : -1;
            m_doneBytes += (knownSize > 0) ? knownSize : m_streamLastTotal;
            m_streamIndex = std::min(m_streamIndex + 1, m_streamCount - 1);
        }
        m_currentFile = file;

        qint64 knownSize = (m_streamIndex < m_streamSizes.size()) ? m_streamSizes.at(m_streamIndex) : -1;
        if (knownSize <= 0)
            knownSize = streamTotal;
        m_streamLastTotal = streamTotal;

        // Fraction (0..1) of the current stream.
        double fraction = -1;
        if ((streamTotal > 0) && (downloaded >= 0))
            fraction = static_cast<double>(downloaded) / static_cast<double>(streamTotal);
        else if ((fragCount > 0) && (fragIndex >= 0))
            fraction = static_cast<double>(fragIndex) / static_cast<double>(fragCount);

        bool sizesKnown = !m_streamSizes.isEmpty();
        for (const qint64 size : std::as_const(m_streamSizes))
            sizesKnown = sizesKnown && (size > 0);

        if (sizesKnown && (m_totalSize > 0) && (downloaded >= 0))
        {
            m_downloadedSize = std::min(m_doneBytes + downloaded, m_totalSize);
            m_progress = static_cast<int>((m_downloadedSize * 100) / m_totalSize);
        }
        else if (fraction >= 0)
        {
            // Sizes unknown (live/fragmented streams): estimate from the stream fractions.
            m_progress = static_cast<int>(((m_streamIndex + std::min(fraction, 1.0)) * 100.0) / m_streamCount);
            if (downloaded >= 0)
                m_downloadedSize = m_doneBytes + downloaded;
            if (m_streamCount == 1)
                m_totalSize = knownSize;
        }

        m_downloadSpeed = (speed >= 0) ? speed : 0;
        m_eta = (eta >= 0) ? static_cast<int>(eta) : -1;

        // Only the last stream finishing means we are done and merging.
        if ((status == u"finished") && (m_streamIndex >= (m_streamCount - 1)))
            setState(DownloadState::Moving);
        else
            setState(DownloadState::Downloading);

        emit updated(this);
        return;
    }
}

void Download::MediaDownload::onProcessFinished(const int exitCode)
{
    if (m_state == DownloadState::Stopped)
        return; // user-initiated stop already handled

    if (exitCode == 0)
    {
        m_progress = 100;
        if (m_totalSize > 0)
            m_downloadedSize = m_totalSize;
        m_downloadSpeed = 0;
        m_eta = 0;
        m_params.completedOn = QDateTime::currentDateTime();
        m_errorMessage.clear();
        setState(DownloadState::Completed);
    }
    else
    {
        if (m_errorMessage.isEmpty())
            m_errorMessage = tr("yt-dlp exited with code %1").arg(exitCode);
        setState(DownloadState::Errored);
    }
    emit finished(this);
}
