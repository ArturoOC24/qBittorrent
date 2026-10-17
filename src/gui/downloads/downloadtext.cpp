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

#include "downloadtext.h"

#include <QJsonObject>

#include "base/bittorrent/torrent.h"
#include "base/types.h"
#include "base/utils/misc.h"

using namespace Qt::Literals::StringLiterals;

QString DownloadText::state(const Download::DownloadState state)
{
    switch (state)
    {
    case Download::DownloadState::Queued: return tr("Queued");
    case Download::DownloadState::Downloading: return tr("Downloading");
    case Download::DownloadState::Moving: return tr("Moving");
    case Download::DownloadState::Completed: return tr("Completed");
    case Download::DownloadState::Stopped: return tr("Stopped");
    case Download::DownloadState::Errored: return tr("Errored");
    }
    return {};
}

Download::DownloadState DownloadText::torrentState(const BitTorrent::Torrent *torrent)
{
    if (torrent->isErrored())
        return Download::DownloadState::Errored;
    if (torrent->isStopped())
        return Download::DownloadState::Stopped;
    if (torrent->isFinished())
        return Download::DownloadState::Completed;
    if (torrent->isDownloading())
        return Download::DownloadState::Downloading;
    return Download::DownloadState::Queued;
}

QString DownloadText::size(const qint64 bytes, const QString &unknown)
{
    return (bytes >= 0) ? Utils::Misc::friendlyUnit(bytes) : unknown;
}

QString DownloadText::speed(const qint64 bytesPerSecond, const QString &unknown)
{
    return (bytesPerSecond > 0) ? Utils::Misc::friendlyUnit(bytesPerSecond, true) : unknown;
}

QString DownloadText::eta(const qint64 seconds, const QString &unknown)
{
    return ((seconds > 0) && (seconds < MAX_ETA)) ? Utils::Misc::userFriendlyDuration(seconds) : unknown;
}

QString DownloadText::duration(const qint64 seconds)
{
    return (seconds > 0) ? Utils::Misc::userFriendlyDuration(seconds) : QString();
}

QString DownloadText::codec(const QString &codec)
{
    return (codec.isEmpty() || (codec == u"none")) ? QString() : codec;
}

QString DownloadText::bitrate(const double kbps)
{
    return (kbps > 0) ? tr("%1 kbit/s").arg(QString::number(kbps, 'f', 0)) : QString();
}

QString DownloadText::frameRate(const double fps)
{
    return (fps > 0) ? QString::number(fps, 'g', 4) : QString();
}

qint64 DownloadText::formatSize(const QJsonObject &format)
{
    // Exact when known, otherwise yt-dlp's approximation.
    const double exact = format.value(u"filesize"_s).toDouble(-1);
    return static_cast<qint64>((exact > 0) ? exact : format.value(u"filesize_approx"_s).toDouble(-1));
}
