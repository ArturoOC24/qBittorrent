#include "mediadownload.h"

#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>

#include "base/global.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    // Machine-readable markers injected into yt-dlp's output so we can tell our
    // progress/name lines apart from everything else it prints.
    const QString PROGRESS_MARKER = u"QBTDL|"_s;
    const QString NAME_MARKER = u"QBTNAME|"_s;
    const QString FILE_MARKER = u"QBTFILE|"_s;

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
        {u"contentPath"_s, contentPath.toString()}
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
    return params;
}

Download::MediaDownload::MediaDownload(MediaDownloadParams params, Path enginePath, QObject *parent)
    : QObject(parent)
    , m_params {std::move(params)}
    , m_enginePath {std::move(enginePath)}
    , m_addedTime {QDateTime::currentDateTime()}
{
    if (m_params.name.isEmpty())
        m_params.name = m_params.url;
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
QDateTime Download::MediaDownload::addedTime() const { return m_addedTime; }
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
    buildProcess();
    m_errorMessage.clear();
    setState(DownloadState::Downloading);
    m_process->start(QIODevice::ReadOnly);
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
    m_process->setProgram(m_enginePath.toString());

    // Make yt-dlp print UTF-8 so titles with non-ASCII characters survive the pipe.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"PYTHONUTF8"_s, u"1"_s);
    env.insert(u"PYTHONIOENCODING"_s, u"utf-8"_s);
    m_process->setProcessEnvironment(env);

    QStringList args;
    if (m_fresh)
        args << u"--no-continue"_s << u"--force-overwrites"_s;
    m_fresh = false;
    args << u"--encoding"_s << u"utf-8"_s << u"--no-colors"_s << u"--newline"_s << u"--no-playlist"_s;
    // Machine-readable progress on every update.
    args << u"--progress-template"_s
         << (u"download:"_s + PROGRESS_MARKER
             + u"%(progress.status)s|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|%(progress.total_bytes_estimate)s|%(progress.speed)s|%(progress.eta)s"_s);
    // Print the resolved title once, before the download starts.
    args << u"--print"_s << (u"before_dl:"_s + NAME_MARKER + u"%(title)s"_s);
    // ... and the resolved output file, from which the per-download folder is derived.
    args << u"--print"_s << (u"before_dl:"_s + FILE_MARKER + u"%(filename)s"_s);
    args << u"--write-thumbnail"_s;
    // Output template + paths. yt-dlp downloads into "temp" then moves to "home"
    // on completion, which maps directly onto the incomplete/completed folders.
    args << u"-o"_s << u"%(title)s [%(id)s]/%(title)s [%(id)s].%(ext)s"_s;
    args << u"-P"_s << (u"home:"_s + m_params.savePath.toString());
    if (!m_params.tempPath.isEmpty())
        args << u"-P"_s << (u"temp:"_s + m_params.tempPath.toString());
    if (!m_params.format.isEmpty())
        args << u"-f"_s << m_params.format;
    args << m_params.url;

    m_process->setArguments(args);

    connect(m_process, &QProcess::readyReadStandardOutput, this, &MediaDownload::onReadyReadStandardOutput);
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

    if (line.startsWith(PROGRESS_MARKER))
    {
        const QStringList parts = line.mid(PROGRESS_MARKER.size()).split(u'|');
        if (parts.size() < 6)
            return;

        const auto toNum = [](const QString &s) -> qint64
        {
            bool ok = false;
            const qint64 v = static_cast<qint64>(s.toDouble(&ok));
            return ok ? v : -1;
        };

        const QString status = parts.at(0);
        const qint64 downloaded = toNum(parts.at(1));
        qint64 total = toNum(parts.at(2));
        if (total < 0)
            total = toNum(parts.at(3)); // fall back to the estimate
        const qint64 speed = toNum(parts.at(4));
        const qint64 eta = toNum(parts.at(5));

        if (downloaded >= 0)
            m_downloadedSize = downloaded;
        m_totalSize = total;
        m_downloadSpeed = (speed >= 0) ? speed : 0;
        m_eta = (eta >= 0) ? static_cast<int>(eta) : -1;
        if ((total > 0) && (downloaded >= 0))
            m_progress = static_cast<int>((downloaded * 100) / total);

        if (status == u"finished")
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
