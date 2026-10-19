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

#include "gallerydlengine.h"

#include <algorithm>

#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

using namespace Qt::Literals::StringLiterals;

#define SETTINGS_KEY(name) (u"MediaDownload/GalleryDl/" name)

namespace
{
    const QString START_MARKER = u"QBTSTART|"_s;
    const QString FILE_MARKER = u"QBTGDL|"_s;
    const QString SKIP_MARKER = u"QBTSKIP|"_s;
    const QString PROGRESS_MARKER = u"QBTPRG|"_s;
    const QString COUNT_MARKER = u"QBTCOUNT|"_s;
    // Large galleries are listed up to this many files when probing.
    const int PROBE_FILE_LIMIT = 2000;
    // gallery-dl prints progress for every received chunk: refresh at most this often.
    const qint64 PROGRESS_INTERVAL_MS = 400;

    // gallery-dl's own output (start/success/skip/progress) turned into
    // machine-readable lines; progress goes to standard error.
    QString outputModeOption()
    {
        return u"output.mode={\"start\":\"QBTSTART|{}\\n\",\"success\":\"QBTGDL|{}\\n\",\"skip\":\"QBTSKIP|{}\\n\","
            "\"progress\":\"QBTPRG|{0}|{1}\\n\",\"progress-total\":\"QBTPRG|{0}|{1}|{2}|{3}\\n\"}"_s;
    }

    // gallery-dl's formatted sizes: "512", "12.34k", "1.10G" (decimal units).
    qint64 parseSize(const QString &text)
    {
        QString value = text.trimmed();
        if (value.endsWith(u'B'))
            value.chop(1);
        if (value.isEmpty())
            return -1;
        double factor = 1;
        switch (value.back().toUpper().toLatin1())
        {
        case 'K': factor = 1e3; break;
        case 'M': factor = 1e6; break;
        case 'G': factor = 1e9; break;
        case 'T': factor = 1e12; break;
        default: break;
        }
        if (factor > 1)
            value.chop(1);
        bool ok = false;
        const double number = value.toDouble(&ok);
        return ok ? static_cast<qint64>(number * factor) : -1;
    }

    // gallery-dl downloads one file at a time and reports its byte progress:
    // overall progress is (finished files + fraction of the current one) /
    // files in the gallery, and sizes add up the finished files.
    class GalleryDlSession final : public Download::EngineSession
    {
    public:
        bool parseOutput(const QString &line, Download::MediaDownloadParams &params, Download::TransferStats &stats) override;
        LineResult parseErrorOutput(const QString &line, Download::MediaDownloadParams &params, Download::TransferStats &stats) override;

    private:
        void updateOverall(const Download::MediaDownloadParams &params, Download::TransferStats &stats) const;

        qint64 m_doneBytes = 0;          // finished files of this run
        qint64 m_currentBytes = 0;       // received of the current file
        qint64 m_currentTotal = -1;      // size of the current file, -1 if unknown
        qint64 m_speed = 0;
        QDateTime m_lastProgressUpdate;
    };

    void GalleryDlSession::updateOverall(const Download::MediaDownloadParams &params, Download::TransferStats &stats) const
    {
        if (stats.fileCount < 0)
            stats.fileCount = params.info.value(u"fileCount"_s).toInt(-1);
        const qint64 knownTotal = static_cast<qint64>(params.info.value(u"totalSize"_s).toDouble(-1));

        stats.downloadedSize = m_doneBytes + m_currentBytes;
        stats.downloadSpeed = m_speed;

        const double fraction = (m_currentTotal > 0) ? std::min(1.0, static_cast<double>(m_currentBytes) / m_currentTotal) : 0.0;
        if (knownTotal > 0)
        {
            stats.totalSize = knownTotal;
            stats.progress = static_cast<int>(std::min<qint64>(100, (stats.downloadedSize * 100) / knownTotal));
        }
        else if (stats.fileCount > 0)
        {
            stats.progress = std::min(100, static_cast<int>(((stats.filesDone + fraction) * 100.0) / stats.fileCount));
            // Estimate from the average file so far.
            const double filesSoFar = stats.filesDone + fraction;
            if (filesSoFar > 0)
                stats.totalSize = static_cast<qint64>((stats.downloadedSize / filesSoFar) * stats.fileCount);
        }
        else
        {
            // Unknown number of files: show the current file's progress.
            stats.progress = static_cast<int>(fraction * 100);
            stats.totalSize = (m_currentTotal > 0) ? (m_doneBytes + m_currentTotal) : -1;
        }

        stats.eta = ((stats.totalSize > 0) && (m_speed > 0))
            ? static_cast<int>(std::max<qint64>(0, stats.totalSize - stats.downloadedSize) / m_speed) : -1;
    }

    bool GalleryDlSession::parseOutput(const QString &line, Download::MediaDownloadParams &params, Download::TransferStats &stats)
    {
        if (line.startsWith(COUNT_MARKER))
        {
            bool ok = false;
            const int count = line.mid(COUNT_MARKER.size()).trimmed().toInt(&ok);
            if (!ok || (count <= 0) || (stats.fileCount > 0))
                return false;
            stats.fileCount = count;
            updateOverall(params, stats);
            return true;
        }

        if (line.startsWith(START_MARKER))
        {
            const Path file {line.mid(START_MARKER.size()).trimmed()};
            if (file.isEmpty())
                return false;
            if (params.contentPath.isEmpty())
                params.contentPath = file.parentPath();
            // Until the gallery's real title is known (see MediaDownload::applyProbe).
            if ((params.name == params.url) && !params.info.contains(u"title"_s))
                params.name = params.contentPath.filename();
            m_currentBytes = 0;
            m_currentTotal = -1;
            updateOverall(params, stats);
            return true;
        }

        const bool done = line.startsWith(FILE_MARKER);
        const bool skipped = line.startsWith(SKIP_MARKER);
        if (!done && !skipped)
            return false;

        const Path file {line.mid(done ? FILE_MARKER.size() : SKIP_MARKER.size()).trimmed()};
        if (file.isEmpty())
            return false;

        if (params.contentPath.isEmpty())
            params.contentPath = file.parentPath();
        params.finalFile = file;
        if ((params.name == params.url) && !params.info.contains(u"title"_s))
            params.name = params.contentPath.filename();

        ++stats.filesDone;
        m_doneBytes += QFileInfo(file.data()).size();
        m_currentBytes = 0;
        m_currentTotal = -1;
        updateOverall(params, stats);
        return true;
    }

    // "QBTPRG|received|speed" or "QBTPRG|received|speed|size|percent".
    Download::EngineSession::LineResult GalleryDlSession::parseErrorOutput(const QString &line
        , Download::MediaDownloadParams &params, Download::TransferStats &stats)
    {
        const qsizetype markerPos = line.indexOf(PROGRESS_MARKER);
        if (markerPos < 0)
            return LineResult::Ignored;

        const QStringList parts = line.mid(markerPos + PROGRESS_MARKER.size()).split(u'|');
        if (parts.size() < 2)
            return LineResult::Consumed;

        m_currentBytes = std::max<qint64>(0, parseSize(parts.at(0)));
        m_speed = std::max<qint64>(0, parseSize(parts.at(1)));
        if (parts.size() >= 3)
            m_currentTotal = parseSize(parts.at(2));

        const QDateTime now = QDateTime::currentDateTimeUtc();
        if (m_lastProgressUpdate.isValid() && (m_lastProgressUpdate.msecsTo(now) < PROGRESS_INTERVAL_MS))
            return LineResult::Consumed;
        m_lastProgressUpdate = now;
        updateOverall(params, stats);
        return LineResult::Changed;
    }

    QString capitalized(const QString &text)
    {
        return text.isEmpty() ? text : (text.left(1).toUpper() + text.mid(1));
    }

    // gallery-dl metadata uses different keys per site: take the first present.
    QString firstString(const QJsonObject &obj, std::initializer_list<QString> keys)
    {
        for (const QString &key : keys)
        {
            const QJsonValue value = obj.value(key);
            if (value.isString() && !value.toString().isEmpty())
                return value.toString();
            if (value.isObject())
            {
                const QString name = value.toObject().value(u"name"_s).toString();
                if (!name.isEmpty())
                    return name;
            }
            if (value.isDouble())
                return QString::number(value.toVariant().toLongLong());
        }
        return {};
    }
}

Download::GalleryDlEngine::GalleryDlEngine(const SharedEngineSettings *shared, Path archiveFile)
    : Engine(shared)
    , m_archiveFile {std::move(archiveFile)}
    , m_executable {SETTINGS_KEY(u"Executable"_s)}
    , m_filenameFormat {SETTINGS_KEY(u"FilenameFormat"_s)}
    , m_useArchive {SETTINGS_KEY(u"UseArchive"_s)}
    , m_retries {SETTINGS_KEY(u"Retries"_s)}
    , m_autoRetries {SETTINGS_KEY(u"AutoRetries"_s)}
    , m_sleepSeconds {SETTINGS_KEY(u"SleepSeconds"_s)}
    , m_ugoiraFormat {SETTINGS_KEY(u"UgoiraFormat"_s)}
    , m_preferredSites {SETTINGS_KEY(u"PreferredSites"_s)}
    , m_extraArguments {SETTINGS_KEY(u"ExtraArguments"_s)}
    , m_maxActiveDownloads {SETTINGS_KEY(u"MaxActiveDownloads"_s)}
    , m_maxActivePerSite {SETTINGS_KEY(u"MaxActivePerSite"_s)}
{
}

QString Download::GalleryDlEngine::defaultPreferredSites()
{
    // "name.*" matches the site on any domain ending (bunkr.cr, bunkr.si...).
    return u"danbooru.donmai.us, gelbooru.com, safebooru.org, yande.re, konachan.*, e621.net, e926.net, pixiv.net, "
        "deviantart.com, artstation.com, imgur.com, flickr.com, tumblr.com, kemono.*, coomer.*, "
        "nhentai.net, e-hentai.org, exhentai.org, hitomi.la, mangadex.org, pinterest.*, newgrounds.com, "
        "furaffinity.net, inkbunny.net, weibo.com, bsky.app, catbox.moe, bunkr.*, bunkrr.*, cyberdrop.*, "
        "pixeldrain.com, gofile.io, erome.com, imgbox.com, imagebam.com, postimg.cc, saint2.*, "
        "sankakucomplex.com, rule34.xxx, realbooru.com, zerochan.net, wallhaven.cc, behance.net, "
        "vsco.co, imagefap.com, nijie.info, fanbox.cc, fantia.jp, skeb.jp, misskey.io, mastodon.social"_s;
}

namespace
{
    // The list shipped by older versions as the whole (editable) setting.
    const QString OLD_DEFAULT_SITES = u"danbooru.donmai.us, gelbooru.com, safebooru.org, yande.re, konachan.com, e621.net, pixiv.net, "
        "deviantart.com, artstation.com, imgur.com, flickr.com, tumblr.com, kemono.su, kemono.cr, coomer.su, "
        "nhentai.net, e-hentai.org, exhentai.org, hitomi.la, mangadex.org, pinterest.com, newgrounds.com, "
        "furaffinity.net, inkbunny.net, weibo.com, bsky.app, catbox.moe"_s;

    // "example.com" matches it and its sub-domains; "example.*" also matches
    // any domain ending (example.net, cdn.example.co.uk).
    bool hostMatches(const QString &host, QString site)
    {
        site = site.trimmed().toLower();
        if (site.isEmpty())
            return false;
        if (site.endsWith(u".*"))
        {
            // The name's labels, followed by at least one more label.
            const QStringList name = site.chopped(2).split(u'.');
            const QStringList labels = host.split(u'.');
            for (qsizetype i = 0; (i + name.size()) < labels.size(); ++i)
            {
                if (labels.mid(i, name.size()) == name)
                    return true;
            }
            return false;
        }
        return (host == site) || host.endsWith(u'.' + site);
    }
}

Download::GalleryDlOptions Download::GalleryDlEngine::options() const
{
    GalleryDlOptions o;
    o.executable = m_executable.get();
    o.filenameFormat = m_filenameFormat.get();
    o.useArchive = m_useArchive.get(true);
    o.retries = m_retries.get(4);
    o.autoRetries = m_autoRetries.get(3);
    o.sleepSeconds = m_sleepSeconds.get(0);
    o.ugoiraFormat = m_ugoiraFormat.get();
    o.preferredSites = m_preferredSites.get();
    if (o.preferredSites.simplified() == OLD_DEFAULT_SITES.simplified())
        o.preferredSites.clear(); // migrate: the defaults are built in now
    o.extraArguments = m_extraArguments.get();
    o.maxActiveDownloads = m_maxActiveDownloads.get(0);
    o.maxActivePerSite = m_maxActivePerSite.get(1);
    return o;
}

void Download::GalleryDlEngine::setOptions(const GalleryDlOptions &o)
{
    m_executable = o.executable;
    m_filenameFormat = o.filenameFormat;
    m_useArchive = o.useArchive;
    m_retries = o.retries;
    m_autoRetries = o.autoRetries;
    m_sleepSeconds = o.sleepSeconds;
    m_ugoiraFormat = o.ugoiraFormat;
    m_preferredSites = o.preferredSites;
    m_extraArguments = o.extraArguments;
    m_commandResolved = false;
    m_maxActiveDownloads = o.maxActiveDownloads;
    m_maxActivePerSite = o.maxActivePerSite;
}

Download::EngineType Download::GalleryDlEngine::type() const
{
    return EngineType::GalleryDl;
}

QString Download::GalleryDlEngine::displayName() const
{
    return u"gallery-dl"_s;
}

Download::EngineCommand Download::GalleryDlEngine::command() const
{
    const Path configured = m_executable.get();
    if (m_commandResolved && (configured == m_cachedFor))
        return m_cachedCommand;

    m_cachedFor = configured;
    m_commandResolved = true;
    m_cachedCommand = {};

    if (const QString program = findExecutable(configured, u"gallery-dl"_s); !program.isEmpty())
    {
        // A configured *.py script runs through Python.
        if (program.endsWith(u".py", Qt::CaseInsensitive))
            m_cachedCommand = {u"python"_s, {program}};
        else
            m_cachedCommand = {program, {}};
        return m_cachedCommand;
    }
    if (!configured.isEmpty())
        return m_cachedCommand;

    // Installed as a Python package only ("pip install gallery-dl").
    for (const QString &python : {u"python"_s, u"py"_s, u"python3"_s})
    {
        const QString pythonPath = QStandardPaths::findExecutable(python);
        if (pythonPath.isEmpty())
            continue;
        QProcess check;
        check.start(pythonPath, {u"-c"_s, u"import gallery_dl"_s});
        if (check.waitForFinished(5000) && (check.exitStatus() == QProcess::NormalExit) && (check.exitCode() == 0))
        {
            m_cachedCommand = {pythonPath, {u"-m"_s, u"gallery_dl"_s}};
            break;
        }
    }
    return m_cachedCommand;
}

QStringList Download::GalleryDlEngine::downloadArguments(const MediaDownloadParams &params, const bool restart) const
{
    const GalleryDlOptions o = options();

    QStringList args {u"--no-colors"_s, u"--no-input"_s};
    // Keep partial files (.part) so an interrupted file continues where it
    // stopped on the next run instead of starting over.
    args << u"-o"_s << u"downloader.part=true"_s;
    // gallery-dl creates its own sub-folders (site/gallery) under the base folder.
    args << u"-d"_s << (params.tempPath.isEmpty() ? params.savePath : params.tempPath).toString();
    // Machine-readable start/finish/skip lines and live byte progress.
    args << u"-o"_s << u"output.shorten=false"_s << u"-o"_s << outputModeOption();
    args << u"-o"_s << u"downloader.progress=0.5"_s;
    // Number of files of the gallery, when the site's metadata has it.
    args << u"--Print"_s << (u"prepare:"_s + COUNT_MARKER + u"{count}"_s);
    if (restart)
        args << u"--no-skip"_s;
    if (!o.filenameFormat.trimmed().isEmpty())
        args << u"-f"_s << o.filenameFormat.trimmed();
    if (o.useArchive && !restart)
        args << u"--download-archive"_s << m_archiveFile.toString();
    if (o.retries != 4)
        args << u"-R"_s << QString::number(o.retries);
    if (o.sleepSeconds > 0)
        args << u"--sleep"_s << QString::number(o.sleepSeconds);
    if (!o.ugoiraFormat.isEmpty())
        args << u"--ugoira"_s << o.ugoiraFormat;
    if (!params.selection.isEmpty())
        args << u"--range"_s << params.selection;
    args << sharedArguments(true);
    if (!o.extraArguments.trimmed().isEmpty())
        args << QProcess::splitCommand(o.extraArguments);
    args << u"--"_s << params.url;
    return args;
}

std::unique_ptr<Download::EngineSession> Download::GalleryDlEngine::createSession() const
{
    return std::make_unique<GalleryDlSession>();
}

QStringList Download::GalleryDlEngine::probeArguments(const QString &url) const
{
    return QStringList {u"--no-colors"_s, u"--no-input"_s, u"-j"_s, u"--range"_s, u"1-%1"_s.arg(PROBE_FILE_LIMIT)}
        + sharedArguments(false) + QStringList {u"--"_s, url};
}

// `gallery-dl -j` prints a JSON list of messages: [2, {directory metadata}]
// for each folder, [3, url, {file metadata}] for each file and
// [-1, {error, message}] on errors.
Download::ProbeResult Download::GalleryDlEngine::parseProbe(const QByteArray &output, const int exitCode) const
{
    Q_UNUSED(exitCode);

    ProbeResult result;
    const QJsonArray messages = QJsonDocument::fromJson(output).array();
    QJsonObject directory;
    for (const QJsonValue &value : messages)
    {
        const QJsonArray message = value.toArray();
        if (message.isEmpty())
            continue;

        switch (message.at(0).toInt())
        {
        case -1:
            result.error = message.at(1).toObject().value(u"message"_s).toString();
            break;
        case 2:
            if (directory.isEmpty())
                directory = message.at(1).toObject();
            break;
        case 3:
            {
                const QString url = message.at(1).toString();
                const QJsonObject meta = message.at(2).toObject();
                if (directory.isEmpty())
                    directory = meta;
                const QString extension = meta.value(u"extension"_s).toString();
                QString name = meta.value(u"filename"_s).toString();
                if (!extension.isEmpty())
                    name += u'.' + extension;
                qint64 size = meta.value(u"file_size"_s).toVariant().toLongLong();
                if (size <= 0)
                    size = meta.value(u"size"_s).toVariant().toLongLong();
                const int width = meta.value(u"width"_s).toInt(meta.value(u"image_width"_s).toInt());
                const int height = meta.value(u"height"_s).toInt(meta.value(u"image_height"_s).toInt());
                QString preview = firstString(meta, {u"preview_file_url"_s, u"preview_url"_s, u"thumbnail"_s, u"sample_url"_s});
                static const QStringList images {u"jpg"_s, u"jpeg"_s, u"png"_s, u"gif"_s, u"webp"_s};
                if (preview.isEmpty() && images.contains(extension.toLower()))
                    preview = url;
                QJsonObject entry {
                    {u"index"_s, static_cast<int>(result.entries.size() + 1)},
                    {u"name"_s, name},
                    {u"url"_s, url},
                    {u"extension"_s, extension},
                    {u"preview"_s, preview}
                };
                if (size > 0)
                    entry.insert(u"size"_s, static_cast<double>(size));
                if ((width > 0) && (height > 0))
                    entry.insert(u"resolution"_s, u"%1x%2"_s.arg(width).arg(height));
                result.entries.append(entry);
            }
            break;
        default:
            break;
        }
    }

    if (result.entries.isEmpty())
        return result;

    result.ok = true;
    result.fileCount = static_cast<int>(result.entries.size());
    const QString site = capitalized(directory.value(u"category"_s).toString());
    QString title = firstString(directory, {u"title"_s, u"gallery_title"_s, u"album_name"_s, u"album"_s, u"gallery"_s, u"search_tags"_s, u"tags"_s
        , u"user"_s, u"artist"_s, u"author"_s, u"username"_s, u"id"_s});
    if (title.size() > 120)
        title = title.left(120) + u"..."_s;
    result.title = title.isEmpty() ? site : (site.isEmpty() ? title : (site + u" - " + title));
    result.thumbnailUrl = result.entries.first().toObject().value(u"preview"_s).toString();
    result.info = {
        {u"title"_s, result.title},
        {u"extractor_key"_s, site},
        {u"uploader"_s, firstString(directory, {u"user"_s, u"artist"_s, u"author"_s, u"uploader"_s, u"username"_s})},
        {u"fileCount"_s, result.fileCount}
    };
    return result;
}

QString Download::GalleryDlEngine::errorFromLine(const QString &line) const
{
    // "[extractor][error] message"
    static const QRegularExpression errorRegex {u"^\\[[^\\]]*\\]\\[error\\]\\s*(.*)$"_s};
    const QRegularExpressionMatch match = errorRegex.match(line);
    return match.hasMatch() ? match.captured(1) : QString();
}

bool Download::GalleryDlEngine::prefersUrl(const QUrl &url) const
{
    const QString host = url.host().toLower();
    if (host.isEmpty())
        return false;

    const QString sites = defaultPreferredSites() + u',' + options().preferredSites;
    for (const QString &site : sites.split(u',', Qt::SkipEmptyParts))
    {
        if (hostMatches(host, site))
            return true;
    }
    return false;
}

bool Download::GalleryDlEngine::isFailedFileLine(const QString &line) const
{
    // "[download][error] Failed to download <file>"
    return line.contains(u"][error] Failed to download"_s);
}

int Download::GalleryDlEngine::autoRetryAttempts() const
{
    return std::max(0, m_autoRetries.get(3));
}

bool Download::GalleryDlEngine::movesCompletedFiles() const
{
    return false;
}

QStringList Download::GalleryDlEngine::updateArguments() const
{
    // gallery-dl can only check for updates ("-U"); updating depends on how
    // it was installed.
    return {u"--update-check"_s};
}

int Download::GalleryDlEngine::maxActiveDownloads() const
{
    return m_maxActiveDownloads.get(0);
}

int Download::GalleryDlEngine::maxActivePerSite() const
{
    return m_maxActivePerSite.get(1);
}
