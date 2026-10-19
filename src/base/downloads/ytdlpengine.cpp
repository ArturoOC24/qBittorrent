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

#include "ytdlpengine.h"

#include <algorithm>

#include <QJsonDocument>
#include <QProcess>
#include <QUrl>

using namespace Qt::Literals::StringLiterals;

#define SETTINGS_KEY(name) (u"MediaDownload/" name)

namespace
{
    // Machine-readable markers injected into yt-dlp's output so our lines can be
    // told apart from everything else it prints.
    const QString PROGRESS_MARKER = u"QBTDL|"_s;
    const QString NAME_MARKER = u"QBTNAME|"_s;
    const QString FILE_MARKER = u"QBTFILE|"_s;
    const QString STREAMS_MARKER = u"QBTSTREAMS|"_s;
    const QString INFO_MARKER = u"QBTINFO|"_s;
    const QString FORMATS_MARKER = u"QBTFMTS|"_s;
    const QString ALL_FORMATS_MARKER = u"QBTALL|"_s;
    const QString DONE_MARKER = u"QBTDONE|"_s;

    const QString DEFAULT_NAME_TEMPLATE = u"%(title)s [%(id)s]"_s;

    qint64 toNumber(const QString &text)
    {
        bool ok = false;
        const auto value = static_cast<qint64>(text.toDouble(&ok));
        return ok ? value : -1;
    }

    bool isValue(const QString &text)
    {
        return !text.isEmpty() && (text != u"NA");
    }

    // Tracks one yt-dlp run. yt-dlp fetches video and audio as separate
    // streams, one after another, and reports progress per stream; this
    // stitches them into one overall progress.
    class YtDlpSession final : public Download::EngineSession
    {
    public:
        bool parseOutput(const QString &line, Download::MediaDownloadParams &params, Download::TransferStats &stats) override;

    private:
        bool parseStreams(const QString &payload, Download::TransferStats &stats);
        bool parseProgress(const QString &payload, Download::TransferStats &stats);

        QList<qint64> m_streamSizes;  // announced size of each stream, -1 if unknown
        int m_streamCount = 1;
        int m_streamIndex = 0;
        qint64 m_doneBytes = 0;       // bytes of the streams already finished
        QString m_currentFile;
        qint64 m_lastStreamTotal = -1;
    };

    bool YtDlpSession::parseOutput(const QString &line, Download::MediaDownloadParams &params, Download::TransferStats &stats)
    {
        if (line.startsWith(PROGRESS_MARKER))
            return parseProgress(line.mid(PROGRESS_MARKER.size()), stats);

        if (line.startsWith(NAME_MARKER))
        {
            const QString title = line.mid(NAME_MARKER.size()).trimmed();
            if (!isValue(title))
                return false;
            params.name = title;
            return true;
        }

        if (line.startsWith(INFO_MARKER))
        {
            const QJsonObject obj = QJsonDocument::fromJson(line.mid(INFO_MARKER.size()).toUtf8()).object();
            if (obj.isEmpty())
                return false;
            params.info = obj;
            return true;
        }

        if (line.startsWith(FORMATS_MARKER))
        {
            const QJsonArray array = QJsonDocument::fromJson(line.mid(FORMATS_MARKER.size()).toUtf8()).array();
            // A single combined format has no "requested_formats": describe it from the info.
            params.requestedFormats = (array.isEmpty() && !params.info.isEmpty())
                ? QJsonArray {Download::pickFields(params.info, Download::YtDlpEngine::formatKeys())}
                : array;
            return true;
        }

        if (line.startsWith(ALL_FORMATS_MARKER))
        {
            params.availableFormats = QJsonDocument::fromJson(line.mid(ALL_FORMATS_MARKER.size()).toUtf8()).array();
            return true;
        }

        if (line.startsWith(DONE_MARKER))
        {
            const QString file = line.mid(DONE_MARKER.size()).trimmed();
            if (!isValue(file))
                return false;
            params.finalFile = Path(file);
            return true;
        }

        if (line.startsWith(FILE_MARKER))
        {
            const QString file = line.mid(FILE_MARKER.size()).trimmed();
            if (!isValue(file))
                return false;
            params.contentPath = Path(file).parentPath();
            return true;
        }

        if (line.startsWith(STREAMS_MARKER))
            return parseStreams(line.mid(STREAMS_MARKER.size()), stats);

        return false;
    }

    bool YtDlpSession::parseStreams(const QString &payload, Download::TransferStats &stats)
    {
        const QStringList parts = payload.split(u'|');
        if (parts.size() < 3)
            return false;

        const auto parseList = [](const QString &text)
        {
            QList<qint64> result;
            for (const QJsonValue &value : QJsonDocument::fromJson(text.toUtf8()).array())
                result.append(value.isDouble() ? static_cast<qint64>(value.toDouble()) : -1);
            return result;
        };

        const QList<qint64> exact = parseList(parts.at(0));
        const QList<qint64> approx = parseList(parts.at(1));
        m_streamSizes.clear();
        for (qsizetype i = 0; i < std::max(exact.size(), approx.size()); ++i)
        {
            qint64 size = (i < exact.size()) ? exact.at(i) : -1;
            if (size <= 0)
                size = (i < approx.size()) ? approx.at(i) : -1;
            m_streamSizes.append(size);
        }
        if (m_streamSizes.isEmpty())
            m_streamSizes.append(toNumber(parts.at(2)));

        m_streamCount = static_cast<int>(m_streamSizes.size());
        m_streamIndex = 0;
        m_doneBytes = 0;
        m_currentFile.clear();

        const bool allKnown = std::ranges::all_of(m_streamSizes, [](const qint64 size) { return size > 0; });
        if (allKnown)
        {
            qint64 sum = 0;
            for (const qint64 size : std::as_const(m_streamSizes))
                sum += size;
            stats.totalSize = sum;
        }
        return true;
    }

    bool YtDlpSession::parseProgress(const QString &payload, Download::TransferStats &stats)
    {
        const QStringList parts = payload.split(u'|');
        if (parts.size() < 9)
            return false;

        const QString status = parts.at(0);
        const qint64 downloaded = toNumber(parts.at(1));
        qint64 streamTotal = toNumber(parts.at(2));
        if (streamTotal < 0)
            streamTotal = toNumber(parts.at(3)); // fall back to the estimate
        const qint64 speed = toNumber(parts.at(4));
        const qint64 eta = toNumber(parts.at(5));
        const qint64 fragmentIndex = toNumber(parts.at(6));
        const qint64 fragmentCount = toNumber(parts.at(7));
        const QString file = parts.mid(8).join(u'|');

        // A new file name means the previous stream is complete.
        if (!m_currentFile.isEmpty() && (file != m_currentFile))
        {
            const qint64 knownSize = (m_streamIndex < m_streamSizes.size()) ? m_streamSizes.at(m_streamIndex) : -1;
            m_doneBytes += (knownSize > 0) ? knownSize : std::max<qint64>(0, m_lastStreamTotal);
            m_streamIndex = std::min(m_streamIndex + 1, m_streamCount - 1);
        }
        m_currentFile = file;
        m_lastStreamTotal = streamTotal;

        // Fraction (0..1) of the current stream.
        double fraction = -1;
        if ((streamTotal > 0) && (downloaded >= 0))
            fraction = static_cast<double>(downloaded) / static_cast<double>(streamTotal);
        else if ((fragmentCount > 0) && (fragmentIndex >= 0))
            fraction = static_cast<double>(fragmentIndex) / static_cast<double>(fragmentCount);

        const bool sizesKnown = !m_streamSizes.isEmpty()
            && std::ranges::all_of(m_streamSizes, [](const qint64 size) { return size > 0; });
        if (sizesKnown && (stats.totalSize > 0) && (downloaded >= 0))
        {
            stats.downloadedSize = std::min(m_doneBytes + downloaded, stats.totalSize);
            stats.progress = static_cast<int>((stats.downloadedSize * 100) / stats.totalSize);
        }
        else if (fraction >= 0)
        {
            // Sizes unknown (live/fragmented streams): estimate from the stream fractions.
            stats.progress = static_cast<int>(((m_streamIndex + std::min(fraction, 1.0)) * 100.0) / m_streamCount);
            if (downloaded >= 0)
                stats.downloadedSize = m_doneBytes + downloaded;
            if (m_streamCount == 1)
                stats.totalSize = streamTotal;
        }

        stats.downloadSpeed = std::max<qint64>(0, speed);
        stats.eta = (eta >= 0) ? static_cast<int>(eta) : -1;
        // Only the last stream finishing means the data is complete (merging follows).
        stats.finishing = (status == u"finished") && (m_streamIndex >= (m_streamCount - 1));
        return true;
    }
}

Download::YtDlpEngine::YtDlpEngine(const SharedEngineSettings *shared)
    : Engine(shared)
    , m_executable {SETTINGS_KEY(u"EnginePath"_s)}
    , m_ffmpegPath {SETTINGS_KEY(u"FfmpegPath"_s)}
    , m_defaultFormat {SETTINGS_KEY(u"DefaultFormat"_s)}
    , m_filenameTemplate {SETTINGS_KEY(u"FilenameTemplate"_s)}
    , m_mergeFormat {SETTINGS_KEY(u"MergeFormat"_s)}
    , m_extractAudio {SETTINGS_KEY(u"ExtractAudio"_s)}
    , m_audioFormat {SETTINGS_KEY(u"AudioFormat"_s)}
    , m_writeSubs {SETTINGS_KEY(u"WriteSubs"_s)}
    , m_writeAutoSubs {SETTINGS_KEY(u"WriteAutoSubs"_s)}
    , m_subLangs {SETTINGS_KEY(u"SubLangs"_s)}
    , m_embedSubs {SETTINGS_KEY(u"EmbedSubs"_s)}
    , m_embedThumbnail {SETTINGS_KEY(u"EmbedThumbnail"_s)}
    , m_embedMetadata {SETTINGS_KEY(u"EmbedMetadata"_s)}
    , m_embedChapters {SETTINGS_KEY(u"EmbedChapters"_s)}
    , m_writeThumbnail {SETTINGS_KEY(u"WriteThumbnail"_s)}
    , m_sponsorBlock {SETTINGS_KEY(u"SponsorBlock"_s)}
    , m_concurrentFragments {SETTINGS_KEY(u"ConcurrentFragments"_s)}
    , m_extraArguments {SETTINGS_KEY(u"ExtraArguments"_s)}
    , m_maxActiveDownloads {SETTINGS_KEY(u"YtDlp/MaxActiveDownloads"_s)}
    , m_maxActivePerSite {SETTINGS_KEY(u"YtDlp/MaxActivePerSite"_s)}
{
}

Download::YtDlpOptions Download::YtDlpEngine::options() const
{
    YtDlpOptions o;
    o.executable = m_executable.get();
    o.ffmpegPath = m_ffmpegPath.get();
    o.defaultFormat = m_defaultFormat.get();
    o.filenameTemplate = m_filenameTemplate.get();
    o.mergeFormat = m_mergeFormat.get();
    o.extractAudio = m_extractAudio.get(false);
    o.audioFormat = m_audioFormat.get(u"mp3"_s);
    o.writeSubs = m_writeSubs.get(false);
    o.writeAutoSubs = m_writeAutoSubs.get(false);
    o.subLangs = m_subLangs.get(u"en.*,es.*"_s);
    o.embedSubs = m_embedSubs.get(false);
    o.embedThumbnail = m_embedThumbnail.get(false);
    o.embedMetadata = m_embedMetadata.get(true);
    o.embedChapters = m_embedChapters.get(true);
    o.writeThumbnail = m_writeThumbnail.get(true);
    o.sponsorBlock = m_sponsorBlock.get(false);
    o.concurrentFragments = m_concurrentFragments.get(1);
    o.extraArguments = m_extraArguments.get();
    o.maxActiveDownloads = m_maxActiveDownloads.get(0);
    o.maxActivePerSite = m_maxActivePerSite.get(0);
    return o;
}

void Download::YtDlpEngine::setOptions(const YtDlpOptions &o)
{
    m_executable = o.executable;
    m_ffmpegPath = o.ffmpegPath;
    m_defaultFormat = o.defaultFormat;
    m_filenameTemplate = o.filenameTemplate;
    m_mergeFormat = o.mergeFormat;
    m_extractAudio = o.extractAudio;
    m_audioFormat = o.audioFormat;
    m_writeSubs = o.writeSubs;
    m_writeAutoSubs = o.writeAutoSubs;
    m_subLangs = o.subLangs;
    m_embedSubs = o.embedSubs;
    m_embedThumbnail = o.embedThumbnail;
    m_embedMetadata = o.embedMetadata;
    m_embedChapters = o.embedChapters;
    m_writeThumbnail = o.writeThumbnail;
    m_sponsorBlock = o.sponsorBlock;
    m_concurrentFragments = o.concurrentFragments;
    m_extraArguments = o.extraArguments;
    m_maxActiveDownloads = o.maxActiveDownloads;
    m_maxActivePerSite = o.maxActivePerSite;
}

Download::EngineType Download::YtDlpEngine::type() const
{
    return EngineType::YtDlp;
}

QString Download::YtDlpEngine::displayName() const
{
    return u"yt-dlp"_s;
}

Download::EngineCommand Download::YtDlpEngine::command() const
{
    const QString program = findExecutable(m_executable.get(), u"yt-dlp"_s);
    return program.isEmpty() ? EngineCommand {} : EngineCommand {program, {}};
}

const QStringList &Download::YtDlpEngine::infoKeys()
{
    static const QStringList keys {u"title"_s, u"uploader"_s, u"channel"_s, u"upload_date"_s, u"duration"_s
        , u"view_count"_s, u"like_count"_s, u"extractor_key"_s, u"webpage_url"_s, u"format"_s, u"format_id"_s
        , u"format_note"_s, u"resolution"_s, u"width"_s, u"height"_s, u"fps"_s, u"vcodec"_s, u"acodec"_s, u"ext"_s
        , u"dynamic_range"_s, u"tbr"_s, u"vbr"_s, u"abr"_s, u"asr"_s, u"audio_channels"_s};
    return keys;
}

const QStringList &Download::YtDlpEngine::formatKeys()
{
    static const QStringList keys {u"format_id"_s, u"format_note"_s, u"ext"_s, u"vcodec"_s, u"acodec"_s
        , u"resolution"_s, u"fps"_s, u"tbr"_s, u"filesize"_s, u"filesize_approx"_s, u"dynamic_range"_s, u"protocol"_s};
    return keys;
}

QString Download::YtDlpEngine::outputTemplate() const
{
    QString name = m_filenameTemplate.get().trimmed();
    if (name.isEmpty())
        name = DEFAULT_NAME_TEMPLATE;
    // Every download gets its own folder named like its file.
    return name + u'/' + name + u".%(ext)s"_s;
}

QStringList Download::YtDlpEngine::downloadArguments(const MediaDownloadParams &params, const bool restart) const
{
    const YtDlpOptions o = options();
    const QString infoKeysText = infoKeys().join(u',');
    const QString formatKeysText = formatKeys().join(u',');

    QStringList args;
    if (restart)
        args << u"--no-continue"_s << u"--force-overwrites"_s;
    args << u"--encoding"_s << u"utf-8"_s << u"--no-colors"_s << u"--newline"_s << u"--no-playlist"_s;
    // --print makes yt-dlp quiet, which would hide progress; force it back on.
    args << u"--progress"_s << u"--progress-template"_s
         << (u"download:"_s + PROGRESS_MARKER
             + u"%(progress.status)s|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|%(progress.total_bytes_estimate)s"
               "|%(progress.speed)s|%(progress.eta)s|%(progress.fragment_index)s|%(progress.fragment_count)s|%(progress.filename)s"_s);
    args << u"--print"_s << (u"before_dl:"_s + NAME_MARKER + u"%(title)s"_s);
    args << u"--print"_s << (u"before_dl:"_s + INFO_MARKER + u"%(.{"_s + infoKeysText + u"})j"_s);
    args << u"--print"_s << (u"before_dl:"_s + FORMATS_MARKER + u"%(requested_formats.:.{"_s + formatKeysText + u"})j"_s);
    args << u"--print"_s << (u"before_dl:"_s + ALL_FORMATS_MARKER + u"%(formats.:.{"_s + formatKeysText + u"})j"_s);
    args << u"--print"_s << (u"before_dl:"_s + FILE_MARKER + u"%(filename)s"_s);
    args << u"--print"_s << (u"before_dl:"_s + STREAMS_MARKER
        + u"%(requested_formats.:.filesize)j|%(requested_formats.:.filesize_approx)j|%(filesize,filesize_approx)s"_s);
    args << u"--print"_s << (u"after_move:"_s + DONE_MARKER + u"%(filepath)s"_s);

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
    if (o.concurrentFragments > 1)
        args << u"-N"_s << QString::number(o.concurrentFragments);
    if (!o.ffmpegPath.isEmpty())
        args << u"--ffmpeg-location"_s << o.ffmpegPath.toString();
    args << sharedArguments(true);
    if (!o.extraArguments.trimmed().isEmpty())
        args << QProcess::splitCommand(o.extraArguments);

    // yt-dlp downloads into "temp" then moves to "home" on completion, which
    // maps directly onto the incomplete/completed folders.
    args << u"-o"_s << outputTemplate();
    args << u"-P"_s << (u"home:"_s + params.savePath.toString());
    if (!params.tempPath.isEmpty())
        args << u"-P"_s << (u"temp:"_s + params.tempPath.toString());
    const QString selection = params.selection.isEmpty() ? o.defaultFormat : params.selection;
    if (!selection.isEmpty())
        args << u"-f"_s << selection;
    args << u"--"_s << params.url;
    return args;
}

std::unique_ptr<Download::EngineSession> Download::YtDlpEngine::createSession() const
{
    return std::make_unique<YtDlpSession>();
}

QStringList Download::YtDlpEngine::probeArguments(const QString &url) const
{
    // --flat-playlist keeps playlist probes fast (entries are not resolved).
    return QStringList {u"-J"_s, u"--no-playlist"_s, u"--flat-playlist"_s, u"--no-warnings"_s, u"--encoding"_s, u"utf-8"_s}
        + sharedArguments(false) + QStringList {u"--"_s, url};
}

Download::ProbeResult Download::YtDlpEngine::parseProbe(const QByteArray &output, const int exitCode) const
{
    ProbeResult result;
    const QJsonObject dump = QJsonDocument::fromJson(output).object();
    if ((exitCode != 0) || dump.isEmpty())
        return result;

    result.ok = true;
    result.info = pickFields(dump, infoKeys());
    result.title = dump.value(u"title"_s).toString();
    result.thumbnailUrl = dump.value(u"thumbnail"_s).toString();

    if (dump.value(u"_type"_s).toString() == u"playlist")
    {
        result.isPlaylist = true;
        for (const QJsonValue &value : dump.value(u"entries"_s).toArray())
        {
            const QJsonObject entry = value.toObject();
            QString url = entry.value(u"url"_s).toString();
            if (url.isEmpty())
                url = entry.value(u"webpage_url"_s).toString();
            result.entries.append(QJsonObject {
                {u"title"_s, entry.value(u"title"_s).toString(url)},
                {u"url"_s, url},
                {u"duration"_s, entry.value(u"duration"_s)},
                {u"uploader"_s, entry.value(u"uploader"_s).toString(entry.value(u"channel"_s).toString())}
            });
        }
        result.fileCount = static_cast<int>(result.entries.size());
        return result;
    }

    for (const QJsonValue &value : dump.value(u"formats"_s).toArray())
        result.formats.append(pickFields(value.toObject(), formatKeys()));
    return result;
}

QString Download::YtDlpEngine::errorFromLine(const QString &line) const
{
    return line.startsWith(u"ERROR:") ? line.mid(6).trimmed() : QString();
}

bool Download::YtDlpEngine::prefersUrl(const QUrl &url) const
{
    const QString scheme = url.scheme().toLower();
    return (scheme == u"http") || (scheme == u"https");
}

bool Download::YtDlpEngine::movesCompletedFiles() const
{
    return true;
}

QStringList Download::YtDlpEngine::updateArguments() const
{
    return {u"-U"_s};
}

int Download::YtDlpEngine::maxActiveDownloads() const
{
    return m_maxActiveDownloads.get(0);
}

int Download::YtDlpEngine::maxActivePerSite() const
{
    return m_maxActivePerSite.get(0);
}
